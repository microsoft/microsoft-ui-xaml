// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "TreeViewSelectedItemChangedEventArgs.h"

TreeViewSelectedItemChangedEventArgs::TreeViewSelectedItemChangedEventArgs(
    winrt::IInspectable const& oldValue,
    winrt::IInspectable const& newValue,
    winrt::TreeViewNode const& oldNode,
    winrt::TreeViewNode const& newNode)
{
    m_oldValue.set(oldValue);
    m_newValue.set(newValue);
    m_oldNode.set(oldNode);
    m_newNode.set(newNode);
}

winrt::IInspectable TreeViewSelectedItemChangedEventArgs::OldValue()
{
    return m_oldValue.get();
}

winrt::IInspectable TreeViewSelectedItemChangedEventArgs::NewValue()
{
    return m_newValue.get();
}

winrt::TreeViewNode TreeViewSelectedItemChangedEventArgs::OldNode()
{
    return m_oldNode.get();
}

winrt::TreeViewNode TreeViewSelectedItemChangedEventArgs::NewNode()
{
    return m_newNode.get();
}
