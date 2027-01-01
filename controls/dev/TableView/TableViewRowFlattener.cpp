// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "TableViewRowFlattener.h"
#include "RowMetadataProvider.h"
#include "GroupedEntry.h"
#include "RuntimeProfiler.h"
#include "ShapingHelpers.h"
#include "ShapingRevoke.h"
#include "TVDiag.h"
#include "TrackedRowsVector.h"

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <limits>
#include <string>
#include <utility>

#include <winrt/Microsoft.UI.Dispatching.h>

namespace
{
    namespace tabularPrimitives = winrt::Microsoft::UI::Xaml::Controls::Tabular::Primitives::implementation;

    TableViewRowItemKeySelector MakeIdentitySelector()
    {
        return [](winrt::IInspectable const& item) -> winrt::hstring
        {
            return TableViewRowFlattener::ObjectIdentity(item);
        };
    }

    uintptr_t CanonicalAddress(winrt::IInspectable const& value)
    {
        if (!value)
        {
            return 0;
        }
        return reinterpret_cast<uintptr_t>(winrt::get_abi(value.as<winrt::Windows::Foundation::IUnknown>()));
    }

    // A key identity (IdentityForKey) taken from an object's address rather than from a scalar value or null: it names
    // that object only while it is alive.
    bool IsObjectKeyIdentity(std::wstring_view keyIdentity)
    {
        constexpr std::wstring_view prefix{ L"cvgroup:" };
        return keyIdentity.starts_with(prefix) && keyIdentity != L"cvgroup:null" && !keyIdentity.substr(prefix.size()).starts_with(L'v');
    }

    // Where a group of a depth-first group list (slices, or the live groups built from them) sits.
    struct GroupPath
    {
        // The parent's identity; empty at the top level.
        winrt::hstring Parent;
        // The group, or a group above it, shares its key with a sibling (one of them has a "#n" suffix).
        bool IsDuplicate{ false };
        // A key path of scalar and null keys only, none shared by a sibling: it names the same group whenever it appears.
        bool IsStable{ false };
    };

    template <typename Group>
    std::vector<GroupPath> GroupPaths(std::vector<Group> const& groups)
    {
        constexpr size_t c_noParent = (std::numeric_limits<size_t>::max)();
        std::vector<GroupPath> paths(groups.size());
        std::vector<size_t> parents(groups.size(), c_noParent);
        std::vector<bool> hasSuffix(groups.size());
        // The identities of the first group of each set of siblings that share a key: the others are "<identity>#n".
        std::unordered_set<std::wstring_view> sharedFirst;
        // The index of the group at each level above the current one.
        std::vector<size_t> ancestors;
        for (size_t i = 0; i < groups.size(); ++i)
        {
            auto const& group = groups[i];
            ancestors.resize((std::min)(ancestors.size(), static_cast<size_t>((std::max)(group.Level, 0))));
            std::wstring_view const identity{ group.Identity };
            std::wstring_view const keyIdentity{ group.KeyIdentity };
            if (ancestors.empty())
            {
                hasSuffix[i] = identity != keyIdentity;
            }
            else
            {
                parents[i] = ancestors.back();
                paths[i].Parent = groups[parents[i]].Identity;
                std::wstring_view const parent{ paths[i].Parent };
                hasSuffix[i] = identity.size() != parent.size() + 1 + keyIdentity.size() || !identity.starts_with(parent) ||
                    identity[parent.size()] != L'/' || !identity.ends_with(keyIdentity);
            }
            if (hasSuffix[i])
            {
                // A key identity is length-prefixed or an address, so the last '#' starts the suffix.
                sharedFirst.insert(identity.substr(0, identity.rfind(L'#')));
            }
            ancestors.push_back(i);
        }
        // Parents come before their children.
        for (size_t i = 0; i < groups.size(); ++i)
        {
            auto const* const parentPath = parents[i] != c_noParent ? &paths[parents[i]] : nullptr;
            const bool isDuplicate = hasSuffix[i] || sharedFirst.contains(std::wstring_view{ groups[i].Identity }) ||
                (parentPath && parentPath->IsDuplicate);
            paths[i].IsDuplicate = isDuplicate;
            paths[i].IsStable = !isDuplicate && !IsObjectKeyIdentity(groups[i].KeyIdentity) && (!parentPath || parentPath->IsStable);
        }
        return paths;
    }

    // The group's key value when its Group object exposes one as a "Key" property (the IGrouping<K,T>
    // idiom, and CollectionViewSource's computed groups), else the Group object itself (null when Group is null).
    winrt::IInspectable GroupKey(winrt::IInspectable const& groupObject)
    {
        auto const group = groupObject.try_as<winrt::Microsoft::UI::Xaml::Data::ICollectionViewGroup>();
        if (!group)
        {
            return groupObject;
        }
        auto key = group.Group();
        if (!key)
        {
            return nullptr;
        }
        if (auto const provider = key.try_as<winrt::Microsoft::UI::Xaml::Data::ICustomPropertyProvider>())
        {
            try
            {
                if (auto const property = provider.GetCustomProperty(L"Key"); property && property.CanRead())
                {
                    // A null key (items whose group value is null) is the key, not a missing one.
                    return property.GetValue(key);
                }
            }
            catch (...)
            {
            }
        }
        return key;
    }

    // Round-trip precision, so distinct values never share an identity; -0 and 0 (and every NaN) are one key, as Equals.
    std::wstring FloatingPointText(double value, int digits)
    {
        if (std::isnan(value))
        {
            return L"nan";
        }
        if (value == 0)
        {
            value = 0;
        }
        wchar_t buffer[40]{};
        swprintf_s(buffer, L"%.*g", digits, value);
        return buffer;
    }

    // A string is length-prefixed, so a key containing '/' or '#' cannot imitate a subgroup path or a duplicate suffix.
    std::optional<winrt::hstring> ScalarIdentity(winrt::IInspectable const& value)
    {
        using winrt::Windows::Foundation::PropertyType;
        auto const scalar = value.try_as<winrt::Windows::Foundation::IPropertyValue>();
        if (!scalar)
        {
            return std::nullopt;
        }

        auto const type = scalar.Type();
        std::wstring text;
        switch (type)
        {
        case PropertyType::String:
        {
            auto const chars = scalar.GetString();
            text = std::to_wstring(chars.size()) + L":";
            text.append(chars.c_str(), chars.size());
            break;
        }
        case PropertyType::Boolean: text = scalar.GetBoolean() ? L"1" : L"0"; break;
        case PropertyType::Char16: text = std::to_wstring(static_cast<uint32_t>(scalar.GetChar16())); break;
        case PropertyType::UInt8: text = std::to_wstring(scalar.GetUInt8()); break;
        case PropertyType::Int16: text = std::to_wstring(scalar.GetInt16()); break;
        case PropertyType::UInt16: text = std::to_wstring(scalar.GetUInt16()); break;
        case PropertyType::Int32: text = std::to_wstring(scalar.GetInt32()); break;
        case PropertyType::UInt32: text = std::to_wstring(scalar.GetUInt32()); break;
        case PropertyType::Int64: text = std::to_wstring(scalar.GetInt64()); break;
        case PropertyType::UInt64: text = std::to_wstring(scalar.GetUInt64()); break;
        case PropertyType::Single: text = FloatingPointText(scalar.GetSingle(), 9); break;
        case PropertyType::Double: text = FloatingPointText(scalar.GetDouble(), 17); break;
        case PropertyType::DateTime: text = std::to_wstring(scalar.GetDateTime().time_since_epoch().count()); break;
        case PropertyType::TimeSpan: text = std::to_wstring(scalar.GetTimeSpan().count()); break;
        case PropertyType::Guid:
        {
            wchar_t buffer[40]{};
            if (::StringFromGUID2(scalar.GetGuid(), buffer, ARRAYSIZE(buffer)) == 0)
            {
                return std::nullopt;
            }
            text = buffer;
            break;
        }
        default:
            return std::nullopt;
        }

        // The type is part of the identity, so 1 and "1" stay distinct groups.
        return winrt::hstring{ L"cvgroup:v" + std::to_wstring(static_cast<int>(type)) + L":" + text };
    }
}

