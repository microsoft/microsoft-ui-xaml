# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.

# Puts a time limit on a te.exe run. If te.exe is still running when the limit expires, the TAEF processes started
# since the watchdog was armed are dumped and then ended, so a TAEF host that never exits costs one work item instead
# of holding the whole pipeline job until its timeout.
#
# A dump includes the process's memory only if Windows Error Reporting is set to write full crash dumps of that process
# (its LocalDumps DumpType is 2). Otherwise, including when the setting can't be read, it's a mini dump: stacks plus
# handle, module and thread information, but no other memory. This keeps secrets out of uploaded dumps: while the
# System Composition tests run, the test host holds a token, and RunTestPassSliceOnBuildAgent.ps1 limits its crash
# dumps to mini dumps.
#
# Dot-source this script for Start-TaefHangWatchdog, Stop-TaefHangWatchdog, and Invoke-BoundedCommand. The watchdog also
# runs it in a 32-bit PowerShell, with -DumpProcessId, -DumpPath and -DumpFullMemory, to dump 32-bit processes: a 64-bit
# process can only write 64-bit dumps of them, which lose their x86 context.

[CmdletBinding()]
param(
    [int]$DumpProcessId = 0,
    [string]$DumpPath,
    [switch]$DumpFullMemory
)

if (-not ('WinUITestInfra.TaefHangWatchdog' -as [type]))
{
    Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using Microsoft.Win32;
using Microsoft.Win32.SafeHandles;

namespace WinUITestInfra
{
    public sealed class BoundedCommandResult
    {
        public int ExitCode;
        public bool TimedOut;
        public bool PipeDrainTimedOut;
        public string[] OutputLines = new string[0];
        public string[] EndedOrphanProcesses = new string[0];
    }

    public static class TaefHangWatchdog
    {
        // Like any minidump, every thread's stack and the loaded modules, plus handle, unloaded-module, memory-region
        // and thread information. No other memory.
        private const uint MiniDumpType = 0x4 | 0x20 | 0x800 | 0x1000;

        // A mini dump plus all of the process's memory.
        private const uint FullDumpType = MiniDumpType | 0x2;

        // Windows Error Reporting's LocalDumps DumpType for full dumps.
        private const int FullDumpPolicy = 2;

        private const uint TH32CS_SNAPPROCESS = 0x00000002;
        private static readonly IntPtr InvalidHandleValue = new IntPtr(-1);

        private static readonly object s_lock = new object();
        private static readonly List<string> s_report = new List<string>();
        private static Timer s_timer;
        private static int s_generation;
        private static bool s_fired;
        private static DateTime s_armedAt;
        private static double s_timeoutMinutes;
        private static string s_dumpFolder;
        private static string[] s_processNames;
        private static string s_scriptPath;
        private static RegistryHive s_registryHive;
        private static string s_localDumpsRegistryPath;
        private static int s_teGraceMilliseconds = 30000;

        private sealed class Target
        {
            public Process Process;
            public string ProcessName;
            public int Id;
            public DateTime StartTime;
            public bool IsTe;

            public string Name
            {
                get { return string.Format("{0} ({1})", ProcessName, Id); }
            }
        }

        [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
        private struct PROCESSENTRY32W
        {
            public uint dwSize;
            public uint cntUsage;
            public uint th32ProcessID;
            public IntPtr th32DefaultHeapID;
            public uint th32ModuleID;
            public uint cntThreads;
            public uint th32ParentProcessID;
            public int pcPriClassBase;
            public uint dwFlags;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)]
            public string szExeFile;
        }

        [DllImport("dbghelp.dll", SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool MiniDumpWriteDump(IntPtr process, uint processId, SafeHandle file, uint dumpType,
            IntPtr exceptionParam, IntPtr userStreamParam, IntPtr callbackParam);

        [DllImport("kernel32.dll", SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool IsWow64Process(IntPtr process, [MarshalAs(UnmanagedType.Bool)] out bool wow64Process);

        [DllImport("kernel32.dll", SetLastError = true)]
        private static extern IntPtr CreateToolhelp32Snapshot(uint dwFlags, uint th32ProcessID);

        [DllImport("kernel32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool Process32FirstW(IntPtr hSnapshot, ref PROCESSENTRY32W lppe);

        [DllImport("kernel32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool Process32NextW(IntPtr hSnapshot, ref PROCESSENTRY32W lppe);

        [DllImport("kernel32.dll", SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool CloseHandle(IntPtr hObject);

        public static void Arm(double timeoutMinutes, string dumpFolder, string[] processNames, string scriptPath,
            RegistryHive registryHive, string localDumpsRegistryPath)
        {
            Arm(timeoutMinutes, dumpFolder, processNames, scriptPath, registryHive, localDumpsRegistryPath, 30000);
        }

        public static void Arm(double timeoutMinutes, string dumpFolder, string[] processNames, string scriptPath,
            RegistryHive registryHive, string localDumpsRegistryPath, int teGraceMilliseconds)
        {
            lock (s_lock)
            {
                StopTimer();
                s_report.Clear();
                s_fired = false;
                s_armedAt = DateTime.Now;
                s_timeoutMinutes = timeoutMinutes;
                s_dumpFolder = dumpFolder;
                s_processNames = processNames;
                s_scriptPath = scriptPath;
                s_registryHive = registryHive;
                s_localDumpsRegistryPath = localDumpsRegistryPath;
                s_teGraceMilliseconds = Math.Max(0, teGraceMilliseconds);
                s_generation++;
                s_timer = new Timer(OnTimeout, s_generation, TimeSpan.FromMinutes(timeoutMinutes), Timeout.InfiniteTimeSpan);
            }
        }

        // Stops the watchdog. Returns what it did if it fired, otherwise null.
        public static string[] Disarm()
        {
            lock (s_lock)
            {
                StopTimer();
                return s_fired ? s_report.ToArray() : null;
            }
        }

        // Prevents the watchdog timer from firing after the watched command has already exited (for example during
        // post-exit pipe draining), while preserving any report if the watchdog already fired.
        internal static void StopPendingTimer()
        {
            lock (s_lock)
            {
                StopTimer();
            }
        }

        // Returns null on success, otherwise why the dump couldn't be written.
        public static string WriteDump(int processId, string path, bool fullMemory)
        {
            string error = null;
            try
            {
                using (Process process = Process.GetProcessById(processId))
                using (FileStream file = new FileStream(path, FileMode.Create, FileAccess.ReadWrite, FileShare.None))
                {
                    uint dumpType = fullMemory ? FullDumpType : MiniDumpType;
                    if (!MiniDumpWriteDump(process.Handle, (uint)processId, file.SafeFileHandle, dumpType, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero))
                    {
                        // MiniDumpWriteDump reports an HRESULT through GetLastError.
                        error = string.Format("MiniDumpWriteDump failed with 0x{0:X8}.", Marshal.GetLastWin32Error());
                    }
                }
            }
            catch (Exception e)
            {
                error = e.Message;
            }

            if (error != null)
            {
                try
                {
                    File.Delete(path);
                }
                catch (Exception)
                {
                }
            }

            return error;
        }

        internal static List<string> KillProcessIds(IEnumerable<int> processIds, bool excludeExplorer)
        {
            List<string> ended = new List<string>();
            HashSet<int> protectedIds = GetProtectedProcessIds();
            HashSet<int> seen = new HashSet<int>(protectedIds);

            foreach (int pid in processIds)
            {
                if (!seen.Add(pid))
                {
                    continue;
                }

                Process proc = null;
                try
                {
                    proc = Process.GetProcessById(pid);
                    if (excludeExplorer && string.Equals(proc.ProcessName, "explorer", StringComparison.OrdinalIgnoreCase))
                    {
                        continue;
                    }

                    if (!proc.HasExited)
                    {
                        string label = string.Format("{0} ({1})", proc.ProcessName, proc.Id);
                        proc.Kill();
                        proc.WaitForExit(10000);
                        ended.Add(label);
                    }
                }
                catch (Exception)
                {
                }
                finally
                {
                    if (proc != null)
                    {
                        proc.Dispose();
                    }
                }
            }

            return ended;
        }

        internal static List<string> KillDescendants(int rootProcessId, DateTime rootStartTime, bool excludeExplorer)
        {
            List<string> ended = new List<string>();
            HashSet<int> protectedIds = GetProtectedProcessIds();
            List<KeyValuePair<int, DateTime>> roots = new List<KeyValuePair<int, DateTime>>();
            roots.Add(new KeyValuePair<int, DateTime>(rootProcessId, rootStartTime));

            // Two passes catch children spawned right as an intermediate parent was terminated.
            for (int pass = 0; pass < 2; pass++)
            {
                List<Target> descendants = FindDescendants(roots, protectedIds, excludeExplorer);
                if (descendants.Count == 0)
                {
                    break;
                }

                foreach (Target descendant in descendants)
                {
                    try
                    {
                        if (!descendant.Process.HasExited)
                        {
                            descendant.Process.Kill();
                            descendant.Process.WaitForExit(10000);
                            ended.Add(descendant.Name);
                        }
                    }
                    catch (Exception)
                    {
                    }
                    finally
                    {
                        descendant.Process.Dispose();
                    }
                }
            }

            return ended;
        }

        internal static void KillProcessTree(Process rootProcess, int rootProcessId, DateTime rootStartTime, bool excludeExplorer)
        {
            // Snapshot descendants before terminating the root so we still catch any children whose parent exits first.
            HashSet<int> protectedIds = GetProtectedProcessIds();
            List<KeyValuePair<int, DateTime>> roots = new List<KeyValuePair<int, DateTime>>();
            roots.Add(new KeyValuePair<int, DateTime>(rootProcessId, rootStartTime));

            List<Target> initialDescendants = FindDescendants(roots, protectedIds, excludeExplorer);
            try
            {
                if (rootProcess != null && !rootProcess.HasExited)
                {
                    rootProcess.Kill();
                    rootProcess.WaitForExit(10000);
                }
            }
            catch (Exception)
            {
            }

            foreach (Target descendant in initialDescendants)
            {
                try
                {
                    if (!descendant.Process.HasExited)
                    {
                        descendant.Process.Kill();
                        descendant.Process.WaitForExit(10000);
                    }
                }
                catch (Exception)
                {
                }
                finally
                {
                    descendant.Process.Dispose();
                }
            }

            KillDescendants(rootProcessId, rootStartTime, excludeExplorer);
        }

        private static void OnTimeout(object generation)
        {
            lock (s_lock)
            {
                // Ignore a callback that was already queued when the watchdog was disarmed or re-armed.
                if (s_timer == null || (int)generation != s_generation)
                {
                    return;
                }

                s_fired = true;
                Report(string.Format(
                    "te.exe was still running after {0} minutes, so the TAEF processes started since {1:HH:mm:ss} are being dumped and ended.",
                    s_timeoutMinutes, s_armedAt));

                HashSet<int> protectedIds = GetProtectedProcessIds();
                List<Target> targets = FindTargets(protectedIds);
                if (targets.Count == 0)
                {
                    Report("No running TAEF processes were found.");
                }

                // Dump everything while the hang is intact. Then end the test hosts before te.exe, so te.exe gets a
                // chance to notice, finish its log and exit on its own.
                foreach (Target target in targets)
                {
                    Dump(target);
                }

                HashSet<int> teIds = new HashSet<int>();
                List<KeyValuePair<int, DateTime>> nonTeRoots = new List<KeyValuePair<int, DateTime>>();
                List<KeyValuePair<int, DateTime>> allRoots = new List<KeyValuePair<int, DateTime>>();
                foreach (Target target in targets)
                {
                    allRoots.Add(new KeyValuePair<int, DateTime>(target.Id, target.StartTime));
                    if (target.IsTe)
                    {
                        teIds.Add(target.Id);
                    }
                    else
                    {
                        nonTeRoots.Add(new KeyValuePair<int, DateTime>(target.Id, target.StartTime));
                    }
                }

                HashSet<int> excludeDuringHostKill = new HashSet<int>(protectedIds);
                excludeDuringHostKill.UnionWith(teIds);
                List<Target> nonTeDescendants = FindDescendants(nonTeRoots, excludeDuringHostKill, false);

                foreach (Target target in targets)
                {
                    if (!target.IsTe)
                    {
                        End(target, 0, null);
                    }
                }

                foreach (Target descendant in nonTeDescendants)
                {
                    if (!descendant.Process.HasExited)
                    {
                        End(descendant, 0, " (descendant of hung TAEF process)");
                    }
                    descendant.Process.Dispose();
                }

                foreach (Target target in targets)
                {
                    if (target.IsTe)
                    {
                        End(target, s_teGraceMilliseconds, null);
                    }
                }

                foreach (Target target in targets)
                {
                    target.Process.Dispose();
                }

                // Clean up any surviving descendants of te.exe/hosts (including anything te.exe spawned during its
                // exit grace period) and any newly-spawned watched TAEF hosts, so no orphaned child can stay behind
                // holding stdout/stderr pipes open.
                for (int pass = 0; pass < 2; pass++)
                {
                    List<Target> stragglers = new List<Target>();
                    HashSet<int> seenStragglers = new HashSet<int>(protectedIds);

                    List<Target> remainingWatched = FindTargets(seenStragglers);
                    foreach (Target watched in remainingWatched)
                    {
                        if (seenStragglers.Add(watched.Id))
                        {
                            stragglers.Add(watched);
                            allRoots.Add(new KeyValuePair<int, DateTime>(watched.Id, watched.StartTime));
                        }
                        else
                        {
                            watched.Process.Dispose();
                        }
                    }

                    List<Target> remainingDescendants = FindDescendants(allRoots, seenStragglers, false);
                    foreach (Target descendant in remainingDescendants)
                    {
                        if (seenStragglers.Add(descendant.Id))
                        {
                            stragglers.Add(descendant);
                        }
                        else
                        {
                            descendant.Process.Dispose();
                        }
                    }

                    if (stragglers.Count == 0)
                    {
                        break;
                    }

                    foreach (Target straggler in stragglers)
                    {
                        if (!straggler.Process.HasExited)
                        {
                            string suffix = IsWatched(straggler.ProcessName) ? null : " (descendant of hung TAEF process)";
                            End(straggler, 0, suffix);
                        }
                        straggler.Process.Dispose();
                    }
                }
            }
        }

        private static Dictionary<int, int> SnapshotParentProcessMap()
        {
            Dictionary<int, int> pidToParent = new Dictionary<int, int>();
            IntPtr snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
            if (snapshot == IntPtr.Zero || snapshot == InvalidHandleValue)
            {
                return pidToParent;
            }

            try
            {
                PROCESSENTRY32W entry = new PROCESSENTRY32W();
                entry.dwSize = (uint)Marshal.SizeOf(typeof(PROCESSENTRY32W));
                if (Process32FirstW(snapshot, ref entry))
                {
                    do
                    {
                        pidToParent[(int)entry.th32ProcessID] = (int)entry.th32ParentProcessID;
                    }
                    while (Process32NextW(snapshot, ref entry));
                }
            }
            finally
            {
                CloseHandle(snapshot);
            }

            return pidToParent;
        }

        private static HashSet<int> GetProtectedProcessIds()
        {
            HashSet<int> protectedIds = new HashSet<int>();
            int currentProcessId;
            using (Process current = Process.GetCurrentProcess())
            {
                currentProcessId = current.Id;
            }

            Dictionary<int, int> pidToParent = SnapshotParentProcessMap();
            int pid = currentProcessId;
            while (pid > 0 && protectedIds.Add(pid))
            {
                int parentPid;
                if (!pidToParent.TryGetValue(pid, out parentPid) || parentPid <= 0)
                {
                    break;
                }

                pid = parentPid;
            }

            return protectedIds;
        }

        private static List<Target> FindDescendants(List<KeyValuePair<int, DateTime>> roots, HashSet<int> excludeIds, bool excludeExplorer)
        {
            List<Target> descendants = new List<Target>();
            if (roots.Count == 0)
            {
                return descendants;
            }

            Dictionary<int, int> pidToParent = SnapshotParentProcessMap();
            Dictionary<int, List<int>> parentToChildren = new Dictionary<int, List<int>>();
            foreach (KeyValuePair<int, int> kv in pidToParent)
            {
                List<int> children;
                if (!parentToChildren.TryGetValue(kv.Value, out children))
                {
                    children = new List<int>();
                    parentToChildren[kv.Value] = children;
                }

                children.Add(kv.Key);
            }

            HashSet<int> visited = new HashSet<int>(excludeIds);
            Queue<KeyValuePair<int, DateTime>> queue = new Queue<KeyValuePair<int, DateTime>>();
            foreach (KeyValuePair<int, DateTime> root in roots)
            {
                visited.Add(root.Key);
                queue.Enqueue(root);
            }

            while (queue.Count > 0)
            {
                KeyValuePair<int, DateTime> parent = queue.Dequeue();
                List<int> children;
                if (!parentToChildren.TryGetValue(parent.Key, out children))
                {
                    continue;
                }

                DateTime notBefore = parent.Value.AddSeconds(-5);
                foreach (int childId in children)
                {
                    if (!visited.Add(childId))
                    {
                        continue;
                    }

                    Process child = null;
                    try
                    {
                        child = Process.GetProcessById(childId);
                        if (excludeExplorer && string.Equals(child.ProcessName, "explorer", StringComparison.OrdinalIgnoreCase))
                        {
                            child.Dispose();
                            continue;
                        }

                        DateTime childStartTime = child.StartTime;
                        if (childStartTime < notBefore)
                        {
                            // Guard against OS PID reuse.
                            child.Dispose();
                            continue;
                        }

                        Target target = new Target();
                        target.Process = child;
                        target.ProcessName = child.ProcessName;
                        target.Id = child.Id;
                        target.StartTime = childStartTime;
                        target.IsTe = string.Equals(child.ProcessName, "te", StringComparison.OrdinalIgnoreCase);
                        descendants.Add(target);
                        queue.Enqueue(new KeyValuePair<int, DateTime>(childId, childStartTime));
                        child = null;
                    }
                    catch (Exception)
                    {
                        if (child != null)
                        {
                            child.Dispose();
                        }
                    }
                }
            }

            return descendants;
        }

        private static List<Target> FindTargets(HashSet<int> excludeIds)
        {
            // A little slack for clock granularity.
            DateTime notBefore = s_armedAt.AddSeconds(-5);
            List<Target> targets = new List<Target>();
            foreach (Process process in Process.GetProcesses())
            {
                Target target = null;
                try
                {
                    if (!excludeIds.Contains(process.Id) && IsWatched(process.ProcessName))
                    {
                        DateTime startTime = process.StartTime;
                        if (startTime >= notBefore)
                        {
                            target = new Target();
                            target.Process = process;
                            target.ProcessName = process.ProcessName;
                            target.Id = process.Id;
                            target.StartTime = startTime;
                            target.IsTe = string.Equals(process.ProcessName, "te", StringComparison.OrdinalIgnoreCase);
                        }
                    }
                }
                catch (Exception)
                {
                    // The process exited or can't be inspected.
                }

                if (target != null)
                {
                    targets.Add(target);
                }
                else
                {
                    process.Dispose();
                }
            }

            return targets;
        }

        private static bool IsWatched(string processName)
        {
            foreach (string name in s_processNames)
            {
                bool matches = name.EndsWith("*")
                    ? processName.StartsWith(name.Substring(0, name.Length - 1), StringComparison.OrdinalIgnoreCase)
                    : string.Equals(processName, name, StringComparison.OrdinalIgnoreCase);
                if (matches)
                {
                    return true;
                }
            }

            return false;
        }

        private static void Dump(Target target)
        {
            bool fullMemory = AllowsFullDump(target.ProcessName);
            string path = Path.Combine(s_dumpFolder, string.Format("{0}.{1}.hang.dmp", target.ProcessName, target.Id));
            string error;
            try
            {
                bool wow64;
                if (Environment.Is64BitProcess && IsWow64Process(target.Process.Handle, out wow64) && wow64)
                {
                    error = WriteDumpFrom32BitProcess(target.Id, path, fullMemory);
                }
                else
                {
                    error = WriteDump(target.Id, path, fullMemory);
                }
            }
            catch (Exception e)
            {
                error = e.Message;
            }

            if (error != null)
            {
                Report("Couldn't dump " + target.Name + ": " + error);
            }
            else if (fullMemory)
            {
                Report("Wrote full dump " + path);
            }
            else
            {
                Report(string.Format("Wrote mini dump {0}, because crash dumps of {1}.exe aren't set to full dumps.", path, target.ProcessName));
            }
        }

        // True only if Windows Error Reporting is set to write full crash dumps of the process. As in Windows Error
        // Reporting, a DumpType on the process's own key overrides the one on LocalDumps. Anything else, including a
        // setting that can't be read, means a mini dump.
        private static bool AllowsFullDump(string processName)
        {
            try
            {
                using (RegistryKey baseKey = RegistryKey.OpenBaseKey(s_registryHive, RegistryView.Registry64))
                using (RegistryKey localDumps = baseKey.OpenSubKey(s_localDumpsRegistryPath))
                {
                    if (localDumps == null)
                    {
                        return false;
                    }

                    object dumpType = null;
                    using (RegistryKey processKey = localDumps.OpenSubKey(processName + ".exe"))
                    {
                        if (processKey != null)
                        {
                            dumpType = processKey.GetValue("DumpType");
                        }
                    }

                    if (dumpType == null)
                    {
                        dumpType = localDumps.GetValue("DumpType");
                    }

                    return dumpType is int && (int)dumpType == FullDumpPolicy;
                }
            }
            catch (Exception)
            {
                return false;
            }
        }

        private static string WriteDumpFrom32BitProcess(int processId, string path, bool fullMemory)
        {
            ProcessStartInfo startInfo = new ProcessStartInfo(
                Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.SystemX86), @"WindowsPowerShell\v1.0\powershell.exe"),
                string.Format(
                    "-NoProfile -NonInteractive -ExecutionPolicy Bypass -File \"{0}\" -DumpProcessId {1} -DumpPath \"{2}\"{3}",
                    s_scriptPath, processId, path, fullMemory ? " -DumpFullMemory" : string.Empty));
            startInfo.UseShellExecute = false;
            startInfo.CreateNoWindow = true;
            startInfo.RedirectStandardOutput = true;
            startInfo.RedirectStandardError = true;

            using (Process helper = Process.Start(startInfo))
            {
                Task<string> output = helper.StandardOutput.ReadToEndAsync();
                Task<string> errors = helper.StandardError.ReadToEndAsync();
                if (!helper.WaitForExit(10 * 60 * 1000))
                {
                    helper.Kill();
                    return "The 32-bit dump helper didn't finish within 10 minutes.";
                }

                return helper.ExitCode == 0 ? null : (output.Result + errors.Result).Trim();
            }
        }

        private static void End(Target target, int graceMilliseconds, string suffix)
        {
            string label = target.Name + (suffix ?? string.Empty);
            try
            {
                if (graceMilliseconds > 0 && target.Process.WaitForExit(graceMilliseconds))
                {
                    Report(label + " exited on its own.");
                    return;
                }

                if (target.Process.HasExited)
                {
                    Report(label + " had already exited.");
                    return;
                }

                target.Process.Kill();
                Report(target.Process.WaitForExit(30000) ? "Ended " + label + "." : label + " didn't exit after being ended.");
            }
            catch (Exception e)
            {
                Report("Couldn't end " + label + ": " + e.Message);
            }
        }

        private static void Report(string message)
        {
            s_report.Add(message);
            Console.WriteLine("TaefHangWatchdog: " + message);
        }

        private static void StopTimer()
        {
            if (s_timer != null)
            {
                s_timer.Dispose();
                s_timer = null;
            }
        }
    }

    // Runs a child process while teeing stdout/stderr live without letting an orphaned descendant holding an inherited
    // pipe handle block the harness indefinitely past the child's exit, and optionally bounds total runtime.
    public static class BoundedCommandRunner
    {
        private const int JobObjectBasicProcessIdList = 3;
        private const int ErrorMoreData = 234;

        [DllImport("kernel32.dll", SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool CancelIoEx(SafeHandle hFile, IntPtr lpOverlapped);

        [DllImport("kernel32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
        private static extern IntPtr CreateJobObjectW(IntPtr lpJobAttributes, string lpName);

        [DllImport("kernel32.dll", SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool AssignProcessToJobObject(IntPtr hJob, IntPtr hProcess);

        [DllImport("kernel32.dll", SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool QueryInformationJobObject(
            IntPtr hJob,
            int jobObjectInformationClass,
            IntPtr lpJobObjectInformation,
            uint cbJobObjectInformationLength,
            out uint lpReturnLength);

        [DllImport("kernel32.dll", SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool CloseHandle(IntPtr hObject);

        public static BoundedCommandResult Run(
            string filePath,
            string arguments,
            string workingDirectory,
            string logFilePath,
            bool appendLog,
            bool mergeStdErr,
            bool echoToConsole,
            bool captureOutput,
            double timeoutSeconds,
            double pipeDrainTimeoutSeconds,
            bool stopWatchdogOnExit)
        {
            BoundedCommandResult result = new BoundedCommandResult();
            ProcessStartInfo startInfo = new ProcessStartInfo(filePath, arguments ?? string.Empty);
            startInfo.UseShellExecute = false;
            startInfo.CreateNoWindow = true;
            startInfo.RedirectStandardOutput = true;
            startInfo.RedirectStandardError = true;
            if (!string.IsNullOrEmpty(workingDirectory))
            {
                startInfo.WorkingDirectory = workingDirectory;
            }

            object writeLock = new object();
            bool writerClosed = false;
            List<string> outputLines = captureOutput ? new List<string>() : null;
            StreamWriter logWriter = null;
            if (!string.IsNullOrEmpty(logFilePath))
            {
                string logDir = Path.GetDirectoryName(logFilePath);
                if (!string.IsNullOrEmpty(logDir) && !Directory.Exists(logDir))
                {
                    Directory.CreateDirectory(logDir);
                }

                logWriter = new StreamWriter(logFilePath, appendLog, new UTF8Encoding(true));
                logWriter.AutoFlush = true;
            }

            // Track the whole process tree in a Job Object (without KILL_ON_JOB_CLOSE so normal runs never kill
            // intentional background processes). If the command times out or leaves an orphaned descendant holding
            // stdout/stderr open after exit, the job still knows every descendant even after intermediate parents exit.
            IntPtr jobHandle = CreateJobObjectW(IntPtr.Zero, null);
            bool assignedToJob = false;

            Process process = null;
            Thread stdoutThread = null;
            Thread stderrThread = null;
            SafeFileHandle stdoutHandle = null;
            SafeFileHandle stderrHandle = null;

            try
            {
                process = Process.Start(startInfo);
                if (jobHandle != IntPtr.Zero)
                {
                    try
                    {
                        assignedToJob = AssignProcessToJobObject(jobHandle, process.Handle);
                    }
                    catch (Exception)
                    {
                    }
                }

                int processId = process.Id;
                DateTime processStartTime = DateTime.Now;
                try
                {
                    processStartTime = process.StartTime;
                }
                catch (Exception)
                {
                }

                stdoutHandle = GetPipeHandle(process.StandardOutput);
                stderrHandle = GetPipeHandle(process.StandardError);

                stdoutThread = new Thread(delegate ()
                {
                    ReadLines(process.StandardOutput, true, writeLock, ref writerClosed, outputLines, logWriter, echoToConsole, mergeStdErr);
                });
                stdoutThread.IsBackground = true;
                stdoutThread.Start();

                stderrThread = new Thread(delegate ()
                {
                    ReadLines(process.StandardError, false, writeLock, ref writerClosed, outputLines, logWriter, echoToConsole, mergeStdErr);
                });
                stderrThread.IsBackground = true;
                stderrThread.Start();

                bool exited = WaitForProcessExit(process, timeoutSeconds);
                if (!exited)
                {
                    result.TimedOut = true;
                    TaefHangWatchdog.KillProcessTree(process, processId, processStartTime, false);
                    if (assignedToJob)
                    {
                        KillJobProcesses(jobHandle, false);
                    }

                    try
                    {
                        process.WaitForExit(5000);
                    }
                    catch (Exception)
                    {
                    }
                }

                try
                {
                    result.ExitCode = process.HasExited ? process.ExitCode : -1;
                }
                catch (Exception)
                {
                    result.ExitCode = -1;
                }

                if (stopWatchdogOnExit)
                {
                    TaefHangWatchdog.StopPendingTimer();
                }

                int drainMs = result.TimedOut
                    ? 1000
                    : (int)Math.Max(100, Math.Round((pipeDrainTimeoutSeconds > 0 ? pipeDrainTimeoutSeconds : 5.0) * 1000.0));

                if (!WaitForReaders(stdoutThread, stderrThread, drainMs))
                {
                    if (!result.TimedOut)
                    {
                        result.PipeDrainTimedOut = true;
                        List<string> endedOrphans = new List<string>();
                        if (assignedToJob)
                        {
                            endedOrphans.AddRange(KillJobProcesses(jobHandle, true));
                        }

                        endedOrphans.AddRange(TaefHangWatchdog.KillDescendants(processId, processStartTime, true));
                        result.EndedOrphanProcesses = endedOrphans.ToArray();
                        if (endedOrphans.Count > 0)
                        {
                            WaitForReaders(stdoutThread, stderrThread, 1000);
                        }
                    }

                    if (stdoutThread.IsAlive)
                    {
                        CancelPipeRead(stdoutHandle);
                    }

                    if (stderrThread.IsAlive)
                    {
                        CancelPipeRead(stderrHandle);
                    }

                    WaitForReaders(stdoutThread, stderrThread, 2000);
                }
            }
            finally
            {
                if (jobHandle != IntPtr.Zero)
                {
                    CloseHandle(jobHandle);
                }

                lock (writeLock)
                {
                    writerClosed = true;
                    if (outputLines != null)
                    {
                        result.OutputLines = outputLines.ToArray();
                    }

                    if (logWriter != null)
                    {
                        logWriter.Dispose();
                        logWriter = null;
                    }
                }

                bool readersDone = (stdoutThread == null || !stdoutThread.IsAlive) && (stderrThread == null || !stderrThread.IsAlive);
                if (process != null && readersDone)
                {
                    process.Dispose();
                }
            }

            return result;
        }

        private static List<string> KillJobProcesses(IntPtr jobHandle, bool excludeExplorer)
        {
            List<string> ended = new List<string>();
            for (int pass = 0; pass < 2; pass++)
            {
                List<int> pids = GetJobProcessIds(jobHandle);
                if (pids.Count == 0)
                {
                    break;
                }

                List<string> passEnded = TaefHangWatchdog.KillProcessIds(pids, excludeExplorer);
                if (passEnded.Count == 0)
                {
                    break;
                }

                ended.AddRange(passEnded);
            }

            return ended;
        }

        private static List<int> GetJobProcessIds(IntPtr jobHandle)
        {
            List<int> pids = new List<int>();
            if (jobHandle == IntPtr.Zero)
            {
                return pids;
            }

            int maxPids = 1024;
            int bufferSize = 8 + (maxPids * IntPtr.Size);
            IntPtr buffer = Marshal.AllocHGlobal(bufferSize);
            try
            {
                uint returnLength;
                bool ok = QueryInformationJobObject(jobHandle, JobObjectBasicProcessIdList, buffer, (uint)bufferSize, out returnLength);
                if (!ok && Marshal.GetLastWin32Error() != ErrorMoreData)
                {
                    return pids;
                }

                int count = Marshal.ReadInt32(buffer, 4);
                int clamped = Math.Min(count, maxPids);
                for (int i = 0; i < clamped; i++)
                {
                    int pid = Marshal.ReadIntPtr(buffer, 8 + (i * IntPtr.Size)).ToInt32();
                    if (pid > 0)
                    {
                        pids.Add(pid);
                    }
                }
            }
            finally
            {
                Marshal.FreeHGlobal(buffer);
            }

            return pids;
        }

        private static bool WaitForProcessExit(Process process, double timeoutSeconds)
        {
            if (timeoutSeconds <= 0)
            {
                process.WaitForExit();
                return true;
            }

            TimeSpan totalTimeout = TimeSpan.FromSeconds(timeoutSeconds);
            Stopwatch sw = Stopwatch.StartNew();
            while (true)
            {
                TimeSpan remaining = totalTimeout - sw.Elapsed;
                if (remaining <= TimeSpan.Zero)
                {
                    return process.HasExited;
                }

                int sliceMs = (int)Math.Min(int.MaxValue, Math.Ceiling(remaining.TotalMilliseconds));
                if (process.WaitForExit(sliceMs))
                {
                    return true;
                }
            }
        }

        private static bool WaitForReaders(Thread stdoutThread, Thread stderrThread, int timeoutMs)
        {
            Stopwatch sw = Stopwatch.StartNew();
            foreach (Thread thread in new Thread[] { stdoutThread, stderrThread })
            {
                if (thread == null || !thread.IsAlive)
                {
                    continue;
                }

                int remaining = timeoutMs - (int)sw.ElapsedMilliseconds;
                if (remaining <= 0)
                {
                    return false;
                }

                if (!thread.Join(remaining))
                {
                    return false;
                }
            }

            return true;
        }

        private static SafeFileHandle GetPipeHandle(StreamReader reader)
        {
            FileStream fs = reader != null ? reader.BaseStream as FileStream : null;
            return fs != null ? fs.SafeFileHandle : null;
        }

        private static void CancelPipeRead(SafeFileHandle handle)
        {
            try
            {
                if (handle != null && !handle.IsInvalid && !handle.IsClosed)
                {
                    CancelIoEx(handle, IntPtr.Zero);
                }
            }
            catch (Exception)
            {
            }
        }

        private static void ReadLines(
            StreamReader reader,
            bool isStdOut,
            object writeLock,
            ref bool writerClosed,
            List<string> outputLines,
            StreamWriter logWriter,
            bool echoToConsole,
            bool mergeStdErr)
        {
            try
            {
                string line;
                while ((line = reader.ReadLine()) != null)
                {
                    lock (writeLock)
                    {
                        if (writerClosed)
                        {
                            break;
                        }

                        if (isStdOut || mergeStdErr)
                        {
                            if (outputLines != null)
                            {
                                outputLines.Add(line);
                            }

                            if (logWriter != null)
                            {
                                logWriter.WriteLine(line);
                            }

                            if (echoToConsole)
                            {
                                Console.Out.WriteLine(line);
                            }
                        }
                        else
                        {
                            Console.Error.WriteLine(line);
                        }
                    }
                }
            }
            catch (IOException)
            {
            }
            catch (ObjectDisposedException)
            {
            }
            catch (OperationCanceledException)
            {
            }
        }
    }
}
'@
}

if ($DumpProcessId -ne 0)
{
    $dumpError = [WinUITestInfra.TaefHangWatchdog]::WriteDump($DumpProcessId, $DumpPath, $DumpFullMemory.IsPresent)
    if ($dumpError)
    {
        Write-Output $dumpError
        exit 1
    }

    exit 0
}

# The TAEF processes a hung run is waiting on: te.exe and the test hosts it starts.
$TaefHangWatchdogProcessNames = @('te', 'TE.ProcessHost*', 'TaefHostApp*')
$TaefHangWatchdogScriptPath = $PSCommandPath

function Start-TaefHangWatchdog
{
    param(
        [Parameter(Mandatory = $true)]
        [double]$TimeoutMinutes,

        [Parameter(Mandatory = $true)]
        [string]$DumpFolder,

        [string[]]$ProcessNames = $TaefHangWatchdogProcessNames,

        # Where Windows Error Reporting's crash dump settings are read from. Only tests change these.
        [Microsoft.Win32.RegistryHive]$RegistryHive = [Microsoft.Win32.RegistryHive]::LocalMachine,

        [string]$LocalDumpsRegistryPath = 'Software\Microsoft\Windows\Windows Error Reporting\LocalDumps',

        # How long to let te.exe finish logging and exit on its own after its hosts are ended.
        [int]$TeGraceMilliseconds = 30000
    )

    [WinUITestInfra.TaefHangWatchdog]::Arm($TimeoutMinutes, $DumpFolder, $ProcessNames, $TaefHangWatchdogScriptPath,
        $RegistryHive, $LocalDumpsRegistryPath, $TeGraceMilliseconds)
}

# Stops the watchdog. Returns what it did if it fired; otherwise returns nothing.
function Stop-TaefHangWatchdog
{
    [WinUITestInfra.TaefHangWatchdog]::Disarm()
}

# Runs a command while teeing stdout/stderr live without letting an orphaned child process holding an inherited pipe
# handle block past the command's exit, and optionally bounds total execution time.
function Invoke-BoundedCommand
{
    param(
        [Parameter(Mandatory = $true)]
        [string]$FilePath,

        [string]$Arguments = '',

        [string]$WorkingDirectory = (Get-Location).ProviderPath,

        [string]$LogFilePath = $null,

        [switch]$AppendLog,

        [switch]$MergeStdErr,

        [switch]$NoEchoToConsole,

        [switch]$CaptureOutput,

        [double]$TimeoutSeconds = 0,

        [double]$PipeDrainTimeoutSeconds = 5,

        [switch]$StopWatchdogOnExit
    )

    $resolvedWorkingDir = if ($WorkingDirectory) { $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($WorkingDirectory) } else { $null }
    $resolvedLogPath = if ($LogFilePath) { $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($LogFilePath) } else { $null }

    [WinUITestInfra.BoundedCommandRunner]::Run(
        $FilePath,
        $Arguments,
        $resolvedWorkingDir,
        $resolvedLogPath,
        $AppendLog.IsPresent,
        $MergeStdErr.IsPresent,
        (-not $NoEchoToConsole.IsPresent),
        $CaptureOutput.IsPresent,
        $TimeoutSeconds,
        $PipeDrainTimeoutSeconds,
        $StopWatchdogOnExit.IsPresent)
}
