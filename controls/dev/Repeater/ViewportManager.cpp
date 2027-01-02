// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include <pch.h>
#include <common.h>
#include "ItemsRepeater.common.h"
#include "ViewportManager.h"
#include "ItemsRepeater.h"
#include "Layout.h"

// Pixel delta by which to inflate the cache buffer on each side.  Rather than fill the entire
// cache buffer all at once, we chunk the work to make the UI thread more responsive.  We inflate
// the cache buffer from 0 to a max value determined by the Maximum[Horizontal,Vertical]CacheLength
// properties.
constexpr double CacheBufferPerSideInflationPixelDelta = 40.0;

// How often the layout origin can reverse without strictly shrinking in one stationary layout pass
// before that counts as a layout cycle. Lists with thousands of items can need about ten direction
// changes before their estimated origin settles, so a lower limit would stop them too early.
constexpr int MaximumNonProgressingOriginDirectionChangeCount = 12;

// Additional non-progressing changes allowed while visible items remain unrealized after cycle detection.
constexpr int MaximumCycleCorrectionNonProgressingChanges = 4;

// Upper bound on stationary measures after the first origin reversal in one pass, keeping slowly
// shrinking oscillations well below XAML's 250-round layout cycle limit without capping monotone moves.
constexpr int MaximumStationaryMeasureCount = 45;
constexpr int MaximumStationaryMeasureHardLimit = 52;

ViewportManager::ViewportManager(ItemsRepeater* owner) :
    m_owner(owner),
    m_scroller(owner),
    m_makeAnchorElement(owner)
{
    // ItemsRepeater is not fully constructed yet. Don't interact with it.
}

winrt::UIElement ViewportManager::SuggestedAnchor() const
{
    // The element generated during the ItemsRepeater.MakeAnchor call has precedence over the next tick.
    winrt::UIElement suggestedAnchor = m_makeAnchorElement.get();

    if (!suggestedAnchor)
    {
        const auto anchorElement =
            m_scroller ?
            m_scroller.get().CurrentAnchor() :
            nullptr;

        if (anchorElement)
        {
            // We can't simply return anchorElement because, in case of nested ItemsRepeaters, it may not
            // be a direct child of ours, or even an indirect child. We need to walk up the tree starting
            // from anchorElement to figure out what child of ours (if any) to use as the suggested element.
            winrt::UIElement owner = *m_owner;
            auto child = anchorElement;
            auto parent = CachedVisualTreeHelpers::GetParent(child).as<winrt::UIElement>();
            while (parent)
            {
                if (parent == owner)
                {
                    suggestedAnchor = child;
                    break;
                }

                child = parent;
                parent = CachedVisualTreeHelpers::GetParent(parent).as<winrt::UIElement>();
            }

            ITEMSREPEATER_TRACE_INFO_DBG(nullptr, TRACE_MSG_METH_STR_STR_PTR, METH_NAME, this, GetLayoutId().data(), L"SuggestedAnchor returns IScrollAnchorProvider.CurrentAnchor.", winrt::get_abi(suggestedAnchor));
        }
#ifdef DBG
        else
        {
            ITEMSREPEATER_TRACE_VERBOSE(nullptr, TRACE_MSG_METH_STR_STR, METH_NAME, this, GetLayoutId().data(), L"SuggestedAnchor returns null.");
        }
#endif // DBG
    }
#ifdef DBG
    else
    {
        // Since we have an anchor element, we do not want the scroll anchor provider to start anchoring some other element.
        ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_STR_PTR, METH_NAME, this, GetLayoutId().data(), L"SuggestedAnchor returns non-null m_makeAnchorElement.", winrt::get_abi(m_makeAnchorElement.get()));
    }
#endif // DBG
    return suggestedAnchor;
}

void ViewportManager::HorizontalCacheLength(double value)
{
    if (m_maximumHorizontalCacheLength != value)
    {
        ValidateCacheLength(value);
        m_maximumHorizontalCacheLength = value;
        ResetCacheBuffer();
    }
}

void ViewportManager::VerticalCacheLength(double value)
{
    if (m_maximumVerticalCacheLength != value)
    {
        ValidateCacheLength(value);
        m_maximumVerticalCacheLength = value;
        ResetCacheBuffer();
    }
}

winrt::Rect ViewportManager::GetLayoutVisibleWindowDiscardAnchor() const
{
    auto visibleWindow = m_visibleWindow;

    if (HasScroller())
    {
        visibleWindow.X += m_layoutExtent.X + m_expectedViewportShift.X + m_unshiftableShift.X;
        visibleWindow.Y += m_layoutExtent.Y + m_expectedViewportShift.Y + m_unshiftableShift.Y;
    }

    return visibleWindow;
}

winrt::Rect ViewportManager::GetLayoutVisibleWindow() const
{
    auto visibleWindow = m_visibleWindow;

    if (m_makeAnchorElement && m_isAnchorOutsideRealizedRange)
    {
        // The anchor is not necessarily laid out yet. Its position should default
        // to zero and the layout origin is expected to change once layout is done.
        // Until then, we need a window that's going to protect the anchor from
        // getting recycled.

        // Also, we only want to mess with the realization rect iff the anchor is not inside it.
        // If we fiddle with an anchor that is already inside the realization rect,
        // shifting the realization rect results in repeater, layout and scroller thinking that it needs to act upon StartBringIntoView.
        // We do NOT want that!

        visibleWindow.X = 0.0f;
        visibleWindow.Y = 0.0f;
    }
    else if (HasScroller())
    {
        visibleWindow.X += m_layoutExtent.X + m_expectedViewportShift.X + m_unshiftableShift.X;
        visibleWindow.Y += m_layoutExtent.Y + m_expectedViewportShift.Y + m_unshiftableShift.Y;
    }

    return visibleWindow;
}

winrt::Rect ViewportManager::GetLayoutRealizationWindow() const
{
    auto realizationWindow = GetLayoutVisibleWindow();
    if (HasScroller())
    {
        realizationWindow.X -= static_cast<float>(m_horizontalCacheBufferPerSide);
        realizationWindow.Y -= static_cast<float>(m_verticalCacheBufferPerSide);
        realizationWindow.Width += static_cast<float>(m_horizontalCacheBufferPerSide) * 2.0f;
        realizationWindow.Height += static_cast<float>(m_verticalCacheBufferPerSide) * 2.0f;
    }

    if (IsOriginCycling())
    {
        if (SharedHelpers::DoRectsIntersect(m_lastLayoutRealizationWindow, realizationWindow))
        {
            // In a layout cycle, also keep the items of the last measure pass, because the layout origin can move back there.
            realizationWindow = winrt::RectHelper::Union(m_lastLayoutRealizationWindow, realizationWindow);
        }

        if (m_currentOriginRun.X != 0.0f || m_currentOriginRun.Y != 0.0f)
        {
            // Also include the visible window from the start of the current origin run so an opposite jump back
            // across the cycle does not leave a gap at the viewport edge.
            auto runStartWindow = GetLayoutVisibleWindow();
            runStartWindow.X -= m_currentOriginRun.X;
            runStartWindow.Y -= m_currentOriginRun.Y;
            if (SharedHelpers::DoRectsIntersect(runStartWindow, realizationWindow))
            {
                realizationWindow = winrt::RectHelper::Union(runStartWindow, realizationWindow);
            }
        }
    }

    return realizationWindow;
}

void ViewportManager::SetVisibleWindow(const winrt::Rect& visibleWindow)
{
    if (visibleWindow.X != m_visibleWindow.X || visibleWindow.Y != m_visibleWindow.Y ||
        visibleWindow.Width != m_visibleWindow.Width || visibleWindow.Height != m_visibleWindow.Height)
    {
        ITEMSREPEATER_TRACE_INFO_DBG(nullptr, TRACE_MSG_METH_STR_STR_FLT_FLT_FLT_FLT, METH_NAME, this,
            GetLayoutId().data(), L"m_visibleWindow set:",
            visibleWindow.X, visibleWindow.Y, visibleWindow.Width, visibleWindow.Height);

        m_visibleWindow = visibleWindow;
        ResetOriginDirectionChanges();
    }
}

void ViewportManager::SetLastLayoutRealizationWindow(const winrt::Rect& layoutRealizationWindow)
{
    if (layoutRealizationWindow.X != m_lastLayoutRealizationWindow.X || layoutRealizationWindow.Y != m_lastLayoutRealizationWindow.Y ||
        layoutRealizationWindow.Width != m_lastLayoutRealizationWindow.Width || layoutRealizationWindow.Height != m_lastLayoutRealizationWindow.Height)
    {
        ITEMSREPEATER_TRACE_INFO_DBG(nullptr, TRACE_MSG_METH_STR_STR_FLT_FLT_FLT_FLT, METH_NAME, this,
            GetLayoutId().data(), L"m_lastLayoutRealizationWindow set:",
            layoutRealizationWindow.X, layoutRealizationWindow.Y, layoutRealizationWindow.Width, layoutRealizationWindow.Height);

        m_lastLayoutRealizationWindow = layoutRealizationWindow;
    }
}

