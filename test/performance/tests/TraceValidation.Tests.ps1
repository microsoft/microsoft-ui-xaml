# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.

. (Join-Path $PSScriptRoot 'TraceContract.Tests.ps1')

Assert-RejectedTrace 'Unknown ETW event-loss count' {
    param($trace)
    $trace.EventsLost = $null
} 'lost|loss'

Assert-RejectedTrace 'Invalid trace frequency' {
    param($trace)
    $trace.QpcFrequency = 0
} 'frequency|clock'

Assert-RejectedTrace 'Scenario extends past process exit' {
    param($trace)
    $trace.ProcessStopQpc = 9800L
} 'process|lifetime'

Assert-RejectedTrace 'Unsuccessful scenario' {
    param($trace)
    $trace.Succeeded = $false
} 'success'

Assert-RejectedTrace 'Duplicate framework identity' {
    param($trace)
    $trace.FrameworkModules += $trace.FrameworkModules[0]
} 'duplicate|module'
