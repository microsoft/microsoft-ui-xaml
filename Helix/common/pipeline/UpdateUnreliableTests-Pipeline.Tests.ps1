# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.

Describe 'UpdateUnreliableTests-Pipeline test run selection' {
    BeforeEach {
        $script:subject = Join-Path $PSScriptRoot 'UpdateUnreliableTests-Pipeline.ps1'
        $script:arguments = @{
            AccessToken = 'test-token'
            CollectionUri = 'https://example.invalid/'
            TeamProject = 'WinUI'
            BuildUri = 'vstfs:///Build/Build/1'
            TestRunTitle = 'RegressionSuite'
            SubResultsDirPath = $TestDrive
            ErrorAction = 'Stop'
        }
        $script:runs = @(
            [pscustomobject]@{
                id = 9
                name = 'RegressionSuite'
                completedDate = '2026-09-23T00:01:52Z'
                url = 'https://example.invalid/WinUI/_apis/test/Runs/9'
                totalTests = 1
            },
            [pscustomobject]@{
                id = 10
                name = 'RegressionSuite'
                completedDate = '2026-09-22T05:18:41Z'
                url = 'https://example.invalid/WinUI/_apis/test/Runs/10'
                totalTests = 1
            },
            [pscustomobject]@{
                id = 11
                name = 'DifferentSuite'
                completedDate = '2026-09-24T00:00:00Z'
                url = 'https://example.invalid/WinUI/_apis/test/Runs/11'
                totalTests = 1
            }
        )
        $script:state = @{
            Runs = $script:runs
            QueriedRunIds = @()
            Updates = @()
            Outcome = 'Failed'
        }
        $script:currentSubresults = Join-Path $TestDrive 'current_subresults.json'
        @{
            errors = @('Expected test failure')
            results = @(1..11 | ForEach-Object {
                @{ duration = 100; outcome = 'Failed'; errorIndex = 1 }
            })
        } | ConvertTo-Json -Depth 4 -Compress | Set-Content -LiteralPath $script:currentSubresults

        Mock Write-Host {}
        $state = $script:state
        Mock Invoke-RestMethod ({
            param($Uri, $Method, $Body)

            if ($Method -eq 'Get' -and $Uri -match '/test/runs\?') {
                return @{ value = $state.Runs }
            }
            if ($Method -eq 'Get' -and $Uri -match '/test/Runs/(\d+)/results\?') {
                $runId = [int]$Matches[1]
                $state.QueriedRunIds += $runId
                $fileName = if ($runId -eq 10) { 'current_subresults.json' } else { 'previous_subresults.json' }
                return @{
                    count = 1
                    value = @(@{
                        id = 100000
                        testCaseTitle = 'Example.Test'
                        outcome = $state.Outcome
                        errorMessage = $fileName
                    })
                }
            }
            if ($Method -eq 'Patch') {
                $state.Updates += [pscustomobject]@{ Uri = $Uri; Body = (ConvertFrom-Json $Body) }
                return
            }
            throw "Unexpected REST request: $Method $Uri"
        }.GetNewClosure())
    }

    It 'uses the latest published run even when a previous attempt has a later completion date' {
        & $script:subject @script:arguments

        ($script:state.QueriedRunIds -join ',') | Should Be '10'
        $resultUpdate = @($script:state.Updates | Where-Object { $_.Uri -match '/results\?' })
        $resultUpdate.Count | Should Be 1
        $resultUpdate[0].Uri | Should Match '/Runs/10/results\?'
        $resultUpdate[0].Body.outcome | Should Be 'Failed'
        $resultUpdate[0].Body.subResults.Count | Should Be 11
        $script:state.Updates[-1].Body.state | Should Be 'Completed'
    }

    It 'does not use completion-date ties to choose an older attempt' {
        $script:state.Runs[0].completedDate = $script:state.Runs[1].completedDate

        & $script:subject @script:arguments -ReadOnlyTestMode

        ($script:state.QueriedRunIds -join ',') | Should Be '10'
        $script:state.Updates.Count | Should Be 0
    }

    It 'leaves a passing current run untouched even if the previous attempt failed' {
        $script:state.Outcome = 'Passed'

        & $script:subject @script:arguments

        ($script:state.QueriedRunIds -join ',') | Should Be '10'
        @($script:state.Updates | Where-Object { $_.Uri -match '/results\?' }).Count | Should Be 0
        $script:state.Updates[-1].Body.state | Should Be 'Completed'
    }

    It 'does not process a differently named run when no title matches' {
        $script:state.Runs = @($script:state.Runs[2])

        & $script:subject @script:arguments

        $script:state.QueriedRunIds.Count | Should Be 0
        $script:state.Updates.Count | Should Be 0
    }

    It 'still fails when the current attempt is missing its own subresults' {
        $script:state.Runs = @($script:state.Runs[1])
        Remove-Item -LiteralPath $script:currentSubresults

        { & $script:subject @script:arguments -ReadOnlyTestMode } | Should Throw 'current_subresults.json'
    }
}

