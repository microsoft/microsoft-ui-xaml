# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.
<#
.SYNOPSIS
Resolves the latest staging LKG, downloads its x64fre/arm64fre build artifacts and optionally checks it out (WI-38b).

.DESCRIPTION
The LKG commit comes from `python -m agentstaging --store <store> lkg latest` when -Store is given (JSON with sha and
runId), otherwise from the git tag staging-lkg/latest (fetched from origin). The build artifacts (drop_amd64fre,
drop_arm64fre) are downloaded from the WinUI-Staging-Validation run that validated the LKG commit. Authentication:
SYSTEM_ACCESSTOKEN (pipelines), then `azureauth ado token`, then `az account get-access-token`.
Prints the LKG commit on the last line of output.

.EXAMPLE
.\Get-StagingLkg.ps1 -OutDir C:\lkg
.\Get-StagingLkg.ps1 -SkipDownload -Checkout -BranchName user/me/from-lkg
#>
[CmdletBinding()]
param(
    [string]$Store = '',
    [string]$Organization = 'microsoft',
    [string]$Project = 'WinUI',
    [string]$DefinitionName = 'WinUI-Staging-Validation',
    [int]$DefinitionId = 0,
    [string[]]$Archs = @('x64fre', 'arm64fre'),
    [string]$OutDir = (Join-Path (Get-Location) 'staging-lkg'),
    [switch]$SkipDownload,
    [switch]$Checkout,
    [string]$BranchName = '',
    [string]$Remote = 'origin'
)

$ErrorActionPreference = 'Stop'
$LkgTag = 'staging-lkg/latest'

function Get-ArtifactName([string]$arch)
{
    switch ($arch)
    {
        'x64fre' { 'drop_amd64fre' }
        'arm64fre' { 'drop_arm64fre' }
        default { throw "Unsupported architecture '$arch' (only x64fre and arm64fre are built in staging)." }
    }
}

function Select-LkgBuild([object[]]$Builds, [string]$Sha, [string]$RunId = '')
{
    if ($RunId)
    {
        $byId = @($Builds | Where-Object { [string]$_.id -eq $RunId })
        if ($byId.Count -gt 0) { return $byId[0] }
    }
    @($Builds | Where-Object { $_.sourceVersion -eq $Sha -and $_.result -in 'succeeded', 'partiallySucceeded' } |
        Sort-Object { [datetime]$_.finishTime } -Descending) | Select-Object -First 1
}

function ConvertFrom-LkgJson([string]$Json)
{
    $record = $Json | ConvertFrom-Json
    if (-not $record.sha) { throw 'The LKG record has no sha.' }
    [pscustomobject]@{ sha = [string]$record.sha; runId = $(if ($record.PSObject.Properties['runId']) { [string]$record.runId } else { '' }); tag = $(if ($record.PSObject.Properties['tag']) { [string]$record.tag } else { '' }) }
}

function Resolve-Lkg
{
    if ($Store)
    {
        $json = & python -m agentstaging --store $Store lkg latest
        if ($LASTEXITCODE -ne 0) { throw "agentstaging lkg latest failed ($LASTEXITCODE)." }
        return ConvertFrom-LkgJson (($json | Out-String).Trim())
    }
    git fetch $Remote "refs/tags/$($LkgTag):refs/tags/$LkgTag" --force --quiet
    if ($LASTEXITCODE -ne 0) { throw "Could not fetch tag $LkgTag from $Remote." }
    $sha = (git rev-parse "$LkgTag^{commit}").Trim()
    if ($LASTEXITCODE -ne 0 -or -not $sha) { throw "Tag $LkgTag does not resolve to a commit." }
    [pscustomobject]@{ sha = $sha; runId = ''; tag = $LkgTag }
}

function Get-AdoToken
{
    if ($env:SYSTEM_ACCESSTOKEN) { return $env:SYSTEM_ACCESSTOKEN }
    if (Get-Command azureauth -ErrorAction SilentlyContinue)
    {
        $token = (& azureauth ado token --output token 2>$null | Out-String).Trim()
        if ($LASTEXITCODE -eq 0 -and $token) { return $token }
    }
    if (Get-Command az -ErrorAction SilentlyContinue)
    {
        $token = (& az account get-access-token --resource 499b84ac-1321-427f-aa17-267ca6975798 --query accessToken -o tsv 2>$null | Out-String).Trim()
        if ($LASTEXITCODE -eq 0 -and $token) { return $token }
    }
    throw 'No Azure DevOps token: set SYSTEM_ACCESSTOKEN, or sign in with azureauth or az login.'
}

function Invoke-Ado([string]$Uri, [string]$Token)
{
    Invoke-RestMethod -Uri $Uri -Headers @{ Authorization = "Bearer $Token" }
}

function Save-LkgArtifacts($Lkg)
{
    $token = Get-AdoToken
    $base = "https://dev.azure.com/$Organization/$Project/_apis"
    $defId = $DefinitionId
    if (-not $defId)
    {
        $defs = Invoke-Ado "$base/build/definitions?name=$([uri]::EscapeDataString($DefinitionName))&api-version=7.1" $token
        if (-not $defs.value) { throw "Pipeline '$DefinitionName' was not found in $Organization/$Project." }
        $defId = $defs.value[0].id
    }
    $builds = Invoke-Ado "$base/build/builds?definitions=$defId&branchName=refs/heads/staging/agentic_signoff&statusFilter=completed&queryOrder=finishTimeDescending&`$top=200&api-version=7.1" $token
    $build = Select-LkgBuild @($builds.value) $Lkg.sha $Lkg.runId
    if (-not $build) { throw "No completed $DefinitionName run validated $($Lkg.sha)." }
    Write-Host "LKG validation run: $($build.id) ($($build._links.web.href))"

    New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
    foreach ($arch in $Archs)
    {
        $name = Get-ArtifactName $arch
        $artifact = Invoke-Ado "$base/build/builds/$($build.id)/artifacts?artifactName=$name&api-version=7.1" $token
        $zip = Join-Path $OutDir "$name.zip"
        Write-Host "Downloading $name ..."
        Invoke-WebRequest -Uri $artifact.resource.downloadUrl -Headers @{ Authorization = "Bearer $token" } -OutFile $zip
        Expand-Archive -LiteralPath $zip -DestinationPath (Join-Path $OutDir $arch) -Force
        Remove-Item -LiteralPath $zip -Force
    }
    Write-Host "Artifacts saved under $OutDir"
}

if ($MyInvocation.InvocationName -eq '.') { return }

$lkg = Resolve-Lkg
Write-Host "Latest staging LKG: $($lkg.sha) $($lkg.tag)"
if (-not $SkipDownload) { Save-LkgArtifacts $lkg }
if ($Checkout)
{
    if (-not $BranchName) { $BranchName = "user/$env:USERNAME/from-staging-lkg-$($lkg.sha.Substring(0, 8))" }
    git fetch $Remote $lkg.sha --quiet
    git switch -c $BranchName $lkg.sha
    if ($LASTEXITCODE -ne 0) { throw "Could not create branch $BranchName at $($lkg.sha)." }
}
$lkg.sha
