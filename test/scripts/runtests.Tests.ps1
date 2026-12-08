# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.

Set-StrictMode -Version 2.0
$ErrorActionPreference = 'Stop'

Describe 'Local and VM controls API test hosting' {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $compiler = @(& $vswhere -latest -products '*' -find 'MSBuild\**\Bin\Roslyn\csc.exe') |
        Select-Object -First 1
    if (-not $compiler) { throw 'The Visual Studio C# compiler is required for these runner tests.' }

    $stubPath = Join-Path $TestDrive 'FakeTaef.cs'
    $stubExe = Join-Path $TestDrive 'FakeTaef.exe'
    @'
using System;
using System.IO;

public static class FakeTaef
{
    private static int ReadSetting(string directory, string name, int fallback)
    {
        string path = Path.Combine(directory, name + ".txt");
        return File.Exists(path) ? int.Parse(File.ReadAllText(path)) : fallback;
    }

    private static string GetOption(string[] args, string prefix, string fallback)
    {
        foreach (string arg in args)
        {
            if (arg.StartsWith(prefix, StringComparison.OrdinalIgnoreCase)) { return arg.Substring(prefix.Length); }
        }
        return fallback;
    }

    public static int Main(string[] args)
    {
        string directory = AppDomain.CurrentDomain.BaseDirectory;
        File.AppendAllLines(Path.Combine(directory, "invocations.txt"), new[] { string.Join("|", args) });
        int matches = ReadSetting(directory, "matches", 1);
        if (Array.IndexOf(args, "/list") >= 0)
        {
            if (matches > 0) { Console.WriteLine("                SelectedTest"); }
            return ReadSetting(directory, "discovery-exitcode", 0);
        }
        string output = GetOption(args, "/outputFolder:", Environment.CurrentDirectory);
        Directory.CreateDirectory(output);
        string logFile = GetOption(args, "/logFile:", "te.wtl");
        File.WriteAllText(Path.Combine(output, logFile), directory);
        int exitCode = ReadSetting(directory, "exitcode", 0);
        int failed = ReadSetting(directory, "failed", exitCode == 0 ? 0 : matches);
        Console.WriteLine("Summary: Total={0}, Passed={1}, Failed={2}", matches, matches - failed, failed);
        return exitCode;
    }
}
'@ | Set-Content -LiteralPath $stubPath -Encoding UTF8
    & $compiler /nologo /target:exe "/out:$stubExe" $stubPath
    if ($LASTEXITCODE -ne 0) { throw 'Compiling the TAEF command recorder failed.' }

    BeforeEach {
        $payload = Join-Path $TestDrive ([Guid]::NewGuid().ToString() + ' payload with spaces')
        $appDirectory = Join-Path $payload 'Test\UnpackagedApps\MUXControlsTestApp'
        New-Item -ItemType Directory -Path $appDirectory -Force | Out-Null
        Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'runtests.ps1') -Destination $payload
        Copy-Item -LiteralPath $stubExe -Destination (Join-Path $payload 'te.exe')
        Copy-Item -LiteralPath $stubExe -Destination (Join-Path $appDirectory 'te.exe')
        $runner = Join-Path $payload 'runtests.ps1'
    }

    It 'runs controls API tests only in the app-local host and preserves selection and arguments' {
        $output = & $runner '*' -HostingMode None -SkipPackageUninstall -WaitForDebugger /p:Example=Value
        $LASTEXITCODE | Should Be 0
        $rootRuns = @(Get-Content -LiteralPath (Join-Path $payload 'invocations.txt'))
        $appRuns = @(Get-Content -LiteralPath (Join-Path $appDirectory 'invocations.txt'))
        $rootRuns.Count | Should Be 2
        $appRuns.Count | Should Be 2
        $rootRuns[1] | Should Not Match 'MUXControlsTestApp\.dll'
        $rootRuns[1] | Should Match 'Microsoft\.UI\.Xaml\.Tests\.\*\.dll'
        $rootRuns[1] | Should Match 'MUXControls\.Test\.dll'
        $rootRuns[1] | Should Match 'IXMPTestApp\.appx'
        $appRuns[1] | Should Match '^Test\\UnpackagedApps\\MUXControlsTestApp\\MUXControlsTestApp\.dll\|'
        $appRuns[1] | Should Not Match 'Microsoft\.UI\.Xaml\.Tests'
        foreach ($run in @($rootRuns[1], $appRuns[1]))
        {
            $run | Should Match "/select:"
            $run | Should Match '/p:WaitForDebugger'
            $run | Should Match '/p:Example=Value'
        }
        $rootLog = Join-Path $payload 'TestResults\payload-root\te.wtl'
        $appLog = Join-Path $payload 'TestResults\controls-api\te.wtl'
        (Get-Content -LiteralPath $rootLog -Raw) | Should Be ($payload + '\')
        (Get-Content -LiteralPath $appLog -Raw) | Should Be ($appDirectory + '\')
        @($output | Where-Object { $_ -match 'Summary: Total=1' }).Count | Should Be 2
    }

    It 'uses the same host split for discovery and combines both test lists' {
        $output = & $runner '*' -Stat -SkipPackageUninstall 6>&1
        $LASTEXITCODE | Should Be 0
        $rootRuns = @(Get-Content -LiteralPath (Join-Path $payload 'invocations.txt'))
        $appRuns = @(Get-Content -LiteralPath (Join-Path $appDirectory 'invocations.txt'))
        $rootRuns.Count | Should BeGreaterThan 0
        $appRuns.Count | Should Be $rootRuns.Count
        foreach ($run in $rootRuns)
        {
            $run | Should Match '\|/list\|'
            $run | Should Not Match 'MUXControlsTestApp\.dll'
        }
        foreach ($run in $appRuns)
        {
            $run | Should Match '^Test\\UnpackagedApps\\MUXControlsTestApp\\MUXControlsTestApp\.dll\|/list\|'
        }
        ($output -join "`n") | Should Match 'All tests \(should match above total\): 2'
    }

    It 'does not mask either host failure (root=<RootExit>, app=<AppExit>)' -TestCases @(
        @{ RootExit = 7; AppExit = 0; ExpectedExit = 7 },
        @{ RootExit = 0; AppExit = 9; ExpectedExit = 9 },
        @{ RootExit = 7; AppExit = 9; ExpectedExit = 7 }
    ) {
        param($RootExit, $AppExit, $ExpectedExit)
        Set-Content -LiteralPath (Join-Path $payload 'exitcode.txt') -Value $RootExit
        Set-Content -LiteralPath (Join-Path $appDirectory 'exitcode.txt') -Value $AppExit
        & $runner '*' -HostingMode None -SkipPackageUninstall
        $LASTEXITCODE | Should Be $ExpectedExit
        Test-Path -LiteralPath (Join-Path $appDirectory 'invocations.txt') | Should Be $true
    }

    It 'executes only matching hosts (root=<RootMatches>, app=<AppMatches>)' -TestCases @(
        @{ RootMatches = 1; AppMatches = 0 },
        @{ RootMatches = 0; AppMatches = 1 }
    ) {
        param($RootMatches, $AppMatches)
        Set-Content -LiteralPath (Join-Path $payload 'matches.txt') -Value $RootMatches
        Set-Content -LiteralPath (Join-Path $appDirectory 'matches.txt') -Value $AppMatches
        $output = & $runner '*' -HostingMode None -SkipPackageUninstall
        $LASTEXITCODE | Should Be 0
        $rootRuns = @(Get-Content -LiteralPath (Join-Path $payload 'invocations.txt'))
        $appRuns = @(Get-Content -LiteralPath (Join-Path $appDirectory 'invocations.txt'))
        @($rootRuns | Where-Object { $_ -notmatch '\|/list\|' }).Count | Should Be $RootMatches
        @($appRuns | Where-Object { $_ -notmatch '\|/list\|' }).Count | Should Be $AppMatches
        @($output | Where-Object { $_ -match 'Summary:' }).Count | Should Be 1
        ($output -join "`n") | Should Not Match 'Total=0'
    }

    It 'fails explicitly when neither host has a matching test' {
        Set-Content -LiteralPath (Join-Path $payload 'matches.txt') -Value 0
        Set-Content -LiteralPath (Join-Path $appDirectory 'matches.txt') -Value 0
        $output = & $runner '*' -HostingMode None -SkipPackageUninstall 3>$null
        $LASTEXITCODE | Should Be 1
        ($output -join "`n") | Should Not Match 'Summary:'
    }

    It 'keeps user-selected output folders and absolute log files distinct between hosts' {
        $outputRoot = Join-Path $payload 'custom output'
        $logFile = Join-Path $payload 'custom.wtl'
        & $runner '*' -HostingMode None -SkipPackageUninstall "/outputFolder:$outputRoot" "/logFile:$logFile"
        $LASTEXITCODE | Should Be 0
        Test-Path -LiteralPath (Join-Path $outputRoot 'payload-root\discovery') | Should Be $true
        Test-Path -LiteralPath (Join-Path $outputRoot 'controls-api\discovery') | Should Be $true
        (Get-Content -LiteralPath (Join-Path $payload 'custom.payload-root.wtl') -Raw) | Should Be ($payload + '\')
        (Get-Content -LiteralPath (Join-Path $payload 'custom.controls-api.wtl') -Raw) | Should Be ($appDirectory + '\')
    }

    It 'propagates failure to the PowerShell process used by the VM wrapper (root=<RootExit>, app=<AppExit>, matches=<MatchCount>)' -TestCases @(
        @{ RootExit = 7; AppExit = 0; MatchCount = 1; ExpectedExit = 7 },
        @{ RootExit = 0; AppExit = 9; MatchCount = 1; ExpectedExit = 9 },
        @{ RootExit = 0; AppExit = 0; MatchCount = 0; ExpectedExit = 1 }
    ) {
        param($RootExit, $AppExit, $MatchCount, $ExpectedExit)
        Set-Content -LiteralPath (Join-Path $payload 'exitcode.txt') -Value $RootExit
        Set-Content -LiteralPath (Join-Path $appDirectory 'exitcode.txt') -Value $AppExit
        Set-Content -LiteralPath (Join-Path $payload 'matches.txt') -Value $MatchCount
        Set-Content -LiteralPath (Join-Path $appDirectory 'matches.txt') -Value $MatchCount
        & "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" -NonInteractive -NoProfile -ExecutionPolicy Bypass -File $runner '*' -HostingMode None -SkipPackageUninstall
        $LASTEXITCODE | Should Be $ExpectedExit
    }
}

Describe 'VM runner summary aggregation' {
    $tokens = $null
    $errors = $null
    $repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
    $ast = [Management.Automation.Language.Parser]::ParseFile(
        (Join-Path $repo 'tools\run-tests-on-vm.ps1'), [ref]$tokens, [ref]$errors)
    if ($errors.Count -gt 0) { throw 'The VM runner does not parse.' }
    $function = @($ast.FindAll({
        param($node)
        $node -is [Management.Automation.Language.FunctionDefinitionAst] -and $node.Name -eq 'Get-TaefSummaryExitCode'
    }, $true))
    if ($function.Count -ne 1) { throw 'The actual remote summary validator was not found.' }
    . ([scriptblock]::Create($function[0].Extent.Text))

    It 'validates every host summary: <Case>' -TestCases @(
        @{ Case = 'both passing'; Lines = @('Summary: Total=3, Passed=3, Failed=0', 'Summary: Total=2, Passed=2, Failed=0'); Expected = 0 },
        @{ Case = 'earlier host failed'; Lines = @('Summary: Total=3, Passed=2, Failed=1', 'Summary: Total=2, Passed=2, Failed=0'); Expected = 1 },
        @{ Case = 'later host failed'; Lines = @('Summary: Total=3, Passed=3, Failed=0', 'Summary: Total=2, Passed=1, Failed=1'); Expected = 1 },
        @{ Case = 'trailing empty host'; Lines = @('Summary: Total=3, Passed=3, Failed=0', 'Summary: Total=0, Passed=0, Failed=0'); Expected = 0 },
        @{ Case = 'no tests'; Lines = @('Summary: Total=0, Passed=0, Failed=0'); Expected = 1 },
        @{ Case = 'missing summary'; Lines = @('No tests found.'); Expected = 1 },
        @{ Case = 'malformed summary'; Lines = @('Summary: Total=2, Passed=2'); Expected = 1 }
    ) {
        param($Lines, $Expected)
        (Get-TaefSummaryExitCode -LogLines $Lines 3>$null) | Should Be $Expected
    }
}
