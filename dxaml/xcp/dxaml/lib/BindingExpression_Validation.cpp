// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

//  Abstract:
//      Validation for BindingExpression, matching WPF. See docs\design-notes\input-validation.md.

#include "precomp.h"
#include "BindingExpression.g.h"
#include "BindingValidationState.h"
#include "Callback.h"
#include "ErrorInfo.h"
#include "FrameworkElement.g.h"
#include "PropertyPath.h"
#include "Validation_Partial.h"
#include "localizedResource.h"
#include <OptionalChangeState.h>

using namespace DirectUI;
using namespace DirectUISynonyms;

_Check_return_ HRESULT DataErrorsChangedHandler::Create(
    _In_ BindingExpression* expression,
    _In_opt_ const std::wstring* propertyName,
    _Outptr_ DataErrorsChangedHandler** handler)
{
    ctl::ComPtr<DataErrorsChangedHandler> result;
    result.Attach(new DataErrorsChangedHandler());
    IFC_RETURN(ctl::AsWeak(expression, &result->m_expression));
    IFC_RETURN(DXamlCore::GetCurrent()->GetXamlDispatcher(&result->m_dispatcher));
    result->m_matchesAnyProperty = propertyName == nullptr;
    if (propertyName)
    {
        result->m_propertyName = *propertyName;
    }
    *handler = result.Detach();
    return S_OK;
}

IFACEMETHODIMP DataErrorsChangedHandler::Invoke(_In_ IInspectable* /*sender*/, _In_ xaml_data::IDataErrorsChangedEventArgs* args)
{
    if (!m_matchesAnyProperty)
    {
        wrl_wrappers::HString changedProperty;
        IFC_RETURN(args->get_PropertyName(changedProperty.GetAddressOf()));

        UINT32 length = 0;
        const WCHAR* buffer = changedProperty.GetRawBuffer(&length);
        if (m_propertyName.compare(0, std::wstring::npos, buffer, length) != 0)
        {
            return S_OK;
        }
    }

    if (m_dispatcher->OnDispatcherThread())
    {
        IFC_RETURN(NotifyExpression());
    }
    else if (!m_isNotificationPending.exchange(true))
    {
        // Fails once the UI thread has shut down, when there is nothing left to update.
        IGNOREHR(m_dispatcher->RunAsync(MakeCallback(this, &DataErrorsChangedHandler::NotifyExpression)));
    }

    return S_OK;
}

_Check_return_ HRESULT DataErrorsChangedHandler::NotifyExpression()
{
    // Reset this before reading the errors, so that a change made meanwhile is not missed.
    m_isNotificationPending = false;

    auto expression = m_expression.AsOrNull<xaml_data::IBindingExpression>();
    if (expression)
    {
        auto pegExpression = ctl::try_make_autopeg(expression.Cast<BindingExpression>());
        if (pegExpression)
        {
            IFC_RETURN(expression.Cast<BindingExpression>()->OnDataErrorsChanged());
        }
    }

    return S_OK;
}

ctl::ComPtr<xaml_data::INotifyDataErrorInfo> BindingValidationState::DataErrorSource::Get()
{
    return strongRef ? strongRef.Get() : weakRef.AsOrNull<xaml_data::INotifyDataErrorInfo>();
}

_Check_return_ HRESULT BindingValidationState::Connect(
    _Inout_ DataErrorSource& source,
    _In_opt_ xaml_data::INotifyDataErrorInfo* errorInfo,
    _In_opt_ DataErrorsChangedHandler* handler)
{
    // The model's event accessors are app code, which can connect to a newer object. So update the source before calling
    // them, and do not touch it afterwards if that happened.
    const UINT32 revision = ++source.revision;
    auto previous = source.handler ? source.Get() : nullptr;
    const EventRegistrationToken previousToken = source.token;
    source.handler = nullptr;
    source.strongRef.Clear();
    source.weakRef = nullptr;

    if (errorInfo)
    {
        // The rest of the binding keeps its source alive. A strong reference here could keep an element that is its own
        // source alive, so it is only used for objects that do not support weak references.
        if (ctl::is<IWeakReferenceSource>(errorInfo))
        {
            IFC_RETURN(ctl::AsWeak(errorInfo, &source.weakRef));
        }
        else
        {
            SetPtrValue(source.strongRef, errorInfo);
        }
    }

    if (previous)
    {
        IGNOREHR(previous->remove_ErrorsChanged(previousToken));
    }

    if (errorInfo && handler && source.revision == revision)
    {
        // A model that cannot be listened to must not break the binding. Its errors are still read with each new value.
        EventRegistrationToken token = {};
        if (FAILED(errorInfo->add_ErrorsChanged(handler, &token)))
        {
            IFC_RETURN(ErrorHelper::ClearError());
        }
        else if (source.revision == revision)
        {
            source.token = token;
            source.handler = handler;
        }
        else
        {
            IGNOREHR(errorInfo->remove_ErrorsChanged(token));
        }
    }

    return S_OK;
}

