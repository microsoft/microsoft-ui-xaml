// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using System.Text.Json;
using WinUIProfiler.Engine.Storage;

namespace WinUIProfiler.Cli;

internal static partial class CliApplication
{
    private const int DefaultCpuTop = 30;

    // Deeper than recorded stacks get.
    private const int MaxCpuDepth = 1000;

    // A sampled function as cpu prints it: its Frame leaves out the module, and is null for all of the module's functions
    // without a name together.
    private sealed record CpuFunctionRow(string Module, string? Frame, bool Named, long SelfSamples, double? SelfMs,
        long InclusiveSamples, double? InclusiveMs);

    // A call tree's function as cpu prints it. Truncated is whether --depth or --min-percent left out some of its children.
    private sealed record CpuTreeRow(string Module, string? Frame, bool Named, long Samples, double? Ms, long SelfSamples,
        double? SelfMs, bool Truncated, IReadOnlyList<CpuTreeRow> Children);

    private sealed record CpuFunctionPage(string Sort, int Offset, int Returned, int Total, int? NextOffset,
        IReadOnlyList<CpuFunctionRow> Rows);

    // The functions a text matches and, if it's one, its callers and the functions it called.
    private sealed record CpuFunctionTrees(string Text, IReadOnlyList<CpuFunctionRow> Matches, CpuFunctionRow? Selected,
        IReadOnlyList<CpuTreeRow> Callers, IReadOnlyList<CpuTreeRow> Callees);

    private static int Cpu(string[] args, TextWriter output, TextWriter error, CancellationToken token)
    {
        if (args is [_, "--help"])
        {
            output.WriteLine(Usage);
            return 0;
        }

        CommandArguments options;
        string path;
        int? thread;
        int top;
        SessionTimeRange range;
        bool bySelf;
        int offset;
        int count;
        int depth;
        double minPercent;
        try
        {
            options = CommandArguments.Parse(args.Skip(1),
                ["--thread", "--top", "--from-ms", "--to-ms", "--sort", "--offset", "--count", "--depth", "--min-percent",
                    "--function", "--module"],
                ["--group-unnamed", "--functions", "--tree", "--json"]);
            options.RequirePositionals(1);
            path = Path.GetFullPath(options.Positionals[0]);
            if (!path.EndsWith(".sqlite", StringComparison.OrdinalIgnoreCase))
                throw new ArgumentException("cpu reads a session file (.sqlite); use 'record' to make one from a trace.");
            thread = options.Has("--thread") ? options.Integer("--thread", 0, min: 1) : null;
            top = options.Integer("--top", DefaultCpuTop, min: 1);
            range = options.TimeRange();
            if (!options.Has("--functions") && (options.Has("--sort") || options.Has("--offset") || options.Has("--count")))
                throw new ArgumentException("--sort, --offset and --count page the list of --functions.");
            if (!options.Has("--tree") && options.Has("--min-percent"))
                throw new ArgumentException("--min-percent limits the call tree of --tree.");
            if (!options.Has("--tree") && !options.Has("--function") && options.Has("--depth"))
                throw new ArgumentException("--depth limits the call trees of --tree and --function.");
            if (!options.Has("--function") && options.Has("--module"))
                throw new ArgumentException("--module narrows --function.");
            if (options.Has("--function")) options.Required("--function");
            bySelf = options.Get("--sort") switch
            {
                null or "self" => true,
                "inclusive" => false,
                _ => throw new ArgumentException("--sort must be self or inclusive.")
            };
            offset = options.Integer("--offset", 0);
            count = options.Integer("--count", 100);
            depth = options.Integer("--depth", 12, min: 1, max: MaxCpuDepth);
            minPercent = options.Number("--min-percent") ?? 1;
            if (minPercent is < 0 or > 100) throw new ArgumentException("--min-percent must be between 0 and 100.");
        }
        catch (ArgumentException exception)
        {
            error.WriteLine(exception.Message);
            error.WriteLine(Usage);
            return 2;
        }

        try
        {
            token.ThrowIfCancellationRequested();
            var groupUnnamed = options.Has("--group-unnamed");
            var profile = CpuProfileReader.Read(path, thread, top, token, range, groupUnnamed);
            var stacks = profile?.Stacks;
            var functions = stacks is not null && options.Has("--functions") ? CpuFunctions(stacks, bySelf, offset, count) : null;
            var tree = stacks is not null && options.Has("--tree")
                ? CpuTree(stacks, stacks.TopDown(), depth, minPercent) : null;
            var function = stacks is not null && options.Get("--function") is { } text
                ? CpuFunction(stacks, text, options.Get("--module"), depth) : null;
            if (options.Has("--json"))
            {
                // A tree's levels are two JSON levels each, and can be more than the serializer allows by default.
                output.WriteLine(JsonSerializer.Serialize(profile is null ? null : new
                {
                    profile.Sampling,
                    profile.ThreadId,
                    range.FromMilliseconds,
                    range.ToMilliseconds,
                    profile.Samples,
                    profile.Threads,
                    profile.Exclusive,
                    profile.Inclusive,
                    profile.Modules,
                    Functions = functions,
                    Tree = tree,
                    Function = function
                }, new JsonSerializerOptions(JsonOptions) { MaxDepth = Math.Max(64, 2 * depth + 4) }));
                return 0;
            }

            WriteCpu(profile, range, groupUnnamed, functions, tree, depth, minPercent, function, output);
            return 0;
        }
        catch (OperationCanceledException)
        {
            error.WriteLine("Cancelled.");
            return 4;
        }
        catch (Exception exception) when (exception is not OutOfMemoryException)
        {
            error.WriteLine($"Could not read '{path}': {exception.Message}");
            return 3;
        }
    }

