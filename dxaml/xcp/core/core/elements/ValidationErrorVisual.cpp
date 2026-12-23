// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

//  Abstract:
//      Draws Validation.ErrorTemplate over an element with validation errors. WPF has adorner layers for this. Here it
//      works like the high-visibility focus rectangle (see CFocusRectManager):
//
//      * The element that hosts the template is the value of the internal Validation.ErrorVisual property. It enters and
//        leaves the tree, and gets its theme, with the element that has the errors. It is not one of its children, so apps
//        do not see it in the visual tree.
//      * A LayoutTransitionElement draws it from the TransitionRoot of an ancestor, where siblings do not cover it. It
//        follows the element's position, transforms and visibility. The ancestor is the content of the nearest scroll
//        viewport, popup or island, which is also where WPF has its adorner layers. The visual scrolls and is clipped with
//        the other content of that ancestor, and stays below popups.

#include "precomp.h"
#include "uielement.h"
#include "framework.h"
#include "LayoutTransitionElement.h"
#include "TransitionRoot.h"

namespace
{
    CUIElement* GetErrorVisualNoRef(_In_ CUIElement* target)
    {
        CValue value;
        IFCFAILFAST(target->GetValueByIndex(KnownPropertyIndex::Validation_ErrorVisual, &value));

        // The property keeps it alive.
        return do_pointer_cast<CUIElement>(value.AsObject());
    }

    CUIElement* FindAncestorThatDraws(_In_ CUIElement* target)
    {
        CUIElement* ancestor = target->CanHaveChildren() ? target : nullptr;
        for (CDependencyObject* current = target; current; current = current->GetParent())
        {
            auto element = do_pointer_cast<CUIElement>(current);
            if (element && element->IsHiddenForLayoutTransition())
            {
                // This part of the tree is itself being drawn from somewhere else.
                break;
            }
            if (element && element->CanHaveChildren())
            {
                ancestor = element;
            }

            auto parent = do_pointer_cast<CUIElement>(current->GetParent());
            if (parent
                && (parent->IsScroller()
                    || parent->OfTypeByIndex<KnownTypeIndex::ScrollContentPresenter>()
                    || parent->OfTypeByIndex<KnownTypeIndex::RootScrollViewer>()
                    || parent->OfTypeByIndex<KnownTypeIndex::PopupRoot>()
                    || parent->OfTypeByIndex<KnownTypeIndex::XamlIslandRoot>()))
            {
                // The content of a viewport can be an element that cannot have children, such as an Image.
                return ancestor || !parent->CanHaveChildren() ? ancestor : parent;
            }
        }

        return ancestor;
    }
}
void CUIElement::SetHasValidationErrorVisual(bool value)
{
    if (!value && HasValidationErrorVisual())
    {
        IFCFAILFAST(DetachValidationErrorVisual());
    }

    m_hasValidationErrorVisual = value;

    if (value)
    {
        InvalidateArrange();
    }
}

// The visual changed, for example because a binding in the template did.
_Check_return_ HRESULT CUIElement::MeasureValidationErrorVisual()
{
    xref_ptr<CUIElement> visual(GetErrorVisualNoRef(this));
    if (visual && visual->GetHasBeenMeasured() && visual->GetRequiresMeasure())
    {
        // The visual's size does not affect this element, so do not let it invalidate this element's measure.
        visual->SetIsMeasureDuringArrange(TRUE);
        auto guard = wil::scope_exit([&] { visual->SetIsMeasureDuringArrange(FALSE); });
        IFC_RETURN(visual->Measure(visual->PreviousConstraint));
    }

    return S_OK;
}

// Gives the visual this element's size, and draws it.
_Check_return_ HRESULT CUIElement::ArrangeValidationErrorVisual()
{
    xref_ptr<CUIElement> visual(GetErrorVisualNoRef(this));
    if (!visual || !IsActive())
    {
        return S_OK;
    }

    const XRECTF bounds = { 0.0f, 0.0f, GetActualWidth(), GetActualHeight() };
    IFC_RETURN(visual->EnsureLayoutStorage());
    {
        visual->SetIsMeasureDuringArrange(TRUE);
        auto guard = wil::scope_exit([&] { visual->SetIsMeasureDuringArrange(FALSE); });
        IFC_RETURN(visual->Measure(bounds.Size()));
    }
    IFC_RETURN(visual->Arrange(bounds));

    // Layout can run app code that removes the errors, changes the template or takes this element out of the tree.
    if (IsActive() && HasValidationErrorVisual() && GetErrorVisualNoRef(this) == visual && !visual->IsHiddenForLayoutTransition())
    {
        CUIElement* const ancestor = FindAncestorThatDraws(this);
        if (!ancestor)
        {
            return S_OK;
        }
        IFC_RETURN(ancestor->EnsureChildrenCollection());
        CTransitionRoot* const transitionRoot = ancestor->GetLocalTransitionRoot(true /*ensureTransitionRoot*/);

        xref_ptr<CLayoutTransitionElement> renderer;
        IFC_RETURN(CLayoutTransitionElement::Create(visual, false /*isAbsolutelyPositioned*/, renderer.ReleaseAndGetAddressOf()));
        IFC_RETURN(renderer->AttachTransition(visual, transitionRoot));
    }

    return S_OK;
}

_Check_return_ HRESULT CUIElement::DetachValidationErrorVisual()
{
    CUIElement* const visual = GetErrorVisualNoRef(this);
    if (visual && visual->IsHiddenForLayoutTransition())
    {
        xref_ptr<CLayoutTransitionElement> renderer((*visual->GetLayoutTransitionElements())[0]);
        renderer->DetachTransition();
    }

    return S_OK;
}
