// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Collections.Generic;
using System.Diagnostics;
using System.Linq;
using System.Xaml;

namespace Microsoft.UI.Xaml.Markup.Compiler
{
    // Represents one x:Bind binding scope: the file root (Page, UserControl, or ResourceDictionary),
    // a DataTemplate, or a ControlTemplate. Each BindUniverse generates its own *_objN_Bindings class
    // with a RootStep for the scope's data root (and optionally an ElementRootStep for named template
    // elements and StaticRootStep nodes for static class members).
    internal class BindUniverse : IBindUniverse
    {
        private IEnumerable<string> distinctConvertersUsed;
        private readonly string parentClassShortName;
        public IList<BindUniverse> Children = new List<BindUniverse>();
        public BindUniverse Parent = null;

        public Dictionary<string, BindPathStep> BindPathSteps = new Dictionary<string, BindPathStep>();
        public BindPathStep RootStep { get; private set; } = null;
        public IList<ConnectionIdElement> NamedElements { get; }

        // The connection element that defines this binding scope.
        // Used to name the generated bindings class and establish its root connector.
        internal ConnectionIdElement RootElement { get; private set; }
        // The namescope element used by generated x:Load lookups; normally RootElement.
        // ControlTemplates with bound x:Load use their connected visual root instead.
        internal ConnectionIdElement LoadRootElement { get; private set; }
        internal List<BindAssignment> BindAssignments = new List<BindAssignment>();
        internal List<BoundEventAssignment> BoundEventAssignments = new List<BoundEventAssignment>();
        internal List<ConnectionIdElement> BoundElements = new List<ConnectionIdElement>();
        internal List<ConnectionIdElement> OuterScopeBoundElements = new List<ConnectionIdElement>();
        internal IList<ConnectionIdElement> UnloadableBindingSourceElements = new List<ConnectionIdElement>();
        private IList<ConnectionIdElement> directParentsOfUnloadables = new List<ConnectionIdElement>();
        internal Dictionary<int, List<PhaseAssignment>> PhaseAssignments = new Dictionary<int, List<PhaseAssignment>>();

        public bool NeededForOuterScopeElement = false;

        internal bool IsFileRoot { get; private set; }
        internal XamlType DataRootType { get; private set; }
        private IEnumerable<FieldDefinition> rootFieldDefinitions;

        // The normal RootStep assumes the objects we've bound to are on the data context, and for two-way bindings
        // will try to do the source-object property set based off the data context.  However, named element binding sources
        // don't actually exist on the data context, so instead we will set their root step to a separate root, ElementRootStep.
        public BindPathStep ElementRootStep { get; private set; } = null;
        public BindPathStep MakeOrGetRootStepOutOfScope()
        {
            if (ElementRootStep == null)
            {
                ElementRootStep = new RootStep(DataRootType, true);
            }

            return ElementRootStep;
        }

        internal BindUniverse(ConnectionIdElement rootElement, XamlType dataRootType, bool isFileRoot, string classShortName)
        {
            RootElement = rootElement;
            LoadRootElement = rootElement;
            IsFileRoot = isFileRoot;
            DataRootType = dataRootType;
            parentClassShortName = classShortName;
            NamedElements = new List<ConnectionIdElement>();
        }

