// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

//  Abstract:
//      Hierarchy in a CollectionView (ICollectionViewHierarchy): roots and existing child collections
//      (ChildrenHierarchyDescription), sorted per sibling list and filtered with the ancestors of matches kept as
//      context. The view's own list is every kept node in pre-order. See
//      docs\design-notes\CollectionViewSourceShaping.md.

#include "precomp.h"
#include "VectorCollectionView_HierarchyInternal.h"
#include "HierarchyDescription.g.h"
#include "ChildrenHierarchyDescription.g.h"
#include "CollectionViewManager.h"
#include "DebugOutput.h"
#include <XStringUtils.h>
#include <XamlTraceLogging.h>
#include <unordered_set>

using namespace DirectUI;
using namespace DirectUI::ShapingEngine;

// Adapts the app's nested collections to the shaping engine's private source positions. Parentage is captured
// directly from collection membership; no application keys or second application-maintained list are involved.
class DirectUI::ShapingEngine::HierarchySource final : public std::enable_shared_from_this<HierarchySource>
{
    struct Observation final : IPropertyPathListenerHost, std::enable_shared_from_this<Observation>
    {
        std::weak_ptr<HierarchySource> owner;
        TrackerPtrVector<PropertyPathListener> listeners;
        TrackerPtrVector<wfc::IVector<IInspectable*>> collections;
        ctl::EventPtr<VectorChangedEventCallback> changed;
        bool connecting = true;

        ~Observation()
        {
            if (!listeners.Empty())
            {
                listeners.Begin()->Get()->ClearOwner();
            }
            if (changed && !collections.Empty())
            {
                auto collection = collections.Begin()->GetSafeReference();
                auto observable = collection.AsOrNull<wfc::IObservableVector<IInspectable*>>();
                if (observable)
                {
                    IGNOREHR(changed.DetachEventHandler(observable.Get()));
                }
            }
        }

        _Check_return_ HRESULT GetTraceString(_Outptr_result_z_ const WCHAR** value) override
        {
            *value = L"ChildrenPath";
            return S_OK;
        }

        _Check_return_ HRESULT SourceChanged() override
        {
            auto keepAlive = shared_from_this();
            if (!connecting)
            {
                if (auto source = owner.lock())
                {
                    source->Invalidate(true);
                    IFC_RETURN(source->ChangedAndReport());
                }
            }
            return S_OK;
        }

        void ReferenceTrackerWalk(EReferenceTrackerWalkType type)
        {
            listeners.ReferenceTrackerWalk(type);
            collections.ReferenceTrackerWalk(type);
        }
    };

public:
    explicit HierarchySource(VectorCollectionView* view) : m_view(view) {}

    _Check_return_ HRESULT Initialize(HSTRING path)
    {
        IFC_RETURN(m_path.Set(path));
        ctl::ComPtr<InternalList> items;
        IFC_RETURN(ctl::ComObject<InternalList>::CreateInstance(items.ReleaseAndGetAddressOf()));
        m_storage.Append(items.Get());
        m_items = items.Get();
        return S_OK;
    }

    wfc::IVector<IInspectable*>* Items() const { return m_items; }
    bool IsUpdating() const { return m_updating; }
    void Invalidate(bool reset = false)
    {
        m_pending = true;
        m_reset = m_reset || reset;
    }

    _Check_return_ HRESULT ParentOf(IInspectable* item, IInspectable** parent) const
    {
        *parent = nullptr;
        ctl::ComPtr<IUnknown> identity;
        IFC_RETURN(ctl::do_query_interface(identity, item));
        auto found = m_parents.find(identity.Get());
        if (found != m_parents.end())
        {
            *parent = found->second;
            ctl::addref_interface(*parent);
        }
        return S_OK;
    }

    _Check_return_ HRESULT ContainsItem(IInspectable* item, BOOLEAN* contains) const
    {
        *contains = FALSE;
        if (item)
        {
            ctl::ComPtr<IUnknown> identity;
            IFC_RETURN(ctl::do_query_interface(identity, item));
            *contains = m_parents.find(identity.Get()) != m_parents.end();
        }
        return S_OK;
    }

    bool UsesPath(HSTRING path) const
    {
        INT32 result = 1;
        return SUCCEEDED(WindowsCompareStringOrdinal(m_path.Get(), path, &result)) && result == 0;
    }

    void ReferenceTrackerWalk(EReferenceTrackerWalkType type)
    {
        m_storage.ReferenceTrackerWalk(type);
        for (auto const& observer : m_observers)
        {
            observer->ReferenceTrackerWalk(type);
        }
    }

    _Check_return_ HRESULT RecordChange(wfc::IVector<IInspectable*>* collection, wfc::IVectorChangedEventArgs* args)
    {
        wfc::CollectionChange change;
        IFC_RETURN(args->get_CollectionChange(&change));
        if (change == wfc::CollectionChange_Reset)
        {
            m_reset = true;
        }
        if (change == wfc::CollectionChange_ItemChanged)
        {
            UINT index = 0;
            ctl::ComPtr<IInspectable> item;
            ctl::ComPtr<IUnknown> identity;
            IFC_RETURN(args->get_Index(&index));
            IFC_RETURN(collection->GetAt(index, item.ReleaseAndGetAddressOf()));
            if (item)
            {
                IFC_RETURN(ctl::do_query_interface(identity, item.Get()));
                m_replaced.insert(identity.Get());
            }
        }
        return S_OK;
    }

    _Check_return_ HRESULT Changed(wfc::IVector<IInspectable*>* collection = nullptr, wfc::IVectorChangedEventArgs* args = nullptr)
    {
        auto keepAlive = shared_from_this();
        auto peg = ctl::try_make_autopeg(m_view);
        if (peg)
        {
            IFC_RETURN(m_view->CheckThread());
            if (args)
            {
                IFC_RETURN(RecordChange(collection, args));
                if (!IsCurrent())
                {
                    return S_OK;
                }
            }
            if (m_updating)
            {
                m_pending = true;
            }
            else
            {
                IFC_RETURN(m_view->OnHierarchySourceChanged());
            }
        }
        return S_OK;
    }

    _Check_return_ HRESULT ChangedAndReport(wfc::IVector<IInspectable*>* collection = nullptr, wfc::IVectorChangedEventArgs* args = nullptr)
    {
        auto keepAlive = shared_from_this();
        auto peg = ctl::try_make_autopeg(m_view);
        if (peg)
        {
            ContainedFailureReport report;
            const HRESULT hr = Changed(collection, args);
            if (IsUncontainedFailure(hr))
            {
                IFC_RETURN(hr);
            }
            if (FAILED(hr))
            {
                ContainedFailureReport::Capture(hr);
                report.Report(hr);
            }
        }
        return S_OK;
    }

    _Check_return_ HRESULT Update(bool publish)
    {
        if (m_updating)
        {
            return S_OK;
        }
        auto keepAlive = shared_from_this();
        m_updating = true;
        auto done = wil::scope_exit([&]() noexcept { m_updating = false; });
        HRESULT notificationFailure = S_OK;
        auto publishChange = [&](wfc::CollectionChange change, UINT index) -> HRESULT
        {
            IFC_RETURN(m_view->ProcessHierarchySourceChange(change, index, &notificationFailure));
            return S_OK;
        };
        for (UINT attempt = 0; attempt < 16; ++attempt)
        {
            m_pending = false;
            std::vector<ctl::ComPtr<IInspectable>> items;
            std::unordered_map<IUnknown*, IInspectable*> parents;
            std::vector<std::shared_ptr<Observation>> observers;
            HRESULT hr = S_OK;
            {
                BusyScope busy(m_view->m_shapeBusyDepth);
                hr = Read(items, parents, observers);
            }
            if (m_pending)
            {
                continue;
            }
            IFC_RETURN(hr);
            if (!m_view->HasHierarchyDescription())
            {
                IFC_RETURN(notificationFailure);
                return S_OK;
            }

            auto previousParents = std::move(m_parents);
            auto replaced = std::exchange(m_replaced, {});
            bool reset = std::exchange(m_reset, false);
            m_parents = std::move(parents);
            {
                BusyScope busy(m_view->m_shapeBusyDepth);
                {
                    AutoReentrantReferenceLock lock(DXamlServices::GetPeerTableHost());
                    m_observers.swap(observers);
                }
                observers.clear();
            }
            if (!m_view->HasHierarchyDescription())
            {
                IFC_RETURN(notificationFailure);
                return S_OK;
            }
            UINT size = 0;
            IFC_RETURN(m_items->get_Size(&size));
            if (publish && !reset)
            {
                UINT added = 0;
                for (auto const& entry : m_parents)
                {
                    if (previousParents.find(entry.first) == previousParents.end() && ++added > 1)
                    {
                        // Validate a populated subtree before publishing any of its nodes.
                        reset = true;
                        break;
                    }
                }
            }
            for (auto identity : replaced)
            {
                if (previousParents.find(identity) == previousParents.end())
                {
                    // A replacement that changes a whole subtree needs one complete plan before publication.
                    UINT differences = 0;
                    if (size == items.size())
                    {
                        for (UINT i = 0; i < size && differences < 2; ++i)
                        {
                            ctl::ComPtr<IInspectable> current;
                            IFC_RETURN(m_items->GetAt(i, current.ReleaseAndGetAddressOf()));
                            differences += current.Get() != items[i].Get();
                            if (current.Get() != items[i].Get() &&
                                std::any_of(previousParents.begin(), previousParents.end(),
                                    [&](auto const& entry) { return entry.second == current.Get(); }))
                            {
                                // Validate surviving descendants with their new parent before publication.
                                reset = true;
                            }
                        }
                    }
                    reset = reset || size != items.size() || differences > 1;
                    break;
                }
            }
            if (!publish)
            {
                IFC_RETURN(m_items->ReplaceAll(items));
            }
            else if (reset || (size > items.size() ? size - items.size() : items.size() - size) > HierarchyStore::c_maxFlatEvents)
            {
                IFC_RETURN(m_items->ReplaceAll(items));
                IFC_RETURN(publishChange(wfc::CollectionChange_Reset, 0));
            }
            else
            {
                // Preserve Replace as one planned change: a failing filter/comparer must not publish the old
                // item's removal before the replacement has been validated.
                if (size == items.size())
                {
                    UINT replacement = size;
                    for (UINT i = 0; i < size; ++i)
                    {
                        ctl::ComPtr<IInspectable> current;
                        IFC_RETURN(m_items->GetAt(i, current.ReleaseAndGetAddressOf()));
                        if (current.Get() != items[i].Get())
                        {
                            if (replacement != size)
                            {
                                replacement = size;
                                break;
                            }
                            replacement = i;
                        }
                    }
                    if (replacement != size)
                    {
                        ctl::ComPtr<IInspectable> current;
                        ctl::ComPtr<IUnknown> oldIdentity;
                        ctl::ComPtr<IUnknown> newIdentity;
                        IFC_RETURN(m_items->GetAt(replacement, current.ReleaseAndGetAddressOf()));
                        IFC_RETURN(ctl::do_query_interface(oldIdentity, current.Get()));
                        IFC_RETURN(ctl::do_query_interface(newIdentity, items[replacement].Get()));
                        if (m_parents.find(oldIdentity.Get()) == m_parents.end() &&
                            previousParents.find(newIdentity.Get()) == previousParents.end())
                        {
                            IFC_RETURN(m_items->StorageCollection::SetAt(replacement, items[replacement].Get()));
                            IFC_RETURN(publishChange(wfc::CollectionChange_ItemChanged, replacement));
                            if (!IsCurrent())
                            {
                                IFC_RETURN(notificationFailure);
                                return S_OK;
                            }
                        }
                    }
                }
                // Removing descendants before their parents avoids temporarily promoting removed subtrees.
                for (UINT i = size; i > 0; --i)
                {
                    ctl::ComPtr<IInspectable> item;
                    ctl::ComPtr<IUnknown> identity;
                    IFC_RETURN(m_items->GetAt(i - 1, item.ReleaseAndGetAddressOf()));
                    IFC_RETURN(ctl::do_query_interface(identity, item.Get()));
                    if (m_parents.find(identity.Get()) == m_parents.end())
                    {
                        IFC_RETURN(m_items->StorageCollection::RemoveAt(i - 1));
                        IFC_RETURN(publishChange(wfc::CollectionChange_ItemRemoved, i - 1));
                        if (!IsCurrent())
                        {
                            IFC_RETURN(notificationFailure);
                            return S_OK;
                        }
                    }
                }
                for (UINT i = 0; i < items.size(); ++i)
                {
                    UINT position = 0;
                    BOOLEAN found = FALSE;
                    UINT currentSize = 0;
                    IFC_RETURN(m_items->get_Size(&currentSize));
                    if (i < currentSize)
                    {
                        ctl::ComPtr<IInspectable> current;
                        IFC_RETURN(m_items->GetAt(i, current.ReleaseAndGetAddressOf()));
                        if (current.Get() == items[i].Get())
                        {
                            found = TRUE;
                            position = i;
                        }
                    }
                    if (!found)
                    {
                        IFC_RETURN(m_items->IndexOf(items[i].Get(), &position, &found));
                    }
                    if (found && position != i)
                    {
                        IFC_RETURN(m_items->StorageCollection::RemoveAt(position));
                        IFC_RETURN(publishChange(wfc::CollectionChange_ItemRemoved, position));
                        if (!IsCurrent())
                        {
                            IFC_RETURN(notificationFailure);
                            return S_OK;
                        }
                        found = FALSE;
                    }
                    if (!found)
                    {
                        IFC_RETURN(m_items->StorageCollection::InsertAt(i, items[i].Get()));
                        IFC_RETURN(publishChange(wfc::CollectionChange_ItemInserted, i));
                        if (!IsCurrent())
                        {
                            IFC_RETURN(notificationFailure);
                            return S_OK;
                        }
                    }
                    else
                    {
                        ctl::ComPtr<IUnknown> identity;
                        IFC_RETURN(ctl::do_query_interface(identity, items[i].Get()));
                        auto previous = previousParents.find(identity.Get());
                        if (previous != previousParents.end() &&
                            (previous->second != m_parents.at(identity.Get()) || replaced.find(identity.Get()) != replaced.end()))
                        {
                            IFC_RETURN(publishChange(wfc::CollectionChange_ItemChanged, i));
                            if (!IsCurrent())
                            {
                                IFC_RETURN(notificationFailure);
                                return S_OK;
                            }
                        }
                    }
                }
            }
            m_items->ReleaseParked();
            if (!m_pending)
            {
                IFC_RETURN(notificationFailure);
                return S_OK;
            }
        }
        IFC_RETURN(InvalidSource(L"Children collections kept changing while their hierarchy was being read."));
        return S_OK;
    }

private:
    bool IsCurrent() const
    {
        return m_view->HasHierarchyDescription() && m_view->m_spHierarchySource.get() == this;
    }

    static _Check_return_ HRESULT InvalidSource(const WCHAR* message)
    {
        IFC_RETURN(ErrorHelper::OriginateError(E_INVALIDARG, static_cast<UINT>(wcslen(message)), message));
        return S_OK;
    }

    _Check_return_ HRESULT Read(
        std::vector<ctl::ComPtr<IInspectable>>& items,
        std::unordered_map<IUnknown*, IInspectable*>& parents,
        std::vector<std::shared_ptr<Observation>>& observers)
    {
        struct Frame
        {
            ctl::ComPtr<wfc::IVector<IInspectable*>> collection;
            ctl::ComPtr<IInspectable> parent;
            UINT index = 0;
        };
        std::vector<Frame> stack;
        stack.push_back({ m_view->m_tpSourceList.Get(), nullptr, 0 });
        while (!stack.empty())
        {
            auto& frame = stack.back();
            UINT size = 0;
            IFC_RETURN(frame.collection->get_Size(&size));
            if (frame.index == size)
            {
                stack.pop_back();
                continue;
            }
            ctl::ComPtr<IInspectable> item;
            ctl::ComPtr<IUnknown> identity;
            IFC_RETURN(frame.collection->GetAt(frame.index++, item.ReleaseAndGetAddressOf()));
            if (!item)
            {
                IFC_RETURN(InvalidSource(L"A hierarchy item must not be null."));
            }
            IFC_RETURN(ctl::do_query_interface(identity, item.Get()));
            if (!parents.emplace(identity.Get(), frame.parent.Get()).second)
            {
                IFC_RETURN(InvalidSource(L"A hierarchy must be a tree: an item cannot occur twice or contain an ancestor."));
            }
            items.push_back(item);

            auto observer = std::make_shared<Observation>();
            observer->owner = shared_from_this();
            PropertyPathParser parser;
            IFC_RETURN(parser.SetSource(m_path.GetRawBuffer(nullptr), nullptr));
            ctl::ComPtr<PropertyPathListener> listener;
            IFC_RETURN(ctl::make<PropertyPathListener>(observer.get(), &parser, true, false, &listener));
            observer->listeners.Append(listener.Get());
            IFC_RETURN(listener->SetSource(item.Get()));
            if (!listener->FullPathExists())
            {
                IFC_RETURN(InvalidSource(L"ChildrenPath does not resolve on a hierarchy item."));
            }
            ctl::ComPtr<IInspectable> children;
            IFC_RETURN(listener->GetValue(children.ReleaseAndGetAddressOf()));
            observer->connecting = false;
            observers.push_back(observer);
            if (children)
            {
                if (!ctl::is<wfc::IIterable<IInspectable*>>(children.Get()) &&
                    !ctl::is<xaml_interop::IBindableIterable>(children.Get()) &&
                    !ctl::is<wfc::IVector<IInspectable*>>(children.Get()) &&
                    !ctl::is<xaml_interop::IBindableVector>(children.Get()))
                {
                    IFC_RETURN(InvalidSource(L"ChildrenPath must return a collection or null."));
                }
                ctl::ComPtr<wfc::IVector<IInspectable*>> collection;
                IFC_RETURN(CollectionViewManager::GetVectorFromSource(children.Get(), collection.ReleaseAndGetAddressOf()));
                observer->collections.Append(collection.Get());
                auto observable = collection.AsOrNull<wfc::IObservableVector<IInspectable*>>();
                if (observable)
                {
                    std::weak_ptr<Observation> weak = observer;
                    IFC_RETURN(observer->changed.AttachEventHandler(observable.Get(),
                        [weak](wfc::IObservableVector<IInspectable*>* sender, wfc::IVectorChangedEventArgs* args) -> HRESULT
                        {
                            if (auto current = weak.lock())
                            {
                                if (auto source = current->owner.lock())
                                {
                                    ctl::ComPtr<wfc::IVector<IInspectable*>> collection;
                                    IFC_RETURN(ctl::do_query_interface(collection, sender));
                                    IFC_RETURN(source->ChangedAndReport(collection.Get(), args));
                                }
                            }
                            return S_OK;
                        }));
                }
                stack.push_back({ collection, item, 0 });
            }
        }
        return S_OK;
    }

