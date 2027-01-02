// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Reflection.Emit;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.VisualStudio.TestTools.UnitTesting;
using Win8Xaml.CompilerProxies;

namespace UnitTests
{
    // Tests for EnableOptimizedXamlTypeInfo: C# type info which all instances of a XamlMetaDataProvider share.
    [TestClass]
    public class TypeInfoSharingTests
    {
        // Leaf <- MidA, MidB <- Top <- App. The list of an assembly has all providers it can reach, like in a real project.
        private static readonly string[] Graph = { "Leaf", "MidA", "MidB", "Top", "App" };

        private static readonly Dictionary<string, string[]> References = new Dictionary<string, string[]>
        {
            { "Leaf", new string[0] },
            { "MidA", new[] { "Leaf" } },
            { "MidB", new[] { "Leaf" } },
            { "Top", new[] { "Leaf", "MidA", "MidB" } },
            { "App", new[] { "Leaf", "MidA", "MidB", "Top" } },
        };

        private TestHelper _testHelper;
        private DirectUISchemaContext _schema;

        [TestInitialize]
        public void TestInitialize()
        {
            _testHelper = new TestHelper();
            _schema = _testHelper.LoadSchema(SchemaMode.ManagedRuntime | SchemaMode.LoadUserDll);
        }

        [TestMethod]
        public void MissingTypesAreSearchedOncePerAssembly()
        {
            const string body = @"
                foreach (string name in new[] { ""Missing.A"", ""Missing.B"", ""Missing.C"" })
                {
                    Calls = 0;
                    AssertEqual(null, app.GetXamlType(new string(name.ToCharArray())));
                    AssertEqual(ExpectedCalls, Calls);
                }
                foreach (Type type in new[] { typeof(int), typeof(Guid), typeof(Harness) })
                {
                    Calls = 0;
                    AssertEqual(null, app.GetXamlType(type));
                    AssertEqual(ExpectedCalls, Calls);
                }";

            // Every assembly asks HandwrittenProvider once for each of its own instances.
            RunScenario(isOptimized: false, body.Replace("ExpectedCalls", "12"));
            RunScenario(isOptimized: true, body.Replace("ExpectedCalls", "5"));
        }

