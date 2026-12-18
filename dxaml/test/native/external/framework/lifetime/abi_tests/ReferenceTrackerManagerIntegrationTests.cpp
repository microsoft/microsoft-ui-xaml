// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ReferenceTrackerManagerIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <wrl.h>
#include <wil/resource.h>
#include <wil/result_macros.h>
#include <atomic>
#include <map>
#include <Microsoft.UI.Xaml.hosting.referencetracker.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace xc = ::Microsoft::UI::Xaml::Controls;
namespace wrl = ::Microsoft::WRL;

namespace {

    // Stands in for a managed tracker target (CCW): counts the tracker references XAML takes on it.
    class RtmTestTrackerTarget final
        : public wrl::RuntimeClass<wrl::RuntimeClassFlags<wrl::ClassicCom>, ::IReferenceTrackerTarget>
    {
    public:
        STDMETHODIMP_(ULONG) AddRefFromReferenceTracker() override
        {
            return ++m_trackerAddRefs - m_trackerReleases;
        }

        STDMETHODIMP_(ULONG) ReleaseFromReferenceTracker() override
        {
            return m_trackerAddRefs - ++m_trackerReleases;
        }

        STDMETHODIMP Peg() override { return S_OK; }
        STDMETHODIMP Unpeg() override { return S_OK; }

        std::atomic<ULONG> m_trackerAddRefs{ 0 };
        std::atomic<ULONG> m_trackerReleases{ 0 };
    };

    // Records how often each tracker target is reported by FindTrackerTargets walks.
    class RtmTestFindCallback final
        : public wrl::RuntimeClass<wrl::RuntimeClassFlags<wrl::ClassicCom>, ::IFindReferenceTargetsCallback>
    {
    public:
        STDMETHODIMP FoundTrackerTarget(_In_ ::IReferenceTrackerTarget* target) override
        {
            ++m_found[target];
            return S_OK;
        }

        ULONG CountFor(_In_ ::IReferenceTrackerTarget* target) const
        {
            auto it = m_found.find(target);
            return it == m_found.end() ? 0 : it->second;
        }

        size_t DistinctTargets() const { return m_found.size(); }

    private:
        std::map<::IReferenceTrackerTarget*, ULONG> m_found;
    };

    bool RtmSameObject(Platform::Object^ first, Platform::Object^ second)
    {
        wrl::ComPtr<IUnknown> firstIdentity;
        wrl::ComPtr<IUnknown> secondIdentity;
        return first && second &&
            SUCCEEDED(reinterpret_cast<IUnknown*>(first)->QueryInterface(IID_PPV_ARGS(&firstIdentity))) &&
            SUCCEEDED(reinterpret_cast<IUnknown*>(second)->QueryInterface(IID_PPV_ARGS(&secondIdentity))) &&
            firstIdentity.Get() == secondIdentity.Get();
    }

    // One tracker-source-held object owning a TrackerHandle to a fake tracker target.
    struct RtmTrackedObject
    {
        wrl::ComPtr<IUnknown> unknown;
        wrl::ComPtr<::IReferenceTracker> tracker;
        wrl::ComPtr<::ITrackerOwner> owner;
        ::TrackerHandle handle = nullptr;
        bool connected = false;
        ULONG sourceRefs = 0;

        HRESULT Attach(_In_ Platform::Object^ element, _In_ IUnknown* targetValue)
        {
            unknown = reinterpret_cast<IUnknown*>(element);
            RETURN_IF_FAILED(unknown.As(&tracker));
            RETURN_IF_FAILED(unknown.As(&owner));
            RETURN_IF_FAILED(owner->CreateTrackerHandle(&handle));
            RETURN_IF_FAILED(owner->SetTrackerValue(handle, targetValue));

            // Hold the object like a tracker runtime does, so that it is neither protected by the
            // create-time peg nor ref-count pegged: every COM reference is matched by a source reference.
            RETURN_IF_FAILED(tracker->ConnectFromTrackerSource());
            connected = true;
            unknown->AddRef();
            const ULONG comRefs = unknown->Release();
            for (ULONG i = 0; i < comRefs; i++)
            {
                RETURN_IF_FAILED(tracker->AddRefFromTrackerSource());
                sourceRefs++;
            }
            return S_OK;
        }