void ViewportManager::SetPendingViewportShift(const winrt::Point& pendingViewportShift)
{
    if (pendingViewportShift.X != m_pendingViewportShift.X || pendingViewportShift.Y != m_pendingViewportShift.Y)
    {
        ITEMSREPEATER_TRACE_INFO_DBG(nullptr, TRACE_MSG_METH_STR_STR_FLT_FLT, METH_NAME, this,
            GetLayoutId().data(), L"m_pendingViewportShift set:",
            pendingViewportShift.X, pendingViewportShift.Y);

        m_pendingViewportShift = pendingViewportShift;
    }
}

void ViewportManager::SetExpectedViewportShift(float expectedViewportShiftX, float expectedViewportShiftY)
{
    if (expectedViewportShiftX != m_expectedViewportShift.X || expectedViewportShiftY != m_expectedViewportShift.Y)
    {
        ITEMSREPEATER_TRACE_INFO_DBG(nullptr, TRACE_MSG_METH_STR_STR_FLT_FLT, METH_NAME, this,
            GetLayoutId().data(), L"m_expectedViewportShift set:",
            expectedViewportShiftX, expectedViewportShiftY);

        m_expectedViewportShift.X = expectedViewportShiftX;
        m_expectedViewportShift.Y = expectedViewportShiftY;
    }
}

void ViewportManager::SetUnshiftableShift(float unshiftableShiftX, float unshiftableShiftY)
{
    if (unshiftableShiftX != m_unshiftableShift.X || unshiftableShiftY != m_unshiftableShift.Y)
    {
        ITEMSREPEATER_TRACE_INFO_DBG(nullptr, TRACE_MSG_METH_STR_STR_FLT_FLT, METH_NAME, this,
            GetLayoutId().data(), L"m_unshiftableShift set:",
            unshiftableShiftX, unshiftableShiftY);

        m_unshiftableShift.X = unshiftableShiftX;
        m_unshiftableShift.Y = unshiftableShiftY;
    }
}

void ViewportManager::SetLastScrollPresenterViewChangeCorrelationId(int correlationId)
{
    if (correlationId != m_lastScrollPresenterViewChangeCorrelationId)
    {
        ITEMSREPEATER_TRACE_INFO_DBG(nullptr, TRACE_MSG_METH_STR_STR_INT, METH_NAME, this,
            GetLayoutId().data(), L"m_lastScrollPresenterViewChangeCorrelationId set:", correlationId);

        m_lastScrollPresenterViewChangeCorrelationId = correlationId;
    }
}

void ViewportManager::SetLayoutExtent(const winrt::Rect& layoutExtent)
{
#ifdef DBG
    ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_STR_FLT_FLT, METH_NAME, this,
        GetLayoutId().data(), L"layoutExtent:", layoutExtent.X, layoutExtent.Y);

    TraceFieldsDbg();
#endif // DBG

    const bool extentChanged =
        layoutExtent.X != m_layoutExtent.X || layoutExtent.Y != m_layoutExtent.Y ||
        layoutExtent.Width != m_layoutExtent.Width || layoutExtent.Height != m_layoutExtent.Height;

    const bool isDisconnectedAnchorRebase = m_makeAnchorElement && m_isAnchorOutsideRealizedRange;
    if (isDisconnectedAnchorRebase)
    {
        // GetLayoutVisibleWindow() positioned the disconnected anchor at (0, 0) rather than relative
        // to m_visibleWindow. The jump from the previous m_layoutExtent to layoutExtent is a
        // coordinate-origin rebase for the disconnected anchor, so do not accumulate it into
        // expected/pending/unshiftable viewport shift state.
        ResetExpectedViewportShift();
        ResetPendingViewportShift();
        ResetUnshiftableShift();
        ResetOriginDirectionChanges();
        m_layoutUpdatedRevoker.revoke();
    }
    else
    {
        const float expectedViewportShiftX = m_expectedViewportShift.X + m_layoutExtent.X - layoutExtent.X;
        const float expectedViewportShiftY = m_expectedViewportShift.Y + m_layoutExtent.Y - layoutExtent.Y;

        SetExpectedViewportShift(expectedViewportShiftX, expectedViewportShiftY);

        CountOriginDirectionChange(layoutExtent.X - m_layoutExtent.X, layoutExtent.Y - m_layoutExtent.Y);

        // We tolerate viewport imprecisions up to 1 pixel to avoid invaliding layout too much.
        // OnLayoutUpdated also has to reset origin-tracking state once the layout pass settles.
        if (std::abs(m_expectedViewportShift.X) > 1.f || std::abs(m_expectedViewportShift.Y) > 1.f || m_hasOriginMovedInPass)
        {
            // There are cases where we might be expecting a shift but not get it. We will
            // be waiting for the effective viewport event but if the scroller is not able
            // to perform the shift (perhaps because it cannot scroll in negative offset),
            // then we will end up not realizing elements in the visible window.
            // To avoid this, we register to layout updated for this layout pass. If we
            // get an effective viewport, we know we have a new viewport and we unregister from
            // layout updated. If we get the layout updated handler, then we know that the
            // scroller was unable to perform the shift and we invalidate measure and unregister
            // from the layout updated event.
            if (!m_layoutUpdatedRevoker)
            {
                m_layoutUpdatedRevoker = m_owner->LayoutUpdated(winrt::auto_revoke, { this, &ViewportManager::OnLayoutUpdated });
            }
        }
    }

    if (extentChanged)
    {
        ITEMSREPEATER_TRACE_INFO_DBG(nullptr, TRACE_MSG_METH_STR_STR_FLT_FLT, METH_NAME, this,
            GetLayoutId().data(), L"m_layoutExtent set:",
            layoutExtent.X, layoutExtent.Y);

        m_layoutExtent = layoutExtent;
    }

    if (!isDisconnectedAnchorRebase)
    {
        SetPendingViewportShift(m_expectedViewportShift);
    }

    if (m_scroller)
    {
        // We just finished a measure pass and have a new extent.
        // Let's make sure the scroller will run its arrange so that it tracks the anchor.
        m_scroller.as<winrt::UIElement>().InvalidateArrange();
    }
}

void ViewportManager::ResetLayoutExtent()
{
    if (m_layoutExtent.X != 0.0f || m_layoutExtent.Y != 0.0f ||
        m_layoutExtent.Width != 0.0f || m_layoutExtent.Height != 0.0f)
    {
        ITEMSREPEATER_TRACE_INFO_DBG(nullptr, TRACE_MSG_METH_STR_STR_FLT_FLT_FLT_FLT, METH_NAME, this,
            GetLayoutId().data(), L"m_layoutExtent reset:",
            m_layoutExtent.X, m_layoutExtent.Y, m_layoutExtent.Width, m_layoutExtent.Height);

        m_layoutExtent = {};
    }
}

void ViewportManager::ResetVisibleWindow()
{
    if (m_visibleWindow.X != 0.0f || m_visibleWindow.Y != 0.0f ||
        m_visibleWindow.Width != 0.0f || m_visibleWindow.Height != 0.0f)
    {
        ITEMSREPEATER_TRACE_INFO_DBG(nullptr, TRACE_MSG_METH_STR_STR_FLT_FLT_FLT_FLT, METH_NAME, this,
            GetLayoutId().data(), L"m_visibleWindow reset:",
            m_visibleWindow.X, m_visibleWindow.Y, m_visibleWindow.Width, m_visibleWindow.Height);

        m_visibleWindow = {};
    }
}

void ViewportManager::ResetLastLayoutRealizationWindow()
{
    if (m_lastLayoutRealizationWindow.X != 0.0f || m_lastLayoutRealizationWindow.Y != 0.0f ||
        m_lastLayoutRealizationWindow.Width != 0.0f || m_lastLayoutRealizationWindow.Height != 0.0f)
    {
        ITEMSREPEATER_TRACE_INFO_DBG(nullptr, TRACE_MSG_METH_STR_STR_FLT_FLT_FLT_FLT, METH_NAME, this,
            GetLayoutId().data(), L"m_lastLayoutRealizationWindow reset:",
            m_lastLayoutRealizationWindow.X, m_lastLayoutRealizationWindow.Y, m_lastLayoutRealizationWindow.Width, m_lastLayoutRealizationWindow.Height);

        m_lastLayoutRealizationWindow = {};
    }
}

