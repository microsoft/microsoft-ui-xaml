// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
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
        /// Setting a target or calling a function can change the source, which starts a newer update from within the running one.
        /// If both update the same path, the rest of the older one has to be skipped. It would give old values to two-way targets,
        /// which do not write them back, and attach the change listeners to old objects. So the updates of a path that leads to a
        /// two-way target are numbered, unless there is nothing left to skip after the first thing they do.
        /// </summary>
        protected static bool NeedsUpdateNumber(BindPathStep step, BindUniverse bindUniverse)
        {
            // The data root of a page never changes. The one of a data template does, when the template gets another item.
            if (!step.IsIncludedInUpdate || (step is RootStep && !bindUniverse.NeedsIDataTemplateExtension))
            {
                return false;
            }

            // What an update does, in this order: visit child paths, visit (or here call) functions, and set the targets.
            // The value tells whether a newer update does the same.
            var actions = GetVisitedSteps(step.Children).Concat(GetVisitedSteps(step.Dependents)).Select(next => next.IsTrackingSource)
                .Concat(step.BindAssignments.OrderBy(ba => ba.ComputedPhase).ThenBy(ba => ba.IsTrackingSource ? 0 : 1).Select(ba => ba.IsTrackingSource));
            if (!(step is FunctionStep))
            {
                actions = actions.Skip(1);
            }
            return actions.Any(isTracking => isTracking) && LeadsToTwoWayTarget(step);
        }

        protected static IEnumerable<BindPathStep> GetVisitedSteps(IEnumerable<BindPathStep> steps)
        {
            return steps.Where(step => step.IsIncludedInUpdate).OrderBy(step => step.PhaseList, StringComparer.Ordinal);
        }

        /// <summary>
        /// Returns null if the next action of an update has to happen even if the update is outdated. This is the case for one-time
        /// targets: a newer update that was started by a change does not set them. The data root only has initial updates.
        /// </summary>
        protected static BindPathStep GetStepToCheck(BindPathStep numberedStep, bool isTracking)
        {
            return isTracking || numberedStep is RootStep ? numberedStep : null;
        }

        /// <summary>
        /// Returns whether an outdated initial update still has to visit this step, because one-time targets depend on it too.
        /// </summary>
        protected static bool GoesOnInitially(BindPathStep numberedStep, BindPathStep next)
        {
            return !(numberedStep is RootStep) && LeadsToOneTimeTarget(next);
        }

        /// <summary>
        /// Returns whether the source of a step can outlive the bindings, and has to lose its listeners then. The root of a page
        /// can't, because it owns the bindings.
        /// </summary>
        protected static bool CanOutliveBindings(BindPathStep step, BindUniverse bindUniverse)
        {
            return step.NeedsUpdateChildListeners && !(step is RootStep && bindUniverse.RootElement.IsBindingFileRoot);
        }

        private static bool LeadsToTwoWayTarget(BindPathStep step)
        {
            return step.BindAssignments.Any(ba => ((BindAssignment)ba).NeedsTwoWayReentrancyGuard) ||
                step.Children.Concat(step.Dependents).Any(LeadsToTwoWayTarget);
        }

        private static bool LeadsToOneTimeTarget(BindPathStep step)
        {
            return step.BindAssignments.Any(ba => !ba.IsTrackingSource) ||
                step.Children.Concat(step.Dependents).Any(LeadsToOneTimeTarget);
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
