// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Linq;
using System.Xaml;

namespace Microsoft.UI.Xaml.Markup.Compiler
{
    using CodeGen;
    using Properties;
    using Utilities;
    using XamlDom;

    internal class BindAssignmentBase : ILineNumberAndErrorInfo, IXamlTypeResolver
    {
        protected XamlDomObject bindItem;
        protected XamlDomMember bindMember;

        public ApiInformation ApiInformation { get; }
        public BindUniverse BindUniverse { get; }
        public ConnectionIdElement ConnectionIdElement { get; }
        public BindPathStep PathStep { get; protected set; }
        public LineNumberInfo LineNumberInfo { get; }

        public BindAssignmentBase(XamlDomMember domMember, BindUniverse bindUniverse, ConnectionIdElement connectionIdElement)
        {
            bindMember = domMember;

            ApiInformation = domMember.ApiInformation ?? domMember.Parent.ApiInformation;
            LineNumberInfo = new LineNumberInfo(domMember);
            bindItem = domMember.Item as XamlDomObject;
            BindUniverse = bindUniverse;
            ConnectionIdElement = connectionIdElement;

            // We now need to always keep the root of a template around, so we can:
            // - unhook DataContextChanged
            // - call FindName on it for x:Load
            if (!bindUniverse.IsFileRoot &&
                !bindUniverse.BoundElements.Contains(bindUniverse.RootElement))
            {
                bindUniverse.BoundElements.Add(bindUniverse.RootElement);
            }
            if (!bindUniverse.BoundElements.Contains(connectionIdElement))
            {
                bindUniverse.BoundElements.Add(connectionIdElement);
            }
        }

        public XamlCompileError GetAttributeProcessingError()
        {
            return new XamlRewriterErrorCompiledBindingLongForm(
                LineNumberInfo.StartLineNumber,
                LineNumberInfo.StartLinePosition);
        }

        public virtual LanguageSpecificString ObjectDeferredAssignmentCodeName => new LanguageSpecificString(() =>
            string.Format("{0}{1}DeferredValue{2}", ConnectionIdElement.ObjectCodeName, DeferredAssignmentMemberPart, DeferredAssignmentSuffix));

        // Tracks whether the bindings assigned the property, so that the deferred value field is only applied when the
        // element is realized (and only copied back when it is unloaded) if it holds a real value, as opposed to the
        // default of the member type, which can be invalid, or an inherited value. The name doesn't start with the
        // object code name so that it can't collide with the field of an event handler (the object code name followed
        // by the event name).
        public virtual LanguageSpecificString ObjectDeferredAssignmentIsSetCodeName => new LanguageSpecificString(() =>
            string.Format("hasDeferredValue_{0}_{1}{2}", ConnectionIdElement.ObjectCodeName, DeferredAssignmentMemberPart, DeferredAssignmentSuffix));

        // Bindings on one element can share a property name: an attached property and an instance property,
        // two attached owners with the same short type name, or one property under several conditional XAML
        // namespaces. Those get the binding's position on the element as well; other bindings keep the plain name.
        private bool IsAttachableSharingName =>
            IsAttachable && ConnectionIdElement.BindAssignments.Any(other => !ReferenceEquals(other, this) && other.MemberName == MemberName);

        private bool SharesDeferredAssignmentName =>
            IsAttachableSharingName ||
            ConnectionIdElement.BindAssignments.Any(other => !ReferenceEquals(other, this) && other.MemberName == MemberName && !other.IsAttachable);

        private string DeferredAssignmentMemberPart =>
            IsAttachableSharingName ? MemberDeclaringType.UnderlyingType.Name + MemberName : MemberName;

        private string DeferredAssignmentSuffix =>
            SharesDeferredAssignmentName ? "_" + ConnectionIdElement.BindAssignments.IndexOf(this as BindAssignment) : string.Empty;

        public string MemberName => bindMember.Member.Name;

        public virtual string MemberFullName => string.Format("{0}.{1}", MemberDeclaringType.UnderlyingType.FullName, MemberName);

        public virtual XamlType MemberType => bindMember.Member.Type;

        public virtual XamlType MemberDeclaringType => bindMember.Member.DeclaringType;

