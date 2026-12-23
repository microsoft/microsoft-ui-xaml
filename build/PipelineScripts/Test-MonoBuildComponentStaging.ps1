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
    Confirm-Condition ($null -ne $r.Error -and $r.Error -like "*missing 'value' object*" -and $r.SetVars.Count -eq 0) `
        'Malformed build properties response without value object fails instead of taking legacy fallback'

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
        return [pscustomobject]@{ value = [pscustomobject]@{} }
    }
    Confirm-Condition ($null -eq $r.Error -and $r.RestCalls -eq 1 -and
        -not $r.SetVars.ContainsKey('SrcBuildId_Component_InteractiveExperiences_Final') -and
        $r.SetVars['SrcBuildId_Component_Base_Final'] -eq '100' -and
        $r.SetVars['SrcBuildId_Component_Foundation_Final'] -eq '100' -and
        $r.SetVars['SrcBuildId_Component_WinUIDetails_Final'] -eq '100') `
        'Confirmed absent WasdkArtifactProvenance falls back to reference only for missing components'

    $r = Invoke-ProvenanceVerifyCase -SourceBuildIds $allProduct -LocalComponents @() -AccessToken 'tok' -ReferenceBuildId 'not-a-number' -MockRest {
        return [pscustomobject]@{ value = [pscustomobject]@{} }
    }
    Confirm-Condition ($null -ne $r.Error -and $r.Error -like '*numeric*') `
        'Legacy fallback rejects non-numeric reference build ID'

    $r = Invoke-ProvenanceVerifyCase -SourceBuildIds $allProduct -LocalComponents @() -AccessToken 'tok' -ReferenceBuildId '' -MockRest {
        return [pscustomobject]@{ value = [pscustomobject]@{} }
    }
    Confirm-Condition ($null -ne $r.Error -and $r.Error -like '*no alternate upstreamArtifactBuildId*') `
        'Legacy fallback fails cleanly when no alternate reference build ID is supplied'

    # Staging step tests
    $stageRoot = Join-Path $testRoot 'stage_case'
    $sourcesRoot = Join-Path $testRoot 'sources_case'
    $ixpDir = Join-Path $stageRoot 'MonobuildComponents\Component-InteractiveExperiences-Final'
    New-Item -ItemType Directory -Path $ixpDir -Force | Out-Null
    Set-Content -LiteralPath (Join-Path $ixpDir 'Microsoft.WindowsAppSDK.InteractiveExperiences.2.8.0-dev.9.nupkg') -Value 'ixp'
    foreach ($component in @('Base', 'Foundation', 'WinUIDetails'))
    {
        $dir = Join-Path $stageRoot "MonobuildInherited\Component-$component-Final"
        New-Item -ItemType Directory -Path $dir -Force | Out-Null
        Set-Content -LiteralPath (Join-Path $dir "Microsoft.WindowsAppSDK.$component.2.8.0-dev.9.nupkg") -Value $component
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
        [Environment]::SetEnvironmentVariable('SrcBuildId_Component_Base_Final', '100')
        [Environment]::SetEnvironmentVariable('SrcBuildId_Component_Foundation_Final', '100')
        [Environment]::SetEnvironmentVariable('SrcBuildId_Component_InteractiveExperiences_Final', '200')
        [Environment]::SetEnvironmentVariable('SrcBuildId_Component_WinUIDetails_Final', '150')

        $stageOut = @(& ([scriptblock]::Create($renderedStage)) 6>&1 | ForEach-Object { [string]$_ })
        $pinned = @($stageOut | Where-Object { $_ -match 'WindowsAppSDKVersionPinned\]2\.8\.0-dev\.9$' }).Count -eq 1
        $stagedCount = @(Get-ChildItem -LiteralPath (Join-Path $sourcesRoot 'packagestore') -Filter '*.nupkg').Count
        Confirm-Condition ($pinned -and $stagedCount -eq 4) `
            'Staging combines local and inherited per-component packages and pins Base version'

        Remove-Item -LiteralPath (Join-Path $stageRoot 'MonobuildInherited\Component-WinUIDetails-Final') -Recurse -Force
        $stageError = $null
        try
        {
            & ([scriptblock]::Create($renderedStage)) | Out-Null
        }
        catch
        {
            $stageError = $_.Exception.Message
        }
        Confirm-Condition ($null -ne $stageError -and $stageError -like '*No packages found in Component-WinUIDetails-Final from build 150*') `
            'Staging fails loudly when a component package is missing from its recorded producer'
    }
    finally
    {
        foreach ($key in $savedStageEnv.Keys)
        {
            [Environment]::SetEnvironmentVariable($key, $savedStageEnv[$key])
        }
    }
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
