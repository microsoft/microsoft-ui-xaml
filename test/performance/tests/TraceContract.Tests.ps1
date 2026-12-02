# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.

$ErrorActionPreference = 'Stop'
$validatorPath = Join-Path $PSScriptRoot '..\TraceValidation.psm1'
if (-not (Test-Path -LiteralPath $validatorPath -PathType Leaf))
{
    Write-Output 'FAIL: The TreeView performance trace validation feature is not implemented.'
    exit 1
}

Import-Module $validatorPath -Force

$expectedModules = @(
    @{
        Name = 'Microsoft.UI.Xaml.dll'
        Path = 'E:\PerfPayload\Microsoft.UI.Xaml.dll'
        Sha256 = ('a' * 64)
    },
    @{
        Name = 'Microsoft.UI.Xaml.Controls.dll'
        Path = 'E:\PerfPayload\Microsoft.UI.Xaml.Controls.dll'
        Sha256 = ('b' * 64)
    }
)

function New-CompleteTrace
{
    [pscustomobject]@{
        SchemaVersion = 1
        Scenario = 'BrowseWorkspace'
        RunId = 'trace-contract-trial'
        ProcessId = 4242
        ProcessStartQpc = 100L
        ProcessStopQpc = 10000L
        ProcessExitCode = 0
        QpcFrequency = 10000000L
        ScenarioStartQpc = 200L
        ScenarioStopQpc = 9900L
        EventsLost = 0
        XamlEventCount = 12
        Succeeded = $true
        FrameworkModules = @(
            [pscustomobject]@{
                Name = 'Microsoft.UI.Xaml.dll'
                Path = 'E:\PerfPayload\Microsoft.UI.Xaml.dll'
                Sha256 = ('a' * 64)
            },
            [pscustomobject]@{
                Name = 'Microsoft.UI.Xaml.Controls.dll'
                Path = 'E:\PerfPayload\Microsoft.UI.Xaml.Controls.dll'
                Sha256 = ('b' * 64)
            }
        )
        Actions = @(
            [pscustomobject]@{
                Id = 1
                Name = 'ExpandFolder'
                StartQpc = 300L
                StopQpc = 1000L
                ExpectedRows = 101
                ActualRows = 101
                Succeeded = $true
            },
            [pscustomobject]@{
                Id = 2
                Name = 'CollapseFolder'
                StartQpc = 1100L
                StopQpc = 1700L
                ExpectedRows = 1
                ActualRows = 1
                Succeeded = $true
            }
        )
    }
}

function Invoke-TraceValidation
{
    param([Parameter(Mandatory)] $Trace)

    Assert-TreeViewPerfTrace -Trace $Trace `
        -ExpectedScenario 'BrowseWorkspace' `
        -ExpectedRunId 'trace-contract-trial' `
        -ExpectedFrameworkModules $expectedModules
}

function Assert-RejectedTrace
{
    param(
        [Parameter(Mandatory)] [string] $Name,
        [Parameter(Mandatory)] [scriptblock] $Mutate,
        [Parameter(Mandatory)] [string] $ExpectedReason
    )

    $trace = New-CompleteTrace
    & $Mutate $trace
    $reason = $null
    try
    {
        Invoke-TraceValidation $trace
    }
    catch
    {
        $reason = $_.Exception.Message
    }

    if (-not $reason)
    {
        throw "$Name was incorrectly accepted."
    }
    if ($reason -notmatch $ExpectedReason)
    {
        throw "$Name failed for the wrong reason: $reason"
    }
    Write-Output "PASS: $Name"
}

Invoke-TraceValidation (New-CompleteTrace)
Write-Output 'PASS: Complete, correct trace from the expected framework'

Assert-RejectedTrace 'Missing scenario stop' {
    param($trace)
    $trace.ScenarioStopQpc = $null
} 'scenario|stop|boundary|marker'

Assert-RejectedTrace 'Lost ETW events' {
    param($trace)
    $trace.EventsLost = 1
} 'lost|loss'

Assert-RejectedTrace 'No framework events' {
    param($trace)
    $trace.XamlEventCount = 0
} 'XAML|framework event'

Assert-RejectedTrace 'An installed framework was loaded instead of the PR payload' {
    param($trace)
    $trace.FrameworkModules[0].Path = 'C:\InstalledRuntime\Microsoft.UI.Xaml.dll'
} 'framework|module|path'

Assert-RejectedTrace 'Framework binary does not match the payload' {
    param($trace)
    $trace.FrameworkModules[0].Sha256 = ('c' * 64)
} 'framework|module|hash|SHA'

Assert-RejectedTrace 'An action has no stop event' {
    param($trace)
    $trace.Actions[0].StopQpc = $null
} 'action|stop|boundary|marker'

Assert-RejectedTrace 'The action produced incorrect rows' {
    param($trace)
    $trace.Actions[0].ActualRows = 100
} 'row|correct'

Assert-RejectedTrace 'Events belong to another trial' {
    param($trace)
    $trace.RunId = 'another-trial'
} 'run|trial'

Assert-RejectedTrace 'The app crashed' {
    param($trace)
    $trace.ProcessExitCode = 1
} 'process|exit|crash'

Assert-RejectedTrace 'An action ends before it starts' {
    param($trace)
    $trace.Actions[0].StopQpc = 299L
} 'action|time|duration|boundary'
