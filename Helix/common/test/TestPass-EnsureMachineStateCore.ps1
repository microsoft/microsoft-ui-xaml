[CmdletBinding()]
param(
    [switch]$FunctionsOnly,

    # When set, runs targeted bounded recovery after an AppX 0x80073D05 failure: kills TAEF host processes, fails if
    # any zombie host process survives, stops orphaned TAEF ETW traces, and (when -RecoverAppxPackageFamilyName is
    # supplied) removes the verified stale package family and its orphaned ApplicationData folder.
    [switch]$RecoverAppx,

    [string]$RecoverAppxPackageFamilyName = ""
)

function Stop-ProcessAndVerifyExit
{
    param(
        [Parameter(Mandatory = $true)]
        [object]$Process,

        [int]$WaitTimeoutMilliseconds = 5000,

        [int]$PollIntervalMilliseconds = 100
    )

    $procName = $Process.Name
    $procId = $Process.Id
    Write-Host "Found running proc: $procName - $procId"
    Write-Host "Killing Process"

    $pinnedSafeHandle = $null
    $origStartTime = $null

    try
    {
        if ($Process -is [System.Diagnostics.Process])
        {
            # Accessing Name/Id does not open an OS process handle. Open and retain SafeHandle on $Process before
            # terminating so Windows cannot recycle $procId while we terminate and poll.
            try
            {
                $pinnedSafeHandle = $Process.SafeHandle
            }
            catch
            {
                # A process already stuck terminating in the kernel or restricted may reject SafeHandle; fall back to
                # Name/StartTime identity checks during polling instead of assuming it has left the process table.
            }

            try { $origStartTime = $Process.StartTime } catch { }
        }
        elseif ($Process.PSObject.Properties['StartTime'])
        {
            $origStartTime = $Process.StartTime
        }

        if ($pinnedSafeHandle -and -not $pinnedSafeHandle.IsInvalid -and -not $pinnedSafeHandle.IsClosed)
        {
            try
            {
                $Process.Kill()
            }
            catch [InvalidOperationException]
            {
                # Process is already exiting or exited; still verify below that it leaves the process table.
            }
            catch
            {
                Stop-Process -Id $procId -Force -ErrorAction SilentlyContinue
            }
        }
        else
        {
            Stop-Process -Id $procId -Force -ErrorAction SilentlyContinue
        }

        $deadline = [DateTime]::UtcNow.AddMilliseconds($WaitTimeoutMilliseconds)
        while ($true)
        {
            $stillPresent = Get-Process -Id $procId -ErrorAction SilentlyContinue
            if (-not $stillPresent)
            {
                return $true
            }

            try
            {
                # Verify process identity so a recycled PID cannot be mistaken for a zombie.
                if ($stillPresent.Name -ne $procName)
                {
                    return $true
                }

                if ($null -ne $origStartTime)
                {
                    $currentStartTime = $null
                    if ($stillPresent -is [System.Diagnostics.Process])
                    {
                        try { $currentStartTime = $stillPresent.StartTime } catch { }
                    }
                    elseif ($stillPresent.PSObject.Properties['StartTime'])
                    {
                        $currentStartTime = $stillPresent.StartTime
                    }

                    if (($null -ne $currentStartTime) -and ($currentStartTime -ne $origStartTime))
                    {
                        return $true
                    }
                }
            }
            finally
            {
                if ($stillPresent -is [IDisposable])
                {
                    try { $stillPresent.Dispose() } catch { }
                }
            }

            if ([DateTime]::UtcNow -ge $deadline)
            {
                Write-Host "Warning: Process $procName ($procId) is still present after Stop-Process -Force; it may be stuck terminating in the kernel and holding AppX package handles open."
                return $false
            }

            Start-Sleep -Milliseconds $PollIntervalMilliseconds
        }
    }
    finally
    {
        if ($Process -is [IDisposable])
        {
            try { $Process.Dispose() } catch { }
        }
    }
}