void ViewportManager::ResetExpectedViewportShift()
{
    if (m_expectedViewportShift.X != 0.0f || m_expectedViewportShift.Y != 0.0f)
    {
        ITEMSREPEATER_TRACE_INFO_DBG(nullptr, TRACE_MSG_METH_STR_STR_FLT_FLT, METH_NAME, this,
            GetLayoutId().data(), L"m_expectedViewportShift reset:",
            m_expectedViewportShift.X, m_expectedViewportShift.Y);

        m_expectedViewportShift = {};
    }
}

void ViewportManager::ResetPendingViewportShift()
{
    if (m_pendingViewportShift.X != 0.0f || m_pendingViewportShift.Y != 0.0f)
    {
        ITEMSREPEATER_TRACE_INFO_DBG(nullptr, TRACE_MSG_METH_STR_STR_FLT_FLT, METH_NAME, this,
            GetLayoutId().data(), L"m_pendingViewportShift reset:",
            m_pendingViewportShift.X, m_pendingViewportShift.Y);

        m_pendingViewportShift = {};
    }
}

void ViewportManager::ResetUnshiftableShift()
{
    if (m_unshiftableShift.X != 0.0f || m_unshiftableShift.Y != 0.0f)
    {
        ITEMSREPEATER_TRACE_INFO_DBG(nullptr, TRACE_MSG_METH_STR_STR_FLT_FLT, METH_NAME, this,
            GetLayoutId().data(), L"m_unshiftableShift reset:",
            m_unshiftableShift.X, m_unshiftableShift.Y);

        m_unshiftableShift = {};
    }
}

void ViewportManager::ResetLastScrollPresenterViewChangeCorrelationId()
{
    if (m_lastScrollPresenterViewChangeCorrelationId != -1)
    {
        ITEMSREPEATER_TRACE_INFO_DBG(nullptr, TRACE_MSG_METH_STR_STR_INT, METH_NAME, this,
            GetLayoutId().data(), L"m_lastScrollPresenterViewChangeCorrelationId reset:",
            m_lastScrollPresenterViewChangeCorrelationId);

        m_lastScrollPresenterViewChangeCorrelationId = -1;
    }
}

#ifdef DBG
void ViewportManager::OnScrollViewerViewChangingDbg(winrt::IInspectable const& /*sender*/, winrt::ScrollViewerViewChangingEventArgs const& args)
{
    const winrt::ScrollViewerView nextViewDbg = args.NextView();

    ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_STR_DBL_DBL, METH_NAME, this,
        GetLayoutId().data(), L"ScrollViewerViewChangingEventArgs nextView:", nextViewDbg.HorizontalOffset(), nextViewDbg.VerticalOffset());
}

void ViewportManager::OnScrollViewerViewChangedDbg(winrt::IInspectable const& /*sender*/, winrt::ScrollViewerViewChangedEventArgs const& args)
{
    ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_STR_INT, METH_NAME, this,
        GetLayoutId().data(), L"ScrollViewerViewChangedEventArgs.IsIntermediate", args.IsIntermediate());

    TraceScrollerDbg();
    TraceFieldsDbg();
}
#endif // DBG

void ViewportManager::OnLayoutChanged(bool isVirtualizing)
{
    ITEMSREPEATER_TRACE_VERBOSE_DBG(nullptr, TRACE_MSG_METH_STR_INT, METH_NAME, this,
        GetLayoutId().data(), isVirtualizing);

    m_managingViewportDisabled = !isVirtualizing;

    ResetLayoutExtent();
    ResetExpectedViewportShift();
    ResetPendingViewportShift();

    if (m_managingViewportDisabled)
    {
        m_effectiveViewportChangedRevoker.revoke();
    }
    else if (!m_effectiveViewportChangedRevoker)
    {
        m_effectiveViewportChangedRevoker = m_owner->EffectiveViewportChanged(winrt::auto_revoke, { this, &ViewportManager::OnEffectiveViewportChanged });
    }

    ResetUnshiftableShift();
    ResetOriginDirectionChanges();
    ResetCacheBuffer();
}

void ViewportManager::OnElementPrepared(const winrt::UIElement& element)
{
    ITEMSREPEATER_TRACE_VERBOSE_DBG(nullptr, TRACE_MSG_METH_PTR, METH_NAME, this, winrt::get_abi(element));

    // The newly prepared element is not registered as an anchor candidate right away. It first needs to be arranged at least once so its position
    // tracked by the scroller is valid.
    // The element is first put into a list of prepared elements. Then once arranged it is put into a list of prepared+arranged elements. Then finally
    // at the beginning of the following measure pass, it is registered as an anchor candidate.

    const auto itPreparedElement = std::find_if(m_preparedElements.cbegin(), m_preparedElements.cend(), [&element](const tracker_ref<winrt::UIElement>& preparedElement) { return preparedElement.get() == element; });

    if (itPreparedElement == m_preparedElements.cend())
    {
        m_preparedElements.push_back(tracker_ref<winrt::UIElement>{ m_owner, element });
    }
}

void ViewportManager::OnElementCleared(const winrt::UIElement& element)
{
    ITEMSREPEATER_TRACE_VERBOSE_DBG(nullptr, TRACE_MSG_METH_PTR, METH_NAME, this, winrt::get_abi(element));

    // Remove the element from the prepared and prepared+arranged lists so it no longer gets registered as an anchor candidate for the scroller
    // after the next arrange pass.

    const auto itPreparedElement = std::find_if(m_preparedElements.cbegin(), m_preparedElements.cend(),
        [&element](const tracker_ref<winrt::UIElement>& preparedElement) { return preparedElement.get() == element; });

    if (itPreparedElement != m_preparedElements.cend())
    {
        m_preparedElements.erase(itPreparedElement);
    }

    const auto itPreparedAndArrangedElement = std::find_if(m_preparedAndArrangedElements.cbegin(), m_preparedAndArrangedElements.cend(),
        [&element](const tracker_ref<winrt::UIElement>& preparedAndArrangedElement) { return preparedAndArrangedElement.get() == element; });

    if (itPreparedAndArrangedElement != m_preparedAndArrangedElements.cend())
    {
        m_preparedAndArrangedElements.erase(itPreparedAndArrangedElement);
    }

    if (element.CanBeScrollAnchor())
    {
        // Unregister the element as an anchor candidate since it was already declared as such.
        element.CanBeScrollAnchor(false);
    }
}

void ViewportManager::OnOwnerMeasuring()
{
    // This is because of a bug that causes effective viewport to not 
    // fire if you register during arrange.
    // Bug 17411076: EffectiveViewport: registering for effective viewport in arrange should invalidate viewport
    EnsureScroller();

    if (m_hasOriginReversedInPass)
    {
        m_stationaryMeasureCount++;
    }

    winrt::Rect currentLayoutRealizationWindow = GetLayoutRealizationWindow();

    if ((m_horizontalCacheBufferPerSide != 0.0 || m_verticalCacheBufferPerSide != 0.0) &&
        (m_lastLayoutRealizationWindow.Width <= 0.0f || m_lastLayoutRealizationWindow.Height <= 0.0f ||
         currentLayoutRealizationWindow.Width <= 0.0f || currentLayoutRealizationWindow.Height <= 0.0f ||
         !SharedHelpers::DoRectsIntersect(m_lastLayoutRealizationWindow, currentLayoutRealizationWindow)))
    {
        // Two consecutive measure passes use disconnected realization windows.
        // Reset the potential cache buffer so that it regrows from scratch, and refresh the
        // measured window before updating m_lastLayoutRealizationWindow so a cycling union
        // does not re-include the discarded pre-reset cache buffer.
        ResetLayoutRealizationWindowCacheBuffer();
        currentLayoutRealizationWindow = GetLayoutRealizationWindow();
    }

    SetLastLayoutRealizationWindow(currentLayoutRealizationWindow);
    m_measuredRealizationWindow = currentLayoutRealizationWindow;

    if (m_skipScrollAnchorRegistrationsDuringNextMeasurePass)
    {
        ITEMSREPEATER_TRACE_VERBOSE_DBG(nullptr, TRACE_MSG_METH_STR, METH_NAME, this, L"m_skipScrollAnchorRegistrationsDuringNextMeasurePass reset.");

        m_skipScrollAnchorRegistrationsDuringNextMeasurePass = false;
    }
    else if (!m_skipScrollAnchorRegistrationsDuringNextArrangePass)
    {
        // Now that a new measure pass is starting, register the previously arranged elements as anchor candidates for the scroller.
        RegisterPreparedAndArrangedElementsAsScrollAnchorCandidates();
    }

#ifdef DBG
    TraceScrollerDbg();
#endif // DBG
}

