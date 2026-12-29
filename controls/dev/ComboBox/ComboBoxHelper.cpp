// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include <pch.h>
#include <common.h>
#include "ComboBoxHelper.h"
#include "CornerRadiusFilterConverter.h"
#include "ResourceAccessor.h"

static constexpr auto c_popupBorderName = L"PopupBorder"sv;
static constexpr auto c_popupBackdropName = L"PopupBackdrop"sv;
static constexpr auto c_editableTextName = L"EditableText"sv;
static constexpr auto c_overlayCornerRadiusKey = L"OverlayCornerRadius"sv;
GlobalDependencyProperty ComboBoxHelper::s_DropDownEventRevokersProperty{ nullptr };

ComboBoxHelper::ComboBoxHelper()
{
    EnsureProperties();
}

void ComboBoxHelper::EnsureProperties()
{
    if (!s_DropDownEventRevokersProperty)
    {
        s_DropDownEventRevokersProperty =
            InitializeDependencyProperty(
                L"DropDownEventRevokers",
                winrt::name_of<winrt::IInspectable>(),
                winrt::name_of<winrt::ComboBoxHelper>(),
                true /* isAttached */,
                ValueHelper<winrt::IInspectable>::BoxedDefaultValue(),
                nullptr);
    }

    ComboBoxHelperProperties::EnsureProperties();
}

void ComboBoxHelper::ClearProperties()
{
    s_DropDownEventRevokersProperty = nullptr;
    ComboBoxHelperProperties::ClearProperties();
}


// Normal ComboBox and editable ComboBox have different CornerRadius behaviors.
// Xaml is not lifted yet when we implementing this feature so we don't have access to ComboBox code.
// Creating this attached property to help us plug in some extra logic without touching the actual ComboBox code.
void ComboBoxHelper::OnKeepInteriorCornersSquarePropertyChanged(
    const winrt::DependencyObject& sender,
    const winrt::DependencyPropertyChangedEventArgs& args)
{
    if (auto comboBox = sender.try_as<winrt::ComboBox>())
    {
        bool shouldMonitorDropDownState = unbox_value<bool>(args.NewValue());
        if (shouldMonitorDropDownState)
        {
            auto revokersInspectable = winrt::make<ComboBoxDropDownEventRevokers>();
            auto revokers = revokersInspectable.as<ComboBoxDropDownEventRevokers>();

            revokers->m_dropDownOpenedRevoker = comboBox.DropDownOpened(winrt::auto_revoke, ComboBoxHelper::OnDropDownOpened);
            revokers->m_dropDownClosedRevoker = comboBox.DropDownClosed(winrt::auto_revoke, ComboBoxHelper::OnDropDownClosed);

            comboBox.SetValue(DropDownEventRevokersProperty(), revokersInspectable);
        }
        else
        {
            comboBox.SetValue(DropDownEventRevokersProperty(), nullptr);
            // Nothing updates the backdrop from here on, so don't leave it over a brush that changes later.
            if (auto popupBackdrop = GetTemplateChildT<winrt::SystemBackdropElement>(c_popupBackdropName, comboBox))
            {
                popupBackdrop.Visibility(winrt::Visibility::Collapsed);
            }
        }
    }
}

void ComboBoxHelper::OnDropDownOpened(const winrt::IInspectable& sender, const winrt::IInspectable& args)
{
    auto comboBox = sender.as<winrt::ComboBox>();
    auto popupBorder = GetTemplateChildT<winrt::Border>(c_popupBorderName, comboBox);
    auto popupBackdrop = GetTemplateChildT<winrt::SystemBackdropElement>(c_popupBackdropName, comboBox);
    // There are no revokers if an earlier DropDownOpened handler turned KeepInteriorCornersSquare off.
    auto revokers = comboBox.GetValue(DropDownEventRevokersProperty()).try_as<ComboBoxDropDownEventRevokers>();
    if (popupBorder && popupBackdrop && revokers)
    {
        UpdateBackdropVisibility(comboBox);
        // The app can change PopupBorder's Background while the dropdown is open. A theme or high contrast change updates it
        // before Tag, so watch both.
        winrt::DependencyPropertyChangedCallback onBrushChanged{ [weakComboBox = winrt::make_weak(comboBox)](auto const&, auto const&)
        {
            if (auto comboBox = weakComboBox.get())
            {
                UpdateBackdropVisibility(comboBox);
            }
        } };
        revokers->m_popupBorderBackgroundChangedRevoker = RegisterPropertyChanged(popupBorder, winrt::Border::BackgroundProperty(), onBrushChanged);
        revokers->m_backdropTagChangedRevoker = RegisterPropertyChanged(popupBackdrop, winrt::FrameworkElement::TagProperty(), onBrushChanged);
    }

    // We need to know whether the dropDown opens above or below the ComboBox in order to update corner radius correctly.
    // Sometimes TransformToPoint value is incorrect because popup is not fully opened when this function gets called.
    // Use dispatcher to make sure we get correct VerticalOffset.
    if(auto dispatcherQueue = winrt::DispatcherQueue::GetForCurrentThread())
    {
        (void)dispatcherQueue.TryEnqueue(winrt::DispatcherQueueHandler([comboBox]()
        {
            UpdateCornerRadius(comboBox, /*IsDropDownOpen=*/true);
        }));
    }
}

