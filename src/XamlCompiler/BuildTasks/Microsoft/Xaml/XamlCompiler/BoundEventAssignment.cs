// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml.Markup.Compiler.Lmr;

namespace Microsoft.UI.Xaml.Markup.Compiler
{
    using System.Reflection;
    using System.Collections.Generic;
    using CodeGen;
    using Properties;    
    using Utilities;
    using XamlDom;

    internal class BoundEventAssignment : BindAssignmentBase
    {
        private IEnumerable<Parameter> parameters;

        public IEnumerable<Parameter> Parameters
        {
            get
            {
                if (parameters == null)
                {
                    parameters = MemberType.UnderlyingType.GetInvokeParameters();
                }
                return parameters;
            }
        }

        public string EventHandlerCodeName { get { return ConnectionIdElement.ObjectCodeName + MemberName; } }

        // True in a C# static-enabled DataTemplate when the generated event handler must check
        // this.hasDataRoot before invoking an item-dependent target.
        // XamlCompiler models an event path as a chain of steps (PathStep and its Parents list) and
        // emits a null check for each nullable parent before invoking the handler:
        //   - Reference-type member event (Click="{x:Bind OnClick}"): Parents contains the RootStep
        //     (this.dataRoot), so generated code already emits `if (this.dataRoot != null)`.
        //   - Value-type (struct) root (!IsNullable): clearing dataRoot sets it to default(T), which
        //     is not nullable, so no parent null check is emitted.
        //   - Direct delegate root (Click="{x:Bind}" on a RoutedEventHandler DataContext): PathStep
        //     is the RootStep itself, so Parents is empty and no parent null check is emitted.
        // The latter two cases require this.hasDataRoot so clicks while DataContext is null are ignored.
        internal bool NeedsDataRootForInvocation =>
            BindUniverse.NeedsStaticBindingsUpdate &&
            (!BindUniverse.DataRootType.IsNullable || PathStep is RootStep) &&
            BindAssignment.UsesDataRoot(PathStep);

        public BoundEventAssignment(XamlDomMember bindMember, BindUniverse bindUniverse, ConnectionIdElement connectionIdElement)
            : base(bindMember, bindUniverse, connectionIdElement)
        {
        }

        public IEnumerable<XamlCompileErrorBase> ParsePath()
        {
            var issues = new List<XamlCompileErrorBase>();
            try
            {
                var warnings = new List<string>();
                this.PathStep = ParseBindPath(warnings);
                foreach (var warning in warnings)
                {
                    issues.Add(new XamlXBindParseWarning(bindItem, warning));
                }
            }
            catch (CompiledBindingParseException ex)
            {
                issues.Add(new XamlXBindParseError(this.bindItem, ex));
                return issues;
            }

            if (!ValidateEvent(issues, this.PathStep))
            {
                return issues;
            }

            // Success code path
            return issues;
        }

        private bool ValidateEvent(IList<XamlCompileErrorBase> issues, BindPathStep leafStep)
        {
            if (leafStep.Parent != null)
            {
                foreach (BindPathStep step in leafStep.Parent.ParentsAndSelf)
                {
                    if (step is MethodStep)
                    {
                        issues.Add(new BindAssignmentValidationError(this.bindItem, ResourceUtilities.FormatString(
                            XamlCompilerResources.BoundEventAssignment_NonLeafMethod, ((MethodStep)step).MethodName)));
                        return false;
                    }
                }
            }
            if (leafStep is PropertyStep || leafStep is RootNamedElementStep)
            {
                if (leafStep.ValueType.IsDelegate())
                {
                    if (leafStep.ValueType.Name == this.MemberType.Name) return true;
                }
                issues.Add(new BindAssignmentValidationError(this.bindItem, ResourceUtilities.FormatString(
                    XamlCompilerResources.BoundEventAssignment_NonDelegateProperty, this.MemberName, this.MemberType.Name)));
                return false;
            }
            else if (leafStep is MethodStep)
            {
                MethodStep methodStep = leafStep as MethodStep;
                if (methodStep.IsOverloaded)
                {
                    issues.Add(new BindAssignmentValidationError(this.bindItem, ResourceUtilities.FormatString(
                        XamlCompilerResources.BoundEventAssignment_NoOverloads)));
                    return false;
                }
                MethodInfo invokeMethod = this.MemberType.UnderlyingType.GetMethodLmr("Invoke");
                var invokeArgs = invokeMethod.GetParameters();

                if (methodStep.Parameters.Count != 0 && methodStep.Parameters.Count != invokeArgs.Length)
                {
                    issues.Add(new BindAssignmentValidationError(this.bindItem, ResourceUtilities.FormatString(
                        XamlCompilerResources.BoundEventAssignment_InvalidSignature, this.MemberName)));
                    return false;
                }
                for (int i = 0; i < methodStep.Parameters.Count; i++)
                {
                    if (invokeArgs[i].ParameterType != methodStep.Parameters[i].ParameterType && !invokeArgs[i].ParameterType.IsSubclassOf(methodStep.Parameters[i].ParameterType))
                    {
                        issues.Add(new BindAssignmentValidationError(this.bindItem, ResourceUtilities.FormatString(
                            XamlCompilerResources.BoundEventAssignment_SignatureMismatch, 
                            this.MemberName, i, methodStep.Parameters[i].ParameterType.Name, invokeArgs[i].ParameterType.Name)));
                        return false;
                    }
                }
            }
            return true;
        }
    }
}
