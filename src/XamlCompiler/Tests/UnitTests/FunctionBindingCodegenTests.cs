// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using Microsoft.VisualStudio.TestTools.UnitTesting;
using System;
using System.Collections.Generic;
using System.Text.RegularExpressions;
using Win8Xaml.CompilerProxies;

namespace UnitTests
{
    /// <summary>
    /// Codegen tests for x:Bind function bindings. They assert on the generated Update_ and
    /// Invoke_ methods, which are emitted the same way for every binding mode, so the bindings
    /// below do not need to opt into change notification to cover the one way scenarios.
    /// </summary>
    [TestClass]
    public class FunctionBindingCodegenTests
    {
        TestHelper _testHelper;

        [TestInitialize]
        public void TestInitialize()
        {
            _testHelper = new TestHelper();
        }

        private string GenerateBindings(string xaml, CodeGenLanguage language)
        {
            string page = String.Format(
                @"<Page x:Class='LibManagedDll.BindPathParserClass'
                xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                xmlns:dll='using:LibManagedDll'>{0}</Page>",
                xaml);

            var context = new CodeGeneratorProjectContext(new Version(KnownVersions.Latest), "FunctionBindingCodegen");
            DirectUISchemaContext schema = _testHelper.LoadSchema(SchemaMode.ManagedRuntime | SchemaMode.LoadUserDll);
            List<FileNameAndContentPair> pairs = _testHelper.GenerateCodeBehind(
                context, new List<string> { page }, schema, language);

            Assert.AreEqual(1, pairs.Count);
            return pairs[0].Contents;
        }

        private static void AssertGenerated(string code, string pattern)
        {
            // Path steps are named after the path they walk plus a hash of the function arguments,
            // so match the shape of the generated code rather than the exact code names.
            Assert.IsTrue(Regex.IsMatch(code, pattern),
                String.Format("Generated code does not match '{0}':{1}{2}", pattern, Environment.NewLine, code));
        }

        [TestMethod]
        public void FunctionBinding_UpdatesWhenArgumentIsNull()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind FormatTitle(StringProperty)}'/>", CodeGenLanguage.CSharp);

