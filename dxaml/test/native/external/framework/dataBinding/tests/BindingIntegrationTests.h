// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

#include <memory>
#include <CustomMetadataRegistrar.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace DataBinding {
        class BindingIntegrationTests
        {
        public:
            BEGIN_TEST_CLASS(BindingIntegrationTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(CanBindBackgroundToSolidColorBrush)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Ensure Binding Grid.Background to a data source of property type SolidColorBrush doesn't throw cast exception")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanUpdateTwoWayBindingOnTextBox)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Ensure Setting TextBox.Text on two-way binding target pushes value back to source")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanUpdateOneWayBindingWithValueConverter)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Ensure updating a one-way Binding through a ValueConverter updates the target, but not the width")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanBindToEnumProperty)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Ensure binding to an enum property works")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanBindObjectToString)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Ensure we can bind properties to non DPs")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanDefineAttachedPropertyBindingInCode)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Ensure that attached property bindings defined in code work properly")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanDefineAttachedPropertyBindingInXaml)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Ensure that binding and template binding to attached properties work")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(DataSourceConversions)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Test data conversions")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(BindingWithElementName)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Test Binding using ElementName")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanManuallyPropagateDataContext)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Create a panel with a data bound TextBlock. Manually handle the panel's DataContextChanged event and verify both that we can manually set a property and that when we set the Handled flag to true the bindings aren't automatically applied")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanSetDataContext)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Create a tree with one node, set data context property, verify binding propagates")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanSetDataContextViaSetValue)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Create a tree with one node, set data context via SetValue, verify binding propagates")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanUpdateViaInpc)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Create a tree with one node, set data context and binding, verify property changed event updates binding")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanUpdateOnlyAfterSettingDataContext)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Create a tree with one node, set binding, verify unchanged value, then set data context and verify the binding propagated")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanClearValueByClearingDataContext)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Create a tree with one node, set binding and data context, verify binding propagates, then clear data context and verify the value is cleared")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanSetDataContextAtMultipleLevels)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Create a tree with multiple levels, set some data contexts at various levels, and verify that the correct bindings propagate")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanLocalValueOverrideBinding)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Create a tree set data context on root, create a binding on the leaf, then override that binding and verify the explicit value sticks")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanSetDataContextForCompiledBinding)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Set a compiled binding before and after setting DataContext and verify the value propagates")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanUseStringDataContextForCompiledBinding)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Verify a compiled binding supports a DataContext that does not expose a weak reference")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanIgnoreSourceChangesDuringCompiledBindingEvaluation)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Verify a source notification raised by the compiled binding getter does not re-enter the getter")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanReplaceCompiledBindingDuringTargetRefresh)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Verify a target property callback can replace a compiled binding during target refresh")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanUpdateTwoWayCompiledBinding)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Verify a compiled binding setter writes target changes to the current DataContext without recursive updates")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanReplaceTwoWayCompiledBindingWithOneWay)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Verify a getter-only compiled binding replaces and detaches an existing TwoWay compiled binding")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanChangeDataContextForCompiledBinding)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Change a compiled binding's DataContext object and verify it follows the new source")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CannotChangeDataContextDuringCompiledBindingEvaluation)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Verify changing DataContext from a compiled binding getter fails with an invalid operation")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanSetDataContextViaSetValueForCompiledBinding)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Set a compiled binding before and after setting DataContext via SetValue and verify the value propagates")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanSetCompiledBindingDataContextAtMultipleLevels)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Verify compiled bindings follow local and inherited DataContext changes at multiple levels")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanLocalValueOverrideCompiledBinding)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Override a compiled binding with a local value and verify later source changes do not replace it")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanOverwriteClassicAndCompiledBindings)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Verify classic and compiled bindings replace one another on the same target property")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanContentPresenterUpdateContentBinding)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Create a Binding for ContentPresenter.Content and ensure that the Content template is created on first layout.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanCreateRelativeSourceTemplatedParentBindingInCode)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Create a RelativeSource TemplatedParent binding in a ControlTemplate in code")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanBindRelativeSourceTemplatedParentInDataTemplateInControlTemplate)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Create a RelativeSource TemplatedParent binding in a DataTemplate in a ControlTemplate and verify that the binding resolves to the template parent")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanBindRelativeSourceTemplatedParentInItemsPanelTemplateInControlTemplate)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Create a RelativeSource TemplatedParent binding in an ItemsPanelTemplate in a ControlTemplate and verify that the binding resolves to the template parent (the ItemsPresenter)")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanMoveRelativeSourceTemplatedParentBindingTarget)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Create a RelativeSource TemplatedParent binding, then move that binding target into another ControlTemplate and verify the binding still resolves correctly")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanUpdateRelativeSourceTemplatedParentBindingWithValueConverter)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Create a RelativeSource TemplatedParent binding, and verify it updates through a value converter")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(ValidateValueConverterParameters)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Validate that all the correct parameters are forwarded to a ValueConverter")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanValueConverterExceptionPropagateToApp)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Validate that an exception thrown by a ValueConverter propagates to the app")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanValueConverterHandleSpecialXamlTypes)
                TEST_METHOD_PROPERTY(L"Description",
                    L"ValueConverters need to perform a type lookup, and Point, Rect, and Size need special handling")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanUnresolvedPropertyPathUseFallbackValue)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Create a binding that can't resolve its target property and verify the FallbackValue is picked up instead")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanTypeConversionFailureUseFallbackValue)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Verify that a FallbackValue is used when a TypeConverter fails, and ignored when it succeeds")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanTwoWayBindingRespectUpdateSourceProperty)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Verify that a TwoWay Binding doesn't automatically update the source if UpdateSourceTrigger::Explicit is set")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanTwoWayBindingRespectUpdateSourcePropertyWithValueConverter)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Verify that a TwoWay Binding doesn't automatically update the source if UpdateSourceTrigger::Explicit is set via a ValueConverter")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanTargetNullValueUpdateTarget)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Verify that TargetNullValue is picked up when the source is null")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanTargetNullValueUpdateSource)
                TEST_METHOD_PROPERTY(L"Description",
                L"Verify that a TwoWay binding sets null on the source when the target picks up the TargetNullValue")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanGetBindingExpressionGetBinding)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Verify that GetBindingExpression returns non-null when a binding is set")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanGetBindingExpressionForCompiledBinding)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Verify that GetBindingExpression does not expose a compiled binding")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanBindToCollectionIndexer)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Verify that binding to a collection with an indexer works")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanBindToUserControlContentProperty)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Verify that binding UserControl.ContentProperty with a string will not crash the app.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(DoesFloatBindingExpressionTriggerChange)
                TEST_METHOD_PROPERTY(L"Description",
                L"Verify when a binding expression is set for a DOUBLE property and it evaluates to the "
                L"default value that it doesn't trigger a property change notification")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(DoesBindingExpressionPersistAfterCoercion)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Verify that a binding expression isn't forgotten when Value is coerced so that it falls within a range")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanTemplateBindCoreSourcePropertyToCustomTargetProperty)
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanBindChildInDependencyObjectCollection)
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanBindToAnimation)
                // WPF_HOSTING_MODE_FAILURE - Animates to incorrect value, needs investigation.
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"UAP")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyDataTemplateExtensions)
                TEST_METHOD_PROPERTY(L"Description", L"Verify that ExtensionInstance and IDataTemplateExtension function properly.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanUseThemeResourceBindingBetweenColorPropertyAndSolidColorBrushValue)
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(DataContextChangesInParentChildTree)
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(InheritanceContextChange)
                TEST_METHOD_PROPERTY(L"Description", L"Test when an InheritanceContext change occurs, to start binding")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(DataContextObjectIdentity)
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanConvertFromStringToPrimitiveType)
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanConvertFromStringToRefType)
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanConvertFromStringToEnumType)
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanConvertFromTypeToType)
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanCreateTwoWayBindingToTextBlocks)
                TEST_METHOD_PROPERTY(L"BVT", L"True")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(TestBindingUpdatesOnDO)
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CanCombineDataContextChangedEventWithDataContextBindingOnSameElement)
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifySyncUpdatesFromBinding)
                TEST_METHOD_PROPERTY(L"Description",
                L"Core properties sent async change notifications in Blue, unless they"
                L"were set from the framework side. This was breaking TwoWay bindings in some apps")
                TEST_METHOD_PROPERTY(L"BVT", L"True")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(BindingWithMatchingSubstringPropertyName)
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(BindingCustomPropertyProviderOneWayIndexLookup)
            END_TEST_METHOD()
            BEGIN_TEST_METHOD(BindingIVectorOneWayIndexLookup)
            END_TEST_METHOD()
            BEGIN_TEST_METHOD(BindingIVectorIndexLookupTwoWayConverter)
            END_TEST_METHOD()
            BEGIN_TEST_METHOD(BindingIMapKeyLookupTwoWayConverter)
            END_TEST_METHOD()
            BEGIN_TEST_METHOD(BindingCustomPropertyProviderIntLookupTwoWayConverter)
            END_TEST_METHOD()
            BEGIN_TEST_METHOD(DataContextChangedPreservesObjectIdentity)
            END_TEST_METHOD()
            BEGIN_TEST_METHOD(CanBindToComposedDOWithoutTypeInfo)
            END_TEST_METHOD()
            BEGIN_TEST_METHOD(CanBindIncompatibleObjectToUnknownTypeProperty)
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(PropertyPathSteps)
                TEST_METHOD_PROPERTY(L"Description", L"Verify Property Path steps")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewBinding)
                TEST_METHOD_PROPERTY(L"Description", L"Verify binding to CollectionView")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceShaping)
                TEST_METHOD_PROPERTY(L"Description", L"Verify experimental CollectionViewSource Filter, SortDescriptions and GroupDescriptions")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewShapingInterface)
                TEST_METHOD_PROPERTY(L"Description", L"Verify a shaped CollectionViewSource view implements ICollectionViewShaping, has descriptor collections of its own and reshapes in place")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceDeferRefresh)
                TEST_METHOD_PROPERTY(L"Description", L"Verify CollectionViewSource.DeferRefresh batches descriptor and source changes into one recompute when the outermost deferral closes")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceCustomSort)
                TEST_METHOD_PROPERTY(L"Description", L"Verify CollectionViewSource.CustomSort orders the view, replaces and is replaced by SortDescriptions as in WPF, and a throwing comparer leaves the rows")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceCopiesRulesToView)
                TEST_METHOD_PROPERTY(L"Description", L"Verify the CollectionViewSource copies its rules into its view, as WPF does: view edits stay on the view, a new Source gets the CollectionViewSource's rules, any CollectionViewSource change copies every rule (so adding a Filter handler restores its sort over a view edit), and a shared group description regroups every view holding it")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceCustomSortHandover)
                TEST_METHOD_PROPERTY(L"Description", L"Verify CollectionViewSource.CustomSort is copied to the view, clearing it clears only a copied comparer, and rule changes under nested deferrals recompute the view once")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceNewViewDuringCopy)
                TEST_METHOD_PROPERTY(L"Description", L"Verify a view created while rules are copied into the old one (a Filter handler sets Source) is published with every rule, and the running copy leaves a consumer's sort on it")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceCopyPassLimit)
                TEST_METHOD_PROPERTY(L"Description", L"Verify a view SortDescriptions handler that replaces the CollectionViewSource's sort after every copy stops after the copy pass limit with an error, leaves the view with the last completed copy, and the next change copies the rest")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceCopyFailsPartway)
                TEST_METHOD_PROPERTY(L"Description", L"Verify a copy that fails partway propagates the failure, the CollectionViewSource keeps its rules, and the kinds not copied are copied with the next change")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceCopyWhenHandlerShrinksRules)
                TEST_METHOD_PROPERTY(L"Description", L"Verify a view SortDescriptions handler that removes a CollectionViewSource sort while the sorts are copied raises no error, and the view ends with the CollectionViewSource's sorts")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceRefreshCopiesPendingRules)
                TEST_METHOD_PROPERTY(L"Description", L"Verify Refresh on a CollectionViewSource copies the kinds of rule a failed copy left pending")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceSharedRulesDoNotLeakViews)
                TEST_METHOD_PROPERTY(L"Description", L"Verify views that hold a CustomSort and a GroupDescription shared with another CollectionViewSource are destroyed once their CollectionViewSource replaces its Source or is released")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceGroupConverter)
                TEST_METHOD_PROPERTY(L"Description", L"Verify PropertyGroupDescription.Converter maps property values to group keys")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceCustomGroupDescription)
                TEST_METHOD_PROPERTY(L"Description", L"Verify a GroupDescription subclass groups through its GroupNameFromItem and NamesMatch overrides, as in WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceWpfParityMembers)
                TEST_METHOD_PROPERTY(L"Description", L"Verify the WPF members CanSort/CanFilter/CanGroup, the Culture DependencyProperty, ICollectionViewGroup2, collection group names and GroupDescription.OnPropertyChanged")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceGroupNames)
                TEST_METHOD_PROPERTY(L"Description", L"Verify GroupDescription.GroupNames groups come first, in order, and stay when empty, as in WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceMarkup)
                TEST_METHOD_PROPERTY(L"Description", L"Verify CollectionViewSource descriptors, IsLive*Requested and Live*Properties can be declared in XAML, and a held SortDescription is sealed")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceIncrementalUpdates)
                TEST_METHOD_PROPERTY(L"Description", L"Verify a flat shaped view applies source Add, Remove and Replace as matching vector changes at sorted positions instead of a Reset")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceGroupedIncrementalUpdates)
                TEST_METHOD_PROPERTY(L"Description", L"Verify a grouped view applies source Add, Remove and Replace to its groups as WPF ListCollectionView does: items join their group at their sorted position, new groups are inserted, emptied groups are removed, with no Reset")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceMultiLevelGroups)
                TEST_METHOD_PROPERTY(L"Description", L"Verify several GroupDescriptions nest groups as WPF CollectionViewGroups do, and source changes update every level incrementally")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceGroupSort)
                TEST_METHOD_PROPERTY(L"Description", L"Verify PropertyGroupDescription.SortDescriptions and CustomSort order the groups at their level, as WPF GroupDescription does")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceGroupOrderFollowsSortAndClear)
                TEST_METHOD_PROPERTY(L"Description", L"Verify groups follow first-appearance order of the sorted items, and return to source order when the sort is cleared on the CollectionViewSource or on the view")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceGroupItemCountOrderIncremental)
                TEST_METHOD_PROPERTY(L"Description", L"Verify an added item's new group under an ItemCount group order is placed as a Refresh places it, ties included, with no Reset")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceGroupCustomSortGetsGroups)
                TEST_METHOD_PROPERTY(L"Description", L"Verify a group CustomSort compares the groups (ICollectionViewGroup2), as WPF's compares CollectionViewGroups: a new group with ItemCount 0 on load and on an added item, placed once, at every level")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceGroupOrderSortsExplicitGroups)
                TEST_METHOD_PROPERTY(L"Description", L"Verify a group order (SortDescriptions or CustomSort) orders the GroupNames groups with the others, GroupNames order breaking ties, and without one they come first, as in WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceUpperGroupCountsWhileLoading)
                TEST_METHOD_PROPERTY(L"Description", L"Verify an upper-level group's ItemCount counts the items added to it while a recompute loads, as WPF's does, so a group CustomSort sees it")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceGroupItemCountOrderMovesGroup)
                TEST_METHOD_PROPERTY(L"Description", L"Verify a source change that leaves one group out of its ItemCount order moves that group (a removal and an insertion), with no Reset, keeping the current item, and the result is what a Refresh gives")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceFirstItemCurrency)
                TEST_METHOD_PROPERTY(L"Description", L"Verify the first item added to an empty shaped view whose currency is after the last item puts the currency before it, as WPF does, raising the currency properties and not CurrentChanged")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceFirstItemCurrencyWithNestedInsert)
                TEST_METHOD_PROPERTY(L"Description", L"Verify that when a VectorChanged handler inserts a second item while the first item's insertion into an empty shaped view is raised, the currency properties are still raised and match the final currency")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceDeferRefreshPublishesViewOnce)
                TEST_METHOD_PROPERTY(L"Description", L"Verify a new View asked for under a CollectionViewSource DeferRefresh (Source set) is not published until the deferral closes, then once, with the rules, as in WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceCultureAndStringComparison)
                TEST_METHOD_PROPERTY(L"Description", L"Verify CollectionViewSource.Culture orders strings by that culture and PropertyGroupDescription.StringComparison matches group names")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewShapingSourceCollection)
                TEST_METHOD_PROPERTY(L"Description", L"Verify ICollectionViewShaping.SourceCollection is the collection the view was created over")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceFilterEvent)
                TEST_METHOD_PROPERTY(L"Description", L"Verify the CollectionViewSource Filter event filters the view through View's Filter, which the CollectionViewSource sets to the event's wrapper (or null) whenever it copies its rules, as WPF's does")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceFilterEventsUnderGCStress)
                TEST_METHOD_PROPERTY(L"Description", L"Verify Filter handlers can be added, removed and released on the UI thread while garbage collections walk the views")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceFilterEventDoesNotLeak)
                TEST_METHOD_PROPERTY(L"Description", L"Verify a CollectionViewSource with Filter event handlers and its view are destroyed once released (no native reference cycle), and a view kept alone accepts every item once the CollectionViewSource is gone, as WPF's FilterStub does")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceDescriptorPropertySystem)
                TEST_METHOD_PROPERTY(L"Description", L"Verify a held SortDescription stays sealed and Direction and StringComparison stay valid through SetValue, as through the setters, and GroupNames can be declared in XAML")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceGroupingKeepsView)
                TEST_METHOD_PROPERTY(L"Description", L"Verify grouping on, regroup and grouping off keep the CollectionViewSource's View and its CollectionGroups object, raising PropertyChanged(CollectionGroups) before the Reset, as WPF keeps its view")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewLiveSorting)
                TEST_METHOD_PROPERTY(L"Description", L"Verify ICollectionViewLiveShaping live sorting moves an item whose observed property changed, with default and explicit LiveSortingProperties, as WPF ListCollectionView does")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewLiveFiltering)
                TEST_METHOD_PROPERTY(L"Description", L"Verify live filtering removes and inserts an item whose LiveFilteringProperties changed, and observes nothing without them")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewLiveGrouping)
                TEST_METHOD_PROPERTY(L"Description", L"Verify live grouping moves an item to its new group, removes emptied groups and inserts new ones")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewLiveShapingObservedItems)
                TEST_METHOD_PROPERTY(L"Description", L"Verify live shaping subscribes to each source item's PropertyChanged once per live property and unsubscribes on remove, replace, reset, turning it off and releasing the view")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewLiveShapingDeferRefresh)
                TEST_METHOD_PROPERTY(L"Description", L"Verify live changes made under DeferRefresh are restored incrementally when it closes, or by the one recompute a pending rule change causes")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CollectionViewSourceLiveWithRuleChangeRecomputesOnce)
                TEST_METHOD_PROPERTY(L"Description", L"Verify a grouped view recomputes once, with one Reset, when a CollectionViewSource changes a rule and turns live shaping on together, and when a new view gets rules and live shaping")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyBoolToVisibilityConverter)
                TEST_METHOD_PROPERTY(L"Description", L"Verify built-in bool to visibility (and vice versa) converter")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyBoolToVisibilityConverterWithINPCDataSource)
                TEST_METHOD_PROPERTY(L"Description", L"Verify built-in bool to visibility (and vice versa) converter when using an INPC data source.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyCanUseBoolToVisibilityConverterWithMarkup)
                TEST_METHOD_PROPERTY(L"Description", L"Verify built-in bool to visibility converter can be used by XAML markup.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyUpdateSourceTrigger_LostFocus)
                TEST_METHOD_PROPERTY(L"Description", L"Verify Binding behavior when UpdateSourceTrigger is set to LostFocus.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyUpdateSourceTrigger_LostFocus_RequiresUIElement)
                TEST_METHOD_PROPERTY(L"Description", L"Verify that a Binding using UpdateSourceTrigger.LostFocus must have a Target derived from UIElement.")
            END_TEST_METHOD()

            TEST_METHOD(BindingWorksAfterValueCoercion)
            BEGIN_TEST_METHOD(BindingWorksAfterMaximumCoercion)
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyFallbackValueCanUseThemeResource)
                TEST_METHOD_PROPERTY(L"Description", L"Verify that the Binding.FallbackValue property can be a {ThemeResource} and responds to theme changes.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyTargetNullValueCanUseThemeResource)
                TEST_METHOD_PROPERTY(L"Description", L"Verify that the Binding.TargetNullValue property can be a {ThemeResource} and responds to theme changes.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyBindingRefreshCountOnThemeChange)
                TEST_METHOD_PROPERTY(L"Description", L"Verify that various configurations of Binding are refreshed the expected number of times when the theme changes.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyBindingSwallowsErrorsOnThemeChange)
                TEST_METHOD_PROPERTY(L"Description", L"Binding errors should be swalloed (and therefore non-fatal) when processing theme changes")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyTargetNullValueDoesNotCauseStackOverflow)
                TEST_METHOD_PROPERTY(L"Description", L"Verify that use of TargetNullValue can't cause a stack overflow if the Converter returns null")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyBindingTraceConvertFailed)
                TEST_METHOD_PROPERTY(L"Description", L"Verify the BindingFailed event if the converter fails to convert the value.")
            END_TEST_METHOD()
            
            BEGIN_TEST_METHOD(VerifyBindingTraceIntIndexerConnectionFailed)
                TEST_METHOD_PROPERTY(L"Description", L"Verify the BindingFailed event if the binding couldn't connect to an integer indexer.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyBindingTraceNamesCustomPropertyProviderSource)
                TEST_METHOD_PROPERTY(L"Description", L"Verify the BindingFailed trace names an ICustomPropertyProvider source by its TypeName when that is a public XAML type, and by its runtime class name when its TypeName is unknown and GetStringRepresentation fails.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyBindingTracePropertyConnectionFailed)
                TEST_METHOD_PROPERTY(L"Description", L"Verify the BindingFailed event if the binding fails to connect to a property.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyBindingTraceStringIndexerConnectionFailed)
                TEST_METHOD_PROPERTY(L"Description", L"Verify the BindingFailed event if the binding couldn't connect to a string indexer.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(TemplatedParentBindingOutsideTemplateUsesFallbackValue)
                TEST_METHOD_PROPERTY(L"Description", L"Verify that a RelativeSource TemplatedParent binding on an element without a templated parent resolves to an empty source and uses FallbackValue, while the same binding inside a ControlTemplate reads the templated parent.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(BoundFlyoutPlacementIsHonoredLikeLocalPlacement)
                TEST_METHOD_PROPERTY(L"Description", L"A Flyout whose Placement is bound to Right reports Right and opens with its content to the right of the target, overlapping it vertically, at exactly the position and size of a Flyout with a local Right placement.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(LocalValueSetWhileAttachingBindingIsReplacedByBindingValue)
                TEST_METHOD_PROPERTY(L"Description", L"A converter that sets the target's Tag while a Tag binding is being set is called once and sees its local value applied; once SetBinding returns, Tag is the bound source object and the binding expression is attached.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

        private:
        };

        private ref class LocalObject sealed
        {

        };

        // An ICustomPropertyProvider without properties whose TypeName is a public XAML type.
        private ref class PublicTypeNameSource sealed : public Microsoft::UI::Xaml::Data::ICustomPropertyProvider
        {
        public:
            virtual Microsoft::UI::Xaml::Data::ICustomProperty^ GetCustomProperty(Platform::String^ name) { return nullptr; }
            virtual Microsoft::UI::Xaml::Data::ICustomProperty^ GetIndexedProperty(Platform::String^ name, ::Windows::UI::Xaml::Interop::TypeName type) { return nullptr; }
            virtual Platform::String^ GetStringRepresentation() { return L"PublicTypeNameSource representation"; }

            virtual property ::Windows::UI::Xaml::Interop::TypeName Type
            {
                ::Windows::UI::Xaml::Interop::TypeName get()
                {
                    ::Windows::UI::Xaml::Interop::TypeName value;
                    value.Kind = ::Windows::UI::Xaml::Interop::TypeKind::Metadata;
                    value.Name = L"Microsoft.UI.Xaml.Controls.Button";
                    return value;
                }
            }
        };

        // An ICustomPropertyProvider without properties whose TypeName is unknown and whose string representation fails.
        private ref class FailingRepresentationSource sealed : public Microsoft::UI::Xaml::Data::ICustomPropertyProvider
        {
        public:
            virtual Microsoft::UI::Xaml::Data::ICustomProperty^ GetCustomProperty(Platform::String^ name) { return nullptr; }
            virtual Microsoft::UI::Xaml::Data::ICustomProperty^ GetIndexedProperty(Platform::String^ name, ::Windows::UI::Xaml::Interop::TypeName type) { return nullptr; }
            virtual Platform::String^ GetStringRepresentation() { throw ref new Platform::FailureException(); }

            virtual property ::Windows::UI::Xaml::Interop::TypeName Type
            {
                ::Windows::UI::Xaml::Interop::TypeName get()
                {
                    ::Windows::UI::Xaml::Interop::TypeName value;
                    value.Kind = ::Windows::UI::Xaml::Interop::TypeKind::Custom;
                    value.Name = L"Unit36a.UnknownSourceType";
                    return value;
                }
            }
        };

        private ref class CanvasWithoutTypeInfo sealed :
            public Microsoft::UI::Xaml::Controls::Canvas,
            public Microsoft::UI::Xaml::Data::ICustomPropertyProvider
        {
        public:
            virtual Microsoft::UI::Xaml::Data::ICustomProperty^ GetCustomProperty(Platform::String^ name) { return nullptr; }
            virtual Microsoft::UI::Xaml::Data::ICustomProperty^ GetIndexedProperty(Platform::String^ name, ::Windows::UI::Xaml::Interop::TypeName type) { return nullptr; }
            virtual Platform::String^ GetStringRepresentation() { return nullptr; }

            virtual property ::Windows::UI::Xaml::Interop::TypeName Type
            {
                ::Windows::UI::Xaml::Interop::TypeName get()
                {
                    ::Windows::UI::Xaml::Interop::TypeName value;
                    value.Kind = ::Windows::UI::Xaml::Interop::TypeKind::Custom;
                    value.Name = L"CanvasWithoutTypeInfo";
                    return value;
                }
            }
        };

        private ref class LocalDataTemplateExtension sealed : Microsoft::UI::Xaml::IDataTemplateExtension
        {
        public:
            virtual void ResetTemplate() {}
            virtual bool ProcessBinding(unsigned int phase) { phase; return false; }
            virtual int ProcessBindings(Microsoft::UI::Xaml::Controls::ContainerContentChangingEventArgs^ args) { args; return -1; }
        };

} } } } } }
