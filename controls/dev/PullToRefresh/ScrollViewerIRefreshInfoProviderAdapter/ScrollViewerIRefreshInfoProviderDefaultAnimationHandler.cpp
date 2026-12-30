// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "ViewModel.h"
#include "TreeViewNode.h"
#include "VectorChangedEventArgs.h"
#include "ScrollViewerIRefreshInfoProviderAdapter.h"
#include "RefreshVisualizer.h"
#include "PTRTracing.h"

#define REFRESH_ANIMATION_DURATION 100ms
#define REFRESH_VISUALIZER_OVERPAN_RATIO 0.4

// Names the handler that animates a content visual. The content can move to another RefreshContainer, whose handler then takes over.
#define OWNER_PROPERTY_NAME L"RefreshAnimationOwner"

// Implementors of the IAdapterAnimationHandler interface are responsible for implementing the
// 3 well defined component level animations in a PTR scenario. The three animations involved 
// in PTR include the expression animation used to have the RefreshVisualizer and its 
// InfoProvider follow the users finger, the animation used to show the RefreshVisualizer
// when a refresh is requested, and the animation used to hide the refreshVisualizer when the 
// refresh is completed.

// The interaction tracker set up by the Adapter has to be assembled in a very particular way. 
// Factoring out this functionality is a way to expose the animation for
// Alteration without having to expose the "delicate" interaction tracker.

ScrollViewerIRefreshInfoProviderDefaultAnimationHandler::ScrollViewerIRefreshInfoProviderDefaultAnimationHandler(const winrt::UIElement&  container, const winrt::RefreshPullDirection& refreshPullDirection)
{
    PTR_TRACE_INFO(nullptr, TRACE_MSG_METH, METH_NAME, this);
    if (container)
    {
        auto containerVisual = winrt::ElementCompositionPreview::GetElementVisual(container);
        m_compositor = containerVisual.Compositor();
        containerVisual.Clip(m_compositor.CreateInsetClip(0.0f, 0.0f, 0.0f, 0.0f));
    }
    m_refreshPullDirection = refreshPullDirection;

    // The visual stores the id as a float, which holds whole numbers exactly up to 2^24.
    static std::atomic<uint32_t> s_lastOwnerId{};
    m_ownerId = static_cast<float>(++s_lastOwnerId % (1 << 24));
}

ScrollViewerIRefreshInfoProviderDefaultAnimationHandler::~ScrollViewerIRefreshInfoProviderDefaultAnimationHandler()
{
    PTR_TRACE_INFO(nullptr, TRACE_MSG_METH, METH_NAME, this);
    if (m_refreshCompletedScopedBatch)
    {
        m_refreshCompletedScopedBatch.Completed(m_compositionScopedBatchCompletedEventToken);
    }
}

