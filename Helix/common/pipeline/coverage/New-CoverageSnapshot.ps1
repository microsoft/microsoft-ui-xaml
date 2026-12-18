# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.

[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$ReportDir,
    [Parameter(Mandatory)][string]$ReceiptDir,
    [Parameter(Mandatory)][string]$OutputDir,
    [Parameter(Mandatory)][string[]]$Modules,
    [int]$ExpectedSlices = 20
)
$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force -Path $OutputDir | Out-Null
$root = $env:BUILD_SOURCESDIRECTORY
$commit = (& git -C $root rev-parse HEAD).Trim()
if ($LASTEXITCODE) { throw 'Cannot resolve coverage source commit.' }
$commitObject = @(& git -C $root cat-file -p HEAD)
if ($LASTEXITCODE) { throw 'Cannot resolve coverage source parents.' }
$parents = @(foreach ($line in $commitObject) {
    if (-not $line) { break }
    if ($line -match '^parent ([0-9a-f]{40,64})$') { $Matches[1] }
})

# Changes to these inputs invalidate an old baseline, rather than silently comparing
# different collection/exclusion policies. Product and test source changes are allowed.
$policyPaths = @(
    'build/WinUI-PRCoverage.yml',
    'build/AzurePipelinesTemplates/WinUI-Versions.yml',
    'build/AzurePipelinesTemplates/WinUI-BuildVariables.yml',
    'build/AzurePipelinesTemplates/WinUI-BuildWinUI-Stage.yml',
    'build/AzurePipelinesTemplates/WinUI-RunTests-Stage.yml',
    'build/AzurePipelinesTemplates/WinUI-CreateTestPayload-Job.yml',
    'build/AzurePipelinesTemplates/WinUI-RunTestPassOnPipeline-Job.yml',
    'build/AzurePipelinesTemplates/WinUI-MergeCodeCoverage-Job.yml',
    'Helix/common/pipeline/RunTestPassSliceOnBuildAgent.ps1',
    'Helix/common/pipeline/coverage/Instrument-CoveragePayload.ps1',
    'Helix/common/pipeline/coverage/Repair-CodeCoverage.ps1',
    'Helix/common/pipeline/coverage/Merge-CodeCoverage.ps1',
    'Helix/common/pipeline/coverage/Select-LatestCoverageAttempt.ps1',
    'Helix/common/pipeline/coverage/CoverageTools.ps1',
    'Helix/common/pipeline/coverage/CoverageTools.cs',
    'Helix/common/pipeline/coverage/New-CoverageSnapshot.ps1'
)
$policy = @{}
foreach ($path in $policyPaths) {
    $policy[$path] = (Get-FileHash -LiteralPath (Join-Path $root $path) -Algorithm SHA256).Hash
}
$receipts = @(Get-ChildItem -LiteralPath $ReceiptDir -Recurse -Filter receipt.json |
    ForEach-Object { Get-Content -LiteralPath $_.FullName -Raw | ConvertFrom-Json })

foreach ($module in $Modules) {
    $destination = Join-Path $OutputDir $module
    New-Item -ItemType Directory -Force -Path $destination | Out-Null
    Copy-Item -LiteralPath (Join-Path $ReportDir "$module\corrected.cobertura.xml") -Destination $destination
}
@{
    schema = 1
    buildId = $env:BUILD_BUILDID
    definitionId = $env:SYSTEM_DEFINITIONID
    mergeJobId = $env:SYSTEM_JOBID
    mergeAttempt = [int]$env:SYSTEM_JOBATTEMPT
    commit = $commit
    parents = $parents
    branch = $env:BUILD_SOURCEBRANCH
    repository = $env:BUILD_REPOSITORY_NAME
    sourceRoot = $root
    configuration = @{
        flavor = 'x86chk'
        os = 'Win10-RS5'
        suite = 'DevTestSuite'
        slices = $ExpectedSlices
        modules = @($Modules | Sort-Object)
        policy = $policy
        taefQuery = $env:COVERAGE_TAEF_QUERY
        multiplier = $env:COVERAGE_TEST_MULTIPLIER
        runIgnored = $env:COVERAGE_RUN_IGNORED
    }
    receipts = $receipts
} | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath (Join-Path $OutputDir 'snapshot.json') -Encoding UTF8
