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
    /// Connect case (element loaded) has to update the bindings that read from the element even
    /// when it is loaded after the bindings were initialized, for example by FindName in app code.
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

        // Shared shape of the generated helper. It runs CompleteUpdate when nothing else would, and
        // always queues the update again afterwards: Connect runs before the parser sets the
        // element's own properties, so a OneTime binding is only right after the next CompleteUpdate.
        private const string CSharpHelperStart =
            @"private void UpdateUnloadableBindingSource\(global::System\.Action update\)\s*\{\s*" +
            @"this\.UnloadableBindingSourcesToUpdate\.Enqueue\(update\);\s*" +
            @"if \(!this\.initialized \|\| this\.boundLoadsInProgress > 0\)\s*\{\s*return;\s*\}\s*";

        private const string CppHelperStart =
            @"void UpdateUnloadableBindingSource\(std::function<void \(\)> update\)\s*\{\s*" +
            @"this->UnloadableBindingSourcesToUpdate\.push_back\(update\);\s*" +
            @"if \(!this->_isInitialized \|\| this->boundLoadsInProgress > 0\)\s*\{\s*return;\s*\}\s*";

        private const string CppScopeExitStart =
            @"struct ScopeExit \{ std::function<void \(\)> action; ~ScopeExit\(\) \{ action\(\); \} \} restore \{ \[&\]\(\)\s*\{\s*";

        private const string CppScopeExitEnd =
            @"this->UnloadableBindingSourcesToUpdate\.push_back\(std::move\(update\)\);\s*\} \};\s*" +
            @"this->CompleteUpdate\(NOT_PHASED\);\s*\}";

        [TestMethod]
        public void DeferredBindingSource_UpdatesWhenLoadedAfterInitialize_CSharp()
        {
            string code = GenerateBindings(PropertyBinding, CodeGenLanguage.CSharp);

            // Loading Box hands its update to UpdateUnloadableBindingSource. Unloading still only
            // queues it, because the page clears its Box field after the bindings are told.
            AssertGenerated(code,
                @"case \d+: // [^\r\n]*\s*" +
                @"this\.UpdateUnloadableBindingSource\(new global::System\.Action\(\(\) =>\s*\{\s*" +
                @"this\.Update_Box\(this\.dataRoot\.Box, NOT_PHASED\);\s*\}\)\);\s*break;");
            AssertGenerated(code,
                @"case \d+: // [^\r\n]*\s*\{\s*" +
                @"this\.UnloadableBindingSourcesToUpdate\.Enqueue\(new global::System\.Action\(\(\) =>\s*\{\s*" +
                @"this\.Update_Box\(null, NOT_PHASED\);\s*\}\)\);\s*break;");
        }

        [TestMethod]
        public void DeferredBindingSource_RequeuesUpdateForOneTimeBindings_CSharp()
        {
            string code = GenerateBindings(PropertyBinding, CodeGenLanguage.CSharp);

            AssertGenerated(code, CSharpHelperStart +
                @"try\s*\{\s*this\.CompleteUpdate\(NOT_PHASED\);\s*\}\s*" +
                @"finally\s*\{\s*this\.UnloadableBindingSourcesToUpdate\.Enqueue\(update\);\s*\}\s*\}");
        }

        [TestMethod]
        public void DeferredBindingSource_RunsFunctionBindingsWhenLoadedAfterInitialize_CSharp()
        {
            string code = GenerateBindings(FunctionBinding, CodeGenLanguage.CSharp);

            // Function bindings that an update in progress already scheduled are kept for that
            // update's CompleteUpdate, also when CompleteUpdate throws.
            AssertGenerated(code, CSharpHelperStart +
                @"var pendingFunctionBindings = this\.PendingFunctionBindings;\s*" +
                @"this\.PendingFunctionBindings = new [^;]+;\s*" +
                @"try\s*\{\s*this\.CompleteUpdate\(NOT_PHASED\);\s*\}\s*" +
                @"finally\s*\{\s*this\.PendingFunctionBindings = pendingFunctionBindings;\s*" +
                @"this\.UnloadableBindingSourcesToUpdate\.Enqueue\(update\);\s*\}\s*\}");
        }

        [TestMethod]
        public void DeferredBindingSource_RequeuesUpdateForOneTimeBindings_VisualBasic()
        {
            string code = GenerateBindings(PropertyBinding, CodeGenLanguage.VisualBasic);

            AssertGenerated(code,
                @"Case \d+: ' [^\r\n]*\s*" +
                @"Me\.UpdateUnloadableBindingSource\(new Global\.System\.Action\(\s*Sub\(\)\s*" +
                @"Me\.Update_Box\(Me\.dataRoot\.Box, NOT_PHASED\)\s*End Sub\s*\)\)");
            AssertGenerated(code,
                @"Private Sub UpdateUnloadableBindingSource\(update As Global\.System\.Action\)\s*" +
                @"Me\.UnloadableBindingSourcesToUpdate\.Enqueue\(update\)\s*" +
                @"If Not Me\.initialized OrElse Me\.boundLoadsInProgress > 0 Then\s*Return\s*End If\s*" +
                @"Try\s*Me\.CompleteUpdate\(NOT_PHASED\)\s*" +
                @"Finally\s*Me\.UnloadableBindingSourcesToUpdate\.Enqueue\(update\)\s*End Try\s*End Sub");
        }

        [TestMethod]
        public void DeferredBindingSource_RequeuesUpdateForOneTimeBindings_CppCX()
        {
            string code = GenerateBindings(PropertyBinding, CodeGenLanguage.Cpp);

            AssertGenerated(code,
                @"case \d+: // [^\r\n]*\s*" +
                @"this->UpdateUnloadableBindingSource\(\[this\]\(\)\s*\{\s*" +
                @"(this->)?Update_Box\([^;]*Box[^;]*, NOT_PHASED\);\s*\}\);");
            AssertGenerated(code, CppHelperStart + CppScopeExitStart + CppScopeExitEnd);
        }

        [TestMethod]
        public void DeferredBindingSource_RequeuesUpdateForOneTimeBindings_CppWinRT()
        {
            string code = GenerateBindings(PropertyBinding, CodeGenLanguage.CppWinRT);

            AssertGenerated(code,
                @"case \d+: // [^\r\n]*\s*\{\s*" +
                @"this->UpdateUnloadableBindingSource\(\[this\]\(\)\s*\{\s*" +
                @"(this->)?Update_Box\([^;]*Box\(\), NOT_PHASED\);\s*\}\);");
            AssertGenerated(code, CppHelperStart + CppScopeExitStart + CppScopeExitEnd);
        }

        [TestMethod]
        public void DeferredBindingSource_RunsFunctionBindingsWhenLoadedAfterInitialize_CppWinRT()
        {
            string code = GenerateBindings(FunctionBinding, CodeGenLanguage.CppWinRT);

            AssertGenerated(code, CppHelperStart +
                @"auto pendingFunctionBindings = std::move\(this->PendingFunctionBindings\);\s*" +
                @"this->PendingFunctionBindings = [^;]+;\s*" +
                CppScopeExitStart +
                @"this->PendingFunctionBindings = std::move\(pendingFunctionBindings\);\s*" +
                CppScopeExitEnd);
        }

        [TestMethod]
        public void DeferredBindingSource_QueuesUpdateWhileBoundLoadRuns_CSharp()
        {
            string code = GenerateBindings(BoundLoadBinding, CodeGenLanguage.CSharp);

            // A bound x:Load loads Box from inside a bindings update. Connect runs before the parser
            // sets Box's own properties, so the update for Box has to stay queued until the
            // CompleteUpdate of that update, which runs after FindName has built the element. The
            // count is restored even if FindName or UnloadObject throws.
            AssertGenerated(code,
                @"this\.boundLoadsInProgress\+\+;\s*try\s*\{\s*" +
                @"if \(.+\)\s*\{\s*dataRoot\.FindName\(""Box""\);\s*\}\s*" +
                @"else\s*\{\s*dataRoot\.UnloadObject\([^;]+\);\s*\}\s*" +
                @"\}\s*finally\s*\{\s*this\.boundLoadsInProgress--;\s*\}");

            // Bound x:Load updates queued before the call (for example for children of the element
            // being built) are kept; only the ones queued by this CompleteUpdate run now.
            AssertGenerated(code,
                @"var unloadedElementsToUpdate = this\.UnloadedElementsToUpdate;\s*" +
                @"this\.UnloadedElementsToUpdate = new [^;]+;\s*" +
                @"try\s*\{\s*this\.CompleteUpdate\(NOT_PHASED\);\s*\}\s*" +
                @"finally\s*\{\s*this\.UnloadedElementsToUpdate = unloadedElementsToUpdate;\s*" +
                @"this\.UnloadableBindingSourcesToUpdate\.Enqueue\(update\);\s*\}");
        }

        [TestMethod]
        public void DeferredBindingSource_QueuesUpdateWhileBoundLoadRuns_CppWinRT()
        {
            string code = GenerateBindings(BoundLoadBinding, CodeGenLanguage.CppWinRT);

            AssertGenerated(code,
                @"\{\s*this->boundLoadsInProgress\+\+;\s*" +
                @"struct BoundLoadScope \{ int& count; ~BoundLoadScope\(\) \{ count--; \} \} " +
                @"boundLoadScope \{ this->boundLoadsInProgress \};\s*" +
                @"if \(.+\)\s*\{\s*GetDataRoot\(\)\.FindName\(L""Box""\);\s*\}\s*" +
                @"else\s*\{\s*[^;]*UnloadObject\([^;]+\);\s*\}\s*\}");
        }
    }
}
