# Copyright (c) Microsoft Corporation. Licensed under the MIT License.
# Collection-only helpers. Dot-sourcing this file performs no build, setup or collection.

function Get-WinUISourceRootPattern {
    param([string]$RepoRoot)
    $segments = $RepoRoot.TrimEnd('\','/') -split '[\\/]'
    '^' + (($segments | ForEach-Object { [regex]::Escape($_) }) -join '[\\/]') + '[\\/]'
}

function Get-WinUIRuntimeQuery {
    param([int]$OSBuild, [string]$HostingMode, [string]$TestFilter = '')
    if ($HostingMode -notin @('None','WPF','UAP','Win32Explicit')) { throw 'Unknown hosting mode.' }
    if ($TestFilter -match '["\r\n]') { throw 'Use single-quoted TAEF values; double quotes/newlines are not supported.' }
    $hostQuery = if ($HostingMode -eq 'None') { "NOT(@Hosting:Mode=*)" } else { "@Hosting:Mode='$HostingMode'" }
    $query = "(@TestPass:IncludeOnlyOn='*Desktop*' OR (NOT(@TestPass:IncludeOnlyOn=*) AND NOT(@TestPass:ExcludeOn='*Desktop*')))"
    $query += " AND @Classification='Integration' AND NOT(@Ignore='True')"
    $query += " AND (@TestPass:MinOSVer<=$OSBuild OR NOT(@TestPass:MinOSVer=*))"
    $query += " AND (@TestPass:MaxOSVer>=$OSBuild OR NOT(@TestPass:MaxOSVer=*)) AND ($hostQuery)"
    if ($TestFilter) { $query += " AND ($TestFilter)" }
    $query
}

function Get-WinUITaefNames {
    param([string[]]$Lines)
    $text = $Lines -join "`n"
    if ($text -match '(?m)^\s*(StartGroup|EndGroup|Summary):' -or
        $text -match '(?m)^(Warning|Error):\s*TAEF:.*(?:test file|pattern)\s+"/') {
        throw 'TAEF discovery did not honor listing/selection switches: execution output or switches interpreted as test files.'
    }
    @($Lines | Where-Object { $_ -match '^ {16}\S' } | ForEach-Object { $_.Trim() })
}

function ConvertTo-WinUIRuntimeModules {
    param([string[]]$Modules)
    $allowed = @('Microsoft.ui.xaml','Microsoft.UI.Xaml.Controls','Microsoft.UI.Xaml.Controls.Tabular')
    $normalized = @()
    foreach ($entry in $Modules) {
        foreach ($module in ($entry -split ',')) {
            $stem = $module.Trim() -replace '\.dll$', ''
            $canonical = @($allowed | Where-Object { $_ -eq $stem })
            if ($canonical.Count -ne 1) { throw "Unsupported runtime module: $module" }
            if ($normalized -contains $canonical[0]) { throw 'Request a duplicate-free explicit runtime module set.' }
            $normalized += $canonical[0]
        }
    }
    if ($normalized.Count -eq 0) { throw 'Request a nonempty explicit runtime module set.' }
    return ,$normalized
}

function Assert-WinUIRuntimeModules {
    param([string[]]$Modules)
    $null = ConvertTo-WinUIRuntimeModules $Modules
}

function Get-WinUIRuntimePolicyHash {
    param([string[]]$Modules, [string]$TestSuite = 'DevTestSuite', [string]$TestFilter = '', [int]$TestTimeoutMinutes = 120)
    $policy = [ordered]@{
        version = 1; flavor = 'x86chk'
        modules = @(ConvertTo-WinUIRuntimeModules $Modules | ForEach-Object { $_ } | Sort-Object)
        testSuite = $TestSuite; testFilter = $TestFilter; testTimeoutMinutes = $TestTimeoutMinutes
        # Hash only the shared harness and configuration, never the candidate checkout or its source hashes.
        harness = @('measure-native-coverage.ps1','native-runtime-coverage.ps1') | ForEach-Object {
            (Get-FileHash (Join-Path $PSScriptRoot $_) -Algorithm SHA256).Hash
        }
    }
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
        $bytes = [Text.Encoding]::UTF8.GetBytes(($policy | ConvertTo-Json -Depth 6 -Compress))
        ([BitConverter]::ToString($sha.ComputeHash($bytes))).Replace('-','').ToLowerInvariant()
    } finally { $sha.Dispose() }
}

