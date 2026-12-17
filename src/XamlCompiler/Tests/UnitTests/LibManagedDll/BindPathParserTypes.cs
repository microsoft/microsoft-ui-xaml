// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using Microsoft.UI;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using System;
using System.Collections.Generic;
using Windows.UI;

namespace LibManagedDll
{
    public class AnotherClassForPathing
    {
        public string StringFunction() { return "StringFunction"; }

        public string Format(string value) { return String.Format("Format: {0}", value); }

        public string Describe(AnotherClassForPathing other) { return other == null ? "null" : "self"; }
    }

    public class NamedElementForPathing : FrameworkElement
    {
        public string Value { get; set; }

        public string Format(string value) { return String.Format("Format: {0}", value); }
    }

    public class ClassWithMoreSpecificOverload
    {
        public string DescribeSpecific(object value) { return "object"; }
        public string DescribeSpecific(string value) { return "string"; }
        public string DescribeSpecific<T>(T value) { return "generic"; }
    }

    public class ClassWithPrivateGenericOverload
    {
        public string DescribePrivate(ConversionTarget value) { return value.Value; }
        private string DescribePrivate<T>(T value) { return "generic"; }
    }

    public class ClassWithProtectedSelectedOverload
    {
        protected string DescribeProtectedSelection(ConversionTarget value) { return value.Value; }
        public string DescribeProtectedSelection<T>(T value) { return typeof(T).Name; }
    }

    public class GenericOwnerWithOptionalOverload<T>
    {
        public string DescribeOwner(T value, int flag = 0) { return "non-generic"; }
        public string DescribeOwner<U, V>(U value, V flag) { return "generic"; }
    }

    public class ClassWithHiddenProperty
    {
        public string Hidden { get; }
    }

    public class ClassHidingPropertyWithMethod : ClassWithHiddenProperty
    {
        public new string Hidden() { return "Hidden()"; }
    }

    public class BaseWithNonGenericOverload
    {
        public string DescribeInherited(object value) { return "object"; }

        public static string StaticDescribeInherited(object value) { return "object"; }
    }

    public class DerivedWithGenericOverload : BaseWithNonGenericOverload
    {
        public T DescribeInherited<T>(T value) { return value; }

        public static T StaticDescribeInherited<T>(T value) { return value; }
    }

    public class AncestorWithGenericOverload
    {
        public T DescribeAncestor<T>(T value) { return value; }
    }

    public class MiddleWithNonGenericOverload : AncestorWithGenericOverload
    {
        public string DescribeAncestor(object value) { return "object"; }
    }

    public class LeafOfGenericAncestor : MiddleWithNonGenericOverload
    {
    }

    public class VirtualBaseWithGeneric
    {
        public virtual string DescribeVirtual(object value) { return "base"; }
        public string DescribeVirtual<T>(T value) { return "generic"; }
    }

    public class OverrideOfBaseWithGeneric : VirtualBaseWithGeneric
    {
        public override string DescribeVirtual(object value) { return "override"; }
    }

    public class VirtualBaseWithoutGeneric
    {
        public virtual string DescribeOverride(object value) { return "base"; }
    }

    public class OverrideNextToGeneric : VirtualBaseWithoutGeneric
    {
        public override string DescribeOverride(object value) { return "override"; }
        public string DescribeOverride<T>(T value) { return "generic"; }
    }

    // The generic overload has the same parameter types as the virtual method it sits next to.
    public class VirtualBaseWithSameSignatureGeneric
    {
        public virtual string DescribeSameSignature(object value) { return "base"; }
        public string DescribeSameSignature<T>(object value) { return "generic"; }
    }

    public class OverrideOfSameSignatureVirtual : VirtualBaseWithSameSignatureGeneric
    {
        public override string DescribeSameSignature(object value) { return "override"; }
    }

    public class BaseWithGenericVirtual
    {
        public string DescribeGenericVirtual(object value) { return "non-generic"; }
        public virtual string DescribeGenericVirtual<T>(T value) { return "generic"; }
    }

    public class ProtectedBaseOverload
    {
        protected string DescribeProtected(object value) { return "protected"; }
    }

    public class GenericHidingProtectedOverload : ProtectedBaseOverload
    {
        public T DescribeProtected<T>(T value) { return value; }
    }

    public class ProtectedHandlerBase
    {
        protected void OnProtectedClick(object sender, object args) { }
        protected void SetProtected(string value) { }
    }

    public class GenericHidingProtectedHandler : ProtectedHandlerBase
    {
        public void OnProtectedClick<T>(object sender, T args) { }
        public void SetProtected<T>(T value) { }
    }

    public class ProtectedArityBase
    {
        protected virtual string DescribeArity(object value) { return "protected"; }
    }

    public class ProtectedArityOverride : ProtectedArityBase
    {
        protected override string DescribeArity(object value) { return "override"; }
        public string DescribeArity(int first, int second) { return "public"; }
        public string DescribeArity<T>(T value) { return "generic"; }
    }

    public class ProtectedStaticBase
    {
        protected static string DescribeStaticProtected(object value) { return "protected"; }
    }

