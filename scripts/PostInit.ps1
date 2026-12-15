param(
    [Parameter(Mandatory=$true)] [string] $repoRoot,
    [string] $Verbosity = 'quiet'
)


if ($env:BUILDPLATFORM -eq $null)
{
    if ($env:amd64)
    {
        $buildPlatform = "x64"
    }
    elseif ($env:arm64)
    {
        $buildPlatform = "arm64"
    }
    else
    {
        $buildPlatform = "x86"
    }
}
else
{
    $buildPlatform = $env:BUILDPLATFORM
}

if ($env:WINUILKGCOMPILERFEEDURI -and (Test-Path "$repoRoot\build\PipelineScripts\GetLKGCompilerPackageInfoIfNeeded.ps1"))
{
    # Install the LKG toolset when its internal feed is configured.
    # Retrieve default package info if needed.
    . $repoRoot\build\PipelineScripts\GetLKGCompilerPackageInfoIfNeeded.ps1 -SourceDirectory $repoRoot
    
    # The following call skips download of the package if it already exists locally.
    . $repoRoot\build\PipelineScripts\DownloadLKGCompiler.ps1 -SourceDirectory $repoRoot
}

[System.Collections.Generic.List[string]]$mainPkgs = @()

# Regardless of the WinUI flavor we're building,
# we also always need to build a version of GenXbf needs to match the architecture of MSBuild - x64 for VS2022, x86 for all prior versions.
# So we need x86 and x64 for GenXbf no matter what.

# The others we'll pull down as needed.
$mainPkgs.Add("packages.config")
$mainPkgs.Add("packages.x86.config")
$mainPkgs.Add("packages.x64.config")

if (($buildPlatform -ne "x86") -and ($buildPlatform -ne "x64"))
{
    $mainPkgs.Add("packages.$buildPlatform.config")
}

Write-Host "Restoring packages for build platform $buildPlatform..." -NoNewline
$installed = 0
foreach ($pkg in $mainPkgs)
{
    Write-Progress "Restoring packages for build platform $buildPlatform..." -PercentComplete (100 * $installed / $mainPkgs.Count)
    nuget restore $repoRoot\$pkg -ConfigFile $repoRoot\nuget.config -PackagesDirectory $repoRoot\packages -Verbosity $Verbosity
    $installed++
}
Write-Host -ForegroundColor Green Done.
Write-Progress "Restoring packages for build platform $buildPlatform..." -Completed

. $repoRoot\build\DownloadDotNetCoreSdk.ps1
. $repoRoot\build\DownloadDotNetRuntimeInstaller.ps1
# CsWinRT 2.x test and sample apps target .NET 10, so test machines also need its runtime.
if ($env:_DotNetMoniker -ne 'net10.0')
{
    & $repoRoot\build\DownloadDotNetRuntimeInstaller.ps1 -DotNetMoniker net10.0
}

# FrameworkUdk and WinUIDetails are consumed by raw path Import, not PackageReference, so no
# solution restore pulls them. This is the local equivalent of the pipeline's
# "Restore component dependencies" step in WinUI-InstallDependencies-Steps.yml.
Write-Host "Restoring component dependencies..."
msbuild -nologo -t:Restore $repoRoot\eng\RestoreComponentDependencies.csproj -v:$Verbosity -p:Configuration=Release -p:NugetInteractive=true

Write-Host "Restoring additional packages..."
$projectPackages = @(
    'perf\packages.config',
    'eng\BuildGenXbfForMSBuild\BuildGenXbfForMSBuild.csproj',
    # Also restored above, but that honours NUGET_PACKAGES; this pass is what lands the
    # components under $(NugetPackageDirectory), where the raw-path Imports look for them.
    'eng\RestoreComponentDependencies.csproj',
    'controls\dev\dll\packages.config',
    'XamlCompilerPrerequisites.sln',
    'dxaml\Microsoft.UI.Xaml.sln',
    'dxaml\xcp\tools\XbfParser\XbfParser.sln',
    'src\XamlCompiler\XamlCompiler.sln',
    'src\XamlCompiler\Tests\packages.config'
)

# Check if this is an OSS build. init.cmd sets the IsInternalWinUIBuild environment
# variable (true for internal ADO builds, false for OSS/public GitHub builds), mirroring
# the IsInternalWinUIBuild MSBuild property in eng\Versions.props. Internal-only perf
# packages aren't available on public feeds, so OSS builds use the smaller perf config.
if ($env:IsInternalWinUIBuild -ne 'true')
{
    # Use smaller perf config when building OSS
    $projectPackages = $projectPackages | ForEach-Object { $_ -replace 'perf\\packages.config', 'perf\packages.OSS.config' }
}

$installed = 0
foreach ($project in $projectPackages)
{
    Write-Host "Restoring $project"
    Write-Progress "Restoring additional packages..." -PercentComplete (100 * $installed / $projectPackages.Count)
    nuget restore $repoRoot\$project -ConfigFile $repoRoot\nuget.config -PackagesDirectory $repoRoot\packages -Verbosity $Verbosity
    $installed++
}
Write-Host -ForegroundColor Green Done.
Write-Progress "Restoring additional packages..." -Completed
