# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.

[CmdletBinding()]
param(
    [String]$BinSourceRoot = "",

    [ValidateSet("x86", "x64", "arm64", "arm64ec")]
    [string]$Platform = "$env:BUILDPLATFORM",

    [ValidateSet("chk", "fre")]
    [string]$Configuration = "$env:_BuildType",

    [string][ValidateSet("DevTestSuite", "ScenarioTestSuite", "PGO", IgnoreCase = $false)]
    $Mode = "DevTestSuite",

    [switch]$ShowPayload,

    [switch]$SkipSymbols,

    [switch]$SkipWinUIGallery,

    [switch]$IncludeWebView2RuntimeInstaller,

    [switch]$Clean,

    [switch]$Quiet,

    # Native and managed TAEF tests share one generated bundle; app hosts keep their own.
    [switch]$UseSharedTestProjections,

    # Statically instrument the product DLL(s) in the payload for code coverage. Slow (several
    # minutes). See Helix\common\pipeline\coverage\Instrument-CoveragePayload.ps1 and
    # docs\testing\code-coverage.md.
    [switch]$CodeCoverage,

    # Session id(s) to bake into the instrumented DLL(s), matched to -CoverageModules by
    # position. Any missing/empty entry is auto-generated. Only used with -CodeCoverage.
    [string[]]$CoverageSessionIds = @(),

    # Where to look for the product PDBs needed to instrument for coverage. Only used with
    # -CodeCoverage. Locally the PDBs sit under $binpath\Symbols, but in the lab the drop strips
    # PDBs into a separate Symbols artifact, so the coverage pipeline downloads them and points
    # this at that folder. Empty falls back to $binpath (the local layout).
    [string]$CoverageSymbolsRoot = "",

    # Which product DLL(s) to instrument. Only used with -CodeCoverage. Defaults to just
    # Microsoft.ui.xaml.dll (the framework/core, "MUX") for this focused coverage pass.
    [string[]]$CoverageModules = @("Microsoft.ui.xaml.dll")
)

# Validate the coverage arguments before doing any of the (slow) payload work, so a malformed
# command line fails in seconds rather than after a full payload build.
#
# Guard against the classic caller mistake of passing the module list space-separated
# (-CoverageModules a.dll b.dll). PowerShell binds only the first token to the [string[]]
# parameter and quietly hands the rest to the next unbound positional parameter, which here is
# -CoverageSessionIds. That silently instruments a single module and bakes a DLL name in as its
# session id, so fail loudly instead. Module lists must be comma-separated.
if ($CodeCoverage)
{
    $strayModuleIds = @($CoverageSessionIds | Where-Object { $_ -like "*.dll" })
    if ($strayModuleIds.Count -gt 0)
    {
        Write-Host "ERROR: -CoverageSessionIds contains what look like module names: $($strayModuleIds -join ', ')." -ForegroundColor Red
        Write-Host "       This usually means -CoverageModules was passed space-separated. Use commas instead," -ForegroundColor Red
        Write-Host "       e.g. -CoverageModules Microsoft.ui.xaml.dll,Microsoft.UI.Xaml.Controls.dll" -ForegroundColor Red
        exit 1
    }
    if ($CoverageSessionIds.Count -gt $CoverageModules.Count)
    {
        Write-Host "ERROR: -CoverageSessionIds has $($CoverageSessionIds.Count) entries but -CoverageModules only has $($CoverageModules.Count)." -ForegroundColor Red
        Write-Host "       Session ids are matched to modules by position, so extra ids are always a caller bug." -ForegroundColor Red
        exit 1
    }
}

if (-not $Platform)
{
    $Platform = "x86"
}

if (-not $Configuration)
{
    $Configuration = "chk"
}

$Arch = $Platform
if($Platform -eq "x64")
{
    $Arch = "amd64"
}

$repoRoot = Split-Path -Parent $PSScriptRoot

if(!$BinSourceRoot)
{
    $BinSourceRoot = "$repoRoot\BuildOutput\bin"
}

$outpath = "$repoRoot\TestPayload\$Platform$Configuration"

$binpath = "$BinSourceRoot\$Arch$Configuration"
$genxbfPath = "$BinSourceRoot\GenXBF\$Platform"

