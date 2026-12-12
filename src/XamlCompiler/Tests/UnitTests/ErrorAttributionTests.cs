// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using Microsoft.Build.Framework;
using Microsoft.VisualStudio.TestTools.UnitTesting;
using System;
using System.Collections;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using Win8Xaml.CompilerProxies;

namespace UnitTests
{
    // Runs the CompileXaml MSBuild task in-proc and checks which file and line its errors point at.
    // An error without a file is shown against Microsoft.UI.Xaml.Markup.Compiler.interop.targets (#10510).
    [TestClass]
    public class ErrorAttributionTests
    {
        private const string XamlNamespaces =
            "xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' " +
            "xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'";

        // MSBuild reports an error that has no file against the file that invoked the task, the compiler's .targets.
        private const string TaskNodeFile = "Microsoft.UI.Xaml.Markup.Compiler.interop.targets";

        private string _projectDir;

        [TestInitialize]
        public void CreateProjectDir()
        {
            // Other tests leave compiler caches built from their own type universes in this process. A real build
            // starts without them, and the task fails on them, so drop them first (they are rebuilt on demand).
            TestHelper.ReleaseCachedUniverses();

            _projectDir = Path.Combine(Path.GetTempPath(), "XamlErrorAttribution_" + Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(Path.Combine(_projectDir, "Views"));
            Directory.CreateDirectory(Path.Combine(_projectDir, "obj"));
        }

        [TestCleanup]
        public void DeleteProjectDir()
        {
            try
            {
                Directory.Delete(_projectDir, true);
            }
            catch (IOException)
            {
            }
        }

        // The output folder for Views\*.xaml can't be created because a file has its name, so writing the
        // generated files throws. That exception is reported as WMC9999 and must name the XAML file.
        [TestMethod]
        public void InternalError_ClasslessXaml_ReportsXamlFile()
        {
            BlockOutputFolder("Views");
            BuildErrorEventArgs error = CompileSingleError(
                @"Views\Dictionary.xaml",
                "<ResourceDictionary " + XamlNamespaces + "/>");

            Assert.AreEqual("WMC9999", error.Code);
            StringAssert.Contains(error.Message, Path.Combine(_projectDir, "obj", "Views"));
            Assert.AreEqual(@"Views\Dictionary.xaml", error.File, "WMC9999 must name the XAML file being processed.");
        }

        [TestMethod]
        public void InternalError_PageWithClass_ReportsXamlFile()
        {
            BlockOutputFolder("Views");
            BuildErrorEventArgs error = CompileSingleError(
                @"Views\MainPage.xaml",
                "<Page x:Class='App1.MainPage' " + XamlNamespaces + "><Grid x:Name='Root'/></Page>");

            Assert.AreEqual("WMC9999", error.Code);
            StringAssert.Contains(error.Message, Path.Combine(_projectDir, "obj", "Views"));
            Assert.AreEqual(@"Views\MainPage.xaml", error.File, "WMC9999 must name the XAML file being processed.");
        }

        // XmlException carries the line and column; they were dropped because only XamlException's were read.
        [TestMethod]
        public void XmlParsingError_ReportsLineAndColumn()
        {
            BuildErrorEventArgs error = CompileSingleError(
                @"Views\Broken.xaml",
                "<Page " + XamlNamespaces + ">\n  <Grid>\n</Page>");

            Assert.AreEqual("WMC9997", error.Code);
            StringAssert.EndsWith(error.File, @"Views\Broken.xaml");
            Assert.AreEqual(3, error.LineNumber, "Line of the XmlException.");
            Assert.AreEqual(3, error.ColumnNumber, "Column of the XmlException.");
        }

        // Writing the project-wide XamlTypeInfo fails after every XAML file was processed. That error isn't
        // about one XAML file, so it keeps reporting no file rather than the last XAML file processed.
        [TestMethod]
        public void InternalError_AfterAllXamlFiles_ReportsNoFile()
        {
            Directory.CreateDirectory(Path.Combine(_projectDir, "obj", "XamlTypeInfo.xaml.g.h"));
            BuildErrorEventArgs error = CompileSingleError(
                "MainPage.xaml",
                "<Page x:Class='App1.MainPage' " + XamlNamespaces + "><Grid/></Page>");

            Assert.AreEqual("WMC9999", error.Code);
            StringAssert.Contains(error.Message, "XamlTypeInfo.xaml.g.h");
            Assert.AreEqual(TaskNodeFile, error.File, "A WMC9999 without a file is shown against the file that invoked the task.");
        }

        private void BlockOutputFolder(string relativePath)
        {
            File.WriteAllText(Path.Combine(_projectDir, "obj", relativePath), "A file where the compiler needs a folder.");
        }

        private BuildErrorEventArgs CompileSingleError(string xamlPath, string xaml)
        {
            File.WriteAllText(Path.Combine(_projectDir, xamlPath), xaml);

            Assembly compiler = Assembly.LoadFrom(ProxyHelper.XamlCompilerPath);
            Type taskType = compiler.GetType("Microsoft.UI.Xaml.Markup.Compiler.Tasks.CompileXaml", true);
            ITask task = (ITask)Activator.CreateInstance(taskType);
            var engine = new ErrorCollectingBuildEngine();
            task.BuildEngine = engine;

            var references = new TestHelper().GetRuntimeAssemblyPaths(loadNativeRuntime: true)
                .Select(path => (ITaskItem)new SimpleTaskItem(path))
                .ToArray();
            string outputPath = Path.Combine(_projectDir, "obj") + Path.DirectorySeparatorChar;
            var inputs = new Dictionary<string, object>
            {
                { "ProjectPath", Path.Combine(_projectDir, "App1.vcxproj") },
                { "ProjectName", "App1" },
                { "RootNamespace", "App1" },
                { "Language", "CppWinRT" },
                { "LanguageSourceExtension", ".cpp" },
                { "OutputPath", outputPath },
                { "IsPass1", true },
                { "CompileMode", "RealBuild" },
                { "SavedStateFile", Path.Combine(outputPath, "XamlSaveStateFile.xml") },
                { "ReferenceAssemblies", references },
                { "XamlPages", new ITaskItem[] { new SimpleTaskItem(xamlPath) } },
            };
            foreach (var input in inputs)
            {
                taskType.GetProperty(input.Key).SetValue(task, input.Value);
            }

            // MSBuild runs the task from the project folder, and XamlPages are relative to it.
            string currentDirectory = Environment.CurrentDirectory;
            Environment.CurrentDirectory = _projectDir;
            bool succeeded;
            try
            {
                succeeded = task.Execute();
            }
            finally
            {
                Environment.CurrentDirectory = currentDirectory;
            }

            Assert.IsFalse(succeeded, "The compile was expected to fail.");
            Assert.AreEqual(1, engine.Errors.Count, String.Join(Environment.NewLine,
                engine.Errors.Select(e => String.Format("{0}({1},{2}): {3}: {4}", e.File, e.LineNumber, e.ColumnNumber, e.Code, e.Message))));
            return engine.Errors[0];
        }

        private sealed class ErrorCollectingBuildEngine : IBuildEngine
        {
            public List<BuildErrorEventArgs> Errors { get; } = new List<BuildErrorEventArgs>();
            public bool ContinueOnError => false;
            public int LineNumberOfTaskNode => 0;
            public int ColumnNumberOfTaskNode => 0;
            public string ProjectFileOfTaskNode => TaskNodeFile;
            public bool BuildProjectFile(string projectFileName, string[] targetNames, IDictionary globalProperties, IDictionary targetOutputs) => false;
            public void LogCustomEvent(CustomBuildEventArgs e) { }
            public void LogErrorEvent(BuildErrorEventArgs e) => Errors.Add(e);
            public void LogMessageEvent(BuildMessageEventArgs e) { }
            public void LogWarningEvent(BuildWarningEventArgs e) { }
        }

        private sealed class SimpleTaskItem : ITaskItem
        {
            private readonly Dictionary<string, string> _metadata = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);

            public SimpleTaskItem(string itemSpec)
            {
                ItemSpec = itemSpec;
            }

            public string ItemSpec { get; set; }
            public ICollection MetadataNames => _metadata.Keys;
            public int MetadataCount => _metadata.Count;
            public IDictionary CloneCustomMetadata() => new Dictionary<string, string>(_metadata);
            public void CopyMetadataTo(ITaskItem destinationItem) { }
            public string GetMetadata(string metadataName)
            {
                if (String.Equals(metadataName, "FullPath", StringComparison.OrdinalIgnoreCase))
                {
                    return Path.GetFullPath(ItemSpec);
                }
                return _metadata.TryGetValue(metadataName, out string value) ? value : String.Empty;
            }
            public void RemoveMetadata(string metadataName) => _metadata.Remove(metadataName);
            public void SetMetadata(string metadataName, string metadataValue) => _metadata[metadataName] = metadataValue;
        }
    }
}