void ViewportManager::OnOwnerArranged()
{
#ifdef DBG
    ITEMSREPEATER_TRACE_VERBOSE(nullptr, TRACE_MSG_METH_STR, METH_NAME, this, GetLayoutId().data());

    TraceScrollerDbg();
    TraceFieldsDbg();
#endif // DBG

    if (!m_skipScrollAnchorRegistrationsDuringNextMeasurePass)
    {
        if (m_skipScrollAnchorRegistrationsDuringNextArrangePass)
        {
            ITEMSREPEATER_TRACE_VERBOSE_DBG(nullptr, TRACE_MSG_METH_STR, METH_NAME, this, L"m_skipScrollAnchorRegistrationsDuringNextArrangePass reset.");

            m_skipScrollAnchorRegistrationsDuringNextArrangePass = false;
        }
        else
        {
            // Now that an arrange pass completed, register the prepared elements as arranged. They will be registered as anchor candidates
            // during the next measure pass.
            RegisterPreparedElementsAsArranged();
        }
    }

    ResetExpectedViewportShift();

    if (m_unshiftableShift.X != 0.0f || m_unshiftableShift.Y != 0.0f)
    {
        double horizontalOffset{};
        double verticalOffset{};

        if (const auto scrollViewer = m_scroller.try_as<winrt::Controls::IScrollViewer>())
        {
            horizontalOffset = scrollViewer.HorizontalOffset();
            verticalOffset = scrollViewer.VerticalOffset();
        }
        else if (const auto scrollPresenter = m_scroller.try_as<winrt::Controls::Primitives::IScrollPresenter>())
        {
            horizontalOffset = scrollPresenter.HorizontalOffset();
            verticalOffset = scrollPresenter.VerticalOffset();
        }

        if ((m_unshiftableShift.X != 0.0f && std::abs(m_visibleWindow.X - horizontalOffset) < 1.0) ||
            (m_unshiftableShift.Y != 0.0f && std::abs(m_visibleWindow.Y - verticalOffset) < 1.0))
        {
            // Reset m_unshiftableShift & trigger measure path. This situation arises for example when the first item
            // in a collection is removed and the layout origin is increased.
            ResetUnshiftableShift();
            InvalidateMeasureUnlessCycling();
        }
    }

    if (!m_managingViewportDisabled)
    {
        // This is because of a bug that causes effective viewport to not 
        // fire if you register during arrange.
        // Bug 17411076: EffectiveViewport: registering for effective viewport in arrange should invalidate viewport
        // EnsureScroller();

        if (HasScroller())
        {
            // A side of the cache buffer that reaches past the layout extent realizes nothing more, for example
            // sideways in a vertical list as wide as its viewport, or below a list that fits in it. Grow each side only
            // up to the distance from the visible window to the farther edge of the extent on that axis.
            const winrt::Rect visibleWindow = GetLayoutVisibleWindowDiscardAnchor();
            const double horizontalExtentReach = std::max(
                static_cast<double>(visibleWindow.X - m_layoutExtent.X),
                static_cast<double>((m_layoutExtent.X + m_layoutExtent.Width) - (visibleWindow.X + visibleWindow.Width)));
            const double verticalExtentReach = std::max(
                static_cast<double>(visibleWindow.Y - m_layoutExtent.Y),
                static_cast<double>((m_layoutExtent.Y + m_layoutExtent.Height) - (visibleWindow.Y + visibleWindow.Height)));

            const double maximumHorizontalCacheBufferPerSide = m_maximumHorizontalCacheLength * m_visibleWindow.Width / 2.0;
            const double maximumVerticalCacheBufferPerSide = m_maximumVerticalCacheLength * m_visibleWindow.Height / 2.0;
            const double usefulHorizontalCacheBufferPerSide = std::max(0.0, std::min(maximumHorizontalCacheBufferPerSide, horizontalExtentReach));
            const double usefulVerticalCacheBufferPerSide = std::max(0.0, std::min(maximumVerticalCacheBufferPerSide, verticalExtentReach));

            const bool continueBuildingCache =
                m_horizontalCacheBufferPerSide < usefulHorizontalCacheBufferPerSide ||
                m_verticalCacheBufferPerSide < usefulVerticalCacheBufferPerSide;

            if (continueBuildingCache)
            {
                m_horizontalCacheBufferPerSide = m_horizontalCacheBufferPerSide < usefulHorizontalCacheBufferPerSide ?
                    std::min(m_horizontalCacheBufferPerSide + CacheBufferPerSideInflationPixelDelta, usefulHorizontalCacheBufferPerSide) :
                    std::min(m_horizontalCacheBufferPerSide, maximumHorizontalCacheBufferPerSide);
                m_verticalCacheBufferPerSide = m_verticalCacheBufferPerSide < usefulVerticalCacheBufferPerSide ?
                    std::min(m_verticalCacheBufferPerSide + CacheBufferPerSideInflationPixelDelta, usefulVerticalCacheBufferPerSide) :
                    std::min(m_verticalCacheBufferPerSide, maximumVerticalCacheBufferPerSide);

                // Since we grow the cache buffer at the end of the arrange pass,
                // we need to register work even if we just reached cache potential.
                RegisterCacheBuildWork();
                m_anchorRegistrationPasses = 0;
            }
            else if (!m_preparedElements.empty() || !m_preparedAndArrangedElements.empty())
            {
                // Elements become scroll anchor candidates at the start of a measure pass, which cache growth used to cause.
                // Ask for that pass, at most twice in a row: elements prepared during a view change are first arranged,
                // then registered.
                if (m_anchorRegistrationPasses < 2)
                {
                    m_anchorRegistrationPasses++;
                    RegisterCacheBuildWork();
                }
            }
            else
            {
                m_anchorRegistrationPasses = 0;
            }
        }
    }
}

void ViewportManager::OnLayoutUpdated(winrt::IInspectable const& sender, winrt::IInspectable const& args)
{
    ITEMSREPEATER_TRACE_VERBOSE_DBG(nullptr, TRACE_MSG_METH_STR, METH_NAME, this, GetLayoutId().data());

    m_layoutUpdatedRevoker.revoke();

    if (m_managingViewportDisabled)
    {
        return;
    }

    // We were expecting a viewport shift but we never got one and we are not going to in this
    // layout pass. We likely will never get this shift, so lets assume that we are never going to get it and
    // adjust our expected shift to track that. One case where this can happen is when there is no scroller
    // that can scroll in the direction where the shift is expected. Like in SetLayoutExtent, shifts up to 1 pixel do not count.
    if (std::abs(m_pendingViewportShift.X) > 1.f || std::abs(m_pendingViewportShift.Y) > 1.f)
    {
        ITEMSREPEATER_TRACE_INFO_DBG(nullptr, TRACE_MSG_METH_STR_STR_FLT_FLT, METH_NAME, this,
            GetLayoutId().data(), L"Layout Updated with pending shift - invalidating measure",
            m_pendingViewportShift.X,
            m_pendingViewportShift.Y);

        // Assume this is never going to come.
        SetUnshiftableShift(m_unshiftableShift.X + m_pendingViewportShift.X, m_unshiftableShift.Y + m_pendingViewportShift.Y);
        ResetPendingViewportShift();
        ResetExpectedViewportShift();

        if (InvalidateMeasureUnlessCycling())
        {
            return;
        }
    }

    OnLayoutSettled();
}

void ViewportManager::OnMakeAnchor(const winrt::UIElement& anchor, const bool isAnchorOutsideRealizedRange)
{
#ifdef DBG
    if (anchor == nullptr)
    {
        ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_STR_PTR, METH_NAME, this, GetLayoutId().data(), L"Resets m_makeAnchorElement.", winrt::get_abi(m_makeAnchorElement.get()));
    }
    else
    {
        ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_STR_PTR, METH_NAME, this, GetLayoutId().data(), L"Sets m_makeAnchorElement.", winrt::get_abi(anchor));
    }
#endif // DBG

    m_makeAnchorElement.set(anchor);
    m_isAnchorOutsideRealizedRange = isAnchorOutsideRealizedRange;
}

