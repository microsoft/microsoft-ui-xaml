// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "ElementFactory.g.h"

class ElementFactory :
    public ReferenceTracker<ElementFactory, winrt::implementation::ElementFactoryT>
{
public:
#pragma region IElementFactory
    winrt::UIElement GetElement(winrt::ElementFactoryGetArgs const& args);
    void RecycleElement(winrt::ElementFactoryRecycleArgs const& args);
#pragma endregion

#pragma region IElementFactoryOverrides
    virtual winrt::UIElement GetElementCore(winrt::ElementFactoryGetArgs const& args);
    virtual void RecycleElementCore(winrt::ElementFactoryRecycleArgs const& args);
#pragma endregion
};
