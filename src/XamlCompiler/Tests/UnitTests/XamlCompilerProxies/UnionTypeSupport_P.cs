// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using System;
using System.Collections.Generic;
using System.Reflection;

namespace Win8Xaml.CompilerProxies
{
    public static class UnionTypeSupport
    {
        static readonly ProxyHelper _unionTypeSupportType;
        static readonly MethodInfo _create;
        static readonly MethodInfo _canDefineUnions;
        static readonly MethodInfo _isBclAssembly;
        static readonly MethodInfo _areProvablyDisjoint;
        static readonly MethodInfo _getCaseTypesFromTypes;

        static UnionTypeSupport()
        {
            _unionTypeSupportType = new ProxyHelper("Microsoft.UI.Xaml.Markup.Compiler.UnionTypeSupport");
            _create = _unionTypeSupportType.GetStaticMethod("Create");
            _canDefineUnions = _unionTypeSupportType.GetMethod("CanDefineUnions", BindingFlags.NonPublic | BindingFlags.Static);
            _isBclAssembly = _unionTypeSupportType.GetMethod("IsBclAssembly", BindingFlags.NonPublic | BindingFlags.Static);
            _areProvablyDisjoint = _unionTypeSupportType.GetMethod("AreProvablyDisjoint", BindingFlags.NonPublic | BindingFlags.Static);
            _getCaseTypesFromTypes = _unionTypeSupportType.GetMethod("GetCaseTypesFromTypes", BindingFlags.NonPublic | BindingFlags.Static);
        }

        // Creates an instance with the case types found among the given types (using the real scan)
        public static object CreateInstanceFromTypes(IEnumerable<Type> types)
        {
            Func<IReadOnlyCollection<Type>> resolver = () => (IReadOnlyCollection<Type>)_getCaseTypesFromTypes.Invoke(null, new object[] { types });

            return _unionTypeSupportType.CreateInstance(new object[] { true, resolver });
        }

        // Creates an instance like the compiler does, where IUnion is looked up in the given assemblies
        public static object Create(IEnumerable<Assembly> loadedAssemblies, IEnumerable<Assembly> assembliesToScan, bool isLibrary)
        {
            Func<Assembly> getSystemRuntimeAssembly = () => null;

            return _create.Invoke(null, new object[] { loadedAssemblies, null, getSystemRuntimeAssembly, assembliesToScan, isLibrary });
        }

        public static bool CanDefineUnions(Assembly assembly)
        {
            return (bool)_canDefineUnions.Invoke(null, new object[] { assembly });
        }

        public static bool IsBclAssembly(AssemblyName name)
        {
            return (bool)_isBclAssembly.Invoke(null, new object[] { name });
        }

        public static bool AreProvablyDisjoint(Type first, Type second)
        {
            return (bool)_areProvablyDisjoint.Invoke(null, new object[] { first, second });
        }
    }
}
