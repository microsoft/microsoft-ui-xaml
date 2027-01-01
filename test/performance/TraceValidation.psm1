# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.

# Validates an extracted TreeView performance trace against the facts an independent decoder can check:
# schema/clock validity, process and scenario containment, the expected framework modules (by path and
# hash, so an installed or substituted runtime is rejected), the full expected action workload (in order,
# with correct rows) and that every action has a valid, non-crashed interval. Callers pass in the facts a
# raw ETL reader already extracted (see Run-Pilot.ps1 and PilotAcceptance.Tests.ps1); this module does not
# read ETLs itself.

$ErrorActionPreference = 'Stop'

function Get-TracePropertyValue
{
    param([Parameter(Mandatory)] $Object, [Parameter(Mandatory)] [string] $Name)

    if ($Object -is [System.Collections.IDictionary])
    {
        return $Object[$Name]
    }

    return $Object.$Name
}

function Assert-TreeViewPerfTrace
{
    [CmdletBinding()]
    param(
        [Parameter(Mandatory)] $Trace,
        [Parameter(Mandatory)] [string] $ExpectedScenario,
        [Parameter(Mandatory)] [string] $ExpectedRunId,
        [Parameter(Mandatory)] [object[]] $ExpectedFrameworkModules,
        [string[]] $ExpectedActionSequence
    )

    if ((Get-TracePropertyValue $Trace 'SchemaVersion') -ne 1)
    {
        throw "The trace's schema version is missing or unsupported."
    }

    if ((Get-TracePropertyValue $Trace 'Scenario') -ne $ExpectedScenario)
    {
        throw "The trace's scenario does not match the one requested ($ExpectedScenario)."
    }

    if ((Get-TracePropertyValue $Trace 'RunId') -ne $ExpectedRunId)
    {
        throw "The trace's events belong to another run/trial, not $ExpectedRunId."
    }

    if ((Get-TracePropertyValue $Trace 'ProcessExitCode') -ne 0)
    {
        throw "The app process crashed or exited abnormally (exit code $((Get-TracePropertyValue $Trace 'ProcessExitCode')))."
    }

    $lost = Get-TracePropertyValue $Trace 'EventsLost'
    if ($null -eq $lost -or [int64]$lost -ne 0)
    {
        throw "ETW lost events while capturing the trace; the capture is incomplete."
    }

    if ([int64](Get-TracePropertyValue $Trace 'XamlEventCount') -le 0)
    {
        throw "The trace has no XAML framework events; the app never exercised the real control code paths."
    }

    $frequency = Get-TracePropertyValue $Trace 'QpcFrequency'
    if ($null -eq $frequency -or [int64]$frequency -le 0)
    {
        throw 'The trace clock frequency is missing or invalid.'
    }
    if ((Get-TracePropertyValue $Trace 'Succeeded') -ne $true)
    {
        throw 'The scenario did not finish successfully.'
    }

    $scenarioStart = Get-TracePropertyValue $Trace 'ScenarioStartQpc'
    $scenarioStop = Get-TracePropertyValue $Trace 'ScenarioStopQpc'
    if ($null -eq $scenarioStart -or $null -eq $scenarioStop)
    {
        throw "The trace is missing a scenario start or stop boundary marker."
    }

    if ([int64]$scenarioStop -le [int64]$scenarioStart)
    {
        throw "The scenario's stop boundary does not come after its start boundary."
    }

    $processStart = Get-TracePropertyValue $Trace 'ProcessStartQpc'
    $processStop = Get-TracePropertyValue $Trace 'ProcessStopQpc'
    if ($null -eq $processStart -or $null -eq $processStop -or
        [int64]$processStart -gt [int64]$scenarioStart -or [int64]$processStop -lt [int64]$scenarioStop)
    {
        throw 'The scenario is not contained in a complete process lifetime.'
    }

    # Framework modules: every module the caller expects (the ones actually staged in the payload) must be
    # in the trace, at the same path and with the same hash, so a different or installed runtime is rejected.
    $actualModules = @(Get-TracePropertyValue $Trace 'FrameworkModules')
    foreach ($expected in $ExpectedFrameworkModules)
    {
        $expectedName = Get-TracePropertyValue $expected 'Name'
        $matches = @($actualModules | Where-Object { (Get-TracePropertyValue $_ 'Name') -eq $expectedName })
        if ($matches.Count -ne 1)
        {
            throw "The trace has a missing or duplicate framework module: $expectedName."
        }
        $actual = $matches[0]

        if ((Get-TracePropertyValue $actual 'Path') -ne (Get-TracePropertyValue $expected 'Path'))
        {
            throw "$expectedName was loaded from an unexpected framework module path; an installed runtime may have been used instead of the staged payload."
        }

        if ((Get-TracePropertyValue $actual 'Sha256') -ne (Get-TracePropertyValue $expected 'Sha256'))
        {
            throw "$expectedName's framework module hash (SHA256) does not match the staged payload binary."
        }
    }

    $actions = @(Get-TracePropertyValue $Trace 'Actions')
    if ($actions.Count -eq 0)
    {
        throw "The trace has no recorded actions; the scenario's measured workload never ran."
    }

    if ($ExpectedActionSequence)
    {
        if ($actions.Count -ne $ExpectedActionSequence.Count)
        {
            throw "The trace's action sequence does not match the scenario's expected workload (wrong action count)."
        }

        for ($i = 0; $i -lt $ExpectedActionSequence.Count; $i++)
        {
            if ((Get-TracePropertyValue $actions[$i] 'Name') -ne $ExpectedActionSequence[$i])
            {
                throw "The trace's action sequence does not match the scenario's expected workload at position $i."
            }
        }
    }

    foreach ($action in $actions)
    {
        $name = Get-TracePropertyValue $action 'Name'
        $start = Get-TracePropertyValue $action 'StartQpc'
        $stop = Get-TracePropertyValue $action 'StopQpc'
        if ($null -eq $start -or $null -eq $stop)
        {
            throw "Action '$name' is missing a start or stop boundary marker."
        }

        if ([int64]$stop -le [int64]$start)
        {
            throw "Action '$name' has an invalid time interval: its duration ends before (or when) it starts."
        }

        if ([int64]$start -lt [int64]$scenarioStart -or [int64]$stop -gt [int64]$scenarioStop)
        {
            throw "Action '$name' falls outside the scenario's recorded boundaries."
        }

        if ((Get-TracePropertyValue $action 'Succeeded') -ne $true)
        {
            throw "Action '$name' did not report success."
        }

        $expectedRows = Get-TracePropertyValue $action 'ExpectedRows'
        $actualRows = Get-TracePropertyValue $action 'ActualRows'
        if ($actualRows -ne $expectedRows)
        {
            throw "Action '$name' produced the wrong number of rows (expected a correct, verified row count)."
        }
    }

}

Export-ModuleMember -Function Assert-TreeViewPerfTrace
