# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.

# Tests for the coverage file filter and function coverage (Repair-CodeCoverage.ps1,
# Build-FunctionCoverage.ps1, CoverageTools.cs) on a small synthetic raw merged Cobertura.

Describe 'Code coverage file filter and function coverage' {
    $coverageDir = $PSScriptRoot
    $root = Join-Path $TestDrive 'coverage'
    New-Item -ItemType Directory -Path $root -Force | Out-Null

    $raw = Join-Path $root 'merged.raw.cobertura.xml'
    Set-Content -Path $raw -Encoding UTF8 -Value @'
<?xml version="1.0" encoding="utf-8"?>
<coverage version="1.9"><packages><package name="Mod.A"><classes>
  <class name="" filename="C:\__w\1\s\src\a.cpp">
    <methods>
      <method name="Foo" signature=""><lines><line number="10" hits="1"/><line number="11" hits="0"/></lines></method>
      <method name="Foo" signature=""><lines><line number="10" hits="0"/><line number="11" hits="2"/></lines></method>
      <method name="Bar" signature=""><lines><line number="20" hits="0"/><line number="21" hits="0"/></lines></method>
      <method name="Bar" signature=""><lines><line number="30" hits="1"/></lines></method>
    </methods>
    <lines><line number="10" hits="1"/><line number="11" hits="0"/><line number="20" hits="0"/><line number="21" hits="0"/><line number="30" hits="1"/></lines>
  </class>
  <class name="Ns.Tpl&lt;int&gt;" filename="C:\__w\1\s\src\a.cpp">
    <methods><method name="Get" signature=""><lines><line number="50" hits="3"/></lines></method></methods>
    <lines><line number="50" hits="3"/></lines>
  </class>
  <class name="Ns.Tpl&lt;float&gt;" filename="C:\__w\1\s\src\a.cpp">
    <methods><method name="Get" signature=""><lines><line number="50" hits="0"/><line number="51" hits="0"/></lines></method></methods>
    <lines><line number="50" hits="0"/><line number="51" hits="0"/></lines>
  </class>
  <class name="Ns.Cls" filename="C:\__w\1\s\src\a.cpp">
    <methods><method name="operator&lt;&lt;" signature=""><lines><line number="60" hits="1"/></lines></method></methods>
    <lines><line number="60" hits="1"/></lines>
  </class>
  <class name="Ns.&lt;lambda_1&gt;" filename="C:\__w\1\s\src\a.cpp">
    <methods><method name="operator" signature="()"><lines><line number="40" hits="1"/></lines></method></methods>
    <lines><line number="40" hits="1"/></lines>
  </class>
  <class name="" filename="C:\__w\1\s\BuildOutput\obj\x86chk\gen.g.h">
    <methods><method name="Gen" signature=""><lines><line number="1" hits="1"/></lines></method></methods>
    <lines><line number="1" hits="1"/></lines>
  </class>
  <class name="" filename="C:\__w\1\s\untracked.cpp">
    <methods><method name="Untracked" signature=""><lines><line number="1" hits="1"/></lines></method></methods>
    <lines><line number="1" hits="1"/></lines>
  </class>
  <class name="" filename="D:\os\src\outside.cpp">
    <methods><method name="Outside" signature=""><lines><line number="1" hits="1"/></lines></method></methods>
    <lines><line number="1" hits="1"/></lines>
  </class>
</classes></package></packages></coverage>
'@
    $tracked = Join-Path $root 'tracked-files.txt'
    Set-Content -Path $tracked -Encoding UTF8 -Value @('src/a.cpp', 'README.md')

    $out = Join-Path $root 'out'
    $upload = Join-Path $root 'upload'
    & (Join-Path $coverageDir 'Repair-CodeCoverage.ps1') -InputCobertura $raw -OutputDir $out -TrackedFilesList $tracked | Out-Null
    & (Join-Path $coverageDir 'Build-FunctionCoverage.ps1') -InputCobertura $raw -OutputDir $out -TrackedFilesList $tracked `
        -CorrectedDir $out -UploadDir $upload -ReportName 'Function coverage (test)' | Out-Null

    It 'keeps only files tracked in git in the line coverage' {
        $rows = @(Import-Csv (Join-Path $out 'Mod.A\corrected-per-file.csv'))
        $rows.Count | Should Be 1
        $rows[0].File | Should Be 'C:\__w\1\s\src\a.cpp'
        # Lines 10,11,20,21,30,40,50,51,60; covered 10,11 (max over duplicates),30,40,50,60.
        $rows[0].TotalLines | Should Be 9
        $rows[0].CoveredLines | Should Be 6
    }

    It 'lists every excluded file with its reason' {
        $excluded = @(Import-Csv (Join-Path $out 'excluded-files.csv'))
        $excluded.Count | Should Be 3
        ($excluded | Where-Object File -eq 'BuildOutput/obj/x86chk/gen.g.h').Reason | Should Be 'build output (not in the repo)'
        ($excluded | Where-Object File -eq 'untracked.cpp').Reason | Should Be 'not tracked in git'
        ($excluded | Where-Object File -eq 'D:\os\src\outside.cpp').Reason | Should Be 'outside the sources root'
    }

    It 'merges duplicate entries, keeps overloads apart, merges template instantiations and drops lambdas' {
        $functions = @(Import-Csv (Join-Path $out 'function-coverage.csv'))
        ($functions | ForEach-Object { "$($_.Function)@$($_.StartLine)=$($_.Covered)" }) -join ';' |
            Should Be 'Foo@10=True;Bar@20=False;Bar@30=True;Ns::Tpl::Get@50=True;Ns::Cls::operator<<@60=True'
        $foo = $functions | Where-Object Function -eq 'Foo'
        $foo.CoveredLines | Should Be 2
        $template = $functions | Where-Object Function -eq 'Ns::Tpl::Get'
        $template.Instantiations | Should Be 2
        $template.InstantiationsHit | Should Be 1
        $template.CoverableLines | Should Be 2
        $template.CoveredLines | Should Be 1
    }

    It 'writes the upload Cobertura with repo-relative paths, the DLL name and methods' {
        [xml]$doc = Get-Content (Join-Path $upload 'Mod.A.cobertura.xml') -Raw
        $doc.coverage.sources | Should BeNullOrEmpty
        $doc.coverage.packages.package.name | Should Be 'mod.a.dll'
        $class = $doc.coverage.packages.package.classes.class
        $class.filename | Should Be 'src/a.cpp'
        @($class.methods.method).Count | Should Be 5
        @($class.lines.line).Count | Should Be 9
        $doc.coverage.'lines-covered' | Should Be '6'
    }

    It 'writes the function coverage HTML report' {
        $html = Get-Content (Join-Path $out 'Function coverage (test).html') -Raw
        $html | Should Match 'Ns::Tpl::Get'
        $html | Should Not Match '__DATA__'
    }

    It 'strips template arguments but keeps operator names' {
        [WinUICoverage.CoverageNames]::StripTemplateArguments('ctl::ComPtr<IFoo>::operator->') | Should Be 'ctl::ComPtr::operator->'
        [WinUICoverage.CoverageNames]::StripTemplateArguments('Foo<int>::operator<<<char>') | Should Be 'Foo::operator<<'
        [WinUICoverage.CoverageNames]::StripTemplateArguments('ns::cooperator<int>::Run') | Should Be 'ns::cooperator::Run'
        [WinUICoverage.CoverageNames]::NsToCpp('AccessKeys.AKOwner<a.b>') | Should Be 'AccessKeys::AKOwner<a.b>'
    }
}
