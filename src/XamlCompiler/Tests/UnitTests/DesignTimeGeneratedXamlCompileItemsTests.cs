// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using Microsoft.Build.Evaluation;
using Microsoft.Build.Framework;
using Microsoft.VisualStudio.TestTools.UnitTesting;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security;
using System.Text;

namespace UnitTests
{
    // Faithful in-proc task shims for isolated test payloads where Microsoft.Build.Tasks.Core is not staged.
    // CallTarget delegates to the real MSBuild BuildEngine.BuildProjectFile(null, Targets, ...) path.
    namespace DesignTimeTargetTestTasks
    {
        public sealed class CallTarget : ITask
        {
            public IBuildEngine BuildEngine { get; set; }
            public ITaskHost HostObject { get; set; }
            public string[] Targets { get; set; }
            public bool Execute() => BuildEngine.BuildProjectFile(null, Targets, null, null);
        }

        public sealed class MakeDir : ITask
        {
            public IBuildEngine BuildEngine { get; set; }
            public ITaskHost HostObject { get; set; }
            public ITaskItem[] Directories { get; set; }
            public bool Execute() => true;
        }

        public sealed class Message : ITask
        {
            public IBuildEngine BuildEngine { get; set; }
            public ITaskHost HostObject { get; set; }
            public string Text { get; set; }
            public string Importance { get; set; }
            public bool Execute() => true;
        }

        public sealed class CompileXaml : ITask
        {
            public IBuildEngine BuildEngine { get; set; }
            public ITaskHost HostObject { get; set; }

            public string XamlCompilerPath { get; set; }
            public bool EnableServerGC { get; set; }
            public bool YieldDuringToolExecution { get; set; }
            public string LanguageSourceExtension { get; set; }
            public string Language { get; set; }
            public string RootNamespace { get; set; }
            public ITaskItem[] XamlPages { get; set; }
            public ITaskItem[] XamlApplications { get; set; }
            public string PriIndexName { get; set; }
            public string ProjectName { get; set; }
            public bool IsPass1 { get; set; }
            public string CodeGenerationControlFlags { get; set; }
            public string CIncludeDirectories { get; set; }
            public string ProjectPath { get; set; }
            public string OutputPath { get; set; }
            public string OutputType { get; set; }
            public ITaskItem[] ReferenceAssemblyPaths { get; set; }
            public ITaskItem[] ReferenceAssemblies { get; set; }
            public bool ForceSharedStateShutdown { get; set; }
            public string CompileMode { get; set; }
            public string XAMLFingerprint { get; set; }
            public bool UseVCMetaManaged { get; set; }
            public string FingerprintIgnorePaths { get; set; }
            public string VCInstallDir { get; set; }
            public string SavedStateFile { get; set; }
            public string SuppressWarnings { get; set; }
            public string TargetPlatformMinVersion { get; set; }
            public string WindowsSdkPath { get; set; }
            public string XamlResourceMapName { get; set; }
            public string XamlComponentResourceLocation { get; set; }
            public ITaskItem[] FeatureControlFlags { get; set; }
            public string VCInstallPath32 { get; set; }
            public string VCInstallPath64 { get; set; }
            public string GenXbfPath { get; set; }
            public string PrecompiledHeaderFile { get; set; }
            public string EnabledXamlOptionalChanges { get; set; }
            public string DisabledXamlOptionalChanges { get; set; }

            [Output]
            public ITaskItem[] GeneratedJsonFiles { get; private set; } = Array.Empty<ITaskItem>();

            [Output]
            public ITaskItem[] GeneratedCodeFiles { get; private set; } = Array.Empty<ITaskItem>();

            [Output]
            public ITaskItem[] GeneratedXamlFiles { get; private set; } = Array.Empty<ITaskItem>();

            private sealed class SimpleTaskItem : ITaskItem
            {
                private readonly Dictionary<string, string> _metadata = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
                public SimpleTaskItem(string itemSpec) { ItemSpec = itemSpec; }
                public string ItemSpec { get; set; }
                public System.Collections.ICollection MetadataNames => _metadata.Keys;
                public int MetadataCount => _metadata.Count;
                public string GetMetadata(string metadataName) => _metadata.TryGetValue(metadataName, out string value) ? value : string.Empty;
                public void SetMetadata(string metadataName, string metadataValue) => _metadata[metadataName] = metadataValue ?? string.Empty;
                public void RemoveMetadata(string metadataName) => _metadata.Remove(metadataName);
                public void CopyMetadataTo(ITaskItem destinationItem)
                {
                    foreach (var kv in _metadata)
                    {
                        destinationItem.SetMetadata(kv.Key, kv.Value);
                    }
                }
                public System.Collections.IDictionary CloneCustomMetadata() => new Dictionary<string, string>(_metadata, StringComparer.OrdinalIgnoreCase);
            }