BindingValidationState::~BindingValidationState()
{
    for (DataErrorSource* source : { &m_source, &m_value })
    {
        if (source->handler)
        {
            ctl::ComPtr<xaml_data::INotifyDataErrorInfo> errorInfo = source->weakRef.AsOrNull<xaml_data::INotifyDataErrorInfo>();
            if (!errorInfo)
            {
                errorInfo = source->strongRef.GetSafeReference();
            }
            if (errorInfo)
            {
                IGNOREHR(errorInfo->remove_ErrorsChanged(source->token));
            }
        }
    }
}

namespace
{
    // Appends what errorInfo.GetErrors(propertyName) returns.
    _Check_return_ HRESULT AppendDataErrors(
        _In_opt_ xaml_data::INotifyDataErrorInfo* errorInfo,
        _In_ const std::wstring& propertyName,
        _Inout_ std::vector<ctl::ComPtr<IInspectable>>& errors)
    {
        BOOLEAN hasErrors = FALSE;
        if (errorInfo)
        {
            IFC_RETURN(errorInfo->get_HasErrors(&hasErrors));
        }
        if (!hasErrors)
        {
            return S_OK;
        }

        ctl::ComPtr<wfc::IIterable<IInspectable*>> iterable;
        const HRESULT hr = errorInfo->GetErrors(
            wrl_wrappers::HStringReference(propertyName.c_str(), static_cast<UINT32>(propertyName.size())).Get(), &iterable);
        if (hr == E_POINTER)
        {
            // Many .NET models return null when there are no errors. The .NET projection fails with this result then.
            IGNOREHR(ErrorHelper::ClearError());
            return S_OK;
        }
        IFC_RETURN(hr);
        if (iterable)
        {
            ctl::ComPtr<wfc::IIterator<IInspectable*>> iterator;
            BOOLEAN hasCurrent = FALSE;
            IFC_RETURN(iterable->First(&iterator));
            IFC_RETURN(iterator->get_HasCurrent(&hasCurrent));
            while (hasCurrent)
            {
                ctl::ComPtr<IInspectable> error;
                IFC_RETURN(iterator->get_Current(&error));
                errors.push_back(std::move(error));
                IFC_RETURN(iterator->MoveNext(&hasCurrent));
            }
        }

        return S_OK;
    }

    _Check_return_ HRESULT GetDataErrors(
        _In_opt_ xaml_data::INotifyDataErrorInfo* errorInfo,
        _In_ const std::wstring& propertyName,
        _Inout_ std::vector<ctl::ComPtr<IInspectable>>& errors)
    {
        // Another thread can change the errors while they are being read, and the interface offers no way to prevent
        // that. .NET collections then fail with InvalidOperationException, so try a few times, as WPF does.
        constexpr HRESULT collectionWasModified = static_cast<HRESULT>(0x80131509); // COR_E_INVALIDOPERATION
        const size_t originalSize = errors.size();
        for (int retries = 3; ; --retries)
        {
            const HRESULT hr = AppendDataErrors(errorInfo, propertyName, errors);
            if (hr != collectionWasModified || retries == 0)
            {
                return hr;
            }
            IGNOREHR(ErrorHelper::ClearError());
            errors.resize(originalSize);
        }
    }

    _Check_return_ HRESULT TryGetCustomPropertyValue(
        _In_ IInspectable* object,
        _In_ const wrl_wrappers::HStringReference& name,
        _Outptr_result_maybenull_ IInspectable** value)
    {
        ctl::ComPtr<xaml_data::ICustomProperty> property;
        auto provider = ctl::query_interface_cast<xaml_data::ICustomPropertyProvider>(object);
        *value = nullptr;
        if (provider)
        {
            IFC_RETURN(provider->GetCustomProperty(name.Get(), &property));
        }
        if (property)
        {
            IFC_RETURN(property->GetValue(object, value));
        }
        return S_OK;
    }

