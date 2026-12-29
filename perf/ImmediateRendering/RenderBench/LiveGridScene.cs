using System.Diagnostics;
using Microsoft.UI;
using Microsoft.UI.Text;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using Windows.Graphics;
using Windows.UI;

namespace RenderBench;

// S35: live market heatmap, the workload where the immediate renderer wins. Items (default 6000) tiles fill the window,
// every one visible (no virtualization): a rounded Border colored by its change, a ticker and a percent TextBlock, so
// 3 elements per tile. A feed updates UpdatesPerTick tiles every TickMs (text + color), so each frame changes a few small
// scattered areas of a dense, mostly static window. Composition keeps a retained visual, brush and text surface per
// element; the immediate backends keep one window buffer. The header shows the backend and the process's live private
// memory and CPU, so two instances side by side (Show-EngineWin.ps1) make the difference visible.
// RENDERBENCH_POS=x,y moves the window (side-by-side demo). Steps: build-N (tiles appear), live (feed runs for
// InteractionSeconds). Scene values: FirstFrameCpuMs, Tiles, Elements, UpdatesApplied, LivePrivateMB, LiveCpuMsPerSec.
sealed class LiveGridScene(BenchOptions options) : DecisionScene(options), IScene
{
    const int TickMs = 100;
    const int UpdatesPerTick = 30;
    static readonly string[] s_letters = ["A", "B", "C", "D", "E", "F", "G", "H", "I", "K", "L", "M", "N", "O", "P", "R", "S", "T", "U", "V", "W", "X", "Z"];
    readonly Canvas _canvas = new();
    readonly TextBlock _header = new() { FontSize = 14, FontWeight = FontWeights.SemiBold, Margin = new Thickness(10, 6, 10, 6) };
    Grid? _root;
    readonly List<(Border Tile, TextBlock Change, double Value)> _tiles = [];
    readonly SolidColorBrush[] _heat = new SolidColorBrush[21];
    readonly Process _self = Process.GetCurrentProcess();
    string _backend = "";

    public override string Name => "LiveGrid";
    public override FrameworkElement Root => _root ??= Build();

    Grid Build()
    {
        for (int i = 0; i < _heat.Length; i++)
        {
            // -10%..+10% in 1% steps: red .. gray .. green.
            double t = (i - 10) / 10.0;
            byte r = (byte)(t < 0 ? 0x60 + (int)(0x9F * -t) : 0x60 - (int)(0x30 * t));
            byte g = (byte)(t > 0 ? 0x60 + (int)(0x80 * t) : 0x60 - (int)(0x30 * -t));
            _heat[i] = new SolidColorBrush(Color.FromArgb(255, r, g, 0x60));
        }
        var grid = new Grid { Background = new SolidColorBrush(Color.FromArgb(255, 0x20, 0x20, 0x24)) };
        grid.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
        grid.RowDefinitions.Add(new RowDefinition());
        _header.Foreground = new SolidColorBrush(Colors.White);
        grid.Children.Add(_header);
        Grid.SetRow(_canvas, 1);
        grid.Children.Add(_canvas);
        return grid;
    }

    public void Attach(ISceneHost host)
    {
        string? backend = Environment.GetEnvironmentVariable("WINUI_RENDERING_BACKEND");
        _backend = string.IsNullOrEmpty(backend) ? "lifted (WinUI composition)" : "engine: " + backend;
        if (Environment.GetEnvironmentVariable("WINUI_IMMEDIATE_RETAINED_LAYERS") == "1")
        {
            _backend += " retained";
        }
        string? pos = Environment.GetEnvironmentVariable("RENDERBENCH_POS");
        var parts = pos?.Split(',');
        if (parts is { Length: 2 } && int.TryParse(parts[0], out int x) && int.TryParse(parts[1], out int y))
        {
            host.Window.AppWindow.Move(new PointInt32(x, y));
        }
        _header.Text = _backend;
    }

    int Index(double value) => Math.Clamp((int)Math.Round(value) + 10, 0, _heat.Length - 1);

    static string Percent(double value) => (value >= 0 ? "+" : "") + value.ToString("0.0") + "%";

