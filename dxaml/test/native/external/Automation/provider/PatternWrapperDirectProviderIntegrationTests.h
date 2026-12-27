// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace Provider {

    // Calls XAML's UIA pattern provider objects directly (as a UIA client's provider proxy would) to verify their COM
    // interface and argument contracts.
    class PatternWrapperDirectProviderIntegrationTests : public WEX::TestClass<PatternWrapperDirectProviderIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(PatternWrapperDirectProviderIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Test") // Matches the other UIA provider classes (per-test XAML initialization).
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyPatternWrappersRejectUnsupportedInterfaces)
            TEST_METHOD_PROPERTY(L"Description", L"Every pattern provider object answers its own pattern's interfaces and IUnknown with one identity and rejects every other UIA pattern provider interface and the element provider interfaces with E_NOINTERFACE.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyRepeatedPatternRequestsStayIndependentlyUsable)
            TEST_METHOD_PROPERTY(L"Description", L"Repeated requests for a pattern while earlier provider objects are alive each give a usable provider; releasing one does not affect another, and a request after every reference is gone still works.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPatternsSharingOneObjectReachTheirOwnMembers)
            TEST_METHOD_PROPERTY(L"Description", L"When one app object provides Invoke and ObjectModel (or CustomNavigation), requesting ObjectModel (or CustomNavigation) first and Invoke second gives providers that each call only their own pattern's members.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyWrapperGettersHandleNullOutPointerWithoutCallingApp)
            TEST_METHOD_PROPERTY(L"Description", L"Annotation, Drag, DropTarget, ObjectModel, SpreadsheetItem and Styles getters handle a null output pointer (no-op or rejection) without calling the app.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTextRangeWrapperRejectsForeignRangesAndUnsupportedAttributes)
            TEST_METHOD_PROPERTY(L"Description", L"A text range rejects ranges that XAML did not create and fails FindAttribute for the AnnotationObjects/Link attributes (not supported by XAML yet; update once supported), without calling the app.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyProvidersRejectNullOutputsAndMalformedArrayValues)
            TEST_METHOD_PROPERTY(L"Description", L"The XAML window provider (GetRuntimeId, Navigate, ElementProviderFromPoint, GetFocus) and an element provider (Navigate) reject a null output pointer with E_INVALIDARG, and a text range rejects a FindAttribute value that is a null, two-dimensional or wrongly typed SAFEARRAY with E_INVALIDARG without calling the app; the same calls with valid arguments succeed.")
        END_TEST_METHOD()
    };

} } } } } }
