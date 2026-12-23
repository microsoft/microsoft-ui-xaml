// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "Validation_Partial.h"
#include "ValidationError_Partial.h"
#include "ValidationErrorCollection.h"
#include "ValidationErrorEventArgs.g.h"
#include "AutomationProperties.h"
#include "ContentControl.g.h"
#include "ControlTemplate.g.h"
#include "FrameworkElement.g.h"
#include "FrameworkElementAutomationPeer.g.h"
#include "UIElement.g.h"
#include <set>

using namespace DirectUI;

namespace
{
    // Tells UI Automation clients about the two properties that validation errors supply, unless the app sets them.
    class AutomationChangeNotifier
    {
    public:
        explicit AutomationChangeNotifier(_In_ DependencyObject* target)
        {
            BOOLEAN isListening = FALSE;
            m_element = ctl::query_interface_cast<xaml::IUIElement>(target).Cast<UIElement>();
            if (m_element
                && SUCCEEDED(AutomationPeer::ListenerExistsHelper(xaml_automation_peers::AutomationEvents_PropertyChanged, &isListening))
                && isListening)
            {
                m_isListening = true;
                m_hadError = Validation::HasError(m_element.Get());
                IGNOREHR(Validation::GetErrorText(m_element.Get(), m_oldText.GetAddressOf()));
            }
        }

        _Check_return_ HRESULT Raise()
        {
            if (!m_isListening)
            {
                return S_OK;
            }

            ctl::ComPtr<xaml_automation_peers::IAutomationPeer> peer;
            IFC_RETURN(m_element->GetOrCreateAutomationPeer(&peer));
            if (!peer)
            {
                return S_OK;
            }

            const bool hasError = Validation::HasError(m_element.Get());
            if (hasError != m_hadError
                && m_element->GetHandle()->IsPropertyDefaultByIndex(KnownPropertyIndex::AutomationProperties_IsDataValidForForm))
            {
                IFC_RETURN(peer.Cast<AutomationPeer>()->RaisePropertyChangedEventById(
                    UIAXcp::APIsDataValidForFormProperty, static_cast<BOOLEAN>(!m_hadError), static_cast<BOOLEAN>(!hasError)));
            }

            if (m_element->GetHandle()->IsPropertyDefaultByIndex(KnownPropertyIndex::AutomationProperties_HelpText))
            {
                wrl_wrappers::HString newText;
                IFC_RETURN(Validation::GetErrorText(m_element.Get(), newText.GetAddressOf()));
                if (newText != m_oldText)
                {
                    IFC_RETURN(peer.Cast<AutomationPeer>()->RaisePropertyChangedEventById(
                        UIAXcp::APHelpTextProperty, m_oldText.Get(), newText.Get()));
                }
            }

            return S_OK;
        }

    private:
        ctl::ComPtr<UIElement> m_element;
        wrl_wrappers::HString m_oldText;
        bool m_isListening = false;
        bool m_hadError = false;
    };
}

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

_Check_return_ HRESULT Validation::CreateEmptyErrors(_Outptr_ IInspectable** errors)
{
    ctl::ComPtr<ValidationErrorCollection> result;
    IFC_RETURN(ctl::make(&result));
    *errors = ctl::iinspectable_cast(result.Detach());
    return S_OK;
}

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
    AutomationChangeNotifier automation(target);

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

    // If an event handler fails, finish the update before reporting that.
    const HRESULT eventResult = raiseEvent ? RaiseErrorEvent(target, error, xaml_controls::ValidationErrorEventAction_Added) : S_OK;
    IFC_RETURN(UpdateErrorVisual(target));
    IFC_RETURN(automation.Raise());
    IFC_RETURN(eventResult);
    return S_OK;
}

