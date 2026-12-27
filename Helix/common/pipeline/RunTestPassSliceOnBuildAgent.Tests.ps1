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

        $testManifestDir = Join-Path $payloadDir 'Test'
        New-Item -ItemType Directory -Path $testManifestDir -Force | Out-Null
        @'
<?xml version="1.0" encoding="utf-8"?>
<Package xmlns="http://schemas.microsoft.com/appx/manifest/foundation/windows10">
  <Identity Name="XamlTAEFTests" ProcessorArchitecture="x86" Publisher="CN=Microsoft Corporation, O=Microsoft Corporation, L=Redmond, S=Washington, C=US" Version="1.0.0.0" />
</Package>
'@ | Set-Content -LiteralPath (Join-Path $testManifestDir 'AppXManifest.xml') -Encoding UTF8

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

    private static void WriteMultiResultWtt(string path, string testName, string[] results)
    {
        StringBuilder sb = new StringBuilder();
        sb.Append("<?xml version=\"1.0\" encoding=\"UTF-16\" ?>\r\n");
        sb.Append("<WTT-Logger>\r\n");
        sb.Append("<RTI ID=\"1\" Frequency=\"10000000\" />\r\n");
        long ts = 1000;
        int traceCount = 1;
        foreach (string result in results)
        {
            sb.Append("<StartTest Title=\"" + testName + "\" TUID=\"\" >\r\n");
            sb.Append("<Data><WexTraceInfo ThreadId=\"1\" ProcessId=\"2\" TimeStamp=\"" + ts + "\" LogSessionId=\"1\" SessionTraceCount=\"" + (traceCount++) + "\"/></Data>\r\n");
            sb.Append("</StartTest>\r\n");
            ts += 500;
            sb.Append("<EndTest Title=\"" + testName + "\" TUID=\"\" Result=\"" + result + "\" Repro=\"\" >\r\n");
            sb.Append("<Data><WexTraceInfo ThreadId=\"1\" ProcessId=\"2\" TimeStamp=\"" + ts + "\" LogSessionId=\"1\" SessionTraceCount=\"" + (traceCount++) + "\"/></Data>\r\n");
            sb.Append("</EndTest>\r\n");
            ts += 500;
        }
        sb.Append("</WTT-Logger>\r\n");
        File.WriteAllText(path, sb.ToString(), Encoding.Unicode);
    }

    private static void WriteErrorOnlyWtt(string path, string errorText)
    {
        string xml =
            "<?xml version=\"1.0\" encoding=\"UTF-16\" ?>\r\n" +
            "<WTT-Logger>\r\n" +
            "<RTI ID=\"1\" Frequency=\"10000000\" />\r\n" +
            "<Error UserText=\"" + errorText + "\">\r\n" +
            "<Data><WexTraceInfo ThreadId=\"1\" ProcessId=\"2\" TimeStamp=\"1000\" LogSessionId=\"1\" SessionTraceCount=\"1\"/></Data>\r\n" +
            "</Error>\r\n" +
            "</WTT-Logger>\r\n";
        File.WriteAllText(path, xml, Encoding.Unicode);
    }

    private static int RecordInvocation(string uploadRoot, string allArgs)
    {
        if (string.IsNullOrEmpty(uploadRoot))
        {
            return 1;
        }

        string tag = "original";
        if (allArgs.IndexOf("/testmode:Loop", StringComparison.OrdinalIgnoreCase) >= 0)
        {
            tag = allArgs.IndexOf("/Loop:8", StringComparison.OrdinalIgnoreCase) >= 0 ? "loop8" : "loop9";
        }
        else if (allArgs.IndexOf("FakeSuite::", StringComparison.OrdinalIgnoreCase) >= 0)
        {
            tag = "rerun";
        }

        string file = Path.Combine(uploadRoot, "invocations.txt");
        File.AppendAllText(file, tag + Environment.NewLine);
        return File.ReadAllLines(file).Length;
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

        string ownedManifest = Path.Combine(Environment.CurrentDirectory, "Test", "AppXManifest.xml");

        if (allArgs.IndexOf("MODE_APPX_3D05_PERSISTENT", StringComparison.OrdinalIgnoreCase) >= 0 ||
            allArgs.IndexOf("FakeSuite::Appx3D05Persistent", StringComparison.OrdinalIgnoreCase) >= 0)
        {
            RecordInvocation(uploadRoot, allArgs);
            Console.WriteLine("Error: TAEF: [HRESULT: 0x80073CF6] Failed to create the test host process for out of process test execution. (Package installation call failed for " + ownedManifest + ". (Activity ID: {00000000-0000-0000-0000-000000000001}; Error Text: \"An internal error occurred with error 0x80073D05.\"; Extended Error Code: 0x80073D05))");
            Console.WriteLine("StartGroup: FakeSuite::Appx3D05Persistent");
            Console.WriteLine("EndGroup: FakeSuite::Appx3D05Persistent [Blocked]");
            WriteValidWtt(Path.Combine(Environment.CurrentDirectory, "te.wtl"), "FakeSuite::Appx3D05Persistent", "Blocked");
            return 1;
        }

        if (allArgs.IndexOf("MODE_APPX_3D05_UNOWNED_MANIFEST", StringComparison.OrdinalIgnoreCase) >= 0 ||
            allArgs.IndexOf("FakeSuite::Appx3D05Unowned", StringComparison.OrdinalIgnoreCase) >= 0)
        {
            RecordInvocation(uploadRoot, allArgs);
            Console.WriteLine("Error: TAEF: [HRESULT: 0x80073CF6] Failed to create the test host process for out of process test execution. (Package installation call failed for C:\\outside\\UnrelatedAppXManifest.xml. (Activity ID: {00000000-0000-0000-0000-000000000009}; Error Text: \"An internal error occurred with error 0x80073D05.\"; Extended Error Code: 0x80073D05))");
            Console.WriteLine("StartGroup: FakeSuite::Appx3D05Unowned");
            Console.WriteLine("EndGroup: FakeSuite::Appx3D05Unowned [Blocked]");
            WriteValidWtt(Path.Combine(Environment.CurrentDirectory, "te.wtl"), "FakeSuite::Appx3D05Unowned", "Blocked");
            return 1;
        }

        if (allArgs.IndexOf("MODE_APPX_3D05_TRANSIENT", StringComparison.OrdinalIgnoreCase) >= 0 ||
            allArgs.IndexOf("FakeSuite::Appx3D05Transient", StringComparison.OrdinalIgnoreCase) >= 0)
        {
            RecordInvocation(uploadRoot, allArgs);
            bool isRerun = allArgs.IndexOf("FakeSuite::Appx3D05Transient", StringComparison.OrdinalIgnoreCase) >= 0;
            if (!isRerun)
            {
                Console.WriteLine("Error: TAEF: [HRESULT: 0x80073CF6] Failed to create the test host process for out of process test execution. (Package installation call failed for " + ownedManifest + ". (Activity ID: {00000000-0000-0000-0000-000000000002}; Error Text: \"An internal error occurred with error 0x80073D05.\"; Extended Error Code: 0x80073D05))");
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

        if (allArgs.IndexOf("MODE_APPX_3D05_RERUN_PARTIAL_RECOVER", StringComparison.OrdinalIgnoreCase) >= 0 ||
            allArgs.IndexOf("FakeSuite::Appx3D05RerunPartialA", StringComparison.OrdinalIgnoreCase) >= 0 ||
            allArgs.IndexOf("FakeSuite::Appx3D05RerunPartialB", StringComparison.OrdinalIgnoreCase) >= 0)
        {
            int count = RecordInvocation(uploadRoot, allArgs);
            if (count == 1)
            {
                Console.WriteLine("Error: TAEF: [HRESULT: 0x80073CF6] Failed to create the test host process for out of process test execution. (Package installation call failed for " + ownedManifest + ". (Extended Error Code: 0x80073D05))");
                Console.WriteLine("StartGroup: FakeSuite::Appx3D05RerunPartialA");
                Console.WriteLine("EndGroup: FakeSuite::Appx3D05RerunPartialA [Blocked]");
                Console.WriteLine("StartGroup: FakeSuite::Appx3D05RerunPartialB");
                Console.WriteLine("EndGroup: FakeSuite::Appx3D05RerunPartialB [Blocked]");
                string xml =
                    "<?xml version=\"1.0\" encoding=\"UTF-16\" ?>\r\n<WTT-Logger>\r\n<RTI ID=\"1\" Frequency=\"10000000\" />\r\n" +
                    "<StartTest Title=\"FakeSuite::Appx3D05RerunPartialA\" TUID=\"\" ><Data><WexTraceInfo ThreadId=\"1\" ProcessId=\"2\" TimeStamp=\"1000\" LogSessionId=\"1\" SessionTraceCount=\"1\"/></Data></StartTest>\r\n" +
                    "<EndTest Title=\"FakeSuite::Appx3D05RerunPartialA\" TUID=\"\" Result=\"Blocked\" Repro=\"\" ><Data><WexTraceInfo ThreadId=\"1\" ProcessId=\"2\" TimeStamp=\"1500\" LogSessionId=\"1\" SessionTraceCount=\"2\"/></Data></EndTest>\r\n" +
                    "<StartTest Title=\"FakeSuite::Appx3D05RerunPartialB\" TUID=\"\" ><Data><WexTraceInfo ThreadId=\"1\" ProcessId=\"2\" TimeStamp=\"2000\" LogSessionId=\"1\" SessionTraceCount=\"3\"/></Data></StartTest>\r\n" +
                    "<EndTest Title=\"FakeSuite::Appx3D05RerunPartialB\" TUID=\"\" Result=\"Blocked\" Repro=\"\" ><Data><WexTraceInfo ThreadId=\"1\" ProcessId=\"2\" TimeStamp=\"2500\" LogSessionId=\"1\" SessionTraceCount=\"4\"/></Data></EndTest>\r\n" +
                    "</WTT-Logger>\r\n";
                File.WriteAllText(Path.Combine(Environment.CurrentDirectory, "te.wtl"), xml, Encoding.Unicode);
                return 2;
            }

            if (count == 2)
            {
                // Transient 0x80073D05 on test A, then test B deploys and passes in the same rerun.
                Console.WriteLine("Error: TAEF: [HRESULT: 0x80073CF6] Failed to create the test host process for out of process test execution. (Package installation call failed for " + ownedManifest + ". (Extended Error Code: 0x80073D05))");
                Console.WriteLine("StartGroup: FakeSuite::Appx3D05RerunPartialA");
                Console.WriteLine("EndGroup: FakeSuite::Appx3D05RerunPartialA [Blocked]");
                Console.WriteLine("StartGroup: FakeSuite::Appx3D05RerunPartialB");
                Console.WriteLine("EndGroup: FakeSuite::Appx3D05RerunPartialB [Passed]");
                string xml =
                    "<?xml version=\"1.0\" encoding=\"UTF-16\" ?>\r\n<WTT-Logger>\r\n<RTI ID=\"1\" Frequency=\"10000000\" />\r\n" +
                    "<StartTest Title=\"FakeSuite::Appx3D05RerunPartialA\" TUID=\"\" ><Data><WexTraceInfo ThreadId=\"1\" ProcessId=\"2\" TimeStamp=\"1000\" LogSessionId=\"1\" SessionTraceCount=\"1\"/></Data></StartTest>\r\n" +
                    "<EndTest Title=\"FakeSuite::Appx3D05RerunPartialA\" TUID=\"\" Result=\"Blocked\" Repro=\"\" ><Data><WexTraceInfo ThreadId=\"1\" ProcessId=\"2\" TimeStamp=\"1500\" LogSessionId=\"1\" SessionTraceCount=\"2\"/></Data></EndTest>\r\n" +
                    "<StartTest Title=\"FakeSuite::Appx3D05RerunPartialB\" TUID=\"\" ><Data><WexTraceInfo ThreadId=\"1\" ProcessId=\"2\" TimeStamp=\"2000\" LogSessionId=\"1\" SessionTraceCount=\"3\"/></Data></StartTest>\r\n" +
                    "<EndTest Title=\"FakeSuite::Appx3D05RerunPartialB\" TUID=\"\" Result=\"Pass\" Repro=\"\" ><Data><WexTraceInfo ThreadId=\"1\" ProcessId=\"2\" TimeStamp=\"2500\" LogSessionId=\"1\" SessionTraceCount=\"4\"/></Data></EndTest>\r\n" +
                    "</WTT-Logger>\r\n";
                File.WriteAllText(Path.Combine(Environment.CurrentDirectory, "te.wtl"), xml, Encoding.Unicode);
                return 1;
            }

            // Remaining 9x loop passes test A so both tests recover cleanly.
            string[] passResults = new string[9];
            for (int i = 0; i < 9; i++)
            {
                passResults[i] = "Pass";
                Console.WriteLine("StartGroup: FakeSuite::Appx3D05RerunPartialA");
                Console.WriteLine("EndGroup: FakeSuite::Appx3D05RerunPartialA [Passed]");
            }
            WriteMultiResultWtt(Path.Combine(Environment.CurrentDirectory, "te.wtl"), "FakeSuite::Appx3D05RerunPartialA", passResults);
            return 0;
        }

        if (allArgs.IndexOf("MODE_APPX_3D05_ON_RERUN_STILL_BLOCKED", StringComparison.OrdinalIgnoreCase) >= 0 ||
            allArgs.IndexOf("FakeSuite::Appx3D05OnRerunBlocked", StringComparison.OrdinalIgnoreCase) >= 0)
        {
            int count = RecordInvocation(uploadRoot, allArgs);
            if (count == 1)
            {
                Console.WriteLine("StartGroup: FakeSuite::Appx3D05OnRerunBlocked");
                Console.WriteLine("Error: Verify: Ordinary assertion failure");
                Console.WriteLine("EndGroup: FakeSuite::Appx3D05OnRerunBlocked [Failed]");
                WriteValidWtt(Path.Combine(Environment.CurrentDirectory, "te.wtl"), "FakeSuite::Appx3D05OnRerunBlocked", "Fail");
                return 1;
            }

            Console.WriteLine("Error: TAEF: [HRESULT: 0x80073CF6] Failed to create the test host process for out of process test execution. (Package installation call failed for " + ownedManifest + ". (Activity ID: {00000000-0000-0000-0000-000000000003}; Error Text: \"An internal error occurred with error 0x80073D05.\"; Extended Error Code: 0x80073D05))");
            Console.WriteLine("StartGroup: FakeSuite::Appx3D05OnRerunBlocked");
            Console.WriteLine("EndGroup: FakeSuite::Appx3D05OnRerunBlocked [Blocked]");
            WriteValidWtt(Path.Combine(Environment.CurrentDirectory, "te.wtl"), "FakeSuite::Appx3D05OnRerunBlocked", "Blocked");
            return 1;
        }

        if (allArgs.IndexOf("MODE_APPX_3D05_ORIG_RERUN_NO_TESTS", StringComparison.OrdinalIgnoreCase) >= 0 ||
            allArgs.IndexOf("FakeSuite::Appx3D05OrigRerunNoTests", StringComparison.OrdinalIgnoreCase) >= 0)
        {
            int count = RecordInvocation(uploadRoot, allArgs);
            if (count == 1)
            {
                Console.WriteLine("Error: TAEF: [HRESULT: 0x80073CF6] Failed to create the test host process for out of process test execution. (Package installation call failed for " + ownedManifest + ". (Extended Error Code: 0x80073D05))");
                Console.WriteLine("StartGroup: FakeSuite::Appx3D05OrigRerunNoTests");
                Console.WriteLine("EndGroup: FakeSuite::Appx3D05OrigRerunNoTests [Blocked]");
                WriteValidWtt(Path.Combine(Environment.CurrentDirectory, "te.wtl"), "FakeSuite::Appx3D05OrigRerunNoTests", "Blocked");
                return 1;
            }

            // First rerun (the recovery check) exits without logging 0x80073D05 and without executing any test.
            Console.WriteLine("Error: TAEF: [HRESULT: 0x800706BE] Failed to create the test host process (RPC failure).");
            Console.WriteLine("StartGroup: FakeSuite::Appx3D05OrigRerunNoTests");
            Console.WriteLine("EndGroup: FakeSuite::Appx3D05OrigRerunNoTests [Blocked]");
            WriteValidWtt(Path.Combine(Environment.CurrentDirectory, "te.wtl"), "FakeSuite::Appx3D05OrigRerunNoTests", "Blocked");
            return 1;
        }

        if (allArgs.IndexOf("MODE_APPX_3D05_ON_RERUN_VERIFY_NO_TESTS", StringComparison.OrdinalIgnoreCase) >= 0 ||
            allArgs.IndexOf("FakeSuite::Appx3D05VerifyNoTests", StringComparison.OrdinalIgnoreCase) >= 0)
        {
            int count = RecordInvocation(uploadRoot, allArgs);
            if (count == 1)
            {
                Console.WriteLine("StartGroup: FakeSuite::Appx3D05VerifyNoTests");
                Console.WriteLine("Error: Verify: Ordinary assertion failure");
                Console.WriteLine("EndGroup: FakeSuite::Appx3D05VerifyNoTests [Failed]");
                WriteValidWtt(Path.Combine(Environment.CurrentDirectory, "te.wtl"), "FakeSuite::Appx3D05VerifyNoTests", "Fail");
                return 1;
            }

            if (count == 2)
            {
                Console.WriteLine("Error: TAEF: [HRESULT: 0x80073CF6] Failed to create the test host process for out of process test execution. (Package installation call failed for " + ownedManifest + ". (Extended Error Code: 0x80073D05))");
                Console.WriteLine("StartGroup: FakeSuite::Appx3D05VerifyNoTests");
                Console.WriteLine("EndGroup: FakeSuite::Appx3D05VerifyNoTests [Blocked]");
                WriteValidWtt(Path.Combine(Environment.CurrentDirectory, "te.wtl"), "FakeSuite::Appx3D05VerifyNoTests", "Blocked");
                return 1;
            }

            // Verification run exits early with a non-0x80073D05 error and executes zero tests.
            Console.WriteLine("Error: TAEF: [HRESULT: 0x800706BE] Failed to create the test host process (RPC failure).");
            WriteErrorOnlyWtt(Path.Combine(Environment.CurrentDirectory, "te.wtl"), "RPC failure before any test ran");
            return 1;
        }

        if (allArgs.IndexOf("MODE_APPX_3D05_ON_RERUN_RECOVERED", StringComparison.OrdinalIgnoreCase) >= 0 ||
            allArgs.IndexOf("FakeSuite::Appx3D05OnRerunRecovered", StringComparison.OrdinalIgnoreCase) >= 0)
        {
            int count = RecordInvocation(uploadRoot, allArgs);
            if (count == 1)
            {
                Console.WriteLine("StartGroup: FakeSuite::Appx3D05OnRerunRecovered");
                Console.WriteLine("Error: Verify: Ordinary assertion failure");
                Console.WriteLine("EndGroup: FakeSuite::Appx3D05OnRerunRecovered [Failed]");
                WriteValidWtt(Path.Combine(Environment.CurrentDirectory, "te.wtl"), "FakeSuite::Appx3D05OnRerunRecovered", "Fail");
                return 1;
            }

            if (count == 2)
            {
                Console.WriteLine("Error: TAEF: [HRESULT: 0x80073CF6] Failed to create the test host process for out of process test execution. (Package installation call failed for " + ownedManifest + ". (Activity ID: {00000000-0000-0000-0000-000000000004}; Error Text: \"An internal error occurred with error 0x80073D05.\"; Extended Error Code: 0x80073D05))");
                Console.WriteLine("StartGroup: FakeSuite::Appx3D05OnRerunRecovered");
                Console.WriteLine("EndGroup: FakeSuite::Appx3D05OnRerunRecovered [Blocked]");
                WriteValidWtt(Path.Combine(Environment.CurrentDirectory, "te.wtl"), "FakeSuite::Appx3D05OnRerunRecovered", "Blocked");
                return 1;
            }

            if (allArgs.IndexOf("/testmode:Loop", StringComparison.OrdinalIgnoreCase) >= 0)
            {
                string[] results = new string[8];
                for (int i = 0; i < 8; i++)
                {
                    results[i] = "Pass";
                    Console.WriteLine("StartGroup: FakeSuite::Appx3D05OnRerunRecovered");
                    Console.WriteLine("EndGroup: FakeSuite::Appx3D05OnRerunRecovered [Passed]");
                }
                WriteMultiResultWtt(Path.Combine(Environment.CurrentDirectory, "te.wtl"), "FakeSuite::Appx3D05OnRerunRecovered", results);
                return 0;
            }

            Console.WriteLine("StartGroup: FakeSuite::Appx3D05OnRerunRecovered");
            Console.WriteLine("EndGroup: FakeSuite::Appx3D05OnRerunRecovered [Passed]");
            WriteValidWtt(Path.Combine(Environment.CurrentDirectory, "te.wtl"), "FakeSuite::Appx3D05OnRerunRecovered", "Pass");
            return 0;
        }

        if (allArgs.IndexOf("MODE_APPX_3D05_LOOP_ISOLATED", StringComparison.OrdinalIgnoreCase) >= 0 ||
            allArgs.IndexOf("FakeSuite::Appx3D05LoopIsolated", StringComparison.OrdinalIgnoreCase) >= 0)
        {
            RecordInvocation(uploadRoot, allArgs);
            if (allArgs.IndexOf("/testmode:Loop", StringComparison.OrdinalIgnoreCase) >= 0)
            {
                Console.WriteLine("Error: TAEF: [HRESULT: 0x80073CF6] Failed to create the test host process for out of process test execution. (Package installation call failed for " + ownedManifest + ". (Activity ID: {00000000-0000-0000-0000-000000000005}; Error Text: \"An internal error occurred with error 0x80073D05.\"; Extended Error Code: 0x80073D05))");
                Console.WriteLine("StartGroup: FakeSuite::Appx3D05LoopIsolated");
                Console.WriteLine("EndGroup: FakeSuite::Appx3D05LoopIsolated [Blocked]");
                string[] results = new string[9];
                results[0] = "Blocked";
                for (int i = 1; i < 9; i++)
                {
                    results[i] = "Pass";
                    Console.WriteLine("StartGroup: FakeSuite::Appx3D05LoopIsolated");
                    Console.WriteLine("EndGroup: FakeSuite::Appx3D05LoopIsolated [Passed]");
                }
                WriteMultiResultWtt(Path.Combine(Environment.CurrentDirectory, "te.wtl"), "FakeSuite::Appx3D05LoopIsolated", results);
                return 1;
            }

            Console.WriteLine("StartGroup: FakeSuite::Appx3D05LoopIsolated");
            Console.WriteLine("Error: Verify: Ordinary assertion failure");
            Console.WriteLine("EndGroup: FakeSuite::Appx3D05LoopIsolated [Failed]");
            WriteValidWtt(Path.Combine(Environment.CurrentDirectory, "te.wtl"), "FakeSuite::Appx3D05LoopIsolated", "Fail");
            return 1;
        }

        if (allArgs.IndexOf("MODE_APPX_3D05_ERROR_ONLY_WTT", StringComparison.OrdinalIgnoreCase) >= 0)
        {
            RecordInvocation(uploadRoot, allArgs);
            Console.WriteLine("Error: TAEF: [HRESULT: 0x80073CF6] Failed to create the test host process for out of process test execution. (Package installation call failed for C:\\fake\\AppXManifest.xml. (Activity ID: {00000000-0000-0000-0000-000000000006}; Error Text: \"An internal error occurred with error 0x80073D05.\"; Extended Error Code: 0x80073D05))");
            WriteErrorOnlyWtt(Path.Combine(Environment.CurrentDirectory, "te.wtl"), "TAEF host creation failed with 0x80073D05");
            return 1;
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
param([switch]$RecoverAppx, [string]$RecoverAppxPackageFamilyName = '')
if ($RecoverAppx -or $RecoverAppxPackageFamilyName)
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
            @{ Name = 'WI3_AppxStorm'; Mode = 'MODE_APPX_3D05_PERSISTENT' },
            @{ Name = 'WI4_PassAfterReset'; Mode = 'MODE_PASS' }
        )

        $run = Invoke-SliceInChildPowerShell -Harness $harness -TeHangTimeoutMinutes 1 -MaxConsecutiveAppxDeploymentFailures 2 -PidDir $pidDir

        $run.Finished | Should Be $true
        $run.ExitCode | Should Not Be 0
        Test-Path -LiteralPath (Join-Path $harness.UploadDir 'WI1_AppxStorm\AppxDeploymentFailure.txt') | Should Be $true
        Test-Path -LiteralPath (Join-Path $harness.WorkDir 'testResults-WI2_Pass.xml') | Should Be $true
        Test-Path -LiteralPath (Join-Path $harness.UploadDir 'WI3_AppxStorm\AppxDeploymentFailure.txt') | Should Be $true
        Test-Path -LiteralPath (Join-Path $harness.WorkDir 'testResults-WI4_PassAfterReset.xml') | Should Be $true
        ($run.StdOut + "`n" + $run.StdErr) | Should Not Match 'Stopping this test slice'
    }

    It 'bounds a hung AppX recovery script and skips reruns instead of stalling the work item' {
        $root = Join-Path $TestDrive 'e2e-appx-recovery-timeout'
        $pidDir = Join-Path $root 'pids'
        New-Item -ItemType Directory -Path $pidDir -Force | Out-Null
        $harness = New-FakeTestHarness -Root $root
        @'
param([switch]$RecoverAppx, [string]$RecoverAppxPackageFamilyName = '')
if ($RecoverAppx -or $RecoverAppxPackageFamilyName)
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

    It 'verifies deployment with a single attempt when the first 0x80073D05 happens on rerun and skips the remaining loop if still blocked' {
        $root = Join-Path $TestDrive 'e2e-appx-rerun-verify-blocked'
        $pidDir = Join-Path $root 'pids'
        New-Item -ItemType Directory -Path $pidDir -Force | Out-Null
        $harness = New-FakeTestHarness -Root $root
        Write-WorkItemsProj -Path (Join-Path $harness.ProjDir 'items.proj') -Items @(
            @{ Name = 'WI1_RerunBlocked'; Mode = 'MODE_APPX_3D05_ON_RERUN_STILL_BLOCKED' }
        )

        $run = Invoke-SliceInChildPowerShell -Harness $harness -TeHangTimeoutMinutes 1 -MaxConsecutiveAppxDeploymentFailures 2 -PidDir $pidDir

        $run.Finished | Should Be $true
        $run.ExitCode | Should Not Be 0

        # original (ordinary fail) -> rerun (0x80073D05, cleanup exits 0) -> single verification attempt (still 0x80073D05); no /Loop run.
        $invocations = @(Get-Content -LiteralPath (Join-Path $harness.UploadDir 'WI1_RerunBlocked\invocations.txt'))
        ($invocations -join ',') | Should Be 'original,rerun,rerun'

        $runs = @(Get-Content -LiteralPath (Join-Path $harness.UploadDir 'WI1_RerunBlocked\TaefRuns.json') -Raw | ConvertFrom-Json)
        (($runs | ForEach-Object { $_.run }) -join ',') | Should Be 'original,rerun,rerun_verify'

        Test-Path -LiteralPath (Join-Path $harness.UploadDir 'WI1_RerunBlocked\te_rerun_more.wtl') | Should Be $true
        Test-Path -LiteralPath (Join-Path $harness.UploadDir 'WI1_RerunBlocked\te_rerun_multiple.wtl') | Should Be $false
        Test-Path -LiteralPath (Join-Path $harness.UploadDir 'WI1_RerunBlocked\AppxDeploymentFailure.txt') | Should Be $true
        Test-Path -LiteralPath (Join-Path $harness.WorkDir 'testResults-WI1_RerunBlocked.xml') | Should Be $true
    }

    It 'schedules the remaining 8 loop iterations when the post-recovery verification attempt deploys cleanly' {
        $root = Join-Path $TestDrive 'e2e-appx-rerun-verify-recovered'
        $pidDir = Join-Path $root 'pids'
        New-Item -ItemType Directory -Path $pidDir -Force | Out-Null
        $harness = New-FakeTestHarness -Root $root
        Write-WorkItemsProj -Path (Join-Path $harness.ProjDir 'items.proj') -Items @(
            @{ Name = 'WI1_RerunRecovered'; Mode = 'MODE_APPX_3D05_ON_RERUN_RECOVERED' }
        )

        $run = Invoke-SliceInChildPowerShell -Harness $harness -TeHangTimeoutMinutes 1 -MaxConsecutiveAppxDeploymentFailures 2 -PidDir $pidDir

        $run.Finished | Should Be $true
        $run.ExitCode | Should Be 0

        $invocations = @(Get-Content -LiteralPath (Join-Path $harness.UploadDir 'WI1_RerunRecovered\invocations.txt'))
        ($invocations -join ',') | Should Be 'original,rerun,rerun,loop8'
        Test-Path -LiteralPath (Join-Path $harness.UploadDir 'WI1_RerunRecovered\AppxDeploymentFailure.txt') | Should Be $false

        [xml]$results = Get-Content -LiteralPath (Join-Path $harness.WorkDir 'testResults-WI1_RerunRecovered.xml') -Raw
        $results.assemblies.assembly.failed | Should Be '0'
        $results.assemblies.assembly.skipped | Should Be '1'
    }

    It 'keeps retry results without writing AppxDeploymentFailure.txt when an isolated loop 0x80073D05 is followed by passes' {
        $root = Join-Path $TestDrive 'e2e-appx-loop-isolated'
        $pidDir = Join-Path $root 'pids'
        New-Item -ItemType Directory -Path $pidDir -Force | Out-Null
        $harness = New-FakeTestHarness -Root $root
        Write-WorkItemsProj -Path (Join-Path $harness.ProjDir 'items.proj') -Items @(
            @{ Name = 'WI1_LoopIsolated'; Mode = 'MODE_APPX_3D05_LOOP_ISOLATED' },
            @{ Name = 'WI2_Pass'; Mode = 'MODE_PASS' }
        )

        $run = Invoke-SliceInChildPowerShell -Harness $harness -TeHangTimeoutMinutes 1 -MaxConsecutiveAppxDeploymentFailures 2 -PidDir $pidDir

        $run.Finished | Should Be $true
        $run.ExitCode | Should Be 0

        $invocations = @(Get-Content -LiteralPath (Join-Path $harness.UploadDir 'WI1_LoopIsolated\invocations.txt'))
        ($invocations -join ',') | Should Be 'original,rerun,loop9'
        Test-Path -LiteralPath (Join-Path $harness.UploadDir 'WI1_LoopIsolated\AppxDeploymentFailure.txt') | Should Be $false

        # 8 passes in the 9x loop exceed the default 5-pass threshold -> reported as Skip (unreliable), 0 failures.
        [xml]$results = Get-Content -LiteralPath (Join-Path $harness.WorkDir 'testResults-WI1_LoopIsolated.xml') -Raw
        $results.assemblies.assembly.failed | Should Be '0'
        $results.assemblies.assembly.skipped | Should Be '1'
        Test-Path -LiteralPath (Join-Path $harness.WorkDir 'testResults-WI2_Pass.xml') | Should Be $true
    }

    It 'writes AppxDeploymentFailure.txt and fails the slice on a well-formed error-only WTT with zero test rows' {
        $root = Join-Path $TestDrive 'e2e-appx-error-only-wtt'
        $pidDir = Join-Path $root 'pids'
        New-Item -ItemType Directory -Path $pidDir -Force | Out-Null
        $harness = New-FakeTestHarness -Root $root
        Write-WorkItemsProj -Path (Join-Path $harness.ProjDir 'items.proj') -Items @(
            @{ Name = 'WI1_ErrorOnlyWtt'; Mode = 'MODE_APPX_3D05_ERROR_ONLY_WTT' },
            @{ Name = 'WI2_Healthy'; Mode = 'MODE_PASS' }
        )

        $run = Invoke-SliceInChildPowerShell -Harness $harness -TeHangTimeoutMinutes 1 -MaxConsecutiveAppxDeploymentFailures 2 -PidDir $pidDir

        $run.Finished | Should Be $true
        $run.ExitCode | Should Not Be 0

        $failurePath = Join-Path $harness.UploadDir 'WI1_ErrorOnlyWtt\AppxDeploymentFailure.txt'
        Test-Path -LiteralPath $failurePath | Should Be $true
        (Get-Content -LiteralPath $failurePath -Raw) | Should Match 'no failed tests to rerun'
        Test-Path -LiteralPath (Join-Path $harness.WorkDir 'testResults-WI1_ErrorOnlyWtt.xml') | Should Be $true
        Test-Path -LiteralPath (Join-Path $harness.WorkDir 'testResults-WI2_Healthy.xml') | Should Be $true
    }

    It 'skips the remaining loop and writes AppxDeploymentFailure.txt when the verification run executes zero tests without logging 0x80073D05' {
        $root = Join-Path $TestDrive 'e2e-appx-verify-no-tests'
        $pidDir = Join-Path $root 'pids'
        New-Item -ItemType Directory -Path $pidDir -Force | Out-Null
        $harness = New-FakeTestHarness -Root $root
        Write-WorkItemsProj -Path (Join-Path $harness.ProjDir 'items.proj') -Items @(
            @{ Name = 'WI1_VerifyNoTests'; Mode = 'MODE_APPX_3D05_ON_RERUN_VERIFY_NO_TESTS' }
        )

        $run = Invoke-SliceInChildPowerShell -Harness $harness -TeHangTimeoutMinutes 1 -MaxConsecutiveAppxDeploymentFailures 2 -PidDir $pidDir

        $run.Finished | Should Be $true
        $run.ExitCode | Should Not Be 0

        $invocations = @(Get-Content -LiteralPath (Join-Path $harness.UploadDir 'WI1_VerifyNoTests\invocations.txt'))
        ($invocations -join ',') | Should Be 'original,rerun,rerun'
        Test-Path -LiteralPath (Join-Path $harness.UploadDir 'WI1_VerifyNoTests\te_rerun_multiple.wtl') | Should Be $false

        $failurePath = Join-Path $harness.UploadDir 'WI1_VerifyNoTests\AppxDeploymentFailure.txt'
        Test-Path -LiteralPath $failurePath | Should Be $true
        (Get-Content -LiteralPath $failurePath -Raw) | Should Match 'exited without executing any test'
    }

    It 'skips the 9x loop and writes AppxDeploymentFailure.txt when the post-recovery first rerun executes zero tests without logging 0x80073D05' {
        $root = Join-Path $TestDrive 'e2e-appx-orig-rerun-no-tests'
        $pidDir = Join-Path $root 'pids'
        New-Item -ItemType Directory -Path $pidDir -Force | Out-Null
        $harness = New-FakeTestHarness -Root $root
        Write-WorkItemsProj -Path (Join-Path $harness.ProjDir 'items.proj') -Items @(
            @{ Name = 'WI1_OrigRerunNoTests'; Mode = 'MODE_APPX_3D05_ORIG_RERUN_NO_TESTS' }
        )

        $run = Invoke-SliceInChildPowerShell -Harness $harness -TeHangTimeoutMinutes 1 -MaxConsecutiveAppxDeploymentFailures 2 -PidDir $pidDir

        $run.Finished | Should Be $true
        $run.ExitCode | Should Not Be 0

        $invocations = @(Get-Content -LiteralPath (Join-Path $harness.UploadDir 'WI1_OrigRerunNoTests\invocations.txt'))
        ($invocations -join ',') | Should Be 'original,rerun'
        Test-Path -LiteralPath (Join-Path $harness.UploadDir 'WI1_OrigRerunNoTests\te_rerun_multiple.wtl') | Should Be $false

        $failurePath = Join-Path $harness.UploadDir 'WI1_OrigRerunNoTests\AppxDeploymentFailure.txt'
        Test-Path -LiteralPath $failurePath | Should Be $true
        (Get-Content -LiteralPath $failurePath -Raw) | Should Match 'Post-recovery rerun exited without executing any test'
    }

    It 'does not write AppxDeploymentFailure.txt when a transient 0x80073D05 on the first rerun is followed by a successful test deployment' {
        $root = Join-Path $TestDrive 'e2e-appx-rerun-partial-recover'
        $pidDir = Join-Path $root 'pids'
        New-Item -ItemType Directory -Path $pidDir -Force | Out-Null
        $harness = New-FakeTestHarness -Root $root
        Write-WorkItemsProj -Path (Join-Path $harness.ProjDir 'items.proj') -Items @(
            @{ Name = 'WI1_RerunPartialRecover'; Mode = 'MODE_APPX_3D05_RERUN_PARTIAL_RECOVER' }
        )

        $run = Invoke-SliceInChildPowerShell -Harness $harness -TeHangTimeoutMinutes 1 -MaxConsecutiveAppxDeploymentFailures 2 -PidDir $pidDir

        $run.Finished | Should Be $true
        $run.ExitCode | Should Be 0
        Test-Path -LiteralPath (Join-Path $harness.UploadDir 'WI1_RerunPartialRecover\AppxDeploymentFailure.txt') | Should Be $false
        $invocations = @(Get-Content -LiteralPath (Join-Path $harness.UploadDir 'WI1_RerunPartialRecover\invocations.txt'))
        ($invocations -join ',') | Should Be 'original,rerun,loop9'

        [xml]$results = Get-Content -LiteralPath (Join-Path $harness.WorkDir 'testResults-WI1_RerunPartialRecover.xml') -Raw
        $results.assemblies.assembly.failed | Should Be '0'
        $results.assemblies.assembly.skipped | Should Be '2'
    }

    It 'skips package removal during recovery when manifest ownership cannot be confirmed against the harness payload' {
        $root = Join-Path $TestDrive 'e2e-appx-unowned-manifest'
        $pidDir = Join-Path $root 'pids'
        New-Item -ItemType Directory -Path $pidDir -Force | Out-Null
        $harness = New-FakeTestHarness -Root $root
        $recoveryArgsLog = Join-Path $root 'recovery-args.txt'
        @"
param([switch]`$RecoverAppx, [string]`$RecoverAppxPackageFamilyName = '')
if (`$RecoverAppx -or `$RecoverAppxPackageFamilyName)
{
    "RecoverAppx=`$RecoverAppx;Family=`$RecoverAppxPackageFamilyName" | Add-Content -LiteralPath '$recoveryArgsLog' -Encoding Ascii
}
Write-Host 'TestPass-EnsureMachineStateCore.ps1 (stub)'
"@ | Set-Content -LiteralPath (Join-Path $harness.PayloadDir 'TestPass-EnsureMachineStateCore.ps1') -Encoding Ascii

        Write-WorkItemsProj -Path (Join-Path $harness.ProjDir 'items.proj') -Items @(
            @{ Name = 'WI1_Unowned'; Mode = 'MODE_APPX_3D05_UNOWNED_MANIFEST' }
        )

        $run = Invoke-SliceInChildPowerShell -Harness $harness -TeHangTimeoutMinutes 1 -MaxConsecutiveAppxDeploymentFailures 2 -PidDir $pidDir

        $run.Finished | Should Be $true
        $run.ExitCode | Should Not Be 0
        Test-Path -LiteralPath $recoveryArgsLog | Should Be $true
        (Get-Content -LiteralPath $recoveryArgsLog -Raw).Trim() | Should Be 'RecoverAppx=True;Family='
        Test-Path -LiteralPath (Join-Path $harness.UploadDir 'WI1_Unowned\AppxDeploymentFailure.txt') | Should Be $true
    }
}
