// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <collection.h>
#include <string>

// Item-source helpers shared by the ItemsControl public API and automation peer coverage tests.
namespace ItemsControlApiCoverageHelpers
{
    inline void VerifyStringValue(const wchar_t* expected, Platform::Object^ actual)
    {
        auto text = dynamic_cast<Platform::String^>(actual);
        VERIFY_IS_NOT_NULL(text);
        VERIFY_ARE_EQUAL(ref new Platform::String(expected), text);
    }

    inline Platform::String^ MakeString(const std::wstring& prefix, int value)
    {
        return ref new Platform::String((prefix + std::to_wstring(value)).c_str());
    }

    // The strings "<prefix>0" .. "<prefix><count - 1>".
    inline Platform::Collections::Vector<Platform::Object^>^ MakeStrings(const std::wstring& prefix, int count)
    {
        auto items = ref new Platform::Collections::Vector<Platform::Object^>();
        for (int i = 0; i < count; i++)
        {
            items->Append(MakeString(prefix, i));
        }
        return items;
    }

    // Groups of the strings "g<group>-<index>".
    inline Platform::Collections::Vector<Platform::Object^>^ MakeGroups(int groupCount, int itemsPerGroup)
    {
        auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
        for (int group = 0; group < groupCount; group++)
        {
            groups->Append(MakeStrings(L"g" + std::to_wstring(group) + L"-", itemsPerGroup));
        }
        return groups;
    }
}
