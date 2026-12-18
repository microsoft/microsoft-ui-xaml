// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Tools {

        // Covers the XamlBindingHelper statics that compiled x:Bind code calls but that the property-setter
        // tests in XamlBindingHelperTests do not: SuspendRendering/ResumeRendering, ConvertValue failures and
        // SetPropertyFromChar16/SetPropertyFromByte argument handling, plus default activation of static-only factories.
        class XamlBindingHelperStaticsIntegrationTests : public WEX::TestClass<XamlBindingHelperStaticsIntegrationTests>
        {
        public:
            BEGIN_TEST_CLASS(XamlBindingHelperStaticsIntegrationTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(VerifySuspendAndResumeRendering)
                TEST_METHOD_PROPERTY(L"Description", L"SuspendRendering stops an element (a Border, and an Image with a bitmap source) from being drawn without changing its layout, properties or image source, ResumeRendering draws it again, and both reject a null element.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyConvertValueRejectsUnconvertibleValue)
                TEST_METHOD_PROPERTY(L"Description", L"ConvertValue converts a string to the requested type and fails with E_INVALIDARG, naming the target type, when the value cannot be converted.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifySetPropertyFromChar16AndByteArguments)
                TEST_METHOD_PROPERTY(L"Description", L"SetPropertyFromChar16 stores the UTF-16 code unit on an Int32 property, and SetPropertyFromChar16/SetPropertyFromByte reject a null target object or property.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyStaticOnlyFactoriesAreNotActivatable)
                TEST_METHOD_PROPERTY(L"Description", L"Default activation through IActivationFactory::ActivateInstance fails without returning an instance for classes that only expose static members, and the same factories still serve those statics.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyDataContextObserverReceivesDataContext)
                TEST_METHOD_PROPERTY(L"Description", L"A DataTemplateComponent that implements IDataTemplateDataContextObserver gets every new data context of its element (entering the tree, a local value, clearing it, an inherited null) before the app's DataContextChanged handlers that were added after it.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyDataContextObserverFollowsTheAttachedComponent)
                TEST_METHOD_PROPERTY(L"Description", L"Data context changes go only to the component currently attached to the element, once per change, and not to components that were replaced or cleared or that don't implement IDataTemplateDataContextObserver.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyDataContextObserverStopsWhenItNoLongerNeedsChanges)
                TEST_METHOD_PROPERTY(L"Description", L"After IDataTemplateDataContextObserver.OnDataContextChanged returns false, as generated x:Bind code does once a host drives its bindings, the observer gets no more data context changes until a component is attached again.")
            END_TEST_METHOD()
        };

    }
} } } }
