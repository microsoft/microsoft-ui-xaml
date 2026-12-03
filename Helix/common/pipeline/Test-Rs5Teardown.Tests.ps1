# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.

Describe 'RS5 repeated teardown validation' {
    . (Join-Path $PSScriptRoot 'Test-Rs5Teardown.ps1') -LoadFunctionsOnly

    BeforeEach {
        $script:directory = Join-Path $TestDrive ([guid]::NewGuid().ToString('N'))
        New-Item -ItemType Directory -Path $script:directory | Out-Null
        Set-Content -LiteralPath (Join-Path $script:directory 'console.log') -Value 'The XAML app exited.'
        Set-Content -LiteralPath (Join-Path $script:directory 'testResults.xml') -Value @'
<assemblies><assembly><collection>
<test name="Example.Test" method="Test" result="Pass" />
</collection></assembly></assemblies>
'@
        $script:run = [ordered]@{
            run = 'original'
            teExitCode = 0
            teExitCodeHex = '0x00000000'
            logState = 'Complete'
            endedByHangWatchdog = $false
            selectionCheckFailure = $null
        }
        ConvertTo-Json -InputObject @($script:run) |
            Set-Content -LiteralPath (Join-Path $script:directory 'TaefRuns.json')
    }

    It 'accepts a complete successful run with a clean app exit' {
        $result = Get-TeardownRunResult -Directory $script:directory -LauncherExitCode 0
        $result.Succeeded | Should Be $true
        $result.PassedTests | Should Be 1
    }

    It 'rejects the runtime failfast even when tests pass and te.exe returns zero' {
        Add-Content -LiteralPath (Join-Path $script:directory 'console.log') -Value (
            'TAEF: A crash with exception code 0xC0000409 occurred in module "Microsoft.WindowsAppRuntime.dll" in process "TE.ProcessHost.exe".')
        (Get-TeardownRunResult -Directory $script:directory -LauncherExitCode 0).Succeeded | Should Be $false
        (Get-TeardownRunResult -Directory $script:directory -LauncherExitCode 0 -Baseline).Succeeded | Should Be $true
    }

    It 'does not accept a baseline crash that preceded clean cleanup' {
        Set-Content -LiteralPath (Join-Path $script:directory 'console.log') -Value @'
TAEF: A crash with exception code 0xC0000409 occurred in module "Microsoft.WindowsAppRuntime.dll".
The XAML app exited.
'@
        (Get-TeardownRunResult -Directory $script:directory -LauncherExitCode 0 -Baseline).Succeeded | Should Be $false
    }

    It 'rejects the old self-kill path and missing clean-exit marker' {
        Set-Content -LiteralPath (Join-Path $script:directory 'console.log') -Value (
            "The XAML app didn't exit within 30 seconds, so ending the test host process. 0xFFFFFFFF")
        (Get-TeardownRunResult -Directory $script:directory -LauncherExitCode 0).Succeeded | Should Be $false
    }

    It 'rejects a hung or recovered TAEF run despite passing test results' {
        $script:run.endedByHangWatchdog = $true
        $script:run.logState = 'Recovered'
        ConvertTo-Json -InputObject @($script:run) |
            Set-Content -LiteralPath (Join-Path $script:directory 'TaefRuns.json')
        Set-Content -LiteralPath (Join-Path $script:directory 'TaefHang.txt') -Value 'Watchdog fired.'
        (Get-TeardownRunResult -Directory $script:directory -LauncherExitCode 0).Succeeded | Should Be $false
    }

    It 'rejects retries and nonzero TAEF exit codes' {
        $script:run.teExitCode = 1
        $script:run.teExitCodeHex = '0x00000001'
        $retry = [ordered]@{
            run = 'rerun'
            teExitCode = 0
            teExitCodeHex = '0x00000000'
            logState = 'Complete'
            endedByHangWatchdog = $false
            selectionCheckFailure = $null
        }
        ConvertTo-Json -InputObject @($script:run, $retry) |
            Set-Content -LiteralPath (Join-Path $script:directory 'TaefRuns.json')
        (Get-TeardownRunResult -Directory $script:directory -LauncherExitCode 0).Succeeded | Should Be $false
    }

    It 'rejects a crash dump even if the console omits the crash' {
        Set-Content -LiteralPath (Join-Path $script:directory 'TE.ProcessHost.exe.123.dmp') -Value 'dump'
        (Get-TeardownRunResult -Directory $script:directory -LauncherExitCode 0).Succeeded | Should Be $false
    }

    It 'does not accept missing result accounting' {
        Remove-Item -LiteralPath (Join-Path $script:directory 'TaefRuns.json')
        { Get-TeardownRunResult -Directory $script:directory -LauncherExitCode 0 } | Should Throw
    }

    It 'executes validation when Azure PowerShell dot-sources the script' {
        $probe = @'
$ErrorActionPreference = 'Stop'
try
{
    . '__HARNESS_PATH__'
    throw 'The validation entry point silently returned.'
}
catch
{
    if ($_.Exception.Message -eq 'Missing parameter -WorkItemProjDir.')
    {
        Write-Output 'Validation entry point reached.'
        exit 0
    }
    throw
}
'@
        $probe = $probe.Replace('__HARNESS_PATH__', (Join-Path $PSScriptRoot 'Test-Rs5Teardown.ps1'))
        $encoded = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($probe))
        $output = @(& "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" `
            -NoProfile -NonInteractive -EncodedCommand $encoded)
        $LASTEXITCODE | Should Be 0
        ($output -join "`n") | Should Match 'Validation entry point reached'
    }

    It 'rejects test failures and runner failures' {
        Set-Content -LiteralPath (Join-Path $script:directory 'testResults.xml') -Value @'
<assemblies><assembly><collection>
<test name="Example.Test" method="Test" result="Fail" />
</collection></assembly></assemblies>
'@
        (Get-TeardownRunResult -Directory $script:directory -LauncherExitCode 1).Succeeded | Should Be $false
        $result = Get-TeardownRunResult -Directory $script:directory -LauncherExitCode 0
        $result.Succeeded | Should Be $false
        $result.TeardownSucceeded | Should Be $true
    }

    It 'accounts for skipped tests only when clean teardown still occurs' {
        Set-Content -LiteralPath (Join-Path $script:directory 'testResults.xml') -Value @'
<assemblies><assembly><collection>
<test name="Example.Test" method="Test" result="Skip" />
</collection></assembly></assemblies>
'@
        $result = Get-TeardownRunResult -Directory $script:directory -LauncherExitCode 0
        $result.Succeeded | Should Be $true
        $result.PassedTests | Should Be 0
        $result.SkippedTests | Should Be 1
        Set-Content -LiteralPath (Join-Path $script:directory 'console.log') -Value 'Skipped without starting the app.'
        (Get-TeardownRunResult -Directory $script:directory -LauncherExitCode 0).Succeeded | Should Be $false
    }

    It 'accepts a watchdog-ended baseline only with the original post-cleanup crash' {
        Add-Content -LiteralPath (Join-Path $script:directory 'console.log') -Value (
            'TAEF: A crash with exception code 0xC0000409 occurred in module "Microsoft.WindowsAppRuntime.dll".')
        Add-Content -LiteralPath (Join-Path $script:directory 'console.log') -Value 'Watchdog ended the hung helper.'
        Set-Content -LiteralPath (Join-Path $script:directory 'testResults.xml') -Value @'
<assemblies><assembly><collection>
<test name="Example.Test" method="Test" result="Pass" />
<test name="Example.TaefHang" method="TaefHang" result="Fail" />
</collection></assembly></assemblies>
'@
        $script:run.endedByHangWatchdog = $true
        ConvertTo-Json -InputObject @($script:run) |
            Set-Content -LiteralPath (Join-Path $script:directory 'TaefRuns.json')
        Set-Content -LiteralPath (Join-Path $script:directory 'TaefHang.txt') -Value 'Watchdog fired.'
        (Get-TeardownRunResult -Directory $script:directory -LauncherExitCode 0 -Baseline).Succeeded | Should Be $true
        (Get-TeardownRunResult -Directory $script:directory -LauncherExitCode 0).Succeeded | Should Be $false
    }

    It 'runs a separate work-item process with retries disabled and retains its evidence' {
        $payload = Join-Path $script:directory 'payload'
        New-Item -ItemType Directory -Path $payload | Out-Null
        $script:integrationRunDirectory = Join-Path $script:directory 'integration-run'
        Set-Content -LiteralPath (Join-Path $payload 'RunHelixWorkItem.ps1') -Value @'
param([string]$ArgsFile, [switch]$noRerunFailed)
if (-not $noRerunFailed) { throw 'Retries were not disabled.' }
$workingDir = Get-Location
$argumentPath = Join-Path $workingDir $ArgsFile
if (-not (Test-Path -LiteralPath $argumentPath)) { throw 'The existing runner requires ArgsFile relative to its working directory.' }
Copy-Item -LiteralPath $argumentPath -Destination (Join-Path $env:HELIX_WORKITEM_UPLOAD_ROOT 'selected-args.txt')
Start-Sleep -Seconds 2
Write-Output 'The XAML app exited.'
Set-Content -LiteralPath '.\testResults.xml' -Value '<assemblies><assembly><collection><test name="Example.Test" method="Test" result="Pass" /></collection></assembly></assemblies>'
$run = @{
    run = 'original'; teExitCode = 0; teExitCodeHex = '0x00000000'
    logState = 'Complete'; endedByHangWatchdog = $false; selectionCheckFailure = $null
}
ConvertTo-Json -InputObject @($run) | Set-Content -LiteralPath (Join-Path $env:HELIX_WORKITEM_UPLOAD_ROOT 'TaefRuns.json')
Set-Content -LiteralPath (Join-Path $env:HELIX_WORKITEM_UPLOAD_ROOT 'finished.txt') -Value 'finished'
'@
        Mock Get-ChildItem { @() } -ParameterFilter { $LiteralPath -eq 'C:\dumps' }
        Mock Get-RunTaefProcesses {
            if (-not (Test-Path -LiteralPath (Join-Path $script:integrationRunDirectory 'finished.txt')))
            {
                [pscustomobject]@{
                    ProcessId = 123
                    Name = 'TE.ProcessHost.exe'
                    CreationDate = $Started
                }
            }
        }
        [xml]$item = @'
<HelixWorkItem Include="MUXControls.ApiTests.TreeViewTests">
<Command>call %HELIX_CORRELATION_PAYLOAD%\RunHelixWorkItem.cmd Test\MUXControlsTestApp.dll /taefQuery /select:"@Name='TreeViewTests.*'" /taefParameters </Command>
<PreCommands>set testnameprefix=</PreCommands>
</HelixWorkItem>
'@
        $result = Invoke-TeardownWorkItem -Item $item.DocumentElement -Payload $payload `
            -Directory $script:integrationRunDirectory -Name 'Fixed.Repeat.001' -TimeoutMinutes 1
        $result.Succeeded | Should Be $true
        $result.Processes.Count | Should Be 1
        (Test-Path -LiteralPath (Join-Path $script:integrationRunDirectory 'testResults.xml')) | Should Be $true
        (Test-Path -LiteralPath (Join-Path $script:integrationRunDirectory 'processes.json')) | Should Be $true
        (Get-Content -LiteralPath (Join-Path $script:integrationRunDirectory 'selected-args.txt') -Raw) |
            Should Match "TreeViewTests"
    }
}
