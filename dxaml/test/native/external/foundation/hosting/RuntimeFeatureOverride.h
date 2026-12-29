// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <RuntimeEnabledFeaturesEnum.h>
// TestServices is not available in Win32Explicit, so runtime features are overridden through the test hooks.
#include <HostingCoverageXamlTestHooks.h>

// Overrides a runtime enabled feature for the lifetime of this object. Must be created and destroyed on the Xaml UI
// thread.
class RuntimeFeatureOverride
{
public:
    RuntimeFeatureOverride(RuntimeFeatureBehavior::RuntimeEnabledFeature feature, bool enabled)
        // IXamlTestHooks-win.h declares its own opaque RuntimeEnabledFeature inside HostingCoverageXamlTestHooks; the
        // value is passed through the vtable, so the product enum's value is converted to it.
        : m_feature(static_cast<HostingCoverageXamlTestHooks::RuntimeFeatureBehavior::RuntimeEnabledFeature>(static_cast<int>(feature)))
    {
        m_hooks = HostingCoverageXamlTestHooks::GetForCurrentThread();
        VERIFY_IS_NOT_NULL(m_hooks.Get(), L"IXamlTestHooks should be available on the Xaml UI thread.");
        if (m_hooks)
        {
            m_hooks->SetRuntimeEnabledFeatureOverride(m_feature, enabled, &m_wasEnabled);
        }
    }

    ~RuntimeFeatureOverride()
    {
        if (m_hooks)
        {
            m_hooks->SetRuntimeEnabledFeatureOverride(m_feature, m_wasEnabled, nullptr);
        }
    }

    RuntimeFeatureOverride(const RuntimeFeatureOverride&) = delete;
    RuntimeFeatureOverride& operator=(const RuntimeFeatureOverride&) = delete;

private:
    Microsoft::WRL::ComPtr<HostingCoverageXamlTestHooks::IXamlTestHooks> m_hooks;
    HostingCoverageXamlTestHooks::RuntimeFeatureBehavior::RuntimeEnabledFeature m_feature;
    bool m_wasEnabled = true;
};