function Invoke-BoundedLogman
{
    param(
        [Parameter(Mandatory = $true)]
        [string]$LogmanExecutable,

        [Parameter(Mandatory = $true)]
        [string]$Action,

        [Parameter(Mandatory = $true)]
        [string]$TraceName,

        [double]$TimeoutSeconds = 10
    )

    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $ext = [IO.Path]::GetExtension($LogmanExecutable)
    if ($ext -match '^\.(cmd|bat)$')
    {
        $psi.FileName = if ($env:ComSpec) { $env:ComSpec } else { Join-Path ([Environment]::GetFolderPath('System')) 'cmd.exe' }
        $psi.Arguments = "/d /c `"`"$LogmanExecutable`" $Action `"$TraceName`" -ets`""
    }
    else
    {
        $psi.FileName = $LogmanExecutable
        $psi.Arguments = "$Action `"$TraceName`" -ets"
    }
    $psi.UseShellExecute = $false
    $psi.CreateNoWindow = $true
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true

    $proc = $null
    try
    {
        $proc = [System.Diagnostics.Process]::Start($psi)
        $stdoutTask = $proc.StandardOutput.ReadToEndAsync()
        $stderrTask = $proc.StandardError.ReadToEndAsync()
        $timeoutMs = [int][math]::Max(1, [math]::Round($TimeoutSeconds * 1000))
        $exited = $proc.WaitForExit($timeoutMs)

        if (-not $exited)
        {
            $procId = $proc.Id
            try
            {
                $taskkill = Join-Path ([Environment]::GetFolderPath('System')) 'taskkill.exe'
                if (Test-Path -LiteralPath $taskkill -PathType Leaf)
                {
                    $tk = Start-Process -FilePath $taskkill -ArgumentList "/PID $procId /T /F" -NoNewWindow -PassThru -ErrorAction SilentlyContinue
                    if ($tk)
                    {
                        [void]$tk.WaitForExit(3000)
                        $tk.Dispose()
                    }
                }
            }
            catch { }

            try
            {
                if (-not $proc.HasExited)
                {
                    $proc.Kill()
                    [void]$proc.WaitForExit(2000)
                }
            }
            catch { }

            return [pscustomobject]@{
                TimedOut = $true
                ExitCode = -1
                Output   = ""
            }
        }

        $outText = ""
        if ($stdoutTask.Wait(1000)) { $outText += $stdoutTask.Result }
        if ($stderrTask.Wait(1000)) { $outText += " " + $stderrTask.Result }
        return [pscustomobject]@{
            TimedOut = $false
            ExitCode = $proc.ExitCode
            Output   = $outText.Trim()
        }
    }
    finally
    {
        if ($proc)
        {
            try { $proc.Dispose() } catch { }
        }
    }
}

function Stop-OrphanedTaefEtwTraces
{
    # When te.exe is forcibly killed (for example by TaefHangWatchdog), its kernel ETW session stays active and causes
    # subsequent te.exe /enableEtwLogging launches to stall for ~6 minutes (0x800700B7 / 0x800705B4). Both query and
    # stop are bounded so a stalled logman call can never hang the pre-run path before the watchdog is armed.
    param(
        [string[]]$TraceNames = @("TaefEnableEtwLoggingTrace_Kernel"),
        [string]$LogmanPath = "logman.exe",
        [double]$TimeoutSeconds = 10
    )

    $logman = Get-Command -Name $LogmanPath -ErrorAction SilentlyContinue
    if (-not $logman)
    {
        return
    }

    $logmanExe = if ($logman.Source) { $logman.Source } else { $LogmanPath }
    if ($TimeoutSeconds -le 0)
    {
        $TimeoutSeconds = 10
    }

    try
    {
        foreach ($traceName in $TraceNames)
        {
            $queryResult = Invoke-BoundedLogman -LogmanExecutable $logmanExe -Action "query" -TraceName $traceName -TimeoutSeconds $TimeoutSeconds
            if ($queryResult.TimedOut)
            {
                Write-Host "Warning: Timed out after $TimeoutSeconds second(s) querying orphaned TAEF ETW trace '$traceName'; skipping ETW cleanup."
                continue
            }

            if ($queryResult.ExitCode -eq 0)
            {
                Write-Host "Found orphaned TAEF ETW trace '$traceName'; stopping it."
                $stopResult = Invoke-BoundedLogman -LogmanExecutable $logmanExe -Action "stop" -TraceName $traceName -TimeoutSeconds $TimeoutSeconds
                if ($stopResult.TimedOut)
                {
                    Write-Host "Warning: Timed out after $TimeoutSeconds second(s) stopping orphaned TAEF ETW trace '$traceName'; continuing."
                }
                elseif ($stopResult.ExitCode -ne 0)
                {
                    Write-Host "Warning: Failed to stop orphaned TAEF ETW trace '$traceName' (exit code $($stopResult.ExitCode)): $($stopResult.Output)"
                }
            }
        }
    }
    catch
    {
        Write-Host "Warning: Failed while checking orphaned TAEF ETW traces: $($_.Exception.Message)"
    }
}

function Remove-StaleAppxPackage
{
    param(
        [Parameter(Mandatory = $true)]
        [string]$PackageFamilyName,

        [string]$PackagesRoot = $(if ($env:LOCALAPPDATA) { Join-Path $env:LOCALAPPDATA "Packages" } else { "" })
    )

    if ($PackageFamilyName -notmatch '^(?<Name>[A-Za-z0-9._-]+)_(?<PublisherId>[0-9a-hjkmnp-tv-z]{13})$')
    {
        throw "Invalid AppX package family name '$PackageFamilyName'."
    }
    $packageName = $Matches['Name']

    $installed = @(
        Get-AppxPackage -Name $packageName -ErrorAction Stop |
            Where-Object { ($null -ne $_) -and ($_.PackageFamilyName -eq $PackageFamilyName) }
    )
    foreach ($pkg in $installed)
    {
        Write-Host "Removing stale AppX package '$($pkg.PackageFullName)'..."
        try
        {
            Remove-AppxPackage -Package $pkg.PackageFullName -ErrorAction Stop
            Write-Host "Removed stale AppX package '$($pkg.PackageFullName)'."
        }
        catch
        {
            $message = $_.Exception.Message
            $packageIsAbsent =
                ($message -match '0x80073CF1') -or
                (($message -match '0x80073D19') -and
                 ($message -match 'current user.*does not have.*installed'))
            if ($packageIsAbsent)
            {
                Write-Host "AppX package '$($pkg.PackageFullName)' is already absent for the current user."
            }
            else
            {
                throw
            }
        }
    }

    # Only clean the exact package family's leftover ApplicationData folder when no matching package is registered.
    $remaining = @(
        Get-AppxPackage -Name $packageName -ErrorAction Stop |
            Where-Object { ($null -ne $_) -and ($_.PackageFamilyName -eq $PackageFamilyName) }
    )
    if (($remaining.Count -eq 0) -and $PackagesRoot -and (Test-Path -LiteralPath $PackagesRoot -PathType Container))
    {
        $leftoverDirs = @(
            Get-ChildItem -LiteralPath $PackagesRoot -Directory -Filter $PackageFamilyName -ErrorAction Stop |
                Where-Object { ($null -ne $_) -and ($_.Name -eq $PackageFamilyName) }
        )
        foreach ($dir in $leftoverDirs)
        {
            Write-Host "Removing orphaned AppX ApplicationData folder '$($dir.FullName)'..."
            Remove-Item -LiteralPath $dir.FullName -Recurse -Force -ErrorAction Stop
        }
    }
}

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

            // Do not activate an unrecognized button; fall through to WM_CLOSE instead.
            controlId = 0;
            return IntPtr.Zero;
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
            if (buttonHwnd != IntPtr.Zero && buttonId > 0)
            {
                if (!PostMessageW(item.Handle, WM_COMMAND, new IntPtr(buttonId), buttonHwnd))
                {
                    lastError = Marshal.GetLastWin32Error();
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

        public static ErrorDialogDismissResult[] FindLingeringErrorDialogs()
        {
            return FindLingeringErrorDialogs(DefaultKnownTestProcesses);
        }

        public static ErrorDialogDismissResult[] FindLingeringErrorDialogs(string[] knownTestProcesses)
        {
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

            return matches.ToArray();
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
            ErrorDialogDismissResult[] matches = FindLingeringErrorDialogs(knownTestProcesses);

            foreach (ErrorDialogDismissResult item in matches)
            {
                DismissMatchedDialog(item, effectiveTimeout);
            }

            return matches;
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

if ($RecoverAppx -or $RecoverAppxPackageFamilyName)
{
    $targetDescription = if ($RecoverAppxPackageFamilyName) { "'$RecoverAppxPackageFamilyName'" } else { "(host-only; package ownership unconfirmed)" }
    Write-Host "TestPass-EnsureMachineStateCore.ps1 (AppX recovery for $targetDescription)"

    $recoveryHostProcesses = @(
        "te",
        "te.processhost",
        "taefhostapp",
        "TaefHostAppManaged")
    $stuckProcesses = @()
    foreach ($procName in $recoveryHostProcesses)
    {
        $procs = @(Get-Process -Name $procName -ErrorAction SilentlyContinue | Where-Object { $null -ne $_ })
        foreach ($proc in $procs)
        {
            $procLabel = "$($proc.Name) ($($proc.Id))"
            if (-not (Stop-ProcessAndVerifyExit -Process $proc))
            {
                $stuckProcesses += $procLabel
            }
        }
    }

    Stop-OrphanedTaefEtwTraces

    if ($stuckProcesses.Count -gt 0)
    {
        throw "Zombie TAEF host process(es) remained present after Stop-Process -Force: $($stuckProcesses -join ', '). The process is likely stuck terminating in the kernel and holding AppX package handles open."
    }

    if ($RecoverAppxPackageFamilyName)
    {
        Remove-StaleAppxPackage -PackageFamilyName $RecoverAppxPackageFamilyName
    }
    else
    {
        Write-Host "Skipping AppX package and ApplicationData removal because package family ownership could not be confirmed against the harness payload."
    }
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
$procs = Get-Process | Where-Object {$_.MainWindowTitle -like $windowTitleToMatch}
foreach ($proc in $procs)
{
    Write-Host "Found process with '$windowTitleToMatch' title: $proc"
    $proc.Kill();
}

$windowTitleToMatch = "*Install a new build*"
$procs = Get-Process | Where-Object {$_.MainWindowTitle -like $windowTitleToMatch}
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
        [void](Stop-ProcessAndVerifyExit -Process $proc)
    }
}

Stop-OrphanedTaefEtwTraces

if(Test-Path TestPass-EnsureMachineState.ps1)
{
    & ./TestPass-EnsureMachineState.ps1
}