            // The function binding depends on StringProperty. A null value is a legitimate
            // argument rather than an unresolved path, so the update must not be skipped for it.
            AssertGenerated(code,
                @"private void Update_StringProperty\(global::System\.String obj, int phase\)\s*" +
                @"\{\s*this\.Update_M_FormatTitle_\d+\(phase\);\s*\}");
        }

        [TestMethod]
        public void FunctionBinding_UpdatesWhenArgumentIsNull_VisualBasic()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind FormatTitle(StringProperty)}'/>", CodeGenLanguage.VisualBasic);

            AssertGenerated(code,
                @"Private Sub Update_StringProperty\(obj As Global\.System\.String, phase As Integer\)\s*" +
                @"Me\.Update_M_FormatTitle_\d+\(phase\)\s*End Sub");
        }

        [TestMethod]
        public void FunctionBinding_UpdatesWhenArgumentIsNull_CppCX()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind FormatTitle(StringProperty)}'/>", CodeGenLanguage.Cpp);

            AssertGenerated(code,
                @"void Update_StringProperty\(::Platform::String\^ obj, int phase\)\s*\{\s*" +
                @"this->Update_M_FormatTitle_\d+\(phase\);\s*\}");
        }

        [TestMethod]
        public void FunctionBinding_UpdatesWhenArgumentIsNull_CppWinRT()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind FormatTitle(StringProperty)}'/>", CodeGenLanguage.CppWinRT);

            AssertGenerated(code,
                @"void Update_StringProperty\(::winrt::hstring obj, int32_t phase\)\s*\{\s*" +
                @"Update_M_FormatTitle_\d+\(phase\);\s*\}");
        }

        [TestMethod]
        public void FunctionBinding_CallsNonGenericOverload()
        {
            string code = GenerateBindings(
                "<Button IsEnabled='{x:Bind UnwrapNullable(NullableBoolProperty, x:False)}'/>",
                CodeGenLanguage.CSharp);

            // x:Bind cannot resolve or validate open generic method signatures, so generic method
            // definitions are excluded from overload selection and the call resolves to the non
            // generic overload that returns a bool. The generic overloads are constrained, so they
            // aren't certain to apply and the arguments keep their types; C# prefers the non generic
            // overload on the remaining tie (built by the GenericOverloadsCS regression project).
            AssertGenerated(code,
                @"global::System\.Boolean result = this\.dataRoot\.UnwrapNullable\(p0, p1\);");
        }

        /// <summary>
        /// The generated call goes through C# overload resolution, which would infer
        /// DescribeWithGenericOverload&lt;int&gt; for an int argument and return an int. Casting the
        /// argument to the parameter type of the selected overload keeps the call on that overload.
        /// </summary>
        [TestMethod]
        public void FunctionBinding_PinsCallToSelectedOverload()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind DescribeWithGenericOverload(IntValue)}'/>", CodeGenLanguage.CSharp);

            AssertGenerated(code,
                @"global::System\.String result = this\.dataRoot\.DescribeWithGenericOverload\(\(global::System\.Object\)p0\);");
        }

        [TestMethod]
        public void FunctionBinding_PinsCallToSelectedOverload_VisualBasic()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind DescribeWithGenericOverload(IntValue)}'/>", CodeGenLanguage.VisualBasic);

            AssertGenerated(code,
                @"Me\.dataRoot\.DescribeWithGenericOverload\(CType\(p0, Global\.System\.Object\)\)");
        }

        [TestMethod]
        public void FunctionBinding_DoesNotCastWithoutGenericOverloads()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind ArityTest(1, 2)}'/>", CodeGenLanguage.CSharp);

            AssertGenerated(code, @"this\.dataRoot\.ArityTest\(p0, p1\);");

            // Overloads keep the name of their position among all members with that name, as on main.
            AssertGenerated(code, @"private void Invoke_M_ArityTest2_\d+\(int phase\)");
        }

        [TestMethod]
        public void FunctionBinding_PreservesImplicitConversionForDifferentArityGenericOverload()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind DescribeConversion(ConversionValue)}'/>", CodeGenLanguage.CSharp);

            // The two-argument generic overload cannot apply. A cast to ConversionTarget would use
            // the explicit operator instead of the implicit operator to DerivedConversionTarget.
            AssertGenerated(code,
                @"global::LibManagedDll\.ConversionSource p0;\s*" +
                @"if \(!TryGet_ConversionValue\(out p0\)\) \{ return; \}\s*" +
                @"global::System\.String result = this\.dataRoot\.DescribeConversion\(p0\);");
        }

        /// <summary>
        /// The generic overload takes the same number of arguments, but its type parameter only
        /// appears in the return type, so it can't be inferred and never applies. The call keeps
        /// the implicit conversion, as on main.
        /// </summary>
        [TestMethod]
        public void FunctionBinding_PreservesImplicitConversionForReturnOnlyGenericOverload()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind DescribeReturnOnly(ConversionValue)}'/>", CodeGenLanguage.CSharp);

            AssertGenerated(code, @"global::System\.String result = this\.dataRoot\.DescribeReturnOnly\(p0\);");
        }

        [TestMethod]
        public void FunctionBinding_LeavesCallAsOnMainWhenPathArgumentNeedsConversion()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind DescribePathType(ObjectValue)}'/>", CodeGenLanguage.CSharp);

            // Main calls DescribePathType<object>. Casting the object argument to string would
            // throw at run time instead.
            AssertGenerated(code, @"global::System\.String result = this\.dataRoot\.DescribePathType\(p0\);");
        }

        [TestMethod]
        public void FunctionBinding_PinsCallWhenPathArgumentHasParameterType()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind DescribePathType(StringProperty)}'/>", CodeGenLanguage.CSharp);

            AssertGenerated(code,
                @"global::System\.String result = this\.dataRoot\.DescribePathType\(\(global::System\.String\)p0\);");
        }

        [TestMethod]
        public void FunctionBinding_PreservesImplicitConversionForObjectParameterGenericOverload()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind DescribeObjectPosition(ConversionValue, StringProperty)}'/>", CodeGenLanguage.CSharp);

            // Main calls the selected overload through the implicit conversion, so the call shows
            // "implicit". Casting the first argument would use the explicit conversion instead.
            AssertGenerated(code,
                @"global::System\.String result = this\.dataRoot\.DescribeObjectPosition\(p0, p1\);");
        }

        [TestMethod]
        public void FunctionBinding_PreservesImplicitConversionForRefGenericOverload()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind DescribeRefConversion(ConversionValue)}'/>", CodeGenLanguage.CSharp);

            // A call without ref cannot reach the generic overload. Casting its argument would
            // change the displayed value from "implicit" to "explicit".
            AssertGenerated(code,
                @"global::System\.String result = this\.dataRoot\.DescribeRefConversion\(p0\);");
        }

        [TestMethod]
        public void FunctionBinding_PreservesMainConversionForUninferableGenericOverload()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind DescribeEnumerableConversion(ConversionValue)}'/>", CodeGenLanguage.CSharp);

            // Main emits this uncast call: ConversionSource is not enumerable, so T cannot be
            // inferred. Merely finding T in IEnumerable<T> must not replace the implicit
            // conversion to DerivedConversionTarget with the explicit one to ConversionTarget.
            AssertGenerated(code,
                @"global::System\.String result = this\.dataRoot\.DescribeEnumerableConversion\(p0\);");
        }

        [TestMethod]
        public void FunctionBinding_NumericLiteralPreservesImplicitConversion()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind DescribeLiteralConversion(ConversionValue, 1)}'/>", CodeGenLanguage.CSharp);

            // The literal is stored as double, which cannot satisfy the generic overload's string
            // parameter. Main's uncast call displays "implicit"; casting p0 would display "explicit".
            AssertGenerated(code, @"global::System\.Double p1 = 1;");
            AssertGenerated(code,
                @"global::System\.String result = this\.dataRoot\.DescribeLiteralConversion\(p0, p1\);");
        }

        [TestMethod]
        public void FunctionBinding_InstanceCallPreservesMoreSpecificNonGenericOverload()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind MoreSpecificOverloads.DescribeSpecific(StringProperty)}'/>", CodeGenLanguage.CSharp);

            // StringProperty is outside the receiver's path, so this uses InstanceCallExpression.
            // Main calls DescribeSpecific(string), preferring it to DescribeSpecific<string>.
            // Casting p0 to object instead changes the displayed value from "string" to "object".
            AssertGenerated(code,
                @"global::System\.String p0;\s*" +
                @"if \(!TryGet_StringProperty\(out p0\)\) \{ return; \}");
            AssertGenerated(code,
                @"global::System\.String result = instance\.DescribeSpecific\(p0\);");
        }

        [TestMethod]
        public void FunctionBinding_PrivateGenericPreservesImplicitConversion_VisualBasic()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind PrivateGenericOverloads.DescribePrivate(ConversionValue)}'/>",
                CodeGenLanguage.VisualBasic);

            // The bindings class cannot access this unrelated class's private generic overload.
            // Main's call uses the widening conversion and displays "implicit"; CType to the
            // selected parameter type instead uses the narrowing operator and displays "explicit".
            AssertGenerated(code, @"instance\.DescribePrivate\(p0\)");
        }

        [TestMethod]
        public void FunctionBinding_ProtectedSelectedOverloadPreservesGenericArgumentType()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind ProtectedSelectedOverload.DescribeProtectedSelection(ConversionValue)}'/>",
                CodeGenLanguage.CSharp);

            // Neither call can reach the protected overload from this unrelated bindings class.
            // Main calls the public generic with T=ConversionSource. An argument cast would still
            // call the generic, but with T=ConversionTarget, changing the displayed type name.
            AssertGenerated(code,
                @"global::System\.String result = instance\.DescribeProtectedSelection\(p0\);");
        }

        [TestMethod]
        public void FunctionBinding_PinsSelectedOptionalOverloadOnClosedGenericOwner()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind OptionalOwner.DescribeOwner(IntValue, 1)}'/>", CodeGenLanguage.CSharp);

            // The owner's T must be substituted with Object in the argument cast. Both arguments
            // are supplied, including the optional one; the resulting identity conversions make
            // the non-generic overload win the tie against DescribeOwner<Object, Int32>.
            AssertGenerated(code,
                @"global::System\.String result = instance\.DescribeOwner\(" +
                @"\(global::System\.Object\)p0, \(global::System\.Int32\)p1\);");
        }

        [TestMethod]
        public void FunctionBinding_BoxesEnumForSelectedOverload_VisualBasic()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind DescribeWithGenericOverload(DayValue)}'/>", CodeGenLanguage.VisualBasic);

            // Keep the enum's type when retrieving it, then box it for the selected Object
            // overload rather than inferring the generic overload's type argument as DayOfWeek.
            AssertGenerated(code, @"Dim p0 As Global\.System\.DayOfWeek = Nothing");
            AssertGenerated(code,
                @"Me\.dataRoot\.DescribeWithGenericOverload\(CType\(p0, Global\.System\.Object\)\)");
        }

        [TestMethod]
        public void FunctionBinding_NullablePathBoxesWithoutUnwrapping()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind DescribeNullableBox(NullableBoolProperty)}'/>", CodeGenLanguage.CSharp);

            // Both overloads display "null" for an empty nullable and "Boolean" otherwise.
            // Pinning may box the nullable, but must not unwrap it through Value or skip the call
            // when HasValue is false.
            AssertGenerated(code,
                @"global::System\.Nullable<global::System\.Boolean> p0;\s*" +
                @"if \(!TryGet_NullableBoolProperty\(out p0\)\) \{ return; \}\s*" +
                @"global::System\.String result = this\.dataRoot\.DescribeNullableBox\(\(global::System\.Object\)p0\);");
        }

        [TestMethod]
        public void FunctionBinding_SharedMethodStepKeepsArgumentTypesPerCall()
        {
            string code = GenerateBindings(
                "<StackPanel>" +
                "<TextBlock Text='{x:Bind DescribeSharedCall(StringProperty)}'/>" +
                "<TextBlock Text='{x:Bind DescribeSharedCall(ObjectValue)}'/>" +
                "</StackPanel>",
                CodeGenLanguage.CSharp);

            // Both calls must use GetOverload to leave the zero-argument overload, so
            // EnsureUniquePathStep shares their M_DescribeSharedCall1 MethodStep. The second call
            // must not overwrite the first one's argument types or inherit its permission to pin.
            // Main displays "string" for the first binding and "Object" for the second.
            AssertGenerated(code,
                @"global::System\.String result = this\.dataRoot\.DescribeSharedCall\(\(global::System\.String\)p0\);");
            AssertGenerated(code,
                @"global::System\.String result = this\.dataRoot\.DescribeSharedCall\(p0\);");
        }

        [TestMethod]
        public void FunctionBinding_NullLiteralRemainsNullWhenPinningOptionalGenericOverload()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind DescribeOptional(x:Null)}'/>", CodeGenLanguage.CSharp);

            // A null literal has no type for inference, but its generated temporary is already
            // Object. The added argument cast is an identity conversion and must preserve null.
            AssertGenerated(code, @"global::System\.Object p0 = null;");
            AssertGenerated(code,
                @"global::System\.String result = this\.dataRoot\.DescribeOptional\(\(global::System\.Object\)p0\);");
        }

        /// <summary>
        /// The binding from issue #9030, with the generic overloads declared first in the same order:
        /// a named CheckBox's IsChecked passed to the non generic bool overload.
        /// </summary>
        [TestMethod]
        public void FunctionBinding_IssueRepro_CallsNonGenericOverload()
        {
            string code = GenerateBindings(
                String.Format(NamedElementTemplate,
                    "<CheckBox x:Name='myCheckBox'/>" +
                    "<Button IsEnabled='{x:Bind UnwrapNullable(myCheckBox.IsChecked, x:False), Mode=OneWay}'/>"),
                CodeGenLanguage.CSharp);

            AssertGenerated(code,
                @"global::System\.Boolean result = instance\.UnwrapNullable\(p0, p1\);");
        }

        /// <summary>
        /// Static calls are pinned through the class that declares the selected overload.
        /// </summary>
        [TestMethod]
        public void FunctionBinding_PinsStaticCallToInheritedOverload()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind dll:DerivedWithGenericOverload.StaticDescribeInherited(StringProperty)}'/>",
                CodeGenLanguage.CSharp);

            AssertGenerated(code,
                @"global::System\.String result = global::LibManagedDll\.BaseWithNonGenericOverload" +
                @"\.StaticDescribeInherited\(p0\);");
        }

        /// <summary>
        /// A generic overload with an optional parameter, or a params array taking the single
        /// argument, applies to any argument even though it declares a different signature, so the
        /// call is still pinned.
        /// </summary>
        [TestMethod]
        public void FunctionBinding_PinsCallAgainstOptionalAndParamsGenericOverloads()
        {
            string code = GenerateBindings(
                "<StackPanel>" +
                "<TextBlock Text='{x:Bind DescribeOptional(IntValue)}'/>" +
                "<TextBlock Text='{x:Bind DescribeParams(IntValue)}'/>" +
                "</StackPanel>",
                CodeGenLanguage.CSharp);

            AssertGenerated(code, @"this\.dataRoot\.DescribeOptional\(\(global::System\.Object\)p0\);");
            AssertGenerated(code, @"this\.dataRoot\.DescribeParams\(\(global::System\.Object\)p0\);");
        }

        /// <summary>
        /// Constrained generic overloads, and params arrays taking several arguments, are not
        /// certain to apply, so the call is generated as on main.
        /// </summary>
        [TestMethod]
        public void FunctionBinding_LeavesCallAsOnMainForGenericOverloadsThatMayNotApply()
        {
            string code = GenerateBindings(
                "<StackPanel>" +
                "<TextBlock Text='{x:Bind DescribeConstrained(StringProperty)}'/>" +
                "<TextBlock Text='{x:Bind DescribeParamsPair(IntValue, IntValue)}'/>" +
                "</StackPanel>",
                CodeGenLanguage.CSharp);

            AssertGenerated(code, @"this\.dataRoot\.DescribeConstrained\(p0\);");
            AssertGenerated(code, @"this\.dataRoot\.DescribeParamsPair\(p0, p1\);");
        }

        [TestMethod]
        public void FunctionBinding_PinsStaticCallToInheritedOverload_VisualBasic()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind dll:DerivedWithGenericOverload.StaticDescribeInherited(StringProperty)}'/>",
                CodeGenLanguage.VisualBasic);

            AssertGenerated(code,
                @"Global\.LibManagedDll\.BaseWithNonGenericOverload" +
                @"\.StaticDescribeInherited\(p0\)");
        }

        [TestMethod]
        public void BindBack_PinsCallToSelectedOverload()
        {
            string code = GenerateBindings(
                "<TextBox Text='{x:Bind Rainbow[1].ToString(), BindBack=SetWithGenericOverload, Mode=TwoWay}'/>",
                CodeGenLanguage.CSharp);

            AssertGenerated(code, @"this\.dataRoot\.SetWithGenericOverload\(\(global::System\.String\)p0\);");
        }

        [TestMethod]
        public void BindBack_LeavesCallAsOnMainWhenMemberValueNeedsConversion()
        {
            string code = GenerateBindings(
                "<TextBox Text='{x:Bind Rainbow[1].ToString(), BindBack=SetFromText, Mode=TwoWay}'/>",
                CodeGenLanguage.CSharp);

            // The string value only converts to TextTarget through a user defined operator, and main
            // calls SetFromText<string>.
            AssertGenerated(code, @"this\.dataRoot\.SetFromText\(p0\);");
        }

        /// <summary>
        /// WinRT metadata has no generic methods, so C++ calls are emitted without casts. These run
        /// the C++ generators on methods that do have generic overloads, through both the path and
        /// the instance form of the call.
        /// </summary>
        private const string GenericOverloadBindings =
            "<StackPanel>" +
            "<TextBlock Text='{x:Bind DescribeWithGenericOverload(IntValue)}'/>" +
            "<TextBlock Text='{x:Bind Inherited.DescribeInherited(StringProperty)}'/>" +
            "</StackPanel>";

        [TestMethod]
        public void FunctionBinding_GenericOverloads_CppCX()
        {
            string code = GenerateBindings(GenericOverloadBindings, CodeGenLanguage.Cpp);

            AssertGenerated(code, @"->DescribeWithGenericOverload\(p0\);");
            AssertGenerated(code, @"instance->DescribeInherited\(p0\);");
        }

        [TestMethod]
        public void FunctionBinding_GenericOverloads_CppWinRT()
        {
            string code = GenerateBindings(GenericOverloadBindings, CodeGenLanguage.CppWinRT);

            AssertGenerated(code, @"\.DescribeWithGenericOverload\(p0\);");
            AssertGenerated(code, @"instance\.DescribeInherited\(p0\);");
        }

        [TestMethod]
        public void EventBinding_PinsCallToSelectedOverload()
        {
            string code = GenerateBindings(
                "<Button Click='{x:Bind HandlerWithGenericOverload}'/>", CodeGenLanguage.CSharp);

            // Without the casts C# would infer HandlerWithGenericOverload<RoutedEventArgs>.
            AssertGenerated(code,
                @"this\.dataRoot\.HandlerWithGenericOverload\(\(global::System\.Object\)p0, \(global::System\.Object\)p1\);");
        }

        [TestMethod]
        public void EventBinding_ZeroParameterHandlerDoesNotPassGenericOverloadArguments()
        {
            string code = GenerateBindings(
                "<Button Click='{x:Bind HandlerWithZeroParameters}'/>", CodeGenLanguage.CSharp);

            // Event wrappers have two parameters, but a zero-parameter handler must receive
            // neither. The generic overload only applies to the event signature, not this call.
            AssertGenerated(code, @"this\.dataRoot\.HandlerWithZeroParameters\(\);");
        }

        [TestMethod]
        public void EventBinding_PinsCallToSelectedOverload_VisualBasic()
        {
            string code = GenerateBindings(
                "<Button Click='{x:Bind HandlerWithGenericOverload}'/>", CodeGenLanguage.VisualBasic);

            AssertGenerated(code,
                @"Me\.dataRoot\.HandlerWithGenericOverload\(CType\(p0, Global\.System\.Object\), CType\(p1, Global\.System\.Object\)\)");
        }

        /// <summary>
        /// Overloads are named after their position among all the members with that name. Excluding
        /// the generic overload must not renumber Collide(int, int) to the name of Collide1, which
        /// would merge the two function bindings into one.
        /// </summary>
        [TestMethod]
        public void FunctionBinding_KeepsOverloadNamesDistinct()
        {
            string code = GenerateBindings(
                "<StackPanel><TextBlock Text='{x:Bind Collide(1, 2)}'/><TextBlock Text='{x:Bind Collide1(1, 2)}'/></StackPanel>",
                CodeGenLanguage.CSharp);

            AssertGenerated(code, @"this\.dataRoot\.Collide\(");
            AssertGenerated(code, @"this\.dataRoot\.Collide1\(p0, p1\);");
        }

        [TestMethod]
        public void FunctionBinding_KeepsOverloadNamesDistinct_GenericFirst()
        {
            string code = GenerateBindings(
                "<StackPanel><TextBlock Text='{x:Bind Shadow(IntValue)}'/><TextBlock Text='{x:Bind Shadow1(IntValue)}'/></StackPanel>",
                CodeGenLanguage.CSharp);

            AssertGenerated(code, @"this\.dataRoot\.Shadow\(\(global::System\.Object\)p0\);");
            AssertGenerated(code, @"this\.dataRoot\.Shadow1\(p0\);");
        }

        /// <summary>
        /// C# only considers base class methods when no method of the derived class applies, so the
        /// call goes through the class of the selected overload. The generic overload on the derived
        /// class is then out of reach, so the arguments need no casts.
        /// </summary>
        [TestMethod]
        public void FunctionBinding_PinsCallToInheritedOverload()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind Inherited.DescribeInherited(StringProperty)}'/>", CodeGenLanguage.CSharp);

            AssertGenerated(code,
                @"global::System\.String result = \(\(global::LibManagedDll\.BaseWithNonGenericOverload\)instance\)" +
                @"\.DescribeInherited\(p0\);");
        }

        /// <summary>
        /// A generic overload declared on an ancestor of the selected overload's class cannot hide
        /// it, so the receiver keeps its own type. Casting it to the class of the selected overload
        /// would also lose access to that overload when it is protected. C# also drops the ancestor's
        /// overloads once the selected overload's class has an applicable one, so the C# call needs
        /// no casts at all, while VB keeps them as candidates and needs the argument casts.
        /// </summary>
        [TestMethod]
        public void FunctionBinding_DoesNotCastReceiverForGenericAncestorOverload()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind InheritedFromGenericAncestor.DescribeAncestor(StringProperty)}'/>", CodeGenLanguage.CSharp);

            AssertGenerated(code,
                @"global::System\.String result = instance\.DescribeAncestor\(p0\);");
        }

        [TestMethod]
        public void FunctionBinding_PinsCallAgainstGenericAncestorOverload_VisualBasic()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind InheritedFromGenericAncestor.DescribeAncestor(StringProperty)}'/>", CodeGenLanguage.VisualBasic);

            AssertGenerated(code, @"instance\.DescribeAncestor\(CType\(p0, Global\.System\.Object\)\)");
        }

        /// <summary>
        /// C# treats an override as a member of the class that introduced the virtual method. A
        /// generic overload on that class therefore competes with the override as if they were
        /// declared side by side, and a generic overload next to the override hides it.
        /// </summary>
        [TestMethod]
        public void FunctionBinding_PinsOverrideCallAgainstGenericOnBaseClass()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind OverrideOfBase.DescribeVirtual(StringProperty)}'/>", CodeGenLanguage.CSharp);

            AssertGenerated(code,
                @"global::System\.String result = instance\.DescribeVirtual\(\(global::System\.Object\)p0\);");
        }

        [TestMethod]
        public void FunctionBinding_PinsOverrideCallAgainstGenericNextToIt()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind OverrideNextToGenericOverload.DescribeOverride(StringProperty)}'/>", CodeGenLanguage.CSharp);

            AssertGenerated(code,
                @"global::System\.String result = \(\(global::LibManagedDll\.VirtualBaseWithoutGeneric\)instance\)" +
                @"\.DescribeOverride\(p0\);");
        }

        /// <summary>
        /// Finding the virtual method an override belongs to must not be confused by a generic
        /// overload with the same parameter types next to it.
        /// </summary>
        [TestMethod]
        public void FunctionBinding_OverrideNextToSameSignatureGeneric()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind OverrideOfSameSignature.DescribeSameSignature(StringProperty)}'/>", CodeGenLanguage.CSharp);

            AssertGenerated(code, @"global::System\.String result = instance\.DescribeSameSignature\(");
        }

        /// <summary>
        /// A protected overload hidden by a generic overload on a derived class can't be reached
        /// from the generated code, so the call is generated as on main, with no casts.
        /// </summary>
        [TestMethod]
        public void FunctionBinding_LeavesHiddenProtectedOverloadCallAsOnMain()
        {
            string code = GenerateBindings(
                "<StackPanel>" +
                "<TextBlock Text='{x:Bind ProtectedHidden.DescribeProtected(StringProperty)}'/>" +
                "<TextBlock Text='{x:Bind dll:GenericHidingProtectedStatic.DescribeStaticProtected(StringProperty)}'/>" +
                "</StackPanel>",
                CodeGenLanguage.CSharp);

            AssertGenerated(code, @"instance\.DescribeProtected\(p0\);");
            AssertGenerated(code, @"global::LibManagedDll\.GenericHidingProtectedStatic\.DescribeStaticProtected\(p0\);");
        }

        /// <summary>
        /// A virtual method of a generic base class may be listed with the class's type parameter in
        /// its signature. The override still belongs to that base class, next to the generic overload.
        /// </summary>
        [TestMethod]
        public void FunctionBinding_PinsOverrideCallThroughGenericBaseClass()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind ClosedOverride.DescribeTyped(StringProperty)}'/>", CodeGenLanguage.CSharp);

            AssertGenerated(code,
                @"global::System\.String result = instance\.DescribeTyped\(\(global::System\.Object\)p0\);");
        }

        /// <summary>
        /// Pins main's behavior, unrelated to generic overloads: overloads are named after their
        /// index, so CollideMain(object) and the separate CollideMain1(object) get the same name and
        /// the two bindings share one function. Tracked as a separate follow-up.
        /// </summary>
        [TestMethod]
        public void FunctionBinding_IndexNamedOverloadSharesNameAsOnMain()
        {
            string code = GenerateBindings(
                "<StackPanel><TextBlock Text='{x:Bind CollideMain(IntValue)}'/><TextBlock Text='{x:Bind CollideMain1(IntValue)}'/></StackPanel>",
                CodeGenLanguage.CSharp);

            Assert.AreEqual(1, Regex.Matches(code, @"this\.dataRoot\.CollideMain1?\(p0\);").Count, code);
        }

        /// <summary>
        /// An override of a generic virtual method belongs to the class of that virtual method, next
        /// to the selected non generic overload, so the arguments are cast.
        /// </summary>
        [TestMethod]
        public void FunctionBinding_PinsCallAgainstGenericOverride()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind GenericVirtualOverride.DescribeGenericVirtual(StringProperty)}'/>", CodeGenLanguage.CSharp);

            AssertGenerated(code,
                @"global::System\.String result = instance\.DescribeGenericVirtual\(\(global::System\.Object\)p0\);");
        }

        [TestMethod]
        public void FunctionBinding_PinsCallToInheritedOverload_VisualBasic()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind Inherited.DescribeInherited(StringProperty)}'/>", CodeGenLanguage.VisualBasic);

            AssertGenerated(code,
                @"CType\(instance, Global\.LibManagedDll\.BaseWithNonGenericOverload\)" +
                @"\.DescribeInherited\(p0\)");
        }

        [TestMethod]
        public void FunctionBinding_KeepsNullCheckOnPathSteps()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind InnerClass.StringFunction()}'/>", CodeGenLanguage.CSharp);

            // Walking on to a child step still has to be skipped when the step itself is null.
            AssertGenerated(code,
                @"private void Update_\(global::LibManagedDll\.BindPathParserClass obj, int phase\)\s*" +
                @"\{\s*if \(obj != null\)");
        }

        [TestMethod]
        public void FunctionBinding_RetrievesInstanceWhenArgumentIsOutsideItsPath()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind InnerClass.Format(StringProperty)}'/>", CodeGenLanguage.CSharp);

            // StringProperty can schedule the binding while InnerClass is null, so the instance
            // has to be retrieved safely and the call made on it rather than on the path.
            AssertGenerated(code,
                @"private void Invoke_InnerClass_M_Format_\d+\(int phase\)\s*\{\s*" +
                @"global::System\.String p0;\s*" +
                @"if \(!TryGet_StringProperty\(out p0\)\) \{ return; \}\s*" +
                @"global::LibManagedDll\.AnotherClassForPathing instance;\s*" +
                @"if \(!TryGet_InnerClass\(out instance\) \|\| instance == null\) \{ return; \}\s*" +
                @"global::System\.String result = instance\.Format\(p0\);");
        }

        [TestMethod]
        public void FunctionBinding_RetrievesInstanceWhenArgumentIsOutsideItsPath_CppCX()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind InnerClass.Format(StringProperty)}'/>", CodeGenLanguage.Cpp);

            AssertGenerated(code,
                @"::LibManagedDll::AnotherClassForPathing\^ instance;\s*" +
                @"if \(!TryGet_InnerClass\(instance\) \|\| instance == nullptr\) \{ return; \}\s*" +
                @"::Platform::String\^ result = instance->Format\(p0\);");
        }

        [TestMethod]
        public void FunctionBinding_RetrievesInstanceWhenArgumentIsOutsideItsPath_CppWinRT()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind InnerClass.Format(StringProperty)}'/>", CodeGenLanguage.CppWinRT);

            AssertGenerated(code,
                @"::winrt::LibManagedDll::AnotherClassForPathing instance = nullptr;\s*" +
                @"if \(!TryGet_InnerClass\(instance\) \|\| !instance\) \{ return; \}\s*" +
                @"::winrt::hstring result = instance\.Format\(p0\);");
        }

        [TestMethod]
        public void FunctionBinding_DoesNotRetrieveInstanceWhenArgumentIsUnderIt()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind FormatTitle(StringProperty)}'/>", CodeGenLanguage.CSharp);

            // StringProperty sits under the data root the function is invoked on, so it can only
            // schedule the binding while that root is non null and no retrieval is needed.
            AssertGenerated(code,
                @"private void Invoke_M_FormatTitle_\d+\(int phase\)\s*\{\s*" +
                @"global::System\.String p0;\s*" +
                @"if \(!TryGet_StringProperty\(out p0\)\) \{ return; \}\s*" +
                @"global::System\.String result = this\.dataRoot\.FormatTitle\(p0\);");
        }

        /// <summary>
        /// A path that starts at a named element inside a template is rooted at the element root, a
        /// synthetic step standing in for the namescope rather than for a value, so it has to be
        /// read straight off the bindings class instead of being walked to through that root.
        /// </summary>
        private const string NamedElementTemplate = @"
            <ContentControl>
                <ContentControl.ContentTemplate>
                    <DataTemplate x:DataType='dll:BindPathParserClass'>
                        <Grid>
                            <dll:NamedElementForPathing x:Name='helper'/>
                            {0}
                        </Grid>
                    </DataTemplate>
                </ContentControl.ContentTemplate>
            </ContentControl>";

        [TestMethod]
        public void FunctionBinding_RetrievesNamedElementInstanceInTemplate()
        {
            string code = GenerateBindings(
                String.Format(NamedElementTemplate, "<TextBlock Text='{x:Bind helper.Format(StringProperty)}'/>"),
                CodeGenLanguage.CSharp);

            AssertGenerated(code,
                @"private bool TryGet_helper\(out global::LibManagedDll\.NamedElementForPathing val\)\s*\{\s*" +
                @"val = this\.obj\d+;\s*return true;\s*\}");
        }

        [TestMethod]
        public void FunctionBinding_RetrievesNamedElementInstanceInTemplate_VisualBasic()
        {
            string code = GenerateBindings(
                String.Format(NamedElementTemplate, "<TextBlock Text='{x:Bind helper.Format(StringProperty)}'/>"),
                CodeGenLanguage.VisualBasic);

            AssertGenerated(code,
                @"Private Function TryGet_helper\(<Global\.System\.Runtime\.InteropServices\.Out\(\)> ByRef val As " +
                @"Global\.LibManagedDll\.NamedElementForPathing\) As Boolean\s*" +
                @"val = Me\.obj\d+\s*Return True\s*End Function");
        }

        [TestMethod]
        public void FunctionBinding_RetrievesNamedElementInstanceInTemplate_CppCX()
        {
            string code = GenerateBindings(
                String.Format(NamedElementTemplate, "<TextBlock Text='{x:Bind helper.Format(StringProperty)}'/>"),
                CodeGenLanguage.Cpp);

            AssertGenerated(code,
                @"bool TryGet_helper\(::LibManagedDll::NamedElementForPathing\^& val\)\s*\{\s*" +
                @"val = this->obj\d+;\s*return true;\s*\}");
        }

        [TestMethod]
        public void FunctionBinding_RetrievesNamedElementInstanceInTemplate_CppWinRT()
        {
            string code = GenerateBindings(
                String.Format(NamedElementTemplate, "<TextBlock Text='{x:Bind helper.Format(StringProperty)}'/>"),
                CodeGenLanguage.CppWinRT);

            // The element root has no expression of its own, so reaching the field through it used
            // to produce a stray leading '.' and an accessor call on what is a plain field.
            AssertGenerated(code,
                @"bool TryGet_helper\(::winrt::LibManagedDll::NamedElementForPathing& val\)\s*\{\s*" +
                @"val = obj\d+;\s*return true;\s*\}");
        }

        /// <summary>
        /// The same expression backs the reverse assignment of a two way binding, which reaches a
        /// named element in a template without any function binding being involved.
        /// </summary>
        [TestMethod]
        public void TwoWayBinding_AssignsThroughNamedElementInTemplate_CppWinRT()
        {
            string code = GenerateBindings(
                String.Format(NamedElementTemplate, "<TextBox Text='{x:Bind helper.Value, Mode=TwoWay}'/>"),
                CodeGenLanguage.CppWinRT);

            AssertGenerated(code, @"if \(obj\d+ != nullptr\)");
            AssertGenerated(code, @"obj\d+\.Value\(obj\d+\.Text\(\)\);");
        }

        [TestMethod]
        public void FunctionBinding_RetrievesNamedElementArgumentInTemplate()
        {
            string code = GenerateBindings(
                String.Format(NamedElementTemplate, "<TextBlock Text='{x:Bind FormatTitle(helper.Value)}'/>"),
                CodeGenLanguage.CSharp);

            // The step for the named element itself is read directly, and the step below it is
            // walked to through that one as usual.
            AssertGenerated(code,
                @"private bool TryGet_helper\(out global::LibManagedDll\.NamedElementForPathing val\)\s*\{\s*" +
                @"val = this\.obj\d+;\s*return true;\s*\}");
            AssertGenerated(code,
                @"private bool TryGet_helper_Value\(out global::System\.String val\)\s*\{\s*" +
                @"global::LibManagedDll\.NamedElementForPathing obj;\s*" +
                @"if \(TryGet_helper\(out obj\) && obj != null\)");
        }

        /// <summary>
        /// A named element argument is rooted at the element root rather than at the data root, so
        /// it can schedule the binding while the data root the function is invoked on is still
        /// null. The two roots are distinct steps that share an empty code name.
        /// </summary>
        [TestMethod]
        public void FunctionBinding_RetrievesDataRootForNamedElementArgumentInTemplate()
        {
            string code = GenerateBindings(
                String.Format(NamedElementTemplate, "<TextBlock Text='{x:Bind FormatTitle(helper.Value)}'/>"),
                CodeGenLanguage.CSharp);

            AssertGenerated(code,
                @"global::LibManagedDll\.BindPathParserClass instance;\s*" +
                @"if \(!TryGet_\(out instance\) \|\| instance == null\) \{ return; \}\s*" +
                @"global::System\.String result = instance\.FormatTitle\(p0\);");
        }

        /// <summary>
        /// A function whose argument is the very step it is invoked on is still scheduled by that
        /// step becoming null, so the instance has to be retrieved even though the argument and the
        /// instance share a path.
        /// </summary>
        [TestMethod]
        public void FunctionBinding_RetrievesInstanceWhenArgumentIsTheInstance()
        {
            string code = GenerateBindings(
                "<TextBlock Text='{x:Bind InnerClass.Describe(InnerClass)}'/>", CodeGenLanguage.CSharp);

            AssertGenerated(code,
                @"global::LibManagedDll\.AnotherClassForPathing instance;\s*" +
                @"if \(!TryGet_InnerClass\(out instance\) \|\| instance == null\) \{ return; \}\s*" +
                @"global::System\.String result = instance\.Describe\(p0\);");
        }
    }
}
