// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
#include "pch.h"
#include "MainPage.h"
#include "MainPage.g.cpp"

namespace winrt::RemovedXamlItemCppWinRT::implementation
{
    MainPage::MainPage()
    {
        InitializeComponent();
    }

    hstring MainPage::Title()
    {
        return L"Main";
    }
}
