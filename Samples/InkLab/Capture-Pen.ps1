param([Parameter(Mandatory)][string]$Exe, [Parameter(Mandatory)][string]$OutDir, [int]$Strokes = 4, [ValidateSet('lifted', 'system')][string]$Compositor = 'lifted', [string]$Page = '2. Custom drying', [string]$Anchor = 'Clear app ink')
# Drives an InkLab page (default "2. Custom drying") with synthetic pen strokes while capturing the canvas
# region (below the $Anchor control, above the log list) as fast as possible. Feed the output to make_gif.py.
# Synthetic pen injection needs an interactive, unlocked desktop.
# Writes frame PNGs + frames.csv (t_ms) + events.csv (stroke, down/up t_ms, path).
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes, System.Drawing
Add-Type -ReferencedAssemblies System.Drawing, System.Drawing.Primitives, System.Drawing.Common, System.Collections, System.Threading.Thread, System.Runtime.Extensions, System.Runtime.InteropServices, System.Threading, System.Private.Windows.Core, System.Private.Windows.GdiPlus @'
using System; using System.Drawing; using System.Threading; using System.Diagnostics; using System.Collections.Generic; using System.Runtime.InteropServices;
public static class Cap {
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern void mouse_event(uint f, uint x, uint y, uint d, IntPtr e);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr a, int x, int y, int cx, int cy, uint f);
  [DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr v);
  public static Stopwatch SW = Stopwatch.StartNew();
  public static List<Tuple<double, Bitmap>> Frames = new List<Tuple<double, Bitmap>>();
  static volatile bool run; static Thread th;
  public static void Start(int x, int y, int w, int h) {
    run = true;
    th = new Thread(() => {
      while (run) {
        var b = new Bitmap(w, h);
        using (var g = Graphics.FromImage(b)) g.CopyFromScreen(x, y, 0, 0, new Size(w, h));
        lock (Frames) Frames.Add(Tuple.Create(SW.Elapsed.TotalMilliseconds, b));
      }
    });
    th.Priority = ThreadPriority.Highest; th.Start();
  }
  public static void Stop() { run = false; th.Join(); }
  // Zigzag stroke; returns pen-down and pen-up times.
  [DllImport("user32.dll")] public static extern int GetSystemMetrics(int i);
  public static void Move(int x, int y) { SetCursorPos(x, y); if (Environment.GetEnvironmentVariable("CAP_SETPOS_ONLY") == "1") return; uint ax = (uint)((x * 65535L + GetSystemMetrics(0) / 2) / (GetSystemMetrics(0) - 1)); uint ay = (uint)((y * 65535L + GetSystemMetrics(1) / 2) / (GetSystemMetrics(1) - 1)); mouse_event(0x8001, ax, ay, 0, IntPtr.Zero); }
  [StructLayout(LayoutKind.Explicit, Size = 152)] public struct PTI {
    [FieldOffset(0)] public uint type;
    [FieldOffset(8)] public uint pointerType; [FieldOffset(12)] public uint pointerId; [FieldOffset(16)] public uint frameId; [FieldOffset(20)] public uint pointerFlags;
    [FieldOffset(24)] public IntPtr sourceDevice; [FieldOffset(32)] public IntPtr hwndTarget;
    [FieldOffset(40)] public int px; [FieldOffset(44)] public int py;
    [FieldOffset(104)] public uint penFlags; [FieldOffset(108)] public uint penMask; [FieldOffset(112)] public uint pressure; }
  [DllImport("user32.dll", SetLastError = true)] public static extern IntPtr CreateSyntheticPointerDevice(uint type, uint maxCount, uint mode);
  [DllImport("user32.dll", SetLastError = true)] public static extern bool InjectSyntheticPointerInput(IntPtr dev, PTI[] info, uint count);
  static IntPtr pen;
  static void Pen(int x, int y, uint flags) {
    var p = new PTI[1]; p[0].type = 3; p[0].pointerType = 3; p[0].pointerFlags = flags; p[0].px = x; p[0].py = y; p[0].penMask = 1; p[0].pressure = (flags & 4) != 0 ? 512u : 0u;
    if (!InjectSyntheticPointerInput(pen, p, 1)) throw new Exception("inject failed " + Marshal.GetLastWin32Error());
  }
  public static double[] Stroke(int x0, int y0, int w, int h) {
    if (pen == IntPtr.Zero) { pen = CreateSyntheticPointerDevice(3, 1, 1); if (pen == IntPtr.Zero) throw new Exception("no pen device " + Marshal.GetLastWin32Error()); }
    int n = 40; const uint R = 0x2, C = 0x4, P = 0x2000, DN = 0x10000, UPD = 0x20000, UPF = 0x40000;
    Pen(x0, y0, R | P | UPD); Thread.Sleep(30); Pen(x0, y0, R | P | UPD); Thread.Sleep(30);
    double down = SW.Elapsed.TotalMilliseconds; Pen(x0, y0, R | C | P | DN); Thread.Sleep(8);
    int x = x0, y = y0;
    for (int i = 1; i <= n; i++) { x = x0 + w * i / n; y = y0 + ((i / 5) % 2 == 0 ? h * (i % 5) / 5 : h - h * (i % 5) / 5); Pen(x, y, R | C | P | UPD); Thread.Sleep(8); }
    double up = SW.Elapsed.TotalMilliseconds; Pen(x, y, R | P | UPF); Thread.Sleep(10); Pen(x, y, P | UPD);
    return new[] { down, up };
  }}
