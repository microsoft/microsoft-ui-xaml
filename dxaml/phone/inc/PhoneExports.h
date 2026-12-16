// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

extern "C" {

HRESULT
XamlControlsPrepareDatePickerFlyout(
    _In_ IInspectable* pSourceDatePicker,
    _In_opt_ IInspectable* pExistingFlyout,
    _Outptr_ IInspectable** ppFlyout
    );


HRESULT
XamlControlsPrepareTimePickerFlyout(
    _In_ IInspectable* pSourceTimePicker,
    _In_opt_ IInspectable* pExistingFlyout,
    _Outptr_ IInspectable** ppFlyout
    );


HRESULT
XamlControlsGetListPickerSelection(
    _In_ IInspectable* pSourceComboBox,
    _Outptr_ IInspectable** ppSelectionResultOperation
    );


HRESULT
XamlControlsTestHookCreateLoopingSelector(
    _Outptr_ IInspectable** ppLoopingSelector
    );

} // extern "C"