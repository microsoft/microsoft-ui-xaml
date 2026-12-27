# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.

Describe 'TaefHangWatchdog' {
    . (Join-Path $PSScriptRoot 'TaefHangWatchdog.ps1')

    $crashDumpPolicyScript = Join-Path $PSScriptRoot '..\..\..\build\PipelineScripts\Set-SystemCompositionEngineCrashDumpPolicy.ps1'

    # Returns a minidump's stream types and the processor architecture it records: 0 for x86, 9 for x64, 12 for ARM64.
    function Get-DumpInfo
    {
        param ([string]$Path)

        $reader = New-Object System.IO.BinaryReader ([System.IO.File]::OpenRead($Path))
        try
        {
            if ($reader.ReadUInt32() -ne 0x504D444D)
            {
                throw "$Path is not a minidump."
            }

            [void]$reader.ReadUInt32()
            $streamCount = $reader.ReadUInt32()
            $directoryRva = $reader.ReadUInt32()
            $streamTypes = @()
            $architecture = $null
            for ($i = 0; $i -lt $streamCount; $i++)
            {
                $reader.BaseStream.Position = $directoryRva + (12 * $i)
                $streamType = $reader.ReadUInt32()
                [void]$reader.ReadUInt32()
                $streamRva = $reader.ReadUInt32()
                $streamTypes += $streamType
                if ($streamType -eq 7) # SystemInfoStream
                {
                    $reader.BaseStream.Position = $streamRva
                    $architecture = $reader.ReadUInt16()
                }
            }

            [pscustomobject]@{ StreamTypes = $streamTypes; Architecture = $architecture }
        }
        finally
        {
            $reader.Dispose()
        }
    }

    # Whether the file contains the text as UTF-16, at any byte offset.
    function Test-FileContainsText
    {
        param ([string]$Path, [string]$Text)

        $latin1 = [System.Text.Encoding]::GetEncoding(28591)
        $content = $latin1.GetString([System.IO.File]::ReadAllBytes($Path))
        $pattern = $latin1.GetString([System.Text.Encoding]::Unicode.GetBytes($Text))
        $content.IndexOf($pattern, [StringComparison]::Ordinal) -ge 0
    }

    # Sets a Windows Error Reporting DumpType under the test's LocalDumps key, for one process or, without -ProcessName,
    # for all of them.
    function Set-TestDumpType
    {
        param ([int]$DumpType, [string]$ProcessName)

        $keyPath = $script:testLocalDumpsRegistryPath
        if ($ProcessName)
        {
            $keyPath = "$keyPath\$ProcessName"
        }

        $baseKey = [Microsoft.Win32.RegistryKey]::OpenBaseKey([Microsoft.Win32.RegistryHive]::CurrentUser, [Microsoft.Win32.RegistryView]::Registry64)
        try
        {
            $key = $baseKey.CreateSubKey($keyPath)
            try
            {
                $key.SetValue('DumpType', $DumpType, [Microsoft.Win32.RegistryValueKind]::DWord)
            }
            finally
            {
                $key.Close()
            }
        }
        finally
        {
            $baseKey.Close()
        }
    }

    # ping.exe stands in for a hung TAEF process: it runs for as long as it's asked to. The marker in its environment
    # stands in for a secret the process holds in memory.
    function Invoke-HungStandIn
    {
        param ([string]$PingPath, [string]$DumpFolder)

        New-Item -ItemType Directory -Path $DumpFolder | Out-Null
        Start-TaefHangWatchdog -TimeoutMinutes 0.05 -DumpFolder $DumpFolder -ProcessNames @('PING') `
            -RegistryHive CurrentUser -LocalDumpsRegistryPath $script:testLocalDumpsRegistryPath

        $startInfo = New-Object System.Diagnostics.ProcessStartInfo $PingPath, '-n 600 127.0.0.1'
        $startInfo.UseShellExecute = $false
        $startInfo.CreateNoWindow = $true
        $startInfo.EnvironmentVariables['TAEF_HANG_WATCHDOG_TEST_MARKER'] = $script:marker
        $standIn = [System.Diagnostics.Process]::Start($startInfo)

        $ended = $standIn.WaitForExit(120000)
        $report = (Stop-TaefHangWatchdog) -join "`n"
        if (-not $ended)
        {
            $standIn.Kill()
        }

        $dumpPath = Join-Path $DumpFolder "PING.$($standIn.Id).hang.dmp"
        $dumpExists = Test-Path -LiteralPath $dumpPath
        [pscustomobject]@{
            Ended = $ended
            Report = $report
            Id = $standIn.Id
            DumpExists = $dumpExists
            Dump = $(if ($dumpExists) { Get-DumpInfo -Path $dumpPath })
            DumpHasMarker = $dumpExists -and (Test-FileContainsText -Path $dumpPath -Text $script:marker)
        }
    }

    # Applies the crash dump policy that RunTestPassSliceOnBuildAgent.ps1 applies while the test host holds a token.
    function Invoke-HungStandInWithTokenPolicy
    {
        param ([string]$PingPath, [string]$DumpFolder)

        $policyState = & $crashDumpPolicyScript -ProcessName 'PING.EXE' -RegistryHive CurrentUser `
            -RegistryView Registry64 -LocalDumpsRegistryPath $script:testLocalDumpsRegistryPath
        try
        {
            Invoke-HungStandIn -PingPath $PingPath -DumpFolder $DumpFolder
        }
        finally
        {
            & $crashDumpPolicyScript -RestoreState $policyState
        }
    }

    $nativeArchitecture = @{ 'x86' = 0; 'AMD64' = 9; 'ARM64' = 12 }[$env:PROCESSOR_ARCHITECTURE]
    $ping = Join-Path ([Environment]::GetFolderPath('System')) 'PING.EXE'
    $ping32 = Join-Path ([Environment]::GetFolderPath('SystemX86')) 'PING.EXE'
    $threadListStream = 3
    # Written only for dumps that include the process's memory.
    $memory64ListStream = 9

    BeforeEach {
        $id = [guid]::NewGuid().ToString('N')
        $script:testRegistryCleanupPath = "Software\Microsoft\Windows\Windows Error Reporting\WinUITests\$id"
        $script:testLocalDumpsRegistryPath = "$script:testRegistryCleanupPath\LocalDumps"
        $script:marker = "TaefHangWatchdogTestMarker-$([guid]::NewGuid().ToString('N'))"
    }

    AfterEach {
        $baseKey = [Microsoft.Win32.RegistryKey]::OpenBaseKey([Microsoft.Win32.RegistryHive]::CurrentUser, [Microsoft.Win32.RegistryView]::Registry64)
        try
        {
            $baseKey.DeleteSubKeyTree($script:testRegistryCleanupPath, $false)
        }
        finally
        {
            $baseKey.Close()
        }
    }

    It 'leaves a run that finishes in time alone' {
        $dumpFolder = Join-Path $TestDrive 'finishes'
        New-Item -ItemType Directory -Path $dumpFolder | Out-Null

        Start-TaefHangWatchdog -TimeoutMinutes 1 -DumpFolder $dumpFolder -ProcessNames @('PING') `
            -RegistryHive CurrentUser -LocalDumpsRegistryPath $script:testLocalDumpsRegistryPath
        (Start-Process -FilePath $ping -ArgumentList @('-n', '1', '127.0.0.1') -WindowStyle Hidden -PassThru).WaitForExit()

        Stop-TaefHangWatchdog | Should BeNullOrEmpty
        @(Get-ChildItem -Path $dumpFolder).Count | Should Be 0
    }

    It 'writes a full dump of a process whose crash dumps are full dumps, then ends it' {
        Set-TestDumpType -DumpType 2 -ProcessName 'PING.EXE'

        $result = Invoke-HungStandIn -PingPath $ping -DumpFolder (Join-Path $TestDrive 'full')

        $result.Ended | Should Be $true
        $result.Report | Should Match 'still running after 0.05 minutes'
        $result.Report | Should Match 'Wrote full dump'
        $result.Report | Should Match "Ended PING \($($result.Id)\)"
        $result.Dump.Architecture | Should Be $nativeArchitecture
        $result.Dump.StreamTypes -contains $memory64ListStream | Should Be $true
        $result.DumpHasMarker | Should Be $true
    }

    It 'writes a mini dump of a process whose crash dumps are limited to mini dumps' {
        Set-TestDumpType -DumpType 2
        Set-TestDumpType -DumpType 2 -ProcessName 'PING.EXE'

        $result = Invoke-HungStandInWithTokenPolicy -PingPath $ping -DumpFolder (Join-Path $TestDrive 'mini')

        $result.Ended | Should Be $true
        $result.Report | Should Match 'Wrote mini dump .*, because crash dumps of PING\.exe'
        $result.Dump.StreamTypes -contains $threadListStream | Should Be $true
        $result.Dump.StreamTypes -contains $memory64ListStream | Should Be $false
        $result.DumpHasMarker | Should Be $false
    }

    It 'writes a mini dump when no crash dump setting is found' {
        $result = Invoke-HungStandIn -PingPath $ping -DumpFolder (Join-Path $TestDrive 'unset')

        $result.Ended | Should Be $true
        $result.Report | Should Match 'Wrote mini dump'
        $result.Dump.StreamTypes -contains $memory64ListStream | Should Be $false
        $result.DumpHasMarker | Should Be $false
    }

    It 'writes 32-bit full dumps of 32-bit processes whose crash dumps are full dumps' -Skip:(-not [Environment]::Is64BitProcess) {
        Set-TestDumpType -DumpType 2

        $result = Invoke-HungStandIn -PingPath $ping32 -DumpFolder (Join-Path $TestDrive 'full32')

        $result.Ended | Should Be $true
        $result.Report | Should Match 'Wrote full dump'
        $result.Dump.Architecture | Should Be 0
        $result.Dump.StreamTypes -contains $memory64ListStream | Should Be $true
        $result.DumpHasMarker | Should Be $true
    }

    It 'writes 32-bit mini dumps of 32-bit processes whose crash dumps are limited to mini dumps' -Skip:(-not [Environment]::Is64BitProcess) {
        Set-TestDumpType -DumpType 2 -ProcessName 'PING.EXE'

        $result = Invoke-HungStandInWithTokenPolicy -PingPath $ping32 -DumpFolder (Join-Path $TestDrive 'mini32')

        $result.Ended | Should Be $true
        $result.Report | Should Match 'Wrote mini dump'
        $result.Dump.Architecture | Should Be 0
        $result.Dump.StreamTypes -contains $threadListStream | Should Be $true
        $result.Dump.StreamTypes -contains $memory64ListStream | Should Be $false
        $result.DumpHasMarker | Should Be $false
    }

    It 'ends descendant processes spawned by a hung watched process' {
        $dumpFolder = Join-Path $TestDrive 'tree'
        New-Item -ItemType Directory -Path $dumpFolder | Out-Null
        $childPidFile = Join-Path $TestDrive 'child.pid'
        $cmdStandIn = Join-Path $TestDrive 'WatchdogTreeStandIn.exe'
        Add-Type -OutputAssembly $cmdStandIn -OutputType ConsoleApplication -TypeDefinition @'
using System;
using System.Diagnostics;
using System.IO;
using System.Threading;

public static class Program
{
    public static int Main(string[] args)
    {
        ProcessStartInfo psi = new ProcessStartInfo(args[0], "-n 600 127.0.0.1");
        psi.UseShellExecute = false;
        psi.CreateNoWindow = true;
        Process child = Process.Start(psi);
        File.WriteAllText(args[1], child.Id.ToString());
        Thread.Sleep(600000);
        return 0;
    }
}
'@

        $standIn = Start-Process -FilePath $cmdStandIn -ArgumentList @($ping, $childPidFile) -WindowStyle Hidden -PassThru
        try
        {
            # Wait until the newly-compiled stand-in has actually spawned its child before arming the short timer,
            # so antivirus scanning on startup can't make the 3-second watchdog fire before the process exists.
            $deadline = (Get-Date).AddSeconds(30)
            while ((-not (Test-Path -LiteralPath $childPidFile)) -and ((Get-Date) -lt $deadline))
            {
                Start-Sleep -Milliseconds 100
            }
            Test-Path -LiteralPath $childPidFile | Should Be $true

            Start-TaefHangWatchdog -TimeoutMinutes 0.05 -DumpFolder $dumpFolder -ProcessNames @('WatchdogTreeStandIn') `
                -RegistryHive CurrentUser -LocalDumpsRegistryPath $script:testLocalDumpsRegistryPath

            $ended = $standIn.WaitForExit(30000)
            $report = (Stop-TaefHangWatchdog) -join "`n"

            $ended | Should Be $true
            $childPid = [int](Get-Content -LiteralPath $childPidFile -Raw).Trim()
            $childRunning = Get-Process -Id $childPid -ErrorAction SilentlyContinue
            $childRunning | Should BeNullOrEmpty
            $report | Should Match "Ended WatchdogTreeStandIn \($($standIn.Id)\)"
            $report | Should Match "Ended PING \($childPid\) \(descendant of hung TAEF process\)"
        }
        finally
        {
            if (-not $standIn.HasExited) { $standIn.Kill() }
            if (Test-Path -LiteralPath $childPidFile)
            {
                $childPid = [int](Get-Content -LiteralPath $childPidFile -Raw).Trim()
                Stop-Process -Id $childPid -Force -ErrorAction SilentlyContinue
            }
        }
    }

    It 'ends a watched host and its descendant spawned during the te exit grace window' {
        $dumpFolder = Join-Path $TestDrive 'grace-straggler'
        New-Item -ItemType Directory -Path $dumpFolder | Out-Null
        $host1PidFile = Join-Path $TestDrive 'host1.pid'
        $host2PidFile = Join-Path $TestDrive 'host2.pid'
        $grandchildPidFile = Join-Path $TestDrive 'grandchild.pid'

        $lateHostExe = Join-Path $TestDrive 'WatchdogGraceHost.exe'
        Add-Type -OutputAssembly $lateHostExe -OutputType ConsoleApplication -TypeDefinition @'
using System;
using System.Diagnostics;
using System.IO;
using System.Threading;

public static class GraceHost
{
    public static int Main(string[] args)
    {
        if (args.Length >= 2)
        {
            ProcessStartInfo psi = new ProcessStartInfo(args[0], "-n 600 127.0.0.1");
            psi.UseShellExecute = false;
            psi.CreateNoWindow = true;
            Process child = Process.Start(psi);
            File.WriteAllText(args[1], child.Id.ToString());
        }
        Thread.Sleep(600000);
        return 0;
    }
}
'@

        $fakeTeExe = Join-Path $TestDrive 'te.exe'
        Add-Type -OutputAssembly $fakeTeExe -OutputType ConsoleApplication -TypeDefinition @'
using System;
using System.Diagnostics;
using System.IO;
using System.Threading;

public static class GraceTe
{
    public static int Main(string[] args)
    {
        string hostExe = args[0];
        string pingExe = args[1];
        string host1PidFile = args[2];
        string host2PidFile = args[3];
        string grandchildPidFile = args[4];

        ProcessStartInfo psi1 = new ProcessStartInfo(hostExe);
        psi1.UseShellExecute = false;
        psi1.CreateNoWindow = true;
        Process host1 = Process.Start(psi1);
        File.WriteAllText(host1PidFile, host1.Id.ToString());

        // Wait until the watchdog ends host1, then spawn a second host + child during the te grace window.
        host1.WaitForExit();

        ProcessStartInfo psi2 = new ProcessStartInfo(hostExe, "\"" + pingExe + "\" \"" + grandchildPidFile + "\"");
        psi2.UseShellExecute = false;
        psi2.CreateNoWindow = true;
        Process host2 = Process.Start(psi2);
        File.WriteAllText(host2PidFile, host2.Id.ToString());

        Thread.Sleep(600000);
        return 0;
    }
}
'@

        $teProc = Start-Process -FilePath $fakeTeExe -ArgumentList @($lateHostExe, $ping, $host1PidFile, $host2PidFile, $grandchildPidFile) -WindowStyle Hidden -PassThru
        try
        {
            $deadline = (Get-Date).AddSeconds(30)
            while ((-not (Test-Path -LiteralPath $host1PidFile)) -and ((Get-Date) -lt $deadline))
            {
                Start-Sleep -Milliseconds 100
            }
            Test-Path -LiteralPath $host1PidFile | Should Be $true

            Start-TaefHangWatchdog -TimeoutMinutes 0.05 -DumpFolder $dumpFolder -ProcessNames @('te', 'WatchdogGraceHost') `
                -RegistryHive CurrentUser -LocalDumpsRegistryPath $script:testLocalDumpsRegistryPath -TeGraceMilliseconds 1500

            $ended = $teProc.WaitForExit(30000)
            $report = (Stop-TaefHangWatchdog) -join "`n"

            $ended | Should Be $true
            Test-Path -LiteralPath $host2PidFile | Should Be $true
            Test-Path -LiteralPath $grandchildPidFile | Should Be $true
            $host2Pid = [int](Get-Content -LiteralPath $host2PidFile -Raw).Trim()
            $grandchildPid = [int](Get-Content -LiteralPath $grandchildPidFile -Raw).Trim()
            (Get-Process -Id $host2Pid -ErrorAction SilentlyContinue) | Should BeNullOrEmpty
            (Get-Process -Id $grandchildPid -ErrorAction SilentlyContinue) | Should BeNullOrEmpty
            $report | Should Match "Ended WatchdogGraceHost \($host2Pid\)"
            $report | Should Match "Ended PING \($grandchildPid\) \(descendant of hung TAEF process\)"
        }
        finally
        {
            if (-not $teProc.HasExited) { $teProc.Kill() }
            foreach ($pf in @($host1PidFile, $host2PidFile, $grandchildPidFile))
            {
                if (Test-Path -LiteralPath $pf)
                {
                    $p = [int](Get-Content -LiteralPath $pf -Raw).Trim()
                    Stop-Process -Id $p -Force -ErrorAction SilentlyContinue
                }
            }
        }
    }
}

