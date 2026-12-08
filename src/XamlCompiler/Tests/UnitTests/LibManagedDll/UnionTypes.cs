// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using System;

// Polyfills for the C# 15 union types runtime support, which isn't part of the older targeted frameworks
#if !NET11_0_OR_GREATER
namespace System.Runtime.CompilerServices
{
    [AttributeUsage(AttributeTargets.Class | AttributeTargets.Struct)]
    public sealed class UnionAttribute : Attribute
    {
    }

    public interface IUnion
    {
        object Value { get; }
    }
}
#endif

namespace LibManagedDll
{
    // Case types that are only used by the unions below, so each test can tell them apart

    public class UnionInBird
    {
        public string Name { get; set; }
    }

    public class UnionDog
    {
        public string Name { get; set; }
    }

    // A union whose creation members take the case by 'in'
    [System.Runtime.CompilerServices.Union]
    public struct UnionWithInConstructor : System.Runtime.CompilerServices.IUnion
    {
        private readonly object _value;

        public UnionWithInConstructor(in UnionInBird value) { _value = value; }

        public object Value => _value;
    }

    public class UnionProvidedCat
    {
        public string Name { get; set; }
    }

    public class UnionProvidedBird
    {
        public string Name { get; set; }
    }

    public class UnionProvidedBase
    {
        public string Name { get; set; }
    }

    public class UnionProvidedConstructed
    {
        public string Name { get; set; }
    }

    // A union whose cases come from the creation members of its union member provider, and not from its constructors
    [System.Runtime.CompilerServices.Union]
    public sealed class UnionWithProvider : UnionWithProvider.IUnionMembers, System.Runtime.CompilerServices.IUnion
    {
        private object _value;

        private UnionWithProvider() { }

        // Not a creation member for a union with a provider, but it can still be used to create the union
        public UnionWithProvider(UnionProvidedConstructed value) { _value = value; }

        public interface IUnionMembersBase
        {
            public static UnionWithProvider Create(UnionProvidedBase value) => new UnionWithProvider { _value = value };
        }

        public interface IUnionMembers : IUnionMembersBase
        {
            public static UnionWithProvider Create(UnionProvidedCat value) => new UnionWithProvider { _value = value };

            public static UnionWithProvider Create(in UnionProvidedBird value) => new UnionWithProvider { _value = value };

            object Value { get; }
        }

        object IUnionMembers.Value => _value;

        object System.Runtime.CompilerServices.IUnion.Value => _value;
    }

    // An IUnion that doesn't expose any creation members the compiler can read the cases from
    public sealed class UnionWithoutKnownCases : System.Runtime.CompilerServices.IUnion
    {
        private UnionWithoutKnownCases() { }

        public static UnionWithoutKnownCases FromBird(UnionInBird value) => new UnionWithoutKnownCases();

        public object Value => null;
    }
}
