// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Xaml;
using System.Linq;
using Microsoft.UI.Xaml.Markup.Compiler.Lmr;

namespace Microsoft.UI.Xaml.Markup.Compiler.CodeGen
{
    using DirectUI;

    class TypeForCodeGen
    {
        DirectUIXamlType _xamlType;
        String _standardName = null;
        String _systemName = null;
        String _memberFriendlyName = null;
        LanguageSpecificString _languageSpecificString;

        public TypeForCodeGen(XamlType xamlType)
        {
            _xamlType = (DirectUIXamlType)xamlType;
        }

        public Type UnderlyingType
        {
            get { return _xamlType.UnderlyingType; }
        }

        // Standard name aka WinRT name
        public string StandardName
        {
            get
            {
                if (_standardName == null)
                {
                    _standardName = XamlSchemaCodeInfo.GetFullGenericNestedName(_xamlType.UnderlyingType, ProgrammingLanguage.IdlWinRT, false);
                }
                return _standardName;
            }
        }

        // System Name type.FullName, including ugly Generic`[[ syntax
        public string SystemName
        {
            get
            {
                if (_systemName == null)
                {
                    _systemName = _xamlType.UnderlyingType.FullName;
                }
                return _systemName;
            }
        }

        public LanguageSpecificString FullName
        {
            get
            {
                if (_languageSpecificString == null)
                {
                    _languageSpecificString = new LanguageSpecificString(
                        () => XamlSchemaCodeInfo.GetFullGenericNestedName(_xamlType.UnderlyingType, ProgrammingLanguage.CppCX, true),
                        () => XamlSchemaCodeInfo.GetFullGenericNestedName(_xamlType.UnderlyingType, ProgrammingLanguage.CppWinRT, true),
                        () => XamlSchemaCodeInfo.GetFullGenericNestedName(_xamlType.UnderlyingType, ProgrammingLanguage.CSharp, true),
                        () => XamlSchemaCodeInfo.GetFullGenericNestedName(_xamlType.UnderlyingType, ProgrammingLanguage.VB, true)
                        );
                }
                return _languageSpecificString;
            }
        }

        // Full Type name usable as a C++ variable or function name (i.e. '_' instead of namespace/generic/template separators).
        public string MemberFriendlyName
        {
            get
            {
                if (_memberFriendlyName == null)
                {
                    _memberFriendlyName = this.StandardName.GetMemberFriendlyName();
                }
                return _memberFriendlyName;
            }
        }
    }

    public static class TypeForCodeGenExtensionMethods
    {
        static Dictionary<XamlType, TypeForCodeGen> cache = new Dictionary<XamlType, TypeForCodeGen>();

        private static TypeForCodeGen GetTypeForCodeGen(this XamlType type)
        {
            TypeForCodeGen tfcg;
            if (cache.ContainsKey(type))
            {
                tfcg = cache[type];
            }
            else
            {
                tfcg = new TypeForCodeGen(type);
                cache.Add(type, tfcg);
            }
            return tfcg;
        }

        public static string CSharpName(this XamlType type)
        {
            return GetTypeForCodeGen(type).FullName.CSharpName();
        }

        public static string CppCXName(this XamlType type, bool IncludeHatIfApplicable = true)
        {
            TypeForCodeGen tfcg = GetTypeForCodeGen(type);
            if (type.UnderlyingType.IsValueType || !IncludeHatIfApplicable)
            {
                return tfcg.FullName.CppCXName();
            }
            else
            {
                return tfcg.FullName.CppCXName() + "^";
            }
        }

        public static string CppWinRTName(this XamlType type)
        {
            return GetTypeForCodeGen(type).FullName.CppWinRTName();
        }

        public static string MemberFriendlyName(this XamlType type)
        {
            return GetTypeForCodeGen(type).MemberFriendlyName;
        }

        public static string VBName(this XamlType type)
        {
            return GetTypeForCodeGen(type).FullName.VBName();
        }

        public static IEnumerable<Parameter> TryGetInvokeParameters(this Type multicastDelegate)
        {
            return GetInvokeParameters(multicastDelegate, false);
        }

        public static IEnumerable<Parameter> GetInvokeParameters(this Type multicastDelegate, bool throwOnError = true)
        {
            if (multicastDelegate.BaseType.FullName != KnownTypes.MulticastDelegate)
            {
                if (throwOnError)
                {
                    throw new ArgumentException($"Type '{multicastDelegate.BaseType.FullName}' is not a multi cast delegate.");
                }
                else
                {
                    return null;
                }
            }
            var invokeMethodInfo = multicastDelegate.GetMethodLmr(KnownMembers.Invoke);
            if (invokeMethodInfo == null)
            {
                if (throwOnError)
                {
                    throw new ArgumentException($"Type '{multicastDelegate.BaseType.FullName}' does not have an Invoke method.");
                }
                else
                {
                    return null;
                }
            }
            return invokeMethodInfo.GetParameters().Select(p => new Parameter(p));
        }

        public static string ForCall(this IEnumerable<Parameter> parameters)
        {
            return parameters.Select(p => p.Name).ToCommaSeparatedValues();
        }

