# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.

param(
    [Parameter(Mandatory)] [string] $PayloadDirectory,
    [Parameter(Mandatory)] [string] $ResultsDirectory
)

$ErrorActionPreference = 'Stop'
$reader = Join-Path $PayloadDirectory 'tools\reader\TreeViewPerf.TraceReader.exe'
$tracePath = Join-Path $ResultsDirectory 'BrowseWorkspace\trace.etl'
$manifestPath = Join-Path $ResultsDirectory 'run-manifest.json'
$trace = Get-Content -LiteralPath (Join-Path $ResultsDirectory 'BrowseWorkspace\trace.json') -Raw | ConvertFrom-Json
$negativeDirectory = Join-Path $ResultsDirectory 'reader-negative-tests'
New-Item -ItemType Directory -Force -Path $negativeDirectory | Out-Null

function Assert-ReaderRejects
{
    param(
        [string] $Name, [string] $TraceFile, [string] $RunId, [string] $Manifest, [string] $Reason,
        [int] $TargetProcessId = $trace.ProcessId
    )

    $log = Join-Path $negativeDirectory "$Name.log"
    $previousPreference = $ErrorActionPreference
    try
    {
        # Windows PowerShell turns native stderr into error records; these tests expect rejection.
        $ErrorActionPreference = 'Continue'
        & $reader --trace $TraceFile --pid $TargetProcessId --scenario BrowseWorkspace --run-id $RunId `
            --manifest $Manifest --exit-code 0 --output (Join-Path $negativeDirectory "$Name.json") *> $log
        $exitCode = $LASTEXITCODE
    }
    finally { $ErrorActionPreference = $previousPreference }
    if ($exitCode -eq 0) { throw "The reader accepted invalid input: $Name" }
    if ($Reason -and (Get-Content -LiteralPath $log -Raw) -notmatch $Reason)
    {
        throw "The reader rejected $Name for an unexpected reason. See $log."
    }
    Write-Host "PASS: Reader rejected $Name."
}

Assert-ReaderRejects 'wrong-trial' $tracePath 'another-trial' $manifestPath 'trial|scenario'
Assert-ReaderRejects 'wrong-process' $tracePath $trace.RunId $manifestPath 'process|ScenarioStart|XAML' `
    -TargetProcessId ($trace.ProcessId + 1)
$wrongManifest = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
$wrongManifest.FrameworkModules[0].Sha256 = '0' * 64
$wrongManifestPath = Join-Path $negativeDirectory 'wrong-framework.json'
$wrongManifest | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath $wrongManifestPath -Encoding utf8
Assert-ReaderRejects 'wrong-framework' $tracePath $trace.RunId $wrongManifestPath 'module|payload|loaded'
$badTrace = Join-Path $negativeDirectory 'invalid.etl'
[IO.File]::WriteAllBytes($badTrace, [Text.Encoding]::ASCII.GetBytes('not a Windows ETL recording'))
Assert-ReaderRejects 'invalid-etl' $badTrace $trace.RunId $manifestPath ''
exit 0
