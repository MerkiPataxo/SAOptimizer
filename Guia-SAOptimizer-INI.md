# Guia do SAOptimizer.ini

**SAOptimizer 0.6.0 | GTA San Andreas 1.0 US com SA-MP**

O arquivo `SAOptimizer.ini` controla o contador de FPS, os registros de desempenho e os ajustes de memória, leitura de arquivos e processador. A configuração de fábrica começa em modo de diagnóstico. **Para ativar qualquer ajuste, use `ModoSeguro=0` e ligue a opção desejada.**

## Como editar

1. Feche o jogo e guarde uma cópia do INI original.
2. Abra `SAOptimizer.ini` no Bloco de Notas. O arquivo deve ficar ao lado de `SAOptimizer.asi`, seja na raiz ou em `scripts`. Mantenha só uma cópia do ASI.
3. Localize a seção entre colchetes e altere o valor depois de `=`. Evite repetir seções e chaves. As linhas que começam com `;` são comentários.
4. Salve sem acrescentar `.txt`. Abra o jogo pelo SA-MP e consulte `SAOptimizer.log` para confirmar quais recursos iniciaram.

Use `0` para desligar e `1` para ligar. As exceções são `FPS` e `AffinityMask`, que recebem valores numéricos próprios.

## Quero ver só o FPS

Partindo da configuração original, altere apenas estas duas opções nas seções existentes.

```ini
[Safe]
ModoSeguro=0

[Display]
Overlay=1
```

Com o jogo em foco e `Overlay=1`, use **Ctrl+F11** para alternar entre FPS, detalhes, profiler, motor e painel oculto. Os dois últimos painéis de desempenho exigem `Profiler=1`. O atalho funciona sem o chat quando há apresentação gráfica compatível. Se o comando sumir após reconectar, o plugin tenta registrá-lo novamente.

O contador começa oculto. Procure a linha `Overlay registrado` no log e digite o comando indicado no chat.

| Comando | O que acontece |
| --- | --- |
| `/fps` | Mostra o FPS se o painel estiver oculto. Se estiver visível, esconde o painel. |
| `/fps detalhes` | Abre o painel com tempo por quadro, 1% low, CPU, GPU, RAM e atividade dos módulos. |
| `/fps simples` | Mostra somente o FPS, inclusive quando o painel detalhado está aberto. |
| `/fps profiler` | Mostra o tempo de CPU por etapa e as chamadas de desenho. Requer `Profiler=1`. |
| `/fps motor` | Separa atualização e desenho das partículas, mede colisões por setor e mostra o uso do cálculo paralelo. Requer `Profiler=1`. |
| `/fps off` | Esconde o painel sem mudar o INI. |

Se outro plugin já registrou `/fps`, o mod tenta `/saofps` com os mesmos argumentos. Se ambos estiverem ocupados, nenhum deles será substituído. Um comando local pode ter prioridade sobre o comando de mesmo nome do servidor. Para liberar o nome, use `Overlay=0` e reinicie o jogo.

**Para reduzir o custo do contador**, deixe `Frametime=0` e `Monitor=0` e use o modo simples. O número é atualizado a cada meio segundo. O mod ainda desenha o contador a cada quadro visível. O impacto no FPS precisa ser medido no jogo.

## As 38 opções do arquivo

As [17 novas opções e os comandos de diagnóstico](EXTENSOES.md) complementam as 21 opções originais descritas a seguir.

Os valores nos títulos são os padrões da versão 0.6.0.

### [Safe]

#### ModoSeguro=1

- **1** verifica as versões do GTA e do SA-MP, consulta a memória disponível e identifica se o executável tem LAA, uma opção que permite endereçar mais memória. Mantém os ajustes e o contador desligados.
- **0** libera os recursos que você ativou individualmente. As verificações de compatibilidade continuam valendo.

Se o jogo começar a travar após uma mudança, volte a `ModoSeguro=1` e reinicie. O modo seguro respeita a opção `Log`.

### [Display]

#### Overlay=0

Com `1`, habilita os comandos do contador de FPS. Exige apresentação confirmada pelo Direct3D 9 ou pelo RenderWare. Funciona mesmo com `Log=0` e `Frametime=0`. O painel detalhado consulta CPU, GPU e RAM do processo uma vez por segundo. O modo simples dispensa essas consultas.

