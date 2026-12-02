# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.

[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string] $WinUIPackagePath,
    [Parameter(Mandatory)] [string] $OutputDirectory,
    [ValidateSet('x64')] [string] $Platform = 'x64',
    [ValidateSet('Release')] [string] $Configuration = 'Release',
    [string[]] $DependencySources = @(),
    [string] $RestoreConfigFile = (Join-Path $PSScriptRoot '..\..\nuget.config')
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$repoRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$WinUIPackagePath = (Resolve-Path -LiteralPath $WinUIPackagePath).Path
$RestoreConfigFile = (Resolve-Path -LiteralPath $RestoreConfigFile).Path
$OutputDirectory = [IO.Path]::GetFullPath($OutputDirectory)
if ((Test-Path -LiteralPath $OutputDirectory) -and
    @(Get-ChildItem -LiteralPath $OutputDirectory -Force).Count -ne 0)
{
    throw 'The payload output directory must be empty.'
}
$nuget = (Get-Command nuget.exe -ErrorAction Stop).Source
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual Studio C++ x64 build tools are required.' }
$msbuild = Join-Path $vs 'MSBuild\Current\Bin\amd64\MSBuild.exe'
if (-not (Test-Path -LiteralPath $msbuild)) { throw 'The x64 MSBuild host is required.' }

