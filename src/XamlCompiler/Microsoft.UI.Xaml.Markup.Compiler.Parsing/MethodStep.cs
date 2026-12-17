// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Linq;
using System.Reflection;
using System.Xaml;
using Microsoft.UI.Xaml.Markup.Compiler.Lmr;

namespace Microsoft.UI.Xaml.Markup.Compiler
{
    public class MethodStep : BindPathStep
    {
        private MemberInfo[] methodInfos;
        private readonly IList<Parameter> parameters;
        public override bool IsIncludedInUpdate => false;
        public override string UniqueName { get; }
        public override XamlType ValueType { get; }
        public bool IsOverloaded { get; }

        /// <summary>
        /// Whether the generated C# and VB calls have to cast their arguments to the selected
        /// overload's parameter types. Generic overloads are never selected, but the generated call
        /// goes through the language's own overload resolution, which could still pick one of them.
        /// C# drops methods of base classes when a more derived class has an applicable one, so only
        /// generic overloads declared next to the selected overload compete with it. VB keeps base
        /// class overloads, so generic overloads declared on its base classes compete too. Generic
        /// overloads declared on derived classes are handled by <see cref="CallReceiverType"/>.
        /// </summary>
        public bool CastsArgumentsInCSharp { get; }
        public bool CastsArgumentsInVisualBasic { get; }
        public bool IsStatic { get; }
        public string MethodName { get; }
        public XamlType OwnerType { get; }

        public MethodStep(MemberInfo[] memberInfos, XamlType ownerType, BindPathStep parent, ApiInformation apiInformation)
            : this(memberInfos, FirstSelectableOverload(memberInfos), ownerType, parent, apiInformation)
        { }

        /// <summary>
        /// x:Bind cannot resolve or validate open generic method signatures, so generic method
        /// definitions are excluded from overload selection. Members of other kinds that share the
        /// name, such as a hidden base class property, are not overloads either.
        /// </summary>
        public static bool IsSelectableOverload(MemberInfo member)
        {
            return member is MethodInfo method && !method.IsGenericMethodDefinition;
        }

        private static uint FirstSelectableOverload(MemberInfo[] memberInfos)
        {
            for (uint i = 0; i < memberInfos.Length; i++)
            {
                if (IsSelectableOverload(memberInfos[i]))
                {
                    return i;
                }
            }
            throw new ArgumentException("memberInfos must contain a non generic method");
        }

        // The selected overload keeps its index in the full member list, as it did before generic
        // overloads were excluded, so the remaining overloads keep their unique names. Only the
        // first selectable overload takes the plain name, which no other overload can use.
        private MethodStep(MemberInfo[] memberInfos, uint selectedOverload, XamlType ownerType, BindPathStep parent, ApiInformation apiInformation)
            : base(null, parent, apiInformation)
        {
            if (memberInfos.Length < 1)
            {
                throw new ArgumentException("methodInfos must not be empty");
            }
            MethodInfo selectedMethod = memberInfos[selectedOverload] as MethodInfo;
            methodInfos = memberInfos;
            MethodName = selectedMethod.Name;
            IsOverloaded = memberInfos.Count(IsSelectableOverload) > 1;

            // Only generic overloads that can take the call's arguments compete with the selected one.
            // Pinning the call when none can would change how C# converts the arguments, for example
            // to a user defined explicit operator instead of an implicit one.
            int argumentCount = selectedMethod.GetParameters().Length;
            MethodInfo[] competingGenericOverloads = memberInfos.OfType<MethodInfo>()
                .Where(m => m.IsGenericMethodDefinition && CanTakeArgumentCount(m, argumentCount) && CanInferTypeArguments(m, argumentCount))
                .ToArray();
            Type selectedType = CSharpDeclaringType(selectedMethod);
            CastsArgumentsInCSharp = competingGenericOverloads.Any(m => CSharpDeclaringType(m).Equals(selectedType));
            CastsArgumentsInVisualBasic = competingGenericOverloads.Any(m =>
                CSharpDeclaringType(m).Equals(selectedType) || selectedType.IsSubclassOf(CSharpDeclaringType(m)));

            // C# and VB only consider base class methods when no method of a more derived class
            // applies, so a generic overload declared on a class derived from the selected overload's
            // class can hide it even when the arguments are cast to its parameter types.
            if (competingGenericOverloads.Any(m => CSharpDeclaringType(m).IsSubclassOf(selectedType)))
            {
                CallReceiverType = selectedType;
            }
            IsStatic = selectedMethod.IsStatic;
            OwnerType = ownerType;
            ValueType = OwnerType.SchemaContext.GetXamlType(selectedMethod.ReturnType);
            bool isFirstSelectableOverload = selectedOverload == FirstSelectableOverload(memberInfos);
            UniqueName = string.Format("M_{0}{1}", MethodName, isFirstSelectableOverload ? "" : selectedOverload.ToString());
            parameters = selectedMethod.GetParameters().Select(p => new Parameter(p)).ToList();
        }

        /// <summary>
        /// The type the call has to be made through so that it reaches the selected overload, or null
        /// when the receiver can be used as is.
        /// </summary>
        public Type CallReceiverType { get; }

        // Overload resolution treats an override as a member of the class that introduced the virtual
        // method, so that is the class that counts when comparing where overloads are declared.
        // Calls made through that class still reach the override.
        private static Type CSharpDeclaringType(MethodInfo method)
        {
            MethodInfo current = method;
            while (current.IsVirtual && !current.IsStatic && (current.Attributes & MethodAttributes.NewSlot) == 0)
            {
                MethodInfo baseMethod = FindOverriddenMethod(current);
                if (baseMethod == null)
                {
                    break;
                }
                current = baseMethod;
            }
            return current.DeclaringType;
        }