function Print-Config
{
    if ($Quiet) { return }
    $modes = [System.Collections.ArrayList]::new()
    [void]$modes.Add('DevTestSuite')
    [void]$modes.Add('ScenarioTestSuite')
    [void]$modes.Add('PGO')
    $modes.Remove($Mode)
    Write-Host "==================================================="
    Write-Host "outpath:                           $outpath"
    Write-Host "binpath:                           $binpath"
    Write-Host "genxbfPath:                        $genxbfPath"
    Write-Host "BinSourceRoot:                     $BinSourceRoot"
    Write-Host "Platform:                          $Platform"
    Write-Host "Configuration:                     $Configuration"
    Write-Host "Skip Symbols:                      $SkipSymbols"
    Write-Host "Skip WinUIGallery:                 $SkipWinUIGallery"
    Write-Host "Show Payload:                      $ShowPayload"
    Write-Host "Mode set (manually set by -mode):  $Mode"
    Write-Host "Modes not set [X] :                $modes"
    Write-Host "==================================================="

}

Print-Config

if ($Clean -and (Test-Path $outpath))
{
    Get-ChildItem "$outpath\*" -Recurse -File | ForEach-Object { Remove-Item $_.FullName -Force }
    Get-ChildItem "$outpath\*" -Directory | ForEach-Object { Remove-Item $_.FullName -Force -Recurse }
}

$buildconfig = @{
    Platform = $Platform
    Configuration = $Configuration
}

if (-not (Test-Path $outpath))
{
    $ignore = New-Item -ItemType Directory $outpath
}

$buildconfig | ConvertTo-Json | Out-File (Join-Path $outpath "buildconfig.json")

$logFile = (Join-Path $outpath "CreateTestPayload.log")

if (Test-Path $logFile)
{
    Remove-Item $logFile
}

function Publish-Item {
    Param($source, $destinationDir, [switch]$IfExists = $false)

    if ((-not $IfExists) -or (Test-Path $source))
    {
        if (-not $Quiet) { Write-Host "Copy from '$source' to '$destinationDir'" }

        $sourceDirectory = [System.IO.Path]::GetDirectoryName($source).Trim()
        $sourceFileName = [System.IO.Path]::GetFileName($source).Trim()

        # If there was a file name specified, we don't want to copy recursively.
        # Otherwise, we do.
        if ($sourceFileName)
        {
            & robocopy "$sourceDirectory" "$destinationDir" "$sourceFileName" /XX /LOG+:$logFile | Out-Null
        }
        else
        {
            & robocopy "$sourceDirectory" "$destinationDir" "*" /E /XX /LOG+:$logFile | Out-Null
        }

        "$([Environment]::NewLine)Exit code: $global:LASTEXITCODE" | Out-File $logFile -Encoding utf8 -Append

        # robocopy returns a bunch of different exit codes to indicate exactly what happened during copy,
        # many of which indicate success.  Only exit codes 8 or above indicate failure.
        # This is kind of annoying, since most other things interpret a non-zero exit code to mean failure.
        # We'll set $LASTEXITCODE to 0 to avoid this if the exit code indicates success.
        #
        # Inquiring minds can find the full list of exit codes here:
        #
        # https://learn.microsoft.com/en-us/troubleshoot/windows-server/backup-and-storage/return-codes-used-robocopy-utility
        #
        if ($global:LASTEXITCODE -lt 8)
        {
            $global:LASTEXITCODE = 0
        }
        else
        {
            exit $global:LASTEXITCODE
        }
    }
    else
    {
        if (-not $Quiet) { Write-Host "Not copying '$source' to '$destinationDir' because it did not exist." }
    }
}

$redistPlatform = $Platform
if($Platform -eq "arm64ec")
{
    $redistPlatform = "x64"
}

