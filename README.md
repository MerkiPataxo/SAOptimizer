# SAOptimizer

O SAOptimizer é um mod em formato ASI para o GTA San Andreas 1.0 US com SA-MP. Criamos o projeto para investigar por que, mesmo em computadores modernos, o jogo pode dar pequenas travadas ao atravessar a cidade ou entrar em áreas com muitos objetos.

Quem joga com a distância de visão ampliada conhece bem o problema. O contador de FPS pode marcar uma média alta, mas basta virar a câmera ou chegar a outro bairro para sentir uma pausa enquanto o jogo carrega modelos e texturas.

## O que esperamos melhorar

Queremos reduzir essas pausas e manter o FPS mais estável nas áreas mais pesadas do mapa, sem precisar diminuir a distância de visão, remover objetos ou desligar efeitos.

A versão experimental 0.6.0 traz [17 novas opções de motor, streaming e diagnóstico](EXTENSOES.md). Use `/fps benchmark`, `/fps stop` e `/fps resultado` para medir um trajeto. Os comandos `/fps status`, `/fps custos` e `/fps diagnostico` mostram o trabalho executado. O atalho Ctrl+F11 continua disponível. Para preservar um INI antigo, acrescente as novas chaves nas seções correspondentes.

O projeto testa uma forma de reduzir o tempo de preparação das colisões quando um modelo grande entra em cena. O mod também pode reaproveitar cálculos de visibilidade, priorizar leituras do mapa, ajustar o cache de memória e desenhar grupos de luzes compatíveis de uma vez. Cada recurso pode ser testado separadamente.

