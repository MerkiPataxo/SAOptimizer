# Como medir

Mantenha o mesmo perfil de gráficos, distância, clima, posição de câmera e limite do driver. Anote versões do Windows, driver, GPU, CPU, RAM, resolução, frequência, cliente e mods. Em servidor, anote a quantidade aproximada de jogadores e a região. Não misture uma rodada com OBS aberto com outra sem OBS.

## Testes do código-fonte

Para verificar a compilação, execute `tests/static.ps1` em PowerShell 7. O teste confere arquivos, chaves, slots e algumas operações proibidas pelo projeto. Não executa C++. Há nove testes nativos. Três verificam identificação, busca de bytes e percentis, recusa de processo incompatível pelo ASI e temporização de 30 intervalos com alvo de 60 FPS. O quarto testa o INI e o modo seguro. O quinto usa callbacks simulados e um IMG sintético para conferir o conteúdo lido, a posição do arquivo original, a integridade de calloc, realocação e liberação. O sexto verifica as opções do comando, a frequência de atualização, o cálculo do FPS e do 1% low e os limites do desenho. O sétimo compara cálculos de esferas, a ordenação de pedidos, os limites do cache, a montagem do painel e uma sequência de 140 sprites simulados. O oitavo usa uma função simulada para conferir os dois intervalos de triângulos, a memória de saída, a suspensão por custo e a resposta a uma divergência. O nono verifica os lotes paralelos, a seleção espacial, as chaves de cache, o vetor de LOD realocado, os diagnósticos e a pausa por custo. Não há simulação completa do SA-MP.

## Resultados da versão 0.6.0

Os nove testes Win32 passaram com Zig 0.14.1. A verificação estática reconheceu as 38 opções. O ASI também recusou um processo incompatível com o perfil completo ligado.

O teste adicional de dispositivo D3D9 com o argumento --hud verificou texto nos oito painéis e comparou quatro objetos sintéticos com textura e transformações distintas. Na Radeon RX 9050, 13.656 pixels de conteúdo foram idênticos no caminho de referência, no lote comum, na instância por hardware e na troca para desenho individual por transparência. Uma primeira versão com saída VS 3.0 produziu uma imagem vazia. A correção usa saída VS 2.0 e mantém a exigência de hardware VS 3.0 para as frequências de instância.

A conferência do arquivo de entrada 00424570 encontrou as 20 novas chamadas antes de qualquer intervenção de outros mods. O resultado não demonstra compatibilidade em partida nem ganho de FPS.

### Observações em execução

- No SA-MP 0.3.7 R3-1, o registro da sessão termina no primeiro quadro confirmado pelo RenderWare. Falta confirmar o comando de chat e a entrada em partida.
- Em quatro sessões com 0.3.DL-R1, houve leituras IMG e reaproveitamento de memória. A rota de objetos LOD ficou inativa e o registro do painel aguardava o chat. A checagem de dispositivo encerrou o serviço nas quatro sessões. Essa checagem também pode falhar quando o jogo está fechando. O log não identifica a causa.
- Faltam uma captura completa de benchmark e uma comparação com o mesmo cenário sem as otimizações novas.

## Resultados da versão 0.5.4

Os oito testes locais Win32 passaram com Zig 0.14.1. O teste do chat inclui registro normal, conflito, lista cheia, recriação da lista e seleção do comando alternativo. O teste de colisões cobre a divisão até 32.767 triângulos e o retorno ao caminho original com 32.768 e 65.535. A verificação da rota das partículas recusa alterações individuais nos 20 bytes simulados.

O teste opcional `native_test.exe --hud` criou um dispositivo real na RX 9050 com janela oculta e simulou a apresentação do RenderWare sem carregar o GTA. Conferiu a recuperação de uma tentativa recusada de iniciar bloco de estados e leu pixels de texto nos quatro painéis. A execução separada da integração D3D9 nativa recusou a tabela do dispositivo fora da imagem do módulo. O programa de teste não contém o RenderWare do jogo. O registro no chat, a ativação do alocador, a apresentação dentro do SA-MP e o desempenho em partida continuam pendentes.

## Resultados da versão 0.5.2