void ScrollViewerIRefreshInfoProviderDefaultAnimationHandler::InteractionTrackerAnimation(const winrt::UIElement& refreshVisualizer, const winrt::UIElement& infoProvider, const winrt::InteractionTracker& interactionTracker)
{
    PTR_TRACE_INFO(nullptr, TRACE_MSG_METH, METH_NAME, this);
    ValidateAndStoreParameters(refreshVisualizer, infoProvider, interactionTracker);
    m_refreshRequestedScopedBatch = nullptr;

    if (!interactionTracker)
    {
        // There is no tracker to follow (any more): both elements go back to where they are without a refresh.
        ReleaseInfoProvider();
        if (m_refreshVisualizerVisual && m_infoProviderVisual)
        {
            HoldPosition(m_refreshVisualizerVisual, -1.0f);
        }
        m_interactionTracker = nullptr;
        return;
    }

    if ((!m_refreshVisualizerVisualOffsetAnimation || !m_infoProviderOffsetAnimation || m_interactionAnimationNeedsUpdating) && m_compositor)
    {
        switch (m_refreshPullDirection)
        {
        case winrt::RefreshPullDirection::TopToBottom:
            m_refreshVisualizerVisualOffsetAnimation = m_compositor.CreateExpressionAnimation(
                L"-refreshVisualizerVisual.Size.Y + min(refreshVisualizerVisual.Size.Y, -interactionTracker.Position.Y)");

            m_infoProviderOffsetAnimation = m_compositor.CreateExpressionAnimation(
                L"min(refreshVisualizerVisual.Size.Y, max(-interactionTracker.Position.Y, -refreshVisualizerVisual.Size.Y * 0.4))");

            break;
        case winrt::RefreshPullDirection::BottomToTop:
            m_refreshVisualizerVisualOffsetAnimation = m_compositor.CreateExpressionAnimation(
                L"refreshVisualizerVisual.Size.Y - min(refreshVisualizerVisual.Size.Y, interactionTracker.Position.Y)");

            m_infoProviderOffsetAnimation = m_compositor.CreateExpressionAnimation(
                L"max(-refreshVisualizerVisual.Size.Y, min(-interactionTracker.Position.Y, refreshVisualizerVisual.Size.Y * 0.4))");

            break;
        case winrt::RefreshPullDirection::LeftToRight:
            m_refreshVisualizerVisualOffsetAnimation = m_compositor.CreateExpressionAnimation(
                L"-refreshVisualizerVisual.Size.X + min(refreshVisualizerVisual.Size.X, -interactionTracker.Position.X)");

            m_infoProviderOffsetAnimation = m_compositor.CreateExpressionAnimation(
                L"min(refreshVisualizerVisual.Size.X, max(-interactionTracker.Position.X, -refreshVisualizerVisual.Size.X * 0.4))");

            break;
        case winrt::RefreshPullDirection::RightToLeft:
            m_refreshVisualizerVisualOffsetAnimation = m_compositor.CreateExpressionAnimation(
                L"refreshVisualizerVisual.Size.X - min(refreshVisualizerVisual.Size.X, interactionTracker.Position.X)");

            m_infoProviderOffsetAnimation = m_compositor.CreateExpressionAnimation(
                L"max(-refreshVisualizerVisual.Size.X, min(-interactionTracker.Position.X, refreshVisualizerVisual.Size.X * 0.4))");

            break;
        default:
            MUX_ASSERT(false);
        }

        m_refreshVisualizerVisualOffsetAnimation.SetReferenceParameter(L"refreshVisualizerVisual", m_refreshVisualizerVisual);
        m_refreshVisualizerVisualOffsetAnimation.SetReferenceParameter(L"interactionTracker", m_interactionTracker);

        m_infoProviderOffsetAnimation.SetReferenceParameter(L"refreshVisualizerVisual", m_refreshVisualizerVisual);
        m_infoProviderOffsetAnimation.SetReferenceParameter(L"infoProviderVisual", m_infoProviderVisual);
        m_infoProviderOffsetAnimation.SetReferenceParameter(L"interactionTracker", m_interactionTracker);

        m_interactionAnimationNeedsUpdating = false;
    }

    if (m_refreshVisualizerVisualOffsetAnimation && m_infoProviderOffsetAnimation)
    {
        const bool ownsInfoProvider = OwnsInfoProvider();
        m_refreshVisualizerVisual.Offset(winrt::float3(0.0f));
        m_refreshVisualizerVisual.Properties().InsertVector3(L"Translation", { 0.0f, 0.0f, 0.0f });
        if (ownsInfoProvider)
        {
            m_infoProviderVisual.Offset(winrt::float3(0.0f));
            m_infoProviderVisual.Properties().InsertVector3(L"Translation", { 0.0f, 0.0f, 0.0f });
        }

        // While a refresh is running, following the tracker (which is at rest) would hide the visualizer. The tracker is
        // followed again when the refresh-completed animation has finished.
        const auto visualizer = m_refreshVisualizer.get().try_as<winrt::RefreshVisualizer>();
        if (visualizer && visualizer.State() == winrt::RefreshVisualizerState::Refreshing)
        {
            if (const auto visualizerInfoProvider = visualizer.as<winrt::IRefreshVisualizerPrivate>().InfoProvider())
            {
                const float executionRatio = static_cast<float>(visualizerInfoProvider.ExecutionRatio());
                HoldPosition(m_refreshVisualizerVisual, executionRatio - 1.0f);
                if (ownsInfoProvider)
                {
                    HoldContentPosition(executionRatio);
                }
                return;
            }
        }

        winrt::hstring animatedProperty = getAnimatedPropertyName();

        m_refreshVisualizerVisual.StartAnimation(animatedProperty, m_refreshVisualizerVisualOffsetAnimation);
        if (ownsInfoProvider)
        {
            m_infoProviderVisual.StartAnimation(animatedProperty, m_infoProviderOffsetAnimation);
        }
    }
}

