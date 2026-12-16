# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.
#
# Merge-CodeCoverage.ps1 - Merge every per-slice, per-module .coverage file into corrected
# per-module and combined coverage reports.
#
# Runs in the MergeCodeCoverage job after every RunTests slice has published its
# coverage-<machine>-slice<n>-<ModuleStem>.coverage files. Steps:
#   1. One `merge` of all inputs -> raw Cobertura (one <package> per DLL) + merged.coverage (VS).
#   2. Repair-CodeCoverage.ps1 -> dedup by (file, line), per DLL and combined, and
#      published.cobertura.xml for the Code Coverage tab (one top-level folder per DLL). The raw
#      Cobertura's own totals are inflated by a duplicate-line defect in the merge engine and are
#      never reported. Only source files tracked in git under -RepoRoot (or, with -BinariesBuildId,
#      at the commit the binaries were built from) count: build output
#      (BuildOutput\, obj\), restored NuGet packages and files outside the repo are excluded from
#      every report and from the tab (listed in excluded-files.csv). ETW / telemetry code is left
#      out too (telemetry-only files in excluded-files.csv, ETW-guarded blocks, ETW / telemetry
#      statements and trace-only scope_exit declarations in excluded-lines.csv) unless -IncludeTelemetry.
#   3. New-CoverageHtmlReport.ps1 -> coverage-report.html with a Combined/MUX/MUXC drop-down.
#   4. Build-CoverageTreeReport.ps1 -> one standalone tree report per view, named
#      "<DLL> (build <BuildId>).html" (the date instead of the build id outside a pipeline).
#   5. Build-FunctionCoverage.ps1 -> function coverage (lambdas dropped, template instantiations
#      merged per definition): "Function coverage - <DLLs> (build <BuildId>).html" plus CSVs.
#
# EXPERIMENTAL QUALITY.

[CmdletBinding()]
param(
    # Root to search (recursively) for *.coverage files - usually the downloaded artifacts dir.
    [Parameter(Mandatory = $true)]
    [string]$InputDir,

    # Where to write the reports (published as the MergeCodeCoverage artifact).
    [Parameter(Mandatory = $true)]
    [string]$OutputDir,

    # Explicit tool path; auto-resolved (dotnet-coverage preferred here - merge is portable).
    [string]$CoverageToolPath = "",

    # Scratch folder for the raw (large, uncorrected) merged Cobertura. Kept out of $OutputDir so
    # it is not published.
    [string]$WorkDir = "",

    # Shape of published.cobertura.xml (see Repair-CodeCoverage.ps1).
    [ValidateSet('PerModuleFolders', 'Combined')]
    [string]$PublishLayout = 'PerModuleFolders',

    # Git checkout of the built sources; its `git ls-files` decides which source files count, and
    # its source text decides which ETW / telemetry code is left out (see -IncludeTelemetry).
    [string]$RepoRoot = $env:BUILD_SOURCESDIRECTORY,

    # Id of the build that produced the instrumented binaries and PDBs (the pipeline's
    # useBuildOutputFromBuildId). When it is another build, the file list and the ETW / telemetry
    # source text come from that build's source commit (checked out into a worktree of -RepoRoot)
    # rather than from -RepoRoot itself, so files renamed or deleted since that build still count.
    [string]$BinariesBuildId = '',

    # Count ETW / telemetry code like any other code. By default it is left out of every number
    # (Repair-CodeCoverage.ps1 / Build-FunctionCoverage.ps1 -SourceRoot).
    [switch]$IncludeTelemetry
)

$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot 'CoverageTools.ps1')

function Resolve-CoverageTool {
    param([string]$Explicit)
    if ($Explicit -and (Test-Path $Explicit)) { return $Explicit }
    $dc = Get-Command "dotnet-coverage" -ErrorAction SilentlyContinue
    if ($dc) { return $dc.Source }
    $vs = Get-ChildItem -Path @(
        "${env:ProgramFiles}\Microsoft Visual Studio",
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio"
    ) -Recurse -Filter "Microsoft.CodeCoverage.Console.exe" -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($vs) { return $vs.FullName }
    Write-Host "dotnet-coverage not found; installing the global tool..."
    & dotnet tool install --global dotnet-coverage --add-source https://api.nuget.org/v3/index.json --ignore-failed-sources | Write-Host
    $env:PATH = "$env:PATH;$env:USERPROFILE\.dotnet\tools"
    $dc = Get-Command "dotnet-coverage" -ErrorAction SilentlyContinue
    if ($dc) { return $dc.Source }
    throw "Could not find or install a code coverage tool."
}

