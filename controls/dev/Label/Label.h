// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "pch.h"
#include "common.h"

#include "Label.g.h"
#include "Label.properties.h"

class Label :
    public ReferenceTracker<Label, winrt::implementation::LabelT>,
    public LabelProperties
{
public:
    Label();
    ~Label() {}

    // IFrameworkElement
    void OnApplyTemplate();

    // IContentControlOverrides
    void OnContentChanged(winrt::IInspectable const& oldContent, winrt::IInspectable const& newContent);
    void OnContentTemplateChanged(winrt::DataTemplate const& oldContentTemplate, winrt::DataTemplate const& newContentTemplate);
    void OnContentTemplateSelectorChanged(winrt::DataTemplateSelector const& oldContentTemplateSelector, winrt::DataTemplateSelector const& newContentTemplateSelector);

    void OnPropertyChanged(winrt::DependencyPropertyChangedEventArgs const& args);

private:
    struct ParsedMnemonic
    {
        std::wstring displayText;
        wchar_t accessKey{ 0 };
        size_t accessKeyIndex{ std::wstring::npos };
    };

    static ParsedMnemonic ParseMnemonicText(std::wstring_view text);

    void UpdateContentPresentation();
    void UpdateAccessKey(wchar_t accessKeyChar);
    void UpdateVisualState(bool useTransitions);

    void OnAccessKeyInvoked(winrt::UIElement const& sender, winrt::AccessKeyInvokedEventArgs const& args);
    void OnIsEnabledChanged(winrt::IInspectable const& sender, winrt::DependencyPropertyChangedEventArgs const& args);

    tracker_ref<winrt::TextBlock> m_accessTextBlock{ this };
    tracker_ref<winrt::ContentPresenter> m_contentPresenter{ this };

    winrt::UIElement::AccessKeyInvoked_revoker m_accessKeyInvokedRevoker{};
    winrt::Control::IsEnabledChanged_revoker m_isEnabledChangedRevoker{};

    winrt::hstring m_autoAccessKey{};
};
