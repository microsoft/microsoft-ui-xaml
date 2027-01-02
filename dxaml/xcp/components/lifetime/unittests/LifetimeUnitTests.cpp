// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "LifetimeUnitTests.h"
#include "FakeDependencyObject.h"
#include "FakeDXamlCore.h"
#include "TestTrackers.h"

#include <ComBase.h>
#include <ComObject.h>
#include <ComPtr.h>
#include <CStaticLock.h>
#include <LifetimeUtils.h>
#include <WeakReferenceSourceNoThreadId.h>
#include <ReferenceTrackerManager.h>

#include <list>
#include <thread>
#include <unordered_map>

using namespace ctl;
using namespace DirectUI;

namespace
{
    struct CcwFindCallback
        : wrl::RuntimeClass<wrl::RuntimeClassFlags<wrl::ClassicCom>, IFindReferenceTargetsCallback>
    {
        STDMETHOD(FoundTrackerTarget)(IReferenceTrackerTarget *target) override { ++CallbacksCount; return S_OK; }
        unsigned CallbacksCount = 0;
    };

    // TrackerTargetReference can only be created by a derived type.
    struct BookkeepingTrackerPtr : DirectUI::TrackerTargetReference {};
}

namespace Windows { namespace UI { namespace Xaml { namespace Tests { namespace Lifetime {
    
    bool LifetimeUnitTests::ClassSetup()
    {
        THROW_IF_FAILED(StaticLockGlobalInit());
        THROW_IF_FAILED(ReferenceTrackerManager::EnsureInitialized());
        
        m_dxamlCore = new FakeDXamlCore();
        
        return true;
    }

    bool LifetimeUnitTests::ClassCleanup()
    {
        delete m_dxamlCore;
        
        StaticLockGlobalDeinit();
        return true;
    }

    void LifetimeUnitTests::CanInstantiateLifetimeObjects()
    {
        ctl::ComPtr<IInspectable> instance;
        THROW_IF_FAILED(ComObject<WeakReferenceSourceNoThreadId>::CreateInstance(&instance));
        VERIFY_IS_NOT_NULL(instance);
    }

    void LifetimeUnitTests::CanWalkReferenceTrackers()
    {
        auto manager = ReferenceTrackerManager::GetNoRef();
        //FakeDXamlCore currentCore;

        // Instantiates the WUX objects and 'managed' objects
        ctl::ComPtr<DirectUI::WuxTracker> wuxObj1;
        ctl::ComPtr<DirectUI::WuxTracker> wuxObj2;
        wrl::ComPtr<DirectUI::TrackerTarget> trackerTarget;
        wrl::ComPtr<DirectUI::ReferenceTrackerTarget> refTrackerTarget;

        THROW_IF_FAILED(ctl::ComObject<DirectUI::WuxTracker>::CreateInstance(wuxObj1.GetAddressOf()));
        THROW_IF_FAILED(ctl::ComObject<DirectUI::WuxTracker>::CreateInstance(wuxObj2.GetAddressOf()));
        THROW_IF_FAILED(wrl::MakeAndInitialize<DirectUI::TrackerTarget>(trackerTarget.GetAddressOf()));
        THROW_IF_FAILED(wrl::MakeAndInitialize<DirectUI::ReferenceTrackerTarget>(refTrackerTarget.GetAddressOf()));

        // We haven't set the references yet. Make sure TryGetSafeReference returns false.
        {
            ctl::ComPtr<IInspectable> expectedNull;
            VERIFY_IS_FALSE(wuxObj1->TryGetSafeReference(&expectedNull));
            VERIFY_IS_NULL(expectedNull.Get());
        }

        // Make the first WUX object point to the second one.
        // The latter points to the refTrackerTarget which in turns points to trackerTarget.
        THROW_IF_FAILED(wuxObj1->SetTrackerReference(wuxObj2.Get()));
        THROW_IF_FAILED(wuxObj2->SetTrackerReference(refTrackerTarget.Get()));
        THROW_IF_FAILED(refTrackerTarget->GetInner()->SetTrackerReference(trackerTarget.Get()));

        // References are now set. Let's test TryGetSafeReference's behavior and
        // make sure it returns true and the correct reference.
        {
            ctl::ComPtr<IInspectable> expectedObj2;
            VERIFY_IS_TRUE(wuxObj1->TryGetSafeReference(&expectedObj2));
            VERIFY_ARE_EQUAL(wuxObj2.Get(), expectedObj2.Get());
        }
        
        wrl::ComPtr<CcwFindCallback> callback;
        THROW_IF_FAILED(wrl::MakeAndInitialize<CcwFindCallback>(&callback));

        // Run GC
        THROW_IF_FAILED(manager->ReferenceTrackingStarted());
        THROW_IF_FAILED(refTrackerTarget->GetInner()->FindTrackerTargets(callback.Get()));
        THROW_IF_FAILED(manager->ReferenceTrackingCompleted());

        // Check that our trackers got walked in some way or another.
        VERIFY_IS_TRUE(wuxObj1->GotWalked());
        VERIFY_IS_TRUE(wuxObj2->GotWalked());

        VERIFY_ARE_EQUAL(1, callback->CallbacksCount);          // We expect to find trackerTarget.

        // 1 peg due to SetPtrValue, 1 for ComposingTrackerTargetWrapper::Ensure, the other due to the RTW_PEG walk.
        VERIFY_ARE_EQUAL(3, refTrackerTarget->GetPegCount());   

        VERIFY_ARE_EQUAL(1, refTrackerTarget->GetUnpegCount());
        VERIFY_ARE_EQUAL(1, trackerTarget->GetPegCount());
        VERIFY_ARE_EQUAL(1, trackerTarget->GetUnpegCount());
    }

