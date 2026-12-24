$ErrorActionPreference = 'Stop'
Push-Location (Split-Path $PSScriptRoot -Parent)
try {
    $cmake = Get-Content CMakeLists.txt -Raw
    $files = Get-ChildItem src,tests -Recurse -Filter *.cpp
    foreach ($file in $files) {
        $path = [IO.Path]::GetRelativePath((Get-Location).Path,$file.FullName).Replace('\','/')
        if (!$cmake.Contains($path)) { throw "Ausente do build: $path" }
    }
    $config = Get-Content src/config.cpp -Raw
    $ini = Get-Content SAOptimizer.ini
    $defaults = @{ModoSeguro=1;Overlay=0;Log=1;Frametime=0;StateCache=0;Timer1ms=0;FPS=0;AboveNormal=0;AffinityMask=0;Monitor=0;Parallel=0;Allocator=0;AsyncIO=0;Predictive=0;Adaptive=0;Profiler=0;CollisionPlanes=0;Visibility=0;SIMD=1;SpriteBatch=0;Instancing=0;RenderListOptimization=0;TransformCache=0;DistanceCache=0;ParallelVisibility=0;SpatialPartitioning=0;TaskScheduler=0;WorkerThreads=0;ParallelCollisionTests=0;ParallelParticles=0;ObjectBatching=0;ObjectInstancing=0;OcclusionCulling=0;SpatialPrediction=0;BackgroundPreparation=0;SmartCache=0;AutoBenchmark=0;PerformanceGuard=0}
    $group = ''
    foreach ($item in $ini) {
        if ($item -match '^\[(\w+)\]$') { $group=$Matches[1] }
        if ($item -match '^(\w+)=(\d+)$') {
            $key=$Matches[1]
            if (!$defaults.ContainsKey($key) -or $defaults[$key] -ne [int]$Matches[2]) { throw $item }
            if (!$config.Contains(('number(L"{0}",L"{1}",' -f $group,$key))) { throw $key }
            $defaults.Remove($key)
        }
    }
    if ($defaults.Count) { throw 'INI incompleto' }
    $d = Get-Content src/hooks/d3d9.cpp -Raw
    $slots = [regex]::Matches($d,'\{(\d+),reinterpret_cast<void\*>\(&') | ForEach-Object { [int]$_.Groups[1].Value }
    if (($slots -join ',') -ne '16,17,60,61,57,65,67,69,81,82,83,84,87,89,92,100,104,107') { throw 'Tabela inesperada' }
    if (!$d.Contains('InterlockedCompareExchangePointer') -or !$d.Contains('actual!=expected')) { throw 'Protecoes ausentes' }
    $source = (Get-ChildItem src -Recurse -File | Get-Content -Raw) -join ' '
    $discard = @(Get-ChildItem src -Recurse -File | Select-String -SimpleMatch 'D3DLOCK_DISCARD')
    if ($discard.Count -ne 1 -or $discard[0].Filename -ne 'sprites.cpp' -or
        $discard[0].Line -notmatch 'fill\(data,packed,n\*sizeof\(Instance\),D3DLOCK_DISCARD\)') {
        throw 'DISCARD reservado ao buffer privado de instancias'
    }
    if ($source -match 'WriteProcessMemory|sendto\(|recvfrom\(|D3DLOCK_NOOVERWRITE|SetLOD\(|SetGammaRamp\(') { throw 'Operacao inesperada' }
    Write-Output "OK: $($files.Count) fontes, 38 opcoes, 18 entradas D3D9 e verificacoes estaticas."
} finally {
    Pop-Location
}
