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

    CFrameworkElement* GetVisiblePartNoRef(_In_ CControl* control, _In_ const xstring_ptr_view& name)
    {
        // The tree keeps the part alive.
        auto part = do_pointer_cast<CFrameworkElement>(control->GetTemplateChild(name).get());
        if (!part || !part->HasLayoutStorage())
        {
            return nullptr;
        }
        for (CUIElement* current = part; current && current != control; current = current->GetUIElementParentInternal())
        {
            if (current->IsCollapsed())
            {
                return nullptr;
            }
        }
        return part;
    }

    // Layout rounding can make neighbors overlap a little.
    constexpr float c_slotTolerance = 0.1f;

    // Gets where the layout slot of a template part begins and ends vertically, relative to the target. Returns false if the
    // template shows something beside the part, for example the input area next to a header on the left.
    bool TryGetRow(_In_ CFrameworkElement* part, _In_ CUIElement* target, _Out_ float* top, _Out_ float* bottom)
    {
        *top = part->FinalRect.Y;
        *bottom = part->FinalRect.Y + part->FinalRect.Height;

        for (CUIElement* current = part; current != target; )
        {
            CUIElement* const parent = current->GetUIElementParentInternal();
            if (!parent)
            {
                return false;
            }

            auto siblings = parent->GetUnsortedChildren();
            for (UINT32 i = 0; i < siblings.GetCount(); ++i)
            {
                CUIElement* const sibling = siblings[i];
                if (sibling != current
                    && !sibling->IsCollapsed()
                    && !sibling->OfTypeByIndex<KnownTypeIndex::Popup>()
                    && sibling->HasLayoutStorage()
                    && sibling->GetActualWidth() > 0.0f
                    && sibling->GetActualHeight() > 0.0f
                    && sibling->FinalRect.Y < *bottom - c_slotTolerance
                    && sibling->FinalRect.Y + sibling->FinalRect.Height > *top + c_slotTolerance)
                {
                    return false;
                }
            }

            if (parent != target)
            {
                const float offset = parent->GetActualOffsetY();
                *top += offset;
                *bottom += offset;
            }
            current = parent;
        }

        return true;
    }

    // The space between an element and its default outline, which only goes around the input area. This leaves out the header,
    // which built-in controls have at the top, and the description, which they have at the bottom.
    XTHICKNESS GetOutlinePadding(_In_ CUIElement* target)
    {
        XTHICKNESS padding = {};

        auto control = do_pointer_cast<CControl>(target);
        if (control && control->OfTypeByIndex<KnownTypeIndex::AutoSuggestBox>())
        {
            // Its TextBox shows the header and the description.
            control = do_pointer_cast<CControl>(GetVisiblePartNoRef(control, XSTRING_PTR_EPHEMERAL(L"TextBox")));
        }
        if (!control)
        {
            return padding;
        }

        float top = 0.0f;
        const float height = target->GetActualHeight();
        float bottom = height;
        float unused = 0.0f;
        auto header = GetVisiblePartNoRef(control, XSTRING_PTR_EPHEMERAL(L"HeaderContentPresenter"));
        auto description = GetVisiblePartNoRef(control, XSTRING_PTR_EPHEMERAL(L"DescriptionPresenter"));
        if ((header && !TryGetRow(header, target, &unused, &top))
            || (description && !TryGetRow(description, target, &bottom, &unused)))
        {
            return padding;
        }

        // A template can have these parts in other places. Then use the whole element.
        if (top > -c_slotTolerance && top < bottom && bottom < height + c_slotTolerance)
        {
            padding.top = std::max(top, 0.0f);
            padding.bottom = std::max(height - bottom, 0.0f);
        }
        return padding;
    }

    _Check_return_ HRESULT GetCornerRadius(_In_ CUIElement* element, _Out_ XCORNERRADIUS* radius)
    {
        *radius = {};
        if (element->OfTypeByIndex<KnownTypeIndex::Control>())
        {
            // Control does not override CFrameworkElement::GetCornerRadius, because its template draws the corners.
            CValue value;
            IFC_RETURN(element->GetValueByIndex(KnownPropertyIndex::Control_CornerRadius, &value));
            if (const XCORNERRADIUS* controlRadius = value.AsCornerRadius())
            {
                *radius = *controlRadius;
            }
        }
        else if (auto frameworkElement = do_pointer_cast<CFrameworkElement>(element))
        {
            *radius = frameworkElement->GetCornerRadius();
        }
        return S_OK;
    }

    bool AnyChildRequiresMeasure(_In_ CUIElement* element)
    {
        auto children = element->GetUnsortedChildren();
        for (UINT32 i = 0; i < children.GetCount(); ++i)
        {
            if (children[i]->GetRequiresMeasure())
            {
                return true;
            }
        }
        return false;
    }

    bool UsesDefaultErrorTemplate(_In_ CUIElement* target)
    {
        return target->IsPropertyDefaultByIndex(KnownPropertyIndex::Validation_ErrorTemplate);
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

// The default outline is one pixel outside of the element. So for parallel corners, its radius is one pixel larger. Square
// corners stay square. The template gets the radius from the ContentControl that hosts it.
_Check_return_ HRESULT CUIElement::UpdateValidationErrorVisualCornerRadius()
{
    xref_ptr<CUIElement> visual(GetErrorVisualNoRef(this));
    if (!visual || !UsesDefaultErrorTemplate(this))
    {
        return S_OK;
    }

    const auto grow = [](float radius) { return radius > 0.0f ? radius + 1.0f : 0.0f; };
    XCORNERRADIUS radius;
    IFC_RETURN(GetCornerRadius(this, &radius));
    XCORNERRADIUS newRadius = {};
    newRadius.topLeft = grow(radius.topLeft);
    newRadius.topRight = grow(radius.topRight);
    newRadius.bottomRight = grow(radius.bottomRight);
    newRadius.bottomLeft = grow(radius.bottomLeft);

    XCORNERRADIUS oldRadius;
    IFC_RETURN(GetCornerRadius(visual, &oldRadius));
    if (newRadius.topLeft != oldRadius.topLeft
        || newRadius.topRight != oldRadius.topRight
        || newRadius.bottomRight != oldRadius.bottomRight
        || newRadius.bottomLeft != oldRadius.bottomLeft)
    {
        CValue value;
        value.WrapCornerRadius(&newRadius);
        IFC_RETURN(visual->SetValueByIndex(KnownPropertyIndex::Control_CornerRadius, value));
    }

    return S_OK;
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

// The default template gets this from the ContentControl that hosts it. The position of the ContentControl itself does not count,
// because a LayoutTransitionElement draws the content of its target at the position of the target's parent.
_Check_return_ HRESULT CUIElement::UpdateValidationErrorVisualPadding()
{
    xref_ptr<CUIElement> visual(GetErrorVisualNoRef(this));
    if (!visual || !UsesDefaultErrorTemplate(this))
    {
        return S_OK;
    }

    CValue oldValue;
    IFC_RETURN(visual->GetValueByIndex(KnownPropertyIndex::Control_Padding, &oldValue));
    const XTHICKNESS* const oldPadding = oldValue.AsThickness();
    XTHICKNESS padding = GetOutlinePadding(this);
    if (!oldPadding || oldPadding->top != padding.top || oldPadding->bottom != padding.bottom)
    {
        CValue value;
        value.WrapThickness(&padding);
        IFC_RETURN(visual->SetValueByIndex(KnownPropertyIndex::Control_Padding, value));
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
        // Changing the padding and applying the template request a measure, which happens right here. An element that is already on
        // the path of such a request does not pass it on. Without this, each element with errors would make layout start again from
        // the root, and layout fails when it has to do that too often.
        const bool wasOnMeasureDirtyPath = GetIsOnMeasureDirtyPath();
        SetIsOnMeasureDirtyPath(TRUE);
        auto pathGuard = wil::scope_exit([&]
        {
            SetIsOnMeasureDirtyPath(wasOnMeasureDirtyPath);
            if (!wasOnMeasureDirtyPath && (visual->GetRequiresMeasure() || AnyChildRequiresMeasure(this)))
            {
                // App code that ran meanwhile made another request.
                visual->PropagateOnMeasureDirtyPath();
            }
        });

        IFC_RETURN(UpdateValidationErrorVisualCornerRadius());
        IFC_RETURN(UpdateValidationErrorVisualPadding());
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
