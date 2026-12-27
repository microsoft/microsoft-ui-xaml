// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace WrapGrid {

    class WrapGridLayoutRulesIntegrationTests : public WEX::TestClass<WrapGridLayoutRulesIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(WrapGridLayoutRulesIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyInsertionIndexesFollowWrapLayout)
            TEST_METHOD_PROPERTY(L"Description", L"IInsertionPanel.GetInsertionIndexes on a WrapGrid items host returns the item before/after the drop point by the half-item rule along each line, in both orientations, with one item per line and for an empty host.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyChildrenAlignmentAndShrinkRewrap)
            TEST_METHOD_PROPERTY(L"Description", L"Right/Bottom and Stretch children alignment offset and justify the items within the available size (desired size clamped to it), and shrinking the available width rewraps the items.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyUnconstrainedWrapGridRewrapsOnItemChanges)
            TEST_METHOD_PROPERTY(L"Description", L"A WrapGrid measured with infinite space recomputes its items per line when items are added or removed, honoring MaximumRowsOrColumns, and items inserted at the start of a GridView with theme transitions settle in wrap order.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCtrlWheelZoomOutStartsFromItemUnderPointer)
            TEST_METHOD_PROPERTY(L"Description", L"Ctrl+mouse wheel zoom-out of a SemanticZoom whose zoomed-in GridView uses a WrapGrid reports the item under the pointer as the view change source item.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()
    };

} } } } } }