TableViewRowFlattener::TableViewRowFlattener(
    ITrackerHandleManager const* owner,
    std::function<winrt::IInspectable()> pinOwner,
    winrt::Microsoft::UI::Xaml::Data::ICollectionView const& view) :
    m_trackerOwner(owner),
    m_view(owner, view),
    m_pinOwner(std::move(pinOwner)),
    m_flatView(owner),
    m_itemsSourceView(owner),
    m_viewGroups(owner),
    m_groupRows(owner),
    m_groupRowsView(owner)
{
    if (!view)
    {
        throw winrt::hresult_invalid_argument(L"view cannot be null.");
    }

    if (auto const queue = winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread())
    {
        m_uiQueue = winrt::make_weak(queue);
    }

    m_groupRows.set(winrt::make<TrackedRowsVector>().as<winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable>>());
    m_groupRowsView.set(winrt::ItemsSourceView{ m_groupRows.get() });

    m_groupExpansion.SetChangedHandler(
        [this](ShapingHelpers::RowExpansionModel::Change const& change)
        {
            OnGroupExpansionChanged(change);
        });
}

TableViewRowFlattener::~TableViewRowFlattener()
{
    if (m_viewPropertyChangedToken.value)
    {
        // safe_get: the owner can be releasing its tracker references.
        if (auto const notify = m_view.safe_get().try_as<winrt::Microsoft::UI::Xaml::Data::INotifyPropertyChanged>())
        {
            ShapingHelpers::SafeRevokeWith([&] { notify.PropertyChanged(m_viewPropertyChangedToken); });
        }
    }
    if (m_viewGroupsChangedToken.value)
    {
        if (auto const groups = m_viewGroups.safe_get())
        {
            ShapingHelpers::SafeRevokeWith([&] { groups.VectorChanged(m_viewGroupsChangedToken); });
        }
    }
    UnsubscribeFromGroupItems();
}

TableViewRowFlattener::StoredViewGroup::StoredViewGroup(ITrackerHandleManager const* owner, ViewGroup const& group) :
    Identity(group.Identity),
    KeyIdentity(group.KeyIdentity),
    Key(owner, group.Key),
    Items(owner, group.Items),
    Object(owner, group.Object),
    Inner(owner, group.Inner)
{
    Snapshot.reserve(group.Snapshot.size());
    for (auto const& item : group.Snapshot)
    {
        Snapshot.emplace_back(owner, item);
    }
}

TableViewRowFlattener::ViewGroup TableViewRowFlattener::StoredViewGroup::Load() const
{
    ViewGroup group;
    group.Identity = Identity;
    group.Key = Key.get();
    group.KeyIdentity = KeyIdentity;
    group.Items = Items.get();
    group.Snapshot.reserve(Snapshot.size());
    for (auto const& item : Snapshot)
    {
        group.Snapshot.push_back(item.get());
    }
    group.Object = Object.get();
    group.Inner = Inner.get();
    return group;
}

void TableViewRowFlattener::StoreGroups(std::vector<ViewGroup> const& groups)
{
    std::vector<StoredViewGroup> stored;
    stored.reserve(groups.size());
    for (auto const& group : groups)
    {
        stored.emplace_back(m_trackerOwner, group);
    }
    m_groups = std::move(stored);
}

std::vector<TableViewRowFlattener::ViewGroup> TableViewRowFlattener::LoadGroups() const
{
    std::vector<ViewGroup> groups;
    groups.reserve(m_groups.size());
    for (auto const& group : m_groups)
    {
        groups.push_back(group.Load());
    }
    return groups;
}

TableViewRowFlattener::StoredGroupInfo::StoredGroupInfo(ITrackerHandleManager const* owner, GroupInfo const& group) :
    Identity(group.Identity),
    Key(owner, group.Key),
    KeyIdentity(group.KeyIdentity),
    Level(group.Level),
    Group(owner, group.Group),
    InnerGroup(owner, group.InnerGroup)
{
}

TableViewRowFlattener::GroupInfo TableViewRowFlattener::StoredGroupInfo::Load() const
{
    return { Identity, Key.get(), KeyIdentity, Level, Group.get(), InnerGroup.get() };
}

std::vector<TableViewRowFlattener::GroupInfo> TableViewRowFlattener::LiveGroups() const
{
    std::vector<GroupInfo> groups;
    groups.reserve(m_liveGroups.size());
    for (auto const& group : m_liveGroups)
    {
        groups.push_back(group.Load());
    }
    return groups;
}

winrt::hstring TableViewRowFlattener::ObjectIdentity(winrt::IInspectable const& item)
{
    if (!item)
    {
        return {};
    }
    // The canonical IUnknown is the COM identity; boxed copies of one value are distinct rows.
    auto const unknown = item.as<winrt::Windows::Foundation::IUnknown>();
    wchar_t buffer[2 + (sizeof(uintptr_t) * 2) + 1]{};
    swprintf_s(buffer, L"0x%zx", reinterpret_cast<size_t>(winrt::get_abi(unknown)));
    return winrt::hstring{ buffer };
}

void TableViewRowFlattener::AssertOnUiThread() const
{
    MUX_ASSERT(!m_uiQueue.get() || m_uiQueue.get().HasThreadAccess());
}

void TableViewRowFlattener::Start()
{
    std::weak_ptr<TableViewRowFlattener> weakThis = weak_from_this();
    m_isShapingView = static_cast<bool>(m_view.try_as<winrt::Microsoft::UI::Xaml::Data::ICollectionViewShaping>());

    // A shaping view keeps its identity when it starts or stops grouping (WPF): CollectionGroups turns
    // non-null or null and PropertyChanged("CollectionGroups") is raised before the view's Reset.
    // Subscribed before the groups are read: the getters can replace them, and Update attaches that change.
    if (auto const notify = m_view.try_as<winrt::Microsoft::UI::Xaml::Data::INotifyPropertyChanged>())
    {
        m_viewPropertyChangedToken = notify.PropertyChanged(
            [weakThis](winrt::IInspectable const&, winrt::Microsoft::UI::Xaml::Data::PropertyChangedEventArgs const& args)
            {
                // The owner is released after the flattener, whose tracker references it owns.
                winrt::IInspectable owner{ nullptr };
                if (auto strongThis = weakThis.lock(); strongThis && args.PropertyName() == L"CollectionGroups")
                {
                    if ((owner = strongThis->m_pinOwner()))
                    {
                        strongThis->AttachViewGroups();
                    }
                }
            });
    }

    AttachViewGroupsNow();
    Update();
}

bool TableViewRowFlattener::IsBusyWithGroups() const noexcept
{
    return m_attachingViewGroups || m_readingGroups || m_groupRowsInFlight || m_updating;
}

void TableViewRowFlattener::AttachViewGroups()
{
    // Deferred while app code (a GroupItems/Key getter, a group enumerator, a row handler) runs inside a walk of
    // m_groups or the rows: replacing them now would free what the outer loop is reading.
    m_attachViewGroupsPending = true;
    RunPendingAttachViewGroups();
}

void TableViewRowFlattener::RunPendingAttachViewGroups()
{
    if (!m_attachViewGroupsPending || m_runningPendingAttach || IsBusyWithGroups())
    {
        return;
    }

    // A loop, not recursion: an app that swaps its groups again while they are read leaves the flag set again.
    auto const keepAlive = weak_from_this().lock();
    if (!keepAlive)
    {
        return;
    }
    m_runningPendingAttach = true;
    auto const done = wil::scope_exit([this]() noexcept { m_runningPendingAttach = false; });
    int reattaches = 0;
    while (m_attachViewGroupsPending && !IsBusyWithGroups() && WithinReattachCap(reattaches))
    {
        ++reattaches;
        if (AttachViewGroupsNow())
        {
            Update();
        }
    }
}

bool TableViewRowFlattener::WithinReattachCap(int reattaches) noexcept
{
    if (reattaches < c_maxReattachesPerLoop)
    {
        return true;
    }
    // Cleared, not left set: a request still pending would be retried by the next caller and spin again.
    m_attachViewGroupsPending = false;
    TVDiag::LogRetailF(L"[TableView] The ICollectionView changed CollectionGroups on each of %d consecutive reads; keeping the groups read last.",
        c_maxReattachesPerLoop);
    return false;
}

