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
    /// Codegen tests for x:Bind function bindings. They assert on the generated Update_ and
    /// Invoke_ methods, which are emitted the same way for every binding mode, so the bindings
    /// below do not need to opt into change notification to cover the one way scenarios.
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

        private string GenerateBindings(string xaml, CodeGenLanguage language, bool isStringNullable = true)
        {
            string page = String.Format(
                @"<Page x:Class='LibManagedDll.BindPathParserClass'
                xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                xmlns:dll='using:LibManagedDll'>{0}</Page>",
                xaml);

            var context = new CodeGeneratorProjectContext(new Version(KnownVersions.Latest), "FunctionBindingCodegen");
            DirectUISchemaContext schema = _testHelper.LoadSchema(SchemaMode.ManagedRuntime | SchemaMode.LoadUserDll, isStringNullable);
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

        /// <summary>
        /// A named element on the page is a member of the page's implementation type, not of its
        /// projected type, unless the app also declares it in IDL. The reverse assignment of a two
        /// way binding has to reach it the same way the forward update does.
        /// </summary>
        [TestMethod]
        public void TwoWayBinding_AssignsThroughNamedElementOnPage_CppWinRT()
        {
            string code = GenerateBindings(
                "<StackPanel><dll:NamedElementForPathing x:Name='helper'/>" +
                "<TextBox Text='{x:Bind helper.Value, Mode=TwoWay}'/></StackPanel>",
                CodeGenLanguage.CppWinRT);

            const string helper = @"::winrt::get_self<[^>]+>\(GetDataRoot\(\)\)->helper\(\)";
            AssertGenerated(code, @"if \(" + helper + @" != nullptr\)");
            AssertGenerated(code, helper + @"\.Value\(obj\d+\.Text\(\)\);");
            Assert.IsFalse(code.Contains("GetDataRoot().helper()"),
                "Generated code reaches the named element through the projected page type:" + Environment.NewLine + code);
        }

        /// <summary>
        /// An event bound to a method on a named element (here a resource, as in #11491) calls it
        /// through the same expression.
        /// </summary>
        [TestMethod]
        public void EventBinding_CallsMethodOnNamedElementOnPage_CppWinRT()
        {
            string code = GenerateBindings(
                "<StackPanel><StackPanel.Resources><dll:NamedElementForPathing x:Name='helper'/></StackPanel.Resources>" +
                "<Button Click='{x:Bind helper.Print}'/></StackPanel>",
                CodeGenLanguage.CppWinRT);

            const string helper = @"::winrt::get_self<[^>]+>\(GetDataRoot\(\)\)->helper\(\)";
            AssertGenerated(code, @"if \(" + helper + @" != nullptr\)");
            AssertGenerated(code, helper + @"\.Print\(\);");
            Assert.IsFalse(code.Contains("GetDataRoot().helper()"),
                "Generated code reaches the named element through the projected page type:" + Environment.NewLine + code);
        }

        /// <summary>
        /// When the named element is loaded later (x:Load), its bindings are updated from the same
        /// expression once it exists.
        /// </summary>
        [TestMethod]
        public void Binding_UpdatesFromDeferredNamedElementOnPage_CppWinRT()
        {
            string code = GenerateBindings(
                "<StackPanel><dll:NamedElementForPathing x:Name='helper' x:Load='False'/>" +
                "<TextBlock Text='{x:Bind helper.Value}'/></StackPanel>",
                CodeGenLanguage.CppWinRT);

            AssertGenerated(code,
                @"UnloadableBindingSourcesToUpdate\.push_back\(\[this\]\(\)\s*\{\s*" +
                @"[^;]*::winrt::get_self<[^>]+>\(GetDataRoot\(\)\)->helper\(\)");
            Assert.IsFalse(code.Contains("GetDataRoot().helper()"),
                "Generated code reaches the named element through the projected page type:" + Environment.NewLine + code);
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

        // An x:Load element that is realized before its bindings ran must not get the default value
        // of a bound property applied by Connect(): for FontSize (0) or FontFamily (null) that is
        // rejected, which fails the realization. Each deferred field has a flag that is set whenever
        // the bindings assign the property, which also stores the value (whether the element is live or
        // not), and Connect() only applies set fields. Unloading only copies back the values of properties that were assigned,
        // so that a value that was never assigned (and is e.g. inherited) doesn't become a local one.
        private const string DeferredElement =
            "<StackPanel><TextBlock x:Name='d' x:Load='False' Text='{x:Bind StringProperty}' FontSize='{x:Bind Double3dot0}'/></StackPanel>";

        private void AssertDeferredValueTracking(
            CodeGenLanguage language, string declaration, string guard, string park, string snapshot)
        {
            // Same string nullability as the product (Language.IsStringNullable): only C++/WinRT strings are not nullable.
            string code = GenerateBindings(DeferredElement, language, isStringNullable: language != CodeGenLanguage.CppWinRT);

            AssertGenerated(code, declaration);
            AssertGenerated(code, guard);
            AssertGenerated(code, park);
            AssertGenerated(code, snapshot);
            // The font size is tracked as well, as a value type whose default is invalid.
            AssertGenerated(code, @"(&&|AndAlso) (this\.|this->|Me\.)?hasDeferredValue_obj\d+_FontSize\)?( Then)?");
            // The value is stored once and the setter gets the stored value, so that it is only computed once and the stored value is the one that was applied.
            Assert.IsFalse(Regex.IsMatch(code, @"Set_\w+_TextBlock_Text\((this\.|this->|Me\.)?obj\d+, obj[,)]"), "The setter must be passed the stored value.");
            // Unloading never marks a property as assigned: the flag is only set where the bindings write.
            Assert.IsFalse(
                Regex.IsMatch(code, @"obj\d+TextDeferredValue = (this\.|this->|Me\.)?obj\d+(\.|->)Text(\(\))?;?\s*(this\.|this->|Me\.)?hasDeferredValue_obj\d+_Text = (true|True)"),
                "Unloading must not mark the property as assigned.");
        }

        [TestMethod]
        public void DeferredValue_OnlyAppliesAssignedValues_CSharp()
        {
            AssertDeferredValueTracking(CodeGenLanguage.CSharp,
                @"private global::System\.Boolean hasDeferredValue_obj(\d+)_Text;",
                @"if \(this\.obj(\d+) != null && this\.hasDeferredValue_obj\1_Text\)\s*\{\s*" +
                @"XamlBindingSetters\.Set_\w+_TextBlock_Text\(this\.obj\1, this\.obj\1TextDeferredValue, null\);",
                @"this\.obj(\d+)TextDeferredValue = obj;\s*this\.hasDeferredValue_obj\1_Text = true;\s*if \(this\.obj\1 != null\)\s*\{\s*" +
                @"XamlBindingSetters\.Set_\w+_TextBlock_Text\(this\.obj\1, this\.obj\1TextDeferredValue, null\);\s*\}",
                @"if \(this\.hasDeferredValue_obj(\d+)_Text\)\s*\{\s*this\.obj\1TextDeferredValue = this\.obj\1\.Text;\s*\}");
        }

        [TestMethod]
        public void DeferredValue_OnlyAppliesAssignedValues_VisualBasic()
        {
            AssertDeferredValueTracking(CodeGenLanguage.VisualBasic,
                @"Private hasDeferredValue_obj(\d+)_Text As Global\.System\.Boolean",
                @"If Me\.obj(\d+) IsNot Nothing AndAlso Me\.hasDeferredValue_obj\1_Text Then\s*" +
                @"XamlBindingSetters\.Set_\w+_TextBlock_Text\(Me\.obj\1, Me\.obj\1TextDeferredValue, Nothing\)",
                @"Me\.obj(\d+)TextDeferredValue = obj\s*Me\.hasDeferredValue_obj\1_Text = True\s*If Me\.obj\1 IsNot Nothing Then\s*" +
                @"XamlBindingSetters\.Set_\w+_TextBlock_Text\(Me\.obj\1, Me\.obj\1TextDeferredValue, Nothing\)\s*End If",
                @"If \(Me\.hasDeferredValue_obj(\d+)_Text\) Then\s*Me\.obj\1TextDeferredValue = Me\.obj\1\.Text\s*End If");
        }

        [TestMethod]
        public void DeferredValue_OnlyAppliesAssignedValues_CppCX()
        {
            // The flag must be initialized: the bindings class is a native class that is not zeroed.
            AssertDeferredValueTracking(CodeGenLanguage.Cpp,
                @"bool hasDeferredValue_obj(\d+)_Text = false;",
                @"if \(this->obj(\d+) != nullptr && this->hasDeferredValue_obj\1_Text\)\s*\{\s*" +
                @"Set_\w+_TextBlock_Text\(this->obj\1, this->obj\1TextDeferredValue, nullptr\);",
                @"this->obj(\d+)TextDeferredValue = obj;\s*this->hasDeferredValue_obj\1_Text = true;\s*if \(this->obj\1 != nullptr\)\s*\{\s*" +
                @"Set_\w+_TextBlock_Text\(this->obj\1, this->obj\1TextDeferredValue, nullptr\);\s*\}",
                @"if \(this->hasDeferredValue_obj(\d+)_Text\)\s*\{\s*this->obj\1TextDeferredValue = this->obj\1->Text;\s*\}");
        }

        [TestMethod]
        public void DeferredValue_OnlyAppliesAssignedValues_CppWinRT()
        {
            // The setter takes a reference, and it can start another update that replaces the stored value, so it needs a copy.
            AssertDeferredValueTracking(CodeGenLanguage.CppWinRT,
                @"bool hasDeferredValue_obj(\d+)_Text \{ false \};",
                @"if \(obj(\d+) && hasDeferredValue_obj\1_Text\)\s*\{\s*" +
                @"Set_\w+_TextBlock_Text\(obj\1, ::winrt::hstring\(obj\1TextDeferredValue\)\);",
                @"obj(\d+)TextDeferredValue = obj;\s*hasDeferredValue_obj\1_Text = true;\s*if \(obj\1\)\s*\{\s*" +
                @"Set_\w+_TextBlock_Text\(obj\1, ::winrt::hstring\(obj\1TextDeferredValue\)\);\s*\}",
                @"if \(hasDeferredValue_obj(\d+)_Text\)\s*\{\s*obj\1TextDeferredValue = obj\1\.Text\(\);\s*\}");
        }

        // Two-way bindings set the element through a method of their own, which must follow the same rules.
        private void AssertTwoWayDeferredValueTracking(CodeGenLanguage language, string guard, string store)
        {
            string code = GenerateBindings(
                "<StackPanel><TextBox x:Name='d' x:Load='False' Text='{x:Bind StringProperty, Mode=TwoWay, UpdateSourceTrigger=PropertyChanged}'/></StackPanel>",
                language, isStringNullable: language != CodeGenLanguage.CppWinRT);

            AssertGenerated(code, guard);
            AssertGenerated(code, store);
        }

        [TestMethod]
        public void DeferredValue_OnlyAppliesAssignedValues_TwoWay_CSharp()
        {
            AssertTwoWayDeferredValueTracking(CodeGenLanguage.CSharp,
                @"if \(this\.obj(\d+) != null && this\.hasDeferredValue_obj\1_Text\)\s*\{\s*this\.SetTwoWay_\1_Text\(this\.obj\1, this\.obj\1TextDeferredValue\);\s*\}",
                @"this\.obj(\d+)TextDeferredValue = obj;\s*this\.hasDeferredValue_obj\1_Text = true;\s*if \(this\.obj\1 != null\)\s*\{\s*this\.SetTwoWay_\1_Text\(this\.obj\1, this\.obj\1TextDeferredValue\);\s*\}");
        }

        [TestMethod]
        public void DeferredValue_OnlyAppliesAssignedValues_TwoWay_VisualBasic()
        {
            AssertTwoWayDeferredValueTracking(CodeGenLanguage.VisualBasic,
                @"If Me\.obj(\d+) IsNot Nothing AndAlso Me\.hasDeferredValue_obj\1_Text Then\s*Me\.SetTwoWay_\1_Text\(Me\.obj\1, Me\.obj\1TextDeferredValue\)\s*End If",
                @"Me\.obj(\d+)TextDeferredValue = obj\s*Me\.hasDeferredValue_obj\1_Text = True\s*If Me\.obj\1 IsNot Nothing Then\s*Me\.SetTwoWay_\1_Text\(Me\.obj\1, Me\.obj\1TextDeferredValue\)\s*End If");
        }

        [TestMethod]
        public void DeferredValue_OnlyAppliesAssignedValues_TwoWay_CppCX()
        {
            AssertTwoWayDeferredValueTracking(CodeGenLanguage.Cpp,
                @"auto targetObj = this->obj(\d+);\s*if \(targetObj != nullptr && this->hasDeferredValue_obj\1_Text\)\s*\{\s*this->SetTwoWay_\1_Text\(targetObj, this->obj\1TextDeferredValue\);\s*\}",
                @"this->obj(\d+)TextDeferredValue = obj;\s*this->hasDeferredValue_obj\1_Text = true;\s*\{\s*auto targetObj = this->obj\1;\s*if \(targetObj != nullptr\)\s*\{\s*this->SetTwoWay_\1_Text\(targetObj, this->obj\1TextDeferredValue\);\s*\}\s*\}");
        }

        [TestMethod]
        public void DeferredValue_OnlyAppliesAssignedValues_TwoWay_CppWinRT()
        {
            AssertTwoWayDeferredValueTracking(CodeGenLanguage.CppWinRT,
                @"if \(auto targetObj = obj(\d+); targetObj && hasDeferredValue_obj\1_Text\)\s*\{\s*SetTwoWay_\1_Text\(targetObj, obj\1TextDeferredValue\);\s*\}",
                @"obj(\d+)TextDeferredValue = obj;\s*hasDeferredValue_obj\1_Text = true;\s*if \(auto targetObj = obj\1\)\s*\{\s*SetTwoWay_\1_Text\(targetObj, obj\1TextDeferredValue\);\s*\}");
        }

        // The field of an event handler is named after the element and the event, so the field that
        // tracks the assigned values must not be named after the element and the property.
        private void AssertDeferredValueFlagDoesNotCollideWithEvent(CodeGenLanguage language, string declaration)
        {
            string code = GenerateBindings(
                "<dll:EventNamedAfterDeferredValueFlag x:Name='d' x:Load='False' Value='{x:Bind StringProperty}' ValueDeferredValueIsSet='{x:Bind VoidFunction}'/>",
                language);

            AssertGenerated(code, declaration);
            Assert.IsFalse(
                Regex.IsMatch(code, @"obj\d+ValueDeferredValueIsSet\s*=\s*(true|True)\b"),
                "The field of the event handler must not be used as the flag of the property.");
        }

        [TestMethod]
        public void DeferredValue_FlagDoesNotCollideWithEventHandler_CSharp()
        {
            AssertDeferredValueFlagDoesNotCollideWithEvent(CodeGenLanguage.CSharp,
                @"private global::System\.Boolean hasDeferredValue_obj\d+_Value;");
        }

        [TestMethod]
        public void DeferredValue_FlagDoesNotCollideWithEventHandler_VisualBasic()
        {
            AssertDeferredValueFlagDoesNotCollideWithEvent(CodeGenLanguage.VisualBasic,
                @"Private hasDeferredValue_obj\d+_Value As Global\.System\.Boolean");
        }

        [TestMethod]
        public void DeferredValue_FlagDoesNotCollideWithEventHandler_CppCX()
        {
            AssertDeferredValueFlagDoesNotCollideWithEvent(CodeGenLanguage.Cpp,
                @"bool hasDeferredValue_obj\d+_Value = false;");
        }
    }
}
