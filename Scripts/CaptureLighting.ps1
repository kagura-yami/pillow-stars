[CmdletBinding()]
param(
    [string]$ProjectRoot = (Join-Path $PSScriptRoot '..'),
    [string]$EngineRoot = 'C:\Apps\UE\UE_5.6',
    [ValidateSet('Victoria','Eku','Chiffon','Lime','Chocolat')][string]$Avatar = 'Victoria',
    [string]$OutputDir,
    [switch]$SkipBuild
)

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path -LiteralPath $ProjectRoot).ProviderPath
$project = Join-Path $root 'PillowStars.uproject'
$editor = Join-Path $EngineRoot 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
Get-Item -LiteralPath $project,$editor | Out-Null
if (!$SkipBuild) {
    $build = Join-Path $EngineRoot 'Engine\Build\BatchFiles\Build.bat'
    & $build PillowStarsEditor Win64 Development "-Project=$project" -NoUBA -MaxParallelActions=3 -WaitMutex
    if ($LASTEXITCODE -ne 0) { throw "Desktop build failed with status $LASTEXITCODE." }
}

$Avatar = $Avatar.Substring(0,1).ToUpperInvariant() + $Avatar.Substring(1).ToLowerInvariant()
if (!$OutputDir) {
    $OutputDir = Join-Path $root ("Saved\DesktopReports\Lighting-$Avatar-" + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
}
$report = (New-Item -ItemType Directory -Path $OutputDir -Force).FullName
$log = Join-Path $report 'Capture.log'
$arguments = @(
    ('"{0}"' -f $project), '-game', '-NoHMD', '-RenderOffscreen', '-d3d12', '-nosound',
    # All views render within a single automation tick, before streaming catches up.
    '-unattended', '-nosplash', '-nop4', '-NoSaveConfig', '-NoTextureStreaming', "-PillowLightAvatar=$Avatar",
    '-ExecCmds="Automation RunTests PillowCapture.Lighting"', '-TestExit="Automation Test Queue Empty"',
    ('-ReportExportPath="{0}"' -f $report), ('-abslog="{0}"' -f $log)
)
$start = Get-Date
$process = Start-Process -FilePath $editor -ArgumentList $arguments -WindowStyle Hidden -Wait -PassThru
$index = Join-Path $report 'index.json'
if (!(Test-Path -LiteralPath $index) -or (Get-Item -LiteralPath $index).LastWriteTime -lt $start) {
    throw "No current automation report. See $log."
}
$result = Get-Content -LiteralPath $index -Raw -Encoding UTF8 | ConvertFrom-Json
$checks = Join-Path $root "Saved\DesktopChecks\Lighting\$Avatar"
foreach ($shot in 'Front','Side','Side-bare','Face','Warm','Night','Reverse','Dim','Rest','Rest-bare','Feet','Feet-bare') {
    $file = Get-Item -LiteralPath (Join-Path $checks "$shot.png") -ErrorAction SilentlyContinue
    if (!$file -or !$file.Length -or $file.LastWriteTime -lt $start) {
        throw "Missing or stale lighting capture $shot. See $index."
    }
    Copy-Item -LiteralPath $file.FullName -Destination $report
}
if ($process.ExitCode -ne 0 -or $result.failed -or $result.notRun -or $result.tests.fullTestPath -notcontains 'PillowCapture.Lighting') {
    throw "Lighting capture assertions failed. See $index."
}
Write-Output $report
