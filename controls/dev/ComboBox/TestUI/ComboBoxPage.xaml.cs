// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Collections.Generic;
using Microsoft.UI.Xaml;

namespace MUXControlsTestApp
{
    public enum ComboBoxPageOption
    {
        First,
        Second,
        Third,
    }

    [TopLevelTestPage(Name = "ComboBox", Icon = "ComboBox.png")]
    public sealed partial class ComboBoxPage : TestPage
    {
        public ComboBoxPage()
        {
            this.InitializeComponent();
        }

        public static readonly DependencyProperty SelectedOptionProperty = DependencyProperty.Register(
            nameof(SelectedOption), typeof(ComboBoxPageOption), typeof(ComboBoxPage), new PropertyMetadata(ComboBoxPageOption.First));

        public ComboBoxPageOption SelectedOption
        {
            get => (ComboBoxPageOption)GetValue(SelectedOptionProperty);
            set => SetValue(SelectedOptionProperty, value);
        }

        public IList<object> Options { get; } = new List<object>
        {
            ComboBoxPageOption.First,
            ComboBoxPageOption.Second,
            ComboBoxPageOption.Third,
        };
    }
}
