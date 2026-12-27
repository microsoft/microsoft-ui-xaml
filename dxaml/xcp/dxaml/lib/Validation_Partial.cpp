// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "Validation_Partial.h"
#include "ValidationError_Partial.h"
#include "ValidationErrorCollection.h"
#include "ValidationErrorEventArgs.g.h"
#include "UIElement.g.h"

using namespace DirectUI;

_Check_return_ HRESULT ValidationError::Create(
    _In_opt_ IInspectable* errorContent,
    _In_ IInspectable* bindingInError,
    HRESULT exception,
    _Outptr_ ValidationError** error)
{
    ctl::ComPtr<ValidationError> result;
    IFC_RETURN(ctl::make(&result));
    IFC_RETURN(result->SetValueByKnownIndex(KnownPropertyIndex::ValidationError_ErrorContent, errorContent));
    IFC_RETURN(ctl::AsWeak(bindingInError, &result->m_bindingInError));
    result->m_exception = exception;
    *error = result.Detach();
    return S_OK;
}

_Check_return_ HRESULT ValidationError::get_BindingInErrorImpl(_Outptr_result_maybenull_ IInspectable** value)
{
    *value = m_bindingInError.AsOrNull<IInspectable>().Detach();
    return S_OK;
}

_Check_return_ HRESULT ValidationError::get_ExceptionImpl(_Out_ HRESULT* value)
{
    *value = m_exception;
    return S_OK;
}

bool Validation::HasError(_In_ DependencyObject* target)
{
    return !target->GetHandle()->IsPropertyDefaultByIndex(KnownPropertyIndex::Validation_Errors);
}

// Returns null without errors, and not the shared empty collection, which must stay empty.
_Check_return_ HRESULT Validation::TryGetErrors(_In_ DependencyObject* target, _Outptr_result_maybenull_ ValidationErrorCollection** errors)
{
    *errors = nullptr;

    if (HasError(target))
    {
        ctl::ComPtr<wfc::IVectorView<xaml_controls::ValidationError*>> view;
        IFC_RETURN(ValidationFactory::GetErrorsStatic(target, &view));
        *errors = static_cast<ValidationErrorCollection*>(view.Detach());
    }

    return S_OK;
}

// Call this after Errors has changed. Changing a property can run app code that adds or removes other errors, so the
// value always comes from the current state.
_Check_return_ HRESULT Validation::UpdateHasError(_In_ DependencyObject* target)
{
    if (HasError(target))
    {
        IFC_RETURN(target->SetValueByKnownIndex(KnownPropertyIndex::Validation_HasError, static_cast<BOOLEAN>(TRUE)));
    }
    else
    {
        // The core object does this, because the property is read-only for apps.
        IFC_RETURN(target->GetHandle()->ClearValueByIndex(KnownPropertyIndex::Validation_HasError));
    }

    return S_OK;
}

_Check_return_ HRESULT Validation::AddError(_In_ DependencyObject* target, _In_ ValidationError* error, bool raiseEvent)
{
    ctl::ComPtr<ValidationErrorCollection> errors;
    IFC_RETURN(TryGetErrors(target, &errors));

    if (!errors)
    {
        IFC_RETURN(ctl::make(&errors));
        IFC_RETURN(errors->InternalAppend(ctl::iinspectable_cast(error)));
        IFC_RETURN(target->SetValueByKnownIndex(KnownPropertyIndex::Validation_Errors, ctl::iinspectable_cast(errors.Get())));
        IFC_RETURN(UpdateHasError(target));
    }
    else
    {
        IFC_RETURN(errors->InternalAppend(ctl::iinspectable_cast(error)));
    }

    const HRESULT eventResult = raiseEvent ? RaiseErrorEvent(target, error, xaml_controls::ValidationErrorEventAction_Added) : S_OK;
    IFC_RETURN(eventResult);
    return S_OK;
}

