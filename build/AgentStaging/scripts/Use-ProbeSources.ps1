# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.
<#
.SYNOPSIS
Switches a WinUI-Staging-Probe job's product sources to the probed commit, keeping build\AgentStaging at the commit the
run was queued on.

.DESCRIPTION
Probe runs are queued on the staging head, so the pipeline YAML, the staging templates and the agentstaging tools are
current; only the product being built and tested comes from the probed commit. The commit must be the checked-out
commit or one of its ancestors (a commit already on staging). Windows PowerShell 5.1 compatible.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$Sha,
    [string]$RepoDir = '.'
)

$ErrorActionPreference = 'Stop'

function Set-InfraReason([string]$reason)
{
    # Read by Write-LegResult.ps1: the job's failure is infrastructure, not a build error in the probed commit.
    Write-Host "##vso[task.setvariable variable=STAGING_INFRA_REASON]$reason"
}

function Invoke-Git
{
    # Windows PowerShell turns redirected native stderr into errors; rely on the exit code instead.
    $ErrorActionPreference = 'Continue'
    $output = & git -C $RepoDir @args 2>&1 | ForEach-Object { "$_" }
    if ($LASTEXITCODE -ne 0) { throw "git $($args -join ' ') failed ($LASTEXITCODE): $($output -join "`n")" }
    $output
}

try
{
    $tools = ([string](Invoke-Git rev-parse HEAD)).Trim()
    $target = ''
    try { $target = [string](Invoke-Git rev-parse --verify --quiet "$Sha^{commit}") } catch { }
    if (-not $target)
    {
        Invoke-Git fetch --quiet --no-tags origin $Sha | Out-Null
        $target = [string](Invoke-Git rev-parse --verify "$Sha^{commit}")
    }
    $target = $target.Trim()

    try { Invoke-Git merge-base --is-ancestor $target $tools | Out-Null }
    catch { throw "Probe commit $target is not $tools or one of its ancestors; probes only build staging commits." }

    if ($target -eq $tools)
    {
        Write-Host "The probed commit $target is the checked-out commit."
        return
    }

    Invoke-Git -c advice.detachedHead=false checkout --quiet --force --detach $target | Out-Null
    Invoke-Git checkout $tools -- build/AgentStaging | Out-Null
}
catch
{
    Set-InfraReason "could not switch to the probed commit's sources: $($_.Exception.Message -replace '[\r\n]+', ' ')"
    throw
}
try { Invoke-Git submodule update --init --recursive | Out-Host }
catch
{
    Write-Host "##vso[task.logissue type=warning]Submodules could not be updated to $target; continuing with the checked-out submodules."
}
Write-Host "Product sources at $target; build\AgentStaging at $tools."
