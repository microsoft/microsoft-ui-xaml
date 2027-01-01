// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using MUXControlsTestApp.Utilities;
using Microsoft.UI.Composition;
using Microsoft.UI.Composition.SystemBackdrops;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Data;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Linq;
using MUXControlsTestApp;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public partial class ComboBoxTests : ApiTestBase
    {
        [TestMethod]
        public void VerifyComboBoxOverlayCornerRadius()
        {
            var comboBox = SetupComboBox();
            RunOnUIThread.Execute(() =>
            {
                comboBox.CornerRadius = new CornerRadius(2);
                comboBox.IsDropDownOpen = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var background = TestUtilities.FindDescendents<Border>(comboBox).Where(e => e.Name == "Background").Single();
                Verify.AreEqual(new CornerRadius(2, 2, 2, 2), background.CornerRadius);

                var overlayCornerRadius = new CornerRadius(0, 0, 0, 0);
                var radius = App.Current.Resources["OverlayCornerRadius"];
                if (radius != null)
                {
                    overlayCornerRadius = (CornerRadius)radius;
                }
                var popup = VisualTreeHelper.GetOpenPopupsForXamlRoot(comboBox.XamlRoot).Last();
                var popupBorder = TestUtilities.FindDescendents<Border>(popup).Where(e => e.Name=="PopupBorder").Single();
                Verify.AreEqual(overlayCornerRadius, popupBorder.CornerRadius);
            });
        }

        [TestMethod]
        public void VerifyComboBoxEditModeCornerRadius()
        {
            var comboBox = SetupComboBox();
            RunOnUIThread.Execute(() =>
            {
                comboBox.CornerRadius = new CornerRadius(2);
                comboBox.IsEditable = true;
                comboBox.IsDropDownOpen = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var editableText = TestUtilities.FindDescendents<TextBox>(comboBox).Where(e => e.Name == "EditableText").Single();
                Verify.AreEqual(new CornerRadius(2, 2, 0, 0), editableText.CornerRadius);

                var overlayCornerRadius = new CornerRadius(0, 0, 0, 0);
                var radius = App.Current.Resources["OverlayCornerRadius"];
                if (radius != null)
                {
                    overlayCornerRadius = (CornerRadius)radius;
                }
                var popup = VisualTreeHelper.GetOpenPopupsForXamlRoot(comboBox.XamlRoot).Last();
                var popupBorder = TestUtilities.FindDescendents<Border>(popup).Where(e => e.Name == "PopupBorder").Single();
                Verify.AreEqual(new CornerRadius(0, 0, overlayCornerRadius.BottomRight, overlayCornerRadius.BottomLeft), popupBorder.CornerRadius);

                // The dropdown's backdrop has its own corners; they must stay square where PopupBorder meets the text box.
                var backdropElement = TestUtilities.FindDescendents<SystemBackdropElement>(popupBorder).Single();
                Verify.AreEqual(popupBorder.CornerRadius, backdropElement.CornerRadius);
            });
        }

        [TestMethod]
        public void VerifyComboBoxDropDownUsesSystemBackdrop()
        {
            var comboBox = SetupComboBox();
            RunOnUIThread.Execute(() =>
            {
                comboBox.IsDropDownOpen = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var popup = VisualTreeHelper.GetOpenPopupsForXamlRoot(comboBox.XamlRoot).Last();
                var popupBorder = TestUtilities.FindDescendents<Border>(popup).Where(e => e.Name == "PopupBorder").Single();
                var backdropElement = TestUtilities.FindDescendents<SystemBackdropElement>(popupBorder).Single();
                var scrollViewer = TestUtilities.FindDescendents<ScrollViewer>(popupBorder).Where(e => e.Name == "ScrollViewer").Single();
                var panel = (Panel)VisualTreeHelper.GetParent(scrollViewer);

                Verify.AreEqual(Visibility.Visible, backdropElement.Visibility, "The backdrop should be shown over the default dropdown background.");
                Verify.IsLessThan(panel.Children.IndexOf(backdropElement), panel.Children.IndexOf(scrollViewer), "The backdrop should be drawn under the list.");
                Verify.IsTrue(backdropElement.SystemBackdrop is DesktopAcrylicBackdrop, "The dropdown backdrop should be desktop acrylic.");
                Verify.IsTrue(backdropElement.IsLoaded, "The backdrop should be loaded in the dropdown's popup.");
                Verify.IsNotNull(backdropElement.XamlRoot, "The backdrop should have a XamlRoot.");
                // ComboBox finds the ScrollViewer by name now that it isn't PopupBorder's child; without it the dropdown isn't arranged.
                Verify.IsGreaterThan(comboBox.TemplateSettings.DropDownOpenedHeight, 0.0, "The dropdown should be arranged.");
                Verify.IsLessThan(global::System.Math.Abs(popupBorder.ActualHeight - comboBox.TemplateSettings.DropDownOpenedHeight), 1.0, "The dropdown should be as tall as its opened height.");
                comboBox.IsDropDownOpen = false;
            });
        }

        [TestMethod]
        public void VerifyComboBoxDropDownBackdropIsCreatedWhenDropDownFirstOpens()
        {
            ComboBox comboBox = null;
            RunOnUIThread.Execute(() =>
            {
                comboBox = CreateComboBoxWithItems();
                Verify.AreEqual(1, TestUtilities.FindDescendents<Border>(comboBox).Count(e => e.Name == "PopupBorder"), "The search should reach into the closed dropdown.");
                Verify.AreEqual(0, TestUtilities.FindDescendents<SystemBackdropElement>(comboBox).Count, "A ComboBox that hasn't been opened shouldn't have a backdrop.");
                comboBox.IsDropDownOpen = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(Visibility.Visible, GetDropDownBackdrop(comboBox).Visibility, "The backdrop should be shown over the default dropdown background.");
                comboBox.IsDropDownOpen = false;
            });
        }

        [TestMethod]
        public void VerifyComboBoxDropDownBackgroundLightweightStyling()
        {
            ComboBox comboBox = null;
            RunOnUIThread.Execute(() =>
            {
                comboBox = new ComboBox();
                comboBox.Resources["ComboBoxDropDownBackground"] = new SolidColorBrush(Microsoft.UI.Colors.Red);
                comboBox.Resources["ComboBoxDropDownSystemBackdrop"] = new MicaBackdrop();
                comboBox.Items.Add("Item 1");
                comboBox.Items.Add("Item 2");
                Content = comboBox;
                Content.UpdateLayout();
                comboBox.IsDropDownOpen = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var popup = VisualTreeHelper.GetOpenPopupsForXamlRoot(comboBox.XamlRoot).Last();
                var popupBorder = TestUtilities.FindDescendents<Border>(popup).Where(e => e.Name == "PopupBorder").Single();
                var backdropElement = TestUtilities.FindDescendents<SystemBackdropElement>(popup).Single();
                Verify.IsTrue(popupBorder.Background is SolidColorBrush brush && brush.Color == Microsoft.UI.Colors.Red, "The app's dropdown background should be drawn.");
                Verify.AreEqual(Visibility.Collapsed, backdropElement.Visibility, "The backdrop shouldn't cover the app's dropdown background.");
                Verify.IsTrue(backdropElement.SystemBackdrop is MicaBackdrop, "The app's dropdown backdrop should be used.");
                comboBox.IsDropDownOpen = false;
            });
        }

        [TestMethod]
        public void VerifyComboBoxDropDownBackdropUncoversAppBackgroundOnThemeChange()
        {
            ComboBox comboBox = null;
            RunOnUIThread.Execute(() =>
            {
                // The app has its own dropdown background in Light only. Without a Default dictionary, a Dark element keeps
                // using the last active Light dictionary (CResourceDictionary::EnsureActiveThemeDictionary).
                var light = new ResourceDictionary();
                light["ComboBoxDropDownBackground"] = new SolidColorBrush(Microsoft.UI.Colors.Red);
                comboBox = new ComboBox { RequestedTheme = ElementTheme.Dark };
                comboBox.Resources.ThemeDictionaries["Default"] = new ResourceDictionary();
                comboBox.Resources.ThemeDictionaries["Light"] = light;
                comboBox.Items.Add("Item 1");
                comboBox.Items.Add("Item 2");
                Content = comboBox;
                Content.UpdateLayout();
                comboBox.IsDropDownOpen = true;
            });
            IdleSynchronizer.Wait();

            SystemBackdropElement backdropElement = null;
            RunOnUIThread.Execute(() =>
            {
                var popup = VisualTreeHelper.GetOpenPopupsForXamlRoot(comboBox.XamlRoot).Last();
                backdropElement = TestUtilities.FindDescendents<SystemBackdropElement>(popup).Single();
                Verify.AreEqual(Visibility.Visible, backdropElement.Visibility, "Dark has the default dropdown background, so the backdrop should be shown.");
                comboBox.RequestedTheme = ElementTheme.Light;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(comboBox.IsDropDownOpen, "The dropdown should still be open.");
                Verify.AreEqual(Visibility.Collapsed, backdropElement.Visibility, "The backdrop shouldn't cover the app's Light dropdown background.");
                comboBox.IsDropDownOpen = false;
            });
        }

        [TestMethod]
        public void VerifyComboBoxDropDownBackdropStaysOverDefaultBackgroundOnThemeChange()
        {
            ComboBox comboBox = null;
            RunOnUIThread.Execute(() =>
            {
                comboBox = CreateComboBoxWithItems();
                comboBox.RequestedTheme = ElementTheme.Dark;
                comboBox.IsDropDownOpen = true;
            });
            IdleSynchronizer.Wait();

            foreach (var theme in new[] { ElementTheme.Light, ElementTheme.Dark })
            {
                RunOnUIThread.Execute(() => comboBox.RequestedTheme = theme);
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(comboBox.IsDropDownOpen, "The dropdown should still be open.");
                    Verify.AreEqual(Visibility.Visible, GetDropDownBackdrop(comboBox).Visibility, $"The backdrop should be shown over the default dropdown background in {theme}.");
                });
            }
            RunOnUIThread.Execute(() => comboBox.IsDropDownOpen = false);
        }

        [TestMethod]
        public void VerifyComboBoxDropDownBackdropFillsPadding()
        {
            ComboBox comboBox = null;
            RunOnUIThread.Execute(() =>
            {
                comboBox = CreateComboBoxWithItems();
                comboBox.Resources["ComboBoxDropdownBorderPadding"] = new Thickness(12);
                comboBox.IsDropDownOpen = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var backdropElement = GetDropDownBackdrop(comboBox);
                var popupBorder = GetDropDownBorder(comboBox);
                var scrollViewer = TestUtilities.FindDescendents<ScrollViewer>(popupBorder).Where(e => e.Name == "ScrollViewer").Single();
                var border = popupBorder.BorderThickness;
                Verify.AreEqual(Visibility.Visible, backdropElement.Visibility, "The backdrop should be shown over the default dropdown background.");
                Verify.IsLessThan(global::System.Math.Abs(popupBorder.ActualWidth - border.Left - border.Right - backdropElement.ActualWidth), 1.0, "The backdrop should fill the dropdown's padding horizontally.");
                Verify.IsLessThan(global::System.Math.Abs(popupBorder.ActualHeight - border.Top - border.Bottom - backdropElement.ActualHeight), 1.0, "The backdrop should fill the dropdown's padding vertically.");
                Verify.IsLessThan(global::System.Math.Abs(popupBorder.ActualWidth - border.Left - border.Right - 24 - scrollViewer.ActualWidth), 1.0, "The app's dropdown padding should still inset the list.");
                comboBox.IsDropDownOpen = false;
            });
        }

        [TestMethod]
        public void VerifyComboBoxDropDownBackdropUncoversBackgroundSetWhileOpen()
        {
            ComboBox comboBox = null;
            var appBackground = default(SolidColorBrush);
            RunOnUIThread.Execute(() =>
            {
                comboBox = CreateComboBoxWithItems();
                appBackground = new SolidColorBrush(Microsoft.UI.Colors.Red);
                // Added after the template is applied, so it runs after ComboBoxHelper's handler.
                comboBox.DropDownOpened += (s, e) => GetDropDownBorder(comboBox).Background = appBackground;
                comboBox.IsDropDownOpen = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual<Brush>(appBackground, GetDropDownBorder(comboBox).Background);
                Verify.AreEqual(Visibility.Collapsed, GetDropDownBackdrop(comboBox).Visibility, "The backdrop shouldn't cover a background the app sets while the dropdown is open.");
                comboBox.IsDropDownOpen = false;
            });
        }

        [TestMethod]
        public void VerifyComboBoxDropDownBackdropHidesWhenKeepInteriorCornersSquareIsTurnedOff()
        {
            ComboBox comboBox = null;
            RunOnUIThread.Execute(() =>
            {
                comboBox = CreateComboBoxWithItems();
                comboBox.IsDropDownOpen = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(Visibility.Visible, GetDropDownBackdrop(comboBox).Visibility);
                ComboBoxHelper.SetKeepInteriorCornersSquare(comboBox, false);
                Verify.AreEqual(Visibility.Collapsed, GetDropDownBackdrop(comboBox).Visibility, "Nothing keeps the backdrop up to date anymore, so it should be hidden.");
                comboBox.IsDropDownOpen = false;
            });
        }

        [TestMethod]
        public void VerifyComboBoxOpensWhenDropDownOpenedHandlerTurnsKeepInteriorCornersSquareOff()
        {
            ComboBox comboBox = null;
            RunOnUIThread.Execute(() =>
            {
                // Added before the default Style is applied, so it runs before ComboBoxHelper's handler, which is still called.
                comboBox = CreateComboBoxWithItems((s, e) => ComboBoxHelper.SetKeepInteriorCornersSquare((ComboBox)s, false));
                Verify.IsTrue(ComboBoxHelper.GetKeepInteriorCornersSquare(comboBox));
                comboBox.IsDropDownOpen = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(comboBox.IsDropDownOpen, "The dropdown should open.");
                Verify.AreEqual(Visibility.Collapsed, GetDropDownBackdrop(comboBox).Visibility, "The backdrop shouldn't be shown without KeepInteriorCornersSquare.");
                comboBox.IsDropDownOpen = false;
            });
        }

        [TestMethod]
        public void VerifyComboBoxDropDownWithCopiedOldTemplateDrawsBackground()
        {
            // The dropdown part of the default template before it had PopupBackdrop, as an app may have copied it.
            VerifyDropDownWithoutBackdropDrawsBackground(() => (ComboBox)XamlReader.Load(
                @"<ComboBox xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                            xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                    <ComboBox.Template>
                        <ControlTemplate TargetType='ComboBox'>
                            <Grid>
                                <ContentPresenter x:Name='ContentPresenter' />
                                <Popup x:Name='Popup'>
                                    <Border x:Name='PopupBorder' Background='{ThemeResource ComboBoxDropDownBackground}'>
                                        <ScrollViewer x:Name='ScrollViewer'>
                                            <ItemsPresenter />
                                        </ScrollViewer>
                                    </Border>
                                </Popup>
                            </Grid>
                        </ControlTemplate>
                    </ComboBox.Template>
                </ComboBox>"));
        }

        [TestMethod]
        public void VerifyComboBoxDropDownWithoutBasedOnStyleDrawsBackground()
        {
            // A Style without BasedOn gives the ComboBox the framework's template.
            VerifyDropDownWithoutBackdropDrawsBackground(() => new ComboBox { Style = new Style(typeof(ComboBox)) });
        }

        [TestMethod]
        public void VerifyComboBoxDropDownBackdropFollowsComboBoxTheme()
        {
            ComboBox comboBox = null;
            ThemeRecordingBackdrop backdrop = null;
            ElementTheme comboBoxTheme = ElementTheme.Default;
            RunOnUIThread.Execute(() =>
            {
                backdrop = new ThemeRecordingBackdrop();
                comboBox = new ComboBox();
                comboBox.Resources["ComboBoxDropDownSystemBackdrop"] = backdrop;
                comboBox.Items.Add("Item 1");
                comboBox.Items.Add("Item 2");
                var stackPanel = new StackPanel();
                stackPanel.Children.Add(comboBox);
                Content = stackPanel;
                Content.UpdateLayout();

                // The default configuration takes its theme from XamlRoot.Content, so give the ComboBox the other theme
                // (a Dark ComboBox in a Light window, or the reverse).
                var contentTheme = ((FrameworkElement)comboBox.XamlRoot.Content).ActualTheme;
                comboBoxTheme = contentTheme == ElementTheme.Dark ? ElementTheme.Light : ElementTheme.Dark;
                comboBox.RequestedTheme = comboBoxTheme;
                comboBox.IsDropDownOpen = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual((SystemBackdropTheme)comboBoxTheme, backdrop.Theme, "The dropdown's backdrop should take the ComboBox's theme.");
                comboBoxTheme = comboBoxTheme == ElementTheme.Dark ? ElementTheme.Light : ElementTheme.Dark;
                comboBox.RequestedTheme = comboBoxTheme;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual((SystemBackdropTheme)comboBoxTheme, backdrop.Theme, "The open dropdown's backdrop should follow a ComboBox theme change.");
                comboBox.IsDropDownOpen = false;
            });
        }

        [TestMethod]
        [TestProperty("TestPass:MaxOSVer", WindowsOSVersion._22H2)]    // This test is currently failing on 23h2.
        public void VerifyVisualTree()
        {
            var comboBox = SetupComboBox(useContent: false);
            RunOnUIThread.Execute(() =>
            {
                comboBox.IsDropDownOpen = true;
            });
            IdleSynchronizer.Wait();

            VisualTreeTestHelper.VerifyVisualTree(root: comboBox, verificationFileNamePrefix: "ComboBox");
        }

        // Scenario: Open a non-editable ComboBox with 40 items and SelectedIndex == -1, then scroll down,
        //   close without selecting, re-open, and finally open with SelectedIndex = 25.
        // Expected: When SelectedIndex == -1, opening (and re-opening after scrolling) starts at VerticalOffset 0
        //   with item 0 realized at the top of the popup and focused; when SelectedIndex >= 0, opening scrolls
        //   the selected item into view.
        // Failure means: ComboBox::GetNonPannablePopupLayout / GetPannablePopupLayout fell back to itemCount / 2
        //   for SelectedIndex == -1, or ComboBox::OnOpen skipped ArrangePopup on re-open.
        [TestMethod]
        public void VerifyUnselectedComboBoxOpensAtFirstItem()
        {
            ComboBox comboBox = null;
            RunOnUIThread.Execute(() =>
            {
                comboBox = new ComboBox
                {
                    Width = 280,
                    Margin = new Thickness(24),
                    PlaceholderText = "Select city",
                };
                for (int i = 0; i < 40; i++)
                {
                    comboBox.Items.Add($"City {i}");
                }

                Content = comboBox;
                Content.UpdateLayout();
                Verify.AreEqual(-1, comboBox.SelectedIndex);

                comboBox.IsDropDownOpen = true;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            ScrollViewer popupScrollViewer = null;
            Border popupBorder = null;
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(-1, comboBox.SelectedIndex);

                var popup = VisualTreeHelper.GetOpenPopupsForXamlRoot(comboBox.XamlRoot).Last();
                popupBorder = TestUtilities.FindDescendents<Border>(popup).Where(e => e.Name == "PopupBorder").Single();
                popupScrollViewer = TestUtilities.FindDescendents<ScrollViewer>(popup).Where(e => e.Name == "ScrollViewer").Single();

                Log.Comment($"Initial open with SelectedIndex == -1: VerticalOffset={popupScrollViewer.VerticalOffset}");
                Verify.AreEqual(0.0, popupScrollViewer.VerticalOffset);

                var firstItem = comboBox.ContainerFromIndex(0) as ComboBoxItem;
                Verify.IsNotNull(firstItem);
                var firstItemOffset = firstItem.TransformToVisual(popupBorder).TransformPoint(new global::Windows.Foundation.Point(0, 0));
                Verify.IsTrue(firstItemOffset.Y >= 0.0 && firstItemOffset.Y < firstItem.ActualHeight,
                    $"Expected item 0 near top of PopupBorder, got Y={firstItemOffset.Y}");
                Verify.AreEqual(firstItem, FocusManager.GetFocusedElement(comboBox.XamlRoot));

                Verify.IsTrue(popupScrollViewer.ChangeView(null, 20.0, null, true));
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(popupScrollViewer.VerticalOffset >= 15.0,
                    $"Expected scrolled VerticalOffset >= 15, got {popupScrollViewer.VerticalOffset}");

                comboBox.IsDropDownOpen = false;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(-1, comboBox.SelectedIndex);
                comboBox.IsDropDownOpen = true;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var popup = VisualTreeHelper.GetOpenPopupsForXamlRoot(comboBox.XamlRoot).Last();
                popupBorder = TestUtilities.FindDescendents<Border>(popup).Where(e => e.Name == "PopupBorder").Single();
                popupScrollViewer = TestUtilities.FindDescendents<ScrollViewer>(popup).Where(e => e.Name == "ScrollViewer").Single();

                Log.Comment($"Re-open after scrolling without selection: VerticalOffset={popupScrollViewer.VerticalOffset}");
                Verify.AreEqual(0.0, popupScrollViewer.VerticalOffset);

                var firstItem = comboBox.ContainerFromIndex(0) as ComboBoxItem;
                Verify.IsNotNull(firstItem);
                Verify.AreEqual(firstItem, FocusManager.GetFocusedElement(comboBox.XamlRoot));

                comboBox.IsDropDownOpen = false;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                comboBox.SelectedIndex = 25;
                comboBox.IsDropDownOpen = true;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var popup = VisualTreeHelper.GetOpenPopupsForXamlRoot(comboBox.XamlRoot).Last();
                popupBorder = TestUtilities.FindDescendents<Border>(popup).Where(e => e.Name == "PopupBorder").Single();
                popupScrollViewer = TestUtilities.FindDescendents<ScrollViewer>(popup).Where(e => e.Name == "ScrollViewer").Single();

                Log.Comment($"Open with SelectedIndex == 25: VerticalOffset={popupScrollViewer.VerticalOffset}");
                Verify.IsTrue(popupScrollViewer.VerticalOffset > 0.0);

                var selectedContainer = comboBox.ContainerFromIndex(25) as ComboBoxItem;
                Verify.IsNotNull(selectedContainer);
                var selectedOffset = selectedContainer.TransformToVisual(popupBorder).TransformPoint(new global::Windows.Foundation.Point(0, 0));
                Verify.IsTrue(selectedOffset.Y >= 0.0 && selectedOffset.Y + selectedContainer.ActualHeight <= popupBorder.ActualHeight + 1.0,
                    $"Expected selected item 25 inside PopupBorder (height={popupBorder.ActualHeight}), got Y={selectedOffset.Y}");

                comboBox.IsDropDownOpen = false;
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // Scenario: Open unselected ComboBoxes across empty (0 items), non-pannable (6 items centered),
        //   SelectionChangedTrigger.Always (40 items), and IsEditable (40 items) configurations.
        // Expected: Empty ComboBox opens safely; 6-item, Always-trigger, and editable ComboBoxes all open at
        //   VerticalOffset 0 with item 0 visible at the top of the popup.
        // Failure means: Empty-list guard or centerItemIndex clamping regressed one of the sibling popup modes.
        [TestMethod]
        public void VerifyUnselectedComboBoxPopupVariants()
        {
            ComboBox emptyComboBox = null;
            RunOnUIThread.Execute(() =>
            {
                emptyComboBox = new ComboBox { Width = 200, PlaceholderText = "Empty" };
                Content = emptyComboBox;
                Content.UpdateLayout();

                emptyComboBox.IsDropDownOpen = true;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(emptyComboBox.IsDropDownOpen);
                Verify.AreEqual(-1, emptyComboBox.SelectedIndex);
                emptyComboBox.IsDropDownOpen = false;
                Content = null;
            });
            IdleSynchronizer.Wait();

            ComboBox shortComboBox = null;
            RunOnUIThread.Execute(() =>
            {
                shortComboBox = new ComboBox
                {
                    Width = 240,
                    VerticalAlignment = VerticalAlignment.Center,
                    PlaceholderText = "Short list",
                };
                for (int i = 0; i < 6; i++)
                {
                    shortComboBox.Items.Add($"Option {i}");
                }

                Content = shortComboBox;
                Content.UpdateLayout();
                shortComboBox.IsDropDownOpen = true;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var popup = VisualTreeHelper.GetOpenPopupsForXamlRoot(shortComboBox.XamlRoot).Last();
                var scrollViewer = TestUtilities.FindDescendents<ScrollViewer>(popup).Where(e => e.Name == "ScrollViewer").Single();
                Verify.AreEqual(0.0, scrollViewer.VerticalOffset);

                var firstItem = shortComboBox.ContainerFromIndex(0) as ComboBoxItem;
                Verify.IsNotNull(firstItem);
                Verify.AreEqual(firstItem, FocusManager.GetFocusedElement(shortComboBox.XamlRoot));

                shortComboBox.IsDropDownOpen = false;
                Content = null;
            });
            IdleSynchronizer.Wait();

            ComboBox alwaysTriggerComboBox = null;
            RunOnUIThread.Execute(() =>
            {
                alwaysTriggerComboBox = new ComboBox
                {
                    Width = 240,
                    SelectionChangedTrigger = ComboBoxSelectionChangedTrigger.Always,
                };
                for (int i = 0; i < 40; i++)
                {
                    alwaysTriggerComboBox.Items.Add($"Always {i}");
                }

                Content = alwaysTriggerComboBox;
                Content.UpdateLayout();
                alwaysTriggerComboBox.IsDropDownOpen = true;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(0, alwaysTriggerComboBox.SelectedIndex);
                var popup = VisualTreeHelper.GetOpenPopupsForXamlRoot(alwaysTriggerComboBox.XamlRoot).Last();
                var scrollViewer = TestUtilities.FindDescendents<ScrollViewer>(popup).Where(e => e.Name == "ScrollViewer").Single();
                Verify.AreEqual(0.0, scrollViewer.VerticalOffset);

                alwaysTriggerComboBox.IsDropDownOpen = false;
                Content = null;
            });
            IdleSynchronizer.Wait();

            ComboBox editableComboBox = null;
            RunOnUIThread.Execute(() =>
            {
                editableComboBox = new ComboBox
                {
                    Width = 240,
                    IsEditable = true,
                    PlaceholderText = "Editable",
                };
                for (int i = 0; i < 40; i++)
                {
                    editableComboBox.Items.Add($"Editable {i}");
                }

                Content = editableComboBox;
                Content.UpdateLayout();
                editableComboBox.IsDropDownOpen = true;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(-1, editableComboBox.SelectedIndex);
                var popup = VisualTreeHelper.GetOpenPopupsForXamlRoot(editableComboBox.XamlRoot).Last();
                var scrollViewer = TestUtilities.FindDescendents<ScrollViewer>(popup).Where(e => e.Name == "ScrollViewer").Single();
                Verify.AreEqual(0.0, scrollViewer.VerticalOffset);

                editableComboBox.IsDropDownOpen = false;
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // Scenario: Open non-editable and editable ComboBoxes with 256 rows of alternating heights and growing widths,
        //   scroll down past the initial realized range, adjust MaxDropDownHeight while scrolled (including expanding
        //   into uncached indices), and verify live Visibility.Collapsed and item-replacement cache invalidation.
        // Expected: Scrolling to wider rows widens the popup without oscillating or jumping PopupBorder height,
        //   changing MaxDropDownHeight while scrolled converges without triggering AG_E_LAYOUT_CYCLE, and live
        //   visibility or item-replacement changes still resize the popup.
        // Failure means: ComboBox::GetItemLayoutHeight re-entered an oscillating MaxHeight feedback loop when items
        //   near SelectedIndex were virtualized out, or failed to invalidate cached heights on item updates.
        [TestMethod]
        public void VerifyScrolledComboBoxWithVaryingItemSizesDoesNotLayoutCycle()
        {
            ComboBox comboBox = null;
            Border popupBorder = null;
            ScrollViewer popupScrollViewer = null;
            double initialActualWidth = 0.0;
            double initialActualHeight = 0.0;
            double initialMaxHeight = 0.0;

            RunOnUIThread.Execute(() =>
            {
                comboBox = new ComboBox
                {
                    Width = 240,
                    MaxDropDownHeight = 385,
                    VerticalAlignment = VerticalAlignment.Top,
                    Margin = new Thickness(20),
                };

                for (int i = 0; i < 256; i++)
                {
                    var border = new Border
                    {
                        Height = (i % 2 == 0) ? 14.0 : 40.0,
                        Width = 200.0 + i,
                        HorizontalAlignment = HorizontalAlignment.Left,
                        Child = new TextBlock
                        {
                            Text = $"Row {i}",
                            VerticalAlignment = VerticalAlignment.Center,
                        },
                    };
                    comboBox.Items.Add(border);
                }

                comboBox.SelectedIndex = 0;
                Content = comboBox;
                Content.UpdateLayout();
                comboBox.IsDropDownOpen = true;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var popup = VisualTreeHelper.GetOpenPopupsForXamlRoot(comboBox.XamlRoot).Last();
                popupBorder = TestUtilities.FindDescendents<Border>(popup).Where(e => e.Name == "PopupBorder").Single();
                popupScrollViewer = TestUtilities.FindDescendents<ScrollViewer>(popup).Where(e => e.Name == "ScrollViewer").Single();

                initialActualWidth = popupBorder.ActualWidth;
                initialActualHeight = popupBorder.ActualHeight;
                initialMaxHeight = popupBorder.MaxHeight;
                Log.Comment($"Initial open: ActualWidth={initialActualWidth}, ActualHeight={initialActualHeight}, MaxHeight={initialMaxHeight}");
                Verify.IsGreaterThan(initialActualHeight, 100.0);

                // Exercise both odd and even visible-start parities so whichever parity aligns with
                // CarouselPanel's before-buffer boundary triggers the A <-> B feedback loop when unfixed.
                Verify.IsTrue(popupScrollViewer.ChangeView(null, 25.55, null, true));
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(popupScrollViewer.ChangeView(null, 26.55, null, true));
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Log.Comment($"After scroll to 26.55: Offset={popupScrollViewer.VerticalOffset}, ActualWidth={popupBorder.ActualWidth}, ActualHeight={popupBorder.ActualHeight}, MaxHeight={popupBorder.MaxHeight}");
                Verify.IsTrue(comboBox.IsDropDownOpen);
                Verify.IsTrue(popupScrollViewer.VerticalOffset >= 20.0, $"Expected VerticalOffset >= 20, got {popupScrollViewer.VerticalOffset}");
                Verify.IsNull(comboBox.ContainerFromIndex(2), "Item 2 beyond the focused/next-focusable pair should be virtualized out after scrolling to offset 26.55.");
                Verify.IsGreaterThan(popupBorder.ActualWidth, initialActualWidth, "Scrolling to wider rows should still widen the popup.");
                Verify.AreEqual(initialMaxHeight, popupBorder.MaxHeight, "Scrolling to wider rows must not jump PopupBorder.MaxHeight.");
                Verify.IsLessThan(global::System.Math.Abs(popupBorder.ActualHeight - initialActualHeight), 1.0,
                    $"Expected stable ActualHeight={initialActualHeight}, got {popupBorder.ActualHeight}");

                // Changing MaxDropDownHeight while scrolled down (with initial items virtualized out) must still
                // update popup height cleanly without entering a layout cycle.
                comboBox.MaxDropDownHeight = 240.0;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Log.Comment($"After MaxDropDownHeight=240 while scrolled: ActualHeight={popupBorder.ActualHeight}, MaxHeight={popupBorder.MaxHeight}");
                Verify.IsTrue(comboBox.IsDropDownOpen);
                Verify.IsLessThan(popupBorder.ActualHeight, 280.0, "Updated MaxDropDownHeight should constrain the open popup.");

                comboBox.IsDropDownOpen = false;
                Content = null;
            });
            IdleSynchronizer.Wait();

            // Editable ComboBox variant with alternating heights and growing widths.
            ComboBox editableComboBox = null;
            RunOnUIThread.Execute(() =>
            {
                editableComboBox = new ComboBox
                {
                    Width = 240,
                    MaxDropDownHeight = 385,
                    IsEditable = true,
                    VerticalAlignment = VerticalAlignment.Top,
                    Margin = new Thickness(20),
                };

                for (int i = 0; i < 256; i++)
                {
                    var border = new Border
                    {
                        Height = (i % 2 == 0) ? 14.0 : 40.0,
                        Width = 200.0 + i,
                        HorizontalAlignment = HorizontalAlignment.Left,
                        Child = new TextBlock
                        {
                            Text = $"EditableRow {i}",
                            VerticalAlignment = VerticalAlignment.Center,
                        },
                    };
                    editableComboBox.Items.Add(border);
                }

                Content = editableComboBox;
                Content.UpdateLayout();
                editableComboBox.IsDropDownOpen = true;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var popup = VisualTreeHelper.GetOpenPopupsForXamlRoot(editableComboBox.XamlRoot).Last();
                popupBorder = TestUtilities.FindDescendents<Border>(popup).Where(e => e.Name == "PopupBorder").Single();
                popupScrollViewer = TestUtilities.FindDescendents<ScrollViewer>(popup).Where(e => e.Name == "ScrollViewer").Single();
                initialActualWidth = popupBorder.ActualWidth;
                initialMaxHeight = popupBorder.MaxHeight;

                Verify.IsTrue(popupScrollViewer.ChangeView(null, 25.55, null, true));
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(editableComboBox.IsDropDownOpen);
                Verify.IsNull(editableComboBox.ContainerFromIndex(0), "Editable item 0 should be virtualized out after scrolling.");
                Verify.IsGreaterThan(popupBorder.ActualWidth, initialActualWidth, "Editable popup should widen when scrolling to wider rows.");
                Verify.AreEqual(initialMaxHeight, popupBorder.MaxHeight, "Editable popup MaxHeight should stay stable while scrolling.");

                editableComboBox.IsDropDownOpen = false;
                Content = null;
            });
            IdleSynchronizer.Wait();

            // Scrolled expansion with alternating-height unrealized items: open short so only the first few items
            // are cached, scroll far enough that items 2..14 are virtualized out, then expand MaxDropDownHeight
            // across both scroll parities so uncached indices exercise the latched fallback height without cycling.
            ComboBox scrolledExpandComboBox = null;
            RunOnUIThread.Execute(() =>
            {
                scrolledExpandComboBox = new ComboBox
                {
                    Width = 240,
                    MaxDropDownHeight = 140,
                    VerticalAlignment = VerticalAlignment.Top,
                    Margin = new Thickness(20),
                };

                for (int i = 0; i < 256; i++)
                {
                    var border = new Border
                    {
                        Height = (i % 2 == 0) ? 14.0 : 40.0,
                        Width = 200.0 + i,
                        HorizontalAlignment = HorizontalAlignment.Left,
                        Child = new TextBlock
                        {
                            Text = $"ExpandRow {i}",
                            VerticalAlignment = VerticalAlignment.Center,
                        },
                    };
                    scrolledExpandComboBox.Items.Add(border);
                }

                scrolledExpandComboBox.SelectedIndex = 0;
                Content = scrolledExpandComboBox;
                Content.UpdateLayout();
                scrolledExpandComboBox.IsDropDownOpen = true;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var popup = VisualTreeHelper.GetOpenPopupsForXamlRoot(scrolledExpandComboBox.XamlRoot).Last();
                popupBorder = TestUtilities.FindDescendents<Border>(popup).Where(e => e.Name == "PopupBorder").Single();
                popupScrollViewer = TestUtilities.FindDescendents<ScrollViewer>(popup).Where(e => e.Name == "ScrollViewer").Single();
                initialActualHeight = popupBorder.ActualHeight;

                Verify.IsTrue(popupScrollViewer.ChangeView(null, 40.5, null, true));
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(scrolledExpandComboBox.ContainerFromIndex(2), "Item 2 beyond the focused/next-focusable pair should be virtualized out at offset 40.5.");
                Verify.IsNull(scrolledExpandComboBox.ContainerFromIndex(14), "Item 14 should be unrealized at offset 40.5.");

                scrolledExpandComboBox.MaxDropDownHeight = 385.0;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            double expandedMaxHeight = 0.0;
            double expandedActualWidth = 0.0;
            RunOnUIThread.Execute(() =>
            {
                expandedMaxHeight = popupBorder.MaxHeight;
                expandedActualWidth = popupBorder.ActualWidth;
                Log.Comment($"After scrolled MaxDropDownHeight expansion at 40.5: InitialHeight={initialActualHeight}, ExpandedHeight={popupBorder.ActualHeight}, MaxHeight={expandedMaxHeight}, Width={expandedActualWidth}");
                Verify.IsTrue(scrolledExpandComboBox.IsDropDownOpen);
                Verify.IsGreaterThan(popupBorder.ActualHeight, initialActualHeight + 100.0,
                    "Expanding MaxDropDownHeight while scrolled should still grow the popup.");

                // Scroll to the opposite parity (45.5 vs 40.5) and wider rows while expanded to verify
                // the latched fallback height keeps MaxHeight stable across width-driven ArrangePopup calls.
                Verify.IsTrue(popupScrollViewer.ChangeView(null, 45.5, null, true));
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Log.Comment($"After opposite-parity scroll to 45.5: ActualWidth={popupBorder.ActualWidth}, MaxHeight={popupBorder.MaxHeight}");
                Verify.IsTrue(scrolledExpandComboBox.IsDropDownOpen);
                Verify.IsGreaterThan(popupBorder.ActualWidth, expandedActualWidth,
                    "Opposite-parity scroll should widen the expanded popup.");
                Verify.AreEqual(expandedMaxHeight, popupBorder.MaxHeight,
                    "Latched fallback height should prevent MaxHeight jumps across opposite-parity scrolls.");

                scrolledExpandComboBox.IsDropDownOpen = false;
                Content = null;
            });
            IdleSynchronizer.Wait();

            // Dynamic item visibility change while open and cache invalidation across close/replace/reopen.
            ComboBox dynamicComboBox = null;
            ComboBoxItem itemToCollapse1 = null;
            ComboBoxItem itemToCollapse2 = null;
            RunOnUIThread.Execute(() =>
            {
                dynamicComboBox = new ComboBox
                {
                    Width = 240,
                    VerticalAlignment = VerticalAlignment.Top,
                    Margin = new Thickness(20),
                };

                for (int i = 0; i < 5; i++)
                {
                    var item = new ComboBoxItem { Content = $"DynamicItem {i}" };
                    if (i == 3) { itemToCollapse1 = item; }
                    if (i == 4) { itemToCollapse2 = item; }
                    dynamicComboBox.Items.Add(item);
                }

                dynamicComboBox.SelectedIndex = 0;
                Content = dynamicComboBox;
                Content.UpdateLayout();
                dynamicComboBox.IsDropDownOpen = true;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var popup = VisualTreeHelper.GetOpenPopupsForXamlRoot(dynamicComboBox.XamlRoot).Last();
                popupBorder = TestUtilities.FindDescendents<Border>(popup).Where(e => e.Name == "PopupBorder").Single();
                initialActualHeight = popupBorder.ActualHeight;

                itemToCollapse1.Visibility = Visibility.Collapsed;
                itemToCollapse2.Visibility = Visibility.Collapsed;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Log.Comment($"After collapsing 2 of 5 items while open: InitialHeight={initialActualHeight}, NewHeight={popupBorder.ActualHeight}");
                Verify.IsTrue(dynamicComboBox.IsDropDownOpen);
                Verify.IsLessThan(popupBorder.ActualHeight, initialActualHeight - 40.0,
                    "Collapsing items while the dropdown is open should still shrink the popup.");

                // Close, replace with taller items, and reopen to verify cached item heights are invalidated.
                dynamicComboBox.IsDropDownOpen = false;
                Content.UpdateLayout();
                dynamicComboBox.Items.Clear();
                for (int i = 0; i < 5; i++)
                {
                    dynamicComboBox.Items.Add(new Border
                    {
                        Height = 60.0,
                        Width = 200.0,
                        Child = new TextBlock { Text = $"TallItem {i}" },
                    });
                }
                dynamicComboBox.SelectedIndex = 0;
                dynamicComboBox.IsDropDownOpen = true;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var popup = VisualTreeHelper.GetOpenPopupsForXamlRoot(dynamicComboBox.XamlRoot).Last();
                popupBorder = TestUtilities.FindDescendents<Border>(popup).Where(e => e.Name == "PopupBorder").Single();
                Log.Comment($"After replacing items with taller rows and reopening: InitialHeight={initialActualHeight}, ReopenedHeight={popupBorder.ActualHeight}");
                Verify.IsTrue(dynamicComboBox.IsDropDownOpen);
                Verify.IsGreaterThan(popupBorder.ActualHeight, initialActualHeight + 40.0,
                    "Replacing items and reopening should invalidate cached heights and grow the popup.");

                dynamicComboBox.IsDropDownOpen = false;
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // Scenario: A page has a two-way x:Bind between ComboBox.SelectedItem and an enum dependency property. An item
        //   is selected, then the property is set.
        // Expected: The property and the selection follow each other.
        // Failure means: The code the XAML compiler generated passes the same value back and forth, because every new box
        //   of an enum value counts as a change, until the stack overflows.
        [TestMethod]
        public void VerifyTwoWayBindingToEnumProperty()
        {
            RunOnUIThread.Execute(() =>
            {
                var page = new ComboBoxPage();
                Content = page;
                Content.UpdateLayout();

                var comboBox = (ComboBox)page.FindName("EnumComboBox");
                Verify.AreEqual(0, comboBox.SelectedIndex);

                comboBox.SelectedIndex = 1;
                Verify.AreEqual(ComboBoxPageOption.Second, page.SelectedOption);
                Verify.AreEqual(ComboBoxPageOption.Second, (ComboBoxPageOption)comboBox.SelectedItem);
                Verify.AreEqual(1, comboBox.SelectedIndex);

                page.SelectedOption = ComboBoxPageOption.Third;
                Verify.AreEqual(ComboBoxPageOption.Third, page.SelectedOption);
                Verify.AreEqual(ComboBoxPageOption.Third, (ComboBoxPageOption)comboBox.SelectedItem);
                Verify.AreEqual(2, comboBox.SelectedIndex);
            });
        }

        private class GroupedItemGroup : ObservableCollection<string>
        {
            public string Key { get; set; }
            public GroupedItemGroup(string key, IEnumerable<string> items) : base(items) => Key = key;
        }

        private partial class AlternatingGroupHeaderTemplateSelector : DataTemplateSelector
        {
            public DataTemplate PrimaryTemplate { get; set; }
            public DataTemplate SecondaryTemplate { get; set; }
            protected override DataTemplate SelectTemplateCore(object item) => SelectTemplateCore(item, null);
            protected override DataTemplate SelectTemplateCore(object item, DependencyObject container) =>
                (item is GroupedItemGroup group && group.Key == "Vegetables") ? SecondaryTemplate : PrimaryTemplate;
        }

        private partial class CustomComboBoxGroupStyleSelector : GroupStyleSelector
        {
            public GroupStyle PrimaryStyle { get; set; }
            public GroupStyle SecondaryStyle { get; set; }
            protected override GroupStyle SelectGroupStyleCore(object group, uint level) =>
                (group is ICollectionViewGroup cvg && cvg.Group is GroupedItemGroup g && g.Key == "Vegetables") ? SecondaryStyle : PrimaryStyle;
        }

        private static CollectionViewSource CreateGroupedSource(bool includeEmptyGroup = false)
        {
            var groups = new ObservableCollection<GroupedItemGroup>
            {
                new GroupedItemGroup("Fruits", new[] { "Apple", "Banana" }),
                new GroupedItemGroup("Vegetables", new[] { "Carrot", "Broccoli" }),
            };
            if (includeEmptyGroup) groups.Add(new GroupedItemGroup("EmptyGroup", Array.Empty<string>()));
            groups.Add(new GroupedItemGroup("Grains", new[] { "Rice", "Oats" }));
            return new CollectionViewSource { Source = groups, IsSourceGrouped = true };
        }

        private static DataTemplate CreateHeaderTemplate(string prefix = "")
        {
            string textBinding = string.IsNullOrEmpty(prefix)
                ? "<TextBlock Text='{Binding Key}'/>"
                : $"<StackPanel Orientation='Horizontal'><TextBlock Text='{prefix}'/><TextBlock Text='{{Binding Key}}'/></StackPanel>";
            return (DataTemplate)XamlReader.Load($"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>{textBinding}</DataTemplate>");
        }

        [TestMethod]
        public void VerifyGroupedComboBoxRendersGroupHeadersAndSelection()
        {
            ComboBox comboBox = null;
            RunOnUIThread.Execute(() =>
            {
                comboBox = new ComboBox { Width = 260, ItemsSource = CreateGroupedSource().View };
                comboBox.GroupStyle.Add(new GroupStyle { HeaderTemplate = CreateHeaderTemplate() });
                Content = comboBox;
                Content.UpdateLayout();
                comboBox.SelectedIndex = 2;
                Content.UpdateLayout();
                Verify.AreEqual(2, comboBox.SelectedIndex);
                Verify.AreEqual("Carrot", comboBox.SelectedItem);
                Verify.AreEqual("Carrot", comboBox.SelectionBoxItem);
                comboBox.IsDropDownOpen = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(comboBox.IsGrouping);
                Verify.IsTrue(comboBox.ItemsPanelRoot is ItemsStackPanel, $"Expected ItemsStackPanel, got {comboBox.ItemsPanelRoot?.GetType().Name}.");
                Verify.AreEqual(6, TestUtilities.FindDescendents<ComboBoxItem>(comboBox.ItemsPanelRoot).Count());
                var headers = comboBox.ItemsPanelRoot.Children.OfType<ContentControl>().Where(c => !(c is ComboBoxItem)).ToList();
                Verify.AreEqual(3, headers.Count);
                foreach (var h in headers)
                {
                    Verify.IsFalse(h.IsTabStop);
                    Verify.AreEqual(new Thickness(16, 8, 16, 4), h.Padding);
                }
                var texts = headers.SelectMany(h => TestUtilities.FindDescendents<TextBlock>(h)).Select(tb => tb.Text).ToList();
                Verify.IsTrue(texts.Contains("Fruits") && texts.Contains("Vegetables") && texts.Contains("Grains"));
                comboBox.SelectedIndex = 5;
                comboBox.IsDropDownOpen = false;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() => { Verify.AreEqual(5, comboBox.SelectedIndex); Verify.AreEqual("Oats", comboBox.SelectedItem); Verify.AreEqual("Oats", comboBox.SelectionBoxItem); });
        }

        [TestMethod]
        public void VerifyGroupedComboBoxGroupStyleFeatures()
        {
            ComboBox comboBox = null;
            RunOnUIThread.Execute(() =>
            {
                var customHeaderStyle = (Style)XamlReader.Load("<Style xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' TargetType='ContentControl'><Setter Property='IsTabStop' Value='False'/><Setter Property='Padding' Value='16,10,16,6'/></Style>");
                var selector = new AlternatingGroupHeaderTemplateSelector { PrimaryTemplate = CreateHeaderTemplate("P:"), SecondaryTemplate = CreateHeaderTemplate("S:") };
                comboBox = new ComboBox { Width = 260, ItemsSource = CreateGroupedSource(includeEmptyGroup: true).View };
                comboBox.GroupStyle.Add(new GroupStyle { HeaderTemplateSelector = selector, HeaderContainerStyle = customHeaderStyle, HidesIfEmpty = true });
                Content = comboBox;
                Content.UpdateLayout();
                comboBox.IsDropDownOpen = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(comboBox.IsGrouping);
                var headers = comboBox.ItemsPanelRoot.Children.OfType<ContentControl>().Where(c => !(c is ComboBoxItem) && c.Visibility == Visibility.Visible).ToList();
                Verify.AreEqual(3, headers.Count);
                foreach (var h in headers) Verify.AreEqual(new Thickness(16, 10, 16, 6), h.Padding);
                var joined = string.Join("|", headers.Select(h => string.Concat(TestUtilities.FindDescendents<TextBlock>(h).Select(tb => tb.Text))));
                Verify.IsTrue(joined.Contains("P:Fruits") && joined.Contains("S:Vegetables") && !joined.Contains("EmptyGroup"), $"Unexpected headers: '{joined}'.");

                comboBox.IsDropDownOpen = false;
                comboBox.GroupStyle.Clear();
                comboBox.GroupStyleSelector = new CustomComboBoxGroupStyleSelector
                {
                    PrimaryStyle = new GroupStyle { HeaderTemplate = CreateHeaderTemplate("GS1:"), HidesIfEmpty = true },
                    SecondaryStyle = new GroupStyle { HeaderTemplate = CreateHeaderTemplate("GS2:"), HidesIfEmpty = true },
                };
                comboBox.IsDropDownOpen = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(comboBox.IsGrouping);
                var headers = comboBox.ItemsPanelRoot.Children.OfType<ContentControl>().Where(c => !(c is ComboBoxItem) && c.Visibility == Visibility.Visible).ToList();
                var joined = string.Join("|", headers.Select(h => string.Concat(TestUtilities.FindDescendents<TextBlock>(h).Select(tb => tb.Text))));
                Verify.IsTrue(joined.Contains("GS1:Fruits") && joined.Contains("GS2:Vegetables"), $"Unexpected selector headers: '{joined}'.");
                comboBox.IsDropDownOpen = false;
            });
            IdleSynchronizer.Wait();
        }

        [TestMethod]
        public void VerifyGroupedComboBoxEditableAndNonSelectableHeaders()
        {
            ComboBox comboBox = null;
            RunOnUIThread.Execute(() =>
            {
                comboBox = new ComboBox { Width = 260, IsEditable = true, ItemsSource = CreateGroupedSource().View };
                comboBox.GroupStyle.Add(new GroupStyle { HeaderTemplate = CreateHeaderTemplate() });
                Content = comboBox;
                Content.UpdateLayout();
                comboBox.SelectedIndex = 3;
                Content.UpdateLayout();
                Verify.AreEqual("Broccoli", comboBox.Text);
                comboBox.IsDropDownOpen = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(comboBox.IsGrouping && comboBox.ItemsPanelRoot is ItemsStackPanel);
                var headers = comboBox.ItemsPanelRoot.Children.OfType<ContentControl>().Where(c => !(c is ComboBoxItem)).ToList();
                Verify.AreEqual(3, headers.Count);
                foreach (var h in headers) { Verify.IsFalse(h is SelectorItem); Verify.IsFalse(h.IsTabStop); }
                comboBox.SelectedIndex = 0;
                comboBox.IsDropDownOpen = false;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() => { Verify.AreEqual("Apple", comboBox.SelectedItem); Verify.AreEqual("Apple", comboBox.Text); });
        }

        [TestMethod]
        public void VerifyGroupedComboBoxDynamicSourceAndGroupingSwitch()
        {
            ComboBox comboBox = null;
            ObservableCollection<GroupedItemGroup> groups = null;
            RunOnUIThread.Execute(() =>
            {
                comboBox = new ComboBox { Width = 260, ItemsSource = new[] { "One", "Two", "Three" } };
                Content = comboBox;
                Content.UpdateLayout();
                comboBox.IsDropDownOpen = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() => { Verify.IsFalse(comboBox.IsGrouping); Verify.IsTrue(comboBox.ItemsPanelRoot is CarouselPanel); comboBox.IsDropDownOpen = false; });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var cvs = CreateGroupedSource();
                groups = (ObservableCollection<GroupedItemGroup>)cvs.Source;
                comboBox.GroupStyle.Add(new GroupStyle { HeaderTemplate = CreateHeaderTemplate() });
                comboBox.ItemsSource = cvs.View;
                comboBox.IsDropDownOpen = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(comboBox.IsGrouping && comboBox.ItemsPanelRoot is ItemsStackPanel);
                groups[0].Add("Cherry");
                groups.Add(new GroupedItemGroup("Dairy", new[] { "Milk" }));
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(8, comboBox.Items.Count);
                Verify.AreEqual(4, comboBox.ItemsPanelRoot.Children.OfType<ContentControl>().Count(c => !(c is ComboBoxItem)));
                comboBox.IsDropDownOpen = false;
                comboBox.ItemsSource = new[] { "Alpha", "Beta" };
                comboBox.IsDropDownOpen = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() => { Verify.IsFalse(comboBox.IsGrouping); Verify.IsTrue(comboBox.ItemsPanelRoot is CarouselPanel); comboBox.IsDropDownOpen = false; });
            IdleSynchronizer.Wait();
        }

        [TestMethod]
        public void VerifyGroupedComboBoxPopupSizingAndUIA()
        {
            ComboBox comboBox = null;
            RunOnUIThread.Execute(() =>
            {
                var groups = new ObservableCollection<GroupedItemGroup>();
                for (int g = 0; g < 8; g++) groups.Add(new GroupedItemGroup($"Category {g}", Enumerable.Range(0, 5).Select(i => $"Group {g} Item {i}")));
                comboBox = new ComboBox { Width = 260, MaxDropDownHeight = 200, ItemsSource = new CollectionViewSource { Source = groups, IsSourceGrouped = true }.View };
                comboBox.GroupStyle.Add(new GroupStyle { HeaderTemplate = CreateHeaderTemplate() });
                Content = comboBox;
                Content.UpdateLayout();
                comboBox.IsDropDownOpen = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(comboBox.IsGrouping);
                var popup = VisualTreeHelper.GetOpenPopupsForXamlRoot(comboBox.XamlRoot).Last();
                var popupBorder = TestUtilities.FindDescendents<Border>(popup).Single(e => e.Name == "PopupBorder");
                var scrollViewer = TestUtilities.FindDescendents<ScrollViewer>(popup).Single(e => e.Name == "ScrollViewer");
                Verify.IsTrue(popupBorder.ActualHeight <= 210.0, $"Expected popup height <= 210, got {popupBorder.ActualHeight}.");
                Verify.IsTrue(scrollViewer.ScrollableHeight > 0.0, $"Expected ScrollableHeight > 0, got {scrollViewer.ScrollableHeight}.");

                var peer = FrameworkElementAutomationPeer.CreatePeerForElement(comboBox);
                Verify.IsNotNull(peer);
                var children = peer.GetChildren();
                Verify.IsNotNull(children);
                var groupPeers = children.Where(c => c.GetAutomationControlType() == AutomationControlType.Group).ToList();
                Verify.IsTrue(groupPeers.Count >= 2, $"Expected Group header peers in UIA, got {groupPeers.Count}.");
                Verify.AreEqual("Category 0", groupPeers[0].GetName(), "First Group peer must expose its header name.");
                Verify.AreEqual("Category 1", groupPeers[1].GetName(), "Second Group peer must expose its header name in order.");
                var group0Items = groupPeers[0].GetChildren().Where(c => c.GetAutomationControlType() == AutomationControlType.ListItem).ToList();
                Verify.IsTrue(group0Items.Count > 0, "Group 0 peer must contain its realized ListItem peers.");
                Verify.AreEqual("Group 0 Item 0", group0Items[0].GetName(), "Group 0 must contain its own items in order.");

                comboBox.IsDropDownOpen = false;
                comboBox.IsEditable = true;
                comboBox.SelectedIndex = 35;
                comboBox.IsDropDownOpen = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var popup = VisualTreeHelper.GetOpenPopupsForXamlRoot(comboBox.XamlRoot).Last();
                var scrollViewer = TestUtilities.FindDescendents<ScrollViewer>(popup).Single(e => e.Name == "ScrollViewer");
                scrollViewer.ChangeView(null, scrollViewer.ScrollableHeight, null, true);
                comboBox.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() => { comboBox.IsDropDownOpen = false; comboBox.SelectedIndex = -1; });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => { comboBox.IsDropDownOpen = true; });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var popup = VisualTreeHelper.GetOpenPopupsForXamlRoot(comboBox.XamlRoot).Last();
                var scrollViewer = TestUtilities.FindDescendents<ScrollViewer>(popup).Single(e => e.Name == "ScrollViewer");
                Verify.IsLessThanOrEqual(scrollViewer.VerticalOffset, 1.0, $"Expected unselected editable grouped dropdown to reopen at top, got {scrollViewer.VerticalOffset}.");
                comboBox.IsDropDownOpen = false;
            });
            IdleSynchronizer.Wait();
        }

        private partial class CustomGroupedComboBoxItem : ComboBoxItem { }

        private partial class DerivedGroupedComboBox : ComboBox
        {
            public int GetContainerCallCount { get; private set; }
            public bool PreparedReceivedCustomContainer { get; private set; }
            protected override DependencyObject GetContainerForItemOverride() { GetContainerCallCount++; return new CustomGroupedComboBoxItem(); }
            protected override void PrepareContainerForItemOverride(DependencyObject element, object item)
            {
                PreparedReceivedCustomContainer = element is CustomGroupedComboBoxItem;
                base.PrepareContainerForItemOverride(element, item);
            }
        }

        private class GroupedComboBoxItemGroup : ObservableCollection<ComboBoxItem>
        {
            public string Key { get; set; }
            public GroupedComboBoxItemGroup(string key, IEnumerable<ComboBoxItem> items) : base(items) => Key = key;
        }

        [TestMethod]
        public void VerifyGroupedComboBoxItemsPanelOwnershipAndTemplateBinding()
        {
            ComboBox basedOnComboBox = null, carouselStyleComboBox = null, switchingComboBox = null;
            RunOnUIThread.Execute(() =>
            {
                var basedOnStyle = new Style(typeof(ComboBox)) { BasedOn = (Style)Application.Current.Resources["DefaultComboBoxStyle"] };
                basedOnStyle.Setters.Add(new Setter(Control.FontSizeProperty, 14.0));
                basedOnComboBox = new ComboBox { Width = 260, Style = basedOnStyle, ItemsSource = CreateGroupedSource().View };
                basedOnComboBox.GroupStyle.Add(new GroupStyle { HeaderTemplate = CreateHeaderTemplate() });
                Content = basedOnComboBox;
                Content.UpdateLayout();
                basedOnComboBox.IsDropDownOpen = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(basedOnComboBox.ItemsPanelRoot is ItemsStackPanel, $"Explicit BasedOn style must use ItemsStackPanel on first open, got {basedOnComboBox.ItemsPanelRoot?.GetType().Name}.");
                Verify.AreEqual(DependencyProperty.UnsetValue, basedOnComboBox.ReadLocalValue(ItemsControl.ItemsPanelProperty), "Grouping fallback must not write a local ItemsPanel value.");
                basedOnComboBox.IsDropDownOpen = false;

                var explicitCarouselStyle = (Style)XamlReader.Load("<Style xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' TargetType='ComboBox'><Setter Property='ItemsPanel'><Setter.Value><ItemsPanelTemplate><CarouselPanel/></ItemsPanelTemplate></Setter.Value></Setter></Style>");
                carouselStyleComboBox = new ComboBox { Width = 260, Style = explicitCarouselStyle, ItemsSource = CreateGroupedSource().View };
                carouselStyleComboBox.GroupStyle.Add(new GroupStyle { HeaderTemplate = CreateHeaderTemplate() });
                Content = carouselStyleComboBox;
                Content.UpdateLayout();
                carouselStyleComboBox.IsDropDownOpen = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(carouselStyleComboBox.ItemsPanelRoot is CarouselPanel, $"App Style setting CarouselPanel must be respected, got {carouselStyleComboBox.ItemsPanelRoot?.GetType().Name}.");
                carouselStyleComboBox.IsDropDownOpen = false;

                switchingComboBox = new ComboBox { Width = 260, ItemsSource = CreateGroupedSource().View };
                switchingComboBox.GroupStyle.Add(new GroupStyle { HeaderTemplate = CreateHeaderTemplate() });
                Content = switchingComboBox;
                Content.UpdateLayout();
                switchingComboBox.IsDropDownOpen = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() => { Verify.IsTrue(switchingComboBox.ItemsPanelRoot is ItemsStackPanel); switchingComboBox.IsDropDownOpen = false; });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var laterStyle = new Style(typeof(ComboBox)) { BasedOn = (Style)Application.Current.Resources["DefaultComboBoxStyle"] };
                laterStyle.Setters.Add(new Setter(ItemsControl.ItemsPanelProperty, (ItemsPanelTemplate)XamlReader.Load("<ItemsPanelTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><ItemsStackPanel AreStickyGroupHeadersEnabled='False' GroupPadding='4,4,4,4'/></ItemsPanelTemplate>")));
                switchingComboBox.Style = laterStyle;
                Content.UpdateLayout();
                switchingComboBox.IsDropDownOpen = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var isp = switchingComboBox.ItemsPanelRoot as ItemsStackPanel;
                Verify.IsNotNull(isp);
                Verify.AreEqual(new Thickness(4, 4, 4, 4), isp.GroupPadding, "Style applied while grouped must not be masked by a local value.");
                switchingComboBox.IsDropDownOpen = false;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                switchingComboBox.ItemsPanel = (ItemsPanelTemplate)XamlReader.Load("<ItemsPanelTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><StackPanel/></ItemsPanelTemplate>");
                switchingComboBox.ItemsSource = new[] { "Flat1", "Flat2" };
                switchingComboBox.IsDropDownOpen = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(switchingComboBox.ItemsPanelRoot is StackPanel, $"App ItemsPanel replacement must reach presenter and survive switch to flat, got {switchingComboBox.ItemsPanelRoot?.GetType().Name}.");
                switchingComboBox.IsDropDownOpen = false;
            });
            IdleSynchronizer.Wait();
        }

        [TestMethod]
        public void VerifyGroupedComboBoxFaceplateOverridesAndBottomPlacement()
        {
            ComboBox comboBox = null;
            ObservableCollection<GroupedItemGroup> groups = null;
            RunOnUIThread.Execute(() =>
            {
                var derivedCvs = CreateGroupedSource();
                var derivedGroups = (ObservableCollection<GroupedItemGroup>)derivedCvs.Source;
                var derived = new DerivedGroupedComboBox { Width = 260, ItemsSource = derivedCvs.View };
                derived.GroupStyle.Add(new GroupStyle { HeaderTemplate = CreateHeaderTemplate() });
                Content = derived;
                Content.UpdateLayout();
                derived.SelectedIndex = 1;
                Content.UpdateLayout();
                Verify.IsGreaterThan(derived.GetContainerCallCount, 0, "Derived GetContainerForItemOverride must be invoked.");
                Verify.IsTrue(derived.PreparedReceivedCustomContainer, "PrepareContainerForItemOverride must receive the override container.");
                Verify.AreEqual("Banana", derived.SelectionBoxItem);

                int callsBeforeAppend = derived.GetContainerCallCount;
                for (int i = 0; i < 5; i++) derivedGroups[2].Add($"Extra{i}");
                Content.UpdateLayout();
                Verify.AreEqual(callsBeforeAppend, derived.GetContainerCallCount, "Appending items after SelectedIndex while closed must not rebuild the faceplate.");

                var ownCvs = new CollectionViewSource { Source = new ObservableCollection<GroupedComboBoxItemGroup> { new GroupedComboBoxItemGroup("G1", new[] { new ComboBoxItem { Content = "OwnItem1" } }) }, IsSourceGrouped = true };
                var itemContainerStyle = (Style)XamlReader.Load("<Style xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' TargetType='ComboBoxItem'><Setter Property='ContentTemplate'><Setter.Value><DataTemplate><TextBlock Text='{Binding}' FontWeight='Bold'/></DataTemplate></Setter.Value></Setter></Style>");
                var ownComboBox = new ComboBox { Width = 260, ItemsSource = ownCvs.View, ItemContainerStyle = itemContainerStyle };
                ownComboBox.GroupStyle.Add(new GroupStyle { HeaderTemplate = CreateHeaderTemplate() });
                Content = ownComboBox;
                Content.UpdateLayout();
                ownComboBox.SelectedIndex = 0;
                Content.UpdateLayout();
                Verify.IsNotNull(ownComboBox.SelectionBoxItemTemplate, "Own-container ComboBoxItem should be prepared with ItemContainerStyle ContentTemplate before opening.");

                var cvs = CreateGroupedSource();
                groups = (ObservableCollection<GroupedItemGroup>)cvs.Source;
                comboBox = new ComboBox { Width = 260, MaxDropDownHeight = 500, VerticalAlignment = VerticalAlignment.Bottom, ItemsSource = cvs.View };
                comboBox.GroupStyle.Add(new GroupStyle { HeaderTemplate = CreateHeaderTemplate() });
                Content = new Grid { Children = { comboBox } };
                Content.UpdateLayout();
                comboBox.SelectedIndex = 1;
                comboBox.IsDropDownOpen = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() => { comboBox.IsDropDownOpen = false; });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                groups[0].RemoveAt(0);
                Content.UpdateLayout();
                Verify.AreEqual(0, comboBox.SelectedIndex);
                Verify.AreEqual("Banana", comboBox.SelectedItem);
                Verify.AreEqual("Banana", comboBox.SelectionBoxItem, "Closed faceplate must show the surviving selected item.");
                groups.RemoveAt(2);
                groups.RemoveAt(1);
                comboBox.IsDropDownOpen = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var popup = VisualTreeHelper.GetOpenPopupsForXamlRoot(comboBox.XamlRoot).Last();
                var popupBorder = TestUtilities.FindDescendents<Border>(popup).Single(e => e.Name == "PopupBorder");
                var cbTopLeft = comboBox.TransformToVisual(null).TransformPoint(new global::Windows.Foundation.Point(0, 0));
                var popupTopLeft = popupBorder.TransformToVisual(null).TransformPoint(new global::Windows.Foundation.Point(0, 0));
                Verify.IsTrue(popupTopLeft.Y + popupBorder.ActualHeight >= cbTopLeft.Y && popupTopLeft.Y <= cbTopLeft.Y + comboBox.ActualHeight, "Short grouped dropdown near bottom must stay anchored with no gap.");
                comboBox.IsDropDownOpen = false;

                var tallGroups = new ObservableCollection<GroupedItemGroup>();
                for (int g = 0; g < 6; g++) tallGroups.Add(new GroupedItemGroup($"Group {g}", Enumerable.Range(0, 4).Select(i => $"G{g} Item {i}")));
                comboBox = new ComboBox { Width = 260, IsEditable = true, MaxDropDownHeight = 400, VerticalAlignment = VerticalAlignment.Bottom, Margin = new Thickness(0, 0, 0, 150), ItemsSource = new CollectionViewSource { Source = tallGroups, IsSourceGrouped = true }.View };
                comboBox.GroupStyle.Add(new GroupStyle { HeaderTemplate = CreateHeaderTemplate() });
                Content = new Grid { Children = { comboBox } };
                Content.UpdateLayout();
                comboBox.IsDropDownOpen = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var popup = VisualTreeHelper.GetOpenPopupsForXamlRoot(comboBox.XamlRoot).Last();
                var popupBorder = TestUtilities.FindDescendents<Border>(popup).Single(e => e.Name == "PopupBorder");
                var cbTop = comboBox.TransformToVisual(null).TransformPoint(new global::Windows.Foundation.Point(0, 0)).Y;
                var popupTop = popupBorder.TransformToVisual(null).TransformPoint(new global::Windows.Foundation.Point(0, 0)).Y;
                Verify.IsTrue(popupTop < cbTop, $"Editable grouped ComboBox with 150px below and ample room above must open upward (cbTop={cbTop}, popupTop={popupTop}).");
                Verify.IsGreaterThan(popupBorder.ActualHeight, 200.0, $"Upward-opened editable grouped dropdown must not be clipped to 150px (ActualHeight={popupBorder.ActualHeight}).");
                comboBox.IsDropDownOpen = false;
            });
            IdleSynchronizer.Wait();
        }

        private ComboBox SetupComboBox(bool useContent = true)
        {
            ComboBox comboBox = null;
            RunOnUIThread.Execute(() =>
            {
                comboBox = new ComboBox();
                comboBox.Items.Add("Item 1");
                comboBox.Items.Add("Item 2");
                comboBox.Items.Add("Item 3");
                comboBox.Items.Add("Item 4");
                comboBox.Items.Add("Item 5");
                comboBox.Items.Add("Item 6");
                if (useContent)
                {
                    Content = comboBox;
                    Content.UpdateLayout();
                }
            });
            if(!useContent)
            {
                TestUtilities.SetAsVisualTreeRoot(comboBox);
            }
            Verify.IsNotNull(comboBox);
            return comboBox;
        }

        private ComboBox CreateComboBoxWithItems(EventHandler<object> dropDownOpened = null)
        {
            var comboBox = new ComboBox();
            if (dropDownOpened != null)
            {
                comboBox.DropDownOpened += dropDownOpened;
            }
            comboBox.Items.Add("Item 1");
            comboBox.Items.Add("Item 2");
            Content = comboBox;
            Content.UpdateLayout();
            return comboBox;
        }

        private static Border GetDropDownBorder(ComboBox comboBox) =>
            TestUtilities.FindDescendents<Border>(VisualTreeHelper.GetOpenPopupsForXamlRoot(comboBox.XamlRoot).Last()).Where(e => e.Name == "PopupBorder").Single();

        private static SystemBackdropElement GetDropDownBackdrop(ComboBox comboBox) =>
            TestUtilities.FindDescendents<SystemBackdropElement>(GetDropDownBorder(comboBox)).Single();

        // For a template that has no PopupBackdrop: PopupBorder draws ComboBoxDropDownBackground, and its default isn't transparent.
        private void VerifyDropDownWithoutBackdropDrawsBackground(Func<ComboBox> createComboBox)
        {
            foreach (bool useAppBackground in new[] { false, true })
            {
                ComboBox comboBox = null;
                SolidColorBrush appBackground = null;
                RunOnUIThread.Execute(() =>
                {
                    comboBox = createComboBox();
                    if (useAppBackground)
                    {
                        appBackground = new SolidColorBrush(global::Windows.UI.Color.FromArgb(0x80, 0xFF, 0, 0));
                        comboBox.Resources["ComboBoxDropDownBackground"] = appBackground;
                    }
                    comboBox.Items.Add("Item 1");
                    comboBox.Items.Add("Item 2");
                    Content = comboBox;
                    Content.UpdateLayout();
                    comboBox.IsDropDownOpen = true;
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var popup = VisualTreeHelper.GetOpenPopupsForXamlRoot(comboBox.XamlRoot).Last();
                    var popupBorder = TestUtilities.FindDescendents<Border>(popup).Where(e => e.Name == "PopupBorder").Single();
                    Verify.AreEqual(0, TestUtilities.FindDescendents<SystemBackdropElement>(popup).Count, "The template should have no backdrop.");
                    if (useAppBackground)
                    {
                        Verify.AreEqual<Brush>(appBackground, popupBorder.Background, "The app's dropdown background should be drawn as is.");
                    }
                    else
                    {
                        Verify.IsFalse(popupBorder.Background == null || popupBorder.Background is SolidColorBrush brush && brush.Color.A == 0, "Without a backdrop the default dropdown background shouldn't be transparent.");
                    }
                    comboBox.IsDropDownOpen = false;
                });
                IdleSynchronizer.Wait();
            }
        }

        private partial class ThemeRecordingBackdrop : SystemBackdrop
        {
            // The targets are managed wrappers of native backdrop link targets. Keep them alive so their finalizer doesn't
            // release the native objects on the finalizer thread (see CommandBarFlyoutCoverageTests.RecordingBackdrop).
            private static readonly List<object> s_keepAlive = new List<object>();

            private ICompositionSupportsSystemBackdrop _target;
            private XamlRoot _xamlRoot;

            public SystemBackdropTheme? Theme => _target != null ? GetDefaultSystemBackdropConfiguration(_target, _xamlRoot)?.Theme : null;

            protected override void OnTargetConnected(ICompositionSupportsSystemBackdrop connectedTarget, XamlRoot xamlRoot)
            {
                lock (s_keepAlive) { s_keepAlive.Add(connectedTarget); }
                base.OnTargetConnected(connectedTarget, xamlRoot);
                _target = connectedTarget;
                _xamlRoot = xamlRoot;
            }

            protected override void OnTargetDisconnected(ICompositionSupportsSystemBackdrop disconnectedTarget)
            {
                lock (s_keepAlive) { s_keepAlive.Add(disconnectedTarget); }
                base.OnTargetDisconnected(disconnectedTarget);
                _target = null;
            }
        }
    }
}
