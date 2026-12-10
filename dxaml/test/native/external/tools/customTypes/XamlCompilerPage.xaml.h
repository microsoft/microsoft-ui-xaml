// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "XamlCompilerPage.g.h"

namespace CustomTypes
{
    /// <summary>
    /// An empty page that can be used on its own or navigated to within a Frame.
    /// </summary>
    public ref class XamlCompilerPage sealed
    {
    public:
        XamlCompilerPage();
        property Platform::String^ foo;
        property bool showDeferred;
        property Microsoft::UI::Xaml::Media::FontFamily^ deferredFontFamily;
        property double deferredFontSize;
        property bool showInherited;

        // Never set, so bindings through it don't produce a value.
        property Microsoft::UI::Xaml::Controls::TextBlock^ missingTextBlock;

        // Evaluates the bindings again, after the properties above have changed.
        void UpdateBindings();

        // Unloads deferredTextBlock through the generated helper, without evaluating the bindings.
        void UnloadDeferredTextBlock();
    };
}
