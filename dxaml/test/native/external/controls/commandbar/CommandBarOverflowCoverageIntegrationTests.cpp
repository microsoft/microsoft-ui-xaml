// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "CommandBarOverflowCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <vector>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include <ControlHelper.h>
#include <DisableErrorReportingScopeGuard.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace CommandBar {

    namespace
    {
        // Keyboard focus assertions need the test window in the foreground.
        void EnsureForegroundWindow()
        {
            if (!TestServices::Utilities->IsOneCore && !TestServices::WindowHelper->IsFocusedWindow)
            {
                TestServices::WindowHelper->RestoreForegroundWindow();
                TestServices::WindowHelper->WaitForIdle();
            }
        }

        bool IsFocused(xaml::UIElement^ elementInRoot, Platform::Object^ expected)
        {
            bool focused = false;
            RunOnUIThread([&]()
            {
                focused = ControlHelper::AreSameObject(xaml_input::FocusManager::GetFocusedElement(elementInRoot->XamlRoot), expected);
            });
            return focused;
        }

        // Polls (bounded) until 'expected' is the focused element of elementInRoot's XamlRoot.
        bool WaitForFocusedElement(xaml::UIElement^ elementInRoot, Platform::Object^ expected)
        {
            for (int attempt = 0; attempt < 20; ++attempt)
            {
                TestServices::WindowHelper->WaitForIdle();
                if (IsFocused(elementInRoot, expected))
                {
                    return true;
                }
                ::Sleep(100);
            }
            return false;
        }

        bool FocusWithKeyboard(xaml_controls::Control^ control)
        {
            RunOnUIThread([&]() { control->Focus(xaml::FocusState::Keyboard); });
            return WaitForFocusedElement(control, control);
        }

        // Runs the action on the UI thread and waits for the app bar's Opened (or Closed) event.
        void RunAndWaitForOpenedOrClosed(xaml_controls::AppBar^ bar, bool waitForOpened, std::function<void()> action)
        {
            auto raised = std::make_shared<Event>();
            auto openedRegistration = CreateSafeEventRegistration(xaml_controls::AppBar, Opened);
            auto closedRegistration = CreateSafeEventRegistration(xaml_controls::AppBar, Closed);
            RunOnUIThread([&]()
            {
                if (waitForOpened)
                {
                    openedRegistration.Attach(bar, [raised]() { raised->Set(); });
                }
                else
                {
                    closedRegistration.Attach(bar, [raised]() { raised->Set(); });
                }
            });
            action();
            raised->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
        }

        void SetIsOpenAndWait(xaml_controls::AppBar^ bar, bool isOpen)
        {
            RunAndWaitForOpenedOrClosed(bar, isOpen, [bar, isOpen]() { RunOnUIThread([bar, isOpen]() { bar->IsOpen = isOpen; }); });
        }

        void CloseAppBarsNoThrow(std::vector<xaml_controls::AppBar^> bars)
        {
            try
            {
                RunOnUIThread([bars]()
                {
                    for (auto bar : bars)
                    {
                        if (bar)
                        {
                            bar->IsSticky = false;
                            bar->IsOpen = false;
                        }
                    }
                });
                TestServices::WindowHelper->WaitForIdle();
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: closing the app bars failed.");
            }
        }

        // A minimal CommandBar template with the named parts the control looks for; optional parts are left out on request.
        xaml_controls::ControlTemplate^ LoadCommandBarTemplate(bool hasMoreButton, bool hasOverflow, bool hasShadowWrapper, bool hasOuterRoot, bool windowedOverflow)
        {
            std::wstring xaml =
                L"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='CommandBar'>"
                L"<Grid x:Name='LayoutRoot'><Grid x:Name='ContentRoot'><StackPanel Orientation='Horizontal'>"
                L"<ContentControl x:Name='ContentControl' Content='{TemplateBinding Content}' IsTabStop='False'/>"
                L"<ItemsControl x:Name='PrimaryItemsControl' IsTabStop='False'><ItemsControl.ItemsPanel><ItemsPanelTemplate>"
                L"<StackPanel Orientation='Horizontal'/></ItemsPanelTemplate></ItemsControl.ItemsPanel></ItemsControl>";
            if (hasMoreButton)
            {
                xaml += L"<Button x:Name='MoreButton' Content='...'/>";
            }
            xaml += L"</StackPanel></Grid>";
            if (hasOverflow)
            {
                xaml += windowedOverflow ? L"<Popup x:Name='OverflowPopup' ShouldConstrainToRootBounds='False'>" : L"<Popup x:Name='OverflowPopup' ShouldConstrainToRootBounds='True'>";
                xaml += hasOuterRoot ? L"<Grid x:Name='OuterOverflowContentRoot'>" : L"";
                xaml += L"<Grid x:Name='OverflowContentRoot'>";
                xaml += hasShadowWrapper ? L"<Grid x:Name='SecondaryItemsControlShadowWrapper'>" : L"";
                xaml += L"<CommandBarOverflowPresenter x:Name='SecondaryItemsControl' Style='{TemplateBinding CommandBarOverflowPresenterStyle}' IsTabStop='False'/>";
                xaml += hasShadowWrapper ? L"</Grid>" : L"";
                xaml += L"</Grid>";
                xaml += hasOuterRoot ? L"</Grid>" : L"";
                xaml += L"</Popup>";
            }
            xaml += L"</Grid></ControlTemplate>";
            return safe_cast<xaml_controls::ControlTemplate^>(xaml_markup::XamlReader::Load(ref new Platform::String(xaml.c_str())));
        }

        xaml_controls::AppBarButton^ MakeButton(Platform::String^ label)
        {
            auto button = ref new xaml_controls::AppBarButton();
            button->Label = label;
            return button;
        }

        // Shadow state of one overflow template part (all false for a missing part).
        struct PartShadow
        {
            bool exists = false;
            bool hasThemeShadow = false;
            bool hasAnyShadow = false;
            float translationZ = 0;
        };

        PartShadow ReadPartShadow(xaml::FrameworkElement^ part)
        {
            PartShadow result;
            if (part)
            {
                result.exists = true;
                result.hasAnyShadow = part->Shadow != nullptr;
                result.hasThemeShadow = dynamic_cast<xaml_media::ThemeShadow^>(part->Shadow) != nullptr;
                result.translationZ = part->Translation.z;
            }
            return result;
        }

        // True if the items control shows exactly the expected items, in order. UI thread only.
        bool HasItems(xaml_controls::ItemsControl^ itemsControl, std::vector<Platform::Object^> expected)
        {
            auto items = itemsControl->Items;
            if (items->Size != expected.size())
            {
                LOG_OUTPUT(L"Item count %u, expected %u.", items->Size, static_cast<unsigned int>(expected.size()));
                return false;
            }
            for (unsigned int i = 0; i < items->Size; ++i)
            {
                if (!ControlHelper::AreSameObject(items->GetAt(i), expected[i]))
                {
                    LOG_OUTPUT(L"Unexpected item at index %u.", i);
                    return false;
                }
            }
            return true;
        }

        // Shrinks the bar in 4 px steps from startWidth until the element moves to the overflow. Returns that width, or 0.
        double ShrinkUntilInOverflow(xaml_controls::CommandBar^ bar, xaml_controls::ICommandBarElement^ element, double startWidth)
        {
            for (double width = startWidth; width >= 100; width -= 4)
            {
                RunOnUIThread([&]() { bar->Width = width; });
                TestServices::WindowHelper->WaitForIdle();
                bool moved = false;
                RunOnUIThread([&]() { moved = element->IsInOverflow; });
                if (moved)
                {
                    return width;
                }
            }
            return 0;
        }
    }

    bool CommandBarOverflowCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool CommandBarOverflowCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool CommandBarOverflowCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void CommandBarOverflowCoverageIntegrationTests::VerifyRetemplatedOverflowShadowTargetsAppliedAndCleared()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();

        struct TemplateCase
        {
            bool hasShadowWrapper;
            bool hasOuterRoot;
            bool windowed;
        };
        // The bar starts with the first template; each later template is applied after the overflow was opened with the previous one.
        const TemplateCase cases[] = { { true, true, true }, { false, false, false }, { false, true, false } };

        xaml_controls::CommandBar^ bar = nullptr;
        xaml_controls::AppBarButton^ firstSecondary = nullptr;
        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::Grid();
            bar = ref new xaml_controls::CommandBar();
            bar->IsDynamicOverflowEnabled = false;
            bar->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            bar->VerticalAlignment = xaml::VerticalAlignment::Top;
            bar->Template = LoadCommandBarTemplate(true, true, cases[0].hasShadowWrapper, cases[0].hasOuterRoot, cases[0].windowed);
            bar->PrimaryCommands->Append(MakeButton(L"P1"));
            firstSecondary = MakeButton(L"S1");
            bar->SecondaryCommands->Append(firstSecondary);
            bar->SecondaryCommands->Append(MakeButton(L"S2"));
            root->Children->Append(bar);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        auto closeOnExit = wil::scope_exit([bar]() { CloseAppBarsNoThrow({ bar }); });

        for (size_t i = 0; i < ARRAYSIZE(cases); ++i)
        {
            const auto& templateCase = cases[i];
            LOG_OUTPUT(L"Template %d: shadow wrapper %d, outer content root %d, windowed popup %d.",
                static_cast<int>(i), templateCase.hasShadowWrapper, templateCase.hasOuterRoot, templateCase.windowed);
            if (i > 0)
            {
                RunOnUIThread([&]()
                {
                    bar->Template = LoadCommandBarTemplate(true, true, templateCase.hasShadowWrapper, templateCase.hasOuterRoot, templateCase.windowed);
                    bar->ApplyTemplate();
                });
                TestServices::WindowHelper->WaitForIdle();
            }

            SetIsOpenAndWait(bar, true);

            xaml::FrameworkElement^ wrapper = nullptr;
            xaml::FrameworkElement^ contentRoot = nullptr;
            xaml_controls::Button^ moreButton = nullptr;
            PartShadow openWrapper, openContentRoot, openOuterRoot;
            RunOnUIThread([&]()
            {
                wrapper = TreeHelper::GetVisualChildByNameFromOpenPopups(L"SecondaryItemsControlShadowWrapper", bar);
                contentRoot = TreeHelper::GetVisualChildByNameFromOpenPopups(L"OverflowContentRoot", bar);
                moreButton = dynamic_cast<xaml_controls::Button^>(TreeHelper::GetVisualChildByName(bar, L"MoreButton"));
                openWrapper = ReadPartShadow(wrapper);
                openContentRoot = ReadPartShadow(contentRoot);
                openOuterRoot = ReadPartShadow(TreeHelper::GetVisualChildByNameFromOpenPopups(L"OuterOverflowContentRoot", bar));
            });
            VERIFY_IS_NOT_NULL(contentRoot);
            VERIFY_IS_NOT_NULL(moreButton);
            if (!contentRoot || !moreButton)
            {
                return;
            }
            VERIFY_ARE_EQUAL(templateCase.hasShadowWrapper, openWrapper.exists);
            VERIFY_ARE_EQUAL(templateCase.hasOuterRoot, openOuterRoot.exists);

            if (templateCase.hasShadowWrapper)
            {
                LOG_OUTPUT(L"The wrapper carries the elevated theme shadow; OverflowContentRoot carries none.");
                VERIFY_IS_TRUE(openWrapper.hasThemeShadow);
                VERIFY_ARE_EQUAL(32.0f, openWrapper.translationZ);
                VERIFY_IS_FALSE(openContentRoot.hasAnyShadow);
            }
            else if (!templateCase.hasOuterRoot)
            {
                LOG_OUTPUT(L"Without wrapper and outer root, OverflowContentRoot carries the elevated theme shadow.");
                VERIFY_IS_TRUE(openContentRoot.hasThemeShadow);
                VERIFY_ARE_EQUAL(32.0f, openContentRoot.translationZ);
            }
            else
            {
                LOG_OUTPUT(L"With an outer content root and no wrapper, OverflowContentRoot gets no shadow.");
                VERIFY_IS_FALSE(openContentRoot.hasAnyShadow);
            }
            VERIFY_IS_FALSE(openOuterRoot.hasAnyShadow);

            LOG_OUTPUT(L"Up on the first overflow item moves focus to this template's MoreButton.");
            VERIFY_IS_TRUE(FocusWithKeyboard(firstSecondary));
            TestServices::KeyboardHelper->Up();
            VERIFY_IS_TRUE(WaitForFocusedElement(bar, moreButton));

            SetIsOpenAndWait(bar, false);

            PartShadow closedWrapper, closedContentRoot;
            RunOnUIThread([&]()
            {
                closedWrapper = ReadPartShadow(wrapper);
                closedContentRoot = ReadPartShadow(contentRoot);
            });
            LOG_OUTPUT(L"Closing removes the shadow that opening applied.");
            VERIFY_IS_FALSE(closedWrapper.hasAnyShadow);
            VERIFY_IS_FALSE(closedContentRoot.hasAnyShadow);
        }
    }

    void CommandBarOverflowCoverageIntegrationTests::VerifyWideOverflowAlignsToWindowEdge()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 400));

        xaml_controls::CommandBar^ bar = nullptr;
        xaml_controls::AppBarButton^ wideItem = nullptr;
        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::Grid();
            bar = ref new xaml_controls::CommandBar();
            // A non-windowed overflow is placed within the 600 px wide window.
            bar->Template = LoadCommandBarTemplate(true, true, false, false, false);
            bar->IsDynamicOverflowEnabled = false;
            bar->Width = 60;
            bar->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            bar->VerticalAlignment = xaml::VerticalAlignment::Top;
            bar->Margin = xaml::ThicknessHelper::FromLengths(250, 30, 0, 0);
            wideItem = MakeButton(L"Wide");
            bar->SecondaryCommands->Append(wideItem);
            root->Children->Append(bar);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        auto closeOnExit = wil::scope_exit([bar]() { CloseAppBarsNoThrow({ bar }); });

        struct PlacementCase
        {
            double itemWidth;
            float minOverflowWidth; // exclusive
            float maxOverflowWidth; // inclusive
            double expectedOffset;
        };
        // The bar is at x=250 in a 600 px window. An overflow up to 350 px wide fits when aligned with the bar's
        // left edge (offset 0); a wider one is aligned with the window's left edge (offset -250).
        // The wide case runs first so the expected 0 differs from the previously computed offset and from the default.
        const PlacementCase cases[] = { { 420, 350, 600, -250 }, { 320, 310, 350, 0 } };
        for (const auto& placement : cases)
        {
            RunOnUIThread([&]() { wideItem->Width = placement.itemWidth; });
            TestServices::WindowHelper->WaitForIdle();
            SetIsOpenAndWait(bar, true);

            float overflowWidth = -1;
            float barX = -1;
            double offset = 1;
            RunOnUIThread([&]()
            {
                auto contentRoot = TreeHelper::GetVisualChildByNameFromOpenPopups(L"OverflowContentRoot", bar);
                if (contentRoot)
                {
                    overflowWidth = contentRoot->DesiredSize.Width;
                }
                barX = bar->TransformToVisual(nullptr)->TransformPoint(wf::Point(0, 0)).X;
                offset = bar->CommandBarTemplateSettings->OverflowContentHorizontalOffset;
            });
            LOG_OUTPUT(L"Item width %.1f: overflow width %.1f, bar x %.1f, offset %.1f.", placement.itemWidth, overflowWidth, barX, offset);
            VERIFY_ARE_EQUAL(250.0f, barX);
            VERIFY_IS_TRUE(overflowWidth > placement.minOverflowWidth && overflowWidth <= placement.maxOverflowWidth);
            VERIFY_ARE_EQUAL(placement.expectedOffset, offset);
            SetIsOpenAndWait(bar, false);
        }
    }

    void CommandBarOverflowCoverageIntegrationTests::VerifyLocalTabNavigationOverflowTabsWithinAndExitsStickyBar()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();

        xaml_controls::Button^ afterButton = nullptr;
        xaml_controls::CommandBar^ bar = nullptr;
        std::vector<xaml_controls::AppBarButton^> secondary;
        auto closed = std::make_shared<Event>();
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::AppBar, Closed);
        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            auto beforeButton = ref new xaml_controls::Button();
            beforeButton->Content = L"before";
            afterButton = ref new xaml_controls::Button();
            afterButton->Content = L"after";
            bar = ref new xaml_controls::CommandBar();
            bar->IsSticky = true;
            bar->IsDynamicOverflowEnabled = false;
            bar->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            bar->Width = 400;
            bar->PrimaryCommands->Append(MakeButton(L"P1"));
            for (auto label : { L"S1", L"S2", L"S3" })
            {
                secondary.push_back(MakeButton(ref new Platform::String(label)));
                bar->SecondaryCommands->Append(secondary.back());
            }
            closedRegistration.Attach(bar, [closed]() { closed->Set(); });
            root->Children->Append(beforeButton);
            root->Children->Append(bar);
            root->Children->Append(afterButton);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        auto closeOnExit = wil::scope_exit([bar]() { CloseAppBarsNoThrow({ bar }); });

        SetIsOpenAndWait(bar, true);
        bool presenterFound = false;
        RunOnUIThread([&]()
        {
            auto presenter = dynamic_cast<xaml_controls::CommandBarOverflowPresenter^>(TreeHelper::GetVisualChildByNameFromOpenPopups(L"SecondaryItemsControl", bar));
            presenterFound = presenter != nullptr;
            if (presenter)
            {
                presenter->TabNavigation = xaml_input::KeyboardNavigationMode::Local;
            }
        });
        VERIFY_IS_TRUE(presenterFound);
        VERIFY_IS_TRUE(FocusWithKeyboard(afterButton));

        LOG_OUTPUT(L"Shift+Tab into the open bar lands on the last overflow item.");
        TestServices::KeyboardHelper->ShiftTab();
        VERIFY_IS_TRUE(WaitForFocusedElement(bar, secondary[2]));

        LOG_OUTPUT(L"Shift+Tab and Tab move item by item inside the overflow.");
        TestServices::KeyboardHelper->ShiftTab();
        VERIFY_IS_TRUE(WaitForFocusedElement(bar, secondary[1]));
        TestServices::KeyboardHelper->Tab();
        VERIFY_IS_TRUE(WaitForFocusedElement(bar, secondary[2]));

        LOG_OUTPUT(L"Tab from the last overflow item leaves the sticky bar for the next element; the bar stays open.");
        TestServices::KeyboardHelper->Tab();
        VERIFY_IS_TRUE(WaitForFocusedElement(bar, afterButton));
        bool isOpen = false;
        RunOnUIThread([&]() { isOpen = bar->IsOpen; });
        VERIFY_IS_TRUE(isOpen);
        VERIFY_IS_FALSE(closed->HasFired());

        LOG_OUTPUT(L"After that exit, Tab from MoreButton (the bar's last element) of the reopened bar still enters the overflow at its first item.");
        SetIsOpenAndWait(bar, false);
        SetIsOpenAndWait(bar, true);
        xaml_controls::Button^ moreButton = nullptr;
        RunOnUIThread([&]() { moreButton = dynamic_cast<xaml_controls::Button^>(TreeHelper::GetVisualChildByName(bar, L"MoreButton")); });
        VERIFY_IS_NOT_NULL(moreButton);
        if (!moreButton)
        {
            return;
        }
        VERIFY_IS_TRUE(FocusWithKeyboard(moreButton));
        TestServices::KeyboardHelper->Tab();
        VERIFY_IS_TRUE(WaitForFocusedElement(bar, secondary[0]));
    }

    void CommandBarOverflowCoverageIntegrationTests::VerifyArrowKeysStopAtCommandBarFocusBoundaries()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();

        xaml_controls::CommandBar^ barWithoutMoreButton = nullptr;
        xaml_controls::AppBarButton^ first = nullptr;
        xaml_controls::AppBarButton^ second = nullptr;
        xaml_controls::CommandBar^ bar = nullptr;
        xaml_controls::Button^ contentButton = nullptr;
        xaml_controls::AppBarButton^ overflowFirst = nullptr;
        xaml_controls::AppBarButton^ overflowSecond = nullptr;
        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();

            barWithoutMoreButton = ref new xaml_controls::CommandBar();
            barWithoutMoreButton->Template = LoadCommandBarTemplate(false, false, false, false, false);
            barWithoutMoreButton->IsDynamicOverflowEnabled = false;
            barWithoutMoreButton->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            first = MakeButton(L"First");
            second = MakeButton(L"Second");
            barWithoutMoreButton->PrimaryCommands->Append(first);
            barWithoutMoreButton->PrimaryCommands->Append(second);

            bar = ref new xaml_controls::CommandBar();
            // The default template enables XY keyboard navigation, which moves focus before the CommandBar sees the arrow key.
            bar->Template = LoadCommandBarTemplate(true, true, false, false, false);
            bar->IsDynamicOverflowEnabled = false;
            bar->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            bar->Width = 400;
            contentButton = ref new xaml_controls::Button();
            contentButton->Content = L"content";
            bar->Content = contentButton;
            auto disabledPrimary = MakeButton(L"Disabled");
            disabledPrimary->IsEnabled = false;
            bar->PrimaryCommands->Append(disabledPrimary);
            overflowFirst = MakeButton(L"S1");
            overflowSecond = MakeButton(L"S2");
            bar->SecondaryCommands->Append(overflowFirst);
            bar->SecondaryCommands->Append(overflowSecond);
            // An overflow presenter whose ItemsPresenter is not named.
            bar->CommandBarOverflowPresenterStyle = safe_cast<xaml::Style^>(xaml_markup::XamlReader::Load(
                L"<Style xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' TargetType='CommandBarOverflowPresenter'>"
                L"<Setter Property='Template'><Setter.Value><ControlTemplate TargetType='CommandBarOverflowPresenter'>"
                L"<ScrollViewer><ItemsPresenter/></ScrollViewer></ControlTemplate></Setter.Value></Setter></Style>"));

            root->Children->Append(barWithoutMoreButton);
            root->Children->Append(bar);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        auto closeOnExit = wil::scope_exit([bar]() { CloseAppBarsNoThrow({ bar }); });

        xaml_controls::Button^ moreButton = nullptr;
        RunOnUIThread([&]() { moreButton = dynamic_cast<xaml_controls::Button^>(TreeHelper::GetVisualChildByName(bar, L"MoreButton")); });
        VERIFY_IS_NOT_NULL(moreButton);
        if (!moreButton)
        {
            return;
        }

        LOG_OUTPUT(L"Right in the content area does not move focus into the commands.");
        VERIFY_IS_TRUE(FocusWithKeyboard(contentButton));
        TestServices::KeyboardHelper->Right();
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_TRUE(IsFocused(bar, contentButton));

        LOG_OUTPUT(L"With no focusable primary command, Left on MoreButton stays on MoreButton.");
        VERIFY_IS_TRUE(FocusWithKeyboard(moreButton));
        TestServices::KeyboardHelper->Left();
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_TRUE(IsFocused(bar, moreButton));

        LOG_OUTPUT(L"Alt+Down on MoreButton does not open the overflow.");
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_alt#$d$_down#$u$_down#$u$_alt");
        TestServices::WindowHelper->WaitForIdle();
        bool isOpen = true;
        RunOnUIThread([&]() { isOpen = bar->IsOpen; });
        VERIFY_IS_FALSE(isOpen);
        VERIFY_IS_TRUE(IsFocused(bar, moreButton));

        LOG_OUTPUT(L"Down opens the overflow; without a named ItemsPresenter no overflow item takes focus.");
        RunAndWaitForOpenedOrClosed(bar, true, []() { TestServices::KeyboardHelper->Down(); });
        auto firstState = xaml::FocusState::Keyboard;
        auto secondState = xaml::FocusState::Keyboard;
        RunOnUIThread([&]()
        {
            isOpen = bar->IsOpen;
            firstState = overflowFirst->FocusState;
            secondState = overflowSecond->FocusState;
        });
        VERIFY_IS_TRUE(isOpen);
        VERIFY_IS_TRUE(IsFocused(bar, moreButton));
        VERIFY_ARE_EQUAL(xaml::FocusState::Unfocused, firstState);
        VERIFY_ARE_EQUAL(xaml::FocusState::Unfocused, secondState);
        SetIsOpenAndWait(bar, false);

        LOG_OUTPUT(L"Without MoreButton, Right on the last primary command stays there.");
        VERIFY_IS_TRUE(FocusWithKeyboard(second));
        TestServices::KeyboardHelper->Right();
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_TRUE(IsFocused(bar, second));

        LOG_OUTPUT(L"Alt+Right keeps focus on a primary command; Right without Alt moves focus away from it.");
        VERIFY_IS_TRUE(FocusWithKeyboard(first));
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_alt#$d$_right#$u$_right#$u$_alt");
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_TRUE(IsFocused(bar, first));
        TestServices::KeyboardHelper->Right();
        bool movedAway = false;
        for (int attempt = 0; attempt < 20 && !movedAway; ++attempt)
        {
            TestServices::WindowHelper->WaitForIdle();
            movedAway = !IsFocused(bar, first);
        }
        VERIFY_IS_TRUE(movedAway);

        LOG_OUTPUT(L"Without MoreButton, Down neither opens the bar nor moves focus.");
        VERIFY_IS_TRUE(FocusWithKeyboard(first));
        TestServices::KeyboardHelper->Down();
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { isOpen = barWithoutMoreButton->IsOpen; });
        VERIFY_IS_FALSE(isOpen);
        VERIFY_IS_TRUE(IsFocused(bar, first));
    }

    void CommandBarOverflowCoverageIntegrationTests::VerifyPrivateMenuParentAndCurrentBottomCommandBarContracts()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ICommandBarStaticsPrivate^ statics = nullptr;
        xaml_controls::IMenu^ menu = nullptr;
        xaml_controls::Page^ page = nullptr;
        xaml_controls::CommandBar^ bottomBar = nullptr;
        xaml_controls::CommandBar^ topBar = nullptr;
        xaml_controls::AppBar^ plainBar = nullptr;
        RunOnUIThread([&]()
        {
            Platform::Object^ factory = nullptr;
            if (SUCCEEDED(::Windows::Foundation::GetActivationFactory(
                Microsoft::WRL::Wrappers::HStringReference(L"Microsoft.UI.Xaml.Controls.CommandBar").Get(),
                reinterpret_cast<IInspectable**>(&factory))))
            {
                statics = dynamic_cast<xaml_controls::ICommandBarStaticsPrivate^>(factory);
            }
            bottomBar = ref new xaml_controls::CommandBar();
            bottomBar->PrimaryCommands->Append(MakeButton(L"P1"));
            bottomBar->SecondaryCommands->Append(MakeButton(L"S1"));
            menu = dynamic_cast<xaml_controls::IMenu^>(bottomBar);
            topBar = ref new xaml_controls::CommandBar();
            topBar->PrimaryCommands->Append(MakeButton(L"T1"));
            plainBar = ref new xaml_controls::AppBar();
            page = TestServices::WindowHelper->SetupSimulatedAppPage();
            page->BottomAppBar = bottomBar;
        });
        TestServices::WindowHelper->WaitForIdle();
        auto closeOnExit = wil::scope_exit([bottomBar, topBar, plainBar]() { CloseAppBarsNoThrow({ bottomBar, topBar, plainBar }); });
        VERIFY_IS_NOT_NULL(statics);
        VERIFY_IS_NOT_NULL(menu);
        if (!statics || !menu)
        {
            return;
        }

        // The current bottom CommandBar of the page's XamlRoot. UI thread only.
        auto currentBottom = [&]() -> Platform::Object^ { return statics->GetCurrentBottomCommandBar(page->XamlRoot); };

        bool parentInitiallyNull = false;
        bool parentStillNull = false;
        HRESULT setParentHr = S_OK;
        HRESULT nullRootHr = S_OK;
        Platform::Object^ result = bottomBar;
        {
            DisableErrorReportingScopeGuard disableErrors;
            RunOnUIThread([&]()
            {
                parentInitiallyNull = menu->ParentMenu == nullptr;
                try
                {
                    menu->ParentMenu = dynamic_cast<xaml_controls::IMenu^>(topBar);
                }
                catch (Platform::Exception^ e)
                {
                    setParentHr = e->HResult;
                }
                parentStillNull = menu->ParentMenu == nullptr;

                try
                {
                    statics->GetCurrentBottomCommandBar(nullptr);
                }
                catch (Platform::Exception^ e)
                {
                    nullRootHr = e->HResult;
                }
                result = currentBottom();
            });
        }
        LOG_OUTPUT(L"A CommandBar is a root menu: it has no parent menu and refuses one (hr 0x%08x).", setParentHr);
        VERIFY_IS_TRUE(parentInitiallyNull);
        VERIFY_IS_TRUE(FAILED(setParentHr));
        VERIFY_IS_TRUE(parentStillNull);
        LOG_OUTPUT(L"A null XamlRoot is rejected; a closed bottom CommandBar is not reported.");
        VERIFY_ARE_EQUAL(E_INVALIDARG, nullRootHr);
        VERIFY_IS_NULL(result);

        SetIsOpenAndWait(bottomBar, true);
        RunOnUIThread([&]() { result = currentBottom(); });
        LOG_OUTPUT(L"The open bottom CommandBar is reported.");
        VERIFY_IS_TRUE(ControlHelper::AreSameObject(bottomBar, result));

        RunAndWaitForOpenedOrClosed(bottomBar, false, [menu]() { RunOnUIThread([menu]() { menu->Close(); }); });
        bool isOpen = true;
        RunOnUIThread([&]()
        {
            isOpen = bottomBar->IsOpen;
            result = currentBottom();
        });
        LOG_OUTPUT(L"IMenu.Close closes the bar, which is then no longer reported.");
        VERIFY_IS_FALSE(isOpen);
        VERIFY_IS_NULL(result);

        RunAndWaitForOpenedOrClosed(plainBar, true, [&]()
        {
            RunOnUIThread([&]()
            {
                page->BottomAppBar = plainBar;
                plainBar->IsOpen = true;
            });
        });
        result = bottomBar;
        RunOnUIThread([&]() { result = currentBottom(); });
        LOG_OUTPUT(L"An open bottom AppBar that is not a CommandBar is not reported.");
        VERIFY_IS_NULL(result);

        RunAndWaitForOpenedOrClosed(topBar, true, [&]()
        {
            RunOnUIThread([&]()
            {
                page->BottomAppBar = nullptr;
                page->TopAppBar = topBar;
                topBar->IsOpen = true;
            });
        });
        result = bottomBar;
        RunOnUIThread([&]() { result = currentBottom(); });
        LOG_OUTPUT(L"An open top CommandBar is not reported as the bottom one.");
        VERIFY_IS_NULL(result);

        RunAndWaitForOpenedOrClosed(bottomBar, true, [&]()
        {
            RunOnUIThread([&]()
            {
                page->BottomAppBar = bottomBar;
                bottomBar->IsOpen = true;
            });
        });
        result = nullptr;
        RunOnUIThread([&]() { result = currentBottom(); });
        LOG_OUTPUT(L"With top and bottom bars open, the bottom CommandBar is reported.");
        VERIFY_IS_TRUE(ControlHelper::AreSameObject(bottomBar, result));
    }

    void CommandBarOverflowCoverageIntegrationTests::VerifyOrderedDynamicOverflowMovesSeparatorRunsAndRestores()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(1000, 300));

        xaml_controls::CommandBar^ bar = nullptr;
        xaml_controls::AppBarButton^ orderTwo = nullptr;
        xaml_controls::AppBarButton^ orderOne = nullptr;
        xaml_controls::AppBarButton^ orderThree = nullptr;
        std::vector<xaml_controls::AppBarSeparator^> separators;
        // Written and read on the UI thread only.
        auto actions = std::make_shared<std::vector<xaml_controls::CommandBarDynamicOverflowAction>>();
        auto changingRegistration = CreateSafeEventRegistration(xaml_controls::CommandBar, DynamicOverflowItemsChanging);
        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::Grid();
            bar = ref new xaml_controls::CommandBar();
            bar->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            bar->VerticalAlignment = xaml::VerticalAlignment::Top;
            bar->Width = 900;
            orderTwo = MakeButton(L"Two");
            orderTwo->DynamicOverflowOrder = 2;
            orderOne = MakeButton(L"One");
            orderOne->DynamicOverflowOrder = 1;
            orderThree = MakeButton(L"Three");
            orderThree->DynamicOverflowOrder = 3;
            for (int i = 0; i < 4; ++i)
            {
                separators.push_back(ref new xaml_controls::AppBarSeparator());
            }
            // Primary commands: Two, sep0, sep1, One, sep2, sep3, Three.
            bar->PrimaryCommands->Append(orderTwo);
            bar->PrimaryCommands->Append(separators[0]);
            bar->PrimaryCommands->Append(separators[1]);
            bar->PrimaryCommands->Append(orderOne);
            bar->PrimaryCommands->Append(separators[2]);
            bar->PrimaryCommands->Append(separators[3]);
            bar->PrimaryCommands->Append(orderThree);
            bar->SecondaryCommands->Append(MakeButton(L"Secondary"));
            changingRegistration.Attach(bar, ref new wf::TypedEventHandler<xaml_controls::CommandBar^, xaml_controls::DynamicOverflowItemsChangingEventArgs^>(
                [actions](xaml_controls::CommandBar^, xaml_controls::DynamicOverflowItemsChangingEventArgs^ args) { actions->push_back(args->Action); }));
            root->Children->Append(bar);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        std::vector<Platform::Object^> allPrimary = { orderTwo, separators[0], separators[1], orderOne, separators[2], separators[3], orderThree };
        xaml_controls::ItemsControl^ primaryItems = nullptr;
        bool initialItems = false;
        bool noInitialActions = false;
        double startWidth = 0;
        RunOnUIThread([&]()
        {
            primaryItems = dynamic_cast<xaml_controls::ItemsControl^>(TreeHelper::GetVisualChildByName(bar, L"PrimaryItemsControl"));
            auto moreButton = TreeHelper::GetVisualChildByName(bar, L"MoreButton");
            if (primaryItems && moreButton)
            {
                initialItems = HasItems(primaryItems, allPrimary);
                startWidth = std::ceil(primaryItems->ActualWidth + moreButton->ActualWidth) + 40;
            }
            noInitialActions = actions->empty();
        });
        VERIFY_IS_NOT_NULL(primaryItems);
        if (!primaryItems)
        {
            return;
        }
        VERIFY_IS_TRUE(initialItems);
        VERIFY_IS_TRUE(noInitialActions);

        LOG_OUTPUT(L"Shrinking from %.1f until the order 1 command moves.", startWidth);
        const double firstWidth = ShrinkUntilInOverflow(bar, orderOne, startWidth);
        VERIFY_IS_TRUE(firstWidth > 0 && firstWidth < startWidth);
        bool itemsAfterFirst = false;
        bool othersInOverflow = true;
        bool hasActions = false;
        bool allAdding = false;
        RunOnUIThread([&]()
        {
            // One separator of each pair around 'One' leaves with it.
            itemsAfterFirst = HasItems(primaryItems, { orderTwo, separators[0], separators[3], orderThree });
            othersInOverflow = orderTwo->IsInOverflow || orderThree->IsInOverflow;
            hasActions = !actions->empty();
            allAdding = std::all_of(actions->begin(), actions->end(), [](xaml_controls::CommandBarDynamicOverflowAction action) { return action == xaml_controls::CommandBarDynamicOverflowAction::AddingToOverflow; });
        });
        LOG_OUTPUT(L"First move at width %.1f.", firstWidth);
        VERIFY_IS_TRUE(itemsAfterFirst);
        VERIFY_IS_FALSE(othersInOverflow);
        VERIFY_IS_TRUE(hasActions);
        VERIFY_IS_TRUE(allAdding);

        const double secondWidth = ShrinkUntilInOverflow(bar, orderTwo, firstWidth - 4);
        VERIFY_IS_TRUE(secondWidth > 0);
        bool itemsAfterSecond = false;
        bool lastInOverflow = true;
        RunOnUIThread([&]()
        {
            // The first command takes its trailing separator; the separator before 'Three' stays.
            itemsAfterSecond = HasItems(primaryItems, { separators[3], orderThree });
            lastInOverflow = orderThree->IsInOverflow;
        });
        LOG_OUTPUT(L"Second move at width %.1f.", secondWidth);
        VERIFY_IS_TRUE(itemsAfterSecond);
        VERIFY_IS_FALSE(lastInOverflow);

        RunOnUIThread([&]() { bar->Width = 900; });
        TestServices::WindowHelper->WaitForIdle();
        bool restored = false;
        bool movedBack = false;
        bool lastIsRemoving = false;
        RunOnUIThread([&]()
        {
            restored = HasItems(primaryItems, allPrimary);
            movedBack = !orderOne->IsInOverflow && !orderTwo->IsInOverflow;
            lastIsRemoving = !actions->empty() && actions->back() == xaml_controls::CommandBarDynamicOverflowAction::RemovingFromOverflow;
        });
        LOG_OUTPUT(L"Widening restores every primary command in its original order.");
        VERIFY_IS_TRUE(restored);
        VERIFY_IS_TRUE(movedBack);
        VERIFY_IS_TRUE(lastIsRemoving);
    }

    void CommandBarOverflowCoverageIntegrationTests::VerifySecondaryPositionAndSizeOfSetSkipCollapsedCommands()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::CommandBar^ bar = nullptr;
        xaml_controls::AppBarButton^ collapsible = nullptr;
        xaml_controls::AppBarButton^ middle = nullptr;
        xaml_controls::AppBarToggleButton^ toggle = nullptr;
        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::Grid();
            bar = ref new xaml_controls::CommandBar();
            bar->IsDynamicOverflowEnabled = false;
            bar->PrimaryCommands->Append(MakeButton(L"P1"));
            collapsible = MakeButton(L"S0");
            middle = MakeButton(L"S1");
            toggle = ref new xaml_controls::AppBarToggleButton();
            toggle->Label = L"S2";
            bar->SecondaryCommands->Append(collapsible);
            bar->SecondaryCommands->Append(middle);
            bar->SecondaryCommands->Append(toggle);
            root->Children->Append(bar);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        auto closeOnExit = wil::scope_exit([bar]() { CloseAppBarsNoThrow({ bar }); });
        SetIsOpenAndWait(bar, true);

        // {position, size} of S0, S1, S2 with S0 visible, collapsed, and visible again.
        int values[3][3][2] = {};
        bool peersCreated = false;
        RunOnUIThread([&]()
        {
            std::vector<xaml_automation_peers::AutomationPeer^> peers = {
                xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(collapsible),
                xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(middle),
                xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(toggle) };
            peersCreated = peers[0] && peers[1] && peers[2];
            if (!peersCreated)
            {
                return;
            }
            for (int step = 0; step < 3; ++step)
            {
                collapsible->Visibility = (step == 1) ? xaml::Visibility::Collapsed : xaml::Visibility::Visible;
                for (int i = 0; i < 3; ++i)
                {
                    values[step][i][0] = peers[i]->GetPositionInSet();
                    values[step][i][1] = peers[i]->GetSizeOfSet();
                }
            }
        });
        VERIFY_IS_TRUE(peersCreated);
        const int expected[3][3][2] = {
            { { 1, 3 }, { 2, 3 }, { 3, 3 } },
            { { -1, -1 }, { 1, 2 }, { 2, 2 } },
            { { 1, 3 }, { 2, 3 }, { 3, 3 } } };
        for (int step = 0; step < 3; ++step)
        {
            for (int i = 0; i < 3; ++i)
            {
                LOG_OUTPUT(L"Step %d, S%d: position %d, size %d.", step, i, values[step][i][0], values[step][i][1]);
                VERIFY_ARE_EQUAL(expected[step][i][0], values[step][i][0]);
                VERIFY_ARE_EQUAL(expected[step][i][1], values[step][i][1]);
            }
        }
    }

    void CommandBarOverflowCoverageIntegrationTests::VerifyEscapeFromHyperlinkInOverflowMovesKeyboardFocusToMoreButton()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();

        xaml_controls::CommandBar^ bar = nullptr;
        xaml_docs::Hyperlink^ link = nullptr;
        xaml_controls::TextBlock^ text = nullptr;
        auto closed = std::make_shared<Event>();
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::AppBar, Closed);
        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::Grid();
            bar = ref new xaml_controls::CommandBar();
            bar->IsSticky = true;
            bar->IsDynamicOverflowEnabled = false;
            bar->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            bar->VerticalAlignment = xaml::VerticalAlignment::Top;
            bar->Width = 300;
            bar->PrimaryCommands->Append(MakeButton(L"P1"));
            text = ref new xaml_controls::TextBlock();
            // Left-aligned so a click on the TextBlock's centre lands on the link text.
            text->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            auto linkText = ref new xaml_docs::Run();
            linkText->Text = L"link";
            link = ref new xaml_docs::Hyperlink();
            link->Inlines->Append(linkText);
            text->Inlines->Append(link);
            auto container = ref new xaml_controls::AppBarElementContainer();
            container->Content = text;
            bar->SecondaryCommands->Append(container);
            bar->SecondaryCommands->Append(MakeButton(L"S1"));
            closedRegistration.Attach(bar, [closed]() { closed->Set(); });
            root->Children->Append(bar);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        auto closeOnExit = wil::scope_exit([bar]() { CloseAppBarsNoThrow({ bar }); });
        SetIsOpenAndWait(bar, true);

        xaml_controls::Button^ moreButton = nullptr;
        RunOnUIThread([&]()
        {
            moreButton = dynamic_cast<xaml_controls::Button^>(TreeHelper::GetVisualChildByName(bar, L"MoreButton"));
            link->Focus(xaml::FocusState::Keyboard);
        });
        VERIFY_IS_NOT_NULL(moreButton);
        if (!moreButton)
        {
            return;
        }
        LOG_OUTPUT(L"The Hyperlink in the overflow has keyboard focus.");
        VERIFY_IS_TRUE(WaitForFocusedElement(bar, link));

        TestServices::KeyboardHelper->Escape();
        VERIFY_IS_TRUE(WaitForFocusedElement(bar, moreButton));
        bool isOpen = false;
        auto moreButtonState = xaml::FocusState::Unfocused;
        RunOnUIThread([&]()
        {
            isOpen = bar->IsOpen;
            moreButtonState = moreButton->FocusState;
        });
        LOG_OUTPUT(L"Escape moves keyboard focus to MoreButton and the sticky bar stays open.");
        VERIFY_ARE_EQUAL(xaml::FocusState::Keyboard, moreButtonState);
        VERIFY_IS_TRUE(isOpen);
        VERIFY_IS_FALSE(closed->HasFired());

        LOG_OUTPUT(L"A mouse click gives the Hyperlink pointer focus; Escape then moves pointer focus to MoreButton.");
        TestServices::InputHelper->LeftMouseClick(text);
        VERIFY_IS_TRUE(WaitForFocusedElement(bar, link));
        auto linkState = xaml::FocusState::Unfocused;
        RunOnUIThread([&]() { linkState = link->FocusState; });
        VERIFY_ARE_EQUAL(xaml::FocusState::Pointer, linkState);

        TestServices::KeyboardHelper->Escape();
        VERIFY_IS_TRUE(WaitForFocusedElement(bar, moreButton));
        isOpen = false;
        moreButtonState = xaml::FocusState::Unfocused;
        RunOnUIThread([&]()
        {
            isOpen = bar->IsOpen;
            moreButtonState = moreButton->FocusState;
        });
        VERIFY_ARE_EQUAL(xaml::FocusState::Pointer, moreButtonState);
        VERIFY_IS_TRUE(isOpen);
        VERIFY_IS_FALSE(closed->HasFired());
    }

} } } } } }