        private void ProcessRootNamedElementSteps(System.Version targetPlatformMinVersion, List<XamlCompileErrorBase> issues)
        {
            // We need to find those elements which may or may not have an x:Bind,
            // but which are sources for other bindings. We need to invoke their
            // Update_ function so their bindings will be re-evaluated on connect.
            foreach (var step in BindPathSteps.Values.OfType<RootNamedElementStep>())
            {
                BindUniverse currentUniverse = this;
                while (currentUniverse != null)
                {
                    if (currentUniverse != this)
                    {
                        currentUniverse.NeededForOuterScopeElement = true;
                    }

                    var outerScopeNamedElementList = currentUniverse.RootElement.ElementAndAllChildren.Where(e => e.ElementName == step.FieldName);
                    if (outerScopeNamedElementList.Any())
                    {
                        var element = outerScopeNamedElementList.First();
                        // A named DataTemplate visual root is stored as a weak reference in its
                        // bindings field (UpdateCallParamOverride, e.g., "obj5") to avoid a cycle.
                        // Require UpdateCallParamOverride so a named Page root (which is accessed
                        // through this.dataRoot.<Name> rather than a weak bindings field) stays strong.
                        step.IsWeakRef = element.IsWeakRef && !string.IsNullOrEmpty(step.UpdateCallParamOverride);

                        if (currentUniverse == this)
                        {
                            // Case where we've bound to a named element within our scope

                            // Associate all elements with their RootNamedElementStep
                            element.RootNamedElementStep = step;

                            // When binding to a named element within a template, we need to register the named element as something that's been bound to
                            if (!element.BindUniverse.IsFileRoot && !BoundElements.Contains(element))
                            {
                                BoundElements.Add(element);
                            }

                            if (element.CanBeInstantiatedLater)
                            {
                                UnloadableBindingSourceElements.Add(element);
                            }
                        }
                        else
                        {
                            // Case where we've bound to a named element outside of our scope
                            element.IsUsedByOtherScopes = true;

                            // Register the element in the descendant scope binding to it
                            if (!OuterScopeBoundElements.Contains(element))
                            {
                                // Add the outer scope's element to the current scope's list of bound elements
                                OuterScopeBoundElements.Add(element);
                            }

                            NeededForOuterScopeElement = true;

                            // Ensure the element is registered as a bound element in this scope.
                            if (!BoundElements.Contains(element))
                            {
                                BoundElements.Add(element);
                            }

                            // Ensure the element is also registered in the scope where it's defined as an element that's been bound to.
                            if (!currentUniverse.BoundElements.Contains(element))
                            {
                                currentUniverse.BoundElements.Add(element);
                            }
                        }

                        break;
                    }

                    currentUniverse = currentUniverse.Parent;
                }
            }
        }

        internal IEnumerable<XamlCompileErrorBase> Parse(XamlClassCodeInfo classCodeInfo, System.Version targetPlatformMinVersion)
        {
            var issues = new List<XamlCompileErrorBase>();

            if (IsFileRoot)
            {
                rootFieldDefinitions = classCodeInfo.FieldDeclarations;
            }
            RootStep = new RootStep(DataRootType);

            BindPathSteps[""] = RootStep;

            foreach (BindAssignment bindAssignment in BindAssignments)
            {
                var parseIssues = bindAssignment.ParsePath();
                issues.AddRange(parseIssues);
            }

            foreach (BoundEventAssignment boundEventAssignment in BoundEventAssignments)
            {
                var parseIssues = boundEventAssignment.ParsePath();
                issues.AddRange(parseIssues);
            }

            ProcessRootNamedElementSteps(targetPlatformMinVersion, issues);

            if (RootElement.Type.IsDerivedFromControlTemplate() && ElementsWithBoundLoadAssignments.Any())
            {
                // The ControlTemplate connector receives the templated parent, not the visual root.
                // Bound x:Load needs FindName in the template instance's namescope, so use and connect
                // the first harvested child (the visual root) without changing the existing connector.
                LoadRootElement = RootElement.Children.First();
                if (!BoundElements.Contains(LoadRootElement))
                {
                    BoundElements.Add(LoadRootElement);
                }
            }

            foreach (var potentialParent in RootElement.AllChildren)
            {
                // If potentialParent has an x:Bind on x:Load element as an immediate child, it may qualify.
                if (potentialParent.Children.Any(c => ElementsWithBoundLoadAssignments.Any(e => c == e)))
                {
                    // Now, potentialParent needs to have an x:Bind on x:Load parent or be one itself.
                    if (ElementsWithBoundLoadAssignments.Any(e => e.ElementAndAllChildren.Any(c => c == potentialParent)))
                    {
                        directParentsOfUnloadables.Add(potentialParent);
                    }
                }
            }
            return issues;
        }

        internal void AddPhase(PhaseAssignment phase)
        {
            List<PhaseAssignment> phaseList;
            if (!PhaseAssignments.TryGetValue(phase.Phase, out phaseList))
            {
                phaseList = new List<PhaseAssignment>();
                PhaseAssignments.Add(phase.Phase, phaseList);
            }
            phaseList.Add(phase);
        }

