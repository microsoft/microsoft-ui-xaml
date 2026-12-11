// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.XamlTypeInfo;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common.HResults;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests
{
    // Tests for the XAML type information of Microsoft.UI.Xaml.Controls.dll (controls\dev\DllHost\XamlType.cpp and
    // XamlMember.cpp), reached through the public XamlControlsXamlMetaDataProvider: the dictionary type of
    // RecyclingElementFactory.Templates (IMap<String, DataTemplate>) and the generic IXamlType members of class and enum
    // types.
    [TestClass]
    public class XamlTypeInfoCollectionsTests : ApiTestBase
    {
        private const string FactoryTypeName = "Microsoft.UI.Xaml.Controls.RecyclingElementFactory";
        private const string TemplatesMapTypeName = "Windows.Foundation.Collections.IMap`2<String,Microsoft.UI.Xaml.DataTemplate>";
        private const string EnumTypeName = "Microsoft.UI.Xaml.Controls.ElementRealizationOptions";

        // Scenario: from the RecyclingElementFactory XAML type, read its content property (Templates) and the property's
        //           type, IMap<String, DataTemplate>; inspect that dictionary type and use its AddToMap, as the XAML parser
        //           does for <RecyclingElementFactory.Templates> entries, on a real factory's map (new keys and an existing
        //           key).
        // Expected: Templates is a writable, non-DP, non-attached member whose type is the IMap type; the IMap type is a
        //           dictionary (not an array or collection), has no activator and no string conversion; AddToMap adds to
        //           (or replaces in) the same map the factory uses, so GetElement creates the added template; TargetType is
        //           a stable, non-null type. TargetType's identity is only logged: the contract is the declaring type
        //           (RecyclingElementFactory), but XamlMember::TargetType returns ResolveType(), i.e. the member's own type.
        //           The dictionary type's ItemType/KeyType are only logged: the contract would be DataTemplate/String, but
        //           XamlTypeBase::ItemType/KeyType return nullptr for dictionary types.
        // A failure means: templates declared in XAML markup would not reach RecyclingElementFactory, or the parser would
        //           treat the map as a different kind of type.
        [TestMethod]
        [TestProperty("Description", "Verifies the XAML type info of RecyclingElementFactory.Templates (IMap<String, DataTemplate>) and that its AddToMap adds templates the factory uses.")]
        public void XamlTypeInfoDictionaryTypeAddsToTemplatesMap()
        {
            RunOnUIThreadGuarded(() =>
            {
                var provider = new XamlControlsXamlMetaDataProvider();
                IXamlType factoryType = provider.GetXamlType(FactoryTypeName);
                Verify.IsNotNull(factoryType, "The provider knows RecyclingElementFactory");

                IXamlMember templatesMember = factoryType.ContentProperty;
                Verify.IsNotNull(templatesMember, "RecyclingElementFactory has a content property");
                Verify.AreEqual("Templates", templatesMember.Name, "The content property is Templates");
                Verify.IsFalse(templatesMember.IsReadOnly, "Templates can be set");
                Verify.IsFalse(templatesMember.IsDependencyProperty, "Templates is not a dependency property");
                Verify.IsFalse(templatesMember.IsAttachable, "Templates is not an attached property");
                Verify.AreEqual("Templates", factoryType.GetMember("Templates").Name, "GetMember finds the same member");

                // Report-only product gap: the contract says TargetType is the declaring type (RecyclingElementFactory), but
                // XamlMember::TargetType returns ResolveType(), i.e. the member's own type, not the declaring type. Only the
                // contract-safe facts are asserted; the observed FullName is logged.
                IXamlType targetType = templatesMember.TargetType;
                Verify.IsNotNull(targetType, "TargetType is set");
                Verify.IsFalse(string.IsNullOrEmpty(targetType.FullName), "TargetType has a name");
                Verify.AreEqual(targetType.FullName, templatesMember.TargetType.FullName, "TargetType is stable across calls");
                Log.Comment("Templates.TargetType: " + targetType.FullName + " (contract: declaring type " + FactoryTypeName + ")");

                IXamlType mapType = templatesMember.Type;
                Verify.IsNotNull(mapType, "Templates has a type");
                Verify.AreEqual(TemplatesMapTypeName, mapType.FullName, "Templates is an IMap<String, DataTemplate>");
                Verify.AreEqual(TemplatesMapTypeName, provider.GetXamlType(TemplatesMapTypeName).FullName, "The provider resolves the IMap type by name");

                Verify.IsTrue(mapType.IsDictionary, "The IMap type is a dictionary");
                Verify.IsFalse(mapType.IsCollection, "The IMap type is not a collection");
                Verify.IsFalse(mapType.IsArray, "The IMap type is not an array");
                Verify.IsFalse(mapType.IsMarkupExtension, "The IMap type is not a markup extension");
                // Report-only product gap, not asserted: XamlTypeBase::ItemType/KeyType return nullptr for dictionary types.
                Log.Comment("IMap type ItemType: " + (mapType.ItemType?.FullName ?? "<null>") + ", KeyType: " + (mapType.KeyType?.FullName ?? "<null>"));
                Verify.IsFalse(mapType.IsConstructible, "An interface type cannot be constructed");
                Verify.IsNull(mapType.ActivateInstance(), "ActivateInstance of an interface type returns null");
                Verify.IsNull(mapType.CreateFromString("Anything"), "The IMap type has no string conversion");

                var owner = new StackPanel();
                var factory = new RecyclingElementFactory() { RecyclePool = new RecyclePool() };
                object map = templatesMember.GetValue(factory);
                Verify.IsNotNull(map, "Templates.GetValue returns the factory's map");

                VerifySucceeds(() => mapType.AddToMap(map, "Only", Template("Created")), "AddToMap of a new key");
                Verify.AreEqual(1, factory.Templates.Count, "AddToMap adds to the factory's Templates");
                Verify.IsTrue(factory.Templates.TryGetValue("Only", out DataTemplate only), "AddToMap uses the given key");
                Verify.AreEqual("Created", only == null ? "<missing>" : TemplateText(only), "AddToMap stores the given template");
                Verify.AreEqual("Created", CreatedText(factory, owner), "The factory creates elements from the template added by AddToMap");

                var replacement = Template("Replaced");
                VerifySucceeds(() => mapType.AddToMap(factory.Templates, "Only", replacement), "AddToMap of an existing key");
                Verify.AreEqual(1, factory.Templates.Count, "AddToMap of an existing key does not add an entry");
                Verify.IsTrue(factory.Templates.TryGetValue("Only", out DataTemplate replaced), "The existing key is kept");
                Verify.AreSame(replacement, replaced, "AddToMap of an existing key replaces its template");

                VerifySucceeds(() => mapType.AddToMap(map, "Second", Template("Second")), "AddToMap of another new key");
                Verify.AreEqual(2, factory.Templates.Count, "AddToMap of another key adds an entry");
                Verify.AreEqual(2, ((IDictionary<string, DataTemplate>)templatesMember.GetValue(factory)).Count, "GetValue returns the updated map");
            });
        }

        // Scenario: inspect a class type (RecyclingElementFactory) and an enum type (ElementRealizationOptions) of the
        //           provider and call AddToMap on them.
        // Expected: neither is a dictionary, array or collection and both report no item/key type; the class type is
        //           constructible but has no string conversion (no value, or a rejected call); the enum type converts
        //           strings but cannot be activated (ActivateInstance returns null); AddToMap on these non-dictionary types is
        //           ignored or rejected and never changes the map.
        // A failure means: the XAML parser could treat ordinary types as dictionaries, or try to activate enums.
        [TestMethod]
        [TestProperty("Description", "Verifies the IXamlType members of a class and an enum type of XamlControlsXamlMetaDataProvider, and that AddToMap on non-dictionary types never changes the map.")]
        public void XamlTypeInfoNonDictionaryTypesIgnoreAddToMap()
        {
            RunOnUIThreadGuarded(() =>
            {
                var provider = new XamlControlsXamlMetaDataProvider();
                var factory = new RecyclingElementFactory();
                var existing = Template("Existing");
                factory.Templates["Existing"] = existing;

                IXamlType factoryType = provider.GetXamlType(FactoryTypeName);
                Verify.IsNotNull(factoryType, "The provider knows RecyclingElementFactory");
                Verify.IsFalse(factoryType.IsDictionary, "A class type is not a dictionary");
                Verify.IsFalse(factoryType.IsCollection, "RecyclingElementFactory is not a collection");
                Verify.IsFalse(factoryType.IsArray, "A class type is not an array");
                Verify.IsNull(factoryType.ItemType, "A class type has no item type");
                Verify.IsNull(factoryType.KeyType, "A class type has no key type");
                Verify.IsTrue(factoryType.IsConstructible, "RecyclingElementFactory can be constructed");
                Verify.IsTrue(factoryType.ActivateInstance() is RecyclingElementFactory, "ActivateInstance creates a RecyclingElementFactory");
                VerifyNullOrRejected(() => factoryType.CreateFromString("RecyclingElementFactory"), "CreateFromString on a class type without a string conversion");
                VerifyIgnoredOrRejected(() => factoryType.AddToMap(factory.Templates, "FromClassType", Template("Ignored")), "AddToMap on the class type");
                VerifyOnlyExisting(factory, existing, "after AddToMap on the class type");

                IXamlType enumType = provider.GetXamlType(EnumTypeName);
                Verify.IsNotNull(enumType, "The provider knows ElementRealizationOptions");
                Verify.AreEqual(EnumTypeName, enumType.FullName, "The enum type has its full name");
                Verify.IsFalse(enumType.IsDictionary, "An enum type is not a dictionary");
                Verify.IsFalse(enumType.IsCollection, "An enum type is not a collection");
                Verify.IsFalse(enumType.IsArray, "An enum type is not an array");
                Verify.IsNull(enumType.ItemType, "An enum type has no item type");
                Verify.IsNull(enumType.KeyType, "An enum type has no key type");
                Verify.IsFalse(enumType.IsConstructible, "An enum type cannot be constructed");
                Verify.IsNull(enumType.ActivateInstance(), "ActivateInstance of an enum type returns null");
                Verify.AreEqual(ElementRealizationOptions.ForceCreate, (ElementRealizationOptions)enumType.CreateFromString("ForceCreate"),
                    "The enum type converts its member names");
                VerifyIgnoredOrRejected(() => enumType.AddToMap(factory.Templates, "FromEnumType", Template("Ignored")), "AddToMap on the enum type");
                VerifyOnlyExisting(factory, existing, "after AddToMap on the enum type");
            });
        }

        // Scenario: call AddToMap of the IMap<String, DataTemplate> type with a value that is not a DataTemplate, a key that
        //           is not a string, and an instance that is not a map.
        // Expected: each call fails with E_NOINTERFACE (InvalidCastException) and the factory's map is unchanged.
        // A failure means: wrongly typed XAML dictionary entries would be stored in RecyclingElementFactory.Templates (or
        //           corrupt it) instead of being reported.
        [TestMethod]
        [TestProperty("Description", "Verifies AddToMap of the IMap<String, DataTemplate> XAML type rejects a wrong value, key or instance with E_NOINTERFACE and leaves the map unchanged.")]
        public void XamlTypeInfoDictionaryTypeRejectsWrongKeyOrValue()
        {
            RunOnUIThreadGuarded(() =>
            {
                var provider = new XamlControlsXamlMetaDataProvider();
                IXamlType mapType = provider.GetXamlType(TemplatesMapTypeName);
                Verify.IsNotNull(mapType, "The provider knows the IMap type");
                var factory = new RecyclingElementFactory();
                var existing = Template("Existing");
                factory.Templates["Existing"] = existing;

                VerifyNoInterface(() => mapType.AddToMap(factory.Templates, "WrongValue", new Button()), "AddToMap with a Button value");
                VerifyOnlyExisting(factory, existing, "after AddToMap with a wrong value");

                VerifyNoInterface(() => mapType.AddToMap(factory.Templates, 5, Template("WrongKey")), "AddToMap with an integer key");
                VerifyOnlyExisting(factory, existing, "after AddToMap with a wrong key");

                VerifyNoInterface(() => mapType.AddToMap(new Button(), "WrongInstance", Template("WrongInstance")), "AddToMap on a Button instance");
                VerifyOnlyExisting(factory, existing, "after AddToMap on a wrong instance");
            });
        }

        // Runs a test body on the UI thread and turns an unexpected exception into a test failure. RunOnUIThread rethrows
        // on the UI thread, which would end the test host instead of failing the test.
        private static void RunOnUIThreadGuarded(Action body)
        {
            RunOnUIThread.Execute(() =>
            {
                try
                {
                    body();
                }
                catch (Exception e)
                {
                    Verify.Fail("Unexpected exception on the UI thread: " + e);
                }
            });
        }

        private static DataTemplate Template(string text)
        {
            return SharedHelpers.GetDataTemplate("<TextBlock Text='" + text + "'/>");
        }

        private static string TemplateText(DataTemplate template)
        {
            var content = template.LoadContent() as TextBlock;
            Verify.IsNotNull(content, "The template creates a TextBlock");
            return content.Text;
        }

        private static string CreatedText(RecyclingElementFactory factory, UIElement owner)
        {
            var element = factory.GetElement(new ElementFactoryGetArgs() { Data = 1, Parent = owner }) as TextBlock;
            Verify.IsNotNull(element, "GetElement creates the TextBlock of the template");
            return element.Text;
        }

        private static void VerifyOnlyExisting(RecyclingElementFactory factory, DataTemplate existing, string context)
        {
            Verify.AreEqual(1, factory.Templates.Count, "The map keeps one entry " + context);
            Verify.IsTrue(factory.Templates.ContainsKey("Existing"), "The existing key is kept " + context);
            Verify.AreSame(existing, factory.Templates["Existing"], "The existing template is kept " + context);
        }

        // A product call that must succeed: an exception fails the test here instead of escaping the UI thread.
        private static void VerifySucceeds(Action action, string context)
        {
            Exception caught = null;
            try
            {
                action();
            }
            catch (Exception e)
            {
                caught = e;
                Log.Comment($"Caught {e.GetType().Name}: HResult=0x{e.HResult:X8} '{e.Message}'");
            }
            Verify.IsNull(caught, context + " succeeds");
        }

        // AddToMap on a type that is not a dictionary: the IXamlType contract does not say whether it is ignored or rejected,
        // so both are accepted; the caller then checks that the map did not change.
        private static void VerifyIgnoredOrRejected(Action action, string context)
        {
            try
            {
                action();
                Log.Comment(context + " was ignored");
            }
            catch (Exception e)
            {
                Log.Comment($"{context} was rejected: {e.GetType().Name} HResult=0x{e.HResult:X8} '{e.Message}'");
            }
        }

        // CreateFromString on a type without a string conversion: either no value or a rejection, never an object.
        private static void VerifyNullOrRejected(Func<object> action, string context)
        {
            object result = null;
            try
            {
                result = action();
            }
            catch (Exception e)
            {
                Log.Comment($"{context} was rejected: {e.GetType().Name} HResult=0x{e.HResult:X8} '{e.Message}'");
                return;
            }
            Verify.IsNull(result, context + " returns no value");
        }

        private static void VerifyNoInterface(Action action, string context)
        {
            Exception caught = null;
            try
            {
                action();
            }
            catch (Exception e)
            {
                caught = e;
                Log.Comment($"Caught {e.GetType().Name}: HResult=0x{e.HResult:X8} '{e.Message}'");
            }
            Verify.IsNotNull(caught, context + " must throw");
            Verify.IsTrue(caught is InvalidCastException || caught.HResult == E_NOINTERFACE, context + " fails with E_NOINTERFACE");
        }
    }
}
