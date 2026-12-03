# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.

[CmdletBinding()]
param(
    [string]$WorkItemProjDir,
    [string]$TestPayloadDir,
    [string]$BaselineRoot,
    [string]$UploadRoot,
    [ValidateRange(1, 200)]
    [int]$TargetedRuns = 50,
    [switch]$LoadFunctionsOnly
)

Set-StrictMode -Version 2.0
$ErrorActionPreference = 'Stop'

function Get-Rs5ApiWorkItems
{
    param([string]$Directory)

    $path = Join-Path $Directory 'RunTestsInHelix-MUXControlsApiTests.proj'
    $document = New-Object System.Xml.XmlDocument
    $document.Load($path)
    $items = @($document.SelectNodes("//*[local-name()='HelixWorkItem']"))
    if ($items.Count -eq 0)
    {
        throw "No API work items were found in '$path'."
    }

    $names = @{}
    foreach ($item in $items)
    {
        if ($item.Include -notlike 'MUXControls.ApiTests.*' -or $names.ContainsKey($item.Include))
        {
            throw "Unexpected or duplicate API work item '$($item.Include)'."
        }
        $names[$item.Include] = $true
    }
    return $items
}

function Get-TeardownRunResult
{
    param(
        [string]$Directory,
        [int]$LauncherExitCode,
        [switch]$Baseline
    )

    $console = Get-Content -LiteralPath (Join-Path $Directory 'console.log') -Raw
    $runs = @(Get-Content -LiteralPath (Join-Path $Directory 'TaefRuns.json') -Raw | ConvertFrom-Json)
    $document = New-Object System.Xml.XmlDocument
    $document.Load((Join-Path $Directory 'testResults.xml'))
    $tests = @($document.SelectNodes('//test'))
    $realTests = @($tests | Where-Object { $_.GetAttribute('method') -ne 'TaefHang' })
    $failed = @($realTests | Where-Object { $_.GetAttribute('result') -eq 'Fail' })
    $passed = @($realTests | Where-Object { $_.GetAttribute('result') -eq 'Pass' })
    $skipped = @($realTests | Where-Object { $_.GetAttribute('result') -eq 'Skip' })
    $unexpected = @($realTests | Where-Object { $_.GetAttribute('result') -notin @('Pass', 'Skip') })
    $errors = New-Object 'System.Collections.Generic.List[string]'

    if ($LauncherExitCode -ne 0) { $errors.Add("Work-item runner exited with code $LauncherExitCode.") }
    if ($runs.Count -ne 1 -or $runs[0].run -ne 'original') { $errors.Add('Expected exactly one original TAEF run, with no retries.') }
    $cleanExit = [regex]::Match($console, 'The XAML app exited\.', 'IgnoreCase')
    if (-not $cleanExit.Success) { $errors.Add('The clean XAML app-exit marker is missing.') }
    $signature = [regex]::Match(
        $console,
        'TAEF: A crash with exception code 0xC0000409 occurred in module "Microsoft\.WindowsAppRuntime\.dll"',
        'IgnoreCase')
    $baselineReproduced = $signature.Success -and $cleanExit.Success -and $signature.Index -gt $cleanExit.Index
    $dumps = @(Get-ChildItem -LiteralPath $Directory -Filter '*.dmp' -File)

    if ($Baseline)
    {
        if ($passed.Count -eq 0) { $errors.Add('The baseline must pass actual tests before reproducing teardown.') }
        if (-not $baselineReproduced) { $errors.Add('The baseline did not reproduce the post-cleanup runtime failfast.') }
    }
    else
    {
        if ($console -match 'A crash with exception code|unexpectedly terminated|0xFFFFFFFF|ending the test host process')
        {
            $errors.Add('A crash, unexpected termination, or self-kill fallback was reported.')
        }
        if (Test-Path -LiteralPath (Join-Path $Directory 'TaefHang.txt')) { $errors.Add('The TAEF hang watchdog fired.') }
        if ($dumps.Count -gt 0) { $errors.Add('The run produced a crash or hang dump.') }
        foreach ($run in $runs)
        {
            if ($run.teExitCode -lt 0 -or $run.logState -ne 'Complete' -or $run.endedByHangWatchdog -or $run.selectionCheckFailure)
            {
                $errors.Add("TAEF did not complete normally: exit=$($run.teExitCodeHex), log=$($run.logState).")
            }
        }
    }
    $teardownSucceeded = -not $Baseline -and $errors.Count -eq 0
    $taefReportedFailures = -not $Baseline -and @($runs | Where-Object { $_.teExitCode -gt 0 }).Count -gt 0
    if ($realTests.Count -eq 0 -or $unexpected.Count -gt 0 -or $taefReportedFailures -or
        $document.SelectNodes('//error | //assembly[@errors > 0]').Count -gt 0)
    {
        $errors.Add("Tests did not pass: $($passed.Count) passed, $($failed.Count) failed.")
    }

    [pscustomobject]@{
        Succeeded = $errors.Count -eq 0
        TeardownSucceeded = $teardownSucceeded
        BaselineReproduced = $baselineReproduced
        PassedTests = $passed.Count
        FailedTests = $failed.Count
        SkippedTests = $skipped.Count
        CleanExit = $cleanExit.Success
        Errors = @($errors.ToArray())
        Dumps = @($dumps | ForEach-Object { $_.Name })
    }
}

