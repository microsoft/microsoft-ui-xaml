// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using WinUIProfiler.Engine.Ingestion;

namespace WinUIProfiler.Engine.Target;

// One DLL's answer to a request for its objects.
internal sealed record MemoryRundown(string Producer, uint Layer, bool Complete, uint Targets, int Ends, long Objects, long DurationTicks,
    IReadOnlyList<MemoryRundownTarget> Answers);

// One thread or device of a DLL. Ticks is how long the answer kept its thread busy, or null when its start or end is missing.
internal sealed record MemoryRundownTarget(ulong Id, uint ThreadId, long Objects, long? Ticks, uint? Status);

// The objects of all DLLs, joined by their IDs, which are addresses.
internal sealed record MemoryObjectGraph(IReadOnlyList<MemoryRundown> Rundowns, IReadOnlyList<string> Notes,
    IReadOnlyDictionary<ulong, (MemoryMapObject Object, uint Layer)> Objects,
    IReadOnlyDictionary<ulong, IReadOnlyDictionary<ulong, MemoryMapBlock>> Blocks, // by address, then by the object that declared it
    IReadOnlyCollection<(ulong From, ulong To, uint Kind, bool Owns)> Links,
    IReadOnlyDictionary<ulong, MemoryMapTexture> Textures,
    int DroppedLinks) // led to something that is gone, has a new object at its address, or that two DLLs describe differently
{
    // By ID. Empty when the compositor didn't report how much of its atlases is in use.
    internal IReadOnlyDictionary<ulong, MemoryMapAtlas> Atlases { get; init; } = new Dictionary<ulong, MemoryMapAtlas>();

    internal bool Complete => Rundowns.All(rundown => rundown.Complete) && Notes.Count == 0;
}

