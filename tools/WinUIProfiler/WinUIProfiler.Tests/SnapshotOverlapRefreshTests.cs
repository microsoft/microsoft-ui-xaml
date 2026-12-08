using System.Collections.Concurrent;
using System.Threading.Channels;
using WinUIProfiler.App.ViewModels;
using WinUIProfiler.Engine.Storage;

internal static class SnapshotOverlapRefreshTests
{
    internal static async Task RunAsync()
    {
        var requests = Channel.CreateUnbounded<PendingRead>();
        var model = new SnapshotOverlapViewModel((path, frame, region, token) =>
        {
            var request = new PendingRead(path, frame, region, token);
            if (!requests.Writer.TryWrite(request)) throw new InvalidOperationException("The read queue is closed.");
            return request.Result.Task;
        });
        var changes = new ConcurrentQueue<SnapshotOverlapResult?>();
        model.Changed += (_, _) => changes.Enqueue(model.Result);
        async Task<PendingRead> NextAsync() =>
            await requests.Reader.ReadAsync().AsTask().WaitAsync(TimeSpan.FromSeconds(5));

        var selecting = model.SelectAsync("first.sqlite", 1, null);
        var initial = await NextAsync();
        initial.Result.SetResult(Result("initial"));
        await selecting.WaitAsync(TimeSpan.FromSeconds(5));
        changes.Clear();

        var refreshing = model.RefreshAsync();
        var slow = await NextAsync();
        Check(model.Result?.Note == "initial" && changes.IsEmpty && !slow.Token.IsCancellationRequested,
            "A slow same-selection refresh must keep the current evidence visible.");
        var finalRefresh = model.RefreshAsync();
        var sameFileReopened = model.SelectAsync("first.sqlite", 1, null);
        Check(ReferenceEquals(refreshing, finalRefresh) && ReferenceEquals(refreshing, sameFileReopened) &&
            !slow.Token.IsCancellationRequested && changes.IsEmpty,
            "Periodic, final and same-file requests must coalesce without canceling or hiding the active read.");
        slow.Result.SetResult(Result("intermediate"));
        var followup = await NextAsync();
        Check(model.Result?.Note == "intermediate" && !requests.Reader.TryRead(out _) &&
            changes.All(result => result is not null),
            "A refresh requested during a read must run afterward, preserving evidence throughout.");
        followup.Result.SetResult(Result("final capture"));
        await refreshing.WaitAsync(TimeSpan.FromSeconds(5));
        Check(model.Result?.Note == "final capture" && !requests.Reader.TryRead(out _),
            "The final saved capture must appear without another timer tick, with no redundant reads.");

        var oldSelection = model.RefreshAsync();
        var stale = await NextAsync();
        _ = model.RefreshAsync();
        var newSelection = model.SelectAsync("second.sqlite", null, 2);
        var current = await NextAsync();
        Check(stale.Token.IsCancellationRequested && model.Result is null &&
            current is { Path: "second.sqlite", FrameId: null, RegionId: 2 },
            "Changing file or interval must clear old evidence and cancel its read.");
        current.Result.SetResult(Result("new selection"));
        await newSelection.WaitAsync(TimeSpan.FromSeconds(5));
        stale.Result.SetResult(Result("stale selection"));
        await oldSelection.WaitAsync(TimeSpan.FromSeconds(5));
        Check(model.Result?.Note == "new selection" && !requests.Reader.TryRead(out _),
            "An old completion must not overwrite the new selection or replay its queued refresh.");

        var failed = model.RefreshAsync();
        var invalid = await NextAsync();
        invalid.Result.SetException(new InvalidDataException("Malformed snapshot evidence."));
        await failed.WaitAsync(TimeSpan.FromSeconds(5));
        Check(model.Error is InvalidDataException && model.Result is null,
            "A failed refresh must surface its error rather than present stale evidence as current.");
        var recovery = model.RefreshAsync();
        var recovered = await NextAsync();
        recovered.Result.SetResult(Result("recovered"));
        await recovery.WaitAsync(TimeSpan.FromSeconds(5));
        Check(model.Error is null && model.Result?.Note == "recovered",
            "A successful subsequent read must clear the old error.");

        var clearing = model.RefreshAsync();
        var removed = await NextAsync();
        await model.SelectAsync(null, null, null);
        Check(model.Result is null && removed.Token.IsCancellationRequested,
            "Clearing the selection must cancel its pending read and hide its evidence.");
        removed.Result.SetResult(Result("cleared selection"));
        await clearing.WaitAsync(TimeSpan.FromSeconds(5));
        Check(model.Result is null, "A cleared selection must not regain stale evidence.");
        Console.WriteLine("Passed: stable overlap evidence, coalesced final refresh, same-file reopen and stale-selection cancellation.");
    }

    private static SnapshotOverlapResult Result(string note) => new("available", 0, 10, 1000, 1, [], note);
    private static void Check(bool condition, string message)
    {
        if (!condition) throw new InvalidOperationException(message);
    }

    private sealed record PendingRead(string Path, long? FrameId, long? RegionId, CancellationToken Token)
    {
        public TaskCompletionSource<SnapshotOverlapResult> Result { get; } =
            new(TaskCreationOptions.RunContinuationsAsynchronously);
    }
}
