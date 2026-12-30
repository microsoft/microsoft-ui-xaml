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

        private string GenerateVisualStatePage(string visualStateContent, CodeGenLanguage language, string siblings = "", bool xBindDiagnostics = false)
        {
            // Everything under VisualStateManager.VisualStateGroups is created on demand by the
            // visual state manager, or never if the groups are not on a control's root element.
            string xaml = @"
<Page xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
    xmlns:dll='using:LibManagedDll'
    x:Class='LibManagedDll.BindPathParserClass'>
    <Grid>
        <Grid>
            <VisualStateManager.VisualStateGroups>
                <VisualStateGroup>
                    <VisualState>" + visualStateContent + @"</VisualState>
                </VisualStateGroup>
            </VisualStateManager.VisualStateGroups>
            <TextBlock x:Name='label'/>" + siblings + @"
        </Grid>
    </Grid>
</Page>";
            DirectUISchemaContext schema = _testHelper.LoadSchema(SchemaMode.ManagedRuntime | SchemaMode.LoadUserDll);
            var context = new CodeGeneratorProjectContext(new Version(KnownVersions.Latest), "VisualStateBindings");
            if (xBindDiagnostics)
            {
                // What EnableXBindDiagnostics (on by default in Debug builds) sets.
                object projectInfo = context.ProjectInfo.Instance;
                projectInfo.GetType().GetProperty("ShouldGenerateDisableXBind").SetValue(projectInfo, true);
            }
            List<FileNameAndContentPair> pairs = _testHelper.GenerateCodeBehind(
                context, new List<string> { xaml }, schema, language);
            return string.Join(Environment.NewLine, pairs.Select(pair => pair.Contents));
        }

        // The generated C# method with a matching name, with its whole body in the "body" group.
        private static Match MethodBody(string code, string namePattern)
        {
            MethodDeclarationSyntax method = CSharpSyntaxTree.ParseText(code).GetRoot().DescendantNodes()
                .OfType<MethodDeclarationSyntax>().FirstOrDefault(m => Regex.IsMatch(m.Identifier.ValueText, namePattern));
            return Regex.Match(method?.Body?.ToString() ?? "", @"^(?<body>[\s\S]+)$");
        }

        private const string StateTriggerBinding =
            "<VisualState.StateTriggers><StateTrigger IsActive='{x:Bind BoolProperty}'/></VisualState.StateTriggers>";

        [TestMethod]
        public void CodeGenerator_StateTriggerBinding_WaitsForTrigger_CSharp()
        {
            string code = GenerateVisualStatePage(StateTriggerBinding, CodeGenLanguage.CSharp);

            // The value is kept and applied whenever the visual state manager creates the trigger,
            // which it does again each time the control re-enters the tree.
            Assert.IsTrue(Regex.IsMatch(code,
                @"this\.(?<obj>obj\d+)IsActiveDeferredValue = obj;\s*this\.\k<obj>IsActiveDeferredValueSet = true;\s*" +
                @"if \(this\.\k<obj> != null\)\s*\{\s*XamlBindingSetters\.Set_Microsoft_UI_Xaml_StateTrigger_IsActive\(this\.\k<obj>, this\.\k<obj>IsActiveDeferredValue\);\s*\}\s*\}"),
                "The state trigger binding is not deferred until the trigger exists:" + Environment.NewLine + code);
            // Only the trigger's Connect case may apply the kept value without a fresh update, so look for
            // the setter inside that case rather than anywhere (Update_ sets from the kept value too).
            Assert.IsTrue(Regex.IsMatch(code,
                @"case (?<id>\d+): //[^\r\n]*\s*\{?\s*this\.obj\k<id> = [^;]*target[^;]*;" +
                @"(?:(?!\bbreak;)[\s\S])*?" +
                @"XamlBindingSetters\.Set_Microsoft_UI_Xaml_StateTrigger_IsActive\(this\.obj\k<id>, this\.obj\k<id>IsActiveDeferredValue\);"),
                "The kept value is not applied when the trigger connects:" + Environment.NewLine + code);
        }

        [TestMethod]
        public void CodeGenerator_StateTriggerBinding_WaitsForTrigger_CppWinRT()
        {
            string code = GenerateVisualStatePage(StateTriggerBinding, CodeGenLanguage.CppWinRT);

            Assert.IsTrue(Regex.IsMatch(code,
                @"(?<obj>obj\d+)IsActiveDeferredValue = obj;\s*\k<obj>IsActiveDeferredValueSet = true;\s*" +
                @"if \(\k<obj>\)\s*\{\s*Set_Microsoft_UI_Xaml_StateTrigger_IsActive\(\k<obj>, \k<obj>IsActiveDeferredValue\);\s*\}\s*\}"),
                "The state trigger binding is not deferred until the trigger exists:" + Environment.NewLine + code);
        }

        [TestMethod]
        public void CodeGenerator_VisualStateStoryboardBinding_WaitsForAnimation_CSharp()
        {
            string code = GenerateVisualStatePage(
                "<VisualState.Storyboard><Storyboard><DoubleAnimation Storyboard.TargetName='label' " +
                "Storyboard.TargetProperty='Opacity' To='{x:Bind Double3dot0}'/></Storyboard></VisualState.Storyboard>",
                CodeGenLanguage.CSharp);

            // A state's storyboard is only created when the state is first applied.
            Assert.IsTrue(Regex.IsMatch(code,
                @"if \(this\.(?<obj>obj\d+) != null\)\s*\{\s*XamlBindingSetters\.Set_Microsoft_UI_Xaml_Media_Animation_DoubleAnimation_To\(this\.\k<obj>, [^;]*\);\s*\}"),
                "The storyboard binding is not deferred until the animation exists:" + Environment.NewLine + code);
        }

        [TestMethod]
        public void CodeGenerator_ControlTemplateInVisualStateSetter_OnlyUsesDeclaredFields_CSharp()
        {
            // Template content is created when the template is applied, not by the visual state manager.
            string code = GenerateVisualStatePage(
                "<VisualState.Setters><Setter Target='label.Tag'><Setter.Value>" +
                "<ControlTemplate TargetType='dll:LoadableTemplateControl'><TextBlock Text='{x:Bind Greeting}'/></ControlTemplate>" +
                "</Setter.Value></Setter></VisualState.Setters>",
                CodeGenLanguage.CSharp);

            foreach (Match use in Regex.Matches(code, @"this\.(?<obj>obj\d+) = null;"))
            {
                string field = use.Groups["obj"].Value;
                Assert.IsTrue(Regex.IsMatch(code, @"private [^;\r\n]+ " + field + ";"),
                    "Generated code clears " + field + ", which is not declared:" + Environment.NewLine + code);
            }
        }

        [TestMethod]
        public void CodeGenerator_VisualStateBindings_SameNamedAttachedAndInstancePropertiesHaveDistinctKeptFields_CSharp()
        {
            string code = GenerateVisualStatePage(
                "<VisualState.Setters><Setter Target='label.Tag'><Setter.Value>" +
                "<ToolTip Placement='{x:Bind StringProperty, Converter={StaticResource conv}}' ToolTipService.Placement='{x:Bind StringProperty, Converter={StaticResource conv}}'/>" +
                "</Setter.Value></Setter></VisualState.Setters>",
                CodeGenLanguage.CSharp);

            Assert.IsTrue(code.Contains("Set_Microsoft_UI_Xaml_Controls_ToolTip_Placement("),
                "The instance Placement binding was not generated:" + Environment.NewLine + code);
            Assert.IsTrue(code.Contains("Set_Microsoft_UI_Xaml_Controls_ToolTipService_Placement("),
                "The attached Placement binding was not generated:" + Environment.NewLine + code);

            // The two properties share an element and a short name, but have different declaring types.
            foreach (ClassDeclarationSyntax type in CSharpSyntaxTree.ParseText(code).GetRoot()
                .DescendantNodes().OfType<ClassDeclarationSyntax>())
            {
                string[] fields = type.Members.OfType<FieldDeclarationSyntax>()
                    .SelectMany(field => field.Declaration.Variables)
                    .Select(variable => variable.Identifier.ValueText)
                    .Where(name => name.Contains("PlacementDeferredValue") && !name.EndsWith("Set", StringComparison.Ordinal))
                    .ToArray();
                Assert.AreEqual(fields.Length, fields.Distinct(StringComparer.Ordinal).Count(),
                    "The instance and attached Placement bindings declare the same kept field in " +
                    type.Identifier.ValueText + ", making the generated class uncompilable:" +
                    Environment.NewLine + code);
            }
        }

        // Review case: widgets:StateHints.Mode and themes:StateHints.Mode share the short type and property
        // name, so the kept field and its flag must come from something unique to each binding.
        private void AssertSameNamedAttachedOwnersHaveDistinctKeptFields(CodeGenLanguage language)
        {
            string code = GenerateVisualStatePage(
                "<VisualState.Setters><Setter Target='label.Tag'><Setter.Value>" +
                "<Border xmlns:widgets='using:LibManagedDll.Widgets' xmlns:themes='using:LibManagedDll.Themes' " +
                "widgets:StateHints.Mode='{x:Bind StringProperty}' themes:StateHints.Mode='{x:Bind StringProperty}'/>" +
                "</Setter.Value></Setter></VisualState.Setters>",
                language);

            string[] kept = Regex.Matches(code, @"\bobj\d+\w*ModeDeferredValue\w*")
                .Cast<Match>().Select(m => m.Value).Where(name => !name.EndsWith("Set", StringComparison.Ordinal))
                .Distinct().ToArray();
            string[] flags = Regex.Matches(code, @"\bobj\d+\w*ModeDeferredValue\w*Set\b")
                .Cast<Match>().Select(m => m.Value).Distinct().ToArray();
            Assert.AreEqual(2, kept.Length,
                language + " does not keep the two attached Mode values in two fields (" + string.Join(", ", kept) + "):" +
                Environment.NewLine + code);
            Assert.AreEqual(2, flags.Length,
                language + " does not use two has-value flags (" + string.Join(", ", flags) + "):" + Environment.NewLine + code);
            foreach (string name in kept.Concat(flags))
            {
                // One declaration per field; a second one would not compile.
                Assert.AreEqual(1, Regex.Matches(code,
                    @"(?m)^[ \t]*(private[ \t]+[^\r\n;]+[ \t]|Private[ \t]+|bool[ \t]+|[\w:<>^]+[ \t]+)" + name + @"([ \t]+As[ \t]|[ \t]*[;{=])").Count,
                    language + " declares " + name + " more than once:" + Environment.NewLine + code);
            }

            if (language == CodeGenLanguage.CSharp)
            {
                foreach (ClassDeclarationSyntax type in CSharpSyntaxTree.ParseText(code).GetRoot()
                    .DescendantNodes().OfType<ClassDeclarationSyntax>())
                {
                    string[] fields = type.Members.OfType<FieldDeclarationSyntax>()
                        .SelectMany(field => field.Declaration.Variables).Select(variable => variable.Identifier.ValueText).ToArray();
                    Assert.AreEqual(fields.Length, fields.Distinct(StringComparer.Ordinal).Count(),
                        "Duplicate fields in " + type.Identifier.ValueText + ":" + Environment.NewLine + code);
                }
            }
        }

        [TestMethod]
        public void CodeGenerator_VisualStateBindings_SameNamedAttachedOwnersHaveDistinctKeptFields_CSharp()
        {
            AssertSameNamedAttachedOwnersHaveDistinctKeptFields(CodeGenLanguage.CSharp);
        }

        [TestMethod]
        public void CodeGenerator_VisualStateBindings_SameNamedAttachedOwnersHaveDistinctKeptFields_VisualBasic()
        {
            AssertSameNamedAttachedOwnersHaveDistinctKeptFields(CodeGenLanguage.VisualBasic);
        }

        [TestMethod]
        public void CodeGenerator_VisualStateBindings_SameNamedAttachedOwnersHaveDistinctKeptFields_CppCX()
        {
            AssertSameNamedAttachedOwnersHaveDistinctKeptFields(CodeGenLanguage.Cpp);
        }

        [TestMethod]
        public void CodeGenerator_VisualStateBindings_SameNamedAttachedOwnersHaveDistinctKeptFields_CppWinRT()
        {
            AssertSameNamedAttachedOwnersHaveDistinctKeptFields(CodeGenLanguage.CppWinRT);
        }

        // Review case: v3:IsActive and notv3:IsActive on one trigger are two bindings of the same property under
        // different conditional XAML namespaces, so each needs its own kept field and has-value flag.
        private void AssertConditionalBindingsHaveDistinctKeptFields(CodeGenLanguage language)
        {
            string code = GenerateVisualStatePage(
                "<VisualState.StateTriggers><StateTrigger " +
                "xmlns:v3='http://schemas.microsoft.com/winfx/2006/xaml/presentation?IsApiContractPresent(Windows.Foundation.UniversalApiContract,3)' " +
                "xmlns:notv3='http://schemas.microsoft.com/winfx/2006/xaml/presentation?IsApiContractNotPresent(Windows.Foundation.UniversalApiContract,3)' " +
                "v3:IsActive='{x:Bind BoolProperty}' notv3:IsActive='{x:Bind BoolProperty}'/></VisualState.StateTriggers>",
                language);

            string[] kept = Regex.Matches(code, @"\bobj\d+IsActiveDeferredValue\w*")
                .Cast<Match>().Select(m => m.Value).Where(name => !name.EndsWith("Set", StringComparison.Ordinal))
                .Distinct().ToArray();
            string[] flags = Regex.Matches(code, @"\bobj\d+IsActiveDeferredValue\w*Set\b")
                .Cast<Match>().Select(m => m.Value).Distinct().ToArray();
            Assert.AreEqual(2, kept.Length,
                language + " does not keep the two conditional IsActive values in two fields (" + string.Join(", ", kept) + "):" +
                Environment.NewLine + code);
            Assert.AreEqual(2, flags.Length,
                language + " does not use two has-value flags (" + string.Join(", ", flags) + "):" + Environment.NewLine + code);
            foreach (string name in kept.Concat(flags))
            {
                // One declaration per field; a second one would not compile.
                Assert.AreEqual(1, Regex.Matches(code,
                    @"(?m)^[ \t]*(private[ \t]+[^\r\n;]+[ \t]|Private[ \t]+|bool[ \t]+|[\w:<>^]+[ \t]+)" + name + @"([ \t]+As[ \t]|[ \t]*[;{=])").Count,
                    language + " declares " + name + " more than once:" + Environment.NewLine + code);
            }
            foreach (string name in kept)
            {
                Assert.IsTrue(Regex.IsMatch(code, @"Set_\w*StateTrigger_IsActive\([^\r\n;]*\b" + name + @"\b"),
                    language + " never sets the trigger from " + name + ":" + Environment.NewLine + code);
            }

            if (language == CodeGenLanguage.CSharp)
            {
                foreach (ClassDeclarationSyntax type in CSharpSyntaxTree.ParseText(code).GetRoot()
                    .DescendantNodes().OfType<ClassDeclarationSyntax>())
                {
                    string[] fields = type.Members.OfType<FieldDeclarationSyntax>()
                        .SelectMany(field => field.Declaration.Variables).Select(variable => variable.Identifier.ValueText).ToArray();
                    Assert.AreEqual(fields.Length, fields.Distinct(StringComparer.Ordinal).Count(),
                        "Duplicate fields in " + type.Identifier.ValueText + ":" + Environment.NewLine + code);
                }
            }
        }

        [TestMethod]
        public void CodeGenerator_VisualStateBindings_ConditionalBindingsOfOnePropertyHaveDistinctKeptFields_CSharp()
        {
            AssertConditionalBindingsHaveDistinctKeptFields(CodeGenLanguage.CSharp);
        }

        [TestMethod]
        public void CodeGenerator_VisualStateBindings_ConditionalBindingsOfOnePropertyHaveDistinctKeptFields_VisualBasic()
        {
            AssertConditionalBindingsHaveDistinctKeptFields(CodeGenLanguage.VisualBasic);
        }

        [TestMethod]
        public void CodeGenerator_VisualStateBindings_ConditionalBindingsOfOnePropertyHaveDistinctKeptFields_CppCX()
        {
            AssertConditionalBindingsHaveDistinctKeptFields(CodeGenLanguage.Cpp);
        }

        [TestMethod]
        public void CodeGenerator_VisualStateBindings_ConditionalBindingsOfOnePropertyHaveDistinctKeptFields_CppWinRT()
        {
            AssertConditionalBindingsHaveDistinctKeptFields(CodeGenLanguage.CppWinRT);
        }

        // Review case: a DataTemplate binds to a named state trigger of the page, so the template's bindings class
        // also connects the trigger. Only the page's bindings class owns the trigger's bindings (their kept values
        // and, with x:Bind diagnostics, their disable flags), so only it may apply the kept value on connect.
        private void AssertOuterScopeStateTriggerReplaysOnlyInOwningScope(CodeGenLanguage language)
        {
            string code = GenerateVisualStatePage(
                "<VisualState.StateTriggers><StateTrigger x:Name='trigger' IsActive='{x:Bind BoolProperty}'/></VisualState.StateTriggers>",
                language,
                "<ContentControl><ContentControl.ContentTemplate><DataTemplate x:DataType='dll:BindPathParserClass'>" +
                "<TextBlock Tag='{x:Bind trigger.IsActive}'/></DataTemplate></ContentControl.ContentTemplate></ContentControl>",
                xBindDiagnostics: true);

            string flagCheck = language == CodeGenLanguage.CSharp ? @"if \(this\.obj\d+IsActiveDeferredValueSet\)"
                : language == CodeGenLanguage.VisualBasic ? @"If Me\.obj\d+IsActiveDeferredValueSet Then"
                : language == CodeGenLanguage.Cpp ? @"if \(this->obj\d+IsActiveDeferredValueSet\)"
                : @"if \(obj\d+IsActiveDeferredValueSet\)";
            Assert.AreEqual(1, Regex.Matches(code, flagCheck).Count,
                language + " applies the trigger's kept value outside the bindings class that owns it:" + Environment.NewLine + code);

            if (language == CodeGenLanguage.CSharp)
            {
                // Each bindings class may only use the disable flags it declares.
                foreach (ClassDeclarationSyntax type in CSharpSyntaxTree.ParseText(code).GetRoot()
                    .DescendantNodes().OfType<ClassDeclarationSyntax>())
                {
                    var declared = new HashSet<string>(type.Members.OfType<FieldDeclarationSyntax>()
                        .SelectMany(field => field.Declaration.Variables).Select(variable => variable.Identifier.ValueText));
                    foreach (string used in type.DescendantNodes().OfType<IdentifierNameSyntax>()
                        .Where(name => name.Ancestors().OfType<ClassDeclarationSyntax>().First() == type)
                        .Select(name => name.Identifier.ValueText)
                        .Where(name => Regex.IsMatch(name, @"^isobj\d+\w*Disabled$")).Distinct())
                    {
                        Assert.IsTrue(declared.Contains(used),
                            type.Identifier.ValueText + " uses " + used + ", which it does not declare:" + Environment.NewLine + code);
                    }
                }
            }
        }

        [TestMethod]
        public void CodeGenerator_OuterScopeStateTrigger_ReplaysOnlyInOwningScope_CSharp()
        {
            AssertOuterScopeStateTriggerReplaysOnlyInOwningScope(CodeGenLanguage.CSharp);
        }

        [TestMethod]
        public void CodeGenerator_OuterScopeStateTrigger_ReplaysOnlyInOwningScope_VisualBasic()
        {
            AssertOuterScopeStateTriggerReplaysOnlyInOwningScope(CodeGenLanguage.VisualBasic);
        }

        [TestMethod]
        public void CodeGenerator_OuterScopeStateTrigger_ReplaysOnlyInOwningScope_CppCX()
        {
            AssertOuterScopeStateTriggerReplaysOnlyInOwningScope(CodeGenLanguage.Cpp);
        }

        // C++/WinRT emits the binding setters per bindings class, so a replay in the template's class would
        // call a setter that only the page's class declares.
        [TestMethod]
        public void CodeGenerator_OuterScopeStateTrigger_ReplaysOnlyInOwningScope_CppWinRT()
        {
            AssertOuterScopeStateTriggerReplaysOnlyInOwningScope(CodeGenLanguage.CppWinRT);
        }

        [TestMethod]
        public void CodeGenerator_VisualStateBindings_IndexedAttachedNamesKeepEachOwnerSourceAndReplayPaired_Cpp()
        {
            foreach (CodeGenLanguage language in new[] { CodeGenLanguage.Cpp, CodeGenLanguage.CppWinRT })
            {
                string code = GenerateVisualStatePage(
                    "<VisualState.Setters><Setter Target='label.Tag'><Setter.Value>" +
                    "<Border xmlns:widgets='using:LibManagedDll.Widgets' xmlns:themes='using:LibManagedDll.Themes' " +
                    "Tag='{x:Bind NullObject}' widgets:StateHints.Mode='{x:Bind StringProperty}' " +
                    "Opacity='{x:Bind Double3dot0}' themes:StateHints.Mode='{x:Bind StringField}'/>" +
                    "</Setter.Value></Setter></VisualState.Setters>",
                    language);

                var fields = new HashSet<string>(StringComparer.Ordinal);
                foreach (var binding in new[]
                {
                    new { Owner = "Widgets", Source = "StringProperty" },
                    new { Owner = "Themes", Source = "StringField" },
                })
                {
                    Match replay = Regex.Match(code,
                        @"if\s*\(\s*(?:this->)?(?<field>(?<obj>obj\d+)StateHintsModeDeferredValue_\d+)Set\s*\)\s*\{[^}]*" +
                        @"Set_\w*" + binding.Owner + @"_StateHints_Mode\(\s*(?:this->)?\k<obj>\s*,\s*" +
                        @"(?:this->)?\k<field>(?:\s*,[^\r\n;]*)?\);");
                    Assert.IsTrue(replay.Success,
                        language + " did not replay the indexed field and its flag to " + binding.Owner +
                        ".StateHints.Mode:" + Environment.NewLine + code);
                    string field = replay.Groups["field"].Value;
                    Assert.IsTrue(fields.Add(field),
                        language + " shared an indexed field between attached owners:" + Environment.NewLine + code);

                    // Unrelated bindings are interleaved, so the index must stay paired with the right source.
                    string escapedField = Regex.Escape(field);
                    Assert.IsTrue(Regex.IsMatch(code,
                        @"\bvoid\s+Update_" + binding.Source + @"\([^)]*\)\s*\{(?:(?!\bvoid\b)[\s\S])*?" +
                        @"(?:this->)?" + escapedField + @"\s*=\s*obj;\s*" +
                        @"(?:this->)?" + escapedField + @"Set\s*=\s*true;"),
                        language + " did not keep " + binding.Source + " in " + field +
                        " and set the matching flag:" + Environment.NewLine + code);
                }
            }
        }

        [TestMethod]
        public void CodeGenerator_LoadDeferredBindings_CollidingAttachedNamesAgreeAcrossGeneratorPaths()
        {
            foreach (CodeGenLanguage language in new[]
                { CodeGenLanguage.CSharp, CodeGenLanguage.VisualBasic, CodeGenLanguage.Cpp, CodeGenLanguage.CppWinRT })
            {
                string code = GenerateVisualStatePage("", language,
                    "<Border xmlns:widgets='using:LibManagedDll.Widgets' xmlns:themes='using:LibManagedDll.Themes' " +
                    "x:Name='deferred' x:Load='{x:Bind BoolProperty}' " +
                    "widgets:StateHints.Mode='{x:Bind StringProperty}' " +
                    "themes:StateHints.Mode='{x:Bind StringField}'/>");
                string[] fields = Regex.Matches(code, @"\bobj\d+StateHintsModeDeferredValue_\d+\b")
                    .Cast<Match>().Select(match => match.Value).Distinct(StringComparer.Ordinal).ToArray();
                Assert.AreEqual(2, fields.Length,
                    language + " must keep both attached values separately:" + Environment.NewLine + code);
                Assert.IsTrue(code.Contains("UpdateUnloadedElement("),
                    language + " did not generate the bound x:Load replay path:" + Environment.NewLine + code);

                var savedFields = new List<string>();
                foreach (string owner in new[] { "Widgets", "Themes" })
                {
                    // Disconnect uses template interpolation; Connect uses the explicit language
                    // projection. Both must identify the same field for this particular owner.
                    Match save = Regex.Match(code,
                        @"(?m)^[ \t]*(?:(?:this|Me)\.|this->)?(?<field>obj\d+StateHintsModeDeferredValue_\d+)" +
                        @"[ \t]*=[ \t]*[^\r\n;]*" + owner + @"(?:::|\.)StateHints(?:::|\.)GetMode\(");
                    Assert.IsTrue(save.Success,
                        language + " does not save " + owner + ".StateHints.Mode on unload:" + Environment.NewLine + code);
                    string field = save.Groups["field"].Value;
                    savedFields.Add(field);
                    Assert.AreEqual(1, Regex.Matches(code,
                        @"(?m)^[ \t]*(private[ \t]+[^\r\n;]+[ \t]|Private[ \t]+|[\w:<>^]+[ \t]+)" +
                        Regex.Escape(field) + @"([ \t]+As[ \t]|[ \t]*[;{=])").Count,
                        language + " must declare the saved field exactly once: " + field + Environment.NewLine + code);
                    Assert.IsTrue(Regex.IsMatch(code,
                        @"Set_LibManagedDll_" + owner + @"_StateHints_Mode\([^\r\n;]*\b" + Regex.Escape(field) + @"\b"),
                        language + " replays a different field for " + owner + ".StateHints.Mode:" + Environment.NewLine + code);
                    Assert.IsTrue(Regex.IsMatch(code,
                        @"(?m)^[ \t]*(?:(?:this|Me)\.|this->)?" + Regex.Escape(field) +
                        @"[ \t]*=[ \t]*obj[ \t]*;?[ \t]*\r?$"),
                        language + " updates a different field while unloaded: " + field + Environment.NewLine + code);
                    Assert.IsFalse(code.Contains(field + "Set"),
                        language + " added a visual-state validity flag to an x:Load binding:" + Environment.NewLine + code);
                }
                Assert.AreEqual(2, savedFields.Distinct(StringComparer.Ordinal).Count(),
                    language + " aliases the two owners when saving target values:" + Environment.NewLine + code);
            }
        }

        [TestMethod]
        public void CodeGenerator_NamedStateTriggerAsBindingSource_KeepsBindingSourceUpdates_CSharp()
        {
            // A named visual state element used as a binding source, also from a template scope,
            // keeps the plain update path; only x:Load sources queue updates for when they load.
            string code = GenerateVisualStatePage(
                "<VisualState.StateTriggers><StateTrigger x:Name='trigger' IsActive='{x:Bind BoolProperty}'/></VisualState.StateTriggers>",
                CodeGenLanguage.CSharp,
                "<TextBlock Tag='{x:Bind trigger.IsActive}'/>" +
                "<ContentControl><ContentControl.ContentTemplate><DataTemplate x:DataType='dll:BindPathParserClass'>" +
                "<TextBlock Tag='{x:Bind trigger.IsActive}'/></DataTemplate></ContentControl.ContentTemplate></ContentControl>");

            Assert.IsFalse(code.Contains("UnloadableBindingSourcesToUpdate"),
                "Generated code queues updates for a visual state element:" + Environment.NewLine + code);
        }

        [TestMethod]
        public void CodeGenerator_StateTriggerBinding_ConvertsOncePerUpdate_CSharp()
        {
            string code = GenerateVisualStatePage(
                "<VisualState.StateTriggers><StateTrigger IsActive='{x:Bind BoolProperty, Converter={StaticResource conv}}'/></VisualState.StateTriggers>",
                CodeGenLanguage.CSharp);

            // The kept value is what gets set, so the converter runs once per update.
            Assert.AreEqual(1, Regex.Matches(code, @"\.Convert\(").Count,
                "The converter is not called exactly once:" + Environment.NewLine + code);
            Assert.IsTrue(Regex.IsMatch(code,
                @"XamlBindingSetters\.Set_Microsoft_UI_Xaml_StateTrigger_IsActive\(this\.(?<obj>obj\d+), this\.\k<obj>IsActiveDeferredValue\);\s*\}\s*\}"),
                "The setter does not use the kept value:" + Environment.NewLine + code);
        }

        [TestMethod]
        public void CodeGenerator_StateTriggerBinding_ConvertsOncePerUpdate_CppWinRT()
        {
            string code = GenerateVisualStatePage(
                "<VisualState.StateTriggers><StateTrigger IsActive='{x:Bind BoolProperty, Converter={StaticResource conv}}'/></VisualState.StateTriggers>",
                CodeGenLanguage.CppWinRT);

            Assert.AreEqual(1, Regex.Matches(code, @"\.Convert\(").Count,
                "The converter is not called exactly once:" + Environment.NewLine + code);
        }

        private const string StateTriggerOnly =
            "<VisualState.StateTriggers><StateTrigger IsActive='{x:Bind BoolProperty}'/></VisualState.StateTriggers>";

        // Visual state content can be connected before the bindings' initial update (the visual state
        // manager creates a control root's triggers while the page loads), so the kept value, which is
        // still the default then, must only be applied once the bindings are initialized.
        [TestMethod]
        public void CodeGenerator_StateTriggerBinding_AppliesKeptValueOnlyAfterInitialize_CSharp()
        {
            string code = GenerateVisualStatePage(StateTriggerOnly, CodeGenLanguage.CSharp);
            Assert.IsTrue(Regex.IsMatch(code,
                @"if \(this\.initialized\)\s*\{\s*if \(this\.(?<obj>obj\d+)IsActiveDeferredValueSet\)\s*\{\s*//[^\r\n]*\s*if \(this\.\k<obj> != null\)\s*\{\s*" +
                @"XamlBindingSetters\.Set_Microsoft_UI_Xaml_StateTrigger_IsActive\(this\.\k<obj>, this\.\k<obj>IsActiveDeferredValue\);\s*\}\s*\}\s*\}"),
                "Connect applies the kept value before the bindings are initialized:" + Environment.NewLine + code);
        }

        [TestMethod]
        public void CodeGenerator_StateTriggerBinding_AppliesKeptValueOnlyAfterInitialize_CppWinRT()
        {
            string code = GenerateVisualStatePage(StateTriggerOnly, CodeGenLanguage.CppWinRT);
            Assert.IsTrue(Regex.IsMatch(code,
                @"if \(IsInitialized\(\)\)\s*\{\s*if \((?<obj>obj\d+)IsActiveDeferredValueSet\)\s*\{\s*//[^\r\n]*\s*if \(\k<obj>\)\s*\{\s*" +
                @"Set_Microsoft_UI_Xaml_StateTrigger_IsActive\(\k<obj>, \k<obj>IsActiveDeferredValue\);\s*\}\s*\}\s*\}"),
                "Connect applies the kept value before the bindings are initialized:" + Environment.NewLine + code);
        }

        [TestMethod]
        public void CodeGenerator_StateTriggerBinding_WaitsForTrigger_VisualBasic()
        {
            string code = GenerateVisualStatePage(StateTriggerOnly, CodeGenLanguage.VisualBasic);
            Assert.IsTrue(Regex.IsMatch(code,
                @"Me\.(?<obj>obj\d+)IsActiveDeferredValue = [^\r\n]+\s*Me\.\k<obj>IsActiveDeferredValueSet = True\s*If Me\.\k<obj> IsNot Nothing Then\s*" +
                @"XamlBindingSetters\.Set_\w*StateTrigger_IsActive\(Me\.\k<obj>, Me\.\k<obj>IsActiveDeferredValue\)"),
                "The state trigger binding is not kept and null-checked:" + Environment.NewLine + code);
            Assert.IsTrue(Regex.IsMatch(code,
                @"If Me\.initialized Then\s*If Me\.(?<obj>obj\d+)IsActiveDeferredValueSet Then\s*(If isobj\d+IsActiveDisabled = False Then\s*)?If Me\.\k<obj> IsNot Nothing Then\s*" +
                @"XamlBindingSetters\.Set_\w*StateTrigger_IsActive\(Me\.\k<obj>, Me\.\k<obj>IsActiveDeferredValue\)\s*End If\s*(End If\s*)?End If\s*End If"),
                "Connect applies the kept value before the bindings are initialized:" + Environment.NewLine + code);
        }

        [TestMethod]
        public void CodeGenerator_StateTriggerBinding_WaitsForTrigger_CppCX()
        {
            string code = GenerateVisualStatePage(StateTriggerOnly, CodeGenLanguage.Cpp);
            Assert.IsTrue(Regex.IsMatch(code,
                @"this->(?<obj>obj\d+)IsActiveDeferredValue = [^;\r\n]+;\s*this->\k<obj>IsActiveDeferredValueSet = true;\s*if \(this->\k<obj> != nullptr\)\s*\{\s*" +
                @"Set_\w*StateTrigger_IsActive\((this->)?\k<obj>, this->\k<obj>IsActiveDeferredValue\);"),
                "The state trigger binding is not kept and null-checked:" + Environment.NewLine + code);
            Assert.IsTrue(Regex.IsMatch(code,
                @"if \(this->IsInitialized\(\)\)\s*\{\s*if \(this->(?<obj>obj\d+)IsActiveDeferredValueSet\)\s*\{\s*//[^\r\n]*\s*(if \(!isobj\d+IsActiveDisabled\)\s*\{\s*)?if \(this->\k<obj> != nullptr\)\s*\{\s*" +
                @"Set_\w*StateTrigger_IsActive\((this->)?\k<obj>, this->\k<obj>IsActiveDeferredValue\);\s*\}\s*(\}\s*)?\}\s*\}"),
                "Connect applies the kept value before the bindings are initialized:" + Environment.NewLine + code);
        }

        // Review case: an AdaptiveTrigger on a control root connects while the page loads, before the
        // bindings are initialized; writing the kept default (0) there would activate its state early.
        [TestMethod]
        public void CodeGenerator_AdaptiveTriggerBinding_AppliesKeptValueOnlyAfterInitialize_CSharp()
        {
            string code = GenerateVisualStatePage(
                "<VisualState.StateTriggers><AdaptiveTrigger MinWindowWidth='{x:Bind Double3dot0}'/></VisualState.StateTriggers>",
                CodeGenLanguage.CSharp);
            Assert.IsTrue(Regex.IsMatch(code,
                @"if \(this\.initialized\)\s*\{\s*if \(this\.(?<obj>obj\d+)MinWindowWidthDeferredValueSet\)\s*\{\s*//[^\r\n]*\s*if \(this\.\k<obj> != null\)\s*\{\s*" +
                @"XamlBindingSetters\.Set_Microsoft_UI_Xaml_AdaptiveTrigger_MinWindowWidth\(this\.\k<obj>, this\.\k<obj>MinWindowWidthDeferredValue\);\s*\}\s*\}\s*\}"),
                "Connect applies the kept MinWindowWidth before the bindings are initialized:" + Environment.NewLine + code);
            // The initial update still sets the bound value on the trigger once it exists.
            Assert.IsTrue(Regex.IsMatch(code,
                @"this\.(?<obj>obj\d+)MinWindowWidthDeferredValue = [^;\r\n]+;\s*this\.\k<obj>MinWindowWidthDeferredValueSet = true;\s*if \(this\.\k<obj> != null\)\s*\{\s*" +
                @"XamlBindingSetters\.Set_Microsoft_UI_Xaml_AdaptiveTrigger_MinWindowWidth\(this\.\k<obj>, this\.\k<obj>MinWindowWidthDeferredValue\);"),
                "The initial update does not set the bound MinWindowWidth:" + Environment.NewLine + code);
        }

        [TestMethod]
        public void CodeGenerator_StateTriggerBinding_TwoWayKeepsLatestTargetValue_CSharp()
        {
            string code = GenerateVisualStatePage(
                "<VisualState.StateTriggers><StateTrigger IsActive='{x:Bind BoolProperty, Mode=TwoWay}'/></VisualState.StateTriggers>",
                CodeGenLanguage.CSharp);

            Match keptValue = Regex.Match(code, @"this\.(?<field>obj\d+IsActiveDeferredValue) = obj;");
            Assert.IsTrue(keptValue.Success,
                "The visual state binding has no kept value:" + Environment.NewLine + code);
            Match reverseUpdate = MethodBody(code, @"^UpdateTwoWay_\d+_IsActive$");
            Assert.IsTrue(reverseUpdate.Success && Regex.IsMatch(reverseUpdate.Groups["body"].Value, @"\.BoolProperty\s*="),
                "The trigger has no TwoWay source update:" + Environment.NewLine + code);

            // BoolProperty has no change notification. After a target-side edit, a recreated
            // trigger must not receive the older value saved by the last source-side update.
            Assert.IsTrue(Regex.IsMatch(reverseUpdate.Groups["body"].Value,
                @"this\." + Regex.Escape(keptValue.Groups["field"].Value) + @"\s*="),
                "The TwoWay target update does not refresh the kept value replayed when the trigger reconnects:" +
                Environment.NewLine + code);
        }

        private const string TwoWayStateTrigger =
            "<VisualState.StateTriggers><StateTrigger IsActive='{x:Bind BoolProperty, Mode=TwoWay}'/></VisualState.StateTriggers>";

        [TestMethod]
        public void CodeGenerator_VisualStateAnimationBinding_UnresolvedPathDoesNotReplayDefault_CSharp()
        {
            string code = GenerateVisualStatePage(
                "<VisualState.Storyboard><Storyboard><DoubleAnimation Storyboard.TargetName='label' " +
                "Storyboard.TargetProperty='Opacity' SpeedRatio='{x:Bind SomeButton.Width, Mode=OneWay}'/>" +
                "</Storyboard></VisualState.Storyboard>", CodeGenLanguage.CSharp);

            var replays = CSharpSyntaxTree.ParseText(code).GetRoot().DescendantNodes()
                .OfType<InvocationExpressionSyntax>()
                .Where(call => call.Expression is MemberAccessExpressionSyntax setter &&
                    setter.Expression.ToString() == "XamlBindingSetters" &&
                    setter.Name.Identifier.ValueText.EndsWith("_SpeedRatio", StringComparison.Ordinal) &&
                    call.Ancestors().OfType<MethodDeclarationSyntax>().FirstOrDefault()?.Identifier.ValueText == "Connect")
                .ToList();
            Assert.AreEqual(1, replays.Count,
                "Expected one SpeedRatio replay in Connect:" + Environment.NewLine + code);

            InvocationExpressionSyntax replay = replays[0];
            ExpressionSyntax initialized = SyntaxFactory.ParseExpression("this.initialized");
            ExpressionSyntax targetExists = SyntaxFactory.BinaryExpression(
                SyntaxKind.NotEqualsExpression, replay.ArgumentList.Arguments[0].Expression,
                SyntaxFactory.LiteralExpression(SyntaxKind.NullLiteralExpression));

            // SomeButton is null and there is no FallbackValue: Update completes without ever
            // assigning the kept field. A later-created animation must retain SpeedRatio=1, not
            // receive the field's default(double)=0, which Timeline::SetValue rejects.
            Assert.IsTrue(replay.Ancestors().OfType<IfStatementSyntax>().Any(guard =>
                !SyntaxFactory.AreEquivalent(guard.Condition, initialized) &&
                !SyntaxFactory.AreEquivalent(guard.Condition, targetExists)),
                "Connect must check that this binding produced a value; initialized and a non-null " +
                "animation do not establish that SomeButton.Width resolved:" + Environment.NewLine + code);
        }

        [TestMethod]
        public void CodeGenerator_VisualStateBinding_RecycledTemplateDoesNotReplayPreviousItem_CSharp()
        {
            string code = GenerateVisualStatePage("", CodeGenLanguage.CSharp,
                "<ContentControl><ContentControl.ContentTemplate><DataTemplate x:DataType='dll:BindPathParserClass'>" +
                "<UserControl><Grid><VisualStateManager.VisualStateGroups><VisualStateGroup><VisualState>" +
                "<VisualState.StateTriggers><StateTrigger IsActive='{x:Bind SomeButton.IsEnabled, Mode=OneWay}'/>" +
                "</VisualState.StateTriggers></VisualState></VisualStateGroup></VisualStateManager.VisualStateGroups>" +
                "</Grid></UserControl></DataTemplate></ContentControl.ContentTemplate></ContentControl>");

            var flags = CSharpSyntaxTree.ParseText(code).GetRoot().DescendantNodes()
                .OfType<VariableDeclaratorSyntax>()
                .Where(variable => variable.Identifier.ValueText.EndsWith("IsActiveDeferredValueSet", StringComparison.Ordinal))
                .ToList();
            Assert.AreEqual(1, flags.Count,
                "Expected one per-binding replay-validity flag:" + Environment.NewLine + code);
            string flag = flags[0].Identifier.ValueText;
            ClassDeclarationSyntax bindings = flags[0].Ancestors().OfType<ClassDeclarationSyntax>().First();
            var lifecycleMethods = bindings.Members.OfType<MethodDeclarationSyntax>()
                .Where(method => method.Identifier.ValueText == "Recycle" ||
                    method.Identifier.ValueText == "SetDataRoot")
                .ToList();
            Assert.AreEqual(2, lifecycleMethods.Count,
                "Expected the DataTemplate's recycle and data-root replacement paths:" + Environment.NewLine + code);

            // Item A produces true. Recycle, then bind item B whose SomeButton is null and has no
            // fallback. If B's control re-entry recreates its trigger, A's true must not activate it;
            // the new trigger should retain false, as main does when the unresolved path is skipped.
            Assert.IsTrue(lifecycleMethods.SelectMany(method => method.DescendantNodes())
                .OfType<AssignmentExpressionSyntax>().Any(assignment =>
                    (assignment.Left is MemberAccessExpressionSyntax member &&
                        member.Name.Identifier.ValueText == flag ||
                     assignment.Left is IdentifierNameSyntax name && name.Identifier.ValueText == flag) &&
                    assignment.Right.IsKind(SyntaxKind.FalseLiteralExpression)),
                "Recycling or replacing the DataTemplate item must invalidate " + flag +
                " before a new item's unresolved path can replay the previous item's value:" + Environment.NewLine + code);
        }

        [TestMethod]
        public void CodeGenerator_StateTriggerBinding_TwoWayKeepsLatestTargetValue_VisualBasic()
        {
            string code = GenerateVisualStatePage(TwoWayStateTrigger, CodeGenLanguage.VisualBasic);
            Assert.IsTrue(Regex.IsMatch(code,
                @"Private Sub UpdateTwoWay_(?<id>\d+)_IsActive\(\)\s*If Me\.initialized Then(?:(?!End Sub)[\s\S])*?" +
                @"Me\.obj\k<id>IsActiveDeferredValue = [^\r\n]*IsActive[^\r\n]*\r?\n"),
                "The TwoWay target update does not refresh the kept value:" + Environment.NewLine + code);
        }

        [TestMethod]
        public void CodeGenerator_StateTriggerBinding_TwoWayKeepsLatestTargetValue_CppCX()
        {
            string code = GenerateVisualStatePage(TwoWayStateTrigger, CodeGenLanguage.Cpp);
            Assert.IsTrue(Regex.IsMatch(code,
                @"// Update Two Way binding\s*" +
                @"this->obj\d+IsActiveDeferredValue = [^;\r\n]*IsActive[^;\r\n]*;"),
                "The TwoWay target update does not refresh the kept value:" + Environment.NewLine + code);
        }

        [TestMethod]
        public void CodeGenerator_StateTriggerBinding_TwoWayKeepsLatestTargetValue_CppWinRT()
        {
            string code = GenerateVisualStatePage(TwoWayStateTrigger, CodeGenLanguage.CppWinRT);
            Assert.IsTrue(Regex.IsMatch(code,
                @"// Update Two Way binding\s*" +
                @"obj\d+IsActiveDeferredValue = [^;\r\n]*IsActive\(\)[^;\r\n]*;"),
                "The TwoWay target update does not refresh the kept value:" + Environment.NewLine + code);
        }

        [TestMethod]
        public void CodeGenerator_VisualStateAttachedTwoWayBinding_KeepsTypedTargetValueAndReplayFlag_Cpp()
        {
            foreach (CodeGenLanguage language in new[] { CodeGenLanguage.Cpp, CodeGenLanguage.CppWinRT })
            {
                string code = GenerateVisualStatePage(
                    "<VisualState.Setters><Setter Target='label.Tag'><Setter.Value>" +
                    "<Border Canvas.Left='{x:Bind Double3dot0, Mode=TwoWay}'/>" +
                    "</Setter.Value></Setter></VisualState.Setters>",
                    language);

                Match keptField = Regex.Match(code,
                    @"(?:\bdouble|::default::float64)\s+(?<field>(?<obj>obj\d+)LeftDeferredValue)\s*(?:\{\s*\})?\s*;");
                Assert.IsTrue(keptField.Success,
                    language + " did not declare a double kept field:" + Environment.NewLine + code);
                string field = Regex.Escape(keptField.Groups["field"].Value);
                string obj = Regex.Escape(keptField.Groups["obj"].Value);

                Assert.IsTrue(Regex.IsMatch(code,
                    @"\bbool\s+" + field + @"Set\s*(?:=\s*false|\{\s*false\s*\})\s*;"),
                    language + " did not initialize the kept-value flag to false:" + Environment.NewLine + code);
                Assert.IsTrue(Regex.IsMatch(code,
                    @"// Update Two Way binding\s*(?:this->)?" + field +
                    @"\s*=\s*(?:::)?(?:\w+::)*Canvas::GetLeft\((?:this->)?" + obj + @"(?:\.get\(\))?\);\s*" +
                    @"(?:this->)?" + field + @"Set\s*=\s*true;"),
                    language + " did not keep the typed attached-property getter value and mark it set:" +
                    Environment.NewLine + code);
                Assert.IsTrue(Regex.IsMatch(code,
                    @"if\s*\(\s*(?:this->)?" + field + @"Set\s*\)\s*\{[^}]*" +
                    @"(?:Set_Microsoft_UI_Xaml_Controls_Canvas_Left|SetTwoWay_\d+_\w+)\(\s*(?:(?:this->)?" + obj + @"(?:\.get\(\))?|targetObj)" +
                    @"\s*,\s*(?:this->)?" + field + @"\s*\);"),
                    language + " did not guard the attached-property Connect replay with its kept-value flag:" +
                    Environment.NewLine + code);
            }
        }

        [TestMethod]
        public void CodeGenerator_LoadDeferredVisualStateContentAndOrdinaryTemplate_PreserveMainCacheContract_AllLanguages()
        {
            foreach (CodeGenLanguage language in new[]
                { CodeGenLanguage.CSharp, CodeGenLanguage.VisualBasic, CodeGenLanguage.Cpp, CodeGenLanguage.CppWinRT })
            {
                string code = GenerateVisualStatePage(
                    "<VisualState.Setters><Setter Target='label.Tag'><Setter.Value>" +
                    "<TextBox x:Name='deferredText' x:Load='False' Text='{x:Bind StringProperty, Mode=TwoWay}' " +
                    "AutomationProperties.Name='{x:Bind StringProperty}'/>" +
                    "</Setter.Value></Setter></VisualState.Setters>",
                    language,
                    "<ContentControl><ContentControl.ContentTemplate><DataTemplate x:DataType='dll:BindPathParserClass'>" +
                    "<TextBlock Text='{x:Bind StringProperty}'/>" +
                    "</DataTemplate></ContentControl.ContentTemplate></ContentControl>");

                Assert.IsFalse(code.Contains("DeferredValueSet"),
                    language + " added visual-state replay flags to x:Load or an ordinary template:" +
                    Environment.NewLine + code);
                Assert.IsTrue(code.Contains("Recycle("),
                    language + " did not generate the ordinary template's recycle path:" + Environment.NewLine + code);
                Assert.IsTrue(Regex.IsMatch(code, @"\bobj\d+NameDeferredValue\b"),
                    language + " changed the non-colliding attached property's main kept-field name:" +
                    Environment.NewLine + code);

                // x:Load keeps main's setter-first, save-only-when-absent update, even inside a visual state.
                string mainUpdate = language == CodeGenLanguage.VisualBasic
                    ? @"(?:Set_Microsoft_UI_Xaml_Controls_TextBox_Text|SetTwoWay_\d+_Text)\([^\r\n]*\)\s*Else\s*" +
                        @"Me\.obj\d+TextDeferredValue\s*=\s*obj"
                    : @"(?:Set_Microsoft_UI_Xaml_Controls_TextBox_Text|SetTwoWay_\d+_Text)\([^\r\n;]*\);\s*\}\s*else\s*\{\s*" +
                        @"(?:this\.|this->)?obj\d+TextDeferredValue\s*=\s*obj;";
                Assert.IsTrue(Regex.IsMatch(code, mainUpdate),
                    language + " changed the main x:Load cache update or kept-field name:" + Environment.NewLine + code);
            }
        }

        [TestMethod]
        public void CodeGenerator_LoadDeferredTwoWayBinding_KeepsMainReverseUpdate_CSharp()
        {
            // x:Load elements save the target value when they unload; their TwoWay update is unchanged.
            string code = GenerateVisualStatePage("", CodeGenLanguage.CSharp,
                "<ToggleSwitch x:Name='toggle' x:Load='False' IsOn='{x:Bind BoolProperty, Mode=TwoWay}'/>");
            Match reverseUpdate = MethodBody(code, @"^UpdateTwoWay_\d+_IsOn$");
            Assert.IsTrue(reverseUpdate.Success && reverseUpdate.Groups["body"].Value.Contains(".BoolProperty = "),
                "The toggle has no TwoWay source update:" + Environment.NewLine + code);
            Assert.IsFalse(reverseUpdate.Groups["body"].Value.Contains("DeferredValue"),
                "The x:Load TwoWay update changed:" + Environment.NewLine + code);
            Assert.IsTrue(Regex.IsMatch(code, @"this\.obj\d+IsOnDeferredValue = [^;\r\n]*\.IsOn;"),
                "The x:Load disconnect no longer saves the target value:" + Environment.NewLine + code);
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