    public class GenericHidingProtectedStatic : ProtectedStaticBase
    {
        // The extra optional parameter lets main select the base overload by argument count
        // without ever resolving the open generic parameter as a XAML type.
        public static string DescribeStaticProtected<T>(T value, int unused = 0) { return "generic"; }
    }

    public class GenericVirtualBase<T>
    {
        public virtual string DescribeTyped(T value) { return "base"; }
        public string DescribeTyped<U>(U value) { return "generic"; }
    }

    public class ClosedGenericOverride : GenericVirtualBase<object>
    {
        public override string DescribeTyped(object value) { return "override"; }
    }

    public class OverrideOfGenericVirtual : BaseWithGenericVirtual
    {
        public override string DescribeGenericVirtual<T>(T value) { return "override-generic"; }
    }

    public class TextTarget
    {
        public static implicit operator TextTarget(string value) { return new TextTarget(); }
    }

    public class ConversionTarget
    {
        public string Value { get; set; }
    }

    public class DerivedConversionTarget : ConversionTarget
    {
    }

    public class ConversionSource
    {
        public static implicit operator DerivedConversionTarget(ConversionSource value)
        {
            return new DerivedConversionTarget { Value = "implicit" };
        }

        public static explicit operator ConversionTarget(ConversionSource value)
        {
            return new ConversionTarget { Value = "explicit" };
        }
    }

    public class BindPathParserClass
    {
        public static BindPathParserClass Instance { get; } = new BindPathParserClass();

        public Color[] Rainbow = {
            Colors.Red, Colors.Orange, Colors.Yellow, Colors.Violet, Colors.Black, Colors.Indigo, Colors.Green
        };

        public Dictionary<string, Color> RainbowAsString;

        public double Double3dot0 = 3.0;
        public short Short3 = 3;
        public string StringField;
        public string Value;

        public String StringProperty { get; set; }
        public String ReadOnlyStringProperty { get; }
        public String InitOnlyStringProperty { get; init; }
        public String PrivateSetStringProperty { get; private set; }
        public static String StringPropertyStatic { get; set; }

        public String PropertyWithNoGetAccessor { set { } }
        public readonly String ReadOnlyStringField;

        public string GetTipOfTheDay() { return "Tip of the day"; }
        public static string GetTipOfTheDayStatic() { return "Tip of the day static"; }

        public static IList<string> GetReadOnlyItems(DependencyObject obj) { return null; }

        public string FormatPosition(int value) { return String.Format("Position: {0}", value); }
        public string FormatPositionFloat(float value) { return String.Format("Position: {0}", value); }
        public string FormatPositionDouble(double value) { return String.Format("Position: {0}", value); }
        public string FormatTitle(string value) { return String.Format("Title: {0}", value); }
        public string FormatTitleAndLevel(string title, double level, bool isManager)
        {
            string titleString = title ?? "null_title";
            return String.Format("Title: {0}, Level: {1}, IsManager: {2}", titleString, level, isManager);
        }

        public string FunctionWithTwoArguments(string title, double level)
        {
            string titleString = title ?? "null_title";
            return String.Format("Title: {0}, Level: {1}", titleString, level);
        }

        public string FunctionWithOutParam(int one, out int two)
        {
            two = 0;
            return "";
        }

        public string FunctionWithRefParam(int one, ref int two)
        {
            return "";
        }

        public void VoidFunction()
        {
        }

        public void OverloadedFunction()
        {
        }

        public void OverloadedFunction(int i)
        {
        }

        public int IntFunction()
        {
            return 0;
        }

        public string ArityTest() { return "ArityTest()"; }
        public string ArityTest(int a) { return "ArityTest(int)"; }
        public string ArityTest(int a, int b) { return "ArityTest(int, int)"; }
        public string ArityTest(int a, int b, int c) { return "ArityTest(int, int, int)"; }
        public string ArityTest(int a, int b, string c) { return "ArityTest(int, int, string)"; }

        // The generic overloads are declared first, in the same order as in issue #9030, so they come
        // before the non generic one in metadata.
        public T UnwrapNullable<T>(T value, T defaultValue) where T : class { return value ?? defaultValue; }
        public T UnwrapNullable<T>(T? value, T defaultValue) where T : struct { return value ?? defaultValue; }
        public bool UnwrapNullable(bool? value, bool defaultValue) { return value ?? defaultValue; }

        public void SetWithGenericOverload<T>(T value) { }
        public void SetWithGenericOverload(string value) { }

        // Generic overloads that take the call through an optional parameter or a params array.
        public string DescribeOptional<T>(T value, int extra = 0) { return "generic"; }
        public string DescribeOptional(object value) { return "object"; }
        public string DescribeParams<T>(params T[] values) { return "generic"; }
        public string DescribeParams(object value) { return "object"; }

        // Not certain to apply: a constrained type parameter, and a params array taking two arguments.
        public string DescribeConstrained(object value) { return "object"; }
        public string DescribeConstrained<T>(T value) where T : struct { return "generic"; }
        public string DescribeParamsPair(object first, object second) { return "object"; }
        public string DescribeParamsPair<T>(params T[] values) { return "generic"; }

