# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.

Set-StrictMode -Version 2.0
$ErrorActionPreference = 'Stop'

Describe 'Controls API test host resource root' {
    $tokens = $null
    $errors = $null
    $ast = [Management.Automation.Language.Parser]::ParseFile(
        (Join-Path $PSScriptRoot 'RunHelixWorkItem.ps1'), [ref]$tokens, [ref]$errors)
    if ($errors.Count -gt 0) { throw 'The work-item runner does not parse.' }
    $function = @($ast.FindAll({
        param($node)
        $node -is [Management.Automation.Language.FunctionDefinitionAst] -and $node.Name -eq 'Get-TaefExecutable'
    }, $true))
    if ($function.Count -ne 1) { throw 'The actual TAEF executable resolver was not found.' }
    . ([scriptblock]::Create($function[0].Extent.Text))

    It 'uses the app-local launcher for the controls API module' {
        $root = Join-Path $TestDrive 'payload with spaces'
        $directory = Join-Path $root 'Test\UnpackagedApps\MUXControlsTestApp'
        New-Item -ItemType Directory -Path $directory -Force | Out-Null
        $executable = Join-Path $directory 'te.exe'
        New-Item -ItemType File -Path $executable | Out-Null
        $module = 'Test\UnpackagedApps\MUXControlsTestApp\MUXControlsTestApp.dll'
        (Get-TaefExecutable -TestBinaries $module -PayloadRoot $root) | Should Be $executable
        (Get-TaefExecutable -TestBinaries ('"' + (Join-Path $root $module) + '"') -PayloadRoot $root) |
            Should Be $executable
    }

    It 'does not fall back to the wrong resource root when the app-local launcher is absent' {
        { Get-TaefExecutable -TestBinaries 'Test\UnpackagedApps\MUXControlsTestApp\MUXControlsTestApp.dll' -PayloadRoot $TestDrive } |
            Should Throw 'local TAEF executable is missing'
    }

    It 'preserves the existing launcher for other test suites' {
        (Get-TaefExecutable -TestBinaries 'Test\MUXControls.Test.dll' -PayloadRoot $TestDrive) | Should Be 'te.exe'
    }

    It 'preserves ordinary multi-module lists: <Binaries>' -TestCases @(
        @{ Binaries = 'Test\NativeTests.dll Test\MUXControls.Test.dll' },
        @{ Binaries = '"Test\Native Tests.dll" "Test\MUXControls.Test.dll"' }
    ) {
        param($Binaries)
        (Get-TaefExecutable -TestBinaries $Binaries -PayloadRoot $TestDrive) | Should Be 'te.exe'
    }

    It 'rejects mixed controls API module lists explicitly: <Binaries>' -TestCases @(
        @{ Binaries = 'Test\NativeTests.dll Test\UnpackagedApps\MUXControlsTestApp\MUXControlsTestApp.dll' },
        @{ Binaries = 'Test\UnpackagedApps\MUXControlsTestApp\MUXControlsTestApp.dll Test\NativeTests.dll' },
        @{ Binaries = '"Test\Native Tests.dll" "Test\Controls App\MUXControlsTestApp.dll"' },
        @{ Binaries = '"Test\Controls App\MUXControlsTestApp.dll" "Test\Native Tests.dll"' }
    ) {
        param($Binaries)
        { Get-TaefExecutable -TestBinaries $Binaries -PayloadRoot $TestDrive } | Should Throw 'must run separately'
    }

    It 'rejects malformed quotes instead of treating them as part of a path' {
        { Get-TaefExecutable -TestBinaries '"Test\Native Tests.dll' -PayloadRoot $TestDrive } |
            Should Throw 'Invalid test binary list'
    }

    It 'rejects an empty test selection before launching TAEF without a module' {
        { Get-TaefExecutable -TestBinaries '' -PayloadRoot $TestDrive } | Should Throw 'No test binaries were specified'
    }
}

