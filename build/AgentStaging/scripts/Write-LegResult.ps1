# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.
<#
.SYNOPSIS
Writes the agentic staging leg.json for one pipeline job, or merges job results into one leg.json per architecture.

.DESCRIPTION
leg.json schema (consumed by `python -m agentstaging validation-finish`):
  { arch, build: pass|fail|skipped, bvt: pass|fail|skipped, changeTests: pass|fail|none,
    failures: [{test, arch, signature, attempts, passes, message}],
    buildErrors: [{arch, file, line, message}], infraReason: "", flaky: [{test, arch, attempts, passes}] }

Job mode (-Kind build|bvt|changeTests|payload|check) writes a per-job fragment that also carries a `_meta` object
(kind, job id, attempt, tests run and, for changeTests, their reported names) and optionally uploads it as a build
artifact. Merge mode (-Kind merge) reads all fragments under -InputDir, keeps the latest attempt of each job and writes
<OutDir>\<arch>\leg.json plus <OutDir>\summary.json (with `changeTestsRun`, the reported names of the change tests that
ran). Any failure, missing expected result or infra problem makes the summary result 'fail'. Test results are expected
only when the whole Build stage succeeded. With -CheckJobOutcomes an otherwise passing run also fails when the build
timeline shows a job that failed, was canceled or was abandoned (a lost agent or shard publishes no fragment).
Windows PowerShell 5.1 compatible.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [ValidateSet('build', 'bvt', 'changeTests', 'payload', 'check', 'merge')]
    [string]$Kind,

    [string]$Arch = '',
    [string]$JobStatus = $env:AGENT_JOBSTATUS,
    [string]$JobName = $env:SYSTEM_JOBDISPLAYNAME,
    [string]$ResultsDir = '',
    [string]$SubResultsDir = '',
    [string]$OutFile = '',
    [string]$ArtifactName = '',
    [switch]$Publish,

    # payload: which test stage the payload was for. check: which leg field the check reports into.
    [ValidateSet('build', 'bvt', 'changeTests')]
    [string]$Field = 'build',
    [string]$CheckName = '',

    # merge mode
    [string]$InputDir = '',
    [string]$OutDir = '',
    [string[]]$Archs = @('x64fre', 'arm64fre'),
    [string[]]$TestArchs = @('x64fre', 'arm64fre'),
    [switch]$ExpectChangeTests,
    # Probes run only the failing tests: no BVT result is expected or required.
    [switch]$SkipBvt,
    # Read the job outcomes from the build timeline (needs SYSTEM_ACCESSTOKEN): a job that failed, was canceled or
    # was abandoned keeps the run from passing even when it published no leg.json (lost agent, lost shard).
    [switch]$CheckJobOutcomes,
    [switch]$FailOnFailure
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 2.0

function Split-List([string[]]$values)
{
    # Pipeline arguments arrive as one comma-separated string.
    @($values | ForEach-Object { $_ -split '[,;\s]+' } | Where-Object { $_ })
}

function Get-FailureSignature([string]$message)
{
    $lines = @($message -split "`n" | Where-Object { $_.Trim() })
    # A crashed test app is one failure whatever UI Automation call hits the dead app next: the signature is the crash
    # and its exception (with the HRESULT), not the follow-on error, which varies from run to run.
    $crash = [array]::FindIndex([string[]]$lines, [Predicate[string]]{ param($l) $l -match 'Test app has crashed' })
    $take = if ($crash -ge 0) { [Math]::Min($lines.Count, $crash + 2) } else { 3 }
    $text = ($lines | Select-Object -First $take) -join ' '
    # HRESULTs and exception codes (0x80004005, -2147467259) stay in the signature: two different error codes are two
    # different failures. Other numbers (values, counts, addresses, line numbers) are normalized.
    $codePattern = '(?i)\b0x[0-9a-f]{8}\b|-21474\d{5}\b'
    $codes = @([regex]::Matches($text, $codePattern) | ForEach-Object { $_.Value.ToLowerInvariant() })
    $text = [regex]::Replace($text, $codePattern, '<code>')
    $text = $text -replace '0x[0-9a-fA-F]+', '0x#' -replace '[0-9a-fA-F]{8}-([0-9a-fA-F]{4}-){3}[0-9a-fA-F]{12}', '<guid>'
    $text = $text -replace '[A-Za-z]:\\[^\s:]*', '<path>' -replace '\d+', '#' -replace '\s+', ' '
    foreach ($code in $codes) { $text = ([regex]'<code>').Replace($text, $code, 1) }
    $text = $text.Trim()
    if ($text.Length -gt 300) { $text = $text.Substring(0, 300) }
    $sha = [Security.Cryptography.SHA1]::Create()
    $hash = $sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($text))
    (-join ($hash | ForEach-Object { $_.ToString('x2') })).Substring(0, 12)
}

