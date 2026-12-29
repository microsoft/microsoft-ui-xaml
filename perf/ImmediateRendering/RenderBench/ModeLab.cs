using System.Diagnostics;
using System.Globalization;
using System.Net;
using System.Text;
using System.Text.Json;
using Microsoft.Win32;

namespace RenderBench;

// Mode Lab: runs user-facing scenarios in every rendering mode (one RenderBench process per run, because modes are chosen
// by environment variables at startup), then compares what a user would notice: smoothness, response time, CPU (battery),
// memory, startup, and a screenshot of each mode for correctness. Front ends: "--lab-run" (headless, writes report.html)
// and "--lab" (LabWindow).
static class ModeLab
{
    public enum Better { Lower, Higher }

    public sealed record Scenario(string Id, string Title, string Question, string Explain, string Scene, string[] Args,
        string Primary, Better PrimaryBetter, bool Idle = false);

    public sealed record Mode(string Id, string Title, string Explain, Dictionary<string, string> Env, string[] Args,
        bool NeedsAdmin = false, bool Ablation = false);

    // One optimization = the same renderer with and without it. Mode Lab reports Without -> With per scenario.
    public sealed record Optimization(string Name, string With, string Without, string Explain);

    public static readonly Scenario[] Scenarios =
    [
        new("scroll", "Scroll a long list", "Does a 10,000-item list scroll smoothly?",
            "Inbox: virtualized ListView scrolled continuously. Smooth = every frame on time, no hitches.",
            "inbox", [], nameof(Metrics.OnTimePct), Better.Higher),
        new("typing", "Typing and clicking", "How fast does the app react when I type or click?",
            "Form: typing, focus moves, hover and popups at 10 inputs/s. Response = input to the frame that shows it.",
            "form", [], nameof(Metrics.LatencyP95), Better.Lower),
        new("static", "Mostly static page, small updates", "What does it cost to keep a mostly static page up to date?",
            "Dashboard: 200 tiles, 10% change 10 times a second, plus clicks. Lower CPU = longer battery.",
            "dashboard", [], nameof(Metrics.TotalCpu), Better.Lower),
        new("live", "Live data ticking", "Can it keep up with a big live heatmap?",
            "LiveGrid: 6,000 always-visible tiles, 30 change every 100 ms. The immediate renderer's best case.",
            "livegrid", [], nameof(Metrics.OnTimePct), Better.Higher),
        new("gallery", "Image gallery", "Does an image grid scroll smoothly with hover effects?",
            "Gallery: 500 images in a GridView, scrolling and hover zoom.",
            "gallery", [], nameof(Metrics.OnTimePct), Better.Higher),
        new("resize", "Window resize", "Does resizing the window stay smooth?",
            "Resize: 60 programmatic resizes between 800x600 and 1600x1000. Watch p95 frame time and hitches.",
            "resize", ["--items", "60"], nameof(Metrics.P95FrameMs), Better.Lower),
        new("navigation", "Page navigation", "How long do page switches take?",
            "NavChurn: 60 Frame navigations over 10 page types, no page cache. Lower total time = faster switching.",
            "navchurn", ["--items", "60"], nameof(Metrics.Seconds), Better.Lower),
        new("idle", "Idle cost", "How much battery does the app use when nothing changes?",
            "Settings page with no input or updates. CPU of the app plus the desktop compositor (dwm.exe).",
            "settings", ["--input-hz", "0"], nameof(Metrics.TotalCpu), Better.Lower, Idle: true),
        new("stress", "Stress: rotating tiles", "Synthetic worst case: everything moves every frame.",
            "Sustained: 200 rounded tiles rotating forever plus text updates. Not a real app; full repaint every frame.",
            "sustained", ["--items", "200"], nameof(Metrics.OnTimePct), Better.Higher),
        new("busy", "UI thread busy", "Do animations keep moving while the app's UI thread is stuck?",
            "Independent: a sliding/fading square and a ProgressRing while the UI thread sleeps 1 s every 4 s. A screen probe " +
            "measures the longest time the picture froze during each block. Compositor modes animate off-thread; immediate modes " +
            "rely on their render thread, which takes over after ~34 ms without a UI frame.",
            "independent", [], nameof(Metrics.FrozenMs), Better.Lower),
    ];

    const string Backend = "WINUI_RENDERING_BACKEND";

    public static readonly Mode[] Modes =
    [
        new("lifted", "Stock WinUI (lifted)", "Today's WinUI: visuals composed by the in-app (lifted) compositor.", new(), []),
        new("gdiplus", "GDI+ (CPU)", "Immediate renderer drawing with GDI+ on the CPU only.", new() { [Backend] = "gdiplus" }, []),
        new("d2d-hw", "Immediate D2D", "Immediate renderer: Direct2D on the GPU, whole damage repainted each frame.",
            new() { [Backend] = "d2d-hw" }, []),
        new("d2d-hw-retained", "Immediate D2D + layers", "Immediate D2D that paints each animating element's subtree once into a GPU bitmap and moves the bitmap.",
            new() { [Backend] = "d2d-hw", ["WINUI_IMMEDIATE_RETAINED_LAYERS"] = "1" }, []),
        new("d2d-hw-gpuq", "Immediate GPU quads", "Immediate renderer with rectangles, borders and text drawn by its own GPU shader.",
            new() { [Backend] = "d2d-hw", ["WINUI_IMMEDIATE_GPU_QUADS"] = "1" }, []),
        new("d2d-hw-gpuq-hwnd", "GPU quads + HWND swapchain", "GPU quads presented straight to the window (no in-app compositor).",
            new() { [Backend] = "d2d-hw", ["WINUI_IMMEDIATE_GPU_QUADS"] = "1", ["WINUI_IMMEDIATE_HWND_SWAPCHAIN"] = "1" }, []),
        new("d2d-hw-gpuq-hwnd-pipe", "GPU quads + HWND + paint thread", "As above, but drawing and Present run on a worker thread " +
            "while the UI thread lays out and walks the next frame.",
            new() { [Backend] = "d2d-hw", ["WINUI_IMMEDIATE_GPU_QUADS"] = "1", ["WINUI_IMMEDIATE_HWND_SWAPCHAIN"] = "1",
                ["WINUI_IMMEDIATE_PIPELINE"] = "1" }, []),
        new("d2d-hw-gpuq-lean", "GPU quads, memory-lean", "GPU quads tuned for memory: after 500 ms " +
            "without painting it drops its scratch textures and Direct2D caches and trims the driver's pools. The first frame " +
            "after idle is slower while they are recreated.",
            new() { [Backend] = "d2d-hw", ["WINUI_IMMEDIATE_GPU_QUADS"] = "1", ["WINUI_IMMEDIATE_TRIM_IDLE"] = "500" }, []),
        new("system", "System compositor (DWM)", "Stock WinUI with visuals composed by the OS compositor. Needs an elevated (admin) run.",
            new(), ["--composition-engine", "system"], NeedsAdmin: true),

        // ---- ablation: one optimization switched off (not in 'all'; use --modes ablation) ----
        new("d2d-hw-naive", "D2D, no optimizations", "Immediate D2D with damage, subtree reuse, scroll blits and dirty-rect Present all off: " +
            "the whole tree walked and the whole window painted and presented every frame.",
            new() { [Backend] = "d2d-hw", ["WINUI_IMMEDIATE_NO_DAMAGE"] = "1", ["WINUI_IMMEDIATE_FULL_WALK"] = "1",
                ["WINUI_IMMEDIATE_NO_SCROLL_BLIT"] = "1", ["WINUI_IMMEDIATE_NO_DIRTY_PRESENT"] = "1" }, [], Ablation: true),
        new("d2d-hw-nodamage", "D2D without damage", "Immediate D2D repainting the whole window each painted frame (also no scroll blits, full Present).",
            new() { [Backend] = "d2d-hw", ["WINUI_IMMEDIATE_NO_DAMAGE"] = "1" }, [], Ablation: true),
        new("d2d-hw-noreuse", "D2D without subtree reuse", "Immediate D2D walking every element every frame (no copying of unchanged subtrees' commands).",
            new() { [Backend] = "d2d-hw", ["WINUI_IMMEDIATE_FULL_WALK"] = "1" }, [], Ablation: true),
        new("d2d-hw-noblit", "D2D without scroll blits", "Immediate D2D repainting scrolled content instead of moving last frame's pixels (ScrollPixels).",
            new() { [Backend] = "d2d-hw", ["WINUI_IMMEDIATE_NO_SCROLL_BLIT"] = "1" }, [], Ablation: true),
        new("d2d-hw-nodirty", "D2D without dirty-rect Present", "Immediate D2D presenting the whole buffer (no dirty rects to DWM).",
            new() { [Backend] = "d2d-hw", ["WINUI_IMMEDIATE_NO_DIRTY_PRESENT"] = "1" }, [], Ablation: true),
        new("d2d-hw-gpuq-noatlas", "GPU quads without GPU text", "GPU quads for rectangles and borders, but text drawn by Direct2D (no glyph atlas texture).",
            new() { [Backend] = "d2d-hw", ["WINUI_IMMEDIATE_GPU_QUADS"] = "1", ["WINUI_IMMEDIATE_GPU_TEXT"] = "0" }, [], Ablation: true),
        new("d2d-hw-gpuq-retained", "GPU quads + layers", "GPU quads plus retained layers for animating subtrees.",
            new() { [Backend] = "d2d-hw", ["WINUI_IMMEDIATE_GPU_QUADS"] = "1", ["WINUI_IMMEDIATE_RETAINED_LAYERS"] = "1" }, [], Ablation: true),
    ];

    public static readonly Optimization[] Optimizations =
    [
        new("All damage-side optimizations", "d2d-hw", "d2d-hw-naive", "Damage + subtree reuse + scroll blits + dirty-rect Present together."),
        new("Damage (repaint only what changed)", "d2d-hw", "d2d-hw-nodamage", "Diff each element's drawing against last frame; paint only the changed pixels."),
        new("Subtree reuse (walk)", "d2d-hw", "d2d-hw-noreuse", "Copy an unchanged subtree's commands from last frame instead of visiting its elements."),
        new("Scroll blits (ScrollPixels)", "d2d-hw", "d2d-hw-noblit", "Move scrolled pixels on the GPU; paint only the exposed strip."),
        new("Dirty-rect Present", "d2d-hw", "d2d-hw-nodirty", "Tell DWM which rectangles changed so it recomposes only those."),
        new("GPU quads (instanced shader)", "d2d-hw-gpuq", "d2d-hw", "Rectangles, borders and text as instanced quads in one draw call instead of Direct2D calls."),
        new("GPU text (glyph atlas)", "d2d-hw-gpuq", "d2d-hw-gpuq-noatlas", "Glyphs rasterized once into a 2048x2048 A8 atlas (4 MB) and drawn as quads."),
        new("Retained layers (D2D)", "d2d-hw-retained", "d2d-hw", "Animating subtrees cached in GPU bitmaps and moved instead of repainted."),
        new("Retained layers (GPU quads)", "d2d-hw-gpuq-retained", "d2d-hw-gpuq", "As above, on top of GPU quads."),
        new("HWND swapchain", "d2d-hw-gpuq-hwnd", "d2d-hw-gpuq", "Present straight to the window instead of through the in-app compositor (loses Mica/Acrylic/transparency)."),
        new("Paint thread", "d2d-hw-gpuq-hwnd-pipe", "d2d-hw-gpuq-hwnd", "Draw + Present on a worker thread while the UI thread prepares the next frame."),
        new("Memory-lean", "d2d-hw-gpuq-lean", "d2d-hw-gpuq", "Idle trimming: after 500 ms without painting, scratch textures, Direct2D caches and driver pools are released."),
    ];