    private static CpuFunctionPage CpuFunctions(CpuStacks stacks, bool bySelf, int offset, int count)
    {
        var functions = stacks.Functions();
        if (!bySelf)
        {
            functions = [.. functions.OrderByDescending(function => function.Total).ThenByDescending(function => function.Self)
                .ThenBy(function => function.Frame, StringComparer.Ordinal)];
        }

        CpuFunctionRow[] rows = [.. functions.Skip(offset).Take(count == 0 ? int.MaxValue : count).Select(function => FunctionRow(stacks, function))];
        return new(bySelf ? "self" : "inclusive", offset, rows.Length, functions.Count,
            rows.Length > 0 && offset + rows.Length < functions.Count ? offset + rows.Length : null, rows);
    }

    private static CpuFunctionRow FunctionRow(CpuStacks stacks, CpuFunctionSamples function) =>
        new(function.Module, function.Function, function.Named, function.Self, stacks.Ms(function.Self), function.Total, stacks.Ms(function.Total));

    // The functions below a call tree's node, to the given depth, that have at least the given share of all samples.
    private static IReadOnlyList<CpuTreeRow> CpuTree(CpuStacks stacks, CpuCallTreeNode node, int depth, double minPercent)
    {
        var rows = new List<CpuTreeRow>();
        foreach (var child in node.Children)
        {
            // The children with the most samples are first.
            if (child.Samples * 100.0 < minPercent * stacks.Samples)
            {
                break;
            }

            var children = depth > 1 ? CpuTree(stacks, child, depth - 1, minPercent) : [];
            var truncated = depth > 1 ? children.Count < child.Children.Count : child.HasChildren;
            var self = child.Self ?? 0;
            rows.Add(new(child.Module, child.Function, child.Named, child.Samples, stacks.Ms(child.Samples), self, stacks.Ms(self),
                truncated, children));
        }

        return rows;
    }

    private static CpuFunctionTrees CpuFunction(CpuStacks stacks, string text, string? module, int depth)
    {
        var matches = stacks.Find(text, module);
        IReadOnlyList<CpuFunctionRow> rows = [.. matches.Select(match => FunctionRow(stacks, match))];
        return matches is [var match]
            ? new(text, rows, rows[0], CpuTree(stacks, stacks.Callers(match.FrameIndex), depth, 0),
                CpuTree(stacks, stacks.Callees(match.FrameIndex), depth, 0))
            : new(text, rows, null, [], []);
    }

