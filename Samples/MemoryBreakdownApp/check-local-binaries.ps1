<#
.SYNOPSIS
Checks that a running process loaded WinUI and compositor DLLs from the local builds.

.DESCRIPTION
Hashes every module loaded from outside the Windows folder. WinUI DLLs are compared with
same-named files under -WinUIRoot, and compositor DLLs with the hashes in -CompositorManifest,
the binaries.json written by the compositor build. Exits 1 if any differs, is unknown, or a
required DLL is not loaded.

The WinUI build copies published compositor DLLs into its Product folder, so it is never used
to check compositor DLLs.

-PublishedCompositorRoot instead checks a baseline run against a published package. It reports
"published" and exits 2 at best, because the compositor is not local.

WinUIEdit.dll is a prebuilt binary that the WinUI package redistributes, so it cannot be local.
It is reported as "prebuilt" and does not fail the check.

Commits come from -WinUICommit and the manifest; the script cannot derive them from the binaries.

.EXAMPLE
.\check-local-binaries.ps1 -ProcessId 1234 -WinUIRoot <repo>\BuildOutput\bin\amd64fre\Product `
    -WinUICommit <sha> -CompositorManifest <dir>\binaries.json -OutFile dlls.json
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)] [int] $ProcessId,
    [Parameter(Mandatory)] [string] $WinUIRoot,
    [Parameter(Mandatory)] [string] $WinUICommit,
    [Parameter(Mandatory, ParameterSetName = 'Local')] [string] $CompositorManifest,
    [Parameter(Mandatory, ParameterSetName = 'Published')] [string] $PublishedCompositorRoot,
    [string] $OutFile
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$baseline = $PSCmdlet.ParameterSetName -eq 'Published'
$manifest = if (-not $baseline) { @(Get-Content -LiteralPath $CompositorManifest -Raw | ConvertFrom-Json) }
$groups = @{
    WinUI = @{
        Root = (Resolve-Path -LiteralPath $WinUIRoot).ProviderPath
        Commit = $WinUICommit
        Pattern = '^Microsoft\.UI\.Xaml(\..+)?\.dll$'
        Required = 'Microsoft.UI.Xaml.dll', 'Microsoft.UI.Xaml.Controls.dll'
    }
    Compositor = @{
        Root = if ($baseline) { (Resolve-Path -LiteralPath $PublishedCompositorRoot).ProviderPath }
        Pattern = '^(dcompi|dwmcorei|CoreMessagingXP|wuceffectsi|marshal|Microsoft\.UI|Microsoft\.UI\.(Input|Windowing|Windowing\.Core|Composition\.OSSupport)|Microsoft\.(DirectManipulation|InputStateManager|Graphics\.Display|Internal\.FrameworkUdk))\.dll$'
        Required = 'dcompi.dll', 'dwmcorei.dll', 'CoreMessagingXP.dll'
    }
}

$process = Get-Process -Id $ProcessId
$windows = $env:windir.TrimEnd('\') + '\'
$modules = foreach ($module in $process.Modules) {
    $name = $module.ModuleName
    $group = $groups.Keys | Where-Object { $name -match $groups[$_].Pattern } | Select-Object -First 1
    $isDWrite = $name -in 'DWrite.dll', 'DWriteCore.dll'
    $inWindows = $module.FileName.StartsWith($windows, [StringComparison]::OrdinalIgnoreCase)
    if (-not $group -and -not $isDWrite -and $inWindows) { continue }

    $hash = (Get-FileHash -LiteralPath $module.FileName -Algorithm SHA256).Hash
    $status = 'other'
    $match = $null
    $commit = $null
    if ($name -eq 'WinUIEdit.dll') { $status = 'prebuilt' }
    elseif ($group -eq 'Compositor' -and -not $baseline) {
        $entry = $manifest | Where-Object { $_.Name -eq $name -and $_.Sha256 -eq $hash } | Select-Object -First 1
        $status = if ($entry) { 'local' } else { 'NOT LOCAL' }
        if ($entry) { $match = $entry.Path; $commit = $entry.SourceCommit }
    }
    elseif ($group) {
        $match = Get-ChildItem -LiteralPath $groups[$group].Root -Recurse -File -Filter $name |
            Where-Object { (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash -eq $hash } |
            Select-Object -First 1 -ExpandProperty FullName
        $status = if (-not $match) { 'NOT LOCAL' } elseif ($group -eq 'Compositor') { 'published' } else { 'local' }
        if ($status -eq 'local') { $commit = $groups[$group].Commit }
    }
    [pscustomobject]@{
        Name = $name
        Group = $group
        Status = $status
        Version = $module.FileVersionInfo.FileVersion
        Sha256 = $hash
        Path = $module.FileName
        LocalSource = $match
        Commit = $commit
    }
}
$modules = @($modules | Sort-Object Group, Name)

$failures = @($modules | Where-Object Status -eq 'NOT LOCAL' | ForEach-Object { "$($_.Name) is not from the local build: $($_.Path)" })
foreach ($group in $groups.Keys) {
    foreach ($required in $groups[$group].Required) {
        if ($required -notin $modules.Name) { $failures += "$required is not loaded" }
    }
}

$modules | Format-Table Name, Status, Version, Sha256, Path -AutoSize | Out-String -Width 400 | Write-Host
$directWrite = @($modules | Where-Object Name -in 'DWrite.dll', 'DWriteCore.dll' | ForEach-Object Path)
Write-Host "DirectWrite loaded: $(if ($directWrite) { $directWrite -join ', ' } else { 'none' })"

if ($OutFile) {
    [pscustomobject]@{
        ProcessId = $ProcessId
        Executable = $process.Path
        Valid = $failures.Count -eq 0 -and -not $baseline
        PublishedBaseline = $baseline
        Failures = $failures
        DirectWrite = $directWrite
        Modules = $modules
    } | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $OutFile -Encoding utf8
}

if ($failures) {
    $failures | ForEach-Object { Write-Host "FAIL: $_" -ForegroundColor Red }
    exit 1
}
if ($baseline) {
    Write-Host 'BASELINE ONLY: WinUI is local, but the compositor is the published package.'
    exit 2
}
Write-Host 'PASS: all loaded WinUI and compositor DLLs match the local builds.'
exit 0