        internal int GetNextPhase(int currentPhase)
        {
            int nextPhase = -1;

            foreach (var key in PhaseAssignments.Keys)
            {
                if ((key > currentPhase) && (nextPhase == -1 || key < nextPhase))
                {
                    nextPhase = key;
                }
            }

            return nextPhase;
        }

        public BindPathStep EnsureUniquePathStep(BindPathStep step)
        {
            var stepCodeName = step.CodeName;

            if (BindPathSteps.ContainsKey(stepCodeName))
            {
                return BindPathSteps[stepCodeName];
            }
            else
            {
                BindPathSteps[stepCodeName] = step;
                step.Parent?.AddChild(step);
            }

            return step;
        }

        public string BindingsClassName
        {
            get
            {
                Debug.Assert(!string.IsNullOrEmpty(parentClassShortName), "BindingsClassName should never be called before Parse");
                return string.Format("{0}_obj{1}_Bindings", parentClassShortName, RootElement.ConnectionId);
            }
        }

        public string BindingsTrackingClassName
        {
            get
            {
                Debug.Assert(!string.IsNullOrEmpty(parentClassShortName), "BindingsTrackingClassName should never be called before Parse");
                return string.Format("{0}_obj{1}_BindingsTracking", parentClassShortName, RootElement.ConnectionId);
            }
        }

        public bool HasBindings => BindPathSteps.Values.Count > 0;

        public bool HasBindAssignments => BindAssignments.Count > 0;

        public bool HasBoundEventAssignments => BoundEventAssignments.Count > 0;

        public bool HasFunctionBindings => BindPathSteps.Where(s => s.Value is FunctionStep).Count() > 0;

        // True for a DataTemplate binding scope (excludes file roots such as Page/UserControl and ControlTemplates).
        internal bool NeedsIDataTemplateExtension => !IsFileRoot && !RootElement.Type.IsDerivedFromControlTemplate();

        // True when a DataTemplate contains at least one forward static x:Bind path that does not
        // depend on the data item, enabling UpdateStaticBindings when DataContext is null.
        //
        // In x:Bind, the "root" is the starting point of a binding path: either an object (such as
        // the bound item or a named template element) or a static class (a "static root", such as
        // model:DataModel in Text="{x:Bind model:DataModel.GetTitleStatic()}").
        //
        // An x:Bind can run in two directions:
        //   - Forward (source -> target): reads a property getter or calls a function to populate a
        //     control property (for example, Text="{x:Bind model:DataModel.GetTitleStatic()}").
        //   - Reverse (target -> source): writes UI edits back to the source in Mode=TwoWay. A
        //     property binding writes back to the same property setter, whereas a function binding
        //     cannot assign back to a function and instead uses BindBack (for example,
        //     Text="{x:Bind model:Helpers.GetText(), Mode=TwoWay, BindBack=model:Helpers.SetText}").
        //
        // Because BindBack callbacks and event handlers (such as Click="{x:Bind model:Helpers.OnClick}")
        // can also add a StaticRootStep to BindPathSteps without creating any forward update, checking
        // for a StaticRootStep alone is not enough. Instead, check forward BindAssignments explicitly
        // (PathStep.IsIncludedInUpdate) for a static root that does not depend on the data item:
        //   Qualifies:
        //     Text="{x:Bind model:DataModel.GetTitleStatic()}"
        //     IsOn="{x:Bind model:FakeSettings.Instance.BoolSetting, Mode=OneWay}"
        //   Does NOT qualify:
        //     Text="{x:Bind model:Formatter.Format(ItemName)}" — depends on the data item via ItemName.
        //     Text="{x:Bind ItemText, Mode=TwoWay, BindBack=model:Helpers.SetStatic}" — static root is
        //       only on the reverse BindBack side, not a forward update.
        //     Click="{x:Bind model:Helpers.OnClickStatic}" — event handler, not a forward binding.
        internal bool NeedsStaticBindingsUpdate => NeedsIDataTemplateExtension &&
            BindAssignments.Any(assignment =>
                assignment.PathStep != null &&
                assignment.PathStep.IsIncludedInUpdate &&
                BindAssignment.UsesStaticRoot(assignment.PathStep) &&
                !BindAssignment.UsesDataRoot(assignment.PathStep));

