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
#include <cmath>
#include <thread>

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
        xaml_controls::ListViewBase^ LoadList(const wchar_t* type, const wchar_t* attributes, const wchar_t* itemSetters, float scale = 1.0f)
        {
            // Always pass the scale: SetWindowSizeOverride would remove the scale override and use the display's DPI.
            TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 500), scale);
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
            bool pixelsCompleted = false;
            std::vector<unsigned char> bytes;

            bool IsComplete() const
            {
                return pixelsCompleted && width > 0 && height > 0 && bytes.size() == static_cast<size_t>(width) * height * 4;
            }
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
                        capture->pixelsCompleted = true;
                    }
                    pixelsRead->Set();
                });
            });
            if (!pixelsRead->WaitForNoThrow(std::chrono::milliseconds(10000)))
            {
                VERIFY_FAIL(L"GetPixelsAsync did not complete.");
                return capture;
            }
            // A failed or partial capture must never satisfy an absence assertion such as FrameContainsColor == false.
            LOG_OUTPUT(L"Captured %dx%d, %llu bytes, pixels completed: %d", capture->width, capture->height, static_cast<unsigned long long>(capture->bytes.size()), capture->pixelsCompleted);
            VERIFY_IS_TRUE(capture->IsComplete());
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

        // True when an opaque pixel close to (r, g, b) lies within 'band' pixels of the capture's edges.
        bool FrameContainsColor(const Capture& capture, BYTE r, BYTE g, BYTE b, int band)
        {
            if (!capture.IsComplete())
            {
                VERIFY_FAIL(L"FrameContainsColor needs a complete capture.");
                return false;
            }
            for (int y = 0; y < capture.height; ++y)
            {
                for (int x = 0; x < capture.width; ++x)
                {
                    const bool inFrame = x < band || y < band || x >= capture.width - band || y >= capture.height - band;
                    const size_t offset = (static_cast<size_t>(y) * capture.width + x) * 4;
                    if (!inFrame || offset + 3 >= capture.bytes.size())
                    {
                        continue;
                    }
                    ::Windows::UI::Color color = {};
                    color.B = capture.bytes[offset];
                    color.G = capture.bytes[offset + 1];
                    color.R = capture.bytes[offset + 2];
                    color.A = capture.bytes[offset + 3];
                    if (color.A > 200 && IsCloseTo(color, r, g, b))
                    {
                        return true;
                    }
                }
            }
            return false;
        }

        // Must not run on the UI thread. True when the pixel 'inset' physical pixels in from the middle of every edge of
        // the item is opaque and close to (r, g, b).
        bool AllEdgesHaveColor(xaml::UIElement^ item, const std::wstring& label, BYTE r, BYTE g, BYTE b, double inset)
        {
            auto capture = CaptureElement(item);
            const double w = capture->width;
            const double h = capture->height;
            const struct { const wchar_t* edge; double fx; double fy; } points[] = {
                { L"left", inset / w, 0.5 }, { L"top", 0.5, inset / h }, { L"right", (w - inset) / w, 0.5 }, { L"bottom", 0.5, (h - inset) / h } };
            bool all = true;
            for (const auto& point : points)
            {
                ::Windows::UI::Color color = {};
                VERIFY_IS_TRUE(PixelAt(*capture, point.fx, point.fy, &color));
                LOG_OUTPUT(L"%s: %s edge pixel ARGB=(%d,%d,%d,%d)", label.c_str(), point.edge, color.A, color.R, color.G, color.B);
                all = all && color.A > 200 && IsCloseTo(color, r, g, b);
            }
            return all;
        }

        // Must not run on the UI thread. True when no edge-middle pixel 'inset' physical pixels in is close to (r, g, b).
        bool NoEdgeHasColor(xaml::UIElement^ item, const std::wstring& label, BYTE r, BYTE g, BYTE b, double inset)
        {
            auto capture = CaptureElement(item);
            const double w = capture->width;
            const double h = capture->height;
            const struct { const wchar_t* edge; double fx; double fy; } points[] = {
                { L"left", inset / w, 0.5 }, { L"top", 0.5, inset / h }, { L"right", (w - inset) / w, 0.5 }, { L"bottom", 0.5, (h - inset) / h } };
            bool none = true;
            for (const auto& point : points)
            {
                ::Windows::UI::Color color = {};
                VERIFY_IS_TRUE(PixelAt(*capture, point.fx, point.fy, &color));
                LOG_OUTPUT(L"%s: %s edge pixel ARGB=(%d,%d,%d,%d)", label.c_str(), point.edge, color.A, color.R, color.G, color.B);
                none = none && !(color.A > 200 && IsCloseTo(color, r, g, b));
            }
            return none;
        }

        // Must not run on the UI thread. True when pixel (0, 0) of any corner, in physical pixels, is close to (r, g, b).
        // That pixel lies outside a CornerRadius=4 clip, so a rounded item never paints it.
        bool AnyOuterCornerHasColor(xaml::UIElement^ item, const std::wstring& label, BYTE r, BYTE g, BYTE b)
        {
            auto capture = CaptureElement(item);
            const double w = capture->width;
            const double h = capture->height;
            const struct { const wchar_t* corner; double fx; double fy; } points[] = {
                { L"top-left", 0.5 / w, 0.5 / h }, { L"top-right", (w - 0.5) / w, 0.5 / h },
                { L"bottom-left", 0.5 / w, (h - 0.5) / h }, { L"bottom-right", (w - 0.5) / w, (h - 0.5) / h } };
            bool any = false;
            for (const auto& point : points)
            {
                ::Windows::UI::Color color = {};
                VERIFY_IS_TRUE(PixelAt(*capture, point.fx, point.fy, &color));
                LOG_OUTPUT(L"%s: %s outer corner pixel ARGB=(%d,%d,%d,%d)", label.c_str(), point.corner, color.A, color.R, color.G, color.B);
                any = any || (color.A > 200 && IsCloseTo(color, r, g, b));
            }
            return any;
        }
        // Must not run on the UI thread. Pixel (1, 1) of every corner, in physical pixels: inside a CornerRadius=4 clip
        // and on a continuous rounded 1px outline, but outside the square 1px border the item chrome draws.
        bool AnyInnerCornerHasColor(xaml::UIElement^ item, const std::wstring& label, BYTE r, BYTE g, BYTE b)
        {
            auto capture = CaptureElement(item);
            const double w = capture->width;
            const double h = capture->height;
            const struct { const wchar_t* corner; double fx; double fy; } points[] = {
                { L"top-left", 1.5 / w, 1.5 / h }, { L"top-right", (w - 1.5) / w, 1.5 / h },
                { L"bottom-left", 1.5 / w, (h - 1.5) / h }, { L"bottom-right", (w - 1.5) / w, (h - 1.5) / h } };
            bool any = false;
            for (const auto& point : points)
            {
                ::Windows::UI::Color color = {};
                VERIFY_IS_TRUE(PixelAt(*capture, point.fx, point.fy, &color));
                LOG_OUTPUT(L"%s: %s corner pixel ARGB=(%d,%d,%d,%d)", label.c_str(), point.corner, color.A, color.R, color.G, color.B);
                any = any || (color.A > 200 && IsCloseTo(color, r, g, b));
            }
            return any;
        }

        // True when 'value' DIPs are a whole number of physical pixels at the given scale.
        bool IsSnapped(double value, double scale)
        {
            const double physical = value * scale;
            return std::abs(physical - std::round(physical)) < 0.01;
        }

        // Keeps the application focus visual kind for the test and restores the previous kind afterwards.
        class FocusVisualKindOverride
        {
        public:
            explicit FocusVisualKindOverride(xaml::FocusVisualKind kind)
            {
                RunOnUIThread([&]()
                {
                    m_previous = xaml::Application::Current->FocusVisualKind;
                    xaml::Application::Current->FocusVisualKind = kind;
                });
            }

            ~FocusVisualKindOverride()
            {
                try
                {
                    const auto previous = m_previous;
                    RunOnUIThread([previous]() { xaml::Application::Current->FocusVisualKind = previous; });
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Restoring Application.FocusVisualKind failed.");
                }
            }

        private:
            xaml::FocusVisualKind m_previous = xaml::FocusVisualKind::HighVisibility;
        };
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

            if (!isGridView)
            {
                // The other items of the same multi-item drag (MultipleDraggingSecondary) show no count overlay.
                xaml_primitives::SelectorItem^ secondary = nullptr;
                std::vector<xaml_controls::Border^> secondaryBefore;
                RunOnUIThread([&]()
                {
                    secondary = ItemAt(list, 1);
                    secondaryBefore = DirectBordersOf(PresenterOf(secondary));
                });
                if (!secondary)
                {
                    return;
                }
                GoToState(secondary, L"MultipleDraggingSecondary");
                RunOnUIThread([&]()
                {
                    const auto during = DirectBordersOf(PresenterOf(secondary));
                    LOG_OUTPUT(L"Secondary item: %u borders before, %u during the drag", static_cast<unsigned int>(secondaryBefore.size()), static_cast<unsigned int>(during.size()));
                    VERIFY_ARE_EQUAL(secondaryBefore.size(), during.size());
                });
                GoToState(secondary, L"NotDragging");
            }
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

        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 500), 1.0f);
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
        auto checkThird = MakeSolid(255, 64, 0, 64);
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

        GoToState(item, L"Selected");
        RunOnUIThread([&]() { PresenterOf(item)->CheckBrush = checkAgain; });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(glyphForeground(), checkAgain));
        });

        // Pressed while selected: a CheckBrush change keeps the glyph in CheckPressedBrush.
        GoToState(item, L"PressedSelected");
        RunOnUIThread([&]() { PresenterOf(item)->CheckBrush = checkThird; });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(glyphForeground(), checkPressed));
        });
        GoToState(item, L"Selected");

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

    void ListViewItemChromeCoverageIntegrationTests::RoundedGridViewItemOuterBorderFollowsPointerOverAndDisabledStates()
    {
        TestCleanupWrapper cleanup;
        RoundedChromeResourceOverride rounded(true);

        auto list = LoadList(L"GridView", L"SelectionMode='Multiple'", L"<Setter Property='Height' Value='100'/><Setter Property='Width' Value='100'/>");
        if (!list)
        {
            return;
        }
        auto selectedPointerOverBorder = MakeSolid(255, 0, 0, 200);
        auto pointerOverBorder = MakeSolid(255, 0, 160, 0);
        xaml_primitives::SelectorItem^ item = nullptr;
        RunOnUIThread([&]()
        {
            item = ItemAt(list, 0);
            auto presenter = PresenterOf(item);
            if (presenter)
            {
                presenter->SelectedBorderBrush = Solid(255, 200, 0, 0);
                presenter->SelectedPointerOverBorderBrush = selectedPointerOverBorder;
                presenter->PointerOverBorderBrush = pointerOverBorder;
                presenter->SelectedBorderThickness = xaml::ThicknessHelper::FromUniformLength(4);
            }
        });
        if (!item)
        {
            return;
        }

        // Selected and pointed at: the outer border uses the selected pointer-over brush and SelectedBorderThickness.
        GoToState(item, L"PointerOverSelected");
        RunOnUIThread([&]()
        {
            auto outer = BorderWithBorderBrush(PresenterOf(item), selectedPointerOverBorder);
            VERIFY_IS_NOT_NULL(outer);
            VERIFY_IS_TRUE(outer && SameThickness(outer->BorderThickness, 4.0));
        });

        // Unselected while the pointer stays over it: the outer border switches to PointerOverBorderBrush and the 1px default.
        GoToState(item, L"PointerOver");
        RunOnUIThread([&]()
        {
            auto presenter = PresenterOf(item);
            auto outer = BorderWithBorderBrush(presenter, pointerOverBorder);
            VERIFY_IS_NOT_NULL(outer);
            VERIFY_IS_TRUE(outer && SameThickness(outer->BorderThickness, 1.0));
            VERIFY_IS_NULL(BorderWithBorderBrush(presenter, selectedPointerOverBorder));
        });

        // A disabled item shows no pointer-over border...
        GoToState(item, L"Disabled");
        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(BorderWithBorderBrush(PresenterOf(item), pointerOverBorder));
        });

        // ...and gets it back when it is enabled again while the pointer is still over it.
        GoToState(item, L"Enabled");
        RunOnUIThread([&]()
        {
            auto outer = BorderWithBorderBrush(PresenterOf(item), pointerOverBorder);
            VERIFY_IS_NOT_NULL(outer);
            VERIFY_IS_TRUE(outer && SameThickness(outer->BorderThickness, 1.0));
        });

        GoToState(item, L"Normal");
        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(BorderWithBorderBrush(PresenterOf(item), pointerOverBorder));
        });
    }

    void ListViewItemChromeCoverageIntegrationTests::SelectionIndicatorRuntimeFeatureOverrides()
    {
        TestCleanupWrapper cleanup;
        auto resetCaches = wil::scope_exit([]() { ClearChromeCaches(); });

        // Loads a single-selection ListView, selects item 0 and returns its selection indicator (found by its brush), or null.
        auto selectedIndicator = [](xaml::CornerRadius radius) -> xaml_controls::Border^
        {
            auto list = LoadList(L"ListView", L"SelectionMode='Single'", L"<Setter Property='Height' Value='60'/>");
            if (!list)
            {
                return nullptr;
            }
            auto red = MakeSolid(255, 255, 0, 0);
            xaml_primitives::SelectorItem^ item = nullptr;
            RunOnUIThread([&]()
            {
                item = ItemAt(list, 0);
                auto presenter = PresenterOf(item);
                if (presenter)
                {
                    presenter->SelectionIndicatorVisualEnabled = true;
                    presenter->SelectionIndicatorBrush = red;
                    presenter->SelectionIndicatorPointerOverBrush = red;
                    presenter->SelectionIndicatorPressedBrush = red;
                    presenter->SelectionIndicatorCornerRadius = radius;
                }
                safe_cast<xaml_controls::ListView^>(list)->SelectedIndex = 0;
            });
            TestServices::WindowHelper->WaitForIdle();
            xaml_controls::Border^ indicator = nullptr;
            RunOnUIThread([&]()
            {
                if (item)
                {
                    indicator = BorderWithBackground(PresenterOf(item), red);
                }
            });
            return indicator;
        };
        auto releaseItems = []()
        {
            RunOnUIThread([]() { TestServices::WindowHelper->WindowContent = nullptr; });
            TestServices::WindowHelper->WaitForIdle();
        };

        {
            RoundedChromeResourceOverride rounded(true);
            RuntimeEnabledFeatureOverride force(RuntimeFeatureBehavior::RuntimeEnabledFeature::ForceSelectionIndicatorVisualEnabled, true);
            VERIFY_IS_NOT_NULL(selectedIndicator(xaml::CornerRadiusHelper::FromUniformRadius(1)));
            releaseItems();

            // DenySelectionIndicatorVisualEnabled wins over Force and over SelectionIndicatorVisualEnabled=True.
            RuntimeEnabledFeatureOverride deny(RuntimeFeatureBehavior::RuntimeEnabledFeature::DenySelectionIndicatorVisualEnabled, true);
            VERIFY_IS_NULL(selectedIndicator(xaml::CornerRadiusHelper::FromUniformRadius(1)));
            releaseItems();
        }

        {
            // Rounded chrome forced although the theme resource disables it: an all-zero indicator radius gets the default
            // radius, an explicit one is kept.
            RoundedChromeResourceOverride squared(false);
            RuntimeEnabledFeatureOverride forceRounded(RuntimeFeatureBehavior::RuntimeEnabledFeature::ForceRoundedListViewBaseItemChrome, true);
            RuntimeEnabledFeatureOverride forceIndicator(RuntimeFeatureBehavior::RuntimeEnabledFeature::ForceSelectionIndicatorVisualEnabled, true);
            ClearChromeCaches();

            double radius = -1;
            {
                auto indicator = selectedIndicator(xaml::CornerRadiusHelper::FromUniformRadius(0));
                VERIFY_IS_NOT_NULL(indicator);
                RunOnUIThread([&]() { radius = indicator ? indicator->CornerRadius.TopLeft : -1; });
                LOG_OUTPUT(L"Indicator radius with an all-zero SelectionIndicatorCornerRadius: %.2f", radius);
                VERIFY_IS_GREATER_THAN(radius, 0.0);
            }
            releaseItems();
            {
                auto indicator = selectedIndicator(xaml::CornerRadiusHelper::FromUniformRadius(1));
                VERIFY_IS_NOT_NULL(indicator);
                RunOnUIThread([&]() { radius = indicator ? indicator->CornerRadius.TopLeft : -1; });
                VERIFY_ARE_EQUAL(1.0, radius);
            }
            releaseItems();
        }
    }

    void ListViewItemChromeCoverageIntegrationTests::ChromeBordersSnapToWholePixelsAtFractionalScale()
    {
        TestCleanupWrapper cleanup;
        RoundedChromeResourceOverride rounded(true);
        RuntimeEnabledFeatureOverride indicator(RuntimeFeatureBehavior::RuntimeEnabledFeature::ForceSelectionIndicatorVisualEnabled, true);
        const float scale = 1.5f;

        // Multi-select check box of an unselected rounded ListView item: 20px square with a 1px border (1.5 physical pixels
        // unrounded).
        {
            auto list = LoadList(L"ListView", L"SelectionMode='Multiple'", L"<Setter Property='Height' Value='60'/>", scale);
            if (!list)
            {
                return;
            }
            xaml_primitives::SelectorItem^ item = nullptr;
            RunOnUIThread([&]()
            {
                item = ItemAt(list, 0);
                VERIFY_ARE_EQUAL(static_cast<double>(scale), list->XamlRoot->RasterizationScale);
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
                    LOG_OUTPUT(L"Check box: border %.3f, height %.3f, margin %.3f", border->BorderThickness.Left, border->Height, border->Margin.Left);
                    VERIFY_IS_GREATER_THAN(border->BorderThickness.Left, 0.0);
                    VERIFY_IS_TRUE(IsSnapped(border->BorderThickness.Left, scale));
                    VERIFY_IS_TRUE(IsSnapped(border->Height, scale));
                    VERIFY_IS_TRUE(IsSnapped(border->Margin.Left, scale));
                }
            });
        }

        // Selection indicator of a selected ListView item: 3px wide (4.5 physical pixels unrounded).
        {
            auto list = LoadList(L"ListView", L"SelectionMode='Single'", L"<Setter Property='Height' Value='60'/>", scale);
            if (!list)
            {
                return;
            }
            auto red = MakeSolid(255, 255, 0, 0);
            xaml_primitives::SelectorItem^ item = nullptr;
            RunOnUIThread([&]()
            {
                item = ItemAt(list, 0);
                auto presenter = PresenterOf(item);
                if (presenter)
                {
                    presenter->SelectionIndicatorBrush = red;
                    presenter->SelectionIndicatorPointerOverBrush = red;
                    presenter->SelectionIndicatorPressedBrush = red;
                }
                safe_cast<xaml_controls::ListView^>(list)->SelectedIndex = 0;
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                auto border = item ? BorderWithBackground(PresenterOf(item), red) : nullptr;
                VERIFY_IS_NOT_NULL(border);
                if (border)
                {
                    LOG_OUTPUT(L"Indicator: width %.3f, margin %.3f", border->Width, border->Margin.Left);
                    VERIFY_IS_LESS_THAN(std::abs(border->Width - 3.0), 1.0);
                    VERIFY_IS_TRUE(IsSnapped(border->Width, scale));
                    VERIFY_IS_TRUE(IsSnapped(border->Margin.Left, scale));
                }
            });
        }

        // Selected rounded GridView item with an opaque 1px SelectedBorderBrush: the nested inner border's -1px margin and
        // both border thicknesses snap; an unselected item under the pointer gets a snapped 1px pointer-over border.
        {
            auto list = LoadList(L"GridView", L"SelectionMode='Multiple'", L"<Setter Property='Height' Value='100'/><Setter Property='Width' Value='100'/>", scale);
            if (!list)
            {
                return;
            }
            auto outerBrush = MakeSolid(255, 200, 0, 0);
            auto innerBrush = MakeSolid(255, 255, 255, 255);
            auto pointerOverBrush = MakeSolid(255, 0, 160, 0);
            xaml_primitives::SelectorItem^ selected = nullptr;
            xaml_primitives::SelectorItem^ hovered = nullptr;
            RunOnUIThread([&]()
            {
                selected = ItemAt(list, 0);
                hovered = ItemAt(list, 1);
                for (auto item : { selected, hovered })
                {
                    auto presenter = PresenterOf(item);
                    if (presenter)
                    {
                        presenter->SelectedBorderBrush = outerBrush;
                        presenter->SelectedInnerBorderBrush = innerBrush;
                        presenter->PointerOverBorderBrush = pointerOverBrush;
                        presenter->SelectedBorderThickness = xaml::ThicknessHelper::FromUniformLength(1);
                    }
                }
                if (selected)
                {
                    selected->IsSelected = true;
                }
            });
            TestServices::WindowHelper->WaitForIdle();
            if (!selected || !hovered)
            {
                return;
            }
            RunOnUIThread([&]()
            {
                auto presenter = PresenterOf(selected);
                auto outer = BorderWithBorderBrush(presenter, outerBrush);
                auto inner = BorderWithBorderBrush(presenter, innerBrush);
                VERIFY_IS_NOT_NULL(outer);
                VERIFY_IS_NOT_NULL(inner);
                if (outer && inner)
                {
                    LOG_OUTPUT(L"Outer border %.3f; inner border %.3f, margin %.3f", outer->BorderThickness.Left, inner->BorderThickness.Left, inner->Margin.Left);
                    VERIFY_IS_TRUE(ControlHelper::AreSameObject(xaml_media::VisualTreeHelper::GetParent(inner), outer));
                    VERIFY_IS_GREATER_THAN(outer->BorderThickness.Left, 0.0);
                    VERIFY_IS_TRUE(IsSnapped(outer->BorderThickness.Left, scale));
                    VERIFY_IS_TRUE(IsSnapped(inner->BorderThickness.Left, scale));
                    VERIFY_IS_LESS_THAN(inner->Margin.Left, 0.0);
                    VERIFY_IS_TRUE(IsSnapped(inner->Margin.Left, scale));
                }
            });

            GoToState(hovered, L"PointerOver");
            RunOnUIThread([&]()
            {
                auto outer = BorderWithBorderBrush(PresenterOf(hovered), pointerOverBrush);
                VERIFY_IS_NOT_NULL(outer);
                if (outer)
                {
                    LOG_OUTPUT(L"Pointer-over border %.3f", outer->BorderThickness.Left);
                    VERIFY_IS_GREATER_THAN(outer->BorderThickness.Left, 0.0);
                    VERIFY_IS_TRUE(IsSnapped(outer->BorderThickness.Left, scale));
                }
            });
            GoToState(hovered, L"Normal");
        }
    }

    void ListViewItemChromeCoverageIntegrationTests::OldStyleListViewItemSelectedPointerOverAndPressedBackgrounds()
    {
        TestCleanupWrapper cleanup;
        RoundedChromeResourceOverride squared(false);

        auto list = LoadList(L"ListView", L"SelectionMode='Single'", L"<Setter Property='Height' Value='60'/><Setter Property='Background' Value='White'/>");
        if (!list)
        {
            return;
        }
        auto selected = MakeSolid(255, 255, 0, 0);
        auto selectedPointerOver = MakeSolid(255, 0, 0, 255);
        auto selectedPressed = MakeSolid(255, 0, 160, 0);
        xaml_primitives::SelectorItem^ item = nullptr;
        RunOnUIThread([&]()
        {
            item = ItemAt(list, 0);
            auto presenter = PresenterOf(item);
            if (presenter)
            {
                presenter->SelectedBackground = selected;
                presenter->SelectedPointerOverBackground = selectedPointerOver;
                presenter->SelectedPressedBackground = selectedPressed;
                // Background changes animate through the transition; each check waits for it to finish.
                presenter->BackgroundTransition = ref new xaml::BrushTransition();
            }
            safe_cast<xaml_controls::ListView^>(list)->SelectedIndex = 0;
        });
        TestServices::WindowHelper->WaitForIdle();
        if (!item)
        {
            return;
        }

        struct Step { const wchar_t* state; BYTE r; BYTE g; BYTE b; };
        const Step steps[] = {
            { L"Selected", 255, 0, 0 },
            { L"PointerOverSelected", 0, 0, 255 },
            { L"PressedSelected", 0, 160, 0 },
            { L"Selected", 255, 0, 0 },
        };
        for (const auto& step : steps)
        {
            GoToState(item, step.state);
            // The background transition animates the change: poll (bounded) until the capture shows the target color.
            ::Windows::UI::Color color = {};
            bool matched = false;
            for (int attempt = 0; attempt < 30 && !matched; ++attempt)
            {
                if (attempt > 0)
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                }
                TestServices::WindowHelper->WaitForIdle();
                auto capture = CaptureElement(item);
                matched = PixelAt(*capture, 0.9, 0.5, &color) && IsCloseTo(color, step.r, step.g, step.b);
            }
            LOG_OUTPUT(L"%s pixel: %d %d %d %d", step.state, color.A, color.R, color.G, color.B);
            VERIFY_IS_TRUE(matched);
        }
    }

    void ListViewItemChromeCoverageIntegrationTests::OldStyleGridViewItemFrameUsesStateBrushes()
    {
        TestCleanupWrapper cleanup;
        RoundedChromeResourceOverride squared(false);

        auto list = LoadList(L"GridView", L"SelectionMode='Single'", L"<Setter Property='Height' Value='100'/><Setter Property='Width' Value='100'/>");
        if (!list)
        {
            return;
        }
        xaml_primitives::SelectorItem^ item = nullptr;
        RunOnUIThread([&]()
        {
            item = ItemAt(list, 0);
            auto presenter = PresenterOf(item);
            if (presenter)
            {
                presenter->PointerOverBackground = Solid(255, 0, 0, 255);
                presenter->PressedBackground = Solid(255, 0, 160, 0);
                presenter->SelectedBackground = Solid(255, 255, 0, 0);
                presenter->SelectedPointerOverBackground = Solid(255, 255, 0, 255);
                presenter->SelectedPressedBackground = Solid(255, 0, 200, 200);
            }
        });
        if (!item)
        {
            return;
        }

        struct Step { const wchar_t* state; BYTE r; BYTE g; BYTE b; };
        auto verifyFrame = [&](const Step& step, const wchar_t* focus)
        {
            GoToState(item, step.state);
            auto capture = CaptureElement(item);
            const bool found = FrameContainsColor(*capture, step.r, step.g, step.b, 4);
            LOG_OUTPUT(L"%s (%s): state color in the frame: %d", step.state, focus, found ? 1 : 0);
            VERIFY_IS_TRUE(found);
        };

        // Unfocused: the chrome draws a frame in the state's brush over the content.
        verifyFrame({ L"PointerOver", 0, 0, 255 }, L"unfocused");
        verifyFrame({ L"Pressed", 0, 160, 0 }, L"unfocused");
        GoToState(item, L"Normal");
        {
            auto capture = CaptureElement(item);
            VERIFY_IS_FALSE(FrameContainsColor(*capture, 0, 0, 255, 4));
            VERIFY_IS_FALSE(FrameContainsColor(*capture, 0, 160, 0, 4));
        }

        // Keyboard focused: the system focus visual takes over the frame (CustomizeFocusRectangle hands it the state brush)
        // and is drawn by the focus manager outside the item's own content, so the chrome draws no frame of its own.
        RunOnUIThread([&]() { VERIFY_IS_TRUE(item->Focus(xaml::FocusState::Keyboard)); });
        TestServices::WindowHelper->WaitForIdle();
        auto verifyNoChromeFrame = [&](const Step& step)
        {
            GoToState(item, step.state);
            auto capture = CaptureElement(item);
            const bool found = FrameContainsColor(*capture, step.r, step.g, step.b, 4);
            LOG_OUTPUT(L"%s (focused): state color in the item's own frame: %d", step.state, found ? 1 : 0);
            VERIFY_IS_FALSE(found);
        };
        verifyNoChromeFrame({ L"PointerOver", 0, 0, 255 });
        RunOnUIThread([&]() { item->IsSelected = true; });
        TestServices::WindowHelper->WaitForIdle();
        verifyNoChromeFrame({ L"PointerOverSelected", 255, 0, 255 });
        verifyNoChromeFrame({ L"PressedSelected", 0, 200, 200 });

        // Once focus moves to another item, the chrome draws the state frame again.
        RunOnUIThread([&]()
        {
            auto other = ItemAt(list, 1);
            VERIFY_IS_TRUE(other && other->Focus(xaml::FocusState::Keyboard));
        });
        TestServices::WindowHelper->WaitForIdle();
        verifyFrame({ L"PointerOverSelected", 255, 0, 255 }, L"focus moved away");
        GoToState(item, L"Selected");
    }

    void ListViewItemChromeCoverageIntegrationTests::DottedLineFocusVisualIsDrawnByItemChrome()
    {
        TestCleanupWrapper cleanup;
        RoundedChromeResourceOverride rounded(true);
        FocusVisualKindOverride dotted(xaml::FocusVisualKind::DottedLine);

        for (const wchar_t* type : { L"ListView", L"GridView" })
        {
            const bool isGridView = std::wstring(type) == L"GridView";
            auto list = LoadList(type, L"SelectionMode='Single'", L"<Setter Property='Height' Value='100'/><Setter Property='Width' Value='100'/>");
            if (!list)
            {
                return;
            }
            xaml_primitives::SelectorItem^ item = nullptr;
            RunOnUIThread([&]()
            {
                item = ItemAt(list, 0);
                auto presenter = PresenterOf(item);
                if (presenter)
                {
                    presenter->FocusBorderBrush = Solid(255, 255, 0, 0);
                    presenter->FocusSecondaryBorderBrush = Solid(255, 0, 0, 255);
                    presenter->PointerOverBorderBrush = Solid(255, 0, 160, 0);
                    presenter->PointerOverBackground = Solid(255, 0, 160, 0);
                }
            });
            if (!item)
            {
                return;
            }

            {
                auto unfocused = CaptureElement(item);
                VERIFY_IS_FALSE(FrameContainsColor(*unfocused, 255, 0, 0, 3));
                VERIFY_IS_FALSE(FrameContainsColor(*unfocused, 0, 0, 255, 3));
            }

            // Keyboard focus: with dotted-line focus visuals the item chrome draws both focus brushes around the item.
            RunOnUIThread([&]() { VERIFY_IS_TRUE(item->Focus(xaml::FocusState::Keyboard)); });
            TestServices::WindowHelper->WaitForIdle();
            {
                auto focused = CaptureElement(item);
                const bool primary = FrameContainsColor(*focused, 255, 0, 0, 3);
                const bool secondary = FrameContainsColor(*focused, 0, 0, 255, 3);
                LOG_OUTPUT(L"%s focused: FocusBorderBrush %d, FocusSecondaryBorderBrush %d", type, primary ? 1 : 0, secondary ? 1 : 0);
                VERIFY_IS_TRUE(primary);
                VERIFY_IS_TRUE(secondary);
            }

            if (isGridView)
            {
                // A GridView (overlay) item under the pointer drops the secondary focus brush and keeps the primary one.
                GoToState(item, L"PointerOver");
                auto pointerOver = CaptureElement(item);
                const bool primary = FrameContainsColor(*pointerOver, 255, 0, 0, 3);
                const bool secondary = FrameContainsColor(*pointerOver, 0, 0, 255, 3);
                LOG_OUTPUT(L"GridView focused + PointerOver: FocusBorderBrush %d, FocusSecondaryBorderBrush %d", primary ? 1 : 0, secondary ? 1 : 0);
                VERIFY_IS_TRUE(primary);
                VERIFY_IS_FALSE(secondary);
                GoToState(item, L"Normal");
            }
        }
    }

    void ListViewItemChromeCoverageIntegrationTests::ItemBorderBrushIsDrawnWithRoundedCorners()
    {
        TestCleanupWrapper cleanup;
        RoundedChromeResourceOverride rounded(true);

        // Scale 1 left-to-right, and 125% right-to-left (layout rounding and a mirrored item).
        const struct { float scale; const wchar_t* attributes; } configs[] = { { 1.0f, L"" }, { 1.25f, L"FlowDirection='RightToLeft'" } };
        for (const auto& config : configs)
        {
            for (const wchar_t* type : { L"ListView", L"GridView" })
            {
                const std::wstring prefix = std::wstring(type) + (config.scale == 1.0f ? L" 100%" : L" 125% RTL");
                auto list = LoadList(type, config.attributes,
                    L"<Setter Property='Height' Value='100'/><Setter Property='Width' Value='100'/>"
                    L"<Setter Property='BorderBrush' Value='#FFFF0000'/><Setter Property='BorderThickness' Value='3'/>", config.scale);
                if (!list)
                {
                    return;
                }
                xaml_primitives::SelectorItem^ roundedItem = nullptr;
                xaml_primitives::SelectorItem^ squareItem = nullptr;
                xaml_primitives::ListViewItemPresenter^ roundedPresenter = nullptr;
                double cornerRadius = 0;
                RunOnUIThread([&]()
                {
                    roundedItem = ItemAt(list, 0);
                    squareItem = ItemAt(list, 1);
                    roundedPresenter = PresenterOf(roundedItem);
                    auto squarePresenter = PresenterOf(squareItem);
                    if (roundedPresenter && squarePresenter)
                    {
                        // Same value as the ListViewItemCornerRadius/GridViewItemCornerRadius theme resources.
                        roundedPresenter->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(4);
                        squarePresenter->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(0);
                        cornerRadius = roundedPresenter->CornerRadius.TopLeft;
                    }
                });
                TestServices::WindowHelper->WaitForIdle();
                VERIFY_ARE_EQUAL(4.0, cornerRadius);

                // CornerRadius 0 already draws the border on main; this is the control for the rounded case below.
                VERIFY_IS_TRUE(AllEdgesHaveColor(squareItem, prefix + L" CornerRadius=0", 255, 0, 0, 1.5));
                VERIFY_IS_TRUE(AllEdgesHaveColor(roundedItem, prefix + L" CornerRadius=4", 255, 0, 0, 1.5));

                // The rounded item's border follows its rounded corners: the outermost corner pixels stay unpainted,
                // while the square item paints them.
                VERIFY_IS_TRUE(AnyOuterCornerHasColor(squareItem, prefix + L" CornerRadius=0", 255, 0, 0));
                VERIFY_IS_FALSE(AnyOuterCornerHasColor(roundedItem, prefix + L" CornerRadius=4", 255, 0, 0));

                // A BorderBrush set at runtime on the rounded item replaces the drawn border.
                RunOnUIThread([&]() { roundedItem->BorderBrush = Solid(255, 0, 0, 255); });
                TestServices::WindowHelper->WaitForIdle();
                VERIFY_IS_TRUE(AllEdgesHaveColor(roundedItem, prefix + L" CornerRadius=4, runtime BorderBrush", 0, 0, 255, 1.5));

                // A 1px border is drawn along all four straight edges.
                RunOnUIThread([&]() { roundedItem->BorderThickness = xaml::ThicknessHelper::FromUniformLength(1); });
                TestServices::WindowHelper->WaitForIdle();
                VERIFY_IS_TRUE(AllEdgesHaveColor(roundedItem, prefix + L" CornerRadius=4, BorderThickness=1", 0, 0, 255, 0.5));

                // Not fixed by #6595, tracked separately: the item border is a square border cut by the rounded corner
                // clip, not a continuous rounded outline, so a 1px border leaves the inner corner pixels empty (as on main,
                // where no border is drawn at all). When the outline follow-up lands, this check flips.
                VERIFY_IS_FALSE(AnyInnerCornerHasColor(roundedItem, prefix + L" CornerRadius=4, BorderThickness=1", 0, 0, 255));

                // BorderThickness 0 or a null BorderBrush draws no border, as on main.
                RunOnUIThread([&]() { roundedItem->BorderThickness = xaml::ThicknessHelper::FromUniformLength(0); });
                TestServices::WindowHelper->WaitForIdle();
                VERIFY_IS_TRUE(NoEdgeHasColor(roundedItem, prefix + L" CornerRadius=4, BorderThickness=0", 0, 0, 255, 0.5));
                RunOnUIThread([&]()
                {
                    roundedItem->BorderThickness = xaml::ThicknessHelper::FromUniformLength(3);
                    roundedItem->BorderBrush = nullptr;
                });
                TestServices::WindowHelper->WaitForIdle();
                VERIFY_IS_TRUE(NoEdgeHasColor(roundedItem, prefix + L" CornerRadius=4, BorderBrush=null", 0, 0, 255, 1.5));
                VERIFY_IS_TRUE(NoEdgeHasColor(roundedItem, prefix + L" CornerRadius=4, BorderBrush=null", 255, 0, 0, 1.5));

                // CornerRadius back to 0 at runtime: the non-rounded path draws the border again.
                RunOnUIThread([&]()
                {
                    roundedItem->BorderBrush = Solid(255, 0, 0, 255);
                    roundedPresenter->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(0);
                });
                TestServices::WindowHelper->WaitForIdle();
                VERIFY_IS_TRUE(AllEdgesHaveColor(roundedItem, prefix + L" CornerRadius 4->0", 0, 0, 255, 1.5));
            }
        }
    }

    void ListViewItemChromeCoverageIntegrationTests::RoundedItemBorderMatchesSquareItemInStates()
    {
        TestCleanupWrapper cleanup;
        RoundedChromeResourceOverride rounded(true);

        // Oracle: the same item with presenter CornerRadius 0, which already draws the item border on main (over the
        // backplate and the selection borders). Try-to-break expected the GridView selection frame on top of the item
        // border, and a variant drawing the border under the children let the pointer-over backplate hide it; the
        // rounded item must match the square one in every state.
        for (const wchar_t* type : { L"ListView", L"GridView" })
        {
            auto list = LoadList(type, L"SelectionMode='Single'",
                L"<Setter Property='Height' Value='100'/><Setter Property='Width' Value='100'/>"
                L"<Setter Property='Background' Value='Transparent'/>"
                L"<Setter Property='BorderBrush' Value='#FFFF0000'/><Setter Property='BorderThickness' Value='3'/>");
            if (!list)
            {
                return;
            }
            xaml_primitives::SelectorItem^ roundedItem = nullptr;
            xaml_primitives::SelectorItem^ squareItem = nullptr;
            RunOnUIThread([&]()
            {
                roundedItem = ItemAt(list, 0);
                squareItem = ItemAt(list, 1);
                auto roundedPresenter = PresenterOf(roundedItem);
                auto squarePresenter = PresenterOf(squareItem);
                if (roundedPresenter && squarePresenter)
                {
                    roundedPresenter->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(4);
                    squarePresenter->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(0);
                    for (auto presenter : { roundedPresenter, squarePresenter })
                    {
                        presenter->PointerOverBackground = Solid(255, 0, 0, 255);
                        presenter->SelectedBackground = Solid(255, 0, 0, 255);
                        presenter->SelectedPointerOverBackground = Solid(255, 0, 0, 255);
                        presenter->SelectedBorderThickness = xaml::ThicknessHelper::FromUniformLength(2);
                        presenter->SelectedBorderBrush = Solid(255, 0, 160, 0);
                        presenter->SelectedPointerOverBorderBrush = Solid(255, 0, 160, 0);
                        presenter->PointerOverBorderBrush = nullptr;
                        presenter->BackgroundTransition = nullptr;
                    }
                }
            });
            if (!roundedItem || !squareItem)
            {
                return;
            }
            TestServices::WindowHelper->WaitForIdle();

            for (const wchar_t* state : { L"Normal", L"PointerOver", L"Selected", L"PointerOverSelected", L"Normal" })
            {
                GoToState(squareItem, state);
                GoToState(roundedItem, state);
                const std::wstring label = std::wstring(type) + L" " + state;
                auto square = CaptureElement(squareItem);
                auto roundedCapture = CaptureElement(roundedItem);
                const struct { const wchar_t* edge; double fx; double fy; } points[] = {
                    { L"left", 1.5 / square->width, 0.5 }, { L"top", 0.5, 1.5 / square->height },
                    { L"right", (square->width - 1.5) / square->width, 0.5 }, { L"bottom", 0.5, (square->height - 1.5) / square->height } };
                for (const auto& point : points)
                {
                    ::Windows::UI::Color expected = {};
                    ::Windows::UI::Color actual = {};
                    VERIFY_IS_TRUE(PixelAt(*square, point.fx, point.fy, &expected));
                    VERIFY_IS_TRUE(PixelAt(*roundedCapture, point.fx, point.fy, &actual));
                    LOG_OUTPUT(L"%s %s edge: CornerRadius=0 ARGB=(%d,%d,%d,%d), CornerRadius=4 ARGB=(%d,%d,%d,%d)", label.c_str(), point.edge,
                        expected.A, expected.R, expected.G, expected.B, actual.A, actual.R, actual.G, actual.B);
                    VERIFY_IS_TRUE(std::abs(expected.A - actual.A) <= 8 && IsCloseTo(actual, expected.R, expected.G, expected.B));
                }
            }
            // In Normal the item border is what both show.
            VERIFY_IS_TRUE(AllEdgesHaveColor(roundedItem, std::wstring(type) + L" Normal CornerRadius=4", 255, 0, 0, 1.5));
        }
    }
    void ListViewItemChromeCoverageIntegrationTests::RoundedItemBorderMatchesSquareItemAcrossDragStates()
    {
        TestCleanupWrapper cleanup;
        RoundedChromeResourceOverride rounded(true);

        for (const wchar_t* type : { L"ListView", L"GridView" })
        {
            auto list = LoadList(type, L"SelectionMode='Extended'",
                L"<Setter Property='Height' Value='100'/><Setter Property='Width' Value='100'/>"
                L"<Setter Property='Background' Value='Transparent'/>"
                L"<Setter Property='BorderBrush' Value='#80FF0000'/><Setter Property='BorderThickness' Value='3'/>");
            if (!list)
            {
                return;
            }
            xaml_primitives::SelectorItem^ roundedItem = nullptr;
            xaml_primitives::SelectorItem^ squareItem = nullptr;
            RunOnUIThread([&]()
            {
                roundedItem = ItemAt(list, 0);
                squareItem = ItemAt(list, 1);
                auto roundedPresenter = PresenterOf(roundedItem);
                auto squarePresenter = PresenterOf(squareItem);
                if (roundedPresenter && squarePresenter)
                {
                    roundedPresenter->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(4);
                    squarePresenter->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(0);
                }
            });
            if (!roundedItem || !squareItem)
            {
                return;
            }
            TestServices::WindowHelper->WaitForIdle();
            auto baseline = CaptureElement(squareItem);
            if (!baseline->IsComplete())
            {
                return;
            }

            // Alpha 128 exposes duplicate primary/secondary borders that an opaque brush would hide.
            const wchar_t* states[] = {
                L"Dragging", L"NotDragging",
                L"Reordering", L"NotDragging",
                L"MultipleDraggingPrimary", L"DraggedPlaceholder", L"NotDragging",
                L"MultipleReorderingPrimary", L"ReorderedPlaceholder", L"NotDragging" };
            for (const wchar_t* state : states)
            {
                GoToState(squareItem, state);
                GoToState(roundedItem, state);
                auto square = CaptureElement(squareItem);
                auto roundedCapture = CaptureElement(roundedItem);
                if (!square->IsComplete() || !roundedCapture->IsComplete())
                {
                    return;
                }
                VERIFY_ARE_EQUAL(square->width, roundedCapture->width);
                VERIFY_ARE_EQUAL(square->height, roundedCapture->height);
                const struct { const wchar_t* edge; double fx; double fy; } points[] = {
                    { L"left", 1.5 / square->width, 0.5 }, { L"top", 0.5, 1.5 / square->height },
                    { L"right", (square->width - 1.5) / square->width, 0.5 }, { L"bottom", 0.5, (square->height - 1.5) / square->height } };
                for (const auto& point : points)
                {
                    ::Windows::UI::Color initial = {};
                    ::Windows::UI::Color expected = {};
                    ::Windows::UI::Color actual = {};
                    VERIFY_IS_TRUE(PixelAt(*baseline, point.fx, point.fy, &initial));
                    VERIFY_IS_TRUE(PixelAt(*square, point.fx, point.fy, &expected));
                    VERIFY_IS_TRUE(PixelAt(*roundedCapture, point.fx, point.fy, &actual));
                    LOG_OUTPUT(L"%s %s %s edge: initial square ARGB=(%d,%d,%d,%d), square ARGB=(%d,%d,%d,%d), rounded ARGB=(%d,%d,%d,%d)",
                        type, state, point.edge, initial.A, initial.R, initial.G, initial.B,
                        expected.A, expected.R, expected.G, expected.B, actual.A, actual.R, actual.G, actual.B);
                    VERIFY_IS_TRUE(std::abs(expected.A - actual.A) <= 8 && IsCloseTo(actual, expected.R, expected.G, expected.B));
                    if (std::wstring(state) == L"NotDragging")
                    {
                        VERIFY_IS_TRUE(std::abs(initial.A - actual.A) <= 8 && IsCloseTo(actual, initial.R, initial.G, initial.B));
                    }
                }
            }
        }
    }

    void ListViewItemChromeCoverageIntegrationTests::RoundedItemPresenterDrawsOnlyItemBorderOverContent()
    {
        TestCleanupWrapper cleanup;
        RoundedChromeResourceOverride rounded(true);
        FocusVisualKindOverride dotted(xaml::FocusVisualKind::DottedLine);

        for (const wchar_t* type : { L"ListView", L"GridView" })
        {
            const std::wstring prefix(type);
            auto list = LoadList(type, L"SelectionMode='Single'", L"<Setter Property='Height' Value='100'/><Setter Property='Width' Value='100'/>");
            if (!list)
            {
                return;
            }
            xaml_primitives::SelectorItem^ item = nullptr;
            RunOnUIThread([&]()
            {
                item = ItemAt(list, 0);
                auto presenter = PresenterOf(item);
                if (presenter)
                {
                    presenter->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(4);
                    presenter->FocusBorderBrush = Solid(255, 255, 0, 0);
                    presenter->FocusSecondaryBorderBrush = Solid(255, 0, 0, 255);
                    presenter->PlaceholderBackground = Solid(255, 255, 255, 0);
                    presenter->RevealBorderBrush = Solid(255, 0, 255, 255);
                    presenter->RevealBorderThickness = xaml::ThicknessHelper::FromUniformLength(3);
                }
            });
            if (!item)
            {
                return;
            }
            TestServices::WindowHelper->WaitForIdle();

            // Hit-testing does not read the drawn border: the item is found at its edge and corner the same way with
            // and without a BorderBrush.
            auto hitsItem = [&](double x, double y)
            {
                bool hit = false;
                RunOnUIThread([&]()
                {
                    const auto point = item->TransformToVisual(nullptr)->TransformPoint(wf::Point(static_cast<float>(x), static_cast<float>(y)));
                    for (auto element : xaml_media::VisualTreeHelper::FindElementsInHostCoordinates(point, item))
                    {
                        hit = hit || ControlHelper::AreSameObject(element, item);
                    }
                });
                return hit;
            };
            const bool edgeHitBefore = hitsItem(1.5, 50);
            const bool cornerHitBefore = hitsItem(0.5, 0.5);

            RunOnUIThread([&]()
            {
                item->BorderBrush = Solid(255, 0, 160, 0);
                item->BorderThickness = xaml::ThicknessHelper::FromUniformLength(3);
            });
            TestServices::WindowHelper->WaitForIdle();
            const bool edgeHitAfter = hitsItem(1.5, 50);
            const bool cornerHitAfter = hitsItem(0.5, 0.5);
            LOG_OUTPUT(L"%s hit-test edge %d->%d, corner %d->%d", type, edgeHitBefore, edgeHitAfter, cornerHitBefore, cornerHitAfter);
            VERIFY_ARE_EQUAL(edgeHitBefore, edgeHitAfter);
            VERIFY_ARE_EQUAL(cornerHitBefore, cornerHitAfter);

            // Keyboard focus with dotted-line focus visuals, in the data placeholder state.
            RunOnUIThread([&]() { VERIFY_IS_TRUE(item->Focus(xaml::FocusState::Keyboard)); });
            TestServices::WindowHelper->WaitForIdle();
            GoToState(item, L"DataPlaceholder");
            auto capture = CaptureElement(item);

            // The item border is drawn (#6595).
            VERIFY_IS_TRUE(AllEdgesHaveColor(item, prefix + L" CornerRadius=4 focused placeholder", 0, 160, 0, 1.5));

            // Not changed by #6595, tracked separately: for a presenter with a CornerRadius the rest of the over-content
            // layer (dotted-line focus, data placeholder fill, reveal border) is still not drawn, as on main.
            VERIFY_IS_FALSE(FrameContainsColor(*capture, 255, 0, 0, 3));
            VERIFY_IS_FALSE(FrameContainsColor(*capture, 0, 0, 255, 3));
            VERIFY_IS_FALSE(FrameContainsColor(*capture, 0, 255, 255, 3));
            ::Windows::UI::Color center = {};
            VERIFY_IS_TRUE(PixelAt(*capture, 0.5, 0.5, &center));
            LOG_OUTPUT(L"%s placeholder center pixel ARGB=(%d,%d,%d,%d)", type, center.A, center.R, center.G, center.B);
            VERIFY_IS_FALSE(center.A > 200 && IsCloseTo(center, 255, 255, 0));
            GoToState(item, L"DataAvailable");
        }
    }

    void ListViewItemChromeCoverageIntegrationTests::ItemBorderBrushIsDrawnWithGridViewItemPresenter()
    {
        TestCleanupWrapper cleanup;
        RoundedChromeResourceOverride rounded(true);

        // GridViewItemPresenter is the second presenter type the render walk's rounded-corner branch handles.
        for (const wchar_t* type : { L"ListView", L"GridView" })
        {
            auto list = LoadList(type, L"", (std::wstring(
                L"<Setter Property='Height' Value='100'/><Setter Property='Width' Value='100'/>"
                L"<Setter Property='BorderBrush' Value='#FFFF0000'/><Setter Property='BorderThickness' Value='3'/>"
                L"<Setter Property='Template'><Setter.Value><ControlTemplate TargetType='") + type + L"Item'>"
                L"<GridViewItemPresenter CornerRadius='4' ContentMargin='{TemplateBinding Padding}'/>"
                L"</ControlTemplate></Setter.Value></Setter>").c_str());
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
            VERIFY_IS_TRUE(AllEdgesHaveColor(item, std::wstring(type) + L" GridViewItemPresenter CornerRadius=4", 255, 0, 0, 1.5));
            VERIFY_IS_FALSE(AnyOuterCornerHasColor(item, std::wstring(type) + L" GridViewItemPresenter CornerRadius=4", 255, 0, 0));
        }
    }

    void ListViewItemChromeCoverageIntegrationTests::ItemBorderBrushIsDrawnAfterRetemplate()
    {
        TestCleanupWrapper cleanup;
        RoundedChromeResourceOverride rounded(true);

        for (const wchar_t* type : { L"ListViewItem", L"GridViewItem" })
        {
            const std::wstring prefix(type);
            TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 500), 1.0f);
            auto root = ItemsCoverage::LoadContent(ref new Platform::String((std::wstring(
                L"<Grid " ITEMS_COVERAGE_XMLNS L" Width='400' Height='500' HorizontalAlignment='Left' VerticalAlignment='Top' Background='Black'>"
                L"  <") + type + L" x:Name='item' Content='a' Width='100' Height='100' HorizontalAlignment='Left' VerticalAlignment='Top'"
                L"      BorderBrush='#FFFF0000' BorderThickness='3'>"
                L"    <" + type + L".Template><ControlTemplate TargetType='" + type + L"'>"
                L"      <ListViewItemPresenter CornerRadius='4' ContentMargin='{TemplateBinding Padding}'/>"
                L"    </ControlTemplate></" + type + L".Template>"
                L"  </" + type + L">"
                L"</Grid>").c_str()));
            if (!root)
            {
                return;
            }
            xaml_controls::Control^ item = nullptr;
            RunOnUIThread([&]() { item = safe_cast<xaml_controls::Control^>(root->FindName(L"item")); });
            VERIFY_IS_NOT_NULL(item);
            auto setTemplate = [&](const std::wstring& content)
            {
                RunOnUIThread([&]()
                {
                    item->Template = safe_cast<xaml_controls::ControlTemplate^>(xaml_markup::XamlReader::Load(ref new Platform::String((
                        std::wstring(L"<ControlTemplate " ITEMS_COVERAGE_XMLNS L" TargetType='") + type + L"'>" + content + L"</ControlTemplate>").c_str())));
                });
                TestServices::WindowHelper->WaitForIdle();
            };

            VERIFY_IS_TRUE(AllEdgesHaveColor(item, prefix + L" ListViewItemPresenter CornerRadius=4", 255, 0, 0, 1.5));

            // After the first show, a template without an item presenter: the template's Border draws the item border,
            // and a later BorderBrush change still reaches it.
            setTemplate(L"<Border BorderBrush='{TemplateBinding BorderBrush}' BorderThickness='{TemplateBinding BorderThickness}' CornerRadius='4'><ContentPresenter/></Border>");
            VERIFY_IS_TRUE(AllEdgesHaveColor(item, prefix + L" template without presenter", 255, 0, 0, 1.5));
            RunOnUIThread([&]() { item->BorderBrush = Solid(255, 0, 0, 255); });
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_IS_TRUE(AllEdgesHaveColor(item, prefix + L" template without presenter, runtime BorderBrush", 0, 0, 255, 1.5));

            // And back to a rounded item presenter.
            setTemplate(L"<ListViewItemPresenter CornerRadius='4' ContentMargin='{TemplateBinding Padding}'/>");
            VERIFY_IS_TRUE(AllEdgesHaveColor(item, prefix + L" ListViewItemPresenter CornerRadius=4 after retemplate", 0, 0, 255, 1.5));
        }
    }
    void ListViewItemChromeCoverageIntegrationTests::GradientBottomOnlyBorderMatchesSquareItemWithMixedCorners()
    {
        TestCleanupWrapper cleanup;
        RoundedChromeResourceOverride rounded(true);

        for (float scale : { 1.0f, 1.25f })
        {
            auto list = LoadList(L"GridView", L"SelectionMode='Single'",
                L"<Setter Property='Height' Value='100'/><Setter Property='Width' Value='100'/>"
                L"<Setter Property='Background' Value='Transparent'/>"
                L"<Setter Property='BorderThickness' Value='0,0,0,1'/>"
                L"<Setter Property='BorderBrush'><Setter.Value>"
                L"<LinearGradientBrush StartPoint='0,0' EndPoint='1,0'>"
                L"<GradientStop Color='#80FF0000' Offset='0'/>"
                L"<GradientStop Color='#800000FF' Offset='1'/>"
                L"</LinearGradientBrush>"
                L"</Setter.Value></Setter>", scale);
            if (!list)
            {
                return;
            }
            xaml_primitives::SelectorItem^ roundedItem = nullptr;
            xaml_primitives::SelectorItem^ squareItem = nullptr;
            RunOnUIThread([&]()
            {
                roundedItem = ItemAt(list, 0);
                squareItem = ItemAt(list, 1);
                auto roundedPresenter = PresenterOf(roundedItem);
                auto squarePresenter = PresenterOf(squareItem);
                if (roundedPresenter && squarePresenter)
                {
                    auto corners = xaml::CornerRadiusHelper::FromUniformRadius(0);
                    corners.BottomRight = 8;
                    corners.BottomLeft = 8;
                    roundedPresenter->CornerRadius = corners;
                    squarePresenter->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(0);
                }
            });
            if (!roundedItem || !squareItem)
            {
                return;
            }
            TestServices::WindowHelper->WaitForIdle();
            auto square = CaptureElement(squareItem);
            auto roundedCapture = CaptureElement(roundedItem);
            if (!square->IsComplete() || !roundedCapture->IsComplete())
            {
                return;
            }
            VERIFY_ARE_EQUAL(square->width, roundedCapture->width);
            VERIFY_ARE_EQUAL(square->height, roundedCapture->height);

            // Sample only straight edges; the known thin-border corner gap is not part of this test.
            const struct { const wchar_t* edge; double fx; double fy; bool bottom; } points[] = {
                { L"left", 0.5 / square->width, 0.5, false },
                { L"top", 0.5, 0.5 / square->height, false },
                { L"right", (square->width - 0.5) / square->width, 0.5, false },
                { L"bottom quarter", 0.25, (square->height - 0.5) / square->height, true },
                { L"bottom middle", 0.5, (square->height - 0.5) / square->height, true },
                { L"bottom three quarters", 0.75, (square->height - 0.5) / square->height, true } };
            for (const auto& point : points)
            {
                ::Windows::UI::Color expected = {};
                ::Windows::UI::Color actual = {};
                VERIFY_IS_TRUE(PixelAt(*square, point.fx, point.fy, &expected));
                VERIFY_IS_TRUE(PixelAt(*roundedCapture, point.fx, point.fy, &actual));
                LOG_OUTPUT(L"GridView scale %.2f %s: square ARGB=(%d,%d,%d,%d), mixed-corner ARGB=(%d,%d,%d,%d)",
                    scale, point.edge, expected.A, expected.R, expected.G, expected.B, actual.A, actual.R, actual.G, actual.B);
                if (point.bottom)
                {
                    VERIFY_IS_TRUE(std::abs(static_cast<int>(expected.A) - 128) <= 8);
                }
                else
                {
                    VERIFY_IS_TRUE(expected.A <= 8);
                }
                VERIFY_IS_TRUE(std::abs(expected.A - actual.A) <= 8 && IsCloseTo(actual, expected.R, expected.G, expected.B));
            }
        }
    }

} } } } } }