    VectorCollectionView* m_view;
    wrl_wrappers::HString m_path;
    TrackerPtrVector<InternalList> m_storage;
    InternalList* m_items = nullptr;
    std::unordered_map<IUnknown*, IInspectable*> m_parents;
    std::unordered_set<IUnknown*> m_replaced;
    std::vector<std::shared_ptr<Observation>> m_observers;
    bool m_updating = false;
    bool m_pending = false;
    bool m_reset = false;
};

namespace
{
    // A local diagnostic event (like CollectionViewContainedFailure): no telemetry keyword, so it is not uploaded.
    void TraceHierarchyDataError(UINT duplicateCount, UINT cycleCount)
    {
        TraceLoggingWrite(
            g_hTraceProvider,
            "CollectionViewHierarchyDataError",
            TraceLoggingDescription("A hierarchical CollectionView found duplicate keys or parent-key cycles."),
            TraceLoggingLevel(WINEVENT_LEVEL_WARNING),
            TraceLoggingUInt32(duplicateCount, "DuplicateCount"),
            TraceLoggingUInt32(cycleCount, "CycleCount"));
    }

    void LogHierarchyDataError(UINT duplicateCount, UINT cycleCount)
    {
        if (duplicateCount == 0 && cycleCount == 0)
        {
            return;
        }

        TraceHierarchyDataError(duplicateCount, cycleCount);
        if (DebugOutput::IsLoggingForBindingEnabled())
        {
            if (duplicateCount > 0)
            {
                DebugOutput::LogBindingErrorMessage(StringCchPrintfWWrapper(
                    L"CollectionView hierarchy: %u item(s) have a key an earlier item has; they are shown as roots and have no children.\n", duplicateCount));
            }
            if (cycleCount > 0)
            {
                DebugOutput::LogBindingErrorMessage(StringCchPrintfWWrapper(
                    L"CollectionView hierarchy: %u parent-key cycle(s); the item of each cycle that comes first in the source is shown as a root.\n", cycleCount));
            }
        }
    }

    _Check_return_ HRESULT BoxNodeKey(const NodeKey& key, _Outptr_result_maybenull_ IInspectable** ppValue)
    {
        *ppValue = nullptr;
        switch (key.type)
        {
        case wf::PropertyType_Empty:
            return S_OK;
        case wf::PropertyType_String:
            {
                wrl_wrappers::HString text;
                IFC_RETURN(text.Set(key.text.c_str(), static_cast<UINT32>(key.text.size())));
                return PropertyValue::CreateFromString(text.Get(), ppValue);
            }
        case wf::PropertyType_Int32:
            return PropertyValue::CreateFromInt32(static_cast<INT32>(key.bits), ppValue);
        case wf::PropertyType_UInt32:
            return PropertyValue::CreateFromUInt32(static_cast<UINT32>(key.bits), ppValue);
        case wf::PropertyType_Int64:
            return PropertyValue::CreateFromInt64(static_cast<INT64>(key.bits), ppValue);
        case wf::PropertyType_UInt64:
            return PropertyValue::CreateFromUInt64(key.bits, ppValue);
        case wf::PropertyType_Int16:
            return PropertyValue::CreateFromInt16(static_cast<INT16>(key.bits), ppValue);
        case wf::PropertyType_UInt16:
            return PropertyValue::CreateFromUInt16(static_cast<UINT16>(key.bits), ppValue);
        case wf::PropertyType_UInt8:
            return PropertyValue::CreateFromUInt8(static_cast<BYTE>(key.bits), ppValue);
        case wf::PropertyType_Char16:
            return PropertyValue::CreateFromChar16(static_cast<WCHAR>(key.bits), ppValue);
        case wf::PropertyType_Boolean:
            return PropertyValue::CreateFromBoolean(key.bits != 0, ppValue);
        case wf::PropertyType_Double:
            {
                DOUBLE value = 0;
                memcpy(&value, &key.bits, sizeof(value));
                return PropertyValue::CreateFromDouble(value, ppValue);
            }
        case wf::PropertyType_Single:
            {
                FLOAT value = 0;
                const UINT32 bits = static_cast<UINT32>(key.bits);
                memcpy(&value, &bits, sizeof(value));
                return PropertyValue::CreateFromSingle(value, ppValue);
            }
        case wf::PropertyType_Guid:
            {
                GUID value = {};
                memcpy(&value, &key.bits, sizeof(UINT64));
                memcpy(reinterpret_cast<BYTE*>(&value) + sizeof(UINT64), &key.bits2, sizeof(UINT64));
                return PropertyValue::CreateFromGuid(value, ppValue);
            }
        case wf::PropertyType_DateTime:
            return PropertyValue::CreateFromDateTime(wf::DateTime{ static_cast<INT64>(key.bits) }, ppValue);
        case wf::PropertyType_TimeSpan:
            return PropertyValue::CreateFromTimeSpan(wf::TimeSpan{ static_cast<INT64>(key.bits) }, ppValue);
        default:
            return S_OK;
        }
    }
}

_Check_return_ HRESULT DirectUI::ShapingEngine::MakeNodeKey(_In_opt_ IInspectable* pValue, _Out_ NodeKey* pKey)
{
    *pKey = NodeKey();
    if (!pValue)
    {
        return S_OK;
    }

    auto spValue = ctl::query_interface_cast<wf::IPropertyValue>(pValue);
    wf::PropertyType type = wf::PropertyType_OtherType;
    if (spValue)
    {
        IFC_RETURN(spValue->get_Type(&type));
    }

    pKey->type = type;
    switch (type)
    {
    case wf::PropertyType_Empty:
        return S_OK;
    case wf::PropertyType_String:
        {
            wrl_wrappers::HString text;
            UINT32 length = 0;
            IFC_RETURN(spValue->GetString(text.GetAddressOf()));
            LPCWSTR szText = text.GetRawBuffer(&length);
            if (length == 0)
            {
                pKey->type = wf::PropertyType_Empty;
                return S_OK;
            }
            pKey->text.assign(szText, length);
            return S_OK;
        }
    case wf::PropertyType_Int32:
        {
            INT32 value = 0;
            IFC_RETURN(spValue->GetInt32(&value));
            pKey->bits = static_cast<UINT64>(static_cast<INT64>(value));
            return S_OK;
        }
    case wf::PropertyType_UInt32:
        {
            UINT32 value = 0;
            IFC_RETURN(spValue->GetUInt32(&value));
            pKey->bits = value;
            return S_OK;
        }
    case wf::PropertyType_Int64:
        {
            INT64 value = 0;
            IFC_RETURN(spValue->GetInt64(&value));
            pKey->bits = static_cast<UINT64>(value);
            return S_OK;
        }
    case wf::PropertyType_UInt64:
        IFC_RETURN(spValue->GetUInt64(&pKey->bits));
        return S_OK;
    case wf::PropertyType_Int16:
        {
            INT16 value = 0;
            IFC_RETURN(spValue->GetInt16(&value));
            pKey->bits = static_cast<UINT64>(static_cast<INT64>(value));
            return S_OK;
        }
    case wf::PropertyType_UInt16:
        {
            UINT16 value = 0;
            IFC_RETURN(spValue->GetUInt16(&value));
            pKey->bits = value;
            return S_OK;
        }
    case wf::PropertyType_UInt8:
        {
            BYTE value = 0;
            IFC_RETURN(spValue->GetUInt8(&value));
            pKey->bits = value;
            return S_OK;
        }
    case wf::PropertyType_Char16:
        {
            WCHAR value = 0;
            IFC_RETURN(spValue->GetChar16(&value));
            pKey->bits = value;
            return S_OK;
        }
    case wf::PropertyType_Boolean:
        {
            boolean value = false;
            IFC_RETURN(spValue->GetBoolean(&value));
            pKey->bits = value ? 1 : 0;
            return S_OK;
        }
    case wf::PropertyType_Double:
        {
            DOUBLE value = 0;
            IFC_RETURN(spValue->GetDouble(&value));
            value = (value == 0) ? 0 : value;
            memcpy(&pKey->bits, &value, sizeof(value));
            return S_OK;
        }
    case wf::PropertyType_Single:
        {
            FLOAT value = 0;
            IFC_RETURN(spValue->GetSingle(&value));
            value = (value == 0) ? 0 : value;
            UINT32 bits = 0;
            memcpy(&bits, &value, sizeof(value));
            pKey->bits = bits;
            return S_OK;
        }
    case wf::PropertyType_Guid:
        {
            GUID value = {};
            IFC_RETURN(spValue->GetGuid(&value));
            memcpy(&pKey->bits, &value, sizeof(UINT64));
            memcpy(&pKey->bits2, reinterpret_cast<BYTE*>(&value) + sizeof(UINT64), sizeof(UINT64));
            return S_OK;
        }
    case wf::PropertyType_DateTime:
        {
            wf::DateTime value = {};
            IFC_RETURN(spValue->GetDateTime(&value));
            pKey->bits = static_cast<UINT64>(value.UniversalTime);
            return S_OK;
        }
    case wf::PropertyType_TimeSpan:
        {
            wf::TimeSpan value = {};
            IFC_RETURN(spValue->GetTimeSpan(&value));
            pKey->bits = static_cast<UINT64>(value.Duration);
            return S_OK;
        }
    default:
        {
            ctl::ComPtr<IUnknown> spIdentity;
            IFC_RETURN(ctl::do_query_interface(spIdentity, pValue));
            pKey->type = wf::PropertyType_OtherType;
            pKey->isObject = true;
            pKey->bits = reinterpret_cast<UINT64>(spIdentity.Get());
            return S_OK;
        }
    }
}

// ---- CollectionViewNode ----

HRESULT CollectionViewNode::QueryInterfaceImpl(_In_ REFIID iid, _Outptr_ void** ppObject)
{
    if (InlineIsEqualGUID(iid, __uuidof(CollectionViewNode)))
    {
        *ppObject = static_cast<CollectionViewNode*>(this);
    }
    else if (InlineIsEqualGUID(iid, __uuidof(xaml_data::ICollectionViewNode)))
    {
        *ppObject = static_cast<xaml_data::ICollectionViewNode*>(this);
    }
    else if (InlineIsEqualGUID(iid, __uuidof(xaml_data::ICustomPropertyProvider)))
    {
        *ppObject = static_cast<xaml_data::ICustomPropertyProvider*>(this);
    }
    else if (InlineIsEqualGUID(iid, __uuidof(xaml_data::INotifyPropertyChanged)))
    {
        *ppObject = static_cast<xaml_data::INotifyPropertyChanged*>(this);
    }
    else
    {
        return ctl::WeakReferenceSource::QueryInterfaceImpl(iid, ppObject);
    }

    AddRefOuter();
    return S_OK;
}

void CollectionViewNode::OnReferenceTrackerWalk(INT walkType)
{
    m_propertyChangedHandlers.ReferenceTrackerWalk(static_cast<EReferenceTrackerWalkType>(walkType));
    ctl::WeakReferenceSource::OnReferenceTrackerWalk(walkType);
}

_Check_return_ HRESULT CollectionViewNode::Initialize(_In_ const std::shared_ptr<HierarchyStore>& spStore, NodeId id, _In_opt_ IInspectable* pItem, _In_opt_ IInspectable* pKey, bool isFilterContext)
{
    m_store = spStore;
    m_id = id;
    m_isFilterContext = isFilterContext;
    SetPtrValue(m_tpItem, pItem);
    SetPtrValue(m_tpKey, pKey);
    return S_OK;
}

void CollectionViewNode::Detach(bool isRaised)
{
    m_store.reset();
    m_id = c_noNode;
    if (m_tpChildren)
    {
        IGNOREHR(m_tpChildren->Detach(isRaised));
    }
}

_Check_return_ HRESULT CollectionViewNode::SetItem(_In_opt_ IInspectable* pItem)
{
    if (m_tpItem.Get() == pItem)
    {
        return S_OK;
    }
    SetPtrValue(m_tpItem, pItem);
    IFC_RETURN(RaisePropertyChanged(L"Item"));
    return S_OK;
}

_Check_return_ HRESULT CollectionViewNode::SetIsFilterContext(bool isFilterContext)
{
    if (m_isFilterContext == isFilterContext)
    {
        return S_OK;
    }
    m_isFilterContext = isFilterContext;
    IFC_RETURN(RaisePropertyChanged(L"IsFilterContext"));
    return S_OK;
}

bool CollectionViewNode::IsBoundTo(const HierarchyStore* pStore) const
{
    return m_id != c_noNode && m_store.lock().get() == pStore;
}

IFACEMETHODIMP CollectionViewNode::get_Item(_Outptr_result_maybenull_ IInspectable** ppValue)
{
    ARG_VALIDRETURNPOINTER(ppValue);
    IFC_RETURN(CheckThread());
    IFC_RETURN(m_tpItem.CopyTo(ppValue));
    return S_OK;
}

IFACEMETHODIMP CollectionViewNode::get_Key(_Outptr_result_maybenull_ IInspectable** ppValue)
{
    ARG_VALIDRETURNPOINTER(ppValue);
    IFC_RETURN(CheckThread());
    IFC_RETURN(m_tpKey.CopyTo(ppValue));
    return S_OK;
}

IFACEMETHODIMP CollectionViewNode::get_Parent(_Outptr_result_maybenull_ xaml_data::ICollectionViewNode** ppValue)
{
    ARG_VALIDRETURNPOINTER(ppValue);
    *ppValue = nullptr;
    IFC_RETURN(CheckThread());
    auto spStore = m_store.lock();
    if (spStore && m_id != c_noNode)
    {
        IFC_RETURN(spStore->GetParentProjection(m_id, ppValue));
    }
    return S_OK;
}

IFACEMETHODIMP CollectionViewNode::get_Children(_Outptr_ wfc::IObservableVector<IInspectable*>** ppValue)
{
    ARG_VALIDRETURNPOINTER(ppValue);
    IFC_RETURN(CheckThread());
    if (!m_tpChildren)
    {
        ctl::ComPtr<NodeListVector> spChildren;
        IFC_RETURN(ctl::ComObject<NodeListVector>::CreateInstance(spChildren.ReleaseAndGetAddressOf()));
        auto spStore = m_store.lock();
        if (spStore && m_id != c_noNode)
        {
            spChildren->Bind(spStore, m_id);
            IFC_RETURN(spStore->RegisterChildren(m_id, spChildren.Get()));
        }
        SetPtrValue(m_tpChildren, spChildren.Get());
    }

    *ppValue = static_cast<wfc::IObservableVector<IInspectable*>*>(m_tpChildren.Get());
    (*ppValue)->AddRef();
    return S_OK;
}

IFACEMETHODIMP CollectionViewNode::get_IsFilterContext(_Out_ BOOLEAN* pValue)
{
    ARG_VALIDRETURNPOINTER(pValue);
    IFC_RETURN(CheckThread());
    *pValue = m_isFilterContext;
    return S_OK;
}

IFACEMETHODIMP CollectionViewNode::get_HasChildren(_Out_ BOOLEAN* pValue)
{
    ARG_VALIDRETURNPOINTER(pValue);
    *pValue = FALSE;
    IFC_RETURN(CheckThread());
    auto spStore = m_store.lock();
    if (spStore && m_id != c_noNode)
    {
        *pValue = spStore->KeptCount(m_id) > 0;
    }
    return S_OK;
}

void CollectionViewNode::SetChildren(_In_ NodeListVector* pChildren)
{
    SetPtrValue(m_tpChildren, pChildren);
}