void ScrollViewerIRefreshInfoProviderDefaultAnimationHandler::RefreshRequestedAnimation(const winrt::UIElement& refreshVisualizer, const winrt::UIElement& infoProvider, double executionRatio)
{
    PTR_TRACE_INFO(nullptr, TRACE_MSG_METH, METH_NAME, this);
    ValidateAndStoreParameters(refreshVisualizer, infoProvider, nullptr);

    if ((!m_refreshVisualizerRefreshRequestedAnimation || !m_infoProviderRefreshRequestedAnimation || m_refreshRequestedAnimationNeedsUpdating) && m_compositor)
    {
        m_refreshVisualizerRefreshRequestedAnimation = m_compositor.CreateScalarKeyFrameAnimation();
        m_refreshVisualizerRefreshRequestedAnimation.Duration(REFRESH_ANIMATION_DURATION);
        m_infoProviderRefreshRequestedAnimation = m_compositor.CreateScalarKeyFrameAnimation();
        m_infoProviderRefreshRequestedAnimation.Duration(REFRESH_ANIMATION_DURATION);
        switch (m_refreshPullDirection)
        {
        case winrt::RefreshPullDirection::TopToBottom:
            m_refreshVisualizerRefreshRequestedAnimation.InsertKeyFrame(1.0f, -(m_refreshVisualizerVisual.Size().y * (1 - (float)executionRatio)));
            m_infoProviderRefreshRequestedAnimation.InsertExpressionKeyFrame(1.0f, SetContentShiftParameters(m_infoProviderRefreshRequestedAnimation, static_cast<float>(executionRatio)));
            break;
        case winrt::RefreshPullDirection::BottomToTop:
            m_refreshVisualizerRefreshRequestedAnimation.InsertKeyFrame(1.0f, m_refreshVisualizerVisual.Size().y * (1 - (float)executionRatio));
            m_infoProviderRefreshRequestedAnimation.InsertKeyFrame(1.0f, -m_refreshVisualizerVisual.Size().y * (float)executionRatio);
            break;
        case winrt::RefreshPullDirection::LeftToRight:
            m_refreshVisualizerRefreshRequestedAnimation.InsertKeyFrame(1.0f, -(m_refreshVisualizerVisual.Size().x * (1 - (float)executionRatio)));
            m_infoProviderRefreshRequestedAnimation.InsertKeyFrame(1.0f, m_refreshVisualizerVisual.Size().x * (float)executionRatio);
            break;
        case winrt::RefreshPullDirection::RightToLeft:
            m_refreshVisualizerRefreshRequestedAnimation.InsertKeyFrame(1.0f, m_refreshVisualizerVisual.Size().x * (1 - (float)executionRatio));
            m_infoProviderRefreshRequestedAnimation.InsertKeyFrame(1.0f, -m_refreshVisualizerVisual.Size().x * (float)executionRatio);
            break;
        default:
            MUX_ASSERT(false);
        }
        m_refreshRequestedAnimationNeedsUpdating = false;
    }

    if (m_refreshVisualizerRefreshRequestedAnimation && m_infoProviderRefreshRequestedAnimation)
    {
        winrt::hstring animatedProperty = getAnimatedPropertyName();

        m_refreshVisualizerVisual.StartAnimation(animatedProperty, m_refreshVisualizerRefreshRequestedAnimation);
        if (OwnsInfoProvider())
        {
            // The key frame animation stops following the scroll offset when it ends, so an expression takes over, unless
            // another animation has replaced it.
            m_refreshRequestedScopedBatch = m_compositor.CreateScopedBatch(winrt::CompositionBatchTypes::Animation);
            m_refreshRequestedScopedBatch.Completed([weakThis = get_weak(), ratio = static_cast<float>(executionRatio)](const auto& sender, const auto&)
            {
                const auto strongThis = weakThis.get();
                if (strongThis && sender == strongThis->m_refreshRequestedScopedBatch && strongThis->OwnsInfoProvider())
                {
                    strongThis->HoldContentPosition(ratio);
                }
            });
            m_infoProviderVisual.StartAnimation(animatedProperty, m_infoProviderRefreshRequestedAnimation);
            m_refreshRequestedScopedBatch.End();
        }
    }
}

