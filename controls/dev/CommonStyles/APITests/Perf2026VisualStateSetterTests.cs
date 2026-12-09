// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Animation;
using MUXControls.TestAppUtils;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Linq;
using WEX.TestExecution;
using WEX.TestExecution.Markup;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public class Perf2026VisualStateSetterTests : ApiTestBase
    {
        private enum Family
        {
            ToggleSwitch, TextBox, PasswordBox, SuggestDelete, SuggestQuery,
            NumberBox, ListPickerItem, ItemContainer, MediaTransportControls, Thumb
        }

        private sealed class PropertyCheck
        {
            public string Part;
            public DependencyProperty Property;
            public Func<ElementTheme, double> Value;
            public bool RequiresSetter = true;
        }

        private sealed class StateCheck
        {
            public string Name;
            public bool Converted;
            public PropertyCheck[] Properties;
        }

        private static PropertyCheck Opacity(string part, double value = 1, bool requiresSetter = true) =>
            new PropertyCheck { Part = part, Property = UIElement.OpacityProperty, Value = _ => value, RequiresSetter = requiresSetter };

        private static StateCheck State(string name, bool converted, params PropertyCheck[] properties) =>
            new StateCheck { Name = name, Converted = converted, Properties = properties };

        [TestMethod]
        public void VerifyPerf2026ToggleSwitchSetters() => VerifySetters(VerifyFamily(Family.ToggleSwitch));

        [TestMethod]
        public void VerifyPerf2026TextBoxSetters() => VerifySetters(VerifyFamily(Family.TextBox));

        [TestMethod]
        public void VerifyPerf2026PasswordBoxSetters() => VerifySetters(VerifyFamily(Family.PasswordBox));

        [TestMethod]
        public void VerifyPerf2026AutoSuggestBoxSetters() =>
            VerifySetters(VerifyFamily(Family.SuggestDelete), VerifyFamily(Family.SuggestQuery));

        [TestMethod]
        public void VerifyPerf2026NumberBoxSetters() => VerifySetters(VerifyFamily(Family.NumberBox));

        [TestMethod]
        public void VerifyPerf2026ListPickerItemSetters() => VerifySetters(VerifyFamily(Family.ListPickerItem));

        [TestMethod]
        public void VerifyPerf2026ItemContainerSetters() => VerifySetters(VerifyFamily(Family.ItemContainer));

        [TestMethod]
        public void VerifyPerf2026MediaTransportControlsSetters() => VerifySetters(VerifyFamily(Family.MediaTransportControls));

        [TestMethod]
        public void VerifyPerf2026ThumbSetters() => VerifySetters(VerifyFamily(Family.Thumb));

        private static void VerifySetters(params IEnumerable<string>[] results)
        {
            var missingSetters = results.SelectMany(result => result).ToArray();
            Verify.AreEqual(0, missingSetters.Length,
                "Properties must use setters instead of animations: " + string.Join(", ", missingSetters));
        }

        private List<string> VerifyFamily(Family family)
        {
            var missingSetters = new List<string>();
            Grid root = null;
            Control target = null;
            StateCheck[] states = null;
            StateCheck heldState = null;
            RunOnUIThread.Execute(() =>
            {
                root = new Grid { RequestedTheme = ElementTheme.Light, Width = 600, Height = 400 };
                var owner = CreateControl(family);
                owner.IsHitTestVisible = false;
                if (family != Family.Thumb)
                {
                    var resources = new ResourceDictionary
                    {
                        Source = new Uri("ms-appx:///Microsoft.UI.Xaml/Themes/generic_perf2026.xaml")
                    };
                    resources.MergedDictionaries.Add(new ResourceDictionary
                    {
                        Source = new Uri("ms-appx:///Microsoft.UI.Xaml/Themes/themeresources_perf2026.xaml")
                    });
                    root.Resources.MergedDictionaries.Add(resources);
                    OverrideThemeValues(resources);
                    string key = StyleKey(family);
                    owner.Style = (Style)resources[key != null ? key : (object)owner.GetType()];
                }
                // Standalone Thumb uses the normal core default-template lookup.
                // ApiTestBase enables perf2026 before any controls are created.
                root.Children.Add(owner);
                Content = root;
                root.UpdateLayout();
                owner.ApplyTemplate();
                target = GetTarget(owner, family);
                target.ApplyTemplate();
                states = GetStates(family);
                heldState = family == Family.ListPickerItem ? states.Last() : null;
            });
            IdleSynchronizer.Wait();
            try
            {
                bool stateApplied = false;
                foreach (var theme in new[] { ElementTheme.Light, ElementTheme.Dark, ElementTheme.Light })
                {
                    RunOnUIThread.Execute(() => root.RequestedTheme = theme);
                    IdleSynchronizer.Wait();
                    RunOnUIThread.Execute(() =>
                    {
                        if (stateApplied && heldState != null)
                            VerifyProperties(target, heldState, theme);
                        root.FlowDirection = theme == ElementTheme.Dark ? FlowDirection.RightToLeft : FlowDirection.LeftToRight;
                        foreach (bool enabled in new[] { false, true })
                        {
                            target.IsEnabled = enabled;
                            for (int repeat = 0; repeat < 2; ++repeat)
                            {
                                foreach (var state in states)
                                {
                                    Verify.IsTrue(VisualStateManager.GoToState(target, state.Name, repeat != 0), state.Name);
                                    VerifyProperties(target, state, theme);
                                }
                            }
                        }
                        if (heldState != null)
                            target.IsEnabled = false;
                    });
                    IdleSynchronizer.Wait();
                    if (heldState != null)
                    {
                        RunOnUIThread.Execute(() =>
                            Verify.IsTrue(VisualStateManager.GoToState(target, heldState.Name, false), heldState.Name));
                        IdleSynchronizer.Wait();
                        RunOnUIThread.Execute(() => VerifyProperties(target, heldState, theme));
                    }
                    stateApplied = true;
                }
                // Inspect groups after behavior checks because enumeration materializes the optimized visual states.
                RunOnUIThread.Execute(() =>
                {
                    var templateRoot = (FrameworkElement)VisualTreeHelper.GetChild(target, 0);
                    var groups = VisualStateManager.GetVisualStateGroups(templateRoot);
                    foreach (var check in states.Where(s => s.Converted))
                    {
                        var state = groups.SelectMany(group => group.States).Single(s => s.Name == check.Name);
                        // Do not resolve targets on inactive setters. GoToState verified each named part above.
                        bool hasSetters = state.Setters.Count >= check.Properties.Count(property => property.RequiresSetter);
                        foreach (var property in check.Properties.Where(property => property.RequiresSetter))
                        {
                            var part = FindPart(target, property.Part);
                            Verify.IsNotNull(part, property.Part);
                            bool hasAnimation = state.Storyboard?.Children.OfType<DoubleAnimation>().Any(animation =>
                                Storyboard.GetTargetName(animation) == property.Part &&
                                Storyboard.GetTargetProperty(animation) == "Opacity") ?? false;
                            if (!hasSetters || hasAnimation)
                                missingSetters.Add($"{family}/{check.Name}/{property.Part}");
                        }
                    }
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
                IdleSynchronizer.Wait();
            }
            return missingSetters;
        }

        private static void VerifyProperties(Control control, StateCheck state, ElementTheme theme)
        {
            foreach (var property in state.Properties)
            {
                var part = FindPart(control, property.Part);
                Verify.IsNotNull(part, property.Part);
                Verify.AreEqual(property.Value(theme), (double)part.GetValue(property.Property),
                    $"{state.Name}/{property.Part} in {theme}");
            }
        }

        private static void OverrideThemeValues(ResourceDictionary resources)
        {
            foreach (var name in new[] { "Light", "Default" })
            {
                if (!resources.ThemeDictionaries.TryGetValue(name, out var value))
                {
                    continue;
                }
                var theme = (ResourceDictionary)value;
                if (theme.ContainsKey("ListViewItemDisabledThemeOpacity"))
                    theme["ListViewItemDisabledThemeOpacity"] = name == "Light" ? 0.25 : 0.75;
            }
            foreach (var merged in resources.MergedDictionaries)
                OverrideThemeValues(merged);
        }

        private static FrameworkElement FindPart(FrameworkElement owner, string name)
        {
            if (owner.Name == name) return owner;
            if (owner.FindName(name) is FrameworkElement named) return named;
            for (int i = 0; i < VisualTreeHelper.GetChildrenCount(owner); ++i)
            {
                if (VisualTreeHelper.GetChild(owner, i) is FrameworkElement child)
                {
                    var result = FindPart(child, name);
                    if (result != null) return result;
                }
            }
            return null;
        }

        private static Control CreateControl(Family family)
        {
            switch (family)
            {
                case Family.ToggleSwitch: return new ToggleSwitch();
                case Family.TextBox: return new TextBox { Text = "Text" };
                case Family.PasswordBox: return new PasswordBox { Password = "Password" };
                case Family.SuggestDelete:
                case Family.SuggestQuery: return new AutoSuggestBox { Text = "Text", QueryIcon = new SymbolIcon(Symbol.Find) };
                case Family.NumberBox: return new NumberBox { Value = 12 };
                case Family.ListPickerItem: return new ListViewItem { Content = "Item" };
                case Family.ItemContainer: return new ItemContainer();
                case Family.MediaTransportControls: return new MediaTransportControls();
                default: return new Thumb();
            }
        }

        private static string StyleKey(Family family)
        {
            switch (family)
            {
                case Family.ToggleSwitch: return "DefaultToggleSwitchStyle";
                case Family.TextBox: return "DefaultTextBoxStyle";
                case Family.PasswordBox: return "DefaultPasswordBoxStyle";
                case Family.SuggestDelete:
                case Family.SuggestQuery: return "DefaultAutoSuggestBoxStyle";
                case Family.ListPickerItem: return "ListPickerFlyoutPresenterItemStyle";
                case Family.MediaTransportControls: return "DefaultMediaTransportControlsStyle";
                default: return null;
            }
        }

        private static Control GetTarget(Control owner, Family family)
        {
            Control text = owner;
            if (family == Family.SuggestDelete || family == Family.SuggestQuery)
                text = (Control)FindPart(owner, "TextBox");
            else if (family == Family.NumberBox)
                text = (Control)FindPart(owner, "InputBox");
            if (family == Family.TextBox || family == Family.PasswordBox ||
                family == Family.SuggestDelete || family == Family.SuggestQuery || family == Family.NumberBox)
            {
                text.ApplyTemplate();
                VisualStateManager.GoToState(text, "ButtonVisible", false);
                string part = family == Family.PasswordBox ? "RevealButton" : family == Family.SuggestQuery ? "QueryButton" : "DeleteButton";
                var button = (Control)FindPart(text, part);
                Verify.IsNotNull(button, part);
                button.Visibility = Visibility.Visible;
                return button;
            }
            return owner;
        }

        private static StateCheck[] GetStates(Family family)
        {
            switch (family)
            {
                case Family.ToggleSwitch:
                    return new[] {
                        State("OffContent", true, Opacity("OffContentPresenter"), Opacity("OnContentPresenter", 0, false)),
                        State("OnContent", true, Opacity("OnContentPresenter"), Opacity("OffContentPresenter", 0, false)) };
                case Family.ListPickerItem:
                    return new[] {
                        State("Normal", false, Opacity("contentPresenter")),
                        State("Unselected", false, Opacity("CheckGlyph", 0), Opacity("SelectedCheckMark", 0)),
                        State("Selected", true, Opacity("CheckGlyph"), Opacity("SelectedCheckMark")),
                        State("SelectedUnfocused", true, Opacity("CheckGlyph"), Opacity("SelectedCheckMark")),
                        State("Disabled", true, new PropertyCheck { Part = "contentPresenter", Property = UIElement.OpacityProperty,
                            Value = theme => theme == ElementTheme.Light ? 0.25 : 0.75 }) };
                case Family.ItemContainer:
                    return new[] {
                        State("UnselectedNormal", false, Opacity("PART_SelectionVisual", 0)),
                        State("SelectedNormal", true, Opacity("PART_SelectionVisual")),
                        State("SelectedPointerOver", false, Opacity("PART_SelectionVisual")),
                        State("SelectedPressed", false, Opacity("PART_SelectionVisual")),
                        State("SelectedNormal", true, Opacity("PART_SelectionVisual")) };
                case Family.MediaTransportControls:
                    return new[] {
                        State("Normal", false, Opacity("ProgressSlider"), Opacity("MediaControlsCommandBar")),
                        State("Loading", true, Opacity("ProgressSlider", 0), Opacity("MediaControlsCommandBar", 0)) };
                case Family.Thumb:
                    return new[] {
                        State("Normal", false, Opacity("Background"), Opacity("BackgroundPointerOver", 0), Opacity("BackgroundPressed", 0)),
                        State("PointerOver", true, Opacity("BackgroundPointerOver"), Opacity("Background", 0)),
                        State("Pressed", true, Opacity("BackgroundPressed"), Opacity("Background", 0)) };
                default:
                    string layout = family == Family.SuggestQuery ? "ContentPresenter" : "ButtonLayoutGrid";
                    return new[] { State("Normal", false, Opacity(layout)), State("Disabled", true, Opacity(layout, 0)) };
            }
        }
    }
}
