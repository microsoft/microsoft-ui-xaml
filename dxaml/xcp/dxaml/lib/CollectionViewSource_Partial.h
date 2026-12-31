// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "CollectionViewSource.g.h"

namespace DirectUI
{
    class VectorCollectionView;

    typedef CFrameworkEventSource<
        ICVSViewChangedEventSource,
        ICVSViewChangedHandler,
        IInspectable,
        IInspectable> CVSViewChangedEventSource;

    MIDL_INTERFACE("6f1a3e52-9c0b-4d7e-8a41-2b5f0c9d7e13")
    IFilterEventSource : public IUnknown
    {
    };

    typedef CFrameworkEventSource<
        IFilterEventSource,
        xaml_data::IFilterEventHandler,
        IInspectable,
        xaml_data::IFilterEventArgs> FilterEventSource;

    PARTIAL_CLASS(CollectionViewSource)
    {

    protected:

        CollectionViewSource();
        ~CollectionViewSource() override;

        // Handle the custom property changed event and call the
        // OnPropertyChanged methods.
        _Check_return_ HRESULT OnPropertyChanged2(_In_ const PropertyChangedParams& args) override;

    public:

        _Check_return_ HRESULT GetValue(_In_ const CDependencyProperty* pProperty, _Out_ IInspectable** ppValue) override;
        _Check_return_ HRESULT GetDefaultValue2(_In_ const CDependencyProperty* pDP, _Out_ CValue* pValue) override;
        _Check_return_ HRESULT GetCVSViewChangedSource(_Outptr_ ICVSViewChangedEventSource **ppSource);

        _Check_return_ HRESULT get_SortDescriptionsImpl(_Outptr_ wfc::IObservableVector<xaml_data::SortDescription*>** ppValue);
        _Check_return_ HRESULT get_GroupDescriptionsImpl(_Outptr_ wfc::IObservableVector<xaml_data::GroupDescription*>** ppValue);
        _Check_return_ HRESULT RefreshImpl();
        _Check_return_ HRESULT DeferRefreshImpl(_Outptr_ wf::IClosable** ppReturnValue);
        _Check_return_ HRESULT get_CustomSortImpl(_Outptr_result_maybenull_ xaml_data::ICollectionViewComparer** ppValue);
        _Check_return_ HRESULT put_CustomSortImpl(_In_opt_ xaml_data::ICollectionViewComparer* pValue);
        _Check_return_ HRESULT get_CultureImpl(_Out_ HSTRING* pValue);
        _Check_return_ HRESULT put_CultureImpl(_In_opt_ HSTRING value);

        // Applied to View's ICollectionViewLiveShaping with IsLive*Requested.
        _Check_return_ HRESULT get_LiveSortingPropertiesImpl(_Outptr_ wfc::IObservableVector<HSTRING>** ppValue);
        _Check_return_ HRESULT get_LiveFilteringPropertiesImpl(_Outptr_ wfc::IObservableVector<HSTRING>** ppValue);
        _Check_return_ HRESULT get_LiveGroupingPropertiesImpl(_Outptr_ wfc::IObservableVector<HSTRING>** ppValue);

        // While the Filter event has handlers, View's Filter is a delegate that raises them (EnsureFilterWrapper).
        _Check_return_ HRESULT AddFilterEventHandler(_In_ xaml_data::IFilterEventHandler* pHandler, _Out_ EventRegistrationToken* pToken);
        _Check_return_ HRESULT RemoveFilterEventHandler(EventRegistrationToken token);
        bool HasFilterEventHandlers() const;

        // Null when there are no handlers.
        IFilterEventSource* GetFilterEventsIfHandled() const;
        static _Check_return_ HRESULT RaiseFilterEvent(_In_ IFilterEventSource* pEvents, _In_opt_ IInspectable* pSender, _In_opt_ IInspectable* pItem, _Out_ bool* pIsAccepted);

        _Check_return_ HRESULT OnShapingDescriptionsChanged();
        _Check_return_ HRESULT OnSortDescriptionsChanged();
        _Check_return_ HRESULT EndDeferRefresh();

    private:

        _Check_return_ HRESULT OnSourceChanged(_In_ IInspectable *pOldSource, _In_ IInspectable *pNewSource);
        _Check_return_ HRESULT OnIsSourceGroupedChanged();
        _Check_return_ HRESULT OnItemsPathChanged();
        _Check_return_ HRESULT EnsureView(_In_ IInspectable *pNewSource);

        static bool IsSourceValid(_In_ IInspectable *pSource);

        // Implemented in CollectionViewSource_Shaping.cpp.
        _Check_return_ HRESULT HasShapingRules(_Out_ bool* pHasRules);
        _Check_return_ HRESULT IsShapeableSource(_In_ IInspectable *pSource, _Out_ bool *pIsShapeable);
        _Check_return_ HRESULT IsShapingRequested(_In_ IInspectable *pSource, _Out_ bool *pIsRequested);
        _Check_return_ HRESULT CheckShapingSupported(_In_ IInspectable *pSource);
        _Check_return_ HRESULT OnFilterEventHandlersChanged();
        _Check_return_ HRESULT EnsureShapingDescriptions();

        // Framework: a VectorCollectionView this created. App: an ICollectionViewFactory's view that implements
        // ICollectionViewShaping, reached only through its public interfaces.
        enum class ShapingTargetKind { None, Framework, App };

        _Check_return_ HRESULT ApplyPropertiesToView(_In_ xaml_data::ICollectionView* pView, ShapingTargetKind kind);
        _Check_return_ HRESULT DetachShapingView();
        _Check_return_ HRESULT OnRulesChanged(UINT rules);
        _Check_return_ HRESULT ForwardRulesToView();
        _Check_return_ HRESULT FlushPendingRules(bool isNewView = false, _Out_opt_ bool* pIsRecomputed = nullptr);
        _Check_return_ HRESULT CopyRulesToView(_In_ xaml_data::ICollectionView* pView, ShapingTargetKind kind, _Out_ bool* pIsRuleWritten);
        _Check_return_ HRESULT CanChangeAnyLiveShaping(_In_ xaml_data::ICollectionView* pView, _Out_ bool* pCanChange);
        _Check_return_ HRESULT AttachLiveShapingView(_In_ xaml_data::ICollectionView* pView);
        _Check_return_ HRESULT FlushPendingLiveShaping(bool isNewView = false);
        _Check_return_ HRESULT CopyLiveShapingToAppView(_In_ xaml_data::ICollectionView* pView);
        _Check_return_ HRESULT UpdateLiveShapingMirrorProperties(_In_opt_ xaml_data::ICollectionView* pView);
        _Check_return_ HRESULT EnsureFilterWrapper();
        _Check_return_ HRESULT EnsureLiveShapingProperties();
        _Check_return_ HRESULT ApplyLiveShapingToView();
        _Check_return_ HRESULT OnCultureChanged(_In_ const PropertyChangedParams& args);
        _Check_return_ HRESULT GetLiveShapingRequests(_Out_ bool* pIsLiveSorting, _Out_ bool* pIsLiveFiltering, _Out_ bool* pIsLiveGrouping);

    protected:

        void OnReferenceTrackerWalk(INT walkType ) final;

    private:

        CVSViewChangedEventSource *m_pCVSViewChangedEventSource;

        // Kinds of rule change (OnRulesChanged). Any of them copies every rule into View.
        static constexpr UINT c_sortRules = 0x1; // SortDescriptions and CustomSort
        static constexpr UINT c_groupRules = 0x2;
        static constexpr UINT c_filterRules = 0x4; // the Filter event
        static constexpr UINT c_cultureRules = 0x8;
        static constexpr UINT c_liveRules = 0x10;

        // Copied into each shaping view, and into View when they change.
        TrackerPtr<wfc::IVector<xaml_data::SortDescription*>> m_tpSortDescriptions;
        TrackerPtr<wfc::IVector<xaml_data::GroupDescription*>> m_tpGroupDescriptions;
        TrackerPtr<xaml_data::ICollectionViewComparer> m_tpCustomSort;
        // So clearing CustomSort here clears only the one this copied into View.
        TrackerPtr<xaml_data::ICollectionViewComparer> m_tpForwardedCustomSort;
        // So an empty Culture is copied only into a view that still has the one from here.
        wrl_wrappers::HString m_forwardedCulture;
        bool m_isApplyingCustomSort = false;
        bool m_isRestoringCulture = false;
        // A rule changed while deferred or while a copy ran, or a copy failed.
        bool m_isCopyPending = false;
        // The Filter event's handlers changed since they were last copied, so View filters again.
        bool m_isFilterStale = false;
        bool m_isApplyingToView = false;

        ctl::ComPtr<FilterEventSource> m_spFilterEventSource;
        // View's Filter while the Filter event has handlers. It refers to this weakly and reads the handlers on each
        // call, so a replaced view that keeps it filters with the current handlers while this lives.
        ctl::ComPtr<xaml_data::ICollectionViewFilter> m_spFilterWrapper;

        // View, when it can be shaped.
        TrackerPtr<xaml_data::ICollectionView> m_tpShapingView;
        // View, when it implements ICollectionViewLiveShaping without ICollectionViewShaping.
        TrackerPtr<xaml_data::ICollectionView> m_tpLiveShapingView;
        ShapingTargetKind m_shapingTargetKind = ShapingTargetKind::None;
        // So an EnsureView superseded by a re-entrant one publishes nothing.
        UINT m_viewGeneration = 0;
        // So a mirror-property update superseded by a nested update or reset stops writing.
        UINT m_liveShapingMirrorGeneration = 0;
        // The last EnsureView failed for a factory source before publishing its view; View is unchanged.
        bool m_isFactoryViewPending = false;

        // While any deferral is open, the shaping view holds one of its own (m_spViewDeferral), and View is not
        // replaced: m_isViewPending creates the new one when the last closes.
        UINT m_deferRefreshLevel = 0;
        bool m_isRefreshPending = false;
        bool m_isViewPending = false;
        bool m_isLiveShapingPending = false;
        bool m_isApplyingLiveShaping = false;
        bool m_hasLiveShapingMirrorValues = false;
        Microsoft::WRL::ComPtr<wf::IClosable> m_spViewDeferral;

        // Copied to each view.
        ctl::ComPtr<wfc::IObservableVector<HSTRING>> m_spLiveSortingProperties;
        ctl::ComPtr<wfc::IObservableVector<HSTRING>> m_spLiveFilteringProperties;
        ctl::ComPtr<wfc::IObservableVector<HSTRING>> m_spLiveGroupingProperties;
    };
}