// Turns the events of one process into a graph. Whatever arrived is kept, but any gap makes the result partial and has a note.
internal static class MemoryMapAssembler
{
    // tagged: the DLLs in the process that must answer. problem: why reading ended early, if it did.
    internal static MemoryObjectGraph Assemble(IEnumerable<MemoryMapEvent> events, IReadOnlyCollection<string> tagged, long request,
        string? problem = null, CancellationToken token = default)
    {
        var all = events.ToArray();
        var notes = new List<string>();
        var (chosen, refused) = Choose(all, request);
        var rundowns = new List<MemoryRundown>();
        var objects = new Dictionary<ulong, (MemoryMapObject Object, uint Layer)>();
        var starts = new Dictionary<(ulong Rundown, ulong Target), long>();
        var blocks = new Dictionary<ulong, IReadOnlyDictionary<ulong, MemoryMapBlock>>();
        var links = new Dictionary<(ulong From, ulong To, uint Kind, bool Owns), long>(); // with the time of the last report
        var textures = new Dictionary<ulong, MemoryMapTexture>();
        var atlases = new Dictionary<ulong, MemoryMapAtlas>();
        var byRundown = all.ToLookup(RundownOf);
        var replaced = FindReplaced(all, chosen.Values, request);
        foreach (var announce in chosen.Values)
        {
            var ends = new Dictionary<ulong, MemoryMapEnd>();
            var repeated = new HashSet<ulong>();
            var outside = new HashSet<ulong>();
            var counts = new Dictionary<ulong, (uint Objects, uint Blocks, uint Links, uint Textures)>();
            var threads = new Dictionary<ulong, uint>();
            // A process can send any number of starts and ends, so only the last start and the first end of each target are kept.
            var begun = new Dictionary<ulong, long>();
            var ended = new Dictionary<ulong, long>();
            foreach (var item in byRundown[announce.RundownId])
            {
                if (item is MemoryMapStart start) begun[start.TargetId] = Math.Max(start.Time, begun.GetValueOrDefault(start.TargetId, long.MinValue));
                else if (item is MemoryMapEnd end) ended[end.TargetId] = Math.Min(end.Time, ended.GetValueOrDefault(end.TargetId, long.MaxValue));
            }

            foreach (var item in byRundown[announce.RundownId])
            {
                token.ThrowIfCancellationRequested();
                if (TargetOf(item) is { } sender && IsOutside(sender, item.Time)) outside.Add(sender);
                switch (item)
                {
                    case MemoryMapStart value:
                        Count(value.TargetId, count => count);
                        if (!starts.TryAdd((value.RundownId, value.TargetId), value.Time)) repeated.Add(value.TargetId);
                        threads.TryAdd(value.TargetId, value.ThreadId);
                        break;
                    case MemoryMapObject value:
                        Count(value.TargetId, count => count with { Objects = count.Objects + 1 });
                        // Two DLLs can report one texture, or an old and a new object at the same address. The latest report counts, here and below.
                        if (!objects.TryAdd(value.ObjectId, (value, announce.Layer)) && objects[value.ObjectId].Object is var other && value.Time > other.Time &&
                            ((value.Kind == MemoryMap.TextureKind && other.Kind == MemoryMap.TextureKind) || replaced.GetValueOrDefault(value.ObjectId, long.MinValue) > other.Time))
                        {
                            objects[value.ObjectId] = (value, announce.Layer);
                        }

                        break;
                    case MemoryMapBlock value:
                        Count(value.TargetId, count => count with { Blocks = count.Blocks + 1 });
                        if (!blocks.TryGetValue(value.Address, out var declared)) blocks.Add(value.Address, declared = new Dictionary<ulong, MemoryMapBlock>());
                        if (!declared.TryGetValue(value.ObjectId, out var earlier) || value.Time >= earlier.Time) ((Dictionary<ulong, MemoryMapBlock>)declared)[value.ObjectId] = value;
                        break;
                    case MemoryMapLink value:
                        Count(value.TargetId, count => count with { Links = count.Links + 1 });
                        var key = (value.FromId, value.ToId, value.Kind, value.Owns);
                        links[key] = Math.Max(value.Time, links.GetValueOrDefault(key, long.MinValue));
                        break;
                    case MemoryMapTexture value:
                        Count(value.TargetId, count => count with { Textures = count.Textures + 1 });
                        if (!textures.TryGetValue(value.TextureId, out var described) || value.Time >= described.Time) textures[value.TextureId] = value;
                        break;
                    case MemoryMapAtlas value: // not among the counts at the end
                        if (!atlases.TryGetValue(value.AtlasId, out var measured) || value.Time >= measured.Time) atlases[value.AtlasId] = value;
                        break;
                    case MemoryMapEnd value:
                        if (!ends.TryAdd(value.TargetId, value)) repeated.Add(value.TargetId);
                        if (value.Time < begun.GetValueOrDefault(value.TargetId, long.MinValue)) outside.Add(value.TargetId);
                        break;
                }
            }

            void Count(ulong target, Func<(uint Objects, uint Blocks, uint Links, uint Textures), (uint, uint, uint, uint)> add) =>
                counts[target] = add(counts.GetValueOrDefault(target));

            // What a target sends before its start or after its end isn't in the counts at its end, and could hide that something was lost.
            bool IsOutside(ulong target, long time) => time < begun.GetValueOrDefault(target, long.MinValue) || time > ended.GetValueOrDefault(target, long.MaxValue);

            var complete = true;
            void Problem(string text)
            {
                complete = false;
                notes.Add($"{announce.Producer}: {text}");
            }

            var missing = Math.Max(0, (long)announce.Targets - ends.Count);
            if (missing != 0) Problem(string.Create(CultureInfo.InvariantCulture, $"{missing} of {announce.Targets} targets did not answer"));
            // Targets that sent something without being among those announced or missing.
            var extra = counts.Keys.Union(ends.Keys).LongCount() - missing - Math.Min(ends.Count, announce.Targets);
            if (extra > 0) Problem(string.Create(CultureInfo.InvariantCulture, $"{extra} more targets than announced"));
            foreach (var end in ends.Values)
            {
                if (repeated.Contains(end.TargetId)) Problem(string.Create(CultureInfo.InvariantCulture, $"target {end.TargetId} answered more than once"));
                else if (end.Status != 0) Problem(string.Create(CultureInfo.InvariantCulture, $"target {end.TargetId} ended with status {end.Status}"));
                else if (outside.Contains(end.TargetId) || !starts.ContainsKey((end.RundownId, end.TargetId)) || counts.GetValueOrDefault(end.TargetId) != (end.Objects, end.Blocks, end.Links, end.Textures))
                {
                    Problem(string.Create(CultureInfo.InvariantCulture, $"target {end.TargetId} lost events"));
                }
            }

            rundowns.Add(new(announce.Producer, announce.Layer, complete, announce.Targets, ends.Count, counts.Values.Sum(count => (long)count.Objects),
                (ends.Count == 0 ? announce.Time : ends.Values.Max(end => end.Time)) - announce.Time,
                [.. counts.Keys.Union(ends.Keys).Order().Select(Answer)]));

            MemoryRundownTarget Answer(ulong target)
            {
                var end = ends.GetValueOrDefault(target);
                return new(target, threads.GetValueOrDefault(target), counts.GetValueOrDefault(target).Objects,
                    end is not null && starts.TryGetValue((announce.RundownId, target), out var start) && end.Time >= start ? end.Time - start : null, end?.Status);
            }
        }

        foreach (var producer in tagged.Concat(refused.Keys).Distinct(StringComparer.OrdinalIgnoreCase).Where(producer => !chosen.ContainsKey(producer)))
        {
            notes.Add($"{producer}: {refused.GetValueOrDefault(producer, "no answer")}");
            rundowns.Add(new(producer, 0, false, 0, 0, 0, 0, []));
        }

        if (problem is not null) notes.Add(problem);
        var created = FollowTextures(all, request, starts, objects, blocks, textures);
        var conflicts = FindConflicts(all, chosen.Values, created);
        foreach (var (id, time) in replaced) created[id] = Math.Max(time, created.GetValueOrDefault(id, long.MinValue));
        var dropped = DropStale(created, conflicts, objects, links, textures);
        notes.Sort(StringComparer.Ordinal);
        return new([.. rundowns.OrderBy(rundown => rundown.Producer, StringComparer.Ordinal)], notes, objects, blocks, links.Keys, textures, dropped)
        {
            Atlases = atlases.Values.Where(atlas => objects.TryGetValue(atlas.AtlasId, out var found) && found.Object.Kind == MemoryMap.AtlasKind &&
                !conflicts.Contains(atlas.AtlasId) && created.GetValueOrDefault(atlas.AtlasId, long.MinValue) <= atlas.Time).ToDictionary(atlas => atlas.AtlasId)
        };
    }

