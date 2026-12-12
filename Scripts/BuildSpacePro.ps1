[CmdletBinding()]
param(
    [string]$ProjectRoot = (Join-Path $PSScriptRoot '..'),
    [string]$EngineRoot = 'C:\Apps\UE\UE_5.6',
    [switch]$IncludeLocalAvatars
)

$ErrorActionPreference = 'Stop'
& (Join-Path $PSScriptRoot 'BuildAndroid.ps1') -Target SpacePro -ProjectRoot $ProjectRoot `
    -EngineRoot $EngineRoot -IncludeLocalAvatars:$IncludeLocalAvatars
