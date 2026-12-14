[CmdletBinding()]
param(
    [switch]$FunctionsOnly
)

if (-not ('WinUITestInfra.ErrorDialogCleaner' -as [type]))
{
    Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

namespace WinUITestInfra
{
    public sealed class ErrorDialogDismissResult
    {
        public IntPtr Handle;
        public string Title;
        public string ClassName;
        public int ProcessId;
        public string ProcessName;
        public bool Dismissed;
        public string Method;
        public int LastError;
    }

    public static class ErrorDialogCleaner
    {
        private const uint WM_CLOSE = 0x0010;
        private const uint WM_COMMAND = 0x0111;
        private const uint BM_CLICK = 0x00F5;
        private const int IDOK = 1;
        private const int IDCANCEL = 2;

        private delegate bool EnumWindowsProc(IntPtr hWnd, IntPtr lParam);

        [DllImport("user32.dll")]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool EnumWindows(EnumWindowsProc lpEnumFunc, IntPtr lParam);

        [DllImport("user32.dll")]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool EnumChildWindows(IntPtr hWndParent, EnumWindowsProc lpEnumFunc, IntPtr lParam);

        [DllImport("user32.dll")]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool IsWindow(IntPtr hWnd);

        [DllImport("user32.dll")]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool IsWindowVisible(IntPtr hWnd);

        [DllImport("user32.dll", CharSet = CharSet.Unicode)]
        private static extern int GetWindowTextLengthW(IntPtr hWnd);

        [DllImport("user32.dll", CharSet = CharSet.Unicode)]
        private static extern int GetWindowTextW(IntPtr hWnd, StringBuilder lpString, int nMaxCount);

        [DllImport("user32.dll", CharSet = CharSet.Unicode)]
        private static extern int GetClassNameW(IntPtr hWnd, StringBuilder lpClassName, int nMaxCount);

        [DllImport("user32.dll")]
        private static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint lpdwProcessId);

        [DllImport("user32.dll")]
        private static extern IntPtr GetDlgItem(IntPtr hDlg, int nIDDlgItem);

        [DllImport("user32.dll")]
        private static extern int GetDlgCtrlID(IntPtr hWnd);

        [DllImport("user32.dll", SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool PostMessageW(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);

        public static bool IsWerFaultProcess(string processName)
        {
            if (string.IsNullOrEmpty(processName))
            {
                return false;
            }

            return string.Equals(processName, "WerFault", StringComparison.OrdinalIgnoreCase)
                || string.Equals(processName, "WerFaultSecure", StringComparison.OrdinalIgnoreCase);
        }

        public static bool IsErrorDialog(string className, string title, string processName)
        {
            if (IsWerFaultProcess(processName))
            {
                return true;
            }

            if (!string.Equals(className, "#32770", StringComparison.Ordinal))
            {
                return false;
            }

            if (string.IsNullOrWhiteSpace(title))
            {
                return false;
            }

            string trimmed = title.Trim();
            return trimmed.EndsWith(" - Application Error", StringComparison.OrdinalIgnoreCase)
                || trimmed.EndsWith(" - System Error", StringComparison.OrdinalIgnoreCase)
                || trimmed.EndsWith(" - Entry Point Not Found", StringComparison.OrdinalIgnoreCase)
                || trimmed.EndsWith(" - Bad Image", StringComparison.OrdinalIgnoreCase)
                || trimmed.EndsWith(" - Fatal Application Exit", StringComparison.OrdinalIgnoreCase)
                || string.Equals(trimmed, "Microsoft Visual C++ Runtime Library", StringComparison.OrdinalIgnoreCase)
                || trimmed.IndexOf(" has stopped working", StringComparison.OrdinalIgnoreCase) >= 0;
        }

        private static string GetWindowTextSafe(IntPtr hWnd)
        {
            int length = GetWindowTextLengthW(hWnd);
            if (length <= 0)
            {
                return string.Empty;
            }

            StringBuilder sb = new StringBuilder(length + 1);
            GetWindowTextW(hWnd, sb, sb.Capacity);
            return sb.ToString();
        }

        private static string GetClassNameSafe(IntPtr hWnd)
        {
            StringBuilder sb = new StringBuilder(256);
            int len = GetClassNameW(hWnd, sb, sb.Capacity);
            return len > 0 ? sb.ToString(0, len) : string.Empty;
        }

        private static string GetProcessNameSafe(int pid)
        {
            if (pid <= 0)
            {
                return string.Empty;
            }

            try
            {
                using (Process proc = Process.GetProcessById(pid))
                {
                    return proc.ProcessName ?? string.Empty;
                }
            }
            catch
            {
                return string.Empty;
            }
        }

        private static IntPtr FindDismissButton(IntPtr dialogHwnd, out int controlId)
        {
            IntPtr okButton = GetDlgItem(dialogHwnd, IDOK);
            if (okButton != IntPtr.Zero)
            {
                controlId = IDOK;
                return okButton;
            }

            IntPtr cancelButton = GetDlgItem(dialogHwnd, IDCANCEL);
            if (cancelButton != IntPtr.Zero)
            {
                controlId = IDCANCEL;
                return cancelButton;
            }

            IntPtr firstButton = IntPtr.Zero;
            int firstButtonId = 0;
            EnumChildWindows(dialogHwnd, (child, lParam) =>
            {
                if (string.Equals(GetClassNameSafe(child), "Button", StringComparison.OrdinalIgnoreCase))
                {
                    firstButton = child;
                    firstButtonId = GetDlgCtrlID(child);
                    return false;
                }
                return true;
            }, IntPtr.Zero);

            controlId = firstButtonId;
            return firstButton;
        }

        private static bool WaitForWindowGone(IntPtr hWnd, int timeoutMs)
        {
            Stopwatch sw = Stopwatch.StartNew();
            while (sw.ElapsedMilliseconds < timeoutMs)
            {
                if (!IsWindow(hWnd) || !IsWindowVisible(hWnd))
                {
                    return true;
                }
                Thread.Sleep(25);
            }

            return !IsWindow(hWnd) || !IsWindowVisible(hWnd);
        }

        public static ErrorDialogDismissResult[] DismissLingeringErrorDialogs(int waitTimeoutMs)
        {
            int effectiveTimeout = Math.Max(100, waitTimeoutMs);
            List<ErrorDialogDismissResult> matches = new List<ErrorDialogDismissResult>();

            EnumWindows((hWnd, lParam) =>
            {
                if (!IsWindowVisible(hWnd))
                {
                    return true;
                }

                string className = GetClassNameSafe(hWnd);
                string title = GetWindowTextSafe(hWnd);
                uint rawPid = 0;
                GetWindowThreadProcessId(hWnd, out rawPid);
                int pid = unchecked((int)rawPid);
                string processName = GetProcessNameSafe(pid);

                if (IsErrorDialog(className, title, processName))
                {
                    matches.Add(new ErrorDialogDismissResult
                    {
                        Handle = hWnd,
                        Title = title,
                        ClassName = className,
                        ProcessId = pid,
                        ProcessName = processName
                    });
                }

                return true;
            }, IntPtr.Zero);

            foreach (ErrorDialogDismissResult item in matches)
            {
                int lastError = 0;
                int halfTimeout = Math.Max(50, effectiveTimeout / 2);
                int buttonId = 0;
                IntPtr buttonHwnd = FindDismissButton(item.Handle, out buttonId);
                if (buttonHwnd != IntPtr.Zero)
                {
                    if (buttonId > 0)
                    {
                        if (!PostMessageW(item.Handle, WM_COMMAND, new IntPtr(buttonId), buttonHwnd))
                        {
                            lastError = Marshal.GetLastWin32Error();
                        }
                    }
                    else
                    {
                        if (!PostMessageW(buttonHwnd, BM_CLICK, IntPtr.Zero, IntPtr.Zero))
                        {
                            lastError = Marshal.GetLastWin32Error();
                        }
                    }

                    if (WaitForWindowGone(item.Handle, halfTimeout))
                    {
                        item.Dismissed = true;
                        item.Method = "PostMessage";
                        item.LastError = lastError;
                        continue;
                    }
                }

                if (!PostMessageW(item.Handle, WM_CLOSE, IntPtr.Zero, IntPtr.Zero) && lastError == 0)
                {
                    lastError = Marshal.GetLastWin32Error();
                }

                item.LastError = lastError;
                if (WaitForWindowGone(item.Handle, effectiveTimeout))
                {
                    item.Dismissed = true;
                    item.Method = "PostMessage";
                    continue;
                }

                // Never terminate system processes such as csrss.exe; only terminate WerFault UI processes.
                if (IsWerFaultProcess(item.ProcessName) && item.ProcessId > 0)
                {
                    try
                    {
                        using (Process proc = Process.GetProcessById(item.ProcessId))
                        {
                            proc.Kill();
                            proc.WaitForExit(effectiveTimeout);
                        }
                    }
                    catch
                    {
                    }

                    if (WaitForWindowGone(item.Handle, effectiveTimeout))
                    {
                        item.Dismissed = true;
                        item.Method = "KillWerFault";
                        continue;
                    }
                }

                item.Dismissed = false;
                item.Method = "Failed";
            }

            return matches.ToArray();
        }
    }
}
'@
}

function Clear-LingeringErrorDialogs
{
    param(
        [int]$WaitTimeoutMilliseconds = 1000
    )

    $results = @([WinUITestInfra.ErrorDialogCleaner]::DismissLingeringErrorDialogs($WaitTimeoutMilliseconds))
    foreach ($result in $results)
    {
        if ($result.Dismissed)
        {
            Write-Host "Dismissed lingering error dialog '$($result.Title)' (class=$($result.ClassName), pid=$($result.ProcessId), proc=$($result.ProcessName), method=$($result.Method))"
        }
        else
        {
            Write-Host "WARNING: Failed to dismiss lingering error dialog '$($result.Title)' (class=$($result.ClassName), pid=$($result.ProcessId), proc=$($result.ProcessName), lastError=$($result.LastError))"
        }
    }

    return $results
}

if ($FunctionsOnly.IsPresent)
{
    return
}

﻿Write-Host "TestPass-EnsureMachineStateCore.ps1"

# List all processes to aid debugging:
Write-Host "(Skipping process listing to save time)"
#Write-Host "All processes running:"
#Get-Process | Format-Table -AutoSize

# Dismiss any lingering OS/WER modal crash dialogs (e.g., "* - Application Error") left behind by a
# previously crashed test host; Shell.Application.MinimizeAll() cannot minimize #32770 modal dialogs.
Clear-LingeringErrorDialogs | Out-Null

# Kill any instances of Windows Security Alert:
$windowTitleToMatch = "*Windows Security Alert*"
$procs = Get-Process | Where {$_.MainWindowTitle -like $windowTitleToMatch}
foreach ($proc in $procs)
{
    Write-Host "Found process with '$windowTitleToMatch' title: $proc"
    $proc.Kill();
}

$windowTitleToMatch = "*Install a new build*"
$procs = Get-Process | Where {$_.MainWindowTitle -like $windowTitleToMatch}
foreach ($proc in $procs)
{
    Write-Host "Found process with '$windowTitleToMatch' title: $proc"
    $proc.Kill();
}

# Minimize all windows:
$shell = New-Object -ComObject "Shell.Application"
$shell.minimizeall()

# Kill any running test processes
$testProcessNames = @(
    "te",
    "te.processhost",
    "dhandler", 
    "StartMenuExperienceHost",
    "TextInputHost",
    "ShellExperienceHost")
foreach($testProcessName in $testProcessNames)
{
    $procs = Get-Process -Name $testProcessName -ErrorAction SilentlyContinue
    foreach($proc in $procs) 
    { 
        Write-Host "Found running proc: $($proc.Name) - $($proc.Id)" 
        Write-Host "Killing Process" 
        Stop-Process $proc -Force
    }
}

if(Test-Path TestPass-EnsureMachineState.ps1)
{
    & ./TestPass-EnsureMachineState.ps1
}
