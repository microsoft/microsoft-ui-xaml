// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
#include "pch.h"
#include "EmptyPage.h"
#include "EmptyPage.g.cpp"

namespace winrt::RemovedXamlItemCppWinRT::implementation
{
    EmptyPage::EmptyPage()
    {
        InitializeComponent();
    }

    hstring EmptyPage::Title()
    {
        return L"Empty";
    }
}
