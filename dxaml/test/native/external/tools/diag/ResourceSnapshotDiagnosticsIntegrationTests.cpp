// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"

#include "ResourceSnapshotDiagnosticsIntegrationTests.h"
#include <XamlTailored.h>
#include <cmath>
#include <vector>

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Tools {
    namespace XamlDiagnostics {

        namespace
        {
            // A diagnostics snapshot together with the cumulative allocation counters that the test hooks read just
            // before and just after it. The counters only grow, so the snapshot's values must lie between them.
            struct BracketedSnapshot
            {
                XamlResourceSnapshot snapshot{};
                UINT64 countBefore = 0;
                UINT64 countAfter = 0;
                UINT64 sizeBefore = 0;
                UINT64 sizeAfter = 0;
            };

            void LogSnapshot(const wchar_t* label, const XamlResourceSnapshot& s)
            {
                LOG_OUTPUT(L"%s: AllocCount=%I64d AllocSize=%I64d OutstandingAllocCount=%I64d OutstandingAllocSize=%I64d AllocatedMemory=%I64d",
                    label, s.AllocCount, s.AllocSize, s.OutstandingAllocCount, s.OutstandingAllocSize, s.AllocatedMemory);
            }

            // All four allocation counters are -1 when allocation statistics tracking is off. When it is on, each counter
            // is reported unless its value overflows INT64, in which case that counter is -1.
            bool AreAllocationCountersUnavailable(const XamlResourceSnapshot& s)
            {
                return s.AllocCount == -1 && s.AllocSize == -1 && s.OutstandingAllocCount == -1 && s.OutstandingAllocSize == -1;
            }

            void VerifyAllocationCountersUnavailable(const XamlResourceSnapshot& s)
            {
                VERIFY_ARE_EQUAL(-1LL, s.AllocCount);
                VERIFY_ARE_EQUAL(-1LL, s.AllocSize);
                VERIFY_ARE_EQUAL(-1LL, s.OutstandingAllocCount);
                VERIFY_ARE_EQUAL(-1LL, s.OutstandingAllocSize);
            }

            // outstandingTracked: the outstanding counters are usable (exact on checked builds; on release builds, none of them underflowed).
            void VerifyAllocationCountersTracked(const BracketedSnapshot& b, bool outstandingTracked)
            {
                const auto& s = b.snapshot;
                VERIFY_IS_TRUE(static_cast<UINT64>(s.AllocCount) >= b.countBefore && static_cast<UINT64>(s.AllocCount) <= b.countAfter,
                    L"AllocCount is the cumulative allocation count read by the allocation test hook.");
                VERIFY_IS_TRUE(static_cast<UINT64>(s.AllocSize) >= b.sizeBefore && static_cast<UINT64>(s.AllocSize) <= b.sizeAfter,
                    L"AllocSize is the cumulative requested size read by the allocation test hook.");
                if (!outstandingTracked)
                {
                    return;
                }
                VERIFY_IS_GREATER_THAN(s.AllocCount, 0LL);
                VERIFY_IS_GREATER_THAN(s.OutstandingAllocCount, 0LL);
                VERIFY_IS_LESS_THAN(s.OutstandingAllocCount, s.AllocCount, L"Outstanding allocations are a subset of all allocations.");
                // OutstandingAllocSize counts bytes and OutstandingAllocCount counts blocks. Native XAML objects are far larger
                // than one byte, so the outstanding bytes exceed the outstanding blocks.
                VERIFY_IS_GREATER_THAN(s.OutstandingAllocSize, s.OutstandingAllocCount, L"Outstanding XAML allocations average more than one byte.");
            }

            void VerifyAllocatedMemoryAvailable(const XamlResourceSnapshot& s)
            {
                // The WPF test host runs a managed runtime, which registers a reference tracker host and so turns on the
                // native heap byte estimate that the garbage collection heuristic uses. This does not depend on the
                // allocation counters.
                VERIFY_IS_GREATER_THAN(s.AllocatedMemory, 0LL, L"AllocatedMemory is available in a host with a managed runtime.");
            }
        }

        bool ResourceSnapshotDiagnosticsIntegrationTests::ClassSetup()
        {
            CommonTestSetupHelper::CommonTestClassSetup();
            return true;
        }

        bool ResourceSnapshotDiagnosticsIntegrationTests::ClassCleanup()
        {
            return true;
        }

        bool ResourceSnapshotDiagnosticsIntegrationTests::TestSetup()
        {
            TestServices::WindowHelper->InitializeXaml();
            return EnsureTapLoaded();
        }

        bool ResourceSnapshotDiagnosticsIntegrationTests::TestCleanup()
        {
            TestServices::WindowHelper->ShutdownXaml();
            TestServices::WindowHelper->VerifyTestCleanup();
            return true;
        }

        void ResourceSnapshotDiagnosticsIntegrationTests::ResourceSnapshotCountersTrackXamlObjectAllocations()
        {
            TestCleanupWrapper cleanup;

            VERIFY_ARE_EQUAL(E_POINTER, m_tap->GetResourceSnapShot(nullptr));

            auto takeSnapshot = [this](const wchar_t* label)
            {
                BracketedSnapshot b;
                b.countBefore = TestServices::WindowHelper->GetAllocationCount();
                b.sizeBefore = TestServices::WindowHelper->GetAllocationSize();
                VERIFY_SUCCEEDED(m_tap->GetResourceSnapShot(&b.snapshot));
                b.countAfter = TestServices::WindowHelper->GetAllocationCount();
                b.sizeAfter = TestServices::WindowHelper->GetAllocationSize();
                LogSnapshot(label, b.snapshot);
                return b;
            };

            constexpr unsigned int elementCount = 256;
            std::vector<Border^> elements;

            TestServices::WindowHelper->WaitForIdle();
            const BracketedSnapshot initial = takeSnapshot(L"initial");
#ifdef DBG
            // Checked builds always track every native XAML allocation.
            VERIFY_IS_FALSE(AreAllocationCountersUnavailable(initial.snapshot), L"Checked builds track the allocation counters.");
            const bool countersTracked = true;
#else
            // Release builds track the allocation counters only when allocation statistics are enabled.
            const bool countersTracked = !AreAllocationCountersUnavailable(initial.snapshot);
#endif
            LOG_OUTPUT(L"Allocation counters tracked: %s", countersTracked ? L"yes" : L"no");

            RunOnUIThread([&]()
            {
                elements.reserve(elementCount);
                for (unsigned int i = 0; i < elementCount; ++i)
                {
                    auto border = ref new Border();
                    border->Width = 10;
                    elements.push_back(border);
                }
            });
            TestServices::WindowHelper->WaitForIdle();
            const BracketedSnapshot held = takeSnapshot(L"held");

            const UINT64 deallocationsBeforeRelease = TestServices::WindowHelper->GetDeallocationCount();
            RunOnUIThread([&]()
            {
                elements.clear();
            });
            TestServices::WindowHelper->WaitForIdle();
            const BracketedSnapshot released = takeSnapshot(L"released");
            const UINT64 deallocationsAfterRelease = TestServices::WindowHelper->GetDeallocationCount();
#ifdef DBG
            // Checked builds track from process start, so the outstanding counters are exact.
            const bool outstandingTracked = true;
#else
            // Release builds can enable tracking after allocations were made. Frees of those allocations make the
            // outstanding counters inexact and can underflow them, which is reported as -1, so check them only when all
            // four counters are reported.
            bool outstandingTracked = countersTracked;
            for (const auto* b : { &initial, &held, &released })
            {
                const auto& s = b->snapshot;
                outstandingTracked = outstandingTracked &&
                    s.AllocCount >= 0 && s.AllocSize >= 0 && s.OutstandingAllocCount >= 0 && s.OutstandingAllocSize >= 0;
            }
            if (countersTracked && !outstandingTracked)
            {
                LOG_OUTPUT(L"Skipping the outstanding allocation checks: a counter is reported as -1 (not available).");
            }
#endif
            for (const auto* b : { &initial, &held, &released })
            {
                VerifyAllocatedMemoryAvailable(b->snapshot);
                if (countersTracked)
                {
                    VerifyAllocationCountersTracked(*b, outstandingTracked);
                }
                else
                {
                    VerifyAllocationCountersUnavailable(b->snapshot);
                }
            }

            LOG_OUTPUT(L"The heap byte estimate grows while %u Borders are held and drops when they are released.", elementCount);
            VERIFY_IS_GREATER_THAN(held.snapshot.AllocatedMemory, initial.snapshot.AllocatedMemory);
            VERIFY_IS_LESS_THAN(released.snapshot.AllocatedMemory, held.snapshot.AllocatedMemory);

            if (!countersTracked)
            {
                return;
            }

            LOG_OUTPUT(L"Creating %u Borders adds at least one allocation per Border; releasing them never decreases the cumulative counters.", elementCount);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(held.snapshot.AllocCount - initial.snapshot.AllocCount, static_cast<INT64>(elementCount));
            VERIFY_IS_GREATER_THAN_OR_EQUAL(held.snapshot.AllocSize - initial.snapshot.AllocSize, held.snapshot.AllocCount - initial.snapshot.AllocCount);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(released.snapshot.AllocCount, held.snapshot.AllocCount);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(released.snapshot.AllocSize, held.snapshot.AllocSize);

            if (!outstandingTracked)
            {
                return;
            }

            LOG_OUTPUT(L"Holding the Borders adds at least one outstanding allocation per Border; releasing them frees at least one per Border.");
            VERIFY_IS_GREATER_THAN_OR_EQUAL(held.snapshot.OutstandingAllocCount - initial.snapshot.OutstandingAllocCount, static_cast<INT64>(elementCount));
            VERIFY_IS_GREATER_THAN(held.snapshot.OutstandingAllocSize, initial.snapshot.OutstandingAllocSize);
            VERIFY_IS_GREATER_THAN(held.snapshot.OutstandingAllocSize - initial.snapshot.OutstandingAllocSize,
                held.snapshot.OutstandingAllocCount - initial.snapshot.OutstandingAllocCount, L"The held Borders add more outstanding bytes than blocks.");
            VERIFY_IS_GREATER_THAN_OR_EQUAL(held.snapshot.OutstandingAllocCount - released.snapshot.OutstandingAllocCount, static_cast<INT64>(elementCount));
            VERIFY_IS_LESS_THAN(released.snapshot.OutstandingAllocSize, held.snapshot.OutstandingAllocSize);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(deallocationsAfterRelease - deallocationsBeforeRelease, static_cast<UINT64>(elementCount));
        }

        void ResourceSnapshotDiagnosticsIntegrationTests::ObjectRegisteredOffUIThreadHasNoDispatcherQueueAndPropertyEditsApply()
        {
            TestCleanupWrapper cleanup;

            const std::wstring widthProperty = L"Microsoft.UI.Xaml.FrameworkElement.Width";

            // Neither element is in the live tree, so XAML Diagnostics only learns about them through registration.
            Border^ offThreadElement = nullptr;
            Border^ uiThreadElement = nullptr;
            InstanceHandle uiThreadHandle = 0;
            RunOnUIThread([&]()
            {
                offThreadElement = ref new Border();
                uiThreadElement = ref new Border();
                uiThreadHandle = GetInstanceHandle(uiThreadElement);
            });

            InstanceHandle offThreadHandle = 0;
            VERIFY_SUCCEEDED(m_tap->RegisterInstance(reinterpret_cast<IInspectable*>(offThreadElement), &offThreadHandle));
            VERIFY_ARE_NOT_EQUAL(0ULL, static_cast<unsigned long long>(offThreadHandle));
            VERIFY_ARE_NOT_EQUAL(uiThreadHandle, offThreadHandle);

            auto unregister = wil::scope_exit([this, offThreadHandle, uiThreadHandle]()
            {
                try
                {
                    m_tap->UnregisterInstance(offThreadHandle);
                    m_tap->UnregisterInstance(uiThreadHandle);
                }
                catch (...)
                {
                }
            });

            // The handle maps back to the element that was registered.
            wrl::ComPtr<IInspectable> registered;
            VERIFY_SUCCEEDED(m_tap->GetIInspectableFromHandle(offThreadHandle, &registered));
            wrl::ComPtr<IUnknown> registeredIdentity;
            VERIFY_SUCCEEDED(registered.As(&registeredIdentity));
            wrl::ComPtr<IUnknown> elementIdentity;
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(offThreadElement)->QueryInterface(IID_PPV_ARGS(&elementIdentity)));
            VERIFY_ARE_EQUAL(elementIdentity.Get(), registeredIdentity.Get());

            // An object is associated with the thread that registered it. Only the UI thread has a XAML dispatcher
            // queue, so the object registered from the test thread has none; property edits through its handle still apply.
            LOG_OUTPUT(L"The object registered from the test thread has no dispatcher queue.");
            wrl::ComPtr<IInspectable> offThreadQueue;
            VERIFY_ARE_EQUAL(S_OK, m_tap->TryGetDispatcherQueueForObject(offThreadHandle, &offThreadQueue));
            VERIFY_IS_NULL(offThreadQueue.Get());

            LOG_OUTPUT(L"The object registered from the UI thread maps to the UI thread's dispatcher queue.");
            wrl::ComPtr<IInspectable> uiThreadQueue;
            VERIFY_ARE_EQUAL(S_OK, m_tap->TryGetDispatcherQueueForObject(uiThreadHandle, &uiThreadQueue));
            VERIFY_IS_NOT_NULL(uiThreadQueue.Get());
            wrl::ComPtr<IUnknown> uiThreadQueueIdentity;
            VERIFY_SUCCEEDED(uiThreadQueue.As(&uiThreadQueueIdentity));

            wrl::ComPtr<IUnknown> expectedQueueIdentity;
            RunOnUIThread([&expectedQueueIdentity]()
            {
                auto queue = Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();
                VERIFY_IS_NOT_NULL(queue);
                VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(queue)->QueryInterface(IID_PPV_ARGS(&expectedQueueIdentity)));
            });
            VERIFY_ARE_EQUAL(expectedQueueIdentity.Get(), uiThreadQueueIdentity.Get());

            struct Case { InstanceHandle handle; Border^ element; double width; const wchar_t* text; const wchar_t* name; };
            const Case cases[] = {
                { offThreadHandle, offThreadElement, 42.0, L"42", L"registered from the test thread" },
                { uiThreadHandle, uiThreadElement, 17.0, L"17", L"registered from the UI thread" },
            };

            for (const auto& c : cases)
            {
                LOG_OUTPUT(L"Element %s: set, read and clear Width through XAML Diagnostics.", c.name);

                const auto widthValue = CreateTemporaryInstance(L"Windows.Foundation.Double", c.text);
                SetProperty(c.handle, widthValue.Handle, widthProperty);

                Border^ element = c.element;
                const double expectedWidth = c.width;
                RunOnUIThread([element, expectedWidth]()
                {
                    VERIFY_ARE_EQUAL(expectedWidth, element->Width);
                });

                auto localValue = GetPropertyChainValue(c.handle, L"Width", BaseValueSourceLocal);
                VERIFY_ARE_EQUAL(0, wcscmp(localValue.Value, c.text));

                ClearProperty(c.handle, widthProperty);
                RunOnUIThread([element]()
                {
                    VERIFY_IS_TRUE(std::isnan(element->Width), L"Clearing the local value restores the default (NaN).");
                    VERIFY_IS_TRUE(DependencyProperty::UnsetValue == element->ReadLocalValue(FrameworkElement::WidthProperty));
                });
            }

            RunOnUIThread([&]()
            {
                offThreadElement = nullptr;
                uiThreadElement = nullptr;
            });
        }
    }
} } } } }
