[CmdLetBinding()]
Param(
    [int]$RerunPassesRequiredToAvoidFailure = 5,

    [string]$AccessToken = $env:SYSTEM_ACCESSTOKEN,
    [string]$CollectionUri = $env:SYSTEM_COLLECTIONURI,
    [string]$TeamProject = $env:SYSTEM_TEAMPROJECT,
    [string]$BuildUri = $env:BUILD_BUILDURI,

    [string]$TestRunTitle,
    [string]$SubResultsDirPath,
    [string]$TestResultsDirPath,

    # Don't actually update results in AzDO. Useful for testing the script locally.
    [switch]$ReadOnlyTestMode
)


Write-Host "RerunPassesRequiredToAvoidFailure: $RerunPassesRequiredToAvoidFailure"
Write-Host "CollectionUri:                     $CollectionUri"
Write-Host "TeamProject:                       $TeamProject"
Write-Host "BuildUri:                          $BuildUri"
Write-Host "TestRunTitle:                      $TestRunTitle"
Write-Host "SubResultsDirPath:                 $SubResultsDirPath"
Write-Host "TestResultsDirPath:                $TestResultsDirPath"
Write-Host "ReadOnlyTestMode:                  $ReadOnlyTestMode"

. "$PSScriptRoot/AzurePipelinesHelperScripts.ps1"

function Get-SubResultsFileMapFromXUnitDir
{
    param(
        [string]$TestResultsDirPath
    )

    $map = @{}
    if ([string]::IsNullOrWhiteSpace($TestResultsDirPath))
    {
        return $map
    }

    if (-not (Test-Path -LiteralPath $TestResultsDirPath -PathType Container))
    {
        Write-Warning "TestResultsDirPath '$TestResultsDirPath' does not exist; skipping xUnit XML subresults lookup."
        return $map
    }

    $invalidFileNameChars = [System.IO.Path]::GetInvalidFileNameChars()
    $xmlFiles = @(Get-ChildItem -LiteralPath $TestResultsDirPath -Filter 'testResults-*.xml' -File -ErrorAction SilentlyContinue | Sort-Object -Property Name)
    foreach ($xmlFile in $xmlFiles)
    {
        $doc = $null
        try
        {
            $rawXml = Get-Content -LiteralPath $xmlFile.FullName -Raw
            if (-not [string]::IsNullOrWhiteSpace($rawXml))
            {
                [xml]$doc = $rawXml
            }
        }
        catch
        {
            Write-Warning "Failed to parse xUnit XML '$($xmlFile.FullName)': $($_.Exception.Message)"
            continue
        }

        if ($null -eq $doc)
        {
            continue
        }

        foreach ($testNode in @($doc.SelectNodes('//test[@result="Skip" or @result="Fail"]')))
        {
            if ($null -eq $testNode)
            {
                continue
            }

            $testName = $testNode.GetAttribute('name')
            if ([string]::IsNullOrWhiteSpace($testName))
            {
                continue
            }

            $resultAttr = $testNode.GetAttribute('result')
            $adoOutcome = if ($resultAttr -eq 'Skip') { 'NotExecuted' } else { 'Failed' }

            $candidateNode = if ($resultAttr -eq 'Skip')
            {
                $testNode.SelectSingleNode('reason')
            }
            else
            {
                $testNode.SelectSingleNode('failure/message')
            }

            if ($null -eq $candidateNode)
            {
                continue
            }

            $candidate = $candidateNode.InnerText.Trim()
            if (($candidate -like '*_subresults.json') -and ($candidate.IndexOfAny($invalidFileNameChars) -lt 0))
            {
                $key = "$adoOutcome|$testName"
                if (-not $map.ContainsKey($key))
                {
                    $map[$key] = New-Object 'System.Collections.Generic.Queue[string]'
                }
                $map[$key].Enqueue($candidate)
            }
        }
    }

    return $map
}