    void LifetimeUnitTests::PropertyReferenceCleanupDetachesBeforeRelease()
    {
        auto propertyReferences = std::make_unique<std::unordered_map<int, int>>();
        propertyReferences->emplace(1, 101);
        propertyReferences->emplace(2, 102);
        propertyReferences->emplace(3, 103);

        int releasedEntries = 0;
        int reentrantReleasedEntries = 0;
        bool reentered = false;

        ctl::for_each_detached(
            propertyReferences,
            [&](auto& entry)
            {
                VERIFY_IS_NULL(propertyReferences.get());
                ++releasedEntries;
                entry.second = 0;

                if (propertyReferences == nullptr && !reentered)
                {
                    reentered = true;
                    ctl::for_each_detached(
                        propertyReferences,
                        [&](auto&)
                        {
                            ++reentrantReleasedEntries;
                        });
                }
            });

        VERIFY_IS_TRUE(reentered);
        VERIFY_IS_NULL(propertyReferences.get());
        VERIFY_ARE_EQUAL(3, releasedEntries);
        VERIFY_ARE_EQUAL(0, reentrantReleasedEntries);
    }

    void LifetimeUnitTests::ItemReferenceCleanupDetachesBeforeRelease()
    {
        auto itemReferences = std::make_unique<std::list<int>>();
        itemReferences->push_back(201);
        itemReferences->push_back(202);
        itemReferences->push_back(203);

        int releasedEntries = 0;
        int reentrantReleasedEntries = 0;
        bool reentered = false;

        ctl::for_each_detached(
            itemReferences,
            [&](auto& entry)
            {
                VERIFY_IS_NULL(itemReferences.get());
                ++releasedEntries;
                entry = 0;

                if (itemReferences == nullptr && !reentered)
                {
                    reentered = true;
                    ctl::for_each_detached(
                        itemReferences,
                        [&](auto&)
                        {
                            ++reentrantReleasedEntries;
                        });
                }
            });

        VERIFY_IS_TRUE(reentered);
        VERIFY_IS_NULL(itemReferences.get());
        VERIFY_ARE_EQUAL(3, releasedEntries);
        VERIFY_ARE_EQUAL(0, reentrantReleasedEntries);
    }