if ($Mode -eq "DevTestSuite" -or $Mode -eq "ScenarioTestSuite")
{
    Publish-Item "$binpath\TAEF\*" "$outpath"
    Publish-Item "$binpath\TAEF\NetFx4.5\*" "$outpath"
    Publish-Item "$binpath\TestDependencies\localDotNet\*" "$outpath\localDotNet"
    if ($UseSharedTestProjections)
    {
        # TAEF must not bind an app-specific bundle from the shared runtime profile.
        foreach ($assemblyName in "WinRT.Interop.dll", "WinRT.Projection.dll", "WinRT.Component.dll")
        {
            $sharedAssemblyPath = "$outpath\localDotNet\$assemblyName"
            if (Test-Path -LiteralPath $sharedAssemblyPath)
            {
                Remove-Item -LiteralPath $sharedAssemblyPath -Force -ErrorAction Stop
            }
        }
    }
    Publish-Item "$binpath\TestDependencies\localDotNet\WinRT.Runtime.dll" "$outpath\"
    Publish-Item "$binpath\TestDependencies\WinUITest.cer" "$outpath"
    Publish-Item "$binpath\TestDependencies\*.cer" "$outpath\Test"
    Publish-Item "$binpath\TestDependencies\crt\vc_redist.$redistPlatform.exe" "$outpath"

    # Publish items from repo:
    Publish-Item "$repoRoot\Test\scripts\*" "$outpath"
    Publish-Item "$repoRoot\Helix\scripts\*" "$outpath"
    Publish-Item "$repoRoot\Helix\common\test\*" "$outpath"
    Publish-Item "$repoRoot\controls\tools\EnableMUXControlsTestAppManagedDebugging.*" "$outpath"
    
    Publish-Item "$binpath\TestDependencies\dotnet-windowsdesktop-runtime-installer.exe" "$outpath"
    # .NET 10 runtime for the CsWinRT 2.x test and sample apps, when the default installer is another version.
    Publish-Item "$binpath\TestDependencies\net10.0\dotnet-windowsdesktop-runtime-installer.exe" "$outpath\net10.0" -IfExists

    if ($IncludeWebView2RuntimeInstaller)
    {
        $webView2RuntimeInstaller = "$binpath\TestDependencies\tools\x64\MicrosoftEdgeWebView2RuntimeInstallerX64.exe"
        if (-not (Test-Path -LiteralPath $webView2RuntimeInstaller -PathType Leaf))
        {
            throw "The x64 Evergreen WebView2 Standalone Installer was not found at '$webView2RuntimeInstaller'."
        }

        $signature = Get-AuthenticodeSignature -FilePath $webView2RuntimeInstaller
        $signerSubject = if ($signature.SignerCertificate) { $signature.SignerCertificate.Subject } else { "<none>" }
        if ($signature.Status -ne "Valid" -or $signerSubject -notmatch "(^|,\s*)O=Microsoft Corporation(,|$)")
        {
            throw "Evergreen WebView2 Standalone Installer signature validation failed. Status: $($signature.Status); signer: $signerSubject"
        }

        Publish-Item $webView2RuntimeInstaller "$outpath\tools\x64"
    }
}