    private static void WriteCpu(CpuProfile? profile, SessionTimeRange range, bool groupUnnamed, CpuFunctionPage? functions,
        IReadOnlyList<CpuTreeRow>? tree, int depth, double minPercent, CpuFunctionTrees? function, TextWriter output)
    {
        WriteCpuSampling(profile?.Sampling, output);
        if (profile is null)
        {
            return;
        }

        var sampling = profile.Sampling;
        output.WriteLine(sampling.SymbolizedUtc is { } symbolized
            ? $"Symbolized {symbolized.ToLocalTime().ToString("yyyy-MM-dd HH:mm:ss", CultureInfo.InvariantCulture)} from {sampling.SymbolPath}."
            : $"Not symbolized: functions without a name are Module!{(groupUnnamed ? "?" : "0xOffset")}. " +
                "Run 'symbolize <session.sqlite> --symbol-path <path>' to name them.");
        if (groupUnnamed)
        {
            output.WriteLine("Module!? is all of a module's functions without a name.");
        }

        var during = (range.FromMilliseconds is { } from ? $" from {Milliseconds(from)} ms" : "") +
            (range.ToMilliseconds is { } to ? $" to {Milliseconds(to)} ms" : "");
        if (profile.Samples == 0)
        {
            // Without any, the sampling line said why.
            if (sampling.Samples > 0)
            {
                output.WriteLine($"No samples{(profile.ThreadId is { } id ? $" of thread {id}" : "")}{during}.");
            }

            if (profile.Threads.Count > 0)
            {
                WriteCpuThreads(profile, output);
            }

            return;
        }

        WriteCpuThreads(profile, output);
        var of = (profile.ThreadId is { } threadId ? $"thread {threadId}'s" : "all") + $" {profile.Samples} samples{during}";
        if (functions is null && tree is null && function is null)
        {
            WriteCpuFrames($"Exclusive: where the samples ran (top {profile.Exclusive.Count} of {of})", profile.Exclusive,
                profile.Samples, output);
            WriteCpuFrames($"Inclusive: on the sampled stacks (top {profile.Inclusive.Count} of {of})", profile.Inclusive,
                profile.Samples, output);

            output.WriteLine();
            output.WriteLine($"Modules ({profile.Modules.Count}):");
            output.WriteLine($"{"Addresses",9} {"Symbols",-10} {"Module",-32} PDB");
            foreach (var module in profile.Modules)
            {
                output.WriteLine($"{module.Addresses,9} {module.Status ?? "-",-10} {module.Name,-32} {module.SymbolFile ?? module.Pdb ?? ""}");
            }
        }

        if (functions is not null)
        {
            WriteCpuFunctions($"Functions by {functions.Sort} samples, of {of}", functions.Rows, profile.Samples, output);
            output.WriteLine($"{functions.Returned} of {functions.Total} functions, from offset {functions.Offset}.");
        }

        if (tree is not null)
        {
            WriteCpuTree(string.Create(CultureInfo.InvariantCulture,
                $"Call tree of {of} (up to {depth} levels, functions with at least {minPercent}%)"), tree, profile.Samples, output);
        }

        if (function is { Selected: { } selected })
        {
            WriteCpuFunctions($"Function, of {of}", [selected], profile.Samples, output);
            WriteCpuTree($"Called by (up to {depth} levels)", function.Callers, profile.Samples, output);
            WriteCpuTree($"Calls (up to {depth} levels)", function.Callees, profile.Samples, output);
        }
        else if (function is { Matches.Count: 0 })
        {
            output.WriteLine();
            output.WriteLine($"No sampled function matches '{function.Text}'.");
        }
        else if (function is not null)
        {
            CpuFunctionRow[] rows = [.. function.Matches.Take(DefaultCpuTop)];
            WriteCpuFunctions($"Functions that match '{function.Text}' (top {rows.Length} of {function.Matches.Count}), of {of}", rows,
                profile.Samples, output);
            output.WriteLine("Name one of them, or its --module, to see its callers and callees.");
        }
    }

    private static void WriteCpuThreads(CpuProfile profile, TextWriter output)
    {
        output.WriteLine();
        output.WriteLine($"Threads ({profile.Threads.Count}):");
        output.WriteLine($"{"Thread",7} {"Samples",9} {"Ms",12}");
        foreach (var thread in profile.Threads)
        {
            output.WriteLine($"{thread.ThreadId,7} {thread.Samples,9} {Milliseconds(thread.Ms),12}" + (thread.UiThread ? "  UI thread" : ""));
        }
    }

    private static void WriteCpuFrames(string title, IReadOnlyList<CpuFrameSamples> frames, long total, TextWriter output)
    {
        output.WriteLine();
        output.WriteLine(title + ":");
        output.WriteLine($"{"Samples",9} {"Ms",12} {"%",6}  Frame");
        foreach (var frame in frames)
        {
            output.WriteLine($"{frame.Samples,9} {Milliseconds(frame.Ms),12} {Percent(frame.Samples, total),6}  {frame.Frame ?? frame.Module + "!?"}");
        }
    }

    private static void WriteCpuFunctions(string title, IReadOnlyList<CpuFunctionRow> functions, long total, TextWriter output)
    {
        output.WriteLine();
        output.WriteLine(title + ":");
        output.WriteLine($"{"Self",9} {"SelfMs",12} {"%",6} {"Inclusive",9} {"InclusiveMs",12} {"%",6}  Frame");
        foreach (var function in functions)
        {
            output.WriteLine($"{function.SelfSamples,9} {Milliseconds(function.SelfMs),12} {Percent(function.SelfSamples, total),6} " +
                $"{function.InclusiveSamples,9} {Milliseconds(function.InclusiveMs),12} {Percent(function.InclusiveSamples, total),6}  " +
                $"{function.Module}!{function.Frame ?? "?"}");
        }
    }

    private static void WriteCpuTree(string title, IReadOnlyList<CpuTreeRow> rows, long total, TextWriter output)
    {
        output.WriteLine();
        output.WriteLine(title + ":");
        output.WriteLine($"{"Samples",9} {"Ms",12} {"%",6} {"Self",9}  Frame");
        var truncated = false;
        Write(rows, "");
        if (truncated)
        {
            output.WriteLine("... follows a function with more below it than is shown.");
        }

        void Write(IReadOnlyList<CpuTreeRow> level, string indent)
        {
            foreach (var row in level)
            {
                output.WriteLine($"{row.Samples,9} {Milliseconds(row.Ms),12} {Percent(row.Samples, total),6} {row.SelfSamples,9}  " +
                    $"{indent}{row.Module}!{row.Frame ?? "?"}{(row.Truncated ? " ..." : "")}");
                truncated |= row.Truncated;
                Write(row.Children, indent + "  ");
            }
        }
    }

    private static string Percent(long samples, long total) => (100.0 * samples / total).ToString("F1", CultureInfo.InvariantCulture);
}