void ScrollViewerIRefreshInfoProviderDefaultAnimationHandler::RefreshCompletedAnimation(const winrt::UIElement& refreshVisualizer, const winrt::UIElement& infoProvider)
{
    PTR_TRACE_INFO(nullptr, TRACE_MSG_METH, METH_NAME, this);
    ValidateAndStoreParameters(refreshVisualizer, infoProvider, nullptr);
    m_refreshRequestedScopedBatch = nullptr;

    if ((!m_refreshVisualizerRefreshCompletedAnimation || !m_infoProviderRefreshCompletedAnimation || m_refreshCompletedAnimationNeedsUpdating) && m_compositor)
    {
        m_refreshVisualizerRefreshCompletedAnimation = m_compositor.CreateScalarKeyFrameAnimation();
        m_refreshVisualizerRefreshCompletedAnimation.Duration(REFRESH_ANIMATION_DURATION);
        m_infoProviderRefreshCompletedAnimation = m_compositor.CreateScalarKeyFrameAnimation();
        m_infoProviderRefreshCompletedAnimation.Duration(REFRESH_ANIMATION_DURATION);
        m_infoProviderRefreshCompletedAnimation.InsertKeyFrame(1.0f, 0.0f);

        switch (m_refreshPullDirection)
        {
        case winrt::RefreshPullDirection::TopToBottom:
            m_refreshVisualizerRefreshCompletedAnimation.InsertKeyFrame(1.0f, -(m_refreshVisualizerVisual.Size().y));
            break;
        case winrt::RefreshPullDirection::BottomToTop:
            m_refreshVisualizerRefreshCompletedAnimation.InsertKeyFrame(1.0f, m_refreshVisualizerVisual.Size().y);
            break;
        case winrt::RefreshPullDirection::LeftToRight:
            m_refreshVisualizerRefreshCompletedAnimation.InsertKeyFrame(1.0f, -(m_refreshVisualizerVisual.Size().x));
            break;
        case winrt::RefreshPullDirection::RightToLeft:
            m_refreshVisualizerRefreshCompletedAnimation.InsertKeyFrame(1.0f, m_refreshVisualizerVisual.Size().x);
            break;
        default:
            MUX_ASSERT(false);
        }
        m_refreshCompletedAnimationNeedsUpdating = false;
    }

    if (m_compositor)
    {
        m_refreshCompletedScopedBatch = m_compositor.CreateScopedBatch(winrt::CompositionBatchTypes::Animation);
        m_compositionScopedBatchCompletedEventToken = m_refreshCompletedScopedBatch.Completed({ this, &ScrollViewerIRefreshInfoProviderDefaultAnimationHandler::RefreshCompletedBatchCompleted });
    }

    if (m_refreshVisualizerRefreshCompletedAnimation && m_infoProviderRefreshCompletedAnimation)
    {
        winrt::hstring animatedProperty = getAnimatedPropertyName();

        m_refreshVisualizerVisual.StartAnimation(animatedProperty, m_refreshVisualizerRefreshCompletedAnimation);
        if (OwnsInfoProvider())
        {
            m_infoProviderVisual.StartAnimation(animatedProperty, m_infoProviderRefreshCompletedAnimation);
        }
    }

    if (m_refreshCompletedScopedBatch)
    {
        m_refreshCompletedScopedBatch.End();
    }
}

