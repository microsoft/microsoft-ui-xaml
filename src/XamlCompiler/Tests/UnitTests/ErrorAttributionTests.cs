// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using Microsoft.VisualStudio.TestTools.UnitTesting;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text.Json;
using Win8Xaml.CompilerProxies;

namespace UnitTests
{
    // Runs the compiler executable's driver in-proc and checks which file and line its errors point at. The CompileXaml task
    // logs them with that location (TaskTests.Task_LogsTheCompilerDiagnosticsWithTheirLocation). MSBuild shows an error
    // without a file against Microsoft.UI.Xaml.Markup.Compiler.interop.targets (#10510).
    [TestClass]
    public class ErrorAttributionTests
    {
        private const string XamlNamespaces =
            "xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' " +
            "xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'";

        private string _projectDir;

        [TestInitialize]
        public void CreateProjectDir()
        {
            // Other tests leave compiler caches built from their own type universes in this process. A real build
            // starts without them, and the compiler fails on them, so drop them first (they are rebuilt on demand).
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
            CompilerError error = CompileSingleError(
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
            CompilerError error = CompileSingleError(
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
            CompilerError error = CompileSingleError(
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
            CompilerError error = CompileSingleError(
                "MainPage.xaml",
                "<Page x:Class='App1.MainPage' " + XamlNamespaces + "><Grid/></Page>");

            Assert.AreEqual("WMC9999", error.Code);
            Assert.IsTrue(File.Exists(Path.Combine(_projectDir, "obj", "MainPage.xaml.g.h")), "The page's own output is written first: " + error.Message);
            Assert.IsTrue(String.IsNullOrEmpty(error.File), "A project-wide WMC9999 must not name a XAML file: " + error.File);
        }

        private void BlockOutputFolder(string relativePath)
        {
            File.WriteAllText(Path.Combine(_projectDir, "obj", relativePath), "A file where the compiler needs a folder.");
        }

        private CompilerError CompileSingleError(string xamlPath, string xaml)
        {
            File.WriteAllText(Path.Combine(_projectDir, xamlPath), xaml);

            Assembly compiler = Assembly.LoadFrom(ProxyHelper.XamlCompilerPath);
            string outputPath = Path.Combine(_projectDir, "obj") + Path.DirectorySeparatorChar;
            var inputs = new Dictionary<string, object>
            {
                { "ContractVersion", 1 },
                { "ProjectPath", Path.Combine(_projectDir, "App1.vcxproj") },
                { "ProjectName", "App1" },
                { "RootNamespace", "App1" },
                { "Language", "CppWinRT" },
                { "LanguageSourceExtension", ".cpp" },
                { "OutputPath", outputPath },
                { "IsPass1", true },
                { "CompileMode", "RealBuildPass1" },
                { "SavedStateFile", Path.Combine(outputPath, "XamlSaveStateFile.xml") },
                { "ReferenceAssemblies", new TestHelper().GetRuntimeAssemblyPaths(loadNativeRuntime: true).Select(Item).ToArray() },
                { "ReferenceAssemblyPaths", new object[0] },
                { "XamlPages", new[] { Item(xamlPath) } },
            };
            string inputFile = Path.Combine(_projectDir, "input.json");
            string outputFile = Path.Combine(_projectDir, "output.json");
            File.WriteAllText(inputFile, JsonSerializer.Serialize(inputs));

            // The task runs the compiler from the project folder, and XamlPages are relative to it.
            string currentDirectory = Environment.CurrentDirectory;
            Environment.CurrentDirectory = _projectDir;
            int exitCode;
            try
            {
                Type driverType = compiler.GetType("Microsoft.UI.Xaml.Markup.Compiler.Executable.CompileXaml", true);
                exitCode = (int)driverType.GetMethod("Run").Invoke(Activator.CreateInstance(driverType), new object[] { new[] { inputFile, outputFile } });
            }
            finally
            {
                Environment.CurrentDirectory = currentDirectory;
            }

            Assert.AreEqual(1, exitCode, "The compile was expected to fail.");
            using (JsonDocument output = JsonDocument.Parse(File.ReadAllText(outputFile)))
            {
                // MSBuildLogEntry.EntryType.Error
                CompilerError[] errors = output.RootElement.GetProperty("MSBuildLogEntries").EnumerateArray()
                    .Where(e => e.GetProperty("Type").GetInt32() == 2)
                    .Select(e => new CompilerError
                    {
                        Code = e.GetProperty("ErrorCode").GetString(),
                        File = e.GetProperty("File").GetString(),
                        LineNumber = e.GetProperty("LineNumber").GetInt32(),
                        ColumnNumber = e.GetProperty("ColumnNumber").GetInt32(),
                        Message = e.GetProperty("Message").GetString(),
                    })
                    .ToArray();
                Assert.AreEqual(1, errors.Length, String.Join(Environment.NewLine,
                    errors.Select(e => $"{e.File}({e.LineNumber},{e.ColumnNumber}): {e.Code}: {e.Message}")));
                return errors[0];
            }
        }

        private object Item(string itemSpec)
        {
            return new { ItemSpec = itemSpec, FullPath = Path.GetFullPath(itemSpec, _projectDir) };
        }

        private sealed class CompilerError
        {
            public string Code { get; set; }
            public string File { get; set; }
            public int LineNumber { get; set; }
            public int ColumnNumber { get; set; }
            public string Message { get; set; }
        }
    }
}