    // .NET sets properties through reflection, which wraps what the setter throws in a TargetInvocationException. Get the
    // app's exception, as WPF does.
    _Check_return_ HRESULT TryUnwrapException(_In_ ErrorInfo& errorInfo, _Inout_ HRESULT* exception, _Inout_ HSTRING* message)
    {
        ctl::ComPtr<ILanguageExceptionErrorInfo> languageErrorInfo;
        ctl::ComPtr<IUnknown> wrapper;
        if (errorInfo.HasRestrictedErrorInfo()
            && SUCCEEDED(errorInfo.GetRestrictedErrorInfoNoRef()->QueryInterface(IID_PPV_ARGS(&languageErrorInfo))))
        {
            IFC_RETURN(languageErrorInfo->GetLanguageException(&wrapper));
        }

        auto wrapperObject = wrapper ? ctl::query_interface_cast<IInspectable>(wrapper.Get()) : nullptr;
        ctl::ComPtr<IInspectable> innerException;
        if (wrapperObject)
        {
            IFC_RETURN(TryGetCustomPropertyValue(wrapperObject.Get(), wrl_wrappers::HStringReference(L"InnerException"), &innerException));
        }
        if (innerException)
        {
            ctl::ComPtr<IInspectable> innerMessage;
            ctl::ComPtr<IInspectable> innerResult;
            IFC_RETURN(TryGetCustomPropertyValue(innerException.Get(), wrl_wrappers::HStringReference(L"Message"), &innerMessage));
            IFC_RETURN(TryGetCustomPropertyValue(innerException.Get(), wrl_wrappers::HStringReference(L"HResult"), &innerResult));
            if (innerMessage && innerResult)
            {
                INT result = S_OK;
                IFC_RETURN(ctl::do_get_value(result, innerResult.Get()));
                IFC_RETURN(ctl::do_get_value(*message, innerMessage.Get()));
                *exception = result;
            }
        }
        return S_OK;
    }

    // The message of the exception behind a failed call into the app. Call this before the error is cleared.
    _Check_return_ HRESULT GetExceptionMessage(_Inout_ HRESULT* exception, _Out_ HSTRING* message)
    {
        constexpr HRESULT targetInvocation = static_cast<HRESULT>(0x80131604); // COR_E_TARGETINVOCATION
        ErrorInfo errorInfo;
        xstring_ptr text;
        IFC_RETURN(errorInfo.GetFromThread());
        *message = nullptr;
        if (*exception == targetInvocation)
        {
            IGNOREHR(TryUnwrapException(errorInfo, exception, message));
            if (*message)
            {
                return S_OK;
            }
        }
        IFC_RETURN(ErrorHelper::GetBestErrorMessage(errorInfo, *exception, &text));
        IFC_RETURN(wrl_wrappers::HStringReference(text.GetBuffer(), text.GetCount()).CopyTo(message));
        return S_OK;
    }

    _Check_return_ HRESULT GetConversionErrorMessage(_In_opt_ IInspectable* value, _Out_ HSTRING* message)
    {
        wrl_wrappers::HString format;
        wrl_wrappers::HString valueText;
        IFC_RETURN(DXamlCore::GetCurrent()->GetLocalizedResourceString(TEXT_VALIDATION_CONVERSION_FAILED, format.GetAddressOf()));
        if (value)
        {
            IFC_RETURN(FrameworkElement::GetStringFromObject(value, valueText.GetAddressOf()));
        }

        // The value is what the user typed, so its length is not limited.
        std::wstring text(format.GetRawBuffer(nullptr));
        const size_t position = text.find(L"%1");
        if (position != std::wstring::npos)
        {
            text.replace(position, 2, valueText.GetRawBuffer(nullptr));
        }
        IFC_RETURN(wrl_wrappers::HStringReference(text.c_str(), static_cast<UINT32>(text.size())).CopyTo(message));
        return S_OK;
    }
}

// The binding's settings cannot change once it is in use, so read them once.
void BindingExpression::InitializeValidation()
{
    m_isValidationEnabled = OptionalChangeState::IsBindingValidationEnabled();
    m_validatesOnNotifyDataErrors = m_isValidationEnabled && m_tpBinding->ValidatesOnNotifyDataErrors();
    m_leafSourceVersion = 0;
}

