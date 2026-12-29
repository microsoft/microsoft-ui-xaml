// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using Microsoft.VisualStudio.TestTools.UnitTesting;
using System;
using System.Diagnostics;
using System.IO;
using System.Linq;

namespace UnitTests
{
    // Builds Microsoft.WinUI.NET.Markup.Compiler.targets with MSBuild.exe and checks which .xbf files a project reports
    // as copy-to-output items. Visual Studio's fast up-to-date check and build acceleration read these items from the
    // CollectCopyToOutputDirectoryItemDesignTime design-time target. If a class library's .xbf files aren't there, VS
    // doesn't copy an edited .xbf to the app's output folder when it skips the app's build (#9356).
    [TestClass]
    public class CopyToOutputTargetsTests
    {
        private static string TargetsPath
        {
            get
            {
                string dir = Path.GetDirectoryName(typeof(CopyToOutputTargetsTests).Assembly.Location);
                return Path.Combine(dir, "Targets", "Microsoft.WinUI.NET.Markup.Compiler.targets");
            }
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

        // Builds a library project that imports the targets, with stub versions of the common and design-time targets
        // the WinUI targets hook into. Returns "file|TargetPath|CopyToOutputDirectory" for each item the given report
        // target writes: "ReportDesignTimeCopyItems" for what VS sees, "ReportBuildCopyItems" for what MSBuild copies.
        private static string[] BuildAndReport(string reportTarget, params string[] properties)
        {
            return BuildAndReportWithTargets(TargetsPath, reportTarget, properties);
        }

        // The stub project is created in a new folder next to targetsPath.
        private static string[] BuildAndReportWithTargets(string targetsPath, string reportTarget, params string[] properties)
        {
            Assert.IsTrue(File.Exists(targetsPath), "Targets file not found: " + targetsPath);

            string dir = Path.Combine(Path.GetDirectoryName(targetsPath), "CopyToOutputTest_" + Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(dir);
            string projectPath = Path.Combine(dir, "ClassLib.proj");
            string reportPath = Path.Combine(dir, "report.txt");

            string propertyXml = string.Concat(properties.Select(p =>
            {
                string[] parts = p.Split(new[] { '=' }, 2);
                return string.Format("<{0}>{1}</{0}>", parts[0], parts[1]);
            }));

            // Paths are built from $(MSBuildThisFileDirectory), not written into the XML, so the project stays valid when
            // the folder name has characters that are special in XML or MSBuild.
            string projectXml =
                "<Project>" +
                "  <PropertyGroup>" +
                "    <XamlGeneratedOutputPath>$(MSBuildThisFileDirectory)obj\\</XamlGeneratedOutputPath>" +
                "    <PriInitialPath>ClassLib</PriInitialPath>" +
                propertyXml +
                "  </PropertyGroup>" +
                "  <Target Name='ContentFilesProjectOutputGroup' />" +
                "  <Target Name='Prep_ComputeProcessXamlFiles'>" +
                "    <ItemGroup><GeneratedXamlSrc Include='$(XamlGeneratedOutputPath)Styles.xbf' /></ItemGroup>" +
                "  </Target>" +
                // Stand-ins for Microsoft.Common.CurrentVersion.targets and Microsoft.Managed.DesignTime.targets.
                "  <Target Name='GetCopyToOutputDirectoryItems' Returns='@(_AllChildProjectItemsWithTargetPath)' />" +
                "  <Target Name='_GetCopyToOutputDirectoryItemsFromThisProject' Returns='@(_ThisProjectItemsToCopyToOutputDirectory)' />" +
                "  <Target Name='CollectCopyToOutputDirectoryItemDesignTime' DependsOnTargets='_GetCopyToOutputDirectoryItemsFromThisProject' Returns='@(_CollectedCopyToOutputDirectoryItem)'>" +
                "    <ItemGroup><_CollectedCopyToOutputDirectoryItem Include='@(_ThisProjectItemsToCopyToOutputDirectory)' /></ItemGroup>" +
                "  </Target>" +
                "  <Target Name='ReportDesignTimeCopyItems' DependsOnTargets='CollectCopyToOutputDirectoryItemDesignTime'>" +
                "    <WriteLinesToFile File='$(MSBuildThisFileDirectory)report.txt' Lines=\"@(_CollectedCopyToOutputDirectoryItem->'%(FullPath)|%(TargetPath)|%(CopyToOutputDirectory)')\" Overwrite='true' />" +
                "  </Target>" +
                "  <Target Name='ReportBuildCopyItems' DependsOnTargets='GetCopyToOutputDirectoryItems'>" +
                "    <WriteLinesToFile File='$(MSBuildThisFileDirectory)report.txt' Lines=\"@(_AllChildProjectItemsWithTargetPath->'%(FullPath)|%(TargetPath)|%(CopyToOutputDirectory)')\" Overwrite='true' />" +
                "  </Target>" +
                "  <Import Project='$(MSBuildThisFileDirectory)..\\" + Path.GetFileName(targetsPath) + "' />" +
                "</Project>";
            File.WriteAllText(projectPath, projectXml);

            try
            {
                var psi = new ProcessStartInfo(FindMSBuild(), string.Format("\"{0}\" /t:{1} /nologo /noautoresponse /nr:false /v:m", projectPath, reportTarget))
                {
                    UseShellExecute = false,
                    RedirectStandardOutput = true,
                    CreateNoWindow = true,
                    WorkingDirectory = dir,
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

                string xbf = Path.Combine(dir, "obj", "Styles.xbf");
                return File.Exists(reportPath)
                    ? File.ReadAllLines(reportPath).Select(l => l.Replace(xbf, "Styles.xbf")).ToArray()
                    : new string[0];
            }
            finally
            {
                Directory.Delete(dir, true);
            }
        }

        [TestMethod]
        public void DesignTimeCopyItems_LibraryXbf_IsReported()
        {
            string[] items = BuildAndReport("ReportDesignTimeCopyItems");
            CollectionAssert.AreEqual(new[] { @"Styles.xbf|ClassLib\Styles.xbf|PreserveNewest" }, items, "Items: " + string.Join("; ", items));
        }

        // The build itself already copies the .xbf to referencing projects; it must keep doing it the same way.
        [TestMethod]
        public void BuildCopyItems_LibraryXbf_IsCopied()
        {
            string[] items = BuildAndReport("ReportBuildCopyItems");
            CollectionAssert.AreEqual(new[] { @"Styles.xbf|ClassLib\Styles.xbf|PreserveNewest" }, items, "Items: " + string.Join("; ", items));
        }

        // When the .xbf is embedded in the library's PRI file, it isn't copied as a loose file, so VS mustn't report it.
        [TestMethod]
        public void DesignTimeCopyItems_XbfEmbeddedInPri_IsNotReported()
        {
            string[] items = BuildAndReport("ReportDesignTimeCopyItems", "_SupportXbfAsEmbedFileResources=true");
            Assert.AreEqual(0, items.Length, "Items: " + string.Join("; ", items));
        }

        // The test payload folder can contain characters that are special in XML, such as ' and &.
        [TestMethod]
        public void DesignTimeCopyItems_PathWithSpecialCharacters_IsReported()
        {
            string root = Path.Combine(Path.GetDirectoryName(TargetsPath), "Lib's & Co_" + Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(root);
            try
            {
                string targetsCopy = Path.Combine(root, Path.GetFileName(TargetsPath));
                File.Copy(TargetsPath, targetsCopy);
                string[] items = BuildAndReportWithTargets(targetsCopy, "ReportDesignTimeCopyItems");
                CollectionAssert.AreEqual(new[] { @"Styles.xbf|ClassLib\Styles.xbf|PreserveNewest" }, items, "Items: " + string.Join("; ", items));
            }
            finally
            {
                Directory.Delete(root, true);
            }
        }
    }
}
