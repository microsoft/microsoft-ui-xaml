// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

class CompNodeClipVisualIntegrationTests : public WEX::TestClass<CompNodeClipVisualIntegrationTests>
{
public:
    BEGIN_TEST_CLASS(CompNodeClipVisualIntegrationTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"VelocityTestPass:OneCoreStrict", L"Desktop")
        TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_SETUP(TestSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(FlowDirectionChangeOnTranslatedRoundedGridKeepsCornerClip)
        TEST_METHOD_PROPERTY(L"Description", L"A strict-mode Grid (CenterPoint facade) with rounded corners and a Translation, whose child is aligned to the start, is mirrored while its FlowDirection is RightToLeft; switching it to LeftToRight moves the child back to the left while the rounded corners still clip the child.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ThemeAnimationOfStrictElementRendersLikeUnanimatedTwin)
        TEST_METHOD_PROPERTY(L"Description", L"A PopInThemeAnimation targeting a strict-mode Rectangle (CenterPoint and Rotation facades) completes, and afterwards the animated Rectangle renders exactly like an identical Rectangle that was never animated (same fill, same rotated footprint, no leftover offset).")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ScrollViewerScrollsStrictContentAfterItsViewportCollapsedAndReturned)
        TEST_METHOD_PROPERTY(L"Description", L"A ScrollViewer scrolls its strict-mode content (Rotation facade) with ChangeView; after its viewport is collapsed to a height of 0 (the content stops being manipulatable but keeps rendering outside the bounds) and the fills of the content's bands change, restoring the viewport makes the content scrollable again: ChangeView reaches the new offset and the viewport shows the new fills with the band edge where that offset puts it.")
    END_TEST_METHOD()
};

} } } } } }
