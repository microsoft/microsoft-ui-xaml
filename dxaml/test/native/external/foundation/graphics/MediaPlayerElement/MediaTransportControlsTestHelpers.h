// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

// Shared helpers for the MediaPlayerElement / MediaTransportControls integration tests that host a MediaPlayerElement with
// an app-owned MediaPlayer. Every wait is bounded, and callbacks that can outlive a helper only capture owned state.

#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TreeHelper.h>
#include <MediaHelperMPE.h>
#include <atomic>
#include <chrono>
#include <cmath>
#include <functional>
#include <thread>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Graphics { namespace Media { namespace MediaTestHelpers {

        using namespace ::Microsoft::UI::Xaml::Tests::Common;

        namespace wmpb = ::Windows::Media::Playback;
        namespace wmcore = ::Windows::Media::Core;

        const INT64 c_hnsPerSecond = 10000000;
        const std::chrono::milliseconds c_eventTimeout(15000);

        // Selects en-US resources for the lifetime of the object so that localized strings are machine independent.
        class EnglishResourcesScope
        {
        public:
            EnglishResourcesScope()
            {
                test_infra::TestServices::Utilities->SetApplicationLanguageOverride(L"en-US");
            }

            ~EnglishResourcesScope()
            {
                try
                {
                    test_infra::TestServices::Utilities->ClearApplicationLanguageOverride();
                }
                catch (...)
                {
                    WEX::Logging::Log::Error(L"Failed to clear the en-US application language override");
                }
            }

            EnglishResourcesScope(const EnglishResourcesScope&) = delete;
            EnglishResourcesScope& operator=(const EnglishResourcesScope&) = delete;
        };

        // A MediaPlayerElement with an app-owned MediaPlayer (AutoPlay off) at the top left of a Grid. 'outside' is a
        // Border to the right of the element, used as a pointer target that is not over the element.
        struct MediaScene
        {
            // First member: constructed before any control of the scene and destroyed after the scene released them.
            EnglishResourcesScope englishResources;
            xaml_controls::Grid^ root = nullptr;
            xaml_controls::Border^ outside = nullptr;
            xaml_controls::MediaPlayerElement^ mpe = nullptr;
            wmpb::MediaPlayer^ player = nullptr;
            xaml_controls::MediaTransportControls^ mtc = nullptr;

            MediaScene() = default;
            MediaScene(const MediaScene&) = delete;
            MediaScene& operator=(const MediaScene&) = delete;

            ~MediaScene()
            {
                try
                {
                    RunOnUIThread([this]()
                    {
                        if (player != nullptr)
                        {
                            try
                            {
                                player->Pause();
                            }
                            catch (Platform::Exception^)
                            {
                                // The player may already be closed.
                            }
                        }
                        mtc = nullptr;
                        mpe = nullptr;
                        player = nullptr;
                        outside = nullptr;
                        root = nullptr;
                    });
                }
                catch (...)
                {
                    WEX::Logging::Log::Warning(L"Failed to release the MediaPlayerElement scene on the UI thread");
                }
            }
        };

        // Must be called on the UI thread.
        template <typename T>
        T^ FindPart(xaml::FrameworkElement^ root, Platform::String^ name)
        {
            auto part = dynamic_cast<T^>(TreeHelper::GetVisualChildByName(root, name));
            VERIFY_IS_NOT_NULL(part, WEX::Common::String().Format(L"Template part '%s'", name->Data()));
            return part;
        }

        inline void CreateMediaScene(
            MediaScene& scene,
            double width,
            double height,
            bool transportControls,
            std::function<void(MediaScene&)> configure = nullptr)
        {
            test_infra::TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(1000, 600));
            RunOnUIThread([&]()
            {
                scene.root = ref new xaml_controls::Grid();
                auto left = ref new xaml_controls::ColumnDefinition();
                left->Width = xaml::GridLengthHelper::FromValueAndType(1, xaml::GridUnitType::Star);
                auto right = ref new xaml_controls::ColumnDefinition();
                right->Width = xaml::GridLengthHelper::FromPixels(120);
                scene.root->ColumnDefinitions->Append(left);
                scene.root->ColumnDefinitions->Append(right);

                scene.outside = ref new xaml_controls::Border();
                scene.outside->Background = ref new xaml_media::SolidColorBrush(::Microsoft::UI::Colors::Gray);
                xaml_controls::Grid::SetColumn(scene.outside, 1);
                scene.root->Children->Append(scene.outside);

                scene.mpe = ref new xaml_controls::MediaPlayerElement();
                scene.mpe->Width = width;
                scene.mpe->Height = height;
                scene.mpe->HorizontalAlignment = xaml::HorizontalAlignment::Left;
                scene.mpe->VerticalAlignment = xaml::VerticalAlignment::Top;
                scene.player = ref new wmpb::MediaPlayer();
                scene.player->AutoPlay = false;
                scene.mpe->SetMediaPlayer(scene.player);
                scene.mpe->AreTransportControlsEnabled = transportControls;
                scene.mtc = scene.mpe->TransportControls;
                if (configure)
                {
                    configure(scene);
                }
                scene.root->Children->Append(scene.mpe);
                test_infra::TestServices::WindowHelper->WindowContent = scene.root;
            });
            test_infra::TestServices::WindowHelper->WaitForIdle();
        }

        inline wmpb::MediaPlaybackItem^ CreateMediaItem(Platform::String^ fileName)
        {
            auto uri = ref new wf::Uri(MediaHelperMPE::GetDefaultResourcePath() + fileName);
            return ref new wmpb::MediaPlaybackItem(wmcore::MediaSource::CreateFromUri(uri));
        }

        // Sets the element source and waits for MediaOpened (MediaFailed fails the precondition).
        inline void OpenSource(MediaScene& scene, std::function<wmpb::IMediaPlaybackSource^()> createSource)
        {
            struct OpenResult
            {
                Event done;
                std::atomic<bool> failed{ false };
                std::atomic<int> error{ 0 };
            };
            auto result = std::make_shared<OpenResult>();
            auto openedRegistration = CreateSafeEventRegistration(wmpb::MediaPlayer, MediaOpened);
            auto failedRegistration = CreateSafeEventRegistration(wmpb::MediaPlayer, MediaFailed);
            RunOnUIThread([&]()
            {
                openedRegistration.Attach(
                    scene.player,
                    ref new wf::TypedEventHandler<wmpb::MediaPlayer^, Platform::Object^>([result](wmpb::MediaPlayer^, Platform::Object^)
                {
                    result->done.Set();
                }));
                failedRegistration.Attach(
                    scene.player,
                    ref new wf::TypedEventHandler<wmpb::MediaPlayer^, wmpb::MediaPlayerFailedEventArgs^>([result](wmpb::MediaPlayer^, wmpb::MediaPlayerFailedEventArgs^ args)
                {
                    result->error.store(static_cast<int>(args->Error));
                    result->failed.store(true);
                    result->done.Set();
                }));
                scene.mpe->Source = createSource();
            });
            result->done.WaitFor(c_eventTimeout);
            VERIFY_IS_FALSE(result->failed.load(), WEX::Common::String().Format(L"Precondition: the media opens (MediaPlayerError %d)", result->error.load()));
            test_infra::TestServices::WindowHelper->WaitForIdle();
        }

        inline bool IsSameObject(Platform::Object^ first, Platform::Object^ second)
        {
            if (first == nullptr || second == nullptr)
            {
                return first == second;
            }
            Microsoft::WRL::ComPtr<IUnknown> firstIdentity;
            Microsoft::WRL::ComPtr<IUnknown> secondIdentity;
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(first)->QueryInterface(IID_PPV_ARGS(&firstIdentity)));
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(second)->QueryInterface(IID_PPV_ARGS(&secondIdentity)));
            return firstIdentity.Get() == secondIdentity.Get();
        }

        inline void VerifyText(const wchar_t* expected, Platform::String^ actual, const wchar_t* what)
        {
            VERIFY_IS_TRUE(actual != nullptr && wcscmp(expected, actual->Data()) == 0,
                WEX::Common::String().Format(L"%s: expected '%s', actual '%s'", what, expected, actual == nullptr ? L"<null>" : actual->Data()));
        }

        // Must be called on the UI thread: the automation name and the content of the ToolTip the transport controls attach.
        inline void VerifyNameAndToolTip(xaml::DependencyObject^ element, const wchar_t* expected, const wchar_t* what)
        {
            VerifyText(expected, xaml_automation::AutomationProperties::GetName(element), WEX::Common::String().Format(L"%s automation name", what));
            auto toolTip = dynamic_cast<xaml_controls::ToolTip^>(xaml_controls::ToolTipService::GetToolTip(element));
            VERIFY_IS_NOT_NULL(toolTip, WEX::Common::String().Format(L"%s has a ToolTip", what));
            VerifyText(expected, dynamic_cast<Platform::String^>(toolTip->Content), WEX::Common::String().Format(L"%s ToolTip text", what));
        }

        // Polls 'predicate' on the UI thread until it holds; fails after 'timeout'. Used for MediaPlayer state that has no
        // XAML change notification.
        inline void WaitUntil(std::function<bool()> predicate, const wchar_t* description, std::chrono::milliseconds timeout = c_eventTimeout)
        {
            LOG_OUTPUT(L"Waiting for: %s", description);
            const auto deadline = std::chrono::steady_clock::now() + timeout;
            bool satisfied = false;
            while (true)
            {
                RunOnUIThread([&]() { satisfied = predicate(); });
                if (satisfied || std::chrono::steady_clock::now() >= deadline)
                {
                    break;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
            VERIFY_IS_TRUE(satisfied, WEX::Common::String().Format(L"Timed out waiting for: %s", description));
        }

        // Runs the action and waits until the playback session reports the requested state.
        inline void DoAndWaitForPlaybackState(wmpb::MediaPlayer^ player, wmpb::MediaPlaybackState state, std::function<void()> action)
        {
            auto reached = std::make_shared<Event>();
            auto registration = CreateSafeEventRegistration(wmpb::MediaPlaybackSession, PlaybackStateChanged);
            RunOnUIThread([&]()
            {
                registration.Attach(
                    player->PlaybackSession,
                    ref new wf::TypedEventHandler<wmpb::MediaPlaybackSession^, Platform::Object^>([reached, state](wmpb::MediaPlaybackSession^ session, Platform::Object^)
                {
                    if (session->PlaybackState == state)
                    {
                        reached->Set();
                    }
                }));
            });
            action();
            RunOnUIThread([&]()
            {
                if (player->PlaybackSession->PlaybackState == state)
                {
                    reached->Set();
                }
            });
            reached->WaitFor(c_eventTimeout);
            test_infra::TestServices::WindowHelper->WaitForIdle();
        }

        inline void DoAndWaitForSeekCompleted(wmpb::MediaPlayer^ player, std::function<void()> action)
        {
            auto completed = std::make_shared<Event>();
            auto registration = CreateSafeEventRegistration(wmpb::MediaPlaybackSession, SeekCompleted);
            RunOnUIThread([&]()
            {
                registration.Attach(
                    player->PlaybackSession,
                    ref new wf::TypedEventHandler<wmpb::MediaPlaybackSession^, Platform::Object^>([completed](wmpb::MediaPlaybackSession^, Platform::Object^)
                {
                    completed->Set();
                }));
            });
            action();
            completed->WaitFor(c_eventTimeout);
            test_infra::TestServices::WindowHelper->WaitForIdle();
        }

        inline void SeekTo(wmpb::MediaPlayer^ player, INT64 positionHns)
        {
            DoAndWaitForSeekCompleted(player, [&]()
            {
                RunOnUIThread([&]()
                {
                    wf::TimeSpan position;
                    position.Duration = positionHns;
                    player->PlaybackSession->Position = position;
                });
            });
        }

        // Invokes a ButtonBase through its automation peer and waits for its Click event.
        inline void InvokeButton(xaml_primitives::ButtonBase^ button)
        {
            auto clicked = std::make_shared<Event>();
            auto clickRegistration = CreateSafeEventRegistration(xaml_primitives::ButtonBase, Click);
            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"Invoking '%s'", button->Name->Data());
                clickRegistration.Attach(button, ref new xaml::RoutedEventHandler([clicked](Platform::Object^, xaml::RoutedEventArgs^) { clicked->Set(); }));
                auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(button);
                if (auto toggle = dynamic_cast<xaml_automation_peers::ToggleButtonAutomationPeer^>(peer))
                {
                    toggle->Toggle();
                }
                else
                {
                    safe_cast<xaml_automation_peers::ButtonAutomationPeer^>(peer)->Invoke();
                }
            });
            clicked->WaitFor(c_eventTimeout);
            test_infra::TestServices::WindowHelper->WaitForIdle();
        }

        inline void PlayAndWait(MediaScene& scene)
        {
            DoAndWaitForPlaybackState(scene.player, wmpb::MediaPlaybackState::Playing, [&]()
            {
                RunOnUIThread([&]() { scene.player->Play(); });
            });
        }

        // Must be called on the UI thread. Current state of a visual state group of the control's template root.
        inline Platform::String^ GetCurrentStateName(xaml_controls::Control^ control, const wchar_t* groupName)
        {
            auto templateRoot = safe_cast<xaml::FrameworkElement^>(xaml_media::VisualTreeHelper::GetChild(control, 0));
            auto groups = xaml::VisualStateManager::GetVisualStateGroups(templateRoot);
            for (unsigned int i = 0; i < groups->Size; i++)
            {
                auto group = groups->GetAt(i);
                if (wcscmp(group->Name->Data(), groupName) == 0)
                {
                    return group->CurrentState == nullptr ? nullptr : group->CurrentState->Name;
                }
            }
            VERIFY_FAIL(WEX::Common::String().Format(L"Visual state group '%s' not found", groupName));
            return nullptr;
        }

        inline void WaitForVisualState(xaml_controls::Control^ control, const wchar_t* groupName, const wchar_t* stateName, std::chrono::milliseconds timeout = c_eventTimeout)
        {
            std::wstring group(groupName);
            std::wstring state(stateName);
            WaitUntil([control, group, state]()
            {
                auto current = GetCurrentStateName(control, group.c_str());
                return current != nullptr && state == current->Data();
            }, WEX::Common::String().Format(L"visual state %s.%s", groupName, stateName), timeout);
        }

        // Must be called on the UI thread.
        inline std::vector<std::wstring> GetMenuItemTexts(xaml_controls::MenuFlyout^ flyout)
        {
            std::vector<std::wstring> texts;
            for (unsigned int i = 0; i < flyout->Items->Size; i++)
            {
                texts.push_back(safe_cast<xaml_controls::MenuFlyoutItem^>(flyout->Items->GetAt(i))->Text->Data());
            }
            return texts;
        }

        inline void VerifyMenuItemTexts(const std::vector<std::wstring>& expected, const std::vector<std::wstring>& actual)
        {
            VERIFY_ARE_EQUAL(expected.size(), actual.size(), L"Number of menu items");
            for (size_t i = 0; i < expected.size() && i < actual.size(); i++)
            {
                VERIFY_IS_TRUE(expected[i] == actual[i],
                    WEX::Common::String().Format(L"Menu item %zu: expected '%s', actual '%s'", i, expected[i].c_str(), actual[i].c_str()));
            }
        }

    } } } }
} } } }
