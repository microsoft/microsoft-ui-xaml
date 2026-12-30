// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "LoadUnloadTests.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <wil/result_macros.h>
#include <SafeEventRegistration.h>
#include <TestEvent.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <StoryboardMonitorWrapper.h>
#include "..\..\FrameworkTestHelpers.h"

using namespace Platform;
using namespace ::Windows::Foundation;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using namespace WEX::Logging;
using namespace WEX::Common;
using namespace Microsoft;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework {
        namespace Lifetime {

            bool LoadUnloadTests::ClassSetup()
            {
                CommonTestSetupHelper::CommonTestClassSetup();
                return true;
            }

            bool LoadUnloadTests::TestSetup()
            {
                TestServices::WindowHelper->InitializeXaml();
                return true;
            }
            bool LoadUnloadTests::TestCleanup()
            {
                TestServices::WindowHelper->ShutdownXaml();
                TestServices::WindowHelper->VerifyTestCleanup();
                return true;
            }

            void LoadUnloadTests::VerifyEventOrdering()
            {
                xaml_controls::StackPanel^ rootPanel = nullptr;
                xaml_controls::Grid^ grid = nullptr;
                xaml_controls::Button^ button = nullptr;
                auto buttonLoadingEvent = std::make_shared<Event>();
                auto buttonLoadedEvent = std::make_shared<Event>();
                auto buttonUnloadedEvent = std::make_shared<Event>();

                auto gridLoadedEvent = std::make_shared<Event>();
                auto gridUnloadedEvent = std::make_shared<Event>();

                auto buttonLoadingRegistration = CreateSafeEventRegistration(xaml_controls::Button, Loading);
                auto buttonLoadedRegistration = CreateSafeEventRegistration(xaml_controls::Button, Loaded);
                auto buttonUnloadedRegistration = CreateSafeEventRegistration(xaml_controls::Button, Unloaded);
                auto gridLoadedRegistration = CreateSafeEventRegistration(xaml_controls::Grid, Loaded);
                auto gridUnloadedRegistration = CreateSafeEventRegistration(xaml_controls::Grid, Unloaded);

                RunOnUIThread([&]()
                {
                    rootPanel = safe_cast<xaml_controls::StackPanel^> (xaml_markup::XamlReader::Load(
                        L"<StackPanel Width='400' Height='400' VerticalAlignment='Top' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' > "
                        L"  <Grid x:Name='grid'>"
                        L"    <Button x:Name='btn' Content='1234' />"
                        L"  </Grid>"
                        L"</StackPanel>"));

                    grid = safe_cast<xaml_controls::Grid^>(rootPanel->FindName(L"grid"));
                    VERIFY_IS_NOT_NULL(grid);

                    button = safe_cast<xaml_controls::Button^>(rootPanel->FindName(L"btn"));
                    VERIFY_IS_NOT_NULL(button);
                    TestServices::WindowHelper->WindowContent = rootPanel;

                    buttonLoadingRegistration.Attach(button, [&]() {
                        LOG_OUTPUT(L"    Button loading...");
                        auto parent = xaml_media::VisualTreeHelper::GetParent(button);
                        VERIFY_IS_NOT_NULL(parent);
                        buttonLoadingEvent->Set();
                    });
                    buttonLoadedRegistration.Attach(button, [&]() {
                        LOG_OUTPUT(L"    Button loaded...");
                        VERIFY_IS_FALSE(buttonUnloadedEvent->HasFired());
                        auto parent = xaml_media::VisualTreeHelper::GetParent(button);
                        VERIFY_IS_NOT_NULL(parent);
                        buttonLoadedEvent->Set();
                    });
                    buttonUnloadedRegistration.Attach(button, [&]() {
                        LOG_OUTPUT(L"    Button unloaded...");
                        auto parent = xaml_media::VisualTreeHelper::GetParent(button);
                        VERIFY_IS_NULL(parent);
                        buttonUnloadedEvent->Set();
                    });
                    gridLoadedRegistration.Attach(grid, [&]() {
                        LOG_OUTPUT(L"    Grid loaded...");
                        VERIFY_IS_TRUE(buttonLoadedEvent->HasFired()); //Child should fire Loaded event before parent
                        VERIFY_IS_FALSE(gridUnloadedEvent->HasFired());
                        auto parent = xaml_media::VisualTreeHelper::GetParent(grid);
                        VERIFY_IS_NOT_NULL(parent);
                        gridLoadedEvent->Set();
                    });
                    gridUnloadedRegistration.Attach(grid, [&]() {
                        LOG_OUTPUT(L"    Grid unloaded...");
                        VERIFY_IS_FALSE(buttonUnloadedEvent->HasFired());//Child should fire Unloaded event after parent
                        VERIFY_IS_TRUE(gridLoadedEvent->HasFired());
                        auto parent = xaml_media::VisualTreeHelper::GetParent(grid);
                        VERIFY_IS_NULL(parent);
                        gridUnloadedEvent->Set();
                    });
                });

                LOG_OUTPUT(L"1. Verify loading and loaded event order.");
                buttonLoadingEvent->WaitForDefault();
                VERIFY_IS_FALSE(buttonLoadedEvent->HasFired());
                buttonLoadedEvent->WaitForDefault();
                RunOnUIThread([&]()
                {
                    VERIFY_IS_TRUE(button->IsLoaded);
                });
                TestServices::WindowHelper->WaitForIdle();

                LOG_OUTPUT(L"2. Remove button from tree and verify unloaded event.");
                buttonUnloadedEvent->Reset();

                RunOnUIThread([&]()
                {
                    grid->Children->RemoveAt(0);
                });
                buttonUnloadedEvent->WaitForDefault();
                RunOnUIThread([&]()
                {
                    VERIFY_IS_FALSE(button->IsLoaded);
                });
                TestServices::WindowHelper->WaitForIdle();

                LOG_OUTPUT(L"3. Add and remove button from tree, verify loaded and unloaded event order..");
                buttonLoadedEvent->Reset();
                buttonUnloadedEvent->Reset();

                RunOnUIThread([&]()
                {
                    grid->Children->Append(button);
                    grid->Children->RemoveAt(0);
                });

                // Current behavior: Orphaned Unloaded event firing when element is added and removed before Tick
                buttonUnloadedEvent->WaitForDefault();
                buttonLoadedEvent->WaitForNoThrow(std::chrono::milliseconds(1000));
                VERIFY_IS_FALSE(buttonLoadedEvent->HasFired());

                RunOnUIThread([&]()
                {
                    VERIFY_IS_FALSE(button->IsLoaded);
                });

                TestServices::WindowHelper->WaitForIdle();

                buttonLoadedEvent->Reset();
                buttonUnloadedEvent->Reset();

                RunOnUIThread([&]()
                {
                    grid->Children->Append(button);
                    VERIFY_IS_FALSE(button->IsLoaded);
                });
                buttonLoadedEvent->WaitForDefault();
                TestServices::WindowHelper->WaitForIdle();

                LOG_OUTPUT(L"4. Remove parent Grid from tree and verify unloaded events.");
                gridUnloadedEvent->Reset();
                buttonLoadedEvent->Reset();
                buttonUnloadedEvent->Reset();
                RunOnUIThread([&]()
                {
                    rootPanel->Children->RemoveAt(0);
                });

                gridUnloadedEvent->WaitForDefault();
                buttonUnloadedEvent->WaitForDefault();
                TestServices::WindowHelper->WaitForIdle();

                LOG_OUTPUT(L"5. Add back parent Grid and verify events ordering.");
                gridLoadedEvent->Reset();
                buttonLoadedEvent->Reset();
                buttonUnloadedEvent->Reset();
                gridUnloadedEvent->Reset();
                RunOnUIThread([&]()
                {
                    rootPanel->Children->Append(grid);
                });

                buttonLoadedEvent->WaitForDefault();
                gridLoadedEvent->WaitForDefault();
        }

        void LoadUnloadTests::VerifyEventOrderingForPopup()
        {
            xaml_controls::StackPanel^ rootPanel = nullptr;
            xaml_primitives::Popup^ popup = nullptr;
            xaml_controls::Grid^ grid = nullptr;

            auto popupLoadedEvent = std::make_shared<Event>();
            auto popupUnloadedEvent = std::make_shared<Event>();

            auto popupLoadedRegistration = CreateSafeEventRegistration(xaml_primitives::Popup, Loaded);
            auto popupUnloadedRegistration = CreateSafeEventRegistration(xaml_primitives::Popup, Unloaded);

            RunOnUIThread([&]()
            {
                rootPanel = safe_cast<xaml_controls::StackPanel^> (xaml_markup::XamlReader::Load(
                    L"<StackPanel Width='400' Height='400' VerticalAlignment='Top' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' > "
                    L"</StackPanel>"));

                TestServices::WindowHelper->WindowContent = rootPanel;

                popup = ref new xaml_primitives::Popup();
                grid = ref new xaml_controls::Grid();
                grid->Width = 200;
                grid->Height = 200;
                popup->Child = grid;

                rootPanel->Children->Append(popup);

                popupLoadedRegistration.Attach(popup, [&]() {
                    LOG_OUTPUT(L"    Popup loaded...");
                    VERIFY_IS_FALSE(popupUnloadedEvent->HasFired());
                    popupLoadedEvent->Set();
                });
                popupUnloadedRegistration.Attach(popup, [&]() {
                    LOG_OUTPUT(L"    Popup unloaded...");
                    popupUnloadedEvent->Set();
                });
            });
            TestServices::WindowHelper->WaitForIdle();
            //Popup Loaded event will fire on Tick even if it not in live tree, as soon as at the tick after the event listener is registered
            popupLoadedEvent->WaitForDefault();

            popupLoadedEvent->Reset();
            LOG_OUTPUT(L"1. Verify loaded event does not fire again.");
            RunOnUIThread([&]()
            {
                popup->IsOpen = true;
            });

            popupLoadedEvent->WaitForNoThrow(std::chrono::milliseconds(1000));
            VERIFY_IS_FALSE(popupLoadedEvent->HasFired());

            TestServices::WindowHelper->WaitForIdle();

            LOG_OUTPUT(L"2. Remove popup and verify unloaded event.");
            popupUnloadedEvent->Reset();

            RunOnUIThread([&]()
            {
                rootPanel->Children->RemoveAt(0);
            });

            TestServices::WindowHelper->WaitForIdle();
        }

        void LoadUnloadTests::VerifyEventOrderingForPopupAddAndRemove()
        {
            xaml_controls::StackPanel^ rootPanel = nullptr;
            xaml_primitives::Popup^ popup = nullptr;
            xaml_controls::Grid^ grid = nullptr;

            auto popupLoadedEvent = std::make_shared<Event>();
            auto popupUnloadedEvent = std::make_shared<Event>();

            auto popupLoadedRegistration = CreateSafeEventRegistration(xaml_primitives::Popup, Loaded);
            auto popupUnloadedRegistration = CreateSafeEventRegistration(xaml_primitives::Popup, Unloaded);

            RunOnUIThread([&]()
            {
                rootPanel = safe_cast<xaml_controls::StackPanel^> (xaml_markup::XamlReader::Load(
                    L"<StackPanel Width='400' Height='400' VerticalAlignment='Top' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' > "
                    L"</StackPanel>"));

                TestServices::WindowHelper->WindowContent = rootPanel;

                popup = ref new xaml_primitives::Popup();
                grid = ref new xaml_controls::Grid();
                grid->Width = 200;
                grid->Height = 200;
                popup->Child = grid;
            });
            TestServices::WindowHelper->WaitForIdle();

            LOG_OUTPUT(L"Add and remove popup from tree, verify loaded and unloaded event order..");

            RunOnUIThread([&]()
            {
                popupLoadedRegistration.Attach(popup, [&]() {
                    LOG_OUTPUT(L"    Popup loaded...");
                    VERIFY_IS_TRUE(popupUnloadedEvent->HasFired());
                    popupLoadedEvent->Set();
                });
                popupUnloadedRegistration.Attach(popup, [&]() {
                    LOG_OUTPUT(L"    Popup unloaded...");
                    popupUnloadedEvent->Set();
                });
                rootPanel->Children->Append(popup);
                rootPanel->Children->RemoveAt(0);
            });

            // Current behavior:Unloaded event firing first before Loaded event is fired on Popup
            popupUnloadedEvent->WaitForDefault();
            popupLoadedEvent->WaitForDefault();
        }

#if WI_IS_FEATURE_PRESENT(Feature_ExperimentalApi)
        namespace
        {
            class LifecycleEventRecorder
            {
            public:
                void Attach(
                    xaml::FrameworkElement^ element,
                    std::function<void()> loaded,
                    std::function<void()> unloaded)
                {
                    m_loadedRegistration.Attach(element, [this, loaded]()
                    {
                        events += L'L';
                        loaded();
                    });
                    m_unloadedRegistration.Attach(element, [this, unloaded]()
                    {
                        events += L'U';
                        unloaded();
                    });
                }

                void Verify(const wchar_t* expected) const
                {
                    VERIFY_ARE_EQUAL(expected, events.c_str());
                }

                std::wstring events;

            private:
                SafeEventRegistrationType(xaml::FrameworkElement, Loaded) m_loadedRegistration =
                    CreateSafeEventRegistration(xaml::FrameworkElement, Loaded);
                SafeEventRegistrationType(xaml::FrameworkElement, Unloaded) m_unloadedRegistration =
                    CreateSafeEventRegistration(xaml::FrameworkElement, Unloaded);
            };

            xaml_controls::Grid^ CreateLifecycleTestRoot()
            {
                xaml_controls::Grid^ root = nullptr;
                RunOnUIThread([&]()
                {
                    root = ref new xaml_controls::Grid();
                    root->Width = 400;
                    root->Height = 400;
                    TestServices::WindowHelper->WindowContent = root;
                });
                TestServices::WindowHelper->WaitForIdle();
                return root;
            }

            void VerifyOnNextRendering(
                const std::function<void()>& action,
                const std::function<void()>& verify)
            {
                auto renderingEvent = std::make_shared<Event>();
                ::Windows::Foundation::EventRegistrationToken renderingToken = {};
                TestCleanupWrapper cleanup([&]()
                {
                    RunOnUIThread([&]()
                    {
                        if (renderingToken.Value != 0)
                        {
                            xaml_media::CompositionTarget::Rendering::remove(renderingToken);
                        }
                    });
                });

                RunOnUIThread([&]()
                {
                    renderingToken = xaml_media::CompositionTarget::Rendering::add(
                        ref new ::Windows::Foundation::EventHandler<Platform::Object^>(
                            [&](Platform::Object^, Platform::Object^)
                    {
                        xaml_media::CompositionTarget::Rendering::remove(renderingToken);
                        renderingToken = {};
                        verify();
                        renderingEvent->Set();
                    }));
                    action();
                });
                renderingEvent->WaitForDefault();
            }

            struct LifecycleLifetimeState
            {
                Platform::WeakReference element;
                std::wstring events;
            };

            void AttachLifetimeHandlers(
                xaml_controls::Border^ child,
                const std::shared_ptr<LifecycleLifetimeState>& state)
            {
                state->element = Platform::WeakReference(child);

                // Do not use SafeEventRegistration: it would keep the sender alive itself.
                child->Loaded += ref new xaml::RoutedEventHandler(
                    [state](Platform::Object^ sender, xaml::RoutedEventArgs^)
                {
                    // Loaded handler
                    auto element = state->element.Resolve<xaml_controls::Border>();
                    VERIFY_IS_NOT_NULL(element);
                    VERIFY_ARE_EQUAL(element, safe_cast<xaml_controls::Border^>(sender));
                    VERIFY_IS_FALSE(element->IsLoaded);
                    state->events += L'L';
                });
                child->Unloaded += ref new xaml::RoutedEventHandler(
                    [state](Platform::Object^ sender, xaml::RoutedEventArgs^)
                {
                    // Unloaded handler
                    auto element = state->element.Resolve<xaml_controls::Border>();
                    VERIFY_IS_NOT_NULL(element);
                    VERIFY_ARE_EQUAL(element, safe_cast<xaml_controls::Border^>(sender));
                    VERIFY_IS_FALSE(element->IsLoaded);
                    state->events += L'U';
                });
            }
        }

        private ref class LifecycleTemplateControl sealed : public xaml_controls::Control
        {
        internal:
            xaml::FrameworkElement^ TemplateChild;
            bool IsTemplateApplied = false;

        protected:
            virtual void OnApplyTemplate() override
            {
                Control::OnApplyTemplate();
                auto border = safe_cast<xaml_controls::Border^>(GetTemplateChild(L"TemplateRoot"));
                border->Child = TemplateChild;
                IsTemplateApplied = true;
            }
        };

        void LoadUnloadTests::VerifyDeferredLoadedUnloadedAreDeferred()
        {
            TestCleanupWrapper cleanup;
            auto root = CreateLifecycleTestRoot();
            xaml_controls::Border^ child = nullptr;
            LifecycleEventRecorder recorder;

            VerifyOnNextRendering([&]()
            {
                // action
                child = ref new xaml_controls::Border();
                child->Width = 80;
                child->Height = 60;
                VERIFY_IS_FALSE(child->IsLoaded);
                recorder.Attach(child, [&]()
                {
                    // Loaded handler
                    VERIFY_IS_TRUE(child->IsLoaded);
                    VERIFY_ARE_EQUAL(80.0, child->ActualWidth);
                    VERIFY_ARE_EQUAL(60.0, child->ActualHeight);
                }, [&]()
                {
                    // Unloaded handler
                    VERIFY_IS_FALSE(child->IsLoaded);
                });
                root->Children->Append(child);
                VERIFY_IS_TRUE(child->IsLoaded);
                recorder.Verify(L"");
            }, [&]()
            {
                // verify
                recorder.Verify(L"L");
                VERIFY_IS_TRUE(child->IsLoaded);
            });

            VerifyOnNextRendering([&]()
            {
                // action
                recorder.events.clear();
                root->Children->Clear();
                recorder.Verify(L"");
                VERIFY_IS_FALSE(child->IsLoaded);
            }, [&]()
            {
                // verify
                recorder.Verify(L"U");
                VERIFY_IS_FALSE(child->IsLoaded);
            });
        }

        void LoadUnloadTests::VerifyDeferredLoadedUnloadedSubscriptionsAfterTransition()
        {
            TestCleanupWrapper cleanup;
            auto root = CreateLifecycleTestRoot();
            xaml_controls::Border^ child = nullptr;
            xaml_controls::Border^ initiallyUnsubscribedChild = nullptr;
            LifecycleEventRecorder existingRecorder;
            LifecycleEventRecorder lateRecorder;
            LifecycleEventRecorder initiallyUnsubscribedRecorder;
            LifecycleEventRecorder removedRecorder;
            auto lateLoadedRegistration = CreateSafeEventRegistration(xaml_controls::Border, Loaded);
            auto lateUnloadedRegistration = CreateSafeEventRegistration(xaml_controls::Border, Unloaded);
            auto initiallyUnsubscribedLoadedRegistration = CreateSafeEventRegistration(xaml_controls::Border, Loaded);
            auto initiallyUnsubscribedUnloadedRegistration = CreateSafeEventRegistration(xaml_controls::Border, Unloaded);
            auto removedLoadedRegistration = CreateSafeEventRegistration(xaml_controls::Border, Loaded);
            auto removedUnloadedRegistration = CreateSafeEventRegistration(xaml_controls::Border, Unloaded);

            VerifyOnNextRendering([&]()
            {
                child = ref new xaml_controls::Border();
                existingRecorder.Attach(child,
                    [&]() { VERIFY_IS_TRUE(child->IsLoaded); },
                    [&]() { VERIFY_IS_FALSE(child->IsLoaded); });
                removedLoadedRegistration.Attach(child, [&]() { removedRecorder.events += L'L'; });
                removedUnloadedRegistration.Attach(child, [&]() { removedRecorder.events += L'U'; });
                root->Children->Append(child);
                removedLoadedRegistration.Detach();
                initiallyUnsubscribedChild = ref new xaml_controls::Border();
                root->Children->Append(initiallyUnsubscribedChild);
                VERIFY_IS_TRUE(child->IsLoaded);
                lateLoadedRegistration.Attach(child, [&]() { lateRecorder.events += L'L'; });
                initiallyUnsubscribedLoadedRegistration.Attach(initiallyUnsubscribedChild,
                    [&]() { initiallyUnsubscribedRecorder.events += L'L'; });
                existingRecorder.Verify(L"");
                lateRecorder.Verify(L"");
                initiallyUnsubscribedRecorder.Verify(L"");
            }, [&]()
            {
                existingRecorder.Verify(L"L");
                lateRecorder.Verify(L"L");
                initiallyUnsubscribedRecorder.Verify(L"L");
                removedRecorder.Verify(L"");
            });

            VerifyOnNextRendering([&]()
            {
                root->Children->Clear();
                VERIFY_IS_FALSE(child->IsLoaded);
                removedUnloadedRegistration.Detach();
                lateUnloadedRegistration.Attach(child, [&]() { lateRecorder.events += L'U'; });
                initiallyUnsubscribedUnloadedRegistration.Attach(initiallyUnsubscribedChild,
                    [&]() { initiallyUnsubscribedRecorder.events += L'U'; });
                existingRecorder.Verify(L"L");
                lateRecorder.Verify(L"L");
                initiallyUnsubscribedRecorder.Verify(L"L");
            }, [&]()
            {
                existingRecorder.Verify(L"LU");
                lateRecorder.Verify(L"LU");
                initiallyUnsubscribedRecorder.Verify(L"LU");
                removedRecorder.Verify(L"");
            });

            VerifyOnNextRendering([&]()
            {
                root->Children->Append(child);
                root->Children->Append(initiallyUnsubscribedChild);
                existingRecorder.Verify(L"LU");
                lateRecorder.Verify(L"LU");
                initiallyUnsubscribedRecorder.Verify(L"LU");
            }, [&]()
            {
                existingRecorder.Verify(L"LUL");
                lateRecorder.Verify(L"LUL");
                initiallyUnsubscribedRecorder.Verify(L"LUL");
                removedRecorder.Verify(L"");
            });

            VerifyOnNextRendering([&]()
            {
                root->Children->Clear();
                existingRecorder.Verify(L"LUL");
                lateRecorder.Verify(L"LUL");
                initiallyUnsubscribedRecorder.Verify(L"LUL");
            }, [&]()
            {
                existingRecorder.Verify(L"LULU");
                lateRecorder.Verify(L"LULU");
                initiallyUnsubscribedRecorder.Verify(L"LULU");
                removedRecorder.Verify(L"");
            });
        }

        void LoadUnloadTests::VerifyDeferredLoadedSubscriptionAfterAttachAndDetach()
        {
            TestCleanupWrapper cleanup;
            auto root = CreateLifecycleTestRoot();
            xaml_controls::Border^ child = nullptr;
            LifecycleEventRecorder recorder;

            VerifyOnNextRendering([&]()
            {
                // action
                child = ref new xaml_controls::Border();
                root->Children->Append(child);
                recorder.Attach(child, [&]()
                {
                    // Loaded handler
                    VERIFY_IS_FALSE(child->IsLoaded);
                }, [&]()
                {
                    // Unloaded handler
                    VERIFY_IS_FALSE(child->IsLoaded);
                });
                root->Children->Clear();
                recorder.Verify(L"");
            }, [&]()
            {
                // verify
                recorder.Verify(L"LU");
            });
        }

        void LoadUnloadTests::VerifyDeferredLoadedSubscriptionAfterDeliveryDoesNotReplay()
        {
            TestCleanupWrapper cleanup;
            auto root = CreateLifecycleTestRoot();
            xaml_controls::Border^ child = nullptr;
            LifecycleEventRecorder recorder;

            RunOnUIThread([&]()
            {
                child = ref new xaml_controls::Border();
                root->Children->Append(child);
            });
            TestServices::WindowHelper->WaitForIdle();

            VerifyOnNextRendering([&]()
            {
                // action
                VERIFY_IS_TRUE(child->IsLoaded);
                recorder.Attach(child, [&]()
                {
                    // Loaded handler
                }, [&]()
                {
                    // Unloaded handler
                });
                recorder.Verify(L"");
            }, [&]()
            {
                // verify
                recorder.Verify(L"");
            });
            TestServices::WindowHelper->WaitForIdle();
            recorder.Verify(L"");

            VerifyOnNextRendering([&]()
            {
                // action
                root->Children->Clear();
            }, [&]()
            {
                // verify
                recorder.Verify(L"U");
            });

            VerifyOnNextRendering([&]()
            {
                // action
                root->Children->Append(child);
            }, [&]()
            {
                // verify
                recorder.Verify(L"UL");
            });
        }

        void LoadUnloadTests::VerifyDeferredLoadedUnloadedForSameFrameAttachAndDetach()
        {
            TestCleanupWrapper cleanup;
            auto root = CreateLifecycleTestRoot();
            xaml_controls::Border^ child = nullptr;
            LifecycleEventRecorder recorder;

            VerifyOnNextRendering([&]()
            {
                // action
                child = ref new xaml_controls::Border();
                recorder.Attach(child, [&]()
                {
                    // Loaded handler
                    VERIFY_IS_FALSE(child->IsLoaded);
                }, [&]()
                {
                    // Unloaded handler
                    VERIFY_IS_FALSE(child->IsLoaded);
                });
                root->Children->Append(child);
                root->Children->Clear();
                recorder.Verify(L"");
                VERIFY_IS_FALSE(child->IsLoaded);
            }, [&]()
            {
                // verify
                recorder.Verify(L"LU");
            });
        }

        void LoadUnloadTests::VerifyDeferredLoadedUnloadedForReparenting()
        {
            TestCleanupWrapper cleanup;
            auto root = CreateLifecycleTestRoot();
            xaml_controls::Grid^ firstParent = nullptr;
            xaml_controls::Grid^ secondParent = nullptr;
            xaml_controls::Grid^ currentParent = nullptr;
            xaml_controls::Border^ child = nullptr;
            LifecycleEventRecorder recorder;

            VerifyOnNextRendering([&]()
            {
                // action
                firstParent = ref new xaml_controls::Grid();
                secondParent = ref new xaml_controls::Grid();
                root->Children->Append(firstParent);
                root->Children->Append(secondParent);
                currentParent = firstParent;
                child = ref new xaml_controls::Border();
                recorder.Attach(child, [&]()
                {
                    // Loaded handler
                    VERIFY_IS_TRUE(child->IsLoaded);
                }, [&]()
                {
                    // Unloaded handler
                    // This historical departure is delivered after the element has reentered.
                    VERIFY_IS_TRUE(child->IsLoaded);
                });
                currentParent->Children->Append(child);
                recorder.Verify(L"");
            }, [&]()
            {
                // verify
                recorder.Verify(L"L");
            });

            for (int reparentCount : { 1, 3 })
            {
                std::wstring expected;
                VerifyOnNextRendering([&]()
                {
                    // action
                    recorder.events.clear();
                    for (int i = 0; i < reparentCount; ++i)
                    {
                        auto newParent = currentParent == firstParent ? secondParent : firstParent;
                        currentParent->Children->Clear();
                        newParent->Children->Append(child);
                        currentParent = newParent;
                        expected += L"UL";
                    }
                    recorder.Verify(L"");
                }, [&]()
                {
                    // verify
                    recorder.Verify(expected.c_str());
                    VERIFY_ARE_EQUAL(currentParent, child->Parent);
                    VERIFY_IS_TRUE(child->IsLoaded);
                });
            }
        }

        void LoadUnloadTests::VerifyDeferredLoadedUnloadedFromHandlers()
        {
            TestCleanupWrapper cleanup;
            auto root = CreateLifecycleTestRoot();
            xaml_controls::Border^ child = nullptr;
            int loadedCount = 0;
            int unloadedCount = 0;
            LifecycleEventRecorder recorder;

            VerifyOnNextRendering([&]()
            {
                // action
                child = ref new xaml_controls::Border();
                recorder.Attach(child, [&]()
                {
                    // Loaded handler
                    ++loadedCount;
                    VERIFY_IS_TRUE(child->IsLoaded);
                    if (loadedCount == 1)
                    {
                        root->Children->Clear();
                        recorder.Verify(L"L");
                        VERIFY_IS_FALSE(child->IsLoaded);
                    }
                }, [&]()
                {
                    // Unloaded handler
                    ++unloadedCount;
                    VERIFY_IS_FALSE(child->IsLoaded);
                    root->Children->Append(child);
                    recorder.Verify(L"LU");
                });
                root->Children->Append(child);
                recorder.Verify(L"");
            }, [&]()
            {
                // verify
                recorder.Verify(L"LUL");
                VERIFY_ARE_EQUAL(2, loadedCount);
                VERIFY_ARE_EQUAL(1, unloadedCount);
                VERIFY_IS_TRUE(child->IsLoaded);
            });
        }

        void LoadUnloadTests::VerifyDeferredLoadedUnloadedForCollapsedElement()
        {
            TestCleanupWrapper cleanup;
            auto root = CreateLifecycleTestRoot();
            xaml_controls::Border^ child = nullptr;
            LifecycleEventRecorder recorder;

            VerifyOnNextRendering([&]()
            {
                // action
                child = ref new xaml_controls::Border();
                child->Visibility = xaml::Visibility::Collapsed;
                recorder.Attach(child, [&]()
                {
                    // Loaded handler
                    VERIFY_IS_TRUE(child->IsLoaded);
                    VERIFY_ARE_EQUAL(0.0, child->ActualWidth);
                    VERIFY_ARE_EQUAL(0.0, child->ActualHeight);
                }, [&]()
                {
                    // Unloaded handler
                    VERIFY_IS_FALSE(child->IsLoaded);
                });
                root->Children->Append(child);
                recorder.Verify(L"");
            }, [&]()
            {
                // verify
                recorder.Verify(L"L");
            });

            VerifyOnNextRendering([&]()
            {
                // action
                root->Children->Clear();
                recorder.Verify(L"L");
            }, [&]()
            {
                // verify
                recorder.Verify(L"LU");
            });
        }

        void LoadUnloadTests::VerifyDeferredUnloadedRequestsFrameWhenIdle()
        {
            TestCleanupWrapper cleanup;
            auto root = CreateLifecycleTestRoot();
            xaml_controls::Border^ child = nullptr;
            auto unloadedEvent = std::make_shared<Event>();
            LifecycleEventRecorder recorder;

            RunOnUIThread([&]()
            {
                child = ref new xaml_controls::Border();
                child->Visibility = xaml::Visibility::Collapsed;
                recorder.Attach(child, [&]()
                {
                    // Loaded handler
                }, [&]()
                {
                    // Unloaded handler
                    VERIFY_IS_FALSE(child->IsLoaded);
                    unloadedEvent->Set();
                });
                root->Children->Append(child);
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                recorder.Verify(L"L");
                root->Children->Clear();
                recorder.Verify(L"L");
            });

            // Do not request a tick through Rendering, UpdateLayout, or WaitForIdle.
            unloadedEvent->WaitForDefault();
            RunOnUIThread([&]()
            {
                recorder.Verify(L"LU");
            });
        }

        void LoadUnloadTests::VerifyDeferredLoadedUnloadedForSubtree()
        {
            TestCleanupWrapper cleanup;
            auto root = CreateLifecycleTestRoot();
            xaml_controls::Grid^ firstParent = nullptr;
            xaml_controls::Grid^ secondParent = nullptr;
            xaml_controls::Border^ subtree = nullptr;
            xaml_controls::Border^ leaf = nullptr;
            LifecycleEventRecorder subtreeRecorder;
            LifecycleEventRecorder leafRecorder;

            VerifyOnNextRendering([&]()
            {
                // action
                firstParent = ref new xaml_controls::Grid();
                secondParent = ref new xaml_controls::Grid();
                root->Children->Append(firstParent);
                root->Children->Append(secondParent);
                subtree = ref new xaml_controls::Border();
                leaf = ref new xaml_controls::Border();
                subtree->Child = leaf;
                subtreeRecorder.Attach(subtree, [&]()
                {
                    // Loaded handler
                }, [&]()
                {
                    // Unloaded handler
                });
                leafRecorder.Attach(leaf, [&]()
                {
                    // Loaded handler
                }, [&]()
                {
                    // Unloaded handler
                });
                firstParent->Children->Append(subtree);
                subtreeRecorder.Verify(L"");
                leafRecorder.Verify(L"");
            }, [&]()
            {
                // verify
                subtreeRecorder.Verify(L"L");
                leafRecorder.Verify(L"L");
            });

            VerifyOnNextRendering([&]()
            {
                // action
                subtreeRecorder.events.clear();
                leafRecorder.events.clear();
                firstParent->Children->Clear();
                secondParent->Children->Append(subtree);
                subtreeRecorder.Verify(L"");
                leafRecorder.Verify(L"");
            }, [&]()
            {
                // verify
                subtreeRecorder.Verify(L"UL");
                leafRecorder.Verify(L"UL");
                VERIFY_IS_TRUE(subtree->IsLoaded);
                VERIFY_IS_TRUE(leaf->IsLoaded);
            });
        }

        void LoadUnloadTests::VerifyDeferredLoadedFromLayoutAfterDispatch()
        {
            TestCleanupWrapper cleanup;
            auto root = CreateLifecycleTestRoot();
            xaml_controls::Border^ trigger = nullptr;
            xaml_controls::Border^ child = nullptr;
            LifecycleTemplateControl^ control = nullptr;
            LifecycleEventRecorder triggerRecorder;
            LifecycleEventRecorder childRecorder;

            VerifyOnNextRendering([&]()
            {
                // action
                trigger = ref new xaml_controls::Border();
                child = ref new xaml_controls::Border();
                child->Width = 30;
                child->Height = 20;
                control = ref new LifecycleTemplateControl();
                control->TemplateChild = child;
                control->Template = safe_cast<xaml_controls::ControlTemplate^>(xaml_markup::XamlReader::Load(
                    L"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' "
                    L"TargetType='Control'><Border x:Name='TemplateRoot' "
                    L"xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' /></ControlTemplate>"));
                childRecorder.Attach(child, [&]()
                {
                    // Loaded handler
                    VERIFY_IS_TRUE(control->IsTemplateApplied);
                    VERIFY_IS_TRUE(child->IsLoaded);
                    VERIFY_ARE_EQUAL(30.0, child->ActualWidth);
                    VERIFY_ARE_EQUAL(20.0, child->ActualHeight);
                }, [&]()
                {
                    // Unloaded handler
                });
                triggerRecorder.Attach(trigger, [&]()
                {
                    // Loaded handler
                    root->Children->Append(control);
                    VERIFY_IS_FALSE(control->IsTemplateApplied);
                    childRecorder.Verify(L"");
                }, [&]()
                {
                    // Unloaded handler
                });
                root->Children->Append(trigger);
                triggerRecorder.Verify(L"");
                childRecorder.Verify(L"");
            }, [&]()
            {
                // verify
                triggerRecorder.Verify(L"L");
                childRecorder.Verify(L"");
                VERIFY_IS_TRUE(control->IsTemplateApplied);
            });

            VerifyOnNextRendering([]() {}, [&]()
            {
                childRecorder.Verify(L"L");
            });
        }

        void LoadUnloadTests::VerifyDeferredUnloadedAfterPopupTransitionCanReopen()
        {
            RuntimeEnabledFeatureOverride enableAnimations(
                RuntimeFeatureBehavior::RuntimeEnabledFeature::EnableGlobalAnimations, true);
            TestCleanupWrapper cleanup;
            auto root = CreateLifecycleTestRoot();
            xaml_primitives::Popup^ popup = nullptr;
            xaml_controls::Border^ child = nullptr;
            std::vector<xaml_animation::Storyboard^> exitStoryboards;
            auto reopenedEvent = std::make_shared<Event>();
            bool reopened = false;
            TestCleanupWrapper closePopup([&]()
            {
                RunOnUIThread([&]()
                {
                    if (popup != nullptr)
                    {
                        popup->IsOpen = false;
                    }
                });
            });
            LifecycleEventRecorder recorder;
            auto storyboardMonitor = ref new StoryboardMonitorWrapper();
            auto detachMonitor = wil::scope_exit([&]()
            {
                RunOnUIThread([&]()
                {
                    storyboardMonitor->DetachStartedHandler();
                });
            });

            VerifyOnNextRendering([&]()
            {
                // action
                popup = ref new xaml_primitives::Popup();
                child = ref new xaml_controls::Border();
                child->Width = 80;
                child->Height = 60;
                child->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
                popup->Child = child;
                popup->ChildTransitions = ref new xaml_animation::TransitionCollection();
                popup->ChildTransitions->Append(ref new xaml_animation::PopupThemeTransition());
                root->Children->Append(popup);
                recorder.Attach(child, [&]()
                {
                    // Loaded handler
                    VERIFY_IS_TRUE(child->IsLoaded);
                    if (reopened)
                    {
                        reopenedEvent->Set();
                    }
                }, [&]()
                {
                    // Unloaded handler
                    VERIFY_IS_FALSE(popup->IsOpen);
                    VERIFY_IS_FALSE(child->IsLoaded);
                    VERIFY_IS_FALSE(exitStoryboards.empty());
                    for (auto storyboard : exitStoryboards)
                    {
                        const auto clockState = storyboard->GetCurrentState();
                        VERIFY_IS_TRUE(
                            clockState == xaml_animation::ClockState::Filling ||
                            clockState == xaml_animation::ClockState::Stopped);
                    }
                    VERIFY_IS_FALSE(reopened);
                    reopened = true;
                    popup->IsOpen = true;
                    recorder.Verify(L"LU");
                });
                popup->IsOpen = true;
                recorder.Verify(L"");
            }, [&]()
            {
                // verify
                recorder.Verify(L"L");
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                storyboardMonitor->AttachStartedHandler(
                    [&](xaml_animation::Storyboard^ storyboard, xaml::UIElement^ target)
                {
                    if (target == child)
                    {
                        exitStoryboards.push_back(storyboard);
                    }
                });
                popup->IsOpen = false;
                recorder.Verify(L"L");
            });
            reopenedEvent->WaitForDefault();
            RunOnUIThread([&]()
            {
                recorder.Verify(L"LUL");
                VERIFY_IS_TRUE(popup->IsOpen);
                VERIFY_IS_TRUE(child->IsLoaded);
            });
        }
        void LoadUnloadTests::VerifyDeferredLoadedUnloadedRetainSenderUntilDelivery()
        {
            TestCleanupWrapper cleanup;
            auto root = CreateLifecycleTestRoot();
            auto state = std::make_shared<LifecycleLifetimeState>();

            VerifyOnNextRendering([&]()
            {
                // action
                auto child = ref new xaml_controls::Border();
                AttachLifetimeHandlers(child, state);
                root->Children->Append(child);
                root->Children->Clear();
                child = nullptr;

                VERIFY_ARE_EQUAL(L"", state->events.c_str());
                VERIFY_IS_NOT_NULL(state->element.Resolve<xaml_controls::Border>());
            }, [&]()
            {
                // verify
                VERIFY_ARE_EQUAL(L"LU", state->events.c_str());
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                VERIFY_IS_NULL(state->element.Resolve<xaml_controls::Border>());
            });
        }

        void LoadUnloadTests::VerifyDeferredUnloadedRetainsSenderUntilDelivery()
        {
            TestCleanupWrapper cleanup;
            auto root = CreateLifecycleTestRoot();
            auto state = std::make_shared<LifecycleLifetimeState>();

            RunOnUIThread([&]()
            {
                root->Children->Append(ref new xaml_controls::Border());
            });
            TestServices::WindowHelper->WaitForIdle();

            VerifyOnNextRendering([&]()
            {
                // action
                auto child = safe_cast<xaml_controls::Border^>(root->Children->GetAt(0));
                AttachLifetimeHandlers(child, state);
                root->Children->Clear();
                child = nullptr;

                VERIFY_ARE_EQUAL(L"", state->events.c_str());
                VERIFY_IS_NOT_NULL(state->element.Resolve<xaml_controls::Border>());
            }, [&]()
            {
                // verify
                VERIFY_ARE_EQUAL(L"U", state->events.c_str());
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                VERIFY_IS_NULL(state->element.Resolve<xaml_controls::Border>());
            });
        }

        void LoadUnloadTests::VerifyDeferredLoadedUnloadedReferencesReleasedOnShutdown()
        {
            auto root = CreateLifecycleTestRoot();
            auto state = std::make_shared<LifecycleLifetimeState>();
            RunOnUIThread([&]()
            {
                auto child = ref new xaml_controls::Border();
                AttachLifetimeHandlers(child, state);
                root->Children->Append(child);
                root->Children->Clear();
                child = nullptr;

                VERIFY_ARE_EQUAL(L"", state->events.c_str());
                VERIFY_IS_NOT_NULL(state->element.Resolve<xaml_controls::Border>());
                root = nullptr;
            });

            // Shutdown may drain notifications while tearing down the host, or discard them.
            TestServices::WindowHelper->ShutdownXaml();
            RunOnUIThread([&]()
            {
                VERIFY_IS_NULL(state->element.Resolve<xaml_controls::Border>());
                VERIFY_IS_TRUE(state->events.empty() || state->events == L"L" || state->events == L"LU");
            });
        }
#endif

        ref class MyPropValue sealed
        {
        public:
            MyPropValue(DependencyObject^ obj)
            {
                m_weakRef = obj;
            }

            virtual ~MyPropValue()
            {
                LOG_OUTPUT(L"~MyPropValue()");
                DependencyObject^ resolved = m_weakRef.Resolve<DependencyObject>();
                LOG_OUTPUT(L"Weak ref resolved to: %p", reinterpret_cast<IUnknown*>(resolved));
                LOG_OUTPUT(L"~MyPropValue() completed.");
            }

        private:
            Platform::WeakReference m_weakRef;
        };

        void LoadUnloadTests::ReproWeakRefCrash()
        {
            {
                xaml_controls::StackPanel^ rootPanel;
                xaml_controls::ItemContainer^ itemContainer;

                DependencyProperty^ myCustomAttachedProperty;

                RunOnUIThread([&]()
                {
                    myCustomAttachedProperty =
                        DependencyProperty::RegisterAttached(
                        L"MyCustomAttachedProperty",
                        Object::typeid,
                        Object::typeid,
                        nullptr);

                    itemContainer = ref new xaml_controls::ItemContainer();

                    itemContainer->SetValue(myCustomAttachedProperty, ref new MyPropValue(itemContainer));

                    rootPanel = safe_cast<xaml_controls::StackPanel^> (xaml_markup::XamlReader::Load(
                        L"<StackPanel Width='400' Height='400' VerticalAlignment='Top' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' > "
                        L"</StackPanel>"));

                    rootPanel->Children->Append(itemContainer);

                    TestServices::WindowHelper->WindowContent = rootPanel;


                });
                TestServices::WindowHelper->WaitForIdle();

                LOG_OUTPUT(L"Test body complete.  The validation is that we don't crash during shutdown.");
            }

            // We do ShutdownXaml directly here so that if we crash during shutdown the test will be counted as a fail.
            LOG_OUTPUT(L"Shutting down xaml...");
            TestServices::WindowHelper->ShutdownXaml();
            LOG_OUTPUT(L"Shutdown complete.");
        }

        void LoadUnloadTests::DependencyObjectCollectionValueLeavesTreeWithOwner()
        {
            TestCleanupWrapper cleanup;

            xaml_controls::StackPanel^ rootPanel = nullptr;
            xaml_controls::Button^ button = nullptr;
            xaml::DependencyObjectCollection^ describedBy = nullptr;
            auto loadedEvent = std::make_shared<Event>();
            auto unloadedEvent = std::make_shared<Event>();
            auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::Button, Loaded);
            auto unloadedRegistration = CreateSafeEventRegistration(xaml_controls::Button, Unloaded);

            RunOnUIThread([&]()
            {
                rootPanel = ref new xaml_controls::StackPanel();
                button = ref new xaml_controls::Button();
                button->Content = L"Described";
                describedBy = ref new xaml::DependencyObjectCollection();
                describedBy->Append(ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red));
                button->SetValue(xaml_automation::AutomationProperties::DescribedByProperty, describedBy);
                loadedRegistration.Attach(button, [loadedEvent]() { loadedEvent->Set(); });
                unloadedRegistration.Attach(button, [unloadedEvent]() { unloadedEvent->Set(); });
                rootPanel->Children->Append(button);
                TestServices::WindowHelper->WindowContent = rootPanel;
            });
            loadedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();

            LOG_OUTPUT(L"Removing the button takes its DescribedBy collection out of the live tree.");
            RunOnUIThread([&]()
            {
                rootPanel->Children->Clear();
            });
            unloadedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();

            bool sameCollection = false;
            unsigned int itemCount = 0;
            bool sameAfterReload = false;
            RunOnUIThread([&]()
            {
                sameCollection = Helpers::AreSameObject(xaml_automation::AutomationProperties::GetDescribedBy(button), describedBy);
                itemCount = describedBy->Size;
                loadedEvent->Reset();
                rootPanel->Children->Append(button);
            });
            loadedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                sameAfterReload = Helpers::AreSameObject(xaml_automation::AutomationProperties::GetDescribedBy(button), describedBy);
                loadedRegistration.Detach();
                unloadedRegistration.Detach();
                TestServices::WindowHelper->WindowContent = nullptr;
                describedBy = nullptr;
                button = nullptr;
                rootPanel = nullptr;
            });

            VERIFY_IS_TRUE(sameCollection);
            VERIFY_ARE_EQUAL(1u, itemCount);
            VERIFY_IS_TRUE(sameAfterReload);
        }

} } } } } }
