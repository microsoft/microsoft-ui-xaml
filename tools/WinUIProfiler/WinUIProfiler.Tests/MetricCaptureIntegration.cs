// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Diagnostics;
using System.Runtime.Versioning;
using System.Text.Json;
using WinUIProfiler.App.ViewModels;
using WinUIProfiler.Engine.Metrics;
using WinUIProfiler.Engine.Target;

[SupportedOSPlatform("windows")]
internal static class MetricCaptureIntegration
{
    // Explicit, interactive-desktop smoke: launch one real WinUI target through the normal TAP connection,
    // acquire beyond the display ring, disconnect and reopen through the same selected-source path as the app.
    internal static async Task RunAsync(string executable, string payloadDirectory, string artifactDirectory)
    {
        Directory.CreateDirectory(artifactDirectory);
        using var timeout = new CancellationTokenSource(TimeSpan.FromMinutes(5));
        TargetConnection? connection = null;
        Process? ownedTarget = null;
        try
        {
            connection = await TargetConnection.ConnectAsync(new(TargetLaunchKind.Unpackaged, executable, "",
                Path.GetDirectoryName(executable), payloadDirectory, true, SessionDirectory: artifactDirectory),
                new Progress<ConnectionProgress>(progress => Console.WriteLine($"{progress.State}: {progress.Detail}")), timeout.Token);
            var scope = connection.Scope ?? throw new InvalidOperationException("The real target has no authenticated scope.");
            ownedTarget = Process.GetProcessById(checked((int)scope.Process.ProcessId));
            var path = connection.Recording?.Path ?? throw new InvalidOperationException(
                $"The real target did not create a recording: {connection.RecordingError ?? connection.EtwError}");
            var source = new SessionSource();
            var viewer = new MetricHistoryViewModel();
            viewer.SetSource(source, () => connection.History, Stopwatch.Frequency);
            source.ShowRecording(path, connected: true);
            Check(!viewer.IsSaved, "The selected source follows the real live sampler.");
            var capture = Task.Delay(TimeSpan.FromSeconds(MetricHistory.WindowSeconds + 3), timeout.Token);
            Check(await Task.WhenAny(capture, connection.Completion) == capture, "The real target remains connected throughout capture.");
            await capture;
            var history = connection.History!;
            Check(history.TotalSamples > 0 && history.Snapshot().All(series => series.Points.Count is > 0 and <= MetricHistory.MaximumPoints &&
                series.Points[0].TimestampQpc > history.FirstTimestampQpc),
                "The real native sampler acquired beyond the bounded live display ring.");
            await connection.DisposeAsync();
            var total = history.TotalSamples;
            Check(connection.Failure is null && connection.RecordingError is null, "The actual connection closes and flushes its writer.");
            source.ShowRecording(path, connected: false);
            while (viewer.IsLoading) await Task.Delay(10, timeout.Token);
            Check(viewer.Error is null && viewer.Window?.Info.Process == scope.Process &&
                viewer.Window.Info.TotalSamples == total && viewer.CanPrevious,
                "Closing the selected live source reopens the saved target identity and all acquired readings.");
            await viewer.PreviousAsync();
            Check(viewer.Error is null && !viewer.CanPrevious && viewer.CanNext &&
                viewer.Window!.Series.All(series => series.Points[0].TimestampQpc == history.FirstTimestampQpc),
                "The first native acquisition, expired from the live display, remains accessible in the saved charts.");
            await viewer.LatestAsync();
            var window = viewer.Window!;
            var evidence = new
            {
                recording = path, target = executable, process = scope.Process, totalSamples = total,
                livePoints = history.Snapshot()[0].Points.Count,
                firstAcquisitionQpc = history.FirstTimestampQpc, savedFrequency = window.Info.QpcFrequency,
                earlierRetainedWindowVerified = true,
                series = window.Series.Select(series => new
                {
                    metric = series.Metric.ToString(), points = series.Points.Count,
                    measured = series.Points.Count(point => point.Value is not null),
                    gaps = series.Points.Count(point => point.Value is null),
                    sources = series.Points.Select(point => point.Source).Distinct(),
                    reasons = series.Points.Where(point => point.Value is null).Select(point => point.UnavailableReason).Distinct()
                })
            };
            await File.WriteAllTextAsync(Path.Combine(artifactDirectory, "metric-capture-evidence.json"),
                JsonSerializer.Serialize(evidence, new JsonSerializerOptions { WriteIndented = true }), timeout.Token);
            Console.WriteLine($"Passed: real WinUI authenticated capture, {total} acquisitions, close, selected-source reopen and earlier-window navigation. Evidence: {artifactDirectory}");
        }
        finally
        {
            try
            {
                if (connection is not null) await connection.DisposeAsync();
            }
            finally
            {
                // Only the process created by this invocation, and only while its creation identity still matches.
                using (ownedTarget)
                {
                    if (ownedTarget is not null && !ownedTarget.HasExited && ownedTarget.StartTime.ToUniversalTime().ToFileTimeUtc() ==
                        connection!.Scope!.Process.CreationTimeFileTime)
                    {
                        ownedTarget.CloseMainWindow();
                        using var close = new CancellationTokenSource(TimeSpan.FromSeconds(10));
                        try { await ownedTarget.WaitForExitAsync(close.Token); }
                        catch (OperationCanceledException) { ownedTarget.Kill(); await ownedTarget.WaitForExitAsync(); }
                    }
                }
            }
        }
    }

    private static void Check(bool condition, string message)
    {
        if (!condition) throw new InvalidOperationException(message);
    }
}
