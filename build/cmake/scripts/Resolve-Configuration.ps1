# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

param([string]$RestoreFlavor = "$env:_BuildArch$env:_BuildType")

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$repo = [IO.Path]::GetFullPath("$PSScriptRoot\..\..\..")
$configuration = & "$PSScriptRoot\Resolve-WinUIBuildConfiguration.ps1" -RepositoryRoot $repo -RestoreFlavor $RestoreFlavor
$document = [ordered]@{
    schemaVersion = 2
    flavor = $configuration.Flavor
    repositoryRoot = $configuration.RepositoryRoot
    buildArtifactsDir = $configuration.BuildArtifactsDir
    pgoBuildMode = $configuration.PgoBuildMode
    values = $configuration.Values
    pathValueNames = [object[]]@($configuration.PathValueNames)
    inputs = [object[]]@($configuration.Inputs)
}

[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)
Write-Output ($document | ConvertTo-Json -Depth 4 -Compress)
