// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
#include "pch.h"
#include "MyInfo.h"
#include "MyInfo.g.cpp"
#include <utility>

namespace winrt::BindTestbed::implementation
{
    BindTestbed::MyInfo MyInfo::Parse(hstring const& value)
    {
        auto result = winrt::make<MyInfo>();
        result.Caption(value);
        if (auto callback = std::exchange(OnParse, {}))
        {
            callback();
        }
        return result;
    }
}