_Check_return_ HRESULT Validation::RemoveError(_In_ DependencyObject* target, _In_ ValidationError* error, bool raiseEvent)
{
    ctl::ComPtr<ValidationErrorCollection> errors;
    IFC_RETURN(TryGetErrors(target, &errors));

    UINT index = 0;
    BOOLEAN isFound = FALSE;
    if (errors)
    {
        IFC_RETURN(errors->IndexOf(ctl::iinspectable_cast(error), &index, &isFound));
    }
    if (!isFound)
    {
        return S_OK;
    }

    UINT size = 0;
    IFC_RETURN(errors->get_Size(&size));
    if (size == 1)
    {
        // Drop the collection instead of emptying it, so that bindings to an error see one change, not two.
        IFC_RETURN(target->GetHandle()->ClearValueByIndex(KnownPropertyIndex::Validation_Errors));
        IFC_RETURN(UpdateHasError(target));
    }
    else
    {
        IFC_RETURN(errors->InternalRemoveAt(index));
    }

    const HRESULT eventResult = raiseEvent ? RaiseErrorEvent(target, error, xaml_controls::ValidationErrorEventAction_Removed) : S_OK;
    IFC_RETURN(eventResult);
    return S_OK;
}

// Bubbles the event from target to the root. The core event manager queues routed events, but handlers of this one
// expect to see the state that goes with it, as in WPF, so it is raised here.
_Check_return_ HRESULT Validation::RaiseErrorEvent(
    _In_ DependencyObject* target,
    _In_ ValidationError* error,
    xaml_controls::ValidationErrorEventAction action)
{
    if (!ctl::is<xaml::IUIElement>(target))
    {
        return S_OK;
    }

    // Find the route first: a handler can change the tree.
    std::vector<ctl::ComPtr<UIElement>> route;
    for (xref_ptr<CDependencyObject> current(target->GetHandle()); current; current = current->GetParent())
    {
        ctl::ComPtr<DependencyObject> peer;
        IFC_RETURN(DXamlCore::GetCurrent()->TryGetPeer(current.get(), &peer));
        auto element = ctl::query_interface_cast<xaml::IUIElement>(peer.Get());
        if (element && element.Cast<UIElement>()->HasBindingValidationErrorHandlers())
        {
            route.push_back(element.Cast<UIElement>());
        }
    }

    if (route.empty())
    {
        return S_OK;
    }

    ctl::ComPtr<ValidationErrorEventArgs> args;
    IFC_RETURN(ctl::make(&args));
    IFC_RETURN(args->put_OriginalSource(ctl::as_iinspectable(target)));
    IFC_RETURN(args->put_Action(action));
    IFC_RETURN(args->put_Error(ctl::interface_cast<xaml_controls::IValidationError>(error)));
    IFC_RETURN(args->put_Handled(FALSE));

    for (const auto& element : route)
    {
        BOOLEAN isHandled = FALSE;
        IFC_RETURN(args->get_Handled(&isHandled));
        if (isHandled)
        {
            break;
        }
        IFC_RETURN(element->RaiseBindingValidationError(args.Get()));
    }

    return S_OK;
}

_Check_return_ HRESULT ValidationFactory::AddErrorHandlerImpl(
    _In_ xaml::IUIElement* element,
    _In_ wf::IEventHandler<xaml_controls::ValidationErrorEventArgs*>* handler)
{
    EventRegistrationToken token = {};
    return static_cast<UIElement*>(element)->add_BindingValidationError(handler, &token);
}

_Check_return_ HRESULT ValidationFactory::RemoveErrorHandlerImpl(
    _In_ xaml::IUIElement* element,
    _In_ wf::IEventHandler<xaml_controls::ValidationErrorEventArgs*>* handler)
{
    EventRegistrationToken token = {};
    token.value = reinterpret_cast<INT64>(handler);
    return static_cast<UIElement*>(element)->remove_BindingValidationError(token);
}
