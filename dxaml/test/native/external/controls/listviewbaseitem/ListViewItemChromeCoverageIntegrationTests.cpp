// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ListViewItemChromeCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include <ControlHelper.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <ItemsCoverageTestHelpers.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ListViewBaseItem {

    namespace
    {
        void ClearChromeCaches()
        {
            RunOnUIThread([]()
            {
                // Also resets the cached ListViewBaseItemRoundedChromeEnabled value used by the item chrome.
                TestServices::Utilities->DeleteResourceDictionaryCaches();
            });
        }

        // Appends a dictionary that sets ListViewBaseItemRoundedChromeEnabled and resets the chrome's cached value;
        // removes it and resets the cache again on destruction.
        class RoundedChromeResourceOverride
        {
        public:
            explicit RoundedChromeResourceOverride(bool rounded)
            {
                RunOnUIThread([&]()
                {
                    m_dictionary = safe_cast<xaml::ResourceDictionary^>(xaml_markup::XamlReader::Load(ref new Platform::String((std::wstring(
                        L"<ResourceDictionary " ITEMS_COVERAGE_XMLNS L"><x:Boolean x:Key='ListViewBaseItemRoundedChromeEnabled'>")
                        + (rounded ? L"True" : L"False") + L"</x:Boolean></ResourceDictionary>").c_str())));
                    xaml::Application::Current->Resources->MergedDictionaries->Append(m_dictionary);
                    TestServices::Utilities->DeleteResourceDictionaryCaches();
                });
            }

            ~RoundedChromeResourceOverride()
            {
                // Release the items first, so no live item chrome sees the style flip when the cache is reset.
                RunOnUIThread([]() { TestServices::WindowHelper->WindowContent = nullptr; });
                TestServices::WindowHelper->WaitForIdle();
                RunOnUIThread([&]()
                {
                    auto merged = xaml::Application::Current->Resources->MergedDictionaries;
                    unsigned int index = 0;
                    if (merged->IndexOf(m_dictionary, &index))
                    {
                        merged->RemoveAt(index);
                    }
                    TestServices::Utilities->DeleteResourceDictionaryCaches();
                });
            }

        private:
            xaml::ResourceDictionary^ m_dictionary = nullptr;
        };

        // Loads a ListView or GridView named 'list' with three items 'a', 'b', 'c' of the given item height.
        xaml_controls::ListViewBase^ LoadList(const wchar_t* type, const wchar_t* attributes, const wchar_t* itemSetters)
        {
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 500));
            auto root = ItemsCoverage::LoadContent(ref new Platform::String((std::wstring(
                L"<Grid " ITEMS_COVERAGE_XMLNS L" Width='400' Height='500' HorizontalAlignment='Left' VerticalAlignment='Top' Background='Black'>"
                L"  <") + type + L" x:Name='list' Width='300' HorizontalAlignment='Left' VerticalAlignment='Top' " + attributes + L">"
                L"    <" + type + L".ItemContainerStyle><Style TargetType='" + type + L"Item'>" + itemSetters + L"</Style></" + type + L".ItemContainerStyle>"
                L"    <x:String>a</x:String><x:String>b</x:String><x:String>c</x:String>"
                L"  </" + type + L">"
                L"</Grid>").c_str()));
            if (!root)
            {
                return nullptr;
            }
            xaml_controls::ListViewBase^ list = nullptr;
            RunOnUIThread([&]() { list = safe_cast<xaml_controls::ListViewBase^>(root->FindName(L"list")); });
            return list;
        }

        // Must run on the UI thread.
        xaml_primitives::SelectorItem^ ItemAt(xaml_controls::ListViewBase^ list, int index)
        {
            auto item = dynamic_cast<xaml_primitives::SelectorItem^>(list->ContainerFromIndex(index));
            VERIFY_IS_NOT_NULL(item);
            return item;
        }

        // Must run on the UI thread.
        xaml_primitives::ListViewItemPresenter^ PresenterOf(xaml_controls::Control^ item)
        {
            if (!item || xaml_media::VisualTreeHelper::GetChildrenCount(item) == 0)
            {
                return nullptr;
            }
            auto presenter = dynamic_cast<xaml_primitives::ListViewItemPresenter^>(xaml_media::VisualTreeHelper::GetChild(item, 0));
            VERIFY_IS_NOT_NULL(presenter);
            return presenter;
        }

        // Must run on the UI thread. Every Border below the presenter (including nested ones).
        std::vector<xaml_controls::Border^> BordersOf(xaml::DependencyObject^ root)
        {
            std::vector<xaml_controls::Border^> borders;
            const int count = xaml_media::VisualTreeHelper::GetChildrenCount(root);
            for (int i = 0; i < count; ++i)
            {
                auto child = xaml_media::VisualTreeHelper::GetChild(root, i);
                if (auto border = dynamic_cast<xaml_controls::Border^>(child))
                {
                    borders.push_back(border);
                }
                auto nested = BordersOf(child);
                borders.insert(borders.end(), nested.begin(), nested.end());
            }
            return borders;
        }

        // Must run on the UI thread. The chrome's check box border: a Border hosting the check glyph or the drag count text.
        xaml_controls::Border^ CheckBoxBorderOf(xaml::DependencyObject^ presenter)
        {
            for (auto border : BordersOf(presenter))
            {
                if (dynamic_cast<xaml_controls::FontIcon^>(border->Child) || dynamic_cast<xaml_controls::TextBlock^>(border->Child))
                {
                    return border;
                }
            }
            return nullptr;
        }

        // Must run on the UI thread. The presenter's direct Border children. Only the borders themselves are read:
        // during a multi-item drag CListViewBaseItemChrome::SetDragOverlayTextBlockVisible re-parents the chrome's
        // drag-count TextBlock into the check box border, and walking into that border then hits a chk assert
        // (the test host terminates), so the check box border's children are never enumerated.
        std::vector<xaml_controls::Border^> DirectBordersOf(xaml::DependencyObject^ presenter)
        {
            std::vector<xaml_controls::Border^> borders;
            const int count = presenter ? xaml_media::VisualTreeHelper::GetChildrenCount(presenter) : 0;
            for (int i = 0; i < count; ++i)
            {
                if (auto border = dynamic_cast<xaml_controls::Border^>(xaml_media::VisualTreeHelper::GetChild(presenter, i)))
                {
                    borders.push_back(border);
                }
            }
            return borders;
        }

        // Must run on the UI thread. The first border of 'after' that is not in 'before' (compared by identity).
        xaml_controls::Border^ NewBorder(const std::vector<xaml_controls::Border^>& before, const std::vector<xaml_controls::Border^>& after)
        {
            for (auto candidate : after)
            {
                bool known = false;
                for (auto existing : before)
                {
                    known = known || ControlHelper::AreSameObject(candidate, existing);
                }
                if (!known)
                {
                    return candidate;
                }
            }
            return nullptr;
        }

        // Must run on the UI thread.
        xaml_controls::Border^ BorderWithBackground(xaml::DependencyObject^ presenter, xaml_media::Brush^ brush)
        {
            for (auto border : BordersOf(presenter))
            {
                if (ControlHelper::AreSameObject(border->Background, brush))
                {
                    return border;
                }
            }
            return nullptr;
        }

        // Must run on the UI thread.
        xaml_controls::Border^ BorderWithBorderBrush(xaml::DependencyObject^ presenter, xaml_media::Brush^ brush)
        {
            for (auto border : BordersOf(presenter))
            {
                if (ControlHelper::AreSameObject(border->BorderBrush, brush))
                {
                    return border;
                }
            }
            return nullptr;
        }

        void GoToState(xaml_controls::Control^ item, const wchar_t* state)
        {
            RunOnUIThread([&]() { xaml::VisualStateManager::GoToState(item, ref new Platform::String(state), false); });
            TestServices::WindowHelper->WaitForIdle();
        }

        // Must run on the UI thread (brushes are bound to the thread that creates them).
        xaml_media::SolidColorBrush^ Solid(BYTE a, BYTE r, BYTE g, BYTE b)
        {
            ::Windows::UI::Color color;
            color.A = a; color.R = r; color.G = g; color.B = b;
            return ref new xaml_media::SolidColorBrush(color);
        }

        // Creates the brush on the UI thread; for use from the test thread.
        xaml_media::SolidColorBrush^ MakeSolid(BYTE a, BYTE r, BYTE g, BYTE b)
        {
            xaml_media::SolidColorBrush^ brush = nullptr;
            RunOnUIThread([&]() { brush = Solid(a, r, g, b); });
            return brush;
        }

        bool SameColor(xaml_media::Brush^ brush, ::Windows::UI::Color expected)
        {
            auto solid = dynamic_cast<xaml_media::SolidColorBrush^>(brush);
            return solid && solid->Color.A == expected.A && solid->Color.R == expected.R && solid->Color.G == expected.G && solid->Color.B == expected.B;
        }

        bool SameThickness(xaml::Thickness value, double expected)
        {
            return value.Left == expected && value.Top == expected && value.Right == expected && value.Bottom == expected;
        }

        // Captured BGRA pixels of an element.
        struct Capture
        {
            int width = 0;
            int height = 0;
            std::vector<unsigned char> bytes;
        };

        std::shared_ptr<Capture> CaptureElement(xaml::UIElement^ element)
        {
            auto capture = std::make_shared<Capture>();
            auto rendered = std::make_shared<Event>();
            auto pixelsRead = std::make_shared<Event>();
            Microsoft::UI::Xaml::Media::Imaging::RenderTargetBitmap^ bitmap = nullptr;
            RunOnUIThread([&]()
            {
                bitmap = ref new Microsoft::UI::Xaml::Media::Imaging::RenderTargetBitmap();
                bitmap->RenderAsync(element)->Completed = ref new ::Windows::Foundation::AsyncActionCompletedHandler(
                    [rendered](::Windows::Foundation::IAsyncAction^, ::Windows::Foundation::AsyncStatus) { rendered->Set(); });
            });
            if (!rendered->WaitForNoThrow(std::chrono::milliseconds(10000)))
            {
                VERIFY_FAIL(L"RenderAsync did not complete.");
                return capture;
            }
            RunOnUIThread([&]()
            {
                capture->width = bitmap->PixelWidth;
                capture->height = bitmap->PixelHeight;
                bitmap->GetPixelsAsync()->Completed = ref new ::Windows::Foundation::AsyncOperationCompletedHandler<::Windows::Storage::Streams::IBuffer^>(
                    [capture, pixelsRead](::Windows::Foundation::IAsyncOperation<::Windows::Storage::Streams::IBuffer^>^ operation, ::Windows::Foundation::AsyncStatus status)
                {
                    if (status == ::Windows::Foundation::AsyncStatus::Completed)
                    {
                        auto buffer = operation->GetResults();
                        capture->bytes.resize(buffer->Length);
                        if (buffer->Length > 0)
                        {
                            ::Windows::Storage::Streams::DataReader::FromBuffer(buffer)->ReadBytes(
                                Platform::ArrayReference<unsigned char>(capture->bytes.data(), buffer->Length));
                        }
                    }
                    pixelsRead->Set();
                });
            });
            if (!pixelsRead->WaitForNoThrow(std::chrono::milliseconds(10000)))
            {
                VERIFY_FAIL(L"GetPixelsAsync did not complete.");
            }
            return capture;
        }

        // Pixel at a position given as fractions of the captured size; false when out of range.
        bool PixelAt(const Capture& capture, double fx, double fy, ::Windows::UI::Color* color)
        {
            const int x = static_cast<int>(fx * capture.width);
            const int y = static_cast<int>(fy * capture.height);
            const size_t offset = (static_cast<size_t>(y) * capture.width + x) * 4;
            if (x < 0 || y < 0 || x >= capture.width || y >= capture.height || offset + 3 >= capture.bytes.size())
            {
                return false;
            }
            color->B = capture.bytes[offset];
            color->G = capture.bytes[offset + 1];
            color->R = capture.bytes[offset + 2];
            color->A = capture.bytes[offset + 3];
            return true;
        }

        bool IsCloseTo(::Windows::UI::Color actual, BYTE r, BYTE g, BYTE b)
        {
            return std::abs(actual.R - r) <= 8 && std::abs(actual.G - g) <= 8 && std::abs(actual.B - b) <= 8;
        }
    }

    bool ListViewItemChromeCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ListViewItemChromeCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ListViewItemChromeCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ListViewItemChromeCoverageIntegrationTests::MultipleDragStatesShowItemCountOverlay()
    {
        TestCleanupWrapper cleanup;
        RoundedChromeResourceOverride rounded(true);

        for (const wchar_t* type : { L"ListView", L"GridView" })
        {
            const bool isGridView = std::wstring(type) == L"GridView";
            auto list = LoadList(type, L"SelectionMode='Extended'", L"<Setter Property='Height' Value='60'/><Setter Property='Width' Value='120'/>");
            if (!list)
            {
                return;
            }
            xaml_primitives::SelectorItem^ item = nullptr;
            RunOnUIThread([&]() { item = ItemAt(list, 0); });
            if (!item)
            {
                return;
            }

            // Without multi-select there is no check box border until the item leads a multi-item drag.
            std::vector<xaml_controls::Border^> before;
            RunOnUIThread([&]() { before = DirectBordersOf(PresenterOf(item)); });
            GoToState(item, isGridView ? L"MultipleReorderingPrimary" : L"MultipleDraggingPrimary");
            RunOnUIThread([&]()
            {
                const auto during = DirectBordersOf(PresenterOf(item));
                LOG_OUTPUT(L"%s: %u borders before the drag state, %u during it", type, static_cast<unsigned int>(before.size()), static_cast<unsigned int>(during.size()));
                VERIFY_ARE_EQUAL(before.size() + 1, during.size());
                auto border = NewBorder(before, during);
                VERIFY_IS_NOT_NULL(border);
                if (!border)
                {
                    return;
                }
                // The count overlay re-uses the check box border: shown, unclipped, with a background and a border brush.
                VERIFY_ARE_EQUAL(xaml::Visibility::Visible, border->Visibility);
                VERIFY_IS_NULL(border->Clip);
                VERIFY_IS_NOT_NULL(border->Background);
                VERIFY_IS_NOT_NULL(border->BorderBrush);
                if (isGridView)
                {
                    // GridView items show the count centered, like File Explorer.
                    VERIFY_IS_TRUE(SameThickness(border->BorderThickness, 2.0));
                    VERIFY_ARE_EQUAL(xaml::HorizontalAlignment::Center, border->HorizontalAlignment);
                    VERIFY_ARE_EQUAL(xaml::VerticalAlignment::Center, border->VerticalAlignment);
                }
                else
                {
                    VERIFY_ARE_NOT_EQUAL(xaml::HorizontalAlignment::Center, border->HorizontalAlignment);
                }
            });
            GoToState(item, L"NotDragging");
        }
    }

    void ListViewItemChromeCoverageIntegrationTests::PlaceholderDragStatesKeepOrRemoveCheckBox()
    {
        TestCleanupWrapper cleanup;
        RoundedChromeResourceOverride rounded(true);

        {
            auto list = LoadList(L"ListView", L"SelectionMode='Multiple'", L"<Setter Property='Height' Value='60'/>");
            if (!list)
            {
                return;
            }
            xaml_primitives::SelectorItem^ item = nullptr;
            RunOnUIThread([&]() { item = ItemAt(list, 0); });
            if (!item)
            {
                return;
            }
            GoToState(item, L"MultiSelectEnabled");
            for (const wchar_t* placeholder : { L"DraggedPlaceholder", L"ReorderedPlaceholder" })
            {
                GoToState(item, placeholder);
                RunOnUIThread([&]()
                {
                    LOG_OUTPUT(L"Multi-select item in %s", placeholder);
                    VERIFY_IS_NOT_NULL(CheckBoxBorderOf(PresenterOf(item)));
                });
                GoToState(item, L"NotDragging");
            }
        }

        {
            auto list = LoadList(L"ListView", L"SelectionMode='Extended'", L"<Setter Property='Height' Value='60'/>");
            if (!list)
            {
                return;
            }
            xaml_primitives::SelectorItem^ item = nullptr;
            RunOnUIThread([&]() { item = ItemAt(list, 0); });
            if (!item)
            {
                return;
            }
            const std::pair<const wchar_t*, const wchar_t*> sequences[] = {
                { L"MultipleDraggingPrimary", L"DraggedPlaceholder" },
                { L"MultipleReorderingPrimary", L"ReorderedPlaceholder" } };
            for (const auto& sequence : sequences)
            {
                size_t before = 0;
                RunOnUIThread([&]() { before = DirectBordersOf(PresenterOf(item)).size(); });
                GoToState(item, sequence.first);
                RunOnUIThread([&]()
                {
                    // The count border exists while this item leads a multi-item drag...
                    VERIFY_ARE_EQUAL(before + 1, DirectBordersOf(PresenterOf(item)).size());
                });
                GoToState(item, sequence.second);
                RunOnUIThread([&]()
                {
                    // ...and is removed for its placeholder in extended selection.
                    LOG_OUTPUT(L"Extended item in %s", sequence.second);
                    VERIFY_ARE_EQUAL(before, DirectBordersOf(PresenterOf(item)).size());
                });
                GoToState(item, L"NotDragging");
            }
        }
    }

    void ListViewItemChromeCoverageIntegrationTests::SelectionIndicatorFollowsRuntimeBrushAndCornerRadiusChanges()
    {
        TestCleanupWrapper cleanup;
        RoundedChromeResourceOverride rounded(true);
        RuntimeEnabledFeatureOverride indicator(RuntimeFeatureBehavior::RuntimeEnabledFeature::ForceSelectionIndicatorVisualEnabled, true);

        auto list = LoadList(L"ListView", L"SelectionMode='Single'", L"<Setter Property='Height' Value='60'/>");
        if (!list)
        {
            return;
        }
        auto red = MakeSolid(255, 255, 0, 0);
        auto blue = MakeSolid(255, 0, 0, 255);
        auto orange = MakeSolid(255, 255, 128, 0);
        xaml_primitives::SelectorItem^ item = nullptr;
        RunOnUIThread([&]()
        {
            item = ItemAt(list, 0);
            auto presenter = PresenterOf(item);
            if (presenter)
            {
                presenter->SelectionIndicatorBrush = red;
                presenter->SelectionIndicatorPointerOverBrush = orange;
                presenter->SelectionIndicatorPressedBrush = orange;
            }
            safe_cast<xaml_controls::ListView^>(list)->SelectedIndex = 0;
        });
        TestServices::WindowHelper->WaitForIdle();
        if (!item)
        {
            return;
        }

        RunOnUIThread([&]()
        {
            auto presenter = PresenterOf(item);
            VERIFY_IS_NOT_NULL(BorderWithBackground(presenter, red));
            presenter->SelectionIndicatorBrush = blue;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto presenter = PresenterOf(item);
            auto indicatorBorder = BorderWithBackground(presenter, blue);
            VERIFY_IS_NOT_NULL(indicatorBorder);
            VERIFY_IS_NULL(BorderWithBackground(presenter, red));
            presenter->SelectionIndicatorCornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(1.0);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto indicatorBorder = BorderWithBackground(PresenterOf(item), blue);
            VERIFY_IS_NOT_NULL(indicatorBorder);
            if (indicatorBorder)
            {
                VERIFY_ARE_EQUAL(1.0, indicatorBorder->CornerRadius.TopLeft);
                VERIFY_ARE_EQUAL(1.0, indicatorBorder->CornerRadius.BottomRight);
            }
        });

        // In PointerOverSelected the pointer-over brush is used, and a change of that brush is applied too.
        GoToState(item, L"PointerOverSelected");
        RunOnUIThread([&]()
        {
            auto presenter = PresenterOf(item);
            VERIFY_IS_NOT_NULL(BorderWithBackground(presenter, orange));
            presenter->SelectionIndicatorPointerOverBrush = red;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            auto presenter = PresenterOf(item);
            VERIFY_IS_NOT_NULL(BorderWithBackground(presenter, red));
            VERIFY_IS_NULL(BorderWithBackground(presenter, orange));
        });
        GoToState(item, L"Selected");
        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(BorderWithBackground(PresenterOf(item), blue));
        });
    }

    void ListViewItemChromeCoverageIntegrationTests::SelectionIndicatorUsesDisabledBrushWhileListDisabled()
    {
        TestCleanupWrapper cleanup;
        RoundedChromeResourceOverride rounded(true);
        RuntimeEnabledFeatureOverride indicator(RuntimeFeatureBehavior::RuntimeEnabledFeature::ForceSelectionIndicatorVisualEnabled, true);

        auto list = LoadList(L"ListView", L"SelectionMode='Single'", L"<Setter Property='Height' Value='60'/>");
        if (!list)
        {
            return;
        }
        auto red = MakeSolid(255, 255, 0, 0);
        auto gray = MakeSolid(255, 128, 128, 128);
        xaml_primitives::SelectorItem^ item = nullptr;
        RunOnUIThread([&]()
        {
            item = ItemAt(list, 1);
            auto presenter = PresenterOf(item);
            if (presenter)
            {
                presenter->SelectionIndicatorBrush = red;
                presenter->SelectionIndicatorPointerOverBrush = red;
                presenter->SelectionIndicatorPressedBrush = red;
                presenter->SelectionIndicatorDisabledBrush = gray;
            }
            safe_cast<xaml_controls::ListView^>(list)->SelectedIndex = 1;
        });
        TestServices::WindowHelper->WaitForIdle();
        if (!item)
        {
            return;
        }

        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(BorderWithBackground(PresenterOf(item), red));
            list->IsEnabled = false;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            auto presenter = PresenterOf(item);
            VERIFY_IS_NOT_NULL(BorderWithBackground(presenter, gray));
            VERIFY_IS_NULL(BorderWithBackground(presenter, red));
            list->IsEnabled = true;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            auto presenter = PresenterOf(item);
            VERIFY_IS_NOT_NULL(BorderWithBackground(presenter, red));
            VERIFY_IS_NULL(BorderWithBackground(presenter, gray));
        });
    }

    void ListViewItemChromeCoverageIntegrationTests::SmallItemsClampSelectionIndicatorHeight()
    {
        TestCleanupWrapper cleanup;
        RoundedChromeResourceOverride rounded(true);
        RuntimeEnabledFeatureOverride indicator(RuntimeFeatureBehavior::RuntimeEnabledFeature::ForceSelectionIndicatorVisualEnabled, true);

        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 500));
        auto root = ItemsCoverage::LoadContent(ref new Platform::String(
            L"<Grid " ITEMS_COVERAGE_XMLNS L" Width='400' Height='500' HorizontalAlignment='Left' VerticalAlignment='Top' UseLayoutRounding='False'>"
            L"  <ListView x:Name='list' Width='300' HorizontalAlignment='Left' VerticalAlignment='Top' SelectionMode='Extended'>"
            L"    <ListViewItem Height='12' MinHeight='0' Padding='0' Content='a'/>"
            L"    <ListViewItem Height='16' MinHeight='0' Padding='0' Content='b'/>"
            L"    <ListViewItem Height='17' MinHeight='0' Padding='0' Content='c'/>"
            L"    <ListViewItem Height='60' MinHeight='0' Padding='0' Content='d'/>"
            L"  </ListView>"
            L"</Grid>"));
        if (!root)
        {
            return;
        }
        auto red = MakeSolid(255, 255, 0, 0);
        xaml_controls::ListView^ list = nullptr;
        RunOnUIThread([&]()
        {
            list = safe_cast<xaml_controls::ListView^>(root->FindName(L"list"));
            for (int i = 0; i < 4; ++i)
            {
                auto presenter = PresenterOf(ItemAt(list, i));
                if (presenter)
                {
                    presenter->SelectionIndicatorBrush = red;
                    presenter->SelectionIndicatorPointerOverBrush = red;
                    presenter->SelectionIndicatorPressedBrush = red;
                }
            }
            list->SelectAll();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // Item height -> indicator height: up to 16px the whole item, then 16px, then height - 40px.
            const double expected[] = { 12.0, 16.0, 16.0, 20.0 };
            for (int i = 0; i < 4; ++i)
            {
                auto indicatorBorder = BorderWithBackground(PresenterOf(ItemAt(list, i)), red);
                VERIFY_IS_NOT_NULL(indicatorBorder);
                if (indicatorBorder)
                {
                    LOG_OUTPUT(L"Item %d: indicator height %.2f (expected %.2f)", i, indicatorBorder->ActualHeight, expected[i]);
                    VERIFY_IS_LESS_THAN(std::abs(indicatorBorder->ActualHeight - expected[i]), 0.5);
                }
            }
        });
    }

    void ListViewItemChromeCoverageIntegrationTests::GridViewSelectedBorderThicknessAndCornerRadiusUpdateBorders()
    {
        TestCleanupWrapper cleanup;
        RoundedChromeResourceOverride rounded(true);

        auto list = LoadList(L"GridView", L"SelectionMode='Multiple'", L"<Setter Property='Height' Value='100'/><Setter Property='Width' Value='100'/>");
        if (!list)
        {
            return;
        }
        // Translucent, so the inner border is not nested and its thickness follows SelectedBorderThickness.
        auto outerBrush = MakeSolid(128, 200, 0, 0);
        auto innerBrush = MakeSolid(255, 255, 255, 255);
        auto backplateBrush = MakeSolid(255, 0, 128, 0);
        xaml_primitives::SelectorItem^ item = nullptr;
        RunOnUIThread([&]()
        {
            item = ItemAt(list, 0);
            auto presenter = PresenterOf(item);
            if (presenter)
            {
                presenter->SelectedBorderBrush = outerBrush;
                presenter->SelectedInnerBorderBrush = innerBrush;
                presenter->SelectedBorderThickness = xaml::ThicknessHelper::FromUniformLength(2);
                // The selected item's backplate is filled with SelectedBackground.
                presenter->SelectedBackground = backplateBrush;
            }
            if (item)
            {
                item->IsSelected = true;
            }
        });
        TestServices::WindowHelper->WaitForIdle();
        if (!item)
        {
            return;
        }

        double innerThicknessBefore = 0;
        RunOnUIThread([&]()
        {
            auto presenter = PresenterOf(item);
            auto outer = BorderWithBorderBrush(presenter, outerBrush);
            auto inner = BorderWithBorderBrush(presenter, innerBrush);
            VERIFY_IS_NOT_NULL(outer);
            VERIFY_IS_NOT_NULL(inner);
            if (!outer || !inner)
            {
                return;
            }
            VERIFY_IS_TRUE(SameThickness(outer->BorderThickness, 2.0));
            innerThicknessBefore = inner->BorderThickness.Left;
            presenter->SelectedBorderThickness = xaml::ThicknessHelper::FromUniformLength(4);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto presenter = PresenterOf(item);
            auto outer = BorderWithBorderBrush(presenter, outerBrush);
            auto inner = BorderWithBorderBrush(presenter, innerBrush);
            VERIFY_IS_NOT_NULL(outer);
            VERIFY_IS_NOT_NULL(inner);
            if (!outer || !inner)
            {
                return;
            }
            VERIFY_IS_TRUE(SameThickness(outer->BorderThickness, 4.0));
            LOG_OUTPUT(L"Inner border thickness %.2f -> %.2f", innerThicknessBefore, inner->BorderThickness.Left);
            VERIFY_IS_GREATER_THAN(inner->BorderThickness.Left, innerThicknessBefore);
            VERIFY_IS_NOT_NULL(BorderWithBackground(presenter, backplateBrush));
            presenter->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(8);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto outer = BorderWithBorderBrush(PresenterOf(item), outerBrush);
            VERIFY_IS_NOT_NULL(outer);
            if (outer)
            {
                VERIFY_ARE_EQUAL(8.0, outer->CornerRadius.TopLeft);
                VERIFY_ARE_EQUAL(8.0, outer->CornerRadius.BottomRight);
            }
            // The backplate follows the new CornerRadius too.
            bool backplateFollows = false;
            for (auto border : BordersOf(PresenterOf(item)))
            {
                if (ControlHelper::AreSameObject(border->Background, backplateBrush))
                {
                    LOG_OUTPUT(L"Backplate corner radius %.1f", border->CornerRadius.TopLeft);
                    backplateFollows = backplateFollows || (border->CornerRadius.TopLeft == 8.0 && border->CornerRadius.BottomRight == 8.0);
                }
            }
            VERIFY_IS_TRUE(backplateFollows);
        });
    }

    void ListViewItemChromeCoverageIntegrationTests::GridViewSelectedBorderBrushOpacityControlsBorderNesting()
    {
        TestCleanupWrapper cleanup;
        RoundedChromeResourceOverride rounded(true);

        auto list = LoadList(L"GridView", L"SelectionMode='Multiple'", L"<Setter Property='Height' Value='100'/><Setter Property='Width' Value='100'/>");
        if (!list)
        {
            return;
        }
        auto innerBrush = MakeSolid(255, 255, 255, 255);
        xaml_primitives::SelectorItem^ item = nullptr;
        RunOnUIThread([&]()
        {
            item = ItemAt(list, 0);
            auto presenter = PresenterOf(item);
            if (presenter)
            {
                presenter->SelectedInnerBorderBrush = innerBrush;
                presenter->SelectedBorderBrush = Solid(255, 200, 0, 0);
            }
            if (item)
            {
                item->IsSelected = true;
            }
        });
        TestServices::WindowHelper->WaitForIdle();
        if (!item)
        {
            return;
        }

        auto makeGradient = [](BYTE secondAlpha)
        {
            auto gradient = ref new xaml_media::LinearGradientBrush();
            auto first = ref new xaml_media::GradientStop();
            first->Color = ::Windows::UI::Color{ 255, 0, 0, 255 };
            first->Offset = 0;
            auto second = ref new xaml_media::GradientStop();
            second->Color = ::Windows::UI::Color{ secondAlpha, 0, 255, 0 };
            second->Offset = 1;
            gradient->GradientStops->Append(first);
            gradient->GradientStops->Append(second);
            return gradient;
        };

        // Each brush and whether the inner border must be nested in the outer border (only for opaque brushes).
        struct Case { const wchar_t* name; std::function<xaml_media::Brush^()> make; bool nested; };
        const Case cases[] = {
            { L"translucent solid", []() -> xaml_media::Brush^ { return Solid(128, 200, 0, 0); }, false },
            { L"opaque solid", []() -> xaml_media::Brush^ { return Solid(255, 200, 0, 0); }, true },
            { L"almost opaque solid", []() -> xaml_media::Brush^ { return Solid(254, 200, 0, 0); }, false },
            { L"opaque gradient", [makeGradient]() -> xaml_media::Brush^ { return makeGradient(255); }, true },
            { L"translucent gradient", [makeGradient]() -> xaml_media::Brush^ { return makeGradient(128); }, false },
            { L"opaque solid again", []() -> xaml_media::Brush^ { return Solid(255, 0, 128, 0); }, true },
            { L"image brush", []() -> xaml_media::Brush^ { return ref new xaml_media::ImageBrush(); }, false },
        };

        for (const auto& testCase : cases)
        {
            xaml_media::Brush^ brush = nullptr;
            RunOnUIThread([&]()
            {
                brush = testCase.make();
                PresenterOf(item)->SelectedBorderBrush = brush;
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                auto presenter = PresenterOf(item);
                auto outer = BorderWithBorderBrush(presenter, brush);
                auto inner = BorderWithBorderBrush(presenter, innerBrush);
                LOG_OUTPUT(L"Selected border brush: %s", testCase.name);
                VERIFY_IS_NOT_NULL(outer);
                VERIFY_IS_NOT_NULL(inner);
                if (outer && inner)
                {
                    auto parent = xaml_media::VisualTreeHelper::GetParent(inner);
                    VERIFY_ARE_EQUAL(testCase.nested, ControlHelper::AreSameObject(parent, outer));
                    VERIFY_ARE_EQUAL(!testCase.nested, ControlHelper::AreSameObject(parent, presenter));
                }
            });
        }
    }

    void ListViewItemChromeCoverageIntegrationTests::MultiSelectGlyphFollowsCheckAndCheckDisabledBrushes()
    {
        TestCleanupWrapper cleanup;
        RoundedChromeResourceOverride rounded(true);

        auto list = LoadList(L"ListView", L"SelectionMode='Multiple'", L"<Setter Property='Height' Value='60'/>");
        if (!list)
        {
            return;
        }
        auto check = MakeSolid(255, 0, 0, 0);
        auto checkPressed = MakeSolid(255, 0, 128, 0);
        auto checkDisabled = MakeSolid(255, 128, 128, 128);
        auto checkAgain = MakeSolid(255, 0, 0, 255);
        xaml_primitives::SelectorItem^ item = nullptr;
        RunOnUIThread([&]()
        {
            item = ItemAt(list, 0);
            auto presenter = PresenterOf(item);
            if (presenter)
            {
                presenter->CheckBrush = check;
                presenter->CheckPressedBrush = checkPressed;
                presenter->CheckDisabledBrush = checkDisabled;
            }
            if (item)
            {
                item->IsSelected = true;
            }
        });
        TestServices::WindowHelper->WaitForIdle();
        if (!item)
        {
            return;
        }

        GoToState(item, L"MultiSelectEnabled");

        auto glyphForeground = [&]() -> xaml_media::Brush^
        {
            auto border = CheckBoxBorderOf(PresenterOf(item));
            auto glyph = border ? dynamic_cast<xaml_controls::FontIcon^>(border->Child) : nullptr;
            VERIFY_IS_NOT_NULL(glyph);
            return glyph ? glyph->Foreground : nullptr;
        };

        // (The PressedSelected/CheckPressedBrush case is not covered: neither a VisualStateManager transition nor a held
        // mouse button kept the item in that state on the test VMs.)
        GoToState(item, L"Selected");
        RunOnUIThread([&]() { PresenterOf(item)->CheckBrush = checkAgain; });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(glyphForeground(), checkAgain));
        });

        GoToState(item, L"Disabled");
        RunOnUIThread([&]() { PresenterOf(item)->CheckBrush = check; });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(glyphForeground(), checkDisabled));
        });
        GoToState(item, L"Enabled");
    }

    void ListViewItemChromeCoverageIntegrationTests::OldStyleListViewItemChromeStates()
    {
        TestCleanupWrapper cleanup;
        RoundedChromeResourceOverride squared(false);

        auto list = LoadList(L"ListView", L"SelectionMode='Multiple'", L"<Setter Property='Height' Value='60'/><Setter Property='Background' Value='White'/>");
        if (!list)
        {
            return;
        }
        auto checkBox = MakeSolid(255, 128, 128, 128);
        auto checkGlyph = MakeSolid(255, 0, 0, 0);
        auto selectedForeground = MakeSolid(255, 255, 128, 0);
        auto selectedBackground = MakeSolid(255, 255, 0, 0);
        auto pointerOverBackground = MakeSolid(255, 0, 0, 255);
        xaml_primitives::SelectorItem^ item = nullptr;
        RunOnUIThread([&]()
        {
            item = ItemAt(list, 0);
            auto presenter = PresenterOf(item);
            if (presenter)
            {
                presenter->CheckBoxBrush = checkBox;
                presenter->CheckBrush = checkGlyph;
                presenter->SelectedForeground = selectedForeground;
                presenter->SelectedBackground = selectedBackground;
                presenter->SelectedPointerOverBackground = selectedBackground;
                presenter->PointerOverBackground = pointerOverBackground;
                presenter->DisabledOpacity = 0.3;
            }
        });
        if (!item)
        {
            return;
        }

        GoToState(item, L"MultiSelectEnabled");
        RunOnUIThread([&]()
        {
            auto border = CheckBoxBorderOf(PresenterOf(item));
            VERIFY_IS_NOT_NULL(border);
            if (border)
            {
                // Square check box: 2px border in CheckBoxBrush and the glyph in CheckBrush.
                VERIFY_IS_TRUE(SameThickness(border->BorderThickness, 2.0));
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(border->BorderBrush, checkBox));
                auto glyph = dynamic_cast<xaml_controls::FontIcon^>(border->Child);
                VERIFY_IS_TRUE(glyph && ControlHelper::AreSameObject(glyph->Foreground, checkGlyph));
            }
        });

        // Pressed and released (press/unpress animation commands of the square chrome).
        GoToState(item, L"Pressed");
        GoToState(item, L"Normal");

        RunOnUIThread([&]() { item->IsSelected = true; });
        TestServices::WindowHelper->WaitForIdle();
        GoToState(item, L"Selected");
        RunOnUIThread([&]()
        {
            auto border = CheckBoxBorderOf(PresenterOf(item));
            VERIFY_IS_NOT_NULL(border);
            if (border)
            {
                // Selected: check box and glyph take the item's selected foreground.
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(border->BorderBrush, selectedForeground));
                auto glyph = dynamic_cast<xaml_controls::FontIcon^>(border->Child);
                VERIFY_IS_TRUE(glyph && ControlHelper::AreSameObject(glyph->Foreground, selectedForeground));
            }
        });

        // The selected background is drawn under the content (right part of the item, away from check box and text).
        {
            auto selected = CaptureElement(item);
            ::Windows::UI::Color color = {};
            VERIFY_IS_TRUE(PixelAt(*selected, 0.9, 0.5, &color));
            LOG_OUTPUT(L"Selected pixel: %d %d %d %d", color.A, color.R, color.G, color.B);
            VERIFY_IS_TRUE(IsCloseTo(color, 255, 0, 0));
        }

        RunOnUIThread([&]() { item->IsSelected = false; });
        TestServices::WindowHelper->WaitForIdle();
        GoToState(item, L"Normal");
        RunOnUIThread([&]()
        {
            auto border = CheckBoxBorderOf(PresenterOf(item));
            VERIFY_IS_TRUE(border && ControlHelper::AreSameObject(border->BorderBrush, checkBox));
        });
        {
            auto normal = CaptureElement(item);
            ::Windows::UI::Color color = {};
            VERIFY_IS_TRUE(PixelAt(*normal, 0.9, 0.5, &color));
            LOG_OUTPUT(L"Normal pixel: %d %d %d %d", color.A, color.R, color.G, color.B);
            VERIFY_IS_TRUE(IsCloseTo(color, 255, 255, 255));
        }

        // Pointer over an unselected item: the pointer-over background is drawn under the content instead.
        GoToState(item, L"PointerOver");
        {
            auto pointerOver = CaptureElement(item);
            ::Windows::UI::Color color = {};
            VERIFY_IS_TRUE(PixelAt(*pointerOver, 0.9, 0.5, &color));
            LOG_OUTPUT(L"PointerOver pixel: %d %d %d %d", color.A, color.R, color.G, color.B);
            VERIFY_IS_TRUE(IsCloseTo(color, 0, 0, 255));
        }
        GoToState(item, L"Normal");

        // The square chrome applies the disabled opacity to the item itself.
        GoToState(item, L"Disabled");
        RunOnUIThread([&]() { VERIFY_IS_LESS_THAN(std::abs(item->Opacity - 0.3), 0.001); });
        GoToState(item, L"Enabled");
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(1.0, item->Opacity); });
    }

    void ListViewItemChromeCoverageIntegrationTests::OldStyleGridViewItemOverlayCheckBox()
    {
        TestCleanupWrapper cleanup;
        RoundedChromeResourceOverride squared(false);

        auto list = LoadList(L"GridView", L"SelectionMode='Multiple'", L"<Setter Property='Height' Value='100'/><Setter Property='Width' Value='100'/>");
        if (!list)
        {
            return;
        }
        auto checkBox = MakeSolid(255, 128, 128, 128);
        auto selectedBackground = MakeSolid(255, 255, 0, 0);
        auto pointerOverBackground = MakeSolid(255, 0, 0, 255);
        xaml_primitives::SelectorItem^ item = nullptr;
        RunOnUIThread([&]()
        {
            item = ItemAt(list, 0);
            auto presenter = PresenterOf(item);
            if (presenter)
            {
                presenter->CheckBoxBrush = checkBox;
                presenter->SelectedBackground = selectedBackground;
                presenter->PointerOverBackground = pointerOverBackground;
            }
        });
        if (!item)
        {
            return;
        }

        GoToState(item, L"MultiSelectEnabled");
        RunOnUIThread([&]()
        {
            auto border = CheckBoxBorderOf(PresenterOf(item));
            VERIFY_IS_NOT_NULL(border);
            if (border)
            {
                VERIFY_ARE_EQUAL(0.0, border->Margin.Left);
                VERIFY_ARE_EQUAL(2.0, border->Margin.Top);
                VERIFY_ARE_EQUAL(2.0, border->Margin.Right);
                VERIFY_ARE_EQUAL(0.0, border->Margin.Bottom);
                VERIFY_ARE_EQUAL(xaml::HorizontalAlignment::Right, border->HorizontalAlignment);
                VERIFY_ARE_EQUAL(xaml::VerticalAlignment::Top, border->VerticalAlignment);
                VERIFY_IS_TRUE(SameThickness(border->BorderThickness, 0.0));
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(border->Background, checkBox));
            }
            item->IsSelected = true;
        });
        TestServices::WindowHelper->WaitForIdle();
        GoToState(item, L"Selected");
        RunOnUIThread([&]()
        {
            auto border = CheckBoxBorderOf(PresenterOf(item));
            VERIFY_IS_TRUE(border && ControlHelper::AreSameObject(border->Background, selectedBackground));
        });
        {
            // The unfocused selected GridViewItem gets a SelectedBackground frame drawn over its content (top edge, away from
            // the check box in the top-right corner).
            auto selected = CaptureElement(item);
            ::Windows::UI::Color color = {};
            VERIFY_IS_TRUE(PixelAt(*selected, 0.5, 0.01, &color));
            LOG_OUTPUT(L"Selected frame pixel: %d %d %d %d", color.A, color.R, color.G, color.B);
            VERIFY_IS_TRUE(IsCloseTo(color, 255, 0, 0));
        }
        GoToState(item, L"PointerOverSelected");
        GoToState(item, L"PressedSelected");
        GoToState(item, L"Selected");
    }

    void ListViewItemChromeCoverageIntegrationTests::RoundedChromeRuntimeFeatureOverrides()
    {
        TestCleanupWrapper cleanup;
        // Runs after the overrides below are restored, so the cached chrome style is re-evaluated for later tests.
        auto resetCaches = wil::scope_exit([]() { ClearChromeCaches(); });
        RoundedChromeResourceOverride squared(false);

        auto checkBoxCornerRadius = [](xaml::CornerRadius radius)
        {
            auto list = LoadList(L"ListView", L"SelectionMode='Multiple'", L"<Setter Property='Height' Value='60'/>");
            if (!list)
            {
                return -1.0;
            }
            xaml_primitives::SelectorItem^ item = nullptr;
            RunOnUIThread([&]()
            {
                item = ItemAt(list, 0);
                auto presenter = PresenterOf(item);
                if (presenter)
                {
                    presenter->CheckBoxCornerRadius = radius;
                }
            });
            if (!item)
            {
                return -1.0;
            }
            GoToState(item, L"MultiSelectEnabled");
            double result = -1.0;
            RunOnUIThread([&]()
            {
                auto border = CheckBoxBorderOf(PresenterOf(item));
                VERIFY_IS_NOT_NULL(border);
                if (border)
                {
                    result = border->CornerRadius.TopLeft;
                    LOG_OUTPUT(L"Check box corner radius %.2f, border thickness %.2f", result, border->BorderThickness.Left);
                }
            });
            return result;
        };

        {
            RuntimeEnabledFeatureOverride force(RuntimeFeatureBehavior::RuntimeEnabledFeature::ForceRoundedListViewBaseItemChrome, true);
            ClearChromeCaches();
            // Forced rounded chrome: an all-zero check box radius gets the default radius, an explicit one is kept.
            VERIFY_IS_GREATER_THAN(checkBoxCornerRadius(xaml::CornerRadiusHelper::FromUniformRadius(0)), 0.0);
            VERIFY_ARE_EQUAL(2.0, checkBoxCornerRadius(xaml::CornerRadiusHelper::FromUniformRadius(2)));

            // Deny wins over Force: the square chrome sets no check box radius. Release the rounded items first.
            RunOnUIThread([]() { TestServices::WindowHelper->WindowContent = nullptr; });
            TestServices::WindowHelper->WaitForIdle();
            RuntimeEnabledFeatureOverride deny(RuntimeFeatureBehavior::RuntimeEnabledFeature::DenyRoundedListViewBaseItemChrome, true);
            ClearChromeCaches();
            VERIFY_ARE_EQUAL(0.0, checkBoxCornerRadius(xaml::CornerRadiusHelper::FromUniformRadius(0)));

            // Release the items before the overrides are restored.
            RunOnUIThread([]() { TestServices::WindowHelper->WindowContent = nullptr; });
            TestServices::WindowHelper->WaitForIdle();
        }
    }

} } } } } }
