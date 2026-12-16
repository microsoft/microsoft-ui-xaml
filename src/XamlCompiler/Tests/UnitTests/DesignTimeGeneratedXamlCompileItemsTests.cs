// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using Microsoft.Build.Evaluation;
using Microsoft.Build.Framework;
using Microsoft.VisualStudio.TestTools.UnitTesting;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace UnitTests
{
    // Executes the design-time XAML Compile-item targets in packaging\build\Microsoft.WinUI.targets
    // against realistic MSBuild target sequences (Roslyn MSBuildWorkspace / dotnet format, VS Code,
    // Visual Studio, and real builds) to verify generated *.g.cs/*.g.i.cs files are never duplicated.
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

        private static string WinUITargetsPath
        {
            get
            {
                string dir = Path.GetDirectoryName(typeof(DesignTimeGeneratedXamlCompileItemsTests).Assembly.Location);
                return Path.Combine(dir, "Targets", "Microsoft.WinUI.targets");
            }
        }

        private static string[] RunTargets(
            string[] targetsToBuild,
            IDictionary<string, string> properties,
            string[] existingObjFiles,
            string[] designTimeGeneratedFiles,
            bool useAbsoluteIntermediatePath = false)
        {
            Assert.IsTrue(File.Exists(WinUITargetsPath), "Targets file not found: " + WinUITargetsPath);

            string tempRoot = Path.Combine(Path.GetTempPath(), "WinUIDesignTimeTargets_" + Guid.NewGuid().ToString("N"));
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

                File.WriteAllText(Path.Combine(tempRoot, "App.cs"), "namespace T { partial class App {} }");
                foreach (string rel in existingObjFiles)
                {
                    string full = Path.Combine(objDir, rel);
                    Directory.CreateDirectory(Path.GetDirectoryName(full));
                    File.WriteAllText(full, "// generated");
                }

                string intermediateProp = useAbsoluteIntermediatePath
                    ? objDir + Path.DirectorySeparatorChar
                    : @"obj\Debug\net9.0\";

                string dtmcItemsXml = string.Concat(designTimeGeneratedFiles.Select(rel =>
                {
                    string full = Path.GetFullPath(Path.Combine(objDir, rel));
                    return string.Format("<_GeneratedCodeFiles Include='{0}' />", full);
                }));

                string extraPropsXml = string.Concat(properties.Select(kv =>
                    string.Format("<{0}>{1}</{0}>", kv.Key, kv.Value)));

                // Stub DesignTimeMarkupCompilation directly (the net472 test payload omits Microsoft.Build.Tasks.Core,
                // so the CallTarget task used in interop.targets is not loaded in-process).
                string projectXml = string.Format(
                    "<Project xmlns='http://schemas.microsoft.com/developer/msbuild/2003'>" +
                    "<PropertyGroup>" +
                    "<UsingMicrosoftNETSdk>true</UsingMicrosoftNETSdk>" +
                    "<IntermediateOutputPath>{0}</IntermediateOutputPath>" +
                    "<WinUITargetsDirectory>{1}\\</WinUITargetsDirectory>" +
                    "<XamlCompilerPropsAndTargetsDirectory>{1}\\</XamlCompilerPropsAndTargetsDirectory>" +
                    "<_IsWinUICustomBeforeMicrosoftCommonTargetsChainValid>true</_IsWinUICustomBeforeMicrosoftCommonTargetsChainValid>" +
                    "{2}" +
                    "</PropertyGroup>" +
                    "<ItemGroup><Compile Include='App.cs' /></ItemGroup>" +
                    "<Import Project='{3}' />" +
                    "<Target Name='CheckForDuplicatePageItems' />" +
                    "<Target Name='ResolveAssemblyReferences' />" +
                    "<Target Name='CoreCompile' />" +
                    "<Target Name='Compile' DependsOnTargets='CoreCompile' />" +
                    "<Target Name='DesignTimeMarkupCompilation' Condition=\"'$(BuildingProject)' != 'true' Or '$(DesignTimeBuild)' == 'true'\">" +
                    "<ItemGroup>" +
                    "{4}" +
                    "<Compile Condition=\"'$(ManagedAssembly)' != 'false'\" Include='@(_GeneratedCodeFiles)' />" +
                    "</ItemGroup>" +
                    "</Target>" +
                    "</Project>",
                    intermediateProp,
                    stubDir,
                    extraPropsXml,
                    WinUITargetsPath,
                    dtmcItemsXml);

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
                        .Select(i => Path.GetFullPath(Path.Combine(tempRoot, i.EvaluatedInclude)))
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
        public void DesignTime_PartialDesignTimeMarkupCompilationOutput_DeduplicatesReportedAndPreservesRemainingFallback()
        {
            foreach (bool useAbsolute in new[] { false, true })
            {
                string[] compile = RunTargets(
                    new[] { "Compile", "CoreCompile", "DesignTimeMarkupCompilation" },
                    new Dictionary<string, string> { { "DesignTimeBuild", "true" }, { "BuildingProject", "false" } },
                    new[] { "App.g.cs", "App.g.i.cs", "MainPage.g.cs", "MainPage.g.i.cs", "XamlTypeInfo.g.cs" },
                    new[] { "App.g.cs", "App.g.i.cs", "MainPage.g.cs", "MainPage.g.i.cs" },
                    useAbsoluteIntermediatePath: useAbsolute);

                Assert.AreEqual(6, compile.Length,
                    "Expected App.cs + 4 deduplicated reported files + preserved fallback XamlTypeInfo.g.cs (absolute=" + useAbsolute + ").");
                Assert.AreEqual(compile.Length, compile.Distinct(StringComparer.OrdinalIgnoreCase).Count(),
                    "Duplicate source files found in Compile: " + string.Join("; ", compile));
                Assert.IsTrue(compile.Any(p => p.EndsWith("XamlTypeInfo.g.cs", StringComparison.OrdinalIgnoreCase)),
                    "Remaining fallback XamlTypeInfo.g.cs should be preserved when DesignTimeMarkupCompilation omits it on failure.");
            }
        }

        [TestMethod]
        public void DesignTime_DesignTimeMarkupCompilationBeforeCoreCompile_FullOutput_HasNoDuplicates()
        {
            foreach (bool useAbsolute in new[] { false, true })
            {
                string[] compile = RunTargets(
                    new[] { "DesignTimeMarkupCompilation", "CoreCompile" },
                    new Dictionary<string, string> { { "DesignTimeBuild", "true" }, { "BuildingProject", "false" } },
                    new[] { "App.g.cs", "App.g.i.cs", "MainPage.g.cs", "MainPage.g.i.cs", "XamlTypeInfo.g.cs" },
                    new[] { "App.g.cs", "App.g.i.cs", "MainPage.g.cs", "MainPage.g.i.cs", "XamlTypeInfo.g.cs" },
                    useAbsoluteIntermediatePath: useAbsolute);

                Assert.AreEqual(6, compile.Length,
                    "Expected App.cs + 5 generated files with no duplicates (absolute=" + useAbsolute + ").");
                Assert.AreEqual(compile.Length, compile.Distinct(StringComparer.OrdinalIgnoreCase).Count(),
                    "Duplicate source files found in Compile: " + string.Join("; ", compile));
            }
        }

        [TestMethod]
        public void DesignTime_DesignTimeMarkupCompilationBeforeCoreCompile_PartialOutput_PreservesRemainingFallback()
        {
            foreach (bool useAbsolute in new[] { false, true })
            {
                string[] compile = RunTargets(
                    new[] { "DesignTimeMarkupCompilation", "CoreCompile" },
                    new Dictionary<string, string> { { "DesignTimeBuild", "true" }, { "BuildingProject", "false" } },
                    new[] { "App.g.cs", "App.g.i.cs", "MainPage.g.cs", "MainPage.g.i.cs", "XamlTypeInfo.g.cs" },
                    new[] { "App.g.cs", "App.g.i.cs", "MainPage.g.cs", "MainPage.g.i.cs" },
                    useAbsoluteIntermediatePath: useAbsolute);

                Assert.AreEqual(6, compile.Length,
                    "Expected App.cs + 4 reported files + preserved fallback XamlTypeInfo.g.cs (absolute=" + useAbsolute + ").");
                Assert.AreEqual(compile.Length, compile.Distinct(StringComparer.OrdinalIgnoreCase).Count(),
                    "Duplicate source files found in Compile: " + string.Join("; ", compile));
                Assert.IsTrue(compile.Any(p => p.EndsWith("XamlTypeInfo.g.cs", StringComparison.OrdinalIgnoreCase)),
                    "Remaining fallback XamlTypeInfo.g.cs should be preserved when DesignTimeMarkupCompilation runs before CoreCompile and omits it on failure.");
            }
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
        public void DesignTime_EmptyDesignTimeMarkupCompilationOutput_PreservesFallbackFiles()
        {
            string[] compile = RunTargets(
                new[] { "Compile", "CoreCompile", "DesignTimeMarkupCompilation" },
                new Dictionary<string, string> { { "DesignTimeBuild", "true" }, { "BuildingProject", "false" } },
                new[] { "App.g.cs", "MainPage.g.cs" },
                Array.Empty<string>());

            Assert.AreEqual(3, compile.Length, "Fallback files must remain when DesignTimeMarkupCompilation emits no files.");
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
