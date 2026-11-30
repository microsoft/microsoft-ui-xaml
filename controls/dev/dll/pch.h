// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "pch-base.h"

// Basic WinRT ABI things -- without including all of WRL
#include <inspectable.h>
#include <hstring.h>
#include <eventtoken.h>
#include <activation.h>
#include <weakreference.h>
#include <guiddef.h>

#ifdef DBG
// Copied from dxaml\xcp\components\base\inc\AssertMacros.h to avoid taking a dependency.
#define XCPW(x) L##x

#define ASSERT(cond, ...) \
    do { \
        _Analysis_assume_(!!(cond)); \
        __pragma(warning(suppress:4127)) \
        if(!(cond)) \
        { \
            FAIL_ASSERT_HERE(XCPW(#cond)); \
        } \
    } \
    __pragma(warning(suppress:4127)) \
    while(0)

#define FAIL_ASSERT_HERE(x) \
    do { \
        __annotation(L"Debug", L"AssertFail", (x)); \
        DbgRaiseAssertionFailure(); \
    } \
    __pragma(warning(suppress:4127)) \
    while(0)

#define MUX_ASSERT(X) ASSERT(X) 
#define MUX_ASSERT_MSG(X, MSG) ASSERT(X)
#define MUX_ASSERT_NOASSUME(X) ASSERT(X)
#else
#define MUX_ASSERT(X)
#define MUX_ASSERT_MSG(X, MSG)
#define MUX_ASSERT_NOASSUME(X)
#endif //DBG

#define MUX_FAIL_FAST() RaiseFailFastException(nullptr, nullptr, 0);
#define MUX_FAIL_FAST_MSG(MSG) RaiseFailFastException(nullptr, nullptr, 0);

#include "gsl/gsl"

// Microsoft.UI.Xaml.h accesses LoadLibrary in its inline declaration of CreateXamlUiPresenter
// Accessing LoadLibrary is not always allowed (e.g. on phone), so we need to suppress that.
// We can do so by making this define prior to including the header.
#define CREATE_XAML_UI_PRESENTER_API
#include <Microsoft.UI.Xaml.Hosting.ReferenceTracker.h>
#include <Windows.Foundation.h>

#include <WindowsNumerics.h>

#include <strsafe.h>
#include <robuffer.h>

#include <TraceLoggingInterop.h>
#include <wil/common.h>

// STL
#include <vector>
#include <map>
#include <functional>

#define _USE_MATH_DEFINES
#include <cmath>
#define M_PI       3.14159265358979323846   // pi
#define M_PI_2     1.57079632679489661923   // pi/2

#define WI_IS_FEATURE_PRESENT(FeatureName) 1

#undef GetCurrentTime

#include "CppWinRTIncludes.h"

