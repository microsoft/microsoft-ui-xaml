// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Collections.Generic;
using System.Linq;
using System.Reflection;
using System.Text;

namespace Microsoft.UI.Xaml.Markup.Compiler.CodeGen
{
    internal abstract class CodeGenerator<T> : T4Base<T>
    {
        protected virtual string GetPhaseCondition(BindPathStep bindStep)
        {
            StringBuilder condition = new StringBuilder();
            condition.Append("(phase & (NOT_PHASED");
            if (bindStep.IsTrackingSource)
            {
                condition.Append(" | DATA_CHANGED");
            }
            foreach (int phase in bindStep.DistinctPhases)
            {
                condition.AppendFormat(" | (1 << {0})", phase);
            }

            condition.Append(")) != 0");
            return condition.ToString();
        }

        public virtual string GetDirectPhaseCondition(int phase, bool isTracking)
        {
            StringBuilder condition = new StringBuilder();
            condition.AppendFormat("(phase & ((1 << {0}) | NOT_PHASED ", phase);
            if (isTracking)
            {
                condition.Append("| DATA_CHANGED");
            }
            condition.Append(")) != 0");
            return condition.ToString();
        }

        /// <summary>
        /// Returns the assignments of this step that can be outdated by the time an update reaches them. Setting a target can change
        /// the source, which updates all targets with the newer value from within the call. The rest of the outer update must be
        /// skipped then, because a guarded two-way target does not write an outdated value back and would keep showing it.
        /// </summary>
        protected static IList<IBindAssignment> GetAssignmentsThatCanBeOutdated(BindPathStep bindStep)
        {
            var assignments = bindStep.DistinctPhases
                .SelectMany(phase => bindStep.BindAssignments.Where(ba => ba.ComputedPhase == phase && ba.IsTrackingSource))
                .ToList();
            if (!assignments.Any(ba => ((BindAssignment)ba).NeedsTwoWayReentrancyGuard))
            {
                return new List<IBindAssignment>();
            }

            // Child paths and functions that use this path come first. Without them, nothing is set before the first assignment.
            bool isFirstUpdate = !bindStep.Children.Concat(bindStep.Dependents).Any(step => step.IsIncludedInUpdate);
            return isFirstUpdate ? assignments.Skip(1).ToList() : assignments;
        }
    }

    internal abstract class ManagedCodeGenerator<T> : CodeGenerator<T>
    {
        private static string xamlCompilerVersion;

        public static string XamlCompilerVersion
        {
           get
           {
                if (string.IsNullOrEmpty(xamlCompilerVersion))
                {
                    var version = Assembly.GetExecutingAssembly().GetName().Version;
                    xamlCompilerVersion = version.ToString();
                }
                return xamlCompilerVersion;
            }
        }

        public string WeakReferenceTypeName
        {
            get
            {
                return "System.WeakReference";
            }
        }
    }
}
