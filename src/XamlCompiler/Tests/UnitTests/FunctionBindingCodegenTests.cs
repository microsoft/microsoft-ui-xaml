// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using Microsoft.VisualStudio.TestTools.UnitTesting;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text.RegularExpressions;
using Win8Xaml.CompilerProxies;

namespace UnitTests
{
    /// <summary>
    /// Codegen and generated-binding execution tests for x:Bind function bindings,
    /// including null template data and preservation of instance-dependent behavior.
    /// </summary>
    [TestClass]
    public class FunctionBindingCodegenTests
    {
        TestHelper _testHelper;

        [TestInitialize]
        public void TestInitialize()
        {
            _testHelper = new TestHelper();
        }

        private string GenerateBindings(string xaml, CodeGenLanguage language)
        {
            string page = String.Format(
                @"<Page x:Class='LibManagedDll.BindPathParserClass'
                xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                xmlns:dll='using:LibManagedDll'>{0}</Page>",
                xaml);

            var context = new CodeGeneratorProjectContext(new Version(KnownVersions.Latest), "FunctionBindingCodegen");
            DirectUISchemaContext schema = _testHelper.LoadSchema(SchemaMode.ManagedRuntime | SchemaMode.LoadUserDll);
            List<FileNameAndContentPair> pairs = _testHelper.GenerateCodeBehind(
                context, new List<string> { page }, schema, language);

            Assert.AreEqual(1, pairs.Count);
            return pairs[0].Contents;
        }

        private static void AssertGenerated(string code, string pattern)
        {
            // Path steps are named after the path they walk plus a hash of the function arguments,
            // so match the shape of the generated code rather than the exact code names.
            Assert.IsTrue(Regex.IsMatch(code, pattern),
                String.Format("Generated code does not match '{0}':{1}{2}", pattern, Environment.NewLine, code));
        }

        private const string MockWinUIFrameworkSource = @"
namespace WinRT
{
    public static class CastExtensions
    {
        public static T As<T>(object value) { return (T)value; }
    }
}
namespace Microsoft.UI.Xaml
{
    public class RoutedEventArgs { }
    public delegate void RoutedEventHandler(object sender, RoutedEventArgs args);
    public class DependencyProperty { }
    public delegate void DependencyPropertyChangedCallback(DependencyObject sender, DependencyProperty property);
    public class DependencyObject
    {
        private readonly System.Collections.Generic.Dictionary<long, (DependencyProperty Property, DependencyPropertyChangedCallback Callback)> _callbacks =
            new System.Collections.Generic.Dictionary<long, (DependencyProperty, DependencyPropertyChangedCallback)>();
        private long _nextToken;
        public long RegisterPropertyChangedCallback(DependencyProperty property, DependencyPropertyChangedCallback callback)
        {
            _callbacks.Add(++_nextToken, (property, callback));
            return _nextToken;
        }
        public void UnregisterPropertyChangedCallback(DependencyProperty property, long token)
        {
            _callbacks.Remove(token);
        }
        protected void NotifyPropertyChanged(DependencyProperty property)
        {
            foreach (var entry in new System.Collections.Generic.List<(DependencyProperty Property, DependencyPropertyChangedCallback Callback)>(_callbacks.Values))
            {
                if (ReferenceEquals(entry.Property, property))
                {
                    entry.Callback(this, property);
                }
            }
        }
    }
    public class UIElement : DependencyObject { }
    public class FrameworkElement : UIElement
    {
        public static DependencyProperty TagProperty { get; } = new DependencyProperty();
        public static DependencyProperty WidthProperty { get; } = new DependencyProperty();
        private object _tag;
        private double _width = 100.0;
        public int UpdateLayoutCalls { get; private set; }
        public System.Func<string, object> OnFindName;
        public object FindName(string name) { return OnFindName != null ? OnFindName(name) : null; }
        public object Tag
        {
            get { return _tag; }
            set
            {
                if (!object.Equals(_tag, value))
                {
                    _tag = value;
                    NotifyPropertyChanged(TagProperty);
                }
            }
        }
        public double Width
        {
            get { return _width; }
            set
            {
                if (_width != value)
                {
                    _width = value;
                    NotifyPropertyChanged(WidthProperty);
                }
            }
        }
        public void UpdateLayout() { UpdateLayoutCalls++; }
        public event System.Action<FrameworkElement, DataContextChangedEventArgs> DataContextChanged { add { } remove { } }
    }
    public class DataTemplate { }
    public class DataContextChangedEventArgs
    {
        public object NewValue { get; set; }
    }
}
namespace Microsoft.UI.Xaml.Controls
{
    public class Control : Microsoft.UI.Xaml.FrameworkElement
    {
        public bool IsEnabled { get; set; } = true;
    }
    public class TextBlock : Microsoft.UI.Xaml.FrameworkElement
    {
        public string Text { get; set; } = string.Empty;
    }
    public class Border : Microsoft.UI.Xaml.FrameworkElement { }
    public class StackPanel : Microsoft.UI.Xaml.FrameworkElement { }
    public class ContentControl : Control
    {
        public object Content { get; set; }
    }
    public class Button : ContentControl
    {
        public event Microsoft.UI.Xaml.RoutedEventHandler Click;
        public void RaiseClick() { Click?.Invoke(this, new Microsoft.UI.Xaml.RoutedEventArgs()); }
    }
    public class ContainerContentChangingEventArgs
    {
        public object Item { get; set; }
        public int ItemIndex { get; set; }
        public uint Phase { get; set; }
    }
}
namespace Microsoft.UI.Xaml.Markup
{
    public interface IComponentConnector { void Connect(int connectionId, object target); IComponentConnector GetBindingConnector(int connectionId, object target); }
    public interface IDataTemplateComponent { void ProcessBindings(object item, int itemIndex, int phase, out int nextPhase); void Recycle(); }
    public static class XamlBindingHelper
    {
        public static void SuspendRendering(Microsoft.UI.Xaml.FrameworkElement element) { }
        public static void ResumeRendering(Microsoft.UI.Xaml.FrameworkElement element) { }
        public static object ConvertValue(System.Type type, object value)
        {
            if (value == null || type.IsInstanceOfType(value)) { return value; }
            throw new System.InvalidOperationException(""Unexpected binding conversion."");
        }
    }
    public static class XamlMarkupHelper
    {
        public static void UnloadObject(Microsoft.UI.Xaml.DependencyObject element) { }
    }
}";

        private TemplateBindings CreateTemplateBindings(
            string dataType,
            string itemBinding = null,
            string staticBinding = "dll:BindPathParserClass.GetTipOfTheDayStatic()",
            int phase = 0,
            string eventBinding = null,
            bool unusedFieldWarningsAsErrors = false)
        {
            string targetType = eventBinding == null ? "TextBlock" : "Button";
            string textProperty = eventBinding == null ? "Text" : "Content";
            string code = GenerateBindings(
                "<ContentControl><ContentControl.ContentTemplate><DataTemplate " + dataType + ">" +
                "<" + targetType + " " + (phase == 0 ? "" : "x:Phase='" + phase + "' ") +
                (staticBinding == null ? "" : textProperty + "='{x:Bind " + staticBinding + "}' ") +
                (itemBinding == null ? "" : "Tag='{x:Bind " + itemBinding + "}' ") +
                (eventBinding == null ? "" : "Click='{x:Bind " + eventBinding + "}'") +
                "/>" +
                "</DataTemplate></ContentControl.ContentTemplate></ContentControl>",
                CodeGenLanguage.CSharp);

            // Isolate the emitted connector and setters so the tests execute compiler output
            // without having to host the surrounding page or the real dependency-property system.
            var classes = CSharpSyntaxTree.ParseText(code).GetRoot().DescendantNodes()
                .OfType<ClassDeclarationSyntax>().ToList();
            var bindings = classes.Single(type => type.Members.OfType<MethodDeclarationSyntax>()
                .Any(method => method.Identifier.ValueText == "DataContextChangedHandler"));
            var setters = classes.SingleOrDefault(type => type.Identifier.ValueText == "XamlBindingSetters");
            var connections = bindings.Members.OfType<MethodDeclarationSyntax>()
                .Single(method => method.Identifier.ValueText == "Connect")
                .DescendantNodes().OfType<CaseSwitchLabelSyntax>().ToList();
            var connection = connections.Single(label =>
                label.Parent.DescendantNodes().OfType<IdentifierNameSyntax>()
                    .Any(name => name.Identifier.ValueText == targetType));
            int connectionId = (int)((LiteralExpressionSyntax)connection.Value).Token.Value;

            // Execute the emitted binding class, including its setters and function dispatch.
            // Only the framework surface is substituted; no binding methods are rewritten.
            string source = MockWinUIFrameworkSource + @"
namespace LibManagedDll
{
    public class AnotherClassForPathing
    {
        public void SetText(object value) { }
    }
    public struct ValueTypeBindingItem
    {
        public static int ReceiverAccesses;
        public AnotherClassForPathing Receiver
        {
            get
            {
                ReceiverAccesses++;
                return new AnotherClassForPathing();
            }
        }
    }
    public struct EventBindingItem
    {
        public static int Calls;
        public string Value { get; set; }
        public Microsoft.UI.Xaml.RoutedEventHandler ClickHandler { get; set; }
        public void OnClick()
        {
            if (Value == null) { throw new System.InvalidOperationException(""Missing event item.""); }
            Calls++;
        }
        public void OnDelegateClick(object sender, Microsoft.UI.Xaml.RoutedEventArgs args) { OnClick(); }
    }
    public class BindPathParserClass
    {
        public static string StaticText = ""static text"";
        public static string GetTipOfTheDayStatic() { return StaticText; }
        public static string StringPropertyStatic
        {
            get { return StaticText; }
            set { StaticText = value; }
        }
        public static int StaticArgumentCalls;
        public static string FormatTitleStatic(string value)
        {
            StaticArgumentCalls++;
            return ""Title: "" + value;
        }
        public static int StaticBindBackCalls;
        public static int StaticEventCalls;
        public static void OnClickStatic() { StaticEventCalls++; }
        public static void SetTextStatic(object value)
        {
            StaticBindBackCalls++;
            StaticText = (string)value;
        }
        public string FormatTitle(string value) { return ""Title: "" + value; }
        public string StringProperty { get; set; }
" + (setters == null ? "" : setters.ToFullString()) + bindings.WithBaseList(null).ToFullString() + @"
    }
}";
            var references = new[]
            {
                typeof(object).Assembly.Location,
                typeof(Enumerable).Assembly.Location,
                typeof(System.CodeDom.Compiler.GeneratedCodeAttribute).Assembly.Location,
            }.Distinct().Select(path => MetadataReference.CreateFromFile(path));
            var options = new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary);
            if (unusedFieldWarningsAsErrors)
            {
                options = options.WithSpecificDiagnosticOptions(
                    new Dictionary<string, ReportDiagnostic>
                    {
                        { "CS0169", ReportDiagnostic.Error },
                        { "CS0219", ReportDiagnostic.Error },
                        { "CS0414", ReportDiagnostic.Error },
                    });
            }
            var compilation = CSharpCompilation.Create(
                "TemplateBindings_" + Guid.NewGuid().ToString("N"),
                new[] { CSharpSyntaxTree.ParseText(source) },
                references,
                options);
            using (var output = new MemoryStream())
            {
                var result = compilation.Emit(output);
                Assert.IsTrue(result.Success, "Generated template bindings did not compile:" +
                    Environment.NewLine + string.Join(Environment.NewLine,
                        result.Diagnostics.Where(diagnostic => diagnostic.Severity == DiagnosticSeverity.Error)));
                return new TemplateBindings(Assembly.Load(output.ToArray()), bindings.Identifier.ValueText, connectionId, targetType);
            }
        }

        private sealed class TemplateBindings
        {
            private readonly Type _modelType;
            private readonly Type _bindingsType;
            private readonly object _bindings;
            private readonly object _target;
            private readonly Type _eventArgsType;

            public TemplateBindings(Assembly assembly, string bindingsName, int connectionId, string targetType)
            {
                _modelType = assembly.GetType("LibManagedDll.BindPathParserClass", true);
                _bindingsType = _modelType.GetNestedType(bindingsName, BindingFlags.NonPublic);
                _bindings = Activator.CreateInstance(_bindingsType, true);
                _target = Activator.CreateInstance(assembly.GetType("Microsoft.UI.Xaml.Controls." + targetType, true));
                _eventArgsType = assembly.GetType("Microsoft.UI.Xaml.DataContextChangedEventArgs", true);
                // Match GetBindingConnector's setup order before delivering data-context changes.
                _bindingsType.GetMethod("SetDataRoot").Invoke(_bindings, new object[] { null });
                _bindingsType.GetMethod("Connect").Invoke(_bindings, new[] { (object)connectionId, _target });
            }

            public string Text => (string)(_target.GetType().GetProperty("Text") ??
                _target.GetType().GetProperty("Content")).GetValue(_target);
            public object Tag => _target.GetType().GetProperty("Tag").GetValue(_target);
            public string StaticText => (string)_modelType.GetField("StaticText").GetValue(null);
            public int StaticArgumentCalls => (int)_modelType.GetField("StaticArgumentCalls").GetValue(null);
            public int StaticBindBackCalls => (int)_modelType.GetField("StaticBindBackCalls").GetValue(null);
            public int StaticEventCalls => (int)_modelType.GetField("StaticEventCalls").GetValue(null);
            public int ItemEventCalls => (int)_modelType.Assembly.GetType("LibManagedDll.EventBindingItem", true)
                .GetField("Calls").GetValue(null);

            public void SetStaticText(string text)
            {
                _modelType.GetField("StaticText").SetValue(null, text);
            }

            public object CreateItem(string text)
            {
                object item = Activator.CreateInstance(_modelType);
                _modelType.GetProperty("StringProperty").SetValue(item, text);
                return item;
            }

            public string GetItemText(object item)
            {
                return (string)_modelType.GetProperty("StringProperty").GetValue(item);
            }

            public void SetTag(object value)
            {
                _target.GetType().GetProperty("Tag").SetValue(_target, value);
            }

            public object CreateValueItem()
            {
                return Activator.CreateInstance(_modelType.Assembly.GetType("LibManagedDll.ValueTypeBindingItem", true));
            }

            public object CreateEventItem(string value)
            {
                Type type = _modelType.Assembly.GetType("LibManagedDll.EventBindingItem", true);
                object item = Activator.CreateInstance(type);
                type.GetProperty("Value").SetValue(item, value);
                var handlerType = type.GetProperty("ClickHandler").PropertyType;
                var handler = Delegate.CreateDelegate(handlerType, item, type.GetMethod("OnDelegateClick"));
                type.GetProperty("ClickHandler").SetValue(item, handler);
                return item;
            }