function Get-RunTaefProcesses
{
    param([datetime]$Started)

    Get-CimInstance -ClassName Win32_Process -Filter (
        "Name='TE.exe' OR Name='TE.ProcessHost.exe' OR Name='TE.ProcessHost.UAP.exe'") |
        Where-Object { $_.CreationDate.ToUniversalTime() -ge $Started.ToUniversalTime() }
}

function Invoke-TeardownWorkItem
{
    param(
        [System.Xml.XmlElement]$Item,
        [string]$Payload,
        [string]$Directory,
        [string]$Name,
        [int]$TimeoutMinutes,
        [switch]$Baseline
    )

    $command = [regex]::Match(
        $Item.Command,
        '^\s*call\s+%HELIX_CORRELATION_PAYLOAD%\\RunHelixWorkItem\.cmd\s+(?<arguments>.+)$',
        'IgnoreCase')
    if (-not $command.Success -or $Item.PreCommands.Trim() -ne 'set testnameprefix=')
    {
        throw "Unrecognized command contract for '$($Item.Include)'."
    }

    New-Item -ItemType Directory -Path $Directory | Out-Null
    $workDirectory = Join-Path $Directory 'work'
    New-Item -ItemType Directory -Path $workDirectory | Out-Null
    $argsPath = Join-Path $workDirectory 'args.txt'
    Set-Content -LiteralPath $argsPath -Value $command.Groups['arguments'].Value -Encoding UTF8

    $env:HELIX_CORRELATION_PAYLOAD = $Payload
    $env:HELIX_WORKITEM_UPLOAD_ROOT = $Directory
    $env:HELIX_DUMP_FOLDER = 'C:\dumps'
    $env:WINUI_TE_HANG_TIMEOUT_MINUTES = "$TimeoutMinutes"
    $env:testnameprefix = $Name
    $env:rerunPassesRequiredToAvoidFailure = '1'
    $beforeDumps = @(Get-ChildItem -LiteralPath 'C:\dumps' -Filter '*.dmp' -File | ForEach-Object { $_.FullName })
    $started = Get-Date
    $observed = @{}
    $diagnosticDue = $null
    $diagnosticCaptured = $false
    $runner = $null
    Write-Host "Starting $Name ($($Item.Include)); TAEF limit: $TimeoutMinutes minutes."

    try
    {
        $runner = Start-Process -FilePath "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" `
            -ArgumentList (
                '-NoProfile -NonInteractive -ExecutionPolicy Bypass -File "{0}" -ArgsFile "{1}" -noRerunFailed' -f
                (Join-Path $Payload 'RunHelixWorkItem.ps1'), '.\args.txt') `
            -WorkingDirectory $workDirectory -PassThru `
            -RedirectStandardOutput (Join-Path $Directory 'console.log') `
            -RedirectStandardError (Join-Path $Directory 'stderr.log')
        $null = $runner.Handle
        $deadline = $started.AddMinutes($TimeoutMinutes + 15)
        while (-not $runner.WaitForExit(1000))
        {
            foreach ($process in @(Get-RunTaefProcesses -Started $started))
            {
                $key = "$($process.ProcessId):$($process.CreationDate.Ticks)"
                $observed[$key] = [pscustomobject]@{
                    Id = $process.ProcessId
                    Name = $process.Name
                    Started = $process.CreationDate.ToUniversalTime().ToString('o')
                }
            }
            if ($env:WINUI_CAPTURE_TREEVIEW_EXIT -eq '1' -and -not $Baseline -and
                $Item.Include -eq 'MUXControls.ApiTests.TreeViewTests' -and -not $diagnosticCaptured)
            {
                $consolePath = Join-Path $Directory 'console.log'
                $tail = (Get-Content -LiteralPath $consolePath -Tail 35) -join "`n"
                if ($null -eq $diagnosticDue -and
                    $tail -match 'EndGroup:.*TreeViewAddChildrenToExpandedNodeBenchmark \[Passed\]' -and
                    $tail -match 'Unloaded raised\.')
                {
                    $diagnosticDue = (Get-Date).AddSeconds(3)
                }
                if ($null -ne $diagnosticDue -and (Get-Date) -ge $diagnosticDue)
                {
                    $diagnosticCaptured = $true
                    $dumpScript = Join-Path $PSScriptRoot '..\test\TaefHangWatchdog.ps1'
                    foreach ($target in @(Get-RunTaefProcesses -Started $started |
                        Where-Object { $_.Name -like 'TE.ProcessHost*' }))
                    {
                        $dumpPath = Join-Path $Directory ("BeforeExitFallback.{0}.dmp" -f $target.ProcessId)
                        & "$env:SystemRoot\SysWOW64\WindowsPowerShell\v1.0\powershell.exe" `
                            -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $dumpScript `
                            -DumpProcessId $target.ProcessId -DumpPath $dumpPath -DumpFullMemory
                        if ($LASTEXITCODE -ne 0) { throw "Pre-kill dump capture failed for PID $($target.ProcessId)." }
                        Write-Host "Captured pre-kill shutdown dump: $dumpPath"
                    }
                }
            }
            if ((Get-Date) -ge $deadline)
            {
                foreach ($process in @(Get-RunTaefProcesses -Started $started))
                {
                    Stop-Process -Id $process.ProcessId -Force -ErrorAction Continue
                }
                Stop-Process -Id $runner.Id -Force
                throw "The work-item runner exceeded its outer timeout for '$Name'."
            }
        }
        $runner.WaitForExit()
        $launcherExitCode = $runner.ExitCode

        foreach ($fileName in @('testResults.xml', 'te_console.log'))
        {
            $source = Join-Path $workDirectory $fileName
            if (Test-Path -LiteralPath $source)
            {
                Move-Item -LiteralPath $source -Destination (Join-Path $Directory $fileName) -Force
            }
        }

        for ($i = 0; $i -lt 10 -and @(Get-RunTaefProcesses -Started $started).Count -gt 0; $i++)
        {
            Start-Sleep -Seconds 1
        }
        foreach ($dump in @(Get-ChildItem -LiteralPath 'C:\dumps' -Filter '*.dmp' -File))
        {
            if ($beforeDumps -notcontains $dump.FullName -and $dump.Name -match '^te(\.processhost)?(\.uap)?[.]')
            {
                Move-Item -LiteralPath $dump.FullName -Destination $Directory
            }
        }

        $result = Get-TeardownRunResult -Directory $Directory -LauncherExitCode $launcherExitCode -Baseline:$Baseline
        $remaining = @(Get-RunTaefProcesses -Started $started)
        $hosts = @($observed.Values | Where-Object { $_.Name -like 'TE.ProcessHost*' })
        if ($hosts.Count -eq 0 -or $remaining.Count -gt 0)
        {
            $result.Succeeded = $false
            $result.TeardownSucceeded = $false
            $result.Errors += "Host lifecycle was not verified: $($hosts.Count) observed hosts; $($remaining.Count) remaining TAEF processes."
        }
        $result | Add-Member -NotePropertyName Name -NotePropertyValue $Name
        $result | Add-Member -NotePropertyName WorkItem -NotePropertyValue $Item.Include
        $result | Add-Member -NotePropertyName DurationSeconds -NotePropertyValue ([math]::Round(((Get-Date) - $started).TotalSeconds, 2))
        $result | Add-Member -NotePropertyName Processes -NotePropertyValue @($observed.Values)
        $result | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $Directory 'result.json') -Encoding UTF8
        Write-Host "$Name completed: passed tests=$($result.PassedTests), clean exit=$($result.CleanExit), succeeded=$($result.Succeeded)."
        if ($result.Errors.Count -gt 0) { $result.Errors | ForEach-Object { Write-Host "  $_" } }
        return $result
    }
    finally
    {
        @($observed.Values) | ConvertTo-Json -Depth 4 |
            Set-Content -LiteralPath (Join-Path $Directory 'processes.json') -Encoding UTF8
        if ($null -ne $runner)
        {
            if (-not $runner.HasExited)
            {
                Stop-Process -Id $runner.Id -Force -ErrorAction Continue
            }
            $runner.Dispose()
        }
    }
}

