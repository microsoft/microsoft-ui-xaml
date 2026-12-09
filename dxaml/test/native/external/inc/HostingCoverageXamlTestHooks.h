// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

// Direct access to IXamlTestHooks for tests that need a hook's own result (for example the handled BOOLEAN of
// InjectWindowMessage, which WindowHelper::InjectWindowMessage drops) or that run where TestServices is unavailable
// (Win32Explicit). IXamlTestHooks is declared with the product's namespace aliases (xaml, wf, ...), which name the
// projected namespaces in a C++/CX test, so the product header is included in a local namespace whose aliases name the
// ABI namespaces. That keeps the product's own interface declaration.
//
// Every header that IXamlTestHooks-win.h includes is included here first, at global scope, so that its #pragma once
// turns the nested includes inside the local namespace into no-ops whatever the including file's include order.
// NamespaceAliases.h is the same header the test pch includes through NamespaceAliasesTest.h. Only the body of
// IXamlTestHooks-win.h is then declared in the local namespace; no other file may include it at global scope.

#include <NamespaceAliases.h>
#include <Microsoft.UI.Xaml.controls.controls.h>
#include <Microsoft.UI.Xaml.private.h>
#include <IXamlTestHooks-log.h>

namespace HostingCoverageXamlTestHooks
{
    namespace wf = ::ABI::Windows::Foundation;
    namespace wfc = ::ABI::Windows::Foundation::Collections;
    namespace wfn = ::ABI::Windows::Foundation::Numerics;
    namespace WUComp = ::ABI::Microsoft::UI::Composition;
    namespace xaml = ::ABI::Microsoft::UI::Xaml;
    namespace xaml_animation = ::ABI::Microsoft::UI::Xaml::Media::Animation;
    namespace xaml_controls = ::ABI::Microsoft::UI::Xaml::Controls;
    namespace xaml_hosting = ::ABI::Microsoft::UI::Xaml::Hosting;
    namespace xaml_input = ::ABI::Microsoft::UI::Xaml::Input;
    namespace xaml_media = ::ABI::Microsoft::UI::Xaml::Media;
    namespace xaml_primitives = ::ABI::Microsoft::UI::Xaml::Controls::Primitives;

#include <IXamlTestHooks-win.h>

    // Must be called on the Xaml UI thread. Returns null if the thread has no Xaml core.
    inline Microsoft::WRL::ComPtr<IXamlTestHooks> GetForCurrentThread()
    {
        Microsoft::WRL::ComPtr<IXamlTestHooks> hooks;
        auto coreHooks = ::Microsoft::UI::Xaml::DxamlCoreTestHooks::GetForCurrentThread();
        if (coreHooks != nullptr)
        {
            (void)reinterpret_cast<IInspectable*>(coreHooks)->QueryInterface(IID_PPV_ARGS(&hooks));
        }
        return hooks;
    }
}
