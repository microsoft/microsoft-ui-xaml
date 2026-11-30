# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

param(
    [Parameter(Mandatory)][string]$TaskDirectory,
    [Parameter(Mandatory)][string]$OutputDirectory,
    [Parameter(Mandatory)][string]$StylePages,
    [Parameter(Mandatory)][string]$ThemeResourcePages,
    [Parameter(Mandatory)][string]$StylePagesPerf2026,
    [Parameter(Mandatory)][string]$ThemeResourcePagesPerf2026,
    [Parameter(Mandatory)][string]$CompactPages,
    [string]$RemapScript
)
$ErrorActionPreference = 'Stop'
$working = "$OutputDirectory\working"
[IO.Directory]::CreateDirectory($working) | Out-Null
foreach ($assembly in 'Microsoft.Build.Framework.dll', 'Microsoft.Build.Utilities.Core.dll', 'CustomTasks.dll') {
    [Reflection.Assembly]::LoadFrom("$TaskDirectory\$assembly") | Out-Null
}
$families = [ordered]@{
    'generic.xaml' = $StylePages
    'themeresources.xaml' = $ThemeResourcePages
    'generic_perf2026.xaml' = $StylePagesPerf2026
    'themeresources_perf2026.xaml' = $ThemeResourcePagesPerf2026
    'compact_themeresources.xaml' = $CompactPages
}
foreach ($name in $families.Keys) {
    $task = [CustomTasks.BatchMergeXaml]::new()
    $task.Pages = [Microsoft.Build.Framework.ITaskItem[]]@($families[$name].Split(';', [StringSplitOptions]::RemoveEmptyEntries) | ForEach-Object {
        [Microsoft.Build.Utilities.TaskItem]::new($_)
    })
    $task.MergedXamlFile = "$working\$name"
    $task.TlogReadFilesOutputPath = "$working\$name.read.tlog"
    $task.TlogWriteFilesOutputPath = "$working\$name.write.tlog"
    if (!$task.Execute()) { throw "XAML merge failed: $working\$name" }
}
if ($RemapScript) {
    & $RemapScript -Dir $working
}
