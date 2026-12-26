# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root for license information.

<#
.SYNOPSIS
Selects and restores the production PGO package without an MSBuild task host.
.PARAMETER OutputDirectory
FASTBuild-owned NuGet installation directory. Package folders omit the version.
.PARAMETER RepoRoot
Checkout containing the production PGO settings and restored helper package.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string] $OutputDirectory,
    [string] $RepoRoot
)

$ErrorActionPreference = 'Stop'
if (!$RepoRoot)
{
    $RepoRoot = "$PSScriptRoot\..\.."
}
$RepoRoot = [IO.Path]::GetFullPath($RepoRoot).TrimEnd('\')
$OutputDirectory = [IO.Path]::GetFullPath($OutputDirectory)

function Get-ProjectProperty([xml] $Project, [string] $Name)
{
    $property = $Project.SelectSingleNode("//*[local-name()='$Name']")
    if ($null -eq $property)
    {
        throw "Missing PGO property: $Name"
    }
    return $property.InnerText
}

$packagesConfig = "$RepoRoot\perf\packages.config"
if (!(Test-Path -LiteralPath $packagesConfig))
{
    $packagesConfig = "$RepoRoot\perf\packages.OSS.config"
}
[xml] $packages = Get-Content -LiteralPath $packagesConfig -Raw
$helper = $packages.packages.package | Where-Object { $_.id -ceq 'Microsoft.Internal.PGO-Helpers.Cpp' }
. "$RepoRoot\packages\$($helper.id).$($helper.version)\scripts\version.ps1"

[xml] $pgo = Get-Content -LiteralPath "$RepoRoot\perf\pgo\Microsoft.WinUI.PGO.props" -Raw
[xml] $product = Get-Content -LiteralPath "$RepoRoot\eng\winui-version.props" -Raw
$release = @{}
foreach ($part in 'Major', 'Minor', 'Patch')
{
    $propertyName = "Product${part}Version"
    $value = [Environment]::GetEnvironmentVariable($propertyName)
    if ([string]::IsNullOrEmpty($value))
    {
        $value = Get-ProjectProperty $product $propertyName
    }
    $release[$part] = [long](Get-ProjectProperty $pgo "PGOPackageVersion$part").Replace('$(' + $propertyName + ')', $value)
}
$prerelease = Get-ProjectProperty $pgo 'PGOPackageVersionPrerelease'
$branch = Get-ProjectProperty $pgo 'PGOBranch'
$packageName = Get-ProjectProperty $pgo 'PGOPackageName'
$nugetConfig = (Get-ProjectProperty $pgo 'PGONuGetConfigPath').Replace('$(ProjectRoot)', "$RepoRoot\")
$nuget = (Get-Command nuget.exe -ErrorAction Stop).Source

Push-Location -LiteralPath $RepoRoot
try
{
    $fork = Get-ForkPoint $branch
    # The task compares the full commit time, not the minute encoded in a package version.
    $forkDate = & git log -1 $fork.SHA --date=iso --pretty=format:%ad
    if ($LASTEXITCODE -ne 0)
    {
        throw 'Failed to read the PGO fork date.'
    }
    $forkTime = [DateTime]::Parse($forkDate).ToUniversalTime()

    $available = & $nuget list $packageName -Prerelease -AllVersions -NonInteractive -ConfigFile $nugetConfig
    if ($LASTEXITCODE -ne 0)
    {
        throw "Failed to list PGO packages ($LASTEXITCODE)."
    }
    $selected = $null
    foreach ($line in $available)
    {
        if (!$line.StartsWith($packageName))
        {
            continue
        }
        $fields = $line.Split(' ')
        if ($fields.Count -ne 2)
        {
            throw "Unexpected PGO package listing: $line"
        }
        $version = Make-VersionFromString $fields[1]
        if (($version.Major -eq $release.Major) -and
            ($version.Minor -eq $release.Minor) -and
            ($version.Patch -eq $release.Patch) -and
            ($version.Prerelease -ceq $prerelease) -and
            ($version.Branch -ceq $fork.BranchString) -and
            ($version.Revision -lt $forkTime) -and
            (($null -eq $selected) -or ($version.Revision -gt $selected.Revision)))
        {
            $selected = $version
        }
    }
    if ($null -eq $selected)
    {
        throw 'Could not find matching PGO package.'
    }
    $selectedVersion = Format-Version $selected
    Write-Host "PGO OPTIMIZE: picked $packageName $selectedVersion for fork $($fork.SHA)."

    $packageDirectory = Join-Path $OutputDirectory $packageName
    $archive = Join-Path $packageDirectory "$packageName.nupkg"
    if (Test-Path -LiteralPath $archive)
    {
        Add-Type -AssemblyName System.IO.Compression.FileSystem
        $zip = [IO.Compression.ZipFile]::OpenRead($archive)
        try
        {
            $reader = [IO.StreamReader]::new($zip.GetEntry("$packageName.nuspec").Open())
            try
            {
                [xml] $nuspec = $reader.ReadToEnd()
                $installedVersion = $nuspec.package.metadata.version
            }
            finally
            {
                $reader.Dispose()
            }
        }
        finally
        {
            $zip.Dispose()
        }
        # NuGet -ExcludeVersion silently skips a downgrade unless the old installation is removed.
        if ($installedVersion -cne $selectedVersion)
        {
            Remove-Item -LiteralPath $packageDirectory -Recurse -Force
        }
    }
    & $nuget install $packageName -Version $selectedVersion -Prerelease -ExcludeVersion -OutputDirectory $OutputDirectory -ConfigFile $nugetConfig -NonInteractive
    if ($LASTEXITCODE -ne 0)
    {
        throw "Failed to install PGO package ($LASTEXITCODE)."
    }
}
finally
{
    Pop-Location
}
