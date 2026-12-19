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
    foreach ($fnName in @('Get-AppxPublisherId', 'Get-OwnedAppxPackageFamilies', 'Get-AppxDeploymentFailureInfo', 'Test-RunExecutedTests'))
    {
        $function = @($ast.FindAll({
            param($node)
            $node -is [Management.Automation.Language.FunctionDefinitionAst] -and $node.Name -eq $fnName
        }, $true))
        if ($function.Count -ne 1) { throw "$fnName was not found." }
        . ([scriptblock]::Create($function[0].Extent.Text))
    }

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

    It 'detects TAEF 0x80073CF6/0x80073D05 errors, excludes summary duplicates, and verifies exact PackageFamilyName against payload manifests' {
        $payloadDir = Join-Path $TestDrive 'owned-payload'
        $testDir = Join-Path $payloadDir 'Test'
        New-Item -ItemType Directory -Path $testDir -Force | Out-Null
        $manifestPath = Join-Path $testDir 'AppXManifest.xml'
        @'
<?xml version="1.0" encoding="utf-8"?>
<Package xmlns="http://schemas.microsoft.com/appx/manifest/foundation/windows10">
  <Identity Name="XamlTAEFTests" ProcessorArchitecture="x86" Publisher="CN=Microsoft Corporation, O=Microsoft Corporation, L=Redmond, S=Washington, C=US" Version="1.0.0.0" />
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

        $info = Get-AppxDeploymentFailureInfo -ConsoleLogPath $logPath -PayloadRoot $payloadDir
        $info | Should Not BeNullOrEmpty
        $info.Count | Should Be 2
        $info.ManifestPath | Should Be $manifestPath
        $info.PackageName | Should Be 'XamlTAEFTests'
        $info.PackageFamilyName | Should Be 'XamlTAEFTests_8wekyb3d8bbwe'
        $info.OwnershipVerified | Should Be $true
        $info.SampleError | Should Match '0x80073D05'
    }

    It 'marks ownership unverified and returns no PackageFamilyName when the manifest is outside the payload or missing' {
        $payloadDir = Join-Path $TestDrive 'payload-boundary'
        New-Item -ItemType Directory -Path $payloadDir -Force | Out-Null

        $outsideManifest = Join-Path $TestDrive 'ExternalAppXManifest.xml'
        @'
<?xml version="1.0" encoding="utf-8"?>
<Package xmlns="http://schemas.microsoft.com/appx/manifest/foundation/windows10">
  <Identity Name="UnrelatedSystemApp" ProcessorArchitecture="x86" Publisher="CN=Microsoft Corporation, O=Microsoft Corporation, L=Redmond, S=Washington, C=US" Version="1.0.0.0" />
</Package>
'@ | Set-Content -LiteralPath $outsideManifest -Encoding UTF8

        $outsideLog = Join-Path $TestDrive 'outside_manifest.log'
        "Error: TAEF: [HRESULT: 0x80073CF6] Failed to create the test host process for out of process test execution. (Package installation call failed for $outsideManifest. (Extended Error Code: 0x80073D05))" |
            Set-Content -LiteralPath $outsideLog -Encoding UTF8

        $outsideInfo = Get-AppxDeploymentFailureInfo -ConsoleLogPath $outsideLog -PayloadRoot $payloadDir
        $outsideInfo | Should Not BeNullOrEmpty
        $outsideInfo.Count | Should Be 1
        $outsideInfo.OwnershipVerified | Should Be $false
        $outsideInfo.PackageFamilyName | Should BeNullOrEmpty

        $missingLog = Join-Path $TestDrive 'missing_manifest.log'
        'Error: TAEF: [HRESULT: 0x80073CF6] Failed to create the test host process for out of process test execution. (Package installation call failed for C:\nonexistent\AppXManifest.xml. (Extended Error Code: 0x80073D05))' |
            Set-Content -LiteralPath $missingLog -Encoding UTF8

        $missingInfo = Get-AppxDeploymentFailureInfo -ConsoleLogPath $missingLog -PayloadRoot $payloadDir
        $missingInfo | Should Not BeNullOrEmpty
        $missingInfo.Count | Should Be 1
        $missingInfo.OwnershipVerified | Should Be $false
        $missingInfo.PackageFamilyName | Should BeNullOrEmpty
    }

    It 'Test-RunExecutedTests returns true only when at least one test actually passed or failed' {
        $blockedLog = Join-Path $TestDrive 'only_blocked.log'
        @(
            'StartGroup: FakeSuite::Test1'
            'EndGroup: FakeSuite::Test1 [Blocked]'
        ) | Set-Content -LiteralPath $blockedLog -Encoding UTF8
        (Test-RunExecutedTests -ConsoleLogPath $blockedLog -WttPath (Join-Path $TestDrive 'absent.wtl')) | Should Be $false

        $passedLog = Join-Path $TestDrive 'one_passed.log'
        @(
            'StartGroup: FakeSuite::Test1'
            'EndGroup: FakeSuite::Test1 [Passed]'
        ) | Set-Content -LiteralPath $passedLog -Encoding UTF8
        (Test-RunExecutedTests -ConsoleLogPath $passedLog -WttPath (Join-Path $TestDrive 'absent.wtl')) | Should Be $true
    }

    It 'preserves HashSet return type in Get-OwnedAppxPackageFamilies for 0 and 1 distinct families so Contains stays exact and case-insensitive' {
        $emptyPayload = Join-Path $TestDrive 'empty-payload'
        New-Item -ItemType Directory -Path $emptyPayload -Force | Out-Null
        $emptySet = Get-OwnedAppxPackageFamilies -PayloadRoot $emptyPayload
        ($emptySet -is [System.Collections.Generic.HashSet[string]]) | Should Be $true
        $emptySet.Count | Should Be 0

        $singlePayload = Join-Path $TestDrive 'single-family-payload'
        $singleTestDir = Join-Path $singlePayload 'Test'
        New-Item -ItemType Directory -Path $singleTestDir -Force | Out-Null
        @'
<?xml version="1.0" encoding="utf-8"?>
<Package xmlns="http://schemas.microsoft.com/appx/manifest/foundation/windows10">
  <Identity Name="XamlTAEFTests" ProcessorArchitecture="x86" Publisher="CN=Microsoft Corporation, O=Microsoft Corporation, L=Redmond, S=Washington, C=US" Version="1.0.0.0" />
</Package>
'@ | Set-Content -LiteralPath (Join-Path $singleTestDir 'AppXManifest.xml') -Encoding UTF8

        $singleSet = Get-OwnedAppxPackageFamilies -PayloadRoot $singlePayload
        ($singleSet -is [System.Collections.Generic.HashSet[string]]) | Should Be $true
        $singleSet.Count | Should Be 1
        $singleSet.Contains('xamltaeftests_8wekyb3d8bbwe') | Should Be $true
        $singleSet.Contains('Tests_8wekyb3d8bbwe') | Should Be $false
    }
}