void ViewportManager::OnBringIntoViewRequested(const winrt::BringIntoViewRequestedEventArgs& args)
{
    ITEMSREPEATER_TRACE_VERBOSE_DBG(nullptr, TRACE_MSG_METH_STR, METH_NAME, this, GetLayoutId().data());

    if (!m_managingViewportDisabled)
    {
        // We do not animate bring-into-view operations where the anchor is disconnected because
        // it doesn't look good (the blank space is obvious because the layout can't keep track
        // of two realized ranges while the animation is going on).
        if (m_isAnchorOutsideRealizedRange)
        {
            args.AnimationDesired(false);
        }

        // During the time between a bring into view request and the element coming into view we do not
        // want the anchor provider to pick some anchor and jump to it. Instead we want to anchor on the
        // element that is being brought into view. We can do this by making just that element as a potential
        // anchor candidate and ensure no other element of this repeater is an anchor candidate.
        // Once the layout pass is done and we render the frame, the element will be in frame and we can
        // switch back to letting the anchor provider pick a suitable anchor.

        // get the targetChild - i.e the immediate child of this repeater that is being brought into view.
        // Note that the element being brought into view could be a descendant.
        const auto targetChild = GetImmediateChildOfRepeater(args.TargetElement());

        // Make sure that only the target child can be the anchor during the bring into view operation.
        UnregisterScrollAnchorCandidates(targetChild /*exceptionElement*/, false /*registerAsPreparedAndArrangedElements*/);

        // Register to rendering event to go back to how things were before where any child can be the anchor.
        m_isBringIntoViewInProgress = true;
        if (!m_renderingToken)
        {
            winrt::Microsoft::UI::Xaml::Media::CompositionTarget compositionTarget{ nullptr };
            m_renderingToken = compositionTarget.Rendering(winrt::auto_revoke, { this, &ViewportManager::OnCompositionTargetRendering });
        }
    }
}

winrt::UIElement ViewportManager::GetImmediateChildOfRepeater(winrt::UIElement const& descendant)
{
    winrt::UIElement targetChild = descendant;
    winrt::UIElement parent = CachedVisualTreeHelpers::GetParent(descendant).as<winrt::UIElement>();
    while (parent != nullptr && parent != static_cast<winrt::DependencyObject>(*m_owner))
    {
        targetChild = parent;
        parent = CachedVisualTreeHelpers::GetParent(parent).as<winrt::UIElement>();
    }

    if (!parent)
    {
        throw winrt::hresult_error(E_FAIL, L"OnBringIntoViewRequested called with args.target element not under the ItemsRepeater that received the call");
    }

    return targetChild;
}

void ViewportManager::OnCompositionTargetRendering(const winrt::IInspectable& /*sender*/, const winrt::IInspectable& /*args*/)
{
    ITEMSREPEATER_TRACE_INFO_DBG(nullptr, TRACE_MSG_METH_STR_STR_PTR, METH_NAME, this, GetLayoutId().data(), L"Resets m_makeAnchorElement.", winrt::get_abi(m_makeAnchorElement.get()));

    MUX_ASSERT(!m_managingViewportDisabled);

    m_renderingToken.revoke();

    m_isBringIntoViewInProgress = false;

    if (m_makeAnchorElement)
    {
        m_makeAnchorElement.set(nullptr);

        if (m_isAnchorOutsideRealizedRange)
        {
            m_isAnchorOutsideRealizedRange = false;

            // During the bring-into-view operation, the layout anchor was positioned at the top/left
            // of the viewport (see ViewportManager::GetLayoutVisibleWindow()).
            // Now it may move within the viewport and require different items to be generated given
            // its final position. Thus a new measure pass is requested.
            TryInvalidateMeasure();
        }
    }

    // Now that the item has been brought into view, we can let the anchor provider pick a new anchor.
    for (const auto& child : m_owner->Children())
    {
        if (!child.CanBeScrollAnchor())
        {
            auto info = ItemsRepeater::GetVirtualizationInfo(child);
            if (info->IsRealized() && info->IsHeldByLayout())
            {
                child.CanBeScrollAnchor(true);
            }
        }
    }
}

void ViewportManager::ResetScrollers()
{
#ifdef DBG
    m_scrollViewerViewChangingRevokerDbg.revoke();
    m_scrollViewerViewChangedRevokerDbg.revoke();
#endif // DBG
    m_scroller.set(nullptr);
    m_scrollPresenterScrollStartingRevoker.revoke();
    m_scrollPresenterScrollCompletedRevoker.revoke();
    m_scrollPresenterZoomStartingRevoker.revoke();
    m_scrollPresenterZoomCompletedRevoker.revoke();
    m_effectiveViewportChangedRevoker.revoke();
    m_isAnchorOutsideRealizedRange = false;
    m_skipScrollAnchorRegistrationsDuringNextMeasurePass = false;
    m_skipScrollAnchorRegistrationsDuringNextArrangePass = false;
    m_ensuredScroller = false;
    ResetExpectedViewportShift();
    ResetPendingViewportShift();
    ResetUnshiftableShift();
    ResetOriginDirectionChanges();
    ResetLastScrollPresenterViewChangeCorrelationId();
}

void ViewportManager::OnCacheBuildActionCompleted()
{
    if (!m_cacheBuildActionOutstanding)
    {
        // OnLayoutSettled dropped this measure pass.
        return;
    }

    ITEMSREPEATER_TRACE_VERBOSE_DBG(nullptr, TRACE_MSG_METH_STR_STR, METH_NAME, this, GetLayoutId().data(), L"m_cacheBuildActionOutstanding reset.");

    m_cacheBuildActionOutstanding = false;

    if (!m_managingViewportDisabled)
    {
        m_owner->InvalidateMeasure();
    }
}

// Detect an imminent ScrollPresenter view change triggered by a ScrollTo, ScrollBy, ZoomTo, or ZoomBy call (which is likely originated from a ScrollBar interaction)
// in order to generate items around the destination area. This is to avoid the ScrollPresenter showing blank content because the Compositor thread moved the ScrollPresenter.Content
// visual before the ItemsRepeater was measured and arranged for the destination view.
// This event handler checks if that anticipated view, without UI re-generation, would create a blank region in the ScrollPresenter. In the interest of performance, less than
// 5% blank is tolerated and will not trigger a re-generation. Beyond that, UpdateViewport is called with the anticipated realization window. This is trigger an ItemsRepeater
// measure/arrange pass based on the anticipated view.
void ViewportManager::OnScrollPresenterScrollStarting(winrt::ScrollPresenter const& scrollPresenter, winrt::ScrollingScrollStartingEventArgs const& args)
{
    OnScrollPresenterViewChangeStarting(scrollPresenter, args.CorrelationId(), args.HorizontalOffset(), args.VerticalOffset(), args.ZoomFactor());
}

void ViewportManager::OnScrollPresenterZoomStarting(winrt::ScrollPresenter const& scrollPresenter, winrt::ScrollingZoomStartingEventArgs const& args)
{
    OnScrollPresenterViewChangeStarting(scrollPresenter, args.CorrelationId(), args.HorizontalOffset(), args.VerticalOffset(), args.ZoomFactor());
}

void ViewportManager::OnScrollPresenterViewChangeStarting(winrt::ScrollPresenter const& scrollPresenter, int correlationId, double horizontalOffset, double verticalOffset, float zoomFactor)
{
    // No UI re-generation is performed if the last recorded realization window, m_lastLayoutRealizationWindow, is empty. This avoids UI generation when the actual effective viewport is empty.
    if (m_lastLayoutRealizationWindow.Width == 0.0f || m_lastLayoutRealizationWindow.Height == 0.0f)
    {
        return;
    }

    const float anticipatedHorizontalOffset = static_cast<float>(horizontalOffset);
    const float anticipatedVerticalOffset = static_cast<float>(verticalOffset);
    const float anticipatedZoomFactor = zoomFactor;
    const float anticipatedExtentWidth = static_cast<float>(scrollPresenter.ExtentWidth() * anticipatedZoomFactor);
    const float anticipatedExtentHeight = static_cast<float>(scrollPresenter.ExtentHeight() * anticipatedZoomFactor);
    const float viewportWidth = static_cast<float>(scrollPresenter.ViewportWidth());
    const float viewportHeight = static_cast<float>(scrollPresenter.ViewportHeight());
    const float unzoomedAnticipatedHorizontalOffset = anticipatedHorizontalOffset / anticipatedZoomFactor;
    const float unzoomedAnticipatedVerticalOffset = anticipatedVerticalOffset / anticipatedZoomFactor;
    const float scaledViewportWidth = viewportWidth / anticipatedZoomFactor;
    const float scaledViewportHeight = viewportHeight / anticipatedZoomFactor;
    const winrt::UIElement owner = *m_owner;
    const winrt::FrameworkElement ownerAsFE = owner.as<winrt::FrameworkElement>();

#ifdef DBG
    ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_STR_INT, METH_NAME, this, GetLayoutId().data(),
        L"CorrelationId:", correlationId);
    ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_STR_FLT_FLT, METH_NAME, this, GetLayoutId().data(),
        L"Anticipated HorizontalOffset, VerticalOffset:", anticipatedHorizontalOffset, anticipatedVerticalOffset);
    ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_STR_FLT, METH_NAME, this, GetLayoutId().data(),
        L"Anticipated ZoomFactor:", anticipatedZoomFactor);

    TraceFieldsDbg();
