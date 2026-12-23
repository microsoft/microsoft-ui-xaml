// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

//  Abstract:
//      WPF's System.Windows.Controls.Validation. See docs\design-notes\input-validation.md.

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

        // The value of Validation.Errors while there are no errors.
        static _Check_return_ HRESULT CreateEmptyErrors(_Outptr_ IInspectable** errors);

        static _Check_return_ HRESULT OnErrorTemplateChanged(_In_ DependencyObject* target);

        // The error messages, one per line, or null when there are none. Repeated messages are left out.
        static _Check_return_ HRESULT GetErrorText(_In_ DependencyObject* target, _Out_ HSTRING* text);

    private:
        static _Check_return_ HRESULT TryGetErrors(_In_ DependencyObject* target, _Outptr_result_maybenull_ ValidationErrorCollection** errors);
        static _Check_return_ HRESULT RaiseErrorEvent(_In_ DependencyObject* target, _In_ ValidationError* error, xaml_controls::ValidationErrorEventAction action);
        static _Check_return_ HRESULT UpdateHasError(_In_ DependencyObject* target);
        static _Check_return_ HRESULT UpdateErrorVisual(_In_ DependencyObject* target);
    };
}
