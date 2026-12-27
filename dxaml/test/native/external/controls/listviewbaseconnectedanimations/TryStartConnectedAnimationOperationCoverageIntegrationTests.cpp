// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "TryStartConnectedAnimationOperationCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <GuardedUIThreadHelpers.h>
#include <atomic>
#include <collection.h>
#include <memory>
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
            // The pending operations keep the element name's HSTRING without copying it, so the names are owned here and
            // outlive the operations.
            std::vector<Platform::String^> elementNames;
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
        StartedOperation StartOperation(Scene& scene, Platform::String^ key, unsigned int itemIndex, Platform::String^ elementName)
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
            auto ownedElementName = ref new Platform::String(elementName->Data(), elementName->Length());
            scene.elementNames.push_back(ownedElementName);
            started.operation = scene.listview->TryStartConnectedAnimationAsync(animation, scene.items->GetAt(itemIndex), ownedElementName);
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
        RunOnUIThread([&]() { started = StartOperation(scene, L"Canceled", c_realizedItem, L"NoSuchElement"); });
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

        // No Completed handler is registered: the operation never raises Completed when it is canceled (an IAsyncOperation normally does).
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
        VERIFY_IS_TRUE(containerExists);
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
        RunOnUIThread([&]() { snapshot = Observe(started.operation); });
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
            containerBefore = scene.listview->ContainerFromItem(scene.items->GetAt(c_unrealizedItem)) != nullptr;
            started = StartOperation(scene, L"Realized", c_unrealizedItem, L"SourceText");
            if (started.operation != nullptr)
            {
                SetCompletedHandler(started.operation, state);

                // The list realizes the item when it is scrolled into view.
                scene.listview->ScrollIntoView(scene.items->GetAt(c_unrealizedItem));
            }
        });
        VERIFY_IS_FALSE(containerBefore);
        VERIFY_IS_TRUE(started.prepared);
        VERIFY_IS_NOT_NULL(started.operation);
        VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Started), started.initialStatus);

        VERIFY_IS_TRUE(WaitForConditionOnUIThread([&]() { return state->count.load() >= 1; }));
        OperationSnapshot snapshot;
        RunOnUIThread([&]() { snapshot = Observe(started.operation); });
        VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Completed), snapshot.status);
        VERIFY_IS_TRUE(snapshot.result);
        VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Completed), state->status.load());
        VERIFY_ARE_EQUAL(1, state->count.load());
        FinishAnimations(scene, 1);
    }

} } } } } }
