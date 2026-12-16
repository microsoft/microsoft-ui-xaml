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
