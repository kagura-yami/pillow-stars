[CmdletBinding()]
param(
    [string]$ProjectRoot = (Join-Path $PSScriptRoot '..'),
    [string]$EngineRoot = 'C:\Apps\UE\UE_5.6',
    [switch]$IncludeLocalAvatars,
    [Parameter(Mandatory)][ValidateSet('SpacePro', 'Pico4')][string]$Target
)

$ErrorActionPreference = 'Stop'
$ProjectRoot = (Resolve-Path -LiteralPath $ProjectRoot).ProviderPath
$EngineRoot = (Resolve-Path -LiteralPath $EngineRoot).ProviderPath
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

$publicRule = '+DirectoriesToNeverCook=(Path="/Game/PillowStars/LocalAvatars")'
if (($projectSettings -split '\r?\n') -cnotcontains $publicRule) {
    throw 'Missing LocalAvatars packaging exclusion in Config\DefaultGame.ini.'
}
$engineSettings = Get-Content -LiteralPath (Join-Path $ProjectRoot 'Config\DefaultEngine.ini') -Raw
$storeVersion = [regex]::Match($engineSettings, '(?m)^StoreVersion=([1-9][0-9]*)\s*$').Groups[1].Value
if (!$storeVersion) {
    throw 'Missing or invalid StoreVersion in Config\DefaultEngine.ini.'
}

$privateAssets = 'Content\PillowStars\LocalAvatars'
$localContent = Join-Path $ProjectRoot $privateAssets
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
# Check the destination before creating or overwriting anything in the isolated tree.
$inputDirectories = @('Config', 'Source', 'Content')
$stagedProject = Join-Path $staging $projectName
$destinations = @((Join-Path $ProjectRoot 'Intermediate'), (Split-Path -Parent $staging), $staging, $stagedProject)
foreach ($directory in $inputDirectories) {
    $destinations += Join-Path $staging $directory
}
foreach ($path in $destinations) {
    $entry = Get-Item -LiteralPath $path -Force -ErrorAction SilentlyContinue
    if ($entry -and ($entry.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Copy destination cannot use a reparse point at $path."
    }
}

New-Item -ItemType Directory -Path $staging -Force | Out-Null
Copy-Item -LiteralPath $projectFile -Destination $stagedProject -Force
foreach ($directory in $inputDirectories) {
    $source = Join-Path $ProjectRoot $directory
    $destination = Join-Path $staging $directory
    $exclude = if ($directory -eq 'Content' -and !$IncludeLocalAvatars) { @('/XD', $localContent) } else { @() }
    & robocopy $source $destination /MIR /XJ /R:1 /W:1 /NFL /NDL /NJH /NJS /NP @exclude
    if ($LASTEXITCODE -gt 7) {
        throw "Copy failed for $directory with robocopy status $LASTEXITCODE."
    }
}

$stagedGameConfig = Join-Path $staging 'Config\DefaultGame.ini'
if ($IncludeLocalAvatars) {
    $projectSettings = $projectSettings.Replace($publicRule, '+DirectoriesToAlwaysCook=(Path="/Game/PillowStars/LocalAvatars")')
}
elseif (Test-Path -LiteralPath (Join-Path $staging $privateAssets)) {
    # /XD also protects excluded folders already present at the destination from /MIR.
    throw "Public staging contains private avatars at $staging\$privateAssets."
}

$stagedAndroidConfig = Join-Path $staging 'Config\Android\AndroidEngine.ini'
$versionName = $projectVersion
if ($Target -eq 'SpacePro') {
    $platformSettings = Get-Content -LiteralPath (Join-Path $staging 'Config\Variants\SpacePro\AndroidEngine.ini') -Raw
    $projectSettings += "`r`n[PillowStars.OS6]`r`nEnabled=True`r`n"
    $versionName += '-spacepro'
    $packageSettings = $platformSettings
}
else {
    $platformSettings = Get-Content -LiteralPath (Join-Path $ProjectRoot 'Config\Android\AndroidEngine.ini') -Raw
    $packageSettings = $engineSettings
}
if ($IncludeLocalAvatars) {
    $versionName += '-personal'
}
$packageName = [regex]::Match($packageSettings, '(?m)^PackageName=(\S+)\s*$').Groups[1].Value
$platformSettings += "`r`n[/Script/AndroidRuntimeSettings.AndroidRuntimeSettings]`r`nVersionDisplayName=$versionName`r`n"
[IO.File]::WriteAllText($stagedAndroidConfig, $platformSettings)
[IO.File]::WriteAllText($stagedGameConfig, $projectSettings)

& $automationTool BuildCookRun "-project=$stagedProject" -nop4 -targetplatform=Android -cookflavor=ASTC `
    -clientconfig=Development -build -cook -stage -pak -package -archive "-archivedirectory=$archive" `
    -unattended -utf8output -NoCompileUAT '-UbtArgs=-NoUBA -MaxParallelActions=3'
if ($LASTEXITCODE -ne 0) {
    throw "$Target APK build failed with status $LASTEXITCODE."
}

$binaries = Join-Path $staging 'Binaries\Android'
$packageInfo = Get-Content -LiteralPath (Join-Path $binaries 'packageInfo.txt') -TotalCount 3
if (!$packageName -or $packageInfo[0] -cne $packageName -or $packageInfo[1] -ne $storeVersion -or $packageInfo[2] -cne $versionName) {
    throw "Unexpected Android package. Expected $packageName, build $storeVersion, $versionName."
}
$builtApk = Join-Path $binaries 'PillowStars-arm64.apk'
$builtHash = (Get-FileHash -LiteralPath $builtApk).Hash
$candidates = @(Join-Path $archive 'PillowStars-arm64.apk')
if ($IncludeLocalAvatars) {
    # UAT can keep the cook-flavor directory in personal archives. Only
    # accept the current build if an older copy exists in the other layout.
    $candidates += Join-Path $archive 'Android_ASTC\PillowStars-arm64.apk'
}
$apk = $candidates | Where-Object {
    (Test-Path -LiteralPath $_ -PathType Leaf) -and (Get-FileHash -LiteralPath $_).Hash -eq $builtHash
} | Select-Object -First 1 | ForEach-Object { Get-Item -LiteralPath $_ }
if (!$apk -or !$apk.Length) {
    throw "Archived APK differs from the $Target build at $builtApk."
}
$apk
