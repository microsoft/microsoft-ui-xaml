// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include <pch.h>
#include <common.h>
#include "AutoSuggestBoxHelper.h"
#include "CornerRadiusFilterConverter.h"
#include "ResourceAccessor.h"
#include "SharedHelpers.h"

static constexpr auto c_popupName = L"SuggestionsPopup"sv;
static constexpr auto c_upwardTransformName = L"UpwardTransform"sv;
static constexpr auto c_popupBorderName = L"SuggestionsContainer"sv;
static constexpr auto c_textBoxName = L"TextBox"sv;
static constexpr auto c_overlayCornerRadiusKey = L"OverlayCornerRadius"sv;
GlobalDependencyProperty AutoSuggestBoxHelper::s_AutoSuggestEventRevokersProperty{ nullptr };

AutoSuggestBoxHelper::AutoSuggestBoxHelper()
{
    EnsureProperties();
}

void AutoSuggestBoxHelper::EnsureProperties()
{
    if (!s_AutoSuggestEventRevokersProperty)
    {
        s_AutoSuggestEventRevokersProperty =
            InitializeDependencyProperty(
                L"AutoSuggestEventRevokers",
                winrt::name_of<winrt::IInspectable>(),
                winrt::name_of<winrt::AutoSuggestBoxHelper>(),
                true /* isAttached */,
                ValueHelper<winrt::IInspectable>::BoxedDefaultValue(),
                nullptr);
    }

    AutoSuggestBoxHelperProperties::EnsureProperties();
}

void AutoSuggestBoxHelper::ClearProperties()
{
    s_AutoSuggestEventRevokersProperty = nullptr;
    AutoSuggestBoxHelperProperties::ClearProperties();
}


// The corner radius needs to be updated dynamically depending on whether the suggestion list is opening up or down.
// Xaml is not lifted yet when we implementing this feature so we don't have access to AutoSuggestBox code.
// Creating this attached property to help us plug in some extra logic without touching the actual code.
void AutoSuggestBoxHelper::OnKeepInteriorCornersSquarePropertyChanged(
    const winrt::DependencyObject& sender,
    const winrt::DependencyPropertyChangedEventArgs& args)
{
    if (auto autoSuggestBox = sender.try_as<winrt::AutoSuggestBox>())
    {
        bool shouldMonitorAutoSuggestEvents = unbox_value<bool>(args.NewValue());
        if (shouldMonitorAutoSuggestEvents)
        {
            auto revokersInspectable = winrt::make<AutoSuggestEventRevokers>();
            auto revokers = revokersInspectable.as<AutoSuggestEventRevokers>();

            revokers->m_autoSuggestBoxLoadedRevoker = autoSuggestBox.Loaded(winrt::auto_revoke, AutoSuggestBoxHelper::OnAutoSuggestBoxLoaded);
            autoSuggestBox.SetValue(AutoSuggestEventRevokersProperty(), revokersInspectable);
        }
        else
        {
            autoSuggestBox.SetValue(AutoSuggestEventRevokersProperty(), nullptr);
        }
    }
}

