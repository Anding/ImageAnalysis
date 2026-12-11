# Run after compiling native\test_sensor_metrology.c with sensor_metrology.c.
# All datasets are local, hardware-free and removed after independent parsing.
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
    $tilt = Join-Path $dataset 'tilt'
    $back = Join-Path $dataset 'backfocus'
    $run = Get-Content (Join-Path $tilt 'run.json') -Raw | ConvertFrom-Json
    Assert ($run.schema -eq 1 -and $run.type -eq 'tilt' -and $run.run_uuid -eq 'tilt') 'Run identity mismatch.'
    Assert ($run.geometry.width -eq 640 -and $run.geometry.height -eq 480) 'Run geometry mismatch.'
    $backRun = Get-Content (Join-Path $back 'run.json') -Raw | ConvertFrom-Json
    Assert (($run.coordinates.screw_labels -join ',') -eq 'TL,TR,BL,BR') 'Wrong tilt screw labels/order.'
    Assert (($backRun.coordinates.screw_labels -join ',') -eq 'B1,B2,B3') 'Wrong backfocus screw labels/order.'
    foreach ($familyRun in @($run, $backRun)) {
        Assert ($familyRun.coordinates.positive_rotation -eq 'clockwise viewed at adjustment screw head') 'Missing physical positive-turn convention.'
        $retention = $familyRun.star_retention
        Assert ($retention.grid_columns -eq 4 -and $retention.grid_rows -eq 4 -and
            $retention.stars_per_sector -eq 16 -and $retention.max_stars -eq 256 -and
            $retention.unused_slots_reassigned -ceq $false) 'Wrong actual detector retention metadata.'
    }
    $parameters = Get-Content '.\native\analysis_parameters.h' |
        Select-String '^#define\s+(\w+)\s+([0-9.eE+-]+)\s*(?:/\*.*)?$'
    Assert (@($run.analysis_parameters.PSObject.Properties).Count -eq $parameters.Count) 'Incomplete parameter snapshot.'
    foreach ($parameter in $parameters) {
        $name = $parameter.Matches[0].Groups[1].Value
        $value = [double]::Parse($parameter.Matches[0].Groups[2].Value, [cultureinfo]::InvariantCulture)
        Assert ($run.analysis_parameters.$name -eq $value) "Wrong actual parameter $name."
    }
    $observations = @(Get-Content (Join-Path $tilt 'observations.jsonl') | ForEach-Object { $_ | ConvertFrom-Json })
    Assert ($observations.Count -eq 3) 'Missing repeated/empty observations.'
    Assert ($observations[0].observation.event -eq 'event-7') 'Missing event association.'
    Assert ($observations[0].observation.image_uuid -eq 'image-1') 'Missing image UUID.'
    Assert ($observations[0].observation.image_path -eq 'retained\image-1.fits') 'Changed authoritative image path.'
    Assert (($observations[0].observation.offsets -join ',') -eq '0.25,-0.25,0,0') 'Changed tilt offsets.'
    Assert ($observations[0].observation.metadata.exposure_us -eq 123456) 'Changed acquisition metadata.'
    Assert ($observations[0].observation.note -eq "quote: `" and slash: \ and newline: `n") 'Changed escaped JSON string.'
    Assert ($observations[0].stars_file -ne $observations[1].stars_file) 'Repeated observation overwrote TSV.'
    Assert ($observations[2].star_count -eq 0) 'Empty observation not explicit.'
    $stars = @(Import-Csv (Join-Path $tilt $observations[0].stars_file) -Delimiter "`t")
    Assert ($stars.Count -eq 1 -and @($stars[0].PSObject.Properties).Count -eq 14) 'Wrong star fields/count.'
    $expected = @{
        positive_pixel_count = 123; saturated_pixel_count = 9
        x = 123.45678901234567; y = 234.56789012345678; flux = 987654.3210987654
        hfd = 3.141592653589793; qxx = 1.2345678901234567; qyy = 8.765432109876543
        qxy = -0.12345678901234567; max_pixel = 65535; roundness = 0.7654321098765432
        over_exposed_risk = 0.9876543210987654; under_exposed_risk = 0.012345678901234567
        exposure_scale = 1.8765432109876543
    }
    foreach ($name in $expected.Keys) {
        Assert ([double]::Parse($stars[0].$name, [cultureinfo]::InvariantCulture) -eq $expected[$name]) "Star field $name did not round-trip."
    }
    $backObservations = @(Get-Content (Join-Path $back 'observations.jsonl') | ForEach-Object { $_ | ConvertFrom-Json })
    Assert ($backObservations.Count -eq 2) 'Backfocus context did not survive tilt finish.'
    $af = $backObservations[0].observation.autofocus
    Assert ($af.run_uuid -eq 'af-9' -and $af.accepted -and $af.resulting_focus -eq 456 -and $af.error -eq 12) 'Changed autofocus association.'
    Assert (($backObservations[0].observation.offsets -join ',') -eq '0.25,0.25,0.25') 'Changed backfocus offsets.'
    $done = Get-Content (Join-Path $tilt 'completion.json') -Raw | ConvertFrom-Json
    $interrupted = Get-Content (Join-Path $back 'completion.json') -Raw | ConvertFrom-Json
    Assert ($done.completion.status -eq 'completed') 'Missing completion.'
    Assert ($interrupted.completion.status -eq 'interrupted') 'Missing interruption.'
    $bounded = @(Import-Csv (Join-Path $dataset 'bounds\stars-00000001.tsv') -Delimiter "`t")
    Assert ($bounded.Count -eq 256) 'Capacity boundary dataset incomplete.'
    'PASS independent JSON/TSV parsing, family conventions, detector retention, full actual parameters and all star fields'
} finally {
    Remove-Item $dataset -Recurse -Force
}
