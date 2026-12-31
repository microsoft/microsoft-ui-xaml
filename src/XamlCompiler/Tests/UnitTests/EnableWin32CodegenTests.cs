// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using Microsoft.Build.Evaluation;
using Microsoft.VisualStudio.TestTools.UnitTesting;
using System;
using System.IO;
using System.Linq;
using System.Reflection;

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
            return EvaluateProperty("EnableWin32Codegen", properties);
        }

        private static string EvaluateProperty(string propertyName, params string[] properties)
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
                    return project.GetPropertyValue(propertyName);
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

        [TestMethod]
        [DataRow("true", "Language=C#", "UsingMicrosoftNETSdk=true")]
        [DataRow("false", "Language=C#", "UsingMicrosoftNETSdk=true", "EnableOptimizedXamlTypeInfo=false")]
        [DataRow("", "Language=C#")]
        [DataRow("", "Language=C++", "XamlLanguage=CppWinRT")]
        public void EnableOptimizedXamlTypeInfo_IsOnByDefaultForCSharpSdkProjects(string expected, params string[] properties)
        {
            Assert.AreEqual(expected, EvaluateProperty("EnableOptimizedXamlTypeInfo", properties));
        }

        // An app that picks up this change has EnableWin32Codegen flip to true with no XAML edits. A native design-time
        // build doesn't regenerate pass 2 code (App.xaml.g.hpp, which has the entry point), so it must leave the flag
        // change pending in the saved state. Otherwise the next real build sees no change and keeps the old MTA entry point.
        [TestMethod]
        public void FeatureControlFlagsChange_DesignTimeBuild_StaysPendingForRealBuild()
        {
            Assembly compiler = Assembly.LoadFrom(Win8Xaml.CompilerProxies.ProxyHelper.XamlCompilerPath);
            Type compileXamlType = compiler.GetType("Microsoft.UI.Xaml.Markup.Compiler.CompileXamlInternal", true);
            Type savedStateType = compiler.GetType("Microsoft.UI.Xaml.Markup.Compiler.SavedStateManager", true);
            Type flagsType = compiler.GetType("Microsoft.UI.Xaml.Markup.Compiler.FeatureCtrlFlags", true);
            const BindingFlags Instance = BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic;

            object savedState = Activator.CreateInstance(savedStateType, true);
            PropertyInfo savedFlags = savedStateType.GetProperty("XamlFeatureControlFlags", Instance);
            object oldFlags = Enum.Parse(flagsType, "EnableXBindDiagnostics");
            object newFlags = Enum.Parse(flagsType, "EnableXBindDiagnostics, EnableWin32Codegen");
            savedFlags.SetValue(savedState, oldFlags.ToString());

            object compileXaml = Activator.CreateInstance(compileXamlType, true);
            compileXamlType.GetProperty("SaveState", Instance).SetValue(compileXaml, savedState);
            compileXamlType.GetProperty("FeatureControlFlags", Instance).SetValue(compileXaml, newFlags);
            PropertyInfo isDesignTimeBuild = compileXamlType.GetProperty("IsDesignTimeBuild", Instance);
            MethodInfo didFlagsChange = compileXamlType.GetMethod("DidFeatureControlFlagsChange", Instance);

            isDesignTimeBuild.SetValue(compileXaml, true);
            Assert.IsTrue((bool)didFlagsChange.Invoke(compileXaml, null), "Design-time build should see the flag change.");
            Assert.AreEqual(oldFlags.ToString(), savedFlags.GetValue(savedState), "Design-time build must not save the new flags.");

            isDesignTimeBuild.SetValue(compileXaml, false);
            Assert.IsTrue((bool)didFlagsChange.Invoke(compileXaml, null), "The next real build should still see the flag change.");
            Assert.AreEqual(newFlags.ToString(), savedFlags.GetValue(savedState), "The real build saves the new flags.");
            Assert.IsFalse((bool)didFlagsChange.Invoke(compileXaml, null), "Once saved, the flags are no longer a change.");
        }

        // Pass 1 runs first, but some flags only change the code that pass 2 generates (for example EnableOptimizedXamlTypeInfo).
        [TestMethod]
        public void FeatureControlFlagsChange_IsSeenByBothPasses()
        {
            Assembly compiler = Assembly.LoadFrom(Win8Xaml.CompilerProxies.ProxyHelper.XamlCompilerPath);
            Type compileXamlType = compiler.GetType("Microsoft.UI.Xaml.Markup.Compiler.CompileXamlInternal", true);
            Type savedStateType = compiler.GetType("Microsoft.UI.Xaml.Markup.Compiler.SavedStateManager", true);
            Type flagsType = compiler.GetType("Microsoft.UI.Xaml.Markup.Compiler.FeatureCtrlFlags", true);
            const BindingFlags Instance = BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic;

            string savedStatePath = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString("N") + ".xml");
            bool DidFlagsChange(bool isPass1, string flags)
            {
                object savedState = savedStateType.GetMethod("Load").Invoke(null, new object[] { savedStatePath });
                object compileXaml = Activator.CreateInstance(compileXamlType, true);
                compileXamlType.GetProperty("SaveState", Instance).SetValue(compileXaml, savedState);
                compileXamlType.GetProperty("IsPass1", Instance).SetValue(compileXaml, isPass1);
                compileXamlType.GetProperty("FeatureControlFlags", Instance).SetValue(compileXaml, Enum.Parse(flagsType, flags));
                bool result = (bool)compileXamlType.GetMethod("DidFeatureControlFlagsChange", Instance).Invoke(compileXaml, null);
                savedStateType.GetMethod("Save").Invoke(savedState, null);
                return result;
            }

            try
            {
                foreach (string flags in new[] { "UsingCSWinRT, EnableOptimizedXamlTypeInfo", "UsingCSWinRT" })
                {
                    Assert.IsTrue(DidFlagsChange(isPass1: true, flags), "Pass 1 should see the change to " + flags);
                    Assert.IsTrue(DidFlagsChange(isPass1: false, flags), "Pass 2 should see the change to " + flags);
                    Assert.IsFalse(DidFlagsChange(isPass1: true, flags), "Pass 1 should only see the change once.");
                    Assert.IsFalse(DidFlagsChange(isPass1: false, flags), "Pass 2 should only see the change once.");
                }

                // The build failed after pass 1, and then the change is undone.
                Assert.IsTrue(DidFlagsChange(isPass1: true, "UsingCSWinRT, EnableWin32Codegen"));
                Assert.IsTrue(DidFlagsChange(isPass1: true, "UsingCSWinRT"));
                Assert.IsFalse(DidFlagsChange(isPass1: false, "UsingCSWinRT"));
            }
            finally
            {
                File.Delete(savedStatePath);
            }
        }

        // Pass 2 finds the metadata providers of the references, and decides whether the type info can be shared. Pass 1 runs first
        // and saves the new state of the references, so it can't hide a change from pass 2.
        [TestMethod]
        public void ReferenceChange_IsSeenByBothPasses()
        {
            Assembly compiler = Assembly.LoadFrom(Win8Xaml.CompilerProxies.ProxyHelper.XamlCompilerPath);
            Type compileXamlType = compiler.GetType("Microsoft.UI.Xaml.Markup.Compiler.CompileXamlInternal", true);
            Type savedStateType = compiler.GetType("Microsoft.UI.Xaml.Markup.Compiler.SavedStateManager", true);
            Type itemType = compiler.GetType("Microsoft.UI.Xaml.Markup.Compiler.MSBuildInterop.MSBuildItem", true);
            Type assemblyItemType = compiler.GetType("Microsoft.UI.Xaml.Markup.Compiler.MSBuildInterop.IAssemblyItem", true);
            Type loggerType = compiler.GetTypes().Single(type => type.Name == "ConsoleLogger");
            Type tracingType = compiler.GetType("Microsoft.UI.Xaml.Markup.Compiler.Tracing.PerformanceUtility", true);
            const BindingFlags Instance = BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic;

            string directory = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString("N"));
            string savedStatePath = Path.Combine(directory, "state.xml");
            string projectReference = Path.Combine(directory, "Library.dll");
            string package = Path.Combine(directory, "package", "1.0.0", "Package.dll");

            bool DidAssembliesChange(bool isPass1)
            {
                var references = (System.Collections.IList)Activator.CreateInstance(typeof(System.Collections.Generic.List<>).MakeGenericType(assemblyItemType));
                foreach (string path in new[] { projectReference, package })
                {
                    object item = Activator.CreateInstance(itemType);
                    itemType.GetProperty("ItemSpec").SetValue(item, path);
                    itemType.GetProperty("IsNuGetReference").SetValue(item, path == package);
                    references.Add(item);
                }

                object savedState = savedStateType.GetMethod("Load").Invoke(null, new object[] { savedStatePath });
                object compileXaml = Activator.CreateInstance(compileXamlType, true);
                compileXamlType.GetProperty("SaveState", Instance).SetValue(compileXaml, savedState);
                compileXamlType.GetProperty("IsPass1", Instance).SetValue(compileXaml, isPass1);
                compileXamlType.GetProperty("Fingerprint", Instance).SetValue(compileXaml, true);
                compileXamlType.GetProperty("UseVCMetaManaged", Instance).SetValue(compileXaml, true);
                compileXamlType.GetProperty("FingerprintIgnorePaths", Instance).SetValue(compileXaml, new string[0]);
                compileXamlType.GetProperty("ReferenceAssemblies", Instance).SetValue(compileXaml, references);
                bool result = (bool)compileXamlType.GetMethod("DidAssembliesChange", Instance).Invoke(compileXaml, null);
                savedStateType.GetMethod("Save").Invoke(savedState, null);
                return result;
            }

            void AssertBothPassesSeeOneChange(string change)
            {
                Assert.IsTrue(DidAssembliesChange(isPass1: true), "Pass 1 should see: " + change);
                Assert.IsTrue(DidAssembliesChange(isPass1: false), "Pass 2 should see: " + change);
                Assert.IsFalse(DidAssembliesChange(isPass1: true), "Pass 1 should only see it once: " + change);
                Assert.IsFalse(DidAssembliesChange(isPass1: false), "Pass 2 should only see it once: " + change);
            }

            Directory.CreateDirectory(directory);
            tracingType.GetMethod("Initialize", BindingFlags.Static | BindingFlags.NonPublic).Invoke(null, new[] { Activator.CreateInstance(loggerType, true) });
            try
            {
                string testDirectory = Path.GetDirectoryName(Win8Xaml.CompilerProxies.ProxyHelper.XamlCompilerPath);
                File.Copy(Path.Combine(testDirectory, "LibManagedDllSatellite.dll"), projectReference);
                AssertBothPassesSeeOneChange("the first build");

                File.Copy(Path.Combine(testDirectory, "LibManagedDll.dll"), projectReference, overwrite: true);
                AssertBothPassesSeeOneChange("a changed project reference");

                package = Path.Combine(directory, "package", "2.0.0", "Package.dll");
                AssertBothPassesSeeOneChange("another version of a package");
            }
            finally
            {
                tracingType.GetMethod("Shutdown", BindingFlags.Static | BindingFlags.NonPublic).Invoke(null, null);
                Directory.Delete(directory, recursive: true);
            }
        }
    }
}