bool TableViewRowFlattener::AttachViewGroupsNow()
{
    std::weak_ptr<TableViewRowFlattener> weakThis = weak_from_this();
    m_attachViewGroupsPending = false;
    m_attachingViewGroups = true;
    auto const done = wil::scope_exit([this]() noexcept { m_attachingViewGroups = false; });
    try
    {
        auto const groups = m_view.get().CollectionGroups();
        if (m_viewGroups == groups)
        {
            return false;
        }

        if (m_viewGroups && m_viewGroupsChangedToken.value)
        {
            ShapingHelpers::SafeRevokeWith([&] { m_viewGroups.get().VectorChanged(m_viewGroupsChangedToken); });
        }
        m_viewGroups.set(nullptr);
        m_viewGroupsChangedToken = {};
        m_groups.clear();
        ++m_viewGroupsGeneration;
        m_readGroupsQueued = false;

        if (groups)
        {
            m_viewGroups.set(groups);
            // The rows of the replaced groups are rebuilt even when the new ones read as the same (or both are empty).
            m_viewGroupsReplaced = true;
            // Subscribe first: the app getters the read calls can change the groups.
            m_viewGroupsChangedToken = groups.VectorChanged(
                [weakThis](winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable> const&,
                    winrt::Windows::Foundation::Collections::IVectorChangedEventArgs const& args)
                {
                    winrt::IInspectable owner{ nullptr };
                    if (auto strongThis = weakThis.lock())
                    {
                        if ((owner = strongThis->m_pinOwner()))
                        {
                            strongThis->OnViewGroupsChanged(args.CollectionChange());
                        }
                    }
                });
            ReadViewGroups();
        }
    }
    catch (...)
    {
        TVDiag::LogRetailF(L"[TableView] The ICollectionView's groups could not be read (HRESULT 0x%08X); showing its items ungrouped.",
            static_cast<unsigned int>(winrt::to_hresult()));
        if (m_viewGroups && m_viewGroupsChangedToken.value)
        {
            ShapingHelpers::SafeRevokeWith([&] { m_viewGroups.get().VectorChanged(m_viewGroupsChangedToken); });
        }
        m_viewGroups.set(nullptr);
        m_viewGroupsChangedToken = {};
        m_viewGroupsReplaced = false;
        m_groups.clear();
        ++m_viewGroupsGeneration;
        m_readGroupsQueued = false;
    }
    return true;
}

void TableViewRowFlattener::Update()
{
    // A request raised while the rows are being published (an app handler of the change) runs once
    // the publication unwinds, against the declaration in force then.
    if (m_updating)
    {
        m_updatePending = true;
        return;
    }

    auto const keepAlive = shared_from_this();
    {
        m_updating = true;
        auto const done = wil::scope_exit([this]() noexcept { m_updating = false; });
        int reattaches = 0;
        do
        {
            m_updatePending = false;
            // A CollectionGroups change raised by app code during the last pass: attached here, between passes.
            if (CanAttachViewGroupsInUpdate() && WithinReattachCap(reattaches))
            {
                ++reattaches;
                AttachViewGroupsNow();
            }
            UpdateCore();
        } while (m_updatePending || (CanAttachViewGroupsInUpdate() && WithinReattachCap(reattaches)));
    }

    RaiseRowsChanged();
    // Once the flat rows are published, the grouped rows of the old groups are not shown: they no longer hold their items.
    if (m_kind == Kind::Flat && !m_updating)
    {
        ReleaseGroupRows();
    }
    RunPendingAttachViewGroups();
}

bool TableViewRowFlattener::CanAttachViewGroupsInUpdate() const noexcept
{
    return m_attachViewGroupsPending && !m_attachingViewGroups && !m_readingGroups && !m_groupRowsInFlight;
}

void TableViewRowFlattener::SetKind(Kind kind, winrt::ItemsSourceView const& rows)
{
    if (m_kind != kind)
    {
        m_rowMetadataStale = true;
    }
    m_itemsSourceView.set(rows);
    m_kind = kind;
}

void TableViewRowFlattener::UpdateCore()
{
    if (!m_viewGroups)
    {
        DetachGroupRows();
        if (!m_flatView)
        {
            m_flatView.set(winrt::ItemsSourceView{ m_view.get() });
        }
        // The view itself: its fine-grained changes reach the repeater as they are.
        SetKind(Kind::Flat, m_flatView.get());
    }
    else if (m_kind != Kind::Grouped)
    {
        DetachGroupRows();
        // A bulk state requested before these rows were grouped (and published): no header is shown yet.
        if (auto const staged = std::exchange(m_stagedBulkExpansion, std::nullopt))
        {
            m_groupExpansion.SetAllExpandedSilently(*staged);
        }
        AttachGroupRows();
        SetKind(Kind::Grouped, m_groupRowsView.get());
    }
}

TableViewRowMetadataProvider TableViewRowFlattener::RowMetadata()
{
    if (m_kind != Kind::Grouped)
    {
        return nullptr;
    }
    if (!m_rowMetadataStale)
    {
        if (auto existing = m_rowMetadata.lock())
        {
            return existing;
        }
    }

    auto const created = tabularPrimitives::RowMetadataProvider::CreateForGroupedRows(shared_from_this(), MakeIdentitySelector());
    m_rowMetadata = created;
    m_rowMetadataStale = false;
    return created;
}

void TableViewRowFlattener::RaiseRowsChanged() const
{
    if (auto const handler = m_rowsChanged)
    {
        handler();
    }
}

std::optional<winrt::hstring> TableViewRowFlattener::TryResolveGroupForKey(winrt::IInspectable const& key) const
{
    if (!m_viewGroups || m_kind != Kind::Grouped)
    {
        return std::nullopt;
    }

    auto const keyIdentity = IdentityForKey(key);
    StoredGroupInfo const* subgroup = nullptr;
    bool ambiguous = false;
    for (auto const& group : m_liveGroups)
    {
        if (group.KeyIdentity != keyIdentity)
        {
            continue;
        }
        if (group.Level == 0)
        {
            return group.Identity;
        }
        ambiguous = ambiguous || subgroup;
        subgroup = &group;
    }
    return subgroup && !ambiguous ? std::optional<winrt::hstring>{ subgroup->Identity } : std::nullopt;
}

std::optional<winrt::hstring> TableViewRowFlattener::TryResolveGroupForObject(winrt::IInspectable const& group) const
{
    if (!group || !m_viewGroups || m_kind != Kind::Grouped)
    {
        return std::nullopt;
    }

    auto const address = CanonicalAddress(group);
    for (auto const& live : m_liveGroups)
    {
        if (CanonicalAddress(live.Group.get()) == address || (live.InnerGroup && CanonicalAddress(live.InnerGroup.get()) == address))
        {
            return live.Identity;
        }
    }
    return std::nullopt;
}

std::optional<std::vector<winrt::hstring>> TableViewRowFlattener::TryGetGroupPathOfItem(
    std::function<bool(winrt::IInspectable const&)> const& matches) const
{
    if (!m_viewGroups || m_kind != Kind::Grouped)
    {
        return std::nullopt;
    }

    // Slices come depth first, each one level below its parent, with the identities the rows were built with.
    std::vector<winrt::hstring> path;
    for (auto const& slice : ReadGroupSlices())
    {
        path.resize((std::min)(path.size(), static_cast<size_t>((std::max)(slice.Level, 0))));
        path.push_back(slice.Identity);
        if (slice.IsBottomLevel && std::any_of(slice.Items.begin(), slice.Items.end(), matches))
        {
            return path;
        }
    }
    return std::nullopt;
}

uint32_t TableViewRowFlattener::SourceRowCount() const
{
    return m_view.get().Size();
}

// --- The view's groups ----------------------------------------------------------------------------

// A view may recreate its group objects on every recompute (CollectionViewSource shaping does), so a
// group is identified by its key value rather than by the group object's address.
winrt::hstring TableViewRowFlattener::IdentityForKey(winrt::IInspectable const& key)
{
    winrt::IInspectable identityObject{ nullptr };
    return IdentityForKey(key, identityObject);
}

winrt::hstring TableViewRowFlattener::IdentityForKey(winrt::IInspectable const& key, winrt::IInspectable& identityObject)
{
    identityObject = nullptr;
    if (!key)
    {
        return L"cvgroup:null";
    }
    if (auto identity = ScalarIdentity(key))
    {
        return *identity;
    }

    // A computed group exposes its key as a "Key" property (the IGrouping<K,T> idiom).
    if (auto const provider = key.try_as<winrt::Microsoft::UI::Xaml::Data::ICustomPropertyProvider>())
    {
        try
        {
            if (auto const property = provider.GetCustomProperty(L"Key"); property && property.CanRead())
            {
                auto const value = property.GetValue(key);
                if (!value)
                {
                    return L"cvgroup:null";
                }
                if (auto identity = ScalarIdentity(value))
                {
                    return *identity;
                }
                wchar_t buffer[48];
                swprintf_s(buffer, L"cvgroup:k%p", reinterpret_cast<void*>(CanonicalAddress(value)));
                identityObject = value;
                return winrt::hstring{ buffer };
            }
        }
        catch (...)
        {
        }
    }

    wchar_t buffer[48];
    swprintf_s(buffer, L"cvgroup:%p", reinterpret_cast<void*>(CanonicalAddress(key)));
    identityObject = key;
    return winrt::hstring{ buffer };
}

