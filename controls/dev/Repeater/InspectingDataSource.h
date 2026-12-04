// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "ItemsSourceView.h"

class InspectingDataSource : 
    public winrt::implements<InspectingDataSource, ItemsSourceView>
{
public:
    ForwardRefToBaseReferenceTracker(ItemsSourceView)

    InspectingDataSource(const winrt::IInspectable& source);
    ~InspectingDataSource();

#pragma region ItemsSourceViewOverrides

    int32_t GetSizeCore() override;
    winrt::IInspectable GetAtCore(int index) override;
    bool HasKeyIndexMappingCore() override;
    winrt::hstring KeyFromIndexCore(int index) override;
    int IndexFromKeyCore(winrt::hstring const& id) override;
    int IndexOfCore(winrt::IInspectable const& value);
#pragma endregion

private:
    winrt::Collections::IVector<winrt::IInspectable>
    WrapIterable(const winrt::Collections::IIterable<winrt::IInspectable>& iterable);

    void UnListenToCollectionChanges();
    void ListenToCollectionChanges();

    // The source holds its handlers weakly, so once this view's last reference is gone it no longer raises changes,
    // which would hand it out again while its delete is queued. Not the { get_weak(), &method } delegate form: that
    // resolves to InspectingDataSource, which has no producer of its own (the interfaces are ItemsSourceView's). Keep
    // C++/WinRT's own weak reference here; a QI-based one (make_weak, IWeakReferenceSource) is XAML's, through
    // m_inner, and still resolves after final_release.
    template <typename Sender, typename Args>
    auto WeakHandler(void (InspectingDataSource::*method)(Sender const&, Args const&))
    {
        return [weakThis = ItemsSourceView::get_weak(), self = this, method](Sender const& sender, Args const& args)
        {
            if (auto const strongThis = weakThis.get())
            {
                (self->*method)(sender, args);
            }
        };
    }

    // A reference taken while the delete was queued revived the view, and the weak references the handlers hold stay
    // dead, so subscribe again with a new one.
    void OnRevived() noexcept override;

    void OnCollectionChanged(
        const winrt::IInspectable& sender,
        const winrt::NotifyCollectionChangedEventArgs& e);

    void OnBindableVectorChanged(
        const winrt::IBindableObservableVector& sender,
        const winrt::IInspectable& e);

    void OnVectorChanged(
        const winrt::Collections::IObservableVector<winrt::IInspectable>& sender,
        const winrt::Collections::IVectorChangedEventArgs& e);

    tracker_ref<winrt::Collections::IVector<winrt::IInspectable>> m_vector{ this };
    tracker_ref<winrt::Collections::IVectorView<winrt::IInspectable>> m_vectorView{ this };

    // To unhook event from data source
    tracker_ref<winrt::INotifyCollectionChanged> m_notifyCollectionChanged{ this };
    tracker_ref<winrt::IObservableVector<winrt::IInspectable>> m_observableVector{ this };
    tracker_ref<winrt::IBindableObservableVector> m_bindableObservableVector{ this };
    winrt::event_token m_eventToken{ };
    // Set when a revival found the source unreachable; see OnRevived.
    bool m_readSourceSafely{ false };
    winrt::IKeyIndexMapping m_uniqueIdMaping{ nullptr };
};