    public sealed class Metrics
    {
        public double? Fps { get; set; }
        // Frames DWM actually displayed (DwmGetCompositionTimingInfo), not UI ticks.
        public double? DisplayFps { get; set; }
        public double? DisplayP95Ms { get; set; }
        public double? DisplaySmoothPct { get; set; }
        public double? DisplaySkippedPct { get; set; }
        public double? OnTimePct { get; set; }
        public double? P50FrameMs { get; set; }
        public double? P95FrameMs { get; set; }
        public double? MaxFrameMs { get; set; }
        public double? Long50 { get; set; }
        public double? LatencyP50 { get; set; }
        public double? LatencyP95 { get; set; }
        public double? LatencyCount { get; set; }
        public double? AppCpu { get; set; }
        public double? DwmCpu { get; set; }
        public double? TotalCpu { get; set; }
        public double? PrivateMB { get; set; }
        public double? PeakPrivateMB { get; set; }
        public double? WorkingSetMB { get; set; }
        public double? GpuMB { get; set; }
        public double? GpuLocalMB { get; set; }
        public double? GpuSharedMB { get; set; }
        public double? DwmDeltaMB { get; set; }
        public double? TotalMB { get; set; }
        public double? PeakTotalMB { get; set; }
        public double? StartupMs { get; set; }
        public double? Seconds { get; set; }
        public double? FrozenMs { get; set; }
        public double? BlockUpdates { get; set; }

        // ---- immediate renderer phases (WINUI_IMMEDIATE_STATS), per painted frame during the interaction ----
        public double? PaintedFps { get; set; }
        public double? TickMs { get; set; }
        public double? LayoutMs { get; set; }
        public double? WalkMs { get; set; }
        public double? DamageMs { get; set; }
        public double? PaintMs { get; set; }
        public double? WaitMs { get; set; }
        public double? CommitMs { get; set; }
        public double? WorkerPaintMs { get; set; }
        public double? EndDrawMs { get; set; }
        public double? PresentMs { get; set; }
        public double? FrameWorkMs { get; set; }
        public double? FrameWorkP95Ms { get; set; }
        public double? FrameCpuMs { get; set; }
        public double? DamagePct { get; set; }
        public double? Visited { get; set; }
        public double? ReusedSubtrees { get; set; }
        public double? Commands { get; set; }
        public double? BlitFramesPct { get; set; }
        public double? LayerHits { get; set; }
        public double? LayerRebuilds { get; set; }
        // ---- immediate renderer memory (WINUI_IMMEDIATE_STATS "# mem", estimates, all islands) ----
        public double? MemSwapChainMB { get; set; }
        public double? MemScratchMB { get; set; }
        public double? MemLayersMB { get; set; }
        public double? MemAtlasMB { get; set; }
        public double? MemGpuBufMB { get; set; }
        public double? MemCachesMB { get; set; }
        public double? MemDisplayListMB { get; set; }
        public double? MemRendererMB { get; set; }

        public double? Get(string name) => (double?)typeof(Metrics).GetProperty(name)!.GetValue(this);
        public void Set(string name, double? value) => typeof(Metrics).GetProperty(name)!.SetValue(this, value);
        public static readonly string[] Names = typeof(Metrics).GetProperties().Where(p => p.PropertyType == typeof(double?)).Select(p => p.Name).ToArray();
    }

    public sealed class RunResult
    {
        public string Scenario { get; set; } = "";
        public string Mode { get; set; } = "";
        public int Repeat { get; set; }
        public bool Ok { get; set; }
        public string? Error { get; set; }
        public string? Actual { get; set; }
        // "# fallback" / "# paint-failed" lines from the stats file: why the immediate renderer stopped painting.
        public string? RendererIssue { get; set; }
        public string? InputMode { get; set; }
        public double? RefreshHz { get; set; }
        public string? Screenshot { get; set; }
        public Metrics Metrics { get; set; } = new();
    }

    public sealed class Cell
    {
        public string Scenario { get; set; } = "";
        public string Mode { get; set; } = "";
        public int Runs { get; set; }
        public bool Ok { get; set; }
        public string? Note { get; set; }
        public string? Screenshot { get; set; }
        public Metrics Median { get; set; } = new();
        // Primary metric relative to the best mode in the scenario: 0 = best, larger = worse. Rating: good/fair/poor.
        public string Rating { get; set; } = "";
        public bool Best { get; set; }
        // Lowest memory (app + DWM) among the modes rated "good" (close to the best) on the primary metric.
        public bool MemoryPick { get; set; }
    }

    public sealed class LabResults
    {
        public string Created { get; set; } = DateTime.Now.ToString("yyyy-MM-dd HH:mm", CultureInfo.InvariantCulture);
        public string Machine { get; set; } = $"{Environment.GetEnvironmentVariable("PROCESSOR_IDENTIFIER")} ({Environment.ProcessorCount} cores), " +
            $"{System.Runtime.InteropServices.RuntimeInformation.OSDescription}";
        public double InteractionSeconds { get; set; }
        public List<string> ScenarioIds { get; set; } = [];
        public List<string> ModeIds { get; set; } = [];
        public List<RunResult> Runs { get; set; } = [];
        public List<Cell> Cells { get; set; } = [];
        public List<string> Notes { get; set; } = [];
    }

    // RealInput: drive scenes with OS input (SendInput clicks/keys/wheel at screen coordinates). Off by default because
    // that input goes to whatever window is in front, so it can click into or type into other apps if focus moves.
    public sealed record Request(IReadOnlyList<string> ScenarioIds, IReadOnlyList<string> ModeIds, double InteractionSeconds, int Repeat,
        string OutDir, bool RealInput = false, bool AllowLowRefresh = false);

    public static Scenario GetScenario(string id) => Scenarios.First(s => s.Id == id);
    public static Mode GetMode(string id) => Modes.First(m => m.Id == id);

    public static IEnumerable<string> AblationModeIds => Modes.Select(m => m.Id)
        .Where(id => id == "lifted" || Optimizations.Any(o => o.With == id || o.Without == id));

    // ---- headless front end ----

    public static int RunHeadless(string[] args)
    {
        string? Arg(string name) => Array.IndexOf(args, name) is int i and >= 0 && i + 1 < args.Length ? args[i + 1] : null;
        List<string> ListArg(string name, IEnumerable<string> all)
        {
            string? value = Arg(name);
            if (value is null || value.Equals("all", StringComparison.OrdinalIgnoreCase))
            {
                return all.ToList();
            }
            return value.Split(',', StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries).ToList();
        }
        var scenarios = ListArg("--scenarios", Scenarios.Select(s => s.Id));
        var modes = ListArg("--modes", Modes.Where(m => !m.Ablation).Select(m => m.Id));
        // 'ablation': stock WinUI for reference plus every mode an optimization is measured with or without.
        if (modes.Remove("ablation"))
        {
            modes = modes.Concat(AblationModeIds).Distinct().ToList();
        }
        foreach (var s in scenarios.Where(s => Scenarios.All(x => x.Id != s)))
        {
            Console.Error.WriteLine($"unknown scenario '{s}'; expected {string.Join(",", Scenarios.Select(x => x.Id))}");
            return 2;
        }
        foreach (var m in modes.Where(m => Modes.All(x => x.Id != m)))
        {
            Console.Error.WriteLine($"unknown mode '{m}'; expected {string.Join(",", Modes.Select(x => x.Id))}");
            return 2;
        }
        double interaction = double.TryParse(Arg("--interaction"), NumberStyles.Float, CultureInfo.InvariantCulture, out var n) && n > 0 ? n : 10;
        int repeat = int.TryParse(Arg("--repeat"), out var r) && r > 0 ? r : 1;
        string outDir = Path.GetFullPath(Arg("--out") ?? Path.Combine(AppContext.BaseDirectory, "..", "ModeLabResults",
            DateTime.Now.ToString("yyyyMMdd-HHmmss", CultureInfo.InvariantCulture)));
        bool realInput = args.Contains("--real-input");
        bool allowLowRefresh = args.Contains("--allow-low-refresh");
        var results = Task.Run(() => RunAsync(new Request(scenarios, modes, interaction, repeat, outDir, realInput, allowLowRefresh),  new SyncProgress(Console.Error), CancellationToken.None))
            .GetAwaiter().GetResult();
        Console.Error.WriteLine($"report: {Path.Combine(outDir, "report.html")}");
        return results.Runs.Any(x => x.Ok) ? 0 : 1;
    }

    sealed class SyncProgress(TextWriter writer) : IProgress<string>
    {
        public void Report(string value) => writer.WriteLine(value);
    }

    // Re-ranks saved results with the current rules and rewrites report.html next to them.
    public static int Rereport(string resultsJson)
    {
        string path = Path.GetFullPath(resultsJson);
        var results = Load(path);
        Aggregate(results);
        string report = Path.Combine(Path.GetDirectoryName(path)!, "report.html");
        File.WriteAllText(report, Report(results));
        Console.Error.WriteLine($"report: {report}");
        return 0;
    }

    // ---- engine ----

