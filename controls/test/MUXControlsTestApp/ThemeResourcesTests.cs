// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections;
using System.Collections.Generic;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Linq;
using System.Text;
using System.Threading;
using System.Threading.Tasks;

using Common;
using MUXControlsTestApp.Utilities;

using Windows.Foundation.Metadata;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Shapes;
using Windows.UI;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public class ThemeResourcesTests : ApiTestBase
    {
        [ClassInitialize]
        [TestProperty("Classification", "Integration")]
        public static void Setup(TestContext context) { }

        [TestMethod]
        public void VerifyActualThemeTemplateBinding()
        {
            RunOnUIThread.Execute(() =>
            {
                var control = new Button { RequestedTheme = ElementTheme.Light };
                control.Template = (ControlTemplate)XamlReader.Load(
                    "<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' TargetType='Button'>" +
                    "<Border RequestedTheme='{TemplateBinding ActualTheme}' />" +
                    "</ControlTemplate>");
                control.ApplyTemplate();
                var target = (Border)VisualTreeHelper.GetChild(control, 0);
                Verify.AreEqual(ElementTheme.Light, target.RequestedTheme);
                control.RequestedTheme = ElementTheme.Dark;
                Verify.AreEqual(ElementTheme.Dark, target.RequestedTheme);
            });
        }

        [TestMethod]
        public void VerifyActualThemeBindingWithoutPropertyCallback()
        {
            RunOnUIThread.Execute(() =>
            {
                var source = new Grid { RequestedTheme = ElementTheme.Light };
                var first = new Border();
                var second = new Border();
                foreach (var target in new[] { first, second })
                {
                    target.SetBinding(FrameworkElement.RequestedThemeProperty, new Microsoft.UI.Xaml.Data.Binding
                    {
                        Source = source,
                        Path = new PropertyPath(nameof(FrameworkElement.ActualTheme)),
                        Mode = Microsoft.UI.Xaml.Data.BindingMode.OneWay
                    });
                    Verify.AreEqual(ElementTheme.Light, target.RequestedTheme);
                }

                source.RequestedTheme = ElementTheme.Dark;
                Verify.AreEqual(ElementTheme.Dark, first.RequestedTheme);
                Verify.AreEqual(ElementTheme.Dark, second.RequestedTheme);

                first.ClearValue(FrameworkElement.RequestedThemeProperty);
                var token = source.RegisterPropertyChangedCallback(FrameworkElement.ActualThemeProperty, (sender, property) => { });
                source.UnregisterPropertyChangedCallback(FrameworkElement.ActualThemeProperty, token);
                source.RequestedTheme = ElementTheme.Light;
                Verify.AreEqual(ElementTheme.Default, first.RequestedTheme);
                Verify.AreEqual(ElementTheme.Light, second.RequestedTheme);
            });
        }

        [TestMethod]
        public void VerifyActualThemeCallbackAfterSubtreeEnter()
        {
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    var root = new Grid();
                    MUXControlsTestApp.App.TestContentRoot = root;
                    var child = new Grid();
                    var descendant = new Border();
                    child.Children.Add(descendant);
                    Verify.IsFalse(descendant.IsLoaded);
                    var expected = child.ActualTheme == ElementTheme.Dark ? ElementTheme.Light : ElementTheme.Dark;
                    root.RequestedTheme = expected;
                    var notified = false;
                    var token = child.RegisterPropertyChangedCallback(FrameworkElement.ActualThemeProperty, (sender, property) =>
                    {
                        notified = true;
                        // No Loaded handler is attached, so IsLoaded tracks entry into the live tree here.
                        Verify.IsTrue(descendant.IsLoaded);
                        Verify.AreEqual(expected, descendant.ActualTheme);
                        child.Children.Remove(descendant);
                        Verify.IsFalse(descendant.IsLoaded);
                        Verify.IsNull(VisualTreeHelper.GetParent(descendant));
                    });
                    try
                    {
                        root.Children.Add(child);
                        Verify.IsTrue(notified);
                    }
                    finally
                    {
                        child.UnregisterPropertyChangedCallback(FrameworkElement.ActualThemeProperty, token);
                    }
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => MUXControlsTestApp.App.TestContentRoot = null);
                IdleSynchronizer.TryWait();
            }
        }

        [TestMethod]
        public void VerifyActualThemeOneWayXBindUpdates()
        {
            MUXControlsTestApp.ActualThemeBindingPage page = null;
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    page = new MUXControlsTestApp.ActualThemeBindingPage();
                    MUXControlsTestApp.App.TestContentRoot = page;
                });
                IdleSynchronizer.TryWait();

                RunOnUIThread.Execute(() =>
                {
                    var source = (Grid)page.FindName("ThemeSource");
                    var target = (Grid)page.FindName("BoundTheme");
                    Verify.AreEqual(ElementTheme.Light, target.RequestedTheme);
                    source.RequestedTheme = ElementTheme.Dark;
                    Verify.AreEqual(ElementTheme.Dark, target.RequestedTheme,
                        "OneWay x:Bind must observe a change to ActualTheme");
                    source.RequestedTheme = ElementTheme.Light;
                    Verify.AreEqual(ElementTheme.Light, target.RequestedTheme);
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => MUXControlsTestApp.App.TestContentRoot = null);
                IdleSynchronizer.TryWait();
            }
        }

        [TestMethod]
        public void VerifyActualThemePropertyChangedCallback()
        {
            Grid root = null;
            Grid inheritingChild = null;
            Grid overridingChild = null;
            long inheritedToken = 0;
            long overriddenToken = 0;
            var observedThemes = new List<ElementTheme>();
            int overriddenNotifications = 0;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    root = new Grid { RequestedTheme = ElementTheme.Light };
                    inheritingChild = new Grid();
                    overridingChild = new Grid { RequestedTheme = ElementTheme.Dark };
                    root.Children.Add(inheritingChild);
                    root.Children.Add(overridingChild);
                    MUXControlsTestApp.App.TestContentRoot = root;
                });
                IdleSynchronizer.TryWait();

                RunOnUIThread.Execute(() =>
                {
                    inheritedToken = inheritingChild.RegisterPropertyChangedCallback(
                        FrameworkElement.ActualThemeProperty,
                        (sender, property) => observedThemes.Add(((FrameworkElement)sender).ActualTheme));
                    overriddenToken = overridingChild.RegisterPropertyChangedCallback(
                        FrameworkElement.ActualThemeProperty,
                        (sender, property) => overriddenNotifications++);

                    root.RequestedTheme = ElementTheme.Dark;
                    root.RequestedTheme = ElementTheme.Light;
                    inheritingChild.RequestedTheme = ElementTheme.Dark;
                    inheritingChild.RequestedTheme = ElementTheme.Default;
                    root.RequestedTheme = ElementTheme.Light;

                    Verify.AreEqual(4, observedThemes.Count,
                        "Notify once per effective base-theme change, including clearing an override");
                    Verify.AreEqual(ElementTheme.Dark, observedThemes[0], "The getter must return the new theme inside the callback");
                    Verify.AreEqual(ElementTheme.Light, observedThemes[1]);
                    Verify.AreEqual(ElementTheme.Dark, observedThemes[2]);
                    Verify.AreEqual(ElementTheme.Light, observedThemes[3]);
                    Verify.AreEqual(0, overriddenNotifications, "An unchanged effective theme must not notify");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    inheritingChild?.UnregisterPropertyChangedCallback(FrameworkElement.ActualThemeProperty, inheritedToken);
                    overridingChild?.UnregisterPropertyChangedCallback(FrameworkElement.ActualThemeProperty, overriddenToken);
                    MUXControlsTestApp.App.TestContentRoot = null;
                });
                IdleSynchronizer.TryWait();
            }
        }

        [TestMethod]
        public void VerifyActualThemeCallbackCanChangeRequestedTheme()
        {
            Grid root = null;
            long token = 0;
            var observedThemes = new List<ElementTheme>();
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    root = new Grid { RequestedTheme = ElementTheme.Light };
                    MUXControlsTestApp.App.TestContentRoot = root;
                });
                IdleSynchronizer.TryWait();

                RunOnUIThread.Execute(() =>
                {
                    token = root.RegisterPropertyChangedCallback(FrameworkElement.ActualThemeProperty, (sender, property) =>
                    {
                        observedThemes.Add(root.ActualTheme);
                        if (root.ActualTheme == ElementTheme.Dark)
                        {
                            root.RequestedTheme = ElementTheme.Light;
                        }
                    });

                    root.RequestedTheme = ElementTheme.Dark;
                    Verify.AreEqual(ElementTheme.Light, root.ActualTheme,
                        "The callback's theme change must not be suppressed by the previous theme walk");
                    Verify.AreEqual(2, observedThemes.Count);
                    Verify.AreEqual(ElementTheme.Dark, observedThemes[0]);
                    Verify.AreEqual(ElementTheme.Light, observedThemes[1]);
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    root?.UnregisterPropertyChangedCallback(FrameworkElement.ActualThemeProperty, token);
                    MUXControlsTestApp.App.TestContentRoot = null;
                });
                IdleSynchronizer.TryWait();
            }
        }

        [TestMethod]
        public void VerifyChildActualThemeCallbackRunsAfterParentWalk()
        {
            Grid root = null;
            Grid child = null;
            Grid sibling = null;
            long? token = null;
            var observedThemes = new List<ElementTheme>();
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    root = new Grid { RequestedTheme = ElementTheme.Light };
                    child = new Grid();
                    sibling = new Grid();
                    root.Children.Add(child);
                    root.Children.Add(sibling);
                    MUXControlsTestApp.App.TestContentRoot = root;
                });
                IdleSynchronizer.TryWait();

                RunOnUIThread.Execute(() =>
                {
                    token = child.RegisterPropertyChangedCallback(FrameworkElement.ActualThemeProperty, (sender, property) =>
                    {
                        observedThemes.Add(child.ActualTheme);
                        Verify.AreEqual(child.ActualTheme, root.ActualTheme);
                        Verify.AreEqual(child.ActualTheme, sibling.ActualTheme);
                        if (child.ActualTheme == ElementTheme.Dark)
                        {
                            root.RequestedTheme = ElementTheme.Light;
                        }
                        else
                        {
                            root.Children.Clear();
                        }
                    });

                    root.RequestedTheme = ElementTheme.Dark;
                    Verify.AreEqual(ElementTheme.Light, root.ActualTheme);
                    Verify.AreEqual(2, observedThemes.Count);
                    Verify.AreEqual(ElementTheme.Dark, observedThemes[0]);
                    Verify.AreEqual(ElementTheme.Light, observedThemes[1]);
                    Verify.AreEqual(0, root.Children.Count);
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (token.HasValue)
                    {
                        child.UnregisterPropertyChangedCallback(FrameworkElement.ActualThemeProperty, token.Value);
                    }
                    MUXControlsTestApp.App.TestContentRoot = null;
                });
                IdleSynchronizer.TryWait();
            }
        }

        [TestMethod]
        public void VerifyTemplateFlyoutResourcesWithCyclicOwner()
        {
            VerifyFlyoutResourcesWithCyclicOwner(true);
        }

        [TestMethod]
        public void VerifyNonTemplateFlyoutResourcesWithCyclicOwner()
        {
            VerifyFlyoutResourcesWithCyclicOwner(false);
        }

        private void VerifyFlyoutResourcesWithCyclicOwner(bool templateOwned)
        {
            Button owner = null;
            Button target = null;
            Button flyoutContent = null;
            Flyout flyout = null;

            RunOnUIThread.Execute(() =>
            {
                var root = new Grid { RequestedTheme = ElementTheme.Light };
                target = new Button { Content = "External target" };
                if (templateOwned)
                {
                    owner = (Button)XamlReader.Load(@"
<Button xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
        xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
        Width='240' Height='40' VerticalAlignment='Top'>
    <Button.Template>
        <ControlTemplate TargetType='Button'>
            <Grid x:Name='TemplateOwner'>
                <TextBlock Text='Template-owned flyout'/>
                <FlyoutBase.AttachedFlyout>
                    <Flyout><Button Content='Flyout content'/></Flyout>
                </FlyoutBase.AttachedFlyout>
            </Grid>
        </ControlTemplate>
    </Button.Template>
</Button>");
                    root.Children.Add(owner);
                }
                root.Children.Add(target);
                MUXControlsTestApp.App.TestContentRoot = root;
            });
            IdleSynchronizer.Wait();

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    if (templateOwned)
                    {
                        var ownerGrid = (Grid)VisualTreeUtils.FindVisualChildByName(owner, "TemplateOwner");
                        flyout = (Flyout)FlyoutBase.GetAttachedFlyout(ownerGrid);
                        flyoutContent = (Button)flyout.Content;
                    }
                    else
                    {
                        flyoutContent = new Button { Content = "Flyout content" };
                        flyout = new Flyout { Content = flyoutContent };
                    }
                    flyoutContent.Flyout = flyout;
                    flyout.ShowAt(target);
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(flyout.IsOpen);
                    Verify.AreEqual(
                        ((SolidColorBrush)target.Foreground).Color,
                        ((SolidColorBrush)flyoutContent.Foreground).Color);
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    flyout?.Hide();
                    if (flyoutContent != null)
                    {
                        flyoutContent.Flyout = null;
                    }
                    MUXControlsTestApp.App.TestContentRoot = null;
                });
                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        public void VerifyNonTemplateFlyoutUsesOwnerResources()
        {
            foreach (var ownerLocal in new[] { false, true })
            {
                Grid root = null;
                Button owner = null;
                Button child = null;
                Rectangle codeBoundChild = null;
                Flyout flyout = null;
                var openedEvent = new AutoResetEvent(false);
                var closedEvent = new AutoResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    root = (Grid)XamlReader.Load(@"
<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
      xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
    <Grid.Resources>
        <ResourceDictionary>
            <ResourceDictionary.ThemeDictionaries>
                <ResourceDictionary x:Key='Light'>
                    <SolidColorBrush x:Key='ButtonForeground' Color='Red'/>
                </ResourceDictionary>
                <ResourceDictionary x:Key='Default'>
                    <SolidColorBrush x:Key='ButtonForeground' Color='Blue'/>
                </ResourceDictionary>
            </ResourceDictionary.ThemeDictionaries>
        </ResourceDictionary>
    </Grid.Resources>
    <Button x:Name='Owner' Content='Owner' HorizontalAlignment='Center'
            VerticalAlignment='Center'>
        <Button.Flyout>
            <Flyout>
                <StackPanel>
                    <Button x:Name='Child' Content='Flyout content'/>
                    <Rectangle x:Name='CodeBoundChild' Width='100' Height='12'/>
                </StackPanel>
            </Flyout>
        </Button.Flyout>
    </Button>
</Grid>");
                    root.RequestedTheme = ElementTheme.Light;
                    owner = (Button)root.FindName("Owner");
                    child = (Button)root.FindName("Child");
                    codeBoundChild = (Rectangle)root.FindName("CodeBoundChild");
                    flyout = (Flyout)owner.Flyout;
                    flyout.Opened += (sender, args) => openedEvent.Set();
                    flyout.Closed += (sender, args) => closedEvent.Set();
                    if (ownerLocal)
                    {
                        var resources = root.Resources;
                        root.Resources = new ResourceDictionary();
                        owner.Resources = resources;
                    }
                    MUXControlsTestApp.App.TestContentRoot = root;
                });
                IdleSynchronizer.Wait();

                try
                {
                    RunOnUIThread.Execute(() => flyout.ShowAt(owner));
                    TestUtilities.WaitForEvent(openedEvent);
                    IdleSynchronizer.Wait();
                    RunOnUIThread.Execute(() =>
                        codeBoundChild.SetThemeResourceBinding(Rectangle.FillProperty, "ButtonForeground"));

                    foreach (var theme in new[] { ElementTheme.Light, ElementTheme.Dark, ElementTheme.Light })
                    {
                        RunOnUIThread.Execute(() => root.RequestedTheme = theme);
                        IdleSynchronizer.Wait();
                        RunOnUIThread.Execute(() =>
                        {
                            var expected = theme == ElementTheme.Light ? Colors.Red : Colors.Blue;
                            Verify.IsTrue(flyout.IsOpen);
                            Verify.AreEqual(expected, ((SolidColorBrush)owner.Foreground).Color);
                            Verify.AreEqual(expected, ((SolidColorBrush)child.Foreground).Color);
                            Verify.AreEqual(expected, ((SolidColorBrush)codeBoundChild.Fill).Color);
                        });
                    }

                    RunOnUIThread.Execute(() => flyout.Hide());
                    TestUtilities.WaitForEvent(closedEvent);
                    IdleSynchronizer.Wait();
                    RunOnUIThread.Execute(() => flyout.ShowAt(owner));
                    TestUtilities.WaitForEvent(openedEvent);
                    IdleSynchronizer.Wait();
                    RunOnUIThread.Execute(() =>
                    {
                        Verify.IsTrue(flyout.IsOpen);
                        Verify.AreEqual(Colors.Red, ((SolidColorBrush)child.Foreground).Color);
                        Verify.AreEqual(Colors.Red, ((SolidColorBrush)codeBoundChild.Fill).Color);
                    });
                }
                finally
                {
                    RunOnUIThread.Execute(() => flyout.Hide());
                    TestUtilities.WaitForEvent(closedEvent);
                    RunOnUIThread.Execute(() => MUXControlsTestApp.App.TestContentRoot = null);
                    IdleSynchronizer.Wait();
                }
            }
        }

        [TestMethod]
        // Isolate this test because other tests might have run in this context and either loaded the brushes 
        // already (thereby invalidating what we're trying to test) or our changes will adversly affect other tests.
        // Because of the test isolation we cannot use the base classes Content property as it may not be initialized.
        [TestProperty("IsolationLevel", "Method")]
        public void VerifyOverrides()
        {
            RatingControl ratingControl = null;
            Slider slider = null;
            Grid root = null;

            RunOnUIThread.Execute(() =>
            {
                var appResources = Application.Current.Resources;
                // 1) Override WinUI defined brush in App.Resources.
                appResources["RatingControlCaptionForeground"] = new SolidColorBrush(Colors.Orange);

                // 2) Override brush name used by a system control
                appResources["SliderTrackValueFill"] = new SolidColorBrush(Colors.Purple);

                root = new Grid {
                    Background = new SolidColorBrush(Colors.AntiqueWhite),
                };

                StackPanel panel = new StackPanel { Orientation = Orientation.Vertical };
                panel.Children.Add(slider = new Slider());

                panel.Children.Add(ratingControl = new RatingControl() { Value = 2 });

                root.Children.Add(panel);
                // Add an element over top to prevent stray mouse input from interfering.
                root.Children.Add(new Button {
                    Background = new SolidColorBrush(Color.FromArgb(30, 0, 255, 0)),
                    HorizontalAlignment = HorizontalAlignment.Stretch,
                    VerticalAlignment = VerticalAlignment.Stretch
                });

                MUXControlsTestApp.App.TestContentRoot = root;
            });
            IdleSynchronizer.TryWait();

            //System.Threading.Tasks.Task.Delay(TimeSpan.FromSeconds(20)).Wait();

            RunOnUIThread.Execute(() =>
            {
                // 1) Verify that overriding WinUI defined brushes in App.Resources works.
                Verify.AreEqual(Colors.Orange, ((SolidColorBrush)ratingControl.Foreground).Color,
                    "Verify RatingControlCaptionForeground override in Application.Resources gets picked up by WinUI control");

                // 2) Verify that overriding a system brush used by a system control works.
                if (PlatformConfiguration.IsOsVersionGreaterThan(OSVersion.Redstone1))
                {
                    // Below code is comment because of bug 19180323 and we expect the code to be enabled again after test case is moved to nuget testapp

                    //Verify.AreEqual(Colors.Purple, ((SolidColorBrush)slider.Foreground).Color,
                    //    "Verify Slider (which uses SliderTrackValueFill as its .Foreground) overridden in Application.Resources gets picked up by Slider control");
                }
                else
                {
                    // Before RS1, we used to reference system brushes directly.
                }

                Log.Comment("Setting App.TestContentRoot = null");
                MUXControlsTestApp.App.TestContentRoot = null;
            });
            IdleSynchronizer.TryWait();
        }
    }
}
