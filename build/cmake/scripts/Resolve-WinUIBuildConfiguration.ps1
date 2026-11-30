# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [string]$RepositoryRoot,

    [string]$BuildArtifactsDir = $env:BuildArtifactsDir,
    [string]$BuildArch = $env:_BuildArch,
    [string]$BuildType = $env:_BuildType,
    [string]$PgoBuildMode = $env:PGOBuildMode,
    [string]$RestoreFlavor = "$BuildArch$BuildType"
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$repo = [IO.Path]::GetFullPath($RepositoryRoot)
if ($BuildArch -notin @('amd64', 'ARM64') -or $BuildType -notin @('fre', 'chk') -or !$BuildArtifactsDir) {
    throw 'Run init.cmd/init.ps1 for an x64 or ARM64 flavor first.'
}
if ($PgoBuildMode -notin @('Off', 'Optimize')) {
    throw 'PGOBuildMode must come from init.cmd/init.ps1 (Optimize or Off).'
}
$buildArtifacts = [IO.Path]::GetFullPath($BuildArtifactsDir)
$flavor = "$BuildArch$BuildType"
if ($RestoreFlavor -notmatch '^(amd64|ARM64)(chk|fre)$') {
    throw "Unsupported restore flavor: $RestoreFlavor"
}
$inputs = [Collections.Generic.List[string]]::new()
$inputSet = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)

function Register-Input([string]$Path) {
    $fullPath = [IO.Path]::GetFullPath($Path)
    if ($inputSet.Add($fullPath)) {
        $inputs.Add($fullPath)
    }
    return $fullPath
}

function Read-XmlFile([string]$Path) {
    $fullPath = Register-Input $Path
    return [xml][IO.File]::ReadAllText($fullPath)
}

function Read-JsonFile([string]$Path) {
    $fullPath = Register-Input $Path
    return (Get-Content -Raw -LiteralPath $fullPath | ConvertFrom-Json)
}

$versions = Read-XmlFile "$repo\eng\Versions.props"
$internal = $false
$mono = $null
$directory = Get-Item -LiteralPath $repo
while ($directory) {
    $candidate = Join-Path $directory.FullName 'WindowsAppSDK.PackageVersion.props'
    if (Test-Path -LiteralPath $candidate) {
        $mono = Read-XmlFile $candidate
        break
    }
    $directory = $directory.Parent
}

function Get-LiteralProperty([xml]$Document, [string]$Name) {
    $nodes = @($Document.SelectNodes("/*[local-name()='Project']/*[local-name()='PropertyGroup']/*[local-name()='$Name']"))
    if ($nodes.Count -ne 1 -or $nodes[0].GetAttribute('Condition') -or $nodes[0].ParentNode.GetAttribute('Condition')) {
        throw "Expected one unconditional $Name property."
    }
    $value = $nodes[0].InnerText.Trim()
    if (!$value -or $value -match '[$()]') {
        throw "Unsupported $Name expression: $value"
    }
    return $value
}

function Get-Version([string]$Name) {
    $nodes = $versions.SelectNodes("/Project/PropertyGroup/$Name")
    $value = [Environment]::GetEnvironmentVariable($Name)
    foreach ($node in $nodes) {
        $condition = ($node.ParentNode.GetAttribute('Condition') + $node.GetAttribute('Condition')).Replace(' ', '')
        $apply = if ($condition -eq "'`$($Name)'==''") { !$value } else { switch ($condition) {
            '' { $true }
            "'`$(IsInternalWinUIBuild)'!='true'" { !$internal }
            "'`$(WindowsAppSDKPackageVersionProps)'!=''" { $null -ne $mono }
            default { throw "Unsupported condition for ${Name}: $condition" }
        } }
        if (!$apply) {
            continue
        }
        $value = $node.InnerText.Trim()
        if ($value -match '^\$\(\[MSBuild\]::ValueOrDefault\(''\$\(WindowsAppSDKVersionPinned\)'', ''([^'']+)''\)\)$') {
            $value = $Matches[1]
            if ($env:WindowsAppSDKVersionPinned) { $value = $env:WindowsAppSDKVersionPinned }
        }
        $value = [regex]::Replace($value, '\$\((\w+)\)', {
            param($match)
            $property = $match.Groups[1].Value
            if ($mono -and $property -like '*PackageVersion') {
                if ($mono.SelectNodes('/Project/Import').Count) {
                    throw 'Imported mono-build version files are not supported by the FASTBuild resolver.'
                }
                return Get-LiteralProperty $mono $property
            }
            return Get-Version $property
        })
    }
    if (!$value -or $value -match '[$()]') {
        throw "Missing or unsupported $Name in eng\Versions.props: $value"
    }
    return $value
}