    public static async Task<LabResults> RunAsync(Request request, IProgress<string> progress, CancellationToken token)
    {
        Directory.CreateDirectory(request.OutDir);
        string shots = Path.Combine(request.OutDir, "shots");
        Directory.CreateDirectory(shots);
        var results = new LabResults
        {
            InteractionSeconds = request.InteractionSeconds,
            ScenarioIds = request.ScenarioIds.ToList(),
            ModeIds = request.ModeIds.ToList(),
        };

        bool systemOverride = false;
        object? previousOverride = null;
        if (request.ModeIds.Any(m => GetMode(m).NeedsAdmin))
        {
            (systemOverride, previousOverride) = SetSystemOverride(progress, results);
        }

        double? dwmBaseline = null;
        int total = request.ScenarioIds.Count * request.ModeIds.Count * request.Repeat;
        int index = 0;
        string? stop = null;
        bool timingsSeen = false, checkedRefresh = false;
        try
        {
            for (int rep = 1; rep <= request.Repeat && stop is null; rep++)
            {
                foreach (string scenarioId in request.ScenarioIds)
                {
                    if (stop is not null)
                    {
                        break;
                    }
                    // Modes interleave inside each scenario so drift (thermal, background work) spreads across modes.
                    foreach (string modeId in request.ModeIds)
                    {
                        token.ThrowIfCancellationRequested();
                        index++;
                        var scenario = GetScenario(scenarioId);
                        var mode = GetMode(modeId);
                        progress.Report($"[{index}/{total}] {scenario.Title} - {mode.Title}" + (request.Repeat > 1 ? $" (repeat {rep})" : ""));
                        RunResult run;
                        if (mode.NeedsAdmin && !systemOverride)
                        {
                            run = new RunResult { Scenario = scenarioId, Mode = modeId, Repeat = rep, Error = "skipped: needs an elevated (admin) run" };
                        }
                        else
                        {
                            dwmBaseline ??= DwmPrivateMB();
                            await WaitForDwmAsync(dwmBaseline, progress, token);
                            // A run without phase timings is useless: retry it, and if it never gets them, exclude it.
                            for (int attempt = 1; ; attempt++)
                            {
                                try
                                {
                                    run = await RunOneAsync(scenario, mode, rep, request, shots, token);
                                }
                                catch (Exception ex) when (ex is not OperationCanceledException)
                                {
                                    // One broken run never ends the lab.
                                    run = new RunResult { Scenario = scenarioId, Mode = modeId, Repeat = rep, Error = "run failed: " + ex.Message };
                                }
                                if (!MissingTimings(run, scenario))
                                {
                                    break;
                                }
                                string why = run.RendererIssue ?? "no stats lines inside the interaction";
                                if (attempt > MaxTimingRetries)
                                {
                                    run.Ok = false;
                                    run.Error = $"no phase timings after {attempt} attempts ({why}); excluded";
                                    break;
                                }
                                progress.Report($"    no phase timings ({why}); retrying ({attempt}/{MaxTimingRetries})");
                                await WaitForDwmAsync(dwmBaseline, progress, token);
                            }
                        }
                        results.Runs.Add(run);
                        progress.Report(run.Ok ? "    " + Summary(scenario, run.Metrics) : "    " + run.Error);
                        if (run.Ok && run.RendererIssue is { } issue)
                        {
                            string warning = $"{scenarioId}/{modeId} repeat {rep}: renderer reported {issue}; part of this run may be Composition";
                            results.Notes.Add(warning);
                            progress.Report("    WARNING: " + warning);
                        }
                        timingsSeen |= run.Metrics.TickMs is not null;
                        if (run.Error?.StartsWith("no phase timings", StringComparison.Ordinal) == true)
                        {
                            string warning = $"{scenarioId}/{modeId} repeat {rep}: {run.Error} (raw logs in diag\\)" +
                                (timingsSeen ? "" : ". No run has phase timings yet: check that app\\Microsoft.UI.Xaml.dll is the branch build.");
                            results.Notes.Add(warning);
                            progress.Report("    WARNING: " + warning);
                        }
                        // Only a wrong refresh rate stops the lab, and only on the first completed run, before hours are spent.
                        if (!checkedRefresh && run.Ok)
                        {
                            checkedRefresh = true;
                            if (RefreshProblem(run, request) is { } problem)
                            {
                                stop = problem;
                                results.Notes.Add("Stopped early: " + problem);
                                progress.Report("STOPPED: " + problem);
                                break;
                            }
                        }
                        SaveCheckpoint(results, request);
                    }
                }
            }
        }
        finally
        {
            if (systemOverride)
            {
                RestoreSystemOverride(previousOverride);
            }
            Aggregate(results);
            await File.WriteAllTextAsync(Path.Combine(request.OutDir, "results.json"),
                JsonSerializer.Serialize(results, new JsonSerializerOptions { WriteIndented = true }), CancellationToken.None);
            await File.WriteAllTextAsync(Path.Combine(request.OutDir, "report.html"), Report(results), CancellationToken.None);
        }
        return results;
    }

    const int MaxTimingRetries = 2;

    static bool MissingTimings(RunResult run, Scenario scenario) =>
        run.Ok && !scenario.Idle && run.Metrics.Fps > 0 && run.Metrics.TickMs is null;

    static string? RefreshProblem(RunResult run, Request request)
    {
        if (!request.AllowLowRefresh && run.RefreshHz is { } hz && hz > 0 && hz < 100)
        {
            return $"the display runs at {hz:0} Hz, not 120 Hz, so fps and frame times are capped and not comparable. " +
                "Set the display to 120 Hz (and turn off dynamic refresh rate / battery saver), or pass --allow-low-refresh.";
        }
        return null;
    }

    // results.json after every run, so a crash or Ctrl+C keeps everything finished so far.
    static void SaveCheckpoint(LabResults results, Request request)
    {
        try
        {
            File.WriteAllText(Path.Combine(request.OutDir, "results.json"),
                JsonSerializer.Serialize(results, new JsonSerializerOptions { WriteIndented = true }));
        }
        catch (IOException)
        {
        }
    }

    static string Summary(Scenario scenario, Metrics m)
    {
        var parts = new List<string>();
        void Add(string label, double? v, string unit) { if (v is { } x) parts.Add($"{label} {x:0.#}{unit}"); }
        Add("on-time", m.OnTimePct, "%");
        Add("p95 frame", m.P95FrameMs, " ms");
        Add("response p95", m.LatencyP95, " ms");
        Add("cpu", m.TotalCpu, " ms/s");
        Add("mem", m.TotalMB, " MB");
        Add("gpu", m.GpuMB, " MB");
        Add("time", scenario.Primary == nameof(Metrics.Seconds) ? m.Seconds : null, " s");
        Add("frozen", m.FrozenMs, " ms");
        return string.Join(", ", parts);
    }

    static async Task<RunResult> RunOneAsync(Scenario scenario, Mode mode, int rep, Request request, string shots, CancellationToken token)
    {
        var run = new RunResult { Scenario = scenario.Id, Mode = mode.Id, Repeat = rep };
        string exe = Environment.ProcessPath!;
        string log = Path.Combine(Path.GetTempPath(), $"modelab-{scenario.Id}-{mode.Id}-{rep}.txt");
        string stats = Path.Combine(Path.GetTempPath(), $"modelab-{scenario.Id}-{mode.Id}-{rep}-stats.txt");
        string bmp = Path.Combine(Path.GetTempPath(), $"modelab-{scenario.Id}-{mode.Id}.bmp");
        File.Delete(log);
        File.Delete(stats);
        File.Delete(bmp);

        var psi = new ProcessStartInfo(exe) { UseShellExecute = false, WorkingDirectory = Path.GetDirectoryName(exe)! };
        foreach (var arg in new[] { "--scene", scenario.Scene, "--interaction", request.InteractionSeconds.ToString(CultureInfo.InvariantCulture),
            "--seed", "1", "--warmup", "3", "--settle", scenario.Idle ? "5" : "2", "--recovery", "1",
            "--input-mode", request.RealInput ? "auto" : "programmatic" })
        {
            psi.ArgumentList.Add(arg);
        }
        foreach (var arg in scenario.Args.Concat(mode.Args))
        {
            psi.ArgumentList.Add(arg);
        }
        if (rep == 1)
        {
            psi.ArgumentList.Add("--screenshot");
            psi.ArgumentList.Add(bmp);
        }
        foreach (var key in psi.Environment.Keys.Where(k => k.StartsWith("WINUI_", StringComparison.OrdinalIgnoreCase) ||
            k.StartsWith("RENDERBENCH_", StringComparison.OrdinalIgnoreCase)).ToList())
        {
            psi.Environment.Remove(key);
        }
        foreach (var (key, value) in mode.Env)
        {
            psi.Environment[key] = value;
        }
        psi.Environment["RENDERBENCH_FPS_LOG"] = log;
        // Per-frame phase times and the memory breakdown of the immediate renderer; lifted/system write "# composition" lines.
        psi.Environment["WINUI_IMMEDIATE_STATS"] = stats;
        if (scenario.Idle)
        {
            psi.Environment["RENDERBENCH_FPS_IDLE"] = "1";
        }

        double? dwmBefore = DwmPrivateMB();
        using var process = Process.Start(psi)!;
        using var timeout = CancellationTokenSource.CreateLinkedTokenSource(token);
        timeout.CancelAfter(TimeSpan.FromSeconds(request.InteractionSeconds + 180));
        try
        {
            await process.WaitForExitAsync(timeout.Token);
        }
        catch (OperationCanceledException)
        {
            try { process.Kill(); } catch (InvalidOperationException) { }
            if (token.IsCancellationRequested)
            {
                throw;
            }
            run.Error = "timed out";
            return run;
        }
        if (!File.Exists(log))
        {
            run.Error = $"no results (exit code {process.ExitCode})" + (process.ExitCode == 4 ? ": system compositor not selected" : "");
            return run;
        }
        Parse(File.ReadAllLines(log), run, dwmBefore);
        if (File.Exists(stats))
        {
            try
            {
                ParseStats(ReadShared(stats), File.ReadAllLines(log), run.Metrics);
                var issues = ReadShared(stats).Where(l => l.StartsWith("# fallback ", StringComparison.Ordinal) ||
                    l.StartsWith("# paint-failed ", StringComparison.Ordinal)).Select(l => l[2..]).Distinct().Take(3).ToList();
                run.RendererIssue = issues.Count > 0 ? string.Join("; ", issues) : null;
            }
            catch (Exception ex) when (ex is IOException or FormatException)
            {
                Console.Error.WriteLine($"stats parse failed: {ex.Message}");
            }
        }
        run.Ok = run.Metrics.Seconds is not null;
        if (!run.Ok)
        {
            run.Error = $"incomplete log (exit code {process.ExitCode})";
        }
        if (MissingTimings(run, scenario))
        {
            // Keep the raw logs so the missing timings can be diagnosed after the lab.
            string diag = Directory.CreateDirectory(Path.Combine(request.OutDir, "diag")).FullName;
            File.Copy(log, Path.Combine(diag, Path.GetFileName(log)), true);
            if (File.Exists(stats))
            {
                File.Copy(stats, Path.Combine(diag, Path.GetFileName(stats)), true);
            }
        }
        File.Delete(stats);
        if (rep == 1 && File.Exists(bmp))
        {
            string png = Path.Combine(shots, $"{scenario.Id}-{mode.Id}.png");
            try
            {
                await ToPngAsync(bmp, png);
                run.Screenshot = Path.Combine("shots", Path.GetFileName(png));
            }
            catch (Exception ex)
            {
                Console.Error.WriteLine($"screenshot conversion failed: {ex.Message}");
            }
            File.Delete(bmp);
        }
        return run;
    }

