# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.
#
# CoverageTools.ps1 - Dot-source this to load the shared coverage helpers:
#   * the C# types in CoverageTools.cs (WinUICoverage.*), compiled once per session;
#   * Get-CoverageTrackedFile, which lists the files tracked in git under a checkout;
#   * New-CoverageTelemetryFilter, which leaves ETW / telemetry code out of the numbers.
#
# Coverage reports only count source files tracked in git: build output (BuildOutput\, obj\),
# restored NuGet packages and files outside the repository are excluded. With a source checkout,
# ETW / telemetry code is excluded too.
#
# EXPERIMENTAL QUALITY.

if (-not ('WinUICoverage.FunctionCoverage' -as [type])) {
    $coverageToolsSource = Join-Path $PSScriptRoot 'CoverageTools.cs'
    if ($PSVersionTable.PSEdition -eq 'Core') {
        Add-Type -Path $coverageToolsSource
    } else {
        Add-Type -Path $coverageToolsSource -ReferencedAssemblies System.Xml, System.Core
    }
}

# Returns the repo-relative paths ('/' separators) of every file tracked in git under $RepoRoot,
# or $null (with a warning) when git is unavailable or the folder is not a git checkout. Callers
# then fall back to CoverageFileFilter's path rules.
function Get-CoverageTrackedFile {
    param([string]$RepoRoot)

    if (-not $RepoRoot -or -not (Test-Path $RepoRoot)) {
        Write-Host "##vso[task.logissue type=warning]No repository root to list tracked files from; coverage reports fall back to excluding only build output, NuGet packages and files outside the sources root."
        return $null
    }
    try {
        $psi = New-Object System.Diagnostics.ProcessStartInfo
        $psi.FileName = 'git'
        # -z avoids path quoting; safe.directory: the build container's user may not own the checkout.
        $psi.Arguments = "-c core.quotepath=off -c safe.directory=* -C `"$RepoRoot`" ls-files -z"
        $psi.UseShellExecute = $false
        $psi.RedirectStandardOutput = $true
        $psi.RedirectStandardError = $true
        $psi.StandardOutputEncoding = [System.Text.Encoding]::UTF8
        $process = [System.Diagnostics.Process]::Start($psi)
        $errTask = $process.StandardError.ReadToEndAsync()
        $out = $process.StandardOutput.ReadToEnd()
        $process.WaitForExit()
        if ($process.ExitCode -ne 0) { throw "git ls-files exited $($process.ExitCode): $($errTask.Result.Trim())" }
        $files = @($out.Split([char]0) | Where-Object { $_ })
        if ($files.Count -eq 0) { throw "git ls-files returned no files." }
        Write-Host "Coverage file filter: $($files.Count) files tracked in git under $RepoRoot."
        return , $files
    }
    catch {
        Write-Host "##vso[task.logissue type=warning]Could not list files tracked in git ($($_.Exception.Message)); coverage reports fall back to excluding only build output, NuGet packages and files outside the sources root."
        return $null
    }
}

# Returns the WinUICoverage.TelemetryFilter that leaves ETW / telemetry code out of the coverage
# numbers, or $null when there is no source checkout to read. $TrackedFiles (repo-relative paths)
# supplies the ETW manifests (*.man) whose event symbols name the Trace<Event>(...) calls.
function New-CoverageTelemetryFilter {
    param([string]$SourceRoot, [string[]]$TrackedFiles, $FileFilter)

    if (-not $SourceRoot) { return $null }
    if (-not (Test-Path $SourceRoot)) {
        Write-Host "##vso[task.logissue type=warning]Source root '$SourceRoot' not found; ETW/telemetry code is not excluded from coverage."
        return $null
    }
    $manifests = @($TrackedFiles | Where-Object { $_ -match '\.man$' })
    $filter = [WinUICoverage.TelemetryFilter]::new($SourceRoot, [string[]]$manifests, $FileFilter)
    Write-Host "Telemetry filter: ETW/telemetry code excluded (sources: $SourceRoot; $($filter.EventCount) ETW events from $($manifests.Count) manifest(s))."
    return $filter
}
