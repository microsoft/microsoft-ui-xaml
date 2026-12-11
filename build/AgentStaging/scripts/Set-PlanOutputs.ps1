# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.
<#
.SYNOPSIS
Turns a staging validation plan (or a selector list) into pipeline output variables for later stages.

.DESCRIPTION
Plan contract (written by `python -m agentstaging validation-plan`):
  { "run": true|false, "reason": "...", "headSha": "<sha>", "lkgSha": "<sha>",
    "selectors": ["<TAEF selector>", ...], "window": [StagingCommit, ...] }
When `selectors` is absent, the union of window[*].tests is used.

A selector that starts with '@', '(' or 'NOT' is used as a TAEF query expression; anything else is a test name and
becomes @Name='<selector>'. Selectors are OR-ed together.

Sets output variables (use a step named `plan` in job PlanJob):
  run              true|false
  changeTests      true when there is at least one selector
  changeTestsQuery the TAEF query for the change-specific tests
  selectorCount    number of selectors
  bvtQuery         TAEF query for the BVT (@BVT='True' minus quarantined tests from test/bvt/bvt-manifest.json)
#>
[CmdletBinding()]
param(
    [string]$PlanFile = '',
    # Alternative to -PlanFile: selectors separated by ';' or new lines (the probe pipeline).
    [string]$Selectors = '',
    [switch]$NoOutput
)

$ErrorActionPreference = 'Stop'

function ConvertTo-TaefQuery([string[]]$list)
{
    $terms = foreach ($selector in $list)
    {
        $s = $selector.Trim()
        if (-not $s) { continue }
        if ($s.Contains('"')) { throw "Selector must not contain double quotes: $s" }
        if ($s -match '^(@|\(|NOT\b)') { "($s)" }
        else
        {
            if ($s.Contains("'")) { throw "Test name must not contain a single quote: $s" }
            "@Name='$s'"
        }
    }
    $terms = @($terms | Select-Object -Unique)
    if ($terms.Count -eq 0) { return '' }
    '(' + ($terms -join ' OR ') + ')'
}

$run = $true
$bvtQuery = "@BVT='True'"
$reason = ''
$list = @()
if ($PlanFile)
{
    $plan = Get-Content -LiteralPath $PlanFile -Raw | ConvertFrom-Json
    $run = [bool]$plan.run
    if ($plan.PSObject.Properties['reason']) { $reason = [string]$plan.reason }
    if ($plan.PSObject.Properties['bvtQuery'] -and $plan.bvtQuery) { $bvtQuery = [string]$plan.bvtQuery }
    if ($plan.PSObject.Properties['selectors'] -and $null -ne $plan.selectors) { $list = @($plan.selectors) }
    elseif ($plan.PSObject.Properties['window'])
    {
        $list = @($plan.window | ForEach-Object { if ($_.PSObject.Properties['tests']) { @($_.tests) } })
    }
}
else
{
    $list = @($Selectors -split "[;`r`n]+")
}

$query = ConvertTo-TaefQuery $list
$count = @($list | Where-Object { $_ -and $_.Trim() } | Select-Object -Unique).Count
$changeTests = if ($run -and $query) { 'true' } else { 'false' }

Write-Host "run=$run reason='$reason' selectors=$count"
Write-Host "changeTestsQuery=$query"
if (-not $NoOutput)
{
    Write-Host "##vso[task.setvariable variable=run;isOutput=true]$($run.ToString().ToLowerInvariant())"
    Write-Host "##vso[task.setvariable variable=changeTests;isOutput=true]$changeTests"
    Write-Host "##vso[task.setvariable variable=changeTestsQuery;isOutput=true]$query"
    Write-Host "##vso[task.setvariable variable=selectorCount;isOutput=true]$count"
    Write-Host "##vso[task.setvariable variable=bvtQuery;isOutput=true]$bvtQuery"
}
[pscustomobject]@{ run = $run; changeTests = $changeTests; changeTestsQuery = $query; selectorCount = $count; bvtQuery = $bvtQuery }
