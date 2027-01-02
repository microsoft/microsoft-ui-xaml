// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "ItemsControlAutomationPeer.g.h"
#include <optional>
#include <unordered_map>

namespace DirectUI
{
    class ItemAutomationPeer;

    // Represents the ItemsControlAutomationPeer
    PARTIAL_CLASS(ItemsControlAutomationPeer)
    {
        public:
            class PeerIdentitySet
            {
            public:
                PeerIdentitySet() noexcept = default;
                PeerIdentitySet(const PeerIdentitySet&) = delete;
                PeerIdentitySet& operator=(const PeerIdentitySet&) = delete;

                _Check_return_ HRESULT TryAdd(_In_ IUnknown* peer, _Out_ bool& added);
                _Check_return_ HRESULT Seed(_In_ wfc::IVector<xaml_automation_peers::AutomationPeer*>* peers);
                _Check_return_ HRESULT Seed(_In_ wfc::IVector<xaml_automation_peers::ItemAutomationPeer*>* peers);
                _Check_return_ HRESULT Contains(_In_ IUnknown* peer, _Out_ bool& contains) const;
                void Clear() noexcept { m_identities.reset(); }

            private:
                // Avoid allocating a table for an empty publication query.
                std::optional<std::unordered_map<IUnknown*, ctl::ComPtr<IUnknown>>> m_identities;
            };

            // Answers GetItemPeerFromChildrenCache for each item of a children enumeration without rescanning the
            // storage. Reference items are found by COM identity in an index of the storage; boxed values
            // (IPropertyValue) compare by value, so they keep the ordered PropertyValue::AreEqual search. A lookup
            // for a single item would build an index only to discard it, so it can use the ordered search instead.
            class ItemPeerLookup
            {
            public:
                explicit ItemPeerLookup(_In_ ItemsControlAutomationPeer* owner, bool useIndex = true) noexcept
                    : m_owner(owner), m_useIndex(useIndex) {}
                ItemPeerLookup(const ItemPeerLookup&) = delete;
                ItemPeerLookup& operator=(const ItemPeerLookup&) = delete;

                _Check_return_ HRESULT Find(
                    _In_ IInspectable* item,
                    _Outptr_result_maybenull_ xaml_automation_peers::IItemAutomationPeer** peer);
                void Clear() noexcept;

            private:
                // Indexes further peers of m_indexedStorage, up to count, stopping after the first peer for the item.
                _Check_return_ HRESULT IndexPeersUntil(
                    _In_ IUnknown* itemIdentity,
                    UINT count,
                    _Outptr_result_maybenull_ xaml_automation_peers::IItemAutomationPeer** peer);

                ItemsControlAutomationPeer* m_owner;
                bool m_useIndex;
                ctl::ComPtr<TrackerCollection<xaml_automation_peers::ItemAutomationPeer*>> m_indexedStorage;
                UINT m_indexedCount = 0;
                // Item identity -> (identity reference, first peer in storage order with that item).
                std::unordered_map<IUnknown*, std::pair<ctl::ComPtr<IUnknown>, ctl::ComPtr<xaml_automation_peers::IItemAutomationPeer>>> m_peersByItem;
            };

            // Initializes a new instance of the ButtonAutomationPeer class.
            ItemsControlAutomationPeer();
            ~ItemsControlAutomationPeer() override;

            IFACEMETHOD(GetPatternCore)(_In_ xaml_automation_peers::PatternInterface patternInterface, _Outptr_ IInspectable** returnValue);
            IFACEMETHOD(GetChildrenCore)(_Outptr_ wfc::IVector<xaml_automation_peers::AutomationPeer*>** returnValue);

            _Check_return_ HRESULT CreateItemAutomationPeerImpl(_In_ IInspectable* item, _Outptr_ xaml_automation_peers::IItemAutomationPeer** returnValue);
            virtual _Check_return_ HRESULT OnCreateItemAutomationPeerImpl(
                _In_ IInspectable* item,
                _Outptr_ xaml_automation_peers::IItemAutomationPeer** returnValue);

            _Check_return_ HRESULT OnCreateItemAutomationPeerProtected(
                _In_ IInspectable* pItem,
                _Outptr_ xaml_automation_peers::IItemAutomationPeer** ppReturnValue) override;

            virtual _Check_return_ HRESULT OnCollectionChanged(
                _In_ wfc::IObservableVector<IInspectable*>* pSender,
                _In_ wfc::IVectorChangedEventArgs* e);

            _Check_return_ HRESULT GetItemsControlChildrenChildren(_In_ TrackerCollection<xaml_automation_peers::AutomationPeer*>* pAPChildren) noexcept;

            // IItemContainerProvider
            _Check_return_ HRESULT FindItemByPropertyImpl(_In_opt_ xaml_automation::Provider::IIRawElementProviderSimple* pStartAfterAsRaw, _In_opt_ xaml_automation::IAutomationProperty* pProperty, _In_opt_ IInspectable* pValue, _Outptr_ xaml_automation::Provider::IIRawElementProviderSimple** returnValue) noexcept;

            _Check_return_ HRESULT RemoveItemAutomationPeerFromStorage(_In_opt_ ItemAutomationPeer* pItemPeer, bool forceRemoveItemPeer = false);

            _Check_return_ HRESULT GetItemPeerFromItemContainerCache(
                _In_ IInspectable* pItem,
                _Outptr_ xaml_automation_peers::IItemAutomationPeer** ppItemPeer,
                BOOLEAN &bFoundInCache);

            _Check_return_ HRESULT GetItemPeerFromChildrenCache(
                _In_ IInspectable* pItem,
                _Outptr_ xaml_automation_peers::IItemAutomationPeer** ppItemPeer);

            _Check_return_ HRESULT GetContainerPeerForRealizedContainer(
                _In_ ItemAutomationPeer* pItemPeer,
                _In_ xaml::IDependencyObject* pRealizedContainer,
                _Outptr_result_maybenull_ xaml_automation_peers::IAutomationPeer** ppContainerPeer);

            _Check_return_ HRESULT GetPositionInSetHelper(_In_ xaml::IUIElement* pItemContainer, _Out_ INT* returnValue);
            _Check_return_ HRESULT GetSizeOfSetHelper(_In_ xaml::IUIElement* pItemContainer, _Out_ INT* returnValue);


            _Check_return_ HRESULT ReleaseItemPeerStorage(_In_ wfc::IVector<xaml_automation_peers::ItemAutomationPeer*>* pItemPeerStorage);
            _Check_return_ HRESULT AddItemAutomationPeerToItemPeerStorage(_In_ ItemAutomationPeer* pItemPeer);
            _Check_return_ HRESULT GenerateEventsSourceForContainerItemPeer(_In_ xaml_automation_peers::IFrameworkElementAutomationPeer* pItemContainerAP);

            static _Check_return_ HRESULT GenerateAutomationPeerEventsSourceStatic(_In_ xaml_automation_peers::IFrameworkElementAutomationPeer* pItemContainerAP, _In_ xaml_automation_peers::IAutomationPeer* pAPParent);

        private:
            _Check_return_ HRESULT GetItemsControlChildrenChildrenHelper(_In_ xaml_controls::IItemsControl* pOwner,
                _In_ wfc::IVector<xaml::UIElement*>* pItemsFromItemsHostPanel,
                _In_ UINT nCount,
                _In_ wfc::IVector<xaml_automation_peers::ItemAutomationPeer*>* pNewChildrenCollection,
                _Inout_ PeerIdentitySet& peerIdentities,
                _Inout_ ItemPeerLookup& itemPeerLookup);

            _Check_return_ HRESULT GetModernItemsControlChildrenChildrenHelper(
                _In_ TrackerCollection<xaml_automation_peers::ItemAutomationPeer*>* pNewChildrenCollection,
                _Inout_ PeerIdentitySet& peerIdentities,
                _Inout_ ItemPeerLookup& itemPeerLookup);

            void ClearCacheCollectionUnsafe(_In_ TrackerCollection<xaml_automation_peers::ItemAutomationPeer*>* unsafeTrackerCollection);

            TrackerPtr<TrackerCollection<xaml_automation_peers::ItemAutomationPeer*>> m_tpItemPeerStorage;
            TrackerPtr<TrackerCollection<xaml_automation_peers::ItemAutomationPeer*>> m_tpItemPeerStorageForPattern;

            INT m_lastIndex;
    };
}
