[CmdletBinding()]
param(
    [string]$ProjectRoot = (Join-Path $PSScriptRoot '..'),
    [Parameter(Mandatory)][string]$EngineRoot,
    [switch]$RequireLocalAvatars,
    [switch]$SkipBuild,
    [switch]$CaptureWoodland
)

$ErrorActionPreference = 'Stop'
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
$arguments = @(
    ('"{0}"' -f $project), '-game', '-NoHMD', '-RenderOffscreen', '-d3d12', '-nosound',
    '-unattended', '-nosplash', '-nop4', '-ExecCmds="Automation RunTests PillowStars"',
    '-TestExit="Automation Test Queue Empty"', ('-ReportExportPath="{0}"' -f $report), ('-abslog="{0}"' -f $log)
)
if ($RequireLocalAvatars) {
    $arguments += '-PillowRequireLocalAvatars'
}
if ($CaptureWoodland) {
    $arguments += '-PillowCaptureWoodland'
}
$process = Start-Process -FilePath $editor -ArgumentList $arguments -WindowStyle Hidden -Wait -PassThru
$index = Join-Path $report 'index.json'
if ($process.ExitCode -ne 0 -or !(Test-Path -LiteralPath $index -PathType Leaf)) {
    throw "Desktop automation exited with status $($process.ExitCode). See $log."
}
$result = Get-Content -LiteralPath $index -Raw -Encoding UTF8 | ConvertFrom-Json
if ($result.failed -or $result.notRun -or $result.tests.fullTestPath -notcontains 'PillowStars.Desktop.Session') {
    throw "Incomplete desktop run or test failure. See $index."
}
$result | Select-Object succeeded, succeededWithWarnings, failed, notRun
Write-Output $index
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