IFACEMETHODIMP CollectionViewNode::add_PropertyChanged(_In_ xaml_data::IPropertyChangedEventHandler* pHandler, _Out_ EventRegistrationToken* pToken)
{
    ARG_NOTNULL_RETURN(pHandler, "handler");
    ARG_VALIDRETURNPOINTER(pToken);
    IFC_RETURN(CheckThread());
    m_propertyChangedHandlers.AddHandler(pHandler, pToken);
    return S_OK;
}

IFACEMETHODIMP CollectionViewNode::remove_PropertyChanged(EventRegistrationToken token)
{
    IFC_RETURN(CheckThread());
    IFC_RETURN(m_propertyChangedHandlers.RemoveHandler(token));
    return S_OK;
}

// A name of its own, so a binding's accessor cache (keyed by this TypeName) never applies a node's accessors to
// another provider.
IFACEMETHODIMP CollectionViewNode::get_Type(_Out_ wxaml_interop::TypeName* pValue)
{
    ARG_VALIDRETURNPOINTER(pValue);
    IFC_RETURN(CheckThread());
    wxaml_interop::TypeName typeName = {};
    typeName.Kind = wxaml_interop::TypeKind_Metadata;
    IFC_RETURN(WindowsCreateString(STR_LEN_PAIR(L"Microsoft.UI.Xaml.Data.ICollectionViewNode"), &typeName.Name));
    *pValue = typeName;
    return S_OK;
}

_Check_return_ HRESULT CollectionViewNode::FromTarget(_In_opt_ IInspectable* pTarget, _Outptr_ CollectionViewNode** ppNode)
{
    *ppNode = nullptr;
    auto spNode = ctl::query_interface_cast<CollectionViewNode>(pTarget);
    if (!spNode)
    {
        return E_INVALIDARG;
    }
    *ppNode = spNode.Detach();
    return S_OK;
}

IFACEMETHODIMP CollectionViewNode::GetCustomProperty(_In_ HSTRING name, _Outptr_ xaml_data::ICustomProperty** ppValue)
{
    ARG_VALIDRETURNPOINTER(ppValue);
    *ppValue = nullptr;
    IFC_RETURN(CheckThread());
    if (wrl_wrappers::HStringReference(L"Item") == name)
    {
        IFC_RETURN(CustomProperty::CreateObjectProperty(name, [](IInspectable* pTarget, IInspectable** ppResult) -> HRESULT
        {
            ctl::ComPtr<CollectionViewNode> spNode;
            IFC_RETURN(FromTarget(pTarget, spNode.ReleaseAndGetAddressOf()));
            IFC_RETURN(spNode->get_Item(ppResult));
            return S_OK;
        }, ppValue));
    }
    else if (wrl_wrappers::HStringReference(L"Key") == name)
    {
        IFC_RETURN(CustomProperty::CreateObjectProperty(name, [](IInspectable* pTarget, IInspectable** ppResult) -> HRESULT
        {
            ctl::ComPtr<CollectionViewNode> spNode;
            IFC_RETURN(FromTarget(pTarget, spNode.ReleaseAndGetAddressOf()));
            IFC_RETURN(spNode->get_Key(ppResult));
            return S_OK;
        }, ppValue));
    }
    else if (wrl_wrappers::HStringReference(L"Parent") == name)
    {
        IFC_RETURN(CustomProperty::CreateObjectProperty(name, [](IInspectable* pTarget, IInspectable** ppResult) -> HRESULT
        {
            ctl::ComPtr<CollectionViewNode> spNode;
            IFC_RETURN(FromTarget(pTarget, spNode.ReleaseAndGetAddressOf()));
            IFC_RETURN(spNode->get_Parent(reinterpret_cast<xaml_data::ICollectionViewNode**>(ppResult)));
            return S_OK;
        }, ppValue));
    }
    else if (wrl_wrappers::HStringReference(L"Children") == name)
    {
        IFC_RETURN(CustomProperty::CreateObjectProperty(name, [](IInspectable* pTarget, IInspectable** ppResult) -> HRESULT
        {
            ctl::ComPtr<CollectionViewNode> spNode;
            IFC_RETURN(FromTarget(pTarget, spNode.ReleaseAndGetAddressOf()));
            IFC_RETURN(spNode->get_Children(reinterpret_cast<wfc::IObservableVector<IInspectable*>**>(ppResult)));
            return S_OK;
        }, ppValue));
    }
    else if (wrl_wrappers::HStringReference(L"HasChildren") == name)
    {
        IFC_RETURN(CustomProperty::CreateBooleanProperty(name, [](IInspectable* pTarget, IInspectable** ppResult) -> HRESULT
        {
            ctl::ComPtr<CollectionViewNode> spNode;
            BOOLEAN value = FALSE;
            IFC_RETURN(FromTarget(pTarget, spNode.ReleaseAndGetAddressOf()));
            IFC_RETURN(spNode->get_HasChildren(&value));
            IFC_RETURN(DirectUI::PropertyValue::CreateFromBoolean(value, ppResult));
            return S_OK;
        }, ppValue));
    }
    else if (wrl_wrappers::HStringReference(L"IsFilterContext") == name)
    {
        IFC_RETURN(CustomProperty::CreateBooleanProperty(name, [](IInspectable* pTarget, IInspectable** ppResult) -> HRESULT
        {
            ctl::ComPtr<CollectionViewNode> spNode;
            BOOLEAN value = FALSE;
            IFC_RETURN(FromTarget(pTarget, spNode.ReleaseAndGetAddressOf()));
            IFC_RETURN(spNode->get_IsFilterContext(&value));
            IFC_RETURN(DirectUI::PropertyValue::CreateFromBoolean(value, ppResult));
            return S_OK;
        }, ppValue));
    }
    return S_OK;
}
IFACEMETHODIMP CollectionViewNode::GetIndexedProperty(_In_ HSTRING name, _In_ wxaml_interop::TypeName type, _Outptr_ xaml_data::ICustomProperty** ppValue)
{
    *ppValue = nullptr;
    return S_OK;
}

IFACEMETHODIMP CollectionViewNode::GetStringRepresentation(_Out_ HSTRING* pValue)
{
    *pValue = nullptr;
    if (m_tpItem)
    {
        IFC_RETURN(FrameworkElement::GetStringFromObject(m_tpItem.Get(), pValue));
    }
    return S_OK;
}

_Check_return_ HRESULT CollectionViewNode::RaisePropertyChanged(_In_z_ const WCHAR* pName)
{
    if (m_propertyChangedHandlers.Empty())
    {
        return S_OK;
    }

    ctl::ComPtr<DirectUI::PropertyChangedEventArgs> spArgs;
    IFC_RETURN(ctl::make(&spArgs));
    IFC_RETURN(spArgs->put_PropertyName(wrl_wrappers::HStringReference(pName).Get()));
    IFC_RETURN(ContainRaiseFailure(m_propertyChangedHandlers.Raise(ctl::as_iinspectable(this), spArgs.Get())));
    return S_OK;
}

// ---- NodeListVector ----

HRESULT NodeListVector::QueryInterfaceImpl(_In_ REFIID iid, _Outptr_ void** ppObject)
{
    if (InlineIsEqualGUID(iid, __uuidof(NodeListVector)))
    {
        *ppObject = static_cast<NodeListVector*>(this);
    }
    else if (InlineIsEqualGUID(iid, __uuidof(wfc::IObservableVector<IInspectable*>)))
    {
        *ppObject = static_cast<wfc::IObservableVector<IInspectable*>*>(this);
    }
    else if (InlineIsEqualGUID(iid, __uuidof(wfc::IVector<IInspectable*>)))
    {
        *ppObject = static_cast<wfc::IVector<IInspectable*>*>(this);
    }
    else if (InlineIsEqualGUID(iid, __uuidof(wfc::IIterable<IInspectable*>)))
    {
        *ppObject = static_cast<wfc::IIterable<IInspectable*>*>(this);
    }
    else if (InlineIsEqualGUID(iid, __uuidof(ICollectionViewNodeBatch)))
    {
        *ppObject = static_cast<ICollectionViewNodeBatch*>(this);
    }
    else
    {
        return ctl::WeakReferenceSource::QueryInterfaceImpl(iid, ppObject);
    }

    AddRefOuter();
    return S_OK;
}

namespace
{
    void ReleaseNodeInfo(CollectionViewNodeInfo& info)
    {
        ReleaseInterface(info.Item);
        ReleaseInterface(info.Key);
    }
}

IFACEMETHODIMP NodeListVector::GetNodeInfos(UINT32 begin, UINT32 count, _Out_writes_(count) CollectionViewNodeInfo* pInfos)
{
    ARG_VALIDRETURNPOINTER(pInfos);
    ZeroMemory(pInfos, sizeof(*pInfos) * count);
    IFC_RETURN(CheckThread());
    auto spStore = m_store.lock();
    const UINT size = spStore ? spStore->KeptCount(m_owner) : 0;
    IFCEXPECTRC_RETURN(begin <= size && count <= size - begin, E_BOUNDS);
    auto release = wil::scope_exit([&]()
    {
        for (UINT32 i = 0; i < count; ++i)
        {
            ReleaseNodeInfo(pInfos[i]);
        }
        ZeroMemory(pInfos, sizeof(*pInfos) * count);
    });
    for (UINT32 i = 0; i < count; ++i)
    {
        const NodeId id = spStore->KeptAt(m_owner, begin + i);
        auto& info = pInfos[i];
        IFC_RETURN(spStore->GetItem(id, &info.Item));
        IFC_RETURN(spStore->GetKey(id, &info.Key));
        info.HasChildren = spStore->KeptCount(id) > 0;
        info.IsFilterContext = !spStore->nodes[id].isMatch;
    }
    release.release();
    return S_OK;
}

IFACEMETHODIMP NodeListVector::AddHasChildrenHandler(_In_ ICollectionViewNodeBatchHandler* pHandler, UINT64 cookie, _Out_ EventRegistrationToken* pToken)
{
    ARG_NOTNULL_RETURN(pHandler, "handler");
    ARG_VALIDRETURNPOINTER(pToken);
    IFC_RETURN(CheckThread());
    pToken->value = m_nextBatchToken++;
    m_batchHandlers.push_back({ pToken->value, cookie, pHandler });
    return S_OK;
}

IFACEMETHODIMP NodeListVector::RemoveHasChildrenHandler(EventRegistrationToken token)
{
    IFC_RETURN(CheckThread());
    auto found = std::find_if(m_batchHandlers.begin(), m_batchHandlers.end(), [&](const BatchHandler& entry) { return entry.token == token.value; });
    if (found != m_batchHandlers.end())
    {
        m_batchHandlers.erase(found);
    }
    return S_OK;
}

_Check_return_ HRESULT NodeListVector::RaiseHasChildrenChanged(UINT index)
{
    // A copy: a handler may add or remove handlers. A failing handler is contained like a VectorChanged handler.
    auto handlers = m_batchHandlers;
    for (const auto& entry : handlers)
    {
        const HRESULT hr = entry.spHandler->OnHasChildrenChanged(entry.cookie, index);
        if (hr == RPC_E_DISCONNECTED)
        {
            // Its listener is gone (a handler it could not remove): drop it.
            IFC_RETURN(RemoveHasChildrenHandler(EventRegistrationToken{ entry.token }));
            continue;
        }
        IFC_RETURN(ContainRaiseFailure(hr));
    }
    return S_OK;
}
void NodeListVector::OnReferenceTrackerWalk(INT walkType)
{
    m_handlers.ReferenceTrackerWalk(static_cast<EReferenceTrackerWalkType>(walkType));
    ctl::WeakReferenceSource::OnReferenceTrackerWalk(walkType);
}

void NodeListVector::Bind(_In_ const std::shared_ptr<HierarchyStore>& spStore, NodeId owner)
{
    m_store = spStore;
    m_owner = owner;
}

_Check_return_ HRESULT NodeListVector::Detach(bool isRaised)
{
    const bool wasBound = !m_store.expired();
    m_store.reset();
    m_owner = c_noNode;
    if (isRaised && wasBound)
    {
        IFC_RETURN(RaiseChanged(wfc::CollectionChange_Reset, 0));
    }
    return S_OK;
}

_Check_return_ HRESULT NodeListVector::RaiseChanged(wfc::CollectionChange change, UINT index)
{
    if (m_handlers.Empty())
    {
        return S_OK;
    }

    ctl::ComPtr<wfc::IVectorChangedEventArgs> spArgs;
    VectorChangedEventArgs* pArgs = nullptr;
    IFC_RETURN(ctl::ComObject<VectorChangedEventArgs>::CreateInstance(spArgs.ReleaseAndGetAddressOf()));
    spArgs.CastTo(&pArgs);
    IFC_RETURN(pArgs->put_CollectionChange(change));
    IFC_RETURN(pArgs->put_Index(index));
    IFC_RETURN(ContainRaiseFailure(m_handlers.Raise(this, spArgs.Get())));
    return S_OK;
}

IFACEMETHODIMP NodeListVector::add_VectorChanged(_In_ wfc::VectorChangedEventHandler<IInspectable*>* pHandler, _Out_ EventRegistrationToken* pToken)
{
    ARG_NOTNULL_RETURN(pHandler, "handler");
    ARG_VALIDRETURNPOINTER(pToken);
    IFC_RETURN(CheckThread());
    m_handlers.AddHandler(pHandler, pToken);
    return S_OK;
}

IFACEMETHODIMP NodeListVector::remove_VectorChanged(EventRegistrationToken token)
{
    IFC_RETURN(CheckThread());
    IFC_RETURN(m_handlers.RemoveHandler(token));
    return S_OK;
}

IFACEMETHODIMP NodeListVector::GetAt(UINT index, _Outptr_ IInspectable** ppItem)
{
    ARG_VALIDRETURNPOINTER(ppItem);
    *ppItem = nullptr;
    IFC_RETURN(CheckThread());
    auto spStore = m_store.lock();
    IFCEXPECTRC_RETURN(spStore && index < spStore->KeptCount(m_owner), E_BOUNDS);
    ctl::ComPtr<xaml_data::ICollectionViewNode> spNode;
    IFC_RETURN(spStore->GetProjection(spStore->KeptAt(m_owner, index), spNode.ReleaseAndGetAddressOf()));
    *ppItem = spNode.Detach();
    return S_OK;
}

IFACEMETHODIMP NodeListVector::get_Size(_Out_ UINT* pSize)
{
    ARG_VALIDRETURNPOINTER(pSize);
    IFC_RETURN(CheckThread());
    auto spStore = m_store.lock();
    *pSize = spStore ? spStore->KeptCount(m_owner) : 0;
    return S_OK;
}

_Check_return_ HRESULT NodeListVector::Snapshot(_Outptr_ InternalList** ppList)
{
    ctl::ComPtr<InternalList> spList;
    std::vector<ctl::ComPtr<IInspectable>> items;
    UINT size = 0;
    IFC_RETURN(get_Size(&size));
    items.reserve(size);
    for (UINT i = 0; i < size; ++i)
    {
        ctl::ComPtr<IInspectable> spItem;
        IFC_RETURN(GetAt(i, spItem.ReleaseAndGetAddressOf()));
        items.push_back(std::move(spItem));
    }
    IFC_RETURN(ctl::ComObject<InternalList>::CreateInstance(spList.ReleaseAndGetAddressOf()));
    IFC_RETURN(spList->ReplaceAll(items));
    *ppList = spList.Detach();
    return S_OK;
}

IFACEMETHODIMP NodeListVector::GetView(_Outptr_result_maybenull_ wfc::IVectorView<IInspectable*>** ppView)
{
    ARG_VALIDRETURNPOINTER(ppView);
    ctl::ComPtr<InternalList> spList;
    IFC_RETURN(Snapshot(spList.ReleaseAndGetAddressOf()));
    IFC_RETURN(spList->GetView(ppView));
    return S_OK;
}

// Only a node object of this list's nodes is found; it is located through the store, so no other node object is made.
IFACEMETHODIMP NodeListVector::IndexOf(_In_opt_ IInspectable* pValue, _Out_ UINT* pIndex, _Out_ BOOLEAN* pFound)
{
    ARG_VALIDRETURNPOINTER(pIndex);
    ARG_VALIDRETURNPOINTER(pFound);
    *pIndex = 0;
    *pFound = FALSE;
    IFC_RETURN(CheckThread());
    auto spStore = m_store.lock();
    auto spNode = ctl::query_interface_cast<CollectionViewNode>(pValue);
    UINT position = 0;
    if (spStore && spNode && spStore->TryGetPosition(m_owner, spNode.Get(), &position))
    {
        *pIndex = position;
        *pFound = TRUE;
    }
    return S_OK;
}
IFACEMETHODIMP NodeListVector::SetAt(UINT, _In_opt_ IInspectable*)
{
    return E_NOTIMPL;
}

IFACEMETHODIMP NodeListVector::InsertAt(UINT, _In_opt_ IInspectable*)
{
    return E_NOTIMPL;
}

IFACEMETHODIMP NodeListVector::RemoveAt(UINT)
{
    return E_NOTIMPL;
}

IFACEMETHODIMP NodeListVector::Append(_In_opt_ IInspectable*)
{
    return E_NOTIMPL;
}

IFACEMETHODIMP NodeListVector::RemoveAtEnd()
{
    return E_NOTIMPL;
}

