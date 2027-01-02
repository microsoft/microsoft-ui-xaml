// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <optional>
#include <RatingItemInfo.h>

#include "RatingControl.g.h"
#include "RatingControl.properties.h"
#include "DispatcherHelper.h"

enum class RatingControlStates
{
    Disabled = 0,
    Set = 1,
    PointerOverSet = 2,
    PointerOverPlaceholder = 3, // Also functions as the pointer over unset state at the moment
    Placeholder = 4,
    Unset = 5,
    Null = 6
};

enum class RatingInfoType
{
    None,
    Font,
    Image
};

class RatingControl :
    public ReferenceTracker<RatingControl, winrt::implementation::RatingControlT>,
    public RatingControlProperties
{
public:
    RatingControl();
    ~RatingControl();

    // IFrameworkElementOverrides
    void OnApplyTemplate();

    // Property changed handler.
    void OnPropertyChanged(const winrt::DependencyPropertyChangedEventArgs& args);

public:
    // IUIElement / IUIElementOverridesHelper
    winrt::AutomationPeer OnCreateAutomationPeer();

private:
    // Methods that control rendering
    void StampOutRatingItems();
    void ReRenderCaption();
    void UpdateRatingItemsAppearance();
    void ResetControlSize();

    // Methods that handle data
    void ChangeRatingBy(double increase, bool originatedFromMouse);
    void SetRatingTo(double newRating, bool originatedFromMouse);

    // Custom DependencyProperty changed event handlers
    void OnCaptionChanged(const winrt::DependencyPropertyChangedEventArgs& args);
    void OnFontFamilyChanged(const winrt::DependencyObject& sender, const winrt::DependencyProperty& args);
    void OnInitialSetValueChanged(const winrt::DependencyPropertyChangedEventArgs& args);
    void OnIsClearEnabledChanged(const winrt::DependencyPropertyChangedEventArgs& args);
    void OnIsReadOnlyChanged(const winrt::DependencyPropertyChangedEventArgs& args);
    void OnItemInfoChanged(const winrt::DependencyPropertyChangedEventArgs& args);
    void OnMaxRatingChanged(const winrt::DependencyPropertyChangedEventArgs& args);
    void OnPlaceholderValueChanged(const winrt::DependencyPropertyChangedEventArgs& args);
    void OnValueChanged(const winrt::DependencyPropertyChangedEventArgs& args);

    void OnIsEnabledChanged(const winrt::IInspectable& sender, const winrt::DependencyPropertyChangedEventArgs& args);

    // Internal event handlers:
    void OnCaptionSizeChanged(const winrt::IInspectable& sender, const winrt::SizeChangedEventArgs& args);
    void OnPointerCancelledBackgroundStackPanel(const winrt::IInspectable& sender, const winrt::PointerRoutedEventArgs& args);
    void OnPointerCaptureLostBackgroundStackPanel(const winrt::IInspectable& sender, const winrt::PointerRoutedEventArgs& args);
    void OnPointerMovedOverBackgroundStackPanel(const winrt::IInspectable& sender, const winrt::PointerRoutedEventArgs& args);
    void OnPointerEnteredBackgroundStackPanel(const winrt::IInspectable& sender, const winrt::PointerRoutedEventArgs& args);
    void OnPointerExitedBackgroundStackPanel(const winrt::IInspectable& sender, const winrt::PointerRoutedEventArgs& args);
    void PointerExitedImpl(const winrt::PointerRoutedEventArgs& args, bool resetScaleAnimation = true);
    void OnPointerPressedBackgroundStackPanel(const winrt::IInspectable& sender, const winrt::PointerRoutedEventArgs& args);
    void OnPointerReleasedBackgroundStackPanel(const winrt::IInspectable& sender, const winrt::PointerRoutedEventArgs& args);

    // Layout calculation helpers, and animations
    double CalculateTotalRatingControlWidth();
    double CalculateStarCenter(int starIndex);
    double CalculateActualRatingWidth();
    void ApplyScaleExpressionAnimation(const winrt::UIElement& uiElement, int starIndex);
    void PopulateStackPanelWithItems(wstring_view templateName, const winrt::StackPanel& stackPanel, RatingControlStates state);
    bool CustomizeRatingItem(const winrt::UIElement& ui, RatingControlStates type, std::optional<uint64_t> appearanceGeneration = std::nullopt);
    void CustomizeStackPanel(const winrt::StackPanel& stackPanel, RatingControlStates state);
    void UpdateStackPanelTranslations();
    void OnSizeChanged(const winrt::IInspectable& sender, const winrt::SizeChangedEventArgs& args);
    inline bool IsItemInfoPresentAndFontInfo()
    {
        return m_infoType == RatingInfoType::Font;
    };
    inline bool IsItemInfoPresentAndImageInfo()
    {
        return m_infoType == RatingInfoType::Image;
    };

    winrt::hstring GetAppropriateGlyph(RatingControlStates type);
    winrt::hstring GetNextGlyphIfNull(winrt::hstring glyph, RatingControlStates fallbackType = RatingControlStates::Set);
    winrt::ImageSource GetAppropriateImageSource(RatingControlStates type);
    winrt::ImageSource GetNextImageIfNull(winrt::ImageSource image, RatingControlStates fallbackType = RatingControlStates::Set);

public:
    // IControlOverrides / IControlOverridesHelper
    void OnKeyDown(winrt::KeyRoutedEventArgs const& e);

    // IControlOverrides6 / IControlOverrides6Helper
    void OnPreviewKeyDown(winrt::KeyRoutedEventArgs const& e);
    void OnPreviewKeyUp(winrt::KeyRoutedEventArgs const& e);

private:
    void OnFocusEngaged(const winrt::Control& sender, const winrt::FocusEngagedEventArgs& args);
    void OnFocusDisengaged(const winrt::Control& sender, const winrt::FocusDisengagedEventArgs& args);

    void EnterGamepadEngagementMode();
    void ExitGamepadEngagementMode();

    void RecycleEvents(bool useSafeGet = false);

    double CoerceValueBetweenMinAndMax(double value);
    double CoercePlaceholderValueBetweenMinAndMax(double value);

    float RenderingRatingFontSize();
    float ActualRatingFontSize();
    double ItemSpacing();

    void EnsureResourcesLoaded();

    // Private members
    tracker_ref<winrt::StackPanel> m_captionStackPanel{ this };
    tracker_ref<winrt::TextBlock> m_captionTextBlock{ this };

    winrt::CompositionPropertySet m_sharedPointerPropertySet{ nullptr };

    tracker_ref<winrt::StackPanel> m_backgroundStackPanel{ this };
    tracker_ref<winrt::StackPanel> m_foregroundStackPanel{ this };

    tracker_ref<winrt::TranslateTransform> m_backgroundStackPanelTranslateTransform{ this };
    tracker_ref<winrt::TranslateTransform> m_foregroundStackPanelTranslateTransform{ this };

    bool m_isPointerOver{ false };
    bool m_isPointerDown{ false };
    bool m_hasPointerCapture{ false };
    double m_mousePercentage{ 0.0 };
    double m_firstItemOffset{ 0.0 };

    RatingInfoType m_infoType{ RatingInfoType::None };

    // Holds the value of the Rating control at the moment of engagement,
    // used to handle cancel-disengagements where we reset the value.
    double m_preEngagementValue{ 0.0 };
    bool m_disengagedWithA{ false };
    bool m_shouldDiscardValue{ true };

    winrt::event_token m_pointerCancelledToken{};
    winrt::event_token m_pointerCaptureLostToken{};
    winrt::event_token m_pointerMovedToken{};
    winrt::event_token m_pointerEnteredToken{};
    winrt::event_token m_pointerExitedToken{};
    winrt::event_token m_pointerPressedToken{};
    winrt::event_token m_pointerReleasedToken{};
    winrt::event_token m_captionSizeChangedToken{};
    winrt::event_token m_fontFamilyChangedToken{};
    winrt::FrameworkElement::SizeChanged_revoker m_sizeChangedRevoker{};
    uint64_t m_stampGeneration{ 0 };
    uint64_t m_appearanceGeneration{ 0 };

    DispatcherHelper m_dispatcherHelper{ *this };

    const double c_defaultFontSizeForRendering{ 32.0 };
    const double c_defaultItemSpacing{ 8.0 };
    const double c_defaultCaptionTopMargin{ -6.0 };

    bool m_resourcesLoaded{ false };
    double m_fontSizeForRendering{ c_defaultFontSizeForRendering };
    double m_itemSpacing{ c_defaultItemSpacing };
    double m_captionTopMargin{ c_defaultCaptionTopMargin };

    double m_scaledFontSizeForRendering{ -1.0 };
};
