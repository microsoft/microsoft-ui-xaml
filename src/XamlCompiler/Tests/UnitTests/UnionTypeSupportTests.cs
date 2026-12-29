// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using System;
using System.Collections.Generic;
using System.Linq;
using System.Reflection;
using System.Text.RegularExpressions;
using Microsoft.VisualStudio.TestTools.UnitTesting;
using Win8Xaml.CompilerProxies;

namespace UnitTests
{
    /// <summary>
    /// Tests for the C# union types support, which unwraps the union items given to the templates that bind to their cases.
    /// </summary>
    [TestClass]
    public class UnionTypeSupportTests
    {
        private const string LibManagedDllNamespace = "LibManagedDll.";

        TestHelper _testHelper;

        [TestInitialize]
        public void SchemaInit()
        {
            _testHelper = new TestHelper();
        }

        private static string Template(string dataType)
        {
            return $@"<ContentControl>
            <ContentControl.ContentTemplate>
                <DataTemplate x:DataType='dll:{dataType}'>
                    <TextBlock Text='{{x:Bind Name}}'/>
                </DataTemplate>
            </ContentControl.ContentTemplate>
        </ContentControl>";
        }

        private static string Templates(params string[] dataTypes)
        {
            return "<StackPanel>" + string.Concat(dataTypes.Select(Template)) + "</StackPanel>";
        }

        private static int CountUnwrapHelpers(string code)
        {
            return Regex.Matches(code, Regex.Escape("private static global::System.Object UnwrapUnion(")).Count;
        }

        private static bool HasUnwrapHelperFor(string code, string dataType)
        {
            return code.Contains($"!(value is global::LibManagedDll.{dataType}) &&");
        }

        // Gets a type from the test assembly, as the compiler sees it (and not as a runtime type)
        private static Type GetTestType(Assembly testAssembly, string name)
        {
            return testAssembly.GetType(LibManagedDllNamespace + name, true);
        }

        // Generates the code for the given XAML, with the union support created from the (compiler) test assembly
        private string GenerateCode(string xaml, Func<Assembly, object> createUnionTypes)
        {
            string page = $@"
<Page xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
    xmlns:dll='using:LibManagedDll'
    x:Class='LibManagedDll.BindPathParserClass'>
    {xaml}
</Page>";

            DirectUISchemaContext schema = _testHelper.LoadSchema(SchemaMode.ManagedRuntime | SchemaMode.LoadUserDll);
            var context = new CodeGeneratorProjectContext(new Version(KnownVersions.Latest), "CSharpUnionItems");
            context.ProjectInfo.UsingCSWinRT = true;
            context.ProjectInfo.UnionTypes = createUnionTypes(schema.UserAssemblies[0]);

            List<FileNameAndContentPair> pairs = _testHelper.GenerateCodeBehind(
                context, new List<string> { page }, schema, CodeGenLanguage.CSharp);

            Assert.AreEqual(1, pairs.Count);
            return pairs[0].Contents;
        }

        // Generates the code for templates, with the unions the project can see found by scanning the given types
        private string GenerateCodeForUnions(string xaml, params string[] unionTypes)
        {
            return GenerateCode(xaml, testAssembly =>
                UnionTypeSupport.CreateInstanceFromTypes(unionTypes.Select(name => GetTestType(testAssembly, name)).ToList()));
        }

        [TestMethod]
        public void Codegen_DataTemplateUnwrapsUnionItemsOnce()
        {
            // The test assembly defines IUnion, and (as a library) the unions the project could be handed aren't known
            string code = GenerateCode(Templates("UnionDog"), testAssembly =>
                UnionTypeSupport.Create(new[] { testAssembly }, new Assembly[0], true));

            // The helper checks the declared data type first, so values that already match are never unwrapped
            StringAssert.Contains(code,
                "!(value is global::LibManagedDll.UnionDog) && " +
                "value is global::System.Runtime.CompilerServices.IUnion union)");

            // Each time the item is read as the data type it is unwrapped, but never twice (it's only a single level)
            StringAssert.Contains(code, "newDataRoot = UnwrapUnion(newDataRoot);");
            StringAssert.Contains(code, "As<global::LibManagedDll.UnionDog>(UnwrapUnion(item))");
            Assert.IsFalse(code.Contains("item = UnwrapUnion(item);"), code);
            Assert.AreEqual(1, CountUnwrapHelpers(code));
        }

        [TestMethod]
        public void Codegen_UnwrappingRequiresIUnion()
        {
            // None of the assemblies defines IUnion
            string code = GenerateCode(Templates("UnionDog"), testAssembly =>
                UnionTypeSupport.Create(new Assembly[0], new Assembly[0], false));

            Assert.IsFalse(code.Contains("UnwrapUnion"), code);
            Assert.IsFalse(code.Contains("IUnion"), code);
        }