        // True when generated code must emit itemBindingsInitialized (_itemBindingsInitialized in
        // C++/WinRT) in addition to initialized, so item-dependent TwoWay bindings stay inactive
        // while only UpdateStaticBindings has run.
        internal bool NeedsItemBindingInitialization =>
            BindAssignments.Any(assignment => assignment.NeedsItemBindingInitialization);

        // True when generated code must emit a hasDataRoot (_hasDataRoot in C++/WinRT) flag to
        // distinguish an absent/null item from default(T) and from static-only initialization.
        // Required for bindings when any of these apply:
        //   1. An item-dependent TwoWay binding tracks item initialization or guards reverse writes.
        //   2. A deferred element (x:Load / x:DeferLoadStrategy="Lazy") caches item-dependent values.
        //   3. A function binding generates a TryGet_* helper on the data RootStep. Generated
        //      TryGet_* helpers safely fetch each receiver or argument before invoking a function,
        //      and must return false on the data RootStep when no item is present.
        // C++/WinRT uses this property directly because WinRT IDL structs cannot declare instance
        // methods or delegate fields, and member event bindings on reference-type roots already guard
        // on GetDataRoot() != nullptr after ClearDataRoot().
        internal bool NeedsHasDataRootForBindings => NeedsStaticBindingsUpdate &&
            !IsDataIndependentUntypedTemplate &&
            (NeedsItemBindingInitialization ||
                BindAssignments.Any(assignment => assignment.NeedsDataRootForDeferredReplay) ||
                TryGetValueSteps.OfType<RootStep>().Any(root => !root.IsElementRoot));

        // C# extends NeedsHasDataRootForBindings to also emit hasDataRoot for event bindings on
        // value-type (struct) or direct-delegate data roots, which lack a nullable parent check.
        internal bool NeedsHasDataRoot => NeedsHasDataRootForBindings ||
            (NeedsStaticBindingsUpdate && !IsDataIndependentUntypedTemplate &&
                BoundEventAssignments.Any(assignment => assignment.NeedsDataRootForInvocation));

        // True for a static-enabled DataTemplate without x:DataType where no binding path touches
        // the data item. Without x:DataType, XamlCompiler assigns DataTemplate as a synthetic
        // fallback DataRootType; omitting dataRoot and its cast allows arbitrary Content or inherited
        // DataContext values (such as a string or view model) without throwing InvalidCastException.
        // All three collections on RootStep must be empty to confirm the data item is completely unused:
        //   - BindAssignments: whole-item bindings such as Tag="{x:Bind}".
        //   - Dependents: function bindings that pass the whole data item itself as an argument.
        //   - Children: any property, method, cast, event, or BindBack path rooted at the data item
        //     (for example, {x:Bind Name}, {x:Bind model:Formatter.Format(Name)}, Click="{x:Bind OnClick}",
        //     or BindBack=Receiver.SetText).
        internal bool IsDataIndependentUntypedTemplate => NeedsStaticBindingsUpdate &&
            RootElement.IsUntypedDataTemplateRoot &&
            !RootStep.BindAssignments.Any() && !RootStep.Dependents.Any() &&
            !RootStep.Children.Any();

        internal bool NeedsIDataTemplateComponent => !IsFileRoot;

        internal IEnumerable<string> DistinctConvertersUsed
        {
            get
            {
                if (distinctConvertersUsed == null)
                {
                    distinctConvertersUsed = BindAssignments.Where(bindAssignment => bindAssignment.BindStatus.HasFlag(BindStatus.HasConverter)).Select(bindAssignment => bindAssignment.Converter).Distinct();
                }
                return distinctConvertersUsed;
            }
        }

