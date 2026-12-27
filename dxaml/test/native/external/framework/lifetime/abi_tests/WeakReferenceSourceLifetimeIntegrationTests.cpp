// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "WeakReferenceSourceLifetimeIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <IslandCoreTestHelpers.h>
#include <Microsoft.UI.Xaml.hosting.referencetracker.h>

using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using namespace IslandCoreTestHelpers;

namespace {

    IUnknown* AsUnknown(Platform::Object^ value)
    {
        return reinterpret_cast<IUnknown*>(value);
    }

    // Reads a handle through TryGetSafeTrackerValue and reports whether it returned TRUE with 'expected' (or null).
    bool HoldsValue(_In_ ::ITrackerOwner* owner, ::TrackerHandle handle, _In_opt_ IUnknown* expected)
    {
        Microsoft::WRL::ComPtr<IUnknown> value;
        if (!owner->TryGetSafeTrackerValue(handle, &value))
        {
            return false;
        }
        return expected ? SameObject(value.Get(), expected) : value == nullptr;
    }

    struct RejectedRead
    {
        BOOLEAN result = TRUE;
        bool valueNulled = false;
    };

    // An invalid TryGetSafeTrackerValue call; 'sentinel' is never released through the out pointer.
    RejectedRead TryGetWithSentinel(_In_ ::ITrackerOwner* owner, ::TrackerHandle handle, _In_ IUnknown* sentinel)
    {
        IUnknown* value = sentinel;
        RejectedRead read;
        read.result = owner->TryGetSafeTrackerValue(handle, &value);
        read.valueNulled = value == nullptr;
        return read;
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Framework { namespace Lifetime {

    bool WeakReferenceSourceLifetimeIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool WeakReferenceSourceLifetimeIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool WeakReferenceSourceLifetimeIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void WeakReferenceSourceLifetimeIntegrationTests::VerifyPegFromTrackerSourceDoesNotRootObject()
    {
        TestCleanupWrapper cleanup;

        Grid^ root = nullptr;
        Button^ button = nullptr;
        auto release = ReleaseOnUIThreadNoThrow([&]() { root = nullptr; button = nullptr; });


        RunOnUIThread([&]()
        {
            root = ref new Grid();
            button = ref new Button();
            root->Children->Append(button);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        struct
        {
            HRESULT qiOffTree = E_FAIL;
            HRESULT qiInTree = E_FAIL;
            HRESULT pegs[4] = { E_FAIL, E_FAIL, E_FAIL, E_FAIL };
            HRESULT manager = E_FAIL;
            HRESULT started = E_FAIL;
            HRESULT completed = E_FAIL;
            bool borderAliveWhileHeld = false;
            bool buttonParentKept = false;
            bool borderCollected = false;
            bool buttonCollected = false;
        } r;
        Platform::WeakReference weakButton;

        RunOnUIThread([&]()
        {
            auto border = ref new Border();
            Platform::WeakReference weakBorder(border);
            weakButton = Platform::WeakReference(button);

            Microsoft::WRL::ComPtr<::IReferenceTracker> borderTracker;
            Microsoft::WRL::ComPtr<::IReferenceTracker> buttonTracker;
            r.qiOffTree = AsUnknown(border)->QueryInterface(IID_PPV_ARGS(&borderTracker));
            r.qiInTree = AsUnknown(button)->QueryInterface(IID_PPV_ARGS(&buttonTracker));
            if (FAILED(r.qiOffTree) || FAILED(r.qiInTree))
            {
                return;
            }

            // The CLR pegs an object it returns as an out argument; it can be pegged again before the next cycle.
            r.pegs[0] = borderTracker->PegFromTrackerSource();
            r.pegs[1] = borderTracker->PegFromTrackerSource();
            r.pegs[2] = buttonTracker->PegFromTrackerSource();
            r.pegs[3] = buttonTracker->PegFromTrackerSource();
            r.buttonParentKept = SameObject(AsUnknown(Media::VisualTreeHelper::GetParent(button)), AsUnknown(root));

            // There is no un-peg call, so a tracker-source peg can last at most until the source's next tracking cycle.
            Microsoft::WRL::ComPtr<::IReferenceTrackerManager> manager;
            r.manager = borderTracker->GetReferenceTrackerManager(&manager);
            if (SUCCEEDED(r.manager) && manager)
            {
                r.started = manager->ReferenceTrackingStarted();
                if (SUCCEEDED(r.started))
                {
                    r.completed = manager->ReferenceTrackingCompleted();
                }
            }

            r.borderAliveWhileHeld = weakBorder.Resolve<Border>() != nullptr;
            borderTracker.Reset();
            buttonTracker.Reset();
            border = nullptr;
            r.borderCollected = weakBorder.Resolve<Border>() == nullptr;

            root->Children->Clear();
            button = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            r.buttonCollected = weakButton.Resolve<Button>() == nullptr;
        });

        VERIFY_ARE_EQUAL(S_OK, r.qiOffTree);
        VERIFY_ARE_EQUAL(S_OK, r.qiInTree);
        for (const HRESULT peg : r.pegs)
        {
            VERIFY_ARE_EQUAL(S_OK, peg);
        }
        VERIFY_IS_TRUE(r.buttonParentKept, L"Pegging does not detach an element from the tree.");
        VERIFY_ARE_EQUAL(S_OK, r.manager);
        VERIFY_ARE_EQUAL(S_OK, r.started);
        VERIFY_ARE_EQUAL(S_OK, r.completed);
        VERIFY_IS_TRUE(r.borderAliveWhileHeld);
        VERIFY_IS_TRUE(r.borderCollected, L"The pegged off-tree element is destroyed once its references are released.");
        VERIFY_IS_TRUE(r.buttonCollected, L"The pegged element is destroyed once removed from the tree and released.");
    }

    void WeakReferenceSourceLifetimeIntegrationTests::VerifyTryGetSafeTrackerValueRejectsInvalidArguments()
    {
        TestCleanupWrapper cleanup;

        struct
        {
            HRESULT qi = E_FAIL;
            HRESULT create = E_FAIL;
            HRESULT set = E_FAIL;
            BOOLEAN nullOut = TRUE;
            RejectedRead nullHandle;
            RejectedRead foreignWithoutHandles;
            HRESULT foreignSetWithoutHandles = S_OK;
            HRESULT foreignDeleteWithoutHandles = S_OK;
            HRESULT foreignCreate = E_FAIL;
            HRESULT foreignOwnSet = E_FAIL;
            RejectedRead foreignWithHandles;
            HRESULT foreignSetWithHandles = S_OK;
            HRESULT foreignDeleteWithHandles = S_OK;
            bool foreignOwnValueKept = false;
            bool ownerValueKept = false;
            HRESULT clear = E_FAIL;
            bool ownerValueCleared = false;
            bool valueCollected = false;
            HRESULT deleteOwner = E_FAIL;
            HRESULT deleteForeign = E_FAIL;
        } r;

        RunOnUIThread([&]()
        {
            auto ownerElement = ref new Border();
            auto foreignElement = ref new Border();
            auto value = ref new Button();
            auto foreignValue = ref new Button();
            Platform::WeakReference weakValue(value);

            Microsoft::WRL::ComPtr<::ITrackerOwner> owner;
            Microsoft::WRL::ComPtr<::ITrackerOwner> foreign;
            ::TrackerHandle handle = nullptr;
            ::TrackerHandle foreignHandle = nullptr;
            auto deleteHandles = wil::scope_exit([&]()
            {
                if (handle)
                {
                    (void)owner->DeleteTrackerHandle(handle);
                }
                if (foreignHandle)
                {
                    (void)foreign->DeleteTrackerHandle(foreignHandle);
                }
            });

            r.qi = AsUnknown(ownerElement)->QueryInterface(IID_PPV_ARGS(&owner));
            if (SUCCEEDED(r.qi))
            {
                r.qi = AsUnknown(foreignElement)->QueryInterface(IID_PPV_ARGS(&foreign));
            }
            if (FAILED(r.qi))
            {
                return;
            }
            r.create = owner->CreateTrackerHandle(&handle);
            if (FAILED(r.create) || !handle)
            {
                return;
            }
            r.set = owner->SetTrackerValue(handle, AsUnknown(value));

            IUnknown* const sentinel = AsUnknown(foreignElement);
            r.nullOut = owner->TryGetSafeTrackerValue(handle, nullptr);
            r.nullHandle = TryGetWithSentinel(owner.Get(), nullptr, sentinel);

            // The foreign object has no tracker handles yet.
            r.foreignWithoutHandles = TryGetWithSentinel(foreign.Get(), handle, sentinel);
            r.foreignSetWithoutHandles = foreign->SetTrackerValue(handle, AsUnknown(foreignValue));
            r.foreignDeleteWithoutHandles = foreign->DeleteTrackerHandle(handle);

            // The foreign object owns a handle of its own, but not the owner's.
            r.foreignCreate = foreign->CreateTrackerHandle(&foreignHandle);
            if (FAILED(r.foreignCreate) || !foreignHandle)
            {
                return;
            }
            r.foreignOwnSet = foreign->SetTrackerValue(foreignHandle, AsUnknown(foreignValue));
            r.foreignWithHandles = TryGetWithSentinel(foreign.Get(), handle, sentinel);
            r.foreignSetWithHandles = foreign->SetTrackerValue(handle, nullptr);
            r.foreignDeleteWithHandles = foreign->DeleteTrackerHandle(handle);
            r.foreignOwnValueKept = HoldsValue(foreign.Get(), foreignHandle, AsUnknown(foreignValue));

            r.ownerValueKept = HoldsValue(owner.Get(), handle, AsUnknown(value));
            r.clear = owner->SetTrackerValue(handle, nullptr);
            r.ownerValueCleared = HoldsValue(owner.Get(), handle, nullptr);
            value = nullptr;
            r.valueCollected = weakValue.Resolve<Button>() == nullptr;

            r.deleteOwner = owner->DeleteTrackerHandle(handle);
            handle = nullptr;
            r.deleteForeign = foreign->DeleteTrackerHandle(foreignHandle);
            foreignHandle = nullptr;
        });

        VERIFY_ARE_EQUAL(S_OK, r.qi);
        VERIFY_ARE_EQUAL(S_OK, r.create);
        VERIFY_ARE_EQUAL(S_OK, r.set);

        VERIFY_IS_FALSE(r.nullOut, L"A null out pointer is rejected.");
        VERIFY_IS_FALSE(r.nullHandle.result, L"A null handle is rejected.");
        VERIFY_IS_TRUE(r.nullHandle.valueNulled, L"A rejected read returns a null value.");

        VERIFY_IS_FALSE(r.foreignWithoutHandles.result, L"Another object cannot read the owner's handle.");
        VERIFY_IS_TRUE(r.foreignWithoutHandles.valueNulled);
        VERIFY_IS_TRUE(FAILED(r.foreignSetWithoutHandles), L"Another object cannot write the owner's handle.");
        VERIFY_IS_TRUE(FAILED(r.foreignDeleteWithoutHandles), L"Another object cannot delete the owner's handle.");

        VERIFY_ARE_EQUAL(S_OK, r.foreignCreate);
        VERIFY_ARE_EQUAL(S_OK, r.foreignOwnSet);
        VERIFY_IS_FALSE(r.foreignWithHandles.result, L"Owning other handles does not grant access to the owner's handle.");
        VERIFY_IS_TRUE(r.foreignWithHandles.valueNulled);
        VERIFY_IS_TRUE(FAILED(r.foreignSetWithHandles));
        VERIFY_IS_TRUE(FAILED(r.foreignDeleteWithHandles));
        VERIFY_IS_TRUE(r.foreignOwnValueKept, L"The foreign object's own handle still works.");

        VERIFY_IS_TRUE(r.ownerValueKept, L"The rejected calls left the owner's handle and value intact.");
        VERIFY_ARE_EQUAL(S_OK, r.clear);
        VERIFY_IS_TRUE(r.ownerValueCleared, L"A cleared handle reads back TRUE with a null value.");
        VERIFY_IS_TRUE(r.valueCollected, L"The cleared handle no longer keeps its old value alive.");
        VERIFY_ARE_EQUAL(S_OK, r.deleteOwner);
        VERIFY_ARE_EQUAL(S_OK, r.deleteForeign);
    }

    void WeakReferenceSourceLifetimeIntegrationTests::VerifyTrackerOwnerRejectsCallsOffUIThread()
    {
        TestCleanupWrapper cleanup;

        Border^ element = nullptr;
        Button^ value = nullptr;
        Microsoft::WRL::ComPtr<::ITrackerOwner> owner;
        ::TrackerHandle handle = nullptr;
        ::TrackerHandle offThreadHandle = nullptr;
        auto release = ReleaseOnUIThreadNoThrow([&]()
        {
            if (owner && handle)
            {
                (void)owner->DeleteTrackerHandle(handle);
            }
            if (owner && offThreadHandle)
            {
                (void)owner->DeleteTrackerHandle(offThreadHandle);
            }
            owner.Reset();
            element = nullptr;
            value = nullptr;
        });

        HRESULT qi = E_FAIL;
        HRESULT create = E_FAIL;
        HRESULT set = E_FAIL;
        bool readOnUIThread = false;
        RunOnUIThread([&]()
        {
            element = ref new Border();
            value = ref new Button();
            qi = AsUnknown(element)->QueryInterface(IID_PPV_ARGS(&owner));
            if (FAILED(qi))
            {
                return;
            }
            create = owner->CreateTrackerHandle(&handle);
            if (FAILED(create) || !handle)
            {
                return;
            }
            set = owner->SetTrackerValue(handle, AsUnknown(value));
            readOnUIThread = HoldsValue(owner.Get(), handle, AsUnknown(value));
        });
        VERIFY_ARE_EQUAL(S_OK, qi);
        VERIFY_ARE_EQUAL(S_OK, create);
        VERIFY_IS_NOT_NULL(handle);
        VERIFY_ARE_EQUAL(S_OK, set);
        VERIFY_IS_TRUE(readOnUIThread);

        // The test thread is not the element's UI thread.
        IUnknown* offThreadValue = AsUnknown(value);
        VERIFY_IS_FALSE(owner->TryGetSafeTrackerValue(handle, &offThreadValue));
        VERIFY_IS_NULL(offThreadValue, L"A rejected read returns a null value.");
        VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, owner->SetTrackerValue(handle, nullptr));
        VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, owner->CreateTrackerHandle(&offThreadHandle));
        VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, owner->DeleteTrackerHandle(handle));

        bool valueKept = false;
        HRESULT deleted = E_FAIL;
        RunOnUIThread([&]()
        {
            valueKept = HoldsValue(owner.Get(), handle, AsUnknown(value));
            deleted = owner->DeleteTrackerHandle(handle);
            if (SUCCEEDED(deleted))
            {
                handle = nullptr;
            }
        });
        VERIFY_IS_TRUE(valueKept, L"The off-thread clear and delete did not change the handle.");
        VERIFY_ARE_EQUAL(S_OK, deleted);
    }

} } } } } }