Describe 'UpdateUnreliableTests-Pipeline xUnit subresults lookup' {
    BeforeEach {
        $script:subject = Join-Path $PSScriptRoot 'UpdateUnreliableTests-Pipeline.ps1'
        $script:subResultsDir = Join-Path $TestDrive 'subresults'
        $script:testResultsDir = Join-Path $TestDrive 'xml'
        Remove-Item -LiteralPath $script:subResultsDir, $script:testResultsDir -Recurse -Force -ErrorAction SilentlyContinue
        New-Item -ItemType Directory -Path $script:subResultsDir -Force | Out-Null
        New-Item -ItemType Directory -Path $script:testResultsDir -Force | Out-Null

        $script:state = @{
            Results = @()
            TotalTestsOverride = $null
            Updates = @()
        }

        Mock Write-Host {}
        $state = $script:state
        Mock Invoke-RestMethod ({
            param($Uri, $Method, $Body)

            if ($Method -eq 'Get' -and $Uri -match '/test/runs\?') {
                $reportedTotal = if ($null -ne $state.TotalTestsOverride) { $state.TotalTestsOverride } else { $state.Results.Count }
                return @{
                    value = @([pscustomobject]@{
                        id = 42
                        name = 'DevTestSuiteWin11-25H2x86chk1'
                        completedDate = '2026-12-22T10:00:00Z'
                        url = 'https://example.invalid/WinUI/_apis/test/Runs/42'
                        totalTests = $reportedTotal
                    })
                }
            }
            if ($Method -eq 'Get' -and $Uri -match '/test/Runs/42/results\?') {
                return @{
                    count = $state.Results.Count
                    value = $state.Results
                }
            }
            if ($Method -eq 'Patch') {
                $state.Updates += [pscustomobject]@{ Uri = $Uri; Body = (ConvertFrom-Json $Body) }
                return
            }
            throw "Unexpected REST request: $Method $Uri"
        }.GetNewClosure())
    }

    function Write-SubResultsJson {
        param([string]$FileName, [string[]]$Errors, [object[]]$Results)

        @{
            errors = @($Errors)
            results = @($Results)
        } | ConvertTo-Json -Depth 5 -Compress | Set-Content -LiteralPath (Join-Path $script:subResultsDir $FileName) -Encoding UTF8
    }

    function Invoke-UpdateScript {
        param([switch]$OmitTestResultsDirPath)

        $params = @{
            AccessToken = 'test-token'
            CollectionUri = 'https://example.invalid/'
            TeamProject = 'WinUI'
            BuildUri = 'vstfs:///Build/Build/1'
            TestRunTitle = 'DevTestSuiteWin11-25H2x86chk1'
            SubResultsDirPath = $script:subResultsDir
            ErrorAction = 'Stop'
        }
        if (-not $OmitTestResultsDirPath) {
            $params['TestResultsDirPath'] = $script:testResultsDir
        }

        & $script:subject @params
        return ,@($script:state.Updates | Where-Object { $_.Uri -match '/results\?' } | ForEach-Object { @($_.Body) })
    }

    It 'attaches subResults for retried NotExecuted test when PublishTestResults leaves errorMessage empty' {
        $testName = 'WPF.Microsoft::UI::Xaml::Tests::Controls::MoCo::MoCoIntegrationTests::ValidateGridViewVisualTree'
        $subFile = '0c533bf6-a829-4fa0-b3a2-f079b17c7ec6_subresults.json'

        Write-SubResultsJson -FileName $subFile `
            -Errors @("`r`n[Error]: IsTrue(loaded) failed") `
            -Results @(
                @{ outcome = 'Failed'; duration = 1200; log = 'te_original.wtl'; errorIndex = 1 },
                @{ outcome = 'Passed'; duration = 800 }
            )

        @"
<assemblies>
  <assembly name="MUXControls.Test.dll">
    <collection name="Test collection">
      <test name="$testName" type="MoCoIntegrationTests" method="ValidateGridViewVisualTree" time="2.0" result="Skip">
        <reason>$subFile</reason>
      </test>
    </collection>
  </assembly>
</assemblies>
"@ | Set-Content -LiteralPath (Join-Path $script:testResultsDir 'testResults-MoCo.xml') -Encoding UTF8

        # Omit errorMessage entirely to match real ADO TestCaseResult JSON when PublishTestResults@2 drops xUnit <reason>.
        $script:state.Results = @([pscustomobject]@{
            id = 100003
            outcome = 'NotExecuted'
            testCaseTitle = $testName
            automatedTestName = $testName
        })

        $updates = Invoke-UpdateScript

        $updates.Count | Should Be 1
        $updates[0].id | Should Be 100003
        $updates[0].outcome | Should Be 'Warning'
        $updates[0].errorMessage | Should Be $subFile
        $updates[0].durationInMs | Should Be 2000
        $updates[0].resultGroupType | Should Be 'rerun'
        @($updates[0].subResults).Count | Should Be 2
        $updates[0].subResults[0].displayName | Should Be "Attempt #1 - $testName"
        $updates[0].subResults[0].outcome | Should Be 'Failed'
        $updates[0].subResults[0].durationInMs | Should Be 1200
        $updates[0].subResults[0].errorMessage | Should Match 'IsTrue\(loaded\) failed'
        $updates[0].subResults[1].displayName | Should Be "Attempt #2 - $testName"
        $updates[0].subResults[1].outcome | Should Be 'Passed'
        $updates[0].subResults[1].durationInMs | Should Be 800
        $updates[0].subResults[1].sequenceId | Should Be 1
    }

    It 'attaches all 11 subResults for multi-rerun Warning test meeting pass threshold' {
        $testName = 'Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.ScrollViewTests.VerifyGamepad'
        $subFile = '11111111-2222-3333-4444-555555555555_subresults.json'

        $attempts = @(
            @{ outcome = 'Failed'; duration = 100; log = 'te_original.wtl'; errorIndex = 1 },
            @{ outcome = 'Failed'; duration = 100; log = 'te_rerun.wtl'; errorIndex = 1 }
        )
        for ($i = 0; $i -lt 5; $i++) { $attempts += @{ outcome = 'Passed'; duration = 50 } }
        for ($i = 0; $i -lt 4; $i++) { $attempts += @{ outcome = 'Failed'; duration = 75; log = 'te_rerun_multiple.wtl'; errorIndex = 1 } }

        Write-SubResultsJson -FileName $subFile -Errors @('[Error]: transient') -Results $attempts
        "<assemblies><assembly><collection><test name=`"$testName`" result=`"Skip`"><reason>$subFile</reason></test></collection></assembly></assemblies>" |
            Set-Content -LiteralPath (Join-Path $script:testResultsDir 'testResults-ScrollView.xml') -Encoding UTF8

        $script:state.Results = @([pscustomobject]@{
            id = 100113
            outcome = 'NotExecuted'
            errorMessage = ''
            testCaseTitle = $testName
            automatedTestName = $testName
        })

        $updates = Invoke-UpdateScript

        $updates.Count | Should Be 1
        $updates[0].outcome | Should Be 'Warning'
        $updates[0].resultGroupType | Should Be 'rerun'
        $updates[0].durationInMs | Should Be 750
        @($updates[0].subResults).Count | Should Be 11
    }

    It 'preserves backwards compatibility when errorMessage already names a .json file without TestResultsDirPath' {
        $warnTest = 'Microsoft.UI.Xaml.Tests.Controls.WindowTests.LegacySkipCase'
        $warnSubFile = 'bbbb2222_subresults.json'

        Write-SubResultsJson -FileName $warnSubFile -Errors @('[Error]: flake') -Results @(
            @{ outcome = 'Failed'; duration = 300; errorIndex = 1 },
            @{ outcome = 'Passed'; duration = 200 }
        )

        $script:state.Results = @([pscustomobject]@{
            id = 2
            outcome = 'NotExecuted'
            errorMessage = $warnSubFile
            testCaseTitle = $warnTest
            automatedTestName = $warnTest
        })

        $updates = Invoke-UpdateScript -OmitTestResultsDirPath

        $updates.Count | Should Be 1
        $updates[0].id | Should Be 2
        $updates[0].outcome | Should Be 'Warning'
        $updates[0].resultGroupType | Should Be 'rerun'
        @($updates[0].subResults).Count | Should Be 2
    }

    It 'marks genuinely skipped tests as Warning without attaching subResults' {
        $plainSkip = 'Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewTests.VerifySkip'
        $proseSkip = 'Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewTests.VerifyProseReason'

        @"
<assemblies>
  <assembly>
    <collection>
      <test name="$plainSkip" result="Skip" />
      <test name="$proseSkip" result="Skip"><reason>Skipped because missing config.json</reason></test>
    </collection>
  </assembly>
</assemblies>
"@ | Set-Content -LiteralPath (Join-Path $script:testResultsDir 'testResults-TableView.xml') -Encoding UTF8

        $script:state.Results = @(
            [pscustomobject]@{ id = 10; outcome = 'NotExecuted'; errorMessage = $null; testCaseTitle = $plainSkip; automatedTestName = $plainSkip },
            [pscustomobject]@{ id = 11; outcome = 'NotExecuted'; errorMessage = $null; testCaseTitle = $proseSkip; automatedTestName = $proseSkip }
        )

        $updates = Invoke-UpdateScript

        $updates.Count | Should Be 2
        foreach ($u in $updates) {
            $u.outcome | Should Be 'Warning'
            ($u.PSObject.Properties.Name -contains 'subResults') | Should Be $false
            ($u.PSObject.Properties.Name -contains 'resultGroupType') | Should Be $false
        }
    }

    It 'falls back to automatedTestName when testCaseTitle differs from XML test name' {
        $fullName = 'WPF.Microsoft::UI::Xaml::Tests::Foundation::Shell::ThemingTests::LightDarkThemeChangeDetected'
        $subFile = '57bfc98e-d9a8-4cab-a3b7-0fae10a1b89c_subresults.json'

        Write-SubResultsJson -FileName $subFile -Errors @('[Error]: theme mismatch') -Results @(
            @{ outcome = 'Failed'; duration = 400; errorIndex = 1 },
            @{ outcome = 'Passed'; duration = 350 }
        )
        "<assemblies><assembly><collection><test name=`"$fullName`" result=`"Skip`"><reason>$subFile</reason></test></collection></assembly></assemblies>" |
            Set-Content -LiteralPath (Join-Path $script:testResultsDir 'testResults-Shell.xml') -Encoding UTF8

        $script:state.Results = @([pscustomobject]@{
            id = 20
            outcome = 'NotExecuted'
            errorMessage = $null
            testCaseTitle = 'ThemingTests::LightDarkThemeChangeDetected'
            automatedTestName = $fullName
        })

        $updates = Invoke-UpdateScript

        $updates.Count | Should Be 1
        $updates[0].outcome | Should Be 'Warning'
        $updates[0].resultGroupType | Should Be 'rerun'
        @($updates[0].subResults).Count | Should Be 2
    }

    It 'falls back to Warning without subResults when XML-referenced subresults file is missing' {
        $testName = 'Microsoft.UI.Xaml.Tests.Controls.ComboBoxTests.VerifyPlaceholder'
        $missingFile = '99999999-aaaa-bbbb-cccc-dddddddddddd_subresults.json'

        "<assemblies><assembly><collection><test name=`"$testName`" result=`"Skip`"><reason>$missingFile</reason></test></collection></assembly></assemblies>" |
            Set-Content -LiteralPath (Join-Path $script:testResultsDir 'testResults-ComboBox.xml') -Encoding UTF8

        $script:state.Results = @([pscustomobject]@{
            id = 30
            outcome = 'NotExecuted'
            errorMessage = $null
            testCaseTitle = $testName
            automatedTestName = $testName
        })

        Mock Write-Warning {}
        $updates = Invoke-UpdateScript

        $updates.Count | Should Be 1
        $updates[0].id | Should Be 30
        $updates[0].outcome | Should Be 'Warning'
        ($updates[0].PSObject.Properties.Name -contains 'subResults') | Should Be $false
        Assert-MockCalled Write-Warning -Times 1
    }

    It 'ignores malformed XML files while still attaching unambiguous subresults from valid XML files' {
        $testName = 'Microsoft.UI.Xaml.Tests.Controls.DataDrivenTests.RowTest#0'
        $subFile = '1111aaaa_subresults.json'

        Write-SubResultsJson -FileName $subFile -Errors @('[Error]: row flake') -Results @(
            @{ outcome = 'Failed'; duration = 100; errorIndex = 1 },
            @{ outcome = 'Passed'; duration = 100 }
        )

        '<assemblies><unclosed>' | Set-Content -LiteralPath (Join-Path $script:testResultsDir 'testResults-01-Broken.xml') -Encoding UTF8
        @"
<assemblies>
  <assembly>
    <collection>
      <test name="$testName" result="Skip"><reason>$subFile</reason></test>
    </collection>
  </assembly>
</assemblies>
"@ | Set-Content -LiteralPath (Join-Path $script:testResultsDir 'testResults-02-Valid.xml') -Encoding UTF8

        $script:state.Results = @(
            [pscustomobject]@{ id = 40; outcome = 'NotExecuted'; testCaseTitle = $testName; automatedTestName = $testName }
        )

        Mock Write-Warning {}
        $updates = Invoke-UpdateScript

        $updates.Count | Should Be 1
        $updates[0].id | Should Be 40
        $updates[0].outcome | Should Be 'Warning'
        $updates[0].errorMessage | Should Be $subFile
        $updates[0].resultGroupType | Should Be 'rerun'
        $updates[0].subResults[0].errorMessage | Should Be '[Error]: row flake'
        Assert-MockCalled Write-Warning -Times 1
    }

    It 'leaves subResults unattached when duplicate test name mixes a genuine skip and a retried copy' {
        $testName = 'Microsoft.UI.Xaml.Tests.Controls.MultiplierTests.MixedSkipAndRetry'
        $subFile = '3333cccc_subresults.json'

        Write-SubResultsJson -FileName $subFile -Errors @('[Error]: retry copy failed first') -Results @(
            @{ outcome = 'Failed'; duration = 500; errorIndex = 1 },
            @{ outcome = 'Passed'; duration = 200 }
        )

        # Simulate merged run (e.g., testExecutionMultiplier) with a genuine skip and a retried copy sharing a test name.
        '<assemblies><assembly><collection><test name="' + $testName + '" result="Skip" /></collection></assembly></assemblies>' |
            Set-Content -LiteralPath (Join-Path $script:testResultsDir 'testResults-01-Skip.xml') -Encoding UTF8
        '<assemblies><assembly><collection><test name="' + $testName + '" result="Skip"><reason>' + $subFile + '</reason></test></collection></assembly></assemblies>' |
            Set-Content -LiteralPath (Join-Path $script:testResultsDir 'testResults-02-Retry.xml') -Encoding UTF8

        $script:state.Results = @(
            [pscustomobject]@{ id = 50; outcome = 'NotExecuted'; testCaseTitle = $testName; automatedTestName = $testName },
            [pscustomobject]@{ id = 51; outcome = 'NotExecuted'; testCaseTitle = $testName; automatedTestName = $testName }
        )

        Mock Write-Warning {}
        $updates = Invoke-UpdateScript

        $updates.Count | Should Be 2
        foreach ($u in $updates) {
            $u.outcome | Should Be 'Warning'
            ($u.PSObject.Properties.Name -contains 'subResults') | Should Be $false
            ($u.PSObject.Properties.Name -contains 'resultGroupType') | Should Be $false
            ($u.PSObject.Properties.Name -contains 'durationInMs') | Should Be $false
        }
        Assert-MockCalled Write-Warning -Times 1
    }

    It 'leaves subResults unattached when two retried copies share the same test name and outcome' {
        $testName = 'Microsoft.UI.Xaml.Tests.Controls.MultiplierTests.TwoRetries'
        $subFile1 = '4444dddd_subresults.json'
        $subFile2 = '5555eeee_subresults.json'

        Write-SubResultsJson -FileName $subFile1 -Errors @('[Error]: copy 1 flake') -Results @(
            @{ outcome = 'Failed'; duration = 100; errorIndex = 1 },
            @{ outcome = 'Passed'; duration = 100 }
        )
        Write-SubResultsJson -FileName $subFile2 -Errors @('[Error]: copy 2 flake') -Results @(
            @{ outcome = 'Failed'; duration = 200; errorIndex = 1 },
            @{ outcome = 'Passed'; duration = 200 }
        )

        @"
<assemblies>
  <assembly>
    <collection>
      <test name="$testName" result="Skip"><reason>$subFile1</reason></test>
      <test name="$testName" result="Skip"><reason>$subFile2</reason></test>
    </collection>
  </assembly>
</assemblies>
"@ | Set-Content -LiteralPath (Join-Path $script:testResultsDir 'testResults-TwoRetries.xml') -Encoding UTF8

        $script:state.Results = @(
            [pscustomobject]@{ id = 60; outcome = 'NotExecuted'; testCaseTitle = $testName; automatedTestName = $testName },
            [pscustomobject]@{ id = 61; outcome = 'NotExecuted'; testCaseTitle = $testName; automatedTestName = $testName }
        )

        Mock Write-Warning {}
        $updates = Invoke-UpdateScript

        $updates.Count | Should Be 2
        foreach ($u in $updates) {
            $u.outcome | Should Be 'Warning'
            ($u.PSObject.Properties.Name -contains 'subResults') | Should Be $false
            ($u.PSObject.Properties.Name -contains 'resultGroupType') | Should Be $false
        }
        Assert-MockCalled Write-Warning -Times 1
    }

    It 'still attaches subResults when duplicate test name has one Passed copy and one retried NotExecuted copy' {
        $testName = 'Microsoft.UI.Xaml.Tests.Controls.MultiplierTests.PassAndRetry'
        $subFile = '6666ffff_subresults.json'

        Write-SubResultsJson -FileName $subFile -Errors @('[Error]: second copy flaked') -Results @(
            @{ outcome = 'Failed'; duration = 300; errorIndex = 1 },
            @{ outcome = 'Passed'; duration = 150 }
        )

        '<assemblies><assembly><collection><test name="' + $testName + '" result="Pass" /></collection></assembly></assemblies>' |
            Set-Content -LiteralPath (Join-Path $script:testResultsDir 'testResults-01-Pass.xml') -Encoding UTF8
        '<assemblies><assembly><collection><test name="' + $testName + '" result="Skip"><reason>' + $subFile + '</reason></test></collection></assembly></assemblies>' |
            Set-Content -LiteralPath (Join-Path $script:testResultsDir 'testResults-02-Retry.xml') -Encoding UTF8

        $script:state.Results = @(
            [pscustomobject]@{ id = 70; outcome = 'Passed'; testCaseTitle = $testName; automatedTestName = $testName },
            [pscustomobject]@{ id = 71; outcome = 'NotExecuted'; testCaseTitle = $testName; automatedTestName = $testName }
        )

        $updates = Invoke-UpdateScript

        $updates.Count | Should Be 1
        $updates[0].id | Should Be 71
        $updates[0].outcome | Should Be 'Warning'
        $updates[0].errorMessage | Should Be $subFile
        $updates[0].resultGroupType | Should Be 'rerun'
        @($updates[0].subResults).Count | Should Be 2
    }

    It 'leaves subResults unattached when ADO has duplicate NotExecuted rows even if XML only saw one entry' {
        $testName = 'Microsoft.UI.Xaml.Tests.Controls.MultiplierTests.AdoDuplicateOnly'
        $subFile = '77770000_subresults.json'

        Write-SubResultsJson -FileName $subFile -Errors @('[Error]: flake') -Results @(
            @{ outcome = 'Failed'; duration = 100; errorIndex = 1 },
            @{ outcome = 'Passed'; duration = 100 }
        )

        '<assemblies><unclosed>' | Set-Content -LiteralPath (Join-Path $script:testResultsDir 'testResults-01-Broken.xml') -Encoding UTF8
        '<assemblies><assembly><collection><test name="' + $testName + '" result="Skip"><reason>' + $subFile + '</reason></test></collection></assembly></assemblies>' |
            Set-Content -LiteralPath (Join-Path $script:testResultsDir 'testResults-02-Retry.xml') -Encoding UTF8

        $script:state.Results = @(
            [pscustomobject]@{ id = 80; outcome = 'NotExecuted'; testCaseTitle = $testName; automatedTestName = $testName },
            [pscustomobject]@{ id = 81; outcome = 'NotExecuted'; testCaseTitle = $testName; automatedTestName = $testName }
        )

        Mock Write-Warning {}
        $updates = Invoke-UpdateScript

        $updates.Count | Should Be 2
        foreach ($u in $updates) {
            $u.outcome | Should Be 'Warning'
            ($u.PSObject.Properties.Name -contains 'subResults') | Should Be $false
            ($u.PSObject.Properties.Name -contains 'resultGroupType') | Should Be $false
        }
        # 1 warning for broken XML + 1 warning for ambiguous ADO duplicate.
        Assert-MockCalled Write-Warning -Times 2
    }

    It 'aborts before patching any result when ADO returns a short page' {
        $testName = 'Microsoft.UI.Xaml.Tests.Controls.MultiplierTests.ShortPageDuplicate'
        $subFile = '88881111_subresults.json'

        Write-SubResultsJson -FileName $subFile -Errors @('[Error]: flake') -Results @(
            @{ outcome = 'Failed'; duration = 100; errorIndex = 1 },
            @{ outcome = 'Passed'; duration = 100 }
        )

        # Single XML entry matches the one returned row, but the run reports 2 total tests so a short page
        # could hide a second copy with the same name and make the duplicate look unique if not checked first.
        '<assemblies><assembly><collection><test name="' + $testName + '" result="Skip"><reason>' + $subFile + '</reason></test></collection></assembly></assemblies>' |
            Set-Content -LiteralPath (Join-Path $script:testResultsDir 'testResults-ShortPage.xml') -Encoding UTF8

        $script:state.TotalTestsOverride = 2
        $script:state.Results = @(
            [pscustomobject]@{ id = 90; outcome = 'NotExecuted'; testCaseTitle = $testName; automatedTestName = $testName }
        )

        { Invoke-UpdateScript } | Should Throw 'Expected to receive 2 tests, but retrieved 1.'
        $script:state.Updates.Count | Should Be 0
    }
}
