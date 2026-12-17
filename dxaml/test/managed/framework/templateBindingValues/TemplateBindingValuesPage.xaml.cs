// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using System;
using System.Collections.Generic;

namespace CustomTypes
{
    // Stands in for a compiled page: it records the connection IDs the parser passes to it, and provides x:Bind
    // template values the way the XAML compiler's generated code does.
    public sealed partial class TemplateBindingValuesPage : Page, IComponentConnector, IDataTemplateBindingValuesProvider
    {
        public List<int> ConnectedIds { get; } = new List<int>();
        public List<int> BindingConnectorIds { get; } = new List<int>();
        public List<int> ValuesRequestIds { get; } = new List<int>();
        public Func<int, IDataTemplateBindingValues> ValuesProvider { get; set; }

        public void Connect(int connectionId, object target)
        {
            ConnectedIds.Add(connectionId);
        }

        public IComponentConnector GetBindingConnector(int connectionId, object target)
        {
            BindingConnectorIds.Add(connectionId);
            return null;
        }

        public IDataTemplateBindingValues GetDataTemplateBindingValues(int connectionId)
        {
            ValuesRequestIds.Add(connectionId);
            return ValuesProvider?.Invoke(connectionId);
        }
    }

    public sealed partial class TemplateBindingValuesForTest : IDataTemplateBindingValues
    {
        private readonly int[] _connectionIds;
        private readonly DependencyProperty[] _properties;
        private readonly Func<object, object[]> _getValues;

        public TemplateBindingValuesForTest(int[] connectionIds, DependencyProperty[] properties, Func<object, object[]> getValues)
        {
            _connectionIds = connectionIds;
            _properties = properties;
            _getValues = getValues;
        }

        public int GetValuesCount { get; private set; }

        public int[] GetTargetConnectionIds()
        {
            return _connectionIds;
        }

        public DependencyProperty[] GetTargetProperties()
        {
            return _properties;
        }

        public object[] GetValues(object dataItem)
        {
            GetValuesCount++;
            return _getValues(dataItem);
        }
    }

    public sealed class TemplateBindingValuesItem
    {
        public TemplateBindingValuesItem(string name, Visibility visibility, Thickness margin)
        {
            Name = name;
            Visibility = visibility;
            Margin = margin;
        }

        public string Name { get; }
        public Visibility Visibility { get; }
        public Thickness Margin { get; }
    }
}
