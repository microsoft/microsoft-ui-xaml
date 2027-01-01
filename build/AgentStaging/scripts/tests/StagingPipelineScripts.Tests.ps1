$scripts = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$writeLeg = Join-Path $scripts 'Write-LegResult.ps1'
$setPlan = Join-Path $scripts 'Set-PlanOutputs.ps1'
$gatekeeperToken = Join-Path $scripts 'Get-GatekeeperToken.ps1'

function Use-Env([hashtable]$vars, [scriptblock]$body)
{
    # Sets environment variables (a $null value removes one) for $body and restores them afterwards.
    $saved = @{}
    foreach ($name in $vars.Keys)
    {
        $saved[$name] = [Environment]::GetEnvironmentVariable($name)
        [Environment]::SetEnvironmentVariable($name, $vars[$name])
    }
    try { . $body }
    finally { foreach ($name in $saved.Keys) { [Environment]::SetEnvironmentVariable($name, $saved[$name]) } }
}

Describe 'Set-PlanOutputs' {
    It 'turns test names and TAEF expressions into one OR query' {
        $out = & $setPlan -Selectors "A.B.C;@Name='*NumberBox*'" -NoOutput 6>$null
        $out.changeTestsQuery | Should Be "(@Name='A.B.C' OR (@Name='*NumberBox*'))"
        $out.changeTests | Should Be 'true'
    }

    It 'falls back to the window tests and honors run=false' {
        $plan = Join-Path $TestDrive 'plan.json'
        '{"run": false, "window": [{"sha": "1", "tests": ["X.Y"]}]}' | Set-Content $plan
        $out = & $setPlan -PlanFile $plan -NoOutput 6>$null
        $out.run | Should Be $false
        $out.changeTests | Should Be 'false'
        $out.changeTestsQuery | Should Be "(@Name='X.Y')"
    }
}