$packageHash = (Get-FileHash -LiteralPath $WinUIPackagePath -Algorithm SHA256).Hash
$buildRoot = Join-Path $repoRoot ('BuildOutput\perf-pilot\build\' + $packageHash.Substring(0, 16))
$feed = Join-Path $buildRoot 'feed'
$packages = Join-Path $buildRoot 'packages'
New-Item -ItemType Directory -Force -Path $feed | Out-Null
Add-Type -AssemblyName System.IO.Compression.FileSystem
$archive = [IO.Compression.ZipFile]::OpenRead($WinUIPackagePath)
try
{
    $entry = @($archive.Entries | Where-Object FullName -like '*.nuspec')
    if ($entry.Count -ne 1) { throw 'The component package must contain one nuspec.' }
    $reader = [IO.StreamReader]::new($entry[0].Open())
    try { [xml] $spec = $reader.ReadToEnd() } finally { $reader.Dispose() }
}
finally { $archive.Dispose() }
if ($spec.package.metadata.id -ne 'Microsoft.WindowsAppSDK.WinUI')
{
    throw 'Expected a Microsoft.WindowsAppSDK.WinUI component package.'
}
$version = [string]$spec.package.metadata.version
$stagedPackage = Join-Path $feed "Microsoft.WindowsAppSDK.WinUI.$version.nupkg"
if (-not (Test-Path -LiteralPath $stagedPackage))
{
    Copy-Item -LiteralPath $WinUIPackagePath -Destination $stagedPackage
}
if ((Get-FileHash -LiteralPath $stagedPackage -Algorithm SHA256).Hash -ne $packageHash)
{
    throw 'The staged component package does not match the supplied input.'
}
$sources = @($feed) + $DependencySources
if ($DependencySources.Count -eq 0)
{
    [xml] $config = Get-Content -LiteralPath $RestoreConfigFile -Raw
    foreach ($source in $config.configuration.packageSources.add)
    {
        $value = [Environment]::ExpandEnvironmentVariables([string]$source.value)
        if ([Uri]::IsWellFormedUriString($value, [UriKind]::Absolute))
        {
            $sources += $value
        }
        else
        {
            $path = Join-Path (Split-Path $RestoreConfigFile -Parent) $value
            if (Test-Path -LiteralPath $path) { $sources += $path }
        }
    }
}
$sourceList = $sources -join ';'
& $nuget install Microsoft.WindowsAppSDK.WinUI -Version $version -OutputDirectory $packages `
    -ExcludeVersion -Source $sourceList -ConfigFile $RestoreConfigFile -NonInteractive `
    -Prerelease -DirectDownload -NoHttpCache -Verbosity quiet
if ($LASTEXITCODE -ne 0) { throw 'Restoring the supplied WinUI SDK and its dependencies failed.' }
& $nuget install (Join-Path $PSScriptRoot 'App\packages.config') -OutputDirectory $packages `
    -ExcludeVersion -Source $sourceList -ConfigFile $RestoreConfigFile -NonInteractive `
    -DirectDownload -NoHttpCache -Verbosity quiet
if ($LASTEXITCODE -ne 0) { throw 'Restoring the native build tooling failed.' }

$nativeOutput = Join-Path $buildRoot 'bin\'
$nativeObjects = Join-Path $buildRoot 'obj\'
& $msbuild (Join-Path $PSScriptRoot 'App\TreeViewPerfApp.vcxproj') /nologo /v:minimal /m:1 `
    "/p:Platform=$Platform" "/p:Configuration=$Configuration" "/p:PerfPackagesDir=$packages" `
    "/p:OutDir=$nativeOutput" "/p:IntDir=$nativeObjects"
if ($LASTEXITCODE -ne 0) { throw 'Building the native performance app failed.' }
New-Item -ItemType Directory -Force -Path $OutputDirectory | Out-Null
Copy-Item -Path (Join-Path $nativeOutput '*') -Destination $OutputDirectory -Recurse
$framework = Join-Path $packages 'Microsoft.WindowsAppSDK.WinUI\runtimes-framework\win-x64\native'
$modules = @(
    foreach ($name in @('Microsoft.UI.Xaml.dll', 'Microsoft.UI.Xaml.Controls.dll'))
    {
        $expectedHash = (Get-FileHash -LiteralPath (Join-Path $framework $name) -Algorithm SHA256).Hash
        $actualHash = (Get-FileHash -LiteralPath (Join-Path $OutputDirectory $name) -Algorithm SHA256).Hash
        if ($actualHash -ne $expectedHash) { throw "The built payload substituted different framework bits: $name" }
        [ordered]@{ Name = $name; Sha256 = $actualHash }
    }
)
$redist = Get-ChildItem -Path (Join-Path $vs 'VC\Redist\MSVC\*\x64\Microsoft.VC*.CRT') -Directory |
    Sort-Object FullName -Descending | Select-Object -First 1
if (-not $redist) { throw 'The Visual C++ x64 redistributable files were not found.' }
Copy-Item -Path (Join-Path $redist.FullName '*.dll') -Destination $OutputDirectory -Force
foreach ($name in @('PerfCapture.wprp', 'markers.json', 'Run-Pilot.ps1', 'TraceValidation.psm1'))
{
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot $name) -Destination $OutputDirectory
}
New-Item -ItemType Directory -Force -Path (Join-Path $OutputDirectory 'tests') | Out-Null
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'tests\Reader.Tests.ps1') `
    -Destination (Join-Path $OutputDirectory 'tests\Reader.Tests.ps1')

$profilerRoot = Join-Path $repoRoot 'tools\WinUIProfiler'
$managedConfig = Join-Path $PSScriptRoot 'Reader\NuGet.Config'
Push-Location $profilerRoot
try
{
    & dotnet publish (Join-Path $PSScriptRoot 'Reader\TreeViewPerf.TraceReader.csproj') -c Release `
        -r win-x64 --self-contained true "-p:RestoreConfigFile=$managedConfig" `
        -o (Join-Path $OutputDirectory 'tools\reader')
    if ($LASTEXITCODE -ne 0) { throw 'Publishing the ETL reader failed.' }
}
finally { Pop-Location }
$sourceVersion = $env:BUILD_SOURCEVERSION
if (-not $sourceVersion)
{
    $sourceVersion = (& git -C $repoRoot rev-parse HEAD).Trim()
    if ($LASTEXITCODE -ne 0) { throw 'Cannot identify the app source revision.' }
}
[ordered]@{
    SchemaVersion = 1
    Platform = $Platform
    Configuration = $Configuration
    AppSourceVersion = $sourceVersion
    InputBuildId = $env:BUILD_BUILDID
    WinUIPackageVersion = $version
    WinUIPackageSha256 = $packageHash
    AppSha256 = (Get-FileHash -LiteralPath (Join-Path $OutputDirectory 'TreeViewPerfApp.exe') -Algorithm SHA256).Hash
    FrameworkModules = $modules
} | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $OutputDirectory 'manifest.json') -Encoding utf8