$values = [ordered]@{}
$pathValueNames = [Collections.Generic.List[string]]::new()
function Add-Value([string]$Name, [string]$Value) {
    if (!$Value -or $Value -match "[`r`n]") { throw "Invalid FASTBuild value: $Name" }
    $values[$Name] = $Value
}
function Add-PathValue([string]$Name, [string]$Value) {
    Add-Value $Name $Value
    if (!$pathValueNames.Contains($Name)) {
        $pathValueNames.Add($Name)
    }
}

function Get-ConfigPackageRoot([string]$Config, [string]$Id) {
    $document = Read-XmlFile "$repo\$Config"
    $packages = @($document.packages.package | Where-Object { $_.id -eq $Id })
    if ($packages.Count -ne 1) { throw "Expected one $Id in $Config." }
    return "$repo\packages\$Id.$($packages[0].version)"
}

function Get-PackageRoot([string]$Id, [string]$Version) {
    return "$repo\packages\$($Id.ToLowerInvariant())\$($Version.ToLowerInvariant())"
}

function Get-TargetingPackRoot([string]$Id, [string]$Version) {
    $installed = "$repo\.dotnet\packs\$Id\$Version"
    if (Test-Path -LiteralPath $installed) { return $installed }
    return Get-PackageRoot $Id $Version
}

