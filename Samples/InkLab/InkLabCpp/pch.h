// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.

#pragma once

#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <unknwn.h>
#include <restrictederrorinfo.h>
#include <hstring.h>

#undef GetCurrentTime

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.Numerics.h>
#include <winrt/Windows.ApplicationModel.Activation.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Pickers.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.Input.h>
#include <winrt/Windows.UI.Input.Inking.h>
#include <winrt/Windows.UI.Input.Inking.Core.h>
#include <winrt/Windows.UI.ViewManagement.h>
#include <winrt/Windows.Devices.Input.h>
#include <winrt/Microsoft.UI.h>
#include <winrt/Microsoft.UI.Input.h>
#include <winrt/Microsoft.UI.Composition.h>
#include <winrt/Microsoft.UI.Dispatching.h>
#include <winrt/Microsoft.UI.Xaml.h>
#include <winrt/Microsoft.UI.Xaml.Automation.h>
#include <winrt/Microsoft.UI.Xaml.Automation.Peers.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Controls.Primitives.h>
#include <winrt/Microsoft.UI.Xaml.Hosting.h>
#include <winrt/Microsoft.UI.Xaml.Input.h>
#include <winrt/Microsoft.UI.Xaml.Markup.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>
#include <winrt/Microsoft.UI.Xaml.Shapes.h>

// IWindowNative, for the window handle the file pickers need in an unpackaged app.
#include <microsoft.ui.xaml.window.h>

// Set by App::App from --compositor= / INKLAB_COMPOSITOR / --selftest / --selftest-log=; read by MainWindow.
inline std::wstring g_compositorStatus{ L"lifted (default)" };
inline bool g_systemRequested{ false };
inline bool g_selfTestRequested{ false };
inline std::wstring g_selfTestLogPath;
// "system" or "lifted": the engine the root visual is actually on (TrySetProcessEngine can be refused).
inline std::wstring g_engineInUse{ L"lifted" };
// Last line written to the in-app log; the crash log records it to locate the failure.
inline std::wstring g_lastLog;

// Microsoft.UI.Composition.CompositionEngine is not in the public IXP metadata this sample compiles
// against (the product uses an experimental IXP), so call its statics through the ABI. The runtime
// shipped with the app does implement it. Layout/IID match the product's generated projection.
struct __declspec(uuid("6CCF1385-C6C7-54D8-ACA1-E7D66CFEE704")) ICompositionEngineStaticsAbi : ::IUnknown
{
    // IInspectable slots (inspectable.h is not included: its ::IInspectable clashes with winrt's).
    virtual HRESULT __stdcall GetIids(ULONG*, IID**) = 0;
    virtual HRESULT __stdcall GetRuntimeClassName(HSTRING*) = 0;
    virtual HRESULT __stdcall GetTrustLevel(int*) = 0;
    virtual HRESULT __stdcall TrySetProcessEngine(int32_t engineType, bool* result) = 0; // 0 = System, 1 = InProcess
    virtual HRESULT __stdcall GetForSystemEngine(void* compositionObject, void** result) = 0;
    virtual HRESULT __stdcall GetForInProcessEngine(void* compositionObject, void** result) = 0;
};

// roapi.h would pull in the ABI ::Windows namespace and clash with the C++/WinRT using-directives.
extern "C" __declspec(dllimport) HRESULT __stdcall RoGetActivationFactory(HSTRING, REFIID, void**);

inline winrt::com_ptr<ICompositionEngineStaticsAbi> GetCompositionEngineStatics()
{
    winrt::com_ptr<ICompositionEngineStaticsAbi> statics;
    winrt::hstring name{ L"Microsoft.UI.Composition.CompositionEngine" };
    winrt::check_hresult(RoGetActivationFactory(
        static_cast<HSTRING>(winrt::get_abi(name)), __uuidof(ICompositionEngineStaticsAbi), statics.put_void()));
    return statics;
}