# Runs git in $RepoRoot without letting its stderr turn into PowerShell errors (Windows PowerShell
# 5.1 does that under $ErrorActionPreference = 'Stop'). $Environment adds environment variables.
function Invoke-CoverageGit {
    param([string]$RepoRoot, [string[]]$Arguments, [hashtable]$Environment = @{})
    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = 'git'
    $psi.Arguments = (@('-c', 'core.quotepath=off', '-c', 'safe.directory=*', '-C', "`"$RepoRoot`"") + $Arguments) -join ' '
    $psi.UseShellExecute = $false
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true
    $psi.EnvironmentVariables['GIT_TERMINAL_PROMPT'] = '0'
    foreach ($name in $Environment.Keys) { $psi.EnvironmentVariables[$name] = $Environment[$name] }
    $process = [System.Diagnostics.Process]::Start($psi)
    $errTask = $process.StandardError.ReadToEndAsync()
    $out = $process.StandardOutput.ReadToEnd()
    $process.WaitForExit()
    [pscustomobject]@{ ExitCode = $process.ExitCode; Output = $out.Trim(); Error = $errTask.Result.Trim() }
}

# Returns a checkout of the commit build $BuildId was built from: $RepoRoot itself when that is
# its HEAD, otherwise a detached worktree of $RepoRoot at $Path (the commit is fetched if the
# checkout does not have it). Returns $null with a warning when that is not possible.
function Get-BuildSourceCheckout {
    param([string]$RepoRoot, [string]$BuildId, [string]$Path)
    try {
        if (-not $RepoRoot -or -not (Test-Path $RepoRoot)) { throw "no repository root" }
        if (-not $env:SYSTEM_ACCESSTOKEN) { throw "SYSTEM_ACCESSTOKEN is not set, so build $BuildId cannot be looked up" }
        $uri = "$($env:SYSTEM_COLLECTIONURI)$($env:SYSTEM_TEAMPROJECTID)/_apis/build/builds/$($BuildId)?api-version=7.1"
        $build = Invoke-RestMethod -Uri $uri -Headers @{ Authorization = "Bearer $env:SYSTEM_ACCESSTOKEN" } -UseBasicParsing
        $commit = [string]$build.sourceVersion
        if ($commit -notmatch '^[0-9a-fA-F]{40}$') { throw "build $BuildId has no source commit ('$commit')" }
        if ($env:BUILD_REPOSITORY_ID -and $build.repository.id -and $build.repository.id -ne $env:BUILD_REPOSITORY_ID) {
            throw "build $BuildId was built from another repository ($($build.repository.name))"
        }
        Write-Host "Build $BuildId supplied the instrumented binaries; it was built from commit $commit."

        $head = Invoke-CoverageGit -RepoRoot $RepoRoot -Arguments @('rev-parse', 'HEAD')
        if ($head.ExitCode -eq 0 -and $head.Output -eq $commit) { return $RepoRoot }

        if ((Invoke-CoverageGit -RepoRoot $RepoRoot -Arguments @('cat-file', '-e', "$commit^{commit}")).ExitCode -ne 0) {
            $auth = @{}
            if ($env:BUILD_REPOSITORY_PROVIDER -eq 'TfsGit') {
                # Through the environment rather than the command line, so the token stays out of the process arguments.
                $auth = @{ GIT_CONFIG_COUNT = '1'; GIT_CONFIG_KEY_0 = 'http.extraheader'; GIT_CONFIG_VALUE_0 = "AUTHORIZATION: bearer $env:SYSTEM_ACCESSTOKEN" }
            }
            Write-Host "Fetching commit $commit ..."
            $fetch = Invoke-CoverageGit -RepoRoot $RepoRoot -Arguments @('fetch', '--quiet', '--no-tags', '--depth=1', 'origin', $commit) -Environment $auth
            if ($fetch.ExitCode -ne 0) { throw "git fetch of $commit exited $($fetch.ExitCode): $($fetch.Error -replace '\s*\r?\n\s*', ' ')" }
        }

        if (Test-Path $Path) {
            Invoke-CoverageGit -RepoRoot $RepoRoot -Arguments @('worktree', 'remove', '--force', "`"$Path`"") | Out-Null
            if (Test-Path $Path) { Remove-Item -LiteralPath $Path -Recurse -Force }
        }
        Invoke-CoverageGit -RepoRoot $RepoRoot -Arguments @('worktree', 'prune') | Out-Null
        $add = Invoke-CoverageGit -RepoRoot $RepoRoot -Arguments @('worktree', 'add', '--detach', "`"$Path`"", $commit)
        if ($add.ExitCode -ne 0) { throw "git worktree add of $commit exited $($add.ExitCode): $($add.Error -replace '\s*\r?\n\s*', ' ')" }
        Write-Host "Checked out commit $commit at $Path."
        return $Path
    }
    catch {
        Write-Host "##vso[task.logissue type=warning]Could not check out the sources of build $BuildId, which supplied the instrumented binaries ($($_.Exception.Message)). Using $RepoRoot instead: files renamed or deleted since that build are left out of the reports, and ETW / telemetry code is decided from this checkout's source text."
        return $null
    }
}

$files = @(Get-ChildItem -Path $InputDir -Recurse -Filter "*.coverage" -ErrorAction SilentlyContinue |
           Where-Object { $_.Length -gt 0 } | ForEach-Object { $_.FullName })

Write-Host "Found $($files.Count) coverage file(s) under $InputDir."
if ($files.Count -eq 0) {
    Write-Host "##vso[task.logissue type=warning]No .coverage files found to merge."
    Write-Host "Nothing to merge; exiting without a report."
    exit 0
}
$files | ForEach-Object { Write-Host "  $_" }

$covTool = Resolve-CoverageTool -Explicit $CoverageToolPath
Write-Host "Coverage tool: $covTool"

if (-not $WorkDir) {
    $tempRoot = if ($env:AGENT_TEMPDIRECTORY) { $env:AGENT_TEMPDIRECTORY } else { $env:TEMP }
    $WorkDir = Join-Path $tempRoot "CodeCoverageMerge"
}
New-Item -ItemType Directory $OutputDir -Force | Out-Null
New-Item -ItemType Directory $WorkDir -Force | Out-Null
$rawCobertura = Join-Path $WorkDir "merged.raw.cobertura.xml"
$coverageOut  = Join-Path $OutputDir "merged.coverage"

Write-Host "`nMerging to raw Cobertura: $rawCobertura"
& $covTool merge @files -o $rawCobertura -f cobertura | Write-Host
if ($LASTEXITCODE -ne 0) { throw "Cobertura merge failed (exit $LASTEXITCODE)." }

Write-Host "Merging to binary .coverage (open in Visual Studio): $coverageOut"
& $covTool merge @files -o $coverageOut -f coverage | Write-Host
if ($LASTEXITCODE -ne 0) { throw "Binary merge failed (exit $LASTEXITCODE)." }

Write-Host ""
# Only source files tracked in git count (see the header). Without a git file list the reports
# still exclude build output, NuGet packages and files outside the sources root.
$builtSourceRoot = $RepoRoot
$builtWorktree = $null
if ($BinariesBuildId -match '^\d+$' -and $BinariesBuildId -ne $env:BUILD_BUILDID) {
    $checkout = Get-BuildSourceCheckout -RepoRoot $RepoRoot -BuildId $BinariesBuildId -Path (Join-Path $WorkDir 'BuiltSources')
    if ($checkout) { $builtSourceRoot = $checkout }
    if ($checkout -and $checkout -ne $RepoRoot) { $builtWorktree = $checkout }
}
$trackedFilesList = ''
$trackedFiles = Get-CoverageTrackedFile -RepoRoot $builtSourceRoot
if ($trackedFiles) {
    $trackedFilesList = Join-Path $WorkDir 'tracked-files.txt'
    [System.IO.File]::WriteAllLines($trackedFilesList, [string[]]$trackedFiles, (New-Object System.Text.UTF8Encoding($false)))
}
# ETW / telemetry code is decided from the checkout's source text, so it needs the git checkout.
$sourceRoot = if ($trackedFiles -and -not $IncludeTelemetry) { $builtSourceRoot } else { '' }
& (Join-Path $PSScriptRoot "Repair-CodeCoverage.ps1") -InputCobertura $rawCobertura -OutputDir $OutputDir -PublishLayout $PublishLayout -TrackedFilesList $trackedFilesList -SourceRoot $sourceRoot

# Piped through ForEach-Object so Windows PowerShell 5.1 still yields one item per view.
$views = @((Get-Content (Join-Path $OutputDir 'coverage-summary.json') -Raw | ConvertFrom-Json) | ForEach-Object { $_ })
foreach ($v in $views) {
    if ([long]$v.TotalLines -le 0) {
        # An instrumented-but-never-hit module still has real line counts; zero lines means the
        # module was never successfully instrumented.
        Write-Host "##vso[task.logissue type=warning]Coverage for '$($v.Label)' contains no lines at all - it was almost certainly never successfully instrumented. Check the instrumentation step in CreateTestPayload."
    }
}

$subtitle = if ($env:BUILD_BUILDNUMBER) { "Build $($env:BUILD_BUILDNUMBER) ($($env:BUILD_BUILDID)) - $($env:BUILD_SOURCEBRANCHNAME)" } else { "" }
$filterNote = if ($trackedFilesList) { 'only source files tracked in git' } else { 'excluding build output, NuGet packages and files outside the sources root' }
if ($sourceRoot) { $filterNote += ', without ETW/telemetry code' }
$subtitle = (@($subtitle, "Line coverage of $filterNote (see excluded-files.csv and excluded-lines.csv)") | Where-Object { $_ }) -join ' - '
Write-Host ""
& (Join-Path $PSScriptRoot "New-CoverageHtmlReport.ps1") -ReportDir $OutputDir -Subtitle $subtitle

# One standalone tree report per view, named after what it measures plus the build id (or the
# date when run outside a pipeline), e.g. "Microsoft.ui.xaml.dll (build <BuildId>).html".
# Best-effort: a rendering problem must not cost us the merged data or the Code Coverage tab.
$reportStamp = if ($env:BUILD_BUILDID) { "build $($env:BUILD_BUILDID)" } else { Get-Date -Format 'yyyy-MM-dd' }
$treeReports = @()
foreach ($v in $views) {
    $dlls = @($v.InstrumentedModules)
    $what = if ($v.View -eq 'Combined') { "Combined - $($dlls -join ' + ')" } else { $dlls -join ', ' }
    $reportName = "$what ($reportStamp)"
    $fileName = ($reportName -replace '[\\/:*?"<>|]', '_') + '.html'
    try {
        Write-Host ""
        & (Join-Path $PSScriptRoot "Build-CoverageTreeReport.ps1") `
            -InputCsv (Join-Path $OutputDir $v.PerFileCsv) `
            -InputSummaryJson (Join-Path $OutputDir (Join-Path (Split-Path $v.PerFileCsv -Parent) 'corrected-summary.json')) `
            -OutputDir $OutputDir `
            -OutputFileName $fileName `
            -Title $reportName `
            -ModuleNames $dlls
        $treeReports += $fileName
    }
    catch {
        Write-Host "##vso[task.logissue type=warning]Could not render the coverage tree report for '$($v.Label)': $($_.Exception.Message)"
    }
}

# Function coverage report. Best-effort like the tree reports: the line reports and the tab stay intact.
$moduleDlls = @($views | Where-Object { $_.View -ne 'Combined' } | ForEach-Object { @($_.InstrumentedModules) })
$functionReportName = "Function coverage - $($moduleDlls -join ' + ') ($reportStamp)"
$functionReport = $null
try {
    Write-Host ""
    & (Join-Path $PSScriptRoot "Build-FunctionCoverage.ps1") `
        -InputCobertura $rawCobertura `
        -OutputDir $OutputDir `
        -TrackedFilesList $trackedFilesList `
        -SourceRoot $sourceRoot `
        -ReportName $functionReportName
    $functionReport = ($functionReportName -replace '[\\/:*?"<>|]', '_') + '.html'
}
catch {
    Write-Host "##vso[task.logissue type=warning]Could not build the function coverage report: $($_.Exception.Message)"
}

if ($builtWorktree) {
    Invoke-CoverageGit -RepoRoot $RepoRoot -Arguments @('worktree', 'remove', '--force', "`"$builtWorktree`"") | Out-Null
}

# (No ##vso[task.uploadsummary] build-summary table: OneBranch blocks that logging command in
# this job - "not allowed in this step due to policy restrictions".)
Write-Host "`nReports in $($OutputDir):"
Write-Host "  published.cobertura.xml  (Code Coverage tab: one top-level folder per DLL)"
Write-Host "  coverage-report.html     (line coverage; drop-down: Combined / each DLL)"
foreach ($t in $treeReports) { Write-Host "  $t  (line coverage tree report for one view)" }
if ($functionReport) {
    Write-Host "  $functionReport  (function coverage; template instantiations merged)"
    Write-Host "  function-coverage.csv, function-instantiations.csv, function-coverage-summary.json"
}
Write-Host "  coverage-summary.csv     (one row per view)"
Write-Host "  excluded-files.csv       (source files left out of every report, with the reason)"
Write-Host "  excluded-lines.csv       (ETW/telemetry lines left out of files that are otherwise kept)"
Write-Host "  <Module>\, Combined\     (per-file CSVs, summaries, per-DLL Cobertura with real paths)"
Write-Host "  merged.coverage          (binary, unfiltered, for Visual Studio)"
