# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.

[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string] $PayloadDirectory,
    [Parameter(Mandatory)] [string] $OutputDirectory,
    [ValidateSet('All', 'BrowseWorkspace', 'LoadFolder', 'RefreshFolder')]
    [string] $Scenario = 'All',
    [ValidateRange(1, 600)] [int] $ActionTimeoutSeconds = 120
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$PayloadDirectory = [IO.Path]::GetFullPath($PayloadDirectory)
$OutputDirectory = [IO.Path]::GetFullPath($OutputDirectory)
$appPath = Join-Path $PayloadDirectory 'TreeViewPerfApp.exe'
$readerPath = Join-Path $PayloadDirectory 'tools\reader\TreeViewPerf.TraceReader.exe'
$profilePath = Join-Path $PayloadDirectory 'PerfCapture.wprp'
foreach ($path in @($appPath, $readerPath, $profilePath, (Join-Path $PayloadDirectory 'manifest.json')))
{
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { throw "Required payload file is missing: $path" }
}
if (-not [Environment]::UserInteractive -or [Diagnostics.Process]::GetCurrentProcess().SessionId -eq 0)
{
    throw 'Performance scenarios require an interactive Windows desktop, not a session-0 service.'
}
$wpr = (Get-Command wpr.exe -ErrorAction Stop).Source
Import-Module (Join-Path $PSScriptRoot 'TraceValidation.psm1') -Force

