// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "tracker_ref.h"

#include <winrt\Microsoft.UI.Xaml.h>

// This type is a helper to make ReferenceTracker work with winrt::implements intead of a concrete implementation type
template <typename D, typename WinRTClassType, template <typename, typename ...> class ImplT, typename ... I>
struct reference_tracker_implements : 
    public ImplT<D, WinRTClassType, I ..., winrt::composable, winrt::composing>
{
    using class_type = typename WinRTClassType;

    reference_tracker_implements()
    {
    }
};

template <typename WinRTClassType>
struct reference_tracker_implements_t
{
    template <typename D, typename ... I>
    using type = reference_tracker_implements<D, WinRTClassType, winrt::implements, I ...>;
};

template <typename WinRTClassType, template <typename, typename ...> class ImplT>
struct reference_tracker_custom_implements_t
{
    template <typename D, typename ... I>
    using type = reference_tracker_implements<D, WinRTClassType, ImplT, I ...>;
};

// Id of an exited UI thread while one of its objects is destroyed on the current thread (see
// ReferenceTracker::DeleteInstanceOnUIThread). Meanwhile the other objects of that thread accept calls
// from the current thread, so the destructor can still unhook and release them.
inline thread_local DWORD s_exitedOwningThreadId{};

template <typename D, template <typename, typename ...> class ImplT, typename ... I>
struct ReferenceTracker : public ImplT<D, I ..., ::IReferenceTrackerExtension>, public ITrackerHandleManager
{
    using impl_type = typename ImplT<D, I ..., ::IReferenceTrackerExtension>;

    template <typename... Args>
    ReferenceTracker(Args&&... args) : impl_type(std::forward<Args>(args) ...)
    {
        m_owningThreadId = ::GetCurrentThreadId();
        m_dispatcherQueue = winrt::DispatcherQueue::GetForCurrentThread();

        EnsureReferenceTrackerInterfaces();
    }

    void abi_enter()
    {
        CheckThread();
    }


    bool IsOnThread()
    {
        return ::GetCurrentThreadId() == m_owningThreadId || m_owningThreadId == s_exitedOwningThreadId;
    }

    void CheckThread()
    {
        if (!IsOnThread())
        {
            throw winrt::hresult_wrong_thread();
        }
    }

    template <typename BaseType>
    auto GetBase()
    {
        return this->m_inner.as<BaseType>();
    }

    // Generally callers should use This(), but inner is a non-delegating inspectable so
    // it is necessary to use for calling through to base methods in Override situations.
    winrt::IInspectable GetInner()
    {
        return this->m_inner;
    }

    int32_t __stdcall NonDelegatingQueryInterface(winrt::guid const& riid, void** value) noexcept
    {
        // In order for the reference tracking mechanism to work, we actually need to hand out XAML's
        // implementation of IWeakReferenceSource. However there are some bugs on RS2 where XAML calls
        // back out to the outer during initialization for IWeakReferenceSource and so our m_inner is null.
        // In that case we allow our "self" implementation to leak out (if we returned null, XAML would crash).
        if (InlineIsEqualGUID(riid, __uuidof(::IWeakReferenceSource)) && this->m_inner)
        {
            return winrt::get_unknown(this->m_inner)->QueryInterface(riid, value);
        }
        else
        {
            // We only implement IReferenceTrackerExtension if we're not composed (subclassed)
            // by another class; this interface has to be implemented by the controlling unknown,
            // because that's the object that controls the ref count.  Implementing this interface
            // communicates that you return valid ref counts from Release().
            if (InlineIsEqualGUID(riid, __uuidof(::IReferenceTrackerExtension)) && !this->outer())
            {
                *value = static_cast<::IReferenceTrackerExtension*>(this);
                static_cast<IUnknown*>(*value)->AddRef();
            }
            else
            {               
                return impl_type::NonDelegatingQueryInterface(riid, value);
            }
        }

        return S_OK;
    }

    // TODO: Remove once CppWinRT always calls shim for NonDelegatingAddRef/Release

    // TEMP-BEGIN

    HRESULT __stdcall QueryInterface(GUID const& id_abi, void** object) noexcept
    {
        auto& id = reinterpret_cast<winrt::guid const&>(id_abi);
        if (this->outer())
        {
            return this->outer()->QueryInterface(id, object);
        }

        return NonDelegatingQueryInterface(id, object);
    }

    // TEMP-END    
    
    static void final_release(std::unique_ptr<D>&& self)
    {
        DeleteInstanceOnUIThread(std::move(self));
    }

