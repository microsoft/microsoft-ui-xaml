using WinUIProfiler.Engine.Metrics;
using WinUIProfiler.Engine.Storage;

namespace WinUIProfiler.App.ViewModels;

internal sealed record MetricChartData(IReadOnlyList<MetricSeries> Series, long QpcFrequency, long TotalSamples,
    long FirstTimestampQpc, long? WindowStartQpc = null)
{
    internal static MetricChartData? FromHistory(MetricHistory? history, long frequency) => history is null ? null :
        new(history.Snapshot(), frequency, history.TotalSamples, history.FirstTimestampQpc ?? 0);

    internal static MetricChartData FromWindow(SessionMetricWindow window) =>
        new(window.Series, window.Info.QpcFrequency, window.Info.TotalSamples, window.Info.FirstTimestampQpc, window.StartQpc);

    internal IReadOnlyList<MetricSeries> ForChart(bool percent) => Series.Where(series => series.IsPercent == percent).ToArray();

    internal MetricChartLayout Layout(bool percent) =>
        MetricChartLayout.Create(ForChart(percent), percent, FirstTimestampQpc, QpcFrequency, WindowStartQpc);

    internal static bool StartsSegment(MetricPoint point, MetricPoint? previous, long frequency) =>
        previous?.Value is null || point.TimestampQpc - previous.TimestampQpc >
            frequency * MetricHistory.SamplingInterval.TotalSeconds * 3;
}
