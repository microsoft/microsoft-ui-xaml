// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
#pragma once
#include "EmptyPage.g.h"

namespace winrt::RemovedXamlItemCppWinRT::implementation
{
    struct EmptyPage : EmptyPageT<EmptyPage>
    {
        EmptyPage();
        hstring Title();
    };
}

namespace winrt::RemovedXamlItemCppWinRT::factory_implementation
{
    struct EmptyPage : EmptyPageT<EmptyPage, implementation::EmptyPage>
    {
    };
}
