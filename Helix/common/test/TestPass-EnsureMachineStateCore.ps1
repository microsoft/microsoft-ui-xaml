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

        // Known TAEF hosts and WinUI test apps (matching TestPass-EnsureMachineState*.ps1 and
        // TestPass-OneTimeMachineSetup.ps1 LocalDumps entries). Production cleanup only acts on
        // crash dialogs correlated to these executables so unrelated desktop apps are never touched.
        public static readonly string[] DefaultKnownTestProcesses = new string[]
        {
            "te",
            "te.processhost",
            "taefhostapp",
            "TaefHostAppManaged",
            "MUXControlsTestApp",
            "MUXControlsTestApp.TAEF.Desktop",
            "IXMPTestApp",
            "NugetPackageTestApp",
            "NugetPackageTestAppCX",
            "AppThatUsesMUXIndirectly",
            "AppUIBasics",
            "WinUIGallery.Desktop",
            "WinUICsDesktopSampleApp",
            "WinUICppDesktopSampleApp",
            "WinUICppIslandsSampleApp",
            "DisableXamlGeneratedMainCs",
            "DisableXamlGeneratedMainNoCtorCs",
            "DisableXamlGeneratedMainCpp",
            "DisableXamlGeneratedMainNoCtorCpp"
        };

        private static readonly string[] HardErrorTitleSuffixes = new string[]
        {
            " - Application Error",
            " - System Error",
            " - Entry Point Not Found",
            " - Bad Image",
            " - Fatal Application Exit"
        };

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

        private static string NormalizeProcessName(string name)
        {
            if (string.IsNullOrWhiteSpace(name))
            {
                return string.Empty;
            }

            string trimmed = name.Trim();
            if (trimmed.EndsWith(".exe", StringComparison.OrdinalIgnoreCase))
            {
                trimmed = trimmed.Substring(0, trimmed.Length - 4);
            }

            return trimmed;
        }

        public static bool IsWerFaultProcess(string processName)
        {
            string normalized = NormalizeProcessName(processName);
            return string.Equals(normalized, "WerFault", StringComparison.OrdinalIgnoreCase)
                || string.Equals(normalized, "WerFaultSecure", StringComparison.OrdinalIgnoreCase);
        }

        private static bool IsKnownTestProcess(string processName, string[] knownTestProcesses)
        {
            string normalized = NormalizeProcessName(processName);
            if (string.IsNullOrEmpty(normalized) || knownTestProcesses == null)
            {
                return false;
            }

            foreach (string candidate in knownTestProcesses)
            {
                if (string.Equals(normalized, NormalizeProcessName(candidate), StringComparison.OrdinalIgnoreCase))
                {
                    return true;
                }
            }

            return false;
        }

        private static string ExtractExecutableFromCaptionPrefix(string prefix)
        {
            if (string.IsNullOrWhiteSpace(prefix))
            {
                return string.Empty;
            }

            string trimmed = prefix.Trim();
            int separatorIndex = trimmed.LastIndexOf(": ", StringComparison.Ordinal);
            if (separatorIndex >= 0)
            {
                trimmed = trimmed.Substring(separatorIndex + 2).Trim();
            }

            return NormalizeProcessName(trimmed);
        }

        private static string ExtractFaultingExecutableFromHardErrorTitle(string title)
        {
            if (string.IsNullOrWhiteSpace(title))
            {
                return string.Empty;
            }

            string trimmed = title.Trim();
            foreach (string suffix in HardErrorTitleSuffixes)
            {
                if (trimmed.EndsWith(suffix, StringComparison.OrdinalIgnoreCase))
                {
                    string prefix = trimmed.Substring(0, trimmed.Length - suffix.Length);
                    return ExtractExecutableFromCaptionPrefix(prefix);
                }
            }

            return string.Empty;
        }

        private static string ExtractFaultingExecutableFromWerTitle(string title)
        {
            string fromHardError = ExtractFaultingExecutableFromHardErrorTitle(title);
            if (!string.IsNullOrEmpty(fromHardError))
            {
                return fromHardError;
            }

            if (string.IsNullOrWhiteSpace(title))
            {
                return string.Empty;
            }

            string trimmed = title.Trim();
            const string stoppedWorkingSuffix = " has stopped working";
            if (trimmed.EndsWith(stoppedWorkingSuffix, StringComparison.OrdinalIgnoreCase))
            {
                string prefix = trimmed.Substring(0, trimmed.Length - stoppedWorkingSuffix.Length);
                return ExtractExecutableFromCaptionPrefix(prefix);
            }

            return string.Empty;
        }

        private static bool IsRecognizedInProcessErrorTitle(string title)
        {
            if (!string.IsNullOrEmpty(ExtractFaultingExecutableFromHardErrorTitle(title)))
            {
                return true;
            }

            string trimmed = title.Trim();
            return string.Equals(trimmed, "Microsoft Visual C++ Runtime Library", StringComparison.OrdinalIgnoreCase)
                || trimmed.EndsWith(" has stopped working", StringComparison.OrdinalIgnoreCase);
        }

        public static bool IsErrorDialog(string className, string title, string processName)
        {
            return IsErrorDialog(className, title, processName, DefaultKnownTestProcesses);
        }

        public static bool IsErrorDialog(string className, string title, string processName, string[] knownTestProcesses)
        {
            if (string.IsNullOrWhiteSpace(title) || knownTestProcesses == null || knownTestProcesses.Length == 0)
            {
                return false;
            }

            string normalizedOwner = NormalizeProcessName(processName);
            if (string.IsNullOrEmpty(normalizedOwner))
            {
                return false;
            }

            bool isDialogClass = string.Equals(className, "#32770", StringComparison.Ordinal);

            // Hard-error #32770 dialogs owned by csrss.exe: require the faulting executable named
            // in the caption (e.g., "<Window>: TE.ProcessHost.exe - Application Error") to match a
            // known test host or test app.
            if (string.Equals(normalizedOwner, "csrss", StringComparison.OrdinalIgnoreCase))
            {
                if (!isDialogClass)
                {
                    return false;
                }

                string faultingExe = ExtractFaultingExecutableFromHardErrorTitle(title);
                return IsKnownTestProcess(faultingExe, knownTestProcesses);
            }

            // WER dialogs owned by WerFault/WerFaultSecure: only act when the caption explicitly
            // identifies a known test host or test app; skip uncorrelated or generic WER windows.
            if (IsWerFaultProcess(normalizedOwner))
            {
                string faultingExe = ExtractFaultingExecutableFromWerTitle(title);
                return IsKnownTestProcess(faultingExe, knownTestProcesses);
            }

            // In-process modal error/CRT dialogs owned directly by a known test host or test app.
            if (isDialogClass && IsKnownTestProcess(normalizedOwner, knownTestProcesses))
            {
                return IsRecognizedInProcessErrorTitle(title);
            }

            return false;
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

        private static void DismissMatchedDialog(ErrorDialogDismissResult item, int effectiveTimeout)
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
                    return;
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
                return;
            }

            // Do not force-kill csrss.exe or WerFault.exe (a visible reporter may still be writing a dump).
            item.Dismissed = false;
            item.Method = "Failed";
        }

        public static ErrorDialogDismissResult DismissErrorDialogWindow(IntPtr hWnd, int expectedProcessId, int waitTimeoutMs)
        {
            return DismissErrorDialogWindow(hWnd, expectedProcessId, waitTimeoutMs, DefaultKnownTestProcesses);
        }

        public static ErrorDialogDismissResult DismissErrorDialogWindow(
            IntPtr hWnd,
            int expectedProcessId,
            int waitTimeoutMs,
            string[] knownTestProcesses)
        {
            if (hWnd == IntPtr.Zero || expectedProcessId <= 0 || !IsWindow(hWnd) || !IsWindowVisible(hWnd))
            {
                return null;
            }

            uint rawPid = 0;
            GetWindowThreadProcessId(hWnd, out rawPid);
            int actualPid = unchecked((int)rawPid);
            if (actualPid != expectedProcessId)
            {
                return null;
            }

            string className = GetClassNameSafe(hWnd);
            string title = GetWindowTextSafe(hWnd);
            string processName = GetProcessNameSafe(actualPid);
            if (!IsErrorDialog(className, title, processName, knownTestProcesses))
            {
                return null;
            }

            ErrorDialogDismissResult item = new ErrorDialogDismissResult
            {
                Handle = hWnd,
                Title = title,
                ClassName = className,
                ProcessId = actualPid,
                ProcessName = processName
            };

            DismissMatchedDialog(item, Math.Max(100, waitTimeoutMs));
            return item;
        }

        public static ErrorDialogDismissResult[] DismissLingeringErrorDialogs(int waitTimeoutMs)
        {
            return DismissLingeringErrorDialogs(waitTimeoutMs, DefaultKnownTestProcesses);
        }

        public static ErrorDialogDismissResult[] DismissLingeringErrorDialogs(int waitTimeoutMs, string[] knownTestProcesses)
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

                if (IsErrorDialog(className, title, processName, knownTestProcesses))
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
                DismissMatchedDialog(item, effectiveTimeout);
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
        [int]$WaitTimeoutMilliseconds = 1000,
        [IntPtr]$TargetHandle = [IntPtr]::Zero,
        [int]$TargetProcessId = 0,
        [string[]]$KnownTestProcesses = [WinUITestInfra.ErrorDialogCleaner]::DefaultKnownTestProcesses
    )

    if ($TargetHandle -ne [IntPtr]::Zero -or $TargetProcessId -gt 0)
    {
        $single = [WinUITestInfra.ErrorDialogCleaner]::DismissErrorDialogWindow(
            $TargetHandle,
            $TargetProcessId,
            $WaitTimeoutMilliseconds,
            $KnownTestProcesses)
        $results = if ($null -ne $single) { @($single) } else { @() }
    }
    else
    {
        $results = @([WinUITestInfra.ErrorDialogCleaner]::DismissLingeringErrorDialogs(
            $WaitTimeoutMilliseconds,
            $KnownTestProcesses))
    }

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

Write-Host "TestPass-EnsureMachineStateCore.ps1"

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