        [TestMethod]
        [DataRow(false)]
        [DataRow(true)]
        public void LookupsHaveTheSameResults(bool isOptimized)
        {
            RunScenario(isOptimized, @"
                foreach (Type type in new[] { typeof(TypeInfoGraph.Leaf.LeafType), typeof(TypeInfoGraph.MidA.MidAType), typeof(TypeInfoGraph.MidB.MidBType), typeof(TypeInfoGraph.Top.TopType), typeof(TypeInfoGraph.App.AppType) })
                {
                    IXamlType byName = app.GetXamlType(type.FullName);
                    AssertEqual(type, byName.UnderlyingType);
                    AssertEqual(type.FullName, byName.FullName);
                    AssertEqual(type, byName.ActivateInstance().GetType());
                    AssertEqual(byName, app.GetXamlType(type));
                }
                AssertEqual(""TypeInfoGraph.Leaf.LeafType"", app.GetXamlType(typeof(TypeInfoGraph.MidA.MidAType)).BaseType.FullName);
                AssertEqual(""String"", app.GetXamlType(typeof(TypeInfoGraph.Leaf.LeafType)).GetMember(""Text"").Type.FullName);

                // The first constructible result wins, otherwise the last one that is not constructible.
                var results = new Queue<IXamlType>(new[] { new FakeType(""Fake"", typeof(Guid), false), new FakeType(""Fake"", typeof(Guid), true) });
                FakeType constructible = (FakeType)results.Last();
                Answer = key => results.Count > 0 ? results.Dequeue() : null;
                AssertEqual(constructible, app.GetXamlType(""Fake""));
                Answer = key => null;
                AssertEqual(constructible, app.GetXamlType(""Fake""));

                var first = new FakeType(""First"", typeof(Stream), false);
                Answer = key => first;
                AssertEqual(""TypeInfoGraph.Leaf.LeafKind"", app.GetXamlType(""TypeInfoGraph.Leaf.LeafKind"").FullName);
                AssertEqual(first, app.GetXamlType(""Other""));");
        }

        // Different types can have the same name, and one type can have several. Consumers that share the type info can't
        // change each other's answers, whatever they ask for first.
        [TestMethod]
        public void AnswersDoNotDependOnEarlierLookups()
        {
            RunScenario(isOptimized: true, @"
                var byName = new FakeType(""Same"", typeof(Guid), true);
                var byAlias = new FakeType(""Same"", typeof(Guid), true);
                var byType = new FakeType(""Same"", typeof(Guid), true);
                var byOtherType = new FakeType(""Same"", typeof(Stream), true);
                Answer = key => key is ""Same"" ? byName : key is ""Alias"" ? byAlias : key is Type type && type == typeof(Guid) ? byType : byOtherType;
                for (int i = 0; i < 2; i++)
                {
                    AssertEqual(byOtherType, app.GetXamlType(typeof(Stream)));
                    AssertEqual(byAlias, app.GetXamlType(""Alias""));
                    AssertEqual(byName, app.GetXamlType(""Same""));
                    AssertEqual(byType, app.GetXamlType(typeof(Guid)));
                }");
        }

        [TestMethod]
        [DataRow(false)]
        [DataRow(true)]
        public void FailedLookupsAreNotRemembered(bool isOptimized)
        {
            RunScenario(isOptimized, @"
                Answer = key => throw new InvalidOperationException();
                foreach (Func<IXamlType> lookup in new Func<IXamlType>[] { () => app.GetXamlType(""Failing""), () => app.GetXamlType(typeof(Guid)) })
                {
                    bool hasFailed = false;
                    try { lookup(); } catch (InvalidOperationException) { hasFailed = true; }
                    AssertEqual(true, hasFailed);
                }
                var byName = new FakeType(""Failing"", typeof(Stream), true);
                var byType = new FakeType(""Other"", typeof(Guid), true);
                Answer = key => key is Type ? byType : byName;
                AssertEqual(byName, app.GetXamlType(""Failing""));
                AssertEqual(byType, app.GetXamlType(typeof(Guid)));");
        }

        // All threads share the type info, so a provider that waits for another thread would deadlock if a lock was held.
        [TestMethod]
        public void NoLockIsHeldWhileCallingOtherProviders()
        {
            RunScenario(isOptimized: true, @"
                bool hasFinished = false;
                Answer = key =>
                {
                    if (key is ""Outer"" && !hasFinished)
                    {
                        var thread = new Thread(() => app.GetXamlType(typeof(TypeInfoGraph.MidA.MidAType)));
                        thread.IsBackground = true;
                        thread.Start();
                        hasFinished = thread.Join(30000);
                        AssertEqual(true, hasFinished);
                    }
                    return null;
                };
                AssertEqual(null, app.GetXamlType(""Outer""));
                AssertEqual(true, hasFinished);");
        }

        [TestMethod]
        public void TypeInfoIsOnlySharedIfAllProvidersAreFixed()
        {
            foreach (bool isLibrary in new[] { false, true })
            {
                string original = GenerateTypeInfo("Top", isLibrary, isOptimized: false, hasOnlyFixedProviders: true);
                Assert.IsFalse(original.Contains("ThreadStatic"));

                string shared = GenerateTypeInfo("Top", isLibrary, isOptimized: true, hasOnlyFixedProviders: true);
                Assert.IsTrue(shared.Contains("private static readonly global::TypeInfoGraph.Top.Top_XamlTypeInfo.XamlTypeInfoProvider _provider"));

                // Nobody asks an app many times for the same type.
                Assert.AreEqual(isLibrary, shared.Contains("ThreadStatic"));

                Assert.AreEqual(original, GenerateTypeInfo("Top", isLibrary, isOptimized: true, hasOnlyFixedProviders: false));
            }

            // Each instance has its own list of providers.
            Assert.AreEqual(
                GenerateTypeInfo("Top", isLibrary: true, isOptimized: false, hasOnlyFixedProviders: true, codeGenFlags: "DoNotGenerateOtherProviders"),
                GenerateTypeInfo("Top", isLibrary: true, isOptimized: true, hasOnlyFixedProviders: true, codeGenFlags: "DoNotGenerateOtherProviders"));
        }

        [TestMethod]
        public void ProvidersAreOnlyFixedIfNothingUnknownIsBehindThem()
        {
            Assembly library = _schema.UserAssemblies[0];
            Type generated = library.GetType("TypeInfoGraph.MidA.MidA_XamlTypeInfo.XamlMetaDataProvider");
            Type handwritten = library.GetType("TypeInfoGraph.HandwrittenProvider");

            Assembly compiler = Assembly.LoadFrom(ProxyHelper.XamlCompilerPath);
            MethodInfo isReferenceAssembly = compiler.GetTypes().Single(type => type.Name == "AssemblyExtensions" && type.GetMethod("IsReferenceAssembly") != null)
                .GetMethod("IsReferenceAssembly");
            Assembly systemAssembly = library.GetType("LibManagedDll.PrimitiveHolder").GetProperty("UInt16Prop").PropertyType.Assembly;
            Assert.IsTrue((bool)isReferenceAssembly.Invoke(null, new object[] { systemAssembly }));
            Assert.IsFalse((bool)isReferenceAssembly.Invoke(null, new object[] { library }));

            List<Assembly> references = GetReferences(library)
                .Select(name => (Assembly)AssemblyBuilder.DefineDynamicAssembly(new AssemblyName(name.Name), AssemblyBuilderAccess.Run))
                .ToList();
            Assert.AreNotEqual(0, references.Count);

            Assert.IsTrue(TypeInfoCollector.HaveOnlyFixedAnswers(new Type[0], references));
            Assert.IsTrue(TypeInfoCollector.HaveOnlyFixedAnswers(new[] { generated }, references));
            Assert.IsFalse(TypeInfoCollector.HaveOnlyFixedAnswers(new[] { generated, handwritten }, references));

            // The library could use a handwritten provider from the assembly that isn't visible.
            Assert.IsFalse(TypeInfoCollector.HaveOnlyFixedAnswers(new[] { generated }, references.Skip(1).ToList()));
            Assert.IsFalse(TypeInfoCollector.HaveOnlyFixedAnswers(new[] { generated }, references, references[0].GetName().Name));
        }

        // A provider that doesn't share its type info stores the answers of other providers under both keys. If two types had the
        // same name, an answer could depend on what another consumer asked for before, or the provider could throw.
        [TestMethod]
        public void OlderProvidersAreOnlyFixedIfTypeNamesAreUnique()
        {
            Assembly library = _schema.UserAssemblies[0];
            object universe = library.GetType().GetProperty("TypeUniverse").GetValue(library);
            MethodInfo resolve = universe.GetType().GetMethod("ResolveAssembly", new[] { typeof(AssemblyName) });
            const string satelliteName = "LibManagedDllSatellite";
            List<Assembly> visible = GetReferences(library)
                .Where(name => name.Name != satelliteName)
                .Select(name => (Assembly)resolve.Invoke(universe, new object[] { name }))
                .Append(library)
                .ToList();

            // The other tests share the universe of the library, so the satellite gets its own.
            var satelliteUniverse = new XamlTypeUniverse(true);
            satelliteUniverse.LoadAssemblyFromFile(visible.Single(assembly => assembly.GetName().Name == "System.Runtime").Location);
            visible.Add(satelliteUniverse.LoadAssemblyFromFile(
                Path.Combine(Path.GetDirectoryName(ProxyHelper.XamlCompilerPath), satelliteName + ".dll")));

            const string libraryName = "LibManagedDll";
            string[] references = visible.Select(assembly => assembly.GetName().Name).Where(name => name != libraryName).ToArray();

            // This includes all public types of .NET, the Windows SDK and WinUI.
            Assert.IsTrue(TypeInfoCollector.HaveUniqueTypeNames(visible, new string[0], references));

            // Static classes can be in the type info if they have attached properties. Internal types only are in the one of their own assembly.
            Assert.IsTrue(TypeInfoCollector.HaveUniqueTypeNames(visible, new[] { libraryName }, new[] { satelliteName }));
            Assert.IsTrue(TypeInfoCollector.HaveUniqueTypeNames(visible, new[] { satelliteName }, new string[0]));
            Assert.IsFalse(TypeInfoCollector.HaveUniqueTypeNames(visible, new[] { libraryName, satelliteName }, new string[0]));

            // The library has a type with the standard name of System.UInt16.
            Assert.IsFalse(TypeInfoCollector.HaveUniqueTypeNames(visible, new[] { libraryName }, references));
            Type older = library.GetType("TypeInfoGraph.Leaf.Leaf_XamlTypeInfo.XamlMetaDataProvider");
            Type shared = library.GetType("TypeInfoGraph.MidA.MidA_XamlTypeInfo.XamlMetaDataProvider");
            Assert.IsTrue(TypeInfoCollector.HaveOnlyFixedAnswers(new[] { shared }, visible));
            Assert.IsFalse(TypeInfoCollector.HaveOnlyFixedAnswers(new[] { shared, older }, visible));
        }

        // The first type with the name has to win for each instance, even if another one was asked for the second type before.
        [TestMethod]
        public void TypeInfoIsNotSharedIfTypesHaveTheSameName()
        {
            TypeInfoCollector collector = CollectType("Leaf");
            Assembly library = _schema.UserAssemblies[0];
            Type userType = library.GetType("UInt16");
            Type systemType = library.GetType("LibManagedDll.PrimitiveHolder").GetProperty("UInt16Prop").PropertyType;
            collector.SchemaInfo.AddType(new DirectUIXamlType(userType, _schema));
            StringAssert.Contains(GenerateTypeInfo("Leaf", collector, isLibrary: true, isOptimized: true, codeGenFlags: null), "ThreadStatic");

            collector.SchemaInfo.AddType(new DirectUIXamlType(systemType, _schema));
            Assert.AreEqual(
                GenerateTypeInfo("Leaf", collector, isLibrary: true, isOptimized: false, codeGenFlags: null),
                GenerateTypeInfo("Leaf", collector, isLibrary: true, isOptimized: true, codeGenFlags: null));
        }

        private static AssemblyName[] GetReferences(Assembly assembly)
        {
            return (AssemblyName[])Assembly.LoadFrom(ProxyHelper.XamlCompilerPath)
                .GetType("Microsoft.UI.Xaml.Markup.Compiler.Lmr.LmrReflection", true)
                .GetMethod("GetReferencedAssembliesLmr", BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic)
                .Invoke(null, new object[] { assembly });
        }

        private TypeInfoCollector CollectType(string assembly)
        {
            return _testHelper.CollectTypes($@"
<Page
    xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
    xmlns:local='using:TypeInfoGraph.{assembly}'>
    <Page.Resources>
        <local:{assembly}Type x:Key='key'/>
    </Page.Resources>
</Page>", _schema);
        }

        private string GenerateTypeInfo(string assembly, bool isLibrary, bool isOptimized, bool hasOnlyFixedProviders, string codeGenFlags = null)
        {
            TypeInfoCollector collector = CollectType(assembly);
            XamlSchemaCodeInfo schemaInfo = collector.SchemaInfo;
            Assembly library = _schema.UserAssemblies[0];
            schemaInfo.SetOtherMetadataProviders(_schema, new[] { "TypeInfoGraph.HandwrittenProvider" }
                .Concat(References[assembly].Select(name => $"TypeInfoGraph.{name}.{name}_XamlTypeInfo.XamlMetaDataProvider"))
                .Select(name => library.GetType(name, true)));
            schemaInfo.HasOnlyFixedMetadataProviders = hasOnlyFixedProviders;
            return GenerateTypeInfo(assembly, collector, isLibrary, isOptimized, codeGenFlags);
        }

        private string GenerateTypeInfo(string assembly, TypeInfoCollector collector, bool isLibrary, bool isOptimized, string codeGenFlags)
        {
            var context = new CodeGeneratorProjectContext(new Version(KnownVersions.Latest), assembly);
            context.IsLibrary = isLibrary;
            context.RootNamespace = "TypeInfoGraph." + assembly;
            context.ProjectInfo.UsingCSWinRT = true;
            context.ProjectInfo.EnableOptimizedXamlTypeInfo = isOptimized;
            if (codeGenFlags != null)
            {
                context.ProjectInfo.SetCodeGenFlags(codeGenFlags);
            }

            List<FileNameAndContentPair> files = _testHelper.GenerateTypeInfo(
                false,
                collector.SchemaInfo,
                context.ProjectInfo,
                new ClassName("TypeInfoGraph.App.App"),
                CodeGenLanguage.CSharp);
            Assert.AreEqual(1, files.Count);
            return files[0].Contents;
        }

        /// <summary>
        /// Compiles the generated type info of the whole graph and runs lookups with it.
        /// This needs dynamic compilation: the code under test is the output of the compiler, and only running it can show how
        /// often providers are called, that no lock is held, and that the results are the same. A checked in project can't be
        /// used instead, because every generated provider also creates the native ones of WinUI, which need a XAML app.
        /// </summary>
        private void RunScenario(bool isOptimized, string body)
        {
            const string stubs = @"
using System;

namespace Windows.Foundation.Metadata
{
    public sealed class DefaultOverloadAttribute : Attribute { }
}

namespace Microsoft.UI.Xaml.Markup
{
    public struct XmlnsDefinition { }

    public interface IXamlMetadataProvider
    {
        IXamlType GetXamlType(Type type);
        IXamlType GetXamlType(string fullName);
        XmlnsDefinition[] GetXmlnsDefinitions();
    }

    public interface IXamlMember
    {
        bool IsAttachable { get; }
        bool IsDependencyProperty { get; }
        bool IsReadOnly { get; }
        string Name { get; }
        IXamlType TargetType { get; }
        IXamlType Type { get; }
        object GetValue(object instance);
        void SetValue(object instance, object value);
    }

    public interface IXamlType
    {
        IXamlType BaseType { get; }
        IXamlType BoxedType { get; }
        IXamlMember ContentProperty { get; }
        string FullName { get; }
        bool IsArray { get; }
        bool IsBindable { get; }
        bool IsCollection { get; }
        bool IsConstructible { get; }
        bool IsDictionary { get; }
        bool IsMarkupExtension { get; }
        IXamlType ItemType { get; }
        IXamlType KeyType { get; }
        Type UnderlyingType { get; }
        object ActivateInstance();
        object CreateFromString(string value);
        IXamlMember GetMember(string name);
        void AddToVector(object instance, object value);
        void AddToMap(object instance, object key, object value);
        void RunInitializer();
    }
}

namespace TypeInfoGraph.Leaf { public enum LeafKind { Default } public class LeafType { public string Text { get; set; } public LeafKind Kind { get; set; } } }
namespace TypeInfoGraph.MidA { public class MidAType : Leaf.LeafType { } }
namespace TypeInfoGraph.MidB { public class MidBType { } }
namespace TypeInfoGraph.Top { public class TopType { } }
namespace TypeInfoGraph.App { public class AppType { } public partial class App { } }";

            string harness = @"
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading;
using Microsoft.UI.Xaml.Markup;

namespace TypeInfoGraph
{
    // The first provider in the list of every assembly.
    public class HandwrittenProvider : IXamlMetadataProvider
    {
        public IXamlType GetXamlType(Type type) { Harness.Calls++; return Harness.Answer(type); }
        public IXamlType GetXamlType(string fullName) { Harness.Calls++; return Harness.Answer(fullName); }
        public XmlnsDefinition[] GetXmlnsDefinitions() { return null; }
    }
}

public class FakeType : IXamlType
{
    public FakeType(string fullName, Type underlyingType, bool isConstructible) { FullName = fullName; UnderlyingType = underlyingType; IsConstructible = isConstructible; }
    public string FullName { get; }
    public Type UnderlyingType { get; }
    public bool IsConstructible { get; }
    public IXamlType BaseType => null;
    public IXamlType BoxedType => null;
    public IXamlMember ContentProperty => null;
    public bool IsArray => false;
    public bool IsBindable => false;
    public bool IsCollection => false;
    public bool IsDictionary => false;
    public bool IsMarkupExtension => false;
    public IXamlType ItemType => null;
    public IXamlType KeyType => null;
    public object ActivateInstance() => null;
    public object CreateFromString(string value) => null;
    public IXamlMember GetMember(string name) => null;
    public void AddToVector(object instance, object value) { }
    public void AddToMap(object instance, object key, object value) { }
    public void RunInitializer() { }
}

public static class Harness
{
    public static int Calls;
    public static Func<object, IXamlType> Answer = key => null;

    private static void AssertEqual(object expected, object actual)
    {
        if (!object.Equals(expected, actual)) throw new Exception($""Expected <{expected}>, but got <{actual}>."");
    }

    public static void Run()
    {
        IXamlMetadataProvider app = new TypeInfoGraph.App.App_XamlTypeInfo.XamlMetaDataProvider();
" + body + @"
    }
}";

            IEnumerable<SyntaxTree> trees = Graph
                .Select(assembly => GenerateTypeInfo(assembly, isLibrary: assembly != "App", isOptimized, hasOnlyFixedProviders: true))
                .Concat(new[] { stubs, harness })
                .Select(code => CSharpSyntaxTree.ParseText(code));
            IEnumerable<MetadataReference> references = new[]
            {
                typeof(object), typeof(Enumerable), typeof(Queue<>), typeof(System.CodeDom.Compiler.GeneratedCodeAttribute),
            }
                .Select(type => type.Assembly.Location)
                .Append(Assembly.Load("System.Runtime").Location)
                .Append(Assembly.Load("System.Collections").Location)
                .Distinct()
                .Select(path => MetadataReference.CreateFromFile(path));
            var compilation = CSharpCompilation.Create(
                "TypeInfoSharingTest_" + Guid.NewGuid().ToString("N"),
                trees,
                references,
                new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary));

            using (var stream = new MemoryStream())
            {
                var result = compilation.Emit(stream);
                Assert.IsTrue(result.Success, string.Join(Environment.NewLine, result.Diagnostics.Where(d => d.Severity == DiagnosticSeverity.Error)));

                MethodInfo run = Assembly.Load(stream.ToArray()).GetType("Harness").GetMethod("Run");
                try
                {
                    run.Invoke(null, null);
                }
                catch (TargetInvocationException e)
                {
                    Assert.Fail($"The scenario failed (optimized: {isOptimized}): {e.InnerException}");
                }
            }
        }
    }
}
