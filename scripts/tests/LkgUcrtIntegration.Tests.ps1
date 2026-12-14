# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.

Set-StrictMode -Version 2.0
$ErrorActionPreference = 'Stop'

Describe 'WinUI LKG and MsUCRT pipeline integration' {
    BeforeEach {
        $script:repoRoot = [System.IO.Path]::GetFullPath("$PSScriptRoot\..\..")
        $script:templates = Join-Path $script:repoRoot 'build\AzurePipelinesTemplates'
    }

    It 'enables enforcement immediately after every native compiler installation' {
        $installers = @(Get-ChildItem $script:templates -Filter '*.yml' | Where-Object {
            (Get-Content $_.FullName -Raw) -match 'nuget install \$env:LkgVcToolsName'
        })
        $installers.Count | Should BeGreaterThan 0
        foreach ($installer in $installers) {
            $content = Get-Content $installer.FullName -Raw
            $content | Should Match '(?m)^(\s*)displayName: Install native compiler override\r?\n\s*\r?\n\s*- template: WinUI-EnableLkgUcrt-Wrapper.yml'
            $content | Should Match 'compilerPackageName: \$\(compilerOverridePackageName\)'
            $content | Should Match 'compilerNugetVersion: \$\(compilerOverrideNupkgVersion\)'
            if ($content -match '(?m)^\s+IsMonobuild: false') {
                $content | Should Match ([regex]::Escape("IsMonobuild: " + '${{ eq(parameters.IsMonobuild, ''true'') }}'))
            }
        }
    }

    It 'dispatches the same shared interface to self or the pinned WinAppSDK resource without checkout' {
        $wrapper = Get-Content "$script:templates\WinUI-EnableLkgUcrt-Wrapper.yml" -Raw
        $wrapper | Should Match 'if eq\(parameters.IsMonobuild, true\)'
        $wrapper | Should Match 'WindowsAppSDK-EnableLkgUcrt-Steps.yml@self'
        $wrapper | Should Match 'WindowsAppSDK-EnableLkgUcrt-Steps.yml@WinAppSDK'
        $wrapper | Should Not Match 'checkout:'
        [regex]::Matches($wrapper, '(?m)^\s+preserveCrtLinkage: true\s*$').Count | Should Be 2
        foreach ($name in @('IsMonobuild', 'compilerPackageName', 'compilerNugetVersion', 'condition')) {
            $forwarding = $name + ': ${{ parameters.' + $name + ' }}'
            [regex]::Matches($wrapper, [regex]::Escape($forwarding)).Count | Should Be 2
        }
    }
}