function Get-WinUITaefSummary {
    param([string]$Text, [int]$Expected)
    $pattern = '(?m)^Summary:\s*Total=(\d+),\s*Passed=(\d+),\s*Failed=(\d+),\s*Blocked=(\d+),\s*Not Run=(\d+),\s*Skipped=(\d+)\s*$'
    $summaries = [regex]::Matches($Text, $pattern)
    if ($summaries.Count -ne 1) { throw 'Missing or ambiguous real TAEF completion summary.' }
    $values = @($summaries[0].Groups | Select-Object -Skip 1 | ForEach-Object { [int]$_.Value })
    if ($values[0] -eq 0 -or $values[0] -ne $Expected -or ($values[1..5] | Measure-Object -Sum).Sum -ne $values[0]) {
        throw "TAEF completion count does not match discovery ($($values[0]) / $Expected)."
    }
    [pscustomobject]@{
        total = $values[0]; passed = $values[1]; failed = $values[2]
        blocked = $values[3]; notRun = $values[4]; skipped = $values[5]
    }
}

function ConvertTo-WinUICommandLine {
    param([string[]]$Arguments)
    ($Arguments | ForEach-Object {
        # All values are passed directly to CreateProcess, never a command shell.
        '"' + ($_ -replace '(\\*)"', '$1$1\"' -replace '(\\+)$', '$1$1') + '"'
    }) -join ' '
}

function ConvertTo-WinUITaefCommandLine {
    param([string[]]$Arguments)
    ($Arguments | ForEach-Object {
        if ($_ -match '["\r\n]') { throw 'TAEF arguments must not contain embedded double quotes or newlines.' }
        # TAEF parses the raw command line: quoting a whole switch turns it into a test filename.
        # Preserve its /name: prefix and quote only the value when needed (as in /select:"query").
        if ($_ -match '^(/[a-zA-Z][a-zA-Z0-9]*:)(.*)$') {
            $prefix = $Matches[1]
            $value = $Matches[2]
            if ($value -match '\s') { $prefix + (ConvertTo-WinUICommandLine @($value)) }
            else { $prefix + $value }
        } elseif ($_ -match '^/[a-zA-Z][a-zA-Z0-9]*$') {
            $_
        } elseif ($_.StartsWith('/')) {
            throw "Unsupported TAEF switch syntax: $_"
        } else {
            ConvertTo-WinUICommandLine @($_)
        }
    }) -join ' '
}

function Install-WinUIRuntimeSdkPrerequisite {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory)][string]$OutputDir,
        [string]$WindowsKitsRoot = "${env:ProgramFiles(x86)}\Microsoft SDKs\Windows Kits\10"
    )
    $ErrorActionPreference = 'Stop'
    Assert-WinUIRuntimeHost
    # IXMPTestApp requires this extension SDK even when native projects use a newer SDK.
    # Official serviced 22621 download: https://learn.microsoft.com/windows/apps/windows-sdk/downloads
    $manifest = Join-Path $WindowsKitsRoot 'ExtensionSDKs\Microsoft.UniversalCRT.Debug\10.0.22621.0\SDKManifest.xml'
    $receipt = [ordered]@{
        sdk = 'Microsoft.UniversalCRT.Debug'; version = '10.0.22621.0'; manifest = $manifest
        acquisition = 'preinstalled'; installerUrl = 'https://go.microsoft.com/fwlink/?linkid=2311806'
        installerVersion = ''; installerSha256 = ''; installerExitCode = $null; rebootRequired = $false
        features = @('OptionId.UWPManaged','OptionId.UWPCPP','OptionId.DesktopCPPx86',
            'OptionId.DesktopCPPx64','OptionId.SigningTools')
    }
    if (-not (Test-Path $manifest -PathType Leaf)) {
        $directory = Join-Path $OutputDir 'windows-sdk-22621'
        New-Item -ItemType Directory -Force $directory | Out-Null
        $installer = Join-Path $directory 'winsdksetup.exe'
        Write-Host "Installing missing $($receipt.sdk), Version=$($receipt.version) from the official serviced SDK."
        Invoke-WebRequest -Uri $receipt.installerUrl -OutFile $installer -TimeoutSec 300
        $signature = Get-AuthenticodeSignature -FilePath $installer
        if ($signature.Status -ne 'Valid' -or
            $signature.SignerCertificate.Subject -notmatch '(^|,\s*)O=Microsoft Corporation(,|$)') {
            throw 'Windows SDK installer does not have a valid Microsoft Corporation Authenticode signature.'
        }
        $receipt.installerVersion = (Get-Item $installer).VersionInfo.FileVersion
        if ($receipt.installerVersion -ne '10.1.22621.5040') {
            throw "Unexpected Windows SDK bootstrapper version: $($receipt.installerVersion)"
        }
        $receipt.installerSha256 = (Get-FileHash $installer -Algorithm SHA256).Hash.ToLowerInvariant()
        $arguments = @('/quiet','/norestart','/ceip','off','/features') + $receipt.features +
            @('/log',(Join-Path $directory 'installer.log'))
        $process = Start-Process -FilePath $installer -ArgumentList (ConvertTo-WinUICommandLine $arguments) -PassThru
        if (-not $process.WaitForExit(900000)) {
            Stop-Process -Id $process.Id -ErrorAction SilentlyContinue
            throw 'Windows SDK prerequisite installation exceeded 15 minutes; discard this hosted runner.'
        }
        $receipt.installerExitCode = $process.ExitCode
        $receipt.rebootRequired = $process.ExitCode -eq 3010
        if ($process.ExitCode -notin @(0,3010)) {
            throw "Windows SDK prerequisite installation failed: $($process.ExitCode). See windows-sdk-22621/installer.log."
        }
        if (-not (Test-Path $manifest -PathType Leaf)) {
            throw "Windows SDK setup exited $($process.ExitCode) without installing the required SDK manifest: $manifest"
        }
        $receipt.acquisition = 'official-windows-sdk-installer'
    }
    $receipt | ConvertTo-Json -Depth 4 | Set-Content (Join-Path $OutputDir 'windows-sdk-prerequisite.json')
    [pscustomobject]$receipt
}

