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
    /// Codegen tests for x:Bind paths that start at a named element with x:Load. The generated
    /// Connect (element loaded) and DisconnectUnloadedObject (element unloaded) cases have to
    /// update the bindings that read from the element even when it is loaded or unloaded after
    /// the bindings were initialized, for example by FindName or UnloadObject in app code.
    /// </summary>
    [TestClass]
    public class DeferredBindingSourceCodegenTests
    {
        private const string PropertyBinding =
            "<StackPanel><TextBox x:Name='Box' x:Load='False'/>" +
            "<TextBlock Text='{x:Bind Box.Text, Mode=OneWay}'/></StackPanel>";

        private const string FunctionBinding =
            "<StackPanel><TextBox x:Name='Box' x:Load='False'/>" +
            "<TextBlock Text='{x:Bind FormatTitle(Box.Text), Mode=OneWay}'/></StackPanel>";

        private const string BoundLoadBinding =
            "<StackPanel><TextBox x:Name='Box' x:Load='{x:Bind BoolProperty}'/>" +
            "<TextBlock Text='{x:Bind Box.Text, Mode=OneTime}'/></StackPanel>";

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

            var context = new CodeGeneratorProjectContext(new Version(KnownVersions.Latest), "DeferredBindingSourceCodegen");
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

        [TestMethod]
        public void DeferredBindingSource_UpdatesWhenLoadedAfterInitialize_CSharp()
        {
            string code = GenerateBindings(PropertyBinding, CodeGenLanguage.CSharp);

            // Loading and unloading the element both hand the update for Box to the same method.
            AssertGenerated(code,
                @"case \d+: // [^\r\n]*\s*" +
                @"this\.UpdateUnloadableBindingSource\(new global::System\.Action\(\(\) =>\s*\{\s*" +
                @"this\.Update_Box\(this\.dataRoot\.Box, NOT_PHASED\);\s*\}\)\);\s*break;");
            AssertGenerated(code,
                @"case \d+: // [^\r\n]*\s*\{\s*" +
                @"this\.UpdateUnloadableBindingSource\(new global::System\.Action\(\(\) =>\s*\{\s*" +
                @"this\.Update_Box\(null, NOT_PHASED\);\s*\}\)\);\s*break;");

            // Before the bindings are initialized the update waits for CompleteUpdate, as before.
            // After that nothing else would run it, so it has to run right away.
            AssertGenerated(code,
                @"private void UpdateUnloadableBindingSource\(global::System\.Action update\)\s*\{\s*" +
                @"if \(!this\.initialized \|\| this\.boundLoadsInProgress > 0\)\s*\{\s*" +
                @"this\.UnloadableBindingSourcesToUpdate\.Enqueue\(update\);\s*return;\s*\}\s*" +
                @"update\(\);\s*\}");
        }

        [TestMethod]
        public void DeferredBindingSource_RunsFunctionBindingsWhenLoadedAfterInitialize_CSharp()
        {
            string code = GenerateBindings(FunctionBinding, CodeGenLanguage.CSharp);

            // Function bindings that read from Box are only scheduled by Update_Box. They run with
            // the update instead of waiting for the next CompleteUpdate, and function bindings that
            // an update in progress already scheduled are kept for that update's CompleteUpdate.
            AssertGenerated(code,
                @"private void UpdateUnloadableBindingSource\(global::System\.Action update\)\s*\{\s*" +
                @"if \(!this\.initialized \|\| this\.boundLoadsInProgress > 0\)\s*\{\s*" +
                @"this\.UnloadableBindingSourcesToUpdate\.Enqueue\(update\);\s*return;\s*\}\s*" +
                @"var pendingFunctionBindings = this\.PendingFunctionBindings;\s*" +
                @"this\.PendingFunctionBindings = new [^;]+;\s*" +
                @"update\(\);\s*" +
                @"while \(this\.PendingFunctionBindings\.Count > 0\)\s*\{\s*" +
                @"var functions = this\.PendingFunctionBindings;\s*" +
                @"this\.PendingFunctionBindings = new [^;]+;\s*" +
                @"foreach \(var function in functions\.Values\)\s*\{\s*" +
                @"function\.Invoke\(NOT_PHASED\);\s*\}\s*\}\s*" +
                @"this\.PendingFunctionBindings = pendingFunctionBindings;\s*\}");
        }

        [TestMethod]
        public void DeferredBindingSource_UpdatesWhenLoadedAfterInitialize_VisualBasic()
        {
            string code = GenerateBindings(PropertyBinding, CodeGenLanguage.VisualBasic);

            AssertGenerated(code,
                @"Case \d+: ' [^\r\n]*\s*" +
                @"Me\.UpdateUnloadableBindingSource\(new Global\.System\.Action\(\s*Sub\(\)\s*" +
                @"Me\.Update_Box\(Me\.dataRoot\.Box, NOT_PHASED\)\s*End Sub\s*\)\)");
            AssertGenerated(code,
                @"Me\.UpdateUnloadableBindingSource\(new Global\.System\.Action\(\s*Sub\(\)\s*" +
                @"Me\.Update_Box\(Nothing, NOT_PHASED\)\s*End Sub\s*\)\)");
            AssertGenerated(code,
                @"Private Sub UpdateUnloadableBindingSource\(update As Global\.System\.Action\)\s*" +
                @"If Not Me\.initialized OrElse Me\.boundLoadsInProgress > 0 Then\s*" +
                @"Me\.UnloadableBindingSourcesToUpdate\.Enqueue\(update\)\s*Return\s*End If\s*" +
                @"update\(\)\s*End Sub");
        }

        [TestMethod]
        public void DeferredBindingSource_UpdatesWhenLoadedAfterInitialize_CppCX()
        {
            string code = GenerateBindings(PropertyBinding, CodeGenLanguage.Cpp);

            AssertGenerated(code,
                @"case \d+: // [^\r\n]*\s*" +
                @"this->UpdateUnloadableBindingSource\(\[this\]\(\)\s*\{\s*" +
                @"(this->)?Update_Box\([^;]*Box[^;]*, NOT_PHASED\);\s*\}\);");
            AssertGenerated(code,
                @"this->UpdateUnloadableBindingSource\(\[this\]\(\)\s*\{\s*" +
                @"(this->)?Update_Box\(nullptr, NOT_PHASED\);\s*\}\);");
            AssertGenerated(code,
                @"void UpdateUnloadableBindingSource\(std::function<void \(\)> update\)\s*\{\s*" +
                @"if \(!this->_isInitialized \|\| (this->)?boundLoadsInProgress > 0\)\s*\{\s*" +
                @"this->UnloadableBindingSourcesToUpdate\.push_back\(std::move\(update\)\);\s*return;\s*\}\s*" +
                @"update\(\);\s*\}");
        }

        [TestMethod]
        public void DeferredBindingSource_UpdatesWhenLoadedAfterInitialize_CppWinRT()
        {
            string code = GenerateBindings(PropertyBinding, CodeGenLanguage.CppWinRT);

            AssertGenerated(code,
                @"case \d+: // [^\r\n]*\s*\{\s*" +
                @"this->UpdateUnloadableBindingSource\(\[this\]\(\)\s*\{\s*" +
                @"(this->)?Update_Box\([^;]*Box\(\), NOT_PHASED\);\s*\}\);");
            AssertGenerated(code,
                @"this->UpdateUnloadableBindingSource\(\[this\]\(\)\s*\{\s*" +
                @"(this->)?Update_Box\(nullptr, NOT_PHASED\);\s*\}\);");
            AssertGenerated(code,
                @"void UpdateUnloadableBindingSource\(std::function<void \(\)> update\)\s*\{\s*" +
                @"if \(!this->_isInitialized \|\| (this->)?boundLoadsInProgress > 0\)\s*\{\s*" +
                @"this->UnloadableBindingSourcesToUpdate\.push_back\(std::move\(update\)\);\s*return;\s*\}\s*" +
                @"update\(\);\s*\}");
        }

        [TestMethod]
        public void DeferredBindingSource_RunsFunctionBindingsWhenLoadedAfterInitialize_CppWinRT()
        {
            string code = GenerateBindings(FunctionBinding, CodeGenLanguage.CppWinRT);

            AssertGenerated(code,
                @"void UpdateUnloadableBindingSource\(std::function<void \(\)> update\)\s*\{\s*" +
                @"if \(!this->_isInitialized \|\| (this->)?boundLoadsInProgress > 0\)\s*\{\s*" +
                @"this->UnloadableBindingSourcesToUpdate\.push_back\(std::move\(update\)\);\s*return;\s*\}\s*" +
                @"auto pendingFunctionBindings = std::move\(PendingFunctionBindings\);\s*" +
                @"PendingFunctionBindings = [^;]+;\s*" +
                @"update\(\);\s*" +
                @"while \(!PendingFunctionBindings\.empty\(\)\)\s*\{\s*" +
                @"auto functions = std::move\(PendingFunctionBindings\);\s*" +
                @"PendingFunctionBindings = [^;]+;\s*" +
                @"for \(auto& pair : functions\)\s*\{\s*" +
                @"pair\.second\(NOT_PHASED\);\s*\}\s*\}\s*" +
                @"PendingFunctionBindings = std::move\(pendingFunctionBindings\);\s*\}");
        }

        [TestMethod]
        public void DeferredBindingSource_QueuesUpdateWhileBoundLoadRuns_CSharp()
        {
            string code = GenerateBindings(BoundLoadBinding, CodeGenLanguage.CSharp);

            // A bound x:Load loads Box from inside a bindings update. Connect runs before the parser
            // sets Box's own properties, so the update for Box has to stay queued until the
            // CompleteUpdate of that update, which runs after FindName has built the element.
            AssertGenerated(code,
                @"this\.boundLoadsInProgress\+\+;\s*" +
                @"if \(.+\)\s*\{\s*dataRoot\.FindName\(""Box""\);\s*\}\s*" +
                @"else\s*\{\s*dataRoot\.UnloadObject\([^;]+\);\s*\}\s*" +
                @"this\.boundLoadsInProgress--;");
        }

        [TestMethod]
        public void DeferredBindingSource_QueuesUpdateWhileBoundLoadRuns_CppWinRT()
        {
            string code = GenerateBindings(BoundLoadBinding, CodeGenLanguage.CppWinRT);

            AssertGenerated(code,
                @"boundLoadsInProgress\+\+;\s*" +
                @"if \(.+\)\s*\{\s*GetDataRoot\(\)\.FindName\(L""Box""\);\s*\}\s*" +
                @"else\s*\{\s*[^;]*UnloadObject\([^;]+\);\s*\}\s*" +
                @"boundLoadsInProgress--;");
        }
    }
}
