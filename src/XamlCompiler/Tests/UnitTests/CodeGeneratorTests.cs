// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text.RegularExpressions;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;
using Microsoft.VisualStudio.TestTools.UnitTesting;
using Win8Xaml.CompilerProxies;

namespace UnitTests
{
    [TestClass]
    public class CodeGeneratorTests
    {
        TestHelper _testHelper;

        [TestInitialize]
        public void SchemaInit()
        {
            _testHelper = new TestHelper();
        }

        [TestMethod]
        public void CodeGenerator_ControlTemplateBoundLoad_CSharp()
        {
            AssertControlTemplateBoundLoad(CodeGenLanguage.CSharp, false /* rootHasBindings */, false /* namedTemplate */);
        }

        [TestMethod]
        public void CodeGenerator_ControlTemplateBoundLoad_CppWinRT()
        {
            AssertControlTemplateBoundLoad(CodeGenLanguage.CppWinRT, false /* rootHasBindings */, false /* namedTemplate */);
        }

        [TestMethod]
        public void CodeGenerator_ControlTemplateBoundLoad_CSharp_BoundRoot()
        {
            AssertControlTemplateBoundLoad(CodeGenLanguage.CSharp, true /* rootHasBindings */, false /* namedTemplate */);
        }

        [TestMethod]
        public void CodeGenerator_ControlTemplateBoundLoad_CppWinRT_BoundRoot()
        {
            AssertControlTemplateBoundLoad(CodeGenLanguage.CppWinRT, true /* rootHasBindings */, false /* namedTemplate */);
        }

        [TestMethod]
        public void CodeGenerator_ControlTemplateBoundLoad_CSharp_NamedTemplate()
        {
            AssertControlTemplateBoundLoad(CodeGenLanguage.CSharp, true /* rootHasBindings */, true /* namedTemplate */);
        }

        private void AssertControlTemplateBoundLoad(CodeGenLanguage language, bool rootHasBindings, bool namedTemplate)
        {
            string rootBinding = rootHasBindings ? "Opacity='{x:Bind Opacity, Mode=OneWay}'" : "";
            string templateName = namedTemplate ? "x:Name='template'" : "x:Key='template'";

            string xaml = $@"
<ResourceDictionary
    x:Class='LibManagedDll.TemplateDictionary'
    xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
    xmlns:dll='using:LibManagedDll'>
    <ControlTemplate {templateName} TargetType='dll:LoadableTemplateControl'>
        <Grid {rootBinding}>
            <TextBlock x:Name='deferred' Text='{{x:Bind Greeting, Mode=OneWay}}'
                       x:Load='{{x:Bind IsVisible, Mode=OneWay}}'/>
        </Grid>
    </ControlTemplate>
</ResourceDictionary>";

            var context = new CodeGeneratorProjectContext(
                new Version(KnownVersions.Latest), "ControlTemplateBoundLoad");
            DirectUISchemaContext schema = _testHelper.LoadSchema(
                SchemaMode.ManagedRuntime | SchemaMode.LoadUserDll);

            var rewrittenXaml = new List<string>();
            List<FileNameAndContentPair> pairs = _testHelper.GenerateCodeBehind(
                context, new List<string> { xaml }, schema, language, rewrittenXaml);

            // Verify rewriting produced the single document used by the connection checks.
            Assert.AreEqual(1, rewrittenXaml.Count);

            string code = string.Join(Environment.NewLine, pairs.Select(pair => pair.Contents));

            // Find each obj<N> field used as a FindName receiver.
            Match[] lookups = Regex.Matches(code,
                @"(?<field>obj\d+)\.FindName")
                .Cast<Match>().ToArray();

            // Verify both immediate updates and deferred replay include a load lookup.
            Assert.AreEqual(2, lookups.Length, code);

            foreach (Match lookup in lookups)
            {
                string field = lookup.Groups["field"].Value;

                // Verify the receiver is declared as a Grid field in the requested language.
                string declaration = language == CodeGenLanguage.CSharp
                    ? $@"global::Microsoft\.UI\.Xaml\.Controls\.Grid\s+{field}"
                    : $@"::winrt::Microsoft::UI::Xaml::Controls::Grid\s+{field}";
                Assert.IsTrue(Regex.IsMatch(code, declaration),
                    $"Load lookup must use the declared {language} template visual root: {code}");

                // Verify the generated code assigns the field a reference.
                string assignment = $"{field} = ";
                Assert.IsTrue(Regex.IsMatch(code, assignment),
                    $"Template visual root must be connected: {code}");

                // Verify the Grid's rewritten connection ID matches the obj<N> field suffix.
                Assert.IsTrue(Regex.IsMatch(rewrittenXaml[0],
                    $@"<Grid\b[^>]*\bx:ConnectionId\s*=\s*['""]{field.Substring(3)}['""]"),
                    $"Rewritten XAML must connect the same visual root used for load lookups: {rewrittenXaml[0]}");
            }
        }

        [TestMethod]
        public void CodeGenerator_ContentPropertyDoesNotPromoteReturnTypeStub()
        {
            string xaml = @"
<Page
    xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
    <ScrollView />
</Page>";

            DirectUISchemaContext schema = _testHelper.LoadSchema(SchemaMode.ManagedRuntime);
            TypeInfoCollector collector = _testHelper.CollectTypes(xaml, schema);
            CodeGeneratorProjectContext context = new CodeGeneratorProjectContext(
                new Version(KnownVersions.Latest),
                "ContentPropertyReturnTypeStub");

            List<FileNameAndContentPair> pairs = _testHelper.GenerateTypeInfo(
                false,
                collector.SchemaInfo,
                context.ProjectInfo,
                new ClassName("MyNamespace.App"),
                CodeGenLanguage.CSharp);

            string code = string.Join(Environment.NewLine, pairs.Select(pair => pair.Contents));
            Match scrollPresenter = Regex.Match(code,
                @"case \d+:\s*//\s*Microsoft\.UI\.Xaml\.Controls\.Primitives\.ScrollPresenter\b(?<body>[\s\S]*?)break;");

            Assert.IsTrue(scrollPresenter.Success, code);
            StringAssert.Contains(scrollPresenter.Groups["body"].Value, "userType.SetIsReturnTypeStub();");
        }

        [TestMethod]
        public void CodeGenerator_NormalUsage()
        {
            string xaml = @"
<Page
    xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
    x:Class='MyNamespace.MyClass'>
    <Grid>
        <Button x:Name='btn' Click='ClickHandler' />
        <Button x:Name='btn2' Click='ClickHandler' Loaded='LoadedHandler' />
        <Button x:Name='btn3' x:FieldModifier='public' />
    </Grid>
</Page>";

            List<string> xamlStrings = new List<string>();
            xamlStrings.Add(xaml);

            CodeGeneratorProjectContext context = new CodeGeneratorProjectContext(new Version(KnownVersions.Latest));
            DirectUISchemaContext schema = _testHelper.LoadSchema(SchemaMode.ManagedRuntime);

            context.IsPass1 = true;

            for (CodeGenLanguage lang = CodeGenLanguage.CSharp; lang <= CodeGenLanguage.VisualBasic; lang++)
            {
                List<FileNameAndContentPair> pairs = _testHelper.GenerateCodeBehind(context, xamlStrings, schema, lang);
                Assert.AreEqual(pairs.Count, 1);
            }

            context.IsPass1 = false;

            for (CodeGenLanguage lang = CodeGenLanguage.CSharp; lang <= CodeGenLanguage.VisualBasic; lang++)
            {
                List<FileNameAndContentPair> pairs = _testHelper.GenerateCodeBehind(context, xamlStrings, schema, lang);
                Assert.AreEqual(pairs.Count, 1);
            }
        }

        [TestMethod]
        public void CodeGenerator_FieldModifiersAreCultureInvariant_CSharp()
        {
            AssertFieldModifiersAreCultureInvariant(CodeGenLanguage.CSharp);
        }

        [TestMethod]
        public void CodeGenerator_FieldModifiersAreCultureInvariant_CppCX()
        {
            AssertFieldModifiersAreCultureInvariant(CodeGenLanguage.Cpp);
        }

        [TestMethod]
        public void CodeGenerator_FieldModifiersAreCultureInvariant_CppWinRT()
        {
            AssertFieldModifiersAreCultureInvariant(CodeGenLanguage.CppWinRT);
        }

        [TestMethod]
        public void CodeGenerator_FieldModifiersAreCultureInvariant_VisualBasic()
        {
            AssertFieldModifiersAreCultureInvariant(CodeGenLanguage.VisualBasic);
        }

