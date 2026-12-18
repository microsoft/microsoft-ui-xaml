# Copyright (c) Microsoft Corporation. Licensed under the MIT License.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$RepoRoot,
    [Parameter(Mandatory)][string]$OutputDir,
    [ValidateSet('Smoke','Runtime')][string]$Mode = 'Smoke',
    [string[]]$Modules = @('Microsoft.ui.xaml.dll','Microsoft.UI.Xaml.Controls.dll'),
    [ValidateSet('DevTestSuite')][string]$TestSuite = 'DevTestSuite',
    # Optional additional TAEF selection expression, not a heuristic component name.
    [string]$TestFilter = '',
    [ValidateRange(1,240)][int]$TestTimeoutMinutes = 120
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
if ($Mode -eq 'Runtime') {
    . (Join-Path $PSScriptRoot 'native-runtime-coverage.ps1')
    Invoke-WinUIRuntimeCoverage -RepoRoot $RepoRoot -OutputDir $OutputDir -Modules $Modules `
        -TestSuite $TestSuite -TestFilter $TestFilter -TestTimeoutMinutes $TestTimeoutMinutes
    return
}
New-Item -ItemType Directory -Force $OutputDir | Out-Null
$OutputDir = (Resolve-Path $OutputDir).Path
$result = [ordered]@{
    schema = 1
    mode = 'smoke'
    status = 'unavailable'
    scope = 'WinUI AssociativeStorage production headers exercised by the existing isolated native unit tests; not full WinUI coverage'
    base = $env:BASE_SHA
    head = $env:HEAD_SHA
    revision = $env:REVISION
    pr = $env:PR_NUMBER
    run = $env:GITHUB_RUN_ID
    image = $env:ImageVersion
    flavor = 'amd64chk'
}
Push-Location $RepoRoot
try {
    foreach ($name in 'ACTIONS_RUNTIME_TOKEN','ACTIONS_RUNTIME_URL','ACTIONS_RESULTS_URL',
        'ACTIONS_CACHE_URL','ACTIONS_ID_TOKEN_REQUEST_TOKEN','ACTIONS_ID_TOKEN_REQUEST_URL',
        'GITHUB_TOKEN','GH_TOKEN') {
        Remove-Item "env:$name" -ErrorAction SilentlyContinue
    }
    $result.sha = (& git rev-parse HEAD).Trim()
    $expected = if ($env:REVISION -eq 'base') { $env:BASE_SHA } else { $env:HEAD_SHA }
    if ($result.sha -cne $expected) { throw 'Checkout does not match the pinned revision.' }
    $lp = 'HKLM:\SYSTEM\CurrentControlSet\Control\FileSystem'
    New-ItemProperty -Path $lp -Name LongPathsEnabled -Value 1 -PropertyType DWord -Force | Out-Null
    & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -all -format json |
        Set-Content "$OutputDir\visual-studio.json"
    $tool = Get-ChildItem "${env:ProgramFiles}\Microsoft Visual Studio" -Recurse `
        -Filter Microsoft.CodeCoverage.Console.exe | Sort-Object FullName | Select-Object -Last 1
    if (-not $tool) { throw 'Visual Studio native code coverage console is missing.' }
    $result.coverageTool = $tool.VersionInfo.FileVersion
    $result.coverageToolPath = $tool.FullName

    & .\init.ps1 amd64chk /nopgo /notitle *>&1 |
        Tee-Object "$OutputDir\init.log" | Write-Host
    if ($LASTEXITCODE -ne 0) { throw "Initialization failed: $LASTEXITCODE" }
    # Instrument the actual test DLL, which instantiates the production header-only component.
    # No substitute implementation or synthetic test program is compiled.
    $env:_LINK_ = '/DEBUGTYPE:CV,FIXUP /INCREMENTAL:NO /PROFILE'
    $project = 'dxaml\xcp\components\associative\unittests\Microsoft.UI.Xaml.Tests.Isolated.Associative.vcxproj'
    & .\initrun.ps1 msbuild $project /restore /m:2 /v:minimal /p:Platform=x64 `
        /p:Configuration=Debug "/bl:$OutputDir\build.binlog" *>&1 |
        Tee-Object "$OutputDir\build.log" | Write-Host
    if ($LASTEXITCODE -ne 0) { throw "Native test build failed: $LASTEXITCODE" }
    $dll = Get-ChildItem BuildOutput\bin -Recurse -Filter Microsoft.UI.Xaml.Tests.Isolated.Associative.dll |
        Select-Object -First 1
    if (-not $dll) { throw 'Built native test DLL is missing.' }
    $te = Get-ChildItem packages -Recurse -Filter te.exe |
        Where-Object FullName -Match '\\(x64|amd64)\\' | Select-Object -First 1
    if (-not $te) { throw 'Restored x64 TAEF runner is missing.' }
    $result.testDll = $dll.FullName
    $result.taef = $te.FullName
    $sid = [guid]::NewGuid().ToString('N').Substring(0,16)
    $before = (Get-FileHash $dll.FullName).Hash
    & $tool.FullName instrument $dll.FullName --session-id $sid *>&1 |
        Tee-Object "$OutputDir\instrument.log" | Write-Host
    if ($LASTEXITCODE -ne 0 -or (Get-FileHash $dll.FullName).Hash -eq $before) {
        throw 'Static native instrumentation did not change the DLL.'
    }
    $result.instrumentedSha256 = (Get-FileHash $dll.FullName).Hash
    $vsRoot = $tool.FullName.Substring(0, $tool.FullName.IndexOf('\Common7\'))
    $runtime = Get-ChildItem "$vsRoot\Team Tools\Dynamic Code Coverage Tools" -Recurse `
        -Filter static_covrun64.dll | Select-Object -First 1
    if (-not $runtime) { throw 'Native static coverage runtime is missing.' }
    Copy-Item $runtime.FullName -Destination $dll.DirectoryName
    $coverage = "$OutputDir\native.coverage"
    & $tool.FullName collect --session-id $sid --output $coverage `
        $te.FullName $dll.FullName *>&1 |
        Tee-Object "$OutputDir\tests.log" | Write-Host
    if ($LASTEXITCODE -ne 0) { throw "Native tests/collector failed: $LASTEXITCODE" }
    if (-not (Test-Path $coverage) -or (Get-Item $coverage).Length -eq 0) {
        throw 'Native coverage file is missing or empty.'
    }
    & $tool.FullName merge $coverage --output "$OutputDir\coverage.cobertura.xml" --output-format cobertura *>&1 |
        Tee-Object "$OutputDir\merge.log" | Write-Host
    if ($LASTEXITCODE -ne 0) { throw 'Native coverage conversion failed.' }
    $testLog = Get-Content "$OutputDir\tests.log" -Raw
    if ($testLog -notmatch 'Total=(\d+), Passed=(\d+), Failed=0, Blocked=0') {
        throw 'No verified all-passing, nonempty TAEF summary was found.'
    }
    $result.tests = [int]$Matches[1]
    if ($result.tests -eq 0 -or [int]$Matches[2] -ne $result.tests) { throw 'Zero or incomplete tests.' }
    [xml]$xml = Get-Content "$OutputDir\coverage.cobertura.xml" -Raw
    $lines = @{}
    foreach ($class in $xml.SelectNodes('//class')) {
        $file = $class.filename.Replace('\','/').ToLowerInvariant()
        $marker = '/dxaml/xcp/components/associative/inc/'
        $index = $file.IndexOf($marker)
        if ($index -lt 0) { continue }
        $file = $file.Substring($index + 1)
        foreach ($line in $class.SelectNodes('./lines/line')) {
            $key = "${file}:$($line.number)"
            $lines[$key] = $lines[$key] -or ([long]$line.hits -gt 0)
        }
    }
    $result.executable = $lines.Count
    $result.covered = @($lines.Values | Where-Object { $_ }).Count
    if ($result.executable -eq 0 -or $result.covered -eq 0) {
        throw 'No nonempty executed production source-line coverage was collected.'
    }
    $result.percent = 100.0 * $result.covered / $result.executable
    $result.status = 'available'
    $lines | ConvertTo-Json | Set-Content "$OutputDir\production-lines.json"
} catch {
    $result.error = $_.Exception.Message
    throw
} finally {
    $result | ConvertTo-Json -Depth 5 | Set-Content "$OutputDir\result.json"
    $result | ConvertTo-Json -Depth 5 | Write-Host
    Pop-Location
}
