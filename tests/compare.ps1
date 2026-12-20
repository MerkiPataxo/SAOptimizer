param(
    [Parameter(Mandatory=$true)][string]$Baseline,
    [Parameter(Mandatory=$true)][string]$Candidate,
    [string]$Application="gta_sa.exe"
)
$ErrorActionPreference="Stop"
$ci=[Globalization.CultureInfo]::InvariantCulture
function Measure-GameCapture([string]$File) {
    $rows=@(Import-Csv -LiteralPath $File)
    if (!$rows.Count) { throw "CSV vazio: $File" }
    $columns=$rows[0].PSObject.Properties.Name
    $column=if($columns -contains 'MsBetweenPresents'){'MsBetweenPresents'}
            elseif($columns -contains 'FrameTime'){'FrameTime'}
            else {throw 'Use MsBetweenPresents ou FrameTime em milissegundos.'}
    $frames=[Collections.Generic.List[double]]::new()
    $processes=@{}
    $chains=@{}
    foreach($row in $rows) {
        if (($columns -contains 'Application') -and $row.Application -ne $Application) {continue}
        $ms=0.0
        if (![double]::TryParse($row.$column,[Globalization.NumberStyles]::Float,$ci,[ref]$ms) -or
            $ms -le 0 -or [double]::IsInfinity($ms) -or [double]::IsNaN($ms)) {continue}
        if ($row.ProcessID) {$processes[$row.ProcessID]=1}
        if ($row.SwapChainAddress) {$chains[$row.SwapChainAddress]=1}
        $frames.Add($ms)
    }
    if ($processes.Count -gt 1 -or $chains.Count -gt 1) {throw "Use um processo e uma swap chain por arquivo."}
    $n=$frames.Count
    if($n -lt 100){throw "Poucos quadros validos em $File"}
    $frames.Sort()
    $slow=[math]::Ceiling($n/100)
    $sum=0.0
    $tail=0.0
    $spikes=0
    for($i=0;$i -lt $n;$i++) {
        $sum+=$frames[$i]
        if($i -ge ($n-$slow)){$tail+=$frames[$i]}
        if($frames[$i] -gt 50){$spikes++}
    }
    [pscustomobject]@{
        Arquivo=Split-Path -Leaf $File
        Medida=$column
        Quadros=$n
        Segundos=[math]::Round($sum/1000,2)
        FPS=[math]::Round(1000*$n/$sum,2)
        Low1=[math]::Round(1000*$slow/$tail,2)
        P95ms=[math]::Round($frames[[math]::Ceiling(.95*$n)-1],3)
        P99ms=[math]::Round($frames[[math]::Ceiling(.99*$n)-1],3)
        Acima50msPorMin=[math]::Round(60000*$spikes/$sum,2)
    }
}
$first=Measure-GameCapture $Baseline
$second=Measure-GameCapture $Candidate
if ($first.Medida -ne $second.Medida) {throw 'Compare capturas com a mesma coluna de tempo.'}
$first
$second
