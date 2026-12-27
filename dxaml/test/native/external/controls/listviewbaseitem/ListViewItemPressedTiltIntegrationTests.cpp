// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ListViewItemPressedTiltIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include <cmath>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ListViewBaseItem {

    namespace
    {
        const double c_tolerance = 0.01;

        bool AreSameObject(Platform::Object^ first, Platform::Object^ second)
        {
            if (first == nullptr || second == nullptr)
            {
                return (first == nullptr) && (second == nullptr);
            }

            Microsoft::WRL::ComPtr<IUnknown> firstIdentity;
            Microsoft::WRL::ComPtr<IUnknown> secondIdentity;
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(first)->QueryInterface(IID_PPV_ARGS(&firstIdentity)));
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(second)->QueryInterface(IID_PPV_ARGS(&secondIdentity)));
            return firstIdentity.Get() == secondIdentity.Get();
        }

        // Merges a dictionary that turns the rounded ListViewItem chrome off for the lifetime of the object and
        // clears the framework's cached copy of that theme resource on entry and exit, so other tests see the default again.
        class NonRoundedChromeScope
        {
        public:
            NonRoundedChromeScope()
            {
                RunOnUIThread([&]()
                {
                    m_dictionary = safe_cast<xaml::ResourceDictionary^>(xaml_markup::XamlReader::Load(
                        L"<ResourceDictionary xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                        L"  <x:Boolean x:Key='ListViewBaseItemRoundedChromeEnabled'>False</x:Boolean>"
                        L"</ResourceDictionary>"));
                    xaml::Application::Current->Resources->MergedDictionaries->Append(m_dictionary);
                    TestServices::Utilities->DeleteResourceDictionaryCaches();
                });
            }

            ~NonRoundedChromeScope()
            {
                RunOnUIThread([&]()
                {
                    auto mergedDictionaries = xaml::Application::Current->Resources->MergedDictionaries;
                    unsigned int index = 0;
                    if (mergedDictionaries->IndexOf(m_dictionary, &index))
                    {
                        mergedDictionaries->RemoveAt(index);
                    }
                    TestServices::Utilities->DeleteResourceDictionaryCaches();
                    m_dictionary = nullptr;
                });
            }

        private:
            xaml::ResourceDictionary^ m_dictionary = nullptr;
        };

        // Returns the uniform scale applied by the element's render transform (a CompositeTransform, or the
        // CompositeTransform/ScaleTransform inside a TransformGroup), or NaN if there is none.
        void GetRenderScale(xaml::UIElement^ element, double* scaleX, double* scaleY)
        {
            *scaleX = NAN;
            *scaleY = NAN;
            auto transform = element->RenderTransform;
            if (auto composite = dynamic_cast<xaml_media::CompositeTransform^>(transform))
            {
                *scaleX = composite->ScaleX;
                *scaleY = composite->ScaleY;
            }
            else if (auto group = dynamic_cast<xaml_media::TransformGroup^>(transform))
            {
                for (unsigned int i = 0; i < group->Children->Size; ++i)
                {
                    if (auto childComposite = dynamic_cast<xaml_media::CompositeTransform^>(group->Children->GetAt(i)))
                    {
                        *scaleX = childComposite->ScaleX;
                        *scaleY = childComposite->ScaleY;
                    }
                    else if (auto childScale = dynamic_cast<xaml_media::ScaleTransform^>(group->Children->GetAt(i)))
                    {
                        *scaleX = childScale->ScaleX;
                        *scaleY = childScale->ScaleY;
                    }
                }
            }
        }
    }

    bool ListViewItemPressedTiltIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ListViewItemPressedTiltIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ListViewItemPressedTiltIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ListViewItemPressedTiltIntegrationTests::PressedStateTiltsContentWithoutRoundedChrome()
    {
        TestCleanupWrapper cleanup;
        NonRoundedChromeScope nonRoundedChrome;

        xaml_controls::ListView^ listView = nullptr;
        xaml_controls::ListViewItem^ listViewItem = nullptr;
        xaml::FrameworkElement^ content = nullptr;
        auto releaseOnUIThread = wil::scope_exit([&]()
        {
            RunOnUIThread([&]()
            {
                listView = nullptr;
                listViewItem = nullptr;
                content = nullptr;
            });
        });
        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::ListView, Loaded);

        RunOnUIThread([&]()
        {
            listView = safe_cast<xaml_controls::ListView^>(xaml_markup::XamlReader::Load(
                L"<ListView xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"    Width='300' Height='200' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"  <ListView.ItemTemplate>"
                L"    <DataTemplate><Border x:Name='itemRoot' Width='100' Height='40' Background='Red'/></DataTemplate>"
                L"  </ListView.ItemTemplate>"
                L"  <x:String>Item 0</x:String>"
                L"  <x:String>Item 1</x:String>"
                L"</ListView>"));
            loadedRegistration.Attach(listView, [loadedEvent]() { loadedEvent->Set(); });
            TestServices::WindowHelper->WindowContent = listView;
        });
        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        double restingWidth = 0;
        double restingHeight = 0;
        double itemWidth = 0;
        double itemHeight = 0;
        RunOnUIThread([&]()
        {
            listViewItem = safe_cast<xaml_controls::ListViewItem^>(listView->ContainerFromIndex(0));
            VERIFY_IS_NOT_NULL(listViewItem);
            auto presenter = TreeHelper::GetVisualChildByType<xaml_primitives::ListViewItemPresenter>(listViewItem);
            VERIFY_IS_NOT_NULL(presenter, L"Precondition: the default ListViewItem template uses a ListViewItemPresenter.");
            content = safe_cast<xaml::FrameworkElement^>(TreeHelper::GetVisualChildByName(listViewItem, L"itemRoot"));
            VERIFY_IS_NOT_NULL(content);
            VERIFY_IS_TRUE(
                AreSameObject(xaml_media::VisualTreeHelper::GetParent(content), presenter),
                L"Precondition: the item content is the presenter's direct child, the element the tilt animation targets.");

            VERIFY_IS_NULL(content->Projection, L"Precondition: the content has no projection before it is pressed.");
            restingWidth = content->ActualWidth;
            restingHeight = content->ActualHeight;
            itemWidth = listViewItem->ActualWidth;
            itemHeight = listViewItem->ActualHeight;
            LOG_OUTPUT(L"Resting content %fx%f, item %fx%f", restingWidth, restingHeight, itemWidth, itemHeight);
        });

        // Pressed without transitions runs the pointer-down animation directly in its steady (fully pressed) state.
        RunOnUIThread([&]()
        {
            xaml::VisualStateManager::GoToState(listViewItem, L"Pressed", false);
        });
        TestServices::WindowHelper->WaitForIdle();

        // The pointer-down storyboard starts on a later frame (it has a short begin delay), so wait a bounded time
        // for its steady-state values to be applied before asserting them.
        const double c_effectThreshold = 0.001;
        bool pressedEffectApplied = false;
        for (int attempt = 0; attempt < 50 && !pressedEffectApplied; ++attempt)
        {
            if (attempt > 0)
            {
                Sleep(100);
            }
            RunOnUIThread([&]()
            {
                auto projection = dynamic_cast<xaml_media::PlaneProjection^>(content->Projection);
                double scaleX = NAN;
                double scaleY = NAN;
                GetRenderScale(content, &scaleX, &scaleY);
                pressedEffectApplied = projection != nullptr && !std::isnan(scaleX) &&
                    ((scaleX < 1.0 - c_effectThreshold) || (scaleY < 1.0 - c_effectThreshold) ||
                     (std::abs(projection->RotationX) > c_effectThreshold) || (std::abs(projection->RotationY) > c_effectThreshold));
            });
        }
        LOG_OUTPUT(L"Pressed effect observed within the bounded wait: %d", pressedEffectApplied ? 1 : 0);

        RunOnUIThread([&]()
        {
            auto projection = dynamic_cast<xaml_media::PlaneProjection^>(content->Projection);
            VERIFY_IS_NOT_NULL(projection, L"The pointer-down tilt animates the content through a plane projection.");

            double scaleX = 0;
            double scaleY = 0;
            GetRenderScale(content, &scaleX, &scaleY);
            LOG_OUTPUT(L"Pressed: RotationX=%f RotationY=%f ScaleX=%f ScaleY=%f", projection->RotationX, projection->RotationY, scaleX, scaleY);
            VERIFY_IS_FALSE(std::isnan(scaleX), L"The pointer-down animation scales the content through its render transform.");
            VERIFY_IS_TRUE(scaleX > 0.9 && scaleX <= 1.0 + c_tolerance, L"The pressed content is never scaled up or shrunk far.");
            VERIFY_IS_TRUE(scaleY > 0.9 && scaleY <= 1.0 + c_tolerance, L"The pressed content is never scaled up or shrunk far.");
            const bool scaledDown = (scaleX < 1.0 - c_effectThreshold) || (scaleY < 1.0 - c_effectThreshold);
            const bool tilted = (std::abs(projection->RotationX) > c_effectThreshold) || (std::abs(projection->RotationY) > c_effectThreshold);
            VERIFY_IS_TRUE(scaledDown || tilted, L"Pressing must visibly change the content: it is scaled down or tilted.");

            VERIFY_ARE_EQUAL(restingWidth, content->ActualWidth, L"The tilt is a render effect and must not change layout.");
            VERIFY_ARE_EQUAL(restingHeight, content->ActualHeight);
            VERIFY_ARE_EQUAL(itemWidth, listViewItem->ActualWidth);
            VERIFY_ARE_EQUAL(itemHeight, listViewItem->ActualHeight);
        });

        // Returning to Normal plays the pointer-up animation, which brings the content back to rest.
        RunOnUIThread([&]()
        {
            xaml::VisualStateManager::GoToState(listViewItem, L"Normal", true);
        });
        TestServices::WindowHelper->WaitForIdle();

        // Likewise wait a bounded time for the pointer-up animation to bring the content back to rest.
        bool atRest = false;
        for (int attempt = 0; attempt < 50 && !atRest; ++attempt)
        {
            if (attempt > 0)
            {
                Sleep(100);
            }
            RunOnUIThread([&]()
            {
                auto projection = dynamic_cast<xaml_media::PlaneProjection^>(content->Projection);
                double scaleX = NAN;
                double scaleY = NAN;
                GetRenderScale(content, &scaleX, &scaleY);
                const bool notTilted = !projection || ((std::abs(projection->RotationX) < c_tolerance) && (std::abs(projection->RotationY) < c_tolerance));
                const bool notScaled = std::isnan(scaleX) || ((std::abs(1.0 - scaleX) < c_tolerance) && (std::abs(1.0 - scaleY) < c_tolerance));
                atRest = notTilted && notScaled;
            });
        }
        LOG_OUTPUT(L"Rest state observed within the bounded wait: %d", atRest ? 1 : 0);

        RunOnUIThread([&]()
        {
            double scaleX = 0;
            double scaleY = 0;
            GetRenderScale(content, &scaleX, &scaleY);
            auto projection = dynamic_cast<xaml_media::PlaneProjection^>(content->Projection);
            LOG_OUTPUT(L"Normal: projection %s, RotationX=%f RotationY=%f ScaleX=%f ScaleY=%f",
                projection ? L"present" : L"none",
                projection ? projection->RotationX : 0.0,
                projection ? projection->RotationY : 0.0,
                scaleX, scaleY);
            if (projection)
            {
                VERIFY_IS_TRUE(std::abs(projection->RotationX) < c_tolerance, L"At rest the content is not tilted.");
                VERIFY_IS_TRUE(std::abs(projection->RotationY) < c_tolerance, L"At rest the content is not tilted.");
            }
            if (!std::isnan(scaleX))
            {
                VERIFY_IS_TRUE(std::abs(1.0 - scaleX) < c_tolerance, L"At rest the content is not scaled.");
                VERIFY_IS_TRUE(std::abs(1.0 - scaleY) < c_tolerance, L"At rest the content is not scaled.");
            }
            VERIFY_ARE_EQUAL(restingWidth, content->ActualWidth);
            VERIFY_ARE_EQUAL(restingHeight, content->ActualHeight);
            VERIFY_ARE_EQUAL(itemWidth, listViewItem->ActualWidth);
            VERIFY_ARE_EQUAL(itemHeight, listViewItem->ActualHeight);
        });
    }

} } } } } }
