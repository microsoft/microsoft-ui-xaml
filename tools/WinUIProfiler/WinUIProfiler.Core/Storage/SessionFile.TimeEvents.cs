// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using WinUIProfiler.Engine.Events;

namespace WinUIProfiler.Engine.Storage;

public static partial class SessionFile
{
    // Delivers the events in a part of the recording, one thread's or all threads', as ReadFrameEvents does a tick's. Like
    // an InterestingRow's events, they leave out the kernel's DLL events, which the DllLoads view has.
    public static long ReadTimeEvents(string path, SessionTimeRange range, int? threadId, string? bucket, string? filter,
        int offset, int count, Action<ProfilerEvent, string, IReadOnlyList<ObjectMention>> sink,
        CancellationToken cancellationToken = default) =>
        ReadScopedEvents(path, (startQpc, frequency) => TimeScope(range, threadId, startQpc, frequency), bucket, filter,
            offset, count, sink, cancellationToken);

    // How many events ReadTimeEvents would deliver without a page.
    public static long CountTimeEvents(string path, SessionTimeRange range, int? threadId, string? bucket, string? filter)
    {
        var info = ReadInfo(path);
        return CountScopedEvents(path, TimeScope(range, threadId, info.StartQpc.GetValueOrDefault(), info.QpcFrequency), bucket, filter);
    }

    private static EventScope TimeScope(SessionTimeRange range, int? threadId, long startQpc, long frequency)
    {
        var (first, last) = range.ToQpc(startQpc, frequency);
        // A thread's events are found by their times in an index, and then sorted. Without a range, the file's order is
        // faster: it needs no sorting, so a page is read without all of the thread's events.
        var thread = threadId is null ? "" : range.IsWhole ? "+d.ThreadId = $thread AND " : "d.ThreadId = $thread AND ";
        return new("EventDetails d", $"{thread}d.Qpc BETWEEN $first AND $last AND {NoDllEvents}",
            [("$first", first), ("$last", last), ("$thread", threadId)]);
    }
}