bool TableViewRowFlattener::KeyIdentityRunsAppCode(winrt::IInspectable const& key)
{
    return key && !ScalarIdentity(key) && key.try_as<winrt::Microsoft::UI::Xaml::Data::ICustomPropertyProvider>();
}

void TableViewRowFlattener::OnViewGroupsChanged(winrt::Windows::Foundation::Collections::CollectionChange change)
{
    // A shaping view rebuilds its groups as one Reset raised once they are complete, so it is read now.
    if (m_isShapingView && change == winrt::Windows::Foundation::Collections::CollectionChange::Reset)
    {
        ReadViewGroupsNow();
        return;
    }

    // Other views replace their groups in several notifications (an IsSourceGrouped CollectionViewSource
    // clears and refills them), and a shaping view adds or removes a group before its items follow. Read
    // them once the view has finished, so the grouped rows never see a partial group set: that would drop
    // the expansion state of the groups missing from it.
    if (m_readGroupsQueued)
    {
        return;
    }
    if (auto const queue = winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread())
    {
        std::weak_ptr<TableViewRowFlattener> weakThis = weak_from_this();
        m_readGroupsQueued = queue.TryEnqueue([weakThis, generation = m_viewGroupsGeneration]()
        {
            winrt::IInspectable owner{ nullptr };
            auto const strongThis = weakThis.lock();
            owner = strongThis ? strongThis->m_pinOwner() : nullptr;
            if (owner && strongThis->m_viewGroupsGeneration == generation)
            {
                strongThis->m_readGroupsQueued = false;
                strongThis->ReadViewGroupsNow();
            }
        });
        if (m_readGroupsQueued)
        {
            return;
        }
    }
    ReadViewGroupsNow();
}

void TableViewRowFlattener::ReadViewGroupsNow() noexcept
{
    try
    {
        ReadViewGroups();
    }
    catch (...)
    {
        TVDiag::LogRetailF(L"[TableView] Reading the view's CollectionGroups failed (HRESULT 0x%08X).",
            static_cast<unsigned int>(winrt::to_hresult()));
    }
}

void TableViewRowFlattener::ReadViewGroups()
{
    // A change raised while the groups are being replaced is applied once they are.
    if (m_readingGroups)
    {
        m_readGroupsPending = true;
        return;
    }

    auto const keepAlive = shared_from_this();
    bool changed = false;
    do
    {
        m_readingGroups = true;
        m_readGroupsPending = false;
        auto const done = wil::scope_exit([this]() noexcept { m_readingGroups = false; });
        if (!m_viewGroups)
        {
            break;
        }

        std::vector<ViewGroup> groups;
        // Identities are unambiguous (ScalarIdentity), so "#n" cannot collide with another key: no probing.
        std::unordered_map<winrt::hstring, uint32_t> identityCounts;
        auto const viewGroups = m_viewGroups.get();
        uint32_t const groupCount = viewGroups.Size();
        groups.reserve(groupCount);
        for (uint32_t g = 0; g < groupCount; ++g)
        {
            auto const groupObject = viewGroups.GetAt(g);
            if (!groupObject)
            {
                continue;
            }

            ViewGroup group;
            group.Object = groupObject;
            group.Key = GroupKey(groupObject);
            group.KeyIdentity = IdentityForKey(group.Key);
            group.Identity = group.KeyIdentity;
            // Two groups with one key stay two groups.
            if (auto const count = ++identityCounts[group.Identity]; count > 1)
            {
                group.Identity = group.Identity + L"#" + winrt::to_hstring(count);
            }

            if (auto const viewGroup = groupObject.try_as<winrt::Microsoft::UI::Xaml::Data::ICollectionViewGroup>())
            {
                group.Items = viewGroup.GroupItems();
                if (auto const inner = viewGroup.Group())
                {
                    group.Inner = inner.try_as<winrt::Microsoft::UI::Xaml::Data::ICollectionViewGroup>();
                }
            }
            if (!group.Items)
            {
                group.Items = groupObject.try_as<winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable>>();
            }
            if (!group.Items)
            {
                // A group that is only enumerable is read once; the next CollectionGroups change re-reads it.
                group.Snapshot = ShapingHelpers::EnumerateInspectableItems(groupObject);
            }
            groups.push_back(std::move(group));
        }

        // The same groups over the same item collections need no Reset. A group object replaced over them (an app
        // view's group re-created with its key and items) is updated in place.
        bool same = !std::exchange(m_viewGroupsReplaced, false) && groups.size() == m_groups.size();
        std::vector<size_t> replacedObjects;
        for (size_t i = 0; same && i < groups.size(); ++i)
        {
            same = groups[i].Identity == m_groups[i].Identity && groups[i].Items && groups[i].Items == m_groups[i].Items.get() &&
                groups[i].Inner == m_groups[i].Inner.get();
            if (same && groups[i].Object != m_groups[i].Object.get())
            {
                replacedObjects.push_back(i);
            }
        }

        StoreGroups(groups);
        if (!same)
        {
            if (m_groupRowsAttached)
            {
                RebuildGroupRows();
            }
            changed = true;
        }
        else if (!replacedObjects.empty() && m_groupRowsAttached)
        {
            RefreshGroupObjects(replacedObjects);
        }
    } while (m_readGroupsPending);

    if (changed && m_kind == Kind::Grouped && !m_updating)
    {
        RaiseRowsChanged();
    }
    RunPendingAttachViewGroups();
}

void TableViewRowFlattener::RefreshGroupObjects(std::vector<size_t> const& indexes)
{
    if (m_groupRowsInFlight)
    {
        m_groupRowsPending = true;
        return;
    }

    // Read before any row changes: their handlers can replace m_groups.
    struct Replaced
    {
        winrt::hstring Identity;
        winrt::IInspectable Key{ nullptr };
        winrt::IInspectable Object{ nullptr };
    };
    std::vector<Replaced> replaced;
    for (auto const index : indexes)
    {
        replaced.push_back({ m_groups[index].Identity, m_groups[index].Key.get(), m_groups[index].Object.get() });
    }

    for (auto const& group : replaced)
    {
        for (auto& live : m_liveGroups)
        {
            if (live.Level == 0 && live.Identity == group.Identity)
            {
                live.Key.set(group.Key);
                live.Group.set(group.Object);
            }
        }
    }

    bool runPending = false;
    {
        m_groupRowsInFlight = true;
        m_groupRowsPending = false;
        auto resetGuard = wil::scope_exit([this, &runPending]() noexcept
        {
            m_groupRowsInFlight = false;
            runPending = m_groupRowsPending;
            m_groupRowsPending = false;
        });

        // A header row is immutable: one Replace per header carries the new group object, without a Reset.
        auto const rows = m_groupRows.get();
        for (auto const& group : replaced)
        {
            const uint32_t count = rows.Size();
            for (uint32_t i = 0; i < count; ++i)
            {
                auto const entry = TryGetGroupedEntry(rows.GetAt(i));
                if (entry && entry->Level() == 0 && entry->Identity() == group.Identity)
                {
                    rows.SetAt(i, winrt::make<GroupedEntry>(entry->Identity(), group.Key, entry->GroupItemCount(),
                        entry->IsExpanded(), entry->Level(), entry->HasSubgroups(), group.Object));
                    break;
                }
            }
        }
    }

    if (runPending)
    {
        RebuildGroupRows();
    }
}

// --- Grouped rows ---------------------------------------------------------------------------------

winrt::hstring TableViewRowFlattener::GroupIntentKey(winrt::hstring const& groupIdentity)
{
    return L"identity:" + groupIdentity;
}

void TableViewRowFlattener::AttachGroupRows()
{
    if (!std::exchange(m_groupRowsProfiled, true))
    {
        __RP_Marker_ClassById(RuntimeProfiler::ProfId_GroupedSourceAdapter);
    }
    m_groupRowsAttached = true;
    RebuildGroupRows();
}

void TableViewRowFlattener::DetachGroupRows()
{
    UnsubscribeFromGroupItems();
    m_groupRowsAttached = false;
}