Describe 'Invoke-BoundedCommand' {
    . (Join-Path $PSScriptRoot 'TaefHangWatchdog.ps1')

    $ping = Join-Path ([Environment]::GetFolderPath('System')) 'PING.EXE'
    $cmdPath = Join-Path ([Environment]::GetFolderPath('System')) 'cmd.exe'

    It 'tees stdout to the log file and returns the exit code' {
        $logPath = Join-Path $TestDrive 'normal.log'
        $batchPath = Join-Path $TestDrive 'normal.cmd'
        "@echo off`r`necho hello-line-1`r`necho hello-line-2`r`nexit /b 7" | Set-Content -LiteralPath $batchPath -Encoding Ascii

        $result = Invoke-BoundedCommand -FilePath $cmdPath -Arguments "/d /c `"`"$batchPath`"`"" -LogFilePath $logPath -NoEchoToConsole

        $result.ExitCode | Should Be 7
        $result.TimedOut | Should Be $false
        $result.PipeDrainTimedOut | Should Be $false
        $content = Get-Content -LiteralPath $logPath
        ($content -contains 'hello-line-1') | Should Be $true
        ($content -contains 'hello-line-2') | Should Be $true
    }

    It 'does not hang past exit when an orphaned child keeps stdout open' {
        $logPath = Join-Path $TestDrive 'orphan.log'
        $childPidFile = Join-Path $TestDrive 'orphan-child.pid'
        $spawner = Join-Path $TestDrive 'OrphanSpawner.exe'
        Add-Type -OutputAssembly $spawner -OutputType ConsoleApplication -TypeDefinition @'
using System;
using System.Diagnostics;
using System.IO;

public static class Program
{
    public static int Main(string[] args)
    {
        Console.WriteLine("parent-before-spawn");
        ProcessStartInfo psi = new ProcessStartInfo(args[0], "-n 600 127.0.0.1");
        psi.UseShellExecute = false;
        psi.CreateNoWindow = true;
        Process child = Process.Start(psi);
        File.WriteAllText(args[1], child.Id.ToString());
        Console.WriteLine("parent-exiting");
        return 0;
    }
}
'@

        $batchPath = Join-Path $TestDrive 'orphan.cmd'
        "@echo off`r`n`"$spawner`" `"$ping`" `"$childPidFile`"`r`nexit /b 0" | Set-Content -LiteralPath $batchPath -Encoding Ascii

        $sw = [System.Diagnostics.Stopwatch]::StartNew()
        $result = Invoke-BoundedCommand -FilePath $cmdPath -Arguments "/d /c `"`"$batchPath`"`"" -LogFilePath $logPath -NoEchoToConsole -PipeDrainTimeoutSeconds 1
        $sw.Stop()

        try
        {
            $result.ExitCode | Should Be 0
            $result.TimedOut | Should Be $false
            $result.PipeDrainTimedOut | Should Be $true
            ($sw.Elapsed.TotalSeconds -lt 15) | Should Be $true

            $childPid = [int](Get-Content -LiteralPath $childPidFile -Raw).Trim()
            (Get-Process -Id $childPid -ErrorAction SilentlyContinue) | Should BeNullOrEmpty
            ($result.EndedOrphanProcesses -join ',') | Should Match "PING \($childPid\)"

            $content = Get-Content -LiteralPath $logPath
            ($content -contains 'parent-before-spawn') | Should Be $true
            ($content -contains 'parent-exiting') | Should Be $true
        }
        finally
        {
            if (Test-Path -LiteralPath $childPidFile)
            {
                $childPid = [int](Get-Content -LiteralPath $childPidFile -Raw).Trim()
                Stop-Process -Id $childPid -Force -ErrorAction SilentlyContinue
            }
        }
    }

    It 'bounds a hung command with TimeoutSeconds and terminates its descendant tree' {
        $childPidFile = Join-Path $TestDrive 'timeout-child.pid'
        $hanger = Join-Path $TestDrive 'TimeoutHanger.exe'
        Add-Type -OutputAssembly $hanger -OutputType ConsoleApplication -TypeDefinition @'
using System;
using System.Diagnostics;
using System.IO;
using System.Threading;

public static class Program
{
    public static int Main(string[] args)
    {
        Console.WriteLine("partial-output-before-hang");
        Console.Out.Flush();
        ProcessStartInfo psi = new ProcessStartInfo(args[0], "-n 600 127.0.0.1");
        psi.UseShellExecute = false;
        psi.CreateNoWindow = true;
        Process child = Process.Start(psi);
        File.WriteAllText(args[1], child.Id.ToString());
        Thread.Sleep(600000);
        return 0;
    }
}
'@

        $batchPath = Join-Path $TestDrive 'timeout.cmd'
        "@echo off`r`n`"$hanger`" `"$ping`" `"$childPidFile`"" | Set-Content -LiteralPath $batchPath -Encoding Ascii

        $sw = [System.Diagnostics.Stopwatch]::StartNew()
        $result = Invoke-BoundedCommand -FilePath $cmdPath -Arguments "/d /c `"`"$batchPath`"`"" -NoEchoToConsole -CaptureOutput -TimeoutSeconds 2
        $sw.Stop()

        try
        {
            $result.TimedOut | Should Be $true
            ($sw.Elapsed.TotalSeconds -lt 15) | Should Be $true
            ($result.OutputLines -contains 'partial-output-before-hang') | Should Be $true

            $childPid = [int](Get-Content -LiteralPath $childPidFile -Raw).Trim()
            (Get-Process -Id $childPid -ErrorAction SilentlyContinue) | Should BeNullOrEmpty
        }
        finally
        {
            if (Test-Path -LiteralPath $childPidFile)
            {
                $childPid = [int](Get-Content -LiteralPath $childPidFile -Raw).Trim()
                Stop-Process -Id $childPid -Force -ErrorAction SilentlyContinue
            }
        }
    }

    It 'stops reader threads and closes the log file cleanly when an orphaned child keeps emitting lines' {
        $logPath = Join-Path $TestDrive 'chatty-orphan.log'
        $childPidFile = Join-Path $TestDrive 'chatty-child.pid'
        $chattyChild = Join-Path $TestDrive 'ChattyOrphanChild.exe'
        Add-Type -OutputAssembly $chattyChild -OutputType ConsoleApplication -TypeDefinition @'
using System;
using System.Threading;

public static class ChattyChild
{
    public static int Main(string[] args)
    {
        for (int i = 0; i < 60000; i++)
        {
            Console.WriteLine("orphan-noise-" + i);
            Console.Out.Flush();
            Thread.Sleep(5);
        }
        return 0;
    }
}
'@

        $spawner = Join-Path $TestDrive 'ChattyOrphanSpawner.exe'
        Add-Type -OutputAssembly $spawner -OutputType ConsoleApplication -TypeDefinition @'
using System;
using System.Diagnostics;
using System.IO;

public static class ChattySpawner
{
    public static int Main(string[] args)
    {
        Console.WriteLine("chatty-parent-starting");
        ProcessStartInfo psi = new ProcessStartInfo(args[0]);
        psi.UseShellExecute = false;
        psi.CreateNoWindow = true;
        Process child = Process.Start(psi);
        File.WriteAllText(args[1], child.Id.ToString());
        Console.WriteLine("chatty-parent-exiting");
        return 0;
    }
}
'@

        $batchPath = Join-Path $TestDrive 'chatty-orphan.cmd'
        "@echo off`r`n`"$spawner`" `"$chattyChild`" `"$childPidFile`"`r`nexit /b 0" | Set-Content -LiteralPath $batchPath -Encoding Ascii

        $sw = [System.Diagnostics.Stopwatch]::StartNew()
        $result = Invoke-BoundedCommand -FilePath $cmdPath -Arguments "/d /c `"`"$batchPath`"`"" -LogFilePath $logPath -NoEchoToConsole -PipeDrainTimeoutSeconds 0.5
        $sw.Stop()

        try
        {
            $result.ExitCode | Should Be 0
            $result.TimedOut | Should Be $false
            $result.PipeDrainTimedOut | Should Be $true
            ($sw.Elapsed.TotalSeconds -lt 15) | Should Be $true

            $childPid = [int](Get-Content -LiteralPath $childPidFile -Raw).Trim()
            (Get-Process -Id $childPid -ErrorAction SilentlyContinue) | Should BeNullOrEmpty

            # Opening the log file exclusively verifies reader threads exited and closed the log writer.
            $fs = [System.IO.File]::Open($logPath, [System.IO.FileMode]::Open, [System.IO.FileAccess]::ReadWrite, [System.IO.FileShare]::None)
            $fs.Dispose()

            $content = Get-Content -LiteralPath $logPath
            ($content -contains 'chatty-parent-starting') | Should Be $true
            ($content -contains 'chatty-parent-exiting') | Should Be $true
        }
        finally
        {
            if (Test-Path -LiteralPath $childPidFile)
            {
                $childPid = [int](Get-Content -LiteralPath $childPidFile -Raw).Trim()
                Stop-Process -Id $childPid -Force -ErrorAction SilentlyContinue
            }
        }
    }
}
