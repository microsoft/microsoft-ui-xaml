# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.

param(
    [Parameter(Mandatory)] [string] $WinUIPackagePath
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
$tracerpt = (Get-Command tracerpt.exe -ErrorAction Stop).Source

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
foreach ($path in @($appPath, (Join-Path $payloadRoot 'tools\reader\TreeViewPerf.TraceReader.exe')))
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

function Read-NativeTrace
{
    param([string] $TracePath, [int] $TargetProcessId)

    $xmlPath = [IO.Path]::ChangeExtension($TracePath, 'native.xml')
    $logPath = [IO.Path]::ChangeExtension($TracePath, 'tracerpt.log')
    & $tracerpt $TracePath -o $xmlPath -of XML -y *> $logPath
    if ($LASTEXITCODE -ne 0)
    {
        throw "The native ETL decoder failed. See $logPath."
    }
    $namespace = 'http://schemas.microsoft.com/win/2004/08/events/event'
    $appProvider = '{c6f6a4f0-6e53-4b6b-9b61-9b9f6b6c8e21}'
    $xamlProvider = '{531a35ab-63ce-4bcf-aa98-f88c7a89e455}'
    $kernelProvider = '{9e814aad-3204-11d2-9a82-006008a86939}'
    $events = [Collections.Generic.List[object]]::new()
    $frameworkCount = 0
    $header = $null
    $reader = [Xml.XmlReader]::Create($xmlPath)
    try
    {
        while ($reader.ReadToFollowing('Event', $namespace))
        {
            $event = $reader.ReadSubtree()
            try
            {
                if (-not $event.ReadToFollowing('Provider', $namespace)) { throw 'An event has no provider.' }
                $provider = $event.GetAttribute('Guid')
                $isHeader = $provider -eq $kernelProvider -and $null -eq $header
                if (-not $isHeader -and $provider -ne $appProvider -and $provider -ne $xamlProvider) { continue }
                if (-not $isHeader)
                {
                    if (-not $event.ReadToFollowing('Execution', $namespace)) { throw 'An event has no process ID.' }
                    if ([int]$event.GetAttribute('ProcessID') -ne $TargetProcessId) { continue }
                    if ($provider -eq $xamlProvider)
                    {
                        $frameworkCount++
                        continue
                    }
                }
                if (-not $event.ReadToFollowing('EventData', $namespace)) { throw 'Required event data was not decoded.' }
                $fields = [Collections.Generic.List[object]]::new()
                $data = $event.ReadSubtree()
                try
                {
                    while ($data.ReadToFollowing('Data', $namespace))
                    {
                        $name = $data.GetAttribute('Name')
                        $value = $data.ReadElementContentAsString()
                        $fields.Add([pscustomobject]@{ Name = $name; Value = $value })
                    }
                }
                finally { $data.Dispose() }
                if ($isHeader)
                {
                    $header = Get-EventFields ([pscustomobject]@{ Fields = $fields })
                    continue
                }
                if (-not $event.ReadToFollowing('RenderingInfo', $namespace) -or
                    -not $event.ReadToDescendant('Task', $namespace))
                {
                    throw 'An app event has no decoded name.'
                }
                $events.Add([pscustomobject]@{ Name = $event.ReadElementContentAsString(); Fields = $fields })
            }
            finally { $event.Dispose() }
        }
    }
    finally
    {
        $reader.Dispose()
        Remove-Item -LiteralPath $xmlPath
    }
    if ($null -eq $header -or -not $header.ContainsKey('EventsLost') -or
        -not $header.ContainsKey('BuffersLost') -or -not $header.ContainsKey('PerfFreq') -or
        [long]$header['EventsLost'] -ne 0 -or [long]$header['BuffersLost'] -ne 0)
    {
        throw 'The native decoder did not confirm a complete trace without loss.'
    }
    [pscustomobject]@{
        QpcFrequency = [long]$header['PerfFreq']
        FrameworkEventCount = $frameworkCount
        Events = $events
    }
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

    $decoded = Read-NativeTrace -TracePath $etlPath -TargetProcessId $trace.ProcessId
    if ($decoded.QpcFrequency -ne $trace.QpcFrequency)
    {
        throw "$scenario has inconsistent independently decoded clock metadata."
    }
    if ($decoded.FrameworkEventCount -le 0 -or $decoded.FrameworkEventCount -ne $trace.XamlEventCount)
    {
        throw "$scenario has no independently decoded XAML events."
    }

    $starts = @()
    $stops = @()
    foreach ($event in $decoded.Events)
    {
        $fields = Get-EventFields $event
        if ($fields['RunId'] -ne $trace.RunId -or $fields['Scenario'] -ne $scenario)
        {
            throw "$scenario contains events from another trial."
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
            [long]$starts[$i]['ActionId'] -ne ($i + 1) -or
            $starts[$i]['ActionId'] -ne $stops[$i]['ActionId'])
        {
            throw "$scenario has inconsistent decoded action identities/order."
        }
        foreach ($field in @('StartQpc', 'StopQpc', 'LayoutStopQpc', 'FrameQpc', 'ExpectedRows', 'ActualRows'))
        {
            if ([long]$stops[$i][$field] -ne $trace.Actions[$i].$field)
            {
                throw "$scenario has an inconsistent decoded $field."
            }
        }
        foreach ($field in @('OrderCorrect', 'SelectionCorrect', 'Succeeded'))
        {
            if ($stops[$i][$field] -cne 'true') { throw "$scenario reported an unsuccessful $field." }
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