### [Debug]

#### Log=1

Grava o diagnóstico em `SAOptimizer.log`, na pasta do plugin. Registra as versões reconhecidas, os recursos iniciados e os motivos de recusa. Com `0`, desliga a gravação e também desativa `Frametime` e `Monitor`.

#### Frametime=0

Com `1`, registra o intervalo entre quadros apresentados em blocos de 600 amostras. Exige `Log=1` e apresentação confirmada. No modo RenderWare, Present_ms mede a chamada de exibição do raster. Use para comparar duas configurações no mesmo trajeto. Pode medir com o painel oculto ou com `Overlay=0`.

- **FPS** indica a taxa média de quadros.
- **Low1** resume o desempenho nos 1% de quadros mais lentos. Quanto maior, melhor.
- **p95 e p99** indicam os tempos abaixo dos quais ficaram 95% e 99% dos quadros. Quanto menores, melhor.
- **max** indica quanto tempo levou o quadro mais demorado do bloco.

### [Limiter]

#### FPS=0

Com `0`, o plugin não acrescenta um limite. Valores inteiros de `20` a `360` definem a taxa desejada. Fora desse intervalo, o limitador do plugin permanece desligado.

Por exemplo, `FPS=60` tenta limitar a taxa a 60 quadros por segundo. Isso não garante que o jogo alcance 60 FPS. Os limites do jogo, do cliente e do driver continuam valendo. Evite combinar limitadores. A física do GTA pode mudar em taxas diferentes.

#### Timer1ms=0

Com `1`, solicita ao Windows uma resolução de temporizador de 1 ms durante a espera do limitador. Pode reduzir a variação dessa espera e aumentar o consumo de energia. Só faz sentido testar com `FPS` entre 20 e 360. Com `FPS=0`, não tem efeito.

### [D3D9]

Com `RenderWare ativo` no log, o painel continua disponível. StateCache, SpriteBatch e Instancing ficam desligados até o fim da sessão. DRAW aparece como `--`. Os valores no INI são preservados.

#### StateCache=0

Com `1`, verifica se o jogo acabou de pedir o mesmo estado gráfico e consulta o dispositivo antes de dispensar uma chamada repetida. Esse filtro experimental pode custar mais tempo do que economiza.

Teste separadamente. Observe luzes, transparências, sombras, texturas e o HUD. Se aparecer qualquer defeito visual ou o desempenho piorar, volte a `0`.

### [CPU]

#### Parallel=0

Com `1`, permite executar tarefas específicas em paralelo. O efeito depende de quais módulos estão ativos.

| Módulo ligado | Efeito de Parallel=1 |
| --- | --- |
| `Allocator=1` | Uma thread auxiliar prepara blocos de memória livre, preenchendo-os com zeros antes do próximo uso. |
| `AsyncIO=1` | Permite até duas leituras antecipadas simultâneas, em vez de uma. |
| `CollisionPlanes=1` | Divide a preparação dos planos entre a thread principal e uma auxiliar quando o modelo é grande. |
| `Visibility=1` | Prepara testes de visibilidade em outra thread quando há pelo menos dois processadores lógicos e a integração foi aceita. |
| Nenhum | Não há trabalho para distribuir. |

A simulação de física, a resposta aos impactos e as animações continuam na thread do jogo.

#### AboveNormal=0

Com `1`, tenta elevar a prioridade do GTA de normal para acima do normal enquanto a janela está em primeiro plano. Ao perder o foco, tenta restaurar a prioridade anterior. Se o jogo já usa outra prioridade, o plugin a preserva. Volte a `0` se notar cortes no áudio ou perda de quadros no OBS.

#### AffinityMask=0

Com `0`, preserva os processadores lógicos disponíveis para o GTA. Outro valor seleciona quais deles o jogo pode usar. A máscara precisa estar dentro do conjunto já permitido pelo Windows.

Por exemplo, `0x03` permite apenas os processadores lógicos 0 e 1. Isso pode reduzir o desempenho. Deixe em `0` se você não estiver testando uma restrição específica.

### [Streaming]

#### AsyncIO=0

