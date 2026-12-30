// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using Microsoft.Build.Evaluation;
using Microsoft.VisualStudio.TestTools.UnitTesting;
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text.Json;
using Win8Xaml.CompilerProxies;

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
            return WithProject(projectPath =>
            {
                using (var collection = new ProjectCollection())
                {
                    var project = new Project(projectPath, null, null, collection);
                    return project.GetPropertyValue("EnableWin32Codegen");
                }
            }, properties);
        }

        private static T WithProject<T>(Func<string, T> read, params string[] properties)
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
                return read(projectPath);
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

        // Evaluates the targets with MSBuild.exe and returns the property and the flags passed to the compiler.
        private static string EvaluateTypedEnumFlag(out string[] flags, params string[] properties)
        {
            string json = WithProject(projectPath =>
            {
                var psi = new ProcessStartInfo(CopyToOutputTargetsTests.FindMSBuild(),
                    $"\"{projectPath}\" /nologo /noautoresponse /nr:false -getProperty:EnableTypedEnumCreateFromString -getItem:XamlFeatureControlFlags")
                {
                    UseShellExecute = false,
                    RedirectStandardOutput = true,
                    CreateNoWindow = true,
                };
                using (Process process = Process.Start(psi))
                {
                    string output = process.StandardOutput.ReadToEnd();
                    process.WaitForExit();
                    Assert.AreEqual(0, process.ExitCode, output);
                    return output;
                }
            }, properties);

            using (JsonDocument document = JsonDocument.Parse(json))
            {
                flags = document.RootElement.GetProperty("Items").GetProperty("XamlFeatureControlFlags").EnumerateArray()
                    .Select(item => item.GetProperty("Identity").GetString()).ToArray();
                return document.RootElement.GetProperty("Properties").GetProperty("EnableTypedEnumCreateFromString").GetString();
            }
        }

        // GH #7633: typed enum values from the generated C# CreateFromString are opt-in. A project that doesn't set
        // EnableTypedEnumCreateFromString keeps main's behavior (the flag is not passed to the compiler).
        [TestMethod]
        public void EnableTypedEnumCreateFromString_Default_IsOffAndNotPassed()
        {
            Assert.AreEqual("false", EvaluateTypedEnumFlag(out string[] flags));
            CollectionAssert.DoesNotContain(flags, "EnableTypedEnumCreateFromString");
            Assert.AreEqual("false", EvaluateTypedEnumFlag(out flags, "EnableTypedEnumCreateFromString=false"));
            CollectionAssert.DoesNotContain(flags, "EnableTypedEnumCreateFromString");
        }

        [TestMethod]
        public void EnableTypedEnumCreateFromString_True_IsPassedAsFeatureControlFlag()
        {
            Assert.AreEqual("true", EvaluateTypedEnumFlag(out string[] flags, "EnableTypedEnumCreateFromString=true"));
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

        [TestMethod]
        public void FeatureControlFlagsChange_RevertedAfterPass1WithoutPass2_RestoresPass1Output()
        {
            Assembly compiler = Assembly.LoadFrom(ProxyHelper.XamlCompilerPath);
            Type compileXamlType = compiler.GetType("Microsoft.UI.Xaml.Markup.Compiler.CompileXamlInternal", true);
            Type savedStateType = compiler.GetType("Microsoft.UI.Xaml.Markup.Compiler.SavedStateManager", true);
            Type flagsType = compiler.GetType("Microsoft.UI.Xaml.Markup.Compiler.FeatureCtrlFlags", true);
            const BindingFlags Instance = BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic;
            PropertyInfo savedFlags = savedStateType.GetProperty("XamlFeatureControlFlags", Instance);
            PropertyInfo currentFlags = compileXamlType.GetProperty("FeatureControlFlags", Instance);
            MethodInfo didFlagsChange = compileXamlType.GetMethod("DidFeatureControlFlagsChange", Instance);

            var helper = new TestHelper();
            DirectUISchemaContext schema = helper.LoadSchema(SchemaMode.ManagedRuntime);
            var context = new CodeGeneratorProjectContext(
                new Version(KnownVersions.Latest), "RevertedPass1FeatureFlags")
            {
                IsPass1 = true,
                IsApplication = true
            };
            const string xaml = @"
<Application
    x:Class='MyNamespace.App'
    xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' />";
            context.ProjectInfo.UsingCSWinRT = true;
            object projectInfo = context.ProjectInfo.Instance;
            projectInfo.GetType().GetProperty("EnabledXamlOptionalChanges", Instance)
                .SetValue(projectInfo, new List<string>());
            projectInfo.GetType().GetProperty("DisabledXamlOptionalChanges", Instance)
                .SetValue(projectInfo, new List<string>());
            Func<bool, string> generate = enableWin32Codegen =>
            {
                projectInfo.GetType().GetProperty("IsWin32App", Instance).SetValue(projectInfo, enableWin32Codegen);
                return string.Join(Environment.NewLine,
                    helper.GenerateCodeBehind(context, new List<string> { xaml }, schema, CodeGenLanguage.CSharp)
                        .Select(pair => pair.Contents));
            };

            foreach (bool initiallyWin32 in new[] { false, true })
            {
                object originalFlags = Enum.Parse(flagsType,
                    initiallyWin32 ? "UsingCSWinRT, EnableWin32Codegen" : "UsingCSWinRT");
                object changedFlags = Enum.Parse(flagsType,
                    initiallyWin32 ? "UsingCSWinRT" : "UsingCSWinRT, EnableWin32Codegen");
                object state = Activator.CreateInstance(savedStateType, true);
                savedFlags.SetValue(state, originalFlags.ToString());
                string originalOutput = generate(initiallyWin32);

                object pass1 = Activator.CreateInstance(compileXamlType, true);
                compileXamlType.GetProperty("SaveState", Instance).SetValue(pass1, state);
                compileXamlType.GetProperty("IsPass1", Instance).SetValue(pass1, true);
                currentFlags.SetValue(pass1, changedFlags);
                Assert.IsTrue((bool)didFlagsChange.Invoke(pass1, null));
                string outputOnDisk = generate(!initiallyWin32);
                Assert.AreNotEqual(originalOutput, outputOnDisk,
                    "EnableWin32Codegen changes pass 1's app entry point, not just pass 2 type info.");
                Assert.AreEqual(!initiallyWin32,
                    outputOnDisk.Contains("[global::System.STAThreadAttribute]"));

                // Pass 1 completed, but the build stops before pass 2. The user then restores the
                // original project flags without editing XAML or changing referenced assemblies.
                // With all other incremental inputs unchanged, this decision gates regeneration.
                currentFlags.SetValue(pass1, originalFlags);
                if ((bool)didFlagsChange.Invoke(pass1, null))
                {
                    outputOnDisk = generate(initiallyWin32);
                }

                Assert.AreEqual(originalOutput, outputOnDisk,
                    "Reverting flags after a pass-1-only build must restore the original entry point. " +
                    "The saved pass 2 flags must not hide a change relative to the last pass 1 output. " +
                    "Initially EnableWin32Codegen=" + initiallyWin32);
            }
        }

        [TestMethod]
        public void FeatureControlFlagsChange_LegacySavedStateUpgrade_DoesNotRebuildUnchangedPasses()
        {
            Assembly compiler = Assembly.LoadFrom(ProxyHelper.XamlCompilerPath);
            Type compileXamlType = compiler.GetType("Microsoft.UI.Xaml.Markup.Compiler.CompileXamlInternal", true);
            Type savedStateType = compiler.GetType("Microsoft.UI.Xaml.Markup.Compiler.SavedStateManager", true);
            Type flagsType = compiler.GetType("Microsoft.UI.Xaml.Markup.Compiler.FeatureCtrlFlags", true);
            const BindingFlags Instance = BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic;
            MethodInfo loadState = savedStateType.GetMethod("Load", BindingFlags.Static | BindingFlags.Public);
            MethodInfo saveState = savedStateType.GetMethod("Save", Instance);
            MethodInfo didFlagsChange = compileXamlType.GetMethod("DidFeatureControlFlagsChange", Instance);
            PropertyInfo savedFlags = savedStateType.GetProperty("XamlFeatureControlFlags", Instance);
            PropertyInfo pass1Flags = savedStateType.GetProperty("XamlFeatureControlFlagsPass1", Instance);
            string statePath = Path.Combine(Directory.GetCurrentDirectory(),
                "LegacyFeatureControlFlags_" + Guid.NewGuid().ToString("N") + ".xml");

            try
            {
                foreach (string pass1Entry in new[] { "", "<XamlFeatureControlFlagsPass1 />" })
                {
                    foreach (bool initiallyWin32 in new[] { false, true })
                    {
                        object original = Enum.Parse(flagsType,
                            initiallyWin32 ? "UsingCSWinRT, EnableWin32Codegen" : "UsingCSWinRT");
                        object changed = Enum.Parse(flagsType,
                            initiallyWin32 ? "UsingCSWinRT" : "UsingCSWinRT, EnableWin32Codegen");

                        // The shipped compiler wrote only the shared flags. An empty pass-1 entry
                        // must behave identically, including after this compiler rewrites the file.
                        File.WriteAllText(statePath,
                            "<XamlCompilerSaveState><XamlFeatureControlFlags>" + original +
                            "</XamlFeatureControlFlags>" + pass1Entry +
                            "<XamlTypeInfoHasMetadataProvider>true</XamlTypeInfoHasMetadataProvider>" +
                            "<ReferenceAssemblyList /><XamlSourceFileDataList /></XamlCompilerSaveState>");

                        Action<bool, object, bool, string> run = (isPass1, flags, expectedChange, stage) =>
                        {
                            object state = loadState.Invoke(null, new object[] { statePath });
                            object core = Activator.CreateInstance(compileXamlType, true);
                            compileXamlType.GetProperty("SaveState", Instance).SetValue(core, state);
                            compileXamlType.GetProperty("IsPass1", Instance).SetValue(core, isPass1);
                            compileXamlType.GetProperty("FeatureControlFlags", Instance).SetValue(core, flags);
                            Assert.AreEqual(expectedChange, (bool)didFlagsChange.Invoke(core, null),
                                $"{stage}; pass1={isPass1}, initiallyWin32={initiallyWin32}, legacyEntry='{pass1Entry}'");
                            Assert.AreEqual(true,
                                savedStateType.GetProperty("XamlTypeInfoHasMetadataProvider", Instance).GetValue(state),
                                "Loading the old format must not discard the existing incremental state.");
                            saveState.Invoke(state, null);
                        };

                        // Upgrading alone must not trigger either pass, or introduce a rebuild loop.
                        run(true, original, false, "First upgraded pass 1");
                        run(false, original, false, "First upgraded pass 2");
                        run(true, original, false, "Second unchanged pass 1");
                        run(false, original, false, "Second unchanged pass 2");

                        run(true, changed, true, "First actual flag change after upgrade");
                        run(true, changed, false, "Repeated pass 1 with pass 2 skipped");
                        object pending = loadState.Invoke(null, new object[] { statePath });
                        Assert.AreEqual(changed.ToString(), pass1Flags.GetValue(pending));
                        Assert.AreEqual(original.ToString(), savedFlags.GetValue(pending),
                            "Migrating legacy state must not let pass 1 consume pass 2's invalidation.");
                        run(false, changed, true, "Pass 2 consumes its pending change");
                        run(true, changed, false, "Settled changed pass 1");
                        run(false, changed, false, "Settled changed pass 2");

                        run(true, original, true, "Restore original flags in pass 1");
                        run(false, original, true, "Restore original flags in pass 2");
                        run(true, original, false, "Settled restored pass 1");
                        run(false, original, false, "Settled restored pass 2");
                    }
                }
            }
            finally
            {
                File.Delete(statePath);
            }
        }

        [TestMethod]
        public void FeatureControlFlagsChange_SavedStateRoundTrip_StaysPendingUntilRealPass2()
        {
            Assembly compiler = Assembly.LoadFrom(Win8Xaml.CompilerProxies.ProxyHelper.XamlCompilerPath);
            Type compileXamlType = compiler.GetType("Microsoft.UI.Xaml.Markup.Compiler.CompileXamlInternal", true);
            Type savedStateType = compiler.GetType("Microsoft.UI.Xaml.Markup.Compiler.SavedStateManager", true);
            Type flagsType = compiler.GetType("Microsoft.UI.Xaml.Markup.Compiler.FeatureCtrlFlags", true);
            const BindingFlags Instance = BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic;
            MethodInfo loadState = savedStateType.GetMethod("Load", BindingFlags.Static | BindingFlags.Public);
            MethodInfo saveState = savedStateType.GetMethod("Save", Instance);
            PropertyInfo savedFlags = savedStateType.GetProperty("XamlFeatureControlFlags", Instance);
            MethodInfo populate = compileXamlType.GetMethod("PopulateFromCompilerInputs", Instance);
            Type inputsType = populate.GetParameters()[0].ParameterType;
            MethodInfo didFlagsChange = compileXamlType.GetMethod("DidFeatureControlFlagsChange", Instance);
            MethodInfo finish = compileXamlType.GetMethod("SaveStateBeforeFinishing", Instance);
            string statePath = Path.Combine(Directory.GetCurrentDirectory(), "FeatureControlFlags_" + Guid.NewGuid().ToString("N") + ".xml");

            var phases = new[]
            {
                new { Pass1 = true, DesignTime = true, Changed = true },
                new { Pass1 = true, DesignTime = false, Changed = true },
                // Pass 1 tracks its own flags: it already regenerated its output, so a second pass 1 sees no change.
                new { Pass1 = true, DesignTime = false, Changed = false },
                new { Pass1 = false, DesignTime = true, Changed = true },
                new { Pass1 = false, DesignTime = false, Changed = true },
                new { Pass1 = true, DesignTime = false, Changed = false },
                new { Pass1 = false, DesignTime = false, Changed = false }
            };

            try
            {
                foreach (string language in new[] { "C#", "CppWinRT" })
                {
                    foreach (string feature in new[] { "EnableTypedEnumCreateFromString", "EnableWin32Codegen" })
                    {
                        foreach (bool enable in new[] { true, false })
                        {
                            object oldFlags = Enum.Parse(flagsType, enable ? "EnableXBindDiagnostics" : "EnableXBindDiagnostics, " + feature);
                            object newFlags = Enum.Parse(flagsType, enable ? "EnableXBindDiagnostics, " + feature : "EnableXBindDiagnostics");
                            object initialState = loadState.Invoke(null, new object[] { statePath });
                            savedFlags.SetValue(initialState, oldFlags.ToString());
                            saveState.Invoke(initialState, null);

                            foreach (var phase in phases)
                            {
                                // The task and executable create separate cores and reload the shared file for each pass.
                                object inputs = Activator.CreateInstance(inputsType);
                                inputsType.GetProperty("Language").SetValue(inputs, language);
                                inputsType.GetProperty("IsPass1").SetValue(inputs, phase.Pass1);
                                inputsType.GetProperty("FeatureControlFlags").SetValue(inputs, newFlags.ToString().Replace(", ", ";"));
                                inputsType.GetProperty("ProjectPath").SetValue(inputs, Path.ChangeExtension(statePath, language == "C#" ? ".csproj" : ".vcxproj"));
                                inputsType.GetProperty("OutputPath").SetValue(inputs, Directory.GetCurrentDirectory());
                                PropertyInfo references = inputsType.GetProperty("ReferenceAssemblies");
                                references.SetValue(inputs, Activator.CreateInstance(references.PropertyType));

                                object core = Activator.CreateInstance(compileXamlType, true);
                                populate.Invoke(core, new[] { inputs });
                                compileXamlType.GetProperty("IsDesignTimeBuild", Instance).SetValue(core, phase.DesignTime);
                                compileXamlType.GetProperty("SaveState", Instance).SetValue(core, loadState.Invoke(null, new object[] { statePath }));
                                string message = $"{language}, feature={feature}, enable={enable}, pass1={phase.Pass1}, designTime={phase.DesignTime}, expectedChange={phase.Changed}";
                                Assert.AreEqual(phase.Changed, (bool)didFlagsChange.Invoke(core, null), message);

                                // Exercise SourceFileManager.SaveState, not just the in-memory flags property.
                                finish.Invoke(core, null);
                            }

                            object finalState = loadState.Invoke(null, new object[] { statePath });
                            Assert.AreEqual(newFlags.ToString(), savedFlags.GetValue(finalState),
                                $"Real pass 2 must persist {newFlags}, language={language}");
                        }
                    }
                }
            }
            finally
            {
                File.Delete(statePath);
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
