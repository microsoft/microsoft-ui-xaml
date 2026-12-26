using Microsoft.Data.Sqlite;
using WinUIProfiler.Engine.Metrics;
using WinUIProfiler.Engine.Storage;

namespace WinUIProfiler.App.ViewModels;

// Both live charts and opened recordings use the same chart data. A replaced target/file invalidates pending reads
// before clearing the charts, so a previous target's saved window cannot reappear after an asynchronous read.
internal sealed class MetricHistoryViewModel
{
    private int revision;
    private string? path;
    private SessionSource? source;
    private Func<MetricHistory?>? liveHistory;
    private long liveFrequency;
    internal event EventHandler? Changed;
    internal MetricChartData? Data { get; private set; }
    internal SessionMetricWindow? Window { get; private set; }
    internal string? Error { get; private set; }
    internal bool IsSaved => path is not null;
    internal bool IsLoading { get; private set; }
    internal bool CanPrevious => !IsLoading && Window?.HasPrevious is true;
    internal bool CanNext => !IsLoading && Window?.HasNext is true;
    internal string EmptyStateResourceKey => !IsSaved ? "Waiting" :
        IsLoading ? "MetricsLoading" : Error is not null ? "MetricsReadFailed" :
        Window is null ? "MetricsNotRecorded" : "MetricsNoRetainedSamples";

    internal void SetSource(SessionSource source, Func<MetricHistory?> history, long frequency)
    {
        if (this.source is not null) this.source.Changed -= Source_Changed;
        this.source = source;
        liveHistory = history;
        liveFrequency = frequency;
        source.Changed += Source_Changed;
        Source_Changed(source, EventArgs.Empty);
    }

    private void Source_Changed(object? sender, EventArgs args)
    {
        if (source?.Path is not { } file)
            ShowLive(null, liveFrequency);
        else if (source.Live)
            ShowLive(liveHistory?.Invoke(), liveFrequency);
        else
            _ = OpenAsync(file);
    }

    internal void ShowLive(MetricHistory? history, long frequency)
    {
        revision++;
        path = null;
        Window = null;
        Error = null;
        IsLoading = false;
        Data = MetricChartData.FromHistory(history, frequency);
        Changed?.Invoke(this, EventArgs.Empty);
    }

    internal Task OpenAsync(string file) => LoadAsync(file, null, null);
    internal Task PreviousAsync() => CanPrevious ? LoadAsync(path!, null, Window!.FirstSampleId) : Task.CompletedTask;
    internal Task NextAsync() => CanNext ? LoadAsync(path!, Window!.LastSampleId, null) : Task.CompletedTask;
    internal Task LatestAsync() => IsSaved && !IsLoading ? OpenAsync(path!) : Task.CompletedTask;

    private async Task LoadAsync(string file, long? after, long? before)
    {
        var current = ++revision;
        path = file;
        Data = null;
        Window = null;
        Error = null;
        IsLoading = true;
        Changed?.Invoke(this, EventArgs.Empty);
        try
        {
            var window = await Task.Run(() => SessionFile.ReadMetricWindow(file, after, before));
            if (current != revision) return;
            Window = window;
            Data = window is null ? null : MetricChartData.FromWindow(window);
        }
        catch (Exception error) when (error is IOException or InvalidDataException or UnauthorizedAccessException or SqliteException or
            ArgumentException or FormatException or OverflowException)
        {
            if (current != revision) return;
            Error = error.Message;
        }
        finally
        {
            if (current == revision)
            {
                IsLoading = false;
                Changed?.Invoke(this, EventArgs.Empty);
            }
        }
    }
}