        /// <summary>
        /// The arguments for a call to the overload x:Bind selected. When a generic overload with the
        /// same name could also take these arguments (see <see cref="MethodStep.CastsArgumentsInCSharp"/>),
        /// each argument is cast to its parameter type, so that C# and VB overload resolution prefers
        /// the selected non generic overload over an inferred generic one.
        /// WinRT metadata has no generic methods, so C++ calls are unchanged.
        /// </summary>
        public static LanguageSpecificString CallArguments(this MethodStep method, IReadOnlyList<Type> argumentTypes)
        {
            string arguments = method.Parameters.ForCall();
            bool pinsCall = method.PinsCall(argumentTypes);
            return new LanguageSpecificString(
                () => arguments,
                () => arguments,
                () => !(pinsCall && method.CastsArgumentsInCSharp) ? arguments : method.Parameters.Select(p =>
                    $"({XamlSchemaCodeInfo.GetFullGenericNestedName(p.ParameterType, ProgrammingLanguage.CSharp, true)}){p.Name}").ToCommaSeparatedValues(),
                () => !(pinsCall && method.CastsArgumentsInVisualBasic) ? arguments : method.Parameters.Select(p =>
                    $"CType({p.Name}, {XamlSchemaCodeInfo.GetFullGenericNestedName(p.ParameterType, ProgrammingLanguage.VB, true)})").ToCommaSeparatedValues());
        }

        // The call is only pinned to the selected overload when each argument already is of its
        // parameter type, or converts to it by reference or boxing. The casts then can't change the
        // argument values. Otherwise the selected overload may not even apply, and main's call to a
        // generic overload is kept.
        private static bool PinsCall(this MethodStep method, IReadOnlyList<Type> argumentTypes)
        {
            return method.MayPinCall &&
                argumentTypes != null &&
                argumentTypes.Count == method.Parameters.Count &&
                method.Parameters.Select((p, i) => argumentTypes[i] != null && argumentTypes[i].CanAssignDirectlyWithNoImplicitCast(p.ParameterType)).All(b => b);
        }

        /// <summary>
        /// The receiver for a call to the overload x:Bind selected. See <see cref="MethodStep.CallReceiverType"/>.
        /// </summary>
        public static LanguageSpecificString CallReceiver(this MethodStep method, ICodeGenOutput receiver, IReadOnlyList<Type> argumentTypes)
        {
            Type receiverType = method.CallReceiverType;
            if (receiverType == null || !method.PinsCall(argumentTypes))
            {
                return new LanguageSpecificString(receiver.CppCXName, receiver.CppWinRTName, receiver.CSharpName, receiver.VBName);
            }

            string csType = XamlSchemaCodeInfo.GetFullGenericNestedName(receiverType, ProgrammingLanguage.CSharp, true);
            string vbType = XamlSchemaCodeInfo.GetFullGenericNestedName(receiverType, ProgrammingLanguage.VB, true);
            return new LanguageSpecificString(
                receiver.CppCXName,
                receiver.CppWinRTName,
                () => method.IsStatic ? csType : $"(({csType}){receiver.CSharpName()})",
                () => method.IsStatic ? vbType : $"CType({receiver.VBName()}, {vbType})");
        }

        public static LanguageSpecificString Declaration(this IEnumerable<Parameter> parameters)
        {
            var cppDeclarations = parameters.Select(p => CppWinRTDeclaration(p));
            var csDeclarations = parameters.Select(p => $"{XamlSchemaCodeInfo.GetFullGenericNestedName(p.ParameterType, ProgrammingLanguage.CSharp, true)} {p.Name}");
            var vbDeclarations = parameters.Select(p => $"{p.Name} As {XamlSchemaCodeInfo.GetFullGenericNestedName(p.ParameterType, ProgrammingLanguage.VB, true)}");
            var cxDeclarations = parameters.Select(p => string.Format("{0}{1} {2}",
                XamlSchemaCodeInfo.GetFullGenericNestedName(p.ParameterType, ProgrammingLanguage.CppCX, true),
                p.ParameterType.IsValueType ? "" : " ^ ", p.Name));

            return new LanguageSpecificString(
                () => cxDeclarations.ToCommaSeparatedValues(),
                () => cppDeclarations.ToCommaSeparatedValues(),
                () => csDeclarations.ToCommaSeparatedValues(),
                () => vbDeclarations.ToCommaSeparatedValues());
        }

        /// <summary>
        /// Renders one delegate parameter using C++/WinRT projection rules:
        ///
        ///     String a         -> hstring const& a
        ///     UInt32[] a       -> array_view<uint32_t const> a
        ///     ref UInt32[] a   -> array_view<uint32_t> a
        ///     out UInt32[] a   -> com_array<uint32_t>& a
        ///     out String a     -> hstring& a
        ///
        /// Fill and pass arrays are non-byref metadata arrays distinguished by [out]; receive
        /// arrays and scalar out parameters are byref and are projected from their element type.
        /// </summary>
        private static string CppWinRTDeclaration(Parameter parameter)
        {
            string cppName(Type t) => XamlSchemaCodeInfo.GetFullGenericNestedName(t, ProgrammingLanguage.CppWinRT, true);

            Type parameterType = parameter.ParameterType;

            if (parameterType.IsByRef)
            {
                Type target = parameterType.GetElementType();
                return $"{cppName(target)}& {parameter.Name}";
            }

            if (parameterType.IsArray)
            {
                string element = cppName(parameterType.GetElementType());
                return parameter.IsOut
                    ? $"::winrt::array_view<{element}> {parameter.Name}"
                    : $"::winrt::array_view<{element} const> {parameter.Name}";
            }

            return $"{cppName(parameterType)} const& {parameter.Name}";
        }
    }
}
