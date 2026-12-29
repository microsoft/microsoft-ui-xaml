// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using WinUIProfiler.Contracts;

namespace WinUIProfiler.Engine.Target;

// The components that memory is assigned to, decided by the DLL that asked for it.
internal static class MemoryLayers
{
    internal const string App = "app";
    internal const string Xaml = "xaml";
    internal const string Compositor = "compositor";
    internal const string Input = "input";
    internal const string DirectX = "directx";
    internal const string AppSdk = "windowsAppSdk";
    internal const string DotNet = "dotnet";
    internal const string Windows = "windows";
    internal const string Profiler = "profiler";
    internal const string Tracking = "tracking";

    private static readonly (string Layer, string[] Prefixes)[] Modules =
    [
        (Compositor, ["dcompi.", "dwmcorei.", "DwmSceneI.", "wuceffectsi.", "Microsoft.UI.Composition.", "marshal."]),
        (Xaml, ["Microsoft.UI.Xaml", "Microsoft.WinUI", "WinUIEdit."]),
        (Input, ["CoreMessagingXP.", "Microsoft.UI.Input.", "Microsoft.InputStateManager.", "Microsoft.UI.dll", "Microsoft.UI.pri",
            "Microsoft.UI.Windowing.", "Microsoft.DirectManipulation.", "Microsoft.Graphics.Display.", "Microsoft.Internal.FrameworkUdk."]),
        (AppSdk, ["Microsoft.WindowsAppRuntime.", "Microsoft.Windows.ApplicationModel.", "Microsoft.Windows.", "MRM.", "Microsoft.Web.WebView2.",
            "Microsoft.Security.Authentication.", "PushNotifications", "Microsoft.WindowsAppSDK."]),
        (DirectX, ["d3d10warp.", "d3d11", "d3d12", "D3D12Core.", "d3d9", "d3d10", "dxgi", "D2D1", "DWrite", "dxcore.", "dxcompiler.", "dxil.",
            "D3DCompiler", "D3DSCache."]),
        (DotNet, ["coreclr.", "clrjit.", "clrgc", "hostfxr.", "hostpolicy.", "System.", "mscor", "WinRT.Runtime.", "Microsoft.Windows.SDK.NET.",
            "Microsoft.InteractiveExperiences.Projection."])
    ];

    // The C runtimes, heap wrappers and COM allocators: they allocate for whoever called them.
    private static readonly HashSet<string> Wrappers = new(StringComparer.OrdinalIgnoreCase)
    {
        "ntdll.dll", "kernelbase.dll", "kernel32.dll", "ucrtbase.dll", "ucrtbased.dll", "msvcrt.dll", "combase.dll", "msvcp_win.dll",
        "vcruntime140.dll", "vcruntime140d.dll", "vcruntime140_1.dll", "msvcp140.dll", "msvcp140d.dll", "oleaut32.dll", "shlwapi.dll"
    };

    internal static bool IsWrapper(string path)
    {
        var name = FileName(path);
        return Wrappers.Contains(name) || name.StartsWith("msvcp140", StringComparison.OrdinalIgnoreCase);
    }

    internal static string Of(string path)
    {
        var name = FileName(path);
        // .NET and Windows App SDK assemblies share a prefix.
        foreach (var (layer, prefixes) in Modules.OrderByDescending(item => item.Layer == DotNet))
        {
            if (prefixes.Any(prefix => name.StartsWith(prefix, StringComparison.OrdinalIgnoreCase)))
            {
                return layer;
            }
        }

        return path.Contains(@"\DriverStore\", StringComparison.OrdinalIgnoreCase) ? DirectX : IsWindows(path) ? Windows : App;
    }

    // The layer a tag table gives itself; null when it doesn't say.
    internal static string? Of(uint tableLayer) => tableLayer switch
    {
        1 => App,
        2 or 3 => Xaml,
        4 => Compositor,
        5 => Input,
        6 => DirectX,
        _ => null
    };

    internal static string Name(string layer) => layer switch
    {
        App => "App",
        Xaml => "XAML",
        Compositor => "Compositor",
        Input => "Input and windowing",
        DirectX => "DirectX",
        AppSdk => "Windows App SDK",
        DotNet => ".NET",
        Windows => "Windows",
        Profiler => "The profiler",
        Tracking => "Allocation tag tables (cost of tracking)",
        MemoryAttribution.SharedLayer => "Shared by all layers",
        _ => "Unknown"
    };

    // Windows applies some updates as a second DLL that holds the replaced code.
    private static string FileName(string path) => Path.GetFileName(path).Replace("_hotpatch.", ".", StringComparison.OrdinalIgnoreCase);

    private static bool IsWindows(string path)
    {
        var windows = Environment.GetFolderPath(Environment.SpecialFolder.Windows);
        return windows.Length != 0 && path.StartsWith(windows + @"\", StringComparison.OrdinalIgnoreCase);
    }
}