# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.

Set-StrictMode -Version 2.0
$ErrorActionPreference = 'Stop'

Describe 'TestPass-EnsureMachineStateCore script encoding and parsing' {
    $scriptPath = Join-Path $PSScriptRoot 'TestPass-EnsureMachineStateCore.ps1'

    It 'contains no embedded UTF-8 BOM bytes and parses cleanly' {
        $bytes = [System.IO.File]::ReadAllBytes($scriptPath)
        $hasEmbeddedBom = $false
        $searchIndex = 1
        while ($searchIndex -le ($bytes.Length - 3))
        {
            $efIndex = [Array]::IndexOf($bytes, [byte]0xEF, $searchIndex)
            if ($efIndex -lt 0 -or $efIndex -gt ($bytes.Length - 3))
            {
                break
            }
            if ($bytes[$efIndex + 1] -eq 0xBB -and $bytes[$efIndex + 2] -eq 0xBF)
            {
                $hasEmbeddedBom = $true
                break
            }
            $searchIndex = $efIndex + 1
        }
        $hasEmbeddedBom | Should Be $false

        $tokens = $null
        $errors = $null
        $ast = [Management.Automation.Language.Parser]::ParseFile($scriptPath, [ref]$tokens, [ref]$errors)
        $errors.Count | Should Be 0

        $commands = @($ast.FindAll({
            param($node)
            $node -is [Management.Automation.Language.CommandAst]
        }, $true))
        $writeHostCmd = @($commands | Where-Object {
            $_.CommandElements.Count -ge 2 -and
            $_.CommandElements[1].Extent.Text -eq '"TestPass-EnsureMachineStateCore.ps1"'
        })
        $writeHostCmd.Count | Should Be 1
        $writeHostCmd[0].GetCommandName() | Should Be 'Write-Host'
    }
}

