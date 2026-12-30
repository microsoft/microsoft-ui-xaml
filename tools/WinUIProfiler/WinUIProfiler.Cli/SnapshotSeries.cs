// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Diagnostics;
using System.Globalization;
using WinUIProfiler.Contracts;

namespace WinUIProfiler.Cli;

// The snapshots of `snapshot capture --count N --interval SECONDS`: all over one connection, each in its own file.
internal sealed record SnapshotSeries(int Count, TimeSpan Interval)
{
    // Null without --count: one snapshot, as before.
    internal static SnapshotSeries? Parse(CommandArguments options)
    {
        if (!options.Has("--count"))
        {
            return options.Has("--interval") ? throw new ArgumentException("--interval needs --count.") : null;
        }

        var count = options.Integer("--count", 1, 1, 1000);
        if (options.Get("--interval") is not { } text)
        {
            return count == 1 ? new(1, TimeSpan.Zero) : throw new ArgumentException("--count needs --interval SECONDS.");
        }

        return double.TryParse(text, NumberStyles.Float, CultureInfo.InvariantCulture, out var seconds) && seconds is >= 1 and <= 3600
            ? new(count, TimeSpan.FromSeconds(seconds))
            : throw new ArgumentException("--interval requires seconds between 1 and 3600.");
    }

    // NEW.json, NEW-2.json, NEW-3.json and so on.
    internal static string PathFor(string output, int number) => number == 1 ? output
        : Path.Combine(Path.GetDirectoryName(output) ?? "", string.Create(CultureInfo.InvariantCulture,
            $"{Path.GetFileNameWithoutExtension(output)}-{number}{Path.GetExtension(output)}"));

    // Checked before connecting, so a long series doesn't stop at a file that was there all the time.
    internal void RequireNewFiles(string output)
    {
        for (var number = 2; number <= Count; number++)
        {
            var path = PathFor(output, number);
            if (File.Exists(path) || Directory.Exists(path))
            {
                throw new ArgumentException($"--count needs new JSON files, but this one exists: {path}");
            }
        }
    }

    // Takes the snapshots after the first. The interval is from the start of one to the start of the next; a snapshot
    // that takes longer delays the others, and none is left out.
    internal async Task ContinueAsync(SavedTreeSnapshot previous, Func<Task<SavedTreeSnapshot>> capture,
        LiveCommands.ILiveConnection connection, CancellationToken token)
    {
        for (var taken = 1; taken < Count; taken++)
        {
            // The target's snapshot times are on this computer's clock too.
            var wait = previous.StartQpc is { } start ? Interval - Stopwatch.GetElapsedTime(start) : Interval;
            if (wait > TimeSpan.Zero)
            {
                using var stop = CancellationTokenSource.CreateLinkedTokenSource(token);
                await Task.WhenAny(connection.Completion, Task.Delay(wait, stop.Token)).ConfigureAwait(false);
                await stop.CancelAsync().ConfigureAwait(false);
            }

            token.ThrowIfCancellationRequested();
            if (connection.Completion.IsCompleted)
            {
                throw new IOException($"The connection ended after {taken} of {Count} snapshots. {connection.Detail}");
            }

            previous = await capture().ConfigureAwait(false);
        }
    }
}
