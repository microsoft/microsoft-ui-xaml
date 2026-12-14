// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Xaml;

namespace Microsoft.UI.Xaml.Markup.Compiler
{
    /// <summary>
    /// RootNamedElementStep represents a bind path step that is the first field or named element in the path.
    /// This can either refer to one of:
    ///     1. A field on the file root
    ///     2. A named element on the file root (note: this is equivalent to 1 as we
    ///        codegen a field for all named elements in the file root namescope)
    ///     3. A field on the template root
    ///     4. A named element within a template
    /// </summary>
    internal class RootNamedElementStep : BindPathStep
    {
        public string FieldName { get; private set; }

        // For a named element inside a DataTemplate or ControlTemplate, holds the generated bindings
        // field name (for example, "obj5") because the element does not exist as a field on the data root.
        // Null when the step refers to a field or named element on the Page, UserControl, or data root.
        public string UpdateCallParamOverride { get; private set; }

        // True when the bindings field named by UpdateCallParamOverride stores a WeakReference (C#)
        // or winrt::weak_ref (C++/WinRT) instead of a strong reference. This occurs for a named visual
        // root of a DataTemplate, where a strong reference back to the visual root would create a cycle.
        public bool IsWeakRef { get; set; }

        public RootNamedElementStep(string fieldName, XamlType fieldType, BindPathStep parent, ApiInformation apiInformation, string updateParamOverride)
            : this(fieldName, fieldType, parent, apiInformation)
        {
            UpdateCallParamOverride = updateParamOverride;
        }

        public RootNamedElementStep(string fieldName, XamlType fieldType, BindPathStep parent, ApiInformation apiInformation)
            : base(fieldType, parent, apiInformation)
        {
            FieldName = fieldName;
        }

        public override string UniqueName => FieldName;
    }
}
