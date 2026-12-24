// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "ScrollingScrollStartingEventArgs.h"
#include "ScrollingZoomStartingEventArgs.h"

class ItemsRepeater;

// Manages the virtualization windows (visible/realization) using
// EffectiveViewport and ScrollAnchoring platform features.
class ViewportManager
{
public:
    ViewportManager(ItemsRepeater* owner);

    winrt::UIElement SuggestedAnchor() const;

    double HorizontalCacheLength() const { return m_maximumHorizontalCacheLength; }
    void HorizontalCacheLength(double value);

    double VerticalCacheLength() const { return m_maximumVerticalCacheLength; }
    void VerticalCacheLength(double value);

    winrt::Rect GetLayoutVisibleWindow() const;
    winrt::Rect GetLayoutRealizationWindow() const;

    void SetLayoutExtent(const winrt::Rect& layoutExtent);

    winrt::Rect GetLayoutExtent() const { return m_layoutExtent; }
    winrt::Point GetOrigin() const { return winrt::Point(m_layoutExtent.X, m_layoutExtent.Y); }

    void OnLayoutChanged(bool isVirtualizing);
    void OnElementPrepared(const winrt::UIElement& element);
    void OnElementCleared(const winrt::UIElement& element);
    void OnOwnerMeasuring();
    void OnOwnerArranged();
    void OnMakeAnchor(const winrt::UIElement& anchor, const bool isAnchorOutsideRealizedRange);
    void OnBringIntoViewRequested(const winrt::BringIntoViewRequestedEventArgs& args);

    void ResetLayoutRealizationWindowCacheBuffer();
    void ResetScrollers();
    void ResetLastUnfulfilledViewportShift(bool isLayoutSequenceOver = true);

    winrt::UIElement MadeAnchor() const { return m_makeAnchorElement.get(); }

private:
    struct ScrollerInfo;

    void SetVisibleWindow(const winrt::Rect& visibleWindow);
    void SetLastLayoutRealizationWindow(const winrt::Rect& layoutRealizationWindow);
    void SetPendingViewportShift(const winrt::Point& pendingViewportShift);
    void SetExpectedViewportShift(float expectedViewportShiftX, float expectedViewportShiftY);
    void SetUnshiftableShift(float unshiftableShiftX, float unshiftableShiftY);
    void SetLastScrollPresenterViewChangeCorrelationId(int correlationId);

    void ResetLayoutExtent();
    void ResetVisibleWindow();
    void ResetLastLayoutRealizationWindow();
    void ResetExpectedViewportShift();
    void ResetPendingViewportShift();
    void ResetUnshiftableShift();
    void ResetLayoutCycleDetection();
    void OnLayoutSequenceEnded();
    void ResetLastScrollPresenterViewChangeCorrelationId();

    void OnCacheBuildActionCompleted();
    void OnEffectiveViewportChanged(winrt::FrameworkElement const& sender, winrt::EffectiveViewportChangedEventArgs const& args);
    void OnLayoutUpdated(winrt::IInspectable const& sender, winrt::IInspectable const& args);
    void OnScrollPresenterScrollStarting(winrt::ScrollPresenter const& scrollPresenter, winrt::ScrollingScrollStartingEventArgs const& args);
    void OnScrollPresenterScrollCompleted(winrt::ScrollPresenter const& scrollPresenter, winrt::ScrollingScrollCompletedEventArgs const& args);
    void OnScrollPresenterZoomStarting(winrt::ScrollPresenter const& scrollPresenter, winrt::ScrollingZoomStartingEventArgs const& args);
    void OnScrollPresenterZoomCompleted(winrt::ScrollPresenter const& scrollPresenter, winrt::ScrollingZoomCompletedEventArgs const& args);
    void OnScrollPresenterViewChangeStarting(winrt::ScrollPresenter const& scrollPresenter, int correlationId, double horizontalOffset, double verticalOffset, float zoomFactor);
    void OnScrollPresenterViewChangeCompleted(int correlationId);

    void EnsureScroller();
    bool HasScroller() const { return m_scroller != nullptr; }
    bool UpdateViewport(winrt::Rect const& effectiveViewport);
    void ResetCacheBuffer(bool registerCacheBuildWork = true);
    void ValidateCacheLength(double cacheLength);
    void RegisterPreparedElementsAsArranged();
    void RegisterPreparedAndArrangedElementsAsScrollAnchorCandidates();
    void RegisterCacheBuildWork();
    void TryInvalidateMeasure();
    void UnregisterScrollAnchorCandidates(winrt::UIElement const& exceptionElement, bool registerAsPreparedAndArrangedElements);
    winrt::Rect GetLayoutVisibleWindowDiscardAnchor() const;
    void CountOriginDirectionChange(const winrt::Point& originMove);
    bool NeedsMeasureAfterShift(bool isNewShift);
    bool IsVisibleWindowRealized() const;
    std::pair<bool, bool> CanDropUnshiftableShift() const;
    void DropUnshiftableShift(bool dropX, bool dropY);