void AutoSuggestBoxHelper::OnAutoSuggestBoxLoaded(const winrt::IInspectable& sender, const winrt::IInspectable& args)
{
    auto autoSuggestBox = sender.as<winrt::AutoSuggestBox>();
    auto revokers = autoSuggestBox.GetValue(AutoSuggestEventRevokersProperty()).try_as<AutoSuggestEventRevokers>();
    const auto controlProtected = autoSuggestBox.as<winrt::IControlProtected>();
    auto popup = GetTemplateChildT<winrt::Popup>(c_popupName, controlProtected);
    if (!revokers || (popup && revokers->m_popup.get() == popup))
    {
        return;
    }

    revokers->m_popupOffsetChangedRevoker.revoke();
    revokers->m_popupOpenedRevoker.revoke();
    revokers->m_popupClosedRevoker.revoke();
    revokers->m_popup = nullptr;

    if (!popup)
    {
        return;
    }

    auto autoSuggestBoxWeakRef = winrt::make_weak(autoSuggestBox);
    auto popupWeakRef = winrt::make_weak(popup);
    revokers->m_popup = popupWeakRef;

    const auto updateAfterPlacement = [autoSuggestBoxWeakRef, popupWeakRef]()
    {
        if (auto popup = popupWeakRef.get(); popup && popup.IsOpen())
        {
            // Opened and offset callbacks can run before the popup applies its new position.
            SharedHelpers::QueueCallbackForCompositionRendering([autoSuggestBoxWeakRef, popupWeakRef]()
            {
                auto autoSuggestBox = autoSuggestBoxWeakRef.get();
                auto popup = popupWeakRef.get();
                if (autoSuggestBox && autoSuggestBox.IsLoaded() && popup && popup.IsOpen() &&
                    GetKeepInteriorCornersSquare(autoSuggestBox) &&
                    popup == GetTemplateChildT<winrt::Popup>(c_popupName, autoSuggestBox.as<winrt::IControlProtected>()))
                {
                    UpdateCornerRadius(autoSuggestBox, /*isPopupOpen=*/true);
                }
            });
        }
    };

    revokers->m_popupOpenedRevoker = popup.Opened(winrt::auto_revoke,
        [autoSuggestBoxWeakRef, updateAfterPlacement](const winrt::IInspectable&, const winrt::IInspectable&)
        {
            if (auto autoSuggestBox = autoSuggestBoxWeakRef.get())
            {
                UpdateCornerRadius(autoSuggestBox, /*isPopupOpen=*/true);
                updateAfterPlacement();
            }
        });

    revokers->m_popupClosedRevoker = popup.Closed(winrt::auto_revoke,
        [autoSuggestBoxWeakRef](const winrt::IInspectable&, const winrt::IInspectable&)
        {
            if (auto autoSuggestBox = autoSuggestBoxWeakRef.get())
            {
                UpdateCornerRadius(autoSuggestBox, /*isPopupOpen=*/false);
            }
        });

    const winrt::DependencyPropertyChangedCallback onOffsetChanged =
        [updateAfterPlacement](const winrt::DependencyObject&, const winrt::DependencyProperty&)
        {
            updateAfterPlacement();
        };

    // The placement code writes to the transform when that template part is present.
    if (auto transform = GetTemplateChildT<winrt::TranslateTransform>(c_upwardTransformName, controlProtected))
    {
        revokers->m_popupOffsetChangedRevoker = RegisterPropertyChanged(transform, winrt::TranslateTransform::YProperty(), onOffsetChanged);
    }
    else
    {
        revokers->m_popupOffsetChangedRevoker = RegisterPropertyChanged(popup, winrt::Popup::VerticalOffsetProperty(), onOffsetChanged);
    }
}

void AutoSuggestBoxHelper::UpdateCornerRadius(const winrt::AutoSuggestBox& autoSuggestBox, bool isPopupOpen)
{
    auto popupRadius = unbox_value<winrt::CornerRadius>(ResourceAccessor::ResourceLookup(autoSuggestBox, box_value(c_overlayCornerRadiusKey)));

    auto textBoxRadius = autoSuggestBox.CornerRadius();

    if (isPopupOpen)
    {
        auto const isOpenDown = IsPopupOpenDown(autoSuggestBox);
        auto cornerRadiusConverter = winrt::make_self<CornerRadiusFilterConverter>();

        const auto popupRadiusFilter = isOpenDown ? winrt::CornerRadiusFilterKind::Bottom : winrt::CornerRadiusFilterKind::Top;
        popupRadius = cornerRadiusConverter->Convert(popupRadius, popupRadiusFilter);

        const auto textBoxRadiusFilter = isOpenDown ? winrt::CornerRadiusFilterKind::Top : winrt::CornerRadiusFilterKind::Bottom;
        textBoxRadius = cornerRadiusConverter->Convert(textBoxRadius, textBoxRadiusFilter);
    }

    auto areCornerRadiusEqual = [](const winrt::CornerRadius& c1, const winrt::CornerRadius& c2)
    {
        return c1.TopLeft == c2.TopLeft &&
               c1.TopRight == c2.TopRight &&
               c1.BottomRight == c2.BottomRight &&
               c1.BottomLeft == c2.BottomLeft;
    };

    const auto controlProtected = autoSuggestBox.as<winrt::IControlProtected>();
    if (auto popupBorder = GetTemplateChildT<winrt::Border>(c_popupBorderName, controlProtected))
    {
        if (!areCornerRadiusEqual(popupBorder.CornerRadius(), popupRadius))
        {
            popupBorder.CornerRadius(popupRadius);
        }
    }

    if (auto textBox = GetTemplateChildT<winrt::TextBox>(c_textBoxName, controlProtected))
    {
        if (!areCornerRadiusEqual(textBox.CornerRadius(), textBoxRadius))
        {
            textBox.CornerRadius(textBoxRadius);
        }
    }
}

bool AutoSuggestBoxHelper::IsPopupOpenDown(const winrt::AutoSuggestBox& autoSuggestBox)
{
    double verticalOffset = 0;
    const auto controlProtected = autoSuggestBox.as<winrt::IControlProtected>();
    if (auto popupBorder = GetTemplateChildT<winrt::Border>(c_popupBorderName, controlProtected))
    {
        if (auto textBox = GetTemplateChildT<winrt::TextBox>(c_textBoxName, controlProtected))
        {
            const auto transform = popupBorder.TransformToVisual(textBox);
            const auto popupTop = transform.TransformPoint(winrt::Point(0, 0));
            verticalOffset = popupTop.Y;
        }
    }
    return verticalOffset >= 0;
}
