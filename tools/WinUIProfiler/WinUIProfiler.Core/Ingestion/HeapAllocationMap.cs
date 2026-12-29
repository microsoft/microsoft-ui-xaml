// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using WinUIProfiler.Engine.Target;

namespace WinUIProfiler.Engine.Ingestion;

// The live heap blocks of a process and the call stack of each, kept up to date from allocation and free events.
// ETW delivers events late. So the map as of one moment, the moment the target was suspended, is made like this:
// Hold() before the walk keeps new events aside, and Take(qpc) after it applies those up to qpc, copies, then applies the rest.
internal sealed class HeapAllocationMap(int maximumBlocks = HeapAllocationMap.DefaultMaximumBlocks)
{
    internal const int DefaultMaximumBlocks = 2_000_000;
    private const int MaximumHeldEvents = 4_000_000;
    private const ulong FirstKernelAddress = 0x8000_0000_0000_0000;

    private sealed class CallStack(ulong[] frames)
    {
        internal readonly ulong[] Frames = frames;
        internal int Users;
    }

    private sealed class FrameComparer : IEqualityComparer<ulong[]>
    {
        public bool Equals(ulong[]? left, ulong[]? right) => left.AsSpan().SequenceEqual(right);
        public int GetHashCode(ulong[] frames)
        {
            var hash = new HashCode();
            foreach (var frame in frames) hash.Add(frame);
            return hash.ToHashCode();
        }
    }

    private struct Block
    {
        internal ulong Bytes;
        internal long Qpc;
        internal CallStack? Stack;
    }

    private enum Change
    {
        Allocate, Free, Stack
    }

    private readonly record struct Event(Change Change, long Qpc, int Thread, ulong Address, ulong Bytes, ulong[]? Frames);

    private readonly object gate = new();
    private readonly Dictionary<ulong, Block> blocks = [];
    private readonly Dictionary<ulong[], CallStack> stacks = new(new FrameComparer());
    // Allocations whose stack has not arrived; each stack event names the thread and time of its allocation.
    private readonly Dictionary<(int Thread, long Qpc), ulong> waiting = [];
    private readonly Queue<(int Thread, long Qpc)> waitingOrder = [];
    private readonly List<Event> held = [];
    private bool holding;

    internal string? Problem { get; private set; }
    internal long LatestQpc { get; private set; }
    internal long Events { get; private set; }
    internal int StackCount { get { lock (gate) return stacks.Count; } }

    internal void Allocated(int thread, long qpc, ulong address, ulong bytes) => Post(new(Change.Allocate, qpc, thread, address, bytes, null));
    internal void Freed(long qpc, ulong address) => Post(new(Change.Free, qpc, 0, address, 0, null));

    // qpc is the time of the allocation the stack belongs to, not of the stack event.
    internal void Stack(int thread, long qpc, ulong[] frames) => Post(new(Change.Stack, qpc, thread, 0, 0, frames));

    internal void Hold()
    {
        lock (gate) holding = true;
    }

    internal HeapStackSnapshot Take(long qpc, long eventsLost)
    {
        lock (gate)
        {
            foreach (var item in held)
                if (item.Qpc <= qpc) Apply(item);
            var ids = new Dictionary<CallStack, int>(ReferenceEqualityComparer.Instance);
            var frames = new List<ulong[]>();
            var copy = new Dictionary<ulong, HeapStackBlock>(blocks.Count);
            foreach (var (address, block) in blocks)
            {
                var id = HeapStackBlock.NoStack;
                if (block.Stack is { } stack && !ids.TryGetValue(stack, out id))
                {
                    id = frames.Count;
                    ids.Add(stack, id);
                    frames.Add(stack.Frames);
                }

                copy.Add(address, new(block.Bytes, id));
            }

            foreach (var item in held)
                if (item.Qpc > qpc) Apply(item);
            held.Clear();
            Release();
            return new(copy, frames, eventsLost, Problem);
        }
    }

    // Ends Hold(). Events still held, because the walk failed or was cancelled, are applied so that the map stays right.
    internal void Release()
    {
        lock (gate)
        {
            foreach (var item in held)
                if (Problem is null) Apply(item);
            held.Clear();
            held.TrimExcess();
            holding = false;
        }
    }

    private void Post(in Event item)
    {
        lock (gate)
        {
            Events++;
            if (item.Change != Change.Stack && item.Qpc > LatestQpc) LatestQpc = item.Qpc;
            if (Problem is not null) return;
            if (!holding) Apply(item);
            else if (held.Count < MaximumHeldEvents) held.Add(item);
            else Stop("Too many heap events arrived during the memory walk.");
        }
    }

    private void Apply(in Event item)
    {
        switch (item.Change)
        {
            case Change.Allocate:
                Remove(item.Address);
                if (blocks.Count >= maximumBlocks)
                {
                    Stop($"The app has more than {maximumBlocks:N0} live heap blocks, too many to follow.");
                    return;
                }

                blocks.Add(item.Address, new() { Bytes = item.Bytes, Qpc = item.Qpc });
                if (waiting.TryAdd((item.Thread, item.Qpc), item.Address)) waitingOrder.Enqueue((item.Thread, item.Qpc));
                else waiting[(item.Thread, item.Qpc)] = item.Address;
                // Stacks follow their allocation closely; one that is this late was lost.
                while (waitingOrder.Count > 65_536) waiting.Remove(waitingOrder.Dequeue());
                break;
            case Change.Free:
                Remove(item.Address);
                break;
            default:
                // The kernel part of a stack arrives as an event of its own.
                if (item.Frames is not { Length: > 0 } || item.Frames[0] >= FirstKernelAddress) return;
                if (!waiting.Remove((item.Thread, item.Qpc), out var address) || !blocks.TryGetValue(address, out var block) || block.Qpc != item.Qpc) return;
                if (!stacks.TryGetValue(item.Frames, out var stack)) stacks.Add(item.Frames, stack = new(item.Frames));
                stack.Users++;
                block.Stack = stack;
                blocks[address] = block;
                break;
        }
    }

    private void Remove(ulong address)
    {
        if (blocks.Remove(address, out var block) && block.Stack is { } stack && --stack.Users == 0) stacks.Remove(stack.Frames);
    }

    private void Stop(string problem) => Problem ??= problem;
}