    static void Parse(string[] lines, RunResult run, double? dwmBefore)
    {
        var m = run.Metrics;
        static double D(string s) => double.Parse(s, CultureInfo.InvariantCulture);
        static double? Median(List<double> v) => v.Count == 0 ? null : v.OrderBy(x => x).ElementAt(v.Count / 2);
        var priv = new List<double>();
        var ws = new List<double>();
        var gpuLocal = new List<double>();
        var gpuShared = new List<double>();
        var gpu = new List<double>();
        var dwm = new List<double>();
        var blockUpdates = new List<double>();
        run.Actual = lines.FirstOrDefault();
        if (lines.FirstOrDefault(l => l.StartsWith("xaml immediate ", StringComparison.Ordinal)) is { } xaml)
        {
            run.Actual += " | " + xaml;
        }
        foreach (string line in lines)
        {
            string[] t = line.Split(' ', StringSplitOptions.RemoveEmptyEntries);
            if (line.StartsWith("interaction fps ") && t.Length >= 5)
            {
                m.Fps = D(t[2]);
                m.Seconds = D(t[4]);
            }
            else if (line.StartsWith("interaction frametimes ") && t.Length >= 12)
            {
                m.P50FrameMs = D(t[3]);
                m.P95FrameMs = D(t[5]);
                m.MaxFrameMs = D(t[9]);
                m.Long50 = D(t[11]);
            }
            else if (line.StartsWith("interaction ontime ") && t.Length >= 5)
            {
                m.OnTimePct = D(t[2]);
                run.RefreshHz = D(t[4]);
            }
            else if (line.StartsWith("interaction display ") && t.Length >= 24 && t[23] == "1")
            {
                // interaction display fps X frames F refreshes R vblankhz V p50 a p95 b max c skipped S smooth s unsampled u valid 1
                m.DisplayFps = D(t[3]);
                m.DisplayP95Ms = D(t[13]);
                m.DisplaySmoothPct = D(t[19]);
                m.DisplaySkippedPct = D(t[7]) > 0 ? 100 * D(t[17]) / D(t[7]) : null;
            }
            else if (line.StartsWith("interaction latency ") && t.Length >= 14)
            {
                m.LatencyP50 = D(t[3]);
                m.LatencyP95 = D(t[5]);
                m.LatencyCount = D(t[9]);
                run.InputMode = t[13];
            }
            else if (line.StartsWith("interaction cpu app ") && t.Length >= 6)
            {
                m.AppCpu = D(t[3]);
                m.DwmCpu = D(t[5]);
                m.TotalCpu = m.AppCpu + m.DwmCpu;
            }
            else if (line.StartsWith("uiblock ms ") && t.Length >= 7)
            {
                // uiblock ms M changes C maxgap G: worst block wins; updates averaged per second of block.
                m.FrozenMs = Math.Max(m.FrozenMs ?? 0, D(t[6]));
                blockUpdates.Add(D(t[4]) * 1000 / Math.Max(1, D(t[2])));
            }
            else if (line.StartsWith("startup ms ") && t.Length >= 3)
            {
                m.StartupMs = D(t[2]);
            }
            else if (line.StartsWith("mem ") && t.Length >= 11)
            {
                // mem private P ws W gpulocal L gpunonlocal N dwmprivate D
                priv.Add(D(t[2]));
                ws.Add(D(t[4]));
                gpuLocal.Add(D(t[6]));
                gpuShared.Add(D(t[8]));
                gpu.Add(D(t[6]) + D(t[8]));
                if (D(t[10]) > 0)
                {
                    dwm.Add(D(t[10]));
                }
            }
        }
        m.BlockUpdates = Median(blockUpdates);
        m.PrivateMB = Median(priv);
        m.PeakPrivateMB = priv.Count == 0 ? null : priv.Max();
        m.WorkingSetMB = Median(ws);
        m.GpuLocalMB = Median(gpuLocal);
        m.GpuSharedMB = Median(gpuShared);
        m.GpuMB = Median(gpu);
        if (dwmBefore is { } before && Median(dwm) is { } during)
        {
            m.DwmDeltaMB = during - before;
        }
        m.TotalMB = m.PrivateMB + (m.DwmDeltaMB ?? 0);
        m.PeakTotalMB = m.PeakPrivateMB + (dwmBefore is { } b && dwm.Count > 0 ? dwm.Max() - b : 0);
    }

    static string[] ReadShared(string path)
    {
        using var stream = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
        using var reader = new StreamReader(stream);
        var lines = new List<string>();
        while (reader.ReadLine() is { } line)
        {
            lines.Add(line);
        }
        return lines.ToArray();
    }

    // WINUI_IMMEDIATE_STATS: one line per painted island frame (columns in ImmediateRenderer.cpp GetStatsFile) plus
    // "# mem" lines every 60 frames. Only frames that started inside the interaction ("interaction qpcus" in the fps log,
    // same QPC clock) count. Times are wall-clock per painted frame (QPC timestamps, every frame, not sampled). Tick includes
    // the app's Rendering callbacks; Damage and Paint exclude the UI thread's waits (swap chain, paint thread), reported as
    // Wait. With the paint thread, Paint is the UI thread's share only; the worker's paint (previous job) is WorkerPaint and
    // enddraw/present are the worker's numbers for the previous job.
    // Composition modes (lifted/system) write "# composition" lines instead, one per frame with a render walk: Tick, Layout,
    // Walk (HWWalk building comp nodes) and Commit (SubmitPrimitiveCompositionCommands); rasterizing happens later on the
    // compositor thread and is not included. Damage/Paint/Wait and the immediate-only counters stay empty for them.
    static void ParseStats(string[] stats, string[] fpsLog, Metrics m)
    {
        static double D(string s) => double.Parse(s, CultureInfo.InvariantCulture);
        long begin = long.MinValue, end = long.MaxValue;
        foreach (string line in fpsLog)
        {
            string[] t = line.Split(' ', StringSplitOptions.RemoveEmptyEntries);
            if (line.StartsWith("interaction qpcus ", StringComparison.Ordinal) && t.Length >= 4)
            {
                begin = long.Parse(t[2], CultureInfo.InvariantCulture);
                end = long.Parse(t[3], CultureInfo.InvariantCulture);
            }
        }
        var area = new Dictionary<string, double>();
        var mem = new Dictionary<string, double[]>();
        bool after = false;
        int frames = 0, blitFrames = 0;
        double tick = 0, layout = 0, walk = 0, damage = 0, paint = 0, wait = 0, commit = 0, workerPaint = 0, endDraw = 0, present = 0, cpu = 0, damagePct = 0;
        int workerFrames = 0, compFrames = 0, commitFrames = 0;
        double visited = 0, reused = 0, commands = 0, hits = 0, rebuilds = 0;
        int cpuFrames = 0, damageFrames = 0;
        var work = new List<double>();
        foreach (string line in stats)
        {
            string[] t = line.Split(' ', StringSplitOptions.RemoveEmptyEntries);
            if (line.StartsWith("# mem ", StringComparison.Ordinal) && t.Length >= 20)
            {
                if (!after)
                {
                    // island I swapchain A surface B scratch C layers D atlas E gpubuf F caches G displaylist H
                    mem[t[3]] = [D(t[5]), D(t[7]), D(t[9]), D(t[11]), D(t[13]), D(t[15]), D(t[17]), D(t[19])];
                }
                continue;
            }
            if (line.StartsWith("# composition ", StringComparison.Ordinal))
            {
                // # composition frame F startus S tickus T ... (name value pairs)
                var kv = new Dictionary<string, double>();
                for (int i = 2; i + 1 < t.Length; i += 2)
                {
                    kv[t[i]] = D(t[i + 1]);
                }
                double K(string name) => Math.Max(0, kv.GetValueOrDefault(name));
                long cstart = (long)kv.GetValueOrDefault("startus");
                if (cstart > end || cstart < begin)
                {
                    continue;
                }
                frames++;
                compFrames++;
                tick += K("tickus") + K("renderingcbus");
                layout += Math.Max(0, K("layoutus") - K("renderingcbus"));
                walk += K("walkus");
                if (kv.GetValueOrDefault("commitus", -1) >= 0)
                {
                    commit += K("commitus");
                    commitFrames++;
                }
                visited += K("visited");
                work.Add(K("frameus") / 1000);
                if (kv.GetValueOrDefault("framecpuus", -1) >= 0)
                {
                    cpu += K("framecpuus");
                    cpuFrames++;
                }
                continue;
            }
            if (t.Length < 37 || !uint.TryParse(t[0], out _))
            {
                continue;
            }
            double V(int i) => Math.Max(0, D(t[i]));
            if (t[12] == "1")
            {
                area[t[1]] = Math.Max(area.GetValueOrDefault(t[1]), D(t[11]));
            }
            long start = long.Parse(t[23], CultureInfo.InvariantCulture);
            if (start > end)
            {
                after = true;
                continue;
            }
            if (start < begin)
            {
                continue;
            }
            frames++;
            visited += V(3);
            commands += V(6);
            blitFrames += D(t[7]) > 0 ? 1 : 0;
            reused += V(15);
            hits += V(17);
            rebuilds += V(18);
            endDraw += V(21);
            present += V(22);
            // The Rendering callback runs between TickEnd and LayoutEnd; move it from layout to tick.
            tick += V(24) + V(26);
            layout += Math.Max(0, V(25) - V(26));
            // Columns 37+ (older DLLs lack them): swap-chain wait inside paint, UI wait for the paint thread, pipelined flag,
            // and the worker's paint time for the previous job.
            double latencyWait = t.Length > 41 ? V(37) : 0;
            double pipeWait = t.Length > 41 ? V(38) : 0;
            double walkWall = D(t[30]);
            walk += walkWall >= 0 ? walkWall : V(13);
            damage += walkWall >= 0 ? Math.Max(0, D(t[13]) - walkWall - pipeWait) : 0;
            paint += Math.Max(0, V(14) - latencyWait);
            wait += latencyWait + pipeWait;
            if (t.Length > 41 && t[39] == "1" && D(t[40]) >= 0)
            {
                workerPaint += D(t[40]);
                workerFrames++;
            }
            work.Add((V(24) + V(25) + V(27) + V(13) + V(14)) / 1000);
            double frameCpu = 0;
            foreach (int i in new[] { 31, 32, 33, 34, 35, 36 })
            {
                frameCpu += V(i);
            }
            if (D(t[31]) >= 0)
            {
                cpu += frameCpu;
                cpuFrames++;
            }
            if (area.TryGetValue(t[1], out double a) && a > 0)
            {
                damagePct += 100 * Math.Min(1, D(t[11]) / a);
                damageFrames++;
            }
        }
        if (mem.Count > 0)
        {
            const double MB = 1024 * 1024;
            double Sum(int i) => mem.Values.Sum(v => v[i]) / MB;
            m.MemSwapChainMB = Sum(0);
            m.MemScratchMB = Sum(2);
            m.MemLayersMB = Sum(3);
            m.MemAtlasMB = Sum(4);
            m.MemGpuBufMB = Sum(5);
            m.MemCachesMB = Sum(6);
            m.MemDisplayListMB = Sum(7);
            // surface already contains scratch and layers.
            m.MemRendererMB = Sum(0) + Sum(1) + Sum(4) + Sum(5) + Sum(6) + Sum(7);
        }
        if (frames == 0)
        {
            return;
        }
        if (begin != long.MinValue && end > begin)
        {
            m.PaintedFps = frames / ((end - begin) / 1e6);
        }
        m.TickMs = tick / frames / 1000;
        m.LayoutMs = layout / frames / 1000;
        m.WalkMs = walk / frames / 1000;
        m.CommitMs = commitFrames == 0 ? null : commit / commitFrames / 1000;
        m.WorkerPaintMs = workerFrames == 0 ? null : workerPaint / workerFrames / 1000;
        m.FrameWorkMs = work.Average();
        m.FrameWorkP95Ms = work.OrderBy(x => x).ElementAt(Math.Min(work.Count - 1, (int)(0.95 * work.Count)));
        m.FrameCpuMs = cpuFrames == 0 ? null : cpu / cpuFrames / 1000;
        m.DamagePct = damageFrames == 0 ? null : damagePct / damageFrames;
        m.Visited = visited / frames;
        // The rest exists only for immediate frames.
        int imm = frames - compFrames;
        if (imm == 0)
        {
            return;
        }
        m.DamageMs = damage / imm / 1000;
        m.PaintMs = paint / imm / 1000;
        m.WaitMs = wait / imm / 1000;
        m.EndDrawMs = endDraw / imm / 1000;
        m.PresentMs = present / imm / 1000;
        m.ReusedSubtrees = reused / imm;
        m.Commands = commands / imm;
        m.BlitFramesPct = 100.0 * blitFrames / imm;
        m.LayerHits = hits / imm;
        m.LayerRebuilds = rebuilds / imm;
    }