    void LifetimeUnitTests::GarbageCollectionFinishesWhileObjectIsAsked()
    {
        ctl::ComPtr<DirectUI::WuxTracker> owner;
        wrl::ComPtr<DirectUI::ManagedTrackerTarget> control;

        THROW_IF_FAILED(ctl::ComObject<DirectUI::WuxTracker>::CreateInstance(owner.GetAddressOf()));
        THROW_IF_FAILED(wrl::MakeAndInitialize<DirectUI::ManagedTrackerTarget>(control.GetAddressOf()));
        THROW_IF_FAILED(owner->SetTrackerReference(control.Get()));

        // In an app, the C# side keeps the inner object reachable. Nothing does that here, so make it a root of its own.
        // Otherwise the collection below gives it up, and the control is never asked.
        control->GetInner()->SetReferenceTrackerPeg();

        // A new reference pegs the control until the first collection. Run that one now, so that the peg doesn't change
        // the count below.
        auto manager = ReferenceTrackerManager::GetNoRef();
        THROW_IF_FAILED(manager->ReferenceTrackingStarted());
        THROW_IF_FAILED(manager->ReferenceTrackingCompleted());

        // This asks the control too, so do it before the callback is set.
        wrl::ComPtr<IInspectable> expected;
        THROW_IF_FAILED(control.As(&expected));

        const ULONG referencesBefore = control->CountReferences();
        ULONG referencesWhileAsked = 0;
        control->ResetWasReleasedUnderLock();

        // A collection starts on another thread while the control is asked, and the control answers when the collection
        // is done. With the time limit the test fails, and doesn't hang, when the collection can't finish.
        std::thread collection;
        wil::unique_event_nothrow collectionDone;
        THROW_IF_FAILED(collectionDone.create());
        bool collectionFinished = false;
        bool wasLocked = true;

        auto endCollection = wil::scope_exit([&]()
        {
            control->SetNextQueryCallback(nullptr);
            if (collection.joinable())
            {
                collection.join();
            }
        });

        control->SetNextQueryCallback([&]()
        {
            wasLocked = AutoReentrantReferenceLock::IsEntered();
            referencesWhileAsked = control->CountReferences();
            collection = std::thread([&]()
            {
                THROW_IF_FAILED(manager->ReferenceTrackingStarted());
                THROW_IF_FAILED(manager->ReferenceTrackingCompleted());
                collectionDone.SetEvent();
            });
            collectionFinished = collectionDone.wait(10000);
        });

        ctl::ComPtr<IInspectable> reference;
        const bool hasReference = owner->TryGetSafeReference(&reference);
        const bool wasAsked = collection.joinable();
        endCollection.reset();

        VERIFY_IS_TRUE(wasAsked, L"The control is reachable, so it's asked.");
        VERIFY_IS_TRUE(collectionFinished, L"The garbage collection finishes while the control is asked.");
        VERIFY_IS_FALSE(wasLocked, L"The control is asked without the lock that the garbage collection needs.");
        VERIFY_IS_FALSE(control->WasReleasedUnderLock(), L"The control isn't released under the lock either.");

        // The collection in between didn't take the control away.
        VERIFY_IS_TRUE(hasReference);
        VERIFY_ARE_EQUAL(expected.Get(), reference.Get());

        reference.Reset();
        VERIFY_ARE_EQUAL(referencesBefore + 1, referencesWhileAsked, L"A reference keeps the control alive while it's asked.");
        VERIFY_ARE_EQUAL(referencesBefore, control->CountReferences(), L"That reference is gone afterwards.");
    }

    void LifetimeUnitTests::UnreachableObjectIsNotAsked()
    {
        ctl::ComPtr<DirectUI::WuxTracker> owner;
        wrl::ComPtr<DirectUI::ManagedTrackerTarget> control;

        THROW_IF_FAILED(ctl::ComObject<DirectUI::WuxTracker>::CreateInstance(owner.GetAddressOf()));
        THROW_IF_FAILED(wrl::MakeAndInitialize<DirectUI::ManagedTrackerTarget>(control.GetAddressOf()));
        THROW_IF_FAILED(owner->SetTrackerReference(control.Get()));

        // Nothing keeps the inner object reachable, so this collection gives it up.
        auto manager = ReferenceTrackerManager::GetNoRef();
        THROW_IF_FAILED(manager->ReferenceTrackingStarted());
        THROW_IF_FAILED(manager->ReferenceTrackingCompleted());
        VERIFY_IS_FALSE(control->GetInner()->IsReachable());

        bool wasAsked = false;
        control->SetNextQueryCallback([&]() { wasAsked = true; });
        const unsigned addRefsBefore = control->GetAddRefCount();

        ctl::ComPtr<IInspectable> reference;
        const bool hasReference = owner->TryGetSafeReference(&reference);

        const unsigned addRefsAfter = control->GetAddRefCount();
        control->SetNextQueryCallback(nullptr);

        VERIFY_IS_FALSE(hasReference);
        VERIFY_IS_NULL(reference.Get());
        VERIFY_IS_FALSE(wasAsked, L"The C# side may be gone, so the control isn't asked.");
        VERIFY_ARE_EQUAL(addRefsBefore, addRefsAfter, L"No reference is taken on it either.");
    }