_Check_return_ HRESULT BindingExpression::EnsureValidationState()
{
    if (!m_tpValidation)
    {
        ctl::ComPtr<BindingValidationState> state;
        IFC_RETURN(ctl::make(&state));
        SetPtrValue(m_tpValidation, state.Get());
    }

    return S_OK;
}

// Called with the property's value while the target is being updated from the source.
void BindingExpression::CaptureDataErrorValue(_In_opt_ IInspectable* value)
{
    if (m_validatesOnNotifyDataErrors && (m_state == BEState::SettingBinding || m_state == BEState::SettingTarget))
    {
        m_spDataErrorValue = value ? ctl::query_interface_cast<xaml_data::INotifyDataErrorInfo>(value) : nullptr;
    }
}

// Called once the binding is in effect. Errors are reported here rather than in OnAttach, because reporting them can run
// app code, and until now the target's value table was only partly updated.
_Check_return_ HRESULT BindingExpression::OnBindingSet()
{
    --m_transferDepth;
    if (!m_isValidationEnabled || !TryPegTargetReference())
    {
        m_spDataErrorValue = nullptr;
        return S_OK;
    }
    auto pegGuard = wil::scope_exit([&] { UnpegTargetReference(); });

    if (m_isValuePending)
    {
        // App code has already updated the target again.
        IFC_RETURN(FinishTransfer(S_OK));
    }
    else
    {
        // If this binding has an update error, it is newer than the value.
        ctl::ComPtr<xaml_data::INotifyDataErrorInfo> value = std::move(m_spDataErrorValue);
        IFC_RETURN(RefreshDataErrors(value.Get(), m_valueRevision));
    }
    return S_OK;
}

// While a binding is attached, updated or detached, its state and that of the target are incomplete, and changes that the
// app makes can be ignored. App code that runs then, such as getters, converters and property callbacks, can change the
// data errors or start another update of the target. Both are only handled when the outermost of these operations ends.
// Update errors do not wait: they are reported as soon as a value is rejected.
// Returns result, the outermost operation's own, or the first failure here if there is none.
_Check_return_ HRESULT BindingExpression::FinishTransfer(HRESULT result)
{
    if (m_transferDepth > 0 || (!m_isValuePending && !m_haveDataErrorsChanged))
    {
        return result;
    }

    // The caller still needs the message that goes with its failure, and the app code below can replace it.
    ctl::ComPtr<IErrorInfo> errorInfo;
    if (FAILED(result))
    {
        IGNOREHR(::GetErrorInfo(0, &errorInfo));
    }

    HRESULT hr = S_OK;
    if (m_isValuePending)
    {
        m_isValuePending = false;
        hr = OnTargetUpdated();
    }
    else if (GetIsAssociated())
    {
        hr = OnDataErrorsChanged();
    }

    if (FAILED(result))
    {
        IGNOREHR(::SetErrorInfo(0, errorInfo.Get()));
        return result;
    }
    return hr;
}

void BindingExpression::BeginRefresh()
{
    if (m_isValidationEnabled)
    {
        IGNOREHR(PegTargetReference());
        ++m_transferDepth;
    }
}

_Check_return_ HRESULT BindingExpression::EndRefresh(HRESULT result)
{
    if (m_isValidationEnabled)
    {
        --m_transferDepth;
        result = FinishTransfer(result);
        UnpegTargetReference();
    }
    return result;
}

// Called once the target has the source's value. Almost everything here and in the functions below can run app code, which
// can update this binding again. So each value has a revision, and an update that is no longer the latest one leaves the
// value alone. Everything else is read when it is needed.
_Check_return_ HRESULT BindingExpression::OnTargetUpdated()
{
    const UINT32 revision = m_valueRevision;
    ctl::ComPtr<xaml_data::INotifyDataErrorInfo> value = std::move(m_spDataErrorValue);

    // Setting the target can have run app code that removed this binding.
    if (!m_isValidationEnabled || !GetIsAssociated())
    {
        return S_OK;
    }

    // The target now shows the source's value, not the one that failed, unless another one has failed since. If an event
    // handler fails, connect to the new source before reporting that.
    const HRESULT updateErrorResult = m_isUpdateErrorOutdated ? SetUpdateError(nullptr) : S_OK;
    IFC_RETURN(RefreshDataErrors(value.Get(), revision));
    IFC_RETURN(updateErrorResult);
    return S_OK;
}

