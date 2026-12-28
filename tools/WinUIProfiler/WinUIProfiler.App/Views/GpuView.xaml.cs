// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Diagnostics;
using System.Globalization;
using Microsoft.Data.Sqlite;
using Microsoft.UI.Dispatching;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Shapes;
using Windows.Foundation;
using WinUIProfiler.App.ViewModels;
using WinUIProfiler.Engine.Storage;

namespace WinUIProfiler.App.Views;

public sealed record GpuLinkRow(string Key, string Element, string Surface, string Texture, string Adapter, string Bytes,
    IReadOnlyDictionary<string, object?> Fields);
public sealed record GpuGraphNode(string Title, string Identity, string Detail, Visibility Connector);
public sealed record GpuMemoryChoice(string Label, GpuMemorySeries Series)
{
    public override string ToString() => Label;
}

public sealed partial class GpuView : UserControl
{
    private const int PageSize = 100;
    private static readonly TimeSpan PollInterval = TimeSpan.FromSeconds(5);
    private readonly Microsoft.Windows.ApplicationModel.Resources.ResourceLoader strings = new();
    private readonly DispatcherQueueTimer timer;
    private SessionSource? source;
    private CancellationTokenSource? read;
    private GpuMemoryReport? memory;
    private string? path;
    private GpuFilter filter = new();
    private int offset;
    private long total;
    private int revision;
    private bool active;
    private bool loaded;
    private bool reading;
    private bool readAgain;
    private bool changingSelection;
    public event EventHandler<long>? ObjectRequested;

    public GpuView()
    {
        InitializeComponent();
        timer = DispatcherQueue.CreateTimer();
        timer.Interval = PollInterval;
        timer.Tick += (_, _) => { if (!reading) _ = RefreshAsync(); };
        Loaded += (_, _) => { loaded = true; Update(); };
        Unloaded += (_, _) => { loaded = false; timer.Stop(); read?.Cancel(); };
        ActualThemeChanged += (_, _) => DrawMemory();
    }

    internal void SetSource(SessionSource value)
    {
        if (source is not null) source.Changed -= SourceChanged;
        source = value;
        source.Changed += SourceChanged;
        Update();
    }

    internal void SetActive(bool value)
    {
        active = value;
        if (!value) read?.Cancel();
        Update();
    }

    private string Text(string key) => strings.GetString(key);
    private string Format(string key, params object?[] values) =>
        string.Format(CultureInfo.CurrentCulture, Text(key), values);
    private void SourceChanged(object? sender, EventArgs args) => Update();

    private void Update()
    {
        if (path != source?.Path)
        {
            path = source?.Path;
            revision++;
            read?.Cancel();
            offset = 0;
            total = 0;
            filter = new();
            ElementFilter.Text = "";
            TextureFilter.Text = "";
            memory = null;
            MemorySeries.ItemsSource = null;
            Links.ItemsSource = null;
            PageStatus.Text = "";
            ReadError.IsOpen = false;
            Coverage.IsOpen = false;
            DrawMemory();
            ShowLink(null);
        }
        timer.Stop();
        if (!loaded || !active) return;
        if (source?.Live is true) timer.Start();
        Status.Text = path is null ? Text("GpuNoSession") : "";
        if (path is not null) _ = RefreshAsync();
    }

