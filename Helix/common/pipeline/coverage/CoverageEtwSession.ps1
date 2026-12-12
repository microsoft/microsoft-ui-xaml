# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.
#
# CoverageEtwSession.ps1 - Start and stop an ETW session that enables the XAML and MUXC trace
# providers while a coverage test slice runs. Dot-source it; it defines functions only.
#
# Why: the product guards its tracing code on whether anyone is listening. Every generated WinRT
# API wrapper (dxaml\xcp\dxaml\lib\winrtgeneratedclasses\*.g.cpp) starts and ends with
#     if (EventEnabledApiFunctionCallStart()) { XamlTelemetry::PublicApiCall(...); }
# and the MUXC trace helpers check g_IsLoggingProviderEnabled / g_IsPerfProviderEnabled. Without a
# session those blocks never run, even in APIs the tests call, so they count as uncovered. The
# session only enables the providers; the .etl it writes is a small circular file that is deleted
# when the slice ends.
#
# Level 0xff is required: the ApiCall events use the manifest's custom "Debugging" level (100),
# which a standard verbose level (5) would not enable.
#
# Fail-open, like the rest of the coverage path: a logman failure logs an ADO warning and the slice
# runs without the session.
#
# EXPERIMENTAL QUALITY.

$script:CoverageEtwProviders = @(
    # dxaml\xcp\plat\win\desktop\Microsoft-Windows-XAML-ETW.man
    [pscustomobject]@{ Name = 'Microsoft-Windows-XAML';             Guid = '{531A35AB-63CE-4BCF-AA98-F88C7A89E455}' },
    [pscustomobject]@{ Name = 'Microsoft-Windows-XAML-Diagnostics'; Guid = '{59E7A714-73A4-4147-B47E-0957048C75C4}' },
    # controls\dev\Telemetry\MuxcTraceLogging.cpp
    [pscustomobject]@{ Name = 'Microsoft.UI.Xaml.Controls';         Guid = '{21E0AE07-56A7-55B5-12F9-011E6BC08CCA}' },
    [pscustomobject]@{ Name = 'Microsoft.UI.Xaml.Controls.Perf';    Guid = '{F55F7011-988D-4674-A724-E01B39DC7AF6}' },
    [pscustomobject]@{ Name = 'Microsoft.UI.Xaml.Controls.Debug';   Guid = '{AFE0AE07-66A7-55BB-12FF-01116BC08C1A}' }
)

$script:CoverageEtwKeywords = '0xffffffffffffffff'
$script:CoverageEtwLevel = '0xff'

function Invoke-CoverageLogman
{
    param([Parameter(Mandatory = $true)][string[]]$Arguments)

    # Windows PowerShell 5.1 turns native stderr into a terminating error under
    # ErrorActionPreference=Stop when it is redirected with 2>&1; relax it for the call.
    $prevErrorActionPreference = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try
    {
        $output = & logman.exe @Arguments 2>&1 | ForEach-Object { "$_" }
        $exitCode = $LASTEXITCODE
    }
    finally
    {
        $ErrorActionPreference = $prevErrorActionPreference
    }
    return [pscustomobject]@{ ExitCode = $exitCode; Output = (@($output) -join [Environment]::NewLine) }
}

function Get-CoverageEtwProviderArguments
{
    param([Parameter(Mandatory = $true)]$Provider)

    return @('-p', $Provider.Guid, $script:CoverageEtwKeywords, $script:CoverageEtwLevel)
}

# Returns $true when the session is running with at least the first provider enabled.
function Start-CoverageEtwSession
{
    param(
        [Parameter(Mandatory = $true)][string]$SessionName,
        [Parameter(Mandatory = $true)][string]$EtlPath,
        [object[]]$Providers = $script:CoverageEtwProviders,
        [int]$MaxFileSizeMB = 64
    )

    try
    {
        # A retried attempt of the same slice can leave the session behind; it's fine if none exists.
        Invoke-CoverageLogman -Arguments @('stop', $SessionName, '-ets') | Out-Null
        Remove-Item -LiteralPath $EtlPath -Force -ErrorAction SilentlyContinue

        $first = $Providers[0]
        $startArgs = @('start', $SessionName) + (Get-CoverageEtwProviderArguments -Provider $first) +
            @('-o', $EtlPath, '-f', 'bincirc', '-max', "$MaxFileSizeMB", '-ets')
        $result = Invoke-CoverageLogman -Arguments $startArgs
        if ($result.ExitCode -ne 0)
        {
            Write-Host "##vso[task.logissue type=warning]Could not start the coverage ETW session '$SessionName' (logman exit code $($result.ExitCode)); tracing-only code will stay uncovered on this slice. $($result.Output)"
            return $false
        }
        Write-Host "Started coverage ETW session '$SessionName' with $($first.Name) $($first.Guid)."

        foreach ($provider in @($Providers | Select-Object -Skip 1))
        {
            $updateArgs = @('update', $SessionName) + (Get-CoverageEtwProviderArguments -Provider $provider) + @('-ets')
            $result = Invoke-CoverageLogman -Arguments $updateArgs
            if ($result.ExitCode -ne 0)
            {
                Write-Host "##vso[task.logissue type=warning]Could not enable $($provider.Name) $($provider.Guid) in the coverage ETW session '$SessionName' (logman exit code $($result.ExitCode)). $($result.Output)"
                continue
            }
            Write-Host "Enabled $($provider.Name) $($provider.Guid) in coverage ETW session '$SessionName'."
        }
        return $true
    }
    catch
    {
        Write-Host "##vso[task.logissue type=warning]Coverage ETW session '$SessionName' setup threw; continuing without it. $($_.Exception.Message)"
        Invoke-CoverageLogman -Arguments @('stop', $SessionName, '-ets') | Out-Null
        return $false
    }
}

function Stop-CoverageEtwSession
{
    param(
        [Parameter(Mandatory = $true)][string]$SessionName,
        [Parameter(Mandatory = $true)][string]$EtlPath
    )

    try
    {
        $result = Invoke-CoverageLogman -Arguments @('stop', $SessionName, '-ets')
        if ($result.ExitCode -ne 0)
        {
            Write-Host "##vso[task.logissue type=warning]Could not stop the coverage ETW session '$SessionName' (logman exit code $($result.ExitCode)). $($result.Output)"
        }
        else
        {
            Write-Host "Stopped coverage ETW session '$SessionName'."
        }
    }
    catch
    {
        Write-Host "##vso[task.logissue type=warning]Stopping the coverage ETW session '$SessionName' threw. $($_.Exception.Message)"
    }
    finally
    {
        Remove-Item -LiteralPath $EtlPath -Force -ErrorAction SilentlyContinue
    }
}
