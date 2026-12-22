// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "Label.h"
#include "RuntimeProfiler.h"

static constexpr std::wstring_view c_accessTextBlockName{ L"AccessTextBlock"sv };
static constexpr std::wstring_view c_contentPresenterName{ L"ContentPresenter"sv };

Label::Label()
{
    __RP_Marker_ClassById(RuntimeProfiler::ProfId_Label);

    SetDefaultStyleKey(this);

    m_accessKeyInvokedRevoker = AccessKeyInvoked(winrt::auto_revoke, { this, &Label::OnAccessKeyInvoked });
    m_isEnabledChangedRevoker = IsEnabledChanged(winrt::auto_revoke, { this, &Label::OnIsEnabledChanged });
}

void Label::OnApplyTemplate()
{
    __super::OnApplyTemplate();

    winrt::IControlProtected controlProtected{ *this };
    m_accessTextBlock.set(GetTemplateChildT<winrt::TextBlock>(c_accessTextBlockName, controlProtected));
    m_contentPresenter.set(GetTemplateChildT<winrt::ContentPresenter>(c_contentPresenterName, controlProtected));

    UpdateContentPresentation();
    UpdateVisualState(false /* useTransitions */);
}

void Label::OnContentChanged(winrt::IInspectable const& oldContent, winrt::IInspectable const& newContent)
{
    __super::OnContentChanged(oldContent, newContent);
    UpdateContentPresentation();
}

void Label::OnContentTemplateChanged(winrt::DataTemplate const& oldContentTemplate, winrt::DataTemplate const& newContentTemplate)
{
    __super::OnContentTemplateChanged(oldContentTemplate, newContentTemplate);
    UpdateContentPresentation();
}

void Label::OnContentTemplateSelectorChanged(winrt::DataTemplateSelector const& oldContentTemplateSelector, winrt::DataTemplateSelector const& newContentTemplateSelector)
{
    __super::OnContentTemplateSelectorChanged(oldContentTemplateSelector, newContentTemplateSelector);
    UpdateContentPresentation();
}

void Label::OnPropertyChanged(winrt::DependencyPropertyChangedEventArgs const& args)
{
    auto const property = args.Property();
    if (property == s_TargetProperty)
    {
        if (auto const oldTarget = args.OldValue().try_as<winrt::UIElement>())
        {
            if (winrt::AutomationProperties::GetLabeledBy(oldTarget) == *this)
            {
                winrt::AutomationProperties::SetLabeledBy(oldTarget, nullptr);
            }
        }

        if (auto const newTarget = args.NewValue().try_as<winrt::UIElement>())
        {
            if (!winrt::AutomationProperties::GetLabeledBy(newTarget))
            {
                winrt::AutomationProperties::SetLabeledBy(newTarget, *this);
            }
        }
    }
}

Label::ParsedMnemonic Label::ParseMnemonicText(std::wstring_view text)
{
    ParsedMnemonic result{};
    result.displayText.reserve(text.size());

    bool hasMnemonic = false;
    for (size_t i = 0; i < text.size(); ++i)
    {
        if (text[i] == L'_')
        {
            if (i + 1 < text.size())
            {
                if (text[i + 1] == L'_')
                {
                    result.displayText.push_back(L'_');
                    ++i;
                }
                else if (!hasMnemonic)
                {
                    hasMnemonic = true;
                    result.accessKey = text[i + 1];
                    result.accessKeyIndex = result.displayText.size();
                    result.displayText.push_back(text[i + 1]);
                    ++i;
                }
                else
                {
                    result.displayText.push_back(L'_');
                }
            }
            else
            {
                result.displayText.push_back(L'_');
            }
        }
        else
        {
            result.displayText.push_back(text[i]);
        }
    }

    return result;
}