std::vector<TableViewRowFlattener::GroupSlice> TableViewRowFlattener::ReadGroupSlices(ObserveGroupVector const& observe) const
{
    std::vector<GroupSlice> slices;
    if (m_groupRowsAttached)
    {
        // A copy: the group enumerators and GroupItems/Group/Key getters below are app code, which can replace m_groups
        // (a re-read of the view's groups). That re-read schedules its own rebuild of the rows.
        auto const groups = LoadGroups();
        // A shaping view raises every change below a top-level group on that group's items too, so only those are
        // observed; any other view's subgroup and leaf vectors are observed as well.
        const bool observeNested = !m_isShapingView;
        slices.reserve(groups.size());
        for (auto const& group : groups)
        {
            GroupSlice slice;
            slice.Identity = group.Identity;
            slice.Key = group.Key;
            slice.KeyIdentity = group.KeyIdentity;
            slice.Group = group.Object;
            slice.InnerGroup = group.Inner;
            if (group.Items)
            {
                // Observed before it is read: a change made meanwhile rebuilds the rows again.
                if (observe)
                {
                    observe(group.Items);
                }
                slice.Items = ShapingHelpers::EnumerateInspectableItems(group.Items);
            }
            else
            {
                slice.Items = group.Snapshot;
            }
            if (group.Inner)
            {
                AppendSubgroupSlices(group.Inner, std::move(slice), slices, false, observe, observeNested);
            }
            else if (auto const parent = AsParentGroup(group.Object, slice.Items))
            {
                // A group the app supplies itself, named by its Group, whose GroupItems are its subgroups.
                slice.Items.clear();
                AppendSubgroupSlices(parent, std::move(slice), slices, true, observe, observeNested);
            }
            else
            {
                slices.push_back(std::move(slice));
            }
        }
    }
    return slices;
}

// A group above the bottom level: an ICollectionViewGroup whose items are groups, unless ICollectionViewGroup2 reports it
// at the bottom level.
winrt::Microsoft::UI::Xaml::Data::ICollectionViewGroup TableViewRowFlattener::AsParentGroup(
    winrt::IInspectable const& groupObject, std::vector<winrt::IInspectable> const& items)
{
    using winrt::Microsoft::UI::Xaml::Data::ICollectionViewGroup;
    auto const group = groupObject ? groupObject.try_as<ICollectionViewGroup>() : nullptr;
    if (!group || items.empty() || !items.front() || !items.front().try_as<ICollectionViewGroup>())
    {
        return nullptr;
    }
    if (auto const group2 = group.try_as<winrt::Microsoft::UI::Xaml::Data::ICollectionViewGroup2>(); group2 && group2.IsBottomLevel())
    {
        return nullptr;
    }
    return group;
}

// A multi-level view (WPF: nested CollectionViewGroups): a group whose GroupItems are groups is followed by its
// subgroups' slices, one level deeper, depth first. An explicit stack, not recursion: the groups are app objects, and
// one that contains itself (or a cycle of them) is shown once, as is anything deeper than c_maxGroupDepth.
// leavesFromGroupItems: the group's leaves were not read (its Group is not the vector of its leaves, as an app's group
// can have), so a bottom-level group's GroupItems are its rows, and they are observed.
// observeNested: the subgroup and leaf vectors are observed too.
void TableViewRowFlattener::AppendSubgroupSlices(
    winrt::Microsoft::UI::Xaml::Data::ICollectionViewGroup const& group,
    GroupSlice&& slice,
    std::vector<GroupSlice>& slices,
    bool leavesFromGroupItems,
    ObserveGroupVector const& observe,
    bool observeNested)
{
    using winrt::Microsoft::UI::Xaml::Data::ICollectionViewGroup;
    static constexpr size_t c_maxGroupDepth{ 64 };

    struct Frame
    {
        winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable> Children{ nullptr };
        uint32_t Count{ 0 };
        uint32_t Next{ 0 };
        winrt::hstring Identity;
        int32_t Level{ 0 };
        std::unordered_map<winrt::hstring, uint32_t> IdentityCounts;
        // The index in slices of the group's own slice when its count is the sum of its bottom-level groups' items.
        std::optional<size_t> CountedSlice;
    };
    std::vector<Frame> stack;
    // Holds each visited group for the walk, so an app vector that hands out a new group object per GetAt cannot free one
    // and reuse its address for a different subgroup (which would then be skipped as visited).
    std::unordered_map<uintptr_t, ICollectionViewGroup> visited;

    // Appends the slice; a group whose items are groups also opens a frame for its subgroups.
    auto const open = [&stack, &visited, &slices, &observe, observeNested](ICollectionViewGroup const& current, GroupSlice&& currentSlice, bool fromGroupItems)
    {
        visited.emplace(CanonicalAddress(current), current);
        auto const children = current.GroupItems();
        // Observed before they are read: a change made meanwhile rebuilds the rows again.
        if (children && observe && (observeNested || fromGroupItems))
        {
            observe(children);
        }
        // A bottom-level group's items are rows even when they are groups themselves.
        auto const group2 = current.try_as<winrt::Microsoft::UI::Xaml::Data::ICollectionViewGroup2>();
        auto const firstChild = (!group2 || !group2.IsBottomLevel()) && children && children.Size() > 0 ? children.GetAt(0) : nullptr;
        const bool isBottomLevel = !firstChild || !firstChild.try_as<ICollectionViewGroup>();
        if (isBottomLevel || stack.size() >= c_maxGroupDepth)
        {
            if (isBottomLevel && fromGroupItems && children)
            {
                currentSlice.Items = ShapingHelpers::EnumerateInspectableItems(children);
            }
            slices.push_back(std::move(currentSlice));
            return;
        }

        Frame frame;
        frame.Children = children;
        frame.Count = children.Size();
        frame.Identity = currentSlice.Identity;
        frame.Level = currentSlice.Level;
        currentSlice.IsBottomLevel = false;
        if (fromGroupItems)
        {
            // Its leaves were not read: it counts the app's ItemCount, else the items of its bottom-level groups.
            if (group2)
            {
                currentSlice.ItemCount = group2.ItemCount();
            }
            else
            {
                frame.CountedSlice = slices.size();
            }
        }
        slices.push_back(std::move(currentSlice));
        stack.push_back(std::move(frame));
    };

    open(group, std::move(slice), leavesFromGroupItems);
    while (!stack.empty())
    {
        auto& frame = stack.back();
        if (frame.Next >= frame.Count)
        {
            if (frame.CountedSlice)
            {
                // Every slice after the group's own is below it.
                size_t leafCount = 0;
                for (size_t i = *frame.CountedSlice + 1; i < slices.size(); ++i)
                {
                    leafCount += slices[i].IsBottomLevel ? slices[i].Items.size() : 0;
                }
                slices[*frame.CountedSlice].ItemCount = static_cast<int32_t>(leafCount);
            }
            stack.pop_back();
            continue;
        }

        auto const subgroup = frame.Children.GetAt(frame.Next++).try_as<ICollectionViewGroup>();
        if (!subgroup || visited.contains(CanonicalAddress(subgroup)))
        {
            continue;
        }

        GroupSlice child;
        child.Group = subgroup;
        child.Key = GroupKey(subgroup);
        child.KeyIdentity = IdentityForKey(child.Key);
        auto const childIdentity = frame.Identity + L"/" + child.KeyIdentity;
        child.Identity = childIdentity;
        if (auto const count = ++frame.IdentityCounts[childIdentity]; count > 1)
        {
            child.Identity = childIdentity + L"#" + winrt::to_hstring(count);
        }
        child.Level = frame.Level + 1;
        auto const leaves = subgroup.Group().try_as<winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable>>();
        if (leaves)
        {
            if (observe && observeNested)
            {
                observe(leaves);
            }
            child.Items = ShapingHelpers::EnumerateInspectableItems(leaves);
        }
        // May grow the stack: frame is not used after this.
        open(subgroup, std::move(child), !leaves);
    }
}

std::vector<winrt::IInspectable> TableViewRowFlattener::ReadGroupItems(winrt::hstring const& groupIdentity) const
{
    if (m_groupRowsAttached)
    {
        for (auto const& stored : m_groups)
        {
            if (stored.Identity == groupIdentity)
            {
                // Copied before the enumeration (app code) can replace m_groups.
                auto const group = stored.Load();
                return group.Items ? ShapingHelpers::EnumerateInspectableItems(group.Items) : group.Snapshot;
            }
        }
    }
    return {};
}

