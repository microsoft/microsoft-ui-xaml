// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text.RegularExpressions;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.VisualStudio.TestTools.UnitTesting;
using Win8Xaml.CompilerProxies;

namespace UnitTests
{
    [TestClass]
    public class TwoWayBindingReentrancyTests
    {
        private TestHelper _testHelper;

        [TestInitialize]
        public void TestInitialize()
        {
            _testHelper = new TestHelper();
        }

        private string GeneratePageCode(string innerXaml, CodeGenLanguage language)
        {
            string page = $@"
<Page x:Class='LibManagedDll.TwoWayEnumBindingPage'
    xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
    xmlns:dll='using:LibManagedDll'>
    {innerXaml}
</Page>";

            var context = new CodeGeneratorProjectContext(new Version(KnownVersions.Latest), "TwoWayBindingReentrancy");
            DirectUISchemaContext schema = _testHelper.LoadSchema(SchemaMode.ManagedRuntime | SchemaMode.LoadUserDll);
            List<FileNameAndContentPair> pairs = _testHelper.GenerateCodeBehind(
                context, new List<string> { page }, schema, language);

            Assert.AreEqual(1, pairs.Count);
            return pairs[0].Contents;
        }

        private static void AssertGenerated(string code, string pattern)
        {
            Assert.IsTrue(Regex.IsMatch(code, pattern, RegexOptions.Singleline),
                $"Generated code did not match '{pattern}':{Environment.NewLine}{code}");
        }

