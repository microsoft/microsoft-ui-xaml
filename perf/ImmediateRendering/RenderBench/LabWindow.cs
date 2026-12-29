using System.Diagnostics;
using System.Globalization;
using Microsoft.UI;
using Microsoft.UI.Text;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Imaging;
using Windows.UI;

namespace RenderBench;

// "--lab [results.json]": pick scenarios and modes, run them (each run is a separate RenderBench process with that mode's
// environment), and browse the comparison: summary matrix, memory, per-scenario bars, and screenshots.
sealed partial class LabWindow : Window
{
    readonly List<(string Id, CheckBox Box)> _scenarioBoxes = [];
    readonly List<(string Id, CheckBox Box)> _modeBoxes = [];
    readonly NumberBox _interaction = new() { Header = "Seconds per run", Value = 10, Minimum = 3, Maximum = 120, SpinButtonPlacementMode = NumberBoxSpinButtonPlacementMode.Compact };
    readonly NumberBox _repeat = new() { Header = "Repeats", Value = 1, Minimum = 1, Maximum = 10, SpinButtonPlacementMode = NumberBoxSpinButtonPlacementMode.Compact };
    readonly CheckBox _realInput = new() { Content = "Real mouse/keyboard input (don't touch the PC while running)", IsChecked = false };
    readonly Button _run = new() { Content = "Run", Style = (Style)Application.Current.Resources["AccentButtonStyle"] };
    readonly Button _cancel = new() { Content = "Cancel", IsEnabled = false };
    readonly Button _load = new() { Content = "Load results..." };
    readonly Button _openReport = new() { Content = "Open HTML report", IsEnabled = false };
    readonly ProgressBar _progress = new() { Minimum = 0, Maximum = 1 };
    readonly TextBlock _status = new() { Text = "Pick scenarios and modes, then Run. Each run starts a fresh app process.", TextWrapping = TextWrapping.Wrap };
    readonly TextBox _log = new() { IsReadOnly = true, AcceptsReturn = true, TextWrapping = TextWrapping.NoWrap, FontFamily = new FontFamily("Consolas"), FontSize = 12, Height = 140 };
    readonly TabView _tabs = new() { IsAddTabButtonVisible = false, TabWidthMode = TabViewWidthMode.SizeToContent };
    CancellationTokenSource? _cts;
    string? _outDir;

    public LabWindow(string? resultsJson)
    {
        Title = "WinUI Mode Lab";
        AppWindow.Resize(new Windows.Graphics.SizeInt32(1500, 1000));

        var scenarios = new StackPanel { Spacing = 2 };
        scenarios.Children.Add(Header("Scenarios"));
        foreach (var s in ModeLab.Scenarios)
        {
            var box = new CheckBox { Content = s.Title, IsChecked = s.Id != "stress" };
            ToolTipService.SetToolTip(box, s.Question + "\n" + s.Explain);
            _scenarioBoxes.Add((s.Id, box));
            scenarios.Children.Add(box);
        }
        var modes = new StackPanel { Spacing = 2 };
        modes.Children.Add(Header("Modes"));
        foreach (var m in ModeLab.Modes)
        {
            var box = new CheckBox { Content = m.Title + (m.NeedsAdmin ? " (admin)" : ""), IsChecked = !m.Ablation && (!m.NeedsAdmin || IsElevated()) };
            ToolTipService.SetToolTip(box, m.Explain);
            _modeBoxes.Add((m.Id, box));
            modes.Children.Add(box);
        }
        var buttons = new StackPanel { Orientation = Orientation.Horizontal, Spacing = 8 };
        foreach (var b in new[] { _run, _cancel, _openReport, _load })
        {
            buttons.Children.Add(b);
        }
        var left = new StackPanel { Spacing = 12, Width = 300, Padding = new Thickness(12) };
        left.Children.Add(scenarios);
        left.Children.Add(modes);
        left.Children.Add(_interaction);
        left.Children.Add(_repeat);
        left.Children.Add(_realInput);
        left.Children.Add(new TextBlock { Text = "Tip: close other apps and keep the device plugged in; runs move the mouse and type into the test window.", TextWrapping = TextWrapping.Wrap, Opacity = 0.7, FontSize = 12 });

        var right = new Grid { Padding = new Thickness(12), RowSpacing = 8 };
        right.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
        right.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
        right.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
        right.RowDefinitions.Add(new RowDefinition { Height = new GridLength(1, GridUnitType.Star) });
        right.Children.Add(buttons);
        Grid.SetRow(_status, 1);
        right.Children.Add(_status);
        var progress = new StackPanel { Spacing = 4 };
        progress.Children.Add(_progress);
        progress.Children.Add(_log);
        Grid.SetRow(progress, 2);
        right.Children.Add(progress);
        Grid.SetRow(_tabs, 3);
        right.Children.Add(_tabs);

        var root = new Grid();
        root.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
        root.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
        var leftScroll = new ScrollViewer { Content = left };
        root.Children.Add(leftScroll);
        Grid.SetColumn(right, 1);
        root.Children.Add(right);
        Content = root;
        SystemBackdrop = new MicaBackdrop();

        _run.Click += async (_, _) => await RunAsync();
        _cancel.Click += (_, _) => _cts?.Cancel();
        _openReport.Click += (_, _) => Open(Path.Combine(_outDir!, "report.html"));
        _load.Click += async (_, _) => await PickAndLoadAsync();
        Closed += (_, _) => _cts?.Cancel();

        if (resultsJson is not null && File.Exists(resultsJson))
        {
            Show(ModeLab.Load(resultsJson), Path.GetDirectoryName(Path.GetFullPath(resultsJson))!);
        }
    }