function Resolve-SubResultsFileName
{
    param(
        $TestResult,
        [hashtable]$SubResultsMapFromXml,
        [string]$SubResultsDirPath
    )

    if (($TestResult.outcome -ne 'NotExecuted') -and ($TestResult.outcome -ne 'Failed'))
    {
        return $null
    }

    if ($TestResult.errorMessage -like '*.json')
    {
        return $TestResult.errorMessage.Trim()
    }

    if (($null -eq $SubResultsMapFromXml) -or ($SubResultsMapFromXml.Count -eq 0))
    {
        return $null
    }

    $candidateNames = @()
    if (-not [string]::IsNullOrWhiteSpace($TestResult.testCaseTitle))
    {
        $candidateNames += $TestResult.testCaseTitle
    }
    if ((-not [string]::IsNullOrWhiteSpace($TestResult.automatedTestName)) -and ($TestResult.automatedTestName -ne $TestResult.testCaseTitle))
    {
        $candidateNames += $TestResult.automatedTestName
    }

    foreach ($candidateName in $candidateNames)
    {
        $key = "$($TestResult.outcome)|$candidateName"
        if ($SubResultsMapFromXml.ContainsKey($key) -and ($SubResultsMapFromXml[$key].Count -gt 0))
        {
            $fileName = $SubResultsMapFromXml[$key].Dequeue()
            if (-not [string]::IsNullOrWhiteSpace($SubResultsDirPath))
            {
                $filePath = Join-Path $SubResultsDirPath $fileName
                if (-not (Test-Path -LiteralPath $filePath -PathType Leaf))
                {
                    Write-Warning "Subresults file '$fileName' referenced in xUnit XML for test '$candidateName' was not found at '$filePath'; falling back to updating outcome without subresults."
                    return $null
                }
            }
            return $fileName
        }
    }

    return $null
}


$azureDevOpsRestApiHeaders = @{
    "Accept"="application/json"
    "Authorization"="Basic $([System.Convert]::ToBase64String([System.Text.ASCIIEncoding]::ASCII.GetBytes(":$AccessToken")))"
}

$queryUri = GetQueryTestRunsUri -CollectionUri $CollectionUri -TeamProject $TeamProject -BuildUri $BuildUri -IncludeRunDetails
Write-Host "queryUri = $queryUri"

# To account for unreliable tests, we'll iterate through all of the tests associated with this build, check to see any tests that were unreliable
# (denoted by being marked as "skipped"), and if so, we'll instead mark those tests with a warning and enumerate all of the attempted runs
# with their pass/fail states as well as any relevant error messages for failed attempts.
$testRuns = Invoke-RestMethod -Uri $queryUri -Method Get -Headers $azureDevOpsRestApiHeaders

# An older attempt can have a later completion timestamp. Run IDs select the latest
# publication, whose subresults belong to the current job attempt.
$testRunsToProcess = @($testRuns.value | where {$_.name -eq $TestRunTitle} | Sort-Object -Property "id" -Descending)

if($testRunsToProcess.Count -eq 0)
{
    Write-Host "No matching test run found with title '$TestRunTitle'. This is expected when no tests were executed (e.g. all tests filtered out by MinOSVer)."
    return 0
}

#Only process the most recent test run to handle cases where the Job got re-run:
$testRun = $testRunsToProcess[0]

