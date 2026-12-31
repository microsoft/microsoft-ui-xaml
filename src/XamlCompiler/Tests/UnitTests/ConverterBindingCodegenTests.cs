// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using Microsoft.VisualStudio.TestTools.UnitTesting;
using System;
using System.Collections.Generic;
using System.Text.RegularExpressions;
using Win8Xaml.CompilerProxies;

namespace UnitTests
{
    /// <summary>
    /// Codegen tests for x:Bind bindings that use a converter. IValueConverter.Convert and ConvertBack
    /// may return DependencyProperty.UnsetValue to say they have no value (GitHub issue #8794). That
    /// object is not an instance of the target or source type, so the generated code has to check
    /// for it before it casts the result: Convert falls back to FallbackValue or leaves the target
    /// unchanged, and ConvertBack leaves the source unchanged, as {Binding} does.
    /// </summary>
    [TestClass]
    public class ConverterBindingCodegenTests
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

            var context = new CodeGeneratorProjectContext(new Version(KnownVersions.Latest), "ConverterBindingCodegen");
            DirectUISchemaContext schema = _testHelper.LoadSchema(SchemaMode.ManagedRuntime | SchemaMode.LoadUserDll);
            List<FileNameAndContentPair> pairs = _testHelper.GenerateCodeBehind(
                context, new List<string> { page }, schema, language);

