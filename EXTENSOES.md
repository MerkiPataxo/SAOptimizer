# SAOptimizer 0.6.0 experimental

A versão para Windows x86 inclui 17 novas opções. As integrações novas com o motor foram preparadas para a variante GTA 1.0 US com entrada `00424570`. O código de registro do chat reconhece o SA-MP 0.3.7 R3-1. A ativação efetiva depende das chamadas presentes em memória quando o jogo roda com os outros mods.

## Como testar

1. Use uma única cópia do ASI, ao lado do INI. O pacote de distribuição vem com `ModoSeguro=1`. O perfil pessoal de teste usa `ModoSeguro=0`, `Overlay=1`, `Log=1`, `AsyncIO=1` e solicita os 17 ajustes abaixo.
2. Entre em um servidor que autorize o mod. Verifique se o novo bloco de `SAOptimizer.log` começa com `SAOptimizer 0.6.0`. Procure `Overlay registrado` e `Rotas`. Se `/fps` já pertencer a outro mod, use `/saofps` com os mesmos argumentos. Ctrl+F11 alterna os painéis originais.
3. Depois de entrar no mapa, use `/fps benchmark` para iniciar uma medição limpa. Percorra o mesmo trajeto por 120 segundos ou encerre antes com `/fps stop`. Abra `/fps resultado` após o cálculo. A captura automática começa no primeiro quadro válido e pode incluir menus. Reiniciar a medição descarta a anterior.
4. Confira `/fps diagnostico` para ver a apresentação D3D9 ou RenderWare, a quantidade de chamadas ativas e o trabalho paralelo. Em `/fps status`, os contadores são acumulados desde o início da sessão. Um zero pode indicar ausência de objetos compatíveis ou integração indisponível. `/fps custos` mostra microssegundos de preparação ou envio por amostra, incluindo a espera dos auxiliares nos lotes síncronos. Não mede tempo de GPU nem ganho líquido.
5. Confira prédios, partículas, colisões, mudança rápida de câmera, troca de interior e retorno após Alt+Tab. Se houver falha, feche o jogo e use `ModoSeguro=1` ou restaure os dois arquivos da versão anterior. A versão não altera o EXE nem a DLL do cliente em disco.

Para medir ganho, repita o cenário com as 17 opções e com os ajustes novos de desempenho desligados. Mantenha o mesmo limitador, perfil gráfico e método de medição. Compare a mediana de pelo menos três passagens por perfil. Quanto maiores o FPS médio, o 1% low e o 0,1% low, melhor. Quanto menores o p99 de tempo de quadro e a contagem acima de 33,33 ms, melhor. Variações no número de jogadores e no cache do disco podem superar o efeito do mod.

## Opções do perfil de teste

| Seção e chave | Valor | Efeito e limites |
|---|---:|---|
| Engine · RenderListOptimization | 1 | Reutiliza a decisão de tela de prédios estáticos durante a formação da lista. Exige a mesma câmera, entidade, modelo, pose e limites de colisão. |
| Engine · TransformCache | 1 | Guarda o centro transformado de um modelo. A chave inclui o centro local e os bytes da matriz ou da posição simples. |
| Engine · DistanceCache | 1 | Reutiliza distâncias entre os mesmos pontos na priorização do streaming preditivo. |
| Engine · ParallelVisibility | 1 | Ativa Visibility e prepara esferas anteriores para a câmera atual. Preserva o teste da engine em casos duvidosos e compara amostras. |
| Engine · SpatialPartitioning | 1 | Indexa os modelos observados em células de 64 unidades e consulta 5 × 5 células próximas do destino para BackgroundPreparation. |
| Multicore · TaskScheduler | 1 | Divide cópias de lotes de visibilidade, colisões e FX entre auxiliares. O GTA continua responsável pelo mundo e o desenho permanece na thread de renderização. |
| Multicore · WorkerThreads | 0 | Seleção automática de até três auxiliares. Valores explícitos de 1 a 8 são limitados pela afinidade. O limite vale para esse grupo de trabalho. Os serviços anteriores de visibilidade, memória e leitura continuam separados. |
| Multicore · ParallelCollisionTests | 1 | Com o agendador, pré-filtra pelo plano de triângulos em malhas sem grupos de 512 a 32.767 triângulos. Compara as primeiras 1.024 rejeições com o GTA e depois uma a cada 128. Qualquer divergência desliga o filtro. A resposta física continua no GTA. |
| Multicore · ParallelParticles | 1 | Com o agendador, filtra lotes de 384 a 2.046 vértices FX em coordenadas de mundo. Remove apenas triângulos inteiros fora do mesmo plano, preservando a ordem. A simulação de partículas continua original. |
| Rendering · ObjectBatching | 1 | Agrupa comandos consecutivos de prédios LOD opacos com uma malha, geometria e estados iguais. Sem instanciamento, emite um desenho por matriz. Aceita o vetor de LOD realocado quando a instrução e o contador são reconhecidos. |
| Rendering · ObjectInstancing | 1 | Tenta emitir o lote em uma chamada com matrizes por instância. Requer ObjectBatching, hardware VS 3.0, posição, cor, UV e pipeline compatível. Usa saída VS 2.0 para preservar o estágio fixo de pixels. Quando incompatível, mantém desenhos separados. |
| Rendering · OcclusionCulling | 1 | Usa os oclusores do GTA. Evita o teste quando a lista está vazia e reaproveita decisões de prédios quando também coincidem projeção e oclusores ativos. |
| Streaming · SpatialPrediction | 1 | Com AsyncIO, prioriza leituras com a trajetória da câmera e do veículo, projetando 1,5 segundo de movimento e 40 unidades à frente. |
| Streaming · BackgroundPreparation | 1 | Com SpatialPrediction, fila vazia e memória disponível, antecipa até 64 KiB por tentativa de um modelo conhecido. Espaça tentativas em pelo menos 200 ms. Cancela leituras especulativas pendentes quando há pedidos, pressão de memória ou mudança grande de destino. |
| Streaming · SmartCache | 1 | Com AsyncIO, adapta a janela de supressão de releituras de regiões IMG conforme memória e uso observado. Os dados lidos aquecem o cache do Windows. A fila e os arquivos do GTA permanecem intactos. |
| Diagnostics · AutoBenchmark | 1 | Mede até 120 segundos em primeiro plano ou 65.536 intervalos. O serviço calcula os percentis fora da renderização. |
| Diagnostics · PerformanceGuard | 1 | Pausa um tipo de lote por cinco segundos após oito amostras consecutivas acima de 900 µs ou acima de 12 µs sem benefício identificado. É uma heurística de custo. Não garante aumento de FPS. |

## Compatibilidade e referências

A rota RenderWare preserva a tabela de métodos D3D9 quando ela não corresponde à nativa. Nessa rota ficam inativos os recursos anteriores StateCache, SpriteBatch, Instancing de luzes e a contagem global de desenhos. ObjectBatching e ObjectInstancing usam chamadas independentes no caminho de LOD. A presença da opção no INI só solicita a ativação. O log mostra as rotas confirmadas e os totais efetivos.

O [GTA Reversed](https://github.com/gta-reversed/gta-reversed/tree/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa) serviu de referência para Renderer, Entity, Occlusion, ActiveOccluder, Fx, Collision, Streaming e PipelinesCommon. A implementação verifica o executável local e não requer a substituição do GTA pelo executável de referência. O pacote contém apenas o mod e sua configuração.
