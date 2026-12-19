# Compile sensor_metrology.c, hfd_curve.c, star_matching.c and test_sensor_metrology.c.
param([string]$Executable = '.\bld\test_sensor_metrology.exe')
$ErrorActionPreference = 'Stop'
Set-Location (Split-Path $PSScriptRoot -Parent)
$output = & $Executable
if ($LASTEXITCODE -ne 0) { throw 'Native sensor metrology tests failed.' }
$output | Write-Output
$dataset = ($output | Where-Object { $_ -like 'DATASET=*' }) -replace '^DATASET=', ''
if (-not $dataset -or $dataset -notmatch '^bld\\sensor-metrology-\d+$') {
    throw 'Native test did not report its owned dataset.'
}
function Assert($Condition, [string]$Message) {
    if (-not $Condition) { throw $Message }
}
try {
    foreach ($family in @('tilt', 'backfocus', 'weighted', 'insufficient', 'bounds', 'drift', 'coverage')) {
        $path = Join-Path $dataset $family
        $run = Get-Content (Join-Path $path 'run.json') -Raw | ConvertFrom-Json
        Assert ($run.schema -eq 2) 'Wrong numerical schema.'
        Assert ($run.geometry.width -eq 300 -and $run.geometry.height -eq 300) 'Wrong geometry.'
        $observations = @(Get-Content (Join-Path $path 'observations.jsonl') | ForEach-Object { $_ | ConvertFrom-Json })
        Assert ($observations.Count -gt 0) 'Missing observations.'
        Assert (@(Get-ChildItem $path -Filter 'stars*').Count -eq 0) 'Unexpected serialized stars.'
        $done = Get-Content (Join-Path $path 'completion.json') -Raw | ConvertFrom-Json
        Assert ($done.schema -eq 2) 'Wrong completion schema.'
        Assert ($done.result.valid -eq ($family -in @('tilt', 'backfocus', 'weighted', 'drift'))) 'Wrong fit validity.'
        if (-not $done.result.valid) {
            Assert (@($done.result.screw_turns | Where-Object { $null -ne $_ }).Count -eq 0) 'Fabricated correction.'
        }
    }
    $path = Join-Path $dataset 'tilt'
    $run = Get-Content (Join-Path $path 'run.json') -Raw | ConvertFrom-Json
    $parameters = Get-Content '.\native\analysis_parameters.h' |
        Select-String '^#define\s+(\w+)\s+([0-9.eE+-]+)\s*(?:/\*.*)?$'
    Assert (@($run.analysis_parameters.PSObject.Properties).Count -eq $parameters.Count) 'Incomplete parameter snapshot.'
    foreach ($parameter in $parameters) {
        $name = $parameter.Matches[0].Groups[1].Value
        $value = [double]::Parse($parameter.Matches[0].Groups[2].Value, [cultureinfo]::InvariantCulture)
        Assert ([double]$run.analysis_parameters.$name -eq $value) "Wrong parameter $name."
    }
    $rows = @(Get-Content (Join-Path $path 'observations.jsonl') | ForEach-Object { $_ | ConvertFrom-Json })
    Assert ($rows.Count -eq 37 -and $rows[-1].fit_included -ceq $false) 'Retake/partial observation loss.'
    Assert ($rows[0].observation.image_path -eq 'retained\image.fits') 'Changed image association.'
    Assert ($rows[0].observation.note -eq "quote: `" newline: `n") 'Changed escaped JSON.'
    $done = Get-Content (Join-Path $path 'completion.json') -Raw | ConvertFrom-Json
    Assert ([math]::Abs($done.result.screw_turns[1] - 0.7) -lt 0.00001) 'Incorrect persisted tilt correction.'
    'PASS independent schema-2 JSON, numerical results, parameter snapshot and no star serialization'
} finally {
    Remove-Item -LiteralPath $dataset -Recurse -Force
}
