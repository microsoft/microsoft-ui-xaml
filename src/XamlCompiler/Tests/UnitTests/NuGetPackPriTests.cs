// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using Microsoft.VisualStudio.TestTools.UnitTesting;
using System;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Security;
using System.Text;
using System.Text.Json;
using System.Threading.Tasks;

namespace UnitTests
{
    // Runs the NuGet pack build-output step for a .NET WinUI class library against the shipped
    // Microsoft.WinUI.NET.Markup.Compiler.targets (#10794). The library's .pri maps
    // ms-appx:///<Library>/... to its XAML; without it in the package, an app that consumes the
    // package can't find the library's Generic.xaml styles or ResourceDictionaries.
    //
    // The surrounding targets are copied in the order a real project imports them:
    // - GetPriOutputs from Microsoft.Windows.SDK.BuildTools.MSIX.Pri.targets: with EnableMsixTooling=true,
    //   IncludeProjectPriFile is set only inside this build-time target.
    // - _GetBuildOutputFilesWithTfm and _AddPriFileToPackBuildOutput from NuGet.Build.Tasks.Pack.targets.
    // The project is built out of process with 'dotnet msbuild' (the SDK init.cmd puts in DOTNET_ROOT), like a real pack.
    [TestClass]
    public class NuGetPackPriTests
    {
        private sealed class PackItem
        {
            public string FullPath { get; set; }
            public string TargetPath { get; set; }
            public string FinalOutputPath { get; set; }
        }

        private static string TargetsPath
        {
            get
            {
                string dir = Path.GetDirectoryName(typeof(NuGetPackPriTests).Assembly.Location);
                return Path.Combine(dir, "Targets", "Microsoft.WinUI.NET.Markup.Compiler.targets");
            }
        }

        private const string MsixPriTargets =
            "<Target Name='GetPriOutputs'>" +
            "<PropertyGroup>" +
            "<IncludeProjectPriFile Condition=\"'$(IncludeProjectPriFile)' == ''\">true</IncludeProjectPriFile>" +
            "</PropertyGroup>" +
            "</Target>";

        private const string NuGetPackTargets =
            "<PropertyGroup><IncludeContentInPack Condition=\"'$(IncludeContentInPack)'==''\">true</IncludeContentInPack>" +
            "<BuildOutputTargetFolder Condition=\"'$(BuildOutputTargetFolder)'==''\">lib</BuildOutputTargetFolder></PropertyGroup>" +
            "<Target Name='BuiltProjectOutputGroup' />" +
            "<Target Name='DocumentationProjectOutputGroup' />" +
            "<Target Name='SatelliteDllsProjectOutputGroup' />" +
            "<Target Name='_GetBuildOutputFilesWithTfm' " +
            "DependsOnTargets='BuiltProjectOutputGroup;DocumentationProjectOutputGroup;SatelliteDllsProjectOutputGroup;_AddPriFileToPackBuildOutput;$(TargetsForTfmSpecificBuildOutput)' " +
            "Returns='@(BuildOutputInPackage)'>" +
            "<ItemGroup Condition=\"'$(IncludeBuildOutput)' == 'true'\">" +
            "<BuildOutputInPackage Include='@(SatelliteDllsProjectOutputGroupOutput);@(BuiltProjectOutputGroupOutput);@(DocumentationProjectOutputGroupOutput);@(_PathToPriFile)' />" +
            "</ItemGroup>" +
            "</Target>" +
            "<Target Name='_AddPriFileToPackBuildOutput' Returns='@(_PathToPriFile)' DependsOnTargets='$(AddPriFileDependsOn)'>" +
            "<ItemGroup Condition=\"'$(IncludeProjectPriFile)' == 'true'\">" +
            "<_PathToPriFile Include='$(ProjectPriFullPath)'>" +
            "<FinalOutputPath>$(ProjectPriFullPath)</FinalOutputPath>" +
            "<TargetPath>$(ProjectPriFileName)</TargetPath>" +
            "</_PathToPriFile>" +
            "</ItemGroup>" +
            "</Target>";

        // Builds the given targets in one project instance and returns what NuGet would put in lib\<tfm>\.
        // writePri: whether the .pri is in the output folder (an earlier build made it).
        private static PackItem[] Pack(string[] targets, bool writePri, params string[] properties) =>
            PackWithProjectXml(targets, writePri, string.Empty, properties);

        // projectXml: the library's own items and targets, placed before the WinUI targets as in a project file.
        private static PackItem[] PackWithProjectXml(string[] targets, bool writePri, string projectXml, params string[] properties) =>
            PackInOutputDirectory("bin", targets, writePri, projectXml, properties);

        private static PackItem[] PackInOutputDirectory(string outputFolder, string[] targets, bool writePri, string projectXml, params string[] properties) =>
            PackCore(outputFolder, targets, writePri, projectXml, string.Empty, properties);

