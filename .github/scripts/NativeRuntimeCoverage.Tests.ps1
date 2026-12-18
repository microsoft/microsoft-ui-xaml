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