        private static MethodInfo FindOverriddenMethod(MethodInfo method)
        {
            const BindingFlags declaredMethods = BindingFlags.DeclaredOnly | BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic;
            for (Type baseType = method.DeclaringType?.BaseType; baseType != null; baseType = baseType.BaseType)
            {
                MethodInfo match = baseType.GetMethodsLmr(declaredMethods)
                    .FirstOrDefault(m => m.IsVirtual && m.Name == method.Name && HaveSameSignature(m, method));
                if (match != null)
                {
                    return match;
                }
            }
            return null;
        }

        // Method generic parameters are compared by position, since an override declares its own.
        private static bool HaveSameSignature(MethodInfo first, MethodInfo second)
        {
            if (first.IsGenericMethodDefinition != second.IsGenericMethodDefinition ||
                (first.IsGenericMethodDefinition && first.GetGenericArguments().Length != second.GetGenericArguments().Length))
            {
                return false;
            }
            ParameterInfo[] firstParameters = first.GetParameters();
            ParameterInfo[] secondParameters = second.GetParameters();
            return firstParameters.Length == secondParameters.Length &&
                firstParameters.Zip(secondParameters, (a, b) => IsSameType(a.ParameterType, b.ParameterType)).All(same => same);
        }

        private static bool IsSameType(Type first, Type second)
        {
            if (first.IsGenericParameter || second.IsGenericParameter)
            {
                return first.IsGenericParameter && second.IsGenericParameter &&
                    (first.DeclaringMethod != null) == (second.DeclaringMethod != null) &&
                    first.GenericParameterPosition == second.GenericParameterPosition;
            }
            if (first.HasElementType || second.HasElementType)
            {
                return first.HasElementType && second.HasElementType &&
                    first.IsArray == second.IsArray && first.IsByRef == second.IsByRef && first.IsPointer == second.IsPointer &&
                    (!first.IsArray || first.GetArrayRank() == second.GetArrayRank()) &&
                    IsSameType(first.GetElementType(), second.GetElementType());
            }
            if (first.IsGenericType || second.IsGenericType)
            {
                if (!first.IsGenericType || !second.IsGenericType ||
                    !first.GetGenericTypeDefinition().Equals(second.GetGenericTypeDefinition()))
                {
                    return false;
                }
                Type[] firstArguments = first.GetGenericArguments();
                Type[] secondArguments = second.GetGenericArguments();
                return firstArguments.Length == secondArguments.Length &&
                    firstArguments.Zip(secondArguments, IsSameType).All(same => same);
            }
            return first.Equals(second);
        }

        // Errs towards true: optional parameters and a trailing array, which could be a params
        // array, let a method take a different number of arguments than it declares.
        private static bool CanTakeArgumentCount(MethodInfo method, int argumentCount)
        {
            ParameterInfo[] methodParameters = method.GetParameters();
            if (methodParameters.Length == argumentCount)
            {
                return true;
            }

            bool endsWithArray = methodParameters.Length > 0 && methodParameters[methodParameters.Length - 1].ParameterType.IsArray;
            if (methodParameters.Length > argumentCount)
            {
                return methodParameters.Skip(argumentCount).All(p => p.IsOptional || (endsWithArray && p.Position == methodParameters.Length - 1));
            }
            return endsWithArray;
        }

        // The generated call passes no type arguments, so a generic overload only applies when every
        // type parameter appears in a parameter that receives one of the call's arguments. A type
        // parameter used only in the return type, or only in omitted optional parameters, can't be
        // inferred.
        private static bool CanInferTypeArguments(MethodInfo method, int argumentCount)
        {
            ParameterInfo[] methodParameters = method.GetParameters();
            bool endsWithArray = methodParameters.Length > 0 && methodParameters[methodParameters.Length - 1].ParameterType.IsArray;
            Type[] receivingTypes = methodParameters
                .Where(p => p.Position < argumentCount || (endsWithArray && p.Position == methodParameters.Length - 1))
                .Select(p => p.ParameterType)
                .ToArray();
            return method.GetGenericArguments().All(typeParameter =>
                receivingTypes.Any(type => UsesMethodTypeParameter(type, typeParameter.GenericParameterPosition)));
        }

        private static bool UsesMethodTypeParameter(Type type, int position)
        {
            if (type.IsGenericParameter)
            {
                return type.DeclaringMethod != null && type.GenericParameterPosition == position;
            }
            if (type.HasElementType)
            {
                return UsesMethodTypeParameter(type.GetElementType(), position);
            }
            return type.IsGenericType && type.GetGenericArguments().Any(argument => UsesMethodTypeParameter(argument, position));
        }

        public IReadOnlyList<Parameter> Parameters => parameters as IReadOnlyList<Parameter>;

        public MethodStep GetOverload(int parameterCount)
        {
            for (uint i = 0; i < methodInfos.Length; i++)
            {
                if (!IsSelectableOverload(methodInfos[i]))
                {
                    continue;
                }
                MethodInfo method = (MethodInfo)methodInfos[i];
                if (method.GetParameters().Length == parameterCount)
                {
                    return new MethodStep(methodInfos, i, OwnerType, Parent, ApiInformation);
                }
            }
            throw new ArgumentException();
        }
    }
}