        [TestMethod]
        public void Codegen_UnwrappingIsEmittedForLibraries()
        {
            // A library can be consumed by projects defining unions that can't be seen from here
            string code = GenerateCode(Templates("UnionDog"), testAssembly =>
                UnionTypeSupport.Create(new[] { testAssembly }, new Assembly[0], true));

            Assert.AreEqual(1, CountUnwrapHelpers(code), code);
        }

        [TestMethod]
        public void Codegen_UnwrappingIsSkippedWithoutUnions()
        {
            // The project can see no unions, so no template can be handed one
            string code = GenerateCode(Templates("UnionDog"), testAssembly =>
                UnionTypeSupport.Create(new[] { testAssembly }, new Assembly[0], false));

            Assert.IsFalse(code.Contains("UnwrapUnion"), code);
        }

        [TestMethod]
        public void Codegen_UnwrappingSkipsPageRoots()
        {
            string code = GenerateCode("<TextBlock Text='{x:Bind StringProperty}'/>", testAssembly =>
                UnionTypeSupport.Create(new[] { testAssembly }, new Assembly[0], true));

            Assert.IsFalse(code.Contains("UnwrapUnion"), code);
        }

        [TestMethod]
        public void Codegen_UnwrappingReadsCaseTypesTakenByIn()
        {
            // The only union with a 'UnionInBird' case takes it by 'in' (reported as a by-ref type), and 'UnionDog' is no case
            string code = GenerateCodeForUnions(Templates("UnionInBird", "UnionDog"), "UnionWithInConstructor");

            Assert.AreEqual(1, CountUnwrapHelpers(code), code);
            Assert.IsTrue(HasUnwrapHelperFor(code, "UnionInBird"), code);
        }

        [TestMethod]
        public void Codegen_UnwrappingReadsCaseTypesFromUnionMemberProviders()
        {
            // The cases of this union are the 'Create' methods of its provider (one taking its value by 'in', and one inherited), and its constructor
            string code = GenerateCodeForUnions(
                Templates("UnionProvidedCat", "UnionProvidedBird", "UnionProvidedBase", "UnionProvidedConstructed", "UnionDog"),
                "UnionWithProvider");

            Assert.AreEqual(4, CountUnwrapHelpers(code), code);
            Assert.IsTrue(HasUnwrapHelperFor(code, "UnionProvidedCat"), code);
            Assert.IsTrue(HasUnwrapHelperFor(code, "UnionProvidedBird"), code);
            Assert.IsTrue(HasUnwrapHelperFor(code, "UnionProvidedBase"), code);
            Assert.IsTrue(HasUnwrapHelperFor(code, "UnionProvidedConstructed"), code);
        }

        [TestMethod]
        public void Codegen_UnwrappingReadsNullableCaseTypesAsTheirUnderlyingType()
        {
            // The 'UnionStruct?' case is a case for 'UnionStruct' templates, and doesn't make every template look like a case (nullables are generic)
            string code = GenerateCodeForUnions(Templates("UnionStruct", "UnionDog"), "UnionWithNullable");

            Assert.AreEqual(1, CountUnwrapHelpers(code), code);
            Assert.IsTrue(HasUnwrapHelperFor(code, "UnionStruct"), code);
        }

        [TestMethod]
        public void Codegen_UnwrappingIsEmittedWhenUnionIsNotMarkedAsUnion()
        {
            // This type implements IUnion, but without [Union] nothing guarantees it follows the pattern the cases are read from
            string code = GenerateCodeForUnions(Templates("UnionInBird", "UnionDog"), "UnionWithoutAttribute");

            Assert.AreEqual(2, CountUnwrapHelpers(code), code);
        }

        [TestMethod]
        public void CanDefineUnions_SkipsAssembliesThatNeverDefineUnions()
        {
            Assembly testAssembly = _testHelper.LoadSchema(SchemaMode.ManagedRuntime | SchemaMode.LoadUserDll).UserAssemblies[0];
            Assembly systemAssembly = GetTestType(testAssembly, "UnionDog").BaseType.Assembly;
            Assembly winmdAssembly = _testHelper.LoadSchema(SchemaMode.ManagedRuntime | SchemaMode.LoadUserWinmd).UserAssemblies[0];

            Assert.IsTrue(UnionTypeSupport.CanDefineUnions(testAssembly), "an app or library assembly can define unions");
            Assert.IsFalse(UnionTypeSupport.CanDefineUnions(systemAssembly), "the BCL doesn't define unions");
            Assert.IsFalse(UnionTypeSupport.CanDefineUnions(winmdAssembly), "WinRT metadata can't define unions");
        }

