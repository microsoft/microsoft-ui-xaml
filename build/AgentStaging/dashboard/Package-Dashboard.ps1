<#
.SYNOPSIS
    Packages the Staging Control Center (static web + Functions API) with the agentstaging package and config.
#>
param([Parameter(Mandatory)] [string] $OutputPath)

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot/../../..").Path
$out = New-Item -ItemType Directory -Force $OutputPath
Copy-Item -Recurse -Force "$PSScriptRoot/web" "$out/web"
Copy-Item -Recurse -Force "$PSScriptRoot/api" "$out/api"
$pkg = New-Item -ItemType Directory -Force "$out/api/agentstaging_pkg"
Copy-Item -Recurse -Force "$root/build/AgentStaging/agentstaging" "$pkg/agentstaging" -Exclude '__pycache__', 'tests'
$config = New-Item -ItemType Directory -Force "$pkg/repo/.github/agent-staging"
Copy-Item -Force "$root/.github/agent-staging/*.json" $config
Copy-Item -Force "$root/build/AgentStaging/scripts/agent_staging_checks.py" (New-Item -ItemType Directory -Force "$pkg/repo/build/AgentStaging/scripts")
Get-ChildItem -Recurse "$out" -Directory -Filter '__pycache__' | Remove-Item -Recurse -Force
Write-Host "Packaged dashboard to $out"