// Connects to the current source, and to the value if it is still the latest, and reads their errors.
_Check_return_ HRESULT BindingExpression::RefreshDataErrors(_In_opt_ xaml_data::INotifyDataErrorInfo* value, UINT32 revision)
{
    if (m_validatesOnNotifyDataErrors && GetIsAssociated())
    {
        IFC_RETURN(UpdateDataErrorSources(value, revision));
        if (m_tpValidation)
        {
            IFC_RETURN(UpdateDataErrors());
        }
    }

    return S_OK;
}

// Called once the source has the target's value, for example the item that the user selected. As in WPF, this also reads
// the errors of the source again, because not all models raise ErrorsChanged.
_Check_return_ HRESULT BindingExpression::OnSourceUpdated(_In_opt_ IInspectable* value, UINT32 revision)
{
    if (m_validatesOnNotifyDataErrors && GetIsAssociated())
    {
        auto errorInfo = value ? ctl::query_interface_cast<xaml_data::INotifyDataErrorInfo>(value) : nullptr;
        if (m_transferDepth > 0 || m_isValuePending)
        {
            if (m_valueRevision == revision)
            {
                m_spDataErrorValue = std::move(errorInfo);
                m_isValuePending = true;
            }
        }
        else
        {
            IFC_RETURN(RefreshDataErrors(errorInfo.Get(), revision));
        }
    }

    return S_OK;
}

_Check_return_ HRESULT BindingExpression::UpdateDataErrorSources(_In_opt_ xaml_data::INotifyDataErrorInfo* value, UINT32 revision)
{
    auto createHandler = [&](_In_opt_ const std::wstring* propertyName, _Outptr_result_maybenull_ DataErrorsChangedHandler** handler) -> HRESULT
    {
        *handler = nullptr;
        xaml_data::BindingMode mode = xaml_data::BindingMode_OneTime;
        IFC_RETURN(m_tpBinding->get_Mode(&mode));
        if (mode != xaml_data::BindingMode_OneTime)
        {
            IFC_RETURN(DataErrorsChangedHandler::Create(this, propertyName, handler));
        }
        return S_OK;
    };

    const UINT32 version = m_tpListener ? m_tpListener->GetLeafSourceVersion() : 0;
    if (version != m_leafSourceVersion)
    {
        m_leafSourceVersion = version;

        ctl::ComPtr<IInspectable> source;
        IFC_RETURN(m_tpListener->GetLeafSource(&source));
        auto errorInfo = source ? ctl::query_interface_cast<xaml_data::INotifyDataErrorInfo>(source.Get()) : nullptr;
        if (errorInfo || m_tpValidation)
        {
            IFC_RETURN(EnsureValidationState());

            ctl::ComPtr<DataErrorsChangedHandler> handler;
            IFC_RETURN(m_tpListener->GetLeafPropertyName(&m_tpValidation->m_propertyName));
            if (errorInfo)
            {
                IFC_RETURN(createHandler(&m_tpValidation->m_propertyName, &handler));
            }
            IFC_RETURN(m_tpValidation->Connect(m_tpValidation->m_source, errorInfo.Get(), handler.Get()));
        }
    }

    if (m_valueRevision == revision && (value || m_tpValidation))
    {
        IFC_RETURN(EnsureValidationState());

        if (m_tpValidation->m_value.Get().Get() != value)
        {
            ctl::ComPtr<DataErrorsChangedHandler> handler;
            if (value)
            {
                IFC_RETURN(createHandler(nullptr /* any property */, &handler));
            }
            IFC_RETURN(m_tpValidation->Connect(m_tpValidation->m_value, value, handler.Get()));
        }
    }

    // The model's event accessors are app code, and can have removed this binding.
    if (!GetIsAssociated())
    {
        DisconnectDataErrorSources();
    }

    return S_OK;
}

_Check_return_ HRESULT BindingExpression::OnDataErrorsChanged()
{
    ctl::ComPtr<BindingExpression> self(this);

    // For example, models often raise ErrorsChanged from the property's setter.
    if (m_transferDepth > 0)
    {
        m_haveDataErrorsChanged = true;
        return S_OK;
    }

    if (!TryPegTargetReference())
    {
        return S_OK;
    }
    auto pegGuard = wil::scope_exit([&] { UnpegTargetReference(); });

    if (m_tpValidation)
    {
        IFC_RETURN(UpdateDataErrors());
    }

    return S_OK;
}

