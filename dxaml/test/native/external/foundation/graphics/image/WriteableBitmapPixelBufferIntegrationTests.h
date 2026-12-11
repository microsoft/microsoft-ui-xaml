// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

class WriteableBitmapPixelBufferIntegrationTests : public WEX::TestClass<WriteableBitmapPixelBufferIntegrationTests>
{
public:
    BEGIN_TEST_CLASS(WriteableBitmapPixelBufferIntegrationTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"VelocityTestPass:OneCoreStrict", L"Desktop")
        TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_SETUP(TestSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(PixelBufferReportsFixedLengthAndRefreshesOnSameLength)
        TEST_METHOD_PROPERTY(L"Description", L"A WriteableBitmap's PixelBuffer has Capacity and Length of width*height*4; pixels written without Invalidate are not shown, setting Length to its own value shows them, and any other Length fails with E_FAIL and leaves the buffer unchanged.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(WriteableBitmapAndPixelBufferExposeTheirInterfaces)
        TEST_METHOD_PROPERTY(L"Description", L"The PixelBuffer answers QueryInterface for IBuffer with the same object and E_NOINTERFACE for an unrelated interface, and lists IBuffer and IBufferByteAccess; the WriteableBitmap reports its runtime class and interface, can be cast back from Image.Source and keeps attached property values set through AutomationProperties and through DependencyObject.SetValue.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(EstimatedImageSizeIncludesWriteableBitmapPixels)
        TEST_METHOD_PROPERTY(L"Description", L"IMemoryInfoPrivate.GetEstimatedSizeOfDescendantImages reports nothing for a panel without images and at least width*height*4 bytes for each WriteableBitmap shown under it.")
    END_TEST_METHOD()
};

} } } } } }
