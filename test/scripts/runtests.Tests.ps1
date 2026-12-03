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
    public static int Main(string[] args)
    {
        string directory = AppDomain.CurrentDomain.BaseDirectory;
        File.AppendAllLines(Path.Combine(directory, "invocations.txt"), new[] { string.Join("|", args) });
        if (Array.IndexOf(args, "/list") >= 0)
        {
            Console.WriteLine("                SelectedTest");
        }
        string exitCode = Path.Combine(directory, "exitcode.txt");
        return File.Exists(exitCode) ? int.Parse(File.ReadAllText(exitCode)) : 0;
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
        & $runner 'SplitButtonTests.*' -HostingMode None -SkipPackageUninstall -WaitForDebugger /p:Example=Value
        $LASTEXITCODE | Should Be 0
        $rootRuns = @(Get-Content -LiteralPath (Join-Path $payload 'invocations.txt'))
        $appRuns = @(Get-Content -LiteralPath (Join-Path $appDirectory 'invocations.txt'))
        $rootRuns.Count | Should Be 1
        $appRuns.Count | Should Be 1
        $rootRuns[0] | Should Not Match 'MUXControlsTestApp\.dll'
        $rootRuns[0] | Should Match 'Microsoft\.UI\.Xaml\.Tests\.\*\.dll'
        $rootRuns[0] | Should Match 'MUXControls\.Test\.dll'
        $rootRuns[0] | Should Match 'IXMPTestApp\.appx'
        $appRuns[0] | Should Match '^Test\\UnpackagedApps\\MUXControlsTestApp\\MUXControlsTestApp\.dll\|'
        $appRuns[0] | Should Not Match 'Microsoft\.UI\.Xaml\.Tests'
        foreach ($run in @($rootRuns[0], $appRuns[0]))
        {
            $run | Should Match "SplitButtonTests\.\*"
            $run | Should Match '/p:WaitForDebugger'
            $run | Should Match '/p:Example=Value'
        }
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
}
