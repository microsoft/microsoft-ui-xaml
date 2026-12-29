// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using Microsoft.VisualStudio.TestTools.UnitTesting;
using System;
using System.Collections;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.Versioning;
using System.Security.AccessControl;
using System.Security.Principal;

namespace UnitTests
{
    // Removing a XAML item from the project between incremental builds (#12105). The compiler must delete the
    // removed item's generated code (C++/WinRT still picks up an old <Page>.xaml.g.h through the __has_include
    // check in the cppwinrt <Page>.g.h) and must not take the "nothing changed" shortcut in pass 1 or pass 2.
    [TestClass]
    public class RemovedXamlItemTests
    {
        private const BindingFlags Instance = BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic;

        private static Assembly s_compiler;
        private string _projectDir;

        private static Assembly Compiler
        {
            get
            {
                if (s_compiler == null)
                {
                    s_compiler = Assembly.LoadFrom(Win8Xaml.CompilerProxies.ProxyHelper.XamlCompilerPath);
                }
                return s_compiler;
            }
        }

        private string OutputDir { get { return Path.Combine(_projectDir, "Generated Files"); } }
        private string SavedStateFile { get { return Path.Combine(_projectDir, "XamlSaveStateFile.xml"); } }

        [TestInitialize]
        public void Setup()
        {
            _projectDir = Path.Combine(Path.GetTempPath(), "RemovedXamlItemTests_" + Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(OutputDir);
        }

        [TestCleanup]
        public void Cleanup()
        {
            try { Directory.Delete(_projectDir, true); } catch (IOException) { } catch (UnauthorizedAccessException) { }
        }

        [TestMethod]
        public void RemovedPage_CppWinRT_DeletesGeneratedHeaders()
        {
            WriteSavedState(Record("MainPage.xaml", "MainPage"), Record("EmptyPage.xaml", "EmptyPage"));
            string[] mainFiles = CreateOutputs("MainPage.xaml.g.h", "MainPage.xaml.g.hpp");
            string[] emptyFiles = CreateOutputs("EmptyPage.xaml.g.h", "EmptyPage.xaml.g.hpp");

            object compiler = CreateCompiler("CppWinRT", isPass1: true, "MainPage.xaml");
            CleanUpSavedState(compiler);

            Assert.IsFalse(SavedRecords(compiler).Contains("EmptyPage.xaml"), "The removed page's saved-state record should be dropped.");
            foreach (string file in emptyFiles)
            {
                Assert.IsFalse(File.Exists(file), "Generated code of the removed page was left behind: " + Path.GetFileName(file));
            }
            foreach (string file in mainFiles)
            {
                Assert.IsTrue(File.Exists(file), "Generated code of a page still in the project was deleted: " + Path.GetFileName(file));
            }
        }

        [TestMethod]
        public void RemovedPage_CSharp_DeletesGeneratedCodeAndBackups()
        {
            WriteSavedState(Record("MainPage.xaml", "MainPage"), Record("EmptyPage.xaml", "EmptyPage"));
            string[] mainFiles = CreateOutputs("MainPage.g.i.cs", "MainPage.g.cs", "MainPage.g.cs.backup");
            string[] emptyFiles = CreateOutputs("EmptyPage.g.i.cs", "EmptyPage.g.cs", "EmptyPage.g.cs.backup");

            object compiler = CreateCompiler("C#", isPass1: true, "MainPage.xaml");
            CleanUpSavedState(compiler);

            Assert.IsFalse(SavedRecords(compiler).Contains("EmptyPage.xaml"), "The removed page's saved-state record should be dropped.");
            foreach (string file in emptyFiles)
            {
                Assert.IsFalse(File.Exists(file), "Generated code of the removed page was left behind: " + Path.GetFileName(file));
            }
            foreach (string file in mainFiles)
            {
                Assert.IsTrue(File.Exists(file), "Generated code of a page still in the project was deleted: " + Path.GetFileName(file));
            }
        }

        // Each language names its generated code differently (Language.Pass1Extension / Pass2Extension).
        [TestMethod]
        public void RemovedPage_VisualBasic_DeletesGeneratedCode()
        {
            AssertRemovedPageCodeDeleted("VB", new[] { "MainPage.g.i.vb", "MainPage.g.vb" }, new[] { "EmptyPage.g.i.vb", "EmptyPage.g.vb", "EmptyPage.g.vb.backup" });
        }

        [TestMethod]
        public void RemovedPage_CppCX_DeletesGeneratedHeaders()
        {
            AssertRemovedPageCodeDeleted("C++", new[] { "MainPage.g.h", "MainPage.g.hpp" }, new[] { "EmptyPage.g.h", "EmptyPage.g.hpp" });
        }

        private void AssertRemovedPageCodeDeleted(string language, string[] liveNames, string[] removedNames)
        {
            WriteSavedState(Record("MainPage.xaml", "MainPage"), Record("EmptyPage.xaml", "EmptyPage"));
            string[] mainFiles = CreateOutputs(liveNames);
            string[] emptyFiles = CreateOutputs(removedNames);

            object compiler = CreateCompiler(language, isPass1: true, "MainPage.xaml");
            CleanUpSavedState(compiler);

            Assert.IsFalse(SavedRecords(compiler).Contains("EmptyPage.xaml"), "The removed page's saved-state record should be dropped.");
            foreach (string file in emptyFiles)
            {
                Assert.IsFalse(File.Exists(file), "Generated code of the removed page was left behind: " + Path.GetFileName(file));
            }
            foreach (string file in mainFiles)
            {
                Assert.IsTrue(File.Exists(file), "Generated code of a page still in the project was deleted: " + Path.GetFileName(file));
            }
        }

        // A generated header can be locked (for example open in an editor or by the C++ compiler). The saved record
        // is the only place that says where the removed item's code went, so the path must stay pending.
        [TestMethod]
        public void RemovedPage_LockedGeneratedHeader_WarnsAndStaysPending()
        {
            WriteSavedState(Record("MainPage.xaml", "MainPage"), Record("EmptyPage.xaml", "EmptyPage"));
            string[] emptyFiles = CreateOutputs("EmptyPage.xaml.g.h", "EmptyPage.xaml.g.hpp");

            object compiler = CreateCompiler("CppWinRT", isPass1: true, "MainPage.xaml");
            LoggedWarnings warnings = AttachLogger(compiler);
            using (new FileStream(emptyFiles[0], FileMode.Open, FileAccess.Read, FileShare.None))
            {
                CleanUpSavedState(compiler);
            }

            Assert.IsTrue(File.Exists(emptyFiles[0]), "Positive control: the locked file should still exist.");
            Assert.IsFalse(File.Exists(emptyFiles[1]), "The unlocked file of the removed page should be deleted.");
            Assert.IsTrue(warnings.Messages.Exists(w => w.Contains(emptyFiles[0])), "No build warning names the locked file " + emptyFiles[0] + ". Warnings: " + string.Join(" | ", warnings.Messages));
            CollectionAssert.Contains(PendingOrphanedCode(compiler).ToList(), Path.Combine(OutputDir, "EmptyPage"), "The locked file's code path isn't kept pending for the next build.");
        }

        [TestMethod]
        public void RemovedPage_LockedGeneratedHeader_DeletedByNextBuild()
        {
            WriteSavedState(Record("MainPage.xaml", "MainPage"), Record("EmptyPage.xaml", "EmptyPage"));
            string lockedFile = CreateOutputs("EmptyPage.xaml.g.h")[0];

            object firstBuild = CreateCompiler("CppWinRT", isPass1: true, "MainPage.xaml");
            AttachLogger(firstBuild);
            using (new FileStream(lockedFile, FileMode.Open, FileAccess.Read, FileShare.None))
            {
                CleanUpSavedState(firstBuild);
            }
            SaveState(firstBuild);
            Assert.IsTrue(File.Exists(lockedFile), "Positive control: the locked file should survive the first build.");

            object nextBuild = CreateCompiler("CppWinRT", isPass1: true, "MainPage.xaml");
            LoggedWarnings warnings = AttachLogger(nextBuild);
            CleanUpSavedState(nextBuild);

            Assert.IsFalse(File.Exists(lockedFile), "The next build didn't retry deleting the removed page's generated code: EmptyPage.xaml.g.h");
            Assert.AreEqual(0, PendingOrphanedCode(nextBuild).Count, "The code path should no longer be pending once its files are deleted.");
            Assert.AreEqual(0, warnings.Messages.Count, "No warning expected once the file is deleted: " + string.Join(" | ", warnings.Messages));
        }

        // File.Exists is also false for a file whose attributes can't be read. Only a file confirmed missing may drop
        // the pending path; one that can't be checked or deleted stays pending, with a warning that names it.
        [TestMethod]
        [SupportedOSPlatform("windows")]
        public void RemovedPage_UnreadableGeneratedHeader_WarnsAndStaysPending()
        {
            WriteSavedState(Record("MainPage.xaml", "MainPage"), Record("EmptyPage.xaml", "EmptyPage"));
            string header = CreateOutputs("EmptyPage.xaml.g.h")[0];

            object compiler = CreateCompiler("CppWinRT", isPass1: true, "MainPage.xaml");
            LoggedWarnings warnings = AttachLogger(compiler);
            SecurityIdentifier user = WindowsIdentity.GetCurrent().User;
            FileInfo headerInfo = new FileInfo(header);
            DirectoryInfo outputInfo = new DirectoryInfo(OutputDir);
            FileSystemAccessRule denyHeader = new FileSystemAccessRule(user, FileSystemRights.ReadAttributes | FileSystemRights.Delete, AccessControlType.Deny);
            FileSystemAccessRule denyOutput = new FileSystemAccessRule(user, FileSystemRights.ListDirectory | FileSystemRights.DeleteSubdirectoriesAndFiles, AccessControlType.Deny);
            FileSecurity headerAcl = headerInfo.GetAccessControl();
            DirectorySecurity outputAcl = outputInfo.GetAccessControl();
            bool existsWhileDenied;
            headerAcl.AddAccessRule(denyHeader);
            headerInfo.SetAccessControl(headerAcl);
            outputAcl.AddAccessRule(denyOutput);
            outputInfo.SetAccessControl(outputAcl);
            try
            {
                existsWhileDenied = File.Exists(header);
                CleanUpSavedState(compiler);
            }
            finally
            {
                outputAcl.RemoveAccessRule(denyOutput);
                outputInfo.SetAccessControl(outputAcl);
                headerAcl.RemoveAccessRule(denyHeader);
                headerInfo.SetAccessControl(headerAcl);
            }

            Assert.IsFalse(existsWhileDenied, "Positive control: File.Exists should report the unreadable header as missing.");
            Assert.IsTrue(File.Exists(header), "Positive control: the header can't be deleted, so it should still exist.");
            CollectionAssert.Contains(PendingOrphanedCode(compiler).ToList(), Path.Combine(OutputDir, "EmptyPage"), "The code path was dropped although its header couldn't be checked or deleted.");
            Assert.IsTrue(warnings.Messages.Exists(w => w.Contains(header)), "No build warning names the header that couldn't be deleted. Warnings: " + string.Join(" | ", warnings.Messages));
        }

        // Control: a removed page whose output folder is gone has no files left, so its path is no longer pending.
        [TestMethod]
        public void RemovedPage_OutputFolderDeleted_ClearsPendingWithoutWarning()
        {
            WriteSavedState(Record("MainPage.xaml", "MainPage"), Record("EmptyPage.xaml", "EmptyPage"));
            Directory.Delete(OutputDir, true);

            object compiler = CreateCompiler("CppWinRT", isPass1: true, "MainPage.xaml");
            LoggedWarnings warnings = AttachLogger(compiler);
            CleanUpSavedState(compiler);

            Assert.AreEqual(0, PendingOrphanedCode(compiler).Count, "Nothing is left to delete, so the code path should not stay pending.");
            Assert.AreEqual(0, warnings.Messages.Count, "No warning expected for files that don't exist: " + string.Join(" | ", warnings.Messages));
        }

        // The project folder is a valid path with characters that XML must escape.
        [TestMethod]
        public void RemovedPage_ProjectPathWithXmlSpecialCharacters_DeletesGeneratedHeaders()
        {
            Cleanup();
            _projectDir = Path.Combine(Path.GetTempPath(), "RemovedXamlItemTests_R&D'_" + Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(OutputDir);

            AssertRemovedPageCodeDeleted("CppWinRT", new[] { "MainPage.xaml.g.h", "MainPage.xaml.g.hpp" }, new[] { "EmptyPage.xaml.g.h", "EmptyPage.xaml.g.hpp" });
        }

        // A design-time build shares the output folder and saved state with the real build, but its @(Page) can
        // miss a page that the real build still has. It must not delete that page's code.
        [TestMethod]
        public void RemovedPage_DesignTimeBuild_KeepsGeneratedCodePending()
        {
            WriteSavedState(Record("MainPage.xaml", "MainPage"), Record("EmptyPage.xaml", "EmptyPage"));
            string[] emptyFiles = CreateOutputs("EmptyPage.xaml.g.h", "EmptyPage.xaml.g.hpp", "EmptyPage.xaml.g.hpp.backup");

            object designTimeBuild = CreateCompiler("CppWinRT", isPass1: true, "MainPage.xaml");
            Set(designTimeBuild, "IsDesignTimeBuild", true);
            CleanUpSavedState(designTimeBuild);

            foreach (string file in emptyFiles)
            {
                Assert.IsTrue(File.Exists(file), "A design-time build deleted generated code of a page it didn't see: " + Path.GetFileName(file));
            }
            CollectionAssert.Contains(PendingOrphanedCode(designTimeBuild).ToList(), Path.Combine(OutputDir, "EmptyPage"), "The code path should stay pending for the next real build.");
        }

        [TestMethod]
        public void RemovedPage_DesignTimeBuildThenRealBuildWithPage_DeletesNothing()
        {
            WriteSavedState(Record("MainPage.xaml", "MainPage"), Record("EmptyPage.xaml", "EmptyPage"));
            string[] emptyFiles = CreateOutputs("EmptyPage.xaml.g.h", "EmptyPage.xaml.g.hpp", "EmptyPage.xaml.g.hpp.backup");

            object designTimeBuild = CreateCompiler("CppWinRT", isPass1: true, "MainPage.xaml");
            Set(designTimeBuild, "IsDesignTimeBuild", true);
            CleanUpSavedState(designTimeBuild);
            SaveState(designTimeBuild);

            object realBuild = CreateCompiler("CppWinRT", isPass1: true, "MainPage.xaml", "EmptyPage.xaml");
            CleanUpSavedState(realBuild);

            foreach (string file in emptyFiles)
            {
                Assert.IsTrue(File.Exists(file), "Generated code of a page the real build still has was deleted: " + Path.GetFileName(file));
            }
            Assert.AreEqual(0, PendingOrphanedCode(realBuild).Count, "The page is back in the project, so its code path should no longer be pending.");
        }

        // Pass 1 drops the record and saves the state before pass 2 runs, so pass 2 (and the next real build
        // after a design-time build) must still learn that an item was removed.
        [TestMethod]
        public void RemovedPage_StaysVisibleToPass2()
        {
            WriteSavedState(Record("MainPage.xaml", "MainPage"), Record("EmptyPage.xaml", "EmptyPage"));

            object pass1 = CreateCompiler("CppWinRT", isPass1: true, "MainPage.xaml");
            CleanUpSavedState(pass1);
            Assert.IsFalse(SavedRecords(pass1).Contains("EmptyPage.xaml"), "Pass 1 should drop the removed page's record.");
            SaveState(pass1);

            object pass2 = CreateCompiler("CppWinRT", isPass1: false, "MainPage.xaml");
            object state = GetSaveState(pass2);
            PropertyInfo pending = state.GetType().GetProperty("XamlItemRemovalPending", Instance);
            Assert.IsNotNull(pending, "Pass 2 can't tell that EmptyPage.xaml was removed: the saved state records no pending removal.");
            Assert.AreEqual(true, pending.GetValue(state), "Pass 2 can't tell that EmptyPage.xaml was removed.");
        }

        // Negative control: two XAML files of one class share the generated code files.
        [TestMethod]
        public void RemovedPage_SharingClassWithLivePage_KeepsGeneratedCode()
        {
            WriteSavedState(Record("MainPage.xaml", "MainPage"), Record("MainPage.DeviceFamily-Xbox.xaml", "MainPage"));
            string[] mainFiles = CreateOutputs("MainPage.xaml.g.h", "MainPage.xaml.g.hpp");

            object compiler = CreateCompiler("CppWinRT", isPass1: true, "MainPage.xaml");
            CleanUpSavedState(compiler);

            Assert.IsFalse(SavedRecords(compiler).Contains("MainPage.DeviceFamily-Xbox.xaml"), "The removed file's saved-state record should be dropped.");
            foreach (string file in mainFiles)
            {
                Assert.IsTrue(File.Exists(file), "Generated code still used by MainPage.xaml was deleted: " + Path.GetFileName(file));
            }
        }

        // Several XAML files of one class write their code under the shortest file name. Removing that file
        // moves the class's code to the remaining file's name, so the old files are orphaned.
        [TestMethod]
        public void RemovedPage_NamingSharedClassCode_DeletesOldGeneratedHeaders()
        {
            WriteSavedState(Record("Foo.xaml", "Foo"), Record("Foo.Alt.xaml", "Foo"));
            string[] oldFiles = CreateOutputs("Foo.xaml.g.h", "Foo.xaml.g.hpp");

            object compiler = CreateCompiler("CppWinRT", isPass1: true, "Foo.Alt.xaml");
            CleanUpSavedState(compiler);

            Assert.IsFalse(SavedRecords(compiler).Contains("Foo.xaml"), "The removed file's saved-state record should be dropped.");
            foreach (string file in oldFiles)
            {
                Assert.IsFalse(File.Exists(file), "Generated code at the class's old location was left behind: " + Path.GetFileName(file));
            }
        }

        [TestMethod]
        public void RemovedPage_ReplacedByClasslessDictionary_DeletesGeneratedHeaders()
        {
            // OldPage.xaml previously used Link="EmptyPage.xaml". Its replacement has no x:Class,
            // so sharing the apparent output path does not make the old class's headers live.
            WriteSavedState(Record("OldPage.xaml", "EmptyPage"));
            File.Delete(Path.Combine(_projectDir, "OldPage.xaml"));
            File.WriteAllText(Path.Combine(_projectDir, "EmptyPage.xaml"),
                "<ResourceDictionary xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\" />");
            string[] oldFiles = CreateOutputs("EmptyPage.xaml.g.h", "EmptyPage.xaml.g.hpp");

            object compiler = CreateCompiler("CppWinRT", isPass1: true, "EmptyPage.xaml");
            CleanUpSavedState(compiler);

            Assert.IsFalse(SavedRecords(compiler).Contains("OldPage.xaml"), "The replaced page's saved-state record should be dropped.");
            foreach (string file in oldFiles)
            {
                Assert.IsFalse(File.Exists(file), "A classless replacement kept the removed page's generated code: " + Path.GetFileName(file));
            }
        }

        // Negative control: never delete files outside the current output folder (for example after OutputPath changed).
        [TestMethod]
        public void RemovedPage_OutsideOutputFolder_KeepsFiles()
        {
            string otherDir = Path.Combine(_projectDir, "Other");
            Directory.CreateDirectory(otherDir);
            string otherFile = Path.Combine(otherDir, "EmptyPage.xaml.g.h");
            File.WriteAllText(otherFile, "// generated");
            WriteSavedState(Record("MainPage.xaml", "MainPage"), RecordWithPrefix("EmptyPage.xaml", Path.Combine(otherDir, "EmptyPage")));

            object compiler = CreateCompiler("CppWinRT", isPass1: true, "MainPage.xaml");
            CleanUpSavedState(compiler);

            Assert.IsFalse(SavedRecords(compiler).Contains("EmptyPage.xaml"), "The removed page's saved-state record should be dropped.");
            Assert.IsTrue(File.Exists(otherFile), "A file outside the output folder was deleted.");
        }

        // Positive control for the two tests below: with nothing changed, an up-to-date project takes the
        // "nothing changed" shortcut, so DoExecute never creates the type universe.
        [TestMethod]
        public void UpToDateProject_TakesNoChangeShortcut()
        {
            foreach (bool isPass1 in new[] { true, false })
            {
                PrepareUpToDateProject(Record("MainPage.xaml", "MainPage"));
                Assert.IsFalse(RunAndCheckTypeUniverse(isPass1, out bool result), "Pass " + (isPass1 ? 1 : 2) + " should take the no-change shortcut.");
                Assert.IsTrue(result, "The no-change shortcut should succeed.");
            }
        }

        [TestMethod]
        public void RemovedPage_Pass1_SkipsNoChangeShortcut()
        {
            PrepareUpToDateProject(Record("MainPage.xaml", "MainPage"), Record("EmptyPage.xaml", "EmptyPage"));
            Assert.IsTrue(RunAndCheckTypeUniverse(isPass1: true, out _), "Pass 1 took the no-change shortcut after EmptyPage.xaml was removed.");
        }

        [TestMethod]
        public void RemovedPage_Pass2_SkipsNoChangeShortcutAndClearsPendingRemoval()
        {
            PrepareUpToDateProject(Record("MainPage.xaml", "MainPage"), Record("EmptyPage.xaml", "EmptyPage"));
            Assert.IsTrue(RunAndCheckTypeUniverse(isPass1: false, out _, out object compiler), "Pass 2 took the no-change shortcut after EmptyPage.xaml was removed.");

            object state = GetSaveState(compiler);
            Assert.AreEqual(false, state.GetType().GetProperty("XamlItemRemovalPending", Instance).GetValue(state), "Pass 2 should clear the pending removal once it regenerates the type info.");
        }

        // In a real build pass 1 has already dropped the record, so pass 2 only has the pending removal.
        [TestMethod]
        public void PendingRemoval_Pass2_SkipsNoChangeShortcut()
        {
            PrepareUpToDateProject(Record("MainPage.xaml", "MainPage"));
            File.WriteAllText(SavedStateFile, File.ReadAllText(SavedStateFile).Replace(
                "<ReferenceAssemblyList />", "<XamlItemRemovalPending>True</XamlItemRemovalPending><ReferenceAssemblyList />"));
            Assert.IsTrue(RunAndCheckTypeUniverse(isPass1: false, out _), "Pass 2 took the no-change shortcut although pass 1 had removed EmptyPage.xaml.");
        }

        // Negative control: nothing removed, nothing deleted, nothing pending.
        [TestMethod]
        public void NoRemovedPage_KeepsFilesAndRecords()
        {
            WriteSavedState(Record("MainPage.xaml", "MainPage"), Record("EmptyPage.xaml", "EmptyPage"));
            string[] files = CreateOutputs("MainPage.xaml.g.h", "EmptyPage.xaml.g.h");

            object compiler = CreateCompiler("CppWinRT", isPass1: true, "MainPage.xaml", "EmptyPage.xaml");
            CleanUpSavedState(compiler);

            Assert.IsTrue(SavedRecords(compiler).Contains("EmptyPage.xaml"), "A record for a page still in the project was dropped.");
            foreach (string file in files)
            {
                Assert.IsTrue(File.Exists(file), "Generated code of a page still in the project was deleted: " + Path.GetFileName(file));
            }
            object state = GetSaveState(compiler);
            PropertyInfo pending = state.GetType().GetProperty("XamlItemRemovalPending", Instance);
            Assert.IsTrue(pending == null || !(bool)pending.GetValue(state), "No removal should be pending.");
        }

        private void PrepareUpToDateProject(params string[] records)
        {
            WriteSavedState(records);
            DateTime later = DateTime.Now.AddMinutes(1);
            foreach (string file in CreateOutputs("XamlTypeInfo.g.cpp", "XamlTypeInfo.xaml.g.hpp", "MainPage.xaml.g.h", "MainPage.xaml.g.hpp", "MainPage.xaml"))
            {
                File.SetLastWriteTime(file, later);
            }
        }

        // Runs DoExecute and returns whether it got past the "nothing changed" shortcut, which is the point
        // where it creates the type universe. The test project has no references, so the full compile fails.
        private bool RunAndCheckTypeUniverse(bool isPass1, out bool result)
        {
            return RunAndCheckTypeUniverse(isPass1, out result, out _);
        }

        private bool RunAndCheckTypeUniverse(bool isPass1, out bool result, out object compiler)
        {
            compiler = CreateCompiler("CppWinRT", isPass1, "MainPage.xaml");
            Type compilerType = compiler.GetType();
            Set(compiler, "Fingerprint", true);
            Set(compiler, "FingerprintIgnorePaths", new string[0]);
            Set(compiler, "DisableXbfGeneration", true);
            Set(compiler, "ReferenceAssemblies", Activator.CreateInstance(typeof(List<>).MakeGenericType(
                compilerType.GetProperty("ReferenceAssemblies", Instance).PropertyType.GetGenericArguments()[0])));

            AttachLogger(compiler);

            FieldInfo typeUniverse = compilerType.GetField("s_typeUniverse", BindingFlags.Static | BindingFlags.NonPublic);
            MethodInfo unloadReferences = compilerType.GetMethod("UnloadReferences", Instance);
            unloadReferences.Invoke(compiler, null);

            try
            {
                result = (bool)compilerType.GetMethod("DoExecute", Instance).Invoke(compiler, null);
            }
            catch (TargetInvocationException)
            {
                result = false;
            }

            bool pastShortcut = typeUniverse.GetValue(null) != null;
            unloadReferences.Invoke(compiler, null);
            return pastShortcut;
        }

        // Gives the compiler the logger the compiler executable uses (it records the entries that the CompileXaml task
        // later logs to MSBuild) and returns its warnings.
        private static LoggedWarnings AttachLogger(object compiler)
        {
            object logger = Activator.CreateInstance(Compiler.GetType("Microsoft.UI.Xaml.Markup.Compiler.Executable.ConsoleLogger", true), true);
            Set(compiler, "Log", logger);
            return new LoggedWarnings((IList)logger.GetType().GetProperty("Entries", Instance).GetValue(logger));
        }

        private class LoggedWarnings
        {
            private readonly IList _entries;

            public LoggedWarnings(IList entries)
            {
                _entries = entries;
            }

            public List<string> Messages
            {
                get
                {
                    List<string> messages = new List<string>();
                    foreach (object entry in _entries)
                    {
                        if (entry.GetType().GetProperty("Type").GetValue(entry).ToString() == "Warning")
                        {
                            messages.Add((string)entry.GetType().GetProperty("Message").GetValue(entry));
                        }
                    }
                    return messages;
                }
            }
        }

        private static ICollection<string> PendingOrphanedCode(object compiler)
        {
            object state = GetSaveState(compiler);
            PropertyInfo pending = state.GetType().GetProperty("PendingOrphanedCode", Instance);
            Assert.IsNotNull(pending, "The saved state can't keep a removed item's code path pending, so a later build can't retry the delete.");
            return new List<string>(((IDictionary)pending.GetValue(state)).Keys.Cast<string>());
        }

        private string Record(string xamlFile, string baseName)
        {
            return RecordWithPrefix(xamlFile, Path.Combine(OutputDir, baseName));
        }

        private string RecordWithPrefix(string xamlFile, string prefix)
        {
            File.WriteAllText(Path.Combine(_projectDir, xamlFile), "<Page />");
            long ticks = File.GetLastWriteTime(Path.Combine(_projectDir, xamlFile)).Ticks;
            return string.Format(
                "<XamlSourceFileData XamlFileName=\"{0}\" ClassFullName=\"App.{1}\" GeneratedCodePathPrefix=\"{2}\" XamlFileTimeAtLastCompileInTicks=\"{3}\" HasBoundEventAssignments=\"False\" />",
                Escape(xamlFile), Escape(Path.GetFileNameWithoutExtension(prefix)), Escape(prefix), ticks);
        }

        private static string Escape(string value)
        {
            return System.Security.SecurityElement.Escape(value);
        }

        private void WriteSavedState(params string[] records)
        {
            // Saved with the current (default) feature flags so that they don't count as a change.
            Type flagsType = Compiler.GetType("Microsoft.UI.Xaml.Markup.Compiler.FeatureCtrlFlags", true);
            File.WriteAllText(SavedStateFile,
                "<?xml version=\"1.0\" encoding=\"utf-8\"?><XamlCompilerSaveState><XamlFeatureControlFlags>" + Enum.ToObject(flagsType, 0) +
                "</XamlFeatureControlFlags><EnabledXamlOptionalChanges /><DisabledXamlOptionalChanges />" +
                "<ReferenceAssemblyList /><XamlSourceFileDataList>" + string.Concat(records) + "</XamlSourceFileDataList></XamlCompilerSaveState>");
        }

        private string[] CreateOutputs(params string[] names)
        {
            string[] paths = new string[names.Length];
            for (int i = 0; i < names.Length; i++)
            {
                paths[i] = Path.Combine(OutputDir, names[i]);
                File.WriteAllText(paths[i], "// generated");
            }
            return paths;
        }

        private object CreateCompiler(string language, bool isPass1, params string[] pages)
        {
            Type compileXamlType = Compiler.GetType("Microsoft.UI.Xaml.Markup.Compiler.CompileXamlInternal", true);
            Type languageType = Compiler.GetType("Microsoft.UI.Xaml.Markup.Compiler.Language", true);
            Type savedStateType = Compiler.GetType("Microsoft.UI.Xaml.Markup.Compiler.SavedStateManager", true);
            Type fileServiceType = Compiler.GetType("Microsoft.UI.Xaml.Markup.Compiler.BuildTaskFileService", true);
            // XamlPages is an IList<IFileItem>; IFileItem and MSBuildItem live in the MSBuildInterop assembly.
            Type fileItemInterface = compileXamlType.GetProperty("XamlPages", Instance).PropertyType.GetGenericArguments()[0];
            Type fileItemType = fileItemInterface.Assembly.GetType("Microsoft.UI.Xaml.Markup.Compiler.MSBuildInterop.MSBuildItem", true);

            object compiler = Activator.CreateInstance(compileXamlType, true);
            Set(compiler, "Language", languageType.GetMethod("Parse", BindingFlags.Static | BindingFlags.Public).Invoke(null, new object[] { language }));
            Set(compiler, "ProjectPath", Path.Combine(_projectDir, "App.proj"));
            Set(compiler, "OutputPath", OutputDir);
            Set(compiler, "IsPass1", isPass1);
            Set(compiler, "TaskFileService", Activator.CreateInstance(fileServiceType, Instance, null, new object[] { language == "C#" ? ".cs" : ".cpp" }, null));
            Set(compiler, "SaveState", savedStateType.GetMethod("Load", BindingFlags.Static | BindingFlags.Public).Invoke(null, new object[] { SavedStateFile }));

            IList items = (IList)Activator.CreateInstance(typeof(List<>).MakeGenericType(fileItemInterface));
            foreach (string page in pages)
            {
                object item = Activator.CreateInstance(fileItemType);
                Set(item, "ItemSpec", page);
                Set(item, "FullPath", Path.Combine(_projectDir, page));
                items.Add(item);
            }
            Set(compiler, "XamlPages", items);
            return compiler;
        }

        private static void Set(object target, string property, object value)
        {
            target.GetType().GetProperty(property, Instance).SetValue(target, value);
        }

        private static object GetSaveState(object compiler)
        {
            return compiler.GetType().GetProperty("SaveState", Instance).GetValue(compiler);
        }

        private static void CleanUpSavedState(object compiler)
        {
            compiler.GetType().GetMethod("CleanUpSavedState", Instance).Invoke(compiler, null);
        }

        private static void SaveState(object compiler)
        {
            object state = GetSaveState(compiler);
            state.GetType().GetMethod("Save", Instance).Invoke(state, null);
        }

        private static ICollection<string> SavedRecords(object compiler)
        {
            object state = GetSaveState(compiler);
            IDictionary perFile = (IDictionary)state.GetType().GetProperty("XamlPerFileInfo", Instance).GetValue(state);
            List<string> keys = new List<string>();
            foreach (object key in perFile.Keys)
            {
                keys.Add((string)key);
            }
            return keys;
        }
    }
}
