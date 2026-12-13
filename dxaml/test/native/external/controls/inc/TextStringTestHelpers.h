// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <string>

// String helpers shared by the text control integration tests (TextBox, PasswordBox, RichEditBox) and the Automation
// project's Hyperlink automation peer tests (External.Automation has controls\inc on its include path).
namespace TextStringTestHelpers {

    // The characters of 'value', or an empty string for a null (empty) Platform::String.
    inline std::wstring ToStd(Platform::String^ value)
    {
        return value ? std::wstring(value->Data()) : std::wstring();
    }

} // namespace TextStringTestHelpers