    // Medians across repeats, then each mode rated against the best mode of the scenario on the scenario's primary metric.
    static void Aggregate(LabResults results)
    {
        results.Cells.Clear();
        foreach (string scenarioId in results.ScenarioIds)
        {
            var scenario = GetScenario(scenarioId);
            var cells = new List<Cell>();
            foreach (string modeId in results.ModeIds)
            {
                var runs = results.Runs.Where(r => r.Scenario == scenarioId && r.Mode == modeId).ToList();
                var ok = runs.Where(r => r.Ok).ToList();
                var cell = new Cell
                {
                    Scenario = scenarioId,
                    Mode = modeId,
                    Runs = ok.Count,
                    Ok = ok.Count > 0,
                    Note = ok.Count == 0 ? runs.Select(r => r.Error).FirstOrDefault() : FallbackNote(modeId, ok[0].Actual),
                    Screenshot = runs.Select(r => r.Screenshot).FirstOrDefault(s => s is not null),
                };
                foreach (string name in Metrics.Names)
                {
                    var values = ok.Select(r => r.Metrics.Get(name)).Where(v => v is not null).Select(v => v!.Value).OrderBy(v => v).ToList();
                    cell.Median.Set(name, values.Count == 0 ? null : Math.Round(values[values.Count / 2], 2));
                }
                cells.Add(cell);
            }
            // Cells with a note (e.g. ran as normal WinUI) and ablation modes are shown but never ranked.
            var scored = cells.Where(c => c.Ok && c.Note is null && !GetMode(c.Mode).Ablation && c.Median.Get(scenario.Primary) is not null).ToList();
            if (scored.Count > 0)
            {
                double best = scenario.PrimaryBetter == Better.Lower
                    ? scored.Min(c => c.Median.Get(scenario.Primary)!.Value)
                    : scored.Max(c => c.Median.Get(scenario.Primary)!.Value);
                foreach (var c in scored)
                {
                    double v = c.Median.Get(scenario.Primary)!.Value;
                    c.Best = v == best;
                    c.Rating = Rate(scenario, v, best);
                }
                var memoryPick = scored.Where(c => c.Rating == "good" && c.Median.TotalMB is not null)
                    .OrderBy(c => c.Median.TotalMB!.Value).FirstOrDefault();
                if (memoryPick is not null)
                {
                    memoryPick.MemoryPick = true;
                }
            }
            results.Cells.AddRange(cells);
        }
    }

    static string Rate(Scenario scenario, double value, double best)
    {
        if (scenario.PrimaryBetter == Better.Higher)
        {
            // Percent on time: points behind the best mode.
            double behind = best - value;
            return behind <= 5 ? "good" : behind <= 20 ? "fair" : "poor";
        }
        double ratio = best <= 0 ? (value <= 0 ? 1 : 10) : value / best;
        return ratio <= 1.15 ? "good" : ratio <= 1.6 ? "fair" : "poor";
    }

    // A stock Microsoft.UI.Xaml.dll ignores the backend variable, so an immediate mode then measures plain WinUI.
    // The immediate renderer sets WINUI_IMMEDIATE_PRESENT_PATH ("composition" or "hwnd") when it creates its swap chain;
    // the fps header prints "lifted" when it never did (no device, unsupported content, or the DLL lacks the renderer).
    static string? FallbackNote(string modeId, string? actual)
    {
        if (modeId is "lifted" or "system" || actual is null)
        {
            return null;
        }
        if (actual.Contains("xaml immediate no", StringComparison.Ordinal))
        {
            return "not real: the loaded Microsoft.UI.Xaml.dll has no immediate renderer, so this ran as normal WinUI";
        }
        if (actual.Contains("present lifted", StringComparison.Ordinal))
        {
            return "not real: the immediate renderer never created its swap chain (fell back to normal WinUI)";
        }
        if (modeId.EndsWith("-hwnd", StringComparison.Ordinal) && !actual.Contains("present hwnd", StringComparison.Ordinal))
        {
            return "not real: HWND present was requested but the swap chain went through the compositor";
        }
        return null;
    }

    // ---- helpers ----

    static double? DwmPrivateMB()
    {
        try
        {
            int session = Process.GetCurrentProcess().SessionId;
            return Process.GetProcessesByName("dwm").Where(p => p.SessionId == session).Sum(p => p.PrivateMemorySize64) / (1024.0 * 1024);
        }
        catch (Exception)
        {
            return null;
        }
    }

    // DWM frees the previous run's surfaces slowly; give it up to 30 s to get back near the starting level.
    static async Task WaitForDwmAsync(double? baseline, IProgress<string> progress, CancellationToken token)
    {
        if (baseline is null)
        {
            return;
        }
        var deadline = DateTime.Now.AddSeconds(30);
        while (DwmPrivateMB() is { } now && now > baseline + 10 && DateTime.Now < deadline)
        {
            await Task.Delay(500, token);
        }
    }

    const string SwitcherKey = @"Software\Microsoft\WinUI\RenderingEngine\Switcher\ProcessOverrides";

    static (bool Set, object? Previous) SetSystemOverride(IProgress<string> progress, LabResults results)
    {
        string name = Path.GetFileName(Environment.ProcessPath!);
        try
        {
            using var key = Registry.LocalMachine.CreateSubKey(SwitcherKey, writable: true);
            object? previous = key.GetValue(name);
            key.SetValue(name, 1, RegistryValueKind.DWord);
            return (true, previous);
        }
        catch (Exception ex) when (ex is UnauthorizedAccessException or System.Security.SecurityException)
        {
            string note = "System compositor mode skipped: run elevated (admin) so HKLM\\" + SwitcherKey + "\\" + name + " can be set.";
            progress.Report(note);
            results.Notes.Add(note);
            return (false, null);
        }
    }

    static void RestoreSystemOverride(object? previous)
    {
        string name = Path.GetFileName(Environment.ProcessPath!);
        try
        {
            using var key = Registry.LocalMachine.OpenSubKey(SwitcherKey, writable: true);
            if (previous is null)
            {
                key?.DeleteValue(name, throwOnMissingValue: false);
            }
            else
            {
                key?.SetValue(name, previous, RegistryValueKind.DWord);
            }
        }
        catch (Exception ex)
        {
            Console.Error.WriteLine($"restoring {SwitcherKey}: {ex.Message}");
        }
    }

    static async Task ToPngAsync(string bmp, string png)
    {
        using var input = await Windows.Storage.Streams.FileRandomAccessStream.OpenAsync(bmp, Windows.Storage.FileAccessMode.Read);
        var decoder = await Windows.Graphics.Imaging.BitmapDecoder.CreateAsync(input);
        using var bitmap = await decoder.GetSoftwareBitmapAsync(Windows.Graphics.Imaging.BitmapPixelFormat.Bgra8, Windows.Graphics.Imaging.BitmapAlphaMode.Ignore);
        var folder = await Windows.Storage.StorageFolder.GetFolderFromPathAsync(Path.GetDirectoryName(png)!);
        var file = await folder.CreateFileAsync(Path.GetFileName(png), Windows.Storage.CreationCollisionOption.ReplaceExisting);
        using var output = await file.OpenAsync(Windows.Storage.FileAccessMode.ReadWrite);
        var encoder = await Windows.Graphics.Imaging.BitmapEncoder.CreateAsync(Windows.Graphics.Imaging.BitmapEncoder.PngEncoderId, output);
        encoder.SetSoftwareBitmap(bitmap);
        await encoder.FlushAsync();
    }

    public static LabResults Load(string resultsJson) =>
        JsonSerializer.Deserialize<LabResults>(File.ReadAllText(resultsJson)) ?? throw new InvalidDataException("empty results");

    // ---- presentation (shared by the HTML report and LabWindow) ----

    public sealed record MetricInfo(string Name, string Label, string Unit, Better Better, string Explain);