IFACEMETHODIMP NodeListVector::Clear()
{
    return E_NOTIMPL;
}

IFACEMETHODIMP NodeListVector::First(_Outptr_ wfc::IIterator<IInspectable*>** ppIterator)
{
    ARG_VALIDRETURNPOINTER(ppIterator);
    ctl::ComPtr<InternalList> spList;
    IFC_RETURN(Snapshot(spList.ReleaseAndGetAddressOf()));
    IFC_RETURN(spList->First(ppIterator));
    return S_OK;
}

// ---- HierarchyStore ----

namespace
{
    // T answers its own IID with itself (CollectionViewNode, NodeListVector).
    template <typename T>
    ctl::ComPtr<T> ResolveWeak(ctl::WeakRefPtr& ref)
    {
        ctl::ComPtr<T> result;
        if (ref.Get())
        {
            ctl::ComPtr<IInspectable> spResolved;
            IGNOREHR(ref.AsIID(__uuidof(T), &spResolved));
            if (spResolved)
            {
                result.Attach(reinterpret_cast<T*>(spResolved.Detach()));
            }
        }
        return result;
    }
}

HierarchyStore::~HierarchyStore()
{
    DetachProjections(false /* isRaised */);
}

UINT HierarchyStore::KeptCount(NodeId owner) const
{
    if (owner == c_noNode)
    {
        return static_cast<UINT>(roots.size());
    }
    return (owner < nodes.size() && nodes[owner].isKept) ? static_cast<UINT>(nodes[owner].kept.size()) : 0;
}

NodeId HierarchyStore::KeptAt(NodeId owner, UINT index) const
{
    return (owner == c_noNode) ? roots[index] : nodes[owner].kept[index];
}

void HierarchyStore::ReferenceTrackerWalk(EReferenceTrackerWalkType walkType, bool isSortWalked)
{
    m_items.ReferenceTrackerWalk(walkType);
    m_keyObjects.ReferenceTrackerWalk(walkType);
    if (sort && !isSortWalked)
    {
        sort->references.ReferenceTrackerWalk(walkType);
    }
}

void HierarchyStore::Reserve(UINT count)
{
    nodes.reserve(count);
    sourceIndexOf.reserve(count);
    bySource.reserve(count);
    m_items.Reserve(count);
    owners.reserve(count);
}

UINT HierarchyStore::AllocateKeyObject(_In_opt_ IInspectable* pObject)
{
    if (!m_freeKeyObjects.empty())
    {
        const UINT slot = m_freeKeyObjects.back();
        m_freeKeyObjects.pop_back();
        VERIFYHR(m_keyObjects.SetAt(slot, pObject));
        return slot;
    }
    m_keyObjects.Append(pObject);
    return m_keyObjects.Size() - 1;
}

void HierarchyStore::FreeKeyObject(UINT slot)
{
    if (slot != c_noTrackerSlot)
    {
        VERIFYHR(m_keyObjects.SetAt(slot, nullptr));
        m_freeKeyObjects.push_back(slot);
    }
}

_Check_return_ HRESULT HierarchyStore::AllocateNode(
    _In_opt_ IInspectable* pItem,
    UINT sourceIndex,
    NodeKey&& key,
    _In_opt_ IInspectable* pKeyObject,
    NodeKey&& parentKey,
    _In_opt_ IInspectable* pParentKeyObject,
    bool isMatch,
    SortKeys&& keys,
    _Out_ NodeId* pId)
{
    NodeId id = c_noNode;
    if (!freeNodes.empty())
    {
        id = freeNodes.back();
        freeNodes.pop_back();
        nodes[id] = HierarchyNode();
        sourceIndexOf[id] = sourceIndex;
        IFC_RETURN(m_items.SetAt(id, pItem));
    }
    else
    {
        id = static_cast<NodeId>(nodes.size());
        nodes.emplace_back();
        sourceIndexOf.push_back(sourceIndex);
        m_items.Append(pItem);
    }

    auto& node = nodes[id];
    node.isAllocated = true;
    node.isMatch = isMatch;
    node.key = std::move(key);
    node.parentKey = std::move(parentKey);
    if (node.key.isObject)
    {
        node.keyObjectSlot = AllocateKeyObject(pKeyObject);
    }
    if (node.parentKey.isObject)
    {
        node.parentKeyObjectSlot = AllocateKeyObject(pParentKeyObject);
    }
    if (sort && sort->keys.FieldCount() > 0)
    {
        node.slot = sort->keys.Allocate(std::move(keys));
    }
    if (m_isIdentityIndexed)
    {
        IndexIdentity(id, pItem, true /* isAdded */);
    }
    *pId = id;
    return S_OK;
}

_Check_return_ HRESULT HierarchyStore::FreeNode(NodeId id)
{
    // Unreachable before its objects are told (a Children handler may look the item up), so no new object is bound to
    // an id about to be reused.
    nodes[id].isKept = false;
    if (m_isIdentityIndexed)
    {
        ctl::ComPtr<IInspectable> spItem;
        IFC_RETURN(m_items.GetAt(id, spItem.ReleaseAndGetAddressOf()));
        IndexIdentity(id, spItem.Get(), false /* isAdded */);
    }
    ReleaseProjection(id);
    auto& node = nodes[id];
    FreeKeyObject(node.keyObjectSlot);
    FreeKeyObject(node.parentKeyObjectSlot);
    if (sort && node.slot != SortKeyStore::c_noSlot)
    {
        sort->keys.Free(node.slot);
    }
    node = HierarchyNode();
    freeNodes.push_back(id);
    IFC_RETURN(m_items.SetAt(id, nullptr));
    return S_OK;
}

void HierarchyStore::IndexIdentity(NodeId id, _In_opt_ IInspectable* pItem, bool isAdded)
{
    ctl::ComPtr<IUnknown> spIdentity;
    if (pItem)
    {
        IGNOREHR(ctl::do_query_interface(spIdentity, pItem));
    }
    if (isAdded)
    {
        m_byIdentity.emplace(spIdentity.Get(), id);
        return;
    }
    auto range = m_byIdentity.equal_range(spIdentity.Get());
    for (auto entry = range.first; entry != range.second; ++entry)
    {
        if (entry->second == id)
        {
            m_byIdentity.erase(entry);
            return;
        }
    }
}

ctl::ComPtr<CollectionViewNode> HierarchyStore::LiveProjection(NodeId id)
{
    const UINT slot = nodes[id].projectionSlot;
    return (slot == c_noTrackerSlot) ? nullptr : ResolveWeak<CollectionViewNode>(m_projections[slot].node);
}

ctl::ComPtr<NodeListVector> HierarchyStore::LiveChildren(NodeId id)
{
    const UINT slot = nodes[id].projectionSlot;
    return (slot == c_noTrackerSlot) ? nullptr : ResolveWeak<NodeListVector>(m_projections[slot].children);
}

UINT HierarchyStore::EnsureProjectionSlot(NodeId id)
{
    auto& node = nodes[id];
    if (node.projectionSlot == c_noTrackerSlot)
    {
        if (!m_freeProjections.empty())
        {
            node.projectionSlot = m_freeProjections.back();
            m_freeProjections.pop_back();
        }
        else
        {
            node.projectionSlot = static_cast<UINT>(m_projections.size());
            m_projections.emplace_back();
        }
    }
    return node.projectionSlot;
}

_Check_return_ HRESULT HierarchyStore::RegisterChildren(NodeId id, _In_ NodeListVector* pChildren)
{
    const UINT slot = EnsureProjectionSlot(id);
    IFC_RETURN(ctl::AsWeak(ctl::as_iinspectable(pChildren), &m_projections[slot].children));
    return S_OK;
}

void HierarchyStore::ReleaseProjection(NodeId id)
{
    auto& node = nodes[id];
    if (node.projectionSlot == c_noTrackerSlot)
    {
        return;
    }

    const UINT slot = std::exchange(node.projectionSlot, c_noTrackerSlot);
    auto refs = std::exchange(m_projections[slot], ProjectionRefs());
    m_freeProjections.push_back(slot);
    DetachRefs(refs, true /* isRaised */);
}

// The node first, so a handler of its Children's Reset already sees it detached (no parent, no children).
void HierarchyStore::DetachRefs(ProjectionRefs& refs, bool isRaised)
{
    auto spProjection = ResolveWeak<CollectionViewNode>(refs.node);
    auto spChildren = ResolveWeak<NodeListVector>(refs.children);
    if (spProjection)
    {
        spProjection->Detach(isRaised);
    }
    if (spChildren)
    {
        IGNOREHR(spChildren->Detach(isRaised));
    }
}

void HierarchyStore::DetachProjections(bool isRaised)
{
    // By index, and each slot cleared before its objects are told: a handler may read the old nodes.
    for (NodeId id = 0; id < nodes.size(); ++id)
    {
        const UINT slot = std::exchange(nodes[id].projectionSlot, c_noTrackerSlot);
        if (slot == c_noTrackerSlot)
        {
            continue;
        }
        auto refs = std::exchange(m_projections[slot], ProjectionRefs());
        m_freeProjections.push_back(slot);
        DetachRefs(refs, isRaised);
    }
}

_Check_return_ HRESULT HierarchyStore::AdoptProjections(HierarchyStore& previous)
{
    for (NodeId oldId = 0; oldId < previous.nodes.size(); ++oldId)
    {
        auto& oldNode = previous.nodes[oldId];
        auto found = owners.find(oldNode.key);
        if (oldNode.projectionSlot == c_noTrackerSlot || found == owners.end())
        {
            continue;
        }
        const NodeId id = found->second;
        const UINT slot = EnsureProjectionSlot(id);
        m_projections[slot] = std::exchange(previous.m_projections[oldNode.projectionSlot], ProjectionRefs());
        oldNode.projectionSlot = c_noTrackerSlot;
        if (auto projection = LiveProjection(id))
        {
            ctl::ComPtr<IInspectable> item;
            ctl::ComPtr<IInspectable> key;
            IFC_RETURN(GetItem(id, item.ReleaseAndGetAddressOf()));
            IFC_RETURN(GetKey(id, key.ReleaseAndGetAddressOf()));
            IFC_RETURN(projection->Initialize(shared_from_this(), id, item.Get(), key.Get(), !nodes[id].isMatch));
        }
        if (auto children = LiveChildren(id))
        {
            children->Bind(shared_from_this(), id);
        }
    }
    return S_OK;
}

_Check_return_ HRESULT HierarchyStore::NotifyRetainedProjections()
{
    for (NodeId id = 0; id < nodes.size(); ++id)
    {
        if (auto projection = LiveProjection(id))
        {
            IFC_RETURN(projection->RaisePropertyChanged(L"Parent"));
            IFC_RETURN(projection->RaisePropertyChanged(L"HasChildren"));
            IFC_RETURN(projection->RaisePropertyChanged(L"IsFilterContext"));
        }
        if (auto children = LiveChildren(id))
        {
            IFC_RETURN(children->RaiseChanged(wfc::CollectionChange_Reset, 0));
        }
    }
    return S_OK;
}

void HierarchyStore::BeginFlatBatch()
{
    if (m_flatBatchDepth++ == 0)
    {
        m_flatBatchRows = 0;
        m_isFlatBatchDirty = false;
    }
}

_Check_return_ HRESULT HierarchyStore::EndFlatBatch(const HierarchyOutput& output, bool isPublished)
{
    ASSERT(m_flatBatchDepth > 0);
    if (m_flatBatchDepth == 0 || --m_flatBatchDepth > 0)
    {
        return S_OK;
    }
    m_flatBatchRows = 0;
    if (std::exchange(m_isFlatBatchDirty, false) && isPublished && output.pFlat)
    {
        IFC_RETURN(RepublishFlat(output));
    }
    return S_OK;
}

bool HierarchyStore::IsFlatPublished(UINT count)
{
    if (m_flatBatchDepth == 0)
    {
        return true;
    }
    m_flatBatchRows += count;
    m_isFlatBatchDirty = m_isFlatBatchDirty || m_flatBatchRows > c_maxFlatEvents;
    return !m_isFlatBatchDirty;
}
_Check_return_ HRESULT HierarchyStore::CompareNodes(NodeId left, NodeId right, _Out_ int* pResult)
{
    ctl::ComPtr<IInspectable> spLeft;
    ctl::ComPtr<IInspectable> spRight;
    if (sort->comparer.HasCustomSort())
    {
        IFC_RETURN(m_items.GetAt(left, spLeft.ReleaseAndGetAddressOf()));
        IFC_RETURN(m_items.GetAt(right, spRight.ReleaseAndGetAddressOf()));
    }
    IFC_RETURN(sort->comparer.Compare(
        spLeft.Get(), sort->keys.At(nodes[left].slot), sourceIndexOf[left],
        spRight.Get(), sort->keys.At(nodes[right].slot), sourceIndexOf[right], pResult));
    return S_OK;
}

_Check_return_ HRESULT HierarchyStore::CompareWithKeys(NodeId id, const SortKeys& keys, NodeId other, _Out_ int* pResult)
{
    ctl::ComPtr<IInspectable> spItem;
    ctl::ComPtr<IInspectable> spOther;
    if (sort->comparer.HasCustomSort())
    {
        IFC_RETURN(m_items.GetAt(id, spItem.ReleaseAndGetAddressOf()));
        IFC_RETURN(m_items.GetAt(other, spOther.ReleaseAndGetAddressOf()));
    }
    IFC_RETURN(sort->comparer.Compare(
        spItem.Get(), keys.data(), sourceIndexOf[id],
        spOther.Get(), sort->keys.At(nodes[other].slot), sourceIndexOf[other], pResult));
    return S_OK;
}

// Ties fall back to the source index, so a list is in source order when nothing sorts it.
_Check_return_ HRESULT HierarchyStore::SortKept(std::vector<NodeId>& list)
{
    if (list.size() < 2)
    {
        return S_OK;
    }

    if (!sort || sort->comparer.IsEmpty())
    {
        std::sort(list.begin(), list.end(), [this](NodeId left, NodeId right) { return sourceIndexOf[left] < sourceIndexOf[right]; });
        return S_OK;
    }

    if (sort->comparer.HasCustomSort())
    {
        IFC_RETURN(SafeStableSort(list, [this](NodeId left, NodeId right, bool* pIsBefore) -> HRESULT
        {
            int result = 0;
            IFC_RETURN(CompareNodes(left, right, &result));
            *pIsBefore = result < 0;
            return S_OK;
        }));
        return S_OK;
    }

    std::sort(list.begin(), list.end(), [this](NodeId left, NodeId right)
    {
        int result = 0;
        VERIFYHR(CompareNodes(left, right, &result));
        return result < 0;
    });
    return S_OK;
}

// Full build, after AllocateNode for every source item in source order. Duplicate keys and cycles degrade, as
// the design note describes; nothing here throws for the app's data.
_Check_return_ HRESULT HierarchyStore::BuildTree(_Out_ HierarchyDiagnostics* pDiagnostics)
{
    *pDiagnostics = HierarchyDiagnostics();
    const NodeId count = static_cast<NodeId>(nodes.size());

    for (NodeId id = 0; id < count; ++id)
    {
        auto& node = nodes[id];
        if (node.key.IsEmpty())
        {
            continue;
        }
        auto inserted = owners.emplace(node.key, id);
        if (inserted.second)
        {
            node.isOwner = true;
        }
        else
        {
            node.isDuplicate = true;
            duplicates[node.key].push_back(id);
            ++pDiagnostics->duplicateCount;
        }
    }

    for (NodeId id = 0; id < count; ++id)
    {
        auto& node = nodes[id];
        if (node.isDuplicate || node.parentKey.IsEmpty())
        {
            continue;
        }
        auto found = owners.find(node.parentKey);
        if (found != owners.end())
        {
            node.parent = found->second;
            nodes[found->second].children.push_back(id);
        }
        else
        {
            node.isWaiting = true;
            waiting[node.parentKey].push_back(id);
        }
    }

    // Cycles: walk up from each node; a walk that meets a node of its own path closed a cycle, whose member that
    // comes first in the source becomes a root.
    {
        enum : UINT8 { Unvisited, OnPath, Done };
        std::vector<UINT8> state(count, Unvisited);
        std::vector<NodeId> path;
        for (NodeId start = 0; start < count; ++start)
        {
            path.clear();
            NodeId id = start;
            while (id != c_noNode && state[id] == Unvisited)
            {
                state[id] = OnPath;
                path.push_back(id);
                id = nodes[id].parent;
            }

            if (id != c_noNode && state[id] == OnPath)
            {
                auto first = std::find(path.begin(), path.end(), id);
                NodeId broken = *first;
                for (auto member = first; member != path.end(); ++member)
                {
                    if (sourceIndexOf[*member] < sourceIndexOf[broken])
                    {
                        broken = *member;
                    }
                }
                auto& siblings = nodes[nodes[broken].parent].children;
                siblings.erase(std::remove(siblings.begin(), siblings.end(), broken), siblings.end());
                nodes[broken].parent = c_noNode;
                ++cycleBrokenCount;
                ++pDiagnostics->cycleCount;
            }

            for (NodeId member : path)
            {
                state[member] = Done;
            }
        }
    }

    // Filter counts, children before parents.
    std::vector<NodeId> postOrder;
    postOrder.reserve(count);
    {
        std::vector<std::pair<NodeId, UINT>> stack;
        for (NodeId root = 0; root < count; ++root)
        {
            if (nodes[root].parent != c_noNode)
            {
                continue;
            }
            stack.emplace_back(root, 0);
            while (!stack.empty())
            {
                auto& top = stack.back();
                const auto& children = nodes[top.first].children;
                if (top.second < children.size())
                {
                    const NodeId child = children[top.second++];
                    stack.emplace_back(child, 0);
                }
                else
                {
                    postOrder.push_back(top.first);
                    stack.pop_back();
                }
            }
        }
    }

    for (NodeId id : postOrder)
    {
        auto& node = nodes[id];
        node.isKept = node.IsKeptByRule();
        if (node.parent != c_noNode)
        {
            nodes[node.parent].matchingBelow += node.matchingBelow + (node.isMatch ? 1 : 0);
        }
    }

    for (NodeId id : postOrder)
    {
        auto& node = nodes[id];
        node.kept.clear();
        if (!node.isKept)
        {
            continue;
        }
        for (NodeId child : node.children)
        {
            if (nodes[child].isKept)
            {
                node.kept.push_back(child);
            }
        }
        IFC_RETURN(SortKept(node.kept));
        node.keptSubtree = 1;
        for (NodeId child : node.kept)
        {
            node.keptSubtree += nodes[child].keptSubtree;
        }
    }

    roots.clear();
    for (NodeId id = 0; id < count; ++id)
    {
        if (nodes[id].parent == c_noNode && nodes[id].isKept)
        {
            roots.push_back(id);
        }
    }
    IFC_RETURN(SortKept(roots));
    isDuplicateLogged = pDiagnostics->duplicateCount > 0;
    return S_OK;
}