        private static Assembly CompileGeneratedCSharpWithStubs(string generatedCode, string harnessCode)
        {
            // Minimal in-memory stubs reproducing WinUI's documented DP behavior where boxed enum/struct
            // assignments trigger RegisterPropertyChangedCallback even when the underlying value is unchanged.
            const string runtimeStubs = @"
using System;
using System.Collections.Generic;

namespace WinRT
{
    public static class CastExtensions
    {
        public static T As<T>(object value) => (T)value;
    }
}

namespace Microsoft.UI.Xaml
{
    public sealed class DependencyProperty
    {
        public string Name { get; }
        public DependencyProperty(string name) { Name = name; }
    }

    public delegate void DependencyPropertyChangedCallback(DependencyObject sender, DependencyProperty dp);

    public class DependencyObject
    {
        private readonly Dictionary<DependencyProperty, object> _values = new Dictionary<DependencyProperty, object>();
        private readonly Dictionary<DependencyProperty, List<KeyValuePair<long, DependencyPropertyChangedCallback>>> _callbacks =
            new Dictionary<DependencyProperty, List<KeyValuePair<long, DependencyPropertyChangedCallback>>>();
        private long _nextToken = 1;
        public static int RecursionDepth = 0;
        public static int MaxAllowedDepth = 10;

        public Action<DependencyProperty, object> OnPropertyChangedHook;
        public Func<DependencyProperty, object, bool> ThrowOnSet;

        public object GetValue(DependencyProperty dp)
        {
            return _values.TryGetValue(dp, out var val) ? val : null;
        }

        public void SetValue(DependencyProperty dp, object value)
        {
            if (ThrowOnSet != null && ThrowOnSet(dp, value))
            {
                throw new InvalidOperationException(""Simulated setter failure"");
            }

            // Mirror WinUI's CValue / PropertyValue::AreEqual semantics: built-in primitives
            // (string, int, double, bool) compare by value and skip duplicate notifications,
            // whereas app-defined enums/structs box as PropertyType_OtherType and always notify.
            bool hasOld = _values.TryGetValue(dp, out var oldVal);
            bool isAppEnumOrStruct = (value != null && value.GetType().IsEnum) || (oldVal != null && oldVal.GetType().IsEnum);
            _values[dp] = value;

            if (hasOld && !isAppEnumOrStruct && Equals(oldVal, value))
            {
                return;
            }

            if (++RecursionDepth > MaxAllowedDepth)
            {
                throw new InvalidOperationException(""Unbounded two-way x:Bind recursion detected."");
            }

            try
            {
                OnPropertyChangedHook?.Invoke(dp, value);
                if (_callbacks.TryGetValue(dp, out var list))
                {
                    foreach (var entry in list.ToArray())
                    {
                        entry.Value(this, dp);
                    }
                }
            }
            finally
            {
                RecursionDepth--;
            }
        }

        public long RegisterPropertyChangedCallback(DependencyProperty dp, DependencyPropertyChangedCallback callback)
        {
            if (!_callbacks.TryGetValue(dp, out var list))
            {
                list = new List<KeyValuePair<long, DependencyPropertyChangedCallback>>();
                _callbacks[dp] = list;
            }
            long token = _nextToken++;
            list.Add(new KeyValuePair<long, DependencyPropertyChangedCallback>(token, callback));
            return token;
        }

        public void UnregisterPropertyChangedCallback(DependencyProperty dp, long token)
        {
            if (_callbacks.TryGetValue(dp, out var list))
            {
                list.RemoveAll(kvp => kvp.Key == token);
            }
        }
    }

    public class RoutedEventArgs { }
    public class WindowActivatedEventArgs { }
    public delegate void RoutedEventHandler(object sender, RoutedEventArgs e);

    public class DataContextChangedEventArgs
    {
        public object NewValue { get; set; }
    }

    public class ResourceDictionary : Dictionary<object, object> { }

    public class Application
    {
        public static Application Current { get; } = new Application();
        public ResourceDictionary Resources { get; } = new ResourceDictionary();
        public static void LoadComponent(object component, Uri uri, Microsoft.UI.Xaml.Controls.Primitives.ComponentResourceLocation loc) { }
    }

    public class FrameworkElement : DependencyObject
    {
        public object DataContext { get; set; }
        public ResourceDictionary Resources { get; } = new ResourceDictionary();
        public event Action<FrameworkElement, object> Loading;
        public event Action<FrameworkElement, DataContextChangedEventArgs> DataContextChanged;
        public event RoutedEventHandler LostFocus;
        public void RaiseLoading() => Loading?.Invoke(this, null);
        public void RaiseLostFocus() => LostFocus?.Invoke(this, new RoutedEventArgs());
    }

    public interface IDataTemplateExtension
    {
        bool ProcessBinding(uint phase);
        int ProcessBindings(Microsoft.UI.Xaml.Controls.ContainerContentChangingEventArgs args);
        void ResetTemplate();
    }

    public class DataTemplate
    {
        public static void SetExtensionInstance(FrameworkElement element, IDataTemplateExtension instance) { }
    }
}

namespace Microsoft.UI.Xaml.Markup
{
    public interface IComponentConnector
    {
        void Connect(int connectionId, object target);
        IComponentConnector GetBindingConnector(int connectionId, object target);
    }

    public interface IDataTemplateComponent
    {
        void ProcessBindings(object item, int itemIndex, int phase, out int nextPhase);
        void Recycle();
    }

    public interface IXamlBindScopeDiagnostics
    {
        void Disable(int lineNumber, int columnNumber);
    }

    public static class XamlBindingHelper
    {
        public static void SetDataTemplateComponent(Microsoft.UI.Xaml.DependencyObject element, IDataTemplateComponent value) { }
        public static void SuspendRendering(Microsoft.UI.Xaml.UIElement target) { }
        public static void ResumeRendering(Microsoft.UI.Xaml.UIElement target) { }
        public static object ConvertValue(Type type, object value) => value;
    }
}

namespace Microsoft.UI.Xaml
{
    public class UIElement : FrameworkElement { }
}

namespace Microsoft.UI.Xaml.Data
{
    public interface IValueConverter
    {
        object Convert(object value, Type targetType, object parameter, string language);
        object ConvertBack(object value, Type targetType, object parameter, string language);
    }
}

namespace Microsoft.UI.Xaml.Controls
{
    public class ContainerContentChangingEventArgs
    {
        public object Item { get; set; }
        public int ItemIndex { get; set; }
        public uint Phase { get; set; }
    }

    public class ContentControl : Microsoft.UI.Xaml.FrameworkElement
    {
        public static readonly Microsoft.UI.Xaml.DependencyProperty ContentProperty = new Microsoft.UI.Xaml.DependencyProperty(""Content"");
        public int ContentSetCount { get; private set; }
        public object Content
        {
            get => GetValue(ContentProperty);
            set
            {
                ContentSetCount++;
                SetValue(ContentProperty, value);
            }
        }
    }

    public class Page : ContentControl { }
    public class StackPanel : Microsoft.UI.Xaml.FrameworkElement { }
    public class Grid : Microsoft.UI.Xaml.FrameworkElement { }

    public class TextBox : Microsoft.UI.Xaml.FrameworkElement
    {
        public static readonly Microsoft.UI.Xaml.DependencyProperty TextProperty = new Microsoft.UI.Xaml.DependencyProperty(""Text"");
        public int TextSetCount { get; private set; }
        public string Text
        {
            get => (string)GetValue(TextProperty) ?? string.Empty;
            set
            {
                TextSetCount++;
                SetValue(TextProperty, value);
            }
        }
    }

    public class ComboBox : Primitives.Selector { }

    public class Slider : Primitives.RangeBase { }
}

namespace Microsoft.UI.Xaml.Controls.Primitives
{
    public enum ComponentResourceLocation { Application, Nested }

    public class RangeBase : Microsoft.UI.Xaml.FrameworkElement
    {
        public static readonly Microsoft.UI.Xaml.DependencyProperty ValueProperty = new Microsoft.UI.Xaml.DependencyProperty(""Value"");
        public double Minimum { get; set; }
        public double Maximum { get; set; } = 100.0;
        public double Value
        {
            get => GetValue(ValueProperty) is double d ? d : 0.0;
            set
            {
                // Mirrors CRangeBase::SetValue synchronous coercion.
                double coerced = value < Minimum ? Minimum : (value > Maximum ? Maximum : value);
                SetValue(ValueProperty, coerced);
            }
        }
    }

    public class Selector : Microsoft.UI.Xaml.FrameworkElement
    {
        public static readonly Microsoft.UI.Xaml.DependencyProperty SelectedItemProperty = new Microsoft.UI.Xaml.DependencyProperty(""SelectedItem"");
        public int SelectedItemSetCount { get; private set; }
        public int SelectionChangedCount { get; private set; }
        public event Action<Selector, object> SelectionChanged;
        public object SelectedItem
        {
            get => GetValue(SelectedItemProperty);
            set
            {
                SelectedItemSetCount++;
                SelectionChangedCount++;
                SetValue(SelectedItemProperty, value);
                SelectionChanged?.Invoke(this, value);
            }
        }
    }
}

namespace LibManagedDll
{
    public enum MyEnum
    {
        MyEnum1,
        MyEnum2,
        MyEnum7
    }

    public partial class TwoWayEnumBindingPage : Microsoft.UI.Xaml.Controls.Page
    {
        private bool _contentLoaded;
        private interface ITwoWayEnumBindingPage_Bindings
        {
            void Initialize();
            void Update();
            void StopTracking();
            void DisconnectUnloadedObject(int connectionId);
        }
        private ITwoWayEnumBindingPage_Bindings Bindings;

        public static readonly Microsoft.UI.Xaml.DependencyProperty SelectedEnumProperty =
            new Microsoft.UI.Xaml.DependencyProperty(""SelectedEnum"");
        public static readonly Microsoft.UI.Xaml.DependencyProperty PeerEnumProperty =
            new Microsoft.UI.Xaml.DependencyProperty(""PeerEnum"");
        public static readonly Microsoft.UI.Xaml.DependencyProperty CodeProperty =
            new Microsoft.UI.Xaml.DependencyProperty(""Code"");
        public static readonly Microsoft.UI.Xaml.DependencyProperty AmountProperty =
            new Microsoft.UI.Xaml.DependencyProperty(""Amount"");
        public static readonly Microsoft.UI.Xaml.DependencyProperty SliderValueProperty =
            new Microsoft.UI.Xaml.DependencyProperty(""SliderValue"");

        public int SelectedEnumSetCount { get; private set; }
        public int PeerEnumSetCount { get; private set; }
        public Func<string, string> NormalizeCode;
        public bool CallBindingsUpdateInSelectedEnumSetter;

        public MyEnum SelectedEnum
        {
            get => GetValue(SelectedEnumProperty) is MyEnum v ? v : MyEnum.MyEnum1;
            set
            {
                SelectedEnumSetCount++;
                SetValue(SelectedEnumProperty, value);
                if (CallBindingsUpdateInSelectedEnumSetter)
                {
                    CallBindingsUpdateInSelectedEnumSetter = false;
                    Bindings?.Update();
                }
            }
        }

        public MyEnum PeerEnum
        {
            get => GetValue(PeerEnumProperty) is MyEnum v ? v : MyEnum.MyEnum1;
            set
            {
                PeerEnumSetCount++;
                SetValue(PeerEnumProperty, value);
            }
        }

        public string Code
        {
            get => (string)GetValue(CodeProperty) ?? string.Empty;
            set
            {
                string normalized = NormalizeCode != null ? NormalizeCode(value) : value;
                SetValue(CodeProperty, normalized);
            }
        }

        public int Amount
        {
            get => GetValue(AmountProperty) is int v ? v : 0;
            set => SetValue(AmountProperty, value);
        }

        public double SliderValue
        {
            get => GetValue(SliderValueProperty) is double d ? d : 50.0;
            set => SetValue(SliderValueProperty, value);
        }

        public string FormatAmount(int amount) => $""${amount}.00"";

        public void ParseAmount(string text)
        {
            if (int.TryParse(text, out int parsed))
            {
                Amount = parsed;
            }
        }
    }
}";

            var trees = new[]
            {
                CSharpSyntaxTree.ParseText(runtimeStubs),
                CSharpSyntaxTree.ParseText(generatedCode),
                CSharpSyntaxTree.ParseText(harnessCode),
            };

            var references = new List<MetadataReference>
            {
                MetadataReference.CreateFromFile(typeof(object).Assembly.Location),
                MetadataReference.CreateFromFile(typeof(Uri).Assembly.Location),
                MetadataReference.CreateFromFile(typeof(Enumerable).Assembly.Location),
            };

            var compilation = CSharpCompilation.Create(
                "TwoWayReentrancyTest_" + Guid.NewGuid().ToString("N"),
                trees,
                references,
                new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary));

