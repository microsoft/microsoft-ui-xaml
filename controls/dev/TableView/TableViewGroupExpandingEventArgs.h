// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "TableViewGroupExpandingEventArgs.g.h"

class TableViewGroupExpandingEventArgs :
    public winrt::implementation::TableViewGroupExpandingEventArgsT<TableViewGroupExpandingEventArgs>
{
public:
    TableViewGroupExpandingEventArgs(winrt::IInspectable const& groupKey, winrt::IInspectable const& group)
        : m_groupKey(groupKey)
        , m_group(group)
    {
    }

    winrt::IInspectable GroupKey() { return m_groupKey; }
    winrt::IInspectable Group() { return m_group; }

private:
    winrt::IInspectable m_groupKey{ nullptr };
    winrt::IInspectable m_group{ nullptr };
};
