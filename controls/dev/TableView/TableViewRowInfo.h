// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include <winrt/Windows.Foundation.h>

enum class TableViewRowKind
{
    Data = 0,
    GroupHeader = 1,
};

struct TableViewRowInfo
{
    TableViewRowKind Kind{ TableViewRowKind::Data };
    int32_t Level{ 0 };
    bool IsExpandable{ false };
    bool IsExpanded{ false };
    // GroupHeader: group item count (0 presents a leaf). Otherwise 0 (a tree row's IsExpandable says whether it has
    // children).
    int32_t ChildCount{ 0 };

    // Hierarchical data rows only. PositionInSet is 1-based within the sibling set (a root's group
    // bucket under grouping); ParentIdentity is empty for roots.
    winrt::hstring ParentIdentity;
    uint32_t PositionInSet{ 0 };
    uint32_t SizeOfSet{ 0 };
};

using TableViewRowItemKeySelector = std::function<winrt::hstring(winrt::IInspectable const&)>;

// A group header's expansion identity (what Expand/Collapse take), its GroupBy key, and its state.
struct TableViewGroupExpansionInfo
{
    winrt::hstring Identity;
    winrt::Windows::Foundation::IInspectable Key{ nullptr };
    bool IsExpanded{ false };
    // The view's group object (the group events' Group).
    winrt::Windows::Foundation::IInspectable Group{ nullptr };
};

struct ITableViewRowMetadataProvider
{
    virtual ~ITableViewRowMetadataProvider() = default;

    virtual TableViewRowInfo GetRowInfo(int32_t index) = 0;
    virtual winrt::hstring GetIdentity(int32_t index) = 0;
    // Reverse of GetIdentity. Owned here because this is the only type that knows how a row's
    // identity is derived; consumers that needed it were each scanning every row and calling
    // GetIdentity until one matched.
    virtual bool TryGetIndexForIdentity(winrt::hstring const& identity, int32_t& index) = 0;
    // All three return true when the state changed (collapse included), not the resulting state.
    virtual bool Expand(winrt::hstring const& key) = 0;
    virtual bool Collapse(winrt::hstring const& key) = 0;
    virtual bool Toggle(winrt::hstring const& key) = 0;
    // Whether Expand (desired true), Collapse (false) or Toggle (empty) would change the state; true when unsure.
    virtual bool WouldChangeExpansion(winrt::hstring const& key, std::optional<bool> desired) noexcept = 0;

    // One verb per axis: expanding group headers must not materialize the whole tree.
    virtual void ExpandAllGroups() = 0;
    virtual void CollapseAllGroups() = 0;
    virtual void ExpandAllRows() = 0;
    virtual void CollapseAllRows() = 0;

    // True for tree projections. Leaf roots must still reserve chevron width, which row info alone
    // cannot distinguish from grouped data rows.
    virtual bool IsHierarchicalSource() const { return false; }

    // Expands a tree node and all descendants. No-op for group keys or non-hierarchical sources.
    virtual void ExpandSubtree(winrt::hstring const&) {}

    // Every group in the projection, in display order: O(groups). Empty when the source is not grouped.
    virtual std::vector<TableViewGroupExpansionInfo> GetGroupExpansionInfos() { return {}; }
    // The expansion identity of the group with this stable identity. Empty when it has none.
    virtual winrt::hstring GetGroupExpansionIdentity(winrt::hstring const& /*groupIdentity*/) { return {}; }
    // The group a group expansion identity names. False for node keys and unknown groups.
    virtual bool TryGetGroupExpansionInfo(winrt::hstring const& /*identity*/, TableViewGroupExpansionInfo& /*info*/) { return false; }

    // 1-based position among data rows between adjacent header bands, and that count. Returns false
    // if `rows` isn't the provider's projection, or for flat sources, headers, or out of range.
    virtual bool TryGetGroupMembership(
        winrt::Windows::Foundation::IInspectable const& /*rows*/,
        int32_t /*index*/,
        int32_t& /*positionInGroup*/,
        int32_t& /*groupSize*/)
    {
        return false;
    }

    // A group header's 1-based position and count among the headers between its parent and the parent's next
    // sibling (all top-level headers for a top-level one). Same `rows` contract as TryGetGroupMembership.
    virtual bool TryGetGroupHeaderSet(
        winrt::Windows::Foundation::IInspectable const& /*rows*/,
        int32_t /*index*/,
        int32_t& /*position*/,
        int32_t& /*size*/)
    {
        return false;
    }
};

using TableViewRowMetadataProvider = std::shared_ptr<ITableViewRowMetadataProvider>;
