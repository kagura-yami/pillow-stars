[CmdletBinding()]
param(
    [string]$ProjectRoot = (Join-Path $PSScriptRoot '..'),
    [Parameter(Mandatory)][string]$EngineRoot,
    [switch]$RequireLocalAvatars,
    [switch]$SkipBuild,
    [switch]$CaptureWoodland,
    [switch]$MeasureCompanions,
    [ValidateSet('Panel','Atmosphere','Companions')][string]$Benchmark
)

$ErrorActionPreference = 'Stop'
if ($MeasureCompanions) {
    if ($Benchmark) { throw 'Choose one benchmark per run.' }
    $Benchmark = 'Companions'
}
if ($Benchmark -and ($RequireLocalAvatars -or $CaptureWoodland)) {
    throw 'Run benchmarks separately from regression or recording.'
}
$root = (Resolve-Path -LiteralPath $ProjectRoot).ProviderPath
$project = Join-Path $root 'PillowStars.uproject'
$editor = Join-Path $EngineRoot 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
if (!(Test-Path -LiteralPath $project -PathType Leaf) -or !(Test-Path -LiteralPath $editor -PathType Leaf)) {
    throw 'Provide the Pillow Stars project and an Unreal Engine installation.'
}
if ($CaptureWoodland) {
    Get-Command ffmpeg,ffprobe -ErrorAction Stop | Out-Null
    foreach ($name in 'S_Crickets.wav', 'S_Campfire.wav') {
        Get-Item -LiteralPath (Join-Path $root "Saved\PillowSoundPack\Prepared\$name") | Out-Null
    }
}
if (!$SkipBuild) {
    $build = Join-Path $EngineRoot 'Engine\Build\BatchFiles\Build.bat'
    & $build PillowStarsEditor Win64 Development "-Project=$project" -NoUBA -MaxParallelActions=3 -WaitMutex
    if ($LASTEXITCODE -ne 0) {
        throw "Desktop build failed with status $LASTEXITCODE."
    }
}

# Use a new directory so an early exit can never pass on a stale report.
$report = Join-Path $root ('Saved\DesktopReports\' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
New-Item -ItemType Directory -Path $report | Out-Null
$log = Join-Path $report 'Desktop.log'
$suite = if ($Benchmark) { "PillowPerf.$Benchmark" } else { 'PillowStars' }
$requiredTest = if ($Benchmark) { $suite } else { 'PillowStars.Desktop.Session' }
$arguments = @(
    ('"{0}"' -f $project), '-game', '-NoHMD', '-RenderOffscreen', '-d3d12', '-nosound',
    '-unattended', '-nosplash', '-nop4', '-NoSaveConfig', ('-ExecCmds="Automation RunTests {0}"' -f $suite),
    '-TestExit="Automation Test Queue Empty"', ('-ReportExportPath="{0}"' -f $report), ('-abslog="{0}"' -f $log)
)
if ($RequireLocalAvatars) {
    $arguments += '-PillowRequireLocalAvatars'
}
if ($CaptureWoodland) {
    $arguments += '-PillowCaptureWoodland'
}
$start = Get-Date
$process = Start-Process -FilePath $editor -ArgumentList $arguments -WindowStyle Hidden -Wait -PassThru
$index = Join-Path $report 'index.json'
if ($process.ExitCode -ne 0 -or !(Test-Path -LiteralPath $index -PathType Leaf)) {
    throw "Desktop automation exited with status $($process.ExitCode). See $log."
}
$result = Get-Content -LiteralPath $index -Raw -Encoding UTF8 | ConvertFrom-Json
if ($result.failed -or $result.notRun -or $result.tests.fullTestPath -notcontains $requiredTest) {
    throw "Incomplete desktop run or test failure. See $index."
}
if (!$Benchmark -and $result.tests.fullTestPath -notcontains 'PillowStars.OS6.HandInteraction') {
    throw "Missing OS 6 hand interaction replay. Rebuild the editor and check $index."
}
$result | Select-Object succeeded, succeededWithWarnings, failed, notRun
Write-Output $index
if ($Benchmark -eq 'Atmosphere') {
    Select-String -LiteralPath $log -SimpleMatch 'paired frames' | ForEach-Object { $_.Line }
}
if ($Benchmark -in 'Panel','Companions') {
    $samples = if ($Benchmark -eq 'Panel') { 'PanelCPU.csv' } else { 'CompanionCPU.csv' }
    $file = Get-Item -LiteralPath (Join-Path $root "Saved\DesktopChecks\$samples")
    if ($file.LastWriteTime -lt $start) { throw "Stale CPU samples. See $log." }
    $csv = (Copy-Item -LiteralPath $file.FullName -Destination $report -PassThru).FullName
    if ($Benchmark -eq 'Panel') {
        Import-Csv -LiteralPath $csv | Format-Table -AutoSize
        Write-Output $csv
        return
    }
    $frames = Import-Csv -LiteralPath $csv | Where-Object phase -ne 'warmup'
    $stats = foreach ($mode in ($frames | Group-Object people, mode)) {
        $phases = $mode.Group | Group-Object phase
        foreach ($group in (@($mode) + @($phases))) {
            [double[]]$times = $group.Group.total_us
            [array]::Sort($times)
            $n = $times.Length
            [pscustomobject]@{
                People = $mode.Group[0].people
                Mode = $mode.Group[0].mode
                Phase = if ($group -eq $mode) { 'all' } else { $group.Name }
                Frames = $n
                Median_us = [Math]::Round(($times[[Math]::Floor(($n - 1) / 2)] + $times[[Math]::Floor($n / 2)]) / 2, 1)
                P95_us = [Math]::Round($times[[Math]::Ceiling(0.95 * $n) - 1], 1)
            }
        }
    }
    $stats | Export-Csv -LiteralPath (Join-Path $report 'CompanionSummary.csv')
    $stats | Format-Table -AutoSize
    Write-Output $csv
}
if ($CaptureWoodland) {
    # Use the same dry local sources and initial gain as the app. This is not a recording of headset audio.
    $checks = Join-Path $root 'Saved\DesktopChecks'
    foreach ($scene in 'Fireflies', 'Embers') {
        $raw = Join-Path $checks "$scene.bgra"
        $video = Join-Path $checks "$scene.mp4"
        $track = if ($scene -eq 'Fireflies') { 'S_Crickets.wav' } else { 'S_Campfire.wav' }
        $sound = Join-Path $root "Saved\PillowSoundPack\Prepared\$track"
        if ((Get-Item -LiteralPath $raw).Length -ne 796262400) {
            throw "Incomplete raw capture for $scene"
        }
        $encode = @(
            '-nostdin', '-v', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'bgra', '-s', '1152x720',
            '-framerate', '30', '-i', $raw, '-i', $sound, '-t', '8', '-c:v', 'libx264', '-threads', '4',
            '-preset', 'fast', '-crf', '16', '-pix_fmt', 'yuv420p', '-movflags', '+faststart',
            '-c:a', 'aac', '-b:a', '192k', '-af', 'volume=0.45,afade=t=in:d=0.4,afade=t=out:st=7.4:d=0.6', $video
        )
        & ffmpeg @encode
        if ($LASTEXITCODE -ne 0) { throw "Encoding failed for $scene" }
        $frames = & ffprobe -v error -select_streams v:0 -show_entries stream=nb_frames -of csv=p=0 $video
        if ($LASTEXITCODE -ne 0 -or $frames -ne '240') { throw "Incomplete video for $scene" }
        Remove-Item -LiteralPath $raw
        Write-Output $video
    }
}