            Assert.AreEqual(1, pairs.Count);
            return pairs[0].Contents;
        }

        private static void AssertGenerated(string code, string pattern)
        {
            Assert.IsTrue(Regex.IsMatch(code, pattern),
                String.Format("Generated code does not match '{0}':{1}{2}", pattern, Environment.NewLine, code));
        }

        private static void AssertNotGenerated(string code, string pattern, string reason)
        {
            Assert.IsFalse(Regex.IsMatch(code, pattern),
                String.Format("{0} Generated code matches '{1}':{2}{3}", reason, pattern, Environment.NewLine, code));
        }

        private const string VisibilityBinding =
            "<TextBlock Visibility='{x:Bind StringProperty, Converter={StaticResource HideConverter}}'/>";

        private const string FallbackBinding =
            "<TextBlock Visibility='{x:Bind StringProperty, Converter={StaticResource HideConverter}, FallbackValue=Collapsed}'/>";

        private const string TwoWayText =
            "<TextBox Text='{x:Bind StringProperty, Mode=TwoWay, Converter={StaticResource TextConverter}}'/>";

        private const string UnsetValueCast =
            "The converter result is cast to the target type without a check for DependencyProperty.UnsetValue.";

        [TestMethod]
        public void Converter_UnsetValueIsNotCastToTarget()
        {
            string code = GenerateBindings(VisibilityBinding, CodeGenLanguage.CSharp);

            AssertNotGenerated(code, @"\(global::Microsoft\.UI\.Xaml\.Visibility\)this\.LookupConverter\(", UnsetValueCast);
            AssertGenerated(code,
                @"object (obj\d+_Visibility_Microsoft_UI_Xaml_UIElement_ConverterResult) = this\.LookupConverter\(""HideConverter""\)\.Convert\(obj, typeof\(global::Microsoft\.UI\.Xaml\.Visibility\), null, null\);\s*" +
                @"if \(\1 != global::Microsoft\.UI\.Xaml\.DependencyProperty\.UnsetValue\)\s*\{\s*" +
                @"XamlBindingSetters\.Set_Microsoft_UI_Xaml_UIElement_Visibility\(this\.obj\d+, \(global::Microsoft\.UI\.Xaml\.Visibility\)\1\);\s*" +
                @"\}(?!\s*else)");
        }

        [TestMethod]
        public void Converter_UnsetValueIsNotCastToTarget_VisualBasic()
        {
            string code = GenerateBindings(VisibilityBinding, CodeGenLanguage.VisualBasic);

            AssertNotGenerated(code, @"DirectCast\(Me\.LookupConverter\(", UnsetValueCast);
            AssertGenerated(code,
                @"Dim (obj\d+_Visibility_Microsoft_UI_Xaml_UIElement_ConverterResult) As Object = Me\.LookupConverter\(""HideConverter""\)\.Convert\(obj, GetType\(Global\.Microsoft\.UI\.Xaml\.Visibility\), Nothing, Nothing\)\s*" +
                @"If \1 IsNot Global\.Microsoft\.UI\.Xaml\.DependencyProperty\.UnsetValue Then\s*" +
                @"XamlBindingSetters\.Set_Microsoft_UI_Xaml_UIElement_Visibility\(Me\.obj\d+, DirectCast\(\1,Global\.Microsoft\.UI\.Xaml\.Visibility\)\)\s*" +
                @"End If");
        }

        [TestMethod]
        public void Converter_UnsetValueIsNotCastToTarget_CppCX()
        {
            string code = GenerateBindings(VisibilityBinding, CodeGenLanguage.Cpp);

            AssertNotGenerated(code, @"safe_cast<[^>]*>\(this->LookupConverter\(", UnsetValueCast);
            AssertGenerated(code,
                @"::Platform::Object\^ (obj\d+_Visibility_Microsoft_UI_Xaml_UIElement_ConverterResult) = this->LookupConverter\(""HideConverter""\)->Convert\(obj, ::Microsoft::UI::Xaml::Visibility::typeid, nullptr, nullptr\);\s*" +
                @"if \(\1 != ::Microsoft::UI::Xaml::DependencyProperty::UnsetValue\)\s*\{\s*" +
                @"Set_Microsoft_UI_Xaml_UIElement_Visibility\(this->obj\d+, safe_cast<::Microsoft::UI::Xaml::Visibility>\(\1\)\);\s*" +
                @"\}");
        }

        [TestMethod]
        public void Converter_UnsetValueIsNotCastToTarget_CppWinRT()
        {
            string code = GenerateBindings(VisibilityBinding, CodeGenLanguage.CppWinRT);

            AssertNotGenerated(code, @"::winrt::unbox_value<[^>]*>\(LookupConverter\(", UnsetValueCast);
            AssertGenerated(code,
                @"::winrt::Windows::Foundation::IInspectable (obj\d+_Visibility_Microsoft_UI_Xaml_UIElement_ConverterResult) = LookupConverter\(L""HideConverter""\)\.Convert\(::winrt::box_value\(obj\), ::winrt::xaml_typename<::winrt::Microsoft::UI::Xaml::Visibility>\(\), nullptr, ::winrt::hstring\{\}\);\s*" +
                @"if \(\1 != ::winrt::Microsoft::UI::Xaml::DependencyProperty::UnsetValue\(\)\)\s*\{\s*" +
                @"Set_Microsoft_UI_Xaml_UIElement_Visibility\(obj\d+, ::winrt::unbox_value<::winrt::Microsoft::UI::Xaml::Visibility>\(\1\)\);\s*" +
                @"\}");
        }

        [TestMethod]
        public void Converter_UnsetValueUsesFallbackValue()
        {
            string code = GenerateBindings(
                "<TextBlock Visibility='{x:Bind StringProperty, Converter={StaticResource HideConverter}, FallbackValue=Collapsed}'/>",
                CodeGenLanguage.CSharp);

            AssertNotGenerated(code, @"\(global::Microsoft\.UI\.Xaml\.Visibility\)this\.LookupConverter\(", UnsetValueCast);
            AssertGenerated(code,
                @"if \((obj\d+_Visibility_Microsoft_UI_Xaml_UIElement_ConverterResult) != global::Microsoft\.UI\.Xaml\.DependencyProperty\.UnsetValue\)\s*\{\s*" +
                @"XamlBindingSetters\.Set_Microsoft_UI_Xaml_UIElement_Visibility\(this\.obj\d+, \(global::Microsoft\.UI\.Xaml\.Visibility\)\1\);\s*" +
                @"\}\s*else\s*\{\s*" +
                @"XamlBindingSetters\.Set_Microsoft_UI_Xaml_UIElement_Visibility\(this\.obj\d+, [^;]*Collapsed[^;]*\);\s*" +
                @"\}");
        }

        [TestMethod]
        public void Converter_ObjectTargetStillReceivesConverterResult()
        {
            string code = GenerateBindings(
                "<ContentControl Content='{x:Bind StringProperty, Converter={StaticResource HideConverter}}'/>",
                CodeGenLanguage.CSharp);

            // UnsetValue can be cast to object, and a dependency property clears its value when it
            // is set to UnsetValue, so object-typed targets keep the code they had before.
            AssertNotGenerated(code, @"ConverterResult", "An object-typed target does not need the UnsetValue check.");
            AssertGenerated(code,
                @"XamlBindingSetters\.Set_Microsoft_UI_Xaml_Controls_ContentControl_Content\(this\.obj\d+, \([^()]*\)this\.LookupConverter\(""HideConverter""\)\.Convert\(obj, ");
        }

        [TestMethod]
        public void Converter_AttachedPropertiesWithSameNameUseDistinctResults()
        {
            string code = GenerateBindings(
                "<TextBlock Grid.ColumnSpan='{x:Bind StringProperty, Converter={StaticResource SpanConverter}}' " +
                "VariableSizedWrapGrid.ColumnSpan='{x:Bind StringProperty, Converter={StaticResource SpanConverter}}'/>",
                CodeGenLanguage.CSharp);

            AssertGenerated(code, @"object obj\d+_ColumnSpan_Microsoft_UI_Xaml_Controls_Grid_ConverterResult = ");
            AssertGenerated(code, @"object obj\d+_ColumnSpan_Microsoft_UI_Xaml_Controls_VariableSizedWrapGrid_ConverterResult = ");
        }

        [TestMethod]
        public void Converter_UnsetValueUsesFallbackValue_VisualBasic()
        {
            string code = GenerateBindings(FallbackBinding, CodeGenLanguage.VisualBasic);

            AssertNotGenerated(code, @"DirectCast\(Me\.LookupConverter\(", UnsetValueCast);
            AssertGenerated(code,
                @"If (obj\d+_Visibility_Microsoft_UI_Xaml_UIElement_ConverterResult) IsNot Global\.Microsoft\.UI\.Xaml\.DependencyProperty\.UnsetValue Then\s*" +
                @"XamlBindingSetters\.Set_Microsoft_UI_Xaml_UIElement_Visibility\(Me\.obj\d+, DirectCast\(\1,Global\.Microsoft\.UI\.Xaml\.Visibility\)\)\s*" +
                @"Else\s*" +
                @"XamlBindingSetters\.Set_Microsoft_UI_Xaml_UIElement_Visibility\(Me\.obj\d+, [^\r\n]*Collapsed[^\r\n]*\)\s*" +
                @"End If");
        }

        [TestMethod]
        public void Converter_UnsetValueUsesFallbackValue_CppCX()
        {
            string code = GenerateBindings(FallbackBinding, CodeGenLanguage.Cpp);

            AssertNotGenerated(code, @"safe_cast<[^>]*>\(this->LookupConverter\(", UnsetValueCast);
            AssertGenerated(code,
                @"if \((obj\d+_Visibility_Microsoft_UI_Xaml_UIElement_ConverterResult) != ::Microsoft::UI::Xaml::DependencyProperty::UnsetValue\)\s*\{\s*" +
                @"Set_Microsoft_UI_Xaml_UIElement_Visibility\(this->obj\d+, safe_cast<::Microsoft::UI::Xaml::Visibility>\(\1\)\);\s*" +
                @"\}\s*else\s*\{\s*" +
                @"Set_Microsoft_UI_Xaml_UIElement_Visibility\(this->obj\d+, [^;]*Collapsed[^;]*\);\s*" +
                @"\}");
        }

        [TestMethod]
        public void Converter_UnsetValueUsesFallbackValue_CppWinRT()
        {
            string code = GenerateBindings(FallbackBinding, CodeGenLanguage.CppWinRT);

            AssertNotGenerated(code, @"::winrt::unbox_value<[^>]*>\(LookupConverter\(", UnsetValueCast);
            AssertGenerated(code,
                @"if \((obj\d+_Visibility_Microsoft_UI_Xaml_UIElement_ConverterResult) != ::winrt::Microsoft::UI::Xaml::DependencyProperty::UnsetValue\(\)\)\s*\{\s*" +
                @"Set_Microsoft_UI_Xaml_UIElement_Visibility\(obj\d+, ::winrt::unbox_value<::winrt::Microsoft::UI::Xaml::Visibility>\(\1\)\);\s*" +
                @"\}\s*else\s*\{\s*" +
                @"Set_Microsoft_UI_Xaml_UIElement_Visibility\(obj\d+, [^;]*Collapsed[^;]*\);\s*" +
                @"\}");
        }

        [TestMethod]
        public void Converter_UnsetValueDoesNotChangeXLoad()
        {
            string code = GenerateBindings(
                "<TextBlock x:Name='Loadable' x:Load='{x:Bind StringProperty, Converter={StaticResource LoadConverter}}'/>",
                CodeGenLanguage.CSharp);

            // x:Load is a bool target: UnsetValue must neither load nor unload the element.
            AssertNotGenerated(code, @"\(global::System\.Boolean\)this\.LookupConverter\(", UnsetValueCast);
            AssertGenerated(code,
                @"object (obj\d+_\w+_ConverterResult) = this\.LookupConverter\(""LoadConverter""\)\.Convert\(obj, typeof\(global::System\.Boolean\), null, null\);\s*" +
                @"if \(\1 != global::Microsoft\.UI\.Xaml\.DependencyProperty\.UnsetValue\)\s*\{\s*this\.\w+DeferredValue = \(global::System\.Boolean\)\1;\s*" +
                @"if \(\(global::System\.Boolean\)\1\)\s*\{\s*dataRoot\.FindName\(""Loadable""\);\s*\}\s*" +
                @"else\s*\{\s*dataRoot\.UnloadObject\(this\.obj\d+\);\s*\}\s*" +
                @"\}");
        }

        [TestMethod]
        public void Converter_UnsetValueDoesNotOverwriteDeferredValue()
        {
            string code = GenerateBindings(
                "<StackPanel x:Name='Panel' x:Load='False'>" +
                "<TextBlock Visibility='{x:Bind StringProperty, Converter={StaticResource HideConverter}}'/></StackPanel>",
                CodeGenLanguage.CSharp);

            // While the element is not loaded the converted value is stored and applied when it loads;
            // UnsetValue must not be stored either.
            AssertNotGenerated(code, @"\(global::Microsoft\.UI\.Xaml\.Visibility\)this\.LookupConverter\(", UnsetValueCast);
            AssertGenerated(code,
                @"if \((obj\d+_Visibility_Microsoft_UI_Xaml_UIElement_ConverterResult) != global::Microsoft\.UI\.Xaml\.DependencyProperty\.UnsetValue\)\s*\{\s*" +
                @"if \(this\.obj\d+ != null\)\s*\{\s*" +
                @"XamlBindingSetters\.Set_Microsoft_UI_Xaml_UIElement_Visibility\(this\.obj\d+, \(global::Microsoft\.UI\.Xaml\.Visibility\)\1\);\s*" +
                @"\}\s*else\s*\{\s*" +
                @"this\.obj\d+VisibilityDeferredValue = \(global::Microsoft\.UI\.Xaml\.Visibility\)\1;\s*" +
                @"\}\s*\}");
        }

        [TestMethod]
        public void ConvertBack_UnsetValueIsNotWrittenToSource_VisualBasic()
        {
            string code = GenerateBindings(TwoWayText, CodeGenLanguage.VisualBasic);

            AssertNotGenerated(code, @"DirectCast\(Me\.LookupConverter\(""TextConverter""\)\.ConvertBack\(", UnsetValueCast);
            AssertGenerated(code,
                @"Dim (obj\d+_Text_Microsoft_UI_Xaml_Controls_TextBox_ConverterResult) As Object = Me\.LookupConverter\(""TextConverter""\)\.ConvertBack\(Me\.obj\d+\.Text, GetType\(Global\.System\.String\), Nothing, Nothing\)\s*" +
                @"If \1 IsNot Global\.Microsoft\.UI\.Xaml\.DependencyProperty\.UnsetValue Then\s*" +
                @"[^\r\n]*StringProperty = DirectCast\(\1,Global\.System\.String\)\s*" +
                @"End If");
        }

        [TestMethod]
        public void ConvertBack_UnsetValueIsNotWrittenToSource_CppCX()
        {
            string code = GenerateBindings(TwoWayText, CodeGenLanguage.Cpp);

            AssertNotGenerated(code, @"safe_cast<::Platform::String\^>\(this->LookupConverter\(""TextConverter""\)->ConvertBack\(", UnsetValueCast);
            AssertGenerated(code,
                @"::Platform::Object\^ (obj\d+_Text_Microsoft_UI_Xaml_Controls_TextBox_ConverterResult) = this->LookupConverter\(""TextConverter""\)->ConvertBack\([^;]*::Platform::String::typeid, nullptr, nullptr\);\s*" +
                @"if \(\1 != ::Microsoft::UI::Xaml::DependencyProperty::UnsetValue\)\s*\{\s*" +
                @"[^;{}]*StringProperty = safe_cast<::Platform::String\^>\(\1\);\s*" +
                @"\}");
        }

        [TestMethod]
        public void ConvertBack_UnsetValueIsNotWrittenToSource()
        {
            string code = GenerateBindings(
                "<TextBox Text='{x:Bind StringProperty, Mode=TwoWay, Converter={StaticResource TextConverter}}'/>",
                CodeGenLanguage.CSharp);

            AssertNotGenerated(code, @"\(global::System\.String\)this\.LookupConverter\(""TextConverter""\)\.ConvertBack\(", UnsetValueCast);
            AssertGenerated(code,
                @"object (obj\d+_Text_Microsoft_UI_Xaml_Controls_TextBox_ConverterResult) = this\.LookupConverter\(""TextConverter""\)\.ConvertBack\(this\.obj\d+\.Text, typeof\(global::System\.String\), null, null\);\s*" +
                @"if \(\1 != global::Microsoft\.UI\.Xaml\.DependencyProperty\.UnsetValue\)\s*\{\s*" +
                @"[^;{}]*StringProperty = \(global::System\.String\)\1;\s*" +
                @"\}");
        }

        // ConvertBack can clear or replace an object on the path, so the object to write to is read before the call.
        [TestMethod]
        [DataRow(nameof(CodeGenLanguage.CSharp), @"var (obj\d+_Text_Microsoft_UI_Xaml_Controls_TextBox_ConverterSource) = this\.dataRoot;\s*object \w+ = this\.LookupConverter\([^;]*ConvertBack\([^{]*\{\s*\1\.StringProperty = ")]
        [DataRow(nameof(CodeGenLanguage.VisualBasic), @"Dim (obj\d+_Text_Microsoft_UI_Xaml_Controls_TextBox_ConverterSource) As [\w.]+ = Me\.dataRoot\s*Dim \w+ As Object = Me\.LookupConverter\([^\r\n]*ConvertBack\([^\r\n]*\s*If [^\r\n]* Then\s*\1\.StringProperty = ")]
        [DataRow(nameof(CodeGenLanguage.Cpp), @"auto (obj\d+_Text_Microsoft_UI_Xaml_Controls_TextBox_ConverterSource) = this->GetDataRoot\(\);\s*::Platform::Object\^ \w+ = this->LookupConverter\([^;]*ConvertBack\([^{]*\{\s*\1->StringProperty = ")]
        [DataRow(nameof(CodeGenLanguage.CppWinRT), @"auto (obj\d+_Text_Microsoft_UI_Xaml_Controls_TextBox_ConverterSource) = GetDataRoot\(\);\s*::winrt::Windows::Foundation::IInspectable \w+ = LookupConverter\([^;]*ConvertBack\([^;]*;\s*if \([^{]*\{\s*\1\.StringProperty\(")]
        public void ConvertBack_SourceObjectIsReadBeforeTheCall(string language, string pattern)
        {
            AssertGenerated(GenerateBindings(TwoWayText, Enum.Parse<CodeGenLanguage>(language)), pattern);
        }

        [TestMethod]
        public void ConvertBack_UnsetValueIsNotWrittenToObjectSource()
        {
            string code = GenerateBindings(
                "<TextBox Text='{x:Bind ObjectProperty, Mode=TwoWay, Converter={StaticResource TextConverter}}'/>",
                CodeGenLanguage.CSharp);

            // UnsetValue can be cast to object, but writing it would store the sentinel in a plain
            // property, so ConvertBack is checked for every source type.
            AssertGenerated(code,
                @"object (obj\d+_Text_Microsoft_UI_Xaml_Controls_TextBox_ConverterResult) = this\.LookupConverter\(""TextConverter""\)\.ConvertBack\(this\.obj\d+\.Text, typeof\([^()]*\), null, null\);\s*" +
                @"if \(\1 != global::Microsoft\.UI\.Xaml\.DependencyProperty\.UnsetValue\)\s*\{\s*" +
                @"[^;{}]*ObjectProperty = \([^()]*\)\1;\s*" +
                @"\}");
        }

        [TestMethod]
        public void ConvertBack_UnsetValueIsNotWrittenToSource_CppWinRT()
        {
            string code = GenerateBindings(
                "<TextBox Text='{x:Bind StringProperty, Mode=TwoWay, Converter={StaticResource TextConverter}}'/>",
                CodeGenLanguage.CppWinRT);

            AssertNotGenerated(code, @"::winrt::unbox_value<::winrt::hstring>\(LookupConverter\(L""TextConverter""\)\.ConvertBack\(", UnsetValueCast);
            AssertGenerated(code,
                @"::winrt::Windows::Foundation::IInspectable (obj\d+_Text_Microsoft_UI_Xaml_Controls_TextBox_ConverterResult) = LookupConverter\(L""TextConverter""\)\.ConvertBack\(::winrt::box_value\(obj\d+\.Text\(\)\), ::winrt::xaml_typename<::winrt::hstring>\(\), nullptr, ::winrt::hstring\{\}\);\s*" +
                @"if \(\1 != ::winrt::Microsoft::UI::Xaml::DependencyProperty::UnsetValue\(\)\)\s*\{\s*" +
                @"[^;{}]*StringProperty\(::winrt::unbox_value<::winrt::hstring>\(\1\)\);\s*" +
                @"\}");
        }
    }
}