void TableViewRowFlattener::RebuildGroupRows()
{
    AssertOnUiThread();

    if (m_groupRowsInFlight)
    {
        // A change notification raised synchronously inside ReplaceAll re-entered: run once after unwind.
        m_groupRowsPending = true;
        return;
    }

    bool runPending = false;
    do
    {
        m_groupRowsInFlight = true;
        m_groupRowsPending = false;
        auto resetGuard = wil::scope_exit([this, &runPending]() noexcept
        {
            m_groupRowsInFlight = false;
            runPending = m_groupRowsPending;
            m_groupRowsPending = false;
        });

        // The previous subscriptions are kept until the rows are read, and each vector is observed before it is read: a
        // change made meanwhile (by the app code the read runs) rebuilds the rows again.
        auto previousSubscriptions = std::exchange(m_groupItemsSubscriptions, {});
        auto revokePrevious = wil::scope_exit([&previousSubscriptions]() noexcept { RevokeGroupItemsSubscriptions(previousSubscriptions); });
        std::unordered_set<uintptr_t> observed;
        ObserveGroupVector const observe = [this, &observed](winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable> const& items)
        {
            if (items && observed.insert(CanonicalAddress(items)).second)
            {
                SubscribeToGroupItems(items);
            }
        };
        auto slices = ReadGroupSlices(observe);
        revokePrevious.reset();
        // App code, as the read above. The history and initial states below are computed without any.
        uint64_t pendingVersion = 0;
        auto const pendingKeyIdentities = ReadPendingGroupKeyIdentities(pendingVersion);

        // A group object shown under another identity before (one of several groups with one key, after an earlier one
        // left) keeps its own expansion. The automation elements of the identity it takes (which named another group)
        // and of the one it leaves (which a later group can take) are retired. All states are read before any is moved.
        std::vector<winrt::hstring> reassigned;
        {
            std::unordered_map<uintptr_t, winrt::hstring> previousIdentities;
            std::unordered_map<winrt::hstring, uintptr_t> previousObjects;
            for (auto const& live : m_liveGroups)
            {
                if (live.Group)
                {
                    previousIdentities.emplace(CanonicalAddress(live.Group.get()), live.Identity);
                    previousObjects.emplace(live.Identity, CanonicalAddress(live.Group.get()));
                }
            }
            std::vector<std::pair<winrt::hstring, bool>> carried;
            for (auto const& slice : slices)
            {
                auto const address = CanonicalAddress(slice.Group);
                auto const previous = address ? previousIdentities.find(address) : previousIdentities.end();
                auto const sameObject = previousObjects.find(slice.Identity);
                if (previous != previousIdentities.end() && previous->second != slice.Identity &&
                    (sameObject == previousObjects.end() || sameObject->second != address))
                {
                    reassigned.push_back(slice.Identity);
                    reassigned.push_back(previous->second);
                    carried.emplace_back(GroupIntentKey(slice.Identity), m_groupExpansion.IsExpanded(GroupIntentKey(previous->second)));
                }
            }
            for (auto const& [intentKey, isExpanded] : carried)
            {
                m_groupExpansion.SetExpandedSilently(intentKey, isExpanded);
            }
        }

        // Initial expansion applies to a header shown for the first time. Part of this build: no event, no extra Reset.
        UpdateGroupHistory(slices);
        auto const initialStates = InitialGroupExpansionFor(slices, pendingKeyIdentities);
        if (!m_rowsPublished)
        {
            m_privateBuildVersion = m_initialGroupExpansion ? m_initialGroupExpansion->Version : 0;
            m_privatePendingVersion = pendingVersion;
            m_privateInitialStates.clear();
            m_privateShownGroups.clear();
        }

        // One Reset for the whole set: per-item Adds during a known full rebuild cost one layout pass each.
        std::vector<winrt::IInspectable> built;
        std::unordered_set<winrt::hstring> liveKeys;
        std::vector<GroupInfo> liveGroups;
        // Slices deeper than a collapsed group's level are hidden under it.
        int32_t collapsedLevel = (std::numeric_limits<int32_t>::max)();
        bool hasSubgroupRows = false;

        for (size_t sliceIndex = 0; sliceIndex < slices.size(); ++sliceIndex)
        {
            auto& slice = slices[sliceIndex];
            auto const intentKey = GroupIntentKey(slice.Identity);
            liveKeys.insert(intentKey);
            liveGroups.push_back({ slice.Identity, slice.Key, slice.KeyIdentity, slice.Level, slice.Group, slice.InnerGroup });
            hasSubgroupRows = hasSubgroupRows || slice.Level > 0;

            if (slice.Level <= collapsedLevel)
            {
                // The header is shown: the first time, it takes its initial expansion. A subgroup hidden under a
                // collapsed group waits until its header is shown. A private build (before PublishRows) only shows the
                // state: the next build applies the entries current then, and PublishRows keeps the last build's.
                auto const initialState = sliceIndex < initialStates.size() ? initialStates[sliceIndex] : std::nullopt;
                bool isExpanded = false;
                if (m_rowsPublished)
                {
                    if (m_seenGroupIdentities.insert(slice.Identity).second && initialState)
                    {
                        m_groupExpansion.SetExpandedSilently(intentKey, *initialState);
                    }
                    isExpanded = m_groupExpansion.IsExpanded(intentKey);
                }
                else
                {
                    m_privateShownGroups.push_back(slice.Identity);
                    if (initialState)
                    {
                        m_privateInitialStates.emplace_back(slice.Identity, *initialState);
                    }
                    isExpanded = initialState.value_or(m_groupExpansion.IsExpanded(intentKey));
                }
                collapsedLevel = isExpanded ? (std::numeric_limits<int32_t>::max)() : slice.Level;

                // An empty group keeps its header: it stays targetable.
                const int32_t groupItemCount = slice.ItemCount.value_or(static_cast<int32_t>(slice.Items.size()));
                built.push_back(winrt::make<GroupedEntry>(slice.Identity, slice.Key, groupItemCount, isExpanded, slice.Level, !slice.IsBottomLevel, slice.Group));
                if (isExpanded && slice.IsBottomLevel)
                {
                    built.insert(built.end(), slice.Items.begin(), slice.Items.end());
                }
            }
        }

        m_liveGroups.clear();
        m_liveGroups.reserve(liveGroups.size());
        for (auto const& group : liveGroups)
        {
            m_liveGroups.emplace_back(m_trackerOwner, group);
        }
        m_hasSubgroupRows = hasSubgroupRows;
        // Silent: pruning a dead key changes no live key's state.
        m_groupExpansion.RetainOnly(liveKeys);

        if (!reassigned.empty() && m_groupsReassigned)
        {
            m_groupsReassigned(reassigned);
        }
        m_groupRows.get().ReplaceAll(built);
    } while (runPending);

    RunPendingAttachViewGroups();
}

// The history of the groups this build shows, from the groups of the previous build (m_liveGroups, not replaced yet):
// - The same group object, at its identity or moved to another one, keeps its own history.
// - A new group object at an identity another group had is the same group (a view that re-creates its group objects),
//   unless that group is still in the rows (it moved: the new one took its identity), the new one is below a group that
//   is new, or it is one of several siblings with a key and another of its siblings stayed (it replaced one of them).
// - A group that was not in the rows has history only if it was kept when it left: for a stable key path (GroupPath).
// Everything is read before anything changes.
void TableViewRowFlattener::UpdateGroupHistory(std::vector<GroupSlice> const& slices)
{
    auto const previousPaths = GroupPaths(m_liveGroups);
    std::unordered_map<uintptr_t, winrt::hstring> previousIdentityOfObject;
    std::unordered_map<winrt::hstring, uintptr_t> previousObjectAt;
    for (auto const& live : m_liveGroups)
    {
        if (auto const address = CanonicalAddress(live.Group.get()))
        {
            previousIdentityOfObject.emplace(address, live.Identity);
            previousObjectAt.emplace(live.Identity, address);
        }
    }
    std::unordered_set<uintptr_t> objects;
    objects.reserve(slices.size());
    for (auto const& slice : slices)
    {
        if (auto const address = CanonicalAddress(slice.Group))
        {
            objects.insert(address);
        }
    }
    // The parents (empty for the top level) one of whose previous groups is still in the rows.
    std::unordered_set<winrt::hstring> parentsKeepingAGroup;
    for (size_t i = 0; i < m_liveGroups.size(); ++i)
    {
        if (auto const address = CanonicalAddress(m_liveGroups[i].Group.get()); address && objects.contains(address))
        {
            parentsKeepingAGroup.insert(previousPaths[i].Parent);
        }
    }

    auto const paths = GroupPaths(slices);
    std::vector<bool> seen(slices.size());
    std::vector<bool> isNew(slices.size());
    std::vector<size_t> ancestors;
    for (size_t i = 0; i < slices.size(); ++i)
    {
        auto const& slice = slices[i];
        ancestors.resize((std::min)(ancestors.size(), static_cast<size_t>((std::max)(slice.Level, 0))));
        const bool belowNewGroup = !ancestors.empty() && isNew[ancestors.back()];
        ancestors.push_back(i);

        auto const address = CanonicalAddress(slice.Group);
        auto const previousIdentity = address ? previousIdentityOfObject.find(address) : previousIdentityOfObject.end();
        if (previousIdentity != previousIdentityOfObject.end())
        {
            seen[i] = m_seenGroupIdentities.contains(previousIdentity->second);
        }
        else if (auto const occupant = previousObjectAt.find(slice.Identity); occupant != previousObjectAt.end())
        {
            isNew[i] = belowNewGroup || objects.contains(occupant->second) ||
                (paths[i].IsDuplicate && parentsKeepingAGroup.contains(paths[i].Parent));
            seen[i] = !isNew[i] && m_seenGroupIdentities.contains(slice.Identity);
        }
        else
        {
            isNew[i] = belowNewGroup;
            seen[i] = !belowNewGroup && m_seenGroupIdentities.contains(slice.Identity);
        }
    }

    for (size_t i = 0; i < m_liveGroups.size(); ++i)
    {
        if (!previousPaths[i].IsStable)
        {
            m_seenGroupIdentities.erase(m_liveGroups[i].Identity);
        }
    }
    for (size_t i = 0; i < slices.size(); ++i)
    {
        if (seen[i])
        {
            m_seenGroupIdentities.insert(slices[i].Identity);
        }
        else
        {
            m_seenGroupIdentities.erase(slices[i].Identity);
        }
    }
}