Push-Location $repo
try {
    $dotnet = Register-Input "$repo\.dotnet\dotnet.exe"
    if (Test-Path -LiteralPath "$repo\global.json" -PathType Leaf) {
        $null = Register-Input "$repo\global.json"
    }
    $sdkVersion = & $dotnet --version
    if ($LASTEXITCODE -ne 0 -or @($sdkVersion).Count -ne 1 -or $sdkVersion -notmatch '^\d+\.\d+\.\d+[-\w.]*$') {
        throw 'Repo-local dotnet could not select an SDK using global.json.'
    }
} finally {
    Pop-Location
}
$sdkRoot = "$repo\.dotnet\sdk\$sdkVersion"
$bundled = Read-XmlFile "$sdkRoot\Microsoft.NETCoreSdk.BundledVersions.props"
$compilerVersions = Read-XmlFile "$sdkRoot\Roslyn\Microsoft.Managed.Core.CurrentVersions.targets"
$compilerApi = [version](Get-LiteralProperty $compilerVersions CompilerApiVersion).Replace('roslyn', '')
$net6 = $bundled.SelectSingleNode('/Project/ItemGroup/KnownFrameworkReference[@Include="Microsoft.NETCore.App" and @TargetFramework="net6.0"]')
$link = $bundled.SelectSingleNode('/Project/ItemGroup/KnownILLinkPack[@TargetFramework="net6.0"]')
if (!$net6 -or !$link) { throw 'Selected SDK has no .NET 6 targeting/ILLink pack metadata.' }
Add-PathValue DotNetSdkRoot $sdkRoot
Add-PathValue Net8TargetingPackRoot (Get-TargetingPackRoot 'Microsoft.NETCore.App.Ref' (Get-Version Net8TargetingPackVersion))
Add-PathValue Net6TargetingPackRoot (Get-TargetingPackRoot $net6.TargetingPackName $net6.TargetingPackVersion)
$platform = Get-Version WindowsAppSdkTargetPlatformVersion
Add-Value WindowsAppSdkTargetPlatformVersion $platform
Add-Value WindowsTargetPlatformMinVersion (Get-Version WindowsTargetPlatformMinVersion)
Add-Value WindowsAppSdkTargetFrameworkMoniker (Get-Version WindowsAppSdkTargetFrameworkMoniker)
Add-Value ProductPackageVersion (Get-Version WinUIVersion)
$licenseVariant = 'release'
if ($env:ProductPrereleaseTag) { $licenseVariant = 'preview' }
if ($env:ProductPrereleaseTag -eq 'stable') { $licenseVariant = 'release' }
$componentLicense = "$repo\packaging\license.txt"
$configuredLicense = "$repo\WindowsAppSDKConfig\NuGetLicense\$licenseVariant\license.txt"
if (Test-Path -LiteralPath $configuredLicense -PathType Leaf) {
    $componentLicense = $configuredLicense
}
Add-PathValue ProductComponentLicense (Register-Input $componentLicense)
$sdkVersions = Read-XmlFile "$repo\controls\SdkVersion.props"
Add-Value SDKVersion19H1 (Get-LiteralProperty $sdkVersions SDKVersion19H1)
Add-PathValue WindowsSdkNetRefPackRoot (Get-PackageRoot 'Microsoft.Windows.SDK.NET.Ref' ($platform.TrimEnd('0') + (Get-Version MicrosoftWindowsSDKNetRefPackVersionSuffixOverride)))
Add-PathValue CsWinRTRoot (Get-PackageRoot 'Microsoft.Windows.CsWinRT' (Get-Version MicrosoftCsWinRTPackageVersion))
Add-PathValue ILLinkAnalyzersRoot (Get-PackageRoot 'Microsoft.NET.ILLink.Analyzers' $link.ILLinkPackVersion)
Add-PathValue WinUIDetailsRoot (Get-PackageRoot (Get-Version WinUIDetailsPackageName) (Get-Version WinUIDetailsNugetVersion))
Add-PathValue FrameworkUdkRoot (Get-PackageRoot (Get-Version FrameworkUdkPackageName) (Get-Version FrameworkUdkPackageVersion))
Add-PathValue IxpRoot (Get-PackageRoot (Get-Version LiftedIXPTransportPackageName) (Get-Version IxpTransportPackageVersion))
Add-PathValue FoundationRoot (Get-PackageRoot (Get-Version ProjectReunionFoundationTransportPackageName) (Get-Version FoundationTransportPackageVersion))
$ixpPlatform = Get-Version CurrentLiftedIXPTargetPlatformVersion
$ixpMetadata = "$($values.IxpRoot)\metadata\$ixpPlatform"
$foundationMetadata = "$($values.FoundationRoot)\metadata"
$runtimePrefix = 'runtimes-framework\win'
if ($internal) {
    $ixpMetadata = "$($values.IxpRoot)\lib\uap$($ixpPlatform.Substring(0, 10))"
    $foundationMetadata = "$($values.FoundationRoot)\lib\uap10.0"
    $runtimePrefix = 'runtimes\win10'
}
Add-PathValue IxpMetadataRoot $ixpMetadata
Add-PathValue FoundationMetadataRoot $foundationMetadata
Add-PathValue ExternalRuntimePrefix $runtimePrefix