//PrivateHelpers
void ScrollViewerIRefreshInfoProviderDefaultAnimationHandler::ValidateAndStoreParameters(const winrt::UIElement& refreshVisualizer, const winrt::UIElement& infoProvider, const winrt::InteractionTracker& interactionTracker)
{
    if (refreshVisualizer && m_refreshVisualizer.get() != refreshVisualizer)
    {

        m_refreshVisualizerVisual = winrt::ElementCompositionPreview::GetElementVisual(refreshVisualizer);
        m_refreshVisualizer.set(refreshVisualizer);
        m_interactionAnimationNeedsUpdating = true;
        m_refreshRequestedAnimationNeedsUpdating = true;
        m_refreshCompletedAnimationNeedsUpdating = true;

        winrt::ElementCompositionPreview::SetIsTranslationEnabled(refreshVisualizer, true);
        m_refreshVisualizerVisual.Properties().InsertVector3(L"Translation", { 0.0f, 0.0f, 0.0f });

        if (!m_compositor)
        {
            m_compositor = m_refreshVisualizerVisual.Compositor();
        }
    }

    if (infoProvider && (m_infoProvider.get() != infoProvider || !OwnsInfoProvider()))
    {
        ReleaseInfoProvider();
        m_infoProviderVisual = winrt::ElementCompositionPreview::GetElementVisual(infoProvider);
        m_infoProvider.set(infoProvider);
        m_interactionAnimationNeedsUpdating = true;
        m_refreshRequestedAnimationNeedsUpdating = true;
        m_refreshCompletedAnimationNeedsUpdating = true;

        winrt::ElementCompositionPreview::SetIsTranslationEnabled(infoProvider, true);
        // The previous owner may have animated the other axis, and it leaves the visual alone from now on.
        m_infoProviderVisual.StopAnimation(L"Translation.X");
        m_infoProviderVisual.StopAnimation(L"Translation.Y");
        m_infoProviderVisual.Properties().InsertVector3(L"Translation", { 0.0f, 0.0f, 0.0f });
        m_infoProviderVisual.Properties().InsertScalar(OWNER_PROPERTY_NAME, m_ownerId);

        if (!m_compositor)
        {
            m_compositor = m_infoProviderVisual.Compositor();
        }
    }

    if (interactionTracker && m_interactionTracker != interactionTracker)
    {
        m_interactionTracker = interactionTracker;
        m_interactionAnimationNeedsUpdating = true;
        m_refreshRequestedAnimationNeedsUpdating = true;
        m_refreshCompletedAnimationNeedsUpdating = true;
    }
}

void ScrollViewerIRefreshInfoProviderDefaultAnimationHandler::RefreshCompletedBatchCompleted(const winrt::IInspectable& /*sender*/, const winrt::CompositionBatchCompletedEventArgs& /*args*/)
{
    PTR_TRACE_INFO(nullptr, TRACE_MSG_METH, METH_NAME, this);
    m_refreshCompletedScopedBatch.Completed(m_compositionScopedBatchCompletedEventToken);
    InteractionTrackerAnimation(m_refreshVisualizer.get(), nullptr, m_interactionTracker);
}

// Keeps the visual away from its place by a part of the visualizer's size, positive in the pull direction. This is an expression
// because the visualizer's visual does not have its new size yet when the visualizer raises SizeChanged.
void ScrollViewerIRefreshInfoProviderDefaultAnimationHandler::HoldPosition(const winrt::Visual& visual, float sizeRatio)
{
    const bool isFar = m_refreshPullDirection == winrt::RefreshPullDirection::BottomToTop || m_refreshPullDirection == winrt::RefreshPullDirection::RightToLeft;
    const auto animation = m_compositor.CreateExpressionAnimation(
        IsOrientationVertical() ? L"refreshVisualizerVisual.Size.Y * ratio" : L"refreshVisualizerVisual.Size.X * ratio");
    animation.SetReferenceParameter(L"refreshVisualizerVisual", m_refreshVisualizerVisual);
    animation.SetScalarParameter(L"ratio", isFar ? -sizeRatio : sizeRatio);
    visual.StartAnimation(getAnimatedPropertyName(), animation);
}

// Keeps the content shifted to make room for the visualizer above it.
void ScrollViewerIRefreshInfoProviderDefaultAnimationHandler::HoldContentPosition(float sizeRatio)
{
    if (m_refreshPullDirection != winrt::RefreshPullDirection::TopToBottom)
    {
        HoldPosition(m_infoProviderVisual, sizeRatio);
        return;
    }

    const auto animation = m_compositor.CreateExpressionAnimation();
    animation.Expression(SetContentShiftParameters(animation, sizeRatio));
    m_infoProviderVisual.StartAnimation(getAnimatedPropertyName(), animation);
}

