// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "TryStartConnectedAnimationOperationCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <GuardedUIThreadHelpers.h>
#include <atomic>
#include <collection.h>
#include <list>
#include <memory>
#include <thread>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Media::Animation;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ListViewBaseConnectedAnimations {

    // A list item. Items are compared by identity.
    ref class TryStartOperationTestItem sealed
    {
    public:
        TryStartOperationTestItem() {}
    };

    namespace
    {
        using Common::Guarded::RunOnUIThread;
        using Common::Guarded::WaitForConditionOnUIThread;

        const int c_itemCount = 100;
        const unsigned int c_realizedItem = 1;
        const unsigned int c_unrealizedItem = 90;

        // Shared with the Completed handlers, which may run after the test body has moved on.
        struct CompletionState
        {
            std::atomic<int> count{ 0 };
            std::atomic<int> status{ -1 };
            Event called;
        };

        struct Scene
        {
            Platform::Collections::Vector<Platform::Object^>^ items = nullptr;
            ListView^ listview = nullptr;
            Border^ source = nullptr;
            Border^ destination = nullptr;
            xaml_animation::ConnectedAnimationService^ service = nullptr;
            std::vector<xaml_animation::ConnectedAnimation^> animations;
            std::vector<wf::IAsyncOperation<bool>^> operations;
            // Whether each animation (same index) raised Completed.
            std::vector<std::shared_ptr<std::atomic<bool>>> animationsCompleted;
            // The element names as StartOperation passed them. A list, because they must not move.
            std::list<Platform::StringReference> elementNames;
        };

        void Load(Scene& scene)
        {
            const auto& wh = TestServices::WindowHelper;
            wh->SetWindowSizeOverrideWithScale(wf::Size(800, 600), 1.0f);
            RunOnUIThread([&]()
            {
                scene.items = ref new Platform::Collections::Vector<Platform::Object^>();
                for (int i = 0; i < c_itemCount; ++i)
                {
                    scene.items->Append(ref new TryStartOperationTestItem());
                }
                auto root = safe_cast<StackPanel^>(xaml_markup::XamlReader::Load(
                    L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                    L"  <Border x:Name='source' Width='50' Height='50' Background='Red'/>"
                    L"  <Border x:Name='destination' Width='60' Height='60' Background='Blue'/>"
                    L"  <ListView x:Name='list' Height='200' Width='300'>"
                    L"    <ListView.ItemTemplate><DataTemplate><Grid Width='200' Height='40'><TextBlock x:Name='SourceText' Text='Item'/></Grid></DataTemplate></ListView.ItemTemplate>"
                    L"  </ListView>"
                    L"</StackPanel>"));
                scene.listview = safe_cast<ListView^>(root->FindName(L"list"));
                scene.source = safe_cast<Border^>(root->FindName(L"source"));
                scene.destination = safe_cast<Border^>(root->FindName(L"destination"));
                scene.listview->ItemsSource = scene.items;
                wh->WindowContent = root;
                scene.service = xaml_animation::ConnectedAnimationService::GetForCurrentView();
            });
            wh->WaitForIdle();
            VERIFY_IS_NOT_NULL(scene.service);
        }

        void Release(Scene& scene)
        {
            try
            {
                RunOnUIThread([&]()
                {
                    // A failed check skips FinishAnimations: cancel the operations still waiting for their element, which
                    // hold on to the list, and the animations still prepared or running before releasing them.
                    for (auto operation : scene.operations)
                    {
                        try
                        {
                            if (operation->Status == wf::AsyncStatus::Started)
                            {
                                operation->Cancel();
                            }
                        }
                        catch (...)
                        {
                            LOG_OUTPUT(L"Canceling an operation failed.");
                        }
                    }
                    for (auto animation : scene.animations)
                    {
                        try
                        {
                            animation->Cancel();
                        }
                        catch (...)
                        {
                            LOG_OUTPUT(L"Canceling an animation failed.");
                        }
                    }
                    scene.operations.clear();
                    scene.animations.clear();
                    scene.animationsCompleted.clear();
                    scene.items = nullptr;
                    scene.listview = nullptr;
                    scene.source = nullptr;
                    scene.destination = nullptr;
                    scene.service = nullptr;
                    scene.elementNames.clear();
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Releasing the test objects failed.");
            }
        }

        // What starting an operation returned, read on the UI thread so that the test thread can verify it.
        struct StartedOperation
        {
            wf::IAsyncOperation<bool>^ operation = nullptr;
            bool prepared = false;
            int initialStatus = -1;
        };

        // UI thread. Starts an operation for the item with the connected animation prepared from the source element.
        // As in a call from C#, the element name is only valid during the call: afterwards its memory holds another name.
        StartedOperation StartOperation(Scene& scene, Platform::String^ key, unsigned int itemIndex, const wchar_t* elementName)
        {
            StartedOperation started;
            auto animation = scene.service->PrepareToAnimate(key, scene.source);
            started.prepared = animation != nullptr;
            if (!started.prepared)
            {
                return started;
            }
            auto completed = std::make_shared<std::atomic<bool>>(false);
            animation->Completed += ref new wf::TypedEventHandler<xaml_animation::ConnectedAnimation^, Platform::Object^>(
                [completed](xaml_animation::ConnectedAnimation^, Platform::Object^) { *completed = true; });
            scene.animations.push_back(animation);
            scene.animationsCompleted.push_back(completed);
            auto& name = scene.elementNames.emplace_back(elementName);
            started.operation = scene.listview->TryStartConnectedAnimationAsync(animation, scene.items->GetAt(itemIndex), name);
            name = L"AnotherName";
            scene.operations.push_back(started.operation);
            started.initialStatus = static_cast<int>(started.operation->Status);
            return started;
        }

        // The state of an operation: its status, its result once it completed and its error code once it failed.
        struct OperationSnapshot
        {
            int status = -1;
            bool result = false;
            HRESULT errorCode = S_OK;
        };

        // UI thread.
        OperationSnapshot Observe(wf::IAsyncOperation<bool>^ operation)
        {
            OperationSnapshot snapshot;
            snapshot.status = static_cast<int>(operation->Status);
            if (operation->Status == wf::AsyncStatus::Completed)
            {
                snapshot.result = operation->GetResults();
            }
            else if (operation->Status == wf::AsyncStatus::Error)
            {
                snapshot.errorCode = operation->ErrorCode.Value;
            }
            return snapshot;
        }

        // Test thread. The test ends with no connected animation prepared or running: the animations the operations did not
        // start are canceled (a prepared animation that is never started can also time out on its own, so it cannot reliably
        // be started here), then the animations the operations started are waited for.
        void FinishAnimations(Scene& scene, size_t startedByOperations)
        {
            VERIFY_IS_TRUE(startedByOperations <= scene.animations.size());
            RunOnUIThread([&]()
            {
                for (size_t i = startedByOperations; i < scene.animations.size(); ++i)
                {
                    scene.animations[i]->Cancel();
                }
            });
            VERIFY_IS_TRUE(WaitForConditionOnUIThread([&]()
            {
                for (size_t i = 0; i < startedByOperations; ++i)
                {
                    if (!scene.animationsCompleted[i]->load())
                    {
                        return false;
                    }
                }
                return true;
            }, 600));
        }

        // UI thread.
        void SetCompletedHandler(wf::IAsyncOperation<bool>^ operation, const std::shared_ptr<CompletionState>& state)
        {
            operation->Completed = ref new wf::AsyncOperationCompletedHandler<bool>(
                [state](wf::IAsyncOperation<bool>^, wf::AsyncStatus status)
                {
                    state->status = static_cast<int>(status);
                    ++state->count;
                    state->called.Set();
                });
        }
    }

    bool TryStartConnectedAnimationOperationCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool TryStartConnectedAnimationOperationCoverageIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool TryStartConnectedAnimationOperationCoverageIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void TryStartConnectedAnimationOperationCoverageIntegrationTests::VerifyTryStartConnectedAnimationAsyncCompletesAtOnceForRealizedItem()
    {
        TestCleanupWrapper cleanup;
        Scene scene;
        auto release = wil::scope_exit([&]() { Release(scene); });
        Load(scene);

        auto state = std::make_shared<CompletionState>();
        LOG_OUTPUT(L"The item has a container with the named element, so the animation starts during the call.");
        StartedOperation started;
        OperationSnapshot snapshot;
        bool noHandlerBeforeSet = false;
        RunOnUIThread([&]()
        {
            started = StartOperation(scene, L"CompletesAtOnce", c_realizedItem, L"SourceText");
            if (started.operation != nullptr)
            {
                snapshot = Observe(started.operation);
                noHandlerBeforeSet = (started.operation->Completed == nullptr);

                // A handler set on a completed operation is invoked right away.
                SetCompletedHandler(started.operation, state);
            }
        });
        VERIFY_IS_TRUE(started.prepared);
        VERIFY_IS_NOT_NULL(started.operation);
        VERIFY_IS_TRUE(noHandlerBeforeSet, L"No Completed handler is set before the app sets one.");
        VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Completed), started.initialStatus);
        VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Completed), snapshot.status);
        VERIFY_IS_TRUE(snapshot.result);
        VERIFY_IS_TRUE(WaitForConditionOnUIThread([&]() { return state->count.load() >= 1; }));
        VERIFY_ARE_EQUAL(1, state->count.load());
        VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Completed), state->status.load());
        FinishAnimations(scene, 1);
    }

    void TryStartConnectedAnimationOperationCoverageIntegrationTests::VerifyTryStartConnectedAnimationAsyncWaitsForElementAndCanBeCanceled()
    {
        TestCleanupWrapper cleanup;
        const auto& wh = TestServices::WindowHelper;
        Scene scene;
        auto release = wil::scope_exit([&]() { Release(scene); });
        Load(scene);

        StartedOperation started;
        auto state = std::make_shared<CompletionState>();
        RunOnUIThread([&]()
        {
            started = StartOperation(scene, L"Canceled", c_realizedItem, L"NoSuchElement");
            if (started.operation != nullptr)
            {
                SetCompletedHandler(started.operation, state);
            }
        });
        VERIFY_IS_TRUE(started.prepared);
        VERIFY_IS_NOT_NULL(started.operation);
        VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Started), started.initialStatus);

        wh->SynchronouslyTickUIThread(3);
        OperationSnapshot beforeCancel;
        OperationSnapshot afterCancel;
        RunOnUIThread([&]()
        {
            beforeCancel = Observe(started.operation);
            started.operation->Cancel();
            afterCancel = Observe(started.operation);
        });
        VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Started), beforeCancel.status);
        VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Canceled), afterCancel.status);
        VERIFY_ARE_EQUAL(1, state->count.load(), L"Whoever waits for the operation is told that it is over.");
        VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Canceled), state->status.load());

        LOG_OUTPUT(L"Preparing the item's container again does not revive or fail the canceled operation.");
        RunOnUIThread([&]()
        {
            scene.listview->ItemsSource = nullptr;
            scene.listview->ItemsSource = scene.items;
        });
        wh->WaitForIdle();
        OperationSnapshot afterReset;
        bool containerExists = false;
        RunOnUIThread([&]()
        {
            afterReset = Observe(started.operation);
            containerExists = scene.listview->ContainerFromItem(scene.items->GetAt(c_realizedItem)) != nullptr;
        });
        VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Canceled), afterReset.status);
        VERIFY_ARE_EQUAL(1, state->count.load());
        VERIFY_IS_TRUE(containerExists);

        // Also cancel an unrealized wait with a valid element name, then realize the item and verify the animation is not started.
        auto state2 = std::make_shared<CompletionState>();
        StartedOperation started2;
        RunOnUIThread([&]()
        {
            started2 = StartOperation(scene, L"CanceledValidName", c_unrealizedItem, L"SourceText");
            if (started2.operation != nullptr)
            {
                SetCompletedHandler(started2.operation, state2);
                started2.operation->Cancel();
                scene.listview->ScrollIntoView(scene.items->GetAt(c_unrealizedItem));
            }
        });
        VERIFY_IS_TRUE(WaitForConditionOnUIThread([&]()
        {
            return scene.listview->ContainerFromItem(scene.items->GetAt(c_unrealizedItem)) != nullptr;
        }));
        wh->WaitForIdle();
        VERIFY_ARE_EQUAL(1, state2->count.load());
        VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Canceled), state2->status.load());
        bool stillPrepared = false;
        RunOnUIThread([&]()
        {
            stillPrepared = scene.animations.back()->TryStart(scene.destination);
            scene.animations.back()->Cancel();
        });
        VERIFY_IS_TRUE(stillPrepared, L"A canceled operation must leave the prepared animation unstarted when the item is realized.");
        FinishAnimations(scene, 0);
    }

    void TryStartConnectedAnimationOperationCoverageIntegrationTests::VerifyTryStartConnectedAnimationAsyncFailsWhenContainerHasNoNamedElement()
    {
        TestCleanupWrapper cleanup;
        const auto& wh = TestServices::WindowHelper;
        Scene scene;
        auto release = wil::scope_exit([&]() { Release(scene); });
        Load(scene);

        auto state = std::make_shared<CompletionState>();
        StartedOperation started;
        RunOnUIThread([&]()
        {
            started = StartOperation(scene, L"Fails", c_realizedItem, L"NoSuchElement");
            if (started.operation != nullptr)
            {
                SetCompletedHandler(started.operation, state);

                // Preparing the item's container again is the change the operation is waiting for.
                scene.listview->ItemsSource = nullptr;
                scene.listview->ItemsSource = scene.items;
            }
        });
        VERIFY_IS_TRUE(started.prepared);
        VERIFY_IS_NOT_NULL(started.operation);
        VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Started), started.initialStatus);
        wh->WaitForIdle();

        VERIFY_IS_TRUE(WaitForConditionOnUIThread([&]() { return state->count.load() >= 1; }));
        OperationSnapshot snapshot;
        RunOnUIThread([&]()
        {
            snapshot = Observe(started.operation);
            VERIFY_THROWS_WINRT(started.operation->GetResults(), Platform::InvalidArgumentException^, L"An await in C++/WinRT only finds the error here.");
        });
        VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Error), snapshot.status);
        VERIFY_ARE_EQUAL(E_INVALIDARG, snapshot.errorCode);
        VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Error), state->status.load());
        VERIFY_ARE_EQUAL(1, state->count.load());
        FinishAnimations(scene, 0);
    }

    void TryStartConnectedAnimationOperationCoverageIntegrationTests::VerifyTryStartConnectedAnimationAsyncStartsOnceItemIsRealized()
    {
        TestCleanupWrapper cleanup;
        Scene scene;
        auto release = wil::scope_exit([&]() { Release(scene); });
        Load(scene);

        auto state = std::make_shared<CompletionState>();
        bool containerBefore = true;
        StartedOperation started;
        RunOnUIThread([&]()
        {
            // Use a separately boxed string item so pointer equality differs from value equality.
            scene.items->SetAt(c_unrealizedItem, ref new Platform::String(L"BoxedItem90"));
            containerBefore = scene.listview->ContainerFromItem(ref new Platform::String(L"BoxedItem90")) != nullptr;
            auto animation = scene.service->PrepareToAnimate(L"Realized", scene.source);
            started.prepared = animation != nullptr;
            if (started.prepared)
            {
                auto completed = std::make_shared<std::atomic<bool>>(false);
                animation->Completed += ref new wf::TypedEventHandler<xaml_animation::ConnectedAnimation^, Platform::Object^>(
                    [completed](xaml_animation::ConnectedAnimation^, Platform::Object^) { *completed = true; });
                scene.animations.push_back(animation);
                scene.animationsCompleted.push_back(completed);
                auto& name = scene.elementNames.emplace_back(L"SourceText");
                started.operation = scene.listview->TryStartConnectedAnimationAsync(animation, ref new Platform::String(L"BoxedItem90"), name);
                name = L"AnotherName";
                scene.operations.push_back(started.operation);
                started.initialStatus = static_cast<int>(started.operation->Status);
                SetCompletedHandler(started.operation, state);
            }
        });
        VERIFY_IS_FALSE(containerBefore);
        VERIFY_IS_TRUE(started.prepared);
        VERIFY_IS_NOT_NULL(started.operation);
        VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Started), started.initialStatus);

        // Wait past one 500ms timer tick to prove the operation keeps waiting while the animation is still prepared.
        ::Sleep(650);
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(0, state->count.load(), L"Operation should still be waiting across a timer tick.");

        RunOnUIThread([&]()
        {
            scene.listview->ScrollIntoView(scene.items->GetAt(c_unrealizedItem));
        });

        VERIFY_IS_TRUE(WaitForConditionOnUIThread([&]() { return state->count.load() >= 1; }));
        OperationSnapshot snapshot;
        RunOnUIThread([&]() { snapshot = Observe(started.operation); });
        VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Completed), snapshot.status);
        VERIFY_IS_TRUE(snapshot.result);
        VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Completed), state->status.load());
        VERIFY_ARE_EQUAL(1, state->count.load());
        FinishAnimations(scene, 1);
    }

    void TryStartConnectedAnimationOperationCoverageIntegrationTests::VerifyTryStartConnectedAnimationAsyncCanBeClosedOnceItIsOver()
    {
        TestCleanupWrapper cleanup;
        Scene scene;
        auto release = wil::scope_exit([&]() { Release(scene); });
        Load(scene);

        LOG_OUTPUT(L"Closing an operation that completed during the call, and one that was canceled while it waited.");
        RunOnUIThread([&]()
        {
            auto completed = StartOperation(scene, L"Completed", c_realizedItem, L"SourceText");
            VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Completed), completed.initialStatus);
            completed.operation->Close();
            completed.operation->Close();

            auto canceled = StartOperation(scene, L"Canceled", c_unrealizedItem, L"SourceText");
            VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Started), canceled.initialStatus);
            canceled.operation->Cancel();
            canceled.operation->Close();
            canceled.operation->Close();
        });
        FinishAnimations(scene, 0);

        LOG_OUTPUT(L"Canceling and closing an operation in its own Completed handler, after it waited for the item.");
        auto state = std::make_shared<CompletionState>();
        RunOnUIThread([&]()
        {
            auto waiting = StartOperation(scene, L"Waiting", c_unrealizedItem, L"SourceText");
            VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Started), waiting.initialStatus);
            waiting.operation->Completed = ref new wf::AsyncOperationCompletedHandler<bool>(
                [state](wf::IAsyncOperation<bool>^ operation, wf::AsyncStatus)
                {
                    operation->Cancel();
                    state->status = static_cast<int>(operation->Status);
                    operation->Close();
                    ++state->count;
                });
            scene.listview->ScrollIntoView(scene.items->GetAt(c_unrealizedItem));
        });
        VERIFY_IS_TRUE(WaitForConditionOnUIThread([&]() { return state->count.load() >= 1; }));
        VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Completed), state->status.load());
        VERIFY_ARE_EQUAL(1, state->count.load());
        FinishAnimations(scene, 0);
    }

    void TryStartConnectedAnimationOperationCoverageIntegrationTests::VerifyTryStartConnectedAnimationAsyncCanBeCanceledOnAnotherThread()
    {
        TestCleanupWrapper cleanup;
        Scene scene;
        auto release = wil::scope_exit([&]() { Release(scene); });
        Load(scene);

        auto state = std::make_shared<CompletionState>();
        StartedOperation started;
        RunOnUIThread([&]()
        {
            started = StartOperation(scene, L"CanceledOnTestThread", c_unrealizedItem, L"SourceText");
            if (started.operation != nullptr)
            {
                SetCompletedHandler(started.operation, state);
            }
        });
        VERIFY_IS_TRUE(started.prepared);
        VERIFY_IS_NOT_NULL(started.operation);
        VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Started), started.initialStatus);

        LOG_OUTPUT(L"Canceling and closing the operation on another thread, then realizing the item immediately on the UI thread before any timer tick.");
        RunOnUIThread([&]()
        {
            auto op = started.operation;
            std::thread([op]()
            {
                op->Cancel();
                op->Close();
            }).join();

            scene.listview->ScrollIntoView(scene.items->GetAt(c_unrealizedItem));
            scene.listview->UpdateLayout();
        });
        VERIFY_IS_TRUE(state->called.WaitForNoThrow());
        VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Canceled), state->status.load());
        VERIFY_IS_TRUE(WaitForConditionOnUIThread([&]()
        {
            return scene.listview->ContainerFromItem(scene.items->GetAt(c_unrealizedItem)) != nullptr;
        }));
        bool stillPrepared = false;
        RunOnUIThread([&]()
        {
            stillPrepared = scene.animations.back()->TryStart(scene.destination);
            scene.animations.back()->Cancel();
        });
        VERIFY_IS_TRUE(stillPrepared, L"An off-thread canceled operation must not start its animation when ContainerContentChanging runs before any timer tick.");
        VERIFY_ARE_EQUAL(1, state->count.load());
        FinishAnimations(scene, 0);
    }

    void TryStartConnectedAnimationOperationCoverageIntegrationTests::VerifyTryStartConnectedAnimationAsyncStartsWhenAppLetsGoOfOperation()
    {
        TestCleanupWrapper cleanup;
        Scene scene;
        auto release = wil::scope_exit([&]() { Release(scene); });
        Load(scene);

        auto state = std::make_shared<CompletionState>();
        RunOnUIThread([&]()
        {
            auto started = StartOperation(scene, L"LetGo", c_unrealizedItem, L"SourceText");
            VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Started), started.initialStatus);
            SetCompletedHandler(started.operation, state);
            started.operation = nullptr;
            scene.operations.clear();

            scene.listview->ScrollIntoView(scene.items->GetAt(c_unrealizedItem));
        });
        VERIFY_IS_TRUE(WaitForConditionOnUIThread([&]() { return state->count.load() >= 1; }));
        VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Completed), state->status.load());
        FinishAnimations(scene, 1);
    }

    void TryStartConnectedAnimationOperationCoverageIntegrationTests::VerifyTryStartConnectedAnimationAsyncGivesUpWhenItemNeverComes()
    {
        TestCleanupWrapper cleanup;
        Scene scene;
        auto release = wil::scope_exit([&]() { Release(scene); });
        Load(scene);

        auto state = std::make_shared<CompletionState>();
        StartedOperation started;
        RunOnUIThread([&]()
        {
            started = StartOperation(scene, L"NeverRealized", c_unrealizedItem, L"SourceText");
            if (started.operation != nullptr)
            {
                SetCompletedHandler(started.operation, state);
            }

            LOG_OUTPUT(L"The list loses its items and leaves the tree while the operation waits.");
            scene.listview->ItemsSource = nullptr;
            safe_cast<StackPanel^>(scene.listview->Parent)->Children->RemoveAtEnd();
        });
        VERIFY_IS_TRUE(started.prepared);
        VERIFY_IS_NOT_NULL(started.operation);
        VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Started), started.initialStatus);

        // The connected animation times out 2 seconds after it was prepared.
        VERIFY_IS_TRUE(state->called.WaitForNoThrow(), L"Whoever waits for the operation is told that it is over.");
        OperationSnapshot snapshot;
        RunOnUIThread([&]() { snapshot = Observe(started.operation); });
        VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Completed), snapshot.status);
        VERIFY_IS_FALSE(snapshot.result);
        VERIFY_ARE_EQUAL(1, state->count.load());
        FinishAnimations(scene, 0);
    }

    void TryStartConnectedAnimationOperationCoverageIntegrationTests::VerifyTryStartConnectedAnimationAsyncEndsWaitWhenXamlShutsDown()
    {
        TestCleanupWrapper cleanup;
        Scene scene;
        auto release = wil::scope_exit([&]() { Release(scene); });
        Load(scene);

        auto state = std::make_shared<CompletionState>();
        StartedOperation started;
        RunOnUIThread([&]()
        {
            started = StartOperation(scene, L"ShutDown", c_unrealizedItem, L"SourceText");
            if (started.operation != nullptr)
            {
                SetCompletedHandler(started.operation, state);
            }
        });
        VERIFY_IS_TRUE(started.prepared);
        VERIFY_IS_NOT_NULL(started.operation);
        VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Started), started.initialStatus);

        LOG_OUTPUT(L"XAML shuts down while the operation waits.");
        RunOnUIThread([&]()
        {
            // The test must not hold on to XAML objects over the shutdown. Neither the animation nor the operation
            // is canceled, so the timer cannot end the wait and only XAML core shutdown ends it.
            scene.operations.clear();
            scene.animations.clear();
            scene.animationsCompleted.clear();
            scene.items = nullptr;
            scene.listview = nullptr;
            scene.source = nullptr;
            scene.destination = nullptr;
            scene.service = nullptr;
            TestServices::WindowHelper->WindowContent = nullptr;
        });
        VERIFY_ARE_EQUAL(0, state->count.load());
        TestServices::WindowHelper->ShutdownXaml();
        // There are no ticks until XAML is initialized again.
        const bool toldByShutdown = state->called.WaitForNoThrow();
        TestServices::WindowHelper->InitializeXaml();

        VERIFY_IS_TRUE(toldByShutdown, L"Whoever waits for the operation is told that it is over.");
        OperationSnapshot snapshot;
        RunOnUIThread([&]() { snapshot = Observe(started.operation); });
        VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Completed), snapshot.status);
        VERIFY_IS_FALSE(snapshot.result);
        VERIFY_ARE_EQUAL(1, state->count.load());
    }

} } } } } }
