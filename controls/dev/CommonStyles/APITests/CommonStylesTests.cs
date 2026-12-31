// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using MUXControlsTestApp.Utilities;
using System.Linq;
using System.Threading;
using Windows.Foundation.Metadata;
using Windows.System;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Animation;
using Microsoft.UI.Xaml.Settings;
using Microsoft.UI.Xaml.Shapes;
using MUXControls.TestAppUtils;
using PlatformConfiguration = Common.PlatformConfiguration;
using OSVersion = Common.OSVersion;
using System.Collections.Generic;
using XamlControlsResources = Microsoft.UI.Xaml.Controls.XamlControlsResources;
using Microsoft.UI.Xaml.Markup;
using System;
using System.Text;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public class CommonStylesApiTests : ApiTestBase
    {
        [TestMethod]
        [TestProperty("Data:XamlOptionalChanges", "{DefaultStyleOptimizations:false,DefaultStyleOptimizations:true}")]
        public void VerifyRadioButtonAndToggleSwitchNormalStateMatchesTemplate()
        {
            RadioButton radioButton = null;
            ToggleSwitch toggleSwitch = null;
            Shape ellipse = null;
            Shape glyph = null;
            Shape knob = null;
            Shape track = null;
            var normalColor = Microsoft.UI.Colors.Orange;
            var hoverColor = Microsoft.UI.Colors.Purple;
            SolidColorBrush trackBrush = null;

            RunOnUIThread.Execute(() =>
            {
                // Keep the real pointer and focus from changing the states.
                radioButton = new RadioButton { IsHitTestVisible = false, IsTabStop = false };
                toggleSwitch = new ToggleSwitch { IsHitTestVisible = false, IsTabStop = false };
                radioButton.Resources["RadioButtonOuterEllipseFill"] = new SolidColorBrush(normalColor);
                radioButton.Resources["RadioButtonOuterEllipseFillPointerOver"] = new SolidColorBrush(hoverColor);
                radioButton.Resources["RadioButtonCheckGlyphStroke"] = new SolidColorBrush(normalColor);
                radioButton.Resources["RadioButtonCheckGlyphStrokeChecked"] = new SolidColorBrush(hoverColor);
                toggleSwitch.Resources["ToggleSwitchKnobFillOff"] = new SolidColorBrush(normalColor);
                toggleSwitch.Resources["ToggleSwitchKnobFillOffPointerOver"] = new SolidColorBrush(hoverColor);
                trackBrush = new SolidColorBrush(normalColor);
                toggleSwitch.Resources["ToggleSwitchFillOff"] = trackBrush;
                toggleSwitch.Resources.ThemeDictionaries["Light"] = new ResourceDictionary { ["ToggleSwitchStrokeOff"] = new SolidColorBrush(normalColor) };
                toggleSwitch.Resources.ThemeDictionaries["Dark"] = new ResourceDictionary { ["ToggleSwitchStrokeOff"] = new SolidColorBrush(hoverColor) };
                toggleSwitch.RequestedTheme = ElementTheme.Light;
                var panel = new StackPanel();
                panel.Children.Add(radioButton);
                panel.Children.Add(toggleSwitch);
                Content = panel;
                Content.UpdateLayout();
                ellipse = (Shape)GetVisualChildByName(radioButton, "OuterEllipse");
                glyph = (Shape)GetVisualChildByName(radioButton, "CheckGlyph");
                knob = (Shape)GetVisualChildByName(toggleSwitch, "SwitchKnobOff");
                track = (Shape)GetVisualChildByName(toggleSwitch, "OuterBorder");
            });
            // A failed Verify only logs on the UI thread. Checking here stops the test.
            Verify.IsTrue(ellipse != null && glyph != null && knob != null && track != null, "The templates must contain the tested parts.");
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                foreach (var control in new Control[] { radioButton, toggleSwitch })
                {
                    var root = (FrameworkElement)VisualTreeHelper.GetChild(control, 0);
                    var group = VisualStateManager.GetVisualStateGroups(root).Single(g => g.Name == "CommonStates");
                    Verify.AreEqual("Normal", group.CurrentState.Name);
                }
                VerifyFills(normalColor);
                Verify.IsTrue(VisualStateManager.GoToState(radioButton, "PointerOver", false));
                Verify.IsTrue(VisualStateManager.GoToState(toggleSwitch, "PointerOver", false));
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                VerifyFills(hoverColor);
                Verify.IsTrue(VisualStateManager.GoToState(radioButton, "Normal", false));
                Verify.IsTrue(VisualStateManager.GoToState(toggleSwitch, "Normal", false));
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                VerifyFills(normalColor);
                Verify.AreEqual(12.0, knob.Width);
                Verify.AreEqual(12.0, knob.Height);
                Verify.AreEqual(normalColor, ((SolidColorBrush)track.Stroke).Color);
                trackBrush.Color = hoverColor;
                toggleSwitch.RequestedTheme = ElementTheme.Dark;
            });
            SetIsEnabledAndWait(false, radioButton);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(hoverColor, ((SolidColorBrush)track.Fill).Color, "Normal must restore the live brush after a color animation.");
                Verify.AreEqual(hoverColor, ((SolidColorBrush)track.Stroke).Color, "Normal must continue to follow the theme.");
                radioButton.IsChecked = true;
            });
            IdleSynchronizer.Wait();
            SetIsEnabledAndWait(true, radioButton);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(normalColor, ((SolidColorBrush)glyph.Stroke).Color, "Re-enabling a checked radio must restore the Normal stroke.");
                radioButton.RequestedTheme = ElementTheme.Light;
                radioButton.IsChecked = false;
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => radioButton.IsChecked = true);
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(hoverColor, ((SolidColorBrush)glyph.Stroke).Color);
                radioButton.RequestedTheme = ElementTheme.Dark;
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(hoverColor, ((SolidColorBrush)glyph.Stroke).Color, "A theme change must not override the active Checked stroke.");
            });

            void VerifyFills(global::Windows.UI.Color expected)
            {
                Verify.AreEqual(expected, ((SolidColorBrush)ellipse.Fill).Color);
                Verify.AreEqual(expected, ((SolidColorBrush)knob.Fill).Color);
            }
        }

        [TestMethod]
        [TestProperty("Data:XamlOptionalChanges", "{DefaultStyleOptimizations:false,DefaultStyleOptimizations:true}")]
        public void VerifyAppSetPartBrushesWhenReturningToNormal()
        {
            var normalColor = Microsoft.UI.Colors.Orange;
            var hoverColor = Microsoft.UI.Colors.Purple;
            var disabledColor = Microsoft.UI.Colors.Gray;
            var checkedColor = Microsoft.UI.Colors.Green;
            var appColor = Microsoft.UI.Colors.Blue;
            var returnColor = normalColor;
            RadioButton radioButton = null;
            ToggleSwitch toggleSwitch = null;
            FrameworkElement glyph = null;
            var brushes = new List<(FrameworkElement Part, DependencyProperty Property, string Key)>();

            RunOnUIThread.Execute(() =>
            {
                // The regular templates write these brushes in Normal, so the theme brush wins. The optimized
                // templates leave them to the part, so a brush that the app set on the part wins.
                if (XamlOptionalChanges.IsChangeEnabled(XamlChangeId.DefaultStyleOptimizations))
                {
                    returnColor = appColor;
                }

                // Keep the real pointer and focus from changing the states.
                radioButton = new RadioButton { IsHitTestVisible = false, IsTabStop = false };
                toggleSwitch = new ToggleSwitch { IsHitTestVisible = false, IsTabStop = false };
                var writes = new (Control Control, string Part, DependencyProperty Property, string Key)[]
                {
                    (radioButton, "OuterEllipse", Shape.StrokeProperty, "RadioButtonOuterEllipseStroke"),
                    (radioButton, "OuterEllipse", Shape.FillProperty, "RadioButtonOuterEllipseFill"),
                    (radioButton, "CheckOuterEllipse", Shape.StrokeProperty, "RadioButtonOuterEllipseCheckedStroke"),
                    (radioButton, "CheckOuterEllipse", Shape.FillProperty, "RadioButtonOuterEllipseCheckedFill"),
                    (radioButton, "CheckGlyph", Shape.StrokeProperty, "RadioButtonCheckGlyphStroke"),
                    (radioButton, "CheckGlyph", Shape.FillProperty, "RadioButtonCheckGlyphFill"),
                    (toggleSwitch, "SwitchKnobOff", Shape.FillProperty, "ToggleSwitchKnobFillOff"),
                    (toggleSwitch, "SwitchKnobOn", Border.BackgroundProperty, "ToggleSwitchKnobFillOn"),
                    (toggleSwitch, "SwitchKnobBounds", Shape.StrokeProperty, "ToggleSwitchStrokeOn"),
                    (toggleSwitch, "SwitchKnobBounds", Shape.FillProperty, "ToggleSwitchFillOn"),
                };
                foreach (var write in writes)
                {
                    write.Control.Resources[write.Key] = new SolidColorBrush(normalColor);
                    write.Control.Resources[write.Key + "PointerOver"] = new SolidColorBrush(hoverColor);
                    write.Control.Resources[write.Key + "Disabled"] = new SolidColorBrush(disabledColor);
                }
                radioButton.Resources["RadioButtonCheckGlyphStrokeChecked"] = new SolidColorBrush(checkedColor);

                var panel = new StackPanel();
                panel.Children.Add(radioButton);
                panel.Children.Add(toggleSwitch);
                Content = panel;
                Content.UpdateLayout();

                glyph = GetVisualChildByName(radioButton, "CheckGlyph");
                foreach (var write in writes)
                {
                    brushes.Add((GetVisualChildByName(write.Control, write.Part), write.Property, write.Key));
                }
            });
            Verify.IsTrue(brushes.All(brush => brush.Part != null), "The templates must contain the tested parts.");
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                VerifyBrushes(normalColor, "before the app sets a brush");
                foreach (var brush in brushes)
                {
                    brush.Part.SetValue(brush.Property, new SolidColorBrush(appColor));
                }
            });

            foreach (bool isChecked in new[] { false, true })
            {
                RunOnUIThread.Execute(() => radioButton.IsChecked = isChecked);
                IdleSynchronizer.Wait();
                if (isChecked)
                {
                    // Checked also writes the glyph's stroke, until CommonStates changes again.
                    RunOnUIThread.Execute(() => Verify.AreEqual(checkedColor, GetColor(glyph, Shape.StrokeProperty), "Checked must win over the app's stroke."));
                }

                VerifyStep(() => GoToState("PointerOver"), hoverColor, "in PointerOver");
                VerifyStep(() => GoToState("Normal"), returnColor, "back from PointerOver");
                VerifyStep(() => SetIsEnabledAndWait(false, radioButton, toggleSwitch), disabledColor, "in Disabled");
                VerifyStep(() => SetIsEnabledAndWait(true, radioButton, toggleSwitch), returnColor, "back from Disabled");

                void VerifyStep(Action changeState, global::Windows.UI.Color expected, string step)
                {
                    changeState();
                    RunOnUIThread.Execute(() => VerifyBrushes(expected, $"{step}, IsChecked={isChecked}"));
                }
            }

            void GoToState(string state)
            {
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(VisualStateManager.GoToState(radioButton, state, false));
                    Verify.IsTrue(VisualStateManager.GoToState(toggleSwitch, state, false));
                });
                IdleSynchronizer.Wait();
            }

            void VerifyBrushes(global::Windows.UI.Color expected, string step)
            {
                foreach (var brush in brushes)
                {
                    Verify.AreEqual(expected, GetColor(brush.Part, brush.Property), $"{brush.Key} {step}");
                }
            }

            global::Windows.UI.Color? GetColor(FrameworkElement part, DependencyProperty property)
            {
                return (part.GetValue(property) as SolidColorBrush)?.Color;
            }
        }

        // The controls enter and leave Disabled in IsEnabledChanged. That event is queued, and IdleSynchronizer can
        // return before it arrives, so wait for the event first.
        private static void SetIsEnabledAndWait(bool isEnabled, params Control[] controls)
        {
            int remaining = controls.Length;
            var allChanged = new ManualResetEvent(false);
            DependencyPropertyChangedEventHandler onChanged = (s, e) =>
            {
                if (--remaining == 0)
                {
                    allChanged.Set();
                }
            };

            RunOnUIThread.Execute(() =>
            {
                foreach (var control in controls)
                {
                    control.IsEnabledChanged += onChanged;
                    control.IsEnabled = isEnabled;
                }
            });
            bool raised = allChanged.WaitOne(TimeSpan.FromSeconds(10));
            RunOnUIThread.Execute(() =>
            {
                foreach (var control in controls)
                {
                    control.IsEnabledChanged -= onChanged;
                }
            });
            Verify.IsTrue(raised, $"IsEnabledChanged must be raised for IsEnabled={isEnabled}.");
            IdleSynchronizer.Wait();
        }

        [TestMethod]
        [TestProperty("Data:XamlOptionalChanges", "{DefaultStyleOptimizations:false,DefaultStyleOptimizations:true}")]
        public void VerifyToggleSwitchAnimatesBackToNormal()
        {
            ToggleSwitch toggleSwitch = null;
            VisualStateGroup group = null;
            Shape track = null;
            FrameworkElement knobOn = null;
            FrameworkElement knobOff = null;
            SolidColorBrush normalFill = null;
            bool animationsEnabled = false;
            RunOnUIThread.Execute(() =>
            {
                // Keep the real pointer and focus from changing the states.
                toggleSwitch = new ToggleSwitch { IsHitTestVisible = false, IsTabStop = false };
                normalFill = new SolidColorBrush(Microsoft.UI.Colors.Orange);
                toggleSwitch.Resources["ToggleSwitchFillOff"] = normalFill;
                Content = toggleSwitch;
                Content.UpdateLayout();
                group = VisualStateManager.GetVisualStateGroups((FrameworkElement)VisualTreeHelper.GetChild(toggleSwitch, 0))
                    .Single(g => g.Name == "CommonStates");
                track = (Shape)GetVisualChildByName(toggleSwitch, "OuterBorder");
                knobOn = GetVisualChildByName(toggleSwitch, "SwitchKnobOn");
                knobOff = GetVisualChildByName(toggleSwitch, "SwitchKnobOff");
                if (knobOff == null)
                {
                    return;
                }
                // Observe the effective motion policy on an unchanged state; test hosts can override the OS setting.
                Verify.IsTrue(VisualStateManager.GoToState(toggleSwitch, "PointerOver", true));
                animationsEnabled = knobOff.Width < 14;
            });
            Verify.IsTrue(track != null && knobOn != null && knobOff != null, "The template must contain the tested parts.");
            IdleSynchronizer.Wait();

            foreach (bool isOn in new[] { false, true })
            {
                foreach (var state in new[] { "PointerOver", "Pressed", "Disabled" })
                {
                    using var completed = new ManualResetEvent(false);
                    EventHandler<object> handler = (s, e) => completed.Set();
                    Storyboard storyboard = null;
                    try
                    {
                        RunOnUIThread.Execute(() =>
                        {
                            toggleSwitch.IsOn = isOn;
                            Verify.IsTrue(VisualStateManager.GoToState(toggleSwitch, state == "Disabled" ? "Pressed" : state, false));
                        });
                        IdleSynchronizer.Wait();
                        RunOnUIThread.Execute(() =>
                        {
                            var knobs = new[] { knobOn, knobOff };
                            foreach (var knob in knobs)
                            {
                                Verify.AreEqual(state == "PointerOver" ? 14.0 : 17.0, knob.Width);
                                Verify.AreEqual(14.0, knob.Height);
                            }

                            if (state == "Disabled")
                            {
                                Verify.IsTrue(VisualStateManager.GoToState(toggleSwitch, "Disabled", true));
                                if (animationsEnabled)
                                {
                                    // Interrupt the Disabled shrink before either knob reaches its resting size.
                                    group.States.Single(s => s.Name == "Disabled").Storyboard.SeekAlignedToLastTick(TimeSpan.FromMilliseconds(1));
                                }
                            }
                            var startSizes = knobs.Select(k => (k.Width, k.Height)).ToArray();
                            storyboard = group.States.Single(s => s.Name == "Normal").Storyboard;
                            storyboard.Completed += handler;
                            normalFill.Color = normalFill.Color == Microsoft.UI.Colors.Orange ? Microsoft.UI.Colors.Lime : Microsoft.UI.Colors.Orange;
                            Verify.IsTrue(VisualStateManager.GoToState(toggleSwitch, "Normal", true));
                            if (animationsEnabled)
                            {
                                var sizeAnimation = storyboard.Children.OfType<DoubleAnimationUsingKeyFrames>().First();
                                storyboard.SeekAlignedToLastTick(TimeSpan.FromTicks(sizeAnimation.KeyFrames[0].KeyTime.TimeSpan.Ticks / 2));
                            }
                            Verify.AreEqual(normalFill.Color, ((SolidColorBrush)track.Fill).Color, "The return must show the live track brush while the knobs shrink.");
                            for (int i = 0; i < knobs.Length; i++)
                            {
                                if (animationsEnabled)
                                {
                                    Verify.IsTrue(knobs[i].Width > 12 && knobs[i].Width < startSizes[i].Width, knobs[i].Name + " should be shrinking in width.");
                                    Verify.IsTrue(knobs[i].Height > 12 && knobs[i].Height < startSizes[i].Height, knobs[i].Name + " should be shrinking in height.");
                                }
                                else
                                {
                                    Verify.AreEqual(12.0, knobs[i].Width);
                                    Verify.AreEqual(12.0, knobs[i].Height);
                                }
                            }
                        });
                        Verify.IsTrue(completed.WaitOne(TimeSpan.FromSeconds(10)), "The return transition should run to completion.");
                        IdleSynchronizer.Wait();
                        RunOnUIThread.Execute(() =>
                        {
                            Verify.AreEqual("Normal", group.CurrentState.Name);
                            foreach (var knob in new[] { knobOn, knobOff })
                            {
                                Verify.AreEqual(12.0, knob.Width);
                                Verify.AreEqual(12.0, knob.Height);
                            }
                        });
                    }
                    finally
                    {
                        RunOnUIThread.Execute(() =>
                        {
                            if (storyboard != null)
                            {
                                storyboard.Completed -= handler;
                            }
                        });
                    }
                }
            }
        }

        [TestMethod]
        [TestProperty("Data:XamlOptionalChanges", "{DefaultStyleOptimizations:false,DefaultStyleOptimizations:true}")]
        public void VerifyToggleSwitchNormalSurvivesInterruptions()
        {
            ToggleSwitch toggleSwitch = null;
            VisualStateGroup group = null;
            Shape track = null;
            FrameworkElement knob = null;
            var light = Microsoft.UI.Colors.Orange;
            var dark = Microsoft.UI.Colors.Purple;
            var notifications = new List<string>();
            void OnStateChanged(object sender, VisualStateChangedEventArgs args) => notifications.Add(args.NewState.Name);

            RunOnUIThread.Execute(() =>
            {
                toggleSwitch = new ToggleSwitch { RequestedTheme = ElementTheme.Light, IsHitTestVisible = false, IsTabStop = false };
                toggleSwitch.Resources.ThemeDictionaries["Light"] = new ResourceDictionary { ["ToggleSwitchStrokeOff"] = new SolidColorBrush(light) };
                toggleSwitch.Resources.ThemeDictionaries["Dark"] = new ResourceDictionary { ["ToggleSwitchStrokeOff"] = new SolidColorBrush(dark) };
                Content = toggleSwitch;
                Content.UpdateLayout();
                track = (Shape)GetVisualChildByName(toggleSwitch, "OuterBorder");
                knob = GetVisualChildByName(toggleSwitch, "SwitchKnobOff");
                if (track == null || knob == null)
                {
                    return;
                }
                group = VisualStateManager.GetVisualStateGroups((FrameworkElement)VisualTreeHelper.GetChild(toggleSwitch, 0))
                    .Single(g => g.Name == "CommonStates");
                Verify.AreEqual(light, ((SolidColorBrush)track.Stroke).Color);
                Verify.IsTrue(VisualStateManager.GoToState(toggleSwitch, "Pressed", false));
            });
            Verify.IsTrue(track != null && knob != null, "The template must contain the tested parts.");
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(VisualStateManager.GoToState(toggleSwitch, "Normal", true));
                toggleSwitch.RequestedTheme = ElementTheme.Dark;
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(dark, ((SolidColorBrush)track.Stroke).Color, "Completing the return must not restore the old theme brush.");
                Verify.IsTrue(VisualStateManager.GoToState(toggleSwitch, "PointerOver", false));
            });
            IdleSynchronizer.Wait();
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    group.CurrentStateChanged += OnStateChanged;
                    Verify.IsTrue(VisualStateManager.GoToState(toggleSwitch, "Normal", true));
                    Verify.IsTrue(VisualStateManager.GoToState(toggleSwitch, "PointerOver", true));
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual("Normal,PointerOver", string.Join(",", notifications), "Immediate pointer re-entry must not swallow the Normal state change.");
                    Verify.AreEqual(14.0, knob.Width);
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => group.CurrentStateChanged -= OnStateChanged);
            }
        }

        [TestMethod]
        public void VerifyListViewLightweightStylingOnPopupReopen()
        {
            ToggleButton toggle = null;
            Popup popup = null;
            ListView listView = null;
            WeakReference<ListViewItem> firstContainer = null;
            WeakReference<ListViewItemPresenter> firstPresenter = null;

            RunOnUIThread.Execute(() =>
            {
                var root = (StackPanel)XamlReader.Load(
                    @"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                  xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                        <StackPanel.Resources>
                            <SolidColorBrush x:Key='ListViewItemBackground' Color='Blue'/>
                            <SolidColorBrush x:Key='ListViewItemBackgroundPointerOver' Color='Red'/>
                            <SolidColorBrush x:Key='ListViewItemBackgroundPressed' Color='Yellow'/>
                        </StackPanel.Resources>
                        <ToggleButton x:Name='Toggle' Content='Open'/>
                        <Popup x:Name='Popup'>
                            <ListView x:Name='List' Width='200' Height='120' SelectionMode='None'/>
                        </Popup>
                    </StackPanel>");
                toggle = (ToggleButton)root.FindName("Toggle");
                popup = (Popup)root.FindName("Popup");
                listView = (ListView)root.FindName("List");
                listView.ItemsSource = new[] { "First", "Second" };
                toggle.Checked += (sender, args) => popup.IsOpen = true;
                toggle.Unchecked += (sender, args) => popup.IsOpen = false;
                Content = root;
            });
            IdleSynchronizer.Wait();

            try
            {
                for (int opening = 0; opening < 3; opening++)
                {
                    RunOnUIThread.Execute(() => toggle.IsChecked = true);
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.IsTrue(popup.IsOpen);
                        var container = listView.ContainerFromIndex(1) as ListViewItem;
                        Verify.IsNotNull(container);
                        var presenter = GetVisualChildByName(container, "Root") as ListViewItemPresenter;
                        Verify.IsNotNull(presenter);

                        if (opening == 0)
                        {
                            firstContainer = new WeakReference<ListViewItem>(container);
                            firstPresenter = new WeakReference<ListViewItemPresenter>(presenter);
                        }
                        else
                        {
                            Verify.IsTrue(firstContainer.TryGetTarget(out var originalContainer));
                            Verify.IsTrue(firstPresenter.TryGetTarget(out var originalPresenter));
                            Verify.AreSame(originalContainer, container, "Reopening must exercise the retained container.");
                            Verify.AreSame(originalPresenter, presenter, "Reopening must exercise the retained template.");
                        }

                        Verify.AreEqual(Colors.Blue, ((SolidColorBrush)container.Background).Color);
                        Verify.AreEqual(Colors.Red, ((SolidColorBrush)presenter.PointerOverBackground).Color);
                        Verify.AreEqual(Colors.Yellow, ((SolidColorBrush)presenter.PressedBackground).Color);
                        toggle.IsChecked = false;
                    });
                    IdleSynchronizer.Wait();
                }
            }
            finally
            {
                RunOnUIThread.Execute(() => toggle.IsChecked = false);
                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        public void VerifyEditableComboBoxLightweightStylingOnReopen()
        {
            ComboBox comboBox = null;
            WeakReference<ComboBoxItem> firstContainer = null;
            WeakReference<Border> firstPopupBorder = null;

            RunOnUIThread.Execute(() =>
            {
                var root = (StackPanel)XamlReader.Load(
                    @"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                  xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                        <StackPanel.Resources>
                            <SolidColorBrush x:Key='ComboBoxDropDownBackground' Color='Blue'/>
                            <SolidColorBrush x:Key='ComboBoxItemBackground' Color='Yellow'/>
                            <SolidColorBrush x:Key='ComboBoxItemBackgroundPointerOver' Color='Red'/>
                        </StackPanel.Resources>
                        <ComboBox x:Name='ComboBox' Width='200' IsEditable='True'/>
                    </StackPanel>");
                comboBox = (ComboBox)root.FindName("ComboBox");
                comboBox.ItemsSource = new[] { "First", "Second" };
                Content = root;
            });
            IdleSynchronizer.Wait();

            try
            {
                for (int opening = 0; opening < 3; opening++)
                {
                    RunOnUIThread.Execute(() => comboBox.IsDropDownOpen = true);
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.IsTrue(comboBox.IsDropDownOpen);
                        var popup = VisualTreeHelper.GetOpenPopupsForXamlRoot(comboBox.XamlRoot).Single();
                        var popupBorder = GetVisualChildByName(popup.Child, "PopupBorder") as Border;
                        Verify.IsNotNull(popupBorder);
                        var container = comboBox.ContainerFromIndex(1) as ComboBoxItem;
                        Verify.IsNotNull(container);
                        Verify.IsFalse(container.IsSelected);
                        var layoutRoot = GetVisualChildByName(container, "LayoutRoot") as Grid;
                        Verify.IsNotNull(layoutRoot);

                        if (opening == 0)
                        {
                            firstContainer = new WeakReference<ComboBoxItem>(container);
                            firstPopupBorder = new WeakReference<Border>(popupBorder);
                        }
                        else
                        {
                            Verify.IsTrue(firstContainer.TryGetTarget(out var originalContainer));
                            Verify.IsTrue(firstPopupBorder.TryGetTarget(out var originalPopupBorder));
                            Verify.AreSame(originalContainer, container, "Reopening must exercise the retained container.");
                            Verify.AreSame(originalPopupBorder, popupBorder, "Reopening must exercise the retained popup template.");
                        }

                        Verify.IsTrue(VisualStateManager.GoToState(container, "Normal", false));
                        Verify.AreEqual(Colors.Yellow, ((SolidColorBrush)layoutRoot.Background).Color);
                        Verify.IsTrue(VisualStateManager.GoToState(container, "PointerOver", false));
                        Verify.AreEqual(Colors.Red, ((SolidColorBrush)layoutRoot.Background).Color);
                        Verify.IsTrue(VisualStateManager.GoToState(container, "Normal", false));
                        comboBox.IsDropDownOpen = false;
                    });
                    IdleSynchronizer.Wait();
                }
            }
            finally
            {
                RunOnUIThread.Execute(() => comboBox.IsDropDownOpen = false);
                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        public void VerifyAllThemesContainSameResourceKeys()
        {
            bool dictionariesContainSameElements = true;
            RunOnUIThread.Execute(() =>
            {
                var resourceDictionaries = new XamlControlsResources();
                Log.Comment("ThemeDictionaries");

                var defaultThemeDictionary = resourceDictionaries.ThemeDictionaries["Default"] as ResourceDictionary;

                foreach (var dictionaryName in resourceDictionaries.ThemeDictionaries.Keys)
                {
                    // Skip the Default theme dictionary
                    if (dictionaryName.ToString() == "Default")
                    {
                        continue;
                    }

                    Log.Comment("Comparing against " + dictionaryName.ToString());
                    var themeDictionary = resourceDictionaries.ThemeDictionaries[dictionaryName] as ResourceDictionary;

                    Log.Comment("Keys count in Default: " + defaultThemeDictionary.Keys.Count);
                    Log.Comment("Keys count in " + dictionaryName + ": " + themeDictionary.Keys.Count);

                    bool allKeysInDefaultExistInDictionary = AreKeysFromExpectedInActualDictionary(defaultThemeDictionary, "Default", themeDictionary, dictionaryName.ToString());
                    bool allKeysInDictionaryExistInDefault = AreKeysFromExpectedInActualDictionary(themeDictionary, dictionaryName.ToString(), defaultThemeDictionary, "Default");

                    dictionariesContainSameElements &= (allKeysInDefaultExistInDictionary && allKeysInDictionaryExistInDefault);
                }

                Verify.AreEqual(0, resourceDictionaries.MergedDictionaries.Count, "MergedDictionaries is not empty, Verify if you really wanted to update the merged dictionary. If so, update the test");
            });

            Verify.IsTrue(dictionariesContainSameElements, "Resource Keys you have added are missing in one of the theme dictionaries. This is trouble since we might end up crashing when trying to resolve the key in that Theme.");
            if(!dictionariesContainSameElements)
            {
                Log.Error("Resource Keys you have added are missing in one of the theme dictionaries. This is trouble since we might end up crashing when trying to resolve the key in that Theme.");
            }
        }

        [TestMethod]
        public void VerifyNoResourceKeysWereRemovedFromPreviousStableReleaseInV2Styles()
        {
            RunOnUIThread.Execute(() =>
            {
                EnsureNoMissingThemeResources(
                BaselineResources.BaselineResourcesList2dot5Stable,
                new XamlControlsResources());
            });
        }

        private bool AreKeysFromExpectedInActualDictionary(ResourceDictionary expectedDictionary, string expectedDictionaryName, ResourceDictionary actualDictionary, string actualDictionaryName)
        {
            List<string> missingKeysInActualDictionary = new List<string>();
            foreach (var entry in expectedDictionary)
            {
                if (!actualDictionary.ContainsKey(entry.Key))
                {
                    missingKeysInActualDictionary.Add(entry.Key.ToString());
                }
            }

            if (missingKeysInActualDictionary.Count > 0)
            {
                Log.Comment("Keys found in " + expectedDictionaryName + " but not in " + actualDictionaryName);
                foreach (var missingKey in missingKeysInActualDictionary)
                {
                    Log.Error("* " + missingKey);
                }
            }

            return (missingKeysInActualDictionary.Count == 0);
        }

        private void EnsureNoMissingThemeResources(IList<string> baseline, XamlControlsResources dictionaryToVerify)
        {
            var actualResourcesKeys = new HashSet<string>();
            var resourceDictionaries = dictionaryToVerify;

            foreach (var dictionaryName in resourceDictionaries.ThemeDictionaries.Keys)
            {
                var themeDictionary = resourceDictionaries.ThemeDictionaries[dictionaryName] as ResourceDictionary;

                foreach (var entry in themeDictionary)
                {
                    string entryKey = entry.Key as string;
                    if (!actualResourcesKeys.Contains(entryKey))
                    {
                        actualResourcesKeys.Add(entryKey);
                    }
                }
            }

            foreach (var entry in resourceDictionaries)
            {
                string entryKey = entry.Key as string;
                if (!actualResourcesKeys.Contains(entryKey))
                {
                    actualResourcesKeys.Add(entryKey);
                }
            }

            StringBuilder missingKeysList = new StringBuilder();

            bool allBaselineResourceKeysExist = true;
            foreach (var baselineResourceKey in baseline)
            {
                if (!actualResourcesKeys.Contains(baselineResourceKey))
                {
                    missingKeysList.Append(baselineResourceKey + ", ");
                    allBaselineResourceKeysExist = false;
                }
            }

            Verify.IsTrue(allBaselineResourceKeysExist, "List of missing resource keys: " + missingKeysList.ToString());
            if(!allBaselineResourceKeysExist)
            {
                Log.Error("List of missing resource keys: " + missingKeysList.ToString());
            }
        }

        public void DumpThemeResources()
        {
            RunOnUIThread.Execute(() =>
            {
                var resourceDictionary = new XamlControlsResources();

                Log.Comment("ThemeDictionaries");
                foreach (var key in resourceDictionary.ThemeDictionaries.Keys)
                {
                    Log.Comment("* " + key.ToString());

                    var themeDictionary = resourceDictionary.ThemeDictionaries[key] as ResourceDictionary;
                    foreach (var entry in themeDictionary)
                    {
                        Log.Comment("\t*" + entry.ToString());
                    }
                }

                Log.Comment("Entries in Resource Dictionary");
                foreach (var entry in resourceDictionary)
                {
                    Log.Comment("* " + entry.ToString());
                }
            });
        }

#if MUX_PRERELEASE
        // Compact resources have been removed from the final release
        [TestMethod]
        public void VerifyUseCompactResourcesAPI()
        {
            //Verify there is no crash and TreeViewItemMinHeight is not the same when changing UseCompactResources.
            RunOnUIThread.Execute(() =>
            {
                var dict = new XamlControlsResources();
                var height = dict["TreeViewItemMinHeight"].ToString();

                dict.UseCompactResources = true;
                var compactHeight = dict["TreeViewItemMinHeight"].ToString();
                Verify.AreNotEqual(height, compactHeight, "Height in Compact is not the same as default");
                Verify.AreEqual("24", compactHeight, "Height in 24 in Compact");

                dict.UseCompactResources = false;
                var height2 = dict["TreeViewItemMinHeight"].ToString();
                Verify.AreEqual(height, height2, "Height are the same after disabled compact");
            });

            MUXControlsTestApp.Utilities.IdleSynchronizer.Wait();
        }
#endif

        [TestMethod]
        public void CornerRadiusFilterConverterTest()
        {
            if (!PlatformConfiguration.IsOsVersionGreaterThan(OSVersion.Redstone4))
            {
                Log.Comment("Corner radius is only available on RS5+");
                return;
            }

            RunOnUIThread.Execute(() =>
            {
                var root = (StackPanel)XamlReader.Load(
                    @"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' 
                             xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                             xmlns:primitives='using:Microsoft.UI.Xaml.Controls.Primitives'> 
                            <StackPanel.Resources>
                                <primitives:CornerRadiusFilterConverter x:Key='TopCornerRadiusFilterConverter' Filter='Top' Scale='2'/>
                                <primitives:CornerRadiusFilterConverter x:Key='RightCornerRadiusFilterConverter' Filter='Right'/>
                                <primitives:CornerRadiusFilterConverter x:Key='BottomCornerRadiusFilterConverter' Filter='Bottom'/>
                                <primitives:CornerRadiusFilterConverter x:Key='LeftCornerRadiusFilterConverter' Filter='Left'/>
                                <CornerRadius x:Key='testCornerRadius'>6,6,6,6</CornerRadius>
                            </StackPanel.Resources>
                            <Grid x:Name='TopRadiusGrid'
                                CornerRadius='{Binding Source={StaticResource testCornerRadius}, Converter={StaticResource TopCornerRadiusFilterConverter}}'>
                            </Grid>
                            <Grid x:Name='RightRadiusGrid'
                                CornerRadius='{Binding Source={StaticResource testCornerRadius}, Converter={StaticResource RightCornerRadiusFilterConverter}}'>
                            </Grid>
                            <Grid x:Name='BottomRadiusGrid'
                                CornerRadius='{Binding Source={StaticResource testCornerRadius}, Converter={StaticResource BottomCornerRadiusFilterConverter}}'>
                            </Grid>
                            <Grid x:Name='LeftRadiusGrid'
                                CornerRadius='{Binding Source={StaticResource testCornerRadius}, Converter={StaticResource LeftCornerRadiusFilterConverter}}'>
                            </Grid>
                       </StackPanel>");

                var topRadiusGrid = (Grid)root.FindName("TopRadiusGrid");
                var rightRadiusGrid = (Grid)root.FindName("RightRadiusGrid");
                var bottomRadiusGrid = (Grid)root.FindName("BottomRadiusGrid");
                var leftRadiusGrid = (Grid)root.FindName("LeftRadiusGrid");

                Verify.AreEqual(new CornerRadius(12, 12, 0, 0), topRadiusGrid.CornerRadius);
                Verify.AreEqual(new CornerRadius(0, 6, 6, 0), rightRadiusGrid.CornerRadius);
                Verify.AreEqual(new CornerRadius(0, 0, 6, 6), bottomRadiusGrid.CornerRadius);
                Verify.AreEqual(new CornerRadius(6, 0, 0, 6), leftRadiusGrid.CornerRadius);
            });
        }

        // Scenario: call ConvertBack on CornerRadiusFilterConverters (Top filter and TopLeftValue filter) with values of the
        //           types their Convert produces, then call Convert again on the same converters.
        // Expected: ConvertBack is not supported: it fails with E_NOTIMPL instead of returning a value; afterwards Convert
        //           still filters (Top keeps the top corners, scaled; TopLeftValue returns the top-left radius as a double).
        // A failure means: the one-way converter silently returns a value from ConvertBack (a TwoWay binding would then
        //           write a wrong value back to its source), or a failed ConvertBack corrupts the converter.
        [TestMethod]
        [TestProperty("Description", "Verifies CornerRadiusFilterConverter.ConvertBack is unsupported and leaves Convert working.")]
        public void CornerRadiusFilterConverterConvertBackIsNotSupported()
        {
            RunOnUIThread.Execute(() =>
            {
                var topConverter = new CornerRadiusFilterConverter() { Filter = CornerRadiusFilterKind.Top, Scale = 2 };
                var topLeftConverter = new CornerRadiusFilterConverter() { Filter = CornerRadiusFilterKind.TopLeftValue };

                VerifyConvertBackThrows(topConverter, new CornerRadius(12, 12, 0, 0), typeof(CornerRadius), "Top filter");
                VerifyConvertBackThrows(topLeftConverter, 6.0, typeof(CornerRadius), "TopLeftValue filter");

                object top = null;
                object topLeft = null;
                try
                {
                    top = topConverter.Convert(new CornerRadius(1, 2, 3, 4), typeof(CornerRadius), null, string.Empty);
                    topLeft = topLeftConverter.Convert(new CornerRadius(1, 2, 3, 4), typeof(double), null, string.Empty);
                }
                catch (Exception e)
                {
                    Verify.Fail("Convert after ConvertBack threw " + e.GetType().Name + " 0x" + e.HResult.ToString("X8"));
                }
                Verify.AreEqual(new CornerRadius(2, 4, 0, 0), top, "Convert after ConvertBack still applies the Top filter and the scale");
                Verify.AreEqual(1.0, topLeft, "Convert after ConvertBack still returns the top-left radius");
            });
        }

        private static void VerifyConvertBackThrows(CornerRadiusFilterConverter converter, object value, Type targetType, string context)
        {
            object result = null;
            Exception caught = null;
            try
            {
                result = converter.ConvertBack(value, targetType, null, string.Empty);
            }
            catch (Exception e)
            {
                caught = e;
            }
            Verify.IsNotNull(caught, context + ": ConvertBack throws because the converter is one-way");
            Verify.IsNull(result, context + ": ConvertBack returns no value");
            if (caught != null)
            {
                Log.Comment($"{context}: ConvertBack threw {caught.GetType().Name} (HRESULT 0x{caught.HResult:X8})");
                Verify.AreEqual(unchecked((int)0x80004001), caught.HResult, context + ": ConvertBack fails with E_NOTIMPL");
            }
        }

        // https://github.com/microsoft/microsoft-ui-xaml/issues/4320
        // Task 30789390: Re-enable AppBarToggleButton disabled test
        [TestMethod]
        [TestProperty("TestPass:MaxOSVer", "22621")] // This test is currently failing on 23h2, hence stop at 22h2 which is 22621.
        public void VerifyVisualTreeForControlsInCommonStyles()
        {
            var controlsToVerify = new List<string> {
                "AppBarButton", /*"AppBarToggleButton",*/ "Button", "CheckBox",
                "CommandBar", "ContentDialog", "DatePicker", "FlipView", "ListViewItem",
                "PasswordBox", "Pivot", "PivotItem", "RichEditBox", "Slider", "SplitView",
                "TextBox", "TimePicker", "ToolTip", "ToggleButton", "ToggleSwitch"};

            bool failed = false;

            foreach (var control in controlsToVerify)
            {
                try
                {
                    Log.Comment($"Verify visual tree for {control}");
                    VisualTreeTestHelper.VerifyVisualTree(xaml: XamlStringForControl(control), verificationFileNamePrefix: control);
                }
                catch (Exception e)
                {
                    failed = true;
                    Log.Error(e.Message);
                }
            }

            if (failed)
            {
                Verify.Fail("One or more visual tree verification failed, see details above");
            }
        }

        [TestMethod]
        [TestProperty("TestPass:MaxOSVer", "22621")] // This test is currently failing on 23h2, hence stop at 22h2 which is 22621.
        public void VerifyVisualTreeForCommandBarCornerRadius()
        {
            var xaml =
                @"<StackPanel Width='400' Height='400' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' 
                    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'> 
                        <CommandBar Background='Green' CornerRadius='10,10,10,10' IsOpen='True'>
                        <AppBarToggleButton Icon='Shuffle' Label='Shuffle'  />
                        <AppBarToggleButton Icon='RepeatAll' Label='Repeat' />
                        <AppBarSeparator Margin='20,10,20,0' Foreground='Yellow'/>
        
                        <CommandBar.Content>
                            <TextBlock Text='Now playing...' Margin='12,14'/>
                        </CommandBar.Content>
                        </CommandBar>
                        <CommandBar Background='Green' CornerRadius='5,10,5,10' IsOpen='False'>
                        <AppBarToggleButton Icon='Shuffle' Label='Shuffle'  />
                        <AppBarToggleButton Icon='RepeatAll' Label='Repeat' />
                        <AppBarSeparator Margin='20,10,20,0' Padding='16,12,15,12' Foreground='Yellow'/>
                        <CommandBar.Content>
                            <TextBlock Text='Now playing...' Margin='12,14'/>
                        </CommandBar.Content>
                        </CommandBar>
                    </StackPanel>";

            VisualTreeTestHelper.VerifyVisualTree(xaml: xaml,
                verificationFileNamePrefix: "VerifyVisualTreeForCommandBarCornerRadius");
        }

        [TestMethod]
        [TestProperty("TestPass:MaxOSVer", "22621")] // This test is currently failing on 23h2, hence stop at 22h2 which is 22621.
        public void VerifyVisualTreeForCommandBarOverflowMenu()
        {
            StackPanel root = null;
            CommandBar commandBar = null;
            UIElement overflowContent = null;

            RunOnUIThread.Execute(() =>
            {
                root = (StackPanel)XamlReader.Load(
                    @"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' 
                        xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'> 
                            <CommandBar x:Name='TestCommandBar'>
                                <AppBarButton Icon='AddFriend'/>
                                <AppBarButton Icon='World' Label='World'/>
                                <AppBarToggleButton Icon='Volume' Label='Volume'/>
                                <CommandBar.SecondaryCommands>
                                    <AppBarButton Label='Like'/>
                                    <AppBarButton Label='Dislike'/>
                                    <AppBarToggleButton Label='Toggle'/>
                                </CommandBar.SecondaryCommands>
                                <CommandBar.Content>
                                    <TextBlock Text='Hello World' Margin='12'/>
                                </CommandBar.Content>
                            </CommandBar>
                      </StackPanel>");

                commandBar = (CommandBar)root.FindName("TestCommandBar");
                Verify.IsNotNull(commandBar);
                Content = root;
                Content.UpdateLayout();
                commandBar.IsOpen = true;
                Content.UpdateLayout();
                var popup = VisualTreeHelper.GetOpenPopupsForXamlRoot(Content.XamlRoot).Last();
                Verify.IsNotNull(popup);
                overflowContent = popup.Child;
            });

            var visualTreeDumperFilter = new VisualTreeDumper.DefaultFilter();
            visualTreeDumperFilter.PropertyNameAllowedList.Remove("MaxWidth");
            visualTreeDumperFilter.PropertyNameAllowedList.Remove("MaxHeight");
            VisualTreeTestHelper.VerifyVisualTree(root: overflowContent, verificationFileNamePrefix: "CommandBarOverflowMenu", filter: visualTreeDumperFilter);
        }

        [TestMethod]
        public void VerifyCommandBarOverflowUsesSystemBackdrop()
        {
            RunOnUIThread.Execute(() =>
            {
                var commandBar = OpenCommandBarOverflow(resources: "", commandBarAttributes: "", out UIElement popupChild);
                var presenter = FindVisualChild<CommandBarOverflowPresenter>(popupChild);
                var backdropElement = FindVisualChild<SystemBackdropElement>(presenter);

                Verify.IsTrue(presenter.Background is SolidColorBrush brush && brush.Color.A == 0, "The overflow presenter's background should be transparent so the backdrop shows through.");
                Verify.IsNotNull(backdropElement, "The overflow presenter's template should host a SystemBackdropElement.");
                Verify.IsTrue(backdropElement.SystemBackdrop is DesktopAcrylicBackdrop, "The overflow backdrop should be desktop acrylic.");
                commandBar.IsOpen = false;
            });
        }

        [TestMethod]
        public void VerifyCommandBarOverflowPresenterBackgroundLightweightStyling()
        {
            RunOnUIThread.Execute(() =>
            {
                var commandBar = OpenCommandBarOverflow(
                    resources: "<SolidColorBrush x:Key='CommandBarOverflowPresenterBackground' Color='Red' />",
                    commandBarAttributes: "",
                    out UIElement popupChild);
                var presenter = FindVisualChild<CommandBarOverflowPresenter>(popupChild);

                Verify.AreEqual(Microsoft.UI.Colors.Red, ((SolidColorBrush)presenter.Background).Color);
                commandBar.IsOpen = false;
            });
        }

        [TestMethod]
        public void VerifyCommandBarOverflowCustomPresenterTemplateHasNoSystemBackdrop()
        {
            RunOnUIThread.Execute(() =>
            {
                var commandBar = OpenCommandBarOverflow(
                    resources: @"<Style x:Key='CustomPresenterStyle' TargetType='CommandBarOverflowPresenter'>
                                    <Setter Property='Template'>
                                        <Setter.Value>
                                            <ControlTemplate TargetType='CommandBarOverflowPresenter'>
                                                <Grid Background='{TemplateBinding Background}'>
                                                    <ItemsPresenter />
                                                </Grid>
                                            </ControlTemplate>
                                        </Setter.Value>
                                    </Setter>
                                </Style>",
                    commandBarAttributes: "CommandBarOverflowPresenterStyle='{StaticResource CustomPresenterStyle}'",
                    out UIElement popupChild);

                Verify.IsNull(FindVisualChild<SystemBackdropElement>(popupChild), "A custom overflow presenter template should not get the default backdrop.");
                commandBar.IsOpen = false;
            });
        }

        // Opens a CommandBar's overflow and returns the CommandBar and the overflow popup's child. Must be called on the UI thread.
        private CommandBar OpenCommandBarOverflow(string resources, string commandBarAttributes, out UIElement popupChild)
        {
            var root = (StackPanel)XamlReader.Load(
                $@"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                        <StackPanel.Resources>{resources}</StackPanel.Resources>
                        <CommandBar x:Name='TestCommandBar' {commandBarAttributes}>
                            <AppBarButton Icon='AddFriend'/>
                            <CommandBar.SecondaryCommands>
                                <AppBarButton Label='Like'/>
                                <AppBarButton Label='Dislike'/>
                            </CommandBar.SecondaryCommands>
                        </CommandBar>
                  </StackPanel>");

            var commandBar = (CommandBar)root.FindName("TestCommandBar");
            Content = root;
            Content.UpdateLayout();
            commandBar.IsOpen = true;
            Content.UpdateLayout();
            popupChild = VisualTreeHelper.GetOpenPopupsForXamlRoot(Content.XamlRoot).Last().Child;
            return commandBar;
        }

        private static T FindVisualChild<T>(DependencyObject root) where T : DependencyObject
        {
            if (root is T match)
            {
                return match;
            }

            int childCount = VisualTreeHelper.GetChildrenCount(root);
            for (int i = 0; i < childCount; i++)
            {
                T visualChild = FindVisualChild<T>(VisualTreeHelper.GetChild(root, i));
                if (visualChild != null)
                {
                    return visualChild;
                }
            }

            return null;
        }

        [TestMethod]
        public void VerifyAppBarButtonLightweightStyling()
        {
            StackPanel root = null;
            AppBarButton appBarButton = null;
            ManualResetEvent appBarButtonLoadedEvent = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                root = (StackPanel)XamlReader.Load(
                    @"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' 
                        xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'> 
                            <StackPanel.Resources>
                                <x:Double x:Key='AppBarButtonLabelFontSize'>18</x:Double>
                                <Visibility x:Key='AppBarButtonHasFlyoutChevronVisibility'>Collapsed</Visibility>
                                <SolidColorBrush x:Key='AppBarButtonSubItemChevronForeground' Color='Red' />
                                <x:String x:Key='AppBarButtonFlyoutGlyph'>&#xE972;</x:String>
                                <x:Double x:Key='AppBarButtonSubItemChevronFontSize'>12</x:Double>
                                <Thickness x:Key='AppBarButtonSubItemChevronMargin'>-24,20,12,0</Thickness>
                                <x:String x:Key='AppBarButtonOverflowFlyoutGlyph'>&#xE973;</x:String>
                                <x:Double x:Key='AppBarButtonSecondarySubItemChevronFontSize'>14</x:Double>
                                <Thickness x:Key='AppBarButtonSecondarySubItemChevronMargin'>-25,20,12,0</Thickness>
                            </StackPanel.Resources>
                            <AppBarButton x:Name='TestAppBarButton' Label='Test label'/>
                      </StackPanel>");
                appBarButton = (AppBarButton)root.FindName("TestAppBarButton");
                appBarButton = (AppBarButton)root.FindName("TestAppBarButton");
                appBarButton.Loaded += (sender, args) => { appBarButtonLoadedEvent.Set(); };
                Content = root;
                Content.UpdateLayout();
            });

            appBarButtonLoadedEvent.WaitOne();
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Panel subItemChevronPanel = (Panel)GetVisualChildByName(appBarButton, "SubItemChevronPanel");
                FontIcon subItemChevron = (FontIcon)GetVisualChildByName(appBarButton, "SubItemChevron");
                FontIcon overflowSubItemChevron = (FontIcon)GetVisualChildByName(appBarButton, "OverflowSubItemChevron");
                TextBlock textLabel = (TextBlock)GetVisualChildByName(appBarButton, "TextLabel");

                Verify.AreEqual(18.0, textLabel.FontSize);
                Verify.AreEqual((Visibility)root.Resources["AppBarButtonHasFlyoutChevronVisibility"], subItemChevronPanel.Visibility);

                Verify.AreEqual((string)root.Resources["AppBarButtonFlyoutGlyph"], subItemChevron.Glyph);
                Verify.AreEqual((double)root.Resources["AppBarButtonSubItemChevronFontSize"], subItemChevron.FontSize);
                Verify.AreEqual(((SolidColorBrush)root.Resources["AppBarButtonSubItemChevronForeground"]).Color, ((SolidColorBrush)subItemChevron.Foreground).Color);
                Verify.AreEqual((Thickness)root.Resources["AppBarButtonSubItemChevronMargin"], subItemChevron.Margin);

                Verify.AreEqual((string)root.Resources["AppBarButtonOverflowFlyoutGlyph"], overflowSubItemChevron.Glyph);
                Verify.AreEqual((double)root.Resources["AppBarButtonSecondarySubItemChevronFontSize"], overflowSubItemChevron.FontSize);
                Verify.AreEqual(((SolidColorBrush)root.Resources["AppBarButtonSubItemChevronForeground"]).Color, ((SolidColorBrush)overflowSubItemChevron.Foreground).Color);
                Verify.AreEqual((Thickness)root.Resources["AppBarButtonSecondarySubItemChevronMargin"], overflowSubItemChevron.Margin);
            });
        }

        [TestMethod]
        public void VerifyAppBarButtonChevronMarginsDoNotCollide()
        {
            StackPanel root = null;
            ManualResetEvent rootLoadedEvent = new ManualResetEvent(false);
            CommandBar commandBar = null;
            ManualResetEvent commandBarSizeChangedEvent = new ManualResetEvent(false);
            AppBarButton appBarButton = null;

            RunOnUIThread.Execute(() =>
            {
                root = (StackPanel)XamlReader.Load(
                    @"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' 
                        xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'> 
                            <StackPanel.Resources>
                                <Visibility x:Key='AppBarButtonHasFlyoutChevronVisibility'>Visible</Visibility>
                                <x:String x:Key='AppBarButtonFlyoutGlyph'>&#xE972;</x:String>
                                <Thickness x:Key='AppBarButtonSubItemChevronMargin'>-22,20,12,0</Thickness>
                                <Thickness x:Key='AppBarButtonSubItemChevronLabelOnRightMargin'>-6,20,12,0</Thickness>
                                <MenuFlyout x:Key='MenuFlyout' Placement='Bottom'>
                                    <MenuFlyoutItem Text='Item 1'/>
                                    <MenuFlyoutItem Text='Item 2'/>
                                    <MenuFlyoutItem Text='Item 3'/>
                                </MenuFlyout>
                            </StackPanel.Resources>
                            <CommandBar x:Name='CommandBar' DefaultLabelPosition='Right'>
                                <AppBarButton Label='Add' Icon='Add' Flyout='{StaticResource MenuFlyout}'/>
                                <AppBarSeparator />
                                <AppBarButton x:Name='LastAppBarButton' Label='Add' Icon='Add' Flyout='{StaticResource MenuFlyout}'/>
                                <AppBarSeparator />
                                <CommandBar.SecondaryCommands>
                                    <AppBarButton Icon='Add' Label='Add' />
                                </CommandBar.SecondaryCommands>
                            </CommandBar>
                      </StackPanel>");

                root.Loaded += (sender, args) => { rootLoadedEvent.Set(); };
                commandBar = (CommandBar)root.FindName("CommandBar");
                commandBar.SizeChanged += (sender, args) => { commandBarSizeChangedEvent.Set(); };
                appBarButton = (AppBarButton)root.FindName("LastAppBarButton");

                Content = root;
                Content.UpdateLayout();
            });

            rootLoadedEvent.WaitOne();
            IdleSynchronizer.Wait();

            FontIcon subItemChevron = null;

            RunOnUIThread.Execute(() =>
            {
                subItemChevron = (FontIcon)GetVisualChildByName(appBarButton, "SubItemChevron");

                Verify.AreEqual((Thickness)root.Resources["AppBarButtonSubItemChevronLabelOnRightMargin"], subItemChevron.Margin);

                commandBarSizeChangedEvent.Reset();
                commandBar.Width = 0;
            });

            commandBarSizeChangedEvent.WaitOne();
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                commandBarSizeChangedEvent.Reset();
                commandBar.Width = double.NaN;
            });

            commandBarSizeChangedEvent.WaitOne();
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual((Thickness)root.Resources["AppBarButtonSubItemChevronLabelOnRightMargin"], subItemChevron.Margin);
            });
        }

        [TestMethod]
        public void VerifyRadioMenuFlyoutItemCheckStatesUseSetters()
        {
            Button hostButton = null;
            MenuFlyout plainFlyout = null;
            MenuFlyout iconFlyout = null;
            RadioMenuFlyoutItem plainItem1 = null;
            RadioMenuFlyoutItem plainItem2 = null;
            RadioMenuFlyoutItem iconItem1 = null;
            RadioMenuFlyoutItem iconItem2 = null;
            using var plainOpenedEvent = new ManualResetEvent(false);
            using var iconOpenedEvent = new ManualResetEvent(false);
            EventHandler<object> plainOpenedHandler = (s, e) => plainOpenedEvent.Set();
            EventHandler<object> iconOpenedHandler = (s, e) => iconOpenedEvent.Set();

            RunOnUIThread.Execute(() =>
            {
                hostButton = new Button { Content = "Open" };

                plainItem1 = new RadioMenuFlyoutItem { Text = "Plain 1", GroupName = "VerifyCheckStatesPlainGroup", IsChecked = true };
                plainItem2 = new RadioMenuFlyoutItem { Text = "Plain 2", GroupName = "VerifyCheckStatesPlainGroup" };
                plainFlyout = new MenuFlyout();
                plainFlyout.Opened += plainOpenedHandler;
                plainFlyout.Items.Add(plainItem1);
                plainFlyout.Items.Add(plainItem2);

                iconItem1 = new RadioMenuFlyoutItem { Text = "Icon 1", GroupName = "VerifyCheckStatesIconGroup", Icon = new SymbolIcon(Symbol.Home), IsChecked = true };
                iconItem2 = new RadioMenuFlyoutItem { Text = "Icon 2", GroupName = "VerifyCheckStatesIconGroup", Icon = new SymbolIcon(Symbol.Setting) };
                iconFlyout = new MenuFlyout();
                iconFlyout.Opened += iconOpenedHandler;
                iconFlyout.Items.Add(iconItem1);
                iconFlyout.Items.Add(iconItem2);

                Content = hostButton;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            VisualStateGroup GetCheckStatesGroup(RadioMenuFlyoutItem item)
            {
                var layoutRoot = GetVisualChildByName(item, "LayoutRoot");
                Verify.IsNotNull(layoutRoot, "LayoutRoot should exist in RadioMenuFlyoutItem template.");
                var group = VisualStateManager.GetVisualStateGroups(layoutRoot).FirstOrDefault(g => g.Name == "CheckStates");
                Verify.IsNotNull(group, "CheckStates VisualStateGroup should exist.");
                return group;
            }

            void VerifyItemVisualState(RadioMenuFlyoutItem item, string expectedState, double expectedCheckOpacity, Visibility expectedIconVisibility)
            {
                var group = GetCheckStatesGroup(item);
                Verify.AreEqual(expectedState, group.CurrentState?.Name, $"Unexpected CheckStates state for '{item.Text}'.");
                var checkGlyph = GetVisualChildByName(item, "CheckGlyph");
                var iconRoot = GetVisualChildByName(item, "IconRoot");
                Verify.IsNotNull(checkGlyph, "CheckGlyph should exist.");
                Verify.IsNotNull(iconRoot, "IconRoot should exist.");
                Verify.AreEqual(expectedCheckOpacity, checkGlyph.Opacity, $"Unexpected CheckGlyph.Opacity for '{item.Text}'.");
                Verify.AreEqual(expectedIconVisibility, iconRoot.Visibility, $"Unexpected IconRoot.Visibility for '{item.Text}'.");
            }

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    plainFlyout.ShowAt(hostButton);
                });

                Verify.IsTrue(plainOpenedEvent.WaitOne(TimeSpan.FromSeconds(10)), "Plain MenuFlyout should open.");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    // Verify Checked and CheckedWithIcon states use VisualState.Setters instead of a zero-duration Storyboard.
                    var checkStates = GetCheckStatesGroup(plainItem1);
                    var checkedState = checkStates.States.FirstOrDefault(s => s.Name == "Checked");
                    var checkedWithIconState = checkStates.States.FirstOrDefault(s => s.Name == "CheckedWithIcon");
                    Verify.IsNotNull(checkedState, "Checked state should exist.");
                    Verify.IsNotNull(checkedWithIconState, "CheckedWithIcon state should exist.");
                    Verify.IsNull(checkedState.Storyboard, "Checked state should not use a Storyboard.");
                    Verify.IsGreaterThan(checkedState.Setters.Count, 0, "Checked state should use VisualState.Setters.");
                    Verify.IsNull(checkedWithIconState.Storyboard, "CheckedWithIcon state should not use a Storyboard.");
                    Verify.IsGreaterThan(checkedWithIconState.Setters.Count, 2, "CheckedWithIcon state should include CheckGlyph.Opacity in VisualState.Setters.");

                    VerifyItemVisualState(plainItem1, "Checked", 1.0, Visibility.Collapsed);
                    VerifyItemVisualState(plainItem2, "Unchecked", 0.0, Visibility.Collapsed);

                    plainItem2.IsChecked = true;
                    VerifyItemVisualState(plainItem1, "Unchecked", 0.0, Visibility.Collapsed);
                    VerifyItemVisualState(plainItem2, "Checked", 1.0, Visibility.Collapsed);

                    plainItem1.IsChecked = true;
                    VerifyItemVisualState(plainItem1, "Checked", 1.0, Visibility.Collapsed);
                    VerifyItemVisualState(plainItem2, "Unchecked", 0.0, Visibility.Collapsed);

                    plainFlyout.Hide();
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    iconFlyout.ShowAt(hostButton);
                });

                Verify.IsTrue(iconOpenedEvent.WaitOne(TimeSpan.FromSeconds(10)), "Icon MenuFlyout should open.");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    VerifyItemVisualState(iconItem1, "CheckedWithIcon", 1.0, Visibility.Visible);
                    VerifyItemVisualState(iconItem2, "UncheckedWithIcon", 0.0, Visibility.Visible);

                    iconItem2.IsChecked = true;
                    VerifyItemVisualState(iconItem1, "UncheckedWithIcon", 0.0, Visibility.Visible);
                    VerifyItemVisualState(iconItem2, "CheckedWithIcon", 1.0, Visibility.Visible);

                    iconItem1.IsChecked = true;
                    VerifyItemVisualState(iconItem1, "CheckedWithIcon", 1.0, Visibility.Visible);
                    VerifyItemVisualState(iconItem2, "UncheckedWithIcon", 0.0, Visibility.Visible);

                    iconFlyout.Hide();
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (plainFlyout != null)
                    {
                        plainFlyout.Opened -= plainOpenedHandler;
                        plainFlyout.Hide();
                    }
                    if (iconFlyout != null)
                    {
                        iconFlyout.Opened -= iconOpenedHandler;
                        iconFlyout.Hide();
                    }
                });
                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        public void VerifyDatePickerRepeatedUpdatesAndFormatterCaching()
        {
            RunOnUIThread.Execute(() =>
            {
                var datePicker = new DatePicker
                {
                    Header = "Appointment"
                };

                Content = datePicker;
                Content.UpdateLayout();

                var flyoutButton = (Button)GetVisualChildByName(datePicker, "FlyoutButton");
                var dayTextBlock = (TextBlock)GetVisualChildByName(datePicker, "DayTextBlock");
                var monthTextBlock = (TextBlock)GetVisualChildByName(datePicker, "MonthTextBlock");
                var yearTextBlock = (TextBlock)GetVisualChildByName(datePicker, "YearTextBlock");

                Verify.IsNotNull(flyoutButton);
                Verify.IsNotNull(dayTextBlock);
                Verify.IsNotNull(monthTextBlock);
                Verify.IsNotNull(yearTextBlock);

                string FormatDate(DateTimeOffset value, string format, string calendarId)
                {
                    var baseFormatter = new global::Windows.Globalization.DateTimeFormatting.DateTimeFormatter(format);
                    var formatter = new global::Windows.Globalization.DateTimeFormatting.DateTimeFormatter(
                        format,
                        baseFormatter.Languages,
                        baseFormatter.GeographicRegion,
                        calendarId,
                        baseFormatter.Clock);
                    return formatter.Format(value);
                }

                void VerifyFormattedDate(DateTimeOffset expectedDate, string dayFormat, string monthFormat, string yearFormat, string calendarId)
                {
                    Verify.AreEqual(FormatDate(expectedDate, dayFormat, calendarId), dayTextBlock.Text);
                    Verify.AreEqual(FormatDate(expectedDate, monthFormat, calendarId), monthTextBlock.Text);
                    Verify.AreEqual(FormatDate(expectedDate, yearFormat, calendarId), yearTextBlock.Text);

                    var expectedAutoDate = FormatDate(expectedDate, "day month.full year", calendarId);
                    var automationName = Microsoft.UI.Xaml.Automation.AutomationProperties.GetName(flyoutButton);
                    Verify.IsTrue(
                        automationName.Contains(expectedAutoDate),
                        $"Expected automation name '{automationName}' to contain '{expectedAutoDate}'.");
                }

                // Repeated SelectedDate updates across days, months, and years exercise cached formatters.
                var d1 = new DateTimeOffset(new DateTime(2024, 3, 15, 12, 0, 0));
                var d2 = new DateTimeOffset(new DateTime(2024, 3, 22, 12, 0, 0));
                var d3 = new DateTimeOffset(new DateTime(2025, 11, 4, 12, 0, 0));

                datePicker.SelectedDate = d1;
                VerifyFormattedDate(d1, "day", "{month.full}", "year.full", global::Windows.Globalization.CalendarIdentifiers.Gregorian);

                datePicker.SelectedDate = d2;
                VerifyFormattedDate(d2, "day", "{month.full}", "year.full", global::Windows.Globalization.CalendarIdentifiers.Gregorian);

                datePicker.SelectedDate = d3;
                VerifyFormattedDate(d3, "day", "{month.full}", "year.full", global::Windows.Globalization.CalendarIdentifiers.Gregorian);

                // Changing format strings must invalidate each cached formatter independently.
                datePicker.DayFormat = "{day.integer(2)}";
                datePicker.MonthFormat = "{month.abbreviated}";
                datePicker.YearFormat = "{year.abbreviated(2)}";
                VerifyFormattedDate(d3, "{day.integer(2)}", "{month.abbreviated}", "{year.abbreviated(2)}", global::Windows.Globalization.CalendarIdentifiers.Gregorian);

                datePicker.SelectedDate = d1;
                VerifyFormattedDate(d1, "{day.integer(2)}", "{month.abbreviated}", "{year.abbreviated(2)}", global::Windows.Globalization.CalendarIdentifiers.Gregorian);

                // Changing CalendarIdentifier must invalidate all cached formatters including the automation-name formatter.
                datePicker.CalendarIdentifier = global::Windows.Globalization.CalendarIdentifiers.Japanese;
                VerifyFormattedDate(d1, "{day.integer(2)}", "{month.abbreviated}", "{year.abbreviated(2)}", global::Windows.Globalization.CalendarIdentifiers.Japanese);

                datePicker.SelectedDate = d3;
                VerifyFormattedDate(d3, "{day.integer(2)}", "{month.abbreviated}", "{year.abbreviated(2)}", global::Windows.Globalization.CalendarIdentifiers.Japanese);

                datePicker.CalendarIdentifier = global::Windows.Globalization.CalendarIdentifiers.Gregorian;
                VerifyFormattedDate(d3, "{day.integer(2)}", "{month.abbreviated}", "{year.abbreviated(2)}", global::Windows.Globalization.CalendarIdentifiers.Gregorian);

                // Clearing SelectedDate restores placeholders; setting Date directly propagates back.
                var previousAutoDate = FormatDate(d3, "day month.full year", global::Windows.Globalization.CalendarIdentifiers.Gregorian);
                datePicker.SelectedDate = null;
                Verify.IsFalse(Microsoft.UI.Xaml.Automation.AutomationProperties.GetName(flyoutButton).Contains(previousAutoDate));

                datePicker.Date = d2;
                Verify.AreEqual(d2, datePicker.SelectedDate);
                VerifyFormattedDate(d2, "{day.integer(2)}", "{month.abbreviated}", "{year.abbreviated(2)}", global::Windows.Globalization.CalendarIdentifiers.Gregorian);

                // Updating Header or AutomationProperties.Name inside SelectedDateChanged must still refresh the button's accessible label.
                datePicker.SelectedDateChanged += (s, e) =>
                {
                    datePicker.Header = "UpdatedAppointment";
                    Microsoft.UI.Xaml.Automation.AutomationProperties.SetName(datePicker, "HandlerDateLabel");
                };
                datePicker.SelectedDate = d1;
                var handlerDateAutoName = Microsoft.UI.Xaml.Automation.AutomationProperties.GetName(flyoutButton);
                Verify.IsTrue(
                    handlerDateAutoName.Contains("HandlerDateLabel"),
                    $"Expected automation name '{handlerDateAutoName}' to contain 'HandlerDateLabel'.");

                // Legacy FlyoutButton-only template still uses the cached shortdate formatter and invalidates on CalendarIdentifier change.
                var legacyTemplate = (ControlTemplate)XamlReader.Load(
                    @"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                       xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                                       TargetType='DatePicker'>
                        <Button x:Name='FlyoutButton' />
                    </ControlTemplate>");
                var legacyPicker = new DatePicker
                {
                    Template = legacyTemplate,
                    SelectedDate = d1
                };
                Content = legacyPicker;
                Content.UpdateLayout();

                var legacyButton = (Button)GetVisualChildByName(legacyPicker, "FlyoutButton");
                Verify.IsNotNull(legacyButton);
                Verify.AreEqual(FormatDate(d1, "shortdate", global::Windows.Globalization.CalendarIdentifiers.Gregorian), legacyButton.Content as string);

                legacyPicker.SelectedDate = d3;
                Verify.AreEqual(FormatDate(d3, "shortdate", global::Windows.Globalization.CalendarIdentifiers.Gregorian), legacyButton.Content as string);

                legacyPicker.CalendarIdentifier = global::Windows.Globalization.CalendarIdentifiers.Japanese;
                Verify.AreEqual(FormatDate(d3, "shortdate", global::Windows.Globalization.CalendarIdentifiers.Japanese), legacyButton.Content as string);

                // Templating off-tree and moving through Loaded/Unloaded/Loaded cycles keeps updates working cleanly.
                var offTreePicker = new DatePicker { SelectedDate = d1 };
                offTreePicker.ApplyTemplate();
                Content = offTreePicker;
                Content.UpdateLayout();
                Content = null;
                Content = offTreePicker;
                Content.UpdateLayout();
                offTreePicker.SelectedDate = d2;
                var offTreeDay = (TextBlock)GetVisualChildByName(offTreePicker, "DayTextBlock");
                Verify.IsNotNull(offTreeDay);
                Verify.AreEqual(FormatDate(d2, "day", global::Windows.Globalization.CalendarIdentifiers.Gregorian), offTreeDay.Text);
            });
        }

        [TestMethod]
        public void VerifyTimePickerRepeatedUpdatesAndFormatterCaching()
        {
            RunOnUIThread.Execute(() =>
            {
                var timePicker = new TimePicker
                {
                    Header = "Alarm",
                    ClockIdentifier = global::Windows.Globalization.ClockIdentifiers.TwelveHour
                };

                Content = timePicker;
                Content.UpdateLayout();

                var flyoutButton = (Button)GetVisualChildByName(timePicker, "FlyoutButton");
                var hourTextBlock = (TextBlock)GetVisualChildByName(timePicker, "HourTextBlock");
                var minuteTextBlock = (TextBlock)GetVisualChildByName(timePicker, "MinuteTextBlock");
                var periodTextBlock = (TextBlock)GetVisualChildByName(timePicker, "PeriodTextBlock");

                Verify.IsNotNull(flyoutButton);
                Verify.IsNotNull(hourTextBlock);
                Verify.IsNotNull(minuteTextBlock);
                Verify.IsNotNull(periodTextBlock);

                string FormatTime(TimeSpan time, string format, string clockId)
                {
                    var cal = new global::Windows.Globalization.Calendar();
                    cal.ChangeCalendarSystem(global::Windows.Globalization.CalendarIdentifiers.Gregorian);
                    cal.ChangeClock(clockId);
                    cal.Year = 2011;
                    cal.Month = 7;
                    cal.Day = 21;
                    if (clockId == global::Windows.Globalization.ClockIdentifiers.TwelveHour)
                    {
                        cal.Period = cal.FirstPeriodInThisDay;
                        cal.Hour = 12;
                    }
                    else
                    {
                        cal.Hour = 0;
                    }
                    cal.Minute = 0;
                    cal.Second = 0;
                    cal.Nanosecond = 0;
                    cal.AddMinutes((int)time.TotalMinutes);

                    var baseFormatter = new global::Windows.Globalization.DateTimeFormatting.DateTimeFormatter(format);
                    var formatter = new global::Windows.Globalization.DateTimeFormatting.DateTimeFormatter(
                        format,
                        baseFormatter.Languages,
                        baseFormatter.GeographicRegion,
                        baseFormatter.Calendar,
                        clockId);
                    return formatter.Format(cal.GetDateTime());
                }

                void VerifyFormattedTime(TimeSpan expectedTime, string clockId)
                {
                    Verify.AreEqual(FormatTime(expectedTime, "{hour.integer(1)}", clockId), hourTextBlock.Text);
                    Verify.AreEqual(FormatTime(expectedTime, "{minute.integer(2)}", clockId), minuteTextBlock.Text);
                    if (clockId == global::Windows.Globalization.ClockIdentifiers.TwelveHour)
                    {
                        Verify.AreEqual(FormatTime(expectedTime, "{period.abbreviated(2)}", clockId), periodTextBlock.Text);
                    }

                    var expectedAutoTime = FormatTime(expectedTime, "shorttime", clockId);
                    var automationName = Microsoft.UI.Xaml.Automation.AutomationProperties.GetName(flyoutButton);
                    Verify.IsTrue(
                        automationName.Contains(expectedAutoTime),
                        $"Expected automation name '{automationName}' to contain '{expectedAutoTime}'.");
                }

                var t1 = new TimeSpan(9, 5, 0);
                var t2 = new TimeSpan(14, 30, 0);
                var t3 = new TimeSpan(21, 45, 0);

                timePicker.SelectedTime = t1;
                VerifyFormattedTime(t1, global::Windows.Globalization.ClockIdentifiers.TwelveHour);

                timePicker.SelectedTime = t2;
                VerifyFormattedTime(t2, global::Windows.Globalization.ClockIdentifiers.TwelveHour);

                timePicker.SelectedTime = t3;
                VerifyFormattedTime(t3, global::Windows.Globalization.ClockIdentifiers.TwelveHour);

                // Switching ClockIdentifier must invalidate cached hour/minute/period/shorttime formatters.
                timePicker.ClockIdentifier = global::Windows.Globalization.ClockIdentifiers.TwentyFourHour;
                VerifyFormattedTime(t3, global::Windows.Globalization.ClockIdentifiers.TwentyFourHour);

                timePicker.SelectedTime = t1;
                VerifyFormattedTime(t1, global::Windows.Globalization.ClockIdentifiers.TwentyFourHour);

                timePicker.ClockIdentifier = global::Windows.Globalization.ClockIdentifiers.TwelveHour;
                VerifyFormattedTime(t1, global::Windows.Globalization.ClockIdentifiers.TwelveHour);

                // Clearing SelectedTime and setting Time directly both update content and automation name.
                var previousAutoTime = FormatTime(t1, "shorttime", global::Windows.Globalization.ClockIdentifiers.TwelveHour);
                timePicker.SelectedTime = null;
                Verify.IsFalse(Microsoft.UI.Xaml.Automation.AutomationProperties.GetName(flyoutButton).Contains(previousAutoTime));

                timePicker.Time = t2;
                Verify.AreEqual(t2, timePicker.SelectedTime);
                VerifyFormattedTime(t2, global::Windows.Globalization.ClockIdentifiers.TwelveHour);

                // MinuteIncrement coercion rounds Time and updates SelectedTime and display accurately.
                timePicker.MinuteIncrement = 15;
                timePicker.Time = new TimeSpan(14, 37, 0);
                var expectedCoerced = new TimeSpan(14, 30, 0);
                Verify.AreEqual(expectedCoerced, timePicker.Time);
                Verify.AreEqual(expectedCoerced, timePicker.SelectedTime);
                VerifyFormattedTime(expectedCoerced, global::Windows.Globalization.ClockIdentifiers.TwelveHour);

                // Updating Header or AutomationProperties.Name inside SelectedTimeChanged must still refresh the button's accessible label.
                timePicker.MinuteIncrement = 1;
                timePicker.SelectedTimeChanged += (s, e) =>
                {
                    timePicker.Header = "UpdatedAlarm";
                    Microsoft.UI.Xaml.Automation.AutomationProperties.SetName(timePicker, "HandlerTimeLabel");
                };
                timePicker.SelectedTime = t3;
                var handlerTimeAutoName = Microsoft.UI.Xaml.Automation.AutomationProperties.GetName(flyoutButton);
                Verify.IsTrue(
                    handlerTimeAutoName.Contains("HandlerTimeLabel"),
                    $"Expected automation name '{handlerTimeAutoName}' to contain 'HandlerTimeLabel'.");

                // Legacy FlyoutButton-only template still uses cached GetTimeFormatter and invalidates on ClockIdentifier change.
                var legacyTemplate = (ControlTemplate)XamlReader.Load(
                    @"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                       xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                                       TargetType='TimePicker'>
                        <Button x:Name='FlyoutButton' />
                    </ControlTemplate>");
                var legacyPicker = new TimePicker
                {
                    Template = legacyTemplate,
                    ClockIdentifier = global::Windows.Globalization.ClockIdentifiers.TwelveHour,
                    SelectedTime = t2
                };
                Content = legacyPicker;
                Content.UpdateLayout();

                var legacyButton = (Button)GetVisualChildByName(legacyPicker, "FlyoutButton");
                Verify.IsNotNull(legacyButton);
                Verify.AreEqual(FormatTime(t2, "shorttime", global::Windows.Globalization.ClockIdentifiers.TwelveHour), legacyButton.Content as string);

                legacyPicker.ClockIdentifier = global::Windows.Globalization.ClockIdentifiers.TwentyFourHour;
                Verify.AreEqual(FormatTime(t2, "shorttime", global::Windows.Globalization.ClockIdentifiers.TwentyFourHour), legacyButton.Content as string);

                // Unload and reload cycle must cleanly detach and reattach activation handling.
                Content = null;
                Content = legacyPicker;
                Content.UpdateLayout();
                legacyPicker.SelectedTime = t1;
                Verify.AreEqual(FormatTime(t1, "shorttime", global::Windows.Globalization.ClockIdentifiers.TwentyFourHour), legacyButton.Content as string);
            });
        }

        private string XamlStringForControl(string controlName)
        {
            return $@"<Grid Width='400' Height='400' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'> 
                          <{controlName} />
                   </Grid>";
        }

        private FrameworkElement GetVisualChildByName(DependencyObject root, string name)
        {
            if (root is FrameworkElement element && element.Name == name)
            {
                return element;
            }

            int childCount = VisualTreeHelper.GetChildrenCount(root);

            for (int i = 0; i < childCount; i++)
            {
                FrameworkElement visualChild = GetVisualChildByName(VisualTreeHelper.GetChild(root, i), name);

                if (visualChild != null)
                {
                    return visualChild;
                }
            }

            return null;
        }
    }

    class ControlVisualTreeTestFilter : VisualTreeDumper.DefaultFilter
    {
        public override bool ShouldVisitProperty(string propertyName)
        {
            return base.ShouldVisitProperty(propertyName) && !propertyName.Contains("RenderSize");
        }
    }

    [TestClass]
    public class CommonStylesVisualTreeTestSamples
    {
        [TestMethod]
        [TestProperty("TestPass:IncludeOnlyOn", "Desktop")] // The default theme is different on OneCore, leading to a test failure.
        [TestProperty("TestPass:MaxOSVer", "22621")] // This test is currently failing on 23h2, hence stop at 22h2 which is 22621.
        public void VerifyVisualTreeForAppBarAndAppBarToggleButton()
        {
            var xaml = @"<Grid Width='400' Height='400' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'> 
                            <StackPanel>
                                <AppBarButton Icon='Accept' Label='Accept'/>
                                <AppBarToggleButton Icon='Dislike' Label='Dislike'/>
                            </StackPanel>
                       </Grid>";
            VisualTreeTestHelper.VerifyVisualTree(xaml: xaml,
                verificationFileNamePrefix: "VerifyVisualTreeForAppBarAndAppBarToggleButton");
        }

        [TestMethod]
        public void VerifyVisualTreeExampleLoadAndVerifyForAllThemes()
        {
            var xaml = @"<Grid Width='400' Height='400' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'> 
                       </Grid>";
            VisualTreeTestHelper.VerifyVisualTree(xaml: xaml,
                verificationFileNamePrefix: "VerifyVisualTreeExampleLoadAndVerifyForAllThemes",
                theme: Theme.All);
        }

        [TestMethod]
        public void VerifyVisualTreeExampleLoadAndVerifyForDarkThemeWithCustomName()
        {
            var xaml = @"<Grid Width='400' Height='400' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'> 
                       </Grid>";
            UIElement root = VisualTreeTestHelper.SetupVisualTree(xaml);
            RunOnUIThread.Execute(() =>
            {
                (root as FrameworkElement).RequestedTheme = ElementTheme.Dark;
            });
            VisualTreeTestHelper.VerifyVisualTree(root: root,
                verificationFileNamePrefix: "VerifyVisualTreeExampleLoadAndVerifyForDarkThemeWithCustomName");
        }

        [TestMethod]
        public void VerifyVisualTreeExampleForLightTheme()
        {
            var xaml = @"<Grid Width='400' Height='400' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'> 
                       </Grid>";
            UIElement root = VisualTreeTestHelper.SetupVisualTree(xaml);
            VisualTreeTestHelper.VerifyVisualTree(root: root,
                verificationFileNamePrefix: "VerifyVisualTreeExampleForLightTheme",
                theme: Theme.Light);
        }

        [TestMethod]
        // [TestProperty("TestPass:IncludeOnlyOn", "Desktop")] // The default theme is different on OneCore, leading to a test failure.
        [TestProperty("TestPass:MaxOSVer", "22621")] // This test is currently failing on 23h2, hence stop at 22h2 which is 22621.
        public void VerifyVisualTreeExampleWithCustomerFilter()
        {
            var xaml = @"<Grid Width='400' Height='400' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'> 
                        <TextBlock Text='Abc' />
                       </Grid>";

            VisualTreeTestHelper.VerifyVisualTree(xaml: xaml,
                verificationFileNamePrefix: "VerifyVisualTreeExampleWithCustomerFilter",
                filter: new CustomizedFilter());
        }

        [TestMethod]
        // [TestProperty("TestPass:IncludeOnlyOn", "Desktop")] // The default theme is different on OneCore, leading to a test failure.
        public void VerifyVisualTreeExampleWithCustomerPropertyValueTranslator()
        {
            var xaml = @"<Grid Width='400' Height='400' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'> 
                            <TextBlock Text='Abc' />
                       </Grid>";

            VisualTreeTestHelper.VerifyVisualTree(xaml: xaml,
                verificationFileNamePrefix: "VerifyVisualTreeExampleWithCustomerPropertyValueTranslator",
                translator: new CustomizedTranslator());
        }

        class CustomizedFilter : VisualTreeDumper.IFilter
        {

            private static readonly string[] _propertyNamePostfixBlockList = new string[] { "Property", "Transitions", "Template", "Style", "Selector" };

            private static readonly string[] _propertyNameBlockList = new string[] { "Interactions", "ColumnDefinitions", "RowDefinitions",
            "Children", "Resources", "Transitions", "Dispatcher", "TemplateSettings", "ContentTemplate", "ContentTransitions",
            "ContentTemplateSelector", "Content", "ContentTemplateRoot", "XYFocusUp", "XYFocusRight", "XYFocusLeft", "Parent",
            "Triggers", "RequestedTheme", "XamlRoot", "IsLoaded", "BaseUri", "Resources"};

            private static readonly Dictionary<string, string> _knownPropertyValueDict = new Dictionary<string, string> {
                {"Padding", "0,0,0,0"},
                {"IsTabStop", "False" },
                {"IsEnabled", "True"},
                {"IsLoaded", "True" },
                {"HorizontalContentAlignment", "Center" },
                {"FontSize", "14" },
                {"TabIndex", "2147483647" },
                {"AllowFocusWhenDisabled", "False" },
                {"CharacterSpacing", "0" },
                {"BorderThickness", "0,0,0,0"},
                {"FocusState", "Unfocused"},
                {"IsTextScaleFactorEnabled", "True" },
                {"UseSystemFocusVisuals","False" },
                {"RequiresPointer","Never" },
                {"IsFocusEngagementEnabled","False" },
                {"IsFocusEngaged","False" },
                {"ElementSoundMode","Default" },
                {"CornerRadius","0,0,0,0" },
                {"BackgroundSizing","InnerBorderEdge" },
                {"Width","NaN" },
                {"Name","" },
                {"MinWidth","0" },
                {"MinHeight","0" },
                {"MaxWidth","∞" },
                {"MaxHeight","∞" },
                {"Margin","0,0,0,0" },
                {"Language","en-US" },
                {"HorizontalAlignment","Stretch" },
                {"Height","NaN" },
                {"FlowDirection","LeftToRight" },
                {"RequestedTheme","Default" },
                {"FocusVisualSecondaryThickness","1,1,1,1" },
                {"FocusVisualPrimaryThickness","2,2,2,2" },
                {"FocusVisualMargin","0,0,0,0" },
                {"AllowFocusOnInteraction","True" },
                {"Visibility","Visible" },
                {"UseLayoutRounding","True" },
                {"RenderTransformOrigin","0,0" },
                {"AllowDrop","False" },
                {"Opacity","1" },
                {"ManipulationMode","System" },
                {"IsTapEnabled","True" },
                {"IsRightTapEnabled","True" },
                {"IsHoldingEnabled","True" },
                {"IsHitTestVisible","True" },
                {"IsDoubleTapEnabled","True" },
                {"CanDrag","False" },
                {"IsAccessKeyScope","False" },
                {"ExitDisplayModeOnAccessKeyInvoked","True" },
                {"AccessKey","" },
                {"KeyTipHorizontalOffset","0" },
                {"XYFocusRightNavigationStrategy","Auto" },
                {"HighContrastAdjustment","Application" },
                {"TabFocusNavigation","Local" },
                {"XYFocusUpNavigationStrategy","Auto" },
                {"XYFocusLeftNavigationStrategy","Auto" },
                {"XYFocusKeyboardNavigation","Auto" },
                {"XYFocusDownNavigationStrategy","Auto" },
                {"KeyboardAcceleratorPlacementMode","Auto" },
                {"CanBeScrollAnchor","False" },
                {"Translation","<0, 0, 0>" },
                {"Scale","<1, 1, 1>" },
                {"RotationAxis","<0, 0, 1>" },
                {"CenterPoint","<0, 0, 0>" },
                {"Rotation","0" },
                {"TransformMatrix","{ {M11:1 M12:0 M13:0 M14:0} {M21:0 M22:1 M23:0 M24:0} {M31:0 M32:0 M33:1 M34:0} {M41:0 M42:0 M43:0 M44:1} }"},
            };

            public bool ShouldVisitPropertyValuePair(string propertyName, string value)
            {
                string v = _knownPropertyValueDict.ContainsKey(propertyName) ? _knownPropertyValueDict[propertyName] : VisualTreeDumper.ValueNULL;
                return !(v.Equals(value) || (!string.IsNullOrEmpty(value) && value.StartsWith("Exception")));
            }

            public bool ShouldVisitElement(string elementName)
            {
                return true;
            }

            public bool ShouldVisitProperty(string propertyName)
            {
                return (_propertyNamePostfixBlockList.Where(item => propertyName.EndsWith(item)).Count()) == 0 &&
                    !_propertyNameBlockList.Contains(propertyName);
            }
        }

        class CustomizedTranslator : VisualTreeDumper.DefaultPropertyValueTranslator // Add prefix MyValue to all Value
        {
            public override string PropertyValueToString(string propertyName, object value)
            {
                return "MyValue" + base.PropertyValueToString(propertyName, value);
            }
        }
    }
}