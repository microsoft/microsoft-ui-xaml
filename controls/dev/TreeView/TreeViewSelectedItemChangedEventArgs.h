// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once
#include "TreeViewNode.h"

#include "TreeViewSelectedItemChangedEventArgs.g.h"

class TreeViewSelectedItemChangedEventArgs :
    public ReferenceTracker<
        TreeViewSelectedItemChangedEventArgs,
        winrt::implementation::TreeViewSelectedItemChangedEventArgsT,
        winrt::composing,
        winrt::composable>
{
public:
    TreeViewSelectedItemChangedEventArgs(
        winrt::IInspectable const& oldValue,
        winrt::IInspectable const& newValue,
        winrt::TreeViewNode const& oldNode,
        winrt::TreeViewNode const& newNode);

    winrt::IInspectable OldValue();
    winrt::IInspectable NewValue();
    winrt::TreeViewNode OldNode();
    winrt::TreeViewNode NewNode();

private:
    tracker_ref<winrt::IInspectable> m_oldValue{ this };
    tracker_ref<winrt::IInspectable> m_newValue{ this };
    tracker_ref<winrt::TreeViewNode> m_oldNode{ this };
    tracker_ref<winrt::TreeViewNode> m_newNode{ this };
};
