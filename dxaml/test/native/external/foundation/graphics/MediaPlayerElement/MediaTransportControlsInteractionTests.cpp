// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include "TestCleanupWrapper.h"
#include "MediaTransportControlsInteractionTests.h"
#include "MediaTransportControlsTestHelpers.h"
#include <AutomationClient\AutomationClientManager.h>
#include <AutomationClient\AutomationClientInitializer.h>
#include <AutoVariant.h>
#include <UIAutomation.h>
#include <wrl/implements.h>
#include <wil/resource.h>
#include <algorithm>
#include <limits>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Graphics { namespace Media {

        using namespace MediaTestHelpers;

        bool MediaTransportControlsInteractionTests::ClassSetup()
        {
            CommonTestSetupHelper::CommonTestClassSetup();
            return true;
        }

        bool MediaTransportControlsInteractionTests::TestSetup()
        {
            TestServices::WindowHelper->InitializeXaml();
            return true;
        }

        bool MediaTransportControlsInteractionTests::TestCleanup()
        {
            TestServices::WindowHelper->ShutdownXaml();
            TestServices::WindowHelper->VerifyTestCleanup();
            return true;
        }

        namespace
        {
            namespace uia_provider = Microsoft::UI::Xaml::Automation::Provider;
            namespace AutomationClient = ::Microsoft::UI::Xaml::Tests::Automation::AutomationClient;

            // UI Automation client handler that records the Name property changes it receives, with the AutomationId of the
            // element that raised each one (cached with the event). UIA calls it on its own threads, so the list is guarded.
            class NameChangeRecorder : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IUIAutomationPropertyChangedEventHandler>
            {
            public:
                IFACEMETHODIMP HandlePropertyChangedEvent(_In_opt_ IUIAutomationElement* sender, PROPERTYID propertyId, VARIANT newValue) override
                {
                    if (propertyId == UIA_NamePropertyId && newValue.vt == VT_BSTR && newValue.bstrVal != nullptr)
                    {
                        wil::unique_bstr automationId;
                        if (sender != nullptr)
                        {
                            (void)sender->get_CachedAutomationId(&automationId);
                        }
                        auto lock = m_lock.lock_exclusive();
                        m_changes.emplace_back(automationId ? automationId.get() : L"", newValue.bstrVal);
                    }
                    return S_OK;
                }

                size_t Count()
                {
                    auto lock = m_lock.lock_shared();
                    return m_changes.size();
                }

                // True if the element with 'automationId' was renamed to 'name' at or after position 'from'.
                bool ContainsSince(size_t from, const wchar_t* automationId, const wchar_t* name)
                {
                    auto lock = m_lock.lock_shared();
                    for (size_t i = from; i < m_changes.size(); i++)
                    {
                        if (m_changes[i].first == automationId && m_changes[i].second == name)
                        {
                            return true;
                        }
                    }
                    return false;
                }

            private:
                wil::srwlock m_lock;
                std::vector<std::pair<std::wstring, std::wstring>> m_changes;
            };

            struct CommandState
            {
                std::wstring name;
                bool visible = false;
                bool hasOrder = false;
                int order = 0;
                bool isSeparator = false;
                double desiredWidth = 0;
            };

            // Must be called on the UI thread: name, visibility, DropoutOrder and desired width of every primary command.
            std::vector<CommandState> ReadPrimaryCommands(xaml_controls::CommandBar^ commandBar)
            {
                std::vector<CommandState> states;
                for (unsigned int i = 0; i < commandBar->PrimaryCommands->Size; i++)
                {
                    auto element = safe_cast<xaml::FrameworkElement^>(commandBar->PrimaryCommands->GetAt(i));
                    CommandState state;
                    state.name = element->Name->Data();
                    state.visible = element->Visibility == xaml::Visibility::Visible;
                    auto order = xaml_controls::MediaTransportControlsHelper::GetDropoutOrder(element);
                    state.hasOrder = order != nullptr;
                    state.order = order != nullptr ? order->Value : 0;
                    state.isSeparator = dynamic_cast<xaml_controls::AppBarSeparator^>(element) != nullptr;
                    state.desiredWidth = element->DesiredSize.Width;
                    states.push_back(state);
                }
                return states;
            }

            bool IsVisible(const std::vector<CommandState>& states, const wchar_t* name)
            {
                auto it = std::find_if(states.begin(), states.end(), [name](const CommandState& s) { return s.name == name; });
                VERIFY_IS_TRUE(it != states.end(), WEX::Common::String().Format(L"Primary command '%s'", name));
                return it != states.end() && it->visible;
            }

            double DesiredWidthOf(const std::vector<CommandState>& states, const wchar_t* name)
            {
                auto it = std::find_if(states.begin(), states.end(), [name](const CommandState& s) { return s.name == name; });
                VERIFY_IS_TRUE(it != states.end(), WEX::Common::String().Format(L"Primary command '%s'", name));
                return it != states.end() ? it->desiredWidth : 0;
            }
            // Must be called on the UI thread: the natural width of the command bar, i.e. its unconstrained desired width
            // without the margins the transport controls put on the group separators to center the commands (they reset
            // those margins before they compare the command bar with their own width).
            double MeasureNaturalCommandBarWidth(xaml_controls::CommandBar^ commandBar)
            {
                const float infinity = std::numeric_limits<float>::infinity();
                commandBar->Measure(wf::Size(infinity, infinity));
                double width = commandBar->DesiredSize.Width;
                for (unsigned int i = 0; i < commandBar->PrimaryCommands->Size; i++)
                {
                    auto separator = dynamic_cast<xaml_controls::AppBarSeparator^>(commandBar->PrimaryCommands->GetAt(i));
                    if (separator != nullptr && separator->Visibility == xaml::Visibility::Visible)
                    {
                        width -= separator->Margin.Left + separator->Margin.Right;
                    }
                }
                return width;
            }

            // Resizes the element so that the transport controls get the given width and waits for the layout and the
            // command bar update that follows the size change.
            void SetTransportControlsWidth(MediaScene& scene, double chrome, double width)
            {
                RunOnUIThread([&]()
                {
                    LOG_OUTPUT(L"Transport controls width %.1f", width);
                    scene.mpe->Width = width + chrome;
                });
                TestServices::WindowHelper->WaitForIdle();
                TestServices::WindowHelper->WaitForIdle();
                RunOnUIThread([&]()
                {
                    VERIFY_ARE_EQUAL(width, scene.mtc->ActualWidth, L"Precondition: the transport controls follow the element width");
                });
            }

            // Every visible command that was dropped has a DropoutOrder no higher than any command that stays visible.
            void VerifyDroppedInDropoutOrder(const std::vector<CommandState>& wide, const std::vector<CommandState>& now)
            {
                VERIFY_ARE_EQUAL(wide.size(), now.size(), L"The command bar keeps its primary commands");
                int highestDropped = 0;
                int lowestKept = (std::numeric_limits<int>::max)();
                for (size_t i = 0; i < wide.size() && i < now.size(); i++)
                {
                    if (!wide[i].visible || !wide[i].hasOrder || wide[i].order <= 0)
                    {
                        continue;
                    }
                    if (now[i].visible)
                    {
                        lowestKept = (std::min)(lowestKept, now[i].order);
                    }
                    else
                    {
                        highestDropped = (std::max)(highestDropped, now[i].order);
                    }
                }
                VERIFY_IS_TRUE(highestDropped <= lowestKept,
                    WEX::Common::String().Format(L"Commands drop in DropoutOrder: highest dropped order %d, lowest kept order %d", highestDropped, lowestKept));
            }
        }

        //------------------------------------------------------------------------
        // Test case: commands drop out by DropoutOrder when the controls are narrow and come back when they are wide
        //------------------------------------------------------------------------
        void MediaTransportControlsInteractionTests::CommandsDropOutByDropoutOrderWhenNarrowAndReturnWhenWide()
        {
            TestCleanupWrapper cleanup;
            MediaScene scene;
            CreateMediaScene(scene, 600, 360, true /*transportControls*/, [](MediaScene& s)
            {
                s.mtc->IsStopButtonVisible = true;
                s.mtc->IsSkipBackwardButtonVisible = true;
                s.mtc->IsSkipForwardButtonVisible = true;
                s.mtc->IsNextTrackButtonVisible = true;
                s.mtc->IsPreviousTrackButtonVisible = true;
                s.mtc->IsFastRewindButtonVisible = true;
                s.mtc->IsPlaybackRateButtonVisible = true;
                s.mtc->IsRepeatButtonVisible = true;
            });

            xaml_controls::CommandBar^ commandBar = nullptr;
            xaml_controls::AppBarSeparator^ leftSeparator = nullptr;
            xaml_controls::AppBarSeparator^ rightSeparator = nullptr;
            std::vector<CommandState> wide;
            double naturalWidth = 0;
            double chrome = 0;
            double wideWidth = 0;
            RunOnUIThread([&]()
            {
                commandBar = FindPart<xaml_controls::CommandBar>(scene.mpe, L"MediaControlsCommandBar");
                leftSeparator = FindPart<xaml_controls::AppBarSeparator>(scene.mpe, L"LeftSeparator");
                rightSeparator = FindPart<xaml_controls::AppBarSeparator>(scene.mpe, L"RightSeparator");
                auto stopButton = FindPart<xaml::UIElement>(scene.mpe, L"StopButton");
                auto previousButton = FindPart<xaml::UIElement>(scene.mpe, L"PreviousTrackButton");
                auto rewindButton = FindPart<xaml::UIElement>(scene.mpe, L"RewindButton");
                auto playPauseButton = FindPart<xaml::UIElement>(scene.mpe, L"PlayPauseButton");
                auto zoomButton = FindPart<xaml::UIElement>(scene.mpe, L"ZoomButton");

                LOG_OUTPUT(L"The app makes Stop and Play/pause drop before the skip buttons, keeps Previous track and Rewind longer and makes Zoom a command that never drops.");
                VERIFY_ARE_EQUAL(7, xaml_controls::MediaTransportControlsHelper::GetDropoutOrder(stopButton)->Value, L"Default DropoutOrder of the stop button");
                VERIFY_ARE_EQUAL(3, xaml_controls::MediaTransportControlsHelper::GetDropoutOrder(previousButton)->Value, L"Default DropoutOrder of the previous track button");
                VERIFY_ARE_EQUAL(1, xaml_controls::MediaTransportControlsHelper::GetDropoutOrder(rewindButton)->Value, L"Default DropoutOrder of the rewind button");
                VERIFY_ARE_EQUAL(23, xaml_controls::MediaTransportControlsHelper::GetDropoutOrder(playPauseButton)->Value, L"Default DropoutOrder of the play/pause button");
                xaml_controls::MediaTransportControlsHelper::SetDropoutOrder(stopButton, 2);
                xaml_controls::MediaTransportControlsHelper::SetDropoutOrder(previousButton, 6);
                xaml_controls::MediaTransportControlsHelper::SetDropoutOrder(rewindButton, 8);
                xaml_controls::MediaTransportControlsHelper::SetDropoutOrder(playPauseButton, 4);
                VERIFY_ARE_EQUAL(2, xaml_controls::MediaTransportControlsHelper::GetDropoutOrder(stopButton)->Value, L"DropoutOrder set by the app");
                VERIFY_ARE_EQUAL(2, safe_cast<Platform::IBox<int>^>(stopButton->GetValue(xaml_controls::MediaTransportControlsHelper::DropoutOrderProperty))->Value,
                    L"DropoutOrder through the attached property identifier");
                VERIFY_ARE_EQUAL(6, xaml_controls::MediaTransportControlsHelper::GetDropoutOrder(previousButton)->Value, L"Raised DropoutOrder");
                VERIFY_ARE_EQUAL(4, xaml_controls::MediaTransportControlsHelper::GetDropoutOrder(playPauseButton)->Value, L"Lowered DropoutOrder");
                xaml_controls::MediaTransportControlsHelper::SetDropoutOrder(zoomButton, nullptr);
                VERIFY_IS_NULL(xaml_controls::MediaTransportControlsHelper::GetDropoutOrder(zoomButton), L"Cleared DropoutOrder");

                // Measure first so that the desired widths read with the commands are current.
                naturalWidth = MeasureNaturalCommandBarWidth(commandBar);
                wide = ReadPrimaryCommands(commandBar);
                for (const auto& state : wide)
                {
                    LOG_OUTPUT(L"Wide: %s visible=%d order=%d width=%.1f", state.name.c_str(), state.visible, state.hasOrder ? state.order : -1, state.desiredWidth);
                }
                VERIFY_IS_TRUE(IsVisible(wide, L"StopButton") && IsVisible(wide, L"RepeatButton") && IsVisible(wide, L"PlaybackRateButton") &&
                    IsVisible(wide, L"SkipBackwardButton") && IsVisible(wide, L"SkipForwardButton") && IsVisible(wide, L"PreviousTrackButton") &&
                    IsVisible(wide, L"NextTrackButton") && IsVisible(wide, L"RewindButton") && IsVisible(wide, L"PlayPauseButton") && IsVisible(wide, L"ZoomButton"),
                    L"All configured commands are visible while the controls are wide");
                VERIFY_IS_FALSE(IsVisible(wide, L"FastForwardButton"), L"Fast forward is not shown (IsFastForwardButtonVisible is false)");

                // The element fits in the window here, so the difference between the element and the controls is the
                // element's own chrome; it is used to give the controls an exact width below.
                wideWidth = scene.mtc->ActualWidth;
                chrome = scene.mpe->ActualWidth - wideWidth;
                LOG_OUTPUT(L"Natural command bar width %.1f, transport controls width %.1f, element chrome %.1f", naturalWidth, wideWidth, chrome);
                VERIFY_IS_LESS_THAN(naturalWidth, wideWidth, L"Precondition: every command fits while the controls are wide");
                VERIFY_IS_LESS_THAN(std::abs(naturalWidth - std::round(naturalWidth)), 0.01, L"Precondition: the natural width is a whole number of pixels (exact boundaries below)");
            });
            naturalWidth = std::round(naturalWidth);

            // The lowest visible order among the droppable commands (RepeatButton, order 1) goes first.
            std::wstring firstDropped;
            int lowestOrder = (std::numeric_limits<int>::max)();
            for (const auto& state : wide)
            {
                if (state.visible && state.hasOrder && state.order > 0 && state.order < lowestOrder)
                {
                    lowestOrder = state.order;
                    firstDropped = state.name;
                }
            }
            VERIFY_ARE_EQUAL(std::wstring(L"RepeatButton"), firstDropped, L"Precondition: the repeat button has the lowest DropoutOrder");
            const double repeatWidth = DesiredWidthOf(wide, L"RepeatButton");
            VERIFY_IS_GREATER_THAN(repeatWidth, 2.0, L"Precondition: dropping the repeat button frees more than two pixels");
            const double slightlyNarrowWidth = naturalWidth - 2;

            // Narrow: room for the command bar overhead (natural width minus the visible commands) and the commands with
            // no DropoutOrder or an order of at least 5, plus 4 px. Everything below order 5 (repeat 1, stop 2 and
            // play/pause 4 set by the app, next track 3) must drop; the next candidate (a skip button, order 5) does not
            // fit in the 4 px left.
            const int keepFromOrder = 5;
            auto keptWhenNarrow = [keepFromOrder](const CommandState& state)
            {
                return !state.hasOrder || state.order <= 0 || state.order >= keepFromOrder;
            };
            double overhead = naturalWidth;
            double keptWidth = 0;
            double smallestKeptDroppable = (std::numeric_limits<double>::max)();
            for (const auto& state : wide)
            {
                if (state.visible && !state.isSeparator)
                {
                    overhead -= state.desiredWidth;
                    if (keptWhenNarrow(state))
                    {
                        keptWidth += state.desiredWidth;
                        if (state.hasOrder && state.order > 0)
                        {
                            smallestKeptDroppable = (std::min)(smallestKeptDroppable, state.desiredWidth);
                        }
                    }
                }
            }
            const double narrowWidth = std::ceil(overhead + keptWidth) + 4;
            LOG_OUTPUT(L"Command bar overhead %.1f, width of the commands kept when narrow %.1f", overhead, keptWidth);
            VERIFY_IS_GREATER_THAN(smallestKeptDroppable, 4.0, L"Precondition: no kept droppable command would fit in the 4 px spare room");
            VERIFY_IS_LESS_THAN(narrowWidth, slightlyNarrowWidth - repeatWidth, L"Precondition: the narrow width is below the other narrow widths");

            auto verifyOnlyFirstDropped = [&](const wchar_t* step)
            {
                RunOnUIThread([&]()
                {
                    auto now = ReadPrimaryCommands(commandBar);
                    VERIFY_ARE_EQUAL(wide.size(), now.size(), WEX::Common::String().Format(L"%s: the command bar keeps its primary commands", step));
                    for (size_t i = 0; i < wide.size() && i < now.size(); i++)
                    {
                        const bool expectedVisible = wide[i].visible && wide[i].name != firstDropped;
                        VERIFY_ARE_EQUAL(expectedVisible, now[i].visible, WEX::Common::String().Format(L"%s: visibility of %s", step, now[i].name.c_str()));
                    }
                    VERIFY_IS_LESS_THAN_OR_EQUAL(MeasureNaturalCommandBarWidth(commandBar), scene.mtc->ActualWidth, WEX::Common::String().Format(L"%s: the command bar fits", step));
                });
            };
            auto verifyAllShown = [&](const wchar_t* step)
            {
                RunOnUIThread([&]()
                {
                    auto now = ReadPrimaryCommands(commandBar);
                    VERIFY_ARE_EQUAL(wide.size(), now.size(), WEX::Common::String().Format(L"%s: the command bar keeps its primary commands", step));
                    for (size_t i = 0; i < wide.size() && i < now.size(); i++)
                    {
                        VERIFY_ARE_EQUAL(wide[i].visible, now[i].visible, WEX::Common::String().Format(L"%s: visibility of %s", step, now[i].name.c_str()));
                    }
                });
            };

            LOG_OUTPUT(L"Exactly the natural width minus the repeat button: dropping the repeat button makes the rest fit exactly, so nothing else drops.");
            SetTransportControlsWidth(scene, chrome, naturalWidth - repeatWidth);
            verifyOnlyFirstDropped(L"Natural width minus the repeat button");

            LOG_OUTPUT(L"Two pixels narrower than the natural command bar: the repeat button still does not fit completely.");
            SetTransportControlsWidth(scene, chrome, slightlyNarrowWidth);
            verifyOnlyFirstDropped(L"Slightly narrow");

            LOG_OUTPUT(L"Narrow: commands drop in ascending DropoutOrder until the rest fits; commands without a DropoutOrder stay.");
            SetTransportControlsWidth(scene, chrome, narrowWidth);
            RunOnUIThread([&]()
            {
                auto now = ReadPrimaryCommands(commandBar);
                VerifyDroppedInDropoutOrder(wide, now);
                VERIFY_ARE_EQUAL(wide.size(), now.size(), L"Narrow: the command bar keeps its primary commands");
                for (size_t i = 0; i < wide.size() && i < now.size(); i++)
                {
                    if (wide[i].isSeparator)
                    {
                        continue;
                    }
                    const bool expectedVisible = wide[i].visible && keptWhenNarrow(wide[i]);
                    VERIFY_ARE_EQUAL(expectedVisible, now[i].visible, WEX::Common::String().Format(L"Narrow: visibility of %s", now[i].name.c_str()));
                }
                VERIFY_IS_FALSE(IsVisible(now, L"RepeatButton"), L"The lowest-order command is dropped");
                VERIFY_IS_FALSE(IsVisible(now, L"StopButton"), L"The stop button drops early with the DropoutOrder set by the app (2)");
                VERIFY_IS_FALSE(IsVisible(now, L"NextTrackButton"), L"Next track (order 3) is dropped");
                VERIFY_IS_FALSE(IsVisible(now, L"PlayPauseButton"), L"Play/pause drops with the DropoutOrder set by the app (4)");
                VERIFY_IS_TRUE(IsVisible(now, L"PreviousTrackButton"), L"Previous track stays with the DropoutOrder raised by the app (6)");
                VERIFY_IS_TRUE(IsVisible(now, L"RewindButton"), L"Rewind stays with the DropoutOrder raised by the app (8)");
                VERIFY_IS_TRUE(IsVisible(now, L"SkipBackwardButton") && IsVisible(now, L"SkipForwardButton"), L"The skip buttons (order 5) stay");
                VERIFY_IS_TRUE(IsVisible(now, L"ZoomButton"), L"A command without DropoutOrder never drops");
                VERIFY_IS_LESS_THAN_OR_EQUAL(MeasureNaturalCommandBarWidth(commandBar), scene.mtc->ActualWidth, L"Narrow: the command bar fits");
            });

            LOG_OUTPUT(L"Back to two pixels narrower: commands come back highest order first while they fit completely (play/pause, next track, stop).");
            SetTransportControlsWidth(scene, chrome, slightlyNarrowWidth);
            verifyOnlyFirstDropped(L"Widened to slightly narrow");

            LOG_OUTPUT(L"Exactly the natural width: the repeat button fits completely again and comes back.");
            SetTransportControlsWidth(scene, chrome, naturalWidth);
            verifyAllShown(L"Exactly the natural width");

            // Command groups: left of LeftSeparator, between the separators and right of RightSeparator.
            double leftGroup = 0;
            double middleGroup = 0;
            double rightGroup = 0;
            double commandsWidth = 0;
            int group = 0;
            for (const auto& state : wide)
            {
                if (state.name == L"LeftSeparator" || state.name == L"RightSeparator")
                {
                    group++;
                    continue;
                }
                if (state.visible && !state.isSeparator)
                {
                    (group == 0 ? leftGroup : (group == 1 ? middleGroup : rightGroup)) += state.desiredWidth;
                    commandsWidth += state.desiredWidth;
                }
            }
            // Below this width the middle group cannot be centered (one side group is too wide).
            const double centerLimit = 2 * (std::max)(leftGroup, rightGroup) + middleGroup;
            const double unbalancedWidth = std::floor((naturalWidth + centerLimit) / 2);
            LOG_OUTPUT(L"Groups %.0f / %.0f / %.0f, centering limit %.0f, unbalanced width %.0f", leftGroup, middleGroup, rightGroup, centerLimit, unbalancedWidth);
            VERIFY_IS_TRUE(unbalancedWidth > naturalWidth && unbalancedWidth < centerLimit, L"Precondition: a width where every command fits but the groups cannot be centered");

            LOG_OUTPUT(L"Every command fits but the groups cannot be centered: the free space is split equally between the two group gaps.");
            SetTransportControlsWidth(scene, chrome, unbalancedWidth);
            verifyAllShown(L"Unbalanced width");
            RunOnUIThread([&]()
            {
                auto left = leftSeparator->Margin;
                auto right = rightSeparator->Margin;
                LOG_OUTPUT(L"Separator margins: left %.2f/%.2f, right %.2f/%.2f", left.Left, left.Right, right.Left, right.Right);
                VERIFY_IS_TRUE(std::abs(left.Left - left.Right) < 0.01 && std::abs(right.Left - right.Right) < 0.01, L"Each gap is centered on its separator");
                VERIFY_IS_TRUE(std::abs(left.Left - right.Left) < 0.01, L"Both group gaps are equal");
                VERIFY_IS_TRUE(std::abs((left.Left + left.Right + right.Left + right.Right) - (unbalancedWidth - commandsWidth)) <= 0.5,
                    L"The gaps take all the width the commands leave free");
            });

            LOG_OUTPUT(L"Wide again: every command comes back; commands hidden through the API stay collapsed.");
            SetTransportControlsWidth(scene, chrome, wideWidth);
            verifyAllShown(L"Wide again");

            LOG_OUTPUT(L"Without any DropoutOrder no command can drop: a width that is too narrow leaves every command shown.");
            RunOnUIThread([&]()
            {
                for (unsigned int i = 0; i < commandBar->PrimaryCommands->Size; i++)
                {
                    xaml_controls::MediaTransportControlsHelper::SetDropoutOrder(safe_cast<xaml::UIElement^>(commandBar->PrimaryCommands->GetAt(i)), nullptr);
                }
            });
            SetTransportControlsWidth(scene, chrome, slightlyNarrowWidth);
            verifyAllShown(L"No DropoutOrder, slightly narrow");
            RunOnUIThread([&]()
            {
                VERIFY_IS_GREATER_THAN(MeasureNaturalCommandBarWidth(commandBar), scene.mtc->ActualWidth, L"The command bar does not fit, but nothing can drop");
            });
        }

        //------------------------------------------------------------------------
        // Test case: compact mode layout and tab order
        //------------------------------------------------------------------------
        void MediaTransportControlsInteractionTests::CompactModeMovesPlayPauseLeftAndReordersTabs()
        {
            TestCleanupWrapper cleanup;
            MediaScene scene;
            CreateMediaScene(scene, 600, 360, true /*transportControls*/);

            double initialWidth = 0;
            xaml::UIElement^ playPause = nullptr;
            xaml::UIElement^ leftSideBorder = nullptr;
            xaml::UIElement^ leftPlayPause = nullptr;
            xaml::UIElement^ progressSlider = nullptr;
            xaml::UIElement^ commandBar = nullptr;
            RunOnUIThread([&]()
            {
                playPause = FindPart<xaml::UIElement>(scene.mpe, L"PlayPauseButton");
                leftSideBorder = FindPart<xaml::UIElement>(scene.mpe, L"LeftSidePlayBorder");
                leftPlayPause = FindPart<xaml::UIElement>(scene.mpe, L"PlayPauseButtonOnLeft");
                progressSlider = FindPart<xaml::UIElement>(scene.mpe, L"ProgressSlider");
                commandBar = FindPart<xaml::UIElement>(scene.mpe, L"MediaControlsCommandBar");

                initialWidth = scene.mtc->ActualWidth;
                VERIFY_IS_FALSE(scene.mtc->IsCompact);
                VerifyText(L"NormalMode", GetCurrentStateName(scene.mtc, L"MediaTransportControlMode"), L"Initial mode");
                VERIFY_ARE_EQUAL(xaml::Visibility::Visible, playPause->Visibility);
                VERIFY_ARE_EQUAL(xaml::Visibility::Collapsed, leftSideBorder->Visibility);

                scene.mtc->IsCompact = true;
                VERIFY_IS_TRUE(scene.mtc->IsCompact, L"IsCompact reads back");
                VerifyText(L"CompactMode", GetCurrentStateName(scene.mtc, L"MediaTransportControlMode"), L"Compact mode");
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(xaml::Visibility::Collapsed, playPause->Visibility, L"Compact: the play/pause button leaves the command bar");
                VERIFY_ARE_EQUAL(xaml::Visibility::Visible, leftSideBorder->Visibility, L"Compact: play/pause is shown left of the seek bar");
                VERIFY_ARE_EQUAL(0, leftPlayPause->TabIndex, L"Compact tab order: left play/pause first");
                VERIFY_ARE_EQUAL(1, progressSlider->TabIndex, L"Compact tab order: seek bar second");
                VERIFY_ARE_EQUAL(2, commandBar->TabIndex, L"Compact tab order: command bar last");

                LOG_OUTPUT(L"A size change re-runs the command bar layout; it must not bring back the compact-collapsed button.");
                scene.mpe->Width = 580;
            });
            TestServices::WindowHelper->WaitForIdle();
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(initialWidth - 20, scene.mtc->ActualWidth, L"Precondition: the controls were resized");
                VERIFY_ARE_EQUAL(xaml::Visibility::Collapsed, playPause->Visibility, L"Compact: the command bar layout keeps play/pause collapsed");

                scene.mtc->IsCompact = false;
                VERIFY_IS_FALSE(scene.mtc->IsCompact);
                VerifyText(L"NormalMode", GetCurrentStateName(scene.mtc, L"MediaTransportControlMode"), L"Back to normal mode");
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(xaml::Visibility::Visible, playPause->Visibility, L"Normal: play/pause is back in the command bar");
                VERIFY_ARE_EQUAL(xaml::Visibility::Collapsed, leftSideBorder->Visibility, L"Normal: no left play/pause");
                VERIFY_ARE_EQUAL(0, commandBar->TabIndex, L"Normal tab order: the command bar comes first");

                LOG_OUTPUT(L"Hidden controls are shown when automatic show/hide is turned off.");
                scene.mtc->Hide();
                VerifyText(L"ControlPanelFadeOut", GetCurrentStateName(scene.mtc, L"ControlPanelVisibilityStates"), L"After Hide()");
                scene.mtc->ShowAndHideAutomatically = false;
                VerifyText(L"ControlPanelFadeIn", GetCurrentStateName(scene.mtc, L"ControlPanelVisibilityStates"), L"After ShowAndHideAutomatically=false");
            });
        }

        //------------------------------------------------------------------------
        // Test case: playback rate menu
        //------------------------------------------------------------------------
        void MediaTransportControlsInteractionTests::PlaybackRateMenuListsRatesMarksCurrentAndSetsRate()
        {
            TestCleanupWrapper cleanup;
            MediaScene scene;
            CreateMediaScene(scene, 860, 360, true /*transportControls*/, [](MediaScene& s)
            {
                s.mtc->IsPlaybackRateButtonVisible = true;
                s.mtc->IsPlaybackRateEnabled = true;
            });
            OpenSource(scene, []() { return CreateMediaItem(L"blueframe_video.mp4"); });

            xaml_controls::Button^ rateButton = nullptr;
            RunOnUIThread([&]()
            {
                rateButton = FindPart<xaml_controls::Button>(scene.mpe, L"PlaybackRateButton");
                VERIFY_IS_TRUE(rateButton->IsEnabled);
                VerifyText(L"Show playback rate list", xaml_automation::AutomationProperties::GetName(rateButton), L"Playback rate button name");
                VERIFY_ARE_EQUAL(1.0, scene.player->PlaybackSession->PlaybackRate);
            });

            auto openMenu = [&]() -> xaml_controls::MenuFlyout^
            {
                InvokeButton(rateButton);
                xaml_controls::MenuFlyout^ menu = nullptr;
                WaitUntil([&]()
                {
                    menu = dynamic_cast<xaml_controls::MenuFlyout^>(rateButton->Flyout);
                    return menu != nullptr && menu->IsOpen;
                }, L"the playback rate menu to open");
                return menu;
            };

            // Runs 'action' on the UI thread and waits until the menu has raised Closed. A flyout counts as open until it
            // has closed completely, and showing it again before that is ignored, so the menu is only reopened after Closed.
            auto doAndWaitForMenuClosed = [](xaml_controls::MenuFlyout^ menu, std::function<void()> action)
            {
                auto closed = std::make_shared<Event>();
                auto closedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Closed);
                RunOnUIThread([&]()
                {
                    closedRegistration.Attach(menu, ref new wf::EventHandler<Platform::Object^>([closed](Platform::Object^, Platform::Object^) { closed->Set(); }));
                    action();
                });
                LOG_OUTPUT(L"Waiting for the rate menu to raise Closed");
                closed->WaitFor(c_eventTimeout);
                TestServices::WindowHelper->WaitForIdle();
                RunOnUIThread([&]() { VERIFY_IS_FALSE(menu->IsOpen, L"The rate menu is closed"); });
            };

            auto chooseRate = [&](xaml_controls::MenuFlyout^ menu, unsigned int index, double expectedRate)
            {
                doAndWaitForMenuClosed(menu, [menu, index]()
                {
                    auto item = safe_cast<xaml_controls::MenuFlyoutItem^>(menu->Items->GetAt(index));
                    LOG_OUTPUT(L"Choosing '%s'", item->Text->Data());
                    safe_cast<xaml_automation_peers::MenuFlyoutItemAutomationPeer^>(
                        xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(item))->Invoke();
                });
                auto player = scene.player;
                WaitUntil([player, expectedRate]() { return player->PlaybackSession->PlaybackRate == expectedRate; },
                    WEX::Common::String().Format(L"playback rate %.2f", expectedRate));
            };

            LOG_OUTPUT(L"At the normal rate the menu lists the five rates and marks 1.00.");
            auto menu = openMenu();
            RunOnUIThread([&]() { VerifyMenuItemTexts({ L"0.25", L"0.50", L"1.00 (On)", L"1.50", L"2.00" }, GetMenuItemTexts(menu)); });
            chooseRate(menu, 4, 2.0);

            LOG_OUTPUT(L"Reopening rebuilds the menu around the new rate.");
            auto reopened = openMenu();
            RunOnUIThread([&]() { VerifyMenuItemTexts({ L"0.25", L"0.50", L"1.00", L"1.50", L"2.00 (On)" }, GetMenuItemTexts(reopened)); });
            doAndWaitForMenuClosed(reopened, [reopened]() { reopened->Hide(); });

            LOG_OUTPUT(L"A rate that is not in the list is inserted in order and marked.");
            RunOnUIThread([&]() { scene.player->PlaybackSession->PlaybackRate = 1.25; });
            auto player = scene.player;
            WaitUntil([player]() { return player->PlaybackSession->PlaybackRate == 1.25; }, L"the app rate 1.25");
            menu = openMenu();
            RunOnUIThread([&]() { VerifyMenuItemTexts({ L"0.25", L"0.50", L"1.00", L"1.25 (On)", L"1.50", L"2.00" }, GetMenuItemTexts(menu)); });

            LOG_OUTPUT(L"Choosing the marked entry keeps the current rate.");
            chooseRate(menu, 3, 1.25);
            RunOnUIThread([&]() { VERIFY_ARE_EQUAL(1.25, scene.player->PlaybackSession->PlaybackRate, L"The inserted entry stands for the current rate"); });

            LOG_OUTPUT(L"Each entry of a rebuilt menu sets its own rate (entries after the inserted one are shifted by one).");
            menu = openMenu();
            RunOnUIThread([&]() { VerifyMenuItemTexts({ L"0.25", L"0.50", L"1.00", L"1.25 (On)", L"1.50", L"2.00" }, GetMenuItemTexts(menu)); });
            chooseRate(menu, 4, 1.5);
            menu = openMenu();
            RunOnUIThread([&]() { VerifyMenuItemTexts({ L"0.25", L"0.50", L"1.00", L"1.50 (On)", L"2.00" }, GetMenuItemTexts(menu)); });
            chooseRate(menu, 1, 0.5);
        }

        //------------------------------------------------------------------------
        // Test case: playback rate menu at a negative rate
        //------------------------------------------------------------------------
        void MediaTransportControlsInteractionTests::PlaybackRateMenuOpensAtNegativeRate()
        {
            TestCleanupWrapper cleanup;
            MediaScene scene;
            CreateMediaScene(scene, 860, 360, true /*transportControls*/, [](MediaScene& s)
            {
                s.mtc->IsPlaybackRateButtonVisible = true;
                s.mtc->IsPlaybackRateEnabled = true;
            });
            OpenSource(scene, []() { return CreateMediaItem(L"blueframe_video.mp4"); });

            LOG_OUTPUT(L"The player is paused, so it takes the rate without having to play the video backwards.");
            auto player = scene.player;
            RunOnUIThread([player]() { player->PlaybackSession->PlaybackRate = -2.0; });
            WaitUntil([player]() { return player->PlaybackSession->PlaybackRate == -2.0; }, L"the player to take the rate -2");

            xaml_controls::Button^ rateButton = nullptr;
            RunOnUIThread([&]() { rateButton = FindPart<xaml_controls::Button>(scene.mpe, L"PlaybackRateButton"); });
            InvokeButton(rateButton);
            xaml_controls::MenuFlyout^ menu = nullptr;
            WaitUntil([&]()
            {
                menu = dynamic_cast<xaml_controls::MenuFlyout^>(rateButton->Flyout);
                return menu != nullptr && menu->IsOpen;
            }, L"the playback rate menu to open");
            RunOnUIThread([&]() { VerifyMenuItemTexts({ L"-2.00 (On)", L"0.25", L"0.50", L"1.00", L"1.50", L"2.00" }, GetMenuItemTexts(menu)); });

            LOG_OUTPUT(L"Choosing '1.00' returns to the normal rate.");
            RunOnUIThread([&]()
            {
                safe_cast<xaml_automation_peers::MenuFlyoutItemAutomationPeer^>(
                    xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(menu->Items->GetAt(3)))->Invoke();
            });
            WaitUntil([player, menu]() { return player->PlaybackSession->PlaybackRate == 1.0 && !menu->IsOpen; }, L"playback rate 1.0 and the menu to close");
        }

        //------------------------------------------------------------------------
        // Test case: stop button
        //------------------------------------------------------------------------
        void MediaTransportControlsInteractionTests::StopButtonReturnsToStartAndPauses()
        {
            TestCleanupWrapper cleanup;
            MediaScene scene;
            CreateMediaScene(scene, 860, 360, true /*transportControls*/, [](MediaScene& s)
            {
                s.mtc->IsStopButtonVisible = true;
                s.mtc->IsStopEnabled = true;
                s.player->IsLoopingEnabled = true;
            });
            OpenSource(scene, []() { return CreateMediaItem(L"blueframe_video.mp4"); });

            xaml_primitives::ButtonBase^ stop = nullptr;
            RunOnUIThread([&]()
            {
                stop = FindPart<xaml_primitives::ButtonBase>(scene.mpe, L"StopButton");
                VERIFY_IS_TRUE(stop->IsEnabled);
                VerifyText(L"Stop", xaml_automation::AutomationProperties::GetName(stop), L"Stop button name");
            });

            PlayAndWait(scene);
            auto player = scene.player;
            WaitUntil([player]() { return player->PlaybackSession->Position.Duration >= c_hnsPerSecond; }, L"one second of playback");

            DoAndWaitForPlaybackState(scene.player, wmpb::MediaPlaybackState::Paused, [&]() { InvokeButton(stop); });
            WaitUntil([player]() { return player->PlaybackSession->Position.Duration <= c_hnsPerSecond / 4; }, L"the position back at the start");
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(wmpb::MediaPlaybackState::Paused, scene.player->PlaybackSession->PlaybackState, L"Stop leaves the player paused");
            });
        }

        //------------------------------------------------------------------------
        // Test case: repeat button for an item and for a playback list
        //------------------------------------------------------------------------
        void MediaTransportControlsInteractionTests::RepeatButtonCyclesRepeatModeForItemAndPlaybackList()
        {
            TestCleanupWrapper cleanup;
            MediaScene scene;
            CreateMediaScene(scene, 860, 360, true /*transportControls*/, [](MediaScene& s)
            {
                s.mtc->IsRepeatButtonVisible = true;
                s.mtc->IsRepeatEnabled = true;
            });
            OpenSource(scene, []() { return CreateMediaItem(L"blueframe_video.mp4"); });

            xaml_primitives::ButtonBase^ repeat = nullptr;
            RunOnUIThread([&]() { repeat = FindPart<xaml_primitives::ButtonBase>(scene.mpe, L"RepeatButton"); });
            auto waitForName = [&](const wchar_t* name)
            {
                std::wstring expected(name);
                auto button = repeat;
                WaitUntil([button, expected]() { return expected == xaml_automation::AutomationProperties::GetName(button)->Data(); },
                    WEX::Common::String().Format(L"repeat button name '%s'", name));
            };
            auto player = scene.player;

            waitForName(L"Repeat None");
            LOG_OUTPUT(L"Single item: repeat toggles looping.");
            InvokeButton(repeat);
            WaitUntil([player]() { return player->IsLoopingEnabled; }, L"looping on");
            waitForName(L"Repeat One");
            InvokeButton(repeat);
            WaitUntil([player]() { return !player->IsLoopingEnabled; }, L"looping off");
            waitForName(L"Repeat None");

            LOG_OUTPUT(L"Playback list with AutoRepeatEnabled: the button starts at Repeat All and cycles None, One, All.");
            wmpb::MediaPlaybackList^ list = nullptr;
            OpenSource(scene, [&list]()
            {
                list = ref new wmpb::MediaPlaybackList();
                list->Items->Append(CreateMediaItem(L"blueframe_video.mp4"));
                list->Items->Append(CreateMediaItem(L"blueframe_video.mp4"));
                list->AutoRepeatEnabled = true;
                return list;
            });
            waitForName(L"Repeat All");

            InvokeButton(repeat);
            WaitUntil([list, player]() { return !list->AutoRepeatEnabled && !player->IsLoopingEnabled; }, L"repeat off");
            waitForName(L"Repeat None");
            InvokeButton(repeat);
            WaitUntil([list, player]() { return player->IsLoopingEnabled; }, L"repeat one");
            waitForName(L"Repeat One");
            InvokeButton(repeat);
            WaitUntil([list, player]() { return list->AutoRepeatEnabled && !player->IsLoopingEnabled; }, L"repeat all");
            waitForName(L"Repeat All");
            RunOnUIThread([&]() { list = nullptr; });
        }

        //------------------------------------------------------------------------
        // Test case: volume slider and mouse wheel
        //------------------------------------------------------------------------
        void MediaTransportControlsInteractionTests::VolumeSliderSetsVolumeMutesAtZeroAndFollowsMouseWheel()
        {
            TestCleanupWrapper cleanup;
            MediaScene scene;
            CreateMediaScene(scene, 860, 360, true /*transportControls*/);
            OpenSource(scene, []() { return CreateMediaItem(L"blueframe_video.mp4"); });

            xaml_controls::Button^ volumeButton = nullptr;
            RunOnUIThread([&]() { volumeButton = FindPart<xaml_controls::Button>(scene.mpe, L"VolumeMuteButton"); });
            InvokeButton(volumeButton);

            xaml_controls::Slider^ slider = nullptr;
            auto root = scene.root;
            WaitUntil([&slider, root]()
            {
                slider = dynamic_cast<xaml_controls::Slider^>(TreeHelper::GetVisualChildByNameFromOpenPopups(L"VolumeSlider", root));
                return slider != nullptr && slider->ActualWidth > 0;
            }, L"the volume flyout with its slider");
            auto closeFlyout = wil::scope_exit([&]()
            {
                try
                {
                    RunOnUIThread([&]() { volumeButton->Flyout->Hide(); });
                    TestServices::WindowHelper->WaitForIdle();
                }
                catch (...)
                {
                    WEX::Logging::Log::Warning(L"Failed to close the volume flyout");
                }
            });

            auto player = scene.player;
            auto setSliderValue = [&](double value)
            {
                RunOnUIThread([&]()
                {
                    LOG_OUTPUT(L"Volume slider value %.0f", value);
                    auto provider = safe_cast<uia_provider::IRangeValueProvider^>(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(slider));
                    provider->SetValue(value);
                });
            };

            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(0.0, slider->Minimum);
                VERIFY_ARE_EQUAL(100.0, slider->Maximum);
                VerifyText(L"Volume", xaml_automation::AutomationProperties::GetName(slider), L"Volume slider name");
            });

            setSliderValue(30);
            WaitUntil([player]() { return std::abs(player->Volume - 0.30) < 0.001 && !player->IsMuted; }, L"volume 0.30, not muted");
            setSliderValue(0);
            WaitUntil([player]() { return player->Volume == 0.0 && player->IsMuted; }, L"volume 0 and muted");
            setSliderValue(30);
            WaitUntil([player]() { return std::abs(player->Volume - 0.30) < 0.001 && !player->IsMuted; }, L"volume 0.30 and unmuted");
            LOG_OUTPUT(L"Only zero mutes: the lowest audible step keeps the player unmuted.");
            setSliderValue(1);
            WaitUntil([player]() { return std::abs(player->Volume - 0.01) < 0.0001; }, L"volume 0.01");
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { VERIFY_IS_FALSE(scene.player->IsMuted, L"Volume 1 does not mute"); });
            setSliderValue(30);
            WaitUntil([player]() { return std::abs(player->Volume - 0.30) < 0.001 && !player->IsMuted; }, L"volume 0.30 again");

            LOG_OUTPUT(L"One wheel notch up raises the slider by two (and the volume with it); one notch down brings it back.");
            TestServices::InputHelper->ScrollMouseWheel(slider, 1);
            TestServices::WindowHelper->WaitForIdle();
            double afterNotch = 0;
            WaitUntil([slider, &afterNotch]() { afterNotch = slider->Value; return afterNotch != 30.0; }, L"the slider to follow the wheel");
            VERIFY_ARE_EQUAL(32.0, afterNotch, L"One upward wheel notch raises the volume slider by 2");
            WaitUntil([player]() { return std::abs(player->Volume - 0.32) < 0.001; }, L"the player volume 0.32");
            TestServices::InputHelper->ScrollMouseWheel(slider, -1);
            TestServices::WindowHelper->WaitForIdle();
            WaitUntil([slider]() { return slider->Value == 30.0; }, L"the downward notch to restore the slider");
            WaitUntil([player]() { return std::abs(player->Volume - 0.30) < 0.001; }, L"the player volume back at 0.30");
        }

        //------------------------------------------------------------------------
        // Test case: control panel auto-hide and pointer input
        //------------------------------------------------------------------------
        void MediaTransportControlsInteractionTests::ControlPanelAutoHidesAndPointerInputKeepsItVisible()
        {
            TestCleanupWrapper cleanup;
            MediaScene scene;
            CreateMediaScene(scene, 640, 360, true /*transportControls*/, [](MediaScene& s) { s.player->IsLoopingEnabled = true; });
            OpenSource(scene, []() { return CreateMediaItem(L"blueframe_video.mp4"); });
            PlayAndWait(scene);

            const wchar_t* group = L"ControlPanelVisibilityStates";
            const std::chrono::milliseconds hideTimeout(20000);

            LOG_OUTPUT(L"The pointer leaves the element: the panel hides after its timeout.");
            TestServices::InputHelper->MoveMouse(scene.outside);
            WaitForVisualState(scene.mtc, group, L"ControlPanelFadeOut", hideTimeout);

            LOG_OUTPUT(L"A pointer move over the video shows the panel.");
            TestServices::InputHelper->MoveMouse(scene.mpe, 0, -100);
            WaitForVisualState(scene.mtc, group, L"ControlPanelFadeIn");

            LOG_OUTPUT(L"A mouse button held over the video keeps the panel visible past its timeout.");
            TestServices::InputHelper->MouseButtonDown(scene.mpe, 0, -100, test_infra::MouseButton::Left);
            auto releaseVideo = wil::scope_exit([&]()
            {
                try { TestServices::InputHelper->MouseButtonUp(scene.mpe, 0, -100, test_infra::MouseButton::Left); }
                catch (...) { WEX::Logging::Log::Warning(L"Failed to release the mouse button"); }
            });
            std::this_thread::sleep_for(std::chrono::milliseconds(5000));
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { VerifyText(L"ControlPanelFadeIn", GetCurrentStateName(scene.mtc, group), L"Panel while the button is held"); });

            LOG_OUTPUT(L"Releasing the button over the video lets the panel hide again while the pointer rests there.");
            releaseVideo.reset();
            WaitForVisualState(scene.mtc, group, L"ControlPanelFadeOut", hideTimeout);

            LOG_OUTPUT(L"A press over the video at the resting pointer position shows the hidden panel.");
            TestServices::InputHelper->MouseButtonDown(scene.mpe, 0, -100, test_infra::MouseButton::Left);
            auto releaseVideoAgain = wil::scope_exit([&]()
            {
                try { TestServices::InputHelper->MouseButtonUp(scene.mpe, 0, -100, test_infra::MouseButton::Left); }
                catch (...) { WEX::Logging::Log::Warning(L"Failed to release the mouse button"); }
            });
            WaitForVisualState(scene.mtc, group, L"ControlPanelFadeIn");
            releaseVideoAgain.reset();

            LOG_OUTPUT(L"After the release the panel hides again once the pointer leaves.");
            TestServices::InputHelper->MoveMouse(scene.outside);
            WaitForVisualState(scene.mtc, group, L"ControlPanelFadeOut", hideTimeout);

            TestServices::InputHelper->MoveMouse(scene.mpe, 0, -100);
            WaitForVisualState(scene.mtc, group, L"ControlPanelFadeIn");
            std::this_thread::sleep_for(std::chrono::milliseconds(500)); // let the fade-in animation make the panel hit-testable

            xaml_controls::Button^ zoom = nullptr;
            xaml_media::Stretch stretchBefore = xaml_media::Stretch::None;
            wf::Point panelBackgroundPoint{};
            RunOnUIThread([&]()
            {
                zoom = FindPart<xaml_controls::Button>(scene.mpe, L"ZoomButton");
                stretchBefore = scene.mpe->Stretch;
                // A point on the panel's own background: inside the left margin of the seek bar row.
                auto panel = FindPart<xaml::FrameworkElement>(scene.mpe, L"ControlPanelGrid");
                auto seekBar = FindPart<xaml::FrameworkElement>(scene.mpe, L"ProgressSlider");
                const float seekBarCenterY = seekBar->TransformToVisual(panel)->TransformPoint(wf::Point(0, static_cast<float>(seekBar->ActualHeight / 2))).Y;
                panelBackgroundPoint = panel->TransformToVisual(nullptr)->TransformPoint(wf::Point(6, seekBarCenterY));
                auto hits = xaml_media::VisualTreeHelper::FindElementsInHostCoordinates(panelBackgroundPoint, panel);
                unsigned int hitCount = 0;
                bool onlyPanel = true;
                for (auto it = hits->First(); it->HasCurrent; it->MoveNext())
                {
                    ++hitCount;
                    onlyPanel = onlyPanel && IsSameObject(it->Current, panel);
                }
                LOG_OUTPUT(L"Panel background point %.1f,%.1f: %u hit(s)", panelBackgroundPoint.X, panelBackgroundPoint.Y, hitCount);
                VERIFY_IS_TRUE(hitCount == 1 && onlyPanel, L"Precondition: only the panel itself is hit at the chosen point");
            });
            auto clicks = std::make_shared<std::atomic<int>>(0);
            auto clickRegistration = CreateSafeEventRegistration(xaml_controls::Button, Click);
            RunOnUIThread([&]()
            {
                clickRegistration.Attach(zoom, ref new xaml::RoutedEventHandler([clicks](Platform::Object^, xaml::RoutedEventArgs^) { ++(*clicks); }));
            });

            // Presses the zoom button, drags the pointer off it to 'dragTo' (the button stops showing as pressed) and
            // releases there: the button loses its capture without a click.
            auto pressZoomAndReleaseElsewhere = [&](std::function<void()> dragTo, std::function<void()> releaseThere, const wchar_t* where)
            {
                TestServices::InputHelper->MouseButtonDown(zoom, 0, 0, test_infra::MouseButton::Left);
                auto release = wil::scope_exit([&]()
                {
                    try { releaseThere(); }
                    catch (...) { WEX::Logging::Log::Warning(L"Failed to release the mouse button"); }
                });
                TestServices::WindowHelper->WaitForIdle();
                RunOnUIThread([&]() { VERIFY_IS_TRUE(zoom->IsPressed, L"Precondition: the zoom button is pressed"); });
                dragTo();
                auto zoomButton = zoom;
                WaitUntil([zoomButton]() { return !zoomButton->IsPressed; }, L"the zoom button to stop showing as pressed once the pointer left it");
                release.reset();
                TestServices::WindowHelper->WaitForIdle();
                RunOnUIThread([&]()
                {
                    VERIFY_IS_FALSE(zoom->IsPressed, WEX::Common::String().Format(L"Released over %s: the zoom button is not pressed", where));
                    VERIFY_ARE_EQUAL(0, clicks->load(), WEX::Common::String().Format(L"Released over %s: releasing off the button does not click it", where));
                    VERIFY_ARE_EQUAL(stretchBefore, scene.mpe->Stretch, WEX::Common::String().Format(L"Released over %s: the zoom command did not run", where));
                });
            };

            LOG_OUTPUT(L"A press on the zoom button released over the panel background: no click, and the panel stays while the pointer rests on it.");
            pressZoomAndReleaseElsewhere(
                [&]() { TestServices::InputHelper->MoveMouse(panelBackgroundPoint); },
                [&]() { TestServices::InputHelper->MouseButtonUp(panelBackgroundPoint, test_infra::MouseButton::Left); },
                L"the panel background");
            std::this_thread::sleep_for(std::chrono::milliseconds(5000)); // longer than the panel's hide timeout
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { VerifyText(L"ControlPanelFadeIn", GetCurrentStateName(scene.mtc, group), L"Panel while the pointer rests on it after the release"); });

            LOG_OUTPUT(L"A press on the zoom button released over another command of the panel: no click, and the panel stays while the pointer rests on that command.");
            xaml_controls::Button^ playPause = nullptr;
            auto playPauseClicks = std::make_shared<std::atomic<int>>(0);
            auto playPauseClickRegistration = CreateSafeEventRegistration(xaml_controls::Button, Click);
            RunOnUIThread([&]()
            {
                playPause = FindPart<xaml_controls::Button>(scene.mpe, L"PlayPauseButton");
                playPauseClickRegistration.Attach(playPause, ref new xaml::RoutedEventHandler([playPauseClicks](Platform::Object^, xaml::RoutedEventArgs^) { ++(*playPauseClicks); }));
            });
            pressZoomAndReleaseElsewhere(
                [&]() { TestServices::InputHelper->MoveMouse(playPause); },
                [&]() { TestServices::InputHelper->MouseButtonUp(playPause, 0, 0, test_infra::MouseButton::Left); },
                L"the play/pause button");
            std::this_thread::sleep_for(std::chrono::milliseconds(5000)); // longer than the panel's hide timeout
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                VerifyText(L"ControlPanelFadeIn", GetCurrentStateName(scene.mtc, group), L"Panel while the pointer rests on one of its commands after the release");
                VERIFY_ARE_EQUAL(0, playPauseClicks->load(), L"Releasing over the play/pause button without pressing it does not click it");
                VERIFY_ARE_EQUAL(wmpb::MediaPlaybackState::Playing, scene.player->PlaybackSession->PlaybackState, L"Playback continues");
            });

            LOG_OUTPUT(L"A press on the zoom button released over the video: no click, and the panel hides with the pointer resting over the video.");
            pressZoomAndReleaseElsewhere(
                [&]() { TestServices::InputHelper->MoveMouse(scene.mpe, 0, -100); },
                [&]() { TestServices::InputHelper->MouseButtonUp(scene.mpe, 0, -100, test_infra::MouseButton::Left); },
                L"the video");
            WaitForVisualState(scene.mtc, group, L"ControlPanelFadeOut", hideTimeout);
        }

        //------------------------------------------------------------------------
        // Test case: disengaging the seek bar ends scrubbing
        //------------------------------------------------------------------------
        void MediaTransportControlsInteractionTests::LeavingSeekBarFocusEngagementEndsScrubbing()
        {
            TestCleanupWrapper cleanup;
            MediaScene scene;
            CreateMediaScene(scene, 640, 360, true /*transportControls*/, [](MediaScene& s)
            {
                s.player->IsLoopingEnabled = true;
                s.mtc->ShowAndHideAutomatically = false;
            });
            OpenSource(scene, []() { return CreateMediaItem(L"blueframe_video.mp4"); });
            PlayAndWait(scene);

            xaml_controls::Slider^ seekBar = nullptr;
            RunOnUIThread([&]()
            {
                seekBar = FindPart<xaml_controls::Slider>(scene.mpe, L"ProgressSlider");
                VERIFY_IS_TRUE(seekBar->IsFocusEngagementEnabled, L"Precondition: the seek bar of the default template supports focus engagement");
                VERIFY_ARE_EQUAL(1.0, scene.player->PlaybackSession->PlaybackRate, L"Precondition: normal playback rate");
                VERIFY_IS_TRUE(seekBar->Focus(xaml::FocusState::Keyboard), L"Precondition: the seek bar takes keyboard focus");
            });
            TestServices::WindowHelper->WaitForIdle();

            auto disengaged = std::make_shared<Event>();
            auto disengagedRegistration = CreateSafeEventRegistration(xaml_controls::Control, FocusDisengaged);
            RunOnUIThread([&]()
            {
                disengagedRegistration.Attach(seekBar, ref new wf::TypedEventHandler<xaml_controls::Control^, xaml_controls::FocusDisengagedEventArgs^>(
                    [disengaged](xaml_controls::Control^, xaml_controls::FocusDisengagedEventArgs^) { disengaged->Set(); }));
                seekBar->IsFocusEngaged = true;
                VERIFY_IS_TRUE(seekBar->IsFocusEngaged, L"The focused seek bar is engaged");

                LOG_OUTPUT(L"Moving the engaged seek bar forward by a tenth of its range.");
                seekBar->Value = (std::min)(seekBar->Maximum, seekBar->Value + (seekBar->Maximum - seekBar->Minimum) / 10);
            });
            auto player = scene.player;
            WaitUntil([player]() { return player->PlaybackSession->PlaybackRate == 0.0; }, L"scrubbing to run at playback rate 0");
            RunOnUIThread([&]() { VERIFY_IS_TRUE(seekBar->IsFocusEngaged, L"The seek bar is still engaged while scrubbing"); });

            LOG_OUTPUT(L"Disengaging the seek bar.");
            RunOnUIThread([&]() { seekBar->RemoveFocusEngagement(); });
            disengaged->WaitFor(c_eventTimeout);
            WaitUntil([player]() { return player->PlaybackSession->PlaybackRate == 1.0; }, L"the playback rate before scrubbing to be restored");
            RunOnUIThread([&]()
            {
                VERIFY_IS_FALSE(seekBar->IsFocusEngaged, L"The seek bar is no longer engaged");
                VERIFY_ARE_EQUAL(wmpb::MediaPlaybackState::Playing, scene.player->PlaybackSession->PlaybackState, L"Playback continues after scrubbing");
            });
        }

        //------------------------------------------------------------------------
        // Test case: automation clients are told about the play/pause name change
        //------------------------------------------------------------------------
        void MediaTransportControlsInteractionTests::PlayPauseNameChangeIsReportedToAutomationClients()
        {
            TestCleanupWrapper cleanup;
            MediaScene scene;
            CreateMediaScene(scene, 640, 360, true /*transportControls*/, [](MediaScene& s)
            {
                s.player->IsLoopingEnabled = true;
                s.mtc->ShowAndHideAutomatically = false;
            });
            OpenSource(scene, []() { return CreateMediaItem(L"blueframe_video.mp4"); });
            RunOnUIThread([&]()
            {
                VerifyText(L"Play", xaml_automation::AutomationProperties::GetName(FindPart<xaml::DependencyObject>(scene.mpe, L"PlayPauseButton")), L"Precondition: play/pause name while paused");
                Platform::Object^ uiaWindow = nullptr;
                TestServices::WindowHelper->GetUIAWindow(&uiaWindow);
                TestServices::Utilities->SetMockUIAClientsListening();
            });
            auto clearListening = wil::scope_exit([]()
            {
                try { RunOnUIThread([]() { TestServices::Utilities->ClearMockUIAClientsListening(); }); }
                catch (...) { WEX::Logging::Log::Warning(L"Failed to clear the mock UIA listening state"); }
            });
            AutomationClient::AutomationClientInitializer::TEMP_WaitForDefault();

            auto recorder = Microsoft::WRL::Make<NameChangeRecorder>();
            std::shared_ptr<AutomationClient::AutomationClientManager> clientManager;
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                clientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromWindow();
                Microsoft::WRL::ComPtr<IUIAutomation> automation;
                Microsoft::WRL::ComPtr<IUIAutomationElement> window;
                clientManager->GetAutomation(&automation);
                clientManager->GetCurrentUIAutomationElement(&window);
                PROPERTYID nameProperty = UIA_NamePropertyId;
                Common::AutoSafeArray<VT_I4> properties(1);
                properties.AddElement(&nameProperty);
                // Cache the AutomationId so that the handler can tell which element raised a change without calling back.
                Microsoft::WRL::ComPtr<IUIAutomationCacheRequest> cacheRequest;
                VERIFY_SUCCEEDED(automation->CreateCacheRequest(&cacheRequest));
                VERIFY_SUCCEEDED(cacheRequest->AddProperty(UIA_AutomationIdPropertyId));
                VERIFY_SUCCEEDED(automation->AddPropertyChangedEventHandler(window.Get(), TreeScope_Subtree, cacheRequest.Get(), recorder.Get(), properties.Get()));
            });
            auto removeHandler = wil::scope_exit([&]()
            {
                try
                {
                    UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
                    {
                        Microsoft::WRL::ComPtr<IUIAutomation> automation;
                        Microsoft::WRL::ComPtr<IUIAutomationElement> window;
                        clientManager->GetAutomation(&automation);
                        clientManager->GetCurrentUIAutomationElement(&window);
                        automation->RemovePropertyChangedEventHandler(window.Get(), recorder.Get());
                    });
                }
                catch (...) { WEX::Logging::Log::Warning(L"Failed to remove the UIA property changed handler"); }
            });

            LOG_OUTPUT(L"Starting playback: the button is renamed to Pause.");
            const size_t beforePlay = recorder->Count();
            PlayAndWait(scene);
            WaitUntil([recorder, beforePlay]() { return recorder->ContainsSince(beforePlay, L"PlayPauseButton", L"Pause"); }, L"a Name change of PlayPauseButton to 'Pause'");

            LOG_OUTPUT(L"Pausing: the button is renamed to Play.");
            const size_t beforePause = recorder->Count();
            DoAndWaitForPlaybackState(scene.player, wmpb::MediaPlaybackState::Paused, [&]() { RunOnUIThread([&]() { scene.player->Pause(); }); });
            WaitUntil([recorder, beforePause]() { return recorder->ContainsSince(beforePause, L"PlayPauseButton", L"Play"); }, L"a Name change of PlayPauseButton to 'Play' after pausing");
            RunOnUIThread([&]()
            {
                VerifyText(L"Play", xaml_automation::AutomationProperties::GetName(FindPart<xaml::DependencyObject>(scene.mpe, L"PlayPauseButton")), L"Play/pause name after pausing");
            });
        }

        //------------------------------------------------------------------------
        void MediaTransportControlsInteractionTests::PageUpAndPageDownOnSeekBarEndScrubbingAndRestorePlayback()
        {
            TestCleanupWrapper cleanup;
            MediaScene scene;
            CreateMediaScene(scene, 640, 360, true /*transportControls*/, [](MediaScene& s)
            {
                s.player->IsLoopingEnabled = true;
                s.mtc->ShowAndHideAutomatically = false;
            });
            OpenSource(scene, []() { return CreateMediaItem(L"blueframe_video.mp4"); });
            PlayAndWait(scene);

            xaml_controls::Slider^ seekBar = nullptr;
            RunOnUIThread([&]()
            {
                seekBar = FindPart<xaml_controls::Slider>(scene.mpe, L"ProgressSlider");
                VERIFY_IS_NOT_NULL(seekBar);
                VERIFY_ARE_EQUAL(1.0, scene.player->PlaybackSession->PlaybackRate, L"Precondition: normal playback rate");
                VERIFY_IS_TRUE(seekBar->Focus(xaml::FocusState::Keyboard), L"Precondition: seek bar takes keyboard focus");
            });
            TestServices::WindowHelper->WaitForIdle();

            auto player = scene.player;
            auto getSeekValue = [&]()
            {
                double v = 0.0;
                RunOnUIThread([&]() { v = seekBar->Value; });
                return v;
            };

            // Hold PageUp while playing: scrubbing engages (PlaybackRate == 0.0) and releasing restores 1.0.
            {
                auto releasePageUp = wil::scope_exit([]() { TestServices::KeyboardHelper->PressKeySequence(L"$u$_pageup"); });
                TestServices::KeyboardHelper->PressKeySequence(L"$d$_pageup");
                WaitUntil([player]() { return player->PlaybackSession->PlaybackRate == 0.0; },
                    L"scrubbing to pause playback while PageUp is held on seek bar");
            }
            TestServices::WindowHelper->WaitForIdle();
            WaitUntil([player]() { return player->PlaybackSession->PlaybackRate == 1.0; },
                L"playback rate to be restored after PageUp release on seek bar");

            // Hold PageDown while playing: scrubbing engages (PlaybackRate == 0.0) and releasing restores 1.0.
            {
                auto releasePageDown = wil::scope_exit([]() { TestServices::KeyboardHelper->PressKeySequence(L"$u$_pagedown"); });
                TestServices::KeyboardHelper->PressKeySequence(L"$d$_pagedown");
                WaitUntil([player]() { return player->PlaybackSession->PlaybackRate == 0.0; },
                    L"scrubbing to pause playback while PageDown is held on seek bar");
            }
            TestServices::WindowHelper->WaitForIdle();
            WaitUntil([player]() { return player->PlaybackSession->PlaybackRate == 1.0; },
                L"playback rate to be restored after PageDown release on seek bar");

                // An ignored Ctrl+PageUp during Right-arrow scrubbing must not end scrubbing on KeyUp,
                // even when Ctrl is released before PageUp.
                {
                    auto releaseKeys = wil::scope_exit([]()
                    {
                        TestServices::KeyboardHelper->PressKeySequence(L"$u$_pageup");
                        TestServices::KeyboardHelper->PressKeySequence(L"$u$_ctrl");
                        TestServices::KeyboardHelper->PressKeySequence(L"$u$_right");
                    });
                    TestServices::KeyboardHelper->PressKeySequence(L"$d$_right");
                    WaitUntil([player]() { return player->PlaybackSession->PlaybackRate == 0.0; },
                        L"scrubbing to pause playback while Right is held on seek bar");
                    TestServices::KeyboardHelper->PressKeySequence(L"$d$_ctrl");
                    TestServices::KeyboardHelper->PressKeySequence(L"$d$_pageup");
                    TestServices::KeyboardHelper->PressKeySequence(L"$u$_ctrl");
                    TestServices::KeyboardHelper->PressKeySequence(L"$u$_pageup");
                    TestServices::WindowHelper->WaitForIdle();
                    VERIFY_ARE_EQUAL(0.0, player->PlaybackSession->PlaybackRate,
                        L"Releasing an ignored Ctrl+PageUp must not end scrubbing while Right is held");
                }
                TestServices::WindowHelper->WaitForIdle();
                WaitUntil([player]() { return player->PlaybackSession->PlaybackRate == 1.0; },
                    L"playback rate to be restored after Right release on seek bar");

            // Modified Ctrl+PageUp must NOT enter scrubbing mode or pause playback.
            {
                auto releaseCtrlPageUp = wil::scope_exit([]()
                {
                    TestServices::KeyboardHelper->PressKeySequence(L"$u$_pageup");
                    TestServices::KeyboardHelper->PressKeySequence(L"$u$_ctrl");
                });
                TestServices::KeyboardHelper->PressKeySequence(L"$d$_ctrl");
                TestServices::KeyboardHelper->PressKeySequence(L"$d$_pageup");
                TestServices::WindowHelper->WaitForIdle();
                VERIFY_ARE_EQUAL(1.0, player->PlaybackSession->PlaybackRate,
                    L"Ctrl+PageUp must not enter scrubbing mode on the seek bar");
            }
            TestServices::WindowHelper->WaitForIdle();

            // Pause and seek to mid-clip without setting seekBar->Value directly (which would leave scrub mode active),
            // then wait for idle before reading pausedStart so async PositionChanged cannot race the baseline.
            DoAndWaitForPlaybackState(player, wmpb::MediaPlaybackState::Paused, [&]()
            {
                RunOnUIThread([&]() { player->Pause(); });
            });
            INT64 durationHns = 0;
            RunOnUIThread([&]() { durationHns = player->PlaybackSession->NaturalDuration.Duration; });
            VERIFY_IS_GREATER_THAN(durationHns, 0ll, L"Precondition: clip must have a positive duration");
            SeekTo(player, durationHns / 2);
            TestServices::WindowHelper->WaitForIdle();

            // ProgressSlider uses the default Slider range [0, 100] with LargeChange = 10.
            constexpr double expectedLargeChange = 10.0;
            const double pausedStart = getSeekValue();

            TestServices::KeyboardHelper->PageUp();
            TestServices::WindowHelper->WaitForIdle();
            const double afterPausedPageUp = getSeekValue();
            VERIFY_IS_GREATER_THAN_OR_EQUAL(afterPausedPageUp - pausedStart, expectedLargeChange * 0.5,
                L"PageUp while paused must step seek bar forward by at least half of LargeChange");
            VERIFY_IS_LESS_THAN_OR_EQUAL(afterPausedPageUp - pausedStart, expectedLargeChange * 1.5,
                L"PageUp while paused must not jump far past LargeChange");

            TestServices::KeyboardHelper->PageDown();
            TestServices::WindowHelper->WaitForIdle();
            const double afterPausedPageDown = getSeekValue();
            VERIFY_IS_GREATER_THAN_OR_EQUAL(afterPausedPageUp - afterPausedPageDown, expectedLargeChange * 0.5,
                L"PageDown while paused must step seek bar backward by at least half of LargeChange");
            VERIFY_IS_LESS_THAN_OR_EQUAL(afterPausedPageUp - afterPausedPageDown, expectedLargeChange * 1.5,
                L"PageDown while paused must not jump far past LargeChange");
        }

        //------------------------------------------------------------------------
        // Test case: moving focus away while a Page key is held ends scrubbing
        //------------------------------------------------------------------------
        void MediaTransportControlsInteractionTests::LosingSeekBarFocusWhileHoldingPageKeyEndsScrubbing()
        {
            TestCleanupWrapper cleanup;
            MediaScene scene;
            CreateMediaScene(scene, 640, 360, true /*transportControls*/, [](MediaScene& s)
            {
                s.player->IsLoopingEnabled = true;
                s.mtc->ShowAndHideAutomatically = false;
            });
            OpenSource(scene, []() { return CreateMediaItem(L"blueframe_video.mp4"); });
            PlayAndWait(scene);

            xaml_controls::Slider^ seekBar = nullptr;
            xaml_controls::Button^ playPause = nullptr;
            // A ThumbnailRequested handler makes keyboard scrubbing show the seek bar thumbnail tooltip.
            auto thumbnailRegistration = CreateSafeEventRegistration(xaml_controls::MediaTransportControls, ThumbnailRequested);
            RunOnUIThread([&]()
            {
                thumbnailRegistration.Attach(scene.mtc, ref new wf::TypedEventHandler<xaml_controls::MediaTransportControls^, xaml_media::MediaTransportControlsThumbnailRequestedEventArgs^>(
                    [](xaml_controls::MediaTransportControls^, xaml_media::MediaTransportControlsThumbnailRequestedEventArgs^) {}));
                seekBar = FindPart<xaml_controls::Slider>(scene.mpe, L"ProgressSlider");
                playPause = FindPart<xaml_controls::Button>(scene.mpe, L"PlayPauseButton");
                VERIFY_IS_NOT_NULL(seekBar);
                VERIFY_IS_NOT_NULL(playPause);
                VERIFY_ARE_EQUAL(1.0, scene.player->PlaybackSession->PlaybackRate, L"Precondition: normal playback rate");
            });

            auto player = scene.player;
            auto verifyFocusLossEndsScrubbing = [&](bool engage, Platform::String^ keyDown, Platform::String^ keyUp, std::function<void()> moveFocusAway)
            {
                RunOnUIThread([&]()
                {
                    VERIFY_IS_TRUE(seekBar->Focus(xaml::FocusState::Keyboard), L"Precondition: seek bar takes keyboard focus");
                    if (engage)
                    {
                        seekBar->IsFocusEngaged = true;
                        VERIFY_IS_TRUE(seekBar->IsFocusEngaged, L"Precondition: seek bar is engaged");
                    }
                });
                TestServices::WindowHelper->WaitForIdle();

                auto releaseKey = wil::scope_exit([keyUp]() { TestServices::KeyboardHelper->PressKeySequence(keyUp); });
                TestServices::KeyboardHelper->PressKeySequence(keyDown);
                WaitUntil([player]() { return player->PlaybackSession->PlaybackRate == 0.0; },
                    L"scrubbing to pause playback while a Page key is held on seek bar");
                TestServices::WindowHelper->WaitForIdle();
                RunOnUIThread([&]() { VERIFY_IS_TRUE(seekBar->IsThumbToolTipEnabled, L"The thumbnail is shown while a Page key is held"); });

                moveFocusAway();
                TestServices::WindowHelper->WaitForIdle();
                WaitUntil([player]() { return player->PlaybackSession->PlaybackRate == 1.0; },
                    L"playback rate to be restored when focus leaves the seek bar with a Page key held");
                RunOnUIThread([&]()
                {
                    VERIFY_IS_FALSE(IsSameObject(seekBar, xaml_input::FocusManager::GetFocusedElement(seekBar->XamlRoot)), L"Focus left the seek bar");
                    VERIFY_IS_FALSE(seekBar->IsFocusEngaged);
                    VERIFY_IS_FALSE(seekBar->IsThumbToolTipEnabled, L"The thumbnail is hidden after focus loss");
                });

                // The release goes back to the seek bar: it must not disturb playback.
                RunOnUIThread([&]() { VERIFY_IS_TRUE(seekBar->Focus(xaml::FocusState::Keyboard)); });
                TestServices::WindowHelper->WaitForIdle();
                releaseKey.reset();
                TestServices::WindowHelper->WaitForIdle();
                VERIFY_ARE_EQUAL(1.0, player->PlaybackSession->PlaybackRate, L"Releasing the Page key keeps normal playback");
                RunOnUIThread([&]() { VERIFY_IS_FALSE(seekBar->IsThumbToolTipEnabled); });
            };

            LOG_OUTPUT(L"Tab away while PageUp is held on the non-engaged seek bar.");
            verifyFocusLossEndsScrubbing(false, L"$d$_pageup", L"$u$_pageup", []() { TestServices::KeyboardHelper->Tab(); });

            LOG_OUTPUT(L"Move focus away while PageDown is held on the engaged seek bar.");
            verifyFocusLossEndsScrubbing(true, L"$d$_pagedown", L"$u$_pagedown", [&]()
            {
                RunOnUIThread([&]() { VERIFY_IS_TRUE(playPause->Focus(xaml::FocusState::Keyboard)); });
            });
        }

    } } }
} } } }