$legacy = @{
    WilRoot = 'Microsoft.Windows.ImplementationLibrary'
    WebView2Root = 'Microsoft.Web.WebView2'
    AbiWinRTRoot = 'Microsoft.Windows.AbiWinRT'
    TestInProductionRoot = 'Microsoft.Internal.Windows.TestInProduction'
    TaefRoot = 'Microsoft.Taef'
    WindowsSdkContractsRoot = 'Microsoft.Windows.SDK.Contracts'
    MuxCustomBuildTasksRoot = 'MUXCustomBuildTasks'
    LocalizationRoot = 'Microsoft.Internal.WinUILocalizationResources'
}
foreach ($name in ($legacy.Keys | Sort-Object)) {
    Add-PathValue $name (Get-ConfigPackageRoot 'packages.config' $legacy[$name])
}
Add-PathValue TestInProductionStubRoot $values.TestInProductionRoot
if (Test-Path -LiteralPath "$repo\packages\Microsoft.Windows.TestInProduction") {
    Add-PathValue TestInProductionRoot (Get-ConfigPackageRoot 'build\packages.TestInProduction.config' 'Microsoft.Windows.TestInProduction')
}
Add-PathValue ControlsWilRoot (Get-ConfigPackageRoot 'controls\dev\dll\packages.config' 'Microsoft.Windows.ImplementationLibrary')
Add-PathValue TabularWilRoot (Get-ConfigPackageRoot 'controls\dev\dll-tabular\packages.config' 'Microsoft.Windows.ImplementationLibrary')
Add-PathValue CppWinRTRoot (Get-ConfigPackageRoot 'controls\dev\dll\packages.config' 'Microsoft.Windows.CppWinRT')
$packages = Read-XmlFile "$repo\packages.config"
$sdkPackageVersion = ($packages.packages.package | Where-Object id -eq 'Microsoft.Windows.SDK.cpp').version
$sdkTargetPlatform = $sdkPackageVersion.Substring(0, $sdkPackageVersion.LastIndexOf('.')) + '.0'
$uwpRoot = Get-PackageRoot 'Microsoft.NETCore.UniversalWindowsPlatform' ($packages.packages.package | Where-Object id -eq 'Microsoft.NETCore.UniversalWindowsPlatform').version
# Use the architecture-neutral desktop task assembly, not the SDK host's R2R image.
$nugetFrameworks = Register-Input "$sdkRoot\Sdks\Microsoft.NET.Sdk\tools\net472\NuGet.Frameworks.dll"
Add-Type -Path $nugetFrameworks
$uwpFrameworks = [NuGet.Frameworks.NuGetFramework[]]@(
    [IO.Directory]::GetDirectories("$uwpRoot\ref") | ForEach-Object {
        [NuGet.Frameworks.NuGetFramework]::ParseFolder([IO.Path]::GetFileName($_))
    }
)
$uwpTarget = [NuGet.Frameworks.NuGetFramework]::ParseFolder("uap$sdkTargetPlatform")
$uwpNearest = [NuGet.Frameworks.FrameworkReducer]::new().GetNearest($uwpTarget, $uwpFrameworks)
if (!$uwpNearest) { throw "No compatible UWP reference group for $sdkTargetPlatform." }
Add-PathValue UwpReferenceRoot "$uwpRoot\ref\$($uwpNearest.GetShortFolderName())"
$webViewRoot = Get-PackageRoot 'Microsoft.Web.WebView2' ($packages.packages.package | Where-Object id -eq 'Microsoft.Web.WebView2').version
$webViewTargets = Read-XmlFile "$webViewRoot\build\Common.targets"
$projectionTfm = $values.WindowsAppSdkTargetFrameworkMoniker.Split('-')[0]
$webViewReferences = @($webViewTargets.SelectNodes("//*[local-name()='Reference']") | Where-Object {
    $_.GetAttribute('Include') -like "*\lib_manual\$projectionTfm-windows*\Microsoft.Web.WebView2.Core.Projection.dll"
})
if ($webViewReferences.Count -ne 1) { throw "No unique WebView2 projection for $projectionTfm." }
Add-PathValue WebView2Projection ($webViewReferences[0].GetAttribute('Include').Replace('$(NugetRoot)', $webViewRoot))
$buildToolsRoot = Get-ConfigPackageRoot 'packages.config' 'Microsoft.Windows.SDK.BuildTools'
$buildTools = Read-XmlFile "$buildToolsRoot\build\Microsoft.Windows.SDK.BuildTools.props"
$toolsArch = $env:WindowsSDKBuildToolsArchFolder
if (!$toolsArch) {
    $toolsArch = 'x86'
    if ([Runtime.InteropServices.RuntimeInformation]::ProcessArchitecture -in @('X64', 'Arm64')) { $toolsArch = 'x64' }
}
$buildToolsBin = "$buildToolsRoot\bin\$(Get-LiteralProperty $buildTools WindowsSDKBuildToolsVersion)\$toolsArch"
Add-PathValue WindowsSdkBuildToolsBin $buildToolsBin
Add-PathValue MakePriExecutable "$buildToolsBin\MakePri.exe"

