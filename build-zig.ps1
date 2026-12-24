param([string]$Zig='zig')
$ErrorActionPreference='Stop'
Push-Location $PSScriptRoot
try {
    $out=Join-Path $PSScriptRoot 'build-zig'
    New-Item -ItemType Directory -Force -Path $out | Out-Null
    $flags=@('c++','-target','x86-windows-gnu','-std=c++20','-O2','-s','-DNDEBUG','-DNOMINMAX','-DUNICODE','-D_UNICODE','-DWIN32_LEAN_AND_MEAN','-Isrc')
    function Invoke-ZigBuild([string[]]$Options) {
        & $Zig @flags @Options
        if ($LASTEXITCODE) {throw "Compilacao falhou ($LASTEXITCODE)"}
    }
    Invoke-ZigBuild @('-mavx2','-ffp-contract=off','-c','src/hooks/avx.cpp','-o',"$out\avx.o")
    Invoke-ZigBuild @('-shared','src/hooks/engine.cpp','src/hooks/spatial.cpp','src/hooks/sprites.cpp',"$out\avx.o",'src/dllmain.cpp','src/config.cpp','src/logger.cpp','src/version.cpp','src/hooks/d3d9.cpp','src/hooks/memory.cpp','src/hooks/streaming.cpp','src/hooks/timing.cpp','src/hooks/jobs.cpp','src/hooks/temporary.cpp','src/hooks/hud.cpp','src/hooks/command.cpp','-lpdh','-lpsapi','-luser32','-lwinmm','-o',"$out\SAOptimizer.dll")
    Copy-Item -LiteralPath "$out\SAOptimizer.dll" -Destination "$out\SAOptimizer.asi" -Force
    Copy-Item -LiteralPath 'SAOptimizer.ini' -Destination $out -Force
    Invoke-ZigBuild @('tests/extension.cpp','src/hooks/spatial.cpp',"$out\avx.o",'-o',"$out\extension_test.exe")
    & "$out\extension_test.exe"
    if ($LASTEXITCODE) {throw "Falha nas extensoes ($LASTEXITCODE)"}
    Invoke-ZigBuild @('tests/planes.cpp','-o',"$out\planes_test.exe")
    & "$out\planes_test.exe"
    if ($LASTEXITCODE) {throw "Falha nos planos de colisao ($LASTEXITCODE)"}
    Invoke-ZigBuild @('tests/checks.cpp','-o',"$out\checks.exe")
    Invoke-ZigBuild @('-municode','tests/unsupported.cpp','-o',"$out\unsupported.exe")
    Invoke-ZigBuild @('tests/clock.cpp','src/hooks/timing.cpp','-luser32','-lwinmm','-o',"$out\clock.exe")
    Invoke-ZigBuild @('tests/jobs.cpp','-o',"$out\jobs_test.exe")
    Invoke-ZigBuild @('tests/options.cpp','src/config.cpp','-o',"$out\options_test.exe")
    Invoke-ZigBuild @('tests/hud.cpp','-o',"$out\hud_test.exe")
    Invoke-ZigBuild @('-DSA_BATCH_TEST','tests/engine.cpp','src/hooks/spatial.cpp','src/hooks/sprites.cpp',"$out\avx.o",'-o',"$out\engine_test.exe")
    & "$out\engine_test.exe"
    if ($LASTEXITCODE) {throw "Falha no motor ($LASTEXITCODE)"}
    & "$out\hud_test.exe"
    if ($LASTEXITCODE) {throw "Falha no overlay ($LASTEXITCODE)"}
    & "$out\jobs_test.exe"
    if ($LASTEXITCODE) {throw "Falha em memoria ou IMG ($LASTEXITCODE)"}
    & "$out\options_test.exe"
    if ($LASTEXITCODE) {throw "Falha nas opcoes ($LASTEXITCODE)"}
    & "$out\checks.exe"
    if ($LASTEXITCODE) {throw "Falha nos testes de logica ($LASTEXITCODE)"}
    & "$out\clock.exe"
    if ($LASTEXITCODE) {throw "Falha no teste do limitador ($LASTEXITCODE)"}
    & "$out\unsupported.exe" "$out\SAOptimizer.asi"
    if ($LASTEXITCODE) {throw "Falha ao validar o ASI ($LASTEXITCODE)"}
    Write-Output "Testes OK. Binario em $out\SAOptimizer.asi"
} finally {
    Pop-Location
}
