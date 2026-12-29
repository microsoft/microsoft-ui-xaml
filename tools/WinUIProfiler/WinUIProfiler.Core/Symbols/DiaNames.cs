// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Runtime.InteropServices;
using System.Runtime.Versioning;
using Dia2Lib;

namespace WinUIProfiler.Engine.Symbols;

// The code that made a call. Inlined holds the functions compiled into Function at that place, innermost first. Type is what
// the compiler recorded for the allocation, if anything.
internal sealed record CodeSite(string Module, uint Rva, string? Function = null, IReadOnlyList<string>? Inlined = null, string? Type = null,
    string? File = null, int Line = 0)
{
    // The place in the source code or, without symbols, in the module.
    internal string Text => Function is null ? $"{Module}+0x{Rva:X}" : File is null ? $"{Module}!{Function}" : $"{Module}!{Function} ({File}:{Line})";
}

// Names return addresses with a native PDB: functions, inlined functions, allocated types and source lines. Not thread-safe.
[SupportedOSPlatform("windows")]
internal sealed unsafe class DiaNames : IDisposable
{
    private const uint NameOnly = 0x1000;
    private static readonly Lazy<nint> Library = new(() => NativeLibrary.Load(Path.Combine(AppContext.BaseDirectory,
        RuntimeInformation.ProcessArchitecture == Architecture.Arm64 ? "arm64" : "amd64", "msdia140.dll")));

    private readonly string module;
    private readonly Dictionary<uint, CodeSite> names = [];
    private readonly Dictionary<uint, string> types = [];
    private IDiaSession? session;

    // Throws when the PDB cannot be read.
    internal DiaNames(string module, string pdbPath)
    {
        this.module = module;
        var source = CreateSource();
        try
        {
            source.loadDataFromPdb(pdbPath);
            source.openSession(out session);
        }
        finally
        {
            Marshal.ReleaseComObject(source);
        }

        ReadTypes();
    }

    // rva is the address after the call.
    internal CodeSite Find(uint rva)
    {
        if (!names.TryGetValue(rva, out var site))
        {
            names[rva] = site = Read(rva);
        }

        return site;
    }

    public void Dispose()
    {
        if (session is { } open)
        {
            session = null;
            Marshal.FinalReleaseComObject(open);
        }
    }

    private static IDiaDataSource CreateSource()
    {
        var getClass = (delegate* unmanaged[Stdcall]<Guid*, Guid*, nint*, int>)NativeLibrary.GetExport(Library.Value, "DllGetClassObject");
        var classId = new Guid("e6756135-1e65-4d17-8576-610761398c3c");
        var factoryId = new Guid("00000001-0000-0000-C000-000000000046");
        var sourceId = typeof(IDiaDataSource).GUID;
        nint factory, source;
        Marshal.ThrowExceptionForHR(getClass(&classId, &factoryId, &factory));
        try
        {
            var create = (delegate* unmanaged[Stdcall]<nint, nint, Guid*, nint*, int>)(*(void***)factory)[3];
            Marshal.ThrowExceptionForHR(create(factory, 0, &sourceId, &source));
        }
        finally
        {
            Marshal.Release(factory);
        }

        try
        {
            return (IDiaDataSource)Marshal.GetObjectForIUnknown(source);
        }
        finally
        {
            Marshal.Release(source);
        }
    }

    // The compiler records the type of an allocation at the call, so the return address is the end of the record.
    private void ReadTypes()
    {
        session!.getHeapAllocationSites(out var sites);
        foreach (var site in Items(sites))
        {
            if (site.type is not { } type || TypeName(type) is not { } name)
            {
                continue;
            }

            var end = site.relativeVirtualAddress + (uint)site.length;
            types[end] = types.TryGetValue(end, out var known) && known != name ? $"{known} or {name}" : name;
        }
    }

    private static string? TypeName(IDiaSymbol type) => (SymTagEnum)type.symTag switch
    {
        SymTagEnum.SymTagBaseType => null,
        SymTagEnum.SymTagPointerType => type.type is { } target ? (TypeName(target) ?? "void") + "*" : null,
        _ => string.IsNullOrEmpty(type.name) ? null : type.name
    };

    private CodeSite Read(uint rva)
    {
        var call = rva == 0 ? 0 : rva - 1;
        session!.findSymbolByRVA(call, SymTagEnum.SymTagFunction, out var function);
        if (function is null)
        {
            // A public PDB has no functions, only names.
            session.findSymbolByRVA(call, SymTagEnum.SymTagPublicSymbol, out var symbol);
            if (symbol is null)
            {
                return new(module, rva);
            }

            symbol.get_undecoratedNameEx(NameOnly, out var name);
            return new(module, rva, string.IsNullOrEmpty(name) ? symbol.name : name);
        }

        function.findInlineFramesByRVA(call, out var frames);
        session.findLinesByRVA(call, 1, out var lines);
        string? file = null;
        var number = 0;
        if (lines is { count: > 0 })
        {
            var line = lines.Item(0);
            (file, number) = (Path.GetFileName(line.sourceFile?.fileName), (int)line.lineNumber);
        }

        return new(module, rva, function.name, [.. Items(frames).Select(frame => frame.name).OfType<string>()], types.GetValueOrDefault(rva), file, number);
    }

    private static IEnumerable<IDiaSymbol> Items(IDiaEnumSymbols? symbols)
    {
        if (symbols is null)
        {
            yield break;
        }

        while (true)
        {
            symbols.Next(1, out var symbol, out var count);
            if (count == 0 || symbol is null)
            {
                yield break;
            }

            yield return symbol;
        }
    }
}
