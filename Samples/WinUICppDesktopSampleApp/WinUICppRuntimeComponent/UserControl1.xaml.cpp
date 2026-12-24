// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.

#include "pch.h"
#include "UserControl1.xaml.h"
#if __has_include("UserControl1.g.cpp")
#include "UserControl1.g.cpp"
#endif

using namespace winrt;
using namespace Microsoft::UI::Xaml;

// To learn more about WinUI, the WinUI project structure,
// and project templates, see the WinUI documentation.

namespace winrt::WinUICppRuntimeComponent::implementation
{
    UserControl1::UserControl1()
    {
        InitializeComponent();

        for (auto option : { SampleOption::First, SampleOption::Second, SampleOption::Third })
        {
            m_optionComboBox().Items().Append(box_value(option));
        }
    }

    SampleOption UserControl1::Option()
    {
        return unbox_value<SampleOption>(GetValue(OptionProperty()));
    }

    void UserControl1::Option(SampleOption value)
    {
        SetValue(OptionProperty(), box_value(value));
    }

    DependencyProperty UserControl1::OptionProperty()
    {
        static DependencyProperty optionProperty = DependencyProperty::Register(
            L"Option",
            xaml_typename<SampleOption>(),
            xaml_typename<WinUICppRuntimeComponent::UserControl1>(),
            PropertyMetadata(box_value(SampleOption::First)));
        return optionProperty;
    }

    hstring UserControl1::GetOptionName(SampleOption option)
    {
        switch (option)
        {
        case SampleOption::First:
            return L"First";
        case SampleOption::Second:
            return L"Second";
        default:
            return L"Third";
        }
    }
}
