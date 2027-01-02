<#
Runs one scene, waits for its phase signals, records memory counters, runs the DLL check and
captures the window. Stops only the process it started.
-Label states which compositor the root contains, for example "published-baseline" or "local".
#>
param(
    [Parameter(Mandatory)] [ValidateSet('calibration','blank','rich')] [string] $Scene,
    [Parameter(Mandatory)] [string] $Exe,
    [Parameter(Mandatory)] [string] $OutDir,
    [Parameter(Mandatory)] [string] $Label,
    [string] $WinUIRoot, [string] $WinUICommit, [string] $CompositorManifest, [string] $PublishedCompositorRoot,
    [string[]] $SceneArgs = @(),
    [int] $TimeoutSeconds = 90
)
$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force $OutDir | Out-Null
Add-Type -AssemblyName System.Drawing
if (-not ('Shot' -as [type])) { Add-Type @"
using System; using System.Runtime.InteropServices;
public static class Shot {
 [StructLayout(LayoutKind.Sequential)] public struct R { public int L,T,Rt,B; }
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r);
 [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint f);
}
"@ }
$argList = @('--scene', $Scene, '--out', "`"$OutDir`"") + $SceneArgs
$p = Start-Process -FilePath $Exe -ArgumentList $argList -PassThru
$null = $p.Handle
$result = [ordered]@{ label = $Label; scene = $Scene; args = $argList -join ' '; pid = $p.Id; settled = $false; exitedEarly = $false; dllCheckExit = $null; memory = @() }
try {
    $phases = @('settled')
    if ('--remove' -in $SceneArgs) { $phases += 'idle' }
    foreach ($phase in $phases) {
        if ($phase -eq 'idle') { $n = [Threading.EventWaitHandle]::OpenExisting("Local\WinUIMemBreakdown_$($p.Id)_next"); [void]$n.Set(); $n.Dispose() }
        $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
        while ((Get-Date) -lt $deadline -and -not $p.HasExited) {
            $e = $null
            if ([Threading.EventWaitHandle]::TryOpenExisting("Local\WinUIMemBreakdown_$($p.Id)_$phase", [ref]$e)) {
                $set = $e.WaitOne(500); $e.Dispose()
                if ($set) { $result[$phase] = $true; break }
            } else { Start-Sleep -Milliseconds 200 }
        }
        if ($p.HasExited) { $result.exitedEarly = $true; $result.exitCode = $p.ExitCode; break }
        if (-not $result[$phase]) { $result.timedOut = $phase; break }
        $p.Refresh()
        $c = Get-CimInstance Win32_PerfRawData_PerfProc_Process -Filter "IDProcess=$($p.Id)"
        $result.memory += [ordered]@{ phase = $phase; privateWorkingSet = [long]$c.WorkingSetPrivate; workingSet = $p.WorkingSet64; privateBytes = $p.PrivateMemorySize64 }
    }
    if (-not $p.HasExited) {
        if ($p.MainWindowHandle -ne 0) {
            $r = New-Object Shot+R; [void][Shot]::GetWindowRect($p.MainWindowHandle, [ref]$r)
            $b = New-Object Drawing.Bitmap ($r.Rt-$r.L), ($r.B-$r.T); $g = [Drawing.Graphics]::FromImage($b); $dc = $g.GetHdc()
            [void][Shot]::PrintWindow($p.MainWindowHandle, $dc, 2); $g.ReleaseHdc($dc); $b.Save("$OutDir\window.png"); $g.Dispose(); $b.Dispose()
        }
        if ($WinUIRoot) {
            $compositor = if ($CompositorManifest) { '-CompositorManifest', $CompositorManifest } else { '-PublishedCompositorRoot', $PublishedCompositorRoot }
            & pwsh -NoProfile -File "$PSScriptRoot\check-local-binaries.ps1" -ProcessId $p.Id -WinUIRoot $WinUIRoot -WinUICommit $WinUICommit @compositor -OutFile "$OutDir\dlls.json" *> "$OutDir\dll-check.log"
            $result.dllCheckExit = $LASTEXITCODE
        }
    }
} finally { if (-not $p.HasExited) { Stop-Process -Id $p.Id } }
$result | ConvertTo-Json -Depth 5 | Tee-Object "$OutDir\run.json"