Describe 'Write-LegResult merge' {
    function New-Fragment($dir, $arch, $kind, $fields, $testsRun = 1, $attempt = 1, $jobId = $null)
    {
        if (-not $jobId) { $jobId = [guid]::NewGuid().ToString() }
        $leg = [ordered]@{ arch = $arch; build = 'skipped'; bvt = 'skipped'; changeTests = 'none'; failures = @(); buildErrors = @(); infraReason = ''; flaky = @() }
        foreach ($k in $fields.Keys) { $leg[$k] = $fields[$k] }
        $field = $kind
        if ($fields.Contains('_field')) { $field = $fields['_field']; $leg.Remove('_field') }
        $leg['_meta'] = [ordered]@{ kind = $kind; field = $field; job = $kind; jobId = $jobId; attempt = $attempt; testsRun = $testsRun; status = 'Succeeded' }
        $path = Join-Path $dir "$([guid]::NewGuid())\leg.json"
        New-Item -ItemType Directory -Force -Path (Split-Path $path) | Out-Null
        ConvertTo-Json $leg -Depth 5 | Set-Content $path
    }

    It 'passes when every expected leg passed' {
        $in = Join-Path $TestDrive 'pass-in'
        New-Fragment $in 'x64fre' 'build' @{ build = 'pass' }
        New-Fragment $in 'x64fre' 'bvt' @{ bvt = 'pass' }
        New-Fragment $in 'arm64fre' 'build' @{ build = 'pass' }
        New-Fragment $in 'arm64fre' 'bvt' @{ bvt = 'pass' }
        $out = Join-Path $TestDrive 'pass-out'
        & $writeLeg -Kind merge -InputDir $in -OutDir $out -Archs 'x64fre,arm64fre' -TestArchs 'x64fre,arm64fre' 6>$null
        (Get-Content (Join-Path $out 'summary.json') -Raw | ConvertFrom-Json).result | Should Be 'pass'
        (Get-Content (Join-Path $out 'arm64fre\leg.json') -Raw | ConvertFrom-Json).bvt | Should Be 'pass'
    }

    It 'fails when a BVT selected no tests or a test leg is missing' {
        $in = Join-Path $TestDrive 'empty-in'
        New-Fragment $in 'x64fre' 'build' @{ build = 'pass' }
        New-Fragment $in 'x64fre' 'bvt' @{ bvt = 'pass' } 0
        New-Fragment $in 'arm64fre' 'build' @{ build = 'pass' }
        $out = Join-Path $TestDrive 'empty-out'
        & $writeLeg -Kind merge -InputDir $in -OutDir $out -Archs 'x64fre,arm64fre' -TestArchs 'x64fre,arm64fre' 6>$null
        (Get-Content (Join-Path $out 'summary.json') -Raw | ConvertFrom-Json).result | Should Be 'fail'
        (Get-Content (Join-Path $out 'x64fre\leg.json') -Raw | ConvertFrom-Json).infraReason | Should Match 'selected no tests'
        (Get-Content (Join-Path $out 'arm64fre\leg.json') -Raw | ConvertFrom-Json).infraReason | Should Match 'no bvt result'
    }

    It 'keeps only the latest attempt of a rerun job' {
        $in = Join-Path $TestDrive 'retry-in'
        New-Fragment $in 'x64fre' 'build' @{ build = 'pass' }
        New-Fragment $in 'x64fre' 'bvt' @{ bvt = 'fail'; infraReason = 'canceled' } 1 1 'job-1'
        New-Fragment $in 'x64fre' 'bvt' @{ bvt = 'pass' } 5 2 'job-1'
        $out = Join-Path $TestDrive 'retry-out'
        & $writeLeg -Kind merge -InputDir $in -OutDir $out -Archs 'x64fre' -TestArchs 'x64fre' 6>$null
        (Get-Content (Join-Path $out 'summary.json') -Raw | ConvertFrom-Json).result | Should Be 'pass'
    }

    It 'does not expect tests on an architecture whose build failed' {
        $in = Join-Path $TestDrive 'build-in'
        New-Fragment $in 'arm64fre' 'build' @{ build = 'fail' }
        $out = Join-Path $TestDrive 'build-out'
        & $writeLeg -Kind merge -InputDir $in -OutDir $out -Archs 'arm64fre' -TestArchs 'arm64fre' -ExpectChangeTests 6>$null
        $leg = Get-Content (Join-Path $out 'arm64fre\leg.json') -Raw | ConvertFrom-Json
        $leg.build | Should Be 'fail'
        $leg.infraReason | Should Be ''
    }

    It 'expects only change tests for a probe (-SkipBvt)' {
        $in = Join-Path $TestDrive 'probe-in'
        New-Fragment $in 'x64fre' 'build' @{ build = 'pass' }
        New-Fragment $in 'x64fre' 'changeTests' @{ changeTests = 'pass' } 3
        $out = Join-Path $TestDrive 'probe-out'
        & $writeLeg -Kind merge -InputDir $in -OutDir $out -Archs 'x64fre' -TestArchs 'x64fre' -ExpectChangeTests -SkipBvt 6>$null
        (Get-Content (Join-Path $out 'summary.json') -Raw | ConvertFrom-Json).result | Should Be 'pass'
        (Get-Content (Join-Path $out 'x64fre\leg.json') -Raw | ConvertFrom-Json).infraReason | Should Be ''
    }

    It 'lists the reported names of the change tests that ran, with their host prefix' {
        $in = Join-Path $TestDrive 'names-in'
        $results = Join-Path $TestDrive 'names-results'
        New-Item -ItemType Directory -Force -Path $results | Out-Null
        '<assemblies><assembly><collection><test name="WPF.N::Tests::A" result="Pass" /><test name="M.Tests.B" result="Pass" /><test name="M.Tests.B" result="Pass" /></collection></assembly></assemblies>' |
            Set-Content (Join-Path $results 'testResults.xml')
        New-Fragment $in 'x64fre' 'build' @{ build = 'pass' }
        & $writeLeg -Kind changeTests -Arch x64fre -JobStatus Succeeded -JobName Probe -ResultsDir $results -OutFile (Join-Path $in 'tests\leg.json') 6>$null
        $out = Join-Path $TestDrive 'names-out'
        & $writeLeg -Kind merge -InputDir $in -OutDir $out -Archs 'x64fre' -TestArchs 'x64fre' -ExpectChangeTests -SkipBvt 6>$null
        $summary = Get-Content (Join-Path $out 'summary.json') -Raw | ConvertFrom-Json
        $summary.result | Should Be 'pass'
        (@($summary.changeTestsRun) -join ';') | Should Be 'WPF.N::Tests::A;M.Tests.B'
    }

    It 'marks a canceled change-test job that recorded failures as incomplete and keeps HRESULTs in signatures' {
        $results = Join-Path $TestDrive 'cancel-results'
        New-Item -ItemType Directory -Force -Path $results | Out-Null
        '<assemblies><assembly><collection><test name="T::a" result="Fail"><failure><message>Verify: AreEqual(0, -2147467259) at line 12</message></failure></test><test name="T::b" result="Fail"><failure><message>Verify: AreEqual(0, -2147024809) at line 40</message></failure></test></collection></assembly></assemblies>' |
            Set-Content (Join-Path $results 'testResults.xml')
        $leg = Join-Path $TestDrive 'cancel\leg.json'
        & $writeLeg -Kind changeTests -Arch x64fre -JobStatus Canceled -JobName RunDev_x64fre -ResultsDir $results -OutFile $leg 6>$null
        $json = Get-Content $leg -Raw | ConvertFrom-Json
        $json.incomplete | Should Be "changeTests job 'RunDev_x64fre' ended 'Canceled'"
        $json.infraReason | Should Be ''
        # Two different HRESULTs are two different failures even though line numbers are normalized.
        @($json.failures)[0].signature | Should Not Be @($json.failures)[1].signature
    }

    It 'signs a crashed test app by the crash, not by the follow-on UI Automation error' {
        $results = Join-Path $TestDrive 'crash-results'
        New-Item -ItemType Directory -Force -Path $results | Out-Null
        $crash = '[Error]: Test app has crashed! This will likely be the root cause.&#xA;[Error]: Exception from app: Application Unhandled Exception. HRESULT: -2147221231&#xA;'
        ('<assemblies><assembly><collection>' +
            "<test name=`"T::a`" result=`"Fail`"><failure><message>$crash[Error]: System.NullReferenceException at TogglePattern.get_ToggleState()</message></failure></test>" +
            "<test name=`"T::b`" result=`"Fail`"><failure><message>$crash[Error]: COMException (0x80040201) at IUIAutomationElement.GetCurrentPattern</message></failure></test>" +
            "<test name=`"T::c`" result=`"Fail`"><failure><message>[Error]: Test app has crashed! x&#xA;[Error]: Exception from app: Application Unhandled Exception. HRESULT: -2147024809&#xA;[Error]: y</message></failure></test>" +
            '</collection></assembly></assemblies>') | Set-Content (Join-Path $results 'testResults.xml')
        $leg = Join-Path $TestDrive 'crash\leg.json'
        & $writeLeg -Kind changeTests -Arch x64fre -JobStatus Failed -JobName RunDev_x64fre -ResultsDir $results -OutFile $leg 6>$null
        $failures = @((Get-Content $leg -Raw | ConvertFrom-Json).failures)
        $failures[0].signature | Should Be $failures[1].signature
        $failures[2].signature | Should Not Be $failures[0].signature
    }

    It 'expects no tests on any architecture when another architecture or a check failed the Build stage' {
        $in = Join-Path $TestDrive 'stage-in'
        New-Fragment $in 'x64fre' 'build' @{ build = 'pass' }
        New-Fragment $in 'arm64fre' 'build' @{ build = 'fail'; buildErrors = @(@{ arch = 'arm64fre'; file = 'a.cpp'; line = 1; message = 'error C2065' }) }
        $out = Join-Path $TestDrive 'stage-out'
        & $writeLeg -Kind merge -InputDir $in -OutDir $out -Archs 'x64fre,arm64fre' -TestArchs 'x64fre' 6>$null
        (Get-Content (Join-Path $out 'summary.json') -Raw | ConvertFrom-Json).result | Should Be 'fail'
        (Get-Content (Join-Path $out 'x64fre\leg.json') -Raw | ConvertFrom-Json).infraReason | Should Be ''

        $in = Join-Path $TestDrive 'check-in'
        New-Fragment $in 'x64fre' 'build' @{ build = 'pass' }
        New-Fragment $in 'x64fre' 'check' @{ bvt = 'fail'; _field = 'bvt' }
        $out = Join-Path $TestDrive 'check-out'
        & $writeLeg -Kind merge -InputDir $in -OutDir $out -Archs 'x64fre' -TestArchs 'x64fre' 6>$null
        (Get-Content (Join-Path $out 'x64fre\leg.json') -Raw | ConvertFrom-Json).infraReason | Should Be ''
    }

    Context 'job outcomes (-CheckJobOutcomes)' {
        $in = Join-Path $TestDrive 'jobs-in'
        New-Fragment $in 'x64fre' 'build' @{ build = 'pass' }
        New-Fragment $in 'x64fre' 'bvt' @{ bvt = 'pass' } 5
        $timelineEnv = @{ SYSTEM_ACCESSTOKEN = 'token'; SYSTEM_COLLECTIONURI = 'https://example.invalid/'; BUILD_BUILDID = '1' }

        It 'fails an otherwise passing run when a job ended without passing, even without a fragment' {
            Mock Invoke-RestMethod { [pscustomobject]@{ records = @(
                        [pscustomobject]@{ type = 'Job'; name = 'RunDev_x64fre'; result = 'succeeded' },
                        [pscustomobject]@{ type = 'Job'; name = 'RunDev_x64fre'; result = 'canceled' },
                        [pscustomobject]@{ type = 'Task'; name = 'Run Tests'; result = 'failed' },
                        [pscustomobject]@{ type = 'Job'; name = 'FinishJob' }) } }
            $out = Join-Path $TestDrive 'jobs-out'
            Use-Env $timelineEnv { & $writeLeg -Kind merge -InputDir $in -OutDir $out -Archs 'x64fre' -TestArchs 'x64fre' -CheckJobOutcomes 6>$null }
            (Get-Content (Join-Path $out 'summary.json') -Raw | ConvertFrom-Json).result | Should Be 'fail'
            (Get-Content (Join-Path $out 'x64fre\leg.json') -Raw | ConvertFrom-Json).infraReason | Should Be "job(s) ended without passing: 'RunDev_x64fre' (canceled)"
        }

        It 'records unfinished jobs of a failing run without adding an infra reason' {
            $failIn = Join-Path $TestDrive 'jobs-fail-in'
            New-Fragment $failIn 'x64fre' 'build' @{ build = 'pass' }
            New-Fragment $failIn 'x64fre' 'bvt' @{ bvt = 'fail'; failures = @(@{ test = 'T::a'; arch = 'x64fre'; signature = 's' }) } 5
            Mock Invoke-RestMethod { [pscustomobject]@{ records = @(
                        [pscustomobject]@{ type = 'Job'; name = 'RunDev_x64fre 1'; result = 'failed' },
                        [pscustomobject]@{ type = 'Job'; name = 'RunDev_x64fre 2'; result = 'canceled' }) } }
            $out = Join-Path $TestDrive 'jobs-fail-out'
            Use-Env $timelineEnv { & $writeLeg -Kind merge -InputDir $failIn -OutDir $out -Archs 'x64fre' -TestArchs 'x64fre' -CheckJobOutcomes 6>$null }
            $summary = Get-Content (Join-Path $out 'summary.json') -Raw | ConvertFrom-Json
            $summary.result | Should Be 'fail'
            $summary.incompleteJobs | Should Be "job(s) ended without passing: 'RunDev_x64fre 2' (canceled)"
            (Get-Content (Join-Path $out 'x64fre\leg.json') -Raw | ConvertFrom-Json).infraReason | Should Be ''
        }

        It 'passes when every job succeeded and fails closed when the timeline cannot be read' {
            Mock Invoke-RestMethod { [pscustomobject]@{ records = @([pscustomobject]@{ type = 'Job'; name = 'RunDev_x64fre'; result = 'succeeded' }) } }
            $out = Join-Path $TestDrive 'jobs-ok'
            Use-Env $timelineEnv { & $writeLeg -Kind merge -InputDir $in -OutDir $out -Archs 'x64fre' -TestArchs 'x64fre' -CheckJobOutcomes 6>$null }
            (Get-Content (Join-Path $out 'summary.json') -Raw | ConvertFrom-Json).result | Should Be 'pass'

            $out = Join-Path $TestDrive 'jobs-notoken'
            Use-Env @{ SYSTEM_ACCESSTOKEN = $null } { & $writeLeg -Kind merge -InputDir $in -OutDir $out -Archs 'x64fre' -TestArchs 'x64fre' -CheckJobOutcomes 6>$null }
            (Get-Content (Join-Path $out 'summary.json') -Raw | ConvertFrom-Json).result | Should Be 'fail'
            (Get-Content (Join-Path $out 'x64fre\leg.json') -Raw | ConvertFrom-Json).infraReason | Should Match 'could not check the job outcomes'
        }
    }
}

