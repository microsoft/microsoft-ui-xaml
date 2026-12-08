using WinUIProfiler.Engine.Storage;

namespace WinUIProfiler.App.ViewModels;

public sealed class SnapshotOverlapViewModel
{
    private sealed record Selection(string Path, long? FrameId, long? RegionId);
    private sealed class Read(Selection selection)
    {
        public Selection Selection { get; } = selection;
        public CancellationTokenSource Cancellation { get; } = new();
        public TaskCompletionSource Completion { get; } = new(TaskCreationOptions.RunContinuationsAsynchronously);
        public bool Again { get; set; }
    }

    private readonly Func<string, long?, long?, CancellationToken, Task<SnapshotOverlapResult>> load;
    private Selection? selection;
    private Read? active;

    public SnapshotOverlapViewModel(
        Func<string, long?, long?, CancellationToken, Task<SnapshotOverlapResult>>? load = null) =>
        this.load = load ?? ((path, frame, region, token) =>
            Task.Run(() => SessionFile.ReadSnapshotOverlap(path, frame, region, token), token));

    public event EventHandler? Changed;
    public SnapshotOverlapResult? Result { get; private set; }
    public Exception? Error { get; private set; }

    public Task SelectAsync(string? path, long? frameId, long? regionId)
    {
        var next = path is not null && (frameId is null) != (regionId is null)
            ? new Selection(path, frameId, regionId) : null;
        if (next == selection) return RefreshAsync();
        selection = next;
        active?.Cancellation.Cancel();
        active = null;
        Result = null;
        Error = null;
        Changed?.Invoke(this, EventArgs.Empty);
        return RefreshAsync();
    }

    public Task RefreshAsync()
    {
        if (selection is null) return Task.CompletedTask;
        if (active is { } pending)
        {
            pending.Again = true;
            return pending.Completion.Task;
        }

        var read = new Read(selection);
        active = read;
        _ = LoadAsync(read);
        return read.Completion.Task;
    }

    private async Task LoadAsync(Read read)
    {
        try
        {
            do
            {
                read.Again = false;
                var target = read.Selection;
                var result = await load(target.Path, target.FrameId, target.RegionId, read.Cancellation.Token);
                if (!ReferenceEquals(active, read) || read.Cancellation.IsCancellationRequested) return;
                Result = result;
                Error = null;
                Changed?.Invoke(this, EventArgs.Empty);
            } while (read.Again);
        }
        catch (OperationCanceledException) when (read.Cancellation.IsCancellationRequested) { }
        catch (Exception error) when (error is not OutOfMemoryException)
        {
            if (ReferenceEquals(active, read))
            {
                Result = null;
                Error = error;
                Changed?.Invoke(this, EventArgs.Empty);
            }
        }
        finally
        {
            if (ReferenceEquals(active, read)) active = null;
            read.Cancellation.Dispose();
            read.Completion.TrySetResult();
        }
    }
}
