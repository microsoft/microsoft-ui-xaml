// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Linq;
using System.Reflection;
using System.Xaml;

namespace Microsoft.UI.Xaml.Markup.Compiler
{
    using Lmr;
    using Utilities;

    /// <summary>
    /// Tracks the support for C# union types (that is, types implementing <c>System.Runtime.CompilerServices.IUnion</c>)
    /// of a project. Unions reach WinUI as a boxed wrapper around the actual case value, so templates that bind to
    /// one of the case types need to unwrap it first. This type decides whether the generated code needs to do that.
    /// </summary>
    internal sealed class UnionTypeSupport
    {
        /// <summary>The lazily resolved case types of the unions the project can see, which are <see langword="null"/> if unknown.</summary>
        private readonly Lazy<IReadOnlyCollection<Type>> caseTypes;

        /// <summary>Creates a new <see cref="UnionTypeSupport"/> instance.</summary>
        /// <param name="isSupported">Whether the project can use <c>IUnion</c> from the generated code.</param>
        /// <param name="caseTypesResolver">
        /// Produces the case types of all the unions the project can see, or returns <see langword="null"/> if
        /// they can't be determined. It is only invoked if some template needs to know. If the resolver itself is
        /// <see langword="null"/>, the case types are unknown.
        /// </param>
        public UnionTypeSupport(bool isSupported, Func<IReadOnlyCollection<Type>> caseTypesResolver)
        {
            this.IsSupported = isSupported;
            this.caseTypes = new Lazy<IReadOnlyCollection<Type>>(caseTypesResolver ?? (() => null));
        }

        /// <summary>Gets the instance to use for projects that don't support union types.</summary>
        public static UnionTypeSupport Unsupported { get; } = new UnionTypeSupport(false, null);

        /// <summary>Gets whether the project can use <c>IUnion</c> from the generated code.</summary>
        public bool IsSupported { get; }

        /// <summary>
        /// Creates the union support for a project. A new instance is needed for every compilation, as it keeps
        /// track of types that are only valid for as long as the type universe they come from.
        /// </summary>
        /// <param name="loadedAssemblies">The assemblies to look for <c>IUnion</c> in.</param>
        /// <param name="localAssembly">The assembly being compiled, whose types are accessible to the generated code.</param>
        /// <param name="getSystemRuntimeAssembly">Loads <c>System.Runtime</c>, which isn't loaded eagerly (and where <c>IUnion</c> is defined).</param>
        /// <param name="assembliesToScan">The assemblies that can define unions the project might be handed.</param>
        /// <param name="isLibrary">Whether the project is a library, which can be consumed by projects defining more unions.</param>
        public static UnionTypeSupport Create(
            IEnumerable<Assembly> loadedAssemblies,
            Assembly localAssembly,
            Func<Assembly> getSystemRuntimeAssembly,
            IEnumerable<Assembly> assembliesToScan,
            bool isLibrary)
        {
            if (!IsUnionInterfaceAvailable(loadedAssemblies, localAssembly, getSystemRuntimeAssembly))
            {
                return Unsupported;
            }

            // The unions that consumers of a library might define can't be seen from here.
            return new UnionTypeSupport(true, isLibrary ? null : new Func<IReadOnlyCollection<Type>>(() => GetCaseTypes(assembliesToScan)));
        }

        /// <summary>
        /// Checks whether a template with the given x:DataType could be handed a union wrapping an instance of it. The source of
        /// a template's items can't be tracked statically (templates are looked up by key, shared across pages, picked
        /// by selectors, and their source can be replaced from code), so this can only be narrowed down using the unions
        /// visible to the project. Templates that can't possibly be handed one then don't pay for the unwrapping.
        /// </summary>
        public bool CanBeUnionCase(XamlType dataType)
        {
            if (!IsSupported)
            {
                return false;
            }

            Type type = dataType.UnderlyingType;

            // Any value is already an object, so there is never anything to unwrap.
            if (type == null || type.FullName == "System.Object")
            {
                return false;
            }

            IReadOnlyCollection<Type> unionCaseTypes = caseTypes.Value;

            // If the case types are unknown, assume the worst.
            if (unionCaseTypes == null)
            {
                return true;
            }

            foreach (Type caseType in unionCaseTypes)
            {
                if (!AreProvablyDisjoint(caseType, type))
                {
                    return true;
                }
            }

            return false;
        }

