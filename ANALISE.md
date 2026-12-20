# SAOptimizer 0.5 | Análise técnica

A meta é reduzir o tempo gasto por quadro no cliente sem mudar o conjunto de objetos visíveis. Uma GPU com baixa ocupação também pode estar esperando a thread principal. O tempo entre apresentações e o custo de cada chamada precisam ser medidos separadamente.

| Recurso | Gargalo e efeito esperado | Risco e decisão inicial |
| --- | --- | --- |
| Identificação do jogo, SA-MP e LAA | Evita atuar no binário errado. Ganho direto nulo. | Ligada. O cabeçalho não prova a integridade de todo o arquivo. |
| Estatísticas de Present | Localiza picos e separa custo do Present de espera inserida. | Desligadas. Exigem acesso à tabela D3D9. |
| Limitador QPC | Pode regular o intervalo se houver folga para a meta. Pode reduzir o FPS médio. | Desligado. Dois limitadores simultâneos podem piorar o ritmo. |
| Resolução de temporizador | Pode reduzir o excesso de espera do Sleep. | Desligada. Mais consumo de energia. |
| Filtro de estados | Pode evitar chamadas duplicadas. O custo das consultas de confirmação pode superar a economia. | Experimental, desligado. Apenas chamadas idênticas confirmadas, sem cache persistente entre quadros. |
| Afinidade e prioridade | Podem alterar a disputa de CPU com outros processos. | Desligadas. Podem prejudicar áudio, captura e outros mods. |
| Relatório de streaming e memória | Ajuda a associar picos a pedidos de modelos e pressão de endereço virtual. | Opcional. Não altera o streaming. |
| Buffers dinâmicos | DISCARD invalida dados. NOOVERWRITE exige conhecer regiões ainda em uso. | Sem alteração. Falta o histórico de uso de cada buffer. |
| Criação do dispositivo e apresentação | Intervalo, latência, buffers e MULTITHREADED dependem do dono do dispositivo. | Preservados. Mudar o Reset tardio ou o CreateDevice pode quebrar overlays e sincronização. |
| Cache temporário do RenderWare | Reutiliza blocos pequenos. Pode poupar pares de alocação e liberação. | Experimental e desligado. O rastreamento e a sincronização têm custo. Só usar com blocos cujo ciclo de vida passa pela tabela original. |
| Leitura antecipada de IMG | Pode esconder parte da espera se o modelo estiver na fila e o cache de arquivo for usado. | Desligada. Pode duplicar leituras e aumentar disputa no disco. Não substitui o carregador do jogo. |
| Preparação paralela | Zera blocos livres de calloc e permite uma segunda operação de leitura pendente. | Desligada. Pode ser mais lenta do que tratar blocos pequenos na hora. |
| Pools, heap global e LAA | Importantes em caso de esgotamento ou fragmentação. | Preservados. Misturar heaps ou mover objetos em uso arrisca corrupção. |
| Colisão, entidades, sombras, cópias e reflexos | Precisam de perfil por função. | Nenhum desvio em lógica ou conteúdo. O custo não foi medido. |

O modo seguro só identifica versões, consulta LAA e registra decisões. O ganho esperado nesse modo é zero. Não há previsão de porcentagem de ganho com os recursos experimentais. Não existe validação em servidor nesta versão.

O ASI não fornece d3d9.dll. O uso de Vulkan fica fora deste teste para não confundir o efeito do plugin com o de outro driver. O plugin conserva o limitador interno. FPS igual a zero significa nenhuma espera adicional. Qualquer limite interno, do driver ou do cliente continua valendo.

## Perfil da engine

O painel `/fps profiler` e o log apresentam médias de 30 apresentações. O cronômetro mede tempo decorrido no processador, inclusive esperas. Não mede o custo direto na GPU.

| Campo | Interpretação |
| --- | --- |
| LISTA | Tempo da construção da lista de renderização. |
| VISAO | Varredura de setores em ScanWorld, incluída em LISTA. |
| STREAM | Tempo de CStreaming::Update, sem atribuir a ele toda a atividade assíncrona. |
| MUNDO | CWorld::Process inclui entidades, colisões e outras tarefas. Não isola a física. |
| PART | Chamada de desenho do sistema de partículas na passagem principal de efeitos. |
| CENA | Tempo de RenderScene. |
| OBJ | Soma média dos contadores originais de objetos visíveis e LODs. Ajustadores podem mover esses campos. |
| DRAW | Chamadas médias observadas nos quatro métodos de desenho do D3D9. O painel fica fora da conta. |
| REUSO | Testes de esfera respondidos por cache ou por lote validado, sobre o total acompanhado nos 30 quadros. |
| LOTES e INST | Grupos enviados de uma vez e instâncias aceitas pela GPU nos 30 quadros. |