        // Non-throwing; runs on the UI thread after the tracking cycle has completed.
        HRESULT Detach()
        {
            HRESULT result = S_OK;
            for (; sourceRefs > 0; sourceRefs--)
            {
                const HRESULT hr = tracker->ReleaseFromTrackerSource();
                result = FAILED(result) ? result : hr;
            }
            if (connected)
            {
                const HRESULT hr = tracker->DisconnectFromTrackerSource();
                result = FAILED(result) ? result : hr;
                connected = false;
            }
            if (handle)
            {
                const HRESULT hr = owner->DeleteTrackerHandle(handle);
                result = FAILED(result) ? result : hr;
                handle = nullptr;
            }
            return result;
        }
    };
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Framework { namespace Lifetime {

    bool ReferenceTrackerManagerIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ReferenceTrackerManagerIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ReferenceTrackerManagerIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ReferenceTrackerManagerIntegrationTests::VerifyReferenceTrackerManagerQueryInterfaceContract()
    {
        TestCleanupWrapper cleanup;

        xc::Grid^ root = nullptr;
        RunOnUIThread([&]()
        {
            root = ref new xc::Grid();
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        struct
        {
            HRESULT trackerFromRoot = E_FAIL;
            HRESULT trackerFromButton = E_FAIL;
            HRESULT managerFromRoot = E_FAIL;
            HRESULT managerFromButton = E_FAIL;
            bool managersNonNull = false;
            bool sameManager = false;
            HRESULT qiManager = E_FAIL;
            bool qiManagerNonNull = false;
            bool qiManagerSameIdentity = false;
            HRESULT qiUnknown = E_FAIL;
            bool qiUnknownSameIdentity = false;
            HRESULT qiTracker = S_OK;
            bool qiTrackerNulled = false;
            HRESULT qiInspectable = S_OK;
            bool qiInspectableNulled = false;
            HRESULT started = E_FAIL;
            HRESULT completed = E_FAIL;
            bool rootParentKept = false;
        } r;

        RunOnUIThread([&]()
        {
            auto button = ref new xc::Button();
            wrl::ComPtr<::IReferenceTracker> rootTracker;
            wrl::ComPtr<::IReferenceTracker> buttonTracker;
            r.trackerFromRoot = reinterpret_cast<IUnknown*>(root)->QueryInterface(IID_PPV_ARGS(&rootTracker));
            r.trackerFromButton = reinterpret_cast<IUnknown*>(button)->QueryInterface(IID_PPV_ARGS(&buttonTracker));
            if (FAILED(r.trackerFromRoot) || FAILED(r.trackerFromButton))
            {
                return;
            }

            wrl::ComPtr<::IReferenceTrackerManager> managerA;
            wrl::ComPtr<::IReferenceTrackerManager> managerB;
            r.managerFromRoot = rootTracker->GetReferenceTrackerManager(&managerA);
            r.managerFromButton = buttonTracker->GetReferenceTrackerManager(&managerB);
            r.managersNonNull = managerA && managerB;
            if (!r.managersNonNull)
            {
                return;
            }

            wrl::ComPtr<IUnknown> identityA;
            wrl::ComPtr<IUnknown> identityB;
            if (FAILED(managerA.As(&identityA)) || FAILED(managerB.As(&identityB)))
            {
                return;
            }
            r.sameManager = identityA.Get() == identityB.Get();

            void* rawManager = reinterpret_cast<void*>(1);
            r.qiManager = managerB->QueryInterface(__uuidof(::IReferenceTrackerManager), &rawManager);
            wrl::ComPtr<::IReferenceTrackerManager> qiManager;
            if (SUCCEEDED(r.qiManager))
            {
                qiManager.Attach(static_cast<::IReferenceTrackerManager*>(rawManager));
            }
            r.qiManagerNonNull = qiManager != nullptr;
            wrl::ComPtr<IUnknown> qiManagerIdentity;
            if (qiManager && SUCCEEDED(qiManager.As(&qiManagerIdentity)))
            {
                r.qiManagerSameIdentity = qiManagerIdentity.Get() == identityA.Get();
            }

            void* rawUnknown = reinterpret_cast<void*>(1);
            r.qiUnknown = managerB->QueryInterface(__uuidof(IUnknown), &rawUnknown);
            if (SUCCEEDED(r.qiUnknown))
            {
                wrl::ComPtr<IUnknown> qiUnknown;
                qiUnknown.Attach(static_cast<IUnknown*>(rawUnknown));
                r.qiUnknownSameIdentity = qiUnknown.Get() == identityA.Get();
            }

            // Unsupported interfaces: COM requires E_NOINTERFACE and a null out pointer.
            void* rawTracker = reinterpret_cast<void*>(1);
            r.qiTracker = managerA->QueryInterface(__uuidof(::IReferenceTracker), &rawTracker);
            r.qiTrackerNulled = rawTracker == nullptr;
            if (SUCCEEDED(r.qiTracker) && rawTracker)
            {
                static_cast<IUnknown*>(rawTracker)->Release();
            }

            void* rawInspectable = reinterpret_cast<void*>(1);
            r.qiInspectable = managerA->QueryInterface(__uuidof(IInspectable), &rawInspectable);
            r.qiInspectableNulled = rawInspectable == nullptr;
            if (SUCCEEDED(r.qiInspectable) && rawInspectable)
            {
                static_cast<IUnknown*>(rawInspectable)->Release();
            }

            // Drop every other reference; the QI result alone must keep the manager usable.
            identityA.Reset();
            identityB.Reset();
            managerA.Reset();
            managerB.Reset();
            if (!qiManager)
            {
                return;
            }

            auto parentBefore = ::Microsoft::UI::Xaml::Media::VisualTreeHelper::GetParent(root);
            r.started = qiManager->ReferenceTrackingStarted();
            if (SUCCEEDED(r.started))
            {
                r.completed = qiManager->ReferenceTrackingCompleted();
            }
            auto parentAfter = ::Microsoft::UI::Xaml::Media::VisualTreeHelper::GetParent(root);
            r.rootParentKept = parentBefore != nullptr && RtmSameObject(parentBefore, parentAfter);
        });

        VERIFY_SUCCEEDED(r.trackerFromRoot);
        VERIFY_SUCCEEDED(r.trackerFromButton);
        VERIFY_SUCCEEDED(r.managerFromRoot);
        VERIFY_SUCCEEDED(r.managerFromButton);
        VERIFY_IS_TRUE(r.managersNonNull);
        VERIFY_IS_TRUE(r.sameManager, L"Every XAML object reports the one process-wide manager.");

        VERIFY_ARE_EQUAL(S_OK, r.qiManager);
        VERIFY_IS_TRUE(r.qiManagerNonNull);
        VERIFY_IS_TRUE(r.qiManagerSameIdentity);
        VERIFY_ARE_EQUAL(S_OK, r.qiUnknown);
        VERIFY_IS_TRUE(r.qiUnknownSameIdentity);

        VERIFY_ARE_EQUAL(E_NOINTERFACE, r.qiTracker);
        VERIFY_IS_TRUE(r.qiTrackerNulled);
        VERIFY_ARE_EQUAL(E_NOINTERFACE, r.qiInspectable);
        VERIFY_IS_TRUE(r.qiInspectableNulled);

        VERIFY_ARE_EQUAL(S_OK, r.started);
        VERIFY_ARE_EQUAL(S_OK, r.completed);
        VERIFY_IS_TRUE(r.rootParentKept, L"A tracking cycle must not detach the live tree.");
    }

    void ReferenceTrackerManagerIntegrationTests::VerifyFindWalkIdWrapStillReportsTargets()
    {
        TestCleanupWrapper cleanup;

        // The find-walk id is an unsigned short starting at 1 per cycle: walk A once (id 1), B for every
        // remaining id (2..65535), then A again, which wraps the id back to 1.
        constexpr ULONG c_walksOfB = 0xFFFF - 1;

        auto targetA = wrl::Make<RtmTestTrackerTarget>();
        auto targetB = wrl::Make<RtmTestTrackerTarget>();
        auto callback = wrl::Make<RtmTestFindCallback>();
        VERIFY_IS_NOT_NULL(targetA.Get());
        VERIFY_IS_NOT_NULL(targetB.Get());
        VERIFY_IS_NOT_NULL(callback.Get());
        ::IReferenceTrackerTarget* const rawTargetA = targetA.Get();
        ::IReferenceTrackerTarget* const rawTargetB = targetB.Get();

        struct
        {
            HRESULT setup = E_FAIL;
            ULONG sourceRefsA = 0;
            ULONG sourceRefsB = 0;
            HRESULT started = E_FAIL;
            HRESULT walks = E_FAIL;
            ULONG walksIssued = 0;
            HRESULT findCompleted = E_FAIL;
            HRESULT completed = E_FAIL;
            ULONG targetAAfterFirstWalk = 0;
            ULONG targetAAfterWalksOfB = 0;
            ULONG targetAFinal = 0;
            ULONG targetBFinal = 0;
            size_t distinctTargets = 0;
            ULONGLONG elapsedMs = 0;
            bool valueAKept = false;
            bool valueBKept = false;
            bool weakAResolves = false;
            bool weakBResolves = false;
            HRESULT teardown = E_FAIL;
        } r;

        RunOnUIThread([&]()
        {
            // Off-tree elements: in the live tree they would be pegged by the core roots and never find-walked.
            auto elementA = ref new xc::Border();
            auto elementB = ref new xc::Border();
            Platform::WeakReference weakA(elementA);
            Platform::WeakReference weakB(elementB);

            RtmTrackedObject a;
            RtmTrackedObject b;
            auto teardown = wil::scope_exit([&]()
            {
                const HRESULT hrA = a.Detach();
                const HRESULT hrB = b.Detach();
                r.teardown = FAILED(hrA) ? hrA : hrB;
            });

            r.setup = a.Attach(elementA, rawTargetA);
            if (SUCCEEDED(r.setup))
            {
                r.setup = b.Attach(elementB, rawTargetB);
            }
            r.sourceRefsA = a.sourceRefs;
            r.sourceRefsB = b.sourceRefs;
            if (FAILED(r.setup))
            {
                return;
            }

            wrl::ComPtr<::IReferenceTrackerManager> manager;
            r.started = a.tracker->GetReferenceTrackerManager(&manager);
            if (FAILED(r.started) || !manager)
            {
                return;
            }

            r.started = manager->ReferenceTrackingStarted();
            if (FAILED(r.started))
            {
                return;
            }
            {
                // Always end the cycle: it holds the process-wide tracking lock.
                auto completeCycle = wil::scope_exit([&]()
                {
                    r.completed = manager->ReferenceTrackingCompleted();
                });

                const ULONGLONG start = ::GetTickCount64();
                r.walks = a.tracker->FindTrackerTargets(callback.Get());
                r.walksIssued++;
                r.targetAAfterFirstWalk = callback->CountFor(rawTargetA);
                for (ULONG i = 0; i < c_walksOfB && SUCCEEDED(r.walks); i++)
                {
                    r.walks = b.tracker->FindTrackerTargets(callback.Get());
                    r.walksIssued++;
                }
                r.targetAAfterWalksOfB = callback->CountFor(rawTargetA);
                if (SUCCEEDED(r.walks))
                {
                    r.walks = a.tracker->FindTrackerTargets(callback.Get());
                    r.walksIssued++;
                }
                r.findCompleted = manager->FindTrackerTargetsCompleted(FALSE);
                r.elapsedMs = ::GetTickCount64() - start;
            }

            r.targetAFinal = callback->CountFor(rawTargetA);
            r.targetBFinal = callback->CountFor(rawTargetB);
            r.distinctTargets = callback->DistinctTargets();

            wrl::ComPtr<IUnknown> valueA;
            wrl::ComPtr<IUnknown> valueB;
            wrl::ComPtr<IUnknown> identityTargetA;
            wrl::ComPtr<IUnknown> identityTargetB;
            if (SUCCEEDED(targetA.As(&identityTargetA)) && SUCCEEDED(targetB.As(&identityTargetB)))
            {
                r.valueAKept = !!a.owner->TryGetSafeTrackerValue(a.handle, &valueA) && valueA.Get() == identityTargetA.Get();
                r.valueBKept = !!b.owner->TryGetSafeTrackerValue(b.handle, &valueB) && valueB.Get() == identityTargetB.Get();
            }
            r.weakAResolves = weakA.Resolve<xc::Border>() != nullptr;
            r.weakBResolves = weakB.Resolve<xc::Border>() != nullptr;
        });

        LOG_OUTPUT(L"Source refs A=%u B=%u, walks=%u in %llu ms; A first=%u, after B walks=%u, final=%u; B=%u; distinct=%zu",
            r.sourceRefsA, r.sourceRefsB, r.walksIssued, r.elapsedMs,
            r.targetAAfterFirstWalk, r.targetAAfterWalksOfB, r.targetAFinal, r.targetBFinal, r.distinctTargets);

        VERIFY_SUCCEEDED(r.setup);
        VERIFY_ARE_EQUAL(S_OK, r.started);
        VERIFY_ARE_EQUAL(S_OK, r.walks);
        VERIFY_ARE_EQUAL(c_walksOfB + 2, r.walksIssued);
        VERIFY_ARE_EQUAL(S_OK, r.findCompleted);
        VERIFY_ARE_EQUAL(S_OK, r.completed);

        VERIFY_ARE_EQUAL(1u, r.targetAAfterFirstWalk, L"The first walk of A reports its target.");
        VERIFY_ARE_EQUAL(1u, r.targetAAfterWalksOfB, L"Walking B never reports A's target.");
        VERIFY_ARE_EQUAL(2u, r.targetAFinal, L"After the id wraps, A is walked again although it was last walked with id 1.");
        VERIFY_ARE_EQUAL(c_walksOfB, r.targetBFinal, L"Each walk of B reports its target exactly once.");
        VERIFY_ARE_EQUAL(static_cast<size_t>(2), r.distinctTargets);

        VERIFY_IS_TRUE(r.valueAKept);
        VERIFY_IS_TRUE(r.valueBKept);
        VERIFY_IS_TRUE(r.weakAResolves, L"Objects held by a tracker source stay connected after the cycle.");
        VERIFY_IS_TRUE(r.weakBResolves);

        // Deleting the handles hands back the single tracker reference each target received.
        VERIFY_SUCCEEDED(r.teardown);
        VERIFY_ARE_EQUAL(1u, targetA->m_trackerAddRefs.load());
        VERIFY_ARE_EQUAL(1u, targetA->m_trackerReleases.load());
        VERIFY_ARE_EQUAL(1u, targetB->m_trackerAddRefs.load());
        VERIFY_ARE_EQUAL(1u, targetB->m_trackerReleases.load());
    }

} } } } } }
