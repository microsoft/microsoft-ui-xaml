// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Linq;
using System.Reflection;
using System.Threading;
using Common;
using MUXControlsTestApp.Utilities;
using Microsoft.UI;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Windows.Foundation;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

using ButtonInteraction = global::Microsoft.UI.Private.Controls.ButtonInteraction;
using ButtonInteractionInvokeMode = global::Microsoft.UI.Private.Controls.ButtonInteractionInvokeMode;
using SliderInteraction = global::Microsoft.UI.Private.Controls.SliderInteraction;
using SpectrumBrush = global::Microsoft.UI.Private.Controls.SpectrumBrush;
using XamlAmbientLight = global::Microsoft.UI.Private.Media.XamlAmbientLight;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
#if CSWINRT3_0
    using NumberBoxValueChangedHandler = global::System.EventHandler<NumberBox, NumberBoxValueChangedEventArgs>;
    using PipsPagerSelectedIndexChangedHandler = global::System.EventHandler<PipsPager, PipsPagerSelectedIndexChangedEventArgs>;
    using PagerControlSelectedIndexChangedHandler = global::System.EventHandler<PagerControl, PagerControlSelectedIndexChangedEventArgs>;
    using ToggleSplitButtonIsCheckedChangedHandler = global::System.EventHandler<ToggleSplitButton, ToggleSplitButtonIsCheckedChangedEventArgs>;
    using ExpanderExpandingHandler = global::System.EventHandler<Expander, ExpanderExpandingEventArgs>;
    using ExpanderCollapsedHandler = global::System.EventHandler<Expander, ExpanderCollapsedEventArgs>;
    using InfoBarClosingHandler = global::System.EventHandler<InfoBar, InfoBarClosingEventArgs>;
    using InfoBarClosedHandler = global::System.EventHandler<InfoBar, InfoBarClosedEventArgs>;
    using InfoBarOpenedHandler = global::System.EventHandler<InfoBar, InfoBarOpenedEventArgs>;
    using InkToolbarFlyoutItemObjectHandler = global::System.EventHandler<InkToolbarFlyoutItem, object>;
    using SelectorBarSelectionChangedHandler = global::System.EventHandler<SelectorBar, SelectorBarSelectionChangedEventArgs>;
    using NavigationViewPaneClosingHandler = global::System.EventHandler<NavigationView, NavigationViewPaneClosingEventArgs>;
    using NavigationViewObjectHandler = global::System.EventHandler<NavigationView, object>;
    using NavigationViewDisplayModeChangedHandler = global::System.EventHandler<NavigationView, NavigationViewDisplayModeChangedEventArgs>;
    using TwoPaneViewObjectHandler = global::System.EventHandler<TwoPaneView, object>;
    using ScrollViewScrollingScrollCompletedHandler = global::System.EventHandler<ScrollView, ScrollingScrollCompletedEventArgs>;
    using ScrollViewScrollingZoomCompletedHandler = global::System.EventHandler<ScrollView, ScrollingZoomCompletedEventArgs>;
    using ScrollViewScrollingScrollStartingHandler = global::System.EventHandler<ScrollView, ScrollingScrollStartingEventArgs>;
    using ScrollViewScrollingScrollAnimationStartingHandler = global::System.EventHandler<ScrollView, ScrollingScrollAnimationStartingEventArgs>;
    using ScrollViewObjectHandler = global::System.EventHandler<ScrollView, object>;
    using ScrollViewScrollingZoomStartingHandler = global::System.EventHandler<ScrollView, ScrollingZoomStartingEventArgs>;
    using ScrollViewScrollingZoomAnimationStartingHandler = global::System.EventHandler<ScrollView, ScrollingZoomAnimationStartingEventArgs>;
    using SplitButtonClickHandler = global::System.EventHandler<SplitButton, SplitButtonClickEventArgs>;
    using RefreshVisualizerRefreshRequestedHandler = global::System.EventHandler<RefreshVisualizer, RefreshRequestedEventArgs>;
    using RefreshVisualizerRefreshStateChangedHandler = global::System.EventHandler<RefreshVisualizer, RefreshStateChangedEventArgs>;
    using InfoBarObjectHandler = global::System.EventHandler<InfoBar, object>;
    using NavigationViewBackRequestedHandler = global::System.EventHandler<NavigationView, NavigationViewBackRequestedEventArgs>;
    using TabViewObjectHandler = global::System.EventHandler<TabView, object>;
    using TabViewTabCloseRequestedHandler = global::System.EventHandler<TabView, TabViewTabCloseRequestedEventArgs>;
    using TabViewItemTabViewTabCloseRequestedHandler = global::System.EventHandler<TabViewItem, TabViewTabCloseRequestedEventArgs>;
    using AnnotatedScrollBarScrollingHandler = global::System.EventHandler<AnnotatedScrollBar, AnnotatedScrollBarScrollingEventArgs>;
    using NavigationViewItemInvokedHandler = global::System.EventHandler<NavigationView, NavigationViewItemInvokedEventArgs>;
    using NavigationViewItemExpandingHandler = global::System.EventHandler<NavigationView, NavigationViewItemExpandingEventArgs>;
    using NavigationViewItemCollapsedHandler = global::System.EventHandler<NavigationView, NavigationViewItemCollapsedEventArgs>;
    using BreadcrumbBarItemClickedHandler = global::System.EventHandler<BreadcrumbBar, BreadcrumbBarItemClickedEventArgs>;
    using RefreshContainerRefreshRequestedHandler = global::System.EventHandler<RefreshContainer, RefreshRequestedEventArgs>;
    using TreeViewItemInvokedHandler = global::System.EventHandler<TreeView, TreeViewItemInvokedEventArgs>;
    using InkToolbarObjectHandler = global::System.EventHandler<InkToolbar, object>;
    using InkToolbarIsStencilButtonCheckedChangedHandler = global::System.EventHandler<InkToolbar, InkToolbarIsStencilButtonCheckedChangedEventArgs>;
#else
    using NumberBoxValueChangedHandler = global::Windows.Foundation.TypedEventHandler<NumberBox, NumberBoxValueChangedEventArgs>;
    using PipsPagerSelectedIndexChangedHandler = global::Windows.Foundation.TypedEventHandler<PipsPager, PipsPagerSelectedIndexChangedEventArgs>;
    using PagerControlSelectedIndexChangedHandler = global::Windows.Foundation.TypedEventHandler<PagerControl, PagerControlSelectedIndexChangedEventArgs>;
    using ToggleSplitButtonIsCheckedChangedHandler = global::Windows.Foundation.TypedEventHandler<ToggleSplitButton, ToggleSplitButtonIsCheckedChangedEventArgs>;
    using ExpanderExpandingHandler = global::Windows.Foundation.TypedEventHandler<Expander, ExpanderExpandingEventArgs>;
    using ExpanderCollapsedHandler = global::Windows.Foundation.TypedEventHandler<Expander, ExpanderCollapsedEventArgs>;
    using InfoBarClosingHandler = global::Windows.Foundation.TypedEventHandler<InfoBar, InfoBarClosingEventArgs>;
    using InfoBarClosedHandler = global::Windows.Foundation.TypedEventHandler<InfoBar, InfoBarClosedEventArgs>;
    using InfoBarOpenedHandler = global::Windows.Foundation.TypedEventHandler<InfoBar, InfoBarOpenedEventArgs>;
    using InkToolbarFlyoutItemObjectHandler = global::Windows.Foundation.TypedEventHandler<InkToolbarFlyoutItem, object>;
    using SelectorBarSelectionChangedHandler = global::Windows.Foundation.TypedEventHandler<SelectorBar, SelectorBarSelectionChangedEventArgs>;
    using NavigationViewPaneClosingHandler = global::Windows.Foundation.TypedEventHandler<NavigationView, NavigationViewPaneClosingEventArgs>;
    using NavigationViewObjectHandler = global::Windows.Foundation.TypedEventHandler<NavigationView, object>;
    using NavigationViewDisplayModeChangedHandler = global::Windows.Foundation.TypedEventHandler<NavigationView, NavigationViewDisplayModeChangedEventArgs>;
    using TwoPaneViewObjectHandler = global::Windows.Foundation.TypedEventHandler<TwoPaneView, object>;
    using ScrollViewScrollingScrollCompletedHandler = global::Windows.Foundation.TypedEventHandler<ScrollView, ScrollingScrollCompletedEventArgs>;
    using ScrollViewScrollingZoomCompletedHandler = global::Windows.Foundation.TypedEventHandler<ScrollView, ScrollingZoomCompletedEventArgs>;
    using ScrollViewScrollingScrollStartingHandler = global::Windows.Foundation.TypedEventHandler<ScrollView, ScrollingScrollStartingEventArgs>;
    using ScrollViewScrollingScrollAnimationStartingHandler = global::Windows.Foundation.TypedEventHandler<ScrollView, ScrollingScrollAnimationStartingEventArgs>;
    using ScrollViewObjectHandler = global::Windows.Foundation.TypedEventHandler<ScrollView, object>;
    using ScrollViewScrollingZoomStartingHandler = global::Windows.Foundation.TypedEventHandler<ScrollView, ScrollingZoomStartingEventArgs>;
    using ScrollViewScrollingZoomAnimationStartingHandler = global::Windows.Foundation.TypedEventHandler<ScrollView, ScrollingZoomAnimationStartingEventArgs>;
    using SplitButtonClickHandler = global::Windows.Foundation.TypedEventHandler<SplitButton, SplitButtonClickEventArgs>;
    using RefreshVisualizerRefreshRequestedHandler = global::Windows.Foundation.TypedEventHandler<RefreshVisualizer, RefreshRequestedEventArgs>;
    using RefreshVisualizerRefreshStateChangedHandler = global::Windows.Foundation.TypedEventHandler<RefreshVisualizer, RefreshStateChangedEventArgs>;
    using InfoBarObjectHandler = global::Windows.Foundation.TypedEventHandler<InfoBar, object>;
    using NavigationViewBackRequestedHandler = global::Windows.Foundation.TypedEventHandler<NavigationView, NavigationViewBackRequestedEventArgs>;
    using TabViewObjectHandler = global::Windows.Foundation.TypedEventHandler<TabView, object>;
    using TabViewTabCloseRequestedHandler = global::Windows.Foundation.TypedEventHandler<TabView, TabViewTabCloseRequestedEventArgs>;
    using TabViewItemTabViewTabCloseRequestedHandler = global::Windows.Foundation.TypedEventHandler<TabViewItem, TabViewTabCloseRequestedEventArgs>;
    using AnnotatedScrollBarScrollingHandler = global::Windows.Foundation.TypedEventHandler<AnnotatedScrollBar, AnnotatedScrollBarScrollingEventArgs>;
    using NavigationViewItemInvokedHandler = global::Windows.Foundation.TypedEventHandler<NavigationView, NavigationViewItemInvokedEventArgs>;
    using NavigationViewItemExpandingHandler = global::Windows.Foundation.TypedEventHandler<NavigationView, NavigationViewItemExpandingEventArgs>;
    using NavigationViewItemCollapsedHandler = global::Windows.Foundation.TypedEventHandler<NavigationView, NavigationViewItemCollapsedEventArgs>;
    using BreadcrumbBarItemClickedHandler = global::Windows.Foundation.TypedEventHandler<BreadcrumbBar, BreadcrumbBarItemClickedEventArgs>;
    using RefreshContainerRefreshRequestedHandler = global::Windows.Foundation.TypedEventHandler<RefreshContainer, RefreshRequestedEventArgs>;
    using TreeViewItemInvokedHandler = global::Windows.Foundation.TypedEventHandler<TreeView, TreeViewItemInvokedEventArgs>;
    using InkToolbarObjectHandler = global::Windows.Foundation.TypedEventHandler<InkToolbar, object>;
    using InkToolbarIsStencilButtonCheckedChangedHandler = global::Windows.Foundation.TypedEventHandler<InkToolbar, InkToolbarIsStencilButtonCheckedChangedEventArgs>;
