// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Buffers.Binary;
using System.Runtime.InteropServices;
using WinUIProfiler.Engine.Symbols;

namespace WinUIProfiler.Engine.Ingestion;

// An assembly the process loaded.
internal sealed class ManagedModule
{
    // Its file, from the event of its load, or else found by its methods. Null when it isn't known.
    internal string? Path { get; set; }

    // Methods compiled of it, enough to find its file by.
    internal List<ManagedMethod> Methods { get; } = [];
}

// The machine code of a C# method: where it is, and from when to when. A method compiled again has one for each time. For
// a precompiled method it can be only where the code starts.
internal sealed class ManagedMethod(string type, string name, int row, ManagedModule? module, ulong start, uint size, long from)
{
    private string? function;

    // The type as the runtime writes it.
    internal string Type { get; } = type;

    internal string Name { get; } = name;

    // Its row in the assembly's table of methods; 0 when it has none, as code the runtime makes itself.
    internal int Row { get; } = row;

    internal ManagedModule? Module { get; } = module;

    internal ulong Start { get; } = start;

    internal uint Size { get; } = size;

    internal long From { get; } = from;

    internal long To { get; set; } = long.MaxValue;

    // Namespace.Type.Method.
    internal string Function => function ??= ManagedNames.Function(Type, Name);

    internal bool Contains(ulong address) => address >= Start && address - Start < Size;
}

// The C# methods of a process by the address of their code, from the .NET runtime's events in a trace:
// - Compiling a method gives where its code is and its module's ID, and the module's load the assembly's file. The rundown
//   gives both for what a process had loaded before the trace.
// - Precompiled (ReadyToRun) code is in its assembly's image. Without a rundown, only the method's first call gives where
//   it starts; the function table in the image's file tells which addresses are the same function's.
// - Without the events of the modules' loads, ManagedAssemblies finds their files by the methods compiled of them.
// The payloads are read here, not by TraceEvent's parser for this provider: an event that parser handles isn't given to
// marker providers any more, and CPU Precise reads its traces with another library.
internal sealed class ManagedCode(int processId)
{
    private static readonly Guid Runtime = new("e13c0d23-ccbc-4e12-931b-d9cc2eee27e4");
    private static readonly Guid Rundown = new("a669021c-c450-4609-a035-5af59af4df18");

    // A method's load and unload; the rundown's start and end have the same IDs, and both list what's loaded.
    private const int MethodLoadVerbose = 143;
    private const int MethodUnloadVerbose = 144;
    private const int ModuleLoad = 152;
    // Only the rundown's: the runtime's 153 is an unload.
    private const int ModuleDCStart = 153;
    private const int ModuleDCEnd = 154;
    private const int R2RGetEntryPoint = 159;

    private const int PageBits = 12;
    private const uint MaxMethodSize = 1 << 26;
    private const int MethodToken = 0x06;
    private const int MaxModuleMethods = 32;

    // The compiled methods with code in each page of memory, in the order they were loaded.
    private readonly Dictionary<ulong, List<ManagedMethod>> pages = [];
    private readonly Dictionary<ulong, ManagedMethod> entryPoints = [];
    private readonly Dictionary<ulong, ManagedModule> modulesById = [];
    private readonly List<ManagedModule> modules = [];
    private readonly Dictionary<SampledModule, (uint Start, uint End)[]?> imageFunctions = [];
    private bool foundAssemblies;

    // The providers of the events Read has a use for.
    internal static IReadOnlyList<Guid> Providers { get; } = [Runtime, Rundown];

    internal int ProcessId { get; } = processId;

    // The unit of the times given to Read and Find.
    internal long TicksPerSecond { get; set; } = 10_000_000;

    // Whether Read has a use for the event.
    internal static bool Reads(Guid provider, int id) =>
        provider == Runtime ? id is MethodLoadVerbose or MethodUnloadVerbose or ModuleLoad or R2RGetEntryPoint :
        provider == Rundown && id is MethodLoadVerbose or MethodUnloadVerbose or ModuleDCStart or ModuleDCEnd;

    // Reads an event of the process. Call in the order of time. A payload that is cut off is ignored.
    internal void Read(Guid provider, int id, ReadOnlySpan<byte> payload, long time)
    {
        if (!Reads(provider, id))
        {
            return;
        }

        switch (id)
        {
            case ModuleLoad or ModuleDCStart or ModuleDCEnd:
                ReadModule(payload);
                break;
            case R2RGetEntryPoint:
                ReadEntryPoint(payload, time);
                break;
            case MethodUnloadVerbose when provider == Runtime:
                ReadUnload(payload, time);
                break;
            default:
                ReadMethod(payload, time, loadedBefore: provider == Rundown);
                break;
        }
    }

    // The method whose code was at the address at the time. The runtime writes the event of a load once the code can run,
    // so a call may come a moment before it.
    internal ManagedMethod? Find(ulong address, long time)
    {
        ManagedMethod? next = null;
        foreach (var method in pages.GetValueOrDefault(address >> PageBits) ?? [])
        {
            if (!method.Contains(address) || method.To <= time)
            {
                continue;
            }

            if (method.From <= time)
            {
                return method;
            }

            if (method.From - time <= TicksPerSecond / 10 && (next is null || method.From < next.From))
            {
                next = method;
            }
        }

        return next;
    }

    // The method whose precompiled code is at the address in its assembly's image.
    internal ManagedMethod? Find(SampledModule image, ulong address)
    {
        foreach (var method in pages.GetValueOrDefault(address >> PageBits) ?? [])
        {
            if (method.Contains(address) && method.From < image.UnloadQpc && method.To > image.LoadQpc)
            {
                return method;
            }
        }

        return FunctionsOf(image) is { } functions && ImageFunctions.At(functions, address - image.ImageBase) is { } function &&
            entryPoints.TryGetValue(image.ImageBase + function.Start, out var entered) && image.Covers(entered.From) ? entered : null;
    }