    public static readonly MetricInfo[] MetricInfos =
    [
        new(nameof(Metrics.OnTimePct), "Smooth frames", "%", Better.Higher, "Frames that made the next screen refresh (no skipped refresh). 100% = perfectly smooth."),
        new(nameof(Metrics.P95FrameMs), "Slow frame (p95)", "ms", Better.Lower, "95% of frames were faster than this. At 120 Hz a frame has 8.3 ms."),
        new(nameof(Metrics.Long50), "Hitches", "", Better.Lower, "Frames over 50 ms: a visible stutter."),
        new(nameof(Metrics.LatencyP50), "Response (typical)", "ms", Better.Lower, "Input to the frame that shows the response, median. Includes waiting for the next refresh."),
        new(nameof(Metrics.LatencyP95), "Response (slow)", "ms", Better.Lower, "Input to the frame that shows the response, 95th percentile."),
        new(nameof(Metrics.TotalCpu), "CPU (app + DWM)", "ms/s", Better.Lower, "CPU time per second used by the app and the desktop compositor. Lower = longer battery."),
        new(nameof(Metrics.AppCpu), "CPU app", "ms/s", Better.Lower, "CPU time per second used by the app process."),
        new(nameof(Metrics.DwmCpu), "CPU DWM", "ms/s", Better.Lower, "CPU time per second used by dwm.exe (noisy: other windows count too)."),
        new(nameof(Metrics.TotalMB), "Memory (app + DWM)", "MB", Better.Lower, "App private memory plus what dwm.exe grew by while the app ran (medians of 1 s samples)."),
        new(nameof(Metrics.PeakTotalMB), "Peak memory (app + DWM)", "MB", Better.Lower, "Highest app private + DWM growth seen in any 1 s sample."),
        new(nameof(Metrics.PrivateMB), "App private", "MB", Better.Lower, "Memory committed by the app alone (heap, CPU copies of bitmaps, driver allocations)."),
        new(nameof(Metrics.PeakPrivateMB), "App private peak", "MB", Better.Lower, "Highest app private memory sample."),
        new(nameof(Metrics.WorkingSetMB), "App working set", "MB", Better.Lower, "App memory currently in RAM, including shared DLL pages (what Task Manager calls memory)."),
        new(nameof(Metrics.DwmDeltaMB), "DWM growth", "MB", Better.Lower, "How much dwm.exe private memory grew while the app ran. System-composition modes move surfaces here. Noisy."),
        new(nameof(Metrics.GpuMB), "GPU memory", "MB", Better.Lower, "This process's GPU memory (dedicated + shared)."),
        new(nameof(Metrics.GpuLocalMB), "GPU dedicated", "MB", Better.Lower, "GPU memory in video RAM (on integrated GPUs, carved out of system RAM)."),
        new(nameof(Metrics.GpuSharedMB), "GPU shared", "MB", Better.Lower, "GPU memory in shared system RAM."),
        new(nameof(Metrics.StartupMs), "Startup", "ms", Better.Lower, "Process start to the first frame of the loaded page."),
        new(nameof(Metrics.Seconds), "Time to finish", "s", Better.Lower, "How long the scripted interaction took (navigation, resize)."),
        new(nameof(Metrics.FrozenMs), "Frozen while busy", "ms", Better.Lower, "Longest time the animation did not change on screen while the UI thread was blocked for 1 s. 1000 = fully frozen."),
        new(nameof(Metrics.BlockUpdates), "Updates while busy", "/s", Better.Higher, "Screen changes per second (probe polls every ~4 ms) while the UI thread was blocked."),
        new(nameof(Metrics.Fps), "UI frames/s", "", Better.Higher, "UI-thread ticks per second (CompositionTarget.Rendering callbacks) during the interaction. Not what reaches the screen."),
        new(nameof(Metrics.DisplayFps), "Displayed frames/s", "", Better.Higher, "Frames DWM actually put on screen per second (DwmGetCompositionTimingInfo, whole desktop). The real on-screen fps; PresentMon not needed."),
        new(nameof(Metrics.DisplaySmoothPct), "Displayed smooth", "%", Better.Higher, "Displayed frames that followed the previous one by one refresh (no refresh repeated an old frame)."),
        new(nameof(Metrics.DisplayP95Ms), "Displayed gap p95", "ms", Better.Lower, "95th percentile time between frames on screen (8.3 ms = every refresh at 120 Hz)."),
        new(nameof(Metrics.DisplaySkippedPct), "Refreshes without new frame", "%", Better.Lower, "Share of screen refreshes during the interaction where DWM had to show the previous frame again (dropped frames)."),
        new(nameof(Metrics.PaintedFps), "Painted frames/s", "", Better.Lower, "Frames per second that did rendering work: immediate modes count painted island frames (no change = no paint); lifted/system count frames with a render walk."),
        new(nameof(Metrics.TickMs), "Tick", "ms", Better.Lower, "Per painted frame: animations, timers and the app's CompositionTarget.Rendering callbacks."),
        new(nameof(Metrics.LayoutMs), "Layout", "ms", Better.Lower, "Per painted frame: Measure/Arrange (every UpdateLayout pass of the frame, Rendering callback excluded)."),
        new(nameof(Metrics.WalkMs), "Walk", "ms", Better.Lower, "Per painted frame: visiting the tree. Immediate: recording draw commands (subtree reuse shortens it). Lifted/system: HWWalk updating comp nodes and visuals."),
        new(nameof(Metrics.DamageMs), "Damage", "ms", Better.Lower, "Per painted frame: diffing commands against last frame, picking scroll blits and retained layers (waiting for the paint thread excluded)."),
        new(nameof(Metrics.PaintMs), "Paint", "ms", Better.Lower, "Per painted frame, on the UI thread: replaying commands into the back buffer, including EndDraw and Present; swap-chain wait excluded. With the paint thread this is only the hand-off (see Paint thread)."),
        new(nameof(Metrics.WaitMs), "Wait", "ms", Better.Lower, "Per painted frame: UI thread blocked on the swap chain's frame-latency waitable or on the paint thread finishing the previous frame."),
        new(nameof(Metrics.CommitMs), "Commit", "ms", Better.Lower, "Lifted/system only, per frame: SubmitPrimitiveCompositionCommands handing the frame to the compositor (DComp commit). The compositor's drawing happens on another thread and is not included."),
        new(nameof(Metrics.WorkerPaintMs), "Paint thread", "ms", Better.Lower, "Paint thread only: the worker's replay + EndDraw + Present per job, off the UI thread (swap-chain wait excluded)."),
        new(nameof(Metrics.EndDrawMs), "EndDraw", "ms", Better.Lower, "Part of paint: Direct2D flushing its batched work to the GPU."),
        new(nameof(Metrics.PresentMs), "Present", "ms", Better.Lower, "Part of paint: handing the frame to DWM (blocks when the swap chain is full)."),
        new(nameof(Metrics.FrameWorkMs), "UI frame work", "ms", Better.Lower, "Per painted frame: all UI-thread wall time from frame start to the end of paint (tick + layout + walk + damage + paint + wait, plus the short pre-walk step; mean). Lifted/system: frame start to the end of commit."),
        new(nameof(Metrics.FrameWorkP95Ms), "UI frame work p95", "ms", Better.Lower, "95th percentile of the above."),
        new(nameof(Metrics.FrameCpuMs), "UI frame CPU", "ms", Better.Lower, "UI-thread CPU (thread cycles) for the above; lower than wall time when the thread waited."),
        new(nameof(Metrics.DamagePct), "Damaged area", "%", Better.Lower, "Share of the window repainted per painted frame."),
        new(nameof(Metrics.Visited), "Elements visited", "", Better.Lower, "Per painted frame: elements the walk visited (reused subtrees are not visited)."),
        new(nameof(Metrics.ReusedSubtrees), "Subtrees reused", "", Better.Higher, "Per painted frame: unchanged subtrees whose commands were copied from last frame."),
        new(nameof(Metrics.Commands), "Draw commands", "", Better.Lower, "Per painted frame: commands in the display list."),
        new(nameof(Metrics.BlitFramesPct), "Frames with scroll blit", "%", Better.Higher, "Painted frames that moved scrolled pixels instead of repainting them."),
        new(nameof(Metrics.LayerHits), "Layer hits", "", Better.Higher, "Per painted frame: retained layers drawn from their cached bitmap."),
        new(nameof(Metrics.LayerRebuilds), "Layer rebuilds", "", Better.Lower, "Per painted frame: retained layers repainted into their bitmap (cost, not a win)."),
        new(nameof(Metrics.MemRendererMB), "Renderer memory", "MB", Better.Lower, "Immediate renderer estimate: swap chain + painter surfaces + glyph atlas + GPU buffers + caches + display list."),
        new(nameof(Metrics.MemSwapChainMB), "Swap chain", "MB", Better.Lower, "Swap chain buffers: width x height x 4 x buffer count."),
        new(nameof(Metrics.MemScratchMB), "Scratch", "MB", Better.Lower, "Staging and scroll-blit scratch textures (one window-sized copy each). Memory-lean drops them when idle."),
        new(nameof(Metrics.MemLayersMB), "Retained layers", "MB", Better.Lower, "Bitmaps holding retained layers."),
        new(nameof(Metrics.MemAtlasMB), "Glyph atlas", "MB", Better.Lower, "GPU text: 2048x2048 A8 atlas texture."),
        new(nameof(Metrics.MemGpuBufMB), "GPU buffers", "MB", Better.Lower, "GPU quads: instance buffer (GPU) + instance array (CPU)."),
        new(nameof(Metrics.MemCachesMB), "Painter caches", "MB", Better.Lower, "Images, shadows, geometries, brushes, text formats (estimates)."),
        new(nameof(Metrics.MemDisplayListMB), "Display list", "MB", Better.Lower, "This frame's commands and element records; last frame's list is kept for damage and reuse."),
    ];

    public static MetricInfo Info(string name) => MetricInfos.First(i => i.Name == name);

    public static string Format(double? value, string unit) => value is not { } v ? "-" :
        (Math.Abs(v) >= 100 ? v.ToString("0", CultureInfo.InvariantCulture) : v.ToString("0.#", CultureInfo.InvariantCulture)) + (unit.Length > 0 ? " " + unit : "");

    // One plain sentence per scenario: who wins, and how stock WinUI compares.
    public static string Verdict(LabResults results, Scenario scenario)
    {
        var cells = results.Cells.Where(c => c.Scenario == scenario.Id && c.Ok && c.Note is null && c.Median.Get(scenario.Primary) is not null).ToList();
        if (cells.Count == 0)
        {
            return "No comparable results.";
        }
        var info = Info(scenario.Primary);
        var best = cells.First(c => c.Best);
        string text = $"Best: {GetMode(best.Mode).Title} ({Format(best.Median.Get(scenario.Primary), info.Unit)} {info.Label.ToLowerInvariant()}).";
        if (best.Mode != "lifted" && cells.FirstOrDefault(c => c.Mode == "lifted") is { } stock)
        {
            text += $" Stock WinUI: {Format(stock.Median.Get(scenario.Primary), info.Unit)}.";
        }
        var close = cells.Where(c => !c.Best && c.Rating == "good").Select(c => GetMode(c.Mode).Title).ToList();
        if (close.Count > 0)
        {
            text += $" Close to best: {string.Join(", ", close)}.";
        }
        if (cells.FirstOrDefault(c => c.MemoryPick) is { } pick && pick != best && pick.Median.TotalMB is { } pm && best.Median.TotalMB is { } bm)
        {
            text += $" Memory-first: {GetMode(pick.Mode).Title} ({Format(bm - pm, "MB")} less).";
        }
        return text;
    }

    static readonly string[] MemoryColumns =
    [
        nameof(Metrics.TotalMB), nameof(Metrics.PeakTotalMB), nameof(Metrics.PrivateMB), nameof(Metrics.PeakPrivateMB),
        nameof(Metrics.WorkingSetMB), nameof(Metrics.DwmDeltaMB), nameof(Metrics.GpuMB), nameof(Metrics.GpuLocalMB), nameof(Metrics.GpuSharedMB),
    ];

    // Per scenario: stacked bar of app private + DWM growth (the memory the mode costs the system), GPU memory next to it
    // (not added: on integrated GPUs much of it is already counted in the app's private bytes), then every memory number.
    static void AppendMemory(StringBuilder sb, List<Cell> cells, Func<string?, string> H)
    {
        if (cells.Count == 0 || cells.All(c => c.Median.PrivateMB is null))
        {
            return;
        }
        double max = cells.Select(c => Math.Max((c.Median.PrivateMB ?? 0) + Math.Max(0, c.Median.DwmDeltaMB ?? 0), c.Median.GpuMB ?? 0)).Max();
        double scale = max <= 0 ? 0 : 360 / max;
        sb.Append("<div><b>Memory</b> <span class=key><span class=p></span>app private<span class=d></span>DWM growth<span class=g></span>GPU (separate bar)</span>");
        foreach (var c in cells)
        {
            int p = (int)(scale * (c.Median.PrivateMB ?? 0));
            int d = (int)(scale * Math.Max(0, c.Median.DwmDeltaMB ?? 0));
            int g = (int)(scale * (c.Median.GpuMB ?? 0));
            sb.Append($"<div class=bar><span class=n>{H(GetMode(c.Mode).Title)}</span><span class=stack><span class=p style=\"width:{p}px\"></span><span class=d style=\"width:{d}px\"></span></span>" +
                $"{H(Format(c.Median.TotalMB, "MB"))}</div>");
            sb.Append($"<div class=bar><span class=n></span><span class=stack><span class=g style=\"width:{g}px\"></span></span><span class=sub>GPU {H(Format(c.Median.GpuMB, "MB"))}</span></div>");
        }
        sb.Append("<table><tr><th class=l>Mode</th>");
        foreach (string name in MemoryColumns)
        {
            sb.Append($"<th title=\"{H(Info(name).Explain)}\">{H(Info(name).Label)}</th>");
        }
        sb.Append("</tr>");
        double best = cells.Where(c => c.Median.TotalMB is not null).Select(c => c.Median.TotalMB!.Value).DefaultIfEmpty(0).Min();
        foreach (var c in cells)
        {
            string rating = c.Median.TotalMB is { } t && best > 0 ? (t / best <= 1.15 ? "good" : t / best <= 1.6 ? "fair" : "poor") : "";
            sb.Append($"<tr><td class=l>{H(GetMode(c.Mode).Title)}</td>");
            foreach (string name in MemoryColumns)
            {
                sb.Append($"<td class=\"{(name == nameof(Metrics.TotalMB) ? rating : "")}\">{H(Format(c.Median.Get(name), "MB"))}</td>");
            }
            sb.Append("</tr>");
        }
        sb.Append("</table></div>");
    }