            public static string[] NextGeneratedCodeFiles { get; set; } = Array.Empty<string>();
            public static bool NextCompileSucceeds { get; set; } = true;

            public bool Execute()
            {
                GeneratedCodeFiles = NextGeneratedCodeFiles.Select(p => (ITaskItem)new SimpleTaskItem(p)).ToArray();
                GeneratedXamlFiles = Array.Empty<ITaskItem>();
                return NextCompileSucceeds;
            }
        }
    }

    // Executes the design-time XAML Compile-item targets in packaging\build\Microsoft.WinUI.targets
    // together with the shipped DesignTimeMarkupCompilation CallTarget wrapper in
    // Microsoft.UI.Xaml.Markup.Compiler.interop.targets against realistic MSBuild target sequences
    // (Roslyn MSBuildWorkspace / dotnet format, VS Code, Visual Studio, and real builds).
    [TestClass]
    public class DesignTimeGeneratedXamlCompileItemsTests
    {
        private sealed class ErrorCaptureLogger : ILogger
        {
            private readonly StringBuilder _errors = new StringBuilder();
            public LoggerVerbosity Verbosity { get; set; } = LoggerVerbosity.Minimal;
            public string Parameters { get; set; }
            public string Errors => _errors.ToString();
            public void Initialize(IEventSource eventSource)
            {
                eventSource.ErrorRaised += (_, e) => _errors.AppendLine(e.Message);
            }
            public void Shutdown() { }
        }

        private sealed class CompileResult
        {
            public string EvaluatedInclude { get; set; }
            public string FullPath { get; set; }
            public string Link { get; set; }
            public string CustomMeta { get; set; }
        }

        private static string WinUITargetsPath
        {
            get
            {
                string dir = Path.GetDirectoryName(typeof(DesignTimeGeneratedXamlCompileItemsTests).Assembly.Location);
                return Path.Combine(dir, "Targets", "Microsoft.WinUI.targets");
            }
        }

        private static string InteropTargetsPath
        {
            get
            {
                string dir = Path.GetDirectoryName(typeof(DesignTimeGeneratedXamlCompileItemsTests).Assembly.Location);
                return Path.Combine(dir, "Targets", "Microsoft.UI.Xaml.Markup.Compiler.interop.targets");
            }
        }

        private static string XmlEscape(string value) => SecurityElement.Escape(value ?? string.Empty);

