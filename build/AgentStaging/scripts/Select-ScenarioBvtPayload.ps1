# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.
<#
.SYNOPSIS
Trims a ScenarioTestSuite payload to the scenario apps that the scenario tests in the BVT manifest need (WI-33).

.DESCRIPTION
Reads test\bvt\bvt-manifest.json, finds the ScenarioTestSuite tests, maps each test class to its scenario app package
and deletes every other scenario app package (.msix/.msixbundle) from <PayloadDir>\Test. Dependency packages (.appx),
test binaries and scripts are kept. A test class with no known app keeps the full payload (fail safe).
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$Manifest,
    [Parameter(Mandatory = $true)]
    [string]$PayloadDir
)

$ErrorActionPreference = 'Stop'

# Test class -> scenario app package name (controls\test\MUXControls.Test\ScenarioAppTests).
$appsByClass = @{
    'WinUICsDesktopSampleAppTests'                 = @('WinUICsDesktopSampleApp')
    'WinUICppDesktopSampleAppTests'                = @('WinUICppDesktopSampleApp')
    'WinUICppIslandsSampleAppTests'                = @('WinUICppIslandsSampleApp')
    'DisableXamlGeneratedMainCsAppTests'           = @('DisableXamlGeneratedMainCs')
    'DisableXamlGeneratedMainNoCtorCsAppTests'     = @('DisableXamlGeneratedMainNoCtorCs')
    'DisableXamlGeneratedMainCppAppTests'          = @('DisableXamlGeneratedMainCpp')
    'DisableXamlGeneratedMainNoCtorCppAppTests'    = @('DisableXamlGeneratedMainNoCtorCpp')
    'WinUIGalleryDesktopTests'                     = @('WinUIGallery')
}

$data = Get-Content -LiteralPath $Manifest -Raw | ConvertFrom-Json
$scenarioTests = @($data.tests | Where-Object { $_.sourceSuite -like 'ScenarioTestSuite*' })
if ($scenarioTests.Count -eq 0)
{
    Write-Host 'The BVT has no scenario tests; keeping the payload unchanged.'
    return
}

$needed = New-Object System.Collections.Generic.HashSet[string]
foreach ($test in $scenarioTests)
{
    $parts = $test.name -split '\.'
    $class = $parts[$parts.Count - 2]
    if (-not $appsByClass.ContainsKey($class))
    {
        Write-Host "##vso[task.logissue type=warning]No scenario app mapping for '$class'; keeping the full scenario payload."
        return
    }
    foreach ($app in $appsByClass[$class]) { [void]$needed.Add($app) }
}
Write-Host "Scenario apps needed by the BVT: $(@($needed) -join ', ')"

$testDir = Join-Path $PayloadDir 'Test'
$packages = @(Get-ChildItem -LiteralPath $testDir -File -ErrorAction SilentlyContinue |
    Where-Object { $_.Extension -in '.msix', '.msixbundle' })
foreach ($package in $packages)
{
    $keep = $false
    foreach ($app in $needed)
    {
        if ($package.BaseName -eq $app -or $package.Name -like "$($app)_*") { $keep = $true; break }
    }
    if ($keep) { Write-Host "Keeping $($package.Name)" }
    else
    {
        Write-Host "Removing $($package.Name)"
        Remove-Item -LiteralPath $package.FullName -Force
    }
}

foreach ($app in $needed)
{
    $found = @(Get-ChildItem -LiteralPath $testDir -File -ErrorAction SilentlyContinue |
        Where-Object { $_.Extension -in '.msix', '.msixbundle' -and ($_.BaseName -eq $app -or $_.Name -like "$($app)_*") })
    if ($found.Count -eq 0) { throw "Scenario app package '$app' needed by the BVT is missing from $testDir." }
}
