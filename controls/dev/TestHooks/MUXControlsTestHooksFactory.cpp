// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "MUXControlsTestHooks.h"

#if defined(REPEATER_INCLUDED) && DBG
#include "ItemsSourceView.h"
#endif

MUXControlsTestHooks* MUXControlsTestHooks::s_testHooks = nullptr;

void MUXControlsTestHooks::RecordItemsSourceViewForRevival([[maybe_unused]] winrt::ItemsSourceView const& view)
{
#if defined(REPEATER_INCLUDED) && DBG
    ItemsSourceView::RecordForRevival(view);
#endif
}

winrt::ItemsSourceView MUXControlsTestHooks::ReviveRecordedItemsSourceView()
{
#if defined(REPEATER_INCLUDED) && DBG
    return ItemsSourceView::ReviveRecorded();
#else
    return nullptr;
#endif
}

void MUXControlsTestHooks::EnsureHooks()
{
    if (!s_testHooks)
    {
        s_testHooks = winrt::make_self<MUXControlsTestHooks>().detach();
    }
}

void MUXControlsTestHooks::SetOutputDebugStringLevelForType(winrt::hstring const& type, bool isLoggingInfoLevel, bool isLoggingVerboseLevel)
{
    EnsureHooks();
    s_testHooks->SetOutputDebugStringLevelForTypeImpl(type, isLoggingInfoLevel, isLoggingVerboseLevel);
}

void MUXControlsTestHooks::SetLoggingLevelForType(winrt::hstring const& type, bool isLoggingInfoLevel, bool isLoggingVerboseLevel)
{
    EnsureHooks();
    s_testHooks->SetLoggingLevelForTypeImpl(type, isLoggingInfoLevel, isLoggingVerboseLevel);
}

void MUXControlsTestHooks::SetLoggingLevelForInstance(winrt::IInspectable const& sender, bool isLoggingInfoLevel, bool isLoggingVerboseLevel)
{
    EnsureHooks();
    s_testHooks->SetLoggingLevelForInstanceImpl(sender, isLoggingInfoLevel, isLoggingVerboseLevel);
}

winrt::event_token MUXControlsTestHooks::LoggingMessage(winrt::TypedEventHandler<winrt::IInspectable, winrt::MUXControlsTestHooksLoggingMessageEventArgs> const& value)
{
    EnsureHooks();
    return s_testHooks->LoggingMessageImpl(value);
}

void MUXControlsTestHooks::LoggingMessage(winrt::event_token const& token)
{
    if (s_testHooks)
    {
        s_testHooks->LoggingMessageImpl(token);
    }
}