    // Post final release to the UI thread when invoked off-thread. If we're already on the UI thread
    // (or have no DispatcherQueue), add a non-delegating safety ref and destroy synchronously. If the
    // UI thread has shut down its DispatcherQueue and exited, nothing can run there any more, so destroy
    // synchronously on this thread too.
    static void DeleteInstanceOnUIThread(std::unique_ptr<D>&& self) noexcept
    {
        bool queued = false;
        DWORD exitedOwningThreadId{};
        
        // See if we're on the UI thread
        if(!self->IsOnThread())
        {
            // We're not on the UI thread
            if(auto dispatcherQueue = static_cast<ReferenceTracker<D, ImplT, I...>*>(self.get())->m_dispatcherQueue)
            {
                // Transfer the single non-delegating ref restored by root_implements::subtract_reference()
                // to the UI-thread callback instead of adding a safety ref and deleting unconditionally.
                // If a native caller resolves a projected weak reference (backed by m_inner) before the
                // callback runs, NonDelegatingRelease() drops only this queued ref and keeps the reacquired
                // owner alive. Otherwise it drops the refcount to 0 on the UI thread and re-enters
                // final_release() on-thread, where the non-delegating safety ref is added before delete.
                D* const rawInstance = self.get();
                auto handler = winrt::DispatcherQueueHandler(
                    [instance = rawInstance]()
                {
                    static_cast<ReferenceTracker*>(instance)->NonDelegatingRelease();
                });
                self.release();

                if (dispatcherQueue.TryEnqueue(handler))
                {
                    queued = true;
                }
                else
                {
                    // TryEnqueue fails once the DispatcherQueue has shut down, and then the handler never runs.
                    const DWORD owningThreadId = static_cast<ReferenceTracker*>(rawInstance)->m_owningThreadId;
                    if (IsThreadRunning(owningThreadId))
                    {
                        // The UI thread may still use the objects this one references (it may be finishing its
                        // shutdown, or the process may be exiting), so destroying it here could race with that
                        // thread. Keep it alive.
                        return;
                    }

                    // The reference the handler was given is still ours. Take it back and destroy here.
                    self.reset(rawInstance);
                    exitedOwningThreadId = owningThreadId;
                }
            }
            else
            {
                // We expect to always have a dispatcherQueue.  If m_dispatcherQueue is null here,
                // it may be that "self" is in the middle of getting cleaned up, and its dtor has
                // already run.
                MUX_ASSERT(FALSE);
            }
        }

        if (!queued)
        {
            // Add an extra non-delegating ref to prevent double deletion during destruction:
            // while final delete runs on the UI thread, a ReferenceTracker walk may call
            // AddRef/Release (see ComposingTrackerExtensionWrapper::GetActualRefCount).
            // C++/WinRT's root_implements::subtract_reference() restores m_references to 1,
            // but ~root_implements() decrements it back to 0, so we need one extra ref here.
            // Use NonDelegatingAddRef() rather than AddRef(): when this ReferenceTracker is the
            // inner of a composed (e.g. C#-derived) object, this->outer() is already being torn
            // down and calling AddRef() would delegate to the dying outer CCW.
            static_cast<ReferenceTracker*>(self.get())->NonDelegatingAddRef();

            if (exitedOwningThreadId)
            {
                const DWORD previousExitedOwningThreadId = std::exchange(s_exitedOwningThreadId, exitedOwningThreadId);
                self.reset();
                s_exitedOwningThreadId = previousExitedOwningThreadId;
            }
            else
            {
                self.reset();
            }
        }
    }

    void EnsureReferenceTrackerInterfaces()
    {
        // Should be called once after the object is initialized.
#if DBG
        MUX_ASSERT_NOASSUME(!m_wasEnsureCalled);
#endif
        if (!this->m_inner) // We need to derive from DependencyObject. Do so if it didn't happen yet.
        {
#pragma warning(push)
#pragma warning(disable : 26444) // Disable es.84, there is sometimes a return value that needs to be assigned and ignored
            // Internally derive from DependencyObject to get ReferenceTracker behavior.
            winrt::impl::call_factory<winrt::DependencyObject, winrt::IDependencyObjectFactory>([&](auto&& f) { f.CreateInstance(*this, this->m_inner); });
            //winrt::get_activation_factory<winrt::DependencyObject, winrt::IDependencyObjectFactory>().CreateInstance(*this, this->m_inner);
#pragma warning(pop)
        }
        if (this->m_inner)
        {
            if (auto trackerOwnerInner = this->m_inner.try_as<::ITrackerOwner>()) // Only exists on RS2+
            {
                m_trackerOwnerInnerNoRef = static_cast<::ITrackerOwner*>(winrt::get_abi(trackerOwnerInner));
            }
        }

#if DBG
        m_wasEnsureCalled = true;
#endif
    }

    winrt::DispatcherQueue m_dispatcherQueue{ nullptr };

private:
    static bool IsThreadRunning(DWORD threadId) noexcept
    {
        const winrt::handle thread{ ::OpenThread(SYNCHRONIZE, FALSE, threadId) };
        return thread && ::WaitForSingleObject(thread.get(), 0) == WAIT_TIMEOUT;
    }

    DWORD m_owningThreadId{};
};

#define CppWinRTActivatableClassWithFactory(className, factory) \
    namespace factory_implementation { using className = factory; }; \
    namespace implementation { using className = ::className; }; \

#define CppWinRTActivatableClass(className) \
    CppWinRTActivatableClassWithFactory(className, className##Factory)

#define CppWinRTActivatableClassWithBasicFactory(className) \
    struct className##Factory : public winrt::factory_implementation::className##T<className##Factory, ::className> {}; \
    CppWinRTActivatableClassWithFactory(className, className##Factory)

#define CppWinRTActivatableClassWithDPFactory(className) \
    struct className##Factory : public winrt::factory_implementation::className##T<className##Factory, ::className> \
    { \
        className##Factory() { EnsureProperties(); } \
        static void ClearProperties() { ::className::ClearProperties(); }\
        static void EnsureProperties() { ::className::EnsureProperties(); }\
    }; \
    CppWinRTActivatableClassWithFactory(className, className##Factory)

// A workaround for BUG 17986411
// If we defined ReferenceTracker on a base class, then subclass of it should ForwardRefToBaseReferenceTracker
// For example, we need to ForwardRefToBaseReferenceTracker(NavigationViewItemBase) in NavigationViewItem
//      class NavigationViewItem :  public winrt::implementation::NavigationViewItemT<NavigationViewItem, NavigationViewItemBase>
//      class NavigationViewItemBase : public ReferenceTracker<NavigationViewItemBase, winrt::implementation::NavigationViewItemBaseT, winrt::composable>
#define ForwardRefToBaseReferenceTracker(baseClass) \
    HRESULT __stdcall QueryInterface(GUID const& id, void** object) noexcept override \
    { \
        return baseClass##::QueryInterface(id, object); \
    } \