    static TextBlock Header(string text) => new() { Text = text, FontWeight = FontWeights.SemiBold, FontSize = 16, Margin = new Thickness(0, 0, 0, 4) };

    static bool IsElevated()
    {
        using var identity = System.Security.Principal.WindowsIdentity.GetCurrent();
        return new System.Security.Principal.WindowsPrincipal(identity).IsInRole(System.Security.Principal.WindowsBuiltInRole.Administrator);
    }

    static void Open(string path) => Process.Start(new ProcessStartInfo(path) { UseShellExecute = true });

    async Task RunAsync()
    {
        var scenarios = _scenarioBoxes.Where(x => x.Box.IsChecked == true).Select(x => x.Id).ToList();
        var modes = _modeBoxes.Where(x => x.Box.IsChecked == true).Select(x => x.Id).ToList();
        if (scenarios.Count == 0 || modes.Count == 0)
        {
            _status.Text = "Pick at least one scenario and one mode.";
            return;
        }
        double seconds = double.IsNaN(_interaction.Value) ? 10 : _interaction.Value;
        int repeat = double.IsNaN(_repeat.Value) ? 1 : (int)_repeat.Value;
        _outDir = Path.Combine(AppContext.BaseDirectory, "..", "ModeLabResults", DateTime.Now.ToString("yyyyMMdd-HHmmss", CultureInfo.InvariantCulture));
        _outDir = Path.GetFullPath(_outDir);
        int total = scenarios.Count * modes.Count * repeat;
        // Each run: warmup + settle + interaction + recovery + process start/exit (~12 s) on top of the interaction.
        _status.Text = $"Running {total} runs, about {Math.Ceiling(total * (seconds + 12) / 60)} min. Don't touch the mouse or keyboard.";
        _log.Text = "";
        _progress.Value = 0;
        _progress.Maximum = total;
        _run.IsEnabled = false;
        _cancel.IsEnabled = true;
        _openReport.IsEnabled = false;
        _cts = new CancellationTokenSource();
        var progress = new Progress<string>(line =>
        {
            if (line.StartsWith('['))
            {
                _progress.Value++;
            }
            _log.Text += line + "\n";
            _log.SelectionStart = _log.Text.Length;
        });
        try
        {
            var request = new ModeLab.Request(scenarios, modes, seconds, repeat, _outDir, _realInput.IsChecked == true);
            var results = await Task.Run(() => ModeLab.RunAsync(request, progress, _cts.Token));
            Show(results, _outDir);
            _status.Text = $"Done. Results saved to {_outDir}";
        }
        catch (OperationCanceledException)
        {
            _status.Text = $"Cancelled. Partial results saved to {_outDir}";
            if (File.Exists(Path.Combine(_outDir, "results.json")))
            {
                Show(ModeLab.Load(Path.Combine(_outDir, "results.json")), _outDir);
            }
        }
        catch (Exception ex)
        {
            _status.Text = "Failed: " + ex.Message;
        }
        finally
        {
            _run.IsEnabled = true;
            _cancel.IsEnabled = false;
            _openReport.IsEnabled = _outDir is not null && File.Exists(Path.Combine(_outDir, "report.html"));
        }
    }

