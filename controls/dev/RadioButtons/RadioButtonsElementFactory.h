// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once
#include "common.h"
#include "ElementFactory.h"

class RadioButtonsElementFactory :
    public winrt::implements<RadioButtonsElementFactory, ElementFactory>
{
public:
    ForwardRefToBaseReferenceTracker(ElementFactory)

    RadioButtonsElementFactory();

    void UserElementFactory(const winrt::IInspectable& newValue);
    winrt::UIElement GetElementCore(const winrt::ElementFactoryGetArgs& args) override;
    void RecycleElementCore(const winrt::ElementFactoryRecycleArgs& args) override;

private:
    winrt::IElementFactory m_itemTemplateWrapper{ nullptr };
    std::vector<winrt::RadioButton> m_radioButtonPool;
    GlobalDependencyProperty m_isFactoryCreatedProperty{ nullptr };

    inline static constexpr wstring_view s_isFactoryCreatedPropertyName{ L"IsRadioButtonsFactoryCreated"sv };
};