_Check_return_ HRESULT Validation::RemoveError(_In_ DependencyObject* target, _In_ ValidationError* error, bool raiseEvent)
{
    // This reads the text of the errors, which can run app code. So do it before looking for the error.
    AutomationChangeNotifier automation(target);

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
    IFC_RETURN(UpdateErrorVisual(target));
    IFC_RETURN(automation.Raise());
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

_Check_return_ HRESULT Validation::UpdateErrorVisual(_In_ DependencyObject* target)
{
    auto element = ctl::query_interface_cast<xaml::IUIElement>(target);
    if (!element)
    {
        return S_OK;
    }

    auto core = static_cast<CUIElement*>(target->GetHandle());
    if (core->HasValidationErrorVisual() == HasError(target))
    {
        if (core->HasValidationErrorVisual())
        {
            // An event handler can have replaced the last error, and the collection with it.
            ctl::ComPtr<xaml_controls::IContentControl> visual;
            ctl::ComPtr<wfc::IVectorView<xaml_controls::ValidationError*>> errors;
            ctl::ComPtr<IInspectable> dataContext;
            IFC_RETURN(ValidationFactory::GetErrorVisualStatic(element.Get(), &visual));
            IFC_RETURN(ValidationFactory::GetErrorsStatic(target, &errors));
            IFC_RETURN(errors.As(&dataContext));
            IFC_RETURN(visual.Cast<ContentControl>()->put_DataContext(dataContext.Get()));
        }
        return S_OK;
    }

    if (core->HasValidationErrorVisual())
    {
        core->SetHasValidationErrorVisual(false);
        IFC_RETURN(core->ClearValueByIndex(KnownPropertyIndex::Validation_ErrorVisual));
        return S_OK;
    }

    ctl::ComPtr<xaml_controls::IControlTemplate> errorTemplate;
    IFC_RETURN(ValidationFactory::GetErrorTemplateStatic(target, &errorTemplate));
    if (!errorTemplate)
    {
        return S_OK;
    }

    ctl::ComPtr<wfc::IVectorView<xaml_controls::ValidationError*>> errors;
    IFC_RETURN(ValidationFactory::GetErrorsStatic(target, &errors));
    ctl::ComPtr<IInspectable> dataContext;
    IFC_RETURN(errors.As(&dataContext));

    ctl::ComPtr<ContentControl> visual;
    IFC_RETURN(ctl::make(&visual));
    IFC_RETURN(visual->put_IsTabStop(FALSE));
    IFC_RETURN(visual->put_DataContext(dataContext.Get()));
    IFC_RETURN(visual->put_Template(errorTemplate.Get()));
    IFC_RETURN(ValidationFactory::SetErrorVisualStatic(element.Get(), visual.Get()));

    core->SetHasValidationErrorVisual(true);
    return S_OK;
}

_Check_return_ HRESULT Validation::OnErrorTemplateChanged(_In_ DependencyObject* target)
{
    if (HasError(target) && ctl::is<xaml::IUIElement>(target))
    {
        auto core = static_cast<CUIElement*>(target->GetHandle());
        core->SetHasValidationErrorVisual(false);
        IFC_RETURN(core->ClearValueByIndex(KnownPropertyIndex::Validation_ErrorVisual));
        IFC_RETURN(UpdateErrorVisual(target));
    }

    return S_OK;
}

_Check_return_ HRESULT Validation::GetErrorText(_In_ DependencyObject* target, _Out_ HSTRING* text)
{
    *text = nullptr;

    ctl::ComPtr<ValidationErrorCollection> errors;
    IFC_RETURN(TryGetErrors(target, &errors));
    if (!errors)
    {
        return S_OK;
    }

    std::wstring result;
    std::set<std::wstring> messages;
    for (UINT i = 0; ; ++i)
    {
        // Reading the text can run app code that removes errors.
        UINT size = 0;
        IFC_RETURN(errors->get_Size(&size));
        if (i >= size)
        {
            break;
        }

        ctl::ComPtr<xaml_controls::IValidationError> error;
        ctl::ComPtr<IInspectable> content;
        wrl_wrappers::HString contentText;
        IFC_RETURN(errors->GetAt(i, error.GetAddressOf()));
        IFC_RETURN(error->get_ErrorContent(&content));
        if (content)
        {
            IFC_RETURN(FrameworkElement::GetStringFromObject(content.Get(), contentText.GetAddressOf()));
        }

        // An object that is both the source and the value of a binding reports its errors twice. Say them once.
        UINT32 length = 0;
        const WCHAR* buffer = contentText.GetRawBuffer(&length);
        if (length > 0 && messages.insert(std::wstring(buffer, length)).second)
        {
            if (!result.empty())
            {
                result.push_back(L'\n');
            }
            result.append(buffer, length);
        }
    }

    IFC_RETURN(wrl_wrappers::HStringReference(result.c_str(), static_cast<UINT32>(result.size())).CopyTo(text));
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
