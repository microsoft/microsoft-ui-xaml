$scripts = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$writeLeg = Join-Path $scripts 'Write-LegResult.ps1'
$setPlan = Join-Path $scripts 'Set-PlanOutputs.ps1'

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