    async Task PickAndLoadAsync()
    {
        var picker = new Windows.Storage.Pickers.FileOpenPicker();
        WinRT.Interop.InitializeWithWindow.Initialize(picker, WinRT.Interop.WindowNative.GetWindowHandle(this));
        picker.FileTypeFilter.Add(".json");
        var file = await picker.PickSingleFileAsync();
        if (file is null)
        {
            return;
        }
        try
        {
            _outDir = Path.GetDirectoryName(file.Path)!;
            Show(ModeLab.Load(file.Path), _outDir);
            _openReport.IsEnabled = File.Exists(Path.Combine(_outDir, "report.html"));
            _status.Text = $"Loaded {file.Path}";
        }
        catch (Exception ex)
        {
            _status.Text = "Could not load: " + ex.Message;
        }
    }

    // ---- results view ----

    static readonly Color Good = Color.FromArgb(255, 0xD9, 0xF2, 0xDC);
    static readonly Color Fair = Color.FromArgb(255, 0xFF, 0xF2, 0xCC);
    static readonly Color Poor = Color.FromArgb(255, 0xF8, 0xD7, 0xD7);
    static readonly Color BarBlue = Color.FromArgb(255, 0x4A, 0x7B, 0xD0);
    static readonly Color BarOrange = Color.FromArgb(255, 0xD0, 0x8A, 0x4A);
    static readonly Color BarGreen = Color.FromArgb(255, 0x7B, 0xB3, 0x6B);

    static Brush RatingBrush(string rating) => new SolidColorBrush(rating switch { "good" => Good, "fair" => Fair, "poor" => Poor, _ => Colors.Transparent });

    static string MemoryRating(double value, double best) => best <= 0 ? "" : value / best <= 1.15 ? "good" : value / best <= 1.6 ? "fair" : "poor";

    void Show(ModeLab.LabResults results, string outDir)
    {
        _tabs.TabItems.Clear();
        _tabs.TabItems.Add(new TabViewItem { Header = "Summary", IsClosable = false, Content = Scroll(SummaryView(results)) });
        _tabs.TabItems.Add(new TabViewItem { Header = "Memory", IsClosable = false, Content = Scroll(MemorySummaryView(results)) });
        foreach (string id in results.ScenarioIds)
        {
            var scenario = ModeLab.GetScenario(id);
            _tabs.TabItems.Add(new TabViewItem { Header = scenario.Title, IsClosable = false, Content = Scroll(ScenarioView(results, scenario, outDir)) });
        }
        _tabs.SelectedIndex = 0;
    }

    static ScrollViewer Scroll(UIElement content) => new()
    {
        Content = content,
        HorizontalScrollBarVisibility = ScrollBarVisibility.Auto,
        HorizontalScrollMode = ScrollMode.Auto,
        Padding = new Thickness(8),
    };

    static Border CellText(string text, Brush? background = null, bool bold = false, string? tip = null, HorizontalAlignment align = HorizontalAlignment.Right)
    {
        var border = new Border
        {
            Background = background,
            BorderBrush = new SolidColorBrush(Color.FromArgb(40, 128, 128, 128)),
            BorderThickness = new Thickness(0.5),
            Padding = new Thickness(8, 4, 8, 4),
            Child = new TextBlock { Text = text, FontWeight = bold ? FontWeights.SemiBold : FontWeights.Normal, HorizontalAlignment = align, Foreground = background is null ? null : new SolidColorBrush(Colors.Black) },
        };
        if (tip is not null)
        {
            ToolTipService.SetToolTip(border, tip);
        }
        return border;
    }

