[CmdletBinding()]
param(
    [string]$ProjectRoot = (Join-Path $PSScriptRoot '..'),
    [string]$EngineRoot = 'C:\Apps\UE\UE_5.6',
    [switch]$SkipBuild,
    [switch]$OppositeSide,
    [switch]$Gradual
)

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path -LiteralPath $ProjectRoot).ProviderPath
$project = Join-Path $root 'PillowStars.uproject'
$editor = Join-Path $EngineRoot 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
Get-Item -LiteralPath $project,$editor | Out-Null
Get-Command ffmpeg,ffprobe -ErrorAction Stop | Out-Null
if (!$SkipBuild) {
    $build = Join-Path $EngineRoot 'Engine\Build\BatchFiles\Build.bat'
    & $build PillowStarsEditor Win64 Development "-Project=$project" -NoUBA -MaxParallelActions=3 -WaitMutex
    if ($LASTEXITCODE -ne 0) { throw "Desktop build failed with status $LASTEXITCODE." }
}

$name = if ($Gradual) { 'RestGradual' } elseif ($OppositeSide) { 'RestOpposite' } else { 'Rest' }
$expectedFrames = if ($Gradual) { 2640L } else { 620L }
$report = Join-Path $root ("Saved\DesktopReports\$name-" + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
New-Item -ItemType Directory -Path $report | Out-Null
$checks = Join-Path $root 'Saved\DesktopChecks'
$raw = Join-Path $checks "$name.bgra"
$video = Join-Path $report "$name.mp4"
$log = Join-Path $report 'Capture.log'
$arguments = @(
    ('"{0}"' -f $project), '-game', '-NoHMD', '-RenderOffscreen', '-d3d12', '-nosound',
    '-unattended', '-nosplash', '-nop4', '-ExecCmds="Automation RunTests PillowCapture.Rest"',
    '-TestExit="Automation Test Queue Empty"', ('-ReportExportPath="{0}"' -f $report), ('-abslog="{0}"' -f $log)
)
if ($OppositeSide) { $arguments += '-PillowRestOpposite' }
if ($Gradual) { $arguments += '-PillowRestGradual' }
$start = Get-Date
$process = Start-Process -FilePath $editor -ArgumentList $arguments -WindowStyle Hidden -Wait -PassThru
$index = Join-Path $report 'index.json'
if (!(Test-Path -LiteralPath $index)) { throw "No automation report. See $log." }
$result = Get-Content -LiteralPath $index -Raw -Encoding UTF8 | ConvertFrom-Json
$stream = Get-Item -LiteralPath $raw
if ($stream.LastWriteTime -lt $start -or $stream.Length -ne ($expectedFrames * 1024 * 640 * 4)) {
    throw "Incomplete rest capture. See $log."
}

# Preserve the video and trace for diagnosis even if an animation assertion failed.
Copy-Item -LiteralPath (Join-Path $checks "$name.csv") -Destination $report
& ffmpeg -nostdin -v error -f rawvideo -pixel_format bgra -video_size 1024x640 -framerate 20 -i $raw -an -c:v libx264 -threads 4 -preset fast -crf 15 -pix_fmt yuv420p -movflags +faststart $video
if ($LASTEXITCODE -ne 0) { throw "Encoding failed. Raw frames retained at $raw." }
$frames = & ffprobe -v error -select_streams v:0 -count_frames -show_entries stream=nb_read_frames -of csv=p=0 $video
if ($LASTEXITCODE -ne 0 -or $frames -ne "$expectedFrames") { throw "Incomplete video. Raw frames retained at $raw." }
Remove-Item -LiteralPath $raw
Write-Output $video
if ($process.ExitCode -ne 0 -or $result.failed -or $result.notRun -or $result.tests.fullTestPath -notcontains 'PillowCapture.Rest') {
    throw "Rest capture assertions failed. See $index."
}