void Label::UpdateContentPresentation()
{
    auto const content = Content();
    auto const contentAsString = content ? content.try_as<winrt::IReference<winrt::hstring>>() : nullptr;
    auto const accessTextBlock = m_accessTextBlock.get();
    auto const contentPresenter = m_contentPresenter.get();

    if (contentAsString)
    {
        auto const rawText = contentAsString.Value();
        auto const parsed = ParseMnemonicText(rawText);
        UpdateAccessKey(parsed.accessKey);

        bool const useAccessTextBlock = accessTextBlock && !ContentTemplate() && !ContentTemplateSelector();
        if (useAccessTextBlock)
        {
            auto const inlines = accessTextBlock.Inlines();
            inlines.Clear();

            if (parsed.accessKeyIndex != std::wstring::npos && parsed.accessKeyIndex < parsed.displayText.size())
            {
                if (parsed.accessKeyIndex > 0)
                {
                    winrt::Run prefixRun;
                    prefixRun.Text(winrt::hstring(parsed.displayText.substr(0, parsed.accessKeyIndex)));
                    inlines.Append(prefixRun);
                }

                winrt::Underline mnemonicUnderline;
                winrt::Run mnemonicRun;
                mnemonicRun.Text(winrt::hstring(parsed.displayText.substr(parsed.accessKeyIndex, 1)));
                mnemonicUnderline.Inlines().Append(mnemonicRun);
                inlines.Append(mnemonicUnderline);

                if (parsed.accessKeyIndex + 1 < parsed.displayText.size())
                {
                    winrt::Run suffixRun;
                    suffixRun.Text(winrt::hstring(parsed.displayText.substr(parsed.accessKeyIndex + 1)));
                    inlines.Append(suffixRun);
                }
            }
            else if (!parsed.displayText.empty())
            {
                winrt::Run textRun;
                textRun.Text(winrt::hstring(parsed.displayText));
                inlines.Append(textRun);
            }

            accessTextBlock.Visibility(winrt::Visibility::Visible);
            if (contentPresenter)
            {
                contentPresenter.Visibility(winrt::Visibility::Collapsed);
            }
            return;
        }
    }
    else
    {
        UpdateAccessKey(0);
    }

    if (accessTextBlock)
    {
        accessTextBlock.Inlines().Clear();
        accessTextBlock.Visibility(winrt::Visibility::Collapsed);
    }

    if (contentPresenter)
    {
        contentPresenter.Visibility(winrt::Visibility::Visible);
    }
}

void Label::UpdateAccessKey(wchar_t accessKeyChar)
{
    auto const currentAccessKey = AccessKey();
    bool const canModifyAccessKey = currentAccessKey.empty() || currentAccessKey == m_autoAccessKey;
    if (!canModifyAccessKey)
    {
        return;
    }

    if (accessKeyChar != 0)
    {
        winrt::hstring const newAccessKey(&accessKeyChar, 1);
        m_autoAccessKey = newAccessKey;
        AccessKey(newAccessKey);
    }
    else
    {
        m_autoAccessKey = L"";
        if (!currentAccessKey.empty())
        {
            AccessKey(L"");
        }
    }
}

void Label::UpdateVisualState(bool useTransitions)
{
    winrt::VisualStateManager::GoToState(*this, IsEnabled() ? L"Normal" : L"Disabled", useTransitions);
}

void Label::OnAccessKeyInvoked(winrt::UIElement const& /*sender*/, winrt::AccessKeyInvokedEventArgs const& args)
{
    if (auto const target = Target())
    {
        if (auto const targetControl = target.try_as<winrt::Control>())
        {
            targetControl.Focus(winrt::FocusState::Keyboard);
        }
        else
        {
            winrt::FocusManager::TryFocusAsync(target, winrt::FocusState::Keyboard);
        }

        args.Handled(true);
    }
}

void Label::OnIsEnabledChanged(winrt::IInspectable const& /*sender*/, winrt::DependencyPropertyChangedEventArgs const& /*args*/)
{
    UpdateVisualState(true /* useTransitions */);
}