            public void RaiseClick()
            {
                _target.GetType().GetMethod("RaiseClick").Invoke(_target, null);
            }

            public int ReceiverAccesses => (int)_modelType.Assembly
                .GetType("LibManagedDll.ValueTypeBindingItem", true).GetField("ReceiverAccesses").GetValue(null);

            public void ResetReceiverAccesses()
            {
                _modelType.Assembly.GetType("LibManagedDll.ValueTypeBindingItem", true)
                    .GetField("ReceiverAccesses").SetValue(null, 0);
            }

            public bool SetDataRoot(object value)
            {
                return (bool)_bindingsType.GetMethod("SetDataRoot").Invoke(_bindings, new[] { value });
            }

            public void ChangeDataContext(object value)
            {
                // The substitute framework has no inheritance engine; deliver its notification explicitly.
                object args = Activator.CreateInstance(_eventArgsType);
                _eventArgsType.GetProperty("NewValue").SetValue(args, value);
                _bindingsType.GetMethod("DataContextChangedHandler").Invoke(_bindings, new[] { _target, args });
            }

            public int ProcessBindings(object item, int phase)
            {
                object[] arguments = { item, 0, phase, -1 };
                _bindingsType.GetMethod("ProcessBindings", new[]
                {
                    typeof(object), typeof(int), typeof(int), typeof(int).MakeByRefType()
                }).Invoke(_bindings, arguments);
                return (int)arguments[3];
            }

            public void Recycle()
            {
                _bindingsType.GetMethod("Recycle").Invoke(_bindings, null);
            }

            public void StopTracking()
            {
                _bindingsType.GetMethod("StopTracking").Invoke(_bindings, null);
            }
        }

        [TestMethod]
        public void FunctionBinding_StaticFunctionInTemplateWithNullData()
        {
            var bindings = CreateTemplateBindings("");
            bindings.ChangeDataContext(null);

            Assert.AreEqual("static text", bindings.Text,
                "A static function binding must run even when the template has no data item.");
        }

        [TestMethod]
        public void FunctionBinding_StaticUntypedTemplateCompilesWithUnusedFieldWarningsAsErrors()
        {
            foreach (int phase in new[] { 0, 1 })
            {
                CreateTemplateBindings("", phase: phase, unusedFieldWarningsAsErrors: true);
            }
        }

        [TestMethod]
        public void FunctionBinding_StaticTemplateWithReadOnlyItemBindingOmitsUnusedHasDataRoot()
        {
            CreateTemplateBindings("x:DataType='x:Int32'", itemBinding: "", unusedFieldWarningsAsErrors: true);
            CreateTemplateBindings("x:DataType='dll:BindPathParserClass'", itemBinding: "StringProperty", unusedFieldWarningsAsErrors: true);
            CreateTemplateBindings("x:DataType='FrameworkElement'", itemBinding: "Width, Mode=OneWay", unusedFieldWarningsAsErrors: true);

            foreach (string xaml in new[]
            {
                "<ContentControl><ContentControl.ContentTemplate><DataTemplate x:DataType='x:Int32'>" +
                "<TextBlock Text='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic()}' Tag='{x:Bind}'/>" +
                "</DataTemplate></ContentControl.ContentTemplate></ContentControl>",
                "<ContentControl><ContentControl.ContentTemplate><DataTemplate x:DataType='dll:LoadableTemplateControl'>" +
                "<TextBlock Text='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic()}' Tag='{x:Bind IsVisible, Mode=OneWay}'/>" +
                "</DataTemplate></ContentControl.ContentTemplate></ContentControl>"
            })
            {
                string cppCode = GenerateBindings(xaml, CodeGenLanguage.CppWinRT);
                Assert.IsFalse(cppCode.Contains("_hasDataRoot"),
                    "A static template with only OneTime or OneWay item bindings must not emit an unused _hasDataRoot field.");
            }
        }

        [TestMethod]
        public void FunctionBinding_SetDataRootExceptionDoesNotCorruptHasDataRoot()
        {
            var bindings = CreateTemplateBindings("x:DataType='dll:EventBindingItem'", eventBinding: "OnClick");
            bindings.ChangeDataContext(null);
            try
            {
                bindings.SetDataRoot("wrong-type-from-parent-DataContext");
                Assert.Fail("Expected SetDataRoot to throw InvalidCastException for an incompatible DataContext.");
            }
            catch (TargetInvocationException ex) when (ex.InnerException is InvalidCastException)
            {
            }

            bindings.RaiseClick();
            Assert.AreEqual(0, bindings.ItemEventCalls,
                "A failed SetDataRoot cast must leave hasDataRoot false so subsequent event invocations do not run on default(T).");

            string cppCode = GenerateBindings(
                "<ContentControl><ContentControl.ContentTemplate><DataTemplate x:DataType='dll:ValueTypeBindingItem'>" +
                "<TextBlock Tag='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic(), Mode=TwoWay, BindBack=Receiver.SetText}'/>" +
                "</DataTemplate></ContentControl.ContentTemplate></ContentControl>",
                CodeGenLanguage.CppWinRT);
            AssertGenerated(cppCode,
                @"this->_hasDataRoot = false;\s*this->ClearDataRoot\(\);\s*if \(!data\)\s*\{\s*return false;\s*\}\s*this->_hasDataRoot = Base::SetDataRoot\(data\);");
        }

        [TestMethod]
        public void FunctionBinding_ClearedStructItemDoesNotInvokeEventMethod()
        {
            AssertClearedStructEvent("OnClick");
        }

        [TestMethod]
        public void FunctionBinding_ClearedStructItemDoesNotInvokeEventDelegate()
        {
            AssertClearedStructEvent("ClickHandler");
        }

        private void AssertClearedStructEvent(string eventBinding)
        {
            var bindings = CreateTemplateBindings("x:DataType='dll:EventBindingItem'", eventBinding: eventBinding);
            bindings.ChangeDataContext(bindings.CreateEventItem("first"));
            bindings.RaiseClick();
            Assert.AreEqual(1, bindings.ItemEventCalls);
            bindings.ChangeDataContext(null);
            bindings.RaiseClick();
            Assert.AreEqual(1, bindings.ItemEventCalls);
            bindings.ChangeDataContext(bindings.CreateEventItem("replacement"));
            bindings.RaiseClick();
            Assert.AreEqual(2, bindings.ItemEventCalls);
        }

        [TestMethod]
        public void FunctionBinding_IndependentStaticEventRemainsActiveWithoutItem()
        {
            var bindings = CreateTemplateBindings("x:DataType='dll:EventBindingItem'",
                eventBinding: "dll:BindPathParserClass.OnClickStatic");
            bindings.ChangeDataContext(bindings.CreateEventItem("first"));
            bindings.RaiseClick();
            bindings.ChangeDataContext(null);
            bindings.RaiseClick();
            Assert.AreEqual(2, bindings.StaticEventCalls);
        }

        [TestMethod]
        public void FunctionBinding_ItemEventWithoutStaticBindingKeepsLegacyLifetime()
        {
            var bindings = CreateTemplateBindings("x:DataType='dll:EventBindingItem'",
                staticBinding: null, eventBinding: "OnClick");
            bindings.ChangeDataContext(bindings.CreateEventItem("first"));
            bindings.RaiseClick();
            bindings.ChangeDataContext(null);
            bindings.RaiseClick();
            Assert.AreEqual(2, bindings.ItemEventCalls,
                "Ordinary templates must retain their existing event lifetime.");
        }

        [TestMethod]
        public void FunctionBinding_NamedEventDoesNotRequireTemplateItem()
        {
            string code = GenerateBindings(
                "<ContentControl><ContentControl.ContentTemplate><DataTemplate x:DataType='dll:EventBindingItem'>" +
                "<StackPanel><dll:NamedElementForPathing x:Name='source'/>" +
                "<Button Content='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic()}' Click='{x:Bind source.OnClick}'/>" +
                "</StackPanel></DataTemplate></ContentControl.ContentTemplate></ContentControl>",
                CodeGenLanguage.CSharp);
            var handler = Regex.Match(code, @"private void obj\d+ClickHandler\([^)]*\)\s*\{(?<body>[\s\S]*?)\r?\n            \}");
            Assert.IsTrue(handler.Success, "The named-element event callback was not generated.");
            Assert.IsFalse(handler.Groups["body"].Value.Contains("hasDataRoot"),
                "A named source's event must remain independent of the template item.");
        }

        [TestMethod]
        public void FunctionBinding_StaticUntypedTemplateIgnoresUnrelatedDataRoots()
        {
            var bindings = CreateTemplateBindings("");
            int update = 0;
            // Change the static result too: retaining old text must not hide a skipped update
            // when the unused item enters or leaves an untyped template.
            foreach (object item in new object[] { "content", null, new object(), null })
            {
                string expected = "independent update " + update++;
                bindings.SetStaticText(expected);
                bindings.ChangeDataContext(item);
                Assert.AreEqual(expected, bindings.Text);
            }
        }

        [TestMethod]
        public void FunctionBinding_StaticUntypedComponentIgnoresUnrelatedItems()
        {
            foreach (object item in new object[] { "content", null, new object() })
            {
                var bindings = CreateTemplateBindings("", phase: 1);
                // Component entry points must omit the same unused conversion without
                // bypassing phase scheduling or evaluating the phase-one binding early.
                Assert.AreEqual(1, bindings.ProcessBindings(item, 0));
                Assert.AreEqual("", bindings.Text);
                Assert.AreEqual(-1, bindings.ProcessBindings(item, 1));
                Assert.AreEqual("static text", bindings.Text);
            }
        }

        [TestMethod]
        public void FunctionBinding_StaticTemplatesKeepRequiredItemConversions()
        {
            foreach (CodeGenLanguage language in new[] { CodeGenLanguage.CSharp, CodeGenLanguage.CppWinRT })
            {
                foreach (string template in new[]
                {
                    // An explicit DataTemplate item type is not the synthetic untyped fallback.
                    "<DataTemplate x:DataType='DataTemplate'><TextBlock Text='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic()}'/></DataTemplate>",
                    "<DataTemplate><TextBlock Text='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic()}' Tag='{x:Bind}'/></DataTemplate>",
                    "<DataTemplate><TextBlock Text='{x:Bind dll:BindPathParserClass.FormatObjectStatic(DispatcherQueue)}'/></DataTemplate>",
                    "<DataTemplate x:DataType='dll:ValueTypeBindingItem'><TextBlock Tag='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic(), Mode=TwoWay, BindBack=Receiver.SetText}'/></DataTemplate>"
                })
                {
                    string code = GenerateBindings("<ContentControl><ContentControl.ContentTemplate>" +
                        template + "</ContentControl.ContentTemplate></ContentControl>", language);
                    // Checking the component method catches accidentally applying the no-item
                    // specialization to a typed root, item argument, or reverse-only receiver.
                    AssertGenerated(code, language == CodeGenLanguage.CSharp
                        ? @"this\.Update_\((?:\([^)]+\)item|(?:global::)?WinRT\.CastExtensions\.As<[^>]+>\(item\)), 1 << phase\);"
                        : @"Update_\(::winrt::unbox_value<[^>]+>\(item\)\s*, 1 << phase\);");
                }
            }
        }

        [TestMethod]
        public void FunctionBinding_OrdinaryTemplatePreservesItemBinding()
        {
            var bindings = CreateTemplateBindings(
                "x:DataType='dll:BindPathParserClass'", "StringProperty, Mode=TwoWay", staticBinding: null);
            object first = bindings.CreateItem("first");
            object second = bindings.CreateItem("second");
            bindings.ChangeDataContext(first);
            Assert.AreEqual("first", bindings.Tag);
            bindings.ChangeDataContext(second);
            Assert.AreEqual("second", bindings.Tag);
            bindings.SetTag("edited");
            Assert.AreEqual("edited", bindings.GetItemText(second));
            Assert.AreEqual("first", bindings.GetItemText(first));
        }

        [TestMethod]
        public void FunctionBinding_StaticFunctionInTypedTemplateWithNullData()
        {
            var bindings = CreateTemplateBindings("x:DataType='x:String'");
            bindings.ChangeDataContext(null);

            Assert.AreEqual("static text", bindings.Text,
                "Declaring x:DataType must not make a static binding depend on a data item.");
        }

        [TestMethod]
        public void FunctionBinding_StaticFunctionInTemplatePreservesInstanceNullSafety()
        {
            var bindings = CreateTemplateBindings("x:DataType='dll:BindPathParserClass'", "StringProperty");
            bindings.ChangeDataContext(null);
            Assert.AreEqual("static text", bindings.Text);
            Assert.IsNull(bindings.Tag);

            bindings.ChangeDataContext(bindings.CreateItem("item text"));
            Assert.AreEqual("item text", bindings.Tag);

            bindings.SetStaticText("after null");
            bindings.ChangeDataContext(null);
            Assert.AreEqual("after null", bindings.Text);
            Assert.AreEqual("item text", bindings.Tag,
                "A missing data item must not evaluate an instance-dependent path.");
        }

        [TestMethod]
        public void FunctionBinding_StaticFunctionInTemplatePreservesValueTypeNullSafety()
        {
            var bindings = CreateTemplateBindings("x:DataType='x:Int32'", "");
            bindings.ChangeDataContext(null);
            Assert.AreEqual("static text", bindings.Text);
            Assert.IsNull(bindings.Tag, "A missing value-type item is not its default value.");

            bindings.ChangeDataContext(7);
            Assert.AreEqual(7, bindings.Tag);

            bindings.SetStaticText("after null");
            bindings.ChangeDataContext(null);
            Assert.AreEqual("after null", bindings.Text);
            Assert.AreEqual(7, bindings.Tag,
                "A missing value-type item must not replace the last value with zero.");
        }

        [TestMethod]
        public void FunctionBinding_StaticFunctionInTemplateDoesNotReuseMissingItem()
        {
            var bindings = CreateTemplateBindings(
                "x:DataType='dll:BindPathParserClass'",
                "dll:BindPathParserClass.FormatTitleStatic(StringProperty)");
            bindings.ChangeDataContext(null);
            Assert.AreEqual("static text", bindings.Text);
            Assert.AreEqual(0, bindings.StaticArgumentCalls);

            bindings.ChangeDataContext(bindings.CreateItem("item text"));
            Assert.AreEqual("Title: item text", bindings.Tag);
            int callsWithItem = bindings.StaticArgumentCalls;
            Assert.IsTrue(callsWithItem > 0);

            bindings.SetStaticText("after null");
            bindings.ChangeDataContext(null);
            Assert.AreEqual("after null", bindings.Text);
            Assert.AreEqual(callsWithItem, bindings.StaticArgumentCalls,
                "A static function with an item-dependent argument must not reuse the previous item.");
        }

