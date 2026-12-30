// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;

namespace MUXControlsTestApp
{
    public sealed partial class TrackingStateTrigger : StateTriggerBase
    {
        private static readonly object s_gate = new object();
        private static readonly List<WeakReference> s_created = new List<WeakReference>();

        public static readonly DependencyProperty IsActiveProperty =
            DependencyProperty.Register(
                nameof(IsActive),
                typeof(bool),
                typeof(TrackingStateTrigger),
                new PropertyMetadata(false, (d, e) => ((TrackingStateTrigger)d).SetActive((bool)e.NewValue)));

        public TrackingStateTrigger()
        {
            lock (s_gate)
            {
                s_created.Add(new WeakReference(this));
            }
        }

        public bool IsActive
        {
            get => (bool)GetValue(IsActiveProperty);
            set => SetValue(IsActiveProperty, value);
        }

        public static void ResetTracking()
        {
            lock (s_gate)
            {
                s_created.Clear();
            }
        }

        public static WeakReference[] SnapshotCreated()
        {
            lock (s_gate)
            {
                return s_created.ToArray();
            }
        }
    }

    public sealed partial class StateTriggerRowControl : ContentControl
    {
        public static readonly DependencyProperty IsSpecialProperty =
            DependencyProperty.Register(
                nameof(IsSpecial),
                typeof(bool),
                typeof(StateTriggerRowControl),
                new PropertyMetadata(false));

        public bool IsSpecial
        {
            get => (bool)GetValue(IsSpecialProperty);
            set => SetValue(IsSpecialProperty, value);
        }

        public string SpecialIndicatorText =>
            GetTemplateChild("SpecialIndicator") is TextBlock tb ? tb.Text : null;

        public string BuiltInIndicatorText =>
            GetTemplateChild("BuiltInIndicator") is TextBlock tb ? tb.Text : null;

        public string AdaptiveIndicatorText =>
            GetTemplateChild("AdaptiveIndicator") is TextBlock tb ? tb.Text : null;
    }

    public sealed partial class CachedStateTriggerLeakTestPage : Page
    {
        public CachedStateTriggerLeakTestPage()
        {
            InitializeComponent();
        }

        public StateTriggerRowControl RowControl => _rowControl;
    }
}
