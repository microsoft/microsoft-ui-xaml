// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
#pragma once
#include "MainPage.g.h"

namespace winrt::RemovedXamlItemCppWinRT::implementation
{
    struct MainPage : MainPageT<MainPage>
    {
        MainPage();
        hstring Title();
    };
}

namespace winrt::RemovedXamlItemCppWinRT::factory_implementation
{
    struct MainPage : MainPageT<MainPage, implementation::MainPage>
    {
    };
}
