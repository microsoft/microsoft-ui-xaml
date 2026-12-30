// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <ComObject.h>
#include <WeakReferenceSource.h>
#include <TrackerPtr.h>

#include <functional>
#include <utility>

namespace DirectUI
{
    class WuxTracker
        : public ctl::WeakReferenceSource
    {
    public:

        void OnReferenceTrackerWalk(INT walkType) override { m_gotWalked = true; __super::OnReferenceTrackerWalk(walkType); }

        HRESULT SetTrackerReference(IInspectable* value) { SetPtrValue(m_trackerReference, value); return S_OK; }
        bool TryGetSafeReference(const ctl::Internal::ComPtrRef<ctl::ComPtr<IInspectable>>& safeReference) const
        {
            return m_trackerReference.TryGetSafeReference(safeReference);
        }

        bool GotWalked() const { return m_gotWalked; }
        void ResetGotWalked() { m_gotWalked = false; }

    private:
        TrackerPtr<IInspectable> m_trackerReference;
        bool m_gotWalked = false;
    };

    // Represents a CCW.
    class TrackerTarget
        : public Microsoft::WRL::RuntimeClass<
            Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::WinRtClassicComMix>,
            IReferenceTrackerTarget>
    {
    public:

        // IReferenceTrackerTarget
        ULONG STDMETHODCALLTYPE AddRefFromReferenceTracker() override { return AddRef(); }
        ULONG STDMETHODCALLTYPE ReleaseFromReferenceTracker() override { return Release(); }
        HRESULT STDMETHODCALLTYPE Peg() override { ++m_pegCount; return S_OK; }
        HRESULT STDMETHODCALLTYPE Unpeg() override { ++m_unpegCount; return S_OK; }

        unsigned GetPegCount() const { return m_pegCount; }
        unsigned GetUnpegCount() const { return m_unpegCount; }

    private:
        unsigned m_pegCount = 0;
        unsigned m_unpegCount = 0;
    };

    // Represents a CCW that also implements IReferenceTrackerInternal.
    class ReferenceTrackerTarget
        : public Microsoft::WRL::RuntimeClass<
        Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::WinRtClassicComMix>,
        IReferenceTrackerTarget,
        Microsoft::WRL::ComposableBase<IInspectable >>
    {
    public:

        _Check_return_ HRESULT RuntimeClassInitialize()
        {
            ctl::ComPtr<WuxTracker> inner;
            IFC_RETURN(ctl::ComObject<WuxTracker>::CreateInstance(this, inner.GetAddressOf()));

            Microsoft::WRL::ComPtr<IInspectable> nonDelegatingInner;
            nonDelegatingInner.Attach(reinterpret_cast<IInspectable*>(static_cast<ctl::ComBase*>(inner.Get())->AsNonDelegatingInspectable()));
            IFC_RETURN(SetComposableBasePointers(nonDelegatingInner.Get()));

            // Don't release the inner object's reference, or else the object will get destroyed.
            m_inner = inner.Detach();

            return S_OK;
        }

        // IReferenceTrackerTarget
        ULONG STDMETHODCALLTYPE AddRefFromReferenceTracker() override { return AddRef(); }
        ULONG STDMETHODCALLTYPE ReleaseFromReferenceTracker() override { return Release(); }
        HRESULT STDMETHODCALLTYPE Peg() override { ++m_pegCount; return S_OK; }
        HRESULT STDMETHODCALLTYPE Unpeg() override { ++m_unpegCount; return S_OK; }

        ctl::ComPtr<WuxTracker> GetInner() const { return m_inner; }
        unsigned GetPegCount() const { return m_pegCount; }
        unsigned GetUnpegCount() const { return m_unpegCount; }

    private:
        unsigned m_pegCount = 0;
        unsigned m_unpegCount = 0;
        WuxTracker* m_inner = nullptr; // PREfast C26495 - initialize member
    };

    // Represents a control written in C#. It answers QueryInterface in managed code, and the callback stands for what
    // happens there. Release can be managed code too, so it must not be called under the lock.
    class ManagedTrackerTarget
        : public ReferenceTrackerTarget
    {
    public:

        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, _Outptr_result_nullonfailure_ void** ppvObject) override
        {
            if (auto callback = std::exchange(m_nextQueryCallback, nullptr))
            {
                callback();
            }

            return ReferenceTrackerTarget::QueryInterface(riid, ppvObject);
        }

        ULONG STDMETHODCALLTYPE AddRef() override
        {
            ++m_addRefCount;
            return ReferenceTrackerTarget::AddRef();
        }

        ULONG STDMETHODCALLTYPE Release() override
        {
            if (AutoReentrantReferenceLock::IsEntered())
            {
                m_wasReleasedUnderLock = true;
            }

            return ReferenceTrackerTarget::Release();
        }

        void SetNextQueryCallback(std::function<void()> callback) { m_nextQueryCallback = std::move(callback); }

        bool WasReleasedUnderLock() const { return m_wasReleasedUnderLock; }
        void ResetWasReleasedUnderLock() { m_wasReleasedUnderLock = false; }

        unsigned GetAddRefCount() const { return m_addRefCount; }

        ULONG CountReferences()
        {
            AddRef();
            return ReferenceTrackerTarget::Release();
        }

    private:
        std::function<void()> m_nextQueryCallback;
        unsigned m_addRefCount = 0;
        bool m_wasReleasedUnderLock = false;
    };

    // Represents a control written in C++: it isn't an IReferenceTrackerTarget. It can also turn down every interface.
    class NativeTrackerOuter
        : public ReferenceTrackerTarget
    {
    public:

        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, _Outptr_result_nullonfailure_ void** ppvObject) override
        {
            ++m_queryCount;
            if (m_rejectQueries || InlineIsEqualGUID(riid, __uuidof(IReferenceTrackerTarget)))
            {
                *ppvObject = nullptr;
                return E_NOINTERFACE;
            }

            return ReferenceTrackerTarget::QueryInterface(riid, ppvObject);
        }

        ULONG STDMETHODCALLTYPE AddRef() override
        {
            ++m_addRefCount;
            return ReferenceTrackerTarget::AddRef();
        }

        void SetRejectQueries(bool rejectQueries) { m_rejectQueries = rejectQueries; }

        unsigned GetQueryCount() const { return m_queryCount; }
        unsigned GetAddRefCount() const { return m_addRefCount; }

    private:
        unsigned m_queryCount = 0;
        unsigned m_addRefCount = 0;
        bool m_rejectQueries = false;
    };

}