if ($Mode -eq "DevTestSuite")
{
    Publish-Item "$binpath\Product\*.dll" "$outpath"
    Publish-Item "$binpath\Product\*.dll" "$outpath\Test"
    Publish-Item "$binpath\Product\*.winmd" "$outpath\Test"
    Publish-Item "$binpath\Product\en-US\*.dll.mui" "$outpath\Test\en-US"
    Publish-Item "$binpath\Product\Microsoft.Ui.Xaml\*" "$outpath\Test\Microsoft.UI.Xaml"
    Publish-Item "$binpath\Test\" "$outpath\Test"
    Publish-Item "$binpath\TAEF\EtwProcessor.dll" "$outpath\Test"
    Publish-Item "$binpath\TAEF\TE.AppxUnitTestClient.dll" "$outpath\Test"
    Publish-Item "$binpath\TAEF\Microsoft.VisualStudio.TestPlatform.TestExecutor.WinRTCore.winmd" "$outpath\Test"
    Publish-Item "$binpath\TestDependencies\*.cmd" "$outpath"
    Publish-Item "$binpath\TestDependencies\*.dll" "$outpath"
    Publish-Item "$binpath\TestDependencies\*.exe" "$outpath"
    Publish-Item "$binpath\TestDependencies\*.winmd" "$outpath"
    Publish-Item "$binpath\TestDependencies\localDotNet\D3DCompiler_47_cor3.dll" "$outpath\Test"
    Publish-Item "$binpath\TestDependencies\localDotNet\Microsoft.Windows.SDK.NET.dll" "$outpath\Test"
    Publish-Item "$binpath\TestDependencies\crtforwarders\*.dll" "$outpath\Test"
    Publish-Item "$binpath\TestDependencies\AppX\*" "$outpath\Test"
    Publish-Item "$binpath\Test\XamlDiagnosticsTap.dll" "$outpath"
    Publish-Item "$binpath\Test\GenericXaml\generic.Xaml" "$outpath\Test\GenXbfValidation\"
    Publish-Item "$binpath\Test\GenericXaml\split\*" "$outpath\Test\GenXbfValidation\"
    Publish-Item "$genxbfPath\genxbf.dll" "$outpath\Test\GenXbfValidation\"
    Publish-Item "$binpath\product\Microsoft.WinUI.dll" "$outpath\Test\PrivateAPITests\"
    # CsWinRT 3.0 builds only: the public members the managed API surface sweep reads from the reference projection.
    Publish-Item "$binpath\test\PublicReferenceProjection\Microsoft.WinUI.dll" "$outpath\Test\PrivateAPITests\ref\" -IfExists
    Publish-Item "$binpath\test\private\Microsoft.WinUI.dll" "$outpath\Test\"
    Publish-Item "$binpath\test\private\Microsoft.WinUI.dll" "$outpath\"

    # Since API tests run within the context of TE.ProcessHost.exe, we need to make sure we use the one modified to have WinUI 3 WinRT types in its manifest.
    Publish-Item "$binpath\Test\UnpackagedApps\MUXControlsTestApp\TE.ProcessHost.exe" "$outpath\"
    
    # MUXC WebView2 test infra gets CoreWebView2 SDK Version from this DLL
    Publish-Item "$binpath\Test\UnpackagedApps\MUXControlsTestApp\Microsoft.Web.WebView2.Core.dll" "$outpath\Test"

    if (!$SkipSymbols)
    {
        Publish-Item "$binpath\Symbols\Product\Microsoft.ui.xaml.pdb" "$outpath\Test"
        Publish-Item "$binpath\Symbols\Product\Microsoft.ui.xaml.controls.pdb" "$outpath\Test"
    }
    else
    {
        # The recursive copy of Test\ picks up PDBs from UnpackagedApps/. Remove them.
        Get-ChildItem "$outpath\Test" -Recurse -Filter *.pdb -ErrorAction SilentlyContinue | Remove-Item -Force
    }
}

if ($Mode -eq "ScenarioTestSuite")
{
    # This check for ValidateReunion/ WindowsAppSDK is temporary to limit test run only for Gallery against WAP. This shall no longer be needed
    # TODO: once pipeline is ready to run all sample apps, remove this check
    if (-not ($env:BUILD_DEFINITIONNAME -and ($env:BUILD_DEFINITIONNAME.Contains("ValidateReunion") -or $env:BUILD_DEFINITIONNAME.Contains("WindowsAppSDK"))))
    {
        Publish-Item "$binpath\Samples\WinUICsDesktopSampleApp_Test\*.msix*" "$outpath\Test\"
        Publish-Item "$binpath\Samples\WinUICppDesktopSampleApp_Test\*.msix*" "$outpath\Test\"
        Publish-Item "$binpath\Samples\WinUICppIslandsSampleApp_Test\*.msix*" "$outpath\Test\"
        Publish-Item "$binpath\Samples\DisableXamlGeneratedMainCs_Test\*.msix" "$outpath\Test\"
        Publish-Item "$binpath\Samples\DisableXamlGeneratedMainNoCtorCs_Test\*.msix" "$outpath\Test\"
        Publish-Item "$binpath\Samples\DisableXamlGeneratedMainCpp_Test\*.msix" "$outpath\Test\"
        Publish-Item "$binpath\Samples\DisableXamlGeneratedMainNoCtorCpp_Test\*.msix" "$outpath\Test\"
    }
    if (-not $SkipWinUIGallery)
    {
        # The Windows App SDK MSIX tooling stamps platform/version/config into the test-package directory name,
        # e.g. WinUIGallery_x86_1.0.0.0_Debug_Test. Discover it dynamically rather than hard-coding the suffix.
        $galleryTestDir = Get-ChildItem -Path "$binpath\Samples" -Directory -Filter "WinUIGallery*Test" -ErrorAction SilentlyContinue | Select-Object -First 1
        if (-not $galleryTestDir)
        {
            throw "WinUIGallery test package directory not found under '$binpath\Samples' (expected a folder matching 'WinUIGallery*Test')."
        }
        Publish-Item "$($galleryTestDir.FullName)\WinUIGallery*.msix*" "$outpath\Test\"
        Get-ChildItem -Path "$outpath\Test" -Filter "WinUIGallery*.msix*" -File -ErrorAction SilentlyContinue |
            Where-Object { $_.Extension -in @(".msix", ".msixbundle") } |
            ForEach-Object {
                $target = Join-Path $_.DirectoryName ("WinUIGallery$($_.Extension)")
                if ($_.FullName -ne $target) { Move-Item -Path $_.FullName -Destination $target -Force }
            }
    }

    # TAEF resolves table data during discovery, even when Gallery tests are filtered out.
    Publish-Item "$binpath\Test\WinUIGalleryTestData.xml" "$outpath\Test\" -IfExists

    Publish-Item "$binpath\Test\MUXControls.Test.dll" "$outpath\Test\"
    Publish-Item "$binpath\Test\MUXTestInfra.dll" "$outpath\Test\"
    Publish-Item "$binpath\Test\Microsoft.Windows.Apps.Test.*.dll" "$outpath\Test\"

    # TODO: Remove below check
    if (-not ($env:BUILD_DEFINITIONNAME -and ($env:BUILD_DEFINITIONNAME.Contains("ValidateReunion") -or $env:BUILD_DEFINITIONNAME.Contains("WindowsAppSDK"))))
    {
        Publish-Item "$binpath\Samples\WinUICppDesktopSampleApp_Test\Dependencies\$redistPlatform\*.appx" "$outpath\Test\"
        Publish-Item "$binpath\Samples\WinUICppIslandsSampleApp_Test\Dependencies\$redistPlatform\*.appx" "$outpath\Test\"
    }

    # TODO: Remove below check
    if ((-not $SkipWinUIGallery) -and $env:BUILD_DEFINITIONNAME -and ($env:BUILD_DEFINITIONNAME.Contains("ValidateReunion") -or $env:BUILD_DEFINITIONNAME.Contains("WindowsAppSDK")))
    {
        Publish-Item "$($galleryTestDir.FullName)\Dependencies\$redistPlatform\*.msix" "$outpath\Test\"
    }

    Publish-Item "$repoRoot\Samples\TestAutomation\scripts\*" "$outpath"
}

