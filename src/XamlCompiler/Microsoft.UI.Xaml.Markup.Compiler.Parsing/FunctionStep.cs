// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Linq;

namespace Microsoft.UI.Xaml.Markup.Compiler
{
    public class FunctionStep : BindPathStep
    {
        private readonly string paramsHashCode;

        public List<FunctionParam> Parameters { get; }
        public MethodStep Method { get; }

        public FunctionStep(MethodStep method, ApiInformation apiInformation)
            : base(method.ValueType, method.Parent, apiInformation)
        {
            Method = method;
            Parameters = new List<FunctionParam>();
            paramsHashCode = "";
        }

        public FunctionStep(MethodStep method, IEnumerable<FunctionParam> parameters, ApiInformation apiInformation)
            : this(method, apiInformation)
        {
            Parameters.AddRange(parameters);
            paramsHashCode = ((uint)string.Concat(Parameters.Select(p => p.CodeName).ToArray()).GetHashCode()).ToString();

            foreach (var pathParam in Parameters.OfType<FunctionPathParam>())
            {
                pathParam.Path.AddDependent(this);
            }
        }

        public override string UniqueName => string.Format("{0}_{1}", Method.UniqueName, paramsHashCode);

        public bool RequiresSafeParameterRetrieval => true;

        /// <summary>
        /// Returns the step producing the receiver instance a method is called on whenever generated
        /// code must retrieve and null-check that receiver through a TryGet_* helper before invoking
        /// the method, or null when the receiver is already guaranteed non-null (for example, static
        /// methods or an instance whose own update path is the only path that schedules the function
        /// and does not pass through a weak reference).
        /// A receiver requires TryGet_* retrieval in two cases:
        ///   1. A path parameter sits outside Parent's path — for example, {x:Bind Item.Format(OtherProp)},
        ///      where an update to OtherProp can schedule Format while Item is null.
        ///   2. Parent is or descends from a weak named DataTemplate visual root — for example,
        ///      {x:Bind templateRoot.Format()}, where templateRoot is stored in a weak reference.
        /// </summary>
        public BindPathStep InstanceStep
        {
            get
            {
                if (Parent is StaticRootStep)
                {
                    return null;
                }

                // Compared by identity rather than by code name: a path starting at a named element
                // is rooted at the element root, which shares the empty code name of the data root
                // and would otherwise look like the same step.
                bool isScheduledOutsideInstancePath = Parameters
                    .OfType<FunctionPathParam>()
                    .Any(param => !param.Path.Parents.Contains(Parent));

                // A named DataTemplate visual root is stored as a weak reference, so code generation
                // must resolve and null-check it via TryGet_* instead of dereferencing it inline.
                bool hasWeakNamedRoot = (Parent is RootNamedElementStep namedParent && namedParent.IsWeakRef) ||
                    Parent.Parents.OfType<RootNamedElementStep>().Any(step => step.IsWeakRef);

                return (isScheduledOutsideInstancePath || hasWeakNamedRoot) ? Parent : null;
            }
        }

        /// <summary>
        /// ValueTypeIsConditional indicates if a step if of a conditional type. It is different than
        /// checking ApiInformation on the step itself, which is used to tell to not use that step unless the 
        /// ApiInformation check is satisfied. This checks against the step value type itself.
        /// ex: a conditional namespace root field step.
        /// </summary>
        public override bool ValueTypeIsConditional
        {
            get { return base.ValueTypeIsConditional || Parameters.OfType<FunctionPathParam>().Where(p => p.Path.ValueTypeIsConditional).Any(); }
        }

        public override bool IsValueRequired => Parameters.OfType<FunctionPathParam>().Where(p => p.Path.IsValueRequired).Any();
    }
}