    // Across scenarios: memory (app + DWM) and GPU per mode, so memory cost is visible at a glance next to the speed matrix.
    static void AppendMemorySummary(StringBuilder sb, LabResults results, Func<string?, string> H)
    {
        if (!results.Cells.Any(c => c.Ok && c.Median.TotalMB is not null))
        {
            return;
        }
        sb.Append("<h2>Memory summary</h2><div class=sub>Median app private + DWM growth per scenario (MB); GPU memory in parentheses. Colors compare modes within a scenario.</div>");
        sb.Append("<table><tr><th class=l>Scenario</th>");
        foreach (string modeId in results.ModeIds)
        {
            sb.Append($"<th>{H(GetMode(modeId).Title)}</th>");
        }
        sb.Append("</tr>");
        foreach (string scenarioId in results.ScenarioIds)
        {
            var row = results.ModeIds.Select(m => results.Cells.FirstOrDefault(c => c.Scenario == scenarioId && c.Mode == m)).ToList();
            double best = row.Where(c => c?.Ok == true && c.Median.TotalMB is not null).Select(c => c!.Median.TotalMB!.Value).DefaultIfEmpty(0).Min();
            sb.Append($"<tr><td class=l><a href=\"#{scenarioId}\">{H(GetScenario(scenarioId).Title)}</a></td>");
            foreach (var c in row)
            {
                if (c is null || !c.Ok || c.Median.TotalMB is not { } t)
                {
                    sb.Append("<td class=na>n/a</td>");
                    continue;
                }
                string rating = best > 0 ? (t / best <= 1.15 ? "good" : t / best <= 1.6 ? "fair" : "poor") : "";
                sb.Append($"<td class=\"{rating}{(t == best ? " best" : "")}\">{t:0} <span class=sub>({c.Median.GpuMB:0})</span></td>");
            }
            sb.Append("</tr>");
        }
        sb.Append("</table>");
    }

    // For memory-critical devices: per scenario, the fastest mode next to the lowest-memory mode that is still rated
    // "good" (close to the fastest), with the memory saved and the speed given up.
    static void AppendMemoryFirst(StringBuilder sb, LabResults results, Func<string?, string> H)
    {
        if (!results.Cells.Any(c => c.MemoryPick))
        {
            return;
        }
        sb.Append("<h2>Memory-first pick</h2><div class=sub>For memory-critical devices: the mode with the lowest memory (app + DWM) " +
            "among the modes close to the fastest (green in the summary: within 15%, or 5 points of smooth frames). " +
            "\"Gives up\" is how much worse its main metric is than the fastest mode's.</div>");
        sb.Append("<table><tr><th class=l>Scenario</th><th class=l>Fastest</th><th>Its memory</th><th class=l>Memory-first pick</th>" +
            "<th>Its memory</th><th>Saves</th><th>Gives up</th></tr>");
        foreach (string scenarioId in results.ScenarioIds)
        {
            var scenario = GetScenario(scenarioId);
            var info = Info(scenario.Primary);
            var row = results.Cells.Where(c => c.Scenario == scenarioId).ToList();
            var best = row.FirstOrDefault(c => c.Best);
            var pick = row.FirstOrDefault(c => c.MemoryPick);
            if (best is null || pick is null)
            {
                continue;
            }
            double? saved = best.Median.TotalMB - pick.Median.TotalMB;
            double bv = best.Median.Get(scenario.Primary) ?? 0, pv = pick.Median.Get(scenario.Primary) ?? 0;
            string cost = pick == best ? "nothing" :
                info.Better == Better.Higher ? $"{Format(bv - pv, info.Unit)} {info.Label.ToLowerInvariant()}" :
                $"{Format(pv - bv, info.Unit)} {info.Label.ToLowerInvariant()}{(bv > 0 ? $" (+{(pv / bv - 1) * 100:0}%)" : "")}";
            sb.Append($"<tr><td class=l><a href=\"#{scenarioId}\">{H(scenario.Title)}</a></td>" +
                $"<td class=l>{H(GetMode(best.Mode).Title)} ({H(Format(bv, info.Unit))})</td><td>{H(Format(best.Median.TotalMB, "MB"))}</td>" +
                $"<td class=\"l good\">{H(GetMode(pick.Mode).Title)} ({H(Format(pv, info.Unit))})</td><td>{H(Format(pick.Median.TotalMB, "MB"))}</td>" +
                $"<td>{(pick == best ? "-" : H(Format(saved, "MB")))}</td><td>{H(cost)}</td></tr>");
        }
        sb.Append("</table>");
        var counts = results.Cells.Where(c => c.MemoryPick).GroupBy(c => c.Mode).OrderByDescending(g => g.Count())
            .Select(g => $"{GetMode(g.Key).Title} ({g.Count()})");
        sb.Append($"<div class=sub>Picked most often: {H(string.Join(", ", counts))}.</div>");
    }

    // Per scenario: where a frame's UI-thread time goes (immediate and, from "# composition" lines, lifted/system) and what the immediate renderer's memory is.
    static void AppendPhases(StringBuilder sb, List<Cell> cells, Func<string?, string> H)
    {
        var timed = cells.Where(c => c.Median.FrameWorkMs is not null).ToList();
        if (timed.Count == 0)
        {
            return;
        }
        string[] phases = [nameof(Metrics.TickMs), nameof(Metrics.LayoutMs), nameof(Metrics.WalkMs), nameof(Metrics.DamageMs), nameof(Metrics.PaintMs), nameof(Metrics.WaitMs), nameof(Metrics.CommitMs)];
        double max = timed.Max(c => phases.Sum(p => c.Median.Get(p) ?? 0));
        double scale = max <= 0 ? 0 : 360 / max;
        sb.Append("<div><b>Where a painted frame's time goes</b> <span class=sub>(mean UI-thread ms per painted frame; lifted/system: per frame with a render walk, compositor-thread drawing not included)</span> <span class=key>");
        for (int i = 0; i < phases.Length; i++)
        {
            sb.Append($"<span class=ph{i}></span>{H(Info(phases[i]).Label)}");
        }
        sb.Append("</span>");
        foreach (var c in timed)
        {
            sb.Append($"<div class=bar><span class=n>{H(GetMode(c.Mode).Title)}</span><span class=stack>");
            for (int i = 0; i < phases.Length; i++)
            {
                sb.Append($"<span class=ph{i} style=\"width:{(int)(scale * (c.Median.Get(phases[i]) ?? 0))}px\" title=\"{H(Info(phases[i]).Label)} {H(Format(c.Median.Get(phases[i]), "ms"))}\"></span>");
            }
            sb.Append($"</span>{H(Format(c.Median.FrameWorkMs, "ms"))} <span class=sub>p95 {H(Format(c.Median.FrameWorkP95Ms, "ms"))}, " +
                $"{H(Format(c.Median.PaintedFps, ""))} painted/s, damage {H(Format(c.Median.DamagePct, "%"))}</span></div>");
        }
        string[] columns = [nameof(Metrics.PaintedFps), .. phases, nameof(Metrics.EndDrawMs), nameof(Metrics.PresentMs), nameof(Metrics.WorkerPaintMs), nameof(Metrics.FrameWorkMs),
            nameof(Metrics.FrameWorkP95Ms), nameof(Metrics.FrameCpuMs), nameof(Metrics.DamagePct), nameof(Metrics.Visited), nameof(Metrics.ReusedSubtrees),
            nameof(Metrics.Commands), nameof(Metrics.BlitFramesPct), nameof(Metrics.LayerHits), nameof(Metrics.LayerRebuilds)];
        AppendTable(sb, timed, columns, H);

        var withMem = cells.Where(c => c.Median.MemRendererMB is not null).ToList();
        if (withMem.Count > 0)
        {
            sb.Append("<div class=sub>Renderer memory (estimates from the renderer's own accounting; GPU allocations are also in \"GPU memory\" above):</div>");
            AppendTable(sb, withMem, [nameof(Metrics.MemRendererMB), nameof(Metrics.MemSwapChainMB), nameof(Metrics.MemScratchMB), nameof(Metrics.MemLayersMB),
                nameof(Metrics.MemAtlasMB), nameof(Metrics.MemGpuBufMB), nameof(Metrics.MemCachesMB), nameof(Metrics.MemDisplayListMB)], H);
        }
        sb.Append("</div>");
    }

    static void AppendTable(StringBuilder sb, List<Cell> cells, string[] columns, Func<string?, string> H)
    {
        sb.Append("<table><tr><th class=l>Mode</th>");
        foreach (string name in columns)
        {
            sb.Append($"<th title=\"{H(Info(name).Explain)}\">{H(Info(name).Label)}</th>");
        }
        sb.Append("</tr>");
        foreach (var c in cells)
        {
            sb.Append($"<tr><td class=l>{H(GetMode(c.Mode).Title)}</td>");
            foreach (string name in columns)
            {
                sb.Append($"<td>{H(Format(c.Median.Get(name), Info(name).Unit))}</td>");
            }
            sb.Append("</tr>");
        }
        sb.Append("</table>");
    }