    // Grid helper: rows of cells, first row header.
    static Grid Table(int columns, IEnumerable<Border[]> rows)
    {
        var grid = new Grid { HorizontalAlignment = HorizontalAlignment.Left };
        for (int c = 0; c < columns; c++)
        {
            grid.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
        }
        int r = 0;
        foreach (var row in rows)
        {
            grid.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
            for (int c = 0; c < row.Length; c++)
            {
                Grid.SetRow(row[c], r);
                Grid.SetColumn(row[c], c);
                grid.Children.Add(row[c]);
            }
            r++;
        }
        return grid;
    }

    static Border HeaderCell(string text, string? tip = null) =>
        CellText(text, new SolidColorBrush(Color.FromArgb(255, 0xF0, 0xF0, 0xF0)), bold: true, tip: tip, align: HorizontalAlignment.Left);

    UIElement SummaryView(ModeLab.LabResults results)
    {
        var panel = new StackPanel { Spacing = 12 };
        panel.Children.Add(new TextBlock { Text = $"{results.Created} · {results.Machine} · {results.InteractionSeconds:0} s per run", Opacity = 0.7, TextWrapping = TextWrapping.Wrap });
        foreach (var note in results.Notes)
        {
            panel.Children.Add(new TextBlock { Text = note, Foreground = new SolidColorBrush(Colors.DarkOrange), TextWrapping = TextWrapping.Wrap });
        }
        panel.Children.Add(new TextBlock { Text = "Green = close to the best mode, yellow = noticeably worse, red = much worse, ★ = best. Hover a cell for notes.", TextWrapping = TextWrapping.Wrap });

        var rows = new List<Border[]>();
        rows.Add([HeaderCell("Scenario"), HeaderCell("Measured by"), .. results.ModeIds.Select(m => HeaderCell(ModeLab.GetMode(m).Title, ModeLab.GetMode(m).Explain))]);
        foreach (string id in results.ScenarioIds)
        {
            var scenario = ModeLab.GetScenario(id);
            var info = ModeLab.Info(scenario.Primary);
            var row = new List<Border>
            {
                CellText(scenario.Title, align: HorizontalAlignment.Left, tip: scenario.Question),
                CellText($"{info.Label} ({(info.Better == ModeLab.Better.Lower ? "lower" : "higher")} is better)", align: HorizontalAlignment.Left, tip: info.Explain),
            };
            foreach (string modeId in results.ModeIds)
            {
                var cell = results.Cells.FirstOrDefault(c => c.Scenario == id && c.Mode == modeId);
                row.Add(cell is null || !cell.Ok
                    ? CellText("n/a", tip: cell?.Note)
                    : CellText(ModeLab.Format(cell.Median.Get(scenario.Primary), info.Unit) + (cell.Best ? " ★" : "") + (cell.Note is null ? "" : " !"),
                        RatingBrush(cell.Rating), cell.Best, cell.Note));
            }
            rows.Add([.. row]);
        }
        panel.Children.Add(Table(2 + results.ModeIds.Count, rows));

        foreach (string id in results.ScenarioIds)
        {
            var scenario = ModeLab.GetScenario(id);
            panel.Children.Add(new TextBlock { Text = $"{scenario.Title}: {ModeLab.Verdict(results, scenario)}", TextWrapping = TextWrapping.Wrap });
        }
        return panel;
    }

