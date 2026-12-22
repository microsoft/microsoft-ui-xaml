// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

class IFlowLayoutAlgorithmDelegates
{
public:
    virtual ~IFlowLayoutAlgorithmDelegates() = default;

    virtual winrt::Size Algorithm_GetMeasureSize(
        int index,
        const winrt::Size& availableSize,
        const winrt::VirtualizingLayoutContext& context) = 0;
    virtual winrt::Size Algorithm_GetProvisionalArrangeSize(
        int index,
        const winrt::Size& measureSize,
        const winrt::Size& desiredSize,
        const winrt::VirtualizingLayoutContext& context) = 0;
    virtual bool Algorithm_ShouldBreakLine(
        int index,
        double remainingSpace) = 0;
    virtual winrt::FlowLayoutAnchorInfo Algorithm_GetAnchorForRealizationRect(
        const winrt::Size& availableSize,
        const winrt::VirtualizingLayoutContext& context) = 0;
    virtual winrt::FlowLayoutAnchorInfo Algorithm_GetAnchorForTargetElement(
        int targetIndex,
        const winrt::Size& availableSize,
        const winrt::VirtualizingLayoutContext& context) = 0;
    // Minor offset of an item in a line limited by maxItemsPerLine: the anchor, or the last item of a line that is
    // generated backward. Not called for layouts with unlimited lines (e.g. StackLayout, FlowLayout).
    virtual float Algorithm_GetAnchorMinorOffset(
        int /*anchorIndex*/,
        const winrt::Size& /*availableSize*/,
        const winrt::VirtualizingLayoutContext& /*context*/)
    {
        return 0.0f;
    }
    virtual winrt::Rect Algorithm_GetExtent(
        const winrt::Size& availableSize,
        const winrt::VirtualizingLayoutContext& context,
        const winrt::UIElement& firstRealized,
        int firstRealizedItemIndex,
        const winrt::Rect& firstRealizedLayoutBounds,
        const winrt::UIElement& lastRealized,
        int lastRealizedItemIndex,
        const winrt::Rect& lastRealizedLayoutBounds) = 0;
    virtual void Algorithm_OnElementMeasured(
        const winrt::UIElement& element,
        int index,
        const winrt::Size& availableSize,
        const winrt::Size& measureSize,
        const winrt::Size& desiredSize,
        const winrt::Size& provisionalArrangeSize,
        const winrt::VirtualizingLayoutContext& context) = 0;
    virtual void Algorithm_OnLineArranged(
        int startIndex,
        int countInLine,
        double lineSize,
        const winrt::VirtualizingLayoutContext& context) = 0;
    virtual void Algorithm_OnLayoutRoundFactorChanged(
        const winrt::VirtualizingLayoutContext& context) = 0;

#ifdef DBG
    virtual int Algorithm_GetFlowLayoutLogItemIndexDbg() = 0;
    virtual void Algorithm_SetFlowLayoutAnchorInfoDbg(
        int index,
        double offset) = 0;
#endif // DBG
};
