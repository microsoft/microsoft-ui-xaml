// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using Microsoft.VisualStudio.TestTools.UnitTesting;
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;
using System.Threading.Tasks;

namespace UnitTests
{
    /// List of strings which cannot show up in codegen for the targeted min version
    internal static class ForbiddenCodegen
    {
        public static List<string> RS2 = new List<string> { };
        public static List<string> RS1 = RS2.Concat(new List<string> { "XamlMarkupHelper.UnloadObject", "XamlMarkupHelper::UnloadObject" }).ToList();
    }

    [TestClass]
    public class CodegenTests
    {
        TestHelper _testHelper;

        [TestInitialize]
        public void SchemaInit()
        {
            _testHelper = new TestHelper();
        }

        private static void DiffFiles(string actualFile, string expectedFile, List<string> forbiddenLines)
        {
            string diffCommand = $"bcomp \"{actualFile}\" \"{expectedFile}\"";

            FileInfo actualFileInfo = new FileInfo(actualFile);
            FileInfo expectedFileInfo = new FileInfo(expectedFile);

            using (var actualReader = actualFileInfo.OpenText())
            {
                using (var expectedReader = expectedFileInfo.OpenText())
                {
                    string actualLine;
                    string expectedLine;
                    do
                    {
                        if (actualReader.EndOfStream || expectedReader.EndOfStream)
                        {
                            // If one of them is EOS, then both should be EOS.
                            Assert.AreEqual(expectedReader.EndOfStream, actualReader.EndOfStream,
                                $"File lengths differ: {diffCommand}");
                            break;
                        }

                        actualLine = actualReader.ReadLine();
                        expectedLine = expectedReader.ReadLine();

                        if (actualLine != expectedLine && !IsException(actualLine))
                        {
                            Assert.AreEqual(expectedLine, actualLine,
                                $"Files are different: {diffCommand}");
                        }

                        if (forbiddenLines != null && actualLine != null)
                        {
                            foreach (string forbiddenLine in forbiddenLines)
                            {
                                if (actualLine.Contains(forbiddenLine))
                                {
                                    Assert.Fail($"File {actualFile} contains version-forbidden string '{forbiddenLine}'. {diffCommand}");
                                }
                            }
                        }
                    }
                    while (actualLine != null);
                }
            }
        }

        [TestMethod]
        public void Codegen_DiffCodegenFiles_ValidatesLayeredMasters()
        {
            // Unit-test DiffCodegenFiles with synthetic output: the regression tests use real
            // codegen, while this fixture checks flavor selection and invalid file sets.
            string root = Path.Combine(Path.GetTempPath(), "XamlCompilerMasters-" + Guid.NewGuid().ToString("N"));
            const string target = "generated";
            try
            {
                foreach (string layer in new[] { "common", "chk", "fre" })
                {
                    string directory = Path.Combine(root, layer, target);
                    Directory.CreateDirectory(directory);
                    File.WriteAllText(Path.Combine(directory, layer + ".g.cs"), layer);
                }

                string actual = Path.Combine(root, "actual");
                Directory.CreateDirectory(actual);
                File.WriteAllText(Path.Combine(actual, "common.g.cs"), "common");
                File.WriteAllText(Path.Combine(actual, "chk.g.cs"), "chk");
                DiffCodegenFiles(actual, root, target, "chk", null);

                // Switch the generated flavor while keeping the same shared file.
                File.Delete(Path.Combine(actual, "chk.g.cs"));
                File.WriteAllText(Path.Combine(actual, "fre.g.cs"), "fre");
                DiffCodegenFiles(actual, root, target, "fre", null);
                File.Delete(Path.Combine(actual, "fre.g.cs"));
                File.WriteAllText(Path.Combine(actual, "chk.g.cs"), "chk");

                // Reject both an unexpected generated file and an orphaned master.
                string extra = Path.Combine(actual, "extra.g.cs");
                File.WriteAllText(extra, "extra");
                AssertCodegenDiffFails(() => DiffCodegenFiles(actual, root, target, "chk", null), "No master");
                File.Delete(extra);

                File.Delete(Path.Combine(actual, "chk.g.cs"));
                AssertCodegenDiffFails(() => DiffCodegenFiles(actual, root, target, "chk", null), "Stale master");

                // A flavor-specific file must not shadow a shared master.
                File.WriteAllText(Path.Combine(root, "chk", target, "common.g.cs"), "duplicate");
                AssertCodegenDiffFails(() => DiffCodegenFiles(actual, root, target, "chk", null), "both common and chk");
            }
            finally
            {
                if (Directory.Exists(root))
                {
                    Directory.Delete(root, true);
                }
            }
        }

