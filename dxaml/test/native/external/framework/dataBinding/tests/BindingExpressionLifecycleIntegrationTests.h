// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace DataBinding {

    class BindingExpressionLifecycleIntegrationTests : public WEX::TestClass<BindingExpressionLifecycleIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(BindingExpressionLifecycleIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(ClearedDataContextBindingCanBeReboundRepeatedly)
            TEST_METHOD_PROPERTY(L"Description", L"Clearing a FrameworkElement.DataContext binding restores the inherited DataContext (for the element and its descendants) and a new DataContext binding can be set again, repeatedly, on the same element.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ClearedTwoWayTextBoxBindingNoLongerUpdatesSource)
            TEST_METHOD_PROPERTY(L"Description", L"A TwoWay TextBox.Text binding (default LostFocus trigger) and a TwoWay CheckBox.IsChecked binding with UpdateSourceTrigger=LostFocus write back only when focus leaves; after ClearValue (TextBox) or replacement by a OneWay binding (CheckBox), pending and later target edits are no longer written to the source when focus leaves, and the replacement binding still flows source changes to the target.")
            TEST_METHOD_PROPERTY(L"Data:XamlOptionalChanges", L"{BindingValidation:true;BindingValidation:false}")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ClearingPendingElementNameBindingBeforeLoadDetachesIt)
            TEST_METHOD_PROPERTY(L"Description", L"An ElementName binding set on an element outside any namescope stays pending until the element loads; clearing it before load removes it for good (the local value set afterwards survives loading and later source changes) while an identical uncleared binding resolves the name on load and tracks the source. Runs on both parser routes.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ClearingPendingElementNameBindingOnBrushBeforeMentorLoads)
            TEST_METHOD_PROPERTY(L"Description", L"An ElementName binding on a brush owned by an element outside any namescope stays pending until the owning element loads; clearing it before load leaves the brush at its default Opacity with no local value, while an identical uncleared brush binding resolves on load and tracks the source. Runs on both parser routes.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ElementNameBindingOnUserControlBrushUsesUserControlMentor)
            TEST_METHOD_PROPERTY(L"Description", L"An ElementName binding on the Background brush of a UserControl resolves the name in the namescope the UserControl lives in, and follows later changes of the named source. Runs on both parser routes.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ElementNameOnUserControlBrushesSearchesMatchingNamescope)
            TEST_METHOD_PROPERTY(L"Description", L"For a UserControl whose content has its own namescope (Application.LoadComponent) and that lives in an outer namescope defining the same name, an ElementName binding on the UserControl's Background brush resolves the name in the outer namescope, while a brush in UserControl.Resources resolves it in the UserControl's own namescope and does not find names defined only outside; both bindings follow later changes of their sources.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(UpdateSourceWithUnresolvedPathIsNoOp)
            TEST_METHOD_PROPERTY(L"Description", L"BindingExpression.UpdateSource on a TwoWay Explicit binding whose path does not exist on the source does not throw and changes neither the source nor the target, while the same call on a binding with a resolvable path writes the target value to the source.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ExpressionKeptAfterTargetReleaseIgnoresSourceChanges)
            TEST_METHOD_PROPERTY(L"Description", L"Binding expressions that the app keeps after releasing their target elements: while a target is alive a source change updates it; once the target elements no longer exist, changing a DependencyObject source property and a CollectionViewSource's Source does not throw, and the expressions still report their DataItem.")
        END_TEST_METHOD()
    };

} } } } } }
