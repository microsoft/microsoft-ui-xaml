// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "ValidationError_Partial.h"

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
