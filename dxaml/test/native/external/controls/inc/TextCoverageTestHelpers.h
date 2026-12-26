// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

// Small helpers shared by the text control coverage suites (TextBoxView, TextControlFlyout, RichEditBox, RichTextBlock).
// Compare two objects with ControlHelper::AreSameObject; GetIdentity is only for keeping an identity as a value
// (e.g. the sender recorded by an event handler).
namespace TextCoverageTestHelpers {

    // COM identity of an object (0 for null), so different interface pointers of one object compare equal.
    inline uintptr_t GetIdentity(Platform::Object^ object)
    {
        Microsoft::WRL::ComPtr<IUnknown> identity;
        if (object == nullptr || FAILED(reinterpret_cast<IUnknown*>(object)->QueryInterface(IID_PPV_ARGS(&identity))))
        {
            return 0;
        }
        return reinterpret_cast<uintptr_t>(identity.Get());
    }

    // Keyboard and pointer focus checks need the test window in the foreground. IsFocusedWindow alone always reports true
    // when hosted in WPF (XamlIslandRoot), so the foreground window is checked as well.
    inline void EnsureForegroundWindow()
    {
        if (!test_infra::TestServices::Utilities->IsOneCore
            && (!test_infra::TestServices::WindowHelper->IsForegroundWindow || !test_infra::TestServices::WindowHelper->IsFocusedWindow))
        {
            test_infra::TestServices::WindowHelper->RestoreForegroundWindow();
            test_infra::TestServices::WindowHelper->WaitForIdle();
        }
    }
}