Describe 'Write-LegResult build job' {
    It 'reads build errors when a sibling task record has no issues property' {
        Mock Invoke-RestMethod { [pscustomobject]@{ records = @(
                    [pscustomobject]@{ parentId = 'job-1'; type = 'Task'; name = 'Checkout' },
                    [pscustomobject]@{ parentId = 'job-1'; type = 'Task'; name = 'Build'; issues = @(
                            [pscustomobject]@{ type = 'warning'; message = 'w' },
                            [pscustomobject]@{ type = 'error'; message = 'Unable to load the service index'; data = [pscustomobject]@{ sourcepath = 'a.cpp'; linenumber = '7' } }) }) } }
        $vars = @{ SYSTEM_ACCESSTOKEN = 'token'; SYSTEM_COLLECTIONURI = 'https://example.invalid/'; BUILD_BUILDID = '1'; SYSTEM_JOBID = 'job-1' }
        $out = Join-Path $TestDrive 'errors\leg.json'
        Use-Env $vars { & $writeLeg -Kind build -Arch x64fre -JobStatus Failed -JobName BuildMUX -OutFile $out 6>$null }
        $leg = Get-Content $out -Raw | ConvertFrom-Json
        @($leg.buildErrors).Count | Should Be 1
        $leg.buildErrors[0].message | Should Be 'Unable to load the service index'
        $leg.buildErrors[0].file | Should Be 'a.cpp'
        $leg.buildErrors[0].line | Should Be 7
    }

    It 'reports a build job that failed before building as infra when STAGING_INFRA_REASON is set' {
        $out = Join-Path $TestDrive 'infra\leg.json'
        $env:STAGING_INFRA_REASON = 'could not switch to the probed commit'
        try { & $writeLeg -Kind build -Arch x64fre -JobStatus Failed -JobName BuildMUX -OutFile $out 6>$null }
        finally { Remove-Item Env:\STAGING_INFRA_REASON }
        $leg = Get-Content $out -Raw | ConvertFrom-Json
        $leg.build | Should Be 'fail'
        $leg.infraReason | Should Be 'could not switch to the probed commit'
    }
}