        // Returns the receiver step that a generated Invoke_* method must retrieve via TryGet_*
        // before calling functionStep, or null when inline access is safe.
        // Generated bindings do not invoke x:Bind functions immediately during property traversal;
        // instead, they queue delegates in PendingFunctionBindings and run them together in
        // CompleteUpdate. In a static-enabled DataTemplate where SetDataRoot(null) clears dataRoot,
        // an earlier queued function can reentrantly set DataContext = null before a later queued
        // item method runs (including a zero-argument call such as {x:Bind GetTipOfTheDay()}).
        // Returning functionStep.Parent forces Invoke_* to check hasDataRoot via TryGet_* rather
        // than invoking on a cleared reference or default(T) value type.
        internal BindPathStep GetFunctionInstanceStep(FunctionStep functionStep)
        {
            if (functionStep.InstanceStep != null)
            {
                return functionStep.InstanceStep;
            }
            if (NeedsStaticBindingsUpdate && BindAssignment.UsesDataRoot(functionStep.Parent))
            {
                return functionStep.Parent;
            }
            return null;
        }

        public IEnumerable<BindPathStep> TryGetValueSteps
        {
            get
            {
                Dictionary<string, BindPathStep> steps = new Dictionary<string, BindPathStep>();
                foreach (FunctionStep functionStep in BindPathSteps.Values.OfType<FunctionStep>().Where(s => s.RequiresSafeParameterRetrieval))
                {
                    foreach (var param in functionStep.Parameters.OfType<FunctionPathParam>().Where(p => p.HasTryGetValue))
                    {
                        AddTryGetValueStep(steps, param.Path);
                    }

                    BindPathStep instanceStep = GetFunctionInstanceStep(functionStep);
                    if (instanceStep != null)
                    {
                        AddTryGetValueStep(steps, instanceStep);
                    }
                }
                return steps.Values;
            }
        }

        private void AddTryGetValueStep(Dictionary<string, BindPathStep> steps, BindPathStep step)
        {
            if (step.IsIncludedInUpdate)
            {
                steps[step.TryGetValueCodeName] = step;
                if (step.IsRetrievedThroughParent)
                {
                    AddTryGetValueStep(steps, step.Parent);
                }
            }
        }

        internal IEnumerable<ConnectionIdElement> ElementsWithDisconnectCase => ElementsWithConnectCase.Where(ele => ele.CanBeInstantiatedLater);

        internal IEnumerable<ConnectionIdElement> ElementsWithBoundLoadAssignments => BoundElements.Where(ele => ele.BindAssignments.OfType<BoundLoadAssignment>().Any());

        public IEnumerable<ConnectionIdElement> ElementsWithConnectCase => BoundElements.Union(OuterScopeBoundElements).Union(UnloadableBindingSourceElements).Union(directParentsOfUnloadables).Distinct().OrderBy(e => e.ConnectionId);

        public IEnumerable<ConnectionIdElement> ElementsWithConnectCaseInLocalScope => ElementsWithConnectCase.Where(ele => ele.BindUniverse == this);

        internal bool NeedsCompleteUpdate => HasFunctionBindings || ElementsWithBoundLoadAssignments.Any() || UnloadableBindingSourceElements.Any();

        public bool NeedsCppBindingTrackingClass => BindPathSteps.Values.Where(s => s.ValueType.ImplementsIObservableVector() || s.ValueType.ImplementsIObservableMap()).Any();

        public bool NeedsBindingsTracking
        {
            get
            {
                return RootStep.IsTrackingSource || BindPathSteps.Values.OfType<StaticRootStep>().Any() || (ElementRootStep != null && ElementRootStep.IsTrackingSource);
            }
        }

        public IEnumerable<BindPathStep> INDEIPathSteps => BindPathSteps.Values.Where(step => step.IsIncludedInUpdate && step.IsTrackingSource && step.ImplementsINDEI);

        public XamlType GetNamedElementType(string name, out string objectCodeName)
        {
            BindUniverse currentUniverse = this;
            while (currentUniverse != null)
            {
                var element = currentUniverse.NamedElements?.Where(e => e.ElementName == name).FirstOrDefault();
                if (element != null)
                {
                    objectCodeName = element.ObjectCodeName;
                    return element.Type;
                }

                currentUniverse = currentUniverse.Parent;
            }
            objectCodeName = null;
            return null;
        }

        public XamlType GetNamedFieldType(string name)
        {
            var fieldDefinition = rootFieldDefinitions?.Where(f => f.FieldName == name).FirstOrDefault();
            if (fieldDefinition != null)
            {
                return fieldDefinition.FieldXamlType;
            }
            return null;
        }
    }
}