    void LifetimeUnitTests::NativeObjectIsAskedWithoutExtraReference()
    {
        ctl::ComPtr<DirectUI::WuxTracker> owner;
        wrl::ComPtr<DirectUI::NativeTrackerOuter> control;

        THROW_IF_FAILED(ctl::ComObject<DirectUI::WuxTracker>::CreateInstance(owner.GetAddressOf()));
        THROW_IF_FAILED(wrl::MakeAndInitialize<DirectUI::NativeTrackerOuter>(control.GetAddressOf()));
        THROW_IF_FAILED(owner->SetTrackerReference(control.Get()));

        control->SetRejectQueries(true);
        const unsigned queriesBefore = control->GetQueryCount();
        const unsigned addRefsBefore = control->GetAddRefCount();

        ctl::ComPtr<IInspectable> reference;
        const bool hasReference = owner->TryGetSafeReference(&reference);

        const unsigned queriesAfter = control->GetQueryCount();
        const unsigned addRefsAfter = control->GetAddRefCount();
        control->SetRejectQueries(false);

        VERIFY_IS_FALSE(hasReference);
        VERIFY_IS_NULL(reference.Get());
        VERIFY_ARE_EQUAL(queriesBefore + 1, queriesAfter, L"The control is reachable, so it's asked once.");
        VERIFY_ARE_EQUAL(addRefsBefore, addRefsAfter, L"AddRef of the app's object isn't called under the lock.");
    }

    // Coordination between LockingTest and LockingTestGCThread
    wil::unique_event_nothrow m_lockingTestUIThreadEvent;
    wil::unique_event_nothrow m_lockingTestGCThreadEvent;
    boolean m_lockingTestSyncFlag;
    static DWORD WINAPI LockingTestGCThread(_In_  LPVOID );

    // Test the locking logic in AutoReentranceReferenceLock
    void LifetimeUnitTests::LockingTest()
    {
        auto manager = ReferenceTrackerManager::GetNoRef();

        // Synchronization events to coordinate between here and the GC thread
        // (Auto reset, not signaled).
        m_lockingTestUIThreadEvent.create();
        m_lockingTestGCThreadEvent.create();

        // Create some Xaml objects and some CCWs
        
        ctl::ComPtr<DirectUI::WuxTracker> tracker1;
        ctl::ComPtr<DirectUI::WuxTracker> tracker2;
        wrl::ComPtr<DirectUI::TrackerTarget> trackerTarget1;
        wrl::ComPtr<DirectUI::TrackerTarget> trackerTarget2;

        THROW_IF_FAILED(ctl::ComObject<DirectUI::WuxTracker>::CreateInstance(tracker1.GetAddressOf()));
        THROW_IF_FAILED(ctl::ComObject<DirectUI::WuxTracker>::CreateInstance(tracker2.GetAddressOf()));
        THROW_IF_FAILED(wrl::MakeAndInitialize<DirectUI::TrackerTarget>(trackerTarget1.GetAddressOf()));
        THROW_IF_FAILED(wrl::MakeAndInitialize<DirectUI::TrackerTarget>(trackerTarget2.GetAddressOf()));



        //Create a GC thread
        
        wil::unique_handle thread( CreateThread(NULL, 0, LockingTestGCThread, NULL, 0, NULL));
        if( thread == nullptr )
        {
            THROW_IF_FAILED(HRESULT_FROM_WIN32(GetLastError()));
        }
        if( !SetThreadPriority( thread.get(), THREAD_PRIORITY_BELOW_NORMAL ))
        {
            THROW_IF_FAILED(HRESULT_FROM_WIN32(GetLastError()));
        }


        // Allow the GC thread to *start* the GC, but then it will block until we're ready for it to finish.
        m_lockingTestGCThreadEvent.SetEvent();
        m_lockingTestUIThreadEvent.wait();


        // Now set the event to let it finish the GC.  It won't run exactly when we set the event, though, since it's lower 
        // priority thread.  We'll block on the tracker1->SetTrackerReference() call, which will then let the GC run.
        // The GC thread will verify that we're blocked by checking that m_lockingTestSyncFlag is false.
        // (All of this test the slim lock case in AutoReentrantReferenceLock.)
        
        m_lockingTestSyncFlag = false;
        m_lockingTestGCThreadEvent.SetEvent();
        THROW_IF_FAILED(tracker1->SetTrackerReference(trackerTarget1.Get())); // This will block until GC finishes
        m_lockingTestSyncFlag = true;


        // During that GC, since we hadn't created the reference to the trackerTarget1 at the *start* of GC,
        // it won't have been pegged by GC.  It will have been pegged once, though, during the
        // TrackerTarget.Set (all references are initially pegged).
        
        VERIFY_ARE_EQUAL(1, trackerTarget1->GetPegCount());

        
        // Now start a GC on this thread, but we'll let it finish on the GC thread.
        THROW_IF_FAILED(manager->ReferenceTrackingStarted());
        m_lockingTestGCThreadEvent.SetEvent(); // Let GC thread run

        // The GC thread will verify that this is still false when it runs, indicating
        // that we get blocked on the tracker2->SetTrackerReference call.
        m_lockingTestSyncFlag = false;
        
        // This will block until GC finishes
        // (This is testing the unique_event_nothrow case in AutoReentrantReferenceLock.)
        THROW_IF_FAILED(tracker2->SetTrackerReference(trackerTarget2.Get())); // This will block until GC finishes
        m_lockingTestSyncFlag = true;


        // The first tracker target should have been pegged again by GC.  The second tracker target
        // should have been pegged during TrackerTarget.Set().
        VERIFY_ARE_EQUAL(2, trackerTarget1->GetPegCount());
        VERIFY_ARE_EQUAL(1, trackerTarget2->GetPegCount());

        // Now run GC on this thread and both should be pegged
        THROW_IF_FAILED(manager->ReferenceTrackingStarted());
        THROW_IF_FAILED(manager->ReferenceTrackingCompleted());

        VERIFY_ARE_EQUAL(3, trackerTarget1->GetPegCount());
        VERIFY_ARE_EQUAL(2, trackerTarget2->GetPegCount());
        
    }

