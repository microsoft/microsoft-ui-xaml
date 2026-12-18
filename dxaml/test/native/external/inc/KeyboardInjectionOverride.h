// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Common {

        class KeyboardInjectionIgnoreEventWaitOverride
        {
        public:

            KeyboardInjectionIgnoreEventWaitOverride(KeyboardWaitKind waitKind)
            {
                TestServices::KeyboardHelper->SetWaitKind(waitKind);
            }

            KeyboardInjectionIgnoreEventWaitOverride() : KeyboardInjectionIgnoreEventWaitOverride(KeyboardWaitKind::Sleep)
            {
            }

            ~KeyboardInjectionIgnoreEventWaitOverride()
            {
                TestServices::KeyboardHelper->SetWaitKind(KeyboardWaitKind::Default);
            }
        };

        // Injects a key-up for each key (key names of the PressKeySequence mini-language, e.g. L"space") without waiting
        // for XAML or for idle, and never throws: for cleanup guards that release keys a failed test left held down.
        // Restores the default wait kind afterwards.
        inline void ReleaseKeysNoThrow(std::initializer_list<const wchar_t*> keys)
        {
            try { TestServices::KeyboardHelper->SetWaitKind(KeyboardWaitKind::None); } catch (...) {}
            for (auto key : keys)
            {
                try { TestServices::KeyboardHelper->PressKeySequence(ref new Platform::String(L"$u$_") + ref new Platform::String(key)); } catch (...) {}
            }
            try { TestServices::KeyboardHelper->SetWaitKind(KeyboardWaitKind::Default); } catch (...) {}
        }
    }
} } } }