Na falta de uma chamada confirmada, o painel mostra dois traços no campo de tempo. No log, consulte a linha Engine antes de interpretar valores zero. A máscara validos usa os bits 1, 2, 4, 8, 16 e 32 para as seis etapas na ordem da tabela. Os demais bits indicam esferas (64), pedidos de modelos (128), luzes (256) e contadores de objetos (512). Os tempos se sobrepõem e não devem ser somados.

### Painel do motor

Com `Profiler=1` e `Overlay=1`, use `/fps motor`. A primeira coluna numérica mostra o tempo médio de CPU por quadro em milissegundos, incluindo esperas. A segunda conta as chamadas observadas nos 30 quadros. FX DRAW repete o tempo de PART do painel anterior. Uma etapa com dois traços ficou sem medição. O log coleta a última janela disponível a cada cinco segundos e pode perder eventos curtos.

| Campo | Trecho medido | Bit de validos |
| --- | --- | ---: |
| FX SIM | Atualização de efeitos em CGame::Process | 1024 |
| SETOR | ProcessCollisionSectorList chamado por CheckCollision | 2048 |
| DESLOC | ProcessShiftSectorList chamado por ProcessShift | 4096 |
| PLANOS | Preparação de planos em CCollisionData::CalculateTrianglePlanes | 8192 |
| FX DRAW | Renderização de partículas em RenderEffects | 16 |

SETOR e DESLOC cobrem chamadas específicas. Há outros caminhos para colisões. PLANOS pode ocorrer dentro dessas chamadas. Somar os números pode contar o mesmo trabalho duas vezes. O custo de consultar o relógio pesa mais quando há muitas chamadas curtas.

### Cálculo dos planos

Quando o jogo precisa dos planos de colisão de um modelo, a rotina original reserva espaço e calcula a normal, a distância e a orientação de cada triângulo. O cache do jogo continua responsável por escolher os modelos e liberar a memória. Um modelo já presente no cache pode passar por uma cena inteira sem chamar a rotina medida.

Com `CollisionPlanes=1` e `Parallel=1`, a integração exige pelo menos dois processadores permitidos na máscara no momento da verificação. O mod procura as chamadas diretas de alocação e de cálculo e compara trechos do código em memória com a imagem em disco. Se a verificação falhar, a medição ainda pode funcionar com PAR OFF.

A partir de 1.024 triângulos, a rotina divide os índices em duas faixas. A thread principal reserva a saída com o alocador do jogo, incluindo espaço para o elo do cache. As duas threads chamam a função original CColTrianglePlane::Set e escrevem em posições diferentes. A auxiliar recebe o ambiente de ponto flutuante da principal e restaura o anterior ao terminar. A principal aguarda o fim do lote antes de liberar a saída para uso.

Nos três primeiros modelos elegíveis e depois a cada 32, a saída paralela fica em uma área temporária. A comparação confere nove bytes por plano e ignora o byte de alinhamento. A primeira medição aquece a fila. As comparações seguintes incluem a reserva do bloco temporário e a espera pela auxiliar. Se duas medições consecutivas empatarem ou perderem para a rotina original, o mod suspende a divisão na sessão. As amostras podem favorecer um caminho por efeito de cache. O resultado local não prevê o FPS do percurso.

CONFERIDOS conta modelos comparados com sucesso. DIVIDIDOS e TRIANGULOS mostram o trabalho paralelo entregue ao jogo na janela. PAR ON indica disponibilidade. No log, o bit 8 de divergência indica falha na conferência ou no ambiente numérico. O bit 16 indica alteração do código acompanhado. A conferência por amostragem não elimina o risco de concorrência dentro de Set ou de conflitos com alterações de terceiros. Use uma instalação de teste.

Referências de implementação no GTA Reversed

