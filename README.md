# SAOptimizer

O SAOptimizer é um mod em formato ASI para o GTA San Andreas 1.0 US com SA-MP. Criamos o projeto para investigar por que, mesmo em computadores modernos, o jogo pode dar pequenas travadas ao atravessar a cidade ou entrar em áreas com muitos objetos.

Quem joga com a distância de visão ampliada conhece bem o problema. O contador de FPS pode marcar uma média alta, mas basta virar a câmera ou chegar a outro bairro para sentir uma pausa enquanto o jogo carrega modelos e texturas.

## O que esperamos melhorar

Queremos reduzir essas pausas e manter o FPS mais estável nas áreas mais pesadas do mapa, sem precisar diminuir a distância de visão, remover objetos ou desligar efeitos.

Na versão 0.2.0, estamos testando duas formas de fazer isso. A primeira é reaproveitar pequenos blocos de memória do RenderWare e prepará-los em segundo plano. A segunda é antecipar a leitura dos arquivos IMG assim que o jogo solicita um modelo. Para saber se essas mudanças fazem diferença, vamos comparar o tempo de cada quadro no mesmo trajeto, com e sem o mod.

[Baixar SAOptimizer 0.2.0 para Windows x86](https://github.com/MerkiPataxo/SAOptimizer/raw/refs/heads/main/dist/SAOptimizer-0.2.0-Win32.zip) | [Histórico](CHANGELOG.md) | [Detalhes técnicos](ANALISE.md) | [Testes](TESTES.md)

**Versão experimental.** Os cinco testes automatizados passaram em Windows. Ainda falta medir o desempenho dentro do jogo. O pacote vem com `ModoSeguro=1`, que só registra o diagnóstico.

## Instalação

1. Feche o jogo. Se já usa uma versão anterior, guarde uma cópia do INI antigo fora da pasta do jogo.
2. Confira se há um [ASI Loader x86](https://github.com/ThirteenAG/Ultimate-ASI-Loader) instalado. Extraia a pasta `scripts` do ZIP ao lado de `gta_sa.exe`. Mantenha uma única cópia do plugin. Preserve o `d3d9.dll` atual.
3. Abra o jogo pelo SA-MP em um ambiente que permita o plugin. Confira o arquivo `scripts/SAOptimizer.log`. A mensagem `Modo seguro. Nenhum hook ou ajuste aplicado.` indica que o jogo e o cliente foram reconhecidos.
4. Feche o jogo antes de editar `scripts/SAOptimizer.ini`. Reinicie a cada mudança.

O plugin procura o executável US de 14.383.616 bytes e aguarda até 60 segundos por `samp.dll`. Reconhece os cabeçalhos de R1, R3-1 e DL-R1. **No modo história, os ajustes ficam inativos.** O reconhecimento da versão não garante compatibilidade com o servidor ou com outros mods.

## Primeiro teste

Com o INI original, mude apenas `ModoSeguro` para `0` e `Allocator` para `1`. Repita um trajeto que costuma travar e confira no log se houve reuso de blocos. Depois ligue `Parallel` e faça o mesmo percurso. Para testar a leitura do disco separadamente, volte os dois ajustes a zero e ligue `AsyncIO`.

Mantenha a mesma distância de visão, o mesmo limite de FPS e os mesmos mods em todas as passagens. Compare os tempos por quadro pelo [roteiro de medição](TESTES.md). Se uma opção for recusada, o log informa o motivo.

## Opções do INI

| Seção | Padrão | Efeito |
| --- | --- | --- |
| Safe | `ModoSeguro=1` | Verifica versões e o sinalizador de memória LAA. Use 0 para liberar os ajustes escolhidos. |
| Debug | `Log=1` | Grava o diagnóstico na pasta do ASI. |
| Debug | `Frametime=0` | Mede os intervalos entre apresentações em blocos de 600 amostras. Requer Log e D3D9 nativo. |
| Memory | `Allocator=0` | Reutiliza blocos temporários de 16 a 4096 bytes do RenderWare. Mantém até 2 MiB em blocos livres. |
| Streaming | `AsyncIO=0` | Antecipa a leitura de setores de IMG pedidos pelo jogo. Pode aumentar a atividade do disco. |
| Streaming | `Monitor=0` | Registra a fila de modelos e o uso de memória a cada cinco segundos. Requer Log. |
| CPU | `Parallel=0` | Com Allocator, zera blocos livres em outra thread. Com AsyncIO, permite até duas leituras simultâneas. Sozinho não tem efeito. |
| CPU | `AboveNormal=0` | Eleva a prioridade normal do processo enquanto o jogo está em primeiro plano. |
| CPU | `AffinityMask=0` | Preserva os núcleos disponíveis. Uma máscara manual pode prejudicar áudio e captura. |
| D3D9 | `StateCache=0` | Confere estados repetidos antes de dispensar uma chamada. A consulta pode custar mais que a chamada original. |
| Limiter | `FPS=0` | Não acrescenta limite. Aceita de 20 a 360. A física do jogo continua sensível ao FPS. |
| Limiter | `Timer1ms=0` | Solicita resolução de 1 ms durante a espera do limitador. Pode aumentar o consumo de energia. |

O processamento paralelo se limita à preparação de memória e à leitura de arquivos. Física, colisões e animações continuam por conta do jogo. O plugin preserva o alocador global.

## Como desativar

Para parar o serviço durante um teste, crie um arquivo vazio chamado `SAOptimizer.stop` ao lado do ASI e aguarde a confirmação no log. O módulo permanece carregado até o jogo fechar. Apague o arquivo de parada antes de reativar.

Para voltar ao diagnóstico, feche o jogo e restaure `ModoSeguro=1`. Para desinstalar, retire `SAOptimizer.asi` e `SAOptimizer.ini` de `scripts`.

## Compilação

A versão distribuída foi compilada com Clang pelo [Zig 0.14.1](https://ziglang.org/download/0.14.1/zig-x86_64-windows-0.14.1.zip). Na raiz do repositório, execute no PowerShell com o caminho do Zig instalado.

```powershell
.\build-zig.ps1 -Zig C:\zig\zig.exe
```

O script compila o ASI e roda cinco testes. Os arquivos de instalação ficam em `build-zig`. Para compilar com Visual Studio 2022, instale MSVC v143, o SDK do Windows e CMake 3.24 ou mais recente. Execute `build.cmd` no Developer Command Prompt. A saída fica em `build/Release`.

SHA-256 do ZIP de instalação

```text
4edbfe7aae1679408e9834f9cfa7e7acd1afaa5883bc77f96f4183a31b85e974
```
