// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "TryStartConnectedAnimationOperation.h"
#include "ConnectedAnimation.g.h"
#include "ConnectedAnimation.h"
#include "ConnectedAnimationService.g.h"
#include "DispatcherTimer.g.h"

using namespace DirectUI;
using namespace DirectUISynonyms;
using namespace Microsoft::WRL;
using namespace Microsoft::WRL::Wrappers;

ULONG TryStartConnectedAnimationOperation::z_ulUniqueAsyncActionId = 1;

TryStartConnectedAnimationOperation::TryStartConnectedAnimationOperation()
{ 
}

// elements needed to register for events and then start the animation.
_Check_return_ HRESULT TryStartConnectedAnimationOperation::InitAndStart(_In_ ListViewBase* listview, _In_ xaml_animation::IConnectedAnimation* animation, _In_ IInspectable* item, _In_ HSTRING elementName)
{
    m_dispatcher = DXamlCore::GetCurrent()->GetXamlDispatcherNoRef();
    m_listview = listview;
    m_item = item;
    m_animation = animation;
    IFC_RETURN(m_elementName.Set(elementName));
    IFC_RETURN(Start());
    return S_OK;
}

// The app can cancel on this thread while the wait is ending, so there may be nothing left to clear.
_Check_return_ HRESULT TryStartConnectedAnimationOperation::Clear()
{
    if (m_endWait)
    {
        DXamlCore::GetCurrent()->RemoveShutdownCallback(m_endWait.Get());
        m_endWait = nullptr;
    }

    if (m_timer)
    {
        if (m_tickToken.value != 0)
        {
            IFC_RETURN(m_timer->remove_Tick(m_tickToken));
            m_tickToken = {};
        }
        IFC_RETURN(m_timer->Stop());
        m_timer = nullptr;
    }

    if (m_eventToken.value != 0)
    {
        IFC_RETURN(m_listview->remove_ContainerContentChanging(m_eventToken));
        m_eventToken = {};
    }

    m_listview = nullptr;
    m_item = nullptr;
    m_animation = nullptr;
    return S_OK;
}

_Check_return_ HRESULT TryStartConnectedAnimationOperation::OnStart()
{
    ctl::ComPtr<xaml::IUIElement> animationElement;
    {
        HRESULT hr = GetAnimationElement(&animationElement);
        if (hr == E_INVALIDARG)
        {
            // We don't have the element yet, but we might get it as the listview generates containers.
            IFC_RETURN(WaitForElement());
            return S_OK;
        }
        IFC_RETURN(hr);
    }
    
    // We already have the element so go ahead and try to start.
    IFC_RETURN(m_animation->TryStart(animationElement.Get(), &m_result));
    AsyncBase::TryTransitionToCompleted();
    IFC_RETURN(Clear());
    AsyncBase::FireCompletion();

    return S_OK;
}

// Both handlers hold the operation, because the app may have let go of it before the listview generates the container.
_Check_return_ HRESULT TryStartConnectedAnimationOperation::WaitForElement()
{
    Microsoft::WRL::ComPtr<TryStartConnectedAnimationOperation> strongThis(this);

    auto tickCallback = wrl::Callback<wf::IEventHandler<IInspectable*>>(
        [strongThis](IInspectable*, IInspectable*)
        {
            IFC_RETURN(strongThis->OnTimerTick());
            return S_OK;
        });

    ctl::ComPtr<DispatcherTimer> timer;
    IFC_RETURN(ctl::make<DispatcherTimer>(&timer));
    IFC_RETURN(timer->add_Tick(tickCallback.Get(), &m_tickToken));
    IFC_RETURN(timer->put_Interval({ 5000000 })); // 500ms
    IFC_RETURN(timer->Start());
    m_timer = timer;

    auto callback = wrl::Callback<wf::ITypedEventHandler<xaml_controls::ListViewBase*, xaml_controls::ContainerContentChangingEventArgs*>>(
        [strongThis](xaml_controls::IListViewBase* sender, xaml_controls::IContainerContentChangingEventArgs* args)
        {
            IFC_RETURN(strongThis->OnContainerContentChanging(sender, args));
            return S_OK;
        });
    IFC_RETURN(m_listview->add_ContainerContentChanging(callback.Get(), &m_eventToken));

    // Ticks stop when XAML shuts down, and the listview and the timer keep their handlers, and so the operation, until then.
    m_endWait = MakeCallback(strongThis, &TryStartConnectedAnimationOperation::EndWait);
    DXamlCore::GetCurrent()->AddShutdownCallback(m_endWait.Get());

    return S_OK;
}

