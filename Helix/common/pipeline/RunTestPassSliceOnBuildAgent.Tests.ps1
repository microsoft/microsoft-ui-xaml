# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.

# End-to-end harness hang tests for RunTestPassSliceOnBuildAgent.ps1, RunHelixWorkItem.ps1, and TaefHangWatchdog.ps1
# using a compiled fake te.exe in $TestDrive.

Describe 'RunTestPassSliceOnBuildAgent harness hang handling' {
    $repoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..'))
    $sliceRunner = Join-Path $repoRoot 'Helix\common\pipeline\RunTestPassSliceOnBuildAgent.ps1'
    $commonTestDir = Join-Path $repoRoot 'Helix\common\test'
    $ping = Join-Path ([Environment]::GetFolderPath('System')) 'PING.EXE'

    function New-FakeTestHarness
    {
        param([string]$Root)

        $payloadDir = Join-Path $Root 'payload'
        $workDir = Join-Path $Root 'work'
        $projDir = Join-Path $Root 'proj'
        $uploadDir = Join-Path $Root 'upload'
        $dumpsDir = Join-Path $Root 'dumps'
        $picturesDir = Join-Path $Root 'pictures'
        foreach ($d in @($payloadDir, $workDir, $projDir, $uploadDir, $dumpsDir, $picturesDir))
        {
            New-Item -ItemType Directory -Path $d -Force | Out-Null
        }

        foreach ($file in @('RunHelixWorkItem.cmd', 'RunHelixWorkItem.ps1', 'TaefHangWatchdog.ps1', 'HelixTestHelpers.cs', 'ConvertWttLogToXUnit.ps1'))
        {
            Copy-Item -LiteralPath (Join-Path $commonTestDir $file) -Destination (Join-Path $payloadDir $file) -Force
        }

        # Stub out machine-wide setup/cleanup scripts so tests stay isolated in $TestDrive.
        foreach ($stub in @('RunSetupIfNeeded.ps1', 'TestPass-PreRunCore.ps1', 'TestPass-EnsureMachineStateCore.ps1', 'TestPass-PostRunCore.ps1'))
        {
            "Write-Host '$stub (stub)'" | Set-Content -LiteralPath (Join-Path $payloadDir $stub) -Encoding Ascii
        }

        # Compile a real te.exe stand-in so TaefHangWatchdog matches it by its actual process name ("te").
        $fakeTePath = Join-Path $payloadDir 'te.exe'
        Add-Type -OutputAssembly $fakeTePath -OutputType ConsoleApplication -TypeDefinition @'
using System;
using System.Diagnostics;
using System.IO;
using System.Text;
using System.Threading;

public static class FakeTe
{
    private static void WriteValidWtt(string path, string testName, string result)
    {
        string xml =
            "<?xml version=\"1.0\" encoding=\"UTF-16\" ?>\r\n" +
            "<WTT-Logger>\r\n" +
            "<RTI ID=\"1\" Frequency=\"10000000\" />\r\n" +
            "<StartTest Title=\"" + testName + "\" TUID=\"\" >\r\n" +
            "<Data><WexTraceInfo ThreadId=\"1\" ProcessId=\"2\" TimeStamp=\"1000\" LogSessionId=\"1\" SessionTraceCount=\"1\"/></Data>\r\n" +
            "</StartTest>\r\n" +
            "<EndTest Title=\"" + testName + "\" TUID=\"\" Result=\"" + result + "\" Repro=\"\" >\r\n" +
            "<Data><WexTraceInfo ThreadId=\"1\" ProcessId=\"2\" TimeStamp=\"1500\" LogSessionId=\"1\" SessionTraceCount=\"2\"/></Data>\r\n" +
            "</EndTest>\r\n" +
            "</WTT-Logger>\r\n";
        File.WriteAllText(path, xml, Encoding.Unicode);
    }

    private static void RecordInvocation(string uploadRoot, string allArgs)
    {
        if (string.IsNullOrEmpty(uploadRoot))
        {
            return;
        }

        string tag = "original";
        if (allArgs.IndexOf("/testmode:Loop", StringComparison.OrdinalIgnoreCase) >= 0)
        {
            tag = "loop";
        }
        else if (allArgs.IndexOf("FakeSuite::", StringComparison.OrdinalIgnoreCase) >= 0)
        {
            tag = "rerun";
        }

        File.AppendAllText(Path.Combine(uploadRoot, "invocations.txt"), tag + Environment.NewLine);
    }

    private static void WriteTruncatedWtt(string path, string testName)
    {
        string xml =
            "<?xml version=\"1.0\" encoding=\"UTF-16\" ?>\r\n" +
            "<WTT-Logger>\r\n" +
            "<RTI ID=\"1\" Frequency=\"10000000\" />\r\n" +
            "<StartTest Title=\"" + testName + "\" TUID=\"\" >\r\n" +
            "<Data><WexTraceInfo ThreadId=\"1\" ProcessId=\"2\" TimeStamp=\"1000\" LogSessionId=\"1\" SessionTraceCount=\"1\"/></Data>\r\n" +
            "</StartTest>\r\n" +
            "<EndTest Title=\"" + testName + "\" TUID=\"\" Result=\"Pass\" Repro=\"\" >\r\n" +
            "<Data><WexTraceInfo ThreadId=\"1\" ProcessId=\"2\" TimeStamp=\"1500\" LogSessionId=\"1\" SessionTraceCount=\"2\"/></Data>\r\n" +
            "</EndTest>\r\n" +
            "<Msg UserText=\"truncated";
        File.WriteAllText(path, xml, Encoding.Unicode);
    }

    private static int SpawnOrphan(string pingPath, string pidFile)
    {
        ProcessStartInfo psi = new ProcessStartInfo(pingPath, "-n 600 127.0.0.1");
        psi.UseShellExecute = false;
        psi.CreateNoWindow = true;
        Process child = Process.Start(psi);
        if (!string.IsNullOrEmpty(pidFile))
        {
            File.WriteAllText(pidFile, child.Id.ToString());
        }
        return child.Id;
    }

    public static int Main(string[] args)
    {
        string allArgs = string.Join(" ", args);
        bool isList = allArgs.IndexOf("/list", StringComparison.OrdinalIgnoreCase) >= 0;
        string pingPath = Environment.GetEnvironmentVariable("FAKE_TE_PING_PATH") ?? "ping.exe";
        string pidDir = Environment.GetEnvironmentVariable("FAKE_TE_PID_DIR") ?? "";
        string uploadRoot = Environment.GetEnvironmentVariable("HELIX_WORKITEM_UPLOAD_ROOT") ?? "";
        string workItem = string.IsNullOrEmpty(uploadRoot) ? "unknown" : Path.GetFileName(uploadRoot);

        if (isList)
        {
            if (allArgs.IndexOf("MODE_LIST_HANG", StringComparison.OrdinalIgnoreCase) >= 0)
            {
                Console.WriteLine("FakeTe: /list hanging for " + workItem);
                Console.Out.Flush();
                string pidFile = string.IsNullOrEmpty(pidDir) ? null : Path.Combine(pidDir, workItem + ".list.pid");
                SpawnOrphan(pingPath, pidFile);
                Thread.Sleep(600000);
                return 0;
            }

            Console.WriteLine("                FakeSuite::TestA");
            return 0;
        }

        if (allArgs.IndexOf("MODE_HANG_WITH_ORPHAN", StringComparison.OrdinalIgnoreCase) >= 0)
        {
            Console.WriteLine("FakeTe: hanging with orphan stdout holder for " + workItem);
            Console.Out.Flush();
            string pidFile = string.IsNullOrEmpty(pidDir) ? null : Path.Combine(pidDir, workItem + ".orphan.pid");
            SpawnOrphan(pingPath, pidFile);
            Thread.Sleep(600000);
            return 0;
        }

        if (allArgs.IndexOf("MODE_EXIT_WITH_ORPHAN", StringComparison.OrdinalIgnoreCase) >= 0)
        {
            Console.WriteLine("FakeTe: exiting normally while orphan holds stdout for " + workItem);
            Console.Out.Flush();
            string pidFile = string.IsNullOrEmpty(pidDir) ? null : Path.Combine(pidDir, workItem + ".orphan.pid");
            SpawnOrphan(pingPath, pidFile);
            WriteValidWtt(Path.Combine(Environment.CurrentDirectory, "te.wtl"), "FakeSuite::OrphanExitPass", "Pass");
            return 0;
        }

        if (allArgs.IndexOf("MODE_APPX_3D05_PERSISTENT", StringComparison.OrdinalIgnoreCase) >= 0 ||
            allArgs.IndexOf("FakeSuite::Appx3D05Persistent", StringComparison.OrdinalIgnoreCase) >= 0)
        {
            RecordInvocation(uploadRoot, allArgs);
            Console.WriteLine("Error: TAEF: [HRESULT: 0x80073CF6] Failed to create the test host process for out of process test execution. (Package installation call failed for C:\\fake\\AppXManifest.xml. (Activity ID: {00000000-0000-0000-0000-000000000001}; Error Text: \"An internal error occurred with error 0x80073D05.\"; Extended Error Code: 0x80073D05))");
            Console.WriteLine("StartGroup: FakeSuite::Appx3D05Persistent");
            Console.WriteLine("EndGroup: FakeSuite::Appx3D05Persistent [Blocked]");
            WriteValidWtt(Path.Combine(Environment.CurrentDirectory, "te.wtl"), "FakeSuite::Appx3D05Persistent", "Blocked");
            return 1;
        }

        if (allArgs.IndexOf("MODE_APPX_3D05_TRANSIENT", StringComparison.OrdinalIgnoreCase) >= 0 ||
            allArgs.IndexOf("FakeSuite::Appx3D05Transient", StringComparison.OrdinalIgnoreCase) >= 0)
        {
            RecordInvocation(uploadRoot, allArgs);
            bool isRerun = allArgs.IndexOf("FakeSuite::Appx3D05Transient", StringComparison.OrdinalIgnoreCase) >= 0;
            if (!isRerun)
            {
                Console.WriteLine("Error: TAEF: [HRESULT: 0x80073CF6] Failed to create the test host process for out of process test execution. (Package installation call failed for C:\\fake\\AppXManifest.xml. (Activity ID: {00000000-0000-0000-0000-000000000002}; Error Text: \"An internal error occurred with error 0x80073D05.\"; Extended Error Code: 0x80073D05))");
                Console.WriteLine("StartGroup: FakeSuite::Appx3D05Transient");
                Console.WriteLine("EndGroup: FakeSuite::Appx3D05Transient [Blocked]");
                WriteValidWtt(Path.Combine(Environment.CurrentDirectory, "te.wtl"), "FakeSuite::Appx3D05Transient", "Blocked");
                return 1;
            }

            Console.WriteLine("StartGroup: FakeSuite::Appx3D05Transient");
            Console.WriteLine("EndGroup: FakeSuite::Appx3D05Transient [Passed]");
            WriteValidWtt(Path.Combine(Environment.CurrentDirectory, "te.wtl"), "FakeSuite::Appx3D05Transient", "Pass");
            return 0;
        }

        if (allArgs.IndexOf("MODE_HANG", StringComparison.OrdinalIgnoreCase) >= 0)
        {
            Console.WriteLine("FakeTe: hanging for " + workItem);
            Console.Out.Flush();
            Thread.Sleep(600000);
            return 0;
        }

        if (allArgs.IndexOf("MODE_LIST_HANG", StringComparison.OrdinalIgnoreCase) >= 0)
        {
            Console.WriteLine("StartGroup: FakeSuite::TestA");
            Console.WriteLine("EndGroup: FakeSuite::TestA [Passed]");
            Console.Out.Flush();
            WriteTruncatedWtt(Path.Combine(Environment.CurrentDirectory, "te.wtl"), "FakeSuite::TestA");
            return unchecked((int)0xC0000005);
        }

        Console.WriteLine("StartGroup: FakeSuite::PassTest");
        Console.WriteLine("EndGroup: FakeSuite::PassTest [Passed]");
        WriteValidWtt(Path.Combine(Environment.CurrentDirectory, "te.wtl"), "FakeSuite::PassTest", "Pass");
        return 0;
    }
}
'@

        [pscustomobject]@{
            PayloadDir = $payloadDir
            WorkDir = $workDir
            ProjDir = $projDir
            UploadDir = $uploadDir
            DumpsDir = $dumpsDir
            PicturesDir = $picturesDir
        }
    }

    function Write-WorkItemsProj
    {
        param(
            [string]$Path,
            [hashtable[]]$Items
        )

        $xmlItems = foreach ($item in $Items)
        {
            $name = $item.Name
            $mode = $item.Mode
            @"
    <HelixWorkItem Include="$name">
      <PreCommands>set testnameprefix=</PreCommands>
      <Command>call %HELIX_CORRELATION_PAYLOAD%\RunHelixWorkItem.cmd FakeTests.dll /taefQuery /select:"@Name='$mode'" /taefParameters</Command>
    </HelixWorkItem>
"@
        }

        @"
<Project>
  <ItemGroup>
$($xmlItems -join "`r`n")
  </ItemGroup>
</Project>
"@ | Set-Content -LiteralPath $Path -Encoding UTF8
    }

    function Invoke-SliceInChildPowerShell
    {
        param(
            [object]$Harness,
            [double]$TeHangTimeoutMinutes = 0.03,
            [int]$MaxConsecutiveHangs = 2,
            [int]$MaxConsecutiveAppxDeploymentFailures = 2,
            [double]$ListTimeoutSeconds = 3,
            [double]$AppxRecoveryTimeoutSeconds = 10,
            [string]$PidDir
        )

        $psExe = Join-Path ([Environment]::GetFolderPath('System')) 'WindowsPowerShell\v1.0\powershell.exe'
        $psi = New-Object System.Diagnostics.ProcessStartInfo
        $psi.FileName = $psExe
        $psi.Arguments = "-NoProfile -NonInteractive -ExecutionPolicy Bypass -File `"$sliceRunner`" -WorkItemProjDir `"$($Harness.ProjDir)`" -WorkItemProjFileNameFilter `"*.proj`" -TestPayloadDir `"$($Harness.PayloadDir)`" -UploadRoot `"$($Harness.UploadDir)`" -DumpsDir `"$($Harness.DumpsDir)`" -JobPositionInPhase 1 -TotalJobsInPhase 1 -TeHangTimeoutMinutes $TeHangTimeoutMinutes -MaxConsecutiveHangs $MaxConsecutiveHangs -MaxConsecutiveAppxDeploymentFailures $MaxConsecutiveAppxDeploymentFailures"
        $psi.WorkingDirectory = $Harness.WorkDir
        $psi.UseShellExecute = $false
        $psi.CreateNoWindow = $true
        $psi.RedirectStandardOutput = $true
        $psi.RedirectStandardError = $true
        $psi.EnvironmentVariables['FAKE_TE_PING_PATH'] = $ping
        $psi.EnvironmentVariables['FAKE_TE_PID_DIR'] = $PidDir
        $psi.EnvironmentVariables['WINUI_TEST_PICTURES_DIR'] = $Harness.PicturesDir
        $psi.EnvironmentVariables['WINUI_TE_HANG_GRACE_SECONDS'] = '0.5'
        $psi.EnvironmentVariables['WINUI_TE_LIST_TIMEOUT_SECONDS'] = $ListTimeoutSeconds.ToString([Globalization.CultureInfo]::InvariantCulture)
        $psi.EnvironmentVariables['WINUI_APPX_RECOVERY_TIMEOUT_SECONDS'] = $AppxRecoveryTimeoutSeconds.ToString([Globalization.CultureInfo]::InvariantCulture)

        $proc = [System.Diagnostics.Process]::Start($psi)
        $stdoutTask = $proc.StandardOutput.ReadToEndAsync()
        $stderrTask = $proc.StandardError.ReadToEndAsync()
        $finished = $proc.WaitForExit(120000)
        if (-not $finished)
        {
            $proc.Kill()
        }

        [pscustomobject]@{
            Finished = $finished
            ExitCode = $(if ($finished) { $proc.ExitCode } else { -1 })
            StdOut = $(if ($finished) { $stdoutTask.Result } else { '' })
            StdErr = $(if ($finished) { $stderrTask.Result } else { '' })
        }
    }

    function Cleanup-TrackedPids
    {
        param([string]$PidDir)

        if ($PidDir -and (Test-Path -LiteralPath $PidDir))
        {
            foreach ($file in (Get-ChildItem -Path $PidDir -Filter '*.pid' -ErrorAction SilentlyContinue))
            {
                $raw = (Get-Content -LiteralPath $file.FullName -Raw -ErrorAction SilentlyContinue)
                if ($raw -and ($raw.Trim() -match '^\d+$'))
                {
                    Stop-Process -Id ([int]$raw.Trim()) -Force -ErrorAction SilentlyContinue
                }
            }
        }
    }

    It 'does not hang on orphaned child stdout handles after watchdog fire or normal work-item exit' {
        $root = Join-Path $TestDrive 'e2e-orphan'
        $pidDir = Join-Path $root 'pids'
        New-Item -ItemType Directory -Path $pidDir -Force | Out-Null
        $harness = New-FakeTestHarness -Root $root
        Write-WorkItemsProj -Path (Join-Path $harness.ProjDir 'items.proj') -Items @(
            @{ Name = 'WI1_HangOrphan'; Mode = 'MODE_HANG_WITH_ORPHAN' },
            @{ Name = 'WI2_ExitOrphan'; Mode = 'MODE_EXIT_WITH_ORPHAN' },
            @{ Name = 'WI3_NormalPass'; Mode = 'MODE_PASS' }
        )

        try
        {
            $run = Invoke-SliceInChildPowerShell -Harness $harness -TeHangTimeoutMinutes 0.03 -MaxConsecutiveHangs 2 -PidDir $pidDir

            $run.Finished | Should Be $true
            $run.ExitCode | Should Not Be 0

            # Both orphaned child processes must have been terminated.
            foreach ($name in @('WI1_HangOrphan', 'WI2_ExitOrphan'))
            {
                $pidFile = Join-Path $pidDir "$name.orphan.pid"
                Test-Path -LiteralPath $pidFile | Should Be $true
                $orphanPid = [int](Get-Content -LiteralPath $pidFile -Raw).Trim()
                (Get-Process -Id $orphanPid -ErrorAction SilentlyContinue) | Should BeNullOrEmpty
            }

            # WI1 hung; WI2 and WI3 still ran cleanly afterwards.
            Test-Path -LiteralPath (Join-Path $harness.UploadDir 'WI1_HangOrphan\TaefHang.txt') | Should Be $true
            Test-Path -LiteralPath (Join-Path $harness.WorkDir 'testResults-WI1_HangOrphan.xml') | Should Be $true
            Test-Path -LiteralPath (Join-Path $harness.WorkDir 'testResults-WI2_ExitOrphan.xml') | Should Be $true
            Test-Path -LiteralPath (Join-Path $harness.WorkDir 'testResults-WI3_NormalPass.xml') | Should Be $true

            $wi1Console = Get-Content -LiteralPath (Join-Path $harness.UploadDir 'WI1_HangOrphan\console.log') -Raw
            $wi1Console | Should Match 'WorkItemEndTime:'
            $wi1Console.Contains((Join-Path $harness.PicturesDir 'XamlTaefOutput')) | Should Be $true
            $wi2Console = Get-Content -LiteralPath (Join-Path $harness.UploadDir 'WI2_ExitOrphan\console.log') -Raw
            $wi2Console | Should Match 'WorkItemEndTime:'
        }
        finally
        {
            Cleanup-TrackedPids -PidDir $pidDir
        }
    }

    It 'bails out of the slice after MaxConsecutiveHangs consecutive hung work items' {
        $root = Join-Path $TestDrive 'e2e-consecutive'
        $pidDir = Join-Path $root 'pids'
        New-Item -ItemType Directory -Path $pidDir -Force | Out-Null
        $harness = New-FakeTestHarness -Root $root
        Write-WorkItemsProj -Path (Join-Path $harness.ProjDir 'items.proj') -Items @(
            @{ Name = 'WI1_Hang'; Mode = 'MODE_HANG' },
            @{ Name = 'WI2_Hang'; Mode = 'MODE_HANG' },
            @{ Name = 'WI3_ShouldSkip'; Mode = 'MODE_HANG' },
            @{ Name = 'WI4_ShouldSkip'; Mode = 'MODE_HANG' }
        )

        try
        {
            $run = Invoke-SliceInChildPowerShell -Harness $harness -TeHangTimeoutMinutes 0.03 -MaxConsecutiveHangs 2 -PidDir $pidDir

            $run.Finished | Should Be $true
            $run.ExitCode | Should Not Be 0

            Test-Path -LiteralPath (Join-Path $harness.UploadDir 'WI1_Hang\TaefHang.txt') | Should Be $true
            Test-Path -LiteralPath (Join-Path $harness.UploadDir 'WI2_Hang\TaefHang.txt') | Should Be $true
            Test-Path -LiteralPath (Join-Path $harness.UploadDir 'WI3_ShouldSkip') | Should Be $false
            Test-Path -LiteralPath (Join-Path $harness.UploadDir 'WI4_ShouldSkip') | Should Be $false

            $combinedOutput = $run.StdOut + "`n" + $run.StdErr
            $combinedOutput | Should Match 'Stopping this test slice after 2 consecutive work items hung'
            $combinedOutput | Should Match 'Skipping 2 remaining work item\(s\): WI3_ShouldSkip, WI4_ShouldSkip'
        }
        finally
        {
            Cleanup-TrackedPids -PidDir $pidDir
        }
    }

    It 'resets the consecutive hang count when an intervening work item does not hang' {
        $root = Join-Path $TestDrive 'e2e-nonconsecutive'
        $pidDir = Join-Path $root 'pids'
        New-Item -ItemType Directory -Path $pidDir -Force | Out-Null
        $harness = New-FakeTestHarness -Root $root
        Write-WorkItemsProj -Path (Join-Path $harness.ProjDir 'items.proj') -Items @(
            @{ Name = 'WI1_Hang'; Mode = 'MODE_HANG' },
            @{ Name = 'WI2_Pass'; Mode = 'MODE_PASS' },
            @{ Name = 'WI3_Hang'; Mode = 'MODE_HANG' }
        )

        try
        {
            $run = Invoke-SliceInChildPowerShell -Harness $harness -TeHangTimeoutMinutes 0.03 -MaxConsecutiveHangs 2 -PidDir $pidDir

            $run.Finished | Should Be $true
            $run.ExitCode | Should Not Be 0

            Test-Path -LiteralPath (Join-Path $harness.UploadDir 'WI1_Hang\TaefHang.txt') | Should Be $true
            Test-Path -LiteralPath (Join-Path $harness.WorkDir 'testResults-WI2_Pass.xml') | Should Be $true
            Test-Path -LiteralPath (Join-Path $harness.UploadDir 'WI3_Hang\TaefHang.txt') | Should Be $true
            ($run.StdOut + "`n" + $run.StdErr) | Should Not Match 'Stopping this test slice'
        }
        finally
        {
            Cleanup-TrackedPids -PidDir $pidDir
        }
    }

    It 'bounds a hung te.exe /list in Test-SelectedTestsRan and fails the work item as Unverified' {
        $root = Join-Path $TestDrive 'e2e-list-hang'
        $pidDir = Join-Path $root 'pids'
        New-Item -ItemType Directory -Path $pidDir -Force | Out-Null
        $harness = New-FakeTestHarness -Root $root
        Write-WorkItemsProj -Path (Join-Path $harness.ProjDir 'items.proj') -Items @(
            @{ Name = 'WI1_ListHang'; Mode = 'MODE_LIST_HANG' },
            @{ Name = 'WI2_NormalPass'; Mode = 'MODE_PASS' }
        )

        try
        {
            $run = Invoke-SliceInChildPowerShell -Harness $harness -TeHangTimeoutMinutes 1 -MaxConsecutiveHangs 2 -ListTimeoutSeconds 2 -PidDir $pidDir

            $run.Finished | Should Be $true
            $run.ExitCode | Should Not Be 0

            # The child process spawned by hung te.exe /list must have been terminated.
            $pidFile = Join-Path $pidDir 'WI1_ListHang.list.pid'
            Test-Path -LiteralPath $pidFile | Should Be $true
            $listChildPid = [int](Get-Content -LiteralPath $pidFile -Raw).Trim()
            (Get-Process -Id $listChildPid -ErrorAction SilentlyContinue) | Should BeNullOrEmpty

            # TaefRuns.json records selectionCheck=Unverified with the timeout message.
            $runsPath = Join-Path $harness.UploadDir 'WI1_ListHang\TaefRuns.json'
            Test-Path -LiteralPath $runsPath | Should Be $true
            $runs = @(Get-Content -LiteralPath $runsPath -Raw | ConvertFrom-Json)
            $runs[0].selectionCheck | Should Be 'Unverified'
            $runs[0].selectionCheckFailure | Should Match 'timed out after 2 seconds'

            # testResults-WI1_ListHang.xml includes both the recovered test and the failed TaefRunIncomplete test,
            # and WI2 still ran afterwards.
            $wi1Xml = Get-Content -LiteralPath (Join-Path $harness.WorkDir 'testResults-WI1_ListHang.xml') -Raw
            $wi1Xml | Should Match 'FakeSuite::TestA'
            $wi1Xml | Should Match 'WI1_ListHang\.TaefRunIncomplete'
            Test-Path -LiteralPath (Join-Path $harness.WorkDir 'testResults-WI2_NormalPass.xml') | Should Be $true
        }
        finally
        {
            Cleanup-TrackedPids -PidDir $pidDir
        }
    }

    It 'skips all reruns when AppX 0x80073D05 recovery detects an unrecoverable zombie host' {
        $root = Join-Path $TestDrive 'e2e-appx-zombie'
        $pidDir = Join-Path $root 'pids'
        New-Item -ItemType Directory -Path $pidDir -Force | Out-Null
        $harness = New-FakeTestHarness -Root $root
        @'
param([string]$RecoverAppxPackage = '')
if ($RecoverAppxPackage)
{
    throw 'Zombie TAEF host process(es) remained present after Stop-Process -Force: TE.ProcessHost (5312).'
}
Write-Host 'TestPass-EnsureMachineStateCore.ps1 (stub)'
'@ | Set-Content -LiteralPath (Join-Path $harness.PayloadDir 'TestPass-EnsureMachineStateCore.ps1') -Encoding Ascii

        Write-WorkItemsProj -Path (Join-Path $harness.ProjDir 'items.proj') -Items @(
            @{ Name = 'WI1_AppxZombie'; Mode = 'MODE_APPX_3D05_PERSISTENT' }
        )

        $run = Invoke-SliceInChildPowerShell -Harness $harness -TeHangTimeoutMinutes 1 -MaxConsecutiveAppxDeploymentFailures 2 -PidDir $pidDir

        $run.Finished | Should Be $true
        $run.ExitCode | Should Not Be 0

        # Only the original te.exe run executes; both rerun and 9x loop are skipped.
        $invocations = @(Get-Content -LiteralPath (Join-Path $harness.UploadDir 'WI1_AppxZombie\invocations.txt'))
        $invocations.Count | Should Be 1
        $invocations[0] | Should Be 'original'

        $failurePath = Join-Path $harness.UploadDir 'WI1_AppxZombie\AppxDeploymentFailure.txt'
        Test-Path -LiteralPath $failurePath | Should Be $true
        (Get-Content -LiteralPath $failurePath -Raw) | Should Match 'TE\.ProcessHost \(5312\)'

        $runs = @(Get-Content -LiteralPath (Join-Path $harness.UploadDir 'WI1_AppxZombie\TaefRuns.json') -Raw | ConvertFrom-Json)
        $runs[0].appxDeploymentFailureCount | Should Be 1
        Test-Path -LiteralPath (Join-Path $harness.WorkDir 'testResults-WI1_AppxZombie.xml') | Should Be $true
    }

    It 'skips the 9x loop on persistent AppX 0x80073D05 and bails out after MaxConsecutiveAppxDeploymentFailures' {
        $root = Join-Path $TestDrive 'e2e-appx-storm'
        $pidDir = Join-Path $root 'pids'
        New-Item -ItemType Directory -Path $pidDir -Force | Out-Null
        $harness = New-FakeTestHarness -Root $root
        Write-WorkItemsProj -Path (Join-Path $harness.ProjDir 'items.proj') -Items @(
            @{ Name = 'WI1_AppxStorm'; Mode = 'MODE_APPX_3D05_PERSISTENT' },
            @{ Name = 'WI2_AppxStorm'; Mode = 'MODE_APPX_3D05_PERSISTENT' },
            @{ Name = 'WI3_ShouldSkip'; Mode = 'MODE_APPX_3D05_PERSISTENT' },
            @{ Name = 'WI4_ShouldSkip'; Mode = 'MODE_APPX_3D05_PERSISTENT' }
        )

        $run = Invoke-SliceInChildPowerShell -Harness $harness -TeHangTimeoutMinutes 1 -MaxConsecutiveAppxDeploymentFailures 2 -PidDir $pidDir

        $run.Finished | Should Be $true
        $run.ExitCode | Should Not Be 0

        foreach ($wi in @('WI1_AppxStorm', 'WI2_AppxStorm'))
        {
            $invocations = @(Get-Content -LiteralPath (Join-Path $harness.UploadDir "$wi\invocations.txt"))
            ($invocations -join ',') | Should Be 'original,rerun'
            Test-Path -LiteralPath (Join-Path $harness.UploadDir "$wi\AppxDeploymentFailure.txt") | Should Be $true
            Test-Path -LiteralPath (Join-Path $harness.WorkDir "testResults-$wi.xml") | Should Be $true
        }

        Test-Path -LiteralPath (Join-Path $harness.UploadDir 'WI3_ShouldSkip') | Should Be $false
        Test-Path -LiteralPath (Join-Path $harness.UploadDir 'WI4_ShouldSkip') | Should Be $false

        $combinedOutput = $run.StdOut + "`n" + $run.StdErr
        $combinedOutput | Should Match 'Stopping this test slice after 2 consecutive work items hit unrecovered AppX 0x80073D05 deployment failures'
        $combinedOutput | Should Match 'Skipping 2 remaining work item\(s\): WI3_ShouldSkip, WI4_ShouldSkip'
    }

    It 'recovers from a transient AppX 0x80073D05 failure on rerun and resets the consecutive failure count' {
        $root = Join-Path $TestDrive 'e2e-appx-recover'
        $pidDir = Join-Path $root 'pids'
        New-Item -ItemType Directory -Path $pidDir -Force | Out-Null
        $harness = New-FakeTestHarness -Root $root
        Write-WorkItemsProj -Path (Join-Path $harness.ProjDir 'items.proj') -Items @(
            @{ Name = 'WI1_Transient'; Mode = 'MODE_APPX_3D05_TRANSIENT' },
            @{ Name = 'WI2_Pass'; Mode = 'MODE_PASS' }
        )

        $run = Invoke-SliceInChildPowerShell -Harness $harness -TeHangTimeoutMinutes 1 -MaxConsecutiveAppxDeploymentFailures 2 -PidDir $pidDir

        $run.Finished | Should Be $true
        $run.ExitCode | Should Be 0
        Test-Path -LiteralPath (Join-Path $harness.UploadDir 'WI1_Transient\AppxDeploymentFailure.txt') | Should Be $false
        $invocations = @(Get-Content -LiteralPath (Join-Path $harness.UploadDir 'WI1_Transient\invocations.txt'))
        ($invocations -join ',') | Should Be 'original,rerun'
        Test-Path -LiteralPath (Join-Path $harness.WorkDir 'testResults-WI1_Transient.xml') | Should Be $true
        Test-Path -LiteralPath (Join-Path $harness.WorkDir 'testResults-WI2_Pass.xml') | Should Be $true
    }

    It 'resets the consecutive AppX 0x80073D05 count when an intervening work item succeeds' {
        $root = Join-Path $TestDrive 'e2e-appx-nonconsecutive'
        $pidDir = Join-Path $root 'pids'
        New-Item -ItemType Directory -Path $pidDir -Force | Out-Null
        $harness = New-FakeTestHarness -Root $root
        Write-WorkItemsProj -Path (Join-Path $harness.ProjDir 'items.proj') -Items @(
            @{ Name = 'WI1_AppxStorm'; Mode = 'MODE_APPX_3D05_PERSISTENT' },
            @{ Name = 'WI2_Pass'; Mode = 'MODE_PASS' },
            @{ Name = 'WI3_AppxStorm'; Mode = 'MODE_APPX_3D05_PERSISTENT' }
        )

        $run = Invoke-SliceInChildPowerShell -Harness $harness -TeHangTimeoutMinutes 1 -MaxConsecutiveAppxDeploymentFailures 2 -PidDir $pidDir

        $run.Finished | Should Be $true
        $run.ExitCode | Should Not Be 0
        Test-Path -LiteralPath (Join-Path $harness.UploadDir 'WI1_AppxStorm\AppxDeploymentFailure.txt') | Should Be $true
        Test-Path -LiteralPath (Join-Path $harness.WorkDir 'testResults-WI2_Pass.xml') | Should Be $true
        Test-Path -LiteralPath (Join-Path $harness.UploadDir 'WI3_AppxStorm\AppxDeploymentFailure.txt') | Should Be $true
        ($run.StdOut + "`n" + $run.StdErr) | Should Not Match 'Stopping this test slice'
    }

    It 'bounds a hung AppX recovery script and skips reruns instead of stalling the work item' {
        $root = Join-Path $TestDrive 'e2e-appx-recovery-timeout'
        $pidDir = Join-Path $root 'pids'
        New-Item -ItemType Directory -Path $pidDir -Force | Out-Null
        $harness = New-FakeTestHarness -Root $root
        @'
param([string]$RecoverAppxPackage = '')
if ($RecoverAppxPackage)
{
    Start-Sleep -Seconds 60
}
Write-Host 'TestPass-EnsureMachineStateCore.ps1 (stub)'
'@ | Set-Content -LiteralPath (Join-Path $harness.PayloadDir 'TestPass-EnsureMachineStateCore.ps1') -Encoding Ascii

        Write-WorkItemsProj -Path (Join-Path $harness.ProjDir 'items.proj') -Items @(
            @{ Name = 'WI1_HungRecovery'; Mode = 'MODE_APPX_3D05_PERSISTENT' }
        )

        $run = Invoke-SliceInChildPowerShell -Harness $harness -TeHangTimeoutMinutes 1 -AppxRecoveryTimeoutSeconds 2 -PidDir $pidDir

        $run.Finished | Should Be $true
        $run.ExitCode | Should Not Be 0
        $invocations = @(Get-Content -LiteralPath (Join-Path $harness.UploadDir 'WI1_HungRecovery\invocations.txt'))
        $invocations.Count | Should Be 1
        $invocations[0] | Should Be 'original'
        $failureText = Get-Content -LiteralPath (Join-Path $harness.UploadDir 'WI1_HungRecovery\AppxDeploymentFailure.txt') -Raw
        $failureText | Should Match 'timed out after 2 seconds'
    }
}
