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
    & (Join-Path $coverageDir 'Repair-CodeCoverage.ps1') -InputCobertura $raw -OutputDir $out -TrackedFilesList $tracked | Out-Null
    & (Join-Path $coverageDir 'Build-FunctionCoverage.ps1') -InputCobertura $raw -OutputDir $out -TrackedFilesList $tracked `
        -ReportName 'Function coverage (test)' | Out-Null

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

Describe 'Code coverage ETW / telemetry exclusion' {
    $coverageDir = $PSScriptRoot
    $root = Join-Path $TestDrive 'telemetry'
    $src = Join-Path $root 'src'
    New-Item -ItemType Directory -Path (Join-Path $src 'Telemetry') -Force | Out-Null

    Set-Content -Path (Join-Path $src 'etw.man') -Encoding UTF8 -Value '<events><event symbol="ParseBegin" value="1"/></events>'
    Set-Content -Path (Join-Path $src 'b.cpp') -Encoding UTF8 -Value @(
        'void F()',                                   # 1
        '{',                                          # 2
        '    DoWork();',                              # 3
        '    if (EventEnabledParseBegin())',          # 4  guard
        '    {',                                      # 5
        '        auto x = Compute();',                # 6  guarded block
        '        TraceParseBegin(x);',                # 7  guarded block
        '    }',                                      # 8
        '    TraceLoggingWrite(',                     # 9  call (3 lines)
        '        g_provider,',                        # 10
        '        "Name");',                           # 11
        '    TraceParseBegin(L"y");',                 # 12 manifest event
        '    XamlTelemetry::PublicApiCall(true, 0, "F");', # 13 telemetry class
        '    DoMore();',                              # 14
        '}',                                          # 15
        'void G()',                                   # 16
        '{',                                          # 17
        '    TraceLoggingWrite(g_provider, "G");',    # 18 call
        '}')                                          # 19
    Set-Content -Path (Join-Path $src 'Telemetry\T.cpp') -Encoding UTF8 -Value 'void H() { Log(); }'
    Set-Content -Path (Join-Path $src 'stacktrace.cpp') -Encoding UTF8 -Value 'void S() { Walk(); }'
    Set-Content -Path (Join-Path $src 'p.cpp') -Encoding UTF8 -Value @(
        'void P()',                                                                      # 1
        '{',                                                                             # 2
        '    auto scopeExit = wil::scope_exit([&] { TraceParseBegin(x); });',            # 3  scope_exit
        '    auto endEvent = wil::scope_exit([&]',                                       # 4  scope_exit (multi-line)
        '    {',                                                                         # 5
        '        TraceLoggingWrite(',                                                    # 6
        '            g_provider, "End");',                                               # 7
        '    });',                                                                       # 8
        '    auto cleanup = wil::scope_exit([&] { Release(); TraceParseBegin(L"z"); });', # 9  kept: not trace-only
        '    if (XamlProfilerTracing::IsProfilerEnabled())',                             # 10 guard (cached ETW state)
        '    {',                                                                         # 11
        '        RenderingResourceDiagnostics::LogResourceCreated(kind);',               # 12
        '    }',                                                                         # 13
        '    if (!XamlProfilerTracing::IsProfilerEnabled())',                            # 14 kept: negated
        '    {',                                                                         # 15
        '        Other();',                                                              # 16
        '    }',                                                                         # 17
        '    if (XamlTelemetry::IsEnabled())',                                           # 18 guard
        '        Log();',                                                                # 19
        '    XamlProfilerTracing::CompNodeChildInserted(a,',                             # 20 call (2 lines)
        '        b);',                                                                   # 21
        '    DoWork();',                                                                 # 22
        '}')                                                                             # 23

    $raw = Join-Path $root 'merged.raw.cobertura.xml'
    $bLines = '<line number="3" hits="1"/><line number="4" hits="1"/><line number="6" hits="0"/><line number="7" hits="0"/><line number="9" hits="1"/><line number="10" hits="1"/><line number="11" hits="1"/><line number="12" hits="0"/><line number="13" hits="0"/><line number="14" hits="1"/>'
    Set-Content -Path $raw -Encoding UTF8 -Value @"
<?xml version="1.0" encoding="utf-8"?>
<coverage version="1.9"><packages><package name="Mod.B"><classes>
  <class name="" filename="C:\__w\1\s\src\b.cpp">
    <methods>
      <method name="F" signature=""><lines>$bLines</lines></method>
      <method name="G" signature=""><lines><line number="18" hits="0"/></lines></method>
    </methods>
    <lines>$bLines<line number="18" hits="0"/></lines>
  </class>
  <class name="" filename="C:\__w\1\s\src\Telemetry\T.cpp">
    <methods><method name="H" signature=""><lines><line number="1" hits="0"/></lines></method></methods>
    <lines><line number="1" hits="0"/></lines>
  </class>
  <class name="" filename="C:\__w\1\s\src\stacktrace.cpp">
    <methods><method name="S" signature=""><lines><line number="1" hits="1"/></lines></method></methods>
    <lines><line number="1" hits="1"/></lines>
  </class>
</classes></package></packages></coverage>
"@
    $tracked = Join-Path $root 'tracked-files.txt'
    Set-Content -Path $tracked -Encoding UTF8 -Value @('src/b.cpp', 'src/etw.man', 'src/Telemetry/T.cpp', 'src/stacktrace.cpp')

    $out = Join-Path $root 'out'
    & (Join-Path $coverageDir 'Repair-CodeCoverage.ps1') -InputCobertura $raw -OutputDir $out -TrackedFilesList $tracked -SourceRoot $root | Out-Null
    & (Join-Path $coverageDir 'Build-FunctionCoverage.ps1') -InputCobertura $raw -OutputDir $out -TrackedFilesList $tracked -SourceRoot $root `
        -ReportName 'Function coverage (telemetry test)' | Out-Null
    $plain = Join-Path $root 'plain'
    & (Join-Path $coverageDir 'Repair-CodeCoverage.ps1') -InputCobertura $raw -OutputDir $plain -TrackedFilesList $tracked | Out-Null

    It 'removes ETW-guarded blocks and ETW / telemetry statements from the line coverage' {
        $rows = @(Import-Csv (Join-Path $out 'Mod.B\corrected-per-file.csv'))
        ($rows | ForEach-Object { "$(Split-Path $_.File -Leaf)=$($_.CoveredLines)/$($_.TotalLines)" }) -join ';' | Should Be 'b.cpp=2/2;stacktrace.cpp=1/1'
        $lines = @(Import-Csv (Join-Path $out 'excluded-lines.csv'))
        ($lines | ForEach-Object { "$($_.Line):$($_.Rule)" }) -join ';' |
            Should Be ('4:{0};6:{0};7:{0};9:{1};10:{1};11:{1};12:{1};13:{1};18:{1}' -f
                [WinUICoverage.TelemetryFilter]::GuardRule, [WinUICoverage.TelemetryFilter]::CallRule)
        ($lines | Select-Object -First 1).Module | Should Be 'Mod.B.dll'
        ($lines | Select-Object -First 1).File | Should Be 'src/b.cpp'
    }

    It 'lists telemetry-only files as excluded files' {
        $excluded = @(Import-Csv (Join-Path $out 'excluded-files.csv'))
        $excluded.Count | Should Be 1
        $excluded[0].File | Should Be 'src/Telemetry/T.cpp'
        $excluded[0].Reason | Should Be ([WinUICoverage.TelemetryFilter]::FileReason)
    }

    It 'drops functions that only contain telemetry and keeps the rest' {
        $functions = @(Import-Csv (Join-Path $out 'function-coverage.csv'))
        ($functions | ForEach-Object { "$($_.Function)=$($_.CoveredLines)/$($_.CoverableLines)" }) -join ';' | Should Be 'F=2/2;S=1/1'
        $summary = Get-Content (Join-Path $out 'function-coverage-summary.json') -Raw | ConvertFrom-Json
        $summary.ExcludedMethodEntriesByTelemetryRule | Should Be 2
    }

    It 'excludes nothing for telemetry without a source root' {
        $rows = @(Import-Csv (Join-Path $plain 'Mod.B\corrected-per-file.csv'))
        ($rows | Measure-Object -Property TotalLines -Sum).Sum | Should Be 13
        Test-Path (Join-Path $plain 'excluded-lines.csv') | Should Be $true
        @(Import-Csv (Join-Path $plain 'excluded-lines.csv')).Count | Should Be 0
    }

    It 'recognizes trace-only scope_exit lambdas, profiler guards and profiler calls' {
        $files = [WinUICoverage.CoverageFileFilter]::new([string[]]@('src/p.cpp', 'src/etw.man'), '^[A-Za-z]:[\\/]+(__w|a|_work)[\\/]+\d+[\\/]+s[\\/]+')
        $filter = [WinUICoverage.TelemetryFilter]::new($root, [string[]]@('src/etw.man'), $files)
        $lines = $filter.GetLines('C:\__w\1\s\src\p.cpp')
        $rules = @{ ([WinUICoverage.TelemetryFilter]::ScopeExitRule) = 'S'; ([WinUICoverage.TelemetryFilter]::GuardRule) = 'G'; ([WinUICoverage.TelemetryFilter]::CallRule) = 'C' }
        (@($lines.Keys | Sort-Object) | ForEach-Object { "$($_):$($rules[$lines[$_]])" }) -join ';' |
            Should Be '3:S;4:S;5:S;6:S;7:S;8:S;10:G;11:G;12:G;13:G;18:G;19:G;20:C;21:C'
    }
}

