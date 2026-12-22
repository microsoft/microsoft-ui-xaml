// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"

//------------------------------------------------------------------------
//
//  Method:   dtor
//
//  Synopsis:
//      Destructor for canvas object
//
//------------------------------------------------------------------------

CCanvas::~CCanvas()
{
}

_Check_return_ HRESULT
CCanvas::MeasureOverride(_In_ XSIZEF availableSize, _Out_ XSIZEF& desiredSize)
{
    desiredSize.width = 0;
    desiredSize.height = 0;

    XSIZEF childConstraint = {XFLOAT_INF, XFLOAT_INF};

    auto children = GetUnsortedChildren();
    UINT32 count = children.GetCount();

    for (XUINT32 childIndex = 0; childIndex < count; ++childIndex)
    {
        CUIElement* pChild = children[childIndex];
        if (!pChild) continue;

        if (pChild->GetIsMeasureDirty() || pChild->GetIsOnMeasureDirtyPath())
            IFC_RETURN(pChild->Measure(childConstraint));
    }

    return S_OK;
}

_Check_return_ HRESULT
CCanvas::ArrangeOverride(_In_ XSIZEF finalSize, _Out_ XSIZEF& newFinalSize)
{
    auto children = GetUnsortedChildren();
    UINT32 count = children.GetCount();

    for (XUINT32 childIndex = 0; childIndex < count; ++childIndex)
    {
        CUIElement* pChild = children[childIndex];
        if (!pChild) continue;

        const XFLOAT left = pChild->GetOffsetX();
        const XFLOAT top = pChild->GetOffsetY();
        const XFLOAT right = pChild->GetCanvasRight();
        const XFLOAT bottom = pChild->GetCanvasBottom();

        const bool useRight = (pChild->IsPropertyDefaultByIndex(KnownPropertyIndex::Canvas_Left) || IsNanF(left)) && !IsNanF(right);
        const bool useBottom = (pChild->IsPropertyDefaultByIndex(KnownPropertyIndex::Canvas_Top) || IsNanF(top)) && !IsNanF(bottom);

        if (pChild->GetIsArrangeDirty() || pChild->GetIsOnArrangeDirtyPath() || useRight || useBottom)
        {
            IFC_RETURN(pChild->EnsureLayoutStorage());

            const XSIZEF& desiredSize = pChild->GetLayoutStorage()->m_desiredSize;
            const XFLOAT x = useRight ? (finalSize.width - desiredSize.width - right) : (IsNanF(left) ? 0.0f : left);
            const XFLOAT y = useBottom ? (finalSize.height - desiredSize.height - bottom) : (IsNanF(top) ? 0.0f : top);

            XRECTF childRect = { x, y, desiredSize.width, desiredSize.height };

            IFC_RETURN(pChild->Arrange(childRect));
        }
    }

    newFinalSize = finalSize;

    return S_OK;
}

//------------------------------------------------------------------------
//
//  Synopsis:
//      Canvas does not normally support layout clipping.
//
//------------------------------------------------------------------------
_Check_return_ HRESULT
CCanvas::UpdateLayoutClip(bool forceClipToRenderSize)
{
    // Canvas doesn't clip to its bounds typically.  However, if clipping is being forced it
    // should happen for all elements, even this one.
    if (forceClipToRenderSize)
    {
        return CFrameworkElement::UpdateLayoutClip(forceClipToRenderSize);
    }
    else
    {
        return CUIElement::UpdateLayoutClip(forceClipToRenderSize);
    }
}