$hostArchitecture = switch ([Runtime.InteropServices.RuntimeInformation]::OSArchitecture) {
    'X64' { 'x64' }
    'Arm64' { 'arm64' }
    default { throw 'The build host must be x64 or ARM64.' }
}
$msbuildArchitecture = if ($hostArchitecture -eq 'x64') { 'amd64' } else { 'arm64' }
Add-Value BuildHostArchitecture $hostArchitecture
Add-PathValue HostWindowsSdkLibraryRoot "$(Get-ConfigPackageRoot "packages.$hostArchitecture.config" "Microsoft.Windows.SDK.cpp.$hostArchitecture")\c"
if (!$env:VSINSTALLDIR -or !$env:VCToolsInstallDir -or !$env:VCToolsRedistDir) {
    throw 'VSINSTALLDIR, VCToolsInstallDir, and VCToolsRedistDir must come from init.cmd/init.ps1.'
}
$redistRoot = (Get-Item -LiteralPath $env:VCToolsRedistDir).FullName
$redistArch = if ($BuildArch -eq 'ARM64') { 'arm64' } else { 'x64' }
$oneCoreRedistRoot = Join-Path $redistRoot "onecore\$redistArch"
if (!(Test-Path -LiteralPath $oneCoreRedistRoot -PathType Container)) {
    throw "Missing initialized onecore VC redist directory: $oneCoreRedistRoot"
}
$crtDirectories = @(Get-ChildItem -LiteralPath $oneCoreRedistRoot -Directory | Where-Object {
    $_.Name -match '^Microsoft\.VC\d+\.CRT$'
})
if ($crtDirectories.Count -ne 1) {
    throw "Expected one VC redist family under $oneCoreRedistRoot."
}
$redistFamily = [IO.Path]::GetFileNameWithoutExtension($crtDirectories[0].Name)
foreach ($group in @('CRT', 'OpenMP')) {
    $groupDirectory = Join-Path $oneCoreRedistRoot "$redistFamily.$group"
    if (!(Test-Path -LiteralPath $groupDirectory -PathType Container)) {
        throw "Missing initialized VC redist directory: $groupDirectory"
    }
}
Add-PathValue MSBuildExecutable "$env:VSINSTALLDIR\MSBuild\Current\Bin\$msbuildArchitecture\MSBuild.exe"
Add-PathValue VCMeta32 "$env:VCToolsInstallDir\bin\Hostx64\x86\vcmeta.dll"
Add-PathValue VCMeta64 "$env:VCToolsInstallDir\bin\Hostx64\x64\vcmeta.dll"
Add-PathValue VCToolsRedistDir $redistRoot
Add-Value VCToolsRedistFamily $redistFamily
$folders = Read-XmlFile "$repo\eng\folderpaths.props"
$clrNodes = @($folders.SelectNodes('/Project/PropertyGroup/CLR_REF_PATH') | Where-Object {
    $_.GetAttribute('Condition') -eq "'`$(arch)'=='$BuildArch'"
})
if ($clrNodes.Count -ne 1) { throw 'No unique CLR_REF_PATH for the initialized architecture.' }
Add-PathValue ClrReferenceRoot ($clrNodes[0].InnerText.Replace('$(SystemRoot)', $env:SystemRoot))
$product = Read-XmlFile "$repo\eng\winui-version.props"
$productNumbers = @{}
foreach ($name in @('ProductMajorVersion', 'ProductMinorVersion', 'ProductPatchVersion', 'ProductBuildVersion')) {
    $node = $product.SelectSingleNode("/*[local-name()='Project']/*[local-name()='PropertyGroup']/*[local-name()='$name']")
    if (!$node -or $node.GetAttribute('Condition').Replace(' ', '') -ne "`$($name)==''") {
        throw "Unsupported default for $name in eng\winui-version.props."
    }
    $number = [Environment]::GetEnvironmentVariable($name)
    if (!$number) { $number = $node.InnerText }
    if ($number -notmatch '^\d+$') { throw "Invalid ${name}: $number" }
    $productNumbers[$name] = $number
    Add-Value $name $number
}
$productVersion = "$($productNumbers.ProductMajorVersion).$($productNumbers.ProductMinorVersion).$($productNumbers.ProductPatchVersion)"
Add-Value ProductAssemblyVersion "$productVersion.0"
Add-Value ProductAssemblyFileVersion "$productVersion.$($productNumbers.ProductBuildVersion)"
$projectionTitle = "Microsoft.WinUI v$productVersion.0"
if ($env:ProductPrereleaseTag) { $projectionTitle += "-$($env:ProductPrereleaseTag)" }
Add-Value ProjectionAssemblyTitle $projectionTitle