        private void AssertFieldModifiersAreCultureInvariant(CodeGenLanguage language)
        {
            string additionalFields = language == CodeGenLanguage.VisualBasic
                ? @"<Button x:Name='friendUpper' x:FieldModifier='FRIEND' />
                    <Button x:Name='internalLower' x:FieldModifier='internal' />"
                : language == CodeGenLanguage.CSharp
                    ? "<Button x:Name='internalUpper' x:FieldModifier='INTERNAL' />"
                    : "";
            string xaml = $@"
<Page
    x:Class='MyNamespace.MyClass'
    xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
    <Grid>
        <Button x:Name='privateUpper' x:FieldModifier='PRIVATE' />
        <Button x:Name='privateMixed' x:FieldModifier='pRiVaTe' />
        <Button x:Name='publicUpper' x:FieldModifier='PUBLIC' />
        <Button x:Name='protectedUpper' x:FieldModifier='PROTECTED' />
        {additionalFields}
    </Grid>
</Page>";
            var expectedModifiers = new Dictionary<string, string>
            {
                { "privateUpper", "private" },
                { "privateMixed", "private" },
                { "publicUpper", "public" },
                { "protectedUpper", "protected" }
            };
            if (language == CodeGenLanguage.VisualBasic)
            {
                expectedModifiers.Add("friendUpper", "friend");
                expectedModifiers.Add("internalLower", "internal");
            }
            else if (language == CodeGenLanguage.CSharp)
            {
                expectedModifiers.Add("internalUpper", "internal");
            }

            CultureInfo originalCulture = CultureInfo.CurrentCulture;
            try
            {
                foreach (string cultureName in new[] { "en-US", "tr-TR" })
                {
                    CultureInfo.CurrentCulture = CultureInfo.GetCultureInfo(cultureName);
                    var context = new CodeGeneratorProjectContext(
                        new Version(KnownVersions.Latest), "InvariantFieldModifiers") { IsPass1 = true };
                    DirectUISchemaContext schema = _testHelper.LoadSchema(SchemaMode.ManagedRuntime);
                    List<FileNameAndContentPair> pairs = _testHelper.GenerateCodeBehind(
                        context, new List<string> { xaml }, schema, language);
                    string code = string.Join(Environment.NewLine, pairs.Select(pair => pair.Contents));

                    foreach (var field in expectedModifiers)
                    {
                        string pattern;
                        switch (language)
                        {
                            case CodeGenLanguage.CSharp:
                                pattern = $@"\b{field.Value}\s+global::Microsoft\.UI\.Xaml\.Controls\.Button\s+{field.Key};";
                                break;
                            case CodeGenLanguage.Cpp:
                                pattern = $@"\b{field.Value}:\s+::Microsoft::UI::Xaml::Controls::Button\^\s+{field.Key};";
                                break;
                            case CodeGenLanguage.CppWinRT:
                                pattern = $@"\bprivate:[\s\S]*?::winrt::Microsoft::UI::Xaml::Controls::Button\s+_{field.Key}\{{nullptr\}};";
                                break;
                            default:
                                string modifier = CultureInfo.InvariantCulture.TextInfo.ToTitleCase(field.Value);
                                pattern = $@"\b{modifier}\s+WithEvents\s+{field.Key}\s+As\s+Global\.Microsoft\.UI\.Xaml\.Controls\.Button\b";
                                break;
                        }
                        Assert.IsTrue(Regex.IsMatch(code, pattern), $"{cultureName}, {language}: {code}");
                    }
                }
            }
            finally
            {
                CultureInfo.CurrentCulture = originalCulture;
            }
        }

