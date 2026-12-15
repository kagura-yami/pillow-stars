[CmdletBinding()]
param(
    [string]$ProjectRoot = (Join-Path $PSScriptRoot '..'),
    [string]$EngineRoot = 'C:\Apps\UE\UE_5.6',
    [ValidateSet('Victoria','Eku','Lime','Chiffon','Chocolat')]
    [string]$Avatar = 'Victoria',
    [switch]$Reading,
    [switch]$Dialogue,
    [switch]$Social,
    [switch]$QuarterView,
    [switch]$Idle,
    [switch]$Life,
    [switch]$Evening,
    [ValidateRange(1,2147483647)][int]$LifeSeed = 9307,
    [switch]$Faces,
    [switch]$SkipBuild
)

$ErrorActionPreference = 'Stop'
if ($QuarterView -and !$Social) { throw 'QuarterView requires Social.' }
if ($Reading -and $Avatar -ne 'Victoria') { throw 'The reading capture uses Victoria only.' }
if ([int]$Reading.IsPresent + [int]$Dialogue.IsPresent + [int]$Social.IsPresent + [int]$Idle.IsPresent + [int]$Life.IsPresent + [int]$Faces.IsPresent + [int]$Evening.IsPresent -gt 1) {
    throw 'Choose only one of reading, dialogue, social, idle, life, evening or faces.'
}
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
$name = if ($Social) { "Social-$Avatar" } elseif ($Faces) { "Faces-$Avatar" } elseif ($Reading) { "Reading-$Avatar" } elseif ($Dialogue) { "Dialogue-$Avatar" } elseif ($Idle) { "Idle-$Avatar" } elseif ($Life) { "Life-$Avatar" } else { "Expressions-$Avatar" }
if ($QuarterView) { $name = "Quarter-$Avatar" }
if ($Evening) { $name = 'Evening' }
$testName = if ($Evening) { 'PillowCapture.Evening' } else { 'PillowCapture.Expressions' }
$report = Join-Path $root ("Saved\DesktopReports\$name-" + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
New-Item -ItemType Directory -Path $report | Out-Null
$log = Join-Path $report 'Capture.log'
$arguments = @(
    ('"{0}"' -f $project), '-game', '-NoHMD', '-RenderOffscreen', '-d3d12', '-nosound',
    '-unattended', '-nosplash', '-nop4', '-NoSaveConfig', "-PillowExpressionAvatar=$Avatar",
    ('-ExecCmds="Automation RunTests {0}"' -f $testName), '-TestExit="Automation Test Queue Empty"',
    ('-ReportExportPath="{0}"' -f $report), ('-abslog="{0}"' -f $log)
)
if ($Reading) { $arguments += '-PillowReading' }
if ($Dialogue) { $arguments += '-PillowDialogue' }
if ($Social) { $arguments += '-PillowSocial' }
if ($QuarterView) { $arguments += '-PillowQuarterView' }
if ($Idle) { $arguments += '-PillowIdle' }
if ($Life) { $arguments += @('-PillowLife', "-PillowLifeSeed=$LifeSeed") }
if ($Faces) { $arguments += '-PillowFaces' }
$start = Get-Date
$process = Start-Process -FilePath $editor -ArgumentList $arguments -WindowStyle Hidden -Wait -PassThru
$index = Join-Path $report 'index.json'
if (!(Test-Path -LiteralPath $index)) { throw "No automation report. See $log." }
$result = Get-Content -LiteralPath $index -Raw -Encoding UTF8 | ConvertFrom-Json
$checks = Join-Path $root 'Saved\DesktopChecks'
$raw = Join-Path $checks "$name.bgra"
$trace = Join-Path $checks "$name.csv"
$stream = Get-Item -LiteralPath $raw -ErrorAction SilentlyContinue
$expectedFrames = if ($Life -or $Evening) { 720 } elseif ($Social) { 360 } else { 280 }
$samples = Get-Item -LiteralPath $trace -ErrorAction SilentlyContinue
if (!$stream -or !$samples -or $stream.LastWriteTime -lt $start -or $samples.LastWriteTime -lt $start -or
    $stream.Length -ne ($expectedFrames * 960L * 640 * 4) -or @(Import-Csv -LiteralPath $trace).Count -ne $expectedFrames) {
    throw "Incomplete portrait capture. See $index."
}

# Keep a reviewable video and the timing trace even if an expression assertion failed.
$video = Join-Path $report "$name.mp4"
Copy-Item -LiteralPath $trace -Destination $report
& ffmpeg -nostdin -v error -f rawvideo -pixel_format bgra -video_size 960x640 -framerate 20 -i $raw -an -c:v libx264 -threads 4 -preset fast -crf 14 -pix_fmt yuv420p -movflags +faststart $video
if ($LASTEXITCODE -ne 0) { throw "Encoding failed. Raw frames retained at $raw." }
$frames = & ffprobe -v error -select_streams v:0 -count_frames -show_entries stream=nb_read_frames -of csv=p=0 $video
if ($LASTEXITCODE -ne 0 -or $frames -ne [string]$expectedFrames) { throw "Incomplete video. Raw frames retained at $raw." }
Remove-Item -LiteralPath $raw
Write-Output $video
if ($process.ExitCode -ne 0 -or $result.failed -or $result.notRun -or $result.tests.fullTestPath -notcontains $testName) {
    throw "Expression capture assertions failed. See $index."
}