            using (var ms = new MemoryStream())
            {
                var emitResult = compilation.Emit(ms);
                if (!emitResult.Success)
                {
                    string diagnostics = string.Join(Environment.NewLine,
                        emitResult.Diagnostics.Where(d => d.Severity == DiagnosticSeverity.Error).Select(d => d.ToString()));
                    Assert.Fail($"Failed to compile generated C# binding code:{Environment.NewLine}{diagnostics}{Environment.NewLine}--- Generated Code ---{Environment.NewLine}{generatedCode}");
                }

                return Assembly.Load(ms.ToArray());
            }
        }

        private static void RunCompiledScenario(string innerXaml, string scenarioBody)
        {
            string generated = GenerateForScenario(innerXaml);
            string harness = $@"
using System;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using LibManagedDll;

public static class Harness
{{
    public static void Run()
    {{
        DependencyObject.RecursionDepth = 0;
        {scenarioBody}
    }}
}}";
            Assembly asm = CompileGeneratedCSharpWithStubs(generated, harness);
            MethodInfo runMethod = asm.GetType("Harness").GetMethod("Run");
            try
            {
                runMethod.Invoke(null, null);
            }
            catch (TargetInvocationException ex)
            {
                throw ex.InnerException ?? ex;
            }
        }

        private static string GenerateForScenario(string innerXaml)
        {
            var helper = new TwoWayBindingReentrancyTests { _testHelper = new TestHelper() };
            return helper.GeneratePageCode(innerXaml, CodeGenLanguage.CSharp);
        }

