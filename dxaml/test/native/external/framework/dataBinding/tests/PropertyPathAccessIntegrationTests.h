// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace DataBinding {

    class PropertyPathAccessIntegrationTests : public WEX::TestClass<PropertyPathAccessIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(PropertyPathAccessIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(TwoWayBindingWritesBackToDependencyObjectSource)
            TEST_METHOD_PROPERTY(L"Description", L"Validates, for each PerfOptIn row (classic and inline property-path accessor), that a TwoWay binding whose path ends on a DependencyObject source property writes target changes back to that property and keeps reading source changes.")
            TEST_METHOD_PROPERTY(L"Data:PerfOptIn", L"{true,false}")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(BindingFollowsSourceDependencyPropertyChanges)
            TEST_METHOD_PROPERTY(L"Description", L"Validates, for each PerfOptIn row (classic and inline property-path accessor), that a OneWay binding follows changes of the bound DependencyObject property, ignores changes of other properties of the source and stops following after the binding is cleared.")
            TEST_METHOD_PROPERTY(L"Data:PerfOptIn", L"{true,false}")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(BindingReconnectsWhenIntermediateSourceIsReplaced)
            TEST_METHOD_PROPERTY(L"Description", L"Validates, for each PerfOptIn row (classic and inline property-path accessor), that a two-step binding path follows a replacement of the intermediate object by an object of the same type and of a different type, ignores the replaced object, and falls back to the property default when the intermediate object is cleared.")
            TEST_METHOD_PROPERTY(L"Data:PerfOptIn", L"{true,false}")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DataContextBindingResolvesFromParentDataContext)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a binding on FrameworkElement.DataContext resolves against the parent's DataContext (not its own), does not resolve while the element has no parent, and that descendants inherit the bound DataContext.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(BoundDataContextChildTracksAncestorDataContextChanges)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that when an ancestor's DataContext changes, an element whose DataContext is bound re-evaluates it and descendants receive only the re-evaluated value (never the ancestor's DataContext object) through DataContextChanged, while entering the tree and on each later change.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(BindingReconnectsTypeSpecificPropertyAcrossSourceTypes)
            TEST_METHOD_PROPERTY(L"Description", L"Validates, for each PerfOptIn row (classic and inline property-path accessor), that a Child.Text binding follows TextBox.Text after the TextBlock child is replaced by a TextBox, keeps following after a same-type replacement, follows TextBlock.Text again after replacing it back, and ignores replaced children.")
            TEST_METHOD_PROPERTY(L"Data:PerfOptIn", L"{true,false}")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DataContextBindingInsideInlineUIContainerUsesVisualParent)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a {Binding} on the DataContext of an element hosted by an InlineUIContainer in a RichTextBlock (logical parent is not a FrameworkElement) resolves against the RichTextBlock's DataContext, and that descendants inherit it.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SourceBoundDataContextIsForwardedOnAncestorDataContextChange)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that when an ancestor's DataContext changes, an element whose DataContext is bound to an explicit Source keeps its bound value and forwards that value (never the ancestor's new DataContext) to its descendants' DataContext, bindings and DataContextChanged notifications, and that changing the bound source updates them.")
        END_TEST_METHOD()
    };

} } } } } }
