[CmdletBinding()]
param(
    [string]$ProjectRoot = (Join-Path $PSScriptRoot '..'),
    [string]$EngineRoot = 'C:\Apps\UE\UE_5.6',
    [ValidateSet('Victoria','Eku','Chiffon','Lime','Chocolat')][string]$Avatar = 'Victoria',
    [switch]$SkipBuild,
    [switch]$ProfileView,
    [switch]$Bend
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

$Avatar = $Avatar.Substring(0,1).ToUpperInvariant() + $Avatar.Substring(1).ToLowerInvariant()
$prefix = if ($Bend) { 'ApproachBend' } else { 'Approach' }
$name = if ($ProfileView) { "${prefix}Profile-$Avatar" } else { "$prefix-$Avatar" }
$frameCount = if ($Bend) { 330 } else { 270 }
$report = Join-Path $root ("Saved\DesktopReports\$name-" + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
New-Item -ItemType Directory -Path $report | Out-Null
$log = Join-Path $report 'Capture.log'
$arguments = @(
    ('"{0}"' -f $project), '-game', '-NoHMD', '-RenderOffscreen', '-d3d12', '-nosound',
    '-unattended', '-nosplash', '-nop4', '-NoSaveConfig', "-PillowApproachAvatar=$Avatar",
    '-ExecCmds="Automation RunTests PillowCapture.Approach"', '-TestExit="Automation Test Queue Empty"',
    ('-ReportExportPath="{0}"' -f $report), ('-abslog="{0}"' -f $log)
)
if ($ProfileView) { $arguments += '-PillowApproachProfile' }
if ($Bend) { $arguments += '-PillowApproachBend' }
$start = Get-Date
$process = Start-Process -FilePath $editor -ArgumentList $arguments -WindowStyle Hidden -Wait -PassThru
$index = Join-Path $report 'index.json'
if (!(Test-Path -LiteralPath $index)) { throw "No automation report. See $log." }
$result = Get-Content -LiteralPath $index -Raw -Encoding UTF8 | ConvertFrom-Json
$checks = Join-Path $root 'Saved\DesktopChecks'
$raw = Join-Path $checks "$name.bgra"
$trace = Join-Path $checks "$name.csv"
$bind = Join-Path $checks "$name-bind.csv"
$stream = Get-Item -LiteralPath $raw -ErrorAction SilentlyContinue
$samples = Get-Item -LiteralPath $trace -ErrorAction SilentlyContinue
$reference = Get-Item -LiteralPath $bind -ErrorAction SilentlyContinue
if (!$stream -or !$samples -or $stream.LastWriteTime -lt $start -or $samples.LastWriteTime -lt $start -or
    !$reference -or $reference.LastWriteTime -lt $start -or @(Import-Csv -LiteralPath $bind).Count -ne 1 -or
    $stream.Length -ne ($frameCount * 1024L * 640 * 4) -or @(Import-Csv -LiteralPath $trace).Count -ne $frameCount) {
    throw "Incomplete approach capture. See $index."
}

# Preserve the video and matching joint samples even if a pose assertion failed.
$video = Join-Path $report "$name.mp4"
Copy-Item -LiteralPath $trace,$bind -Destination $report
& ffmpeg -nostdin -v error -f rawvideo -pixel_format bgra -video_size 1024x640 -framerate 30 -i $raw -an -c:v libx264 -threads 4 -preset fast -crf 14 -pix_fmt yuv420p -movflags +faststart $video
if ($LASTEXITCODE -ne 0) { throw "Encoding failed. Raw frames retained at $raw." }
$frames = & ffprobe -v error -select_streams v:0 -count_frames -show_entries stream=nb_read_frames -of csv=p=0 $video
if ($LASTEXITCODE -ne 0 -or $frames -ne [string]$frameCount) { throw "Incomplete video. Raw frames retained at $raw." }
Remove-Item -LiteralPath $raw
Write-Output $video
if ($process.ExitCode -ne 0 -or $result.failed -or $result.notRun -or $result.tests.fullTestPath -notcontains 'PillowCapture.Approach') {
    throw "Approach capture assertions failed. See $index."
}
