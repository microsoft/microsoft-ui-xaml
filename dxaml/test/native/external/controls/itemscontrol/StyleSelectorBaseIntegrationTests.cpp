// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "StyleSelectorBaseIntegrationTests.h"

#include <collection.h>
#include <CommonTestSetupHelper.h>
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ItemsControl {

    // Derives from StyleSelector without overriding SelectStyleCore, so selection falls through to the base.
    ref class PlainStyleSelector sealed : public xaml_controls::StyleSelector
    {
    };

    namespace
    {
        Platform::Collections::Vector<Platform::Object^>^ MakeItems(std::initializer_list<const wchar_t*> names)
        {
            auto items = ref new Platform::Collections::Vector<Platform::Object^>();
            for (auto name : names)
            {
                items->Append(ref new Platform::String(name));
            }
            return items;
        }
    }

    bool StyleSelectorBaseIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool StyleSelectorBaseIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void StyleSelectorBaseIntegrationTests::VerifyBaseStyleSelectorSelectsNoStyle()
    {
        TestCleanupWrapper cleanup;
        const ::Windows::UI::Color marker = { 255, 1, 2, 3 };
        auto isMarker = [marker](xaml_media::Brush^ brush)
        {
            auto solid = dynamic_cast<xaml_media::SolidColorBrush^>(brush);
            return solid && solid->Color.A == marker.A && solid->Color.R == marker.R && solid->Color.G == marker.G && solid->Color.B == marker.B;
        };

        // Direct calls: the plain base instance and a non-overriding subclass both select no style for any item
        // (including a null item) and reject a null container.
        int nullStyles = 0, nullContainerRejections = 0;
        RunOnUIThread([&]()
        {
            auto container = ref new xaml_controls::Border();
            auto item = ref new Platform::String(L"item");
            xaml_controls::StyleSelector^ selectors[] = { ref new xaml_controls::StyleSelector(), ref new PlainStyleSelector() };
            for (auto selector : selectors)
            {
                nullStyles += (selector->SelectStyle(item, container) == nullptr) ? 1 : 0;
                nullStyles += (selector->SelectStyle(nullptr, container) == nullptr) ? 1 : 0;
                try { selector->SelectStyle(item, nullptr); } catch (Platform::InvalidArgumentException^) { ++nullContainerRejections; }
            }
        });
        VERIFY_ARE_EQUAL(4, nullStyles);
        VERIFY_ARE_EQUAL(2, nullContainerRejections);

        // A ListView first styles its containers with ItemContainerStyle, then switches to the base selector.
        xaml_controls::ListView^ list = nullptr;
        RunOnUIThread([&]()
        {
            list = safe_cast<xaml_controls::ListView^>(xaml_markup::XamlReader::Load(
                L"<ListView xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Width='300' Height='300'>"
                L"<ListView.ItemContainerStyle><Style TargetType='ListViewItem'><Setter Property='Background' Value='#FF010203'/></Style>"
                L"</ListView.ItemContainerStyle></ListView>"));
            list->ItemsSource = MakeItems({ L"a", L"b", L"c" });
            TestServices::WindowHelper->WindowContent = list;
        });
        TestServices::WindowHelper->WaitForIdle();

        bool styledBefore = false;
        RunOnUIThread([&]()
        {
            auto first = dynamic_cast<xaml_controls::ListViewItem^>(list->ContainerFromIndex(0));
            styledBefore = first && ControlHelper::AreSameObject(first->ReadLocalValue(xaml::FrameworkElement::StyleProperty), list->ItemContainerStyle)
                && isMarker(first->Background);
            list->ItemContainerStyle = nullptr;
            list->ItemContainerStyleSelector = ref new xaml_controls::StyleSelector();
            list->ItemsSource = MakeItems({ L"d", L"e", L"f" });
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_TRUE(styledBefore);

        const wchar_t* expected[] = { L"d", L"e", L"f" };
        int realized = 0, unstyled = 0, markerBackgrounds = 0, matchingContent = 0;
        RunOnUIThread([&]()
        {
            for (int i = 0; i < 3; ++i)
            {
                auto container = dynamic_cast<xaml_controls::ListViewItem^>(list->ContainerFromIndex(i));
                if (!container)
                {
                    continue;
                }
                ++realized;
                unstyled += ControlHelper::AreSameObject(container->ReadLocalValue(xaml::FrameworkElement::StyleProperty), xaml::DependencyProperty::UnsetValue) ? 1 : 0;
                markerBackgrounds += isMarker(container->Background) ? 1 : 0;
                auto content = dynamic_cast<Platform::String^>(container->Content);
                matchingContent += (content && content == ref new Platform::String(expected[i])) ? 1 : 0;
            }
        });
        VERIFY_ARE_EQUAL(3, realized);
        VERIFY_ARE_EQUAL(3, unstyled);
        VERIFY_ARE_EQUAL(0, markerBackgrounds);
        VERIFY_ARE_EQUAL(3, matchingContent);
    }

} } } } } }