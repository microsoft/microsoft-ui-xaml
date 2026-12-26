# Copyright (c) Microsoft Corporation and Contributors.
# Licensed under the MIT License.

[CmdletBinding()]
param([string]$RepoRoot)

Set-StrictMode -Version 2.0
$ErrorActionPreference = 'Stop'

if ([string]::IsNullOrWhiteSpace($RepoRoot))
{
    $RepoRoot = Join-Path $PSScriptRoot '..\..'
}
$RepoRoot = [System.IO.Path]::GetFullPath($RepoRoot)

$yamlPath = Join-Path $RepoRoot 'build\AzurePipelinesTemplates\WinUI-BuildMUXProject-Steps.yml'
$yaml = [System.IO.File]::ReadAllText($yamlPath)

$verifyMatch = [regex]::Match(
    $yaml,
    "(?s)displayName: 'Consume product: verify provenance and resolve legacy fallback'.*?script: \|\r?\n(.*?)\r?\n    - \$\{\{ each component")
if (-not $verifyMatch.Success)
{
    throw "Could not extract provenance verification script from $yamlPath."
}
$script:verifyScript = ($verifyMatch.Groups[1].Value -replace '(?m)^          ', '')

$stageMatch = [regex]::Match(
    $yaml,
    "(?s)displayName: 'Consume product: stage component packages \+ pin version'.*?script: \|\r?\n(.*?)\r?\n\r?\n  - template: WinUI-InstallDependencies-Steps\.yml")
if (-not $stageMatch.Success)
{
    throw "Could not extract component staging script from $yamlPath."
}
$script:stageScript = ($stageMatch.Groups[1].Value -replace '(?m)^          ', '')

$script:passCount = 0
$script:failCount = 0
$testRoot = Join-Path ([System.IO.Path]::GetTempPath()) ('WinUIMonoBuildStaging-' + [guid]::NewGuid().ToString('N'))

function Confirm-Condition
{
    param(
        [bool]$Condition,
        [string]$Name
    )

    if ($Condition)
    {
        $script:passCount++
        Write-Output "PASS: $Name"
    }
    else
    {
        $script:failCount++
        Write-Output "FAIL: $Name"
    }
}

function Invoke-ProvenanceVerifyCase
{
    param(
        [hashtable]$SourceBuildIds,
        [string[]]$LocalComponents,
        [string]$AccessToken,
        [string]$ReferenceBuildId,
        [scriptblock]$MockRest
    )

    $caseDir = Join-Path $testRoot ([guid]::NewGuid().ToString('N'))
    $stagingDir = Join-Path $caseDir 'staging'
    New-Item -ItemType Directory -Path $stagingDir -Force | Out-Null

    foreach ($component in $LocalComponents)
    {
        $dir = Join-Path $stagingDir "MonobuildComponents\Component-$component-Final"
        New-Item -ItemType Directory -Path $dir -Force | Out-Null
        Set-Content -LiteralPath (Join-Path $dir "Microsoft.WindowsAppSDK.$component.2.8.0-dev.1.nupkg") -Value 'pkg'
    }

    $rendered = $script:verifyScript.
        Replace('${{ join('';'', parameters.monoBuildComponents) }}', 'Base;Foundation;InteractiveExperiences;WinUIDetails').
        Replace('$(Build.ArtifactStagingDirectory)', $stagingDir).
        Replace('$(System.CollectionUri)', 'https://dev.azure.com/microsoft/').
        Replace('$(System.TeamProjectId)', 'proj-guid')

    $envKeys = @(
        'SYSTEM_ACCESSTOKEN',
        'PRODUCT_BUILD_ID',
        'REFERENCE_BUILD_ID',
        'SrcBuildId_Component_Base_Final',
        'SrcBuildId_Component_Foundation_Final',
        'SrcBuildId_Component_InteractiveExperiences_Final',
        'SrcBuildId_Component_WinUIDetails_Final'
    )
    $savedEnv = @{}
    foreach ($key in $envKeys)
    {
        $savedEnv[$key] = [Environment]::GetEnvironmentVariable($key)
    }

    try
    {
        [Environment]::SetEnvironmentVariable('SYSTEM_ACCESSTOKEN', $AccessToken)
        [Environment]::SetEnvironmentVariable('PRODUCT_BUILD_ID', '200')
        [Environment]::SetEnvironmentVariable('REFERENCE_BUILD_ID', $ReferenceBuildId)
        foreach ($key in $SourceBuildIds.Keys)
        {
            [Environment]::SetEnvironmentVariable("SrcBuildId_Component_${key}_Final", $SourceBuildIds[$key])
        }

        $script:restCalls = 0
        function Invoke-RestMethod
        {
            param($Uri, $Headers, $Method)
            $null = $Headers, $Method
            $script:restCalls++
            return (& $MockRest $script:restCalls $Uri)
        }
        function Start-Sleep
        {
            param($Seconds)
            $null = $Seconds
        }

        $setVars = @{}
        $errorMessage = $null
        try
        {
            $output = @(& ([scriptblock]::Create($rendered)) 6>&1 | ForEach-Object { [string]$_ })
            foreach ($line in $output)
            {
                if ($line -match '##vso\[task\.setvariable variable=([^\]=]+)\](.*)$')
                {
                    $setVars[$Matches[1]] = $Matches[2]
                }
            }
        }
        catch
        {
            $errorMessage = $_.Exception.Message
        }

        return [pscustomobject]@{
            Error     = $errorMessage
            RestCalls = $script:restCalls
            SetVars   = $setVars
        }
    }
    finally
    {
        foreach ($key in $savedEnv.Keys)
        {
            [Environment]::SetEnvironmentVariable($key, $savedEnv[$key])
        }
    }
}

