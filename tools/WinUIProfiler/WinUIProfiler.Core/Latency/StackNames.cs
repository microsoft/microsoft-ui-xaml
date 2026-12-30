// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using WinUIProfiler.Engine.Ingestion;
using WinUIProfiler.Engine.Symbols;

namespace WinUIProfiler.Engine.Latency;

// A function on a trace's stack: where its code is, the image there, and the name TraceProcessor gives a C# function.
internal readonly record struct TraceFrame(ulong Address, SampledModule? Image, string? Symbol = null);

// Writes the functions on a trace's stacks as module!Function, or as module!0x<RVA> those without a name. C# functions have
// theirs from the .NET runtime's events, as in the CPU samples. The native ones are named together at the end, module by
// module: only few PDBs can be open at a time.
internal sealed class StackNames(ManagedCode managed, IEnumerable<string> images)
{
    private const string UnknownModule = "unknown";

    // Where on the stacks each module's native functions are, by their RVA.
    private readonly Dictionary<SampledModule, Dictionary<uint, List<(string[] Stack, int Index)>>> native = [];

    internal bool HasNative => native.Count > 0;

    // The functions of a stack at the time, native ones without their name. OfProcess tells that it's one of the process
    // whose C# methods these are, and not of another that readied its thread.
    internal string[] Read(IReadOnlyList<TraceFrame> frames, bool ofProcess, long time)
    {
        var stack = new string[frames.Count];
        for (var index = 0; index < stack.Length; index++)
        {
            var (address, image, symbol) = frames[index];
            var module = image is null ? UnknownModule : Path.GetFileName(image.FilePath);
            if (ofProcess && managed.Find(address, time) is { } compiled)
            {
                stack[index] = $"{Path.GetFileName(managed.AssemblyOf(compiled, images)) ?? module}!{compiled.Function}";
            }
            else if (ofProcess && image is not null && managed.Find(image, address) is { } precompiled)
            {
                stack[index] = $"{module}!{precompiled.Function}";
            }
            else if (symbol is not null)
            {
                stack[index] = $"{module}!{ManagedNames.FromSymbol(WithoutOffset(symbol))}";
            }
            else
            {
                var offset = address - (image?.ImageBase ?? 0);
                stack[index] = $"{module}!0x{offset:X16}";
                if (image is not null && offset <= uint.MaxValue)
                {
                    AddNative(image, (uint)offset, stack, index);
                }
            }
        }

        return stack;
    }

    // Names the native functions on the stacks read so far by their modules' symbols. False when one stays without a name.
    internal bool NameNative(Func<SampledModule, ModuleSymbols> open, CancellationToken token)
    {
        var complete = true;

        // A DLL that several processes loaded comes once for each: in this order its PDB is open for all of them.
        foreach (var (image, functions) in native.OrderBy(module => module.Key.FilePath, StringComparer.OrdinalIgnoreCase))
        {
            token.ThrowIfCancellationRequested();
            var symbols = open(image);
            foreach (var (rva, places) in functions)
            {
                token.ThrowIfCancellationRequested();
                if (symbols.FindName?.Invoke(rva) is not { } name)
                {
                    // Code of an assembly without a native PDB is a C# function's that the trace doesn't name.
                    complete &= symbols.Status == SymbolStatus.Portable;
                    continue;
                }

                foreach (var (stack, index) in places)
                {
                    stack[index] = $"{Path.GetFileName(image.FilePath)}!{name}";
                }
            }
        }

        return complete;
    }

    private void AddNative(SampledModule image, uint rva, string[] stack, int index)
    {
        if (!native.TryGetValue(image, out var functions))
        {
            native.Add(image, functions = []);
        }

        if (!functions.TryGetValue(rva, out var places))
        {
            functions.Add(rva, places = []);
        }

        places.Add((stack, index));
    }

    // TraceProcessor's name of a C# function is Type::Method 0x0.
    private static string WithoutOffset(string symbol)
    {
        var end = symbol.LastIndexOf(" 0x", StringComparison.Ordinal);
        return end > 0 && symbol.AsSpan(end + 3).IndexOfAnyExcept("0123456789ABCDEFabcdef") < 0 ? symbol[..end] : symbol;
    }
}
