# Agentic staging wrapper around Helix\GenerateHelixWorkItems.ps1 (unchanged). It generates the work items with the
# shared generator and then points every work item at RunHelixWorkItem-Staging.cmd, which runs
# RunHelixWorkItem-Staging.ps1 (parameterized retries, flaky marking). All parameters are forwarded as-is.
[CmdLetBinding()]
Param(
    [Parameter(Mandatory = $true)]
    [string]$TestFilePattern,
    [Parameter(Mandatory = $true)]
    [string]$TestBinaryPath,
    [Parameter(Mandatory = $true)]
    [string]$OutputProjFile,
    [Parameter(Mandatory = $true)]
    [string]$JobTestSuiteName,
    [string]$CustomTaefQuery,
    [string]$CompositionEngineType = "",
    [string]$HostingMode,
    [string]$TargetOSVersion = "18362",
    [int]$TestExecutionMultiplier = 1,
    [bool]$RunIgnoredTests = $false,
    [bool]$IsValidateWindowsAppSDKRun = $false,
    [string]$TaefExePath,
    [string]$ExcludedTestsManifestPath
)

$ErrorActionPreference = 'Stop'
$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..\..')).Path
$generator = Join-Path $repoRoot 'Helix\GenerateHelixWorkItems.ps1'

$forward = @{}
foreach ($key in $PSBoundParameters.Keys) { $forward[$key] = $PSBoundParameters[$key] }
& $generator @forward

if (Test-Path -LiteralPath $OutputProjFile)
{
    $text = [IO.File]::ReadAllText($OutputProjFile)
    $updated = $text.Replace('\RunHelixWorkItem.cmd ', '\RunHelixWorkItem-Staging.cmd ')
    if ($updated -ne $text)
    {
        [IO.File]::WriteAllText($OutputProjFile, $updated)
    }
    $count = ([regex]::Matches($updated, 'RunHelixWorkItem-Staging\.cmd')).Count
    Write-Host "Pointed $count work item(s) in $OutputProjFile at RunHelixWorkItem-Staging.cmd."
}