        // projectXmlAfterImport: items and targets imported after the WinUI targets, as from Directory.Build.targets.
        private static PackItem[] PackCore(string outputFolder, string[] targets, bool writePri, string projectXml, string projectXmlAfterImport, params string[] properties)
        {
            Assert.IsTrue(File.Exists(TargetsPath), "Targets file not found: " + TargetsPath);

            string root = Path.Combine(Path.GetTempPath(), "WinUINuGetPackPri_" + Guid.NewGuid().ToString("N"));
            string outDir = Path.Combine(root, outputFolder, "Release", "net8.0-windows10.0.19041.0");
            Directory.CreateDirectory(outDir);
            try
            {
                File.WriteAllText(Path.Combine(root, "Page1.xaml"), "<ResourceDictionary />");
                string priPath = Path.Combine(outDir, "TestLib.pri");
                if (writePri)
                {
                    File.WriteAllText(priPath, "pri");
                }

                string propertyXml = string.Concat(properties.Select(p =>
                {
                    string[] parts = p.Split(new[] { '=' }, 2);
                    return string.Format("<{0}>{1}</{0}>", parts[0], SecurityElement.Escape(parts[1]));
                }));

                string fullProjectXml =
                    "<Project xmlns='http://schemas.microsoft.com/developer/msbuild/2003'>" +
                    "<PropertyGroup>" +
                    "<UsingMicrosoftNETSdk>true</UsingMicrosoftNETSdk>" +
                    "<OutputType>Library</OutputType>" +
                    "<AssemblyName>TestLib</AssemblyName>" +
                    "<EnableMsixTooling>true</EnableMsixTooling>" +
                    "<IncludeBuildOutput>true</IncludeBuildOutput>" +
                    "<TargetDir>" + SecurityElement.Escape(outDir) + "\\</TargetDir>" +
                    "<ProjectPriFileName>TestLib.pri</ProjectPriFileName>" +
                    "<ProjectPriFullPath>" + SecurityElement.Escape(priPath) + "</ProjectPriFullPath>" +
                    propertyXml +
                    "</PropertyGroup>" +
                    "<ItemGroup><Page Include='Page1.xaml' /></ItemGroup>" +
                    projectXml +
                    MsixPriTargets +
                    "<Import Project='" + SecurityElement.Escape(TargetsPath) + "' />" +
                    projectXmlAfterImport +
                    NuGetPackTargets +
                    "</Project>";

                string projectPath = Path.Combine(root, "TestLib.csproj");
                File.WriteAllText(projectPath, fullProjectXml);

                return RunMSBuild(projectPath, targets);            }
            finally
            {
                Directory.Delete(root, recursive: true);
            }
        }

        private static string DotNetPath
        {
            get
            {
                string root = Environment.GetEnvironmentVariable("DOTNET_ROOT");
                string fromRoot = string.IsNullOrEmpty(root) ? null : Path.Combine(root, "dotnet.exe");
                return fromRoot != null && File.Exists(fromRoot) ? fromRoot : "dotnet";
            }
        }

        private const int MSBuildTimeoutMilliseconds = 120000;

        // Builds the targets in one out-of-process MSBuild run and returns the BuildOutputInPackage items it produced.
        private static PackItem[] RunMSBuild(string projectPath, string[] targets)
        {
            var psi = new ProcessStartInfo(DotNetPath)
            {
                WorkingDirectory = Path.GetDirectoryName(projectPath),
                RedirectStandardOutput = true,
                RedirectStandardError = true,
                UseShellExecute = false,
                CreateNoWindow = true
            };
            foreach (string argument in new[] { "msbuild", projectPath, "-nologo", "-nodeReuse:false", "-t:" + string.Join(";", targets), "-getItem:BuildOutputInPackage" })
            {
                psi.ArgumentList.Add(argument);
            }
            using (Process process = Process.Start(psi))
            {
                Assert.IsNotNull(process, "Failed to start " + psi.FileName);
                // Read both streams asynchronously so a stalled MSBuild can't block the test before the timeout applies.
                Task<string> stdoutTask = process.StandardOutput.ReadToEndAsync();
                Task<string> stderrTask = process.StandardError.ReadToEndAsync();
                var timer = Stopwatch.StartNew();
                bool exited = process.WaitForExit(MSBuildTimeoutMilliseconds);
                int remaining = Math.Max(0, MSBuildTimeoutMilliseconds - (int)timer.ElapsedMilliseconds);
                if (!exited || !Task.WaitAll(new Task[] { stdoutTask, stderrTask }, remaining))
                {
                    try
                    {
                        process.Kill(entireProcessTree: true);
                    }
                    catch (Exception e) when (e is InvalidOperationException || e is System.ComponentModel.Win32Exception)
                    {
                    }
                    Assert.Fail("MSBuild didn't finish within " + MSBuildTimeoutMilliseconds / 1000 + " seconds.");
                }
                string stdout = stdoutTask.Result;
                Assert.AreEqual(0, process.ExitCode, "MSBuild failed:" + Environment.NewLine + stdout + stderrTask.Result);

                using (JsonDocument json = JsonDocument.Parse(stdout))
                {
                    if (!json.RootElement.TryGetProperty("Items", out JsonElement itemLists) ||
                        !itemLists.TryGetProperty("BuildOutputInPackage", out JsonElement items))
                    {
                        return Array.Empty<PackItem>();
                    }
                    return items.EnumerateArray().Select(i => new PackItem
                    {
                        FullPath = Metadata(i, "FullPath"),
                        TargetPath = Metadata(i, "TargetPath"),
                        FinalOutputPath = Metadata(i, "FinalOutputPath")
                    }).ToArray();
                }
            }
        }