        [TestMethod]
        public void CodeGenerator_CppWinRTNamedResourceStrings()
        {
            // Named resources need fields; resources with only x:Key must not generate fields.
            AssertCppWinRTNamedStrings(@"
    <Grid>
        <Grid.Resources>
            <x:String x:Name='namedText'>Resource value</x:String>
            <x:String x:Key='emptyKey' x:Name='emptyText'></x:String>
            <x:String x:Key='unnamedText'>Unnamed value</x:String>
        </Grid.Resources>
        <Button x:Name='button' />
    </Grid>", "NamedResourceStrings");
        }

        [TestMethod]
        public void CodeGenerator_CppWinRTNamedInlineStrings()
        {
            // Property-element strings need the same field projection as resource strings.
            AssertCppWinRTNamedStrings(@"
    <StackPanel>
        <TextBlock>
            <TextBlock.Text><x:String x:Name='namedText'>Inline value</x:String></TextBlock.Text>
        </TextBlock>
        <TextBlock>
            <TextBlock.Text><x:String x:Name='emptyText'></x:String></TextBlock.Text>
        </TextBlock>
        <TextBlock><TextBlock.Text><x:String>Unnamed value</x:String></TextBlock.Text></TextBlock>
        <Button x:Name='button' />
    </StackPanel>", "NamedInlineStrings");
        }

        [TestMethod]
        public void CodeGenerator_CppWinRTLoadClearsNamedStrings()
        {
            // Unloading must clear string values without changing reference-field cleanup.
            AssertCppWinRTDeferredNamedStrings("x:Load='False'", "LoadNamedStrings");
        }

        [TestMethod]
        public void CodeGenerator_CppWinRTDeferLoadStrategyClearsNamedStrings()
        {
            // Lazy creation must use the same string cleanup contract as x:Load.
            AssertCppWinRTDeferredNamedStrings("x:DeferLoadStrategy='Lazy'", "DeferLoadNamedStrings");
        }

        private void AssertCppWinRTDeferredNamedStrings(string directive, string projectName)
        {
            // Cover resource, nonempty inline, and empty inline fields under one deferred ancestor.
            string xaml = @"
<Page xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
    x:Class='MyNamespace.MyPage'>
    <Grid x:Name='deferredPanel' " + directive + @">
        <Grid.Resources>
            <x:String x:Name='resourceText'>Resource value</x:String>
        </Grid.Resources>
        <TextBlock>
            <TextBlock.Text><x:String x:Name='inlineText'>Inline value</x:String></TextBlock.Text>
        </TextBlock>
        <TextBlock>
            <TextBlock.Text><x:String x:Name='emptyText'></x:String></TextBlock.Text>
        </TextBlock>
        <Button x:Name='button' />
    </Grid>
</Page>";
            DirectUISchemaContext schema = _testHelper.LoadSchema(SchemaMode.ManagedRuntime);
            var context = new CodeGeneratorProjectContext(new Version(KnownVersions.Latest), projectName);
            List<FileNameAndContentPair> pairs = _testHelper.GenerateCodeBehind(
                context, new List<string> { xaml }, schema, CodeGenLanguage.CppWinRT);

            Assert.AreEqual(1, pairs.Count);
            // hstring(nullptr) is deleted, but reference handles must still clear to nullptr.
            foreach (string name in new[] { "resourceText", "inlineText", "emptyText" })
            {
                StringAssert.Contains(pairs[0].Contents, name + "(::winrt::hstring{});");
                Assert.IsFalse(pairs[0].Contents.Contains(name + "(nullptr);"));
            }
            StringAssert.Contains(pairs[0].Contents, "deferredPanel(nullptr);");
            StringAssert.Contains(pairs[0].Contents, "button(nullptr);");
        }

        [TestMethod]
        public void CodeGenerator_CSharpNamedStringsGuardNullTargets()
        {
            // Only C#/WinRT string casts need a null guard; control and legacy casts stay unchanged.
            string xaml = @"
<Page xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
    x:Class='MyNamespace.MyPage'>
    <Page.Resources>
        <x:String x:Name='resourceText'>Resource value</x:String>
        <x:String x:Key='emptyKey' x:Name='emptyText'></x:String>
    </Page.Resources>
    <StackPanel>
        <TextBlock><TextBlock.Text><x:String x:Name='inlineText'>Inline value</x:String></TextBlock.Text></TextBlock>
        <Button x:Name='button' />
    </StackPanel>
</Page>";
            DirectUISchemaContext schema = _testHelper.LoadSchema(SchemaMode.ManagedRuntime);
            var context = new CodeGeneratorProjectContext(new Version(KnownVersions.Latest), "CSharpNamedStrings");
            context.ProjectInfo.UsingCSWinRT = true;
            List<FileNameAndContentPair> pairs = _testHelper.GenerateCodeBehind(
                context, new List<string> { xaml }, schema, CodeGenLanguage.CSharp);
            Assert.AreEqual(1, pairs.Count);
            foreach (string name in new[] { "resourceText", "emptyText", "inlineText" })
            {
                StringAssert.Contains(pairs[0].Contents, "this." + name +
                    " = target == null ? null : global::WinRT.CastExtensions.As<global::System.String>(target);");
            }
            StringAssert.Contains(pairs[0].Contents,
                "global::WinRT.CastExtensions.As<global::Microsoft.UI.Xaml.Controls.Button>(target)");
            Assert.IsFalse(pairs[0].Contents.Contains(
                "target == null ? null : global::WinRT.CastExtensions.As<global::Microsoft.UI.Xaml.Controls.Button>"));
            context.ProjectInfo.UsingCSWinRT = false;
            pairs = _testHelper.GenerateCodeBehind(
                context, new List<string> { xaml }, schema, CodeGenLanguage.CSharp);
            foreach (string name in new[] { "resourceText", "emptyText", "inlineText" })
            {
                StringAssert.Contains(pairs[0].Contents, "this." + name + " = (global::System.String)target;");
            }
            Assert.IsFalse(pairs[0].Contents.Contains("target == null ? null :"));
        }

        [TestMethod]
        public void CodeGenerator_CSharpXStringDataTypeIsGloballyQualified()
        {
            // GH #6088: a project namespace such as 'WinUIExtensions.System' must not capture the
            // System.String that x:DataType="x:String" produces in the generated x:Bind code.
            string xaml = @"
<Page x:Class='LibManagedDll.BindPathParserClass'
    xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
    <ListView x:Name='ListViewCtrl'>
        <ListView.ItemTemplate>
            <DataTemplate x:DataType='x:String'>
                <TextBlock Text='{x:Bind}' />
            </DataTemplate>
        </ListView.ItemTemplate>
    </ListView>
</Page>";
            DirectUISchemaContext schema = _testHelper.LoadSchema(SchemaMode.ManagedRuntime | SchemaMode.LoadUserDll);
            foreach (bool usingCSWinRT in new[] { true, false })
            {
                var context = new CodeGeneratorProjectContext(new Version(KnownVersions.Latest), "WinUIExtensions");
                context.ProjectInfo.UsingCSWinRT = usingCSWinRT;
                string code = string.Join(Environment.NewLine, _testHelper.GenerateCodeBehind(
                    context, new List<string> { xaml }, schema, CodeGenLanguage.CSharp).Select(p => p.Contents));

                StringAssert.Contains(code, "private global::System.String dataRoot;");
                StringAssert.Contains(code, "private void Update_(global::System.String obj, int phase)");

                AssertNoNamespaceCapturableNames(code, $"UsingCSWinRT={usingCSWinRT}");
            }
        }

        [TestMethod]
        public void CodeGenerator_CSharpXPropertyNamesAreGloballyQualified()
        {
            // An x:Property's changed event was declared with a bare System.ComponentModel/Microsoft.UI.Xaml.Data
            // name, which a project namespace such as 'App1.System' captures (CS0234, same failure as GH #6088).
            foreach (bool usingCSWinRT in new[] { true, false })
            {
                string code = GenerateXPropertyPass1(CodeGenLanguage.CSharp, usingCSWinRT);

                string eventArgsType = usingCSWinRT
                    ? "global::System.ComponentModel.PropertyChangedEventArgs"
                    : "global::Microsoft.UI.Xaml.Data.PropertyChangedEventArgs";
                StringAssert.Contains(code, "public global::System.String Title");
                StringAssert.Contains(code, "public event " + eventArgsType.Replace("EventArgs", "EventHandler") + " TitleChanged;");
                StringAssert.Contains(code, "TitleChanged(this, new " + eventArgsType + "(\"Title\"));");
                AssertNoNamespaceCapturableNames(code, $"UsingCSWinRT={usingCSWinRT}");
            }
        }

        [TestMethod]
        public void CodeGenerator_VisualBasicXPropertyNamesAreGloballyQualified()
        {
            string code = GenerateXPropertyPass1(CodeGenLanguage.VisualBasic, false);

            StringAssert.Contains(code, "Public Property Title() As Global.System.String");
            StringAssert.Contains(code, "Public Event TitleChanged As Global.Microsoft.UI.Xaml.Data.PropertyChangedEventHandler");
            StringAssert.Contains(code, "RaiseEvent TitleChanged(Me, New Global.Microsoft.UI.Xaml.Data.PropertyChangedEventArgs(\"Title\"))");
        }

        private string GenerateXPropertyPass1(CodeGenLanguage language, bool usingCSWinRT)
        {
            string xaml = @"
<Page x:Class='App1.MainPage'
    xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
    <Grid />
</Page>";
            DirectUISchemaContext schema = _testHelper.LoadSchema(SchemaMode.ManagedRuntime);
            var context = new CodeGeneratorProjectContext(new Version(KnownVersions.Latest), "App1");
            context.IsPass1 = true;
            context.ProjectInfo.UsingCSWinRT = usingCSWinRT;

            // <x:Property Name="Title" Type="x:String" /> and <x:Property Name="Count" Type="x:Int32" IsReadOnly="True" />
            List<FileNameAndContentPair> pairs = _testHelper.GenerateCodeBehind(
                context, new List<string> { xaml }, schema, language,
                configureFileInfo: fileInfo =>
                {
                    fileInfo.AddXProperty("Title", "System.String");
                    fileInfo.AddXProperty("Count", "System.Int32", isReadOnly: true);
                });
            return string.Join(Environment.NewLine, pairs.Select(pair => pair.Contents));
        }

        // Generated code sits inside the project's namespaces, so C# looks up the first identifier of a
        // qualified name there before the global namespace: 'System.String' binds to 'App1.System' if the
        // project has one. Names written into generated code must therefore start with 'global::'.
        private static void AssertNoNamespaceCapturableNames(string code, string context)
        {
            var roots = new HashSet<string> { "System", "Microsoft", "Windows", "WinRT" };
            string[] unqualified = CSharpSyntaxTree.ParseText(code).GetRoot().DescendantNodes()
                .OfType<IdentifierNameSyntax>()
                .Where(id => roots.Contains(id.Identifier.ValueText)
                    && !id.Ancestors().OfType<UsingDirectiveSyntax>().Any()
                    && ((id.Parent is QualifiedNameSyntax qn && qn.Left == id)
                        || (id.Parent is MemberAccessExpressionSyntax ma && ma.Expression == id)))
                .Select(id => id.Parent.Parent.ToString())
                .ToArray();
            Assert.AreEqual(0, unqualified.Length,
                $"{context}: names not qualified with global:: : " + string.Join(" | ", unqualified));
        }

        private void AssertCppWinRTNamedStrings(string content, string projectName)
        {
            // Check field declarations in pass 1 and connection callbacks in pass 2.
            string xaml = @"
<Page
    xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
    x:Class='MyNamespace.MyPage'>" + content + "</Page>";
            DirectUISchemaContext schema = _testHelper.LoadSchema(SchemaMode.ManagedRuntime);
            var context = new CodeGeneratorProjectContext(new Version(KnownVersions.Latest), projectName);
            context.ProjectInfo.ClassToHeaderFileMap = new Dictionary<string, string>();
            context.IsPass1 = true;
            List<FileNameAndContentPair> pass1 = _testHelper.GenerateCodeBehind(
                context, new List<string> { xaml }, schema, CodeGenLanguage.CppWinRT);

            Assert.AreEqual(1, pass1.Count);
            foreach (string name in new[] { "namedText", "emptyText" })
            {
                StringAssert.Contains(pass1[0].Contents, "::winrt::hstring " + name + "()");
                StringAssert.Contains(pass1[0].Contents, "return _" + name + ";");
                StringAssert.Contains(pass1[0].Contents, "void " + name + "(::winrt::hstring value)");
                StringAssert.Contains(pass1[0].Contents, "_" + name + " = value;");
                StringAssert.Contains(pass1[0].Contents, "::winrt::hstring _" + name + "{};");
            }
            Assert.IsFalse(pass1[0].Contents.Contains("::winrt::System::String"));
            Assert.IsFalse(pass1[0].Contents.Contains("_unnamedText"));
            StringAssert.Contains(pass1[0].Contents, "::winrt::Microsoft::UI::Xaml::Controls::Button _button{nullptr};");

            context.IsPass1 = false;
            XamlDomValidator validator = _testHelper.ValidateXAML(xaml, schema);
            Assert.AreEqual(0, validator.Errors.Count,
                String.Join(", ", validator.Errors.Select(error => error.ErrorCode + ": " + error.Message)));
            List<FileNameAndContentPair> pass2 = _testHelper.GenerateCodeBehind(
                context, new List<string> { xaml }, schema, CodeGenLanguage.CppWinRT);
            Assert.AreEqual(1, pass2.Count);
            foreach (string name in new[] { "namedText", "emptyText" })
            {
                StringAssert.Contains(pass2[0].Contents, "this->" + name + "(targetElement);");
            }
            StringAssert.Contains(pass2[0].Contents,
                "auto targetElement = target ? target.as<::winrt::hstring>() : ::winrt::hstring{};");
            StringAssert.Contains(pass2[0].Contents,
                "auto targetElement = target.as<::winrt::Microsoft::UI::Xaml::Controls::Button>();");
            Assert.IsFalse(pass2[0].Contents.Contains("::winrt::System::String"));
        }

        [TestMethod]
        public void CodeGenerator_CppWinRTMultipleViewsKeepBoxedStrings_StringFirst()
        {
            AssertCppWinRTMultipleViewStrings(false, null);
        }

        [TestMethod]
        public void CodeGenerator_CppWinRTMultipleViewsKeepBoxedStrings_ObjectFirst()
        {
            AssertCppWinRTMultipleViewStrings(true, null);
        }

        [TestMethod]
        public void CodeGenerator_CppWinRTMultipleViewsLoadClearsMergedStrings()
        {
            AssertCppWinRTMultipleViewStrings(false, "x:Load='False'");
        }

        [TestMethod]
        public void CodeGenerator_CppWinRTMultipleViewsDeferLoadClearsMergedStrings()
        {
            AssertCppWinRTMultipleViewStrings(true, "x:DeferLoadStrategy='Lazy'");
        }

        private void AssertCppWinRTMultipleViewStrings(bool objectViewFirst, string directive)
        {
            string pageStart = @"
<Page xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
    x:Class='MyNamespace.MyPage'>
    <Grid x:Name='panel' " + directive + ">";
            string stringView = pageStart + @"
        <Grid.Resources>
            <x:String x:Name='sharedText'>Resource value</x:String>
            <x:String x:Name='emptySharedText'></x:String>
            <x:String x:Name='stringText'>String value</x:String>
        </Grid.Resources>
    </Grid>
</Page>";
            string objectView = pageStart + @"
        <Grid.Resources>
            <x:String x:Name='stringText'>Other string value</x:String>
        </Grid.Resources>
        <StackPanel>
            <Button x:Name='sharedText' Click='OnClick'/>
            <Button x:Name='emptySharedText'/>
            <Button Click='OnClick'/>
        </StackPanel>
    </Grid>
</Page>";
            var views = objectViewFirst
                ? new List<string> { objectView, stringView }
                : new List<string> { stringView, objectView };
            DirectUISchemaContext schema = _testHelper.LoadSchema(SchemaMode.ManagedRuntime);
            var context = new CodeGeneratorProjectContext(
                new Version(KnownVersions.Latest), "MultipleViewStrings_" + objectViewFirst + "_" + (directive == null ? "Immediate" : "Deferred"));
            context.ProjectInfo.ClassToHeaderFileMap = new Dictionary<string, string>();
            context.IsPass1 = true;
            List<FileNameAndContentPair> pass1 = _testHelper.GenerateCodeBehind(
                context, views, schema, CodeGenLanguage.CppWinRT);

            Assert.AreEqual(1, pass1.Count);
            foreach (string name in new[] { "sharedText", "emptySharedText" })
            {
                StringAssert.Contains(pass1[0].Contents,
                    "void " + name + "(::winrt::Windows::Foundation::IInspectable value)");
            }
            StringAssert.Contains(pass1[0].Contents, "void stringText(::winrt::hstring value)");

            context.IsPass1 = false;
            List<FileNameAndContentPair> pass2 = _testHelper.GenerateCodeBehind(
                context, views, schema, CodeGenLanguage.CppWinRT);
            Assert.AreEqual(1, pass2.Count);
            string code = pass2[0].Contents;

            if (directive != null)
            {
                foreach (string name in new[] { "sharedText", "emptySharedText" })
                {
                    StringAssert.Contains(code, name + "(nullptr);");
                    Assert.IsFalse(code.Contains(name + "(::winrt::hstring{});"),
                        "Merged object cleanup must not receive an hstring for " + name);
                }
                StringAssert.Contains(code, "stringText(::winrt::hstring{});");
                StringAssert.Contains(code, "panel(nullptr);");
            }

            string stringTarget = @"auto targetElement = target \? target\.as<::winrt::hstring>\(\) : ::winrt::hstring\{\};\s*";
            string buttonTarget = @"auto targetElement = target\.as<::winrt::Microsoft::UI::Xaml::Controls::Button>\(\);\s*";
            foreach (string name in new[] { "sharedText", "emptySharedText" })
            {
                Assert.IsTrue(Regex.IsMatch(code,
                    @"case \d+:\s*\{\s*this->" + name + @"\(target\);\s*\}\s*break;"),
                    "The boxed string connection must not declare or convert an unused targetElement for " + name);
                Assert.IsTrue(Regex.IsMatch(code, buttonTarget + @"this->" + name + @"\(targetElement\);"),
                    "The button connection must retain its concrete type for " + name);
            }
            Assert.IsTrue(Regex.IsMatch(code, stringTarget + @"this->stringText\(targetElement\);"),
                "A string-only field must receive the null-safe hstring value.");
            Assert.IsTrue(Regex.IsMatch(code, buttonTarget +
                @"this->sharedText\(targetElement\);\s*auto weakThis = [^\r\n]+;\s*targetElement\.Click\(\[weakThis\]"),
                "The shared button field must retain a typed local for event hookup.");
            Assert.IsTrue(Regex.IsMatch(code, buttonTarget +
                @"auto weakThis = [^\r\n]+;\s*targetElement\.Click\(\[weakThis\]"),
                "An event-only connection must retain a typed local without a field assignment.");
        }

        [TestMethod]
        public void CodeGenerator_MultipleViewUsage()
        {
            string xaml1 = @"
<Page
    xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
    x:Class='MyNamespace.MyClass'>
    <Grid>
        <Button x:Name='btn' Click='ClickHandler' />
        <Button x:Name='btn2' Click='ClickHandler' Loaded='LoadedHandler' />
        <Button x:Name='btn3' x:FieldModifier='public' />
    </Grid>
</Page>";
            string xaml2 = @"
<Page
    xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
    x:Class='MyNamespace.MyClass'>
    <Grid>
        <Button x:Name='btn' Click='ClickHandler' />
        <CheckBox x:Name='btn2' Checked='CheckedHandler' Loaded='LoadedHandler' />
        <Button x:Name='btn4' x:FieldModifier='public' />
    </Grid>
</Page>";

            List<string> xamlStrings = new List<string>();
            xamlStrings.Add(xaml1);
            xamlStrings.Add(xaml2);

            CodeGeneratorProjectContext context = new CodeGeneratorProjectContext(new Version(KnownVersions.Latest));
            DirectUISchemaContext schema = _testHelper.LoadSchema(SchemaMode.ManagedRuntime);

            context.IsPass1 = true;

            for (CodeGenLanguage lang = CodeGenLanguage.CSharp; lang <= CodeGenLanguage.VisualBasic; lang++)
            {
                List<FileNameAndContentPair> pairs = _testHelper.GenerateCodeBehind(context, xamlStrings, schema, lang);
                Assert.AreEqual(pairs.Count, 1);
                Assert.IsTrue(pairs[0].Contents.Contains("ButtonBase"));
            }

            context.IsPass1 = false;

            for (CodeGenLanguage lang = CodeGenLanguage.CSharp; lang <= CodeGenLanguage.VisualBasic; lang++)
            {
                List<FileNameAndContentPair> pairs = _testHelper.GenerateCodeBehind(context, xamlStrings, schema, lang);
                Assert.AreEqual(pairs.Count, 1);
                Assert.IsFalse(pairs[0].Contents.Contains("ButtonBase"));
            }
        }

[TestMethod]
        public void CodeGenerator_ObsoleteWithoutMessageSuppressesCS0612()
        {
            string typeInfoXaml = @"
<Page
    xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
    xmlns:dll='using:LibManagedDll'>
    <Page.Resources>
        <dll:ObsoleteClassHolder x:Key='obsolete' ObsoleteProperty='value' />
    </Page.Resources>
</Page>";
            string codeBehindXaml = @"
<Page
    xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
    xmlns:dll='using:LibManagedDll'
    x:Class='MyNamespace.MyPage'>
    <dll:ObsoleteClass x:Name='obsoleteElement' />
</Page>";

            DirectUISchemaContext schema = _testHelper.LoadSchema(SchemaMode.LoadUserDll);
            CodeGeneratorProjectContext context = new CodeGeneratorProjectContext(
                new Version(KnownVersions.Latest),
                "ObsoleteWithoutMessage");
            context.IsLibrary = true;
            context.RootNamespace = "MyNamespace";
            context.ProjectInfo.SetCodeGenFlags("FullXamlMetadataProvider");
            CompilerDomRootToken domRoot = _testHelper.LoadXamlDom(typeInfoXaml, schema);
            XamlDomValidator validator = _testHelper.ValidateXamlDom(domRoot, false);
            Assert.AreEqual(0, validator.Errors.Count);
            TypeInfoCollector collector = new TypeInfoCollector(schema);
            collector.Collect(domRoot);

            List<FileNameAndContentPair> pairs = _testHelper.GenerateTypeInfo(
                false,
                collector.SchemaInfo,
                context.ProjectInfo,
                new ClassName("MyNamespace.App"),
                CodeGenLanguage.CSharp);

            Assert.AreEqual(1, pairs.Count);
            Assert.IsTrue(pairs[0].Contents.Contains("#pragma warning disable 0612, 0618"));
            Assert.IsTrue(pairs[0].Contents.Contains("ObsoleteClass.FromString"));
            Assert.IsTrue(pairs[0].Contents.Contains("that.ObsoleteProperty"));

            context.IsPass1 = true;
            pairs = _testHelper.GenerateCodeBehind(
                context,
                new List<string> { codeBehindXaml },
                schema,
                CodeGenLanguage.CSharp);

            Assert.AreEqual(1, pairs.Count);
            Assert.IsTrue(pairs[0].Contents.Contains("#pragma warning disable 0612, 0618"));

            context.IsPass1 = false;
            pairs = _testHelper.GenerateCodeBehind(
                context,
                new List<string> { codeBehindXaml },
                schema,
                CodeGenLanguage.CSharp);

            Assert.AreEqual(1, pairs.Count);
            Assert.IsTrue(pairs[0].Contents.Contains("#pragma warning disable 0612, 0618"));
        }

        [TestMethod]
        public void CodeGenerator_CSharpTypeInfoPass1StubMatchesPass2PublicApi()
        {
            string xaml = @"
<Page
    xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
    xmlns:dll='using:LibManagedDll'>
    <Page.Resources>
        <dll:SimpleClass x:Key='key'/>
    </Page.Resources>
</Page>";

            DirectUISchemaContext schema = _testHelper.LoadSchema(SchemaMode.LoadUserDll);
            TypeInfoCollector collector = _testHelper.CollectTypes(xaml, schema);
            CodeGeneratorProjectContext context = new CodeGeneratorProjectContext(
                new Version(KnownVersions.Latest),
                "CSharpTypeInfoPass1Stub");
            context.IsLibrary = true;
            context.RootNamespace = "StubRoot";
            context.ProjectInfo.SetCodeGenFlags("FullXamlMetadataProvider");

            List<FileNameAndContentPair> pass1 = _testHelper.GenerateTypeInfo(
                true,
                collector.SchemaInfo,
                context.ProjectInfo,
                new ClassName("StubRoot.App"),
                CodeGenLanguage.CSharp);
            List<FileNameAndContentPair> pass2 = _testHelper.GenerateTypeInfo(
                false,
                collector.SchemaInfo,
                context.ProjectInfo,
                new ClassName("StubRoot.App"),
                CodeGenLanguage.CSharp);

            Assert.AreEqual(1, pass1.Count);
            Assert.AreEqual("XamlTypeInfo.g.cs", pass1[0].FileName);
            Assert.AreEqual(1, pass2.Count);

            List<string> pass1PublicSurface = ExtractXamlMetadataProviderPublicSurface(pass1[0].Contents);
            List<string> pass2PublicSurface = ExtractXamlMetadataProviderPublicSurface(pass2[0].Contents);
            Assert.IsNotNull(pass1PublicSurface, "Pass 1 did not generate XamlMetaDataProvider.");
            Assert.IsNotNull(pass2PublicSurface, "Pass 2 did not generate XamlMetaDataProvider.");
            CollectionAssert.AreEqual(
                pass2PublicSurface,
                pass1PublicSurface,
                "Pass 1 and pass 2 generated different XamlMetaDataProvider public APIs.");

            Assert.AreEqual(
                3,
                CountOccurrences(pass1[0].Contents, "throw new global::System.NotImplementedException();"));
            Assert.IsTrue(pass1[0].Contents.Contains("#pragma warning disable 3002, 3021"));
            Assert.IsFalse(pass1[0].Contents.Contains("internal partial class XamlTypeInfoProvider"));
            Assert.IsTrue(pass2[0].Contents.Contains("internal partial class XamlTypeInfoProvider"));
        }

        [TestMethod]
        public void CodeGenerator_CSharpTypeInfoPass1AndPass2OmitProviderWithoutLocalTypes()
        {
            CodeGeneratorProjectContext context = new CodeGeneratorProjectContext(
                new Version(KnownVersions.Latest),
                "CSharpTypeInfoNoLocalTypes");
            XamlSchemaCodeInfo schemaInfo = new XamlSchemaCodeInfo();

            List<FileNameAndContentPair> pass1 = _testHelper.GenerateTypeInfo(
                true,
                schemaInfo,
                context.ProjectInfo,
                new ClassName("CSharpTypeInfoNoLocalTypes.App"),
                CodeGenLanguage.CSharp);
            List<FileNameAndContentPair> pass2 = _testHelper.GenerateTypeInfo(
                false,
                schemaInfo,
                context.ProjectInfo,
                new ClassName("CSharpTypeInfoNoLocalTypes.App"),
                CodeGenLanguage.CSharp);

            Assert.AreEqual(1, pass1.Count);
            Assert.AreEqual("XamlTypeInfo.g.cs", pass1[0].FileName);
            Assert.AreEqual(1, pass2.Count);
            Assert.IsTrue(pass1[0].Contents.Contains("XamlMetaDataProvider API stub for managed pass 1."));
            Assert.IsTrue(pass1[0].Contents.Contains("// No local types."));
            Assert.IsNull(
                ExtractXamlMetadataProviderPublicSurface(pass1[0].Contents),
                "Pass 1 generated XamlMetaDataProvider without local types.");
            Assert.IsNull(
                ExtractXamlMetadataProviderPublicSurface(pass2[0].Contents),
                "Pass 2 generated XamlMetaDataProvider without local types.");
        }

        // The generated App partial is public by default, which gives an App declared without a modifier
        // public access. An app that wants an internal App opts out with this compilation symbol.
        private const string DisablePublicAppSymbol = "DISABLE_XAML_GENERATED_PUBLIC_APP";

        [TestMethod]
        public void CodeGenerator_CSharpInternalAppCompilesWithOptOut()
        {
            INamedTypeSymbol app = CompileAppParts(
                "namespace MyNamespace { internal partial class App { } }",
                GenerateAppTypeInfo(CodeGenLanguage.CSharp),
                DisablePublicAppSymbol);

            Assert.AreEqual(Accessibility.Internal, app.DeclaredAccessibility);
        }

        [TestMethod]
        public void CodeGenerator_CSharpAppWithoutModifierIsInternalOnlyWithOptOut()
        {
            string otherPart = "namespace MyNamespace { sealed partial class App { } }";
            string typeInfo = GenerateAppTypeInfo(CodeGenLanguage.CSharp);

            Assert.AreEqual(Accessibility.Public, CompileAppParts(otherPart, typeInfo).DeclaredAccessibility,
                "An App without a modifier must stay public by default: other assemblies can reference it.");
            Assert.AreEqual(Accessibility.Internal,
                CompileAppParts(otherPart, typeInfo, DisablePublicAppSymbol).DeclaredAccessibility,
                "The opt-out didn't give an App without a modifier the default access.");
        }

        [TestMethod]
        public void CodeGenerator_CSharpPublicAppStaysPublic()
        {
            string otherPart = "namespace MyNamespace { public partial class App { } }";
            string typeInfo = GenerateAppTypeInfo(CodeGenLanguage.CSharp);

            Assert.AreEqual(Accessibility.Public, CompileAppParts(otherPart, typeInfo).DeclaredAccessibility);
            Assert.AreEqual(Accessibility.Public,
                CompileAppParts(otherPart, typeInfo, DisablePublicAppSymbol).DeclaredAccessibility);
        }

        [TestMethod]
        public void CodeGenerator_CSharpAppWithoutCodeBehindIsInternalOnlyWithOptOut()
        {
            // The only other part of App is the one generated from App.xaml.
            string appXaml = @"
<Application
    xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
    x:Class='MyNamespace.App' />";

            CodeGeneratorProjectContext context = new CodeGeneratorProjectContext(
                new Version(KnownVersions.Latest),
                "AppWithoutCodeBehind");
            context.IsApplication = true;
            List<FileNameAndContentPair> appPairs = _testHelper.GenerateCodeBehind(
                context,
                new List<string> { appXaml },
                _testHelper.LoadSchema(SchemaMode.ManagedRuntime),
                CodeGenLanguage.CSharp);
            Assert.AreEqual(1, appPairs.Count);

            string typeInfo = GenerateAppTypeInfo(CodeGenLanguage.CSharp);
            Assert.AreEqual(Accessibility.Public,
                CompileAppParts(appPairs[0].Contents, typeInfo).DeclaredAccessibility,
                "A generated-only App must stay public by default.");
            Assert.AreEqual(Accessibility.Internal,
                CompileAppParts(appPairs[0].Contents, typeInfo, DisablePublicAppSymbol).DeclaredAccessibility,
                "The opt-out didn't give a generated-only App the default access.");
        }

        [TestMethod]
        public void CodeGenerator_VisualBasicAppPartialOmitsPublicWithOptOut()
        {
            string code = GenerateAppTypeInfo(CodeGenLanguage.VisualBasic);

            // Without the opt-out, a Friend App in App.xaml.vb conflicts with the generated part (BC30925).
            Assert.IsTrue(
                Regex.IsMatch(code,
                    @"^#If " + DisablePublicAppSymbol + @" Then\r?\n" +
                    @"\s*Partial Class App\r?\n" +
                    @"#Else\r?\n" +
                    @"\s*Partial Public Class App\r?\n" +
                    @"#End If\r?\n" +
                    @"\s*Implements ",
                    RegexOptions.Multiline),
                "The generated Visual Basic App partial can't omit Public." + Environment.NewLine + code);
        }

        private string GenerateAppTypeInfo(CodeGenLanguage language)
        {
            // Type info, and with it the App partial, is only generated when the XAML uses a type that needs it.
            string xaml = @"
<Page
    xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
    <ScrollView />
</Page>";

            TypeInfoCollector collector = _testHelper.CollectTypes(
                xaml, _testHelper.LoadSchema(SchemaMode.ManagedRuntime));
            CodeGeneratorProjectContext context = new CodeGeneratorProjectContext(
                new Version(KnownVersions.Latest),
                "AppAccessibility");

            List<FileNameAndContentPair> pairs = _testHelper.GenerateTypeInfo(
                false,
                collector.SchemaInfo,
                context.ProjectInfo,
                new ClassName("MyNamespace.App"),
                language);

            Assert.AreEqual(1, pairs.Count);
            return pairs[0].Contents;
        }

        private static INamedTypeSymbol CompileAppParts(
            string otherPart, string typeInfo, params string[] preprocessorSymbols)
        {
            // Accessibility needs no references; errors about missing types are expected and ignored.
            var options = new CSharpParseOptions(preprocessorSymbols: preprocessorSymbols);
            CSharpCompilation compilation = CSharpCompilation.Create(
                "AppAccessibility",
                new[]
                {
                    CSharpSyntaxTree.ParseText(otherPart, options),
                    CSharpSyntaxTree.ParseText(typeInfo, options),
                });

            INamedTypeSymbol app = compilation.GetTypeByMetadataName("MyNamespace.App");
            Assert.IsNotNull(app, "The App class was not found.");
            Assert.AreEqual(2, app.DeclaringSyntaxReferences.Length, "App must have both partial declarations.");

            string[] conflicts = compilation.GetDeclarationDiagnostics()
                .Where(diagnostic => diagnostic.Id == "CS0262")
                .Select(diagnostic => diagnostic.ToString())
                .ToArray();
            Assert.AreEqual(0, conflicts.Length, string.Join(Environment.NewLine, conflicts));
            return app;
        }

        private const string CommandParameterEnumXaml = @"
<Page
    xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
    xmlns:dll='using:LibManagedDll'>
    <Button>
        <Button.CommandParameter>
            <dll:MyEnum>MyEnum2</dll:MyEnum>
        </Button.CommandParameter>
    </Button>
</Page>";

        [TestMethod]
        public void CodeGenerator_CSharpEnumCreateFromStringReturnsEnumValue()
        {
            // GH #7633: <Button.CommandParameter><dll:MyEnum>MyEnum2</dll:MyEnum></Button.CommandParameter>
            // is created through XamlUserType.CreateFromString. With EnableTypedEnumCreateFromString it must produce
            // the enum, not its underlying integer.
            string code = GenerateEnumTypeInfo(CommandParameterEnumXaml, "CSharpEnumCreateFromString", true /* typedEnums */);
            StringAssert.Matches(code, new Regex(@"userType\.AddEnumValue\(""MyEnum2"", (global::)?LibManagedDll\.MyEnum\.MyEnum2\);"));

            Func<string, string, object> create = CompileGeneratedEnumCreateFromString(code);
            Action<string, string, string> assertEnum = (enumName, input, expected) =>
            {
                object value = create(enumName, input);
                Assert.AreEqual("Harness." + enumName, value?.GetType().FullName, $"CreateFromString(\"{input}\") for {enumName}");
                Assert.AreEqual(expected, value.ToString(), $"CreateFromString(\"{input}\") for {enumName}");
            };

            assertEnum("IntEnum", "Two", "Two");
            assertEnum("IntEnum", "two", "Two");
            assertEnum("IntEnum", "One, Four", "5");
            assertEnum("IntEnum", "2", "Two");
            assertEnum("SByteEnum", "NegativeOne", "NegativeOne");
            assertEnum("LongEnum", "Big", "Big");
            assertEnum("ULongEnum", "Three", "Three");
        }

        [TestMethod]
        public void CodeGenerator_CSharpEnumCreateFromStringKeepsUnderlyingValueByDefault()
        {
            // Without EnableTypedEnumCreateFromString the generated code keeps the shipped behavior: enum text is
            // returned as the enum's underlying integer type, so existing apps see the same payload after a rebuild.
            string code = GenerateEnumTypeInfo(CommandParameterEnumXaml, "CSharpEnumCreateFromStringDefault", false /* typedEnums */);
            StringAssert.Matches(code, new Regex(@"userType\.AddEnumValue\(""MyEnum2"", (global::)?LibManagedDll\.MyEnum\.MyEnum2\);"));
            Assert.IsFalse(code.Contains("global::System.Enum.ToObject("), "Typed enum boxing must be opt-in.");

            Func<string, string, object> create = CompileGeneratedEnumCreateFromString(code);
            Action<string, string, Type, object> assertValue = (enumName, input, expectedType, expected) =>
            {
                object value = create(enumName, input);
                Assert.AreEqual(expectedType, value?.GetType(), $"CreateFromString(\"{input}\") for {enumName}");
                Assert.AreEqual(expected, value, $"CreateFromString(\"{input}\") for {enumName}");
            };

            assertValue("IntEnum", "Two", typeof(int), 2);
            assertValue("IntEnum", "One, Four", typeof(int), 5);
            assertValue("SByteEnum", "NegativeOne", typeof(sbyte), (sbyte)-1);
            assertValue("LongEnum", "Big", typeof(long), 0x100000000L);
            assertValue("ULongEnum", "Three", typeof(ulong), 3UL);
        }

        [TestMethod]
        public void CodeGenerator_CSharpEnumOptInPreservesMainTextWhenUnsetOrReset()
        {
            DirectUISchemaContext schema = _testHelper.LoadSchema(SchemaMode.LoadUserDll);
            TypeInfoCollector collector = _testHelper.CollectTypes(CommandParameterEnumXaml, schema);
            var context = new CodeGeneratorProjectContext(
                new Version(KnownVersions.Latest), "CSharpEnumCompatibility");
            Func<string> generate = () => string.Join(Environment.NewLine,
                _testHelper.GenerateTypeInfo(false, collector.SchemaInfo, context.ProjectInfo,
                    new ClassName("MyNamespace.App"), CodeGenLanguage.CSharp)
                    .Select(pair => pair.Contents));

            // Copied verbatim from 60b11bf5e3's Basic/CSharp/Simple/generated/XamlTypeInfo.g.cs.
            // Pin CRLF explicitly, including the two trailing spaces inside the method.
            string expectedMethod = (@"        override public object CreateFromString(string input)
        {
            if (BoxedType != null)
            {
                return BoxInstance(BoxedType.CreateFromString(input));
            }

            if (CreateFromStringMethod != null)
            {
                return this.CreateFromStringMethod(input);
            }
            else if (_enumValues != null)
            {
                long value = 0;

                string[] valueParts = input.Split(',');

                foreach (string valuePart in valueParts) " + @"
                {
                    object partValue;
                    long enumFieldValue = 0;
                    try
                    {
                        if (_enumValues.TryGetValue(valuePart.Trim(), out partValue))
                        {
                            enumFieldValue = global::System.Convert.ToInt64(partValue);
                        }
                        else
                        {
                            try
                            {
                                enumFieldValue = global::System.Convert.ToInt64(valuePart.Trim());
                            }
                            catch( global::System.FormatException )
                            {
                                foreach( string key in _enumValues.Keys )
                                {
                                    if( string.Compare(valuePart.Trim(), key, global::System.StringComparison.OrdinalIgnoreCase) == 0 )
                                    {
                                        if( _enumValues.TryGetValue(key.Trim(), out partValue) )
                                        {
                                            enumFieldValue = global::System.Convert.ToInt64(partValue);
                                            break;
                                        }
                                    }
                                }
                            }
                        }
                        value |= enumFieldValue; " + @"
                    }
                    catch( global::System.FormatException )
                    {
                        throw new global::System.ArgumentException(input, FullName);
                    }
                }

                return global::System.Convert.ChangeType(value, global::System.Enum.GetUnderlyingType(this.UnderlyingType));
            }
            throw new global::System.ArgumentException(input, FullName);
        }
").Replace("\r\n", "\n").Replace("\n", "\r\n");

            // Do not set the new property: this is an unchanged project's first generation.
            string defaultCode = generate();
            MethodDeclarationSyntax method = CSharpSyntaxTree.ParseText(defaultCode).GetRoot()
                .DescendantNodes().OfType<ClassDeclarationSyntax>()
                .Single(type => type.Identifier.ValueText == "XamlUserType")
                .Members.OfType<MethodDeclarationSyntax>()
                .Single(member => member.Identifier.ValueText == "CreateFromString");
            int lineStart = defaultCode.LastIndexOf('\n', method.SpanStart) + 1;
            int lineEnd = defaultCode.IndexOf('\n', method.Span.End) + 1;
            Assert.IsTrue(lineEnd > method.Span.End, "The generated method must end with a newline.");
            Assert.AreEqual(expectedMethod, defaultCode.Substring(lineStart, lineEnd - lineStart),
                "An unset opt-in must preserve main's exact method text, not just its syntax or behavior.");

            const string legacyReturn = "return global::System.Convert.ChangeType(value, global::System.Enum.GetUnderlyingType(this.UnderlyingType));";
            const string typedReturn = "return global::System.Enum.ToObject(this.UnderlyingType, global::System.Convert.ChangeType(value, global::System.Enum.GetUnderlyingType(this.UnderlyingType)));";
            context.ProjectInfo.EnableTypedEnumCreateFromString = true;
            Assert.AreEqual(defaultCode.Replace(legacyReturn, typedReturn), generate(),
                "Opting in must change only the enum return expression, without whitespace changes.");

            context.ProjectInfo.EnableTypedEnumCreateFromString = false;
            Assert.AreEqual(defaultCode, generate(),
                "Disabling the opt-in after generation must restore every character of the default output.");
        }

        [TestMethod]
        public void CodeGenerator_CSharpNullableEnumCreateFromStringReturnsEnumValue()
        {
            // A Nullable<MyEnum> user type creates its value through BoxedType.CreateFromString and BoxType<MyEnum>,
            // which casts to the enum. The result is a boxed enum with or without EnableTypedEnumCreateFromString.
            foreach (bool typedEnums in new[] { false, true })
            {
                string code = GenerateEnumTypeInfo(CommandParameterEnumXaml, "CSharpNullableEnumCreateFromString", typedEnums);
                Func<string, string, object> create = CompileGeneratedEnumCreateFromString(code);
                object value = create("Nullable", "Two");
                Assert.AreEqual("Harness.IntEnum", value?.GetType().FullName,
                    $"Nullable CreateFromString(\"Two\"), typedEnums={typedEnums}");
                Assert.AreEqual("Two", value.ToString(), $"Nullable CreateFromString(\"Two\"), typedEnums={typedEnums}");
            }
        }

        [TestMethod]
        public void CodeGenerator_CSharpEnumCreateFromStringAboveInt64MaxThrowsInBothModes()
        {
            // Pins main's behavior for a ulong enum value above long.MaxValue: the generated code converts each part
            // with Convert.ToInt64, which throws OverflowException before the result is boxed. The opt-in only changes
            // the boxing of the result, so both modes behave like main here (tracked as a separate follow-up).
            foreach (bool typedEnums in new[] { false, true })
            {
                string code = GenerateEnumTypeInfo(CommandParameterEnumXaml, "CSharpEnumCreateFromStringULongMax", typedEnums);
                Func<string, string, object> create = CompileGeneratedEnumCreateFromString(code);
                try
                {
                    object value = create("ULongEnum", "Max");
                    Assert.Fail($"CreateFromString(\"Max\") returned {value?.GetType().FullName} {value}, typedEnums={typedEnums}");
                }
                catch (System.Reflection.TargetInvocationException e)
                {
                    Assert.IsInstanceOfType(e.InnerException, typeof(OverflowException), $"typedEnums={typedEnums}");
                }
            }
        }

        [TestMethod]
        public void CodeGenerator_CSharpEnumCreateFromStringPreservesSmallTypeBoundariesAndFlags()
        {
            var enumCases = new[]
            {
                new { Name = "ByteEnum", UnderlyingType = typeof(byte), Minimum = 0L, Maximum = 255L, BelowMinimum = "-1", AboveMaximum = "300" },
                new { Name = "ShortEnum", UnderlyingType = typeof(short), Minimum = -32768L, Maximum = 32767L, BelowMinimum = "-32769", AboveMaximum = "32768" },
                new { Name = "UShortEnum", UnderlyingType = typeof(ushort), Minimum = 0L, Maximum = 65535L, BelowMinimum = "-1", AboveMaximum = "65536" },
                new { Name = "UIntEnum", UnderlyingType = typeof(uint), Minimum = 0L, Maximum = 4294967295L, BelowMinimum = "-1", AboveMaximum = "4294967296" }
            };

            foreach (bool typedEnums in new[] { false, true })
            {
                string code = GenerateEnumTypeInfo(CommandParameterEnumXaml, "CSharpEnumSmallTypeBoundariesAndFlags", typedEnums);
                Func<string, string, object> create = CompileGeneratedEnumCreateFromString(code);
                foreach (var enumCase in enumCases)
                {
                    var values = new[]
                    {
                        new { Input = enumCase.Minimum.ToString(global::System.Globalization.CultureInfo.InvariantCulture), Expected = enumCase.Minimum },
                        new { Input = enumCase.Maximum.ToString(global::System.Globalization.CultureInfo.InvariantCulture), Expected = enumCase.Maximum },
                        new { Input = " \tOne\r\n ", Expected = 1L },
                        new { Input = "One, Four", Expected = 5L },
                        new { Input = "One, 8", Expected = 9L },
                        // Main accepts empty input as zero even without a named zero member.
                        new { Input = "", Expected = 0L },
                        new { Input = " \t ", Expected = 0L }
                    };
                    foreach (var testCase in values)
                    {
                        string message = $"{enumCase.Name}, input=\"{testCase.Input}\", typedEnums={typedEnums}";
                        object value = create(enumCase.Name, testCase.Input);
                        Assert.AreEqual(typedEnums ? "Harness." + enumCase.Name : enumCase.UnderlyingType.FullName,
                            value?.GetType().FullName, message);
                        Assert.AreEqual(testCase.Expected, Convert.ToInt64(value), message);
                    }

                    // Range checking precedes enum boxing in both modes; do not silently wrap or truncate.
                    foreach (string input in new[] { enumCase.BelowMinimum, enumCase.AboveMaximum })
                    {
                        string message = $"{enumCase.Name}, input=\"{input}\", typedEnums={typedEnums}";
                        try
                        {
                            object value = create(enumCase.Name, input);
                            Assert.Fail($"CreateFromString returned {value?.GetType().FullName} {value}: {message}");
                        }
                        catch (System.Reflection.TargetInvocationException e)
                        {
                            Assert.IsInstanceOfType(e.InnerException, typeof(OverflowException), message);
                        }
                    }
                }
            }
        }

        [TestMethod]
        public void CodeGenerator_VisualBasicEnumCreateFromStringIsUnchangedByTypedEnumFlag()
        {
            // The opt-in applies to the C# generator only. The VB type info is identical with and without it, so a VB
            // project keeps main's Int32 result (tracked as a separate follow-up).
            string off = GenerateEnumTypeInfo(CommandParameterEnumXaml, "VisualBasicEnumCreateFromString", false, CodeGenLanguage.VisualBasic);
            string on = GenerateEnumTypeInfo(CommandParameterEnumXaml, "VisualBasicEnumCreateFromString", true, CodeGenLanguage.VisualBasic);
            StringAssert.Contains(off, "Return returnValue");
            Assert.AreEqual(off, on);
        }

        [TestMethod]
        public void CodeGenerator_CSharpEnumInObjectPropertyElementCreatesEnumValue()
        {
            // GH #11885 shape: an enum object element in an Object-typed property of a custom class in resources.
            // The enum is registered as an enum user type, the generated setter stores the value without conversion,
            // so the value the app gets is exactly what the generated CreateFromString returns: with
            // EnableTypedEnumCreateFromString it must be the enum, without it the underlying Int32 (shipped behavior).
            string xaml = @"
<Page
    xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
    xmlns:dll='using:LibManagedDll'>
    <Grid>
        <Grid.Resources>
            <dll:MyContentClass x:Name='MyViewModel'>
                <dll:MyContentClass.Content>
                    <dll:MyEnum>MyEnum2</dll:MyEnum>
                </dll:MyContentClass.Content>
            </dll:MyContentClass>
        </Grid.Resources>
    </Grid>
</Page>";

            string[] names = { "Right", "Left", "Vertical" };
            foreach (bool typedEnums in new[] { false, true })
            {
                string code = GenerateEnumTypeInfo(xaml, "CSharpEnumInObjectProperty", typedEnums);
                // The enum is created by the generated enum user type, and the Object property setter stores it as is.
                StringAssert.Matches(code, new Regex(@"userType\.AddEnumValue\(""MyEnum2"", (global::)?LibManagedDll\.MyEnum\.MyEnum2\);"));
                StringAssert.Matches(code, new Regex(@"var that = \((global::)?LibManagedDll\.MyContentClass\)instance;\s+that\.Content = \(((global::)?System\.Object|object)\)Value;"));

                // Check every member so a failure reports all of them.
                Func<string, string, object> create = CompileGeneratedEnumCreateFromString(code);
                Assert.AreEqual(
                    string.Join(", ", names.Select((name, index) => typedEnums
                        ? $"{name} -> Harness.ContentAlignment {name}"
                        : $"{name} -> System.Int32 {index}")),
                    string.Join(", ", names.Select(name =>
                    {
                        object value = create("ContentAlignment", name);
                        return $"{name} -> {value?.GetType().FullName} {value}";
                    })),
                    $"CreateFromString for ContentAlignment, typedEnums={typedEnums}");
            }
        }

        private string GenerateEnumTypeInfo(string xaml, string projectName, bool typedEnums, CodeGenLanguage language = CodeGenLanguage.CSharp)
        {
            DirectUISchemaContext schema = _testHelper.LoadSchema(SchemaMode.LoadUserDll);
            TypeInfoCollector collector = _testHelper.CollectTypes(xaml, schema);
            CodeGeneratorProjectContext context = new CodeGeneratorProjectContext(
                new Version(KnownVersions.Latest),
                projectName);
            context.ProjectInfo.EnableTypedEnumCreateFromString = typedEnums;

            List<FileNameAndContentPair> pairs = _testHelper.GenerateTypeInfo(
                false,
                collector.SchemaInfo,
                context.ProjectInfo,
                new ClassName("MyNamespace.App"),
                language);

            return string.Join(Environment.NewLine, pairs.Select(pair => pair.Contents));
        }

        // Compiles the generated XamlUserType.CreateFromString and BoxType<T> into a stand-in class and returns a function
        // that calls CreateFromString for one of the stand-in enums (Harness.<enumName>), or for Nullable<IntEnum> when
        // enumName is "Nullable".
        private static Func<string, string, object> CompileGeneratedEnumCreateFromString(string code)
        {
            MethodDeclarationSyntax[] methods = CSharpSyntaxTree.ParseText(code).GetRoot()
                .DescendantNodes()
                .OfType<ClassDeclarationSyntax>()
                .Single(type => type.Identifier.ValueText == "XamlUserType")
                .Members
                .OfType<MethodDeclarationSyntax>()
                .Where(method => method.Identifier.ValueText == "CreateFromString" || method.Identifier.ValueText == "BoxType")
                .ToArray();
            Assert.AreEqual(2, methods.Length, "XamlUserType.CreateFromString and BoxType<T>");

            // Run the generated method bodies in a stand-in for XamlUserType that has the members they read.
            string harness = @"
namespace Harness
{
    public enum IntEnum { Zero, One, Two, Four = 4 }
    public enum SByteEnum : sbyte { NegativeOne = -1, One = 1 }
    public enum LongEnum : long { Big = 0x100000000 }
    public enum ULongEnum : ulong { Three = 3, Max = 0xFFFFFFFFFFFFFFFF }
    [global::System.Flags]
    public enum ByteEnum : byte { One = 1, Four = 4 }
    [global::System.Flags]
    public enum ShortEnum : short { One = 1, Four = 4 }
    [global::System.Flags]
    public enum UShortEnum : ushort { One = 1, Four = 4 }
    [global::System.Flags]
    public enum UIntEnum : uint { One = 1, Four = 4 }
    public enum ContentAlignment { Right, Left, Vertical }
    public delegate object CreateFromStringMethod(string input);
    public delegate object BoxInstanceMethod(object instance);

    public class UserType
    {
        public UserType(global::System.Type type) { UnderlyingType = type; FullName = type.FullName; }
        public global::System.Type UnderlyingType { get; }
        public string FullName { get; }
        public UserType BoxedType { get; set; }
        public CreateFromStringMethod CreateFromStringMethod { get { return null; } }
        public BoxInstanceMethod BoxInstance { get; set; }
        global::System.Collections.Generic.Dictionary<string, object> _enumValues;
        public void AddEnumValue(string name, object value)
        {
            if (_enumValues == null) { _enumValues = new global::System.Collections.Generic.Dictionary<string, object>(); }
            _enumValues.Add(name, value);
        }

        public static UserType For(global::System.Type type)
        {
            if (type == null)
            {
                UserType nullable = new UserType(typeof(global::System.Nullable<IntEnum>));
                nullable.BoxedType = For(typeof(IntEnum));
                nullable.BoxInstance = nullable.BoxType<IntEnum>;
                return nullable;
            }

            UserType userType = new UserType(type);
            foreach (object value in global::System.Enum.GetValues(type))
            {
                userType.AddEnumValue(value.ToString(), value);
            }
            return userType;
        }

" + string.Join(Environment.NewLine, methods.Select(method => NormalizeSyntax(
                method.WithModifiers(SyntaxFactory.TokenList(SyntaxFactory.Token(SyntaxKind.PublicKeyword)))))) + @"
    }
}";

            CSharpCompilation compilation = CSharpCompilation.Create(
                "EnumCreateFromStringHarness",
                new[] { CSharpSyntaxTree.ParseText(harness) },
                new[] { MetadataReference.CreateFromFile(typeof(object).Assembly.Location) },
                new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary));
            System.Reflection.Assembly assembly;
            using (var stream = new System.IO.MemoryStream())
            {
                Microsoft.CodeAnalysis.Emit.EmitResult result = compilation.Emit(stream);
                Assert.IsTrue(result.Success, string.Join(Environment.NewLine, result.Diagnostics) + Environment.NewLine + harness);
                assembly = System.Reflection.Assembly.Load(stream.ToArray());
            }

