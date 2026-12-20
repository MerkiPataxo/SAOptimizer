# Como medir

Mantenha o mesmo perfil de gráficos, distância, clima, posição de câmera e limite do driver. Anote versões do Windows, driver, GPU, CPU, RAM, resolução, frequência, cliente e mods. Em servidor, anote a quantidade aproximada de jogadores e a região. Não misture uma rodada com OBS aberto com outra sem OBS.

## Testes do código-fonte

Para verificar a compilação, execute `tests/static.ps1` em PowerShell 7. O teste confere arquivos, chaves, slots e algumas operações proibidas pelo projeto. Não executa C++. Há seis testes nativos. Três verificam identificação, busca de bytes e percentis, recusa de processo incompatível pelo ASI e temporização de 30 intervalos com alvo de 60 FPS. O quarto testa o INI e o modo seguro. O quinto usa callbacks simulados e um IMG sintético para conferir o conteúdo lido, a posição do arquivo original, a integridade de calloc, realocação e liberação. O sexto verifica as opções do comando, a frequência de atualização, o cálculo do FPS e do 1% low e os limites do desenho. Não há simulação completa do SA-MP.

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
