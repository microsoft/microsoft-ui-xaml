// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <memory>
#include <vector>

class CDependencyObject;
class CDependencyProperty;

// Data template x:Bind bindings whose values the framework sets on the template's own elements, so the elements are
// never handed to managed code. The generated code implements IDataTemplateBindingValues: it turns a data item into
// values, and the framework applies them (see FxCallbacks::XamlBindingHelper_*TemplateBindingValues).

// One per data template: what IDataTemplateBindingValuesProvider returned for the template's root connection ID.
struct TemplateBindingValuesSource
{
    bool resolved = false;
    wrl::ComPtr<xaml_markup::IDataTemplateBindingValues> values; // Null: the template uses the regular x:Bind connector.
    std::vector<int32_t> connectionIds;
    std::vector<const CDependencyProperty*> properties;
};

// One per template expansion: the bound elements the parser found, by connection ID.
struct TemplateBindingValuesLoad
{
    std::shared_ptr<TemplateBindingValuesSource> source;
    std::vector<std::pair<int32_t, CDependencyObject*>> elements; // No refs: the template root owns them while it loads.
};

// Stored on the template root: the bound elements, in the order of the source's values.
struct TemplateBindingValues
{
    std::shared_ptr<TemplateBindingValuesSource> source;
    std::vector<xref::weakref_ptr<CDependencyObject>> targets;
};