    // Each optimization = the same renderer with and without it. Shows the change it brings per scenario: main metric,
    // CPU, UI-thread frame work, and memory (app + DWM, GPU, renderer estimate).
    static void AppendOptimizations(StringBuilder sb, LabResults results, Func<string?, string> H)
    {
        Cell? Find(string scenario, string mode) => results.Cells.FirstOrDefault(c => c.Scenario == scenario && c.Mode == mode && c.Ok && c.Note is null);
        var rows = new List<(Optimization O, Scenario S, Cell With, Cell Without)>();
        foreach (var o in Optimizations)
        {
            foreach (string scenarioId in results.ScenarioIds)
            {
                if (Find(scenarioId, o.With) is { } with && Find(scenarioId, o.Without) is { } without)
                {
                    rows.Add((o, GetScenario(scenarioId), with, without));
                }
            }
        }
        if (rows.Count == 0)
        {
            return;
        }
        sb.Append("<h2>What each optimization brings</h2><div class=sub>Each row compares the same renderer without -> with one optimization " +
            "(run with <code>-Modes ablation</code> to get every pair). Green = the optimization helps by more than noise (5% or 2 points), " +
            "red = it hurts. Memory: + means the optimization costs memory. One run is noisy; use -Repeat 3.</div>");
        sb.Append("<table><tr><th class=l>Optimization</th><th class=l>Scenario</th><th>Main metric</th><th>Displayed fps</th><th>CPU app (ms/s)</th>" +
            "<th>UI frame work (ms)</th><th>Paint (ms)</th><th>Walk (ms)</th><th>Damaged area</th><th>Memory app+DWM</th><th>GPU memory</th><th>Renderer memory</th></tr>");
        string Cmp(double? without, double? with, string unit, Better better, bool points = false)
        {
            if (without is not { } a || with is not { } b)
            {
                return "<td class=na>-</td>";
            }
            double change = points ? b - a : a == 0 ? 0 : (b - a) / Math.Abs(a) * 100;
            bool helps = better == Better.Lower ? change < (points ? -2 : -5) : change > (points ? 2 : 5);
            bool hurts = better == Better.Lower ? change > (points ? 2 : 5) : change < (points ? -2 : -5);
            string delta = points ? $"{change:+0.#;-0.#;0} pts" : $"{change:+0;-0;0}%";
            return $"<td class=\"{(helps ? "good" : hurts ? "poor" : "")}\">{H(Format(a, unit))} &rarr; {H(Format(b, unit))} <span class=sub>({delta})</span></td>";
        }
        string Mem(double? without, double? with)
        {
            if (without is not { } a || with is not { } b)
            {
                return "<td class=na>-</td>";
            }
            double d = b - a;
            return $"<td class=\"{(d > 2 ? "poor" : d < -2 ? "good" : "")}\">{d:+0.#;-0.#;0} MB</td>";
        }
        string? last = null;
        foreach (var (o, s, with, without) in rows)
        {
            var info = Info(s.Primary);
            sb.Append($"<tr><td class=l title=\"{H(o.Explain)}\">{(o.Name == last ? "" : $"<b>{H(o.Name)}</b><br><span class=sub>{H(GetMode(o.Without).Title)} &rarr; {H(GetMode(o.With).Title)}</span>")}</td>" +
                $"<td class=l><a href=\"#{s.Id}\">{H(s.Title)}</a></td>");
            sb.Append(Cmp(without.Median.Get(s.Primary), with.Median.Get(s.Primary), info.Unit, info.Better, info.Unit == "%"));
            sb.Append(Cmp(without.Median.DisplayFps, with.Median.DisplayFps, "", Better.Higher));
            sb.Append(Cmp(without.Median.AppCpu, with.Median.AppCpu, "", Better.Lower));
            sb.Append(Cmp(without.Median.FrameWorkMs, with.Median.FrameWorkMs, "", Better.Lower));
            sb.Append(Cmp(without.Median.PaintMs, with.Median.PaintMs, "", Better.Lower));
            sb.Append(Cmp(without.Median.WalkMs, with.Median.WalkMs, "", Better.Lower));
            sb.Append(Cmp(without.Median.DamagePct, with.Median.DamagePct, "%", Better.Lower, points: true));
            sb.Append(Mem(without.Median.TotalMB, with.Median.TotalMB));
            sb.Append(Mem(without.Median.GpuMB, with.Median.GpuMB));
            sb.Append(Mem(without.Median.MemRendererMB, with.Median.MemRendererMB));
            sb.Append("</tr>");
            last = o.Name;
        }
        sb.Append("</table>");
        sb.Append("<div class=sub>Not measurable here: the shader cache (always on; it shortens the first GPU-quads frame, see Startup) and " +
            "no per-element textures (a property of immediate rendering itself: compare any immediate mode's memory with Stock WinUI).</div>");
    }

    static string Report(LabResults results)
    {
        var sb = new StringBuilder();
        string H(string? s) => WebUtility.HtmlEncode(s ?? "");
        sb.Append("""
            <!DOCTYPE html><html><head><meta charset="utf-8"><title>WinUI Mode Lab</title><style>
            body{font-family:Segoe UI,system-ui,sans-serif;margin:24px;color:#1b1b1b;background:#fafafa}
            h1{margin:0 0 4px}h2{margin-top:36px;border-bottom:1px solid #ddd;padding-bottom:4px}
            .sub{color:#666}.q{color:#444;font-style:italic}.verdict{font-weight:600;margin:8px 0}
            table{border-collapse:collapse;margin:8px 0;background:#fff}th,td{border:1px solid #ddd;padding:6px 10px;text-align:right}
            th{background:#f0f0f0}td.l,th.l{text-align:left}
            .good{background:#d9f2dc}.fair{background:#fff2cc}.poor{background:#f8d7d7}.na{color:#999}
            .best{font-weight:700}.best::after{content:" \2605"}
            .bar{display:flex;align-items:center;gap:8px;margin:2px 0}.bar .n{width:220px}.bar .b{height:14px;background:#4a7bd0;border-radius:3px}
            .shots{display:flex;flex-wrap:wrap;gap:12px}.shots figure{margin:0;width:300px}.shots img{width:300px;border:1px solid #ccc}
            .shots figcaption{font-size:12px;color:#444}.note{color:#a15c00}details{margin:8px 0}
            .stack{display:flex;height:14px}.stack .p{background:#4a7bd0}.stack .d{background:#d08a4a}.stack .g{background:#7bb36b}
            .key span{display:inline-block;width:10px;height:10px;margin:0 4px 0 12px}
            .ph0{background:#9aa5b1}.ph1{background:#c9a227}.ph2{background:#4a7bd0}.ph3{background:#8e5bd0}.ph4{background:#d0584a}.ph5{background:repeating-linear-gradient(45deg,#555 0 3px,#333 3px 6px)}.ph6{background:#3aa676}
            </style></head><body>
            """);
        sb.Append($"<h1>WinUI Mode Lab</h1><div class=sub>{H(results.Created)} &middot; {H(results.Machine)} &middot; {results.InteractionSeconds:0} s per run</div>");
        foreach (var note in results.Notes)
        {
            sb.Append($"<p class=note>{H(note)}</p>");
        }
        sb.Append("""
            <details><summary>How to read this</summary><ul>
            <li>Each scenario is a user experience. Every mode runs it in a fresh process; the colored number is the metric that matters most for it.</li>
            <li><span class=good>&nbsp;green&nbsp;</span> close to the best mode, <span class=fair>&nbsp;yellow&nbsp;</span> noticeably worse,
                <span class=poor>&nbsp;red&nbsp;</span> much worse. &#9733; = best.</li>
            <li>Response time includes waiting for the next screen refresh, the same for every mode.</li>
            <li>CPU includes dwm.exe, because composition modes move work there. Lower CPU = longer battery.</li>
            <li>Check the screenshots: a fast mode that draws wrong pixels is not a win.</li>
            </ul></details>
            """);

        // Summary matrix.
        sb.Append("<h2>Summary</h2><table><tr><th class=l>Scenario</th><th class=l>Measured by</th>");
        foreach (string modeId in results.ModeIds)
        {
            sb.Append($"<th title=\"{H(GetMode(modeId).Explain)}\">{H(GetMode(modeId).Title)}</th>");
        }
        sb.Append("</tr>");
        foreach (string scenarioId in results.ScenarioIds)
        {
            var scenario = GetScenario(scenarioId);
            var info = Info(scenario.Primary);
            sb.Append($"<tr><td class=l><a href=\"#{scenario.Id}\">{H(scenario.Title)}</a></td><td class=l>{H(info.Label)} ({(info.Better == Better.Lower ? "lower" : "higher")} is better)</td>");
            foreach (string modeId in results.ModeIds)
            {
                var cell = results.Cells.FirstOrDefault(c => c.Scenario == scenarioId && c.Mode == modeId);
                if (cell is null || !cell.Ok)
                {
                    sb.Append($"<td class=na title=\"{H(cell?.Note)}\">n/a</td>");
                    continue;
                }
                sb.Append($"<td class=\"{cell.Rating}{(cell.Best ? " best" : "")}\" title=\"{H(cell.Note)}\">{H(Format(cell.Median.Get(scenario.Primary), info.Unit))}{(cell.Note is null ? "" : " !")}</td>");
            }
            sb.Append("</tr>");
        }
        sb.Append("</table>");

        AppendMemorySummary(sb, results, H);
        AppendMemoryFirst(sb, results, H);
        AppendOptimizations(sb, results, H);

        // Per scenario.
        foreach (string scenarioId in results.ScenarioIds)
        {
            var scenario = GetScenario(scenarioId);
            var cells = results.ModeIds.Select(m => results.Cells.FirstOrDefault(c => c.Scenario == scenarioId && c.Mode == m)).ToList();
            sb.Append($"<h2 id=\"{scenario.Id}\">{H(scenario.Title)}</h2><div class=q>{H(scenario.Question)}</div><div class=sub>{H(scenario.Explain)}</div>");
            sb.Append($"<div class=verdict>{H(Verdict(results, scenario))}</div>");

            foreach (string metric in new[] { scenario.Primary, nameof(Metrics.TotalCpu) }.Distinct())
            {
                var info = Info(metric);
                double max = cells.Where(c => c?.Ok == true).Select(c => c!.Median.Get(metric) ?? 0).DefaultIfEmpty(0).Max();
                sb.Append($"<div><b>{H(info.Label)}</b> <span class=sub>{H(info.Explain)}</span>");
                foreach (var cell in cells.Where(c => c?.Ok == true))
                {
                    double v = cell!.Median.Get(metric) ?? 0;
                    int width = max <= 0 ? 0 : (int)(360 * v / max);
                    sb.Append($"<div class=bar><span class=n>{H(GetMode(cell.Mode).Title)}</span><span class=b style=\"width:{width}px\"></span>{H(Format(cell.Median.Get(metric), info.Unit))}</div>");
                }
                sb.Append("</div>");
            }

            AppendMemory(sb, cells.Where(c => c?.Ok == true).Select(c => c!).ToList(), H);
            AppendPhases(sb, cells.Where(c => c?.Ok == true).Select(c => c!).ToList(), H);

            var shown = MetricInfos.Where(i => cells.Any(c => c?.Ok == true && c.Median.Get(i.Name) is not null)).ToList();
            sb.Append("<details><summary>All numbers</summary><table><tr><th class=l>Mode</th>");
            foreach (var info in shown)
            {
                sb.Append($"<th title=\"{H(info.Explain)}\">{H(info.Label)}</th>");
            }
            sb.Append("<th class=l>Note</th></tr>");
            foreach (var cell in cells.Where(c => c is not null))
            {
                sb.Append($"<tr><td class=l>{H(GetMode(cell!.Mode).Title)}</td>");
                foreach (var info in shown)
                {
                    sb.Append($"<td>{H(cell.Ok ? Format(cell.Median.Get(info.Name), info.Unit) : "")}</td>");
                }
                sb.Append($"<td class=l>{H(cell.Note)}</td></tr>");
            }
            sb.Append("</table></details>");

            if (cells.Any(c => c?.Screenshot is not null))
            {
                sb.Append("<details open><summary>Screenshots (check every mode draws the same thing)</summary><div class=shots>");
                foreach (var cell in cells.Where(c => c?.Screenshot is not null))
                {
                    string src = cell!.Screenshot!.Replace('\\', '/');
                    sb.Append($"<figure><a href=\"{H(src)}\"><img src=\"{H(src)}\" loading=lazy></a><figcaption>{H(GetMode(cell.Mode).Title)}</figcaption></figure>");
                }
                sb.Append("</div></details>");
            }
        }

        sb.Append("<h2>Modes</h2><table><tr><th class=l>Mode</th><th class=l>What it is</th></tr>");
        foreach (string modeId in results.ModeIds)
        {
            sb.Append($"<tr><td class=l>{H(GetMode(modeId).Title)}</td><td class=l>{H(GetMode(modeId).Explain)}</td></tr>");
        }
        sb.Append("</table></body></html>");
        return sb.ToString();
    }
}
