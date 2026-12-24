# Histórico

## 0.6.0 experimental

- Integra 17 opções para o motor, tarefas paralelas, grupos de objetos LOD, streaming e diagnóstico. Consulte [Extensões](EXTENSOES.md) para ver as dependências e limitações.
- Acrescenta captura manual e automática de tempo por quadro e painéis de custo, uso e diagnóstico.
- Valida a realocação do vetor de LOD, preserva os comandos do SA-MP e testa o desenho com leitura dos pixels do dispositivo.

## 0.5.4 experimental | 20/12/2026

- O profiler reconhece o encaminhamento original das partículas na variante 00424570, com conferência dos destinos no arquivo e em memória.
- O cálculo paralelo respeita o contador com sinal do GTA, de 1.024 a 32.767 triângulos, e passa o segundo argumento ao alocador. Fora desse intervalo o jogo mantém o cálculo original.
- Corrigimos o bloqueio do painel quando BeginStateBlock falha. Um Reset bem-sucedido pode recuperar a apresentação após uma disputa entre threads.
- A verificação da tabela de memória aceita endereços altos válidos em processos LAA. Mantivemos a conferência das quatro funções originais.
- O plugin encerra as leituras pendentes quando a fila IMG se torna incompatível e sincroniza a escrita do log.

## 0.5.3 experimental | 20/12/2026

- O painel verifica o registro local após reconexões e preserva comandos já ocupados. Ctrl+F11 alterna os painéis mesmo sem o registro no chat.
- O contador simples tenta copiar a imagem diretamente para o back buffer. O log separa registro, recebimento do comando e envio do desenho.

## 0.5.2 | 20/12/2026

- O painel pode usar a apresentação do RenderWare quando a tabela D3D9 não é confirmada. Acompanhe no log se o primeiro quadro e o comando foram registrados.
- Nesse caminho, o plugin preserva a tabela do dispositivo e desliga StateCache, SpriteBatch, Instancing e a contagem de desenhos.
- Corrigimos a posição da tabela de memória e a verificação da função original de liberação do RenderWare.

## 0.5.1 | 20/12/2026

- Corrigimos a identificação do GTA 1.0 US com entrada 00424570. Na 0.5.0, o plugin parava antes de verificar o SA-MP.
- O log agora inclui o carimbo PE e o tamanho da imagem para ajudar a diagnosticar outras variantes.
- As duas chamadas de visibilidade que usam a mesma função da câmera são verificadas separadamente.
- O INI da 0.5.0 continua válido.

## 0.5.0 experimental | 20/12/2026

- Adicionamos `CollisionPlanes` para dividir a preparação dos planos de modelos grandes. A opção vem desligada e exige `Parallel=1`.
- O novo painel `/fps motor` mede a atualização e o desenho de partículas, duas rotinas de colisão por setor e a preparação de planos.
- A verificação do R3-1 cobre também combinações incorretas de entrada e data do cliente.
- Os testes simulam resultados divergentes, falta de ganho e modelos de até 65.535 triângulos. O desempenho em partida ainda precisa ser medido.

## 0.4.0 experimental | 20/12/2026

- Painel `/fps profiler` com tempo de CPU, objetos visíveis, chamadas de desenho e contadores das otimizações.
- Cache de visibilidade e processamento de esferas com seleção de SSE2 ou AVX2 e auxiliar opcional.
- Priorização de leituras IMG, controle de memória e fila de preparação de blocos por tamanho.
- Agrupamento de luzes compatíveis e instancing opcional para os grupos maiores.
- Contador simples com cópia de uma região de 112 por 26 pixels em dispositivos compatíveis. O filtro de estados reduz consultas quando quase nenhuma é aproveitada.
- Testes sintéticos e comparação de capturas CSV. A integração no GTA e os ganhos de desempenho em partida seguem sem validação.

## 0.3.0 experimental | 19/12/2026

- Contador local de FPS pelo chat do SA-MP. A opção Overlay vem desligada. O comando alternativo é /saofps.
- Painel detalhado com tempo médio por quadro, 1% low, CPU, GPU, memória e atividade do RenderWare e dos arquivos IMG.
- O teste do contador simulou dez segundos a 60 FPS e verificou 20 atualizações. Os seis testes automatizados passaram na compilação x86 com Zig 0.14.1.
- O teste adicional de Direct3D 9 parou na criação do dispositivo. Ainda falta confirmar o comando e o desenho dentro do jogo e medir o impacto no FPS.

## 0.2.0 experimental | 19/12/2026

- Cache de blocos temporários do RenderWare e preparo de memória livre para calloc em uma thread auxiliar.
- Leitura antecipada opcional de IMG com até duas operações simultâneas. A fila do jogo continua intacta.
- Conferência de versões, tabela de callbacks, modo de leitura e endereços originais. Os novos módulos não exigem o hook de Direct3D.
- Compilação x86 com Zig 0.14.1. Cinco testes automatizados passaram. O teste de memória e leitura foi repetido 20 vezes com quatro threads de alocação e um auxiliar, totalizando 800 mil alocações simuladas. Nenhum bloco pendente no fim das rodadas.
- Sem medição no GTA, no SA-MP ou em servidor. Não foram validados os endereços no processo real, o desempenho com D3D9 ou a compatibilidade com o injetor de mapas.

## 0.1.0 | Compilação x86 de 19/12/2026

- Compilado para Windows 32 bits com Zig 0.14.1 e Clang. Incluído script de compilação portátil.
- Testados os cálculos, identificadores, leitura de assinaturas e carregamento em processo incompatível. O ensaio isolado do limitador usa 30 intervalos com alvo de 60 FPS.
- O ensaio D3D9 encontrou o adaptador, mas falhou ao criar o dispositivo HAL (0x8876086A em modo de processamento de vértices por software). A alternativa NULLREF também falhou. Não há resultado de desempenho em GTA ou SA-MP.

## 0.1.0 experimental | 19/12/2026

- Definidos os limites de compatibilidade com o GTA 1.0 US e SA-MP.
- Adicionados diagnóstico de LAA, validação do D3D9, coleta de frametime e limitador opcional.
- Incluídos filtro de estados, monitor de streaming e opções de escalonamento, todos desligados por padrão.
- Revisada a concorrência nos hooks para evitar esperar por outra thread durante uma chamada gráfica. A verificação do arquivo usa a identidade do D3D9 para aceitar caminhos equivalentes no Windows de 64 bits.
- Verificação estática local concluída. A compilação local parou antes de configurar o CMake por ausência da ferramenta e do MSVC. Testes nativos, compatibilidade em jogo e ganho de desempenho permanecem sem validação.
