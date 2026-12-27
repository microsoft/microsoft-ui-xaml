// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Input { namespace Gestures {

class GestureEventArgsPositionIntegrationTests : public WEX::TestClass<GestureEventArgsPositionIntegrationTests>
{
public:
    BEGIN_TEST_CLASS(GestureEventArgsPositionIntegrationTests)
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_SETUP(TestSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(TappedEventArgsGetPositionIsRelativeToTheRequestedElement)
        TEST_METHOD_PROPERTY(L"Description", L"GetPosition on a TappedRoutedEventArgs that carries no pointer reports the window origin in the coordinate space of the element it is given: the window itself for null, minus the element's offset for a plain element, scaled for an element with a render transform, and zero for an element that is not in the tree.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(DoubleTappedEventArgsGetPositionIsRelativeToTheRequestedElement)
        TEST_METHOD_PROPERTY(L"Description", L"GetPosition on a DoubleTappedRoutedEventArgs that carries no pointer reports the window origin in the coordinate space of the element it is given: the window itself for null, minus the element's offset for a plain element, scaled for an element with a render transform, and zero for an element that is not in the tree.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(HoldingEventArgsGetPositionIsRelativeToTheRequestedElement)
        TEST_METHOD_PROPERTY(L"Description", L"GetPosition on a HoldingRoutedEventArgs that carries no pointer reports the window origin in the coordinate space of the element it is given: the window itself for null, minus the element's offset for a plain element, scaled for an element with a render transform, and zero for an element that is not in the tree.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(RightTappedEventArgsGetPositionIsRelativeToTheRequestedElement)
        TEST_METHOD_PROPERTY(L"Description", L"GetPosition on a RightTappedRoutedEventArgs that carries no pointer reports the window origin in the coordinate space of the element it is given: the window itself for null, minus the element's offset for a plain element, scaled for an element with a render transform, and zero for an element that is not in the tree.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(GestureEventArgsGetPositionWritesPublicApiCallEvents)
        TEST_METHOD_PROPERTY(L"Description", L"GetPosition on tapped, double-tapped, holding and right-tapped event args writes a PublicApiCall start event (HR 0) and a stop event with the call's HRESULT, also the RPC_E_WRONG_THREAD failure of a call from a thread without Xaml, while the Xaml provider is enabled.")
    END_TEST_METHOD()
};

} } } } } } }