if(!$ReadOnlyTestMode)
{
    Write-Host "Marking test run `"$($testRun.name)`" as in progress so we can change its results to account for unreliable tests."
    Invoke-RestMethod -Uri "$($testRun.url)?api-version=5.0" -Method Patch -Body (ConvertTo-Json @{ "state" = "InProgress" }) -Headers $azureDevOpsRestApiHeaders -ContentType "application/json" | Out-Null
}

# PublishTestResults@2 drops xUnit <reason> for skipped (NotExecuted) tests, leaving errorMessage empty.
# Build a fallback lookup from the published xUnit XML files so retried tests still attach their _subresults.json.
$subResultsMapFromXml = Get-SubResultsFileMapFromXUnitDir -TestResultsDirPath $TestResultsDirPath

# Azure DevOps Rest API returns at most 1000 results at a time. We process the results in pages of 1000.
$totalTests = $testrun.totalTests
$sizeOfPage = 1000
$pagesOfTests = [int][Math]::Ceiling($totalTests / $sizeOfPage)

$totalTestsSeen = 0
For ($page=0; $page -lt $pagesOfTests; $page++) 
{
    $numItemsToSkip = $page * $sizeOfPage

    Write-Host "Retrieving test results..."
    $testRunResultsUri = "$($testRun.url)/results?`$top=$sizeOfPage&`$skip=$numItemsToSkip&api-version=5.1"
    $testResults = Invoke-RestMethod -Uri $testRunResultsUri -Method Get -Headers $azureDevOpsRestApiHeaders

    $totalTestsSeen += $testResults.count
    
    foreach ($testResult in $testResults.value)
    {
        $subresultsFileName = Resolve-SubResultsFileName -TestResult $testResult -SubResultsMapFromXml $subResultsMapFromXml -SubResultsDirPath $SubResultsDirPath
        $testNeedsSubResultProcessing = -not [string]::IsNullOrWhiteSpace($subresultsFileName)

        if ($testNeedsSubResultProcessing)
        {
            Write-Host "  Test $($testResult.testCaseTitle) was detected as unreliable. Updating..."

            $testCaseTitle = $testResult.testCaseTitle

            if(!($testCaseTitle.Contains(".") -or $testCaseTitle.Contains(":")))
            {
                Write-Error "TestCaseTitle ($testCaseTitle) is expected to contain '.' or '::'"
                exit 1
            }

            $subResultFilePath = Join-Path $SubResultsDirPath $subresultsFileName
            $subResultsJson = Get-Content -LiteralPath $subResultFilePath -Raw

            $rerunResults = ConvertFrom-Json $subResultsJson
            

            [System.Collections.Generic.List[System.Collections.Hashtable]]$rerunDataList = @()
            $attemptCount = 0
            $passCount = 0
            $totalDuration = 0
            $errors = @($rerunResults.errors)
            
            foreach ($rerun in @($rerunResults.results))
            {
                $rerunData = @{
                    "displayName" = "Attempt #$($attemptCount + 1) - $($testResult.testCaseTitle)";
                    "durationInMs" = $rerun.duration;
                    "outcome" = $rerun.outcome;
                }

                if ($rerun.outcome -eq "Passed")
                {
                    $passCount++
                }
                
                if ($attemptCount -gt 0)
                {
                    $rerunData["sequenceId"] = $attemptCount
                }

                Write-Host "    Attempt #$($attemptCount + 1): $($rerun.outcome)"
                
                if ($rerun.outcome -ne "Passed")
                {
                    $fullErrorMessage = ""
                    if (($rerun.errorIndex -gt 0) -and ($rerun.errorIndex -le $errors.Count))
                    {
                        $fullErrorMessage = "$($errors[$rerun.errorIndex - 1])"
                    }

                    $rerunData["errorMessage"] = $fullErrorMessage
                }
                
                $attemptCount++
                $totalDuration += $rerun.duration
                $rerunDataList.Add($rerunData)
            }

            $overallOutcome = "Warning"
            
            if ($attemptCount -eq 2)
            {
                Write-Host "  Test $($testResult.testCaseTitle) passed on the immediate rerun, so we'll mark it as unreliable."
            }
            elseif ($passCount -ge $RerunPassesRequiredToAvoidFailure)
            {
                Write-Host "  Test $($testResult.testCaseTitle) passed on $passCount of $attemptCount attempts, which is greater than or equal to the $RerunPassesRequiredToAvoidFailure passes required to avoid being marked as failed. Marking as unreliable."
            }
            else
            {
                Write-Host "  Test $($testResult.testCaseTitle) passed on only $passCount of $attemptCount attempts, which is less than the $RerunPassesRequiredToAvoidFailure passes required to avoid being marked as failed. Marking as failed."
                $overallOutcome = "Failed"
            }
            
            $updateBody = ConvertTo-Json @(@{ "id" = $testResult.id; "outcome" = $overallOutcome; "errorMessage" = "$subresultsFileName"; "durationInMs" = $totalDuration; "subResults" = $rerunDataList; "resultGroupType" = "rerun" }) -Depth 5
            if(!$ReadOnlyTestMode)
            {
                Invoke-RestMethod -Uri $testRunResultsUri -Method Patch -Headers $azureDevOpsRestApiHeaders -Body $updateBody -ContentType "application/json" | Out-Null
            }
        }
        else
        {
            # Tests that pass on retry are initially reported as Ignored/NotExecuted. We update the result to Warning to make things a bit clearer.
            if ($testResult.outcome -eq "NotExecuted")
            {
                $overallOutcome = "Warning"
                $updateBody = ConvertTo-Json @(@{ "id" = $testResult.id; "outcome" = $overallOutcome; "errorMessage" = $testResult.errorMessage; }) -Depth 5
                if(!$ReadOnlyTestMode)
                {
                    Invoke-RestMethod -Uri $testRunResultsUri -Method Patch -Headers $azureDevOpsRestApiHeaders -Body $updateBody -ContentType "application/json" | Out-Null
                }
            }
        }
        
    }
}

Write-Host "Processed $totalTestsSeen / $totalTests tests"
if($totalTestsSeen -ne $totalTests)
{
    Write-Error "Expected to recieve $totalTests tests."
    exit 1
}

    
Write-Host "Finished updates. Re-marking test run `"$($testRun.name)`" as completed."
if(!$ReadOnlyTestMode)
{
    Invoke-RestMethod -Uri "$($testRun.url)?api-version=5.0" -Method Patch -Body (ConvertTo-Json @{ "state" = "Completed" }) -Headers $azureDevOpsRestApiHeaders -ContentType "application/json" | Out-Null
}
