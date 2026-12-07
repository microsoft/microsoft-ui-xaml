<#
.SYNOPSIS
  Smoke test for InkLab.exe / InkLabCpp.exe.
.DESCRIPTION
  -SelfTest   Runs the app with --selftest, waits for it to exit, prints the PASS/FAIL/SKIP/INFO log and exits
              with the app's exit code (the number of FAIL lines).
  (default)   Launches the app and drives every tab through UI Automation. It draws mouse strokes when -Draw is 1,
              clicks the scenario buttons, prints the in-app log and checks that the process is still alive.
.EXAMPLE
  .\Run-Smoke.ps1 -Exe C:\microsoft-ui-xaml\BuildOutput\obj\amd64chk\Samples\InkLab\InkLab\InkLab.exe -SelfTest -Compositor system
.EXAMPLE
  .\Run-Smoke.ps1 -Exe C:\microsoft-ui-xaml\BuildOutput\obj\amd64chk\Samples\InkLab\InkLabCpp\InkLabCpp.exe -Title 'InkLab (C++)' -Draw 1
#>
param(
  [Parameter(Mandatory)] [string]$Exe,
  [string]$Title,                      # optional: fail if the window title does not contain this text
  [int]$Draw = 1,                      # 1 = draw mouse strokes on the canvases
  [switch]$SelfTest,
  [ValidateSet('lifted', 'system', '')] [string]$Compositor = '',
  [int]$TimeoutSec = 180,
  [string]$Log                         # self-test log path (default: .\<exe>-<engine>-selftest.log)
)
$ErrorActionPreference = 'Stop'
$Exe = (Resolve-Path $Exe).Path
$appArgs = @()
if ($Compositor) { $appArgs += "--compositor=$Compositor" }

if ($SelfTest) {
  if (-not $Log) {
    $engine = if ($Compositor) { $Compositor } else { 'default' }
    $Log = Join-Path $PWD ('{0}-{1}-selftest.log' -f [IO.Path]::GetFileNameWithoutExtension($Exe), $engine)
  }
  Remove-Item $Log -ErrorAction SilentlyContinue
  $appArgs += '--selftest', "--selftest-log=$Log"
  $p = Start-Process $Exe -ArgumentList $appArgs -PassThru
  if (-not $p.WaitForExit($TimeoutSec * 1000)) { $p.Kill(); "TIMEOUT after $TimeoutSec s" }
  $code = $p.ExitCode
  if (Test-Path $Log) { Get-Content $Log } else { "no log written to $Log" }
  $crash = Join-Path (Split-Path $Exe) (([IO.Path]::GetFileNameWithoutExtension($Exe)) + '.crash.txt')
  if (Test-Path $crash) { "---- $crash ----"; Get-Content $crash }
  "exit code: $code"
  exit $code
}

Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes
Add-Type @'
using System; using System.Runtime.InteropServices;
public static class M {
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern void mouse_event(uint f, uint x, uint y, uint d, IntPtr e);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  public static void Drag(int x1, int y1, int x2, int y2) {
    SetCursorPos(x1, y1); System.Threading.Thread.Sleep(80); mouse_event(2, 0, 0, 0, IntPtr.Zero);
    for (int i = 1; i <= 20; i++) { SetCursorPos(x1 + (x2 - x1) * i / 20, y1 + (y2 - y1) * i / 20); System.Threading.Thread.Sleep(15); }
    mouse_event(4, 0, 0, 0, IntPtr.Zero); System.Threading.Thread.Sleep(300);
  }
}
'@
$AE = [System.Windows.Automation.AutomationElement]
$TS = [System.Windows.Automation.TreeScope]
function Cond($prop, $val) { New-Object System.Windows.Automation.PropertyCondition($prop, $val) }
function Find($root, $name) {
  for ($i = 0; $i -lt 20; $i++) { $e = $root.FindFirst($TS::Descendants, (Cond $AE::NameProperty $name)); if ($e) { return $e }; Start-Sleep -Milliseconds 250 }
  throw "not found: $name"
}
function Click($root, $name, [int]$Wait = 700) { (Find $root $name).GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke(); Start-Sleep -Milliseconds $Wait }
function Toggle($root, $name) { (Find $root $name).GetCurrentPattern([System.Windows.Automation.TogglePattern]::Pattern).Toggle(); Start-Sleep -Milliseconds 500 }
function Tab($root, $name) { (Find $root $name).GetCurrentPattern([System.Windows.Automation.SelectionItemPattern]::Pattern).Select(); Start-Sleep -Milliseconds 900 }
# Draws two strokes. -Surface: inside the named element (an InkCanvas with AutomationProperties.Name).
# Otherwise: in the area between the bottom of $anchor and the top of the log list.
function CanvasDraw($root, $anchor, [switch]$Half, [switch]$Surface) {
  if (-not $Draw) { return }
  $a = (Find $root $anchor).Current.BoundingRectangle
  if ($a.IsEmpty -or [double]::IsInfinity($a.Top)) { "anchor '$anchor' is off screen"; return }
  $l = $root.FindFirst($TS::Descendants, (Cond $AE::AutomationIdProperty 'LogList')).Current.BoundingRectangle
  $w = $root.Current.BoundingRectangle
  if ($Surface) { $top = $a.Top + 20; $bottom = [Math]::Min($a.Bottom, $l.Top) - 20; $left = $a.X + 20; $right = $a.Right - 20 }
  else { $top = $a.Bottom + 30; $bottom = $l.Top - 30; $left = $w.X + 40; $right = if ($Half) { $w.X + $w.Width / 2 - 30 } else { $w.Right - 40 } }
  if ($bottom - $top -lt 40) { "canvas region too small below '$anchor'"; return }
  [M]::Drag([int]($left + 20), [int]($top + 10), [int]($left + ($right - $left) * 0.6), [int]($bottom - 10))
  [M]::Drag([int]($left + 40), [int]($bottom - 20), [int]($left + ($right - $left) * 0.5), [int]($top + 20))
}
function Step($what, [scriptblock]$body) { try { & $body } catch { "STEP FAILED [$what]: $_" } }

