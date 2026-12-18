// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "XamlCompilerPage.xaml.h"

using namespace CustomTypes;
using namespace Platform;
using namespace ::Windows::Foundation;
using namespace ::Windows::Foundation::Collections;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Controls::Primitives;
using namespace Microsoft::UI::Xaml::Data;
using namespace Microsoft::UI::Xaml::Input;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Navigation;

// The Blank Page item template is documented at http://go.microsoft.com/fwlink/?LinkId=402352&clcid=0x409

XamlCompilerPage::XamlCompilerPage()
{
    foo = "Chester";
    showDeferred = true;
    deferredFontFamily = ref new Microsoft::UI::Xaml::Media::FontFamily(L"Consolas");
    deferredFontSize = 20;
    showInherited = true;
}

void XamlCompilerPage::UpdateBindings()
{
    Bindings->Update();
}

void XamlCompilerPage::UnloadDeferredTextBlock()
{
    UnloadObject(deferredTextBlock);
}