    // When the textures were destroyed whose address was reported again afterwards. What is there now can be of any kind, and only textures have
    // a create event. A target that started before can still mean the old texture, but not when it reports something else.
    private static Dictionary<ulong, long> FindReplaced(MemoryMapEvent[] events, IEnumerable<MemoryMapAnnounce> chosen, long request)
    {
        var destroyed = new Dictionary<ulong, long>();
        foreach (var item in events.OfType<MemoryMapTextureDestroy>().Where(item => item.Time >= request))
            destroyed[item.TextureId] = Math.Max(item.Time, destroyed.GetValueOrDefault(item.TextureId, long.MinValue));
        var rundowns = chosen.Select(announce => announce.RundownId).ToHashSet();
        var starts = new Dictionary<(ulong, ulong), long>();
        foreach (var item in events.OfType<MemoryMapStart>()) starts.TryAdd((item.RundownId, item.TargetId), item.Time);
        var replaced = new Dictionary<ulong, long>();
        foreach (var item in events.OfType<MemoryMapObject>())
        {
            if (rundowns.Contains(item.RundownId) && destroyed.TryGetValue(item.ObjectId, out var time) &&
                (item.Kind == MemoryMap.TextureKind ? starts.GetValueOrDefault((item.RundownId, item.TargetId), item.Time) : item.Time) > time)
            {
                replaced[item.ObjectId] = time;
            }
        }

        return replaced;
    }

