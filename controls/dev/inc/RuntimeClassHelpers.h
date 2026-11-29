// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "tracker_ref.h"
#include "MuxcTraceLogging.h"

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
        return ::GetCurrentThreadId() == m_owningThreadId;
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
        // Add an extra ref to prevent a crash due to double deletion.  There can be multiple reasons why it's good to
        // add an extra "safety ref" during destruction, but here's one such example:
        // C++/WinRT calls final_release when the ref-count goes to zero, and we call DeleteInstanceOnUIThread so that
        // if we're not on the UIThread, we dispatch a task to the UI thread to do the final delete there.  The problem
        // is that it's possible that while this final delete is happening on the UI thread, the same object is being
        // processed during the ReferenceTracker walk, which does an AddRef/Release to get the current ref count of the
        // object (see ComposingTrackerExtensionWrapper::GetActualRefCount).  If the refcount is zero, the AddRef/Release
        // will trigger another deletion (another call to this function), and we'll be in a bad state because the object
        // gets deleted twice.  The fix is to just add an extra ref, so it won't go to zero again.
        // C++/WinRT actually does this trick as well in root_implements<>::NonDelegatingRelease, which calls this function.
        // But the dtor for root_implements<> does one extra release, taking the refcount back down to zero again, so this
        // doesn't fix our problem.
        // C++/WinRT's NonDelegatingRelease stores 1 (the reference ~root_implements drops) before calling here, so with the
        // safety ref the count is 2; DeleteQueuedInstance relies on that. An aggregated instance counts on its outer instead.
        auto const count = self->AddRef();
        MUX_ASSERT(self->outer() || count == 2);
        DeleteInstanceOnUIThread(std::move(self));
    }

    // Post a call to DeleteInstance() to the UI thread.  If we're already on the UI thread, then just
    // return false.  If we're off the UI thread but can't get to it, then do the DeleteInstance() here (asynchronously).
    static void DeleteInstanceOnUIThread(std::unique_ptr<D>&& self) noexcept
    {
        bool queued = false;
        
        // See if we're on the UI thread
        if(!self->IsOnThread())
        {
            // We're not on the UI thread
            if(auto dispatcherQueue = static_cast<ReferenceTracker<D, ImplT, I...>*>(self.get())->m_dispatcherQueue)
            {
                if (!dispatcherQueue.TryEnqueue(winrt::DispatcherQueueHandler(
                    [instance = self.release()]()
                {
                    DeleteQueuedInstance(instance);
                })))
                {
                    // The queue is shutting down. The instance is leaked rather than deleted off its thread.
                    TraceLoggingWrite(
                        g_hLoggingProvider,
                        "ReferenceTrackerQueuedDeleteRefused" /* eventName */,
                        TraceLoggingLevel(WINEVENT_LEVEL_WARNING),
                        TraceLoggingString(__FUNCSIG__, "Function"));
                }

                queued = true;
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
            self.reset();
        }
    }

    // Runs the delete DeleteInstanceOnUIThread queued. Until then the object can be handed out again, e.g. by raising an
    // event with itself as the sender to an app handler, or by resolving a XAML weak reference (IWeakReferenceSource is
    // m_inner's, which outlives final_release), and deleting it would leave that reference dangling. final_release left
    // the count at 1 (the reference ~root_implements drops) + 1 (the safety ref), plus N for each reference taken since.
    // The delete happens at 2, as on the owning thread, so the AddRef/Release pairs that can run while members such as
    // m_inner are destroyed never reach 0. A revived object gets OnRevived(), if it has one, to redo what its own C++/WinRT
    // weak references did before final_release (they stay dead). Limits: a composed instance (with an outer) is deleted
    // unconditionally as before, and a revived object's tracker_refs may name managed objects the GC already collected.
    static void DeleteQueuedInstance(D* instance) noexcept
    {
        if (!instance->outer())
        {
            instance->NonDelegatingAddRef();
            auto const count = instance->NonDelegatingRelease();
            MUX_ASSERT(count >= 2);
            if (count < 2)
            {
                // Not the state final_release left; leak rather than risk a second delete.
                TraceLoggingWrite(
                    g_hLoggingProvider,
                    "ReferenceTrackerQueuedDeleteLeaked" /* eventName */,
                    TraceLoggingLevel(WINEVENT_LEVEL_WARNING),
                    TraceLoggingString(__FUNCSIG__, "Function"),
                    TraceLoggingUInt32(count, "Count"));
                return;
            }
            if (count > 2)
            {
                if constexpr (has_on_revived<D>::value)
                {
                    instance->OnRevived();
                }

                // Drop the safety and destructor references. The last new holder's Release runs final_release again.
                if (instance->NonDelegatingRelease() != 0)
                {
                    instance->NonDelegatingRelease();
                }
                return;
            }
        }

        delete instance;
    }

    template <typename T, typename = void>
    struct has_on_revived : std::false_type {};
    template <typename T>
    struct has_on_revived<T, std::void_t<decltype(std::declval<T&>().OnRevived())>> : std::true_type {};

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
