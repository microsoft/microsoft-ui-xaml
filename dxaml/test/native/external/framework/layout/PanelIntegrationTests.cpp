// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "PanelIntegrationTests.h"

#include <cmath>
#include <vector>
#include <collection.h>
#include <StoryboardMonitorWrapper.h>
#include <TestCleanupWrapper.h>
#include <WUCRenderingScopeGuard.h>
#include <XamlTailored.h>

using namespace test_infra;
using namespace Microsoft::UI::Xaml::Tests::Common;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Framework { namespace Layout {

    namespace
    {
        const double c_childWidth = 100.0;
        const double c_childHeight = 50.0;
        const double c_grownHeight = 100.0;
        const int c_childCount = 3;

        Platform::String^ TranslateYProperty()
        {
            return L"(UIElement.TransitionTarget).(TransitionTarget.CompositeTransform).TranslateY";
        }

        // Compares WinRT object identity through IUnknown, independent of the interface the hats refer to.
        bool AreSameObject(Platform::Object^ first, Platform::Object^ second)
        {
            if (first == nullptr || second == nullptr)
            {
                return first == nullptr && second == nullptr;
            }

            Microsoft::WRL::ComPtr<IUnknown> firstUnknown;
            Microsoft::WRL::ComPtr<IUnknown> secondUnknown;
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(first)->QueryInterface(IID_PPV_ARGS(&firstUnknown)));
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(second)->QueryInterface(IID_PPV_ARGS(&secondUnknown)));
            return firstUnknown.Get() == secondUnknown.Get();
        }

        struct StartedStoryboard
        {
            xaml_animation::Storyboard^ storyboard;
            xaml::UIElement^ target;
        };

        // Written by the storyboard monitor on the UI thread and read only on the UI thread.
        struct StartedLog
        {
            std::vector<StartedStoryboard> entries;
        };

        // The key frame values of every TranslateY key frame animation started for 'target', in order.
        std::vector<double> GetTranslateYKeyFrames(const StartedLog& log, xaml::UIElement^ target, unsigned int* storyboardCount)
        {
            std::vector<double> values;
            *storyboardCount = 0;

            for (const auto& entry : log.entries)
            {
                if (!AreSameObject(entry.target, target))
                {
                    continue;
                }

                ++(*storyboardCount);
                for (xaml_animation::Timeline^ timeline : entry.storyboard->Children)
                {
                    auto animation = dynamic_cast<xaml_animation::DoubleAnimationUsingKeyFrames^>(timeline);
                    if (animation != nullptr && xaml_animation::Storyboard::GetTargetProperty(animation) == TranslateYProperty())
                    {
                        for (unsigned int i = 0; i < animation->KeyFrames->Size; ++i)
                        {
                            values.push_back(animation->KeyFrames->GetAt(i)->Value);
                        }
                    }
                }
            }

            return values;
        }

        xaml_controls::StackPanel^ CreateColumn(std::vector<xaml_shapes::Rectangle^>& children)
        {
            auto panel = ref new xaml_controls::StackPanel();
            panel->VerticalAlignment = xaml::VerticalAlignment::Top;
            panel->Width = c_childWidth;

            for (int i = 0; i < c_childCount; ++i)
            {
                auto child = ref new xaml_shapes::Rectangle();
                child->Width = c_childWidth;
                child->Height = c_childHeight;
                child->Fill = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Blue);
                panel->Children->Append(child);
                children.push_back(child);
            }

            return panel;
        }

        // The layout slot is not affected by the transition's render-time translation.
        double OffsetY(xaml::FrameworkElement^ child, xaml::UIElement^ panel)
        {
            VERIFY_IS_TRUE(AreSameObject(xaml_media::VisualTreeHelper::GetParent(child), panel));
            return xaml_controls::Primitives::LayoutInformation::GetLayoutSlot(child).Y;
        }
    }

    bool PanelIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool PanelIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool PanelIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void PanelIntegrationTests::VerifyChildrenTransitionsSetOnPopulatedPanelAnimateExistingChildren()
    {
        TestCleanupWrapper cleanup;
        RuntimeEnabledFeatureScopeGuard<RuntimeFeatureBehavior::RuntimeEnabledFeature::EnableGlobalAnimations> enableAnimations;

        xaml_controls::StackPanel^ animatedPanel = nullptr;
        xaml_controls::StackPanel^ plainPanel = nullptr;
        // Holding the children keeps their peers alive for deferred storyboard creation.
        std::vector<xaml_shapes::Rectangle^> animatedChildren;
        std::vector<xaml_shapes::Rectangle^> plainChildren;
        auto log = std::make_shared<StartedLog>();
        auto storyboardMonitor = ref new StoryboardMonitorWrapper();
        auto detachMonitor = wil::scope_exit([&]() { storyboardMonitor->DetachStartedHandler(); });

        RunOnUIThread([&]()
        {
            animatedPanel = CreateColumn(animatedChildren);
            plainPanel = CreateColumn(plainChildren);

            auto root = ref new xaml_controls::StackPanel();
            root->Orientation = xaml_controls::Orientation::Horizontal;
            root->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            root->VerticalAlignment = xaml::VerticalAlignment::Top;
            root->Children->Append(animatedPanel);
            root->Children->Append(plainPanel);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(static_cast<size_t>(c_childCount), animatedChildren.size());
            VERIFY_ARE_EQUAL(static_cast<size_t>(c_childCount), plainChildren.size());
            for (int i = 0; i < c_childCount; ++i)
            {
                VERIFY_ARE_EQUAL(i * c_childHeight, OffsetY(animatedChildren[i], animatedPanel));
                VERIFY_ARE_EQUAL(i * c_childHeight, OffsetY(plainChildren[i], plainPanel));
            }

            storyboardMonitor->AttachStartedHandler([log](xaml_animation::Storyboard^ storyboard, xaml::UIElement^ target)
            {
                log->entries.push_back({ storyboard, target });
            });

            LOG_OUTPUT(L"Setting ChildrenTransitions on a panel that already has %d children.", c_childCount);
            auto transitions = ref new xaml_animation::TransitionCollection();
            transitions->Append(ref new xaml_animation::RepositionThemeTransition());
            animatedPanel->ChildrenTransitions = transitions;
            VERIFY_IS_NOT_NULL(animatedPanel->ChildrenTransitions);
            VERIFY_ARE_EQUAL(1u, animatedPanel->ChildrenTransitions->Size);
            // The control panel never gets a ChildrenTransitions value (reading the property would create a default collection).
            VERIFY_IS_TRUE(AreSameObject(xaml::DependencyProperty::UnsetValue, plainPanel->ReadLocalValue(xaml_controls::Panel::ChildrenTransitionsProperty)));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // Setting the transitions alone does not move or animate anything.
            for (int i = 0; i < c_childCount; ++i)
            {
                unsigned int count = 0;
                GetTranslateYKeyFrames(*log, animatedChildren[i], &count);
                VERIFY_ARE_EQUAL(0u, count);
                VERIFY_ARE_EQUAL(i * c_childHeight, OffsetY(animatedChildren[i], animatedPanel));
            }

            LOG_OUTPUT(L"Growing the first child of both panels so the other children move down by %d.",
                static_cast<int>(c_grownHeight - c_childHeight));
            animatedChildren[0]->Height = c_grownHeight;
            plainChildren[0]->Height = c_grownHeight;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const double moveDistance = c_grownHeight - c_childHeight;

            // Children that existed before the transitions were set animate from their old position.
            for (int i = 1; i < c_childCount; ++i)
            {
                unsigned int count = 0;
                const auto keyFrames = GetTranslateYKeyFrames(*log, animatedChildren[i], &count);
                LOG_OUTPUT(L"Animated child %d: %u storyboards, %u TranslateY key frames.", i, count, static_cast<unsigned int>(keyFrames.size()));
                VERIFY_IS_GREATER_THAN_OR_EQUAL(count, 1u);
                VERIFY_IS_FALSE(keyFrames.empty());
                if (!keyFrames.empty())
                {
                    LOG_OUTPUT(L"  TranslateY %f -> %f", keyFrames.front(), keyFrames.back());
                    VERIFY_IS_LESS_THAN(std::abs(keyFrames.front() + moveDistance), 0.5);
                    VERIFY_IS_LESS_THAN(std::abs(keyFrames.back()), 0.5);
                }

                VERIFY_ARE_EQUAL(c_grownHeight + (i - 1) * c_childHeight, OffsetY(animatedChildren[i], animatedPanel));
            }

            // The first child did not move, so it is not translated.
            {
                unsigned int count = 0;
                const auto keyFrames = GetTranslateYKeyFrames(*log, animatedChildren[0], &count);
                for (double value : keyFrames)
                {
                    VERIFY_IS_LESS_THAN(std::abs(value), 0.5);
                }
                VERIFY_ARE_EQUAL(0.0, OffsetY(animatedChildren[0], animatedPanel));
                VERIFY_ARE_EQUAL(c_grownHeight, animatedChildren[0]->ActualHeight);
            }

            // A panel without ChildrenTransitions moves its children without any storyboard.
            for (int i = 0; i < c_childCount; ++i)
            {
                unsigned int count = 0;
                GetTranslateYKeyFrames(*log, plainChildren[i], &count);
                VERIFY_ARE_EQUAL(0u, count);
            }
            VERIFY_ARE_EQUAL(c_grownHeight, OffsetY(plainChildren[1], plainPanel));
            VERIFY_ARE_EQUAL(c_grownHeight + c_childHeight, OffsetY(plainChildren[2], plainPanel));

            storyboardMonitor->DetachStartedHandler();
        });
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Framework::Layout
