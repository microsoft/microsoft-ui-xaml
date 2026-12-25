// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Markup;
using Windows.UI;
using System.Windows.Input;

namespace MUXControlsTestApp
{
    [TopLevelTestPage(Name = "ProgressRing")]
    public sealed partial class ProgressRingPage : TestPage
    {
        public ProgressRingPage()
        {
            this.InitializeComponent();
            Loaded += ProgressRingPage_Loaded;

            NavigateToCustomLottieSourcePage.Click += delegate { Frame.NavigateWithoutAnimation(typeof(ProgressRingCustomLottieSourcePage), 0); };
            NavigateToStoryboardAnimationPage.Click += delegate { Frame.NavigateWithoutAnimation(typeof(ProgressRingStoryboardAnimationPage), 0); };
        }

        private void ProgressRingPage_Loaded(object sender, RoutedEventArgs e)
        {
            var layoutRoot = (Grid)VisualTreeHelper.GetChild(TestProgressRing, 0);

            var commonStatesGroup = VisualStateManager.GetVisualStateGroups(layoutRoot)[0];
            commonStatesGroup.CurrentStateChanged += this.ProgressRingPage_CurrentStateChanged;
            VisualStateText.Text = commonStatesGroup.CurrentState.Name;

            //for (int i = 0; i < commonStatesGroup.Transitions[0].Storyboard.Children.Count; i++)
            //{
            //    // Change the animation to 0 duration to avoid timing issues in the test.
            //    commonStatesGroup.Transitions[0].Storyboard.Children[i].Duration = new Duration(TimeSpan.FromSeconds(0));
            //}

            var animatedVisualPlayer = (Microsoft.UI.Xaml.Controls.AnimatedVisualPlayer)VisualTreeHelper.GetChild(layoutRoot, 0);

            IsPlayingText.Text = animatedVisualPlayer.IsPlaying.ToString();
            OpacityText.Text = layoutRoot.Opacity.ToString();
            
            Loaded -= ProgressRingPage_Loaded;
        }

        private void ProgressRingPage_CurrentStateChanged(object sender, VisualStateChangedEventArgs e)
        {
            VisualStateText.Text = e.NewState.Name;

            var layoutRoot = (Grid)VisualTreeHelper.GetChild(TestProgressRing, 0);
            var animatedVisualPlayer = (Microsoft.UI.Xaml.Controls.AnimatedVisualPlayer)VisualTreeHelper.GetChild(layoutRoot, 0);
            IsPlayingText.Text = animatedVisualPlayer.IsPlaying.ToString();
            OpacityText.Text = layoutRoot.Opacity.ToString();
        }

        public void UpdateMinMax_Click(object sender, RoutedEventArgs e)
        {
            TestProgressRing.Maximum = String.IsNullOrEmpty(MaximumInput.Text) ? Double.Parse(MaximumInput.PlaceholderText) : Double.Parse(MaximumInput.Text);
            TestProgressRing.Minimum = String.IsNullOrEmpty(MinimumInput.Text) ? Double.Parse(MinimumInput.PlaceholderText) : Double.Parse(MinimumInput.Text);
        }

        public void UpdateWidth_Click(object sender, RoutedEventArgs e)
        {
            TestProgressRing.Width = String.IsNullOrEmpty(WidthInput.Text) ? Double.Parse(WidthInput.PlaceholderText) : Double.Parse(WidthInput.Text);
            TestProgressRing.Height = String.IsNullOrEmpty(WidthInput.Text) ? Double.Parse(WidthInput.PlaceholderText) : Double.Parse(WidthInput.Text);
        }

        public void UpdateValue_Click(object sender, RoutedEventArgs e)
        {
            TestProgressRing.Value = String.IsNullOrEmpty(ValueInput.Text) ? Double.Parse(ValueInput.PlaceholderText) : Double.Parse(ValueInput.Text);
        }
        public void ChangeValue_Click(object sender, RoutedEventArgs e)
        {
            if (TestProgressRing.Value + 1 > TestProgressRing.Maximum)
            {
                TestProgressRing.Value = (int)(TestProgressRing.Minimum + 0.5);
            }
            else
            {
                TestProgressRing.Value += 1;
            }
        }
    }

    // An app's own ring. Its automation peer isn't a ProgressRingAutomationPeer.
    public sealed partial class ProgressRingWithCustomPeer : ProgressRing
    {
        protected override AutomationPeer OnCreateAutomationPeer()
        {
            return new CustomProgressRingAutomationPeer(this);
        }
    }

    // Offers the value only up to 50, and also while the ring is indeterminate. Asking it for the pattern turns 45 into 48.
    public sealed partial class CustomProgressRingAutomationPeer : FrameworkElementAutomationPeer, IRangeValueProvider
    {
        private readonly ProgressRingWithCustomPeer _owner;

        public CustomProgressRingAutomationPeer(ProgressRingWithCustomPeer owner) : base(owner)
        {
            _owner = owner;
        }

        public bool IsReadOnly => true;
        public double Minimum => _owner.Minimum;
        public double Maximum => _owner.Maximum;
        public double Value => _owner.Value;
        public double SmallChange => double.NaN;
        public double LargeChange => double.NaN;

        public void SetValue(double value)
        {
            throw new NotSupportedException();
        }

        protected override object GetPatternCore(PatternInterface patternInterface)
        {
            if (patternInterface == PatternInterface.RangeValue)
            {
                if (_owner.Value == 45)
                {
                    _owner.Value = 48;
                }

                return _owner.Value <= 50 ? this : null;
            }

            return base.GetPatternCore(patternInterface);
        }
    }
}