        // Verify the expected mismatch, not an unrelated assertion failure.
        private static void AssertCodegenDiffFails(Action comparison, string expectedMessage)
        {
            bool failed = false;
            try
            {
                comparison();
            }
            catch (AssertFailedException exception)
            {
                StringAssert.Contains(exception.Message, expectedMessage);
                failed = true;
            }
            Assert.IsTrue(failed, $"Expected comparison to fail with '{expectedMessage}'.");
        }

        private static void DiffCodegenFiles(string codegenPath, string mastersRoot, string masterDir, string flavor, List<string> forbiddenLines)
        {
            // Each generated path must match exactly once in the union of common and the selected flavor;
            // extra masters must not survive a rename or deletion.
            var masters = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            foreach (string layer in new[] { "common", flavor })
            {
                string directory = Path.Combine(mastersRoot, layer, masterDir);
                if (Directory.Exists(directory))
                {
                    foreach (string file in Directory.GetFiles(directory, "*.g.*", SearchOption.AllDirectories))
                    {
                        string relativePath = file.Substring(directory.Length + 1);
                        Assert.IsFalse(masters.ContainsKey(relativePath),
                            $"Master '{relativePath}' exists in both common and {flavor} for '{masterDir}'.");
                        masters.Add(relativePath, file);
                    }
                }
            }

            foreach (string codegenFile in Directory.GetFiles(codegenPath, "*.g.*", SearchOption.AllDirectories))
            {
                string relativePath = codegenFile.Substring(codegenPath.Length + 1);
                string masterFile;
                Assert.IsTrue(masters.TryGetValue(relativePath, out masterFile),
                    $"No master for '{relativePath}' in '{masterDir}'. Run copynewmasters.cmd for this flavor.");
                DiffFiles(codegenFile, masterFile, forbiddenLines);
                masters.Remove(relativePath);
            }

            Assert.AreEqual(0, masters.Count,
                $"Stale master(s) in '{masterDir}': {string.Join(", ", masters.Keys)}. Run copynewmasters.cmd for this flavor.");
        }

        private static void DiffCodegen(string targetDir, List<string> forbiddenLines = null)
        {
            /* targetDir is the master-path key in CodegenTargets.txt. The manifest maps it to the
             * independent $(GeneratedFilesDir) path used by this test and copynewmasters.cmd.
             */
            string masterDir = NormalizePath(targetDir);

            string codegenDir;
            Assert.IsTrue(CodegenTargets.Value.TryGetValue(masterDir, out codegenDir),
                $"'{masterDir}' is not listed in {CodegenTargetsFileName}. Add it there, so that this " +
                "test and copynewmasters.cmd agree on where its codegen is written.");

            string codegenPath = Path.Combine(CodegenRoot.Value, codegenDir);

            // Require codegen to actually be there. Without this, a project that failed to build
            // leaves an empty directory behind and the diff below passes over nothing at all,
            // turning a broken build into a green test. copynewmasters.cmd makes the same check
            // before it accepts a target.
            Assert.IsTrue(Directory.Exists(codegenPath) && Directory.EnumerateFiles(codegenPath, "*.g.*", SearchOption.AllDirectories).Any(),
                $"No codegen in '{codegenPath}'. Build the project behind '{masterDir}' before running this test.");

            DiffCodegenFiles(codegenPath, MastersRoot.Value, masterDir, GetBuildType(BuildOutput.Value.Flavor), forbiddenLines);
        }

        private const string CodegenTargetsFileName = "CodegenTargets.txt";

        private static readonly Lazy<Dictionary<string, string>> CodegenTargets =
            new Lazy<Dictionary<string, string>>(LoadCodegenTargets);

        private static readonly Lazy<BuildOutputLocation> BuildOutput =
            new Lazy<BuildOutputLocation>(() =>
            {
                BuildOutputLocation location = FindBuildOutput();
                Assert.IsNotNull(location,
                    $"Cannot locate BuildOutput above '{TestBinDir}'; the codegen tests need a built enlistment.");
                return location;
            });

