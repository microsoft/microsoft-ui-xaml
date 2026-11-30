// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ScrollViewBringIntoViewOperation.h"
#include "ScrollViewTrace.h"

ScrollViewBringIntoViewOperation::ScrollViewBringIntoViewOperation(winrt::UIElement const& targetElement, bool cancelBringIntoView)
{
    SCROLLVIEW_TRACE_VERBOSE(nullptr, TRACE_MSG_METH_PTR, METH_NAME, this, winrt::get_abi(targetElement));

    m_targetElement = winrt::make_weak(targetElement);
    m_cancelBringIntoView = cancelBringIntoView;
}

ScrollViewBringIntoViewOperation::~ScrollViewBringIntoViewOperation()
{
    SCROLLVIEW_TRACE_VERBOSE(nullptr, TRACE_MSG_METH_PTR_INT, METH_NAME, this, winrt::get_abi(m_targetElement.get()), m_ticksCount);
}

bool ScrollViewBringIntoViewOperation::HasMaxTicksCount() const
{
    MUX_ASSERT(m_ticksCount <= s_maxTicksCount);

    return m_ticksCount == s_maxTicksCount;
}

winrt::UIElement ScrollViewBringIntoViewOperation::TargetElement() const
{
    return m_targetElement.get();
}

int8_t ScrollViewBringIntoViewOperation::TicksCount() const
{
    return m_ticksCount;
}

int8_t ScrollViewBringIntoViewOperation::TickOperation()
{
    SCROLLVIEW_TRACE_VERBOSE(nullptr, TRACE_MSG_METH_PTR_INT, METH_NAME, this, winrt::get_abi(m_targetElement.get()), m_ticksCount);

    MUX_ASSERT(m_ticksCount < s_maxTicksCount);

    return ++m_ticksCount;
}