function Read-WinUICorrectedLines {
    param([string]$Path, [string]$RepoRoot, [hashtable]$TrackedPaths, [string]$ExpectedModule)
    $settings = [System.Xml.XmlReaderSettings]::new()
    $settings.DtdProcessing = [System.Xml.DtdProcessing]::Prohibit
    $settings.XmlResolver = $null
    $reader = [System.Xml.XmlReader]::Create($Path, $settings)
    $rootPattern = Get-WinUISourceRootPattern $RepoRoot
    $lines = @{}
    $file = $null
    try {
        while ($reader.Read()) {
            if ($reader.NodeType -eq [System.Xml.XmlNodeType]::Element -and $reader.LocalName -eq 'package' -and $ExpectedModule) {
                $actualModule = $reader.GetAttribute('name') -replace '\.dll$', ''
                $expectedStem = (ConvertTo-WinUIRuntimeModules @($ExpectedModule))[0]
                if ($actualModule -ne $expectedStem) {
                    throw "Coverage package does not match the requested module: $actualModule / $ExpectedModule"
                }
            } elseif ($reader.NodeType -eq [System.Xml.XmlNodeType]::Element -and $reader.LocalName -eq 'class') {
                $candidate = [regex]::Replace($reader.GetAttribute('filename'), $rootPattern, '', 'IgnoreCase').Replace('\','/')
                $file = if ($candidate -match '^(controls|dxaml)/' -and $TrackedPaths.ContainsKey($candidate)) { $TrackedPaths[$candidate] } else { $null }
            } elseif ($reader.NodeType -eq [System.Xml.XmlNodeType]::EndElement -and $reader.LocalName -eq 'class') {
                $file = $null
            } elseif ($file -and $reader.NodeType -eq [System.Xml.XmlNodeType]::Element -and $reader.LocalName -eq 'line') {
                $number = [int]$reader.GetAttribute('number')
                $hits = [long]$reader.GetAttribute('hits')
                if ($number -le 0 -or $hits -lt 0) { throw 'Invalid executable line in corrected coverage.' }
                $key = "${file}:$number"
                $lines[$key] = $lines[$key] -or $hits -gt 0
            }
        }
    } finally { $reader.Dispose() }
    return ,$lines
}

function Assert-WinUIRuntimeHost {
    if ($env:GITHUB_ACTIONS -ne 'true' -or $env:RUNNER_ENVIRONMENT -ne 'github-hosted' -or $env:RUNNER_OS -ne 'Windows') {
        throw 'Runtime coverage requires an ephemeral GitHub-hosted Windows runner; local/shared/self-hosted setup is refused.'
    }
    if ([Diagnostics.Process]::GetCurrentProcess().SessionId -eq 0) {
        throw 'Hosted runner is in session 0; graphical WinUI tests require an interactive desktop session.'
    }
    $identity = [Security.Principal.WindowsIdentity]::GetCurrent()
    $principal = [Security.Principal.WindowsPrincipal]::new($identity)
    if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
        throw 'Hosted test-package/certificate setup requires an administrator runner account; no elevation is attempted.'
    }
    foreach ($command in @('git','powershell.exe')) {
        if (-not (Get-Command $command -ErrorAction SilentlyContinue)) { throw "Required runtime tool is missing: $command" }
    }
}