    // The file of the method's assembly, or null when neither the trace nor the process's images, given by their paths, tell.
    internal string? AssemblyOf(ManagedMethod method, IEnumerable<string> images)
    {
        if (method.Module is { Path: null } && !foundAssemblies)
        {
            foundAssemblies = true;
            ManagedAssemblies.Find(modules.FindAll(module => module.Path is null && module.Methods.Count > 0), images);
        }

        return method.Module?.Path;
    }

    // MethodID, ModuleID, start, size, token, flags, then the type's name and the method's.
    private void ReadMethod(ReadOnlySpan<byte> payload, long time, bool loadedBefore)
    {
        if (payload.Length < 36)
        {
            return;
        }

        var (start, size, token) = (UInt64(payload, 16), UInt32(payload, 24), UInt32(payload, 28));
        var names = payload[36..];
        if (size is 0 or > MaxMethodSize || start > ulong.MaxValue - size || ReadString(ref names) is not { } type ||
            ReadString(ref names) is not { } name)
        {
            return;
        }

        // What had the addresses until now is gone, even without the event of its unload.
        var from = loadedBefore ? long.MinValue : time;
        var (firstPage, lastPage) = (start >> PageBits, (start + size - 1) >> PageBits);
        for (var page = firstPage; page <= lastPage; page++)
        {
            foreach (var other in pages.GetValueOrDefault(page) ?? [])
            {
                if (other.Start >= start + size || start >= other.Start + other.Size)
                {
                    continue;
                }

                if (other.To > time)
                {
                    // A rundown lists it again: each recording on the PC can ask for one.
                    if (other.Start == start && other.Size == size && other.Type == type && other.Name == name)
                    {
                        return;
                    }

                    other.To = time;
                }

                from = Math.Max(from, other.To);
            }
        }

        var module = ModuleOf(UInt64(payload, 8));
        var method = new ManagedMethod(type, name, token >> 24 == MethodToken ? (int)(token & 0xFFFFFF) : 0, module, start, size, from);
        for (var page = firstPage; page <= lastPage; page++)
        {
            if (!pages.TryGetValue(page, out var methods))
            {
                pages.Add(page, methods = []);
            }

            methods.Add(method);
        }

        if (method.Row != 0 && type.Length > 0 && module.Methods.Count < MaxModuleMethods)
        {
            module.Methods.Add(method);
        }
    }

    // As a load, but only the start is needed.
    private void ReadUnload(ReadOnlySpan<byte> payload, long time)
    {
        if (payload.Length < 24)
        {
            return;
        }

        var start = UInt64(payload, 16);
        foreach (var method in pages.GetValueOrDefault(start >> PageBits) ?? [])
        {
            if (method.Start == start && method.To > time)
            {
                method.To = time;
            }
        }
    }

    // MethodID, then the type's name, the method's and its signature, and where the code starts.
    private void ReadEntryPoint(ReadOnlySpan<byte> payload, long time)
    {
        if (payload.Length < 8)
        {
            return;
        }

        payload = payload[8..];
        if (ReadString(ref payload) is { } type && ReadString(ref payload) is { } name && ReadString(ref payload) is not null &&
            payload.Length >= 8)
        {
            var start = UInt64(payload, 0);
            entryPoints[start] = new(type, name, 0, null, start, 0, time);
        }
    }

    // ModuleID, AssemblyID, flags, reserved, then the path of the assembly's file.
    private void ReadModule(ReadOnlySpan<byte> payload)
    {
        if (payload.Length < 24)
        {
            return;
        }

        var id = UInt64(payload, 0);
        payload = payload[24..];
        if (ReadString(ref payload) is not { Length: > 0 } path)
        {
            return;
        }

        var module = ModuleOf(id);
        if (module.Path is not null && !path.Equals(module.Path, StringComparison.OrdinalIgnoreCase))
        {
            // An assembly that was unloaded had the ID before.
            modulesById.Remove(id);
            module = ModuleOf(id);
        }

        module.Path = path;
    }

    private ManagedModule ModuleOf(ulong id)
    {
        if (!modulesById.TryGetValue(id, out var module))
        {
            modulesById.Add(id, module = new());
            modules.Add(module);
        }

        return module;
    }

    // The functions of an image, or null when the trace has no call of one that needs them. The file is read from this PC's
    // drives only: opening a trace must not reach for a server it names.
    private (uint Start, uint End)[]? FunctionsOf(SampledModule image)
    {
        if (!imageFunctions.TryGetValue(image, out var functions))
        {
            functions = entryPoints.Keys.Any(image.Contains) && PeIdentity.IsOnDrive(image.FilePath)
                ? ImageFunctions.Read(image.FilePath, image.TimeDateStamp, image.ImageSize)
                : null;
            imageFunctions.Add(image, functions);
        }

        return functions;
    }

    private static ulong UInt64(ReadOnlySpan<byte> payload, int offset) => BinaryPrimitives.ReadUInt64LittleEndian(payload[offset..]);

    private static uint UInt32(ReadOnlySpan<byte> payload, int offset) => BinaryPrimitives.ReadUInt32LittleEndian(payload[offset..]);

    // Reads a zero-terminated string and moves behind it. Null when it's cut off.
    private static string? ReadString(ref ReadOnlySpan<byte> payload)
    {
        var text = MemoryMarshal.Cast<byte, char>(payload);
        var length = text.IndexOf('\0');
        if (length < 0)
        {
            return null;
        }

        payload = payload[((length + 1) * sizeof(char))..];
        return text[..length].ToString();
    }
}