function Limit-Text([string]$text, [int]$max = 2000)
{
    if ($null -eq $text) { return '' }
    $text = $text.Trim()
    if ($text.Length -gt $max) { return $text.Substring(0, $max) + '...' }
    $text
}

function New-Leg([string]$arch)
{
    [ordered]@{
        arch        = $arch
        build       = 'skipped'
        bvt         = 'skipped'
        changeTests = 'none'
        failures    = @()
        buildErrors = @()
        infraReason = ''
        incomplete  = ''
        flaky       = @()
    }
}

function Get-SubResults([string]$fileName)
{
    if (-not $SubResultsDir -or -not (Test-Path -LiteralPath $SubResultsDir)) { return $null }
    $file = Get-ChildItem -LiteralPath $SubResultsDir -Recurse -Filter $fileName -File -ErrorAction SilentlyContinue | Select-Object -First 1
    if (-not $file) { return $null }
    try { Get-Content -LiteralPath $file.FullName -Raw | ConvertFrom-Json } catch { $null }
}

function Read-TestResults([string]$arch)
{
    $result = @{ failures = @(); flaky = @(); testsRun = 0; names = New-Object System.Collections.Generic.List[string] }
    if (-not $ResultsDir -or -not (Test-Path -LiteralPath $ResultsDir)) { return $result }
    foreach ($file in @(Get-ChildItem -LiteralPath $ResultsDir -Recurse -Filter 'testResults*.xml' -File -ErrorAction SilentlyContinue))
    {
        try { [xml]$doc = Get-Content -LiteralPath $file.FullName -Raw } catch { continue }
        foreach ($test in @($doc.SelectNodes('//test')))
        {
            $result.testsRun++
            $name = $test.GetAttribute('name')
            $result.names.Add($name)
            $outcome = $test.GetAttribute('result')
            $failureNode = $test.SelectSingleNode('failure/message')
            $reasonNode = $test.SelectSingleNode('reason')
            if ($outcome -eq 'Fail')
            {
                $message = if ($failureNode) { $failureNode.InnerText } else { '' }
                $attempts = 1
                $passes = 0
                if ($message.Trim() -match '^\S+_subresults\.json$')
                {
                    $sub = Get-SubResults $message.Trim()
                    if ($sub)
                    {
                        $attempts = @($sub.results).Count
                        $passes = @($sub.results | Where-Object { $_.outcome -eq 'Passed' }).Count
                        $message = (@($sub.errors) | Where-Object { $_ } | Select-Object -First 1)
                    }
                }
                $message = Limit-Text $message
                $result.failures += [ordered]@{
                    test      = $name
                    arch      = $arch
                    signature = Get-FailureSignature $message
                    attempts  = $attempts
                    passes    = $passes
                    message   = $message
                }
            }
            elseif ($outcome -eq 'Skip' -and $reasonNode -and $reasonNode.InnerText.Trim() -match '_subresults\.json$')
            {
                $sub = Get-SubResults $reasonNode.InnerText.Trim()
                $attempts = 0
                $passes = 0
                if ($sub)
                {
                    $attempts = @($sub.results).Count
                    $passes = @($sub.results | Where-Object { $_.outcome -eq 'Passed' }).Count
                }
                $result.flaky += [ordered]@{ test = $name; arch = $arch; attempts = $attempts; passes = $passes }
            }
        }
    }
    $result
}

