# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.

Set-StrictMode -Version 2.0
$ErrorActionPreference = 'Stop'

Describe 'TestPass-EnsureMachineStateCore error dialog cleanup' {
    . (Join-Path $PSScriptRoot 'TestPass-EnsureMachineStateCore.ps1') -FunctionsOnly

    It 'matches OS Application Error and crash dialogs on #32770 windows: <Title>' -TestCases @(
        @{ Title = 'XamlIslandRootsTest Test Window: TE.ProcessHost.exe - Application Error'; ProcessName = 'csrss' },
        @{ Title = 'TE.ProcessHost.exe - Application Error'; ProcessName = 'csrss' },
        @{ Title = 'TE.ProcessHost.exe - System Error'; ProcessName = 'csrss' },
        @{ Title = 'te.exe - Entry Point Not Found'; ProcessName = 'csrss' },
        @{ Title = 'te.exe - Bad Image'; ProcessName = 'csrss' },
        @{ Title = 'te.exe - Fatal Application Exit'; ProcessName = 'csrss' },
        @{ Title = 'Microsoft Visual C++ Runtime Library'; ProcessName = 'TE.ProcessHost' },
        @{ Title = 'TE.ProcessHost.exe has stopped working'; ProcessName = 'WerFault' }
    ) {
        param($Title, $ProcessName)

        [WinUITestInfra.ErrorDialogCleaner]::IsErrorDialog('#32770', $Title, $ProcessName) | Should Be $true
    }

    It 'matches any visible window owned by WerFault or WerFaultSecure: <ProcessName>' -TestCases @(
        @{ ProcessName = 'WerFault' },
        @{ ProcessName = 'werfaultsecure' }
    ) {
        param($ProcessName)

        [WinUITestInfra.ErrorDialogCleaner]::IsErrorDialog('DirectUIHWND', 'Windows Error Reporting', $ProcessName) | Should Be $true
    }

    It 'does not match non-dialog windows or unrelated #32770 dialogs: <ClassName> / <Title>' -TestCases @(
        @{ ClassName = 'ApplicationFrameWindow'; Title = 'TE.ProcessHost.exe - Application Error'; ProcessName = 'ApplicationFrameHost' },
        @{ ClassName = 'Chrome_WidgetWin_1'; Title = 'Notes - Application Error'; ProcessName = 'Code' },
        @{ ClassName = '#32770'; Title = 'Open'; ProcessName = 'explorer' },
        @{ ClassName = '#32770'; Title = ''; ProcessName = 'explorer' },
        @{ ClassName = ''; Title = 'TE.ProcessHost.exe - Application Error'; ProcessName = 'csrss' }
    ) {
        param($ClassName, $Title, $ProcessName)

        [WinUITestInfra.ErrorDialogCleaner]::IsErrorDialog($ClassName, $Title, $ProcessName) | Should Be $false
    }

    It 'dismisses a live #32770 Application Error modal dialog' {
        $marker = "PesterErrorDialogStandIn-$([guid]::NewGuid().ToString('N'))"
        $dialogTitle = "$marker`: TE.ProcessHost.exe - Application Error"

        $helperScript = Join-Path $TestDrive 'show-error-dialog.ps1'
        @"
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class StandInMessageBox
{
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern int MessageBoxTimeoutW(IntPtr hWnd, string text, string caption, uint type, ushort languageId, uint milliseconds);
}
'@
[void][StandInMessageBox]::MessageBoxTimeoutW([IntPtr]::Zero, 'Simulated crash dialog', '$dialogTitle', 0x00000010, 0, 15000)
"@ | Set-Content -LiteralPath $helperScript -Encoding UTF8

        $psExe = Join-Path $PSHOME 'powershell.exe'
        $standIn = Start-Process -FilePath $psExe -ArgumentList @('-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-File', $helperScript) -WindowStyle Hidden -PassThru
        try
        {
            # Wait for the #32770 MessageBox window to appear before invoking cleanup.
            $deadline = (Get-Date).AddSeconds(10)
            $appeared = $false
            while ((Get-Date) -lt $deadline)
            {
                if ($standIn.HasExited)
                {
                    break
                }
                $standIn.Refresh()
                if ($standIn.MainWindowHandle -ne [IntPtr]::Zero -and $standIn.MainWindowTitle -eq $dialogTitle)
                {
                    $appeared = $true
                    break
                }
                Start-Sleep -Milliseconds 50
            }
            $appeared | Should Be $true

            $results = @(Clear-LingeringErrorDialogs -WaitTimeoutMilliseconds 3000)
            $matching = @($results | Where-Object { $_.Title -eq $dialogTitle })
            $matching.Count | Should Be 1
            $matching[0].Dismissed | Should Be $true
            $matching[0].Method | Should Be 'PostMessage'

            $standIn.WaitForExit(5000) | Should Be $true
        }
        finally
        {
            if (-not $standIn.HasExited)
            {
                $standIn.Kill()
                $standIn.WaitForExit(5000) | Out-Null
            }
        }
    }
}

Describe 'TestPass-OneTimeMachineSetupCore WER and ErrorMode configuration' {
    $scriptPath = Join-Path $PSScriptRoot 'TestPass-OneTimeMachineSetupCore.ps1'
    $tokens = $null
    $errors = $null
    $ast = [Management.Automation.Language.Parser]::ParseFile($scriptPath, [ref]$tokens, [ref]$errors)
    $content = Get-Content -LiteralPath $scriptPath -Raw

    It 'parses cleanly with no syntax errors' {
        $errors.Count | Should Be 0
    }

    It 'configures WER DontShowUI and Windows ErrorMode under Helix while retaining LocalDumps' {
        $content | Should Match 'Windows Error Reporting"\s+/v\s+DontShowUI\s+/t\s+REG_DWORD\s+/d\s+1'
        $content | Should Match 'Policies\\Microsoft\\Windows\\Windows Error Reporting"\s+/v\s+DontShowUI\s+/t\s+REG_DWORD\s+/d\s+1'
        $content | Should Match 'Control\\Windows"\s+/v\s+ErrorMode\s+/t\s+REG_DWORD\s+/d\s+2'
        $content | Should Match 'Windows Error Reporting\\LocalDumps'
    }
}