# Select the authoritative aggregate after copying Test, which can retain older native-host sidecars.
if ($UseSharedTestProjections -and ($Mode -eq "DevTestSuite" -or $Mode -eq "ScenarioTestSuite"))
{
    $managedTestRoot = "$outpath\Test"
    # The flat Test folder can retain the helper from the earlier CsWinRT 2.x build.
    $muxTestInfraSource = "$binpath\Test\MUXTestInfra\MUXTestInfra.dll"
    if (!(Test-Path -LiteralPath $muxTestInfraSource -PathType Leaf))
    {
        throw "CsWinRT 3.0 test helper not found at '$muxTestInfraSource'."
    }
    Copy-Item -LiteralPath $muxTestInfraSource -Destination "$managedTestRoot\MUXTestInfra.dll" -Force -ErrorAction Stop

    $sharedProjectionRoot = "$binpath\Test\SharedTestProjections"
    foreach ($assemblyName in "SharedTestProjections.dll", "WinRT.Interop.dll", "WinRT.Sdk.Projection.dll", "WinRT.Host.runtimeconfig.json")
    {
        if (!(Test-Path -LiteralPath "$sharedProjectionRoot\$assemblyName" -PathType Leaf))
        {
            throw "Shared TAEF projection '$assemblyName' not found under '$sharedProjectionRoot'. Build SharedTestProjections first."
        }
    }
    # Type maps can reference package projections that remain outside the merged sidecars.
    $sharedProjectionPath = (Get-Item -LiteralPath $sharedProjectionRoot).FullName
    foreach ($dependency in Get-ChildItem -LiteralPath $sharedProjectionRoot -Filter *.dll -Recurse -File)
    {
        $relativePath = $dependency.FullName.Substring($sharedProjectionPath.Length + 1)
        $destination = Join-Path $managedTestRoot $relativePath
        New-Item -ItemType Directory -Path (Split-Path -Parent $destination) -Force -ErrorAction Stop | Out-Null
        Copy-Item -LiteralPath $dependency.FullName -Destination $destination -Force -ErrorAction Stop
    }
    foreach ($assemblyName in "SharedTestProjections.dll", "SharedTestProjections.runtimeconfig.json", "WinRT.Interop.dll", "WinRT.Projection.dll", "WinRT.Component.dll", "WinRT.Sdk.Projection.dll", "WinRT.Host.runtimeconfig.json")
    {
        $source = Join-Path $sharedProjectionRoot $assemblyName
        $destination = Join-Path $managedTestRoot $assemblyName
        if (Test-Path -LiteralPath $source -PathType Leaf)
        {
            Copy-Item -LiteralPath $source -Destination $destination -Force -ErrorAction Stop
        }
        elseif (Test-Path -LiteralPath $destination)
        {
            Remove-Item -LiteralPath $destination -Force -ErrorAction Stop
        }
    }
    Copy-Item -LiteralPath "$sharedProjectionRoot\WinRT.Sdk.Projection.dll" -Destination "$outpath\localDotNet\WinRT.Sdk.Projection.dll" -Force -ErrorAction Stop

    # Incremental builds/payloads can retain the former isolated modules and their private runtime copies.
    $obsoleteFolders = @(Get-ChildItem -LiteralPath $managedTestRoot -Directory | Where-Object {
        $_.Name -eq "SharedTestProjections" -or
        (($_.Name -like "Microsoft.UI.Xaml.Tests.Managed.*" -or $_.Name -eq "MUXControls.Test") -and
         (Test-Path -LiteralPath (Join-Path $_.FullName "$($_.Name).dll") -PathType Leaf))
    })
    foreach ($folder in $obsoleteFolders)
    {
        Remove-Item -LiteralPath $folder.FullName -Recurse -Force -ErrorAction Stop
    }
}