        private static CompileResult[] RunTargetsDetailed(
            string[] targetsToBuild,
            IDictionary<string, string> properties,
            string[] existingObjFiles,
            string[] designTimeGeneratedFiles,
            bool useAbsoluteIntermediatePath = false,
            bool designTimeCompileSucceeds = true,
            string tempFolderPrefix = "WinUIDesignTimeTargets_",
            string extraCompileItemsXml = "")
        {
            Assert.IsTrue(File.Exists(WinUITargetsPath), "Targets file not found: " + WinUITargetsPath);
            Assert.IsTrue(File.Exists(InteropTargetsPath), "Interop targets file not found: " + InteropTargetsPath);

            string tempRoot = Path.Combine(Path.GetTempPath(), tempFolderPrefix + Guid.NewGuid().ToString("N"));
            string stubDir = Path.Combine(tempRoot, "stubs");
            string objDir = useAbsoluteIntermediatePath
                ? Path.Combine(tempRoot, "abs_artifacts", "obj")
                : Path.Combine(tempRoot, "obj", "Debug", "net9.0");
            Directory.CreateDirectory(stubDir);
            Directory.CreateDirectory(objDir);

            try
            {
                File.WriteAllText(Path.Combine(stubDir, "Microsoft.WinUI.References.targets"), "<Project />");
                File.WriteAllText(Path.Combine(stubDir, "Microsoft.WinUI.AppX.targets"), "<Project />");
                File.WriteAllText(Path.Combine(stubDir, "Microsoft.WinUI.NET.Markup.Compiler.targets"), "<Project />");
                File.WriteAllText(Path.Combine(stubDir, "XamlCompiler.exe"), string.Empty);

                File.WriteAllText(Path.Combine(tempRoot, "App.cs"), "namespace T { partial class App {} }");
                File.WriteAllText(Path.Combine(tempRoot, "MainPage.xaml"), "<Page />");
                foreach (string rel in existingObjFiles)
                {
                    string full = Path.Combine(objDir, rel);
                    Directory.CreateDirectory(Path.GetDirectoryName(full));
                    File.WriteAllText(full, "// generated");
                }

                string intermediateProp = useAbsoluteIntermediatePath
                    ? objDir + Path.DirectorySeparatorChar
                    : @"obj\Debug\net9.0\";

                DesignTimeTargetTestTasks.CompileXaml.NextGeneratedCodeFiles = designTimeGeneratedFiles
                    .Select(rel => Path.GetFullPath(Path.Combine(objDir, rel)))
                    .ToArray();
                DesignTimeTargetTestTasks.CompileXaml.NextCompileSucceeds = designTimeCompileSucceeds;

                string extraPropsXml = string.Concat(properties.Select(kv =>
                    string.Format("<{0}>{1}</{0}>", kv.Key, XmlEscape(kv.Value))));

                string testAssemblyPath = typeof(DesignTimeGeneratedXamlCompileItemsTests).Assembly.Location;

                // Import both the shipped Microsoft.UI.Xaml.Markup.Compiler.interop.targets (exercising the real
                // DesignTimeMarkupCompilation -> CallTarget -> DesignTimeMarkupCompilationCT flow) and Microsoft.WinUI.targets.
                string projectXml = string.Format(
                    "<Project xmlns='http://schemas.microsoft.com/developer/msbuild/2003'>" +
                    "<UsingTask TaskName='UnitTests.DesignTimeTargetTestTasks.CallTarget' AssemblyFile='{0}' />" +
                    "<UsingTask TaskName='UnitTests.DesignTimeTargetTestTasks.MakeDir' AssemblyFile='{0}' />" +
                    "<UsingTask TaskName='UnitTests.DesignTimeTargetTestTasks.Message' AssemblyFile='{0}' />" +
                    "<UsingTask TaskName='UnitTests.DesignTimeTargetTestTasks.CompileXaml' AssemblyFile='{0}' />" +
                    "<PropertyGroup>" +
                    "<UsingMicrosoftNETSdk>true</UsingMicrosoftNETSdk>" +
                    "<IntermediateOutputPath>{1}</IntermediateOutputPath>" +
                    "<XamlGeneratedOutputPath>{1}</XamlGeneratedOutputPath>" +
                    "<WinUITargetsDirectory>{2}\\</WinUITargetsDirectory>" +
                    "<XamlCompilerPropsAndTargetsDirectory>{2}\\</XamlCompilerPropsAndTargetsDirectory>" +
                    "<XamlCompilerExePath>{2}\\XamlCompiler.exe</XamlCompilerExePath>" +
                    "<_IsWinUICustomBeforeMicrosoftCommonTargetsChainValid>true</_IsWinUICustomBeforeMicrosoftCommonTargetsChainValid>" +
                    "<ManagedAssembly>true</ManagedAssembly>" +
                    "<XamlLanguage>C#</XamlLanguage>" +
                    "<DefaultLanguageSourceExtension>.cs</DefaultLanguageSourceExtension>" +
                    "<RootNamespace>TestApp</RootNamespace>" +
                    "<XamlProjectName>TestApp</XamlProjectName>" +
                    "<OutputType>Exe</OutputType>" +
                    "{3}" +
                    "</PropertyGroup>" +
                    "<ItemGroup>" +
                    "<Compile Include='App.cs' />" +
                    "<Page Include='MainPage.xaml' />" +
                    "{6}" +
                    "</ItemGroup>" +
                    "<Import Project='{4}' />" +
                    "<Import Project='{5}' />" +
                    "<Target Name='CheckForDuplicatePageItems' />" +
                    "<Target Name='ResolveAssemblyReferences' />" +
                    "<Target Name='CoreCompile' />" +
                    "<Target Name='Compile' DependsOnTargets='CoreCompile' />" +
                    "</Project>",
                    XmlEscape(testAssemblyPath),
                    XmlEscape(intermediateProp),
                    XmlEscape(stubDir),
                    extraPropsXml,
                    XmlEscape(InteropTargetsPath),
                    XmlEscape(WinUITargetsPath),
                    extraCompileItemsXml);

                string projectPath = Path.Combine(tempRoot, "TestApp.csproj");
                File.WriteAllText(projectPath, projectXml);

                using (var collection = new ProjectCollection())
                {
                    var logger = new ErrorCaptureLogger();
                    var project = new Project(projectPath, null, null, collection);
                    var instance = project.CreateProjectInstance();
                    bool ok = instance.Build(targetsToBuild, new ILogger[] { logger });
                    Assert.IsTrue(ok, "MSBuild target execution failed: " + logger.Errors);
                    return instance.GetItems("Compile")
                        .Select(i => new CompileResult
                        {
                            EvaluatedInclude = i.EvaluatedInclude,
                            FullPath = Path.GetFullPath(Path.Combine(tempRoot, i.EvaluatedInclude)),
                            Link = i.GetMetadataValue("Link"),
                            CustomMeta = i.GetMetadataValue("CustomMeta")
                        })
                        .ToArray();
                }
            }
            finally
            {
                if (Directory.Exists(tempRoot))
                {
                    Directory.Delete(tempRoot, recursive: true);
                }
            }
        }