        [TestMethod]
        public void FunctionBinding_StaticPropertyInTemplateWithNullData()
        {
            var bindings = CreateTemplateBindings(
                "x:DataType='x:String'",
                staticBinding: "dll:BindPathParserClass.StringPropertyStatic");
            bindings.ChangeDataContext(null);

            Assert.AreEqual("static text", bindings.Text);
        }

        [TestMethod]
        public void FunctionBinding_StaticTemplateDoesNotWriteToRemovedItem()
        {
            var bindings = CreateTemplateBindings(
                "x:DataType='dll:BindPathParserClass'", "StringProperty, Mode=TwoWay");
            object item = bindings.CreateItem("item text");
            bindings.ChangeDataContext(item);
            bindings.ChangeDataContext(null);
            bindings.SetTag("edited without an item");

            Assert.AreEqual("item text", bindings.GetItemText(item),
                "Editing a target after the item is removed must not write to the previous item.");

            var independent = CreateTemplateBindings(
                "x:DataType='dll:BindPathParserClass'",
                "dll:BindPathParserClass.StringPropertyStatic, Mode=TwoWay");
            independent.ChangeDataContext(null);
            independent.SetTag("edited static property");
            Assert.AreEqual("edited static property", independent.StaticText,
                "Independent static TwoWay bindings must remain active without an item.");
        }

        [TestMethod]
        public void FunctionBinding_StaticBindBackDoesNotInitializeTemplateWithoutItem()
        {
            // A static reverse handler does not make the instance-based forward path independent.
            var bindings = CreateTemplateBindings(
                "x:DataType='dll:BindPathParserClass'",
                "FormatTitle(StringProperty), Mode=TwoWay, BindBack=dll:BindPathParserClass.SetTextStatic",
                staticBinding: null);
            bindings.ChangeDataContext(null);
            bindings.SetTag("edited without an item");
            Assert.AreEqual(0, bindings.StaticBindBackCalls,
                "A BindBack-only static root must not initialize a template that has never received an item.");

            bindings.ChangeDataContext(bindings.CreateItem("item text"));
            Assert.AreEqual("Title: item text", bindings.Tag);
            bindings.SetTag("edited with an item");
            Assert.AreEqual(1, bindings.StaticBindBackCalls);
            Assert.AreEqual("edited with an item", bindings.StaticText,
                "The static BindBack must still run after the instance-dependent binding is initialized.");
        }

        [TestMethod]
        public void FunctionBinding_StaticInitializationDoesNotEnableItemDependentBindBack()
        {
            var bindings = CreateTemplateBindings(
                "x:DataType='dll:BindPathParserClass'",
                "FormatTitle(StringProperty), Mode=TwoWay, BindBack=dll:BindPathParserClass.SetTextStatic");
            bindings.ChangeDataContext(null);
            bindings.SetTag("edited without an item");
            Assert.AreEqual(0, bindings.StaticBindBackCalls,
                "Initializing an unrelated static binding must not enable an item-dependent binding's BindBack.");
            Assert.AreEqual("static text", bindings.StaticText);
        }

        [TestMethod]
        public void FunctionBinding_StaticArgumentInitializationDoesNotEnableBindBack()
        {
            var bindings = CreateTemplateBindings(
                "x:DataType='dll:BindPathParserClass'",
                "dll:BindPathParserClass.FormatTitleStatic(StringProperty), Mode=TwoWay, BindBack=dll:BindPathParserClass.SetTextStatic");
            bindings.ChangeDataContext(null);
            bindings.SetTag("edited without an item");
            Assert.AreEqual(0, bindings.StaticBindBackCalls,
                "A static receiver does not make item-dependent function arguments independent.");
            Assert.AreEqual(0, bindings.StaticArgumentCalls);
        }

        [TestMethod]
        public void FunctionBinding_StaticInitializationDoesNotWriteBackFirstItem()
        {
            var bindings = CreateTemplateBindings(
                "x:DataType='dll:BindPathParserClass'",
                "FormatTitle(StringProperty), Mode=TwoWay, BindBack=dll:BindPathParserClass.SetTextStatic");
            bindings.ChangeDataContext(null);
            bindings.ChangeDataContext(bindings.CreateItem("first item"));
            Assert.AreEqual("Title: first item", bindings.Tag);
            Assert.AreEqual(0, bindings.StaticBindBackCalls,
                "The first item-to-target update must not acquire a reverse write from earlier static initialization.");
            bindings.SetTag("legitimate edit");
            Assert.AreEqual(1, bindings.StaticBindBackCalls);
            Assert.AreEqual("legitimate edit", bindings.StaticText);
        }

        [TestMethod]
        public void FunctionBinding_StaticInitializationPreservesIndependentStaticTwoWayBinding()
        {
            var independent = CreateTemplateBindings(
                "x:DataType='dll:BindPathParserClass'",
                "dll:BindPathParserClass.GetTipOfTheDayStatic(), Mode=TwoWay, BindBack=dll:BindPathParserClass.SetTextStatic");
            independent.ChangeDataContext(null);
            independent.SetTag("static edit");
            Assert.AreEqual(1, independent.StaticBindBackCalls);
            Assert.AreEqual("static edit", independent.StaticText);
        }

        [TestMethod]
        public void FunctionBinding_StaticInitializationPreservesItemBindBackLifecycle()
        {
            // Run the identical lifecycle both without and with an unrelated static binding to verify
            // that itemBindingsInitialized matches legacy initialized semantics across first-item
            // binding, edits, null removal (with a static BindBack receiver), item replacement,
            // Recycle()/ProcessBindings(), and StopTracking() reset.
            foreach (string staticBinding in new[] { null, "dll:BindPathParserClass.GetTipOfTheDayStatic()" })
            {
                var bindings = CreateTemplateBindings(
                    "x:DataType='dll:BindPathParserClass'",
                    "FormatTitle(StringProperty), Mode=TwoWay, BindBack=dll:BindPathParserClass.SetTextStatic",
                    staticBinding);
                bindings.ChangeDataContext(null);
                bindings.ChangeDataContext(bindings.CreateItem("first"));
                Assert.AreEqual(0, bindings.StaticBindBackCalls);
                bindings.SetTag("first edit");
                Assert.AreEqual(1, bindings.StaticBindBackCalls);

                bindings.ChangeDataContext(null);
                bindings.SetTag("edit after removal");
                Assert.AreEqual(2, bindings.StaticBindBackCalls,
                    "An initialized binding with an independent BindBack receiver keeps its existing lifetime.");
                bindings.ChangeDataContext(bindings.CreateItem("replacement"));
                Assert.AreEqual("Title: replacement", bindings.Tag);
                Assert.AreEqual(3, bindings.StaticBindBackCalls,
                    "Replacing an item must preserve the established forward/reverse ordering.");

                bindings.Recycle();
                Assert.AreEqual(-1, bindings.ProcessBindings(bindings.CreateItem("recycled"), 0));
                Assert.AreEqual("Title: recycled", bindings.Tag);
                Assert.AreEqual(4, bindings.StaticBindBackCalls);
                bindings.SetTag("recycled edit");
                Assert.AreEqual(5, bindings.StaticBindBackCalls);

                bindings.StopTracking();
                bindings.ChangeDataContext(null);
                bindings.SetTag("edit before reinitialization");
                Assert.AreEqual(5, bindings.StaticBindBackCalls);
                bindings.ChangeDataContext(bindings.CreateItem("reinitialized"));
                Assert.AreEqual(5, bindings.StaticBindBackCalls);
                bindings.SetTag("reinitialized edit");
                Assert.AreEqual(6, bindings.StaticBindBackCalls);
            }
        }

        [TestMethod]
        public void FunctionBinding_StaticForwardTwoWayDoesNotWriteBackToFirstItem()
        {
            var bindings = CreateTemplateBindings(
                "x:DataType='dll:ValueTypeBindingItem'",
                "dll:BindPathParserClass.GetTipOfTheDayStatic(), Mode=TwoWay, BindBack=Receiver.SetText");
            bindings.ChangeDataContext(null);
            bindings.SetStaticText("changed before first item");
            bindings.ResetReceiverAccesses();
            bindings.ChangeDataContext(bindings.CreateValueItem());
            Assert.AreEqual(0, bindings.ReceiverAccesses,
                "A static-forward TwoWay binding with an item-dependent BindBack must not write back during first-item initialization.");
            bindings.SetTag("legitimate edit");
            Assert.IsTrue(bindings.ReceiverAccesses > 0,
                "Subsequent user edits must still invoke the item-dependent BindBack.");

            var editedWhileNull = CreateTemplateBindings(
                "x:DataType='dll:ValueTypeBindingItem'",
                "dll:BindPathParserClass.GetTipOfTheDayStatic(), Mode=TwoWay, BindBack=Receiver.SetText");
            editedWhileNull.ChangeDataContext(null);
            editedWhileNull.SetTag("edited while null");
            editedWhileNull.ResetReceiverAccesses();
            editedWhileNull.ChangeDataContext(editedWhileNull.CreateValueItem());
            Assert.AreEqual(0, editedWhileNull.ReceiverAccesses,
                "Restoring the target during first-item binding must not trigger an item-dependent BindBack.");

            string cppCode = GenerateBindings(
                "<ContentControl><ContentControl.ContentTemplate><DataTemplate x:DataType='dll:ValueTypeBindingItem'>" +
                "<TextBlock Tag='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic(), Mode=TwoWay, BindBack=Receiver.SetText}'/>" +
                "</DataTemplate></ContentControl.ContentTemplate></ContentControl>",
                CodeGenLanguage.CppWinRT);
            AssertGenerated(cppCode, @"if \(this->_itemBindingsInitialized && this->_hasDataRoot\)");
        }

        [TestMethod]
        public void FunctionBinding_NamedTemplateRootResolvesWeakReference_CSharp()
        {
            var scenarios = new[]
            {
                (
                    Kind: "StaticOneWay",
                    Xaml: "<DataTemplate x:DataType='x:String'><StackPanel x:Name='templateRoot'>" +
                        "<TextBlock Text='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic()}' Tag='{x:Bind templateRoot.Width, Mode=OneWay}'/>" +
                        "</StackPanel></DataTemplate>"
                ),
                (
                    Kind: "UntypedStaticOneWay",
                    Xaml: "<DataTemplate><StackPanel x:Name='templateRoot'>" +
                        "<TextBlock Text='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic()}' Tag='{x:Bind templateRoot.Width, Mode=OneWay}'/>" +
                        "</StackPanel></DataTemplate>"
                ),
                (
                    Kind: "NonStaticOneWay",
                    Xaml: "<DataTemplate x:DataType='x:String'><StackPanel x:Name='templateRoot'>" +
                        "<TextBlock Tag='{x:Bind templateRoot.Width, Mode=OneWay}'/>" +
                        "</StackPanel></DataTemplate>"
                ),
                (
                    Kind: "FunctionArg",
                    Xaml: "<DataTemplate x:DataType='x:String'><StackPanel x:Name='templateRoot'>" +
                        "<TextBlock Text='{x:Bind dll:BindPathParserClass.FormatObjectStatic(templateRoot.Width)}'/>" +
                        "</StackPanel></DataTemplate>"
                ),
                (
                    Kind: "StaticTwoWay",
                    Xaml: "<DataTemplate x:DataType='x:String'><StackPanel x:Name='templateRoot'>" +
                        "<TextBlock Text='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic()}' Tag='{x:Bind templateRoot.Width, Mode=TwoWay}'/>" +
                        "</StackPanel></DataTemplate>"
                ),
                (
                    Kind: "StaticEvent",
                    Xaml: "<DataTemplate x:DataType='x:String'><Button x:Name='templateRoot' " +
                        "Content='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic()}' Click='{x:Bind templateRoot.UpdateLayout}'/>" +
                        "</DataTemplate>"
                ),
            };
            foreach (var scenario in scenarios)
            {
                string code = GenerateBindings(
                    "<ContentControl><ContentControl.ContentTemplate>" + scenario.Xaml +
                    "</ContentControl.ContentTemplate></ContentControl>",
                    CodeGenLanguage.CSharp);
                if (scenario.Xaml.Contains("Mode=OneWay") || scenario.Xaml.Contains("Mode=TwoWay"))
                {
                    AssertGenerated(code, @"private global::System\.WeakReference cache_templateRoot = null;");
                }
                CompileAndExecuteGeneratedTemplateCSharp(code, scenario.Kind);
            }
        }