        /// <summary>
        /// Where the regression projects' codegen is, for the flavor this test assembly belongs to.
        /// It is derived from the test assembly's own path rather than from the build environment,
        /// which is not set under every test runner. Codegen always lives under BuildOutput\obj, even
        /// when the test assembly itself was binplaced to BuildOutput\bin.
        /// </summary>
        private static readonly Lazy<string> CodegenRoot = new Lazy<string>(() =>
            Path.Combine(BuildOutput.Value.BuildOutputDir, "obj", BuildOutput.Value.Flavor));

        /// <summary>
        /// The masters in the enlistment are preferred, so that a copynewmasters.cmd run takes effect
        /// without rebuilding this project. The copy staged next to the test assembly is the fallback,
        /// and is what a test payload on another machine has.
        /// </summary>
        private static readonly Lazy<string> MastersRoot = new Lazy<string>(() =>
            Path.Combine(
                FindInEnlistmentOrNextToTests(@"src\XamlCompiler\TestMasters", "TestMasters", Directory.Exists),
                "RegressionProjects"));

        private static Dictionary<string, string> LoadCodegenTargets()
        {
            string targetsFile = FindInEnlistmentOrNextToTests(
                @"src\XamlCompiler\Tests\UnitTests\" + CodegenTargetsFileName, CodegenTargetsFileName, File.Exists);

            var targets = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            foreach (string rawLine in File.ReadAllLines(targetsFile))
            {
                string line = rawLine.Trim();
                if (line.Length == 0 || line.StartsWith("#"))
                {
                    continue;
                }

                int separator = line.IndexOf('|');
                Assert.AreNotEqual(-1, separator, $"Malformed line in '{targetsFile}': '{rawLine}'");
                targets[NormalizePath(line.Substring(0, separator))] = NormalizePath(line.Substring(separator + 1));
            }

            return targets;
        }

        private static string FindInEnlistmentOrNextToTests(string enlistmentRelativePath, string localName, Func<string, bool> exists)
        {
            BuildOutputLocation location = FindBuildOutput();
            if (location != null)
            {
                string enlisted = Path.Combine(location.EnlistmentRoot, enlistmentRelativePath);
                if (exists(enlisted))
                {
                    return enlisted;
                }
            }

            string staged = Path.Combine(TestBinDir, localName);
            Assert.IsTrue(exists(staged),
                $"Cannot find '{enlistmentRelativePath}' in the enlistment, nor '{localName}' next to the test assembly.");
            return staged;
        }

        private sealed class BuildOutputLocation
        {
            public string EnlistmentRoot { get; set; }
            public string BuildOutputDir { get; set; }
            public string Flavor { get; set; }
        }

        private static BuildOutputLocation FindBuildOutput()
        {
            var directory = new DirectoryInfo(TestBinDir);
            while (directory != null)
            {
                DirectoryInfo parent = directory.Parent;
                if (parent != null && parent.Parent != null &&
                    string.Equals(parent.Parent.Name, "BuildOutput", StringComparison.OrdinalIgnoreCase) &&
                    (string.Equals(parent.Name, "obj", StringComparison.OrdinalIgnoreCase) ||
                     string.Equals(parent.Name, "bin", StringComparison.OrdinalIgnoreCase)))
                {
                    return new BuildOutputLocation
                    {
                        EnlistmentRoot = parent.Parent.Parent.FullName,
                        BuildOutputDir = parent.Parent.FullName,
                        Flavor = directory.Name,
                    };
                }

                directory = parent;
            }

            return null;
        }

        private static string TestBinDir
        {
            get { return Path.GetDirectoryName(Assembly.GetExecutingAssembly().Location); }
        }

        private static string NormalizePath(string path)
        {
            return path.Trim().Replace('/', '\\').Trim('\\');
        }

        private static string GetBuildType(string flavor)
        {
            string buildType = flavor.Length >= 3 ? flavor.Substring(flavor.Length - 3) : string.Empty;
            Assert.IsTrue(
                string.Equals(buildType, "chk", StringComparison.OrdinalIgnoreCase) ||
                string.Equals(buildType, "fre", StringComparison.OrdinalIgnoreCase),
                $"Build output flavor '{flavor}' does not end in chk or fre.");
            return buildType.ToLowerInvariant();
        }

        private static bool IsException(string line)
        {
            // Lines that legitimately differ from their master, because they carry a checksum or a
            // tool version. tools\fixmasters\fixmasters.cs truncates the same set when a master is
            // taken, so the two must be kept in agreement.
            if (line.StartsWith("#pragma checksum \"") ||
                line.StartsWith("#ExternalChecksum(\"") ||
                line.StartsWith("// WARNING: Please don't edit this file"))
            {
                return true;
            }
            return false;
        }

        //
        // Basic Tests
        //

        [TestMethod]
        public void Codegen_BasicCppWinRT()
        {
            DiffCodegen(@"Basic\CppWinRT\Simple\generated");
        }

        [TestMethod]
        public void Codegen_BasicCS()
        {
            DiffCodegen(@"Basic\CSharp\Simple\generated");
        }

        [TestMethod]
        public void Codegen_EventHandlingCppWinRT()
        {
            DiffCodegen(@"Basic\CppWinRT\EventHandling_968976\generated");
        }

        [TestMethod]
        public void Codegen_NonStandardCppWinRT()
        {
            DiffCodegen(@"NonStandard\NonStandardCppWinRT\NonStandardCppWinRT\generated");
        }

        //
        // References Tests
        //

        [TestMethod]
        public void Codegen_References_CSExe()
        {
            DiffCodegen(@"Basic\References\CSharpExe\generated");
        }

        [TestMethod]
        public void Codegen_References_CSLib()
        {
            DiffCodegen(@"Basic\References\CSharpLib\generated");
        }

        [TestMethod]
        public void Codegen_References_CSWinRT()
        {
            DiffCodegen(@"Basic\References\CSharpWinrtComponent\generated");
        }

        [TestMethod]
        public void Codegen_References_CppWinRTExe()
        {
            DiffCodegen(@"Basic\References\CppWinRTExe\generated");
        }

        [TestMethod]
        public void Codegen_References_CppWinRTComponent()
        {
            DiffCodegen(@"Basic\References\CppWinRTComponent\generated");
        }

        //
        // BindTestbed Tests
        //

        [TestMethod]
        public void Codegen_BindtestbedCS()
        {
            DiffCodegen(@"Features\CompiledBinding\BindTestbedCS\generated");
        }

        [TestMethod]
        public void Codegen_BindtestbedCppWinRT()
        {
            DiffCodegen(@"Features\CompiledBinding\BindTestbedCppWinRT\generated");
        }

        [TestMethod]
        public void Codegen_BindTestbedCppWinRTIncremental()
        {
            DiffCodegen(@"Features\CompiledBinding\BindTestbedCppWinRT\Incremental\generated");
        }

        [TestMethod]
        public void Codegen_BindPhasingTestbedCppWinRT()
        {
            DiffCodegen(@"Features\BindPhasingTestBedCppWinRT\BindPhasingTestBedCppWinRT\generated");
        }

        //
        // DeferLoadStrategy Tests
        //

        [TestMethod]
        public void Codegen_DeferLoadStrategyCS()
        {
            DiffCodegen(@"Features\DeferLoadStrategy\CSharp\generated");
        }

        [TestMethod]
        public void Codegen_DeferLoadStrategyCppWinRT()
        {
            DiffCodegen(@"Features\DeferLoadStrategy\CppWinRT\generated");
        }

        [TestMethod]
        public void Codegen_MetadataTestbedCppWinRT()
        {
            DiffCodegen(@"Features\Metadata\MetadataTestbedCppWinRT\generated");
        }

        [TestMethod]
        public void Codegen_MetadataTestbedCppWinRTIncremental()
        {
            DiffCodegen(@"Features\Metadata\MetadataTestbedCppWinRT\Incremental\generated");
        }

        [TestMethod]
        public void Metadata_ArrayPropertiesCppWinRT()
        {
            RunArrayMetadataTests("MetadataTestbedCppWinRT");
        }

        [TestMethod]
        public void Metadata_ArrayPropertiesCppWinRTIncremental()
        {
            RunArrayMetadataTests("MetadataTestbedCppWinRTIncremental");
        }

        [TestMethod]
        public void Bindings_TwoWayStructFieldsCppWinRT()
        {
            RunStructBindingTests("BindTestbedCppWinRT");
        }

        [TestMethod]
        public void Bindings_TwoWayStructFieldsCppWinRTIncremental()
        {
            RunStructBindingTests("BindTestbedCppWinRTIncremental");
        }

        [TestMethod]
        public void Bindings_TwoWayStructMembersCSharp()
        {
            string executable = Path.Combine(CodegenRoot.Value,
                @"CompilerTests\Features\CompiledBinding\BindTestbedCS\BindTestbedCS\BindTestbedCS.exe");
            RunNativeTests(executable, "--test-struct-bindings", "C# two-way struct binding tests passed.");
        }

        private static void RunStructBindingTests(string projectName)
        {
            string executable = Path.Combine(CodegenRoot.Value,
                @"CompilerTests\Features\CompiledBinding\BindTestbedCppWinRT", projectName, "BindTestbed.exe");
            RunNativeTests(executable, "--test-struct-bindings", "Two-way struct binding tests passed.");
        }

        private static void RunArrayMetadataTests(string projectName)
        {
            string executable = Path.Combine(CodegenRoot.Value,
                @"CompilerTests\Features\Metadata\MetadataTestbedCppWinRT", projectName, "MetadataTestbedCppWinRT.exe");
            RunNativeTests(executable, "--test-array-metadata", "Array metadata tests passed.");
        }

        [TestMethod]
        public void NativeTestRuntime_UsesPayloadAndRejectsMissingFiles()
        {
            string root = Path.Combine(Path.GetTempPath(), "XamlCompilerNativeRuntime-" + Guid.NewGuid().ToString("N"));
            string[] files =
            {
                "runtime.version",
                @"host\fxr\8.0.28\hostfxr.dll",
                @"shared\Microsoft.NETCore.App\8.0.28\hostpolicy.dll",
                @"shared\Microsoft.NETCore.App\8.0.28\coreclr.dll",
                @"shared\Microsoft.NETCore.App\8.0.28\System.Private.CoreLib.dll",
                @"shared\Microsoft.NETCore.App\8.0.28\Microsoft.NETCore.App.deps.json",
            };
            try
            {
                foreach (string file in files)
                {
                    string path = Path.Combine(root, file);
                    Directory.CreateDirectory(Path.GetDirectoryName(path));
                    File.WriteAllText(path, file == "runtime.version" ? "8.0.28" : "");
                }

                var startInfo = new ProcessStartInfo();
                startInfo.EnvironmentVariables["DOTNET_ROOT"] = "inherited-build-runtime";
                startInfo.EnvironmentVariables["DOTNET_ROOT_X64"] = "inherited-architecture-runtime";
                ConfigureNativeTestRuntime(startInfo, root);
                Assert.AreEqual(root, startInfo.EnvironmentVariables["DOTNET_ROOT"]);
                Assert.IsFalse(startInfo.EnvironmentVariables.ContainsKey("DOTNET_ROOT_X64"));

                foreach (string file in files)
                {
                    string path = Path.Combine(root, file);
                    File.Delete(path);
                    bool failed = false;
                    try
                    {
                        ConfigureNativeTestRuntime(startInfo, root);
                    }
                    catch (AssertFailedException exception)
                    {
                        StringAssert.Contains(exception.Message, path);
                        failed = true;
                    }
                    Assert.IsTrue(failed, $"An incomplete runtime must fail before launching: {path}");
                    File.WriteAllText(path, file == "runtime.version" ? "8.0.28" : "");
                }
            }
            finally
            {
                if (Directory.Exists(root))
                {
                    Directory.Delete(root, true);
                }
            }
        }

        private static void ConfigureNativeTestRuntime(ProcessStartInfo startInfo, string runtimeRoot)
        {
            string versionFile = Path.Combine(runtimeRoot, "runtime.version");
            Assert.IsTrue(File.Exists(versionFile),
                $"Private .NET test runtime is missing: {versionFile}. Rebuild XamlCompilerUnitTests.csproj.");
            Version version;
            Assert.IsTrue(Version.TryParse(File.ReadAllText(versionFile).Trim(), out version),
                $"Private .NET test runtime version is invalid: {versionFile}.");
            string frameworkRoot = Path.Combine(runtimeRoot, @"shared\Microsoft.NETCore.App", version.ToString());
            foreach (string file in new[]
            {
                Path.Combine(runtimeRoot, @"host\fxr", version.ToString(), "hostfxr.dll"),
                Path.Combine(frameworkRoot, "hostpolicy.dll"),
                Path.Combine(frameworkRoot, "coreclr.dll"),
                Path.Combine(frameworkRoot, "System.Private.CoreLib.dll"),
                Path.Combine(frameworkRoot, "Microsoft.NETCore.App.deps.json"),
            })
            {
                Assert.IsTrue(File.Exists(file),
                    $"Private .NET test runtime is incomplete: {file}. Rebuild XamlCompilerUnitTests.csproj.");
            }

            foreach (string variable in new[] { "DOTNET_ROOT", "DOTNET_ROOT_X64", "DOTNET_ROOT_X86", "DOTNET_ROOT_ARM64", "DOTNET_ROOT(x86)" })
            {
                startInfo.EnvironmentVariables.Remove(variable);
            }
            startInfo.EnvironmentVariables["DOTNET_ROOT"] = runtimeRoot;
            startInfo.EnvironmentVariables["DOTNET_MULTILEVEL_LOOKUP"] = "0";
        }

        private static void RunNativeTests(string executable, string arguments, string successMessage)
        {
            Assert.IsTrue(File.Exists(executable), $"Build the native regression project before running this test: {executable}");

            var startInfo = new ProcessStartInfo(executable, arguments)
            {
                WorkingDirectory = Path.GetDirectoryName(executable),
                UseShellExecute = false,
                CreateNoWindow = true,
                RedirectStandardOutput = true,
                RedirectStandardError = true,
            };
            ConfigureNativeTestRuntime(startInfo, Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "TestDotNet"));

            using (var process = Process.Start(startInfo))
            {
                var output = process.StandardOutput.ReadToEndAsync();
                var error = process.StandardError.ReadToEndAsync();
                if (!process.WaitForExit(60000))
                {
                    process.Kill();
                    process.WaitForExit();
                    Assert.Fail($"{executable} {arguments} timed out.\n{output.Result}\n{error.Result}");
                }
                Assert.AreEqual(0, process.ExitCode, $"{executable} {arguments}\n{output.Result}\n{error.Result}");
                StringAssert.Contains(output.Result, successMessage);
            }
        }

