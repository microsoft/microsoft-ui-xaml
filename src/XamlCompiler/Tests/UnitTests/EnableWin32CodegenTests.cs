// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using Microsoft.Build.Evaluation;
using Microsoft.VisualStudio.TestTools.UnitTesting;
using System;
using System.IO;
using System.Linq;

namespace UnitTests
{
    // Evaluates Microsoft.UI.Xaml.Markup.Compiler.interop.targets and checks the EnableWin32Codegen
    // inference. EnableWin32Codegen=true gives the generated entry point an STA (#11028).
    [TestClass]
    public class EnableWin32CodegenTests
    {
        private static string TargetsPath
        {
            get
            {
                string dir = Path.GetDirectoryName(typeof(EnableWin32CodegenTests).Assembly.Location);
                return Path.Combine(dir, "Targets", "Microsoft.UI.Xaml.Markup.Compiler.interop.targets");
            }
        }

        // Each argument is "Name=Value". The properties are set in the project before the targets
        // are imported, as an app's project file would set them.
        private static string Evaluate(params string[] properties)
        {
            Assert.IsTrue(File.Exists(TargetsPath), "Targets file not found: " + TargetsPath);

            string propertyXml = string.Concat(properties.Select(p =>
            {
                string[] parts = p.Split(new[] { '=' }, 2);
                return string.Format("<{0}>{1}</{0}>", parts[0], parts[1]);
            }));
            string projectXml = string.Format(
                "<Project xmlns='http://schemas.microsoft.com/developer/msbuild/2003'>" +
                "<PropertyGroup>{0}</PropertyGroup>" +
                "<Import Project='{1}' />" +
                "</Project>",
                propertyXml,
                TargetsPath);

            string projectPath = Path.Combine(Path.GetDirectoryName(TargetsPath), "EnableWin32CodegenTest_" + Guid.NewGuid().ToString("N") + ".proj");
            File.WriteAllText(projectPath, projectXml);
            try
            {
                using (var collection = new ProjectCollection())
                {
                    var project = new Project(projectPath, null, null, collection);
                    return project.GetPropertyValue("EnableWin32Codegen");
                }
            }
            finally
            {
                File.Delete(projectPath);
            }
        }

        [TestMethod]
        public void EnableWin32Codegen_CppAppContainer_IsFalse()
        {
            Assert.AreEqual("false", Evaluate("AppContainerApplication=true"));
        }

        [TestMethod]
        public void EnableWin32Codegen_CSharpAppContainerExe_IsFalse()
        {
            Assert.AreEqual("false", Evaluate("OutputType=AppContainerExe"));
        }

        [TestMethod]
        public void EnableWin32Codegen_ExplicitFalse_IsPreserved()
        {
            Assert.AreEqual("false", Evaluate("OutputType=WinExe", "EnableWin32Codegen=false"));
        }

        [TestMethod]
        public void EnableWin32Codegen_ExplicitTrue_IsPreserved()
        {
            Assert.AreEqual("true", Evaluate("AppContainerApplication=true", "EnableWin32Codegen=true"));
        }

        [TestMethod]
        public void EnableWin32Codegen_WinExeWithAppContainerTrue_IsTrue()
        {
            Assert.AreEqual("true", Evaluate("OutputType=WinExe", "AppContainerApplication=true"));
        }

        [TestMethod]
        public void EnableWin32Codegen_AppContainerExeWithAppContainerFalse_IsTrue()
        {
            Assert.AreEqual("true", Evaluate("OutputType=AppContainerExe", "AppContainerApplication=false"));
        }

        [TestMethod]
        public void EnableWin32Codegen_Exe_IsTrue()
        {
            Assert.AreEqual("true", Evaluate("OutputType=Exe"));
        }

        [TestMethod]
        public void EnableWin32Codegen_CppWithoutAppContainerApplication_IsTrue()
        {
            Assert.AreEqual("true", Evaluate());
        }
    }
}