        /// <summary>Checks whether <c>IUnion</c> is accessible to the generated code, ignoring internal polyfills in unrelated references.</summary>
        /// <remarks><c>IUnion</c> lives in <c>System.Runtime</c>, which might not be loaded yet, as it can be a system extra reference.</remarks>
        private static bool IsUnionInterfaceAvailable(
            IEnumerable<Assembly> loadedAssemblies,
            Assembly localAssembly,
            Func<Assembly> getSystemRuntimeAssembly)
        {
            bool IsAccessibleUnionInterface(Assembly assembly)
            {
                Type type = assembly.GetTypeLmr(KnownTypes.IUnion);

                return type != null && type.IsInterface && (type.IsPublic || assembly == localAssembly);
            }

            foreach (Assembly assembly in loadedAssemblies)
            {
                if (IsAccessibleUnionInterface(assembly))
                {
                    return true;
                }
            }

            Assembly systemRuntime = getSystemRuntimeAssembly();

            return systemRuntime != null && IsAccessibleUnionInterface(systemRuntime);
        }

        /// <summary>Gets the case types of all union types defined by the given assemblies, or <see langword="null"/> if they can't be determined.</summary>
        private static IReadOnlyCollection<Type> GetCaseTypes(IEnumerable<Assembly> assemblies)
        {
            return GetCaseTypesFromTypes(EnumerateTypes(assemblies));
        }

        /// <summary>Enumerates the types of the assemblies that could define unions.</summary>
        /// <remarks>This is lazy on purpose, as types can fail to load while enumerating, which needs to be handled by the caller.</remarks>
        private static IEnumerable<Type> EnumerateTypes(IEnumerable<Assembly> assemblies)
        {
            foreach (Assembly assembly in assemblies)
            {
                // Resolving the interfaces of a type is expensive, so skip assemblies that can't define unions
                if (!CanDefineUnions(assembly))
                {
                    continue;
                }

                foreach (Type type in assembly.GetTypesLmr())
                {
                    yield return type;
                }
            }
        }

        /// <summary>Gets the case types of all union types (ie. types implementing <c>IUnion</c>) among the given types, or <see langword="null"/> if they can't be determined.</summary>
        private static IReadOnlyCollection<Type> GetCaseTypesFromTypes(IEnumerable<Type> types)
        {
            var caseTypes = new HashSet<Type>();

            try
            {
                foreach (Type type in types)
                {
                    // Unions are classes or structs, so rule out everything else with cheap checks before looking at the
                    // interfaces of each type, which can need to resolve type references. Abstract types can't be created, and
                    // the types deriving from them are inspected on their own, as they implement the same interfaces.
                    if (type.IsInterface || type.IsAbstract || type.IsEnum || type.GetInterfaceLmr(KnownTypes.IUnion) == null)
                    {
                        continue;
                    }

                    // The runtime unwrapping works for any IUnion, so if the cases of one can't be determined
                    // (eg. because it creates its values in a way other than the union creation members), then
                    // no template can be ruled out.
                    if (!TryAddCaseTypes(type, caseTypes))
                    {
                        return null;
                    }
                }
            }
            catch (Exception)
            {
                // Metadata that can't be read means we can't rule out any union, which is always safe.
                return null;
            }

            return caseTypes;
        }

        /// <summary>Adds the case types of a union type, or returns <see langword="false"/> if there aren't any (or they can't be determined).</summary>
        private static bool TryAddCaseTypes(Type union, HashSet<Type> caseTypes)
        {
            var unionCaseTypes = new List<Type>();

            // The cases of a union are the parameter types of its single parameter constructors. If the union has a union
            // member provider (a nested IUnionMembers interface), they are the ones of the static 'Create' methods declared
            // there (or inherited by the provider) instead. The unwrapping works for any IUnion, though, so for a union that
            // doesn't follow this exactly, take both into account. The return types of the 'Create' methods aren't checked
            // either, as taking extra members into account is always safe.
            foreach (ConstructorInfo constructor in union.GetConstructorsLmr())
            {
                if (!TryAddCaseType(constructor.GetParameters(), unionCaseTypes))
                {
                    return false;
                }
            }

            Type provider = union.GetNestedTypeLmr("IUnionMembers", BindingFlags.Public | BindingFlags.NonPublic);

            if (provider != null && provider.IsInterface)
            {
                if (!TryAddCreateMethodCaseTypes(provider, unionCaseTypes))
                {
                    return false;
                }

                foreach (Type baseInterface in provider.GetInterfacesLmr())
                {
                    if (!TryAddCreateMethodCaseTypes(baseInterface, unionCaseTypes))
                    {
                        return false;
                    }
                }
            }

            // A union always has at least one case
            if (unionCaseTypes.Count == 0)
            {
                return false;
            }

            caseTypes.UnionWith(unionCaseTypes);

            return true;
        }

