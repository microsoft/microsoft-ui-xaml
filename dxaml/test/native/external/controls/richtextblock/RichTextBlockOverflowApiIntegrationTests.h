// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace RichTextBlock {

    // Public API of RichTextBlockOverflow: hit testing of its own text and its automation peer.
    class RichTextBlockOverflowApiIntegrationTests : public WEX::TestClass<RichTextBlockOverflowApiIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(RichTextBlockOverflowApiIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyOverflowGetPositionFromPointMapsToOverflowCharacters)
            TEST_METHOD_PROPERTY(L"Description", L"RichTextBlockOverflow.GetPositionFromPoint maps points in the overflow to the closest character edge of the text the overflow displays (also before, after and below its lines) and returns null for an overflow without a source.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyOverflowAutomationPeerReportsOnlyTextPattern)
            TEST_METHOD_PROPERTY(L"Description", L"The automation peer of a RichTextBlockOverflow is a Text control that provides the Text pattern only while the overflow has a source, whose document range holds only the text the overflow shows, and no other pattern.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()
    };

} } } } } }