    private async Task RefreshAsync()
    {
        if (!loaded || !active || path is not { } file) return;
        if (reading)
        {
            readAgain = true;
            return;
        }
        reading = true;
        var started = Stopwatch.GetTimestamp();
        var current = revision;
        var selected = (Links.SelectedItem as GpuLinkRow)?.Key;
        var previousSeries = (MemorySeries.SelectedItem as GpuMemoryChoice)?.Series;
        var selectedFilter = filter;
        var selectedOffset = offset;
        using var cancellation = new CancellationTokenSource();
        read = cancellation;
        Refresh.IsEnabled = ApplyFilter.IsEnabled = false;
        Previous.IsEnabled = Next.IsEnabled = false;
        try
        {
            var result = await Task.Run(() =>
            {
                var report = SessionFile.ReadGpuMemory(file, cancellationToken: cancellation.Token);
                try
                {
                    var links = SessionFile.ReadGpu(file, global::WinUIProfiler.Engine.Storage.GpuView.ElementTextures,
                        selectedFilter, selectedOffset, PageSize, cancellation.Token);
                    return (Memory: report, Links: (GpuRows?)links, LinkError: (string?)null);
                }
                catch (InvalidDataException error)
                {
                    // Older recordings can contain memory events without the graphics-link tables.
                    return (Memory: report, Links: (GpuRows?)null, LinkError: error.Message);
                }
            }, cancellation.Token);
            if (current != revision || cancellation.IsCancellationRequested) return;
            memory = result.Memory;
            var choices = memory.Series.Select(series => new GpuMemoryChoice(Format("GpuSeriesLabel", series.Adapter,
                series.PhysicalAdapterIndex, Segment(series.MemorySegmentGroup)), series)).ToArray();
            MemorySeries.ItemsSource = choices;
            MemorySeries.SelectedItem = choices.FirstOrDefault(choice => previousSeries is not null &&
                choice.Series.Adapter == previousSeries.Adapter &&
                choice.Series.PhysicalAdapterIndex == previousSeries.PhysicalAdapterIndex &&
                choice.Series.MemorySegmentGroup == previousSeries.MemorySegmentGroup) ?? choices.FirstOrDefault();
            DrawMemory();
            var rows = result.Links is { } links
                ? links.Rows.Select(values => MakeRow(links.Columns, values)).ToArray() : [];
            changingSelection = true;
            Links.ItemsSource = rows;
            Links.SelectedItem = rows.FirstOrDefault(row => row.Key == selected) ?? rows.FirstOrDefault();
            changingSelection = false;
            ShowLink(Links.SelectedItem as GpuLinkRow);
            total = result.Links?.Total ?? 0;
            PageStatus.Text = Format("GpuPage", rows.Length == 0 ? 0 : offset + 1, offset + rows.Length, total);
            Status.Text = rows.Length == 0 ? Text("GpuNoLinks") : "";
            var info = memory.Session;
            Coverage.IsOpen = memory.Limited || memory.InvalidEvents > 0 || info.CompleteFromSeq > 1 ||
                info.LostByEtw is null or > 0 || info.DroppedByProfiler is null or > 0;
            Coverage.Message = Format("GpuCoverageDetails",
                info.LostByEtw?.ToString(CultureInfo.CurrentCulture) ?? Text("GpuUnknown"),
                info.DroppedByProfiler?.ToString(CultureInfo.CurrentCulture) ?? Text("GpuUnknown"),
                info.CompleteFromSeq?.ToString(CultureInfo.CurrentCulture) ?? Text("GpuUnknown"),
                memory.InvalidEvents, memory.Limited ? Text("GpuHistoryLimited") : "");
            ReadError.Message = result.LinkError ?? "";
            ReadError.IsOpen = result.LinkError is not null;
            if (offset > 0 && offset >= total)
            {
                offset = total == 0 ? 0 : checked((int)((total - 1) / PageSize * PageSize));
                readAgain = true;
            }
        }
        catch (OperationCanceledException) when (cancellation.IsCancellationRequested) { }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or SqliteException or InvalidDataException)
        {
            if (current != revision) return;
            ReadError.Message = error.Message;
            ReadError.IsOpen = true;
        }
        finally
        {
            if (ReferenceEquals(read, cancellation)) read = null;
            reading = false;
            Refresh.IsEnabled = ApplyFilter.IsEnabled = true;
            Previous.IsEnabled = offset > 0;
            Next.IsEnabled = offset + PageSize < total;
            var elapsed = Stopwatch.GetElapsedTime(started);
            timer.Interval = elapsed > PollInterval ? elapsed : PollInterval;
            if (readAgain)
            {
                readAgain = false;
                _ = RefreshAsync();
            }
        }
    }

    private GpuLinkRow MakeRow(IReadOnlyList<string> columns, IReadOnlyList<object?> values)
    {
        var fields = columns.Select((name, index) => (name, value: values[index]))
            .ToDictionary(pair => pair.name, pair => pair.value, StringComparer.Ordinal);
        string Value(string key) => fields.GetValueOrDefault(key)?.ToString() ?? Text("GpuUnknown");
        var element = string.Join(" ", new[] { fields.GetValueOrDefault("ElementType"), fields.GetValueOrDefault("ElementName"),
            fields.GetValueOrDefault("ElementId") }.Where(value => value is not null));
        return new($"{Value("BindingSeq")}/{Value("ObservationSeq")}/{Value("DeviceAllocationId")}/{Value("AdapterAllocationId")}",
            element.Length == 0 ? Format("GpuElementState", Value("ElementState")) : element, Value("SurfaceId"),
            Value("TextureHandle"), Value("Adapter"),
            fields.GetValueOrDefault("AllocationBytes") is long bytes ? Bytes((ulong)bytes) : Text("GpuUnknown"), fields);
    }

    private string Segment(uint segment) => segment switch
    {
        0 => Text("GpuLocal"),
        1 => Text("GpuNonLocal"),
        _ => Format("GpuSegment", segment)
    };
    private string Bytes(ulong bytes) => Format("GpuMiB", (bytes / 1048576.0).ToString("N2", CultureInfo.CurrentCulture), bytes);

    private void ShowLink(GpuLinkRow? row)
    {
        InspectElement.IsEnabled = row?.Fields.GetValueOrDefault("ElementObjectId") is long;
        ShowShared.IsEnabled = row?.Fields.GetValueOrDefault("TextureHandle") is string;
        MatchAdapter.IsEnabled = row?.Fields.GetValueOrDefault("Adapter") is string adapter &&
            memory?.Series.Any(series => series.Adapter == adapter) is true;
        if (row is null)
        {
            Graph.ItemsSource = null;
            AutomationProperties.SetHelpText(Graph, "");
            LinkDetails.Text = Text("GpuSelectLink");
            return;
        }
        string Value(string key) => row.Fields.GetValueOrDefault(key)?.ToString() ?? Text("GpuUnknown");
        var nodes = new List<GpuGraphNode>();
        var previousKnown = false;
        void Node(string title, string field, string detail)
        {
            var known = row.Fields.GetValueOrDefault(field) is not null;
            nodes.Add(new(Text(title), Value(field), detail,
                nodes.Count > 0 && known && previousKnown ? Visibility.Visible : Visibility.Collapsed));
            previousKnown = known;
        }
        Node("GpuElementNode", "ElementId", Format("GpuElementNodeDetails", row.Element, Value("PeerHandle"), Value("CompNodeId")));
        Node("GpuVisualNode", "VisualId", Format("GpuRole", Value("Role")));
        Node("GpuSurfaceNode", "SurfaceId", Format("GpuBindingInterval", Value("BindingStartMs"), Value("BindingEndMs")));
        Node("GpuTextureNode", "TextureHandle", Format("GpuTextureDetails", Value("Width"), Value("Height"),
            Value("Format"), Value("TextureResolution")));
        Node("GpuDeviceAllocationNode", "DeviceAllocationId", Text("GpuLifetimeId"));
        Node("GpuAdapterAllocationNode", "AdapterAllocationId", row.Bytes);
        Node("GpuAdapterNode", "Adapter", Text("GpuAdapterHandle"));
        Graph.ItemsSource = nodes;
        LinkDetails.Text = Format("GpuObservation", Value("ObservationMs"), Value("ObservationTiming"),
            Value("ElementState"), Value("BindingEndReason"));
        AutomationProperties.SetHelpText(Graph, string.Join("; ", nodes.Select(node => $"{node.Title}: {node.Identity}. {node.Detail}")));
    }

    private void DrawMemory()
    {
        if (MemoryPlot is null) return;
        MemoryPlot.Children.Clear();
        var selected = (MemorySeries.SelectedItem as GpuMemoryChoice)?.Series;
        DrawAttribution(selected);
        var points = selected?.Usage.Concat(selected.Budget).ToArray() ?? [];
        MemoryEmpty.Visibility = points.Length == 0 ? Visibility.Visible : Visibility.Collapsed;
        MemorySummary.Text = selected is null ? "" : Format("GpuMemorySummary",
            selected.Usage.LastOrDefault() is { } usage ? Bytes(usage.Bytes) : Text("GpuUnknown"),
            selected.Budget.LastOrDefault() is { } budget ? Bytes(budget.Bytes) : Text("GpuUnknown"));
        if (points.Length == 0)
        {
            MemoryScale.Text = MemoryStart.Text = MemoryEnd.Text = "";
            AutomationProperties.SetName(MemoryPlot, "");
            AutomationProperties.SetHelpText(MemoryPlot, "");
            AutomationProperties.SetHelpText(MemorySummary, "");
            return;
        }
        var start = points.Min(point => point.Milliseconds);
        var end = points.Max(point => point.Milliseconds);
        var maximum = Math.Max(1, points.Max(point => point.Bytes) / 1048576.0);
        MemoryScale.Text = Format("GpuScale", maximum.ToString("N2", CultureInfo.CurrentCulture));
        MemoryStart.Text = Format("GpuTime", start.ToString("N1", CultureInfo.CurrentCulture));
        MemoryEnd.Text = Format("GpuTime", end.ToString("N1", CultureInfo.CurrentCulture));
        var width = MemoryPlot.ActualWidth;
        var height = MemoryPlot.ActualHeight;
        if (width <= 0 || height <= 0) return;
        Draw(selected!.Usage, false);
        Draw(selected.Budget, true);
        void Draw(IReadOnlyList<GpuMemoryPoint> observations, bool dashed)
        {
            if (observations.Count == 0) return;
            var geometry = new PathGeometry();
            var figure = new PathFigure { IsClosed = false, IsFilled = false };
            double X(double ms) => 4 + (ms - start) / Math.Max(1, end - start) * Math.Max(0, width - 8);
            double Y(ulong bytes) => 4 + (1 - bytes / 1048576.0 / maximum) * Math.Max(0, height - 8);
            var previous = observations[0];
            figure.StartPoint = new Point(X(previous.Milliseconds), Y(previous.Bytes));
            foreach (var point in observations.Skip(1))
            {
                figure.Segments.Add(new LineSegment { Point = new Point(X(point.Milliseconds), Y(previous.Bytes)) });
                figure.Segments.Add(new LineSegment { Point = new Point(X(point.Milliseconds), Y(point.Bytes)) });
                previous = point;
            }
            figure.Segments.Add(new LineSegment { Point = new Point(X(end), Y(previous.Bytes)) });
            geometry.Figures.Add(figure);
            var brush = (Brush)Application.Current.Resources[dashed ? "TextFillColorPrimaryBrush" : "AccentFillColorDefaultBrush"];
            MemoryPlot.Children.Add(new Microsoft.UI.Xaml.Shapes.Path
            {
                Data = geometry, Stroke = brush, StrokeThickness = 2,
                StrokeDashArray = dashed ? new DoubleCollection { 5, 3 } : new DoubleCollection()
            });
            var dot = new Ellipse { Width = 6, Height = 6, Fill = brush };
            Canvas.SetLeft(dot, X(previous.Milliseconds) - 3);
            Canvas.SetTop(dot, Y(previous.Bytes) - 3);
            MemoryPlot.Children.Add(dot);
        }
        AutomationProperties.SetName(MemoryPlot, MemorySummary.Text);
        AutomationProperties.SetHelpText(MemoryPlot, Format("GpuGraphAccessibility", selected.Usage.Count, selected.Budget.Count,
            MemoryStart.Text, MemoryEnd.Text));
        AutomationProperties.SetHelpText(MemorySummary, AutomationProperties.GetHelpText(MemoryPlot));
    }

    private void DrawAttribution(GpuMemorySeries? selected)
    {
        var usage = selected?.Usage.LastOrDefault();
        AttributionPie.Visibility = usage is { Bytes: > 0 } ? Visibility.Visible : Visibility.Collapsed;
        AttributionEmpty.Visibility = AttributionPie.Visibility == Visibility.Visible ? Visibility.Collapsed : Visibility.Visible;
        AttributionSummary.Text = usage is null ? Text("GpuAttributionNoUsage")
            : Format("GpuAttributionTotal", Bytes(usage.Bytes),
                usage.Milliseconds.ToString("N1", CultureInfo.CurrentCulture));
        AttributionEmpty.Text = Text(usage is null ? "GpuAttributionNoUsage" : "GpuAttributionZeroUsage");
        AttributionUnknown.Text = usage is null ? Text("GpuAttributionUnknownMissing")
            : usage.Bytes == 0 ? Text("GpuAttributionUnknownZero")
            : Format("GpuAttributionUnknown", Bytes(usage.Bytes));
        // Allocation size and element links do not establish resident bytes in this process/adapter/segment.
        // Until that attribution is recorded, no allocation can be subtracted from the process usage total.
        AutomationProperties.SetName(AttributionPie, AttributionUnknown.Text);
        AutomationProperties.SetHelpText(AttributionPie, Text("GpuAttributionScope/Text"));
    }

    private void MemorySeries_SelectionChanged(object sender, SelectionChangedEventArgs args) => DrawMemory();
    private void MemoryPlot_SizeChanged(object sender, SizeChangedEventArgs args) => DrawMemory();
    private void Links_SelectionChanged(object sender, SelectionChangedEventArgs args)
    {
        if (!changingSelection) ShowLink(Links.SelectedItem as GpuLinkRow);
    }
    private void Refresh_Click(object sender, RoutedEventArgs args) => _ = RefreshAsync();
    private void ApplyFilter_Click(object sender, RoutedEventArgs args)
    {
        if (!Address(ElementFilter.Text, out var element) || !Address(TextureFilter.Text, out var texture))
        {
            ReadError.Message = Text("GpuInvalidAddress");
            ReadError.IsOpen = true;
            return;
        }
        filter = new(ElementAddress: element, TextureAddress: texture);
        offset = 0;
        revision++;
        read?.Cancel();
        _ = RefreshAsync();
    }
    private static bool Address(string text, out long? address)
    {
        text = text.Trim();
        address = null;
        if (text.Length == 0) return true;
        var hex = text.StartsWith("0x", StringComparison.OrdinalIgnoreCase);
        if (!ulong.TryParse(hex ? text[2..] : text, hex ? NumberStyles.AllowHexSpecifier : NumberStyles.None,
            CultureInfo.InvariantCulture, out var value)) return false;
        address = unchecked((long)value);
        return true;
    }
    private void Previous_Click(object sender, RoutedEventArgs args)
    {
        offset = Math.Max(0, offset - PageSize);
        _ = RefreshAsync();
    }
    private void Next_Click(object sender, RoutedEventArgs args)
    {
        if (offset + PageSize >= total) return;
        offset += PageSize;
        _ = RefreshAsync();
    }
    private void InspectElement_Click(object sender, RoutedEventArgs args)
    {
        if (Links.SelectedItem is GpuLinkRow row && row.Fields.GetValueOrDefault("ElementObjectId") is long id)
            ObjectRequested?.Invoke(this, id);
    }
    private void ShowShared_Click(object sender, RoutedEventArgs args)
    {
        if (Links.SelectedItem is not GpuLinkRow row || row.Fields.GetValueOrDefault("TextureHandle") is not string texture) return;
        ElementFilter.Text = "";
        TextureFilter.Text = texture;
        ApplyFilter_Click(sender, args);
    }
    private void MatchAdapter_Click(object sender, RoutedEventArgs args)
    {
        if (Links.SelectedItem is not GpuLinkRow row || MemorySeries.ItemsSource is not GpuMemoryChoice[] choices) return;
        MemorySeries.SelectedItem = choices.FirstOrDefault(choice =>
            choice.Series.Adapter == row.Fields.GetValueOrDefault("Adapter") as string);
    }
}
