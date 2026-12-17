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
        private readonly uint selectedOverload;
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
            this.selectedOverload = selectedOverload;
            MethodName = selectedMethod.Name;
            IsOverloaded = memberInfos.Count(IsSelectableOverload) > 1;

            // Only generic overloads that apply whatever the arguments are compete with the selected one.
            // Main then called the generic overload, so pinning the call to the selected one is the fix.
            // Any other generic overload is left alone, as casting the arguments because of it would
            // change how C# converts them, for example to a user defined explicit operator. When other
            // non generic overloads can take the same arguments, main's call went to the best of them
            // whenever one matched the arguments exactly, so the call is left as on main too.
            int argumentCount = selectedMethod.GetParameters().Length;
            bool isOnlyNonGenericCandidate = memberInfos.OfType<MethodInfo>()
                .Count(m => IsSelectableOverload(m) && CanTakeArgumentCount(m, argumentCount)) == 1;
            MethodInfo[] competingGenericOverloads = isOnlyNonGenericCandidate
                ? memberInfos.OfType<MethodInfo>().Where(m => m.IsGenericMethodDefinition && m.IsPublic && AppliesToAnyArguments(m, selectedMethod)).ToArray()
                : new MethodInfo[0];
            Type selectedType = CSharpDeclaringType(selectedMethod);

            // The generated bindings class may not be able to reach a non public selected overload, and
            // then the call can't be pinned to it: casting the arguments would only change the type
            // arguments of the generic overload C# calls instead. The call is left as on main.
            if (!selectedMethod.IsPublic)
            {
                competingGenericOverloads = new MethodInfo[0];
            }
            CastsArgumentsInCSharp = competingGenericOverloads.Any(m => IsSameType(CSharpDeclaringType(m), selectedType));
            CastsArgumentsInVisualBasic = competingGenericOverloads.Any(m =>
                IsSameType(CSharpDeclaringType(m), selectedType) || selectedType.IsSubclassOf(CSharpDeclaringType(m)));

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
            ArgumentTypes = parameters.Select(p => p.ParameterType).ToList();
        }

        /// <summary>
        /// The types of the arguments the generated call passes when the method is called without
        /// function arguments, as an event handler or a BindBack method. By default these are the
        /// parameter types, as event arguments are validated to be of those types or derived from them.
        /// </summary>
        public IReadOnlyList<Type> ArgumentTypes { get; private set; }

        /// <summary>
        /// Whether the generated call may be redirected from a generic overload to the selected one,
        /// by casting the receiver or the arguments.
        /// </summary>
        public bool MayPinCall => CastsArgumentsInCSharp || CastsArgumentsInVisualBasic || CallReceiverType != null;

        /// <summary>
        /// A copy of this step whose generated call passes arguments of the given types. Steps are
        /// shared between bindings, so the copy is not added to the bind universe.
        /// </summary>
        public MethodStep WithArgumentTypes(IEnumerable<Type> argumentTypes)
        {
            return new MethodStep(methodInfos, selectedOverload, OwnerType, Parent, ApiInformation)
            {
                ArgumentTypes = argumentTypes.ToList()
            };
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
                // A generic base class may list its methods with its own type parameters in them.
                Type[] baseTypeArguments = baseType.IsGenericType ? baseType.GetGenericArguments() : Type.EmptyTypes;
                MethodInfo match = baseType.GetMethodsLmr(declaredMethods)
                    .FirstOrDefault(m => m.IsVirtual && m.Name == method.Name && HaveSameSignature(m, method, baseTypeArguments));
                if (match != null)
                {
                    return match;
                }
            }
            return null;
        }

        // Method generic parameters are compared by position, since an override declares its own.
        private static bool HaveSameSignature(MethodInfo baseMethod, MethodInfo method, Type[] baseTypeArguments)
        {
            if (baseMethod.IsGenericMethodDefinition != method.IsGenericMethodDefinition ||
                (baseMethod.IsGenericMethodDefinition && baseMethod.GetGenericArguments().Length != method.GetGenericArguments().Length))
            {
                return false;
            }
            ParameterInfo[] baseParameters = baseMethod.GetParameters();
            ParameterInfo[] parameters = method.GetParameters();
            return baseParameters.Length == parameters.Length &&
                baseParameters.Zip(parameters, (a, b) => IsSameType(a.ParameterType, b.ParameterType, baseTypeArguments)).All(same => same);
        }

        private static bool IsSameType(Type first, Type second)
        {
            return IsSameType(first, second, Type.EmptyTypes);
        }

        // Class type parameters in the first type are replaced by firstTypeArguments when given.
        private static bool IsSameType(Type first, Type second, Type[] firstTypeArguments)
        {
            if (first.IsGenericParameter && first.DeclaringMethod == null && first.GenericParameterPosition < firstTypeArguments.Length)
            {
                return IsSameType(firstTypeArguments[first.GenericParameterPosition], second);
            }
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
                    IsSameType(first.GetElementType(), second.GetElementType(), firstTypeArguments);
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
                    firstArguments.Zip(secondArguments, (a, b) => IsSameType(a, b, firstTypeArguments)).All(same => same);
            }
            return first.Equals(second);
        }

        // True when C# and VB can call the generic method with argumentCount arguments of any type:
        // the arguments are passed by value to parameters in order (omitted ones being optional),
        // and every type parameter is unconstrained and is the type of exactly one of those
        // parameters, or the element type of a params array taking a single argument. Each type
        // argument is then inferred as its argument's type. Anything else, such as a type parameter
        // only used in the return type or inside another generic type, may not apply, so it doesn't
        // count.
        private static bool AppliesToAnyArguments(MethodInfo method, MethodInfo selectedMethod)
        {
            ParameterInfo[] selectedParameters = selectedMethod.GetParameters();
            int argumentCount = selectedParameters.Length;
            ParameterInfo[] methodParameters = method.GetParameters();
            if (methodParameters.Length < argumentCount || methodParameters.Skip(argumentCount).Any(p => !p.IsOptional))
            {
                return false;
            }
            ParameterInfo[] receiving = methodParameters.Take(argumentCount).ToArray();
            if (receiving.Any(p => p.ParameterType.IsByRef))
            {
                return false;
            }
            foreach (Type typeParameter in method.GetGenericArguments())
            {
                if ((typeParameter.GenericParameterAttributes & GenericParameterAttributes.SpecialConstraintMask) != 0 ||
                    typeParameter.GetGenericParameterConstraints().Length > 0)
                {
                    return false;
                }
                ParameterInfo[] uses = receiving.Where(p => UsesMethodTypeParameter(p.ParameterType, typeParameter.GenericParameterPosition)).ToArray();
                if (uses.Length != 1 || !IsDirectUse(uses[0], methodParameters.Length, typeParameter.GenericParameterPosition))
                {
                    return false;
                }
            }

            // Every other parameter has to be object in both overloads. Where only the generic
            // overload takes object, the selected overload's parameter is the better conversion, so
            // main may have called the selected overload through a conversion a cast would change.
            return receiving.All(p => IsTypeParameterUse(p, methodParameters.Length) ||
                (p.ParameterType.FullName == "System.Object" && selectedParameters[p.Position].ParameterType.FullName == "System.Object"));
        }

        private static bool IsTypeParameterUse(ParameterInfo parameter, int parameterCount)
        {
            Type type = parameter.ParameterType;
            return (type.IsGenericParameter && type.DeclaringMethod != null) ||
                (type.IsArray && type.GetElementType().IsGenericParameter && type.GetElementType().DeclaringMethod != null &&
                 IsDirectUse(parameter, parameterCount, type.GetElementType().GenericParameterPosition));
        }

        // Whether C# can call the method with argumentCount arguments: optional parameters can be
        // omitted and a params array can take any number of arguments.
        private static bool CanTakeArgumentCount(MethodInfo method, int argumentCount)
        {
            ParameterInfo[] methodParameters = method.GetParameters();
            if (methodParameters.Length >= argumentCount && methodParameters.Skip(argumentCount).All(p => p.IsOptional))
            {
                return true;
            }
            ParameterInfo last = methodParameters.LastOrDefault();
            return last != null && methodParameters.Length - 1 <= argumentCount &&
                last.GetCustomAttributesData().Any(a => a.Constructor.DeclaringType.FullName == "System.ParamArrayAttribute");
        }

        private static bool IsDirectUse(ParameterInfo parameter, int parameterCount, int position)
        {
            Type type = parameter.ParameterType;
            if (type.IsGenericParameter)
            {
                return true;
            }
            return parameter.Position == parameterCount - 1 && type.IsArray && type.GetElementType().IsGenericParameter &&
                type.GetElementType().GenericParameterPosition == position &&
                parameter.GetCustomAttributesData().Any(a => a.Constructor.DeclaringType.FullName == "System.ParamArrayAttribute");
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
