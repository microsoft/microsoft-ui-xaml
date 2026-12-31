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

        private string GeneratePageCode(string innerXaml, CodeGenLanguage language, string extraNamespaces = "", bool enableDiagnostics = false)
        {
            string page = $@"
<Page x:Class='LibManagedDll.TwoWayEnumBindingPage'
    xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
    xmlns:dll='using:LibManagedDll'
    {extraNamespaces}>
    {innerXaml}
</Page>";

            var context = new CodeGeneratorProjectContext(new Version(KnownVersions.Latest), "TwoWayBindingReentrancy");
            context.ProjectInfo.ShouldGenerateDisableXBind = enableDiagnostics;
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

        /// <summary>
        /// Dynamically compiles the compiler-generated C# bindings against minimal in-memory WinUI stubs.
        /// Static codegen/master assertions only verify generated syntax; executing the generated bindings
        /// proves runtime recursion suppression, synchronous coercion write-back, nested updates, and
        /// exception unwinding without requiring a full UWP/WinUI XAML runtime host.
        /// The stubs model WinUI's CValue / PropertyValue::AreEqual notification rules (app enums,
        /// app-defined structs, and NaN notify on re-assignment; primitives/strings deduplicate) and
        /// RangeBase value clamping, and intentionally do not emulate the visual tree, dispatcher,
        /// or full dependency property coercion/validation pipelines.
        /// </summary>
        private static Assembly CompileGeneratedCSharpWithStubs(string generatedCode, string harnessCode)
        {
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

        private static bool AlwaysNotifiesInWinUI(object value)
        {
            if (value == null) return false;
            if (value is double d && double.IsNaN(d)) return true;
            if (value is float f && float.IsNaN(f)) return true;
            var t = value.GetType();
            return t.IsEnum || (t.IsValueType && !t.IsPrimitive);
        }

        public void SetValue(DependencyProperty dp, object value)
        {
            if (ThrowOnSet != null && ThrowOnSet(dp, value))
            {
                throw new InvalidOperationException(""Simulated setter failure"");
            }

            // Mirror WinUI's CValue / PropertyValue::AreEqual semantics: built-in non-NaN primitives
            // and strings compare by value and skip duplicate notifications, whereas app-defined
            // enums/structs box as PropertyType_OtherType and NaN fails equality, so they always notify.
            bool hasOld = _values.TryGetValue(dp, out var oldVal);
            bool alwaysNotifies = AlwaysNotifiesInWinUI(value) || AlwaysNotifiesInWinUI(oldVal);
            _values[dp] = value;

            if (hasOld && !alwaysNotifies && Equals(oldVal, value))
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
        public static readonly DependencyProperty WidthProperty = new DependencyProperty(""Width"");
        public double Width
        {
            get => GetValue(WidthProperty) is double d ? d : double.NaN;
            set => SetValue(WidthProperty, value);
        }
        public object DataContext { get; set; }
        public ResourceDictionary Resources { get; } = new ResourceDictionary();
        public event Action<FrameworkElement, object> Loading;
        public event Action<FrameworkElement, DataContextChangedEventArgs> DataContextChanged;
        public event RoutedEventHandler LostFocus;
        public void RaiseLoading() => Loading?.Invoke(this, null);
        public void RaiseLostFocus() => LostFocus?.Invoke(this, new RoutedEventArgs());
        public void RaiseDataContextChanged(object value) => DataContextChanged?.Invoke(this, new DataContextChangedEventArgs { NewValue = value });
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

    public static class XamlMarkupHelper
    {
        public static void UnloadObject(Microsoft.UI.Xaml.DependencyObject element) { }
    }

    public static class XamlBindingHelper
    {
        public static void SetDataTemplateComponent(Microsoft.UI.Xaml.DependencyObject element, IDataTemplateComponent value) { }
        public static void SuspendRendering(Microsoft.UI.Xaml.FrameworkElement target) { }
        public static void ResumeRendering(Microsoft.UI.Xaml.FrameworkElement target) { }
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
    public class Border : Microsoft.UI.Xaml.FrameworkElement { }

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
                if (double.IsNaN(value))
                {
                    throw new ArgumentException(""RangeBase.Value rejects NaN in WinUI."");
                }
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
        public Func<object, object> CoerceSelectedItem;
        public event Action<Selector, object> SelectionChanged;
        public object SelectedItem
        {
            get => GetValue(SelectedItemProperty);
            set
            {
                SelectedItemSetCount++;
                SelectionChangedCount++;
                object coerced = CoerceSelectedItem != null ? CoerceSelectedItem(value) : value;
                SetValue(SelectedItemProperty, coerced);
                SelectionChanged?.Invoke(this, coerced);
            }
        }
    }
}

namespace Windows.Foundation.Metadata
{
    public static class ApiInformation
    {
        public static bool IsApiContractPresent(string contractName, ushort majorVersion) => true;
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

    public struct MyCustomValueStruct
    {
        public double Value;
        public int Kind;
        public string Label;
    }

    public class CustomStructHost : Microsoft.UI.Xaml.FrameworkElement
    {
        public static readonly Microsoft.UI.Xaml.DependencyProperty CustomStructProperty =
            new Microsoft.UI.Xaml.DependencyProperty(""CustomStruct"");

        public int CustomStructSetCount { get; private set; }
        public Func<MyCustomValueStruct, MyCustomValueStruct> CoerceCustomStruct;

        public MyCustomValueStruct CustomStruct
        {
            get => GetValue(CustomStructProperty) is MyCustomValueStruct v ? v : default(MyCustomValueStruct);
            set
            {
                CustomStructSetCount++;
                MyCustomValueStruct coerced = CoerceCustomStruct != null ? CoerceCustomStruct(value) : value;
                SetValue(CustomStructProperty, coerced);
            }
        }
    }

    public class TwoWayModel : System.ComponentModel.INotifyPropertyChanged
    {
        public event System.ComponentModel.PropertyChangedEventHandler PropertyChanged;

        private string _name;
        public string Name
        {
            get => _name;
            set
            {
                _name = value;
                PropertyChanged?.Invoke(this, new System.ComponentModel.PropertyChangedEventArgs(nameof(Name)));
            }
        }

        public string Title { get; set; }

        private TwoWayModel _detail;
        public TwoWayModel Detail
        {
            get => _detail;
            set
            {
                _detail = value;
                PropertyChanged?.Invoke(this, new System.ComponentModel.PropertyChangedEventArgs(nameof(Detail)));
            }
        }

        // Changes both properties and says so with one notification for all properties.
        public void Load(string name, TwoWayModel detail)
        {
            _name = name;
            _detail = detail;
            PropertyChanged?.Invoke(this, new System.ComponentModel.PropertyChangedEventArgs(string.Empty));
        }
    }

    public partial class TwoWayEnumBindingPage : Microsoft.UI.Xaml.Controls.Page, System.ComponentModel.INotifyPropertyChanged
    {
        public event System.ComponentModel.PropertyChangedEventHandler PropertyChanged;

        private string _inpcText = string.Empty;
        public string InpcText
        {
            get => _inpcText;
            set
            {
                _inpcText = value;
                PropertyChanged?.Invoke(this, new System.ComponentModel.PropertyChangedEventArgs(nameof(InpcText)));
            }
        }

        private MyEnum _inpcEnum = MyEnum.MyEnum1;
        public int InpcEnumSetCount { get; private set; }
        public MyEnum InpcEnum
        {
            get => _inpcEnum;
            set
            {
                InpcEnumSetCount++;
                _inpcEnum = value;
                PropertyChanged?.Invoke(this, new System.ComponentModel.PropertyChangedEventArgs(nameof(InpcEnum)));
            }
        }

        public string SecondaryCode { get; set; } = string.Empty;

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
        public static readonly Microsoft.UI.Xaml.DependencyProperty CustomStructProperty =
            new Microsoft.UI.Xaml.DependencyProperty(""CustomStruct"");
        public static readonly Microsoft.UI.Xaml.DependencyProperty SelectedItemObjectProperty =
            new Microsoft.UI.Xaml.DependencyProperty(""SelectedItemObject"");
        public static readonly Microsoft.UI.Xaml.DependencyProperty ModelProperty =
            new Microsoft.UI.Xaml.DependencyProperty(""Model"");

        public int SelectedEnumSetCount { get; private set; }
        public int PeerEnumSetCount { get; private set; }
        public int SliderValueSetCount { get; private set; }
        public int CustomStructSetCount { get; private set; }
        public int SelectedItemObjectSetCount { get; private set; }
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
            set
            {
                SliderValueSetCount++;
                SetValue(SliderValueProperty, value);
            }
        }

        public MyCustomValueStruct CustomStruct
        {
            get => GetValue(CustomStructProperty) is MyCustomValueStruct v ? v : default(MyCustomValueStruct);
            set
            {
                CustomStructSetCount++;
                SetValue(CustomStructProperty, value);
            }
        }

        public object SelectedItemObject
        {
            get => GetValue(SelectedItemObjectProperty);
            set
            {
                SelectedItemObjectSetCount++;
                SetValue(SelectedItemObjectProperty, value);
            }
        }

        public TwoWayModel Model
        {
            get => (TwoWayModel)GetValue(ModelProperty);
            set => SetValue(ModelProperty, value);
        }

        public string SameText(string text) => text;

        public Action<int> FormattingAmount;

        public string FormatAmount(int amount)
        {
            FormattingAmount?.Invoke(amount);
            return $""${amount}.00"";
        }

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
                MetadataReference.CreateFromFile(Assembly.Load("System.Runtime").Location),
                MetadataReference.CreateFromFile(typeof(Uri).Assembly.Location),
                MetadataReference.CreateFromFile(typeof(Enumerable).Assembly.Location),
                MetadataReference.CreateFromFile(typeof(System.ComponentModel.INotifyPropertyChanged).Assembly.Location),
                MetadataReference.CreateFromFile(typeof(System.CodeDom.Compiler.GeneratedCodeAttribute).Assembly.Location),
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

        private static void RunCompiledScenario(string innerXaml, string scenarioBody, string extraTypes = "")
        {
            string generated = GenerateForScenario(innerXaml);
            string harness = $@"
using System;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using LibManagedDll;
{extraTypes}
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
        public void TwoWayBinding_SliderCoercion_UpdatesSourceSynchronouslyBeforeSubsequentCallbacks()
        {
            RunCompiledScenario(
                "<Slider Value='{x:Bind SliderValue, Mode=TwoWay}'/>",
                @"
                var page = new TwoWayEnumBindingPage();
                var slider = new Slider { Minimum = 20.0, Maximum = 100.0 };
                var bindings = ((IComponentConnector)page).GetBindingConnector(1, page);
                bindings.Connect(2, slider);
                page.RaiseLoading();

                double observedSourceInLaterCallback = -1.0;
                slider.RegisterPropertyChangedCallback(Microsoft.UI.Xaml.Controls.Primitives.RangeBase.ValueProperty, (s, dp) =>
                {
                    observedSourceInLaterCallback = page.SliderValue;
                });

                // Setting source to 5.0 clamps Slider.Value to 20.0; x:Bind must write 20.0 back
                // synchronously so callbacks registered after x:Bind already see 20.0 in the source.
                page.SliderValue = 5.0;

                if (slider.Value != 20.0)
                    throw new Exception($""Expected Slider.Value=20.0, got {slider.Value}"");
                if (observedSourceInLaterCallback != 20.0)
                    throw new Exception($""Expected subsequent callback to observe source=20.0, got {observedSourceInLaterCallback}"");
                if (page.SliderValue != 20.0)
                    throw new Exception($""Expected final source=20.0, got {page.SliderValue}"");");
        }

        [TestMethod]
        [DataRow(true)]
        [DataRow(false)]
        public void TwoWayBinding_TwoTargetsShareASource_CoercedValueReachesBoth(bool coercingTargetFirst)
        {
            RunCompiledScenario(
                "<StackPanel><Slider Value='{x:Bind SliderValue, Mode=TwoWay}'/><Slider Value='{x:Bind SliderValue, Mode=TwoWay}'/></StackPanel>",
                $@"
                var page = new TwoWayEnumBindingPage();
                var limited = new Slider {{ Maximum = 100.0 }};
                var wide = new Slider {{ Maximum = 1000.0 }};
                var bindings = ((IComponentConnector)page).GetBindingConnector(1, page);
                bindings.Connect(2, {(coercingTargetFirst ? "limited" : "wide")});
                bindings.Connect(3, {(coercingTargetFirst ? "wide" : "limited")});
                page.RaiseLoading();

                // The limited slider clamps 150 to 100 and x:Bind writes that back, so 150 is outdated for the other slider.
                page.SliderValue = 150.0;

                if (page.SliderValue != 100.0 || limited.Value != 100.0 || wide.Value != 100.0)
                    throw new Exception($""Expected 100 everywhere, got source={{page.SliderValue}}, limited={{limited.Value}}, wide={{wide.Value}}"");");
        }

        [TestMethod]
        [DataRow(true)]
        [DataRow(false)]
        public void TwoWayBinding_SourceChangedWhileFirstTargetIsSet_SecondTargetGetsTheNewValue(bool twoWayTargetFirst)
        {
            const string codeTwoWay = "<TextBox Text='{x:Bind Code, Mode=TwoWay, UpdateSourceTrigger=PropertyChanged}'/>";
            const string codeOneWay = "<TextBox Text='{x:Bind Code, Mode=OneWay}'/>";
            const string amountTwoWay = "<TextBox Text='{x:Bind FormatAmount(Amount), BindBack=ParseAmount, Mode=TwoWay, UpdateSourceTrigger=PropertyChanged}'/>";
            const string amountOneWay = "<TextBox Text='{x:Bind FormatAmount(Amount), Mode=OneWay}'/>";

            RunCompiledScenario(
                "<StackPanel>" + (twoWayTargetFirst ? codeTwoWay + codeOneWay + amountTwoWay + amountOneWay : codeOneWay + codeTwoWay + amountOneWay + amountTwoWay) + "</StackPanel>",
                @"
                var page = new TwoWayEnumBindingPage();
                var code1 = new TextBox();
                var code2 = new TextBox();
                var amount1 = new TextBox();
                var amount2 = new TextBox();
                var bindings = ((IComponentConnector)page).GetBindingConnector(1, page);
                bindings.Connect(2, code1);
                bindings.Connect(3, code2);
                bindings.Connect(4, amount1);
                bindings.Connect(5, amount2);
                page.RaiseLoading();

                string formatted7 = page.FormatAmount(7);
                code1.RegisterPropertyChangedCallback(TextBox.TextProperty, (s, dp) => { if (page.Code == ""A"") page.Code = ""B""; });
                amount1.RegisterPropertyChangedCallback(TextBox.TextProperty, (s, dp) => { if (page.Amount == 5) page.Amount = 7; });

                page.Code = ""A"";
                page.Amount = 5;

                if (page.Code != ""B"" || code1.Text != ""B"" || code2.Text != ""B"")
                    throw new Exception($""Expected 'B' everywhere, got source='{page.Code}', first='{code1.Text}', second='{code2.Text}'"");
                if (page.Amount != 7 || amount1.Text != formatted7 || amount2.Text != formatted7)
                    throw new Exception($""Expected '{formatted7}' everywhere, got source={page.Amount}, first='{amount1.Text}', second='{amount2.Text}'"");");
        }

        [TestMethod]
        public void TwoWayBinding_SourceChangedWhileChildPathTargetIsSet_ParentPathTargetGetsTheNewValue()
        {
            RunCompiledScenario(
                "<StackPanel><ContentControl Content='{x:Bind Code.Length, Mode=OneWay}'/><TextBox Text='{x:Bind Code, Mode=TwoWay, UpdateSourceTrigger=PropertyChanged}'/></StackPanel>",
                @"
                var page = new TwoWayEnumBindingPage();
                var length = new ContentControl();
                var code = new TextBox();
                var bindings = ((IComponentConnector)page).GetBindingConnector(1, page);
                bindings.Connect(2, length);
                bindings.Connect(3, code);
                page.RaiseLoading();

                // An update of Code sets the targets of Code.Length first.
                length.RegisterPropertyChangedCallback(ContentControl.ContentProperty, (s, dp) => { if (page.Code == ""A"") page.Code = ""BB""; });
                page.Code = ""A"";

                if (page.Code != ""BB"" || code.Text != ""BB"" || !Equals(length.Content, 2))
                    throw new Exception($""Expected 'BB' with length 2, got source='{page.Code}', target='{code.Text}', length={length.Content}"");");
        }

        [TestMethod]
        [DataRow("{x:Bind Model.Name, Mode=TwoWay, UpdateSourceTrigger=PropertyChanged, FallbackValue=none}", "Model.Name")]
        [DataRow("{x:Bind SameText(Model.Name), Mode=OneWay, FallbackValue=none}", "Model.Name")]
        [DataRow("{x:Bind Model.Name, Mode=TwoWay, UpdateSourceTrigger=PropertyChanged, FallbackValue=none}", "Model.Detail.Name")]
        public void TwoWayBinding_SourceChangedWhileFallbackValueIsSet_SecondTargetGetsTheNewValue(string firstBinding, string secondPath)
        {
            RunCompiledScenario(
                $@"<StackPanel>
                    <TextBox Text='{firstBinding}'/>
                    <TextBox Text='{{x:Bind {secondPath}, Mode=TwoWay, UpdateSourceTrigger=PropertyChanged, FallbackValue=none}}'/>
                </StackPanel>",
                @"
                TwoWayModel Create(string name) => new TwoWayModel { Name = name, Detail = new TwoWayModel { Name = name } };
                var page = new TwoWayEnumBindingPage { Model = Create(""A"") };
                var first = new TextBox();
                var second = new TextBox();
                var bindings = ((IComponentConnector)page).GetBindingConnector(1, page);
                bindings.Connect(2, first);
                bindings.Connect(3, second);
                page.RaiseLoading();

                string trigger = null;
                TwoWayModel replacement = null;
                first.RegisterPropertyChangedCallback(TextBox.TextProperty, (s, dp) => { if (first.Text == trigger) page.Model = replacement; });

                // A value replaces the fallback while the fallback is being set.
                trigger = ""none"";
                replacement = Create(""B"");
                page.Model = null;
                if (first.Text != ""B"" || second.Text != ""B"")
                    throw new Exception($""Expected 'B' in both targets, got '{first.Text}' and '{second.Text}'"");

                // The fallback replaces a value while the value is being set.
                trigger = ""C"";
                replacement = null;
                page.Model = Create(""C"");
                if (first.Text != ""none"" || second.Text != ""none"")
                    throw new Exception($""Expected the fallback in both targets, got '{first.Text}' and '{second.Text}'"");");
        }

        [TestMethod]
        [DataRow("initial update")]
        [DataRow("new parent")]
        [DataRow("all properties")]
        public void TwoWayBinding_ParentReplacedWhileChildPathTargetIsSet_OtherChildPathsUseTheNewParent(string change)
        {
            RunCompiledScenario(
                @"<StackPanel>
                    <TextBox Text='{x:Bind Model.Name, Mode=TwoWay, UpdateSourceTrigger=PropertyChanged}'/>
                    <TextBox Text='{x:Bind Model.Detail.Name, Mode=TwoWay, UpdateSourceTrigger=PropertyChanged}'/>
                    <TextBox Text='{x:Bind Model.Title, Mode=OneTime}'/>
                </StackPanel>",
                $@"
                var page = new TwoWayEnumBindingPage();
                var name = new TextBox();
                var detail = new TextBox();
                var title = new TextBox();
                var bindings = ((IComponentConnector)page).GetBindingConnector(1, page);
                bindings.Connect(2, name);
                bindings.Connect(3, detail);
                bindings.Connect(4, title);

                var oldDetail = new TwoWayModel {{ Name = ""A detail"" }};
                var newParent = new TwoWayModel {{ Name = ""B"", Detail = new TwoWayModel {{ Name = ""B detail"" }} }};
                name.RegisterPropertyChangedCallback(TextBox.TextProperty, (s, dp) => {{ if (name.Text == ""A"") page.Model = newParent; }});

                switch (""{change}"")
                {{
                    case ""initial update"":
                        page.Model = new TwoWayModel {{ Name = ""A"", Detail = oldDetail, Title = ""A title"" }};
                        page.RaiseLoading();
                        if (title.Text != ""A title"")
                            throw new Exception($""The one-time target has no value: '{{title.Text}}'"");
                        break;
                    case ""new parent"":
                        page.RaiseLoading();
                        page.Model = new TwoWayModel {{ Name = ""A"", Detail = oldDetail }};
                        break;
                    case ""all properties"":
                        page.Model = new TwoWayModel();
                        page.RaiseLoading();
                        page.Model.Load(""A"", oldDetail);
                        break;
                }}
                if (name.Text != ""B"" || detail.Text != ""B detail"")
                    throw new Exception($""Expected the values of the new parent, got '{{name.Text}}' and '{{detail.Text}}'"");

                // The bindings have to listen to the new objects now, and no longer to the old ones.
                newParent.Detail.Name = ""C detail"";
                oldDetail.Name = ""outdated"";
                if (detail.Text != ""C detail"")
                    throw new Exception($""Expected 'C detail', got '{{detail.Text}}'"");");
        }

        [TestMethod]
        public void TwoWayBinding_FunctionChangesItsArgument_TargetGetsTheNewResult()
        {
            RunCompiledScenario(
                "<TextBox Text='{x:Bind FormatAmount(Amount), BindBack=ParseAmount, Mode=TwoWay, UpdateSourceTrigger=PropertyChanged}'/>",
                @"
                var page = new TwoWayEnumBindingPage();
                var amount = new TextBox();
                var bindings = ((IComponentConnector)page).GetBindingConnector(1, page);
                bindings.Connect(2, amount);
                page.RaiseLoading();

                page.FormattingAmount = value => { if (value == 5) page.Amount = 7; };
                page.Amount = 5;

                if (page.Amount != 7 || amount.Text != page.FormatAmount(7))
                    throw new Exception($""Expected '{page.FormatAmount(7)}', got source={page.Amount}, target='{amount.Text}'"");");
        }

        [TestMethod]
        public void TwoWayBinding_OneTimeTargetOfEarlierPhaseChangesSource_TwoWayTargetGetsTheNewValue()
        {
            RunCompiledScenario(
                CreateTemplate("<TextBox Text='{x:Bind Name, Mode=OneTime}'/><TextBox x:Phase='1' Text='{x:Bind Name, Mode=TwoWay, UpdateSourceTrigger=PropertyChanged}'/>"),
                @"
                var item = new TwoWayModel { Name = ""A"" };
                var root = new StackPanel();
                var oneTime = new TextBox();
                var twoWay = new TextBox();
                var bindings = ((IComponentConnector)new TwoWayEnumBindingPage()).GetBindingConnector(3, root);
                bindings.Connect(3, root);
                bindings.Connect(4, oneTime);
                bindings.Connect(5, twoWay);

                oneTime.RegisterPropertyChangedCallback(TextBox.TextProperty, (s, dp) => item.Name = ""B"");
                root.RaiseDataContextChanged(item);

                if (oneTime.Text != ""A"" || twoWay.Text != ""B"")
                    throw new Exception($""Expected 'A' once and then 'B', got '{oneTime.Text}' and '{twoWay.Text}'"");");
        }

        [TestMethod]
        public void TwoWayBinding_TemplateGetsAnotherItemWhileTargetIsSet_AllTargetsShowTheNewItem()
        {
            RunCompiledScenario(
                CreateTemplate("<TextBox Text='{x:Bind Name, Mode=TwoWay, UpdateSourceTrigger=PropertyChanged}'/><TextBox Text='{x:Bind Detail.Name, Mode=TwoWay, UpdateSourceTrigger=PropertyChanged}'/><TextBox Text='{x:Bind Title, Mode=OneTime}'/>"),
                @"
                TwoWayModel Create(string name) => new TwoWayModel { Name = name, Detail = new TwoWayModel { Name = name + "" detail"" }, Title = name + "" title"" };
                var newItem = Create(""B"");
                var root = new StackPanel();
                var name = new TextBox();
                var detail = new TextBox();
                var title = new TextBox();
                var bindings = ((IComponentConnector)new TwoWayEnumBindingPage()).GetBindingConnector(3, root);
                bindings.Connect(3, root);
                bindings.Connect(4, name);
                bindings.Connect(5, detail);
                bindings.Connect(6, title);

                var template = (IDataTemplateComponent)bindings;
                name.RegisterPropertyChangedCallback(TextBox.TextProperty, (s, dp) => { if (name.Text == ""A"") template.ProcessBindings(newItem, 0, 0, out _); });
                template.ProcessBindings(Create(""A""), 0, 0, out _);

                newItem.Detail.Name = ""C detail"";
                if (name.Text != ""B"" || detail.Text != ""C detail"" || title.Text != ""B title"")
                    throw new Exception($""Expected the values of the new item, got '{name.Text}', '{detail.Text}' and '{title.Text}'"");");
        }

        private static string CreateTemplate(string content)
        {
            return $@"<ContentControl>
                <ContentControl.ContentTemplate>
                    <DataTemplate x:DataType='dll:TwoWayModel'>
                        <StackPanel>{content}</StackPanel>
                    </DataTemplate>
                </ContentControl.ContentTemplate>
            </ContentControl>";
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
        public void TwoWayBinding_UpdateSourceTriggerPropertyChanged_DownstreamHandlerUpdatesTargetToB_String()
        {
            RunCompiledScenario(
                "<TextBox Text='{x:Bind InpcText, Mode=TwoWay, UpdateSourceTrigger=PropertyChanged}'/>",
                @"
                var page = new TwoWayEnumBindingPage();
                var tb = new TextBox();
                var bindings = ((IComponentConnector)page).GetBindingConnector(1, page);
                bindings.Connect(2, tb);
                page.RaiseLoading();

                // Subscribed AFTER x:Bind initialized so x:Bind runs first and this handler runs second.
                string seenInHandlerAfterRedirect = null;
                page.PropertyChanged += (s, e) =>
                {
                    if (e.PropertyName == nameof(page.InpcText) && page.InpcText == ""A"")
                    {
                        tb.Text = ""B"";
                        seenInHandlerAfterRedirect = page.InpcText;
                    }
                };

                tb.Text = ""A"";

                if (tb.Text != ""B"")
                    throw new Exception($""Expected TextBox.Text='B', got '{tb.Text}'"");
                if (page.InpcText != ""B"")
                    throw new Exception($""Expected source InpcText='B' (nested update B must not be dropped), got '{page.InpcText}'"");
                if (seenInHandlerAfterRedirect != ""B"")
                    throw new Exception($""Expected synchronous source update to 'B' inside PropertyChanged handler, got '{seenInHandlerAfterRedirect}'"");");
        }

        [TestMethod]
        public void TwoWayBinding_UpdateSourceTriggerPropertyChanged_DownstreamHandlerUpdatesTargetToB_CustomEnum()
        {
            RunCompiledScenario(
                "<ComboBox SelectedItem='{x:Bind InpcEnum, Mode=TwoWay, UpdateSourceTrigger=PropertyChanged}'/>",
                @"
                var page = new TwoWayEnumBindingPage();
                var combo = new ComboBox();
                var bindings = ((IComponentConnector)page).GetBindingConnector(1, page);
                bindings.Connect(2, combo);
                page.RaiseLoading();

                MyEnum seenInHandlerAfterRedirect = MyEnum.MyEnum1;
                page.PropertyChanged += (s, e) =>
                {
                    if (e.PropertyName == nameof(page.InpcEnum) && page.InpcEnum == MyEnum.MyEnum2)
                    {
                        combo.SelectedItem = MyEnum.MyEnum7;
                        seenInHandlerAfterRedirect = page.InpcEnum;
                    }
                };

                combo.SelectedItem = MyEnum.MyEnum2;

                if (!Equals(combo.SelectedItem, MyEnum.MyEnum7))
                    throw new Exception($""Expected ComboBox.SelectedItem=MyEnum7, got {combo.SelectedItem}"");
                if (page.InpcEnum != MyEnum.MyEnum7)
                    throw new Exception($""Expected source InpcEnum=MyEnum7, got {page.InpcEnum}"");
                if (seenInHandlerAfterRedirect != MyEnum.MyEnum7)
                    throw new Exception($""Expected synchronous update to MyEnum7 in handler, got {seenInHandlerAfterRedirect}"");");
        }

        [TestMethod]
        public void TwoWayBinding_TargetCoercionDuringReverseEcho_PropagatesCoercedValue()
        {
            RunCompiledScenario(
                "<ComboBox SelectedItem='{x:Bind InpcEnum, Mode=TwoWay}'/>",
                @"
                var page = new TwoWayEnumBindingPage();
                var combo = new ComboBox();
                // Coerce MyEnum2 -> MyEnum7 only on forward echo (after initial target write triggers source setter).
                bool enableCoercion = false;
                page.PropertyChanged += (s, e) => { enableCoercion = true; };
                combo.CoerceSelectedItem = v => (enableCoercion && Equals(v, MyEnum.MyEnum2)) ? (object)MyEnum.MyEnum7 : v;
                var bindings = ((IComponentConnector)page).GetBindingConnector(1, page);
                bindings.Connect(2, combo);
                page.RaiseLoading();

                // Reverse writes MyEnum2 -> source raises PropertyChanged (enables coercion before x:Bind listener)
                // -> forward writes MyEnum2 -> target coerces to MyEnum7.
                // Coerced MyEnum7 must propagate back to source without recursing on duplicate MyEnum7 echo.
                combo.SelectedItem = MyEnum.MyEnum2;

                if (!Equals(combo.SelectedItem, MyEnum.MyEnum7))
                    throw new Exception($""Expected coerced ComboBox.SelectedItem=MyEnum7, got {combo.SelectedItem}"");
                if (page.InpcEnum != MyEnum.MyEnum7)
                    throw new Exception($""Expected coerced MyEnum7 to propagate back to source, got {page.InpcEnum}"");");
        }

        [TestMethod]
        public void TwoWayBinding_NestedForwardUpdateWithTargetCoercion_PropagatesCoercedValue()
        {
            RunCompiledScenario(
                "<ComboBox SelectedItem='{x:Bind SelectedEnum, Mode=TwoWay}'/>",
                @"
                var page = new TwoWayEnumBindingPage();
                var combo = new ComboBox();
                // Target coerces MyEnum7 -> MyEnum1 while nested forward update is running inside SelectionChanged.
                combo.CoerceSelectedItem = v => Equals(v, MyEnum.MyEnum7) ? (object)MyEnum.MyEnum1 : v;
                var bindings = ((IComponentConnector)page).GetBindingConnector(1, page);
                bindings.Connect(2, combo);
                page.RaiseLoading();

                bool redirected = false;
                combo.SelectionChanged += (s, val) =>
                {
                    if (!redirected && Equals(val, MyEnum.MyEnum2))
                    {
                        redirected = true;
                        page.SelectedEnum = MyEnum.MyEnum7;
                    }
                };

                page.SelectedEnum = MyEnum.MyEnum2;

                if (!Equals(combo.SelectedItem, MyEnum.MyEnum1))
                    throw new Exception($""Expected coerced ComboBox.SelectedItem=MyEnum1, got {combo.SelectedItem}"");
                if (page.SelectedEnum != MyEnum.MyEnum1)
                    throw new Exception($""Expected nested coerced value MyEnum1 to propagate back to source, got {page.SelectedEnum}"");");
        }

        [TestMethod]
        public void TwoWayBinding_DoubleNaN_DoesNotRecurse()
        {
            // FrameworkElement.Width genuinely accepts double.NaN ("Auto") in WinUI and re-notifies on NaN
            // (unlike RangeBase.Value, which rejects NaN). Without echo suppression, the DP callback recurses
            // and exceeds MaxAllowedDepth.
            RunCompiledScenario(
                "<Border Width='{x:Bind SliderValue, Mode=TwoWay}'/>",
                @"
                var page = new TwoWayEnumBindingPage();
                var border = new Border();
                var bindings = ((IComponentConnector)page).GetBindingConnector(1, page);
                bindings.Connect(2, border);
                page.RaiseLoading();

                int setsBefore = page.SliderValueSetCount;
                page.SliderValue = double.NaN;

                if (!double.IsNaN(border.Width))
                    throw new Exception($""Expected Border.Width=NaN, got {border.Width}"");
                if (!double.IsNaN(page.SliderValue))
                    throw new Exception($""Expected SliderValue=NaN, got {page.SliderValue}"");
                if (page.SliderValueSetCount != setsBefore + 1)
                    throw new Exception($""Expected exactly 1 source write (echo suppressed), got {page.SliderValueSetCount - setsBefore}"");");
        }

        [TestMethod]
        public void TwoWayBinding_CustomStruct_SourceAndTargetRoundTripsDoNotRecurse()
        {
            RunCompiledScenario(
                "<dll:CustomStructHost CustomStruct='{x:Bind CustomStruct, Mode=TwoWay}'/>",
                @"
                var page = new TwoWayEnumBindingPage();
                var host = new CustomStructHost();
                var bindings = ((IComponentConnector)page).GetBindingConnector(1, page);
                bindings.Connect(2, host);
                page.RaiseLoading();

                // Source-driven struct update: DependencyObject.SetValue always notifies for app-defined structs,
                // so removing the reentrancy guard recurses and throws MaxAllowedDepth exceeded.
                var initial = new MyCustomValueStruct { Value = double.NaN, Kind = 1, Label = ""first"" };
                int setsBefore = page.CustomStructSetCount;
                page.CustomStruct = initial;
                if (page.CustomStructSetCount != setsBefore + 1)
                    throw new Exception($""Expected 1 source write on source-driven struct update, got {page.CustomStructSetCount - setsBefore}"");
                if (!double.IsNaN(host.CustomStruct.Value) || host.CustomStruct.Kind != 1 || host.CustomStruct.Label != ""first"")
                    throw new Exception($""Expected target struct (NaN,1,first), got ({host.CustomStruct.Value},{host.CustomStruct.Kind},{host.CustomStruct.Label})"");

                // Synchronous coercion changing only a finite field while Value stays NaN must write back.
                host.CoerceCustomStruct = s => new MyCustomValueStruct { Value = double.NaN, Kind = 2, Label = s.Label };
                page.CustomStruct = new MyCustomValueStruct { Value = double.NaN, Kind = 1, Label = ""coerced"" };
                if (page.CustomStruct.Kind != 2 || page.CustomStruct.Label != ""coerced"")
                    throw new Exception($""Expected coerced Kind=2 to write back, got Kind={page.CustomStruct.Kind}, Label={page.CustomStruct.Label}"");

                // Target-driven struct update propagates back to source without recursing back into target.
                host.CoerceCustomStruct = null;
                var fromTarget = new MyCustomValueStruct { Value = 42.5, Kind = 9, Label = ""target"" };
                int targetSetsBefore = host.CustomStructSetCount;
                host.CustomStruct = fromTarget;
                if (page.CustomStruct.Value != 42.5 || page.CustomStruct.Kind != 9 || page.CustomStruct.Label != ""target"")
                    throw new Exception($""Expected target-driven struct update to reach source, got ({page.CustomStruct.Value},{page.CustomStruct.Kind},{page.CustomStruct.Label})"");
                if (host.CustomStructSetCount > targetSetsBefore + 2)
                    throw new Exception($""Unexpected target bounce count: {host.CustomStructSetCount - targetSetsBefore}"");");
        }

        [TestMethod]
        public void TwoWayBinding_DistinctReferenceObjectWithEqualValue_PropagatesTargetReplacement()
        {
            RunCompiledScenario(
                "<ComboBox SelectedItem='{x:Bind SelectedItemObject, Mode=TwoWay}'/>",
                @"
                var itemA = new ValueEqualItem(1, ""A"");
                var itemB = new ValueEqualItem(1, ""B"");
                if (!itemA.Equals(itemB))
                    throw new Exception(""Precondition: itemA and itemB must be value-equal by Id."");

                var page = new TwoWayEnumBindingPage();
                var combo = new ComboBox();
                combo.CoerceSelectedItem = v => object.ReferenceEquals(v, itemA) ? itemB : v;

                var bindings = ((IComponentConnector)page).GetBindingConnector(1, page);
                bindings.Connect(2, combo);
                page.RaiseLoading();

                page.SelectedItemObject = itemA;

                if (!object.ReferenceEquals(combo.SelectedItem, itemB))
                    throw new Exception(""Expected target ComboBox.SelectedItem to hold itemB."");
                if (!object.ReferenceEquals(page.SelectedItemObject, itemB))
                    throw new Exception(""Expected distinct reference object itemB with equal Id to propagate back to source instead of being suppressed as an echo."");",
                @"
                public sealed class ValueEqualItem
                {
                    public int Id { get; }
                    public string Tag { get; }
                    public ValueEqualItem(int id, string tag) { Id = id; Tag = tag; }
                    public override bool Equals(object obj) => obj is ValueEqualItem other && other.Id == Id;
                    public override int GetHashCode() => Id.GetHashCode();
                }");
        }

        [TestMethod]
        public void TwoWayBinding_TargetNullValue_DoesNotTriggerFalseCoercion()
        {
            RunCompiledScenario(
                "<TextBox Text='{x:Bind InpcText, Mode=TwoWay, UpdateSourceTrigger=PropertyChanged, TargetNullValue=Fallback}'/>",
                @"
                var page = new TwoWayEnumBindingPage();
                var tb = new TextBox();
                var bindings = ((IComponentConnector)page).GetBindingConnector(1, page);
                bindings.Connect(2, tb);
                page.RaiseLoading();

                page.InpcText = ""Initial"";
                page.InpcText = null;

                if (tb.Text != ""Fallback"")
                    throw new Exception($""Expected TextBox.Text='Fallback', got '{tb.Text}'"");
                if (page.InpcText != null)
                    throw new Exception($""Expected source InpcText to stay null (TargetNullValue must not write back), got '{page.InpcText}'"");");
        }

        [TestMethod]
        public void TwoWayBinding_NestedForwardThenTargetMutation_PreservesFinalTargetValue()
        {
            // H1 regression test: outer forward SetTwoWay(A) -> target callback redirects source to C
            // (nested SetTwoWay(C)), then mutates target to D before outer SetTwoWay unwinds.
            // D must be written back to source for both primitive and custom enum bindings.
            RunCompiledScenario(
                "<Slider Value='{x:Bind SliderValue, Mode=TwoWay}'/>",
                @"
                var page = new TwoWayEnumBindingPage();
                var slider = new Slider { Minimum = 0.0, Maximum = 100.0 };
                var bindings = ((IComponentConnector)page).GetBindingConnector(1, page);
                bindings.Connect(2, slider);
                page.RaiseLoading();

                bool redirected = false;
                slider.RegisterPropertyChangedCallback(Microsoft.UI.Xaml.Controls.Primitives.RangeBase.ValueProperty, (s, dp) =>
                {
                    if (!redirected && slider.Value == 10.0)
                    {
                        redirected = true;
                        page.SliderValue = 70.0;
                        slider.Value = 25.0;
                    }
                });

                page.SliderValue = 10.0;

                if (slider.Value != 25.0)
                    throw new Exception($""Expected Slider.Value=25.0, got {slider.Value}"");
                if (page.SliderValue != 25.0)
                    throw new Exception($""Expected SliderValue=25.0 (nested target mutation after inner forward must not be dropped), got {page.SliderValue}"");");

            RunCompiledScenario(
                "<ComboBox SelectedItem='{x:Bind SelectedEnum, Mode=TwoWay}'/>",
                @"
                var page = new TwoWayEnumBindingPage();
                var combo = new ComboBox();
                var bindings = ((IComponentConnector)page).GetBindingConnector(1, page);
                bindings.Connect(2, combo);
                page.RaiseLoading();

                bool redirected = false;
                combo.RegisterPropertyChangedCallback(Microsoft.UI.Xaml.Controls.Primitives.Selector.SelectedItemProperty, (s, dp) =>
                {
                    if (!redirected && Equals(combo.SelectedItem, MyEnum.MyEnum2))
                    {
                        redirected = true;
                        page.SelectedEnum = MyEnum.MyEnum7;
                        combo.SelectedItem = MyEnum.MyEnum1;
                    }
                });

                page.SelectedEnum = MyEnum.MyEnum2;

                if (!Equals(combo.SelectedItem, MyEnum.MyEnum1))
                    throw new Exception($""Expected ComboBox.SelectedItem=MyEnum1, got {combo.SelectedItem}"");
                if (page.SelectedEnum != MyEnum.MyEnum1)
                    throw new Exception($""Expected SelectedEnum=MyEnum1, got {page.SelectedEnum}"");");
        }

        [TestMethod]
        public void TwoWayBinding_ConditionalXamlSameProperty_DisambiguatesGuardsAndCompiles()
        {
            const string conditionalNs =
                "xmlns:v3='http://schemas.microsoft.com/winfx/2006/xaml/presentation?IsApiContractPresent(Windows.Foundation.UniversalApiContract,3)' " +
                "xmlns:notv3='http://schemas.microsoft.com/winfx/2006/xaml/presentation?IsApiContractNotPresent(Windows.Foundation.UniversalApiContract,3)'";
            const string xaml = "<TextBox v3:Text='{x:Bind Code, Mode=TwoWay, UpdateSourceTrigger=PropertyChanged}' notv3:Text='{x:Bind SecondaryCode, Mode=TwoWay, UpdateSourceTrigger=PropertyChanged}'/>";

            foreach (CodeGenLanguage lang in new[] { CodeGenLanguage.CSharp, CodeGenLanguage.CppWinRT, CodeGenLanguage.Cpp, CodeGenLanguage.VisualBasic })
            {
                string code = GeneratePageCode(xaml, lang, conditionalNs);
                AssertGenerated(code, @"twoWayState_obj2_Text_IsApiContractPresent_Windows_Foundation_UniversalApiContract_3");
                AssertGenerated(code, @"twoWayState_obj2_Text_IsApiContractPresentNot_Windows_Foundation_UniversalApiContract_3");
                AssertGenerated(code, @"UpdateTwoWay_2_Text_IsApiContractPresent_Windows_Foundation_UniversalApiContract_3");
                AssertGenerated(code, @"UpdateTwoWay_2_Text_IsApiContractPresentNot_Windows_Foundation_UniversalApiContract_3");
                AssertGenerated(code, @"SetTwoWay_2_Text_IsApiContractPresent_Windows_Foundation_UniversalApiContract_3");
                AssertGenerated(code, @"SetTwoWay_2_Text_IsApiContractPresentNot_Windows_Foundation_UniversalApiContract_3");

                string diagnosticsCode = GeneratePageCode(xaml, lang, conditionalNs, enableDiagnostics: true);
                if (lang != CodeGenLanguage.CppWinRT) // It has no binding diagnostics.
                {
                    AssertGenerated(diagnosticsCode, @"isobj2Text_IsApiContractPresent_Windows_Foundation_UniversalApiContract_3Disabled");
                    AssertGenerated(diagnosticsCode, @"isobj2Text_IsApiContractPresentNot_Windows_Foundation_UniversalApiContract_3Disabled");
                }

                if (lang == CodeGenLanguage.CSharp)
                {
                    // Verify generated C# compiles cleanly with no duplicate field or method declarations.
                    const string harness = "public static class ConditionalHarness { public static void Run() {} }";
                    CompileGeneratedCSharpWithStubs(code, harness);
                    CompileGeneratedCSharpWithStubs(diagnosticsCode, harness);
                }
            }
        }

        // The first pass of the compiler declares these members, and it is not part of the generated code here.
        private static string CreateDeferredElementTypes(string elementType)
        {
            return $@"
namespace LibManagedDll
{{
    public partial class TwoWayEnumBindingPage
    {{
        private {elementType} deferred;
        partial void UnloadObject(Microsoft.UI.Xaml.DependencyObject unloadableObject);
        public void Unload() => UnloadObject(deferred);
    }}
}}";
        }

        [TestMethod]
        public void TwoWayBinding_DeferredElement_ValueThatWasNeverAssignedIsNotApplied()
        {
            RunCompiledScenario(
                "<StackPanel><TextBox x:Name='deferred' x:Load='False' Text='{x:Bind Model.Name, Mode=TwoWay, UpdateSourceTrigger=PropertyChanged}'/></StackPanel>",
                @"
                var page = new TwoWayEnumBindingPage();
                var bindings = ((IComponentConnector)page).GetBindingConnector(1, page);
                page.RaiseLoading();

                // The path of the binding is not resolved, so there is no value to apply when the element is loaded.
                var element = new TextBox();
                ((IComponentConnector)page).Connect(2, element);
                bindings.Connect(2, element);
                if (element.TextSetCount != 0)
                    throw new Exception($""Expected no value to be applied, got {element.TextSetCount} sets"");

                // It is not a value to restore either, when the element is loaded again.
                page.Unload();
                var reloaded = new TextBox();
                ((IComponentConnector)page).Connect(2, reloaded);
                bindings.Connect(2, reloaded);
                if (reloaded.TextSetCount != 0)
                    throw new Exception($""Expected no value to be applied after loading again, got {reloaded.TextSetCount} sets"");

                page.Model = new TwoWayModel { Name = ""Contoso"" };
                if (reloaded.Text != ""Contoso"")
                    throw new Exception($""Expected the value of the source to be applied, got '{reloaded.Text}'"");",
                CreateDeferredElementTypes("TextBox"));
        }

        [TestMethod]
        public void TwoWayBinding_DeferredElement_KeepsTheValueWhenLoadedAgain()
        {
            RunCompiledScenario(
                "<StackPanel><Slider x:Name='deferred' x:Load='False' Value='{x:Bind SliderValue, Mode=TwoWay}'/></StackPanel>",
                @"
                var page = new TwoWayEnumBindingPage();
                var bindings = ((IComponentConnector)page).GetBindingConnector(1, page);
                Slider Load()
                {
                    var slider = new Slider();
                    ((IComponentConnector)page).Connect(2, slider);
                    bindings.Connect(2, slider);
                    return slider;
                }

                var first = Load();
                page.RaiseLoading();
                first.Value = 75;
                if (page.SliderValue != 75)
                    throw new Exception($""Expected the source to be 75, got {page.SliderValue}"");

                // The value that was set while the element was loaded.
                page.Unload();
                var second = Load();
                if (second.Value != 75 || page.SliderValue != 75)
                    throw new Exception($""Expected 75 after loading again, got {second.Value} and {page.SliderValue}"");

                // The value that was set while the element was not loaded.
                page.Unload();
                page.SliderValue = 30;
                var third = Load();
                if (third.Value != 30 || page.SliderValue != 30)
                    throw new Exception($""Expected 30 after loading again, got {third.Value} and {page.SliderValue}"");

                // The binding still works in both directions.
                third.Value = 40;
                if (page.SliderValue != 40)
                    throw new Exception($""Expected the source to be 40, got {page.SliderValue}"");
                page.SliderValue = 60;
                if (third.Value != 60)
                    throw new Exception($""Expected the target to be 60, got {third.Value}"");",
                CreateDeferredElementTypes("Slider"));
        }

        [TestMethod]
        public void TwoWayBinding_LostFocusOnly_DoesNotEmitReentrancyGuards()
        {
            const string xaml = "<TextBox Text='{x:Bind Code, Mode=TwoWay}'/>";
            foreach (CodeGenLanguage lang in new[] { CodeGenLanguage.CSharp, CodeGenLanguage.CppWinRT, CodeGenLanguage.Cpp, CodeGenLanguage.VisualBasic })
            {
                string code = GeneratePageCode(xaml, lang);
                Assert.IsFalse(code.Contains("twoWayState_"),
                    $"LostFocus-only TwoWay binding should not emit two-way state fields for {lang}:{Environment.NewLine}{code}");
                Assert.IsFalse(code.Contains("SetTwoWay_"),
                    $"LostFocus-only TwoWay binding should not emit SetTwoWay helpers for {lang}:{Environment.NewLine}{code}");
            }
        }

        [TestMethod]
        public void TwoWayBinding_EmitsReentrancyGuard_CSharp()
        {
            string code = GeneratePageCode(
                "<ComboBox SelectedItem='{x:Bind SelectedEnum, Mode=TwoWay}'/>",
                CodeGenLanguage.CSharp);

            AssertGenerated(code, @"private struct TwoWayTargetUpdateState<T>");
            AssertGenerated(code, @"private static bool AreTwoWayTargetValuesEqual\(object left, object right\)");
            AssertGenerated(code, @"private TwoWayTargetUpdateState<global::System\.Object> twoWayState_obj2_SelectedItem;");
            AssertGenerated(code, @"private void UpdateTwoWay_2_SelectedItem\(\)\s*\{\s*if \(this\.initialized\)\s*\{\s*if \(this\.twoWayState_obj2_SelectedItem\.Depth > 0\)\s*\{\s*var currentTargetValue = this\.obj2\.SelectedItem;\s*if \(AreTwoWayTargetValuesEqual\(currentTargetValue, this\.twoWayState_obj2_SelectedItem\.TargetValue\)\)\s*\{\s*return;\s*\}\s*this\.twoWayState_obj2_SelectedItem\.TargetValue = currentTargetValue;\s*\}");
            AssertGenerated(code, @"private void SetTwoWay_2_SelectedItem\(");
        }

        [TestMethod]
        public void TwoWayBinding_EmitsReentrancyGuard_CppWinRT()
        {
            string code = GeneratePageCode(
                "<ComboBox SelectedItem='{x:Bind SelectedEnum, Mode=TwoWay}'/>",
                CodeGenLanguage.CppWinRT);

            AssertGenerated(code, @"struct TwoWayTargetUpdateState");
            AssertGenerated(code, @"struct TwoWayTargetUpdateScope");
            AssertGenerated(code, @"TwoWayTargetUpdateState<::winrt::Windows::Foundation::IInspectable> twoWayState_obj2_SelectedItem\{\};");
            AssertGenerated(code, @"void UpdateTwoWay_2_SelectedItem\(\)\s*\{\s*if \(IsInitialized\(\)\)\s*\{\s*if \(twoWayState_obj2_SelectedItem\.Depth > 0\)\s*\{\s*auto currentTargetValue = obj2\.SelectedItem\(\);\s*if \(AreBoxedValuesEqual<::winrt::LibManagedDll::MyEnum>\(currentTargetValue, twoWayState_obj2_SelectedItem\.TargetValue\)\)");
            AssertGenerated(code, @"void SetTwoWay_2_SelectedItem\(");
            AssertGenerated(code, @"std::is_floating_point_v<T>");
        }

        [TestMethod]
        public void TwoWayBinding_CppWinRT_NullableToObjectAndCompositeStructNaN()
        {
            string xaml = @"<StackPanel>
                <ContentControl Content='{x:Bind NullableInt, Mode=TwoWay}'/>
                <ContentControl Content='{x:Bind SelectedItemObject, Mode=TwoWay}'/>
                <ContentControl Content='{x:Bind NullableCustomStruct, Mode=TwoWay}'/>
                <dll:CustomStructHost TranslationVector='{x:Bind TranslationVector, Mode=TwoWay}'/>
            </StackPanel>";

            string code = GeneratePageCode(xaml, CodeGenLanguage.CppWinRT);

            // Nullable<int> -> IInspectable unboxes and compares payloads via AreBoxedValuesEqual<int32_t>.
            AssertGenerated(code, @"AreBoxedValuesEqual<int32_t>\(currentTargetValue, twoWayState_obj2_Content\.TargetValue\)");
            // Object-typed source -> IInspectable falls back to AreValuesEqual(IInspectable const&, IInspectable const&)
            // which handles IPropertyValue boxed payloads (including NaN) while preserving identity for ref objects.
            AssertGenerated(code, @"static bool AreValuesEqual\(::winrt::Windows::Foundation::IInspectable const& left, ::winrt::Windows::Foundation::IInspectable const& right\)");
            AssertGenerated(code, @"PropertyType::Double: return AreValuesEqual\(leftProp\.GetDouble\(\), rightProp\.GetDouble\(\)\);");
            // Nullable-only custom struct unwraps boxed type before IsValueType filtering and gets field-wise comparer.
            AssertGenerated(code, @"CompareValueStruct\(U const& left, U const& right, int\)\s*\{\s*return AreValuesEqual\(left\.Value, right\.Value\) && AreValuesEqual\(left\.Kind, right\.Kind\) && AreValuesEqual\(left\.Label, right\.Label\);");
            // Numerics Vector3 projects to float3 with lowercase x/y/z fields using NaN-safe AreValuesEqual.
            AssertGenerated(code, @"AreValuesEqual\(left\.x, right\.x\) && AreValuesEqual\(left\.y, right\.y\) && AreValuesEqual\(left\.z, right\.z\)");

            // C++/CX also maps Vector3/float3 fields to lowercase x/y/z and unwraps nullable custom structs.
            string cxCode = GeneratePageCode(xaml, CodeGenLanguage.Cpp);
            AssertGenerated(cxCode, @"AreValuesEqual\(left\.x, right\.x\) && AreValuesEqual\(left\.y, right\.y\) && AreValuesEqual\(left\.z, right\.z\)");
            AssertGenerated(cxCode, @"AreValuesEqual\(left\.Value, right\.Value\) && AreValuesEqual\(left\.Kind, right\.Kind\) && AreValuesEqual\(left\.Label, right\.Label\)");
        }

        [TestMethod]
        public void TwoWayBinding_EmitsReentrancyGuard_CppCX()
        {
            string code = GeneratePageCode(
                "<ComboBox SelectedItem='{x:Bind SelectedEnum, Mode=TwoWay}'/>",
                CodeGenLanguage.Cpp);

            AssertGenerated(code, @"struct TwoWayTargetUpdateState");
            AssertGenerated(code, @"struct TwoWayTargetUpdateScope");
            AssertGenerated(code, @"TwoWayTargetUpdateState<::Platform::Object\^> twoWayState_obj2_SelectedItem;");
            AssertGenerated(code, @"void UpdateTwoWay_2_SelectedItem\(\)\s*\{\s*if \(this->IsInitialized\(\)\)\s*\{\s*if \(this->twoWayState_obj2_SelectedItem\.Depth > 0\)\s*\{\s*auto currentTargetValue = this->obj2->SelectedItem;\s*if \(AreBoxedValuesEqual<::LibManagedDll::MyEnum>\(currentTargetValue, this->twoWayState_obj2_SelectedItem\.TargetValue\)\)\s*\{\s*return;\s*\}\s*this->twoWayState_obj2_SelectedItem\.TargetValue = currentTargetValue;\s*\}");
            AssertGenerated(code, @"void SetTwoWay_2_SelectedItem\(");
            AssertGenerated(code, @"CompareValueStruct");
        }

        [TestMethod]
        public void TwoWayBinding_EmitsReentrancyGuard_VisualBasic()
        {
            string code = GeneratePageCode(
                "<ComboBox SelectedItem='{x:Bind SelectedEnum, Mode=TwoWay}'/>",
                CodeGenLanguage.VisualBasic);

            AssertGenerated(code, @"Private Structure TwoWayTargetUpdateState\(Of T\)");
            AssertGenerated(code, @"Private Shared Function AreTwoWayTargetValuesEqual\(left As Global\.System\.Object, right As Global\.System\.Object\) As Boolean");
            AssertGenerated(code, @"Private twoWayState_obj2_SelectedItem As TwoWayTargetUpdateState\(Of Global\.System\.Object\)");
            AssertGenerated(code, @"Private Sub UpdateTwoWay_2_SelectedItem\(\)\s*If Me\.initialized Then\s*If Me\.twoWayState_obj2_SelectedItem\.Depth > 0 Then\s*Dim currentTargetValue As Global\.System\.Object = Me\.obj2\.SelectedItem\s*If AreTwoWayTargetValuesEqual\(currentTargetValue, Me\.twoWayState_obj2_SelectedItem\.TargetValue\) Then\s*Return\s*End If\s*Me\.twoWayState_obj2_SelectedItem\.TargetValue = currentTargetValue\s*End If");
            AssertGenerated(code, @"Private Sub SetTwoWay_2_SelectedItem\(");
        }

        [TestMethod]
        public void TwoWayBinding_OutdatedUpdate_SkipsWhatIsLeft()
        {
            const string twoWay = "<Slider Value='{x:Bind SliderValue, Mode=TwoWay}'/>";
            const string oneWay = "<Slider Value='{x:Bind SliderValue, Mode=OneWay}'/>";
            const string nameLength = "<ContentControl Content='{x:Bind Model.Name.Length, Mode=OneWay}'/>";
            const string name = "<TextBox Text='{x:Bind Model.Name, Mode=TwoWay, UpdateSourceTrigger=PropertyChanged, FallbackValue=none}'/>";
            const string detailName = "<TextBox Text='{x:Bind Model.Detail.Name, Mode=TwoWay, UpdateSourceTrigger=PropertyChanged, FallbackValue=none}'/>";
            const string title = "<TextBox Text='{x:Bind Model.Title, Mode=OneTime}'/>";
            const string amount = "<TextBox Text='{x:Bind FormatAmount(Amount), BindBack=ParseAmount, Mode=TwoWay, UpdateSourceTrigger=PropertyChanged}'/>";

            // start numbers an update of PATH, read gets the number for a change handler, and check is around a CALL that can be outdated.
            foreach (var (language, start, read, check) in new[]
            {
                (CodeGenLanguage.CSharp, @"int updateNumber = \+\+this\.updateNumber_PATH;", @"int updateNumber = bindings\.updateNumber_PATH;", @"if \(updateNumber == (this|bindings)\.updateNumber_PATH\)\s*\{[^}]*CALL\("),
                (CodeGenLanguage.CppWinRT, @"uint32_t const updateNumber = \+\+updateNumber_PATH;", @"uint32_t const updateNumber = updateNumber_PATH;", @"if \(updateNumber == updateNumber_PATH\)\s*\{[^}]*CALL\("),
                (CodeGenLanguage.Cpp, @"const unsigned int updateNumber = \+\+this->updateNumber_PATH;", @"const unsigned int updateNumber = this->updateNumber_PATH;", @"if \(updateNumber == this->updateNumber_PATH\)\s*\{[^}]*CALL\("),
                (CodeGenLanguage.VisualBasic, @"Me\.updateNumber_PATH \+= 1\s*Dim updateNumber As Long = Me\.updateNumber_PATH", @"Dim updateNumber As Long = bindings\.updateNumber_PATH", @"If updateNumber = (Me|bindings)\.updateNumber_PATH Then\s*(Me|bindings)\.CALL\("),
            })
            {
                void AssertCount(int expected, string code, string pattern, string path, string call = "")
                {
                    pattern = pattern.Replace("PATH", path).Replace("CALL", call);
                    Assert.AreEqual(expected, Regex.Matches(code, pattern, RegexOptions.Singleline).Count, $"{language}, matches of {pattern} in:{Environment.NewLine}{code}");
                }

                foreach (string first in new[] { twoWay, oneWay })
                {
                    string code = GeneratePageCode($"<StackPanel>{first}{twoWay}</StackPanel>", language);
                    AssertCount(1, code, start, "SliderValue");
                    AssertCount(1, code, check, "SliderValue", "SetTwoWay_3_Value");
                }

                // The targets of a child path are set first, so even the only target of the path itself can be outdated.
                // Values and fallback values are numbered together, because each can replace the other one.
                string nested = GeneratePageCode($"<StackPanel>{nameLength}{name}</StackPanel>", language);
                AssertCount(2, nested, start, "Model_Name");
                AssertCount(1, nested, check, "Model_Name", "Update_Model_Name_Length");
                AssertCount(2, nested, check, "Model_Name", "SetTwoWay_3_Text");

                // If the parent is replaced, its other child paths are skipped too: in its update and in its handler for "all properties".
                string siblings = GeneratePageCode($"<StackPanel>{name}{detailName}</StackPanel>", language);
                AssertCount(1, siblings, read, "Model");
                AssertCount(2, siblings, check, "Model", "Update_Model_Detail");
                AssertCount(3, siblings, check, "Model", "UpdateFallback_Model_Detail");

                // The number is taken before the function is called, because the function can change its argument.
                string function = GeneratePageCode(amount, language);
                AssertCount(1, function, start + @"((?!updateNumber).)*FormatAmount\(", @"M_FormatAmount_\d+");
                AssertCount(1, function, check, @"M_FormatAmount_\d+", "SetTwoWay_2_Text");

                // Without anything that can be outdated, the code stays as it was.
                foreach (string targets in new[] { twoWay, oneWay + oneWay, name + title })
                {
                    string code = GeneratePageCode($"<StackPanel>{targets}</StackPanel>", language);
                    Assert.IsFalse(code.Contains("updateNumber"), $"Unexpected update number for {language}:{Environment.NewLine}{code}");
                }
            }
        }

        [TestMethod]
        public void TwoWayBinding_CppCXValueStruct_GeneratesValueComparisonAndRuns()
        {
            string xaml = @"<StackPanel>
                <Border>
                    <Border.Background>
                        <SolidColorBrush Color='{x:Bind TintColor, Mode=TwoWay}'/>
                    </Border.Background>
                </Border>
                <ComboBox SelectedItem='{x:Bind TintColor, Mode=TwoWay}'/>
                <dll:CustomStructHost CustomStruct='{x:Bind CustomStruct, Mode=TwoWay}'/>
            </StackPanel>";

            string code = GeneratePageCode(xaml, CodeGenLanguage.Cpp);

            // Verify generated C++/CX emits field-by-field comparison for MyCustomValueStruct,
            // trivially-copyable memcmp fallback for Color/PODs without operator==, and never returns true blindly.
            AssertGenerated(code, @"CompareValueStruct\(const U& left, const U& right, int\)\s*\{\s*return AreValuesEqual\(left\.Value, right\.Value\) && AreValuesEqual\(left\.Kind, right\.Kind\) && AreValuesEqual\(left\.Label, right\.Label\);");
            AssertGenerated(code, @"std::is_trivially_copyable<T>::value.*::memcmp\(&left, &right, sizeof\(T\)\) == 0");
            AssertGenerated(code, @"AreBoxedValuesEqual<::Windows::UI::Color>");
            Assert.IsFalse(Regex.IsMatch(code, @"!HasEqualityOperator<T>::value,\s*bool>::type\s*AreValuesEqual\([^)]*\)\s*\{\s*return true;\s*\}", RegexOptions.Singleline),
                $"C++/CX AreValuesEqual must not treat all non-operator== value structs as equal:{Environment.NewLine}{code}");

            // Extract the exact generated helper declarations (TwoWayTargetUpdateState through AreBoxedValuesEqual)
            // directly from the compiler output and compile + execute them with MSVC /ZW.
            Match helperMatch = Regex.Match(
                code,
                @"(    template <typename T>\s*struct TwoWayTargetUpdateState.*?    static bool AreBoxedValuesEqual\(::Platform::Object\^ left, ::Platform::Object\^ right\)\s*\{.*?\n    \})",
                RegexOptions.Singleline);
            Assert.IsTrue(helperMatch.Success, $"Could not extract generated C++/CX helpers from:{Environment.NewLine}{code}");
            string generatedHelpers = helperMatch.Groups[1].Value;

            CompileAndRunCppCXTest(generatedHelpers);
        }

        private static void CompileAndRunCppCXTest(string generatedHelpers)
        {
            string tempDir = Path.Combine(Path.GetTempPath(), "XamlCompilerCppCXTwoWayTest-" + Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(tempDir);
            try
            {
                string srcPath = Path.Combine(tempDir, "cx_runtime_test.cpp");
                string exePath = Path.Combine(tempDir, "cx_runtime_test.exe");
                string cppSource = $@"
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <cmath>
#include <limits>
#include <new>
#include <type_traits>
#include <vector>
#include <functional>
#include <windows.h>
#include <roapi.h>

namespace LibManagedDll
{{
    public value struct MyCustomValueStruct
    {{
        double Value;
        int Kind;
        ::Platform::String^ Label;
    }};

    public ref class ValueEqualRefItem sealed
    {{
    public:
        property int Id;
        ValueEqualRefItem(int id) {{ Id = id; }}
        bool Equals(::Platform::Object^ other)
        {{
            auto item = dynamic_cast<ValueEqualRefItem^>(other);
            return item != nullptr && item->Id == Id;
        }}
    }};
}}

struct GeneratedHarness
{{
{generatedHelpers}

    TwoWayTargetUpdateState<::Windows::UI::Color> colorState;
    TwoWayTargetUpdateState<::Platform::Object^> boxedColorState;
    TwoWayTargetUpdateState<::LibManagedDll::MyCustomValueStruct> structState;

    ::Windows::UI::Color targetColor{{ 0, 0, 0, 0 }};
    ::Windows::UI::Color sourceColor{{ 0, 0, 0, 0 }};
    int colorSourceWrites = 0;
    std::vector<std::function<void()>> colorCallbacks;
    std::function<::Windows::UI::Color(::Windows::UI::Color)> colorCoercer;

    void SetTargetColor(::Windows::UI::Color value)
    {{
        if (colorCoercer) value = colorCoercer(value);
        targetColor = value;
        for (auto& cb : colorCallbacks) cb();
    }}

    void UpdateTwoWayColor()
    {{
        if (colorState.Depth > 0)
        {{
            auto currentTargetValue = targetColor;
            if (AreValuesEqual(currentTargetValue, colorState.TargetValue))
            {{
                return;
            }}
            colorState.TargetValue = currentTargetValue;
        }}
        ++colorSourceWrites;
        sourceColor = targetColor;
    }}

    void SetTwoWayColor(::Windows::UI::Color value)
    {{
        TwoWayTargetUpdateScope<::Windows::UI::Color> scope(colorState, value);
        SetTargetColor(value);
    }}

    ::Platform::Object^ targetBoxedColor = nullptr;
    ::Windows::UI::Color sourceBoxedColor{{ 0, 0, 0, 0 }};
    int boxedColorSourceWrites = 0;
    std::function<::Platform::Object^(::Platform::Object^)> boxedCoercer;

    void UpdateTwoWayBoxedColor()
    {{
        if (boxedColorState.Depth > 0)
        {{
            auto currentTargetValue = targetBoxedColor;
            if (AreBoxedValuesEqual<::Windows::UI::Color>(currentTargetValue, boxedColorState.TargetValue))
            {{
                return;
            }}
            boxedColorState.TargetValue = currentTargetValue;
        }}
        ++boxedColorSourceWrites;
        sourceBoxedColor = safe_cast<::Platform::IBox<::Windows::UI::Color>^>(targetBoxedColor)->Value;
    }}

    void SetTwoWayBoxedColor(::Platform::Object^ value)
    {{
        TwoWayTargetUpdateScope<::Platform::Object^> scope(boxedColorState, value);
        targetBoxedColor = boxedCoercer ? boxedCoercer(value) : value;
        UpdateTwoWayBoxedColor();
    }}

    ::LibManagedDll::MyCustomValueStruct targetStruct{{ 0.0, 0, nullptr }};
    ::LibManagedDll::MyCustomValueStruct sourceStruct{{ 0.0, 0, nullptr }};
    int structSourceWrites = 0;
    std::function<::LibManagedDll::MyCustomValueStruct(::LibManagedDll::MyCustomValueStruct)> structCoercer;

    void UpdateTwoWayStruct()
    {{
        if (structState.Depth > 0)
        {{
            auto currentTargetValue = targetStruct;
            if (AreValuesEqual(currentTargetValue, structState.TargetValue))
            {{
                return;
            }}
            structState.TargetValue = currentTargetValue;
        }}
        ++structSourceWrites;
        sourceStruct = targetStruct;
    }}

    void SetTwoWayStruct(::LibManagedDll::MyCustomValueStruct value)
    {{
        TwoWayTargetUpdateScope<::LibManagedDll::MyCustomValueStruct> scope(structState, value);
        targetStruct = structCoercer ? structCoercer(value) : value;
        UpdateTwoWayStruct();
    }}
}};

int main()
{{
    RoInitialize(RO_INIT_MULTITHREADED);
    GeneratedHarness h;
    h.colorCallbacks.push_back([&]() {{ h.UpdateTwoWayColor(); }});

    // 1. Unchanged Color echo is suppressed.
    ::Windows::UI::Color semi{{ 128, 10, 20, 30 }};
    h.sourceColor = semi;
    h.SetTwoWayColor(semi);
    if (h.colorSourceWrites != 0) {{ printf(""FAIL: echo wrote back %d times\n"", h.colorSourceWrites); ExitProcess(1); }}

    // 2. Coerced Color (alpha 128 -> 255) writes back synchronously before subsequent callbacks run.
    unsigned char observedAlphaInLaterCallback = 0;
    h.colorCallbacks.push_back([&]() {{ observedAlphaInLaterCallback = h.sourceColor.A; }});
    h.colorCoercer = [](::Windows::UI::Color c) {{ c.A = 255; return c; }};
    h.sourceColor = semi;
    h.SetTwoWayColor(semi);
    if (h.colorSourceWrites != 1) {{ printf(""FAIL: coerced Color writes=%d\n"", h.colorSourceWrites); ExitProcess(2); }}
    if (h.sourceColor.A != 255) {{ printf(""FAIL: sourceColor.A=%u\n"", h.sourceColor.A); ExitProcess(3); }}
    if (observedAlphaInLaterCallback != 255) {{ printf(""FAIL: later callback saw alpha=%u\n"", observedAlphaInLaterCallback); ExitProcess(4); }}

    // 3. Nested target update during Color forward push is preserved.
    h.colorCoercer = nullptr;
    h.colorCallbacks.clear();
    bool redirected = false;
    h.colorCallbacks.push_back([&]() {{
        if (!redirected && h.targetColor.A == 128)
        {{
            redirected = true;
            ::Windows::UI::Color nested{{ 64, 1, 2, 3 }};
            h.sourceColor = nested;
            h.SetTwoWayColor(nested);
            ::Windows::UI::Color mutated{{ 200, 1, 2, 3 }};
            h.SetTargetColor(mutated);
        }}
    }});
    h.colorCallbacks.push_back([&]() {{ h.UpdateTwoWayColor(); }});
    h.sourceColor = semi;
    h.SetTwoWayColor(semi);
    if (h.sourceColor.A != 200 || h.sourceColor.R != 1) {{ printf(""FAIL: nested Color A=%u R=%u\n"", h.sourceColor.A, h.sourceColor.R); ExitProcess(5); }}

    // 4. Boxed IBox<Color>^ echo suppressed and alpha 128 -> 255 coercion propagated.
    h.sourceBoxedColor = semi;
    h.SetTwoWayBoxedColor(semi);
    if (h.boxedColorSourceWrites != 0) {{ printf(""FAIL: boxed Color echo writes=%d\n"", h.boxedColorSourceWrites); ExitProcess(6); }}
    h.boxedCoercer = [](::Platform::Object^ v) -> ::Platform::Object^ {{
        auto c = safe_cast<::Platform::IBox<::Windows::UI::Color>^>(v)->Value;
        c.A = 255;
        return c;
    }};
    h.SetTwoWayBoxedColor(semi);
    if (h.boxedColorSourceWrites != 1 || h.sourceBoxedColor.A != 255) {{ printf(""FAIL: boxed Color coercion writes=%d A=%u\n"", h.boxedColorSourceWrites, h.sourceBoxedColor.A); ExitProcess(7); }}

    // 5. Custom value struct with double NaN, tail padding, and Platform::String^ field.
    double nanVal = std::numeric_limits<double>::quiet_NaN();
    ::LibManagedDll::MyCustomValueStruct s1{{ nanVal, 7, ref new ::Platform::String(L""abc"") }};
    h.structCoercer = [&](::LibManagedDll::MyCustomValueStruct) {{
        // Distinct Platform::String^ instance with identical contents + NaN + same Kind => equal.
        return ::LibManagedDll::MyCustomValueStruct{{ nanVal, 7, ref new ::Platform::String(L""abc"") }};
    }};
    h.SetTwoWayStruct(s1);
    if (h.structSourceWrites != 0) {{ printf(""FAIL: equal custom struct writes=%d\n"", h.structSourceWrites); ExitProcess(8); }}

    h.structCoercer = [&](::LibManagedDll::MyCustomValueStruct s) {{
        s.Label = ref new ::Platform::String(L""coerced"");
        return s;
    }};
    h.SetTwoWayStruct(s1);
    if (h.structSourceWrites != 1 || h.sourceStruct.Label == nullptr || wcscmp(h.sourceStruct.Label->Data(), L""coerced"") != 0) {{ printf(""FAIL: coerced custom struct writes=%d\n"", h.structSourceWrites); ExitProcess(9); }}

    // 6. Composite struct with NaN + changed finite field (Kind: 7 -> 8) must NOT be suppressed.
    h.structSourceWrites = 0;
    h.structCoercer = [&](::LibManagedDll::MyCustomValueStruct s) {{
        s.Kind = 8;
        return s;
    }};
    h.SetTwoWayStruct(s1);
    if (h.structSourceWrites != 1 || h.sourceStruct.Kind != 8) {{ printf(""FAIL: NaN+changed Kind writes=%d Kind=%d\n"", h.structSourceWrites, h.sourceStruct.Kind); ExitProcess(10); }}

    // 7. Distinct ref objects compare by identity in AreValuesEqual(T^, T^), even when Equals returns true; strings compare by value.
    auto refA = ref new ::LibManagedDll::ValueEqualRefItem(1);
    auto refB = ref new ::LibManagedDll::ValueEqualRefItem(1);
    if (!refA->Equals(refB)) {{ printf(""FAIL: precondition refA->Equals(refB)\n""); ExitProcess(11); }}
    if (GeneratedHarness::AreValuesEqual(refA, refB)) {{ printf(""FAIL: distinct ref objects must compare by identity\n""); ExitProcess(12); }}
    if (GeneratedHarness::AreValuesEqual(static_cast<::Platform::Object^>(refA), static_cast<::Platform::Object^>(refB))) {{ printf(""FAIL: distinct ref objects via Object^ must compare by identity\n""); ExitProcess(13); }}
    if (!GeneratedHarness::AreValuesEqual(ref new ::Platform::String(L""same""), ref new ::Platform::String(L""same""))) {{ printf(""FAIL: equal strings must compare equal\n""); ExitProcess(14); }}

    printf(""CX_RUNTIME_TEST_PASS\n"");
    ExitProcess(0);
}}
";
                File.WriteAllText(srcPath, cppSource);

                string devCmd = FindVsDevCmd();
                bool hasClInPath = !string.IsNullOrEmpty(Environment.GetEnvironmentVariable("VCToolsInstallDir"));
                string compileArgs = hasClInPath
                    ? $"/c cl /nologo /ZW /EHsc \"{srcPath}\" /Fe:\"{exePath}\" /link vccorlib.lib runtimeobject.lib"
                    : $"/c call \"{devCmd}\" -arch=amd64 -no_logo >nul && cl /nologo /ZW /EHsc \"{srcPath}\" /Fe:\"{exePath}\" /link vccorlib.lib runtimeobject.lib";

                RunProcessOrFail("cmd.exe", compileArgs, tempDir, "Compile C++/CX runtime test");
                string runOutput = RunProcessOrFail(exePath, string.Empty, tempDir, "Execute C++/CX runtime test");
                Assert.IsTrue(runOutput.Contains("CX_RUNTIME_TEST_PASS"), $"Unexpected C++/CX runtime output: {runOutput}");
            }
            finally
            {
                try { Directory.Delete(tempDir, true); } catch { }
            }
        }

        private static string FindVsDevCmd()
        {
            string vsInstallDir = Environment.GetEnvironmentVariable("VSINSTALLDIR");
            if (!string.IsNullOrEmpty(vsInstallDir))
            {
                string candidate = Path.Combine(vsInstallDir, "Common7", "Tools", "VsDevCmd.bat");
                if (File.Exists(candidate)) return candidate;
            }

            string vswhere = Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86),
                "Microsoft Visual Studio", "Installer", "vswhere.exe");
            if (File.Exists(vswhere))
            {
                string installPath = RunProcessOrFail(
                    vswhere,
                    "-latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath",
                    Path.GetTempPath(),
                    "Locate Visual Studio via vswhere").Trim();
                if (!string.IsNullOrEmpty(installPath))
                {
                    string candidate = Path.Combine(installPath, "Common7", "Tools", "VsDevCmd.bat");
                    if (File.Exists(candidate)) return candidate;
                }
            }

            Assert.Inconclusive("Could not locate VsDevCmd.bat or MSVC C++/CX compiler (cl.exe); skipping C++/CX runtime execution check.");
            return null;
        }

        private static string RunProcessOrFail(string fileName, string arguments, string workingDirectory, string stepName)
        {
            var psi = new System.Diagnostics.ProcessStartInfo
            {
                FileName = fileName,
                Arguments = arguments,
                WorkingDirectory = workingDirectory,
                RedirectStandardOutput = true,
                RedirectStandardError = true,
                UseShellExecute = false,
                CreateNoWindow = true
            };
            using (var process = System.Diagnostics.Process.Start(psi))
            {
                Assert.IsNotNull(process, $"Failed to start {stepName}.");
                var stdoutTask = process.StandardOutput.ReadToEndAsync();
                var stderrTask = process.StandardError.ReadToEndAsync();
                if (!process.WaitForExit(120000))
                {
                    try
                    {
                        process.Kill(entireProcessTree: true);
                    }
                    catch (InvalidOperationException)
                    {
                    }
                    process.WaitForExit(5000);
                    System.Threading.Tasks.Task.WhenAll(stdoutTask, stderrTask).Wait(5000);
                    string partialStdout = stdoutTask.IsCompleted ? stdoutTask.Result : string.Empty;
                    string partialStderr = stderrTask.IsCompleted ? stderrTask.Result : string.Empty;
                    Assert.Fail($"{stepName} timed out.{Environment.NewLine}STDOUT:{Environment.NewLine}{partialStdout}{Environment.NewLine}STDERR:{Environment.NewLine}{partialStderr}");
                }
                process.WaitForExit();
                string stdout = stdoutTask.Result;
                string stderr = stderrTask.Result;
                Assert.AreEqual(0, process.ExitCode,
                    $"{stepName} failed (exit {process.ExitCode}):{Environment.NewLine}STDOUT:{Environment.NewLine}{stdout}{Environment.NewLine}STDERR:{Environment.NewLine}{stderr}");
                return stdout;
            }
        }

        [TestMethod]
        public void TwoWayBinding_AttachedPropertiesWithSameName_DisambiguatesFlags()
        {
            string xaml = "<Grid Grid.Row='{x:Bind RowIndex, Mode=TwoWay}' dll:CustomAttachedRow.Row='{x:Bind SecondaryRowIndex, Mode=TwoWay}'/>";
            foreach (CodeGenLanguage lang in new[] { CodeGenLanguage.CSharp, CodeGenLanguage.CppWinRT, CodeGenLanguage.Cpp, CodeGenLanguage.VisualBasic })
            {
                string code = GeneratePageCode(xaml, lang);
                AssertGenerated(code, @"twoWayState_obj2_Microsoft_UI_Xaml_Controls_Grid_Row");
                AssertGenerated(code, @"twoWayState_obj2_LibManagedDll_CustomAttachedRow_Row");
                AssertGenerated(code, @"UpdateTwoWay_2_Microsoft_UI_Xaml_Controls_Grid_Row");
                AssertGenerated(code, @"UpdateTwoWay_2_LibManagedDll_CustomAttachedRow_Row");

                if (lang != CodeGenLanguage.CppWinRT) // It has no binding diagnostics.
                {
                    string diagnosticsCode = GeneratePageCode(xaml, lang, enableDiagnostics: true);
                    AssertGenerated(diagnosticsCode, @"isobj2Microsoft_UI_Xaml_Controls_Grid_RowDisabled");
                    AssertGenerated(diagnosticsCode, @"isobj2LibManagedDll_CustomAttachedRow_RowDisabled");
                }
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
                Assert.IsFalse(code.Contains("twoWayState_"),
                    $"Non-TwoWay bindings should not emit two-way state fields for {lang}:{Environment.NewLine}{code}");
                Assert.IsFalse(code.Contains("TwoWayTargetUpdateState"),
                    $"Non-TwoWay bindings should not emit TwoWayTargetUpdateState for {lang}:{Environment.NewLine}{code}");
            }
        }
    }
}