'@
[Cap]::SetProcessDpiAwarenessContext([IntPtr]-4) | Out-Null
$AE = [System.Windows.Automation.AutomationElement]; $TS = [System.Windows.Automation.TreeScope]
function Find($root, $prop, $val) { $c = New-Object System.Windows.Automation.PropertyCondition($prop, $val); for ($i = 0; $i -lt 40; $i++) { $e = $root.FindFirst($TS::Descendants, $c); if ($e) { return $e }; Start-Sleep -Milliseconds 250 }; throw "not found: $val" }

New-Item -ItemType Directory $OutDir -Force | Out-Null
Get-ChildItem $OutDir -File | Remove-Item
$p = Start-Process $Exe -ArgumentList "--compositor=$Compositor" -PassThru
$deadline = (Get-Date).AddSeconds(30)
do { Start-Sleep 1; $p.Refresh() } until ($p.HasExited -or $p.MainWindowHandle -ne 0 -or (Get-Date) -gt $deadline)
if ($p.HasExited) { throw ("exited 0x{0:X}" -f $p.ExitCode) }
[Cap]::SetWindowPos($p.MainWindowHandle, [IntPtr]::Zero, 40, 40, 1500, 1100, 0x40) | Out-Null
Start-Sleep 2
[Cap]::SetForegroundWindow($p.MainWindowHandle) | Out-Null
$win = $AE::FromHandle($p.MainWindowHandle)
"window: $($win.Current.Name)"
(Find $win $AE::NameProperty $Page).GetCurrentPattern([System.Windows.Automation.SelectionItemPattern]::Pattern).Select()
Start-Sleep 2
$a = (Find $win $AE::NameProperty $Anchor).Current.BoundingRectangle
$l = (Find $win $AE::AutomationIdProperty 'LogList').Current.BoundingRectangle
$w = $win.Current.BoundingRectangle
$x = [int]($w.X + 30); $y = [int]($a.Bottom + 25); $cw = [int]($w.Width - 60); $ch = [int]($l.Top - 25 - $y)
$cw -= $cw % 2; $ch -= $ch % 2
"capture region: $x,$y ${cw}x$ch"
Start-Sleep 1
[Cap]::Start($x, $y, $cw, $ch)
Start-Sleep -Milliseconds 300
$events = @()
$sw = [int](($cw - 80) / $Strokes)
for ($i = 0; $i -lt $Strokes; $i++) {
  $sx = $x + 40 + $i * $sw; $sy = $y + [int]($ch * 0.25)
  $t = [Cap]::Stroke($sx, $sy, [int]($sw * 0.8), [int]($ch * 0.5))
  $events += [pscustomobject]@{ stroke = $i; down = $t[0]; up = $t[1]; x = $sx - $x; y = $sy - $y; w = [int]($sw * 0.8); h = [int]($ch * 0.5) }
  Start-Sleep -Milliseconds 700
}
[Cap]::Stop()
$events | Export-Csv "$OutDir\events.csv" -NoTypeInformation
$k = 0; $rows = foreach ($f in [Cap]::Frames) { $f.Item2.Save(("$OutDir\f{0:D4}.png" -f $k), [System.Drawing.Imaging.ImageFormat]::Png); [pscustomobject]@{ i = $k; t = $f.Item1 }; $k++ }
$rows | Export-Csv "$OutDir\frames.csv" -NoTypeInformation
"frames=$k span=$([int]([Cap]::Frames[-1].Item1 - [Cap]::Frames[0].Item1)) ms"
if (-not $p.HasExited) { $p.Kill() }
