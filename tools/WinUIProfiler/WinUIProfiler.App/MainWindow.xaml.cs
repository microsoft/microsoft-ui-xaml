using System.Collections.ObjectModel;
using System.ComponentModel;
using System.Diagnostics;
using System.Globalization;
using System.Text.Json;
using Microsoft.UI.Windowing;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Windows.Graphics;
using WinUIProfiler.App.Services;
using WinUIProfiler.App.ViewModels;
using WinUIProfiler.App.Views;
using WinUIProfiler.Contracts;
using WinUIProfiler.Engine.Ingestion;
using WinUIProfiler.Engine.Metrics;
using WinUIProfiler.Engine.Snapshots;
using WinUIProfiler.Engine.Symbols;
using WinUIProfiler.Engine.Target;
using WinUITools.Telemetry;

namespace WinUIProfiler.App;

public sealed partial class MainWindow : Window
{
    private const int TraceModeIndex = 3;
    private static readonly TimeSpan TraceScanDelay = TimeSpan.FromMilliseconds(400);
    private readonly LiveSessionViewModel model = new();
    private readonly SessionSource session = new();
    private readonly MetricHistoryViewModel metricViewer = new();
    private readonly Microsoft.Windows.ApplicationModel.Resources.ResourceLoader strings = new();
    private MetricHistory? renderedHistory;
    private long renderedSamples = -1;
    private int refreshQueued;
    private TargetCandidate? selectedTarget;
    private long connectionGeneration;
    private volatile bool closing;
    private bool closeAllowed;
    private bool refreshing;
    private bool? settingsFoldedFor;
    private object? selectedWorkspaceTab;
    private bool initialSnapshotPending;
    private CancellationTokenSource? snapshotOperation;
    // The trace named in the target box, once its processes are listed; the list's items are traceProcesses.
    private CancellationTokenSource? traceScan;
    private string? scannedTrace;
    private IReadOnlyList<TraceProcess> traceProcesses = [];
    // Whether the last refresh showed the end of a trace reading, which is announced once.
    private bool traceEndShown;
    private SavedTreeSnapshot? snapshot;
    // The app named on the command line; its private WinUI DLLs are used while it is still the selected target.
    private ProfilerCommandLine commandLine = ProfilerCommandLine.Empty;
    private readonly Dictionary<Guid, SnapshotViewerWindow> snapshotWindows = [];
    private readonly Dictionary<(Guid Before, Guid After), SnapshotDiffWindow> snapshotDiffWindows = [];
    // The tabs the user has opened, and the usage sessions of the connection or trace reading and of an opened file.
    private readonly HashSet<string> viewsOpened = [];
    private UsageSession? recordingUsage;
    private UsageSession? fileUsage;
    public ObservableCollection<SnapshotHistoryEntry> Snapshots { get; } = [];
    public MainWindow()
    {
        InitializeComponent();
        Bindings.Initialize();
        Title = Text("AppTitle");
        AppWindow.Resize(new SizeInt32(1280, 1050));
        Root.Loaded += SizeToDisplay;
        SetNames();
        ApplyMode();
        model.PropertyChanged += Model_PropertyChanged;
        AppWindow.Closing += AppWindow_Closing;
        FramesPanel.Owner = AppWindow.Id;
        ObjectsPanel.Owner = AppWindow.Id;
        CpuPanel.Owner = AppWindow.Id;
        FramesPanel.Source = session;
        DllsPanel.SetSource(session);
        AnimationsPanel.SetSource(session);
        ObjectsPanel.Source = session;
        LaunchPanel.Source = session;
        CpuPanel.Source = session;
        session.Opened += Session_Opened;
        metricViewer.Changed += (_, _) => ShowMetricCharts();
        metricViewer.SetSource(session, () => model.History, Stopwatch.Frequency);
        if (UsageTelemetry.TakeNotice() is { } notice)
        {
            TelemetryNotice.Message = notice;
            TelemetryNotice.IsOpen = true;
        }
        LatencyPanel.Source = session;
        selectedWorkspaceTab = Tabs.SelectedItem;
        Tabs.SelectionChanged += (_, args) =>
        {
            if (ReferenceEquals(selectedWorkspaceTab, Tabs.SelectedItem)) return;
            selectedWorkspaceTab = Tabs.SelectedItem;
            FocusAnalysis.IsChecked = ReferenceEquals(Tabs.SelectedItem, LatencyTab) && model.Recording is not null;
        };
        FramesPanel.ObjectRequested += (_, mention) =>
        {
            Tabs.SelectedItem = ObjectsTab;
            ObjectsPanel.ShowObject(mention.ObjectId);
        };
        UpdateTargetSummary();
        Refresh();
    }

    private Visibility UnfocusedVisibility(bool? value) => value == true ? Visibility.Collapsed : Visibility.Visible;

    // Resize takes physical pixels, so at the display's scaling the window is 1280 x 1050, within the work area.
    private void SizeToDisplay(object sender, RoutedEventArgs args)
    {
        Root.Loaded -= SizeToDisplay;
        var scale = Root.XamlRoot.RasterizationScale;
        var area = DisplayArea.GetFromWindowId(AppWindow.Id, DisplayAreaFallback.Nearest).WorkArea;
        var width = Math.Min((int)(1280 * scale), area.Width);
        var height = Math.Min((int)(1050 * scale), area.Height);
        var position = AppWindow.Position;
        AppWindow.MoveAndResize(new RectInt32(Math.Clamp(position.X, area.X, area.X + area.Width - width),
            Math.Clamp(position.Y, area.Y, area.Y + area.Height - height), width, height));
    }

