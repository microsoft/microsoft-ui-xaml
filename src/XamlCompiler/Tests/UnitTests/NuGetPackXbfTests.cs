// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using Microsoft.VisualStudio.TestTools.UnitTesting;
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;

namespace UnitTests
{
    // Runs the NuGet pack hooks of Microsoft.WinUI.NET.Markup.Compiler.targets (with MSBuild.exe) for a class library and checks which
    // XAML files end up in lib\<tfm>\ of the package (#10794). When XBF isn't embedded in the library's .pri
    // (DisableEmbeddedXbf, the Debug default), the .pri points to loose <AssemblyName>\...\*.xbf files, so the package
    // must contain them. Otherwise an app that references the package fails to build (MSB3030) or can't load the XAML.
    [TestClass]
    public class NuGetPackXbfTests
    {
        private const string AssemblyName = "PackLib";

        private static string TargetsPath
        {
            get
            {
                string dir = Path.GetDirectoryName(typeof(NuGetPackXbfTests).Assembly.Location);
                return Path.Combine(dir, "Targets", "Microsoft.WinUI.NET.Markup.Compiler.targets");
            }
        }

        private class PackedFile
        {
            public string Source;
            public string TargetPath;
        }

        private static string FindMSBuild()
        {
            string vsInstallDir = Environment.GetEnvironmentVariable("VSINSTALLDIR");
            if (string.IsNullOrEmpty(vsInstallDir))
            {
                string vswhere = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86), @"Microsoft Visual Studio\Installer\vswhere.exe");
                if (File.Exists(vswhere))
                {
                    var psi = new ProcessStartInfo(vswhere, "-latest -prerelease -products * -requires Microsoft.Component.MSBuild -property installationPath")
                    {
                        UseShellExecute = false,
                        RedirectStandardOutput = true,
                        CreateNoWindow = true,
                    };
                    using (Process p = Process.Start(psi))
                    {
                        vsInstallDir = p.StandardOutput.ReadToEnd().Trim();
                        p.WaitForExit();
                    }
                }
            }

