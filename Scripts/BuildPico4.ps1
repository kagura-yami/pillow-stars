[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [string]$EngineRoot,

    [string]$ProjectRoot = (Join-Path $PSScriptRoot '..'),

    [switch]$IncludeLocalAvatars
)

$ErrorActionPreference = 'Stop'
if ($IncludeLocalAvatars) {
    & (Join-Path $PSScriptRoot 'BuildSpacePro.ps1') -ProjectRoot $ProjectRoot -EngineRoot $EngineRoot -Target Pico4 -IncludeLocalAvatars
    return
}
$projectRootPath = (Resolve-Path -LiteralPath $ProjectRoot).ProviderPath
$engineRootPath = (Resolve-Path -LiteralPath $EngineRoot).ProviderPath
$projectFile = Join-Path $projectRootPath 'PillowStars.uproject'
$automationTool = Join-Path $engineRootPath 'Engine\Build\BatchFiles\RunUAT.bat'
if (!(Test-Path -LiteralPath $projectFile -PathType Leaf) -or !(Test-Path -LiteralPath $automationTool -PathType Leaf)) {
    throw 'Pass the Pillow Stars project root and an Unreal Engine 5.6 installation with Android support.'
}

$projectSettings = Get-Content -LiteralPath (Join-Path $projectRootPath 'Config\DefaultGame.ini') -Raw
$version = [regex]::Match($projectSettings, '(?m)^ProjectVersion=([0-9]+(?:\.[0-9]+)+)\s*$').Groups[1].Value
if (!$version) {
    throw 'ProjectVersion was missing from Config\DefaultGame.ini.'
}

$archive = Join-Path $projectRootPath "Artifacts\Android\$version"
& $automationTool BuildCookRun "-project=$projectFile" -nop4 -targetplatform=Android -cookflavor=ASTC `
    -clientconfig=Development -build -cook -stage -pak -package -archive "-archivedirectory=$archive" `
    -unattended -utf8output -NoCompileUAT '-UbtArgs=-NoUBA -MaxParallelActions=3'
if ($LASTEXITCODE -ne 0) {
    throw "PICO 4 APK build failed with status $LASTEXITCODE."
}
Get-Item -LiteralPath (Join-Path $archive 'PillowStars-arm64.apk')
