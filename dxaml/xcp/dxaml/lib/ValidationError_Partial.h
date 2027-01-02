// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "ValidationError.g.h"

namespace DirectUI
{
    PARTIAL_CLASS(ValidationError)
    {
    public:
        static _Check_return_ HRESULT Create(
            _In_opt_ IInspectable* errorContent,
            _In_ IInspectable* bindingInError,
            HRESULT exception,
            _Outptr_ ValidationError** error);

        _Check_return_ HRESULT get_BindingInErrorImpl(_Outptr_result_maybenull_ IInspectable** value);
        _Check_return_ HRESULT get_ExceptionImpl(_Out_ HRESULT* value);

    private:
        // Weak: the binding expression owns its errors, so a strong reference would be a cycle.
        ctl::WeakRefPtr m_bindingInError;
        HRESULT m_exception = S_OK;
    };
}
