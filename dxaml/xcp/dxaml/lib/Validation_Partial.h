// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

//  Abstract:
//      WPF's System.Windows.Controls.Validation.

#pragma once

#include "Validation.g.h"

namespace DirectUI
{
    class ValidationError;
    class ValidationErrorCollection;

    // The validation state of an element, updated by its binding expressions. Validation.HasError is true exactly while
    // Validation.Errors is set; Errors holds the errors of all of the element's bindings, in the order they were added.
    class Validation
    {
    public:
        static _Check_return_ HRESULT AddError(_In_ DependencyObject* target, _In_ ValidationError* error, bool raiseEvent);
        static _Check_return_ HRESULT RemoveError(_In_ DependencyObject* target, _In_ ValidationError* error, bool raiseEvent);

        static bool HasError(_In_ DependencyObject* target);

    private:
        static _Check_return_ HRESULT TryGetErrors(_In_ DependencyObject* target, _Outptr_result_maybenull_ ValidationErrorCollection** errors);
        static _Check_return_ HRESULT RaiseErrorEvent(_In_ DependencyObject* target, _In_ ValidationError* error, xaml_controls::ValidationErrorEventAction action);
        static _Check_return_ HRESULT UpdateHasError(_In_ DependencyObject* target);
    };
}