#endif

    // Covers controls\dev\Generated\*.properties.cpp/.h: typed get/set accessors, static XxxProperty accessors, attached
    // Get/Set statics, On<Prop>PropertyChanged forwarding and coercion callbacks, DP-factory/EnsureProperties of private
    // projected types, and event add/remove of events that public APIs can raise.
    [TestClass]
    public partial class GeneratedPropertyAccessorCoverageTests : ApiTestBase
    {
        // Properties whose value cannot be changed on a detached, freshly constructed instance without an environment or
        // collaborator the sweep does not provide. Each entry keeps its read checks; only the write/clear checks are skipped.
        private static readonly Dictionary<string, string> s_writeExclusions = new Dictionary<string, string>
        {
            { "WebView2.Source", "navigating creates the CoreWebView2, which needs the WebView2 runtime (environment-gated)" },
            { "TeachingTip.IsOpen", "opening shows a popup that needs a XamlRoot; covered by the TeachingTip tests" },
            { "InkToolbar.TargetInkCanvas", "attaching needs a loaded InkCanvas with a live InkPresenter; covered by the InkToolbar tests" },
            { "NavigationView.SelectedItem", "NavigationView only accepts an item from MenuItems/FooterMenuItems" },
            { "SelectorBar.SelectedItem", "SelectorBar validates that SelectedItem is one of its Items" },
            { "RadioButtons.SelectedIndex", "RadioButtons constrains the selection to existing items" },
            { "RadioButtons.SelectedItem", "RadioButtons constrains the selection to existing items" },
            { "TreeView.SelectedItem", "TreeView selection must refer to an existing node or item" },
            { "NumberBox.Text", "NumberBox re-validates Text against Value and its formatter" },
            { "TabView.CanTearOutTabs", "tab tear-out integration needs an AppWindow/XamlRoot; covered by the TabView tests" },
            { "WebView2.CanGoBack", "settable only internally from CoreWebView2 navigation: WebView2::OnPropertyChanged rejects external writes with E_INVALIDARG by design" },
            { "WebView2.CanGoForward", "settable only internally from CoreWebView2 navigation: WebView2::OnPropertyChanged rejects external writes with E_INVALIDARG by design" },
        };

        // Properties whose ClearValue check is skipped because restoring the metadata default is rejected by the product.
        // Each entry is a recorded product concern; the typed set/GetValue/metadata/SetValue checks still run.
        private static readonly Dictionary<string, string> s_clearExclusions = new Dictionary<string, string>
        {
            { "ItemsRepeater.ItemTemplate", "product concern PC-ITEMTEMPLATE-NULL: OnItemTemplateChanged throws E_INVALIDARG for the null default (ItemsRepeater.cpp)" },
            { "ColumnMajorUniformToLargestGridLayout.MaxColumns", "product concern: the generated default 0 fails the property's own ValidateGreaterThanZero callback, so ClearValue throws E_INVALIDARG" },
        };

        // Types whose instances are only checked for reads.
        private static readonly Dictionary<Type, string> s_readOnlyTypes = new Dictionary<Type, string>
        {
            { typeof(SpectrumBrush), "internal ColorPicker brush; property changes rebuild composition surfaces owned by ColorSpectrum" },
        };

        // Attached properties not exercised by the sweep.
        private static readonly Dictionary<string, string> s_attachedExclusions = new Dictionary<string, string>
        {
            { "BackdropMaterial.ApplyToRootOrPageBackground", "applies a Mica system backdrop to the window/root, a process-wide side effect" },
        };

        // Scenario: every constructible controls DependencyObject (plus the projected private XamlAmbientLight and SpectrumBrush)
        // and every public property backed by a public XxxProperty field.
        // Expected: the static field returns a distinct non-null DependencyProperty; on a fresh instance the typed getter equals
        // GetValue(dp); a valid distinct value set through the typed setter is read back by the typed getter, GetValue and the
        // XAML metadata member; a value set through SetValue survives the property-changed callback; ClearValue restores the
        // property metadata default.
        [TestMethod]
        public void VerifyTypedAccessorsMatchDependencyProperties()
        {
            var failures = new List<string>();
            int dpCount = 0;
            int readChecks = 0;
            int writeChecks = 0;
            RunOnUIThread.Execute(() =>
            {
                var provider = MuxcReflectionSweep.CreateProvider();
                foreach (var type in GetSweepTypes(provider))
                {
                    var dependencyProperties = new List<DependencyProperty>();
                    foreach (var staticProperty in type.GetProperties(BindingFlags.Public | BindingFlags.Static | BindingFlags.DeclaredOnly)
                        .Where(p => p.PropertyType == typeof(DependencyProperty) && p.Name.EndsWith("Property", StringComparison.Ordinal))
                        .OrderBy(p => p.Name, StringComparer.Ordinal))
                    {
                        var name = staticProperty.Name.Substring(0, staticProperty.Name.Length - "Property".Length);
                        var id = type.Name + "." + name;
                        DependencyProperty dp;
                        try
                        {
                            dp = (DependencyProperty)staticProperty.GetValue(null);
                        }
                        catch (Exception e)
                        {
                            failures.Add(id + "Property: " + MuxcReflectionSweep.Describe(e));
                            continue;
                        }

                        dpCount++;
                        if (dp == null)
                        {
                            failures.Add(id + "Property returned null");
                            continue;
                        }
                        if (dependencyProperties.Any(other => ReferenceEquals(other, dp)))
                        {
                            failures.Add(id + "Property returned the same DependencyProperty as another property of " + type.Name);
                        }
                        dependencyProperties.Add(dp);

                        var property = type.GetProperty(name, BindingFlags.Public | BindingFlags.Instance | BindingFlags.DeclaredOnly);
                        if (property == null || property.GetIndexParameters().Length != 0 || !MuxcReflectionSweep.HasPublicDefaultConstructor(type))
                        {
                            continue; // Attached property (VerifyAttachedPropertyAccessors) or no public constructor.
                        }

                        try
                        {
                            readChecks++;
                            var instance = (DependencyObject)Activator.CreateInstance(type);
                            var current = property.GetValue(instance);
                            var stored = instance.GetValue(dp);
                            if (!MuxcReflectionSweep.AreEquivalent(stored, current))
                            {
                                failures.Add(id + ": typed getter " + MuxcReflectionSweep.Describe(current) + " differs from GetValue " + MuxcReflectionSweep.Describe(stored));
                            }

                            if (!MuxcReflectionSweep.HasPublicSetter(property) || s_readOnlyTypes.ContainsKey(type))
                            {
                                continue;
                            }
                            string exclusionReason;
                            if (s_writeExclusions.TryGetValue(id, out exclusionReason))
                            {
                                Log.Comment(id + ": write excluded - " + exclusionReason);
                                continue;
                            }

                            var value = MuxcReflectionSweep.CreateDistinctValue(type, name, property.PropertyType, current);
                            if (value == MuxcReflectionSweep.NoValue)
                            {
                                Log.Comment(id + ": write skipped (no generic value for " + property.PropertyType.Name + ")");
                                continue;
                            }

                            writeChecks++;
                            property.SetValue(instance, value);
                            var typedReadBack = property.GetValue(instance);
                            var storedReadBack = instance.GetValue(dp);
                            if (!MuxcReflectionSweep.AreEquivalent(value, typedReadBack))
                            {
                                failures.Add(id + ": typed set " + MuxcReflectionSweep.Describe(value) + " read back as " + MuxcReflectionSweep.Describe(typedReadBack));
                            }
                            if (!MuxcReflectionSweep.AreEquivalent(value, storedReadBack))
                            {
                                failures.Add(id + ": typed set " + MuxcReflectionSweep.Describe(value) + " stored " + MuxcReflectionSweep.Describe(storedReadBack) + " in its DependencyProperty");
                            }
                            var member = provider.GetXamlType(type.FullName)?.GetMember(name);
                            if (member != null && !MuxcReflectionSweep.AreEquivalent(value, member.GetValue(instance)))
                            {
                                failures.Add(id + ": XAML metadata member does not observe the typed set");
                            }

                            string clearExclusionReason;
                            if (s_clearExclusions.TryGetValue(id, out clearExclusionReason))
                            {
                                Log.Comment(id + ": ClearValue check excluded - " + clearExclusionReason);
                            }
                            else
                            {
                                var defaultValue = dp.GetMetadata(type).DefaultValue;
                                instance.ClearValue(dp);
                                var cleared = property.GetValue(instance);
                                if (!MuxcReflectionSweep.AreEquivalent(defaultValue, cleared))
                                {
                                    failures.Add(id + ": after ClearValue typed getter " + MuxcReflectionSweep.Describe(cleared) + ", metadata default " + MuxcReflectionSweep.Describe(defaultValue));
                                }
                            }

                            var other = (DependencyObject)Activator.CreateInstance(type);
                            var otherValue = MuxcReflectionSweep.CreateDistinctValue(type, name, property.PropertyType, property.GetValue(other));
                            if (otherValue == MuxcReflectionSweep.NoValue)
                            {
                                failures.Add(id + ": no distinct value for the SetValue check");
                                continue;
                            }
                            other.SetValue(dp, otherValue);
                            var callbackReadBack = property.GetValue(other);
                            if (!MuxcReflectionSweep.AreEquivalent(otherValue, callbackReadBack))
                            {
                                failures.Add(id + ": SetValue " + MuxcReflectionSweep.Describe(otherValue) + " read back by the typed getter as " + MuxcReflectionSweep.Describe(callbackReadBack));
                            }
                        }
                        catch (Exception e)
                        {
                            failures.Add(id + ": " + MuxcReflectionSweep.Describe(e));
                        }
                    }
                }
            });

            Log.Comment("Dependency properties: " + dpCount + ", read checks: " + readChecks + ", write checks: " + writeChecks);
            XamlMetadataCoverageTests.ReportFailures(failures);
            Verify.IsGreaterThan(dpCount, 400, "Number of controls dependency properties found");
            Verify.IsGreaterThan(readChecks, 300, "Number of typed getters compared with GetValue");
            Verify.IsGreaterThan(writeChecks, 200, "Number of typed setters exercised");
        }

        // Scenario: every attached property of the controls library (public static GetX/SetX pairs with an XProperty field).
        // Expected: GetX on a fresh target equals target.GetValue(dp) and the metadata default; SetX(value) is observed by GetX
        // and GetValue; ClearValue restores the default.
        [TestMethod]
        public void VerifyAttachedPropertyAccessors()
        {
            var failures = new List<string>();
            int attachedCount = 0;
            RunOnUIThread.Execute(() =>
            {
                var provider = MuxcReflectionSweep.CreateProvider();
                var types = MuxcReflectionSweep.GetProjectedXamlNamespaceTypes()
                    .Where(t => t.IsClass && MuxcReflectionSweep.IsRegisteredClassEnumOrStruct(t, provider.GetXamlType(t.FullName)))
                    .Concat(new[] { typeof(XamlAmbientLight) });
                foreach (var type in types)
                {
                    foreach (var getter in type.GetMethods(BindingFlags.Public | BindingFlags.Static | BindingFlags.DeclaredOnly)
                        .Where(m => m.Name.StartsWith("Get", StringComparison.Ordinal) && m.GetParameters().Length == 1)
                        .OrderBy(m => m.Name, StringComparer.Ordinal))
                    {
                        var name = getter.Name.Substring(3);
                        var id = type.Name + "." + name;
                        var targetType = getter.GetParameters()[0].ParameterType;
                        var setter = type.GetMethod("Set" + name, BindingFlags.Public | BindingFlags.Static | BindingFlags.DeclaredOnly, null, new[] { targetType, getter.ReturnType }, null);
                        var dp = MuxcReflectionSweep.GetDeclaredDependencyProperty(type, name);
                        if (setter == null || dp == null)
                        {
                            continue;
                        }
                        string reason;
                        if (s_attachedExclusions.TryGetValue(id, out reason))
                        {
                            Log.Comment(id + ": excluded - " + reason);
                            continue;
                        }

                        attachedCount++;
                        try
                        {
                            var target = CreateAttachedTarget(targetType);
                            if (target == null)
                            {
                                failures.Add(id + ": no target instance for " + targetType.FullName);
                                continue;
                            }

                            var initial = getter.Invoke(null, new object[] { target });
                            var defaultValue = dp.GetMetadata(target.GetType()).DefaultValue;
                            if (!MuxcReflectionSweep.AreEquivalent(target.GetValue(dp), initial))
                            {
                                failures.Add(id + ": Get " + MuxcReflectionSweep.Describe(initial) + " differs from GetValue");
                            }
                            if (!MuxcReflectionSweep.AreEquivalent(defaultValue, initial))
                            {
                                failures.Add(id + ": initial " + MuxcReflectionSweep.Describe(initial) + " differs from the metadata default " + MuxcReflectionSweep.Describe(defaultValue));
                            }

                            var value = MuxcReflectionSweep.CreateDistinctValue(type, name, getter.ReturnType, initial);
                            if (value == MuxcReflectionSweep.NoValue)
                            {
                                failures.Add(id + ": no value for " + getter.ReturnType.FullName);
                                continue;
                            }
                            setter.Invoke(null, new[] { target, value });
                            var readBack = getter.Invoke(null, new object[] { target });
                            if (!MuxcReflectionSweep.AreEquivalent(value, readBack))
                            {
                                failures.Add(id + ": Set " + MuxcReflectionSweep.Describe(value) + " read back as " + MuxcReflectionSweep.Describe(readBack));
                            }
                            if (!MuxcReflectionSweep.AreEquivalent(value, target.GetValue(dp)))
                            {
                                failures.Add(id + ": Set does not store the value in " + name + "Property");
                            }

                            target.ClearValue(dp);
                            var cleared = getter.Invoke(null, new object[] { target });
                            if (!MuxcReflectionSweep.AreEquivalent(defaultValue, cleared))
                            {
                                failures.Add(id + ": after ClearValue " + MuxcReflectionSweep.Describe(cleared));
                            }
                        }
                        catch (TargetInvocationException e)
                        {
                            failures.Add(id + ": " + MuxcReflectionSweep.Describe(e.InnerException ?? e));
                        }
                        catch (Exception e)
                        {
                            failures.Add(id + ": " + MuxcReflectionSweep.Describe(e));
                        }
                    }
                }
            });

            Log.Comment("Attached properties checked: " + attachedCount);
            XamlMetadataCoverageTests.ReportFailures(failures);
            Verify.IsGreaterThanOrEqual(attachedCount, 6, "Number of attached properties found");
        }

        // Scenario: values outside the documented range written through DependencyObject.SetValue (which bypasses the typed
        // setters' own coercion) and through the typed setters.
        // Expected: NavigationView's pane lengths and mode thresholds are coerced to >= 0 (NavigationView::CoerceToGreaterThanZero);
        // AcrylicBrush TintOpacity/TintLuminosityOpacity are clamped to [0, 1] with NaN and null preserved
        // (AcrylicBrush::CoerceToZeroOneRange); in-range values are kept unchanged; an out-of-range typed set raises exactly one
        // property change, carrying the coerced value (the typed setters coerce before storing).
        [TestMethod]
        public void VerifyPropertyChangedCallbacksCoerceOutOfRangeValues()
        {
            RunOnUIThread.Execute(() =>
            {
                var navigationView = new NavigationView();
                var lengths = new (string Name, DependencyProperty Property, Func<double> Get, Action<double> Set)[]
                {
                    ("CompactModeThresholdWidth", NavigationView.CompactModeThresholdWidthProperty, () => navigationView.CompactModeThresholdWidth, v => navigationView.CompactModeThresholdWidth = v),
                    ("CompactPaneLength", NavigationView.CompactPaneLengthProperty, () => navigationView.CompactPaneLength, v => navigationView.CompactPaneLength = v),
                    ("ExpandedModeThresholdWidth", NavigationView.ExpandedModeThresholdWidthProperty, () => navigationView.ExpandedModeThresholdWidth, v => navigationView.ExpandedModeThresholdWidth = v),
                    ("OpenPaneLength", NavigationView.OpenPaneLengthProperty, () => navigationView.OpenPaneLength, v => navigationView.OpenPaneLength = v),
                };
                foreach (var length in lengths)
                {
                    navigationView.SetValue(length.Property, -10.0);
                    Verify.AreEqual(0.0, length.Get(), length.Name + ": SetValue(-10) is coerced to 0");
                    Verify.AreEqual(0.0, navigationView.GetValue(length.Property), length.Name + ": the coerced value is stored");
                    navigationView.SetValue(length.Property, 123.5);
                    Verify.AreEqual(123.5, length.Get(), length.Name + ": SetValue(123.5) is kept");
                    navigationView.SetValue(length.Property, 0.0);
                    Verify.AreEqual(0.0, length.Get(), length.Name + ": SetValue(0) is kept");
                    length.Set(-5.0);
                    Verify.AreEqual(0.0, length.Get(), length.Name + ": typed set of -5 is coerced to 0");
                    length.Set(77.0);
                    Verify.AreEqual(77.0, navigationView.GetValue(length.Property), length.Name + ": typed set of 77 is stored");

                    // The typed setter coerces before storing, so an out-of-range typed set is a single change to 0; the
                    // out-of-range value is never stored (not even transiently before the changed callback re-coerces it).
                    VerifyTypedSetIsSingleCoercedChange(navigationView, length.Property, length.Name, () => length.Set(-5.0), 0.0);
                }

                var acrylic = new AcrylicBrush();
                acrylic.SetValue(AcrylicBrush.TintOpacityProperty, 1.5);
                Verify.AreEqual(1.0, acrylic.TintOpacity, "TintOpacity SetValue(1.5) is clamped to 1");
                acrylic.SetValue(AcrylicBrush.TintOpacityProperty, -0.5);
                Verify.AreEqual(0.0, acrylic.TintOpacity, "TintOpacity SetValue(-0.5) is clamped to 0");
                acrylic.SetValue(AcrylicBrush.TintOpacityProperty, 0.25);
                Verify.AreEqual(0.25, acrylic.TintOpacity, "TintOpacity SetValue(0.25) is kept");
                acrylic.SetValue(AcrylicBrush.TintOpacityProperty, double.NaN);
                Verify.IsTrue(double.IsNaN(acrylic.TintOpacity), "TintOpacity NaN is preserved");
                acrylic.TintOpacity = 2.0;
                Verify.AreEqual(1.0, acrylic.GetValue(AcrylicBrush.TintOpacityProperty), "TintOpacity typed set of 2 is clamped to 1");

                acrylic.SetValue(AcrylicBrush.TintLuminosityOpacityProperty, 2.0);
                Verify.AreEqual(1.0, acrylic.TintLuminosityOpacity, "TintLuminosityOpacity SetValue(2) is clamped to 1");
                acrylic.SetValue(AcrylicBrush.TintLuminosityOpacityProperty, -1.0);
                Verify.AreEqual(0.0, acrylic.TintLuminosityOpacity, "TintLuminosityOpacity SetValue(-1) is clamped to 0");
                acrylic.SetValue(AcrylicBrush.TintLuminosityOpacityProperty, 0.3);
                Verify.AreEqual(0.3, acrylic.TintLuminosityOpacity, "TintLuminosityOpacity SetValue(0.3) is kept");
                acrylic.SetValue(AcrylicBrush.TintLuminosityOpacityProperty, null);
                Verify.IsNull(acrylic.TintLuminosityOpacity, "TintLuminosityOpacity null is preserved");
                acrylic.TintLuminosityOpacity = 5.0;
                Verify.AreEqual(1.0, acrylic.GetValue(AcrylicBrush.TintLuminosityOpacityProperty), "TintLuminosityOpacity typed set of 5 is clamped to 1");

                // The typed setters clamp before storing (single change to the clamped value).
                acrylic.TintOpacity = 0.25;
                VerifyTypedSetIsSingleCoercedChange(acrylic, AcrylicBrush.TintOpacityProperty, "TintOpacity", () => acrylic.TintOpacity = 2.0, 1.0);
                acrylic.TintLuminosityOpacity = 0.3;
                VerifyTypedSetIsSingleCoercedChange(acrylic, AcrylicBrush.TintLuminosityOpacityProperty, "TintLuminosityOpacity", () => acrylic.TintLuminosityOpacity = 5.0, 1.0);
            });
        }

        // Registers a property-changed callback, performs an out-of-range typed set and verifies that exactly one change is
        // observed and that it carries the coerced value. Must run on the UI thread; the callback is always unregistered.
        private static void VerifyTypedSetIsSingleCoercedChange(DependencyObject owner, DependencyProperty property, string name, Action typedSet, double coerced)
        {
            var observed = new List<object>();
            long token = owner.RegisterPropertyChangedCallback(property, (s, dp) => observed.Add(s.GetValue(dp)));
            try
            {
                typedSet();
            }
            finally
            {
                owner.UnregisterPropertyChangedCallback(property, token);
            }
            Verify.AreEqual(1, observed.Count, name + ": an out-of-range typed set raises exactly one property change (" + string.Join(", ", observed.Select(o => MuxcReflectionSweep.Describe(o))) + ")");
            Verify.IsTrue(observed.Count > 0 && MuxcReflectionSweep.AreEquivalent(coerced, observed[0]), name + ": the only observed value is the coerced value");
            Verify.IsTrue(MuxcReflectionSweep.AreEquivalent(coerced, owner.GetValue(property)), name + ": the coerced value is stored");
        }

        // Scenario: the projected private types whose generated code no public control path reaches: XamlAmbientLight,
        // SpectrumBrush, RadialGradientBrush's statics and the preview ButtonInteraction/SliderInteraction.
        // Expected: static DependencyProperty fields are non-null and distinct; IDL defaults are reported by typed getters,
        // GetValue and metadata; XamlAmbientLight.Color/IsTarget round-trip and ClearValue restores the default;
        // ButtonInteraction raises PropertyChanged for InvokeMode; SliderInteraction rejects Minimum > Maximum.
        [TestMethod]
        public void VerifyPrivateMediaAndInteractionTypesInitialize()
        {
            RunOnUIThread.Execute(() =>
            {
                var white = global::Windows.UI.Color.FromArgb(255, 255, 255, 255);
                var light = new XamlAmbientLight();
                var colorProperty = XamlAmbientLight.ColorProperty;
                var isTargetProperty = XamlAmbientLight.IsTargetProperty;
                Verify.IsNotNull(colorProperty, "XamlAmbientLight.ColorProperty");
                Verify.IsNotNull(isTargetProperty, "XamlAmbientLight.IsTargetProperty");
                Verify.AreNotSame(colorProperty, isTargetProperty, "XamlAmbientLight DPs are distinct");
                Verify.AreEqual(white, light.Color, "XamlAmbientLight.Color default");
                Verify.AreEqual(white, light.GetValue(colorProperty), "XamlAmbientLight.Color default via GetValue");
                Verify.AreEqual(white, colorProperty.GetMetadata(typeof(XamlAmbientLight)).DefaultValue, "XamlAmbientLight.Color metadata default");
                var teal = global::Windows.UI.Color.FromArgb(255, 0, 128, 128);
                light.Color = teal;
                Verify.AreEqual(teal, light.GetValue(colorProperty), "XamlAmbientLight.Color typed set");
                light.SetValue(colorProperty, global::Windows.UI.Color.FromArgb(255, 1, 2, 3));
                Verify.AreEqual(global::Windows.UI.Color.FromArgb(255, 1, 2, 3), light.Color, "XamlAmbientLight.Color SetValue");
                light.ClearValue(colorProperty);
                Verify.AreEqual(white, light.Color, "XamlAmbientLight.Color after ClearValue");

                var target = new Border();
                Verify.IsFalse(XamlAmbientLight.GetIsTarget(target), "IsTarget default");
                XamlAmbientLight.SetIsTarget(target, true);
                Verify.IsTrue(XamlAmbientLight.GetIsTarget(target), "IsTarget after Set(true)");
                Verify.AreEqual(true, target.GetValue(isTargetProperty), "IsTarget stored in IsTargetProperty");
                XamlAmbientLight.SetIsTarget(target, false);
                Verify.IsFalse(XamlAmbientLight.GetIsTarget(target), "IsTarget after Set(false)");

                var spectrumDps = new[] { SpectrumBrush.MinSurfaceProperty, SpectrumBrush.MaxSurfaceProperty, SpectrumBrush.MaxSurfaceOpacityProperty };
                Verify.IsTrue(spectrumDps.All(dp => dp != null), "SpectrumBrush DependencyProperty fields are non-null");
                Verify.AreEqual(3, spectrumDps.Distinct().Count(), "SpectrumBrush DependencyProperty fields are distinct");
                var spectrumBrush = new SpectrumBrush();
                Verify.AreEqual(1.0, spectrumBrush.MaxSurfaceOpacity, "SpectrumBrush.MaxSurfaceOpacity default");
                Verify.AreEqual(1.0, spectrumBrush.GetValue(SpectrumBrush.MaxSurfaceOpacityProperty), "SpectrumBrush.MaxSurfaceOpacity via GetValue");
                Verify.IsNull(spectrumBrush.MinSurface, "SpectrumBrush.MinSurface default");
                Verify.IsNull(spectrumBrush.MaxSurface, "SpectrumBrush.MaxSurface default");

                var radial = new RadialGradientBrush();
                Verify.IsNotNull(RadialGradientBrush.InterpolationSpaceProperty, "RadialGradientBrush.InterpolationSpaceProperty");
                Verify.IsNotNull(RadialGradientBrush.SpreadMethodProperty, "RadialGradientBrush.SpreadMethodProperty");
                Verify.AreNotSame(RadialGradientBrush.InterpolationSpaceProperty, RadialGradientBrush.SpreadMethodProperty, "RadialGradientBrush DPs are distinct");
                Verify.AreEqual(Microsoft.UI.Composition.CompositionColorSpace.Auto, radial.GetValue(RadialGradientBrush.InterpolationSpaceProperty), "InterpolationSpace default");
                Verify.AreEqual(GradientSpreadMethod.Pad, radial.GetValue(RadialGradientBrush.SpreadMethodProperty), "SpreadMethod default");

                var buttonInteraction = new ButtonInteraction();
                Verify.AreEqual(ButtonInteractionInvokeMode.Release, buttonInteraction.InvokeMode, "ButtonInteraction.InvokeMode default");
                Verify.IsFalse(buttonInteraction.IsHovering, "ButtonInteraction.IsHovering default");
                Verify.IsFalse(buttonInteraction.IsPressing, "ButtonInteraction.IsPressing default");
                var changedProperties = new List<string>();
                PropertyChangedEventHandler onChanged = (s, e) => changedProperties.Add(e.PropertyName);
                ((INotifyPropertyChanged)buttonInteraction).PropertyChanged += onChanged;
                try
                {
                    buttonInteraction.InvokeMode = ButtonInteractionInvokeMode.Press;
                }
                finally
                {
                    ((INotifyPropertyChanged)buttonInteraction).PropertyChanged -= onChanged;
                }
                buttonInteraction.InvokeMode = ButtonInteractionInvokeMode.Hover;
                Verify.AreEqual(ButtonInteractionInvokeMode.Hover, buttonInteraction.InvokeMode, "ButtonInteraction.InvokeMode set");
                Verify.AreEqual(1, changedProperties.Count, "PropertyChanged is raised once while subscribed and not after unsubscribing");
                Verify.AreEqual("InvokeMode", changedProperties.Count > 0 ? changedProperties[0] : "<none>", "PropertyChanged names InvokeMode");

                // Subscribing again after the last handler was removed must not revive the earlier registration: one
                // change is delivered exactly once to the new handler.
                var resubscribedProperties = new List<string>();
                PropertyChangedEventHandler onChangedAgain = (s, e) => resubscribedProperties.Add(e.PropertyName);
                ((INotifyPropertyChanged)buttonInteraction).PropertyChanged += onChangedAgain;
                try
                {
                    buttonInteraction.InvokeMode = ButtonInteractionInvokeMode.Release;
                }
                finally
                {
                    ((INotifyPropertyChanged)buttonInteraction).PropertyChanged -= onChangedAgain;
                }
                Verify.AreEqual(1, resubscribedProperties.Count, "A handler added after a full unsubscribe receives one change exactly once");
                Verify.AreEqual(1, changedProperties.Count, "The removed handler stays removed after re-subscribing");
                Verify.IsTrue(resubscribedProperties.All(p => p == "InvokeMode"), "The re-subscribed handler is told InvokeMode changed");

                var sliderInteraction = new SliderInteraction();
                Verify.AreEqual(Orientation.Horizontal, sliderInteraction.Orientation, "SliderInteraction.Orientation default");
                Verify.AreEqual(0.0, sliderInteraction.Minimum, "SliderInteraction.Minimum default");
                Verify.AreEqual(100.0, sliderInteraction.Maximum, "SliderInteraction.Maximum default");
                Verify.AreEqual(1.0, sliderInteraction.SmallChange, "SliderInteraction.SmallChange default");
                Verify.AreEqual(10.0, sliderInteraction.LargeChange, "SliderInteraction.LargeChange default");
                Verify.Throws<ArgumentException>(() => sliderInteraction.Minimum = 200, "Minimum larger than Maximum is rejected");
                Verify.AreEqual(0.0, sliderInteraction.Minimum, "A rejected Minimum leaves the value unchanged");
            });
        }

        // Scenario: events raised synchronously or on the next idle by public property changes on loaded controls.
        // Expected (unsubscribe contract): two subscribed handlers both run with the control as sender; after removing the
        // first only the second runs; after removing the second neither runs; a handler subscribed after that full
        // unsubscribe runs again (exactly as often per raise as a single handler did, for events with a deterministic count).
        [TestMethod]
        public void VerifyPropertyTriggeredEventsStopAfterUnsubscribe()
        {
            NumberBox numberBox = null;
            PipsPager pipsPager = null;
            PagerControl pagerControl = null;
            ToggleSplitButton toggleSplitButton = null;
            Expander expanding = null;
            Expander collapsing = null;
            InfoBar infoBar = null;
            InkToolbarFlyoutItem flyoutItem = null;
            SelectorBar selectorBar = null;
            SelectorBarItem firstSelectorItem = null;
            SelectorBarItem secondSelectorItem = null;
            TabView tabView = null;

            RunOnUIThread.Execute(() =>
            {
                numberBox = new NumberBox { Value = 1 };
                pipsPager = new PipsPager { NumberOfPages = 5 };
                pagerControl = new PagerControl { NumberOfPages = 5 };
                toggleSplitButton = new ToggleSplitButton { Content = "Toggle" };
                expanding = new Expander { Header = "Expanding" };
                collapsing = new Expander { Header = "Collapsing" };
                infoBar = new InfoBar { Title = "Info", IsOpen = true };
                flyoutItem = new InkToolbarFlyoutItem();
                firstSelectorItem = new SelectorBarItem { Text = "One" };
                secondSelectorItem = new SelectorBarItem { Text = "Two" };
                selectorBar = new SelectorBar();
                selectorBar.Items.Add(firstSelectorItem);
                selectorBar.Items.Add(secondSelectorItem);
                tabView = new TabView { Width = 400, Height = 200 };
                tabView.TabItems.Add(new TabViewItem { Header = "One" });
                tabView.TabItems.Add(new TabViewItem { Header = "Two" });

                var panel = new StackPanel();
                foreach (var element in new UIElement[] { numberBox, pipsPager, pagerControl, toggleSplitButton, expanding, collapsing, infoBar, flyoutItem, selectorBar, tabView })
                {
                    panel.Children.Add(element);
                }
                Content = new ScrollViewer { Content = panel, Height = 600 };
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            try
            {

                VerifyUnsubscribeStopsDelivery(new EventCase("NumberBox.ValueChanged", () => numberBox,
                    h => { NumberBoxValueChangedHandler d = (s, e) => h(s); numberBox.ValueChanged += d; return d; },
                    d => numberBox.ValueChanged -= (NumberBoxValueChangedHandler)d,
                    () => numberBox.Value = numberBox.Value + 1) { ExactlyOnce = true });

                VerifyUnsubscribeStopsDelivery(new EventCase("PipsPager.SelectedIndexChanged", () => pipsPager,
                    h => { PipsPagerSelectedIndexChangedHandler d = (s, e) => h(s); pipsPager.SelectedIndexChanged += d; return d; },
                    d => pipsPager.SelectedIndexChanged -= (PipsPagerSelectedIndexChangedHandler)d,
                    () => pipsPager.SelectedPageIndex = (pipsPager.SelectedPageIndex + 1) % 5));

                VerifyUnsubscribeStopsDelivery(new EventCase("PagerControl.SelectedIndexChanged", () => pagerControl,
                    h => { PagerControlSelectedIndexChangedHandler d = (s, e) => h(s); pagerControl.SelectedIndexChanged += d; return d; },
                    d => pagerControl.SelectedIndexChanged -= (PagerControlSelectedIndexChangedHandler)d,
                    () => pagerControl.SelectedPageIndex = (pagerControl.SelectedPageIndex + 1) % 5));

                VerifyUnsubscribeStopsDelivery(new EventCase("ToggleSplitButton.IsCheckedChanged", () => toggleSplitButton,
                    h => { ToggleSplitButtonIsCheckedChangedHandler d = (s, e) => h(s); toggleSplitButton.IsCheckedChanged += d; return d; },
                    d => toggleSplitButton.IsCheckedChanged -= (ToggleSplitButtonIsCheckedChangedHandler)d,
                    () => toggleSplitButton.IsChecked = !toggleSplitButton.IsChecked) { ExactlyOnce = true });

                VerifyUnsubscribeStopsDelivery(new EventCase("Expander.Expanding", () => expanding,
                    h => { ExpanderExpandingHandler d = (s, e) => h(s); expanding.Expanding += d; return d; },
                    d => expanding.Expanding -= (ExpanderExpandingHandler)d,
                    () => { expanding.IsExpanded = false; expanding.IsExpanded = true; }) { ExactlyOnce = true });

                VerifyUnsubscribeStopsDelivery(new EventCase("Expander.Collapsed", () => collapsing,
                    h => { ExpanderCollapsedHandler d = (s, e) => h(s); collapsing.Collapsed += d; return d; },
                    d => collapsing.Collapsed -= (ExpanderCollapsedHandler)d,
                    () => { collapsing.IsExpanded = true; collapsing.IsExpanded = false; }) { ExactlyOnce = true });

                VerifyUnsubscribeStopsDelivery(new EventCase("InfoBar.Closing", () => infoBar,
                    h => { InfoBarClosingHandler d = (s, e) => h(s); infoBar.Closing += d; return d; },
                    d => infoBar.Closing -= (InfoBarClosingHandler)d,
                    () => { infoBar.IsOpen = true; infoBar.IsOpen = false; }) { ExactlyOnce = true });

                VerifyUnsubscribeStopsDelivery(new EventCase("InfoBar.Closed", () => infoBar,
                    h => { InfoBarClosedHandler d = (s, e) => h(s); infoBar.Closed += d; return d; },
                    d => infoBar.Closed -= (InfoBarClosedHandler)d,
                    () => { infoBar.IsOpen = true; infoBar.IsOpen = false; }) { ExactlyOnce = true });

#if MUX_PRERELEASE
                // InfoBar::OnIsOpenPropertyChanged raises Opened for every false -> true change (InfoBar.cpp RaiseOpenedEvent,
                // compiled under MUX_PRERELEASE like the preview IDL member).
                VerifyUnsubscribeStopsDelivery(new EventCase("InfoBar.Opened", () => infoBar,
                    h => { InfoBarOpenedHandler d = (s, e) => h(s); infoBar.Opened += d; return d; },
                    d => infoBar.Opened -= (InfoBarOpenedHandler)d,
                    () => { infoBar.IsOpen = false; infoBar.IsOpen = true; }) { ExactlyOnce = true });
#endif

                VerifyUnsubscribeStopsDelivery(new EventCase("InkToolbarFlyoutItem.Checked", () => flyoutItem,
                    h => { InkToolbarFlyoutItemObjectHandler d = (s, e) => h(s); flyoutItem.Checked += d; return d; },
                    d => flyoutItem.Checked -= (InkToolbarFlyoutItemObjectHandler)d,
                    () => { flyoutItem.IsChecked = false; flyoutItem.IsChecked = true; }) { ExactlyOnce = true });

                VerifyUnsubscribeStopsDelivery(new EventCase("InkToolbarFlyoutItem.Unchecked", () => flyoutItem,
                    h => { InkToolbarFlyoutItemObjectHandler d = (s, e) => h(s); flyoutItem.Unchecked += d; return d; },
                    d => flyoutItem.Unchecked -= (InkToolbarFlyoutItemObjectHandler)d,
                    () => { flyoutItem.IsChecked = true; flyoutItem.IsChecked = false; }) { ExactlyOnce = true });

                VerifyUnsubscribeStopsDelivery(new EventCase("SelectorBar.SelectionChanged", () => selectorBar,
                    h => { SelectorBarSelectionChangedHandler d = (s, e) => h(s); selectorBar.SelectionChanged += d; return d; },
                    d => selectorBar.SelectionChanged -= (SelectorBarSelectionChangedHandler)d,
                    () => selectorBar.SelectedItem = selectorBar.SelectedItem == firstSelectorItem ? secondSelectorItem : firstSelectorItem));

                VerifyUnsubscribeStopsDelivery(new EventCase("TabView.SelectionChanged", () => tabView,
                    h => { SelectionChangedEventHandler d = (s, e) => h(s); tabView.SelectionChanged += d; return d; },
                    d => tabView.SelectionChanged -= (SelectionChangedEventHandler)d,
                    () => tabView.SelectedIndex = tabView.SelectedIndex == 0 ? 1 : 0));

            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        // Scenario: events raised by layout of loaded controls - NavigationView pane open/close and display mode changes and
        // TwoPaneView mode changes - each driven by a public property change, delivered by the next idle.
        // Expected: the same unsubscribe contract as above.
        [TestMethod]
        public void VerifyLayoutTriggeredEventsStopAfterUnsubscribe()
        {
            NavigationView navigationView = null;
            NavigationView adaptiveNavigationView = null;
            TwoPaneView twoPaneView = null;

            RunOnUIThread.Execute(() =>
            {
                navigationView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Left,
                    Width = 1200,
                    Height = 400,
                    IsPaneOpen = true,
                };
                navigationView.MenuItems.Add(new NavigationViewItem { Content = "Home" });
                // With PaneDisplayMode.Left UpdateAdaptiveLayout always picks Expanded (NavigationView.cpp UpdateAdaptiveLayout),
                // so DisplayModeChanged is driven on an Auto instance: width >= ExpandedModeThresholdWidth (1008) is Expanded,
                // width < CompactModeThresholdWidth (641) is Minimal; OnSizeChanged re-evaluates it and SetDisplayMode raises
                // the event once per change.
                adaptiveNavigationView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Auto,
                    Width = 1200,
                    Height = 300,
                };
                adaptiveNavigationView.MenuItems.Add(new NavigationViewItem { Content = "Home" });
                twoPaneView = new TwoPaneView
                {
                    Width = 800,
                    Height = 300,
                    Pane1 = new Border(),
                    Pane2 = new Border(),
                };
                var panel = new StackPanel();
                panel.Children.Add(navigationView);
                panel.Children.Add(adaptiveNavigationView);
                panel.Children.Add(twoPaneView);
                Content = panel;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            try
            {

                Action closePane = () =>
                {
                    if (!navigationView.IsPaneOpen)
                    {
                        navigationView.IsPaneOpen = true;
                        navigationView.UpdateLayout();
                    }
                    navigationView.IsPaneOpen = false;
                };
                Action openPane = () =>
                {
                    if (navigationView.IsPaneOpen)
                    {
                        navigationView.IsPaneOpen = false;
                        navigationView.UpdateLayout();
                    }
                    navigationView.IsPaneOpen = true;
                };

                VerifyUnsubscribeStopsDelivery(new EventCase("NavigationView.PaneClosing", () => navigationView,
                    h => { NavigationViewPaneClosingHandler d = (s, e) => h(s); navigationView.PaneClosing += d; return d; },
                    d => navigationView.PaneClosing -= (NavigationViewPaneClosingHandler)d,
                    closePane));

                VerifyUnsubscribeStopsDelivery(new EventCase("NavigationView.PaneClosed", () => navigationView,
                    h => { NavigationViewObjectHandler d = (s, e) => h(s); navigationView.PaneClosed += d; return d; },
                    d => navigationView.PaneClosed -= (NavigationViewObjectHandler)d,
                    closePane));

                VerifyUnsubscribeStopsDelivery(new EventCase("NavigationView.PaneOpening", () => navigationView,
                    h => { NavigationViewObjectHandler d = (s, e) => h(s); navigationView.PaneOpening += d; return d; },
                    d => navigationView.PaneOpening -= (NavigationViewObjectHandler)d,
                    openPane));

                VerifyUnsubscribeStopsDelivery(new EventCase("NavigationView.PaneOpened", () => navigationView,
                    h => { NavigationViewObjectHandler d = (s, e) => h(s); navigationView.PaneOpened += d; return d; },
                    d => navigationView.PaneOpened -= (NavigationViewObjectHandler)d,
                    openPane));

                RunOnUIThread.Execute(() => Verify.AreEqual(NavigationViewDisplayMode.Expanded, adaptiveNavigationView.DisplayMode, "Precondition: the 1200px Auto NavigationView is Expanded"));
                VerifyUnsubscribeStopsDelivery(new EventCase("NavigationView.DisplayModeChanged", () => adaptiveNavigationView,
                    h => { NavigationViewDisplayModeChangedHandler d = (s, e) => h(s); adaptiveNavigationView.DisplayModeChanged += d; return d; },
                    d => adaptiveNavigationView.DisplayModeChanged -= (NavigationViewDisplayModeChangedHandler)d,
                    () => adaptiveNavigationView.Width = adaptiveNavigationView.Width > 1000 ? 500 : 1200) { ExactlyOnce = true });

                VerifyUnsubscribeStopsDelivery(new EventCase("TwoPaneView.ModeChanged", () => twoPaneView,
                    h => { TwoPaneViewObjectHandler d = (s, e) => h(s); twoPaneView.ModeChanged += d; return d; },
                    d => twoPaneView.ModeChanged -= (TwoPaneViewObjectHandler)d,
                    () => twoPaneView.Width = twoPaneView.Width > 700 ? 300 : 800) { SameCountPerRaise = true });

            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        // Scenario: ScrollView.ScrollTo/ZoomTo on a loaded ScrollView whose content is larger than its viewport - animated for
        // the *AnimationStarting/ViewChanged/StateChanged/ZoomCompleted cases, non-animated for ScrollStarting/ZoomStarting
        // (raised only for non-animated requests); each operation is awaited through a separate, always-subscribed
        // ScrollCompleted/ZoomCompleted handler.
        // Expected: the unsubscribe contract for ScrollStarting, ScrollAnimationStarting, ViewChanged, StateChanged,
        // ZoomStarting, ZoomAnimationStarting and ZoomCompleted.
        [TestMethod]
        public void VerifyScrollViewEventsStopAfterUnsubscribe()
        {
            ScrollView scrollView = null;
            var scrollCompleted = new AutoResetEvent(false);
            var zoomCompleted = new AutoResetEvent(false);
            ScrollViewScrollingScrollCompletedHandler onScrollCompleted = (s, e) => scrollCompleted.Set();
            ScrollViewScrollingZoomCompletedHandler onZoomCompleted = (s, e) => zoomCompleted.Set();

            RunOnUIThread.Execute(() =>
            {
                scrollView = new ScrollView
                {
                    Width = 200,
                    Height = 200,
                    ZoomMode = ScrollingZoomMode.Enabled,
                    Content = new Border { Width = 800, Height = 800, Background = new SolidColorBrush(Colors.Orange) },
                };
                scrollView.ScrollCompleted += onScrollCompleted;
                scrollView.ZoomCompleted += onZoomCompleted;
                Content = scrollView;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            try
            {

                Action scroll = () => scrollView.ScrollTo(scrollView.HorizontalOffset > 50 ? 0 : 100, 0,
                    new ScrollingScrollOptions(ScrollingAnimationMode.Enabled, ScrollingSnapPointsMode.Ignore));
                // ScrollStarting/ZoomStarting are raised only for non-animated requests (ScrollPresenter.cpp raises them in
                // the ScrollingAnimationMode::Disabled branch; animated requests raise the *AnimationStarting events instead).
                Action jump = () => scrollView.ScrollTo(scrollView.HorizontalOffset > 50 ? 0 : 100, 0,
                    new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
                Action waitForScroll = () =>
                {
                    Verify.IsTrue(scrollCompleted.WaitOne(TimeSpan.FromSeconds(10)), "ScrollCompleted within 10s");
                    IdleSynchronizer.Wait();
                };
                Action zoom = () => scrollView.ZoomTo(scrollView.ZoomFactor > 1.5f ? 1.0f : 2.0f, null,
                    new ScrollingZoomOptions(ScrollingAnimationMode.Enabled, ScrollingSnapPointsMode.Ignore));
                Action zoomJump = () => scrollView.ZoomTo(scrollView.ZoomFactor > 1.5f ? 1.0f : 2.0f, null,
                    new ScrollingZoomOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
                Action waitForZoom = () =>
                {
                    Verify.IsTrue(zoomCompleted.WaitOne(TimeSpan.FromSeconds(10)), "ZoomCompleted within 10s");
                    IdleSynchronizer.Wait();
                };

                VerifyUnsubscribeStopsDelivery(new EventCase("ScrollView.ScrollStarting", () => scrollView,
                    h => { ScrollViewScrollingScrollStartingHandler d = (s, e) => h(s); scrollView.ScrollStarting += d; return d; },
                    d => scrollView.ScrollStarting -= (ScrollViewScrollingScrollStartingHandler)d,
                    jump) { Wait = waitForScroll, ExactlyOnce = true });

                VerifyUnsubscribeStopsDelivery(new EventCase("ScrollView.ScrollAnimationStarting", () => scrollView,
                    h => { ScrollViewScrollingScrollAnimationStartingHandler d = (s, e) => h(s); scrollView.ScrollAnimationStarting += d; return d; },
                    d => scrollView.ScrollAnimationStarting -= (ScrollViewScrollingScrollAnimationStartingHandler)d,
                    scroll) { Wait = waitForScroll });

                VerifyUnsubscribeStopsDelivery(new EventCase("ScrollView.ViewChanged", () => scrollView,
                    h => { ScrollViewObjectHandler d = (s, e) => h(s); scrollView.ViewChanged += d; return d; },
                    d => scrollView.ViewChanged -= (ScrollViewObjectHandler)d,
                    scroll) { Wait = waitForScroll });

                VerifyUnsubscribeStopsDelivery(new EventCase("ScrollView.StateChanged", () => scrollView,
                    h => { ScrollViewObjectHandler d = (s, e) => h(s); scrollView.StateChanged += d; return d; },
                    d => scrollView.StateChanged -= (ScrollViewObjectHandler)d,
                    scroll) { Wait = waitForScroll });

                VerifyUnsubscribeStopsDelivery(new EventCase("ScrollView.ZoomStarting", () => scrollView,
                    h => { ScrollViewScrollingZoomStartingHandler d = (s, e) => h(s); scrollView.ZoomStarting += d; return d; },
                    d => scrollView.ZoomStarting -= (ScrollViewScrollingZoomStartingHandler)d,
                    zoomJump) { Wait = waitForZoom, ExactlyOnce = true });

                VerifyUnsubscribeStopsDelivery(new EventCase("ScrollView.ZoomAnimationStarting", () => scrollView,
                    h => { ScrollViewScrollingZoomAnimationStartingHandler d = (s, e) => h(s); scrollView.ZoomAnimationStarting += d; return d; },
                    d => scrollView.ZoomAnimationStarting -= (ScrollViewScrollingZoomAnimationStartingHandler)d,
                    zoom) { Wait = waitForZoom });

                VerifyUnsubscribeStopsDelivery(new EventCase("ScrollView.ZoomCompleted", () => scrollView,
                    h => { ScrollViewScrollingZoomCompletedHandler d = (s, e) => h(s); scrollView.ZoomCompleted += d; return d; },
                    d => scrollView.ZoomCompleted -= (ScrollViewScrollingZoomCompletedHandler)d,
                    zoom) { Wait = waitForZoom, ExactlyOnce = true });

            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    scrollView.ScrollCompleted -= onScrollCompleted;
                    scrollView.ZoomCompleted -= onZoomCompleted;
                    Content = null;
                });
            }
        }

        // Scenario: events raised by public invocation APIs without input injection - SplitButton through its automation
        // peer's Invoke pattern and RefreshVisualizer.RequestRefresh (the route used by RefreshVisualizerTests).
        // Expected: the same unsubscribe contract for SplitButton.Click, RefreshVisualizer.RefreshRequested and
        // RefreshVisualizer.RefreshStateChanged.
        [TestMethod]
        public void VerifyInvokedAndRefreshEventsStopAfterUnsubscribe()
        {
            SplitButton splitButton = null;
            RefreshVisualizer refreshVisualizer = null;

            RunOnUIThread.Execute(() =>
            {
                splitButton = new SplitButton { Content = "Primary", Flyout = new Flyout { Content = new TextBlock { Text = "Flyout" } } };
                refreshVisualizer = new RefreshVisualizer();
                Content = splitButton;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            try
            {

                VerifyUnsubscribeStopsDelivery(new EventCase("SplitButton.Click", () => splitButton,
                    h => { SplitButtonClickHandler d = (s, e) => h(s); splitButton.Click += d; return d; },
                    d => splitButton.Click -= (SplitButtonClickHandler)d,
                    () =>
                    {
                        var peer = FrameworkElementAutomationPeer.CreatePeerForElement(splitButton);
                        ((IInvokeProvider)peer.GetPattern(PatternInterface.Invoke)).Invoke();
                    }) { SameCountPerRaise = true });

                VerifyUnsubscribeStopsDelivery(new EventCase("RefreshVisualizer.RefreshRequested", () => refreshVisualizer,
                    h => { RefreshVisualizerRefreshRequestedHandler d = (s, e) => h(s); refreshVisualizer.RefreshRequested += d; return d; },
                    d => refreshVisualizer.RefreshRequested -= (RefreshVisualizerRefreshRequestedHandler)d,
                    () => refreshVisualizer.RequestRefresh()) { ExactlyOnce = true });

                VerifyUnsubscribeStopsDelivery(new EventCase("RefreshVisualizer.RefreshStateChanged", () => refreshVisualizer,
                    h => { RefreshVisualizerRefreshStateChangedHandler d = (s, e) => h(s); refreshVisualizer.RefreshStateChanged += d; return d; },
                    d => refreshVisualizer.RefreshStateChanged -= (RefreshVisualizerRefreshStateChangedHandler)d,
                    () => refreshVisualizer.RequestRefresh()));

            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        // Scenario: events raised by buttons of loaded control templates, clicked through each button's automation peer
        // (ButtonAutomationPeer Invoke, the UIA route of a click): InfoBar's close button, NavigationView's back button,
        // TabView's add-tab button, a TabViewItem's close button and AnnotatedScrollBar's increment repeat button. The app
        // keeps the closed tab, so every raise is repeatable.
        // Expected: the unsubscribe contract for InfoBar.CloseButtonClick, NavigationView.BackRequested,
        // TabView.AddTabButtonClick, TabView.TabCloseRequested, TabViewItem.CloseRequested and AnnotatedScrollBar.Scrolling
        // (exactly once per click).
        [TestMethod]
        public void VerifyTemplateButtonEventsStopAfterUnsubscribe()
        {
            InfoBar infoBar = null;
            NavigationView navigationView = null;
            TabView tabView = null;
            TabViewItem tab = null;
            Button infoBarCloseButton = null;
            Button backButton = null;
            Button addTabButton = null;
            Button tabCloseButton = null;
            AnnotatedScrollBar annotatedScrollBar = null;
            RepeatButton incrementButton = null;

            RunOnUIThread.Execute(() =>
            {
                infoBar = new InfoBar { Title = "Info", IsOpen = true, IsClosable = true };
                navigationView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Left,
                    IsBackEnabled = true,
                    IsBackButtonVisible = NavigationViewBackButtonVisible.Visible,
                    Width = 800,
                    Height = 250,
                };
                navigationView.MenuItems.Add(new NavigationViewItem { Content = "Home" });
                tab = new TabViewItem { Header = "One", IsClosable = true };
                tabView = new TabView { Width = 400, Height = 150, IsAddTabButtonVisible = true };
                tabView.TabItems.Add(tab);

                var panel = new StackPanel();
                panel.Children.Add(infoBar);
                panel.Children.Add(navigationView);
                panel.Children.Add(tabView);
                annotatedScrollBar = new AnnotatedScrollBar { Height = 200 };
                panel.Children.Add(annotatedScrollBar);
                Content = panel;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // Template part names: InfoBar.cpp c_closeButtonName, NavigationView.cpp c_navViewBackButton,
                // TabView.cpp "AddButton", TabViewItem.h s_closeButtonName, AnnotatedScrollBar.h
                // s_verticalIncrementRepeatButtonPartName. The TabViewItem is realized by the TabView's list after the first
                // layout pass, so the parts are looked up once the tree is idle.
                infoBarCloseButton = infoBar.FindVisualChildByName("CloseButton") as Button;
                backButton = navigationView.FindVisualChildByName("NavigationViewBackButton") as Button;
                addTabButton = tabView.FindVisualChildByName("AddButton") as Button;
                tabCloseButton = tab.FindVisualChildByName("CloseButton") as Button;
                incrementButton = annotatedScrollBar.FindVisualChildByName("PART_VerticalIncrementRepeatButton") as RepeatButton;
            });

            try
            {
                Verify.IsNotNull(infoBarCloseButton, "InfoBar template has its CloseButton part");
                Verify.IsNotNull(backButton, "NavigationView template has its NavigationViewBackButton part");
                Verify.IsNotNull(addTabButton, "TabView template has its AddButton part");
                Verify.IsNotNull(tabCloseButton, "TabViewItem template has its CloseButton part");
                Verify.IsNotNull(incrementButton, "AnnotatedScrollBar template has its PART_VerticalIncrementRepeatButton part");

                VerifyUnsubscribeStopsDelivery(new EventCase("InfoBar.CloseButtonClick", () => infoBar,
                    h => { InfoBarObjectHandler d = (s, e) => h(s); infoBar.CloseButtonClick += d; return d; },
                    d => infoBar.CloseButtonClick -= (InfoBarObjectHandler)d,
                    () =>
                    {
                        // Clicking the close button closes the InfoBar; reopen it so every raise clicks an open InfoBar.
                        if (!infoBar.IsOpen)
                        {
                            infoBar.IsOpen = true;
                            infoBar.UpdateLayout();
                        }
                        InvokeButton(infoBarCloseButton);
                    }) { ExactlyOnce = true });

                VerifyUnsubscribeStopsDelivery(new EventCase("NavigationView.BackRequested", () => navigationView,
                    h => { NavigationViewBackRequestedHandler d = (s, e) => h(s); navigationView.BackRequested += d; return d; },
                    d => navigationView.BackRequested -= (NavigationViewBackRequestedHandler)d,
                    () => InvokeButton(backButton)) { ExactlyOnce = true });

                VerifyUnsubscribeStopsDelivery(new EventCase("TabView.AddTabButtonClick", () => tabView,
                    h => { TabViewObjectHandler d = (s, e) => h(s); tabView.AddTabButtonClick += d; return d; },
                    d => tabView.AddTabButtonClick -= (TabViewObjectHandler)d,
                    () => InvokeButton(addTabButton)) { ExactlyOnce = true });

                VerifyUnsubscribeStopsDelivery(new EventCase("TabView.TabCloseRequested", () => tabView,
                    h => { TabViewTabCloseRequestedHandler d = (s, e) => h(s); tabView.TabCloseRequested += d; return d; },
                    d => tabView.TabCloseRequested -= (TabViewTabCloseRequestedHandler)d,
                    () => InvokeButton(tabCloseButton)) { ExactlyOnce = true });

                VerifyUnsubscribeStopsDelivery(new EventCase("TabViewItem.CloseRequested", () => tab,
                    h => { TabViewItemTabViewTabCloseRequestedHandler d = (s, e) => h(s); tab.CloseRequested += d; return d; },
                    d => tab.CloseRequested -= (TabViewItemTabViewTabCloseRequestedHandler)d,
                    () => InvokeButton(tabCloseButton)) { ExactlyOnce = true });

                VerifyUnsubscribeStopsDelivery(new EventCase("AnnotatedScrollBar.Scrolling", () => annotatedScrollBar,
                    h => { AnnotatedScrollBarScrollingHandler d = (s, e) => h(s); annotatedScrollBar.Scrolling += d; return d; },
                    d => annotatedScrollBar.Scrolling -= (AnnotatedScrollBarScrollingHandler)d,
                    () =>
                    {
                        var peer = FrameworkElementAutomationPeer.CreatePeerForElement(incrementButton);
                        ((IInvokeProvider)peer.GetPattern(PatternInterface.Invoke)).Invoke();
                    }) { ExactlyOnce = true });

                int tabCount = 0;
                RunOnUIThread.Execute(() => tabCount = tabView.TabItems.Count);
                Verify.AreEqual(1, tabCount, "TabView leaves closing a tab to the app: the requested tab is still there");
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        // Scenario: item-level events of loaded controls raised through public APIs - NavigationView.ItemInvoked through the
        // item's SelectionItem pattern (NavigationViewItemAutomationPeer::Select invokes the item), NavigationView
        // Expanding/Collapsed through NavigationViewItem.IsExpanded, BreadcrumbBar.ItemClicked through the item's Invoke
        // pattern, RefreshContainer.RefreshRequested through RequestRefresh (the deferral completes when no handler takes it),
        // and TreeView.ItemInvoked through the Invoke pattern of the item's list-item peer (an item click).
        // Expected: the unsubscribe contract for each, delivered exactly once per raise.
        [TestMethod]
        public void VerifyItemAndRefreshEventsStopAfterUnsubscribe()
        {
            NavigationView navigationView = null;
            NavigationViewItem homeItem = null;
            NavigationViewItem otherItem = null;
            NavigationViewItem parentItem = null;
            BreadcrumbBar breadcrumbBar = null;
            BreadcrumbBarItem rootCrumb = null;
            RefreshContainer refreshContainer = null;
            TreeView treeView = null;
            TreeViewNode treeNode = null;
            TreeViewItem treeItem = null;

            RunOnUIThread.Execute(() =>
            {
                navigationView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Left,
                    IsPaneOpen = true,
                    IsSettingsVisible = false,
                    Width = 800,
                    Height = 300,
                };
                homeItem = new NavigationViewItem { Content = "Home" };
                otherItem = new NavigationViewItem { Content = "Other" };
                parentItem = new NavigationViewItem { Content = "Parent" };
                parentItem.MenuItems.Add(new NavigationViewItem { Content = "Child" });
                navigationView.MenuItems.Add(homeItem);
                navigationView.MenuItems.Add(otherItem);
                navigationView.MenuItems.Add(parentItem);

                breadcrumbBar = new BreadcrumbBar { ItemsSource = new List<string> { "Root", "Folder", "File" } };

                refreshContainer = new RefreshContainer
                {
                    Height = 150,
                    Content = new ScrollViewer { Content = new Border { Width = 100, Height = 600 } },
                };

                var panel = new StackPanel();
                panel.Children.Add(navigationView);
                panel.Children.Add(breadcrumbBar);
                panel.Children.Add(refreshContainer);
                treeNode = new TreeViewNode { Content = "Node" };
                treeView = new TreeView { Height = 100 };
                treeView.RootNodes.Add(treeNode);
                panel.Children.Add(treeView);
                Content = panel;
                Content.UpdateLayout();

                rootCrumb = FindDescendants<BreadcrumbBarItem>(breadcrumbBar).FirstOrDefault(item => "Root".Equals(item.Content));
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => treeItem = treeView.ContainerFromNode(treeNode) as TreeViewItem);

            try
            {
                Verify.IsNotNull(rootCrumb, "BreadcrumbBar realized an item for \"Root\"");
                Verify.IsNotNull(treeItem, "TreeView realized a TreeViewItem for its root node");

                VerifyUnsubscribeStopsDelivery(new EventCase("NavigationView.ItemInvoked", () => navigationView,
                    h => { NavigationViewItemInvokedHandler d = (s, e) => h(s); navigationView.ItemInvoked += d; return d; },
                    d => navigationView.ItemInvoked -= (NavigationViewItemInvokedHandler)d,
                    () =>
                    {
                        var target = homeItem.IsSelected ? otherItem : homeItem;
                        var peer = FrameworkElementAutomationPeer.CreatePeerForElement(target);
                        ((ISelectionItemProvider)peer.GetPattern(PatternInterface.SelectionItem)).Select();
                    }) { ExactlyOnce = true });

                VerifyUnsubscribeStopsDelivery(new EventCase("NavigationView.Expanding", () => navigationView,
                    h => { NavigationViewItemExpandingHandler d = (s, e) => h(s); navigationView.Expanding += d; return d; },
                    d => navigationView.Expanding -= (NavigationViewItemExpandingHandler)d,
                    () => { parentItem.IsExpanded = false; parentItem.IsExpanded = true; }) { ExactlyOnce = true });

                VerifyUnsubscribeStopsDelivery(new EventCase("NavigationView.Collapsed", () => navigationView,
                    h => { NavigationViewItemCollapsedHandler d = (s, e) => h(s); navigationView.Collapsed += d; return d; },
                    d => navigationView.Collapsed -= (NavigationViewItemCollapsedHandler)d,
                    () => { parentItem.IsExpanded = true; parentItem.IsExpanded = false; }) { ExactlyOnce = true });

                VerifyUnsubscribeStopsDelivery(new EventCase("BreadcrumbBar.ItemClicked", () => breadcrumbBar,
                    h => { BreadcrumbBarItemClickedHandler d = (s, e) => h(s); breadcrumbBar.ItemClicked += d; return d; },
                    d => breadcrumbBar.ItemClicked -= (BreadcrumbBarItemClickedHandler)d,
                    () =>
                    {
                        var peer = FrameworkElementAutomationPeer.CreatePeerForElement(rootCrumb);
                        ((IInvokeProvider)peer.GetPattern(PatternInterface.Invoke)).Invoke();
                    }) { ExactlyOnce = true });

                VerifyUnsubscribeStopsDelivery(new EventCase("RefreshContainer.RefreshRequested", () => refreshContainer,
                    h => { RefreshContainerRefreshRequestedHandler d = (s, e) => h(s); refreshContainer.RefreshRequested += d; return d; },
                    d => refreshContainer.RefreshRequested -= (RefreshContainerRefreshRequestedHandler)d,
                    () => refreshContainer.RequestRefresh()) { ExactlyOnce = true });

                // The TreeView's inner list has IsItemClickEnabled set (TreeViewList.cpp), so the item's peer exposes the
                // Invoke pattern of ListViewBaseItemAutomationPeer, which raises ItemClick -> TreeView::OnItemClick.
                VerifyUnsubscribeStopsDelivery(new EventCase("TreeView.ItemInvoked", () => treeView,
                    h => { TreeViewItemInvokedHandler d = (s, e) => h(s); treeView.ItemInvoked += d; return d; },
                    d => treeView.ItemInvoked -= (TreeViewItemInvokedHandler)d,
                    () =>
                    {
                        var peer = FrameworkElementAutomationPeer.CreatePeerForElement(treeItem);
                        ((IInvokeProvider)peer.GetPattern(PatternInterface.Invoke)).Invoke();
                    }) { ExactlyOnce = true });
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        // Scenario: a loaded InkToolbar with a ballpoint pen, a pencil and a stencil button (no target canvas, so stencils
        // are not shown) - ActiveTool switches between the pens, the active pen's SelectedStrokeWidth changes (which rebuilds
        // the toolbar's InkDrawingAttributes), and IsStencilButtonChecked toggles.
        // Expected: the unsubscribe contract for InkToolbar.ActiveToolChanged and IsStencilButtonCheckedChanged (exactly once
        // per change) and InkDrawingAttributesChanged.
        [TestMethod]
        public void VerifyInkToolbarEventsStopAfterUnsubscribe()
        {
            InkToolbar toolbar = null;
            InkToolbarBallpointPenButton ballpointPen = null;
            InkToolbarPencilButton pencil = null;

            RunOnUIThread.Execute(() =>
            {
                var root = (Grid)XamlReader.Load(
                    @"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                           xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                           xmlns:controls='using:Microsoft.UI.Xaml.Controls'>
                        <controls:InkToolbar x:Name='Toolbar' InitialControls='None'>
                            <controls:InkToolbarBallpointPenButton x:Name='BallpointPen' />
                            <controls:InkToolbarPencilButton x:Name='Pencil' />
                            <controls:InkToolbarStencilButton />
                        </controls:InkToolbar>
                    </Grid>");
                toolbar = (InkToolbar)root.FindName("Toolbar");
                ballpointPen = (InkToolbarBallpointPenButton)root.FindName("BallpointPen");
                pencil = (InkToolbarPencilButton)root.FindName("Pencil");
                Content = root;
                Content.UpdateLayout();
                toolbar.ActiveTool = ballpointPen;
            });
            IdleSynchronizer.Wait();

            try
            {
                VerifyUnsubscribeStopsDelivery(new EventCase("InkToolbar.ActiveToolChanged", () => toolbar,
                    h => { InkToolbarObjectHandler d = (s, e) => h(s); toolbar.ActiveToolChanged += d; return d; },
                    d => toolbar.ActiveToolChanged -= (InkToolbarObjectHandler)d,
                    () => toolbar.ActiveTool = toolbar.ActiveTool == ballpointPen ? (InkToolbarToolButton)pencil : ballpointPen) { ExactlyOnce = true });

                VerifyUnsubscribeStopsDelivery(new EventCase("InkToolbar.InkDrawingAttributesChanged", () => toolbar,
                    h => { InkToolbarObjectHandler d = (s, e) => h(s); toolbar.InkDrawingAttributesChanged += d; return d; },
                    d => toolbar.InkDrawingAttributesChanged -= (InkToolbarObjectHandler)d,
                    () =>
                    {
                        var activePen = (InkToolbarPenButton)toolbar.ActiveTool;
                        activePen.SelectedStrokeWidth = activePen.SelectedStrokeWidth == 4.0 ? 8.0 : 4.0;
                    }));

                VerifyUnsubscribeStopsDelivery(new EventCase("InkToolbar.IsStencilButtonCheckedChanged", () => toolbar,
                    h => { InkToolbarIsStencilButtonCheckedChangedHandler d = (s, e) => h(s); toolbar.IsStencilButtonCheckedChanged += d; return d; },
                    d => toolbar.IsStencilButtonCheckedChanged -= (InkToolbarIsStencilButtonCheckedChangedHandler)d,
                    () => toolbar.IsStencilButtonChecked = !toolbar.IsStencilButtonChecked) { ExactlyOnce = true });
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        // Scenario: generated accessors the reflection sweeps cannot reach - the static attached property of the static class
        // CommandBarFlyoutCommandBarAutomationProperties, and the typed properties of the preview RevealBrush types (not in the
        // controls XAML metadata) on both concrete brushes.
        // Expected: IDL defaults (ControlType Custom, TargetTheme Light, AlwaysUseFallback false); every value set through a
        // typed setter is returned by the typed getter and by GetValue, and a value set through SetValue by the typed getter;
        // ControlType is forwarded to AutomationProperties.AutomationControlType (CommandBarFlyoutCommandBarAutomationProperties.cpp
        // OnControlTypePropertyChanged); ClearValue restores the default.
        [TestMethod]
        public void VerifyStaticAttachedAndRevealBrushAccessors()
        {
            RunOnUIThreadReportingExceptions("CommandBarFlyoutCommandBarAutomationProperties", () =>
            {
                var target = new Button();
                var property = CommandBarFlyoutCommandBarAutomationProperties.ControlTypeProperty;
                Verify.IsNotNull(property, "ControlTypeProperty");
                Verify.AreEqual(AutomationControlType.Custom, CommandBarFlyoutCommandBarAutomationProperties.GetControlType(target), "ControlType defaults to Custom");

                CommandBarFlyoutCommandBarAutomationProperties.SetControlType(target, AutomationControlType.Menu);
                Verify.AreEqual(AutomationControlType.Menu, CommandBarFlyoutCommandBarAutomationProperties.GetControlType(target), "GetControlType returns the SetControlType value");
                MuxcReflectionSweep.VerifyEquivalent(AutomationControlType.Menu, target.GetValue(property), "GetValue(ControlTypeProperty) returns the SetControlType value");
                Verify.AreEqual(AutomationControlType.Menu, AutomationProperties.GetAutomationControlType(target), "ControlType is forwarded to AutomationProperties");

                target.SetValue(property, AutomationControlType.MenuBar);
                Verify.AreEqual(AutomationControlType.MenuBar, CommandBarFlyoutCommandBarAutomationProperties.GetControlType(target), "GetControlType returns a SetValue value");
                Verify.AreEqual(AutomationControlType.MenuBar, AutomationProperties.GetAutomationControlType(target), "A SetValue change is forwarded to AutomationProperties");

                target.ClearValue(property);
                Verify.AreEqual(AutomationControlType.Custom, CommandBarFlyoutCommandBarAutomationProperties.GetControlType(target), "ClearValue restores Custom");
            });

            foreach (var create in new Func<RevealBrush>[] { () => new RevealBackgroundBrush(), () => new RevealBorderBrush() })
            {
                RunOnUIThreadReportingExceptions("RevealBrush accessors", () =>
                {
                    var brush = create();
                    string name = brush.GetType().Name;
                    Verify.AreEqual(ApplicationTheme.Light, brush.TargetTheme, name + ".TargetTheme defaults to Light");
                    Verify.IsFalse(brush.AlwaysUseFallback, name + ".AlwaysUseFallback defaults to false");
                    MuxcReflectionSweep.VerifyEquivalent(brush.Color, brush.GetValue(RevealBrush.ColorProperty), name + ".Color typed getter matches GetValue");

                    var color = global::Windows.UI.Color.FromArgb(0xFF, 0x12, 0x34, 0x56);
                    brush.Color = color;
                    Verify.AreEqual(color, brush.Color, name + ".Color reads back the typed value");
                    MuxcReflectionSweep.VerifyEquivalent(color, brush.GetValue(RevealBrush.ColorProperty), name + ".Color GetValue after the typed set");

                    brush.TargetTheme = ApplicationTheme.Dark;
                    Verify.AreEqual(ApplicationTheme.Dark, brush.TargetTheme, name + ".TargetTheme reads back the typed value");
                    MuxcReflectionSweep.VerifyEquivalent(ApplicationTheme.Dark, brush.GetValue(RevealBrush.TargetThemeProperty), name + ".TargetTheme GetValue after the typed set");

                    brush.AlwaysUseFallback = true;
                    Verify.IsTrue(brush.AlwaysUseFallback, name + ".AlwaysUseFallback reads back the typed value");
                    MuxcReflectionSweep.VerifyEquivalent(true, brush.GetValue(RevealBrush.AlwaysUseFallbackProperty), name + ".AlwaysUseFallback GetValue after the typed set");

                    var otherColor = global::Windows.UI.Color.FromArgb(0x80, 0x65, 0x43, 0x21);
                    brush.SetValue(RevealBrush.ColorProperty, otherColor);
                    Verify.AreEqual(otherColor, brush.Color, name + ".Color typed getter after SetValue");
                    brush.SetValue(RevealBrush.TargetThemeProperty, ApplicationTheme.Light);
                    Verify.AreEqual(ApplicationTheme.Light, brush.TargetTheme, name + ".TargetTheme typed getter after SetValue");
                    brush.SetValue(RevealBrush.AlwaysUseFallbackProperty, false);
                    Verify.IsFalse(brush.AlwaysUseFallback, name + ".AlwaysUseFallback typed getter after SetValue");
                });
            }
        }

        // Scenario: generated typed accessors of properties the sweep skips - stroke-width limits declared on the
        // non-constructible InkToolbarPenButton (set on a ballpoint pen), InkToolbarCustomPenButton.CustomPen (needs an app
        // subclass of InkToolbarCustomPen), and IVector-typed read-write properties (MapControl.Layers,
        // MapElementsLayer.MapElements, AnnotatedScrollBar.Labels) for which the sweep has no generic value.
        // Expected: every value set through a typed setter is returned by the typed getter and by GetValue; replaced
        // collections expose exactly the new elements.
        [TestMethod]
        public void VerifyPenButtonAndCollectionPropertyAccessors()
        {
            RunOnUIThreadReportingExceptions("InkToolbarPenButton stroke widths", () =>
            {
                var pen = new InkToolbarBallpointPenButton();
                pen.MaxStrokeWidth = 30.0;
                Verify.AreEqual(30.0, pen.MaxStrokeWidth, "MaxStrokeWidth reads back the typed value");
                MuxcReflectionSweep.VerifyEquivalent(30.0, pen.GetValue(InkToolbarPenButton.MaxStrokeWidthProperty), "MaxStrokeWidth GetValue after the typed set");
                pen.MinStrokeWidth = 2.0;
                Verify.AreEqual(2.0, pen.MinStrokeWidth, "MinStrokeWidth reads back the typed value");
                MuxcReflectionSweep.VerifyEquivalent(2.0, pen.GetValue(InkToolbarPenButton.MinStrokeWidthProperty), "MinStrokeWidth GetValue after the typed set");
                pen.SetValue(InkToolbarPenButton.MinStrokeWidthProperty, 3.0);
                Verify.AreEqual(3.0, pen.MinStrokeWidth, "MinStrokeWidth typed getter after SetValue");
            });

            RunOnUIThreadReportingExceptions("InkToolbarCustomPenButton.CustomPen", () =>
            {
                var button = new InkToolbarCustomPenButton();
                var customPen = new SweepCustomPen();
                button.CustomPen = customPen;
                Verify.IsTrue(ReferenceEquals(customPen, button.CustomPen), "CustomPen returns the pen set through the typed setter");
                Verify.IsTrue(ReferenceEquals(customPen, button.GetValue(InkToolbarCustomPenButton.CustomPenProperty)), "GetValue(CustomPenProperty) returns the same pen");
                button.CustomPen = null;
                Verify.IsNull(button.CustomPen, "CustomPen can be reset to null");
            });

            RunOnUIThreadReportingExceptions("IVector-typed properties", () =>
            {
                var mapControl = new MapControl();
                var layer = new MapElementsLayer();
                mapControl.Layers = new List<MapLayer> { layer };
                MuxcReflectionSweep.VerifyEquivalent(new List<MapLayer> { layer }, mapControl.Layers, "MapControl.Layers exposes the assigned layers");
                MuxcReflectionSweep.VerifyEquivalent(new List<MapLayer> { layer }, mapControl.GetValue(MapControl.LayersProperty), "GetValue(LayersProperty) exposes the assigned layers");

                var icon = new MapIcon();
                layer.MapElements = new List<MapElement> { icon };
                MuxcReflectionSweep.VerifyEquivalent(new List<MapElement> { icon }, layer.MapElements, "MapElementsLayer.MapElements exposes the assigned elements");
                MuxcReflectionSweep.VerifyEquivalent(new List<MapElement> { icon }, layer.GetValue(MapElementsLayer.MapElementsProperty), "GetValue(MapElementsProperty) exposes the assigned elements");

                var scrollBar = new AnnotatedScrollBar();
                var label = new AnnotatedScrollBarLabel("Label", 10.0);
                scrollBar.Labels = new List<AnnotatedScrollBarLabel> { label };
                MuxcReflectionSweep.VerifyEquivalent(new List<AnnotatedScrollBarLabel> { label }, scrollBar.Labels, "AnnotatedScrollBar.Labels exposes the assigned labels");
                MuxcReflectionSweep.VerifyEquivalent(new List<AnnotatedScrollBarLabel> { label }, scrollBar.GetValue(AnnotatedScrollBar.LabelsProperty), "GetValue(LabelsProperty) exposes the assigned labels");
            });
        }

        // InkToolbarCustomPen has a protected constructor; an app subclass is the public way to create one.
        private sealed partial class SweepCustomPen : InkToolbarCustomPen
        {
        }

        private static void InvokeButton(Button button)
        {
            var peer = FrameworkElementAutomationPeer.CreatePeerForElement(button);
            ((IInvokeProvider)peer.GetPattern(PatternInterface.Invoke)).Invoke();
        }

        private static IEnumerable<T> FindDescendants<T>(DependencyObject root) where T : DependencyObject
        {
            int count = VisualTreeHelper.GetChildrenCount(root);
            for (int i = 0; i < count; i++)
            {
                var child = VisualTreeHelper.GetChild(root, i);
                if (child is T match)
                {
                    yield return match;
                }
                foreach (var descendant in FindDescendants<T>(child))
                {
                    yield return descendant;
                }
            }
        }

        private sealed class EventCase
        {
            public EventCase(string name, Func<object> sender, Func<Action<object>, object> subscribe, Action<object> unsubscribe, Action raise)
            {
                Name = name;
                Sender = sender;
                Subscribe = subscribe;
                Unsubscribe = unsubscribe;
                Raise = raise;
            }

            public string Name { get; }
            public Func<object> Sender { get; }
            public Func<Action<object>, object> Subscribe { get; }
            public Action<object> Unsubscribe { get; }
            public Action Raise { get; }

            // Runs on the test thread after Raise; defaults to IdleSynchronizer.Wait.
            public Action Wait { get; set; }

            // True when one Raise must deliver exactly one call per handler (otherwise at least one).
            public bool ExactlyOnce { get; set; }

            // True when every Raise delivers the same number of calls to a single handler, so a handler added after a full
            // unsubscribe must be called exactly as often as the remaining handler was for one raise.
            public bool SameCountPerRaise { get; set; }
        }

        private static void VerifyUnsubscribeStopsDelivery(EventCase eventCase)
        {
            Log.Comment("Event: " + eventCase.Name);
            int first = 0;
            int second = 0;
            int wrongSender = 0;
            object firstHandler = null;
            object secondHandler = null;
            object thirdHandler = null;
            try
            {
                RunOnUIThreadReportingExceptions(eventCase.Name + " subscribe", () =>
                {
                    var expectedSender = eventCase.Sender();
                    firstHandler = eventCase.Subscribe(s => { if (!ReferenceEquals(s, expectedSender)) wrongSender++; first++; });
                    secondHandler = eventCase.Subscribe(s => { if (!ReferenceEquals(s, expectedSender)) wrongSender++; second++; });
                });

                RaiseAndWait(eventCase);
                int firstAfterRaise = 0, secondAfterRaise = 0;
                RunOnUIThread.Execute(() => { firstAfterRaise = first; secondAfterRaise = second; });
                if (eventCase.ExactlyOnce)
                {
                    Verify.AreEqual(1, firstAfterRaise, eventCase.Name + ": first handler runs once per raise");
                    Verify.AreEqual(1, secondAfterRaise, eventCase.Name + ": second handler runs once per raise");
                }
                else
                {
                    Verify.IsGreaterThan(firstAfterRaise, 0, eventCase.Name + ": first handler runs");
                    Verify.IsGreaterThan(secondAfterRaise, 0, eventCase.Name + ": second handler runs");
                }

                RunOnUIThreadReportingExceptions(eventCase.Name + " remove first", () => eventCase.Unsubscribe(firstHandler));
                firstHandler = null;
                RaiseAndWait(eventCase);
                int firstAfterRemove = 0, secondAfterRemove = 0;
                RunOnUIThread.Execute(() => { firstAfterRemove = first; secondAfterRemove = second; });
                Verify.AreEqual(firstAfterRaise, firstAfterRemove, eventCase.Name + ": a removed handler is not called");
                if (eventCase.ExactlyOnce)
                {
                    Verify.AreEqual(secondAfterRaise + 1, secondAfterRemove, eventCase.Name + ": the remaining handler still runs once");
                }
                else
                {
                    Verify.IsGreaterThan(secondAfterRemove, secondAfterRaise, eventCase.Name + ": the remaining handler still runs");
                }

                RunOnUIThreadReportingExceptions(eventCase.Name + " remove second", () => eventCase.Unsubscribe(secondHandler));
                secondHandler = null;
                RaiseAndWait(eventCase);
                int firstAtEnd = 0, secondAtEnd = 0;
                RunOnUIThread.Execute(() => { firstAtEnd = first; secondAtEnd = second; });
                Verify.AreEqual(firstAfterRemove, firstAtEnd, eventCase.Name + ": the first handler stays removed");
                Verify.AreEqual(secondAfterRemove, secondAtEnd, eventCase.Name + ": no handler runs after both are removed");

                // Re-subscribing after the last handler left must start from a clean registration: the new handler is
                // called as often per raise as a single handler was before (a leftover registration would deliver twice).
                int third = 0;
                RunOnUIThreadReportingExceptions(eventCase.Name + " re-subscribe", () =>
                {
                    var expectedSender = eventCase.Sender();
                    thirdHandler = eventCase.Subscribe(s => { if (!ReferenceEquals(s, expectedSender)) wrongSender++; third++; });
                });
                RaiseAndWait(eventCase);
                int thirdAfterRaise = 0, firstFinal = 0, secondFinal = 0;
                RunOnUIThread.Execute(() => { thirdAfterRaise = third; firstFinal = first; secondFinal = second; });
                int singleHandlerCallsPerRaise = secondAfterRemove - secondAfterRaise;
                if (eventCase.ExactlyOnce)
                {
                    Verify.AreEqual(1, thirdAfterRaise, eventCase.Name + ": a handler added after a full unsubscribe runs once per raise");
                }
                else if (eventCase.SameCountPerRaise)
                {
                    Verify.AreEqual(singleHandlerCallsPerRaise, thirdAfterRaise, eventCase.Name + ": a handler added after a full unsubscribe runs as often as a single handler did");
                }
                else
                {
                    Verify.IsGreaterThan(thirdAfterRaise, 0, eventCase.Name + ": a handler added after a full unsubscribe runs");
                }
                Verify.AreEqual(firstAtEnd, firstFinal, eventCase.Name + ": the first handler stays removed after re-subscribing");
                Verify.AreEqual(secondAtEnd, secondFinal, eventCase.Name + ": the second handler stays removed after re-subscribing");

                RunOnUIThreadReportingExceptions(eventCase.Name + " remove re-subscribed", () => eventCase.Unsubscribe(thirdHandler));
                thirdHandler = null;
                int wrongAtEnd = 0;
                RunOnUIThread.Execute(() => { wrongAtEnd = wrongSender; });
                Verify.AreEqual(0, wrongAtEnd, eventCase.Name + ": every call names the control as sender");
            }
            finally
            {
                // A failed step above must not leave handlers attached to the control.
                RunOnUIThread.Execute(() =>
                {
                    try
                    {
                        if (firstHandler != null) eventCase.Unsubscribe(firstHandler);
                        if (secondHandler != null) eventCase.Unsubscribe(secondHandler);
                        if (thirdHandler != null) eventCase.Unsubscribe(thirdHandler);
                    }
                    catch (Exception e)
                    {
                        // The original failure is already being reported; keep the cleanup failure visible too.
                        Log.Error(eventCase.Name + " cleanup: " + MuxcReflectionSweep.Describe(e));
                    }
                });
            }
        }

        private static void RaiseAndWait(EventCase eventCase)
        {
            RunOnUIThreadReportingExceptions(eventCase.Name + " raise", eventCase.Raise);
            if (eventCase.Wait != null)
            {
                eventCase.Wait();
            }
            else
            {
                IdleSynchronizer.Wait();
            }
        }

        // Product exceptions are reported with context instead of escaping the UI thread callback.
        private static void RunOnUIThreadReportingExceptions(string context, Action action)
        {
            Exception error = null;
            RunOnUIThread.Execute(() =>
            {
                try
                {
                    action();
                }
                catch (Exception e)
                {
                    error = e;
                }
            });
            if (error != null)
            {
                Verify.Fail(context + ": " + MuxcReflectionSweep.Describe(error));
            }
        }

        // Constructible controls DependencyObjects known to the metadata provider, plus the projected private types whose
        // generated property code is otherwise unreachable.
        private static IEnumerable<Type> GetSweepTypes(Microsoft.UI.Xaml.XamlTypeInfo.XamlControlsXamlMetaDataProvider provider)
        {
            return MuxcReflectionSweep.GetProjectedXamlNamespaceTypes()
                .Where(t => t.IsClass && typeof(DependencyObject).IsAssignableFrom(t)
                    && MuxcReflectionSweep.IsRegisteredClassEnumOrStruct(t, provider.GetXamlType(t.FullName)))
                .Concat(new[] { typeof(XamlAmbientLight), typeof(SpectrumBrush) });
        }

        private static DependencyObject CreateAttachedTarget(Type targetType)
        {
            if (targetType.IsAssignableFrom(typeof(Border)))
            {
                return new Border();
            }
            if (MuxcReflectionSweep.HasPublicDefaultConstructor(targetType))
            {
                return (DependencyObject)Activator.CreateInstance(targetType);
            }
            return null;
        }
    }
}
