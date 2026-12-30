// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <memory>

class UISettingsAutoHideScrollBars
{
public:
    UISettingsAutoHideScrollBars();
    ~UISettingsAutoHideScrollBars();

    void HookChanged(void (*callback)(void*), void* context);
    bool IsSupported() const noexcept;
    bool AutoHideScrollBars() const;

private:
    struct State;
    std::unique_ptr<State> m_state;
};