if ($LoadFunctionsOnly) { return }

foreach ($required in @('WorkItemProjDir', 'TestPayloadDir', 'BaselineRoot', 'UploadRoot'))
{
    if (-not (Get-Variable -Name $required -ValueOnly)) { throw "Missing parameter -$required." }
}
if ([Environment]::OSVersion.Version.Build -ne 17763) { throw 'This validation requires Windows 10 RS5 (build 17763).' }

New-Item -ItemType Directory -Path $UploadRoot -Force | Out-Null
New-Item -ItemType Directory -Path 'C:\dumps' -Force | Out-Null
$baselinePayload = Join-Path $BaselineRoot 'TestPayload\x86chk'
$baselineProjects = Join-Path $BaselineRoot 'helixworkitems\DevTestSuite\x86chk\Win10-RS5'
$fixedCatalog = @(Get-Rs5ApiWorkItems -Directory $WorkItemProjDir)
$intentionalCrashers = @($fixedCatalog | Where-Object { $_.Command -match 'LifetimeStressTestSuite' })
$fixedItems = @($fixedCatalog | Where-Object { $_.Command -notmatch 'LifetimeStressTestSuite' })
if ($intentionalCrashers.Count -gt 0)
{
    Write-Host "Not running the separate intentional-crash suite: $($intentionalCrashers.Include -join ', ')"
}
$baselineItems = @(Get-Rs5ApiWorkItems -Directory $baselineProjects)
$assemblyRelativePath = 'Test\UnpackagedApps\MUXControlsTestApp\MUXControlsTestApp.dll'
$runtimeRelativePath = 'Test\UnpackagedApps\MUXControlsTestApp\Microsoft.WindowsAppRuntime.dll'
$xamlRelativePath = 'Test\UnpackagedApps\MUXControlsTestApp\Microsoft.UI.Xaml.dll'
$binaryReceipt = @()
foreach ($phase in @(
    @{ Name = 'Baseline'; Payload = $baselinePayload; HasLegacyDetour = $true; PackagedHost = $true },
    @{ Name = 'Fixed'; Payload = $TestPayloadDir; HasLegacyDetour = $false; PackagedHost = $false }))
{
    $assemblyPath = Join-Path $phase.Payload $assemblyRelativePath
    $assemblyBytes = [IO.File]::ReadAllBytes($assemblyPath)
    $hasLegacyDetour = [Text.Encoding]::UTF8.GetString($assemblyBytes).Contains('SetAsUnpackaged')
    if ($hasLegacyDetour -ne $phase.HasLegacyDetour) { throw "Unexpected legacy-detour metadata in the $($phase.Name) assembly." }
    $byteEncoding = [Text.Encoding]::GetEncoding(28591)
    $packagedHostValue = $byteEncoding.GetString([Text.Encoding]::Unicode.GetBytes('PackagedCWA'))
    $hasPackagedHost = [Text.Encoding]::UTF8.GetString($assemblyBytes).Contains('PackagedCWA') -or
        $byteEncoding.GetString($assemblyBytes).Contains($packagedHostValue)
    if ($hasPackagedHost -ne $phase.PackagedHost) { throw "Unexpected packaged-host metadata in the $($phase.Name) assembly." }
    $runtimePath = Join-Path $phase.Payload $runtimeRelativePath
    $xamlPath = Join-Path $phase.Payload $xamlRelativePath
    $binaryReceipt += [pscustomobject]@{
        Phase = $phase.Name
        TestAssemblySha256 = (Get-FileHash -LiteralPath $assemblyPath -Algorithm SHA256).Hash
        RuntimeSha256 = (Get-FileHash -LiteralPath $runtimePath -Algorithm SHA256).Hash
        RuntimeVersion = [Diagnostics.FileVersionInfo]::GetVersionInfo($runtimePath).FileVersion
        HasLegacyDetour = $hasLegacyDetour
        HasPackagedHost = $hasPackagedHost
        XamlSha256 = (Get-FileHash -LiteralPath $xamlPath -Algorithm SHA256).Hash
        XamlVersion = [Diagnostics.FileVersionInfo]::GetVersionInfo($xamlPath).FileVersion
    }
    foreach ($helper in @('RunHelixWorkItem.ps1', 'HelixTestHelpers.cs', 'TaefHangWatchdog.ps1'))
    {
        Copy-Item -LiteralPath (Join-Path $PSScriptRoot "..\test\$helper") -Destination $phase.Payload -Force
    }
}
$binaryReceipt | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $UploadRoot 'binary-receipt.json') -Encoding UTF8
if ($binaryReceipt[0].RuntimeSha256 -ne $binaryReceipt[1].RuntimeSha256)
{
    throw 'Baseline and fixed Microsoft.WindowsAppRuntime.dll hashes differ; the control would compare different runtimes.'
}