function Get-Property($object, [string]$name)
{
    # Timeline JSON omits empty properties; strict mode throws on reading a missing one.
    if ($null -eq $object) { return $null }
    $property = $object.PSObject.Properties[$name]
    if ($property) { $property.Value } else { $null }
}

function Get-BuildTimeline
{
    $uri = "$($env:SYSTEM_COLLECTIONURI)$($env:SYSTEM_TEAMPROJECTID)/_apis/build/builds/$($env:BUILD_BUILDID)/timeline?api-version=7.1"
    Invoke-RestMethod -Uri $uri -Headers @{ Authorization = "Bearer $env:SYSTEM_ACCESSTOKEN" }
}

function Get-JobErrors([string]$arch)
{
    # Error issues logged by this job's tasks, from the build timeline (needs SYSTEM_ACCESSTOKEN).
    $errors = @()
    if (-not $env:SYSTEM_ACCESSTOKEN -or -not $env:SYSTEM_COLLECTIONURI -or -not $env:BUILD_BUILDID -or -not $env:SYSTEM_JOBID)
    {
        return $errors
    }
    try
    {
        $timeline = Get-BuildTimeline
        foreach ($record in @(Get-Property $timeline 'records' | Where-Object { (Get-Property $_ 'parentId') -eq $env:SYSTEM_JOBID }))
        {
            foreach ($issue in @(Get-Property $record 'issues' | Where-Object { (Get-Property $_ 'type') -eq 'error' }))
            {
                $file = ''
                $line = 0
                $data = Get-Property $issue 'data'
                if ($data)
                {
                    $sourcePath = Get-Property $data 'sourcepath'
                    if ($sourcePath) { $file = [string]$sourcePath }
                    [void][int]::TryParse([string](Get-Property $data 'linenumber'), [ref]$line)
                }
                $errors += [ordered]@{ arch = $arch; file = $file; line = $line; message = Limit-Text (Get-Property $issue 'message') 1000 }
                if ($errors.Count -ge 50) { return $errors }
            }
        }
    }
    catch
    {
        Write-Host "##vso[task.logissue type=warning]Could not read build errors from the timeline: $($_.Exception.Message)"
    }
    $errors
}

function Write-Json($object, [string]$path)
{
    $dir = Split-Path -Parent $path
    if ($dir) { New-Item -ItemType Directory -Force -Path $dir | Out-Null }
    $json = ConvertTo-Json -InputObject $object -Depth 8
    [IO.File]::WriteAllText($path, $json, (New-Object Text.UTF8Encoding($false)))
}