    // The IDs that two DLLs describe differently, by kind or size. One of them is wrong or means something else, so nothing can be said
    // about who uses it. A report from before the address got a new texture, or lost its old one, is about something else and not compared.
    private static HashSet<ulong> FindConflicts(MemoryMapEvent[] events, IEnumerable<MemoryMapAnnounce> chosen, Dictionary<ulong, long> created)
    {
        var rundowns = chosen.Select(announce => announce.RundownId).ToHashSet();
        var since = new Dictionary<ulong, long>(created);
        foreach (var item in events.OfType<MemoryMapTextureDestroy>()) since[item.TextureId] = Math.Max(item.Time, since.GetValueOrDefault(item.TextureId, long.MinValue));
        var conflicts = new HashSet<ulong>();
        // A kind or size of 0 is one the DLL doesn't know.
        Compare(events.OfType<MemoryMapObject>().Where(item => item.Kind != 0).Select(item => (item.ObjectId, 0UL, item.RundownId, item.Time, item.Kind)));
        Compare(events.OfType<MemoryMapTexture>().Select(item => (item.TextureId, 0UL, item.RundownId, item.Time,
            (item.Width, item.Height, item.Format, item.MipLevels, item.ArraySize, item.SampleCount))));
        Compare(events.OfType<MemoryMapBlock>().Where(item => item.Size != 0).Select(item => (item.ObjectId, item.Address, item.RundownId, item.Time, item.Size)));
        return conflicts;

        void Compare<T>(IEnumerable<(ulong Id, ulong Address, ulong Rundown, long Time, T Value)> reports) where T : IEquatable<T>
        {
            // More than one DLL and more than one value always means that two DLLs differ.
            var seen = new Dictionary<(ulong, ulong), (ulong Rundown, T Value, bool HasOtherRundown, bool HasOtherValue)>();
            foreach (var item in reports)
            {
                if (!rundowns.Contains(item.Rundown) || item.Time < since.GetValueOrDefault(item.Id, long.MinValue)) continue;
                if (!seen.TryGetValue((item.Id, item.Address), out var first)) first = (item.Rundown, item.Value, false, false);
                first = first with
                {
                    HasOtherRundown = first.HasOtherRundown || item.Rundown != first.Rundown,
                    HasOtherValue = first.HasOtherValue || !item.Value.Equals(first.Value)
                };
                seen[(item.Id, item.Address)] = first;
                if (first is { HasOtherRundown: true, HasOtherValue: true }) conflicts.Add(item.Id);
            }
        }
    }

    // The compositor can still name a texture or an atlas after it is gone, and its address can be used again. So what is the same
    // memory as something, or in it, only counts when both were reported too. Any DLL can report them: they share textures.
    private static int DropStale(Dictionary<ulong, long> created, HashSet<ulong> conflicts, Dictionary<ulong, (MemoryMapObject Object, uint Layer)> objects,
        Dictionary<(ulong From, ulong To, uint Kind, bool Owns), long> links, Dictionary<ulong, MemoryMapTexture> textures)
    {
        // What was created after the link was reported is something else at the same address.
        bool IsReused(ulong id, long time) => created.GetValueOrDefault(id, long.MinValue) > time;
        bool IsGone(ulong id, long time) => (!objects.ContainsKey(id) && !textures.ContainsKey(id)) || IsReused(id, time);
        var orphans = textures.Values.Where(texture => texture.OwnerId != 0 && (conflicts.Contains(texture.TextureId) || conflicts.Contains(texture.OwnerId) ||
            IsGone(texture.OwnerId, texture.Time))).ToArray();
        foreach (var texture in orphans) textures[texture.TextureId] = texture with { OwnerId = 0 };
        var stale = links.Where(link => conflicts.Contains(link.Key.From) || conflicts.Contains(link.Key.To) ||
                IsReused(link.Key.From, link.Value) || IsReused(link.Key.To, link.Value) ||
                (link.Key.Kind == MemoryMap.SameMemoryLink && (IsGone(link.Key.From, link.Value) || IsGone(link.Key.To, link.Value))))
            .Select(link => link.Key).ToArray();
        foreach (var link in stale) links.Remove(link);
        return orphans.Length + stale.Length;
    }

