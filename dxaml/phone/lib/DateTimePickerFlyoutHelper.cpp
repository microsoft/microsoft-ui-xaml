// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "ElevationHelper.h"

XAML_ABI_NAMESPACE_BEGIN namespace Microsoft { namespace UI { namespace Xaml { namespace Controls
{

PickerFlyoutMetrics PickerFlyoutMetrics::Get(Kind kind)
{
    PickerFlyoutMetrics metrics;
    const bool date = kind == Kind::Date;
    double height;
    if (SUCCEEDED(Private::ApplicationResourceHelpers::GetApplicationResource(
        date ? wrl_wrappers::HStringReference(L"DatePickerFlyoutPresenterItemHeight").Get() :
               wrl_wrappers::HStringReference(L"TimePickerFlyoutPresenterItemHeight").Get(), &height)))
    {
        metrics.itemHeight = static_cast<INT32>(height);
    }

    xaml::Thickness padding;
    if (SUCCEEDED(Private::ApplicationResourceHelpers::GetApplicationResource(
        date ? wrl_wrappers::HStringReference(L"DatePickerFlyoutPresenterItemPadding").Get() :
               wrl_wrappers::HStringReference(L"TimePickerFlyoutPresenterItemPadding").Get(), &padding)))
    {
        metrics.itemPadding = padding;
    }
    if (date && SUCCEEDED(Private::ApplicationResourceHelpers::GetApplicationResource(
        wrl_wrappers::HStringReference(L"DatePickerFlyoutPresenterMonthPadding").Get(), &padding)))
    {
        metrics.monthPadding = padding;
    }
    return metrics;
}

bool PickerFlyoutMetrics::operator==(const PickerFlyoutMetrics& other) const
{
    const auto samePadding = [](const xaml::Thickness& a, const xaml::Thickness& b)
    {
        return a.Left == b.Left && a.Top == b.Top && a.Right == b.Right && a.Bottom == b.Bottom;
    };
    return itemHeight == other.itemHeight && samePadding(itemPadding, other.itemPadding) && samePadding(monthPadding, other.monthPadding);
}

_Check_return_ HRESULT PickerShadowState::ClearOwnedValues()
{
    wrl::ComPtr<IUIElement> element;
    IFC_RETURN(target.As(&element));
    wrl::ComPtr<xaml::Media::IShadow> installed(shadow.Get());
    const auto original = originalTranslation;
    const auto applied = appliedTranslation;
    // Drop ownership before a property callback can establish another elevation.
    target.Reset();
    shadow.Clear();
    if (element && installed)
    {
        wrl::ComPtr<xaml::Media::IShadow> current;
        IFC_RETURN(element->get_Shadow(&current));
        if (current.Get() == installed.Get())
        {
            wrl::ComPtr<IUIElementStatics> elementStatics;
            wrl::ComPtr<IDependencyProperty> property;
            wrl::ComPtr<IDependencyObject> object;
            IFC_RETURN(wf::GetActivationFactory(wrl_wrappers::HStringReference(RuntimeClass_Microsoft_UI_Xaml_UIElement).Get(), &elementStatics));
            IFC_RETURN(elementStatics->get_ShadowProperty(&property));
            IFC_RETURN(element.As(&object));
            IFC_RETURN(object->ClearValue(property.Get()));

            // A custom shadow owns its depth, even when it uses the same default Z.
            IFC_RETURN(element->get_Shadow(current.ReleaseAndGetAddressOf()));
            if (!current)
            {
                wfn::Vector3 translation;
                IFC_RETURN(element->get_Translation(&translation));
                if (translation.X == applied.X && translation.Y == applied.Y && translation.Z == applied.Z)
                {
                    IFC_RETURN(element->put_Translation(original));
                }
            }
        }
    }
    return S_OK;
}

_Check_return_ HRESULT DateTimePickerFlyoutHelper::UpdateDefaultShadow(
    _In_ IUIElement* presenter, _In_opt_ IBorder* background, bool enabled, bool reapply, _In_opt_ PickerShadowState* state,
    _Outptr_result_maybenull_ xaml::Media::IShadow** newShadow)
{
    *newShadow = nullptr;
    if (state)
    {
        if (!reapply && enabled == (state->target.Get() != nullptr))
        {
            return S_OK;
        }
        if (state->target.Get())
        {
            IFC_RETURN(state->ClearOwnedValues());
        }
    }
    if (!enabled)
    {
        return S_OK;
    }

    wrl::ComPtr<xaml::Media::IThemeShadowStaticsPrivate> statics;
    IFC_RETURN(wf::GetActivationFactory(wrl_wrappers::HStringReference(RuntimeClass_Microsoft_UI_Xaml_Media_ThemeShadow).Get(), &statics));
    BOOLEAN dropShadow;
    IFC_RETURN(statics->get_IsDropShadowMode(&dropShadow));
    wrl::ComPtr<IUIElement> target;
    if (dropShadow)
    {
        target = presenter;
    }
    else if (background)
    {
        IFC_RETURN(background->QueryInterface(IID_PPV_ARGS(&target)));
    }
    if (target)
    {
        wfn::Vector3 original{};
        if (state)
        {
            IFC_RETURN(target->get_Translation(&original));
        }
        AppliedElevation applied;
        IFC_RETURN(ApplyElevationEffect(target.Get(), applied));
        if (state)
        {
            // Property callbacks may replace either value inside ApplyElevationEffect.
            state->originalTranslation = original;
            state->appliedTranslation = applied.translation;
            IFC_RETURN(target.AsWeak(&state->target));
            *newShadow = applied.shadow.Detach();
        }
    }
    return S_OK;
}

_Check_return_ HRESULT
DateTimePickerFlyoutHelper::CalculatePlacementPosition(
    _In_ IFrameworkElement* pTargetElement,
    _In_ IControl* pFlyoutPresenter,
    _Out_ wf::Point* pPoint)
{
    HRESULT hr = S_OK;
    wrl::ComPtr<xaml::IFrameworkElement> spTargetAsFE(pTargetElement);
    wrl::ComPtr<xaml_controls::IControl> spFlyoutPresenterAsControl(pFlyoutPresenter);
    wrl::ComPtr<xaml::IUIElement> spTargetAsUIE;
    wrl::ComPtr<xaml::IUIElement> spFlyoutPresenterAsUIE;
    wrl::ComPtr<xaml_controls::IControlProtected> spFlyoutPresenterAsControlProtected;
    wrl::ComPtr<xaml::IDependencyObject> spHighlightRectangleAsDo;
    wrl::ComPtr<xaml::IUIElement> spHighlightRectangleAsUIE;
    wrl::ComPtr<xaml::IFrameworkElement> spHighlightRectangleAsFE;
    wrl::ComPtr<xaml::Media::IGeneralTransform> spTransformFromPresenterToHighlight;
    wrl::ComPtr<xaml::Media::IGeneralTransform> spTransformFromTargetToWindow;
    DOUBLE width = 0.0;
    DOUBLE height = 0.0;
    wf::Point targetPoint = { 0, 0 };
    xaml::FlowDirection flowDirection = xaml::FlowDirection_LeftToRight;

    IFCPTR(pTargetElement);
    IFCPTR(pFlyoutPresenter);
    IFCPTR(pPoint);

    IFC(spTargetAsFE.As(&spTargetAsUIE));
    IFC(spFlyoutPresenterAsControl.As(&spFlyoutPresenterAsUIE));
    IFC(spFlyoutPresenterAsControl.As(&spFlyoutPresenterAsControlProtected));

    //Calculate the correct targetPoint to show the DatePickerFlyout.
    //We want to choose a point such that the HighlightRect template part is centered over the target element.

    IFC(spFlyoutPresenterAsControlProtected->GetTemplateChild(
        wrl_wrappers::HStringReference(L"HighlightRect").Get(),
        &spHighlightRectangleAsDo));
    if (spHighlightRectangleAsDo)
    {
        IGNOREHR(spHighlightRectangleAsDo.As(&spHighlightRectangleAsUIE));
        IGNOREHR(spHighlightRectangleAsDo.As(&spHighlightRectangleAsFE));
    }

    if (spHighlightRectangleAsUIE)
    {
        IFC(spFlyoutPresenterAsUIE->TransformToVisual(spHighlightRectangleAsUIE.Get(), &spTransformFromPresenterToHighlight));
        IFC(spTransformFromPresenterToHighlight->TransformPoint(targetPoint, &targetPoint));
        IFC(spHighlightRectangleAsFE->get_ActualWidth(&width));
        IFC(spHighlightRectangleAsFE->get_ActualHeight(&height));
        targetPoint.X -= static_cast<float>(width / 2);
        targetPoint.Y -= static_cast<float>(height / 2);
    }

    IFC(spTargetAsUIE->TransformToVisual(nullptr, &spTransformFromTargetToWindow));
    IFC(spTransformFromTargetToWindow->TransformPoint(targetPoint, &targetPoint));

    IFC(spTargetAsFE->get_ActualWidth(&width));
    IFC(spTargetAsFE->get_ActualHeight(&height));

    IFC(spTargetAsFE.Get()->get_FlowDirection(&flowDirection));
    targetPoint.X = (flowDirection == FlowDirection_LeftToRight) ?
        targetPoint.X + static_cast<float>(width / 2) :
        targetPoint.X - static_cast<float>(width / 2);
    targetPoint.Y += static_cast<float>(height / 2);

    *pPoint = targetPoint;

Cleanup:
    RRETURN(hr);
}

_Check_return_ HRESULT DateTimePickerFlyoutHelper::ShouldInvertKeyDirection(_In_ IFrameworkElement* contentPanel, _Out_ BOOLEAN* invert)
{
    xaml::FlowDirection flowDirection = xaml::FlowDirection_LeftToRight;
    if (contentPanel)
    {
        IFC_RETURN(contentPanel->get_FlowDirection(&flowDirection));
    }
    *invert = flowDirection == FlowDirection_RightToLeft;
    return S_OK;
}

bool DateTimePickerFlyoutHelper::ShouldFirstToThirdDirection(wsy::VirtualKey key, BOOLEAN invert)
{
    return (key == wsy::VirtualKey_Left && !invert) || (key == wsy::VirtualKey_Right && invert);
}

bool DateTimePickerFlyoutHelper::ShouldThirdToFirstDirection(wsy::VirtualKey key, BOOLEAN invert)
{
    return (key == wsy::VirtualKey_Left && invert) || (key == wsy::VirtualKey_Right && !invert);
}

_Check_return_ HRESULT DateTimePickerFlyoutHelper::OnKeyDownImpl(
    _In_ xaml_input::IKeyRoutedEventArgs* pEventArgs,
    _In_ xaml_controls::IControl* tpFirstPickerAsControl,
    _In_ xaml_controls::IControl* tpSecondPickerAsControl,
    _In_ xaml_controls::IControl* tpThirdPickerAsControl,
    _In_ IFrameworkElement* tpContentPanel)
{
    BOOLEAN handled = FALSE;
    wsy::VirtualKey key = wsy::VirtualKey_None;

    IFC_RETURN(pEventArgs->get_Handled(&handled));
    if (handled)
    {
        return S_OK;
    }

    IFC_RETURN(pEventArgs->get_Key(&key));

    if (key == wsy::VirtualKey_Left || key == wsy::VirtualKey_Right)
    {
        xaml::FocusState firstPickerFocusState = xaml::FocusState_Unfocused;
        xaml::FocusState secondPickerFocusState = xaml::FocusState_Unfocused;
        xaml::FocusState thirdPickerFocusState = xaml::FocusState_Unfocused;
        wrl::ComPtr<xaml::IUIElement> tpFirstPickerAsElement;
        wrl::ComPtr<xaml::IUIElement> tpSecondPickerAsElement;
        wrl::ComPtr<xaml::IUIElement> tpThirdPickerAsElement;
        BOOLEAN focusChanged = false;

        if (tpFirstPickerAsControl)
        {
            IFC_RETURN(tpFirstPickerAsControl->QueryInterface(IID_PPV_ARGS(&tpFirstPickerAsElement)));
            IFC_RETURN(tpFirstPickerAsElement->get_FocusState(&firstPickerFocusState));
        }

        if (tpSecondPickerAsControl)
        {
            IFC_RETURN(tpSecondPickerAsControl->QueryInterface(IID_PPV_ARGS(&tpSecondPickerAsElement)));
            IFC_RETURN(tpSecondPickerAsElement->get_FocusState(&secondPickerFocusState));
        }

        if (tpThirdPickerAsControl)
        {
            IFC_RETURN(tpThirdPickerAsControl->QueryInterface(IID_PPV_ARGS(&tpThirdPickerAsElement)));
            IFC_RETURN(tpThirdPickerAsElement->get_FocusState(&thirdPickerFocusState));
        }

        // In RTL, Grid 0 is on the right side. so visual effect from left to right is thirdPicker-secondPicker-firstPicker.
        // So we need to invert the key direction before it's handled: if left key is pressed, it's FirstToThirdDirection;
        // if right key is pressed, it's ThirdToFirstDirection

        BOOLEAN invert = false;
        IFC_RETURN(DateTimePickerFlyoutHelper::ShouldInvertKeyDirection(tpContentPanel, &invert));

        bool shouldFirstToThirdDirection = DateTimePickerFlyoutHelper::ShouldFirstToThirdDirection(key, invert);
        bool shouldThirdToFirstDirection = DateTimePickerFlyoutHelper::ShouldThirdToFirstDirection(key, invert);

        if (shouldFirstToThirdDirection)
        {
            if (secondPickerFocusState != xaml::FocusState_Unfocused)
            {
                if (tpFirstPickerAsElement)
                {
                    IFC_RETURN(tpFirstPickerAsElement->Focus(xaml::FocusState_Keyboard, &focusChanged));
                }
            }
            else if (thirdPickerFocusState != xaml::FocusState_Unfocused)
            {
                if (tpSecondPickerAsElement)
                {
                    IFC_RETURN(tpSecondPickerAsElement->Focus(xaml::FocusState_Keyboard, &focusChanged));
                }
                else if (tpFirstPickerAsElement)
                {
                    IFC_RETURN(tpFirstPickerAsElement->Focus(xaml::FocusState_Keyboard, &focusChanged));
                }
            }
        }
        else if (shouldThirdToFirstDirection)
        {
            if (firstPickerFocusState != xaml::FocusState_Unfocused)
            {
                if (tpSecondPickerAsElement)
                {
                    IFC_RETURN(tpSecondPickerAsElement->Focus(xaml::FocusState_Keyboard, &focusChanged));
                }
                else if (tpThirdPickerAsElement)
                {
                    IFC_RETURN(tpThirdPickerAsElement->Focus(xaml::FocusState_Keyboard, &focusChanged));
                }
            }
            else if (secondPickerFocusState != xaml::FocusState_Unfocused)
            {
                if (tpThirdPickerAsElement)
                {
                    IFC_RETURN(tpThirdPickerAsElement->Focus(xaml::FocusState_Keyboard, &focusChanged));
                }
            }
        }

        IFC_RETURN(pEventArgs->put_Handled(!!focusChanged));
    }

    return S_OK;
}

} } } } XAML_ABI_NAMESPACE_END
