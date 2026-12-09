# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

param(
    [Parameter(Mandatory)][string]$TaskDirectory,
    [Parameter(Mandatory)][string]$OutputFilename,
    [Parameter(Mandatory)][string]$WinMDs,
    [Parameter(Mandatory)][string]$MetadataDirectories,
    [string]$IxpManifest
)
$ErrorActionPreference = 'Stop'
foreach ($assembly in 'Microsoft.Build.Framework.dll', 'Microsoft.Build.Utilities.Core.dll', 'CustomTasks.dll') {
    [Reflection.Assembly]::LoadFrom("$TaskDirectory\$assembly") | Out-Null
}
$task = [CustomTasks.GenerateWinRTClassRegistrations]::new()
$task.DefaultImplementationDll = 'Microsoft.UI.Xaml.dll'
$task.OutputFilename = $OutputFilename
$task.WinMDs = [Microsoft.Build.Framework.ITaskItem[]]@($WinMDs.Split(';', [StringSplitOptions]::RemoveEmptyEntries) | ForEach-Object {
    $path, $implementationDll = $_.Split('|', 2)
    $item = [Microsoft.Build.Utilities.TaskItem]::new($path)
    $item.SetMetadata('ImplementationDll', $implementationDll)
    $item
})
$task.Metadata_Dirs = [Microsoft.Build.Framework.ITaskItem[]]@($MetadataDirectories.Split(';') | ForEach-Object {
    [Microsoft.Build.Utilities.TaskItem]::new($_)
})
if (!$task.Execute()) { throw "Class registration failed: $OutputFilename" }
if ($IxpManifest) {
    [xml]$registrations = Get-Content -LiteralPath $OutputFilename -Raw
    [xml]$manifest = Get-Content -LiteralPath $IxpManifest -Raw
    $namespace = [Xml.XmlNamespaceManager]::new($manifest.NameTable)
    $namespace.AddNamespace('ns', 'http://schemas.microsoft.com/appx/manifest/foundation/windows10')
    $extensions = @($registrations.SelectNodes('/ns:Data/ns:Extension', $namespace)) +
        @($manifest.SelectNodes('/ns:Fragment/ns:Extensions/ns:Extension', $namespace))
    $content = ($extensions | ForEach-Object OuterXml) -join "`r`n"
    $registrations.DocumentElement.InnerXml = $content
    $registrations.Save($OutputFilename)
    [IO.File]::WriteAllText((Join-Path (Split-Path $OutputFilename) 'TestExtensions.xml'),
        $content, [Text.UTF8Encoding]::new($false))
}
