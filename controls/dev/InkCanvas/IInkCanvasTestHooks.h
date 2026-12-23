// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#ifdef DBG
#include <unknwn.h>

// Per-canvas, UI-thread-only seam for the system composition engine tests.
MIDL_INTERFACE("A2C73FC3-A50D-4B73-B1FB-CF88014967D0")
IInkCanvasTestHooks : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE BypassXamlDevice() = 0;
    virtual HRESULT STDMETHODCALLTYPE IsSharedVisualAttached(_Out_ BOOL* attached) = 0;
};
#endif
