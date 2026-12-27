// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Adaptability {

    class VsmSetterRuntimeMutationTests : public WEX::TestClass<VsmSetterRuntimeMutationTests>
    {
    public:
        BEGIN_TEST_CLASS(VsmSetterRuntimeMutationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(SetterWithClearedTargetIsSkippedOnGoToState)
            TEST_METHOD_PROPERTY(L"Description", L"Validates (on both parser routes) that a VisualState setter added at runtime whose Target was then "
                L"cleared does not break GoToState: GoToState returns true, the state becomes current, the state's other setters "
                L"are applied and the target-less setter changes nothing. Giving the same setter a Target again makes it apply "
                L"the next time the state is entered.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SettingValueOnSetterAddedToActiveStateAppliesImmediately)
            TEST_METHOD_PROPERTY(L"Description", L"Validates (on both parser routes) that a value-less setter appended to the "
                L"currently active VisualState changes nothing, that assigning its Value applies it without another GoToState, "
                L"and that a setter given a Value while its state is inactive is only applied once that state is entered.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SetterWhoseTargetWasReleasedIsSkippedOnStateChanges)
            TEST_METHOD_PROPERTY(L"Description", L"A setter added to a VisualState that is then entered, whose explicit target element the app releases while the state is active, does not break later state changes: leaving and re-entering the state succeeds and the state's other setter is still unapplied and applied, whether the state is left in the same UI turn as the release or after XAML went idle.")
        END_TEST_METHOD()
    };

} } } } }
