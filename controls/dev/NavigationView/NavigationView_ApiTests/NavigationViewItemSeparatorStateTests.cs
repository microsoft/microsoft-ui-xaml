// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Linq;
using Common;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using MUXControlsTestApp.Utilities;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public class NavigationViewItemSeparatorStateTests : ApiTestBase
    {
        private const string LineStatesGroupName = "NavigationSeparatorLineStates";

        // A NavigationViewItemSeparator that declares visual state groups on itself: an unrelated group first, then a group
        // with the name of the template's line-state group.
        private const string SeparatorWithGroupsMarkup =
            @"<NavigationViewItemSeparator
                  xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                  xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                <VisualStateManager.VisualStateGroups>
                  <VisualStateGroup x:Name='AppDefinedStates' />
                  <VisualStateGroup x:Name='NavigationSeparatorLineStates' />
                </VisualStateManager.VisualStateGroups>
              </NavigationViewItemSeparator>";

        // Scenario: a NavigationView (800x600) with menu items One, a separator that declares visual state groups on itself
        //           (an unrelated group and one named NavigationSeparatorLineStates), Two, a plain separator (default
        //           template only), and Three. Start in Left mode with the pane open, switch to Top, then to LeftCompact
        //           (pane closed), then open the pane.
        // Expected: for both separators, the line-state group of the separator's template follows the separator's
        //           position and pane state: HorizontalLine in the open left pane, VerticalLine in the top pane,
        //           HorizontalLineCompact in the closed compact pane, and HorizontalLine again once the pane opens.
        // A failure means: a separator picks the wrong line state for its position (or never applies one), with or
        //           without visual state groups declared on the separator itself.
        [TestMethod]
        [TestProperty("Description", "Verifies NavigationViewItemSeparators (with and without own visual state groups) go to the line state of their position and pane mode.")]
        public void SeparatorLineStateFollowsPositionAndPaneMode()
        {
            NavigationView navigationView = null;
            NavigationViewItemSeparator separator = null;
            NavigationViewItemSeparator plainSeparator = null;

            RunOnUIThread.Execute(() =>
            {
                try
                {
                    separator = (NavigationViewItemSeparator)XamlReader.Load(SeparatorWithGroupsMarkup);
                    var ownGroups = VisualStateManager.GetVisualStateGroups(separator);
                    Verify.AreEqual("AppDefinedStates," + LineStatesGroupName, string.Join(",", ownGroups.Select(group => group.Name)),
                        "Precondition: the separator declares the two groups on itself, the line-state group second");

                    plainSeparator = new NavigationViewItemSeparator();
                    navigationView = new NavigationView()
                    {
                        PaneDisplayMode = NavigationViewPaneDisplayMode.Left,
                        IsPaneOpen = true,
                        IsSettingsVisible = false,
                        Width = 800.0,
                        Height = 600.0,
                    };
                    navigationView.MenuItems.Add(new NavigationViewItem() { Content = "One" });
                    navigationView.MenuItems.Add(separator);
                    navigationView.MenuItems.Add(new NavigationViewItem() { Content = "Two" });
                    navigationView.MenuItems.Add(plainSeparator);
                    navigationView.MenuItems.Add(new NavigationViewItem() { Content = "Three" });
                    Content = navigationView;
                    Content.UpdateLayout();
                }
                catch (Exception e)
                {
                    Verify.Fail("Unexpected exception on the UI thread: " + e);
                }
            });
            IdleSynchronizer.Wait();

            try
            {
                VerifyLineState(separator, plainSeparator, "HorizontalLine", "Left mode with the pane open");

                RunOnUIThread.Execute(() => navigationView.PaneDisplayMode = NavigationViewPaneDisplayMode.Top);
                IdleSynchronizer.Wait();
                VerifyLineState(separator, plainSeparator, "VerticalLine", "Top mode");

                RunOnUIThread.Execute(() =>
                {
                    navigationView.PaneDisplayMode = NavigationViewPaneDisplayMode.LeftCompact;
                    navigationView.IsPaneOpen = false;
                });
                IdleSynchronizer.Wait();
                VerifyLineState(separator, plainSeparator, "HorizontalLineCompact", "LeftCompact mode with the pane closed");

                RunOnUIThread.Execute(() => navigationView.IsPaneOpen = true);
                IdleSynchronizer.Wait();
                VerifyLineState(separator, plainSeparator, "HorizontalLine", "LeftCompact mode with the pane open");
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
                IdleSynchronizer.Wait();
            }
        }

        private static void VerifyLineState(NavigationViewItemSeparator separator, NavigationViewItemSeparator plainSeparator, string expectedState, string when)
        {
            RunOnUIThread.Execute(() =>
            {
                try
                {
                    Verify.AreEqual(expectedState, GetLineState(separator), when + ": line state of the separator that declares its own groups");
                    // The line-state group of a default-template separator lives on its template root, and
                    // VisualStateManager.GoToState on the control resolves the groups of its template root, so this separator
                    // is expected to reach the same states (verified at runtime).
                    Verify.AreEqual(expectedState, GetLineState(plainSeparator), when + ": line state of the separator with the default template only");
                }
                catch (Exception e)
                {
                    Verify.Fail("Unexpected exception on the UI thread: " + e);
                }
            });
        }

        // The current state of the line-state group of the separator's template root, or null.
        private static string GetLineState(NavigationViewItemSeparator separator)
        {
            if (VisualTreeHelper.GetChildrenCount(separator) == 0)
            {
                Verify.Fail("The separator has no template root: it was not templated");
                return null;
            }
            var templateRoot = VisualTreeHelper.GetChild(separator, 0) as FrameworkElement;
            Verify.IsNotNull(templateRoot, "The separator's template root is a FrameworkElement");
            var group = VisualStateManager.GetVisualStateGroups(templateRoot).FirstOrDefault(g => g.Name == LineStatesGroupName);
            Verify.IsNotNull(group, "The separator's template has the " + LineStatesGroupName + " group");
            return group?.CurrentState?.Name;
        }
    }
}