    winrt::hstring GetLayoutId() const;
    void OnCompositionTargetRendering(winrt::IInspectable const& sender, winrt::IInspectable const& args);
    winrt::UIElement GetImmediateChildOfRepeater(winrt::UIElement const& descendant);

#ifdef DBG
    void OnScrollViewerViewChangingDbg(winrt::IInspectable const& sender, winrt::ScrollViewerViewChangingEventArgs const& args);
    void OnScrollViewerViewChangedDbg(winrt::IInspectable const& sender, winrt::ScrollViewerViewChangedEventArgs const& args);

    void TraceFieldsDbg();
    void TraceScrollerDbg();
#endif // DBG

    ItemsRepeater* m_owner{ nullptr };

    bool m_ensuredScroller{ false };
    tracker_ref<winrt::Controls::IScrollAnchorProvider> m_scroller;

    std::vector<tracker_ref<winrt::UIElement>> m_preparedElements;
    std::vector<tracker_ref<winrt::UIElement>> m_preparedAndArrangedElements;

    tracker_ref<winrt::UIElement> m_makeAnchorElement;
    bool m_isAnchorOutsideRealizedRange{};  // Value is only valid when m_makeAnchorElement is set.

    bool m_skipScrollAnchorRegistrationsDuringNextMeasurePass{};
    bool m_skipScrollAnchorRegistrationsDuringNextArrangePass{};

    bool m_cacheBuildActionOutstanding{};

    winrt::Rect m_lastLayoutRealizationWindow{};
    winrt::Rect m_visibleWindow{};
    winrt::Rect m_layoutExtent{};

    // This is the expected shift by the layout.
    winrt::Point m_expectedViewportShift{};

    // This is what is pending and not been accounted for. 
    // Sometimes the scrolling surface cannot service a shift (for example
    // it is already at the top and cannot shift anymore.)
    winrt::Point m_pendingViewportShift{};

    // Unshiftable shift amount that this view manager can
    // handle on its own to fake it to the layout as if the shift
    // actually happened. This can happen in cases where no scroller
    // in the parent chain can scroll in the shift direction.
    winrt::Point m_unshiftableShift{};

    // Tracks the previous unfulfilled viewport shift per axis across consecutive passes of the
    // same layout sequence (cleared once both axes settle in OnOwnerArranged, the visible window
    // moves on that axis, data/layout changes, or scrollers reset), breaking equal-and-opposite
    // extent 2-cycles on both the EffectiveViewportChanged and LayoutUpdated paths.
    winrt::Point m_lastUnfulfilledViewportShift{};

    // Non-zero for an axis when the corresponding m_lastUnfulfilledViewportShift entry was added
    // to m_unshiftableShift in OnLayoutUpdated (and not yet cleared), so a suppressed reversal
    // reconciles m_unshiftableShift even when pre-existing compensation shares the reversal's sign.
    winrt::Point m_lastUnshiftableShiftContribution{};

    // Last move of the layout origin on each axis in the current layout sequence, and how often it changed its direction.
    winrt::Point m_lastOriginMove{};
    int m_originDirectionChangeCount{};

    // Set when the current layout sequence turns out to be a cycle. From then on the layout is only measured
    // again if visible items are missing, and it also keeps the items of the previous realization window if that
    // is not too far away. So the sequence ends, with all visible items, wherever the layout origin stops.
    // It stays set until the viewport, the items, the layout or the cache length change, because the same layout would begin the cycle
    // again. Until then, the cache does not grow and no measure pass is queued.
    bool m_isEndingLayoutCycle{};

    int m_lastScrollPresenterViewChangeCorrelationId{ -1 };

    // Realization window cache fields
    double m_maximumHorizontalCacheLength{ 2.0 };
    double m_maximumVerticalCacheLength{ 2.0 };
    double m_horizontalCacheBufferPerSide{};
    double m_verticalCacheBufferPerSide{};
    // Layout passes requested in a row only to register elements as scroll anchor candidates.
    int m_anchorRegistrationPasses{};

    bool m_isBringIntoViewInProgress{ false };
    // For non-virtualizing layouts, we do not need to keep
    // updating viewports and invalidating measure often. So when
    // a non virtualizing layout is used, we stop doing all that work.
    bool m_managingViewportDisabled{ false };

    // Event tokens
#ifdef DBG
    winrt::FxScrollViewer::ViewChanging_revoker m_scrollViewerViewChangingRevokerDbg{};
    winrt::FxScrollViewer::ViewChanged_revoker m_scrollViewerViewChangedRevokerDbg{};
#endif // DBG
    winrt::ScrollPresenter::ScrollStarting_revoker m_scrollPresenterScrollStartingRevoker{};
    winrt::ScrollPresenter::ScrollCompleted_revoker m_scrollPresenterScrollCompletedRevoker{};
    winrt::ScrollPresenter::ZoomStarting_revoker m_scrollPresenterZoomStartingRevoker{};
    winrt::ScrollPresenter::ZoomCompleted_revoker m_scrollPresenterZoomCompletedRevoker{};
    winrt::FrameworkElement::EffectiveViewportChanged_revoker m_effectiveViewportChangedRevoker{};
    winrt::FrameworkElement::LayoutUpdated_revoker m_layoutUpdatedRevoker{};
    winrt::Microsoft::UI::Xaml::Media::CompositionTarget::Rendering_revoker m_renderingToken{};
};