        private static string[] RunTargets(
            string[] targetsToBuild,
            IDictionary<string, string> properties,
            string[] existingObjFiles,
            string[] designTimeGeneratedFiles,
            bool useAbsoluteIntermediatePath = false,
            bool designTimeCompileSucceeds = true,
            string tempFolderPrefix = "WinUIDesignTimeTargets_")
        {
            return RunTargetsDetailed(
                targetsToBuild,
                properties,
                existingObjFiles,
                designTimeGeneratedFiles,
                useAbsoluteIntermediatePath,
                designTimeCompileSucceeds,
                tempFolderPrefix).Select(r => r.FullPath).ToArray();
        }

        [TestMethod]
        public void DesignTime_MSBuildWorkspaceTargetOrder_HasNoDuplicateGeneratedCompileItems()
        {
            string[] compile = RunTargets(
                new[] { "Compile", "CoreCompile", "DesignTimeMarkupCompilation" },
                new Dictionary<string, string> { { "DesignTimeBuild", "true" }, { "BuildingProject", "false" } },
                new[] { "App.g.cs", "App.g.i.cs", "MainPage.g.cs", "MainPage.g.i.cs", "XamlTypeInfo.g.cs" },
                new[] { "App.g.cs", "App.g.i.cs", "MainPage.g.cs", "MainPage.g.i.cs", "XamlTypeInfo.g.cs" });

            Assert.AreEqual(6, compile.Length, "Expected App.cs + 5 generated files with no duplicates.");
            Assert.AreEqual(compile.Length, compile.Distinct(StringComparer.OrdinalIgnoreCase).Count(),
                "Duplicate source files found in Compile: " + string.Join("; ", compile));
        }

        [TestMethod]
        public void DesignTime_SuccessfulCompilation_ExcludesStaleDeletedPageInBothTargetOrders()
        {
            var orders = new[]
            {
                new[] { "Compile", "CoreCompile", "DesignTimeMarkupCompilation" },
                new[] { "DesignTimeMarkupCompilation", "CoreCompile" }
            };

            foreach (string[] order in orders)
            {
                foreach (bool useAbsolute in new[] { false, true })
                {
                    string[] compile = RunTargets(
                        order,
                        new Dictionary<string, string> { { "DesignTimeBuild", "true" }, { "BuildingProject", "false" } },
                        new[] { "App.g.cs", "MainPage.g.cs", "DeletedPage.g.cs", "XamlTypeInfo.g.cs" },
                        new[] { "App.g.cs", "MainPage.g.cs", "XamlTypeInfo.g.cs" },
                        useAbsoluteIntermediatePath: useAbsolute,
                        designTimeCompileSucceeds: true);

                    Assert.AreEqual(4, compile.Length,
                        "Expected App.cs + 3 active generated files without DeletedPage.g.cs (order=" + string.Join(";", order) + ", absolute=" + useAbsolute + ").");
                    Assert.IsFalse(compile.Any(p => p.EndsWith("DeletedPage.g.cs", StringComparison.OrdinalIgnoreCase)),
                        "Stale DeletedPage.g.cs must not remain in Compile after successful DesignTimeMarkupCompilation.");
                }
            }
        }