    UIElement MemorySummaryView(ModeLab.LabResults results)
    {
        var panel = new StackPanel { Spacing = 12 };
        panel.Children.Add(new TextBlock
        {
            Text = "Memory per scenario: app private + DWM growth (median MB), GPU memory in parentheses. " +
                "GPU memory is shown separately because on integrated GPUs much of it is already inside the app's private memory.",
            TextWrapping = TextWrapping.Wrap,
        });
        var rows = new List<Border[]>();
        rows.Add([HeaderCell("Scenario"), .. results.ModeIds.Select(m => HeaderCell(ModeLab.GetMode(m).Title))]);
        foreach (string id in results.ScenarioIds)
        {
            var cells = results.ModeIds.Select(m => results.Cells.FirstOrDefault(c => c.Scenario == id && c.Mode == m)).ToList();
            double best = cells.Where(c => c?.Ok == true && c.Median.TotalMB is not null).Select(c => c!.Median.TotalMB!.Value).DefaultIfEmpty(0).Min();
            var row = new List<Border> { CellText(ModeLab.GetScenario(id).Title, align: HorizontalAlignment.Left) };
            foreach (var c in cells)
            {
                row.Add(c?.Ok == true && c.Median.TotalMB is { } t
                    ? CellText($"{t:0} ({c.Median.GpuMB:0})" + (t == best ? " ★" : ""), RatingBrush(MemoryRating(t, best)), t == best,
                        $"app private {ModeLab.Format(c.Median.PrivateMB, "MB")}, peak {ModeLab.Format(c.Median.PeakPrivateMB, "MB")}\n" +
                        $"working set {ModeLab.Format(c.Median.WorkingSetMB, "MB")}\nDWM growth {ModeLab.Format(c.Median.DwmDeltaMB, "MB")}\n" +
                        $"GPU dedicated {ModeLab.Format(c.Median.GpuLocalMB, "MB")}, shared {ModeLab.Format(c.Median.GpuSharedMB, "MB")}")
                    : CellText("n/a"));
            }
            rows.Add([.. row]);
        }
        panel.Children.Add(Table(1 + results.ModeIds.Count, rows));
        panel.Children.Add(new TextBlock { Text = "Hover a cell for the breakdown. Each scenario tab has the full memory table.", Opacity = 0.7 });
        return panel;
    }

    UIElement ScenarioView(ModeLab.LabResults results, ModeLab.Scenario scenario, string outDir)
    {
        var cells = results.ModeIds.Select(m => results.Cells.FirstOrDefault(c => c.Scenario == scenario.Id && c.Mode == m)).Where(c => c is not null).Select(c => c!).ToList();
        var ok = cells.Where(c => c.Ok).ToList();
        var panel = new StackPanel { Spacing = 12 };
        panel.Children.Add(new TextBlock { Text = scenario.Question, FontStyle = Windows.UI.Text.FontStyle.Italic, TextWrapping = TextWrapping.Wrap });
        panel.Children.Add(new TextBlock { Text = scenario.Explain, Opacity = 0.7, TextWrapping = TextWrapping.Wrap });
        panel.Children.Add(new TextBlock { Text = ModeLab.Verdict(results, scenario), FontWeight = FontWeights.SemiBold, TextWrapping = TextWrapping.Wrap });

        foreach (string metric in new[] { scenario.Primary, nameof(ModeLab.Metrics.TotalCpu) }.Distinct())
        {
            panel.Children.Add(Bars(ModeLab.Info(metric), ok.Select(c => (ModeLab.GetMode(c.Mode).Title, c.Median.Get(metric))).ToList()));
        }
        panel.Children.Add(MemoryBars(ok));

        // Every metric.
        var shown = ModeLab.MetricInfos.Where(i => ok.Any(c => c.Median.Get(i.Name) is not null)).ToList();
        var rows = new List<Border[]>();
        rows.Add([HeaderCell("Mode"), .. shown.Select(i => HeaderCell(i.Label, i.Explain)), HeaderCell("Note")]);
        foreach (var c in cells)
        {
            rows.Add([CellText(ModeLab.GetMode(c.Mode).Title, align: HorizontalAlignment.Left),
                .. shown.Select(i => CellText(c.Ok ? ModeLab.Format(c.Median.Get(i.Name), i.Unit) : "")),
                CellText(c.Note ?? "", align: HorizontalAlignment.Left)]);
        }
        panel.Children.Add(Header("All numbers"));
        panel.Children.Add(Table(shown.Count + 2, rows));

        var shots = cells.Where(c => c.Screenshot is not null && File.Exists(Path.Combine(outDir, c.Screenshot))).ToList();
        if (shots.Count > 0)
        {
            panel.Children.Add(Header("Screenshots (every mode should draw the same thing; click to open)"));
            var wrap = new VariableSizedWrapGrid { Orientation = Orientation.Horizontal, ItemWidth = 340, ItemHeight = 250 };
            foreach (var c in shots)
            {
                string path = Path.Combine(outDir, c.Screenshot!);
                var image = new Image { Source = new BitmapImage(new Uri(path)), Width = 320, Stretch = Stretch.Uniform };
                var item = new StackPanel { Spacing = 4 };
                var button = new Button { Content = image, Padding = new Thickness(0) };
                button.Click += (_, _) => Open(path);
                item.Children.Add(button);
                item.Children.Add(new TextBlock { Text = ModeLab.GetMode(c.Mode).Title, FontSize = 12 });
                wrap.Children.Add(item);
            }
            panel.Children.Add(wrap);
        }
        return panel;
    }