Describe 'TestPass-EnsureMachineStateCore error dialog cleanup' {
    . (Join-Path $PSScriptRoot 'TestPass-EnsureMachineStateCore.ps1') -FunctionsOnly

    It 'matches OS Application Error and crash dialogs correlated to known test hosts/apps: <Title> (<ProcessName>)' -TestCases @(
        @{ ClassName = '#32770'; Title = 'XamlIslandRootsTest Test Window: TE.ProcessHost.exe - Application Error'; ProcessName = 'csrss' },
        @{ ClassName = '#32770'; Title = 'TE.ProcessHost.exe - Application Error'; ProcessName = 'csrss' },
        @{ ClassName = '#32770'; Title = 'TE.ProcessHost.exe - System Error'; ProcessName = 'csrss' },
        @{ ClassName = '#32770'; Title = 'te.exe - Entry Point Not Found'; ProcessName = 'csrss' },
        @{ ClassName = '#32770'; Title = 'te.exe - Bad Image'; ProcessName = 'csrss' },
        @{ ClassName = '#32770'; Title = 'te.exe - Fatal Application Exit'; ProcessName = 'csrss' },
        @{ ClassName = '#32770'; Title = 'MUXControlsTestApp.exe - Application Error'; ProcessName = 'csrss' },
        @{ ClassName = '#32770'; Title = 'Microsoft Visual C++ Runtime Library'; ProcessName = 'TE.ProcessHost' },
        @{ ClassName = '#32770'; Title = 'TE.ProcessHost.exe has stopped working'; ProcessName = 'WerFault' },
        @{ ClassName = 'DirectUIHWND'; Title = 'MUXControlsTestApp.exe has stopped working'; ProcessName = 'WerFault' },
        @{ ClassName = 'DirectUIHWND'; Title = 'XamlIslandRootsTest Test Window: TE.ProcessHost.exe - Application Error'; ProcessName = 'werfaultsecure' }
    ) {
        param($ClassName, $Title, $ProcessName)

        [WinUITestInfra.ErrorDialogCleaner]::IsErrorDialog($ClassName, $Title, $ProcessName) | Should Be $true
    }

    It 'does not match unrelated apps, uncorrelated WER windows, or non-error dialogs: <ClassName> / <Title> (<ProcessName>)' -TestCases @(
        @{ ClassName = '#32770'; Title = 'Notes - Application Error'; ProcessName = 'Notes' },
        @{ ClassName = '#32770'; Title = 'Notes - Application Error'; ProcessName = 'csrss' },
        @{ ClassName = '#32770'; Title = 'notepad.exe - Application Error'; ProcessName = 'csrss' },
        @{ ClassName = '#32770'; Title = 'My Document: notepad.exe - Application Error'; ProcessName = 'csrss' },
        @{ ClassName = '#32770'; Title = 'Microsoft Visual C++ Runtime Library'; ProcessName = 'notepad' },
        @{ ClassName = 'DirectUIHWND'; Title = 'Windows Error Reporting'; ProcessName = 'WerFault' },
        @{ ClassName = 'DirectUIHWND'; Title = 'Windows Error Reporting'; ProcessName = 'werfaultsecure' },
        @{ ClassName = 'DirectUIHWND'; Title = 'notepad.exe has stopped working'; ProcessName = 'WerFault' },
        @{ ClassName = '#32770'; Title = 'TE.ProcessHost.exe - Application Error'; ProcessName = 'explorer' },
        @{ ClassName = 'ApplicationFrameWindow'; Title = 'TE.ProcessHost.exe - Application Error'; ProcessName = 'TE.ProcessHost' },
        @{ ClassName = 'Chrome_WidgetWin_1'; Title = 'Notes - Application Error'; ProcessName = 'Code' },
        @{ ClassName = '#32770'; Title = 'Open'; ProcessName = 'TE.ProcessHost' },
        @{ ClassName = '#32770'; Title = ''; ProcessName = 'TE.ProcessHost' },
        @{ ClassName = ''; Title = 'TE.ProcessHost.exe - Application Error'; ProcessName = 'csrss' }
    ) {
        param($ClassName, $Title, $ProcessName)

        [WinUITestInfra.ErrorDialogCleaner]::IsErrorDialog($ClassName, $Title, $ProcessName) | Should Be $false
    }

    It 'discovers via EnumWindows scan and dismisses only the targeted #32770 modal dialog by HWND and PID' {
        $marker = "PesterErrorDialogStandIn-$([guid]::NewGuid().ToString('N'))"
        $dialogTitle = "$marker`: TE.ProcessHost.exe - Application Error"

        # Place the helper script under a path containing spaces to verify Start-Process -File quoting.
        $helperDir = Join-Path $TestDrive 'dir with spaces'
        New-Item -ItemType Directory -Path $helperDir -Force | Out-Null
        $helperScript = Join-Path $helperDir 'show error dialog.ps1'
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
        $standIn = Start-Process -FilePath $psExe -ArgumentList @('-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-File', "`"$helperScript`"") -WindowStyle Hidden -PassThru
        try
        {
            # Wait for the #32770 MessageBox window to appear before invoking cleanup.
            $deadline = (Get-Date).AddSeconds(10)
            $standInHwnd = [IntPtr]::Zero
            while ((Get-Date) -lt $deadline)
            {
                if ($standIn.HasExited)
                {
                    break
                }
                $standIn.Refresh()
                if ($standIn.MainWindowHandle -ne [IntPtr]::Zero -and $standIn.MainWindowTitle -eq $dialogTitle)
                {
                    $standInHwnd = $standIn.MainWindowHandle
                    break
                }
                Start-Sleep -Milliseconds 50
            }
            ($standInHwnd -ne [IntPtr]::Zero) | Should Be $true

            # Verify the read-only EnumWindows scan skips powershell under the default production allowlist
            # and discovers this exact stand-in window when powershell is allowlisted.
            $defaultScan = @([WinUITestInfra.ErrorDialogCleaner]::FindLingeringErrorDialogs() | Where-Object { $_.Handle -eq $standInHwnd })
            $defaultScan.Count | Should Be 0

            $allowlistedScan = @([WinUITestInfra.ErrorDialogCleaner]::FindLingeringErrorDialogs(@('powershell')) | Where-Object { $_.Handle -eq $standInHwnd })
            $allowlistedScan.Count | Should Be 1
            $allowlistedScan[0].ProcessId | Should Be $standIn.Id
            $allowlistedScan[0].ClassName | Should Be '#32770'
            $allowlistedScan[0].Title | Should Be $dialogTitle

            # Production default allowlist excludes powershell.exe, so the targeted path leaves it alone.
            $skippedByOwner = @(Clear-LingeringErrorDialogs -TargetHandle $allowlistedScan[0].Handle -TargetProcessId $allowlistedScan[0].ProcessId -WaitTimeoutMilliseconds 500)
            $skippedByOwner.Count | Should Be 0
            $standIn.HasExited | Should Be $false

            # Mismatched PID must also be rejected even when powershell is allowlisted.
            $skippedByPid = @(Clear-LingeringErrorDialogs -TargetHandle $allowlistedScan[0].Handle -TargetProcessId ($standIn.Id + 1) -KnownTestProcesses @('powershell') -WaitTimeoutMilliseconds 500)
            $skippedByPid.Count | Should Be 0
            $standIn.HasExited | Should Be $false

            # Single-window dismissal with the discovered HWND and PID closes only this stand-in.
            $results = @(Clear-LingeringErrorDialogs -TargetHandle $allowlistedScan[0].Handle -TargetProcessId $allowlistedScan[0].ProcessId -KnownTestProcesses @('powershell') -WaitTimeoutMilliseconds 3000)
            $results.Count | Should Be 1
            $results[0].Handle | Should Be $standInHwnd
            $results[0].ProcessId | Should Be $standIn.Id
            $results[0].Title | Should Be $dialogTitle
            $results[0].Dismissed | Should Be $true
            $results[0].Method | Should Be 'PostMessage'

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

    It 'does not activate unrecognized buttons when a matched #32770 dialog has no OK or Cancel button' {
        $marker = "PesterNoOkCancelStandIn-$([guid]::NewGuid().ToString('N'))"
        $dialogTitle = "$marker`: TE.ProcessHost.exe - Application Error"

        $helperDir = Join-Path $TestDrive 'no ok cancel dir'
        New-Item -ItemType Directory -Path $helperDir -Force | Out-Null
        $helperScript = Join-Path $helperDir 'show yes no dialog.ps1'
        # MB_ICONERROR (0x10) | MB_YESNO (0x04) = 0x14: has IDYES (6) and IDNO (7), no IDOK/IDCANCEL.
        @"
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class StandInYesNoBox
{
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern int MessageBoxTimeoutW(IntPtr hWnd, string text, string caption, uint type, ushort languageId, uint milliseconds);
}
'@
`$rc = [StandInYesNoBox]::MessageBoxTimeoutW([IntPtr]::Zero, 'No OK/Cancel buttons', '$dialogTitle', 0x00000014, 0, 15000)
exit `$rc
"@ | Set-Content -LiteralPath $helperScript -Encoding UTF8

        $psExe = Join-Path $PSHOME 'powershell.exe'
        $standIn = Start-Process -FilePath $psExe -ArgumentList @('-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-File', "`"$helperScript`"") -WindowStyle Hidden -PassThru
        try
        {
            $deadline = (Get-Date).AddSeconds(10)
            $standInHwnd = [IntPtr]::Zero
            while ((Get-Date) -lt $deadline)
            {
                if ($standIn.HasExited)
                {
                    break
                }
                $standIn.Refresh()
                if ($standIn.MainWindowHandle -ne [IntPtr]::Zero -and $standIn.MainWindowTitle -eq $dialogTitle)
                {
                    $standInHwnd = $standIn.MainWindowHandle
                    break
                }
                Start-Sleep -Milliseconds 50
            }
            ($standInHwnd -ne [IntPtr]::Zero) | Should Be $true

            # Without IDOK/IDCANCEL, cleaner sends only WM_CLOSE (which MB_YESNO ignores) and must NOT click Yes/No.
            $results = @(Clear-LingeringErrorDialogs -TargetHandle $standInHwnd -TargetProcessId $standIn.Id -KnownTestProcesses @('powershell') -WaitTimeoutMilliseconds 250)
            $results.Count | Should Be 1
            $results[0].Dismissed | Should Be $false
            $standIn.HasExited | Should Be $false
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

    $checkedRegAddFn = @($ast.FindAll({
        param($node)
        $node -is [Management.Automation.Language.FunctionDefinitionAst] -and $node.Name -eq 'Invoke-CheckedRegAdd'
    }, $true))
    if ($checkedRegAddFn.Count -ne 1) { throw 'Invoke-CheckedRegAdd was not found.' }
    . ([scriptblock]::Create($checkedRegAddFn[0].Extent.Text))

    It 'parses cleanly with no syntax errors' {
        $errors.Count | Should Be 0
    }

    It 'configures WER DontShowUI and Windows ErrorMode via Invoke-CheckedRegAdd while retaining LocalDumps' {
        $content | Should Match 'Invoke-CheckedRegAdd[^\r\n]+Windows Error Reporting[^\r\n]+DontShowUI[^\r\n]+"1"[^\r\n]+"/reg:32"'
        $content | Should Match 'Invoke-CheckedRegAdd[^\r\n]+Policies\\Microsoft\\Windows\\Windows Error Reporting[^\r\n]+DontShowUI[^\r\n]+"1"[^\r\n]+"/reg:32"'
        $content | Should Match 'Invoke-CheckedRegAdd[^\r\n]+Windows Error Reporting[^\r\n]+DontShowUI[^\r\n]+"1"[^\r\n]+"/reg:64"'
        $content | Should Match 'Invoke-CheckedRegAdd[^\r\n]+Policies\\Microsoft\\Windows\\Windows Error Reporting[^\r\n]+DontShowUI[^\r\n]+"1"[^\r\n]+"/reg:64"'
        $content | Should Match 'Invoke-CheckedRegAdd[^\r\n]+Control\\Windows[^\r\n]+ErrorMode[^\r\n]+"2"'
        $content | Should Match 'Windows Error Reporting\\LocalDumps'
    }

    It 'throws from Invoke-CheckedRegAdd when a registry write fails so setup is not marked complete' {
        $failingStub = Join-Path $TestDrive 'fail-reg.cmd'
        "@exit /b 5" | Set-Content -LiteralPath $failingStub -Encoding ASCII
        { Invoke-CheckedRegAdd -RegExecutable $failingStub -RegArguments @('HKLM\Software\Test', '/v', 'DontShowUI', '/t', 'REG_DWORD', '/d', '1', '/f') } |
            Should Throw 'exit code 5'

        $succeedingStub = Join-Path $TestDrive 'ok-reg.cmd'
        "@exit /b 0" | Set-Content -LiteralPath $succeedingStub -Encoding ASCII
        Invoke-CheckedRegAdd -RegExecutable $succeedingStub -RegArguments @('HKLM\Software\Test', '/v', 'DontShowUI', '/t', 'REG_DWORD', '/d', '1', '/f')
    }
}