    // GC thread proc used during the LockingTest
    DWORD WINAPI LockingTestGCThread(_In_  LPVOID )
    {
        auto manager = ReferenceTrackerManager::GetNoRef();

        // Start a GC when the test (UI) thread permits it.
        m_lockingTestGCThreadEvent.wait();
        THROW_IF_FAILED(manager->ReferenceTrackingStarted());

        // Tell the UI thread that we've started, then wait.
        m_lockingTestUIThreadEvent.SetEvent();
        m_lockingTestGCThreadEvent.wait();

        // Make sure the UI thread is blocked, then complete the GC        
        VERIFY_IS_TRUE( !m_lockingTestSyncFlag );
        THROW_IF_FAILED(manager->ReferenceTrackingCompleted());

        // Let the UI thread run and wait for it to request GC again
        m_lockingTestGCThreadEvent.wait();

        // This time, the GC was started on the UI thread.  Again, make sure
        // the UI thread is blocked, then complete the GC
        VERIFY_IS_TRUE( !m_lockingTestSyncFlag );
        THROW_IF_FAILED(manager->ReferenceTrackingCompleted());

        return 0;
    }

    // In debug builds a UI thread records each tracker pointer it registers or unregisters while it holds its core's
    // reference lock. A thread that deletes an object off its UI thread holds the static lock while it takes those
    // reference locks, so recording a tracker pointer must not wait for the static lock.
    void LifetimeUnitTests::TrackerPtrBookkeepingDoesNotWaitForStaticLock()
    {
#if DBG
        wil::unique_event staticLockHeld(wil::EventOptions::ManualReset);
        wil::unique_event releaseStaticLock(wil::EventOptions::ManualReset);
        std::thread staticLockHolder([&]()
        {
            CStaticLock lock;
            staticLockHeld.SetEvent();
            releaseStaticLock.wait(30000);
        });
        auto releaseHolder = wil::scope_exit([&]()
        {
            releaseStaticLock.SetEvent();
            staticLockHolder.join();
        });
        VERIFY_IS_TRUE(staticLockHeld.wait(10000));

        BookkeepingTrackerPtr trackerPtr;
        wil::unique_event recorded(wil::EventOptions::ManualReset);
        std::thread recorder([&]()
        {
            ReferenceTrackerManager::RegisterTrackerPtr(&trackerPtr, m_dxamlCore);
            ReferenceTrackerManager::UnregisterTrackerPtr(&trackerPtr, m_dxamlCore);
            recorded.SetEvent();
        });
        const bool recordedWhileStaticLockHeld = recorded.wait(5000);

        // Let the recorder finish either way.
        releaseHolder.reset();
        recorder.join();
        VERIFY_IS_TRUE(recordedWhileStaticLockHeld, L"Recording a tracker pointer doesn't wait for the static lock.");
#else
        WEX::Logging::Log::Comment(L"Tracker pointers are recorded only in debug builds.");
#endif
    }




    
} } } } }