            Type userTypeType = assembly.GetType("Harness.UserType");
            return (enumName, input) =>
            {
                Type enumType = enumName == "Nullable" ? null : assembly.GetType("Harness." + enumName);
                object userType = userTypeType.GetMethod("For").Invoke(null, new object[] { enumType });
                return userTypeType.GetMethod("CreateFromString").Invoke(userType, new object[] { input });
            };
        }

        private static List<string> ExtractXamlMetadataProviderPublicSurface(string source)
        {
            SyntaxTree tree = CSharpSyntaxTree.ParseText(source);
            Diagnostic[] parseErrors = tree.GetDiagnostics()
                .Where(diagnostic => diagnostic.Severity == DiagnosticSeverity.Error)
                .ToArray();
            Assert.AreEqual(
                0,
                parseErrors.Length,
                "Generated C# did not parse:" + Environment.NewLine +
                    string.Join(Environment.NewLine, parseErrors.Select(error => error.ToString())));

            List<ClassDeclarationSyntax> providers = tree.GetRoot()
                .DescendantNodes()
                .OfType<ClassDeclarationSyntax>()
                .Where(type => type.Identifier.ValueText == "XamlMetaDataProvider")
                .ToList();
            Assert.IsTrue(
                providers.Count <= 1,
                "Generated C# contains more than one XamlMetaDataProvider declaration.");
            if (providers.Count == 0)
            {
                return null;
            }

            ClassDeclarationSyntax provider = providers[0];
            NamespaceDeclarationSyntax containingNamespace = provider.Ancestors()
                .OfType<NamespaceDeclarationSyntax>()
                .FirstOrDefault();
            Assert.IsNotNull(containingNamespace, "XamlMetaDataProvider is not inside a namespace.");

            var surface = new List<string>
            {
                "namespace " + NormalizeSyntax(containingNamespace.Name),
                "type " + NormalizeSyntax(
                    provider.WithMembers(default(SyntaxList<MemberDeclarationSyntax>))),
            };

            bool hasExplicitInstanceConstructor = provider.Members
                .OfType<ConstructorDeclarationSyntax>()
                .Any(constructor => !constructor.Modifiers.Any(
                    modifier => modifier.IsKind(SyntaxKind.StaticKeyword)));
            if (!hasExplicitInstanceConstructor)
            {
                surface.Add("member public " + provider.Identifier.Text + "()");
            }

            foreach (MemberDeclarationSyntax member in provider.Members.Where(IsPublicMember))
            {
                surface.Add("member " + GetPublicMemberDeclaration(member));
            }

            surface.Sort(StringComparer.Ordinal);
            return surface;
        }

