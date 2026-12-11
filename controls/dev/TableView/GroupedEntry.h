// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

// A group header row; a data row is the app item itself. ElementFactoryGetArgs carries no index, so
// the factory must tell a header from the row value alone: a header cannot be the view's group object.
// GroupItemCount/IsExpanded duplicate the row metadata on purpose: mid-reshape a realized header can
// resolve to a Data index, and PrepareGroupHeaderElement falls back to these.

// Without a real IID, try_as<GroupedEntry>() is not a type test: the default interface of a
// winrt::implements<..., IInspectable> type is IInspectable, which QIs on EVERY WinRT object. Probe
// this tag first; see TryGetGroupedEntry.
struct __declspec(uuid("2E05CF8D-780E-4FBE-84DD-388D0BA5A48B")) IGroupedEntryTag : ::IUnknown {};

// An app object a header row or a TableViewGroupInfo names (the view's group object, or the group's key), held weakly
// when it supports IWeakReferenceSource (which a boxed value can too), so it does not keep the app object, and whatever
// it references (such as the page that holds the table), alive; the table's live groups hold the object they were built
// with through tracker references while its group is shown, so a holder must take the current object on each update.
// An object without IWeakReferenceSource is held strongly, as an identity token.
class GroupObjectReference
{
public:
    GroupObjectReference() = default;
    explicit GroupObjectReference(winrt::IInspectable const& group)
    {
        if (group && group.try_as<::IWeakReferenceSource>())
        {
            m_weak = winrt::make_weak(group);
        }
        else
        {
            m_strong = group;
        }
    }

    // Null once a weakly held group object is gone.
    winrt::IInspectable get() const { return m_strong ? m_strong : m_weak.get(); }

private:
    winrt::weak_ref<winrt::IInspectable> m_weak{ nullptr };
    winrt::IInspectable m_strong{ nullptr };
};

class GroupedEntry : public winrt::implements<GroupedEntry, winrt::IInspectable, IGroupedEntryTag>
{
public:
    GroupedEntry(
        winrt::hstring const& identity,
        winrt::IInspectable const& key,
        int32_t groupItemCount,
        bool isExpanded,
        int32_t level = 0,
        bool hasSubgroups = false,
        winrt::IInspectable const& group = nullptr);

    // The group's stable identity: survives a view that recreates its group objects.
    winrt::hstring const& Identity() const noexcept { return m_identity; }
    // The group's key value (TableViewGroupInfo.Key).
    winrt::IInspectable Key() const { return m_key.get(); }
    // The rows the group holds when expanded.
    int32_t GroupItemCount() const noexcept { return m_groupItemCount; }
    bool IsExpanded() const noexcept { return m_isExpanded; }
    // 0 for a top-level group; a subgroup of a multi-level view is one deeper than its parent.
    int32_t Level() const noexcept { return m_level; }
    // Subgroup headers count as content: a group can have them with no items (explicit GroupNames).
    bool IsExpandable() const noexcept { return m_groupItemCount > 0 || m_hasSubgroups; }
    bool HasSubgroups() const noexcept { return m_hasSubgroups; }
    // The view's group object (TableViewGroupInfo.Group).
    winrt::IInspectable Group() const { return m_group.get(); }

private:
    winrt::hstring m_identity;
    GroupObjectReference m_key;
    int32_t m_groupItemCount{ 0 };
    bool m_isExpanded{ true };
    int32_t m_level{ 0 };
    bool m_hasSubgroups{ false };
    GroupObjectReference m_group;
};

// The only safe way to test a row value for GroupedEntry, and therefore for "is a group header".
inline winrt::com_ptr<GroupedEntry> TryGetGroupedEntry(winrt::IInspectable const& value)
{
    return value && value.try_as<IGroupedEntryTag>() ? value.try_as<GroupedEntry>() : nullptr;
}