Describe 'AppX 0x80073D05 deployment failure detection' {
    $tokens = $null
    $errors = $null
    $ast = [Management.Automation.Language.Parser]::ParseFile(
        (Join-Path $PSScriptRoot 'RunHelixWorkItem.ps1'), [ref]$tokens, [ref]$errors)
    if ($errors.Count -gt 0) { throw 'The work-item runner does not parse.' }
    $function = @($ast.FindAll({
        param($node)
        $node -is [Management.Automation.Language.FunctionDefinitionAst] -and $node.Name -eq 'Get-AppxDeploymentFailureInfo'
    }, $true))
    if ($function.Count -ne 1) { throw 'Get-AppxDeploymentFailureInfo was not found.' }
    . ([scriptblock]::Create($function[0].Extent.Text))

    It 'returns null when the console log has no AppX 0x80073D05 host creation failure' {
        $logPath = Join-Path $TestDrive 'healthy.log'
        @(
            'StartGroup: FakeSuite::TestA'
            'Note: documentation mentions error 0x80073D05 in a comment'
            'Note: package installer returned 0x80073CF6 wrapping 0x80073D05'
            'Error: Package installation ErrorText = Deployment failed with HRESULT 0x80073CF6 (Extended Error Code: 0x80073D05)'
            'EndGroup: FakeSuite::TestA [Passed]'
        ) | Set-Content -LiteralPath $logPath -Encoding UTF8

        (Get-AppxDeploymentFailureInfo -ConsoleLogPath $logPath) | Should BeNullOrEmpty
    }

    It 'distinguishes a loop error followed by successful deployments from a persistent failure' {
        $errLine = 'Error: TAEF: [HRESULT: 0x80073CF6] Failed to create the test host process for out of process test execution. (Package installation call failed for C:\fake\AppXManifest.xml. (Extended Error Code: 0x80073D05))'

        $recoveredLog = Join-Path $TestDrive 'loop_recovered.log'
        @(
            $errLine
            'StartGroup: FakeSuite::FlakyTest'
            'EndGroup: FakeSuite::FlakyTest [Blocked]'
            'StartGroup: FakeSuite::FlakyTest'
            'EndGroup: FakeSuite::FlakyTest [Passed]'
            'StartGroup: FakeSuite::FlakyTest'
            'EndGroup: FakeSuite::FlakyTest [Passed]'
            'Summary of Errors Outside of Tests:'
            "    $errLine"
        ) | Set-Content -LiteralPath $recoveredLog -Encoding UTF8

        $recoveredInfo = Get-AppxDeploymentFailureInfo -ConsoleLogPath $recoveredLog
        $recoveredInfo | Should Not BeNullOrEmpty
        $recoveredInfo.Count | Should Be 1
        $recoveredInfo.DeploymentsAfterLastError | Should Be 2
        $recoveredInfo.RecoveredLaterInRun | Should Be $true

        $persistentLog = Join-Path $TestDrive 'loop_persistent.log'
        @(
            'StartGroup: FakeSuite::FlakyTest'
            'EndGroup: FakeSuite::FlakyTest [Passed]'
            $errLine
            'StartGroup: FakeSuite::FlakyTest'
            'EndGroup: FakeSuite::FlakyTest [Blocked]'
        ) | Set-Content -LiteralPath $persistentLog -Encoding UTF8

        $persistentInfo = Get-AppxDeploymentFailureInfo -ConsoleLogPath $persistentLog
        $persistentInfo | Should Not BeNullOrEmpty
        $persistentInfo.Count | Should Be 1
        $persistentInfo.DeploymentsAfterLastError | Should Be 0
        $persistentInfo.RecoveredLaterInRun | Should Be $false
    }

    It 'detects TAEF 0x80073CF6/0x80073D05 errors, excludes summary duplicates, and reads manifest package name' {
        $manifestPath = Join-Path $TestDrive 'AppXManifest.xml'
        @'
<?xml version="1.0" encoding="utf-8"?>
<Package xmlns="http://schemas.microsoft.com/appx/manifest/foundation/windows10">
  <Identity Name="CustomTestPackage" ProcessorArchitecture="x86" Publisher="CN=Test" Version="1.0.0.0" />
</Package>
'@ | Set-Content -LiteralPath $manifestPath -Encoding UTF8

        $errLine = "Error: TAEF: [HRESULT: 0x80073CF6] Failed to create the test host process for out of process test execution. (Package installation call failed for $manifestPath. (Activity ID: {11111111-1111-1111-1111-111111111111}; Error Text: `"An internal error occurred with error 0x80073D05.`"; Extended Error Code: 0x80073D05))"
        $logPath = Join-Path $TestDrive 'appx_fail.log'
        @(
            $errLine
            'StartGroup: FakeSuite::Test1'
            'EndGroup: FakeSuite::Test1 [Blocked]'
            $errLine
            'StartGroup: FakeSuite::Test2'
            'EndGroup: FakeSuite::Test2 [Blocked]'
            'Summary of Errors Outside of Tests:'
            "    $errLine"
            "    $errLine"
        ) | Set-Content -LiteralPath $logPath -Encoding UTF8

        $info = Get-AppxDeploymentFailureInfo -ConsoleLogPath $logPath
        $info | Should Not BeNullOrEmpty
        $info.Count | Should Be 2
        $info.ManifestPath | Should Be $manifestPath
        $info.PackageName | Should Be 'CustomTestPackage'
        $info.SampleError | Should Match '0x80073D05'
    }

    It 'falls back to XamlTAEFTests when the referenced manifest path does not exist' {
        $logPath = Join-Path $TestDrive 'missing_manifest.log'
        'Error: TAEF: [HRESULT: 0x80073CF6] Failed to create the test host process for out of process test execution. (Package installation call failed for C:\nonexistent\AppXManifest.xml. (Extended Error Code: 0x80073D05))' |
            Set-Content -LiteralPath $logPath -Encoding UTF8

        $info = Get-AppxDeploymentFailureInfo -ConsoleLogPath $logPath
        $info | Should Not BeNullOrEmpty
        $info.Count | Should Be 1
        $info.PackageName | Should Be 'XamlTAEFTests'
    }
}

Describe 'TestPass-EnsureMachineStateCore recovery helpers' {
    $tokens = $null
    $errors = $null
    $ast = [Management.Automation.Language.Parser]::ParseFile(
        (Join-Path $PSScriptRoot 'TestPass-EnsureMachineStateCore.ps1'), [ref]$tokens, [ref]$errors)
    if ($errors.Count -gt 0) { throw 'TestPass-EnsureMachineStateCore.ps1 does not parse.' }
    foreach ($fnName in @('Stop-ProcessAndVerifyExit', 'Invoke-BoundedLogman', 'Stop-OrphanedTaefEtwTraces', 'Remove-StaleAppxPackage'))
    {
        $fn = @($ast.FindAll({
            param($node)
            $node -is [Management.Automation.Language.FunctionDefinitionAst] -and $node.Name -eq $fnName
        }, $true))
        if ($fn.Count -ne 1) { throw "$fnName was not found in TestPass-EnsureMachineStateCore.ps1." }
        . ([scriptblock]::Create($fn[0].Extent.Text))
    }

    It 'returns true when a killed process exits and false when a zombie PID stays present' {
        $fakeProc = [pscustomobject]@{ Name = 'TE.ProcessHost'; Id = 5312 }

        Mock Stop-Process { }
        Mock Get-Process { $null }
        (Stop-ProcessAndVerifyExit -Process $fakeProc -WaitTimeoutMilliseconds 200 -PollIntervalMilliseconds 20) | Should Be $true

        Mock Get-Process { $fakeProc }
        (Stop-ProcessAndVerifyExit -Process $fakeProc -WaitTimeoutMilliseconds 120 -PollIntervalMilliseconds 20) | Should Be $false
    }

    It 'stops orphaned TAEF ETW traces only when query reports them active' {
        $callsFile = Join-Path $TestDrive 'logman-calls.txt'
        $fakeLogman = Join-Path $TestDrive 'fake-logman.cmd'
        @"
@echo off
echo %*>> "$callsFile"
if /i "%~1"=="query" (
    if /i "%~2"=="ActiveTrace" exit /b 0
    exit /b 1
)
exit /b 0
"@ | Set-Content -LiteralPath $fakeLogman -Encoding Ascii

        Stop-OrphanedTaefEtwTraces -TraceNames @('MissingTrace', 'ActiveTrace') -LogmanPath $fakeLogman

        $calls = @(Get-Content -LiteralPath $callsFile)
        ($calls -join "`n") | Should Match 'query "MissingTrace" -ets'
        ($calls -join "`n") | Should Not Match 'stop "MissingTrace" -ets'
        ($calls -join "`n") | Should Match 'query "ActiveTrace" -ets'
        ($calls -join "`n") | Should Match 'stop "ActiveTrace" -ets'
    }

    It 'bounds a non-returning logman stop call, warns on timeout, and continues without hanging' {
        $callsFile = Join-Path $TestDrive 'logman-hang-calls.txt'
        $pingExe = Join-Path ([Environment]::GetFolderPath('System')) 'PING.EXE'
        $fakeLogman = Join-Path $TestDrive 'fake-logman-hang.cmd'
        @"
@echo off
echo %*>> "$callsFile"
if /i "%~1"=="query" exit /b 0
if /i "%~1"=="stop" "$pingExe" -n 60 127.0.0.1 >nul
exit /b 0
"@ | Set-Content -LiteralPath $fakeLogman -Encoding Ascii

        $script:loggedMessages = @()
        Mock Write-Host { param($Object) $script:loggedMessages += "$Object" }

        $sw = [System.Diagnostics.Stopwatch]::StartNew()
        Stop-OrphanedTaefEtwTraces -TraceNames @('HungTrace') -LogmanPath $fakeLogman -TimeoutSeconds 1
        $sw.Stop()

        ($sw.Elapsed.TotalSeconds -lt 15) | Should Be $true
        ($script:loggedMessages -join "`n") | Should Match "Warning: Timed out after 1 second\(s\) stopping orphaned TAEF ETW trace 'HungTrace'"
        $calls = @(Get-Content -LiteralPath $callsFile)
        ($calls -join "`n") | Should Match 'query "HungTrace" -ets'
        ($calls -join "`n") | Should Match 'stop "HungTrace" -ets'
    }

    It 'removes stale AppX packages and orphaned ApplicationData folders while ignoring unrelated packages' {
        $packagesRoot = Join-Path $TestDrive 'LocalPackages'
        $orphanDir = Join-Path $packagesRoot 'XamlTAEFTests_8wekyb3d8bbwe'
        $unrelatedDir = Join-Path $packagesRoot 'OtherApp_8wekyb3d8bbwe'
        New-Item -ItemType Directory -Path $orphanDir, $unrelatedDir -Force | Out-Null
        'stale' | Set-Content -LiteralPath (Join-Path $orphanDir 'lock.txt') -Encoding Ascii

        $script:installedPkgs = @([pscustomobject]@{ PackageFullName = 'XamlTAEFTests_1.0.0.0_x86__8wekyb3d8bbwe' })
        Mock Get-AppxPackage { $script:installedPkgs }
        Mock Remove-AppxPackage { $script:installedPkgs = @() }

        Remove-StaleAppxPackage -PackageName 'XamlTAEFTests' -PackagesRoot $packagesRoot

        Assert-MockCalled Remove-AppxPackage -Times 1 -Exactly
        Test-Path -LiteralPath $orphanDir | Should Be $false
        Test-Path -LiteralPath $unrelatedDir | Should Be $true
    }

    It 'treats package-absent 0x80073CF1 as benign but throws on 0x80073D05 removal errors' {
        $packagesRoot = Join-Path $TestDrive 'LocalPackagesErr'
        New-Item -ItemType Directory -Path $packagesRoot -Force | Out-Null

        $script:callCount = 0
        Mock Get-AppxPackage {
            $script:callCount++
            if ($script:callCount -eq 1) { return @([pscustomobject]@{ PackageFullName = 'XamlTAEFTests_1.0.0.0_x86__8wekyb3d8bbwe' }) }
            return @()
        }
        Mock Remove-AppxPackage { throw 'Deployment failed with HRESULT: 0x80073CF1, Package was not found.' }
        { Remove-StaleAppxPackage -PackageName 'XamlTAEFTests' -PackagesRoot $packagesRoot } | Should Not Throw

        Mock Get-AppxPackage { @([pscustomobject]@{ PackageFullName = 'XamlTAEFTests_1.0.0.0_x86__8wekyb3d8bbwe' }) }
        Mock Remove-AppxPackage { throw 'Deployment failed with HRESULT: 0x80073CF6, Extended Error Code: 0x80073D05' }
        { Remove-StaleAppxPackage -PackageName 'XamlTAEFTests' -PackagesRoot $packagesRoot } | Should Throw '0x80073D05'

        { Remove-StaleAppxPackage -PackageName '..\bad*name' -PackagesRoot $packagesRoot } | Should Throw 'Invalid AppX package name'
    }
}
