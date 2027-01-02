// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Runtime.Versioning;
using WinUIProfiler.Engine.Target;

namespace WinUIProfiler.Engine.Symbols;

// Shows all code as addresses, for when there is no symbol path.
internal sealed class AddressNames : ICodeNames
{
    private readonly SortedSet<string> missing = new(StringComparer.OrdinalIgnoreCase);
    public void Prepare(IEnumerable<string> modules) => missing.Clear();
    public IReadOnlyList<string> Missing => [.. missing];
    public CodeSite Find(string module, uint rva)
    {
        var name = Path.GetFileName(module);
        missing.Add(name);
        return new(name, rva);
    }
}

// Names code with the PDBs in a symbol path. PDBs stay open for the next snapshot, because opening a large one takes seconds.
// One walk may spend only a limited time on opening PDBs; the rest are then missing and are tried again next time.
[SupportedOSPlatform("windows")]
internal sealed class CodeNames(string symbolPath, TimeSpan budget) : ICodeNames, IDisposable
{
    internal static readonly TimeSpan DefaultBudget = TimeSpan.FromSeconds(15);
    private readonly Dictionary<string, DiaNames?> open = new(StringComparer.OrdinalIgnoreCase); // null: there are no symbols
    private readonly HashSet<string> skipped = new(StringComparer.OrdinalIgnoreCase);
    private readonly SortedSet<string> missing = new(StringComparer.OrdinalIgnoreCase);
    private SymbolResolver? resolver;
    private long started;

    public IReadOnlyList<string> Missing => [.. missing];

    public void Prepare(IEnumerable<string> modules)
    {
        skipped.Clear();
        missing.Clear();
        started = Stopwatch.GetTimestamp();
        foreach (var module in modules) Open(module);
    }

    public CodeSite Find(string module, uint rva)
    {
        if (Open(module) is { } names) return names.Find(rva);
        missing.Add(Path.GetFileName(module));
        return new(Path.GetFileName(module), rva);
    }

    public void Dispose()
    {
        foreach (var names in open.Values) names?.Dispose();
        open.Clear();
        resolver?.Dispose();
        resolver = null;
    }

    private DiaNames? Open(string module)
    {
        if (open.TryGetValue(module, out var names)) return names;
        if (skipped.Contains(module)) return null;
        var left = budget - Stopwatch.GetElapsedTime(started);
        if (left > TimeSpan.Zero)
        {
            using var timeout = new CancellationTokenSource(left);
            try
            {
                resolver ??= new SymbolResolver(symbolPath, cancellationToken: timeout.Token);
                var pdb = PeIdentity.Read(module) is { Portable: false } identity ? resolver.Locate(identity, timeout.Token) : null;
                if (pdb is not null || !timeout.IsCancellationRequested)
                {
                    names = pdb is null ? null : new DiaNames(Path.GetFileName(module), pdb);
                    open.Add(module, names);
                    return names;
                }
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException or COMException or InvalidOperationException or ArgumentException)
            {
                open.Add(module, null); // an unreadable PDB is the same as none
                return null;
            }
            catch (OperationCanceledException)
            {
            }

            // The resolver remembers what it did not find before the time ran out.
            resolver?.Dispose();
            resolver = null;
        }

        skipped.Add(module);
        return null;
    }
}