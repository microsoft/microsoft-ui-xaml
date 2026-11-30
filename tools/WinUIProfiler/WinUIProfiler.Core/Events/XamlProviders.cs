// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

namespace WinUIProfiler.Engine.Events;

// In display order. Session files store the name, not the value.
public enum XamlProvider
{
    // Microsoft-Windows-XAML.
    Xaml,
    // Microsoft-Windows-XAML-Diagnostics.
    XamlDiagnostics,
    // Microsoft-Windows-XAML-Profiler.
    XamlProfiler,
    // Microsoft.UI.Xaml, the runtime's telemetry events.
    MicrosoftUIXaml,
    // Microsoft.UI.Xaml.Controls, the controls' telemetry events.
    MicrosoftUIXamlControls,
    // The kernel's GPU memory usage, budget and allocations for the process (Microsoft-Windows-DxgKrnl).
    DxgKrnl,
    // Window focus changes in the process (Microsoft-Windows-Win32k).
    Win32k,
    // A provider from the marker configuration; the event's Marker names it.
    Marker,
    // Devices, buffers and textures (Microsoft-Windows-Direct3D11).
    Direct3D11,
    // Native composition resource creation and release (Microsoft-Windows-DirectComposition).
    DirectComposition,
    // Image mappings and hard page faults for the target process.
    KernelProcess,
    KernelImage,
    KernelMemory
}

public static class XamlProviders
{
    public static readonly Guid Xaml = new("531a35ab-63ce-4bcf-aa98-f88c7a89e455");
    public static readonly Guid XamlDiagnostics = new("59e7a714-73a4-4147-b47e-0957048c75c4");
    public static readonly Guid XamlProfiler = new("a1b2c3d4-e5f6-4a5b-9c8d-7e6f5a4b3c2d");
    public static readonly Guid MicrosoftUIXaml = new("2dc72f6e-e4d1-5f58-3245-09a4243799dd");
    public static readonly Guid MicrosoftUIXamlControls = new("21e0ae07-56a7-55b5-12f9-011e6bc08cca");
    public static readonly Guid Direct3D11 = new("db6f6ddb-ac77-4e88-8253-819df9bbf140");
    public static readonly Guid DirectComposition = new("c44219d0-f344-11df-a5e2-b307dfd72085");
    public static readonly Guid DxgKrnl = new("802ec45a-1e99-4b83-9920-87c98277ba9d");
    public static readonly Guid Win32k = new("8c416c79-d49b-4f01-a467-e56d3aa8234c");
    internal static readonly Guid KernelProcess = new("22fb2cd6-0e7b-422b-a0c7-2fad1fd0e716");
    private static readonly Guid SystemTrace = new("9e814aad-3204-11d2-9a82-006008a86939");

    // The XAML providers, whose events are all read. Graphics and Win32k events are matched by ID in XamlEventSubscription.
    private static readonly Dictionary<Guid, XamlProvider> XamlProviderIds = new()
    {
        [Xaml] = XamlProvider.Xaml,
        [XamlDiagnostics] = XamlProvider.XamlDiagnostics,
        [XamlProfiler] = XamlProvider.XamlProfiler,
        [MicrosoftUIXaml] = XamlProvider.MicrosoftUIXaml,
        [MicrosoftUIXamlControls] = XamlProvider.MicrosoftUIXamlControls
    };

    public static IEnumerable<Guid> XamlIds => XamlProviderIds.Keys;

    public static bool TryGet(Guid providerId, out XamlProvider provider) =>
        XamlProviderIds.TryGetValue(providerId, out provider);

    // Whether the profiler reads the provider's events anyway. Not Kernel-Process: the profiler reads only its image
    // events, so a marker configuration can still list it for its other events.
    public static bool IsBuiltIn(Guid providerId) =>
        providerId == Direct3D11 || providerId == DirectComposition || providerId == DxgKrnl ||
        providerId == Win32k || XamlProviderIds.ContainsKey(providerId);

    // The providers the DLLs tab reads. Milestones cannot name them as built-in providers.
    public static bool IsDllProvider(XamlProvider provider) =>
        provider is XamlProvider.KernelProcess or XamlProvider.KernelImage or XamlProvider.KernelMemory;

    // The provider's ETW ID; Guid.Empty for Marker, whose events carry their provider.
    public static Guid IdOf(XamlProvider provider) => provider switch
    {
        XamlProvider.Xaml => Xaml,
        XamlProvider.XamlDiagnostics => XamlDiagnostics,
        XamlProvider.XamlProfiler => XamlProfiler,
        XamlProvider.MicrosoftUIXaml => MicrosoftUIXaml,
        XamlProvider.MicrosoftUIXamlControls => MicrosoftUIXamlControls,
        XamlProvider.Direct3D11 => Direct3D11,
        XamlProvider.DirectComposition => DirectComposition,
        XamlProvider.DxgKrnl => DxgKrnl,
        XamlProvider.Win32k => Win32k,
        XamlProvider.KernelProcess => KernelProcess,
        XamlProvider.KernelImage or XamlProvider.KernelMemory => SystemTrace,
        _ => Guid.Empty
    };

    // The provider's ETW name, which the marker configuration also knows it by.
    public static string NameOf(XamlProvider provider) => provider switch
    {
        XamlProvider.Xaml => "Microsoft-Windows-XAML",
        XamlProvider.XamlDiagnostics => "Microsoft-Windows-XAML-Diagnostics",
        XamlProvider.XamlProfiler => "Microsoft-Windows-XAML-Profiler",
        XamlProvider.MicrosoftUIXaml => "Microsoft.UI.Xaml",
        XamlProvider.MicrosoftUIXamlControls => "Microsoft.UI.Xaml.Controls",
        XamlProvider.Direct3D11 => "Microsoft-Windows-Direct3D11",
        XamlProvider.DirectComposition => "Microsoft-Windows-DirectComposition",
        XamlProvider.DxgKrnl => "Microsoft-Windows-DxgKrnl",
        XamlProvider.Win32k => "Microsoft-Windows-Win32k",
        XamlProvider.KernelProcess => "Microsoft-Windows-Kernel-Process",
        XamlProvider.KernelImage or XamlProvider.KernelMemory => "Windows Kernel Trace",
        _ => "Marker"
    };
}