Com `1`, antecipa a leitura de partes dos arquivos IMG quando o jogo solicita modelos. A intenção é deixar os dados no cache do Windows antes da leitura normal do GTA. Pode reduzir algumas pausas ou aumentar a disputa pelo disco.

O módulo pode ficar inativo se os arquivos estiverem abertos sem cache ou se um ajustador de limites tiver movido as tabelas originais. Se aparecer `NO_BUFFERING` no log, o método de leitura em uso não permite essa antecipação.

#### Monitor=0

Com `1`, registra o uso de memória do carregamento de modelos, a quantidade de pedidos na fila e o espaço de memória virtual disponível a cada cinco segundos. Exige `Log=1`. Serve para investigar travadas. Funciona independentemente de `AsyncIO`.

#### Predictive=0

Exige `AsyncIO=1`. Ordena os pedidos auxiliares considerando direção da câmera, deslocamento, histórico dos pedidos, proximidade e memória disponível. O plugin só antecipa modelos já pedidos pelo jogo. Se não houver posição confirmada para um modelo, usa a ordem, a prioridade e a idade do pedido. Para conferir o efeito, repita uma rota em alta velocidade e compare as travadas. A fila do GTA permanece na ordem original.

### [Memory]

#### Allocator=0

Com `1`, reaproveita blocos temporários do RenderWare de 16 a 4096 bytes. O cache guarda até 512 blocos livres, com limite total de 2 MiB. O alocador principal do jogo continua em uso.

Evite combinar essa opção com outro mod que substitua as mesmas funções de memória. Para testar, ative primeiro `Allocator=1` sozinho. Depois repita o trajeto com `Parallel=1` e compare.

#### Adaptive=0

Com `Allocator=1`, ajusta a quantidade de memória livre que o plugin mantém para reuso. Sob pressão de memória, o limite pode chegar a zero. O descarte é gradual. Com `Log=1`, confira o limite e os contadores de acertos. Para acompanhar a fragmentação do espaço virtual, ligue também `Monitor=1`.

### [Engine]

Use estes testes somente em instalações autorizadas. Para integrar a engine, o mod verifica o executável 1.0 US e a rotina de apresentação antes de alterar chamadas em memória. Um endereço incompatível ou já modificado pode impedir o funcionamento de parte dos recursos. Reinicie o jogo para remover todas as alterações da sessão.

#### Profiler=0

Com `1`, mede tempo de CPU por etapa e conta as chamadas de desenho. Use `Overlay=1` e `/fps profiler` para acompanhar na tela ou `Log=1` para consultar os registros. A coleta continua com o painel oculto enquanto Profiler estiver ligado. Desligue-o para medir o custo final do mod.