        private static string Metadata(JsonElement item, string name) =>
            item.TryGetProperty(name, out JsonElement value) ? value.GetString() : string.Empty;
        private static PackItem[] PriItems(PackItem[] items) =>
            items.Where(i => string.Equals(Path.GetExtension(i.FullPath), ".pri", StringComparison.OrdinalIgnoreCase)).ToArray();

        // The XAML page the WinUI targets add to the package: proves the pack step ran with the WinUI targets.
        private static void AssertXamlPagePacked(PackItem[] items)
        {
            Assert.AreEqual(1, items.Count(i => i.TargetPath == @"TestLib\Page1.xaml"),
                "The WinUI targets should add the library's .xaml page. Items: " + string.Join("; ", items.Select(i => i.TargetPath)));
        }

        // dotnet build, then dotnet pack --no-build: only the pack targets run, so GetPriOutputs never sets IncludeProjectPriFile.
        [TestMethod]
        public void PackNoBuild_MsixToolingLibrary_PacksPri()
        {
            PackItem[] items = Pack(new[] { "_GetBuildOutputFilesWithTfm" }, writePri: true);

            AssertXamlPagePacked(items);
            PackItem[] pri = PriItems(items);
            Assert.AreEqual(1, pri.Length, "The library's .pri must be packed next to its .xaml. Items: " + string.Join("; ", items.Select(i => i.TargetPath)));
            Assert.AreEqual("TestLib.pri", pri[0].TargetPath);
            // GenerateNuspec lists %(FinalOutputPath) of the build output as pack inputs, so a rebuilt .pri repacks.
            Assert.AreEqual(pri[0].FullPath, pri[0].FinalOutputPath, true);
        }

