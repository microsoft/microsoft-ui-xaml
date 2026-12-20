// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using MUXControlsTestApp.Utilities;
using System;
using System.Linq;
using System.Threading;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // RadioMenuFlyoutItem.AreCheckStatesEnabled on MenuFlyoutSubItem: when enabled, the sub item shows the
    // "Checked" state whenever one of its RadioMenuFlyoutItems is checked, each time it is loaded.
    [TestClass]
    public class RadioMenuFlyoutItemCoverageTests : ApiTestBase
    {
        private static readonly TimeSpan FlyoutTimeout = TimeSpan.FromSeconds(10);

        // Runs a step on the UI thread. An exception thrown by the step (for example after a failed null check)
        // is reported as a test failure on the test thread instead of escaping on the UI thread and taking down
        // the test host.
        private static void RunOnUI(Action action)
        {
            Exception error = null;
            RunOnUIThread.Execute(() =>
            {
                try
                {
                    action();
                }
                catch (Exception e)
                {
                    error = e;
                }
            });
            if (error != null)
            {
                Verify.Fail("Unexpected exception on the UI thread: " + error);
            }
        }

        [TestMethod]
        [TestProperty("Description", "SetAreCheckStatesEnabled(true) makes a sub item show Checked/Unchecked depending on its RadioMenuFlyoutItems only, and the state is re-evaluated each time the menu opens.")]
        public void VerifyAreCheckStatesEnabledTracksCheckedRadioItems()
        {
            Button host = null;
            MenuFlyout flyout = null;
            MenuFlyoutSubItem withCheckedItem = null;
            MenuFlyoutSubItem withoutCheckedItem = null;
            MenuFlyoutSubItem withEarlierCheckedItem = null;
            RadioMenuFlyoutItem earlierRadio = null;
            RadioMenuFlyoutItem laterRadio = null;
            RadioMenuFlyoutItem firstRadio = null;
            RadioMenuFlyoutItem lastRadio = null;
            RadioMenuFlyoutItem otherRadio = null;
            ToggleMenuFlyoutItem checkedToggle = null;
            var opened = new AutoResetEvent(false);
            var closed = new AutoResetEvent(false);
            EventHandler<object> openedHandler = (s, e) => opened.Set();
            EventHandler<object> closedHandler = (s, e) => closed.Set();

            RunOnUI(() =>
            {
                var radioSubItemTemplate = GetRadioSubItemTemplate();

                firstRadio = new RadioMenuFlyoutItem { Text = "First", GroupName = "CheckStatesTrackGroupA" };
                lastRadio = new RadioMenuFlyoutItem { Text = "Last", GroupName = "CheckStatesTrackGroupA", IsChecked = true };
                withCheckedItem = new MenuFlyoutSubItem { Text = "With checked item", Template = radioSubItemTemplate };
                withCheckedItem.Items.Add(firstRadio);
                withCheckedItem.Items.Add(lastRadio);

                checkedToggle = new ToggleMenuFlyoutItem { Text = "Toggle", IsChecked = true };
                otherRadio = new RadioMenuFlyoutItem { Text = "Other", GroupName = "CheckStatesTrackGroupB" };
                withoutCheckedItem = new MenuFlyoutSubItem { Text = "Without checked item", Template = radioSubItemTemplate };
                withoutCheckedItem.Items.Add(new MenuFlyoutItem { Text = "Plain" });
                withoutCheckedItem.Items.Add(checkedToggle);
                withoutCheckedItem.Items.Add(otherRadio);

                // A checked radio item followed by an unchecked one: any checked radio item counts, not only the last one.
                earlierRadio = new RadioMenuFlyoutItem { Text = "Earlier", GroupName = "CheckStatesTrackGroupC", IsChecked = true };
                laterRadio = new RadioMenuFlyoutItem { Text = "Later", GroupName = "CheckStatesTrackGroupC" };
                withEarlierCheckedItem = new MenuFlyoutSubItem { Text = "With earlier checked item", Template = radioSubItemTemplate };
                withEarlierCheckedItem.Items.Add(earlierRadio);
                withEarlierCheckedItem.Items.Add(laterRadio);

                Verify.IsFalse(RadioMenuFlyoutItem.GetAreCheckStatesEnabled(withCheckedItem), "AreCheckStatesEnabled is false by default.");
                RadioMenuFlyoutItem.SetAreCheckStatesEnabled(withCheckedItem, true);
                RadioMenuFlyoutItem.SetAreCheckStatesEnabled(withoutCheckedItem, true);
                RadioMenuFlyoutItem.SetAreCheckStatesEnabled(withEarlierCheckedItem, true);
                Verify.IsTrue(RadioMenuFlyoutItem.GetAreCheckStatesEnabled(withCheckedItem), "AreCheckStatesEnabled was set.");
                Verify.IsTrue(RadioMenuFlyoutItem.GetAreCheckStatesEnabled(withoutCheckedItem), "AreCheckStatesEnabled was set on the second sub item.");

                flyout = new MenuFlyout();
                flyout.Items.Add(withCheckedItem);
                flyout.Items.Add(withoutCheckedItem);
                flyout.Items.Add(withEarlierCheckedItem);
                flyout.Opened += openedHandler;
                flyout.Closed += closedHandler;

                host = new Button { Content = "Open" };
                Content = host;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            try
            {
                OpenFlyout(flyout, host, opened);

                RunOnUI(() =>
                {
                    VerifySubItemCheckState(withCheckedItem, "Checked", 1.0, "only the last radio item is checked");
                    VerifySubItemCheckState(withoutCheckedItem, "Unchecked", 0.0, "a checked ToggleMenuFlyoutItem does not count");
                    VerifySubItemCheckState(withEarlierCheckedItem, "Checked", 1.0, "a checked radio item followed by an unchecked one");
                    Verify.IsTrue(earlierRadio.IsChecked, "The earlier radio item stays checked.");
                    Verify.IsFalse(laterRadio.IsChecked, "The later radio item stays unchecked.");
                    Verify.IsTrue(lastRadio.IsChecked, "Showing the check state does not change the radio items.");
                    Verify.IsFalse(firstRadio.IsChecked, "First radio item stays unchecked.");
                    Verify.IsFalse(otherRadio.IsChecked, "Other radio item stays unchecked.");
                    Verify.IsTrue(checkedToggle.IsChecked, "The toggle item stays checked.");

                    flyout.Hide();
                });

                Verify.IsTrue(closed.WaitOne(FlyoutTimeout), "The MenuFlyout should close.");
                IdleSynchronizer.Wait();

                RunOnUI(() =>
                {
                    lastRadio.IsChecked = false;
                    otherRadio.IsChecked = true;
                });

                OpenFlyout(flyout, host, opened);

                RunOnUI(() =>
                {
                    VerifySubItemCheckState(withCheckedItem, "Unchecked", 0.0, "after unchecking its last radio item and reopening");
                    VerifySubItemCheckState(withoutCheckedItem, "Checked", 1.0, "after checking its radio item and reopening");
                    VerifySubItemCheckState(withEarlierCheckedItem, "Checked", 1.0, "earlier radio item still checked after reopening");
                    flyout.Hide();
                });

                Verify.IsTrue(closed.WaitOne(FlyoutTimeout), "The MenuFlyout should close again.");
            }
            finally
            {
                RunOnUI(() =>
                {
                    if (flyout != null)
                    {
                        flyout.Opened -= openedHandler;
                        flyout.Closed -= closedHandler;
                        flyout.Hide();
                    }
                    Content = null;
                });
                IdleSynchronizer.Wait();
                opened.Dispose();
                closed.Dispose();
            }
        }

        [TestMethod]
        [TestProperty("Description", "RadioMenuFlyoutSubItemStyle enables check states; a local false value keeps them off; setting the property on an element that is not a MenuFlyoutSubItem is accepted and has no effect.")]
        public void VerifyRadioSubItemStyleEnablesCheckStatesAndFalseKeepsThemOff()
        {
            Button host = null;
            Button otherTarget = null;
            MenuFlyout flyout = null;
            MenuFlyoutSubItem styledSubItem = null;
            MenuFlyoutSubItem disabledSubItem = null;
            var opened = new AutoResetEvent(false);
            EventHandler<object> openedHandler = (s, e) => opened.Set();

            RunOnUI(() =>
            {
                var radioSubItemStyle = (Style)Application.Current.Resources["RadioMenuFlyoutSubItemStyle"];
                Verify.IsNotNull(radioSubItemStyle, "RadioMenuFlyoutSubItemStyle resource");

                styledSubItem = new MenuFlyoutSubItem { Text = "Styled" };
                styledSubItem.Items.Add(new RadioMenuFlyoutItem { Text = "Styled radio", GroupName = "CheckStatesStyleGroupA", IsChecked = true });
                styledSubItem.Style = radioSubItemStyle;
                Verify.IsTrue(RadioMenuFlyoutItem.GetAreCheckStatesEnabled(styledSubItem), "The style enables AreCheckStatesEnabled.");

                disabledSubItem = new MenuFlyoutSubItem { Text = "Disabled" };
                disabledSubItem.Items.Add(new RadioMenuFlyoutItem { Text = "Disabled radio", GroupName = "CheckStatesStyleGroupB", IsChecked = true });
                // The local false is set before the style, so the property never goes from true to false. Turning it off
                // after it was on does not detach the product's Loaded handler, so the sub item still shows Checked
                // (product concern PC-6 in the PR description). That order is not tested here.
                RadioMenuFlyoutItem.SetAreCheckStatesEnabled(disabledSubItem, false);
                disabledSubItem.Style = radioSubItemStyle;
                Verify.IsFalse(RadioMenuFlyoutItem.GetAreCheckStatesEnabled(disabledSubItem), "A local false value wins over the style.");

                otherTarget = new Button { Content = "Not a sub item" };
                otherTarget.SetValue(RadioMenuFlyoutItem.AreCheckStatesEnabledProperty, true);
                Verify.IsTrue((bool)otherTarget.GetValue(RadioMenuFlyoutItem.AreCheckStatesEnabledProperty), "The attached value is stored on any element.");

                flyout = new MenuFlyout();
                flyout.Items.Add(styledSubItem);
                flyout.Items.Add(disabledSubItem);
                flyout.Opened += openedHandler;

                host = new Button { Content = "Open" };
                var panel = new StackPanel();
                panel.Children.Add(host);
                panel.Children.Add(otherTarget);
                Content = panel;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            try
            {
                RunOnUI(() =>
                {
                    Verify.IsTrue(otherTarget.IsLoaded, "The element with the attached value loads normally.");
                    Verify.IsTrue((bool)otherTarget.GetValue(RadioMenuFlyoutItem.AreCheckStatesEnabledProperty), "The attached value is kept after load.");
                });

                OpenFlyout(flyout, host, opened);

                RunOnUI(() =>
                {
                    VerifySubItemCheckState(styledSubItem, "Checked", 1.0, "RadioMenuFlyoutSubItemStyle with a checked radio item");

                    // Same content and template as styledSubItem (which is Checked above), but with check states off the
                    // sub item is never put in a check state: CurrentState stays unset (null). "Unchecked" is accepted too.
                    var checkedStates = GetCheckedStatesGroup(disabledSubItem);
                    var disabledState = checkedStates?.CurrentState?.Name;
                    Log.Comment("CheckedStates of the disabled sub item: " + (disabledState ?? "(not set)"));
                    Verify.IsTrue(checkedStates != null && (disabledState == null || disabledState == "Unchecked"),
                        "With AreCheckStatesEnabled false the sub item is not put in the Checked state, actual: " + (disabledState ?? "(not set)"));
                    var checkGlyph = disabledSubItem.FindVisualChildByName("CheckGlyph");
                    Verify.IsNotNull(checkGlyph, "CheckGlyph template part");
                    if (checkGlyph != null)
                    {
                        Verify.AreEqual(0.0, checkGlyph.Opacity, "With AreCheckStatesEnabled false the check glyph stays hidden.");
                    }

                    flyout.Hide();
                });
            }
            finally
            {
                RunOnUI(() =>
                {
                    if (flyout != null)
                    {
                        flyout.Opened -= openedHandler;
                        flyout.Hide();
                    }
                    Content = null;
                });
                IdleSynchronizer.Wait();
                opened.Dispose();
            }
        }

        private static ControlTemplate GetRadioSubItemTemplate()
        {
            var style = (Style)Application.Current.Resources["RadioMenuFlyoutSubItemStyle"];
            Verify.IsNotNull(style, "RadioMenuFlyoutSubItemStyle resource");
            var templateSetter = style?.Setters.OfType<Setter>().FirstOrDefault(s => s.Property == Control.TemplateProperty);
            Verify.IsNotNull(templateSetter, "RadioMenuFlyoutSubItemStyle sets a Template");
            var template = templateSetter?.Value as ControlTemplate;
            Verify.IsNotNull(template, "RadioMenuFlyoutSubItemStyle template");
            return template;
        }

        private static void OpenFlyout(MenuFlyout flyout, FrameworkElement host, AutoResetEvent opened)
        {
            opened.Reset();
            RunOnUI(() => flyout.ShowAt(host));
            Verify.IsTrue(opened.WaitOne(FlyoutTimeout), "The MenuFlyout should open.");
            IdleSynchronizer.Wait();
        }

        private static VisualStateGroup GetCheckedStatesGroup(MenuFlyoutSubItem subItem)
        {
            var layoutRoot = subItem.FindVisualChildByName("LayoutRoot");
            Verify.IsNotNull(layoutRoot, "LayoutRoot of the sub item template");
            if (layoutRoot == null)
            {
                return null;
            }
            var group = VisualStateManager.GetVisualStateGroups(layoutRoot).FirstOrDefault(g => g.Name == "CheckedStates");
            Verify.IsNotNull(group, "CheckedStates visual state group");
            return group;
        }

        private static void VerifySubItemCheckState(MenuFlyoutSubItem subItem, string expectedState, double expectedGlyphOpacity, string scenario)
        {
            Verify.AreEqual(expectedState, GetCheckedStatesGroup(subItem)?.CurrentState?.Name, $"CheckedStates of '{subItem.Text}' ({scenario})");
            var checkGlyph = subItem.FindVisualChildByName("CheckGlyph");
            Verify.IsNotNull(checkGlyph, "CheckGlyph template part");
            if (checkGlyph == null)
            {
                return;
            }
            Verify.AreEqual(expectedGlyphOpacity, checkGlyph.Opacity, $"CheckGlyph.Opacity of '{subItem.Text}' ({scenario})");
        }
    }
}
