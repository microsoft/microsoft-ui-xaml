// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Collections.ObjectModel;
using System.ComponentModel;
using Microsoft.UI.Xaml.Controls;

namespace MUXControlsTestApp
{
    public sealed class NavigationViewCompiledTemplateItem : INotifyPropertyChanged
    {
        private bool _isSelected;

        public NavigationViewCompiledTemplateItem(string name, params NavigationViewCompiledTemplateItem[] children)
        {
            Name = name;
            Children = children.Length > 0 ? new ObservableCollection<NavigationViewCompiledTemplateItem>(children) : null;
        }

        public event PropertyChangedEventHandler PropertyChanged;

        public string Name { get; }

        public ObservableCollection<NavigationViewCompiledTemplateItem> Children { get; }

        public bool IsSelected
        {
            get => _isSelected;
            set
            {
                if (_isSelected != value)
                {
                    _isSelected = value;
                    PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(nameof(IsSelected)));
                }
            }
        }
    }

    // NavigationView item templates with {x:Bind}, for the API tests. XamlReader can't load these.
    public sealed partial class NavigationViewCompiledTemplatesPage : Page
    {
        public NavigationViewCompiledTemplatesPage()
        {
            InitializeComponent();
        }
    }
}