function Invoke-JobMode
{
    if (-not $Arch) { throw '-Arch is required' }
    if (-not $OutFile) { throw '-OutFile is required' }
    $leg = New-Leg $Arch
    $failed = $JobStatus -eq 'Failed'
    $canceled = $JobStatus -eq 'Canceled'
    $testsRun = 0
    $testNames = @()

    switch ($Kind)
    {
        'build'
        {
            if ($failed -or $canceled)
            {
                $leg.build = 'fail'
                $leg.buildErrors = @(Get-JobErrors $Arch)
                if ($canceled) { $leg.infraReason = "build job '$JobName' was canceled or timed out" }
                elseif ($env:STAGING_INFRA_REASON) { $leg.infraReason = $env:STAGING_INFRA_REASON }
                elseif ($leg.buildErrors.Count -eq 0)
                {
                    $leg.buildErrors = @([ordered]@{ arch = $Arch; file = ''; line = 0; message = "build job '$JobName' failed (see the job log)" })
                }
            }
            else { $leg.build = 'pass' }
        }
        { $_ -in 'bvt', 'changeTests' }
        {
            $tests = Read-TestResults $Arch
            $testsRun = $tests.testsRun
            # Probes check that every failing test ran in its host (reported names carry the host prefix).
            if ($Kind -eq 'changeTests') { $testNames = @($tests.names | Select-Object -Unique) }
            $leg.failures = @($tests.failures)
            $leg.flaky = @($tests.flaky)
            if ($leg.failures.Count -gt 0)
            {
                $leg[$Kind] = 'fail'
                # Failures recorded before a cancel (e.g. a timeout) are not the job's full result.
                if ($canceled) { $leg.incomplete = "$Kind job '$JobName' ended '$JobStatus'" }
            }
            elseif ($failed -or $canceled)
            {
                $leg[$Kind] = 'fail'
                $leg.infraReason = "$Kind job '$JobName' ended '$JobStatus' without test failures"
            }
            else { $leg[$Kind] = 'pass' }
        }
        'payload'
        {
            if (-not ($failed -or $canceled))
            {
                Write-Host 'Test payload job succeeded; no leg result to write.'
                return
            }
            $leg[$Field] = 'fail'
            $leg.infraReason = "test payload job '$JobName' for $Field ended '$JobStatus'"
        }
        'check'
        {
            $name = if ($CheckName) { $CheckName } else { $JobName }
            if ($failed -or $canceled)
            {
                $leg[$Field] = 'fail'
                if ($canceled) { $leg.infraReason = "check '$name' was canceled or timed out" }
                elseif ($Field -eq 'build')
                {
                    $leg.buildErrors = @(Get-JobErrors $Arch)
                    if ($leg.buildErrors.Count -eq 0)
                    {
                        $leg.buildErrors = @([ordered]@{ arch = $Arch; file = ''; line = 0; message = "$name failed (see the job log)" })
                    }
                }
                else
                {
                    $message = "$name failed (see the job log)"
                    $leg.failures = @([ordered]@{ test = $name; arch = $Arch; signature = Get-FailureSignature $message; attempts = 1; passes = 0; message = $message })
                }
            }
            else { $leg[$Field] = 'pass' }
        }
    }

    $leg['_meta'] = [ordered]@{
        kind     = $Kind
        field    = $(if ($Kind -in 'payload', 'check') { $Field } else { $Kind })
        job      = $JobName
        jobId    = $(if ($env:SYSTEM_JOBID) { $env:SYSTEM_JOBID } else { $JobName })
        attempt  = $(if ($env:SYSTEM_JOBATTEMPT) { [int]$env:SYSTEM_JOBATTEMPT } else { 1 })
        testsRun = $testsRun
        tests    = $testNames
        status   = $JobStatus
    }
    Write-Json $leg $OutFile
    Write-Host "Wrote $OutFile ($Kind, $Arch, status '$JobStatus')"
    if ($Publish)
    {
        $name = if ($ArtifactName) { $ArtifactName } else { "leg_$($Kind)_$($Arch)_$($leg['_meta'].jobId)_$($leg['_meta'].attempt)" }
        Write-Host "##vso[artifact.upload containerfolder=$name;artifactname=$name]$OutFile"
        # OneBranch container jobs reject ##vso[artifact.upload]; they publish $(ob_outputDirectory) as a drop_*
        # artifact instead, which the Finish/Record jobs also download (drop_*/staging-leg/**).
        if ($env:OB_OUTPUTDIRECTORY)
        {
            $dropDir = Join-Path $env:OB_OUTPUTDIRECTORY "staging-leg\$name"
            New-Item -ItemType Directory -Path $dropDir -Force | Out-Null
            Copy-Item -LiteralPath $OutFile -Destination (Join-Path $dropDir 'leg.json') -Force
            Write-Host "Copied to $dropDir for the OneBranch drop"
        }
    }
}

function Merge-Status([string[]]$values, [string]$empty)
{
    if ($values -contains 'fail') { return 'fail' }
    if ($values -contains 'pass') { return 'pass' }
    $empty
}