# Only architecture-neutral framework targets are read, so host tools can reuse
# the initialized flavor's restore. Do not merge multi-target library tables.
$contexts = @(
    @{ Name = 'Compiler472'; Path = 'src\XamlCompiler'; Target = '.NETFramework,Version=v4.7.2'; Packages = @(
        'Microsoft.Build', 'Microsoft.Build.Framework', 'Microsoft.Build.Utilities.Core', 'Microsoft.VisualStudio.ProjectSystem',
        'Microsoft.VisualStudio.Setup.Configuration.Interop', 'System.Buffers', 'System.Collections.Immutable', 'System.Memory',
        'System.Numerics.Vectors', 'System.Reflection.Metadata', 'System.Runtime.CompilerServices.Unsafe', 'System.Threading.Tasks.Dataflow'
    ) },
    @{ Name = 'Compiler8'; Path = 'src\XamlCompiler'; Target = 'net8.0'; Packages = @(
        'Microsoft.Build', 'Microsoft.Build.Framework', 'Microsoft.Build.Utilities.Core',
        'System.CodeDom', 'System.Security.Permissions', 'System.Windows.Extensions'
    ) },
    @{ Name = 'CompilerIO'; Path = 'src\XamlCompiler\Exe\Microsoft.UI.Xaml.Markup.Compiler.IO'; Target = '.NETStandard,Version=v2.0'; Packages = @(
        'Microsoft.Bcl.AsyncInterfaces', 'Microsoft.Build', 'Microsoft.Build.Framework', 'Microsoft.Build.Utilities.Core',
        'Microsoft.Win32.Registry', 'NETStandard.Library', 'System.Buffers', 'System.Collections.Immutable', 'System.Memory',
        'System.Numerics.Vectors', 'System.Reflection.Metadata', 'System.Reflection.TypeExtensions',
        'System.Runtime.CompilerServices.Unsafe', 'System.Runtime.Loader', 'System.Text.Encoding.CodePages',
        'System.Text.Json', 'System.Text.Encodings.Web', 'System.Threading.Tasks.Dataflow', 'System.Threading.Tasks.Extensions'
    ) },
    @{ Name = 'CompilerInterop'; Path = 'src\XamlCompiler\Exe\Microsoft.UI.Xaml.Markup.Compiler.MSBuildInterop'; Target = '.NETStandard,Version=v2.0'; Packages = @(
        'Microsoft.Build.Framework', 'Microsoft.Build.Utilities.Core', 'Microsoft.Win32.Registry', 'NETStandard.Library',
        'System.Collections.Immutable', 'System.Text.Encoding.CodePages'
    ) },
    @{ Name = 'CompilerExe'; Path = 'src\XamlCompiler\Exe'; Target = '.NETFramework,Version=v4.7.2'; Packages = @(
        'Microsoft.Bcl.AsyncInterfaces', 'System.Buffers', 'System.Collections.Immutable', 'System.Memory', 'System.Numerics.Vectors',
        'System.Reflection.Metadata', 'System.Runtime.CompilerServices.Unsafe', 'System.Text.Encodings.Web', 'System.Text.Json', 'System.ValueTuple',
        'Microsoft.Build', 'Microsoft.Build.Framework', 'Microsoft.Build.Utilities.Core', 'Microsoft.VisualStudio.Setup.Configuration.Interop',
        'System.Threading.Tasks.Dataflow', 'System.Threading.Tasks.Extensions'
    ) }
)
function Get-RestoredPackageRoot($Assets, [string]$Key) {
    $library = $Assets.libraries.PSObject.Properties[$Key].Value
    foreach ($folder in $Assets.packageFolders.PSObject.Properties.Name) {
        $candidate = Join-Path $folder $library.path.Replace('/', '\')
        $metadata = "$candidate\.nupkg.metadata"
        if (Test-Path -LiteralPath $metadata) {
            $null = Register-Input $metadata
            return $candidate
        }
    }
    throw "Package $Key is not restored in the configured NuGet folders."
}

function Get-NetFxReferenceRoot($Assets, [string]$Target) {
    $framework = [Runtime.Versioning.FrameworkName]::new($Target)
    $root = $env:TargetFrameworkRootPath
    if (!$root) {
        $root = $env:ReferenceAssemblyRoot
        if (!$root -or ![IO.Directory]::Exists([IO.Path]::GetFullPath($root))) {
            $programFiles = [Environment]::GetFolderPath([Environment+SpecialFolder]::ProgramFilesX86)
            if (!$programFiles) { $programFiles = [Environment]::GetFolderPath([Environment+SpecialFolder]::ProgramFiles) }
            $root = Join-Path $programFiles 'Reference Assemblies\Microsoft\Framework'
        }
    }

    $id = 'Microsoft.NETFramework.ReferenceAssemblies.net' + $framework.Version.ToString().Replace('.', '')
    $pack = @($Assets.targets.PSObject.Properties[$Target].Value.PSObject.Properties | Where-Object { $_.Name.Split('/')[0] -eq $id })
    if ($pack.Count -gt 1) { throw "Expected one $id in the $Target restore graph." }
    if ($pack.Count -eq 1) {
        $packageRoot = Get-RestoredPackageRoot $Assets $pack[0].Name
        $library = $Assets.libraries.PSObject.Properties[$pack[0].Name].Value
        $files = @($library.files | Where-Object { $_ -eq "build/$id.targets" })
        if ($files.Count -ne 1) { throw "Missing reference-assembly targets in $id." }
        $file = Join-Path $packageRoot $files[0].Replace('/', '\')
        $targets = Read-XmlFile $file
        $nodes = @($targets.SelectNodes("/*[local-name()='Project']/*[local-name()='PropertyGroup']/*[local-name()='TargetFrameworkRootPath']"))
        if ($nodes.Count -ne 1) { throw "Expected one TargetFrameworkRootPath in $file." }
        $root = $nodes[0].InnerText.Replace('$(MSBuildThisFileDirectory)', ([IO.Path]::GetDirectoryName($file) + '\'))
        if (!$root -or $root -match '\$\(') { throw "Unsupported TargetFrameworkRootPath in ${file}: $root" }
    }

    $roots = @($root) + @("$env:TargetFrameworkFallbackSearchPaths" -split ';' | Where-Object { $_ })
    foreach ($candidateRoot in $roots) {
        $candidate = [IO.Path]::GetFullPath((Join-Path $candidateRoot "$($framework.Identifier)\v$($framework.Version)"))
        $redist = Join-Path $candidate 'RedistList\FrameworkList.xml'
        if (!(Test-Path -LiteralPath $redist -PathType Leaf)) { continue }
        $list = Read-XmlFile $redist
        if ($list.DocumentElement.GetAttribute('IncludeFramework')) {
            throw "Chained reference assemblies are not supported by the FASTBuild compiler references: $redist"
        }
        return $candidate
    }
    throw "Missing $Target reference assemblies in the MSBuild reference roots. Install the targeting pack or run the existing restore."
}

$assetCache = @{}
foreach ($context in $contexts) {
    $path = Join-Path $buildArtifacts "obj\$RestoreFlavor\$($context.Path)\project.assets.json"
    if (!$assetCache.ContainsKey($path)) {
        if (!(Test-Path -LiteralPath $path)) { throw "Missing NuGet restore output: $path. Run the existing restore first." }
        $assetCache[$path] = Read-JsonFile $path
    }
    $assets = $assetCache[$path]
    $target = $assets.targets.PSObject.Properties[$context.Target]
    if (!$target) { throw "Missing target $($context.Target) in $path." }
    if ($context.Name -eq 'Compiler472') {
        Add-PathValue NetFxReferenceRoot (Get-NetFxReferenceRoot $assets $context.Target)
    }
    foreach ($id in $context.Packages) {
        $entries = @($target.Value.PSObject.Properties | Where-Object { $_.Name.Split('/')[0] -eq $id })
        if ($entries.Count -ne 1) { throw "Expected one $id in $path [$($context.Target)]." }
        $library = $assets.libraries.PSObject.Properties[$entries[0].Name].Value
        $root = Get-RestoredPackageRoot $assets $entries[0].Name
        Add-PathValue "$($context.Name)$($id.ToLowerInvariant().Replace('.', ''))Root" $root
        if ($id -eq 'System.Text.Json') {
            $analyzers = @($library.files | ForEach-Object {
                if ($_ -match '^analyzers/dotnet/roslyn(\d+\.\d+)/cs/System.Text.Json.SourceGeneration.dll$') {
                    $api = [version]$Matches[1]
                    if ($api -le $compilerApi) { [pscustomobject]@{ Api = $api; Path = $_ } }
                }
            } | Sort-Object Api -Descending)
            if (!$analyzers.Count) { throw "No compatible System.Text.Json analyzer for Roslyn $compilerApi." }
            Add-PathValue "$($context.Name)JsonAnalyzer" (Join-Path $root $analyzers[0].Path.Replace('/', '\'))
        }
    }
}

foreach ($assembly in @(
    @{ Name = 'Json'; Root = 'CompilerExesystemtextjsonRoot'; File = 'lib\net461\System.Text.Json.dll' },
    @{ Name = 'Immutable'; Root = 'CompilerExesystemcollectionsimmutableRoot'; File = 'lib\net462\System.Collections.Immutable.dll' },
    @{ Name = 'Memory'; Root = 'CompilerExesystemmemoryRoot'; File = 'lib\net461\System.Memory.dll' },
    @{ Name = 'Unsafe'; Root = 'CompilerExesystemruntimecompilerservicesunsafeRoot'; File = 'lib\net461\System.Runtime.CompilerServices.Unsafe.dll' }
)) {
    $assemblyPath = Register-Input (Join-Path $values[$assembly.Root] $assembly.File)
    $identity = [Reflection.AssemblyName]::GetAssemblyName($assemblyPath)
    Add-Value "Compiler$($assembly.Name)AssemblyVersion" $identity.Version.ToString()
}

return [pscustomobject][ordered]@{
    Flavor = $flavor
    RepositoryRoot = $repo
    BuildArtifactsDir = $buildArtifacts
    PgoBuildMode = $PgoBuildMode
    Values = $values
    PathValueNames = [string[]]$pathValueNames
    Inputs = [string[]]$inputs
}