        [TestMethod]
        public void Codegen_ReduceProviderLoading_ConsumerCS()
        {
            DiffCodegen(@"Features\ReduceProviderLoading\ConsumerProvider\ConsumerCs\generated");
        }

        [TestMethod]
        public void Codegen_ReduceProviderLoading_ProviderCS()
        {
            DiffCodegen(@"Features\ReduceProviderLoading\ConsumerProvider\ProviderCs\generated");
        }

        [TestMethod]
        public void Codegen_ReduceProviderLoading_ProviderCppWinRT()
        {
            DiffCodegen(@"Features\ReduceProviderLoading\ConsumerProvider\ProviderCppWinRT\generated");
        }

        [TestMethod]
        public void Codegen_ReduceProviderLoading_ConsumerCppWinRT()
        {
            DiffCodegen(@"Features\ReduceProviderLoading\ConsumerProvider\ConsumerCppWinRT\generated");
        }

        [TestMethod]
        public void Codegen_MultipleViewsCppWinRT()
        {
            DiffCodegen(@"Features\MultiXamlFiles\MultipleViewsTestbedCppWinRT\generated");
        }

        [TestMethod]
        public void Codegen_MultipleViewsCS()
        {
            DiffCodegen(@"Features\MultiXamlFiles\MultipleViewsTestbed\generated");
        }

        [TestMethod]
        public void Codegen_ConditionalControls()
        {
            DiffCodegen(@"Features\Conditionals\ConditionalControls\generated");
        }

        [TestMethod]
        public void Codegen_ConditionalsModel()
        {
            DiffCodegen(@"Features\Conditionals\ConditionalsModel\generated");
        }

        [TestMethod]
        public void Codegen_ConditionalsCS()
        {
            DiffCodegen(@"Features\Conditionals\ConditionalsCS\generated");
        }

        [TestMethod]
        public void Codegen_ConditionalsCppWinRT()
        {
            DiffCodegen(@"Features\Conditionals\ConditionalsCppWinRT\generated");
        }

        [TestMethod]
        public void Codegen_MarkupExtensionsCppWinRT()
        {
            DiffCodegen(@"Features\MarkupExtensions\MarkupExtensionsCppWinRT\generated");
        }

        [TestMethod]
        public void Codegen_MarkupExtensionsCS()
        {
            DiffCodegen(@"Features\MarkupExtensions\MarkupExtensionsCS\generated");
        }
    }
}
