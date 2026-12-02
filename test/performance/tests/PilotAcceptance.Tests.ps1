# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.

param(
    [Parameter(Mandatory)] [string] $WinUIPackagePath,
    [Parameter(Mandatory)] [string] $ProfilerCli
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$perfRoot = Split-Path $PSScriptRoot -Parent
$repoRoot = [IO.Path]::GetFullPath((Join-Path $perfRoot '..\..'))
$requiredFiles = @(
    'test\performance\App\TreeViewPerfApp.vcxproj',
    'test\performance\Build-Pilot.ps1',
    'test\performance\Run-Pilot.ps1',
    'test\performance\TraceValidation.psm1',
    'build\AzurePipelinesTemplates\WinUI-RunPerformanceTests-Stage.yml'
)
$missing = @($requiredFiles | Where-Object {
    -not (Test-Path -LiteralPath (Join-Path $repoRoot $_) -PathType Leaf)
})
if ($missing.Count -gt 0)
{
    Write-Output ("FAIL: The performance pilot is incomplete: " + ($missing -join ', '))
    exit 1
}

$prPipeline = Get-Content -LiteralPath (Join-Path $repoRoot 'build\WinUI-GitHub-PR.yml') -Raw
if ($prPipeline -notmatch 'WinUI-RunPerformanceTests-Stage\.yml')
{
    throw 'The performance stage is not connected to the GitHub PR pipeline.'
}

if (-not (Test-Path -LiteralPath $WinUIPackagePath -PathType Leaf))
{
    throw "The supplied WinUI component package is unavailable: $WinUIPackagePath"
}
if (-not (Test-Path -LiteralPath $ProfilerCli -PathType Leaf))
{
    throw "The independent offline decoder is unavailable: $ProfilerCli"
}

$outputRoot = Join-Path $repoRoot ('BuildOutput\perf-pilot-acceptance\' + [guid]::NewGuid().ToString('N'))
$payloadRoot = Join-Path $outputRoot 'payload'
$resultsRoot = Join-Path $outputRoot 'results'

& (Join-Path $perfRoot 'Build-Pilot.ps1') -WinUIPackagePath $WinUIPackagePath `
    -OutputDirectory $payloadRoot -Platform x64 -Configuration Release
if (-not $?)
{
    throw 'Building the native performance payload failed.'
}

$appPath = Join-Path $payloadRoot 'TreeViewPerfApp.exe'
$markersPath = Join-Path $payloadRoot 'markers.json'
foreach ($path in @($appPath, $markersPath))
{
    if (-not (Test-Path -LiteralPath $path -PathType Leaf))
    {
        throw "The build did not produce the required payload file: $path"
    }
}

$expectedModules = @(
    foreach ($name in @('Microsoft.UI.Xaml.dll', 'Microsoft.UI.Xaml.Controls.dll'))
    {
        $path = Join-Path $payloadRoot $name
        if (-not (Test-Path -LiteralPath $path -PathType Leaf))
        {
            throw "The staged framework module is missing: $path"
        }
        [pscustomobject]@{
            Name = $name
            Path = [IO.Path]::GetFullPath($path)
            Sha256 = (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash
        }
    }
)

& (Join-Path $perfRoot 'Run-Pilot.ps1') -PayloadDirectory $payloadRoot `
    -OutputDirectory $resultsRoot -Scenario All
if (-not $?)
{
    throw 'Running the three real TreeView scenarios failed.'
}

Import-Module (Join-Path $perfRoot 'TraceValidation.psm1') -Force

function Read-IndependentTraceJson
{
    param([Parameter(Mandatory)] [string[]] $CliArguments)

    $json = & $ProfilerCli @CliArguments
    if ($LASTEXITCODE -ne 0)
    {
        throw "The independent decoder failed: $($CliArguments -join ' ')"
    }
    ($json -join [Environment]::NewLine) | ConvertFrom-Json
}

function Get-EventFields
{
    param([Parameter(Mandatory)] $Event)

    $fields = @{}
    foreach ($field in $Event.Fields)
    {
        if ($fields.ContainsKey($field.Name))
        {
            throw "A decoded event has a duplicate field: $($field.Name)"
        }
        $fields[$field.Name] = $field.Value
    }
    return $fields
}

$workloads = [ordered]@{
    BrowseWorkspace = @('ExpandFolder', 'CollapseFolder')
    LoadFolder = @('PopulateBatch1', 'PopulateBatch2', 'PopulateBatch3')
    RefreshFolder = @('InsertEntries', 'RemoveEntries', 'ReplaceEntries')
}
$runIds = @{}
$processes = @{}
foreach ($scenario in $workloads.Keys)
{
    $etlPath = Join-Path $resultsRoot "$scenario\trace.etl"
    $summaryPath = Join-Path $resultsRoot "$scenario\trace.json"
    foreach ($path in @($etlPath, $summaryPath))
    {
        if (-not (Test-Path -LiteralPath $path -PathType Leaf))
        {
            throw "A real scenario artifact is missing: $path"
        }
    }

    $trace = Get-Content -LiteralPath $summaryPath -Raw | ConvertFrom-Json
    if ($trace.SchemaVersion -ne 1 -or $trace.QpcFrequency -le 0 -or $trace.ProcessId -le 0)
    {
        throw "$scenario has invalid capture metadata."
    }
    if ($runIds.ContainsKey($trace.RunId))
    {
        throw 'Two scenarios reused the same trial identity.'
    }
    $runIds[$trace.RunId] = $true
    $processKey = "$($trace.ProcessId):$($trace.ProcessStartQpc)"
    if ($processes.ContainsKey($processKey))
    {
        throw 'Two scenarios ran in the same process lifetime.'
    }
    $processes[$processKey] = $true

    Assert-TreeViewPerfTrace -Trace $trace -ExpectedScenario $scenario `
        -ExpectedRunId $trace.RunId -ExpectedFrameworkModules $expectedModules `
        -ExpectedActionSequence $workloads[$scenario] | Out-Null

    $decoded = Read-IndependentTraceJson @(
        'summary', $etlPath, '--pid', [string]$trace.ProcessId,
        '--markers', $markersPath, '--json'
    )
    if ($decoded.ProcessId -ne $trace.ProcessId -or $decoded.EventsLost -ne 0)
    {
        throw "$scenario cannot be independently decoded without event loss."
    }
    $frameworkCount = ($decoded.Counts | Where-Object {
        $_.ProviderId -eq '531a35ab-63ce-4bcf-aa98-f88c7a89e455' -and -not $_.Launcher
    } | Measure-Object -Property Count -Sum).Sum
    if ($null -eq $frameworkCount -or $frameworkCount -le 0)
    {
        throw "$scenario has no independently decoded XAML events."
    }

    $rawActions = @(Read-IndependentTraceJson @(
        'dump', $etlPath, '--pid', [string]$trace.ProcessId,
        '--markers', $markersPath, '--name', 'Action', '--max', '0', '--json'
    ))
    $starts = @()
    $stops = @()
    foreach ($event in $rawActions)
    {
        $fields = Get-EventFields $event
        if ($fields['RunId'] -ne $trace.RunId -or $fields['Scenario'] -ne $scenario)
        {
            continue
        }
        if ($event.Name -eq 'ActionStart') { $starts += $fields }
        if ($event.Name -eq 'ActionStop') { $stops += $fields }
    }
    if ($starts.Count -ne $workloads[$scenario].Count -or $stops.Count -ne $starts.Count)
    {
        throw "$scenario is missing independently decoded action boundaries."
    }
    for ($i = 0; $i -lt $workloads[$scenario].Count; $i++)
    {
        if ($starts[$i]['ActionName'] -ne $workloads[$scenario][$i] -or
            $stops[$i]['ActionName'] -ne $workloads[$scenario][$i] -or
            $starts[$i]['ActionId'] -ne $stops[$i]['ActionId'])
        {
            throw "$scenario has inconsistent decoded action identities/order."
        }
    }
    Write-Output "PASS: $scenario built, ran in a fresh process, and produced independently decoded ETL evidence."
}

$junitPath = Join-Path $resultsRoot 'results.xml'
if (-not (Test-Path -LiteralPath $junitPath -PathType Leaf))
{
    throw 'Structured test results were not produced.'
}
$junit = [xml](Get-Content -LiteralPath $junitPath -Raw)
if ($junit.SelectNodes('//testcase').Count -ne 3 -or
    $junit.SelectNodes('//failure | //error | //skipped').Count -ne 0)
{
    throw 'The structured results do not report all three scenarios passing.'
}
Write-Output "PASS: Complete x64fre performance pilot. Evidence: $outputRoot"