_Check_return_ HRESULT TryStartConnectedAnimationOperation::OnContainerContentChanging(_In_ xaml_controls::IListViewBase* listview, _In_ xaml_controls::IContainerContentChangingEventArgs* args)
{
    // The operation can be over by now: canceled on another thread, or by a handler of the app that was called before this one.
    if (!AsyncBase::ContinueAsyncOperation()) return Clear();

    // Only process if this change is for the item we are looking for.
    ctl::ComPtr<IInspectable> item;
    IFC_RETURN(args->get_Item(&item));
    bool areEqual = false;
    IFC_RETURN(PropertyValue::AreEqual(item.Get(), m_item.Get(), &areEqual));
    if (!areEqual) return S_OK;

    ctl::ComPtr<xaml::IUIElement> animationElement;
    HRESULT hr = GetAnimationElement(&animationElement);

    // GetAnimationElement asks the app's collection for the item, which can cancel the operation too.
    if (SUCCEEDED(hr) && AsyncBase::ContinueAsyncOperation())
    {
        hr = m_animation->TryStart(animationElement.Get(), &m_result);
    }

    if (FAILED(hr))
    {
        AsyncBase::TryTransitionToError(hr);
    }
    else
    {
        AsyncBase::TryTransitionToCompleted();
    }

    IFC_RETURN(Clear());
    AsyncBase::FireCompletion();
    return S_OK;
}

// The container may never come, and nobody tells us that the animation is over: canceled, started on another element, or not
// started within 2 seconds. So check for it.
_Check_return_ HRESULT TryStartConnectedAnimationOperation::OnTimerTick()
{
    if (AsyncBase::ContinueAsyncOperation())
    {
        switch (static_cast<CConnectedAnimation*>(m_animation.Cast<ConnectedAnimation>()->GetHandle())->GetState())
        {
        case ConnectedAnimationState::Initialized:
        case ConnectedAnimationState::Unloaded:
        case ConnectedAnimationState::Prepared:
            // It can still be started.
            return S_OK;
        }
    }

    return EndWait();
}

_Check_return_ HRESULT TryStartConnectedAnimationOperation::EndWait()
{
    // Clear releases the handlers and the callback, which can hold the last references.
    Microsoft::WRL::ComPtr<TryStartConnectedAnimationOperation> strongThis(this);

    // Cancel on another thread has finished the operation already, and left only the listview and the timer to let go of.
    if (!AsyncBase::ContinueAsyncOperation()) return Clear();

    AsyncBase::TryTransitionToCompleted();
    IFC_RETURN(Clear());
    AsyncBase::FireCompletion();
    return S_OK;
}

void TryStartConnectedAnimationOperation::OnCancel()
{
    // Cancel can come from any thread, but the listview and the timer belong to the UI thread. Posting to it isn't safe while
    // XAML shuts down there, so leave them to the next tick.
    if (m_dispatcher->OnDispatcherThread())
    {
        VERIFYHR(Clear());
    }

    AsyncBase::FireCompletion();
}

STDMETHODIMP TryStartConnectedAnimationOperation::GetResults(
    _Out_ boolean *result)
{
    IFC_RETURN(AsyncBase::CheckValidStateForResultsCall());
    *result = m_result;
    return S_OK;
}

_Check_return_ HRESULT TryStartConnectedAnimationOperation::GetAnimationElement(_Outptr_ xaml::IUIElement ** animationElement)
{
    ctl::ComPtr<xaml_controls::IContentControl> containerElement;
    ctl::ComPtr<xaml::IDependencyObject> object;
    IFC_RETURN(m_listview->ContainerFromItem(m_item.Get(), &object));
    IFC_RETURN(object.As(&containerElement));

    if (containerElement != nullptr)
    {
        ctl::ComPtr<xaml::IUIElement> contentElement;
        IFC_RETURN(containerElement->get_ContentTemplateRoot(&contentElement));

        if (contentElement != nullptr)
        {
            ctl::ComPtr<xaml::IFrameworkElement> contentRoot;
            IFC_RETURN(contentElement.As(&contentRoot));

            ctl::ComPtr<IInspectable> animationElementInspectable;
            IFC_RETURN(contentRoot->FindName(m_elementName.Get(), &animationElementInspectable));

            if (animationElementInspectable != nullptr)
            {
                IFC_RETURN(animationElementInspectable.CopyTo(animationElement));
                return S_OK;
            }
        }
    }
    return E_INVALIDARG;
}