            string msbuild = string.IsNullOrEmpty(vsInstallDir) ? null : Path.Combine(vsInstallDir, @"MSBuild\Current\Bin\MSBuild.exe");
            if (msbuild == null || !File.Exists(msbuild))
            {
                Assert.Inconclusive("MSBuild.exe from a Visual Studio install was not found.");
            }
            return msbuild;
        }

        // Builds, with MSBuild.exe, the list of files NuGet's pack puts in lib\<tfm>\, the way NuGet.Build.Tasks.Pack.targets
        // does: _GetBuildOutputFilesWithTfm runs BuiltProjectOutputGroup and $(TargetsForTfmSpecificBuildOutput), returns
        // @(BuildOutputInPackage), and the pack task keeps only files whose FinalOutputPath (or, without one, the item itself) has an
        // extension in $(AllowedOutputExtensionsInPackageBuildOutputFolder) (NuGet MSBuildProjectFactory.AddOutputLibFiles).
        // xbfFiles: the XBF files the XAML compiler wrote, relative to $(XamlGeneratedOutputPath) (obj\gen\).
        // pages: "Include" or "Include|Link=Views\X.xaml" or "Include|Pack=false"; "Include|ItemType=ApplicationDefinition"
        // adds an ApplicationDefinition item instead of a Page.
        private static List<PackedFile> Pack(string[] properties, string[] xbfFiles, params string[] pages)
        {
            return PackWithProjectXml("", properties, xbfFiles, pages);
        }

        // projectXml: more project content, added after the import of the targets file.
        private static List<PackedFile> PackWithProjectXml(string projectXmlAfterImport, string[] properties, string[] xbfFiles, params string[] pages)
        {
            Assert.IsTrue(File.Exists(TargetsPath), "Targets file not found: " + TargetsPath);

            string root = Path.Combine(Path.GetTempPath(), "NuGetPackXbfTest_" + Guid.NewGuid().ToString("N"));
            string genDir = Path.Combine(root, "obj", "gen") + "\\";
            string reportPath = Path.Combine(root, "report.txt");
            string allowedPath = Path.Combine(root, "allowed.txt");
            Directory.CreateDirectory(root);
            foreach (string xbf in xbfFiles)
            {
                string path = Path.Combine(genDir, xbf);
                Directory.CreateDirectory(Path.GetDirectoryName(path));
                File.WriteAllText(path, "xbf");
            }
            try
            {
                string propertyXml = string.Concat(properties.Select(p =>
                {
                    string[] parts = p.Split(new[] { '=' }, 2);
                    return string.Format("<{0}>{1}</{0}>", parts[0], parts[1]);
                }));
                string pageXml = string.Concat(pages.Select(p =>
                {
                    string[] parts = p.Split('|');
                    string itemType = "Page";
                    string metadata = string.Concat(parts.Skip(1).Select(m =>
                    {
                        string[] kv = m.Split(new[] { '=' }, 2);
                        if (kv[0] == "ItemType")
                        {
                            itemType = kv[1];
                            return "";
                        }
                        return string.Format("<{0}>{1}</{0}>", kv[0], kv[1]);
                    }));
                    return string.Format("<{0} Include='{1}'>{2}</{0}>", itemType, parts[0], metadata);
                }));

                string projectXml =
                    "<Project>" +
                    "<PropertyGroup>" +
                    "<OutputType>Library</OutputType>" +
                    "<IncludeBuildOutput>true</IncludeBuildOutput>" +
                    "<AssemblyName>" + AssemblyName + "</AssemblyName>" +
                    "<XamlGeneratedOutputPath>" + genDir + "</XamlGeneratedOutputPath>" +
                    propertyXml +
                    "</PropertyGroup>" +
                    "<ItemGroup>" + pageXml + "</ItemGroup>" +
                    // Stand-ins for Microsoft.Common.CurrentVersion.targets and NuGet.Build.Tasks.Pack.targets.
                    "<Target Name='BuiltProjectOutputGroup' Returns='@(BuiltProjectOutputGroupOutput)' />" +
                    "<Target Name='_GetBuildOutputFilesWithTfm' DependsOnTargets='BuiltProjectOutputGroup;$(TargetsForTfmSpecificBuildOutput)' Returns='@(BuildOutputInPackage)'>" +
                    "<ItemGroup Condition=\"'$(IncludeBuildOutput)'=='true'\"><BuildOutputInPackage Include='@(SatelliteDllsProjectOutputGroupOutput);@(BuiltProjectOutputGroupOutput);@(DocumentationProjectOutputGroupOutput);@(_PathToPriFile)' /></ItemGroup>" +
                    "</Target>" +
                    // The package instance collects each framework's build output (_WalkEachTargetPerFramework) and the project's
                    // own package files (_GetPackageFiles) before GenerateNuspec.
                    "<Target Name='_WalkEachTargetPerFramework' DependsOnTargets='_GetBuildOutputFilesWithTfm'><ItemGroup><_BuildOutputInPackage Include='@(BuildOutputInPackage)' /></ItemGroup></Target>" +
                    "<Target Name='_GetPackageFiles'><ItemGroup><_PackageFiles Include='@(None)' Condition=\"'%(None.Pack)'=='true'\" /></ItemGroup></Target>" +
                    "<Target Name='ReportPackedFiles' DependsOnTargets='_WalkEachTargetPerFramework;_GetPackageFiles'>" +
                    "<WriteLinesToFile File='" + reportPath + "' Lines=\"@(_BuildOutputInPackage->'%(Identity)|%(TargetPath)|%(FinalOutputPath)')\" Overwrite='true' />" +
                    "<WriteLinesToFile File='" + allowedPath + "' Lines='$(AllowedOutputExtensionsInPackageBuildOutputFolder)' Overwrite='true' />" +
                    "</Target>" +
                    "<Import Project='" + TargetsPath + "' />" +
                    projectXmlAfterImport +
                    "</Project>";

                string projectPath = Path.Combine(root, "PackLib.proj");
                File.WriteAllText(projectPath, projectXml);

                var psi = new ProcessStartInfo(FindMSBuild(), string.Format("\"{0}\" /t:ReportPackedFiles /nologo /noautoresponse /nr:false /v:m", projectPath))
                {
                    UseShellExecute = false,
                    RedirectStandardOutput = true,
                    CreateNoWindow = true,
                    WorkingDirectory = root,
                };
                string output;
                int exitCode;
                using (Process p = Process.Start(psi))
                {
                    output = p.StandardOutput.ReadToEnd();
                    p.WaitForExit();
                    exitCode = p.ExitCode;
                }
                Assert.AreEqual(0, exitCode, "MSBuild failed:\n" + output);

                string[] allowed = (File.Exists(allowedPath) ? File.ReadAllLines(allowedPath) : new string[0])
                    .Select(e => e.Trim()).Where(e => e.Length > 0).ToArray();
                string[] lines = File.Exists(reportPath) ? File.ReadAllLines(reportPath) : new string[0];

                return lines
                    .Select(l => l.Split('|'))
                    .Where(parts => allowed.Contains(Path.GetExtension(string.IsNullOrEmpty(parts[2]) ? parts[0] : parts[2]), StringComparer.OrdinalIgnoreCase))
                    .Select(parts => new PackedFile
                    {
                        Source = string.IsNullOrEmpty(parts[2]) ? parts[0] : parts[2],
                        TargetPath = parts[1],
                    })
                    .ToList();
            }
            finally
            {
                Directory.Delete(root, true);
            }
        }
        private static string Describe(IEnumerable<PackedFile> files)
        {
            return string.Join("; ", files.Select(f => f.TargetPath + " <- " + f.Source));
        }

        private static PackedFile Find(List<PackedFile> files, string targetPath)
        {
            return files.FirstOrDefault(f => string.Equals(f.TargetPath, targetPath, StringComparison.OrdinalIgnoreCase));
        }

        private static void AssertPacked(List<PackedFile> files, string targetPath, string sourceEndsWith)
        {
            PackedFile file = Find(files, targetPath);
            Assert.IsNotNull(file, "Package is missing " + targetPath + ". Packed: " + Describe(files));
            StringAssert.EndsWith(file.Source, sourceEndsWith, "Wrong source for " + targetPath);
        }

        private static void AssertNotPacked(List<PackedFile> files, string targetPath)
        {
            Assert.IsNull(Find(files, targetPath), "Package should not contain " + targetPath + ". Packed: " + Describe(files));
        }

        [TestMethod]
        public void Pack_XbfNotEmbeddedInPri_PacksXbfNextToXaml()
        {
            var files = Pack(new[] { "DisableEmbeddedXbf=true", "_SupportEmbedFileResources=true" },
                new[] { @"Themes\Generic.xbf", @"Resources\Colors.xbf" },
                @"Themes\Generic.xaml", @"Resources\Colors.xaml");

            // Positive control: the .xaml files are packed today, so the pack hook ran for these pages.
            AssertPacked(files, AssemblyName + @"\Themes\Generic.xaml", @"Themes\Generic.xaml");
            AssertPacked(files, AssemblyName + @"\Resources\Colors.xaml", @"Resources\Colors.xaml");

            AssertPacked(files, AssemblyName + @"\Themes\Generic.xbf", @"obj\gen\Themes\Generic.xbf");
            AssertPacked(files, AssemblyName + @"\Resources\Colors.xbf", @"obj\gen\Resources\Colors.xbf");
        }

        [TestMethod]
        public void Pack_XbfNotEmbeddedInPri_LinkedPage_PacksXbfAtLinkPath()
        {
            // The .pri names a linked page's XBF by its Link path, and the XAML compiler writes it there.
            var files = Pack(new[] { "DisableEmbeddedXbf=true", "_SupportEmbedFileResources=true" },
                new[] { @"Views\Shared.xbf" },
                @"..\Shared\Shared.xaml|Link=Views\Shared.xaml");

            AssertPacked(files, AssemblyName + @"\Views\Shared.xbf", @"obj\gen\Views\Shared.xbf");
        }

        [TestMethod]
        public void Pack_XbfNotEmbeddedInPri_RootedIncludeInsideProject_PacksXbfInProjectRelativeFolder()
        {
            // GetDefaultXamlLinkMetadata supplies the project-relative path before TaskItemFilenames' rooted-item
            // fallback, so an absolute Include inside the project still generates Views\Page.xbf, not Page.xbf.
            var files = Pack(new[] { "DisableEmbeddedXbf=true", "_SupportEmbedFileResources=true" },
                new[] { @"Views\Page.xbf" },
                @"$(MSBuildProjectDirectory)\Views\Page.xaml");

            AssertPacked(files, AssemblyName + @"\Views\Page.xbf", @"obj\gen\Views\Page.xbf");
            AssertNotPacked(files, AssemblyName + @"\Page.xbf");
        }

        [TestMethod]
        public void Pack_XbfNotEmbeddedInPri_ApplicationDefinition_PacksItsXbf()
        {
            // Prep_ComputeProcessXamlFiles compiles ApplicationDefinition items into the .pri like pages, so the .pri
            // points to the loose App.xbf too. Its source .xaml isn't packed, as before.
            var files = Pack(new[] { "DisableEmbeddedXbf=true", "_SupportEmbedFileResources=true" },
                new[] { @"App.xbf", @"Themes\Generic.xbf" },
                @"App.xaml|ItemType=ApplicationDefinition", @"Themes\Generic.xaml");

            AssertPacked(files, AssemblyName + @"\App.xbf", @"obj\gen\App.xbf");
            AssertPacked(files, AssemblyName + @"\Themes\Generic.xbf", @"obj\gen\Themes\Generic.xbf");
            AssertNotPacked(files, AssemblyName + @"\App.xaml");
        }

        [TestMethod]
        public void Pack_XbfNotEmbeddedInPri_ForwardSlashLink_PacksCompilerXbfAtLinkPath()
        {
            // The compiler takes the folder from a forward-slash Link and the file name from the source file.
            var files = Pack(new[] { "DisableEmbeddedXbf=True", "_SupportEmbedFileResources=TRUE" },
                new[] { @"Views\Shared.X.xbf" },
                @"Shared.X.xaml|Link=Views/Alias.X.xaml");

            PackedFile file = files.FirstOrDefault(f => string.Equals(f.TargetPath.Replace('/', '\\'),
                AssemblyName + @"\Views\Alias.X.xbf", StringComparison.OrdinalIgnoreCase));
            Assert.IsNotNull(file, @"Package is missing PackLib\Views\Alias.X.xbf. Packed: " + Describe(files));
            StringAssert.EndsWith(file.Source, @"obj\gen\Views\Shared.X.xbf", "Wrong source for Views\\Alias.X.xbf");
        }

        [TestMethod]
        public void Pack_XbfNotEmbeddedInPri_XbfFromOtherBuildOutput_IsNotPacked()
        {
            // .xbf is now an allowed lib\ extension, but only for the files the pack hook adds. An .xbf that something else
            // puts in the build output was dropped before and still is.
            var files = Pack(new[] { "DisableEmbeddedXbf=true", "_SupportEmbedFileResources=true" },
                new[] { @"Themes\Generic.xbf", @"Other\Stale.xbf", @"Other\Extra.xbf" },
                @"Themes\Generic.xaml",
                @"$(XamlGeneratedOutputPath)Other\Stale.xbf|ItemType=BuiltProjectOutputGroupOutput|TargetPath=PackLib\Other\Stale.xbf",
                @"$(XamlGeneratedOutputPath)Other\Extra.xbf|ItemType=BuildOutputInPackage|TargetPath=PackLib\Other\Extra.xbf");

            AssertNotPacked(files, AssemblyName + @"\Other\Stale.xbf");
            AssertNotPacked(files, AssemblyName + @"\Other\Extra.xbf");
            AssertPacked(files, AssemblyName + @"\Themes\Generic.xbf", @"obj\gen\Themes\Generic.xbf");
        }

        [TestMethod]
        public void Pack_XbfGenerationDisabled_XbfFromOtherBuildOutput_IsNotPacked()
        {
            // With XBF generation disabled the .pri points to the .xaml files; a stale .xbf that something else puts in the
            // build output must not be packed.
            var files = Pack(new[] { "DisableXbfGeneration=true", "DisableEmbeddedXbf=true", "_SupportEmbedFileResources=true" },
                new[] { @"Themes\Generic.xbf" },
                @"Themes\Generic.xaml",
                @"$(XamlGeneratedOutputPath)Themes\Generic.xbf|ItemType=BuiltProjectOutputGroupOutput|TargetPath=PackLib\Themes\Generic.xbf");

            AssertPacked(files, AssemblyName + @"\Themes\Generic.xaml", @"Themes\Generic.xaml");
            AssertNotPacked(files, AssemblyName + @"\Themes\Generic.xbf");
        }

        [TestMethod]
        public void Pack_XbfNotEmbeddedInPri_XbfFromLaterBuildOutputTarget_IsNotPacked()
        {
            // A $(TargetsForTfmSpecificBuildOutput) target that runs after the pack hook: its .xbf was dropped before and
            // still is; its other output is unaffected.
            var files = PackWithProjectXml(
                "<PropertyGroup><TargetsForTfmSpecificBuildOutput>$(TargetsForTfmSpecificBuildOutput);AddLaterOutput</TargetsForTfmSpecificBuildOutput></PropertyGroup>" +
                "<Target Name='AddLaterOutput'><ItemGroup>" +
                "<BuildOutputInPackage Include='$(XamlGeneratedOutputPath)Other\\Late.xbf' TargetPath='PackLib\\Other\\Late.xbf' />" +
                "<BuildOutputInPackage Include='$(XamlGeneratedOutputPath)Other\\Late.xaml' TargetPath='PackLib\\Other\\Late.xaml' />" +
                "</ItemGroup></Target>",
                new[] { "DisableEmbeddedXbf=true", "_SupportEmbedFileResources=true" },
                new[] { @"Themes\Generic.xbf", @"Other\Late.xbf", @"Other\Late.xaml" },
                @"Themes\Generic.xaml");

            AssertNotPacked(files, AssemblyName + @"\Other\Late.xbf");
            AssertPacked(files, AssemblyName + @"\Other\Late.xaml", @"obj\gen\Other\Late.xaml");
            AssertPacked(files, AssemblyName + @"\Themes\Generic.xbf", @"obj\gen\Themes\Generic.xbf");
        }

        [TestMethod]
        public void Pack_XbfGenerationDisabled_OtherXbfWithAnyMetadata_IsNotPacked()
        {
            // Whatever metadata another producer's .xbf carries, only the files the pack hook found are packed.
            var files = PackWithProjectXml(
                "<ItemGroup><BuildOutputInPackage Include='$(XamlGeneratedOutputPath)Other\\Preexisting.xbf' " +
                "TargetPath='PackLib\\Other\\Preexisting.xbf' WinUIXamlPackedXbf='true' /></ItemGroup>",
                new[] { "DisableXbfGeneration=true", "DisableEmbeddedXbf=true", "_SupportEmbedFileResources=true" },
                new[] { @"Other\Preexisting.xbf" });

            Assert.AreEqual(0, files.Count, "Nothing should be packed. Packed: " + Describe(files));
        }

        [TestMethod]
        public void Pack_XbfNotEmbeddedInPri_OtherOutputOfSameXbf_PacksItOnceAtPriPath()
        {
            // Another producer lists the same .xbf file under another package path: only the path the .pri names is packed.
            var files = Pack(new[] { "DisableEmbeddedXbf=true", "_SupportEmbedFileResources=true" },
                new[] { @"Themes\Generic.xbf" },
                @"Themes\Generic.xaml",
                @"$(XamlGeneratedOutputPath)Themes\Generic.xbf|ItemType=BuiltProjectOutputGroupOutput|TargetPath=PackLib\Wrong\Generic.xbf");

            AssertPacked(files, AssemblyName + @"\Themes\Generic.xbf", @"obj\gen\Themes\Generic.xbf");
            AssertNotPacked(files, AssemblyName + @"\Wrong\Generic.xbf");
        }

        [TestMethod]
        public void Pack_XbfNotEmbeddedInPri_SpecialCharactersAndRelativeOutputPath_PacksXbf()
        {
            // Spaces, non-ASCII and MSBuild-escaped characters in page paths, with a project-relative XamlGeneratedOutputPath.
            string[] paths = { "Views\\\u7a7a \u767d\\Page One", @"Views\Percent%41;At@Dollar$(X)" };
            string[] pages = paths.Select(p => (p + ".xaml").Replace("%", "%25").Replace(";", "%3b").Replace("@", "%40")
                .Replace("$", "%24")).ToArray();
            var files = Pack(new[] { "DisableEmbeddedXbf=true", "_SupportEmbedFileResources=true", @"XamlGeneratedOutputPath=obj\gen\" },
                paths.Select(p => p + ".xbf").ToArray(), pages);

            foreach (string path in paths)
            {
                AssertPacked(files, AssemblyName + "\\" + path + ".xbf", @"obj\gen\" + path + ".xbf");
            }
        }

        [TestMethod]
        public void Pack_XbfNotEmbeddedInPri_PageWithPackFalse_PacksXbfButNotXaml()
        {
            // Pack=false keeps the source .xaml out of the package, as before. The page is still compiled into the .pri,
            // which points to its loose .xbf, so the .xbf must be packed or the consuming app fails with MSB3030.
            var files = Pack(new[] { "DisableEmbeddedXbf=true", "_SupportEmbedFileResources=true" },
                new[] { @"Themes\Generic.xbf", @"Hidden.xbf" },
                @"Themes\Generic.xaml", @"Hidden.xaml|Pack=false");

            AssertPacked(files, AssemblyName + @"\Themes\Generic.xbf", @"obj\gen\Themes\Generic.xbf");
            AssertNotPacked(files, AssemblyName + @"\Hidden.xaml");
            AssertPacked(files, AssemblyName + @"\Hidden.xbf", @"obj\gen\Hidden.xbf");
        }

        [TestMethod]
        public void Pack_XbfNotEmbeddedInPri_LinkRenamesFile_PacksCompilerXbfAtLinkPath()
        {
            // The XAML compiler takes the folder from the Link but the file name from the source file, so it writes
            // Views\Shared.xbf. The .pri names the XBF after the Link (Views\Alias.xbf).
            var files = Pack(new[] { "DisableEmbeddedXbf=true", "_SupportEmbedFileResources=true" },
                new[] { @"Views\Shared.xbf" },
                @"..\Shared\Shared.xaml|Link=Views\Alias.xaml");

            AssertPacked(files, AssemblyName + @"\Views\Alias.xbf", @"obj\gen\Views\Shared.xbf");
        }

        [TestMethod]
        public void Pack_XbfNotEmbeddedInPri_PageOutsideProjectWithoutLink_PacksXbfByFileName()
        {
            // For a page outside the project folder with no usable Link, the XAML compiler writes the XBF at the root of
            // $(XamlGeneratedOutputPath), named after the file.
            var files = Pack(new[] { "DisableEmbeddedXbf=true", "_SupportEmbedFileResources=true" },
                new[] { @"Themes\Generic.xbf", @"Shared.xbf", @"Up.xbf" },
                @"Themes\Generic.xaml", @"..\Shared\Shared.xaml", @"..\Shared\Up.xaml|Link=..\Up.xaml");

            AssertPacked(files, AssemblyName + @"\Themes\Generic.xbf", @"obj\gen\Themes\Generic.xbf");
            AssertPacked(files, AssemblyName + @"\Shared.xbf", @"obj\gen\Shared.xbf");
            AssertPacked(files, AssemblyName + @"\Up.xbf", @"obj\gen\Up.xbf");
        }

        [TestMethod]
        public void Pack_XbfNotEmbeddedInPri_XbfNotGenerated_IsSkipped()
        {
            // A page whose XBF isn't where the target expects it must not fail the pack; the .xaml is still packed.
            var files = Pack(new[] { "DisableEmbeddedXbf=true", "_SupportEmbedFileResources=true" },
                new[] { @"Themes\Generic.xbf" },
                @"Themes\Generic.xaml", @"Missing.xaml");

            AssertPacked(files, AssemblyName + @"\Themes\Generic.xbf", @"obj\gen\Themes\Generic.xbf");
            AssertPacked(files, AssemblyName + @"\Missing.xaml", @"Missing.xaml");
            AssertNotPacked(files, AssemblyName + @"\Missing.xbf");
        }

        [TestMethod]
        public void Pack_XbfNotEmbeddedInPri_CustomPriInitialPath_PacksXbfAtPriPath()
        {
            // The .pri prefixes loose XBF paths with PriInitialPath, which a project can set to something other than its
            // assembly name.
            var files = Pack(new[] { "DisableEmbeddedXbf=true", "_SupportEmbedFileResources=true", "PriInitialPath=CustomResources" },
                new[] { @"Themes\Generic.xbf" },
                @"Themes\Generic.xaml");

            AssertPacked(files, AssemblyName + @"\Themes\Generic.xaml", @"Themes\Generic.xaml");
            AssertPacked(files, @"CustomResources\Themes\Generic.xbf", @"obj\gen\Themes\Generic.xbf");
            AssertNotPacked(files, AssemblyName + @"\Themes\Generic.xbf");
        }

        [TestMethod]
        public void Pack_XbfNotEmbeddedInPri_PrependPriInitialPathFalse_PacksXbfWithoutPrefix()
        {
            // The MRT Core targets clear PriInitialPath when PrependPriInitialPath is false, so the .pri names
            // Themes\Generic.xbf with no assembly-name prefix.
            var files = Pack(new[] { "DisableEmbeddedXbf=true", "_SupportEmbedFileResources=true", "PrependPriInitialPath=false", "PriInitialPath=" },
                new[] { @"Themes\Generic.xbf" },
                @"Themes\Generic.xaml");

            AssertPacked(files, @"Themes\Generic.xbf", @"obj\gen\Themes\Generic.xbf");
            AssertNotPacked(files, AssemblyName + @"\Themes\Generic.xbf");
        }

        [TestMethod]
        public void Pack_XbfNotEmbeddedInPri_AppxPackageLibrary_PacksXbfWithoutPrefix()
        {
            // With AppxPackage=true the MRT Core targets don't prefix payload paths with PriInitialPath, so the .pri names
            // Themes\Generic.xbf.
            var files = Pack(new[] { "AppxPackage=true", "PrependPriInitialPath=True", "PriInitialPath=LibraryResources",
                    "DisableEmbeddedXbf=true", "_SupportEmbedFileResources=TRUE" },
                new[] { @"Themes\Generic.xbf" },
                @"Themes\Generic.xaml");

            AssertPacked(files, @"Themes\Generic.xbf", @"obj\gen\Themes\Generic.xbf");
            AssertNotPacked(files, @"LibraryResources\Themes\Generic.xbf");
        }

        [TestMethod]
        public void Pack_XbfNotEmbeddedInPri_BuiltProjectOutputGroupKeepsItsXbfAfterPack()
        {
            // The pack hook takes other .xbf items out of BuiltProjectOutputGroupOutput only while NuGet reads it; a later
            // reader of the output group in the same project instance still sees them.
            var files = PackWithProjectXml(
                "<ItemGroup><BuiltProjectOutputGroupOutput Include='$(XamlGeneratedOutputPath)Themes\\Generic.xbf' " +
                "TargetPath='PackLib\\Themes\\Generic.xbf' FinalOutputPath='$(XamlGeneratedOutputPath)Themes\\Generic.xbf' /></ItemGroup>" +
                "<Target Name='CheckLaterOutputGroup' BeforeTargets='ReportPackedFiles' DependsOnTargets='_GetBuildOutputFilesWithTfm;BuiltProjectOutputGroup'>" +
                "<ItemGroup><_LaterXbfOutput Include='@(BuiltProjectOutputGroupOutput)' Condition=\"'%(BuiltProjectOutputGroupOutput.Extension)'=='.xbf'\" /></ItemGroup>" +
                "<Error Condition=\"'@(_LaterXbfOutput)'==''\" Text='BuiltProjectOutputGroupOutput lost its .xbf item.' />" +
                "</Target>",
                new[] { "DisableEmbeddedXbf=true", "_SupportEmbedFileResources=true" },
                new[] { @"Themes\Generic.xbf" },
                @"Themes\Generic.xaml");

            AssertPacked(files, AssemblyName + @"\Themes\Generic.xbf", @"obj\gen\Themes\Generic.xbf");
            Assert.AreEqual(1, files.Count(f => f.TargetPath.EndsWith(".xbf", StringComparison.OrdinalIgnoreCase)), "Expected one .xbf. Packed: " + Describe(files));
        }

        [TestMethod]
        public void Pack_XbfNotEmbeddedInPri_OutputWithXbfIdentityButOtherFinalOutputPath_IsKept()
        {
            // NuGet checks the extension of FinalOutputPath, not of the item, so an output item named *.xbf whose
            // FinalOutputPath is PackLib.dll.config (for example AppConfig=AppConfig.xbf) is packed, as before.
            var files = Pack(new[] { "DisableEmbeddedXbf=true", "_SupportEmbedFileResources=true", "AllowedOutputExtensionsInPackageBuildOutputFolder=.config" },
                new[] { @"Themes\Generic.xbf", @"AppConfig.xbf", @"PackLib.dll.config" },
                @"Themes\Generic.xaml",
                @"$(XamlGeneratedOutputPath)AppConfig.xbf|ItemType=BuiltProjectOutputGroupOutput|TargetPath=PackLib.dll.config|FinalOutputPath=$(XamlGeneratedOutputPath)PackLib.dll.config");

            AssertPacked(files, @"PackLib.dll.config", @"obj\gen\PackLib.dll.config");
            AssertPacked(files, AssemblyName + @"\Themes\Generic.xbf", @"obj\gen\Themes\Generic.xbf");
        }

        [TestMethod]
        public void Pack_XbfNotEmbeddedInPri_OtherBuildOutput_KeepsOrderAndSameNamedItems()
        {
            // NuGet keeps the first file for a package path, so the other build output keeps its order. An item named
            // Dup.xbf whose FinalOutputPath is a .config is kept; another Dup.xbf item without one is dropped.
            var files = Pack(new[] { "DisableEmbeddedXbf=true", "_SupportEmbedFileResources=true", "AllowedOutputExtensionsInPackageBuildOutputFolder=.config;.txt" },
                new[] { @"First.config", @"Second.txt", @"Third.config", @"Dup.xbf", @"Dup.config" },
                @"$(XamlGeneratedOutputPath)First.config|ItemType=BuiltProjectOutputGroupOutput|TargetPath=Same.dat",
                @"$(XamlGeneratedOutputPath)Second.txt|ItemType=BuiltProjectOutputGroupOutput|TargetPath=Same.dat",
                @"$(XamlGeneratedOutputPath)Third.config|ItemType=BuiltProjectOutputGroupOutput|TargetPath=Same.dat",
                @"$(XamlGeneratedOutputPath)Dup.xbf|ItemType=BuiltProjectOutputGroupOutput|TargetPath=Dup.config|FinalOutputPath=$(XamlGeneratedOutputPath)Dup.config",
                @"$(XamlGeneratedOutputPath)Dup.xbf|ItemType=BuiltProjectOutputGroupOutput|TargetPath=PackLib\Dup.xbf");

            string order = string.Join(",", files.Where(f => f.TargetPath == "Same.dat").Select(f => Path.GetFileName(f.Source)));
            Assert.IsTrue(order == "First.config,Second.txt,Third.config", "Wrong order: " + order);
            AssertPacked(files, @"Dup.config", @"obj\gen\Dup.config");
            AssertNotPacked(files, AssemblyName + @"\Dup.xbf");
        }

        [TestMethod]
        public void Pack_XbfNotEmbeddedInPri_DocumentationFileNamedXbf_IsNotPacked()
        {
            // Every output group NuGet copies into the package is filtered, including the documentation file.
            var files = Pack(new[] { "DisableEmbeddedXbf=true", "_SupportEmbedFileResources=true" },
                new[] { @"Themes\Generic.xbf", @"Api.xbf" },
                @"Themes\Generic.xaml",
                @"$(XamlGeneratedOutputPath)Api.xbf|ItemType=DocumentationProjectOutputGroupOutput|TargetPath=Api.xbf");

            AssertNotPacked(files, @"Api.xbf");
            AssertPacked(files, AssemblyName + @"\Themes\Generic.xbf", @"obj\gen\Themes\Generic.xbf");
        }

        [TestMethod]
        public void Pack_XbfNotEmbeddedInPri_OtherFileAtSamePackagePath_PacksCompilerXbf()
        {
            // NuGet keeps the first file for a package path; the .xbf the .pri needs wins over another output mapped there.
            var files = Pack(new[] { "DisableEmbeddedXbf=true", "_SupportEmbedFileResources=true" },
                new[] { @"Themes\Generic.xbf", @"Overrides\Generic.xaml" },
                @"Themes\Generic.xaml",
                @"$(XamlGeneratedOutputPath)Overrides\Generic.xaml|ItemType=BuildOutputInPackage|TargetPath=PackLib\Themes\Generic.xbf|FinalOutputPath=$(XamlGeneratedOutputPath)Overrides\Generic.xaml");

            AssertPacked(files, AssemblyName + @"\Themes\Generic.xbf", @"obj\gen\Themes\Generic.xbf");
        }

        [TestMethod]
        public void Pack_XbfNotEmbeddedInPri_LaterHookChangesOutputGroup_IsRespected()
        {
            // Another BeforeTargets="_GetBuildOutputFilesWithTfm" hook that runs after the pack hook still controls the output
            // groups (here it drops the French satellite assembly).
            var files = PackWithProjectXml(
                "<ItemGroup>" +
                "<SatelliteDllsProjectOutputGroupOutput Include='$(XamlGeneratedOutputPath)fr\\PackLib.resources.dll' TargetPath='fr\\PackLib.resources.dll' " +
                "FinalOutputPath='$(XamlGeneratedOutputPath)fr\\PackLib.resources.dll' Culture='fr' />" +
                "<SatelliteDllsProjectOutputGroupOutput Include='$(XamlGeneratedOutputPath)de\\PackLib.resources.dll' TargetPath='de\\PackLib.resources.dll' " +
                "FinalOutputPath='$(XamlGeneratedOutputPath)de\\PackLib.resources.dll' Culture='de' />" +
                "</ItemGroup>" +
                "<Target Name='ExcludeFrenchSatellite' BeforeTargets='_GetBuildOutputFilesWithTfm'><ItemGroup>" +
                "<SatelliteDllsProjectOutputGroupOutput Remove='@(SatelliteDllsProjectOutputGroupOutput)' Condition=\"'%(SatelliteDllsProjectOutputGroupOutput.Culture)'=='fr'\" />" +
                "</ItemGroup></Target>",
                new[] { "DisableEmbeddedXbf=true", "_SupportEmbedFileResources=true", "AllowedOutputExtensionsInPackageBuildOutputFolder=.dll" },
                new[] { @"Themes\Generic.xbf", @"fr\PackLib.resources.dll", @"de\PackLib.resources.dll" },
                @"Themes\Generic.xaml");

            AssertNotPacked(files, @"fr\PackLib.resources.dll");
            AssertPacked(files, @"de\PackLib.resources.dll", @"obj\gen\de\PackLib.resources.dll");
            AssertPacked(files, AssemblyName + @"\Themes\Generic.xbf", @"obj\gen\Themes\Generic.xbf");
        }

        [TestMethod]
        public void Pack_XbfNotEmbeddedInPri_ProjectPacksXbfItself_LeavesItToTheProject()
        {
            // The usual workaround for this issue packs the .xbf files as None items. Adding the same file to lib\ as well would
            // make NuGet report NU5118 (an error with TreatWarningsAsErrors), so that file is left to the project; an .xbf the
            // project doesn't pack is still added.
            var files = Pack(new[] { "DisableEmbeddedXbf=true", "_SupportEmbedFileResources=true" },
                new[] { @"Themes\Generic.xbf", @"Resources\Colors.xbf" },
                @"Themes\Generic.xaml", @"Resources\Colors.xaml",
                @"$(XamlGeneratedOutputPath)Themes\Generic.xbf|ItemType=None|Pack=true|PackagePath=lib\net8.0-windows10.0.19041\PackLib\Themes\Generic.xbf");

            AssertPacked(files, AssemblyName + @"\Themes\Generic.xaml", @"Themes\Generic.xaml");
            AssertNotPacked(files, AssemblyName + @"\Themes\Generic.xbf");
            AssertPacked(files, AssemblyName + @"\Resources\Colors.xbf", @"obj\gen\Resources\Colors.xbf");
        }

        [TestMethod]
        public void Pack_MultiTargeting_DoesNotPackXbf()
        {
            // A multi-targeting project creates its package in an instance that doesn't import these targets, so loose .xbf
            // packing is left off there, as before.
            var files = Pack(new[] { "TargetFrameworks=net8.0-windows10.0.19041.0;net8.0-windows10.0.26100.0", "DisableEmbeddedXbf=true", "_SupportEmbedFileResources=true" },
                new[] { @"Themes\Generic.xbf" },
                @"Themes\Generic.xaml");

            AssertPacked(files, AssemblyName + @"\Themes\Generic.xaml", @"Themes\Generic.xaml");
            AssertNotPacked(files, AssemblyName + @"\Themes\Generic.xbf");

            // The same for TargetFrameworks with a single value: NuGet still creates the package in the outer instance.
            files = Pack(new[] { "TargetFrameworks=net8.0-windows10.0.19041.0", "DisableEmbeddedXbf=true", "_SupportEmbedFileResources=true" },
                new[] { @"Themes\Generic.xbf" },
                @"Themes\Generic.xaml");

            AssertPacked(files, AssemblyName + @"\Themes\Generic.xaml", @"Themes\Generic.xaml");
            AssertNotPacked(files, AssemblyName + @"\Themes\Generic.xbf");
        }

        [TestMethod]
        public void Pack_IncludeXamlFilesInNugetPackageFalse_DoesNotPackXbf()
        {
            var files = Pack(new[] { "IncludeXamlFilesInNugetPackage=false", "DisableEmbeddedXbf=true", "_SupportEmbedFileResources=true" },
                new[] { @"Themes\Generic.xbf" },
                @"Themes\Generic.xaml");

            AssertNotPacked(files, AssemblyName + @"\Themes\Generic.xaml");
            AssertNotPacked(files, AssemblyName + @"\Themes\Generic.xbf");
        }

        [TestMethod]
        public void Pack_XbfEmbeddedInPri_DoesNotPackXbf()
        {
            // Release default: XBF is embedded in the .pri, so loose .xbf files would be unused.
            var files = Pack(new[] { "DisableEmbeddedXbf=false", "_SupportEmbedFileResources=true" },
                new[] { @"Themes\Generic.xbf" },
                @"Themes\Generic.xaml");

            AssertPacked(files, AssemblyName + @"\Themes\Generic.xaml", @"Themes\Generic.xaml");
            AssertNotPacked(files, AssemblyName + @"\Themes\Generic.xbf");
        }

        [TestMethod]
        public void Pack_XbfEmbeddedInPri_DisableEmbeddedXbfUnset_DoesNotPackXbf()
        {
            // Single-project MSIX tooling leaves DisableEmbeddedXbf unset and embeds XBF in Debug too.
            var files = Pack(new[] { "_SupportEmbedFileResources=true" }, new[] { @"Themes\Generic.xbf" }, @"Themes\Generic.xaml");

            AssertPacked(files, AssemblyName + @"\Themes\Generic.xaml", @"Themes\Generic.xaml");
            AssertNotPacked(files, AssemblyName + @"\Themes\Generic.xbf");
        }

        [TestMethod]
        public void Pack_XbfGenerationDisabled_DoesNotPackXbf()
        {
            // A stale .xbf from an earlier build with XBF generation on must not be packed.
            var files = Pack(new[] { "DisableXbfGeneration=true", "DisableEmbeddedXbf=true", "_SupportEmbedFileResources=true" },
                new[] { @"Themes\Generic.xbf" },
                @"Themes\Generic.xaml");

            AssertPacked(files, AssemblyName + @"\Themes\Generic.xaml", @"Themes\Generic.xaml");
            AssertNotPacked(files, AssemblyName + @"\Themes\Generic.xbf");
        }
    }
}