// Reads the errors of the source property and of its value.
_Check_return_ HRESULT BindingExpression::UpdateDataErrors()
{
    m_haveDataErrorsChanged = false;
    const UINT32 revision = ++m_tpValidation->m_dataErrorsRevision;
    std::vector<ctl::ComPtr<IInspectable>> errors;
    HRESULT hr = GetDataErrors(m_tpValidation->m_source.Get().Get(), m_tpValidation->m_propertyName, errors);
    if (SUCCEEDED(hr))
    {
        hr = GetDataErrors(m_tpValidation->m_value.Get().Get(), std::wstring() /* the whole object */, errors);
    }

    if (FAILED(hr))
    {
        // The app's GetErrors failed. Keep the errors that are already shown.
        IFC_RETURN(ErrorHelper::ClearError());
        return S_OK;
    }

    // GetErrors is app code too. See SetDataErrors.
    if (GetIsAssociated() && m_tpValidation->m_dataErrorsRevision == revision)
    {
        IFC_RETURN(SetDataErrors(errors));
    }

    return S_OK;
}

// Adds and removes only what changed. New errors are added before old ones are removed, so that replacing an error does
// not pass through a state without errors. The order of the additions matches WPF.
_Check_return_ HRESULT BindingExpression::SetDataErrors(_In_ const std::vector<ctl::ComPtr<IInspectable>>& errors)
{
    std::vector<ctl::ComPtr<ValidationError>> toRemove;
    for (auto it = m_tpValidation->m_dataErrors.Begin(); it != m_tpValidation->m_dataErrors.End(); ++it)
    {
        toRemove.push_back((*it).Get());
    }

    std::vector<ctl::ComPtr<IInspectable>> toAdd;
    if (toRemove.empty())
    {
        toAdd = errors;
    }
    else
    {
        for (size_t i = errors.size(); i-- > 0;)
        {
            bool isKept = false;
            for (size_t j = toRemove.size(); j-- > 0 && !isKept;)
            {
                ctl::ComPtr<IInspectable> content;
                IFC_RETURN(toRemove[j]->get_ErrorContent(&content));
                IFC_RETURN(PropertyValue::AreEqual(content.Get(), errors[i].Get(), &isKept));
                if (isKept)
                {
                    toRemove.erase(toRemove.begin() + j);
                }
            }
            if (!isKept)
            {
                toAdd.push_back(errors[i]);
            }
        }
    }

    // If an event handler fails, finish the update before reporting that.
    HRESULT result = S_OK;
    const bool notify = m_tpBinding->NotifyOnValidationError();
    ctl::ComPtr<DependencyObject> target(GetTargetNoRef());

    // An event handler can remove this binding, and all of its errors with it. It can also change the source's errors, and
    // then this binding already has the new ones. Either way, there is nothing left to do here.
    const UINT32 revision = m_tpValidation->m_dataErrorsRevision;
    auto isSuperseded = [&] { return !GetIsAssociated() || m_tpValidation->m_dataErrorsRevision != revision; };

    for (const auto& content : toAdd)
    {
        ctl::ComPtr<ValidationError> error;
        IFC_RETURN(ValidationError::Create(content.Get(), ctl::iinspectable_cast(this), S_OK, &error));
        m_tpValidation->m_dataErrors.Append(error.Get());
        const HRESULT hr = Validation::AddError(target.Get(), error.Get(), notify);
        result = FAILED(result) ? result : hr;

        if (isSuperseded())
        {
            IFC_RETURN(result);
            return S_OK;
        }
    }

    for (const auto& error : toRemove)
    {
        IGNOREHR(m_tpValidation->m_dataErrors.Remove(error.Get()));
        const HRESULT hr = Validation::RemoveError(target.Get(), error.Get(), notify);
        result = FAILED(result) ? result : hr;

        if (isSuperseded())
        {
            break;
        }
    }

    IFC_RETURN(result);
    return S_OK;
}