    private static ulong RundownOf(MemoryMapEvent item) => item switch
    {
        MemoryMapStart value => value.RundownId,
        MemoryMapObject value => value.RundownId,
        MemoryMapBlock value => value.RundownId,
        MemoryMapLink value => value.RundownId,
        MemoryMapTexture value => value.RundownId,
        MemoryMapAtlas value => value.RundownId,
        MemoryMapEnd value => value.RundownId,
        _ => 0 // never a rundown's number
    };

    private static ulong? TargetOf(MemoryMapEvent item) => item switch
    {
        MemoryMapObject value => value.TargetId,
        MemoryMapBlock value => value.TargetId,
        MemoryMapLink value => value.TargetId,
        MemoryMapTexture value => value.TargetId,
        MemoryMapAtlas value => value.TargetId,
        _ => null
    };

    // Our request's rundown is the first one of each DLL after it. Another program can ask too, so later ones are ignored.
    private static (Dictionary<string, MemoryMapAnnounce> Chosen, Dictionary<string, string> Refused) Choose(MemoryMapEvent[] events, long request)
    {
        var chosen = new Dictionary<string, MemoryMapAnnounce>(StringComparer.OrdinalIgnoreCase);
        var refused = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        var numbers = new HashSet<ulong>();
        foreach (var announce in events.OfType<MemoryMapAnnounce>().Where(announce => announce.Time >= request))
        {
            if (Refusal(announce) is { } reason) refused[announce.Producer] = reason;
            else if (chosen.ContainsKey(announce.Producer)) continue;
            else if (!numbers.Add(announce.RundownId)) refused[announce.Producer] = BadNumber;
            else chosen.Add(announce.Producer, announce);
        }

        return (chosen, refused);
    }

    private const string BadNumber = "bad rundown number";

    private static string? Refusal(MemoryMapAnnounce announce) =>
        announce.Version > MemoryMap.Version ? "unsupported" : announce.Status != 0 ? "too many" :
        announce.RundownId == 0 || MemoryMap.Producers.Any(known => // each known DLL has its own numbers, and nobody else has them
            (announce.RundownId >> 32 == MemoryMap.NumberOf(known)) != known.Equals(announce.Producer, StringComparison.OrdinalIgnoreCase)) ? BadNumber : null;