        private static bool IsPublicMember(MemberDeclarationSyntax member)
        {
            return member.ChildTokens().Any(token => token.IsKind(SyntaxKind.PublicKeyword));
        }

        private static string GetPublicMemberDeclaration(MemberDeclarationSyntax member)
        {
            MethodDeclarationSyntax method = member as MethodDeclarationSyntax;
            if (method != null)
            {
                return NormalizeSyntax(method
                    .WithBody(null)
                    .WithExpressionBody(null)
                    .WithSemicolonToken(SyntaxFactory.Token(SyntaxKind.SemicolonToken)));
            }

            ConstructorDeclarationSyntax constructor = member as ConstructorDeclarationSyntax;
            if (constructor != null)
            {
                return NormalizeSyntax(constructor
                    .WithBody(null)
                    .WithExpressionBody(null)
                    .WithSemicolonToken(SyntaxFactory.Token(SyntaxKind.SemicolonToken)));
            }

            Assert.Fail(
                "Unsupported public XamlMetaDataProvider member. Update the API extractor for: " +
                    member.Kind());
            return null;
        }

        private static string NormalizeSyntax(SyntaxNode node)
        {
            return node.WithoutTrivia().NormalizeWhitespace().ToFullString();
        }

        private static int CountOccurrences(string text, string value)
        {
            int count = 0;
            int index = 0;
            while ((index = text.IndexOf(value, index, StringComparison.Ordinal)) >= 0)
            {
                count++;
                index += value.Length;
            }
            return count;
        }
    }
}
