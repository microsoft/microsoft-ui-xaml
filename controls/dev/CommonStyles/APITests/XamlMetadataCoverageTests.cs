// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Linq;
using System.Reflection;
using System.Threading;
using Common;
using MUXControlsTestApp.Utilities;
using Microsoft.UI;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Imaging;
using Microsoft.UI.Xaml.XamlTypeInfo;
using Windows.Foundation;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

using InkPresenter = global::Microsoft.UI.Xaml.Controls.InkPresenter;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
#if CSWINRT3_0
    using ItemCollectionTransitionProviderItemCollectionTransitionCompletedHandler = global::System.EventHandler<ItemCollectionTransitionProvider, ItemCollectionTransitionCompletedEventArgs>;
#else
    using ItemCollectionTransitionProviderItemCollectionTransitionCompletedHandler = global::Windows.Foundation.TypedEventHandler<ItemCollectionTransitionProvider, ItemCollectionTransitionCompletedEventArgs>;
#endif

    // Shared reflection helpers for the XAML metadata and generated dependency-property sweeps. Reflection is only used to
    // enumerate the projected Microsoft.UI.Xaml.Controls types and their public members; every oracle compares two public
    // routes (CLR projection vs. XAML metadata, typed accessor vs. DependencyProperty) or a documented contract.
    internal static class MuxcReflectionSweep
    {
        // Marker returned by CreateDistinctValue when no generic, side-effect-free value exists for a property type.
        internal static readonly object NoValue = new object();

        // Values for properties whose valid range is narrower than the generic rules below (each with its contract source).
        private static readonly Dictionary<string, Func<object>> s_valueOverrides = new Dictionary<string, Func<object>>
        {
            // ColorPicker/ColorSpectrum throw for hue > 359 and saturation/value > 100 (ColorPicker.cpp OnMinMax*Changed),
            // so the generic "+1" would leave the valid range for the maximum properties.
            { "MaxHue", () => 300 },
            { "MaxSaturation", () => 90 },
            { "MaxValue", () => 90 },
            // RatingControl coerces every Value <= 1 to the "unset" sentinel or to 1 (RatingControl.cpp CoerceValueBetweenMinAndMax).
            { "RatingControl.Value", () => 3.0 },
            { "RatingControl.PlaceholderValue", () => 3.0 },
            // SelectionModel selections must refer to an item of its Source.
            { "SelectionModel.Source", () => new List<string> { "x", "y", "z" } },
            { "SelectionModel.SelectedIndex", () => IndexPath.CreateFrom(1) },
            { "SelectionModel.AnchorIndex", () => IndexPath.CreateFrom(2) },
        };

        internal static XamlControlsXamlMetaDataProvider CreateProvider()
        {
            return new XamlControlsXamlMetaDataProvider();
        }

        // Every public, non-generic, non-delegate type the Microsoft.WinUI projection exports in a Microsoft.UI.Xaml* namespace.
        internal static List<Type> GetProjectedXamlNamespaceTypes()
        {
            return typeof(NavigationView).Assembly.GetExportedTypes()
                .Where(t => t.Namespace != null
                    && (t.Namespace == "Microsoft.UI.Xaml" || t.Namespace.StartsWith("Microsoft.UI.Xaml.", StringComparison.Ordinal))
                    && !t.IsNested
                    && !t.IsGenericType
                    && !typeof(Delegate).IsAssignableFrom(t)
                    && !(t.IsAbstract && t.IsSealed)) // static helper classes are not WinRT types
                .OrderBy(t => t.FullName, StringComparer.Ordinal)
                .ToList();
        }

        // A provider type is "registered" (explored by the generator, with base type and members) when it has a base type.
        // The controls metadata provider also answers for some Microsoft.UI.Xaml core types (Control, UIElement, Visibility,
        // ...); those are primitive placeholders without a base type, and interfaces never have one.
        internal static bool IsRegisteredClassEnumOrStruct(Type clrType, IXamlType xamlType)
        {
            return xamlType != null && !clrType.IsInterface && xamlType.BaseType != null;
        }

        internal static string GetExpectedBaseTypeName(Type clrType)
        {
            if (clrType.IsEnum) return "Int32";
            var baseType = clrType.BaseType;
            if (baseType == null || baseType == typeof(object)) return "Object";
            if (baseType == typeof(ValueType)) return "ValueType";
            if (baseType == typeof(Attribute)) return "Attribute";
            return baseType.FullName;
        }

        internal static bool HasPublicDefaultConstructor(Type type)
        {
            return !type.IsAbstract && type.GetConstructor(BindingFlags.Public | BindingFlags.Instance, null, Type.EmptyTypes, null) != null;
        }

        internal static DependencyProperty GetDeclaredDependencyProperty(Type type, string propertyName)
        {
            var staticProperty = type.GetProperty(propertyName + "Property", BindingFlags.Public | BindingFlags.Static | BindingFlags.DeclaredOnly);
            if (staticProperty == null || staticProperty.PropertyType != typeof(DependencyProperty))
            {
                return null;
            }
            return (DependencyProperty)staticProperty.GetValue(null);
        }

        internal static bool HasDeclaredDependencyProperty(Type type, string propertyName)
        {
            var staticProperty = type.GetProperty(propertyName + "Property", BindingFlags.Public | BindingFlags.Static | BindingFlags.DeclaredOnly);
            return staticProperty != null && staticProperty.PropertyType == typeof(DependencyProperty);
        }

        // Declared public instance properties of the WinRT class. Properties that only implement a .NET collection interface
        // (for example ICollection<T>.Count/IsReadOnly, which the projection adds to IVector-implementing classes such as
        // SwipeItems) are not WinRT properties of the class and have no XAML member, so they are left out.
        internal static List<PropertyInfo> GetDeclaredInstanceProperties(Type type)
        {
            var collectionInterfaceMethods = new HashSet<MethodInfo>();
            if (!type.IsInterface)
            {
                foreach (var implemented in type.GetInterfaces().Where(i => i.Namespace != null && i.Namespace.StartsWith("System.Collections", StringComparison.Ordinal)))
                {
                    collectionInterfaceMethods.UnionWith(type.GetInterfaceMap(implemented).TargetMethods);
                }
            }

            return type.GetProperties(BindingFlags.Public | BindingFlags.Instance | BindingFlags.DeclaredOnly)
                .Where(p => p.GetIndexParameters().Length == 0 && p.GetGetMethod() != null && !collectionInterfaceMethods.Contains(p.GetGetMethod()))
                .OrderBy(p => p.Name, StringComparer.Ordinal)
                .ToList();
        }

        internal static bool HasPublicSetter(PropertyInfo property)
        {
            return property.GetSetMethod() != null;
        }

        // Two observations are equivalent when they are the same object, equal values, IndexPaths that compare equal, or
        // collections/views with the same elements (some collection getters return a new view object on every call).
        internal static bool AreEquivalent(object expected, object actual)
        {
            if (ReferenceEquals(expected, actual)) return true;
            if (expected == null || actual == null) return false;
            if (expected.Equals(actual)) return true;
            long expectedIntegral, actualIntegral;
            if ((expected is Enum) != (actual is Enum) && TryGetIntegral(expected, out expectedIntegral) && TryGetIntegral(actual, out actualIntegral))
            {
                // Non-DP enum members are surfaced by the metadata as box_value<int>((int)enumValue)
                // (e.g. XamlMetadataProviderGenerated.h, ScrollingScrollOptions.AnimationMode); an enum and an integer
                // box are equivalent exactly when their 32-bit values match. Two different enum types never are.
                return unchecked((int)expectedIntegral) == unchecked((int)actualIntegral);
            }
            if (expected is IndexPath expectedPath && actual is IndexPath actualPath) return expectedPath.CompareTo(actualPath) == 0;
            if (expected is string || actual is string) return false;
            if (expected is IEnumerable expectedItems && actual is IEnumerable actualItems)
            {
                var left = expectedItems.Cast<object>().ToList();
                var right = actualItems.Cast<object>().ToList();
                if (left.Count != right.Count) return false;
                for (int i = 0; i < left.Count; i++)
                {
                    if (!ReferenceEquals(left[i], right[i]) && !Equals(left[i], right[i])) return false;
                }
                return true;
            }
            return false;
        }

        private static bool TryGetIntegral(object value, out long result)
        {
            switch (value)
            {
                case Enum e: result = Convert.ToInt64(e, global::System.Globalization.CultureInfo.InvariantCulture); return true;
                case int i: result = i; return true;
                case uint u: result = u; return true;
                case long l: result = l; return true;
                case short s: result = s; return true;
                case ushort us: result = us; return true;
                case byte b: result = b; return true;
                case sbyte sb: result = sb; return true;
                default: result = 0; return false;
            }
        }

        // Verify.AreEqual for values that may come back from the metadata as an integer box of an enum.
        internal static void VerifyEquivalent(object expected, object actual, string message)
        {
            Verify.IsTrue(AreEquivalent(expected, actual), message + ": expected " + Describe(expected) + ", got " + Describe(actual));
        }

        internal static string Describe(object value)
        {
            if (value == null) return "<null>";
            if (value is string s) return "\"" + s + "\"";
            return value.ToString() + " (" + value.GetType().Name + ")";
        }

        internal static string Describe(Exception e)
        {
            if (e == null) return "<no exception>";
            return e.GetType().Name + " 0x" + e.HResult.ToString("X8") + ": " + e.Message;
        }

        // Runs the action and returns the exception it threw (unwrapping reflection's TargetInvocationException), or null.
        internal static Exception CaptureException(Action action)
        {
            try
            {
                action();
                return null;
            }
            catch (TargetInvocationException e) when (e.InnerException != null)
            {
                return e.InnerException;
            }
            catch (Exception e)
            {
                return e;
            }
        }

        // Produces a valid value that differs from 'current' for a property of the given type, or NoValue when no generic,
        // side-effect-free value exists (interfaces such as IAnimatedVisualSource, abstract classes, collections).
        internal static object CreateDistinctValue(Type ownerType, string propertyName, Type propertyType, object current)
        {
            Func<object> factory;
            if (s_valueOverrides.TryGetValue(ownerType.Name + "." + propertyName, out factory) ||
                s_valueOverrides.TryGetValue(propertyName, out factory))
            {
                return factory();
            }

            var underlying = Nullable.GetUnderlyingType(propertyType);
            if (underlying != null)
            {
                return current == null ? CreateDistinctValue(ownerType, propertyName, underlying, Activator.CreateInstance(underlying)) : null;
            }

            if (propertyType == typeof(bool)) return !(bool)current;
            if (propertyType.IsEnum)
            {
                foreach (var value in Enum.GetValues(propertyType))
                {
                    if (!value.Equals(current)) return value;
                }
                return NoValue;
            }
            if (propertyType == typeof(int)) { int c = (int)current; return c == int.MaxValue ? c - 1 : c + 1; }
            if (propertyType == typeof(uint)) { uint c = (uint)current; return c == uint.MaxValue ? c - 1 : c + 1; }
            if (propertyType == typeof(long)) { long c = (long)current; return c == long.MaxValue ? c - 1 : c + 1; }
            if (propertyType == typeof(double)) return DistinctDouble((double)current);
            if (propertyType == typeof(float)) return (float)DistinctDouble((float)current);
            if (propertyType == typeof(string)) return (string)current == "SweepValue" ? "SweepValue2" : "SweepValue";
            if (propertyType == typeof(object))
            {
                // Items sources must be enumerable; any other object-typed property accepts a boxed string.
                if (propertyName.EndsWith("ItemsSource", StringComparison.Ordinal) || propertyName == "Source")
                {
                    return new List<string> { "a", "b", "c" };
                }
                // Object-typed item templates (ItemsRepeater, BreadcrumbBar, RadioButtons) must be a DataTemplate or an
                // element factory.
                if (propertyName.EndsWith("ItemTemplate", StringComparison.Ordinal))
                {
                    return new DataTemplate();
                }
                return "SweepObject";
            }
            if (propertyType == typeof(Thickness)) return current is Thickness t && t == new Thickness(1, 2, 3, 4) ? new Thickness(5, 6, 7, 8) : new Thickness(1, 2, 3, 4);
            if (propertyType == typeof(CornerRadius)) return current is CornerRadius r && r == new CornerRadius(1, 2, 3, 4) ? new CornerRadius(5, 6, 7, 8) : new CornerRadius(1, 2, 3, 4);
            if (propertyType == typeof(GridLength)) return current is GridLength g && g.Value == 42 ? new GridLength(24) : new GridLength(42);
            if (propertyType == typeof(global::Windows.UI.Color)) return current is global::Windows.UI.Color c2 && c2 == global::Windows.UI.Color.FromArgb(255, 10, 20, 30) ? global::Windows.UI.Color.FromArgb(255, 40, 50, 60) : global::Windows.UI.Color.FromArgb(255, 10, 20, 30);
            if (propertyType == typeof(Point)) return current is Point p && p == new Point(0.25f, 0.75f) ? new Point(0.5f, 0.5f) : new Point(0.25f, 0.75f);
            if (propertyType == typeof(Size)) return current is Size sz && sz == new Size(10, 20) ? new Size(30, 40) : new Size(10, 20);
            if (propertyType == typeof(Rect)) return current is Rect rc && rc == new Rect(1, 2, 3, 4) ? new Rect(5, 6, 7, 8) : new Rect(1, 2, 3, 4);
            if (propertyType == typeof(TimeSpan)) return ((TimeSpan)current) + TimeSpan.FromSeconds(1);
            if (propertyType == typeof(Uri)) return new Uri("ms-appx:///SweepValue.png");
            if (propertyType == typeof(global::Windows.Devices.Geolocation.Geopoint))
            {
                return new global::Windows.Devices.Geolocation.Geopoint(new global::Windows.Devices.Geolocation.BasicGeoposition { Latitude = 47.64, Longitude = -122.13 });
            }
            if (typeof(global::System.Windows.Input.ICommand).IsAssignableFrom(propertyType) || propertyType == typeof(global::System.Windows.Input.ICommand)) return new XamlUICommand();
            if (propertyType.IsAssignableFrom(typeof(SolidColorBrush))) return new SolidColorBrush(Colors.Teal);
            if (propertyType.IsAssignableFrom(typeof(SymbolIconSource))) return new SymbolIconSource { Symbol = Symbol.Accept };
            if (propertyType.IsAssignableFrom(typeof(SymbolIcon))) return new SymbolIcon(Symbol.Accept);
            if (propertyType.IsAssignableFrom(typeof(Flyout))) return new Flyout();
            if (propertyType.IsAssignableFrom(typeof(BitmapImage))) return new BitmapImage();
            if (propertyType.IsAssignableFrom(typeof(Border))) return new Border();
            if (propertyType.IsClass && propertyType.Namespace != null && propertyType.Namespace.StartsWith("Microsoft.UI.Xaml", StringComparison.Ordinal) &&
                HasPublicDefaultConstructor(propertyType) && !typeof(IEnumerable).IsAssignableFrom(propertyType))
            {
                return Activator.CreateInstance(propertyType);
            }
            return NoValue;
        }

        private static double DistinctDouble(double current)
        {
            if (double.IsNaN(current)) return 0.5;
            if (double.IsInfinity(current)) return Math.Sign(current) * 1000.0;
            if (current == 0) return 0.5;
            return current * 0.5;
        }
    }

    // Covers controls\dev\dll\XamlMetadataProviderGenerated.h (the c_typeEntries table behind the public
    // Microsoft.UI.Xaml.XamlTypeInfo.XamlControlsXamlMetaDataProvider): type creation callbacks, activators, non-DP
    // member getters/setters, enum CreateFromString parsers and collection add functions.
    [TestClass]
    public partial class XamlMetadataCoverageTests : ApiTestBase
    {
        // Layout-context base classes whose public properties only forward to overridable *Core methods that the base class
        // does not implement (VirtualizingLayoutContext.cpp and NonVirtualizingLayoutContext.cpp throw hresult_not_implemented;
        // only the contexts ItemsRepeater/LayoutPanel derive supply values). For a directly constructed base instance the
        // member sweep requires the metadata getter to fail exactly like the CLR getter instead of comparing values.
        private static readonly Dictionary<Type, string> s_overridableOnlyTypes = new Dictionary<Type, string>
        {
            { typeof(VirtualizingLayoutContext), "ItemCount/VisibleRect/RealizationRect/RecommendedAnchorIndex/LayoutOrigin forward to unimplemented *Core overrides" },
            { typeof(NonVirtualizingLayoutContext), "Children forwards to the unimplemented ChildrenCore override" },
        };

        // Explicitly listed table entries that must resolve even if reflection over the projection changes: interfaces,
        // structs, non-constructible classes, discovered (non-MUXC) entries and CustomAttributes. Value: expected
        // BaseType.FullName (null for interfaces and primitive placeholders).
        private static readonly Dictionary<string, string> s_mustResolve = new Dictionary<string, string>
        {
            { "Microsoft.UI.Xaml.Controls.IAnimatedVisual", null },
            { "Microsoft.UI.Xaml.Controls.IAnimatedVisual2", null },
            { "Microsoft.UI.Xaml.Controls.IAnimatedVisualSource3", null },
            { "Microsoft.UI.Xaml.Controls.IDynamicAnimatedVisualSource", null },
            { "Microsoft.UI.Xaml.Controls.ISelfPlayingAnimatedVisual", null },
            { "Microsoft.UI.Xaml.Controls.IKeyIndexMapping", null },
            { "Microsoft.UI.Xaml.Controls.IApplicationViewSpanningRects", null },
            { "Microsoft.UI.Xaml.Controls.Primitives.IScrollControllerPanningInfo", null },
            { "Microsoft.UI.Xaml.Controls.IndexPath", "Object" },
            { "Microsoft.UI.Xaml.Controls.FlowLayoutAnchorInfo", "ValueType" },
            { "Microsoft.UI.Xaml.Controls.ItemsSourceView", "Object" },
            { "Microsoft.UI.Xaml.Controls.SelectionModel", "Object" },
            { "Microsoft.UI.Xaml.Controls.LayoutContext", "Microsoft.UI.Xaml.DependencyObject" },
            { "Microsoft.UI.Xaml.Controls.VirtualizingLayoutContext", "Microsoft.UI.Xaml.Controls.LayoutContext" },
            { "Microsoft.UI.Xaml.Controls.NonVirtualizingLayoutContext", "Microsoft.UI.Xaml.Controls.LayoutContext" },
            { "Microsoft.UI.Xaml.Controls.Primitives.ScrollSnapPointBase", "Microsoft.UI.Xaml.Controls.Primitives.SnapPointBase" },
            { "Microsoft.UI.Xaml.Controls.Primitives.ZoomSnapPointBase", "Microsoft.UI.Xaml.Controls.Primitives.SnapPointBase" },
            { "Microsoft.UI.Xaml.Media.RevealBackgroundBrush", "Microsoft.UI.Xaml.Media.RevealBrush" },
            { "Microsoft.UI.Xaml.Media.RevealBorderBrush", "Microsoft.UI.Xaml.Media.RevealBrush" },
            { "Microsoft.UI.Xaml.XamlTypeInfo.XamlControlsXamlMetaDataProvider", "Object" },
            { "Microsoft.UI.Xaml.CustomAttributes.MUXHasCustomActivationFactoryAttribute", "Attribute" },
            { "Microsoft.UI.Xaml.CustomAttributes.MUXOverrideEnsurePropertiesAttribute", "Attribute" },
            { "Microsoft.UI.Xaml.CustomAttributes.MUXPropertyChangedCallbackAttribute", "Attribute" },
            { "Microsoft.UI.Xaml.CustomAttributes.MUXPropertyChangedCallbackMethodNameAttribute", "Attribute" },
            { "Microsoft.UI.Xaml.CustomAttributes.MUXPropertyDefaultValueAttribute", "Attribute" },
            { "Microsoft.UI.Xaml.CustomAttributes.MUXPropertyNeedsDependencyPropertyFieldAttribute", "Attribute" },
            { "Microsoft.UI.Xaml.CustomAttributes.MUXPropertyTypeAttribute", "Attribute" },
            { "Microsoft.UI.Xaml.CustomAttributes.MUXPropertyValidationCallbackAttribute", "Attribute" },
            { "Attribute", "Object" },
            { "ValueType", "Object" },
            { "TimeSpan", "ValueType" },
            { "Uri", "Object" },
            { "Windows.Foundation.Point", "ValueType" },
            { "Windows.Foundation.Rect", "ValueType" },
            { "Windows.Foundation.Numerics.Vector4", "ValueType" },
            { "Windows.UI.Color", "ValueType" },
            { "Windows.Devices.Geolocation.Geopoint", "Object" },
            { "Windows.ApplicationModel.Contacts.Contact", "Object" },
            { "Microsoft.Web.WebView2.Core.CoreWebView2", "Object" },
            { "Microsoft.UI.Composition.CompositionObject", "Object" },
            { "Microsoft.UI.Composition.CompositionPropertySet", "Object" },
            { "Windows.Globalization.NumberFormatting.INumberFormatter2", "Object" },
            { "Windows.UI.Input.Inking.InkDrawingAttributes", "Object" },
            { "Windows.Foundation.Collections.IReadOnlyDictionary`2<String,Double>", "Object" },
            { "Windows.Foundation.Collections.IReadOnlyList`1<Microsoft.UI.Xaml.Controls.IndexPath>", "Object" },
            { "Windows.Foundation.Collections.IReadOnlyList`1<Microsoft.UI.Xaml.UIElement>", "Object" },
            { "Windows.Foundation.Collections.IReadOnlyList`1<Object>", "Object" },
            { "Boolean", null },
            { "Double", null },
            { "Int32", null },
            { "String", null },
            { "Object", null },
            { "Microsoft.UI.Xaml.Controls.Control", null },
        };

        // Enums the table describes that live outside the Microsoft.WinUI projection.
        private static readonly Type[] s_externalEnums =
        {
            typeof(Microsoft.UI.Composition.CompositionColorSpace),
            typeof(Microsoft.UI.Composition.SystemBackdrops.MicaKind),
            typeof(global::Windows.UI.Core.CoreInputDeviceTypes),
        };

        // Namespaces whose types the table describes for markup tooling but which have no activation factory. Their
        // IsConstructible flag comes from the attribute's default constructor, but no class is registered in
        // Microsoft.UI.Xaml.Controls.dll's activation table, so ActivateInstance can only fail. Excluded from activation.
        private const string CustomAttributesNamespace = "Microsoft.UI.Xaml.CustomAttributes.";

        // Scenario: every projected Microsoft.UI.Xaml* type the controls metadata provider knows, looked up by name and by Type.
        // Expected: FullName and UnderlyingType identify the projected type, BaseType matches the CLR base type (Int32 for
        // enums), IsConstructible matches "has a public parameterless constructor", and the explicit must-resolve list of
        // interfaces, structs, discovered and attribute entries resolves with the expected base type.
        [TestMethod]
        public void VerifyProviderResolvesProjectedControlsTypes()
        {
            var failures = new List<string>();
            int registeredCount = 0;
            int interfaceCount = 0;
            RunOnUIThread.Execute(() =>
            {
                var provider = MuxcReflectionSweep.CreateProvider();
                foreach (var type in MuxcReflectionSweep.GetProjectedXamlNamespaceTypes())
                {
                    try
                    {
                        var xamlType = provider.GetXamlType(type.FullName);
                        if (xamlType == null)
                        {
                            continue;
                        }

                        if (xamlType.FullName != type.FullName)
                        {
                            failures.Add(type.FullName + ": FullName was " + xamlType.FullName);
                        }

                        var byType = provider.GetXamlType(type);
                        if (byType == null || byType.FullName != type.FullName)
                        {
                            failures.Add(type.FullName + ": GetXamlType(Type) disagrees with GetXamlType(string)");
                        }

                        if (type.IsInterface)
                        {
                            interfaceCount++;
                            if (xamlType.BaseType != null)
                            {
                                failures.Add(type.FullName + ": an interface must not report a base type, got " + xamlType.BaseType.FullName);
                            }
                            continue;
                        }

                        if (!MuxcReflectionSweep.IsRegisteredClassEnumOrStruct(type, xamlType))
                        {
                            continue; // Microsoft.UI.Xaml core placeholder entry.
                        }

                        registeredCount++;
                        var expectedBase = MuxcReflectionSweep.GetExpectedBaseTypeName(type);
                        if (xamlType.BaseType.FullName != expectedBase)
                        {
                            failures.Add(type.FullName + ": BaseType " + xamlType.BaseType.FullName + ", expected " + expectedBase);
                        }

                        if (xamlType.UnderlyingType != type)
                        {
                            failures.Add(type.FullName + ": UnderlyingType " + xamlType.UnderlyingType + " is not the projected type");
                        }

                        bool expectedConstructible = !type.IsEnum && !type.IsValueType && MuxcReflectionSweep.HasPublicDefaultConstructor(type);
                        if (xamlType.IsConstructible != expectedConstructible)
                        {
                            failures.Add(type.FullName + ": IsConstructible " + xamlType.IsConstructible + ", expected " + expectedConstructible);
                        }

                        if (xamlType.IsArray || xamlType.IsMarkupExtension)
                        {
                            failures.Add(type.FullName + ": controls types are neither arrays nor markup extensions");
                        }
                    }
                    catch (Exception e)
                    {
                        failures.Add(type.FullName + ": " + MuxcReflectionSweep.Describe(e));
                    }
                }

                foreach (var pair in s_mustResolve)
                {
                    try
                    {
                        var xamlType = provider.GetXamlType(pair.Key);
                        if (xamlType == null)
                        {
                            failures.Add(pair.Key + ": not resolved");
                            continue;
                        }
                        if (xamlType.FullName != pair.Key)
                        {
                            failures.Add(pair.Key + ": FullName was " + xamlType.FullName);
                        }
                        var actualBase = xamlType.BaseType?.FullName;
                        if (actualBase != pair.Value)
                        {
                            failures.Add(pair.Key + ": BaseType " + (actualBase ?? "<null>") + ", expected " + (pair.Value ?? "<null>"));
                        }
                    }
                    catch (Exception e)
                    {
                        failures.Add(pair.Key + ": " + MuxcReflectionSweep.Describe(e));
                    }
                }
            });

            Log.Comment("Registered controls types checked: " + registeredCount + ", interfaces checked: " + interfaceCount);
            ReportFailures(failures);
            // The controls library registers well over a hundred classes, enums and structs; a small count means the
            // reflection filter stopped finding them and the sweep above would pass vacuously.
            Verify.IsGreaterThan(registeredCount, 150, "Number of registered controls types found through the projection");
            Verify.IsGreaterThan(interfaceCount, 5, "Number of controls interfaces found through the projection");
        }

        // Scenario: names the table must not resolve, and the primitive entries it does resolve.
        // Expected: unknown names in a known namespace, unknown namespaces, unknown bare names and the empty string return
        // null; Boolean/Double/Int32/String/Object resolve as non-constructible primitives with Primitive TypeName kind.
        [TestMethod]
        public void VerifyProviderLookupOfUnknownAndPrimitiveNames()
        {
            RunOnUIThread.Execute(() =>
            {
                var provider = MuxcReflectionSweep.CreateProvider();
                foreach (var unknown in new[]
                    {
                        "Microsoft.UI.Xaml.Controls.NoSuchType",       // known namespace prefix, no entry
                        "Contoso.Controls.NavigationView",             // unknown namespace prefix
                        "Windows.Foundation.Collections.IVector`1<Contoso.Item>", // known prefix, unknown generic instance
                        "NoSuchPrimitive",                              // no namespace, no entry
                        "microsoft.ui.xaml.controls.navigationview",   // lookups are case-sensitive
                        "",
                    })
                {
                    Verify.IsNull(provider.GetXamlType(unknown), "GetXamlType(\"" + unknown + "\") must return null");
                }

                foreach (var primitive in new[] { "Boolean", "Double", "Int32", "String", "Object", "Single" })
                {
                    var xamlType = provider.GetXamlType(primitive);
                    Verify.IsNotNull(xamlType, primitive + " must resolve");
                    Verify.AreEqual(primitive, xamlType.FullName, primitive + " FullName");
                    Verify.IsNull(xamlType.BaseType, primitive + " has no base type");
                    Verify.IsFalse(xamlType.IsConstructible, primitive + " is not constructible through the metadata");
                    Verify.IsNull(xamlType.ActivateInstance(), primitive + " ActivateInstance returns null");
                    Verify.IsNull(xamlType.GetMember("Length"), primitive + " has no members");
                }

                // A lookup after the first creation describes the same type.
                var first = provider.GetXamlType("Microsoft.UI.Xaml.Controls.NavigationView");
                var second = new XamlControlsXamlMetaDataProvider().GetXamlType("Microsoft.UI.Xaml.Controls.NavigationView");
                Verify.IsNotNull(first);
                Verify.AreEqual(first.FullName, second.FullName);
                Verify.AreEqual(first.BaseType.FullName, second.BaseType.FullName);
                Verify.IsNull(first.GetMember("NoSuchMember"), "Unknown member names return null");
            });
        }

        // Scenario: IXamlType.ActivateInstance for every registered, constructible controls type.
        // Expected: each call returns a new instance of exactly the projected type (two calls never return the same object);
        // non-constructible registered types return null.
        [TestMethod]
        public void VerifyActivateInstanceCreatesEveryConstructibleType()
        {
            var failures = new List<string>();
            int activated = 0;
            RunOnUIThread.Execute(() =>
            {
                var provider = MuxcReflectionSweep.CreateProvider();
                foreach (var type in MuxcReflectionSweep.GetProjectedXamlNamespaceTypes())
                {
                    if (type.FullName.StartsWith(CustomAttributesNamespace, StringComparison.Ordinal))
                    {
                        Log.Comment("Excluded from activation (no activation factory for markup attributes): " + type.FullName);
                        continue;
                    }

                    try
                    {
                        var xamlType = provider.GetXamlType(type.FullName);
                        if (!MuxcReflectionSweep.IsRegisteredClassEnumOrStruct(type, xamlType))
                        {
                            continue;
                        }

                        if (!xamlType.IsConstructible)
                        {
                            if (xamlType.ActivateInstance() != null)
                            {
                                failures.Add(type.FullName + ": non-constructible type returned an instance");
                            }
                            continue;
                        }

                        var instance = xamlType.ActivateInstance();
                        var another = xamlType.ActivateInstance();
                        if (instance == null || another == null)
                        {
                            failures.Add(type.FullName + ": ActivateInstance returned null");
                            continue;
                        }
                        if (instance.GetType() != type)
                        {
                            failures.Add(type.FullName + ": ActivateInstance returned " + instance.GetType().FullName);
                        }
                        if (ReferenceEquals(instance, another))
                        {
                            failures.Add(type.FullName + ": two activations returned the same object");
                        }
                        activated++;
                    }
                    catch (Exception e)
                    {
                        failures.Add(type.FullName + ": " + MuxcReflectionSweep.Describe(e));
                    }
                }
            });

            Log.Comment("Activated types: " + activated);
            ReportFailures(failures);
            Verify.IsGreaterThan(activated, 100, "Number of constructible controls types activated through the metadata");
        }

        // Scenario: IXamlType.CreateFromString for every enum the table describes (controls enums found through the
        // projection plus CompositionColorSpace, MicaKind and CoreInputDeviceTypes).
        // Expected: every defined name parses to the same value as Enum.Parse; the base type is Int32; names are matched
        // exactly, so empty, unknown, lower-cased and numeric strings throw ArgumentException (E_INVALIDARG).
        [TestMethod]
        public void VerifyEnumCreateFromStringMatchesEnumNames()
        {
            var failures = new List<string>();
            int enumCount = 0;
            int nameCount = 0;
            RunOnUIThread.Execute(() =>
            {
                var provider = MuxcReflectionSweep.CreateProvider();
                var enums = MuxcReflectionSweep.GetProjectedXamlNamespaceTypes().Where(t => t.IsEnum).Concat(s_externalEnums);
                foreach (var enumType in enums)
                {
                    var xamlType = provider.GetXamlType(enumType.FullName);
                    if (xamlType == null || xamlType.BaseType == null)
                    {
                        if (s_externalEnums.Contains(enumType))
                        {
                            failures.Add(enumType.FullName + ": expected an enum entry in the controls table");
                        }
                        continue; // Not described by the controls table, or a core placeholder.
                    }

                    enumCount++;
                    if (xamlType.BaseType.FullName != "Int32")
                    {
                        failures.Add(enumType.FullName + ": enum base type " + xamlType.BaseType.FullName);
                    }

                    foreach (var name in Enum.GetNames(enumType))
                    {
                        nameCount++;
                        try
                        {
                            var parsed = xamlType.CreateFromString(name);
                            var expected = Enum.Parse(enumType, name);
                            if (!expected.Equals(parsed))
                            {
                                failures.Add(enumType.FullName + "." + name + ": CreateFromString returned " + MuxcReflectionSweep.Describe(parsed));
                            }
                        }
                        catch (Exception e)
                        {
                            failures.Add(enumType.FullName + "." + name + ": " + MuxcReflectionSweep.Describe(e));
                        }
                    }

                    var firstName = Enum.GetNames(enumType)[0];
                    foreach (var invalid in new[] { string.Empty, "NotAValue", firstName.ToLowerInvariant() == firstName ? firstName.ToUpperInvariant() : firstName.ToLowerInvariant(), "0" })
                    {
                        try
                        {
                            var result = xamlType.CreateFromString(invalid);
                            failures.Add(enumType.FullName + ": CreateFromString(\"" + invalid + "\") returned " + MuxcReflectionSweep.Describe(result) + " instead of throwing");
                        }
                        catch (ArgumentException)
                        {
                        }
                        catch (Exception e)
                        {
                            failures.Add(enumType.FullName + ": CreateFromString(\"" + invalid + "\") threw " + MuxcReflectionSweep.Describe(e) + " instead of ArgumentException");
                        }
                    }
                }
            });

            Log.Comment("Enums checked: " + enumCount + ", names parsed: " + nameCount);
            ReportFailures(failures);
            Verify.IsGreaterThan(enumCount, 60, "Number of enums described by the controls table");
        }

        // Scenario: every declared public property of every registered controls class, on activated instances, instances
        // reachable from them (template settings) and sample instances of types without a default constructor.
        // Expected: the metadata exposes a member with the same name, IsDependencyProperty matches the presence of the
        // public XxxProperty field, IsAttachable is false, non-DP members are read-only exactly when the CLR property has
        // no public setter, the member type resolves, member.GetValue equals the CLR getter, and writable non-DP members
        // written through the metadata are observed through the CLR getter.
        [TestMethod]
        public void VerifyMembersMatchClrProperties()
        {
            var failures = new List<string>();
            int memberCount = 0;
            int valueChecks = 0;
            int writeChecks = 0;
            RunOnUIThread.Execute(() =>
            {
                var provider = MuxcReflectionSweep.CreateProvider();
                var registered = MuxcReflectionSweep.GetProjectedXamlNamespaceTypes()
                    .Where(t => t.IsClass)
                    .Select(t => new { Type = t, XamlType = provider.GetXamlType(t.FullName) })
                    .Where(x => MuxcReflectionSweep.IsRegisteredClassEnumOrStruct(x.Type, x.XamlType))
                    .ToList();
                var registeredTypes = new HashSet<Type>(registered.Select(x => x.Type));
                var factories = CreateInstanceFactories(registered.Select(x => x.Type));

                // Instances of registered types that have no factory, reached through properties of created instances
                // (for example ProgressBar.TemplateSettings).
                var reachable = new Dictionary<Type, object>();
                foreach (var factory in factories)
                {
                    object owner = TryCreate(factory.Key, factory.Value, failures);
                    if (owner == null) continue;
                    foreach (var property in MuxcReflectionSweep.GetDeclaredInstanceProperties(factory.Key))
                    {
                        object value;
                        try { value = property.GetValue(owner); } catch { continue; } // Reported by the member checks below.
                        if (value != null && registeredTypes.Contains(value.GetType()) && !factories.ContainsKey(value.GetType()) && !reachable.ContainsKey(value.GetType()))
                        {
                            reachable.Add(value.GetType(), value);
                        }
                    }
                }

                foreach (var entry in registered)
                {
                    var type = entry.Type;
                    var xamlType = entry.XamlType;
                    Func<object> factory;
                    factories.TryGetValue(type, out factory);
                    object shared;
                    reachable.TryGetValue(type, out shared);

                    foreach (var property in MuxcReflectionSweep.GetDeclaredInstanceProperties(type))
                    {
                        string id = type.FullName + "." + property.Name;
                        memberCount++;
                        try
                        {
                            var member = xamlType.GetMember(property.Name);
                            if (member == null)
                            {
                                failures.Add(id + ": no metadata member");
                                continue;
                            }

                            bool hasDp = MuxcReflectionSweep.HasDeclaredDependencyProperty(type, property.Name);
                            if (member.Name != property.Name) failures.Add(id + ": member name " + member.Name);
                            if (member.IsDependencyProperty != hasDp) failures.Add(id + ": IsDependencyProperty " + member.IsDependencyProperty + ", XxxProperty field present " + hasDp);
                            if (member.IsAttachable) failures.Add(id + ": instance members are not attachable");
                            if (!hasDp && member.IsReadOnly != !MuxcReflectionSweep.HasPublicSetter(property))
                            {
                                failures.Add(id + ": IsReadOnly " + member.IsReadOnly + " but CLR property has public setter " + MuxcReflectionSweep.HasPublicSetter(property));
                            }
                            var memberType = member.Type;
                            if (memberType == null || string.IsNullOrEmpty(memberType.FullName))
                            {
                                failures.Add(id + ": member type does not resolve");
                            }

                            object instance = factory != null ? TryCreate(type, factory, failures) : shared;
                            if (instance == null) continue;

                            if (s_overridableOnlyTypes.ContainsKey(type))
                            {
                                // The base implementation has no value to report: both routes must fail the same way.
                                var clrError = MuxcReflectionSweep.CaptureException(() => property.GetValue(instance));
                                var metadataError = MuxcReflectionSweep.CaptureException(() => member.GetValue(instance));
                                valueChecks++;
                                if (clrError == null || metadataError == null || clrError.HResult != metadataError.HResult)
                                {
                                    failures.Add(id + ": base-class getter failure differs - CLR " + MuxcReflectionSweep.Describe(clrError) + ", metadata " + MuxcReflectionSweep.Describe(metadataError));
                                }
                                continue;
                            }

                            var clrValue = property.GetValue(instance);
                            var metadataValue = member.GetValue(instance);
                            valueChecks++;
                            if (!MuxcReflectionSweep.AreEquivalent(clrValue, metadataValue))
                            {
                                failures.Add(id + ": metadata value " + MuxcReflectionSweep.Describe(metadataValue) + " differs from CLR value " + MuxcReflectionSweep.Describe(clrValue));
                            }

                            if (!hasDp && !member.IsReadOnly && factory != null)
                            {
                                var newValue = MuxcReflectionSweep.CreateDistinctValue(type, property.Name, property.PropertyType, clrValue);
                                if (newValue == MuxcReflectionSweep.NoValue)
                                {
                                    Log.Comment(id + ": metadata write skipped (no generic value for " + property.PropertyType.Name + ")");
                                    continue;
                                }
                                member.SetValue(instance, newValue);
                                var readBack = property.GetValue(instance);
                                writeChecks++;
                                if (!MuxcReflectionSweep.AreEquivalent(newValue, readBack))
                                {
                                    failures.Add(id + ": metadata SetValue(" + MuxcReflectionSweep.Describe(newValue) + ") read back as " + MuxcReflectionSweep.Describe(readBack));
                                }
                            }
                        }
                        catch (Exception e)
                        {
                            failures.Add(id + ": " + MuxcReflectionSweep.Describe(e));
                        }
                    }
                }

                // Sample instances created from their constructor arguments expose those arguments through the metadata.
                var label = new AnnotatedScrollBarLabel("SweepLabel", 12.5);
                var labelType = provider.GetXamlType(typeof(AnnotatedScrollBarLabel).FullName);
                MuxcReflectionSweep.VerifyEquivalent("SweepLabel", labelType.GetMember("Content").GetValue(label), "AnnotatedScrollBarLabel.Content through metadata");
                MuxcReflectionSweep.VerifyEquivalent(12.5, labelType.GetMember("ScrollOffset").GetValue(label), "AnnotatedScrollBarLabel.ScrollOffset through metadata");

                var repeated = new RepeatedScrollSnapPoint(15, 10, 5, 105, ScrollSnapPointsAlignment.Far);
                var repeatedType = provider.GetXamlType(typeof(RepeatedScrollSnapPoint).FullName);
                MuxcReflectionSweep.VerifyEquivalent(15.0, repeatedType.GetMember("Offset").GetValue(repeated), "RepeatedScrollSnapPoint.Offset");
                MuxcReflectionSweep.VerifyEquivalent(10.0, repeatedType.GetMember("Interval").GetValue(repeated), "RepeatedScrollSnapPoint.Interval");
                MuxcReflectionSweep.VerifyEquivalent(5.0, repeatedType.GetMember("Start").GetValue(repeated), "RepeatedScrollSnapPoint.Start");
                MuxcReflectionSweep.VerifyEquivalent(105.0, repeatedType.GetMember("End").GetValue(repeated), "RepeatedScrollSnapPoint.End");
                MuxcReflectionSweep.VerifyEquivalent(ScrollSnapPointsAlignment.Far,
                    provider.GetXamlType(typeof(ScrollSnapPointBase).FullName).GetMember("Alignment").GetValue(repeated), "ScrollSnapPointBase.Alignment");

                var itemsSourceView = new ItemsSourceView(new List<string> { "a", "b" });
                var itemsSourceViewType = provider.GetXamlType(typeof(ItemsSourceView).FullName);
                MuxcReflectionSweep.VerifyEquivalent(2, itemsSourceViewType.GetMember("Count").GetValue(itemsSourceView), "ItemsSourceView.Count through metadata");
                MuxcReflectionSweep.VerifyEquivalent(false, itemsSourceViewType.GetMember("HasKeyIndexMapping").GetValue(itemsSourceView), "ItemsSourceView.HasKeyIndexMapping through metadata");
            });

            Log.Comment("Members checked: " + memberCount + ", value comparisons: " + valueChecks + ", metadata writes: " + writeChecks);
            ReportFailures(failures);
            Verify.IsGreaterThan(memberCount, 500, "Number of declared controls properties checked");
            Verify.IsGreaterThan(valueChecks, 400, "Number of member values compared");
            Verify.IsGreaterThan(writeChecks, 5, "Number of non-DP members written through the metadata");
        }

        // Scenario: the table's collection entries (IVector/IObservableVector instantiations, SwipeItems) and the
        // IMap<String,DataTemplate> entry, used on real owner collections.
        // Expected: IsCollection/IsDictionary report the capability; on a collection that already holds an item, AddToVector
        // appends exactly the given item at the end and leaves the existing item in place;
        // AddToMap inserts the key/value pair.
        [TestMethod]
        public void VerifyCollectionTypesAddItemsThroughMetadata()
        {
            RunOnUIThread.Execute(() =>
            {
                var provider = MuxcReflectionSweep.CreateProvider();

                var swipeItems = new SwipeItems();
                VerifyAddToVector(provider, typeof(SwipeItems).FullName, swipeItems, new SwipeItem { Text = "Seed" }, new SwipeItem { Text = "Swipe" });

                VerifyAddToVector(provider, "Windows.Foundation.Collections.IObservableVector`1<Microsoft.UI.Xaml.Media.GradientStop>",
                    new RadialGradientBrush().GradientStops, new GradientStop { Color = Colors.Blue, Offset = 0.0 }, new GradientStop { Color = Colors.Red, Offset = 0.5 });
                VerifyAddToVector(provider, "Windows.Foundation.Collections.IVector`1<Microsoft.UI.Xaml.Controls.AnnotatedScrollBarLabel>",
                    new AnnotatedScrollBar().Labels, new AnnotatedScrollBarLabel("Seed", 0.0), new AnnotatedScrollBarLabel("Label", 1.0));
                VerifyAddToVector(provider, "Windows.Foundation.Collections.IVector`1<Microsoft.UI.Xaml.Controls.MapElement>",
                    new MapElementsLayer().MapElements, new MapIcon(), new MapIcon());
                VerifyAddToVector(provider, "Windows.Foundation.Collections.IVector`1<Microsoft.UI.Xaml.Controls.MapLayer>",
                    new MapControl().Layers, new MapElementsLayer(), new MapElementsLayer());
                VerifyAddToVector(provider, "Windows.Foundation.Collections.IVector`1<Microsoft.UI.Xaml.Controls.SelectorBarItem>",
                    new SelectorBar().Items, new SelectorBarItem { Text = "Seed" }, new SelectorBarItem { Text = "Item" });
                VerifyAddToVector(provider, "Windows.Foundation.Collections.IVector`1<Object>",
                    new NavigationView().MenuItems, new NavigationViewItem { Content = "Seed" }, new NavigationViewItem { Content = "Item" });
                var scrollPresenter = new ScrollPresenter();
                VerifyAddToVector(provider, "Windows.Foundation.Collections.IVector`1<Microsoft.UI.Xaml.Controls.Primitives.ScrollSnapPointBase>",
                    scrollPresenter.HorizontalSnapPoints, new ScrollSnapPoint(5, ScrollSnapPointsAlignment.Near), new ScrollSnapPoint(10, ScrollSnapPointsAlignment.Near));
                VerifyAddToVector(provider, "Windows.Foundation.Collections.IVector`1<Microsoft.UI.Xaml.Controls.Primitives.ZoomSnapPointBase>",
                    scrollPresenter.ZoomSnapPoints, new ZoomSnapPoint(1.5), new ZoomSnapPoint(2.0));
                VerifyAddToVector(provider, "Windows.Foundation.Collections.IVector`1<Microsoft.UI.Xaml.Controls.TreeViewNode>",
                    new TreeViewNode().Children, new TreeViewNode { Content = "Seed" }, new TreeViewNode { Content = "Child" });
                VerifyAddToVector(provider, "Windows.Foundation.Collections.IVector`1<Int32>",
                    new PipsPager().TemplateSettings.PipsPagerItems, 3, 7);
                VerifyAddToVector(provider, "Windows.Foundation.Collections.IVector`1<Microsoft.UI.Xaml.Media.Brush>",
                    new List<Brush>(), new SolidColorBrush(Colors.Green), new SolidColorBrush(Colors.Blue));
                VerifyAddToVector(provider, "Windows.Foundation.Collections.IVector`1<Microsoft.UI.Xaml.Controls.MenuBarItem>",
                    new MenuBar().Items, new MenuBarItem { Title = "Seed" }, new MenuBarItem { Title = "File" });
                VerifyAddToVector(provider, "Windows.Foundation.Collections.IVector`1<Microsoft.UI.Xaml.Controls.MenuFlyoutItemBase>",
                    new MenuBarItem().Items, new MenuFlyoutItem { Text = "Seed" }, new MenuFlyoutItem { Text = "Open" });
                VerifyAddToVector(provider, "Windows.Foundation.Collections.IObservableVector`1<Microsoft.UI.Xaml.Controls.ICommandBarElement>",
                    new CommandBarFlyout().PrimaryCommands, new AppBarButton { Label = "Seed" }, new AppBarButton { Label = "Cut" });

                var mapType = provider.GetXamlType("Windows.Foundation.Collections.IMap`2<String,Microsoft.UI.Xaml.DataTemplate>");
                Verify.IsNotNull(mapType, "IMap<String,DataTemplate> entry");
                Verify.IsTrue(mapType.IsDictionary, "IMap entry is a dictionary");
                Verify.IsFalse(mapType.IsCollection, "IMap entry is not a vector");
                var factory = new RecyclingElementFactory();
                var template = new DataTemplate();
                int before = factory.Templates.Count;
                mapType.AddToMap(factory.Templates, "SweepKey", template);
                Verify.AreEqual(before + 1, factory.Templates.Count, "AddToMap adds one entry");
                Verify.IsTrue(factory.Templates.ContainsKey("SweepKey"), "AddToMap inserts the key");
                Verify.AreSame(template, factory.Templates["SweepKey"], "AddToMap stores the value under the key");
            });
        }

        // Scenario: an InkCanvas in the live tree (its InkPresenter is created once the canvas is loaded) and the metadata of
        // its ink objects.
        // Expected: every member read through the metadata equals the CLR property; writable members written through the
        // metadata (IsInputEnabled, InputDeviceTypes, HighContrastAdjustment, eraser/barrel-button input, processing Mode and
        // RightDragAction) are observed through the CLR getters; the stroke input, unprocessed input and wet-stroke source
        // report the same presenter.
        [TestMethod]
        public void VerifyInkMembersOnLoadedInkCanvas()
        {
            InkCanvas inkCanvas = null;
            RunOnUIThread.Execute(() =>
            {
                inkCanvas = new InkCanvas { Width = 400, Height = 300 };
                Content = inkCanvas;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var provider = MuxcReflectionSweep.CreateProvider();
                var presenter = inkCanvas.InkPresenter;
                Verify.IsNotNull(presenter, "A loaded InkCanvas exposes its InkPresenter");
                Verify.AreSame(presenter, provider.GetXamlType(typeof(InkCanvas).FullName).GetMember("InkPresenter").GetValue(inkCanvas), "InkCanvas.InkPresenter through metadata");

                var presenterType = provider.GetXamlType(typeof(InkPresenter).FullName);
                Verify.IsNotNull(presenterType, "InkPresenter metadata");

                bool originalEnabled = presenter.IsInputEnabled;
                presenterType.GetMember("IsInputEnabled").SetValue(presenter, !originalEnabled);
                Verify.AreEqual(!originalEnabled, presenter.IsInputEnabled, "IsInputEnabled written through metadata");
                MuxcReflectionSweep.VerifyEquivalent(!originalEnabled, presenterType.GetMember("IsInputEnabled").GetValue(presenter), "IsInputEnabled read through metadata");
                presenter.IsInputEnabled = originalEnabled;

                var originalDevices = presenter.InputDeviceTypes;
                var newDevices = originalDevices == (global::Windows.UI.Core.CoreInputDeviceTypes.Pen | global::Windows.UI.Core.CoreInputDeviceTypes.Mouse)
                    ? global::Windows.UI.Core.CoreInputDeviceTypes.Pen
                    : global::Windows.UI.Core.CoreInputDeviceTypes.Pen | global::Windows.UI.Core.CoreInputDeviceTypes.Mouse;
                presenterType.GetMember("InputDeviceTypes").SetValue(presenter, newDevices);
                Verify.AreEqual(newDevices, presenter.InputDeviceTypes, "InputDeviceTypes written through metadata");
                MuxcReflectionSweep.VerifyEquivalent(newDevices, presenterType.GetMember("InputDeviceTypes").GetValue(presenter), "InputDeviceTypes read through metadata");
                presenter.InputDeviceTypes = originalDevices;

                var originalContrast = presenter.HighContrastAdjustment;
                var newContrast = originalContrast == InkHighContrastAdjustment.UseOriginalColors ? InkHighContrastAdjustment.UseSystemColors : InkHighContrastAdjustment.UseOriginalColors;
                presenterType.GetMember("HighContrastAdjustment").SetValue(presenter, newContrast);
                Verify.AreEqual(newContrast, presenter.HighContrastAdjustment, "HighContrastAdjustment written through metadata");
                MuxcReflectionSweep.VerifyEquivalent(newContrast, presenterType.GetMember("HighContrastAdjustment").GetValue(presenter), "HighContrastAdjustment read through metadata");
                presenter.HighContrastAdjustment = originalContrast;

                var inputConfiguration = presenter.InputConfiguration;
                Verify.AreSame(inputConfiguration, presenterType.GetMember("InputConfiguration").GetValue(presenter), "InputConfiguration through metadata");
                var configurationType = provider.GetXamlType(typeof(InkInputConfiguration).FullName);
                bool eraser = inputConfiguration.IsEraserInputEnabled;
                configurationType.GetMember("IsEraserInputEnabled").SetValue(inputConfiguration, !eraser);
                Verify.AreEqual(!eraser, inputConfiguration.IsEraserInputEnabled, "IsEraserInputEnabled written through metadata");
                MuxcReflectionSweep.VerifyEquivalent(!eraser, configurationType.GetMember("IsEraserInputEnabled").GetValue(inputConfiguration), "IsEraserInputEnabled read through metadata");
                inputConfiguration.IsEraserInputEnabled = eraser;
                bool barrel = inputConfiguration.IsPrimaryBarrelButtonInputEnabled;
                configurationType.GetMember("IsPrimaryBarrelButtonInputEnabled").SetValue(inputConfiguration, !barrel);
                Verify.AreEqual(!barrel, inputConfiguration.IsPrimaryBarrelButtonInputEnabled, "IsPrimaryBarrelButtonInputEnabled written through metadata");
                MuxcReflectionSweep.VerifyEquivalent(!barrel, configurationType.GetMember("IsPrimaryBarrelButtonInputEnabled").GetValue(inputConfiguration), "IsPrimaryBarrelButtonInputEnabled read through metadata");
                inputConfiguration.IsPrimaryBarrelButtonInputEnabled = barrel;

                var processing = presenter.InputProcessingConfiguration;
                Verify.AreSame(processing, presenterType.GetMember("InputProcessingConfiguration").GetValue(presenter), "InputProcessingConfiguration through metadata");
                var processingType = provider.GetXamlType(typeof(InkInputProcessingConfiguration).FullName);
                var mode = processing.Mode;
                var newMode = mode == InkInputProcessingMode.Inking ? InkInputProcessingMode.Erasing : InkInputProcessingMode.Inking;
                processingType.GetMember("Mode").SetValue(processing, newMode);
                Verify.AreEqual(newMode, processing.Mode, "Mode written through metadata");
                MuxcReflectionSweep.VerifyEquivalent(newMode, processingType.GetMember("Mode").GetValue(processing), "Mode read through metadata");
                processing.Mode = mode;
                var rightDrag = processing.RightDragAction;
                var newRightDrag = rightDrag == InkInputRightDragAction.LeaveUnprocessed ? InkInputRightDragAction.AllowProcessing : InkInputRightDragAction.LeaveUnprocessed;
                processingType.GetMember("RightDragAction").SetValue(processing, newRightDrag);
                Verify.AreEqual(newRightDrag, processing.RightDragAction, "RightDragAction written through metadata");
                MuxcReflectionSweep.VerifyEquivalent(newRightDrag, processingType.GetMember("RightDragAction").GetValue(processing), "RightDragAction read through metadata");
                processing.RightDragAction = rightDrag;

                var strokeContainer = presenter.StrokeContainer;
                Verify.AreSame(strokeContainer, presenterType.GetMember("StrokeContainer").GetValue(presenter), "StrokeContainer through metadata");
                MuxcReflectionSweep.VerifyEquivalent(strokeContainer.BoundingRect,
                    provider.GetXamlType(typeof(InkStrokeContainer).FullName).GetMember("BoundingRect").GetValue(strokeContainer), "BoundingRect through metadata");

                var strokeInput = presenter.StrokeInput;
                Verify.AreSame(strokeInput, presenterType.GetMember("StrokeInput").GetValue(presenter), "StrokeInput through metadata");
                Verify.AreSame(presenter, provider.GetXamlType(typeof(InkStrokeInput).FullName).GetMember("InkPresenter").GetValue(strokeInput), "InkStrokeInput.InkPresenter through metadata");

                var unprocessed = presenter.UnprocessedInput;
                Verify.AreSame(unprocessed, presenterType.GetMember("UnprocessedInput").GetValue(presenter), "UnprocessedInput through metadata");
                Verify.AreSame(presenter, provider.GetXamlType(typeof(InkUnprocessedInput).FullName).GetMember("InkPresenter").GetValue(unprocessed), "InkUnprocessedInput.InkPresenter through metadata");

                var wetStrokeSource = CoreWetStrokeUpdateSource.Create(presenter);
                Verify.AreSame(presenter, provider.GetXamlType(typeof(CoreWetStrokeUpdateSource).FullName).GetMember("InkPresenter").GetValue(wetStrokeSource), "CoreWetStrokeUpdateSource.InkPresenter through metadata");

                Content = null;
            });
        }

        // Scenario: an ItemsRepeater measured with a custom VirtualizingLayout, a NonVirtualizingLayout, and an item insertion
        // reported to a transition provider.
        // Expected: the layout context, layout state, ItemsSourceView, ItemCollectionTransition and its progress expose the
        // same values through the metadata as through the CLR, and context values written through the metadata
        // (LayoutOrigin, LayoutState) are observed through the CLR.
        [TestMethod]
        public void VerifyLayoutContextAndTransitionMembers()
        {
            var failures = new List<string>();
            int virtualizingMeasures = 0;
            int nonVirtualizingMeasures = 0;
            ItemsRepeater repeater = null;
            ProbeTransitionProvider transitionProvider = null;
            var data = new ObservableCollection<string>(new[] { "One", "Two", "Three" });
            var completedEvent = new AutoResetEvent(false);
            ItemCollectionTransition addTransition = null;
            UIElement insertedElement = null;
            ProbeVirtualizingLayout virtualizingLayout = null;
            ProbeNonVirtualizingLayout nonVirtualizingLayout = null;
            ItemCollectionTransitionProviderItemCollectionTransitionCompletedHandler onTransitionCompleted = (sender, args) =>
            {
                // Transitions of the initially loaded items can complete in the same frame; only the one reported
                // for the inserted element is used.
                if (insertedElement != null && args.Element == insertedElement &&
                    args.Transition.Operation == ItemCollectionTransitionOperation.Add && addTransition == null)
                {
                    addTransition = args.Transition;
                    completedEvent.Set();
                }
            };

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    var provider = MuxcReflectionSweep.CreateProvider();
                    var virtualizingContextType = provider.GetXamlType(typeof(VirtualizingLayoutContext).FullName);
                    var nonVirtualizingContextType = provider.GetXamlType(typeof(NonVirtualizingLayoutContext).FullName);
                    var contextType = provider.GetXamlType(typeof(LayoutContext).FullName);

                    virtualizingLayout = new ProbeVirtualizingLayout();
                    virtualizingLayout.OnMeasure = context =>
                    {
                        try
                        {
                            virtualizingMeasures++;
                            Check(failures, "ItemCount", context.ItemCount, virtualizingContextType.GetMember("ItemCount").GetValue(context));
                            Check(failures, "ItemCount equals the source count", data.Count, context.ItemCount);
                            Check(failures, "RealizationRect", context.RealizationRect, virtualizingContextType.GetMember("RealizationRect").GetValue(context));
                            Check(failures, "RecommendedAnchorIndex", context.RecommendedAnchorIndex, virtualizingContextType.GetMember("RecommendedAnchorIndex").GetValue(context));
                            Check(failures, "VisibleRect", context.VisibleRect, virtualizingContextType.GetMember("VisibleRect").GetValue(context));
                            var origin = context.LayoutOrigin;
                            Check(failures, "LayoutOrigin", origin, virtualizingContextType.GetMember("LayoutOrigin").GetValue(context));
                            virtualizingContextType.GetMember("LayoutOrigin").SetValue(context, new Point(1, 2));
                            Check(failures, "LayoutOrigin written through metadata", new Point(1, 2), context.LayoutOrigin);
                            context.LayoutOrigin = origin;

                            var state = context.LayoutState;
                            Check(failures, "LayoutState", state, contextType.GetMember("LayoutState").GetValue(context));
                            contextType.GetMember("LayoutState").SetValue(context, "SweepState");
                            Check(failures, "LayoutState written through metadata", "SweepState", context.LayoutState);
                            context.LayoutState = state;
                        }
                        catch (Exception e)
                        {
                            failures.Add("VirtualizingLayoutContext: " + MuxcReflectionSweep.Describe(e));
                        }
                    };

                    nonVirtualizingLayout = new ProbeNonVirtualizingLayout();
                    nonVirtualizingLayout.OnMeasure = context =>
                    {
                        try
                        {
                            nonVirtualizingMeasures++;
                            var children = context.Children;
                            Check(failures, "NonVirtualizingLayoutContext.Children", children, nonVirtualizingContextType.GetMember("Children").GetValue(context));
                        }
                        catch (Exception e)
                        {
                            failures.Add("NonVirtualizingLayoutContext: " + MuxcReflectionSweep.Describe(e));
                        }
                    };

                    var virtualizingRepeater = new ItemsRepeater { ItemsSource = data, Layout = virtualizingLayout, Height = 100 };
                    var nonVirtualizingRepeater = new ItemsRepeater { ItemsSource = data, Layout = nonVirtualizingLayout, Height = 100 };

                    transitionProvider = new ProbeTransitionProvider();
                    transitionProvider.TransitionCompleted += onTransitionCompleted;
                    repeater = new ItemsRepeater
                    {
                        ItemsSource = data,
                        ItemTransitionProvider = transitionProvider,
                        ItemTemplate = (DataTemplate)XamlReader.Load("<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='{Binding}' Height='20'/></DataTemplate>"),
                    };

                    var panel = new StackPanel();
                    panel.Children.Add(virtualizingRepeater);
                    panel.Children.Add(nonVirtualizingRepeater);
                    panel.Children.Add(repeater);
                    Content = panel;
                    Content.UpdateLayout();

                    var repeaterType = provider.GetXamlType(typeof(ItemsRepeater).FullName);
                    var view = virtualizingRepeater.ItemsSourceView;
                    Check(failures, "ItemsRepeater.ItemsSourceView", view, repeaterType.GetMember("ItemsSourceView").GetValue(virtualizingRepeater));
                    var viewType = provider.GetXamlType(typeof(ItemsSourceView).FullName);
                    Check(failures, "ItemsSourceView.Count", 3, viewType.GetMember("Count").GetValue(view));

                    addTransition = null;
                    data.Insert(0, "New");
                    Content.UpdateLayout();
                    insertedElement = repeater.TryGetElement(0);
                    Verify.IsNotNull(insertedElement, "The inserted item is realized");
                });

                Verify.IsTrue(completedEvent.WaitOne(DefaultWaitTimeInMS), "TransitionCompleted for the inserted item within " + DefaultWaitTimeInMS + "ms");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var provider = MuxcReflectionSweep.CreateProvider();
                    var transitionType = provider.GetXamlType(typeof(ItemCollectionTransition).FullName);
                    Verify.IsNotNull(addTransition, "An Add transition was reported");
                    Check(failures, "Operation", ItemCollectionTransitionOperation.Add, transitionType.GetMember("Operation").GetValue(addTransition));
                    Check(failures, "Triggers", addTransition.Triggers, transitionType.GetMember("Triggers").GetValue(addTransition));
                    Check(failures, "OldBounds", addTransition.OldBounds, transitionType.GetMember("OldBounds").GetValue(addTransition));
                    Check(failures, "NewBounds", addTransition.NewBounds, transitionType.GetMember("NewBounds").GetValue(addTransition));
                    Check(failures, "HasStarted before Start", false, transitionType.GetMember("HasStarted").GetValue(addTransition));

                    var progress = addTransition.Start();
                    Check(failures, "HasStarted after Start", true, transitionType.GetMember("HasStarted").GetValue(addTransition));
                    var progressType = provider.GetXamlType(typeof(ItemCollectionTransitionProgress).FullName);
                    Check(failures, "Progress.Transition", addTransition, progressType.GetMember("Transition").GetValue(progress));
                    Check(failures, "Progress.Element", progress.Element, progressType.GetMember("Element").GetValue(progress));
                    Check(failures, "Progress.Element is the inserted container", insertedElement, progress.Element);
                    progress.Complete();
                });
            }
            finally
            {
                // Detach the handler and the layout probes even when a step above failed, so later layout passes and
                // Start()/Complete() calls cannot re-enter them.
                RunOnUIThread.Execute(() =>
                {
                    if (transitionProvider != null)
                    {
                        transitionProvider.TransitionCompleted -= onTransitionCompleted;
                    }
                    if (virtualizingLayout != null) virtualizingLayout.OnMeasure = null;
                    if (nonVirtualizingLayout != null) nonVirtualizingLayout.OnMeasure = null;
                    Content = null;
                });
            }

            ReportFailures(failures);
            Verify.IsGreaterThan(virtualizingMeasures, 0, "The custom VirtualizingLayout was measured");
            Verify.IsGreaterThan(nonVirtualizingMeasures, 0, "The custom NonVirtualizingLayout was measured");
        }

        // Scenario: metadata members the per-type sweep does not reach - read-only enum members declared on non-constructible
        // base types (InkToolbarMenuButton.MenuKind, InkToolbarToggleButton.ToggleKind, InkToolbarToolButton.ToolKind,
        // Layout.IndexBasedLayoutOrientation), read on concrete derived instances, and writable non-DP members whose values
        // the sweep cannot create (ScrollPresenter.HorizontalScrollController/VerticalScrollController take an
        // IScrollController, RecyclingElementFactory.Templates an IMap<String, DataTemplate>).
        // Expected: the inherited members report the derived instance's kind (MenuKind Stencil, ToggleKind Ruler, ToolKind
        // Pencil) and the same IndexBasedLayoutOrientation as the CLR getter; values written through the metadata are the
        // values the CLR getters return.
        [TestMethod]
        public void VerifyInheritedAndInterfaceTypedMembersThroughMetadata()
        {
            var failures = new List<string>();
            ScrollPresenter scrollPresenter = null;
            RunOnUIThread.Execute(() =>
            {
                try
                {
                    var provider = MuxcReflectionSweep.CreateProvider();
                    Func<Type, string, IXamlMember> getMember = (type, name) =>
                    {
                        var member = provider.GetXamlType(type.FullName)?.GetMember(name);
                        Verify.IsNotNull(member, type.Name + "." + name + " metadata member");
                        return member;
                    };

                    Check(failures, "InkToolbarMenuButton.MenuKind of an InkToolbarStencilButton", InkToolbarMenuKind.Stencil,
                        getMember(typeof(InkToolbarMenuButton), "MenuKind").GetValue(new InkToolbarStencilButton()));
                    Check(failures, "InkToolbarToggleButton.ToggleKind of an InkToolbarRulerButton", InkToolbarToggle.Ruler,
                        getMember(typeof(InkToolbarToggleButton), "ToggleKind").GetValue(new InkToolbarRulerButton()));
                    Check(failures, "InkToolbarToolButton.ToolKind of an InkToolbarPencilButton", InkToolbarTool.Pencil,
                        getMember(typeof(InkToolbarToolButton), "ToolKind").GetValue(new InkToolbarPencilButton()));

                    var orientationMember = getMember(typeof(Layout), "IndexBasedLayoutOrientation");
                    foreach (var orientation in new[] { Orientation.Vertical, Orientation.Horizontal })
                    {
                        var stackLayout = new StackLayout { Orientation = orientation };
                        Check(failures, "Layout.IndexBasedLayoutOrientation of a " + orientation + " StackLayout",
                            stackLayout.IndexBasedLayoutOrientation, orientationMember.GetValue(stackLayout));
                    }

                    scrollPresenter = new ScrollPresenter();
                    var horizontalController = new CompositionScrollController();
                    var verticalController = new CompositionScrollController();
                    getMember(typeof(ScrollPresenter), "HorizontalScrollController").SetValue(scrollPresenter, horizontalController);
                    getMember(typeof(ScrollPresenter), "VerticalScrollController").SetValue(scrollPresenter, verticalController);
                    Verify.IsTrue(ReferenceEquals(horizontalController, scrollPresenter.HorizontalScrollController),
                        "ScrollPresenter.HorizontalScrollController written through the metadata is the CLR value");
                    Verify.IsTrue(ReferenceEquals(verticalController, scrollPresenter.VerticalScrollController),
                        "ScrollPresenter.VerticalScrollController written through the metadata is the CLR value");

                    var factory = new RecyclingElementFactory();
                    var template = (DataTemplate)XamlReader.Load(
                        "<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock /></DataTemplate>");
                    getMember(typeof(RecyclingElementFactory), "Templates").SetValue(factory, new Dictionary<string, DataTemplate> { { "Item", template } });
                    var templates = factory.Templates;
                    Verify.IsNotNull(templates, "RecyclingElementFactory.Templates written through the metadata");
                    if (templates != null)
                    {
                        Verify.AreEqual(1, templates.Count, "RecyclingElementFactory.Templates holds exactly the written entry");
                        Verify.IsTrue(templates.ContainsKey("Item") && ReferenceEquals(template, templates["Item"]),
                            "RecyclingElementFactory.Templates maps the written key to the written template");
                    }
                }
                catch (Exception e)
                {
                    failures.Add(MuxcReflectionSweep.Describe(e is TargetInvocationException && e.InnerException != null ? e.InnerException : e));
                }
                finally
                {
                    if (scrollPresenter != null)
                    {
                        scrollPresenter.HorizontalScrollController = null;
                        scrollPresenter.VerticalScrollController = null;
                    }
                }
            });

            ReportFailures(failures);
        }

        private static void Check(List<string> failures, string what, object expected, object actual)
        {
            if (!MuxcReflectionSweep.AreEquivalent(expected, actual))
            {
                failures.Add(what + ": expected " + MuxcReflectionSweep.Describe(expected) + ", got " + MuxcReflectionSweep.Describe(actual));
            }
        }

        private static void VerifyAddToVector(IXamlMetadataProvider provider, string typeName, object collection, object seed, object item)
        {
            // Any product failure is reported with the entry name; an exception must not escape the UI-thread callback.
            try
            {
                var xamlType = provider.GetXamlType(typeName);
                Verify.IsNotNull(xamlType, typeName + " entry");
                if (xamlType == null) return;
                Verify.AreEqual(typeName, xamlType.FullName, typeName + " FullName");
                Verify.IsTrue(xamlType.IsCollection, typeName + " IsCollection");
                Verify.IsFalse(xamlType.IsDictionary, typeName + " IsDictionary");
                Verify.IsNotNull(collection, typeName + " owner collection");

                // The owner collection first gets an existing item through its own (CLR) Add, so that "appended at the end" and
                // "existing items keep their position" distinguish Append from an insertion at the front.
                AddThroughCollectionInterface(collection, seed);
                // Snapshots avoid enumerating SwipeItems: it does not implement IIterable.First (SwipeItems.h).
                var list = SnapshotList(collection);
                Verify.IsGreaterThan(list.Count, 0, typeName + ": the owner collection holds an existing item before AddToVector");
                Verify.IsTrue(MuxcReflectionSweep.AreEquivalent(seed, list[list.Count - 1]), typeName + ": the existing item is in the owner collection");
                xamlType.AddToVector(collection, item);
                var after = SnapshotList(collection);
                Verify.AreEqual(list.Count + 1, after.Count, typeName + ": AddToVector adds exactly one item");
                if (after.Count != list.Count + 1) return;
                Verify.IsTrue(MuxcReflectionSweep.AreEquivalent(item, after[after.Count - 1]), typeName + ": AddToVector appends the given item at the end");
                for (int i = 0; i < list.Count; i++)
                {
                    Verify.IsTrue(MuxcReflectionSweep.AreEquivalent(list[i], after[i]), typeName + ": existing items keep their position");
                }
            }
            catch (Exception e)
            {
                Verify.Fail(typeName + ": " + MuxcReflectionSweep.Describe(e is TargetInvocationException && e.InnerException != null ? e.InnerException : e));
            }
        }

        // Adds an item through the owner collection's ICollection<T>.Add (IVector.Append), independent of the XAML metadata.
        private static void AddThroughCollectionInterface(object collection, object item)
        {
            // A native IVector<Int32> (PipsPagerItems) is projected through dynamic interface casting, so its runtime type does
            // not list ICollection<int>; the cast still resolves it.
            if (item is int number && collection is ICollection<int> numbers)
            {
                numbers.Add(number);
                return;
            }
            var collectionInterface = collection.GetType().GetInterfaces()
                .First(i => i.IsGenericType && i.GetGenericTypeDefinition() == typeof(ICollection<>) && i.GetGenericArguments()[0].IsInstanceOfType(item));
            collectionInterface.GetMethod("Add").Invoke(collection, new[] { item });
        }

        // Items of a collection. SwipeItems is read through its IList<SwipeItem> Count/indexer (IVector Size/GetAt) because it
        // does not implement IIterable.First (SwipeItems.h); every other owner collection is enumerated.
        private static List<object> SnapshotList(object collection)
        {
            if (collection is SwipeItems swipeItems)
            {
                var items = new List<object>(swipeItems.Count);
                for (int i = 0; i < swipeItems.Count; i++)
                {
                    items.Add(swipeItems[i]);
                }
                return items;
            }
            return ((IEnumerable)collection).Cast<object>().ToList();
        }

        // Types without a public default constructor that the member sweep still needs instances of, plus SelectionModel
        // (which needs a Source for its selection members), each created through its public constructor or factory.
        private static Dictionary<Type, Func<object>> CreateInstanceFactories(IEnumerable<Type> registeredTypes)
        {
            var factories = new Dictionary<Type, Func<object>>();
            foreach (var type in registeredTypes)
            {
                if (MuxcReflectionSweep.HasPublicDefaultConstructor(type) && !type.FullName.StartsWith(CustomAttributesNamespace, StringComparison.Ordinal))
                {
                    var captured = type;
                    factories[type] = () => Activator.CreateInstance(captured);
                }
            }

            factories[typeof(SelectionModel)] = () => new SelectionModel { Source = new List<string> { "a", "b", "c" } };
            factories[typeof(AnnotatedScrollBarLabel)] = () => new AnnotatedScrollBarLabel("SweepLabel", 12.5);
            factories[typeof(ScrollingScrollOptions)] = () => new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore);
            factories[typeof(ScrollingZoomOptions)] = () => new ScrollingZoomOptions(ScrollingAnimationMode.Enabled, ScrollingSnapPointsMode.Default);
            factories[typeof(ScrollSnapPoint)] = () => new ScrollSnapPoint(10.0, ScrollSnapPointsAlignment.Center);
            factories[typeof(RepeatedScrollSnapPoint)] = () => new RepeatedScrollSnapPoint(15, 10, 5, 105, ScrollSnapPointsAlignment.Near);
            factories[typeof(ZoomSnapPoint)] = () => new ZoomSnapPoint(2.0);
            factories[typeof(RepeatedZoomSnapPoint)] = () => new RepeatedZoomSnapPoint(1.5, 0.5, 1.0, 4.0);
            factories[typeof(ItemsSourceView)] = () => new ItemsSourceView(new List<string> { "a", "b" });
            return factories;
        }

        private static object TryCreate(Type type, Func<object> factory, List<string> failures)
        {
            try
            {
                return factory();
            }
            catch (Exception e)
            {
                failures.Add(type.FullName + ": construction failed: " + MuxcReflectionSweep.Describe(e));
                return null;
            }
        }

        // Every sweep reports all mismatches (with type/member names) instead of stopping at the first one.
        internal static void ReportFailures(List<string> failures)
        {
            foreach (var failure in failures)
            {
                Log.Error(failure);
            }
            Verify.AreEqual(0, failures.Count, failures.Count == 0 ? "No mismatches" : failures.Count + " mismatches; first: " + failures[0]);
        }

        private sealed partial class ProbeVirtualizingLayout : VirtualizingLayout
        {
            public Action<VirtualizingLayoutContext> OnMeasure { get; set; }

            protected override Size MeasureOverride(VirtualizingLayoutContext context, Size availableSize)
            {
                OnMeasure?.Invoke(context);
                return new Size(100, 60);
            }

            protected override Size ArrangeOverride(VirtualizingLayoutContext context, Size finalSize)
            {
                return finalSize;
            }
        }

        private sealed partial class ProbeNonVirtualizingLayout : NonVirtualizingLayout
        {
            public Action<NonVirtualizingLayoutContext> OnMeasure { get; set; }

            protected override Size MeasureOverride(NonVirtualizingLayoutContext context, Size availableSize)
            {
                OnMeasure?.Invoke(context);
                return new Size(100, 60);
            }

            protected override Size ArrangeOverride(NonVirtualizingLayoutContext context, Size finalSize)
            {
                return finalSize;
            }
        }

        // Declines every animation, so transitions are completed by the provider and reported through TransitionCompleted.
        private sealed partial class ProbeTransitionProvider : ItemCollectionTransitionProvider
        {
            protected override bool ShouldAnimateCore(ItemCollectionTransition transition)
            {
                return false;
            }

            protected override void StartTransitions(IList<ItemCollectionTransition> transitions)
            {
            }
        }
    }
}