void HierarchyStore::CollectPreOrder(std::vector<NodeId>& order) const
{
    order.clear();
    std::vector<std::pair<NodeId, UINT>> stack;
    for (NodeId root : roots)
    {
        order.push_back(root);
        stack.emplace_back(root, 0);
        while (!stack.empty())
        {
            auto& top = stack.back();
            const auto& kept = nodes[top.first].kept;
            if (top.second < kept.size())
            {
                const NodeId child = kept[top.second++];
                order.push_back(child);
                stack.emplace_back(child, 0);
            }
            else
            {
                stack.pop_back();
            }
        }
    }
}

_Check_return_ HRESULT HierarchyStore::FlatItems(const std::vector<NodeId>& order, _Out_ std::vector<ctl::ComPtr<IInspectable>>* pItems)
{
    pItems->clear();
    pItems->reserve(order.size());
    for (NodeId id : order)
    {
        ctl::ComPtr<IInspectable> spItem;
        IFC_RETURN(m_items.GetAt(id, spItem.ReleaseAndGetAddressOf()));
        pItems->push_back(std::move(spItem));
    }
    return S_OK;
}

UINT HierarchyStore::PositionOf(NodeId id)
{
    const auto& list = KeptList(nodes[id].parent);
    return static_cast<UINT>(std::find(list.begin(), list.end(), id) - list.begin());
}

// The parent's index, plus one, plus the kept subtrees of the siblings before it, up to the roots.
UINT HierarchyStore::FlatIndexOf(NodeId id)
{
    UINT index = 0;
    for (NodeId current = id; current != c_noNode; current = nodes[current].parent)
    {
        const NodeId parent = nodes[current].parent;
        for (NodeId sibling : KeptList(parent))
        {
            if (sibling == current)
            {
                break;
            }
            index += nodes[sibling].keptSubtree;
        }
        if (parent != c_noNode)
        {
            ++index;
        }
    }
    return index;
}

void HierarchyStore::ShiftSourceIndices(UINT index, int delta)
{
    // c_noNode: a slot whose node a failed change already removed (the store is stale then).
    if (delta > 0)
    {
        bySource.insert(bySource.begin() + index, c_noNode);
        for (UINT sourceIndex = index + 1; sourceIndex < bySource.size(); ++sourceIndex)
        {
            if (bySource[sourceIndex] != c_noNode)
            {
                sourceIndexOf[bySource[sourceIndex]] = sourceIndex;
            }
        }
    }
    else
    {
        bySource.erase(bySource.begin() + index);
        for (UINT sourceIndex = index; sourceIndex < bySource.size(); ++sourceIndex)
        {
            if (bySource[sourceIndex] != c_noNode)
            {
                sourceIndexOf[bySource[sourceIndex]] = sourceIndex;
            }
        }
    }
}

bool HierarchyStore::IsInsertComplex(UINT sourceIndex, const NodeKey& key, const NodeKey& parentKey, NodeId replacing) const
{
    if (!key.IsEmpty())
    {
        if (key == parentKey)
        {
            return true;
        }
        auto owner = owners.find(key);
        if (owner != owners.end() && owner->second != replacing)
        {
            // The new item comes first and would take the key from the item that has it.
            return sourceIndexOf[owner->second] >= sourceIndex;
        }
    }

    if (key.IsEmpty() || parentKey.IsEmpty())
    {
        return false;
    }

    // The new node would adopt the root that waits for its key; if that root is above its own parent, a cycle. A
    // replaced node's children wait for its key once it is gone.
    auto parent = owners.find(parentKey);
    if (parent == owners.end() || parent->second == replacing)
    {
        return false;
    }
    NodeId top = parent->second;
    for (NodeId up = nodes[top].parent; up != c_noNode; up = nodes[top].parent)
    {
        if (up == replacing)
        {
            return nodes[replacing].key == key;
        }
        top = up;
    }
    return nodes[top].isWaiting && nodes[top].parentKey == key;
}

bool HierarchyStore::IsRemoveComplex(NodeId id) const
{
    const auto& node = nodes[id];
    return cycleBrokenCount > 0 || (node.isOwner && duplicates.find(node.key) != duplicates.end());
}

// The siblings are the kept list InsertNode attaches the node to: its parent's (by parent key) or the roots. A parent that
// is not kept yet starts its kept list with the node, so the node is compared with nobody there.
_Check_return_ HRESULT HierarchyStore::CheckPlacement(_In_opt_ IInspectable* pItem, UINT sourceIndex, const NodeKey& key, const NodeKey& parentKey, const SortKeys& keys, NodeId replacing, _Out_opt_ UINT* pPosition)
{
    if (pPosition)
    {
        *pPosition = UINT_MAX;
    }
    if (!sort || !sort->comparer.HasCustomSort())
    {
        return S_OK;
    }

    NodeId parent = c_noNode;
    auto owner = key.IsEmpty() ? owners.end() : owners.find(key);
    const bool isDuplicate = owner != owners.end() && owner->second != replacing;
    if (!isDuplicate && !parentKey.IsEmpty())
    {
        auto found = owners.find(parentKey);
        if (found != owners.end() && found->second != replacing)
        {
            parent = found->second;
        }
    }
    if (parent != c_noNode && !nodes[parent].isKept)
    {
        return S_OK;
    }

    const auto& list = KeptList(parent);
    const bool isReplacedSibling = replacing != c_noNode && nodes[replacing].isKept && nodes[replacing].parent == parent;
    const auto sourceIndexAt = [&](UINT other)
    {
        const UINT otherSourceIndex = sourceIndexOf[list[other]];
        return otherSourceIndex + (replacing == c_noNode && otherSourceIndex >= sourceIndex ? 1 : 0);
    };
    UINT position = 0;
    IFC_RETURN(FindSortedRange(
        static_cast<UINT>(list.size()),
        isReplacedSibling ? PositionOf(replacing) : UINT_MAX,
        [&](UINT other, int* pResult) -> HRESULT
        {
            ctl::ComPtr<IInspectable> spOther;
            IFC_RETURN(m_items.GetAt(list[other], spOther.ReleaseAndGetAddressOf()));
            IFC_RETURN(sort->comparer.Compare(
                pItem, keys.data(), sourceIndex,
                spOther.Get(), sort->keys.At(nodes[list[other]].slot), sourceIndexAt(other), pResult));
            return S_OK;
        },
        sourceIndexAt,
        [this](UINT otherSourceIndex) { return isSortSkipped && isSortSkipped(otherSourceIndex); },
        &position));
    if (pPosition)
    {
        *pPosition = position;
    }
    return S_OK;
}

ctl::ComPtr<NodeListVector> HierarchyStore::NodeVector(NodeId parent, const HierarchyOutput& output)
{
    if (parent == c_noNode)
    {
        return output.getRoots ? output.getRoots() : nullptr;
    }
    return LiveChildren(parent);
}

_Check_return_ HRESULT HierarchyStore::FindInsertPosition(NodeId id, const std::vector<NodeId>& list, _Out_ UINT* pPosition)
{
    *pPosition = static_cast<UINT>(list.size());
    if (!sort || sort->comparer.IsEmpty())
    {
        const UINT sourceIndex = sourceIndexOf[id];
        *pPosition = static_cast<UINT>(std::lower_bound(list.begin(), list.end(), sourceIndex,
            [this](NodeId other, UINT value) { return sourceIndexOf[other] < value; }) - list.begin());
        return S_OK;
    }

    SortKeys keys;
    if (nodes[id].slot != SortKeyStore::c_noSlot)
    {
        const SortKey* pKeys = sort->keys.At(nodes[id].slot);
        keys.assign(pKeys, pKeys + sort->keys.FieldCount());
    }
    IFC_RETURN(FindSortedRange(
        static_cast<UINT>(list.size()),
        UINT_MAX,
        [&](UINT position, int* pResult) { return CompareWithKeys(id, keys, list[position], pResult); },
        [&](UINT position) { return sourceIndexOf[list[position]]; },
        [this](UINT sourceIndex) { return isSortSkipped && isSortSkipped(sourceIndex); },
        pPosition));
    return S_OK;
}

_Check_return_ HRESULT HierarchyStore::GetProjection(NodeId id, _Outptr_ xaml_data::ICollectionViewNode** ppNode)
{
    *ppNode = nullptr;
    if (id >= nodes.size() || !nodes[id].isAllocated || !nodes[id].isKept)
    {
        return S_OK;
    }
    auto spProjection = LiveProjection(id);
    if (!spProjection)
    {
        ctl::ComPtr<IInspectable> spItem;
        ctl::ComPtr<IInspectable> spKey;
        IFC_RETURN(m_items.GetAt(id, spItem.ReleaseAndGetAddressOf()));
        IFC_RETURN(GetKey(id, spKey.ReleaseAndGetAddressOf()));
        IFC_RETURN(ctl::ComObject<CollectionViewNode>::CreateInstance(spProjection.ReleaseAndGetAddressOf()));
        IFC_RETURN(spProjection->Initialize(shared_from_this(), id, spItem.Get(), spKey.Get(), !nodes[id].isMatch));
        if (auto spChildren = LiveChildren(id))
        {
            spProjection->SetChildren(spChildren.Get());
        }
        const UINT slot = EnsureProjectionSlot(id);
        IFC_RETURN(ctl::AsWeak(ctl::as_iinspectable(spProjection.Get()), &m_projections[slot].node));
    }

    IFC_RETURN(ctl::do_query_interface(*ppNode, ctl::as_iinspectable(spProjection.Get())));
    return S_OK;
}

// Only the owner of a key reports it, so a consumer that identifies nodes by Key never takes a duplicate for the owner.
// A duplicate becomes the owner only through a recompute, which makes new nodes. A scalar key is boxed again from its
// stored value.
_Check_return_ HRESULT HierarchyStore::GetKey(NodeId id, _Outptr_result_maybenull_ IInspectable** ppKey)
{
    *ppKey = nullptr;
    const auto& node = nodes[id];
    if (node.isDuplicate || node.key.IsEmpty())
    {
        return S_OK;
    }
    if (node.key.isObject)
    {
        IFC_RETURN(m_keyObjects.GetAt(node.keyObjectSlot, ppKey));
        return S_OK;
    }
    IFC_RETURN(BoxNodeKey(node.key, ppKey));
    return S_OK;
}
bool HierarchyStore::TryGetPosition(NodeId owner, _In_ CollectionViewNode* pNode, _Out_ UINT* pPosition)
{
    *pPosition = 0;
    if (!pNode->IsBoundTo(this))
    {
        return false;
    }
    const NodeId id = pNode->Id();
    if (id >= nodes.size() || !nodes[id].isKept || nodes[id].parent != owner || LiveProjection(id).Get() != pNode)
    {
        return false;
    }
    *pPosition = PositionOf(id);
    return *pPosition < KeptCount(owner);
}
_Check_return_ HRESULT HierarchyStore::GetParentProjection(NodeId id, _Outptr_result_maybenull_ xaml_data::ICollectionViewNode** ppNode)
{
    *ppNode = nullptr;
    const NodeId parent = nodes[id].parent;
    if (nodes[id].isKept && parent != c_noNode && nodes[parent].isKept)
    {
        IFC_RETURN(GetProjection(parent, ppNode));
    }
    return S_OK;
}

// By COM identity, through an index built on the first call. An item the source holds twice: its kept node that comes
// first in the source.
_Check_return_ HRESULT HierarchyStore::FindKeptNode(_In_opt_ IInspectable* pItem, _Out_ NodeId* pId)
{
    *pId = c_noNode;
    if (!m_isIdentityIndexed)
    {
        m_byIdentity.reserve(nodes.size());
        for (NodeId id = 0; id < nodes.size(); ++id)
        {
            if (nodes[id].isAllocated)
            {
                ctl::ComPtr<IInspectable> spItem;
                IFC_RETURN(m_items.GetAt(id, spItem.ReleaseAndGetAddressOf()));
                IndexIdentity(id, spItem.Get(), true /* isAdded */);
            }
        }
        m_isIdentityIndexed = true;
    }

    ctl::ComPtr<IUnknown> spIdentity;
    if (pItem)
    {
        IFC_RETURN(ctl::do_query_interface(spIdentity, pItem));
    }
    auto range = m_byIdentity.equal_range(spIdentity.Get());
    for (auto entry = range.first; entry != range.second; ++entry)
    {
        const NodeId id = entry->second;
        if (nodes[id].isKept && (*pId == c_noNode || sourceIndexOf[id] < sourceIndexOf[*pId]))
        {
            *pId = id;
        }
    }
    return S_OK;
}
_Check_return_ HRESULT HierarchyStore::RepublishFlat(const HierarchyOutput& output)
{
    std::vector<NodeId> order;
    std::vector<ctl::ComPtr<IInspectable>> items;
    CollectPreOrder(order);
    IFC_RETURN(FlatItems(order, &items));
    IFC_RETURN(output.pFlat->ReplaceAll(items));
    return S_OK;
}

// Puts a kept node (with its kept subtree already complete) into its parent's kept list, at its sorted place, and
// publishes it: the parent's node vector, then the flat list.
_Check_return_ HRESULT HierarchyStore::Attach(NodeId id, const HierarchyOutput& output, UINT validatedPosition)
{
    const NodeId parent = nodes[id].parent;
    auto& list = KeptList(parent);
    UINT position = validatedPosition;
    if (position == UINT_MAX)
    {
        IFC_RETURN(FindInsertPosition(id, list, &position));
    }
    ASSERT(position <= list.size());
    list.insert(list.begin() + position, id);
    const bool isFirstChild = (parent != c_noNode) && list.size() == 1;
    const UINT count = nodes[id].keptSubtree;
    for (NodeId ancestor = parent; ancestor != c_noNode; ancestor = nodes[ancestor].parent)
    {
        nodes[ancestor].keptSubtree += count;
    }

    if (auto spVector = NodeVector(parent, output))
    {
        IFC_RETURN(spVector->RaiseChanged(wfc::CollectionChange_ItemInserted, position));
    }
    if (isFirstChild)
    {
        IFC_RETURN(NotifyHasChildrenChanged(parent, output));
    }

    if (!output.pFlat || !IsFlatPublished(count))
    {
        return S_OK;
    }

    if (count > c_maxFlatEvents)
    {
        IFC_RETURN(RepublishFlat(output));
        return S_OK;
    }

    const UINT base = FlatIndexOf(id);
    std::vector<NodeId> subtree;
    subtree.reserve(count);
    {
        std::vector<std::pair<NodeId, UINT>> stack;
        subtree.push_back(id);
        stack.emplace_back(id, 0);
        while (!stack.empty())
        {
            auto& top = stack.back();
            const auto& kept = nodes[top.first].kept;
            if (top.second < kept.size())
            {
                const NodeId child = kept[top.second++];
                subtree.push_back(child);
                stack.emplace_back(child, 0);
            }
            else
            {
                stack.pop_back();
            }
        }
    }

    for (UINT i = 0; i < subtree.size(); ++i)
    {
        ctl::ComPtr<IInspectable> spItem;
        IFC_RETURN(m_items.GetAt(subtree[i], spItem.ReleaseAndGetAddressOf()));
        IFC_RETURN(output.pFlat->InternalInsertAt(base + i, spItem.Get()));
    }
    return S_OK;
}