        /// <summary>Adds the case types of the <c>Create</c> methods of a union member provider interface.</summary>
        private static bool TryAddCreateMethodCaseTypes(Type provider, List<Type> unionCaseTypes)
        {
            foreach (MethodInfo method in provider.GetMethodsLmr(BindingFlags.Public | BindingFlags.Static | BindingFlags.DeclaredOnly))
            {
                if (method.Name == "Create" && !TryAddCaseType(method.GetParameters(), unionCaseTypes))
                {
                    return false;
                }
            }

            return true;
        }

        /// <summary>Adds the case type of a creation member (the ones with a single parameter), or returns <see langword="false"/> if the cases can't be determined.</summary>
        private static bool TryAddCaseType(ParameterInfo[] parameters, List<Type> unionCaseTypes)
        {
            if (parameters.Length == 1)
            {
                Type caseType = parameters[0].ParameterType;

                // Creation members can take their value by 'in', which is reported as a by-ref type
                if (caseType.IsByRef)
                {
                    caseType = caseType.GetElementType();
                }

                if (caseType == null || caseType.IsByRef || caseType.IsPointer)
                {
                    return false;
                }

                unionCaseTypes.Add(caseType);
            }

            return true;
        }

        /// <summary>Checks whether an assembly could define union types, which the BCL and WinRT projections never do.</summary>
        /// <remarks>Projects reference hundreds of assemblies, so anything not recognized is scanned, which is always safe.</remarks>
        private static bool CanDefineUnions(Assembly assembly)
        {
            AssemblyName name = assembly.GetName();

            // Metadata for WinRT types (.winmd files) can't define C# unions
            if (name.ContentType == AssemblyContentType.WindowsRuntime)
            {
                return false;
            }

            // C#/WinRT projections for the Windows SDK and WinUI. Name suffixes like ".Projection" or ".Interop"
            // aren't enough to tell projections apart, as ordinary app or model assemblies can use them too.
            if (name.Name == "Microsoft.WinUI" ||
                name.Name == "Microsoft.Windows.SDK.NET" ||
                name.Name == "WinRT.Runtime")
            {
                return false;
            }

            // Assemblies from the BCL, which are signed with one of the well-known .NET keys
            if (name.Name == "mscorlib" ||
                name.Name == "netstandard" ||
                name.Name == "WindowsBase" ||
                name.Name.StartsWith("System.", StringComparison.Ordinal) ||
                name.Name.StartsWith("Microsoft.CSharp", StringComparison.Ordinal) ||
                name.Name.StartsWith("Microsoft.VisualBasic", StringComparison.Ordinal))
            {
                byte[] publicKeyToken = name.GetPublicKeyToken();

                // An assembly without a key token can't be one of the BCL ones, so it is scanned
                if (publicKeyToken != null &&
                    (publicKeyToken.SequenceEqual(WellKnownPublicKeyTokens.MSCorLib) ||
                     publicKeyToken.SequenceEqual(WellKnownPublicKeyTokens.SystemRuntime) ||
                     publicKeyToken.SequenceEqual(WellKnownPublicKeyTokens.SystemMemory) ||
                     publicKeyToken.SequenceEqual(WellKnownPublicKeyTokens.SystemPrivateCoreLib)))
                {
                    return false;
                }
            }

            return true;
        }

        /// <summary>Checks whether no object can be an instance of both given types.</summary>
        /// <remarks>
        /// This is deliberately conservative: a union case type can be a base of the data type (<c>union(IAnimal, int)</c> with <c>Dog</c>),
        /// or the other way around (<c>union(Dog, Cat)</c> with <c>IAnimal</c>), and unrelated interfaces or unsealed classes can still meet
        /// in a subclass, so only pairs that can't ever overlap are ruled out.
        /// </remarks>
        private static bool AreProvablyDisjoint(Type first, Type second)
        {
            // Generic case types (eg. OneOrMore<T>) can't be matched statically, and variance isn't modeled here.
            if (first.ContainsGenericParameters || second.ContainsGenericParameters || first.IsGenericType || second.IsGenericType)
            {
                return false;
            }

            if (first.IsAssignableFrom(second) || second.IsAssignableFrom(first))
            {
                return false;
            }

            if (first.IsInterface && second.IsInterface)
            {
                return false;
            }

            // An interface the other type doesn't implement can only be shared by subclasses of the other type.
            if (first.IsInterface || second.IsInterface)
            {
                Type other = first.IsInterface ? second : first;

                return other.IsSealed || other.IsValueType;
            }

            // Two unrelated classes or structs can't share instances, as neither derives from the other.
            return true;
        }
    }
}
