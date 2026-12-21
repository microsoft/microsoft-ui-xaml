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
    # From the environment so pipeline parameters are never script text.
    [string]$Sha = $env:PROBE_SHA,
    [string]$RepoDir = '.'
)

$ErrorActionPreference = 'Stop'

function Set-InfraReason([string]$reason)
{
    # Read by Write-LegResult.ps1: the job's failure is infrastructure, not a build error in the probed commit.
    Write-Host "##vso[task.setvariable variable=STAGING_INFRA_REASON]$reason"
}

$Sha = "$Sha".Trim().ToLowerInvariant()
if ($Sha -notmatch '^[0-9a-f]{40}$')
{
    Set-InfraReason 'the probe commit is not a full commit id'
    throw 'The probe commit must be a full 40-character commit id.'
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
    # Fail closed: building with a submodule from another commit would record a result against the wrong sources.
    Invoke-Git submodule update --init --recursive | Out-Host
}
catch
{
    Set-InfraReason "could not switch to the probed commit's sources: $($_.Exception.Message -replace '[\r\n]+', ' ')"
    throw
}
Write-Host "Product sources at $target; build\AgentStaging at $tools."