_Check_return_ HRESULT HierarchyStore::Detach(NodeId id, const HierarchyOutput& output)
{
    const NodeId parent = nodes[id].parent;
    auto& list = KeptList(parent);
    const UINT position = static_cast<UINT>(std::find(list.begin(), list.end(), id) - list.begin());
    if (position >= list.size())
    {
        ASSERT(false);
        return E_UNEXPECTED;
    }

    const UINT count = nodes[id].keptSubtree;
    const bool isPublished = output.pFlat && IsFlatPublished(count);
    const UINT base = isPublished ? FlatIndexOf(id) : 0;
    list.erase(list.begin() + position);
    const bool isLastChild = (parent != c_noNode) && list.empty();
    for (NodeId ancestor = parent; ancestor != c_noNode; ancestor = nodes[ancestor].parent)
    {
        nodes[ancestor].keptSubtree -= count;
    }

    if (auto spVector = NodeVector(parent, output))
    {
        IFC_RETURN(spVector->RaiseChanged(wfc::CollectionChange_ItemRemoved, position));
    }
    if (isLastChild)
    {
        IFC_RETURN(NotifyHasChildrenChanged(parent, output));
    }

    if (!isPublished)
    {
        return S_OK;
    }

    if (count > c_maxFlatEvents)
    {
        IFC_RETURN(RepublishFlat(output));
        return S_OK;
    }

    for (UINT i = 0; i < count; ++i)
    {
        IFC_RETURN(output.pFlat->InternalRemoveAt(base));
    }
    return S_OK;
}

_Check_return_ HRESULT HierarchyStore::DetachRoots(const std::vector<NodeId>& ids, UINT rows, const HierarchyOutput& output)
{
    std::vector<bool> isDetached(nodes.size(), false);
    for (NodeId id : ids)
    {
        if (nodes[id].isKept)
        {
            ASSERT(nodes[id].parent == c_noNode);
            isDetached[id] = true;
        }
    }

    const bool isPublished = output.pFlat && IsFlatPublished(rows);
    roots.erase(std::remove_if(roots.begin(), roots.end(), [&isDetached](NodeId id) { return isDetached[id]; }), roots.end());

    if (auto spVector = NodeVector(c_noNode, output))
    {
        IFC_RETURN(spVector->RaiseChanged(wfc::CollectionChange_Reset, 0));
    }
    if (isPublished)
    {
        IFC_RETURN(RepublishFlat(output));
    }
    return S_OK;
}
void HierarchyStore::AddMatches(NodeId from, int delta)
{
    for (NodeId ancestor = from; ancestor != c_noNode && delta != 0; ancestor = nodes[ancestor].parent)
    {
        nodes[ancestor].matchingBelow = static_cast<UINT>(static_cast<int>(nodes[ancestor].matchingBelow) + delta);
    }
}

// child became kept: the ancestors that were not kept become kept as context, each with that one kept child, and the
// topmost of them is attached with the chain below it.
_Check_return_ HRESULT HierarchyStore::PromoteAncestors(NodeId child, const HierarchyOutput& output, UINT validatedPosition)
{
    NodeId top = child;
    std::vector<NodeId> promoted;
    for (NodeId ancestor = nodes[child].parent; ancestor != c_noNode && !nodes[ancestor].isKept; ancestor = nodes[ancestor].parent)
    {
        ASSERT(nodes[ancestor].IsKeptByRule());
        auto& node = nodes[ancestor];
        node.isKept = true;
        node.kept.assign(1, top);
        node.keptSubtree = 1 + nodes[top].keptSubtree;
        promoted.push_back(ancestor);
        top = ancestor;
    }
    for (NodeId ancestor : promoted)
    {
        if (auto children = LiveChildren(ancestor))
        {
            IFC_RETURN(children->RaiseChanged(wfc::CollectionChange_Reset, 0));
        }
        IFC_RETURN(NotifyHasChildrenChanged(ancestor, output));
    }
    IFC_RETURN(Attach(top, output, validatedPosition));
    return S_OK;
}

// The ancestors from 'from' up that no longer have a matching descendant (and do not match) stop being kept; their
// kept lists hold only that chain.
_Check_return_ HRESULT HierarchyStore::DemoteAncestors(NodeId from, const HierarchyOutput& output)
{
    NodeId top = c_noNode;
    for (NodeId ancestor = from; ancestor != c_noNode && nodes[ancestor].isKept && !nodes[ancestor].IsKeptByRule(); ancestor = nodes[ancestor].parent)
    {
        top = ancestor;
    }
    if (top == c_noNode)
    {
        return S_OK;
    }

    IFC_RETURN(Detach(top, output));
    // The whole chain first, then its objects: a handler of one Children Reset that reads another list of the chain
    // finds it already empty.
    std::vector<NodeId> chain;
    for (NodeId ancestor = from; ; ancestor = nodes[ancestor].parent)
    {
        auto& node = nodes[ancestor];
        node.isKept = false;
        node.kept.clear();
        node.keptSubtree = 0;
        chain.push_back(ancestor);
        if (ancestor == top)
        {
            break;
        }
    }
    for (const NodeId ancestor : chain)
    {
        ReleaseProjection(ancestor);
    }
    return S_OK;
}

_Check_return_ HRESULT HierarchyStore::SetIsFilterContext(NodeId id)
{
    if (auto spProjection = LiveProjection(id))
    {
        IFC_RETURN(spProjection->SetIsFilterContext(!nodes[id].isMatch));
    }
    return S_OK;
}

_Check_return_ HRESULT HierarchyStore::NotifyHasChildrenChanged(NodeId owner, const HierarchyOutput& output)
{
    if (auto spProjection = LiveProjection(owner))
    {
        IFC_RETURN(spProjection->RaisePropertyChanged(L"HasChildren"));
    }
    if (nodes[owner].isKept)
    {
        auto spList = NodeVector(nodes[owner].parent, output);
        if (spList && spList->HasBatchHandlers())
        {
            const UINT position = PositionOf(owner);
            if (position < KeptCount(nodes[owner].parent))
            {
                IFC_RETURN(spList->RaiseHasChildrenChanged(position));
            }
        }
    }
    return S_OK;
}

// A node allocated (AllocateNode) for a source item already in bySource: links it by its keys, adopts the roots that
// wait for its key, and publishes what becomes visible.
_Check_return_ HRESULT HierarchyStore::InsertNode(NodeId id, const HierarchyOutput& output, UINT validatedPosition)
{
    NodeId parent = c_noNode;
    {
        auto& node = nodes[id];
        if (!node.key.IsEmpty())
        {
            auto inserted = owners.emplace(node.key, id);
            if (inserted.second)
            {
                node.isOwner = true;
            }
            else
            {
                node.isDuplicate = true;
                duplicates[node.key].push_back(id);
                if (!isDuplicateLogged)
                {
                    isDuplicateLogged = true;
                    LogHierarchyDataError(1, 0);
                }
            }
        }

        if (!node.isDuplicate && !node.parentKey.IsEmpty())
        {
            auto found = owners.find(node.parentKey);
            if (found != owners.end() && found->second != id)
            {
                parent = found->second;
            }
            else
            {
                node.isWaiting = true;
                waiting[node.parentKey].push_back(id);
            }
        }
    }

    // The roots that waited for this key move under the new node: unpublished first, published with it.
    std::vector<NodeId> adopted;
    if (nodes[id].isOwner)
    {
        auto found = waiting.find(nodes[id].key);
        if (found != waiting.end())
        {
            adopted = std::move(found->second);
            waiting.erase(found);
        }
    }

    // Many adopted roots leave the roots in one pass and one Reset, so a consumer does not renumber the roots per root.
    UINT keptAdopted = 0;
    UINT keptRows = 0;
    for (NodeId orphan : adopted)
    {
        if (nodes[orphan].isKept)
        {
            ++keptAdopted;
            keptRows += nodes[orphan].keptSubtree;
        }
    }
    if (keptAdopted > c_maxFlatEvents)
    {
        IFC_RETURN(DetachRoots(adopted, keptRows, output));
    }
    else
    {
        for (NodeId orphan : adopted)
        {
            if (nodes[orphan].isKept)
            {
                IFC_RETURN(Detach(orphan, output));
            }
        }
    }

    {
        auto& node = nodes[id];
        node.parent = parent;
        for (NodeId orphan : adopted)
        {
            auto& child = nodes[orphan];
            child.isWaiting = false;
            child.parent = id;
            node.children.push_back(orphan);
            node.matchingBelow += child.matchingBelow + (child.isMatch ? 1 : 0);
            if (child.isKept)
            {
                node.kept.push_back(orphan);
            }
        }
    }
    IFC_RETURN(SortKept(nodes[id].kept));

    auto& node = nodes[id];
    if (parent != c_noNode)
    {
        nodes[parent].children.push_back(id);
    }
    node.isKept = node.IsKeptByRule();
    if (node.isKept)
    {
        node.keptSubtree = 1;
        for (NodeId child : node.kept)
        {
            node.keptSubtree += nodes[child].keptSubtree;
        }
        AddMatches(parent, static_cast<int>(node.matchingBelow + (node.isMatch ? 1 : 0)));
        IFC_RETURN(PromoteAncestors(id, output, validatedPosition));
    }
    IFC_RETURN(NotifyParentChanged(adopted));
    return S_OK;
}

// Unpublishes the node, re-roots its children (they wait for its key again) and frees it. The caller has removed it
// from bySource.
_Check_return_ HRESULT HierarchyStore::RemoveNode(NodeId id, const HierarchyOutput& output)
{
    const NodeId parent = nodes[id].parent;
    if (nodes[id].isKept)
    {
        IFC_RETURN(Detach(id, output));
    }

    const int matches = static_cast<int>(nodes[id].matchingBelow + (nodes[id].isMatch ? 1 : 0));
    if (matches > 0)
    {
        AddMatches(parent, -matches);
        IFC_RETURN(DemoteAncestors(parent, output));
    }

    if (parent != c_noNode)
    {
        auto& siblings = nodes[parent].children;
        siblings.erase(std::remove(siblings.begin(), siblings.end(), id), siblings.end());
    }

    if (nodes[id].isWaiting)
    {
        auto found = waiting.find(nodes[id].parentKey);
        if (found != waiting.end())
        {
            auto& list = found->second;
            list.erase(std::remove(list.begin(), list.end(), id), list.end());
            if (list.empty())
            {
                waiting.erase(found);
            }
        }
    }

    if (nodes[id].isDuplicate)
    {
        auto found = duplicates.find(nodes[id].key);
        if (found != duplicates.end())
        {
            auto& list = found->second;
            list.erase(std::remove(list.begin(), list.end(), id), list.end());
            if (list.empty())
            {
                duplicates.erase(found);
            }
        }
    }

    const auto children = std::move(nodes[id].children);
    if (nodes[id].isOwner)
    {
        owners.erase(nodes[id].key);
    }

    for (NodeId child : children)
    {
        auto& orphan = nodes[child];
        orphan.parent = c_noNode;
        orphan.isWaiting = true;
        waiting[orphan.parentKey].push_back(child);
    }

    for (NodeId child : children)
    {
        if (nodes[child].isKept)
        {
            IFC_RETURN(Attach(child, output));
        }
    }

    IFC_RETURN(FreeNode(id));
    IFC_RETURN(NotifyParentChanged(children));
    return S_OK;
}

_Check_return_ HRESULT HierarchyStore::NotifyParentChanged(const std::vector<NodeId>& ids)
{
    for (NodeId id : ids)
    {
        if (auto spProjection = LiveProjection(id))
        {
            IFC_RETURN(spProjection->RaisePropertyChanged(L"Parent"));
        }
    }
    return S_OK;
}

_Check_return_ HRESULT HierarchyStore::UpdateNode(NodeId id, _In_opt_ IInspectable* pItem, bool isMatch, _In_opt_ const SortKeys* pKeys, const HierarchyOutput& output, bool isReplace, UINT validatedPosition)
{
    const NodeId parent = nodes[id].parent;
    const bool wasKept = nodes[id].isKept;
    const bool isKept = isMatch || nodes[id].matchingBelow > 0;

    ctl::ComPtr<IInspectable> spOldItem;
    IFC_RETURN(m_items.GetAt(id, spOldItem.ReleaseAndGetAddressOf()));
    const bool isItemChanged = spOldItem.Get() != pItem;
    auto storeItem = [&](_In_opt_ IInspectable* pFrom, _In_opt_ IInspectable* pTo) -> HRESULT
    {
        if (m_isIdentityIndexed)
        {
            IndexIdentity(id, pFrom, false /* isAdded */);
        }
        IFC_RETURN(m_items.SetAt(id, pTo));
        if (m_isIdentityIndexed)
        {
            IndexIdentity(id, pTo, true /* isAdded */);
        }
        return S_OK;
    };
    if (isItemChanged)
    {
        IFC_RETURN(storeItem(spOldItem.Get(), pItem));
    }

    // The new place is found before anything is published, so a CustomSort that fails for the item fails the change
    // with the store and the outputs as they were (the flat engine also plans a change before it raises).
    bool isMoving = false;
    if (wasKept && isKept && pKeys && sort && !sort->comparer.IsEmpty())
    {
        auto& list = KeptList(parent);
        const UINT position = PositionOf(id);
        UINT newPosition = 0;
        UINT first = 0;
        UINT last = 0;
        const HRESULT hr = FindSortedRange(
            static_cast<UINT>(list.size()),
            position,
            [&](UINT other, int* pResult) { return CompareWithKeys(id, *pKeys, list[other], pResult); },
            [&](UINT other) { return sourceIndexOf[list[other]]; },
            [this](UINT sourceIndex) { return isSortSkipped && isSortSkipped(sourceIndex); },
            &newPosition, &first, &last);
        if (FAILED(hr))
        {
            if (isItemChanged)
            {
                IGNOREHR(storeItem(pItem, spOldItem.Get()));
            }
            IFC_RETURN(hr);
        }
        isMoving = position < first || position > last;
        validatedPosition = newPosition;
    }

    if (isItemChanged)
    {
        // The node first, so a handler of the flat change finds the item on it.
        if (auto spProjection = LiveProjection(id))
        {
            IFC_RETURN(spProjection->SetItem(pItem));
        }
        if (wasKept && output.pFlat)
        {
            IFC_RETURN(output.pFlat->InternalSetAt(FlatIndexOf(id), pItem));
        }
    }

    if (nodes[id].isMatch != isMatch)
    {
        nodes[id].isMatch = isMatch;
        AddMatches(parent, isMatch ? 1 : -1);
    }
    ASSERT(isKept == nodes[id].IsKeptByRule());

    if (isMoving)
    {
        IFC_RETURN(Detach(id, output));
    }

    if (pKeys && nodes[id].slot != SortKeyStore::c_noSlot)
    {
        sort->keys.Set(nodes[id].slot, *pKeys);
    }

    if (wasKept && isKept)
    {
        if (isMoving)
        {
            IFC_RETURN(Attach(id, output, validatedPosition));
        }
        else if (isReplace && spOldItem.Get() == pItem && output.pFlat)
        {
            // A same-object Replace is a refresh; consumers redraw the row in place.
            IFC_RETURN(output.pFlat->InternalSetAt(FlatIndexOf(id), pItem));
        }
        IFC_RETURN(SetIsFilterContext(id));
    }
    else if (wasKept)
    {
        IFC_RETURN(Detach(id, output));
        nodes[id].isKept = false;
        nodes[id].kept.clear();
        nodes[id].keptSubtree = 0;
        ReleaseProjection(id);
        IFC_RETURN(DemoteAncestors(parent, output));
    }
    else if (isKept)
    {
        auto& node = nodes[id];
        node.isKept = true;
        node.kept.clear();
        node.keptSubtree = 1;
        IFC_RETURN(SetIsFilterContext(id));
        IFC_RETURN(PromoteAncestors(id, output, validatedPosition));
    }
    return S_OK;
}

// ---- VectorCollectionView ----

HierarchyOutput VectorCollectionView::GetHierarchyOutput() const
{
    HierarchyOutput output;
    output.pFlat = static_cast<InternalList*>(m_tpInternalList.Get());
    output.getRoots = [this]() { return static_cast<NodeListVector*>(m_tpNodeList.Get()); };
    return output;
}

IFACEMETHODIMP VectorCollectionView::get_HierarchyDescription(_Outptr_result_maybenull_ xaml_data::IHierarchyDescription** ppValue)
{
    ARG_VALIDRETURNPOINTER(ppValue);
    IFC_RETURN(CheckThread());
    IFC_RETURN(m_tpHierarchyDescription.CopyTo(ppValue));
    return S_OK;
}

IFACEMETHODIMP VectorCollectionView::put_HierarchyDescription(_In_opt_ xaml_data::IHierarchyDescription* pValue)
{
    IFC_RETURN(CheckThread());
    IFC_RETURN(SetHierarchyDescription(pValue));
    IFC_RETURN(OnShapingRulesChanged());
    return S_OK;
}

bool VectorCollectionView::IsHierarchyEnabled()
{
    return !!Feature_ExperimentalApi::IsEnabled();
}

bool VectorCollectionView::HasHierarchyDescription() const
{
    return m_tpHierarchyDescription && IsHierarchyEnabled();
}

