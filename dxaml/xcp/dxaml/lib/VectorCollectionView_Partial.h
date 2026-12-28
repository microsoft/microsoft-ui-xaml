// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

//  Abstract:
//      A collection view implementation over an IVector<IInspectable *>

#pragma once

#include "VectorCollectionView.g.h"
#include "microsoft.ui.xaml.collectionviewnodebatch-private.h"

namespace DirectUI
{
    class CollectionViewSource;
    class GroupDescription;
    class HierarchyDescription;
    class VectorCollectionView;
    namespace ShapingEngine
    {
        class HierarchyStore;
        class HierarchySource;
        struct HierarchyOutput;
    }
    struct ShapingSortState;

    // PropertyGroupDescription.NamesMatch and GroupNameFromItem, as the view evaluates them.
    _Check_return_ HRESULT ShapingNamesMatch(xaml_data::CollectionViewStringComparison comparison, _In_opt_ IInspectable* pGroupName, _In_opt_ IInspectable* pItemName, _Out_ bool* pMatch);
    _Check_return_ HRESULT ShapingGroupNameFromProperty(
        _In_opt_ HSTRING propertyName,
        _In_opt_ xaml_data::IValueConverter* pConverter,
        _In_opt_ IInspectable* pItem,
        INT level,
        _In_opt_ HSTRING culture,
        _Outptr_result_maybenull_ IInspectable** ppName);

