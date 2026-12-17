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
    /// Codegen tests for x:Bind paths that start at a named element with x:Load. When app code
    /// loads the element with FindName after the bindings were initialized, nothing else runs the
    /// update that Connect queues. Connect runs before the parser sets the element's own properties,
    /// so the update has to run once the element is built (when it is loaded), not in Connect,
    /// or OneTime bindings (the x:Bind default) read default values.
    /// </summary>
    [TestClass]
    public class DeferredBindingSourceCodegenTests
    {
        private const string PropertyBinding =
            "<StackPanel><TextBox x:Name='Box' x:Load='False'/>" +
            "<TextBlock Text='{x:Bind Box.Text, Mode=OneWay}'/>" +
            "<TextBlock Text='{x:Bind Box.Text}'/></StackPanel>";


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
        public void DeferredBindingSource_UpdatesWhenLoadedByAppCode_CSharp()
        {
            string code = GenerateBindings(PropertyBinding, CodeGenLanguage.CSharp);

            // Realizing Box hands its update to UpdateUnloadableBindingSource. Unloading only queues
            // it, as before.
            AssertGenerated(code,
                @"case \d+: // [^\r\n]*\s*" +
                @"this\.UpdateUnloadableBindingSource\(target, new global::System\.Action\(\(\) =>\s*\{\s*" +
                @"this\.Update_Box\(this\.dataRoot\.Box, NOT_PHASED\);\s*\}\)\);\s*break;");
            AssertGenerated(code,
                @"case \d+: // [^\r\n]*\s*\{\s*" +
                @"this\.UnloadableBindingSourcesToUpdate\.Enqueue\(new global::System\.Action\(\(\) =>\s*\{\s*" +
                @"this\.Update_Box\(null, NOT_PHASED\);\s*\}\)\);\s*break;");
        }

        [TestMethod]
        public void DeferredBindingSource_RunsUpdateWhenElementIsLoaded_CSharp()
        {
            string code = GenerateBindings(PropertyBinding, CodeGenLanguage.CSharp);

            // The update stays queued. CompleteUpdate does not run inside Connect, but when Box is
            // loaded (also when it is collapsed), so the OneTime binding reads the value set in markup.
            AssertGenerated(code,
                @"private void UpdateUnloadableBindingSource\(object target, global::System\.Action update\)\s*\{\s*" +
                @"this\.UnloadableBindingSourcesToUpdate\.Enqueue\(update\);\s*" +
                @"var element = target as global::Microsoft\.UI\.Xaml\.FrameworkElement;\s*" +
                @"if \(!this\.initialized \|\| element == null\)\s*\{\s*return;\s*\}\s*" +
                @"var weakThis = new global::System\.WeakReference<\w+>\(this\);\s*" +
                @"global::Microsoft\.UI\.Xaml\.RoutedEventHandler loadedHandler = null;\s*" +
                @"loadedHandler = \(sender, args\) =>\s*\{\s*" +
                @"\(\(global::Microsoft\.UI\.Xaml\.FrameworkElement\)sender\)\.Loaded -= loadedHandler;\s*" +
                @"\w+ owner;\s*" +
                @"if \(weakThis\.TryGetTarget\(out owner\) && owner\.initialized\)\s*\{\s*" +
                @"owner\.CompleteUpdate\(NOT_PHASED\);\s*\}\s*\};\s*" +
                @"element\.Loaded \+= loadedHandler;\s*\}");
        }

        [TestMethod]
        public void DeferredBindingSource_RunsUpdateWhenElementIsLoaded_VisualBasic()
        {
            string code = GenerateBindings(PropertyBinding, CodeGenLanguage.VisualBasic);

            AssertGenerated(code,
                @"Case \d+: ' [^\r\n]*\s*" +
                @"Me\.UpdateUnloadableBindingSource\(target, new Global\.System\.Action\(\s*Sub\(\)\s*" +
                @"Me\.Update_Box\(Me\.dataRoot\.Box, NOT_PHASED\)\s*End Sub\s*\)\)");
            AssertGenerated(code,
                @"Private Sub UpdateUnloadableBindingSource\(target As Global\.System\.Object, update As Global\.System\.Action\)\s*" +
                @"Me\.UnloadableBindingSourcesToUpdate\.Enqueue\(update\)\s*" +
                @"Dim element As [\w\.]+\.FrameworkElement = TryCast\(target, [\w\.]+\.FrameworkElement\)\s*" +
                @"If Not Me\.initialized OrElse element Is Nothing Then\s*Return\s*End If\s*" +
                @"Dim weakThis As New Global\.System\.WeakReference\(Of \w+\)\(Me\)\s*" +
                @"Dim loadedHandler As [\w\.]+\.RoutedEventHandler = Nothing\s*" +
                @"loadedHandler = Sub\(sender As Global\.System\.Object, args As [\w\.]+\.RoutedEventArgs\)\s*" +
                @"Dim loadedElement As [\w\.]+\.FrameworkElement = DirectCast\(sender, [\w\.]+\.FrameworkElement\)\s*" +
                @"RemoveHandler loadedElement\.Loaded, loadedHandler\s*" +
                @"Dim owner As \w+ = Nothing\s*" +
                @"If weakThis\.TryGetTarget\(owner\) AndAlso owner\.initialized Then\s*" +
                @"owner\.CompleteUpdate\(NOT_PHASED\)\s*End If\s*End Sub\s*" +
                @"AddHandler element\.Loaded, loadedHandler\s*End Sub");
        }

        [TestMethod]
        public void DeferredBindingSource_RunsUpdateWhenElementIsLoaded_CppCX()
        {
            string code = GenerateBindings(PropertyBinding, CodeGenLanguage.Cpp);

            AssertGenerated(code,
                @"case \d+: // [^\r\n]*\s*" +
                @"this->UpdateUnloadableBindingSource\(__target, \[this\]\(\)\s*\{\s*" +
                @"(this->)?Update_Box\([^;]*Box[^;]*, NOT_PHASED\);\s*\}\);");
            AssertGenerated(code,
                @"void UpdateUnloadableBindingSource\(::Platform::Object\^ target, std::function<void \(\)> update\)\s*\{\s*" +
                @"this->UnloadableBindingSourcesToUpdate\.push_back\(std::move\(update\)\);\s*" +
                @"auto element = dynamic_cast<[\w:]+::FrameworkElement\^>\(target\);\s*" +
                @"if \(!this->_isInitialized \|\| element == nullptr\)\s*\{\s*return;\s*\}\s*" +
                @"::Platform::WeakReference owner = this->owningXamlBindings;\s*" +
                @"auto token = std::make_shared<::Windows::Foundation::EventRegistrationToken>\(\);\s*" +
                @"\*token = element->Loaded \+= ref new [\w:]+::RoutedEventHandler\(\s*" +
                @"\[this, owner, token\]\(::Platform::Object\^ sender, [\w:]+::RoutedEventArgs\^\)\s*\{\s*" +
                @"safe_cast<[\w:]+::FrameworkElement\^>\(sender\)->Loaded -= \*token;\s*" +
                @"(//[^\r\n]*\s*)?::XamlBindingInfo::XamlBindings\^ owningBindings = owner\.Resolve<::XamlBindingInfo::XamlBindings>\(\);\s*" +
                @"if \(owningBindings != nullptr && this->_isInitialized\)\s*\{\s*" +
                @"this->CompleteUpdate\(NOT_PHASED\);\s*\}\s*\}\);\s*\}");
        }

        [TestMethod]
        public void DeferredBindingSource_RunsUpdateWhenElementIsLoaded_CppWinRT()
        {
            string code = GenerateBindings(PropertyBinding, CodeGenLanguage.CppWinRT);

            AssertGenerated(code,
                @"case \d+: // [^\r\n]*\s*\{\s*" +
                @"this->UpdateUnloadableBindingSource\(target, \[this\]\(\)\s*\{\s*" +
                @"(this->)?Update_Box\([^;]*Box\(\), NOT_PHASED\);\s*\}\);");
            AssertGenerated(code,
                @"void UpdateUnloadableBindingSource\(IInspectable const& target, std::function<void \(\)> update\)\s*\{\s*" +
                @"this->UnloadableBindingSourcesToUpdate\.push_back\(std::move\(update\)\);\s*" +
                @"auto element = target\.try_as<[\w:]+::FrameworkElement>\(\);\s*" +
                @"if \(!this->_isInitialized \|\| !element\)\s*\{\s*return;\s*\}\s*" +
                @"std::weak_ptr<\w+> weakThis = this->shared_from_this\(\);\s*" +
                @"auto token = std::make_shared<::winrt::event_token>\(\);\s*" +
                @"\*token = element\.Loaded\(\[weakThis, token\]\(IInspectable const& sender, [\w:]+::RoutedEventArgs const&\)\s*\{\s*" +
                @"sender\.as<[\w:]+::FrameworkElement>\(\)\.Loaded\(\*token\);\s*" +
                @"if \(auto owner = weakThis\.lock\(\)\)\s*\{\s*" +
                @"if \(owner->_isInitialized\)\s*\{\s*owner->CompleteUpdate\(NOT_PHASED\);\s*\}\s*\}\s*\}\);\s*\}");
        }
    }
}
