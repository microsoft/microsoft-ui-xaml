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

        // https://github.com/microsoft/microsoft-ui-xaml/issues/10099
        // The generated App partial keeps 'public' unless App.xaml.cs explicitly declares App 'internal'.
        [TestMethod]
        public void CodeGenerator_CSharpAppMetadataProviderKeepsPublicUnlessAppIsExplicitlyInternal()
        {
            var cases = new[]
            {
                new { UserModifier = "", Expected = Accessibility.Public },
                new { UserModifier = "internal", Expected = Accessibility.Internal },
                new { UserModifier = "public", Expected = Accessibility.Public },
                new { UserModifier = "internal sealed", Expected = Accessibility.Internal },
            };

            foreach (var testCase in cases)
            {
                string userSource = "namespace MyNamespace { " + testCase.UserModifier + " partial class App { } }";
                bool nonPublic = AppDeclaresNonPublicAccessibilityIfSupported(userSource, "App", false);
                string code = GenerateAppTypeInfo(CodeGenLanguage.CSharp, "AppAccessibilityCSharp", nonPublic);

                SyntaxTree generatedTree = CSharpSyntaxTree.ParseText(code);
                ClassDeclarationSyntax generatedApp = generatedTree.GetRoot()
                    .DescendantNodes()
                    .OfType<ClassDeclarationSyntax>()
                    .Single(type => type.Identifier.ValueText == "App");
                ClassDeclarationSyntax provider = generatedTree.GetRoot()
                    .DescendantNodes()
                    .OfType<ClassDeclarationSyntax>()
                    .Single(type => type.Identifier.ValueText == "XamlMetaDataProvider");
                Assert.IsTrue(provider.Modifiers.Any(SyntaxKind.PublicKeyword), provider.Modifiers.ToString());

                ClassDeclarationSyntax generatedShape = generatedApp
                    .WithAttributeLists(default(SyntaxList<AttributeListSyntax>))
                    .WithBaseList(null)
                    .WithMembers(default(SyntaxList<MemberDeclarationSyntax>));
                string appAssemblySource = "namespace MyNamespace { " + generatedShape.NormalizeWhitespace().ToFullString() + " }" +
                    Environment.NewLine + userSource;
                MetadataReference[] references = { MetadataReference.CreateFromFile(typeof(object).Assembly.Location) };
                CSharpCompilation appAssembly = CSharpCompilation.Create(
                    "AppAssembly",
                    new[] { CSharpSyntaxTree.ParseText(appAssemblySource) },
                    references,
                    new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary));
                Diagnostic[] errors = appAssembly.GetDiagnostics()
                    .Where(diagnostic => diagnostic.Severity == DiagnosticSeverity.Error)
                    .ToArray();
                Assert.AreEqual(0, errors.Length,
                    "Generated App partial conflicts with '" + testCase.UserModifier + " partial class App': " +
                    string.Join(Environment.NewLine, errors.Select(error => error.ToString())));
                Assert.AreEqual(testCase.Expected, appAssembly.GetTypeByMetadataName("MyNamespace.App").DeclaredAccessibility,
                    "User modifier '" + testCase.UserModifier + "'");

                // Another assembly that uses App keeps compiling unless the app itself made App internal.
                CSharpCompilation consumer = CSharpCompilation.Create(
                    "AppConsumer",
                    new[] { CSharpSyntaxTree.ParseText("class Consumer { System.Type _app = typeof(MyNamespace.App); }") },
                    references.Concat(new[] { appAssembly.ToMetadataReference() }),
                    new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary));
                string[] consumerErrors = consumer.GetDiagnostics()
                    .Where(diagnostic => diagnostic.Severity == DiagnosticSeverity.Error)
                    .Select(diagnostic => diagnostic.Id)
                    .ToArray();
                CollectionAssert.AreEqual(
                    testCase.Expected == Accessibility.Public ? new string[0] : new[] { "CS0122" },
                    consumerErrors,
                    "Cross-assembly reference with user modifier '" + testCase.UserModifier + "'");
            }
        }

        // https://github.com/microsoft/microsoft-ui-xaml/issues/10099
        // The compiler can't see which #if branch is active, so a mixed declaration keeps main's 'public'.
        [TestMethod]
        public void CodeGenerator_CSharpAppMetadataProviderIgnoresInactiveInternalAppDeclaration()
        {
            string userSource = @"
namespace MyNamespace
{
#if DEBUG
    internal partial class App { }
#else
    partial class App { }
#endif
}";
            // Release compilation has no DEBUG symbol: its App declaration has no accessibility modifier.
            bool nonPublic = AppDeclaresNonPublicAccessibilityIfSupported(userSource, "App", false);
            string code = GenerateAppTypeInfo(CodeGenLanguage.CSharp, "AppAccessibilityInactiveDeclaration", nonPublic);
            ClassDeclarationSyntax generatedApp = CSharpSyntaxTree.ParseText(code).GetRoot()
                .DescendantNodes()
                .OfType<ClassDeclarationSyntax>()
                .Single(type => type.Identifier.ValueText == "App");
            ClassDeclarationSyntax generatedShape = generatedApp
                .WithAttributeLists(default(SyntaxList<AttributeListSyntax>))
                .WithBaseList(null)
                .WithMembers(default(SyntaxList<MemberDeclarationSyntax>));
            string appAssemblySource = "namespace MyNamespace { " + generatedShape.NormalizeWhitespace().ToFullString() + " }" +
                Environment.NewLine + userSource;
            CSharpCompilation appAssembly = CSharpCompilation.Create(
                "AppAssembly",
                new[] { CSharpSyntaxTree.ParseText(appAssemblySource) },
                new[] { MetadataReference.CreateFromFile(typeof(object).Assembly.Location) },
                new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary));
            Diagnostic[] errors = appAssembly.GetDiagnostics()
                .Where(diagnostic => diagnostic.Severity == DiagnosticSeverity.Error)
                .ToArray();

            Assert.AreEqual(0, errors.Length, string.Join(Environment.NewLine, errors.Select(error => error.ToString())));
            Assert.AreEqual(Accessibility.Public, appAssembly.GetTypeByMetadataName("MyNamespace.App").DeclaredAccessibility,
                "An inactive internal App declaration must not change the public accessibility of a modifier-less Release App.");
        }

        // https://github.com/microsoft/microsoft-ui-xaml/issues/10099
        [TestMethod]
        public void CodeGenerator_VisualBasicAppMetadataProviderKeepsPublicUnlessAppIsExplicitlyFriend()
        {
            var cases = new[]
            {
                new { UserDeclaration = "Partial Class App", ExpectedLine = "Partial Public Class App" },
                new { UserDeclaration = "Friend Class App", ExpectedLine = "Partial Class App" },
                new { UserDeclaration = "Public Class App", ExpectedLine = "Partial Public Class App" },
                new { UserDeclaration = "Partial Friend NotInheritable Class App", ExpectedLine = "Partial Class App" },
            };

            foreach (var testCase in cases)
            {
                string userSource = "Namespace MyNamespace" + Environment.NewLine + "    " + testCase.UserDeclaration +
                    Environment.NewLine + "    End Class" + Environment.NewLine + "End Namespace";
                bool nonPublic = AppDeclaresNonPublicAccessibilityIfSupported(userSource, "App", true);
                string code = GenerateAppTypeInfo(CodeGenLanguage.VisualBasic, "AppAccessibilityVisualBasic", nonPublic);

                Match app = Regex.Match(code, @"^[ \t]*(Partial\b.*\bClass App)[ \t]*\r?$", RegexOptions.Multiline);
                Assert.IsTrue(app.Success, code);
                Assert.AreEqual(testCase.ExpectedLine, app.Groups[1].Value, "User declaration '" + testCase.UserDeclaration + "'");
                Assert.IsTrue(Regex.IsMatch(code, @"^\s*Public NotInheritable Class XamlMetaDataProvider\b", RegexOptions.Multiline), code);
            }
        }

        // https://github.com/microsoft/microsoft-ui-xaml/issues/10099
        [TestMethod]
        public void CodeGenerator_AppCodeBehindAccessibilityReadsOnlyTheAppDeclaration()
        {
            // C#: only an explicit 'internal' on the App declaration counts; comments, strings and other classes don't.
            Assert.IsTrue(AppDeclaresNonPublicAccessibility("namespace N { [Attr] internal sealed partial class App : Application { } }", "App", false));
            Assert.IsTrue(AppDeclaresNonPublicAccessibility("namespace N;\r\n\r\ninternal partial class App\r\n{\r\n}", "App", false));
            Assert.IsFalse(AppDeclaresNonPublicAccessibility("namespace N { public partial class App : Application { } }", "App", false));
            Assert.IsFalse(AppDeclaresNonPublicAccessibility("namespace N { partial class App : Application { } }", "App", false));
            Assert.IsFalse(AppDeclaresNonPublicAccessibility("// internal partial class App\r\n/* internal partial class App */\r\nnamespace N { partial class App { } }", "App", false));
            Assert.IsFalse(AppDeclaresNonPublicAccessibility("namespace N { partial class App { string s = \"internal partial class App\"; string v = @\"x\"\" internal partial class App\"; string r = \"\"\" internal partial class App \"\"\"; char c = '\"'; } }", "App", false));
            Assert.IsFalse(AppDeclaresNonPublicAccessibility("namespace N { internal class AppHelper { } internal partial class MyApp { } partial class App { } }", "App", false));
            Assert.IsFalse(AppDeclaresNonPublicAccessibility("namespace N { internal partial class App { } public partial class App { } }", "App", false));
            Assert.IsFalse(AppDeclaresNonPublicAccessibility("namespace N { internal partial class App { } partial class App { } }", "App", false));
            Assert.IsTrue(AppDeclaresNonPublicAccessibility("namespace N {\r\n#if DEBUG\r\n internal partial class App { }\r\n#else\r\n internal sealed partial class App { }\r\n#endif\r\n}", "App", false));
            // Preprocessor directive text isn't a modifier.
            Assert.IsFalse(AppDeclaresNonPublicAccessibility("namespace N {\r\n#region internal\r\npartial class App { }\r\n#endregion\r\n}", "App", false));
            Assert.IsFalse(AppDeclaresNonPublicAccessibility("#Region Friend\r\nPartial Class App\r\nEnd Class\r\n#End Region", "App", true));
            Assert.IsFalse(AppDeclaresNonPublicAccessibility("namespace N {\r\n#if DEBUG\r\ninternal\r\n#endif\r\npartial class App { }\r\n}", "App", false));
            // Unrecognized spellings or literal forms keep the default.
            Assert.IsFalse(AppDeclaresNonPublicAccessibility("namespace N {\r\n#if DEBUG\r\ninternal partial class App { }\r\n#else\r\npartial class \\u0041pp { }\r\n#endif\r\n}", "App", false));
            Assert.IsFalse(AppDeclaresNonPublicAccessibility("namespace N { [Desc($\"{\"internal partial class App /*\"}\")] partial class App { } }", "App", false));

            // VB: keywords are case-insensitive; comments and strings don't count.
            Assert.IsTrue(AppDeclaresNonPublicAccessibility("Namespace N\r\n    friend partial class App\r\n    End Class\r\nEnd Namespace", "App", true));
            Assert.IsFalse(AppDeclaresNonPublicAccessibility("' Friend Class App\r\nREM Friend Class App\r\nPartial Class App\r\n    Dim s = \"Friend Class App\"\r\nEnd Class", "App", true));

            // The incremental build compares the App partial of the previous pass 2 output with the code-behind.
            foreach (bool nonPublic in new[] { false, true })
            {
                foreach (CodeGenLanguage language in new[] { CodeGenLanguage.CSharp, CodeGenLanguage.VisualBasic })
                {
                    string code = GenerateAppTypeInfo(language, "AppAccessibilityRoundTrip", nonPublic);
                    object[] args = { code, language == CodeGenLanguage.VisualBasic, null, null };
                    Assert.IsTrue((bool)AppCodeBehindAccessibilityMethod("TryReadGeneratedAppDeclaration").Invoke(null, args), code);
                    Assert.AreEqual("App", args[2]);
                    Assert.AreEqual(!nonPublic, args[3], language + " nonPublic=" + nonPublic);
                }
            }
        }

        private static System.Reflection.MethodInfo AppCodeBehindAccessibilityMethod(string name)
        {
            return new ProxyHelper("Microsoft.UI.Xaml.Markup.Compiler.CodeGen.AppCodeBehindAccessibility")
                .GetMethod(name, System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.Static);
        }

        private static bool AppDeclaresNonPublicAccessibility(string source, string appShortName, bool isVisualBasic)
        {
            return (bool)AppCodeBehindAccessibilityMethod("DeclaresNonPublicApp").Invoke(null, new object[] { source, appShortName, isVisualBasic });
        }

        // Lets the generator tests run against a compiler without the code-behind reader, where they must fail at the
        // generated-code assertions (the fix-revert proof) rather than at reflection.
        private static bool AppDeclaresNonPublicAccessibilityIfSupported(string source, string appShortName, bool isVisualBasic)
        {
            try
            {
                return AppDeclaresNonPublicAccessibility(source, appShortName, isVisualBasic);
            }
            catch (TypeLoadException)
            {
                return false;
            }
        }

        private string GenerateAppTypeInfo(CodeGenLanguage language, string projectName, bool appDeclaresNonPublicAccessibility)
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
                projectName);

            List<FileNameAndContentPair> pairs = _testHelper.GenerateTypeInfo(
                false,
                collector.SchemaInfo,
                context.ProjectInfo,
                new ClassName("MyNamespace.App"),
                language,
                appDeclaresNonPublicAccessibility);

            Assert.AreEqual(1, pairs.Count);
            return pairs[0].Contents;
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