try
{
    New-Item -ItemType Directory -Path $testRoot -Force | Out-Null

    $allProduct = @{
        Base                   = '200'
        Foundation             = '200'
        InteractiveExperiences = '200'
        WinUIDetails           = '200'
    }
    $allComponents = @('Base', 'Foundation', 'InteractiveExperiences', 'WinUIDetails')

    $r = Invoke-ProvenanceVerifyCase -SourceBuildIds $allProduct -LocalComponents $allComponents -AccessToken 'tok' -ReferenceBuildId '100' -MockRest {
        throw 'unexpected REST call'
    }
    Confirm-Condition ($null -eq $r.Error -and $r.RestCalls -eq 0 -and $r.SetVars.Count -eq 0) `
        'Full build with all local packages skips provenance lookup'

    $mixed = @{
        Base                   = '100'
        Foundation             = '100'
        InteractiveExperiences = '150'
        WinUIDetails           = '100'
    }
    $r = Invoke-ProvenanceVerifyCase -SourceBuildIds $mixed -LocalComponents @() -AccessToken 'tok' -ReferenceBuildId '150' -MockRest {
        throw 'unexpected REST call'
    }
    Confirm-Condition ($null -eq $r.Error -and $r.RestCalls -eq 0 -and $r.SetVars.Count -eq 0) `
        'Already-resolved chained provenance is trusted without extra REST calls'

    $r = Invoke-ProvenanceVerifyCase -SourceBuildIds $allProduct -LocalComponents @() -AccessToken 'tok' -ReferenceBuildId '199' -MockRest {
        param($attempt, $uri)
        $null = $uri
        if ($attempt -eq 1) { throw 'HTTP 503 transient' }
        $provJson = (@{
            artifacts = @{
                'Component-Base-Final'                   = '100'
                'Component-Foundation-Final'             = '100'
                'Component-InteractiveExperiences-Final' = '150'
                'Component-WinUIDetails-Final'           = '100'
            }
        } | ConvertTo-Json -Compress)
        return [pscustomobject]@{
            value = [pscustomobject]@{
                WasdkArtifactProvenance = [pscustomobject]@{ '$value' = $provJson }
            }
        }
    }
    Confirm-Condition ($null -eq $r.Error -and $r.RestCalls -eq 2 -and
        $r.SetVars['SrcBuildId_Component_Base_Final'] -eq '100' -and
        $r.SetVars['SrcBuildId_Component_InteractiveExperiences_Final'] -eq '150') `
        'Transient provenance lookup failure recovers recorded producers on retry'

    $r = Invoke-ProvenanceVerifyCase -SourceBuildIds $allProduct -LocalComponents @() -AccessToken 'tok' -ReferenceBuildId '199' -MockRest {
        throw 'HTTP 500 down'
    }
    Confirm-Condition ($null -ne $r.Error -and $r.Error -like '*refusing to fall back*' -and $r.RestCalls -eq 3 -and $r.SetVars.Count -eq 0) `
        'Persistent provenance lookup failure throws instead of falling back'

    $r = Invoke-ProvenanceVerifyCase -SourceBuildIds $allProduct -LocalComponents @() -AccessToken '' -ReferenceBuildId '199' -MockRest {
        throw 'unexpected REST call'
    }
    Confirm-Condition ($null -ne $r.Error -and $r.Error -like '*SYSTEM_ACCESSTOKEN*' -and $r.RestCalls -eq 0) `
        'Missing SYSTEM_ACCESSTOKEN throws instead of falling back'

    $r = Invoke-ProvenanceVerifyCase -SourceBuildIds $allProduct -LocalComponents @() -AccessToken 'tok' -ReferenceBuildId '100' -MockRest {
        return [pscustomobject]@{
            value = [pscustomobject]@{
                WasdkArtifactProvenance = [pscustomobject]@{ '$value' = '' }
            }
        }
    }
    Confirm-Condition ($null -ne $r.Error -and $r.Error -like '*empty WasdkArtifactProvenance*' -and $r.SetVars.Count -eq 0) `
        'Empty wrapped WasdkArtifactProvenance value fails instead of taking legacy fallback'

    $r = Invoke-ProvenanceVerifyCase -SourceBuildIds $allProduct -LocalComponents @() -AccessToken 'tok' -ReferenceBuildId '100' -MockRest {
        return [pscustomobject]@{
            value = [pscustomobject]@{
                WasdkArtifactProvenance = $null
            }
        }
    }
    Confirm-Condition ($null -ne $r.Error -and $r.Error -like '*empty WasdkArtifactProvenance*' -and $r.SetVars.Count -eq 0) `
        'Null WasdkArtifactProvenance property value fails instead of taking legacy fallback'

    $r = Invoke-ProvenanceVerifyCase -SourceBuildIds $allProduct -LocalComponents @() -AccessToken 'tok' -ReferenceBuildId '100' -MockRest {
        return [pscustomobject]@{
            value = [pscustomobject]@{
                WasdkArtifactProvenance = '   '
            }
        }
    }
    Confirm-Condition ($null -ne $r.Error -and $r.Error -like '*empty WasdkArtifactProvenance*' -and $r.SetVars.Count -eq 0) `
        'Whitespace WasdkArtifactProvenance property value fails instead of taking legacy fallback'

    $r = Invoke-ProvenanceVerifyCase -SourceBuildIds $allProduct -LocalComponents @() -AccessToken 'tok' -ReferenceBuildId '100' -MockRest {
        return [pscustomobject]@{}
    }
    Confirm-Condition ($null -ne $r.Error -and $r.Error -like "*expected 'value' JSON object*" -and $r.SetVars.Count -eq 0) `
        'Malformed build properties response without value object fails instead of taking legacy fallback'

    $r = Invoke-ProvenanceVerifyCase -SourceBuildIds $allProduct -LocalComponents @() -AccessToken 'tok' -ReferenceBuildId '199' -MockRest {
        return ('{"value":[]}' | ConvertFrom-Json)
    }
    Confirm-Condition ($null -ne $r.Error -and $r.Error -like "*expected 'value' JSON object*" -and $r.SetVars.Count -eq 0) `
        'Array value in build properties response fails without setting producer IDs'

    $r = Invoke-ProvenanceVerifyCase -SourceBuildIds $allProduct -LocalComponents @() -AccessToken 'tok' -ReferenceBuildId '199' -MockRest {
        return ('{"value":"unreadable"}' | ConvertFrom-Json)
    }
    Confirm-Condition ($null -ne $r.Error -and $r.Error -like "*expected 'value' JSON object*" -and $r.SetVars.Count -eq 0) `
        'String value in build properties response fails without setting producer IDs'

    $r = Invoke-ProvenanceVerifyCase -SourceBuildIds $allProduct -LocalComponents @() -AccessToken 'tok' -ReferenceBuildId '199' -MockRest {
        return ('{"value":{"WasdkArtifactProvenance":{"$value":"{\"artifacts\":[]}"}}}' | ConvertFrom-Json)
    }
    Confirm-Condition ($null -ne $r.Error -and $r.Error -like "*without an 'artifacts' JSON object*" -and $r.SetVars.Count -eq 0) `
        'Non-object artifacts map in WasdkArtifactProvenance fails instead of taking legacy fallback'

    $r = Invoke-ProvenanceVerifyCase -SourceBuildIds $allProduct -LocalComponents @('Base') -AccessToken 'tok' -ReferenceBuildId '199' -MockRest {
        $provJson = (@{
            artifacts = @{
                'Component-Base-Final'                   = '200'
                'Component-Foundation-Final'             = '200'
                'Component-InteractiveExperiences-Final' = '200'
                'Component-WinUIDetails-Final'           = '200'
            }
        } | ConvertTo-Json -Compress)
        return [pscustomobject]@{
            value = [pscustomobject]@{
                WasdkArtifactProvenance = [pscustomobject]@{ '$value' = $provJson }
            }
        }
    }
    Confirm-Condition ($null -ne $r.Error -and $r.Error -like '*refusing to fall back*' -and $r.SetVars.Count -eq 0) `
        'Provenance recording product build for missing packages throws instead of falling back'

    $r = Invoke-ProvenanceVerifyCase -SourceBuildIds $allProduct -LocalComponents @('InteractiveExperiences') -AccessToken 'tok' -ReferenceBuildId '100' -MockRest {
        return ('{"value":{}}' | ConvertFrom-Json)
    }
    Confirm-Condition ($null -eq $r.Error -and $r.RestCalls -eq 1 -and
        -not $r.SetVars.ContainsKey('SrcBuildId_Component_InteractiveExperiences_Final') -and
        $r.SetVars['SrcBuildId_Component_Base_Final'] -eq '100' -and
        $r.SetVars['SrcBuildId_Component_Foundation_Final'] -eq '100' -and
        $r.SetVars['SrcBuildId_Component_WinUIDetails_Final'] -eq '100') `
        'Confirmed absent WasdkArtifactProvenance ({"value":{}}) falls back to reference only for missing components'

    $r = Invoke-ProvenanceVerifyCase -SourceBuildIds $allProduct -LocalComponents @() -AccessToken 'tok' -ReferenceBuildId 'not-a-number' -MockRest {
        return ('{"value":{}}' | ConvertFrom-Json)
    }
    Confirm-Condition ($null -ne $r.Error -and $r.Error -like '*numeric*') `
        'Legacy fallback rejects non-numeric reference build ID'

    $r = Invoke-ProvenanceVerifyCase -SourceBuildIds $allProduct -LocalComponents @() -AccessToken 'tok' -ReferenceBuildId '' -MockRest {
        return ('{"value":{}}' | ConvertFrom-Json)
    }
    Confirm-Condition ($null -ne $r.Error -and $r.Error -like '*no alternate upstreamArtifactBuildId*') `
        'Legacy fallback fails cleanly when no alternate reference build ID is supplied'

    function Invoke-StagingCase
    {
        param(
            [hashtable]$ComponentFiles,
            [hashtable]$SourceBuildIds
        )

        $caseDir = Join-Path $testRoot ([guid]::NewGuid().ToString('N'))
        $stageRoot = Join-Path $caseDir 'staging'
        $sourcesRoot = Join-Path $caseDir 'sources'
        New-Item -ItemType Directory -Path $stageRoot -Force | Out-Null

        foreach ($component in $ComponentFiles.Keys)
        {
            $producer = $SourceBuildIds[$component]
            $root = if ($producer -eq '200') { 'MonobuildComponents' } else { 'MonobuildInherited' }
            $dir = Join-Path $stageRoot "$root\Component-$component-Final"
            New-Item -ItemType Directory -Path $dir -Force | Out-Null
            foreach ($fileName in $ComponentFiles[$component])
            {
                Set-Content -LiteralPath (Join-Path $dir $fileName) -Value $component
            }
        }

        $renderedStage = $script:stageScript.
            Replace('${{ join('';'', parameters.monoBuildComponents) }}', 'Base;Foundation;InteractiveExperiences;WinUIDetails').
            Replace('$(Build.ArtifactStagingDirectory)', $stageRoot).
            Replace('$(Build.SourcesDirectory)', $sourcesRoot)

        $savedStageEnv = @{
            PRODUCT_BUILD_ID                                  = [Environment]::GetEnvironmentVariable('PRODUCT_BUILD_ID')
            SrcBuildId_Component_Base_Final                   = [Environment]::GetEnvironmentVariable('SrcBuildId_Component_Base_Final')
            SrcBuildId_Component_Foundation_Final             = [Environment]::GetEnvironmentVariable('SrcBuildId_Component_Foundation_Final')
            SrcBuildId_Component_InteractiveExperiences_Final = [Environment]::GetEnvironmentVariable('SrcBuildId_Component_InteractiveExperiences_Final')
            SrcBuildId_Component_WinUIDetails_Final           = [Environment]::GetEnvironmentVariable('SrcBuildId_Component_WinUIDetails_Final')
        }
        try
        {
            [Environment]::SetEnvironmentVariable('PRODUCT_BUILD_ID', '200')
            foreach ($component in $SourceBuildIds.Keys)
            {
                [Environment]::SetEnvironmentVariable("SrcBuildId_Component_${component}_Final", $SourceBuildIds[$component])
            }

            $errorMessage = $null
            $output = @()
            try
            {
                $output = @(& ([scriptblock]::Create($renderedStage)) 6>&1 | ForEach-Object { [string]$_ })
            }
            catch
            {
                $errorMessage = $_.Exception.Message
            }

            $storeDir = Join-Path $sourcesRoot 'packagestore'
            $stagedFiles = @(if (Test-Path -LiteralPath $storeDir) { Get-ChildItem -LiteralPath $storeDir -Filter '*.nupkg' -File })
            return [pscustomobject]@{
                Error       = $errorMessage
                Output      = $output
                StagedCount = $stagedFiles.Count
            }
        }
        finally
        {
            foreach ($key in $savedStageEnv.Keys)
            {
                [Environment]::SetEnvironmentVariable($key, $savedStageEnv[$key])
            }
        }
    }

    $stagingProducers = @{
        Base                   = '100'
        Foundation             = '100'
        InteractiveExperiences = '200'
        WinUIDetails           = '150'
    }
    $validFiles = @{
        Base                   = @('Microsoft.WindowsAppSDK.Base.2.8.0-dev.9.nupkg')
        Foundation             = @(
            'Microsoft.WindowsAppSDK.Foundation.2.8.0-dev.9.nupkg',
            'Microsoft.WindowsAppSDK.Foundation.TransportPackage.2.8.0-dev.9.nupkg'
        )
        InteractiveExperiences = @(
            'Microsoft.WindowsAppSDK.InteractiveExperiences.2.8.0-dev.9.nupkg',
            'Microsoft.ProjectReunion.InteractiveExperiences.TransportPackage.2.8.0-dev.9.nupkg',
            'Microsoft.FrameworkUdk.2.8.0-dev.9.nupkg'
        )
        WinUIDetails           = @('Microsoft.Internal.WinUIDetails.2.8.0-dev.9.nupkg')
    }

    $s = Invoke-StagingCase -ComponentFiles $validFiles -SourceBuildIds $stagingProducers
    $pinned = @($s.Output | Where-Object { $_ -match 'WindowsAppSDKVersionPinned\]2\.8\.0-dev\.9$' }).Count -eq 1
    Confirm-Condition ($null -eq $s.Error -and $pinned -and $s.StagedCount -eq 7) `
        'Staging verifies all required package IDs at the pinned version across local and inherited producers'

    $incompleteIxp = @{
        Base                   = $validFiles.Base
        Foundation             = $validFiles.Foundation
        InteractiveExperiences = @(
            'Microsoft.WindowsAppSDK.InteractiveExperiences.2.8.0-dev.9.nupkg',
            'Microsoft.FrameworkUdk.2.8.0-dev.9.nupkg'
        )
        WinUIDetails           = $validFiles.WinUIDetails
    }
    $s = Invoke-StagingCase -ComponentFiles $incompleteIxp -SourceBuildIds $stagingProducers
    Confirm-Condition ($null -ne $s.Error -and
        $s.Error -like "*Microsoft.ProjectReunion.InteractiveExperiences.TransportPackage.2.8.0-dev.9.nupkg*" -and
        $s.StagedCount -eq 0) `
        'Staging rejects nonempty IXP artifact missing its transport package before writing packagestore'

    $skewedFoundation = @{
        Base                   = $validFiles.Base
        Foundation             = @(
            'Microsoft.WindowsAppSDK.Foundation.2.8.0-dev.10.nupkg',
            'Microsoft.WindowsAppSDK.Foundation.TransportPackage.2.8.0-dev.10.nupkg'
        )
        InteractiveExperiences = $validFiles.InteractiveExperiences
        WinUIDetails           = $validFiles.WinUIDetails
    }
    $s = Invoke-StagingCase -ComponentFiles $skewedFoundation -SourceBuildIds $stagingProducers
    Confirm-Condition ($null -ne $s.Error -and
        $s.Error -like "*Microsoft.WindowsAppSDK.Foundation.2.8.0-dev.9.nupkg*" -and
        $s.Error -like "*2.8.0-dev.10.nupkg*" -and
        $s.StagedCount -eq 0) `
        'Staging rejects Foundation package version skew against Base-pinned version before writing packagestore'

    $missingWinUIDetails = @{
        Base                   = $validFiles.Base
        Foundation             = $validFiles.Foundation
        InteractiveExperiences = $validFiles.InteractiveExperiences
    }
    $s = Invoke-StagingCase -ComponentFiles $missingWinUIDetails -SourceBuildIds $stagingProducers
    Confirm-Condition ($null -ne $s.Error -and $s.Error -like '*No packages found in Component-WinUIDetails-Final from build 150*') `
        'Staging fails loudly when a component package directory is missing from its recorded producer'

    # WinUIGallery test-data generator test (TAEF row metadata Ignore="true" for Scrolling/PagerControl)
    $galleryDir = Join-Path $testRoot 'gallery'
    New-Item -ItemType Directory -Path $galleryDir -Force | Out-Null
    $sampleJsonPath = Join-Path $galleryDir 'ControlInfoData.json'
    $sampleXmlPath = Join-Path $galleryDir 'WinUIGalleryTestData.xml'
    @{
        Groups = @(
            @{
                UniqueId = 'Scrolling'
                Title    = 'Scrolling'
                Items    = @(
                    @{ UniqueId = 'PagerControl'; Title = 'PagerControl'; Description = 'PagerControl desc' },
                    @{ UniqueId = 'ScrollView'; Title = 'ScrollView'; Description = 'ScrollView desc' }
                )
            },
            @{
                UniqueId = 'Navigation'
                Title    = 'Navigation'
                Items    = @(
                    @{ UniqueId = 'PagerControl'; Title = 'PagerControl'; Description = 'Other group' }
                )
            }
        )
    } | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $sampleJsonPath -Encoding UTF8

    $galleryGenerator = Join-Path $RepoRoot 'controls\test\MUXControls.Test\ScenarioAppTests\GenerateWinUIGalleryTestData.ps1'
    & $galleryGenerator -InputWinUIGalleryJsonFilePath $sampleJsonPath -OutputXmlFilePath $sampleXmlPath
    [xml]$galleryXml = Get-Content -LiteralPath $sampleXmlPath -Raw
    $scrollingPager = $galleryXml.SelectSingleNode("/Data/Table[@Id='Scrolling']/Row[@Name='PagerControl']")
    $scrollingOther = $galleryXml.SelectSingleNode("/Data/Table[@Id='Scrolling']/Row[@Name='ScrollView']")
    $otherGroupPager = $galleryXml.SelectSingleNode("/Data/Table[@Id='Navigation']/Row[@Name='PagerControl']")
    Confirm-Condition ($null -ne $scrollingPager -and $scrollingPager.GetAttribute('Ignore') -eq 'true' -and
        $null -ne $scrollingOther -and [string]::IsNullOrEmpty($scrollingOther.GetAttribute('Ignore')) -and
        $null -ne $otherGroupPager -and [string]::IsNullOrEmpty($otherGroupPager.GetAttribute('Ignore'))) `
        'GenerateWinUIGalleryTestData marks only Scrolling/PagerControl with TAEF row metadata Ignore="true"'
}
finally
{
    if (Test-Path -LiteralPath $testRoot)
    {
        Remove-Item -LiteralPath $testRoot -Recurse -Force -ErrorAction SilentlyContinue
    }
}

Write-Output "Summary: PASS=$script:passCount FAIL=$script:failCount"
if ($script:failCount -gt 0)
{
    exit 1
}