        public virtual bool IsAttachable => bindMember.Member.IsAttachable;

        public virtual bool IsInputPropertyAssignment
        {
            get
            {
                var contextProperty = bindMember.Parent.Type.TryGetInputPropertyName();
                return contextProperty == MemberName;
            }
        }

        public virtual bool HasSetValueHelper => true;

        public virtual bool HasDeferredValueProxy => true;

        // Visual state content can be created (or recreated on control re-entry) after the bindings' updates,
        // with no disconnect that saves the target value, so the bindings keep the value and whether one was
        // produced (a null path leaves it unset), and TwoWay target edits refresh it.
        public bool HasVisualStateKeptValue =>
            HasDeferredValueProxy && ConnectionIdElement.CanBeInstantiatedLater && !ConnectionIdElement.IsLoadDeferred;

        public virtual int LineNumber => bindMember.StartLineNumber;

        public virtual int ColumnNumber => bindMember.StartLinePosition;

        public BindPathStep ParseBindPath(IList<string> warnings)
        {
            var path = GetBindingPath(bindItem);
            return ParseBindPath(path, warnings);
        }

        public BindPathStep ParseBindPath(string path, IList<string> warnings)
        {
            // Text="{x:Bind}" - short circuit empty paths
            if (path.Length == 0)
            {
                return BindUniverse.RootStep;
            }
            // for x:Bind, the contract is to use a conditional on the 
            // member assegnment - directly - if any of the types inside
            // the x:Bind expression are conditional.
            var memberApiInformation = bindItem.Parent.ApiInformation;
            try
            {
                return BindPathStep.Parse(path, memberApiInformation, BindUniverse, this, warnings);
            }
            catch (ParseException e)
            {
                throw new CompiledBindingParseException(
                    path,
                    e.Message,
                    ColumnNumber);
            }
        }

        protected static string GetBindingPath(XamlDomObject bindItem)
        {
            string implicitPath = GetImplicitPath(bindItem);
            string explicitPath = DomHelper.GetStringValueOfProperty(bindItem.GetMemberNode(KnownStrings.Path));

            // it's not valid for the path to be set twice via implicit and
            // explicit assignment like "{x:Bind Username, Path=MyViewModel}"
            if (!string.IsNullOrEmpty(implicitPath) && !string.IsNullOrEmpty(explicitPath))
            {
                throw new CompiledBindingParseException(
                    explicitPath,
                    ResourceUtilities.FormatString(XamlCompilerResources.BindPathParser_PathSetTwice),
                    bindItem.StartLinePosition);
            }

            return !string.IsNullOrEmpty(explicitPath) ? explicitPath
                 : !string.IsNullOrEmpty(implicitPath) ? implicitPath
                 : string.Empty;
        }

        private static string GetImplicitPath(XamlDomObject bindItem)
        {
            // example: {x:Bind MyViewModel.Username}
            XamlDomMember pparams = bindItem.GetMemberNode(XamlLanguage.PositionalParameters);
            if (pparams != null)
            {
                if (pparams.Items.Count == 0)
                {
                    return string.Empty;
                }
                else if (pparams.Items.Count == 1)
                {
                    XamlDomValue keyValue = pparams.Items[0] as XamlDomValue;
                    if (keyValue != null)
                    {
                        return keyValue.Value as string;
                    }
                }
                else if (pparams.Items.Count > 1)
                {
                    throw new CompiledBindingParseException(
                        string.Empty,
                        ResourceUtilities.FormatString(XamlCompilerResources.BindAssignment_InvalidPropertyPathSyntax),
                        bindItem.StartLinePosition);
                }
            }
            return null;
        }

        public XamlType ResolveXmlName(string name)
        {
            return bindItem.ResolveXmlName(name);
        }

        public XamlType ResolveType(Type type)
        {
            return bindItem.SchemaContext.GetXamlType(type);
        }

        public bool CanAssignDirectlyTo(XamlType source, XamlType destination)
        {
            return source.CanAssignDirectlyTo(destination);
        }
        public bool CanInlineConvert(XamlType source, XamlType destination)
        {
            return source.CanInlineConvert(destination);
        }
    }
}
