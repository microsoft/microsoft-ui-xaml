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
}