if ($Mode -eq "PGO")
{
    # Publish items from build:
    Publish-Item "$binpath\Product\*.dll" "$outpath\Test"
    Publish-Item "$binpath\Product\*.winmd" "$outpath\Test"
    Publish-Item "$binpath\Product\en-US\*.dll.mui" "$outpath\Test\en-US"
    Publish-Item "$binpath\Product\Microsoft.Ui.Xaml\*" "$outpath\Test\Microsoft.UI.Xaml"
    Publish-Item "$binpath\TAEF\*" "$outpath"
    Publish-Item "$binpath\TAEF\NetFx4.5\*" "$outpath"
    Publish-Item "$binpath\Test\" "$outpath\Test"
    Publish-Item "$binpath\TestDependencies\WinUITest.cer" "$outpath"
    Publish-Item "$binpath\TestDependencies\crt\vc_redist.$redistPlatform.exe" "$outpath"
    Publish-Item "$binpath\TestDependencies\pgosweep.exe" "$outpath"

    # Publish items from repo:
    Publish-Item "$repoRoot\Helix\scripts\*" "$outpath"
    Publish-Item "$repoRoot\Helix\common\test\*" "$outpath"
}

if ($ShowPayload)
{
    Get-ChildItem *.* -Recurse
}

# Code coverage: instrument the product DLL(s) in the freshly built payload.  This finds every
# copy (root, Test\, each unpackaged app), instruments once, and broadcasts, so the copy the
# test app actually loads is covered.  It needs the PDB, which lives under $binpath\Symbols
# even when the payload itself is built -SkipSymbols.
if ($CodeCoverage)
{
    Write-Host
    Write-Host "Instrumenting payload for code coverage (this can take several minutes)..."
    Write-Host "  Modules: $($CoverageModules -join ', ')"
    $instrumentScript = "$repoRoot\Helix\common\pipeline\coverage\Instrument-CoveragePayload.ps1"
    $symbolsSearchRoot = if ($CoverageSymbolsRoot) { $CoverageSymbolsRoot } else { $binpath }
    $instrumentArgs = @{ PayloadDir = $outpath; SymbolsSearchRoot = $symbolsSearchRoot; Modules = $CoverageModules }
    if ($CoverageSessionIds.Count -gt 0) { $instrumentArgs['SessionIds'] = $CoverageSessionIds }
    try
    {
        & $instrumentScript @instrumentArgs
    }
    catch
    {
        Write-Host "ERROR: Code coverage instrumentation failed: $_" -ForegroundColor Red
        exit 1
    }
    $global:LASTEXITCODE = 0
}

if (-not $Quiet) {
    Write-Host
    Write-Host "Log file: $logFile"
    Write-Host
}

Print-Config

if (-not $Quiet) {
    Write-Host
    Write-Host "Exit code: $global:LASTEXITCODE"
    Write-Host
}

exit $global:LASTEXITCODE