    // Fills in the target settings from the command line when the window is shown, and connects if it asks to.
    public void ApplyCommandLine(ProfilerCommandLine value)
    {
        ArgumentNullException.ThrowIfNull(value);
        if (value.SymbolPath is { } symbolPath)
        {
            SymbolPathText.Text = symbolPath;
        }

        if (value.Kind is not { } kind)
        {
            return;
        }

        Root.Loaded += Apply;

        async void Apply(object sender, RoutedEventArgs args)
        {
            Root.Loaded -= Apply;
            // Changing the mode clears the target, so the target is set after it.
            Mode.SelectedIndex = kind == TargetLaunchKind.Packaged ? 1 : 0;
            commandLine = value;
            TargetText.Text = value.Target;
            ArgumentsText.Text = value.Arguments;
            UpdateTargetSummary();
            Refresh();
            if (value.Connect)
            {
                await ConnectAsync(value.TrustLocalBinaries);
            }
        }
    }

    public void ReportError(Exception error) => model.ReportError(error);

    // The command line's private WinUI DLLs, while its app is the selected target.
    private PrivateRuntimeLaunch? PrivateRuntime => !TraceMode && commandLine.Kind == Kind &&
        string.Equals(commandLine.Target, TargetText.Text.Trim(), StringComparison.OrdinalIgnoreCase)
            ? commandLine.GetPrivateRuntime(Path.Combine(AppContext.BaseDirectory, "NativeLauncher")) : null;

    // Call stacks must be recorded from the app's first allocation, and the private-DLL launcher can't start that recording.
    private string? NoHeapStacksReason => Kind == TargetLaunchKind.Packaged ? Text("HeapStacksPackaged")
        : Kind == TargetLaunchKind.Attach ? Text("HeapStacksAttach")
        : PrivateRuntime is not null ? Text("HeapStacksPrivate") : null;

    private void UpdateHeapStacks()
    {
        var reason = NoHeapStacksReason;
        if (reason is not null)
        {
            HeapStacks.IsChecked = false;
        }

        HeapStacks.IsEnabled = reason is null && model.CanConnect && !initialSnapshotPending && snapshotOperation is null;
        HeapStacksNote.Text = reason ?? Text("HeapStacksCost");
        AutomationProperties.SetHelpText(HeapStacks, HeapStacksNote.Text);
    }

    private async void AppWindow_Closing(Microsoft.UI.Windowing.AppWindow sender, Microsoft.UI.Windowing.AppWindowClosingEventArgs args)
    {
        if (closeAllowed)
        {
            return;
        }

        args.Cancel = true;
        if (closing)
        {
            return;
        }

        closing = true;
        snapshotOperation?.Cancel();
        traceScan?.Cancel();
        await LatencyPanel.StopAsync();
        connectionGeneration++;
        model.PropertyChanged -= Model_PropertyChanged;
        foreach (var viewer in snapshotWindows.Values.ToArray()) viewer.Close();
        foreach (var viewer in snapshotDiffWindows.Values.ToArray()) viewer.Close();
        await model.CancelSymbolsAsync();
        await model.DisconnectAsync();
        // A SessionEnded event waits for its SessionStarted, which may still be naming the target. Queuing and sending
        // the last events takes at most 2 seconds.
        var sent = Task.WhenAll(EndRecordingUsage(force: true), EndFileUsage())
            .ContinueWith(_ => UsageTelemetry.FlushAsync(TimeSpan.FromSeconds(2)), TaskScheduler.Default).Unwrap();
        await Task.WhenAny(sent, Task.Delay(TimeSpan.FromSeconds(2)));
        closeAllowed = true;
        Close();
    }

    private string Text(string key) => strings.GetString(key);
    private string Format(string key, params object?[] values) => string.Format(CultureInfo.CurrentCulture, Text(key), values);

    // Status lines stay on one line; the tooltip holds the full details.
    private static void SetLine(TextBlock line, string text, string? details)
    {
        if (line.Text != text)
        {
            line.Text = text;
        }

        if (!Equals(ToolTipService.GetToolTip(line), details))
        {
            ToolTipService.SetToolTip(line, details);
        }
    }

    // The session's CPU samples and how many of their functions the symbol path named. Sampling errors and trace notes
    // come from the engine as whole sentences, so they're shown as they are.
    private (string Text, string? Details) CpuLine()
    {
        if (model.CpuSampling is not { } sampling)
        {
            return (model.CpuSamplingError ?? string.Empty, null);
        }

        if (sampling.Samples == 0)
        {
            return ((sampling.Note ?? model.CpuSamplingError) ?? Text("CpuNoSamples"), null);
        }

        string text;
        var details = Text("CpuSamplesDetails");
        if (model.Symbolizing && model.SymbolsFrom is { } from)
        {
            text = Format("SymbolsPending", sampling.Samples, from);
        }
        else if (model.SymbolsError is { } error)
        {
            text = Format("SymbolsFailed", sampling.Samples, error);
        }
        else if (model.Symbols is { } symbols)
        {
            text = Format("SymbolsFormat", sampling.Samples, symbols.Resolved + symbols.Skipped, symbols.Modules, symbols.Named,
                symbols.Addresses);
            details = Format("SymbolsDetailsFormat", symbols.SymbolPath, symbols.NotFound, symbols.NoIdentity, symbols.Portable,
                symbols.Failed) + "\n" + details;
        }
        else
        {
            text = Format("CpuSamplesFormat", sampling.Samples);
        }

        return (text, sampling.Note is { } note ? details + "\n" + note : details);
    }

    // Checks the symbol path's form before the session starts, so a typo fails now instead of after the recording.
    private string? ReadSymbolPath()
    {
        var text = SymbolPathText.Text.Trim();
        if (text.Length == 0)
        {
            return null;
        }

        _ = SymbolPaths.Normalize(text);
        return text;
    }
    // Not used in trace mode.
    private TargetLaunchKind Kind => Mode.SelectedIndex switch
    {
        0 => TargetLaunchKind.Unpackaged,
        1 => TargetLaunchKind.Packaged,
        _ => TargetLaunchKind.Attach
    };

    // In trace mode the target box holds a recorded trace's path, and the process to read is chosen from its list.
    private bool TraceMode => Mode.SelectedIndex == TraceModeIndex;

