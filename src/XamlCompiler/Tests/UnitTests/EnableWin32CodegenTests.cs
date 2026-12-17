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
            return EvaluateProject(project => project.GetPropertyValue("EnableWin32Codegen"), properties);
        }

        private static T EvaluateProject<T>(Func<Project, T> read, params string[] properties)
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
                    return read(project);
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

        private static string[] FeatureControlFlags(params string[] properties)
        {
            return EvaluateProject(
                project => project.GetItems("XamlFeatureControlFlags").Select(item => item.EvaluatedInclude).ToArray(),
                properties);
        }

        // GH #7633: typed enum values from the generated C# CreateFromString are opt-in. A project that doesn't set
        // EnableTypedEnumCreateFromString keeps main's behavior (the flag is not passed to the compiler).
        [TestMethod]
        public void EnableTypedEnumCreateFromString_Default_IsOffAndNotPassed()
        {
            Assert.AreEqual("false", EvaluateProject(project => project.GetPropertyValue("EnableTypedEnumCreateFromString")));
            CollectionAssert.DoesNotContain(FeatureControlFlags(), "EnableTypedEnumCreateFromString");
            CollectionAssert.DoesNotContain(FeatureControlFlags("EnableTypedEnumCreateFromString=false"), "EnableTypedEnumCreateFromString");
        }

        [TestMethod]
        public void EnableTypedEnumCreateFromString_True_IsPassedAsFeatureControlFlag()
        {
            string[] flags = FeatureControlFlags("EnableTypedEnumCreateFromString=true");
            CollectionAssert.Contains(flags, "EnableTypedEnumCreateFromString");

            // The compiler parses each item with Enum.TryParse<FeatureCtrlFlags>; an unknown name is a build error.
            Assembly compiler = Assembly.LoadFrom(Win8Xaml.CompilerProxies.ProxyHelper.XamlCompilerPath);
            Type flagsType = compiler.GetType("Microsoft.UI.Xaml.Markup.Compiler.FeatureCtrlFlags", true);
            Assert.IsTrue(Enum.IsDefined(flagsType, "EnableTypedEnumCreateFromString"));
        }

        // GH #7633: EnableTypedEnumCreateFromString changes only pass 2 output (XamlTypeInfo.g.cs) and not the local assembly
        // that pass 2 fingerprints. Pass 1 shares the saved state, so it must leave a flag change pending for pass 2;
        // otherwise toggling the property in an incremental build keeps the previous XamlTypeInfo.g.cs.
        [TestMethod]
        public void FeatureControlFlagsChange_Pass1_StaysPendingForPass2()
        {
            foreach (string[] change in new[]
            {
                new[] { "UsingCSWinRT", "UsingCSWinRT, EnableTypedEnumCreateFromString" },
                new[] { "UsingCSWinRT, EnableTypedEnumCreateFromString", "UsingCSWinRT" },
            })
            {
                Assembly compiler = Assembly.LoadFrom(Win8Xaml.CompilerProxies.ProxyHelper.XamlCompilerPath);
                Type compileXamlType = compiler.GetType("Microsoft.UI.Xaml.Markup.Compiler.CompileXamlInternal", true);
                Type savedStateType = compiler.GetType("Microsoft.UI.Xaml.Markup.Compiler.SavedStateManager", true);
                Type flagsType = compiler.GetType("Microsoft.UI.Xaml.Markup.Compiler.FeatureCtrlFlags", true);
                const BindingFlags Instance = BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic;

                object savedState = Activator.CreateInstance(savedStateType, true);
                PropertyInfo savedFlags = savedStateType.GetProperty("XamlFeatureControlFlags", Instance);
                object oldFlags = Enum.Parse(flagsType, change[0]);
                object newFlags = Enum.Parse(flagsType, change[1]);
                savedFlags.SetValue(savedState, oldFlags.ToString());

                object compileXaml = Activator.CreateInstance(compileXamlType, true);
                compileXamlType.GetProperty("SaveState", Instance).SetValue(compileXaml, savedState);
                compileXamlType.GetProperty("FeatureControlFlags", Instance).SetValue(compileXaml, newFlags);
                PropertyInfo isPass1 = compileXamlType.GetProperty("IsPass1", Instance);
                MethodInfo didFlagsChange = compileXamlType.GetMethod("DidFeatureControlFlagsChange", Instance);

                isPass1.SetValue(compileXaml, true);
                Assert.IsTrue((bool)didFlagsChange.Invoke(compileXaml, null), "Pass 1 should see the flag change: " + change[1]);
                Assert.AreEqual(oldFlags.ToString(), savedFlags.GetValue(savedState), "Pass 1 must not save the new flags: " + change[1]);

                isPass1.SetValue(compileXaml, false);
                Assert.IsTrue((bool)didFlagsChange.Invoke(compileXaml, null), "Pass 2 should still see the flag change: " + change[1]);
                Assert.AreEqual(newFlags.ToString(), savedFlags.GetValue(savedState), "Pass 2 saves the new flags: " + change[1]);
                Assert.IsFalse((bool)didFlagsChange.Invoke(compileXaml, null), "Once saved, the flags are no longer a change: " + change[1]);
            }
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
    }
}
