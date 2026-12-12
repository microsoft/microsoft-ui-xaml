// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TextBox {

    // The ValidationErrors collection of an input validation control (empty-collection contract, ItemsSource and
    // indexer binding wrappers, adding and removing errors) and the InputValidationError/DataErrorsChangedEventArgs
    // factories.
    class InputValidationCollectionIntegrationTests : public WEX::TestClass<InputValidationCollectionIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(InputValidationCollectionIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyEmptyValidationErrorsContractAndFactories)
            TEST_METHOD_PROPERTY(L"Description", L"A derived InputValidationError and a DataErrorsChangedEventArgs keep the message/property name they were created with. On a TextBox's empty ValidationErrors every out-of-range SetAt/InsertAt/RemoveAt/RemoveAtEnd fails with E_BOUNDS without a change notification, IndexOf finds nothing, Clear raises exactly one Reset, and the collection stores and clears an attached property like any DependencyObject.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyValidationErrorsAsItemsSourceAndIndexerBinding)
            TEST_METHOD_PROPERTY(L"Description", L"An empty ValidationErrors collection used as ItemsControl.ItemsSource gives an empty Items collection (Size, First, GetView, IndexOf; a non-error IndexOf fails with E_NOINTERFACE), a Path=[0] binding on it shows its FallbackValue, Clear on the errors raises one Reset on Items, and clearing ItemsSource and the binding leaves Items and Content empty.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyValidationErrorsAppendRaisesValidationEventsAndRemove)
            TEST_METHOD_PROPERTY(L"Description", L"Adding errors to a loaded TextBox's ValidationErrors (Append, InsertAt at the start and at the end, a TwoWay [0] binding write, Clear of a single error) and removing them (RemoveAt, RemoveAtEnd of the last of several errors and of a single error) keeps the order, raises the matching collection notifications and one ValidationError Added/Removed event per error with that error, sets HasValidationErrors only while errors exist, and is mirrored by an ItemsControl and the [0] binding.")
        END_TEST_METHOD()
    };

}}}}}}