bool TableViewRowFlattener::CanApplyInitialGroupExpansion() const noexcept
{
    return m_initialGroupExpansion && !m_initialGroupExpansion->Entries.empty() && !m_bulkExpansionRequested;
}

// Read again for every build, as the posted request reads them when it runs: a Key property can name another group by
// then.
std::vector<TableViewRowFlattener::PendingKeyIdentity> TableViewRowFlattener::ReadPendingGroupKeyIdentities(uint64_t& readVersion) const
{
    std::vector<PendingKeyIdentity> identities;
    auto const requests = m_pendingGroupRequests;
    readVersion = requests ? requests->Version : 0;
    if (!requests || !CanApplyInitialGroupExpansion())
    {
        return identities;
    }

    // A Key getter is app code, which can add or remove requests: the keys are read from a copy, and requests added
    // meanwhile are read in another pass.
    constexpr int c_maxKeyReadPasses = 4;
    for (int pass = 0; pass < c_maxKeyReadPasses; ++pass)
    {
        // The requests as this pass sees them. When the last pass adds one, the version differs from the current one.
        readVersion = requests->Version;
        std::vector<std::pair<uint64_t, winrt::IInspectable>> keys;
        for (auto const& request : requests->Requests)
        {
            if (request.IdentityFromKeyProperty &&
                std::none_of(identities.begin(), identities.end(), [&request](PendingKeyIdentity const& read) { return read.Id == request.Id; }))
            {
                keys.emplace_back(request.Id, request.Object.get());
            }
        }
        if (keys.empty())
        {
            break;
        }
        for (auto const& [id, key] : keys)
        {
            PendingKeyIdentity identity{ id };
            identity.Identity = IdentityForKey(key, identity.IdentityObject);
            identities.push_back(std::move(identity));
        }
    }
    return identities;
}

// A key names the first top-level group with it, else the only subgroup with it (as TryResolveGroupForKey). Reads only
// the slices already read, the current entries and the pending requests (with the key identities read for this build):
// runs no app code.
std::vector<std::optional<bool>> TableViewRowFlattener::InitialGroupExpansionFor(
    std::vector<GroupSlice> const& slices, std::vector<PendingKeyIdentity> const& pendingKeyIdentities)
{
    std::vector<std::optional<bool>> states;
    if (!CanApplyInitialGroupExpansion())
    {
        return states;
    }
    auto const shared = m_initialGroupExpansion;
    auto const& entries = shared->Entries;
    states.resize(slices.size());

    std::unordered_set<winrt::hstring> topLevelKeys;
    std::unordered_map<winrt::hstring, uint32_t> subgroupCounts;
    for (auto const& slice : slices)
    {
        if (slice.Level <= 0)
        {
            topLevelKeys.insert(slice.KeyIdentity);
        }
        else
        {
            ++subgroupCounts[slice.KeyIdentity];
        }
    }

    for (size_t i = 0; i < slices.size(); ++i)
    {
        auto const& slice = slices[i];
        if (m_seenGroupIdentities.find(slice.Identity) != m_seenGroupIdentities.end())
        {
            continue;
        }
        auto const entry = entries.find(slice.KeyIdentity);
        if (entry == entries.end())
        {
            continue;
        }
        const bool matches = slice.Level <= 0
            ? slice.Identity == slice.KeyIdentity
            : topLevelKeys.find(slice.KeyIdentity) == topLevelKeys.end() && subgroupCounts[slice.KeyIdentity] == 1;
        if (matches)
        {
            states[i] = entry->second;
        }
    }

    // A request posted to a later turn that has not run yet names a group whose header is first shown here: an entry that
    // disagrees with it does not apply, as the request changes the group right after it runs. The requests run in the
    // order made, so the first one that names a group (a bulk request names every group) decides: the ones after it act
    // on its result, whatever the entry. A key names the group its entry does.
    auto const requests = m_pendingGroupRequests;
    if (!requests || requests->Requests.empty())
    {
        return states;
    }
    using Target = PendingGroupRequest::Target;
    // A group object is named as ResolveGroupArgument resolves it when the request runs: by object while it is a group of
    // these rows; a key-like object (not an ICollectionViewGroup) otherwise by its key.
    auto const isGroupOfTheseRows = [&slices](uintptr_t address)
    {
        return address && std::any_of(slices.begin(), slices.end(), [address](GroupSlice const& slice)
        {
            return CanonicalAddress(slice.Group) == address || CanonicalAddress(slice.InnerGroup) == address;
        });
    };
    // What each request names in this build: every group, a group object's address, or an identity (a key's or a
    // TableViewGroupInfo's key path).
    struct NamedGroup
    {
        Target Names{ Target::Key };
        bool IsExpanded{ false };
        winrt::hstring Identity;
        uintptr_t Address{ 0 };
    };
    std::vector<NamedGroup> named;
    named.reserve(requests->Requests.size());
    for (auto const& request : requests->Requests)
    {
        NamedGroup group{ request.Names, request.IsExpanded, request.Identity };
        if (request.Names == Target::GroupObject || request.Names == Target::Key)
        {
            auto const address = CanonicalAddress(request.Object.get());
            if (request.Names == Target::GroupObject || isGroupOfTheseRows(address))
            {
                if (!address)
                {
                    continue;
                }
                group.Names = Target::GroupObject;
                group.Address = address;
            }
            else if (request.IdentityFromKeyProperty)
            {
                auto const read = std::find_if(pendingKeyIdentities.begin(), pendingKeyIdentities.end(),
                    [&request](PendingKeyIdentity const& identity) { return identity.Id == request.Id; });
                if (read == pendingKeyIdentities.end())
                {
                    // Made after this build read the keys: not read yet.
                    continue;
                }
                group.Identity = read->Identity;
            }
        }
        named.push_back(std::move(group));
    }
    for (size_t i = 0; i < slices.size(); ++i)
    {
        if (!states[i])
        {
            continue;
        }
        auto const& slice = slices[i];
        auto const groupAddress = CanonicalAddress(slice.Group);
        auto const innerAddress = CanonicalAddress(slice.InnerGroup);
        std::optional<bool> requested;
        for (auto const& group : named)
        {
            bool names = false;
            switch (group.Names)
            {
            case Target::AllGroups:
                names = true;
                break;
            case Target::GroupObject:
                names = group.Address == groupAddress || group.Address == innerAddress;
                break;
            case Target::GroupIdentity:
                names = group.Identity == slice.Identity;
                break;
            case Target::Key:
                names = group.Identity == slice.KeyIdentity;
                break;
            }
            if (names)
            {
                requested = group.IsExpanded;
                break;
            }
        }
        if (requested && *requested != *states[i])
        {
            states[i].reset();
        }
    }
    return states;
}

// Any change inside a view group rebuilds the rows.
void TableViewRowFlattener::SubscribeToGroupItems(winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable> const& items)
{
    GroupItemsSubscription subscription{ tracker_ref<winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable>>{ m_trackerOwner, items } };
    subscription.Token = items.VectorChanged(
        [weakThis = weak_from_this()](auto&&, auto&&)
        {
            winrt::IInspectable owner{ nullptr };
            if (auto strongThis = weakThis.lock())
            {
                if ((owner = strongThis->m_pinOwner()))
                {
                    strongThis->RebuildGroupRows();
                }
            }
        });
    m_groupItemsSubscriptions.push_back(std::move(subscription));
}