        private static void CompileAndExecuteGeneratedTemplateCSharp(string code, string scenarioKind)
        {
            var classes = CSharpSyntaxTree.ParseText(code).GetRoot().DescendantNodes()
                .OfType<ClassDeclarationSyntax>().ToList();
            var bindings = classes.Single(type => type.Members.OfType<MethodDeclarationSyntax>()
                .Any(method => method.Identifier.ValueText == "DataContextChangedHandler"));
            var setters = classes.SingleOrDefault(type => type.Identifier.ValueText == "XamlBindingSetters");
            string source = MockWinUIFrameworkSource + @"
namespace LibManagedDll
{
    public class BindPathParserClass
    {
        public static string GetTipOfTheDayStatic() { return ""static""; }
        public static string FormatObjectStatic(object value) { return ""Value: "" + value; }
" + (setters == null ? "" : setters.ToFullString()) + bindings.WithBaseList(null).ToFullString() + @"
    }
    public static class NamedRootHarness
    {
        [System.Runtime.CompilerServices.MethodImpl(System.Runtime.CompilerServices.MethodImplOptions.NoInlining)]
        private static System.WeakReference ConnectAndRun(object bindingsObj, string kind, int rootId, int childId)
        {
            var bindingsType = bindingsObj.GetType();
            var connect = bindingsType.GetMethod(""Connect"");
            var onDataContext = bindingsType.GetMethod(""DataContextChangedHandler"");
            if (kind == ""StaticEvent"")
            {
                var button = new Microsoft.UI.Xaml.Controls.Button();
                connect.Invoke(bindingsObj, new object[] { rootId, button });
                onDataContext.Invoke(bindingsObj, new object[] { button, new Microsoft.UI.Xaml.DataContextChangedEventArgs { NewValue = null } });
                if (!Equals(button.Content, ""static"")) throw new System.InvalidOperationException(""Static Button.Content did not update."");
                button.RaiseClick();
                if (button.UpdateLayoutCalls != 1) throw new System.InvalidOperationException(""Named root Click binding did not invoke UpdateLayout."");
                return new System.WeakReference(button);
            }

            var root = new Microsoft.UI.Xaml.Controls.StackPanel();
            var textBlock = new Microsoft.UI.Xaml.Controls.TextBlock();
            connect.Invoke(bindingsObj, new object[] { rootId, root });
            connect.Invoke(bindingsObj, new object[] { childId, textBlock });

            if (kind == ""StaticOneWay"" || kind == ""UntypedStaticOneWay"")
            {
                onDataContext.Invoke(bindingsObj, new object[] { root, new Microsoft.UI.Xaml.DataContextChangedEventArgs { NewValue = null } });
                if (textBlock.Text != ""static"" || !Equals(textBlock.Tag, 100.0)) throw new System.InvalidOperationException(kind + "" initial null update failed."");
                root.Width = 250.0;
                if (!Equals(textBlock.Tag, 250.0)) throw new System.InvalidOperationException(kind + "" live Width update failed."");
            }
            else if (kind == ""NonStaticOneWay"")
            {
                onDataContext.Invoke(bindingsObj, new object[] { root, new Microsoft.UI.Xaml.DataContextChangedEventArgs { NewValue = null } });
                if (textBlock.Tag != null) throw new System.InvalidOperationException(""NonStaticOneWay initialized unexpectedly on null."");
                onDataContext.Invoke(bindingsObj, new object[] { root, new Microsoft.UI.Xaml.DataContextChangedEventArgs { NewValue = ""item"" } });
                if (!Equals(textBlock.Tag, 100.0)) throw new System.InvalidOperationException(""NonStaticOneWay item update failed."");
                root.Width = 175.0;
                if (!Equals(textBlock.Tag, 175.0)) throw new System.InvalidOperationException(""NonStaticOneWay live Width update failed."");
            }
            else if (kind == ""FunctionArg"")
            {
                onDataContext.Invoke(bindingsObj, new object[] { root, new Microsoft.UI.Xaml.DataContextChangedEventArgs { NewValue = ""item"" } });
                if (textBlock.Text != ""Value: 100"") throw new System.InvalidOperationException(""FunctionArg update failed: "" + textBlock.Text);
            }
            else if (kind == ""StaticTwoWay"")
            {
                onDataContext.Invoke(bindingsObj, new object[] { root, new Microsoft.UI.Xaml.DataContextChangedEventArgs { NewValue = null } });
                if (textBlock.Text != ""static"" || !Equals(textBlock.Tag, 100.0)) throw new System.InvalidOperationException(""StaticTwoWay initial null update failed."");
                textBlock.Tag = 320.0;
                if (root.Width != 320.0) throw new System.InvalidOperationException(""StaticTwoWay write-back to named root failed: "" + root.Width);
            }
            return new System.WeakReference(root);
        }

        public static void Execute(string kind, int rootId, int childId)
        {
            var bindingsType = typeof(BindPathParserClass).GetNestedTypes(System.Reflection.BindingFlags.Public | System.Reflection.BindingFlags.NonPublic)[0];
            foreach (var nested in typeof(BindPathParserClass).GetNestedTypes(System.Reflection.BindingFlags.Public | System.Reflection.BindingFlags.NonPublic))
            {
                if (nested.GetMethod(""DataContextChangedHandler"") != null)
                {
                    bindingsType = nested;
                    break;
                }
            }
            var bindingsObj = System.Activator.CreateInstance(bindingsType);
            // ConnectAndRun is NoInlining so its strong visual-root local leaves scope before GC.Collect().
            // Keep bindingsObj alive across GC to prove the generated bindings class holds only weak references to the root.
            var weakRoot = ConnectAndRun(bindingsObj, kind, rootId, childId);
            for (int i = 0; i < 3 && weakRoot.IsAlive; i++)
            {
                System.GC.Collect();
                System.GC.WaitForPendingFinalizers();
                System.GC.Collect();
            }
            System.GC.KeepAlive(bindingsObj);
            if (weakRoot.IsAlive)
            {
                throw new System.InvalidOperationException(""Generated bindings retained a strong reference to the named template root for "" + kind);
            }
        }
    }
}";
            var references = new[]
            {
                typeof(object).Assembly.Location,
                typeof(System.ComponentModel.INotifyPropertyChanged).Assembly.Location,
                typeof(Enumerable).Assembly.Location,
                typeof(System.CodeDom.Compiler.GeneratedCodeAttribute).Assembly.Location,
            }.Distinct().Select(path => MetadataReference.CreateFromFile(path));
            var compilation = CSharpCompilation.Create(
                "NamedRootBindings_" + Guid.NewGuid().ToString("N"),
                new[] { CSharpSyntaxTree.ParseText(source) },
                references,
                new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary));
            using (var output = new MemoryStream())
            {
                var result = compilation.Emit(output);
                Assert.IsTrue(result.Success, "Generated named-root C# bindings failed to compile:" +
                    Environment.NewLine + string.Join(Environment.NewLine,
                        result.Diagnostics.Where(d => d.Severity == DiagnosticSeverity.Error)));
                var cases = Regex.Matches(code, @"case (?<id>\d+):(?<body>[\s\S]*?)break;").Cast<Match>().ToList();
                int rootId = int.Parse(cases.First(m => m.Groups["body"].Value.Contains("StackPanel") || m.Groups["body"].Value.Contains("Button")).Groups["id"].Value);
                var childMatch = cases.FirstOrDefault(m => m.Groups["body"].Value.Contains("TextBlock"));
                int childId = childMatch != null ? int.Parse(childMatch.Groups["id"].Value) : -1;
                var assembly = Assembly.Load(output.ToArray());
                var harness = assembly.GetType("LibManagedDll.NamedRootHarness");
                harness.GetMethod("Execute").Invoke(null, new object[] { scenarioKind, rootId, childId });
            }
        }

        [TestMethod]
        public void FunctionBinding_NamedTemplateRootResolvesWeakReferenceAcrossBindingKinds_CppWinRT()
        {
            string funcCode = GenerateBindings(
                "<ContentControl><ContentControl.ContentTemplate><DataTemplate x:DataType='x:String'>" +
                "<StackPanel x:Name='templateRoot'>" +
                "<TextBlock Text='{x:Bind dll:BindPathParserClass.FormatObjectStatic(templateRoot.Width)}'/>" +
                "</StackPanel></DataTemplate></ContentControl.ContentTemplate></ContentControl>",
                CodeGenLanguage.CppWinRT);
            var funcRoot = Regex.Match(funcCode, @"::winrt::weak_ref<[^>]*StackPanel>\s+(?<field>obj\d+);");
            Assert.IsTrue(funcRoot.Success);
            string funcField = funcRoot.Groups["field"].Value;
            AssertGenerated(funcCode, @"val = this->" + funcField + @"\.get\(\);");
            Assert.IsFalse(Regex.IsMatch(funcCode, @"\bval = " + funcField + @";"),
                "TryGet for a named template root must dereference weak_ref.");

            string twoWayCode = GenerateBindings(
                "<ContentControl><ContentControl.ContentTemplate><DataTemplate x:DataType='x:String'>" +
                "<StackPanel x:Name='templateRoot'>" +
                "<TextBlock Text='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic()}' Tag='{x:Bind templateRoot.Width, Mode=TwoWay}'/>" +
                "</StackPanel></DataTemplate></ContentControl.ContentTemplate></ContentControl>",
                CodeGenLanguage.CppWinRT);
            var twoWayRoot = Regex.Match(twoWayCode, @"::winrt::weak_ref<[^>]*StackPanel>\s+(?<field>obj\d+);");
            Assert.IsTrue(twoWayRoot.Success);
            string twoWayField = twoWayRoot.Groups["field"].Value;
            AssertGenerated(twoWayCode, @"if \(auto weakRoot = this->" + twoWayField + @"\.get\(\)\)");
            AssertGenerated(twoWayCode, @"weakRoot\.Width\(");

            string eventCode = GenerateBindings(
                "<ContentControl><ContentControl.ContentTemplate><DataTemplate x:DataType='x:String'>" +
                "<Button x:Name='templateRoot' Content='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic()}' Click='{x:Bind templateRoot.UpdateLayout}'/>" +
                "</DataTemplate></ContentControl.ContentTemplate></ContentControl>",
                CodeGenLanguage.CppWinRT);
            var eventRoot = Regex.Match(eventCode, @"::winrt::weak_ref<[^>]*Button>\s+(?<field>obj\d+);");
            Assert.IsTrue(eventRoot.Success);
            string eventField = eventRoot.Groups["field"].Value;
            AssertGenerated(eventCode, @"if \(auto weakRoot = this->" + eventField + @"\.get\(\)\)");
            AssertGenerated(eventCode, @"weakRoot\.UpdateLayout\(\);");
        }

        [TestMethod]
        public void FunctionBinding_StaticTemplateDoesNotEvaluateBindBackOnlyReceiverWithoutItem()
        {
            var bindings = CreateTemplateBindings(
                "x:DataType='dll:ValueTypeBindingItem'",
                "dll:BindPathParserClass.GetTipOfTheDayStatic(), Mode=TwoWay, BindBack=Receiver.SetText");
            bindings.ChangeDataContext(bindings.CreateValueItem());
            bindings.ChangeDataContext(null);
            bindings.ResetReceiverAccesses();
            bindings.SetTag("edited without an item");

            Assert.AreEqual(0, bindings.ReceiverAccesses,
                "A BindBack-only receiver must not be evaluated on a missing value-type item.");
        }

        [TestMethod]
        public void FunctionBinding_StaticTemplateRestoresDeferredNamedSource_CppWinRT()
        {
            string code = GenerateDeferredNamedSourceTemplateBindingsCppWinRT();

            AssertGenerated(code,
                @"void SubscribeForDataContextChanged\([^\)]*\)\s+override[\s\S]*?strongThis->UpdateStaticBindings\(strongThis->NOT_PHASED\);");
            var updater = Regex.Match(code,
                @"void UpdateStaticBindings\(int32_t phase\)\s*\{(?<body>[\s\S]*?)\r?\n        \}");
            Assert.IsTrue(updater.Success, "The null-data static updater was not generated.");
            AssertGenerated(updater.Groups["body"].Value, @"\bUpdate_source\(");
            Assert.IsFalse(code.Contains("_hasDataRoot"),
                "A static template without item reverse/TryGetValue/initialization guards must not emit an unused _hasDataRoot field.");
        }

        [TestMethod]
        public void FunctionBinding_StaticTemplateResolvesNamedRoot_CppWinRT()
        {
            AssertStaticTemplateNamedRootReferenceCppWinRT("x:DataType='x:String'");
        }

        [TestMethod]
        public void FunctionBinding_StaticUntypedTemplateResolvesNamedRoot_CppWinRT()
        {
            AssertStaticTemplateNamedRootReferenceCppWinRT("");
        }

        private void AssertStaticTemplateNamedRootReferenceCppWinRT(string dataType)
        {
            string code = GenerateBindings(
                "<ContentControl><ContentControl.ContentTemplate><DataTemplate " + dataType + ">" +
                "<StackPanel x:Name='templateRoot' Width='100'>" +
                "<TextBlock Text='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic()}'/>" +
                "<TextBlock Tag='{x:Bind templateRoot.Width, Mode=OneWay}'/>" +
                "</StackPanel></DataTemplate></ContentControl.ContentTemplate></ContentControl>",
                CodeGenLanguage.CppWinRT);

            var rootField = Regex.Match(code, @"::winrt::weak_ref<[^>]*StackPanel>\s+(?<field>obj\d+);");
            Assert.IsTrue(rootField.Success, "The template visual root must retain weak storage.");
            string fieldName = rootField.Groups["field"].Value;
            AssertGenerated(code, @"\bUpdate_templateRoot\(this->" + fieldName + @"\.get\(\), phase\);");
            Assert.IsFalse(Regex.IsMatch(code, @"\bUpdate_templateRoot\(" + fieldName + @"\s*,"),
                "A named-root updater must receive the control, not its weak-reference holder.");
            AssertGenerated(code, @"::winrt::weak_ref<[^>]*DependencyObject>\s+cacheDPC_templateRoot_Width;");
            AssertGenerated(code, @"sender == cacheDPC_templateRoot_Width\.get\(\)");
        }

        [TestMethod]
        public void FunctionBinding_StaticTemplateUsesWeakNamedRootPropertyListener_CppWinRT()
        {
            string code = GenerateBindings(
                "<ContentControl><ContentControl.ContentTemplate><DataTemplate x:DataType='x:String'>" +
                "<dll:LoadableTemplateControl x:Name='templateRoot' " +
                "Tag='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic()}' " +
                "IsEnabled='{x:Bind templateRoot.IsVisible, Mode=OneWay}'/>" +
                "</DataTemplate></ContentControl.ContentTemplate></ContentControl>",
                CodeGenLanguage.CppWinRT);

            AssertGenerated(code, @"::winrt::weak_ref<[^>]*INotifyPropertyChanged>\s+cachePC_templateRoot;");
            AssertGenerated(code, @"if \(auto cached = cachePC_templateRoot\.get\(\); cached && cached == sender\)");
        }

        [TestMethod]
        public void FunctionBinding_StaticTemplateUsesWeakNamedRootDataErrorListener_CppWinRT()
        {
            string xaml =
                "<Page x:Class='LibManagedDll.BindPathParserClass' " +
                "xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' " +
                "xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' " +
                "xmlns:dll='using:LibManagedDll'>" +
                "<ContentControl><ContentControl.ContentTemplate><DataTemplate x:DataType='x:String'>" +
                "<dll:DataErrorTemplateControl x:Name='templateRoot' " +
                "Tag='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic()}'>" +
                "<CheckBox IsChecked='{x:Bind templateRoot.IsVisible, Mode=TwoWay}'/>" +
                "</dll:DataErrorTemplateControl>" +
                "</DataTemplate></ContentControl.ContentTemplate></ContentControl></Page>";
            var context = new CodeGeneratorProjectContext(new Version(KnownVersions.Latest), "WeakRootInputValidation");
            context.ProjectInfo.Instance.GetType().GetProperty("IsInputValidationEnabled").SetValue(context.ProjectInfo.Instance, true);
            DirectUISchemaContext schema = _testHelper.LoadSchema(SchemaMode.ManagedRuntime | SchemaMode.LoadUserDll);

            string cppCode = _testHelper.GenerateCodeBehind(
                context, new List<string> { xaml }, schema, CodeGenLanguage.CppWinRT).Single().Contents;
            AssertGenerated(cppCode, @"::winrt::weak_ref<[^>]*INotifyDataErrorInfo>\s+cacheEC_templateRoot;");
            AssertGenerated(cppCode, @"::winrt::weak_ref<[^>]*INotifyPropertyChanged>\s+cachePC_templateRoot;");
            AssertGenerated(cppCode, @"_bindingsTracking->UpdateErrorsChangedListener\(obj, cacheEC_templateRoot, tokenEC_templateRoot\);");
            AssertGenerated(cppCode, @"if \(auto cached = cacheEC_templateRoot\.get\(\); cached && cached == sender\)");

            string csCode = _testHelper.GenerateCodeBehind(
                context, new List<string> { xaml }, schema, CodeGenLanguage.CSharp).Single().Contents;
            AssertGenerated(csCode, @"private global::System\.WeakReference cache_templateRoot = null;");
            AssertGenerated(csCode, @"\(\(global::System\.ComponentModel\.INotifyDataErrorInfo\)obj\)\.ErrorsChanged \+= ErrorsChanged_templateRoot;");
            AssertGenerated(csCode, @"UpdateErrors_\(obj\d+, sender, ""IsVisible""\);");
        }

        [TestMethod]
        public void FunctionBinding_StaticTemplateUsesWeakNamedRootCollectionListener_CppWinRT()
        {
            string code = GenerateBindings(
                "<ContentControl><ContentControl.ContentTemplate><DataTemplate x:DataType='x:String'>" +
                "<dll:CollectionTemplateControl x:Name='templateRoot' " +
                "Tag='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic()}' " +
                "IsEnabled='{x:Bind templateRoot.IsVisible, Mode=OneWay}'/>" +
                "</DataTemplate></ContentControl.ContentTemplate></ContentControl>",
                CodeGenLanguage.CppWinRT);

            AssertGenerated(code, @"::winrt::weak_ref<[^>]*INotifyCollectionChanged>\s+cacheCC_templateRoot;");
            AssertGenerated(code, @"if \(auto cached = cacheCC_templateRoot\.get\(\); cached && cached == sender\)");
        }

        [TestMethod]
        public void FunctionBinding_StaticXLoadDoesNotReplayMissingItemDeferredValues()
        {
            string xaml =
                "<ContentControl><ContentControl.ContentTemplate><DataTemplate x:DataType='dll:LoadableTemplateControl'>" +
                "<StackPanel><Button x:Name='loadedBtn' " +
                "x:Load='{x:Bind dll:BindPathParserClass.IsLoadedStatic}' " +
                "IsEnabled='{x:Bind IsVisible}' " +
                "Content='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic()}'/>" +
                "</StackPanel></DataTemplate></ContentControl.ContentTemplate></ContentControl>";

            string csCode = GenerateBindings(xaml, CodeGenLanguage.CSharp);
            AssertGenerated(csCode, @"if \(this\.hasDataRoot\)[\s\S]*?XamlBindingSetters\.Set_Microsoft_UI_Xaml_Controls_Control_IsEnabled\([^\)]*IsEnabledDeferredValue\);");

            // Compile and execute the generated C# class with CS0169/CS0219/CS0414 as errors
            // to verify initial null-item load, stale item->null->reload, and valid item->reload.
            var classes = CSharpSyntaxTree.ParseText(csCode).GetRoot().DescendantNodes()
                .OfType<ClassDeclarationSyntax>().ToList();
            var bindings = classes.Single(type => type.Members.OfType<MethodDeclarationSyntax>()
                .Any(method => method.Identifier.ValueText == "DataContextChangedHandler"));
            var setters = classes.SingleOrDefault(type => type.Identifier.ValueText == "XamlBindingSetters");
            var cases = Regex.Matches(csCode, @"case (?<id>\d+):(?<body>[\s\S]*?)break;").Cast<Match>().ToList();
            int rootId = int.Parse(cases.First(m => m.Groups["body"].Value.Contains("StackPanel")).Groups["id"].Value);
            int btnId = int.Parse(cases.First(m => m.Groups["body"].Value.Contains("Button")).Groups["id"].Value);
            string source = MockWinUIFrameworkSource + @"
namespace LibManagedDll
{
    public class LoadableTemplateControl : Microsoft.UI.Xaml.Controls.Control, System.ComponentModel.INotifyPropertyChanged
    {
        public event System.ComponentModel.PropertyChangedEventHandler PropertyChanged { add { } remove { } }
        public bool IsVisible { get; set; }
    }
    public class BindPathParserClass
    {
        public static bool IsLoadedStatic { get; set; } = true;
        public static string GetTipOfTheDayStatic() { return ""static""; }
" + (setters == null ? "" : setters.ToFullString()) + bindings.WithBaseList(null).ToFullString() + @"
    }
    public static class XLoadHarness
    {
        public static void Run(int rootId, int btnId)
        {
            System.Type bindingsType = null;
            foreach (var t in typeof(BindPathParserClass).GetNestedTypes(System.Reflection.BindingFlags.Public | System.Reflection.BindingFlags.NonPublic))
                if (t.GetMethod(""DataContextChangedHandler"") != null) { bindingsType = t; break; }
            var b = System.Activator.CreateInstance(bindingsType);
            var connect = bindingsType.GetMethod(""Connect"");
            var disconnect = bindingsType.GetMethod(""DisconnectUnloadedObject"");
            var onDc = bindingsType.GetMethod(""DataContextChangedHandler"");
            var root = new Microsoft.UI.Xaml.Controls.StackPanel();
            Microsoft.UI.Xaml.Controls.Button currentBtn = null;
            root.OnFindName = name =>
            {
                if (name == ""loadedBtn"")
                {
                    currentBtn = new Microsoft.UI.Xaml.Controls.Button();
                    connect.Invoke(b, new object[] { btnId, currentBtn });
                    return currentBtn;
                }
                return null;
            };
            connect.Invoke(b, new object[] { rootId, root });

            // 1. Initial null DataContext with IsLoadedStatic == true keeps default IsEnabled == true.
            BindPathParserClass.IsLoadedStatic = true;
            onDc.Invoke(b, new object[] { root, new Microsoft.UI.Xaml.DataContextChangedEventArgs { NewValue = null } });
            if (currentBtn == null || !currentBtn.IsEnabled || !Equals(currentBtn.Content, ""static""))
                throw new System.InvalidOperationException(""Initial null-item static x:Load overwrote IsEnabled or skipped static Content."");

            // 2. Unload, set item (IsVisible=false -> cached), transition to null, then reload -> must NOT replay stale false.
            BindPathParserClass.IsLoadedStatic = false;
            disconnect.Invoke(b, new object[] { btnId });
            currentBtn = null;
            onDc.Invoke(b, new object[] { root, new Microsoft.UI.Xaml.DataContextChangedEventArgs { NewValue = new LoadableTemplateControl { IsVisible = false } } });
            onDc.Invoke(b, new object[] { root, new Microsoft.UI.Xaml.DataContextChangedEventArgs { NewValue = null } });
            BindPathParserClass.IsLoadedStatic = true;
            onDc.Invoke(b, new object[] { root, new Microsoft.UI.Xaml.DataContextChangedEventArgs { NewValue = null } });
            if (currentBtn == null || !currentBtn.IsEnabled || !Equals(currentBtn.Content, ""static""))
                throw new System.InvalidOperationException(""Reload on null DataContext replayed stale removed-item IsEnabled."");

            // 3. Unload, set item (IsVisible=false) while unloaded, then reload while item is still active -> MUST replay false.
            BindPathParserClass.IsLoadedStatic = false;
            disconnect.Invoke(b, new object[] { btnId });
            currentBtn = null;
            var activeItem = new LoadableTemplateControl { IsVisible = false };
            onDc.Invoke(b, new object[] { root, new Microsoft.UI.Xaml.DataContextChangedEventArgs { NewValue = activeItem } });
            BindPathParserClass.IsLoadedStatic = true;
            onDc.Invoke(b, new object[] { root, new Microsoft.UI.Xaml.DataContextChangedEventArgs { NewValue = activeItem } });
            if (currentBtn == null || currentBtn.IsEnabled)
                throw new System.InvalidOperationException(""Reload with an active item failed to replay cached IsEnabled."");
        }
    }
}";
            var refs = new[]
            {
                typeof(object).Assembly.Location,
                typeof(System.ComponentModel.INotifyPropertyChanged).Assembly.Location,
                typeof(Enumerable).Assembly.Location,
                typeof(System.CodeDom.Compiler.GeneratedCodeAttribute).Assembly.Location,
            }.Distinct().Select(path => MetadataReference.CreateFromFile(path));
            var opts = new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary)
                .WithSpecificDiagnosticOptions(new Dictionary<string, ReportDiagnostic>
                {
                    { "CS0169", ReportDiagnostic.Error },
                    { "CS0219", ReportDiagnostic.Error },
                    { "CS0414", ReportDiagnostic.Error },
                });
            var compilation = CSharpCompilation.Create(
                "StaticXLoadBindings_" + Guid.NewGuid().ToString("N"),
                new[] { CSharpSyntaxTree.ParseText(source) }, refs, opts);
            using (var output = new MemoryStream())
            {
                var result = compilation.Emit(output);
                Assert.IsTrue(result.Success, "Generated static x:Load bindings failed to compile:" +
                    Environment.NewLine + string.Join(Environment.NewLine,
                        result.Diagnostics.Where(d => d.Severity == DiagnosticSeverity.Error)));
                var asm = Assembly.Load(output.ToArray());
                asm.GetType("LibManagedDll.XLoadHarness").GetMethod("Run").Invoke(null, new object[] { rootId, btnId });
            }

            string cppCode = GenerateBindings(xaml, CodeGenLanguage.CppWinRT);
            AssertGenerated(cppCode, @"if \(this->_hasDataRoot\)[\s\S]*?Set_Microsoft_UI_Xaml_Controls_Control_IsEnabled\([^\)]*IsEnabledDeferredValue\);");
        }

        [TestMethod]
        public void FunctionBinding_NamedTemplateRootPinsWeakReferenceOnceInAssignmentsAndEvents()
        {
            string twoWayXaml =
                "<ContentControl><ContentControl.ContentTemplate><DataTemplate x:DataType='x:String'>" +
                "<StackPanel x:Name='templateRoot'>" +
                "<TextBlock Text='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic()}' Tag='{x:Bind templateRoot.Width, Mode=TwoWay}'/>" +
                "</StackPanel></DataTemplate></ContentControl.ContentTemplate></ContentControl>";
            string eventXaml =
                "<ContentControl><ContentControl.ContentTemplate><DataTemplate x:DataType='x:String'>" +
                "<Button x:Name='templateRoot' Content='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic()}' Click='{x:Bind templateRoot.UpdateLayout}'/>" +
                "</DataTemplate></ContentControl.ContentTemplate></ContentControl>";

            string csTwoWay = GenerateBindings(twoWayXaml, CodeGenLanguage.CSharp);
            var csTwoWayMethod = Regex.Match(csTwoWay, @"private void UpdateTwoWay_\d+_Tag\(\)[\s\S]*?\r?\n            \}");
            Assert.IsTrue(csTwoWayMethod.Success, csTwoWay);
            AssertGenerated(csTwoWayMethod.Value, @"var weakRoot = \(this\.obj\d+ != null \? \(this\.obj\d+\.Target as [^\)]+\) : null\);\s*if \(weakRoot != null\)\s*\{\s*weakRoot\.Width =");
            Assert.AreEqual(1, Regex.Matches(csTwoWayMethod.Value, @"\.Target as ").Count,
                "C# TwoWay assignment must dereference the weak named root once.");

            string csEvent = GenerateBindings(eventXaml, CodeGenLanguage.CSharp);
            var csEventMethod = Regex.Match(csEvent, @"private void obj\d+ClickHandler\([^\)]*\)[\s\S]*?\r?\n            \}");
            Assert.IsTrue(csEventMethod.Success, csEvent);
            AssertGenerated(csEventMethod.Value, @"var weakRoot = \(this\.obj\d+ != null \? \(this\.obj\d+\.Target as [^\)]+\) : null\);\s*if \(weakRoot != null\)\s*\{\s*weakRoot\.UpdateLayout\(\);");
            Assert.AreEqual(1, Regex.Matches(csEventMethod.Value, @"\.Target as ").Count,
                "C# event handler must dereference the weak named root once.");

            string cppTwoWay = GenerateBindings(twoWayXaml, CodeGenLanguage.CppWinRT);
            AssertGenerated(cppTwoWay, @"if \(auto weakRoot = this->obj\d+\.get\(\)\)\s*\{\s*weakRoot\.Width\(");

            string cppEvent = GenerateBindings(eventXaml, CodeGenLanguage.CppWinRT);
            AssertGenerated(cppEvent, @"if \(auto weakRoot = this->obj\d+\.get\(\)\)\s*\{\s*weakRoot\.UpdateLayout\(\);");
        }

        [TestMethod]
        public void FunctionBinding_NestedItemXLoadDoesNotReplayWhenDataContextIsNull()
        {
            string xaml =
                "<ContentControl><ContentControl.ContentTemplate><DataTemplate x:DataType='dll:LoadableTemplateControl'>" +
                "<StackPanel><Border x:Name='outer' x:Load='{x:Bind dll:BindPathParserClass.IsLoadedStatic}'>" +
                "<Button x:Name='inner' x:Load='{x:Bind IsVisible}' Content='Item only'/>" +
                "</Border></StackPanel></DataTemplate></ContentControl.ContentTemplate></ContentControl>";

            string csCode = GenerateBindings(xaml, CodeGenLanguage.CSharp);
            var csUpdateUnloaded = Regex.Match(csCode, @"private void UpdateUnloadedElement\(int connectionId\)[\s\S]*?\r?\n            \}");
            Assert.IsTrue(csUpdateUnloaded.Success, csCode);
            AssertGenerated(csUpdateUnloaded.Value, @"if \(this\.hasDataRoot\)[\s\S]*?LoadDeferredValue");

            // Compile and execute the generated C# class with CS0169/CS0219/CS0414 as errors.
            var classes = CSharpSyntaxTree.ParseText(csCode).GetRoot().DescendantNodes()
                .OfType<ClassDeclarationSyntax>().ToList();
            var bindings = classes.Single(type => type.Members.OfType<MethodDeclarationSyntax>()
                .Any(method => method.Identifier.ValueText == "DataContextChangedHandler"));
            var setters = classes.SingleOrDefault(type => type.Identifier.ValueText == "XamlBindingSetters");
            var cases = Regex.Matches(csCode, @"case (?<id>\d+):(?<body>[\s\S]*?)break;").Cast<Match>().ToList();
            int rootId = int.Parse(cases.First(m => m.Groups["body"].Value.Contains("StackPanel")).Groups["id"].Value);
            int outerId = int.Parse(cases.First(m => m.Groups["body"].Value.Contains("Border")).Groups["id"].Value);
            int innerId = int.Parse(cases.First(m => m.Groups["body"].Value.Contains("Button")).Groups["id"].Value);
            string source = MockWinUIFrameworkSource + @"
namespace LibManagedDll
{
    public class LoadableTemplateControl : Microsoft.UI.Xaml.Controls.Control, System.ComponentModel.INotifyPropertyChanged
    {
        public event System.ComponentModel.PropertyChangedEventHandler PropertyChanged { add { } remove { } }
        public bool IsVisible { get; set; }
    }
    public class BindPathParserClass
    {
        public static bool IsLoadedStatic { get; set; } = false;
" + (setters == null ? "" : setters.ToFullString()) + bindings.WithBaseList(null).ToFullString() + @"
    }
    public static class NestedXLoadHarness
    {
        public static void Run(int rootId, int outerId, int innerId)
        {
            System.Type bindingsType = null;
            foreach (var t in typeof(BindPathParserClass).GetNestedTypes(System.Reflection.BindingFlags.Public | System.Reflection.BindingFlags.NonPublic))
                if (t.GetMethod(""DataContextChangedHandler"") != null) { bindingsType = t; break; }
            var b = System.Activator.CreateInstance(bindingsType);
            var connect = bindingsType.GetMethod(""Connect"");
            var disconnect = bindingsType.GetMethod(""DisconnectUnloadedObject"");
            var onDc = bindingsType.GetMethod(""DataContextChangedHandler"");
            var root = new Microsoft.UI.Xaml.Controls.StackPanel();
            bool outerLoaded = false;
            int innerLoads = 0;
            root.OnFindName = name =>
            {
                if (name == ""outer"")
                {
                    outerLoaded = true;
                    var border = new Microsoft.UI.Xaml.Controls.Border();
                    connect.Invoke(b, new object[] { outerId, border });
                    return border;
                }
                if (name == ""inner"" && outerLoaded)
                {
                    innerLoads++;
                    var btn = new Microsoft.UI.Xaml.Controls.Button();
                    connect.Invoke(b, new object[] { innerId, btn });
                    return btn;
                }
                return null;
            };
            connect.Invoke(b, new object[] { rootId, root });

            // 1. Outer unloaded; item with IsVisible=true caches deferred load = true.
            BindPathParserClass.IsLoadedStatic = false;
            onDc.Invoke(b, new object[] { root, new Microsoft.UI.Xaml.DataContextChangedEventArgs { NewValue = new LoadableTemplateControl { IsVisible = true } } });
            if (innerLoads != 0) throw new System.InvalidOperationException(""Inner loaded while outer was unloaded."");

            // 2. Item removed (DataContext = null); outer then loads -> inner must NOT load from stale item state.
            onDc.Invoke(b, new object[] { root, new Microsoft.UI.Xaml.DataContextChangedEventArgs { NewValue = null } });
            BindPathParserClass.IsLoadedStatic = true;
            onDc.Invoke(b, new object[] { root, new Microsoft.UI.Xaml.DataContextChangedEventArgs { NewValue = null } });
            if (!outerLoaded || innerLoads != 0) throw new System.InvalidOperationException(""Nested item x:Load replayed stale load state while DataContext was null."");

            // 3. Reset outer unloaded; deliver active item with IsVisible=true, then load outer while item is still active -> inner MUST load.
            BindPathParserClass.IsLoadedStatic = false;
            disconnect.Invoke(b, new object[] { outerId });
            outerLoaded = false;
            var active = new LoadableTemplateControl { IsVisible = true };
            onDc.Invoke(b, new object[] { root, new Microsoft.UI.Xaml.DataContextChangedEventArgs { NewValue = active } });
            BindPathParserClass.IsLoadedStatic = true;
            onDc.Invoke(b, new object[] { root, new Microsoft.UI.Xaml.DataContextChangedEventArgs { NewValue = active } });
            if (!outerLoaded || innerLoads != 1) throw new System.InvalidOperationException(""Nested item x:Load did not load for active item."");
        }
    }
}";
            var refs = new[]
            {
                typeof(object).Assembly.Location,
                typeof(System.ComponentModel.INotifyPropertyChanged).Assembly.Location,
                typeof(Enumerable).Assembly.Location,
                typeof(System.CodeDom.Compiler.GeneratedCodeAttribute).Assembly.Location,
            }.Distinct().Select(path => MetadataReference.CreateFromFile(path));
            var opts = new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary)
                .WithSpecificDiagnosticOptions(new Dictionary<string, ReportDiagnostic>
                {
                    { "CS0169", ReportDiagnostic.Error },
                    { "CS0219", ReportDiagnostic.Error },
                    { "CS0414", ReportDiagnostic.Error },
                });
            var compilation = CSharpCompilation.Create(
                "NestedXLoadBindings_" + Guid.NewGuid().ToString("N"),
                new[] { CSharpSyntaxTree.ParseText(source) }, refs, opts);
            using (var output = new MemoryStream())
            {
                var result = compilation.Emit(output);
                Assert.IsTrue(result.Success, "Generated nested x:Load bindings failed to compile:" +
                    Environment.NewLine + string.Join(Environment.NewLine,
                        result.Diagnostics.Where(d => d.Severity == DiagnosticSeverity.Error)));
                var asm = Assembly.Load(output.ToArray());
                asm.GetType("LibManagedDll.NestedXLoadHarness").GetMethod("Run").Invoke(null, new object[] { rootId, outerId, innerId });
            }

            string cppCode = GenerateBindings(xaml, CodeGenLanguage.CppWinRT);
            var cppUpdateUnloaded = Regex.Match(cppCode, @"void UpdateUnloadedElement\(int connectionId\)[\s\S]*?\r?\n        \}");
            Assert.IsTrue(cppUpdateUnloaded.Success, cppCode);
            AssertGenerated(cppUpdateUnloaded.Value, @"if \(this->_hasDataRoot\)[\s\S]*?LoadDeferredValue");
        }

        [TestMethod]
        public void FunctionBinding_NamedPageRootIsNotTreatedAsWeakRef_CSharp()
        {
            string page = @"<Page x:Class='LibManagedDll.BindPathParserClass' x:Name='pageRoot'
                xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                xmlns:dll='using:LibManagedDll'>
                <StackPanel>
                    <TextBlock Tag='{x:Bind pageRoot.Width, Mode=TwoWay}'/>
                    <Button Click='{x:Bind pageRoot.UpdateLayout}'/>
                </StackPanel>
            </Page>";
            var context = new CodeGeneratorProjectContext(new Version(KnownVersions.Latest), "NamedPageRoot");
            DirectUISchemaContext schema = _testHelper.LoadSchema(SchemaMode.ManagedRuntime | SchemaMode.LoadUserDll);
            string code = _testHelper.GenerateCodeBehind(
                context, new List<string> { page }, schema, CodeGenLanguage.CSharp).Single().Contents;

            Assert.IsFalse(code.Contains("var weakRoot ="),
                "A C# named Page root accessed via this.dataRoot.<name> must not emit an unused weakRoot local.");
            Assert.IsFalse(code.Contains("WeakReference cache_pageRoot"),
                "A C# named Page root field must not be wrapped in a WeakReference cache.");
        }

        [TestMethod]
        public void FunctionBinding_WeakNamedTemplateRootFunctionUsesInstanceStep()
        {
            string xaml =
                "<ContentControl><ContentControl.ContentTemplate><DataTemplate x:DataType='x:String'>" +
                "<dll:NamedElementForPathing x:Name='templateRoot' " +
                "Tag='{x:Bind templateRoot.Format(templateRoot.Value)}' " +
                "Value='{x:Bind templateRoot.Format(&apos;lit&apos;)}'/>" +
                "</DataTemplate></ContentControl.ContentTemplate></ContentControl>";

            string csCode = GenerateBindings(xaml, CodeGenLanguage.CSharp);
            AssertGenerated(csCode, @"if \(!TryGet_templateRoot\(out instance\) \|\| instance == null\) \{ return; \}");
            Assert.IsFalse(Regex.IsMatch(csCode, @"\.Target as [^\)]+\)\s*:\s*null\)\.Format\("),
                "C# Invoke_* on a weak named template root must retrieve and null-check instance via TryGet_templateRoot.");

            string cppCode = GenerateBindings(xaml, CodeGenLanguage.CppWinRT);
            AssertGenerated(cppCode, @"if \(!TryGet_templateRoot\(instance\) \|\| !instance\) \{ return; \}");
            Assert.IsFalse(Regex.IsMatch(cppCode, @"this->obj\d+\.get\(\)\.Format\("),
                "C++/WinRT Invoke_* on a weak named template root must retrieve and null-check instance via TryGet_templateRoot.");
        }

        [TestMethod]
        public void FunctionBinding_ReentrantNullDataContextDuringCompleteUpdateDoesNotCrashItemFunction()
        {
            string xaml =
                "<ContentControl><ContentControl.ContentTemplate><DataTemplate x:DataType='dll:BindPathParserClass'>" +
                "<StackPanel>" +
                "<TextBlock Text='{x:Bind FormatTitle(StringProperty)}'/>" +
                "<TextBlock Text='{x:Bind GetTipOfTheDay()}'/>" +
                "<TextBlock Text='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic()}'/>" +
                "</StackPanel></DataTemplate></ContentControl.ContentTemplate></ContentControl>";

            string csCode = GenerateBindings(xaml, CodeGenLanguage.CSharp);
            var classes = CSharpSyntaxTree.ParseText(csCode).GetRoot().DescendantNodes()
                .OfType<ClassDeclarationSyntax>().ToList();
            var bindings = classes.Single(type => type.Members.OfType<MethodDeclarationSyntax>()
                .Any(method => method.Identifier.ValueText == "DataContextChangedHandler"));
            var setters = classes.SingleOrDefault(type => type.Identifier.ValueText == "XamlBindingSetters");
            var cases = Regex.Matches(csCode, @"case (?<id>\d+):(?<body>[\s\S]*?)break;").Cast<Match>().ToList();
            int rootId = int.Parse(cases.First(m => m.Groups["body"].Value.Contains("StackPanel")).Groups["id"].Value);
            var textIds = cases.Where(m => m.Groups["body"].Value.Contains("TextBlock"))
                .Select(m => int.Parse(m.Groups["id"].Value)).ToArray();

            string source = MockWinUIFrameworkSource + @"
namespace LibManagedDll
{
    public class BindPathParserClass
    {
        public string StringProperty { get; set; }
        public int GetTipCalls;
        public string FormatTitle(string value) { return ""Title: "" + value; }
        public string GetTipOfTheDay() { GetTipCalls++; return ""Tip""; }
        public static string GetTipOfTheDayStatic() { return ""Static""; }
" + (setters == null ? "" : setters.ToFullString()) + bindings.WithBaseList(null).ToFullString() + @"
    }
    public static class ReentrantCompleteUpdateHarness
    {
        public static void Run(int rootId, int[] textIds)
        {
            System.Type bindingsType = null;
            foreach (var t in typeof(BindPathParserClass).GetNestedTypes(System.Reflection.BindingFlags.Public | System.Reflection.BindingFlags.NonPublic))
                if (t.GetMethod(""DataContextChangedHandler"") != null) { bindingsType = t; break; }
            var b = System.Activator.CreateInstance(bindingsType);
            var connect = bindingsType.GetMethod(""Connect"");
            var onDc = bindingsType.GetMethod(""DataContextChangedHandler"");
            var root = new Microsoft.UI.Xaml.Controls.StackPanel();
            connect.Invoke(b, new object[] { rootId, root });
            bool cleared = false;
            var tbs = new Microsoft.UI.Xaml.Controls.TextBlock[textIds.Length];
            for (int i = 0; i < textIds.Length; i++)
            {
                tbs[i] = new Microsoft.UI.Xaml.Controls.TextBlock();
                connect.Invoke(b, new object[] { textIds[i], tbs[i] });
            }
            // Simulate a reentrant DataContext = null during CompleteUpdate by firing DataContextChanged
            // inside FormatTitle (the first queued entry in PendingFunctionBindings) before the
            // zero-argument item method GetTipOfTheDay runs.
            var item = new ReentrantBindPathParserClass
            {
                StringProperty = ""hello"",
                OnFormat = () =>
                {
                    if (!cleared)
                    {
                        cleared = true;
                        onDc.Invoke(b, new object[] { root, new Microsoft.UI.Xaml.DataContextChangedEventArgs { NewValue = null } });
                    }
                }
            };
            onDc.Invoke(b, new object[] { root, new Microsoft.UI.Xaml.DataContextChangedEventArgs { NewValue = item } });
            if (item.GetTipCalls != 0)
            {
                throw new System.InvalidOperationException(""Queued zero-arg item function still ran after reentrant DataContext = null."");
            }
        }
    }
    public class ReentrantBindPathParserClass : BindPathParserClass
    {
        public System.Action OnFormat;
    }
}";
            // Replace FormatTitle in BindPathParserClass so ReentrantBindPathParserClass invokes OnFormat.
            source = source.Replace(
                "public string FormatTitle(string value) { return \"Title: \" + value; }",
                "public string FormatTitle(string value) { if (this is ReentrantBindPathParserClass r) { r.OnFormat?.Invoke(); } return \"Title: \" + value; }");

            var refs = new[]
            {
                typeof(object).Assembly.Location,
                typeof(Enumerable).Assembly.Location,
                typeof(System.CodeDom.Compiler.GeneratedCodeAttribute).Assembly.Location,
            }.Distinct().Select(path => MetadataReference.CreateFromFile(path));
            var opts = new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary)
                .WithSpecificDiagnosticOptions(new Dictionary<string, ReportDiagnostic>
                {
                    { "CS0169", ReportDiagnostic.Error },
                    { "CS0219", ReportDiagnostic.Error },
                    { "CS0414", ReportDiagnostic.Error },
                });
            var compilation = CSharpCompilation.Create(
                "ReentrantCompleteUpdate_" + Guid.NewGuid().ToString("N"),
                new[] { CSharpSyntaxTree.ParseText(source) }, refs, opts);
            using (var output = new MemoryStream())
            {
                var result = compilation.Emit(output);
                Assert.IsTrue(result.Success, "Generated bindings failed to compile:" +
                    Environment.NewLine + string.Join(Environment.NewLine,
                        result.Diagnostics.Where(d => d.Severity == DiagnosticSeverity.Error)));
                var asm = Assembly.Load(output.ToArray());
                asm.GetType("LibManagedDll.ReentrantCompleteUpdateHarness").GetMethod("Run")
                    .Invoke(null, new object[] { rootId, textIds });
            }

            string cppCode = GenerateBindings(xaml, CodeGenLanguage.CppWinRT);
            AssertGenerated(cppCode, @"if \(!TryGet_\(instance\) \|\| !instance\) \{ return; \}");
            Assert.IsFalse(Regex.IsMatch(cppCode, @"GetDataRoot\(\)\.GetTipOfTheDay\(\)"),
                "C++/WinRT zero-arg item function in a static template must retrieve instance via TryGet_.");
        }

        [TestMethod]
        public void FunctionBinding_ReferenceTypeEventRootOmitsRedundantHasDataRoot_CSharp()
        {
            string refEventCode = GenerateBindings(
                "<ContentControl><ContentControl.ContentTemplate><DataTemplate x:DataType='dll:NamedElementForPathing'>" +
                "<Button Content='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic()}' Click='{x:Bind OnClick}'/>" +
                "</DataTemplate></ContentControl.ContentTemplate></ContentControl>",
                CodeGenLanguage.CSharp);
            Assert.IsFalse(refEventCode.Contains("hasDataRoot"),
                "A C# static template whose only item binding is a member event on a reference-type root already checks this.dataRoot != null and must not emit a redundant hasDataRoot field.");

            string delegateEventCode = GenerateBindings(
                "<ContentControl><ContentControl.ContentTemplate><DataTemplate x:DataType='RoutedEventHandler'>" +
                "<Button Content='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic()}' Click='{x:Bind}'/>" +
                "</DataTemplate></ContentControl.ContentTemplate></ContentControl>",
                CodeGenLanguage.CSharp);
            AssertGenerated(delegateEventCode, @"if \(!this\.hasDataRoot\)\s*\{\s*return;\s*\}");
        }

        [TestMethod]
        public void FunctionBinding_ValueTypeAndHstringToStringUsesToHstringWithInstanceStep_CppWinRT()
        {
            foreach (string template in new[]
            {
                "<DataTemplate x:DataType='x:Int32'><StackPanel><TextBlock Text='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic()}'/><TextBlock Text='{x:Bind ToString()}'/></StackPanel></DataTemplate>",
                "<DataTemplate x:DataType='dll:LoadableTemplateControl'><StackPanel><TextBlock Text='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic()}'/><TextBlock Text='{x:Bind IsVisible.ToString()}'/></StackPanel></DataTemplate>",
                "<DataTemplate x:DataType='x:String'><StackPanel x:Name='templateRoot'><TextBlock Text='{x:Bind templateRoot.Width.ToString()}'/></StackPanel></DataTemplate>",
                "<DataTemplate x:DataType='x:String'><StackPanel><TextBlock Text='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic()}'/><TextBlock Text='{x:Bind ToString()}'/></StackPanel></DataTemplate>",
                "<DataTemplate x:DataType='FrameworkElement'><StackPanel><TextBlock Text='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic()}'/><TextBlock Text='{x:Bind ((x:Int32)Tag).ToString()}'/></StackPanel></DataTemplate>",
            })
            {
                string code = GenerateBindings(
                    "<ContentControl><ContentControl.ContentTemplate>" + template +
                    "</ContentControl.ContentTemplate></ContentControl>",
                    CodeGenLanguage.CppWinRT);
                AssertGenerated(code, @"::winrt::to_hstring\(instance\)");
                Assert.IsFalse(code.Contains("instance.ToString()"),
                    "C++/WinRT InstanceCallExpression must emit ::winrt::to_hstring(instance) rather than instance.ToString():" +
                    Environment.NewLine + code);
            }
        }

        [TestMethod]
        public void FunctionBinding_ControlTemplateNamedSourceAndRootStepWeakCaches_CppWinRT()
        {
            string controlTemplateCode = GenerateBindings(
                "<Button><Button.Template><ControlTemplate TargetType='Button'>" +
                "<StackPanel><TextBlock x:Name='controlSource' Text='control source'/>" +
                "<TextBlock Text='{x:Bind controlSource.Text, Mode=OneWay}'/></StackPanel>" +
                "</ControlTemplate></Button.Template></Button>",
                CodeGenLanguage.CppWinRT);
            var updateControl = Regex.Match(controlTemplateCode,
                @"(?m)^(?<indent>[ \t]*)void Update_\([^\r\n]*Button obj, int32_t phase\)[ \t]*\r?\n\k<indent>\{(?<body>[\s\S]*?)^\k<indent>\}");
            Assert.IsTrue(updateControl.Success, controlTemplateCode);
            AssertGenerated(updateControl.Groups["body"].Value, @"\bUpdate_controlSource\(");

            string inccRootCode = GenerateBindings(
                "<ContentControl><ContentControl.ContentTemplate><DataTemplate x:DataType='dll:CollectionTemplateControl'>" +
                "<TextBlock Tag='{x:Bind IsVisible, Mode=OneWay}'/>" +
                "</DataTemplate></ContentControl.ContentTemplate></ContentControl>",
                CodeGenLanguage.CppWinRT);
            AssertGenerated(inccRootCode, @"::winrt::weak_ref<[^>]*INotifyCollectionChanged>\s+cacheCC_;");
            AssertGenerated(inccRootCode, @"_bindingsTracking->UpdateCollectionChangedListener\(obj, cacheCC_, tokenCC_\);");

            string indeiRootXaml =
                "<Page x:Class='LibManagedDll.BindPathParserClass' " +
                "xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' " +
                "xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' " +
                "xmlns:dll='using:LibManagedDll'>" +
                "<ContentControl><ContentControl.ContentTemplate><DataTemplate x:DataType='dll:DataErrorTemplateControl'>" +
                "<CheckBox IsChecked='{x:Bind IsVisible, Mode=TwoWay}'/>" +
                "</DataTemplate></ContentControl.ContentTemplate></ContentControl></Page>";
            var context = new CodeGeneratorProjectContext(new Version(KnownVersions.Latest), "RootStepIndeiWeakCache");
            context.ProjectInfo.Instance.GetType().GetProperty("IsInputValidationEnabled").SetValue(context.ProjectInfo.Instance, true);
            DirectUISchemaContext schema = _testHelper.LoadSchema(SchemaMode.ManagedRuntime | SchemaMode.LoadUserDll);
            string indeiRootCode = _testHelper.GenerateCodeBehind(
                context, new List<string> { indeiRootXaml }, schema, CodeGenLanguage.CppWinRT).Single().Contents;
            AssertGenerated(indeiRootCode, @"::winrt::weak_ref<[^>]*INotifyDataErrorInfo>\s+cacheEC_;");
            AssertGenerated(indeiRootCode, @"_bindingsTracking->UpdateErrorsChangedListener\(obj, cacheEC_, tokenEC_\);");
        }

        [TestMethod]
        public void FunctionBinding_StaticXLoadAndResourceDictionaryConverterTemplates()
        {
            string xLoadXaml =
                "<ContentControl><ContentControl.ContentTemplate><DataTemplate x:DataType='x:String'>" +
                "<StackPanel><TextBlock x:Name='loadedTarget' " +
                "x:Load='{x:Bind dll:BindPathParserClass.IsLoadedStatic}' " +
                "Text='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic()}'/>" +
                "</StackPanel></DataTemplate></ContentControl.ContentTemplate></ContentControl>";
            foreach (CodeGenLanguage language in new[] { CodeGenLanguage.CSharp, CodeGenLanguage.CppWinRT })
            {
                string code = GenerateBindings(xLoadXaml, language);
                AssertGenerated(code, @"UpdateStaticBindings\(");
                AssertGenerated(code, @"IsLoadedStatic");
                Assert.IsFalse(code.Contains("hasDataRoot"),
                    "A static x:Load template without item-validity checks must not emit hasDataRoot (" + language + ").");
            }

            string dictXaml = @"
<ResourceDictionary
    x:Class='LibManagedDll.TemplateDictionary'
    xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
    xmlns:dll='using:LibManagedDll'>
    <dll:PassthroughConverter x:Key='Passthrough'/>
    <DataTemplate x:Key='StaticConverterTemplate'>
        <TextBlock Text='{x:Bind dll:BindPathParserClass.StringPropertyStatic, Converter={StaticResource Passthrough}}'/>
    </DataTemplate>
</ResourceDictionary>";
            var context = new CodeGeneratorProjectContext(new Version(KnownVersions.Latest), "StaticResourceDict");
            DirectUISchemaContext schema = _testHelper.LoadSchema(SchemaMode.ManagedRuntime | SchemaMode.LoadUserDll);
            foreach (CodeGenLanguage language in new[] { CodeGenLanguage.CSharp, CodeGenLanguage.CppWinRT })
            {
                List<FileNameAndContentPair> pairs = _testHelper.GenerateCodeBehind(
                    context, new List<string> { dictXaml }, schema, language);
                Assert.AreEqual(1, pairs.Count);
                string code = pairs[0].Contents;
                AssertGenerated(code, @"UpdateStaticBindings\(");
                AssertGenerated(code, @"LookupConverter\((L)?""Passthrough""\)");
                Assert.IsFalse(code.Contains("hasDataRoot"),
                    "An untyped data-independent ResourceDictionary static template must not emit hasDataRoot (" + language + ").");
                Assert.IsFalse(Regex.IsMatch(code, @"void Update_\([^\)]*DataTemplate"),
                    "An untyped data-independent template must not emit a dead Update_(DataTemplate) method (" + language + ").");
                if (language == CodeGenLanguage.CSharp)
                {
                    Assert.IsFalse(Regex.IsMatch(code, @"if \(this\.SetDataRoot\(args\.NewValue\)\)\s*\{\s*this\.Update\(\);\s*\}\s*else"),
                        "An untyped data-independent C# template must not emit an unreachable else branch in DataContextChangedHandler.");
                }
            }
        }

        [TestMethod]
        public void FunctionBinding_FullTemplateRebindRestoresDeferredNamedSource_CppWinRT()
        {
            string code = GenerateDeferredNamedSourceTemplateBindingsCppWinRT();

            var updater = Regex.Match(code,
                @"void Update_\(::winrt::LibManagedDll::BindPathParserClass obj, int32_t phase\)\s*\{(?<body>[\s\S]*?)\r?\n        \}");
            Assert.IsTrue(updater.Success, "The full-root updater was not generated.");
            AssertGenerated(updater.Groups["body"].Value, @"\bUpdate_source\(");
        }

        [TestMethod]
        public void FunctionBinding_NamedOnlyTemplatePreservesNullDataBehavior_CppWinRT()
        {
            string code = GenerateDeferredNamedSourceTemplateBindingsCppWinRT(false);

            Assert.IsFalse(code.Contains("UpdateStaticBindings("),
                "A named-only template must not gain null-item initialization.");
            Assert.IsFalse(code.Contains("void SubscribeForDataContextChanged("),
                "A named-only template must keep the base DataContextChanged subscription.");
            Assert.IsFalse(code.Contains("_hasDataRoot"),
                "An unaffected template must not opt into missing-item root tracking.");
        }

        [TestMethod]
        public void FunctionBinding_NamedOnlyTemplateBindBackPreservesLegacyValidity_CppWinRT()
        {
            string code = GenerateBindings(
                "<ContentControl><ContentControl.ContentTemplate><DataTemplate x:DataType='dll:ValueTypeBindingItem'>" +
                "<StackPanel><dll:NamedElementForPathing x:Name='helper'/>" +
                "<TextBlock Tag='{x:Bind helper.Format(helper.Value), Mode=TwoWay, BindBack=Receiver.SetText}'/>" +
                "</StackPanel></DataTemplate></ContentControl.ContentTemplate></ContentControl>",
                CodeGenLanguage.CppWinRT);

            AssertGenerated(code, @"if \(IsInitialized\(\)\)");
            Assert.IsFalse(code.Contains("_hasDataRoot"),
                "Named-only reverse bindings must retain their existing root-validity behavior.");
        }

        private string GenerateDeferredNamedSourceTemplateBindingsCppWinRT(bool includeStaticBinding = true)
        {
            return GenerateBindings(
                "<ContentControl><ContentControl.ContentTemplate><DataTemplate x:DataType='dll:BindPathParserClass'>" +
                "<StackPanel><TextBlock x:Name='source' x:DeferLoadStrategy='Lazy' Text='before null'/>" +
                "<TextBlock Text='{x:Bind source.Text, Mode=OneWay}'/>" +
                (includeStaticBinding ? "<TextBlock Text='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic()}'/>" : "") +
                "</StackPanel></DataTemplate></ContentControl.ContentTemplate></ContentControl>",
                CodeGenLanguage.CppWinRT);
        }

        [TestMethod]
        public void FunctionBinding_ItemDependentStaticHelperDoesNotEnableStaticTemplateUpdate()
        {
            foreach (CodeGenLanguage language in new[] { CodeGenLanguage.CSharp, CodeGenLanguage.CppWinRT })
            {
                string code = GenerateBindings(
                    "<ContentControl><ContentControl.ContentTemplate><DataTemplate x:DataType='dll:LoadableTemplateControl'>" +
                    "<TextBlock Text='{x:Bind dll:BindPathParserClass.FormatObjectStatic(IsVisible), Mode=OneWay}'/>" +
                    "</DataTemplate></ContentControl.ContentTemplate></ContentControl>",
                    language);

                Assert.IsFalse(code.Contains("UpdateStaticBindings"),
                    "A DataTemplate with only item-dependent static helper functions must not emit UpdateStaticBindings (" + language + ").");
                Assert.IsFalse(code.Contains("hasDataRoot"),
                    "A DataTemplate with only item-dependent static helper functions must not opt into missing-item tracking (" + language + ").");
                if (language == CodeGenLanguage.CppWinRT)
                {
                    Assert.IsFalse(code.Contains("bool SetDataRoot("),
                        "A C++/WinRT DataTemplate with only item-dependent static helpers must keep the shared base SetDataRoot.");
                }
            }

            // On an ordinary template with only an item-dependent static helper, null DataContext
            // must neither initialize the template nor clear dataRoot on later null transitions.
            var bindings = CreateTemplateBindings(
                "x:DataType='dll:BindPathParserClass'",
                "dll:BindPathParserClass.FormatTitleStatic(StringProperty), Mode=TwoWay, BindBack=dll:BindPathParserClass.SetTextStatic",
                staticBinding: null);
            bindings.ChangeDataContext(null);
            Assert.AreEqual(0, bindings.StaticArgumentCalls);
            bindings.SetTag("before item");
            Assert.AreEqual(0, bindings.StaticBindBackCalls);

            object item = bindings.CreateItem("first");
            bindings.ChangeDataContext(item);
            Assert.AreEqual("Title: first", bindings.Tag);
            bindings.ChangeDataContext(null);
            bindings.SetTag("after null");
            Assert.AreEqual(1, bindings.StaticBindBackCalls,
                "A DataTemplate with only an item-dependent static helper must keep legacy null-DataContext behavior.");
        }

        [TestMethod]
        public void FunctionBinding_StaticFunctionInTemplate_CppWinRT()
        {
            string code = GenerateBindings(
                "<ContentControl><ContentControl.ContentTemplate><DataTemplate x:DataType='dll:BindPathParserClass'>" +
                "<TextBlock Text='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic()}' " +
                "Tag='{x:Bind dll:BindPathParserClass.FormatTitleStatic(StringProperty)}'/>" +
                "</DataTemplate></ContentControl.ContentTemplate></ContentControl>",
                CodeGenLanguage.CppWinRT);

            AssertGenerated(code, @"void SubscribeForDataContextChanged\([^\)]*\)\s+override");
            AssertGenerated(code, @"if \(!this->_hasDataRoot\)\s*\{\s*return false;");
        }

        [TestMethod]
        public void FunctionBinding_NonStaticScopesKeepLegacyRootValidity_CppWinRT()
        {
            // Static members on a page/control template do not make those scopes null-item
            // DataTemplates; ordinary item templates must also keep their existing lifecycle.
            foreach (string xaml in new[]
            {
                "<StackPanel><TextBlock Tag='{x:Bind StringProperty, Mode=TwoWay}'/>" +
                    "<TextBlock Text='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic()}'/></StackPanel>",
                "<ContentControl><ContentControl.ContentTemplate><DataTemplate x:DataType='dll:BindPathParserClass'>" +
                    "<TextBlock Tag='{x:Bind StringProperty, Mode=TwoWay}'/>" +
                    "</DataTemplate></ContentControl.ContentTemplate></ContentControl>",
                "<Button><Button.Template><ControlTemplate TargetType='Button'><StackPanel>" +
                    "<TextBlock Tag='{x:Bind Tag, Mode=TwoWay}'/>" +
                    "<TextBlock Text='{x:Bind dll:BindPathParserClass.GetTipOfTheDayStatic()}'/>" +
                    "</StackPanel></ControlTemplate></Button.Template></Button>"
            })
            {
                string code = GenerateBindings(xaml, CodeGenLanguage.CppWinRT);
                Assert.IsFalse(code.Contains("_hasDataRoot"),
                    "Root-validity state must be limited to DataTemplates with forward static bindings.");
                Assert.IsFalse(code.Contains("UpdateStaticBindings("),
                    "An unaffected scope must not gain null-item initialization.");
                Assert.IsFalse(code.Contains("void SubscribeForDataContextChanged("),
                    "An unaffected scope must not override SubscribeForDataContextChanged.");
            }
        }

        [TestMethod]
        public void FunctionBinding_UpdatesWhenArgumentIsNull()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind FormatTitle(StringProperty)}'/>", CodeGenLanguage.CSharp);

            // The function binding depends on StringProperty. A null value is a legitimate
            // argument rather than an unresolved path, so the update must not be skipped for it.
            AssertGenerated(code,
                @"private void Update_StringProperty\(global::System\.String obj, int phase\)\s*" +
                @"\{\s*this\.Update_M_FormatTitle_\d+\(phase\);\s*\}");
        }

        [TestMethod]
        public void FunctionBinding_UpdatesWhenArgumentIsNull_VisualBasic()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind FormatTitle(StringProperty)}'/>", CodeGenLanguage.VisualBasic);

            AssertGenerated(code,
                @"Private Sub Update_StringProperty\(obj As Global\.System\.String, phase As Integer\)\s*" +
                @"Me\.Update_M_FormatTitle_\d+\(phase\)\s*End Sub");
        }

        [TestMethod]
        public void FunctionBinding_UpdatesWhenArgumentIsNull_CppCX()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind FormatTitle(StringProperty)}'/>", CodeGenLanguage.Cpp);

            AssertGenerated(code,
                @"void Update_StringProperty\(::Platform::String\^ obj, int phase\)\s*\{\s*" +
                @"this->Update_M_FormatTitle_\d+\(phase\);\s*\}");
        }

        [TestMethod]
        public void FunctionBinding_UpdatesWhenArgumentIsNull_CppWinRT()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind FormatTitle(StringProperty)}'/>", CodeGenLanguage.CppWinRT);

            AssertGenerated(code,
                @"void Update_StringProperty\(::winrt::hstring obj, int32_t phase\)\s*\{\s*" +
                @"Update_M_FormatTitle_\d+\(phase\);\s*\}");
        }

        [TestMethod]
        public void FunctionBinding_KeepsNullCheckOnPathSteps()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind InnerClass.StringFunction()}'/>", CodeGenLanguage.CSharp);

            // Walking on to a child step still has to be skipped when the step itself is null.
            AssertGenerated(code,
                @"private void Update_\(global::LibManagedDll\.BindPathParserClass obj, int phase\)\s*" +
                @"\{\s*if \(obj != null\)");
        }

        [TestMethod]
        public void FunctionBinding_RetrievesInstanceWhenArgumentIsOutsideItsPath()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind InnerClass.Format(StringProperty)}'/>", CodeGenLanguage.CSharp);

            // StringProperty can schedule the binding while InnerClass is null, so the instance
            // has to be retrieved safely and the call made on it rather than on the path.
            AssertGenerated(code,
                @"private void Invoke_InnerClass_M_Format_\d+\(int phase\)\s*\{\s*" +
                @"global::System\.String p0;\s*" +
                @"if \(!TryGet_StringProperty\(out p0\)\) \{ return; \}\s*" +
                @"global::LibManagedDll\.AnotherClassForPathing instance;\s*" +
                @"if \(!TryGet_InnerClass\(out instance\) \|\| instance == null\) \{ return; \}\s*" +
                @"global::System\.String result = instance\.Format\(p0\);");
        }

        [TestMethod]
        public void FunctionBinding_RetrievesInstanceWhenArgumentIsOutsideItsPath_CppCX()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind InnerClass.Format(StringProperty)}'/>", CodeGenLanguage.Cpp);

            AssertGenerated(code,
                @"::LibManagedDll::AnotherClassForPathing\^ instance;\s*" +
                @"if \(!TryGet_InnerClass\(instance\) \|\| instance == nullptr\) \{ return; \}\s*" +
                @"::Platform::String\^ result = instance->Format\(p0\);");
        }

        [TestMethod]
        public void FunctionBinding_RetrievesInstanceWhenArgumentIsOutsideItsPath_CppWinRT()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind InnerClass.Format(StringProperty)}'/>", CodeGenLanguage.CppWinRT);

            AssertGenerated(code,
                @"::winrt::LibManagedDll::AnotherClassForPathing instance = nullptr;\s*" +
                @"if \(!TryGet_InnerClass\(instance\) \|\| !instance\) \{ return; \}\s*" +
                @"::winrt::hstring result = instance\.Format\(p0\);");
        }

        [TestMethod]
        public void FunctionBinding_DoesNotRetrieveInstanceWhenArgumentIsUnderIt()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind FormatTitle(StringProperty)}'/>", CodeGenLanguage.CSharp);

            // StringProperty sits under the data root the function is invoked on, so it can only
            // schedule the binding while that root is non null and no retrieval is needed.
            AssertGenerated(code,
                @"private void Invoke_M_FormatTitle_\d+\(int phase\)\s*\{\s*" +
                @"global::System\.String p0;\s*" +
                @"if \(!TryGet_StringProperty\(out p0\)\) \{ return; \}\s*" +
                @"global::System\.String result = this\.dataRoot\.FormatTitle\(p0\);");
        }

        /// <summary>
        /// A path that starts at a named element inside a template is rooted at the element root, a
        /// synthetic step standing in for the namescope rather than for a value, so it has to be
        /// read straight off the bindings class instead of being walked to through that root.
        /// </summary>
        private const string NamedElementTemplate = @"
            <ContentControl>
                <ContentControl.ContentTemplate>
                    <DataTemplate x:DataType='dll:BindPathParserClass'>
                        <Grid>
                            <dll:NamedElementForPathing x:Name='helper'/>
                            {0}
                        </Grid>
                    </DataTemplate>
                </ContentControl.ContentTemplate>
            </ContentControl>";

        [TestMethod]
        public void FunctionBinding_RetrievesNamedElementInstanceInTemplate()
        {
            string code = GenerateBindings(
                String.Format(NamedElementTemplate, "<TextBlock Text='{x:Bind helper.Format(StringProperty)}'/>"),
                CodeGenLanguage.CSharp);

            AssertGenerated(code,
                @"private bool TryGet_helper\(out global::LibManagedDll\.NamedElementForPathing val\)\s*\{\s*" +
                @"val = this\.obj\d+;\s*return true;\s*\}");
        }

        [TestMethod]
        public void FunctionBinding_RetrievesNamedElementInstanceInTemplate_VisualBasic()
        {
            string code = GenerateBindings(
                String.Format(NamedElementTemplate, "<TextBlock Text='{x:Bind helper.Format(StringProperty)}'/>"),
                CodeGenLanguage.VisualBasic);

            AssertGenerated(code,
                @"Private Function TryGet_helper\(<Global\.System\.Runtime\.InteropServices\.Out\(\)> ByRef val As " +
                @"Global\.LibManagedDll\.NamedElementForPathing\) As Boolean\s*" +
                @"val = Me\.obj\d+\s*Return True\s*End Function");
        }

        [TestMethod]
        public void FunctionBinding_RetrievesNamedElementInstanceInTemplate_CppCX()
        {
            string code = GenerateBindings(
                String.Format(NamedElementTemplate, "<TextBlock Text='{x:Bind helper.Format(StringProperty)}'/>"),
                CodeGenLanguage.Cpp);

            AssertGenerated(code,
                @"bool TryGet_helper\(::LibManagedDll::NamedElementForPathing\^& val\)\s*\{\s*" +
                @"val = this->obj\d+;\s*return true;\s*\}");
        }

        [TestMethod]
        public void FunctionBinding_RetrievesNamedElementInstanceInTemplate_CppWinRT()
        {
            string code = GenerateBindings(
                String.Format(NamedElementTemplate, "<TextBlock Text='{x:Bind helper.Format(StringProperty)}'/>"),
                CodeGenLanguage.CppWinRT);

            // The element root has no expression of its own, so reaching the field through it used
            // to produce a stray leading '.' and an accessor call on what is a plain field.
            AssertGenerated(code,
                @"bool TryGet_helper\(::winrt::LibManagedDll::NamedElementForPathing& val\)\s*\{\s*" +
                @"val = obj\d+;\s*return true;\s*\}");
        }

        /// <summary>
        /// The same expression backs the reverse assignment of a two way binding, which reaches a
        /// named element in a template without any function binding being involved.
        /// </summary>
        [TestMethod]
        public void TwoWayBinding_AssignsThroughNamedElementInTemplate_CppWinRT()
        {
            string code = GenerateBindings(
                String.Format(NamedElementTemplate, "<TextBox Text='{x:Bind helper.Value, Mode=TwoWay}'/>"),
                CodeGenLanguage.CppWinRT);

            AssertGenerated(code, @"if \(obj\d+ != nullptr\)");
            AssertGenerated(code, @"obj\d+\.Value\(obj\d+\.Text\(\)\);");
        }

        [TestMethod]
        public void FunctionBinding_RetrievesNamedElementArgumentInTemplate()
        {
            string code = GenerateBindings(
                String.Format(NamedElementTemplate, "<TextBlock Text='{x:Bind FormatTitle(helper.Value)}'/>"),
                CodeGenLanguage.CSharp);

            // The step for the named element itself is read directly, and the step below it is
            // walked to through that one as usual.
            AssertGenerated(code,
                @"private bool TryGet_helper\(out global::LibManagedDll\.NamedElementForPathing val\)\s*\{\s*" +
                @"val = this\.obj\d+;\s*return true;\s*\}");
            AssertGenerated(code,
                @"private bool TryGet_helper_Value\(out global::System\.String val\)\s*\{\s*" +
                @"global::LibManagedDll\.NamedElementForPathing obj;\s*" +
                @"if \(TryGet_helper\(out obj\) && obj != null\)");
        }

        /// <summary>
        /// A named element argument is rooted at the element root rather than at the data root, so
        /// it can schedule the binding while the data root the function is invoked on is still
        /// null. The two roots are distinct steps that share an empty code name.
        /// </summary>
        [TestMethod]
        public void FunctionBinding_RetrievesDataRootForNamedElementArgumentInTemplate()
        {
            string code = GenerateBindings(
                String.Format(NamedElementTemplate, "<TextBlock Text='{x:Bind FormatTitle(helper.Value)}'/>"),
                CodeGenLanguage.CSharp);

            AssertGenerated(code,
                @"global::LibManagedDll\.BindPathParserClass instance;\s*" +
                @"if \(!TryGet_\(out instance\) \|\| instance == null\) \{ return; \}\s*" +
                @"global::System\.String result = instance\.FormatTitle\(p0\);");
        }

        /// <summary>
        /// A function whose argument is the very step it is invoked on is still scheduled by that
        /// step becoming null, so the instance has to be retrieved even though the argument and the
        /// instance share a path.
        /// </summary>
        [TestMethod]
        public void FunctionBinding_RetrievesInstanceWhenArgumentIsTheInstance()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind InnerClass.Describe(InnerClass)}'/>", CodeGenLanguage.CSharp);

            AssertGenerated(code,
                @"global::LibManagedDll\.AnotherClassForPathing instance;\s*" +
                @"if \(!TryGet_InnerClass\(out instance\) \|\| instance == null\) \{ return; \}\s*" +
                @"global::System\.String result = instance\.Describe\(p0\);");
        }
    }
}
