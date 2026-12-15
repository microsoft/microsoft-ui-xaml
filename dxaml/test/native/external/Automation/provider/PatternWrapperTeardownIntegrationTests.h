// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace Provider {

    // Verifies that XAML's UIA pattern provider objects stop forwarding to the app once their UIA window is gone or
    // once the automation peer that owned the pattern is destroyed, while a UIA client still holds them.
    class PatternWrapperTeardownIntegrationTests : public WEX::TestClass<PatternWrapperTeardownIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(PatternWrapperTeardownIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Test") // Matches the other UIA provider classes (per-test XAML initialization).
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyCorePatternWrappersFailAfterHostWindowClosed)
            TEST_METHOD_PROPERTY(L"Description", L"Invoke, Dock, ExpandCollapse, GridItem, Grid, MultipleView, RangeValue, ScrollItem, Scroll, SelectionItem, Selection, Toggle and Value providers fail without calling the app after their window closed.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTableTransformWindowWrappersFailAfterHostWindowClosed)
            TEST_METHOD_PROPERTY(L"Description", L"TableItem, Table, Transform/Transform2, Window, ItemContainer, VirtualizedItem and SynchronizedInput providers fail without calling the app after their window closed (SynchronizedInput.Cancel excluded: it checks only that its pattern is valid, not its window).")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTextAndAnnotationWrappersFailAfterHostWindowClosed)
            TEST_METHOD_PROPERTY(L"Description", L"Text, TextRange, TextChild and Annotation providers fail without calling the app after their window closed.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyDocumentPatternWrappersFailAfterHostWindowClosed)
            TEST_METHOD_PROPERTY(L"Description", L"Drag, DropTarget, ObjectModel, Spreadsheet, SpreadsheetItem and Styles providers fail without calling the app after their window closed.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCorePatternWrappersFailAfterPeerReleased)
            TEST_METHOD_PROPERTY(L"Description", L"The core pattern providers fail without calling the app after their automation peer was destroyed, while the window stays usable.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTableTransformWindowWrappersFailAfterPeerReleased)
            TEST_METHOD_PROPERTY(L"Description", L"TableItem, Table, Transform/Transform2, Window, ItemContainer, VirtualizedItem and SynchronizedInput providers (including Cancel) fail without calling the app after their peer was destroyed.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTextAndAnnotationWrappersFailAfterPeerReleased)
            TEST_METHOD_PROPERTY(L"Description", L"Text, TextRange, TextChild and Annotation providers fail without calling the app after their peer was destroyed, and live ranges reject the dead range as an argument.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyDocumentPatternWrappersFailAfterPeerReleased)
            TEST_METHOD_PROPERTY(L"Description", L"Drag, DropTarget, ObjectModel, Spreadsheet, SpreadsheetItem and Styles providers fail without calling the app after their peer was destroyed.")
        END_TEST_METHOD()
    };

} } } } } }