void TableViewRowFlattener::RevokeGroupItemsSubscriptions(std::vector<GroupItemsSubscription>& subscriptions) noexcept
{
    for (auto& subscription : subscriptions)
    {
        // safe_get: this runs from the destructor too, while the owner can be releasing its tracker references.
        ShapingHelpers::SafeRevokeWith([&]
        {
            if (auto const items = subscription.Token.value ? subscription.Items.safe_get() : nullptr)
            {
                items.VectorChanged(subscription.Token);
            }
        });
    }
    subscriptions.clear();
}

void TableViewRowFlattener::UnsubscribeFromGroupItems()
{
    // Moved out first: a revoke runs app code (the vector's remove_VectorChanged), which can re-enter.
    auto subscriptions = std::exchange(m_groupItemsSubscriptions, {});
    RevokeGroupItemsSubscriptions(subscriptions);
}

void TableViewRowFlattener::ReleaseGroupRows()
{
    // Expansion intent is kept: the groups can come back. Their history is kept only for a stable key path.
    auto const paths = GroupPaths(m_liveGroups);
    for (size_t i = 0; i < m_liveGroups.size(); ++i)
    {
        if (!paths[i].IsStable)
        {
            m_seenGroupIdentities.erase(m_liveGroups[i].Identity);
        }
    }
    m_privateInitialStates.clear();
    m_privateShownGroups.clear();
    m_liveGroups.clear();
    m_hasSubgroupRows = false;
    if (auto const rows = m_groupRows.get(); rows.Size() > 0)
    {
        rows.Clear();
    }
}

bool TableViewRowFlattener::IsGroupExpanded(winrt::hstring const& groupIdentity) const
{
    return m_groupExpansion.IsExpanded(GroupIntentKey(groupIdentity));
}

void TableViewRowFlattener::SetGroupExpanded(winrt::hstring const& groupIdentity, bool isExpanded)
{
    if (groupIdentity.empty())
    {
        return;
    }

    // An explicit request: initial expansion never applies to this group afterwards.
    m_seenGroupIdentities.insert(groupIdentity);
    auto const key = GroupIntentKey(groupIdentity);
    if (m_groupExpansion.IsExpanded(key) != isExpanded)
    {
        // Through the model, so a per-group toggle and ExpandAll share one path (OnGroupExpansionChanged).
        m_groupExpansion.SetExpanded(key, isExpanded);
    }
}

void TableViewRowFlattener::ExpandAllGroups()
{
    SetAllGroupsExpanded(true);
}

void TableViewRowFlattener::CollapseAllGroups()
{
    SetAllGroupsExpanded(false);
}

void TableViewRowFlattener::SetAllGroupsExpanded(bool isExpanded)
{
    m_bulkExpansionRequested = true;
    m_groupExpansion.SetAllExpanded(isExpanded);
    // Private rows can show initial states the model does not hold, so a bulk state that moved nothing there (no
    // rebuild) still changes them.
    if (!m_rowsPublished && !m_privateInitialStates.empty())
    {
        RebuildGroupRows();
    }
}

void TableViewRowFlattener::RequestBulkExpansion(bool isExpanded)
{
    MUX_ASSERT(!m_rowsPublished);
    m_bulkExpansionRequested = true;
    if (m_groupRowsAttached)
    {
        m_stagedBulkExpansion.reset();
        SetAllGroupsExpanded(isExpanded);
    }
    else
    {
        m_stagedBulkExpansion = isExpanded;
    }
}

void TableViewRowFlattener::PublishRows()
{
    MUX_ASSERT(!m_groupRowsInFlight);
    if (m_rowsPublished)
    {
        return;
    }

    // App code run after the last build (the previous source's SortDescriptions handler, removed while the adoption
    // completes) can have changed the entries or posted a request: the rows are built again, still privately, so the
    // current ones apply.
    auto const inputsChanged = [this]()
    {
        return (m_initialGroupExpansion && m_initialGroupExpansion->Version != m_privateBuildVersion) ||
            (m_pendingGroupRequests && m_pendingGroupRequests->Version != m_privatePendingVersion && CanApplyInitialGroupExpansion());
    };
    for (int rebuilds = 0; rebuilds < c_maxPublishRebuilds && m_groupRowsAttached && !m_bulkExpansionRequested && inputsChanged(); ++rebuilds)
    {
        RebuildGroupRows();
    }

    m_rowsPublished = true;
    // Flat rows: a bulk state requested for them is a no-op, as for published flat rows.
    m_stagedBulkExpansion.reset();
    auto const initialStates = std::exchange(m_privateInitialStates, {});
    auto const shownGroups = std::exchange(m_privateShownGroups, {});
    if (!m_groupRowsAttached)
    {
        return;
    }
    for (auto const& [identity, isExpanded] : initialStates)
    {
        m_groupExpansion.SetExpandedSilently(GroupIntentKey(identity), isExpanded);
    }
    for (auto const& identity : shownGroups)
    {
        m_seenGroupIdentities.insert(identity);
    }
}

std::optional<TableViewRowFlattener::GroupInfo> TableViewRowFlattener::TryGetLiveGroup(winrt::hstring const& groupIdentity) const
{
    if (groupIdentity.empty())
    {
        return std::nullopt;
    }
    auto const found = std::find_if(m_liveGroups.begin(), m_liveGroups.end(),
        [&](StoredGroupInfo const& group) { return group.Identity == groupIdentity; });
    return found != m_liveGroups.end() ? std::optional<GroupInfo>{ found->Load() } : std::nullopt;
}

void TableViewRowFlattener::OnGroupExpansionChanged(ShapingHelpers::RowExpansionModel::Change const& change)
{
    AssertOnUiThread();

    if (m_groupRowsInFlight)
    {
        // The model already holds the new intent; the outer operation rebuilds once afterward.
        m_groupRowsPending = true;
        return;
    }

    // Only a single-group toggle can splice; a baseline move or a batch rebuilds into one Reset.
    if (change.AffectsAllKeys || change.Keys.size() != 1)
    {
        RebuildGroupRows();
        return;
    }

    bool runPending = false;
    bool applied = false;
    {
        m_groupRowsInFlight = true;
        m_groupRowsPending = false;
        auto resetGuard = wil::scope_exit([this, &runPending]() noexcept
        {
            m_groupRowsInFlight = false;
            runPending = m_groupRowsPending;
            m_groupRowsPending = false;
        });

        applied = TryApplyGroupExpansionSplice(change.Keys.front(), change.IsExpanded);
    }

    if (runPending || !applied)
    {
        RebuildGroupRows();
    }
    else
    {
        RunPendingAttachViewGroups();
    }
}

bool TableViewRowFlattener::TryApplyGroupExpansionSplice(winrt::hstring const& intentKey, bool expand)
{
    if (m_hasSubgroupRows)
    {
        return false;
    }

    auto const rows = m_groupRows.get();
    const uint32_t count = rows.Size();
    for (uint32_t i = 0; i < count; ++i)
    {
        auto const entry = TryGetGroupedEntry(rows.GetAt(i));
        if (!entry || GroupIntentKey(entry->Identity()) != intentKey)
        {
            continue;
        }

        if (entry->IsExpanded() == expand)
        {
            return true;
        }

        const int32_t groupItemCount = entry->GroupItemCount();

        // GroupedEntry is immutable: one Replace refreshes the chevron without touching any other row.
        rows.SetAt(i, winrt::make<GroupedEntry>(entry->Identity(), entry->Key(), groupItemCount, expand, entry->Level(), false, entry->Group()));

        if (expand)
        {
            // A count that disagrees means the group changed without a notification we processed.
            auto const items = ReadGroupItems(entry->Identity());
            if (static_cast<int32_t>(items.size()) != groupItemCount)
            {
                return false;
            }

            uint32_t insertAt = i + 1;
            for (auto const& item : items)
            {
                rows.InsertAt(insertAt++, item);
            }
        }
        else
        {
            // The group's rows run from the header to the next header (or the end).
            const uint32_t firstData = i + 1;
            for (int32_t removed = 0; removed < groupItemCount; ++removed)
            {
                if (firstData >= rows.Size() || TryGetGroupedEntry(rows.GetAt(firstData)))
                {
                    return false;
                }
                rows.RemoveAt(firstData);
            }
        }

        return true;
    }

    // The header is not in the rows (mid-reshape); a rebuild reconciles.
    return false;
}
