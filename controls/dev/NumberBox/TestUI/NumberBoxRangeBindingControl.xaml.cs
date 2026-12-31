// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.
using System.Collections.ObjectModel;
using System.ComponentModel;
using Microsoft.UI.Xaml.Controls;

namespace MUXControlsTestApp
{
    // A ListView of NumberBoxes whose Value and Minimum use compiled x:Bind, as in #10182.
    public sealed partial class NumberBoxRangeBindingControl : UserControl
    {
        public ObservableCollection<NumberBoxRangeTestItem> Items { get; } = new ObservableCollection<NumberBoxRangeTestItem>();

        public ListView ListView => ItemsListView;

        public NumberBoxRangeBindingControl()
        {
            this.InitializeComponent();
        }
    }

    [Microsoft.UI.Xaml.Data.Bindable]
    public sealed partial class NumberBoxRangeTestItem : INotifyPropertyChanged
    {
        private double _min;
        private double _current;

        public event PropertyChangedEventHandler PropertyChanged;

        public double Min
        {
            get => _min;
            set { _min = value; PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(nameof(Min))); }
        }

        public double Current
        {
            get => _current;
            set { _current = value; PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(nameof(Current))); }
        }
    }
}