function Invoke-WinUIRuntimeCoverage {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory)][string]$RepoRoot,
        [Parameter(Mandatory)][string]$OutputDir,
        [string[]]$Modules = @('Microsoft.ui.xaml.dll','Microsoft.UI.Xaml.Controls.dll'),
        [ValidateSet('DevTestSuite')][string]$TestSuite = 'DevTestSuite',
        [string]$TestFilter = '',
        [ValidateRange(1,240)][int]$TestTimeoutMinutes = 120
    )
    $ErrorActionPreference = 'Stop'
    New-Item -ItemType Directory -Force $OutputDir | Out-Null
    $OutputDir = (Resolve-Path $OutputDir).Path
    $RepoRoot = (Resolve-Path $RepoRoot).Path.TrimEnd('\')
    $errors = [Collections.Generic.List[string]]::new()
    $sessions = [Collections.Generic.List[object]]::new()
    $testRuns = [Collections.Generic.List[object]]::new()
    $moduleLines = @{}
    $combined = @{}
    $result = [ordered]@{
        schema = 2; status = 'unavailable'; scope = 'runtime'; mode = 'runtime'; stage = 'preflight'
        base = [string]$env:BASE_SHA; head = [string]$env:HEAD_SHA; revision = [string]$env:REVISION
        pr = [string]$env:PR_NUMBER; run = [string]$env:GITHUB_RUN_ID; attempt = [string]$env:GITHUB_RUN_ATTEMPT; sha = ''
        image = [string]$env:ImageVersion; osVersion = [Environment]::OSVersion.Version.ToString()
        flavor = 'x86chk'; modules = @(); testSuite = $TestSuite; testFilter = $TestFilter; policyHash = ''
        testPolicy = 'Desktop Integration; actual OS min/max; Ignore=True excluded; None/WPF/UAP/Win32Explicit; no retries'
        correctionPolicy = 'repository Repair-CodeCoverage; tracked controls/dxaml sources only; ETW/telemetry exclusion; file/line OR deduplication'
        setupPolicy = 'repository product setup and dependency installer; no Defender exclusion or process-name cleanup'
        tests = 0; passed = 0; failed = 0; skipped = 0; blocked = 0; notRun = 0; expectedTests = 0
        executable = 0; covered = 0; testCompletion = $false
        coverageTool = ''; moduleResults = @(); testRuns = @(); errors = @()
    }
    Push-Location $RepoRoot
    try {
        $result.sha = (& git rev-parse HEAD).Trim()
        if ($LASTEXITCODE -ne 0) { throw 'Cannot identify candidate revision.' }
        $result.modules = @(ConvertTo-WinUIRuntimeModules $Modules | ForEach-Object { $_ })
        $moduleFiles = @($result.modules | ForEach-Object { "$_.dll" })
        $result.policyHash = Get-WinUIRuntimePolicyHash -Modules $result.modules -TestSuite $TestSuite `
            -TestFilter $TestFilter -TestTimeoutMinutes $TestTimeoutMinutes
        # Check before any setup/build. This collection path must never configure the shared DevBox.
        Assert-WinUIRuntimeHost
        if (-not $result.image -or $result.attempt -notmatch '^[1-9]\d*$') {
            throw 'Hosted image version and GITHUB_RUN_ATTEMPT provenance are required.'
        }
        foreach ($name in 'ACTIONS_RUNTIME_TOKEN','ACTIONS_RUNTIME_URL','ACTIONS_RESULTS_URL',
            'ACTIONS_CACHE_URL','ACTIONS_ID_TOKEN_REQUEST_TOKEN','ACTIONS_ID_TOKEN_REQUEST_URL','GITHUB_TOKEN','GH_TOKEN') {
            Remove-Item "env:$name" -ErrorAction SilentlyContinue
        }
        if ($env:REVISION -notin @('base','head')) { throw 'REVISION must be base or head.' }
        $expected = if ($env:REVISION -eq 'base') { $env:BASE_SHA } else { $env:HEAD_SHA }
        if ($expected -notmatch '^[a-f0-9]{40}$' -or $result.sha -cne $expected) { throw 'Candidate is not the pinned revision.' }
        $tool = Get-ChildItem "${env:ProgramFiles}\Microsoft Visual Studio" -Recurse `
            -Filter Microsoft.CodeCoverage.Console.exe | Sort-Object { $_.VersionInfo.FileVersionRaw } | Select-Object -Last 1
        if (-not $tool) { throw 'Visual Studio Enterprise native coverage console is missing.' }
        $result.coverageTool = $tool.VersionInfo.FileVersion
        if (-not $result.coverageTool) { throw 'The native coverage tool has no verifiable version.' }
        $result.coverageToolPath = $tool.FullName
        $result.sessionId = [Diagnostics.Process]::GetCurrentProcess().SessionId
        $result.freeDiskGB = [math]::Round((Get-PSDrive -Name ([IO.Path]::GetPathRoot($RepoRoot).Substring(0,1))).Free / 1GB, 2)
        $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
        & $vswhere -all -format json | Set-Content "$OutputDir\visual-studio.json"
        if ($LASTEXITCODE -ne 0) { throw 'Cannot inventory the hosted Visual Studio installation.' }
        $result.stage = 'sdk-prerequisite'
        $result.sdkPrerequisite = Install-WinUIRuntimeSdkPrerequisite -OutputDir $OutputDir
        New-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Control\FileSystem' `
            -Name LongPathsEnabled -Value 1 -PropertyType DWord -Force | Out-Null
        $result.stage = 'initialization'
        & .\init.ps1 x86chk /nopgo /notitle *>&1 | Tee-Object "$OutputDir\init.log" | Write-Host
        if ($LASTEXITCODE -ne 0) { throw "Full runtime initialization failed: $LASTEXITCODE" }
        $env:_LINK_ = '/DEBUGTYPE:CV,FIXUP /INCREMENTAL:NO /PROFILE'
        # Default build.cmd target is prodtest, including compiler prerequisites, real product,
        # native external tests, controls and their API/interaction tests. No product-only shortcut.
        $result.stage = 'build'
        & .\initrun.ps1 -Flavor x86chk .\build.cmd /q /b /restore *>&1 | Tee-Object "$OutputDir\build.log" | Write-Host
        if ($LASTEXITCODE -ne 0) { throw "Full WinUI product/test build failed: $LASTEXITCODE" }
        $result.stage = 'payload'
        & .\test\CreateTestPayload.ps1 -Platform x86 -Configuration chk -Mode $TestSuite -Clean -Quiet *>&1 |
            Tee-Object "$OutputDir\payload.log" | Write-Host
        if ($LASTEXITCODE -ne 0) { throw "Real test payload creation failed: $LASTEXITCODE" }
        $payload = Join-Path $RepoRoot 'TestPayload\x86chk'
        . (Join-Path $RepoRoot 'Helix\common\test\TaefHangWatchdog.ps1')
        $hosts = @(
            @{ name = 'payload-root'; executable = "$payload\te.exe"; binaries = @(
                'Test\Microsoft.UI.Xaml.Tests.*.dll','Test\MUXControls.Test.dll','Test\IXMPTestApp.appx') },
            @{ name = 'controls-api'; executable = "$payload\Test\UnpackagedApps\MUXControlsTestApp\te.exe"; binaries = @(
                'Test\UnpackagedApps\MUXControlsTestApp\MUXControlsTestApp.dll') }
        )
        foreach ($hostEntry in $hosts) {
            if (-not (Test-Path $hostEntry.executable -PathType Leaf)) { throw "Missing suite executor: $($hostEntry.executable)" }
            foreach ($binary in $hostEntry.binaries) {
                if (-not (Test-Path (Join-Path $payload $binary))) { throw "Missing selected suite binary: $binary" }
            }
        }
        foreach ($required in @('Controls','Foundation','Framework')) {
            $binary = Join-Path $payload "Test\Microsoft.UI.Xaml.Tests.External.$required.dll"
            if (-not (Test-Path $binary -PathType Leaf)) { throw "Required native runtime test assembly is missing: $binary" }
        }
        # Reuse repository package setup without its broad machine-cleanup/Defender changes.
        # These actions and the temporary collector NULL DACL are confined by the hosted-only guard.
        Push-Location $payload
        try {
            $result.stage = 'test-setup'
            $env:HELIX_DISABLE_CRASH_DUMPS = 'True'
            & powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File `
                "$payload\TestPass-OneTimeMachineSetup.ps1" -Platform x86 *>&1 |
                Tee-Object "$OutputDir\setup.log" | Write-Host
            if ($LASTEXITCODE -ne 0) { throw "Repository runtime/certificate setup failed: $LASTEXITCODE" }
            & powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File `
                "$payload\Install-TestAppDependencies.ps1" -Platform x86 -PayloadRoot $payload *>&1 |
                Tee-Object "$OutputDir\dependencies.log" | Write-Host
            if ($LASTEXITCODE -ne 0) { throw "Repository AppX dependency setup failed: $LASTEXITCODE" }
        } finally { Pop-Location }
        $result.stage = 'discovery'
        $plan = @()
        foreach ($hostEntry in $hosts) {
            foreach ($hosting in @('None','WPF','UAP','Win32Explicit')) {
                $query = Get-WinUIRuntimeQuery -OSBuild ([Environment]::OSVersion.Version.Build) `
                    -HostingMode $hosting -TestFilter $TestFilter
                $arguments = @($hostEntry.binaries) + @('/list','/unicodeOutput:false',"/select:$query")
                if ($hosting -ne 'None') { $arguments += "/p:HostingMode=$hosting" }
                $stem = "$($hostEntry.name)-$hosting"
                $commandLine = ConvertTo-WinUITaefCommandLine $arguments
                Add-Content "$OutputDir\taef-command-lines.log" "$stem discovery: $($hostEntry.executable) $commandLine"
                $listed = Invoke-BoundedCommand -FilePath $hostEntry.executable `
                    -Arguments $commandLine -WorkingDirectory $payload `
                    -LogFilePath "$OutputDir\discovery-$stem.log" -TimeoutSeconds 180 -CaptureOutput
                $names = @(Get-WinUITaefNames $listed.OutputLines)
                if ($listed.ExitCode -ne 0 -or $listed.TimedOut -or $listed.PipeDrainTimedOut) {
                    throw "Real TAEF discovery failed: $stem (exit $($listed.ExitCode))."
                }
                if ($names.Count -eq 0) { continue }
                $plan += [pscustomobject]@{
                    name = $stem; executable = $hostEntry.executable; binaries = $hostEntry.binaries
                    hosting = $hosting; query = $query; expected = $names.Count; tests = $names
                }
                $result.expectedTests += $names.Count
            }
        }
        $plan | ConvertTo-Json -Depth 8 | Set-Content "$OutputDir\test-plan.json"
        if ($result.expectedTests -eq 0) { throw 'The explicit suite/filter selected no real tests.' }
        $originalHashes = @{}
        foreach ($module in $moduleFiles) {
            $copies = @(Get-ChildItem $payload -Recurse -Filter $module -File)
            if ($copies.Count -eq 0) { throw "Requested runtime module is missing: $module" }
            $hashes = @($copies | Get-FileHash | Select-Object -ExpandProperty Hash -Unique)
            if ($hashes.Count -ne 1) { throw "Payload has conflicting product binaries for $module." }
            $originalHashes[$module] = $hashes[0]
        }
        $result.stage = 'instrumentation'
        & "$RepoRoot\Helix\common\pipeline\coverage\Instrument-CoveragePayload.ps1" `
            -PayloadDir $payload -Modules $moduleFiles -CoverageToolPath $tool.FullName `
            -SymbolsSearchRoot "$RepoRoot\BuildOutput\bin\x86chk" *>&1 |
            Tee-Object "$OutputDir\instrument.log" | Write-Host
        foreach ($module in $moduleFiles) {
            $stem = [IO.Path]::GetFileNameWithoutExtension($module)
            $marker = Join-Path $payload "_coverage-instrumented-$stem.txt"
            $idFile = Join-Path $payload "_coverage-session-id-$stem.txt"
            if (-not (Test-Path $marker) -or -not (Test-Path $idFile)) { throw "Runtime module was not instrumented: $module" }
            $receipt = @(Get-Content $marker)
            $sid = (Get-Content $idFile -Raw).Trim()
            if ($receipt.Count -lt 2 -or $sid -notmatch '^[a-f0-9]{16}$' -or $receipt[0] -cne $sid -or $receipt[1] -eq $originalHashes[$module]) {
                throw "Invalid native instrumentation receipt: $module"
            }
            foreach ($copy in @(Get-ChildItem $payload -Recurse -Filter $module -File)) {
                if ((Get-FileHash $copy.FullName).Hash -ne $receipt[1]) { throw "Uninstrumented app-local runtime copy: $($copy.FullName)" }
            }
            $coverage = "$OutputDir\$stem.coverage"
            $collector = Start-Process -FilePath $tool.FullName -ArgumentList (ConvertTo-WinUICommandLine @(
                'collect','--server-mode','--session-id',$sid,'--output',$coverage)) `
                -PassThru -RedirectStandardOutput "$OutputDir\collector-$stem.log" `
                -RedirectStandardError "$OutputDir\collector-$stem.err"
            $sessions.Add([pscustomobject]@{ module = $stem; dll = $module; stem = $stem; sid = $sid; process = $collector; coverage = $coverage })
            $deadline = [DateTime]::UtcNow.AddSeconds(60)
            while (-not (Test-Path "\\.\pipe\CodeCoverage.pipe.$sid")) {
                if ($collector.HasExited -or [DateTime]::UtcNow -gt $deadline) { throw "Native collector did not open its pipe: $module" }
                Start-Sleep -Milliseconds 250
            }
            & "$RepoRoot\Helix\common\pipeline\coverage\Set-CoveragePipeAcl.ps1" -SessionId $sid
        }
        $result.stage = 'tests'
        try {
            foreach ($entry in $plan) {
                $arguments = @($entry.binaries) + @('/unicodeOutput:false','/enablewttlogging',
                    "/select:$($entry.query)","/outputFolder:$OutputDir\taef-$($entry.name)",'/testtimeout:00:30:00','/p:DisableErrorHandling')
                if ($entry.hosting -ne 'None') { $arguments += "/p:HostingMode=$($entry.hosting)" }
                $log = "$OutputDir\tests-$($entry.name).log"
                $commandLine = ConvertTo-WinUITaefCommandLine $arguments
                Add-Content "$OutputDir\taef-command-lines.log" "$($entry.name) execution: $($entry.executable) $commandLine"
                $run = Invoke-BoundedCommand -FilePath $entry.executable -Arguments $commandLine `
                    -WorkingDirectory $payload -LogFilePath $log -TimeoutSeconds ($TestTimeoutMinutes * 60)
                try {
                    $summary = Get-WinUITaefSummary -Text (Get-Content $log -Raw) -Expected $entry.expected
                    $result.tests += $summary.total
                    foreach ($field in @('passed','failed','skipped','blocked','notRun')) { $result[$field] += $summary.$field }
                    $testRuns.Add([pscustomobject]@{ name = $entry.name; expected = $entry.expected; exitCode = $run.ExitCode; summary = $summary })
                    if ($run.ExitCode -ne 0 -or $run.TimedOut -or $run.PipeDrainTimedOut) { $errors.Add("TAEF execution failed: $($entry.name), exit $($run.ExitCode).") }
                } catch {
                    $errors.Add("$($entry.name): $($_.Exception.Message)")
                }
            }
        } finally {
            foreach ($session in $sessions) {
                try {
                    & $tool.FullName shutdown $session.sid *>&1 | Tee-Object "$OutputDir\shutdown-$($session.stem).log" | Write-Host
                    if ($LASTEXITCODE -ne 0) { $errors.Add("Collector shutdown failed: $($session.module).") }
                    if (-not $session.process.WaitForExit(60000)) {
                        Stop-Process -Id $session.process.Id -ErrorAction SilentlyContinue
                        $errors.Add("Collector did not finish flushing: $($session.module).")
                    }
                } catch { $errors.Add("Collector shutdown threw for $($session.module): $($_.Exception.Message)") }
            }
        }
        $result.testCompletion = $result.tests -eq $result.expectedTests -and $result.failed -eq 0 -and `
            $result.blocked -eq 0 -and $result.notRun -eq 0 -and $result.skipped -eq 0
        if (-not $result.testCompletion) { $errors.Add('Selected suite did not complete successfully in full; coverage is unavailable.') }
        $result.stage = 'coverage-export'
        $trackedFile = "$OutputDir\tracked-files.txt"
        $tracked = @(& git ls-files)
        if ($LASTEXITCODE -ne 0) { throw 'Cannot identify tracked native sources.' }
        $tracked | Set-Content $trackedFile -Encoding utf8
        $trackedPaths = @{}
        foreach ($file in $tracked) { $trackedPaths[$file] = $file }
        foreach ($session in $sessions) {
            try {
                if (-not (Test-Path $session.coverage) -or (Get-Item $session.coverage).Length -eq 0) { throw 'Native coverage is missing or empty.' }
                $xml = "$OutputDir\$($session.stem).cobertura.xml"
                & $tool.FullName merge $session.coverage --output $xml --output-format cobertura *>&1 |
                    Tee-Object "$OutputDir\merge-$($session.stem).log" | Write-Host
                if ($LASTEXITCODE -ne 0) { throw 'Native coverage conversion failed.' }
                $corrected = "$OutputDir\corrected\$($session.stem)"
                & "$RepoRoot\Helix\common\pipeline\coverage\Repair-CodeCoverage.ps1" -InputCobertura $xml `
                    -OutputDir $corrected -SourceRoot $RepoRoot -TrackedFilesList $trackedFile `
                    -SourcesRootPattern (Get-WinUISourceRootPattern $RepoRoot) *>&1 |
                    Tee-Object "$OutputDir\correction-$($session.stem).log" | Write-Host
                $correctedFiles = @(Get-ChildItem $corrected -Recurse -Filter corrected.cobertura.xml -File)
                if ($correctedFiles.Count -ne 1) { throw 'Expected exactly one corrected product module from its independent collector.' }
                $lines = Read-WinUICorrectedLines -Path $correctedFiles[0].FullName `
                    -RepoRoot $RepoRoot -TrackedPaths $trackedPaths -ExpectedModule $session.module
                $covered = @($lines.Values | Where-Object { $_ }).Count
                if ($lines.Count -eq 0 -or $covered -eq 0) { throw 'No executable, actually executed tracked product lines were collected.' }
                $moduleLines[$session.module] = $lines
                foreach ($key in $lines.Keys) { $combined[$key] = $combined[$key] -or $lines[$key] }
                $result.moduleResults += @{ module = $session.module; executable = $lines.Count; covered = $covered; status = 'available' }
            } catch {
                $errors.Add("$($session.module): $($_.Exception.Message)")
                $result.moduleResults += @{ module = $session.module; status = 'unavailable'; error = $_.Exception.Message }
            }
        }
        $result.executable = $combined.Count
        $result.covered = @($combined.Values | Where-Object { $_ }).Count
        if ($moduleLines.Count -ne $result.modules.Count) { $errors.Add('One or more explicitly requested runtime modules have no complete coverage.') }
        if ($errors.Count -eq 0 -and $result.testCompletion -and $result.executable -gt 0) {
            $result.status = 'available'
            $result.stage = 'complete'
        }
    } catch {
        $errors.Add($_.Exception.Message)
    } finally {
        # Also clean up collectors when setup/startup fails before entering the test-run finally.
        foreach ($session in $sessions) {
            if (-not $session.process.HasExited) {
                try {
                    & $tool.FullName shutdown $session.sid *>&1 | Write-Host
                    if (-not $session.process.WaitForExit(30000)) { Stop-Process -Id $session.process.Id -ErrorAction SilentlyContinue }
                    $errors.Add("Collector required final recovery shutdown: $($session.module).")
                } catch { $errors.Add("Collector recovery failed for $($session.module): $($_.Exception.Message)") }
            }
        }
        if ($errors.Count -gt 0) { $result.status = 'unavailable' }
        $result.errors = @($errors.ToArray())
        $result.testRuns = @($testRuns.ToArray())
        $moduleLines | ConvertTo-Json -Depth 5 -Compress | Set-Content "$OutputDir\module-lines.json" -Encoding utf8
        $combined | ConvertTo-Json -Depth 3 -Compress | Set-Content "$OutputDir\production-lines.json" -Encoding utf8
        $result | ConvertTo-Json -Depth 10 | Set-Content "$OutputDir\result.json" -Encoding utf8
        $result | ConvertTo-Json -Depth 10 | Write-Host
        Pop-Location
    }
    if ($result.status -ne 'available') { throw "Runtime coverage unavailable: $($errors -join '; ')" }
}