#endif // DBG

    winrt::Rect anticipatedLayoutRealizationWindow = {
        unzoomedAnticipatedHorizontalOffset,
        unzoomedAnticipatedVerticalOffset,
        scaledViewportWidth,
        scaledViewportHeight };

    if (anticipatedExtentWidth < viewportWidth)
    {
        const winrt::HorizontalAlignment horizontalAlignment = ownerAsFE.HorizontalAlignment();

        if (horizontalAlignment == winrt::HorizontalAlignment::Center || horizontalAlignment == winrt::HorizontalAlignment::Stretch)
        {
            anticipatedLayoutRealizationWindow.X -= (viewportWidth - anticipatedExtentWidth) / 2.0f / anticipatedZoomFactor;
        }
        else if (horizontalAlignment == winrt::HorizontalAlignment::Right)
        {
            anticipatedLayoutRealizationWindow.X -= (viewportWidth - anticipatedExtentWidth) / anticipatedZoomFactor;
        }
    }

    if (anticipatedExtentHeight < viewportHeight)
    {
        const winrt::VerticalAlignment verticalAlignment = ownerAsFE.VerticalAlignment();

        if (verticalAlignment == winrt::VerticalAlignment::Center || verticalAlignment == winrt::VerticalAlignment::Stretch)
        {
            anticipatedLayoutRealizationWindow.Y -= (viewportHeight - anticipatedExtentHeight) / 2.0f / anticipatedZoomFactor;
        }
        else if (verticalAlignment == winrt::VerticalAlignment::Bottom)
        {
            anticipatedLayoutRealizationWindow.Y -= (viewportHeight - anticipatedExtentHeight) / anticipatedZoomFactor;
        }
    }

    // Using the smallest effective viewport, viewportWidth x viewportHeight, to cover the ScrollPresenter's viewport. It may still be too large if a part of the scroller is not displayed on screen.
    const bool invalidatedMeasure = UpdateViewport(anticipatedLayoutRealizationWindow);

    if (invalidatedMeasure)
    {
        UnregisterScrollAnchorCandidates(nullptr /*exceptionElement*/, true /*registerAsPreparedAndArrangedElements*/);

        ITEMSREPEATER_TRACE_VERBOSE_DBG(nullptr, TRACE_MSG_METH_STR, METH_NAME, this, L"m_skipScrollAnchorRegistrationsDuringNextMeasurePass/m_skipScrollAnchorRegistrationsDuringNextArrangePass set.");

        // During such a UI re-generation, scroll anchoring is momentarily turned off to avoid unwanted anchoring-driven scrolls.
        m_skipScrollAnchorRegistrationsDuringNextMeasurePass = true;
        m_skipScrollAnchorRegistrationsDuringNextArrangePass = true;

        SetLastScrollPresenterViewChangeCorrelationId(correlationId);
    }
}

void ViewportManager::OnScrollPresenterScrollCompleted(winrt::ScrollPresenter const& scrollPresenter, winrt::ScrollingScrollCompletedEventArgs const& args)
{
#ifdef DBG
    ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_INT, METH_NAME, this, GetLayoutId().data(), args.CorrelationId());

    TraceScrollerDbg();
#endif // DBG

    OnScrollPresenterViewChangeCompleted(args.CorrelationId());
}

void ViewportManager::OnScrollPresenterZoomCompleted(winrt::ScrollPresenter const& scrollPresenter, winrt::ScrollingZoomCompletedEventArgs const& args)
{
#ifdef DBG
    ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_INT, METH_NAME, this, GetLayoutId().data(), args.CorrelationId());

    TraceScrollerDbg();
#endif // DBG

    OnScrollPresenterViewChangeCompleted(args.CorrelationId());
}

void ViewportManager::OnScrollPresenterViewChangeCompleted(int correlationId)
{
    if (correlationId == m_lastScrollPresenterViewChangeCorrelationId && m_lastScrollPresenterViewChangeCorrelationId != -1)
    {
        ResetLastScrollPresenterViewChangeCorrelationId();
    }
}

void ViewportManager::OnEffectiveViewportChanged(winrt::FrameworkElement const& sender, winrt::EffectiveViewportChangedEventArgs const& args)
{
    const winrt::Rect effectiveViewport = args.EffectiveViewport();

#ifdef DBG
    MUX_ASSERT(!m_managingViewportDisabled);

    ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_STR_FLT_FLT_FLT_FLT, METH_NAME, this, GetLayoutId().data(),
        L"EffectiveViewport:", effectiveViewport.X, effectiveViewport.Y, effectiveViewport.Width, effectiveViewport.Height);

    TraceScrollerDbg();
#endif // DBG

    if (m_lastScrollPresenterViewChangeCorrelationId != -1)
    {
        ITEMSREPEATER_TRACE_INFO_DBG(nullptr, TRACE_MSG_METH_STR_STR_INT, METH_NAME, this, GetLayoutId().data(), L"Early exit during ScrollPresenter view change.", m_lastScrollPresenterViewChangeCorrelationId);

        return;
    }

    bool invalidateMeasure = false;
    const bool invalidatedMeasure = UpdateViewport(effectiveViewport);
    const winrt::Point emptyPoint = {};
    const winrt::Rect emptyRect = {};

    if (m_pendingViewportShift != emptyPoint)
    {
        ResetPendingViewportShift();
        invalidateMeasure = true;
    }

    if (m_unshiftableShift != emptyPoint)
    {
        ResetUnshiftableShift();
        invalidateMeasure = true;
    }

    if (m_visibleWindow == emptyRect && m_layoutExtent != emptyRect)
    {
        // We got cleared.
        ResetLayoutExtent();
        invalidateMeasure = true;
    }

    if (!invalidatedMeasure && (!invalidateMeasure || !InvalidateMeasureUnlessCycling()))
    {
        OnLayoutSettled();
    }

    // We got a new viewport, we don't need to wait for layout updated anymore to 
    // see if our request for a pending shift was handled.
    m_layoutUpdatedRevoker.revoke();
}

void ViewportManager::EnsureScroller()
{
    if (!m_ensuredScroller)
    {
        ResetScrollers();

        auto parent = CachedVisualTreeHelpers::GetParent(*m_owner);
        while (parent)
        {
            if (const auto scroller = parent.try_as<winrt::Controls::IScrollAnchorProvider>())
            {
                m_scroller.set(scroller);
                break;
            }

            parent = CachedVisualTreeHelpers::GetParent(parent);
        }

        if (!m_managingViewportDisabled)
        {
            // When the ItemsRepeater is hosted in a Popup, m_scroller is null, but ItemsRepeater::EffectiveViewportChanged will still get raised.
            m_effectiveViewportChangedRevoker = m_owner->EffectiveViewportChanged(winrt::auto_revoke, { this, &ViewportManager::OnEffectiveViewportChanged });
        }

        if (const auto scrollPresenter = m_scroller.try_as<winrt::IScrollPresenter>())
        {
            if (const auto scrollPresenter2 = m_scroller.try_as<winrt::IScrollPresenter2>())
            {
                m_scrollPresenterScrollStartingRevoker = scrollPresenter2.ScrollStarting(winrt::auto_revoke, { this, &ViewportManager::OnScrollPresenterScrollStarting });
                m_scrollPresenterScrollCompletedRevoker = scrollPresenter.ScrollCompleted(winrt::auto_revoke, { this, &ViewportManager::OnScrollPresenterScrollCompleted });
                m_scrollPresenterZoomStartingRevoker = scrollPresenter2.ZoomStarting(winrt::auto_revoke, { this, &ViewportManager::OnScrollPresenterZoomStarting });
                m_scrollPresenterZoomCompletedRevoker = scrollPresenter.ZoomCompleted(winrt::auto_revoke, { this, &ViewportManager::OnScrollPresenterZoomCompleted });
            }
        }
#ifdef DBG
        else if (const auto scrollViewer = m_scroller.try_as<winrt::Controls::IScrollViewer>())
        {
            m_scrollViewerViewChangingRevokerDbg = scrollViewer.ViewChanging(winrt::auto_revoke, { this, &ViewportManager::OnScrollViewerViewChangingDbg });
            m_scrollViewerViewChangedRevokerDbg = scrollViewer.ViewChanged(winrt::auto_revoke, { this, &ViewportManager::OnScrollViewerViewChangedDbg });
        }
#endif // DBG

        m_ensuredScroller = true;
    }
}

