// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using System;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;

namespace GenericOverloads
{
    internal static class Generic
    {
        // Calling a generic overload from the generated code fails the build.
        public const string Message = "x:Bind must not call the generic overload";
    }

    public class BaseWithNonGeneric
    {
        public string DescribeInherited(object value) { return "base"; }
        public static string StaticDescribe(object value) { return "base"; }
    }

    public class DerivedWithGeneric : BaseWithNonGeneric
    {
        [Obsolete(Generic.Message, true)] public string DescribeInherited<T>(T value) { return "generic"; }
        [Obsolete(Generic.Message, true)] public static string StaticDescribe<T>(T value) { return "generic"; }
    }

    public class AncestorWithGeneric
    {
        [Obsolete(Generic.Message, true)] public string DescribeAncestor<T>(T value) { return "generic"; }
    }

    public class MiddleWithNonGeneric : AncestorWithGeneric
    {
        public string DescribeAncestor(object value) { return "middle"; }
    }

    public class VirtualBaseWithGeneric
    {
        public virtual string DescribeVirtual(object value) { return "base"; }
        [Obsolete(Generic.Message, true)] public string DescribeVirtual<T>(T value) { return "generic"; }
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
        [Obsolete(Generic.Message, true)] public string DescribeOverride<T>(T value) { return "generic"; }
    }

    public sealed partial class MainPage : Page
    {
        public MainPage()
        {
            this.InitializeComponent();
        }

        public int Count { get; set; } = 1;
        public string Title { get; set; } = "title";
        public DerivedWithGeneric Inherited { get; } = new DerivedWithGeneric();
        public MiddleWithNonGeneric Ancestor { get; } = new MiddleWithNonGeneric();
        public OverrideOfBaseWithGeneric OverrideOfBase { get; } = new OverrideOfBaseWithGeneric();
        public OverrideNextToGeneric OverrideNextToGeneric { get; } = new OverrideNextToGeneric();

        // The overloads from issue #9030, in the same order.
        [Obsolete(Generic.Message, true)] public V UnwrapNullable<V>(V value, V defaultValue) where V : class { return value ?? defaultValue; }
        [Obsolete(Generic.Message, true)] public V UnwrapNullable<V>(V? value, V defaultValue) where V : struct { return value ?? defaultValue; }
        public bool UnwrapNullable(bool? value, bool defaultValue) { return value ?? defaultValue; }

        [Obsolete(Generic.Message, true)] public string Describe<T>(T value) { return "generic"; }
        public string Describe(object value) { return "object"; }

        [Obsolete(Generic.Message, true)] public void Handler<T>(object sender, T args) { }
        public void Handler(object sender, object args) { }

        public string Echo(string value) { return value; }
        [Obsolete(Generic.Message, true)] public void SetTitle<T>(T value) { }
        public void SetTitle(string value) { Title = value; }

        [Obsolete(Generic.Message, true)] public string DescribeOptional<T>(T value, int extra = 0) { return "generic"; }
        public string DescribeOptional(object value) { return "object"; }

        [Obsolete(Generic.Message, true)] public string DescribeParams<T>(params T[] values) { return "generic"; }
        public string DescribeParams(object first, object second) { return "object"; }

        // The type parameter only appears in the return type, so this overload never applies.
        public T DescribeReturnOnly<T>(object value) { return default(T); }
        public string DescribeReturnOnly(string value) { return value; }
    }
}
