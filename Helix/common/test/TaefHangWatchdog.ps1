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
            public long CreationTimeFileTime;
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

        [StructLayout(LayoutKind.Sequential)]
        private struct PROCESS_BASIC_INFORMATION
        {
            public IntPtr Reserved1;
            public IntPtr PebBaseAddress;
            public IntPtr Reserved2_0;
            public IntPtr Reserved2_1;
            public IntPtr UniqueProcessId;
            public IntPtr InheritedFromUniqueProcessId;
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
        private static extern bool GetProcessTimes(IntPtr hProcess, out long lpCreationTime, out long lpExitTime,
            out long lpKernelTime, out long lpUserTime);

        [DllImport("kernel32.dll", SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool IsProcessInJob(IntPtr hProcess, IntPtr hJob,
            [MarshalAs(UnmanagedType.Bool)] out bool result);

        [DllImport("ntdll.dll")]
        private static extern int NtQueryInformationProcess(IntPtr processHandle, int processInformationClass,
            ref PROCESS_BASIC_INFORMATION processInformation, int processInformationLength, out int returnLength);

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

        internal static bool TryGetCreationTime(IntPtr processHandle, out long creationTimeFileTime)
        {
            long exitTime;
            long kernelTime;
            long userTime;
            return GetProcessTimes(processHandle, out creationTimeFileTime, out exitTime, out kernelTime, out userTime);
        }

        private static bool TryGetParentAndCreationTime(IntPtr processHandle, out int parentProcessId, out long creationTimeFileTime)
        {
            parentProcessId = 0;
            creationTimeFileTime = 0;
            if (!TryGetCreationTime(processHandle, out creationTimeFileTime))
            {
                return false;
            }

            PROCESS_BASIC_INFORMATION info = new PROCESS_BASIC_INFORMATION();
            int returnLength;
            int status = NtQueryInformationProcess(processHandle, 0, ref info, Marshal.SizeOf(typeof(PROCESS_BASIC_INFORMATION)), out returnLength);
            if (status != 0)
            {
                return false;
            }

            parentProcessId = (int)info.InheritedFromUniqueProcessId.ToInt64();
            return true;
        }

        // Terminates processes from a Job Object's PID list, verifying via IsProcessInJob on each opened handle before
        // killing so a reused PID belonging to an unrelated process can never be terminated.
        internal static List<string> KillJobProcessIds(IntPtr jobHandle, IEnumerable<int> processIds, bool excludeExplorer)
        {
            List<string> ended = new List<string>();
            if (jobHandle == IntPtr.Zero)
            {
                return ended;
            }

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
                    bool inJob;
                    if (!IsProcessInJob(proc.Handle, jobHandle, out inJob) || !inJob)
                    {
                        continue;
                    }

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

        internal static List<string> KillDescendants(int rootProcessId, long rootCreationTimeFileTime, bool excludeExplorer)
        {
            List<string> ended = new List<string>();
            HashSet<int> protectedIds = GetProtectedProcessIds();
            List<KeyValuePair<int, long>> roots = new List<KeyValuePair<int, long>>();
            roots.Add(new KeyValuePair<int, long>(rootProcessId, rootCreationTimeFileTime));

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
                List<Process> pinnedRoots = new List<Process>();
                try
                {
                    if (targets.Count == 0)
                    {
                        Report("No running TAEF processes were found.");
                    }

                    // Dump everything while the hang is intact. Then end the test hosts before te.exe, so te.exe gets
                    // a chance to notice, finish its log and exit on its own. Keep every root's Process handle open
                    // until after the straggler sweep so Windows cannot reuse a root PID while FindDescendants queries
                    // allRoots.
                    foreach (Target target in targets)
                    {
                        pinnedRoots.Add(target.Process);
                        Dump(target);
                    }

                    HashSet<int> teIds = new HashSet<int>();
                    List<KeyValuePair<int, long>> nonTeRoots = new List<KeyValuePair<int, long>>();
                    List<KeyValuePair<int, long>> allRoots = new List<KeyValuePair<int, long>>();
                    foreach (Target target in targets)
                    {
                        allRoots.Add(new KeyValuePair<int, long>(target.Id, target.CreationTimeFileTime));
                        if (target.IsTe)
                        {
                            teIds.Add(target.Id);
                        }
                        else
                        {
                            nonTeRoots.Add(new KeyValuePair<int, long>(target.Id, target.CreationTimeFileTime));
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
                                pinnedRoots.Add(watched.Process);
                                allRoots.Add(new KeyValuePair<int, long>(watched.Id, watched.CreationTimeFileTime));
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

                            if (!pinnedRoots.Contains(straggler.Process))
                            {
                                straggler.Process.Dispose();
                            }
                        }
                    }
                }
                finally
                {
                    foreach (Process root in pinnedRoots)
                    {
                        root.Dispose();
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

        private static List<Target> FindDescendants(List<KeyValuePair<int, long>> roots, HashSet<int> excludeIds, bool excludeExplorer)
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
            Queue<KeyValuePair<int, long>> queue = new Queue<KeyValuePair<int, long>>();
            foreach (KeyValuePair<int, long> root in roots)
            {
                visited.Add(root.Key);
                queue.Enqueue(root);
            }

            while (queue.Count > 0)
            {
                KeyValuePair<int, long> parent = queue.Dequeue();
                List<int> children;
                if (!parentToChildren.TryGetValue(parent.Key, out children))
                {
                    continue;
                }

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

                        // Re-verify parent PID and exact kernel creation time on the opened handle so a reused PID
                        // between snapshot and GetProcessById can never be mistaken for our child.
                        int actualParentPid;
                        long childCreationTime;
                        if (!TryGetParentAndCreationTime(child.Handle, out actualParentPid, out childCreationTime) ||
                            actualParentPid != parent.Key ||
                            childCreationTime < parent.Value)
                        {
                            child.Dispose();
                            continue;
                        }

                        Target target = new Target();
                        target.Process = child;
                        target.ProcessName = child.ProcessName;
                        target.Id = child.Id;
                        target.CreationTimeFileTime = childCreationTime;
                        target.IsTe = string.Equals(child.ProcessName, "te", StringComparison.OrdinalIgnoreCase);
                        descendants.Add(target);
                        queue.Enqueue(new KeyValuePair<int, long>(childId, childCreationTime));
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
                        long creationTimeFileTime;
                        if (startTime >= notBefore && TryGetCreationTime(process.Handle, out creationTimeFileTime))
                        {
                            target = new Target();
                            target.Process = process;
                            target.ProcessName = process.ProcessName;
                            target.Id = process.Id;
                            target.CreationTimeFileTime = creationTimeFileTime;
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
        private const uint CREATE_SUSPENDED = 0x00000004;
        private const uint CREATE_NO_WINDOW = 0x08000000;
        private const uint STARTF_USESTDHANDLES = 0x00000100;
        private const uint HANDLE_FLAG_INHERIT = 0x00000001;
        private const int STD_INPUT_HANDLE = -10;
        private const uint WAIT_OBJECT_0 = 0x00000000;
        private const uint INFINITE = 0xFFFFFFFF;

        [StructLayout(LayoutKind.Sequential)]
        private struct SECURITY_ATTRIBUTES
        {
            public int nLength;
            public IntPtr lpSecurityDescriptor;
            [MarshalAs(UnmanagedType.Bool)]
            public bool bInheritHandle;
        }

        [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
        private struct STARTUPINFO
        {
            public int cb;
            public string lpReserved;
            public string lpDesktop;
            public string lpTitle;
            public int dwX;
            public int dwY;
            public int dwXSize;
            public int dwYSize;
            public int dwXCountChars;
            public int dwYCountChars;
            public int dwFillAttribute;
            public uint dwFlags;
            public short wShowWindow;
            public short cbReserved2;
            public IntPtr lpReserved2;
            public IntPtr hStdInput;
            public IntPtr hStdOutput;
            public IntPtr hStdError;
        }

        [StructLayout(LayoutKind.Sequential)]
        private struct PROCESS_INFORMATION
        {
            public IntPtr hProcess;
            public IntPtr hThread;
            public int dwProcessId;
            public int dwThreadId;
        }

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
        private static extern bool CreatePipe(out IntPtr hReadPipe, out IntPtr hWritePipe,
            ref SECURITY_ATTRIBUTES lpPipeAttributes, uint nSize);

        [DllImport("kernel32.dll", SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool SetHandleInformation(IntPtr hObject, uint dwMask, uint dwFlags);

        [DllImport("kernel32.dll", SetLastError = true)]
        private static extern IntPtr GetStdHandle(int nStdHandle);

        [DllImport("kernel32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool CreateProcessW(
            string lpApplicationName,
            StringBuilder lpCommandLine,
            IntPtr lpProcessAttributes,
            IntPtr lpThreadAttributes,
            [MarshalAs(UnmanagedType.Bool)] bool bInheritHandles,
            uint dwCreationFlags,
            IntPtr lpEnvironment,
            string lpCurrentDirectory,
            ref STARTUPINFO lpStartupInfo,
            out PROCESS_INFORMATION lpProcessInformation);

        [DllImport("kernel32.dll", SetLastError = true)]
        private static extern uint ResumeThread(IntPtr hThread);

        [DllImport("kernel32.dll", SetLastError = true)]
        private static extern uint WaitForSingleObject(IntPtr hHandle, uint dwMilliseconds);

        [DllImport("kernel32.dll", SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool GetExitCodeProcess(IntPtr hProcess, out uint lpExitCode);

        [DllImport("kernel32.dll", SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool TerminateProcess(IntPtr hProcess, uint uExitCode);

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
            // intentional background processes). The root process is created suspended and assigned to the job before
            // its main thread resumes, so even children spawned immediately on startup are guaranteed to join the job.
            IntPtr jobHandle = CreateJobObjectW(IntPtr.Zero, null);
            bool assignedToJob = false;

            IntPtr stdoutReadRaw = IntPtr.Zero;
            IntPtr stdoutWriteRaw = IntPtr.Zero;
            IntPtr stderrReadRaw = IntPtr.Zero;
            IntPtr stderrWriteRaw = IntPtr.Zero;
            SafeFileHandle stdoutReadHandle = null;
            SafeFileHandle stderrReadHandle = null;
            StreamReader stdoutReader = null;
            StreamReader stderrReader = null;
            PROCESS_INFORMATION pi = new PROCESS_INFORMATION();
            Thread stdoutThread = null;
            Thread stderrThread = null;

            try
            {
                SECURITY_ATTRIBUTES sa = new SECURITY_ATTRIBUTES();
                sa.nLength = Marshal.SizeOf(typeof(SECURITY_ATTRIBUTES));
                sa.bInheritHandle = true;

                if (!CreatePipe(out stdoutReadRaw, out stdoutWriteRaw, ref sa, 0) ||
                    !SetHandleInformation(stdoutReadRaw, HANDLE_FLAG_INHERIT, 0) ||
                    !CreatePipe(out stderrReadRaw, out stderrWriteRaw, ref sa, 0) ||
                    !SetHandleInformation(stderrReadRaw, HANDLE_FLAG_INHERIT, 0))
                {
                    throw new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error());
                }

                STARTUPINFO si = new STARTUPINFO();
                si.cb = Marshal.SizeOf(typeof(STARTUPINFO));
                si.dwFlags = STARTF_USESTDHANDLES;
                si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
                si.hStdOutput = stdoutWriteRaw;
                si.hStdError = stderrWriteRaw;

                StringBuilder cmdLine = new StringBuilder(BuildCommandLine(filePath, arguments));
                string workDir = string.IsNullOrEmpty(workingDirectory) ? null : workingDirectory;
                if (!CreateProcessW(null, cmdLine, IntPtr.Zero, IntPtr.Zero, true,
                        CREATE_SUSPENDED | CREATE_NO_WINDOW, IntPtr.Zero, workDir, ref si, out pi))
                {
                    throw new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error());
                }

                // Close parent copies of the write ends immediately so only the child tree holds them open.
                CloseHandle(stdoutWriteRaw);
                stdoutWriteRaw = IntPtr.Zero;
                CloseHandle(stderrWriteRaw);
                stderrWriteRaw = IntPtr.Zero;

                if (jobHandle != IntPtr.Zero)
                {
                    assignedToJob = AssignProcessToJobObject(jobHandle, pi.hProcess);
                }

                int processId = pi.dwProcessId;
                long processCreationTime;
                TaefHangWatchdog.TryGetCreationTime(pi.hProcess, out processCreationTime);

                if (ResumeThread(pi.hThread) == unchecked((uint)-1))
                {
                    int resumeError = Marshal.GetLastWin32Error();
                    TerminateProcess(pi.hProcess, 1);
                    throw new System.ComponentModel.Win32Exception(resumeError);
                }

                CloseHandle(pi.hThread);
                pi.hThread = IntPtr.Zero;

                Encoding consoleEncoding = GetConsoleEncoding();
                stdoutReadHandle = new SafeFileHandle(stdoutReadRaw, true);
                stdoutReadRaw = IntPtr.Zero;
                stderrReadHandle = new SafeFileHandle(stderrReadRaw, true);
                stderrReadRaw = IntPtr.Zero;

                stdoutReader = new StreamReader(new FileStream(stdoutReadHandle, FileAccess.Read, 4096, false), consoleEncoding);
                stderrReader = new StreamReader(new FileStream(stderrReadHandle, FileAccess.Read, 4096, false), consoleEncoding);

                stdoutThread = new Thread(delegate ()
                {
                    ReadLines(stdoutReader, true, writeLock, ref writerClosed, outputLines, logWriter, echoToConsole, mergeStdErr);
                });
                stdoutThread.IsBackground = true;
                stdoutThread.Start();

                stderrThread = new Thread(delegate ()
                {
                    ReadLines(stderrReader, false, writeLock, ref writerClosed, outputLines, logWriter, echoToConsole, mergeStdErr);
                });
                stderrThread.IsBackground = true;
                stderrThread.Start();

                bool exited = WaitForProcessExit(pi.hProcess, timeoutSeconds);
                if (!exited)
                {
                    result.TimedOut = true;
                    TerminateProcess(pi.hProcess, 1);
                    WaitForSingleObject(pi.hProcess, 5000);
                    if (assignedToJob)
                    {
                        KillJobProcesses(jobHandle, false);
                    }
                    else
                    {
                        TaefHangWatchdog.KillDescendants(processId, processCreationTime, false);
                    }
                }

                uint rawExitCode;
                if (GetExitCodeProcess(pi.hProcess, out rawExitCode))
                {
                    result.ExitCode = unchecked((int)rawExitCode);
                }
                else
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
                        List<string> endedOrphans = assignedToJob
                            ? KillJobProcesses(jobHandle, true)
                            : TaefHangWatchdog.KillDescendants(processId, processCreationTime, true);
                        result.EndedOrphanProcesses = endedOrphans.ToArray();
                        if (endedOrphans.Count > 0)
                        {
                            WaitForReaders(stdoutThread, stderrThread, 1000);
                        }
                    }

                    if (stdoutThread.IsAlive || stderrThread.IsAlive)
                    {
                        // Mark writerClosed before canceling so a reader between ReadFile calls exits immediately
                        // instead of re-entering ReadFile, and retry CancelIoEx across short Join slices in case a
                        // reader had not yet entered ReadFile on the first attempt.
                        lock (writeLock)
                        {
                            writerClosed = true;
                        }

                        CancelAndWaitForReaders(stdoutThread, stdoutReadHandle, stderrThread, stderrReadHandle, 2000);
                    }
                }
            }
            finally
            {
                if (stdoutWriteRaw != IntPtr.Zero) { CloseHandle(stdoutWriteRaw); }
                if (stderrWriteRaw != IntPtr.Zero) { CloseHandle(stderrWriteRaw); }
                if (stdoutReadRaw != IntPtr.Zero) { CloseHandle(stdoutReadRaw); }
                if (stderrReadRaw != IntPtr.Zero) { CloseHandle(stderrReadRaw); }
                if (pi.hThread != IntPtr.Zero)
                {
                    if (pi.hProcess != IntPtr.Zero)
                    {
                        TerminateProcess(pi.hProcess, 1);
                    }
                    CloseHandle(pi.hThread);
                }
                if (pi.hProcess != IntPtr.Zero) { CloseHandle(pi.hProcess); }
                if (jobHandle != IntPtr.Zero) { CloseHandle(jobHandle); }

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

                if (stdoutReader != null && (stdoutThread == null || !stdoutThread.IsAlive))
                {
                    stdoutReader.Dispose();
                }

                if (stderrReader != null && (stderrThread == null || !stderrThread.IsAlive))
                {
                    stderrReader.Dispose();
                }
            }

            return result;
        }

        private static string BuildCommandLine(string filePath, string arguments)
        {
            string trimmed = filePath.Trim();
            string quoted = (trimmed.StartsWith("\"") && trimmed.EndsWith("\"")) ? trimmed : ("\"" + trimmed + "\"");
            return string.IsNullOrEmpty(arguments) ? quoted : (quoted + " " + arguments);
        }

        private static Encoding GetConsoleEncoding()
        {
            try
            {
                return Console.OutputEncoding;
            }
            catch (Exception)
            {
                return Encoding.Default;
            }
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

                List<string> passEnded = TaefHangWatchdog.KillJobProcessIds(jobHandle, pids, excludeExplorer);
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

        private static bool WaitForProcessExit(IntPtr processHandle, double timeoutSeconds)
        {
            if (timeoutSeconds <= 0)
            {
                return WaitForSingleObject(processHandle, INFINITE) == WAIT_OBJECT_0;
            }

            TimeSpan totalTimeout = TimeSpan.FromSeconds(timeoutSeconds);
            Stopwatch sw = Stopwatch.StartNew();
            while (true)
            {
                TimeSpan remaining = totalTimeout - sw.Elapsed;
                if (remaining <= TimeSpan.Zero)
                {
                    return WaitForSingleObject(processHandle, 0) == WAIT_OBJECT_0;
                }

                uint sliceMs = (uint)Math.Min(int.MaxValue, Math.Ceiling(remaining.TotalMilliseconds));
                if (WaitForSingleObject(processHandle, sliceMs) == WAIT_OBJECT_0)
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

        private static void CancelAndWaitForReaders(
            Thread stdoutThread,
            SafeFileHandle stdoutHandle,
            Thread stderrThread,
            SafeFileHandle stderrHandle,
            int timeoutMs)
        {
            Stopwatch sw = Stopwatch.StartNew();
            while (sw.ElapsedMilliseconds < timeoutMs)
            {
                bool anyAlive = false;
                if (stdoutThread != null && stdoutThread.IsAlive)
                {
                    anyAlive = true;
                    CancelPipeRead(stdoutHandle);
                }

                if (stderrThread != null && stderrThread.IsAlive)
                {
                    anyAlive = true;
                    CancelPipeRead(stderrHandle);
                }

                if (!anyAlive)
                {
                    return;
                }

                int remaining = timeoutMs - (int)sw.ElapsedMilliseconds;
                if (remaining <= 0)
                {
                    return;
                }

                int sliceMs = Math.Min(50, remaining);
                if (stdoutThread != null && stdoutThread.IsAlive)
                {
                    stdoutThread.Join(sliceMs);
                }

                remaining = timeoutMs - (int)sw.ElapsedMilliseconds;
                if (remaining > 0 && stderrThread != null && stderrThread.IsAlive)
                {
                    stderrThread.Join(Math.Min(50, remaining));
                }
            }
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
                while (true)
                {
                    lock (writeLock)
                    {
                        if (writerClosed)
                        {
                            break;
                        }
                    }

                    string line = reader.ReadLine();
                    if (line == null)
                    {
                        break;
                    }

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