Os oito testes passaram na [compilação Win32 com MSVC](https://github.com/MerkiPataxo/SAOptimizer/actions/runs/50683548038). A suíte verifica a recusa de uma chamada ou destino divergente, o repasse único da apresentação com o painel ativo ou inativo e a preservação do resultado. Também verifica o destino da rotina original de liberação de memória. O ASI carregou em um processo de teste local e recusou o executável incompatível.

A versão 0.5.1 já reconheceu o cliente R3-1 e fez leituras IMG em uma instalação com entrada 00424570, mas recusou a tabela D3D9 e a função de liberação de memória. Para testar a 0.5.2 nesse cenário, abra o log da nova sessão e procure `RenderWare ativo`, `primeiro quadro confirmado` e `Overlay registrado`. Confira se o nome do comando corresponde ao registrado antes de usá-lo. Teste a alternância entre janela e tela cheia e a volta ao jogo após Alt+Tab. Confirme separadamente se o log indica `Allocator ativo`. A validação visual continua pendente.

## Resultados da versão 0.5.1

Os oito testes passaram na [compilação MSVC Win32](https://github.com/MerkiPataxo/SAOptimizer/actions/runs/50580266576). O teste de identificação cobre as duas entradas conhecidas e rejeita alterações isoladas em tamanho, entrada, carimbo e tamanho da imagem da variante 00424570. A inspeção em disco confirmou a referência ao dispositivo e as duas chamadas da câmera nessa variante. O teste local de carregamento em processo incompatível confirmou a recusa pelo ASI compilado. Ainda falta validar em partida.

Se o log da versão anterior indicava `entrada=00424570` e `GTA incompatível`, substitua o ASI com o jogo fechado. Na próxima abertura, procure o bloco mais recente com `SAOptimizer 0.5.1`. Confira `GTA 1.0 US reconhecido.` e a versão do cliente. Antes de ativar os módulos experimentais, teste o contador com `ModoSeguro=0`, `Overlay=1` e `Log=1`. Aguarde a linha `Overlay registrado` e use o comando indicado nela.

## Resultados da versão 0.5.0

A compilação local Win32 com Zig passou nos oito testes. A compilação [MSVC no GitHub Actions](https://github.com/MerkiPataxo/SAOptimizer/actions/runs/50577318220) também passou nos oito. A rotina simulada processou 29 lotes divididos entre conferências. A auxiliar executou 76.098 cálculos até a divergência intencional. O teste preservou a saída original e confirmou a suspensão. Outro cenário usou um relógio simulado para provocar duas medições sem vantagem. Nenhum desses testes executa código do GTA.

### Roteiro para o R3-1

1. Com o pacote original, confirme no log `SA-MP=0.3.7-R3-1` e a mensagem de modo seguro. Anote a versão do ASI Loader e os demais mods.
2. Ative somente `ModoSeguro=0`, `Overlay=1` e `Profiler=1`. Confirme o registro do comando. Use `/fps motor` no trajeto escolhido. Observe SETOR, DESLOC, PLANOS e as duas linhas de efeitos.
3. Feche o jogo. Ative também `Parallel=1` e `CollisionPlanes=1`. Comece no mesmo ponto e repita o percurso. Anote PAR ON ou OFF, CONFERIDOS, DIVIDIDOS e TRIANGULOS. Os contadores cobrem 30 quadros. Se nenhum modelo for dividido, a passagem não demonstra ganho do cálculo paralelo.
4. Confira rampas, pisos, obstáculos e impactos no mesmo local. Se notar uma colisão diferente ou travamento, volte a `CollisionPlanes=0` e preserve o log antes de reiniciar.
5. Para medir a fluidez, repita com `Profiler=0`, `Overlay=0` e `Parallel=1` nos dois casos. Alterne apenas CollisionPlanes. Faça pelo menos três passagens por opção. Compare o p99 do tempo por quadro e o 1% low. Registre o primeiro carregamento separadamente.

## Resultados da versão 0.4.0

A compilação Win32 passou pelos sete testes locais com Zig e pelos sete testes no [GitHub Actions com MSVC](https://github.com/MerkiPataxo/SAOptimizer/actions/runs/50575728219). A verificação matemática usou 65.536 esferas. O teste de memória executou 40 mil alocações em quatro threads sem blocos pendentes. O shader foi compilado localmente. A criação do dispositivo Direct3D 9 falhou antes de testar a imagem, com retorno 12. Não há teste em partida.

### Tempo de cálculo para 4.096 esferas

| Caminho | Mínimo em µs | Mediana em µs | Máximo em µs |
| --- | ---: | ---: | ---: |
| Escalar | 27,48 | 27,58 | 36,09 |
| SSE2 | 10,84 | 10,88 | 10,98 |
| AVX2 | 9,59 | 9,95 | 9,99 |

Uma máquina, nove rodadas por caminho, 200 lotes por rodada, ordem alternada e dados sintéticos. Cada valor corresponde ao tempo médio por lote de uma rodada. O teste não inclui acesso ao jogo, custo de sincronização, cache, cópia de entidades ou desenho. Não converta estes valores em ganho de FPS.

Para repetir com MSVC, execute `build.cmd` e depois os dois comandos abaixo. Em computadores sem AVX2, a linha auto usa o caminho disponível.

```bat
cmake --build build --config Release --target bench
build\Release\bench.exe
```

### Comparação no jogo

Faça pelo menos três capturas por cenário com o mesmo percurso. Intercale as configurações. Comece sem o mod, depois com o mod em diagnóstico, depois com um recurso por vez. Desligue o profiler e o painel na medição final. Observe os limites de mapa com a câmera parada, em rotação, no veículo e com espelho. Compare as luzes à noite com e sem SpriteBatch, depois com Instancing. Descarte qualquer resultado com objetos faltando, luzes em ordem diferente ou falhas de carregamento.

O script aceita arquivos CSV com FrameTime ou MsBetweenPresents em milissegundos, ponto decimal e vírgula como separador. Use a mesma coluna para as duas capturas, um único processo e uma única cadeia de apresentação. Filtre previamente os menus e as telas de carregamento.

```powershell
.\tests\compare.ps1 -Baseline .\sem-mod.csv -Candidate .\com-mod.csv
```

A saída compara FPS, 1% low, p95, p99 e a frequência de quadros acima de 50 ms por minuto. Para testar a compatibilidade, registre a versão do cliente, os mods, o driver e quais módulos foram aceitos no log. Valide em máquinas diferentes antes de sugerir padrões para outros jogadores.

## Custo do contador

1. Capture o mesmo trajeto com uma ferramenta externa. Faça uma rodada com Overlay=0 e outra com Overlay=1 ainda oculto. Use ModoSeguro=0 em ambas. Deixe as demais opções de medição e otimização desligadas.
2. Confira no log se o comando foi registrado. Repita o trajeto com `/fps`, depois com `/fps detalhes`. Alterne a ordem e compare pelo menos três passagens de cada modo. Anote o FPS médio e os tempos de quadro p95 e p99.
3. Teste `/fps simples` e `/fps off`. Confira se o comando alternativo preserva o comando de outro plugin. Verifique as cores do HUD, o chat e as texturas após Alt+Tab e troca de resolução.
4. Registre a diferença de cada modo em relação ao painel oculto. A frequência de atualização do número, sozinha, não mede o custo de desenhar o contador.

## Comparação dos ajustes da 0.2.0

Teste as opções abaixo com ModoSeguro=0, Log=1 e os demais ajustes desligados. Se o D3D9 for recusado, utilize a medição externa. Reinicie o jogo a cada linha da tabela. Verifique no log se o módulo realmente iniciou. Um teste recusado não é um resultado de desempenho.

| Allocator | Parallel | AsyncIO | Comparação |
| --- | --- | --- | --- |
| 0 | 0 | 0 | Referência |
| 1 | 0 | 0 | Reuso de memória |
| 1 | 1 | 0 | Custo e aproveitamento do preparo em paralelo |
| 0 | 0 | 1 | Uma leitura antecipada por vez |
| 0 | 1 | 1 | Até duas operações em andamento |
| 1 | 1 | 1 | Efeito combinado, depois das rodadas individuais |

Se a fila estiver sempre vazia, inclua trajetos por modelos e texturas diferentes. Não remova mapas nem reduza o alcance para conseguir um resultado melhor. Em caso de textura incorreta, encerramento inesperado ou aumento de travadas, desative os módulos e preserve o log. Os contadores de memória e de leitura não medem o FPS.

O alvo adicional `native_test` precisa de um ambiente com Direct3D 9 ativo. Compile com `cmake --build build --config Release --target native_test` e rode `build\Release\native_test.exe`. Ele substitui somente no executável de teste a origem do ponteiro do dispositivo e a verificação de foco. Testa apresentação, estados, Reset e restauração de slots num dispositivo próprio. O retorno 12 indica que a criação do dispositivo falhou antes da instalação dos hooks.

## Rodadas

1. Faça uma captura externa com [PresentMon](https://github.com/GameTechDev/PresentMon) sem o ASI. Depois repita com somente o monitor de frametime. Esta comparação mostra quanto a própria coleta custa.
2. Aqueça por dois minutos. Faça três passagens de 90 segundos por cena. Intercale a ordem das configurações. Guarde o log de cada execução após fechar o jogo.
3. No centro da cidade, pare num cruzamento com prédios e tráfego e gire a câmera no mesmo ritmo. Repita à noite com todas as luzes do Project2DFX.
4. Na estrada, use o mesmo veículo, percurso e velocidade. Passe pelos mesmos limites de mapa, inclusive por uma área com DFF, TXD e COL próprios. Faça uma passagem fria e outra com o percurso já carregado. Compare a fila e a memória com os picos.
5. Em servidor cheio, use o mesmo ponto de concentração, sem interagir com outros jogadores durante a medição. Descarte comparações com diferença grande de movimento ou população.
6. Faça Alt+Tab, abra e feche o menu, mude resolução e teste o overlay, o chat e o recarregamento de modelos. Verifique transparências, sombras, coronas, luzes, HUD e texturas. Compare capturas na mesma posição. Qualquer defeito visual invalida o teste.
7. Crie SAOptimizer.stop e confirme o encerramento antes de sair para registrar o último bloco. Um fechamento abrupto pode perder as últimas amostras.

## Leitura das métricas

O log agrupa intervalos entre retornos bem-sucedidos de Present. FPS médio corresponde a 1000 dividido pelo intervalo médio em ms. FPS mínimo é o inverso do maior intervalo. Low1 é o inverso da média do 1% de intervalos mais longos, arredondando o número de amostras para cima. P95 e p99 usam a posição inteira superior. Os tempos de espera e de Present são médias independentes. A fila pode descartar amostras se o serviço não acompanhar a produção.

Compare a mediana das rodadas e conte quadros acima de 33,3 e 50 ms na captura externa. Não tire a média dos percentis dos blocos para obter o percentil da sessão. Um ganho menor que a variação entre repetições é inconclusivo. Consultas e filtradas contam tentativas e estados dispensados, não FPS ganhos. Se os números forem zero, verifique o log e se o dispositivo admite o filtro.

| Rodada | Média FPS | Low1 | P95 ms | P99 ms | Pior ms | Acima de 50 ms | Defeitos |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Sem ASI | | | | | | | |
| Medição | | | | | | | |
| Filtro | | | | | | | |
| Limite | | | | | | | |

## Isolamento

- Alterações de imagem, travadas com ImGui ou custo maior de CPU exigem voltar StateCache a 0. Se persistir, use ModoSeguro=1 para retirar todos os hooks.
- Para comparar pausas e espera, ligue primeiro FPS sem Timer1ms. Depois compare com Timer1ms=1. Não combine com outro limitador ativo. Escolha uma taxa já validada pelo seu cliente. A opção FPS não desliga o limitador interno.
- O plugin não corrige a física dependente de FPS. Teste natação, direção, frenagem, animações, portas, cenas e sincronização. Não há separação automática para 25, 30, 50 ou 60 FPS. Uma meta diferente pode mudar o comportamento mesmo sem alterar o relógio da engine.
- Se o OBS, áudio ou carregamento piorar, restaure AboveNormal=0 e AffinityMask=0. Feche e reabra o jogo entre mudanças.
- Desligue Monitor para eliminar as consultas de memória. Para diagnóstico puro, use o INI original.
