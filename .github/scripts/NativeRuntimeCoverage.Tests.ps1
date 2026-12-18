# Copyright (c) Microsoft Corporation. Licensed under the MIT License.
BeforeAll {
    . (Join-Path $PSScriptRoot 'native-runtime-coverage.ps1')
    $script:fixtureRoot = Join-Path $PSScriptRoot ("..\..\BuildOutput\Coverage\RuntimeCollectionTests\" + [guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Force $script:fixtureRoot | Out-Null
}

AfterAll {
    Remove-Item $script:fixtureRoot -Recurse -Force
}

Describe 'Real runtime selection and completion contracts' {
    It 'keeps smoke or arbitrary DLLs out of the explicit runtime module set' {
        { Assert-WinUIRuntimeModules @() } | Should -Throw
        { Assert-WinUIRuntimeModules @('Microsoft.ui.xaml.dll','Microsoft.ui.xaml.dll') } | Should -Throw
        { Assert-WinUIRuntimeModules @('Microsoft.ui.xaml.dll','MICROSOFT.UI.XAML.DLL') } | Should -Throw
        { Assert-WinUIRuntimeModules @('Microsoft.UI.Xaml.Tests.Isolated.Associative.dll') } | Should -Throw
        { Assert-WinUIRuntimeModules @('Microsoft.ui.xaml.dll','Microsoft.UI.Xaml.Controls.dll','Microsoft.UI.Xaml.Controls.Tabular.dll') } | Should -Not -Throw
    }

    It 'accepts comma-separated stems or DLL aliases and emits only canonical stems' {
        $stems = ConvertTo-WinUIRuntimeModules @('Microsoft.ui.xaml,Microsoft.UI.Xaml.Controls.dll,Microsoft.UI.Xaml.Controls.Tabular')
        $stems.Count | Should -Be 3
        $stems[0] | Should -BeExactly 'Microsoft.ui.xaml'
        $stems[1] | Should -BeExactly 'Microsoft.UI.Xaml.Controls'
        $stems[2] | Should -BeExactly 'Microsoft.UI.Xaml.Controls.Tabular'
        { ConvertTo-WinUIRuntimeModules @('Microsoft.ui.xaml,Microsoft.UI.Xaml.DLL') } | Should -Throw
    }

    It 'hashes the shared harness and normalized policy, independent of candidate source or module aliases/order' {
        $first = Get-WinUIRuntimePolicyHash @('Microsoft.ui.xaml','Microsoft.UI.Xaml.Controls')
        $second = Get-WinUIRuntimePolicyHash @('MICROSOFT.UI.XAML.CONTROLS.dll,Microsoft.ui.xaml.dll')
        $first | Should -Match '^[a-f0-9]{64}$'
        $second | Should -BeExactly $first
        (Get-WinUIRuntimePolicyHash @('Microsoft.ui.xaml') -TestFilter "@Name='*Tests*'") | Should -Not -Be $first
    }

    It 'uses the actual OS build and disjoint hosting queries for the same selected suite' {
        $none = Get-WinUIRuntimeQuery -OSBuild 26100 -HostingMode None
        $none | Should -Match 'MinOSVer<=26100'
        $none | Should -Match 'MaxOSVer>=26100'
        $none | Should -Match ([regex]::Escape("NOT(@Hosting:Mode=*)"))
        $none | Should -Match ([regex]::Escape("@Classification='Integration'"))
        $wpf = Get-WinUIRuntimeQuery -OSBuild 26100 -HostingMode WPF -TestFilter "@Name='*.TitleBarTests.*'"
        $wpf | Should -Match ([regex]::Escape("@Hosting:Mode='WPF'"))
        $wpf | Should -Not -Match ([regex]::Escape('NOT(@Hosting:Mode=*)'))
        $wpf | Should -Match ([regex]::Escape("@Name='*.TitleBarTests.*'"))
        { Get-WinUIRuntimeQuery -OSBuild 26100 -HostingMode Invalid } | Should -Throw
    }

    It 'counts discovered real method names rather than classes or setup methods' {
        $names = @(Get-WinUITaefNames @('        module.dll','            TestClass',
            '                Namespace::Class::One','                Namespace::Class::Two'))
        $names.Count | Should -Be 2
        $names[1] | Should -Be 'Namespace::Class::Two'
    }

    It 'quotes argument values without using a command shell' {
        $command = ConvertTo-WinUICommandLine @('Test\file with spaces.dll',"/select:@Name='*Tests*' AND @Hosting:Mode='UAP'")
        $command | Should -Be '"Test\file with spaces.dll" "/select:@Name=''*Tests*'' AND @Hosting:Mode=''UAP''"'
    }

    It 'keeps TAEF discovery switches outside quotes so listing and the full suite selection are honored' {
        $query = Get-WinUIRuntimeQuery -OSBuild 26100 -HostingMode WPF
        $command = ConvertTo-WinUITaefCommandLine @('Test\file with spaces.dll','/list','/unicodeOutput:false',
            "/select:$query",'/p:HostingMode=WPF')
        $command | Should -Be ('"Test\file with spaces.dll" /list /unicodeOutput:false /select:"' +
            $query + '" /p:HostingMode=WPF')
    }

    It 'quotes only TAEF option values containing whitespace and leaves hosting and timeout options intact' {
        $command = ConvertTo-WinUITaefCommandLine @('Test\MUXControls.Test.dll','/enablewttlogging',
            '/outputFolder:D:\coverage results\head','/testtimeout:00:30:00','/p:DisableErrorHandling',
            '/p:HostingMode=UAP')
        $command | Should -Be ('"Test\MUXControls.Test.dll" /enablewttlogging ' +
            '/outputFolder:"D:\coverage results\head" /testtimeout:00:30:00 /p:DisableErrorHandling /p:HostingMode=UAP')
        { ConvertTo-WinUITaefCommandLine @('/select:"already quoted"') } | Should -Throw
    }

    It 'rejects the actual failed discovery warnings even when a launcher reports success' {
        $actualWarnings = @(
            'Warning: TAEF: The test file "/list" does not exist.',
            'Warning: TAEF: No test files were found that matched the pattern "/select:@Classification=''Integration''".'
        )
        foreach ($warning in $actualWarnings) {
            { Get-WinUITaefNames @($warning,'                Namespace::Class::Method') } |
                Should -Throw '*switches interpreted as test files*'
        }
    }

    It 'rejects executed test output during discovery rather than crediting it as a valid list' {
        { Get-WinUITaefNames @('StartGroup: Microsoft::UI::Xaml::Tests::Activation::ActivationTests::VerifyCanActivateTypes',
            '                Namespace::Class::Method') } | Should -Throw '*execution output*'
        { Get-WinUITaefNames @('Summary: Total=1, Passed=1, Failed=0, Blocked=0, Not Run=0, Skipped=0') } |
            Should -Throw '*execution output*'
    }

    It 'allows an empty disjoint hosting group without treating it as successful full-suite completion' {
        @(Get-WinUITaefNames @('Test Authoring and Execution Framework v10.100k for x86',
            'No tests matched the selection criteria.')).Count | Should -Be 0
        { Get-WinUITaefSummary -Expected 0 -Text 'No tests matched the selection criteria.' } | Should -Throw
    }

    It 'preserves genuine failed and blocked results instead of synthesizing passes' {
        $summary = Get-WinUITaefSummary -Expected 3 -Text 'Summary: Total=3, Passed=1, Failed=1, Blocked=1, Not Run=0, Skipped=0'
        $summary.total | Should -Be 3
        $summary.passed | Should -Be 1
        $summary.failed | Should -Be 1
        $summary.blocked | Should -Be 1
    }

    It 'rejects zero, partial, missing and contradictory completion summaries' {
        { Get-WinUITaefSummary -Expected 0 -Text 'Summary: Total=0, Passed=0, Failed=0, Blocked=0, Not Run=0, Skipped=0' } | Should -Throw
        { Get-WinUITaefSummary -Expected 2 -Text 'Summary: Total=1, Passed=1, Failed=0, Blocked=0, Not Run=0, Skipped=0' } | Should -Throw
        { Get-WinUITaefSummary -Expected 1 -Text 'host crashed before completion' } | Should -Throw
        { Get-WinUITaefSummary -Expected 1 -Text 'Summary: Total=1, Passed=1, Failed=1, Blocked=0, Not Run=0, Skipped=0' } | Should -Throw
    }

    It 'refuses a shared/local machine before attempting setup or a build' {
        Mock Assert-WinUIRuntimeHost { throw 'Hosted-only preflight rejected this host.' }
        $output = Join-Path $script:fixtureRoot 'refused'
        { Invoke-WinUIRuntimeCoverage -RepoRoot (Join-Path $PSScriptRoot '..\..') -OutputDir $output } |
            Should -Throw '*Runtime coverage unavailable*'
        $result = Get-Content (Join-Path $output 'result.json') -Raw | ConvertFrom-Json
        $result.schema | Should -Be 2
        $result.scope | Should -Be 'runtime'
        $result.flavor | Should -Be 'x86chk'
        $result.policyHash | Should -Match '^[a-f0-9]{64}$'
        $result.modules[0] | Should -BeExactly 'Microsoft.ui.xaml'
        $result.attempt | Should -BeOfType ([string])
        $result.base | Should -BeOfType ([string])
        $result.head | Should -BeOfType ([string])
        $result.pr | Should -BeOfType ([string])
        $result.run | Should -BeOfType ([string])
        $result.status | Should -Be 'unavailable'
        $result.tests | Should -Be 0
        $result.errors[0] | Should -Be 'Hosted-only preflight rejected this host.'
        Test-Path (Join-Path $output 'build.log') | Should -BeFalse
    }
}

Describe 'Hosted Windows SDK prerequisite acquisition' {
    BeforeEach {
        $script:sdkRoot = Join-Path $script:fixtureRoot ('kits-' + [guid]::NewGuid().ToString('N'))
        $script:sdkOutput = Join-Path $script:fixtureRoot ('sdk-output-' + [guid]::NewGuid().ToString('N'))
        $script:sdkManifest = Join-Path $script:sdkRoot 'ExtensionSDKs\Microsoft.UniversalCRT.Debug\10.0.22621.0\SDKManifest.xml'
        $script:omitSdkManifest = $false
        $script:sdkExitCode = 0
        $script:sdkArguments = ''
        New-Item -ItemType Directory -Force $script:sdkOutput | Out-Null
        Mock Assert-WinUIRuntimeHost {}
        Mock Invoke-WebRequest {
            param($Uri,$OutFile)
            'SDK bootstrapper test fixture; never executed' | Set-Content $OutFile
        }
        Mock Get-AuthenticodeSignature {
            [pscustomobject]@{ Status = 'Valid'; SignerCertificate = [pscustomobject]@{
                Subject = 'CN=Microsoft Corporation, O=Microsoft Corporation, C=US' } }
        }
        Mock Get-Item -ParameterFilter { $Path -like '*winsdksetup.exe' } {
            [pscustomobject]@{ VersionInfo = [pscustomobject]@{ FileVersion = '10.1.22621.5040' } }
        }
        Mock Start-Process {
            param($FilePath,$ArgumentList)
            $script:sdkArguments = $ArgumentList
            if (-not $script:omitSdkManifest) {
                New-Item -ItemType Directory -Force (Split-Path $script:sdkManifest) | Out-Null
                '<FileList />' | Set-Content $script:sdkManifest
            }
            $process = [pscustomobject]@{ Id = 123456; ExitCode = $script:sdkExitCode }
            $process | Add-Member -MemberType ScriptMethod -Name WaitForExit -Value { param($Milliseconds) $true }
            $process
        }
        Mock Stop-Process {}
    }

    It 'requires the exact CRT Debug extension manifest, not just SDK headers, and installs the official native/UWP features' {
        New-Item -ItemType Directory -Force (Join-Path $script:sdkRoot 'Include\10.0.22621.0') | Out-Null
        $receipt = Install-WinUIRuntimeSdkPrerequisite -OutputDir $script:sdkOutput -WindowsKitsRoot $script:sdkRoot
        $receipt.version | Should -Be '10.0.22621.0'
        $receipt.acquisition | Should -Be 'official-windows-sdk-installer'
        $receipt.installerVersion | Should -Be '10.1.22621.5040'
        $receipt.installerSha256 | Should -Match '^[a-f0-9]{64}$'
        $receipt.installerExitCode | Should -Be 0
        $script:sdkArguments | Should -Match 'OptionId.UWPManaged'
        $script:sdkArguments | Should -Match 'OptionId.UWPCPP'
        $script:sdkArguments | Should -Match 'OptionId.DesktopCPPx86'
        $script:sdkArguments | Should -Match '/norestart'
        Should -Invoke Invoke-WebRequest -Times 1 -Exactly -ParameterFilter {
            $Uri -eq 'https://go.microsoft.com/fwlink/?linkid=2311806'
        }
        Test-Path (Join-Path $script:sdkOutput 'windows-sdk-prerequisite.json') | Should -BeTrue
    }

    It 'does not download or install when the exact extension SDK is already present' {
        New-Item -ItemType Directory -Force (Split-Path $script:sdkManifest) | Out-Null
        '<FileList />' | Set-Content $script:sdkManifest
        $receipt = Install-WinUIRuntimeSdkPrerequisite -OutputDir $script:sdkOutput -WindowsKitsRoot $script:sdkRoot
        $receipt.acquisition | Should -Be 'preinstalled'
        Should -Invoke Invoke-WebRequest -Times 0
        Should -Invoke Start-Process -Times 0
    }

    It 'checks the Microsoft SDKs extension root rather than the separate native headers/library root' {
        Mock Test-Path -ParameterFilter { $Path -like '*Microsoft.UniversalCRT.Debug*' } {
            $Path -eq "${env:ProgramFiles(x86)}\Microsoft SDKs\Windows Kits\10\ExtensionSDKs\Microsoft.UniversalCRT.Debug\10.0.22621.0\SDKManifest.xml"
        }
        $receipt = Install-WinUIRuntimeSdkPrerequisite -OutputDir $script:sdkOutput
        $receipt.acquisition | Should -Be 'preinstalled'
        Should -Invoke Start-Process -Times 0
    }

    It 'never executes a non-Microsoft SDK bootstrapper' {
        Mock Get-AuthenticodeSignature {
            [pscustomobject]@{ Status = 'Valid'; SignerCertificate = [pscustomobject]@{
                Subject = 'CN=Another Publisher, O=Another Publisher, C=US' } }
        }
        { Install-WinUIRuntimeSdkPrerequisite -OutputDir $script:sdkOutput -WindowsKitsRoot $script:sdkRoot } |
            Should -Throw '*valid Microsoft Corporation Authenticode signature*'
        Should -Invoke Start-Process -Times 0
    }

    It 'rejects an unsigned SDK bootstrapper before execution' {
        Mock Get-AuthenticodeSignature {
            [pscustomobject]@{ Status = 'NotSigned'; SignerCertificate = $null }
        }
        { Install-WinUIRuntimeSdkPrerequisite -OutputDir $script:sdkOutput -WindowsKitsRoot $script:sdkRoot } |
            Should -Throw '*valid Microsoft Corporation Authenticode signature*'
        Should -Invoke Start-Process -Times 0
    }

    It 'does not install a different SDK release even if signed by Microsoft' {
        Mock Get-Item -ParameterFilter { $Path -like '*winsdksetup.exe' } {
            [pscustomobject]@{ VersionInfo = [pscustomobject]@{ FileVersion = '10.1.26100.1' } }
        }
        { Install-WinUIRuntimeSdkPrerequisite -OutputDir $script:sdkOutput -WindowsKitsRoot $script:sdkRoot } |
            Should -Throw '*Unexpected Windows SDK bootstrapper version*'
        Should -Invoke Start-Process -Times 0
    }

    It 'fails on a real installer error instead of continuing to the full build' {
        $script:sdkExitCode = 1603
        { Install-WinUIRuntimeSdkPrerequisite -OutputDir $script:sdkOutput -WindowsKitsRoot $script:sdkRoot } |
            Should -Throw '*installation failed: 1603*'
    }

    It 'rejects successful exit without the required post-install manifest' {
        $script:omitSdkManifest = $true
        { Install-WinUIRuntimeSdkPrerequisite -OutputDir $script:sdkOutput -WindowsKitsRoot $script:sdkRoot } |
            Should -Throw '*without installing the required SDK manifest*'
    }

    It 'records a successful reboot-requested SDK install without rebooting the runner' {
        $script:sdkExitCode = 3010
        $receipt = Install-WinUIRuntimeSdkPrerequisite -OutputDir $script:sdkOutput -WindowsKitsRoot $script:sdkRoot
        $receipt.installerExitCode | Should -Be 3010
        $receipt.rebootRequired | Should -BeTrue
    }

    It 'bounds installation and stops only the installer PID on timeout' {
        Mock Start-Process {
            $process = [pscustomobject]@{ Id = 123456; ExitCode = $null }
            $process | Add-Member -MemberType ScriptMethod -Name WaitForExit -Value { param($Milliseconds) $false }
            $process
        }
        { Install-WinUIRuntimeSdkPrerequisite -OutputDir $script:sdkOutput -WindowsKitsRoot $script:sdkRoot } |
            Should -Throw '*exceeded 15 minutes*'
        Should -Invoke Stop-Process -Times 1 -Exactly -ParameterFilter { $Id -eq 123456 }
    }

    It 'refuses a shared/local machine before acquiring or executing setup' {
        Mock Assert-WinUIRuntimeHost { throw 'Hosted-only preflight rejected this host.' }
        { Install-WinUIRuntimeSdkPrerequisite -OutputDir $script:sdkOutput -WindowsKitsRoot $script:sdkRoot } |
            Should -Throw '*Hosted-only preflight rejected this host*'
        Should -Invoke Invoke-WebRequest -Times 0
        Should -Invoke Start-Process -Times 0
    }
}

Describe 'Corrected native line extraction' {
    It 'accepts real output from the repository correction helper with its actual per-module layout' {
        $checkout = Join-Path $script:fixtureRoot 'checkout'
        New-Item -ItemType Directory -Force "$checkout\controls\dev" | Out-Null
        "int Value() {`n    return 1;`n}" | Set-Content "$checkout\controls\dev\Control.cpp"
        'controls/dev/Control.cpp' | Set-Content "$script:fixtureRoot\tracked.txt"
        $raw = Join-Path $script:fixtureRoot 'raw.xml'
        @"
<coverage><packages><package name="Microsoft.UI.Xaml.Controls"><classes>
<class filename="$checkout\controls\dev\Control.cpp"><lines><line number="1" hits="1"/><line number="2" hits="0"/></lines></class>
</classes></package></packages></coverage>
"@ | Set-Content $raw
        $output = Join-Path $script:fixtureRoot 'repaired'
        & (Join-Path $PSScriptRoot '..\..\Helix\common\pipeline\coverage\Repair-CodeCoverage.ps1') `
            -InputCobertura $raw -OutputDir $output -SourceRoot $checkout `
            -TrackedFilesList "$script:fixtureRoot\tracked.txt" -SourcesRootPattern (Get-WinUISourceRootPattern $checkout)
        $xml = Get-Item "$output\Microsoft.UI.Xaml.Controls\corrected.cobertura.xml"
        $lines = Read-WinUICorrectedLines -Path $xml.FullName -RepoRoot $checkout `
            -TrackedPaths @{ 'controls/dev/Control.cpp' = 'controls/dev/Control.cpp' } `
            -ExpectedModule 'Microsoft.UI.Xaml.Controls.dll'
        $lines.Count | Should -Be 2
        $lines['controls/dev/Control.cpp:1'] | Should -BeTrue
        $lines['controls/dev/Control.cpp:2'] | Should -BeFalse
    }

    It 'canonicalizes tracked paths and OR-deduplicates actual line hits without adding denominators' {
        $path = Join-Path $script:fixtureRoot 'corrected.xml'
        @'
<coverage><packages><package name="Microsoft.UI.Xaml.Controls"><classes>
<class filename="D:\a\repo\candidate\controls\dev\Control.cpp"><lines><line number="10" hits="0"/><line number="11" hits="0"/></lines></class>
<class filename="D:/a/repo/candidate/controls/dev/control.cpp"><lines><line number="10" hits="2"/></lines></class>
<class filename="D:\a\repo\candidate\packages\dependency.cpp"><lines><line number="3" hits="4"/></lines></class>
<class filename="D:\a\repo\candidate\src\Compiler.cpp"><lines><line number="3" hits="4"/></lines></class>
<class filename="C:\outside\Control.cpp"><lines><line number="3" hits="4"/></lines></class>
</classes></package></packages></coverage>
'@ | Set-Content $path
        $lines = Read-WinUICorrectedLines -Path $path -RepoRoot 'D:\a\repo\candidate' `
            -TrackedPaths @{ 'controls/dev/Control.cpp' = 'controls/dev/Control.cpp'; 'src/Compiler.cpp' = 'src/Compiler.cpp' } `
            -ExpectedModule 'Microsoft.UI.Xaml.Controls.dll'
        $lines.Count | Should -Be 2
        $lines['controls/dev/Control.cpp:10'] | Should -BeTrue
        $lines['controls/dev/Control.cpp:10'] | Should -BeOfType ([bool])
        $lines['controls/dev/Control.cpp:11'] | Should -BeFalse
        { Read-WinUICorrectedLines -Path $path -RepoRoot 'D:\a\repo\candidate' `
            -TrackedPaths @{} -ExpectedModule 'Microsoft.ui.xaml.dll' } | Should -Throw '*does not match*'
    }

    It 'rejects invalid line numbers and XML entity expansion' {
        $path = Join-Path $script:fixtureRoot 'invalid.xml'
        '<coverage><class filename="D:\repo\dxaml\file.cpp"><line number="0" hits="1"/></class></coverage>' | Set-Content $path
        { Read-WinUICorrectedLines -Path $path -RepoRoot 'D:\repo' -TrackedPaths @{ 'dxaml/file.cpp' = 'dxaml/file.cpp' } } | Should -Throw
        '<!DOCTYPE coverage [<!ENTITY x "untrusted">]><coverage>&x;</coverage>' | Set-Content $path
        { Read-WinUICorrectedLines -Path $path -RepoRoot 'D:\repo' -TrackedPaths @{} } | Should -Throw
    }
}