Use `/fps motor` para acompanhar as chamadas de colisão e a atualização de partículas. Os tempos são médias em milissegundos por quadro. A coluna N soma as chamadas em 30 quadros. Dois traços indicam que a chamada correspondente não foi encontrada. O [guia do painel](ANALISE.md#painel-do-motor) explica as diferenças entre as etapas.

#### CollisionPlanes=0

Exige `Parallel=1`. Ao preparar um modelo com pelo menos 1.024 triângulos de colisão, divide o cálculo dos planos em duas partes. A thread do jogo espera a conclusão das duas antes de continuar. Em modelos pequenos, o jogo mantém a rotina original.

Nos três primeiros modelos elegíveis, o plugin compara os resultados e entrega ao jogo a saída original. Depois, repete a conferência periodicamente. Uma divergência ou duas comparações consecutivas sem ganho de tempo suspendem a divisão até reiniciar o jogo.

Em `/fps motor`, confira DIVIDIDOS e TRIANGULOS. PAR ON indica disponibilidade. Os contadores podem ficar zerados quando o jogo já tem os planos em memória. Para medir a fluidez sem o custo da coleta, repita o trajeto com `Profiler=0` e `Overlay=0`.

#### Visibility=0

Reaproveita o resultado de testes de esferas idênticas quando a câmera permanece igual. Em movimento, prepara as esferas do quadro anterior para a nova câmera. O jogo decide casos sem correspondência e próximos à borda. Com `Parallel=1`, o mod pode usar uma thread auxiliar. Compare a cena procurando objetos que sumam ao girar a câmera. Se notar isso, volte a 0.

#### SIMD=1

Seleciona o cálculo vetorial disponível para Visibility. O mod confere o suporte do processador e do sistema antes de executar AVX2. Com `0`, usa a versão escalar para comparação. Não ativa Visibility por conta própria.

#### SpriteBatch=0

Agrupa sprites consecutivos das luzes do GTA que compartilham textura e estados de desenho. Mudanças de estado encerram o lote. Use uma rua iluminada à noite para comparar a imagem e o contador DRAW. Mods que desenham as próprias luzes podem não passar por essa rotina.

#### Instancing=0

Exige `SpriteBatch=1`. Em grupos de pelo menos 17 luzes, tenta reutilizar um quadrilátero na GPU. Requer processamento de vértices por hardware, Vertex Shader 3.0, o compilador de shaders do Windows e estados compatíveis. Quando não há suporte, mantém o agrupamento normal. INST conta instâncias desenhadas, sem incluir a primeira luz do grupo.

## Configurações para comparar

Comece com o INI original e aplique apenas as alterações de uma linha por vez. Reinicie o jogo entre os testes. Mantenha `Log=1` para conferir o que foi ativado.

| Objetivo | Alterações em relação ao padrão |
| --- | --- |
| Conferir a instalação | Nenhuma |
| Mostrar apenas o FPS | `ModoSeguro=0`, `Overlay=1` e comando `/fps` |
| Medir travadas sem desenhar o painel | `ModoSeguro=0`, `Frametime=1`, `Monitor=1` |
| Testar o reuso de memória | `ModoSeguro=0`, `Allocator=1` |
| Testar a preparação em paralelo | `ModoSeguro=0`, `Allocator=1`, `Parallel=1` |
| Medir colisões e partículas | `ModoSeguro=0`, `Overlay=1`, `Profiler=1` e comando `/fps motor` |
| Comparar o cálculo dos planos | Mesmas opções da linha anterior, mais `Parallel=1` e `CollisionPlanes=1` |
| Testar a leitura antecipada | `ModoSeguro=0`, `AsyncIO=1` |
| Testar duas leituras simultâneas | `ModoSeguro=0`, `AsyncIO=1`, `Parallel=1` |

Repita o mesmo percurso com a mesma distância de visão e os mesmos mods. Se estiver usando Project2DFX ou Open Limit Adjuster, mantenha as configurações deles iguais em todas as rodadas. Ainda não há um perfil com ganho de FPS comprovado dentro do jogo.

## Configuração original para restaurar

Com o jogo fechado, substitua o conteúdo do INI pelo bloco abaixo para voltar aos valores de fábrica.

```ini
[Safe]
ModoSeguro=1

[Display]
Overlay=0

[Debug]
Log=1
Frametime=0

[Limiter]
FPS=0
Timer1ms=0

[D3D9]
StateCache=0

[CPU]
Parallel=0
AboveNormal=0
AffinityMask=0

[Streaming]
AsyncIO=0
Predictive=0
Monitor=0

[Memory]
Allocator=0
Adaptive=0

[Engine]
Profiler=0
CollisionPlanes=0
Visibility=0
SIMD=1
SpriteBatch=0
Instancing=0
```

## Se o comando não funcionar

1. Confira se o arquivo é `SAOptimizer.ini`, se está ao lado do ASI e se há uma única cópia do plugin.
2. Confirme `ModoSeguro=0`, `Overlay=1` e `Log=1`. Reinicie o jogo pelo SA-MP. A versão 0.6.0 não ativa os ajustes no modo história.
3. Procure por `Overlay registrado` no log. Se o mod registrar `/saofps`, use esse nome.
4. Se houver aviso de Direct3D 9 não reconhecido, outro plugin ou uma DLL gráfica pode ter impedido a ativação. Evite substituir arquivos do jogo sem identificar a causa.
5. Confira se há um arquivo `SAOptimizer.stop` na pasta do ASI. Ele impede a ativação dos ajustes. Para reativar o serviço, retire esse arquivo com o jogo fechado e reinicie.

[Projeto no GitHub](https://github.com/MerkiPataxo/SAOptimizer) | [INI da versão 0.6.0](SAOptimizer.ini) | [Roteiro de testes](https://github.com/MerkiPataxo/SAOptimizer/blob/main/TESTES.md)
