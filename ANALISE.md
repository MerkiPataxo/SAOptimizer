# SAOptimizer 0.3 | Análise técnica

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

## Contador de FPS

O contador mede o intervalo entre chamadas bem-sucedidas de Present. O valor em MS é a média da mesma janela de meio segundo usada para calcular o FPS. O 1% low aparece após pelo menos 100 intervalos no painel detalhado. O cálculo usa a média dos intervalos mais lentos da janela, com arredondamento para cima. Uma troca de modo ou perda de foco reinicia a amostra.

O modo simples reaproveita os vértices dos números e faz uma chamada de desenho por quadro visível. O plugin salva e restaura o estado gráfico em cada desenho. Com o contador oculto e os demais recursos D3D9 desligados, o plugin repassa Present diretamente após concluir o registro. A opção Overlay=0 elimina também o registro e a instalação dos hooks usados só pelo painel.

O painel detalhado consulta os contadores do processo na thread de serviço uma vez por segundo. CPU é a fração da capacidade total dos processadores lógicos. GPU é o maior uso entre os motores 3D do processo informados pelo Windows. RAM indica a memória residente do processo em MiB. Dois traços indicam amostra indisponível.

- RW em KB indica a memória livre retida pelo cache do RenderWare, em KiB.
- RW, IMG e PAR mostram se o cache, a leitura antecipada e o trabalho paralelo estão ativos. 1 significa ativo e 0 significa inativo.
- HITS conta blocos reutilizados. IMG na última linha conta leituras antecipadas concluídas. Os dois valores acumulam desde a inicialização dos módulos e aparecem até 999999.

O cliente mantém o comando até o fim da sessão. Depois de parar o serviço, a função do comando fica inativa. O registro usa a tabela local do cliente e dispensa MoonLoader. A versão 0.3.0 ainda precisa de validação no jogo.

## O que conferir no log

- A linha com Allocator, AsyncIO e Parallel mostra os recursos iniciados. Se todos forem recusados, procure o motivo separado de cada um. O valor 1 no INI indica a solicitação.
- Em RW, acertos são reutilizações. Faltas recorrem ao caminho de origem. Preparados e usados_zerados separam o trabalho antecipado do que foi aproveitado. Contadores em zero podem indicar que a instalação não usa as alocações elegíveis.
- Em IMG, concluidas conta leituras antecipadas, não acertos do cache do Windows. Fila_instavel indica que o pedido mudou durante a observação. Suspenso=1 interrompe novos pedidos após mudança na estrutura. Não force a ativação diante de NO_BUFFERING ou de uma tabela realocada.

## Limites da integração

O alocador confere os quatro callbacks e o início das rotinas em disco e em memória. Reutiliza blocos de função ou quadro de 16 a 4096 bytes, com o mesmo tamanho, tipo e hint. São até 512 blocos livres, no máximo 2 MiB. Realloc sai do rastreamento. Blocos em uso continuam pertencendo ao heap original. Não use junto a outro substituto de alocador ou com plugins que liberem blocos do RenderWare por fora dessa tabela. Quando a tabela muda, o cache é suspenso. Se o código de origem não puder ser confirmado no encerramento, blocos retidos podem permanecer até o fim do processo.

O processamento paralelo fica restrito ao trabalho independente. Física, animação, rede, colisão e criação de recursos continuam na engine. O auxiliar observa até oito pedidos por ciclo. A leitura usa ReOpenFile e OVERLAPPED em buffers particulares, até 256 KiB por pedido e 4 MiB por janela de um segundo. O mesmo intervalo é evitado por três segundos. O jogo continua lendo seus próprios dados. Não há substituição de ReadFile nem gravação nos arquivos IMG. O monitoramento por amostra não garante que um pedido ainda será útil.

O leitor reconhece somente a disposição original da fila e os oito descritores nativos. Arquivos IMG adicionais, tabelas movidas por limit adjusters, arquivos abertos sem cache e dados virtuais de plugins podem ficar fora do recurso. A compatibilidade com o conjunto de mods do servidor exige teste local.

## Escopo e conflitos

O alvo é o executável US de 14.383.616 bytes, base 0x400000 e RVA de entrada 0x42457C. A identificação do SA-MP exige a combinação de entrada e carimbo PE de R1, R3-1 ou DL-R1. Reconhecer o cabeçalho não equivale a homologar a versão. Alterações nessas informações, compactadores e outros executáveis podem impedir a ativação.

O serviço procura referências MOV de 32 bits para o ponteiro do dispositivo. Confere a estabilidade da tabela, o arquivo do sistema, os ponteiros e os 12 bytes iniciais de cada método solicitado com uma imagem de referência. São verificações conservadoras. Uma realocação ou hotpatch legítimo pode bloquear os hooks. A escrita só troca ponteiros na tabela de dados do D3D9, com proteção temporária e comparação atômica. O código do jogo e do cliente permanece intacto. Se a tabela mudar durante a instalação, há tentativa de reversão. Na saída, só restaura slots ainda pertencentes ao plugin.

Os slots de uma tabela compartilhada podem ser chamados por outros dispositivos. Nesses casos a chamada é repassada. Não carregamos wrappers, não modificamos CreateDevice e não tentamos substituir um hook existente. Se ReShade, ENB, DXVK ou um proxy do SA-MP impedir a validação, o bloco D3D9 inteiro fica inativo. Ajustes de CPU e monitoramento independentes podem continuar caso selecionados. A compatibilidade com cada combinação de plugins precisa de teste. Não há garantia de aceitação por anticheat.

A validação do filtro de estados é restrita a chamadas repetidas consecutivas, com confirmação pelo getter do dispositivo. Testa estados comuns de renderização, samplers, estágios de textura, texturas, shaders, FVF, declaração de vértices, stream e índices. Não mantém referências COM entre chamadas. Ignora o filtro durante gravação de state blocks, em dispositivo puro ou multithread e ao detectar concorrência. A medição usa Present do dispositivo principal. PresentEx e apresentação somente por swap chain não são cobertos.

O contador de streaming é uma amostra dos dois campos originais, não uma medição de latência de disco. Um ajustador de limites pode realocar os campos. Em caso de divergência deixe Monitor=0. O plugin não acessa informações de jogadores ou pacotes de rede.

## Referências de implementação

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