_Check_return_ HRESULT VectorCollectionView::RaiseCapabilityChanges()
{
    if (!IsHierarchyEnabled())
    {
        // Both are hierarchy capabilities; without the feature nothing can read them.
        return S_OK;
    }
    BOOLEAN canGroup = TRUE;
    bool canBuildHierarchy = true;
    IFC_RETURN(get_CanGroup(&canGroup));
    IFC_RETURN(CanBuildHierarchyNow(&canBuildHierarchy));
    if (std::exchange(m_lastCanGroup, !!canGroup) != !!canGroup)
    {
        IFC_RETURN(ContainRaiseFailure(RaisePropertyChanged(STR_LEN_PAIR(L"CanGroup"))));
    }
    // Only once something read it: a view that only groups (WPF-shaped use) raises nothing new.
    if (std::exchange(m_lastCanBuildHierarchy, canBuildHierarchy) != canBuildHierarchy && m_isCanBuildHierarchyRead)
    {
        IFC_RETURN(ContainRaiseFailure(RaisePropertyChanged(STR_LEN_PAIR(L"CanBuildHierarchy"))));
    }
    return S_OK;
}

_Check_return_ HRESULT VectorCollectionView::SetHierarchyDescription(_In_opt_ xaml_data::IHierarchyDescription* pValue)
{
    auto spPrevious = ctl::query_interface_cast<HierarchyDescription>(m_tpHierarchyDescription.Get());
    auto spDescription = ctl::query_interface_cast<HierarchyDescription>(pValue);
    if (pValue && IsHierarchyEnabled())
    {
        auto childrenDescription = ctl::query_interface_cast<xaml_data::IChildrenHierarchyDescription>(pValue);
        wrl_wrappers::HString path;
        if (childrenDescription)
        {
            IFC_RETURN(childrenDescription->get_ChildrenPath(path.GetAddressOf()));
        }
        if (WindowsGetStringLen(path.Get()) == 0)
        {
            static constexpr WCHAR message[] = L"An active ChildrenHierarchyDescription requires an explicit, nonempty ChildrenPath.";
            IFC_RETURN(ErrorHelper::OriginateError(E_INVALIDARG, ARRAYSIZE(message) - 1, message));
        }
        UINT groupCount = 0;
        if (m_tpGroupDescriptions)
        {
            IFC_RETURN(m_tpGroupDescriptions->get_Size(&groupCount));
        }
        IFC_RETURN(CheckHierarchyWithoutGrouping(groupCount));
        if (spDescription)
        {
            IFC_RETURN(spDescription->AddOwner(this));
        }
    }
    SetPtrValue(m_tpHierarchyDescription, pValue);

    // The description this view left stops telling it of its changes.
    if (spPrevious && spPrevious.Get() != spDescription.Get())
    {
        spPrevious->RemoveOwner(this);
    }
    return S_OK;
}

_Check_return_ HRESULT VectorCollectionView::CheckHierarchyWithoutGrouping(UINT groupCount)
{
    if (groupCount > 0)
    {
        static constexpr WCHAR c_message[] = L"A CollectionView cannot group its items and build a hierarchy at the same time.";
        IFC_RETURN(ErrorHelper::OriginateError(E_ILLEGAL_METHOD_CALL, ARRAYSIZE(c_message) - 1, c_message));
    }
    return S_OK;
}

_Check_return_ HRESULT VectorCollectionView::OnHierarchyDescriptionChanged(_In_ HierarchyDescription* pDescription)
{
    auto spCurrent = ctl::query_interface_cast<HierarchyDescription>(m_tpHierarchyDescription.Get());
    if (spCurrent.Get() == pDescription)
    {
        IFC_RETURN(OnShapingRulesChanged());
    }
    return S_OK;
}

IFACEMETHODIMP VectorCollectionView::get_CanBuildHierarchy(_Out_ BOOLEAN* pValue)
{
    ARG_VALIDRETURNPOINTER(pValue);
    bool canBuildHierarchy = true;
    IFC_RETURN(CanBuildHierarchyNow(&canBuildHierarchy));
    m_isCanBuildHierarchyRead = true;
    *pValue = canBuildHierarchy;
    return S_OK;
}

_Check_return_ HRESULT VectorCollectionView::CanBuildHierarchyNow(_Out_ bool* pValue)
{
    UINT groupCount = 0;
    if (m_tpGroupDescriptions)
    {
        IFC_RETURN(m_tpGroupDescriptions->get_Size(&groupCount));
    }
    *pValue = groupCount == 0;
    return S_OK;
}

IFACEMETHODIMP VectorCollectionView::get_CollectionNodes(_Outptr_result_maybenull_ wfc::IObservableVector<IInspectable*>** ppValue)
{
    ARG_VALIDRETURNPOINTER(ppValue);
    *ppValue = nullptr;
    IFC_RETURN(CheckThread());
    if (!m_isHierarchical || !m_spHierarchy)
    {
        return S_OK;
    }

    IFC_RETURN(EnsureNodeList());
    *ppValue = static_cast<wfc::IObservableVector<IInspectable*>*>(static_cast<NodeListVector*>(m_tpNodeList.Get()));
    (*ppValue)->AddRef();
    return S_OK;
}

IFACEMETHODIMP VectorCollectionView::NodeFromItem(_In_opt_ IInspectable* pItem, _Outptr_result_maybenull_ xaml_data::ICollectionViewNode** ppNode)
{
    ARG_VALIDRETURNPOINTER(ppNode);
    *ppNode = nullptr;
    IFC_RETURN(CheckThread());
    auto spStore = m_isHierarchical ? m_spHierarchy : nullptr;
    if (!spStore)
    {
        return S_OK;
    }

    NodeId id = c_noNode;
    IFC_RETURN(spStore->FindKeptNode(pItem, &id));
    if (id != c_noNode)
    {
        IFC_RETURN(spStore->GetProjection(id, ppNode));
    }
    return S_OK;
}

IFACEMETHODIMP VectorCollectionView::ContainsItem(_In_opt_ IInspectable* pItem, _Out_ BOOLEAN* pContains)
{
    ARG_VALIDRETURNPOINTER(pContains);
    *pContains = FALSE;
    IFC_RETURN(CheckThread());
    auto source = m_spHierarchySource;
    if (m_isHierarchical && source)
    {
        IFC_RETURN(source->ContainsItem(pItem, pContains));
    }
    return S_OK;
}

_Check_return_ HRESULT VectorCollectionView::EnsureNodeList()
{
    if (!m_tpNodeList)
    {
        ctl::ComPtr<NodeListVector> spList;
        IFC_RETURN(ctl::ComObject<NodeListVector>::CreateInstance(spList.ReleaseAndGetAddressOf()));
        spList->Bind(m_spHierarchy, c_noNode);
        SetPtrValue(m_tpNodeList, static_cast<wfc::IVector<IInspectable*>*>(spList.Get()));
    }
    return S_OK;
}

// Full build (RefreshOverride while hierarchical): every source item gets a node; keys, filter and sort keys are read
// once per item. The flat list and CollectionNodes are each announced with one Reset.
wfc::IVector<IInspectable*>* VectorCollectionView::ShapingSource() const
{
    return HasHierarchyDescription() && m_spHierarchySource ? m_spHierarchySource->Items() : m_tpSourceList.Get();
}

_Check_return_ HRESULT VectorCollectionView::OnHierarchySourceChanged(_In_opt_ wfc::IVectorChangedEventArgs* args)
{
    ++m_sourceListChangeCount;
    auto source = m_spHierarchySource;
    if (source)
    {
        if (args)
        {
            auto collection = m_tpSourceList.GetSafeReference();
            IFC_RETURN(source->RecordChange(collection.Get(), args));
            if (source != m_spHierarchySource || !HasHierarchyDescription())
            {
                return S_OK;
            }
        }
        source->Invalidate();
    }
    if (m_shapeBusyDepth > 0 || m_deferRefreshLevel > 0)
    {
        m_areSourceIndicesValid = false;
        if (m_shapeBusyDepth > 0)
        {
            m_isRecomputePending = true;
        }
        if (m_deferRefreshLevel > 0)
        {
            m_isRefreshPending = true;
        }
        return S_OK;
    }
    if (!m_spHierarchySource || !m_areSourceIndicesValid)
    {
        IFC_RETURN(RefreshOrDefer());
    }
    else if (!m_spHierarchySource->IsUpdating())
    {
        IFC_RETURN(m_spHierarchySource->Update(true));
        IFC_RETURN(RunPendingRecompute());
    }
    return S_OK;
}

_Check_return_ HRESULT VectorCollectionView::ProcessHierarchySourceChange(wfc::CollectionChange change, UINT index, _Inout_opt_ HRESULT* pNotificationFailure)
{
    ctl::ComPtr<VectorChangedEventArgs> args;
    IFC_RETURN(ctl::ComObject<VectorChangedEventArgs>::CreateInstance(args.ReleaseAndGetAddressOf()));
    IFC_RETURN(args->put_CollectionChange(change));
    IFC_RETURN(args->put_Index(index));
    IFC_RETURN(ProcessShapingCollectionChanged(args.Get(), pNotificationFailure));
    return S_OK;
}

_Check_return_ HRESULT VectorCollectionView::RefreshHierarchy()
{
    ctl::ComPtr<xaml_data::IHierarchyDescription> originalDescription = m_tpHierarchyDescription.Get();
    auto description = originalDescription.AsOrNull<xaml_data::IChildrenHierarchyDescription>();
    wrl_wrappers::HString path;
    IFC_RETURN(description->get_ChildrenPath(path.GetAddressOf()));
    if (WindowsGetStringLen(path.Get()) == 0)
    {
        static constexpr WCHAR message[] = L"ChildrenPath must not be empty.";
        IFC_RETURN(ErrorHelper::OriginateError(E_INVALIDARG, ARRAYSIZE(message) - 1, message));
    }
    auto source = m_spHierarchySource;
    if (!source || !source->UsesPath(path.Get()))
    {
        source = std::make_shared<HierarchySource>(this);
        IFC_RETURN(source->Initialize(path.Get()));
    }
    IFC_RETURN(source->Update(false));
    if (m_tpHierarchyDescription.Get() != originalDescription.Get())
    {
        return S_OK;
    }
    {
        std::shared_ptr<HierarchySource> previous;
        {
            AutoReentrantReferenceLock lock(DXamlServices::GetPeerTableHost());
            previous = std::exchange(m_spHierarchySource, source);
        }
    }
    auto spSort = std::make_shared<ShapingSortState>();
    auto spStore = std::make_shared<HierarchyStore>();
    ctl::ComPtr<xaml_data::ICollectionViewFilter> spFilter;
    HierarchyDiagnostics diagnostics;
    std::vector<ctl::ComPtr<IInspectable>> outputItems;
    std::vector<NodeId> order;
    const UINT sourceChangeCount = m_sourceListChangeCount;
    // As RefreshOverride: Refresh() reads every item again, and live changes app code makes while this runs stay marked.
    const bool isSourceReread = std::exchange(m_isSourceRereadRequested, false);
    const UINT64 liveChangeSerial = m_liveChangeSerial;
    UINT size = 0;

    IFC_RETURN(spSort->comparer.Initialize(m_tpSortDescriptions.Get(), m_tpCustomSort.Get(), m_culture.Get(), spSort->references));
    spSort->keys.Reset(spSort->comparer.FieldCount());
    spStore->sort = spSort;

    IFC_RETURN(ShapingSource()->get_Size(&size));
    spFilter = m_tpFilter.Get();
    spStore->Reserve(size);

    // Observed before the items are read, so a change app code makes to an item already read marks it.
    IFC_RETURN(RebuildLiveShapingItems(liveChangeSerial, true /* isBeforeEvaluation */, isSourceReread));

    for (UINT i = 0; i < size; ++i)
    {
        ctl::ComPtr<IInspectable> spItem;
        IFC_RETURN(ShapingSource()->GetAt(i, spItem.ReleaseAndGetAddressOf()));
        NodeId id = c_noNode;
        IFC_RETURN(AllocateHierarchyNode(*spStore, spFilter.Get(), spItem.Get(), i, &id));
        spStore->bySource.push_back(id);
    }

    IFC_RETURN(spStore->BuildTree(&diagnostics));
    spStore->CollectPreOrder(order);
    IFC_RETURN(spStore->FlatItems(order, &outputItems));
    IFC_RETURN(RebuildLiveShapingItems(liveChangeSerial));
    LogHierarchyDataError(diagnostics.duplicateCount, diagnostics.cycleCount);

    const bool wasHierarchical = m_isHierarchical;
    std::shared_ptr<HierarchyStore> spPrevious = spStore;
    ctl::ComPtr<xaml_data::ICollectionViewGroup> spPreviousRoot;
    {
        AutoReentrantReferenceLock lock(DXamlServices::GetPeerTableHost());
        std::swap(m_spSortState, spSort);
        std::swap(m_spHierarchy, spPrevious);
        std::swap(m_spGroupRoot, spPreviousRoot);
    }

    m_sourceIndices.clear();
    m_isHierarchical = true;
    m_sourceListSize = size;
    m_areSourceIndicesValid = (sourceChangeCount == m_sourceListChangeCount);

    if (spPrevious)
    {
        IFC_RETURN(spStore->AdoptProjections(*spPrevious));
    }
    if (m_tpNodeList)
    {
        auto pRoots = static_cast<NodeListVector*>(m_tpNodeList.Get());
        pRoots->Bind(spStore, c_noNode);
        IFC_RETURN(pRoots->RaiseChanged(wfc::CollectionChange_Reset, 0));
    }
    if (!wasHierarchical)
    {
        IFC_RETURN(ContainRaiseFailure(RaisePropertyChanged(STR_LEN_PAIR(L"CollectionNodes"))));
    }
    IFC_RETURN(static_cast<InternalList*>(m_tpInternalList.Get())->ReplaceAll(outputItems));
    IFC_RETURN(spStore->NotifyRetainedProjections());

    // After the roots' Reset, so a consumer that rebuilt from the new roots has already let go of these: the old
    // nodes' Children lists empty, and each one somebody still follows says so.
    if (spPrevious)
    {
        spPrevious->DetachProjections(true /* isRaised */);
    }
    return S_OK;
}

// The view stops being hierarchical: CollectionNodes turns null; consumers holding the old lists see them emptied.
_Check_return_ HRESULT VectorCollectionView::LeaveHierarchy()
{
    if (!m_isHierarchical)
    {
        return S_OK;
    }

    std::shared_ptr<HierarchyStore> spPrevious;
    std::shared_ptr<HierarchySource> previousSource;
    {
        AutoReentrantReferenceLock lock(DXamlServices::GetPeerTableHost());
        spPrevious = std::move(m_spHierarchy);
        previousSource = std::move(m_spHierarchySource);
    }
    m_isHierarchical = false;
    previousSource.reset();
    if (m_tpNodeList)
    {
        IFC_RETURN(static_cast<NodeListVector*>(m_tpNodeList.Get())->Detach(true /* isRaised */));
    }
    IFC_RETURN(ContainRaiseFailure(RaisePropertyChanged(STR_LEN_PAIR(L"CollectionNodes"))));
    if (spPrevious)
    {
        spPrevious->DetachProjections(true /* isRaised */);
    }
    return S_OK;
}

_Check_return_ HRESULT VectorCollectionView::AllocateHierarchyNode(
    _In_ HierarchyStore& store,
    _In_opt_ xaml_data::ICollectionViewFilter* pFilter,
    _In_opt_ IInspectable* pItem,
    UINT sourceIndex,
    _Out_ NodeId* pId)
{
    ctl::ComPtr<IInspectable> spKey;
    ctl::ComPtr<IInspectable> spParentKey;
    NodeKey key;
    NodeKey parentKey;
    SortKeys keys;
    bool isMatch = true;

    spKey = pItem;
    IFC_RETURN(MakeNodeKey(spKey.Get(), &key));
    IFC_RETURN(m_spHierarchySource->ParentOf(pItem, spParentKey.ReleaseAndGetAddressOf()));
    IFC_RETURN(MakeNodeKey(spParentKey.Get(), &parentKey));
    IFC_RETURN(PassesFilter(pFilter, pItem, &isMatch));
    if (store.sort->keys.FieldCount() > 0)
    {
        IFC_RETURN(store.sort->comparer.EvaluateKeys(pItem, &keys));
    }
    IFC_RETURN(store.AllocateNode(pItem, sourceIndex, std::move(key), spKey.Get(), std::move(parentKey), spParentKey.Get(), isMatch, std::move(keys), pId));
    return S_OK;
}