        [TestMethod]
        public void TwoWayEnumDP_ComboBoxSelectedItem_TargetChangeDoesNotRecurse()
        {
            RunCompiledScenario(
                "<ComboBox SelectedItem='{x:Bind SelectedEnum, Mode=TwoWay}'/>",
                @"
                var page = new TwoWayEnumBindingPage();
                var combo = new ComboBox();
                var bindings = ((IComponentConnector)page).GetBindingConnector(1, page);
                bindings.Connect(2, combo);
                page.RaiseLoading();

                int setsBefore = combo.SelectedItemSetCount;

                combo.SelectedItem = MyEnum.MyEnum2;

                if (page.SelectedEnum != MyEnum.MyEnum2)
                    throw new Exception($""Expected SelectedEnum=MyEnum2, got {page.SelectedEnum}"");
                if (!Equals(combo.SelectedItem, MyEnum.MyEnum2))
                    throw new Exception($""Expected SelectedItem=MyEnum2, got {combo.SelectedItem}"");
                if (page.SelectedEnumSetCount != 1)
                    throw new Exception($""Expected 1 source set (no reverse re-entry), got {page.SelectedEnumSetCount}"");
                if (combo.SelectedItemSetCount - setsBefore > 2)
                    throw new Exception($""Expected bounded target writes (<=2), got {combo.SelectedItemSetCount - setsBefore}"");");
        }

        [TestMethod]
        public void TwoWayEnumDP_ComboBoxSelectedItem_SourceChangeDoesNotRecurse()
        {
            RunCompiledScenario(
                "<ComboBox SelectedItem='{x:Bind SelectedEnum, Mode=TwoWay}'/>",
                @"
                var page = new TwoWayEnumBindingPage();
                var combo = new ComboBox();
                var bindings = ((IComponentConnector)page).GetBindingConnector(1, page);
                bindings.Connect(2, combo);
                page.RaiseLoading();

                int targetSetsBefore = combo.SelectedItemSetCount;

                page.SelectedEnum = MyEnum.MyEnum7;

                if (!Equals(combo.SelectedItem, MyEnum.MyEnum7))
                    throw new Exception($""Expected SelectedItem=MyEnum7, got {combo.SelectedItem}"");
                if (page.SelectedEnum != MyEnum.MyEnum7)
                    throw new Exception($""Expected SelectedEnum=MyEnum7, got {page.SelectedEnum}"");
                if (page.SelectedEnumSetCount > 2)
                    throw new Exception($""Expected bounded source writes (<=2), got {page.SelectedEnumSetCount} sets"");
                if (combo.SelectedItemSetCount - targetSetsBefore > 2)
                    throw new Exception($""Expected bounded target writes (<=2), got {combo.SelectedItemSetCount - targetSetsBefore}"");");
        }

        [TestMethod]
        public void TwoWayEnumDP_SiblingBindingsStillUpdate()
        {
            RunCompiledScenario(
                @"<StackPanel>
                    <ComboBox SelectedItem='{x:Bind SelectedEnum, Mode=TwoWay}'/>
                    <ComboBox SelectedItem='{x:Bind SelectedEnum, Mode=TwoWay}'/>
                    <ContentControl Content='{x:Bind SelectedEnum, Mode=OneWay}'/>
                  </StackPanel>",
                @"
                var page = new TwoWayEnumBindingPage();
                var combo1 = new ComboBox();
                var combo2 = new ComboBox();
                var oneWay = new ContentControl();
                var bindings = ((IComponentConnector)page).GetBindingConnector(1, page);
                bindings.Connect(2, combo1);
                bindings.Connect(3, combo2);
                bindings.Connect(4, oneWay);
                page.RaiseLoading();

                combo1.SelectedItem = MyEnum.MyEnum2;

                if (page.SelectedEnum != MyEnum.MyEnum2)
                    throw new Exception($""Expected SelectedEnum=MyEnum2, got {page.SelectedEnum}"");
                if (!Equals(combo2.SelectedItem, MyEnum.MyEnum2))
                    throw new Exception($""Expected sibling TwoWay ComboBox=MyEnum2, got {combo2.SelectedItem}"");
                if (!Equals(oneWay.Content, MyEnum.MyEnum2))
                    throw new Exception($""Expected sibling OneWay ContentControl=MyEnum2, got {oneWay.Content}"");");
        }

        [TestMethod]
        public void TwoWayEnumDP_SourceNormalizationStillUpdatesTarget()
        {
            RunCompiledScenario(
                "<TextBox Text='{x:Bind Code, Mode=TwoWay, UpdateSourceTrigger=PropertyChanged}'/>",
                @"
                var page = new TwoWayEnumBindingPage();
                page.NormalizeCode = s => new string(System.Linq.Enumerable.ToArray(System.Linq.Enumerable.Where(s ?? string.Empty, char.IsDigit)));
                var tb = new TextBox();
                var bindings = ((IComponentConnector)page).GetBindingConnector(1, page);
                bindings.Connect(2, tb);
                page.RaiseLoading();

                tb.Text = ""12a"";

                if (page.Code != ""12"")
                    throw new Exception($""Expected normalized source Code='12', got '{page.Code}'"");
                if (tb.Text != ""12"")
                    throw new Exception($""Expected normalized value to propagate back to TextBox.Text='12', got '{tb.Text}'"");");
        }

        [TestMethod]
        public void TwoWayEnumDP_BindBackFormattingStillUpdatesTarget()
        {
            RunCompiledScenario(
                "<TextBox Text='{x:Bind FormatAmount(Amount), BindBack=ParseAmount, Mode=TwoWay}'/>",
                @"
                var page = new TwoWayEnumBindingPage();
                var tb = new TextBox();
                var bindings = ((IComponentConnector)page).GetBindingConnector(1, page);
                bindings.Connect(2, tb);
                page.RaiseLoading();

                tb.Text = ""5"";
                tb.RaiseLostFocus();

                if (page.Amount != 5)
                    throw new Exception($""Expected Amount=5, got {page.Amount}"");
                if (tb.Text != ""$5.00"")
                    throw new Exception($""Expected BindBack formatted value '$5.00' to propagate to TextBox.Text, got '{tb.Text}'"");");
        }

        [TestMethod]
        public void TwoWayEnumDP_SetterCallingBindingsUpdateStillUpdatesTarget()
        {
            RunCompiledScenario(
                "<ComboBox SelectedItem='{x:Bind SelectedEnum, Mode=TwoWay}'/>",
                @"
                var page = new TwoWayEnumBindingPage();
                var combo = new ComboBox();
                var bindings = ((IComponentConnector)page).GetBindingConnector(1, page);
                bindings.Connect(2, combo);
                page.RaiseLoading();

                page.CallBindingsUpdateInSelectedEnumSetter = true;
                combo.SelectedItem = MyEnum.MyEnum2;

                if (page.SelectedEnum != MyEnum.MyEnum2 || !Equals(combo.SelectedItem, MyEnum.MyEnum2))
                    throw new Exception(""Bindings.Update() in setter failed to keep source and target synchronized"");
                if (page.SelectedEnumSetCount != 1)
                    throw new Exception($""Expected 1 source set, got {page.SelectedEnumSetCount}"");");
        }

        [TestMethod]
        public void TwoWayEnumDP_CrossPropertyCycleDoesNotRecurse()
        {
            RunCompiledScenario(
                @"<StackPanel>
                    <ComboBox SelectedItem='{x:Bind SelectedEnum, Mode=TwoWay}'/>
                    <ComboBox SelectedItem='{x:Bind PeerEnum, Mode=TwoWay}'/>
                  </StackPanel>",
                @"
                var page = new TwoWayEnumBindingPage();
                bool syncing = false;
                page.OnPropertyChangedHook = (dp, val) =>
                {
                    if (syncing) return;
                    syncing = true;
                    try
                    {
                        if (dp == TwoWayEnumBindingPage.SelectedEnumProperty)
                            page.PeerEnum = (MyEnum)val;
                        else if (dp == TwoWayEnumBindingPage.PeerEnumProperty)
                            page.SelectedEnum = (MyEnum)val;
                    }
                    finally { syncing = false; }
                };

                var combo1 = new ComboBox();
                var combo2 = new ComboBox();
                var bindings = ((IComponentConnector)page).GetBindingConnector(1, page);
                bindings.Connect(2, combo1);
                bindings.Connect(3, combo2);
                page.RaiseLoading();

                combo1.SelectedItem = MyEnum.MyEnum7;

                if (page.SelectedEnum != MyEnum.MyEnum7 || page.PeerEnum != MyEnum.MyEnum7)
                    throw new Exception($""Expected both DPs=MyEnum7, got {page.SelectedEnum} and {page.PeerEnum}"");
                if (!Equals(combo2.SelectedItem, MyEnum.MyEnum7))
                    throw new Exception($""Expected combo2.SelectedItem=MyEnum7, got {combo2.SelectedItem}"");");
        }

        [TestMethod]
        public void TwoWayEnumDP_GuardResetsAfterSetterException()
        {
            RunCompiledScenario(
                "<ComboBox SelectedItem='{x:Bind SelectedEnum, Mode=TwoWay}'/>",
                @"
                var page = new TwoWayEnumBindingPage();
                var combo = new ComboBox();
                var bindings = ((IComponentConnector)page).GetBindingConnector(1, page);
                bindings.Connect(2, combo);
                page.RaiseLoading();

                // 1. Exception during reverse update (target -> source) must clear guard.
                bool failSource = true;
                page.ThrowOnSet = (dp, val) => dp == TwoWayEnumBindingPage.SelectedEnumProperty && failSource;
                bool threw = false;
                try { combo.SelectedItem = MyEnum.MyEnum2; }
                catch (InvalidOperationException) { threw = true; }
                if (!threw) throw new Exception(""Expected source setter exception"");

                failSource = false;
                combo.SelectedItem = MyEnum.MyEnum7;
                if (page.SelectedEnum != MyEnum.MyEnum7)
                    throw new Exception(""Guard remained stuck after reverse setter exception"");

                // 2. Exception during forward target update must not leave the binding wedged.
                bool failTarget = true;
                combo.ThrowOnSet = (dp, val) => dp == Microsoft.UI.Xaml.Controls.Primitives.Selector.SelectedItemProperty && failTarget;
                threw = false;
                try { page.SelectedEnum = MyEnum.MyEnum1; }
                catch (InvalidOperationException) { threw = true; }
                if (!threw) throw new Exception(""Expected target setter exception"");

                failTarget = false;
                page.SelectedEnum = MyEnum.MyEnum2;
                if (!Equals(combo.SelectedItem, MyEnum.MyEnum2))
                    throw new Exception(""Guard remained stuck after forward setter exception"");");
        }

        [TestMethod]
        public void TwoWayBinding_TargetCoercionStillPropagatesToSource()
        {
            RunCompiledScenario(
                "<Slider Value='{x:Bind SliderValue, Mode=TwoWay}'/>",
                @"
                var page = new TwoWayEnumBindingPage();
                var slider = new Slider { Minimum = 20.0, Maximum = 100.0 };
                var bindings = ((IComponentConnector)page).GetBindingConnector(1, page);
                bindings.Connect(2, slider);
                page.RaiseLoading();

                // Setting source below Minimum triggers synchronous RangeBase coercion to 20.0,
                // which must still propagate back to the source property.
                page.SliderValue = 5.0;

                if (slider.Value != 20.0)
                    throw new Exception($""Expected Slider.Value=20.0, got {slider.Value}"");
                if (page.SliderValue != 20.0)
                    throw new Exception($""Expected coerced value 20.0 to propagate back to source, got {page.SliderValue}"");");
        }

        [TestMethod]
        public void TwoWayBinding_NestedForwardUpdateInSelectionChangedStillApplies()
        {
            RunCompiledScenario(
                "<ComboBox SelectedItem='{x:Bind SelectedEnum, Mode=TwoWay}'/>",
                @"
                var page = new TwoWayEnumBindingPage();
                var combo = new ComboBox();
                var bindings = ((IComponentConnector)page).GetBindingConnector(1, page);
                bindings.Connect(2, combo);
                page.RaiseLoading();

                // SelectionChanged handler rejects MyEnum2 and redirects source to MyEnum7 synchronously.
                combo.SelectionChanged += (s, val) =>
                {
                    if (Equals(val, MyEnum.MyEnum2) && page.SelectedEnum != MyEnum.MyEnum7)
                    {
                        page.SelectedEnum = MyEnum.MyEnum7;
                    }
                };

                page.SelectedEnum = MyEnum.MyEnum2;

                if (page.SelectedEnum != MyEnum.MyEnum7)
                    throw new Exception($""Expected SelectedEnum=MyEnum7, got {page.SelectedEnum}"");
                if (!Equals(combo.SelectedItem, MyEnum.MyEnum7))
                    throw new Exception($""Expected nested forward update to set ComboBox.SelectedItem=MyEnum7, got {combo.SelectedItem}"");");
        }

        [TestMethod]
        public void TwoWayEnumDP_DataTemplateProcessBindings_DoesNotRecurse()
        {
            RunCompiledScenario(
                @"<ContentControl>
                    <ContentControl.ContentTemplate>
                        <DataTemplate x:DataType='dll:TwoWayEnumBindingPage'>
                            <Grid>
                                <ComboBox SelectedItem='{x:Bind SelectedEnum, Mode=TwoWay}'/>
                            </Grid>
                        </DataTemplate>
                    </ContentControl.ContentTemplate>
                  </ContentControl>",
                @"
                var page = new TwoWayEnumBindingPage();
                var item = new TwoWayEnumBindingPage();
                item.SelectedEnum = MyEnum.MyEnum7;

                var rootGrid = new Grid();
                var combo = new ComboBox();
                var connector = ((IComponentConnector)page).GetBindingConnector(3, rootGrid);
                connector.Connect(3, rootGrid);
                connector.Connect(4, combo);
                var dtc = (IDataTemplateComponent)connector;
                dtc.ProcessBindings(item, 0, 0, out int nextPhase);

                if (!Equals(combo.SelectedItem, MyEnum.MyEnum7))
                    throw new Exception($""Expected template ComboBox=MyEnum7, got {combo.SelectedItem}"");
                if (item.SelectedEnum != MyEnum.MyEnum7)
                    throw new Exception($""Expected item.SelectedEnum=MyEnum7, got {item.SelectedEnum}"");");
        }

        [TestMethod]
        public void TwoWayBinding_EmitsReentrancyGuard_CSharp()
        {
            string code = GeneratePageCode(
                "<ComboBox SelectedItem='{x:Bind SelectedEnum, Mode=TwoWay}'/>",
                CodeGenLanguage.CSharp);

            AssertGenerated(code, @"private bool isUpdating_obj2_SelectedItem = false;");
            AssertGenerated(code, @"private void UpdateTwoWay_2_SelectedItem\(\)\s*\{\s*if \(this\.initialized && !this\.isUpdating_obj2_SelectedItem\)\s*\{\s*this\.isUpdating_obj2_SelectedItem = true;\s*try\s*\{\s*if \(this\.dataRoot != null\).*?\}\s*finally\s*\{\s*this\.isUpdating_obj2_SelectedItem = false;\s*\}\s*\}\s*\}");
            Assert.IsFalse(Regex.IsMatch(code, @"Update_SelectedEnum\([^\)]*\)\s*\{[^}]*isUpdating_obj2_SelectedItem", RegexOptions.Singleline),
                "Forward Update_ path should remain unguarded so target coercion and nested forward updates are preserved.");
        }

        [TestMethod]
        public void TwoWayBinding_EmitsReentrancyGuard_CppWinRT()
        {
            string code = GeneratePageCode(
                "<ComboBox SelectedItem='{x:Bind SelectedEnum, Mode=TwoWay}'/>",
                CodeGenLanguage.CppWinRT);

            AssertGenerated(code, @"struct XamlBindingReentrancyGuard\s*\{\s*bool& _flag;\s*explicit XamlBindingReentrancyGuard\(bool& flag\) : _flag\(flag\) \{ _flag = true; \}\s*~XamlBindingReentrancyGuard\(\) \{ _flag = false; \}");
            AssertGenerated(code, @"bool isUpdating_obj2_SelectedItem \{ false \};");
            AssertGenerated(code, @"if \(IsInitialized\(\) && !isUpdating_obj2_SelectedItem\)\s*\{\s*XamlBindingReentrancyGuard reentrancyGuard\{ isUpdating_obj2_SelectedItem \};\s*// Update Two Way binding");
            Assert.IsFalse(Regex.IsMatch(code, @"Update_SelectedEnum\([^\)]*\)\s*\{[^}]*isUpdating_obj2_SelectedItem", RegexOptions.Singleline),
                "Forward Update_ path should remain unguarded so target coercion and nested forward updates are preserved.");
        }

        [TestMethod]
        public void TwoWayBinding_EmitsReentrancyGuard_CppCX()
        {
            string code = GeneratePageCode(
                "<ComboBox SelectedItem='{x:Bind SelectedEnum, Mode=TwoWay}'/>",
                CodeGenLanguage.Cpp);

            AssertGenerated(code, @"struct XamlBindingReentrancyGuard\s*\{\s*bool& _flag;\s*explicit XamlBindingReentrancyGuard\(bool& flag\) : _flag\(flag\) \{ _flag = true; \}\s*~XamlBindingReentrancyGuard\(\) \{ _flag = false; \}");
            AssertGenerated(code, @"bool isUpdating_obj2_SelectedItem = false;");
            AssertGenerated(code, @"if \(this->IsInitialized\(\) && !this->isUpdating_obj2_SelectedItem\)\s*\{\s*auto strongBindings = this->owningXamlBindings\.Resolve<::XamlBindingInfo::XamlBindings>\(\);\s*XamlBindingReentrancyGuard reentrancyGuard\(this->isUpdating_obj2_SelectedItem\);\s*// Update Two Way binding");
            Assert.IsFalse(Regex.IsMatch(code, @"Update_SelectedEnum\([^\)]*\)\s*\{[^}]*isUpdating_obj2_SelectedItem", RegexOptions.Singleline),
                "Forward Update_ path should remain unguarded so target coercion and nested forward updates are preserved.");
        }

        [TestMethod]
        public void TwoWayBinding_EmitsReentrancyGuard_VisualBasic()
        {
            string code = GeneratePageCode(
                "<ComboBox SelectedItem='{x:Bind SelectedEnum, Mode=TwoWay}'/>",
                CodeGenLanguage.VisualBasic);

            AssertGenerated(code, @"Private isUpdating_obj2_SelectedItem As Boolean = False");
            AssertGenerated(code, @"Private Sub UpdateTwoWay_2_SelectedItem\(\)\s*If Me\.initialized AndAlso Not Me\.isUpdating_obj2_SelectedItem Then\s*Me\.isUpdating_obj2_SelectedItem = True\s*Try\s*If Me\.dataRoot IsNot Nothing Then.*?Finally\s*Me\.isUpdating_obj2_SelectedItem = False\s*End Try\s*End If\s*End Sub");
            Match vbForward = Regex.Match(code, @"Private Sub Update_SelectedEnum\([^\)]*\).*?End Sub", RegexOptions.Singleline);
            Assert.IsTrue(vbForward.Success, "Expected VB Update_SelectedEnum definition.");
            Assert.IsFalse(vbForward.Value.Contains("isUpdating_obj2_SelectedItem"),
                "Forward Update_ path should remain unguarded so target coercion and nested forward updates are preserved.");
        }

        [TestMethod]
        public void TwoWayBinding_AttachedPropertiesWithSameName_DisambiguatesFlags()
        {
            string xaml = "<Grid Grid.Row='{x:Bind RowIndex, Mode=TwoWay}' dll:CustomAttachedRow.Row='{x:Bind SecondaryRowIndex, Mode=TwoWay}'/>";
            foreach (CodeGenLanguage lang in new[] { CodeGenLanguage.CSharp, CodeGenLanguage.CppWinRT, CodeGenLanguage.Cpp, CodeGenLanguage.VisualBasic })
            {
                string code = GeneratePageCode(xaml, lang);
                AssertGenerated(code, @"isUpdating_obj2_Microsoft_UI_Xaml_Controls_Grid_Row");
                AssertGenerated(code, @"isUpdating_obj2_LibManagedDll_CustomAttachedRow_Row");
            }
        }

        [TestMethod]
        public void OneWayAndOneTimeBindings_DoNotEmitReentrancyGuards()
        {
            string xaml = @"<StackPanel>
                <ComboBox SelectedItem='{x:Bind SelectedEnum, Mode=OneWay}'/>
                <ComboBox SelectedItem='{x:Bind SelectedEnum, Mode=OneTime}'/>
            </StackPanel>";

            foreach (CodeGenLanguage lang in new[] { CodeGenLanguage.CSharp, CodeGenLanguage.CppWinRT, CodeGenLanguage.Cpp, CodeGenLanguage.VisualBasic })
            {
                string code = GeneratePageCode(xaml, lang);
                Assert.IsFalse(code.Contains("isUpdating"),
                    $"Non-TwoWay bindings should not emit reentrancy guards for {lang}:{Environment.NewLine}{code}");
                Assert.IsFalse(code.Contains("XamlBindingReentrancyGuard"),
                    $"Non-TwoWay bindings should not emit XamlBindingReentrancyGuard for {lang}:{Environment.NewLine}{code}");
            }
        }
    }
}
