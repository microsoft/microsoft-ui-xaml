# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.
<#
.SYNOPSIS
Queues WinUI-Staging-Probe runs for the first probe targets in probe.json (written by `agentstaging probe-plan`).

.DESCRIPTION
probe.json contract: { "probes": [ { "sha": "<commit>", "tests": ["<selector>", ...] | "<a;b>",
"archs": "x64fre" | "arm64fre" | "x64fre,arm64fre" | ["x64fre", ...], "includeScenarioTests": false } ] }
(a top-level list of probes is also accepted). Each run is queued on the staging head (-Branch) with the probe commit as
the sha parameter, so the probe uses the current pipeline and tools (see Use-ProbeSources.ps1). Runs are queued through
the Pipelines REST API with SYSTEM_ACCESSTOKEN; the build service identity needs 'Queue builds' on the probe pipeline.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$ProbeFile,
    [Parameter(Mandatory = $true)]
    [string]$IncidentId,
    [int]$MaxProbes = 3,
    [int]$ProbePipelineId = 0,
    [string]$ProbePipelineName = 'WinUI-Staging-Probe',
    [string]$Branch = 'refs/heads/staging/agentic_signoff',
    [string]$CollectionUri = $env:SYSTEM_COLLECTIONURI,
    [string]$Project = $env:SYSTEM_TEAMPROJECT,
    [switch]$WhatIf
)

$ErrorActionPreference = 'Stop'

function Get-ProbeRequests([object]$Plan, [int]$Max)
{
    $items = if ($Plan -is [System.Array]) { $Plan } elseif ($Plan.PSObject.Properties['probes']) { @($Plan.probes) } else { @() }
    foreach ($item in @($items | Select-Object -First $Max))
    {
        if (-not $item.sha) { throw 'A probe entry has no sha.' }
        $tests = @($item.tests) -join ';'
        if (-not $tests) { throw "Probe $($item.sha) has no tests." }
        $archs = if ($item.PSObject.Properties['archs'] -and $item.archs) { @($item.archs) -join ',' } else { 'x64fre' }
        if ($archs -eq 'arm64fre,x64fre') { $archs = 'x64fre,arm64fre' }
        $scenario = $false
        if ($item.PSObject.Properties['includeScenarioTests']) { $scenario = [bool]$item.includeScenarioTests }
        [pscustomobject]@{ sha = [string]$item.sha; tests = $tests; archs = $archs; includeScenarioTests = $scenario }
    }
}

if ($MyInvocation.InvocationName -eq '.') { return }

$plan = Get-Content -LiteralPath $ProbeFile -Raw | ConvertFrom-Json
$requests = @(Get-ProbeRequests $plan $MaxProbes)
if ($requests.Count -eq 0)
{
    Write-Host 'probe.json has no probe targets; nothing to queue.'
    return
}

$headers = @{ Authorization = "Bearer $env:SYSTEM_ACCESSTOKEN"; 'Content-Type' = 'application/json' }
$base = "$($CollectionUri.TrimEnd('/'))/$([uri]::EscapeDataString($Project))/_apis"
if (-not $ProbePipelineId -and -not $WhatIf)
{
    $defs = Invoke-RestMethod -Headers $headers -Uri "$base/build/definitions?name=$([uri]::EscapeDataString($ProbePipelineName))&api-version=7.1"
    if (-not $defs.value) { throw "Pipeline '$ProbePipelineName' was not found." }
    $ProbePipelineId = $defs.value[0].id
}

foreach ($request in $requests)
{
    $body = @{
        resources          = @{ repositories = @{ self = @{ refName = $Branch } } }
        templateParameters = @{
            incidentId           = $IncidentId
            sha                  = $request.sha
            tests                = $request.tests
            archs                = $request.archs
            includeScenarioTests = $request.includeScenarioTests.ToString().ToLowerInvariant()
        }
    } | ConvertTo-Json -Depth 6
    if ($WhatIf)
    {
        Write-Host "Would queue probe for $($request.sha): $body"
        continue
    }
    $run = Invoke-RestMethod -Method Post -Headers $headers -Body $body -Uri "$base/pipelines/$ProbePipelineId/runs?api-version=7.1"
    Write-Host "Queued probe run $($run.id) for $($request.sha) ($($request.archs)): $($run._links.web.href)"
}