- [Cache de colisão](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Collision/Collision.cpp#L59-L83) e [preparação dos planos](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Collision/CollisionData.cpp#L183-L190).
- [Cálculo por triângulo](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Collision/ColTrianglePlane.cpp) e [estrutura de dados](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Collision/CollisionData.h).
- [Deslocamento](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Entity/Physical.cpp#L519) e [teste por setor](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Entity/Physical.cpp#L4741).
- [Atualização dos efeitos](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Game.cpp#L855) e [funções de atualização e desenho](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Fx/Fx.cpp#L185-L197).

O registro do comando no R3-1 segue a [estrutura de entrada](https://github.com/BlastHackNet/SAMP-API/blob/multiver/include/sampapi/0.3.7-R3-1/CInput.h) e as [funções do cliente](https://github.com/BlastHackNet/SAMP-API/blob/multiver/src/sampapi/0.3.7-R3-1/CInput.cpp).

### Visibilidade

A versão 0.5.4 compara as chamadas de origem no arquivo e na memória antes da instalação. O caminho experimental acompanha testes de esferas entre a entidade e a câmera. A câmera, o centro e o raio precisam coincidir para reaproveitar um resultado. Com uma câmera diferente e pelo menos 64 esferas anteriores, o plugin calcula a distância ao quadrado e a margem em relação aos seis planos para lotes de até 4.096 esferas. A thread auxiliar recebe cópias e não toca em entidades ou no dispositivo. Se ainda estiver ocupada, o jogo segue a rotina original.

O lote passa por 512 comparações elegíveis com o resultado do jogo antes do primeiro uso direto. Nos testes seguintes, o mod continua conferindo amostras. Uma divergência suspende a otimização na sessão. Com espelho ativo, dados inválidos ou margem de até 0,25 unidade do plano limite, o resultado do lote não decide a visibilidade. O custo de copiar dados e conferir a câmera pode superar a economia do cálculo, especialmente com poucos objetos.

### Luzes

SpriteBatch acompanha a passagem de coronas confirmada. O limite é de 128 quadriláteros por grupo. A ordem é preservada. Uma troca de textura, profundidade ou outro estado encerra o grupo. Desenhos incompatíveis seguem o caminho original. O modo Instancing tenta usar o mesmo quadrilátero para pelo menos 16 instâncias depois da primeira luz, que aplica os estados pendentes. O descarte de dados se limita ao buffer privado de instâncias. O shader usa a biblioteca do Windows quando ela está disponível.

O caminho cobre luzes compatíveis. Não agrupa modelos DFF arbitrários, não reordena a cena por material e não modifica física, colisões ou animações. Não há compatibilidade confirmada com Project2DFX, Open Limit Adjuster ou anticheats. Mantenha estes módulos desligados em servidores que não autorizem as alterações.

### Cache e leituras

O cache agrupa blocos por tamanho e identifica os que precisam de limpeza com um mapa de bits. Uma sinalização acorda o auxiliar. Quando Adaptive reduz o orçamento, o descarte ocorre aos poucos nas liberações do jogo. O relatório de regiões livres descreve espaço virtual do processo, sem medir diretamente a fragmentação de cada heap.

Predictive prioriza os pedidos originais considerando movimento da câmera, estimativa de velocidade do veículo, posição conhecida do modelo, prioridade, idade e histórico. Para modelos sem posição confirmada a classificação usa os outros dados disponíveis. O orçamento pode cair de 4 MiB para 512 KiB por segundo ou pausar se houver pouca memória. Uma observação posterior registra se o modelo estava carregado, ausente ou ainda indefinido. Ela não comprova que o jogo aproveitou a leitura antecipada.

## Contador de FPS

O contador mede o intervalo entre chamadas bem-sucedidas de Present. O valor em MS é a média da mesma janela de meio segundo usada para calcular o FPS. O 1% low aparece após pelo menos 100 intervalos no painel detalhado. O cálculo usa a média dos intervalos mais lentos da janela, com arredondamento para cima. Uma troca de modo ou perda de foco reinicia a amostra.

No modo simples, o plugin desenha os números em uma superfície de 112 por 26 pixels e tenta copiar essa região para cada quadro. Em formatos incompatíveis ou com multisampling, usa o desenho por vértices e restaura os estados gráficos. O custo de cada caminho depende do driver. Com o contador oculto e os demais recursos D3D9 desligados, o plugin verifica o atalho no máximo uma vez a cada 25 ms e a lista de comandos a cada segundo enquanto o jogo está em foco. A opção Overlay=0 elimina também o registro e a instalação dos hooks usados só pelo painel.

O painel detalhado consulta os contadores do processo na thread de serviço uma vez por segundo. CPU é a fração da capacidade total dos processadores lógicos. GPU é o maior uso entre os motores 3D do processo informados pelo Windows. RAM indica a memória residente do processo em MiB. Dois traços indicam amostra indisponível.

- RW em KB indica a memória livre retida pelo cache do RenderWare, em KiB.
- RW, IMG e PAR mostram se o cache, a leitura antecipada e o trabalho paralelo estão ativos. 1 significa ativo e 0 significa inativo.
- HITS conta blocos reutilizados. IMG na última linha conta leituras antecipadas concluídas. Os dois valores acumulam desde a inicialização dos módulos e aparecem até 999999.

O plugin confere o nome e o callback na lista do cliente e pode registrar de novo o comando após a recriação da lista. Depois de parar o serviço, a função do comando fica inativa. O registro usa a tabela local do cliente e dispensa MoonLoader. A versão 0.5.4 ainda precisa de validação no jogo.

## O que conferir no log

- A linha com Allocator, AsyncIO e Parallel mostra os recursos iniciados. Se todos forem recusados, procure o motivo separado de cada um. O valor 1 no INI indica a solicitação.
- Em RW, acertos são reutilizações. Faltas recorrem ao caminho de origem. Preparados e usados_zerados separam o trabalho antecipado do que foi aproveitado. Contadores em zero podem indicar que a instalação não usa as alocações elegíveis.
- Em IMG, concluidas conta leituras antecipadas, não acertos do cache do Windows. Fila_instavel indica que o pedido mudou durante a observação. Suspenso=1 interrompe novos pedidos após mudança na estrutura. Não force a ativação diante de NO_BUFFERING ou de uma tabela realocada.

## Limites da integração

O alocador confere os quatro callbacks e o início das rotinas em disco e em memória. Reutiliza blocos de função ou quadro de 16 a 4096 bytes, com o mesmo tamanho, tipo e hint. São até 512 blocos livres, no máximo 2 MiB. Realloc sai do rastreamento. Blocos em uso continuam pertencendo ao heap original. Não use junto a outro substituto de alocador ou com plugins que liberem blocos do RenderWare por fora dessa tabela. Quando a tabela muda, o cache é suspenso. Se o código de origem não puder ser confirmado no encerramento, blocos retidos podem permanecer até o fim do processo.

O processamento paralelo fica restrito ao trabalho independente. Física, animação, rede, colisão e criação de recursos continuam na engine. O auxiliar observa até oito pedidos por ciclo no modo comum e até 24 com Predictive. A leitura usa ReOpenFile e OVERLAPPED em buffers particulares, até 256 KiB por pedido e 4 MiB por janela de um segundo. O mesmo intervalo é evitado por três segundos. O jogo continua lendo seus próprios dados. Não há substituição de ReadFile nem gravação nos arquivos IMG. O monitoramento por amostra não garante que um pedido ainda será útil.

O leitor reconhece somente a disposição original da fila e os oito descritores nativos. Arquivos IMG adicionais, tabelas movidas por limit adjusters, arquivos abertos sem cache e dados virtuais de plugins podem ficar fora do recurso. A compatibilidade com o conjunto de mods do servidor exige teste local.

## Escopo e conflitos

O alvo é o executável US de 14.383.616 bytes, base 0x400000. O mod aceita a entrada 0x42457C. Para a variante com entrada 0x424570, exige também carimbo PE 0x427101CA, tamanho da imagem 0x1177000 e referência ao dispositivo D3D9 no código. Os dois caminhos continuam sujeitos às verificações de cada módulo. O log mostra o tamanho do arquivo em decimal e o tamanho da imagem em hexadecimal. A identificação do SA-MP exige a combinação de entrada e carimbo PE de R1, R3-1 ou DL-R1. Reconhecer o cabeçalho não equivale a homologar a versão. Alterações nessas informações, compactadores e outros executáveis podem impedir a ativação.

O serviço procura referências MOV de 32 bits para o ponteiro do dispositivo. Confere a estabilidade da tabela, o arquivo do sistema, os ponteiros e os 12 bytes iniciais de cada método solicitado com uma imagem de referência. São verificações conservadoras. Uma realocação ou hotpatch legítimo pode bloquear os hooks. A integração D3D9 troca ponteiros na tabela do dispositivo com proteção temporária e comparação atômica. Os módulos de engine também alteram chamadas específicas do GTA em memória. O executável no disco permanece intacto. Se a tabela mudar durante a instalação, há tentativa de reversão. Na saída, só restaura slots ainda pertencentes ao plugin.

Os slots de uma tabela compartilhada podem ser chamados por outros dispositivos. Nesses casos a chamada é repassada. Não carregamos wrappers, não modificamos CreateDevice e não tentamos substituir um hook existente. Se ReShade, ENB, DXVK ou um proxy do SA-MP impedir a validação, a tabela D3D9 é preservada e o plugin verifica a chamada de exibição do RenderWare. Ajustes de CPU e monitoramento independentes podem continuar caso selecionados. A compatibilidade com cada combinação de plugins precisa de teste. Não há garantia de aceitação por anticheat.

Quando a tabela D3D9 não é confirmada, o caminho alternativo verifica a chamada de [RwRasterShowRaster](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/RenderWare/rw/rwcore.cpp) dentro de RwCameraShowRaster. O mod compara a chamada e o destino com a imagem em disco e só troca o deslocamento alinhado se ele ainda apontar para a rotina esperada. O primeiro quadro precisa de uma janela do dispositivo pertencente ao processo. A rotina original recebe os mesmos argumentos e devolve seu resultado ao jogo.

O painel usa o dispositivo existente. Não há interceptação de Reset nesse caminho, por isso o plugin desliga o agrupamento e o instancing de luzes. StateCache e a contagem de desenhos também ficam inativos. No log, Present_ms passa a medir a duração da chamada do RenderWare. Compare apenas sessões que usam o mesmo caminho.

A tabela de memória de RwGlobals é conferida em 0x134. A rotina de liberação em 0x72F430 pode começar com um salto original para 0x82413F. Nesse caso, o destino também precisa coincidir com o arquivo e pertencer ao executável. Alterações em qualquer um dos quatro callbacks impedem a ativação.

A validação do filtro de estados é restrita a chamadas repetidas consecutivas, com confirmação pelo getter do dispositivo. Testa estados comuns de renderização, samplers, estágios de textura, texturas, shaders, FVF, declaração de vértices, stream e índices. Não mantém referências COM entre chamadas. Ignora o filtro durante gravação de state blocks, em dispositivo puro ou multithread e ao detectar concorrência. No caminho nativo, a medição usa Present do dispositivo principal. PresentEx e apresentação somente por swap chain não são cobertos.

O contador de streaming é uma amostra dos dois campos originais, não uma medição de latência de disco. Um ajustador de limites pode realocar os campos. Em caso de divergência deixe Monitor=0. O plugin não acessa informações de jogadores ou pacotes de rede.

## Referências de implementação

- [Etapas do jogo](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/app/app_game.cpp)
- [Câmera e planos de visibilidade](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Camera.cpp)
- [Lista de renderização](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Renderer.cpp)
- [Renderização das coronas](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Coronas.cpp)

- [SAMP-API, entrada de comandos R1](https://github.com/BlastHackNet/SAMP-API/blob/multiver/src/sampapi/0.3.7-R1/CInput.cpp), [R3-1](https://github.com/BlastHackNet/SAMP-API/blob/multiver/src/sampapi/0.3.7-R3-1/CInput.cpp) e [DL](https://github.com/BlastHackNet/SAMP-API/blob/multiver/src/sampapi/0.3.DL-1/CInput.cpp)
- [plugin-sdk, detecção de versão](https://github.com/DK22Pac/plugin-sdk/blob/master/injector/injector.hpp)
- [SampVoice-Plus, tabela de identificação PE](https://github.com/Walter-Correa/SampVoice-Plus/blob/main/docs/under-the-hood.md)
- [GTA-Reversed, ponteiro D3D9](https://github.com/gta-reversed/gta-reversed/blob/master/source/game_sa/RenderWare/RenderWare.h)
- [GTA-Reversed, fila e descritores](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Streaming.h)
- [GTA-Reversed, leitura de setores](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/CdStreamInfo.cpp)
- [GTA-Reversed, RenderWare](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/RenderWare/rw/rwplcore.h)
- [GTA-Reversed, gerenciador de memória](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/MemoryMgr.cpp)
- [Direct3D 9, blocos de estado](https://learn.microsoft.com/windows/win32/api/d3d9/nn-d3d9-idirect3dstateblock9)
- [Windows, timeBeginPeriod](https://learn.microsoft.com/windows/win32/api/timeapi/nf-timeapi-timebeginperiod)

As referências orientam a identificação e os testes. Nenhum executável, modelo ou textura do jogo acompanha o projeto.