Describe 'TestPass-EnsureMachineStateCore recovery helpers' {
    $coreScriptPath = Join-Path $PSScriptRoot 'TestPass-EnsureMachineStateCore.ps1'
    $tokens = $null
    $errors = $null
    $ast = [Management.Automation.Language.Parser]::ParseFile($coreScriptPath, [ref]$tokens, [ref]$errors)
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

    It 'contains no embedded UTF-8 BOM character inside the script body' {
        $raw = Get-Content -LiteralPath $coreScriptPath -Raw
        $raw.IndexOf([char]0xFEFF) | Should Be -1
    }

    It 'returns true when a killed process exits or its PID is recycled, and false when the same zombie PID stays present' {
        $t0 = [DateTime]::UtcNow.AddMinutes(-2)
        $t1 = [DateTime]::UtcNow
        $fakeProc = [pscustomobject]@{ Name = 'TE.ProcessHost'; Id = 5312; StartTime = $t0 }

        Mock Stop-Process { }
        Mock Get-Process { $null }
        (Stop-ProcessAndVerifyExit -Process $fakeProc -WaitTimeoutMilliseconds 200 -PollIntervalMilliseconds 20) | Should Be $true

        # Recycled PID with a different process name is treated as exited, not a zombie.
        Mock Get-Process { [pscustomobject]@{ Name = 'svchost'; Id = 5312; StartTime = $t1 } }
        (Stop-ProcessAndVerifyExit -Process $fakeProc -WaitTimeoutMilliseconds 200 -PollIntervalMilliseconds 20) | Should Be $true

        # Recycled PID with the same process name but a newer start time is treated as exited.
        Mock Get-Process { [pscustomobject]@{ Name = 'TE.ProcessHost'; Id = 5312; StartTime = $t1 } }
        (Stop-ProcessAndVerifyExit -Process $fakeProc -WaitTimeoutMilliseconds 200 -PollIntervalMilliseconds 20) | Should Be $true

        # Same PID, same Name, same StartTime remaining past deadline is reported as a zombie.
        Mock Get-Process { [pscustomobject]@{ Name = 'TE.ProcessHost'; Id = 5312; StartTime = $t0 } }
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

    It 'removes only the exact PackageFamilyName package and ApplicationData folder while ignoring other publishers and apps' {
        $packagesRoot = Join-Path $TestDrive 'LocalPackages'
        $orphanDir = Join-Path $packagesRoot 'XamlTAEFTests_8wekyb3d8bbwe'
        $otherPublisherDir = Join-Path $packagesRoot 'XamlTAEFTests_6f07fta6qpts2'
        $unrelatedDir = Join-Path $packagesRoot 'OtherApp_8wekyb3d8bbwe'
        New-Item -ItemType Directory -Path $orphanDir, $otherPublisherDir, $unrelatedDir -Force | Out-Null
        'stale' | Set-Content -LiteralPath (Join-Path $orphanDir 'lock.txt') -Encoding Ascii

        $script:installedPkgs = @(
            [pscustomobject]@{ PackageFullName = 'XamlTAEFTests_1.0.0.0_x86__8wekyb3d8bbwe'; PackageFamilyName = 'XamlTAEFTests_8wekyb3d8bbwe' },
            [pscustomobject]@{ PackageFullName = 'XamlTAEFTests_1.0.0.0_x86__6f07fta6qpts2'; PackageFamilyName = 'XamlTAEFTests_6f07fta6qpts2' }
        )
        Mock Get-AppxPackage { $script:installedPkgs }
        Mock Remove-AppxPackage { param($Package) $script:installedPkgs = @($script:installedPkgs | Where-Object { $_.PackageFullName -ne $Package }) }

        Remove-StaleAppxPackage -PackageFamilyName 'XamlTAEFTests_8wekyb3d8bbwe' -PackagesRoot $packagesRoot

        Assert-MockCalled Remove-AppxPackage -Times 1 -Exactly -ParameterFilter { $Package -eq 'XamlTAEFTests_1.0.0.0_x86__8wekyb3d8bbwe' }
        Test-Path -LiteralPath $orphanDir | Should Be $false
        Test-Path -LiteralPath $otherPublisherDir | Should Be $true
        Test-Path -LiteralPath $unrelatedDir | Should Be $true
    }

    It 'treats package-absent 0x80073CF1 as benign, throws on 0x80073D05 and enumeration errors, and rejects invalid family names' {
        $packagesRoot = Join-Path $TestDrive 'LocalPackagesErr'
        New-Item -ItemType Directory -Path $packagesRoot -Force | Out-Null

        $script:callCount = 0
        Mock Get-AppxPackage {
            $script:callCount++
            if ($script:callCount -eq 1) { return @([pscustomobject]@{ PackageFullName = 'XamlTAEFTests_1.0.0.0_x86__8wekyb3d8bbwe'; PackageFamilyName = 'XamlTAEFTests_8wekyb3d8bbwe' }) }
            return @()
        }
        Mock Remove-AppxPackage { throw 'Deployment failed with HRESULT: 0x80073CF1, Package was not found.' }
        { Remove-StaleAppxPackage -PackageFamilyName 'XamlTAEFTests_8wekyb3d8bbwe' -PackagesRoot $packagesRoot } | Should Not Throw

        Mock Get-AppxPackage { @([pscustomobject]@{ PackageFullName = 'XamlTAEFTests_1.0.0.0_x86__8wekyb3d8bbwe'; PackageFamilyName = 'XamlTAEFTests_8wekyb3d8bbwe' }) }
        Mock Remove-AppxPackage { throw 'Deployment failed with HRESULT: 0x80073CF6, Extended Error Code: 0x80073D05' }
        { Remove-StaleAppxPackage -PackageFamilyName 'XamlTAEFTests_8wekyb3d8bbwe' -PackagesRoot $packagesRoot } | Should Throw '0x80073D05'

        # Enumeration failure in PackagesRoot must fail recovery rather than being silently ignored.
        Mock Get-AppxPackage { @() }
        Mock Get-ChildItem { throw [UnauthorizedAccessException]::new('Access to Packages directory is denied.') }
        { Remove-StaleAppxPackage -PackageFamilyName 'XamlTAEFTests_8wekyb3d8bbwe' -PackagesRoot $packagesRoot } | Should Throw 'Access to Packages directory is denied'

        { Remove-StaleAppxPackage -PackageFamilyName 'XamlTAEFTests' -PackagesRoot $packagesRoot } | Should Throw 'Invalid AppX package family name'
        { Remove-StaleAppxPackage -PackageFamilyName '..\bad*name_8wekyb3d8bbwe' -PackagesRoot $packagesRoot } | Should Throw 'Invalid AppX package family name'
    }
}
