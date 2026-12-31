// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;

namespace DecimalLibCS
{
    // GH #10776: decimal properties set from XAML text.
    public partial class DecimalControl : Control
    {
        public static readonly DependencyProperty DecimalValueProperty =
            DependencyProperty.Register(nameof(DecimalValue), typeof(decimal), typeof(DecimalControl), new PropertyMetadata(0m));

        public decimal DecimalValue
        {
            get { return (decimal)GetValue(DecimalValueProperty); }
            set { SetValue(DecimalValueProperty, value); }
        }

        public decimal? NullableDecimalValue { get; set; }
    }
}