        [TestMethod]
        public void DesignTime_AbsoluteIntermediateOutputPath_PreservesSingleAuthoritativeCopy()
        {
            string[] compile = RunTargets(
                new[] { "Compile", "CoreCompile", "DesignTimeMarkupCompilation" },
                new Dictionary<string, string> { { "DesignTimeBuild", "true" }, { "BuildingProject", "false" } },
                new[] { "App.g.cs", "MainPage.g.cs" },
                new[] { "App.g.cs", "MainPage.g.cs" },
                useAbsoluteIntermediatePath: true);

            Assert.AreEqual(3, compile.Length, "Expected App.cs + App.g.cs + MainPage.g.cs.");
            Assert.IsTrue(compile.Any(p => p.EndsWith("App.g.cs", StringComparison.OrdinalIgnoreCase)));
            Assert.IsTrue(compile.Any(p => p.EndsWith("MainPage.g.cs", StringComparison.OrdinalIgnoreCase)));
        }

        [TestMethod]
        public void DesignTime_IncompleteCompilation_DeduplicatesReportedAndPreservesLastGoodFallbackInBothOrders()
        {
            var orders = new[]
            {
                new[] { "Compile", "CoreCompile", "DesignTimeMarkupCompilation" },
                new[] { "DesignTimeMarkupCompilation", "CoreCompile" }
            };

            foreach (string[] order in orders)
            {
                foreach (bool useAbsolute in new[] { false, true })
                {
                    string[] compile = RunTargets(
                        order,
                        new Dictionary<string, string> { { "DesignTimeBuild", "true" }, { "BuildingProject", "false" } },
                        new[] { "App.g.cs", "App.g.i.cs", "MainPage.g.cs", "MainPage.g.i.cs", "XamlTypeInfo.g.cs" },
                        new[] { "App.g.cs", "App.g.i.cs", "MainPage.g.cs", "MainPage.g.i.cs" },
                        useAbsoluteIntermediatePath: useAbsolute,
                        designTimeCompileSucceeds: false);

                    Assert.AreEqual(6, compile.Length,
                        "Expected App.cs + 4 deduplicated reported files + preserved last-good XamlTypeInfo.g.cs (order=" + string.Join(";", order) + ", absolute=" + useAbsolute + ").");
                    Assert.AreEqual(compile.Length, compile.Distinct(StringComparer.OrdinalIgnoreCase).Count(),
                        "Duplicate source files found in Compile: " + string.Join("; ", compile));
                    Assert.IsTrue(compile.Any(p => p.EndsWith("XamlTypeInfo.g.cs", StringComparison.OrdinalIgnoreCase)),
                        "Last-good XamlTypeInfo.g.cs should be preserved when DesignTimeMarkupCompilation fails.");
                }
            }
        }

        [TestMethod]
        public void DesignTime_ExplicitAbsoluteCompileItemWithMetadata_PreservesMetadata()
        {
            string explicitFile = Path.Combine(Path.GetTempPath(), "WinUIExplicitMeta_" + Guid.NewGuid().ToString("N"), "Explicit.g.cs");
            Directory.CreateDirectory(Path.GetDirectoryName(explicitFile));
            File.WriteAllText(explicitFile, "// explicit");
            try
            {
                string extraCompileXml = string.Format(
                    "<Compile Include='{0}'><Link>Custom\\Explicit.g.cs</Link><CustomMeta>keep</CustomMeta></Compile>",
                    XmlEscape(explicitFile));

                CompileResult[] compile = RunTargetsDetailed(
                    new[] { "Compile", "CoreCompile", "DesignTimeMarkupCompilation" },
                    new Dictionary<string, string> { { "DesignTimeBuild", "true" }, { "BuildingProject", "false" } },
                    new[] { "App.g.cs", "MainPage.g.cs" },
                    new[] { "App.g.cs", "MainPage.g.cs" },
                    useAbsoluteIntermediatePath: true,
                    designTimeCompileSucceeds: true,
                    extraCompileItemsXml: extraCompileXml);

                CompileResult explicitItem = compile.SingleOrDefault(c =>
                    string.Equals(c.FullPath, Path.GetFullPath(explicitFile), StringComparison.OrdinalIgnoreCase));
                Assert.IsNotNull(explicitItem, "Explicitly included project Compile item must remain present.");
                Assert.AreEqual(@"Custom\Explicit.g.cs", explicitItem.Link, "Link metadata on project-supplied Compile item must be preserved.");
                Assert.AreEqual("keep", explicitItem.CustomMeta, "Custom metadata on project-supplied Compile item must be preserved.");
            }
            finally
            {
                string dir = Path.GetDirectoryName(explicitFile);
                if (Directory.Exists(dir))
                {
                    Directory.Delete(dir, recursive: true);
                }
            }
        }