// A source Add, Remove or Replace on a hierarchical view. App code (key and sort getters, the filter, and a CustomSort on
// the new item's siblings, CheckPlacement) runs before anything changes, and so does the check whether the change needs
// a recompute (a key taken from a later duplicate, a cycle), which leaves *pIsApplied false and the store untouched. Then
// the tree is updated in place and each vector raises what changed in it. A change the store did not follow leaves it
// stale: only a recompute uses it again, even if the recompute the caller starts fails (a CurrentChanging handler that
// throws). One that fails or is overtaken once it began to change the store also invalidates the source indices.
_Check_return_ HRESULT VectorCollectionView::ProcessHierarchyCollectionChanged(wfc::CollectionChange change, UINT index, _Out_ bool* pIsApplied)
{
    auto spStore = m_spHierarchy;
    const UINT sourceChangeCount = m_sourceListChangeCount;
    const HierarchyOutput output = GetHierarchyOutput();
    const UINT previousSize = static_cast<UINT>(spStore ? spStore->bySource.size() : 0);
    HRESULT hr = S_OK;
    bool isMutating = false;

    *pIsApplied = false;
    auto invalidate = wil::scope_exit([&]() noexcept
    {
        if (!*pIsApplied && spStore)
        {
            spStore->isStale = true;
            if (isMutating)
            {
                m_areSourceIndicesValid = false;
            }
        }
    });
    if (!spStore || spStore->isStale || previousSize != m_sourceListSize
        + ((change == wfc::CollectionChange_ItemRemoved) ? 1 : 0)
        - ((change == wfc::CollectionChange_ItemInserted) ? 1 : 0))
    {
        return S_OK;
    }
    if (change == wfc::CollectionChange_ItemInserted ? index > previousSize : (index >= previousSize || spStore->bySource[index] == c_noNode))
    {
        return S_OK;
    }

    spStore->isSortSkipped = [this, change, index](UINT sourceIndex)
    {
        if (change == wfc::CollectionChange_ItemRemoved)
        {
            return IsSortDirtyAfterSourceChange(wfc::CollectionChange_ItemChanged, index, (sourceIndex >= index) ? sourceIndex + 1 : sourceIndex);
        }
        return IsSortDirtyAfterSourceChange(change, index, sourceIndex);
    };
    auto clearSkip = wil::scope_exit([&spStore]() noexcept { spStore->isSortSkipped = nullptr; });

    if (change == wfc::CollectionChange_ItemRemoved)
    {
        const NodeId id = spStore->bySource[index];
        if (spStore->IsRemoveComplex(id))
        {
            return S_OK;
        }
        BusyScope busy(m_shapeBusyDepth);
        isMutating = true;
        spStore->ShiftSourceIndices(index, -1);
        spStore->BeginFlatBatch();
        hr = spStore->RemoveNode(id, output);
        const HRESULT hrEnd = spStore->EndFlatBatch(output, SUCCEEDED(hr));
        IFC_RETURN(hr);
        IFC_RETURN(hrEnd);
        *pIsApplied = (sourceChangeCount == m_sourceListChangeCount);
        return S_OK;
    }

    ctl::ComPtr<IInspectable> spItem;
    ctl::ComPtr<IInspectable> spKey;
    ctl::ComPtr<IInspectable> spParentKey;
    NodeKey key;
    NodeKey parentKey;
    SortKeys keys;
    bool isMatch = true;
    {
        BusyScope busy(m_shapeBusyDepth);
        hr = [&]() -> HRESULT
        {
            // The source is app code too: a Refresh from its GetAt runs once this change is applied, not over it.
            IFC_RETURN(ShapingSource()->GetAt(index, spItem.ReleaseAndGetAddressOf()));
            ctl::ComPtr<xaml_data::ICollectionViewFilter> spFilter = m_tpFilter.Get();
            spKey = spItem;
            IFC_RETURN(MakeNodeKey(spKey.Get(), &key));
            IFC_RETURN(m_spHierarchySource->ParentOf(spItem.Get(), spParentKey.ReleaseAndGetAddressOf()));
            IFC_RETURN(MakeNodeKey(spParentKey.Get(), &parentKey));
            IFC_RETURN(PassesFilter(spFilter.Get(), spItem.Get(), &isMatch));
            if (spStore->sort->keys.FieldCount() > 0)
            {
                IFC_RETURN(spStore->sort->comparer.EvaluateKeys(spItem.Get(), &keys));
            }
            return S_OK;
        }();
    }
    IFC_RETURN(hr);
    if (sourceChangeCount != m_sourceListChangeCount || spStore->isStale)
    {
        return S_OK;
    }

    BusyScope busy(m_shapeBusyDepth);
    NodeId replaced = c_noNode;
    if (change == wfc::CollectionChange_ItemChanged)
    {
        const NodeId id = spStore->bySource[index];
        const auto& node = spStore->nodes[id];
        if (node.key == key && node.parentKey == parentKey)
        {
            if (isMatch && !node.isKept && spStore->sort->comparer.HasCustomSort())
            {
                return S_OK;
            }
            isMutating = true;
            spStore->BeginFlatBatch();
            hr = spStore->UpdateNode(id, spItem.Get(), isMatch, &keys, output, true);
            const HRESULT hrEnd = spStore->EndFlatBatch(output, SUCCEEDED(hr));
            IFC_RETURN(hr);
            IFC_RETURN(hrEnd);
            *pIsApplied = (sourceChangeCount == m_sourceListChangeCount);
            return S_OK;
        }

        if (spStore->IsRemoveComplex(id) || spStore->IsInsertComplex(index, key, parentKey, id))
        {
            return S_OK;
        }
        // A replacement that temporarily removes a context ancestor or re-parents surviving children
        // needs a complete plan. Incremental remove/insert would publish that intermediate topology.
        const NodeId parent = node.parent;
        if (!node.children.empty() ||
            (parent != c_noNode && !spStore->nodes[parent].isMatch &&
                spStore->nodes[parent].matchingBelow == node.matchingBelow + (node.isMatch ? 1 : 0)))
        {
            return S_OK;
        }
        replaced = id;
    }
    else if (spStore->IsInsertComplex(index, key, parentKey))
    {
        return S_OK;
    }
    if (isMatch && spStore->sort->comparer.HasCustomSort())
    {
        auto parent = spStore->owners.find(parentKey);
        if (parent != spStore->owners.end() && !spStore->nodes[parent->second].isKept)
        {
            // A custom comparer must validate the whole newly admitted chain before it is published.
            return S_OK;
        }
    }
    UINT validatedPosition = UINT_MAX;
    // Reuse the successful preflight: comparisons must not fail after the store has begun to mutate.
    IFC_RETURN(spStore->CheckPlacement(spItem.Get(), index, key, parentKey, keys, replaced, &validatedPosition));

    std::vector<std::pair<NodeId, SortKeys>> ancestorKeys;
    if (isMatch && !parentKey.IsEmpty())
    {
        auto parent = spStore->owners.find(parentKey);
        if (parent != spStore->owners.end())
        {
            for (NodeId ancestor = parent->second; ancestor != c_noNode && !spStore->nodes[ancestor].isKept; ancestor = spStore->nodes[ancestor].parent)
            {
                ctl::ComPtr<IInspectable> item;
                SortKeys currentKeys;
                IFC_RETURN(spStore->GetItem(ancestor, item.ReleaseAndGetAddressOf()));
                IFC_RETURN(spStore->sort->comparer.EvaluateKeys(item.Get(), &currentKeys));
                const auto& node = spStore->nodes[ancestor];
                IFC_RETURN(spStore->CheckPlacement(item.Get(), spStore->sourceIndexOf[ancestor],
                    node.key, node.parentKey, currentKeys, ancestor));
                ancestorKeys.emplace_back(ancestor, std::move(currentKeys));
            }
        }
    }
    if (sourceChangeCount != m_sourceListChangeCount || spStore->isStale)
    {
        return S_OK;
    }
    for (auto const& entry : ancestorKeys)
    {
        if (spStore->nodes[entry.first].slot != SortKeyStore::c_noSlot)
        {
            spStore->sort->keys.Set(spStore->nodes[entry.first].slot, entry.second);
        }
    }

    isMutating = true;
    spStore->BeginFlatBatch();
    hr = [&]() -> HRESULT
    {
        if (replaced != c_noNode)
        {
            IFC_RETURN(spStore->RemoveNode(replaced, output));
            spStore->bySource[index] = c_noNode;
        }
        else
        {
            spStore->ShiftSourceIndices(index, 1);
        }

        NodeId id = c_noNode;
        IFC_RETURN(spStore->AllocateNode(spItem.Get(), index, std::move(key), spKey.Get(), std::move(parentKey), spParentKey.Get(), isMatch, std::move(keys), &id));
        spStore->bySource[index] = id;
        IFC_RETURN(spStore->InsertNode(id, output, validatedPosition));
        return S_OK;
    }();
    const HRESULT hrEnd = spStore->EndFlatBatch(output, SUCCEEDED(hr));
    IFC_RETURN(hr);
    IFC_RETURN(hrEnd);
    *pIsApplied = (sourceChangeCount == m_sourceListChangeCount);
    return S_OK;
}

// A live restore of one item while hierarchical: its filter result and sort keys are read again, and the node is
// moved among its siblings, or shown or hidden with its context ancestors.
_Check_return_ HRESULT VectorCollectionView::RestoreHierarchyItem(UINT sourceIndex, bool isFiltering, bool isResorting, _In_opt_ IInspectable* pItem, const std::function<bool(UINT)>& isSkipped, _Out_ bool* pIsApplied)
{
    auto spStore = m_spHierarchy;
    const UINT sourceChangeCount = m_sourceListChangeCount;
    *pIsApplied = false;
    if (!spStore || spStore->isStale || sourceIndex >= spStore->bySource.size() || spStore->bySource[sourceIndex] == c_noNode)
    {
        return S_OK;
    }

    const NodeId id = spStore->bySource[sourceIndex];
    bool isMatch = spStore->nodes[id].isMatch;
    bool hasKeys = isResorting;
    SortKeys keys;
    // The hidden ancestors the item brings into the view as context, with their sort keys read now.
    std::vector<std::pair<NodeId, SortKeys>> ancestorKeys;
    HRESULT hr = S_OK;
    {
        BusyScope busy(m_shapeBusyDepth);
        hr = [&]() -> HRESULT
        {
            if (isFiltering)
            {
                ctl::ComPtr<xaml_data::ICollectionViewFilter> spFilter = m_tpFilter.Get();
                IFC_RETURN(PassesFilter(spFilter.Get(), pItem, &isMatch));
            }
            if (isResorting)
            {
                IFC_RETURN(spStore->sort->comparer.EvaluateKeys(pItem, &keys));
            }

            // Nodes that enter the view are placed by their current sort keys, even without live sorting, as the flat
            // engine reads an item's keys when the filter admits it: the item, and the ancestors it brings in as context.
            if (isMatch && !spStore->nodes[id].isKept && spStore->sort->keys.FieldCount() > 0)
            {
                if (!hasKeys)
                {
                    IFC_RETURN(spStore->sort->comparer.EvaluateKeys(pItem, &keys));
                    hasKeys = true;
                }
                for (NodeId ancestor = spStore->nodes[id].parent; ancestor != c_noNode && !spStore->nodes[ancestor].isKept; ancestor = spStore->nodes[ancestor].parent)
                {
                    ctl::ComPtr<IInspectable> spAncestor;
                    SortKeys ancestorKey;
                    IFC_RETURN(spStore->GetItem(ancestor, spAncestor.ReleaseAndGetAddressOf()));
                    IFC_RETURN(spStore->sort->comparer.EvaluateKeys(spAncestor.Get(), &ancestorKey));
                    ancestorKeys.emplace_back(ancestor, std::move(ancestorKey));
                }
            }
            return S_OK;
        }();
    }
    IFC_RETURN(hr);
    if (sourceChangeCount != m_sourceListChangeCount || spStore->isStale)
    {
        return S_OK;
    }

    BusyScope busy(m_shapeBusyDepth);
    spStore->isSortSkipped = isSkipped;
    auto clearSkip = wil::scope_exit([&spStore]() noexcept { spStore->isSortSkipped = nullptr; });
    UINT validatedPosition = UINT_MAX;
    if (isMatch && !spStore->nodes[id].isKept && spStore->sort->comparer.HasCustomSort())
    {
        // Validate the top of the newly visible chain before changing any node's membership.
        NodeId top = id;
        for (NodeId ancestor = spStore->nodes[id].parent;
            ancestor != c_noNode && !spStore->nodes[ancestor].isKept;
            ancestor = spStore->nodes[ancestor].parent)
        {
            top = ancestor;
        }
        ctl::ComPtr<IInspectable> spTopItem;
        if (top == id)
        {
            spTopItem = pItem;
        }
        else
        {
            IFC_RETURN(spStore->GetItem(top, spTopItem.ReleaseAndGetAddressOf()));
        }
        const SortKeys* pTopKeys = &keys;
        for (const auto& entry : ancestorKeys)
        {
            if (entry.first == top)
            {
                pTopKeys = &entry.second;
                break;
            }
        }
        const auto& topNode = spStore->nodes[top];
        IFC_RETURN(spStore->CheckPlacement(spTopItem.Get(), spStore->sourceIndexOf[top],
            topNode.key, topNode.parentKey, *pTopKeys, top, &validatedPosition));
        if (sourceChangeCount != m_sourceListChangeCount || spStore->isStale)
        {
            return S_OK;
        }
    }
    auto invalidate = wil::scope_exit([&]() noexcept
    {
        if (!*pIsApplied)
        {
            spStore->isStale = true;
            m_areSourceIndicesValid = false;
        }
    });
    for (const auto& entry : ancestorKeys)
    {
        if (spStore->nodes[entry.first].slot != SortKeyStore::c_noSlot)
        {
            spStore->sort->keys.Set(spStore->nodes[entry.first].slot, entry.second);
        }
    }
    const HierarchyOutput output = GetHierarchyOutput();
    spStore->BeginFlatBatch();
    hr = spStore->UpdateNode(id, pItem, isMatch, hasKeys ? &keys : nullptr, output, false, validatedPosition);
    const HRESULT hrEnd = spStore->EndFlatBatch(output, SUCCEEDED(hr));
    IFC_RETURN(hr);
    IFC_RETURN(hrEnd);
    *pIsApplied = (sourceChangeCount == m_sourceListChangeCount);
    return S_OK;
}
void VectorCollectionView::WalkHierarchy(EReferenceTrackerWalkType walkType)
{
    if (m_spHierarchySource)
    {
        m_spHierarchySource->ReferenceTrackerWalk(walkType);
    }
    if (m_spHierarchy)
    {
        // The current tree sorts with the view's sort state, which the view walks itself.
        m_spHierarchy->ReferenceTrackerWalk(walkType, m_spHierarchy->sort == m_spSortState);
    }
}

void VectorCollectionView::ReleaseHierarchy()
{
    if (!m_spHierarchy && !m_spHierarchySource)
    {
        return;
    }
    std::shared_ptr<HierarchyStore> spHierarchy;
    std::shared_ptr<HierarchySource> source;
    {
        AutoReentrantReferenceLock lock(DXamlServices::GetPeerTableHost());
        spHierarchy = std::move(m_spHierarchy);
        source = std::move(m_spHierarchySource);
    }
}

// ---- HierarchyDescription / ChildrenHierarchyDescription ----

_Check_return_ HRESULT HierarchyDescription::AddOwner(_In_ VectorCollectionView* pView)
{
    IFC_RETURN(m_owners.Add(pView));
    return S_OK;
}

void HierarchyDescription::RemoveOwner(_In_ VectorCollectionView* pView)
{
    m_owners.Remove(pView);
}

// As GroupDescription.NotifyOwners: every view that builds its tree with this description rebuilds it, even when one
// fails; the first failure is returned.
_Check_return_ HRESULT HierarchyDescription::NotifyOwners()
{
    IFC_RETURN(m_owners.NotifyAll([this](VectorCollectionView* pView) { return pView->OnHierarchyDescriptionChanged(this); }));
    return S_OK;
}

// PropertyChanged is raised even when a view failed to rebuild, and that failure is returned after it.
_Check_return_ HRESULT HierarchyDescription::OnPropertiesChanged(std::initializer_list<const WCHAR*> names)
{
    const HRESULT hrOwners = NotifyOwners();
    PropertyChangedEventSourceType* pEventSource = nullptr;
    IFC_RETURN(GetPropertyChangedEventSourceNoRef(&pEventSource));
    for (const WCHAR* pName : names)
    {
        ctl::ComPtr<PropertyChangedEventArgs> spArgs;
        IFC_RETURN(ctl::make(&spArgs));
        IFC_RETURN(spArgs->put_PropertyName(wrl_wrappers::HStringReference(pName).Get()));
        IFC_RETURN(pEventSource->Raise(ctl::as_iinspectable(this), spArgs.Get()));
    }
    IFC_RETURN(hrOwners);
    return S_OK;
}

_Check_return_ HRESULT ChildrenHierarchyDescriptionFactory::CreateInstanceWithChildrenPathImpl(
    _In_ HSTRING childrenPath,
    _Outptr_ xaml_data::IChildrenHierarchyDescription** ppInstance)
{
    ctl::ComPtr<ChildrenHierarchyDescription> spDescription;
    IFC_RETURN(ctl::make(&spDescription));
    IFC_RETURN(spDescription->put_ChildrenPath(childrenPath));
    IFC_RETURN(spDescription.CopyTo(ppInstance));
    return S_OK;
}

_Check_return_ HRESULT ChildrenHierarchyDescription::OnPropertyChanged2(_In_ const PropertyChangedParams& args)
{
    IFC_RETURN(ChildrenHierarchyDescriptionGenerated::OnPropertyChanged2(args));

    switch (args.m_pDP->GetIndex())
    {
    case KnownPropertyIndex::ChildrenHierarchyDescription_ChildrenPath:
        IFC_RETURN(OnPropertiesChanged({ L"ChildrenPath" }));
        break;
    }
    return S_OK;
}
