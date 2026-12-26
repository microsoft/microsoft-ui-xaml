// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "Vector.h"
#include "TreeViewSelectionChangedEventArgs.h"

TreeViewSelectionChangedEventArgs::TreeViewSelectionChangedEventArgs(
    const winrt::IVector<winrt::IInspectable> addedItems,
    const winrt::IVector<winrt::IInspectable> removedItems,
    const winrt::IVector<winrt::TreeViewNode> addedNodes,
    const winrt::IVector<winrt::TreeViewNode> removedNodes)
{
    m_addedItems.set(addedItems);
    m_removedItems.set(removedItems);
    m_addedNodes.set(addedNodes ? addedNodes : winrt::make<Vector<winrt::TreeViewNode>>());
    m_removedNodes.set(removedNodes ? removedNodes : winrt::make<Vector<winrt::TreeViewNode>>());
}

winrt::IVector<winrt::IInspectable> TreeViewSelectionChangedEventArgs::AddedItems()
{
    return m_addedItems.get();
}

winrt::IVector<winrt::IInspectable> TreeViewSelectionChangedEventArgs::RemovedItems()
{
    return m_removedItems.get();
}

winrt::IVector<winrt::TreeViewNode> TreeViewSelectionChangedEventArgs::AddedNodes()
{
    return m_addedNodes.get();
}

winrt::IVector<winrt::TreeViewNode> TreeViewSelectionChangedEventArgs::RemovedNodes()
{
    return m_removedNodes.get();
}
