[CmdletBinding()]
param(
    [string]$ProjectRoot = (Join-Path $PSScriptRoot '..'),
    [string]$EngineRoot = 'C:\Apps\UE\UE_5.6',
    [switch]$SkipBuild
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

$report = Join-Path $root ('Saved\DesktopReports\Composition-' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
New-Item -ItemType Directory -Path $report | Out-Null
$log = Join-Path $report 'Capture.log'
$arguments = @(
    ('"{0}"' -f $project), '-game', '-NoHMD', '-RenderOffscreen', '-d3d12', '-nosound',
    '-unattended', '-nosplash', '-nop4', '-NoSaveConfig',
    '-ExecCmds="Automation RunTests PillowCapture.Composition"', '-TestExit="Automation Test Queue Empty"',
    ('-ReportExportPath="{0}"' -f $report), ('-abslog="{0}"' -f $log)
)
$start = Get-Date
$process = Start-Process -FilePath $editor -ArgumentList $arguments -WindowStyle Hidden -Wait -PassThru
$index = Join-Path $report 'index.json'
if (!(Test-Path -LiteralPath $index)) { throw "No automation report. See $log." }
$result = Get-Content -LiteralPath $index -Raw -Encoding UTF8 | ConvertFrom-Json
$checks = Join-Path $root 'Saved\DesktopChecks'
$raw = Join-Path $checks 'Composition.bgra'
$trace = Join-Path $checks 'Composition.csv'
$files = @($trace)
foreach ($view in 'Front','Turn','Side','Dim') {
    $files += Join-Path $checks "Composition$view.png"
    $files += Join-Path $checks "Composition${view}Bare.png"
}
foreach ($path in ($files + $raw)) {
    $file = Get-Item -LiteralPath $path -ErrorAction SilentlyContinue
    if (!$file -or !$file.Length -or $file.LastWriteTime -lt $start) { throw "Missing $path. See $index." }
}
if ((Get-Item -LiteralPath $raw).Length -ne (160L * 1440 * 1152 * 4) -or @(Import-Csv -LiteralPath $trace).Count -ne 160) {
    throw "Incomplete bedside capture. See $index."
}
Copy-Item -LiteralPath $files -Destination $report
$video = Join-Path $report 'Composition.mp4'
& ffmpeg -nostdin -v error -f rawvideo -pixel_format bgra -video_size 1440x1152 -framerate 20 -i $raw -an -c:v libx264 -threads 4 -preset fast -crf 14 -pix_fmt yuv420p -movflags +faststart $video
if ($LASTEXITCODE -ne 0) { throw "Encoding failed. Raw frames retained at $raw." }
$frames = & ffprobe -v error -select_streams v:0 -count_frames -show_entries stream=nb_read_frames -of csv=p=0 $video
if ($LASTEXITCODE -ne 0 -or $frames -ne '160') { throw "Incomplete video. Raw frames retained at $raw." }
Remove-Item -LiteralPath $raw
Write-Output $video
if ($process.ExitCode -ne 0 -or $result.failed -or $result.notRun -or $result.tests.fullTestPath -notcontains 'PillowCapture.Composition') {
    throw "Composition capture assertions failed. See $index."
}