Describe 'Start-StagingProbes' {
    . (Join-Path $scripts 'Start-StagingProbes.ps1') -ProbeFile 'unused' -IncidentId 'unused'

    It 'normalizes the first probe targets' {
        $plan = '{"probes":[{"sha":"a1","tests":["T.One","T.Two"],"archs":["arm64fre","x64fre"]},{"sha":"b2","tests":"T.One"},{"sha":"c3","tests":"X"}]}' | ConvertFrom-Json
        $requests = @(Get-ProbeRequests $plan 2)
        $requests.Count | Should Be 2
        $requests[0].tests | Should Be 'T.One;T.Two'
        $requests[0].archs | Should Be 'x64fre,arm64fre'
        $requests[1].archs | Should Be 'x64fre'
    }

    It 'rejects a probe without tests' {
        $plan = '{"probes":[{"sha":"a1","tests":[]}]}' | ConvertFrom-Json
        { Get-ProbeRequests $plan 3 } | Should Throw
    }
}

Describe 'Use-ProbeSources' {
    $useSources = Join-Path $scripts 'Use-ProbeSources.ps1'
    $repo = Join-Path $TestDrive 'repo'
    function Invoke-TestGit { & git -C $repo @args 2>&1 | Out-Null; if ($LASTEXITCODE -ne 0) { throw "git $args failed" } }
    function Write-RepoFile($path, $text)
    {
        $full = Join-Path $repo $path
        New-Item -ItemType Directory -Force -Path (Split-Path $full) | Out-Null
        Set-Content -Path $full -Value $text
    }
    New-Item -ItemType Directory -Path $repo | Out-Null
    Invoke-TestGit init -q -b staging
    Invoke-TestGit config user.email t@example.com
    Invoke-TestGit config user.name t
    Write-RepoFile 'src\product.txt' 'old product'
    Write-RepoFile 'build\AgentStaging\tool.txt' 'old tool'
    Invoke-TestGit add -A
    Invoke-TestGit commit -q -m probed
    $probed = (& git -C $repo rev-parse HEAD).Trim()
    Write-RepoFile 'src\product.txt' 'new product'
    Write-RepoFile 'build\AgentStaging\tool.txt' 'new tool'
    Invoke-TestGit commit -q -am head
    Invoke-TestGit checkout -q -b other $probed
    Write-RepoFile 'src\product.txt' 'unmerged'
    Invoke-TestGit commit -q -am unmerged
    $unmerged = (& git -C $repo rev-parse HEAD).Trim()
    Invoke-TestGit checkout -q staging

    It 'rejects a probe commit that is not a full commit id' {
        { & $useSources -Sha "$($probed.Substring(0, 7))'; exit 0; '" -RepoDir $repo 6>$null } | Should Throw
    }

    It 'refuses a commit that is not on the checked-out history' {
        { & $useSources -Sha $unmerged -RepoDir $repo 6>$null } | Should Throw
    }

    It 'builds the probed commit with the current staging tools' {
        & $useSources -Sha $probed -RepoDir $repo 6>$null | Out-Null
        (& git -C $repo rev-parse HEAD).Trim() | Should Be $probed
        (Get-Content (Join-Path $repo 'src\product.txt')) | Should Be 'old product'
        (Get-Content (Join-Path $repo 'build\AgentStaging\tool.txt')) | Should Be 'new tool'
    }
}

Describe 'Get-GatekeeperToken without the App' {
    function New-Checkout($name, $header)
    {
        $dir = Join-Path $TestDrive $name
        git init --quiet $dir
        if ($header) { git -C $dir config 'http.https://github.com/.extraheader' $header }
        $dir
    }

    It 'uses the checkout credential and ignores STAGING_GITHUB_PAT' {
        $basic = [Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes('x-access-token:ghs_fromcheckout'))
        $dir = New-Checkout 'with-header' "AUTHORIZATION: basic $basic"
        Use-Env @{ STAGING_GITHUB_PAT = 'github_pat_bot' } {
            $token = & $gatekeeperToken -RepositoryPath $dir 6>$null
            $token | Should Be 'ghs_fromcheckout'
        }
    }

    It 'fails without the App or a checkout credential even when STAGING_GITHUB_PAT is set' {
        $dir = New-Checkout 'no-header' $null
        $message = Use-Env @{ STAGING_GITHUB_PAT = 'github_pat_bot' } {
            try { & $gatekeeperToken -RepositoryPath $dir 6>$null; 'no error' } catch { $_.Exception.Message }
        }
        $message | Should Match 'No GitHub credential'
        $message | Should Not Match 'STAGING_GITHUB_PAT'
    }
}
