[CmdletBinding()]
param(
    [string]$ProjectRoot = (Join-Path $PSScriptRoot '..'),
    [Parameter(Mandatory)][string]$EngineRoot,
    [switch]$RequireLocalAvatars,
    [switch]$SkipBuild
)

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path -LiteralPath $ProjectRoot).ProviderPath
$project = Join-Path $root 'PillowStars.uproject'
$editor = Join-Path $EngineRoot 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
if (!(Test-Path -LiteralPath $project -PathType Leaf) -or !(Test-Path -LiteralPath $editor -PathType Leaf)) {
    throw 'Provide the Pillow Stars project and an Unreal Engine installation.'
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