    // A rundown describes the textures while it ran, so only what happened after its start changes them. Returns when each was last created.
    private static Dictionary<ulong, long> FollowTextures(MemoryMapEvent[] events, long request, Dictionary<(ulong Rundown, ulong Target), long> starts,
        Dictionary<ulong, (MemoryMapObject Object, uint Layer)> objects, Dictionary<ulong, IReadOnlyDictionary<ulong, MemoryMapBlock>> blocks,
        Dictionary<ulong, MemoryMapTexture> textures)
    {
        var created = new Dictionary<ulong, long>();
        var destroyed = new Dictionary<ulong, long>();
        // The high half of a rundown's number and of a call's number is the producer's.
        var rundowns = starts.Keys.ToLookup(start => (start.Rundown >> 32, start.Target), start => start.Rundown);
        var creating = new Dictionary<ulong, MemoryMapTextureCreateStart>();
        var removed = new Dictionary<ulong, (MemoryMapTexture? Texture, (MemoryMapObject Object, uint Layer)? Object)>();
        foreach (var item in events.Where(item => item.Time >= request).OrderBy(item => item.Time))
        {
            switch (item)
            {
                case MemoryMapTextureCreateStart start:
                    creating[start.CallId] = start;
                    break;
                case MemoryMapTextureCreateStop stop when creating.Remove(stop.CallId, out var start) && stop.HResult >= 0:
                    created[stop.TextureId] = stop.Time;
                    var rundown = rundowns[(stop.CallId >> 32, start.DeviceId)].FirstOrDefault();
                    if (stop.Time < starts.GetValueOrDefault((rundown, start.DeviceId), long.MinValue)) break;
                    // The rundown can describe the new texture later. Its record also has the owner, which can be unknown here.
                    if (removed.Remove(stop.TextureId, out var old))
                    {
                        if (old.Texture is { } texture && texture.Time >= stop.Time) textures[stop.TextureId] = texture;
                        if (old.Object is { } value && value.Object.Time >= stop.Time) objects[stop.TextureId] = value;
                    }

                    // Its owner was named at the start of the call, so that is the time of the record.
                    if (textures.TryGetValue(stop.TextureId, out var known) && known.Time >= stop.Time) break;
                    textures[stop.TextureId] = new(start.Time, rundown, start.DeviceId, stop.TextureId, start.Width, start.Height, start.Format,
                        start.MipLevels, start.ArraySize, start.SampleCount, start.OwnerId);
                    break;
                case MemoryMapTextureDestroy destroy:
                    var id = destroy.TextureId;
                    var gone = textures.TryGetValue(id, out var described) && IsLater(described.RundownId, described.TargetId, described.Time) ? described : null;
                    (MemoryMapObject Object, uint Layer)? unused = objects.TryGetValue(id, out var found) && found.Object.Kind == MemoryMap.TextureKind &&
                        IsLater(found.Object.RundownId, found.Object.TargetId, found.Object.Time) ? found : null;
                    destroyed[id] = item.Time;
                    if (gone is null && unused is null) break;
                    if (gone is not null) textures.Remove(id);
                    if (unused is not null) objects.Remove(id);
                    removed[id] = (gone, unused);
                    break;

                    bool IsLater(ulong number, ulong target, long time) => item.Time >= starts.GetValueOrDefault((number, target), time);
            }
        }

        // The memory of a destroyed texture is no longer its own, unless a new one at the same address was described.
        foreach (var declared in blocks.Values.Cast<Dictionary<ulong, MemoryMapBlock>>())
        {
            foreach (var block in declared.Values.Where(IsOld).ToArray()) declared.Remove(block.ObjectId);
        }

        return created;

        bool IsOld(MemoryMapBlock block)
        {
            var isReused = created.TryGetValue(block.ObjectId, out var again);
            if (isReused && again > block.Time) return true;
            // Another kind of object at its address keeps what was reported after the texture was destroyed.
            var isReplaced = objects.TryGetValue(block.ObjectId, out var now) && now.Object.Kind != MemoryMap.TextureKind;
            return destroyed.TryGetValue(block.ObjectId, out var time) && !(isReused && again >= time) &&
                time >= (isReplaced ? block.Time : starts.GetValueOrDefault((block.RundownId, block.TargetId), block.Time));
        }
    }

    // Tells when every DLL has answered, so that reading can stop. Lost events only make it wait until its time limit.
    internal sealed class Progress(IReadOnlyCollection<string> tagged, long request)
    {
        private readonly HashSet<string> waiting = new(tagged, StringComparer.OrdinalIgnoreCase);
        private readonly HashSet<string> chosen = new(StringComparer.OrdinalIgnoreCase);
        private readonly Dictionary<ulong, (uint Targets, HashSet<ulong> Ended)> rundowns = [];

        internal bool Done => waiting.Count == 0 && rundowns.Values.All(rundown => rundown.Ended.Count >= rundown.Targets);

        internal void Add(MemoryMapEvent item)
        {
            switch (item)
            {
                case MemoryMapAnnounce announce when announce.Time >= request:
                    var refusal = Refusal(announce);
                    if (refusal == BadNumber) break; // not an answer to anything, so the real one can still come
                    waiting.Remove(announce.Producer);
                    if (refusal is null && chosen.Add(announce.Producer)) rundowns.TryAdd(announce.RundownId, (announce.Targets, []));
                    break;
                case MemoryMapEnd end when rundowns.TryGetValue(end.RundownId, out var rundown):
                    rundown.Ended.Add(end.TargetId);
                    break;
            }
        }
    }
}