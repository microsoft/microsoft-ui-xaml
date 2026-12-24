// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using MUXControlsTestApp.Utilities;

using Common;
using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Linq;
using System.Numerics;
using Windows.Foundation.Metadata;
using Windows.UI.ViewManagement;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Composition;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Data;
using Microsoft.UI.Xaml.Hosting;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Shapes;
using System.Runtime.InteropServices;
using Windows.UI.Core;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;
using System.Threading;
using System.Security.Cryptography.X509Certificates;
using MUXControlsTestApp.Samples;
using Windows.UI.ViewManagement;
using CompiledTemplateItem = MUXControlsTestApp.NavigationViewCompiledTemplateItem;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    public class Category
    {
        public String Content { get; set; }
        public String Name { get; set; }
        public String Icon { get; set; }
        public ObservableCollection<Category> Children { get; set; }
        public bool SelectsOnInvoked { get; set; }

        public Category(String content, String name, String icon, ObservableCollection<Category> children, bool selectsOnInvoked)
        {
            this.Content = content;
            this.Name = name;
            this.Icon = icon;
            this.Children = children;
            this.SelectsOnInvoked = selectsOnInvoked;
        }
    }

    [TestClass]
    public class NavigationViewTests : ApiTestBase
    {
        private NavigationView SetupNavigationView(NavigationViewPaneDisplayMode paneDisplayMode = NavigationViewPaneDisplayMode.Auto)
        {
            NavigationView navView = null;
            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView();
                var undoNVI = new NavigationViewItem() { Content = "Undo", Icon = new SymbolIcon(Symbol.Undo) };
                undoNVI.Resources.Add("NavigationViewItemIconBackground", new SolidColorBrush(Colors.Red));
                navView.MenuItems.Add(undoNVI);
                navView.MenuItems.Add(new NavigationViewItem() { Content = "Cut", Icon = new SymbolIcon(Symbol.Cut) });

                navView.PaneTitle = "Title";
                navView.IsBackButtonVisible = NavigationViewBackButtonVisible.Visible;
                navView.IsSettingsVisible = true;
                navView.PaneDisplayMode = paneDisplayMode;
                navView.OpenPaneLength = 120.0;
                navView.ExpandedModeThresholdWidth = 600.0;
                navView.CompactModeThresholdWidth = 400.0;
                navView.Width = 800.0;
                navView.Height = 600.0;
                navView.Content = "This is a simple test";
                Content = navView;

                if (CoreWindow.GetForCurrentThread() != null)
                {
                    try
                    {
                        ApplicationView.GetForCurrentView().TryEnterFullScreenMode();
                    }
                    catch (COMException)
                    {
                        // ApplicationView.GetForCurrentView() will throw in desktop scenarios.
                    }
                }
            });

            IdleSynchronizer.Wait();
            return navView;
        }

        private NavigationView SetupNavigationViewScrolling(NavigationViewPaneDisplayMode paneDisplayMode = NavigationViewPaneDisplayMode.Auto)
        {
            NavigationView navView = null;
            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView();
                navView.MenuItems.Add(new NavigationViewItem() { Content = "Item #1", Icon = new SymbolIcon(Symbol.Undo) });
                navView.MenuItems.Add(new NavigationViewItem() { Content = "Item #2", Icon = new SymbolIcon(Symbol.Cut) });
                navView.MenuItems.Add(new NavigationViewItemHeader() { Content = "Item #3" });
                navView.MenuItems.Add(new NavigationViewItem() { Content = "Item #4", Icon = new SymbolIcon(Symbol.Cut) });
                navView.MenuItems.Add(new NavigationViewItem() { Content = "Item #5", Icon = new SymbolIcon(Symbol.Cut) });
                navView.MenuItems.Add(new NavigationViewItemSeparator());
                navView.MenuItems.Add(new NavigationViewItem() { Content = "Item #7", Icon = new SymbolIcon(Symbol.Cut) });
                navView.MenuItems.Add(new NavigationViewItem() { Content = "Item #8", Icon = new SymbolIcon(Symbol.Cut) });
                navView.MenuItems.Add(new NavigationViewItem() { Content = "Item #9", Icon = new SymbolIcon(Symbol.Cut) });
                navView.MenuItems.Add(new NavigationViewItem() { Content = "Item #10", Icon = new SymbolIcon(Symbol.Cut) });
                navView.MenuItems.Add(new NavigationViewItemHeader() { Content = "Item #11" });
                navView.MenuItems.Add(new NavigationViewItem() { Content = "Item #12", Icon = new SymbolIcon(Symbol.Cut) });
                navView.MenuItems.Add(new NavigationViewItem() { Content = "Item #13", Icon = new SymbolIcon(Symbol.Cut) });
                navView.MenuItems.Add(new NavigationViewItemSeparator());
                navView.MenuItems.Add(new NavigationViewItem() { Content = "Item #15", Icon = new SymbolIcon(Symbol.Cut) });

                navView.IsBackButtonVisible = NavigationViewBackButtonVisible.Visible;
                navView.IsSettingsVisible = true;
                navView.PaneDisplayMode = paneDisplayMode;
                navView.OpenPaneLength = 120.0;
                navView.ExpandedModeThresholdWidth = 600.0;
                navView.CompactModeThresholdWidth = 400.0;
                navView.Width = 800.0;
                navView.Height = 200.0;
                navView.Content = "This test should have enough NavigationViewItems to scroll.";
                Content = navView;

                if (CoreWindow.GetForCurrentThread() != null)
                {
                    try
                    {
                        ApplicationView.GetForCurrentView().TryEnterFullScreenMode();
                    }
                    catch (COMException)
                    {
                        // ApplicationView.GetForCurrentView() will throw in desktop scenarios.
                    }
                }
            });

            IdleSynchronizer.Wait();
            return navView;
        }

        private NavigationView SetupNavigationViewPaneContent(NavigationViewPaneDisplayMode paneDisplayMode = NavigationViewPaneDisplayMode.Auto)
        {
            NavigationView navView = null;
            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView();
                navView.MenuItems.Add(new NavigationViewItem() { Content = "Undo", Icon = new SymbolIcon(Symbol.Undo) });
                navView.MenuItems.Add(new NavigationViewItem() { Content = "Cut", Icon = new SymbolIcon(Symbol.Cut) });

                // Navigation View Pane Elements
                Button headerButton = new Button();
                headerButton.Content = "Header Button";

                Button footerButton = new Button();
                footerButton.Content = "Footer Button";

                // NavigationView Content Elements
                Button contentButtonOne = new Button();
                contentButtonOne.Content = "Content Button One";

                Button contentButtonTwo = new Button();
                contentButtonTwo.Content = "Content Button Two";
                contentButtonTwo.Margin = new Thickness(50, 0, 0, 0);

                StackPanel contentStackPanel = new StackPanel();
                contentStackPanel.Children.Add(contentButtonOne);
                contentStackPanel.Children.Add(contentButtonTwo);

                // Set NavigationView Properties

                navView.PaneHeader = headerButton;
                navView.PaneFooter = footerButton;
                navView.Header = "NavigationView Header";
                navView.AutoSuggestBox = new AutoSuggestBox();
                navView.Content = contentStackPanel;
                navView.IsBackButtonVisible = NavigationViewBackButtonVisible.Visible;
                navView.IsSettingsVisible = true;
                navView.PaneDisplayMode = paneDisplayMode;
                navView.OpenPaneLength = 300.0;
                navView.ExpandedModeThresholdWidth = 600.0;
                navView.CompactModeThresholdWidth = 400.0;
                navView.Width = 800.0;
                navView.Height = 600.0;
                Content = navView;

                if (CoreWindow.GetForCurrentThread() != null)
                {
                    try
                    {
                        ApplicationView.GetForCurrentView().TryEnterFullScreenMode();
                    }
                    catch (COMException)
                    {
                        // ApplicationView.GetForCurrentView() will throw in desktop scenarios.
                    }
                }
            });

            IdleSynchronizer.Wait();
            return navView;
        }

        private NavigationView SetupNavigationViewHierarchy(NavigationViewPaneDisplayMode paneDisplayMode = NavigationViewPaneDisplayMode.Auto)
        {
            NavigationView navView = null;
            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView();

                NavigationViewItem navViewItem1 = new NavigationViewItem() { Content = "NVI1" };
                navViewItem1.MenuItems.Add(new NavigationViewItem() { Content = "NVI1" });

                NavigationViewItem navViewItem2 = new NavigationViewItem() { Content = "NVI2" };

                navView.MenuItems.Add(navViewItem1);
                navView.MenuItems.Add(navViewItem2);

                navView.PaneTitle = "Hierarchical NavView";
                navView.IsBackButtonVisible = NavigationViewBackButtonVisible.Visible;
                navView.IsSettingsVisible = true;
                navView.PaneDisplayMode = paneDisplayMode;
                navView.OpenPaneLength = 120.0;
                navView.ExpandedModeThresholdWidth = 600.0;
                navView.CompactModeThresholdWidth = 400.0;
                navView.Width = 800.0;
                navView.Height = 600.0;
                navView.Content = "This is a simple Hierarchical Navigation View test";
                Content = navView;

                try
                {
                    ApplicationView.GetForCurrentView().TryEnterFullScreenMode();
                }
                catch (COMException)
                {
                    // ApplicationView.GetForCurrentView() will throw in desktop scenarios.
                }
            });

            IdleSynchronizer.Wait();
            return navView;
        }

        [TestMethod]
        [TestProperty("TestPass:MaxOSVer", "22621")] // This test is currently failing on 23h2, hence stop at 22h2 which is 22621.
        public void VerifyVisualTree_OptimizedStyles()
        {
            VerifyVisualTreeHelper("_OptimizedStyles");
        }

        [TestMethod]
        [TestProperty("TestPass:MaxOSVer", "22621")] // This test is currently failing on 23h2, hence stop at 22h2 which is 22621.
        [TestProperty("Data:XamlOptionalChanges", "{DefaultStyleOptimizations:false}")]
        public void VerifyVisualTree_OldStyles()
        {
            VerifyVisualTreeHelper("_OldStyles");
        }

        public void VerifyVisualTreeHelper(string defaultStyleOptimizationsString)
        {
            using (VisualTreeVerifier visualTreeVerifier = new VisualTreeVerifier())
            {
                // Generate a basic NavigationView verification file for all the pane display modes
                foreach (var paneDisplayMode in Enum.GetValues(typeof(NavigationViewPaneDisplayMode)))
                {
                    var filePrefix = "NavigationView" + paneDisplayMode;
                    NavigationViewPaneDisplayMode displayMode = (NavigationViewPaneDisplayMode)paneDisplayMode;

                    // We can skip generating a verification file for Left mode since Auto is achieving the same result.
                    if (displayMode == NavigationViewPaneDisplayMode.Left)
                    {
                        continue;
                    }

                    Log.Comment($"Verify visual tree for NavigationViewPaneDisplayMode: {paneDisplayMode}");
                    var navigationView = SetupNavigationView(displayMode);
                    visualTreeVerifier.VerifyVisualTreeNoException(root: navigationView, verificationFileNamePrefix: filePrefix);
                }

                Log.Comment($"Verify visual tree for NavigationViewScrolling");
                var leftNavViewScrolling = SetupNavigationViewScrolling(NavigationViewPaneDisplayMode.Left);
                visualTreeVerifier.VerifyVisualTreeNoException(root: leftNavViewScrolling, verificationFileNamePrefix: "NavigationViewScrolling" + defaultStyleOptimizationsString);

                Log.Comment($"Verify visual tree for NavigationViewLeftPaneContent");
                var leftNavViewPaneContent = SetupNavigationViewPaneContent(NavigationViewPaneDisplayMode.Left);
                visualTreeVerifier.VerifyVisualTreeNoException(root: leftNavViewPaneContent, verificationFileNamePrefix: "NavigationViewLeftPaneContent");

                Log.Comment($"Verify visual tree for NavigationViewTopPaneContent");
                var topNavViewPaneContent = SetupNavigationViewPaneContent(NavigationViewPaneDisplayMode.Top);
                visualTreeVerifier.VerifyVisualTreeNoException(root: topNavViewPaneContent, verificationFileNamePrefix: "NavigationViewTopPaneContent");

                Log.Comment($"Verify visual tree for NavigationViewHierarchy");
                var hierarchyNavViewPaneContent = SetupNavigationViewHierarchy(NavigationViewPaneDisplayMode.Left);
                visualTreeVerifier.VerifyVisualTreeNoException(root: hierarchyNavViewPaneContent, verificationFileNamePrefix: "NavigationViewHierarchy");
            }
        }

        [TestMethod]
        public void VerifyAutoSuggestBoxCanBeClearedByVisualStateSetter()
        {
            // Regression test for https://github.com/microsoft/microsoft-ui-xaml/issues/2640
            UserControl root = null;
            NavigationView navView = null;
            AutoSuggestBox box = null;

            RunOnUIThread.Execute(() =>
            {
                root = (UserControl)XamlReader.Load(@"
                    <UserControl
                        xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                        xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                        xmlns:controls='using:Microsoft.UI.Xaml.Controls'>
                        <Grid>
                            <VisualStateManager.VisualStateGroups>
                                <VisualStateGroup x:Name='TestStates'>
                                    <VisualState x:Name='WithBox' />
                                    <VisualState x:Name='NoBox'>
                                        <VisualState.Setters>
                                            <Setter Target='navView.AutoSuggestBox' Value='{x:Null}' />
                                        </VisualState.Setters>
                                    </VisualState>
                                </VisualStateGroup>
                            </VisualStateManager.VisualStateGroups>
                            <controls:NavigationView x:Name='navView' PaneDisplayMode='LeftCompact' IsPaneOpen='False' Width='800' Height='600'>
                                <controls:NavigationView.AutoSuggestBox>
                                    <AutoSuggestBox x:Name='box' PlaceholderText='Search' />
                                </controls:NavigationView.AutoSuggestBox>
                            </controls:NavigationView>
                        </Grid>
                    </UserControl>");
                navView = (NavigationView)root.FindName("navView");
                box = (AutoSuggestBox)root.FindName("box");
                Content = root;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            Action<bool, string> verifyAutoSuggestBoxState = (bool expectBox, string message) =>
            {
                Log.Comment(message);
                bool isTop = navView.PaneDisplayMode == NavigationViewPaneDisplayMode.Top;
                var presenter = (ContentControl)VisualTreeUtils.FindVisualChildByName(navView, isTop ? "TopPaneAutoSuggestBoxPresenter" : "PaneAutoSuggestBoxPresenter");
                var area = (FrameworkElement)VisualTreeUtils.FindVisualChildByName(navView, isTop ? "TopPaneAutoSuggestArea" : "AutoSuggestArea");
                var searchButton = (FrameworkElement)VisualTreeUtils.FindVisualChildByName(navView, "PaneAutoSuggestButton");
                var expectedVisibility = expectBox ? Visibility.Visible : Visibility.Collapsed;

                Verify.AreEqual(expectBox ? box : null, navView.AutoSuggestBox, "NavigationView.AutoSuggestBox");
                Verify.AreEqual(expectBox ? box : null, presenter.Content, "AutoSuggestBox presenter content");
                if (expectBox)
                {
                    // The ClosedCompact state collapses the presenter, so it only (re)hosts its content once it's visible and measured.
                    if (presenter.Visibility == Visibility.Visible)
                    {
                        Verify.IsTrue(IsAncestorOf(presenter, box), "AutoSuggestBox is hosted in the presenter");
                    }
                }
                else
                {
                    Verify.IsFalse(IsAncestorOf(presenter, box), "AutoSuggestBox is not hosted in the presenter");
                    Verify.IsNull(VisualTreeHelper.GetParent(box), "AutoSuggestBox is removed from the visual tree");
                }
                Verify.AreEqual(expectedVisibility, area.Visibility, "AutoSuggestBox area visibility");
                if (!isTop)
                {
                    // In closed LeftCompact the box is replaced by the search button, which lives inside the area.
                    Verify.AreEqual(expectBox, IsVisibleUpTo(searchButton, navView), "Search button is shown only when there is an AutoSuggestBox");
                }
            };

            RunOnUIThread.Execute(() =>
            {
                verifyAutoSuggestBoxState(true, "Initial state: AutoSuggestBox is set");
                Verify.IsTrue(VisualStateManager.GoToState(root, "NoBox", false));
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
                verifyAutoSuggestBoxState(false, "After going to NoBox: the {x:Null} setter clears AutoSuggestBox");

                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.Top;
                Content.UpdateLayout();
                verifyAutoSuggestBoxState(false, "Top mode while in NoBox: AutoSuggestBox stays cleared");

                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.LeftCompact;
                Content.UpdateLayout();
                Verify.IsTrue(VisualStateManager.GoToState(root, "WithBox", false));
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
                verifyAutoSuggestBoxState(true, "After going back to WithBox: AutoSuggestBox is restored");

                navView.IsPaneOpen = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
                var presenter = (ContentControl)VisualTreeUtils.FindVisualChildByName(navView, "PaneAutoSuggestBoxPresenter");
                Verify.AreEqual(Visibility.Visible, presenter.Visibility, "Open pane shows the AutoSuggestBox presenter");
                Verify.IsTrue(IsAncestorOf(presenter, box), "Open pane hosts the restored AutoSuggestBox in the presenter");
            });
        }

        [TestMethod]
        public void VerifyTemplateStaticResourceConverterSurvivesMergedDictionaryRemoval()
        {
            ControlTemplate template = null;
            ResourceDictionary tempDict = null;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    tempDict = (ResourceDictionary)XamlReader.Load(@"
                        <ResourceDictionary
                            xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                            xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                            xmlns:primitives='using:Microsoft.UI.Xaml.Controls.Primitives'>
                            <primitives:CornerRadiusFilterConverter x:Key='TempRightCornerRadiusFilterConverter' Filter='Right' />
                        </ResourceDictionary>");
                    Application.Current.Resources.MergedDictionaries.Add(tempDict);

                    template = (ControlTemplate)XamlReader.Load(@"
                        <ControlTemplate
                            xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                            xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                            TargetType='ContentControl'>
                            <Grid x:Name='TemplateGrid'
                                CornerRadius='{Binding Source={ThemeResource OverlayCornerRadius}, Converter={StaticResource TempRightCornerRadiusFilterConverter}}' />
                        </ControlTemplate>");

                    var first = new ContentControl { Template = template };
                    Content = first;
                    Content.UpdateLayout();

                    Content = null;
                    Application.Current.Resources.MergedDictionaries.Remove(tempDict);
                    tempDict = null;
                });
                IdleSynchronizer.Wait();

                GC.Collect();
                GC.WaitForPendingFinalizers();
                GC.Collect();

                RunOnUIThread.Execute(() =>
                {
                    var second = new ContentControl { Template = template };
                    Content = second;
                    Content.UpdateLayout();
                    var grid = (Grid)VisualTreeUtils.FindVisualChildByName(second, "TemplateGrid");
                    Verify.IsNotNull(grid);
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (tempDict != null)
                    {
                        Application.Current.Resources.MergedDictionaries.Remove(tempDict);
                    }
                });
            }
        }

        private static bool IsAncestorOf(DependencyObject ancestor, DependencyObject element)
        {
            for (var current = VisualTreeHelper.GetParent(element); current != null; current = VisualTreeHelper.GetParent(current))
            {
                if (current == ancestor)
                {
                    return true;
                }
            }
            return false;
        }

        private static bool IsVisibleUpTo(UIElement element, UIElement root)
        {
            for (DependencyObject current = element; current != null && current != root; current = VisualTreeHelper.GetParent(current))
            {
                if (current is UIElement uiElement && uiElement.Visibility != Visibility.Visible)
                {
                    return false;
                }
            }
            return true;
        }

        private const string BackButtonStylesFromAppScopeXaml = @"
            <StackPanel
                xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                <Button x:Name='normalButton' Style='{StaticResource NavigationBackButtonNormalStyle}' />
                <Button x:Name='smallButton' Style='{StaticResource NavigationBackButtonSmallStyle}' />
            </StackPanel>";

        private FrameworkElement LoadIntoContent(string xaml)
        {
            FrameworkElement root = null;
            RunOnUIThread.Execute(() =>
            {
                root = (FrameworkElement)XamlReader.Load(xaml);
                Content = root;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();
            return root;
        }

        private static FrameworkElement GetBackButtonGlyph(Button button)
        {
            // The close button is collapsed in Left mode, so its template isn't applied by layout.
            button.ApplyTemplate();
            var glyph = (FrameworkElement)VisualTreeUtils.FindVisualChildByName(button, "Content");
            Verify.IsNotNull(glyph, button.Name + " has a template part named 'Content'");
            return glyph;
        }

        [TestMethod]
        [TestProperty("Description", "NavigationBackButtonNormalStyle used from app XAML gets the controls style, not the stale framework copy (#9536).")]
        public void VerifyNavigationBackButtonNormalStyleFromAppScopeUsesControlsStyle()
        {
            VerifyNavigationBackButtonNormalStyleFromAppScopeHelper();
        }

        [TestMethod]
        [TestProperty("Data:XamlOptionalChanges", "{DefaultStyleOptimizations:false}")]
        [TestProperty("Description", "Same as VerifyNavigationBackButtonNormalStyleFromAppScopeUsesControlsStyle, with the non-optimized (OldStyles) resources.")]
        public void VerifyNavigationBackButtonNormalStyleFromAppScopeUsesControlsStyle_OldStyles()
        {
            VerifyNavigationBackButtonNormalStyleFromAppScopeHelper();
        }

        private void VerifyNavigationBackButtonNormalStyleFromAppScopeHelper()
        {
            var root = LoadIntoContent(BackButtonStylesFromAppScopeXaml);
            RunOnUIThread.Execute(() =>
            {
                var normalButton = (Button)root.FindName("normalButton");
                var glyph = GetBackButtonGlyph(normalButton);
                Verify.IsTrue(glyph is AnimatedIcon, "NavigationBackButtonNormalStyle draws its glyph with an AnimatedIcon, actual: " + glyph.GetType().Name);
                Verify.AreEqual(new Thickness(4, 2, 4, 2), normalButton.Margin, "NavigationBackButtonNormalStyle Margin");
                Verify.AreNotEqual(new CornerRadius(0), normalButton.CornerRadius, "NavigationBackButtonNormalStyle has rounded corners");
            });
        }

        [TestMethod]
        [TestProperty("Description", "NavigationBackButtonSmallStyle used from app XAML doesn't draw a bigger glyph than NavigationBackButtonNormalStyle (#8636).")]
        public void VerifyNavigationBackButtonSmallStyleFromAppScopeIsNotBiggerThanNormal()
        {
            VerifyNavigationBackButtonSmallStyleFromAppScopeHelper();
        }

        [TestMethod]
        [TestProperty("Data:XamlOptionalChanges", "{DefaultStyleOptimizations:false}")]
        [TestProperty("Description", "Same as VerifyNavigationBackButtonSmallStyleFromAppScopeIsNotBiggerThanNormal, with the non-optimized (OldStyles) resources.")]
        public void VerifyNavigationBackButtonSmallStyleFromAppScopeIsNotBiggerThanNormal_OldStyles()
        {
            VerifyNavigationBackButtonSmallStyleFromAppScopeHelper();
        }

        private void VerifyNavigationBackButtonSmallStyleFromAppScopeHelper()
        {
            var root = LoadIntoContent(BackButtonStylesFromAppScopeXaml);
            RunOnUIThread.Execute(() =>
            {
                var normalButton = (Button)root.FindName("normalButton");
                var smallButton = (Button)root.FindName("smallButton");
                var normalGlyph = GetBackButtonGlyph(normalButton);
                var smallGlyph = GetBackButtonGlyph(smallButton);
                Log.Comment($"Normal glyph {normalGlyph.GetType().Name} {normalGlyph.ActualWidth}x{normalGlyph.ActualHeight}, FontSize {normalButton.FontSize}; " +
                    $"Small glyph {smallGlyph.GetType().Name} {smallGlyph.ActualWidth}x{smallGlyph.ActualHeight}, FontSize {smallButton.FontSize}");

                Verify.IsLessThanOrEqual(smallGlyph.ActualWidth, normalGlyph.ActualWidth, "Small back button glyph width <= Normal back button glyph width");
                Verify.AreEqual(normalButton.FontSize, smallButton.FontSize, "Small and Normal back button FontSize");
                Verify.IsTrue(smallGlyph is AnimatedIcon, "NavigationBackButtonSmallStyle draws its glyph with an AnimatedIcon, actual: " + smallGlyph.GetType().Name);
                Verify.AreEqual(new Thickness(4, 2, 0, 2), smallButton.Margin, "NavigationBackButtonSmallStyle Margin");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Pins the intended behavior: NavigationBackButtonNormalStyle/SmallStyle from app XAML always draw the animated back icon at NavigationView's back button size, even with custom Content/FontSize (the old framework copies drew Content as a FontIcon glyph).")]
        public void VerifyNavigationBackButtonStylesFromAppScopeIgnoreCustomContentAndFontSize()
        {
            var root = LoadIntoContent(@"
                <StackPanel
                    xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                    xmlns:controls='using:Microsoft.UI.Xaml.Controls'>
                    <controls:NavigationView x:Name='navView' IsBackButtonVisible='Visible' PaneDisplayMode='Left' Width='400' Height='200' />
                    <Button x:Name='normalButton' Style='{StaticResource NavigationBackButtonNormalStyle}' Content='&#xE72A;' FontSize='24' />
                    <Button x:Name='smallButton' Style='{StaticResource NavigationBackButtonSmallStyle}' Content='&#xE72A;' FontSize='10' />
                </StackPanel>");

            RunOnUIThread.Execute(() =>
            {
                var navViewBackButton = (Button)VisualTreeUtils.FindVisualChildByName((NavigationView)root.FindName("navView"), "NavigationViewBackButton");
                var navViewGlyph = GetBackButtonGlyph(navViewBackButton);

                foreach (var name in new[] { "normalButton", "smallButton" })
                {
                    var button = (Button)root.FindName(name);
                    var glyph = GetBackButtonGlyph(button);
                    Log.Comment($"{name}: glyph {glyph.GetType().Name} {glyph.ActualWidth}x{glyph.ActualHeight}, button {button.ActualWidth}x{button.ActualHeight}, Margin {button.Margin}");
                    Verify.IsTrue(glyph is AnimatedIcon, name + " draws the animated back icon even with custom Content, actual: " + glyph.GetType().Name);
                    Verify.IsNull(VisualTreeUtils.FindVisualChildByType<FontIcon>(button), name + " has no FontIcon showing the custom Content glyph");
                    Verify.AreEqual(navViewGlyph.ActualWidth, glyph.ActualWidth, name + " glyph width matches NavigationView's back button");
                    Verify.AreEqual(navViewGlyph.ActualHeight, glyph.ActualHeight, name + " glyph height matches NavigationView's back button");
                    Verify.AreEqual(navViewBackButton.ActualHeight, button.ActualHeight, name + " height matches NavigationView's back button");
                }

                Verify.AreEqual(navViewBackButton.Margin, ((Button)root.FindName("normalButton")).Margin, "Normal style Margin matches NavigationView's back button (Left mode)");
                Verify.AreEqual(new Thickness(4, 2, 0, 2), ((Button)root.FindName("smallButton")).Margin, "Small style Margin");
            });
        }

        [TestMethod]
        [TestProperty("Description", "A NavigationView template defined in app XAML that references NavigationBackButtonNormalStyle gets the same back/close button style as the default template (#10973).")]
        public void VerifyNavigationViewTemplateFromAppScopeUsesControlsBackButtonStyle()
        {
            var root = LoadIntoContent(@"
                <StackPanel
                    xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                    xmlns:controls='using:Microsoft.UI.Xaml.Controls'>
                    <controls:NavigationView x:Name='defaultNavView' IsBackButtonVisible='Visible' PaneDisplayMode='Left' Width='400' Height='200' />
                    <controls:NavigationView x:Name='appTemplatedNavView' IsBackButtonVisible='Visible' PaneDisplayMode='Left' Width='400' Height='200'>
                        <controls:NavigationView.Style>
                            <Style TargetType='controls:NavigationView'>
                                <Setter Property='Template'>
                                    <Setter.Value>
                                        <ControlTemplate TargetType='controls:NavigationView'>
                                            <Grid>
                                                <StackPanel HorizontalAlignment='Left' VerticalAlignment='Top'>
                                                    <Button x:Name='NavigationViewBackButton' Style='{StaticResource NavigationBackButtonNormalStyle}' />
                                                    <Button x:Name='NavigationViewCloseButton' Style='{StaticResource NavigationBackButtonNormalStyle}' />
                                                </StackPanel>
                                                <SplitView x:Name='RootSplitView' DisplayMode='Inline'
                                                    IsPaneOpen='{Binding RelativeSource={RelativeSource TemplatedParent}, Path=IsPaneOpen, Mode=TwoWay}' />
                                            </Grid>
                                        </ControlTemplate>
                                    </Setter.Value>
                                </Setter>
                            </Style>
                        </controls:NavigationView.Style>
                    </controls:NavigationView>
                </StackPanel>");

            RunOnUIThread.Execute(() =>
            {
                var defaultNavView = (NavigationView)root.FindName("defaultNavView");
                var appTemplatedNavView = (NavigationView)root.FindName("appTemplatedNavView");

                var defaultBackButton = (Button)VisualTreeUtils.FindVisualChildByName(defaultNavView, "NavigationViewBackButton");
                Verify.IsNotNull(defaultBackButton, "Default template back button");
                Verify.IsTrue(GetBackButtonGlyph(defaultBackButton) is AnimatedIcon, "Default template back button draws an AnimatedIcon");

                foreach (var partName in new[] { "NavigationViewBackButton", "NavigationViewCloseButton" })
                {
                    var button = (Button)VisualTreeUtils.FindVisualChildByName(appTemplatedNavView, partName);
                    Verify.IsNotNull(button, "App template " + partName);
                    var glyph = GetBackButtonGlyph(button);
                    Verify.IsTrue(glyph is AnimatedIcon, "App template " + partName + " draws its glyph with an AnimatedIcon, actual: " + glyph.GetType().Name);
                    Verify.AreEqual(defaultBackButton.Margin, button.Margin, "App template " + partName + " Margin matches the default template");
                    Verify.AreEqual(defaultBackButton.CornerRadius, button.CornerRadius, "App template " + partName + " CornerRadius matches the default template");
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Negative control: page and Application resources that define NavigationBackButtonNormalStyle still win over the built-in style.")]
        public void VerifyAppOverridesOfNavigationBackButtonStyleStillWin()
        {
            var root = LoadIntoContent(@"
                <StackPanel
                    xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                    <StackPanel.Resources>
                        <Style x:Key='NavigationBackButtonNormalStyle' TargetType='Button'>
                            <Setter Property='Tag' Value='PageOverride' />
                        </Style>
                    </StackPanel.Resources>
                    <Button x:Name='pageButton' Style='{StaticResource NavigationBackButtonNormalStyle}' />
                </StackPanel>");
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("PageOverride", ((Button)root.FindName("pageButton")).Tag, "Page resource override wins");
            });

            const string appKey = "NavigationBackButtonSmallStyle";
            RunOnUIThread.Execute(() =>
            {
                var appOverride = new Style(typeof(Button));
                appOverride.Setters.Add(new Setter(FrameworkElement.TagProperty, "AppOverride"));
                Application.Current.Resources[appKey] = appOverride;
            });
            try
            {
                root = LoadIntoContent(BackButtonStylesFromAppScopeXaml);
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual("AppOverride", ((Button)root.FindName("smallButton")).Tag, "Application.Resources override wins");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => Application.Current.Resources.Remove(appKey));
            }
        }

        [TestMethod]
        [TestProperty("Description", "Negative control: PaneToggleButtonStyle (already in XamlControlsResources) resolves to the controls style from app XAML.")]
        public void VerifyPaneToggleButtonStyleFromAppScopeUsesControlsStyle()
        {
            var root = LoadIntoContent(@"
                <StackPanel
                    xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                    <Button x:Name='toggleButton' Style='{StaticResource PaneToggleButtonStyle}' />
                </StackPanel>");
            RunOnUIThread.Execute(() =>
            {
                var icon = VisualTreeUtils.FindVisualChildByName((Button)root.FindName("toggleButton"), "Icon");
                Verify.IsNotNull(icon, "PaneToggleButtonStyle template part 'Icon'");
                Verify.IsTrue(icon is AnimatedIcon, "PaneToggleButtonStyle draws an AnimatedIcon, actual: " + icon.GetType().Name);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Guard for #7048: the hamburger's bars are drawn on whole pixels of the 16x16 icon, so they only stay crisp if NavigationView lays the pane toggle button's icon out on whole pixels in the left pane modes.")]
        public void VerifyPaneToggleButtonIconIsOnWholePixels()
        {
            foreach (var mode in new[] { NavigationViewPaneDisplayMode.Left, NavigationViewPaneDisplayMode.LeftCompact, NavigationViewPaneDisplayMode.LeftMinimal })
            {
                var navView = SetupNavigationView(mode);
                RunOnUIThread.Execute(() =>
                {
                    var toggleButton = (Button)VisualTreeUtils.FindVisualChildByName(navView, "TogglePaneButton");
                    var icon = (FrameworkElement)VisualTreeUtils.FindVisualChildByName(toggleButton, "Icon");
                    Verify.IsTrue(icon is AnimatedIcon, mode + ": the pane toggle button draws an AnimatedIcon");

                    var scale = icon.XamlRoot.RasterizationScale;
                    var origin = icon.TransformToVisual(null).TransformPoint(new global::Windows.Foundation.Point(0, 0));
                    Log.Comment(mode + ": icon at " + origin + ", " + icon.ActualWidth + "x" + icon.ActualHeight + ", RasterizationScale " + scale);
                    Verify.AreEqual(16.0, icon.ActualWidth, mode + ": icon width");
                    Verify.AreEqual(16.0, icon.ActualHeight, mode + ": icon height");
                    Verify.IsLessThan(Math.Abs(origin.X * scale - Math.Round(origin.X * scale)), 0.01, mode + ": icon X is on a whole pixel");
                    Verify.IsLessThan(Math.Abs(origin.Y * scale - Math.Round(origin.Y * scale)), 0.01, mode + ": icon Y is on a whole pixel");
                });
            }
        }

        [TestMethod]
        public void VerifyPaneDisplayModeAndDisplayModeMapping()
        {
            var navView = SetupNavigationView();
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(navView.DisplayMode, NavigationViewDisplayMode.Expanded);
                Verify.IsTrue(navView.IsPaneOpen, "Pane opened");
                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.Top;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(navView.DisplayMode, NavigationViewDisplayMode.Minimal, "Top Minimal");
                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.Left;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(navView.DisplayMode, NavigationViewDisplayMode.Expanded, "Left Expanded");
                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.LeftCompact;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(navView.DisplayMode, NavigationViewDisplayMode.Compact, "LeftCompact Compact");
                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.LeftMinimal;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(navView.DisplayMode, NavigationViewDisplayMode.Minimal, "LeftMinimal Minimal");
                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.Auto;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(navView.DisplayMode, NavigationViewDisplayMode.Expanded, "Auto Expanded");
                navView.Width = navView.ExpandedModeThresholdWidth - 10.0;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(navView.DisplayMode, NavigationViewDisplayMode.Compact, "Auto Compact");
                navView.Width = navView.CompactModeThresholdWidth - 10.0;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(navView.DisplayMode, NavigationViewDisplayMode.Minimal, "Auto Minimal");
            });
        }

        [TestMethod]
        public void VerifyPaneDisplayModeChangingPaneAccordingly()
        {
            var navView = SetupNavigationView();

            foreach (var paneDisplayMode in Enum.GetValues(typeof(NavigationViewPaneDisplayMode)))
            {
                RunOnUIThread.Execute(() =>
                {
                    navView.PaneDisplayMode = NavigationViewPaneDisplayMode.LeftMinimal;
                    navView.IsPaneOpen = false;
                    // Set it below threshold width for auto mode
                    navView.Width = navView.CompactModeThresholdWidth - 20;

                    Content.UpdateLayout();

                    navView.PaneDisplayMode = (NavigationViewPaneDisplayMode)paneDisplayMode;

                    Content.UpdateLayout();

                    // We only want to open the pane when explicitly set, otherwise it should be closed
                    // since we set the width below the threshold width
                    Verify.AreEqual((NavigationViewPaneDisplayMode)paneDisplayMode == NavigationViewPaneDisplayMode.Left, navView.IsPaneOpen);
                });
            }
        }

        [TestMethod]
        public void VerifyPaneDisplayModeAndIsPaneOpenInterplayOnNavViewLaunch()
        {
            Log.Comment("--- PaneDisplayMode: LeftMinimal ---");
            VerifyForPaneDisplayModeLeftMinimal();

            Log.Comment("--- PaneDisplayMode: LeftCompact ---");
            VerifyForPaneDisplayModeLeftCompact();

            Log.Comment("--- PaneDisplayMode: Left ---");
            VerifyForPaneDisplayModeLeft();

            Log.Comment("--- PaneDisplayMode: Auto ---");
            VerifyForPaneDisplayModeAuto();

            void VerifyForPaneDisplayModeLeftMinimal()
            {
                Log.Comment("Verify pane is closed when IsPaneOpen=true");
                var navView = SetupNavView(NavigationViewPaneDisplayMode.LeftMinimal, true);

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsFalse(navView.IsPaneOpen, "NavigationView pane should have been closed");
                });

                Log.Comment("Verify pane is closed when IsPaneOpen=false");
                navView = SetupNavView(NavigationViewPaneDisplayMode.LeftMinimal, false);

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsFalse(navView.IsPaneOpen, "NavigationView pane should have been closed");
                });
            }

            void VerifyForPaneDisplayModeLeftCompact()
            {
                Log.Comment("Verify pane is closed when IsPaneOpen=true");
                var navView = SetupNavView(NavigationViewPaneDisplayMode.LeftCompact, true);

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsFalse(navView.IsPaneOpen, "NavigationView pane should have been closed");
                });

                Log.Comment("Verify pane is closed when IsPaneOpen=false");
                navView = SetupNavView(NavigationViewPaneDisplayMode.LeftCompact, false);

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsFalse(navView.IsPaneOpen, "NavigationView pane should have been closed");
                });
            }

            void VerifyForPaneDisplayModeLeft()
            {
                Log.Comment("Verify pane is open when IsPaneOpen=true");
                var navView = SetupNavView(NavigationViewPaneDisplayMode.Left, true);

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(navView.IsPaneOpen, "NavigationView pane should have been open");
                });

                Log.Comment("Verify pane is closed when IsPaneOpen=false");
                navView = SetupNavView(NavigationViewPaneDisplayMode.Left, false);

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsFalse(navView.IsPaneOpen, "NavigationView pane should have been closed");
                });
            }

            void VerifyForPaneDisplayModeAuto()
            {
                Log.Comment("Verify pane is closed when launched in minimal state and IsPaneOpen=true");
                var navView = SetupNavView(NavigationViewPaneDisplayMode.Auto, true, NavigationViewDisplayMode.Minimal);

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsFalse(navView.IsPaneOpen, "NavigationView pane should have been closed");
                });

                Log.Comment("Verify pane is closed when launched in compact state and IsPaneOpen=true");
                navView = SetupNavView(NavigationViewPaneDisplayMode.Auto, true, NavigationViewDisplayMode.Compact);

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsFalse(navView.IsPaneOpen, "NavigationView pane should have been closed");
                });

                Log.Comment("Verify pane is open when launched in expanded state and IsPaneOpen=true");
                navView = SetupNavView(NavigationViewPaneDisplayMode.Auto, true, NavigationViewDisplayMode.Expanded);

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(navView.IsPaneOpen, "NavigationView pane should have been open");
                });

                Log.Comment("Verify pane is closed when launched in minimal state and IsPaneOpen=false");
                navView = SetupNavView(NavigationViewPaneDisplayMode.Auto, false, NavigationViewDisplayMode.Minimal);

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsFalse(navView.IsPaneOpen, "NavigationView pane should have been closed");
                });

                Log.Comment("Verify pane is closed when launched in compact state and IsPaneOpen=false");
                navView = SetupNavView(NavigationViewPaneDisplayMode.Auto, false, NavigationViewDisplayMode.Compact);

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsFalse(navView.IsPaneOpen, "NavigationView pane should have been closed");
                });

                Log.Comment("Verify pane is closed when launched in expanded state and IsPaneOpen=false");
                navView = SetupNavView(NavigationViewPaneDisplayMode.Auto, false, NavigationViewDisplayMode.Expanded);

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsFalse(navView.IsPaneOpen, "NavigationView pane should have been closed");
                });
            }

            NavigationView SetupNavView(NavigationViewPaneDisplayMode paneDisplayMode, bool isPaneOpen, NavigationViewDisplayMode displayMode = NavigationViewDisplayMode.Expanded)
            {
                NavigationView navView = null;
                RunOnUIThread.Execute(() =>
                {
                    navView = new NavigationView();
                    navView.MenuItems.Add(new NavigationViewItem() { Content = "MenuItem" });

                    navView.PaneDisplayMode = paneDisplayMode;
                    navView.IsPaneOpen = isPaneOpen;
                    navView.ExpandedModeThresholdWidth = 600.0;
                    navView.CompactModeThresholdWidth = 400.0;

                    if (paneDisplayMode == NavigationViewPaneDisplayMode.Auto)
                    {
                        switch (displayMode)
                        {
                            case NavigationViewDisplayMode.Minimal:
                                navView.Width = navView.CompactModeThresholdWidth - 10.0;
                                break;
                            case NavigationViewDisplayMode.Compact:
                                navView.Width = navView.ExpandedModeThresholdWidth - 10.0;
                                break;
                            case NavigationViewDisplayMode.Expanded:
                                navView.Width = navView.ExpandedModeThresholdWidth + 10.0;
                                break;
                        }
                    }

                    Content = navView;
                });

                IdleSynchronizer.Wait();
                return navView;
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies IsPaneOpen=false set before PaneDisplayMode=Left is respected on launch (GitHub #7609).")]
        public void VerifyIsPaneOpenFalseRespectedWhenSetBeforePaneDisplayModeLeft()
        {
            Log.Comment("Code: IsPaneOpen=false, then PaneDisplayMode=Left");
            VerifyLaunchState(() =>
            {
                var navView = new NavigationView();
                navView.MenuItems.Add(new NavigationViewItem() { Content = "MenuItem" });
                navView.IsPaneOpen = false;
                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.Left;
                return navView;
            }, expectedIsPaneOpen: false);

            Log.Comment("XAML: IsPaneOpen='False' PaneDisplayMode='Left'");
            VerifyLaunchState(() =>
            {
                return (NavigationView)XamlReader.Load(@"
                    <controls:NavigationView
                        xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                        xmlns:controls='using:Microsoft.UI.Xaml.Controls'
                        IsPaneOpen='False'
                        PaneDisplayMode='Left'>
                        <controls:NavigationView.MenuItems>
                            <controls:NavigationViewItem Content='MenuItem' />
                        </controls:NavigationView.MenuItems>
                    </controls:NavigationView>");
            }, expectedIsPaneOpen: false);

            Log.Comment("Code: IsPaneOpen=false, PaneDisplayMode=LeftCompact, then PaneDisplayMode=Left");
            VerifyLaunchState(() =>
            {
                var navView = new NavigationView();
                navView.MenuItems.Add(new NavigationViewItem() { Content = "MenuItem" });
                navView.IsPaneOpen = false;
                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.LeftCompact;
                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.Left;
                return navView;
            }, expectedIsPaneOpen: false);

            Log.Comment("Code: IsPaneOpen not set, PaneDisplayMode=Left (default open pane is unchanged)");
            VerifyLaunchState(() =>
            {
                var navView = new NavigationView();
                navView.MenuItems.Add(new NavigationViewItem() { Content = "MenuItem" });
                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.Left;
                return navView;
            }, expectedIsPaneOpen: true);

            Log.Comment("Code: IsPaneOpen=false, PaneDisplayMode=Left, then IsPaneOpen=true before load (open wins)");
            VerifyLaunchState(() =>
            {
                var navView = new NavigationView();
                navView.MenuItems.Add(new NavigationViewItem() { Content = "MenuItem" });
                navView.IsPaneOpen = false;
                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.Left;
                navView.IsPaneOpen = true;
                return navView;
            }, expectedIsPaneOpen: true);

            Log.Comment("Code: IsPaneOpen=false, PaneDisplayMode=LeftCompact, then Auto launching in Expanded");
            VerifyLaunchState(() =>
            {
                var navView = new NavigationView();
                navView.MenuItems.Add(new NavigationViewItem() { Content = "MenuItem" });
                navView.IsPaneOpen = false;
                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.LeftCompact;
                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.Auto;
                navView.ExpandedModeThresholdWidth = 600.0;
                navView.CompactModeThresholdWidth = 400.0;
                navView.Width = 610.0;
                return navView;
            }, expectedIsPaneOpen: false);

            Log.Comment("Runtime: after launching closed, LeftCompact -> Left opens the pane (post-template PaneDisplayMode change still clears the force-close flag)");
            var launchedNavViewCompact = VerifyLaunchState(() =>
            {
                var navView = new NavigationView();
                navView.MenuItems.Add(new NavigationViewItem() { Content = "MenuItem" });
                navView.IsPaneOpen = false;
                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.Left;
                return navView;
            }, expectedIsPaneOpen: false);

            RunOnUIThread.Execute(() => launchedNavViewCompact.PaneDisplayMode = NavigationViewPaneDisplayMode.LeftCompact);
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => launchedNavViewCompact.PaneDisplayMode = NavigationViewPaneDisplayMode.Left);
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(launchedNavViewCompact.IsPaneOpen, "NavigationView.IsPaneOpen after runtime LeftCompact -> Left");
                var splitView = VisualTreeUtils.FindVisualChildByName(launchedNavViewCompact, "RootSplitView") as SplitView;
                Verify.IsTrue(splitView.IsPaneOpen, "RootSplitView.IsPaneOpen after runtime LeftCompact -> Left");
            });

            Log.Comment("Runtime: after launching closed, LeftMinimal -> Left opens the pane (by-design explicit OpenPane in UpdatePaneDisplayMode)");
            var launchedNavView = VerifyLaunchState(() =>
            {
                var navView = new NavigationView();
                navView.MenuItems.Add(new NavigationViewItem() { Content = "MenuItem" });
                navView.IsPaneOpen = false;
                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.Left;
                return navView;
            }, expectedIsPaneOpen: false);

            RunOnUIThread.Execute(() => launchedNavView.PaneDisplayMode = NavigationViewPaneDisplayMode.LeftMinimal);
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => launchedNavView.PaneDisplayMode = NavigationViewPaneDisplayMode.Left);
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(launchedNavView.IsPaneOpen, "Pane should open on a runtime LeftMinimal -> Left switch");
            });

            NavigationView VerifyLaunchState(Func<NavigationView> createNavView, bool expectedIsPaneOpen)
            {
                NavigationView navView = null;
                RunOnUIThread.Execute(() =>
                {
                    navView = createNavView();
                    Content = navView;
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(NavigationViewDisplayMode.Expanded, navView.DisplayMode);
                    Verify.AreEqual(expectedIsPaneOpen, navView.IsPaneOpen, "NavigationView.IsPaneOpen");

                    var splitView = VisualTreeUtils.FindVisualChildByName(navView, "RootSplitView") as SplitView;
                    Verify.IsNotNull(splitView);
                    Verify.AreEqual(expectedIsPaneOpen, splitView.IsPaneOpen, "RootSplitView.IsPaneOpen");
                });

                return navView;
            }
        }

        [TestMethod]
        [TestProperty("Description", "Re-templating a NavigationView whose pane the app closed (IsPaneOpen=false) keeps the pane closed when PaneDisplayMode doesn't change (GitHub #7609).")]
        public void VerifyRetemplateKeepsForceClosedPaneClosed()
        {
            foreach (var paneDisplayMode in new[] { NavigationViewPaneDisplayMode.Left, NavigationViewPaneDisplayMode.LeftCompact })
            {
                Log.Comment($"PaneDisplayMode={paneDisplayMode}");
                var navView = SetupForceClosedNavViewForRetemplate(paneDisplayMode);

                RunOnUIThread.Execute(() => navView.Template = LoadRetemplateTestTemplate());
                IdleSynchronizer.Wait();
                VerifyRetemplatedPaneState(navView, paneDisplayMode, expectedIsPaneOpen: false, "re-templating");

                RunOnUIThread.Execute(() => navView.Template = LoadRetemplateTestTemplate());
                IdleSynchronizer.Wait();
                VerifyRetemplatedPaneState(navView, paneDisplayMode, expectedIsPaneOpen: false, "re-templating again");
            }
        }

        [TestMethod]
        [TestProperty("Description", "A custom VisualStateManager that switches PaneDisplayMode LeftCompact -> Left while a new template is applied still clears the force-close flag, so the pane opens as it did before #7609.")]
        public void VerifyPaneDisplayModeChangeDuringRetemplateReopensPane()
        {
            var navView = SetupForceClosedNavViewForRetemplate(NavigationViewPaneDisplayMode.LeftCompact);
            RetemplateTestVisualStateManager vsm = null;
            RunOnUIThread.Execute(() =>
            {
                vsm = new RetemplateTestVisualStateManager();
                // The new template root template-binds this as its custom VisualStateManager while the template is
                // expanded, before NavigationView.OnApplyTemplate runs.
                navView.Tag = vsm;
                navView.Template = LoadRetemplateTestTemplate(bindCustomVisualStateManagerToTag: true);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNotNull(vsm.SwitchedInState, "The custom VisualStateManager should have switched PaneDisplayMode while the template was applied");
                Log.Comment($"PaneDisplayMode switched in GoToStateCore('{vsm.SwitchedInState}')");
            });
            VerifyRetemplatedPaneState(navView, NavigationViewPaneDisplayMode.Left, expectedIsPaneOpen: true, "LeftCompact -> Left during re-templating");
        }

        private NavigationView SetupForceClosedNavViewForRetemplate(NavigationViewPaneDisplayMode paneDisplayMode)
        {
            NavigationView navView = null;
            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView();
                navView.MenuItems.Add(new NavigationViewItem() { Content = "MenuItem" });
                navView.PaneDisplayMode = paneDisplayMode;
                navView.IsPaneOpen = false;
                Content = navView;
            });
            IdleSynchronizer.Wait();
            VerifyRetemplatedPaneState(navView, paneDisplayMode, expectedIsPaneOpen: false, "launch");
            return navView;
        }

        private static void VerifyRetemplatedPaneState(NavigationView navView, NavigationViewPaneDisplayMode expectedPaneDisplayMode, bool expectedIsPaneOpen, string step)
        {
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(expectedPaneDisplayMode, navView.PaneDisplayMode, $"PaneDisplayMode after {step}");
                Verify.AreEqual(expectedPaneDisplayMode == NavigationViewPaneDisplayMode.Left ? NavigationViewDisplayMode.Expanded : NavigationViewDisplayMode.Compact,
                    navView.DisplayMode, $"DisplayMode after {step}");
                Verify.AreEqual(expectedIsPaneOpen, navView.IsPaneOpen, $"NavigationView.IsPaneOpen after {step}");

                var splitView = VisualTreeUtils.FindVisualChildByName(navView, "RootSplitView") as SplitView;
                Verify.IsNotNull(splitView);
                Verify.AreEqual(expectedIsPaneOpen, splitView.IsPaneOpen, $"RootSplitView.IsPaneOpen after {step}");
            });
        }

        // A new, minimal ControlTemplate instance with the parts the pane open/close logic uses. It has no menu ItemsRepeater:
        // re-applying a template with one while MenuItems holds NavigationViewItem instances hits a chk-build ItemsRepeater
        // assert (VirtualizationInfo::MoveOwnershipToLayoutFromElementFactory). Optionally template-binds the root's custom
        // VisualStateManager to the NavigationView's Tag.
        private static ControlTemplate LoadRetemplateTestTemplate(bool bindCustomVisualStateManagerToTag = false)
        {
            var customVisualStateManagerAttribute = bindCustomVisualStateManagerToTag ? "VisualStateManager.CustomVisualStateManager='{TemplateBinding Tag}'" : "";
            return (ControlTemplate)XamlReader.Load($@"
                <ControlTemplate
                    xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                    xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                    xmlns:controls='using:Microsoft.UI.Xaml.Controls'
                    TargetType='controls:NavigationView'>
                    <Grid {customVisualStateManagerAttribute}>
                        <VisualStateManager.VisualStateGroups>
                            <VisualStateGroup x:Name='ClosedCompactGroup'>
                                <VisualState x:Name='NotClosedCompact' />
                                <VisualState x:Name='ClosedCompact' />
                            </VisualStateGroup>
                        </VisualStateManager.VisualStateGroups>
                        <SplitView x:Name='RootSplitView' DisplayMode='Inline'
                            IsPaneOpen='{{Binding RelativeSource={{RelativeSource TemplatedParent}}, Path=IsPaneOpen, Mode=TwoWay}}' />
                    </Grid>
                </ControlTemplate>");
        }
        [TestMethod]
        public void VerifyDefaultsAndBasicSetting()
        {
            NavigationView navView = null;
            Rectangle footer = null;
            TextBlock header = null;
            Setter styleSetter = null;
            Style hamburgerStyle = null;

            RunOnUIThread.Execute(() =>
            {
                footer = new Rectangle();
                footer.Height = 40;

                header = new TextBlock();
                header.Text = "Header";

                styleSetter = new Setter();
                styleSetter.Property = FrameworkElement.MinHeightProperty;
                styleSetter.Value = "80";
                hamburgerStyle = new Style();

                navView = new NavigationView();

                // Verify Defaults
                Verify.IsTrue(navView.IsPaneOpen);
                Verify.AreEqual(641, navView.CompactModeThresholdWidth);
                Verify.AreEqual(1008, navView.ExpandedModeThresholdWidth);
                Verify.IsNull(navView.PaneFooter);
                Verify.IsNull(navView.Header);
                Verify.IsTrue(navView.IsSettingsVisible);
                Verify.IsTrue(navView.IsPaneToggleButtonVisible);
                Verify.IsTrue(navView.IsTitleBarAutoPaddingEnabled);
                Verify.IsTrue(navView.AlwaysShowHeader);
                Verify.AreEqual(48, navView.CompactPaneLength);
                Verify.AreEqual(320, navView.OpenPaneLength);
                Verify.IsNull(navView.PaneToggleButtonStyle);
                Verify.AreEqual(0, navView.MenuItems.Count);
                Verify.AreEqual(NavigationViewDisplayMode.Minimal, navView.DisplayMode);
                Verify.AreEqual("", navView.PaneTitle);
                Verify.IsFalse(navView.IsBackEnabled);
                Verify.AreEqual(NavigationViewBackButtonVisible.Auto, navView.IsBackButtonVisible);

                // Verify basic setters
                navView.IsPaneOpen = true;
                navView.CompactModeThresholdWidth = 500;
                navView.ExpandedModeThresholdWidth = 1000;
                navView.PaneFooter = footer;
                navView.Header = header;
                navView.IsSettingsVisible = false;
                navView.IsPaneToggleButtonVisible = false;
                navView.IsTitleBarAutoPaddingEnabled = false;
                navView.AlwaysShowHeader = false;
                navView.CompactPaneLength = 40;
                navView.OpenPaneLength = 300;
                navView.PaneToggleButtonStyle = hamburgerStyle;
                navView.PaneTitle = "ChangedTitle";
                navView.IsBackEnabled = true;
                navView.IsBackButtonVisible = NavigationViewBackButtonVisible.Visible;
                // TODO(test adding a MenuItem programmatically)
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(navView.IsPaneOpen);
                Verify.AreEqual(500, navView.CompactModeThresholdWidth);
                Verify.AreEqual(1000, navView.ExpandedModeThresholdWidth);
                Verify.AreEqual(footer, navView.PaneFooter);
                Verify.AreEqual(header, navView.Header);
                Verify.IsFalse(navView.IsSettingsVisible);
                Verify.IsFalse(navView.IsPaneToggleButtonVisible);
                Verify.IsFalse(navView.IsTitleBarAutoPaddingEnabled);
                Verify.IsFalse(navView.AlwaysShowHeader);
                Verify.AreEqual(40, navView.CompactPaneLength);
                Verify.AreEqual(300, navView.OpenPaneLength);
                Verify.AreEqual(hamburgerStyle, navView.PaneToggleButtonStyle);
                Verify.AreEqual("ChangedTitle", navView.PaneTitle);
                Verify.IsTrue(navView.IsBackEnabled);
                Verify.AreEqual(NavigationViewBackButtonVisible.Visible, navView.IsBackButtonVisible);

                // Verify nullable values
                navView.PaneFooter = null;
                navView.Header = null;
                navView.PaneToggleButtonStyle = null;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(navView.PaneFooter);
                Verify.IsNull(navView.Header);
                Verify.IsNull(navView.PaneToggleButtonStyle);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the pane toggle button has its full width on first render and follows CompactPaneLength (#5854, #9034).")]
        public void VerifyPaneToggleButtonWidthOnFirstRender()
        {
            // PaneDisplayMode == null means "leave the default (Auto) untouched": setting PaneDisplayMode,
            // even to Auto, initializes the pane button widths early and hides the bug.
            var testCases = new[] {
                new { PaneDisplayMode = (NavigationViewPaneDisplayMode?)null, Width = 1200.0 }, // Expanded, pane open
                new { PaneDisplayMode = (NavigationViewPaneDisplayMode?)null, Width = 800.0 },  // Compact, pane closed
                new { PaneDisplayMode = (NavigationViewPaneDisplayMode?)null, Width = 500.0 },  // Minimal, pane closed
                new { PaneDisplayMode = (NavigationViewPaneDisplayMode?)NavigationViewPaneDisplayMode.Left, Width = 1200.0 },
                new { PaneDisplayMode = (NavigationViewPaneDisplayMode?)NavigationViewPaneDisplayMode.LeftCompact, Width = 1200.0 },
                new { PaneDisplayMode = (NavigationViewPaneDisplayMode?)NavigationViewPaneDisplayMode.LeftMinimal, Width = 1200.0 },
            };

            foreach (var testCase in testCases)
            {
                Log.Comment("Verifying PaneDisplayMode: " + (testCase.PaneDisplayMode?.ToString() ?? "default") + ", Width: " + testCase.Width);

                NavigationView navView = null;
                RunOnUIThread.Execute(() =>
                {
                    // No PaneTitle: with a PaneTitle the toggle button is stretched to OpenPaneLength instead.
                    navView = new NavigationView();
                    if (testCase.PaneDisplayMode.HasValue)
                    {
                        navView.PaneDisplayMode = testCase.PaneDisplayMode.Value;
                    }
                    navView.MenuItems.Add(new NavigationViewItem() { Content = "Item", Icon = new SymbolIcon(Symbol.Home) });
                    navView.Width = testCase.Width;
                    navView.Height = 600.0;
                    Content = navView;
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var toggleButton = (Button)VisualTreeUtils.FindVisualChildByName(navView, "TogglePaneButton");
                    Verify.IsNotNull(toggleButton);
                    Log.Comment("DisplayMode: " + navView.DisplayMode + ", IsPaneOpen: " + navView.IsPaneOpen);
                    Verify.AreEqual(navView.CompactPaneLength, toggleButton.ActualWidth, "TogglePaneButton should be CompactPaneLength wide on first render");

                    navView.CompactPaneLength = 60.0;
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var toggleButton = (Button)VisualTreeUtils.FindVisualChildByName(navView, "TogglePaneButton");
                    Verify.AreEqual(60.0, toggleButton.ActualWidth, "TogglePaneButton should follow CompactPaneLength changes");
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that with a PaneTitle the pane toggle button follows runtime OpenPaneLength and NavigationView width changes.")]
        public void VerifyPaneToggleButtonWidthFollowsOpenPaneLengthWithPaneTitle()
        {
            NavigationView navView = null;
            RunOnUIThread.Execute(() =>
            {
                // With a PaneTitle and the pane open, the toggle button is stretched to the effective OpenPaneLength.
                navView = new NavigationView();
                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.Left;
                navView.PaneTitle = "Title";
                navView.OpenPaneLength = 250.0;
                navView.MenuItems.Add(new NavigationViewItem() { Content = "Item", Icon = new SymbolIcon(Symbol.Home) });
                navView.Width = 1200.0;
                navView.Height = 600.0;
                Content = navView;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var toggleButton = (Button)VisualTreeUtils.FindVisualChildByName(navView, "TogglePaneButton");
                Verify.IsNotNull(toggleButton);
                Verify.IsTrue(navView.IsPaneOpen);
                Verify.AreEqual(250.0, toggleButton.Width, "TogglePaneButton should be OpenPaneLength wide on first render");

                navView.OpenPaneLength = 280.0;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var toggleButton = (Button)VisualTreeUtils.FindVisualChildByName(navView, "TogglePaneButton");
                Verify.AreEqual(280.0, toggleButton.Width, "TogglePaneButton should follow OpenPaneLength changes");

                // A NavigationView narrower than OpenPaneLength clamps the effective open pane length to its width.
                navView.Width = 200.0;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var toggleButton = (Button)VisualTreeUtils.FindVisualChildByName(navView, "TogglePaneButton");
                Verify.AreEqual(200.0, toggleButton.Width, "TogglePaneButton should follow the clamped open pane length");
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that an OpenPaneLength smaller than the close button does not give the pane toggle button a negative width.")]
        public void VerifyPaneToggleButtonWidthIsNotNegativeWithSmallOpenPaneLength()
        {
            NavigationView navView = null;
            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView();
                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.LeftMinimal;
                navView.PaneTitle = "Title";
                navView.CompactPaneLength = 24.0;
                navView.IsBackButtonVisible = NavigationViewBackButtonVisible.Visible;
                navView.MenuItems.Add(new NavigationViewItem() { Content = "Item", Icon = new SymbolIcon(Symbol.Home) });
                navView.Width = 1200.0;
                navView.Height = 600.0;
                Content = navView;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                navView.IsPaneOpen = true;
            });
            IdleSynchronizer.Wait();

            // The open overlay (LeftMinimal) pane shows the 40px close button, so the toggle button width is
            // OpenPaneLength - 40, which is negative here. Both steps re-compute it while the pane stays open.
            var steps = new (string Name, Action Change, double ExpectedWidth)[] {
                ("OpenPaneLength = 32", () => navView.OpenPaneLength = 32.0, 0.0),
                ("CompactPaneLength = 28", () => navView.CompactPaneLength = 28.0, 0.0),
            };

            foreach (var step in steps)
            {
                RunOnUIThread.Execute(() =>
                {
                    Log.Comment(step.Name);
                    try
                    {
                        step.Change();
                    }
                    catch (Exception e)
                    {
                        Verify.Fail(step.Name + " threw: " + e.Message);
                    }
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var toggleButton = (Button)VisualTreeUtils.FindVisualChildByName(navView, "TogglePaneButton");
                    Verify.IsNotNull(toggleButton);
                    Log.Comment("IsPaneOpen: " + navView.IsPaneOpen + ", TogglePaneButton.Width: " + toggleButton.Width);
                    Verify.IsTrue(navView.IsPaneOpen);
                    Verify.AreEqual(step.ExpectedWidth, toggleButton.Width, "TogglePaneButton.Width should be OpenPaneLength - 40 clamped to 0");
                });
                IdleSynchronizer.Wait();
            }

            RunOnUIThread.Execute(() =>
            {
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        [TestMethod]
        public void VerifyValuesCoercion()
        {
            RunOnUIThread.Execute(() =>
            {
                NavigationView navView = new NavigationView();

                navView.CompactModeThresholdWidth = -1;
                navView.ExpandedModeThresholdWidth = -1;
                navView.CompactPaneLength = -1;
                navView.OpenPaneLength = -1;

                Verify.AreEqual(0, navView.CompactModeThresholdWidth, "Should coerce negative CompactModeThresholdWidth values to 0");
                Verify.AreEqual(0, navView.ExpandedModeThresholdWidth, "Should coerce negative ExpandedModeThresholdWidth values to 0");
                Verify.AreEqual(0, navView.CompactPaneLength, "Should coerce negative CompactPaneLength values to 0");
                Verify.AreEqual(0, navView.OpenPaneLength, "Should coerce negative OpenPaneLength values to 0");
            });
        }

        [TestMethod]
        public void VerifyPaneProperties()
        {
            RunOnUIThread.Execute(() =>
            {
                NavigationView navView = new NavigationView();

                // These properties are template-bound to SplitView properties, so testing getters/setters should be sufficient
                navView.IsPaneOpen = false;
                navView.CompactPaneLength = 100.0;
                navView.OpenPaneLength = 200.0;

                Verify.AreEqual(false, navView.IsPaneOpen);
                Verify.AreEqual(100.0, navView.CompactPaneLength);
                Verify.AreEqual(200.0, navView.OpenPaneLength);

                navView.IsPaneOpen = true;
                Verify.AreEqual(true, navView.IsPaneOpen);
            });
        }

        [TestMethod]
        public void VerifyUnrealizedChildInitiallySelected()
        {
            foreach (var mode in new[] { NavigationViewPaneDisplayMode.Left, NavigationViewPaneDisplayMode.Top })
            {
                NavigationView navView = null;
                NavigationViewItem parent = null;
                NavigationViewItem child = null;
                RunOnUIThread.Execute(() =>
                {
                    navView = (NavigationView)XamlReader.Load(
                        "<NavigationView xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' " +
                        "Width='1000' Height='600'><NavigationView.MenuItems>" +
                        "<NavigationViewItem Content='Parent'><NavigationViewItem.MenuItems>" +
                        "<NavigationViewItem Content='Child' IsSelected='True' />" +
                        "</NavigationViewItem.MenuItems></NavigationViewItem>" +
                        "</NavigationView.MenuItems></NavigationView>");
                    navView.PaneDisplayMode = mode;
                    parent = (NavigationViewItem)navView.MenuItems[0];
                    child = (NavigationViewItem)parent.MenuItems[0];
                    Content = navView;
                });
                DrainLowPriorityDispatcherQueue();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(child, navView.SelectedItem);
                    Verify.IsNull(VisualTreeHelper.GetParent(child));
                    Verify.IsTrue(parent.IsChildSelected);
                    Verify.IsFalse(parent.IsExpanded);
                });
            }
        }

        [TestMethod]
        public void VerifyUnrealizedChildSelectionChanges()
        {
            foreach (var mode in new[] { NavigationViewPaneDisplayMode.Left, NavigationViewPaneDisplayMode.Top })
            {
                foreach (var sourceKind in new[] { "MenuItems", "Collection", "ItemsSourceView" })
                {
                    var navView = SetupNavigationView(mode);
                    var children = new ObservableCollection<object>();
                    NavigationViewItem parent = null;
                    NavigationViewItem child = null;
                    RunOnUIThread.Execute(() =>
                    {
                        parent = (NavigationViewItem)navView.MenuItems[0];
                        child = new NavigationViewItem { Content = "Unrealized child" };
                        if (sourceKind != "MenuItems")
                        {
                            parent.MenuItemsSource = sourceKind == "ItemsSourceView" ? new ItemsSourceView(children) : children;
                            children.Add(child);
                        }
                        else
                        {
                            parent.MenuItems.Add(child);
                        }
                    });
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.IsNull(VisualTreeHelper.GetParent(child));
                        child.IsSelected = true;
                        Verify.AreEqual(child, navView.SelectedItem);
                        Verify.IsTrue(parent.IsChildSelected);
                        Verify.IsFalse(parent.IsExpanded);
                        Verify.IsNull(VisualTreeHelper.GetParent(child));

                        child.IsSelected = false;
                        Verify.IsNull(navView.SelectedItem);
                        Verify.IsFalse(parent.IsChildSelected);

                        if (sourceKind != "MenuItems")
                        {
                            children.Remove(child);
                        }
                        else
                        {
                            parent.MenuItems.Remove(child);
                        }
                        navView.SelectedItem = parent;
                        child.IsSelected = true;
                        Verify.AreEqual(parent, navView.SelectedItem, "A removed child must not select itself in its former NavigationView.");
                    });
                }
            }
        }

        [TestMethod]
        public void VerifyFooterRootPrecedesUnrealizedChildSelection()
        {
            NavigationView navView = null;
            NavigationViewItem child = null;
            NavigationViewItem footerRoot = null;
            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView { Width = 1000, Height = 600, PaneDisplayMode = NavigationViewPaneDisplayMode.Left };
                var parent = new NavigationViewItem { Content = "Parent" };
                child = new NavigationViewItem { Content = "Child", IsSelected = true };
                parent.MenuItems.Add(child);
                navView.MenuItems.Add(parent);
                footerRoot = new NavigationViewItem { Content = "Footer", IsSelected = true };
                navView.FooterMenuItems.Add(footerRoot);
                Content = navView;
            });
            DrainLowPriorityDispatcherQueue();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(footerRoot, navView.SelectedItem);
                Verify.IsTrue(footerRoot.IsSelected);
                Verify.IsFalse(child.IsSelected, "Only the first preselected item stays selected.");
            });
        }

        [TestMethod]
        public void VerifyChildAddedToUnrealizedMenuItemsSourceIsSelected()
        {
            var navView = SetupNavigationView(NavigationViewPaneDisplayMode.Left);
            var children = new ObservableCollection<object>();
            NavigationViewItem added = null;
            RunOnUIThread.Execute(() =>
            {
                var parent = (NavigationViewItem)navView.MenuItems[0];
                children.Add(new NavigationViewItem { Content = "Existing" });
                parent.MenuItemsSource = children;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                added = new NavigationViewItem { Content = "Added", IsSelected = true };
                children.Add(added);
            });
            DrainLowPriorityDispatcherQueue();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(VisualTreeHelper.GetParent(added));
                Verify.AreEqual(added, navView.SelectedItem);
            });
        }

        [TestMethod]
        public void VerifyRemovedBoundContainerIsSelectedResetCompletes()
        {
            NavigationView navView = null;
            ObservableCollection<Category> categories = null;
            Category removed = null;
            bool containerDeselected = false;
            ManualResetEvent loadedEvent = new(false);

            RunOnUIThread.Execute(() =>
            {
                removed = new("Menu Item 2", "MI2", "Icon", null, false);
                categories = new ObservableCollection<Category> {
                    new("Menu Item 1", "MI1", "Icon", null, false),
                    removed
                };

                navView = new NavigationView {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                    MenuItemsSource = categories,
                    MenuItemTemplate = (DataTemplate)XamlReader.Load(@"
<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
  <NavigationViewItem Content='{Binding Content}' IsSelected='{Binding SelectsOnInvoked, Mode=TwoWay}'/>
</DataTemplate>")
                };

                navView.Loaded += (sender, args) => loadedEvent.Set();
                Content = navView;
            });

            loadedEvent.WaitOne();
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() => navView.SelectedItem = removed);
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var container = (NavigationViewItem)navView.ContainerFromMenuItem(removed);
                Verify.IsTrue(container.IsSelected);
                // Clearing the removed container's DataContext resets its bound IsSelected while it is still in the repeater.
                container.RegisterPropertyChangedCallback(NavigationViewItem.IsSelectedProperty, (sender, dp) => containerDeselected = !container.IsSelected);
                categories.Remove(removed);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(containerDeselected);
                Verify.IsNull(navView.SelectedItem);
            });
        }

        [TestMethod]
        public void VerifySingleSelection()
        {
            string navItemPresenter1CurrentState = string.Empty;
            string navItemPresenter2CurrentState = string.Empty;
            NavigationView navView = null;
            NavigationViewItem menuItem1 = null;
            NavigationViewItem menuItem2 = null;

            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView();
                Content = navView;

                menuItem1 = new NavigationViewItem();
                menuItem2 = new NavigationViewItem();
                menuItem1.Content = "Item 1";
                menuItem2.Content = "Item 2";

                navView.MenuItems.Add(menuItem1);
                navView.MenuItems.Add(menuItem2);
                navView.Width = 1008; // forces the control into Expanded mode so that the menu renders
                Content.UpdateLayout();

                var menuItemLayoutRoot = VisualTreeHelper.GetChild(menuItem1, 0) as FrameworkElement;
                var navItemPresenter = VisualTreeHelper.GetChild(menuItemLayoutRoot, 0) as FrameworkElement;
                var navItemPresenterLayoutRoot = VisualTreeHelper.GetChild(navItemPresenter, 0) as FrameworkElement;
                var statesGroups = VisualStateManager.GetVisualStateGroups(navItemPresenterLayoutRoot);

                foreach (var visualStateGroup in statesGroups)
                {
                    Log.Comment($"VisualStateGroup1: Name={visualStateGroup.Name}, CurrentState={visualStateGroup.CurrentState.Name}");

                    visualStateGroup.CurrentStateChanged += (object sender, VisualStateChangedEventArgs e) =>
                    {
                        Log.Comment($"VisualStateChangedEventArgs1: Name={e.Control.Name}, OldState={e.OldState.Name}, NewState={e.NewState.Name}");
                        navItemPresenter1CurrentState = e.NewState.Name;
                    };
                }

                menuItemLayoutRoot = VisualTreeHelper.GetChild(menuItem2, 0) as FrameworkElement;
                navItemPresenter = VisualTreeHelper.GetChild(menuItemLayoutRoot, 0) as FrameworkElement;
                navItemPresenterLayoutRoot = VisualTreeHelper.GetChild(navItemPresenter, 0) as FrameworkElement;
                statesGroups = VisualStateManager.GetVisualStateGroups(navItemPresenterLayoutRoot);

                foreach (var visualStateGroup in statesGroups)
                {
                    Log.Comment($"VisualStateGroup2: Name={visualStateGroup.Name}, CurrentState={visualStateGroup.CurrentState.Name}");

                    visualStateGroup.CurrentStateChanged += (object sender, VisualStateChangedEventArgs e) =>
                    {
                        Log.Comment($"VisualStateChangedEventArgs2: Name={e.Control.Name}, OldState={e.OldState.Name}, NewState={e.NewState.Name}");
                        navItemPresenter2CurrentState = e.NewState.Name;
                    };
                }

                Verify.IsFalse(menuItem1.IsSelected);
                Verify.IsFalse(menuItem2.IsSelected);
                Verify.AreEqual(null, navView.SelectedItem);

                menuItem1.IsSelected = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Selected", navItemPresenter1CurrentState);
                Verify.AreEqual(string.Empty, navItemPresenter2CurrentState);

                Verify.IsTrue(menuItem1.IsSelected);
                Verify.IsFalse(menuItem2.IsSelected);
                Verify.AreEqual(menuItem1, navView.SelectedItem);

                menuItem2.IsSelected = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Normal", navItemPresenter1CurrentState);
                Verify.AreEqual("Selected", navItemPresenter2CurrentState);

                Verify.IsTrue(menuItem2.IsSelected);
                Verify.IsFalse(menuItem1.IsSelected, "MenuItem1 should have been deselected when MenuItem2 was selected");
                Verify.AreEqual(menuItem2, navView.SelectedItem);
            });
        }

        [TestMethod]
        public void VerifyChildSelectionIndicatorUsesAncestorResourcesInFlyout()
        {
            foreach (var mode in new[] { NavigationViewPaneDisplayMode.Left, NavigationViewPaneDisplayMode.Top })
            {
                Grid root = null;
                NavigationView navView = null;
                NavigationViewItem parent = null;
                NavigationViewItem child = null;

                RunOnUIThread.Execute(() =>
                {
                    root = (Grid)XamlReader.Load(@"
<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
      xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
    <Grid.Resources>
        <ResourceDictionary>
            <ResourceDictionary.ThemeDictionaries>
                <ResourceDictionary x:Key='Light'>
                    <SolidColorBrush x:Key='NavigationViewSelectionIndicatorForeground' Color='Red'/>
                </ResourceDictionary>
                <ResourceDictionary x:Key='Default'>
                    <SolidColorBrush x:Key='NavigationViewSelectionIndicatorForeground' Color='Blue'/>
                </ResourceDictionary>
            </ResourceDictionary.ThemeDictionaries>
        </ResourceDictionary>
    </Grid.Resources>
    <NavigationView x:Name='NavView' IsSettingsVisible='False'>
        <NavigationView.MenuItems>
            <NavigationViewItem Content='Parent' Icon='Home'>
                <NavigationViewItem.MenuItems>
                    <NavigationViewItem Content='Child'/>
                </NavigationViewItem.MenuItems>
            </NavigationViewItem>
        </NavigationView.MenuItems>
    </NavigationView>
</Grid>");
                    root.RequestedTheme = ElementTheme.Light;
                    navView = (NavigationView)root.FindName("NavView");
                    navView.PaneDisplayMode = mode;
                    navView.IsPaneOpen = true;
                    parent = (NavigationViewItem)navView.MenuItems[0];
                    child = (NavigationViewItem)parent.MenuItems[0];
                    Content = root;
                });
                IdleSynchronizer.Wait();

                if (mode == NavigationViewPaneDisplayMode.Left)
                {
                    RunOnUIThread.Execute(() =>
                    {
                        parent.IsExpanded = true;
                        navView.SelectedItem = child;
                    });
                    IdleSynchronizer.Wait();
                    RunOnUIThread.Execute(() =>
                    {
                        var indicator = (Rectangle)VisualTreeUtils.FindVisualChildByName(child, "SelectionIndicator");
                        Verify.AreEqual(Colors.Red, ((SolidColorBrush)indicator.Fill).Color);
                        parent.IsExpanded = false;
                        navView.IsPaneOpen = false;
                        navView.PaneDisplayMode = NavigationViewPaneDisplayMode.LeftCompact;
                    });
                    IdleSynchronizer.Wait();
                }

                RunOnUIThread.Execute(() =>
                {
                    parent.IsExpanded = true;
                    navView.SelectedItem = child;
                });
                IdleSynchronizer.Wait();

                foreach (var theme in new[] { ElementTheme.Light, ElementTheme.Dark, ElementTheme.Light })
                {
                    RunOnUIThread.Execute(() => root.RequestedTheme = theme);
                    IdleSynchronizer.Wait();
                    RunOnUIThread.Execute(() =>
                    {
                        var itemRoot = (Grid)VisualTreeUtils.FindVisualChildByName(parent, "NVIRootGrid");
                        var flyout = Microsoft.UI.Xaml.Controls.Primitives.FlyoutBase.GetAttachedFlyout(itemRoot);
                        Verify.IsTrue(flyout.IsOpen);
                        Verify.IsTrue(child.IsSelected);
                        var indicator = (Rectangle)VisualTreeUtils.FindVisualChildByName(child, "SelectionIndicator");
                        var expectedColor = theme == ElementTheme.Light ? Colors.Red : Colors.Blue;
                        Verify.AreEqual(expectedColor, ((SolidColorBrush)indicator.Fill).Color);
                        indicator.SetThemeResourceBinding(Rectangle.FillProperty, "NavigationViewSelectionIndicatorForeground");
                        Verify.AreEqual(expectedColor, ((SolidColorBrush)indicator.Fill).Color);
                    });
                }

                RunOnUIThread.Execute(() => parent.IsExpanded = false);
                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        public void VerifySelectionResetPreservesIndicatorOpacityTransition()
        {
            foreach (var mode in new[] { NavigationViewPaneDisplayMode.Left, NavigationViewPaneDisplayMode.Top })
            {
                var navView = SetupNavigationView(mode);
                NavigationViewItem first = null;
                NavigationViewItem second = null;
                Rectangle firstIndicator = null;
                Rectangle secondIndicator = null;
                ScalarTransition transition = null;

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsNull(navView.SelectedItem);
                    first = (NavigationViewItem)navView.MenuItems[0];
                    second = (NavigationViewItem)navView.MenuItems[1];
                    navView.SelectedItem = first;
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    firstIndicator = (Rectangle)VisualTreeUtils.FindVisualChildByName(first, "SelectionIndicator");
                    secondIndicator = (Rectangle)VisualTreeUtils.FindVisualChildByName(second, "SelectionIndicator");
                    Verify.IsNotNull(firstIndicator);
                    Verify.IsNotNull(secondIndicator);
                    transition = new ScalarTransition();
                    firstIndicator.OpacityTransition = transition;
                    secondIndicator.OpacityTransition = transition;
                    navView.SelectedItem = null;
                    Verify.AreEqual(0.0, firstIndicator.Opacity);
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() => navView.SelectedItem = second);
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsFalse(first.IsSelected);
                    Verify.IsTrue(second.IsSelected);
                    Verify.AreEqual(0.0, firstIndicator.Opacity);
                    Verify.AreEqual(1.0, secondIndicator.Opacity);
                    navView.SelectedItem = null;
                    Verify.AreEqual(0.0, secondIndicator.Opacity);
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() => navView.SelectedItem = first);
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(first, navView.SelectedItem);
                    Verify.IsTrue(first.IsSelected);
                    Verify.IsFalse(second.IsSelected);
                    Verify.AreEqual(1.0, firstIndicator.Opacity);
                    Verify.AreEqual(0.0, secondIndicator.Opacity);
                    Verify.AreEqual(transition, firstIndicator.OpacityTransition);
                    Verify.AreEqual(transition, secondIndicator.OpacityTransition);

                    // Clearing selection and selecting another item in the same tick must also stay reset-only.
                    navView.SelectedItem = null;
                    navView.SelectedItem = second;
                    Verify.AreEqual(second, navView.SelectedItem);
                    Verify.AreEqual(0.0, firstIndicator.Opacity);
                    Verify.AreEqual(1.0, secondIndicator.Opacity);
                    Verify.AreEqual(transition, firstIndicator.OpacityTransition);
                    Verify.AreEqual(transition, secondIndicator.OpacityTransition);
                });
            }
        }

        [TestMethod]
        public void VerifyClearingSelectedItemCancelsPendingTopOverflowIndicatorAnimation()
        {
            NavigationView navView = null;
            NavigationViewItem overflowItem = null;
            Button overflowButton = null;

            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                    IsSettingsVisible = false,
                    IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                    Width = 300,
                    Height = 200
                };
                for (int i = 0; i < 6; i++)
                {
                    var item = new NavigationViewItem { Content = $"Overflow Test Item {i}" };
                    navView.MenuItems.Add(item);
                    if (i == 5)
                    {
                        overflowItem = item;
                    }
                }
                Content = navView;
                Content.UpdateLayout();
                overflowButton = (Button)VisualTreeUtils.FindVisualChildByName(navView, "TopNavOverflowButton");
                Verify.IsNotNull(overflowButton);
                Verify.AreEqual(Visibility.Visible, overflowButton.Visibility, "Precondition: items should overflow in Top mode.");
                overflowButton.Flyout.ShowAt(overflowButton);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(navView.SelectedItem);
                Verify.IsTrue(overflowItem.IsLoaded, "Precondition: overflow leaf should be prepared in open flyout.");
                overflowItem.IsSelected = true;
                navView.SelectedItem = null;
                Content.UpdateLayout();
            });
            DrainLowPriorityDispatcherQueue();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(navView.SelectedItem);
                Verify.IsFalse(overflowItem.IsSelected);
                foreach (NavigationViewItem item in navView.MenuItems)
                {
                    var indicator = VisualTreeUtils.FindVisualChildByName(item, "SelectionIndicator") as UIElement;
                    if (indicator != null)
                    {
                        Verify.AreEqual(0.0, indicator.Opacity, $"Indicator on '{item.Content}' must stay hidden after clearing selection.");
                    }
                }
            });
        }

        [TestMethod]
        public void VerifyProgrammaticSelectedItemPromotesTopOverflowItemAndShowsIndicator()
        {
            NavigationView navView = null;
            ItemsRepeater primaryRepeater = null;
            Button overflowButton = null;
            var items = new List<NavigationViewItem>();
            int itemInvokedCount = 0;
            int selectionChangedCount = 0;
            object lastSelectedItem = null;
            NavigationViewItemBase lastSelectedContainer = null;

            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                    IsSettingsVisible = false,
                    IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                    Width = 360,
                    Height = 200
                };
                for (int i = 1; i <= 9; i++)
                {
                    var item = new NavigationViewItem { Content = $"Menu Item{i}" };
                    items.Add(item);
                    navView.MenuItems.Add(item);
                }

                navView.ItemInvoked += (_, _) => itemInvokedCount++;
                navView.SelectionChanged += (_, args) =>
                {
                    selectionChangedCount++;
                    lastSelectedItem = args.SelectedItem;
                    lastSelectedContainer = args.SelectedItemContainer;
                };

                Content = navView;
                Content.UpdateLayout();
                overflowButton = (Button)VisualTreeUtils.FindVisualChildByName(navView, "TopNavOverflowButton");
                primaryRepeater = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost");
                Verify.IsNotNull(overflowButton);
                Verify.IsNotNull(primaryRepeater);
                Verify.AreEqual(Visibility.Visible, overflowButton.Visibility, "Precondition: items must overflow in Top mode.");
                Verify.IsNull(VisualTreeHelper.GetParent(items[items.Count - 1]), "Precondition: last item must start unrealized in overflow.");
            });
            IdleSynchronizer.Wait();

            // Step SelectedItem programmatically across all primary and overflow items, then wrap back to item 0,
            // without ever opening the overflow flyout.
            var sequence = new List<int> { 0, 1, 2, 3, 4, 5, 6, 7, 8, 0 };
            int expectedSelectionChanges = 0;
            foreach (int index in sequence)
            {
                var target = items[index];
                expectedSelectionChanges++;

                RunOnUIThread.Execute(() =>
                {
                    navView.SelectedItem = target;
                    Content.UpdateLayout();
                });
                DrainLowPriorityDispatcherQueue();
                WaitForSelectionIndicatorAnimation();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreSame(target, navView.SelectedItem, $"Step {index}: SelectedItem mismatch.");
                    Verify.IsTrue(target.IsSelected, $"Step {index}: target IsSelected must be true.");
                    Verify.AreSame(primaryRepeater, VisualTreeHelper.GetParent(target),
                        $"Step {index} ('{target.Content}'): programmatically selected overflow item must be promoted into TopNavMenuItemsHost.");

                    var targetIndicator = VisualTreeUtils.FindVisualChildByName(target, "SelectionIndicator") as UIElement;
                    Verify.IsNotNull(targetIndicator, $"Step {index}: promoted item must have a SelectionIndicator.");
                    Verify.AreEqual(1.0, targetIndicator.Opacity,
                        $"Step {index} ('{target.Content}'): promoted item SelectionIndicator must be visible on first selection.");

                    foreach (var other in items)
                    {
                        if (object.ReferenceEquals(other, target))
                        {
                            continue;
                        }

                        Verify.IsFalse(other.IsSelected, $"Step {index}: non-selected item '{other.Content}' must not be selected.");
                        var otherIndicator = VisualTreeUtils.FindVisualChildByName(other, "SelectionIndicator") as UIElement;
                        if (otherIndicator != null)
                        {
                            Verify.AreEqual(0.0, otherIndicator.Opacity,
                                $"Step {index}: non-selected item '{other.Content}' indicator must be hidden.");
                        }
                    }

                    Verify.AreEqual(0, itemInvokedCount, $"Step {index}: programmatic SelectedItem must not raise ItemInvoked.");
                    Verify.AreEqual(expectedSelectionChanges, selectionChangedCount, $"Step {index}: SelectionChanged count mismatch.");
                    Verify.AreSame(target, lastSelectedItem, $"Step {index}: SelectionChanged.SelectedItem mismatch.");
                    Verify.AreSame(target, lastSelectedContainer, $"Step {index}: SelectionChanged.SelectedItemContainer mismatch.");
                });
            }
        }

        [TestMethod]
        public void VerifyProgrammaticSelectedItemPromotesTopOverflowDataBoundItem()
        {
            NavigationView navView = null;
            ItemsRepeater primaryRepeater = null;
            Button overflowButton = null;
            var source = new List<string>();
            for (int i = 1; i <= 9; i++)
            {
                source.Add($"Data Item {i}");
            }

            int itemInvokedCount = 0;
            int selectionChangedCount = 0;
            object lastSelectedItem = null;
            NavigationViewItemBase lastSelectedContainer = null;

            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                    IsSettingsVisible = false,
                    IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                    Width = 360,
                    Height = 200,
                    MenuItemsSource = source
                };
                navView.ItemInvoked += (_, _) => itemInvokedCount++;
                navView.SelectionChanged += (_, args) =>
                {
                    selectionChangedCount++;
                    lastSelectedItem = args.SelectedItem;
                    lastSelectedContainer = args.SelectedItemContainer;
                };

                Content = navView;
                Content.UpdateLayout();
                overflowButton = (Button)VisualTreeUtils.FindVisualChildByName(navView, "TopNavOverflowButton");
                primaryRepeater = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost");
                Verify.IsNotNull(overflowButton);
                Verify.IsNotNull(primaryRepeater);
                Verify.AreEqual(Visibility.Visible, overflowButton.Visibility, "Precondition: data items must overflow in Top mode.");
                Verify.IsNull(navView.ContainerFromMenuItem(source[6]), "Precondition: source[6] must start unrealized in overflow.");
            });
            IdleSynchronizer.Wait();

            foreach (int index in new[] { 6, 8, 0 })
            {
                string target = source[index];
                RunOnUIThread.Execute(() =>
                {
                    navView.SelectedItem = target;
                    Content.UpdateLayout();
                });
                DrainLowPriorityDispatcherQueue();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(target, navView.SelectedItem);
                    var container = navView.ContainerFromMenuItem(target) as NavigationViewItem;
                    Verify.IsNotNull(container, $"Data item '{target}' must have a realized primary container.");
                    if (container != null)
                    {
                        Verify.AreSame(primaryRepeater, VisualTreeHelper.GetParent(container),
                            $"Data item '{target}' container must be promoted into TopNavMenuItemsHost.");
                        Verify.IsTrue(container.IsSelected);
                        var indicator = VisualTreeUtils.FindVisualChildByName(container, "SelectionIndicator") as UIElement;
                        Verify.IsNotNull(indicator);
                        if (indicator != null)
                        {
                            Verify.AreEqual(1.0, indicator.Opacity, $"Data item '{target}' indicator must be visible.");
                        }
                    }
                    Verify.AreEqual(0, itemInvokedCount, "Programmatic SelectedItem must not raise ItemInvoked.");
                    Verify.AreEqual(target, lastSelectedItem);
                    Verify.AreSame(container, lastSelectedContainer);
                });
            }

            RunOnUIThread.Execute(() => Verify.AreEqual(3, selectionChangedCount));
        }

        [TestMethod]
        public void VerifyProgrammaticSelectedItemPromotesTopOverflowHierarchicalParent()
        {
            NavigationView navView = null;
            ItemsRepeater primaryRepeater = null;
            NavigationViewItem overflowParent = null;
            NavigationViewItem overflowChild = null;

            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                    IsSettingsVisible = false,
                    IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                    Width = 360,
                    Height = 200
                };
                for (int i = 1; i <= 8; i++)
                {
                    var item = new NavigationViewItem { Content = $"Group Item {i}" };
                    if (i == 7)
                    {
                        overflowParent = item;
                        overflowChild = new NavigationViewItem { Content = "Nested Overflow Child" };
                        item.MenuItems.Add(overflowChild);
                    }
                    navView.MenuItems.Add(item);
                }

                Content = navView;
                Content.UpdateLayout();
                primaryRepeater = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost");
                Verify.IsNotNull(primaryRepeater);
                Verify.IsNull(VisualTreeHelper.GetParent(overflowParent), "Precondition: hierarchical parent must start in overflow.");
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                navView.SelectedItem = overflowChild;
                Content.UpdateLayout();
            });
            DrainLowPriorityDispatcherQueue();

            // Force an extra layout pass to confirm ShrinkTopNavigationSize keeps the selected child's parent in primary.
            RunOnUIThread.Execute(() =>
            {
                navView.InvalidateMeasure();
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreSame(overflowChild, navView.SelectedItem);
                Verify.IsTrue(overflowChild.IsSelected);
                Verify.AreSame(primaryRepeater, VisualTreeHelper.GetParent(overflowParent),
                    "Top-level parent of programmatically selected overflow child must stay promoted in TopNavMenuItemsHost.");
                var parentIndicator = VisualTreeUtils.FindVisualChildByName(overflowParent, "SelectionIndicator") as UIElement;
                Verify.IsNotNull(parentIndicator);
                Verify.AreEqual(1.0, parentIndicator.Opacity,
                    "Promoted parent of selected overflow child must display its SelectionIndicator.");
            });
        }

        [TestMethod]
        public void VerifyReentrantSelectedItemChangeFromTopOverflowClearsPendingIndicator()
        {
            NavigationView navView = null;
            NavigationViewItem primaryItem0 = null;
            NavigationViewItem overflowItem5 = null;
            NavigationViewItem overflowItem6 = null;

            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                    IsSettingsVisible = false,
                    IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                    Width = 300,
                    Height = 200
                };
                for (int i = 0; i < 8; i++)
                {
                    var item = new NavigationViewItem { Content = $"Reentrant Item {i}" };
                    navView.MenuItems.Add(item);
                    if (i == 0) primaryItem0 = item;
                    if (i == 5) overflowItem5 = item;
                    if (i == 6) overflowItem6 = item;
                }

                navView.SelectionChanged += (_, args) =>
                {
                    if (object.ReferenceEquals(args.SelectedItem, overflowItem5))
                    {
                        navView.SelectedItem = primaryItem0;
                    }
                    else if (object.ReferenceEquals(args.SelectedItem, overflowItem6))
                    {
                        navView.SelectedItem = null;
                    }
                };

                Content = navView;
                Content.UpdateLayout();
                Verify.IsNull(VisualTreeHelper.GetParent(overflowItem5), "Precondition: item 5 starts in overflow.");
                Verify.IsNull(VisualTreeHelper.GetParent(overflowItem6), "Precondition: item 6 starts in overflow.");
            });
            IdleSynchronizer.Wait();

            // Redirect overflow selection re-entrantly to primaryItem0.
            RunOnUIThread.Execute(() =>
            {
                navView.SelectedItem = overflowItem5;
                Content.UpdateLayout();
            });
            DrainLowPriorityDispatcherQueue();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreSame(primaryItem0, navView.SelectedItem);
                Verify.IsTrue(primaryItem0.IsSelected);
                Verify.IsFalse(overflowItem5.IsSelected);
                var primaryIndicator = VisualTreeUtils.FindVisualChildByName(primaryItem0, "SelectionIndicator") as UIElement;
                Verify.IsNotNull(primaryIndicator);
                Verify.AreEqual(1.0, primaryIndicator.Opacity, "Redirected primary item indicator must be lit.");
                var staleIndicator = VisualTreeUtils.FindVisualChildByName(overflowItem5, "SelectionIndicator") as UIElement;
                if (staleIndicator != null)
                {
                    Verify.AreEqual(0.0, staleIndicator.Opacity, "Superseded overflow item must not keep a lit indicator.");
                }
            });

            // Redirect overflow selection re-entrantly to null.
            RunOnUIThread.Execute(() =>
            {
                navView.SelectedItem = overflowItem6;
                Content.UpdateLayout();
            });
            DrainLowPriorityDispatcherQueue();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(navView.SelectedItem);
                foreach (NavigationViewItem item in navView.MenuItems)
                {
                    var indicator = VisualTreeUtils.FindVisualChildByName(item, "SelectionIndicator") as UIElement;
                    if (indicator != null)
                    {
                        Verify.AreEqual(0.0, indicator.Opacity, $"Indicator on '{item.Content}' must remain hidden after re-entrant clear.");
                    }
                }
            });
        }

        [TestMethod]
        public void VerifyProgrammaticSelectedItemWhileOverflowFlyoutOpenClosesFlyoutAndPromotesItem()
        {
            NavigationView navView = null;
            ItemsRepeater primaryRepeater = null;
            Button overflowButton = null;
            NavigationViewItem overflowLeaf = null;

            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                    IsSettingsVisible = false,
                    IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                    Width = 300,
                    Height = 200
                };
                for (int i = 0; i < 8; i++)
                {
                    var item = new NavigationViewItem { Content = $"Open Flyout Item {i}" };
                    navView.MenuItems.Add(item);
                    if (i == 6)
                    {
                        overflowLeaf = item;
                    }
                }

                Content = navView;
                Content.UpdateLayout();
                overflowButton = (Button)VisualTreeUtils.FindVisualChildByName(navView, "TopNavOverflowButton");
                primaryRepeater = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost");
                Verify.IsNotNull(overflowButton);
                Verify.IsNotNull(primaryRepeater);
                overflowButton.Flyout.ShowAt(overflowButton);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(overflowButton.Flyout.IsOpen, "Precondition: More flyout must be open.");
                navView.SelectedItem = overflowLeaf;
                Content.UpdateLayout();
            });
            DrainLowPriorityDispatcherQueue();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(overflowButton.Flyout.IsOpen, "Programmatic overflow promotion must dismiss the open More flyout.");
                Verify.AreSame(overflowLeaf, navView.SelectedItem);
                Verify.IsTrue(overflowLeaf.IsSelected);
                Verify.AreSame(primaryRepeater, VisualTreeHelper.GetParent(overflowLeaf));
                var indicator = VisualTreeUtils.FindVisualChildByName(overflowLeaf, "SelectionIndicator") as UIElement;
                Verify.IsNotNull(indicator);
                Verify.AreEqual(1.0, indicator.Opacity);
            });
        }

        [TestMethod]
        public void VerifyProgrammaticSelectedItemPromotesOverflowAfterParentThenLeafFlyoutSelection()
        {
            NavigationView navView = null;
            ItemsRepeater primaryRepeater = null;
            Button overflowButton = null;
            NavigationViewItem overflowParent = null;
            NavigationViewItem overflowLeaf1 = null;
            NavigationViewItem overflowLeaf2 = null;

            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                    IsSettingsVisible = false,
                    IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                    Width = 300,
                    Height = 200
                };
                for (int i = 0; i < 8; i++)
                {
                    var item = new NavigationViewItem { Content = $"Flyout Chain Item {i}" };
                    if (i == 5)
                    {
                        overflowParent = item;
                        item.MenuItems.Add(new NavigationViewItem { Content = "Parent Child" });
                    }
                    else if (i == 6)
                    {
                        overflowLeaf1 = item;
                    }
                    else if (i == 7)
                    {
                        overflowLeaf2 = item;
                    }
                    navView.MenuItems.Add(item);
                }

                Content = navView;
                Content.UpdateLayout();
                overflowButton = (Button)VisualTreeUtils.FindVisualChildByName(navView, "TopNavOverflowButton");
                primaryRepeater = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost");
                Verify.IsNotNull(overflowButton);
                Verify.IsNotNull(primaryRepeater);
                overflowButton.Flyout.ShowAt(overflowButton);
            });
            IdleSynchronizer.Wait();

            // Select an expandable overflow parent (sets deferred move), then select an overflow leaf in the same open flyout.
            RunOnUIThread.Execute(() =>
            {
                overflowParent.IsSelected = true;
                Verify.IsTrue(overflowButton.Flyout.IsOpen, "Selecting an overflow parent keeps More flyout open.");
                overflowLeaf1.IsSelected = true;
                Content.UpdateLayout();
            });
            DrainLowPriorityDispatcherQueue();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(overflowButton.Flyout.IsOpen, "Selecting an overflow leaf dismisses More flyout.");
                Verify.IsNull(VisualTreeHelper.GetParent(overflowLeaf2), "Precondition: second overflow leaf is still in overflow.");
                navView.SelectedItem = overflowLeaf2;
                Content.UpdateLayout();
            });
            DrainLowPriorityDispatcherQueue();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreSame(overflowLeaf2, navView.SelectedItem);
                Verify.IsTrue(overflowLeaf2.IsSelected);
                Verify.AreSame(primaryRepeater, VisualTreeHelper.GetParent(overflowLeaf2),
                    "Subsequent programmatic SelectedItem must still promote overflow items after parent-then-leaf flyout selection.");
                var indicator = VisualTreeUtils.FindVisualChildByName(overflowLeaf2, "SelectionIndicator") as UIElement;
                Verify.IsNotNull(indicator);
                Verify.AreEqual(1.0, indicator.Opacity);
            });
        }

        private sealed class MeasureCallbackPanel : Panel
        {
            public Action OnMeasure { get; set; }

            protected override global::Windows.Foundation.Size MeasureOverride(global::Windows.Foundation.Size availableSize)
            {
                OnMeasure?.Invoke();
                double width = 0;
                double height = 0;
                foreach (var child in Children)
                {
                    child.Measure(availableSize);
                    width = Math.Max(width, child.DesiredSize.Width);
                    height = Math.Max(height, child.DesiredSize.Height);
                }
                return new global::Windows.Foundation.Size(width, height);
            }

            public Action OnArrange { get; set; }

            protected override global::Windows.Foundation.Size ArrangeOverride(global::Windows.Foundation.Size finalSize)
            {
                OnArrange?.Invoke();
                foreach (var child in Children)
                {
                    child.Arrange(new global::Windows.Foundation.Rect(0, 0, finalSize.Width, finalSize.Height));
                }
                return finalSize;
            }
        }

        [TestMethod]
        public void VerifySelectedItemChangedDuringOverflowPromotionMeasureDoesNotPromotePreviousItem()
        {
            NavigationView navView = null;
            ItemsRepeater primaryRepeater = null;
            MeasureCallbackPanel measureHook = null;
            NavigationViewItem primaryItem0 = null;
            NavigationViewItem primaryItem1 = null;
            NavigationViewItem overflowItem = null;
            bool mutatedDuringMeasure = false;

            var loadedEvent = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                    IsSettingsVisible = false,
                    IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                    Width = 500,
                    Height = 200
                };

                measureHook = new MeasureCallbackPanel();
                measureHook.Children.Add(new TextBlock { Text = "Measure Item 0" });
                primaryItem0 = new NavigationViewItem { Content = measureHook };
                primaryItem1 = new NavigationViewItem { Content = "Measure Item 1" };
                navView.MenuItems.Add(primaryItem0);
                navView.MenuItems.Add(primaryItem1);
                for (int i = 2; i < 9; i++)
                {
                    var item = new NavigationViewItem { Content = $"Measure Item {i}" };
                    navView.MenuItems.Add(item);
                    if (i == 8)
                    {
                        overflowItem = item;
                    }
                }

                navView.Loaded += (_, _) => loadedEvent.Set();
                Content = navView;
                Content.UpdateLayout();

                primaryRepeater = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost");
                Verify.IsNotNull(primaryRepeater);
                Verify.AreSame(primaryRepeater, VisualTreeHelper.GetParent(primaryItem1), "Precondition: primaryItem1 starts in primary.");
                Verify.IsNull(VisualTreeHelper.GetParent(overflowItem), "Precondition: target item starts unrealized in overflow.");
            });
            Verify.IsTrue(loadedEvent.WaitOne(TimeSpan.FromSeconds(5)), "NavigationView should finish initial load before testing promotion.");

            RunOnUIThread.Execute(() =>
            {
                // Prime known widths by selecting item 0 first, then mutate SelectedItem during the
                // MeasureTopNavigationViewDesiredWidth pass inside PromoteOverflowItemToPrimary.
                navView.SelectedItem = primaryItem0;
                Content.UpdateLayout();

                measureHook.OnMeasure = () =>
                {
                    if (!mutatedDuringMeasure && object.ReferenceEquals(navView.SelectedItem, overflowItem))
                    {
                        mutatedDuringMeasure = true;
                        navView.SelectedItem = primaryItem1;
                    }
                };

                measureHook.InvalidateMeasure();
                navView.SelectedItem = overflowItem;
                Content.UpdateLayout();
            });

            DrainLowPriorityDispatcherQueue();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
                Verify.IsTrue(mutatedDuringMeasure, "Precondition: MeasureOverride callback must have mutated SelectedItem during promotion measure.");
                Verify.AreSame(primaryItem1, navView.SelectedItem, "New SelectedItem set during measure must win.");
                Verify.IsTrue(primaryItem1.IsSelected);
                Verify.IsFalse(overflowItem.IsSelected);
                Verify.IsNull(VisualTreeHelper.GetParent(overflowItem),
                    "Superseded overflow item must not be promoted into primary when SelectedItem changed during measure.");

                var activeIndicator = VisualTreeUtils.FindVisualChildByName(primaryItem1, "SelectionIndicator") as UIElement;
                Verify.IsNotNull(activeIndicator);
                Verify.AreEqual(1.0, activeIndicator.Opacity, "Active SelectedItem must show the selection indicator.");

                var staleIndicator = VisualTreeUtils.FindVisualChildByName(overflowItem, "SelectionIndicator") as UIElement;
                if (staleIndicator != null)
                {
                    Verify.AreEqual(0.0, staleIndicator.Opacity, "Superseded overflow item must not show the selection indicator.");
                }
            });
        }

        [TestMethod]
        public void VerifySelectedItemChangedDuringOverflowPromotionClearingStaysInPrimary()
        {
            NavigationView navView = null;
            ItemsRepeater primaryRepeater = null;
            NavigationViewItem wideOverflowItem = null;
            NavigationViewItem redirectTarget = null;
            var loaded = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                    IsSettingsVisible = false,
                    IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                    Width = 500,
                    Height = 200
                };
                for (int i = 0; i < 5; i++)
                {
                    navView.MenuItems.Add(new NavigationViewItem { Content = $"Item {i}", Width = 80 });
                }
                // The bar has no room for another 80px item, so promoting this one has to remove at least two of them.
                wideOverflowItem = new NavigationViewItem { Content = "Wide overflow item", Width = 200 };
                navView.MenuItems.Add(wideOverflowItem);
                navView.SelectedItem = navView.MenuItems[0];

                navView.Loaded += (_, _) => loaded.Set();
                Content = navView;
                Content.UpdateLayout();
            });
            Verify.IsTrue(loaded.WaitOne(TimeSpan.FromSeconds(5)), "NavigationView should finish initial load before testing promotion.");

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
                primaryRepeater = VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost") as ItemsRepeater;
                int primaryCount = primaryRepeater?.ItemsSourceView?.Count ?? 0;
                Verify.IsGreaterThanOrEqual(primaryCount, 3, "Precondition: at least three items start in primary.");
                Verify.IsNull(VisualTreeHelper.GetParent(wideOverflowItem), "Precondition: the wide item starts in overflow.");
                if (primaryCount < 3)
                {
                    return;
                }

                // Promotion removes items from the end of the bar, so this one is next in line when the last item is cleared.
                redirectTarget = primaryRepeater.ItemsSourceView.GetAt(primaryCount - 2) as NavigationViewItem;

                // The handler redirects on every clear, including those raised by the measure passes that follow.
                primaryRepeater.ElementClearing += (_, _) => navView.SelectedItem = redirectTarget;

                navView.SelectedItem = wideOverflowItem;
                Verify.AreSame(redirectTarget, navView.SelectedItem,
                    "Precondition: promotion must clear an item, and so redirect the selection, before the SelectedItem setter returns.");
                Content.UpdateLayout();
            });
            DrainLowPriorityDispatcherQueue();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNotNull(redirectTarget, "Precondition: the redirect target must be a primary NavigationViewItem.");
                if (redirectTarget == null)
                {
                    return;
                }

                Content.UpdateLayout();
                Verify.AreSame(redirectTarget, navView.SelectedItem, "New SelectedItem set from ElementClearing must win.");
                Verify.IsTrue(redirectTarget.IsSelected);
                Verify.IsFalse(wideOverflowItem.IsSelected);
                Verify.AreSame(primaryRepeater, VisualTreeHelper.GetParent(redirectTarget),
                    "New SelectedItem set from ElementClearing must stay in TopNavMenuItemsHost.");

                var indicator = VisualTreeUtils.FindVisualChildByName(redirectTarget, "SelectionIndicator") as UIElement;
                Verify.IsNotNull(indicator);
                if (indicator != null)
                {
                    Verify.AreEqual(1.0, indicator.Opacity, "New SelectedItem set from ElementClearing must show the selection indicator.");
                }
            });
        }

        [TestMethod]
        public void VerifyChildSelectedWhileOverflowPromotionMovesItsParentIsFound()
        {
            // Promoting an item in front of a parent changes the parent's index in the bar. A handler that selects an unrealized child
            // of that parent at this moment needs the new index to find it.
            NavigationView navView = null;
            Category child = null;
            Category parent = null;
            var categories = new ObservableCollection<Category>();
            bool selectedChild = false;
            var loaded = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                for (int i = 0; i < 9; i++)
                {
                    categories.Add(new Category($"Top Item {i}", $"TI{i}", "Icon", null, true));
                }
                child = new Category("Child", "C", "Icon", null, true);
                parent = new Category("Parent 9", "P9", "Icon", new ObservableCollection<Category> { child }, true);
                categories.Add(parent);

                navView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                    IsSettingsVisible = false,
                    IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                    Width = 500,
                    Height = 200,
                    MenuItemsSource = categories,
                    MenuItemTemplate = (DataTemplate)XamlReader.Load(@"
<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
  <NavigationViewItem Content='{Binding Content}' MenuItemsSource='{Binding Children}'/>
</DataTemplate>")
                };
                navView.Loaded += (_, _) => loaded.Set();
                Content = navView;
                Content.UpdateLayout();
            });
            Verify.IsTrue(loaded.WaitOne(TimeSpan.FromSeconds(5)));

            RunOnUIThread.Execute(() =>
            {
                // The parent is the last item, so it stays at the end of the bar until another item is promoted in front of it.
                navView.SelectedItem = parent;
                Content.UpdateLayout();
            });
            DrainLowPriorityDispatcherQueue();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
                var primaryRepeater = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost");
                var parentContainer = navView.ContainerFromMenuItem(parent) as NavigationViewItem;
                Verify.IsNotNull(parentContainer, "Precondition: the parent is in the bar.");
                Verify.IsNull(navView.ContainerFromMenuItem(categories[8]), "Precondition: the item in front of the parent is in overflow.");

                primaryRepeater.ElementIndexChanged += (_, args) =>
                {
                    if (!selectedChild && args.Element == parentContainer)
                    {
                        selectedChild = true;
                        navView.SelectedItem = child;
                    }
                };
                navView.SelectedItem = categories[8];
                Content.UpdateLayout();
            });
            DrainLowPriorityDispatcherQueue();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
                Verify.IsTrue(selectedChild, "Precondition: the promotion changes the parent's index.");
                Verify.AreSame(child, navView.SelectedItem, "The child selected by the handler must stay selected.");
                foreach (var category in categories)
                {
                    if (navView.ContainerFromMenuItem(category) is NavigationViewItem container)
                    {
                        Verify.AreEqual(category == parent, container.IsChildSelected, $"IsChildSelected of {category.Content}.");
                    }
                }
                Verify.IsNotNull(navView.ContainerFromMenuItem(parent), "The parent of the selected item must stay in the bar.");
            });
        }

        [TestMethod]
        public void VerifyChildOfItemLeavingTheBarIsFoundWhenSelectedDuringOverflowPromotion()
        {
            // Selecting the last item moves another one out of the bar. A handler selects a child of the item that leaves, when its container
            // is still in the repeater, but at the position where the promoted item is by now.
            NavigationView navView = null;
            CompiledTemplateItem leavingItem = null;
            var items = new ObservableCollection<CompiledTemplateItem>();
            var loaded = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                for (int i = 0; i < 9; i++)
                {
                    items.Add(new CompiledTemplateItem($"Item {i}", new CompiledTemplateItem($"Child of {i}")));
                }

                var page = new MUXControlsTestApp.NavigationViewCompiledTemplatesPage();
                navView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                    IsSettingsVisible = false,
                    IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                    Width = 500,
                    Height = 200,
                    MenuItemsSource = items,
                    MenuItemTemplate = (DataTemplate)page.Resources["UnboundIsSelectedTemplate"]
                };
                navView.Loaded += (_, _) => loaded.Set();
                page.Content = navView;
                Content = page;
                Content.UpdateLayout();
            });
            Verify.IsTrue(loaded.WaitOne(TimeSpan.FromSeconds(5)));

            RunOnUIThread.Execute(() =>
            {
                var itemOfContainer = items.Where(item => navView.ContainerFromMenuItem(item) != null).ToDictionary(item => (object)navView.ContainerFromMenuItem(item));
                Verify.IsFalse(itemOfContainer.ContainsValue(items[8]), "Precondition: the last item is in overflow.");

                var primaryRepeater = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost");
                primaryRepeater.ElementClearing += (_, args) =>
                {
                    if (leavingItem == null && itemOfContainer.TryGetValue(args.Element, out leavingItem))
                    {
                        navView.SelectedItem = leavingItem.Children[0];
                    }
                };
                navView.SelectedItem = items[8];
                Content.UpdateLayout();
            });
            DrainLowPriorityDispatcherQueue();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
                Verify.IsNotNull(leavingItem, "Precondition: an item leaves the bar.");
                Verify.AreEqual(leavingItem?.Children[0], navView.SelectedItem, "The child selected by the handler must stay selected.");
                Verify.IsNotNull(navView.ContainerFromMenuItem(leavingItem), "The parent of the selected child must be in the bar.");
                foreach (var item in items)
                {
                    if (navView.ContainerFromMenuItem(item) is NavigationViewItem container)
                    {
                        Verify.AreEqual(item == leavingItem, container.IsChildSelected, $"IsChildSelected of {item.Name}.");
                        Verify.AreEqual(false, container.IsSelected, $"IsSelected of {item.Name}.");
                    }
                }
            });
        }

        // Scenario: the last item of the bar has the focus, and the app selects an item of the overflow menu, for example for Back.
        // Expected: that item stays selected and nothing is invoked, also when the selection follows the focus. The focused item has to
        // leave the bar, so the focus goes to the button of the menu where it is now.
        [TestMethod]
        public void VerifyOverflowItemStaysSelectedWhenTheFocusedItemLeavesTheBar()
        {
            NavigationView navView = null;
            ItemsRepeater primaryRepeater = null;
            Button overflowButton = null;
            var items = new List<NavigationViewItem>();
            var invokedItems = new List<object>();

            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                    SelectionFollowsFocus = NavigationViewSelectionFollowsFocus.Enabled,
                    IsSettingsVisible = false,
                    IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                    Width = 400,
                    Height = 200
                };
                for (int i = 0; i < 10; i++)
                {
                    items.Add(new NavigationViewItem { Content = $"Item {i}" });
                    navView.MenuItems.Add(items[i]);
                }
                navView.ItemInvoked += (_, args) => invokedItems.Add(args.InvokedItem);
                Content = navView;
                Content.UpdateLayout();
                primaryRepeater = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost");
                overflowButton = (Button)VisualTreeUtils.FindVisualChildByName(navView, "TopNavOverflowButton");
            });
            IdleSynchronizer.Wait();

            // Once with the last item of the menu, and once with the first one.
            bool IsInBar(NavigationViewItem item) => object.ReferenceEquals(primaryRepeater, VisualTreeHelper.GetParent(item));
            foreach (bool selectLastItem in new[] { true, false })
            {
                NavigationViewItem focusedItem = null;
                NavigationViewItem overflowItem = null;
                RunOnUIThread.Execute(() =>
                {
                    focusedItem = items.Last(IsInBar);
                    overflowItem = selectLastItem ? items.Last() : items.First(item => !IsInBar(item));
                    navView.SelectedItem = focusedItem;
                    Verify.IsTrue(focusedItem.Focus(FocusState.Keyboard), "Precondition: the last item of the bar takes the focus.");
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsFalse(IsInBar(overflowItem), "Precondition: the other item is in the overflow menu.");
                    invokedItems.Clear();
                    navView.SelectedItem = overflowItem;
                });
                DrainLowPriorityDispatcherQueue();
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsFalse(IsInBar(focusedItem), $"Precondition: the focused item had to leave the bar (selectLastItem={selectLastItem}).");
                    Verify.IsTrue(IsInBar(overflowItem), $"The selected item should be in the bar (selectLastItem={selectLastItem}).");
                    Verify.AreSame(overflowItem, navView.SelectedItem, $"The item that the app selected should stay selected (selectLastItem={selectLastItem}).");
                    Verify.AreEqual(0, invokedItems.Count, $"No item should be invoked, but {string.Join(", ", invokedItems)} was (selectLastItem={selectLastItem}).");
                    Verify.AreSame(overflowButton, Microsoft.UI.Xaml.Input.FocusManager.GetFocusedElement(navView.XamlRoot), $"The overflow button should have the focus (selectLastItem={selectLastItem}).");
                });
            }
        }

        // Scenario: the user clicks or expands a parent in the overflow menu, and the app selects its child, in a handler or a moment later.
        // Expected: the menu stays open and shows the child. The parent moves into the bar when the menu closes, and it is collapsed there.
        [TestMethod]
        public void VerifyOverflowMenuStaysOpenWhenTheAppSelectsAChildInIt()
        {
            foreach (string selectIn in new[] { "ItemInvoked", "SelectionChanged", "Expanding", "no handler" })
            {
                NavigationView navView = null;
                ItemsRepeater primaryRepeater = null;
                Button overflowButton = null;
                NavigationViewItem parent = null;
                NavigationViewItem child = null;

                RunOnUIThread.Execute(() =>
                {
                    navView = new NavigationView
                    {
                        PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                        IsSettingsVisible = false,
                        IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                        Width = 300,
                        Height = 200
                    };
                    for (int i = 0; i < 8; i++)
                    {
                        navView.MenuItems.Add(new NavigationViewItem { Content = $"Item {i}" });
                    }
                    child = new NavigationViewItem { Content = "Child" };
                    parent = (NavigationViewItem)navView.MenuItems[5];
                    parent.MenuItems.Add(child);
                    switch (selectIn)
                    {
                        case "ItemInvoked": navView.ItemInvoked += (_, _) => navView.SelectedItem = child; break;
                        case "SelectionChanged": navView.SelectionChanged += (_, _) => navView.SelectedItem = child; break;
                        case "Expanding": navView.Expanding += (_, _) => navView.SelectedItem = child; break;
                    }
                    Content = navView;
                    Content.UpdateLayout();
                    primaryRepeater = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost");
                    overflowButton = (Button)VisualTreeUtils.FindVisualChildByName(navView, "TopNavOverflowButton");
                    overflowButton.Flyout.ShowAt(overflowButton);
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    if (selectIn == "Expanding")
                    {
                        parent.IsExpanded = true;
                    }
                    else
                    {
                        ((IInvokeProvider)FrameworkElementAutomationPeer.CreatePeerForElement(parent)).Invoke();
                    }
                });
                DrainLowPriorityDispatcherQueue();

                if (selectIn == "no handler")
                {
                    RunOnUIThread.Execute(() => navView.SelectedItem = child);
                    DrainLowPriorityDispatcherQueue();
                }

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreSame(child, navView.SelectedItem, $"The child should be selected ({selectIn}).");
                    Verify.IsTrue(overflowButton.Flyout.IsOpen, $"The overflow menu should stay open ({selectIn}).");
                    Verify.IsTrue(parent.IsExpanded, $"The menu should show the child ({selectIn}).");
                    Verify.IsNotNull(VisualTreeHelper.GetParent(child), $"The child should be in the menu ({selectIn}).");
                    overflowButton.Flyout.Hide();
                });
                DrainLowPriorityDispatcherQueue();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreSame(child, navView.SelectedItem, $"The child should stay selected ({selectIn}).");
                    Verify.AreSame(primaryRepeater, VisualTreeHelper.GetParent(parent), $"The parent should be in the bar now ({selectIn}).");
                    Verify.IsFalse(parent.IsExpanded, $"The parent should be collapsed in the bar ({selectIn}).");
                });
            }
        }

        [TestMethod]
        public void VerifyOverflowItemSelectedDuringLayoutOfOpenChildFlyoutIsPromoted()
        {
            // The promoted item pushes the last one out of the bar. The flyout with the children of that item is open, and their repeater does
            // not allow that its source changes while it runs its layout.
            NavigationView navView = null;
            NavigationViewItem parentContainer = null;
            Category parentItem = null;
            bool isSelected = false;
            bool hasLeftDuringLayout = false;
            var items = new ObservableCollection<Category>(Enumerable.Range(0, 10).Select(i => NewCategory($"Menu item {i}", NewCategory($"Child of {i}"))));
            navView = SetupDataBoundNavigationView(items, NavigationViewPaneDisplayMode.Top, 560);

            // An item only moves at once if its width is known, so let the last one be in the bar once.
            RunOnUIThread.Execute(() => navView.SelectedItem = items[9]);
            DrainLowPriorityDispatcherQueue();
            RunOnUIThread.Execute(() =>
            {
                navView.SelectedItem = items[0];
                navView.Width = 460;
            });
            DrainLowPriorityDispatcherQueue();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(navView.ContainerFromMenuItem(items[9]), "Precondition: the last item is in overflow.");
                parentItem = items.Last(item => navView.ContainerFromMenuItem(item) != null);
                parentContainer = (NavigationViewItem)navView.ContainerFromMenuItem(parentItem);
                parentContainer.IsExpanded = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var flyout = Microsoft.UI.Xaml.Controls.Primitives.FlyoutBase.GetAttachedFlyout((FrameworkElement)VisualTreeUtils.FindVisualChildByName(parentContainer, "NVIRootGrid")) as Flyout;
                Verify.IsTrue(flyout.IsOpen, "Precondition: the flyout with the children is open.");
                var childRepeater = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(flyout.Content, "NavigationViewItemMenuItemsHost");
                childRepeater.ElementPrepared += (_, _) =>
                {
                    if (!isSelected)
                    {
                        isSelected = true;
                        navView.SelectedItem = items[9];
                        hasLeftDuringLayout = navView.ContainerFromMenuItem(parentItem) == null;
                    }
                };
                parentItem.Children.Add(NewCategory("New child"));
                childRepeater.UpdateLayout();
                Verify.IsTrue(isSelected, "Precondition: the new child was prepared.");
                Verify.IsFalse(hasLeftDuringLayout, "No item may leave the bar while the repeater runs its layout.");
            });
            DrainLowPriorityDispatcherQueue();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
                Verify.AreEqual(items[9], navView.SelectedItem);
                Verify.AreEqual(true, (navView.ContainerFromMenuItem(items[9]) as NavigationViewItem)?.IsSelected, "The selected item must be in the bar.");
                Verify.IsNull(navView.ContainerFromMenuItem(parentItem), "Precondition: the item with the open flyout had to leave the bar.");
            });
        }

        [TestMethod]
        public void VerifySelectionRedirectedByItemsSourceCountWins()
        {
            NavigationView navView = null;
            RedirectingItemsSource source = null;

            RunOnUIThread.Execute(() =>
            {
                source = new RedirectingItemsSource(new object[] { "Item 1", "Item 2", "Item 3" });
                navView = new NavigationView
                {
                    MenuItemsSource = source,
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                    IsSettingsVisible = false,
                    Width = 800,
                    Height = 200
                };
                Content = navView;
                Content.UpdateLayout();
                navView.SelectedItem = "Item 1";
            });
            DrainLowPriorityDispatcherQueue();

            RunOnUIThread.Execute(() =>
            {
                source.OnCount = () => navView.SelectedItem = "Item 3";
                navView.SelectedItem = "Item 2";
                Verify.IsNull(source.OnCount, "Precondition: the size of the source was read.");
            });
            DrainLowPriorityDispatcherQueue();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Item 3", navView.SelectedItem);
                foreach (var item in new[] { "Item 1", "Item 2", "Item 3" })
                {
                    Verify.AreEqual(item == "Item 3", (navView.ContainerFromMenuItem(item) as NavigationViewItem)?.IsSelected, $"IsSelected of {item}.");
                }
            });
        }

        [TestMethod]
        public void VerifyItemAddedWithoutNotificationCanBeSelected()
        {
            // A List<T> does not report new items, so the new one gets no container, and its index is beyond the items that NavigationView knows.
            NavigationView navView = null;
            var items = new List<object>(Enumerable.Range(0, 10).Select(i => $"Menu item {i}"));
            var loaded = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                    IsSettingsVisible = false,
                    IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                    Width = 560,
                    Height = 200,
                    MenuItemsSource = items
                };
                navView.Loaded += (_, _) => loaded.Set();
                Content = navView;
                Content.UpdateLayout();
            });
            Verify.IsTrue(loaded.WaitOne(TimeSpan.FromSeconds(5)));

            foreach (string selectedItem in new[] { "New item", "Menu item 0" })
            {
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsNull(navView.ContainerFromMenuItem(items[9]), "Precondition: some items are in overflow.");
                    if (!items.Contains(selectedItem))
                    {
                        items.Add(selectedItem);
                    }
                    navView.SelectedItem = selectedItem;
                    Content.UpdateLayout();
                });
                DrainLowPriorityDispatcherQueue();

                RunOnUIThread.Execute(() =>
                {
                    Content.UpdateLayout();
                    Verify.AreEqual(selectedItem, navView.SelectedItem);
                    Verify.AreEqual(selectedItem == "Menu item 0", (navView.ContainerFromMenuItem("Menu item 0") as NavigationViewItem)?.IsSelected);
                });
            }
        }

        [TestMethod]
        public void VerifyNewItemSelectedByEarlierCollectionChangedHandlerIsSelected()
        {
            foreach (bool isNavigationViewItem in new[] { false, true })
            {
                // With 3 items, the new one fits into the bar. With 10, it has to move there from the overflow menu.
                foreach (int itemCount in new[] { 3, 10 })
                {
                    foreach (bool replace in new[] { false, true })
                    {
                        foreach (bool selectBefore in new[] { false, true })
                        {
                            VerifyNewItemSelectedByEarlierCollectionChangedHandler(isNavigationViewItem, itemCount, replace, selectBefore);
                        }
                    }
                }
            }
        }

        // The handler of the app is registered first, so it selects the new item before NavigationView and the selection model know it.
        // A NavigationViewItem is its own container, so its IsSelected is true before the selection model has it. If another item was selected
        // before, the selection model already listens to the source, and removes the replaced item from the selection.
        private void VerifyNewItemSelectedByEarlierCollectionChangedHandler(bool isNavigationViewItem, int itemCount, bool replace, bool selectBefore)
        {
            Log.Comment($"isNavigationViewItem={isNavigationViewItem}, itemCount={itemCount}, replace={replace}, selectBefore={selectBefore}");
            NavigationView navView = null;
            object newItem = null;
            var items = new ObservableCollection<object>();
            var selectedItems = new List<object>();
            var loaded = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                for (int i = 0; i < itemCount; i++)
                {
                    items.Add(CreateItem($"Menu item {i}"));
                }
                navView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                    IsSettingsVisible = false,
                    IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                    Width = 560,
                    Height = 200
                };
                items.CollectionChanged += (_, args) => navView.SelectedItem = args.NewItems[0];
                navView.MenuItemsSource = items;
                navView.Loaded += (_, _) => loaded.Set();
                Content = navView;
                Content.UpdateLayout();
            });
            Verify.IsTrue(loaded.WaitOne(TimeSpan.FromSeconds(5)));

            if (selectBefore)
            {
                RunOnUIThread.Execute(() =>
                {
                    navView.SelectedItem = items[0];
                    Content.UpdateLayout();
                });
                DrainLowPriorityDispatcherQueue();
            }

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(itemCount == 3, GetBarContainer(items[itemCount - 1]) != null, "Precondition: only 3 items fit into the bar.");
                navView.SelectionChanged += (_, args) => selectedItems.Add(args.SelectedItem);
                newItem = CreateItem("New item");
                if (replace)
                {
                    items[itemCount - 1] = newItem;
                }
                else
                {
                    items.Add(newItem);
                }
                Content.UpdateLayout();
            });
            DrainLowPriorityDispatcherQueue();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
                Verify.AreEqual(newItem, navView.SelectedItem);
                var newContainer = GetBarContainer(newItem);
                Verify.IsNotNull(newContainer, "The new item must be in the bar.");
                foreach (var item in items)
                {
                    if (GetBarContainer(item) is NavigationViewItem container)
                    {
                        Verify.AreEqual(item == newItem, container.IsSelected, $"IsSelected of {container.Content}.");
                    }
                }
                Verify.AreEqual(1, selectedItems.Count, "SelectionChanged must be raised once.");
                Verify.AreEqual(newItem, selectedItems.LastOrDefault());
                if (!isNavigationViewItem)
                {
                    var indicator = VisualTreeUtils.FindVisualChildByName(newContainer, "SelectionIndicator") as Rectangle;
                    Verify.IsTrue(indicator?.Opacity > 0, "The new item must have the selection indicator.");
                }

                // This clears SelectedItem only if the selection model has the new item by now.
                if (newContainer != null)
                {
                    newContainer.IsSelected = false;
                }
                Verify.IsNull(navView.SelectedItem, "SelectedItem after the new item was deselected.");
            });

            object CreateItem(string name) => isNavigationViewItem ? new NavigationViewItem { Content = name } : name;

            NavigationViewItem GetBarContainer(object item)
            {
                var bar = VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost") as ItemsRepeater;
                int index = bar.ItemsSourceView.IndexOf(item);
                return index < 0 ? null : bar.TryGetElement(index) as NavigationViewItem;
            }
        }

        [TestMethod]
        public void VerifyItemSelectedWhileOverflowPromotionRemovesItStaysInPrimary()
        {
            // An item from overflow is selected, and the last item in the bar has to leave. A handler selects that item at this moment, when its
            // container is still in the repeater but the item is no longer in the bar's list.
            foreach (bool useMenuItemsSource in new[] { false, true })
            {
                // If item 8 is selected first, it is the last one in the bar, and item 5 comes in front of it. Otherwise item 8 comes last.
                foreach (int firstItem in new[] { 8, -1 })
                {
                    Log.Comment($"useMenuItemsSource={useMenuItemsSource}, firstItem={firstItem}");
                    VerifyItemSelectedWhileOverflowPromotionRemovesItStaysInPrimary(useMenuItemsSource, firstItem, promotedItem: firstItem == 8 ? 5 : 8);
                }
            }
        }

        private void VerifyItemSelectedWhileOverflowPromotionRemovesItStaysInPrimary(bool useMenuItemsSource, int firstItem, int promotedItem)
        {
            NavigationView navView = null;
            ItemsRepeater primaryRepeater = null;
            NavigationViewItem leavingItem = null;
            var items = new ObservableCollection<NavigationViewItem>();
            bool selectedByHandler = false;
            var loaded = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                    IsSettingsVisible = false,
                    IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                    Width = 500,
                    Height = 200
                };
                for (int i = 0; i < 10; i++)
                {
                    items.Add(new NavigationViewItem { Content = $"Item {i}", Width = 80 });
                    if (!useMenuItemsSource)
                    {
                        navView.MenuItems.Add(items[i]);
                    }
                }
                if (useMenuItemsSource)
                {
                    navView.MenuItemsSource = items;
                }
                navView.Loaded += (_, _) => loaded.Set();
                Content = navView;
                Content.UpdateLayout();
            });
            Verify.IsTrue(loaded.WaitOne(TimeSpan.FromSeconds(5)));

            if (firstItem >= 0)
            {
                RunOnUIThread.Execute(() =>
                {
                    navView.SelectedItem = items[firstItem];
                    Content.UpdateLayout();
                });
                DrainLowPriorityDispatcherQueue();
            }

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
                primaryRepeater = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost");
                leavingItem = (NavigationViewItem)primaryRepeater.ItemsSourceView.GetAt(primaryRepeater.ItemsSourceView.Count - 1);
                Verify.AreEqual(firstItem == 8, leavingItem == items[8], "Precondition: the last item in the bar.");
                Verify.IsNull(VisualTreeHelper.GetParent(items[promotedItem]), "Precondition: the promoted item is in overflow.");

                primaryRepeater.ElementClearing += (_, args) =>
                {
                    if (!selectedByHandler && args.Element == leavingItem)
                    {
                        selectedByHandler = true;
                        navView.SelectedItem = leavingItem;
                    }
                };
                navView.SelectedItem = items[promotedItem];
                Content.UpdateLayout();
            });
            DrainLowPriorityDispatcherQueue();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
                Verify.IsTrue(selectedByHandler, "Precondition: the promotion removes the last item from the bar.");
                Verify.AreEqual(leavingItem, navView.SelectedItem, "The item selected by the handler must stay selected.");
                Verify.AreEqual(primaryRepeater, VisualTreeHelper.GetParent(leavingItem), "The selected item must stay in the bar.");
                foreach (var item in items)
                {
                    Verify.AreEqual(item == leavingItem, item.IsSelected, $"IsSelected of {item.Content}.");
                }

                // This clears SelectedItem only if the selection model has the right item too.
                leavingItem.IsSelected = false;
                Verify.IsNull(navView.SelectedItem, "SelectedItem after the selected item was deselected.");
            });
        }

        [TestMethod]
        public void VerifyDeferredOverflowPromotionDoesNotDeselectTwoWayBoundItem()
        {
            // The template has a two-way {x:Bind} for IsSelected, and the overflow flyout is open. An item in it is selected during layout,
            // which defers its promotion. Its overflow container is recycled then, but false must not be written to the selected item.
            NavigationView navView = null;
            MeasureCallbackPanel hook = null;
            CompiledTemplateItem target = null;
            var items = new ObservableCollection<CompiledTemplateItem>();
            var isSelectedValues = new List<bool>();
            bool selectedDuringLayout = false;
            var loaded = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                for (int i = 0; i < 9; i++)
                {
                    items.Add(new CompiledTemplateItem($"Top Item {i}"));
                }
                target = items[8];
                target.PropertyChanged += (_, _) => isSelectedValues.Add(target.IsSelected);

                hook = new MeasureCallbackPanel();
                hook.Children.Add(new TextBlock { Text = "Footer" });
                var page = new MUXControlsTestApp.NavigationViewCompiledTemplatesPage();
                navView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                    IsSettingsVisible = false,
                    IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                    Width = 500,
                    Height = 200,
                    PaneFooter = hook,
                    MenuItemsSource = items,
                    MenuItemTemplate = (DataTemplate)page.Resources["TwoWayIsSelectedTemplate"]
                };
                navView.Loaded += (_, _) => loaded.Set();
                page.Content = navView;
                Content = page;
                Content.UpdateLayout();
            });
            Verify.IsTrue(loaded.WaitOne(TimeSpan.FromSeconds(5)));

            RunOnUIThread.Execute(() =>
            {
                var overflowButton = (Button)VisualTreeUtils.FindVisualChildByName(navView, "TopNavOverflowButton");
                overflowButton.Flyout.ShowAt(overflowButton);
                Content.UpdateLayout();

                var overflowRepeater = VisualTreeUtils.FindVisualChildByName(
                    (overflowButton.Flyout as Flyout)?.Content as DependencyObject, "TopNavMenuItemsOverflowHost") as ItemsRepeater;
                Verify.IsNotNull(overflowRepeater);
                var overflowContainer = overflowRepeater?.TryGetElement(overflowRepeater.ItemsSourceView.IndexOf(target)) as NavigationViewItem;
                Verify.IsNotNull(overflowContainer, "Precondition: the item is realized in the open overflow flyout.");

                hook.OnMeasure = () =>
                {
                    if (!selectedDuringLayout)
                    {
                        selectedDuringLayout = true;
                        target.IsSelected = true;
                        Verify.AreEqual(true, overflowContainer?.IsSelected, "Precondition: the binding selects the overflow container.");
                    }
                };
                hook.InvalidateMeasure();
                navView.InvalidateMeasure();
                Content.UpdateLayout();
                Verify.IsTrue(selectedDuringLayout, "Precondition: the item is selected during layout.");
            });
            DrainLowPriorityDispatcherQueue();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
                var primaryRepeater = VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost") as ItemsRepeater;
                var container = navView.ContainerFromMenuItem(target) as NavigationViewItem;
                Verify.AreEqual(target, navView.SelectedItem, "The item must stay selected.");
                Verify.IsNotNull(container, "The selected item must be in the bar.");
                Verify.AreEqual(primaryRepeater, container == null ? null : VisualTreeHelper.GetParent(container), "The selected item must be in the bar.");
                Verify.AreEqual(true, container?.IsSelected, "The container in the bar must be selected.");
                Verify.AreEqual("True", string.Join(", ", isSelectedValues), "IsSelected of the item must change to true once, and not back.");
            });
        }
        [TestMethod]
        public void VerifyProgrammaticBoxedOverflowItemSyncsIsSelected()
        {
            NavigationView navView = null;
            var loaded = new ManualResetEvent(false);
            var source = new List<int> { 1001, 1002, 1003, 1004, 1005, 1006, 1007, 1008, 1009 };
            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                    IsSettingsVisible = false,
                    IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                    Width = 320,
                    Height = 200,
                    MenuItemsSource = source
                };
                navView.Loaded += (_, _) => loaded.Set();
                Content = navView;
                Content.UpdateLayout();
            });
            Verify.IsTrue(loaded.WaitOne(TimeSpan.FromSeconds(5)));

            RunOnUIThread.Execute(() =>
            {
                navView.SelectedItem = 1009;
                Content.UpdateLayout();
            });
            DrainLowPriorityDispatcherQueue();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
                var container = navView.ContainerFromMenuItem(1009) as NavigationViewItem;
                Verify.IsNotNull(container, "Boxed int overflow item must be promoted and realized.");
                Verify.IsTrue(container.IsSelected, "Promoted boxed int container must have IsSelected == true.");
            });
        }

        [TestMethod]
        public void VerifyProgrammaticOverflowLeafAfterDeferredOverflowParentPromotes()
        {
            foreach (bool assignInsideParentSelectionChanged in new[] { false, true })
            {
                NavigationView navView = null;
                ItemsRepeater primaryRepeater = null;
                Button overflowButton = null;
                NavigationViewItem overflowParent = null;
                NavigationViewItem overflowLeaf = null;
                bool redirectedFromHandler = false;
                var loaded = new ManualResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    navView = new NavigationView
                    {
                        PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                        IsSettingsVisible = false,
                        IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                        Width = 300,
                        Height = 200
                    };
                    for (int i = 0; i < 8; i++)
                    {
                        var item = new NavigationViewItem { Content = $"Defer Item {i}" };
                        if (i == 5)
                        {
                            overflowParent = item;
                            item.MenuItems.Add(new NavigationViewItem { Content = "Child" });
                        }
                        else if (i == 7)
                        {
                            overflowLeaf = item;
                        }
                        navView.MenuItems.Add(item);
                    }
                    if (assignInsideParentSelectionChanged)
                    {
                        navView.SelectionChanged += (_, args) =>
                        {
                            if (!redirectedFromHandler && object.ReferenceEquals(args.SelectedItem, overflowParent))
                            {
                                redirectedFromHandler = true;
                                navView.SelectedItem = overflowLeaf;
                            }
                        };
                    }
                    navView.Loaded += (_, _) => loaded.Set();
                    Content = navView;
                    Content.UpdateLayout();
                });
                Verify.IsTrue(loaded.WaitOne(TimeSpan.FromSeconds(5)));

                RunOnUIThread.Execute(() =>
                {
                    overflowButton = (Button)VisualTreeUtils.FindVisualChildByName(navView, "TopNavOverflowButton");
                    primaryRepeater = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost");
                    overflowButton.Flyout.ShowAt(overflowButton);
                    Content.UpdateLayout();

                    overflowParent.IsSelected = true;
                    if (!assignInsideParentSelectionChanged)
                    {
                        Verify.AreSame(overflowParent, navView.SelectedItem, "Precondition: parent selection must reach NavigationView.");
                        Verify.IsTrue(overflowButton.Flyout.IsOpen, "Precondition: selecting expandable overflow parent keeps flyout open.");
                        navView.SelectedItem = overflowLeaf;
                    }
                    else
                    {
                        Verify.IsTrue(redirectedFromHandler, "Precondition: SelectionChanged handler must redirect from parent to overflow leaf.");
                    }
                    Content.UpdateLayout();
                });
                DrainLowPriorityDispatcherQueue();

                RunOnUIThread.Execute(() =>
                {
                    Content.UpdateLayout();
                    Verify.IsFalse(overflowButton.Flyout.IsOpen, "Programmatic SelectedItem after deferred overflow parent must close flyout.");
                    Verify.AreSame(overflowLeaf, navView.SelectedItem);
                    Verify.AreSame(primaryRepeater, VisualTreeHelper.GetParent(overflowLeaf),
                        "Programmatic overflow leaf must be promoted into primary even after selecting an overflow parent.");
                });
            }
        }

        [TestMethod]
        public void VerifyWideDataBoundOverflowPromotionEvictsAndRecyclesCleanly()
        {
            NavigationView navView = null;
            ItemsRepeater primaryRepeater = null;
            Button overflowButton = null;
            var loaded = new ManualResetEvent(false);
            var items = new List<string>
            {
                "A", "B", "C", "D", "E", "F", "Very Wide Promoted Overflow Item Label"
            };
            string wideTarget = items[items.Count - 1];

            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                    IsSettingsVisible = false,
                    IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                    Width = 300,
                    Height = 200,
                    MenuItemsSource = items
                };
                navView.Loaded += (_, _) => loaded.Set();
                Content = navView;
                Content.UpdateLayout();
            });
            Verify.IsTrue(loaded.WaitOne(TimeSpan.FromSeconds(5)));

            RunOnUIThread.Execute(() =>
            {
                primaryRepeater = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost");
                overflowButton = (Button)VisualTreeUtils.FindVisualChildByName(navView, "TopNavOverflowButton");
                Verify.IsNotNull(primaryRepeater);
                Verify.IsNull(navView.ContainerFromMenuItem(wideTarget), "Precondition: wide target must start unrealized in overflow.");

                navView.SelectedItem = items[2];
                Content.UpdateLayout();
                var oldSelectedContainer = navView.ContainerFromMenuItem(items[2]) as NavigationViewItem;
                Verify.IsNotNull(oldSelectedContainer, "Precondition: items[2] starts realized in primary.");
                Verify.IsTrue(oldSelectedContainer.IsSelected);

                navView.SelectedItem = wideTarget;
                Content.UpdateLayout();
            });
            DrainLowPriorityDispatcherQueue();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
                var promotedContainer = navView.ContainerFromMenuItem(wideTarget) as NavigationViewItem;
                Verify.IsNotNull(promotedContainer, "Wide overflow target must be promoted and realized.");
                Verify.AreSame(primaryRepeater, VisualTreeHelper.GetParent(promotedContainer), "Promoted wide target must live in TopNavMenuItemsHost.");
                Verify.IsTrue(promotedContainer.IsSelected, "Promoted wide target container must have IsSelected == true.");

                // Open the overflow flyout to materialize evicted items using recycled containers and verify none retains IsSelected.
                overflowButton.Flyout.ShowAt(overflowButton);
                Content.UpdateLayout();

                var overflowRepeater = VisualTreeUtils.FindVisualChildByName(
                    (overflowButton.Flyout as Flyout)?.Content as DependencyObject,
                    "TopNavMenuItemsOverflowHost") as ItemsRepeater;
                Verify.IsNotNull(overflowRepeater, "TopNavMenuItemsOverflowHost must exist inside overflow flyout.");

                int realizedUnselectedCount = 0;
                for (int i = 0; i < items.Count; i++)
                {
                    if (overflowRepeater.TryGetElement(i) is NavigationViewItem oc)
                    {
                        Verify.IsFalse(oc.IsSelected,
                            $"Evicted overflow container [{i}] ('{oc.Content}') retained stale IsSelected=True after recycling.");
                        realizedUnselectedCount++;
                    }
                }
                foreach (var s in items)
                {
                    var c = navView.ContainerFromMenuItem(s) as NavigationViewItem;
                    if (c != null)
                    {
                        bool isTarget = object.ReferenceEquals(s, wideTarget);
                        Verify.AreEqual(isTarget, c.IsSelected,
                            $"Data-bound container for '{s}' has unexpected IsSelected after wide overflow eviction.");
                        if (!isTarget)
                        {
                            realizedUnselectedCount++;
                        }
                    }
                }
                Verify.IsGreaterThan(realizedUnselectedCount, 0, "At least one unselected item container must be realized for recycling verification.");
                overflowButton.Flyout.Hide();
            });
        }

        [TestMethod]
        public void VerifyProgrammaticOverflowSelectionDuringLayoutDefersCleanly()
        {
            foreach (bool triggerInArrange in new[] { false, true })
            {
                NavigationView navView = null;
                ItemsRepeater primaryRepeater = null;
                MeasureCallbackPanel hook = null;
                NavigationViewItem overflowTarget = null;
                bool triggered = false;
                var loaded = new ManualResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    navView = new NavigationView
                    {
                        PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                        IsSettingsVisible = false,
                        IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                        Width = 340,
                        Height = 200
                    };
                    hook = new MeasureCallbackPanel();
                    hook.Children.Add(new TextBlock { Text = "Layout Item 0" });
                    navView.MenuItems.Add(new NavigationViewItem { Content = hook });
                    for (int i = 1; i < 9; i++)
                    {
                        var item = new NavigationViewItem { Content = $"Layout Item {i}" };
                        if (i == 8) overflowTarget = item;
                        navView.MenuItems.Add(item);
                    }
                    navView.Loaded += (_, _) => loaded.Set();
                    Content = navView;
                    Content.UpdateLayout();
                });
                Verify.IsTrue(loaded.WaitOne(TimeSpan.FromSeconds(5)));

                RunOnUIThread.Execute(() =>
                {
                    primaryRepeater = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost");
                    Verify.IsNull(VisualTreeHelper.GetParent(overflowTarget));
                    Action callback = () =>
                    {
                        if (!triggered)
                        {
                            triggered = true;
                            navView.SelectedItem = overflowTarget;
                        }
                    };
                    if (triggerInArrange)
                    {
                        hook.OnArrange = callback;
                        hook.InvalidateArrange();
                        primaryRepeater.InvalidateArrange();
                    }
                    else
                    {
                        hook.OnMeasure = callback;
                        hook.InvalidateMeasure();
                        navView.InvalidateMeasure();
                    }
                    Content.UpdateLayout();
                });
                DrainLowPriorityDispatcherQueue();

                RunOnUIThread.Execute(() =>
                {
                    Content.UpdateLayout();
                    Verify.IsTrue(triggered, "Precondition: layout callback must have set SelectedItem during TopNav layout.");
                    Verify.AreSame(overflowTarget, navView.SelectedItem);
                    Verify.AreSame(primaryRepeater, VisualTreeHelper.GetParent(overflowTarget),
                        "Deferred overflow promotion queued during TopNav measure/arrange must promote the selected item once layout finishes.");
                });
            }
        }

        [TestMethod]
        public void VerifyProgrammaticOverflowDataBoundChildWithUnrealizedParentPromotes()
        {
            VerifyChildWithUnrealizedParentPromotes(addParent: false, selectParentFirst: false);
        }

        [TestMethod]
        public void VerifyChildSelectedRightAfterItsParentWasPromotedOrAdded()
        {
            // The parent has no container before the next layout.
            VerifyChildWithUnrealizedParentPromotes(addParent: false, selectParentFirst: true);
            VerifyChildWithUnrealizedParentPromotes(addParent: true, selectParentFirst: false);
        }

        private void VerifyChildWithUnrealizedParentPromotes(bool addParent, bool selectParentFirst)
        {
            Log.Comment($"addParent={addParent}, selectParentFirst={selectParentFirst}");
            NavigationView navView = null;
            ItemsRepeater primaryRepeater = null;
            Category targetParent = null;
            Category targetChild = null;
            var loaded = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                targetChild = new Category("Overflow Child", "OC", "Icon", null, true);
                targetParent = new Category("Overflow Parent 7", "OP7", "Icon", new ObservableCollection<Category> { new Category("Other Child", "OTC", "Icon", null, true), targetChild }, true);
                var categories = new ObservableCollection<Category>();
                for (int i = 0; i < 7; i++)
                {
                    categories.Add(new Category($"Top Item {i}", $"TI{i}", "Icon", new ObservableCollection<Category> { new Category($"Child of {i}", $"CO{i}", "Icon", null, true) }, true));
                }
                if (!addParent)
                {
                    categories.Add(targetParent);
                }

                navView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                    IsSettingsVisible = false,
                    IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                    Width = 340,
                    Height = 200,
                    MenuItemsSource = categories,
                    MenuItemTemplate = (DataTemplate)XamlReader.Load(@"
<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
  <NavigationViewItem Content='{Binding Content}' MenuItemsSource='{Binding Children}'/>
</DataTemplate>")
                };
                navView.Loaded += (_, _) => loaded.Set();
                Content = navView;
                Content.UpdateLayout();
            });
            Verify.IsTrue(loaded.WaitOne(TimeSpan.FromSeconds(5)));

            RunOnUIThread.Execute(() =>
            {
                primaryRepeater = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost");
                if (addParent)
                {
                    ((ObservableCollection<Category>)navView.MenuItemsSource).Add(targetParent);
                }
                if (selectParentFirst)
                {
                    navView.SelectedItem = targetParent;
                }
                Verify.IsNull(navView.ContainerFromMenuItem(targetParent), "Precondition: data-bound overflow parent starts unrealized with flyout closed.");
                navView.SelectedItem = targetChild;
                Content.UpdateLayout();
            });
            DrainLowPriorityDispatcherQueue();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
                var parentContainer = navView.ContainerFromMenuItem(targetParent) as NavigationViewItem;
                Verify.IsNotNull(parentContainer, "Unrealized data-bound overflow parent must be promoted when its child is programmatically selected.");
                Verify.AreSame(primaryRepeater, VisualTreeHelper.GetParent(parentContainer), "Promoted data-bound parent must reside in TopNavMenuItemsHost.");
                Verify.IsTrue(parentContainer.IsChildSelected, "Promoted data-bound parent must show IsChildSelected == true.");

                // Reusing the pooled temporary container in m_topNavRepeater must not fail with a false owner.
                ((ObservableCollection<Category>)navView.MenuItemsSource).Insert(0, new Category("New Top Item", "NTI", "Icon", null, true));
                Content.UpdateLayout();
            });
        }

        [TestMethod]
        public void VerifyOverflowChildWithCompiledTemplatePromotesItsParent()
        {
            VerifyOverflowChildWithCompiledTemplatePromotesItsParent("UnboundIsSelectedTemplate");
        }

        [TestMethod]
        public void VerifyOverflowChildWithPhasedCompiledTemplatePromotesItsParent()
        {
            VerifyOverflowChildWithCompiledTemplatePromotesItsParent("PhasedUnboundIsSelectedTemplate");
        }

        private void VerifyOverflowChildWithCompiledTemplatePromotesItsParent(string templateName)
        {
            // The parent is in the closed overflow flyout and has no container. Its children come from an {x:Bind} in the template, so the
            // child is only found if the bindings of a temporary container are processed, including those of a later x:Phase.
            NavigationView navView = null;
            var targetChild = new CompiledTemplateItem("Target Child");
            var targetParent = new CompiledTemplateItem("Target Parent", new CompiledTemplateItem("Other Child"), targetChild);
            var items = new ObservableCollection<CompiledTemplateItem>();
            var loaded = new ManualResetEvent(false);

            // A repeater runs the later phases when it has time, and IdleSynchronizer does not wait for that.
            var phasesCompleted = new AutoResetEvent(false);
            void OnPhasesCompleted(object sender, object args) => phasesCompleted.Set();
            void WaitForPhases()
            {
                DrainLowPriorityDispatcherQueue();
                if (templateName.StartsWith("Phased"))
                {
                    Verify.IsTrue(phasesCompleted.WaitOne(TimeSpan.FromSeconds(10)), "The later phases should run.");
                    IdleSynchronizer.Wait();
                }
            }

            RunOnUIThread.Execute(() =>
            {
                global::Microsoft.UI.Private.Controls.RepeaterTestHooks.BuildTreeCompleted += OnPhasesCompleted;
                for (int i = 0; i < 7; i++)
                {
                    items.Add(new CompiledTemplateItem($"Top Item {i}", new CompiledTemplateItem($"Child of {i}")));
                }
                items.Add(targetParent);

                var page = new MUXControlsTestApp.NavigationViewCompiledTemplatesPage();
                navView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                    IsSettingsVisible = false,
                    IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                    Width = 340,
                    Height = 200,
                    MenuItemsSource = items,
                    MenuItemTemplate = (DataTemplate)page.Resources[templateName]
                };
                navView.Loaded += (_, _) => loaded.Set();
                page.Content = navView;
                Content = page;
                Content.UpdateLayout();
            });
            Verify.IsTrue(loaded.WaitOne(TimeSpan.FromSeconds(5)));
            WaitForPhases();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
                Verify.IsNull(navView.ContainerFromMenuItem(targetParent), "Precondition: the parent has no container.");
                phasesCompleted.Reset();
                navView.SelectedItem = targetChild;
                Content.UpdateLayout();
            });
            WaitForPhases();

            RunOnUIThread.Execute(() =>
            {
                global::Microsoft.UI.Private.Controls.RepeaterTestHooks.BuildTreeCompleted -= OnPhasesCompleted;
                Content.UpdateLayout();
                var primaryRepeater = VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost") as ItemsRepeater;
                Verify.AreEqual(targetChild, navView.SelectedItem, "The child must stay selected.");
                foreach (var item in items)
                {
                    var container = navView.ContainerFromMenuItem(item) as NavigationViewItem;
                    if (item == targetParent)
                    {
                        Verify.IsNotNull(container, "The parent must be in the bar.");
                        Verify.AreEqual(primaryRepeater, container == null ? null : VisualTreeHelper.GetParent(container), "The parent must be in the bar.");
                        Verify.AreEqual(item.Name, container?.Content, "The container of the parent must show the parent.");
                    }
                    if (container != null)
                    {
                        Verify.AreEqual(item == targetParent, container.IsChildSelected, $"IsChildSelected of {item.Name}.");
                        Verify.AreEqual(false, container.IsSelected, $"IsSelected of {item.Name}.");
                    }
                }
            });
        }

        [TestMethod]
        public void VerifyDeferredDataBoundOverflowSelectionWithOpenFlyoutPreservesSelection()
        {
            NavigationView navView = null;
            ItemsRepeater primaryRepeater = null;
            Button overflowButton = null;
            MeasureCallbackPanel hook = null;
            var items = new ObservableCollection<object>();
            string target = "Overflow Data Item 7";
            bool triggered = false;
            var loaded = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                hook = new MeasureCallbackPanel();
                hook.Children.Add(new TextBlock { Text = "Hook 0" });
                items.Add(hook);
                for (int i = 1; i < 7; i++)
                {
                    items.Add($"Overflow Data Item {i}");
                }
                items.Add(target);

                navView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                    IsSettingsVisible = false,
                    IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                    Width = 280,
                    Height = 200,
                    MenuItemsSource = items
                };
                navView.Loaded += (_, _) => loaded.Set();
                Content = navView;
                Content.UpdateLayout();
            });
            Verify.IsTrue(loaded.WaitOne(TimeSpan.FromSeconds(5)));

            RunOnUIThread.Execute(() =>
            {
                primaryRepeater = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost");
                overflowButton = (Button)VisualTreeUtils.FindVisualChildByName(navView, "TopNavOverflowButton");
                overflowButton.Flyout.ShowAt(overflowButton);
                Content.UpdateLayout();

                var overflowRepeater = VisualTreeUtils.FindVisualChildByName(
                    (overflowButton.Flyout as Flyout)?.Content as DependencyObject,
                    "TopNavMenuItemsOverflowHost") as ItemsRepeater;
                Verify.IsNotNull(overflowRepeater);

                NavigationViewItem realizedOverflow = null;
                for (int i = 0; i < items.Count; i++)
                {
                    if (overflowRepeater.TryGetElement(i) is NavigationViewItem candidate && Equals(candidate.Content, target))
                    {
                        realizedOverflow = candidate;
                        break;
                    }
                }
                Verify.IsNotNull(realizedOverflow, "Precondition: target container must be realized in open overflow flyout.");

                hook.OnMeasure = () =>
                {
                    if (!triggered)
                    {
                        triggered = true;
                        realizedOverflow.IsSelected = true;
                    }
                };
                hook.InvalidateMeasure();
                primaryRepeater.InvalidateMeasure();
                navView.InvalidateMeasure();
                Content.UpdateLayout();
            });
            DrainLowPriorityDispatcherQueue();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
                Verify.IsTrue(triggered, "Precondition: deferred selection ran during layout with overflow flyout open.");
                Verify.AreEqual(target, navView.SelectedItem, "SelectedItem must stay set after clearing realized overflow container before recycle.");
                var promoted = navView.ContainerFromMenuItem(target) as NavigationViewItem;
                Verify.IsNotNull(promoted, "Promoted data-bound container must exist in primary.");
                Verify.AreSame(primaryRepeater, VisualTreeHelper.GetParent(promoted));
                Verify.IsTrue(promoted.IsSelected, "Promoted container must keep IsSelected == true.");
            });
        }

        [TestMethod]
        public void VerifyDeferredOverflowRecycleIsSelectedRedirectCancelsStalePromotion()
        {
            NavigationView navView = null;
            ItemsRepeater primaryRepeater = null;
            Button overflowButton = null;
            MeasureCallbackPanel hook = null;
            var items = new ObservableCollection<object>();
            string target = "Redirect Target 7";
            string primaryOther = "P1";
            bool triggered = false;
            bool redirected = false;
            var loaded = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                hook = new MeasureCallbackPanel();
                hook.Children.Add(new TextBlock { Text = "H0" });
                items.Add(hook);
                items.Add(primaryOther);
                for (int i = 2; i < 7; i++)
                {
                    items.Add($"Redirect Item {i}");
                }
                items.Add(target);

                navView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                    IsSettingsVisible = false,
                    IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                    Width = 340,
                    Height = 200,
                    MenuItemsSource = items
                };
                navView.Loaded += (_, _) => loaded.Set();
                Content = navView;
                Content.UpdateLayout();
            });
            Verify.IsTrue(loaded.WaitOne(TimeSpan.FromSeconds(5)));

            RunOnUIThread.Execute(() =>
            {
                primaryRepeater = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost");
                overflowButton = (Button)VisualTreeUtils.FindVisualChildByName(navView, "TopNavOverflowButton");
                overflowButton.Flyout.ShowAt(overflowButton);
                Content.UpdateLayout();

                var overflowRepeater = VisualTreeUtils.FindVisualChildByName(
                    (overflowButton.Flyout as Flyout)?.Content as DependencyObject,
                    "TopNavMenuItemsOverflowHost") as ItemsRepeater;
                Verify.IsNotNull(overflowRepeater);

                NavigationViewItem realizedOverflow = null;
                for (int i = 0; i < items.Count; i++)
                {
                    if (overflowRepeater.TryGetElement(i) is NavigationViewItem candidate && Equals(candidate.Content, target))
                    {
                        realizedOverflow = candidate;
                        break;
                    }
                }
                Verify.IsNotNull(realizedOverflow, "Precondition: target container must be realized in open overflow flyout.");
                var primaryOtherContainer = navView.ContainerFromMenuItem(primaryOther) as NavigationViewItem;
                Verify.IsNotNull(primaryOtherContainer, "Precondition: primaryOther must be realized in primary.");

                realizedOverflow.RegisterPropertyChangedCallback(NavigationViewItemBase.IsSelectedProperty, (s, dp) =>
                {
                    if (!redirected && triggered && !((NavigationViewItem)s).IsSelected)
                    {
                        redirected = true;
                        primaryOtherContainer.IsSelected = true;
                    }
                });

                hook.OnMeasure = () =>
                {
                    if (!triggered)
                    {
                        triggered = true;
                        realizedOverflow.IsSelected = true;
                    }
                };
                hook.InvalidateMeasure();
                primaryRepeater.InvalidateMeasure();
                navView.InvalidateMeasure();
                Content.UpdateLayout();
            });
            DrainLowPriorityDispatcherQueue();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
                Verify.IsTrue(redirected, "Precondition: IsSelected callback must have redirected selection via primaryOtherContainer.IsSelected = true.");
                Verify.AreEqual(primaryOther, navView.SelectedItem, "IsSelected-based redirect during recycle reset must win over stale deferred promotion.");
                var primaryOtherContainer = navView.ContainerFromMenuItem(primaryOther) as NavigationViewItem;
                Verify.IsNotNull(primaryOtherContainer);
                Verify.IsTrue(primaryOtherContainer.IsSelected);
                var targetContainer = navView.ContainerFromMenuItem(target) as NavigationViewItem;
                if (targetContainer != null)
                {
                    Verify.AreNotSame(primaryRepeater, VisualTreeHelper.GetParent(targetContainer),
                        "Stale target must not be promoted into primary after IsSelected-based redirect.");
                    Verify.IsFalse(targetContainer.IsSelected);
                }
            });
        }

        private sealed class NonNviTemplateSelector : DataTemplateSelector
        {
            public DataTemplate TextTemplate { get; set; }
            protected override DataTemplate SelectTemplateCore(object item) => TextTemplate;
            protected override DataTemplate SelectTemplateCore(object item, DependencyObject container) => TextTemplate;
        }

        [TestMethod]
        public void VerifyNonNviTemplateSelectorRecyclesWithoutNullReference()
        {
            NavigationView navView = null;
            var items = new ObservableCollection<string> { "Sel0", "Sel1", "Sel2", "Sel3", "Sel4", "Sel5", "Sel6", "Sel7" };
            var loaded = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                var selector = new NonNviTemplateSelector
                {
                    TextTemplate = (DataTemplate)XamlReader.Load(@"
<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
  <TextBlock Text='{Binding}'/>
</DataTemplate>")
                };
                navView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                    IsSettingsVisible = false,
                    IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                    Width = 300,
                    Height = 200,
                    MenuItemsSource = items,
                    MenuItemTemplateSelector = selector
                };
                navView.Loaded += (_, _) => loaded.Set();
                Content = navView;
                Content.UpdateLayout();
            });
            Verify.IsTrue(loaded.WaitOne(TimeSpan.FromSeconds(5)));

            RunOnUIThread.Execute(() =>
            {
                // Selecting an unrealized overflow item and removing realized items drives
                // NavigationViewItemsFactory::RecycleElementCore for factory-wrapped selector containers.
                navView.SelectedItem = items[items.Count - 1];
                Content.UpdateLayout();
                items.RemoveAt(0);
                Content.UpdateLayout();
            });
            DrainLowPriorityDispatcherQueue();

            RunOnUIThread.Execute(() =>
            {
                Content.UpdateLayout();
                Verify.AreEqual("Sel7", navView.SelectedItem);
            });
        }

        [TestMethod]
        public void VerifySelectionChangedOnClearUnderUnselectPrevItemHonorsIsSelected()
        {
            foreach (var mode in new[] { NavigationViewPaneDisplayMode.Left, NavigationViewPaneDisplayMode.Top })
            {
                var navView = SetupNavigationView(mode);
                NavigationViewItem first = null;
                NavigationViewItem second = null;
                NavigationViewItem fallback = null;
                long callbackToken = 0;

                RunOnUIThread.Execute(() =>
                {
                    first = (NavigationViewItem)navView.MenuItems[0];
                    second = (NavigationViewItem)navView.MenuItems[1];
                    fallback = new NavigationViewItem { Content = "Fallback" };
                    navView.MenuItems.Add(fallback);
                    Content.UpdateLayout();
                    navView.SelectedItem = first;
                });
                IdleSynchronizer.Wait();

                try
                {
                    RunOnUIThread.Execute(() =>
                    {
                        bool clearedFromDeselection = false;
                        callbackToken = first.RegisterPropertyChangedCallback(NavigationViewItem.IsSelectedProperty, (sender, dp) =>
                        {
                            if (!clearedFromDeselection && !first.IsSelected)
                            {
                                clearedFromDeselection = true;
                                navView.SelectedItem = null;
                            }
                        });
                        navView.SelectionChanged += (sender, args) =>
                        {
                            if (args.SelectedItem == null)
                            {
                                fallback.IsSelected = true;
                            }
                        };

                        navView.SelectedItem = second;
                        Verify.IsTrue(clearedFromDeselection, "Deselection callback should have cleared SelectedItem under UnselectPrevItem.");
                    });
                    DrainLowPriorityDispatcherQueue();

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.AreEqual(fallback, navView.SelectedItem, $"{mode}: SelectionChanged handler's IsSelected fallback must not be suppressed.");
                        Verify.IsTrue(fallback.IsSelected);
                        Verify.IsFalse(first.IsSelected);
                        Verify.IsFalse(second.IsSelected);
                    });
                }
                finally
                {
                    RunOnUIThread.Execute(() =>
                    {
                        if (callbackToken != 0 && first != null)
                        {
                            first.UnregisterPropertyChangedCallback(NavigationViewItem.IsSelectedProperty, callbackToken);
                        }
                    });
                }
            }
        }

        [TestMethod]
        public void VerifySelectionChangedFallbackAfterPaneDisplayModeChangeAndSelectedItemRemoval()
        {
            foreach (var pair in new[] {
                (Initial: NavigationViewPaneDisplayMode.Left, Switched: NavigationViewPaneDisplayMode.Top),
                (Initial: NavigationViewPaneDisplayMode.Top, Switched: NavigationViewPaneDisplayMode.Left) })
            {
                var navView = SetupNavigationView(pair.Initial);
                NavigationViewItem first = null;
                NavigationViewItem second = null;
                int selectionChangedCount = 0;

                RunOnUIThread.Execute(() =>
                {
                    first = (NavigationViewItem)navView.MenuItems[0];
                    second = (NavigationViewItem)navView.MenuItems[1];
                    navView.SelectedItem = first;
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    navView.PaneDisplayMode = pair.Switched;
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    navView.SelectionChanged += (sender, args) =>
                    {
                        selectionChangedCount++;
                        Verify.IsLessThanOrEqual(selectionChangedCount, 4, "SelectionChanged fallback must not recurse.");
                        if (args.SelectedItem == null && navView.MenuItems.Count > 0)
                        {
                            navView.SelectedItem = navView.MenuItems[0];
                        }
                    };

                    navView.MenuItems.RemoveAt(0);
                });
                DrainLowPriorityDispatcherQueue();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(second, navView.SelectedItem, $"{pair.Initial}->{pair.Switched}: fallback should select the remaining MenuItems[0].");
                    Verify.IsTrue(second.IsSelected);
                    Verify.AreEqual(2, selectionChangedCount, $"{pair.Initial}->{pair.Switched}: expected SelectionChanged for null clear and fallback selection.");
                });
            }
        }

        [TestMethod]
        public void VerifyClearingSelectionResetsIndicatorImmediatelyAndDispatchesSelectionChanged()
        {
            Log.Comment($"AnimationsEnabled={new UISettings().AnimationsEnabled}");
            foreach (var mode in new[] { NavigationViewPaneDisplayMode.Left, NavigationViewPaneDisplayMode.Top })
            {
                var navView = SetupNavigationView(mode);
                NavigationViewItem first = null;
                NavigationViewItem second = null;
                Rectangle firstIndicator = null;
                Rectangle secondIndicator = null;
                ScalarTransition transition = null;
                var events = new List<NavigationViewSelectionChangedEventArgs>();

                RunOnUIThread.Execute(() =>
                {
                    first = (NavigationViewItem)navView.MenuItems[0];
                    second = (NavigationViewItem)navView.MenuItems[1];
                    navView.SelectedItem = first;
                });
                IdleSynchronizer.Wait();

                // Same-turn clear then reselect: indicator resets immediately (avoiding GetElementVisual on
                // OpacityTransition), and the superseded null notification does not raise an extra SelectionChanged.
                RunOnUIThread.Execute(() =>
                {
                    firstIndicator = (Rectangle)VisualTreeUtils.FindVisualChildByName(first, "SelectionIndicator");
                    secondIndicator = (Rectangle)VisualTreeUtils.FindVisualChildByName(second, "SelectionIndicator");
                    Verify.IsNotNull(firstIndicator);
                    Verify.IsNotNull(secondIndicator);

                    transition = new ScalarTransition();
                    firstIndicator.OpacityTransition = transition;
                    secondIndicator.OpacityTransition = transition;
                    navView.SelectionChanged += (sender, args) => events.Add(args);

                    navView.SelectedItem = null;
                    Verify.AreEqual(0.0, firstIndicator.Opacity, "Indicator must hide synchronously when SelectedItem is cleared.");

                    navView.SelectedItem = second;
                    Verify.AreEqual(second, navView.SelectedItem);
                    Verify.IsFalse(first.IsSelected);
                    Verify.IsTrue(second.IsSelected);
                    Verify.AreEqual(0.0, firstIndicator.Opacity);
                    Verify.AreEqual(1.0, secondIndicator.Opacity);
                    Verify.AreEqual(transition, firstIndicator.OpacityTransition);
                    Verify.AreEqual(transition, secondIndicator.OpacityTransition);
                    Verify.AreEqual(1, events.Count, "Same-turn clear followed by reselect should raise SelectionChanged only for the final selection.");
                    if (events.Count > 0)
                    {
                        Verify.AreEqual(second, events[0].SelectedItem);
                    }
                });
                DrainLowPriorityDispatcherWork(navView);

                // Standalone clear: indicator resets synchronously and Normal-priority SelectionChanged runs
                // before IdleSynchronizer.Wait() returns (without draining Low-priority dispatcher work).
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(1, events.Count);
                    events.Clear();
                    navView.SelectedItem = null;
                    Verify.AreEqual(0.0, secondIndicator.Opacity, "Indicator must hide synchronously when SelectedItem is cleared.");
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(1, events.Count, "Clearing selection must raise SelectionChanged at Normal priority.");
                    if (events.Count > 0)
                    {
                        Verify.IsNull(events[0].SelectedItem);
                        Verify.IsNull(events[0].SelectedItemContainer);
                        Verify.IsFalse(events[0].IsSettingsSelected);
                        Verify.IsTrue(events[0].RecommendedNavigationTransitionInfo is Microsoft.UI.Xaml.Media.Animation.EntranceNavigationTransitionInfo);
                    }
                });
            }
        }

        [TestMethod]
        public void VerifyClearingSelectionWithUnrealizedItemsAndCollapsedParent()
        {
            var (navView, parentItem, childItem, otherItem) = SetupDataBoundHierarchyNavigationView();
            NavigationViewItem parentContainer = null;
            Rectangle parentIndicator = null;
            var events = new List<NavigationViewSelectionChangedEventArgs>();

            // 1. Pending unrealized selection cancelled by SelectedItem = null: only the null SelectionChanged fires.
            RunOnUIThread.Execute(() =>
            {
                parentContainer = (NavigationViewItem)navView.ContainerFromMenuItem(parentItem);
                Verify.IsNotNull(parentContainer);
                parentIndicator = (Rectangle)VisualTreeUtils.FindVisualChildByName(parentContainer, "SelectionIndicator");
                Verify.IsNotNull(parentIndicator);
                Verify.IsNull(navView.ContainerFromMenuItem(childItem));

                navView.SelectionChanged += (sender, args) => events.Add(args);
                navView.SelectedItem = childItem;
                Verify.AreEqual(0, events.Count);
                navView.SelectedItem = null;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, events.Count, "Clearing selection must raise SelectionChanged at Normal priority.");
                if (events.Count > 0)
                {
                    Verify.IsNull(events[0].SelectedItem);
                    Verify.IsNull(events[0].SelectedItemContainer);
                    Verify.IsFalse(events[0].IsSettingsSelected);
                }
            });
            DrainLowPriorityDispatcherWork(navView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, events.Count, "The superseded unrealized selection must not raise a stale SelectionChanged.");
                events.Clear();
            });

            // 2. Clearing when a collapsed parent holds the active indicator resets the parent's indicator synchronously.
            RunOnUIThread.Execute(() => navView.SelectedItem = childItem);
            DrainLowPriorityDispatcherWork(navView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(parentContainer.IsChildSelected);
                Verify.AreEqual(1.0, parentIndicator.Opacity);
                events.Clear();

                navView.SelectedItem = null;
                Verify.IsFalse(parentContainer.IsChildSelected);
                Verify.AreEqual(0.0, parentIndicator.Opacity, "Collapsed parent indicator must hide synchronously when SelectedItem is cleared.");
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, events.Count);
                if (events.Count > 0)
                {
                    Verify.IsNull(events[0].SelectedItem);
                    Verify.IsNull(events[0].SelectedItemContainer);
                }
            });

            // 3. Same-turn clear followed by selecting an unrealized item: the stale Normal-priority clear callback
            // must not prematurely complete or overwrite the pending unrealized selection.
            var (navView2, _, unrealizedChild, otherItem2) = SetupDataBoundHierarchyNavigationView();
            var events2 = new List<NavigationViewSelectionChangedEventArgs>();
            RunOnUIThread.Execute(() => navView2.SelectedItem = otherItem2);
            IdleSynchronizer.Wait();

            int eventsAfterNormalTick = -1;
            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(navView2.ContainerFromMenuItem(unrealizedChild), "Precondition: target child has no realized container.");
                navView2.SelectionChanged += (sender, args) => events2.Add(args);
                navView2.SelectedItem = null;
                navView2.SelectedItem = unrealizedChild;
                Verify.AreEqual(0, events2.Count, "Precondition: unrealized selection must remain pending.");
                // Same-priority callbacks execute FIFO, so this probe runs right after the stale clear callback.
                navView2.DispatcherQueue.TryEnqueue(Microsoft.UI.Dispatching.DispatcherQueuePriority.Normal, () =>
                {
                    eventsAfterNormalTick = events2.Count;
                });
            });
            DrainLowPriorityDispatcherWork(navView2);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(0, eventsAfterNormalTick, "Stale Normal-priority clear callback must not prematurely complete the pending unrealized selection.");
                Verify.AreEqual(unrealizedChild, navView2.SelectedItem);
                Verify.AreEqual(1, events2.Count, "Only the final unrealized selection should raise SelectionChanged.");
                if (events2.Count > 0)
                {
                    Verify.AreEqual(unrealizedChild, events2[0].SelectedItem);
                }
            });
        }

        [TestMethod]
        public void VerifyClearingSelectionInTopOverflowItemInvokedDoesNotLightIndicator()
        {
            var items = new ObservableCollection<Category>
            {
                NewCategory("Primary Item Alpha"),
                NewCategory("Primary Item Beta"),
                NewCategory("Primary Item Gamma"),
                NewCategory("Overflow Item Delta"),
                NewCategory("Overflow Item Epsilon"),
                NewCategory("Overflow Item Zeta")
            };
            var navView = SetupDataBoundNavigationView(items, NavigationViewPaneDisplayMode.Top, 220);
            Button overflowButton = null;
            Category invokedOverflowItem = null;
            var events = new List<NavigationViewSelectionChangedEventArgs>();

            RunOnUIThread.Execute(() =>
            {
                navView.SelectedItem = items[0];
                overflowButton = (Button)VisualTreeUtils.FindVisualChildByName(navView, "TopNavOverflowButton");
                Verify.IsNotNull(overflowButton);
                Verify.AreEqual(Visibility.Visible, overflowButton.Visibility, "Precondition: items overflow");
                (FrameworkElementAutomationPeer.CreatePeerForElement(overflowButton)
                    .GetPattern(PatternInterface.Invoke) as IInvokeProvider).Invoke();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var overflowRepeater = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(
                    ((Flyout)overflowButton.Flyout).Content, "TopNavMenuItemsOverflowHost");
                Verify.IsNotNull(overflowRepeater);
                Verify.IsGreaterThan(overflowRepeater.ItemsSourceView.Count, 0, "Precondition: overflow has items");
                invokedOverflowItem = (Category)overflowRepeater.ItemsSourceView.GetAt(0);
                var overflowContainer = overflowRepeater.TryGetElement(0) as NavigationViewItem;
                Verify.IsNotNull(overflowContainer);

                navView.SelectionChanged += (sender, args) => events.Add(args);
                navView.ItemInvoked += (sender, args) => navView.SelectedItem = null;

                (FrameworkElementAutomationPeer.CreatePeerForElement(overflowContainer) as IInvokeProvider).Invoke();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(navView.SelectedItem);
                Verify.AreEqual(1, events.Count);
                if (events.Count > 0)
                {
                    Verify.IsNull(events[0].SelectedItem);
                    Verify.IsNull(events[0].SelectedItemContainer);
                }
            });
            Verify.IsFalse(ItemHasSelectionIndicator(navView, invokedOverflowItem.Content),
                "Clearing selection during top-nav overflow invocation must not leave the invoked item's indicator lit after layout.");
            Verify.IsFalse(ItemHasSelectionIndicator(navView, items[0].Content),
                "Previously selected primary item's indicator must be hidden.");
        }

        [TestMethod]
        public void VerifyRemovingSelectedItemDispatchesSelectionChangedAfterCollectionUpdate()
        {
            var items = new ObservableCollection<Category>
            {
                NewCategory("First"),
                NewCategory("Second"),
                NewCategory("Third")
            };
            var navView = SetupDataBoundNavigationView(items);
            bool inRemove = false;
            bool raisedDuringRemove = false;
            int countAfterNormalTick = -1;
            var selectedItems = new List<object>();

            RunOnUIThread.Execute(() =>
            {
                navView.SelectedItem = items[0];
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                navView.SelectionChanged += (sender, args) =>
                {
                    if (inRemove)
                    {
                        raisedDuringRemove = true;
                    }
                    selectedItems.Add(args.SelectedItem);
                    if (args.SelectedItem == null && items.Count > 0)
                    {
                        navView.SelectedItem = items[0];
                    }
                };

                inRemove = true;
                try
                {
                    items.RemoveAt(0);
                }
                finally
                {
                    inRemove = false;
                }

                // Same-priority callbacks execute FIFO, so a Normal-priority probe enqueued right
                // after RemoveAt runs after a Normal-priority clear but before a Low-priority one.
                navView.DispatcherQueue.TryEnqueue(Microsoft.UI.Dispatching.DispatcherQueuePriority.Normal, () =>
                {
                    countAfterNormalTick = selectedItems.Count;
                });
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(raisedDuringRemove, "SelectionChanged(null) must not re-enter synchronously during CollectionChanged.");
                Verify.AreEqual(2, countAfterNormalTick, "Removing the selected item must dispatch SelectionChanged(null) and complete the fallback reselection at Normal priority.");
                Verify.AreEqual(items[0], navView.SelectedItem);
                Verify.AreEqual(2, selectedItems.Count);
                if (selectedItems.Count >= 2)
                {
                    Verify.IsNull(selectedItems[0]);
                    Verify.AreEqual(items[0], selectedItems[1]);
                }
            });
        }

        [TestMethod]
        public void VerifyIndicatorOpacityCallbackSelectionSurvivesClearingSelection()
        {
            foreach (var redirectToUnrealized in new[] { true, false })
            {
                var (navView, parentItem, childItem, otherItem) = SetupDataBoundHierarchyNavigationView();
                var targetItem = redirectToUnrealized ? childItem : parentItem;
                Rectangle otherIndicator = null;
                long opacityToken = 0;
                bool redirected = false;
                var events = new List<NavigationViewSelectionChangedEventArgs>();

                RunOnUIThread.Execute(() => navView.SelectedItem = otherItem);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment($"RedirectToUnrealized={redirectToUnrealized}");
                    var otherContainer = (NavigationViewItem)navView.ContainerFromMenuItem(otherItem);
                    Verify.IsNotNull(otherContainer);
                    otherIndicator = (Rectangle)VisualTreeUtils.FindVisualChildByName(otherContainer, "SelectionIndicator");
                    Verify.IsNotNull(otherIndicator);
                    Verify.AreEqual(1.0, otherIndicator.Opacity);
                    if (redirectToUnrealized)
                    {
                        Verify.IsNull(navView.ContainerFromMenuItem(childItem), "Precondition: target child has no realized container.");
                    }

                    opacityToken = otherIndicator.RegisterPropertyChangedCallback(UIElement.OpacityProperty, (sender, dp) =>
                    {
                        if (!redirected && otherIndicator.Opacity == 0.0)
                        {
                            redirected = true;
                            navView.SelectedItem = targetItem;
                        }
                    });
                    navView.SelectionChanged += (sender, args) => events.Add(args);

                    navView.SelectedItem = null;
                    Verify.IsTrue(redirected, "The indicator Opacity callback should have run while clearing selection.");
                    Verify.AreEqual(targetItem, navView.SelectedItem);
                });
                DrainLowPriorityDispatcherWork(navView);

                RunOnUIThread.Execute(() =>
                {
                    otherIndicator.UnregisterPropertyChangedCallback(UIElement.OpacityProperty, opacityToken);
                    Verify.AreEqual(targetItem, navView.SelectedItem);
                    Verify.AreEqual(1, events.Count, "The reentrant selection should raise a single SelectionChanged for the redirected item.");
                    if (events.Count > 0)
                    {
                        Verify.AreEqual(targetItem, events[0].SelectedItem);
                    }
                });
                Verify.IsTrue(ItemHasSelectionIndicator(navView, "Parent"), "Selection indicator should be on Parent.");
                Verify.IsFalse(ItemHasSelectionIndicator(navView, "Other"), "Previous indicator should remain hidden.");

                // Clearing again verifies m_activeIndicator stayed tracked after the reentrant redirect.
                RunOnUIThread.Execute(() => navView.SelectedItem = null);
                IdleSynchronizer.Wait();
                Verify.IsFalse(ItemHasSelectionIndicator(navView, "Parent"), "Parent indicator should hide when selection is subsequently cleared.");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that a selection made from an indicator's Opacity callback, as the selection animation starts or ends, keeps the only visible selection indicator.")]
        public void VerifyIndicatorOpacityCallbackSelectionSurvivesSelectionAnimation()
        {
            if (!new UISettings().AnimationsEnabled)
            {
                Log.Result(TestResult.Skipped, "Selection indicator animations must be enabled to exercise their callbacks.");
                return;
            }

            foreach (var (fromIncoming, clearsSelection) in new[] { (true, false), (true, true), (false, false), (false, true) })
            {
                Log.Comment($"FromIncoming={fromIncoming}, ClearsSelection={clearsSelection}");
                var items = new ObservableCollection<Category> { NewCategory("First"), NewCategory("Second"), NewCategory("Third") };
                var navView = SetupDataBoundNavigationView(items);
                var redirectedItem = clearsSelection ? null : items[2];
                Rectangle firstIndicator = null;
                Rectangle secondIndicator = null;
                Visual firstVisual = null;
                Visual secondVisual = null;
                bool redirected = false;

                RunOnUIThread.Execute(() => navView.SelectedItem = items[0]);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    firstIndicator = (Rectangle)VisualTreeUtils.FindVisualChildByName(navView.ContainerFromMenuItem(items[0]), "SelectionIndicator");
                    secondIndicator = (Rectangle)VisualTreeUtils.FindVisualChildByName(navView.ContainerFromMenuItem(items[1]), "SelectionIndicator");
                    firstVisual = ElementCompositionPreview.GetElementVisual(firstIndicator);
                    secondVisual = ElementCompositionPreview.GetElementVisual(secondIndicator);

                    // The incoming indicator is lit when the animation starts, and the outgoing one is hidden when it ends.
                    var indicator = fromIncoming ? secondIndicator : firstIndicator;
                    indicator.RegisterPropertyChangedCallback(UIElement.OpacityProperty, (sender, dp) =>
                    {
                        if (!redirected && indicator.Opacity == (fromIncoming ? 1.0 : 0.0))
                        {
                            redirected = true;
                            navView.SelectedItem = redirectedItem;
                        }
                    });
                    navView.SelectedItem = items[1];
                });

                WaitForNoSelectionIndicator(navView, "First", "The first item should lose its selection indicator.");
                WaitForNoSelectionIndicator(navView, "Second", "The item selected before the redirect should not keep its selection indicator.");
                Verify.AreEqual(!clearsSelection, ItemHasSelectionIndicator(navView, "Third"), "Only the redirected selection should show an indicator.");

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(redirected, "The indicator's Opacity callback should have run.");
                    Verify.AreEqual(redirectedItem, navView.SelectedItem);
                    // XAML and the animation share the composition visual, so a leftover value there is visible even when UIElement.Opacity is 0.
                    Verify.AreEqual(0.0f, firstVisual.Opacity);
                    Verify.AreEqual(0.0f, secondVisual.Opacity);

                    navView.SelectedItem = null;
                });
                IdleSynchronizer.Wait();
                Verify.IsFalse(ItemHasSelectionIndicator(navView, "Third"), "The redirected item's indicator should still be tracked and hide with the selection.");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that a selection indicator stays lit when the selection changes during its animation and the new selection shows the same indicator.")]
        public void VerifySharedSelectionIndicatorStaysLitDuringAnimation()
        {
            if (!new UISettings().AnimationsEnabled)
            {
                Log.Result(TestResult.Skipped, "Selection indicator animations must be enabled to change the selection during one.");
                return;
            }

            // A collapsed parent shows the indicator for itself and for its children.
            foreach (var (selectsParent, fromOpacityCallback) in new[] { (false, false), (true, false), (false, true), (true, true) })
            {
                Log.Comment($"SelectsParent={selectsParent}, FromOpacityCallback={fromOpacityCallback}");
                var navView = SetupNavigationView(NavigationViewPaneDisplayMode.Left);
                NavigationViewItem parent = null;
                NavigationViewItem other = null;
                Rectangle parentIndicator = null;
                bool changedAgain = false;
                bool wasHidden = false;
                var animationEnded = new ManualResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    parent = (NavigationViewItem)navView.MenuItems[0];
                    parent.MenuItems.Add(new NavigationViewItem { Content = "First child" });
                    parent.MenuItems.Add(new NavigationViewItem { Content = "Second child" });
                    other = (NavigationViewItem)navView.MenuItems[1];
                    navView.SelectedItem = other;
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    void ChangeSelectionAgain()
                    {
                        changedAgain = true;
                        navView.SelectedItem = selectsParent ? parent : parent.MenuItems[1];
                    }

                    parentIndicator = (Rectangle)VisualTreeUtils.FindVisualChildByName(parent, "SelectionIndicator");
                    parentIndicator.RegisterPropertyChangedCallback(UIElement.OpacityProperty, (sender, dp) =>
                    {
                        wasHidden |= changedAgain && parentIndicator.Opacity == 0.0;
                        if (fromOpacityCallback && !changedAgain && parentIndicator.Opacity == 1.0)
                        {
                            ChangeSelectionAgain();
                        }
                    });

                    var otherIndicator = (Rectangle)VisualTreeUtils.FindVisualChildByName(other, "SelectionIndicator");
                    otherIndicator.RegisterPropertyChangedCallback(UIElement.OpacityProperty, (sender, dp) =>
                    {
                        if (otherIndicator.Opacity == 0.0)
                        {
                            animationEnded.Set();
                        }
                    });

                    navView.SelectedItem = parent.MenuItems[0];
                    Verify.AreEqual(1.0, otherIndicator.Opacity, "The previous indicator stays lit while the animation runs.");
                    if (!fromOpacityCallback)
                    {
                        ChangeSelectionAgain();
                    }
                });

                Verify.IsTrue(animationEnded.WaitOne(TimeSpan.FromSeconds(5)), "The previous indicator should be hidden when the animation ends.");
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(changedAgain, "The selection should have changed during the animation.");
                    Verify.IsFalse(wasHidden, "The parent's indicator should stay lit while the selection moves on.");
                    Verify.AreEqual(1.0, parentIndicator.Opacity);
                });
            }
        }

        [TestMethod]
        public void VerifySelectionIndicatorVisualResetAfterAnimation()
        {
            if (!new UISettings().AnimationsEnabled)
            {
                Log.Result(TestResult.Skipped, "Selection indicator animations must be enabled to exercise cleanup.");
                return;
            }

            foreach (var mode in new[] { NavigationViewPaneDisplayMode.Left, NavigationViewPaneDisplayMode.Top })
            {
                var navView = SetupNavigationView(mode);
                NavigationViewItem first = null;
                NavigationViewItem second = null;
                Rectangle firstIndicator = null;
                Rectangle secondIndicator = null;
                Visual firstVisual = null;
                Visual secondVisual = null;
                CompositionScopedBatch batch = null;
                using var completed = new AutoResetEvent(false);
                void OnCompleted(object sender, CompositionBatchCompletedEventArgs args) => completed.Set();

                RunOnUIThread.Execute(() =>
                {
                    first = (NavigationViewItem)navView.MenuItems[0];
                    second = (NavigationViewItem)navView.MenuItems[1];
                    navView.SelectedItem = first;
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    firstIndicator = (Rectangle)VisualTreeUtils.FindVisualChildByName(first, "SelectionIndicator");
                    secondIndicator = (Rectangle)VisualTreeUtils.FindVisualChildByName(second, "SelectionIndicator");
                    firstVisual = ElementCompositionPreview.GetElementVisual(firstIndicator);
                    secondVisual = ElementCompositionPreview.GetElementVisual(secondIndicator);
                    foreach (var visual in new[] { firstVisual, secondVisual })
                    {
                        visual.Offset = new Vector3(3, 4, 0);
                        visual.Scale = new Vector3(0.5f, 0.5f, 1);
                        visual.Opacity = 0.5f;
                    }
                    batch = Microsoft.UI.Xaml.Media.CompositionTarget.GetCompositorForCurrentThread().CreateScopedBatch(CompositionBatchTypes.Animation);
                    batch.Completed += OnCompleted;
                    navView.SelectedItem = second;
                    batch.End();
                });
                bool animationsCompleted = completed.WaitOne(TimeSpan.FromSeconds(5));
                RunOnUIThread.Execute(() => batch.Completed -= OnCompleted);
                Verify.IsTrue(animationsCompleted, "Selection animations completed.");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(0.0, firstIndicator.Opacity);
                    Verify.AreEqual(1.0, secondIndicator.Opacity);
                    foreach (var visual in new[] { firstVisual, secondVisual })
                    {
                        Verify.AreEqual(Vector3.Zero, visual.Offset);
                        Verify.AreEqual(Vector3.One, visual.Scale);
                    }
                    Verify.AreEqual(0.0f, firstVisual.Opacity);
                    Verify.AreEqual(1.0f, secondVisual.Opacity);
                    navView.SelectedItem = null;
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(0.0f, secondVisual.Opacity);
                    navView.SelectedItem = first;
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(first.IsSelected);
                    Verify.IsFalse(second.IsSelected);
                    Verify.AreEqual(1.0f, firstVisual.Opacity);
                    Verify.AreEqual(0.0f, secondVisual.Opacity);
                });
            }
        }

        [TestMethod]
        public void VerifySelectionWithOpacityTransition()
        {
            if (!new UISettings().AnimationsEnabled)
            {
                Log.Result(TestResult.Skipped, "Selection indicator animations must be enabled to exercise this regression.");
                return;
            }

            foreach (var paneDisplayMode in new[] { NavigationViewPaneDisplayMode.Left, NavigationViewPaneDisplayMode.Top })
            {
                var navView = SetupNavigationView(paneDisplayMode);
                NavigationViewItem first = null;
                NavigationViewItem second = null;
                ScalarTransition transition = null;

                RunOnUIThread.Execute(() =>
                {
                    first = (NavigationViewItem)navView.MenuItems[0];
                    second = (NavigationViewItem)navView.MenuItems[1];
                    transition = new ScalarTransition();
                    navView.OpacityTransition = transition;
                    Verify.Throws<UnauthorizedAccessException>(() =>
                    {
                        Microsoft.UI.Xaml.Hosting.ElementCompositionPreview.GetElementVisual(navView);
                    });
                    navView.SelectedItem = first;
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(first.IsSelected);
                    Verify.IsNotNull(VisualTreeUtils.FindVisualChildByName(first, "SelectionIndicator"));
                    Verify.IsNotNull(VisualTreeUtils.FindVisualChildByName(second, "SelectionIndicator"));
                    navView.SelectedItem = second;
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(second, navView.SelectedItem);
                    Verify.IsTrue(second.IsSelected);
                    Verify.IsFalse(first.IsSelected);
                    Verify.AreEqual(transition, navView.OpacityTransition);
                    navView.Opacity = 0.5;
                    navView.SelectedItem = first;
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(first, navView.SelectedItem);
                    Verify.IsTrue(first.IsSelected);
                    Verify.IsFalse(second.IsSelected);
                    Verify.AreEqual(0.5, navView.Opacity);
                    navView.Opacity = 1.0;
                });
            }
        }

        [TestMethod]
        public void VerifyClosedCompactVisualState()
        {
            NavigationView navView = null;
            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView();
                Content = navView;

                var template = (DataTemplate)XamlReader.Load(@"
                    <DataTemplate
                        xmlns ='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                        xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                        xmlns:controls='using:Microsoft.UI.Xaml.Controls'>
                        <controls:NavigationViewItem
                            Content='Item'>
                            <controls:NavigationViewItem.Icon>
                                <SymbolIcon Symbol='Home' />
                            </controls:NavigationViewItem.Icon>
                         </controls:NavigationViewItem>
                      </DataTemplate>");
                navView.MenuItemTemplate = template;
                navView.IsPaneOpen = false;
                navView.IsSettingsVisible = false;

                RoutedEventHandler loaded = null;
                loaded = (object sender, RoutedEventArgs args) =>
                {
                    navView.Loaded -= loaded;

                    var items = new List<object>() { new object() }; ;
                    navView.MenuItemsSource = items;
                };
                navView.Loaded += loaded;

                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var footerRepeater = VisualTreeUtils.FindVisualChildByName(navView, "MenuItemsHost") as FrameworkElement;
                var menuItem = VisualTreeHelper.GetChild(footerRepeater, 0) as FrameworkElement;
                var menuItemLayoutRoot = VisualTreeHelper.GetChild(menuItem, 0) as FrameworkElement;
                var navItemPresenter = VisualTreeHelper.GetChild(menuItemLayoutRoot, 0) as FrameworkElement;
                var navItemPresenterLayoutRoot = VisualTreeHelper.GetChild(navItemPresenter, 0) as FrameworkElement;
                var statesGroups = VisualStateManager.GetVisualStateGroups(navItemPresenterLayoutRoot);

                string navItemPresenter1CurrentState = null;
                foreach (var visualStateGroup in statesGroups)
                {
                    if (visualStateGroup.Name == "PaneAndTopLevelItemStates")
                    {
                        navItemPresenter1CurrentState = visualStateGroup.CurrentState.Name;
                    }
                }

                Verify.AreEqual("ClosedCompactAndTopLevelItem", navItemPresenter1CurrentState);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that NavigationViewItems placed directly in PaneFooter/PaneCustomContent are not clipped when the pane is closed in compact mode (#10415, #11108).")]
        public void VerifyPaneFooterItemIsNotClippedInClosedCompactPane()
        {
            NavigationView navView = null;
            NavigationViewItem menuItem = null;
            NavigationViewItem footerItem = null;
            NavigationViewItem customContentItem = null;
            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView();
                menuItem = new NavigationViewItem() { Content = "Menu", Icon = new SymbolIcon(Symbol.Home) };
                footerItem = new NavigationViewItem() { Content = "Exit", Icon = new SymbolIcon(Symbol.Home) };
                customContentItem = new NavigationViewItem() { Content = "Custom", Icon = new SymbolIcon(Symbol.Home) };
                navView.MenuItems.Add(menuItem);
                navView.PaneFooter = footerItem;
                navView.PaneCustomContent = customContentItem;
                navView.IsSettingsVisible = false;
                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.LeftCompact;
                navView.IsPaneOpen = false;
                navView.Width = 800.0;
                navView.Height = 600.0;
                Content = navView;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("ClosedCompactAndTopLevelItem", GetPaneAndTopLevelItemState(menuItem), "Menu item state");
                Verify.AreEqual("ClosedCompactAndTopLevelItem", GetPaneAndTopLevelItemState(footerItem), "PaneFooter item state");
                Verify.AreEqual("ClosedCompactAndTopLevelItem", GetPaneAndTopLevelItemState(customContentItem), "PaneCustomContent item state");

                VerifyContentGridIsNotClipped(menuItem, "Menu item");
                VerifyContentGridIsNotClipped(footerItem, "PaneFooter item");
                VerifyContentGridIsNotClipped(customContentItem, "PaneCustomContent item");

                navView.IsPaneOpen = true;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // When the pane is open, the items should go back to the regular (non compact) layout.
                Verify.AreEqual("NotClosedCompactAndTopLevelItem", GetPaneAndTopLevelItemState(menuItem), "Menu item state (pane open)");
                Verify.AreEqual("NotClosedCompactAndTopLevelItem", GetPaneAndTopLevelItemState(footerItem), "PaneFooter item state (pane open)");
                Verify.AreEqual("NotClosedCompactAndTopLevelItem", GetPaneAndTopLevelItemState(customContentItem), "PaneCustomContent item state (pane open)");

                navView.IsPaneOpen = false;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("ClosedCompactAndTopLevelItem", GetPaneAndTopLevelItemState(footerItem), "PaneFooter item state (pane closed again)");
                VerifyContentGridIsNotClipped(footerItem, "PaneFooter item (pane closed again)");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that a PaneFooter/PaneCustomContent NavigationViewItem follows runtime changes that switch the pane in and out of closed compact (thresholds, PaneDisplayMode, moving the item).")]
        public void VerifyPaneFooterItemClosedCompactStateFollowsRuntimeChanges()
        {
            NavigationView navView = null;
            NavigationViewItem footerItem = null;
            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView();
                navView.MenuItems.Add(new NavigationViewItem() { Content = "Menu", Icon = new SymbolIcon(Symbol.Home) });
                navView.IsSettingsVisible = false;
                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.Auto;
                navView.CompactModeThresholdWidth = 400.0;
                navView.ExpandedModeThresholdWidth = 500.0;
                navView.Width = 800.0;
                navView.Height = 600.0;
                Content = navView;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // PaneFooter is set after the NavigationView is loaded.
                footerItem = new NavigationViewItem() { Content = "Exit", Icon = new SymbolIcon(Symbol.Home) };
                navView.PaneFooter = footerItem;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(NavigationViewDisplayMode.Expanded, navView.DisplayMode);
                Verify.AreEqual("NotClosedCompactAndTopLevelItem", GetPaneAndTopLevelItemState(footerItem), "Expanded");

                // Auto mode: raising ExpandedModeThresholdWidth at runtime switches to compact.
                navView.ExpandedModeThresholdWidth = 1000.0;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(NavigationViewDisplayMode.Compact, navView.DisplayMode);
                Verify.AreEqual("ClosedCompactAndTopLevelItem", GetPaneAndTopLevelItemState(footerItem), "Compact via ExpandedModeThresholdWidth");
                VerifyContentGridIsNotClipped(footerItem, "Compact via ExpandedModeThresholdWidth");

                // Raising CompactModeThresholdWidth at runtime switches to minimal (overlay, not compact).
                navView.CompactModeThresholdWidth = 900.0;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(NavigationViewDisplayMode.Minimal, navView.DisplayMode);
                Verify.AreEqual("NotClosedCompactAndTopLevelItem", GetPaneAndTopLevelItemState(footerItem), "Minimal via CompactModeThresholdWidth");

                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.LeftCompact;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("ClosedCompactAndTopLevelItem", GetPaneAndTopLevelItemState(footerItem), "LeftCompact set at runtime");

                // Move the item from PaneFooter to PaneCustomContent.
                navView.PaneFooter = null;
                navView.PaneCustomContent = footerItem;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("ClosedCompactAndTopLevelItem", GetPaneAndTopLevelItemState(footerItem), "Moved to PaneCustomContent");
                VerifyContentGridIsNotClipped(footerItem, "Moved to PaneCustomContent");

                // Move the item out of the pane into the content area.
                navView.PaneCustomContent = null;
                navView.Content = footerItem;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("NotClosedCompactAndTopLevelItem", GetPaneAndTopLevelItemState(footerItem), "Moved to the content area");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that an item first realized in MenuItems and then reused as PaneFooter and in Content gets its closed compact state recomputed on every move.")]
        public void VerifyItemReusedFromMenuItemsRefreshesClosedCompactStateOnEveryHost()
        {
            NavigationView navView = null;
            NavigationViewItem item = null;
            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView();
                item = new NavigationViewItem() { Content = "Reused", Icon = new SymbolIcon(Symbol.Home), InfoBadge = new InfoBadge() { Value = 5 } };
                navView.MenuItems.Add(item);
                navView.IsSettingsVisible = false;
                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.LeftCompact;
                navView.IsPaneOpen = false;
                navView.Width = 800.0;
                navView.Height = 600.0;
                Content = navView;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("ClosedCompactAndTopLevelItem", GetPaneAndTopLevelItemState(item), "In MenuItems");

                navView.MenuItems.Remove(item);
                Content.UpdateLayout();
                navView.PaneFooter = item;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("ClosedCompactAndTopLevelItem", GetPaneAndTopLevelItemState(item), "Moved to PaneFooter");
                VerifyContentGridIsNotClipped(item, "Moved to PaneFooter");

                navView.IsPaneOpen = true;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("NotClosedCompactAndTopLevelItem", GetPaneAndTopLevelItemState(item), "PaneFooter, pane open");

                navView.IsPaneOpen = false;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("ClosedCompactAndTopLevelItem", GetPaneAndTopLevelItemState(item), "PaneFooter, pane closed again");
                Verify.AreEqual(0, Grid.GetColumn(GetInfoBadgePresenter(item)), "PaneFooter, pane closed: InfoBadge uses the compact overlay");

                navView.PaneFooter = null;
                Content.UpdateLayout();
                navView.Content = item;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("NotClosedCompactAndTopLevelItem", GetPaneAndTopLevelItemState(item), "Moved to the content area");
                var infoBadgePresenter = GetInfoBadgePresenter(item);
                Verify.AreEqual(2, Grid.GetColumn(infoBadgePresenter), "Content area: InfoBadge is in its normal column");
                Verify.AreEqual(VerticalAlignment.Center, infoBadgePresenter.VerticalAlignment, "Content area: InfoBadge is not in the compact overlay position");
            });
        }

        private static FrameworkElement GetInfoBadgePresenter(NavigationViewItem item)
        {
            var presenter = VisualTreeUtils.FindVisualChildByName(item, "NavigationViewItemPresenter");
            return (FrameworkElement)VisualTreeUtils.FindVisualChildByName(presenter, "InfoBadgePresenter");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that an item first loaded in NavigationView.Content and then moved into MenuItems gets the closed compact state of a top-level menu item.")]
        public void VerifyItemMovedFromContentToMenuItemsGetsClosedCompactState()
        {
            NavigationView navView = null;
            NavigationViewItem item = null;
            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView();
                item = new NavigationViewItem() { Content = "Moved", Icon = new SymbolIcon(Symbol.Home) };
                navView.MenuItems.Add(new NavigationViewItem() { Content = "Menu", Icon = new SymbolIcon(Symbol.Home) });
                navView.Content = item;
                navView.IsSettingsVisible = false;
                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.LeftCompact;
                navView.IsPaneOpen = false;
                navView.Width = 800.0;
                navView.Height = 600.0;
                Content = navView;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("NotClosedCompactAndTopLevelItem", GetPaneAndTopLevelItemState(item), "In Content");

                navView.Content = null;
                Content.UpdateLayout();
                navView.MenuItems.Add(item);
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("ClosedCompactAndTopLevelItem", GetPaneAndTopLevelItemState(item), "Moved to MenuItems");
                VerifyContentGridIsNotClipped(item, "Moved to MenuItems");

                navView.IsPaneOpen = true;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("NotClosedCompactAndTopLevelItem", GetPaneAndTopLevelItemState(item), "MenuItems, pane open");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that an item moved from one NavigationView to another follows the closed compact state of the new NavigationView.")]
        public void VerifyItemMovedToAnotherNavigationViewFollowsItsPane()
        {
            NavigationView navViewA = null;
            NavigationView navViewB = null;
            NavigationViewItem item = null;
            RunOnUIThread.Execute(() =>
            {
                navViewA = new NavigationView() { IsSettingsVisible = false, PaneDisplayMode = NavigationViewPaneDisplayMode.LeftCompact, IsPaneOpen = false, Width = 400.0, Height = 600.0 };
                navViewB = new NavigationView() { IsSettingsVisible = false, PaneDisplayMode = NavigationViewPaneDisplayMode.LeftCompact, IsPaneOpen = true, Width = 400.0, Height = 600.0 };
                navViewA.MenuItems.Add(new NavigationViewItem() { Content = "A menu", Icon = new SymbolIcon(Symbol.Home) });
                navViewB.MenuItems.Add(new NavigationViewItem() { Content = "B menu", Icon = new SymbolIcon(Symbol.Home) });
                item = new NavigationViewItem() { Content = "Moved", Icon = new SymbolIcon(Symbol.Home) };
                navViewA.PaneFooter = item;
                var panel = new StackPanel() { Orientation = Orientation.Horizontal };
                panel.Children.Add(navViewA);
                panel.Children.Add(navViewB);
                Content = panel;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("ClosedCompactAndTopLevelItem", GetPaneAndTopLevelItemState(item), "A PaneFooter, A closed");

                navViewB.IsPaneOpen = true;
                navViewA.PaneFooter = null;
                Content.UpdateLayout();
                navViewB.PaneFooter = item;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(navViewB.IsPaneOpen, "B pane is open");
                Verify.IsFalse(navViewA.IsPaneOpen, "A pane is closed");
                Verify.AreEqual("NotClosedCompactAndTopLevelItem", GetPaneAndTopLevelItemState(item), "B PaneFooter, B open");

                navViewB.IsPaneOpen = false;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("ClosedCompactAndTopLevelItem", GetPaneAndTopLevelItemState(item), "B PaneFooter, B closed");

                // The item now follows B's pane state: its NavigationView reference switched to B, so A's pane doesn't change it.
                // (This doesn't prove A's callbacks were revoked, since a leaked callback would also re-read B's SplitView. The revoker
                // assignment in PrepNavigationViewItem drops them.)
                navViewA.IsPaneOpen = true;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("ClosedCompactAndTopLevelItem", GetPaneAndTopLevelItemState(item), "B PaneFooter, B closed, A opened");

                navViewB.PaneFooter = null;
                Content.UpdateLayout();
                navViewB.MenuItems.Add(item);
                navViewB.IsPaneOpen = true;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("NotClosedCompactAndTopLevelItem", GetPaneAndTopLevelItemState(item), "B MenuItems, B open");

                navViewB.IsPaneOpen = false;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("ClosedCompactAndTopLevelItem", GetPaneAndTopLevelItemState(item), "B MenuItems, B closed");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that a NavigationViewItem with children in PaneFooter gets the closed compact layout and its icon is not clipped.")]
        public void VerifyHierarchicalPaneFooterItemIsNotClippedInClosedCompactPane()
        {
            NavigationView navView = null;
            NavigationViewItem footerItem = null;
            NavigationViewItem footerChildItem = null;
            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView();
                navView.MenuItems.Add(new NavigationViewItem() { Content = "Menu", Icon = new SymbolIcon(Symbol.Home) });
                footerChildItem = new NavigationViewItem() { Content = "Child", Icon = new SymbolIcon(Symbol.Home) };
                footerItem = new NavigationViewItem() { Content = "Account", Icon = new SymbolIcon(Symbol.Home) };
                footerItem.MenuItems.Add(footerChildItem);
                navView.PaneFooter = footerItem;
                navView.IsSettingsVisible = false;
                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.LeftCompact;
                navView.IsPaneOpen = false;
                navView.Width = 800.0;
                navView.Height = 600.0;
                Content = navView;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("ClosedCompactAndTopLevelItem", GetPaneAndTopLevelItemState(footerItem), "Hierarchical PaneFooter item state");
                VerifyContentGridIsNotClipped(footerItem, "Hierarchical PaneFooter item");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that a NavigationViewItem in NavigationView.Content does not switch to the closed compact layout when the pane is closed in compact mode.")]
        public void VerifyContentAreaItemKeepsLayoutInClosedCompactPane()
        {
            NavigationView navView = null;
            NavigationViewItem contentItem = null;
            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView();
                navView.MenuItems.Add(new NavigationViewItem() { Content = "Menu", Icon = new SymbolIcon(Symbol.Home) });
                contentItem = new NavigationViewItem() { Content = "Row in content", Icon = new SymbolIcon(Symbol.Home) };
                var contentPanel = new StackPanel();
                contentPanel.Children.Add(contentItem);
                navView.Content = contentPanel;
                navView.IsSettingsVisible = false;
                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.LeftCompact;
                navView.IsPaneOpen = false;
                navView.Width = 800.0;
                navView.Height = 600.0;
                Content = navView;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("NotClosedCompactAndTopLevelItem", GetPaneAndTopLevelItemState(contentItem), "Content area item state (pane closed)");

                navView.IsPaneOpen = true;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                navView.IsPaneOpen = false;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("NotClosedCompactAndTopLevelItem", GetPaneAndTopLevelItemState(contentItem), "Content area item state (pane closed again)");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that an expanded top-level item is expanded again after the pane toggle button closes and reopens the pane while NavigationView gets unconstrained height from a StackPanel (#8291).")]
        public void VerifyExpandedItemIsRestoredAfterPaneToggleInStackPanel()
        {
            // Negative control first: a fixed-height host does not show the bug.
            VerifyExpandedItemIsRestoredAfterPaneToggle(useStackPanelHost: false);
            VerifyExpandedItemIsRestoredAfterPaneToggle(useStackPanelHost: true);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that expanding and collapsing a top-level item after the pane toggle button closes and reopens the pane lays the menu out like before the toggle while NavigationView gets unconstrained height from a StackPanel (#8291).")]
        public void VerifyExpandCollapseLayoutAfterPaneToggleInStackPanel()
        {
            // Negative control first: a fixed-height host does not show the bug.
            VerifyExpandCollapseLayoutAfterPaneToggle(useStackPanelHost: false);
            VerifyExpandCollapseLayoutAfterPaneToggle(useStackPanelHost: true);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that collapsing a top-level item gives its children's space back after an earlier expand/collapse cycle while the pane row is sized by its content: unconstrained height from a StackPanel, or a finite host with VerticalAlignment Top/Center (#8291). The test never calls UpdateLayout, so only the control's own invalidation can update the layout.")]
        public void VerifyCollapsingItemGivesSpaceBackInStackPanelHost()
        {
            // Negative control first: a fixed-height host gives the space back on main too. The Top/Center cases are finite
            // hosts where NavigationView is arranged at its content height, so the pane row is sized by the menu as in a StackPanel.
            var hosts = new (string Name, bool UseStackPanelHost, VerticalAlignment? Alignment)[]
            {
                ("Fixed-height host", false, null),
                ("StackPanel host", true, null),
                ("Top-aligned in finite host", false, VerticalAlignment.Top),
                ("Center-aligned in finite host", false, VerticalAlignment.Center),
            };
            foreach (var (host, useStackPanelHost, alignment) in hosts)
            {
                var navView = SetupHierarchicalNavigationViewFor8291(useStackPanelHost, out var parent, out _, out var create, alignment);

                double collapsedCreateTop = 0;
                double collapsedParentHeight = 0;
                RunOnUIThread.Execute(() =>
                {
                    // Layout slot, not TransformToVisual: the item's implicit offset animation would show an in-between position.
                    collapsedCreateTop = Microsoft.UI.Xaml.Controls.Primitives.LayoutInformation.GetLayoutSlot(create).Y;
                    collapsedParentHeight = parent.ActualHeight;
                });

                foreach (bool isExpanded in new[] { true, false, true, false })
                {
                    RunOnUIThread.Execute(() => parent.IsExpanded = isExpanded);
                    IdleSynchronizer.Wait();
                }

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsFalse(parent.IsExpanded, $"{host}: parent should be collapsed");
                    Verify.AreEqual(collapsedParentHeight, parent.ActualHeight, $"{host}: collapsed parent should shrink back to its own row");
                    Verify.AreEqual(collapsedCreateTop, Microsoft.UI.Xaml.Controls.Primitives.LayoutInformation.GetLayoutSlot(create).Y, $"{host}: next item should move back up");
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that the menu items get the extra height when the finite host of a Top-aligned NavigationView with scrolling menu items gets taller. When the menu limit fills the old row exactly, NavigationView and ItemsContainerGrid keep their sizes, so only the new available height can update the limit (#8291).")]
        public void VerifyMenuHeightLimitGrowsWithTopAlignedFiniteHost()
        {
            // The default template leaves a few pixels outside the menu limit (FooterContentBorder's bottom margin, and the
            // separator when the menu overflows), so NavigationView outgrows its old size and SizeChanged updates the limit.
            // A template without that margin (first case) leaves no slack: the limit holds NavigationView at its old size.
            var setups = new (string Name, bool IsSettingsVisible, bool RemoveFooterContentMargin)[]
            {
                ("Settings hidden, no FooterContentBorder margin", false, true),
                ("Settings hidden", false, false),
                ("Settings visible", true, false),
            };
            foreach (var (setup, isSettingsVisible, removeFooterContentMargin) in setups)
            {
                NavigationView navView = null;
                Grid host = null;
                RunOnUIThread.Execute(() =>
                {
                    navView = new NavigationView
                    {
                        IsSettingsVisible = isSettingsVisible,
                        PaneDisplayMode = NavigationViewPaneDisplayMode.Left,
                        Width = 1100.0,
                        VerticalAlignment = VerticalAlignment.Top
                    };
                    for (int i = 0; i < 30; i++)
                    {
                        navView.MenuItems.Add(new NavigationViewItem { Content = "Item " + i, Icon = new SymbolIcon(Symbol.Setting) });
                    }
                    host = new Grid { Height = 400.0, Children = { navView } };
                    Content = host;
                    Content.UpdateLayout();
                    if (removeFooterContentMargin)
                    {
                        ((FrameworkElement)VisualTreeUtils.FindVisualChildByName(navView, "FooterContentBorder")).Margin = new Thickness(0);
                        Content.UpdateLayout();
                    }
                });
                IdleSynchronizer.Wait();

                double menuHeightBefore = 0;
                RunOnUIThread.Execute(() =>
                {
                    var menuItemsScrollViewer = (ScrollViewer)VisualTreeUtils.FindVisualChildByName(navView, "MenuItemsScrollViewer");
                    Verify.AreEqual(400.0, navView.ActualHeight, $"{setup}: NavigationView should fill the host");
                    Verify.IsGreaterThan(menuItemsScrollViewer.ScrollableHeight, 0.0, $"{setup}: menu items should scroll");
                    menuHeightBefore = menuItemsScrollViewer.ActualHeight;

                    host.Height = 700.0;
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var menuItemsScrollViewer = (ScrollViewer)VisualTreeUtils.FindVisualChildByName(navView, "MenuItemsScrollViewer");
                    Verify.AreEqual(700.0, navView.ActualHeight, $"{setup}: NavigationView should grow with the host");
                    Verify.IsGreaterThanOrEqual(menuItemsScrollViewer.ActualHeight, menuHeightBefore + 299.0, $"{setup}: menu items should get the extra height");
                    Verify.IsGreaterThan(menuItemsScrollViewer.ScrollableHeight, 0.0, $"{setup}: menu items should still scroll");
                    if (isSettingsVisible)
                    {
                        var settingsItem = (FrameworkElement)navView.SettingsItem;
                        Verify.IsLessThanOrEqual(GetTopRelativeTo(settingsItem, navView) + settingsItem.ActualHeight, navView.ActualHeight, $"{setup}: settings item should be inside NavigationView");
                    }
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the split between menu items and a populated footer (Settings and FooterMenuItems) when the host switches from a finite height to unconstrained height, an item is expanded and collapsed, and the host switches back to a finite height (#8291).")]
        public void VerifyPaneLayoutWithFooterItemsWhenHostHeightBecomesUnconstrained()
        {
            NavigationView navView = null;
            RowDefinition hostRow = null;
            NavigationViewItem parent = null;
            NavigationViewItem firstChild = null;
            NavigationViewItem create = null;
            NavigationViewItem footerItem = null;
            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView
                {
                    IsSettingsVisible = true,
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Left,
                    Width = 1100.0
                };
                parent = new NavigationViewItem { Content = "Pancakes", Icon = new SymbolIcon(Symbol.Setting) };
                firstChild = new NavigationViewItem { Content = "With Syrup", Icon = new SymbolIcon(Symbol.Setting) };
                parent.MenuItems.Add(firstChild);
                parent.MenuItems.Add(new NavigationViewItem { Content = "Without Syrup", Icon = new SymbolIcon(Symbol.Setting) });
                create = new NavigationViewItem { Content = "Create", Icon = new SymbolIcon(Symbol.Stop) };
                navView.MenuItems.Add(parent);
                navView.MenuItems.Add(create);
                for (int i = 0; i < 6; i++)
                {
                    navView.MenuItems.Add(new NavigationViewItem { Content = "Item " + i, Icon = new SymbolIcon(Symbol.Setting) });
                }
                footerItem = new NavigationViewItem { Content = "Account", Icon = new SymbolIcon(Symbol.Contact) };
                navView.FooterMenuItems.Add(footerItem);
                navView.FooterMenuItems.Add(new NavigationViewItem { Content = "Help", Icon = new SymbolIcon(Symbol.Help) });

                // A pixel row measures NavigationView with a finite height, an Auto row with unlimited height.
                hostRow = new RowDefinition { Height = new GridLength(400.0) };
                var host = new Grid { VerticalAlignment = VerticalAlignment.Top };
                host.RowDefinitions.Add(hostRow);
                host.Children.Add(navView);
                Content = host;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            ScrollViewer menuItemsScrollViewer = null;
            ScrollViewer footerItemsScrollViewer = null;
            UIElement separator = null;
            RunOnUIThread.Execute(() =>
            {
                menuItemsScrollViewer = (ScrollViewer)VisualTreeUtils.FindVisualChildByName(navView, "MenuItemsScrollViewer");
                footerItemsScrollViewer = (ScrollViewer)VisualTreeUtils.FindVisualChildByName(navView, "FooterItemsScrollViewer");
                separator = (UIElement)VisualTreeUtils.FindVisualChildByName(navView, "VisualItemsSeparator");
            });

            void VerifyFiniteLayout(string step)
            {
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(400.0, navView.ActualHeight, $"{step}: NavigationView should fill the finite row");
                    Verify.IsLessThan(menuItemsScrollViewer.MaxHeight, double.PositiveInfinity, $"{step}: menu items should be limited");
                    Verify.IsLessThan(footerItemsScrollViewer.MaxHeight, double.PositiveInfinity, $"{step}: footer items should be limited");
                    Verify.IsGreaterThan(menuItemsScrollViewer.ScrollableHeight, 0.0, $"{step}: menu items should scroll");
                    Verify.AreEqual(Visibility.Visible, separator.Visibility, $"{step}: separator should show the menu overflows");
                    VerifyFooterGroupIsVisible(step);
                });
            }

            void VerifyUnconstrainedLayout(string step)
            {
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(double.PositiveInfinity, menuItemsScrollViewer.MaxHeight, $"{step}: menu items should not be limited");
                    Verify.AreEqual(double.PositiveInfinity, footerItemsScrollViewer.MaxHeight, $"{step}: footer items should not be limited");
                    Verify.AreEqual(0.0, menuItemsScrollViewer.ScrollableHeight, $"{step}: all menu items should fit");
                    Verify.AreEqual(Visibility.Collapsed, separator.Visibility, $"{step}: nothing overflows, so no separator");
                    VerifyFooterGroupIsVisible(step);
                });
            }

            void VerifyFooterGroupIsVisible(string step)
            {
                var settingsItem = (FrameworkElement)navView.SettingsItem;
                Verify.IsGreaterThan(footerItem.ActualHeight, 0.0, $"{step}: footer item should be laid out");
                Verify.IsGreaterThan(settingsItem.ActualHeight, 0.0, $"{step}: settings item should be laid out");
                Verify.AreEqual(0.0, footerItemsScrollViewer.ScrollableHeight, $"{step}: footer items should all fit");
                Verify.IsGreaterThanOrEqual(GetTopRelativeTo(footerItem, navView), GetTopRelativeTo(menuItemsScrollViewer, navView) + menuItemsScrollViewer.ActualHeight, $"{step}: footer items should be below the menu items");
                Verify.IsLessThanOrEqual(GetTopRelativeTo(settingsItem, navView) + settingsItem.ActualHeight, navView.ActualHeight, $"{step}: settings item should be inside NavigationView");
            }

            VerifyFiniteLayout("Finite host");

            RunOnUIThread.Execute(() => hostRow.Height = GridLength.Auto);
            IdleSynchronizer.Wait();
            VerifyUnconstrainedLayout("Unconstrained host");

            double collapsedNavViewHeight = 0;
            double collapsedCreateTop = 0;
            RunOnUIThread.Execute(() =>
            {
                collapsedNavViewHeight = navView.ActualHeight;
                // Layout slot, not TransformToVisual: the item's implicit offset animation would show an in-between position.
                collapsedCreateTop = Microsoft.UI.Xaml.Controls.Primitives.LayoutInformation.GetLayoutSlot(create).Y;
                parent.IsExpanded = true;
            });
            IdleSynchronizer.Wait();
            VerifyUnconstrainedLayout("Expanded in unconstrained host");
            RunOnUIThread.Execute(() =>
            {
                Verify.IsGreaterThan(firstChild.ActualHeight, 0.0, "children should be laid out");
                Verify.IsGreaterThan(navView.ActualHeight, collapsedNavViewHeight, "NavigationView should grow for the children");
                parent.IsExpanded = false;
            });
            IdleSynchronizer.Wait();
            VerifyUnconstrainedLayout("Collapsed in unconstrained host");
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(collapsedNavViewHeight, navView.ActualHeight, "NavigationView should give the children's space back");
                Verify.AreEqual(collapsedCreateTop, Microsoft.UI.Xaml.Controls.Primitives.LayoutInformation.GetLayoutSlot(create).Y, "next item should move back up");

                parent.IsExpanded = true;
                hostRow.Height = new GridLength(400.0);
            });
            IdleSynchronizer.Wait();
            VerifyFiniteLayout("Expanded in finite host again");
        }

        // Repro from #8291: settings item hidden (with it the bug looks different) and no Height on NavigationView,
        // so a StackPanel host measures it with infinite height. Left maps to the same Expanded/CompactInline layout
        // as the issue's Auto mode in a wide window.
        private NavigationView SetupHierarchicalNavigationViewFor8291(bool useStackPanelHost, out NavigationViewItem parent, out NavigationViewItem firstChild, out NavigationViewItem create, VerticalAlignment? alignmentInFiniteHost = null)
        {
            NavigationView navView = null;
            NavigationViewItem parentLocal = null;
            NavigationViewItem firstChildLocal = null;
            NavigationViewItem createLocal = null;
            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView
                {
                    IsSettingsVisible = false,
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Left,
                    Width = 1100.0
                };
                parentLocal = new NavigationViewItem { Content = "Pancakes", Icon = new SymbolIcon(Symbol.Setting) };
                firstChildLocal = new NavigationViewItem { Content = "With Syrup", Icon = new SymbolIcon(Symbol.Setting) };
                parentLocal.MenuItems.Add(firstChildLocal);
                parentLocal.MenuItems.Add(new NavigationViewItem { Content = "Without Syrup", Icon = new SymbolIcon(Symbol.Setting) });
                createLocal = new NavigationViewItem { Content = "Create", Icon = new SymbolIcon(Symbol.Stop) };
                navView.MenuItems.Add(parentLocal);
                navView.MenuItems.Add(createLocal);

                if (alignmentInFiniteHost.HasValue)
                {
                    // Finite host, but NavigationView is arranged at its content height.
                    navView.VerticalAlignment = alignmentInFiniteHost.Value;
                    Content = new Grid { Height = 500.0, Children = { navView } };
                }
                else if (useStackPanelHost)
                {
                    var host = new StackPanel();
                    host.Children.Add(navView);
                    Content = host;
                }
                else
                {
                    navView.Height = 600.0;
                    Content = navView;
                }
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            parent = parentLocal;
            firstChild = firstChildLocal;
            create = createLocal;
            return navView;
        }

        private static void InvokePaneToggleButton(NavigationView navView)
        {
            var toggleButton = (Button)VisualTreeUtils.FindVisualChildByName(navView, "TogglePaneButton");
            var invokeProvider = (IInvokeProvider)FrameworkElementAutomationPeer.CreatePeerForElement(toggleButton).GetPattern(PatternInterface.Invoke);
            invokeProvider.Invoke();
        }

        private static double GetTopRelativeTo(FrameworkElement element, UIElement relativeTo)
        {
            return element.TransformToVisual(relativeTo).TransformPoint(new global::Windows.Foundation.Point(0, 0)).Y;
        }

        // Steps 1-6 of #8291: expand, close the pane with the toggle button, reopen it.
        private void ExpandAndTogglePaneFor8291(NavigationView navView, NavigationViewItem parent, string host)
        {
            RunOnUIThread.Execute(() =>
            {
                navView.SelectedItem = parent;
                parent.IsExpanded = true;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(navView.IsPaneOpen, $"{host}: pane should start open");
                InvokePaneToggleButton(navView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(navView.IsPaneOpen, $"{host}: toggle button should close the pane");
                Verify.IsFalse(parent.IsExpanded, $"{host}: closing the pane collapses top-level items");
                InvokePaneToggleButton(navView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(navView.IsPaneOpen, $"{host}: toggle button should reopen the pane");
            });
        }

        private void VerifyExpandedItemIsRestoredAfterPaneToggle(bool useStackPanelHost)
        {
            string host = useStackPanelHost ? "StackPanel host" : "Fixed-height host";
            Log.Comment(host);
            var navView = SetupHierarchicalNavigationViewFor8291(useStackPanelHost, out var parent, out var firstChild, out var create);

            ExpandAndTogglePaneFor8291(navView, parent, host);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(parent.IsExpanded, $"{host}: reopening the pane should restore the expanded state");
                Verify.IsGreaterThan(firstChild.ActualHeight, 0.0, $"{host}: restored children should be laid out");
                Verify.IsGreaterThan(GetTopRelativeTo(create, navView), GetTopRelativeTo(firstChild, navView), $"{host}: next item should be below the restored children");
            });
        }

        private void VerifyExpandCollapseLayoutAfterPaneToggle(bool useStackPanelHost)
        {
            string host = useStackPanelHost ? "StackPanel host" : "Fixed-height host";
            Log.Comment(host);
            var navView = SetupHierarchicalNavigationViewFor8291(useStackPanelHost, out var parent, out var firstChild, out var create);

            double collapsedCreateTop = 0;
            double parentWidth = 0;
            RunOnUIThread.Execute(() =>
            {
                collapsedCreateTop = GetTopRelativeTo(create, navView);
                parentWidth = ((FrameworkElement)VisualTreeUtils.FindVisualChildByName(parent, "NavigationViewItemPresenter")).ActualWidth;
            });

            ExpandAndTogglePaneFor8291(navView, parent, host);

            // Steps 7-8: expand again, as clicking the chevron does.
            RunOnUIThread.Execute(() =>
            {
                parent.IsExpanded = true;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var chevron = (UIElement)VisualTreeUtils.FindVisualChildByName(parent, "ExpandCollapseChevron");
                Verify.IsNotNull(chevron, $"{host}: chevron should be loaded");
                Verify.AreEqual(Visibility.Visible, chevron.Visibility, $"{host}: chevron should be visible after expanding");
                Verify.AreEqual(parentWidth, ((FrameworkElement)VisualTreeUtils.FindVisualChildByName(parent, "NavigationViewItemPresenter")).ActualWidth,
                    $"{host}: parent item should keep its width after expanding");
                Verify.IsGreaterThan(GetTopRelativeTo(create, navView), GetTopRelativeTo(firstChild, navView), $"{host}: next item should be below the children");

                // Steps 9-10: collapse again.
                parent.IsExpanded = false;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(collapsedCreateTop, GetTopRelativeTo(create, navView), $"{host}: collapsing should give back the children's space");
                var chevron = (UIElement)VisualTreeUtils.FindVisualChildByName(parent, "ExpandCollapseChevron");
                Verify.AreEqual(Visibility.Visible, chevron.Visibility, $"{host}: chevron should be visible after collapsing");
            });
        }

        private static string GetPaneAndTopLevelItemState(NavigationViewItem item)
        {
            var presenter = VisualTreeUtils.FindVisualChildByName(item, "NavigationViewItemPresenter");
            var presenterLayoutRoot = VisualTreeHelper.GetChild(presenter, 0) as FrameworkElement;
            foreach (var visualStateGroup in VisualStateManager.GetVisualStateGroups(presenterLayoutRoot))
            {
                if (visualStateGroup.Name == "PaneAndTopLevelItemStates")
                {
                    return visualStateGroup.CurrentState?.Name;
                }
            }
            return null;
        }

        private static void VerifyContentGridIsNotClipped(NavigationViewItem item, string description)
        {
            var presenter = VisualTreeUtils.FindVisualChildByName(item, "NavigationViewItemPresenter");
            var contentRootGrid = VisualTreeUtils.FindVisualChildByName(presenter, "PresenterContentRootGrid");
            var contentGrid = VisualTreeUtils.FindVisualChildByName(presenter, "ContentGrid");
            var iconColumn = VisualTreeUtils.FindVisualChildByName(presenter, "IconColumn");

            // The layout slot that ContentGrid gets is its parent's width minus its own margins. If the grid is
            // larger than that slot, the right side (and with it part of the icon) gets clipped.
            double availableWidth = contentRootGrid.ActualWidth - contentGrid.Margin.Left - contentGrid.Margin.Right;
            Log.Comment($"{description}: ContentGrid margin={contentGrid.Margin}, available={availableWidth}, IconColumn width={iconColumn.ActualWidth}");
            Verify.IsLessThanOrEqual(iconColumn.ActualWidth, availableWidth, $"{description}: the icon column should fit in the item without being clipped");
        }


        [TestMethod]
        public void VerifyHierarchicalFlyoutItemsReenabledWhileClosed()
        {
            VerifyHierarchicalFlyoutItemsEnabledState(enableItems: true, updateWhileClosed: true);
        }

        [TestMethod]
        public void VerifyHierarchicalFlyoutItemsDisabledWhileClosed()
        {
            VerifyHierarchicalFlyoutItemsEnabledState(enableItems: false, updateWhileClosed: true);
        }

        [TestMethod]
        public void VerifyHierarchicalFlyoutItemsReenabledWhileOpen()
        {
            VerifyHierarchicalFlyoutItemsEnabledState(enableItems: true, updateWhileClosed: false);
        }

        [TestMethod]
        public void VerifyHierarchicalFlyoutItemsDisabledWhileOpen()
        {
            VerifyHierarchicalFlyoutItemsEnabledState(enableItems: false, updateWhileClosed: false);
        }

        [TestMethod]
        public void VerifyHierarchicalFlyoutReloadSynchronizesPresentation()
        {
            foreach (var mode in new[] { NavigationViewPaneDisplayMode.Left, NavigationViewPaneDisplayMode.Top })
            {
                VerifyHierarchicalFlyoutReloadPresentation(mode, reapplyTemplate: false, itemCount: 1, reloadCount: 3);
            }
        }

        [TestMethod]
        public void VerifyHierarchicalFlyoutReloadAfterTemplateReapplication()
        {
            foreach (var mode in new[] { NavigationViewPaneDisplayMode.Left, NavigationViewPaneDisplayMode.Top })
            {
                VerifyHierarchicalFlyoutReloadPresentation(mode, reapplyTemplate: true, itemCount: 1, reloadCount: 3);
            }
        }

        [TestMethod]
        public void VerifyHierarchicalFlyoutReloadWithoutEnabledChanges()
        {
            foreach (var mode in new[] { NavigationViewPaneDisplayMode.Left, NavigationViewPaneDisplayMode.Top })
            {
                VerifyHierarchicalFlyoutReloadPresentation(
                    mode, reapplyTemplate: false, itemCount: 8, reloadCount: 3, changeEnabledState: false);
            }
        }

        private void VerifyHierarchicalFlyoutReloadPresentation(
            NavigationViewPaneDisplayMode mode, bool reapplyTemplate, int itemCount, int reloadCount,
            bool changeEnabledState = true)
        {
            NavigationViewItem parent = null;
            NavigationView navView = null;
            var items = new List<NavigationViewItem>();
            var statesObservedInLoaded = new List<string>();
            using var loadedEvent = new ManualResetEvent(false);
            using var unloadedEvent = new ManualResetEvent(false);
            using var enabledChangedEvent = new ManualResetEvent(false);
            using var navigationLoadedEvent = new ManualResetEvent(false);
            int pointerEvents = 0;
            RoutedEventHandler onLoaded = (sender, args) =>
            {
                statesObservedInLoaded.Add(GetNavigationViewItemDisabledState((NavigationViewItem)sender));
            };
            RoutedEventHandler signalLoaded = (sender, args) => loadedEvent.Set();
            RoutedEventHandler signalUnloaded = (sender, args) => unloadedEvent.Set();
            RoutedEventHandler signalNavigationLoaded = (sender, args) => navigationLoadedEvent.Set();
            DependencyPropertyChangedEventHandler signalEnabledChanged = (sender, args) => enabledChangedEvent.Set();
            RunOnUIThread.Execute(() =>
            {
                parent = new NavigationViewItem { Content = "Destinations" };
                for (int i = 0; i < itemCount; i++)
                {
                    var item = new NavigationViewItem { Content = $"Destination {i}" };
                    item.Loaded += onLoaded;
                    item.AddHandler(UIElement.PointerEnteredEvent,
                        new Microsoft.UI.Xaml.Input.PointerEventHandler((sender, args) => pointerEvents++), true);
                    item.AddHandler(UIElement.PointerMovedEvent,
                        new Microsoft.UI.Xaml.Input.PointerEventHandler((sender, args) => pointerEvents++), true);
                    items.Add(item);
                    parent.MenuItems.Add(item);
                }
                items[itemCount - 1].Loaded += signalLoaded;
                items[itemCount - 1].Unloaded += signalUnloaded;
                items[0].IsEnabledChanged += signalEnabledChanged;
                navView = new NavigationView
                {
                    PaneDisplayMode = mode,
                    IsPaneOpen = false,
                    IsSettingsVisible = false,
                    Width = 800,
                    Height = 600
                };
                navView.MenuItems.Add(parent);
                navView.Loaded += signalNavigationLoaded;
                Content = navView;
                Content.UpdateLayout();
            });
            try
            {
                Verify.IsTrue(navigationLoadedEvent.WaitOne(DefaultWaitTimeInMS), "Waiting for NavigationView initialization.");
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() => parent.IsExpanded = true);
                Verify.IsTrue(loadedEvent.WaitOne(DefaultWaitTimeInMS), "Waiting for all flyout items.");
                IdleSynchronizer.Wait();
                for (int reload = 0; reload < reloadCount; reload++)
                {
                    RunOnUIThread.Execute(() =>
                    {
                        unloadedEvent.Reset();
                        parent.IsExpanded = false;
                    });
                    Verify.IsTrue(unloadedEvent.WaitOne(DefaultWaitTimeInMS), "Waiting for the flyout to unload.");
                    IdleSynchronizer.Wait();
                    bool enabled = !changeEnabledState || reload % 2 != 0;
                    RunOnUIThread.Execute(() =>
                    {
                        foreach (var item in items)
                        {
                            Verify.IsFalse(item.IsLoaded);
                            if (reapplyTemplate)
                            {
                                var previousRoot = VisualTreeHelper.GetChild(item, 0);
                                item.Template = null;
                                item.ClearValue(Control.TemplateProperty);
                                Verify.IsTrue(item.ApplyTemplate());
                                Verify.AreNotEqual(previousRoot, VisualTreeHelper.GetChild(item, 0));
                            }
                            item.IsEnabled = enabled;
                        }
                        statesObservedInLoaded.Clear();
                        loadedEvent.Reset();
                    });
                    RunOnUIThread.Execute(() => parent.IsExpanded = true);
                    Verify.IsTrue(loadedEvent.WaitOne(DefaultWaitTimeInMS), "Waiting for all items to reload.");
                    IdleSynchronizer.Wait();
                    RunOnUIThread.Execute(() =>
                    {
                        // A stationary cursor over the popup can raise synthesized pointer events, so this is informational.
                        // The state observed in Loaded below is what proves the result does not depend on hover.
                        if (pointerEvents != 0)
                        {
                            Log.Warning($"{pointerEvents} pointer event(s) reached the items; the final state may have been refreshed by hover.");
                        }
                        Verify.AreEqual(itemCount, statesObservedInLoaded.Count);
                        foreach (var state in statesObservedInLoaded)
                        {
                            Verify.AreEqual(enabled ? "Enabled" : "Disabled", state,
                                "Application Loaded handlers must observe the reconciled enabled state.");
                        }
                        foreach (var item in items)
                        {
                            Verify.AreEqual(enabled ? "Enabled" : "Disabled", GetNavigationViewItemDisabledState(item));
                        }
                    });
                }
                RunOnUIThread.Execute(() =>
                {
                    enabledChangedEvent.Reset();
                    items[0].IsEnabled = !items[0].IsEnabled;
                });
                Verify.IsTrue(enabledChangedEvent.WaitOne(DefaultWaitTimeInMS), "Waiting for a live enabled-state change.");
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(items[0].IsEnabled ? "Enabled" : "Disabled", GetNavigationViewItemDisabledState(items[0]),
                        "Live enabled-state changes must update the presentation.");
                });
            }
            finally
            {
                // The flyout may already be closed when a verification fails, so cleanup must not wait for Unloaded.
                RunOnUIThread.Execute(() => parent.IsExpanded = false);
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    foreach (var item in items)
                    {
                        item.Loaded -= onLoaded;
                    }
                    items[itemCount - 1].Loaded -= signalLoaded;
                    items[itemCount - 1].Unloaded -= signalUnloaded;
                    items[0].IsEnabledChanged -= signalEnabledChanged;
                    navView.Loaded -= signalNavigationLoaded;
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }

        private string GetNavigationViewItemDisabledState(NavigationViewItem item)
        {
            var presenter = VisualTreeUtils.FindVisualChildByName(item, "NavigationViewItemPresenter");
            if (presenter == null)
            {
                Verify.Fail("The item must have a presenter before its Loaded handlers run.");
                return null;
            }
            var root = (FrameworkElement)VisualTreeHelper.GetChild(presenter, 0);
            foreach (var group in VisualStateManager.GetVisualStateGroups(root))
            {
                if (group.Name == "DisabledStates")
                {
                    return group.CurrentState?.Name;
                }
            }
            Verify.Fail("The item presenter must expose its enabled/disabled states.");
            return null;
        }

        private void VerifyHierarchicalFlyoutItemsEnabledState(bool enableItems, bool updateWhileClosed)
        {
            NavigationViewItem parentItem = null;
            NavigationViewItem selectedItem = null;
            NavigationViewItem unselectedItem = null;
            NavigationViewItem disabledItem = null;
            using var loadedEvent = new ManualResetEvent(false);
            using var unloadedEvent = new ManualResetEvent(false);
            using var enabledChangedEvent = new ManualResetEvent(false);
            int pointerEvents = 0;
            int enabledChanges = 0;
            var statesObservedInLoaded = new Dictionary<NavigationViewItem, string>();

            RunOnUIThread.Execute(() =>
            {
                selectedItem = new NavigationViewItem { Content = "Selected destination" };
                unselectedItem = new NavigationViewItem { Content = "Unselected destination" };
                disabledItem = new NavigationViewItem { Content = "Disabled control", IsEnabled = false };
                parentItem = new NavigationViewItem { Content = "Destinations" };
                parentItem.MenuItems.Add(selectedItem);
                parentItem.MenuItems.Add(unselectedItem);
                parentItem.MenuItems.Add(disabledItem);
                var navView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Left,
                    IsPaneOpen = false,
                    IsSettingsVisible = false,
                    Width = 800,
                    Height = 600
                };
                navView.MenuItems.Add(parentItem);
                navView.SelectedItem = selectedItem;

                foreach (var item in new[] { selectedItem, unselectedItem, disabledItem })
                {
                    item.Loaded += (sender, args) =>
                    {
                        var loadedItem = (NavigationViewItem)sender;
                        statesObservedInLoaded[loadedItem] = GetNavigationViewItemDisabledState(loadedItem);
                    };
                    item.AddHandler(UIElement.PointerEnteredEvent,
                        new Microsoft.UI.Xaml.Input.PointerEventHandler((sender, args) => pointerEvents++), true);
                    item.AddHandler(UIElement.PointerMovedEvent,
                        new Microsoft.UI.Xaml.Input.PointerEventHandler((sender, args) => pointerEvents++), true);
                }
                disabledItem.Loaded += (sender, args) => loadedEvent.Set();
                disabledItem.Unloaded += (sender, args) => unloadedEvent.Set();
                Content = navView;
                Content.UpdateLayout();
                parentItem.IsExpanded = true;
            });

            try
            {
                Verify.IsTrue(loadedEvent.WaitOne(DefaultWaitTimeInMS), "Waiting for the flyout children to load.");
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(selectedItem.IsLoaded);
                    Verify.IsTrue(unselectedItem.IsLoaded);
                    Verify.IsTrue(disabledItem.IsLoaded);
                    foreach (var item in new[] { selectedItem, unselectedItem })
                    {
                        item.IsEnabledChanged += (sender, args) =>
                        {
                            enabledChanges++;
                            if (enabledChanges == 2)
                            {
                                enabledChangedEvent.Set();
                            }
                        };
                    }
                    selectedItem.IsEnabled = !enableItems;
                    unselectedItem.IsEnabled = !enableItems;
                });
                if (enableItems)
                {
                    Verify.IsTrue(enabledChangedEvent.WaitOne(DefaultWaitTimeInMS), "Waiting for both initial disabled-state notifications.");
                }
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    VerifyHierarchicalFlyoutItemsPresentation(selectedItem, unselectedItem, disabledItem, !enableItems);
                    if (updateWhileClosed)
                    {
                        parentItem.IsExpanded = false;
                    }
                });

                if (updateWhileClosed)
                {
                    Verify.IsTrue(unloadedEvent.WaitOne(DefaultWaitTimeInMS), "Waiting for the flyout children to unload.");
                    IdleSynchronizer.Wait();
                }

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(!updateWhileClosed, selectedItem.IsLoaded);
                    Verify.AreEqual(!updateWhileClosed, unselectedItem.IsLoaded);
                    enabledChanges = 0;
                    enabledChangedEvent.Reset();
                    selectedItem.IsEnabled = enableItems;
                    unselectedItem.IsEnabled = enableItems;
                    if (updateWhileClosed)
                    {
                        statesObservedInLoaded.Clear();
                        loadedEvent.Reset();
                        parentItem.IsExpanded = true;
                    }
                });

                if (updateWhileClosed)
                {
                    Verify.IsTrue(loadedEvent.WaitOne(DefaultWaitTimeInMS), "Waiting for the flyout children to reload.");
                }
                else
                {
                    Verify.IsTrue(enabledChangedEvent.WaitOne(DefaultWaitTimeInMS), "Waiting for both live enabled-state notifications.");
                }
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Log.Comment($"IsEnabledChanged notifications for the final update: {enabledChanges}");
                    // A stationary cursor over the popup can raise synthesized pointer events, so this is informational.
                    if (pointerEvents != 0)
                    {
                        Log.Warning($"{pointerEvents} pointer event(s) reached the items; the final state may have been refreshed by hover.");
                    }
                    Verify.IsTrue(selectedItem.IsSelected);
                    Verify.IsFalse(unselectedItem.IsSelected);
                    if (updateWhileClosed)
                    {
                        // Loaded runs before any pointer input can reach the reopened items.
                        foreach (var item in new[] { selectedItem, unselectedItem, disabledItem })
                        {
                            bool expectedEnabled = item != disabledItem && enableItems;
                            Verify.IsTrue(statesObservedInLoaded.TryGetValue(item, out var observedState),
                                "Each reopened item must raise Loaded.");
                            Verify.AreEqual(expectedEnabled ? "Enabled" : "Disabled", observedState,
                                "Application Loaded handlers must observe the reconciled enabled state.");
                        }
                    }
                    VerifyHierarchicalFlyoutItemsPresentation(selectedItem, unselectedItem, disabledItem, enableItems);
                });
            }
            finally
            {
                // The flyout may already be closed when a verification fails, so cleanup must not wait for Unloaded.
                RunOnUIThread.Execute(() => parentItem.IsExpanded = false);
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() => Content = null);
                IdleSynchronizer.Wait();
            }
        }

        private void VerifyHierarchicalFlyoutItemsPresentation(
            NavigationViewItem selectedItem,
            NavigationViewItem unselectedItem,
            NavigationViewItem disabledItem,
            bool enabled)
        {
            var disabledPresenter = VisualTreeUtils.FindVisualChildByName(disabledItem, "NavigationViewItemPresenter");
            Verify.IsNotNull(disabledPresenter);
            var disabledRoot = VisualTreeHelper.GetChild(disabledPresenter, 0) as FrameworkElement;
            Verify.IsNotNull(disabledRoot);
            Verify.IsTrue(disabledRoot.Opacity > 0 && disabledRoot.Opacity < 1);
            bool presentationMatches = true;
            foreach (var item in new[] { selectedItem, unselectedItem, disabledItem })
            {
                bool expectedEnabled = item != disabledItem && enabled;
                Verify.IsTrue(item.IsLoaded);
                Verify.AreEqual(expectedEnabled, item.IsEnabled);
                var presenter = VisualTreeUtils.FindVisualChildByName(item, "NavigationViewItemPresenter");
                Verify.IsNotNull(presenter);
                var root = VisualTreeHelper.GetChild(presenter, 0) as FrameworkElement;
                Verify.IsNotNull(root);
                string state = null;
                foreach (var group in VisualStateManager.GetVisualStateGroups(root))
                {
                    if (group.Name == "DisabledStates")
                    {
                        state = group.CurrentState?.Name;
                    }
                }
                string expectedState = expectedEnabled ? "Enabled" : "Disabled";
                double expectedOpacity = expectedEnabled ? 1 : disabledRoot.Opacity;
                Log.Comment($"{item.Content}: IsEnabled={item.IsEnabled}, State={state}, ExpectedState={expectedState}, Opacity={root.Opacity}, ExpectedOpacity={expectedOpacity}");
                presentationMatches &= state == expectedState && Math.Abs(root.Opacity - expectedOpacity) < 0.001;
            }
            Verify.IsTrue(presentationMatches, "Every flyout child's enabled visual state and opacity must match IsEnabled.");
        }

        [TestMethod]
        public void VerifyNavigationItemUIAType()
        {
            RunOnUIThread.Execute(() =>
            {
                var navView = new NavigationView();
                Content = navView;

                var menuItem1 = new NavigationViewItem();
                var menuItem2 = new NavigationViewItem();
                menuItem1.Content = "Item 1";
                menuItem2.Content = "Item 2";

                navView.MenuItems.Add(menuItem1);
                navView.MenuItems.Add(menuItem2);
                navView.Width = 1008; // forces the control into Expanded mode so that the menu renders
                Content.UpdateLayout();

                Verify.AreEqual(
                    AutomationControlType.ListItem,
                    NavigationViewItemAutomationPeer.CreatePeerForElement(menuItem1).GetAutomationControlType());
                Verify.IsNull(NavigationViewItemAutomationPeer.CreatePeerForElement(menuItem1).GetPattern(PatternInterface.Invoke));

                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.Top;
                Content.UpdateLayout();
                Verify.AreEqual(
                    AutomationControlType.TabItem,
                    NavigationViewItemAutomationPeer.CreatePeerForElement(menuItem1).GetAutomationControlType());
                // Tabs should only provide SelectionItem pattern but not Invoke pattern
                Verify.IsNull(NavigationViewItemAutomationPeer.CreatePeerForElement(menuItem1).GetPattern(PatternInterface.Invoke));
            });
        }

        [TestMethod]
        public void VerifyProgrammaticSelectionOfNonSelectingItem()
        {
            VerifyProgrammaticSelectionOfNonSelectingItem(selectBeforeLoad: false);
        }

        [TestMethod]
        public void VerifyProgrammaticSelectionOfNonSelectingItemBeforeLoad()
        {
            VerifyProgrammaticSelectionOfNonSelectingItem(selectBeforeLoad: true);
        }

        private void VerifyProgrammaticSelectionOfNonSelectingItem(bool selectBeforeLoad)
        {
            foreach (var paneDisplayMode in new[] { NavigationViewPaneDisplayMode.Left, NavigationViewPaneDisplayMode.Top })
            {
                foreach (var hasPreviousSelection in new[] { false, true })
                {
                    foreach (var useFooter in new[] { false, true })
                    {
                        NavigationView navView = null;
                        NavigationViewItem previousItem = null;
                        NavigationViewItem targetItem = null;
                        int invokedCount = 0;
                        RunOnUIThread.Execute(() =>
                        {
                            Log.Comment($"PaneDisplayMode={paneDisplayMode}, SelectBeforeLoad={selectBeforeLoad}, HasPreviousSelection={hasPreviousSelection}, UseFooter={useFooter}");
                            previousItem = new NavigationViewItem { Content = "Previous" };
                            targetItem = new NavigationViewItem { Content = "Target", SelectsOnInvoked = false };
                            navView = new NavigationView { PaneDisplayMode = paneDisplayMode, Width = 1008 };
                            navView.MenuItems.Add(previousItem);
                            (useFooter ? navView.FooterMenuItems : navView.MenuItems).Add(targetItem);
                            if (!selectBeforeLoad)
                            {
                                Content = navView;
                                Content.UpdateLayout();
                            }

                            navView.SelectedItem = hasPreviousSelection ? previousItem : null;
                            navView.ItemInvoked += (sender, args) => invokedCount++;
                            navView.SelectedItem = targetItem;

                            Verify.AreEqual(targetItem, navView.SelectedItem);
                            Verify.IsTrue(targetItem.IsSelected);
                            Verify.IsFalse(previousItem.IsSelected);
                            Verify.AreEqual(0, invokedCount, "Programmatic selection must not invoke the item.");

                            if (selectBeforeLoad)
                            {
                                Content = navView;
                            }
                            Content.UpdateLayout();
                        });
                        IdleSynchronizer.Wait();

                        RunOnUIThread.Execute(() =>
                        {
                            Verify.AreEqual(targetItem, navView.SelectedItem, "Selection must survive container realization.");
                            Verify.IsTrue(targetItem.IsSelected);
                            var peer = FrameworkElementAutomationPeer.CreatePeerForElement(targetItem);
                            var provider = peer.GetPattern(PatternInterface.SelectionItem) as ISelectionItemProvider;
                            Verify.IsNotNull(provider);
                            Verify.IsTrue(provider.IsSelected);
                            Verify.AreEqual(0, invokedCount);

                            navView.SelectedItem = null;
                            Verify.IsFalse(targetItem.IsSelected);
                            targetItem.IsSelected = true;
                            Verify.AreEqual(targetItem, navView.SelectedItem, "Explicit IsSelected must also be honored.");
                            navView.SelectedItem = previousItem;
                            Verify.IsFalse(targetItem.IsSelected);
                            Verify.IsTrue(previousItem.IsSelected);
                            Verify.AreEqual(0, invokedCount);
                        });
                    }
                }
            }
        }

        [TestMethod]
        public void VerifyProgrammaticSelectionOfNonSelectingOverflowItem()
        {
            NavigationView navView = null;
            NavigationViewItem targetItem = null;
            int invokedCount = 0;
            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView { PaneDisplayMode = NavigationViewPaneDisplayMode.Top, Width = 350 };
                for (int index = 0; index < 8; index++)
                {
                    navView.MenuItems.Add(new NavigationViewItem { Content = $"Menu item {index}" });
                }
                targetItem = new NavigationViewItem { Content = "Target", SelectsOnInvoked = false };
                navView.MenuItems.Add(targetItem);
                navView.ItemInvoked += (sender, args) => invokedCount++;
                Content = navView;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var primaryItems = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost");
                Verify.AreEqual(-1, primaryItems.GetElementIndex(targetItem), "The target must start outside the primary items.");
                var overflowButton = (Button)VisualTreeUtils.FindVisualChildByName(navView, "TopNavOverflowButton");
                overflowButton.Flyout.ShowAt(overflowButton);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                targetItem.IsSelected = true;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(targetItem, navView.SelectedItem);
                Verify.IsTrue(targetItem.IsSelected);
                Verify.AreEqual(0, invokedCount);
                var primaryItems = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost");
                Verify.IsGreaterThanOrEqual(primaryItems.GetElementIndex(targetItem), 0, "The selected item must move into the primary items.");
            });
            Verify.IsTrue(ItemHasSelectionIndicator(navView, "Target"));
        }

        [TestMethod]
        public void VerifyOverflowSelectionWhenFlyoutClosingRemovesItem()
        {
            foreach (var selectsOnInvoked in new[] { false, true })
            {
                NavigationView navView = null;
                NavigationViewItem firstItem = null;
                NavigationViewItem targetItem = null;
                ObservableCollection<NavigationViewItem> items = null;
                int invokedCount = 0;
                int closingCount = 0;
                RunOnUIThread.Execute(() =>
                {
                    Log.Comment($"SelectsOnInvoked={selectsOnInvoked}");
                    items = new ObservableCollection<NavigationViewItem>();
                    for (int index = 0; index < 8; index++)
                    {
                        items.Add(new NavigationViewItem { Content = $"Menu item {index}" });
                    }
                    firstItem = items[0];
                    targetItem = new NavigationViewItem { Content = "Target", SelectsOnInvoked = selectsOnInvoked };
                    items.Add(targetItem);
                    navView = new NavigationView { PaneDisplayMode = NavigationViewPaneDisplayMode.Top, Width = 350, MenuItemsSource = items };
                    navView.ItemInvoked += (sender, args) => invokedCount++;
                    Content = navView;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var primaryItems = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost");
                    Verify.AreEqual(-1, primaryItems.GetElementIndex(targetItem), "The target must start outside the primary items.");
                    var overflowButton = (Button)VisualTreeUtils.FindVisualChildByName(navView, "TopNavOverflowButton");
                    overflowButton.Flyout.Closing += (sender, args) =>
                    {
                        if (closingCount++ == 0)
                        {
                            items.Remove(targetItem);
                        }
                    };
                    overflowButton.Flyout.ShowAt(overflowButton);
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    // Selecting an overflow item closes the flyout before promoting the item.
                    targetItem.IsSelected = true;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    // Closing can be raised again by the data source change itself; the item is removed only once.
                    Verify.IsTrue(closingCount >= 1);
                    Verify.IsFalse(items.Contains(targetItem));
                    Verify.AreNotEqual(targetItem, navView.SelectedItem, "A removed item must not become the selection.");
                    Verify.AreEqual(0, invokedCount);

                    navView.SelectedItem = firstItem;
                    Content.UpdateLayout();
                    Verify.AreEqual(firstItem, navView.SelectedItem);
                    Verify.IsTrue(firstItem.IsSelected);
                });
                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        public void VerifyOverflowSelectionWhenFlyoutClosingReplacesItem()
        {
            NavigationView navView = null;
            NavigationViewItem targetItem = null;
            NavigationViewItem successorItem = null;
            ObservableCollection<NavigationViewItem> items = null;
            int closingCount = 0;
            RunOnUIThread.Execute(() =>
            {
                items = new ObservableCollection<NavigationViewItem>();
                for (int index = 0; index < 10; index++)
                {
                    items.Add(new NavigationViewItem { Content = $"Menu item {index}" });
                }
                targetItem = items[7];
                successorItem = items[8];
                navView = new NavigationView { PaneDisplayMode = NavigationViewPaneDisplayMode.Top, Width = 350, MenuItemsSource = items };
                Content = navView;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var primaryItems = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost");
                Verify.AreEqual(-1, primaryItems.GetElementIndex(targetItem), "The target must start outside the primary items.");
                var overflowButton = (Button)VisualTreeUtils.FindVisualChildByName(navView, "TopNavOverflowButton");
                overflowButton.Flyout.Closing += (sender, args) =>
                {
                    if (closingCount++ == 0)
                    {
                        // The successor takes over the removed item's index path.
                        int index = items.IndexOf(targetItem);
                        items.Remove(targetItem);
                        navView.SelectedItem = items[index];
                    }
                };
                overflowButton.Flyout.ShowAt(overflowButton);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                targetItem.IsSelected = true;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(closingCount >= 1);
                Verify.IsFalse(items.Contains(targetItem));
                Verify.AreEqual(successorItem, navView.SelectedItem, "The selection made while the flyout closed must win over the removed item.");
                Verify.IsTrue(successorItem.IsSelected);
            });
        }

        [TestMethod]
        public void VerifyDeselectionCallbackSelectionSurvivesSelectionChange()
        {
            // clickNext=false: SelectedItem = null; clickNext=true: invoke another selecting item. No ItemInvoked redirect.
            foreach (var clickNext in new[] { false, true })
            {
                NavigationView navView = null;
                NavigationViewItem firstItem = null;
                NavigationViewItem clickedItem = null;
                NavigationViewItem callbackItem = null;
                var events = new List<string>();
                RunOnUIThread.Execute(() =>
                {
                    Log.Comment($"ClickNext={clickNext}");
                    firstItem = new NavigationViewItem { Content = "First" };
                    clickedItem = new NavigationViewItem { Content = "Clicked" };
                    callbackItem = new NavigationViewItem { Content = "Callback" };
                    navView = new NavigationView { PaneDisplayMode = NavigationViewPaneDisplayMode.Left, Width = 1008 };
                    navView.MenuItems.Add(firstItem);
                    navView.MenuItems.Add(clickedItem);
                    navView.MenuItems.Add(callbackItem);
                    Content = navView;
                    Content.UpdateLayout();
                    navView.SelectedItem = firstItem;
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    bool redirected = false;
                    firstItem.RegisterPropertyChangedCallback(NavigationViewItem.IsSelectedProperty, (sender, property) =>
                    {
                        if (!firstItem.IsSelected && !redirected)
                        {
                            redirected = true;
                            navView.SelectedItem = callbackItem;
                        }
                    });
                    navView.SelectionChanged += (sender, args) => events.Add("SelectionChanged:" + ((args.SelectedItem as NavigationViewItem)?.Content ?? "null"));
                    navView.ItemInvoked += (sender, args) => events.Add("ItemInvoked");
                    if (clickNext)
                    {
                        var provider = FrameworkElementAutomationPeer.CreatePeerForElement(clickedItem) as IInvokeProvider;
                        Verify.IsNotNull(provider);
                        provider.Invoke();
                    }
                    else
                    {
                        navView.SelectedItem = null;
                    }
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(callbackItem, navView.SelectedItem, "The selection made by the deselection callback must not be overwritten.");
                    foreach (var item in new[] { firstItem, clickedItem, callbackItem })
                    {
                        Verify.AreEqual(item == callbackItem, item.IsSelected, $"IsSelected for {item.Content}");
                        var provider = FrameworkElementAutomationPeer.CreatePeerForElement(item).GetPattern(PatternInterface.SelectionItem) as ISelectionItemProvider;
                        Verify.IsNotNull(provider);
                        Verify.AreEqual(item == callbackItem, provider.IsSelected, $"UIA selection for {item.Content}");
                    }
                    Verify.AreEqual(clickNext ? "ItemInvoked,SelectionChanged:Callback" : "SelectionChanged:Callback", string.Join(",", events));
                });
            }
        }

        [TestMethod]
        public void VerifyIsChildSelectedCallbackSelectionSurvivesClearingSelection()
        {
            NavigationView navView = null;
            NavigationViewItem previousItem = null;
            NavigationViewItem parentItem = null;
            NavigationViewItem childItem = null;
            NavigationViewItem callbackItem = null;
            var events = new List<string>();
            RunOnUIThread.Execute(() =>
            {
                // The previous selection is a sibling of the invoked child, so the parent's IsChildSelected
                // stays true until the explicit SelectionModel clear updates it.
                previousItem = new NavigationViewItem { Content = "Previous" };
                childItem = new NavigationViewItem { Content = "Child" };
                parentItem = new NavigationViewItem { Content = "Parent" };
                parentItem.MenuItems.Add(previousItem);
                parentItem.MenuItems.Add(childItem);
                callbackItem = new NavigationViewItem { Content = "Callback" };
                navView = new NavigationView { PaneDisplayMode = NavigationViewPaneDisplayMode.Left, Width = 1008 };
                navView.MenuItems.Add(parentItem);
                navView.MenuItems.Add(callbackItem);
                Content = navView;
                parentItem.IsExpanded = true;
                Content.UpdateLayout();
                navView.SelectedItem = previousItem;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(parentItem.IsChildSelected);
                bool redirected = false;
                parentItem.RegisterPropertyChangedCallback(NavigationViewItem.IsChildSelectedProperty, (sender, property) =>
                {
                    if (!parentItem.IsChildSelected && !redirected)
                    {
                        redirected = true;
                        navView.SelectedItem = callbackItem;
                    }
                });
                navView.SelectionChanged += (sender, args) => events.Add("SelectionChanged:" + ((args.SelectedItem as NavigationViewItem)?.Content ?? "null"));
                navView.ItemInvoked += (sender, args) =>
                {
                    events.Add("ItemInvoked");
                    // Clearing the selection from the handler reaches the explicit SelectionModel clear,
                    // which first updates the parent's IsChildSelected.
                    navView.SelectedItem = null;
                };
                var provider = FrameworkElementAutomationPeer.CreatePeerForElement(childItem) as IInvokeProvider;
                Verify.IsNotNull(provider);
                provider.Invoke();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(callbackItem, navView.SelectedItem, "The selection made by the IsChildSelected callback must not be cleared.");
                foreach (var item in new[] { previousItem, childItem, callbackItem })
                {
                    Verify.AreEqual(item == callbackItem, item.IsSelected, $"IsSelected for {item.Content}");
                }
                Verify.IsFalse(parentItem.IsChildSelected);
                Verify.AreEqual("ItemInvoked,SelectionChanged:Callback", string.Join(",", events));
            });
        }

        [TestMethod]
        public void VerifyIsChildSelectedCallbackSelectionLeavesNoStaleParent()
        {
            // invokeOtherParentChild=true: First under Parent1 is selected, the user invokes Second under Parent2,
            //   and Parent1's IsChildSelected=false callback selects the top-level Callback item.
            // invokeOtherParentChild=false: First and Second are siblings under Parent1, Second is selected programmatically,
            //   and Parent1's IsChildSelected=false callback selects the top-level Callback item.
            foreach (var invokeOtherParentChild in new[] { true, false })
            {
                NavigationView navView = null;
                NavigationViewItem parent1 = null;
                NavigationViewItem parent2 = null;
                NavigationViewItem firstItem = null;
                NavigationViewItem secondItem = null;
                NavigationViewItem callbackItem = null;
                RunOnUIThread.Execute(() =>
                {
                    Log.Comment($"InvokeOtherParentChild={invokeOtherParentChild}");
                    firstItem = new NavigationViewItem { Content = "First" };
                    secondItem = new NavigationViewItem { Content = "Second" };
                    parent1 = new NavigationViewItem { Content = "Parent1" };
                    parent2 = new NavigationViewItem { Content = "Parent2" };
                    callbackItem = new NavigationViewItem { Content = "Callback" };
                    parent1.MenuItems.Add(firstItem);
                    (invokeOtherParentChild ? parent2 : parent1).MenuItems.Add(secondItem);
                    navView = new NavigationView { PaneDisplayMode = NavigationViewPaneDisplayMode.Left, Width = 1008 };
                    navView.MenuItems.Add(parent1);
                    navView.MenuItems.Add(parent2);
                    navView.MenuItems.Add(callbackItem);
                    Content = navView;
                    parent1.IsExpanded = true;
                    parent2.IsExpanded = true;
                    Content.UpdateLayout();
                    navView.SelectedItem = firstItem;
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(parent1.IsChildSelected);
                    bool redirected = false;
                    parent1.RegisterPropertyChangedCallback(NavigationViewItem.IsChildSelectedProperty, (sender, property) =>
                    {
                        if (!parent1.IsChildSelected && !redirected)
                        {
                            redirected = true;
                            navView.SelectedItem = callbackItem;
                        }
                    });
                    if (invokeOtherParentChild)
                    {
                        var provider = FrameworkElementAutomationPeer.CreatePeerForElement(secondItem) as IInvokeProvider;
                        Verify.IsNotNull(provider);
                        provider.Invoke();
                    }
                    else
                    {
                        navView.SelectedItem = secondItem;
                    }
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(callbackItem, navView.SelectedItem, "The selection made by the IsChildSelected callback must win.");
                    foreach (var item in new[] { firstItem, secondItem, callbackItem })
                    {
                        Verify.AreEqual(item == callbackItem, item.IsSelected, $"IsSelected for {item.Content}");
                    }
                    Verify.IsFalse(parent1.IsChildSelected, "Parent1 must not keep a stale IsChildSelected.");
                    Verify.IsFalse(parent2.IsChildSelected, "Parent2 must not keep a stale IsChildSelected.");
                });
            }
        }

        [TestMethod]
        public void VerifyIsChildSelectedCallbackSelectionReconcilesDeeperAncestors()
        {
            // winnerUnderIntermediate=false: the callback selects the top-level Callback item, so the abandoned chain must be cleared.
            // winnerUnderIntermediate=true: the callback selects Third under the same Intermediate, so its flags must stay set.
            foreach (var winnerUnderIntermediate in new[] { false, true })
            {
                NavigationView navView = null;
                NavigationViewItem parent1 = null;
                NavigationViewItem intermediate = null;
                NavigationViewItem parent2 = null;
                NavigationViewItem firstItem = null;
                NavigationViewItem secondItem = null;
                NavigationViewItem thirdItem = null;
                NavigationViewItem callbackItem = null;
                NavigationViewItem winner = null;
                RunOnUIThread.Execute(() =>
                {
                    Log.Comment($"WinnerUnderIntermediate={winnerUnderIntermediate}");
                    // Parent1 > Intermediate > (First, Third), Parent2 > Second, Callback.
                    firstItem = new NavigationViewItem { Content = "First" };
                    thirdItem = new NavigationViewItem { Content = "Third" };
                    intermediate = new NavigationViewItem { Content = "Intermediate" };
                    intermediate.MenuItems.Add(firstItem);
                    intermediate.MenuItems.Add(thirdItem);
                    parent1 = new NavigationViewItem { Content = "Parent1" };
                    parent1.MenuItems.Add(intermediate);
                    secondItem = new NavigationViewItem { Content = "Second" };
                    parent2 = new NavigationViewItem { Content = "Parent2" };
                    parent2.MenuItems.Add(secondItem);
                    callbackItem = new NavigationViewItem { Content = "Callback" };
                    winner = winnerUnderIntermediate ? thirdItem : callbackItem;
                    navView = new NavigationView { PaneDisplayMode = NavigationViewPaneDisplayMode.Left, Width = 1008 };
                    navView.MenuItems.Add(parent1);
                    navView.MenuItems.Add(parent2);
                    navView.MenuItems.Add(callbackItem);
                    Content = navView;
                    parent1.IsExpanded = true;
                    Content.UpdateLayout();
                    intermediate.IsExpanded = true;
                    parent2.IsExpanded = true;
                    Content.UpdateLayout();
                    navView.SelectedItem = firstItem;
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(parent1.IsChildSelected);
                    Verify.IsTrue(intermediate.IsChildSelected);
                    bool redirected = false;
                    parent1.RegisterPropertyChangedCallback(NavigationViewItem.IsChildSelectedProperty, (sender, property) =>
                    {
                        if (!parent1.IsChildSelected && !redirected)
                        {
                            redirected = true;
                            navView.SelectedItem = winner;
                        }
                    });
                    var provider = FrameworkElementAutomationPeer.CreatePeerForElement(secondItem) as IInvokeProvider;
                    Verify.IsNotNull(provider);
                    provider.Invoke();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(winner, navView.SelectedItem);
                    Verify.IsTrue(winner.IsSelected);
                    Verify.AreEqual(winnerUnderIntermediate, parent1.IsChildSelected, "Parent1");
                    Verify.AreEqual(winnerUnderIntermediate, intermediate.IsChildSelected, "Intermediate must reflect whether the current selection is beneath it.");
                    Verify.IsFalse(parent2.IsChildSelected, "Parent2");
                    intermediate.IsExpanded = false;
                });
                IdleSynchronizer.Wait();

                // Collapsing Intermediate moves the indicator there only if the selection is beneath it.
                Verify.AreEqual(winnerUnderIntermediate, ItemHasSelectionIndicator(navView, "Intermediate"), "Indicator on the collapsed Intermediate");
                if (!winnerUnderIntermediate)
                {
                    Verify.IsTrue(ItemHasSelectionIndicator(navView, "Callback"));
                }
            }
        }

        [TestMethod]
        public void VerifySelectionChangedHandlerSelectingChildKeepsParentIsChildSelected()
        {
            foreach (var expanded in new[] { false, true })
            {
                NavigationView navView = null;
                Category parentItem = null;
                Category childItem = null;
                ManualResetEvent loadedEvent = new(false);
                RunOnUIThread.Execute(() =>
                {
                    Log.Comment($"ParentExpanded={expanded}");
                    childItem = new("Child", "Child", "Icon", null, true);
                    parentItem = new("Parent", "Parent", "Icon", new ObservableCollection<Category> { childItem }, true);
                    navView = new NavigationView {
                        PaneDisplayMode = NavigationViewPaneDisplayMode.Left,
                        Width = 1008,
                        MenuItemsSource = new ObservableCollection<Category> { new("Other", "Other", "Icon", null, true), parentItem },
                        MenuItemTemplate = (DataTemplate)XamlReader.Load(@"
<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
  <NavigationViewItem Content='{Binding Content}' Name='{Binding Name}' MenuItemsSource='{Binding Children}' SelectsOnInvoked='{Binding SelectsOnInvoked}'/>
</DataTemplate>")
                    };
                    navView.Loaded += (sender, args) => loadedEvent.Set();
                    Content = navView;
                });
                loadedEvent.WaitOne();
                IdleSynchronizer.Wait();

                NavigationViewItem parentNvi = null;
                RunOnUIThread.Execute(() =>
                {
                    parentNvi = (NavigationViewItem)navView.ContainerFromMenuItem(parentItem);
                    parentNvi.IsExpanded = expanded;
                });
                IdleSynchronizer.Wait();

                var events = new List<object>();
                bool containersMatch = true;
                global::Windows.Foundation.TypedEventHandler<NavigationView, NavigationViewSelectionChangedEventArgs> forwardToChild = (sender, args) =>
                {
                    events.Add(args.SelectedItem);
                    // The reported container must be null or the one that presents the selected item.
                    containersMatch &= args.SelectedItemContainer == null || args.SelectedItemContainer == navView.ContainerFromMenuItem(args.SelectedItem);
                    if (args.SelectedItem == parentItem)
                    {
                        navView.SelectedItem = childItem;
                    }
                };
                RunOnUIThread.Execute(() =>
                {
                    // Common pattern: selecting a parent forwards the selection to its first child.
                    navView.SelectionChanged += forwardToChild;
                    parentNvi.IsSelected = true;
                });
                // A selection without a visible container is reported from a Low-priority callback; let it run while loaded.
                DrainLowPriorityDispatcherQueue();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(childItem, navView.SelectedItem);
                    Verify.IsFalse(parentNvi.IsSelected);
                    Verify.IsTrue(parentNvi.IsChildSelected, "The parent of the selected child must report IsChildSelected.");
                    Verify.AreEqual(2, events.Count, "SelectionChanged for the parent, then for the child.");
                    Verify.AreEqual(parentItem, events[0]);
                    Verify.AreEqual(childItem, events[1]);
                    Verify.IsTrue(containersMatch, "SelectedItemContainer must be null or present the selected item.");
                });
                Verify.IsTrue(ItemHasSelectionIndicator(navView, expanded ? "Child" : "Parent"), "The selection indicator must be shown.");

                // Tear this NavigationView down inside the test, so no work for it is still in flight when the next iteration runs.
                RunOnUIThread.Execute(() =>
                {
                    navView.SelectionChanged -= forwardToChild;
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        public void VerifyLaterSelectionSupersedesPendingSelectionChanged()
        {
            NavigationView navView = null;
            Category topLevelItem = null;
            Category childItem = null;
            ManualResetEvent loadedEvent = new(false);
            var events = new List<object>();
            RunOnUIThread.Execute(() =>
            {
                childItem = new("Child", "Child", "Icon", null, true);
                topLevelItem = new("TopLevel", "TopLevel", "Icon", null, true);
                navView = new NavigationView {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Left,
                    Width = 1008,
                    // The parent stays collapsed, so the data-bound child has no visible container.
                    MenuItemsSource = new ObservableCollection<Category> { topLevelItem, new("Parent", "Parent", "Icon", new ObservableCollection<Category> { childItem }, true) },
                    MenuItemTemplate = (DataTemplate)XamlReader.Load(@"
<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
  <NavigationViewItem Content='{Binding Content}' Name='{Binding Name}' MenuItemsSource='{Binding Children}' SelectsOnInvoked='{Binding SelectsOnInvoked}'/>
</DataTemplate>")
                };
                navView.Loaded += (sender, args) => loadedEvent.Set();
                Content = navView;
            });
            loadedEvent.WaitOne();
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                navView.SelectionChanged += (sender, args) => events.Add(args.SelectedItem);
                // Two assignments in one tick: the first is deferred (no container), the second is raised immediately.
                navView.SelectedItem = childItem;
                navView.SelectedItem = topLevelItem;
            });
            DrainLowPriorityDispatcherQueue();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(topLevelItem, navView.SelectedItem);
                Verify.AreEqual(1, events.Count, "Only the current selection may be reported; the superseded deferred notification must not follow it.");
                Verify.AreEqual(topLevelItem, events[events.Count - 1]);
            });
        }

        // IdleSynchronizer.Wait() can return before Low-priority dispatcher work has run, such as the callback in which
        // NavigationViewItem selects its preselected children, so use this before checking state that such work sets.
        static void DrainLowPriorityDispatcherQueue()
        {
            IdleSynchronizer.Wait();
            using var drained = new ManualResetEvent(false);
            RunOnUIThread.Execute(() =>
            {
                // Low-priority items run in order, so this one runs after any earlier Low-priority work.
                global::Microsoft.UI.Dispatching.DispatcherQueue.GetForCurrentThread().TryEnqueue(global::Microsoft.UI.Dispatching.DispatcherQueuePriority.Low, () => drained.Set());
            });
            Verify.IsTrue(drained.WaitOne(TimeSpan.FromSeconds(5)), "Low-priority dispatcher work should drain.");
            IdleSynchronizer.Wait();
        }

        // Selection invariants: at most one item is IsSelected, and it is NavigationView.SelectedItem.
        static void CheckSingleSelection(NavigationView navView, IEnumerable<NavigationViewItem> items, List<string> failures, string context)
        {
            var selected = new List<string>();
            foreach (var item in items)
            {
                if (item.IsSelected)
                {
                    selected.Add(item.Content.ToString());
                }
            }
            var selectedItem = navView.SelectedItem as NavigationViewItem;
            var expected = selectedItem != null ? selectedItem.Content.ToString() : "";
            if (selected.Count > 1 || string.Join(",", selected) != expected)
            {
                failures.Add($"{context}: IsSelected containers [{string.Join(",", selected)}] but SelectedItem is '{(navView.SelectedItem as NavigationViewItem)?.Content ?? navView.SelectedItem ?? "null"}'");
            }
        }

        static bool IsDescendantOf(NavigationViewItem parent, object item)
        {
            foreach (var child in parent.MenuItems)
            {
                if (child == item || (child is NavigationViewItem childItem && IsDescendantOf(childItem, item)))
                {
                    return true;
                }
            }
            return false;
        }

        [TestMethod]
        public void VerifyIsChildSelectedCallbackIsSelectedRedirectKeepsSingleSelection()
        {
            // Parent > (First, Sibling), Other, Target, fillers. First is selected. When Parent.IsChildSelected becomes false,
            // the app selects Target through Target.IsSelected: a container selection that reaches NavigationView only through
            // the SelectionModel, so a suppressed model notification leaves Target selected next to the outer selection.
            // Target must have a prepared container (NavigationView ignores IsSelected on items it hasn't prepared, e.g. in the
            // closed Top overflow, on main too), so in Top it is in the primary list and the fillers fill the overflow.
            var failures = new List<string>();
            foreach (var paneDisplayMode in new[] { NavigationViewPaneDisplayMode.Left, NavigationViewPaneDisplayMode.Top })
            {
                foreach (var trigger in new[] { "SelectedItemOther", "SelectedItemNull", "DeselectFirst", "SelectOtherContainer", "InvokeOther" })
                {
                    var context = $"{paneDisplayMode}/{trigger}";
                    NavigationView navView = null;
                    NavigationViewItem parentItem = null;
                    NavigationViewItem firstItem = null;
                    NavigationViewItem otherItem = null;
                    NavigationViewItem targetItem = null;
                    var allItems = new List<NavigationViewItem>();
                    bool callbackFired = false;
                    RunOnUIThread.Execute(() =>
                    {
                        Log.Comment(context);
                        firstItem = new NavigationViewItem { Content = "First" };
                        parentItem = new NavigationViewItem { Content = "Parent" };
                        parentItem.MenuItems.Add(firstItem);
                        parentItem.MenuItems.Add(new NavigationViewItem { Content = "Sibling" });
                        otherItem = new NavigationViewItem { Content = "Other" };
                        targetItem = new NavigationViewItem { Content = "Target" };
                        navView = new NavigationView { PaneDisplayMode = paneDisplayMode, Width = paneDisplayMode == NavigationViewPaneDisplayMode.Top ? 600 : 1008, IsSettingsVisible = false };
                        navView.MenuItems.Add(parentItem);
                        navView.MenuItems.Add(otherItem);
                        navView.MenuItems.Add(targetItem);
                        for (int index = 0; index < 6; index++)
                        {
                            var filler = new NavigationViewItem { Content = $"Filler item {index}" };
                            navView.MenuItems.Add(filler);
                            allItems.Add(filler);
                        }
                        allItems.AddRange(new[] { parentItem, firstItem, (NavigationViewItem)parentItem.MenuItems[1], otherItem, targetItem });
                        Content = navView;
                        Content.UpdateLayout();
                    });
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        // Expand first so First has a realized container (in Top it is shown in the parent's flyout).
                        parentItem.IsExpanded = true;
                    });
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        navView.SelectedItem = firstItem;
                    });
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.IsTrue(parentItem.IsChildSelected, $"{context}: precondition Parent.IsChildSelected");
                        if (paneDisplayMode == NavigationViewPaneDisplayMode.Top)
                        {
                            var overflowButton = (Button)VisualTreeUtils.FindVisualChildByName(navView, "TopNavOverflowButton");
                            Verify.AreEqual(Visibility.Visible, overflowButton.Visibility, $"{context}: precondition the fillers overflow");
                            Verify.IsTrue(otherItem.IsLoaded && targetItem.IsLoaded, $"{context}: precondition Other and Target in the primary list");
                        }

                        parentItem.RegisterPropertyChangedCallback(NavigationViewItem.IsChildSelectedProperty, (sender, property) =>
                        {
                            if (!parentItem.IsChildSelected && !callbackFired)
                            {
                                callbackFired = true;
                                targetItem.IsSelected = true;
                            }
                        });

                        switch (trigger)
                        {
                            case "SelectedItemOther": navView.SelectedItem = otherItem; break;
                            case "SelectedItemNull": navView.SelectedItem = null; break;
                            case "DeselectFirst": firstItem.IsSelected = false; break;
                            case "SelectOtherContainer": otherItem.IsSelected = true; break;
                            case "InvokeOther":
                                var provider = FrameworkElementAutomationPeer.CreatePeerForElement(otherItem) as IInvokeProvider;
                                Verify.IsNotNull(provider);
                                provider.Invoke();
                                break;
                        }
                    });
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        Log.Comment($"{context}: callback fired={callbackFired}, SelectedItem={(navView.SelectedItem as NavigationViewItem)?.Content ?? "null"}");
                        if (!callbackFired)
                        {
                            failures.Add($"{context}: Parent's IsChildSelected=false callback never ran");
                        }
                        else if (navView.SelectedItem != targetItem)
                        {
                            failures.Add($"{context}: the callback's selection did not win; SelectedItem is '{(navView.SelectedItem as NavigationViewItem)?.Content ?? "null"}'");
                        }
                        CheckSingleSelection(navView, allItems, failures, context);
                        if (parentItem.IsChildSelected != IsDescendantOf(parentItem, navView.SelectedItem))
                        {
                            failures.Add($"{context}: Parent.IsChildSelected={parentItem.IsChildSelected}");
                        }

                        // The SelectionModel must follow too: selecting First again must leave exactly First selected.
                        navView.SelectedItem = firstItem;
                    });
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        CheckSingleSelection(navView, allItems, failures, context + "/reselect First");
                        Content = null;
                    });
                    IdleSynchronizer.Wait();
                }
            }

            foreach (var failure in failures)
            {
                Log.Warning(failure);
            }
            Verify.AreEqual(0, failures.Count, "Selection invariant violations (see warnings)");
        }

        [TestMethod]
        public void VerifyHierarchicalOverflowSelectionWhenFlyoutClosingAppendsItem()
        {
            NavigationView navView = null;
            NavigationViewItem parentItem = null;
            NavigationViewItem leafItem = null;
            ObservableCollection<NavigationViewItem> items = null;
            int closingCount = 0;
            RunOnUIThread.Execute(() =>
            {
                items = new ObservableCollection<NavigationViewItem>();
                for (int index = 0; index < 8; index++)
                {
                    items.Add(new NavigationViewItem { Content = $"Menu item {index}" });
                }
                leafItem = new NavigationViewItem { Content = "Leaf" };
                parentItem = new NavigationViewItem { Content = "Parent" };
                parentItem.MenuItems.Add(leafItem);
                items.Add(parentItem);
                navView = new NavigationView { PaneDisplayMode = NavigationViewPaneDisplayMode.Top, Width = 350, MenuItemsSource = items };
                Content = navView;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var primaryItems = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost");
                Verify.AreEqual(-1, primaryItems.GetElementIndex(parentItem), "The parent must start outside the primary items.");
                var overflowButton = (Button)VisualTreeUtils.FindVisualChildByName(navView, "TopNavOverflowButton");
                overflowButton.Flyout.Closing += (sender, args) =>
                {
                    if (closingCount++ == 0)
                    {
                        // Moves every item back to the primary list while the leaf's index path stays the same.
                        items.Add(new NavigationViewItem { Content = "Appended" });
                    }
                };
                overflowButton.Flyout.ShowAt(overflowButton);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                parentItem.IsExpanded = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // If this precondition fails the scenario can't be driven through the public API; the test is then only a guard.
                Verify.IsTrue(leafItem.IsLoaded, "The leaf must be realized in the overflow flyout.");
                leafItem.IsSelected = true;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(closingCount >= 1);
                Verify.AreEqual(leafItem, navView.SelectedItem);
                Verify.IsTrue(leafItem.IsSelected);
            });
        }

        [TestMethod]
        public void VerifyOverflowButtonAfterSelectingOnlyOverflowItemProgrammatically()
        {
            foreach (var useMenuItemsSource in new[] { false, true })
            {
                foreach (var selectsOnInvoked in new[] { false, true })
                {
                    NavigationView navView = null;
                    NavigationViewItem selectedItem = null;
                    Button overflowButton = null;
                    ItemsRepeater overflowRepeater = null;
                    int invokedCount = 0;
                    bool overflowButtonVisible = false;
                    RunOnUIThread.Execute(() =>
                    {
                        Log.Comment($"UseMenuItemsSource={useMenuItemsSource}, SelectsOnInvoked={selectsOnInvoked}");
                        navView = new NavigationView
                        {
                            PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                            IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                            IsSettingsVisible = false,
                            Width = 240,
                            Height = 300
                        };
                        var items = new ObservableCollection<NavigationViewItem>
                        {
                            new NavigationViewItem { Content = "AA" },
                            new NavigationViewItem { Content = "BBBBBBB" },
                            new NavigationViewItem { Content = "CCCCCCCCCCCCCCC", SelectsOnInvoked = selectsOnInvoked }
                        };
                        if (useMenuItemsSource)
                        {
                            navView.MenuItemsSource = items;
                        }
                        else
                        {
                            foreach (var item in items)
                            {
                                navView.MenuItems.Add(item);
                            }
                        }
                        selectedItem = items[2];
                        navView.ItemInvoked += (sender, args) => invokedCount++;
                        Content = navView;
                        Content.UpdateLayout();
                    });
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        overflowButton = VisualTreeUtils.FindVisualChildByName(navView, "TopNavOverflowButton") as Button;
                        Verify.IsNotNull(overflowButton);
                        Verify.AreEqual(Visibility.Visible, overflowButton.Visibility);
                        var provider = FrameworkElementAutomationPeer.CreatePeerForElement(overflowButton)
                            .GetPattern(PatternInterface.Invoke) as IInvokeProvider;
                        Verify.IsNotNull(provider);
                        provider.Invoke();
                    });
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        var flyout = overflowButton.Flyout as Flyout;
                        Verify.IsNotNull(flyout);
                        overflowRepeater = VisualTreeUtils.FindVisualChildByName(
                            flyout.Content, "TopNavMenuItemsOverflowHost") as ItemsRepeater;
                        Verify.IsNotNull(overflowRepeater);
                        Verify.AreEqual(1, overflowRepeater.ItemsSourceView.Count, "The target must be the only overflow item.");
                        Verify.AreEqual(selectedItem, overflowRepeater.ItemsSourceView.GetAt(0));
                        selectedItem.IsSelected = true;
                    });
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.AreEqual(selectedItem, navView.SelectedItem);
                        Verify.IsTrue(selectedItem.IsSelected);
                        Verify.AreEqual(0, invokedCount, "Programmatic selection must not invoke the item.");
                        var primaryRepeater = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost");
                        Verify.IsGreaterThanOrEqual(primaryRepeater.GetElementIndex(selectedItem), 0);
                        Verify.AreEqual(2, overflowRepeater.ItemsSourceView.Count, "Both displaced items should remain reachable.");
                        Verify.AreEqual(Visibility.Visible, navView.TemplateSettings.OverflowButtonVisibility);
                        Verify.AreEqual(Visibility.Visible, overflowButton.Visibility);
                        Verify.IsFalse(overflowButton.Flyout.IsOpen);
                        overflowButtonVisible = overflowButton.Visibility == Visibility.Visible;
                        if (overflowButtonVisible)
                        {
                            (FrameworkElementAutomationPeer.CreatePeerForElement(overflowButton)
                                .GetPattern(PatternInterface.Invoke) as IInvokeProvider).Invoke();
                        }
                    });
                    IdleSynchronizer.Wait();

                    if (!overflowButtonVisible)
                    {
                        Log.Comment("Visibility assertions failed; do not invoke an inaccessible overflow button.");
                        continue;
                    }

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.IsTrue(overflowButton.Flyout.IsOpen);
                        selectedItem = overflowRepeater.TryGetElement(0) as NavigationViewItem;
                        Verify.IsNotNull(selectedItem);
                        var provider = FrameworkElementAutomationPeer.CreatePeerForElement(selectedItem) as IInvokeProvider;
                        Verify.IsNotNull(provider);
                        provider.Invoke();
                    });
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.AreEqual(selectedItem, navView.SelectedItem);
                        Verify.IsTrue(selectedItem.IsSelected);
                        Verify.AreEqual(1, invokedCount, "The displaced item must remain invokable exactly once.");
                        Verify.IsTrue(overflowRepeater.ItemsSourceView.Count > 0);
                        Verify.AreEqual(Visibility.Visible, navView.TemplateSettings.OverflowButtonVisibility);
                        Verify.AreEqual(Visibility.Visible, overflowButton.Visibility);
                        navView.Width = 1008;
                        Content.UpdateLayout();
                    });
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.AreEqual(0, overflowRepeater.ItemsSourceView.Count);
                        Verify.AreEqual(Visibility.Collapsed, navView.TemplateSettings.OverflowButtonVisibility);
                        Verify.AreEqual(Visibility.Collapsed, overflowButton.Visibility);
                        Verify.AreEqual(selectedItem, navView.SelectedItem);
                        Verify.AreEqual(1, invokedCount);
                    });
                }
            }
        }

        [TestMethod]
        public void VerifyProgrammaticSelectionOfNonSelectingDataItem()
        {
            foreach (var paneDisplayMode in new[] { NavigationViewPaneDisplayMode.Left, NavigationViewPaneDisplayMode.Top })
            {
                foreach (var selectBeforeLoad in new[] { false, true })
                {
                    NavigationView navView = null;
                    var targetItem = new Category("Target", "TargetItem", null, null, false);
                    int invokedCount = 0;
                    RunOnUIThread.Execute(() =>
                    {
                        navView = new NavigationView
                        {
                            PaneDisplayMode = paneDisplayMode,
                            Width = 1008,
                            MenuItemsSource = new[] { targetItem },
                            MenuItemTemplate = (DataTemplate)XamlReader.Load(@"
<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
    <NavigationViewItem Content='{Binding Content}' SelectsOnInvoked='{Binding SelectsOnInvoked}'/>
</DataTemplate>")
                        };
                        navView.ItemInvoked += (sender, args) => invokedCount++;
                        if (selectBeforeLoad)
                        {
                            navView.SelectedItem = targetItem;
                        }
                        Content = navView;
                        Content.UpdateLayout();
                    });
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        var container = (NavigationViewItem)navView.ContainerFromMenuItem(targetItem);
                        Verify.IsNotNull(container);
                        Verify.IsFalse(container.SelectsOnInvoked);
                        if (!selectBeforeLoad)
                        {
                            navView.SelectedItem = targetItem;
                        }
                        Verify.AreEqual(targetItem, navView.SelectedItem);
                        Verify.IsTrue(container.IsSelected);
                        Verify.AreEqual(0, invokedCount);
                    });
                    IdleSynchronizer.Wait();
                    Verify.IsTrue(ItemHasSelectionIndicator(navView, "Target"));
                }
            }
        }

        [TestMethod]
        public void VerifyNonSelectingItemCanBeSelectedInItemInvokedHandler()
        {
            foreach (var paneDisplayMode in new[] { NavigationViewPaneDisplayMode.Left, NavigationViewPaneDisplayMode.Top })
            {
                RunOnUIThread.Execute(() =>
                {
                    var previousItem = new NavigationViewItem { Content = "Previous" };
                    var targetItem = new NavigationViewItem { Content = "Target", SelectsOnInvoked = false };
                    var navView = new NavigationView { PaneDisplayMode = paneDisplayMode, Width = 1008 };
                    navView.MenuItems.Add(previousItem);
                    navView.MenuItems.Add(targetItem);
                    Content = navView;
                    Content.UpdateLayout();
                    navView.SelectedItem = previousItem;

                    int invokedCount = 0;
                    navView.ItemInvoked += (sender, args) =>
                    {
                        invokedCount++;
                        Verify.AreEqual(targetItem, args.InvokedItemContainer);
                        // Bound reentry so a regression fails instead of overflowing the stack.
                        if (invokedCount == 1)
                        {
                            navView.SelectedItem = targetItem;
                        }
                    };
                    var peer = FrameworkElementAutomationPeer.CreatePeerForElement(targetItem);
                    var provider = peer.GetPattern(PatternInterface.SelectionItem) as ISelectionItemProvider;
                    Verify.IsNotNull(provider);
                    provider.Select();

                    Verify.AreEqual(1, invokedCount);
                    Verify.AreEqual(targetItem, navView.SelectedItem);
                    Verify.IsTrue(targetItem.IsSelected);
                    Verify.IsFalse(previousItem.IsSelected);
                });
            }
        }

        [TestMethod]
        public void VerifyAutomationPeerInvokesNonSelectingItemOnce()
        {
            VerifyAutomationPeerSelectionInvocation(selectsOnInvoked: false);
        }

        [TestMethod]
        public void VerifyAutomationPeerInvokesSelectingItemOnce()
        {
            VerifyAutomationPeerSelectionInvocation(selectsOnInvoked: true);
        }

        private void VerifyAutomationPeerSelectionInvocation(bool selectsOnInvoked)
        {
            foreach (var paneDisplayMode in new[] { NavigationViewPaneDisplayMode.Left, NavigationViewPaneDisplayMode.Top })
            {
                foreach (var hasPreviousSelection in new[] { false, true })
                {
                    foreach (var addToSelection in new[] { false, true })
                    {
                        RunOnUIThread.Execute(() =>
                        {
                            Log.Comment($"PaneDisplayMode={paneDisplayMode}, SelectsOnInvoked={selectsOnInvoked}, HasPreviousSelection={hasPreviousSelection}, AddToSelection={addToSelection}");
                            var previousItem = new NavigationViewItem { Content = "Previous" };
                            var targetItem = new NavigationViewItem { Content = "Target", SelectsOnInvoked = selectsOnInvoked };
                            var navView = new NavigationView { PaneDisplayMode = paneDisplayMode, Width = 1008 };
                            navView.MenuItems.Add(previousItem);
                            navView.MenuItems.Add(targetItem);
                            Content = navView;
                            Content.UpdateLayout();
                            navView.SelectedItem = hasPreviousSelection ? previousItem : null;

                            var invokedItems = new List<NavigationViewItemBase>();
                            navView.ItemInvoked += (sender, args) => invokedItems.Add(args.InvokedItemContainer);
                            var peer = FrameworkElementAutomationPeer.CreatePeerForElement(targetItem);
                            var provider = peer.GetPattern(PatternInterface.SelectionItem) as ISelectionItemProvider;
                            Verify.IsNotNull(provider);

                            for (int invocation = 0; invocation < 3; invocation++)
                            {
                                invokedItems.Clear();
                                // Keyboard accelerators use the SelectionItem pattern when Invoke is unavailable.
                                if (addToSelection)
                                {
                                    provider.AddToSelection();
                                }
                                else
                                {
                                    provider.Select();
                                }

                                Verify.AreEqual(1, invokedItems.Count, "Each automation action should invoke exactly once.");
                                Verify.AreEqual(targetItem, invokedItems[0], "Only the target item should be invoked.");
                                Verify.AreEqual(selectsOnInvoked ? targetItem : (hasPreviousSelection ? previousItem : null), navView.SelectedItem);
                                Verify.AreEqual(selectsOnInvoked, targetItem.IsSelected);
                                Verify.AreEqual(selectsOnInvoked, provider.IsSelected);
                                Verify.AreEqual(!selectsOnInvoked && hasPreviousSelection, previousItem.IsSelected);
                            }
                        });
                    }
                }
            }
        }

        [TestMethod]
        public void VerifyNonSelectingInvocationDoesNotAffectSubsequentSelectionChanges()
        {
            VerifyInvocationDoesNotAffectSubsequentSelectionChanges(selectsOnInvoked: false);
        }

        [TestMethod]
        public void VerifySelectedItemInvocationDoesNotAffectSubsequentSelectionChanges()
        {
            VerifyInvocationDoesNotAffectSubsequentSelectionChanges(selectsOnInvoked: true);
        }

        private void VerifyInvocationDoesNotAffectSubsequentSelectionChanges(bool selectsOnInvoked)
        {
            foreach (var paneDisplayMode in new[] { NavigationViewPaneDisplayMode.Left, NavigationViewPaneDisplayMode.Top })
            {
                foreach (var addToSelection in new[] { false, true })
                {
                    foreach (var removeSelection in new[] { false, true })
                    {
                        RunOnUIThread.Execute(() =>
                        {
                            Log.Comment($"PaneDisplayMode={paneDisplayMode}, SelectsOnInvoked={selectsOnInvoked}, AddToSelection={addToSelection}, RemoveSelection={removeSelection}");
                            var previousItem = new NavigationViewItem { Content = "Previous" };
                            var targetItem = new NavigationViewItem { Content = "Target", SelectsOnInvoked = selectsOnInvoked };
                            var nextItem = new NavigationViewItem { Content = "Next" };
                            var navView = new NavigationView { PaneDisplayMode = paneDisplayMode, Width = 1008 };
                            navView.MenuItems.Add(previousItem);
                            navView.MenuItems.Add(targetItem);
                            navView.MenuItems.Add(nextItem);
                            Content = navView;
                            Content.UpdateLayout();
                            var selectedItem = selectsOnInvoked ? targetItem : previousItem;
                            navView.SelectedItem = selectedItem;

                            var invokedItems = new List<NavigationViewItemBase>();
                            navView.ItemInvoked += (sender, args) => invokedItems.Add(args.InvokedItemContainer);
                            var provider = FrameworkElementAutomationPeer.CreatePeerForElement(targetItem)
                                .GetPattern(PatternInterface.SelectionItem) as ISelectionItemProvider;
                            Verify.IsNotNull(provider);
                            if (addToSelection)
                            {
                                provider.AddToSelection();
                            }
                            else
                            {
                                provider.Select();
                            }

                            Verify.AreEqual(1, invokedItems.Count);
                            Verify.AreEqual(targetItem, invokedItems[0]);
                            Verify.AreEqual(selectedItem, navView.SelectedItem);

                            if (removeSelection)
                            {
                                var selectedProvider = FrameworkElementAutomationPeer.CreatePeerForElement(selectedItem)
                                    .GetPattern(PatternInterface.SelectionItem) as ISelectionItemProvider;
                                Verify.IsNotNull(selectedProvider);
                                selectedProvider.RemoveFromSelection();
                            }
                            else
                            {
                                navView.SelectedItem = nextItem;
                            }

                            Verify.AreEqual(1, invokedItems.Count, "A later selection change must not invoke another item.");
                            Verify.AreEqual(removeSelection ? null : nextItem, navView.SelectedItem);
                            Verify.IsFalse(selectedItem.IsSelected);
                            Verify.AreEqual(!removeSelection, nextItem.IsSelected);
                        });
                    }
                }
            }
        }

        [TestMethod]
        public void VerifyItemInvokedHandlerCanChangeSelectionWithoutInvokingAgain()
        {
            foreach (var paneDisplayMode in new[] { NavigationViewPaneDisplayMode.Left, NavigationViewPaneDisplayMode.Top })
            {
                foreach (var selectsOnInvoked in new[] { false, true })
                {
                    foreach (var clearSelection in new[] { false, true })
                    {
                        NavigationView navView = null;
                        NavigationViewItem previousItem = null;
                        NavigationViewItem targetItem = null;
                        NavigationViewItem nextItem = null;
                        var events = new List<string>();
                        using var selectionChangedEvent = new ManualResetEvent(false);
                        RunOnUIThread.Execute(() =>
                        {
                            Log.Comment($"PaneDisplayMode={paneDisplayMode}, SelectsOnInvoked={selectsOnInvoked}, ClearSelection={clearSelection}");
                            previousItem = new NavigationViewItem { Content = "Previous" };
                            targetItem = new NavigationViewItem { Content = "Target", SelectsOnInvoked = selectsOnInvoked };
                            nextItem = new NavigationViewItem { Content = "Next" };
                            navView = new NavigationView { PaneDisplayMode = paneDisplayMode, Width = 1008 };
                            navView.MenuItems.Add(previousItem);
                            navView.MenuItems.Add(targetItem);
                            navView.MenuItems.Add(nextItem);
                            Content = navView;
                            Content.UpdateLayout();
                            navView.SelectedItem = selectsOnInvoked ? targetItem : previousItem;
                        });

                        IdleSynchronizer.Wait();
                        global::Windows.Foundation.TypedEventHandler<NavigationView, NavigationViewSelectionChangedEventArgs> selectionChangedHandler = (sender, args) =>
                        {
                            events.Add("SelectionChanged");
                            selectionChangedEvent.Set();
                        };
                        try
                        {
                            RunOnUIThread.Execute(() =>
                            {
                                var invokedItems = new List<NavigationViewItemBase>();
                                navView.SelectionChanged += selectionChangedHandler;
                                navView.ItemInvoked += (sender, args) =>
                                {
                                    invokedItems.Add(args.InvokedItemContainer);
                                    events.Add("ItemInvoked");
                                    if (invokedItems.Count == 1)
                                    {
                                        navView.SelectedItem = clearSelection ? null : nextItem;
                                    }
                                };

                                // The peer implements Invoke even though it does not expose the UIA Invoke pattern.
                                // Call it directly to exercise the shared invocation path without reselecting the item.
                                var provider = FrameworkElementAutomationPeer.CreatePeerForElement(targetItem) as IInvokeProvider;
                                Verify.IsNotNull(provider);
                                provider.Invoke();

                                Verify.AreEqual(1, invokedItems.Count, "Selection changes inside ItemInvoked must not invoke another item.");
                                Verify.AreEqual(targetItem, invokedItems[0]);
                                Verify.AreEqual(clearSelection ? null : nextItem, navView.SelectedItem);
                                Verify.IsFalse(previousItem.IsSelected);
                                Verify.IsFalse(targetItem.IsSelected);
                                Verify.AreEqual(!clearSelection, nextItem.IsSelected);
                            });

                            Verify.IsTrue(selectionChangedEvent.WaitOne(TimeSpan.FromSeconds(5)), "SelectionChanged should be raised for the handler's selection change.");
                            IdleSynchronizer.Wait();
                            RunOnUIThread.Execute(() =>
                            {
                                Verify.AreEqual("ItemInvoked,SelectionChanged", string.Join(",", events));
                            });
                        }
                        finally
                        {
                            RunOnUIThread.Execute(() => navView.SelectionChanged -= selectionChangedHandler);
                        }
                    }
                }
            }
        }

        [TestMethod]
        public void VerifyItemInvokedRedirectKeepsSingleSelection()
        {
            foreach (var paneDisplayMode in new[] { NavigationViewPaneDisplayMode.Left, NavigationViewPaneDisplayMode.Top })
            {
                foreach (var destination in new[] { "NonSelecting", "Selecting", "Previous", "None", "Invoked", "Repeated", "InitiallyUnselected", "DeselectionRedirect", "NestedInvocation",
                    "DeselectionSelectsAnother", "DeselectionRoundTrip", "DeselectionClear" })
                {
                    bool redirectsFromDeselection = destination.StartsWith("Deselection");
                    bool reinvoking = false;
                    NavigationView navView = null;
                    NavigationViewItem previousItem = null;
                    NavigationViewItem invokedItem = null;
                    NavigationViewItem redirectItem = null;
                    NavigationViewItem finalItem = null;
                    NavigationViewItem expectedItem = null;
                    var events = new List<string>();
                    using var selectionChanged = new ManualResetEvent(false);
                    Action verifySelection = null;
                    long deselectionToken = 0;

                    RunOnUIThread.Execute(() =>
                    {
                        Log.Comment($"PaneDisplayMode={paneDisplayMode}, Destination={destination}");
                        previousItem = new NavigationViewItem { Content = "Previous" };
                        invokedItem = new NavigationViewItem { Content = "Invoked" };
                        redirectItem = new NavigationViewItem { Content = "Redirect", SelectsOnInvoked = destination == "Selecting" };
                        finalItem = new NavigationViewItem { Content = "Final", SelectsOnInvoked = destination == "NestedInvocation" };
                        expectedItem = destination switch
                        {
                            "Previous" => previousItem,
                            "None" => null,
                            "Invoked" => invokedItem,
                            "Repeated" => invokedItem,
                            _ => redirectItem
                        };
                        navView = new NavigationView { PaneDisplayMode = paneDisplayMode, Width = 1008 };
                        navView.MenuItems.Add(previousItem);
                        navView.MenuItems.Add(invokedItem);
                        navView.MenuItems.Add(redirectItem);
                        navView.MenuItems.Add(finalItem);
                        Content = navView;
                        Content.UpdateLayout();
                        if (destination != "InitiallyUnselected")
                        {
                            navView.SelectedItem = previousItem;
                        }

                        verifySelection = () =>
                        {
                            Verify.AreEqual(expectedItem, navView.SelectedItem);
                            foreach (var item in new[] { previousItem, invokedItem, redirectItem, finalItem })
                            {
                                Verify.AreEqual(item == expectedItem, item.IsSelected, $"IsSelected for {item.Content}");
                                var provider = FrameworkElementAutomationPeer.CreatePeerForElement(item)
                                    .GetPattern(PatternInterface.SelectionItem) as ISelectionItemProvider;
                                Verify.IsNotNull(provider);
                                Verify.AreEqual(item == expectedItem, provider.IsSelected, $"UIA selection for {item.Content}");
                            }
                        };
                    });
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        if (redirectsFromDeselection)
                        {
                            deselectionToken = previousItem.RegisterPropertyChangedCallback(NavigationViewItem.IsSelectedProperty, (sender, property) =>
                            {
                                if (!previousItem.IsSelected)
                                {
                                    switch (destination)
                                    {
                                        case "DeselectionRedirect":
                                            expectedItem = finalItem;
                                            navView.SelectedItem = expectedItem;
                                            break;
                                        case "DeselectionSelectsAnother":
                                            expectedItem = finalItem;
                                            finalItem.IsSelected = true;
                                            break;
                                        case "DeselectionRoundTrip":
                                            expectedItem = finalItem;
                                            navView.SelectedItem = finalItem;
                                            expectedItem = redirectItem;
                                            navView.SelectedItem = redirectItem;
                                            break;
                                        case "DeselectionClear":
                                            expectedItem = null;
                                            navView.SelectedItem = null;
                                            break;
                                    }
                                }
                            });
                        }
                        navView.SelectionChanged += (sender, args) =>
                        {
                            events.Add("SelectionChanged");
                            Verify.AreEqual(expectedItem, args.SelectedItem);
                            verifySelection();
                            selectionChanged.Set();
                        };
                        navView.ItemInvoked += (sender, args) =>
                        {
                            events.Add("ItemInvoked");
                            if (reinvoking)
                            {
                                return;
                            }
                            if (destination == "NestedInvocation" && args.InvokedItemContainer == finalItem)
                            {
                                Verify.AreEqual(2, events.Count, "Each explicitly invoked item must raise exactly one invocation.");
                                Verify.AreEqual(finalItem, navView.SelectedItem);
                                Verify.IsTrue(previousItem.IsSelected);
                                Verify.IsFalse(finalItem.IsSelected);
                                if (events.Count == 2)
                                {
                                    navView.SelectedItem = expectedItem;
                                }
                                return;
                            }
                            Verify.AreEqual(invokedItem, args.InvokedItemContainer);
                            Verify.AreEqual(1, events.Count, "Invocation must precede the selection notification and occur only once.");
                            if (events.Count == 1)
                            {
                                Verify.AreEqual(invokedItem, navView.SelectedItem);
                                Verify.AreEqual(destination != "InitiallyUnselected", previousItem.IsSelected,
                                    "ItemInvoked must observe the previous item's original selection state.");
                                Verify.IsFalse(invokedItem.IsSelected);
                                if (destination == "Repeated")
                                {
                                    expectedItem = redirectItem;
                                    navView.SelectedItem = expectedItem;
                                    expectedItem = invokedItem;
                                }
                                if (destination == "NestedInvocation")
                                {
                                    var nestedProvider = FrameworkElementAutomationPeer.CreatePeerForElement(finalItem) as IInvokeProvider;
                                    Verify.IsNotNull(nestedProvider);
                                    nestedProvider.Invoke();
                                }
                                else
                                {
                                    navView.SelectedItem = expectedItem;
                                }
                            }
                        };
                        var provider = FrameworkElementAutomationPeer.CreatePeerForElement(invokedItem) as IInvokeProvider;
                        Verify.IsNotNull(provider);
                        provider.Invoke();
                        verifySelection();
                    });
                    Verify.IsTrue(selectionChanged.WaitOne(TimeSpan.FromSeconds(5)), "SelectionChanged must be raised, including deferred null selection.");
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        verifySelection();
                        var expectedEvents = destination switch
                        {
                            "Repeated" => "ItemInvoked,SelectionChanged,SelectionChanged",
                            "NestedInvocation" => "ItemInvoked,ItemInvoked,SelectionChanged",
                            "DeselectionRoundTrip" => "ItemInvoked,SelectionChanged,SelectionChanged",
                            _ => "ItemInvoked,SelectionChanged"
                        };
                        Verify.AreEqual(expectedEvents, string.Join(",", events));
                        if (destination == "DeselectionRedirect" || destination == "DeselectionSelectsAnother")
                        {
                            Verify.AreEqual(finalItem, navView.SelectedItem, "A redirect from the previous item's deselection must not be overwritten.");
                        }
                        if (redirectsFromDeselection)
                        {
                            previousItem.UnregisterPropertyChangedCallback(NavigationViewItem.IsSelectedProperty, deselectionToken);
                        }
                    });

                    if (destination == "None" || destination == "DeselectionClear")
                    {
                        RunOnUIThread.Execute(() =>
                        {
                            // Clearing the selection during the redirect must not leave the invoked item in the selection model.
                            reinvoking = true;
                            events.Clear();
                            expectedItem = invokedItem;
                            var provider = FrameworkElementAutomationPeer.CreatePeerForElement(invokedItem) as IInvokeProvider;
                            Verify.IsNotNull(provider);
                            provider.Invoke();
                            verifySelection();
                            Verify.AreEqual("ItemInvoked,SelectionChanged", string.Join(",", events), "Invoking the item again must select it.");
                        });
                        IdleSynchronizer.Wait();
                    }
                }
            }
        }

        [TestMethod]
        public void VerifyAutomationPeerCanRemoveNonSelectingItemFromSelection()
        {
            RunOnUIThread.Execute(() =>
            {
                var targetItem = new NavigationViewItem { Content = "Target" };
                var navView = new NavigationView { PaneDisplayMode = NavigationViewPaneDisplayMode.Left, Width = 1008 };
                navView.MenuItems.Add(targetItem);
                Content = navView;
                Content.UpdateLayout();
                navView.SelectedItem = targetItem;
                targetItem.SelectsOnInvoked = false;
                Verify.IsTrue(targetItem.IsSelected);

                int invocationCount = 0;
                navView.ItemInvoked += (sender, args) => invocationCount++;
                var peer = FrameworkElementAutomationPeer.CreatePeerForElement(targetItem);
                var provider = peer.GetPattern(PatternInterface.SelectionItem) as ISelectionItemProvider;
                Verify.IsNotNull(provider);
                provider.RemoveFromSelection();

                Verify.IsFalse(targetItem.IsSelected);
                Verify.IsFalse(provider.IsSelected);
                Verify.IsNull(navView.SelectedItem);
                Verify.AreEqual(0, invocationCount, "Removing selection should not invoke the item.");
            });
        }

        [TestMethod]
        public void VerifyAutomationPeerExpandCollapsePatternBehavior()
        {
            RunOnUIThread.Execute(() =>
            {

                var menuItem1 = new NavigationViewItem();
                var menuItem2 = new NavigationViewItem();
                var menuItem3 = new NavigationViewItem();
                var menuItem4 = new NavigationViewItem();
                menuItem1.Content = "Item 1";
                menuItem2.Content = "Item 2";
                menuItem3.Content = "Item 3";
                menuItem4.Content = "Item 4";

                menuItem2.MenuItems.Add(menuItem3);
                menuItem4.HasUnrealizedChildren = true;

                var expandPeer = NavigationViewItemAutomationPeer.CreatePeerForElement(menuItem1).GetPattern(PatternInterface.ExpandCollapse);

                Verify.IsNull(expandPeer, "Verify NavigationViewItem with no children has no ExpandCollapse pattern");

                expandPeer = NavigationViewItemAutomationPeer.CreatePeerForElement(menuItem2).GetPattern(PatternInterface.ExpandCollapse);
                Verify.IsNotNull(expandPeer, "Verify NavigationViewItem with children has an ExpandCollapse pattern provided");

                expandPeer = NavigationViewItemAutomationPeer.CreatePeerForElement(menuItem4).GetPattern(PatternInterface.ExpandCollapse);
                Verify.IsNotNull(expandPeer, "Verify NavigationViewItem without children but with UnrealizedChildren set to true has an ExpandCollapse pattern provided");
            });
        }

        [TestMethod]
        public void VerifySettingsItemToolTip()
        {
            RunOnUIThread.Execute(() =>
            {
                var navView = new NavigationView();

                navView.IsSettingsVisible = true;
                navView.IsPaneOpen = true;
                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.Left;
                Content = navView;
                Content.UpdateLayout();
                var settingsItem = (NavigationViewItem)navView.SettingsItem;

                var toolTip = ToolTipService.GetToolTip(settingsItem);
                Verify.IsNull(toolTip, "Verify tooltip is disabled when pane is open");

                navView.IsPaneOpen = false;
                Content.UpdateLayout();

                toolTip = ToolTipService.GetToolTip(settingsItem);
                Verify.IsNotNull(toolTip, "Verify tooltip is enabled when pane is closed");
            });
        }

        [TestMethod]
        public void VerifySettingsItemTag()
        {
            RunOnUIThread.Execute(() =>
            {
                var navView = new NavigationView();

                navView.IsSettingsVisible = true;
                navView.IsPaneOpen = true;
                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.Left;
                Content = navView;
                Content.UpdateLayout();
                var settingsItem = (NavigationViewItem)navView.SettingsItem;
                Verify.AreEqual(settingsItem.Tag, "Settings");
            });
        }

        [TestMethod]
        [TestProperty("TestPass:MaxOSVer", "22621")] // This test is currently failing on 23h2, hence stop at 22h2 which is 22621.
        public void VerifyHeaderContentMarginOnTopNav()
        {
            VerifyHeaderContentMargin(NavigationViewPaneDisplayMode.Top, "VerifyVerifyHeaderContentMarginOnTopNav");
        }

        [TestMethod]
        [TestProperty("TestPass:MaxOSVer", "22621")] // This test is currently failing on 23h2, hence stop at 22h2 which is 22621.
        public void VerifyHeaderContentMarginOnMinimalNav()
        {
            VerifyHeaderContentMargin(NavigationViewPaneDisplayMode.LeftMinimal, "VerifyVerifyHeaderContentMarginOnMinimalNav");
        }

        private void VerifyHeaderContentMargin(NavigationViewPaneDisplayMode paneDisplayMode, string verificationFileNamePrefix)
        {
            UIElement headerContent = null;

            RunOnUIThread.Execute(() =>
            {
                var navView = new NavigationView() { Header = "HEADER", PaneDisplayMode = paneDisplayMode, Width = 400.0 };
                Content = navView;
                Content.UpdateLayout();
                Grid rootGrid = VisualTreeHelper.GetChild(navView, 0) as Grid;
                if (rootGrid != null)
                {
                    headerContent = rootGrid.FindName("HeaderContent") as UIElement;
                }
            });

            VisualTreeTestHelper.VerifyVisualTree(
                root: headerContent,
                verificationFileNamePrefix: verificationFileNamePrefix);
        }

        [TestMethod]
        public void VerifyHeaderIsNotClippedInLeftMinimalWhenBackAndPaneToggleButtonsAreHidden()
        {
            // Regression test for https://github.com/microsoft/microsoft-ui-xaml/issues/9789
            RunOnUIThread.Execute(() =>
            {
                var navView = new NavigationView()
                {
                    Header = "HEADER",
                    PaneDisplayMode = NavigationViewPaneDisplayMode.LeftMinimal,
                    IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                    IsPaneToggleButtonVisible = true,
                    IsPaneOpen = false,
                    Width = 400.0
                };
                Content = navView;
                Content.UpdateLayout();

                var headerContent = VisualTreeUtils.FindVisualChildByName(navView, "HeaderContent") as FrameworkElement;
                Verify.IsNotNull(headerContent);
                Verify.AreEqual(Visibility.Visible, headerContent.Visibility);

                double headerLeftWithToggleButton = headerContent.TransformToVisual(navView).TransformPoint(new global::Windows.Foundation.Point(0, 0)).X;
                Log.Comment($"Header left offset with only the pane toggle button visible: {headerLeftWithToggleButton}");

                navView.IsPaneToggleButtonVisible = false;
                Content.UpdateLayout();

                Verify.AreEqual(Visibility.Visible, headerContent.Visibility);
                double headerLeftWithNoButtons = headerContent.TransformToVisual(navView).TransformPoint(new global::Windows.Foundation.Point(0, 0)).X;
                Log.Comment($"Header left offset with neither back nor pane toggle button visible: {headerLeftWithNoButtons}");

                Verify.IsGreaterThanOrEqual(headerLeftWithNoButtons, 0.0, "Header should not be pushed past the left edge of the NavigationView");
                Verify.AreEqual(headerLeftWithToggleButton, headerLeftWithNoButtons, "Header should keep the same left inset as when only one button is visible");
            });
        }

        [TestMethod]
        public void VerifyHeaderPaddingUpdatesWhenSwitchingBetweenLeftMinimalAndTop()
        {
            RunOnUIThread.Execute(() =>
            {
                foreach (bool isPaneToggleButtonVisible in new[] { true, false })
                {
                    Log.Comment($"Verify mode transitions with IsPaneToggleButtonVisible={isPaneToggleButtonVisible}");

                    var topNavView = new NavigationView()
                    {
                        Header = "HEADER",
                        PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                        IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                        IsPaneToggleButtonVisible = isPaneToggleButtonVisible,
                        IsPaneOpen = false,
                        Width = 400.0,
                        Height = 280.0
                    };
                    Content = topNavView;
                    Content.UpdateLayout();

                    var topHeader = VisualTreeUtils.FindVisualChildByName(topNavView, "HeaderContent") as FrameworkElement;
                    var topPadding = VisualTreeUtils.FindVisualChildByName(topNavView, "ContentLeftPadding") as FrameworkElement;
                    Verify.IsNotNull(topHeader);
                    Verify.IsNotNull(topPadding);
                    Verify.AreEqual(0.0, topPadding.ActualWidth);
                    double topHeaderLeft = topHeader.TransformToVisual(topNavView).TransformPoint(new global::Windows.Foundation.Point(0, 0)).X;
                    double topHeaderWidth = topHeader.ActualWidth;

                    var navView = new NavigationView()
                    {
                        Header = "HEADER",
                        PaneDisplayMode = NavigationViewPaneDisplayMode.LeftMinimal,
                        IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                        IsPaneToggleButtonVisible = isPaneToggleButtonVisible,
                        IsPaneOpen = false,
                        Width = 400.0,
                        Height = 280.0
                    };
                    Content = navView;
                    Content.UpdateLayout();

                    var header = VisualTreeUtils.FindVisualChildByName(navView, "HeaderContent") as FrameworkElement;
                    var padding = VisualTreeUtils.FindVisualChildByName(navView, "ContentLeftPadding") as FrameworkElement;
                    var splitView = VisualTreeUtils.FindVisualChildByName(navView, "RootSplitView") as SplitView;
                    Verify.IsNotNull(header);
                    Verify.IsNotNull(padding);
                    Verify.IsNotNull(splitView);
                    Verify.AreEqual(SplitViewDisplayMode.Overlay, splitView.DisplayMode);
                    double minimalPadding = padding.ActualWidth;
                    double minimalHeaderLeft = header.TransformToVisual(navView).TransformPoint(new global::Windows.Foundation.Point(0, 0)).X;
                    double minimalHeaderWidth = header.ActualWidth;
                    Verify.IsGreaterThan(minimalPadding, 0.0, "LeftMinimal should reserve the header button slot");
                    Verify.IsGreaterThanOrEqual(minimalHeaderLeft, 0.0, "The LeftMinimal header should not be clipped");

                    for (int transition = 0; transition < 2; transition++)
                    {
                        navView.PaneDisplayMode = NavigationViewPaneDisplayMode.Top;
                        Content.UpdateLayout();

                        Verify.AreEqual(SplitViewDisplayMode.Overlay, splitView.DisplayMode);
                        Verify.IsFalse(navView.IsPaneOpen);
                        Verify.AreEqual(0.0, padding.ActualWidth, "Top mode should clear the LeftMinimal header button slot");
                        Verify.AreEqual(topHeaderLeft, header.TransformToVisual(navView).TransformPoint(new global::Windows.Foundation.Point(0, 0)).X,
                            "Switching to Top should match the header position of a fresh Top NavigationView");
                        Verify.AreEqual(topHeaderWidth, header.ActualWidth, "Switching to Top should restore the full header width");

                        navView.PaneDisplayMode = NavigationViewPaneDisplayMode.LeftMinimal;
                        Content.UpdateLayout();

                        Verify.AreEqual(SplitViewDisplayMode.Overlay, splitView.DisplayMode);
                        Verify.IsFalse(navView.IsPaneOpen);
                        Verify.AreEqual(minimalPadding, padding.ActualWidth, "Returning to LeftMinimal should restore the header button slot");
                        Verify.AreEqual(minimalHeaderLeft, header.TransformToVisual(navView).TransformPoint(new global::Windows.Foundation.Point(0, 0)).X);
                        Verify.AreEqual(minimalHeaderWidth, header.ActualWidth);
                    }
                }
            });
        }

        [TestMethod]
        public void VerifyHeaderPaddingUpdatesWhenCompactModeThresholdWidthChangesDisplayMode()
        {
            const double minimalThreshold = 641.0;
            const double compactThreshold = 300.0;

            foreach (bool isPaneToggleButtonVisible in new[] { true, false })
            {
                Log.Comment($"Verify CompactModeThresholdWidth changes with IsPaneToggleButtonVisible={isPaneToggleButtonVisible}");

                Func<double, NavigationView> createNavView = (threshold) => new NavigationView()
                {
                    Header = "HEADER",
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Auto,
                    CompactModeThresholdWidth = threshold,
                    IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                    IsPaneToggleButtonVisible = isPaneToggleButtonVisible,
                    IsPaneOpen = false,
                    Width = 400.0,
                    Height = 280.0
                };

                Func<double, NavigationViewDisplayMode, double> getFreshPadding = (threshold, expectedDisplayMode) =>
                {
                    double paddingWidth = 0.0;
                    RunOnUIThread.Execute(() =>
                    {
                        var freshNavView = createNavView(threshold);
                        Content = freshNavView;
                        Content.UpdateLayout();
                        Verify.AreEqual(expectedDisplayMode, freshNavView.DisplayMode);
                        var freshPadding = VisualTreeUtils.FindVisualChildByName(freshNavView, "ContentLeftPadding") as FrameworkElement;
                        Verify.IsNotNull(freshPadding);
                        paddingWidth = freshPadding.ActualWidth;
                    });
                    IdleSynchronizer.Wait();
                    return paddingWidth;
                };

                double freshMinimalPadding = getFreshPadding(minimalThreshold, NavigationViewDisplayMode.Minimal);
                double freshCompactPadding = getFreshPadding(compactThreshold, NavigationViewDisplayMode.Compact);
                Verify.IsGreaterThan(freshMinimalPadding, 0.0, "Minimal should reserve the header button slot");

                RunOnUIThread.Execute(() =>
                {
                    var navView = createNavView(minimalThreshold);
                    Content = navView;
                    Content.UpdateLayout();
                    var padding = VisualTreeUtils.FindVisualChildByName(navView, "ContentLeftPadding") as FrameworkElement;
                    Verify.IsNotNull(padding);
                    Verify.AreEqual(NavigationViewDisplayMode.Minimal, navView.DisplayMode);
                    Verify.AreEqual(freshMinimalPadding, padding.ActualWidth);

                    for (int transition = 0; transition < 2; transition++)
                    {
                        navView.CompactModeThresholdWidth = compactThreshold;
                        Content.UpdateLayout();
                        Verify.AreEqual(NavigationViewDisplayMode.Compact, navView.DisplayMode);
                        Verify.AreEqual(freshCompactPadding, padding.ActualWidth, "Compact should match a fresh Compact NavigationView");

                        navView.CompactModeThresholdWidth = minimalThreshold;
                        Content.UpdateLayout();
                        Verify.AreEqual(NavigationViewDisplayMode.Minimal, navView.DisplayMode);
                        Verify.AreEqual(freshMinimalPadding, padding.ActualWidth, "Minimal should match a fresh Minimal NavigationView");
                    }
                });
                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        public void VerifyMenuItemAndContainerMappingMenuItemsSource()
        {
            RunOnUIThread.Execute(() =>
            {
                var navView = new NavigationView();
                MUXControlsTestApp.App.TestContentRoot = navView;

                navView.MenuItemsSource = new ObservableCollection<string> { "Item 1", "Item 2" };
                navView.Width = 1008; // forces the control into Expanded mode so that the menu renders

                MUXControlsTestApp.App.TestContentRoot.UpdateLayout();

                var menuItem = "Item 2";
                // Get container for item
                var itemContainer = navView.ContainerFromMenuItem(menuItem) as NavigationViewItem;
                bool correctContainerReturned = itemContainer != null && (itemContainer.Content as string) == menuItem;
                Verify.IsTrue(correctContainerReturned, "Correct container should be returned for passed in menu item.");

                // Get item for container
                var returnedItem = navView.MenuItemFromContainer(itemContainer) as string;
                bool correctItemReturned = returnedItem != null && returnedItem == menuItem;
                Verify.IsTrue(correctItemReturned, "Correct item should be returned for passed in container.");

                MUXControlsTestApp.App.TestContentRoot = null;
            });
        }

        [TestMethod]
        public void VerifyMenuItemAndContainerMappingMenuItems()
        {
            RunOnUIThread.Execute(() =>
            {
                var navView = new NavigationView();
                MUXControlsTestApp.App.TestContentRoot = navView;

                var menuItem1 = new NavigationViewItem();
                var menuItem2 = new NavigationViewItem();
                menuItem1.Content = "Item 1";
                menuItem2.Content = "Item 2";

                navView.MenuItems.Add(menuItem1);
                navView.MenuItems.Add(menuItem2);
                navView.Width = 1008; // forces the control into Expanded mode so that the menu renders

                MUXControlsTestApp.App.TestContentRoot.UpdateLayout();

                // Get container for item
                var itemContainer = navView.ContainerFromMenuItem(menuItem2) as NavigationViewItem;
                bool correctContainerReturned = itemContainer != null && itemContainer == menuItem2;
                Verify.IsTrue(correctContainerReturned, "Correct container should be returned for passed in menu item.");

                // Get item for container
                var returnedItem = navView.MenuItemFromContainer(menuItem2) as NavigationViewItem;
                bool correctItemReturned = returnedItem != null && returnedItem == menuItem2;
                Verify.IsTrue(correctItemReturned, "Correct item should be returned for passed in container.");

                // Try to get an item that is not in the NavigationView
                NavigationViewItem menuItem3 = new NavigationViewItem();
                menuItem3.Content = "Item 3";
                var returnedItemForNonExistentContainer = navView.MenuItemFromContainer(menuItem3);
                Verify.IsTrue(returnedItemForNonExistentContainer == null, "Returned item should be null.");

                MUXControlsTestApp.App.TestContentRoot = null;
            });
        }

        [TestMethod]
        public void VerifySelectedItemIsNullWhenNoItemIsSelected()
        {
            RunOnUIThread.Execute(() =>
            {
                var navView = new NavigationView();
                Content = navView;

                var menuItem1 = new NavigationViewItem();
                menuItem1.Content = "Item 1";

                navView.MenuItems.Add(menuItem1);
                navView.Width = 1008; // forces the control into Expanded mode so that the menu renders
                Content.UpdateLayout();

                Verify.IsFalse(menuItem1.IsSelected);
                Verify.AreEqual(null, navView.SelectedItem);

                menuItem1.IsSelected = true;
                Content.UpdateLayout();

                Verify.IsTrue(menuItem1.IsSelected);
                Verify.AreEqual(menuItem1, navView.SelectedItem);

                menuItem1.IsSelected = false;
                Content.UpdateLayout();

                Verify.IsFalse(menuItem1.IsSelected);
                Verify.AreEqual(null, navView.SelectedItem, "SelectedItem should have been [null] as no item is selected");
            });
        }

        [TestMethod]
        public void VerifyNavigationViewItemInFooterDoesNotCrash()
        {
            RunOnUIThread.Execute(() =>
            {
                var navView = new NavigationView();

                Content = navView;

                var navViewItem = new NavigationViewItem() { Content = "Footer item" };

                navView.PaneFooter = navViewItem;

                navView.Width = 1008; // forces the control into Expanded mode so that the menu renders
                Content.UpdateLayout();

                // If we don't get here, app has crashed. This verify is just making sure code got run
                Verify.IsTrue(true);
            });
        }

        [TestMethod]
        public void VerifyExpandCollapseChevronVisibility()
        {
            NavigationView navView = null;
            NavigationViewItem parentItem = null;
            ObservableCollection<string> children = null;

            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView();
                Content = navView;

                children = new ObservableCollection<string>();
                parentItem = new NavigationViewItem() { Content = "ParentItem", MenuItemsSource = children };

                navView.MenuItems.Add(parentItem);

                navView.Width = 1008; // forces the control into Expanded mode so that the menu renders
                Content.UpdateLayout();

                UIElement chevronUIElement = (UIElement)VisualTreeUtils.FindVisualChildByName(parentItem, "ExpandCollapseChevron");
                Verify.IsTrue(chevronUIElement.Visibility == Visibility.Collapsed, "chevron should have been collapsed as NavViewItem has no children");

                // Add a child to parentItem through the MenuItemsSource API. This should make the chevron visible.
                children.Add("Child 1");
                Content.UpdateLayout();

                Verify.IsTrue(chevronUIElement.Visibility == Visibility.Visible, "chevron should have been visible as NavViewItem now has children");

                // Remove all children of parentItem. This should collapse the chevron
                children.Clear();
                Content.UpdateLayout();

                Verify.IsTrue(chevronUIElement.Visibility == Visibility.Collapsed, "chevron should have been collapsed as NavViewItem no longer has children");

                // Add a child to parentItem and set the MenuItemsSource as null. This should collapse the chevron
                children.Add("Child 2");
                Content.UpdateLayout();

                // we are doing this so that when we set MenuItemsSource as null, we can check if the chevron's visibility really changes
                Verify.IsTrue(chevronUIElement.Visibility == Visibility.Visible, "chevron should have been visible as NavViewItem now has children");

                parentItem.MenuItemsSource = null;
                Content.UpdateLayout();

                Verify.IsTrue(chevronUIElement.Visibility == Visibility.Collapsed, "chevron should have been collapsed as NavViewItem no longer has children");

                // Add a child to parentItem through the MenuItems API. This should make the chevron visible.
                parentItem.MenuItems.Add(new NavigationViewItem() { Content = "Child 3" });
                Content.UpdateLayout();

                Verify.IsTrue(chevronUIElement.Visibility == Visibility.Visible, "chevron should have been visible as NavViewItem now has children");

                // Remove all children of parentItem. This should collapse the chevron
                parentItem.MenuItems.Clear();
                Content.UpdateLayout();

                Verify.IsTrue(chevronUIElement.Visibility == Visibility.Collapsed, "chevron should have been collapsed as NavViewItem no longer has children");
            });
        }

        [TestMethod]
        public void VerifyTopNavigationViewVisualPropertyChangesRefreshOverflowWidths()
        {
            foreach (var property in new[] { "Icon", "InfoBadge", "Content" })
            {
                foreach (var useSource in new[] { false, true })
                {
                    foreach (var openOverflow in new[] { false, true })
                    {
                        NavigationView navView = null;
                        NavigationViewItem first = null;
                        NavigationViewItem changing = null;
                        ItemsRepeater primaryRepeater = null;
                        Button overflowButton = null;
                        Action<bool> setWide = null;
                        double availableWidth = 0;

                        RunOnUIThread.Execute(() =>
                        {
                            first = new NavigationViewItem { Content = "First", Width = 100 };
                            changing = new NavigationViewItem { Content = "Item" };
                            if (property != "Icon") { changing.Icon = new SymbolIcon(Symbol.Home); }
                            var items = new ObservableCollection<NavigationViewItem> { first, changing };
                            navView = new NavigationView
                            {
                                PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                                IsSettingsVisible = false,
                                IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                                Width = 800,
                                Height = 300
                            };
                            if (useSource) { navView.MenuItemsSource = items; }
                            else { foreach (var item in items) { navView.MenuItems.Add(item); } }
                            navView.SelectedItem = first;
                            setWide = wide =>
                            {
                                switch (property)
                                {
                                    case "Icon": changing.Icon = wide ? new SymbolIcon(Symbol.Home) : null; break;
                                    case "InfoBadge": changing.InfoBadge = wide ? new InfoBadge { Value = 99, Width = 80 } : null; break;
                                    case "Content": changing.Content = wide ? "A much longer navigation item label" : "Item"; break;
                                }
                            };
                            Content = navView;
                            Content.UpdateLayout();
                            primaryRepeater = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost");
                            var topGrid = (Grid)VisualTreeUtils.FindVisualChildByName(navView, "TopNavGrid");
                            var infiniteSize = new global::Windows.Foundation.Size(double.PositiveInfinity, double.PositiveInfinity);
                            topGrid.Measure(infiniteSize);
                            var smallWidth = topGrid.DesiredSize.Width;
                            setWide(true);
                            Content.UpdateLayout();
                            topGrid.Measure(infiniteSize);
                            Verify.IsTrue(topGrid.DesiredSize.Width - smallWidth >= 20);
                            availableWidth = (smallWidth + topGrid.DesiredSize.Width) / 2;
                            navView.Width = availableWidth;
                            Content.UpdateLayout();
                        });
                        IdleSynchronizer.Wait();

                        RunOnUIThread.Execute(() =>
                        {
                            Verify.AreEqual(1, primaryRepeater.ItemsSourceView.Count);
                            overflowButton = (Button)VisualTreeUtils.FindVisualChildByName(navView, "TopNavOverflowButton");
                            if (openOverflow)
                            {
                                var provider = FrameworkElementAutomationPeer.CreatePeerForElement(overflowButton)
                                    .GetPattern(PatternInterface.Invoke) as IInvokeProvider;
                                provider.Invoke();
                            }
                        });
                        IdleSynchronizer.Wait();
                        RunOnUIThread.Execute(() => setWide(false));
                        IdleSynchronizer.Wait();

                        RunOnUIThread.Execute(() =>
                        {
                            Verify.AreEqual(availableWidth, navView.Width);
                            Verify.AreEqual(2, primaryRepeater.ItemsSourceView.Count,
                                property + ": shrinking an overflow item must invalidate its cached width.");
                            Verify.AreEqual(first, navView.SelectedItem);
                            Verify.AreEqual(0, changing.MenuItems.Count);
                            overflowButton.Flyout.Hide();
                        });
                    }
                }
            }
        }

        [TestMethod]
        public void VerifyTopNavigationViewIconOnlyChevronFits()
        {
            RunOnUIThread.Execute(() =>
            {
                var navView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                    IsSettingsVisible = false,
                    Width = 1008
                };
                var item = new NavigationViewItem { Icon = new SymbolIcon(Symbol.Home) };
                navView.MenuItems.Add(item);
                Content = navView;
                Content.UpdateLayout();

                var chevron = (FrameworkElement)VisualTreeUtils.FindVisualChildByName(item, "ExpandCollapseChevron");
                var presenter = (FrameworkElement)VisualTreeUtils.FindVisualChildByName(item, "NavigationViewItemPresenter");
                var layoutRoot = (FrameworkElement)VisualTreeHelper.GetChild(presenter, 0);
                var leafWidth = layoutRoot.ActualWidth;
                Verify.AreEqual(Visibility.Collapsed, chevron.Visibility);

                item.MenuItems.Add(new NavigationViewItem { Content = "Child" });
                Content.UpdateLayout();
                Verify.AreEqual(Visibility.Visible, chevron.Visibility);
                Verify.IsTrue(chevron.ActualWidth > 0 && chevron.ActualHeight > 0);
                var bounds = chevron.TransformToVisual(layoutRoot).TransformBounds(
                    new global::Windows.Foundation.Rect(0, 0, chevron.ActualWidth, chevron.ActualHeight));
                Verify.IsTrue(bounds.Left >= -0.5 && bounds.Right <= layoutRoot.ActualWidth + 0.5,
                    "The visible chevron must fit inside the icon-only item's layout root.");

                item.MenuItems.Clear();
                Content.UpdateLayout();
                Verify.AreEqual(Visibility.Collapsed, chevron.Visibility);
                Verify.AreEqual(leafWidth, layoutRoot.ActualWidth, "Removing children should restore the icon-only leaf width.");
            });
        }

        [TestMethod]
        public void VerifyTopNavigationViewRecoversAfterChildrenAreRemoved()
        {
            foreach (bool useMenuItemsSource in new[] { false, true })
            {
                foreach (string childrenKind in new[] { "MenuItems", "SourceCollection", "SourceReplacement", "Unrealized" })
                {
                    foreach (bool openOverflow in new[] { false, true })
                    {
                        Log.Comment($"MenuItemsSource={useMenuItemsSource}, children={childrenKind}, open overflow={openOverflow}");
                        NavigationView navView = null;
                        NavigationViewItem parent = null;
                        ItemsRepeater primaryRepeater = null;
                        Button overflowButton = null;
                        var children = new ObservableCollection<NavigationViewItem>();

                        RunOnUIThread.Execute(() =>
                        {
                            navView = new NavigationView
                            {
                                PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                                IsSettingsVisible = false,
                                IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                                Width = 800,
                                Height = 300
                            };
                            var first = new NavigationViewItem { Content = "First", Width = 100 };
                            parent = new NavigationViewItem { Icon = new SymbolIcon(Symbol.Home) };
                            if (childrenKind == "SourceCollection")
                            {
                                parent.MenuItemsSource = children;
                            }
                            if (useMenuItemsSource)
                            {
                                navView.MenuItemsSource = new ObservableCollection<NavigationViewItem> { first, parent };
                            }
                            else
                            {
                                navView.MenuItems.Add(first);
                                navView.MenuItems.Add(parent);
                            }
                            navView.SelectedItem = first;
                            Content = navView;
                            Content.UpdateLayout();

                            primaryRepeater = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost");
                            Verify.AreEqual(2, primaryRepeater.ItemsSourceView.Count);
                            var topGrid = (Grid)VisualTreeUtils.FindVisualChildByName(navView, "TopNavGrid");
                            var infiniteSize = new global::Windows.Foundation.Size(double.PositiveInfinity, double.PositiveInfinity);
                            topGrid.Measure(infiniteSize);
                            var leafWidth = topGrid.DesiredSize.Width;

                            var child = new NavigationViewItem { Content = "Child" };
                            switch (childrenKind)
                            {
                                case "MenuItems": parent.MenuItems.Add(child); break;
                                case "SourceCollection": children.Add(child); break;
                                case "SourceReplacement": parent.MenuItemsSource = new[] { child }; break;
                                case "Unrealized": parent.HasUnrealizedChildren = true; break;
                            }
                            Content.UpdateLayout();
                            topGrid.Measure(infiniteSize);
                            var parentWidth = topGrid.DesiredSize.Width;
                            Verify.IsTrue(parentWidth > leafWidth);
                            navView.Width = (leafWidth + parentWidth) / 2;
                            Content.UpdateLayout();
                        });
                        IdleSynchronizer.Wait();

                        RunOnUIThread.Execute(() =>
                        {
                            Verify.AreEqual(1, primaryRepeater.ItemsSourceView.Count);
                            overflowButton = (Button)VisualTreeUtils.FindVisualChildByName(navView, "TopNavOverflowButton");
                            Verify.AreEqual(Visibility.Visible, overflowButton.Visibility);
                            if (openOverflow)
                            {
                                var provider = FrameworkElementAutomationPeer.CreatePeerForElement(overflowButton)
                                    .GetPattern(PatternInterface.Invoke) as IInvokeProvider;
                                Verify.IsNotNull(provider);
                                provider.Invoke();
                            }
                        });
                        IdleSynchronizer.Wait();

                        RunOnUIThread.Execute(() =>
                        {
                            switch (childrenKind)
                            {
                                case "MenuItems": parent.MenuItems.Clear(); break;
                                case "SourceCollection": children.Clear(); break;
                                case "SourceReplacement": parent.MenuItemsSource = null; break;
                                case "Unrealized": parent.HasUnrealizedChildren = false; break;
                            }
                            navView.InvalidateMeasure();
                            Content.UpdateLayout();
                        });
                        IdleSynchronizer.Wait();

                        RunOnUIThread.Execute(() =>
                        {
                            Verify.AreEqual(2, primaryRepeater.ItemsSourceView.Count,
                                "The smaller leaf must return from overflow without resizing NavigationView.");
                            Verify.AreEqual(Visibility.Collapsed, navView.TemplateSettings.OverflowButtonVisibility);
                            overflowButton.Flyout.Hide();
                        });
                    }
                }
            }
        }

        [TestMethod]
        public void VerifyTopNavigationViewRecoversWithDataTemplatedItems()
        {
            NavigationView navView = null;
            ItemsRepeater primaryRepeater = null;
            Button overflowButton = null;
            var parent = new Category(null, "Parent", null, new ObservableCollection<Category>(), true);

            RunOnUIThread.Execute(() =>
            {
                var first = new Category("First navigation item", "First", null, new ObservableCollection<Category>(), true);
                navView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                    IsSettingsVisible = false,
                    IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                    Width = 800,
                    Height = 300,
                    MenuItemsSource = new ObservableCollection<Category> { first, parent },
                    MenuItemTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <NavigationViewItem Icon='Home' Content='{Binding Content}' MenuItemsSource='{Binding Children}'/>
                          </DataTemplate>")
                };
                navView.SelectedItem = first;
                Content = navView;
                Content.UpdateLayout();
                primaryRepeater = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost");
                Verify.AreEqual(2, primaryRepeater.ItemsSourceView.Count);
                var topGrid = (Grid)VisualTreeUtils.FindVisualChildByName(navView, "TopNavGrid");
                var infiniteSize = new global::Windows.Foundation.Size(double.PositiveInfinity, double.PositiveInfinity);
                topGrid.Measure(infiniteSize);
                var leafWidth = topGrid.DesiredSize.Width;

                parent.Children.Add(new Category("Child", "Child", null, new ObservableCollection<Category>(), true));
                Content.UpdateLayout();
                topGrid.Measure(infiniteSize);
                var parentWidth = topGrid.DesiredSize.Width;
                Verify.IsTrue(parentWidth > leafWidth);
                navView.Width = (leafWidth + parentWidth) / 2;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, primaryRepeater.ItemsSourceView.Count);
                overflowButton = (Button)VisualTreeUtils.FindVisualChildByName(navView, "TopNavOverflowButton");
                var provider = FrameworkElementAutomationPeer.CreatePeerForElement(overflowButton)
                    .GetPattern(PatternInterface.Invoke) as IInvokeProvider;
                Verify.IsNotNull(provider);
                provider.Invoke();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                parent.Children.Clear();
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(2, primaryRepeater.ItemsSourceView.Count,
                    "Recycling data-templated containers must not keep invalidating the width cache.");
                Verify.AreEqual(Visibility.Collapsed, navView.TemplateSettings.OverflowButtonVisibility);
                overflowButton.Flyout.Hide();
            });
        }

        [TestMethod]
        public void VerifyOverflowButtonRemainsVisibleAfterSelectingOnlyOverflowItem()
        {
            foreach (bool useMenuItemsSource in new[] { false, true })
            {
                NavigationView navView = null;
                Button overflowButton = null;
                ItemsRepeater overflowRepeater = null;
                NavigationViewItem selectedItem = null;
                RunOnUIThread.Execute(() =>
                {
                    navView = new NavigationView
                    {
                        PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                        IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                        IsSettingsVisible = false,
                        Width = 240,
                        Height = 300
                    };
                    var items = new ObservableCollection<NavigationViewItem>
                    {
                        new NavigationViewItem { Content = "AA" },
                        new NavigationViewItem { Content = "BBBBBBB" },
                        new NavigationViewItem { Content = "CCCCCCCCCCCCCCC" }
                    };
                    if (useMenuItemsSource)
                    {
                        navView.MenuItemsSource = items;
                    }
                    else
                    {
                        foreach (var item in items)
                        {
                            navView.MenuItems.Add(item);
                        }
                    }
                    selectedItem = items[2];
                    Content = navView;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    overflowButton = VisualTreeUtils.FindVisualChildByName(navView, "TopNavOverflowButton") as Button;
                    Verify.IsNotNull(overflowButton);
                    Verify.AreEqual(Visibility.Visible, overflowButton.Visibility);
                    var provider = FrameworkElementAutomationPeer.CreatePeerForElement(overflowButton)
                        .GetPattern(PatternInterface.Invoke) as IInvokeProvider;
                    Verify.IsNotNull(provider);
                    provider.Invoke();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var flyout = overflowButton.Flyout as Flyout;
                    Verify.IsNotNull(flyout);
                    overflowRepeater = VisualTreeUtils.FindVisualChildByName(
                        flyout.Content, "TopNavMenuItemsOverflowHost") as ItemsRepeater;
                    Verify.IsNotNull(overflowRepeater);
                    Verify.AreEqual(1, overflowRepeater.ItemsSourceView.Count);
                    Verify.AreEqual(selectedItem, overflowRepeater.ItemsSourceView.GetAt(0));
                    var provider = FrameworkElementAutomationPeer.CreatePeerForElement(selectedItem) as IInvokeProvider;
                    Verify.IsNotNull(provider);
                    provider.Invoke();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(selectedItem, navView.SelectedItem);
                    Verify.AreEqual(2, overflowRepeater.ItemsSourceView.Count, "Both displaced items should remain reachable.");
                    Verify.AreEqual(Visibility.Visible, navView.TemplateSettings.OverflowButtonVisibility);
                    Verify.AreEqual(Visibility.Visible, overflowButton.Visibility);
                    (FrameworkElementAutomationPeer.CreatePeerForElement(overflowButton)
                        .GetPattern(PatternInterface.Invoke) as IInvokeProvider).Invoke();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(overflowButton.Flyout.IsOpen);
                    selectedItem = overflowRepeater.TryGetElement(0) as NavigationViewItem;
                    Verify.IsNotNull(selectedItem);
                    (FrameworkElementAutomationPeer.CreatePeerForElement(selectedItem) as IInvokeProvider).Invoke();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(selectedItem, navView.SelectedItem);
                    Verify.IsTrue(overflowRepeater.ItemsSourceView.Count > 0);
                    Verify.AreEqual(Visibility.Visible, navView.TemplateSettings.OverflowButtonVisibility);
                });
            }
        }

        [TestMethod]
        public void VerifyOverflowButtonToolTip()
        {
            RunOnUIThread.Execute(() =>
            {
                var navView = new NavigationView();
                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.Top;

                Content = navView;
                Content.UpdateLayout();

                var overflowButton = VisualTreeUtils.FindVisualChildByName(navView, "TopNavOverflowButton") as Button;
                var toolTipObject = ToolTipService.GetToolTip(overflowButton);

                bool testCondition = toolTipObject is ToolTip toolTip && toolTip.Content.Equals("More");
                Verify.IsTrue(testCondition, "ToolTip text should have been \"More\".");
            });
        }

        [TestMethod]
        public void VerifyClearingItemsCollectionDoesNotCrashWhenItemSelectedOnTopNav()
        {
            RunOnUIThread.Execute(() =>
            {
                var navView = new NavigationView();
                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.Top;

                var navViewItem1 = new NavigationViewItem() { Content = "MenuItem 1", };
                var navViewItem2 = new NavigationViewItem() { Content = "MenuItem 2" };

                Log.Comment("Set up the MenuItems collection");
                navView.MenuItems.Add(navViewItem1);
                navView.MenuItems.Add(navViewItem2);

                Content = navView;
                Content.UpdateLayout();

                Log.Comment("Set MenuItem 1 as selected");
                navView.SelectedItem = navViewItem1;
                Verify.AreEqual(navViewItem1, navView.SelectedItem, "MenuItem 1 should have been selected");

                // Clearing the MenuItems collection should not crash the app
                Log.Comment("Clear the MenuItems collection");
                navView.MenuItems.Clear();

                Log.Comment("Set up the MenuItemsSource collection");
                var itemsSource = new ObservableCollection<NavigationViewItem>() { navViewItem1, navViewItem2 };
                navView.MenuItemsSource = itemsSource;

                Content.UpdateLayout();

                Log.Comment("Set MenuItem 1 as selected");
                navView.SelectedItem = navViewItem1;
                Verify.AreEqual(navViewItem1, navView.SelectedItem, "MenuItem 1 should have been selected");

                // Clearing the MenuItemsSource collection should not crash the app
                Log.Comment("Clear the MenuItemsSource collection");
                itemsSource.Clear();
            });
        }

        [TestMethod]
        public void VerifyHierarchicalNavigationTopModeMenuItemsSourceDoesNotCrash()
        {
            RunOnUIThread.Execute(() =>
            {
                var navView = new NavigationView();
                Content = navView;

                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.Top;

                var childItem = new NavigationViewItem() { Content = "Item 1.1" };
                var parentItem = new NavigationViewItem() { Content = "Item 1", MenuItemsSource = new ObservableCollection<NavigationViewItem>() { childItem } };
                navView.MenuItemsSource = new ObservableCollection<NavigationViewItem>() { parentItem };

                Content.UpdateLayout();
            });
        }

        [TestMethod]
        public void VerifyNavigationViewItemToolTipCreation()
        {
            if (!PlatformConfiguration.IsOsVersionGreaterThanOrEqual(OSVersion.Redstone5))
            {
                Log.Warning("On RS4 and earlier the test needs to be modified slightly.");
                return;
            }

            RunOnUIThread.Execute(() =>
            {
                var navView = new NavigationView();

                // Item with null content
                var menuItem1 = new NavigationViewItem();

                // Item with empty string as content
                var menuItem2 = new NavigationViewItem();
                menuItem2.Content = "";

                // Item with null content and custom tooltip
                var menuItem3 = new NavigationViewItem();
                ToolTipService.SetToolTip(menuItem3, "Custom tooltip");

                // Item with non-empty string content
                var menuItem4 = new NavigationViewItem();
                menuItem4.Content = "Item 4";

                navView.MenuItems.Add(menuItem1);
                navView.MenuItems.Add(menuItem2);
                navView.MenuItems.Add(menuItem3);
                navView.MenuItems.Add(menuItem4);

                // Use a pane configuration where tooltips are shown.
                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.Left;
                navView.IsPaneOpen = false;

                Content = navView;
                navView.UpdateLayout();

                Verify.AreEqual(null, ToolTipService.GetToolTip(menuItem1), "Item 1's tooltip should have been [null].");
                Verify.AreEqual(null, ToolTipService.GetToolTip(menuItem2), "Item 2's tooltip should have been [null].");
                Verify.AreEqual("Custom tooltip", ToolTipService.GetToolTip(menuItem3), "Item 3's tooltip should have been \"Custom tooltip\".");
                Verify.AreEqual("Item 4", ToolTipService.GetToolTip(menuItem4), "Item 4's tooltip should have been  \"Item 4\".");
            });
        }

        [TestMethod]
        public void VerifyNavigationViewItemToolTipPaneDisplayMode()
        {
            if (!PlatformConfiguration.IsOsVersionGreaterThanOrEqual(OSVersion.Redstone5))
            {
                Log.Warning("On RS4 and earlier the test needs to be modified slightly.");
                return;
            }

            RunOnUIThread.Execute(() =>
            {
                var navView = new NavigationView();

                // Item with non-empty string content using in-built tooltip
                var menuItem1 = new NavigationViewItem();
                menuItem1.Content = "Item 1";

                // Item with custom tooltip
                var menuItem2 = new NavigationViewItem();
                menuItem2.Content = "Item 2";
                ToolTipService.SetToolTip(menuItem2, "Custom tooltip");

                navView.MenuItems.Add(menuItem1);
                navView.MenuItems.Add(menuItem2);

                Content = navView;

                SetPaneConfigAndVerifyToolTips(NavigationViewPaneDisplayMode.Left, false, "Item 1", "Custom tooltip");
                SetPaneConfigAndVerifyToolTips(NavigationViewPaneDisplayMode.Left, true, null, "Custom tooltip");

                SetPaneConfigAndVerifyToolTips(NavigationViewPaneDisplayMode.LeftCompact, false, "Item 1", "Custom tooltip");
                SetPaneConfigAndVerifyToolTips(NavigationViewPaneDisplayMode.LeftCompact, true, null, "Custom tooltip");

                // Show tooltips again
                SetPaneConfigAndVerifyToolTips(NavigationViewPaneDisplayMode.Left, false, "Item 1", "Custom tooltip");

                SetPaneConfigAndVerifyToolTips(NavigationViewPaneDisplayMode.LeftMinimal, true, null, "Custom tooltip");

                // Show tooltips again
                SetPaneConfigAndVerifyToolTips(NavigationViewPaneDisplayMode.Left, false, "Item 1", "Custom tooltip");

                SetPaneConfigAndVerifyToolTips(NavigationViewPaneDisplayMode.Top, false, null, "Custom tooltip");

                // Show tooltips again
                SetPaneConfigAndVerifyToolTips(NavigationViewPaneDisplayMode.Left, false, "Item 1", "Custom tooltip");

                SetPaneConfigAndVerifyToolTips(NavigationViewPaneDisplayMode.Top, true, null, "Custom tooltip");

                void SetPaneConfigAndVerifyToolTips(NavigationViewPaneDisplayMode paneDisplayMode, bool isPaneOpen, string expectedDefaultToolTip, string expectedCustomToolTip)
                {
                    Log.Comment($"Verifying tooltips with PaneDisplayMode=[{paneDisplayMode}] and IsPaneOpen=[{isPaneOpen}]");
                    navView.PaneDisplayMode = paneDisplayMode;
                    navView.IsPaneOpen = isPaneOpen;
                    Content.UpdateLayout();

                    Verify.AreEqual(expectedDefaultToolTip, ToolTipService.GetToolTip(menuItem1), $"Item 1's tooltip should have been \"{expectedDefaultToolTip ?? "null"}\".");
                    Verify.AreEqual(expectedCustomToolTip, ToolTipService.GetToolTip(menuItem2), $"Item 2's tooltip should have been {expectedCustomToolTip}.");
                }
            });
        }

        [TestMethod]
        public void VerifyRemovedNavigationViewItemDoesNotReceivePaneChanges()
        {
            VerifyRemovedNavigationViewItemDoesNotReceiveSplitViewChanges(navView =>
            {
                navView.IsPaneOpen = false;
                navView.IsPaneOpen = true;
                Verify.IsTrue(navView.IsPaneOpen);
            });
        }

        [TestMethod]
        public void VerifyRemovedNavigationViewItemDoesNotReceiveDisplayModeChanges()
        {
            VerifyRemovedNavigationViewItemDoesNotReceiveSplitViewChanges(navView =>
            {
                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.Top;
                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.Left;
                Verify.AreEqual(NavigationViewPaneDisplayMode.Left, navView.PaneDisplayMode);
            });
        }

        // Scenario: NavigationView in Left mode with CompactPaneLength 56 and one item.
        // Expected: the presenter's template settings get the compact pane length (IconWidth 56, SmallerIconWidth 48) and
        //   follow later changes, and the presenter ends up with its own template.
        // Failure means: NavigationViewItem no longer passes the compact pane length to its presenter, or the presenter
        //   lost its real template.
        [TestMethod]
        public void VerifyItemPresenterGetsCompactPaneLengthAndItsRealTemplate()
        {
            RunOnUIThread.Execute(() =>
            {
                var navigationView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Left,
                    CompactPaneLength = 56,
                    IsPaneOpen = true
                };
                var item = new NavigationViewItem { Content = "Home", Icon = new SymbolIcon(Symbol.Home) };
                navigationView.MenuItems.Add(item);
                Content = navigationView;
                Content.UpdateLayout();

                var presenter = VisualTreeUtils.FindVisualChildByName(item, "NavigationViewItemPresenter") as Microsoft.UI.Xaml.Controls.Primitives.NavigationViewItemPresenter;
                Verify.IsNotNull(presenter, "The item has its presenter");
                Verify.AreEqual(56.0, presenter.TemplateSettings.IconWidth, "IconWidth is the compact pane length");
                Verify.AreEqual(48.0, presenter.TemplateSettings.SmallerIconWidth, "SmallerIconWidth is the compact pane length - 8");
                Verify.IsNotNull(VisualTreeUtils.FindVisualChildByName(presenter, "PresenterContentRootGrid"), "The presenter has its own template");

                navigationView.CompactPaneLength = 64;
                Content.UpdateLayout();
                Verify.AreEqual(64.0, presenter.TemplateSettings.IconWidth, "IconWidth follows the compact pane length");
            });
        }

        [TestMethod]
        public void VerifyRemovedNavigationViewItemDoesNotReceiveCompactPaneLengthChanges()
        {
            VerifyRemovedNavigationViewItemDoesNotReceiveSplitViewChanges(navView =>
            {
                navView.CompactPaneLength = 64;
                Verify.AreEqual(64.0, ((NavigationViewItem)navView.MenuItems[0]).CompactPaneLength);
            });
        }

        private void VerifyRemovedNavigationViewItemDoesNotReceiveSplitViewChanges(Action<NavigationView> updatePane)
        {
            NavigationView navView = null;
            NavigationViewItem parent = null;
            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Left,
                    IsPaneOpen = true,
                    Width = 800,
                    Height = 600
                };
                parent = new NavigationViewItem { Content = "Parent", IsExpanded = true };
                for (int index = 0; index < 6; index++)
                {
                    parent.MenuItems.Add(new NavigationViewItem
                    {
                        Content = new TextBlock { Text = $"Child {index}" }
                    });
                }
                navView.MenuItems.Add(parent);
                Content = navView;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                parent.MenuItems.Clear();
                parent.MenuItems.Add(new NavigationViewItem { Content = "Replacement" });
                // Keep the callback in the gap between GC disconnection and deferred native deletion.
                GC.Collect();
                updatePane(navView);
                parent.IsExpanded = true;
                Content.UpdateLayout();
                Verify.IsTrue(parent.IsExpanded);
                Verify.AreEqual(1, parent.MenuItems.Count);
                Verify.IsGreaterThan(parent.ActualHeight, 0.0);
            });
        }

        [TestMethod]
        public void VerifyNVIOutlivingNVDoesNotCrash()
        {
            NavigationViewItem menuItem1 = null;
            RunOnUIThread.Execute(() =>
            {
                var navView = new NavigationView();
                menuItem1 = new NavigationViewItem();

                navView.MenuItems.Add(menuItem1);
                Content = navView;
                Content.UpdateLayout();

                navView.MenuItems.Clear();
                Content = menuItem1;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                GC.Collect();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // NavigationView has a handler on NVI's IsSelected DependencyPropertyChangedEvent.
                menuItem1.IsSelected = !menuItem1.IsSelected;
            });
        }

        [TestMethod]
        public void VerifySelectingACollapsedItemShowsSelectionIndicator()
        {
            NavigationView navView = null;

            ObservableCollection<Category> subCategories = null;
            Category firstItem = null;
            Category secondItem = null;
            Category subItem = null;

            ManualResetEvent loadedEvent = new(false);
            ManualResetEvent selectionChangedEvent = new(false);

            RunOnUIThread.Execute(() =>
            {
                subItem = new("Menu Item 3", "MI3", "Icon", null, true);

                subCategories = new ObservableCollection<Category> {
                    subItem
                };

                firstItem = new("Menu Item 1", "MI1", "Icon", null, true);
                secondItem = new("Menu Item 2", "MI2", "Icon", subCategories, false);

                var categories = new ObservableCollection<Category> {
                    firstItem,
                    secondItem
                };

                navView = new NavigationView {
                    MenuItemsSource = categories,
                    MenuItemTemplate = (DataTemplate)XamlReader.Load(@"
<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
  <NavigationViewItem Content='{Binding Content}' Name='{Binding Name}' MenuItemsSource='{Binding Children}' SelectsOnInvoked='{Binding SelectsOnInvoked}'/>
</DataTemplate>")
                };

                navView.Loaded += (sender, args) => loadedEvent.Set();
                navView.SelectionChanged += (sender, args) => selectionChangedEvent.Set();
                Content = navView;
            });

            loadedEvent.WaitOne();
            IdleSynchronizer.Wait();

            SelectItem(navView, subItem, selectionChangedEvent);
            Verify.IsTrue(ItemHasSelectionIndicator(navView, "Menu Item 2"));
            SelectItem(navView, firstItem, selectionChangedEvent);
            Verify.IsTrue(ItemHasSelectionIndicator(navView, "Menu Item 1"));

            Category newItem = null;

            RunOnUIThread.Execute(() =>
            {
                newItem = new("Menu Item 4", "MI4", "Icon", null, true);
                subCategories.Add(newItem);
            });

            SelectItem(navView, newItem, selectionChangedEvent);
            Verify.IsTrue(ItemHasSelectionIndicator(navView, "Menu Item 2"));
            SelectItem(navView, firstItem, selectionChangedEvent);
            Verify.IsTrue(ItemHasSelectionIndicator(navView, "Menu Item 1"));

            RunOnUIThread.Execute(() =>
            {
                var secondItemNvi = (NavigationViewItem)navView.ContainerFromMenuItem(secondItem);
                secondItemNvi.IsExpanded = true;
            });

            IdleSynchronizer.Wait();

            selectionChangedEvent.Reset();

            RunOnUIThread.Execute(() =>
            {
                Category newItem2 = new("Menu Item 5", "MI5", "Icon", null, true);
                subCategories.Add(newItem2);
                // This doesn't use SelectItem. I'm guessing we're testing for adding an item and immediately selecting
                // it, rather than waiting for it to render first.
                navView.SelectedItem = newItem2;
            });

            selectionChangedEvent.WaitOne();
            IdleSynchronizer.Wait();

            // Disabled - see Bug 50123187: NavigationViewTests.VerifySelectingACollapsedItemShowsSelectionIndicator is unstable
            //Verify.IsTrue(ItemHasSelectionIndicator(navView, "Menu Item 5"));
        }

        [TestMethod]
        public void VerifyContainerIsNonNullWhenSelectingANewlyAddedItem()
        {
            NavigationView navView = null;

            ObservableCollection<Category> subCategories = null;
            Category firstItem = null;
            Category secondItem = null;
            Category subItem = null;

            ManualResetEvent loadedEvent = new(false);
            ManualResetEvent selectionChangedEvent = new(false);

            Action<NavigationViewSelectionChangedEventArgs> selectionChangedVerification = null;

            RunOnUIThread.Execute(() =>
            {
                subItem = new("Menu Item 3", "MI3", "Icon", null, true);

                subCategories = new ObservableCollection<Category> {
                    subItem
                };

                firstItem = new("Menu Item 1", "MI1", "Icon", null, true);
                secondItem = new("Menu Item 2", "MI2", "Icon", subCategories, false);

                var categories = new ObservableCollection<Category> {
                    firstItem,
                    secondItem
                };

                navView = new NavigationView {
                    MenuItemsSource = categories,
                    MenuItemTemplate = (DataTemplate)XamlReader.Load(@"
<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
  <NavigationViewItem Content='{Binding Content}' Name='{Binding Name}' MenuItemsSource='{Binding Children}' SelectsOnInvoked='{Binding SelectsOnInvoked}'/>
</DataTemplate>")
                };

                navView.Loaded += (sender, args) => loadedEvent.Set();

                navView.SelectionChanged += (sender, args) =>
                {
                    selectionChangedVerification?.Invoke(args);
                    selectionChangedEvent.Set();
                };

                Content = navView;
            });

            loadedEvent.WaitOne();
            IdleSynchronizer.Wait();

            selectionChangedVerification = (args) =>
            {
                Verify.IsNotNull(args.SelectedItemContainer);
                Verify.AreEqual(subItem.Content, args.SelectedItemContainer.Content);
            };

            SelectItem(navView, subItem, selectionChangedEvent);

            Category newItem = null;

            RunOnUIThread.Execute(() =>
            {
                newItem = new("Menu Item 4", "MI4", "Icon", null, true);
                subCategories.Add(newItem);
            });

            selectionChangedVerification = (args) =>
            {
                Verify.IsNotNull(args.SelectedItemContainer);
                Verify.AreEqual(newItem.Content, args.SelectedItemContainer.Content);
            };

            SelectItem(navView, newItem, selectionChangedEvent);

            ManualResetEvent expandedEvent = new(false);

            RunOnUIThread.Execute(() =>
            {
                var secondItemNvi = (NavigationViewItem)navView.ContainerFromMenuItem(secondItem);

                var itemRepeater = GetRepeater(secondItemNvi);
                itemRepeater.ElementPrepared += (sender, args) =>
                {
                    if (((NavigationViewItem)args.Element).Content == "Menu Item 4")
                    {
                        expandedEvent.Set();
                    }
                };

                secondItemNvi.IsExpanded = true;
            });

            expandedEvent.WaitOne();
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Category newItem2 = new("Menu Item 5", "MI5", "Icon", null, true);
                subCategories.Add(newItem2);

                selectionChangedVerification = (args) =>
                {
                    Verify.IsNotNull(args.SelectedItemContainer);
                    Verify.AreEqual(newItem2.Content, args.SelectedItemContainer.Content);
                };

                selectionChangedEvent.Reset();
                navView.SelectedItem = newItem2;
            });

            selectionChangedEvent.WaitOne();
            IdleSynchronizer.Wait();
        }

        [TestMethod]
        public void VerifySelectingANewItemAfterExpandingShowsSelectionIndicatorInTheCorrectLocation()
        {
            NavigationView navView = null;

            ObservableCollection<Category> subCategories = null;
            Category firstItem = null;
            Category secondItem = null;

            ManualResetEvent loadedEvent = new(false);
            ManualResetEvent selectionChangedEvent = new(false);

            RunOnUIThread.Execute(() =>
            {
                ObservableCollection<Category> subSubCategories = new ObservableCollection<Category> {
                    new("Menu Item 6", "MI6", "Icon", null, true)
                };

                subCategories = new ObservableCollection<Category> {
                    new("Menu Item 3", "MI3", "Icon", null, true),
                    new("Menu Item 4", "MI4", "Icon", subSubCategories, false),
                    new("Menu Item 5", "MI5", "Icon", null, true),
                };

                firstItem = new("Menu Item 1", "MI1", "Icon", null, true);
                secondItem = new("Menu Item 2", "MI2", "Icon", subCategories, false);

                var categories = new ObservableCollection<Category> {
                    firstItem,
                    secondItem
                };

                navView = new NavigationView {
                    MenuItemsSource = categories,
                    MenuItemTemplate = (DataTemplate)XamlReader.Load(@"
<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
  <NavigationViewItem Content='{Binding Content}' Name='{Binding Name}' MenuItemsSource='{Binding Children}' SelectsOnInvoked='{Binding SelectsOnInvoked}'/>
</DataTemplate>")
                };

                navView.Loaded += (sender, args) => loadedEvent.Set();
                navView.SelectionChanged += (sender, args) => selectionChangedEvent.Set();
                Content = navView;
            });

            loadedEvent.WaitOne();
            IdleSynchronizer.Wait();

            Category newItem = null;

            RunOnUIThread.Execute(() =>
            {
                newItem = new("Menu Item 7", "MI7", "Icon", null, true);
                subCategories.Add(newItem);
                navView.SelectedItem = newItem;

                var secondItemNvi = (NavigationViewItem)navView.ContainerFromMenuItem(secondItem);
                secondItemNvi.IsExpanded = true;
            });

            selectionChangedEvent.WaitOne();
            IdleSynchronizer.Wait();

            Verify.IsTrue(ItemHasSelectionIndicator(navView, "Menu Item 7"));
        }

        [TestMethod]
        public void VerifySelectionIndicatorIsRestoredAfterTogglingPaneDisplayMode()
        {
            // Regression test for https://github.com/microsoft/microsoft-ui-xaml/issues/9812
            var failures = new List<string>();

            foreach (var startMode in new[] { NavigationViewPaneDisplayMode.Left, NavigationViewPaneDisplayMode.Top })
            {
                var otherMode = startMode == NavigationViewPaneDisplayMode.Left ? NavigationViewPaneDisplayMode.Top : NavigationViewPaneDisplayMode.Left;

                foreach (var useItemsSource in new[] { false, true })
                {
                    var targets = useItemsSource ? new[] { "Menu 1" } : new[] { "Menu 0", "Menu 1", "Menu 2", "Footer 0", "Footer 1" };

                    foreach (var target in targets)
                    {
                        var scenario = $"start={startMode}, itemsSource={useItemsSource}, selected='{target}'";
                        Log.Comment($"Scenario: {scenario}");
                        VerifySelectionIndicatorAfterTogglingPaneDisplayModeScenario(scenario, startMode, otherMode, useItemsSource, target, failures);
                    }
                }
            }

            foreach (var failure in failures)
            {
                Log.Error(failure);
            }

            Verify.AreEqual(0, failures.Count, "Selection indicator should be visible on the selected item after every PaneDisplayMode change");
        }

        private void VerifySelectionIndicatorAfterTogglingPaneDisplayModeScenario(
            string scenario,
            NavigationViewPaneDisplayMode startMode,
            NavigationViewPaneDisplayMode otherMode,
            bool useItemsSource,
            string target,
            List<string> failures)
        {
            NavigationView navView = null;
            var allItems = new List<object>();
            object selectedItem = null;
            var loadedEvent = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView {
                    PaneDisplayMode = startMode,
                    IsSettingsVisible = false,
                    Width = 800,
                    Height = 460,
                    // Fixed-size content (like a navigated page) means nothing else re-measures the NavigationView after the mode switch.
                    Content = new Grid { Height = 600 }
                };

                if (useItemsSource)
                {
                    var menuItems = new ObservableCollection<string> { "Menu 0", "Menu 1", "Menu 2" };
                    navView.MenuItemsSource = menuItems;
                    allItems.AddRange(menuItems);
                }
                else
                {
                    for (int i = 0; i < 3; i++)
                    {
                        var menuItem = new NavigationViewItem { Content = $"Menu {i}", Icon = new SymbolIcon(Symbol.Library) };
                        navView.MenuItems.Add(menuItem);
                        allItems.Add(menuItem);
                    }

                    for (int i = 0; i < 3; i++)
                    {
                        var footerItem = new NavigationViewItem { Content = $"Footer {i}", Icon = new SymbolIcon(Symbol.Contact) };
                        navView.FooterMenuItems.Add(footerItem);
                        allItems.Add(footerItem);
                    }
                }

                foreach (var item in allItems)
                {
                    if ((item as NavigationViewItem)?.Content as string == target || item as string == target)
                    {
                        selectedItem = item;
                    }
                }

                navView.SelectedItem = selectedItem;
                navView.Loaded += (sender, args) => loadedEvent.Set();
                Content = navView;
            });

            loadedEvent.WaitOne();
            WaitForSelectionIndicatorAnimation();
            CheckSelectionIndicator(navView, allItems, selectedItem, $"{scenario}, initial {startMode}", failures);

            foreach (var mode in new[] { otherMode, startMode, otherMode })
            {
                RunOnUIThread.Execute(() => navView.PaneDisplayMode = mode);
                WaitForSelectionIndicatorAnimation();
                CheckSelectionIndicator(navView, allItems, selectedItem, $"{scenario}, after switching to {mode}", failures);
            }
        }

        [TestMethod]
        public void VerifySelectionIndicatorIsKeptAfterOtherPaneLayoutChanges()
        {
            // Other paths (besides PaneDisplayMode) that change the pane layout or re-template the item that shows the indicator (#9812)
            var failures = new List<string>();
            NavigationView navView = null;
            NavigationViewItem parent = null;
            NavigationViewItem child = null;
            var allItems = new List<object>();
            var loadedEvent = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Auto,
                    IsSettingsVisible = false,
                    Width = 1200,
                    Height = 460,
                    Content = new Grid { Height = 600 }
                };

                for (int i = 0; i < 3; i++)
                {
                    var menuItem = new NavigationViewItem { Content = $"Menu {i}", Icon = new SymbolIcon(Symbol.Library) };
                    navView.MenuItems.Add(menuItem);
                    allItems.Add(menuItem);
                }

                child = new NavigationViewItem { Content = "Child", Icon = new SymbolIcon(Symbol.Contact) };
                parent = new NavigationViewItem { Content = "Parent", Icon = new SymbolIcon(Symbol.Contact) };
                parent.MenuItems.Add(child);
                navView.MenuItems.Add(parent);

                navView.SelectedItem = allItems[1];
                navView.Loaded += (sender, args) => loadedEvent.Set();
                Content = navView;
            });

            loadedEvent.WaitOne();
            WaitForSelectionIndicatorAnimation();
            CheckSelectionIndicator(navView, allItems, allItems[1], "Auto, width=1200", failures);

            // Auto mode: width and threshold changes switch DisplayMode (Expanded/Compact/Minimal) at runtime.
            var steps = new (string, Action)[] {
                ("width=700", () => navView.Width = 700),
                ("width=400", () => navView.Width = 400),
                ("width=1200", () => navView.Width = 1200),
                ("CompactModeThresholdWidth=1300", () => navView.CompactModeThresholdWidth = 1300),
                ("ExpandedModeThresholdWidth=2000", () => navView.ExpandedModeThresholdWidth = 2000),
                ("thresholds restored", () => { navView.ExpandedModeThresholdWidth = 1008; navView.CompactModeThresholdWidth = 641; }),
            };
            foreach (var (name, change) in steps)
            {
                RunOnUIThread.Execute(change);
                WaitForSelectionIndicatorAnimation();
                CheckSelectionIndicator(navView, allItems, allItems[1], $"Auto, {name}", failures);
            }

            // Hierarchy: a collapsed parent shows the indicator for its selected child, and must keep it across mode switches.
            RunOnUIThread.Execute(() =>
            {
                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.Left;
                parent.IsExpanded = true;
            });
            WaitForSelectionIndicatorAnimation();
            RunOnUIThread.Execute(() => navView.SelectedItem = child);
            WaitForSelectionIndicatorAnimation();
            RunOnUIThread.Execute(() => parent.IsExpanded = false);
            var hierarchyItems = new List<object>(allItems) { parent };
            WaitForSelectionIndicatorAnimation();
            CheckSelectionIndicator(navView, hierarchyItems, child, "Left, collapsed parent of selected child", failures, parent);
            CheckHiddenChildHasNoSelectionIndicator(child, "Left, collapsed parent of selected child", failures);
            CheckNoOtherSelectionIndicatorIsLit(navView, parent, "Left, collapsed parent of selected child", failures);

            foreach (var mode in new[] { NavigationViewPaneDisplayMode.Top, NavigationViewPaneDisplayMode.Left, NavigationViewPaneDisplayMode.LeftCompact })
            {
                RunOnUIThread.Execute(() => navView.PaneDisplayMode = mode);
                WaitForSelectionIndicatorAnimation();
                CheckSelectionIndicator(navView, hierarchyItems, child, $"collapsed parent, after switching to {mode}", failures, parent);
                CheckHiddenChildHasNoSelectionIndicator(child, $"collapsed parent, after switching to {mode}", failures);
                CheckNoOtherSelectionIndicatorIsLit(navView, parent, $"collapsed parent, after switching to {mode}", failures);
            }

            foreach (var failure in failures)
            {
                Log.Error(failure);
            }

            Verify.AreEqual(0, failures.Count, "Selection indicator should stay on the selected item after pane layout changes");
        }

        [TestMethod]
        public void VerifySelectionIndicatorIsKeptOnCollapsedDataBoundParentAfterTogglingPaneDisplayMode()
        {
            // MenuItemsSource variant of the collapsed-parent case (#9812): switching PaneDisplayMode re-sources the repeaters,
            // so the parent gets a new or recycled container that must still know that its child is selected.
            var failures = new List<string>();
            NavigationView navView = null;
            Category childCategory = null;
            Category parentCategory = null;
            var topLevelItems = new List<object>();
            var loadedEvent = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                childCategory = new Category("Child", "Child", "Icon", null, true);
                parentCategory = new Category("Parent", "Parent", "Icon", new ObservableCollection<Category> { childCategory }, true);
                var categories = new ObservableCollection<Category> {
                    new Category("Menu 0", "Menu0", "Icon", null, true),
                    parentCategory,
                    new Category("Menu 2", "Menu2", "Icon", null, true)
                };
                topLevelItems.AddRange(categories);

                navView = new NavigationView {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Left,
                    IsSettingsVisible = false,
                    Width = 800,
                    Height = 460,
                    Content = new Grid { Height = 600 },
                    MenuItemsSource = categories,
                    MenuItemTemplate = (DataTemplate)XamlReader.Load(@"
<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
  <NavigationViewItem Content='{Binding Content}' MenuItemsSource='{Binding Children}'/>
</DataTemplate>")
                };
                navView.Loaded += (sender, args) => loadedEvent.Set();
                Content = navView;
            });

            loadedEvent.WaitOne();
            WaitForSelectionIndicatorAnimation();

            RunOnUIThread.Execute(() => ((NavigationViewItem)navView.ContainerFromMenuItem(parentCategory)).IsExpanded = true);
            WaitForSelectionIndicatorAnimation();
            RunOnUIThread.Execute(() => navView.SelectedItem = childCategory);
            WaitForSelectionIndicatorAnimation();
            RunOnUIThread.Execute(() => ((NavigationViewItem)navView.ContainerFromMenuItem(parentCategory)).IsExpanded = false);
            WaitForSelectionIndicatorAnimation();
            CheckCollapsedDataBoundParent(navView, topLevelItems, parentCategory, childCategory, "Left, collapsed parent of selected child", failures);

            foreach (var mode in new[] { NavigationViewPaneDisplayMode.Top, NavigationViewPaneDisplayMode.Left, NavigationViewPaneDisplayMode.Top, NavigationViewPaneDisplayMode.Left })
            {
                RunOnUIThread.Execute(() => navView.PaneDisplayMode = mode);
                WaitForSelectionIndicatorAnimation();
                CheckCollapsedDataBoundParent(navView, topLevelItems, parentCategory, childCategory, $"after switching to {mode}", failures);
            }

            foreach (var failure in failures)
            {
                Log.Error(failure);
            }

            Verify.AreEqual(0, failures.Count, "A collapsed data-bound parent should keep showing the selection indicator for its selected child");
        }

        [TestMethod]
        public void VerifyDataBoundSelectedItemIsPreservedAcrossPaneDisplayModeSwitches()
        {
            var failures = new List<string>();
            NavigationView navView = null;
            ObservableCollection<Category> categories = null;
            var allItems = new List<object>();
            var loadedEvent = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                categories = new ObservableCollection<Category> {
                    new Category("Menu 0", "Menu0", "Icon", null, true),
                    new Category("Menu 1", "Menu1", "Icon", null, true),
                    new Category("Menu 2", "Menu2", "Icon", null, true),
                    new Category("Menu 3", "Menu3", "Icon", null, true)
                };
                allItems.AddRange(categories);

                navView = new NavigationView {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Left,
                    IsSettingsVisible = false,
                    Width = 800,
                    Height = 460,
                    Content = new Grid { Height = 600 },
                    MenuItemsSource = categories,
                    MenuItemTemplate = (DataTemplate)XamlReader.Load(@"
<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
  <NavigationViewItem Content='{Binding Content}'/>
</DataTemplate>")
                };
                navView.Loaded += (sender, args) => loadedEvent.Set();
                Content = navView;
            });

            loadedEvent.WaitOne();
            WaitForSelectionIndicatorAnimation();

            RunOnUIThread.Execute(() => navView.SelectedItem = categories[1]);
            WaitForSelectionIndicatorAnimation();

            foreach (var mode in new[] { NavigationViewPaneDisplayMode.Top, NavigationViewPaneDisplayMode.Left, NavigationViewPaneDisplayMode.Top, NavigationViewPaneDisplayMode.Left })
            {
                RunOnUIThread.Execute(() => navView.PaneDisplayMode = mode);
                WaitForSelectionIndicatorAnimation();
                CheckSelectionIndicator(navView, allItems, categories[1], $"selected item after switching to {mode}", failures);
                RunOnUIThread.Execute(() =>
                {
                    foreach (var item in categories)
                    {
                        var container = navView.ContainerFromMenuItem(item) as NavigationViewItem;
                        bool expectedSelected = ReferenceEquals(item, categories[1]);
                        if (container == null || container.IsSelected != expectedSelected)
                        {
                            failures.Add($"mode={mode}: {item.Content}.IsSelected={container?.IsSelected}, expected {expectedSelected}");
                        }
                    }
                });
            }

            // Clearing SelectedItem and switching modes must not leave stale IsSelected on recycled containers.
            RunOnUIThread.Execute(() => navView.SelectedItem = null);
            WaitForSelectionIndicatorAnimation();
            RunOnUIThread.Execute(() => navView.PaneDisplayMode = NavigationViewPaneDisplayMode.Top);
            WaitForSelectionIndicatorAnimation();
            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(navView.SelectedItem, "SelectedItem remains null after switching to Top");
                foreach (var item in categories)
                {
                    if (navView.ContainerFromMenuItem(item) is NavigationViewItem container && container.IsSelected)
                    {
                        failures.Add($"cleared selection in Top: {item.Content} retained stale IsSelected=True");
                    }
                }
            });

            // Explicit TwoWay {Binding} on IsSelected must survive mode switches without mutating the selected item's VM flag.
            var boundLoadedEvent = new ManualResetEvent(false);
            ObservableCollection<Category> boundCategories = null;
            NavigationView boundNavView = null;
            RunOnUIThread.Execute(() =>
            {
                boundCategories = new ObservableCollection<Category> {
                    new Category("Bound 0", "B0", "Icon", null, false),
                    new Category("Bound 1", "B1", "Icon", null, false)
                };
                boundNavView = new NavigationView {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Left,
                    IsSettingsVisible = false,
                    Width = 800,
                    Height = 460,
                    Content = new Grid { Height = 600 },
                    MenuItemsSource = boundCategories,
                    MenuItemTemplate = (DataTemplate)XamlReader.Load(@"
<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
  <NavigationViewItem Content='{Binding Content}' IsSelected='{Binding SelectsOnInvoked, Mode=TwoWay}'/>
</DataTemplate>")
                };
                boundNavView.Loaded += (sender, args) => boundLoadedEvent.Set();
                Content = boundNavView;
            });

            boundLoadedEvent.WaitOne();
            WaitForSelectionIndicatorAnimation();

            RunOnUIThread.Execute(() => boundNavView.SelectedItem = boundCategories[1]);
            WaitForSelectionIndicatorAnimation();

            foreach (var mode in new[] { NavigationViewPaneDisplayMode.Top, NavigationViewPaneDisplayMode.Left })
            {
                RunOnUIThread.Execute(() => boundNavView.PaneDisplayMode = mode);
                WaitForSelectionIndicatorAnimation();
                RunOnUIThread.Execute(() =>
                {
                    var selectedContainer = boundNavView.ContainerFromMenuItem(boundCategories[1]) as NavigationViewItem;
                    if (selectedContainer == null || selectedContainer.GetBindingExpression(NavigationViewItemBase.IsSelectedProperty) == null)
                    {
                        failures.Add($"TwoWay mode={mode}: IsSelected BindingExpression was lost");
                    }
                    if (!boundCategories[1].SelectsOnInvoked)
                    {
                        failures.Add($"TwoWay mode={mode}: selected item VM flag was clobbered");
                    }
                });
            }

            // Boxed value-type source (List<int>) must keep IsSelected == true across Left -> LeftCompact -> Top switches.
            var intLoadedEvent = new ManualResetEvent(false);
            NavigationView intNavView = null;
            var intItems = new List<int> { 42 };
            RunOnUIThread.Execute(() =>
            {
                intNavView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Left,
                    IsSettingsVisible = false,
                    Width = 800,
                    Height = 460,
                    MenuItemsSource = intItems
                };
                intNavView.Loaded += (sender, args) => intLoadedEvent.Set();
                Content = intNavView;
            });
            intLoadedEvent.WaitOne();
            WaitForSelectionIndicatorAnimation();

            RunOnUIThread.Execute(() => intNavView.SelectedItem = 42);
            WaitForSelectionIndicatorAnimation();
            foreach (var mode in new[] { NavigationViewPaneDisplayMode.LeftCompact, NavigationViewPaneDisplayMode.Top, NavigationViewPaneDisplayMode.Left })
            {
                RunOnUIThread.Execute(() => intNavView.PaneDisplayMode = mode);
                WaitForSelectionIndicatorAnimation();
                RunOnUIThread.Execute(() =>
                {
                    var container = intNavView.ContainerFromMenuItem(42) as NavigationViewItem;
                    if (container == null || !container.IsSelected)
                    {
                        failures.Add($"List<int> mode={mode}: boxed int container lost IsSelected");
                    }
                });
            }

            // Duplicate object reference in Top mode: only the selected occurrence (index 0) must get IsSelected == true.
            var dupLoadedEvent = new ManualResetEvent(false);
            NavigationView dupNavView = null;
            Category sharedCat = null;
            RunOnUIThread.Execute(() =>
            {
                sharedCat = new Category("Shared", "S", "Icon", null, true);
                var dupSource = new ObservableCollection<Category>
                {
                    sharedCat,
                    new Category("Other", "O", "Icon", null, true),
                    sharedCat
                };
                dupNavView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Left,
                    IsSettingsVisible = false,
                    Width = 800,
                    Height = 460,
                    MenuItemsSource = dupSource,
                    MenuItemTemplate = (DataTemplate)XamlReader.Load(@"
<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
  <NavigationViewItem Content='{Binding Content}'/>
</DataTemplate>")
                };
                dupNavView.Loaded += (sender, args) => dupLoadedEvent.Set();
                Content = dupNavView;
            });
            dupLoadedEvent.WaitOne();
            WaitForSelectionIndicatorAnimation();

            RunOnUIThread.Execute(() => dupNavView.SelectedItem = sharedCat);
            WaitForSelectionIndicatorAnimation();
            RunOnUIThread.Execute(() => dupNavView.PaneDisplayMode = NavigationViewPaneDisplayMode.Top);
            WaitForSelectionIndicatorAnimation();
            RunOnUIThread.Execute(() =>
            {
                var primaryRepeater = VisualTreeUtils.FindVisualChildByName(dupNavView, "TopNavMenuItemsHost") as ItemsRepeater;
                Verify.IsNotNull(primaryRepeater);
                var first = primaryRepeater.TryGetElement(0) as NavigationViewItem;
                var third = primaryRepeater.TryGetElement(2) as NavigationViewItem;
                if (first == null || !first.IsSelected)
                {
                    failures.Add("Duplicate Top mode: occurrence 0 must be IsSelected=True");
                }
                if (third == null || third.IsSelected)
                {
                    failures.Add("Duplicate Top mode: occurrence 2 must remain IsSelected=False");
                }
            });

            foreach (var failure in failures)
            {
                Log.Error(failure);
            }

            Verify.AreEqual(0, failures.Count, "Data-bound IsSelected state and explicit bindings should stay accurate across PaneDisplayMode switches");
        }

        private NavigationView SetupCompiledTemplateNavigationView(string templateKey, ObservableCollection<CompiledTemplateItem> items)
        {
            return SetupCompiledTemplateNavigationViews(templateKey, items)[0];
        }

        private NavigationView[] SetupCompiledTemplateNavigationViews(string templateKey, params ObservableCollection<CompiledTemplateItem>[] itemsSources)
        {
            NavigationView[] navViews = null;
            RunOnUIThread.Execute(() =>
            {
                var page = new MUXControlsTestApp.NavigationViewCompiledTemplatesPage();
                var panel = new StackPanel { Orientation = Orientation.Horizontal };
                navViews = Array.ConvertAll(itemsSources, items => new NavigationView {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Left,
                    IsSettingsVisible = false,
                    Width = 800.0 / itemsSources.Length,
                    Height = 460,
                    Content = new Grid { Height = 600 },
                    MenuItemsSource = items,
                    MenuItemTemplate = (DataTemplate)page.Resources[templateKey]
                });
                foreach (var navView in navViews)
                {
                    panel.Children.Add(navView);
                }
                page.Content = panel;
                Content = page;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();
            return navViews;
        }

        [TestMethod]
        public void VerifyCollapsedCompiledTemplateParentShowsSelectionIndicatorInReusedChildContainer()
        {
            // #12411 with the {x:Bind} template from the issue, with and without x:Phase. The inserted item reuses the parent's container.
            // That releases the container of the selected child, which still has IsSelected=true, and the parent reuses it. With x:Phase
            // the container is released in a later phase, so the parent reuses it two switches later.
            foreach (var templateKey in new[] { "UnboundIsSelectedTemplate", "PhasedUnboundIsSelectedTemplate" })
            {
                var childItem = new CompiledTemplateItem("Child");
                var parentItem = new CompiledTemplateItem("Parent", childItem);
                var insertedItem = new CompiledTemplateItem("Inserted");
                var items = new ObservableCollection<CompiledTemplateItem> { parentItem };
                var navView = SetupCompiledTemplateNavigationView(templateKey, items);
                var failures = new List<string>();
                NavigationViewItem childContainer = null;
                bool isChildContainerReused = false;

                RunOnUIThread.Execute(() => ((NavigationViewItem)navView.ContainerFromMenuItem(parentItem)).IsExpanded = true);
                WaitForSelectionIndicatorAnimation();
                RunOnUIThread.Execute(() =>
                {
                    navView.SelectedItem = childItem;
                    childContainer = navView.ContainerFromMenuItem(childItem) as NavigationViewItem;
                });
                WaitForSelectionIndicatorAnimation();
                RunOnUIThread.Execute(() => ((NavigationViewItem)navView.ContainerFromMenuItem(parentItem)).IsExpanded = false);
                WaitForSelectionIndicatorAnimation();

                foreach (var mode in new[] { NavigationViewPaneDisplayMode.Top, NavigationViewPaneDisplayMode.Left, NavigationViewPaneDisplayMode.Top })
                {
                    var step = $"{templateKey}, after the switch to {mode}";
                    RunOnUIThread.Execute(() =>
                    {
                        if (!items.Contains(insertedItem))
                        {
                            items.Insert(0, insertedItem);
                        }
                        navView.PaneDisplayMode = mode;
                    });
                    WaitForSelectionIndicatorAnimation();

                    RunOnUIThread.Execute(() =>
                    {
                        var parentContainer = navView.ContainerFromMenuItem(parentItem) as NavigationViewItem;
                        Verify.IsNotNull(parentContainer, $"{step}: Precondition: the parent is realized.");
                        Verify.AreEqual(false, parentContainer?.IsSelected, $"{step}: The parent should not keep IsSelected from the child.");
                        Verify.AreEqual(true, parentContainer?.IsChildSelected, $"{step}: The parent has the selected child.");
                        isChildContainerReused |= parentContainer == childContainer;
                    });
                    CheckSelectionIndicator(navView, new List<object> { insertedItem, parentItem }, childItem, step, failures, parentItem);
                }

                foreach (var failure in failures)
                {
                    Log.Error(failure);
                }

                Verify.IsTrue(isChildContainerReused, $"{templateKey}: Precondition: the parent reuses the child's container.");
                Verify.AreEqual(0, failures.Count, $"{templateKey}: The collapsed parent should show the selection indicator for its selected child");
            }
        }

        [TestMethod]
        public void VerifyReusedCompiledTemplateContainerKeepsIsSelectedOnlyIfBound()
        {
            // A removed selected item leaves IsSelected=true on its container, and the next item reuses that container. If the template
            // doesn't bind IsSelected, the old value must go. If it binds it TwoWay, the new item's value must win, also when it is
            // equal to the old one or when x:Phase sets it only after the container is prepared, and neither item may be written to.
            // The same goes for a TwoWay {Binding} that the app adds between two phases, for example in a Loaded handler.
            foreach (var (templateKey, newItemIsSelected, bindInCode) in new[] {
                ("UnboundIsSelectedTemplate", false, false),
                ("PhasedUnboundIsSelectedTemplate", false, false),
                ("PhasedUnboundIsSelectedTemplate", true, true),
                ("TwoWayIsSelectedTemplate", true, false),
                ("TwoWayIsSelectedTemplate", false, false),
                ("PhasedTwoWayIsSelectedTemplate", true, false) })
            {
                var step = $"{templateKey}, new item IsSelected={newItemIsSelected}, bindInCode={bindInCode}";
                var isBound = !templateKey.Contains("Unbound");
                var removedItem = new CompiledTemplateItem("Removed");
                var newItem = new CompiledTemplateItem("New") { IsSelected = newItemIsSelected };
                var items = new ObservableCollection<CompiledTemplateItem> { new CompiledTemplateItem("Other"), removedItem };
                var navView = SetupCompiledTemplateNavigationView(templateKey, items);
                NavigationViewItem container = null;
                int itemWrites = 0;

                RunOnUIThread.Execute(() =>
                {
                    navView.SelectedItem = removedItem;
                    container = navView.ContainerFromMenuItem(removedItem) as NavigationViewItem;
                    Verify.AreEqual(isBound, removedItem.IsSelected, $"{step}: Precondition: only the TwoWay binding updates the selected item.");
                    removedItem.PropertyChanged += (sender, args) => itemWrites++;
                    newItem.PropertyChanged += (sender, args) => itemWrites++;

                    items.RemoveAt(1);
                    items.Add(newItem);
                    Verify.IsNull(navView.SelectedItem, $"{step}: Precondition: removing the selected item clears the selection.");

                    if (bindInCode)
                    {
                        Content.UpdateLayout();
                        container.SetBinding(NavigationViewItemBase.IsSelectedProperty,
                            new Binding { Source = newItem, Path = new PropertyPath("IsSelected"), Mode = BindingMode.TwoWay });
                    }
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsNotNull(container, $"{step}: Precondition: the removed item was realized.");
                    Verify.AreEqual(container, navView.ContainerFromMenuItem(newItem), $"{step}: Precondition: the new item reuses the container.");
                    Verify.AreEqual(newItemIsSelected, container?.IsSelected, $"{step}: IsSelected of the reused container.");
                    Verify.AreEqual(0, itemWrites, $"{step}: No item's IsSelected should be changed.");
                });
            }
        }

        [TestMethod]
        public void VerifyPhasedContainerReusedByOtherNavigationViewKeepsIsSelected()
        {
            // Two NavigationViews with the same template also share its recycled containers. The first one prepares a container that still
            // has IsSelected=true from a removed item, and will reset it after the phases. Before that, the second one reuses the container
            // for its selected item. IsSelected is right for that item, so it must stay.
            var removedItem = new CompiledTemplateItem("Removed");
            var newItem = new CompiledTemplateItem("New");
            var selectedItem = new CompiledTemplateItem("Selected");
            var items = new ObservableCollection<CompiledTemplateItem> { new CompiledTemplateItem("Other"), removedItem };
            var otherItems = new ObservableCollection<CompiledTemplateItem> { selectedItem };
            var navViews = SetupCompiledTemplateNavigationViews("PhasedUnboundIsSelectedTemplate", items, otherItems);
            NavigationViewItem container = null;

            RunOnUIThread.Execute(() =>
            {
                navViews[0].SelectedItem = removedItem;
                navViews[1].SelectedItem = selectedItem;
            });
            // The first switch to Top loads the repeater there, which sets IsSelected again. The switch below must not do that.
            foreach (var mode in new[] { NavigationViewPaneDisplayMode.Top, NavigationViewPaneDisplayMode.Left })
            {
                RunOnUIThread.Execute(() => navViews[1].PaneDisplayMode = mode);
                WaitForSelectionIndicatorAnimation();
            }

            RunOnUIThread.Execute(() =>
            {
                container = navViews[0].ContainerFromMenuItem(removedItem) as NavigationViewItem;
                items.RemoveAt(1);
                items.Add(newItem);
                Content.UpdateLayout();
                Verify.IsNotNull(container, "Precondition: the removed item was realized.");
                Verify.AreEqual(container, navViews[0].ContainerFromMenuItem(newItem), "Precondition: the new item reuses the container.");

                // The container that is recycled first is reused first. The switch lets the second NavigationView get a new container.
                items.RemoveAt(1);
                navViews[1].PaneDisplayMode = NavigationViewPaneDisplayMode.Top;
                Content.UpdateLayout();
                Verify.AreEqual(container, navViews[1].ContainerFromMenuItem(selectedItem), "Precondition: the other NavigationView reuses the container.");
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(true, container?.IsSelected, "The container of the selected item should stay selected.");
                Verify.AreEqual(selectedItem, navViews[1].SelectedItem, "The second NavigationView should keep its selected item.");
            });
        }

        [TestMethod]
        public void VerifyIsChildSelectedIsNotRestoredOnPreparedParentAfterSelectionIsCleared()
        {
            // #9812 review: SelectedItem = null doesn't clear the selection model when the selected (data-bound) child has no
            // realized container. A parent prepared afterwards (here by a PaneDisplayMode switch) must not get IsChildSelected
            // from that stale path, otherwise collapsing it lights the pill with nothing selected.
            var failures = new List<string>();
            NavigationView navView = null;
            Category childCategory = null;
            Category parentCategory = null;
            var topLevelItems = new List<object>();
            var loadedEvent = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                childCategory = new Category("Child", "Child", "Icon", null, true);
                parentCategory = new Category("Parent", "Parent", "Icon", new ObservableCollection<Category> { childCategory }, true);
                var categories = new ObservableCollection<Category> {
                    new Category("Menu 0", "Menu0", "Icon", null, true),
                    parentCategory,
                    new Category("Menu 2", "Menu2", "Icon", null, true)
                };
                topLevelItems.AddRange(categories);

                navView = new NavigationView {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Left,
                    IsSettingsVisible = false,
                    Width = 800,
                    Height = 460,
                    Content = new Grid { Height = 600 },
                    MenuItemsSource = categories,
                    MenuItemTemplate = (DataTemplate)XamlReader.Load(@"
<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
  <NavigationViewItem Content='{Binding Content}' MenuItemsSource='{Binding Children}'/>
</DataTemplate>")
                };
                navView.Loaded += (sender, args) => loadedEvent.Set();
                Content = navView;
            });

            loadedEvent.WaitOne();
            WaitForSelectionIndicatorAnimation();

            RunOnUIThread.Execute(() => ((NavigationViewItem)navView.ContainerFromMenuItem(parentCategory)).IsExpanded = true);
            WaitForSelectionIndicatorAnimation();
            RunOnUIThread.Execute(() => navView.SelectedItem = childCategory);
            WaitForSelectionIndicatorAnimation();
            RunOnUIThread.Execute(() => ((NavigationViewItem)navView.ContainerFromMenuItem(parentCategory)).IsExpanded = false);
            WaitForSelectionIndicatorAnimation();

            // In Top the child of the collapsed parent has no realized container, so clearing the selection can't deselect it.
            RunOnUIThread.Execute(() => navView.PaneDisplayMode = NavigationViewPaneDisplayMode.Top);
            WaitForSelectionIndicatorAnimation();
            RunOnUIThread.Execute(() =>
            {
                Log.Comment($"  Top: child container realized={navView.ContainerFromMenuItem(childCategory) != null}");
                navView.SelectedItem = null;
            });
            WaitForSelectionIndicatorAnimation();

            Action<string> checkNothingSelected = (step) =>
            {
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsNull(navView.SelectedItem);
                    foreach (var item in topLevelItems)
                    {
                        if (navView.ContainerFromMenuItem(item) is NavigationViewItem container && container.IsChildSelected)
                        {
                            failures.Add($"{step}: container for {((Category)item).Content} has IsChildSelected=True with nothing selected");
                        }
                    }
                });
                CheckNoOtherSelectionIndicatorIsLit(navView, null, step, failures);
            };

            // The deferred selection change for the container-less null selection must not light the collapsed parent either.
            checkNothingSelected("Top, selection cleared");

            foreach (var mode in new[] { NavigationViewPaneDisplayMode.Left, NavigationViewPaneDisplayMode.Top })
            {
                RunOnUIThread.Execute(() => navView.PaneDisplayMode = mode);
                WaitForSelectionIndicatorAnimation();
                checkNothingSelected($"after switching to {mode}");
            }

            RunOnUIThread.Execute(() => navView.PaneDisplayMode = NavigationViewPaneDisplayMode.Left);
            WaitForSelectionIndicatorAnimation();
            RunOnUIThread.Execute(() => ((NavigationViewItem)navView.ContainerFromMenuItem(parentCategory)).IsExpanded = true);
            WaitForSelectionIndicatorAnimation();
            RunOnUIThread.Execute(() => ((NavigationViewItem)navView.ContainerFromMenuItem(parentCategory)).IsExpanded = false);
            WaitForSelectionIndicatorAnimation();
            checkNothingSelected("Left, parent expanded and collapsed again");

            foreach (var failure in failures)
            {
                Log.Error(failure);
            }

            Verify.AreEqual(0, failures.Count, "A cleared selection must not mark a re-prepared parent as IsChildSelected");
        }

        [TestMethod]
        public void VerifyIsChildSelectedIsNotRestoredOnPreparedParentAfterSelectingPaneFooterItem()
        {
            // #9812 review: selecting a NavigationViewItem in PaneFooter doesn't update the selection model when the previously
            // selected (data-bound) child has no realized container, so the model keeps the child's path. A parent prepared
            // afterwards (here by a PaneDisplayMode switch) must not get IsChildSelected from a path that no longer points at
            // SelectedItem.
            var failures = new List<string>();
            NavigationView navView = null;
            Category childCategory = null;
            Category parentCategory = null;
            NavigationViewItem paneFooterItem = null;
            var topLevelItems = new List<object>();
            var loadedEvent = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                childCategory = new Category("Child", "Child", "Icon", null, true);
                parentCategory = new Category("Parent", "Parent", "Icon", new ObservableCollection<Category> { childCategory }, true);
                paneFooterItem = new NavigationViewItem { Content = "Pane footer item" };
                var categories = new ObservableCollection<Category> {
                    new Category("Menu 0", "Menu0", "Icon", null, true),
                    parentCategory,
                    new Category("Menu 2", "Menu2", "Icon", null, true)
                };
                topLevelItems.AddRange(categories);

                navView = new NavigationView {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Left,
                    IsSettingsVisible = false,
                    Width = 800,
                    Height = 460,
                    Content = new Grid { Height = 600 },
                    PaneFooter = paneFooterItem,
                    MenuItemsSource = categories,
                    MenuItemTemplate = (DataTemplate)XamlReader.Load(@"
<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
  <NavigationViewItem Content='{Binding Content}' MenuItemsSource='{Binding Children}'/>
</DataTemplate>")
                };
                navView.Loaded += (sender, args) => loadedEvent.Set();
                Content = navView;
            });

            loadedEvent.WaitOne();
            WaitForSelectionIndicatorAnimation();

            RunOnUIThread.Execute(() => ((NavigationViewItem)navView.ContainerFromMenuItem(parentCategory)).IsExpanded = true);
            WaitForSelectionIndicatorAnimation();
            RunOnUIThread.Execute(() => navView.SelectedItem = childCategory);
            WaitForSelectionIndicatorAnimation();
            RunOnUIThread.Execute(() => ((NavigationViewItem)navView.ContainerFromMenuItem(parentCategory)).IsExpanded = false);
            WaitForSelectionIndicatorAnimation();

            // In Top the child of the collapsed parent has no realized container, so the new selection can't deselect it,
            // and the PaneFooter item isn't in the menu index space, so selecting it doesn't move the selection model either.
            RunOnUIThread.Execute(() => navView.PaneDisplayMode = NavigationViewPaneDisplayMode.Top);
            WaitForSelectionIndicatorAnimation();
            RunOnUIThread.Execute(() =>
            {
                Log.Comment($"  Top: child container realized={navView.ContainerFromMenuItem(childCategory) != null}");
                navView.SelectedItem = paneFooterItem;
            });
            WaitForSelectionIndicatorAnimation();

            foreach (var mode in new[] { NavigationViewPaneDisplayMode.Left, NavigationViewPaneDisplayMode.Top })
            {
                RunOnUIThread.Execute(() => navView.PaneDisplayMode = mode);
                WaitForSelectionIndicatorAnimation();
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(paneFooterItem, navView.SelectedItem);
                    foreach (var item in topLevelItems)
                    {
                        if (navView.ContainerFromMenuItem(item) is NavigationViewItem container && container.IsChildSelected)
                        {
                            failures.Add($"after switching to {mode}: container for {((Category)item).Content} has IsChildSelected=True although the PaneFooter item is selected");
                        }
                    }
                });
            }

            foreach (var failure in failures)
            {
                Log.Error(failure);
            }

            Verify.AreEqual(0, failures.Count, "A model path that no longer points at SelectedItem must not mark a re-prepared parent as IsChildSelected");
        }

        [TestMethod]
        public void VerifyClosingOverflowAfterClearingSelectionOfExpandableOverflowChildDoesNotCrash()
        {
            // #9812 review: selecting an expandable child of an overflow parent defers the move to the primary list until the
            // overflow flyout closes. Clearing SelectedItem before that drops the selection model's path, so the deferred
            // move must be dropped too instead of reading the empty path.
            NavigationView navView = null;
            Button overflowButton = null;
            ItemsRepeater overflowRepeater = null;
            Category parentCategory = null;
            Category childCategory = null;
            RunOnUIThread.Execute(() =>
            {
                childCategory = new Category("Child", "Child", "Icon", new ObservableCollection<Category> { new Category("Grandchild", "Grandchild", "Icon", null, true) }, true);
                parentCategory = new Category("CCCCCCCCCCCCCCC", "Parent", "Icon", new ObservableCollection<Category> { childCategory }, true);
                navView = new NavigationView
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                    IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                    IsSettingsVisible = false,
                    Width = 240,
                    Height = 300,
                    MenuItemsSource = new ObservableCollection<Category> {
                        new Category("AA", "AA", "Icon", null, true),
                        new Category("BBBBBBB", "BBBBBBB", "Icon", null, true),
                        parentCategory
                    },
                    MenuItemTemplate = (DataTemplate)XamlReader.Load(@"
<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
  <NavigationViewItem Content='{Binding Content}' MenuItemsSource='{Binding Children}'/>
</DataTemplate>")
                };
                Content = navView;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                overflowButton = VisualTreeUtils.FindVisualChildByName(navView, "TopNavOverflowButton") as Button;
                Verify.IsNotNull(overflowButton);
                (FrameworkElementAutomationPeer.CreatePeerForElement(overflowButton).GetPattern(PatternInterface.Invoke) as IInvokeProvider).Invoke();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                overflowRepeater = VisualTreeUtils.FindVisualChildByName((overflowButton.Flyout as Flyout).Content, "TopNavMenuItemsOverflowHost") as ItemsRepeater;
                Verify.IsNotNull(overflowRepeater);
                Verify.AreEqual(parentCategory, overflowRepeater.ItemsSourceView.GetAt(0), "The parent should be in the overflow");
                ((NavigationViewItem)overflowRepeater.TryGetElement(0)).IsExpanded = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var parentContainer = (NavigationViewItem)overflowRepeater.TryGetElement(0);
                var childRepeater = VisualTreeUtils.FindVisualChildByName(parentContainer, "NavigationViewItemMenuItemsHost") as ItemsRepeater;
                Log.Comment($"  overflow parent IsExpanded={parentContainer.IsExpanded}, child repeater={(childRepeater != null)}, visibility={childRepeater?.Visibility}");
                var childContainer = childRepeater?.TryGetElement(0) as NavigationViewItem;
                Verify.IsNotNull(childContainer, "The child of the overflow parent should be realized");
                (FrameworkElementAutomationPeer.CreatePeerForElement(childContainer) as IInvokeProvider).Invoke();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(childCategory, navView.SelectedItem);
                navView.SelectedItem = null;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() => overflowButton.Flyout.Hide());
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(navView.SelectedItem);
                Verify.IsFalse(overflowButton.Flyout.IsOpen);
                Verify.AreEqual(Visibility.Visible, navView.TemplateSettings.OverflowButtonVisibility);
            });
        }

        [TestMethod]
        public void VerifyClearingRealizedChildSelectionDoesNotLightCollapsedParent()
        {
            // #9812 review (U2): clearing SelectedItem for a realized child must also clear the parent's IsChildSelected, so
            // collapsing the parent afterwards doesn't bring the pill back with nothing selected.
            var failures = new List<string>();
            foreach (var mode in new[] { NavigationViewPaneDisplayMode.Left, NavigationViewPaneDisplayMode.Top })
            {
                foreach (var dataBound in new[] { false, true })
                {
                    var step = $"{mode}, {(dataBound ? "data-bound" : "markup")}";
                    NavigationView navView = null;
                    object parentItem = null;
                    object childItem = null;
                    var loadedEvent = new ManualResetEvent(false);

                    RunOnUIThread.Execute(() =>
                    {
                        navView = new NavigationView {
                            PaneDisplayMode = mode,
                            IsSettingsVisible = false,
                            Width = 1200,
                            Height = 460,
                            Content = new Grid { Height = 600 }
                        };
                        if (dataBound)
                        {
                            var child = new Category("Child", "Child", "Icon", null, true);
                            var parent = new Category("Parent", "Parent", "Icon", new ObservableCollection<Category> { child }, true);
                            navView.MenuItemsSource = new ObservableCollection<Category> { new Category("Menu 0", "Menu0", "Icon", null, true), parent };
                            navView.MenuItemTemplate = (DataTemplate)XamlReader.Load(@"
<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
  <NavigationViewItem Content='{Binding Content}' MenuItemsSource='{Binding Children}'/>
</DataTemplate>");
                            parentItem = parent;
                            childItem = child;
                        }
                        else
                        {
                            var child = new NavigationViewItem { Content = "Child" };
                            var parent = new NavigationViewItem { Content = "Parent" };
                            parent.MenuItems.Add(child);
                            navView.MenuItems.Add(new NavigationViewItem { Content = "Menu 0" });
                            navView.MenuItems.Add(parent);
                            parentItem = parent;
                            childItem = child;
                        }
                        navView.Loaded += (sender, args) => loadedEvent.Set();
                        Content = navView;
                    });
                    loadedEvent.WaitOne();
                    WaitForSelectionIndicatorAnimation();

                    Func<NavigationViewItem> parentContainer = () => parentItem as NavigationViewItem ?? navView.ContainerFromMenuItem(parentItem) as NavigationViewItem;
                    Action<bool> setExpanded = (expanded) =>
                    {
                        RunOnUIThread.Execute(() => parentContainer().IsExpanded = expanded);
                        WaitForSelectionIndicatorAnimation();
                    };

                    setExpanded(true);
                    RunOnUIThread.Execute(() =>
                    {
                        Log.Comment($"  {step}: child container realized={(navView.ContainerFromMenuItem(childItem) != null)}");
                        navView.SelectedItem = childItem;
                    });
                    WaitForSelectionIndicatorAnimation();
                    RunOnUIThread.Execute(() => navView.SelectedItem = null);
                    WaitForSelectionIndicatorAnimation();

                    // Collapse (and in Top close the flyout), then expand and collapse once more.
                    foreach (var expanded in new[] { false, true, false })
                    {
                        setExpanded(expanded);
                        RunOnUIThread.Execute(() =>
                        {
                            Verify.IsNull(navView.SelectedItem);
                            if (parentContainer().IsChildSelected)
                            {
                                failures.Add($"{step}, parent IsExpanded={expanded}: parent has IsChildSelected=True with nothing selected");
                            }
                        });
                        CheckNoOtherSelectionIndicatorIsLit(navView, null, $"{step}, parent IsExpanded={expanded}", failures);
                    }
                }
            }

            foreach (var failure in failures)
            {
                Log.Error(failure);
            }

            Verify.AreEqual(0, failures.Count, "Clearing the selection of a realized child must not leave the parent marked as IsChildSelected");
        }

        [TestMethod]
        public void VerifyIsChildSelectedIsKeptWhenCompactFooterFlyoutChildrenAreReplaced()
        {
            // #9812 review: re-preparing an ancestor of the selected item inside a footer item's flyout (closed LeftCompact pane)
            // must keep its IsChildSelected, so expanding and collapsing it still moves the selection indicator.
            var failures = new List<string>();
            NavigationView navView = null;
            NavigationViewItem footerParent = null;
            NavigationViewItem child = null;
            NavigationViewItem grandchild = null;
            var loadedEvent = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                grandchild = new NavigationViewItem { Content = "Grandchild" };
                child = new NavigationViewItem { Content = "Child", Icon = new SymbolIcon(Symbol.Contact) };
                child.MenuItems.Add(grandchild);
                footerParent = new NavigationViewItem {
                    Content = "Footer parent",
                    Icon = new SymbolIcon(Symbol.Contact),
                    MenuItemsSource = new ObservableCollection<NavigationViewItem> { child }
                };

                navView = new NavigationView {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Left,
                    IsPaneOpen = true,
                    IsSettingsVisible = false,
                    Width = 800,
                    Height = 460,
                    Content = new Grid { Height = 600 }
                };
                navView.MenuItems.Add(new NavigationViewItem { Content = "Menu 0", Icon = new SymbolIcon(Symbol.Library) });
                navView.FooterMenuItems.Add(footerParent);
                navView.Loaded += (sender, args) => loadedEvent.Set();
                Content = navView;
            });

            loadedEvent.WaitOne();
            WaitForSelectionIndicatorAnimation();

            // Select the grandchild while the pane is open, then move to a closed LeftCompact pane where the footer item's children open in a flyout.
            RunOnUIThread.Execute(() => footerParent.IsExpanded = true);
            WaitForSelectionIndicatorAnimation();
            RunOnUIThread.Execute(() => child.IsExpanded = true);
            WaitForSelectionIndicatorAnimation();
            RunOnUIThread.Execute(() => navView.SelectedItem = grandchild);
            WaitForSelectionIndicatorAnimation();
            RunOnUIThread.Execute(() =>
            {
                child.IsExpanded = false;
                footerParent.IsExpanded = false;
                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.LeftCompact;
                navView.IsPaneOpen = false;
            });
            WaitForSelectionIndicatorAnimation();
            RunOnUIThread.Execute(() => footerParent.IsExpanded = true);
            WaitForSelectionIndicatorAnimation();
            LogFooterFlyoutState(footerParent, child, grandchild, "flyout open");

            // Replace the flyout's child source with a new collection of the same items, which re-prepares the child container.
            RunOnUIThread.Execute(() => footerParent.MenuItemsSource = new ObservableCollection<NavigationViewItem> { child });
            WaitForSelectionIndicatorAnimation();
            LogFooterFlyoutState(footerParent, child, grandchild, "child source replaced");
            RunOnUIThread.Execute(() =>
            {
                if (!child.IsChildSelected)
                {
                    failures.Add("child source replaced: the re-prepared ancestor of the selected item has IsChildSelected=False");
                }
            });

            RunOnUIThread.Execute(() => child.IsExpanded = true);
            WaitForSelectionIndicatorAnimation();
            LogFooterFlyoutState(footerParent, child, grandchild, "child expanded");
            CheckOnlyThisItemShowsSelectionIndicator(grandchild, new[] { child, grandchild }, "child expanded", failures);

            RunOnUIThread.Execute(() => child.IsExpanded = false);
            WaitForSelectionIndicatorAnimation();
            LogFooterFlyoutState(footerParent, child, grandchild, "child collapsed");
            CheckOnlyThisItemShowsSelectionIndicator(child, new[] { child, grandchild }, "child collapsed", failures);

            RunOnUIThread.Execute(() => footerParent.IsExpanded = false);
            WaitForSelectionIndicatorAnimation();

            foreach (var failure in failures)
            {
                Log.Error(failure);
            }

            Verify.AreEqual(0, failures.Count, "An ancestor of the selected item in a footer flyout should keep IsChildSelected after it is re-prepared");
        }

        private static double GetItemSelectionIndicatorOpacity(NavigationViewItem item)
        {
            var presenter = VisualTreeUtils.FindVisualChildByName(item, "NavigationViewItemPresenter");
            var indicator = presenter == null ? null : VisualTreeUtils.FindVisualChildByName(presenter, "SelectionIndicator");
            return indicator?.Opacity ?? -1;
        }

        private static void LogFooterFlyoutState(NavigationViewItem footerParent, NavigationViewItem child, NavigationViewItem grandchild, string step)
        {
            RunOnUIThread.Execute(() =>
            {
                foreach (var item in new[] { footerParent, child, grandchild })
                {
                    Log.Comment($"  {step}: {item.Content} IsSelected={item.IsSelected}, IsChildSelected={item.IsChildSelected}, IsExpanded={item.IsExpanded}, " +
                        $"indicator opacity={GetItemSelectionIndicatorOpacity(item)}");
                }
            });
        }

        private static void CheckOnlyThisItemShowsSelectionIndicator(NavigationViewItem expected, NavigationViewItem[] items, string step, List<string> failures)
        {
            RunOnUIThread.Execute(() =>
            {
                foreach (var item in items)
                {
                    var opacity = GetItemSelectionIndicatorOpacity(item);
                    if (item == expected && !(opacity > 0))
                    {
                        failures.Add($"{step}: {item.Content} should show the selection indicator (opacity={opacity})");
                    }
                    else if (item != expected && opacity > 0)
                    {
                        failures.Add($"{step}: {item.Content} should not show the selection indicator (opacity={opacity})");
                    }
                }
            });
        }

        [TestMethod]
        public void VerifySelectionIndicatorIsRestoredAfterTogglingPaneDisplayModeWhileCollapsed()
        {
            // #9812 review: a PaneDisplayMode switch while the NavigationView is in a collapsed subtree can't realize the selected
            // data item's new container yet. The pill has to come back once the NavigationView is shown again.
            var failures = new List<string>();

            foreach (var targetMode in new[] { NavigationViewPaneDisplayMode.Top, NavigationViewPaneDisplayMode.Left })
            {
                var startMode = targetMode == NavigationViewPaneDisplayMode.Top ? NavigationViewPaneDisplayMode.Left : NavigationViewPaneDisplayMode.Top;
                var menuItems = new ObservableCollection<string> { "Menu 0", "Menu 1", "Menu 2" };
                var allItems = new List<object>(menuItems);
                var selectedItem = menuItems[1];
                NavigationView navView = null;
                Grid host = null;
                var loadedEvent = new ManualResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    navView = new NavigationView {
                        PaneDisplayMode = startMode,
                        IsSettingsVisible = false,
                        Width = 800,
                        Height = 460,
                        Content = new Grid { Height = 600 },
                        MenuItemsSource = menuItems,
                        SelectedItem = selectedItem
                    };
                    navView.Loaded += (sender, args) => loadedEvent.Set();
                    host = new Grid();
                    host.Children.Add(navView);
                    Content = host;
                });

                loadedEvent.WaitOne();
                WaitForSelectionIndicatorAnimation();

                // Load and settle both pane modes first.
                foreach (var mode in new[] { targetMode, startMode })
                {
                    RunOnUIThread.Execute(() => navView.PaneDisplayMode = mode);
                    WaitForSelectionIndicatorAnimation();
                }
                CheckSelectionIndicator(navView, allItems, selectedItem, $"start={startMode}, both modes settled", failures);

                RunOnUIThread.Execute(() => host.Visibility = Visibility.Collapsed);
                WaitForSelectionIndicatorAnimation();
                RunOnUIThread.Execute(() => navView.PaneDisplayMode = targetMode);
                WaitForSelectionIndicatorAnimation();
                RunOnUIThread.Execute(() => host.Visibility = Visibility.Visible);
                WaitForSelectionIndicatorAnimation();
                CheckSelectionIndicator(navView, allItems, selectedItem, $"switched to {targetMode} while collapsed, then shown", failures);
            }

            foreach (var failure in failures)
            {
                Log.Error(failure);
            }

            Verify.AreEqual(0, failures.Count, "Selection indicator should be visible after a PaneDisplayMode change made while the NavigationView was collapsed");
        }

        [TestMethod]
        public void VerifyApplyingTemplateWithoutMenuItemsHostDoesNotCrash()
        {
            // #9812 review: restoring the selection indicator after OnApplyTemplate must not touch a missing MenuItemsHost repeater.
            NavigationView navView = null;
            NavigationViewItem selectedItem = null;
            var loadedEvent = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Left,
                    IsSettingsVisible = false,
                    Width = 800,
                    Height = 460,
                    Content = new Grid { Height = 600 }
                };
                for (int i = 0; i < 3; i++)
                {
                    navView.MenuItems.Add(new NavigationViewItem { Content = $"Menu {i}", Icon = new SymbolIcon(Symbol.Library) });
                }
                selectedItem = (NavigationViewItem)navView.MenuItems[1];
                navView.SelectedItem = selectedItem;
                navView.Loaded += (sender, args) => loadedEvent.Set();
                Content = navView;
            });

            loadedEvent.WaitOne();
            WaitForSelectionIndicatorAnimation();

            Log.Comment("Applying a NavigationView template without MenuItemsHost");
            RunOnUIThread.Execute(() =>
            {
                navView.Template = (ControlTemplate)XamlReader.Load(@"
<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='NavigationView'>
  <Grid x:Name='RootGrid'/>
</ControlTemplate>");
            });
            WaitForSelectionIndicatorAnimation();
            Log.Comment("Layout completed after applying the template without MenuItemsHost");

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNotNull(VisualTreeUtils.FindVisualChildByName(navView, "RootGrid"), "The new template should be applied");
                Verify.AreEqual(selectedItem, navView.SelectedItem);
            });
        }

        [TestMethod]
        public void VerifySelectionIndicatorIsNotRestoredWhenSelectionIsClearedAfterPaneDisplayModeChange()
        {
            // #9812 review: clearing SelectedItem before the pending PaneDisplayMode restore runs must not bring the pill back.
            // The restore must not be based on the selection model (which can still hold the old child path) or stay pending.
            var failures = new List<string>();
            NavigationView navView = null;
            NavigationViewItem parent = null;
            NavigationViewItem child = null;
            NavigationViewItem menu0 = null;
            var loadedEvent = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Left,
                    IsSettingsVisible = false,
                    Width = 1200,
                    Height = 460,
                    Content = new Grid { Height = 600 }
                };
                menu0 = new NavigationViewItem { Content = "Menu 0", Icon = new SymbolIcon(Symbol.Library) };
                navView.MenuItems.Add(menu0);
                child = new NavigationViewItem { Content = "Child", Icon = new SymbolIcon(Symbol.Contact) };
                parent = new NavigationViewItem { Content = "Parent", Icon = new SymbolIcon(Symbol.Contact) };
                parent.MenuItems.Add(child);
                navView.MenuItems.Add(parent);
                navView.Loaded += (sender, args) => loadedEvent.Set();
                Content = navView;
            });

            loadedEvent.WaitOne();
            WaitForSelectionIndicatorAnimation();
            RunOnUIThread.Execute(() => parent.IsExpanded = true);
            WaitForSelectionIndicatorAnimation();
            RunOnUIThread.Execute(() => navView.SelectedItem = child);
            WaitForSelectionIndicatorAnimation();
            RunOnUIThread.Execute(() => parent.IsExpanded = false);
            WaitForSelectionIndicatorAnimation();
            CheckNoOtherSelectionIndicatorIsLit(navView, parent, "Left, collapsed parent of selected child", failures);

            foreach (var mode in new[] { NavigationViewPaneDisplayMode.Top, NavigationViewPaneDisplayMode.Left })
            {
                RunOnUIThread.Execute(() =>
                {
                    navView.SelectedItem = child;
                    parent.IsExpanded = false;
                });
                WaitForSelectionIndicatorAnimation();
                RunOnUIThread.Execute(() =>
                {
                    navView.PaneDisplayMode = mode;
                    navView.SelectedItem = null;
                });
                WaitForSelectionIndicatorAnimation();
                RunOnUIThread.Execute(() => Verify.IsNull(navView.SelectedItem));
                CheckNoOtherSelectionIndicatorIsLit(navView, null, $"switched to {mode} and cleared the selection", failures);

                // A restore left pending for the cleared selection would also stop a later re-templated selected item from
                // getting its replacement indicator. Check synchronously, before a layout pass can consume the pending restore.
                RunOnUIThread.Execute(() =>
                {
                    navView.SelectedItem = menu0;
                    var presenter = (Control)VisualTreeUtils.FindVisualChildByName(menu0, "NavigationViewItemPresenter");
                    var template = presenter.Template;
                    presenter.Template = null;
                    presenter.Template = template;
                    presenter.ApplyTemplate();
                    var replacement = VisualTreeUtils.FindVisualChildByName(presenter, "SelectionIndicator");
                    Log.Comment($"  {mode}: Menu 0 selected and re-templated, replacement indicator opacity={replacement?.Opacity}");
                    if (!(replacement?.Opacity > 0))
                    {
                        failures.Add($"{mode}: after the cleared selection, the re-templated selected Menu 0 has no visible indicator (opacity={replacement?.Opacity})");
                    }
                });
                WaitForSelectionIndicatorAnimation();
            }

            foreach (var failure in failures)
            {
                Log.Error(failure);
            }

            Verify.AreEqual(0, failures.Count, "No selection indicator should be shown after the selection is cleared");
        }

        [TestMethod]
        public void VerifyIsChildSelectedIsNotSetOnChildrenOfPaneFooterItem()
        {
            // #9812 review: children of a NavigationViewItem placed directly in PaneFooter aren't part of the menu index space,
            // so a selected menu child must not mark them IsChildSelected (collapsing one would then take the pill).
            // An item placed in PaneFooter from the start can't show its children (nothing hooks its IsExpanded), so this
            // uses an item that was expanded in MenuItems and then moved to PaneFooter: its child repeater stays visible
            // and still reports ElementPrepared to the NavigationView.
            var failures = new List<string>();
            NavigationView navView = null;
            NavigationViewItem parent = null;
            NavigationViewItem child = null;
            NavigationViewItem paneFooterItem = null;
            NavigationViewItem paneFooterChild0 = null;
            NavigationViewItem paneFooterChild1 = null;
            var loadedEvent = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Left,
                    IsSettingsVisible = false,
                    Width = 1200,
                    Height = 600,
                    Content = new Grid { Height = 600 }
                };
                navView.MenuItems.Add(new NavigationViewItem { Content = "Menu 0", Icon = new SymbolIcon(Symbol.Library) });
                child = new NavigationViewItem { Content = "Child", Icon = new SymbolIcon(Symbol.Contact) };
                parent = new NavigationViewItem { Content = "Parent", Icon = new SymbolIcon(Symbol.Contact) };
                parent.MenuItems.Add(child);
                navView.MenuItems.Add(parent);

                // Last in MenuItems, so moving it out doesn't shift Parent's index.
                paneFooterChild0 = new NavigationViewItem { Content = "PaneFooter child 0", Icon = new SymbolIcon(Symbol.Contact) };
                paneFooterItem = new NavigationViewItem { Content = "PaneFooter item", Icon = new SymbolIcon(Symbol.Contact) };
                paneFooterItem.MenuItems.Add(paneFooterChild0);
                navView.MenuItems.Add(paneFooterItem);

                navView.Loaded += (sender, args) => loadedEvent.Set();
                Content = navView;
            });

            loadedEvent.WaitOne();
            WaitForSelectionIndicatorAnimation();
            RunOnUIThread.Execute(() =>
            {
                parent.IsExpanded = true;
                paneFooterItem.IsExpanded = true;
            });
            WaitForSelectionIndicatorAnimation();
            RunOnUIThread.Execute(() => navView.SelectedItem = child);
            WaitForSelectionIndicatorAnimation();

            RunOnUIThread.Execute(() =>
            {
                navView.MenuItems.Remove(paneFooterItem);
                navView.PaneFooter = paneFooterItem;
            });
            WaitForSelectionIndicatorAnimation();

            // Same local index (1) as Parent, so its index path [main, 1] looks like an ancestor of the selection [main, 1, 0].
            RunOnUIThread.Execute(() =>
            {
                paneFooterChild1 = new NavigationViewItem { Content = "PaneFooter child 1", Icon = new SymbolIcon(Symbol.Contact) };
                paneFooterChild1.MenuItems.Add(new NavigationViewItem { Content = "PaneFooter grandchild" });
                paneFooterItem.MenuItems.Add(paneFooterChild1);
            });
            WaitForSelectionIndicatorAnimation();
            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(paneFooterItem.IsExpanded && VisualTreeHelper.GetParent(paneFooterChild1) != null,
                    "The PaneFooter item's children should be realized for this test to be meaningful");
                foreach (var item in new[] { paneFooterChild0, paneFooterChild1 })
                {
                    Log.Comment($"  PaneFooter: {item.Content} IsChildSelected={item.IsChildSelected}, in tree={VisualTreeHelper.GetParent(item) != null}");
                    if (item.IsChildSelected)
                    {
                        failures.Add($"PaneFooter: {item.Content} has IsChildSelected=True, but the selected item is in the menu");
                    }
                }
            });

            RunOnUIThread.Execute(() => paneFooterChild1.IsExpanded = true);
            WaitForSelectionIndicatorAnimation();
            RunOnUIThread.Execute(() => paneFooterChild1.IsExpanded = false);
            WaitForSelectionIndicatorAnimation();
            CheckOnlyThisItemShowsSelectionIndicator(child, new[] { parent, child, paneFooterItem, paneFooterChild0, paneFooterChild1 }, "PaneFooter child collapsed", failures);

            foreach (var failure in failures)
            {
                Log.Error(failure);
            }

            Verify.AreEqual(0, failures.Count, "Children of a PaneFooter item must not be treated as ancestors of a selected menu item");
        }

        [TestMethod]
        public void VerifyRetemplatingSelectedItemDuringSelectionAnimationCompletesTheOutgoingIndicator()
        {
            // #9812 review: when the newly selected item's presenter is re-templated while the selection animation is running,
            // the outgoing indicator must finish (hidden) instead of animating on next to the replacement indicator.
            NavigationView navView = null;
            var items = new List<NavigationViewItem>();
            var loadedEvent = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Left,
                    IsSettingsVisible = false,
                    Width = 1200,
                    Height = 460,
                    Content = new Grid { Height = 600 }
                };
                for (int i = 0; i < 3; i++)
                {
                    var item = new NavigationViewItem { Content = $"Menu {i}", Icon = new SymbolIcon(Symbol.Library) };
                    navView.MenuItems.Add(item);
                    items.Add(item);
                }
                navView.SelectedItem = items[0];
                navView.Loaded += (sender, args) => loadedEvent.Set();
                Content = navView;
            });

            loadedEvent.WaitOne();
            WaitForSelectionIndicatorAnimation();

            bool animationStarted = false;
            RunOnUIThread.Execute(() =>
            {
                var outgoing = VisualTreeUtils.FindVisualChildByName(items[0], "SelectionIndicator");
                navView.SelectedItem = items[1];
                // With animations on, both indicators stay visible while the selection animation runs.
                animationStarted = outgoing.Opacity > 0;
                Log.Comment($"After selecting Menu 1: outgoing indicator opacity={outgoing.Opacity}");
                if (!animationStarted)
                {
                    Log.Warning("Selection animation didn't start (animations disabled?), so the in-flight case can't be checked");
                    return;
                }

                var presenter = (Control)VisualTreeUtils.FindVisualChildByName(items[1], "NavigationViewItemPresenter");
                var template = presenter.Template;
                presenter.Template = null;
                presenter.Template = template;
                presenter.ApplyTemplate();

                var replacement = VisualTreeUtils.FindVisualChildByName(presenter, "SelectionIndicator");
                Log.Comment($"After re-templating Menu 1: outgoing opacity={outgoing.Opacity}, replacement opacity={replacement?.Opacity}");
                Verify.AreEqual(0.0, outgoing.Opacity, "The outgoing indicator should be completed (hidden) when the selected item's indicator is replaced");
                Verify.AreEqual(1.0, replacement.Opacity, "The replacement indicator should be shown");
            });

            WaitForSelectionIndicatorAnimation();
            var failures = new List<string>();
            CheckOnlyThisItemShowsSelectionIndicator(items[1], items.ToArray(), "after the animation", failures);
            foreach (var failure in failures)
            {
                Log.Error(failure);
            }
            Verify.AreEqual(0, failures.Count, "Only the selected item should show the selection indicator");
        }

        private static void CheckCollapsedDataBoundParent(NavigationView navView, List<object> topLevelItems, object parentItem, object childItem, string step, List<string> failures)
        {
            CheckSelectionIndicator(navView, topLevelItems, childItem, step, failures, parentItem);
            RunOnUIThread.Execute(() =>
            {
                foreach (var item in topLevelItems)
                {
                    if (navView.ContainerFromMenuItem(item) is NavigationViewItem container)
                    {
                        if (container.IsChildSelected != (item == parentItem))
                        {
                            failures.Add($"{step}: container for {((Category)item).Content} has IsChildSelected={container.IsChildSelected}");
                        }
                        if (container.IsSelected)
                        {
                            failures.Add($"{step}: container for {((Category)item).Content} has stale IsSelected=True while a child is selected");
                        }
                    }
                }
            });
            NavigationViewItem childContainer = null;
            RunOnUIThread.Execute(() => childContainer = navView.ContainerFromMenuItem(childItem) as NavigationViewItem);
            CheckHiddenChildHasNoSelectionIndicator(childContainer, step, failures);
            CheckNoOtherSelectionIndicatorIsLit(navView, parentItem, step, failures);
        }

        // In Top the hidden child usually has no realized container, so also make sure that no SelectionIndicator anywhere
        // under the NavigationView is lit except the collapsed parent's.
        private static void CheckNoOtherSelectionIndicatorIsLit(NavigationView navView, object parentItem, string step, List<string> failures)
        {
            RunOnUIThread.Execute(() =>
            {
                var parentContainer = parentItem == null ? null : parentItem as NavigationViewItem ?? navView.ContainerFromMenuItem(parentItem) as NavigationViewItem;
                var pending = new Stack<DependencyObject>();
                pending.Push(navView);
                while (pending.Count > 0)
                {
                    var element = pending.Pop();
                    if (element is FrameworkElement fe && fe.Name == "SelectionIndicator" && fe.Opacity > 0)
                    {
                        var owner = VisualTreeUtils.FindVisualParentByType<NavigationViewItem>(fe);
                        if (owner != parentContainer)
                        {
                            failures.Add($"{step}: a SelectionIndicator of '{owner?.Content}' is lit (opacity={fe.Opacity}), expected only the collapsed parent's");
                        }
                    }
                    for (int i = 0; i < VisualTreeHelper.GetChildrenCount(element); i++)
                    {
                        pending.Push(VisualTreeHelper.GetChild(element, i));
                    }
                }
            });
        }

        private static void CheckHiddenChildHasNoSelectionIndicator(NavigationViewItem child, string step, List<string> failures)
        {
            RunOnUIThread.Execute(() =>
            {
                var indicator = child == null ? null : VisualTreeUtils.FindVisualChildByName(child, "SelectionIndicator");
                var opacity = indicator?.Opacity ?? 0;
                Log.Comment($"  {step}: hidden child container={(child != null)}, indicator={(indicator != null)}, opacity={opacity}");
                if (opacity > 0)
                {
                    failures.Add($"{step}: the hidden selected child also shows a selection indicator (opacity={opacity})");
                }
            });
        }
        private static void WaitForSelectionIndicatorAnimation()
        {
            IdleSynchronizer.Wait();
            // The selection indicator animations run for 600ms.
            Thread.Sleep(1000);
            IdleSynchronizer.Wait();
        }

        private static void CheckSelectionIndicator(NavigationView navView, List<object> allItems, object selectedItem, string step, List<string> failures, object indicatorItem = null)
        {
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(selectedItem, navView.SelectedItem, step);
                var expectedIndicatorItem = indicatorItem ?? selectedItem;

                foreach (var item in allItems)
                {
                    var container = navView.ContainerFromMenuItem(item);
                    var indicator = container == null ? null : VisualTreeUtils.FindVisualChildByName(container, "SelectionIndicator");
                    var opacity = indicator?.Opacity ?? -1;
                    Log.Comment($"  {step}: item={(item as NavigationViewItem)?.Content ?? item}, container={(container != null)}, indicator={(indicator != null)}, " +
                        $"opacity={opacity}, size={indicator?.ActualWidth}x{indicator?.ActualHeight}");

                    if (item == expectedIndicatorItem && !(opacity > 0))
                    {
                        failures.Add($"{step}: selected item has no visible selection indicator (container={(container != null)}, indicator={(indicator != null)}, opacity={opacity})");
                    }
                    else if (item != expectedIndicatorItem && opacity > 0)
                    {
                        failures.Add($"{step}: unselected item {(item as NavigationViewItem)?.Content ?? item} shows a selection indicator (opacity={opacity})");
                    }
                }
            });
        }

        // Regression tests for GitHub issue #8266: a data-bound child selected through SelectedItem before its
        // container was selected stayed in the SelectionModel after SelectedItem = null, so its parent kept
        // IsChildSelected and the selection indicator stayed lit.
        [TestMethod]
        public void VerifyClearingSelectedItemClearsSelectedRootItem()
        {
            VerifyClearingSelectedItemClearsSelection("RootItem");
        }

        [TestMethod]
        public void VerifyClearingSelectedItemClearsCollapsedDataBoundChildSelection()
        {
            VerifyClearingSelectedItemClearsSelection("CollapsedChild");
        }

        [TestMethod]
        public void VerifyClearingSelectedItemClearsChildSelectedWhileExpanding()
        {
            VerifyClearingSelectedItemClearsSelection("ChildSelectedWhileExpanding");
        }

        private NavigationView SetupDataBoundNavigationView(ObservableCollection<Category> items, NavigationViewPaneDisplayMode paneDisplayMode = NavigationViewPaneDisplayMode.Left, double width = 800)
        {
            NavigationView navView = null;
            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView {
                    PaneDisplayMode = paneDisplayMode,
                    IsSettingsVisible = false,
                    IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                    Width = width,
                    Height = 600,
                    Content = new Grid { Height = 600 },
                    MenuItemsSource = items,
                    MenuItemTemplate = (DataTemplate)XamlReader.Load(@"
<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
  <NavigationViewItem Content='{Binding Content}' Name='{Binding Name}' MenuItemsSource='{Binding Children}' SelectsOnInvoked='{Binding SelectsOnInvoked}'/>
</DataTemplate>")
                };
                Content = navView;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();
            return navView;
        }

        private static Category NewCategory(string content, params Category[] children)
        {
            return new Category(content, content, "Icon", children.Length > 0 ? new ObservableCollection<Category>(children) : null, true);
        }

        private (NavigationView navView, Category parentItem, Category childItem, Category otherItem) SetupDataBoundHierarchyNavigationView()
        {
            var childItem = NewCategory("Child");
            var parentItem = NewCategory("Parent", childItem);
            var otherItem = NewCategory("Other");
            var navView = SetupDataBoundNavigationView(new ObservableCollection<Category> { parentItem, otherItem });
            return (navView, parentItem, childItem, otherItem);
        }

        // The indicator animation keeps the outgoing indicator visible until its composition batch completes.
        static void WaitForNoSelectionIndicator(NavigationView navView, string content, string message)
        {
            var timeout = DateTime.Now + TimeSpan.FromSeconds(5);
            while (ItemHasSelectionIndicator(navView, content) && DateTime.Now < timeout)
            {
                Thread.Sleep(100);
                IdleSynchronizer.Wait();
            }
            Verify.IsFalse(ItemHasSelectionIndicator(navView, content), message);
        }

        [TestMethod]
        public void VerifyClearingSelectedItemInTopOverflowBeforeFlyoutCloses()
        {
            // Review finding F1: invoking an overflow parent arms the move-on-flyout-close; clearing the selection
            // must cancel it, and closing the flyout must tolerate an empty SelectionModel index path.
            var childItem = NewCategory("Child");
            var parentItem = NewCategory("CCCCCCCCCCCCCCC", childItem);
            var firstItem = NewCategory("AA");
            var navView = SetupDataBoundNavigationView(
                new ObservableCollection<Category> { firstItem, NewCategory("BBBBBBB"), parentItem },
                NavigationViewPaneDisplayMode.Top,
                240);
            Button overflowButton = null;

            RunOnUIThread.Execute(() =>
            {
                overflowButton = (Button)VisualTreeUtils.FindVisualChildByName(navView, "TopNavOverflowButton");
                Verify.AreEqual(Visibility.Visible, overflowButton.Visibility, "Precondition: items overflow");
                (FrameworkElementAutomationPeer.CreatePeerForElement(overflowButton)
                    .GetPattern(PatternInterface.Invoke) as IInvokeProvider).Invoke();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var overflowRepeater = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(
                    ((Flyout)overflowButton.Flyout).Content, "TopNavMenuItemsOverflowHost");
                NavigationViewItem parentContainer = null;
                for (int i = 0; i < overflowRepeater.ItemsSourceView.Count; i++)
                {
                    if (overflowRepeater.ItemsSourceView.GetAt(i) == parentItem)
                    {
                        parentContainer = overflowRepeater.TryGetElement(i) as NavigationViewItem;
                    }
                }
                Verify.IsNotNull(parentContainer, "Precondition: parent is in the open overflow");
                // Selecting the container (rather than invoking it, which also expands it inline in the overflow)
                // selects the overflow parent through the SelectionModel and arms the move on flyout close.
                parentContainer.IsSelected = true;
            });
            DrainLowPriorityDispatcherWork(navView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(parentItem, navView.SelectedItem, "Precondition: the overflow parent is selected");
                Verify.IsTrue(overflowButton.Flyout.IsOpen, "Precondition: overflow flyout is still open");
                navView.SelectedItem = null;
            });
            DrainLowPriorityDispatcherWork(navView);

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Closing the overflow flyout after clearing the selection");
                overflowButton.Flyout.Hide();
            });
            DrainLowPriorityDispatcherWork(navView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(navView.SelectedItem);
                Verify.IsFalse(overflowButton.Flyout.IsOpen);

                // A later selection must not be moved by the cancelled overflow move.
                navView.SelectedItem = firstItem;
            });
            DrainLowPriorityDispatcherWork(navView);

            RunOnUIThread.Execute(() =>
            {
                (FrameworkElementAutomationPeer.CreatePeerForElement(overflowButton)
                    .GetPattern(PatternInterface.Invoke) as IInvokeProvider).Invoke();
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                overflowButton.Flyout.Hide();
            });
            DrainLowPriorityDispatcherWork(navView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(firstItem, navView.SelectedItem);
                var primaryRepeater = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost");
                Verify.AreEqual(firstItem, primaryRepeater.ItemsSourceView.GetAt(0), "The selected primary item should stay first.");
            });
        }

        [TestMethod]
        public void VerifyClearingSelectedItemKeepsSelectionMadeFromDeselectionCallback()
        {
            // Review finding F2: app code run while the previous container is deselected selects a child of another parent.
            var firstChild = NewCategory("First child");
            var firstParent = NewCategory("First parent", firstChild);
            var secondChild = NewCategory("Second child");
            var secondParent = NewCategory("Second parent", secondChild);
            var navView = SetupDataBoundNavigationView(new ObservableCollection<Category> { firstParent, secondParent });
            NavigationViewItem firstParentContainer = null;
            NavigationViewItem secondParentContainer = null;
            var selectionChangedItems = new List<object>();

            RunOnUIThread.Execute(() =>
            {
                firstParentContainer = (NavigationViewItem)navView.ContainerFromMenuItem(firstParent);
                secondParentContainer = (NavigationViewItem)navView.ContainerFromMenuItem(secondParent);
                firstParentContainer.IsExpanded = true;
            });
            DrainLowPriorityDispatcherWork(navView);

            RunOnUIThread.Execute(() =>
            {
                var firstChildContainer = (NavigationViewItem)navView.ContainerFromMenuItem(firstChild);
                (FrameworkElementAutomationPeer.CreatePeerForElement(firstChildContainer) as IInvokeProvider).Invoke();
                Verify.AreEqual(firstChild, navView.SelectedItem);
                Verify.IsTrue(firstChildContainer.IsSelected, "Precondition: the invoked child's container is selected");
            });
            DrainLowPriorityDispatcherWork(navView);

            RunOnUIThread.Execute(() =>
            {
                bool redirected = false;
                firstParentContainer.RegisterPropertyChangedCallback(NavigationViewItem.IsChildSelectedProperty, (sender, dp) =>
                {
                    if (!redirected && !firstParentContainer.IsChildSelected)
                    {
                        redirected = true;
                        navView.SelectedItem = secondChild;
                    }
                });
                navView.SelectionChanged += (sender, args) => selectionChangedItems.Add(args.SelectedItem);

                navView.SelectedItem = null;
                Verify.IsTrue(redirected, "The IsChildSelected callback should have run while deselecting the child.");
            });
            DrainLowPriorityDispatcherWork(navView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(secondChild, navView.SelectedItem, "The callback's selection should win.");
                Verify.IsTrue(secondParentContainer.IsChildSelected, "The new selection's parent must keep IsChildSelected.");
                Verify.IsFalse(firstParentContainer.IsChildSelected);
                Verify.AreEqual(1, selectionChangedItems.Count, "Only the callback's selection should raise SelectionChanged.");
                Verify.AreEqual(secondChild, selectionChangedItems[selectionChangedItems.Count - 1]);
            });
            Verify.IsTrue(ItemHasSelectionIndicator(navView, "Second parent"), "Selection indicator should be on the collapsed second parent.");
            WaitForNoSelectionIndicator(navView, "First child", "No selection indicator should be lit on the deselected child.");
        }

        [TestMethod]
        public void VerifyClearingSelectedItemKeepsAncestorsOfSelectionMadeFromIsChildSelectedCallback()
        {
            // Review finding F3: a selection made from the top ancestor's callback must not lose deeper ancestor flags.
            var leafC = NewCategory("Leaf C");
            var leafD = NewCategory("Leaf D");
            var middle = NewCategory("Middle", leafC, leafD);
            var root = NewCategory("Root", middle);
            var navView = SetupDataBoundNavigationView(new ObservableCollection<Category> { root, NewCategory("Other") });
            NavigationViewItem rootContainer = null;
            NavigationViewItem middleContainer = null;
            var selectionChangedItems = new List<object>();

            RunOnUIThread.Execute(() =>
            {
                rootContainer = (NavigationViewItem)navView.ContainerFromMenuItem(root);
                rootContainer.IsExpanded = true;
            });
            DrainLowPriorityDispatcherWork(navView);

            RunOnUIThread.Execute(() =>
            {
                middleContainer = (NavigationViewItem)navView.ContainerFromMenuItem(middle);
                Verify.IsNotNull(middleContainer);
                Verify.IsFalse(middleContainer.IsExpanded);
                navView.SelectedItem = leafC;
            });
            DrainLowPriorityDispatcherWork(navView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(rootContainer.IsChildSelected, "Precondition: root IsChildSelected");
                Verify.IsTrue(middleContainer.IsChildSelected, "Precondition: middle IsChildSelected");

                bool redirected = false;
                rootContainer.RegisterPropertyChangedCallback(NavigationViewItem.IsChildSelectedProperty, (sender, dp) =>
                {
                    if (!redirected && !rootContainer.IsChildSelected)
                    {
                        redirected = true;
                        navView.SelectedItem = leafD;
                    }
                });
                navView.SelectionChanged += (sender, args) => selectionChangedItems.Add(args.SelectedItem);

                navView.SelectedItem = null;
                Verify.IsTrue(redirected, "The IsChildSelected callback should have run while clearing the selection.");
            });
            DrainLowPriorityDispatcherWork(navView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(leafD, navView.SelectedItem, "The callback's selection should win.");
                Verify.IsTrue(rootContainer.IsChildSelected, "Root must keep IsChildSelected for the new selection.");
                Verify.IsTrue(middleContainer.IsChildSelected, "Middle must keep IsChildSelected for the new selection.");
                Verify.AreEqual(1, selectionChangedItems.Count, "Only the callback's selection should raise SelectionChanged.");
            });
            Verify.IsTrue(ItemHasSelectionIndicator(navView, "Middle"), "Selection indicator should be on the collapsed middle item.");

            // Collapsing the root relocates the indicator from its IsChildSelected flag.
            RunOnUIThread.Execute(() =>
            {
                rootContainer.IsExpanded = false;
            });
            DrainLowPriorityDispatcherWork(navView);
            Verify.IsTrue(ItemHasSelectionIndicator(navView, "Root"), "Selection indicator should move to the collapsed root.");
        }

        [TestMethod]
        public void VerifyClearingSelectedItemChainWhenIsChildSelectedCallbackRedirectsNewSelection()
        {
            // Review finding F5: selecting a root item clears the previous child's ancestors; when the top ancestor's
            // callback redirects to another root item, the deeper ancestors must still be cleared.
            var leafC = NewCategory("Leaf C");
            var middle = NewCategory("Middle", leafC, NewCategory("Leaf D"));
            var root = NewCategory("Root", middle);
            var other = NewCategory("Other");
            var otherRedirect = NewCategory("Other 2");
            var navView = SetupDataBoundNavigationView(new ObservableCollection<Category> { root, other, otherRedirect });
            NavigationViewItem rootContainer = null;
            NavigationViewItem middleContainer = null;

            RunOnUIThread.Execute(() =>
            {
                rootContainer = (NavigationViewItem)navView.ContainerFromMenuItem(root);
                rootContainer.IsExpanded = true;
            });
            DrainLowPriorityDispatcherWork(navView);

            RunOnUIThread.Execute(() =>
            {
                middleContainer = (NavigationViewItem)navView.ContainerFromMenuItem(middle);
                Verify.IsNotNull(middleContainer);
                navView.SelectedItem = leafC;
            });
            DrainLowPriorityDispatcherWork(navView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(rootContainer.IsChildSelected, "Precondition: root IsChildSelected");
                Verify.IsTrue(middleContainer.IsChildSelected, "Precondition: middle IsChildSelected");

                bool redirected = false;
                rootContainer.RegisterPropertyChangedCallback(NavigationViewItem.IsChildSelectedProperty, (sender, dp) =>
                {
                    if (!redirected && !rootContainer.IsChildSelected)
                    {
                        redirected = true;
                        navView.SelectedItem = otherRedirect;
                    }
                });

                navView.SelectedItem = other;
                Verify.IsTrue(redirected, "The IsChildSelected callback should have run while selecting Other.");
            });
            DrainLowPriorityDispatcherWork(navView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(otherRedirect, navView.SelectedItem, "The callback's selection should win.");
                Verify.IsFalse(rootContainer.IsChildSelected, "Root IsChildSelected should be cleared.");
                Verify.IsFalse(middleContainer.IsChildSelected, "Middle IsChildSelected should be cleared.");
            });
        }

        [TestMethod]
        public void VerifyClearingSelectedItemBySelectingItemOutsideMenuClearsDataBoundChildSelection()
        {
            // Review finding F4: the issue's app also sets SelectedItem to objects that aren't in the menu.
            var (navView, parentItem, childItem, otherItem) = SetupDataBoundHierarchyNavigationView();
            NavigationViewItem parentContainer = null;
            var outsideItem = NewCategory("Outside");

            RunOnUIThread.Execute(() =>
            {
                parentContainer = (NavigationViewItem)navView.ContainerFromMenuItem(parentItem);
                navView.SelectedItem = childItem;
            });
            DrainLowPriorityDispatcherWork(navView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(parentContainer.IsChildSelected, "Precondition: parent IsChildSelected");
            });
            Verify.IsTrue(ItemHasSelectionIndicator(navView, "Parent"), "Precondition: selection indicator on Parent");

            RunOnUIThread.Execute(() =>
            {
                navView.SelectedItem = outsideItem;
            });
            DrainLowPriorityDispatcherWork(navView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(outsideItem, navView.SelectedItem);
                Verify.IsFalse(parentContainer.IsChildSelected, "Parent IsChildSelected should be cleared when an item outside the menu is selected.");
            });
            WaitForNoSelectionIndicator(navView, "Parent", "No selection indicator should be lit on Parent.");

            RunOnUIThread.Execute(() =>
            {
                parentContainer.IsExpanded = true;
            });
            DrainLowPriorityDispatcherWork(navView);
            Verify.IsFalse(ItemHasSelectionIndicator(navView, "Child"), "No selection indicator should be lit on Child after expanding.");
            Verify.IsFalse(ItemHasSelectionIndicator(navView, "Parent"), "No selection indicator should be lit on Parent after expanding.");
        }

        [TestMethod]
        public void VerifyClearingSelectedItemKeepsSelectionMadeFromIsChildSelectedCallback()
        {
            var (navView, parentItem, childItem, otherItem) = SetupDataBoundHierarchyNavigationView();
            NavigationViewItem parentContainer = null;
            var selectionChangedItems = new List<object>();

            RunOnUIThread.Execute(() =>
            {
                parentContainer = (NavigationViewItem)navView.ContainerFromMenuItem(parentItem);
                navView.SelectedItem = childItem;
            });
            DrainLowPriorityDispatcherWork(navView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(parentContainer.IsChildSelected, "Precondition: parent IsChildSelected");

                // Clearing the leftover child selection resets the parent's IsChildSelected, which runs app code.
                bool redirected = false;
                parentContainer.RegisterPropertyChangedCallback(NavigationViewItem.IsChildSelectedProperty, (sender, dp) =>
                {
                    if (!redirected && !parentContainer.IsChildSelected)
                    {
                        redirected = true;
                        navView.SelectedItem = otherItem;
                    }
                });
                navView.SelectionChanged += (sender, args) => selectionChangedItems.Add(args.SelectedItem);

                navView.SelectedItem = null;
                Verify.IsTrue(redirected, "The IsChildSelected callback should have run while clearing the selection.");
            });
            DrainLowPriorityDispatcherWork(navView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(otherItem, navView.SelectedItem, "The callback's selection should win.");
                Verify.IsFalse(parentContainer.IsChildSelected);
                Verify.AreEqual(1, selectionChangedItems.Count, "Only the callback's selection should raise SelectionChanged.");
                Verify.AreEqual(otherItem, selectionChangedItems[selectionChangedItems.Count - 1], "SelectionChanged should not end with the cleared selection.");
            });
            Verify.IsTrue(ItemHasSelectionIndicator(navView, "Other"), "Selection indicator should be on Other.");
            WaitForNoSelectionIndicator(navView, "Parent", "No selection indicator should be lit on Parent after the indicator animation.");
        }

        // Runs app code from the collection's indexer, which is what the SelectionModel calls to read its selected item.
        private sealed class GetAtHookCollection : ObservableCollection<Category>, global::System.Collections.IList
        {
            public Action GetAtHook { get; set; }

            object global::System.Collections.IList.this[int index]
            {
                get
                {
                    var hook = GetAtHook;
                    GetAtHook = null;
                    hook?.Invoke();
                    return this[index];
                }
                set => this[index] = (Category)value;
            }
        }

        [TestMethod]
        public void VerifySelectingItemOutsideMenuKeepsSelectionMadeWhileReadingStaleSelection()
        {
            // Checking whether the SelectionModel still holds the new item reads it through the app's collection,
            // which can select another child. That selection's ancestors must keep IsChildSelected.
            var childA = NewCategory("Child A");
            var childB = NewCategory("Child B");
            var children = new GetAtHookCollection { childA, childB };
            var parentItem = new Category("Parent", "Parent", "Icon", children, true);
            var navView = SetupDataBoundNavigationView(new ObservableCollection<Category> { parentItem, NewCategory("Other") });
            var outsideItem = NewCategory("Outside");
            NavigationViewItem parentContainer = null;
            NavigationViewItem childBContainer = null;

            RunOnUIThread.Execute(() =>
            {
                parentContainer = (NavigationViewItem)navView.ContainerFromMenuItem(parentItem);
                // Selected before its container exists, so the SelectionModel keeps Child A's path when it is expanded.
                navView.SelectedItem = childA;
            });
            DrainLowPriorityDispatcherWork(navView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(parentContainer.IsChildSelected, "Precondition: parent IsChildSelected");
                parentContainer.IsExpanded = true;
            });
            DrainLowPriorityDispatcherWork(navView);

            RunOnUIThread.Execute(() =>
            {
                childBContainer = (NavigationViewItem)navView.ContainerFromMenuItem(childB);
                Verify.IsNotNull(childBContainer, "Precondition: Child B is realized");

                bool redirected = false;
                children.GetAtHook = () =>
                {
                    redirected = true;
                    navView.SelectedItem = childB;
                };
                navView.SelectedItem = outsideItem;
                children.GetAtHook = null;
                Verify.IsTrue(redirected, "The collection's indexer should have run while selecting the outside item.");
            });
            DrainLowPriorityDispatcherWork(navView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(childB, navView.SelectedItem, "The selection made from the indexer should win.");
                Verify.IsTrue(childBContainer.IsSelected, "Child B should be selected.");
                Verify.IsTrue(parentContainer.IsChildSelected, "Parent IsChildSelected should be kept for the new selection.");
                parentContainer.IsExpanded = false;
            });
            DrainLowPriorityDispatcherWork(navView);
            Verify.IsTrue(ItemHasSelectionIndicator(navView, "Parent"), "Selection indicator should be on the collapsed Parent.");
        }

        [TestMethod]
        public void VerifyPreparedContainerMatchesSelectionRedirectedByItemsSourceReads()
        {
            // Preparing C's container reads the selected item through the app's collection. The first read selects C and the next
            // read selects B, so C must not end up selected from a result that a read made outdated.
            var itemA = NewCategory("A");
            var itemB = NewCategory("B");
            var itemC = NewCategory("C");
            var items = new GetAtHookCollection { itemA, itemB };
            NavigationView navView = null;

            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView {
                    // In Top the repeater reads its own list, so the hook runs when the SelectionModel reads the selected item.
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                    IsSettingsVisible = false,
                    Width = 800,
                    Height = 460,
                    MenuItemsSource = items,
                    // Without a SelectionIndicator no selection animation starts from inside the measure pass.
                    MenuItemTemplate = (DataTemplate)XamlReader.Load(@"
<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
  <NavigationViewItem Content='{Binding Content}'>
    <NavigationViewItem.Template>
      <ControlTemplate TargetType='NavigationViewItem'>
        <ContentPresenter/>
      </ControlTemplate>
    </NavigationViewItem.Template>
  </NavigationViewItem>
</DataTemplate>")
                };
                Content = navView;
                Content.UpdateLayout();
                navView.SelectedItem = itemA;
            });
            DrainLowPriorityDispatcherWork(navView);

            RunOnUIThread.Execute(() =>
            {
                int redirects = 0;
                void RedirectOncePrepared()
                {
                    if (redirects < 2 && navView.ContainerFromMenuItem(itemC) != null)
                    {
                        redirects++;
                        navView.SelectedItem = redirects == 1 ? itemC : itemB;
                    }
                    items.GetAtHook = RedirectOncePrepared;
                }

                items.Add(itemC);
                items.GetAtHook = RedirectOncePrepared;
                navView.UpdateLayout();
                items.GetAtHook = null;

                Verify.IsTrue(redirects > 0, "Precondition: a read made while preparing C's container changed the selection.");
                foreach (var item in items)
                {
                    var container = navView.ContainerFromMenuItem(item) as NavigationViewItem;
                    Verify.AreEqual(item == navView.SelectedItem, container?.IsSelected, $"IsSelected of {item.Content}, SelectedItem is {(navView.SelectedItem as Category)?.Content}.");
                }

                // The container's IsSelected handler must be attached in any case.
                if (navView.ContainerFromMenuItem(itemC) is NavigationViewItem containerC)
                {
                    containerC.IsSelected = !containerC.IsSelected;
                    Verify.AreEqual(containerC.IsSelected ? itemC : null, navView.SelectedItem, "Changing C's IsSelected should update SelectedItem.");
                }
            });
        }

        [TestMethod]
        public void VerifySelectingBoxedValueItemFromTopOverflowKeepsSelection()
        {
            // A C# List<int> item is a new boxed object on every read. Selecting one from the Top overflow sets SelectedItem
            // before its container is realized in the primary list, which must not discard its SelectionModel path.
            var items = new List<int> { 1111111, 2222222, 3333333, 4444444, 5555555, 6666666 };
            const int target = 6666666;
            NavigationView navView = null;
            Button overflowButton = null;

            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                    IsSettingsVisible = false,
                    IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                    Width = 300,
                    Height = 600,
                    Content = new Grid { Height = 600 },
                    MenuItemsSource = items,
                };
                Content = navView;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                overflowButton = (Button)VisualTreeUtils.FindVisualChildByName(navView, "TopNavOverflowButton");
                Verify.AreEqual(Visibility.Visible, overflowButton.Visibility, "Precondition: items overflow");
                (FrameworkElementAutomationPeer.CreatePeerForElement(overflowButton)
                    .GetPattern(PatternInterface.Invoke) as IInvokeProvider).Invoke();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var overflowRepeater = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(
                    ((Flyout)overflowButton.Flyout).Content, "TopNavMenuItemsOverflowHost");
                NavigationViewItem targetContainer = null;
                for (int i = 0; i < overflowRepeater.ItemsSourceView.Count; i++)
                {
                    if (Equals(overflowRepeater.ItemsSourceView.GetAt(i), target))
                    {
                        targetContainer = overflowRepeater.TryGetElement(i) as NavigationViewItem;
                    }
                }
                Verify.IsNotNull(targetContainer, "Precondition: the target is in the open overflow");
                targetContainer.IsSelected = true;
            });
            DrainLowPriorityDispatcherWork(navView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(target, navView.SelectedItem);
                Verify.IsFalse(overflowButton.Flyout.IsOpen, "The overflow flyout should close.");
            });

            Rectangle indicator = null;
            var timeout = DateTime.Now + TimeSpan.FromSeconds(5);
            bool isIndicatorLit = false;
            while (!isIndicatorLit && DateTime.Now < timeout)
            {
                RunOnUIThread.Execute(() =>
                {
                    var primaryRepeater = (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost");
                    for (int i = 0; i < primaryRepeater.ItemsSourceView.Count; i++)
                    {
                        if (Equals(primaryRepeater.ItemsSourceView.GetAt(i), target) && primaryRepeater.TryGetElement(i) is NavigationViewItem container)
                        {
                            indicator = (Rectangle)VisualTreeUtils.FindVisualChildByName(container, "SelectionIndicator");
                        }
                    }
                    isIndicatorLit = indicator != null && indicator.Opacity > 0;
                });
                if (!isIndicatorLit)
                {
                    Thread.Sleep(100);
                    IdleSynchronizer.Wait();
                }
            }
            Verify.IsNotNull(indicator, "The target should be moved to the primary list.");
            Verify.IsTrue(isIndicatorLit, "Selection indicator should be on the promoted target.");
        }

        [TestMethod]
        public void VerifySelectingLaterDuplicateBoxedValueFromTopOverflowWhenFirstIsInPrimary()
        {
            VerifySelectingLaterDuplicateBoxedValueFromTopOverflow("FirstDuplicateInPrimary");
        }

        [TestMethod]
        public void VerifySelectingLaterDuplicateBoxedValueFromTopOverflowWhenBothAreInOverflow()
        {
            VerifySelectingLaterDuplicateBoxedValueFromTopOverflow("BothDuplicatesInOverflow");
        }

        [TestMethod]
        public void VerifySettingSelectedItemToDuplicateBoxedValueSelectedInTopOverflow()
        {
            VerifySelectingLaterDuplicateBoxedValueFromTopOverflow("SelectedItemSetAfterOverflowSelection");
        }

        // A C# List<int> item is a new boxed object on every read, and IndexOf returns the first of equal values.
        // Selecting the later of two equal values from the Top overflow must not drop the selection.
        private void VerifySelectingLaterDuplicateBoxedValueFromTopOverflow(string scenario)
        {
            const int duplicate = 4242424;
            var items = scenario == "FirstDuplicateInPrimary"
                ? new List<int> { duplicate, 1111111, 2222222, 3333333, 4444444, 5555555, duplicate }
                : new List<int> { 1111111, 2222222, 3333333, 4444444, 5555555, duplicate, duplicate };
            NavigationView navView = null;
            Button overflowButton = null;

            Func<ItemsRepeater, string> describeRepeater = (repeater) =>
            {
                var description = new List<string>();
                if (repeater == null)
                {
                    return "(no repeater)";
                }
                for (int i = 0; i < repeater.ItemsSourceView.Count; i++)
                {
                    var container = repeater.TryGetElement(i) as NavigationViewItem;
                    description.Add(string.Format("{0}{1}", repeater.ItemsSourceView.GetAt(i),
                        container == null ? "(no container)" : (container.IsSelected ? "(selected)" : "")));
                }
                return string.Join(", ", description);
            };
            Func<ItemsRepeater> getPrimaryRepeater = () => (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(navView, "TopNavMenuItemsHost");
            Func<ItemsRepeater> getOverflowRepeater = () => (ItemsRepeater)VisualTreeUtils.FindVisualChildByName(
                ((Flyout)overflowButton.Flyout).Content, "TopNavMenuItemsOverflowHost");

            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Top,
                    IsSettingsVisible = false,
                    IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                    Width = 300,
                    Height = 600,
                    Content = new Grid { Height = 600 },
                    MenuItemsSource = items,
                };
                Content = navView;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                overflowButton = (Button)VisualTreeUtils.FindVisualChildByName(navView, "TopNavOverflowButton");
                Verify.AreEqual(Visibility.Visible, overflowButton.Visibility, "Precondition: items overflow");
                var primaryItems = getPrimaryRepeater().ItemsSourceView;
                int duplicatesInPrimary = 0;
                for (int i = 0; i < primaryItems.Count; i++)
                {
                    duplicatesInPrimary += Equals(primaryItems.GetAt(i), duplicate) ? 1 : 0;
                }
                Verify.AreEqual(scenario == "FirstDuplicateInPrimary" ? 1 : 0, duplicatesInPrimary,
                    "Precondition: the expected number of duplicates is in the primary list");
                (FrameworkElementAutomationPeer.CreatePeerForElement(overflowButton)
                    .GetPattern(PatternInterface.Invoke) as IInvokeProvider).Invoke();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var overflowRepeater = getOverflowRepeater();
                Log.Comment("Overflow before selection: " + describeRepeater(overflowRepeater));
                NavigationViewItem laterDuplicateContainer = null;
                for (int i = 0; i < overflowRepeater.ItemsSourceView.Count; i++)
                {
                    if (Equals(overflowRepeater.ItemsSourceView.GetAt(i), duplicate))
                    {
                        laterDuplicateContainer = overflowRepeater.TryGetElement(i) as NavigationViewItem;
                    }
                }
                Verify.IsNotNull(laterDuplicateContainer, "Precondition: the later duplicate is in the open overflow");
                laterDuplicateContainer.IsSelected = true;
            });
            DrainLowPriorityDispatcherWork(navView);

            if (scenario == "SelectedItemSetAfterOverflowSelection")
            {
                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("SelectedItem after the overflow selection: " + (navView.SelectedItem ?? "null"));
                    // What an app does from ItemInvoked: select a new box of the invoked value, which has no container.
                    navView.SelectedItem = duplicate;
                });
                DrainLowPriorityDispatcherWork(navView);
            }

            Rectangle indicator = null;
            var timeout = DateTime.Now + TimeSpan.FromSeconds(5);
            bool isIndicatorLit = false;
            while (!isIndicatorLit && DateTime.Now < timeout)
            {
                RunOnUIThread.Execute(() =>
                {
                    var primaryRepeater = getPrimaryRepeater();
                    for (int i = 0; i < primaryRepeater.ItemsSourceView.Count && !isIndicatorLit; i++)
                    {
                        if (Equals(primaryRepeater.ItemsSourceView.GetAt(i), duplicate) && primaryRepeater.TryGetElement(i) is NavigationViewItem container)
                        {
                            indicator = (Rectangle)VisualTreeUtils.FindVisualChildByName(container, "SelectionIndicator");
                            isIndicatorLit = indicator != null && indicator.Opacity > 0;
                        }
                    }
                });
                if (!isIndicatorLit)
                {
                    Thread.Sleep(100);
                    IdleSynchronizer.Wait();
                }
            }

            RunOnUIThread.Execute(() =>
            {
                // The existing promotion code finds items by value (first match), so which duplicate ends up selected, and
                // whether the flyout closes when the first duplicate is already in the primary list, is only logged.
                Log.Comment("Primary: " + describeRepeater(getPrimaryRepeater()));
                Log.Comment("Overflow: " + describeRepeater(getOverflowRepeater()));
                Log.Comment("SelectedItem: " + (navView.SelectedItem ?? "null") + ", overflow flyout open: " + overflowButton.Flyout.IsOpen);
                Verify.AreEqual(duplicate, navView.SelectedItem);
            });
            Verify.IsNotNull(indicator, "A duplicate should be in the primary list.");
            Verify.IsTrue(isIndicatorLit, "Selection indicator should be on a duplicate in the primary list.");
        }

        private void VerifyClearingSelectedItemClearsSelection(string scenario)
        {
            var (navView, parentItem, childItem, otherItem) = SetupDataBoundHierarchyNavigationView();
            NavigationViewItem parentContainer = null;

            RunOnUIThread.Execute(() =>
            {
                parentContainer = (NavigationViewItem)navView.ContainerFromMenuItem(parentItem);
                Verify.IsNotNull(parentContainer);

                if (scenario == "RootItem")
                {
                    navView.SelectedItem = otherItem;
                }
                else if (scenario == "CollapsedChild")
                {
                    navView.SelectedItem = childItem;
                }
                else
                {
                    // The issue's app selects a child from Expanding while the parent is being invoked.
                    bool redirected = false;
                    navView.Expanding += (sender, args) =>
                    {
                        if (!redirected && args.ExpandingItem == parentItem)
                        {
                            redirected = true;
                            navView.SelectedItem = childItem;
                        }
                    };
                    var provider = FrameworkElementAutomationPeer.CreatePeerForElement(parentContainer) as IInvokeProvider;
                    Verify.IsNotNull(provider);
                    provider.Invoke();
                    Verify.IsTrue(redirected, "Expanding should have been raised for the invoked parent.");
                }
            });
            DrainLowPriorityDispatcherWork(navView);

            string expectedLitItem = scenario == "RootItem" ? "Other" : scenario == "CollapsedChild" ? "Parent" : "Child";
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(scenario == "RootItem" ? otherItem : childItem, navView.SelectedItem);
                Verify.AreEqual(scenario != "RootItem", parentContainer.IsChildSelected, "Precondition: parent IsChildSelected");
                if (scenario == "ChildSelectedWhileExpanding")
                {
                    Verify.IsTrue(parentContainer.IsExpanded, "Precondition: parent expanded");
                    var childContainer = navView.ContainerFromMenuItem(childItem) as NavigationViewItem;
                    Log.Comment($"Child container realized={childContainer != null}, IsSelected={childContainer?.IsSelected}");
                }
            });
            Verify.IsTrue(ItemHasSelectionIndicator(navView, expectedLitItem), $"Precondition: selection indicator on {expectedLitItem}");

            RunOnUIThread.Execute(() =>
            {
                navView.SelectedItem = null;
            });
            DrainLowPriorityDispatcherWork(navView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(navView.SelectedItem);
                Verify.IsFalse(parentContainer.IsChildSelected, "Parent IsChildSelected should be cleared with the selection.");
            });
            foreach (var content in new[] { "Parent", "Child", "Other" })
            {
                Verify.IsFalse(ItemHasSelectionIndicator(navView, content), $"No selection indicator should be lit on {content} after SelectedItem = null.");
            }

            // Toggling the parent must not bring back an indicator for the cleared selection.
            RunOnUIThread.Execute(() =>
            {
                parentContainer.IsExpanded = !parentContainer.IsExpanded;
            });
            DrainLowPriorityDispatcherWork(navView);
            foreach (var content in new[] { "Parent", "Child", "Other" })
            {
                Verify.IsFalse(ItemHasSelectionIndicator(navView, content), $"No selection indicator should be lit on {content} after toggling the parent.");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that realizing a selected child container after Low-priority SelectionChanged fallback has already completed moves the selection indicator to the child without raising a duplicate SelectionChanged event.")]
        public void VerifyExpandingCollapsedParentAfterDeferredSelectionMovesIndicatorToChild()
        {
            var (navView, parentItem, childItem, _) = SetupDataBoundHierarchyNavigationView();
            NavigationViewItem parentContainer = null;
            int selectionChangedCount = 0;

            RunOnUIThread.Execute(() =>
            {
                parentContainer = (NavigationViewItem)navView.ContainerFromMenuItem(parentItem);
                Verify.IsNotNull(parentContainer);
                Verify.IsFalse(parentContainer.IsExpanded, "Precondition: parent starts collapsed.");
                Verify.IsNull(navView.ContainerFromMenuItem(childItem), "Precondition: child starts unrealized.");

                navView.SelectionChanged += (sender, args) => selectionChangedCount++;
                navView.SelectedItem = childItem;
                Verify.AreEqual(0, selectionChangedCount, "Selecting an unrealized collapsed child should defer SelectionChanged.");
            });
            // Let the Low-priority deferred SelectionChanged fallback complete while the parent is collapsed.
            DrainLowPriorityDispatcherWork(navView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(childItem, navView.SelectedItem);
                Verify.AreEqual(1, selectionChangedCount, "Deferred SelectionChanged should fire once for the collapsed child.");
            });
            Verify.IsTrue(ItemHasSelectionIndicator(navView, "Parent"), "Selection indicator should be on the collapsed parent after deferred fallback.");

            // Expand and collapse once so StackLayout's ElementManager tracks the child container, then wait for the
            // child's indicator to clear while collapsed before resetting MenuItemsSource so a recycled container
            // cannot carry an already-lit indicator into the final expansion.
            RunOnUIThread.Execute(() =>
            {
                parentContainer.IsExpanded = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                parentContainer.IsExpanded = false;
            });
            IdleSynchronizer.Wait();
            WaitForNoSelectionIndicator(navView, "Child", "Child selection indicator should clear after collapsing parent.");
            Verify.IsTrue(ItemHasSelectionIndicator(navView, "Parent"), "Selection indicator should return to the collapsed parent.");

            RunOnUIThread.Execute(() =>
            {
                parentItem.Children = new ObservableCollection<Category> { childItem };
                parentContainer.MenuItemsSource = parentItem.Children;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(navView.ContainerFromMenuItem(childItem), "Child container should be unrealized before final expand.");
            });
            Verify.IsTrue(ItemHasSelectionIndicator(navView, "Parent"), "Selection indicator should remain on the collapsed parent before final expand.");

            // Now expand with m_isSelectionChangedPending == false and no realized child container:
            // ShowHideChildrenItemsRepeater cannot light the child, so only OnSelectedItemLayoutUpdated can move the indicator.
            RunOnUIThread.Execute(() =>
            {
                parentContainer.IsExpanded = true;
            });
            DrainLowPriorityDispatcherWork(navView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(childItem, navView.SelectedItem);
                Verify.AreEqual(1, selectionChangedCount, "Realizing the selected child after deferred SelectionChanged must not raise a duplicate SelectionChanged.");
                Verify.IsNotNull(navView.ContainerFromMenuItem(childItem), "Child container should be realized after expand.");
            });
            Verify.IsTrue(ItemHasSelectionIndicator(navView, "Child"), "Selection indicator should move onto the newly realized child.");
            WaitForNoSelectionIndicator(navView, "Parent", "Parent selection indicator should clear once the child indicator animation finishes.");
        }

        // IdleSynchronizer does not wait for Low priority work such as NavigationView's deferred SelectionChanged.
        static void DrainLowPriorityDispatcherWork(NavigationView navView)
        {
            IdleSynchronizer.Wait();
            var drained = new ManualResetEvent(false);
            RunOnUIThread.Execute(() =>
            {
                navView.DispatcherQueue.TryEnqueue(Microsoft.UI.Dispatching.DispatcherQueuePriority.Low, () => drained.Set());
            });
            Verify.IsTrue(drained.WaitOne(TimeSpan.FromSeconds(5)), "Low priority dispatcher work should drain.");
            IdleSynchronizer.Wait();
        }

        static ItemsRepeater GetRepeater(DependencyObject parent)
        {
            static ItemsRepeater GetNavigationViewRepeaterHelper(DependencyObject root)
            {
                if (root is ItemsRepeater itemsRepeater &&
                    (itemsRepeater.Name == "MenuItemsHost" ||
                    itemsRepeater.Name == "NavigationViewItemMenuItemsHost"))
                {
                    return itemsRepeater;
                }

                for (int i = 0; i < VisualTreeHelper.GetChildrenCount(root); i++)
                {
                    var repeater = GetNavigationViewRepeaterHelper(VisualTreeHelper.GetChild(root, i));

                    if (repeater != null)
                    {
                        return repeater;
                    }
                }

                return null;
            }

            return GetNavigationViewRepeaterHelper(parent);
        }

        static bool ItemHasSelectionIndicator(NavigationView navView, string expectedContent)
        {
            static bool ItemHasSelectionIndicatorHelper(DependencyObject root, string expectedContent, NavigationViewItemBase lastSeenItem)
            {
                if (root is Rectangle possibleSelectionIndicator &&
                    possibleSelectionIndicator.Name == "SelectionIndicator" &&
                    possibleSelectionIndicator.Opacity > 0 &&
                    lastSeenItem.Content == expectedContent)
                {
                    return true;
                }
                else if (root is NavigationViewItemBase item)
                {
                    lastSeenItem = item;
                }

                for (int i = 0; i < VisualTreeHelper.GetChildrenCount(root); i++)
                {
                    var hasSelectionIndicator = ItemHasSelectionIndicatorHelper(VisualTreeHelper.GetChild(root, i), expectedContent, lastSeenItem);

                    if (hasSelectionIndicator)
                    {
                        return true;
                    }
                }

                return false;
            }

            bool hasSelectionIndicator = false;

            RunOnUIThread.Execute(() =>
            {
                hasSelectionIndicator = ItemHasSelectionIndicatorHelper(navView, expectedContent, null);
            });

            return hasSelectionIndicator;
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that the content of an expanded NavigationView does not render outside the NavigationView while the pane-closing transition slides it (GitHub #10983).")]
        public void VerifyContentDoesNotRenderOutsideNavigationViewDuringPaneCloseTransition()
        {
            VerifyContentIsClippedHorizontallyDuringPaneCloseTransition(FlowDirection.LeftToRight);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that the content of an expanded right-to-left NavigationView does not render outside the NavigationView while the pane-closing transition slides it (GitHub #10983).")]
        public void VerifyContentDoesNotRenderOutsideRightToLeftNavigationViewDuringPaneCloseTransition()
        {
            VerifyContentIsClippedHorizontallyDuringPaneCloseTransition(FlowDirection.RightToLeft);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that the content of an expanded NavigationView resizes with the pane while it opens and closes, instead of snapping to its final width and sliding (GitHub #5561).")]
        public void VerifyContentResizesWithPaneDuringExpandedPaneTransitions()
        {
            VerifyContentResizesWithPaneDuringExpandedPaneTransitions(FlowDirection.LeftToRight);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that the content of an expanded right-to-left NavigationView resizes with the pane while it opens and closes, instead of snapping to its final width and sliding (GitHub #5561).")]
        public void VerifyContentResizesWithPaneDuringRightToLeftExpandedPaneTransitions()
        {
            VerifyContentResizesWithPaneDuringExpandedPaneTransitions(FlowDirection.RightToLeft);
        }

        private void VerifyContentResizesWithPaneDuringExpandedPaneTransitions(FlowDirection flowDirection)
        {
            if (!new UISettings().AnimationsEnabled)
            {
                Log.Result(TestResult.Skipped, "SplitView pane transitions only run when animations are enabled.");
                return;
            }

            var splitView = SetupClosedExpandedNavigationView(flowDirection, out _, out Grid host);
            NavigationView navView = null;
            FrameworkElement contentRoot = null;
            RunOnUIThread.Execute(() =>
            {
                navView = (NavigationView)host.Children[0];
                contentRoot = (FrameworkElement)VisualTreeUtils.FindVisualChildByName(splitView, "ContentRoot");
            });

            foreach (bool open in new[] { true, false })
            {
                double startWidth = 0.0;
                double finalWidth = 0.0;
                RunOnUIThread.Execute(() => startWidth = contentRoot.ActualWidth);
                var samples = SampleContentDuringPaneTransition(navView, splitView, contentRoot, open, flowDirection);
                RunOnUIThread.Execute(() => finalWidth = contentRoot.ActualWidth);

                Log.Comment($"IsPaneOpen={open}: width {startWidth} -> {finalWidth}, frames={samples.Count}, first frame width={(samples.Count > 0 ? samples[0].width : double.NaN)} at {(samples.Count > 0 ? samples[0].elapsedMs : double.NaN)} ms");
                Verify.IsGreaterThan(Math.Abs(finalWidth - startWidth), 100.0, "Precondition: the pane transition changes the content width");
                Verify.IsGreaterThan(samples.Count, 0, "Precondition: frames were rendered during the transition");
                // The transition's animations start on its first frame and last 200 ms; on a busy test machine the next frame may only come after they end.
                if (samples.Count < 2 || samples[1].elapsedMs - samples[0].elapsedMs >= 100.0)
                {
                    Log.Result(TestResult.Skipped, "The second frame came more than 100 ms after the transition's first frame, so the resize can't be checked.");
                    return;
                }
                double narrowest = Math.Min(startWidth, finalWidth) + 1.0;
                double widest = Math.Max(startWidth, finalWidth) - 1.0;
                Verify.IsTrue(samples.Exists(s => s.width > narrowest && s.width < widest), "The content passes through widths between its start and final widths instead of snapping at the start or the end of the transition");
                foreach (var sample in samples)
                {
                    Verify.IsLessThan(Math.Abs(sample.farEdgeOffset), 1.0, $"The content's far edge stays on the SplitView's edge (width={sample.width}, offset={sample.farEdgeOffset})");
                }
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that NavigationView's clip for the pane transition (GitHub #10983) is horizontal only: content (e.g. focus visuals) past the top/bottom edge is not clipped.")]
        public void VerifyNavigationViewDoesNotClipContentVerticallyAtSplitViewEdges()
        {
            var splitView = SetupClosedExpandedNavigationView(FlowDirection.LeftToRight, out Grid contentMarker, out Grid host);

            RunOnUIThread.Execute(() =>
            {
                var (insideHit, outsideHit) = HitTestAcrossSplitViewEdgeWithContentOffset(splitView, 0.0, 50.0, contentMarker, host);
                Verify.IsTrue(insideHit, "Control: the content is hit just inside the bottom edge");
                Verify.IsTrue(outsideHit, "Content past the bottom edge must not be clipped (the clip is horizontal only)");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that NavigationView keeps its own #10983 clip in sync with RootSplitView when the NavigationView grows and shrinks.")]
        public void VerifyNavigationViewClipFollowsRootSplitViewResize()
        {
            var splitView = SetupClosedExpandedNavigationView(FlowDirection.LeftToRight, out Grid contentMarker, out Grid host);
            NavigationView navView = null;
            Geometry ownedClip = null;

            RunOnUIThread.Execute(() =>
            {
                navView = (NavigationView)host.Children[0];
                ownedClip = splitView.Clip;
                Verify.IsNotNull(ownedClip, "Precondition: NavigationView clips RootSplitView");
            });

            foreach (double newWidth in new[] { 520.0, 380.0 })
            {
                RunOnUIThread.Execute(() =>
                {
                    navView.Width = newWidth;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment($"NavigationView width {newWidth}");
                    Verify.AreEqual(newWidth, splitView.ActualWidth, "Precondition: RootSplitView was resized");
                    Verify.AreSame(ownedClip, splitView.Clip, "NavigationView keeps (and updates) its own clip instead of replacing it");

                    var (insideHit, outsideHit) = HitTestAcrossSplitViewEdgeWithContentOffset(splitView, splitView.TemplateSettings.OpenPaneLengthMinusCompactLength, 0.0, contentMarker, host);
                    Verify.IsTrue(insideHit, "Content just inside the new right edge must be visible (clip grew with the SplitView)");
                    Verify.IsFalse(outsideHit, "Content past the new right edge must be clipped (clip shrank with the SplitView)");
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that NavigationView's #10983 clip does not replace a binding on RootSplitView.Clip whose value is null.")]
        public void VerifyNavigationViewDoesNotReplaceBoundRootSplitViewClip()
        {
            NavigationView navView = null;
            SplitView splitView = null;
            Border clipSource = null;
            RectangleGeometry providedClip = null;
            RunOnUIThread.Execute(() =>
            {
                navView = new NavigationView()
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Left,
                    Width = 500.0,
                    Height = 300.0,
                    HorizontalAlignment = HorizontalAlignment.Left,
                    VerticalAlignment = VerticalAlignment.Top,
                    Content = new Grid(),
                };
                Content = navView;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                splitView = (SplitView)VisualTreeUtils.FindVisualChildByName(navView, "RootSplitView");
                Verify.IsNotNull(splitView.Clip, "Precondition: by default NavigationView clips RootSplitView");

                // Like a custom template with Clip="{Binding ..., Mode=OneWay}" whose source starts out null.
                clipSource = new Border();
                splitView.SetBinding(UIElement.ClipProperty, new global::Microsoft.UI.Xaml.Data.Binding()
                {
                    Source = clipSource,
                    Path = new PropertyPath("Tag"),
                    Mode = global::Microsoft.UI.Xaml.Data.BindingMode.OneWay,
                });
                Verify.IsNull(splitView.Clip, "Precondition: the bound value is null");

                navView.Width = 600.0;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(600.0, splitView.ActualWidth, "Precondition: RootSplitView was resized (SizeChanged raised)");
                Verify.IsNull(splitView.Clip, "NavigationView must not install its clip over a bound RootSplitView.Clip");
                Verify.IsNotNull(splitView.GetBindingExpression(UIElement.ClipProperty), "The binding on RootSplitView.Clip must survive");

                providedClip = new RectangleGeometry() { Rect = new global::Windows.Foundation.Rect(0, 0, 10, 10) };
                clipSource.Tag = providedClip;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreSame(providedClip, splitView.Clip, "The bound clip takes effect");
            });
        }

        private void VerifyContentIsClippedHorizontallyDuringPaneCloseTransition(FlowDirection flowDirection)
        {
            var splitView = SetupClosedExpandedNavigationView(flowDirection, out Grid contentMarker, out Grid host);

            RunOnUIThread.Execute(() =>
            {
                // Offset the content the way a retemplated or generic.xaml SplitView's pane transition slides it (ContentTransform).
                var (insideHit, outsideHit) = HitTestAcrossSplitViewEdgeWithContentOffset(splitView, splitView.TemplateSettings.OpenPaneLengthMinusCompactLength, 0.0, contentMarker, host);
                Verify.IsTrue(insideHit, "Control: the content is hit just inside the SplitView edge");
                Verify.IsFalse(outsideHit, "The sliding content must be clipped to the SplitView bounds (#10983)");
            });
        }

        // Expanded NavigationView (CompactInline RootSplitView), 420 wide, with free space on both sides, pane open -> closed.
        private SplitView SetupClosedExpandedNavigationView(FlowDirection flowDirection, out Grid contentMarker, out Grid host)
        {
            NavigationView navView = null;
            Grid marker = null;
            Grid hostGrid = null;
            SplitView splitView = null;
            RunOnUIThread.Execute(() =>
            {
                marker = new Grid() { Background = new SolidColorBrush(Colors.Red) };
                navView = new NavigationView()
                {
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Left,
                    IsSettingsVisible = false,
                    FlowDirection = flowDirection,
                    Width = 420.0,
                    Height = 300.0,
                    Margin = new Thickness(300.0, 80.0, 0.0, 0.0),
                    HorizontalAlignment = HorizontalAlignment.Left,
                    VerticalAlignment = VerticalAlignment.Top,
                    Content = marker,
                };
                navView.MenuItems.Add(new NavigationViewItem() { Content = "Home", Icon = new SymbolIcon(Symbol.Home) });

                hostGrid = new Grid() { Background = new SolidColorBrush(Colors.Transparent), Width = 1000.0, Height = 460.0, HorizontalAlignment = HorizontalAlignment.Left, VerticalAlignment = VerticalAlignment.Top };
                hostGrid.Children.Add(navView);
                Content = hostGrid;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(NavigationViewDisplayMode.Expanded, navView.DisplayMode, "Expanded mode uses the CompactInline SplitView");
                Verify.IsTrue(navView.IsPaneOpen, "Pane starts open");

                navView.IsPaneOpen = false;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                splitView = (SplitView)VisualTreeUtils.FindVisualChildByName(navView, "RootSplitView");
                Verify.AreEqual(SplitViewDisplayMode.CompactInline, splitView.DisplayMode, "RootSplitView.DisplayMode");
                Verify.IsFalse(splitView.IsPaneOpen, "RootSplitView.IsPaneOpen");
            });

            contentMarker = marker;
            host = hostGrid;
            return splitView;
        }

        // Records ContentRoot's layout width, the distance of its far edge (right in LTR, left in RTL) from the
        // SplitView's far edge and the time since the toggle on every rendered frame, from IsPaneOpen = open until the
        // transition to the CompactInline target state completes.
        private static List<(double width, double farEdgeOffset, double elapsedMs)> SampleContentDuringPaneTransition(NavigationView navView, SplitView splitView, FrameworkElement contentRoot, bool open, FlowDirection flowDirection)
        {
            var samples = new List<(double width, double farEdgeOffset, double elapsedMs)>();
            var sinceToggle = new global::System.Diagnostics.Stopwatch();
            using var completed = new ManualResetEvent(false);
            VisualStateGroup displayModeStates = null;
            string targetState = open ? "OpenInlineLeft" : "ClosedCompactLeft";
            EventHandler<object> onRendering = (s, e) =>
            {
                var content = GetBoundsInRoot(contentRoot);
                var bounds = GetBoundsInRoot(splitView);
                samples.Add((contentRoot.ActualWidth, flowDirection == FlowDirection.RightToLeft ? content.Left - bounds.Left : content.Right - bounds.Right, sinceToggle.Elapsed.TotalMilliseconds));
            };
            VisualStateChangedEventHandler onStateChanged = (s, e) =>
            {
                if (e.NewState?.Name == targetState)
                {
                    completed.Set();
                }
            };

            RunOnUIThread.Execute(() =>
            {
                foreach (var group in VisualStateManager.GetVisualStateGroups((FrameworkElement)VisualTreeHelper.GetChild(splitView, 0)))
                {
                    if (group.Name == "DisplayModeStates")
                    {
                        displayModeStates = group;
                    }
                }
                Verify.IsNotNull(displayModeStates, "Precondition: SplitView template has DisplayModeStates");
            });

            bool transitionCompleted = false;
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    displayModeStates.CurrentStateChanged += onStateChanged;
                    Microsoft.UI.Xaml.Media.CompositionTarget.Rendering += onRendering;
                    sinceToggle.Start();
                    navView.IsPaneOpen = open;
                });
                transitionCompleted = completed.WaitOne(TimeSpan.FromSeconds(10));
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    Microsoft.UI.Xaml.Media.CompositionTarget.Rendering -= onRendering;
                    displayModeStates.CurrentStateChanged -= onStateChanged;
                });
            }
            Verify.IsTrue(transitionCompleted, "The pane transition completed");
            return samples;
        }

        // Offsets ContentRoot the way a SplitView pane transition does (ContentTransform) and hit-tests 10px inside and
        // 10px outside the SplitView edge that the content now crosses. Hit testing honors clips. Must run on the UI thread.
        private static (bool insideHit, bool outsideHit) HitTestAcrossSplitViewEdgeWithContentOffset(SplitView splitView, double translateX, double translateY, FrameworkElement contentMarker, UIElement hitTestRoot)
        {
            var contentRoot = (FrameworkElement)VisualTreeUtils.FindVisualChildByName(splitView, "ContentRoot");
            var contentTransform = (CompositeTransform)contentRoot.RenderTransform;
            Verify.AreEqual(0.0, contentTransform.TranslateX, "ContentTransform.TranslateX is at rest after the transition");
            Verify.AreEqual(0.0, contentTransform.TranslateY, "ContentTransform.TranslateY is at rest after the transition");

            var splitViewBounds = GetBoundsInRoot(splitView);
            var markerBoundsAtRest = GetBoundsInRoot(contentMarker);

            contentTransform.TranslateX = translateX;
            contentTransform.TranslateY = translateY;
            try
            {
                var markerBounds = GetBoundsInRoot(contentMarker);
                Log.Comment($"translate=({translateX}, {translateY}) splitView={splitViewBounds} content={markerBounds}");
                Verify.IsLessThan(Math.Abs(Math.Abs(markerBounds.X - markerBoundsAtRest.X) - Math.Abs(translateX)), 0.5, "Precondition: ContentTransform moves the content horizontally");
                Verify.IsLessThan(Math.Abs(Math.Abs(markerBounds.Y - markerBoundsAtRest.Y) - Math.Abs(translateY)), 0.5, "Precondition: ContentTransform moves the content vertically");

                double midX = splitViewBounds.X + splitViewBounds.Width / 2;
                double midY = splitViewBounds.Y + splitViewBounds.Height / 2;
                global::Windows.Foundation.Point inside;
                global::Windows.Foundation.Point outside;
                if (markerBounds.Right > splitViewBounds.Right + 20.0)
                {
                    inside = new global::Windows.Foundation.Point(splitViewBounds.Right - 10.0, midY);
                    outside = new global::Windows.Foundation.Point(splitViewBounds.Right + 10.0, midY);
                }
                else if (markerBounds.Left < splitViewBounds.Left - 20.0)
                {
                    inside = new global::Windows.Foundation.Point(splitViewBounds.Left + 10.0, midY);
                    outside = new global::Windows.Foundation.Point(splitViewBounds.Left - 10.0, midY);
                }
                else if (markerBounds.Bottom > splitViewBounds.Bottom + 20.0)
                {
                    double x = (Math.Max(markerBounds.Left, splitViewBounds.Left) + Math.Min(markerBounds.Right, splitViewBounds.Right)) / 2;
                    inside = new global::Windows.Foundation.Point(x, splitViewBounds.Bottom - 10.0);
                    outside = new global::Windows.Foundation.Point(x, splitViewBounds.Bottom + 10.0);
                }
                else
                {
                    Verify.Fail("Precondition: the offset content must extend at least 20px past a SplitView edge");
                    return (false, false);
                }

                Verify.IsTrue(IsHitByPoint(hitTestRoot, outside, hitTestRoot), "Precondition: the outside probe is within the hit-testable host (not cut off by the window)");
                return (IsHitByPoint(contentMarker, inside, hitTestRoot), IsHitByPoint(contentMarker, outside, hitTestRoot));
            }
            finally
            {
                contentTransform.TranslateX = 0.0;
                contentTransform.TranslateY = 0.0;
            }
        }

        private static global::Windows.Foundation.Rect GetBoundsInRoot(FrameworkElement element)
        {
            return element.TransformToVisual(null).TransformBounds(new global::Windows.Foundation.Rect(0, 0, element.ActualWidth, element.ActualHeight));
        }

        private static bool IsHitByPoint(UIElement element, global::Windows.Foundation.Point point, UIElement hitTestRoot)
        {
            foreach (var hit in VisualTreeHelper.FindElementsInHostCoordinates(point, hitTestRoot))
            {
                if (hit == element)
                {
                    return true;
                }
            }
            return false;
        }

        static void SelectItem(NavigationView navView, object item, ManualResetEvent selectionChangedEvent = null)
        {
            IdleSynchronizer.Wait();

            if (selectionChangedEvent != null)
            {
                selectionChangedEvent.Reset();
            }

            RunOnUIThread.Execute(() =>
            {
                navView.SelectedItem = item;
            });

            if (selectionChangedEvent != null)
            {
                selectionChangedEvent.WaitOne();
            }

            IdleSynchronizer.Wait();
        }

        private const string SelectionTipPrefix = "TiP NavigationViewSelectionTest: ";
        private readonly List<string> m_selectionTipOutcomes = new List<string>();

        private void OnSelectionTipLoggingMessage(object sender, Microsoft.UI.Private.Controls.MUXControlsTestHooksLoggingMessageEventArgs args)
        {
            int index = args.Message.IndexOf(SelectionTipPrefix);
            if (index >= 0)
            {
                lock (m_selectionTipOutcomes)
                {
                    m_selectionTipOutcomes.Add(args.Message.Substring(index + SelectionTipPrefix.Length).Trim());
                }
            }
        }

        // Runs uiAction with NavigationView logging on and returns the NavigationViewSelectionTest outcomes it traced, in order.
        private List<string> CaptureSelectionTipOutcomes(Action uiAction)
        {
            lock (m_selectionTipOutcomes)
            {
                m_selectionTipOutcomes.Clear();
            }

            using (new PrivateLoggingHelper("NavigationView", isLoggingInfoLevel: true, isLoggingVerboseLevel: false))
            {
                Microsoft.UI.Private.Controls.MUXControlsTestHooks.LoggingMessage += OnSelectionTipLoggingMessage;
                try
                {
                    RunOnUIThread.Execute(uiAction);
                    IdleSynchronizer.Wait();
                }
                finally
                {
                    Microsoft.UI.Private.Controls.MUXControlsTestHooks.LoggingMessage -= OnSelectionTipLoggingMessage;
                }
            }

            lock (m_selectionTipOutcomes)
            {
                var outcomes = new List<string>(m_selectionTipOutcomes);
                Log.Comment("NavigationViewSelectionTest outcomes: " + string.Join(" | ", outcomes));
                return outcomes;
            }
        }

        [TestMethod]
        public void VerifySelectionTipSucceedsForMenuSettingsAndClearedSelection()
        {
            var navView = SetupNavigationView(NavigationViewPaneDisplayMode.Left);

            var outcomes = CaptureSelectionTipOutcomes(() =>
            {
                navView.SelectedItem = navView.MenuItems[0];
                navView.SelectedItem = navView.MenuItems[1];
                navView.SelectedItem = navView.SettingsItem;
                navView.SelectedItem = null;
            });

            Verify.AreEqual(4, outcomes.Count, "One NavigationViewSelectionTest run per selection change");
            foreach (var outcome in outcomes)
            {
                Verify.AreEqual("Succeeded (scenario_completed)", outcome);
            }
        }

        [TestMethod]
        public void VerifySelectionTipSucceedsForChildOfCollapsedParent()
        {
            var navView = SetupNavigationViewHierarchy(NavigationViewPaneDisplayMode.Left);

            var outcomes = CaptureSelectionTipOutcomes(() =>
            {
                var parent = (NavigationViewItem)navView.MenuItems[0];
                Verify.IsFalse(parent.IsExpanded);
                navView.SelectedItem = parent.MenuItems[0];
                // The child, still not in the visual tree, is now the previous item.
                navView.SelectedItem = navView.MenuItems[1];
            });

            // The explicit child has no visual parent, so it is not judged as either the next or the previous item.
            Verify.AreEqual(2, outcomes.Count);
            Verify.AreEqual("Succeeded (scenario_completed)", outcomes[0]);
            Verify.AreEqual("Succeeded (scenario_completed)", outcomes[1]);
        }

        [TestMethod]
        public void VerifySelectionTipIgnoresSelectionRedirectedInSelectionChanged()
        {
            var navView = SetupNavigationView(NavigationViewPaneDisplayMode.Left);
            object first = null;
            object redirectTarget = null;

            RunOnUIThread.Execute(() =>
            {
                first = navView.MenuItems[0];
                redirectTarget = navView.MenuItems[1];
                navView.SelectionChanged += (sender, args) =>
                {
                    if (args.SelectedItem == first)
                    {
                        navView.SelectedItem = redirectTarget;
                    }
                };
            });

            var outcomes = CaptureSelectionTipOutcomes(() => navView.SelectedItem = first);

            // The redirect runs inside the first change, so it finishes first; the first change is then superseded.
            Verify.AreEqual(2, outcomes.Count);
            Verify.AreEqual("Succeeded (scenario_completed)", outcomes[0]);
            Verify.AreEqual("Ignored (superseded)", outcomes[1]);
            RunOnUIThread.Execute(() => Verify.AreEqual(redirectTarget, navView.SelectedItem));
        }

        [TestMethod]
        public void VerifySelectionTipIgnoresPreviousItemRemovedBySelectionChanged()
        {
            var navView = SetupNavigationView(NavigationViewPaneDisplayMode.Left);
            NavigationViewItem previous = null;
            NavigationViewItem next = null;

            RunOnUIThread.Execute(() =>
            {
                previous = (NavigationViewItem)navView.MenuItems[0];
                next = (NavigationViewItem)navView.MenuItems[1];
                navView.SelectedItem = previous;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                navView.SelectionChanged += (sender, args) =>
                {
                    if (args.SelectedItem == next && navView.MenuItems.Contains(previous))
                    {
                        // The app takes the previous item out of the menu and marks it for reuse elsewhere.
                        navView.MenuItems.Remove(previous);
                        previous.IsSelected = true;
                    }
                };
            });

            var outcomes = CaptureSelectionTipOutcomes(() => navView.SelectedItem = next);

            // The removed item no longer belongs to this NavigationView, so its IsSelected is not a failure.
            Verify.AreEqual(1, outcomes.Count);
            Verify.AreEqual("Succeeded (scenario_completed)", outcomes[0]);
            RunOnUIThread.Execute(() => Verify.AreEqual(next, navView.SelectedItem));
        }

        // A MenuItemsSource whose IndexOf or Count can select another item once, the way an app's items source might.
        private sealed class RedirectingItemsSource : IList<object>
        {
            private readonly List<object> m_items;
            public Action OnIndexOf { get; set; }
            public Action OnCount { get; set; }

            public RedirectingItemsSource(IEnumerable<object> items) { m_items = new List<object>(items); }

            public int IndexOf(object item)
            {
                var onIndexOf = OnIndexOf;
                OnIndexOf = null;
                onIndexOf?.Invoke();
                return m_items.IndexOf(item);
            }

            public int Count
            {
                get
                {
                    var onCount = OnCount;
                    OnCount = null;
                    onCount?.Invoke();
                    return m_items.Count;
                }
            }

            public object this[int index] { get => m_items[index]; set => m_items[index] = value; }
            public bool IsReadOnly => false;
            public void Add(object item) => m_items.Add(item);
            public void Clear() => m_items.Clear();
            public bool Contains(object item) => m_items.Contains(item);
            public void CopyTo(object[] array, int arrayIndex) => m_items.CopyTo(array, arrayIndex);
            public IEnumerator<object> GetEnumerator() => m_items.GetEnumerator();
            public void Insert(int index, object item) => m_items.Insert(index, item);
            public bool Remove(object item) => m_items.Remove(item);
            public void RemoveAt(int index) => m_items.RemoveAt(index);
            global::System.Collections.IEnumerator global::System.Collections.IEnumerable.GetEnumerator() => m_items.GetEnumerator();
        }

        [TestMethod]
        public void VerifySelectionTipIgnoresSelectionRedirectedByItemsSourceIndexOf()
        {
            NavigationView navView = null;
            RedirectingItemsSource source = null;

            RunOnUIThread.Execute(() =>
            {
                source = new RedirectingItemsSource(new object[] { "Item 1", "Item 2", "Item 3" });
                navView = new NavigationView() {
                    MenuItemsSource = source,
                    PaneDisplayMode = NavigationViewPaneDisplayMode.Left,
                    IsSettingsVisible = false,
                    Width = 800.0,
                    Height = 600.0,
                };
                navView.SelectionChanged += (sender, args) =>
                {
                    if ("Item 1".Equals(args.SelectedItem))
                    {
                        // The next IndexOf call comes from the TiP check, after SelectionChanged.
                        source.OnIndexOf = () => navView.SelectedItem = "Item 2";
                    }
                };
                Content = navView;
            });
            IdleSynchronizer.Wait();

            var outcomes = CaptureSelectionTipOutcomes(() => navView.SelectedItem = "Item 1");

            // The redirect runs inside the check of the first change, so it finishes first; the first change is then superseded.
            Verify.AreEqual(2, outcomes.Count);
            Verify.AreEqual("Succeeded (scenario_completed)", outcomes[0]);
            Verify.AreEqual("Ignored (superseded)", outcomes[1]);
            RunOnUIThread.Execute(() => Verify.AreEqual("Item 2", navView.SelectedItem));
        }

        [TestMethod]
        public void VerifySelectionTipIgnoresHiddenSettingsItemMovedToAnotherNavigationView()
        {
            NavigationView navView = null;
            NavigationView otherNavView = null;
            NavigationViewItem first = null;

            RunOnUIThread.Execute(() =>
            {
                first = new NavigationViewItem() { Content = "Item 1" };
                navView = new NavigationView() { PaneDisplayMode = NavigationViewPaneDisplayMode.Left, Width = 400.0, Height = 600.0 };
                navView.MenuItems.Add(first);
                navView.MenuItems.Add(new NavigationViewItem() { Content = "Item 2" });

                otherNavView = new NavigationView() { PaneDisplayMode = NavigationViewPaneDisplayMode.Left, IsSettingsVisible = false, Width = 400.0, Height = 600.0 };
                otherNavView.MenuItems.Add(new NavigationViewItem() { Content = "Other item" });

                var panel = new StackPanel() { Orientation = Orientation.Horizontal };
                panel.Children.Add(navView);
                panel.Children.Add(otherNavView);
                Content = panel;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // Hiding Settings takes the Settings item out of the footer, so it has no visual parent.
                navView.IsSettingsVisible = false;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNotNull(navView.SettingsItem);
                Verify.IsNull(VisualTreeHelper.GetParent((NavigationViewItem)navView.SettingsItem));
                navView.SelectedItem = navView.SettingsItem;
                navView.SelectionChanged += (sender, args) =>
                {
                    if (args.SelectedItem == first)
                    {
                        // The app reuses the hidden Settings item in another NavigationView and selects it there.
                        var settingsItem = (NavigationViewItem)navView.SettingsItem;
                        otherNavView.MenuItems.Add(settingsItem);
                        otherNavView.SelectedItem = settingsItem;
                    }
                };
            });
            IdleSynchronizer.Wait();

            var outcomes = CaptureSelectionTipOutcomes(() => navView.SelectedItem = first);

            // The Settings item now belongs to the other NavigationView, so its IsSelected is not a failure here.
            Verify.AreEqual(2, outcomes.Count);
            foreach (var outcome in outcomes)
            {
                Verify.AreEqual("Succeeded (scenario_completed)", outcome);
            }
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(first, navView.SelectedItem);
                Verify.IsTrue(((NavigationViewItem)otherNavView.SelectedItem).IsSelected);
            });
        }
    }

    // An app-style custom VisualStateManager: the first time NavigationView goes to a ClosedCompactGroup state on the
    // template it's attached to (NavigationView.UpdateIsClosedCompact, called from OnApplyTemplate), it switches
    // PaneDisplayMode LeftCompact -> Left synchronously.
    public partial class RetemplateTestVisualStateManager : VisualStateManager
    {
        public string SwitchedInState { get; private set; }

        protected override bool GoToStateCore(Control control, FrameworkElement templateRoot, string stateName, VisualStateGroup group, VisualState state, bool useTransitions)
        {
            var result = base.GoToStateCore(control, templateRoot, stateName, group, state, useTransitions);

            if (SwitchedInState == null && (stateName == "ClosedCompact" || stateName == "NotClosedCompact")
                && control is NavigationView navView && navView.PaneDisplayMode == NavigationViewPaneDisplayMode.LeftCompact)
            {
                SwitchedInState = stateName;
                navView.PaneDisplayMode = NavigationViewPaneDisplayMode.Left;
            }

            return result;
        }
    }
}