void ComboBoxHelper::OnDropDownClosed(const winrt::IInspectable& sender, const winrt::IInspectable& args)
{
    auto comboBox = sender.as<winrt::ComboBox>();
    UpdateCornerRadius(comboBox, /*IsDropDownOpen=*/false);
}

// Shows PopupBackdrop only while PopupBorder draws the default brush, which PopupBackdrop has in its Tag. Any other brush,
// such as an app's or high contrast's, stays visible.
void ComboBoxHelper::UpdateBackdropVisibility(const winrt::ComboBox& comboBox)
{
    auto popupBorder = GetTemplateChildT<winrt::Border>(c_popupBorderName, comboBox);
    auto popupBackdrop = GetTemplateChildT<winrt::SystemBackdropElement>(c_popupBackdropName, comboBox);
    if (popupBorder && popupBackdrop)
    {
        const bool isDefaultBrush = popupBorder.Background() == popupBackdrop.Tag();
        popupBackdrop.Visibility(isDefaultBrush ? winrt::Visibility::Visible : winrt::Visibility::Collapsed);
    }
}

void ComboBoxHelper::UpdateCornerRadius(const winrt::ComboBox& comboBox, bool isDropDownOpen)
{
    if (comboBox.IsEditable())
    {
        auto popupRadius = unbox_value<winrt::CornerRadius>(ResourceAccessor::ResourceLookup(comboBox, box_value(c_overlayCornerRadiusKey)));

        auto textBoxRadius = comboBox.CornerRadius();

        if (isDropDownOpen)
        {
            const bool isOpenDown = IsPopupOpenDown(comboBox);
            auto cornerRadiusConverter = winrt::make_self<CornerRadiusFilterConverter>();

            const auto popupRadiusFilter = isOpenDown ? winrt::CornerRadiusFilterKind::Bottom : winrt::CornerRadiusFilterKind::Top;
            popupRadius = cornerRadiusConverter->Convert(popupRadius, popupRadiusFilter);

            const auto textBoxRadiusFilter = isOpenDown ? winrt::CornerRadiusFilterKind::Top : winrt::CornerRadiusFilterKind::Bottom;
            textBoxRadius = cornerRadiusConverter->Convert(textBoxRadius, textBoxRadiusFilter);
        }

        const auto controlProtected = comboBox.as<winrt::IControlProtected>();
        if (auto popupBorder = GetTemplateChildT<winrt::Border>(c_popupBorderName, controlProtected))
        {
            popupBorder.CornerRadius(popupRadius);
        }

        if (auto popupBackdrop = GetTemplateChildT<winrt::SystemBackdropElement>(c_popupBackdropName, controlProtected))
        {
            popupBackdrop.CornerRadius(popupRadius);
        }

        if (auto textBox = GetTemplateChildT<winrt::TextBox>(c_editableTextName, controlProtected))
        {
            textBox.CornerRadius(textBoxRadius);
        }
    }
}

bool ComboBoxHelper::IsPopupOpenDown(const winrt::ComboBox& comboBox)
{
    double verticalOffset = 0;
    const auto controlProtected = comboBox.as<winrt::IControlProtected>();
    if (auto popupBorder = GetTemplateChildT<winrt::Border>(c_popupBorderName, controlProtected))
    {
        if (auto textBox = GetTemplateChildT<winrt::TextBox>(c_editableTextName, controlProtected))
        {
            const auto transform = popupBorder.TransformToVisual(textBox);
            const auto popupTop = transform.TransformPoint(winrt::Point(0, 0));
            verticalOffset = popupTop.Y;
        }
    }
    return verticalOffset > 0;
}
