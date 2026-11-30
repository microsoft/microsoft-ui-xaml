// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch-base.h"    // This is a direct (non-PCH) compile
#ifdef __clang__
// Generated C++/WinRT memset in com_array, same as CppWinRTIncludes.h (Clang 20+ only).
#pragma clang diagnostic push
#if __has_warning("-Wnontrivial-memcall")
#pragma clang diagnostic ignored "-Wnontrivial-memcall"
#endif
#endif
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.UI.ViewManagement.h>
#ifdef __clang__
#pragma clang diagnostic pop
#endif
#include "UISettingsAutoHideScrollBars.h"

struct UISettingsAutoHideScrollBars::State
{
    winrt::Windows::UI::ViewManagement::IUISettings5 m_uiSettings5{ nullptr };
    winrt::Windows::UI::ViewManagement::IUISettings5::AutoHideScrollBarsChanged_revoker m_autoHideScrollBarsChangedRevoker{};
};

UISettingsAutoHideScrollBars::UISettingsAutoHideScrollBars() :
    m_state(std::make_unique<State>())
{
}

UISettingsAutoHideScrollBars::~UISettingsAutoHideScrollBars() = default;

void UISettingsAutoHideScrollBars::HookChanged(void (*callback)(void*), void* context)
{
    // Introduced in 19H1, IUISettings5 exposes the AutoHideScrollBars property and AutoHideScrollBarsChanged event.
    if (!m_state->m_uiSettings5)
    {
        winrt::Windows::UI::ViewManagement::UISettings uiSettings;

        m_state->m_uiSettings5 = uiSettings.try_as<winrt::Windows::UI::ViewManagement::IUISettings5>();
        if (m_state->m_uiSettings5)
        {
            m_state->m_autoHideScrollBarsChangedRevoker = m_state->m_uiSettings5.AutoHideScrollBarsChanged(
                winrt::auto_revoke,
                [callback, context](auto const&, auto const&)
                {
                    callback(context);
                });
        }
    }
}

bool UISettingsAutoHideScrollBars::IsSupported() const noexcept
{
    return m_state->m_uiSettings5 != nullptr;
}

bool UISettingsAutoHideScrollBars::AutoHideScrollBars() const
{
    return m_state->m_uiSettings5.AutoHideScrollBars();
}