        [TestMethod]
        public void IsBclAssembly_OnlyAcceptsEachNameWithTheKeysItIsExpectedToHave()
        {
            const string MSCorLib = "b77a5c561934e089";
            const string SystemRuntime = "b03f5f7f11d50a3a";
            const string SystemMemory = "cc7b13ffcd2ddd51";
            const string WindowsBase = "31bf3856ad364e35";
            const string CoreLib = "7cec85d7bea7798e";

            var cases = new[]
            {
                new { Name = "mscorlib", Token = MSCorLib, IsBcl = true },
                new { Name = "mscorlib", Token = SystemRuntime, IsBcl = false },
                new { Name = "System", Token = MSCorLib, IsBcl = true },
                new { Name = "System.Core", Token = MSCorLib, IsBcl = true },
                new { Name = "System", Token = SystemRuntime, IsBcl = false },
                new { Name = "System.Runtime", Token = SystemRuntime, IsBcl = true },
                new { Name = "System.Xaml", Token = MSCorLib, IsBcl = true },
                new { Name = "System.Memory", Token = SystemMemory, IsBcl = true },
                new { Name = "System.Private.CoreLib", Token = CoreLib, IsBcl = true },
                new { Name = "System.Private.CoreLib", Token = SystemRuntime, IsBcl = false },
                new { Name = "netstandard", Token = SystemMemory, IsBcl = true },
                new { Name = "netstandard", Token = MSCorLib, IsBcl = false },
                new { Name = "WindowsBase", Token = WindowsBase, IsBcl = true },
                new { Name = "WindowsBase", Token = MSCorLib, IsBcl = false },
                new { Name = "Microsoft.CSharp", Token = SystemRuntime, IsBcl = true },
                new { Name = "Microsoft.VisualBasic.Core", Token = SystemRuntime, IsBcl = true },
                new { Name = "Microsoft.CSharp", Token = WindowsBase, IsBcl = false },
                new { Name = "System.Custom", Token = WindowsBase, IsBcl = false },
                new { Name = "MyApp", Token = MSCorLib, IsBcl = false },
            };

            foreach (var testCase in cases)
            {
                var name = new AssemblyName(testCase.Name);
                name.SetPublicKeyToken(Enumerable.Range(0, testCase.Token.Length / 2).Select(i => Convert.ToByte(testCase.Token.Substring(i * 2, 2), 16)).ToArray());

                Assert.AreEqual(testCase.IsBcl, UnionTypeSupport.IsBclAssembly(name), testCase.Name + " with " + testCase.Token);
            }

            Assert.IsFalse(UnionTypeSupport.IsBclAssembly(new AssemblyName("mscorlib")), "an assembly without a key token isn't from the BCL");
        }

        [TestMethod]
        public void AreProvablyDisjoint_OnlyRulesOutTypesThatCantOverlap()
        {
            Assembly testAssembly = _testHelper.LoadSchema(SchemaMode.ManagedRuntime | SchemaMode.LoadUserDll).UserAssemblies[0];

            var cases = new[]
            {
                new { First = "UnionDog", Second = "UnionInBird", Disjoint = true, Reason = "unrelated classes" },
                new { First = "UnionAnimalBase", Second = "UnionAnimalDerived", Disjoint = false, Reason = "a class and a derived class" },
                new { First = "UnionAnimalBase", Second = "IUnionAnimal", Disjoint = false, Reason = "a class and an interface it implements" },
                new { First = "UnionSealedCat", Second = "IUnionAnimal", Disjoint = true, Reason = "a sealed class and an interface it doesn't implement" },
                new { First = "UnionStruct", Second = "IUnionAnimal", Disjoint = true, Reason = "a struct and an interface it doesn't implement" },
                new { First = "UnionDog", Second = "IUnionAnimal", Disjoint = false, Reason = "an unsealed class could have a derived class implementing the interface" },
                new { First = "IUnionAnimal", Second = "IUnionOther", Disjoint = false, Reason = "two interfaces could be implemented by the same type" },
                new { First = "UnionBox`1", Second = "UnionDog", Disjoint = false, Reason = "generic types can't be matched" },
            };

            foreach (var test in cases)
            {
                Type first = GetTestType(testAssembly, test.First);
                Type second = GetTestType(testAssembly, test.Second);

                // The result can't depend on the order of the types
                Assert.AreEqual(test.Disjoint, UnionTypeSupport.AreProvablyDisjoint(first, second), test.Reason);
                Assert.AreEqual(test.Disjoint, UnionTypeSupport.AreProvablyDisjoint(second, first), test.Reason);
            }
        }

        [TestMethod]
        public void AreProvablyDisjoint_DoesNotRuleOutArrays()
        {
            Assembly testAssembly = _testHelper.LoadSchema(SchemaMode.ManagedRuntime | SchemaMode.LoadUserDll).UserAssemblies[0];

            // An array of a type deriving from both types is an instance of both array types, as arrays are covariant
            Type animals = GetTestType(testAssembly, "IUnionAnimal").MakeArrayType();
            Type others = GetTestType(testAssembly, "IUnionOther").MakeArrayType();

            Assert.IsFalse(UnionTypeSupport.AreProvablyDisjoint(animals, others));
        }
    }
}