        public T GenericFunction<T>(T value) { return value; }

        public bool? NullableBoolProperty { get; set; }

        public string DescribeNullableBox(object value)
        {
            return value == null ? "null" : value.GetType().Name;
        }

        public string DescribeNullableBox<T>(T value)
        {
            return DescribeNullableBox((object)value);
        }

        public ClassHidingPropertyWithMethod HidingClass { get; }

        // Generic overloads are declared first so they come before the non generic ones in metadata.
        public void HandlerWithGenericOverload<T>(object sender, T args) { }
        public void HandlerWithGenericOverload(object sender, object args) { }

        public void HandlerWithZeroParameters() { }
        public void HandlerWithZeroParameters<T>(object sender, T args) { }

        public T DescribeWithGenericOverload<T>(T value) { return value; }
        public string DescribeWithGenericOverload(object value) { return "object"; }

        public int IntValue;

        public DayOfWeek DayValue;

        public ConversionSource ConversionValue { get; }

        public string DescribeConversion(ConversionTarget value) { return value.Value; }
        public string DescribeConversion<T>(T value, int unused) { return "generic"; }

        // Same parameter count, but T only appears in the return type, so it can't be inferred and
        // the generic overload never applies.
        public string DescribeReturnOnly(ConversionTarget value) { return value.Value; }
        public T DescribeReturnOnly<T>(object value) { return default(T); }

        public string DescribeRefConversion(ConversionTarget value) { return value.Value; }
        public string DescribeRefConversion<T>(ref T value) { return "generic"; }

        public string DescribeEnumerableConversion(ConversionTarget value) { return value.Value; }
        public string DescribeEnumerableConversion<T>(IEnumerable<T> value) { return "generic"; }

        public string DescribeLiteralConversion(ConversionTarget value, double number) { return value.Value; }
        public string DescribeLiteralConversion<T>(T value, string text) { return "generic"; }

        // An object path argument can't be passed to the string overload, so main calls the generic one.
        public object ObjectValue { get; }
        public string DescribePathType(string value) { return "string"; }
        public string DescribePathType<T>(T value) { return "generic"; }

        public string DescribeSharedCall() { return "unused"; }
        public string DescribeSharedCall(string value) { return "string"; }
        public string DescribeSharedCall<T>(T value) { return typeof(T).Name; }

        // The generic overload only applies through its object parameter, where the selected overload
        // is the better conversion.
        public string DescribeObjectPosition(ConversionTarget value, string text) { return value.Value; }
        public string DescribeObjectPosition<T>(object value, T text) { return "generic"; }

        public ClassWithMoreSpecificOverload MoreSpecificOverloads { get; }

        // BindBack passes the string member value, which only converts implicitly to TextTarget.
        public void SetFromText(TextTarget value) { }
        public void SetFromText<T>(T value) { }

        public ClassWithPrivateGenericOverload PrivateGenericOverloads { get; }

        public ClassWithProtectedSelectedOverload ProtectedSelectedOverload { get; }

        public GenericOwnerWithOptionalOverload<object> OptionalOwner { get; }

        public ProtectedArityOverride ProtectedArity { get; }

        // Excluding the generic overload must not rename the last one to collide with Collide1.
        public string Collide() { return "Collide()"; }
        public string Collide<T>(T value) { return "Collide<T>(T)"; }
        public string Collide(int a, int b) { return "Collide(int, int)"; }
        public string Collide1(int a, int b) { return "Collide1(int, int)"; }

        // With the generic overload first, the non generic one must not take the name of Shadow1.
        public T Shadow<T>(T value) { return value; }
        public string Shadow(object value) { return "Shadow(object)"; }
        public string Shadow1(object value) { return "Shadow1(object)"; }

        public DerivedWithGenericOverload Inherited { get; }

        public LeafOfGenericAncestor InheritedFromGenericAncestor { get; }

        public OverrideOfBaseWithGeneric OverrideOfBase { get; }

        public OverrideNextToGeneric OverrideNextToGenericOverload { get; }

        public OverrideOfSameSignatureVirtual OverrideOfSameSignature { get; }

        public OverrideOfGenericVirtual GenericVirtualOverride { get; }

        public GenericHidingProtectedOverload ProtectedHidden { get; }

        public GenericHidingProtectedHandler ProtectedHandlers { get; }

        public ClosedGenericOverride ClosedOverride { get; }

        // Overloads are named after their index, so CollideMain(object) and CollideMain1(object) share a
        // name. This predates generic overload support and is kept as on main.
        public string CollideMain() { return "CollideMain()"; }
        public string CollideMain(object value) { return "CollideMain(object)"; }
        public string CollideMain1(object value) { return "CollideMain1(object)"; }

        public static explicit operator Thickness(BindPathParserClass instance)
        {
            return new Thickness(20);
        }

        public Button SomeButton { get; }

        public object NullObject { get; }

        public AnotherClassForPathing InnerClass { get; }

        public BindPathParserClass()
        {
            foreach (var color in Rainbow)
            {
                RainbowAsString.Add(color.ToString(), color);
            }
        }
    }
}