Describe 'Code coverage path separators, large hit counts and report embedding' {
    $coverageDir = $PSScriptRoot
    $root = Join-Path $TestDrive 'robustness'
    New-Item -ItemType Directory -Path $root -Force | Out-Null

    $raw = Join-Path $root 'merged.raw.cobertura.xml'
    Set-Content -Path $raw -Encoding UTF8 -Value @'
<?xml version="1.0" encoding="utf-8"?>
<coverage version="1.9"><packages><package name="Mod.C"><classes>
  <class name="" filename="C:\__w\1\s\inc\shared.h">
    <methods><method name="Hot" signature=""><lines><line number="1" hits="3000000000"/></lines></method></methods>
    <lines><line number="1" hits="3000000000"/><line number="2" hits="0"/></lines>
  </class>
  <class name="" filename="C:\__w\1\s\inc/shared.h">
    <lines><line number="2" hits="5"/><line number="3" hits="0"/></lines>
  </class>
</classes></package></packages></coverage>
'@
    $tracked = Join-Path $root 'tracked-files.txt'
    Set-Content -Path $tracked -Encoding UTF8 -Value @('inc/shared.h')

    $out = Join-Path $root 'out'
    & (Join-Path $coverageDir 'Repair-CodeCoverage.ps1') -InputCobertura $raw -OutputDir $out -TrackedFilesList $tracked | Out-Null
    & (Join-Path $coverageDir 'Build-FunctionCoverage.ps1') -InputCobertura $raw -OutputDir $out -TrackedFilesList $tracked `
        -ReportName 'Function coverage (robustness test)' | Out-Null

    It 'counts a file reported with both path separators once' {
        $rows = @(Import-Csv (Join-Path $out 'Mod.C\corrected-per-file.csv'))
        $rows.Count | Should Be 1
        $rows[0].File | Should Be 'C:\__w\1\s\inc\shared.h'
        $rows[0].TotalLines | Should Be 3
        $rows[0].CoveredLines | Should Be 2
    }

    It 'keeps hit counts above Int32.MaxValue' {
        [xml]$cobertura = Get-Content (Join-Path $out 'Mod.C\corrected.cobertura.xml') -Raw
        ($cobertura.coverage.packages.package.classes.class.lines.line | Where-Object number -eq '1').hits | Should Be '3000000000'
        @(Import-Csv (Join-Path $out 'function-coverage.csv'))[0].Covered | Should Be 'True'
    }

    It 'escapes the module names embedded in the tree report script block' {
        & (Join-Path $coverageDir 'Build-CoverageTreeReport.ps1') -InputCsv (Join-Path $out 'Mod.C\corrected-per-file.csv') `
            -InputSummaryJson (Join-Path $out 'Mod.C\corrected-summary.json') -OutputDir $out -OutputFileName 'tree.html' `
            -Title 'Tree' -ModuleNames @('a</script>b.dll') | Out-Null
        $html = Get-Content (Join-Path $out 'tree.html') -Raw
        $html | Should Not Match 'a</script>b'
        $summaryLine = @($html -split "`n" | Where-Object { $_ -match '^const SUMMARY = ' })[0]
        ($summaryLine -replace '^const SUMMARY = ', '' -replace ';\s*$', '' | ConvertFrom-Json).InstrumentedModules | Should Be 'a</script>b.dll'
    }
}