    // A view a CollectionViewSource creates over a vector owns the shaping engine (WPF: ListCollectionView). It lives
    // here because a dedicated class would be a new DependencyObject type.
    PARTIAL_CLASS(VectorCollectionView),
        public xaml_data::ICollectionViewShaping,
        public xaml_data::ICollectionViewLiveShaping,
        public xaml_data::ICollectionViewHierarchy,
        public ICollectionViewHierarchySource
    {
        friend class ShapingEngine::HierarchySource;
    protected:

        VectorCollectionView();
        ~VectorCollectionView() override;

        HRESULT QueryInterfaceImpl(_In_ REFIID iid, _Outptr_ void** ppObject) override;

    public:

        // ICollectionViewShaping
        IFACEMETHOD(get_SortDescriptions)(_Outptr_ wfc::IObservableVector<xaml_data::SortDescription*>** ppValue) override;
        IFACEMETHOD(get_GroupDescriptions)(_Outptr_ wfc::IObservableVector<xaml_data::GroupDescription*>** ppValue) override;
        IFACEMETHOD(get_Filter)(_Outptr_result_maybenull_ xaml_data::ICollectionViewFilter** ppValue) override;
        IFACEMETHOD(put_Filter)(_In_opt_ xaml_data::ICollectionViewFilter* pValue) override;
        IFACEMETHOD(Refresh)() override;
        IFACEMETHOD(DeferRefresh)(_Outptr_ wf::IClosable** ppReturnValue) override;
        IFACEMETHOD(get_CustomSort)(_Outptr_result_maybenull_ xaml_data::ICollectionViewComparer** ppValue) override;
        IFACEMETHOD(put_CustomSort)(_In_opt_ xaml_data::ICollectionViewComparer* pValue) override;
        IFACEMETHOD(get_SourceCollection)(_Outptr_result_maybenull_ IInspectable** ppValue) override;
        IFACEMETHOD(get_Culture)(_Out_ HSTRING* pValue) override;
        IFACEMETHOD(put_Culture)(_In_opt_ HSTRING value) override;
        IFACEMETHOD(get_CanSort)(_Out_ BOOLEAN* pValue) override;
        IFACEMETHOD(get_CanFilter)(_Out_ BOOLEAN* pValue) override;
        IFACEMETHOD(get_CanGroup)(_Out_ BOOLEAN* pValue) override;

        // ICollectionViewLiveShaping
        IFACEMETHOD(get_CanChangeLiveSorting)(_Out_ BOOLEAN* pValue) override;
        IFACEMETHOD(get_CanChangeLiveFiltering)(_Out_ BOOLEAN* pValue) override;
        IFACEMETHOD(get_CanChangeLiveGrouping)(_Out_ BOOLEAN* pValue) override;
        IFACEMETHOD(get_IsLiveSorting)(_Outptr_result_maybenull_ wf::IReference<bool>** ppValue) override;
        IFACEMETHOD(put_IsLiveSorting)(_In_opt_ wf::IReference<bool>* pValue) override;
        IFACEMETHOD(get_IsLiveFiltering)(_Outptr_result_maybenull_ wf::IReference<bool>** ppValue) override;
        IFACEMETHOD(put_IsLiveFiltering)(_In_opt_ wf::IReference<bool>* pValue) override;
        IFACEMETHOD(get_IsLiveGrouping)(_Outptr_result_maybenull_ wf::IReference<bool>** ppValue) override;
        IFACEMETHOD(put_IsLiveGrouping)(_In_opt_ wf::IReference<bool>* pValue) override;
        IFACEMETHOD(get_LiveSortingProperties)(_Outptr_ wfc::IObservableVector<HSTRING>** ppValue) override;
        IFACEMETHOD(get_LiveFilteringProperties)(_Outptr_ wfc::IObservableVector<HSTRING>** ppValue) override;
        IFACEMETHOD(get_LiveGroupingProperties)(_Outptr_ wfc::IObservableVector<HSTRING>** ppValue) override;

        // ICollectionViewHierarchy (VectorCollectionView_Hierarchy.cpp)
        IFACEMETHOD(get_HierarchyDescription)(_Outptr_result_maybenull_ xaml_data::IHierarchyDescription** ppValue) override;
        IFACEMETHOD(put_HierarchyDescription)(_In_opt_ xaml_data::IHierarchyDescription* pValue) override;
        IFACEMETHOD(get_CanBuildHierarchy)(_Out_ BOOLEAN* pValue) override;
        IFACEMETHOD(get_CollectionNodes)(_Outptr_result_maybenull_ wfc::IObservableVector<IInspectable*>** ppValue) override;
        IFACEMETHOD(NodeFromItem)(_In_opt_ IInspectable* pItem, _Outptr_result_maybenull_ xaml_data::ICollectionViewNode** ppNode) override;
        IFACEMETHOD(ContainsItem)(_In_opt_ IInspectable* pItem, _Out_ BOOLEAN* pContains) override;

        // Sets the description without recomputing (ApplyPropertiesToView applies the rules after).
        _Check_return_ HRESULT SetHierarchyDescription(_In_opt_ xaml_data::IHierarchyDescription* pValue);
        _Check_return_ HRESULT OnHierarchyDescriptionChanged(_In_ HierarchyDescription* pDescription);
        // A hierarchy description is set and the experimental feature is on; with the feature off it is ignored.
        bool HasHierarchyDescription() const;
        static bool IsHierarchyEnabled();
        // Grouping and a hierarchy exclude each other; checked before either rule is added.
        static _Check_return_ HRESULT CheckHierarchyWithoutGrouping(UINT groupCount);

        // A property list is copied only when its feature is requested.
        _Check_return_ HRESULT ApplyLiveShaping(
            bool isLiveSorting,
            bool isLiveFiltering,
            bool isLiveGrouping,
            _In_opt_ wfc::IObservableVector<HSTRING>* pSortingProperties,
            _In_opt_ wfc::IObservableVector<HSTRING>* pFilteringProperties,
            _In_opt_ wfc::IObservableVector<HSTRING>* pGroupingProperties);

        _Check_return_ HRESULT get_CollectionGroupsImpl(_Out_ wfc::IObservableVector<IInspectable *> **value) override;

        // Gives the view descriptor collections of its own; the CollectionViewSource that publishes it as View copies its
        // rules into them.
        _Check_return_ HRESULT EnableShaping();

        // The view presents its own output list.
        bool IsShaped() const
        {
            return !!m_tpInternalList;
        }

        // No sort, filter or grouping, and up to date: index-based writes go to the source, so it can be reordered.
        // Otherwise a shaped view's writes fail.
        bool PresentsSourceOrder();

        // PresentsSourceOrder is false while this is true.
        bool IsChanging() const
        {
            return m_deferRefreshLevel > 0 || m_shapeBusyDepth > 0 || m_isRefreshPending || m_isRecomputePending;
        }
        // Chosen once per move so RemoveAt and InsertAt reach the same collection; null when the view sorts, filters or
        // groups.
        wfc::IVector<IInspectable*>* GetReorderTarget()
        {
            return !IsShaped() ? m_tpSource.Get() : (PresentsSourceOrder() ? m_tpSourceList.Get() : nullptr);
        }

    private:
        wfc::IVector<IInspectable*>* GetWriteTarget()
        {
            return (IsShaped() && PresentsSourceOrder()) ? m_tpSourceList.Get() : m_tpSource.Get();
        }

    public:

        void SetSourceCollection(_In_opt_ IInspectable* pSource);

        // A Culture is a BCP-47 language tag; empty means the user's locale.
        static _Check_return_ HRESULT ValidateCulture(_In_opt_ HSTRING value);

        _Check_return_ HRESULT OnSortDescriptionsChanged();
        _Check_return_ HRESULT OnShapingRulesChanged();
        _Check_return_ HRESULT EndDeferRefresh();

        // Its SortDescriptions, CustomSort, GroupNames or a PropertyGroupDescription property changed.
        _Check_return_ HRESULT OnGroupDescriptionChanged(_In_ GroupDescription* pDescription);

        // IVector<IInspectable *>
        IFACEMETHOD(GetAt)(unsigned index, _Out_  IInspectable **item) override;

        IFACEMETHOD(get_Size)(_Out_ unsigned *size) override;

        IFACEMETHOD(GetView)(_Outptr_result_maybenull_ wfc::IVectorView<IInspectable *>** view) override;

        IFACEMETHOD(IndexOf)(_In_opt_ IInspectable * value, _Out_ unsigned *index, _Out_ BOOLEAN *found) override;

        IFACEMETHOD(SetAt)(unsigned index, _In_opt_ IInspectable *item) override;

        IFACEMETHOD(InsertAt)(unsigned index, _In_ IInspectable *item) override;

        IFACEMETHOD(RemoveAt)(unsigned index) override;

        IFACEMETHOD(Append)(_In_opt_ IInspectable * item) override;

        IFACEMETHOD(RemoveAtEnd)() override;

        IFACEMETHOD(Clear)() override;

        // IIterable<IInspectable *>
        IFACEMETHOD(First)(_Outptr_ wfc::IIterator<IInspectable *> **value) override;

        // ISupportIncrementalLoading portion of ICollectionView
        _Check_return_ HRESULT get_HasMoreItemsImpl(_Out_ BOOLEAN *value) override;
        _Check_return_ HRESULT LoadMoreItemsAsyncImpl(
            _In_ UINT32 count,
            _Outptr_ wf::IAsyncOperation<xaml_data::LoadMoreItemsResult> **operation) override;

    public:

        // Internal only factory method to create a list collection view
        static _Check_return_ HRESULT CreateInstance(
            _In_ wfc::IVector<IInspectable *> *pSource,
            _Outptr_ xaml_data::ICollectionView  **instance);

        // Announced as a Reset, after PropertyChanged("CollectionGroups") when grouping starts or stops.
        _Check_return_ HRESULT RetargetSource(_In_ wfc::IVector<IInspectable *> *pSource, bool isGroupingChanged = false);

    private:
        // ShapingEngine::ContainRaiseFailure, for the files that do not include the engine's internals.
        static _Check_return_ HRESULT ContainShapingRaiseFailure(HRESULT hr);

    protected:

        _Check_return_ HRESULT SetSource(_In_ wfc::IVector<IInspectable *> *pSource);

    private:

        _Check_return_ HRESULT OnSourceVectorChanged(
            _In_ wfc::IObservableVector<IInspectable *> *pSender,
            _In_ IInspectable *pArgs);

        _Check_return_ HRESULT HasShapingRules(_Out_ bool* pHasRules);
        // OnShapingRulesChanged without starting incremental loading over.
        _Check_return_ HRESULT ApplyShapingRules();
        _Check_return_ HRESULT StartShaping(bool isGrouping);
        _Check_return_ HRESULT RefreshOverride(bool isSkippedWhenUnchanged = false);
        _Check_return_ HRESULT RefreshOrDefer(bool isSkippedWhenUnchanged = false);
        void ReleaseParkedItems();
        // Runs a recompute deferred while app code ran or the view raised its changes.
        _Check_return_ HRESULT RunPendingRecompute();
        _Check_return_ HRESULT ProcessCollectionChanged(_In_ wfc::IVectorChangedEventArgs* pArgs);
        _Check_return_ HRESULT ProcessShapingCollectionChanged(_In_ wfc::IVectorChangedEventArgs* pArgs, _Inout_opt_ HRESULT* pNotificationFailure = nullptr);
        _Check_return_ HRESULT ProcessCollectionChangedWithAdjustedIndex(wfc::CollectionChange change, UINT index, _Out_ bool* pIsApplied);
        _Check_return_ HRESULT ProcessGroupedCollectionChanged(wfc::CollectionChange change, UINT index, _Out_ bool* pIsApplied);
        _Check_return_ HRESULT CheckGroupOrderAfterChange(_Inout_ bool* pIsApplied);
        static _Check_return_ HRESULT PassesFilter(_In_opt_ xaml_data::ICollectionViewFilter* pFilter, _In_opt_ IInspectable* pItem, _Out_ bool* pIsAccepted);
        _Check_return_ HRESULT CreateShapingDescriptions(
            _Outptr_ wfc::IVector<xaml_data::SortDescription*>** ppSortDescriptions,
            _Outptr_ wfc::IVector<xaml_data::GroupDescription*>** ppGroupDescriptions);
        void DetachSourceList();
        void ReleaseShapingState();

        // Live shaping.
        struct LiveShapingState;
        struct LiveShapingItem;
        class LivePropertyObserver;
        _Check_return_ HRESULT SetIsLive(bool* pIsLive, _In_opt_ wf::IReference<bool>* pValue);
        _Check_return_ HRESULT EnsureLiveShapingProperties();
        _Check_return_ HRESULT OnLiveShapingChanged();
        // isBeforeEvaluation: called before a recompute reads the items, so a change app code makes to an item it read
        // marks the item; observers that can be kept are kept, and the marks are acknowledged after the recompute.
        // isSourceReread: that recompute reads the source again (Refresh), so the kept observers are checked first.
        _Check_return_ HRESULT RebuildLiveShapingItems(UINT64 evaluatedChangeSerial = static_cast<UINT64>(-1), bool isBeforeEvaluation = false, bool isSourceReread = false);
        _Check_return_ HRESULT CreateLiveShapingItem(_In_ const LiveShapingState& state, UINT sourceIndex, _Out_ std::unique_ptr<LiveShapingItem>* pItem);
        _Check_return_ HRESULT UpdateLiveShapingItems(wfc::CollectionChange change, UINT index);
        static void DisconnectLiveShapingItems(_In_ LiveShapingState& state);
        void ClearLiveShapingItems();
        _Check_return_ HRESULT OnLivePropertyChanged(_In_ LivePropertyObserver* pObserver);
        _Check_return_ HRESULT OnLiveShapingRestoreCallback();
        _Check_return_ HRESULT RestoreLiveShaping();
        bool IsLiveShaping() const;

        // Hierarchy (VectorCollectionView_Hierarchy.cpp).
        _Check_return_ HRESULT RefreshHierarchy();
        _Check_return_ HRESULT OnHierarchySourceChanged(_In_opt_ wfc::IVectorChangedEventArgs* args = nullptr);
        _Check_return_ HRESULT ProcessHierarchySourceChange(wfc::CollectionChange change, UINT index, _Inout_opt_ HRESULT* pNotificationFailure = nullptr);
        wfc::IVector<IInspectable*>* ShapingSource() const;
        _Check_return_ HRESULT LeaveHierarchy();
        _Check_return_ HRESULT EnsureNodeList();
        _Check_return_ HRESULT AllocateHierarchyNode(_In_ ShapingEngine::HierarchyStore& store, _In_opt_ xaml_data::ICollectionViewFilter* pFilter, _In_opt_ IInspectable* pItem, UINT sourceIndex, _Out_ UINT* pId);
        _Check_return_ HRESULT ProcessHierarchyCollectionChanged(wfc::CollectionChange change, UINT index, _Out_ bool* pIsApplied);
        _Check_return_ HRESULT RestoreHierarchyItem(UINT sourceIndex, bool isFiltering, bool isResorting, _In_opt_ IInspectable* pItem, const std::function<bool(UINT)>& isSkipped, _Out_ bool* pIsApplied);
        ShapingEngine::HierarchyOutput GetHierarchyOutput() const;
        void WalkHierarchy(EReferenceTrackerWalkType walkType);
        _Check_return_ HRESULT RaiseCapabilityChanges();
        _Check_return_ HRESULT CanBuildHierarchyNow(_Out_ bool* pValue);
        void ReleaseHierarchy();
        bool HasSortDirtyLiveItems() const;
        bool IsSortDirtyAfterSourceChange(wfc::CollectionChange change, UINT index, UINT sourceIndex) const;
        _Check_return_ HRESULT OnIsLiveChanged(UINT turnedOn, UINT turnedOff);

    protected:
        // Walks the live shaping listeners, which hold the source items.
        void OnReferenceTrackerWalk(INT walkType) override;

        _Check_return_ HRESULT AdjustCurrencyForChange(_In_ wfc::IVectorChangedEventArgs* pArgs, bool isRaised, _Inout_ bool* pIsRaisePending, _Out_ bool* pIsHandled) override;

    private:
        // A recompute raises its changes between BeginRefreshCurrency and EndRefreshCurrency, a live restore between
        // BeginLiveCurrency and EndLiveCurrency.
        struct CurrencyScope
        {
            CurrencyScope() = default;
            ~CurrencyScope()
            {
                LeaveCurrencyScope(this);
            }
            CurrencyScope(const CurrencyScope&) = delete;
            CurrencyScope& operator=(const CurrencyScope&) = delete;

            bool isLive = false;
            // The currency when the scope began.
            ctl::ComPtr<IInspectable> spItem;
            INT position = -1;
            BOOLEAN wasBeforeFirst = FALSE;
            BOOLEAN wasAfterLast = FALSE;
            // Recompute: the non-cancelable CurrentChanging was raised; a Reset placed the currency here.
            bool isChangingRaised = false;
            bool isPlaced = false;
            INT placedPosition = -1;
            bool isPlacedAfterLast = false;
            ctl::ComPtr<IInspectable> spPlacedItem;
            // Live restore: the current item was removed at detachedPosition and may be inserted back; if elsewhere,
            // CurrentPosition is raised after that insertion.
            bool isDetached = false;
            INT detachedPosition = -1;
            bool isMoveRaisePending = false;
            // A recompute inside the live restore placed the currency.
            bool isResolved = false;

            CurrencyScope* pPrevious = nullptr;
            CurrencyScope** ppSlot = nullptr;
        };
        _Check_return_ HRESULT BeginRefreshCurrency(_Inout_ CurrencyScope* pScope, bool isChangingRaisedFirst);
        _Check_return_ HRESULT EndRefreshCurrency(_Inout_ CurrencyScope* pScope);
        _Check_return_ HRESULT BeginLiveCurrency(_Inout_ CurrencyScope* pScope);
        _Check_return_ HRESULT EndLiveCurrency(_Inout_ CurrencyScope* pScope);
        void EnterCurrencyScope(_Inout_ CurrencyScope* pScope);
        static void LeaveCurrencyScope(_Inout_ CurrencyScope* pScope);
        _Check_return_ HRESULT PlaceCurrencyAfterRefresh(_Inout_ CurrencyScope* pScope);
        // CollectionView::SetCurrentIndexAt for a change the view makes: the position and item are set before any
        // notification, and a handler that fails does not stop the others.
        _Check_return_ HRESULT MoveCurrencyAndRaise(INT newIndex);

    private:

        // The source itself, or once shaping starts the InternalList (flat) or a GroupedDataCollectionView over it.
        TrackerPtr<wfc::IVector<IInspectable *>> m_tpSource;
        TrackerPtr<xaml_data::ISupportIncrementalLoading> m_tpSupportIncrementalLoading;
        ctl::EventPtr<VectorChangedEventCallback> m_epVectorChangedHandler;

        bool m_isShapingEnabled = false;

        TrackerPtr<wfc::IVector<xaml_data::SortDescription*>> m_tpSortDescriptions;
        TrackerPtr<wfc::IVector<xaml_data::GroupDescription*>> m_tpGroupDescriptions;
        TrackerPtr<xaml_data::ICollectionViewFilter> m_tpFilter;
        TrackerPtr<xaml_data::ICollectionViewComparer> m_tpCustomSort;
        wrl_wrappers::HString m_culture;
        TrackerPtr<IInspectable> m_tpSourceCollection;
        bool m_isApplyingCustomSort = false;

        // The collection the view shapes; followed only while shaping (non-null m_tpInternalList).
        TrackerPtr<wfc::IVector<IInspectable *>> m_tpSourceList;
        TrackerPtr<wfc::IObservableVector<IInspectable *>> m_tpSourceListObservable;
        ctl::EventPtr<VectorChangedEventCallback> m_epSourceListChangedHandler;
        TrackerPtr<wfc::IVector<IInspectable *>> m_tpInternalList;
        // Created once each, so CollectionGroups is one object for the view's lifetime.
        TrackerPtr<wfc::IVector<IInspectable *>> m_tpFlatList;
        TrackerPtr<wfc::IVector<IInspectable *>> m_tpGroupList;
        TrackerPtr<xaml_data::ICollectionView> m_tpGroupedPresentation;
        // Its top-level groups are the InternalList.
        ctl::ComPtr<xaml_data::ICollectionViewGroup> m_spGroupRoot;
        bool m_isGrouping = false;

        // Nonzero while the engine runs app code or raises its changes. A recompute requested meanwhile sets
        // m_isRecomputePending and runs once the work unwinds, rather than being dropped.
        UINT m_shapeBusyDepth = 0;
        bool m_isRecomputePending = false;
        bool m_isRunningPendingRecompute = false;

        // Per output item (flat output), for incremental updates. Invalid after a change that was not applied.
        std::vector<UINT> m_sourceIndices;
        // Per source index, the slot keeping an item a filter hides; valid while m_parkedChangeCount and
        // m_parkedVersion match.
        std::vector<UINT> m_parkedSlots;
        UINT m_parkedChangeCount = 0;
        UINT m_parkedVersion = 0;
        // Set by Refresh(): the next recompute reads every item from the source, not from the output.
        bool m_isSourceRereadRequested = false;
        // The sort the output was computed with and its items' decoded keys, kept for the incremental paths.
        std::shared_ptr<ShapingSortState> m_spSortState;
        bool m_areSourceIndicesValid = false;
        UINT m_sourceListSize = 0;
        UINT m_sourceListChangeCount = 0;

        // A change made while any is open recomputes once, when the last closes.
        UINT m_deferRefreshLevel = 0;
        bool m_isRefreshPending = false;

        // While a recompute or live restore runs, it places the currency instead of CollectionView.
        CurrencyScope* m_pCurrencyScope = nullptr;

        // The state (observers per source item, dirty items) exists while any live feature is on.
        bool m_isLiveSorting = false;
        bool m_isLiveFiltering = false;
        bool m_isLiveGrouping = false;
        ctl::ComPtr<wfc::IObservableVector<HSTRING>> m_spLiveSortingProperties;
        ctl::ComPtr<wfc::IObservableVector<HSTRING>> m_spLiveFilteringProperties;
        ctl::ComPtr<wfc::IObservableVector<HSTRING>> m_spLiveGroupingProperties;
        std::shared_ptr<LiveShapingState> m_spLiveShaping;
        // Counts the live property changes, so a recompute keeps the changes made after it read the items.
        UINT64 m_liveChangeSerial = 0;
        bool m_isApplyingLiveShaping = false;

        // ICollectionViewHierarchy. While hierarchical the flat output is the tree in pre-order and m_sourceIndices is
        // unused; CollectionNodes is one list object for the view's lifetime, bound to each tree the view builds.
        TrackerPtr<xaml_data::IHierarchyDescription> m_tpHierarchyDescription;
        std::shared_ptr<ShapingEngine::HierarchyStore> m_spHierarchy;
        std::shared_ptr<ShapingEngine::HierarchySource> m_spHierarchySource;
        TrackerPtr<wfc::IVector<IInspectable*>> m_tpNodeList;
        bool m_isHierarchical = false;
        // CanGroup / CanBuildHierarchy as last announced (PropertyChanged when a rule change flips them; CanBuildHierarchy
        // only once it was read).
        bool m_lastCanGroup = true;
        bool m_lastCanBuildHierarchy = true;
        bool m_isCanBuildHierarchyRead = false;
    };
}
