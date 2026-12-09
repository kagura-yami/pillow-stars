[CmdletBinding()]
param(
    [string]$ProjectRoot = 'C:\Dev\Projects\PillowStars',
    [string]$EngineRoot = 'C:\Apps\UE\UE_5.6',
    [switch]$IncludeLocalAvatars,
    [ValidateSet('SpacePro', 'Pico4')][string]$Target = 'SpacePro'
)

$ErrorActionPreference = 'Stop'
$ProjectRoot = (Resolve-Path -LiteralPath $ProjectRoot).Path
$projectName = 'PillowStars.uproject'
$projectFile = Join-Path $ProjectRoot $projectName
$automationTool = Join-Path $EngineRoot 'Engine\Build\BatchFiles\RunUAT.bat'
if (!(Test-Path -LiteralPath $projectFile -PathType Leaf) -or !(Test-Path -LiteralPath $automationTool -PathType Leaf)) {
    throw 'Pass the Pillow Stars project root and an Unreal Engine installation with Android support.'
}

$projectSettings = Get-Content -LiteralPath (Join-Path $ProjectRoot 'Config\DefaultGame.ini') -Raw
$projectVersion = [regex]::Match($projectSettings, '(?m)^ProjectVersion=([0-9]+(?:\.[0-9]+)+)\s*$').Groups[1].Value
if (!$projectVersion) {
    throw 'ProjectVersion was missing from Config\DefaultGame.ini.'
}

$localContent = Join-Path $ProjectRoot 'Content\PillowStars\LocalAvatars'
if ($IncludeLocalAvatars) {
    if (!(Get-ChildItem -LiteralPath $localContent -Filter 'CompanionRig.uasset' -File -Recurse -ErrorAction SilentlyContinue)) {
        throw "Import companion models into $localContent before making a personal build."
    }
    $staging = Join-Path $ProjectRoot "Intermediate\LocalAvatars\$Target"
    $archive = Join-Path $ProjectRoot "Artifacts\Personal\$Target\$projectVersion"
}
else {
    $staging = Join-Path $ProjectRoot "Intermediate\$Target\arm64"
    $archive = if ($Target -eq 'SpacePro') { Join-Path $ProjectRoot "Artifacts\Android\SpacePro\$projectVersion" }
        else { Join-Path $ProjectRoot "Artifacts\Android\$projectVersion" }
}
New-Item -ItemType Directory -Path $staging -Force | Out-Null
Copy-Item -LiteralPath $projectFile -Destination $staging -Force

# A freshly synced source tree keeps each Android target's packaging and cooker inputs independent.
foreach ($directory in @('Config', 'Source', 'Content')) {
    $source = Join-Path $ProjectRoot $directory
    $destination = Join-Path $staging $directory
    $stagingPath = [IO.Path]::GetFullPath($staging).TrimEnd('\') + '\'
    if (![IO.Path]::GetFullPath($destination).StartsWith($stagingPath, [StringComparison]::OrdinalIgnoreCase)) {
        throw "Unexpected staging directory $destination."
    }
    foreach ($path in @((Join-Path $ProjectRoot 'Intermediate'), (Split-Path -Parent $staging), $staging, $destination)) {
        $entry = Get-Item -LiteralPath $path -Force -ErrorAction SilentlyContinue
        if ($entry -and ($entry.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw "Copy destination cannot use a reparse point at $path."
        }
    }
    $exclude = if ($directory -eq 'Content' -and !$IncludeLocalAvatars) { @('/XD', $localContent) } else { @() }
    & robocopy $source $destination /MIR /XJ /R:1 /W:1 /NFL /NDL /NJH /NJS /NP @exclude
    if ($LASTEXITCODE -gt 7) {
        throw "Copy failed for $directory with robocopy status $LASTEXITCODE."
    }
}

$stagedGameConfig = Join-Path $staging 'Config\DefaultGame.ini'
if ($IncludeLocalAvatars) {
    $publicRule = '+DirectoriesToNeverCook=(Path="/Game/PillowStars/LocalAvatars")'
    if (!$projectSettings.Contains($publicRule)) { throw 'Missing LocalAvatars packaging configuration.' }
    Set-Content -LiteralPath $stagedGameConfig -Encoding utf8NoBOM -Value (
        $projectSettings.Replace($publicRule, '+DirectoriesToAlwaysCook=(Path="/Game/PillowStars/LocalAvatars")'))
}

$stagedAndroidConfig = Join-Path $staging 'Config\Android\AndroidEngine.ini'
if ($Target -eq 'SpacePro') {
    $platformSettings = Get-Content -LiteralPath (Join-Path $ProjectRoot 'Config\Variants\SpacePro\AndroidEngine.ini') -Raw
    $variant = if ($IncludeLocalAvatars) { 'spacepro-personal' } else { 'spacepro' }
    $platformSettings += "`r`n[/Script/AndroidRuntimeSettings.AndroidRuntimeSettings]`r`nVersionDisplayName=$projectVersion-$variant`r`n"
    Set-Content -LiteralPath $stagedAndroidConfig -Value $platformSettings -Encoding UTF8
    Add-Content -LiteralPath $stagedGameConfig -Value "`r`n[PillowStars.OS6]`r`nEnabled=True`r`n" -Encoding UTF8
}
elseif ($IncludeLocalAvatars) {
    Add-Content -LiteralPath $stagedAndroidConfig -Value "`r`n[/Script/AndroidRuntimeSettings.AndroidRuntimeSettings]`r`nVersionDisplayName=$projectVersion-personal`r`n" -Encoding UTF8
}

$stagedProject = Join-Path $staging $projectName
& $automationTool BuildCookRun "-project=$stagedProject" -nop4 -targetplatform=Android -cookflavor=ASTC `
    -clientconfig=Development -build -cook -stage -pak -package -archive "-archivedirectory=$archive" `
    -unattended -utf8output -NoCompileUAT '-UbtArgs=-NoUBA -MaxParallelActions=3'
if ($LASTEXITCODE -ne 0) {
    throw "$Target APK build failed with status $LASTEXITCODE."
}
Get-ChildItem -LiteralPath $archive -Filter '*.apk' -File -Recurse