$p = if ($appArgs) { Start-Process $Exe -ArgumentList $appArgs -PassThru } else { Start-Process $Exe -PassThru }
$deadline = (Get-Date).AddSeconds(30)
do { Start-Sleep 1; $p.Refresh() } until ($p.HasExited -or $p.MainWindowHandle -ne 0 -or (Get-Date) -gt $deadline)
if ($p.HasExited) { 'EXITED early 0x{0:X}' -f $p.ExitCode; exit 1 }
Start-Sleep 2
$win = $AE::FromHandle($p.MainWindowHandle)
[M]::SetForegroundWindow($p.MainWindowHandle) | Out-Null
$name = $win.Current.Name
"window: $name"
$titleOk = (-not $Title) -or ($name -like "*$Title*")
if (-not $titleOk) { "TITLE MISMATCH: expected '*$Title*'" }

Step 'DPI' { Tab $win '1. DPI'; CanvasDraw $win 'Clear'; Click $win 'Add reference diagonal' }
Step 'Custom drying' {
  Tab $win '2. Custom drying'; CanvasDraw $win 'Custom drying surface' -Surface
  $tb = $win.FindFirst($TS::Descendants, (Cond $AE::AutomationIdProperty 'DryToolbar'))
  $er = if ($tb) { $tb.FindFirst($TS::Descendants, (Cond $AE::AutomationIdProperty 'InkToolbarEraserButton')) }
  if ($er) { try { $er.GetCurrentPattern([System.Windows.Automation.SelectionItemPattern]::Pattern).Select() } catch { $er.GetCurrentPattern([System.Windows.Automation.TogglePattern]::Pattern).Toggle() }; Start-Sleep 1 } else { 'no eraser button' }
  Click $win 'Clear app ink'
}
Step 'Save / Load' {
  Tab $win '3. Save / Load'; CanvasDraw $win 'Load'
  Click $win 'Add stroke'; Click $win 'Save (ISF)' 1000; Click $win 'Add stroke'
  Click $win 'Load' 1000; Click $win 'Save (GIF)' 1000
}
Step 'Lifetime' {
  Tab $win '4. Lifetime'
  Click $win 'Create canvas'; CanvasDraw $win 'Create canvas' -Half
  Click $win 'Move left/right'; Click $win 'Unload + reload'; Click $win 'Collapse / show'; Click $win 'Collapse / show'
  Click $win 'Move to 2nd window' 2000; Click $win 'Remove canvas'
  Click $win 'Stress add/remove x50' 6000; Click $win 'Use presenter after canvas died' 2000
}
Step 'Toolbar' {
  Tab $win '5. Toolbar'
  Click $win 'Add custom pen'; Click $win 'Add custom tool'; Click $win 'Add custom toggle'; Click $win 'Add ruler toggle'
  Click $win 'Ruler (stencil)'; Click $win 'Ruler (stencil)'; Click $win 'Protractor (stencil)'; Click $win 'Protractor (stencil)'
  Click $win 'IsRulerButtonChecked'; Click $win 'IsRulerButtonChecked'; Click $win 'Select pencil'
  $o = $win.FindFirst($TS::Descendants, (Cond $AE::AutomationIdProperty 'VerticalToolbar'))
  if ($o) { 1..2 | ForEach-Object { $o.GetCurrentPattern([System.Windows.Automation.TogglePattern]::Pattern).Toggle(); Start-Sleep -Milliseconds 500 } } else { 'no orientation toggle' }
  ; Click $win 'Dump toolbar'
}
Step 'Input' { Tab $win '6. Input'; CanvasDraw $win 'Input surface' -Surface; Click $win 'SetPredefinedConfiguration'; CanvasDraw $win 'Input surface' -Surface }
Step 'Attributes' { Tab $win '7. Attributes'; Click $win 'UpdateDefaultDrawingAttributes'; CanvasDraw $win 'Drawing attributes surface' -Surface; Click $win 'CopyDefaultDrawingAttributes' }
Step 'Selection' {
  Tab $win '8. Selection'; Click $win 'Add 1 stroke'; Click $win 'Add 1 stroke'; Click $win 'Select all'; Click $win 'MoveSelected'
  Click $win 'Copy'; Click $win 'Paste'; Click $win 'SelectWithLine'; Click $win 'DeleteSelected'; Click $win 'GetStrokeById'
  Click $win 'Stress: add 500' 3000; Click $win 'Clear'
}
Step 'Two surfaces' { Tab $win '9. Two surfaces'; CanvasDraw $win 'Clear both'; Click $win 'Clear both' }
Step 'Accessibility' { Tab $win '10. Accessibility'; Click $win 'Run accessibility report' 3000 }
Step 'API parity' { Tab $win '11. API parity'; Click $win 'Run all parity checks' 8000 }

$p.Refresh()
$alive = -not $p.HasExited
"alive=$alive"
if ($alive) {
  $list = $win.FindFirst($TS::Descendants, (Cond $AE::AutomationIdProperty 'LogList'))
  if ($list) {
    $items = $list.FindAll($TS::Children, [System.Windows.Automation.Condition]::TrueCondition)
    "---- log ($($items.Count) items) ----"
    foreach ($it in $items) { $t = $it.Current.Name; if (-not $t) { $t = ($it.FindFirst($TS::Descendants, [System.Windows.Automation.Condition]::TrueCondition)).Current.Name }; $t }
  }
  Get-Process | Where-Object { $_.Id -eq $p.Id } | ForEach-Object { "ws=$([int]($_.WorkingSet64/1MB))MB handles=$($_.HandleCount)" }
  $p.CloseMainWindow() | Out-Null
  if (-not $p.WaitForExit(5000)) { $p.Kill() }
}
if (-not $alive -or -not $titleOk) { exit 1 }
