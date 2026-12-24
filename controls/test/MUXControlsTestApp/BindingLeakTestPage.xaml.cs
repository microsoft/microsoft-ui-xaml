// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.ComponentModel;
using System.Reflection;
using Microsoft.UI.Xaml.Controls;

namespace MUXControlsTestApp
{
    public sealed partial class BindingLeakTestModel : INotifyPropertyChanged
    {
        private string _title;

        public event PropertyChangedEventHandler PropertyChanged;

        public bool HasListeners => PropertyChanged != null;

        public string Title
        {
            get => _title;
            set
            {
                _title = value;
                PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(nameof(Title)));
            }
        }
    }

    public sealed partial class OwnedTextBox : TextBox
    {
        public object Owner { get; set; }
    }

    // Binds to one of its own elements, which refers back to the page, and to a model and a control that can outlive the page.
    public sealed partial class BindingLeakTestPage : Page
    {
        public BindingLeakTestPage(BindingLeakTestModel sharedModel, TextBox sharedBox)
        {
            SharedModel = sharedModel;
            SharedBox = sharedBox;
            InitializeComponent();
            SourceBox.Owner = this;
        }

        public BindingLeakTestModel SharedModel { get; }

        public TextBox SharedBox { get; }

        public TextBox Source => SourceBox;

        public string ElementText => ElementTarget.Text;

        public string ModelText => ModelTarget.Text;

        public string SharedBoxText => SharedBoxTarget.Text;

        // The generated object that listens to the sources
        public WeakReference Tracking => new WeakReference(Bindings.GetType().GetField("bindingsTracking", BindingFlags.Instance | BindingFlags.NonPublic).GetValue(Bindings));

        public void StopTracking() => Bindings.StopTracking();
    }
}
