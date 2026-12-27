// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Input { namespace Pointer {

        class PointerGestureInputCoverageIntegrationTests : public WEX::TestClass<PointerGestureInputCoverageIntegrationTests>
        {
        public:
            BEGIN_TEST_CLASS(PointerGestureInputCoverageIntegrationTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
                TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"a77e56a5-6336-4de8-840a-6750d0e0239c")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(DisablingAllGesturesMovesLaterTapsToInteractiveParent)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that after an element that raised Tapped turns off all its gestures, a later click on it still raises PointerPressed on it but raises Tapped on its parent, with the parent as source.")
                TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(DisablingTapWhilePressedSuppressesThatTap)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that a click whose PointerPressed handler turns IsTapEnabled off raises PointerPressed and PointerReleased but no Tapped on the element or its parent.")
                TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CompleteInManipulationStartedEndsManipulationImmediately)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that calling Complete() from ManipulationStarted during a mouse drag raises ManipulationCompleted right after ManipulationStarted, before any ManipulationDelta and while the button is pressed, and that the rest of the drag raises no further manipulation events.")
                TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(RepeatedCollapseDuringOneMoveRaisesPointerExitedOnce)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that an element under the mouse that is hidden twice from input event handlers during one pointer move raises PointerExited once, after the handlers, and is entered again once shown and hovered.")
                TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(ClosingIslandDuringScrollViewerAnimationUnloadsContent)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that closing a XAML island while its ScrollViewer content runs an animated view change unloads the content once and leaves the main window working.")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()
        };

    } } }
} } } }