$reported = @(
    'MUXControls.ApiTests.SplitButtonTests',
    'MUXControls.ApiTests.TableViewHeaderTests',
    'MUXControls.ApiTests.TableViewHeaderScrollSyncTests',
    'MUXControls.ApiTests.AutoSuggestBoxTests',
    'MUXControls.ApiTests.TableViewRecyclingCostTests',
    'MUXControls.ApiTests.TreeViewTests',
    'MUXControls.ApiTests.TableViewEditorAlignmentTests')
$targets = @($reported | ForEach-Object {
    $name = $_
    $fixedItems | Where-Object { $_.Include -eq $name }
})
if ($env:WINUI_CAPTURE_TREEVIEW_EXIT -eq '1')
{
    $targets = @($targets | Sort-Object { if ($_.Include -eq 'MUXControls.ApiTests.TreeViewTests') { 0 } else { 1 } })
}
$absent = @($reported | Where-Object { $_ -notin @($fixedItems.Include) })
if ($targets.Count -lt 6) { throw 'The fixed payload does not contain all six required crash/hang regression classes.' }
if ($absent.Count -gt 0) { Write-Host "Reported classes absent from this source (not counted as executed): $($absent -join ', ')" }
$control = @($baselineItems | Where-Object { $_.Include -eq 'MUXControls.ApiTests.SplitButtonTests' })
if ($control.Count -ne 1) { throw 'The baseline control work item is missing or ambiguous.' }
$summary = [ordered]@{
    Completed = $false
    AllFixedRunsPassed = $false
    BaselineReproduced = $false
    AbsentReportedClasses = $absent
    ExcludedIntentionalCrashWorkItems = @($intentionalCrashers | ForEach-Object { $_.Include })
    PlannedFullSuiteRuns = $fixedItems.Count
    PlannedTargetedRuns = $TargetedRuns
    Runs = @()
}
Write-Host '##vso[task.setvariable variable=TestSliceHasWork]true'