        [TestMethod]
        public void PackNoBuild_ApostropheInOutputDirectory_PacksPri()
        {
            PackItem[] items = PackInOutputDirectory("O'Brien Builds", new[] { "_GetBuildOutputFilesWithTfm" }, writePri: true, projectXml: string.Empty);

            AssertXamlPagePacked(items);
            PackItem[] pri = PriItems(items);
            Assert.AreEqual(1, pri.Length, "An apostrophe in the output directory must not hide the built PRI.");
            StringAssert.Contains(pri[0].FullPath, @"\O'Brien Builds\");
            Assert.AreEqual(pri[0].FullPath, pri[0].FinalOutputPath, true);
            Assert.AreEqual("TestLib.pri", pri[0].TargetPath);
        }

        [TestMethod]
        public void PackNoBuild_SemicolonInOutputDirectory_PacksIntactPriPath()
        {
            // MSBuild requires a literal semicolon in an item path to be escaped as %3B.
            PackItem[] items = PackInOutputDirectory("Artifacts;Release", new[] { "_GetBuildOutputFilesWithTfm" },
                writePri: true, projectXml: string.Empty,
                @"TargetDir=$(MSBuildProjectDirectory)\Artifacts%3BRelease\Release\net8.0-windows10.0.19041.0\",
                @"ProjectPriFullPath=$(TargetDir)TestLib.pri");

            AssertXamlPagePacked(items);
            PackItem[] pri = PriItems(items);
            Assert.AreEqual(1, pri.Length, "A semicolon in the output folder must not drop the built PRI.");
            StringAssert.EndsWith(pri[0].FullPath, @"\Artifacts;Release\Release\net8.0-windows10.0.19041.0\TestLib.pri",
                "NuGet must receive the complete PRI source path, not the fragment after the semicolon.");
            Assert.AreEqual(pri[0].FullPath, pri[0].FinalOutputPath, true);
            Assert.AreEqual("TestLib.pri", pri[0].TargetPath);
        }

        [TestMethod]
        public void PackNoBuild_CustomPriFileName_PreservesSourceAndPackageName()
        {
            const string packageName = "Bibliothèque partagée.pri";
            PackItem[] items = Pack(new[] { "_GetBuildOutputFilesWithTfm" }, writePri: true,
                "ProjectPriFileName=" + packageName);

            AssertXamlPagePacked(items);
            PackItem[] pri = PriItems(items);
            Assert.AreEqual(1, pri.Length, "Renaming the packaged PRI must not drop the built TestLib.pri.");
            Assert.AreEqual("TestLib.pri", Path.GetFileName(pri[0].FullPath));
            Assert.AreEqual(pri[0].FullPath, pri[0].FinalOutputPath, true);
            Assert.AreEqual(packageName, pri[0].TargetPath);
        }

        // dotnet pack with the build in the same run: GetPriOutputs already sets IncludeProjectPriFile, and the .pri is packed once.
        [TestMethod]
        public void PackWithBuild_MsixToolingLibrary_PacksPriOnce()
        {
            PackItem[] items = Pack(new[] { "GetPriOutputs", "_GetBuildOutputFilesWithTfm" }, writePri: true);

            AssertXamlPagePacked(items);
            PackItem[] pri = PriItems(items);
            Assert.AreEqual(1, pri.Length, "Items: " + string.Join("; ", items.Select(i => i.TargetPath)));
            Assert.AreEqual("TestLib.pri", pri[0].TargetPath);
        }

        // An app packed with MSIX tooling keeps main's pack output: no .pri. The same app with GetPriOutputs run packs one,
        // which shows the .pri was there to pack.
        [TestMethod]
        public void PackNoBuild_MsixToolingApp_DoesNotPackPri()
        {
            PackItem[] noBuild = Pack(new[] { "_GetBuildOutputFilesWithTfm" }, writePri: true, "OutputType=WinExe");
            PackItem[] withBuild = Pack(new[] { "GetPriOutputs", "_GetBuildOutputFilesWithTfm" }, writePri: true, "OutputType=WinExe");

            Assert.AreEqual(1, PriItems(withBuild).Length, "Positive control: the app's .pri is packed when GetPriOutputs ran.");
            Assert.AreEqual(0, PriItems(noBuild).Length, "Items: " + string.Join("; ", noBuild.Select(i => i.TargetPath)));
        }
        // A multi-targeted library can turn off build output for one framework; that framework then packs nothing, as on main.
        [TestMethod]
        public void PackNoBuild_IncludeBuildOutputFalse_PacksNothing()
        {
            PackItem[] items = Pack(new[] { "_GetBuildOutputFilesWithTfm" }, writePri: true, "IncludeBuildOutput=false");

            Assert.AreEqual(0, items.Length, "Items: " + string.Join("; ", items.Select(i => i.TargetPath)));
        }

        // A library that already adds its .pri itself (a workaround for this bug) still gets it once.
        [TestMethod]
        public void PackNoBuild_LibraryAddsItsOwnPri_PacksPriOnce()
        {
            const string ownPri =
                "<PropertyGroup><TargetsForTfmSpecificBuildOutput>$(TargetsForTfmSpecificBuildOutput);AddOwnPri</TargetsForTfmSpecificBuildOutput></PropertyGroup>" +
                "<Target Name='AddOwnPri'><ItemGroup><BuildOutputInPackage Include='$(ProjectPriFullPath)' TargetPath='$(ProjectPriFileName)' /></ItemGroup></Target>";
            PackItem[] items = PackWithProjectXml(new[] { "_GetBuildOutputFilesWithTfm" }, writePri: true, ownPri);

            AssertXamlPagePacked(items);
            Assert.AreEqual(1, PriItems(items).Length, "Items: " + string.Join("; ", items.Select(i => i.TargetPath)));
        }

        // Same when the library adds its .pri to one of the output groups that NuGet's _GetBuildOutputFilesWithTfm reads. NuGet's
        // package path for build output is TargetPath, or the file name when TargetPath isn't set.
        [DataTestMethod]
        [DataRow("BuiltProjectOutputGroup", "")]
        [DataRow("BuiltProjectOutputGroup", "TargetPath='$(ProjectPriFileName)'")]
        [DataRow("DocumentationProjectOutputGroup", "")]
        [DataRow("SatelliteDllsProjectOutputGroup", "")]
        public void PackNoBuild_LibraryAddsItsOwnPriToOutputGroup_PacksPriOnce(string group, string metadata)
        {
            string ownPri =
                "<Target Name='AddOwnPri' AfterTargets='" + group + "'><ItemGroup><" + group + "Output Include='$(ProjectPriFullPath)' " +
                metadata + " /></ItemGroup></Target>";
            PackItem[] items = PackWithProjectXml(new[] { "_GetBuildOutputFilesWithTfm" }, writePri: true, ownPri);

            AssertXamlPagePacked(items);
            Assert.AreEqual(1, PriItems(items).Length, "The project already packs the .pri through " + group + "Output. Items: " +
                string.Join("; ", items.Select(i => i.TargetPath)));
        }

        // An output-group .pri at another package path (a subfolder) leaves lib/<tfm>/TestLib.pri free, so the library's .pri
        // is still packed there.
        [TestMethod]
        public void PackNoBuild_OutputGroupPriAtOtherTargetPath_StillPacksPri()
        {
            const string ownPri =
                "<Target Name='AddOwnPri' AfterTargets='BuiltProjectOutputGroup'><ItemGroup><BuiltProjectOutputGroupOutput " +
                "Include='$(ProjectPriFullPath)' TargetPath='sub\\$(ProjectPriFileName)' /></ItemGroup></Target>";
            PackItem[] items = PackWithProjectXml(new[] { "_GetBuildOutputFilesWithTfm" }, writePri: true, ownPri);

            AssertXamlPagePacked(items);
            Assert.AreEqual(1, items.Count(i => i.TargetPath == "TestLib.pri"), "Items: " + string.Join("; ", items.Select(i => i.TargetPath)));
            Assert.AreEqual(1, items.Count(i => i.TargetPath == @"sub\TestLib.pri"), "Items: " + string.Join("; ", items.Select(i => i.TargetPath)));
        }

        // With loose .xbf files (DisableEmbeddedXbf=true) the .pri points at .xbf files the package doesn't have, and an app
        // that references it fails to build. Keep main's pack output for this case.
        [TestMethod]
        public void PackNoBuild_LooseXbf_DoesNotPackPri()
        {
            PackItem[] items = Pack(new[] { "_GetBuildOutputFilesWithTfm" }, writePri: true, "DisableEmbeddedXbf=true");

            AssertXamlPagePacked(items);
            Assert.AreEqual(0, PriItems(items).Length);
        }
        // Same, with the library's target imported after the WinUI targets (Directory.Build.targets), so it runs later.
        [TestMethod]
        public void PackNoBuild_LibraryAddsItsOwnPriAfterWinUITargets_PacksPriOnce()
        {
            const string ownPri =
                "<PropertyGroup><TargetsForTfmSpecificBuildOutput>$(TargetsForTfmSpecificBuildOutput);AddOwnPri</TargetsForTfmSpecificBuildOutput></PropertyGroup>" +
                "<Target Name='AddOwnPri'><ItemGroup><BuildOutputInPackage Include='$(ProjectPriFullPath)' TargetPath='$(ProjectPriFileName)' /></ItemGroup></Target>";
            PackItem[] items = PackCore("bin", new[] { "_GetBuildOutputFilesWithTfm" }, true, string.Empty, ownPri);

            AssertXamlPagePacked(items);
            Assert.AreEqual(1, PriItems(items).Length, "Items: " + string.Join("; ", items.Select(i => i.TargetPath)));
        }

        // A library that already packs its .pri through an item (the reporter's workaround) keeps main's package: NuGet
        // would warn NU5118 about a second copy at the same package path, an error with TreatWarningsAsErrors.
        [TestMethod]
        public void PackNoBuild_LibraryPacksPriAsNoneItem_DoesNotAddAnother()
        {
            const string ownPri = "<ItemGroup><None Include='$(TargetDir)TestLib.pri' Pack='True' PackagePath='lib/net8.0-windows10.0.19041/' /></ItemGroup>";
            PackItem[] items = PackWithProjectXml(new[] { "_GetBuildOutputFilesWithTfm" }, writePri: true, ownPri);

            AssertXamlPagePacked(items);
            Assert.AreEqual(0, PriItems(items).Length, "Items: " + string.Join("; ", items.Select(i => i.TargetPath)));
        }

        [TestMethod]
        public void PackNoBuild_PriPathWithParentSegment_DoesNotDuplicateNoneItem()
        {
            const string ownPri = "<ItemGroup><None Include='$(TargetDir)TestLib.pri' Pack='true' PackagePath='lib/net8.0-windows10.0.19041/' /></ItemGroup>";
            const string path = @"ProjectPriFullPath=$(TargetDir)..\net8.0-windows10.0.19041.0\TestLib.pri";
            PackItem[] items = PackWithProjectXml(new[] { "_GetBuildOutputFilesWithTfm" }, writePri: true, ownPri, path);

            AssertXamlPagePacked(items);
            Assert.AreEqual(0, PriItems(items).Length, "A parent segment must not cause a second copy of the PRI already packed by None.");
        }

        // Same for a Content item, which NuGet packs unless Pack is false.
        [TestMethod]
        public void PackNoBuild_LibraryPacksPriAsContentItem_DoesNotAddAnother()
        {
            const string ownPri = "<ItemGroup><Content Include='$(TargetDir)TestLib.pri' PackagePath='lib/net8.0-windows10.0.19041/' /></ItemGroup>";
            PackItem[] items = PackWithProjectXml(new[] { "_GetBuildOutputFilesWithTfm" }, writePri: true, ownPri);

            AssertXamlPagePacked(items);
            Assert.AreEqual(0, PriItems(items).Length, "Items: " + string.Join("; ", items.Select(i => i.TargetPath)));
        }

        [TestMethod]
        public void PackNoBuild_ContentPackUppercaseFalse_PacksPriAsBuildOutput()
        {
            const string content =
                "<ItemGroup><Content Include='$(ProjectPriFullPath)' Pack='FALSE' CopyToPublishDirectory='PreserveNewest' /></ItemGroup>";
            PackItem[] items = PackWithProjectXml(new[] { "_GetBuildOutputFilesWithTfm" }, writePri: true, content);

            AssertXamlPagePacked(items);
            PackItem[] pri = PriItems(items);
            Assert.AreEqual(1, pri.Length, "Publish-only content with Pack=FALSE must not suppress the PRI beside the library.");
            Assert.AreEqual("TestLib.pri", pri[0].TargetPath);
            Assert.AreEqual(pri[0].FullPath, pri[0].FinalOutputPath, true);
        }

        // IncludeContentInPack=false skips NuGet's entire _GetPackageFiles target, including None items.
        [TestMethod]
        public void PackNoBuild_ContentPackingDisabled_PacksPriAsBuildOutput()
        {
            const string ownPri = "<ItemGroup><None Include='$(TargetDir)TestLib.pri' Pack='true' PackagePath='lib/net8.0-windows10.0.19041/' /></ItemGroup>";
            PackItem[] items = PackWithProjectXml(new[] { "_GetBuildOutputFilesWithTfm" }, writePri: true, ownPri,
                "IncludeContentInPack=false");

            AssertXamlPagePacked(items);
            PackItem[] pri = PriItems(items);
            Assert.AreEqual(1, pri.Length, "A None item ignored by NuGet must not suppress the library's PRI build output.");
            Assert.AreEqual("TestLib.pri", pri[0].TargetPath);
        }

        // A library that opts out of packing its .pri keeps it out.
        [TestMethod]
        public void PackNoBuild_IncludeProjectPriFileFalse_DoesNotPackPri()
        {
            PackItem[] items = Pack(new[] { "_GetBuildOutputFilesWithTfm" }, writePri: true, "IncludeProjectPriFile=false");

            AssertXamlPagePacked(items);
            Assert.AreEqual(0, PriItems(items).Length);
        }

        // A different file that the project packs at the .pri's package path wins, as on main; no second lib\<tfm>\TestLib.pri.
        [TestMethod]
        public void PackNoBuild_OtherFileAtPriPackagePath_PacksOneFileThere()
        {
            const string ownPri =
                "<PropertyGroup><TargetsForTfmSpecificBuildOutput>$(TargetsForTfmSpecificBuildOutput);AddOwnPri</TargetsForTfmSpecificBuildOutput></PropertyGroup>" +
                "<Target Name='AddOwnPri'><ItemGroup><BuildOutputInPackage Include='$(MSBuildProjectDirectory)\\Page1.xaml' TargetPath='TestLib.pri' /></ItemGroup></Target>";
            PackItem[] items = PackWithProjectXml(new[] { "_GetBuildOutputFilesWithTfm" }, writePri: true, ownPri);

            AssertXamlPagePacked(items);
            Assert.AreEqual(1, items.Count(i => i.TargetPath == "TestLib.pri"), "Items: " + string.Join("; ", items.Select(i => i.TargetPath + " <- " + Path.GetFileName(i.FullPath))));
        }

        // The project packs the .pri to another destination (Content without PackagePath goes to content\ and contentFiles\):
        // nothing is at lib\<tfm>\TestLib.pri yet, so the library's .pri is still packed there.
        [TestMethod]
        public void PackNoBuild_SamePriPackedToContentFolder_StillPacksLibCopy()
        {
            const string ownPri = "<ItemGroup><Content Include='$(TargetDir)TestLib.pri' /></ItemGroup>";
            PackItem[] items = PackWithProjectXml(new[] { "_GetBuildOutputFilesWithTfm" }, writePri: true, ownPri);

            AssertXamlPagePacked(items);
            PackItem[] pri = PriItems(items);
            Assert.AreEqual(1, pri.Length, "Items: " + string.Join("; ", items.Select(i => i.TargetPath)));
            Assert.AreEqual("TestLib.pri", pri[0].TargetPath);
        }
        // Same with a Windows-style PackagePath.
        [TestMethod]
        public void PackNoBuild_LibraryPacksPriWithBackslashPackagePath_DoesNotAddAnother()
        {
            const string ownPri = "<ItemGroup><None Include='$(TargetDir)TestLib.pri' Pack='true' PackagePath='lib\\net8.0-windows10.0.19041\\' /></ItemGroup>";
            PackItem[] items = PackWithProjectXml(new[] { "_GetBuildOutputFilesWithTfm" }, writePri: true, ownPri);

            AssertXamlPagePacked(items);
            Assert.AreEqual(0, PriItems(items).Length, "Items: " + string.Join("; ", items.Select(i => i.TargetPath)));
        }

        // NuGet's pack task appends the file name to a PackagePath whose extension differs from the file's (here ".19041"
        // versus ".pri"), so a folder without a trailing slash is the same package path.
        [DataTestMethod]
        [DataRow("lib/net8.0-windows10.0.19041")]
        [DataRow("lib\\net8.0-windows10.0.19041")]
        [DataRow("lib/net8.0-windows10.0.19041/TestLib.pri")]
        public void PackNoBuild_LibraryPacksPriToFolderWithoutTrailingSlash_DoesNotAddAnother(string packagePath)
        {
            string ownPri = "<ItemGroup><None Include='$(TargetDir)TestLib.pri' Pack='true' PackagePath='" + packagePath + "' /></ItemGroup>";
            PackItem[] items = PackWithProjectXml(new[] { "_GetBuildOutputFilesWithTfm" }, writePri: true, ownPri);

            AssertXamlPagePacked(items);
            Assert.AreEqual(0, PriItems(items).Length, "The project already packs the .pri at lib/<tfm>/TestLib.pri. Items: " +
                string.Join("; ", items.Select(i => i.TargetPath)));
        }

        // NuGet splits PackagePath on ';' and packs the file at each destination, so a project that packs its .pri to
        // lib/<tfm>/ and somewhere else already has it at lib/<tfm>/TestLib.pri.
        [DataTestMethod]
        [DataRow("lib/net8.0-windows10.0.19041/;content/")]
        [DataRow("content/;lib/net8.0-windows10.0.19041")]
        [DataRow(" contentFiles/any/any/ ; lib\\net8.0-windows10.0.19041\\TestLib.pri ")]
        public void PackNoBuild_LibraryPacksPriToSeveralDestinations_DoesNotAddAnother(string packagePath)
        {
            string ownPri = "<ItemGroup><None Include='$(TargetDir)TestLib.pri' Pack='true' PackagePath='" + packagePath + "' /></ItemGroup>";
            PackItem[] items = PackWithProjectXml(new[] { "_GetBuildOutputFilesWithTfm" }, writePri: true, ownPri);

            AssertXamlPagePacked(items);
            Assert.AreEqual(0, PriItems(items).Length, "One of the project's destinations is lib/<tfm>/TestLib.pri. Items: " +
                string.Join("; ", items.Select(i => i.TargetPath)));
        }

        // Several destinations, none of them lib/<tfm>/: the library's .pri is still packed there.
        [TestMethod]
        public void PackNoBuild_LibraryPacksPriToSeveralOtherDestinations_StillPacksPri()
        {
            const string ownPri = "<ItemGroup><None Include='$(TargetDir)TestLib.pri' Pack='true' PackagePath='content/;tools/' /></ItemGroup>";
            PackItem[] items = PackWithProjectXml(new[] { "_GetBuildOutputFilesWithTfm" }, writePri: true, ownPri);

            AssertXamlPagePacked(items);
            PackItem[] pri = PriItems(items);
            Assert.AreEqual(1, pri.Length, "Items: " + string.Join("; ", items.Select(i => i.TargetPath)));
            Assert.AreEqual("TestLib.pri", pri[0].TargetPath);
        }

        // A PackagePath with the .pri's extension is a file name, as in NuGet: another name there doesn't take the .pri's place.
        [TestMethod]
        public void PackNoBuild_LibraryPacksPriUnderOtherFileName_StillPacksPri()
        {
            const string ownPri = "<ItemGroup><None Include='$(TargetDir)TestLib.pri' Pack='true' PackagePath='lib/net8.0-windows10.0.19041/Other.pri' /></ItemGroup>";
            PackItem[] items = PackWithProjectXml(new[] { "_GetBuildOutputFilesWithTfm" }, writePri: true, ownPri);

            AssertXamlPagePacked(items);
            PackItem[] pri = PriItems(items);
            Assert.AreEqual(1, pri.Length, "Items: " + string.Join("; ", items.Select(i => i.TargetPath)));
            Assert.AreEqual("TestLib.pri", pri[0].TargetPath);
        }
        // Build output goes to BuildOutputTargetFolder (here runtimes/win-x64/lib); a copy the project packs under lib/ is
        // at another package path, so the library's .pri is still packed beside its DLL.
        [TestMethod]
        public void PackNoBuild_RuntimeSpecificOutput_StillPacksPriBesideDll()
        {
            const string portablePri =
                "<ItemGroup><None Include='$(ProjectPriFullPath)' Pack='true' PackagePath='lib/net8.0-windows10.0.19041/' /></ItemGroup>";
            PackItem[] items = PackWithProjectXml(new[] { "_GetBuildOutputFilesWithTfm" }, writePri: true, portablePri,
                "BuildOutputTargetFolder=runtimes/win-x64/lib");

            AssertXamlPagePacked(items);
            PackItem[] pri = PriItems(items);
            Assert.AreEqual(1, pri.Length, "Items: " + string.Join("; ", items.Select(i => i.TargetPath)));
            Assert.AreEqual("TestLib.pri", pri[0].TargetPath);
        }

        // Known limit, same as main without a build: a file with the .pri's name that the project packs into another
        // framework's folder (lib/net6.0-.../) also counts as already packed, because the target framework's package folder
        // name is computed inside NuGet's pack task. This pins that behavior.
        [TestMethod]
        public void PackNoBuild_PriPackedForOtherFramework_KeepsMainOutput()
        {
            const string otherPri =
                "<ItemGroup><None Include='$(ProjectPriFullPath)' Pack='true' PackagePath='lib/net6.0-windows10.0.19041/' /></ItemGroup>";
            PackItem[] items = PackWithProjectXml(new[] { "_GetBuildOutputFilesWithTfm" }, writePri: true, otherPri);

            AssertXamlPagePacked(items);
            Assert.AreEqual(0, PriItems(items).Length);
        }
        // Every item type NuGet's _GetPackageFiles packs with Pack=true (NuGet.Build.Tasks.Pack.targets) counts as the project
        // packing the .pri itself.
        [DataTestMethod]
        [DataRow("Compile")]
        [DataRow("None")]
        [DataRow("EmbeddedResource")]
        [DataRow("ApplicationDefinition")]
        [DataRow("Page")]
        [DataRow("Resource")]
        [DataRow("SplashScreen")]
        [DataRow("DesignData")]
        [DataRow("DesignDataWithDesignTimeCreatableTypes")]
        [DataRow("CodeAnalysisDictionary")]
        [DataRow("AndroidAsset")]
        [DataRow("AndroidResource")]
        [DataRow("BundleResource")]
        public void PackNoBuild_PriPackedByProjectItemType_DoesNotAddAnother(string itemType)
        {
            string ownPri = "<ItemGroup><" + itemType + " Include='$(ProjectPriFullPath)' Pack='true' PackagePath='lib/net8.0-windows10.0.19041/' /></ItemGroup>";
            PackItem[] items = PackWithProjectXml(new[] { "_GetBuildOutputFilesWithTfm" }, writePri: true, ownPri);

            AssertXamlPagePacked(items);
            Assert.AreEqual(0, items.Count(i => i.TargetPath == "TestLib.pri"), itemType + " items: " + string.Join("; ", items.Select(i => i.TargetPath)));
        }
        [TestMethod]
        public void PackNoBuild_DesignTimeBuild_DoesNotPackPri()
        {
            PackItem[] items = Pack(new[] { "_GetBuildOutputFilesWithTfm" }, writePri: true, "DesignTimeBuild=true");

            AssertXamlPagePacked(items);
            Assert.AreEqual(0, PriItems(items).Length, "A design-time build must not pick up a .pri from an earlier build.");
        }

        [TestMethod]
        public void PackNoBuild_WithoutMsixTooling_DoesNotPackPri()
        {
            PackItem[] items = Pack(new[] { "_GetBuildOutputFilesWithTfm" }, writePri: true, "EnableMsixTooling=false");

            AssertXamlPagePacked(items);
            Assert.AreEqual(0, PriItems(items).Length, "Without MSIX tooling, an existing .pri must not opt the library into packing it.");
        }

        [TestMethod]
        public void PackNoBuild_PriPathIsDirectory_DoesNotPackDirectory()
        {
            PackItem[] items = Pack(new[] { "_GetBuildOutputFilesWithTfm" }, writePri: false,
                @"ProjectPriFullPath=$(MSBuildProjectDirectory)\bin");

            AssertXamlPagePacked(items);
            // The source directory has no .pri extension, so inspect the package destination.
            Assert.AreEqual(0, items.Count(i => i.TargetPath == "TestLib.pri"),
                "An existing output directory is not a PRI file and must not be offered to NuGet as TestLib.pri.");
        }

        // No .pri was built (for example PRI generation is off): nothing to pack, and pack must not reference a missing file.
        [TestMethod]
        public void PackNoBuild_NoPriBuilt_DoesNotPackPri()
        {
            PackItem[] items = Pack(new[] { "_GetBuildOutputFilesWithTfm" }, writePri: false);

            AssertXamlPagePacked(items);
            Assert.AreEqual(0, PriItems(items).Length);
        }
    }
}