[Baixar SAOptimizer 0.6.0 para Windows x86](https://github.com/MerkiPataxo/SAOptimizer/raw/refs/heads/main/dist/SAOptimizer-0.6.0-Win32.zip) | [Histórico](CHANGELOG.md) | [Detalhes técnicos](ANALISE.md) | [Testes](TESTES.md)

**Versão experimental.** Os nove testes automatizados passaram em Windows. Ainda falta medir o desempenho dentro do jogo. O pacote vem com `ModoSeguro=1`, que só registra o diagnóstico.

**Limitações conhecidas da 0.6.0.** O registro do comando no R3-1 ainda precisa de confirmação em partida. Em sessões com o 0.3.DL-R1, a rota de LOD ficou inativa e o serviço encerrou ao perder a referência ao dispositivo gráfico. Veja [os resultados e as pendências](TESTES.md).

**Antes de ativar os novos recursos**, confira as regras do servidor. Profiler, CollisionPlanes, Visibility, Predictive e SpriteBatch podem alterar chamadas do GTA em memória. Os arquivos do jogo ficam intactos. Use uma instalação de teste autorizada. Os testes sintéticos ainda não confirmam compatibilidade em partida.

## Instalação

1. Feche o jogo. Se já usa uma versão anterior, guarde uma cópia do INI antigo fora da pasta do jogo.
2. Confira se há um [ASI Loader x86](https://github.com/ThirteenAG/Ultimate-ASI-Loader) instalado. Extraia a pasta `scripts` do ZIP ao lado de `gta_sa.exe`. Se o seu loader carrega mods da raiz, você também pode copiar os dois arquivos de dentro de `scripts` diretamente para a pasta de `gta_sa.exe`. Mantenha uma única cópia do plugin. Preserve o `d3d9.dll` atual.
3. Abra o jogo pelo SA-MP em um ambiente que permita o plugin. Confira o último bloco de `SAOptimizer.log` ao lado do ASI. Ele começa com `SAOptimizer 0.6.0`. A mensagem `Modo seguro. Nenhum hook ou ajuste aplicado.` indica que o jogo e o cliente foram reconhecidos.
4. Feche o jogo antes de editar `SAOptimizer.ini`. Reinicie a cada mudança.

O plugin procura o executável US de 14.383.616 bytes e aguarda até 60 segundos por `samp.dll`. Reconhece os cabeçalhos de R1, R3-1 e DL-R1. **No modo história, os ajustes ficam inativos.** O reconhecimento da versão não garante compatibilidade com o servidor ou com outros mods.

## FPS na tela

Feche o jogo e edite as duas opções que já existem em `SAOptimizer.ini`. Na seção `[Safe]`, use `ModoSeguro=0`. Em `[Display]`, use `Overlay=1`. Abra o SA-MP e procure por `Overlay registrado` no log. O contador começa oculto. Não precisa ligar Frametime, StateCache ou o limitador.

| Comando no chat | Função |
| --- | --- |
| `/fps` | Mostra só o FPS se o painel estiver oculto. Se estiver visível, esconde o painel. |
| `/fps detalhes` | Mostra tempo por quadro, 1% low, uso de CPU, GPU e RAM do jogo e dados dos módulos. |
| `/fps simples` | Volta ao contador básico. |
| `/fps profiler` | Mostra o tempo de CPU por etapa e as chamadas de desenho. Requer `Profiler=1`. |
| `/fps motor` | Separa atualização e desenho das partículas, mede colisões por setor e mostra o uso do cálculo paralelo. Requer `Profiler=1`. |
| `/fps off` | Esconde o painel. |

Com o jogo em foco e `Overlay=1`, use **Ctrl+F11** para alternar entre FPS, detalhes, profiler, motor e painel oculto. Os dois últimos painéis de desempenho exigem `Profiler=1`. O atalho funciona sem o chat quando há apresentação gráfica compatível. Se o comando sumir após reconectar, o plugin tenta registrá-lo novamente.

Se outro plugin já registrou `/fps`, use `/saofps` com os mesmos argumentos. Se ambos estiverem ocupados, o mod preserva os dois. O comando local tem prioridade sobre um comando de servidor com o mesmo nome. Para liberar o nome, volte a `Overlay=0` e reinicie. Se o log mostrar `RenderWare ativo`, procure `primeiro quadro confirmado` e depois `Overlay registrado`. Nesse modo, StateCache, SpriteBatch, Instancing e a contagem DRAW ficam desligados. Se o registro falhar, o log é a referência antes de digitar o comando no chat.

Para gastar o mínimo possível, use o modo simples. O valor de FPS é recalculado a cada meio segundo. O desenho ainda precisa aparecer em cada quadro. O custo real depende do jogo e do driver. A coleta de CPU, GPU e RAM do painel só roda no modo detalhado. [Como ler os números](ANALISE.md#contador-de-fps).

## Onde o jogo gasta tempo

Com o jogo fechado, altere `ModoSeguro=0`, `Overlay=1` e `Profiler=1` nas seções existentes. Abra o SA-MP e use `/fps profiler`. O painel mostra médias de 30 quadros. Os tempos de lista e visibilidade se sobrepõem. MUNDO inclui a atualização de entidades e outras rotinas. Os traços indicam etapas sem medição. [Como ler os resultados](ANALISE.md#perfil-da-engine).

O contador mede chamadas do jogo no processador. Para avaliar a fluidez durante o percurso, compare capturas externas com [tests/compare.ps1](tests/compare.ps1). O [roteiro de testes](TESTES.md) inclui os comandos e as medições de laboratório.

### Colisões e partículas

Use `/fps motor` com o mesmo INI do profiler. Confira se PLANOS registra chamadas no percurso. Com o jogo fechado, ative `Parallel=1` em [CPU] e `CollisionPlanes=1` em [Engine]. Repita o trajeto. DIVIDIDOS conta quantos modelos aproveitaram o cálculo paralelo nos últimos 30 quadros. PAR ON indica que o recurso está disponível. Muitos modelos pequenos ou já preparados podem deixar o contador em zero.

O recurso usa uma segunda thread para calcular os planos de modelos com pelo menos 1.024 triângulos de colisão. A conferência inicial custa tempo. O mod desliga a divisão se o resultado divergir ou se duas medições consecutivas não mostrarem vantagem. [O que cada linha mede](ANALISE.md#painel-do-motor).

## Primeiro teste

Com o INI original, mude apenas `ModoSeguro` para `0` e `Allocator` para `1`. Repita um trajeto que costuma travar e confira no log se houve reuso de blocos. Depois ligue `Parallel` e faça o mesmo percurso. Para testar a leitura do disco separadamente, volte os dois ajustes a zero e ligue `AsyncIO`.

Mantenha a mesma distância de visão, o mesmo limite de FPS e os mesmos mods em todas as passagens. Compare os tempos por quadro pelo [roteiro de medição](TESTES.md). Se uma opção for recusada, o log informa o motivo.

## Opções do INI

[Guia completo do SAOptimizer.ini](Guia-SAOptimizer-INI.md) com exemplos de uso, comandos do painel e os valores originais para restaurar o arquivo.

| Seção | Padrão | Efeito |
| --- | --- | --- |
| Safe | `ModoSeguro=1` | Verifica versões e o sinalizador de memória LAA. Use 0 para liberar os ajustes escolhidos. |
| Display | `Overlay=0` | Use 1 para habilitar o comando local pelo chat. Funciona com Log desligado. |
| Debug | `Log=1` | Grava o diagnóstico na pasta do ASI. |
| Debug | `Frametime=0` | Mede os intervalos entre apresentações em blocos de 600 amostras. Requer Log e apresentação confirmada. |
| Engine | `Profiler=0` | Mede etapas da engine e conta chamadas de desenho. |
| Engine | `CollisionPlanes=0` | Divide a preparação dos planos de colisão de modelos grandes. Exige Parallel. |
| Engine | `Visibility=0` | Reutiliza testes de esferas da câmera e prepara lotes de até 4.096 esferas. |
| Engine | `SIMD=1` | Escolhe AVX2 ou SSE2 para os lotes. Use 0 para comparar com o cálculo escalar. |
| Engine | `SpriteBatch=0` | Agrupa luzes consecutivas com a mesma textura e estados compatíveis. |
| Engine | `Instancing=0` | Tenta desenhar instâncias de luzes em lotes grandes. Requer SpriteBatch e suporte a VS 3.0. |
| Memory | `Adaptive=0` | Ajusta o limite do cache de blocos livres. Requer Allocator. |
| Streaming | `Predictive=0` | Prioriza leituras auxiliares com base no movimento, histórico e memória. Requer AsyncIO. |
| Memory | `Allocator=0` | Reutiliza blocos temporários de 16 a 4096 bytes do RenderWare. Mantém até 2 MiB em blocos livres. |
| Streaming | `AsyncIO=0` | Antecipa a leitura de setores de IMG pedidos pelo jogo. Pode aumentar a atividade do disco. |
| Streaming | `Monitor=0` | Registra a fila de modelos e o uso de memória a cada cinco segundos. Requer Log. |
| CPU | `Parallel=0` | Com Allocator, zera blocos livres em outra thread. Com AsyncIO, permite até duas leituras simultâneas. Com Visibility, prepara os testes de esferas. Com CollisionPlanes, divide o cálculo dos planos. |
| CPU | `AboveNormal=0` | Eleva a prioridade normal do processo enquanto o jogo está em primeiro plano. |
| CPU | `AffinityMask=0` | Preserva os núcleos disponíveis. Uma máscara manual pode prejudicar áudio e captura. |
| D3D9 | `StateCache=0` | Confere estados repetidos antes de dispensar uma chamada. A consulta pode custar mais que a chamada original. |
| Limiter | `FPS=0` | Não acrescenta limite. Aceita de 20 a 360. A física do jogo continua sensível ao FPS. |
| Limiter | `Timer1ms=0` | Solicita resolução de 1 ms durante a espera do limitador. Pode aumentar o consumo de energia. |

O agrupamento de luzes cobre os sprites da rotina de coronas. Ainda faltam o instancing de modelos 3D arbitrários e a distribuição da simulação de física e partículas entre núcleos. Nas colisões, só a preparação dos planos pode usar duas threads. O plugin preserva o alocador global.

## Como desativar

Para parar o serviço durante um teste, crie um arquivo vazio chamado `SAOptimizer.stop` ao lado do ASI e aguarde a confirmação no log. O módulo permanece carregado até o jogo fechar. Apague o arquivo de parada antes de reativar.

Para voltar ao diagnóstico, feche o jogo e restaure `ModoSeguro=1`. Para desinstalar, retire `SAOptimizer.asi` e `SAOptimizer.ini` da pasta escolhida.

## Compilação

O ASI distribuído foi compilado no [GitHub Actions com MSVC para Win32](https://github.com/MerkiPataxo/SAOptimizer/actions/runs/50683548038). O projeto também aceita Clang pelo [Zig 0.14.1](https://ziglang.org/download/0.14.1/zig-x86_64-windows-0.14.1.zip). Na raiz do repositório, execute no PowerShell com o caminho do Zig instalado.

```powershell
.\build-zig.ps1 -Zig C:\zig\zig.exe
```

O script compila o ASI e roda nove testes. Os arquivos de instalação ficam em `build-zig`. Para compilar com Visual Studio 2022, instale MSVC v143, o SDK do Windows e CMake 3.24 ou mais recente. Execute `build.cmd` no Developer Command Prompt. A saída fica em `build/Release`.

SHA-256 do ZIP de instalação

```text
82832c2f181f4e04a201d7ee42b01a2b55d67f55daf3be4beae1faf92be069e5
```