function Get-JobOutcomeReason([string[]]$Results = @('failed', 'canceled', 'abandoned'))
{
    # Returns an infra reason naming the jobs that failed, were canceled or were abandoned, or '' when all ended well.
    # Fails closed: a timeline that cannot be read is itself a reason.
    if (-not $env:SYSTEM_ACCESSTOKEN -or -not $env:SYSTEM_COLLECTIONURI -or -not $env:BUILD_BUILDID)
    {
        return 'could not check the job outcomes (no SYSTEM_ACCESSTOKEN for the build timeline)'
    }
    try { $timeline = Get-BuildTimeline }
    catch { return "could not read the job outcomes from the build timeline: $($_.Exception.Message)" }
    $bad = @(Get-Property $timeline 'records' | Where-Object {
            (Get-Property $_ 'type') -eq 'Job' -and (Get-Property $_ 'result') -in $Results } |
        ForEach-Object { "'$(Get-Property $_ 'name')' ($(Get-Property $_ 'result'))" } | Sort-Object -Unique)
    if ($bad.Count -eq 0) { return '' }
    "job(s) ended without passing: $($bad -join ', ')"
}

function Invoke-MergeMode
{
    if (-not $InputDir -or -not $OutDir) { throw '-InputDir and -OutDir are required for merge' }
    $allArchs = @(Split-List $Archs)
    $testArchs = Split-List $TestArchs
    $fragments = @()
    if (Test-Path -LiteralPath $InputDir)
    {
        foreach ($file in @(Get-ChildItem -LiteralPath $InputDir -Recurse -Filter 'leg.json' -File))
        {
            try { $fragments += (Get-Content -LiteralPath $file.FullName -Raw | ConvertFrom-Json) }
            catch { Write-Host "##vso[task.logissue type=warning]Ignoring unreadable $($file.FullName)" }
        }
    }

    # A rerun job uploads a new fragment; keep only the latest attempt of each job.
    $latest = @{}
    foreach ($fragment in $fragments)
    {
        $key = "$($fragment._meta.jobId)|$($fragment.arch)|$($fragment._meta.kind)"
        if (-not $latest.ContainsKey($key) -or [int]$fragment._meta.attempt -gt [int]$latest[$key]._meta.attempt)
        {
            $latest[$key] = $fragment
        }
    }
    $fragments = @($latest.Values)

    # The test stages run only when the whole Build stage succeeded (every architecture and every check): after any
    # build failure no test result is expected, so a missing one must not add an infra reason that hides the failure.
    $buildStageFailed = @($fragments | Where-Object {
            $_._meta.kind -eq 'check' -and ($_.build -eq 'fail' -or $_.bvt -eq 'fail' -or $_.changeTests -eq 'fail') }).Count -gt 0
    foreach ($arch in $allArchs)
    {
        if ((Merge-Status @($fragments | Where-Object { $_.arch -eq $arch } | ForEach-Object { $_.build }) 'skipped') -ne 'pass')
        {
            $buildStageFailed = $true
        }
    }

    $summary = [ordered]@{ result = 'pass'; legs = [ordered]@{} }
    foreach ($arch in $allArchs)
    {
        $mine = @($fragments | Where-Object { $_.arch -eq $arch })
        $leg = New-Leg $arch
        $leg.build = Merge-Status @($mine | ForEach-Object { $_.build }) 'skipped'
        $leg.bvt = Merge-Status @($mine | ForEach-Object { $_.bvt }) 'skipped'
        $leg.changeTests = Merge-Status @($mine | ForEach-Object { $_.changeTests }) 'none'
        $leg.failures = @($mine | ForEach-Object { @($_.failures) } | Where-Object { $_ })
        $leg.buildErrors = @($mine | ForEach-Object { @($_.buildErrors) } | Where-Object { $_ })
        $leg.flaky = @($mine | ForEach-Object { if ($_.PSObject.Properties['flaky']) { @($_.flaky) } } | Where-Object { $_ })
        $reasons = @($mine | ForEach-Object { $_.infraReason } | Where-Object { $_ })
        $leg.incomplete = (@($mine | ForEach-Object { if ($_.PSObject.Properties['incomplete']) { $_.incomplete } } |
                Where-Object { $_ } | Select-Object -Unique) -join '; ')

        $kinds = @($mine | ForEach-Object { $_._meta.kind })
        if ($kinds -notcontains 'build') { $reasons += "no build result for $arch" }
        if (-not $buildStageFailed -and $testArchs -contains $arch)
        {
            $expected = @()
            if (-not $SkipBvt) { $expected += 'bvt' }
            if ($ExpectChangeTests) { $expected += 'changeTests' }
            foreach ($stage in $expected)
            {
                $stageFragments = @($mine | Where-Object { $_._meta.field -eq $stage -and $_._meta.kind -ne 'check' })
                if ($stageFragments.Count -eq 0) { $reasons += "no $stage result for $arch"; continue }
                $ran = 0
                foreach ($f in $stageFragments) { $ran += [int]$f._meta.testsRun }
                $stageFailed = @($stageFragments | Where-Object { $_.$stage -eq 'fail' }).Count -gt 0
                if ($ran -eq 0 -and -not $stageFailed) { $reasons += "$stage selected no tests on $arch" }
            }
        }
        $leg.infraReason = (@($reasons | Select-Object -Unique) -join '; ')

        $summary.legs[$arch] = $leg
        $archFailed = $leg.build -ne 'pass' -or $leg.infraReason -or $leg.failures.Count -gt 0 -or $leg.buildErrors.Count -gt 0 -or
            $leg.changeTests -eq 'fail' -or (-not $SkipBvt -and $testArchs -contains $arch -and $leg.bvt -ne 'pass')
        if ($archFailed) { $summary.result = 'fail' }
    }

    # Surviving fragments do not prove every job ran: a lost agent or shard publishes nothing. Only an otherwise
    # passing run gets this reason, so it never hides a recorded build or test failure.
    if ($CheckJobOutcomes -and $summary.result -eq 'pass' -and $allArchs.Count -gt 0)
    {
        $reason = Get-JobOutcomeReason
        if ($reason)
        {
            $leg = $summary.legs[$allArchs[0]]
            $leg.infraReason = (@(@($leg.infraReason, $reason) | Where-Object { $_ }) -join '; ')
            $summary.result = 'fail'
        }
    }
    elseif ($CheckJobOutcomes -and $allArchs.Count -gt 0)
    {
        # A failing run still records jobs that did not finish (canceled, abandoned, unreadable timeline): its
        # failures are then not the full result, so they must not pass as known LKG failures.
        $summary.incompleteJobs = Get-JobOutcomeReason -Results 'canceled', 'abandoned'
    }

    foreach ($arch in $allArchs)
    {
        $leg = $summary.legs[$arch]
        Write-Json $leg (Join-Path $OutDir "$arch\leg.json")
        Write-Host "$arch : build=$($leg.build) bvt=$($leg.bvt) changeTests=$($leg.changeTests) failures=$($leg.failures.Count) infra='$($leg.infraReason)'"
    }
    # Tests the change-test jobs ran, as reported (a WPF or Win32Explicit host prefixes the name): a probe pass only
    # counts when every failing test is among them (`agentstaging probe-record --tests-run`).
    $summary.changeTestsRun = @($fragments | Where-Object { $_._meta.kind -eq 'changeTests' -and $_._meta.PSObject.Properties['tests'] } |
        ForEach-Object { @($_._meta.tests) } | Where-Object { $_ } | Select-Object -Unique)
    Write-Json $summary (Join-Path $OutDir 'summary.json')
    Write-Host "Staging run result: $($summary.result)"
    if ($FailOnFailure -and $summary.result -ne 'pass') { exit 1 }
}

if ($Kind -eq 'merge') { Invoke-MergeMode } else { Invoke-JobMode }