try
{
    for ($i = 1; $i -le 3; $i++)
    {
        $name = 'Baseline.Control.{0:D2}' -f $i
        $result = Invoke-TeardownWorkItem -Item $control[0] -Payload $baselinePayload `
            -Directory (Join-Path $UploadRoot $name) -Name $name -TimeoutMinutes 5 -Baseline
        $summary.Runs += $result
        if ($result.Succeeded)
        {
            $summary.BaselineReproduced = $true
            break
        }
        if (-not $result.CleanExit -or $result.FailedTests -gt 0)
        {
            throw 'The baseline failed before clean teardown, so it is not a valid control.'
        }
    }
    if (-not $summary.BaselineReproduced) { throw 'The baseline did not reproduce the original failure in three attempts; validation is inconclusive.' }

    $plan = @()
    for ($i = 0; $i -lt $TargetedRuns; $i++)
    {
        $plan += [pscustomobject]@{ Kind = 'Repeat'; Item = $targets[$i % $targets.Count]; Timeout = 10 }
    }
    $plan += @($fixedItems | Sort-Object Include | ForEach-Object {
        [pscustomobject]@{ Kind = 'Suite'; Item = $_; Timeout = 30 }
    })
    for ($i = 0; $i -lt $plan.Count; $i++)
    {
        $entry = $plan[$i]
        $name = 'Fixed.{0}.{1:D3}.{2}' -f $entry.Kind, ($i + 1), $entry.Item.Include
        $directory = Join-Path $UploadRoot $name
        $result = Invoke-TeardownWorkItem -Item $entry.Item -Payload $TestPayloadDir `
            -Directory $directory -Name $name -TimeoutMinutes $entry.Timeout
        $summary.Runs += $result
        Copy-Item -LiteralPath (Join-Path $directory 'testResults.xml') `
            -Destination (Join-Path (Get-Location) "testResults-$name.xml")
        $summary | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath (Join-Path $UploadRoot 'summary.json') -Encoding UTF8
        if (-not $result.TeardownSucceeded) { throw "Fixed-build teardown failed in '$Name': $($result.Errors -join ' ')" }
        if (-not $result.Succeeded) { Write-Host "Test failures retained in '$Name'; teardown completed, so continuing independent fresh-host cycles." }
    }
    $summary.Completed = $true
    $failures = @($summary.Runs | Where-Object { $_.Name -like 'Fixed.*' -and -not $_.Succeeded })
    $summary.AllFixedRunsPassed = $failures.Count -eq 0
    if ($failures.Count -gt 0)
    {
        throw "All teardown cycles completed, but $($failures.Count) work-item invocation(s) had test failures. They remain gating failures; see summary.json and per-run results."
    }
    Write-Host "Validated $($fixedItems.Count) API work items plus $TargetedRuns targeted fresh-host repetitions with no retries."
}
finally
{
    $summary | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath (Join-Path $UploadRoot 'summary.json') -Encoding UTF8
}