    private static string SessionsDirectory =>
        Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "WinUIProfiler", "Sessions");

    private TraceProcess? SelectedTraceProcess
    {
        get
        {
            var index = TraceProcessList.SelectedIndex;
            return scannedTrace is not null && index >= 0 && index < traceProcesses.Count ? traceProcesses[index] : null;
        }
    }

    private void SetNames()
    {
        foreach (var pair in new (DependencyObject Element, string Key)[]
        {
            (Mode, "ModeAutomation"),
            (ArgumentsText, "ArgumentsAutomation"),
            (WorkingDirectoryText, "DirectoryAutomation"),
            (Endpoint, "EndpointAutomation"),
            (SymbolPathText, "SymbolPathAutomation"),
            (TraceProcessList, "TraceProcessAutomation"),
            (TraceProgress, "TraceProgressAutomation"),
            (SnapshotButton, "SnapshotAutomation"),
            (SnapshotStatus, "SnapshotStatusAutomation"),
            (ConnectionStatus, "StatusAutomation"),
            (ConnectionIdentity, "IdentityAutomation"),
            (EtwSummary, "EtwAutomation"),
            (RecordingSummary, "RecordingAutomation"),
            (CpuSummary, "CpuAutomation")
        })
        {
            AutomationProperties.SetName(pair.Element, Text(pair.Key));
        }
    }

    // Shows the settings, labels and names of the selected mode.
    private void ApplyMode()
    {
        var trace = TraceMode;
        TargetText.Header = Text(trace ? "TraceTargetHeader" : "TargetHeader");
        ConnectButton.Content = Text(trace ? "OpenTraceLabel" : "ConnectLabel");
        foreach (var pair in new (DependencyObject Element, string Key, string TraceKey)[]
        {
            (TargetText, "TargetAutomation", "TraceTargetAutomation"),
            (Browse, "BrowseAutomation", "TraceBrowseAutomation"),
            (ConnectButton, "ConnectAutomation", "OpenTraceAutomation"),
            (DisconnectButton, "DisconnectAutomation", "StopTraceAutomation")
        })
        {
            AutomationProperties.SetName(pair.Element, Text(trace ? pair.TraceKey : pair.Key));
        }

        LaunchOptions.Visibility = trace ? Visibility.Collapsed : Visibility.Visible;
        TrustNotice.Visibility = trace ? Visibility.Collapsed : Visibility.Visible;
        TraceOptions.Visibility = trace ? Visibility.Visible : Visibility.Collapsed;
    }

    private void Model_PropertyChanged(object? sender, PropertyChangedEventArgs args)
    {
        if (closing || Interlocked.Exchange(ref refreshQueued, 1) != 0)
        {
            return;
        }

        if (!DispatcherQueue.TryEnqueue(RefreshQueued))
        {
            Interlocked.Exchange(ref refreshQueued, 0);
            if (!closing)
            {
                Trace.TraceError("The UI dispatcher rejected a profiler state-change notification.");
            }
        }
    }

    private void RefreshQueued()
    {
        // Updates arriving during rendering must be able to schedule another pass.
        Interlocked.Exchange(ref refreshQueued, 0);
        Refresh();
    }

    private void Refresh()
    {
        if (closing || refreshing)
        {
            return;
        }

        refreshing = true;
        try
        {
            _ = EndRecordingUsage(force: false);
            var idle = model.CanConnect && !initialSnapshotPending && snapshotOperation is null;
            var expandSettings = model.CanConnect && model.Recording is null;
            if (settingsFoldedFor != expandSettings)
            {
                // The settings can't change while connecting or connected, so they fold away to give the tabs room.
                TargetSettings.IsExpanded = expandSettings;
                settingsFoldedFor = expandSettings;
            }

            foreach (var control in new Control[]
            {
                Mode,
                TargetText,
                Browse,
                Endpoint,
                SymbolPathText
            })
            {
                control.IsEnabled = idle;
            }

            UpdateHeapStacks();
            ArgumentsText.IsEnabled = idle && Kind != TargetLaunchKind.Attach;
            WorkingDirectoryText.IsEnabled = idle && Kind == TargetLaunchKind.Unpackaged;
            TraceProcessList.IsEnabled = idle && traceProcesses.Count > 0;
            ConnectButton.IsEnabled = idle && (!TraceMode || SelectedTraceProcess is not null);
            DisconnectButton.IsEnabled = model.CanDisconnect && !closing;
            DisconnectButton.Content = Text(TraceMode ? "StopTraceLabel" : model.IsBusy ? "CancelConnection" : "DisconnectLabel");
            SnapshotButton.IsEnabled = model.State == "Connected" && !model.IsBusy &&
                !initialSnapshotPending && snapshotOperation is null;
            CompareSnapshotsButton.IsEnabled = Snapshots.Count >= 2;
            SnapshotHistorySection.Visibility = Snapshots.Count == 0 ? Visibility.Collapsed : Visibility.Visible;
            SnapshotStatus.Visibility = snapshotOperation is null ? Visibility.Collapsed : Visibility.Visible;
            SnapshotStatus.Text = snapshotOperation is not null ? Text("SnapshotCapturing") :
                snapshot is null ? "" : Format("SnapshotSavedFormat", snapshot.XamlNodes, snapshot.CompositionNodes, snapshot.Path);
            AutomationProperties.SetItemStatus(SnapshotStatus, JsonSerializer.Serialize(new
            {
                busy = snapshotOperation is not null,
                captureId = snapshot?.CaptureId,
                path = snapshot?.Path,
                roots = snapshot?.Roots,
                xamlNodes = snapshot?.XamlNodes,
                compositionNodes = snapshot?.CompositionNodes
            }));
            var stateKey = "State" + model.State.Replace(" ", "", StringComparison.Ordinal);
            var trace = model.TracePath is null ? null : model.TraceStatus;
            ConnectionStatus.Title = Text(stateKey);
            ConnectionStatus.Message = model.TracePath is null ? model.Detail : TraceMessage(trace, model.Recording?.CompleteFromSeconds);
            ConnectionStatus.Severity = model.State is "Failed" or "TraceFailed" ? InfoBarSeverity.Error :
                model.State is "Connected" or "TraceFinished" ? InfoBarSeverity.Success : InfoBarSeverity.Informational;
            // A connection's lines show only while it starts or when something is wrong. A trace's lines are the reading's
            // progress and result, such as how much was read and from when the file is complete, so they stay shown.
            ConnectionStatus.Visibility = model.TracePath is not null || model.IsBusy || model.State == "Failed"
                ? Visibility.Visible : Visibility.Collapsed;
            AutomationProperties.SetItemStatus(ConnectionStatus, model.State);
            // The status bar stays open, so screen readers aren't told when it changes.
            var traceEnd = model.State is "TraceFinished" or "TraceStopped" or "TraceFailed";
            if (traceEnd && !traceEndShown)
            {
                Announce(ConnectionStatus, string.IsNullOrEmpty(ConnectionStatus.Message) ? ConnectionStatus.Title
                    : Format("TraceEndAnnouncementFormat", ConnectionStatus.Title, ConnectionStatus.Message), "TraceEnd");
            }

            traceEndShown = traceEnd;
            var reading = model.State is "TraceOpening" or "TraceReading" or "TraceStopping";
            TraceProgress.Visibility = reading ? Visibility.Visible : Visibility.Collapsed;
            TraceProgress.IsIndeterminate = reading && (model.State != "TraceReading" || trace?.Progress is null);
            TraceProgress.Value = trace?.Progress ?? 0;
            ConnectionIdentity.Visibility = model.TracePath is null ? Visibility.Collapsed : Visibility.Visible;
            if (model.TracePath is { } tracePath && model.TraceTarget is { } target)
            {
                SetLine(ConnectionIdentity, target.Name is { } name
                        ? Format("TraceIdentityFormat", name, target.ProcessId, Path.GetFileName(tracePath))
                        : Format("TraceUnnamedIdentityFormat", target.ProcessId, Path.GetFileName(tracePath)),
                    tracePath);
                AutomationProperties.SetItemStatus(ConnectionIdentity, JsonSerializer.Serialize(new
                {
                    processId = target.ProcessId,
                    processName = target.Name,
                    etlPath = tracePath
                }));
            }
            else
            {
                var connection = model.Connection;
                var scope = connection?.Scope;
                SetLine(ConnectionIdentity,
                    scope is null ? "" : Format("IdentityFormat", scope.Process.ProcessId, Path.GetDirectoryName(connection!.RuntimePath)),
                    scope is null ? null : Format("IdentityDetailsFormat",
                        scope.Process.CreationTimeFileTime is { } created ? DateTime.FromFileTime(created).ToString("G", CultureInfo.CurrentCulture) : null,
                        connection!.LastHelloUtc?.ToLocalTime().ToString("T", CultureInfo.CurrentCulture),
                        connection.RuntimePath));
                AutomationProperties.SetItemStatus(ConnectionIdentity, JsonSerializer.Serialize(new
                {
                    processId = scope?.Process.ProcessId,
                    creationTimeFileTime = scope?.Process.CreationTimeFileTime,
                    sessionId = scope?.SessionId,
                    lastHelloUtc = connection?.LastHelloUtc,
                    runtimePath = connection?.RuntimePath,
                    samples = model.History?.TotalSamples ?? 0
                }));
            }

            Error.IsOpen = model.ErrorMessage.Length > 0;
            Error.Message = model.ErrorMessage;
            if (Error.IsOpen) FocusAnalysis.IsChecked = false;
            var etw = model.Etw;
            EtwSummary.Visibility = model.TracePath is not null || model.EtwError is not null ||
                etw is { LostEvents: > 0 } or { DroppedEvents: > 0 } ? Visibility.Visible : Visibility.Collapsed;
            if (trace is not null)
            {
                // Nothing read from a trace is dropped: the reader waits while the pipeline is full.
                SetLine(EtwSummary,
                    trace.OutOfOrderEvents == 0
                        ? Format("EtwFormat", Text("EtwFromTrace"), trace.XamlEvents, trace.ProfilerEvents,
                            trace.GpuMemoryEvents, trace.LostEvents, 0)
                        : Format("EtwOutOfOrderFormat", Text("EtwFromTrace"), trace.XamlEvents, trace.ProfilerEvents,
                            trace.GpuMemoryEvents, trace.LostEvents, 0, trace.OutOfOrderEvents),
                    Format("EtwDetailsFormat", Text("EtwCoverageTrace")));
            }
            else if (model.EtwError is { } etwError)
            {
                var message = Format("EtwUnavailable", etwError);
                SetLine(EtwSummary, message, message);
            }
            else
            {
                SetLine(EtwSummary,
                    etw is null ? "" : Format("EtwFormat", Text(etw.FromProcessStart ? "EtwFromProcessStart" : "EtwFromConnection"),
                        etw.XamlEvents, etw.ProfilerEvents, etw.GpuMemoryEvents, etw.LostEvents, etw.DroppedEvents),
                    etw is null ? null : Format("EtwDetailsFormat", Text(etw.FromProcessStart ? "EtwCoverageProcessStart" : "EtwCoverageConnection")));
            }

            var recording = model.Recording;
            RecordingSummary.Visibility = model.TracePath is null && model.RecordingError is null ? Visibility.Collapsed : Visibility.Visible;
            if (model.RecordingError is { } recordingError)
            {
                SetLine(RecordingSummary, recordingError, recordingError);
            }
            else
            {
                SetLine(RecordingSummary,
                    recording is null ? "" : Format(recording.CompleteFromSeconds is null ? "RecordingFormat" : "RecordingTrimmedFormat",
                        Path.GetFileName(recording.Path), recording.StoredEvents, recording.FileBytes / 1024.0 / 1024,
                        recording.LimitBytes / 1024 / 1024, recording.CompleteFromSeconds ?? 0),
                    recording is null ? null : Format("RecordingDetailsFormat", recording.Path, recording.LimitBytes / 1024 / 1024));
            }

            var (cpuText, cpuDetails) = CpuLine();
            CpuSummary.Visibility = cpuText.Length == 0 ? Visibility.Collapsed : Visibility.Visible;
            RecordingDetailsPanel.Visibility = EtwSummary.Visibility == Visibility.Visible ||
                RecordingSummary.Visibility == Visibility.Visible || CpuSummary.Visibility == Visibility.Visible
                ? Visibility.Visible : Visibility.Collapsed;
            SetLine(CpuSummary, cpuText, cpuDetails);

            // The CPU tab names a recording's functions from the symbol path while it records, and reads the session file
            // again once the symbol path has named them in it; it doesn't read a file while that file is being named.
            CpuPanel.SymbolPath = model.SymbolPath;
            LatencyPanel.SymbolPath = model.SymbolPath;
            CpuPanel.SymbolizingPath = model.SymbolizingPath;

            // A trace's session file grows while it is read, so the tabs follow it as they follow a connection's.
            session.ShowRecording(recording?.Path, model.State is "Connected" or "TraceReading" or "TraceStopping");
            TraceMetricsNote.Visibility = model.TracePath is null || metricViewer.IsSaved ? Visibility.Collapsed : Visibility.Visible;
            var history = model.History;
            var samples = history?.TotalSamples ?? 0;
            if (!metricViewer.IsSaved && (!ReferenceEquals(history, renderedHistory) || samples != renderedSamples))
            {
                metricViewer.ShowLive(history, Stopwatch.Frequency);
                renderedHistory = history;
                renderedSamples = samples;
            }
        }
        finally
        {
            refreshing = false;
        }
    }

    private void Mode_SelectionChanged(object sender, SelectionChangedEventArgs args)
    {
        if (TargetText is null)
        {
            return;
        }

        TargetText.Text = "";
        selectedTarget = null;
        ApplyMode();
        // TextChanged is raised later, so the previous trace's processes are cleared now.
        ScanTrace();
    }

    private void Target_TextChanged(object sender, TextChangedEventArgs args)
    {
        if (TargetText.Text.Trim() != selectedTarget?.Value)
        {
            selectedTarget = null;
        }

        if (TraceMode)
        {
            ScanTrace();
            return;
        }

        UpdateHeapStacks();
        UpdateTargetSummary();
    }

    private void Arguments_TextChanged(object sender, TextChangedEventArgs args) => UpdateTargetSummary();

    // Lists the processes with XAML events in the trace named in the target box, a moment after its last edit. Another
    // edit, a mode change or closing the window cancels the listing.
    private async void ScanTrace()
    {
        traceScan?.Cancel();
        traceScan = null;
        scannedTrace = null;
        traceProcesses = [];
        TraceProcessList.ItemsSource = null;
        TraceScanProgress.IsActive = false;
        TraceScanStatus.Text = "";
        var path = TargetText.Text.Trim().Trim('"');
        if (closing || !TraceMode || path.Length == 0)
        {
            UpdateTargetSummary();
            Refresh();
            return;
        }

        using var cancellation = new CancellationTokenSource();
        traceScan = cancellation;
        TraceScanProgress.IsActive = true;
        TraceScanStatus.Text = Text("TraceScanning");
        UpdateTargetSummary();
        Refresh();
        try
        {
            await Task.Delay(TraceScanDelay, cancellation.Token);
            var fullPath = Path.GetFullPath(path);
            var contents = await Task.Run(() => OfflineEtlSource.ListProcesses(fullPath, cancellation.Token), cancellation.Token);
            cancellation.Token.ThrowIfCancellationRequested();
            scannedTrace = fullPath;
            traceProcesses = contents.Processes;
            TraceProcessList.ItemsSource = traceProcesses.Select(ProcessLabel).ToList();
            TraceProcessList.SelectedIndex = traceProcesses.Count == 1 ? 0 : -1;
            TraceScanStatus.Text = traceProcesses.Count == 0 ? Text("TraceScanEmpty") :
                Format("TraceContentsFormat", traceProcesses.Count, contents.Duration.TotalSeconds, contents.EventsLost);
            Announce(TraceScanStatus, TraceScanStatus.Text, "TraceScan");
        }
        catch (Exception) when (cancellation.IsCancellationRequested)
        {
        }
        catch (Exception error)
        {
            Trace.TraceError(error.ToString());
            TraceScanStatus.Text = Format("TraceScanFailedFormat", ScanFailure(error));
            Announce(TraceScanStatus, TraceScanStatus.Text, "TraceScan");
        }
        finally
        {
            if (ReferenceEquals(traceScan, cancellation))
            {
                traceScan = null;
                TraceScanProgress.IsActive = false;
                UpdateTargetSummary();
                Refresh();
            }
        }
    }

    private string ProcessLabel(TraceProcess process) => process.Name is { } name
        ? Format("TraceProcessFormat", name, process.ProcessId, process.Events, process.FirstMilliseconds / 1000,
            process.LastMilliseconds / 1000)
        : Format("TraceUnnamedProcessFormat", process.ProcessId, process.Events, process.FirstMilliseconds / 1000,
            process.LastMilliseconds / 1000);

    // ETW reports a file that is not a trace, or is damaged, as ERROR_FILE_CORRUPT.
    private string ScanFailure(Exception error) => error switch
    {
        FileNotFoundException or DirectoryNotFoundException => Text("TraceNotFound"),
        BadImageFormatException => Text("TraceUnreadable"),
        _ when error.HResult == unchecked((int)0x80070570) => Text("TraceUnreadable"),
        _ => error.Message
    };

    private void TraceProcess_SelectionChanged(object sender, SelectionChangedEventArgs args)
    {
        UpdateTargetSummary();
        Refresh();
    }

    // Screen readers aren't told when a text changes, so a result the user waits for is announced.
    private static void Announce(UIElement element, string text, string activityId)
    {
        var peer = FrameworkElementAutomationPeer.FromElement(element) ?? FrameworkElementAutomationPeer.CreatePeerForElement(element);
        peer?.RaiseNotificationEvent(AutomationNotificationKind.ActionCompleted, AutomationNotificationProcessing.ImportantMostRecent,
            text, activityId);
    }

    // trimmedBefore is set once the session file's size limit removed the events before that time, in seconds after the
    // process's first event, the Frames tab's clock.
    private string TraceMessage(TraceReplayStatus? status, double? trimmedBefore) => status switch
    {
        { State: TraceReplayState.Reading, Progress: { } read } => Format("TraceReadingFormat", read),
        { State: TraceReplayState.Reading } => Text("TraceReading"),
        { State: TraceReplayState.Stopping } => Text("TraceStopping"),
        { State: TraceReplayState.Finished } => trimmedBefore is { } seconds
            ? Format("TraceFinishedTrimmedFormat", seconds) : Text("TraceFinished"),
        { State: TraceReplayState.Stopped, Progress: { } read } => trimmedBefore is { } seconds
            ? Format("TraceStoppedTrimmedFormat", read, seconds) : Format("TraceStoppedFormat", read),
        { State: TraceReplayState.Stopped } => trimmedBefore is { } seconds
            ? Format("TraceStoppedTrimmedNoProgressFormat", seconds) : Text("TraceStopped"),
        { State: TraceReplayState.Failed, Progress: { } read } => Format("TraceFailedFormat", read),
        { State: TraceReplayState.Failed } => Text("TraceFailed"),
        // Opening, or opening failed; the error bar says why.
        _ => ""
    };

    // The settings' header names the target, so it is still shown when they are folded away.
    private void UpdateTargetSummary()
    {
        var target = TargetText.Text.Trim();
        TargetSummary.Text = target.Length == 0 ? Text("TargetSettingsHeader")
            : !TraceMode && PrivateRuntime is { } runtime
                ? Format("TargetSummaryPrivateFormat", Path.GetFileName(target), ArgumentsText.Text.Trim(), runtime.RuntimeDirectory)
            : !TraceMode ? Format("TargetSummaryFormat", Path.GetFileName(target), ArgumentsText.Text.Trim())
            : SelectedTraceProcess is { } process ? Format("TraceSummaryProcessFormat", Path.GetFileName(target.Trim('"')), process.ProcessId)
            : Format("TraceSummaryFormat", Path.GetFileName(target.Trim('"')));
    }

    private async void Connect_Click(object sender, RoutedEventArgs args) => await ConnectAsync(trustLocalBinaries: true);

    private async Task ConnectAsync(bool trustLocalBinaries)
    {
        // While the window closes it can still be clicked, and nothing would disconnect a connection started then.
        if (closing || !model.CanConnect || initialSnapshotPending || snapshotOperation is not null) return;
        if (TraceMode)
        {
            await OpenTraceAsync();
            return;
        }

        initialSnapshotPending = true;
        snapshot = null;
        var generation = ++connectionGeneration;
        try
        {
            if (!double.IsFinite(Endpoint.Value) || Endpoint.Value != Math.Truncate(Endpoint.Value))
            {
                throw new ArgumentException(Text("InvalidEndpoint"));
            }

            model.SymbolPath = ReadSymbolPath();
            var options = new TargetConnectionOptions(Kind,
TargetText.Text.Trim(),
ArgumentsText.Text,
WorkingDirectoryText.Text,
Path.Combine(AppContext.BaseDirectory, "ConnectionPayloads"),
trustLocalBinaries,
checked((ushort)Endpoint.Value),
selectedTarget?.CreationTimeFileTime,
SessionsDirectory,
LaunchPanel.LoadConfig().Providers,
PrivateRuntime,
HeapStacks: HeapStacks.IsChecked == true,
SymbolPath: model.SymbolPath is { } symbolPath ? SymbolPaths.Normalize(symbolPath) : null);
            var progress = new Progress<ConnectionProgress>(value => DispatcherQueue.TryEnqueue(() =>
            {
                if (closing || generation != connectionGeneration || !model.IsBusy)
                {
                    return;
                }

                model.ReportProgress(value);
            }));
            _ = EndFileUsage();
            recordingUsage = UsageSession.Start("online", () => TelemetryTarget.ForTarget(options.Kind, options.Target));
            session.BeginRecording();
            ResetMetricCharts();
            await model.ConnectAsync(options, progress);
            if (!closing && generation == connectionGeneration && model.Connection?.State == "Connected")
            {
                await TakeSnapshotAsync(isInitial: true);
            }
        }
        catch (Exception error)
        {
            model.ReportError(error);
        }
        finally
        {
            initialSnapshotPending = false;
            connectionGeneration++;
            Refresh();
        }
    }

    // Reads the chosen process's events from the listed trace into a new session file. There is no running process, so
    // there are no snapshots or live metrics; the Frames tab shows the events as they are stored.
    private async Task OpenTraceAsync()
    {
        if (scannedTrace is not { } path || SelectedTraceProcess is not { } process) return;
        snapshot = null;
        Tabs.SelectedItem = FramesTab;
        try
        {
            model.SymbolPath = ReadSymbolPath();
            _ = EndFileUsage();
            recordingUsage = UsageSession.Start("offline", () => TelemetryTarget.ForProcessName(process.Name));
            session.BeginRecording();
            ResetMetricCharts();
            await model.OpenTraceAsync(path, process, SessionsDirectory, LaunchPanel.LoadConfig().Providers);
        }
        catch (Exception error)
        {
            model.ReportError(error);
        }
        finally
        {
            Refresh();
        }
    }

    private async void Disconnect_Click(object sender, RoutedEventArgs args)
    {
        snapshotOperation?.Cancel();
        connectionGeneration++;
        DisconnectButton.IsEnabled = false;
        await model.DisconnectAsync();
    }

    // Reports each tab the first time the user opens it; the tab shown at startup was not opened by the user.
    private void Tabs_SelectionChanged(object sender, SelectionChangedEventArgs args)
    {
        if (args.RemovedItems.Count == 0 || !UsageTelemetry.IsEnabled)
        {
            return;
        }

        var selected = Tabs.SelectedItem;
        var view = ReferenceEquals(selected, LaunchTab) ? "Launch" : ReferenceEquals(selected, FramesTab) ? "Frames" :
            ReferenceEquals(selected, ObjectsTab) ? "Objects" : ReferenceEquals(selected, LiveMetricsTab) ? "LiveMetrics" :
            ReferenceEquals(selected, CpuTab) ? "Cpu" : null;
        if (view is not null && viewsOpened.Add(view))
        {
            UsageTelemetry.Track("Profiler.ViewOpened", new Dictionary<string, string> { ["view"] = view });
        }
    }

    private void Session_Opened(object? sender, string path)
    {
        if (closing)
        {
            return;
        }

        _ = EndFileUsage();
        fileUsage = UsageSession.Start("offline", () => TelemetryTarget.ForSessionFile(path));
    }

    private void ResetMetricCharts()
    {
        renderedHistory = null;
        renderedSamples = -1;
        metricViewer.ShowLive(null, Stopwatch.Frequency);
    }

    private void ShowMetricCharts()
    {
        if (closing) return;
        UtilizationChart.ShowSeries(metricViewer.Data, true, metricViewer.EmptyStateResourceKey);
        MemoryChart.ShowSeries(metricViewer.Data, false, metricViewer.EmptyStateResourceKey);
        MetricNavigation.Visibility = metricViewer.IsSaved ? Visibility.Visible : Visibility.Collapsed;
        PreviousMetrics.IsEnabled = metricViewer.CanPrevious;
        NextMetrics.IsEnabled = metricViewer.CanNext;
        LatestMetrics.IsEnabled = !metricViewer.IsLoading;
        TraceMetricsNote.Visibility = !metricViewer.IsSaved && model.TracePath is not null ? Visibility.Visible : Visibility.Collapsed;
        MetricReadError.Message = metricViewer.Error ?? "";
        MetricReadError.IsOpen = metricViewer.Error is not null;
        MetricHistoryStatus.Text = !metricViewer.IsSaved ? "" : metricViewer.IsLoading ? Text("MetricsLoading") :
            metricViewer.Error is not null ? "" : metricViewer.Window is not { } window ? Text("MetricsNotRecorded") :
            window.FirstSampleId is null ? Text("MetricsNoRetainedSamples") :
            Format(window.Info.Trimmed ? "MetricsRetainedFormat" : "MetricsRecordedFormat",
                (window.StartQpc - window.Info.FirstTimestampQpc) / (double)window.Info.QpcFrequency,
                (window.StartQpc - window.Info.FirstTimestampQpc) / (double)window.Info.QpcFrequency + MetricHistory.WindowSeconds,
                window.Series[0].Points.Count, window.Info.TotalSamples,
                (window.Info.FirstRetainedQpc - window.Info.FirstTimestampQpc) / (double)window.Info.QpcFrequency);
    }

    private async void PreviousMetrics_Click(object sender, RoutedEventArgs args) => await metricViewer.PreviousAsync();
    private async void NextMetrics_Click(object sender, RoutedEventArgs args) => await metricViewer.NextAsync();
    private async void LatestMetrics_Click(object sender, RoutedEventArgs args) => await metricViewer.LatestAsync();

    // Ends the usage session of the connection or trace reading once the model is idle again, or when the window closes.
    private Task EndRecordingUsage(bool force)
    {
        if (recordingUsage is not { } usage || !force && !model.CanConnect)
        {
            return Task.CompletedTask;
        }

        recordingUsage = null;
        return usage.End(model.State switch
        {
            "Failed" or "TraceFailed" => "failed",
            "TraceFinished" => "completed",
            "TraceStopped" => "cancelled",
            _ => model.WasConnected ? "completed" : "cancelled",
        });
    }

    // An opened session file stays shown until the next file, connection or trace reading replaces it.
    private Task EndFileUsage()
    {
        var usage = fileUsage;
        fileUsage = null;
        return usage?.End("completed") ?? Task.CompletedTask;
    }

    private async void Snapshot_Click(object sender, RoutedEventArgs args) => await TakeSnapshotAsync();

    private async Task TakeSnapshotAsync(bool isInitial = false)
    {
        if (closing || snapshotOperation is not null || !isInitial && initialSnapshotPending) return;
        using var cancellation = new CancellationTokenSource();
        snapshotOperation = cancellation;
        Refresh();
        try
        {
            var connection = model.Connection ?? throw new InvalidOperationException(Text("SnapshotRequiresConnection"));
            var process = connection.Scope?.Process ?? throw new InvalidOperationException(Text("SnapshotRequiresConnection"));
            var directory = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                "WinUIProfiler", "Snapshots");
            var saved = await connection.TakeSnapshotAsync(directory, cancellation.Token);
            cancellation.Token.ThrowIfCancellationRequested();
            if (closing || !ReferenceEquals(connection, model.Connection)) return;
            snapshot = saved;
            var savedAt = DateTimeOffset.UtcNow;
            Snapshots.Insert(0, new(snapshot, process, savedAt,
                Format(isInitial ? "InitialSnapshotHistoryTitleFormat" : "SnapshotHistoryTitleFormat",
                    savedAt.ToLocalTime().ToString("G", CultureInfo.CurrentCulture),
                    process.ProcessId),
                Format("SnapshotHistorySummaryFormat", snapshot.XamlNodes, snapshot.CompositionNodes, snapshot.Correlations),
                MemorySummary(snapshot.Memory)));
        }
        catch (OperationCanceledException) when (cancellation.IsCancellationRequested) { }
        catch (Exception error)
        {
            model.ReportError(error);
        }
        finally
        {
            snapshotOperation = null;
            Refresh();
        }
    }

    private string MemorySummary(SavedMemorySummary? memory) => memory is null ? MemoryLedger.NotCaptured
        : memory.Status == MemoryLedger.Failed ? Format("SnapshotHistoryMemoryFailedFormat", memory.Reason)
        : Format(memory.Status == MemoryLedger.Partial ? "SnapshotHistoryMemoryPartialFormat" : "SnapshotHistoryMemoryFormat",
            (SnapshotMemoryData.PrivateWorkingSet(memory.CounterBefore, memory.TotalBytes) / 1024.0).ToString("N0", CultureInfo.CurrentCulture));

    private void SnapshotEntry_Click(object sender, ItemClickEventArgs args)
    {
        if (closing || args.ClickedItem is not SnapshotHistoryEntry entry) return;
        try
        {
            if (!snapshotWindows.TryGetValue(entry.Saved.CaptureId, out var viewer))
            {
                viewer = new(entry);
                snapshotWindows.Add(entry.Saved.CaptureId, viewer);
                viewer.Closed += (_, _) => snapshotWindows.Remove(entry.Saved.CaptureId);
                viewer.ObjectRequested += ShowSnapshotObject;
            }
            viewer.Activate();
        }
        catch (Exception error)
        {
            model.ReportError(error);
        }
    }

    // A snapshot window asked for a node's element or visual: show its history in the Objects tab.
    private void ShowSnapshotObject(object? sender, SnapshotObject node)
    {
        if (closing) return;
        Tabs.SelectedItem = ObjectsTab;
        ObjectsPanel.ShowSnapshotObject(node);
        Activate();
    }

    private void SnapshotDiffPicker_Opening(object sender, object args)
    {
        SnapshotDiffBefore.SelectedIndex = Snapshots.Count >= 2 ? 1 : -1;
        SnapshotDiffAfter.SelectedIndex = Snapshots.Count > 0 ? 0 : -1;
    }

    private void SnapshotDiffSelection_Changed(object sender, SelectionChangedEventArgs args)
    {
        if (CompareSelectedSnapshots is null) return;
        CompareSelectedSnapshots.IsEnabled = SnapshotDiffBefore.SelectedItem is SnapshotHistoryEntry before &&
            SnapshotDiffAfter.SelectedItem is SnapshotHistoryEntry after && before.CaptureId != after.CaptureId &&
            WinUIProfiler.Engine.Snapshots.SnapshotDiffData.CanCompare(before.Process, after.Process);
    }

    private void CompareSnapshots_Click(object sender, RoutedEventArgs args)
    {
        if (closing || SnapshotDiffBefore.SelectedItem is not SnapshotHistoryEntry before ||
            SnapshotDiffAfter.SelectedItem is not SnapshotHistoryEntry after) return;
        try
        {
            var key = (before.Saved.CaptureId, after.Saved.CaptureId);
            if (!snapshotDiffWindows.TryGetValue(key, out var viewer))
            {
                viewer = new(before, after);
                snapshotDiffWindows.Add(key, viewer);
                viewer.Closed += (_, _) => snapshotDiffWindows.Remove(key);
                viewer.ObjectRequested += ShowSnapshotObject;
            }
            SnapshotDiffPicker.Hide();
            viewer.Activate();
        }
        catch (Exception error)
        {
            model.ReportError(error);
        }
    }

    private async void Browse_Click(object sender, RoutedEventArgs args)
    {
        try
        {
            if (TraceMode)
            {
                if (await TracePicker.PickAsync(AppWindow.Id) is { } trace)
                {
                    TargetText.Text = trace;
                }

                return;
            }

            if (Kind == TargetLaunchKind.Unpackaged)
            {
                var path = await ExecutablePicker.PickAsync(AppWindow.Id);
                if (path is not null)
                {
                    TargetText.Text = path;
                }

                return;
            }

            var dialog = new TargetPickerDialog(Kind)
            {
                XamlRoot = Root.XamlRoot
            };
            var selected = await dialog.PickAsync();
            if (selected is not null)
            {
                selectedTarget = selected;
                TargetText.Text = selected.Value;
            }
        }
        catch (Exception error)
        {
            model.ReportError(error);
        }
    }

    // The usage events of one profiling session: SessionStarted when the user starts it, SessionEnded with its outcome.
    private sealed class UsageSession
    {
        private readonly long started = Stopwatch.GetTimestamp();
        private readonly string mode;
        // Naming the target reads files and package manifests, so SessionStarted is sent from the thread pool.
        private readonly Task startSent;

        private UsageSession(string mode, Func<string> targetApp)
        {
            this.mode = mode;
            startSent = Task.Run(() => UsageTelemetry.Track("Profiler.SessionStarted",
                new Dictionary<string, string> { ["mode"] = mode, ["targetApp"] = targetApp() }));
        }

        // Null while telemetry is off; targetApp is only computed while it is on.
        public static UsageSession? Start(string mode, Func<string> targetApp) =>
            UsageTelemetry.IsEnabled ? new UsageSession(mode, targetApp) : null;

        // Sends SessionEnded once SessionStarted is sent; completes when both are queued.
        public Task End(string outcome)
        {
            var duration = Stopwatch.GetElapsedTime(started).TotalSeconds;
            return startSent.ContinueWith(_ => UsageTelemetry.Track("Profiler.SessionEnded",
                new Dictionary<string, string> { ["mode"] = mode, ["outcome"] = outcome },
                new Dictionary<string, double> { ["durationSec"] = duration }), TaskScheduler.Default);
        }
    }
}