// Returns True when m_visibleWindow changes and TryInvalidateMeasure is invoked.
bool ViewportManager::UpdateViewport(winrt::Rect const& effectiveViewport)
{
#ifdef DBG
    MUX_ASSERT(!m_managingViewportDisabled);

    const auto previousVisibleWindowDbg = m_visibleWindow;

    ITEMSREPEATER_TRACE_INFO_DBG(nullptr, TRACE_MSG_METH_STR_STR_FLT_FLT_FLT_FLT, METH_NAME, this, GetLayoutId().data(),
        L"Previous Effective Viewport:", previousVisibleWindowDbg.X, previousVisibleWindowDbg.Y, previousVisibleWindowDbg.Width, previousVisibleWindowDbg.Height);
    ITEMSREPEATER_TRACE_INFO_DBG(nullptr, TRACE_MSG_METH_STR_STR_FLT_FLT_FLT_FLT, METH_NAME, this, GetLayoutId().data(),
        L"Current Effective Viewport:", effectiveViewport.X, effectiveViewport.Y, effectiveViewport.Width, effectiveViewport.Height);
    ITEMSREPEATER_TRACE_INFO_DBG(nullptr, TRACE_MSG_METH_STR_STR_FLT_FLT_FLT_FLT, METH_NAME, this, GetLayoutId().data(),
        L"Effective Viewport shift:", effectiveViewport.X - previousVisibleWindowDbg.X, effectiveViewport.Y - previousVisibleWindowDbg.Y, effectiveViewport.Width - previousVisibleWindowDbg.Width, effectiveViewport.Height - previousVisibleWindowDbg.Height);
#endif // DBG

    if (-effectiveViewport.X <= ItemsRepeater::ClearedElementsArrangePosition.X &&
        -effectiveViewport.Y <= ItemsRepeater::ClearedElementsArrangePosition.Y)
    {
        ITEMSREPEATER_TRACE_INFO_DBG(nullptr, TRACE_MSG_METH_STR_STR, METH_NAME, this, GetLayoutId().data(), L"Viewport is invalid. Visible window cleared.");

        // We got cleared.
        ResetVisibleWindow();
    }
    else
    {
        const float roundingTolerance = 0.01f;

        if (std::abs(m_visibleWindow.X - effectiveViewport.X) > roundingTolerance ||
            std::abs(m_visibleWindow.Y - effectiveViewport.Y) > roundingTolerance ||
            std::abs(m_visibleWindow.Width - effectiveViewport.Width) > roundingTolerance ||
            std::abs(m_visibleWindow.Height - effectiveViewport.Height) > roundingTolerance)
        {
            SetVisibleWindow(effectiveViewport);

            TryInvalidateMeasure();
            return true;
        }
    }

    return false;
}

void ViewportManager::ResetLayoutRealizationWindowCacheBuffer()
{
    ITEMSREPEATER_TRACE_INFO_DBG(nullptr, TRACE_MSG_METH_STR, METH_NAME, this, GetLayoutId().data());

    ResetCacheBuffer(false /*registerCacheBuildWork*/);
}

void ViewportManager::ResetCacheBuffer(bool registerCacheBuildWork)
{
#ifdef DBG
    ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_STR_INT, METH_NAME, this,
        GetLayoutId().data(), L"registerCacheBuildWork:", registerCacheBuildWork);

    if (m_horizontalCacheBufferPerSide != 0.0)
    {
        ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_STR_DBL, METH_NAME, this,
            GetLayoutId().data(), L"m_horizontalCacheBufferPerSide reset:", m_horizontalCacheBufferPerSide);
    }
    if (m_verticalCacheBufferPerSide != 0.0)
    {
        ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_STR_DBL, METH_NAME, this,
            GetLayoutId().data(), L"m_verticalCacheBufferPerSide reset:", m_verticalCacheBufferPerSide);
    }
#endif // DBG

    m_horizontalCacheBufferPerSide = 0.0;
    m_verticalCacheBufferPerSide = 0.0;

    if (!m_managingViewportDisabled && registerCacheBuildWork)
    {
        // We need to start building the realization buffer again.
        RegisterCacheBuildWork();
    }
}

void ViewportManager::ValidateCacheLength(double cacheLength)
{
    if (cacheLength < 0.0 || std::isinf(cacheLength) || std::isnan(cacheLength))
    {
        throw winrt::hresult_invalid_argument(L"The maximum cache length must be equal or superior to zero.");
    }
}

void ViewportManager::RegisterPreparedElementsAsArranged()
{
    ITEMSREPEATER_TRACE_VERBOSE_DBG(nullptr, TRACE_MSG_METH_STR_INT, METH_NAME, this, L"m_preparedElements.size:", m_preparedElements.size());

    if (m_preparedElements.size() == 0)
    {
        return;
    }

    for (tracker_ref<winrt::UIElement> preparedElementTracker : m_preparedElements)
    {
        const winrt::UIElement preparedElement = preparedElementTracker.get();

        const auto it = std::find_if(m_preparedAndArrangedElements.cbegin(), m_preparedAndArrangedElements.cend(),
            [&preparedElement](const tracker_ref<winrt::UIElement>& preparedAndArrangedElement) { return preparedAndArrangedElement.get() == preparedElement; });

        if (it == m_preparedAndArrangedElements.cend())
        {
            m_preparedAndArrangedElements.push_back(tracker_ref<winrt::UIElement>{ m_owner, preparedElement });
        }
    }

    m_preparedElements.clear();
}

void ViewportManager::RegisterPreparedAndArrangedElementsAsScrollAnchorCandidates()
{
    ITEMSREPEATER_TRACE_VERBOSE_DBG(nullptr, TRACE_MSG_METH_STR_INT, METH_NAME, this, L"m_preparedAndArrangedElements.size:", m_preparedAndArrangedElements.size());

    if (m_preparedAndArrangedElements.size() == 0)
    {
        return;
    }

    for (tracker_ref<winrt::UIElement> anchorCandidateTracker : m_preparedAndArrangedElements)
    {
        const winrt::UIElement anchorCandidate = anchorCandidateTracker.get();

        if (!anchorCandidate.CanBeScrollAnchor())
        {
            const auto info = ItemsRepeater::GetVirtualizationInfo(anchorCandidate);

            if (info->IsRealized() && info->IsHeldByLayout())
            {
                anchorCandidate.CanBeScrollAnchor(true);
            }
        }
    }

    m_preparedAndArrangedElements.clear();
}

void ViewportManager::RegisterCacheBuildWork()
{
    MUX_ASSERT(!m_managingViewportDisabled);

    if (!m_cacheBuildActionOutstanding)
    {
        // We capture 'owner' (a strong reference on ItemsRepeater) to make sure ItemsRepeater is still around
        // when the async action completes. By protecting ItemsRepeater, we also ensure that this instance
        // of ViewportManager (referenced by 'this' pointer) is valid because the lifetime of ItemsRepeater
        // and ViewportManager is the same (see ItemsRepeater::m_viewportManager).
        // We can't simply hold a strong reference on ViewportManager because it's not a COM object.
        auto strongOwner = m_owner->get_strong();
        m_cacheBuildActionOutstanding = 
            m_owner->DispatcherQueue().TryEnqueue([this, strongOwner](auto&&...)
            {
                OnCacheBuildActionCompleted();
            });

        ITEMSREPEATER_TRACE_VERBOSE_DBG(nullptr, TRACE_MSG_METH_STR_STR_INT, METH_NAME, this,
            GetLayoutId().data(), L"m_cacheBuildActionOutstanding set:", m_cacheBuildActionOutstanding);
    }
#ifdef DBG
    else
    {
        ITEMSREPEATER_TRACE_VERBOSE(nullptr, TRACE_MSG_METH_STR_STR, METH_NAME, this,
            GetLayoutId().data(), L"m_cacheBuildActionOutstanding already set.");
    }
#endif // DBG
}

void ViewportManager::TryInvalidateMeasure()
{
    // Don't invalidate measure if we have an invalid window.
    if (m_visibleWindow != winrt::Rect())
    {
        // We invalidate measure instead of just invalidating arrange because
        // we don't invalidate measure in UpdateViewport if the view is changing to
        // avoid layout cycles.
        ITEMSREPEATER_TRACE_INFO_DBG(nullptr, TRACE_MSG_METH_STR_STR, METH_NAME, this, GetLayoutId().data(), L"Invalidating measure due to viewport change.");

        m_owner->InvalidateMeasure();
    }
}