// Replaces the error from updating the source. The new error is added first, as above.
_Check_return_ HRESULT BindingExpression::SetUpdateError(_In_opt_ ValidationError* error)
{
    // Creating the error can have run app code that removed this binding.
    if (!GetIsAssociated() || (!error && !m_tpValidation))
    {
        return S_OK;
    }

    IFC_RETURN(EnsureValidationState());
    m_isUpdateErrorOutdated = false;

    const bool notify = m_tpBinding->NotifyOnValidationError();
    ctl::ComPtr<DependencyObject> target(GetTargetNoRef());
    ctl::ComPtr<ValidationError> oldError(m_tpValidation->m_tpUpdateError.Get());
    m_tpValidation->SetUpdateError(error);

    // If an event handler fails, finish the update before reporting that.
    const HRESULT addResult = error ? Validation::AddError(target.Get(), error, notify) : S_OK;
    const HRESULT removeResult = oldError ? Validation::RemoveError(target.Get(), oldError.Get(), notify) : S_OK;
    IFC_RETURN(addResult);
    IFC_RETURN(removeResult);
    return S_OK;
}

// The value cannot be converted to the type of the source property. An error even if the binding does not validate on
// exceptions, as in WPF.
_Check_return_ HRESULT BindingExpression::ReportConversionError(HRESULT exception, _In_opt_ IInspectable* value)
{
    if (!m_isValidationEnabled || !GetIsAssociated())
    {
        return S_OK;
    }

    wrl_wrappers::HString message;
    ctl::ComPtr<IInspectable> content;
    ctl::ComPtr<ValidationError> error;
    const bool validatesOnExceptions = m_tpBinding->ValidatesOnExceptions();
    IFC_RETURN(GetConversionErrorMessage(value, message.GetAddressOf()));
    IFC_RETURN(PropertyValue::CreateFromString(message.Get(), &content));
    IFC_RETURN(ValidationError::Create(content.Get(), ctl::iinspectable_cast(this), validatesOnExceptions ? exception : S_OK, &error));
    IFC_RETURN(SetUpdateError(error.Get()));
    return S_OK;
}

// Called with the result of the source property's setter, before the error is cleared.
_Check_return_ HRESULT BindingExpression::ReportUpdateResult(HRESULT result)
{
    if (!m_isValidationEnabled || !GetIsAssociated())
    {
        return S_OK;
    }

    ctl::ComPtr<ValidationError> error;
    if (FAILED(result) && m_tpBinding->ValidatesOnExceptions())
    {
        wrl_wrappers::HString message;
        ctl::ComPtr<IInspectable> content;
        IFC_RETURN(GetExceptionMessage(&result, message.GetAddressOf()));
        IFC_RETURN(PropertyValue::CreateFromString(message.Get(), &content));
        IFC_RETURN(ValidationError::Create(content.Get(), ctl::iinspectable_cast(this), result, &error));
    }

    IFC_RETURN(SetUpdateError(error.Get()));
    return S_OK;
}

// Stops listening. This needs no target, so that a source does not keep calling after the target is gone.
void BindingExpression::DisconnectDataErrorSources()
{
    if (m_tpValidation)
    {
        IGNOREHR(m_tpValidation->Connect(m_tpValidation->m_source, nullptr, nullptr));
        IGNOREHR(m_tpValidation->Connect(m_tpValidation->m_value, nullptr, nullptr));
    }
    m_leafSourceVersion = 0;
}

// The binding is gone, and so are its errors. OnDetach cannot do this, because removing errors can run app code.
_Check_return_ HRESULT BindingExpression::OnDetached(_In_ DependencyObject* target)
{
    if (!m_tpValidation)
    {
        return S_OK;
    }

    std::vector<ctl::ComPtr<ValidationError>> errors;
    if (m_tpValidation->m_tpUpdateError)
    {
        errors.push_back(m_tpValidation->m_tpUpdateError.Get());
    }
    for (auto it = m_tpValidation->m_dataErrors.Begin(); it != m_tpValidation->m_dataErrors.End(); ++it)
    {
        errors.push_back((*it).Get());
    }
    m_tpValidation->SetUpdateError(nullptr);
    m_tpValidation->m_dataErrors.Clear();

    HRESULT result = S_OK;
    const bool notify = m_tpBinding->NotifyOnValidationError();
    for (const auto& error : errors)
    {
        const HRESULT hr = Validation::RemoveError(target, error.Get(), notify);
        result = FAILED(result) ? result : hr;
    }

    IFC_RETURN(result);
    return S_OK;
}
