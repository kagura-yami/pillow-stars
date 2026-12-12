[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [string]$EngineRoot,

    [string]$ProjectRoot = (Join-Path $PSScriptRoot '..'),

    [switch]$IncludeLocalAvatars
)

$ErrorActionPreference = 'Stop'
& (Join-Path $PSScriptRoot 'BuildAndroid.ps1') -Target Pico4 -ProjectRoot $ProjectRoot `
    -EngineRoot $EngineRoot -IncludeLocalAvatars:$IncludeLocalAvatars