    static StackPanel Bars(ModeLab.MetricInfo info, List<(string Label, double? Value)> values)
    {
        var panel = new StackPanel { Spacing = 2 };
        panel.Children.Add(new TextBlock { Text = info.Label, FontWeight = FontWeights.SemiBold });
        panel.Children.Add(new TextBlock { Text = info.Explain, Opacity = 0.7, FontSize = 12, TextWrapping = TextWrapping.Wrap });
        double max = values.Select(v => v.Value ?? 0).DefaultIfEmpty(0).Max();
        foreach (var (label, value) in values)
        {
            panel.Children.Add(BarRow(label, [(value ?? 0, BarBlue)], max, ModeLab.Format(value, info.Unit)));
        }
        return panel;
    }

    static StackPanel MemoryBars(List<ModeLab.Cell> cells)
    {
        var panel = new StackPanel { Spacing = 2 };
        panel.Children.Add(new TextBlock { Text = "Memory", FontWeight = FontWeights.SemiBold });
        var key = new StackPanel { Orientation = Orientation.Horizontal, Spacing = 6 };
        foreach (var (label, color) in new[] { ("app private", BarBlue), ("DWM growth", BarOrange), ("GPU (separate bar)", BarGreen) })
        {
            key.Children.Add(new Border { Width = 10, Height = 10, Background = new SolidColorBrush(color), VerticalAlignment = VerticalAlignment.Center });
            key.Children.Add(new TextBlock { Text = label, FontSize = 12, Margin = new Thickness(0, 0, 10, 0) });
        }
        panel.Children.Add(key);
        double max = cells.Select(c => Math.Max((c.Median.PrivateMB ?? 0) + Math.Max(0, c.Median.DwmDeltaMB ?? 0), c.Median.GpuMB ?? 0)).DefaultIfEmpty(0).Max();
        foreach (var c in cells)
        {
            panel.Children.Add(BarRow(ModeLab.GetMode(c.Mode).Title,
                [(c.Median.PrivateMB ?? 0, BarBlue), (Math.Max(0, c.Median.DwmDeltaMB ?? 0), BarOrange)], max,
                $"{ModeLab.Format(c.Median.TotalMB, "MB")} (peak {ModeLab.Format(c.Median.PeakTotalMB, "MB")}, working set {ModeLab.Format(c.Median.WorkingSetMB, "MB")})"));
            panel.Children.Add(BarRow("", [(c.Median.GpuMB ?? 0, BarGreen)], max,
                $"GPU {ModeLab.Format(c.Median.GpuMB, "MB")} (dedicated {ModeLab.Format(c.Median.GpuLocalMB, "MB")}, shared {ModeLab.Format(c.Median.GpuSharedMB, "MB")})"));
        }
        return panel;
    }

    static StackPanel BarRow(string label, (double Value, Color Color)[] segments, double max, string text)
    {
        var row = new StackPanel { Orientation = Orientation.Horizontal, Spacing = 8 };
        row.Children.Add(new TextBlock { Text = label, Width = 220, TextTrimming = TextTrimming.CharacterEllipsis });
        var bar = new StackPanel { Orientation = Orientation.Horizontal, Height = 14, VerticalAlignment = VerticalAlignment.Center };
        foreach (var (value, color) in segments)
        {
            bar.Children.Add(new Border { Width = max <= 0 ? 0 : 400 * value / max, Background = new SolidColorBrush(color) });
        }
        row.Children.Add(bar);
        row.Children.Add(new TextBlock { Text = text, FontSize = 12, VerticalAlignment = VerticalAlignment.Center });
        return row;
    }
}
