// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Window {

    class DesktopWindowImplCoverageIntegrationTests : public WEX::TestClass<DesktopWindowImplCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(DesktopWindowImplCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyDpiChangedMessageMovesWindowToSuggestedRectAndKeepsSizeConstraints)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that WM_DPICHANGED moves and resizes a Window to the suggested rectangle, raises SizeChanged once with the new client size, applies a suggested width below MinWidth before the constraints are restored, and leaves the app's Min/Max size constraints in force on the presenter.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyActivateRestoresMinimizedWindowAndCoreWindowStaysNull)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that Window.Activate restores a minimized Window to its previous restored or maximized state and raises VisibilityChanged, and that Window.CoreWindow is null while the Window is open and throws after Close.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyMouseClickOnInactiveWindowRaisesPointerActivated)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a mouse click on the caption of an inactive Window raises Activated with PointerActivated on it and Deactivated on the previously active Window.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCloseDuringDeferredResizeOnPresenterReturnKeepsPresenterConstraints)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that when a SizeChanged handler closes the Window during the Width resize deferred until the overlapped presenter returns, the closed Window does not push its newer MinWidth to the presenter.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyHugeFiniteMaxSizeSaturatesPresenterMaximum)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a finite MaxWidth/MaxHeight too large for Int32 pixels is stored as set and saturates the presenter maximum at Int32.MaxValue without resizing the Window, while a normal MaxWidth maps to client pixels plus the frame.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPresenterAndDpiChangesDuringCloseAreIgnored)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a presenter change and a WM_DPICHANGED made from a VisibilityChanged(false) handler while the Window closes neither apply its pending Width nor clear its MinWidth constraint on the presenter.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTabWithoutFocusableElementKeepsFocusInWindow)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that Tab and Shift+Tab in a Window whose content has no tab stop keep keyboard focus inside the Window without focusing an element, and that Tab from the last of two tab stops wraps to the first.")
        END_TEST_METHOD()
    };

} } } } } }