// Requests another measure pass because the scroller did not follow the layout origin. That would not always end: the origin is an estimate that
// depends on the realized items, and which items are realized depends on the origin. So once the origin stops making shrinking progress
// (or hits the stationary measure budget), this requests corrective passes only while visible items are missing and no further non-progressing
// change occurs, stopping otherwise.
// Returns False when the layout is in such a cycle and gets no other measure pass.
bool ViewportManager::InvalidateMeasureUnlessCycling()
{
    if (IsOriginCycling())
    {
        // The scroller will not follow anymore, so use the window that is really visible.
        ResetUnshiftableShift();

        if (IsVisibleWindowRealized() ||
            (m_cycleCorrectionStartCount >= 0 &&
                m_nonProgressingDirectionChangeCount >= m_cycleCorrectionStartCount + MaximumCycleCorrectionNonProgressingChanges) ||
            m_stationaryMeasureCount > MaximumStationaryMeasureHardLimit)
        {
            ITEMSREPEATER_TRACE_INFO_DBG(nullptr, TRACE_MSG_METH_STR_STR, METH_NAME, this, GetLayoutId().data(), L"Not invalidating measure due to layout cycle.");

            return false;
        }

        if (m_cycleCorrectionStartCount < 0)
        {
            m_cycleCorrectionStartCount = m_nonProgressingDirectionChangeCount;
        }
    }

    TryInvalidateMeasure();
    return true;
}

// Called at the end of a layout pass, when there is nothing left to measure.
void ViewportManager::OnLayoutSettled()
{
    if (IsOriginCycling())
    {
        // Drop the queued measure pass. It would only start the same cycle again. The cache buffer continues to grow with the next layout pass.
        m_cacheBuildActionOutstanding = false;

        // That pass would have registered the elements that were arranged last.
        RegisterPreparedAndArrangedElementsAsScrollAnchorCandidates();
    }

    ResetOriginDirectionChanges();
}

void ViewportManager::CountOriginDirectionChange(float originMoveX, float originMoveY)
{
    if (originMoveX == 0.0f && originMoveY == 0.0f)
    {
        return;
    }

    m_hasOriginMovedInPass = true;

    auto updateAxis = [](
        float move,
        float& currentRun,
        float& previousRunMagnitude,
        bool& currentRunCountedAsNonProgressing,
        bool& reversed,
        bool& nonProgressing)
    {
        if (move == 0.0f)
        {
            return;
        }

        if (move * currentRun < 0.0f)
        {
            reversed = true;
            previousRunMagnitude = std::abs(currentRun);
            currentRun = move;
            currentRunCountedAsNonProgressing = false;

            if (std::abs(currentRun) >= previousRunMagnitude - 1.0f)
            {
                nonProgressing = true;
                currentRunCountedAsNonProgressing = true;
            }
        }
        else
        {
            currentRun += move;

            if (previousRunMagnitude > 0.0f &&
                !currentRunCountedAsNonProgressing &&
                std::abs(currentRun) >= previousRunMagnitude - 1.0f)
            {
                nonProgressing = true;
                currentRunCountedAsNonProgressing = true;
            }
        }
    };

    bool reversed = false;
    bool nonProgressing = false;
    updateAxis(originMoveX, m_currentOriginRun.X, m_previousOriginRunMagnitude.X, m_currentOriginRunCountedX, reversed, nonProgressing);
    updateAxis(originMoveY, m_currentOriginRun.Y, m_previousOriginRunMagnitude.Y, m_currentOriginRunCountedY, reversed, nonProgressing);

    if (reversed && !m_hasOriginReversedInPass)
    {
        m_hasOriginReversedInPass = true;
        m_stationaryMeasureCount = 1;
    }

    if (nonProgressing)
    {
        m_nonProgressingDirectionChangeCount++;
    }
}

bool ViewportManager::IsOriginCycling() const
{
    return m_nonProgressingDirectionChangeCount > MaximumNonProgressingOriginDirectionChangeCount ||
        m_stationaryMeasureCount > MaximumStationaryMeasureCount;
}

void ViewportManager::ResetOriginDirectionChanges()
{
    m_currentOriginRun = {};
    m_previousOriginRunMagnitude = {};
    m_currentOriginRunCountedX = false;
    m_currentOriginRunCountedY = false;
    m_nonProgressingDirectionChangeCount = 0;
    m_stationaryMeasureCount = 0;
    m_cycleCorrectionStartCount = -1;
    m_hasOriginMovedInPass = false;
    m_hasOriginReversedInPass = false;
}

// Returns True when the last measure pass covered the visible window, up to 1 pixel.
bool ViewportManager::IsVisibleWindowRealized() const
{
    const winrt::Rect visibleWindow = GetLayoutVisibleWindow();
    const winrt::Rect& realizedWindow = m_measuredRealizationWindow;

    return visibleWindow.X >= realizedWindow.X - 1.0f &&
        visibleWindow.Y >= realizedWindow.Y - 1.0f &&
        visibleWindow.X + visibleWindow.Width <= realizedWindow.X + realizedWindow.Width + 1.0f &&
        visibleWindow.Y + visibleWindow.Height <= realizedWindow.Y + realizedWindow.Height + 1.0f;
}

void ViewportManager::UnregisterScrollAnchorCandidates(winrt::UIElement const& exceptionElement, bool registerAsPreparedAndArrangedElements)
{
    ITEMSREPEATER_TRACE_VERBOSE_DBG(nullptr, TRACE_MSG_METH_STR_INT, METH_NAME, this, L"registerAsPreparedAndArrangedElements:", registerAsPreparedAndArrangedElements);

    for (const winrt::UIElement& child : m_owner->Children())
    {
        if (child.CanBeScrollAnchor() && child != exceptionElement)
        {
            child.CanBeScrollAnchor(false);

            if (registerAsPreparedAndArrangedElements)
            {
                m_preparedAndArrangedElements.push_back(tracker_ref<winrt::UIElement>{ m_owner, child });
            }
        }
    }
}

winrt::hstring ViewportManager::GetLayoutId() const
{
    if (auto layout = m_owner->Layout())
    {
        return layout.as<Layout>()->LayoutId();
    }

    return winrt::hstring{};
}

#ifdef DBG
void ViewportManager::TraceFieldsDbg()
{
    ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_STR_FLT_FLT, METH_NAME, this,
        GetLayoutId().data(), L"m_expectedViewportShift:", m_expectedViewportShift.X, m_expectedViewportShift.Y);
    ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_STR_FLT_FLT, METH_NAME, this,
        GetLayoutId().data(), L"m_pendingViewportShift:", m_pendingViewportShift.X, m_pendingViewportShift.Y);
    ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_STR_FLT_FLT, METH_NAME, this,
        GetLayoutId().data(), L"m_unshiftableShift:", m_unshiftableShift.X, m_unshiftableShift.Y);
    ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_STR_FLT_FLT_FLT_FLT, METH_NAME, this,
        GetLayoutId().data(), L"m_visibleWindow:", m_visibleWindow.X, m_visibleWindow.Y, m_visibleWindow.Width, m_visibleWindow.Height);
    ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_STR_FLT_FLT_FLT_FLT, METH_NAME, this,
        GetLayoutId().data(), L"m_lastLayoutRealizationWindow:", m_lastLayoutRealizationWindow.X, m_lastLayoutRealizationWindow.Y, m_lastLayoutRealizationWindow.Width, m_lastLayoutRealizationWindow.Height);
    ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_STR_FLT_FLT_FLT_FLT, METH_NAME, this,
        GetLayoutId().data(), L"m_layoutExtent:", m_layoutExtent.X, m_layoutExtent.Y, m_layoutExtent.Width, m_layoutExtent.Height);
    ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_STR_INT, METH_NAME, this,
        GetLayoutId().data(), L"m_nonProgressingDirectionChangeCount:", m_nonProgressingDirectionChangeCount);
    ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_STR_INT, METH_NAME, this,
        GetLayoutId().data(), L"m_stationaryMeasureCount:", m_stationaryMeasureCount);
}

void ViewportManager::TraceScrollerDbg()
{
    if (const auto scrollViewerDbg = m_scroller.try_as<winrt::Controls::IScrollViewer>())
    {
        ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_STR_DBL_DBL, METH_NAME, this,
            GetLayoutId().data(), L"ScrollViewer Offsets:", scrollViewerDbg.HorizontalOffset(), scrollViewerDbg.VerticalOffset());

        ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_STR_DBL_DBL, METH_NAME, this,
            GetLayoutId().data(), L"ScrollViewer Scrollable Sizes:", scrollViewerDbg.ScrollableWidth(), scrollViewerDbg.ScrollableHeight());
    }
    else if (const auto scrollPresenterDbg = m_scroller.try_as<winrt::Controls::Primitives::IScrollPresenter>())
    {
        ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_STR_DBL_DBL, METH_NAME, this,
            GetLayoutId().data(), L"ScrollPresenter Offsets:", scrollPresenterDbg.HorizontalOffset(), scrollPresenterDbg.VerticalOffset());

        ITEMSREPEATER_TRACE_INFO(nullptr, TRACE_MSG_METH_STR_STR_DBL_DBL, METH_NAME, this,
            GetLayoutId().data(), L"ScrollPresenter Scrollable Sizes:", scrollPresenterDbg.ScrollableWidth(), scrollPresenterDbg.ScrollableHeight());
    }
}
#endif // DBG