// Returns the expression for how far the content is shifted down, and sets its parameters on the animation. The scroll range
// does not include this shift, so the shift shrinks to zero at the maximum scroll offset. Otherwise the end of the content
// could not be scrolled into view.
winrt::hstring ScrollViewerIRefreshInfoProviderDefaultAnimationHandler::SetContentShiftParameters(const winrt::CompositionAnimation& animation, float sizeRatio)
{
    animation.SetReferenceParameter(L"refreshVisualizerVisual", m_refreshVisualizerVisual);
    animation.SetScalarParameter(L"ratio", sizeRatio);
    const std::wstring shift = L"(refreshVisualizerVisual.Size.Y * ratio)";

    const auto content = m_infoProvider.get();
    const auto viewport = content ? winrt::VisualTreeHelper::GetParent(content).try_as<winrt::UIElement>() : nullptr;
    const auto scrollViewer = SharedHelpers::GetAncestorOfType<winrt::FxScrollViewer>(viewport);
    if (!scrollViewer)
    {
        return winrt::hstring{ shift };
    }

    animation.SetReferenceParameter(L"viewport", winrt::ElementCompositionPreview::GetElementVisual(viewport));
    animation.SetReferenceParameter(L"scroll", winrt::ElementCompositionPreview::GetScrollViewerManipulationPropertySet(scrollViewer));
    const auto contentAsFE = content.try_as<winrt::FrameworkElement>();
    const auto margin = contentAsFE ? contentAsFE.Margin() : winrt::Thickness{};
    animation.SetScalarParameter(L"margin", static_cast<float>(margin.Top + margin.Bottom));

    // If the scroll range is shorter than the shift, the shift shrinks over the whole range, so that the content doesn't jump.
    // A range below 1 comes from rounding the size of content that doesn't scroll.
    const std::wstring range = L"(this.Target.Size.Y + margin - viewport.Size.Y / scroll.Scale.Y)";
    return winrt::hstring{ range + L" >= 1 ? " + shift + L" * Clamp((" + range + L" + scroll.Translation.Y / scroll.Scale.Y) / Max(Min(" + range + L", " + shift + L"), 1), 0, 1) : " + shift };
}

// Puts the content back in place, so that it is not left shifted when it is no longer animated by this handler.
void ScrollViewerIRefreshInfoProviderDefaultAnimationHandler::ReleaseInfoProvider()
{
    if (OwnsInfoProvider())
    {
        m_infoProviderVisual.StopAnimation(getAnimatedPropertyName());
        m_infoProviderVisual.Properties().InsertVector3(L"Translation", { 0.0f, 0.0f, 0.0f });
    }
}

bool ScrollViewerIRefreshInfoProviderDefaultAnimationHandler::OwnsInfoProvider()
{
    float ownerId{};
    return m_infoProviderVisual &&
        m_infoProviderVisual.Properties().TryGetScalar(OWNER_PROPERTY_NAME, ownerId) == winrt::CompositionGetValueStatus::Succeeded &&
        ownerId == m_ownerId;
}

bool ScrollViewerIRefreshInfoProviderDefaultAnimationHandler::IsOrientationVertical()
{
    return (m_refreshPullDirection == winrt::RefreshPullDirection::TopToBottom || m_refreshPullDirection == winrt::RefreshPullDirection::BottomToTop);
}

winrt::hstring ScrollViewerIRefreshInfoProviderDefaultAnimationHandler::getAnimatedPropertyName()
{
    winrt::hstring animatedProperty = L"";
    animatedProperty = static_cast<std::wstring>(animatedProperty) + L"Translation";

    if (IsOrientationVertical())
    {
        animatedProperty = static_cast<std::wstring>(animatedProperty) + L".Y";
    }
    else
    {
        animatedProperty = static_cast<std::wstring>(animatedProperty) + L".X";
    }

    return animatedProperty;
}