$workloads = [ordered]@{
    BrowseWorkspace = @('ExpandFolder', 'CollapseFolder')
    LoadFolder = @('PopulateBatch1', 'PopulateBatch2', 'PopulateBatch3')
    RefreshFolder = @('InsertEntries', 'RemoveEntries', 'ReplaceEntries')
}
$scenarios = if ($Scenario -eq 'All') { @($workloads.Keys) } else { @($Scenario) }
$manifest = Get-Content -LiteralPath (Join-Path $PayloadDirectory 'manifest.json') -Raw | ConvertFrom-Json
if ($manifest.Platform -ne 'x64' -or $manifest.Configuration -ne 'Release')
{
    throw 'This pilot requires an x64 Release payload.'
}
$expectedModules = @(
    foreach ($name in @('Microsoft.UI.Xaml.dll', 'Microsoft.UI.Xaml.Controls.dll'))
    {
        $entry = @($manifest.FrameworkModules | Where-Object Name -eq $name)
        if ($entry.Count -ne 1) { throw "Missing or duplicate payload module: $name" }
        $path = Join-Path $PayloadDirectory $name
        $hash = (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash
        if ($hash -ne $entry[0].Sha256) { throw "The payload was modified after building: $name" }
        [pscustomobject]@{ Name = $name; Path = $path; Sha256 = $hash }
    }
)
if ((Get-FileHash -LiteralPath $appPath -Algorithm SHA256).Hash -ne $manifest.AppSha256)
{
    throw 'The scenario executable was modified after building.'
}
if (Test-Path -LiteralPath (Join-Path $OutputDirectory 'results.xml'))
{
    throw 'The output directory already contains a run. Use a fresh directory.'
}
New-Item -ItemType Directory -Force -Path $OutputDirectory | Out-Null
$runtimeManifest = Join-Path $OutputDirectory 'run-manifest.json'
[ordered]@{
    SchemaVersion = 1
    Payload = $manifest
    FrameworkModules = $expectedModules
    MachineName = [Environment]::MachineName
    OSVersion = [Environment]::OSVersion.Version.ToString()
    ProcessorCount = [Environment]::ProcessorCount
    CaptureProfileSha256 = (Get-FileHash -LiteralPath $profilePath -Algorithm SHA256).Hash
    ReaderSha256 = (Get-FileHash -LiteralPath (Join-Path $PayloadDirectory 'tools\reader\TreeViewPerf.TraceReader.dll') -Algorithm SHA256).Hash
    ProfilerCoreSha256 = (Get-FileHash -LiteralPath (Join-Path $PayloadDirectory 'tools\reader\WinUIProfiler.Core.dll') -Algorithm SHA256).Hash
    MarkerConfigSha256 = (Get-FileHash -LiteralPath (Join-Path $PayloadDirectory 'markers.json') -Algorithm SHA256).Hash
    TimingPolicy = 'Informational; correctness and capture integrity are gates.'
} | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $runtimeManifest -Encoding utf8

$cases = [Collections.Generic.List[object]]::new()
foreach ($name in $scenarios)
{
    $directory = Join-Path $OutputDirectory $name
    if (Test-Path -LiteralPath $directory) { throw "Scenario output already exists: $directory" }
    New-Item -ItemType Directory -Path (Join-Path $directory 'wpr-temp') -Force | Out-Null
    $etlPath = Join-Path $directory 'trace.etl'
    $tracePath = Join-Path $directory 'trace.json'
    $wprLog = Join-Path $directory 'wpr.log'
    $readerLog = Join-Path $directory 'reader.log'
    $runId = [guid]::NewGuid().ToString('N')
    $instance = "WinUIPerf-$runId"
    $recording = $false
    $process = $null
    $failure = $null
    $timer = [Diagnostics.Stopwatch]::StartNew()
    try
    {
        try
        {
            & $wpr -start "$profilePath!TreeViewPerf" -filemode `
                -recordtempto (Join-Path $directory 'wpr-temp') -instancename $instance *> $wprLog
            if ($LASTEXITCODE -ne 0)
            {
                throw "WPR could not start the scenario recording: $((Get-Content $wprLog -Tail 8) -join ' ')"
            }
            $recording = $true
            $process = Start-Process -FilePath $appPath -WorkingDirectory $PayloadDirectory `
                -ArgumentList @('--scenario', $name, '--run-id', $runId) -PassThru
            if (-not $process.WaitForExit($ActionTimeoutSeconds * 1000))
            {
                throw "$name exceeded the $ActionTimeoutSeconds-second deadline."
            }
            $process.Refresh()
        }
        finally
        {
            if ($null -ne $process -and -not $process.HasExited)
            {
                Stop-Process -Id $process.Id -Force
                $process.WaitForExit()
            }
            if ($recording)
            {
                & $wpr -stop $etlPath -skipPdbGen -instancename $instance *>> $wprLog
                if ($LASTEXITCODE -ne 0)
                {
                    & $wpr -cancel -instancename $instance *>> $wprLog
                    throw "WPR could not finalize this run's recording. See $wprLog."
                }
            }
        }
        & $readerPath --trace $etlPath --pid $process.Id --scenario $name --run-id $runId `
            --manifest $runtimeManifest --exit-code $process.ExitCode --output $tracePath *> $readerLog
        if ($LASTEXITCODE -ne 0)
        {
            throw "ETL validation failed: $((Get-Content $readerLog -Tail 8) -join ' ')"
        }
        $trace = Get-Content -LiteralPath $tracePath -Raw | ConvertFrom-Json
        Assert-TreeViewPerfTrace -Trace $trace -ExpectedScenario $name -ExpectedRunId $runId `
            -ExpectedFrameworkModules $expectedModules -ExpectedActionSequence $workloads[$name] | Out-Null
        Write-Host "PASS: $name; decoded $($trace.Actions.Count) actions, $($trace.XamlEventCount) XAML events, no lost events."
    }
    catch
    {
        $failure = $_.Exception.Message
        Write-Host "FAIL: $name - $failure"
    }
    finally
    {
        $timer.Stop()
        if ($null -ne $process) { $process.Dispose() }
    }
    $cases.Add([pscustomobject]@{ Name = $name; Seconds = $timer.Elapsed.TotalSeconds; Failure = $failure })
}

$settings = [Xml.XmlWriterSettings]::new()
$settings.Indent = $true
$writer = [Xml.XmlWriter]::Create((Join-Path $OutputDirectory 'results.xml'), $settings)
try
{
    $writer.WriteStartElement('testsuite')
    $writer.WriteAttributeString('name', 'TreeView performance capture')
    $writer.WriteAttributeString('tests', [string]$cases.Count)
    $writer.WriteAttributeString('failures', [string]@($cases | Where-Object Failure).Count)
    foreach ($case in $cases)
    {
        $writer.WriteStartElement('testcase')
        $writer.WriteAttributeString('name', $case.Name)
        $writer.WriteAttributeString('classname', 'TreeView.Performance')
        $writer.WriteAttributeString('time', $case.Seconds.ToString('R', [Globalization.CultureInfo]::InvariantCulture))
        if ($case.Failure)
        {
            $writer.WriteStartElement('failure')
            $writer.WriteString($case.Failure)
            $writer.WriteEndElement()
        }
        $writer.WriteEndElement()
    }
    $writer.WriteEndElement()
}
finally { $writer.Dispose() }
if (@($cases | Where-Object Failure).Count -ne 0)
{
    throw 'TreeView capture failed. ETLs, reader/WPR logs and structured results were preserved.'
}