    void Populate(int count)
    {
        double width = Math.Max(1, _canvas.ActualWidth), height = Math.Max(1, _canvas.ActualHeight);
        int columns = Math.Max(1, (int)Math.Ceiling(Math.Sqrt(count * width / height)));
        int rows = (int)Math.Ceiling(count / (double)columns);
        double cellW = width / columns, cellH = height / rows;
        double font = Math.Clamp(cellH * 0.32, 4, 14);
        var white = new SolidColorBrush(Colors.White);
        var dim = new SolidColorBrush(Color.FromArgb(255, 0xE0, 0xE0, 0xE0));
        for (int i = 0; i < count; i++)
        {
            double value = Random.NextDouble() * 20 - 10;
            string ticker = s_letters[Random.Next(s_letters.Length)] + s_letters[Random.Next(s_letters.Length)] +
                s_letters[Random.Next(s_letters.Length)] + (i % 3 == 0 ? s_letters[Random.Next(s_letters.Length)] : "");
            var change = new TextBlock { Text = Percent(value), FontSize = font * 0.9, Foreground = dim, HorizontalAlignment = HorizontalAlignment.Center };
            var tile = new Border
            {
                Width = Math.Max(1, cellW - 2), Height = Math.Max(1, cellH - 2), CornerRadius = new CornerRadius(3),
                Background = _heat[Index(value)],
                Child = new StackPanel
                {
                    VerticalAlignment = VerticalAlignment.Center,
                    Children =
                    {
                        new TextBlock { Text = ticker, FontSize = font, FontWeight = FontWeights.SemiBold, Foreground = white, HorizontalAlignment = HorizontalAlignment.Center },
                        change,
                    },
                },
            };
            Canvas.SetLeft(tile, (i % columns) * cellW + 1);
            Canvas.SetTop(tile, (i / columns) * cellH + 1);
            _canvas.Children.Add(tile);
            _tiles.Add((tile, change, value));
        }
    }

    protected override async Task RunStepsAsync(ISceneHost host)
    {
        int count = Options.Items > 0 ? Options.Items : 6000;
        host.Step(0, $"build-{count}", count);
        var started = Stopwatch.StartNew();
        Collect();
        var before = Cpu();
        Populate(count);
        await Frames(2);
        var after = Cpu();
        Value("FirstFrameCpuMs", after.Process - before.Process);
        Value("Tiles", count);
        Value("Elements", count * 4);
        await Hold(started, 2);

        host.Step(1, "live", UpdatesPerTick * 1000 / TickMs);
        double seconds = Options.InteractionSeconds > 0 ? Options.InteractionSeconds : 30;
        var clock = Stopwatch.StartNew();
        var window = Stopwatch.StartNew();
        _self.Refresh();
        double cpuStart = _self.TotalProcessorTime.TotalMilliseconds, cpuWindow = cpuStart;
        long updates = 0;
        while (clock.Elapsed.TotalSeconds < seconds)
        {
            for (int k = 0; k < UpdatesPerTick; k++)
            {
                int i = Random.Next(_tiles.Count);
                var (tile, change, value) = _tiles[i];
                value = Math.Clamp(value + (Random.NextDouble() - 0.5) * 3, -10, 10);
                change.Text = Percent(value);
                tile.Background = _heat[Index(value)];
                _tiles[i] = (tile, change, value);
                updates++;
            }
            if (window.ElapsedMilliseconds >= 1000)
            {
                _self.Refresh();
                double cpu = _self.TotalProcessorTime.TotalMilliseconds;
                double privateMb = _self.PrivateMemorySize64 / 1048576.0;
                double cpuPerSec = (cpu - cpuWindow) / window.Elapsed.TotalSeconds;
                _header.Text = $"{_backend}   |   private {privateMb:0} MB   |   CPU {cpuPerSec / 10:0}% of a core   |   " +
                    $"{_tiles.Count:N0} tiles ({_tiles.Count * 4:N0} elements)   |   {UpdatesPerTick * 1000 / TickMs} updates/s";
                Value("LivePrivateMB", privateMb);
                Value("LiveCpuMsPerSec", cpuPerSec);
                cpuWindow = cpu;
                window.Restart();
            }
            await Task.Delay(TickMs);
        }
        Value("UpdatesApplied", updates);
    }
}