Describe 'WinUI SDK overrides with LKG and MsUCRT enforcement' {
    BeforeEach {
        $script:repoRoot = [System.IO.Path]::GetFullPath("$PSScriptRoot\..\..")
        $script:msbuild = (Get-Command MSBuild.exe -ErrorAction Stop).Source
        $script:work = Join-Path $script:repoRoot ".lkg-ucrt-tests-$PID"
        New-Item $script:work -ItemType Directory -Force | Out-Null
        $script:project = Join-Path $script:work 'Probe.proj'
        @'
<Project>
  <PropertyGroup>
    <ProjectRoot>__ROOT__\</ProjectRoot>
    <NugetPackageDirectory>$(ProjectRoot)packages</NugetPackageDirectory>
    <PackagesConfigContents>&lt;packages /&gt;</PackagesConfigContents>
    <WindowsSdkNugetPackageName>Test.SDK</WindowsSdkNugetPackageName>
    <MicrosoftWindowsSDKCppNugetPackageVersion>1.0</MicrosoftWindowsSDKCppNugetPackageVersion>
    <WindowsTargetPlatformVersion>10.0.1.0</WindowsTargetPlatformVersion>
    <UniversalCRTSdkDir_10>C:\lkg\$(Platform)\</UniversalCRTSdkDir_10>
    <UniversalCRTSdkDir>C:\lkg\$(Platform)\</UniversalCRTSdkDir>
    <WindowsSdxUcrtIncludePath>C:\lkg\$(Platform)\include</WindowsSdxUcrtIncludePath>
    <WindowsSdkUcrtLibPath>C:\lkg\$(Platform)\lib</WindowsSdkUcrtLibPath>
    <UCRTPath>C:\lkg\$(Platform)\lib</UCRTPath>
    <INCLUDE>C:\lkg\$(Platform)\include</INCLUDE>
    <LIB>C:\lkg\$(Platform)\lib</LIB>
    <_VC_LibraryPath_VC_x86_Desktop>C:\retail-vc\x86</_VC_LibraryPath_VC_x86_Desktop>
    <_VC_LibraryPath_VC_x64_Desktop>C:\retail-vc\x64</_VC_LibraryPath_VC_x64_Desktop>
    <_VC_LibraryPath_VC_arm64_Desktop>C:\retail-vc\arm64</_VC_LibraryPath_VC_arm64_Desktop>
  </PropertyGroup>
  <ItemDefinitionGroup>
    <ClCompile><AdditionalIncludeDirectories>C:\project\include</AdditionalIncludeDirectories></ClCompile>
    <Link><AdditionalLibraryDirectories>C:\project\lib</AdditionalLibraryDirectories></Link>
  </ItemDefinitionGroup>
  <Import Project="__ROOT__\eng\sdkconfig.props" />
  <Import Project="__ROOT__\eng\folderpaths.props" />
  <Import Project="__ROOT__\eng\crtstl.targets" />
  <ItemGroup>
    <ClCompile Include="probe.cpp" />
  </ItemGroup>
</Project>
'@.Replace('__ROOT__', $script:repoRoot) | Set-Content $script:project -Encoding UTF8

        function Invoke-UcrtProbe {
            param([string]$Platform, [string]$Require, [string]$Hybrid = 'true', [string]$Debug = 'false', [string]$Cx = 'false')
            $output = & $script:msbuild $script:project /nologo /v:quiet /t:AddCrtLibs `
                "/p:Platform=$Platform" "/p:WasdkRequireLkgUcrt=$Require" "/p:UseHybridCrt=$Hybrid" "/p:UseDebugLibraries=$Debug" `
                "/p:CxCompilation=$Cx" "/p:CxLinkage=$Cx" `
                '/getProperty:INCLUDE,LIB,UCRTPath,UniversalCRTSdkDir,UniversalCRTSdkDir_10,WindowsSdkUmLibPath,WindowsSDKArch' `
                '/getItem:ClCompile,Link' 2>&1
            if ($LASTEXITCODE -ne 0) { throw ($output -join "`n") }
            ($output -join "`n") | ConvertFrom-Json
        }
    }

    AfterEach {
        Remove-Item $script:work -Recurse -Force
    }

    It 'preserves enforced CRT paths without retail metadata for <Platform>' -TestCases @(
        @{ Platform = 'Win32' }, @{ Platform = 'x64' }, @{ Platform = 'ARM64' }, @{ Platform = 'ARM64EC' }
    ) {
        param($Platform)
        $result = Invoke-UcrtProbe $Platform 'true'
        $result.Properties.INCLUDE | Should Be "C:\lkg\$Platform\include"
        $result.Properties.UCRTPath | Should Be "C:\lkg\$Platform\lib"
        $result.Properties.UniversalCRTSdkDir | Should Be "C:\lkg\$Platform\"
        $result.Properties.UniversalCRTSdkDir_10 | Should Be "C:\lkg\$Platform\"
        $result.Properties.LIB | Should Be "C:\lkg\$Platform\lib;$($result.Properties.WindowsSdkUmLibPath)"
        $result.Items.ClCompile[0].AdditionalIncludeDirectories | Should Be 'C:\project\include'
        $result.Items.ClCompile[0].RuntimeLibrary | Should Be 'MultiThreaded'
        $result.Items.Link[0].AdditionalLibraryDirectories | Should Be "$($result.Properties.WindowsSdkUmLibPath);C:\project\lib"
        ($result.Items.Link.Identity -join ';') | Should Be 'ucrt.lib;libcmt.lib;libcpmt.ucrt.lib;libvcruntime.lib'
        if ($Platform -eq 'ARM64EC') {
            $result.Properties.WindowsSDKArch | Should Be 'arm64'
        }
    }

    It 'keeps retail SDK behavior when enforcement is absent or false (<Require>)' -TestCases @(
        @{ Require = '' }, @{ Require = 'false' }
    ) {
        param($Require)
        $result = Invoke-UcrtProbe 'x64' $Require
        $result.Properties.INCLUDE | Should Match 'Test.SDK.cpp.1.0\\c\\Include\\10.0.1.0\\ucrt$'
        $result.Properties.UCRTPath | Should Match 'Test.SDK.cpp.x64.1.0\\c\\ucrt\\x64$'
        $result.Items.ClCompile[0].AdditionalIncludeDirectories | Should Be "$($result.Properties.INCLUDE);C:\project\include"
        $result.Items.Link[0].Identity | Should Be "$($result.Properties.UCRTPath)\ucrt.lib"
        $result.Items.Link[1].Identity | Should Be 'C:\retail-vc\x64\libcmt.lib'
        $result.Items.Link[2].Identity | Should Be 'C:\retail-vc\x64\libcpmt.lib'
    }

    It 'retains debug dynamic CRT library selection under enforcement' {
        $result = Invoke-UcrtProbe 'ARM64EC' 'true' 'false' 'true'
        $result.Items.ClCompile[0].RuntimeLibrary | Should Be 'MultiThreadedDll'
        ($result.Items.Link.Identity -join ';') | Should Be 'ucrtd.lib;msvcrtd.lib;msvcprtd.lib;vcruntimed.lib'
    }

    It 'retains the C++/CX dynamic-compile and hybrid-link combination under enforcement' {
        $result = Invoke-UcrtProbe 'x64' 'true' 'true' 'false' 'true'
        $result.Items.ClCompile[0].RuntimeLibrary | Should Be 'MultiThreadedDll'
        ($result.Items.Link.Identity -join ';') | Should Be 'ucrt.lib;libcmt.lib;libcpmt.ucrt.lib;libvcruntime.lib;vccorlib.lib'
    }

    It 'maps hybrid STL to the matching package library instead of the retail filename' {
        $result = Invoke-UcrtProbe 'x64' 'true'
        @($result.Items.Link | Where-Object Identity -eq 'libcpmt.ucrt.lib').Count | Should Be 1
        @($result.Items.Link | Where-Object Identity -eq 'libcpmt.lib').Count | Should Be 0
    }
}