        [TestMethod]
        public void DesignTime_SpecialCharactersInTempPath_LoadAndDeduplicateCleanly()
        {
            string[] compile = RunTargets(
                new[] { "Compile", "CoreCompile", "DesignTimeMarkupCompilation" },
                new Dictionary<string, string> { { "DesignTimeBuild", "true" }, { "BuildingProject", "false" } },
                new[] { "App.g.cs", "MainPage.g.cs" },
                new[] { "App.g.cs", "MainPage.g.cs" },
                useAbsoluteIntermediatePath: true,
                designTimeCompileSucceeds: true,
                tempFolderPrefix: "O'Brien & Co_");

            Assert.AreEqual(3, compile.Length, "Expected App.cs + App.g.cs + MainPage.g.cs with XML-special path characters.");
        }

        [TestMethod]
        public void DesignTime_WithoutDesignTimeMarkupCompilation_SurfacesFallbackGeneratedFiles()
        {
            string[] compile = RunTargets(
                new[] { "Compile", "CoreCompile" },
                new Dictionary<string, string> { { "DesignTimeBuild", "true" }, { "BuildingProject", "false" } },
                new[] { "App.g.cs", "MainPage.g.i.cs", @"intermediatexaml\Skip.g.cs", "TestApp.AssemblyInfo.g.cs" },
                Array.Empty<string>());

            Assert.AreEqual(3, compile.Length, "Expected App.cs + App.g.cs + MainPage.g.i.cs for non-VS hosts like VS Code.");
            Assert.IsTrue(compile.Any(p => p.EndsWith("App.g.cs", StringComparison.OrdinalIgnoreCase)));
            Assert.IsTrue(compile.Any(p => p.EndsWith("MainPage.g.i.cs", StringComparison.OrdinalIgnoreCase)));
        }

        [TestMethod]
        public void DesignTime_FailedEmptyDesignTimeMarkupCompilationOutput_PreservesFallbackFiles()
        {
            string[] compile = RunTargets(
                new[] { "Compile", "CoreCompile", "DesignTimeMarkupCompilation" },
                new Dictionary<string, string> { { "DesignTimeBuild", "true" }, { "BuildingProject", "false" } },
                new[] { "App.g.cs", "MainPage.g.cs" },
                Array.Empty<string>(),
                designTimeCompileSucceeds: false);

            Assert.AreEqual(3, compile.Length, "Fallback files must remain when DesignTimeMarkupCompilation fails with no output.");
        }

        [TestMethod]
        public void DesignTime_InsideVisualStudio_DoesNotRunFallbackTarget()
        {
            string[] compile = RunTargets(
                new[] { "Compile", "CoreCompile" },
                new Dictionary<string, string>
                {
                    { "DesignTimeBuild", "true" },
                    { "BuildingProject", "false" },
                    { "BuildingInsideVisualStudio", "true" }
                },
                new[] { "App.g.cs" },
                Array.Empty<string>());

            Assert.AreEqual(1, compile.Length, "Visual Studio design-time builds must not run the non-VS fallback glob.");
        }

        [TestMethod]
        public void RealBuild_DoesNotRunDesignTimeFallbackTarget()
        {
            string[] compile = RunTargets(
                new[] { "Compile", "CoreCompile" },
                new Dictionary<string, string> { { "BuildingProject", "true" } },
                new[] { "App.g.cs" },
                Array.Empty<string>());

            Assert.AreEqual(1, compile.Length, "Real builds must not run the design-time fallback glob.");
        }
    }
}
