// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using MUXControlsTestApp.Utilities;
using Microsoft.UI.Composition;
using Microsoft.UI.Composition.SystemBackdrops;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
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

        // Scenario: Open a ComboBox with 20 entries in Items, close it, replace every entry, and open it again.
        // Expected: The list opens again and shows the new entries in order.
        // Failure means: CarouselPanel::OnItemsReplace left rows of replaced entries in the panel, which ends the
        //   app with an access violation when the list opens again.
        [TestMethod]
        public void VerifyComboBoxReopensAfterReplacingItems()
        {
            VerifyReopenAfterReplacingEntries(useItemsSource: false);
        }

        // Scenario: Same as VerifyComboBoxReopensAfterReplacingItems, with an ObservableCollection as ItemsSource.
        // Expected: The list opens again and shows the new entries in order.
        // Failure means: Same cause, but the app ends with an ArgumentOutOfRangeException from the collection.
        [TestMethod]
        public void VerifyComboBoxReopensAfterReplacingItemsSourceEntries()
        {
            VerifyReopenAfterReplacingEntries(useItemsSource: true);
        }

        private void VerifyReopenAfterReplacingEntries(bool useItemsSource)
        {
            const int entryCount = 20;
            ComboBox comboBox = null;
            var entries = new ObservableCollection<string>();

            RunOnUIThread.Execute(() =>
            {
                comboBox = new ComboBox
                {
                    Width = 280,
                    Margin = new Thickness(24),
                };
                for (int i = 0; i < entryCount; i++)
                {
                    if (useItemsSource)
                    {
                        entries.Add($"Old {i}");
                    }
                    else
                    {
                        comboBox.Items.Add($"Old {i}");
                    }
                }
                if (useItemsSource)
                {
                    comboBox.ItemsSource = entries;
                }

                Content = comboBox;
                Content.UpdateLayout();
                comboBox.IsDropDownOpen = true;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(comboBox.IsDropDownOpen);
                comboBox.IsDropDownOpen = false;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            bool canReopen = false;
            RunOnUIThread.Execute(() =>
            {
                var panel = comboBox.ItemsPanelRoot;
                int rowCount = panel.Children.Count;
                Verify.IsGreaterThan(rowCount, 1);

                for (int i = 0; i < entryCount; i++)
                {
                    if (useItemsSource)
                    {
                        entries[i] = $"New {i}";
                    }
                    else
                    {
                        comboBox.Items[i] = $"New {i}";
                    }
                }

                int staleRowCount = panel.Children.Count(row => comboBox.IndexFromContainer(row) == -1);
                Log.Comment($"Rows before replacing: {rowCount}, after: {panel.Children.Count}, of replaced entries: {staleRowCount}");
                Verify.AreEqual(0, staleRowCount, "The list must not keep rows of entries that were replaced.");
                Verify.AreEqual(rowCount, panel.Children.Count, "Each replaced entry must get a new row in the place of its old one.");
                canReopen = staleRowCount == 0 && rowCount == panel.Children.Count;
            });

            if (!canReopen)
            {
                // Opening the list in this state ends the test process.
                RunOnUIThread.Execute(() =>
                {
                    Content = null;
                });
                return;
            }

            RunOnUIThread.Execute(() =>
            {
                comboBox.IsDropDownOpen = true;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(comboBox.IsDropDownOpen, "The list should open again after its entries were replaced.");

                var rows = comboBox.ItemsPanelRoot.Children.OfType<ComboBoxItem>().ToList();
                Verify.IsGreaterThan(rows.Count, 1);
                for (int i = 0; i < rows.Count; i++)
                {
                    Verify.AreEqual(i, comboBox.IndexFromContainer(rows[i]), "Rows should be in the order of the entries, from the first one.");
                    Verify.AreEqual($"New {i}", rows[i].Content as string);
                }

                comboBox.IsDropDownOpen = false;
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // Scenario: Open and close a ComboBox with string entries, then replace the entry of each row.
        // Expected: For each entry, the old container is cleared once and then the new one is prepared once.
        // Failure means: CarouselPanel::OnItemsReplace prepares the new container too, so a derived ComboBox gets a
        //   second PrepareContainerForItemOverride call, and gets the first one before the old container is cleared.
        [TestMethod]
        public void VerifyComboBoxPreparesReplacedEntryOnce()
        {
            RecordingComboBox comboBox = null;
            var entries = new ObservableCollection<string>(Enumerable.Range(0, 20).Select(i => $"Old {i}"));

            RunOnUIThread.Execute(() =>
            {
                comboBox = new RecordingComboBox { Width = 280, ItemsSource = entries };
            });
            ShowOpenAndCloseComboBox(comboBox);

            RunOnUIThread.Execute(() =>
            {
                int rowCount = comboBox.ItemsPanelRoot.Children.Count;
                Verify.IsGreaterThan(rowCount, 1);

                for (int i = 0; i < rowCount; i++)
                {
                    comboBox.Calls.Clear();
                    entries[i] = $"New {i}";
                    Verify.AreEqual($"Clear Old {i}, Prepare New {i}", string.Join(", ", comboBox.Calls));
                }

                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // Scenario: An app that has ComboBoxItems as entries swaps the first two, reorders three more from the last one
        //   back, and moves the first one down. All are done by writing to the collection, so one item is in it twice for
        //   a moment. The ComboBox has its default panel or a VirtualizingStackPanel.
        // Expected: Every item keeps its row, the rows are in the order of the entries, a moved item can still be
        //   selected, and the list opens again.
        // Failure means: CarouselPanel or OrientedVirtualizingPanel lost the row of an item that was in the collection
        //   twice or put it in the wrong place, or ItemContainerGenerator::UnlinkUnusedContainer cleared an item that is
        //   still in use.
        [TestMethod]
        public void VerifyComboBoxKeepsRowsOfReorderedComboBoxItems()
        {
            VerifyRowsAfterReordering(VirtualizationMode.Recycling, selectedIndex: -1);
            VerifyRowsAfterReordering(VirtualizationMode.Recycling, selectedIndex: 1);
            VerifyRowsAfterReordering(VirtualizationMode.Standard, selectedIndex: -1);
            VerifyRowsAfterReordering(VirtualizationMode.Recycling, selectedIndex: -1, useVirtualizingStackPanel: true);
            VerifyRowsAfterReordering(VirtualizationMode.Standard, selectedIndex: -1, useVirtualizingStackPanel: true);
        }

        private void VerifyRowsAfterReordering(VirtualizationMode mode, int selectedIndex, bool useVirtualizingStackPanel = false)
        {
            Log.Comment($"VirtualizationMode: {mode}, SelectedIndex: {selectedIndex}, VirtualizingStackPanel: {useVirtualizingStackPanel}");
            ComboBox comboBox = null;
            ObservableCollection<ComboBoxItem> entries = null;

            RunOnUIThread.Execute(() =>
            {
                entries = CreateComboBoxItems(40);
                comboBox = new ComboBox { Width = 280, ItemsSource = entries };
                if (useVirtualizingStackPanel)
                {
                    comboBox.ItemsPanel = LoadVirtualizingStackPanelTemplate();
                }
                VirtualizingStackPanel.SetVirtualizationMode(comboBox, mode);
            });
            ShowOpenAndCloseComboBox(comboBox);

            int rowCount = 0;
            bool canReopen = false;
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(useVirtualizingStackPanel, comboBox.ItemsPanelRoot is VirtualizingStackPanel);
                rowCount = comboBox.ItemsPanelRoot.Children.Count;
                Verify.IsGreaterThan(rowCount, 5);
                comboBox.SelectedIndex = selectedIndex;

                var items = entries.ToList();
                entries[0] = items[1];
                entries[1] = items[0];
                canReopen = VerifyRowsMatchEntries(comboBox, entries, rowCount, "after the swap");

                entries[4] = items[2];
                entries[3] = items[4];
                entries[2] = items[3];
                canReopen &= VerifyRowsMatchEntries(comboBox, entries, rowCount, "after the reordering");

                comboBox.SelectedIndex = -1;
                var moved = entries[0];
                entries[5] = moved;
                entries.RemoveAt(0);
                canReopen &= VerifyRowsMatchEntries(comboBox, entries, rowCount - 1, "after moving the first entry down");

                moved.IsSelected = true;
                Verify.AreEqual(4, comboBox.SelectedIndex, "The moved entry should still select itself in the ComboBox.");
                Verify.IsTrue(Equals(moved, comboBox.SelectedItem));

                // A VirtualizingStackPanel would scroll there, away from the rows of the first entries.
                if (canReopen && !useVirtualizingStackPanel)
                {
                    comboBox.SelectedIndex = 25;
                }
            });

            if (canReopen)
            {
                ReopenAndVerifyRows(comboBox, entries);
                RunOnUIThread.Execute(() =>
                {
                    var rows = comboBox.ItemsPanelRoot.Children;
                    for (int i = 0; i < 5; i++)
                    {
                        Verify.IsTrue(rows.Contains(entries[i]), $"Entry {i} should still have its row.");
                    }
                });
            }

            RunOnUIThread.Execute(() =>
            {
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // Scenario: While the list is open, swap two ComboBoxItems and replace a third entry. Close and open the list.
        // Expected: The rows follow the entries at once, and the list opens again.
        // Failure means: CarouselPanel::OnItemsReplace only works while the list is closed.
        [TestMethod]
        public void VerifyComboBoxRowsWhenEntriesChangeWhileOpen()
        {
            ComboBox comboBox = null;
            ObservableCollection<ComboBoxItem> entries = null;

            RunOnUIThread.Execute(() =>
            {
                entries = CreateComboBoxItems(20);
                comboBox = new ComboBox { Width = 280, ItemsSource = entries };
                Content = comboBox;
                Content.UpdateLayout();
            });
            SetIsDropDownOpen(comboBox, true);

            bool canReopen = false;
            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(comboBox.IsDropDownOpen);
                int rowCount = comboBox.ItemsPanelRoot.Children.Count;
                Verify.IsGreaterThan(rowCount, 3);

                var first = entries[0];
                entries[0] = entries[1];
                entries[1] = first;
                entries[2] = new ComboBoxItem { Content = "Replaced" };
                canReopen = VerifyRowsMatchEntries(comboBox, entries, rowCount, "after the changes");

                if (!canReopen)
                {
                    Content = null;
                }
            });
            IdleSynchronizer.Wait();

            if (canReopen)
            {
                SetIsDropDownOpen(comboBox, false);
                ReopenAndVerifyRows(comboBox, entries);
                RunOnUIThread.Execute(() =>
                {
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }

        // Scenario: In a closed ComboBox, move the selected ComboBoxItem from an index that has a row to one that has
        //   none, by writing it to the new index and then a new item to the old one.
        // Expected: The moved item stays selected and keeps its row, the new item gets one, and the list opens again.
        // Failure means: ComboBox::SetContentPresenter removed a container from the generator that is still a row.
        [TestMethod]
        public void VerifyComboBoxRowsWhenSelectedComboBoxItemMoves()
        {
            const int oldIndex = 60;
            ComboBox comboBox = null;
            ObservableCollection<ComboBoxItem> entries = null;

            RunOnUIThread.Execute(() =>
            {
                entries = CreateComboBoxItems(100);
                comboBox = new ComboBox { Width = 280, ItemsSource = entries, SelectedIndex = oldIndex };
            });
            ShowOpenAndCloseComboBox(comboBox);

            bool canReopen = false;
            RunOnUIThread.Execute(() =>
            {
                var rows = comboBox.ItemsPanelRoot.Children;
                int rowCount = rows.Count;
                int newIndex = Enumerable.Range(0, entries.Count).First(i => comboBox.ContainerFromIndex(i) == null);
                var selected = entries[oldIndex];
                Log.Comment($"Rows: {rowCount}, moving entry {oldIndex} to {newIndex}");
                Verify.IsTrue(rows.Contains(selected), "The selected entry should have a row.");
                Verify.IsLessThan(newIndex, oldIndex);

                entries[newIndex] = selected;
                entries[oldIndex] = new ComboBoxItem { Content = "New" };
                canReopen = VerifyRowsMatchEntries(comboBox, entries, rowCount + 1, "after moving the selected entry");
                Verify.AreEqual(newIndex, comboBox.SelectedIndex);
                Verify.IsTrue(Equals(selected, comboBox.SelectedItem));
                Verify.IsTrue(selected.IsSelected, "The row of the moved entry should look selected.");
            });

            if (canReopen)
            {
                ReopenAndVerifyRows(comboBox, entries);
            }

            RunOnUIThread.Execute(() =>
            {
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // Scenario: In a closed ComboBox, replace the entry of a row with a ComboBoxItem that is a child of another
        //   panel, which can't become a row. Then replace that with a valid one.
        // Expected: The valid item gets a row in the right place, and the list opens again.
        // Failure means: CarouselPanel::PlaceRealizedChild left its two lists of rows different after the error.
        [TestMethod]
        public void VerifyComboBoxRecoversFromEntryWithAnotherParent()
        {
            ComboBox comboBox = null;
            ObservableCollection<ComboBoxItem> entries = null;

            RunOnUIThread.Execute(() =>
            {
                entries = CreateComboBoxItems(20);
                comboBox = new ComboBox { Width = 280, ItemsSource = entries };
            });
            ShowOpenAndCloseComboBox(comboBox);

            bool canReopen = false;
            RunOnUIThread.Execute(() =>
            {
                int rowCount = comboBox.ItemsPanelRoot.Children.Count;
                Verify.IsGreaterThan(rowCount, 3);

                var otherPanel = new StackPanel();
                var child = new ComboBoxItem { Content = "Child of another panel" };
                otherPanel.Children.Add(child);
                bool hasFailed = false;
                try
                {
                    entries[2] = child;
                }
                catch (Exception e)
                {
                    hasFailed = true;
                    Log.Comment($"Replacing the entry failed: {e.Message}");
                }
                Verify.IsTrue(hasFailed, "Replacing an entry that has a row with a child of another panel should fail.");
                Verify.IsTrue(otherPanel.Children.Contains(child), "The item should stay in its panel.");

                entries[2] = new ComboBoxItem { Content = "Valid" };
                canReopen = VerifyRowsMatchEntries(comboBox, entries, rowCount, "after replacing it with a valid entry");
            });

            if (canReopen)
            {
                ReopenAndVerifyRows(comboBox, entries);
            }

            RunOnUIThread.Execute(() =>
            {
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // Scenario: Select an entry that has no row but sits before entries that do, in a closed ComboBox that has
        //   ComboBoxItems as entries. The ComboBox then generates a container for its selection box that is not in the
        //   panel. Replace an entry after it, remove that entry, and replace the selected entry.
        // Expected: Only the row of the changed entry changes, the selected entry gets no row, and the list opens again.
        // Failure means: CarouselPanel took the position in the generator for the position in the panel, so it changed
        //   the wrong row, or it added the container of the selection box as a row.
        [TestMethod]
        public void VerifyComboBoxRowsWhenSelectionBoxHasItsOwnContainer()
        {
            ComboBox comboBox = null;
            ObservableCollection<ComboBoxItem> entries = null;

            RunOnUIThread.Execute(() =>
            {
                entries = CreateComboBoxItems(100);
                comboBox = new ComboBox { Width = 280, ItemsSource = entries, SelectedIndex = 60 };
            });
            ShowOpenAndCloseComboBox(comboBox);

            bool canReopen = false;
            RunOnUIThread.Execute(() =>
            {
                var rows = comboBox.ItemsPanelRoot.Children;
                int rowCount = rows.Count;
                int selectedIndex = Enumerable.Range(0, entries.Count).First(i => comboBox.ContainerFromIndex(i) == null);
                int changedIndex = Enumerable.Range(selectedIndex, entries.Count - selectedIndex).FirstOrDefault(i => comboBox.ContainerFromIndex(i) != null);
                Log.Comment($"Rows: {rowCount}, selecting entry {selectedIndex}, changing entry {changedIndex}");
                Verify.IsGreaterThan(changedIndex, selectedIndex, "The test needs a row after an entry that has none.");

                comboBox.SelectedIndex = selectedIndex;
                Verify.IsNotNull(comboBox.ContainerFromIndex(selectedIndex), "The selection box should have generated a container.");
                Verify.IsFalse(rows.Contains(entries[selectedIndex]), "The container of the selection box should not be a row.");

                entries[changedIndex] = new ComboBoxItem { Content = "Replaced" };
                canReopen = VerifyRowsMatchEntries(comboBox, entries, rowCount, "after replacing an entry");
                Verify.IsTrue(rows.Contains(entries[changedIndex]), "The new entry should have the row.");

                entries.RemoveAt(changedIndex);
                canReopen &= VerifyRowsMatchEntries(comboBox, entries, rowCount - 1, "after removing the entry");

                entries[selectedIndex] = new ComboBoxItem { Content = "Selected", IsSelected = true };
                canReopen &= VerifyRowsMatchEntries(comboBox, entries, rowCount - 1, "after replacing the selected entry");
                Verify.IsFalse(rows.Contains(entries[selectedIndex]), "The selected entry should not get a row while the list is closed.");
            });

            if (canReopen)
            {
                ReopenAndVerifyRows(comboBox, entries);
            }

            RunOnUIThread.Execute(() =>
            {
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // Scenario: Select an entry that has no row, as in VerifyComboBoxRowsWhenSelectionBoxHasItsOwnContainer. Insert an
        //   entry between the rows after it, insert one before it, and replace an entry that has a row.
        // Expected: The rows stay in the order of the entries, the selected entry gets no row, and the list opens again.
        // Failure means: CarouselPanel::OnItemsAdd took the position in the generator for the position in the panel, or
        //   the ComboBox no longer knew its selection box container after the indexes had shifted.
        [TestMethod]
        public void VerifyComboBoxRowsWhenEntriesAreInserted()
        {
            const int rowIndex = 60;
            ComboBox comboBox = null;
            ObservableCollection<ComboBoxItem> entries = null;

            RunOnUIThread.Execute(() =>
            {
                entries = CreateComboBoxItems(100);
                comboBox = new ComboBox { Width = 280, ItemsSource = entries, SelectedIndex = rowIndex };
            });
            ShowOpenAndCloseComboBox(comboBox);

            bool canReopen = false;
            RunOnUIThread.Execute(() =>
            {
                var rows = comboBox.ItemsPanelRoot.Children;
                int rowCount = rows.Count;
                int selectedIndex = Enumerable.Range(0, entries.Count).First(i => comboBox.ContainerFromIndex(i) == null);
                var selected = entries[selectedIndex];
                Log.Comment($"Rows: {rowCount}, selecting entry {selectedIndex}");
                Verify.IsTrue(rows.Contains(entries[rowIndex]), "The entry that was selected should have a row.");
                Verify.IsLessThan(selectedIndex, rowIndex);

                comboBox.SelectedIndex = selectedIndex;

                entries.Insert(rowIndex + 1, new ComboBoxItem { Content = "Inserted" });
                canReopen = VerifyRowsMatchEntries(comboBox, entries, rowCount + 1, "after inserting between the rows");

                entries.Insert(0, new ComboBoxItem { Content = "First" });
                canReopen &= VerifyRowsMatchEntries(comboBox, entries, rowCount + 1, "after inserting before the rows");

                entries[rowIndex + 2] = new ComboBoxItem { Content = "Replaced" };
                canReopen &= VerifyRowsMatchEntries(comboBox, entries, rowCount + 1, "after replacing the inserted entry");

                Verify.AreEqual(selectedIndex + 1, comboBox.SelectedIndex);
                Verify.IsFalse(rows.Contains(selected), "The selected entry should not get a row while the list is closed.");
            });

            if (canReopen)
            {
                ReopenAndVerifyRows(comboBox, entries);
            }

            RunOnUIThread.Execute(() =>
            {
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // Scenario: Insert a new first entry while the rows at the top are not in view, so it gets no row. Select it, replace
        //   it, and select an entry that has a row again.
        // Expected: The selection box shows the first entry, which gets no row and loses its container when the selection
        //   moves on. The list opens again.
        // Failure means: ComboBox::SetContentPresenter didn't remember the container it generated for index 0, so
        //   CarouselPanel added it as a row, or it stayed in the generator without one.
        [TestMethod]
        public void VerifyComboBoxRowsWhenFirstEntryHasNoRow()
        {
            const int rowIndex = 60;
            ComboBox comboBox = null;
            ObservableCollection<ComboBoxItem> entries = null;

            RunOnUIThread.Execute(() =>
            {
                entries = CreateComboBoxItems(100);
                comboBox = new ComboBox { Width = 280, ItemsSource = entries, SelectedIndex = rowIndex };
            });
            ShowOpenAndCloseComboBox(comboBox);

            bool canReopen = false;
            RunOnUIThread.Execute(() =>
            {
                var rows = comboBox.ItemsPanelRoot.Children;
                int rowCount = rows.Count;
                Verify.IsTrue(rows.Contains(entries[rowIndex]), "The selected entry should have a row.");

                entries.Insert(0, new ComboBoxItem { Content = "First" });
                Verify.IsNull(comboBox.ContainerFromIndex(0), "The test needs a first entry that has no row.");

                comboBox.SelectedIndex = 0;
                Verify.IsNotNull(comboBox.ContainerFromIndex(0), "The selection box should have generated a container.");
                Verify.AreEqual("First", comboBox.SelectionBoxItem as string);

                entries[0] = new ComboBoxItem { Content = "Replaced", IsSelected = true };
                canReopen = VerifyRowsMatchEntries(comboBox, entries, rowCount, "after replacing the first entry");
                Verify.AreEqual(0, comboBox.SelectedIndex);
                Verify.AreEqual("Replaced", comboBox.SelectionBoxItem as string);

                comboBox.SelectedIndex = rowIndex + 1;
                Verify.IsNull(comboBox.ContainerFromIndex(0), "The selection box no longer needs the container of the first entry.");
                canReopen &= VerifyRowsMatchEntries(comboBox, entries, rowCount, "after selecting an entry that has a row");
            });

            if (canReopen)
            {
                ReopenAndVerifyRows(comboBox, entries);
            }

            RunOnUIThread.Execute(() =>
            {
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // Scenario: Move a ComboBoxItem up and another one down, each by inserting it at the new index and then removing it
        //   from the old one, so the item is in the collection twice for a moment.
        // Expected: Both keep their row, the rows are in the order of the entries, a moved item can still be selected, and
        //   the list opens again.
        // Failure means: CarouselPanel::OnItemsAdd or OrientedVirtualizingPanel::OnItemsAdd tried to add a row that is
        //   already in the panel.
        [TestMethod]
        public void VerifyComboBoxRowsWhenComboBoxItemsMoveByInsertAndRemove()
        {
            VerifyRowsAfterInsertAndRemove(VirtualizationMode.Recycling);
            VerifyRowsAfterInsertAndRemove(VirtualizationMode.Standard);
            VerifyRowsAfterInsertAndRemove(VirtualizationMode.Recycling, useVirtualizingStackPanel: true);
            VerifyRowsAfterInsertAndRemove(VirtualizationMode.Standard, useVirtualizingStackPanel: true);
        }

        private void VerifyRowsAfterInsertAndRemove(VirtualizationMode mode, bool useVirtualizingStackPanel = false)
        {
            Log.Comment($"VirtualizationMode: {mode}, VirtualizingStackPanel: {useVirtualizingStackPanel}");
            ComboBox comboBox = null;
            ObservableCollection<ComboBoxItem> entries = null;

            RunOnUIThread.Execute(() =>
            {
                entries = CreateComboBoxItems(40);
                comboBox = new ComboBox { Width = 280, ItemsSource = entries };
                if (useVirtualizingStackPanel)
                {
                    comboBox.ItemsPanel = LoadVirtualizingStackPanelTemplate();
                }
                VirtualizingStackPanel.SetVirtualizationMode(comboBox, mode);
            });
            ShowOpenAndCloseComboBox(comboBox);

            bool canReopen = false;
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(useVirtualizingStackPanel, comboBox.ItemsPanelRoot is VirtualizingStackPanel);
                int rowCount = comboBox.ItemsPanelRoot.Children.Count;
                Verify.IsGreaterThan(rowCount, 6);
                var movedUp = entries[5];
                var movedDown = entries[1];

                try
                {
                    entries.Insert(0, movedUp);
                    entries.RemoveAt(6);
                    canReopen = VerifyRowsMatchEntries(comboBox, entries, rowCount, "after moving an entry up");

                    entries.Insert(5, movedDown);
                    entries.RemoveAt(2);
                    canReopen &= VerifyRowsMatchEntries(comboBox, entries, rowCount, "after moving an entry down");
                }
                catch (Exception e)
                {
                    canReopen = false;
                    Verify.Fail($"Moving an entry failed: {e.Message}");
                }

                if (canReopen)
                {
                    movedUp.IsSelected = true;
                    Verify.AreEqual(0, comboBox.SelectedIndex, "The entry that moved up should still select itself in the ComboBox.");
                    movedDown.IsSelected = true;
                    Verify.AreEqual(4, comboBox.SelectedIndex, "The entry that moved down should still select itself in the ComboBox.");
                }
            });

            if (canReopen)
            {
                ReopenAndVerifyRows(comboBox, entries);
            }

            RunOnUIThread.Execute(() =>
            {
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // Scenario: In a closed ComboBox that has strings and two ComboBoxItems as entries, select a string that has no row.
        //   Its container is recycled at once. Move a ComboBoxItem up by inserting it at the new index and then removing it
        //   from the old one, replace it, and open the list at the new item.
        // Expected: The moved item keeps its one row, the new item gets it, and the list opens again with the right rows.
        // Failure means: CarouselPanel::OnItemsAdd added the row of the moved item again, because the generator reports the
        //   item as recycled when it has a recycled container.
        [TestMethod]
        public void VerifyComboBoxRowsWhenComboBoxItemMovesInMixedEntries()
        {
            const int firstIndex = 60;
            const int oldIndex = 63;
            const int newIndex = 61;
            ComboBox comboBox = null;
            ObservableCollection<object> entries = null;

            RunOnUIThread.Execute(() =>
            {
                entries = new ObservableCollection<object>(Enumerable.Range(0, 100).Select(i =>
                    i == firstIndex || i == oldIndex ? (object)new ComboBoxItem { Content = $"Item {i}" } : $"Item {i}"));
                comboBox = new ComboBox { Width = 280, ItemsSource = entries, SelectedIndex = firstIndex };
                VirtualizingStackPanel.SetVirtualizationMode(comboBox, VirtualizationMode.Recycling);
            });
            ShowOpenAndCloseComboBox(comboBox);

            bool canReopen = false;
            RunOnUIThread.Execute(() =>
            {
                var rows = comboBox.ItemsPanelRoot.Children;
                var moved = (ComboBoxItem)entries[oldIndex];
                Verify.IsTrue(rows.Contains(moved), "The entry to move should have a row.");
                int rowCount = GetIndexesWithContainer(comboBox, entries).Count;

                int selectedIndex = Enumerable.Range(0, entries.Count).First(i => comboBox.ContainerFromIndex(i) == null);
                Log.Comment($"Rows: {rowCount}, selecting entry {selectedIndex}");
                comboBox.SelectedIndex = selectedIndex;
                Verify.AreEqual(entries[selectedIndex] as string, comboBox.SelectionBoxItem as string);
                Verify.IsNull(comboBox.ContainerFromIndex(selectedIndex), "The container of the selected string should be recycled.");

                entries.Insert(newIndex, moved);
                entries.RemoveAt(oldIndex + 1);
                canReopen = VerifyContainersShowEntries(comboBox, entries, "after moving an entry up");
                Verify.AreEqual(rowCount, GetIndexesWithContainer(comboBox, entries).Count);
                Verify.AreEqual(1, rows.Count(row => Equals(row, moved)), "The moved entry should have one row.");

                entries[newIndex] = new ComboBoxItem { Content = "Replaced" };
                canReopen &= VerifyContainersShowEntries(comboBox, entries, "after replacing the moved entry");
                Verify.IsFalse(rows.Contains(moved), "The replaced entry should have no row.");

                comboBox.SelectedIndex = newIndex;
            });

            if (canReopen)
            {
                SetIsDropDownOpen(comboBox, true);
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(comboBox.IsDropDownOpen);
                    VerifyContainersShowEntries(comboBox, entries, "after opening again");
                    for (int i = firstIndex - 1; i <= oldIndex + 1; i++)
                    {
                        Verify.IsNotNull(comboBox.ContainerFromIndex(i), $"Entry {i} should have a row.");
                    }
                });
                SetIsDropDownOpen(comboBox, false);
            }

            RunOnUIThread.Execute(() =>
            {
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // Scenario: In a ComboBox with a VirtualizingStackPanel, scroll the open list so that rows are recycled, and close it.
        //   Select a ComboBoxItem that has no row, then a string that has none, and open the list again.
        // Expected: The selection box gives up the container of the ComboBoxItem, and each row shows its own entry.
        // Failure means: ComboBox::SetContentPresenter took a container that isn't a row for one, or removed a real row.
        [TestMethod]
        public void VerifyComboBoxRowsInVirtualizingStackPanel()
        {
            const int lastIndex = 199;
            ComboBox comboBox = null;
            ObservableCollection<object> entries = null;

            RunOnUIThread.Execute(() =>
            {
                entries = new ObservableCollection<object>(Enumerable.Range(0, lastIndex + 1).Select(i =>
                    i == lastIndex ? (object)new ComboBoxItem { Content = $"Item {i}" } : $"Item {i}"));
                comboBox = new ComboBox
                {
                    Width = 280,
                    ItemsPanel = (ItemsPanelTemplate)XamlReader.Load(
                        "<ItemsPanelTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>" +
                        "<VirtualizingStackPanel/>" +
                        "</ItemsPanelTemplate>"),
                    ItemsSource = entries,
                };
                VirtualizingStackPanel.SetVirtualizationMode(comboBox, VirtualizationMode.Recycling);
                Content = comboBox;
                Content.UpdateLayout();
            });
            SetIsDropDownOpen(comboBox, true);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(comboBox.ItemsPanelRoot is VirtualizingStackPanel);
                var scrollViewer = comboBox.ItemsPanelRoot.FindVisualParentByType<ScrollViewer>();
                Verify.IsTrue(scrollViewer.ChangeView(null, scrollViewer.ScrollableHeight / 2, null, true));
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();
            SetIsDropDownOpen(comboBox, false);

            bool canReopen = false;
            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(comboBox.ContainerFromIndex(lastIndex), "The test needs a ComboBoxItem that has no row.");
                int selectedIndex = Enumerable.Range(0, entries.Count).First(i => comboBox.ContainerFromIndex(i) == null);
                Log.Comment($"Selecting entries {lastIndex} and {selectedIndex}");

                comboBox.SelectedIndex = lastIndex;
                Verify.IsNotNull(comboBox.ContainerFromIndex(lastIndex), "The selection box should have generated a container.");

                comboBox.SelectedIndex = selectedIndex;
                Verify.IsNull(comboBox.ContainerFromIndex(lastIndex), "The selection box no longer needs that container.");
                Verify.AreEqual(entries[selectedIndex] as string, comboBox.SelectionBoxItem as string);
                canReopen = VerifyContainersShowEntries(comboBox, entries, "after changing the selection");
            });

            if (canReopen)
            {
                SetIsDropDownOpen(comboBox, true);
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(comboBox.IsDropDownOpen);
                    VerifyContainersShowEntries(comboBox, entries, "after opening again");
                });
                SetIsDropDownOpen(comboBox, false);
            }

            RunOnUIThread.Execute(() =>
            {
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // Scenario: In a ComboBox with a VirtualizingStackPanel, select a ComboBoxItem that has no row while the list is
        //   closed, so the selection box generates its container. Replace, remove and insert entries that have rows,
        //   replace the selected item by itself, and open the list again. Do this in both virtualization modes.
        // Expected: The rows that changed follow the entries, and the selected item stays in the selection box only.
        // Failure means: OrientedVirtualizingPanel used a position in the generator as the index of a row, although the
        //   container of the selection box isn't a row, and removed or added the wrong one. Or it gave a replaced entry
        //   no row in Standard mode.
        [TestMethod]
        public void VerifyComboBoxRowsInVirtualizingStackPanelWhenEntriesChange()
        {
            VerifyVirtualizingStackPanelRowsAfterChanges(VirtualizationMode.Recycling);
            VerifyVirtualizingStackPanelRowsAfterChanges(VirtualizationMode.Standard);
        }

        private void VerifyVirtualizingStackPanelRowsAfterChanges(VirtualizationMode mode)
        {
            Log.Comment($"VirtualizationMode: {mode}");
            const int boxIndex = 50;
            ComboBox comboBox = null;
            ObservableCollection<object> entries = null;

            RunOnUIThread.Execute(() =>
            {
                entries = new ObservableCollection<object>(Enumerable.Range(0, 200).Select(i =>
                    i == boxIndex ? (object)new ComboBoxItem { Content = $"Item {i}" } : $"Item {i}"));
                comboBox = new ComboBox
                {
                    Width = 280,
                    ItemsPanel = LoadVirtualizingStackPanelTemplate(),
                    ItemsSource = entries,
                };
                VirtualizingStackPanel.SetVirtualizationMode(comboBox, mode);
                Content = comboBox;
                Content.UpdateLayout();
            });
            SetIsDropDownOpen(comboBox, true);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(comboBox.ItemsPanelRoot is VirtualizingStackPanel);
                var scrollViewer = comboBox.ItemsPanelRoot.FindVisualParentByType<ScrollViewer>();
                Verify.IsTrue(scrollViewer.ChangeView(null, scrollViewer.ScrollableHeight / 2, null, true));
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();
            SetIsDropDownOpen(comboBox, false);

            bool canReopen = false;
            RunOnUIThread.Execute(() =>
            {
                var rows = comboBox.ItemsPanelRoot.Children;
                var selected = (ComboBoxItem)entries[boxIndex];
                Verify.IsNull(comboBox.ContainerFromIndex(boxIndex), "The test needs a ComboBoxItem that has no row.");
                comboBox.SelectedIndex = boxIndex;
                Verify.IsNotNull(comboBox.ContainerFromIndex(boxIndex), "The selection box should have generated a container.");
                Verify.IsFalse(rows.Contains(selected));

                var rowsAfter = GetIndexesWithContainer(comboBox, entries).Where(i => i > boxIndex).ToList();
                Verify.IsGreaterThan(rowsAfter.Count, 5);
                int replacedIndex = rowsAfter[rowsAfter.Count / 2];
                int removedIndex = replacedIndex + 1;

                var replacedRow = (UIElement)comboBox.ContainerFromIndex(replacedIndex);
                entries[replacedIndex] = new ComboBoxItem { Content = "Replaced" };
                canReopen = VerifyContainersShowEntries(comboBox, entries, "after replacing a row", boxIndex);
                Verify.IsFalse(rows.Contains(replacedRow), "The replaced entry should have no row.");

                var removedRow = (UIElement)comboBox.ContainerFromIndex(removedIndex);
                entries.RemoveAt(removedIndex);
                canReopen &= VerifyContainersShowEntries(comboBox, entries, "after removing a row", boxIndex);
                Verify.IsFalse(rows.Contains(removedRow), "The removed entry should have no row.");

                entries.Insert(removedIndex, "Inserted");
                canReopen &= VerifyContainersShowEntries(comboBox, entries, "after inserting an entry", boxIndex);
                Verify.IsNotNull(comboBox.ContainerFromIndex(removedIndex), "The inserted entry should have a row.");

                entries[replacedIndex] = "Replaced by a string";
                canReopen &= VerifyContainersShowEntries(comboBox, entries, "after replacing a row by a string", boxIndex);
                Verify.IsNotNull(comboBox.ContainerFromIndex(replacedIndex), "The new entry should have a row.");

                entries[boxIndex] = selected;
                canReopen &= VerifyContainersShowEntries(comboBox, entries, "after replacing the selected entry by itself", boxIndex);
                Verify.IsFalse(rows.Contains(selected), "The selected entry should still have no row.");
                Verify.AreEqual(boxIndex, comboBox.SelectedIndex);
                Verify.AreEqual(selected.Content as string, comboBox.SelectionBoxItem as string);
            });

            if (canReopen)
            {
                SetIsDropDownOpen(comboBox, true);
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(comboBox.IsDropDownOpen);
                    VerifyContainersShowEntries(comboBox, entries, "after opening again");
                });
                SetIsDropDownOpen(comboBox, false);
            }

            RunOnUIThread.Execute(() =>
            {
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // Scenario: In a ComboBox that has ComboBoxItems as entries, replace one by itself and swap two others.
        // Expected: Each item is cleared before it is prepared again, and none is left cleared while it is in use.
        // Failure means: ItemContainerGenerator::OnItemReplaced prepares an item twice without clearing it in between, or
        //   clears one that is still in use after it was prepared.
        [TestMethod]
        public void VerifyComboBoxClearsReorderedComboBoxItemsBeforePreparingThem()
        {
            RecordingComboBox comboBox = null;
            ObservableCollection<ComboBoxItem> entries = null;

            RunOnUIThread.Execute(() =>
            {
                entries = CreateComboBoxItems(20);
                comboBox = new RecordingComboBox { Width = 280, ItemsSource = entries };
            });
            ShowOpenAndCloseComboBox(comboBox);

            RunOnUIThread.Execute(() =>
            {
                int rowCount = comboBox.ItemsPanelRoot.Children.Count;
                Verify.IsGreaterThan(rowCount, 3);

                comboBox.Calls.Clear();
                entries[2] = entries[2];
                Verify.AreEqual("Clear Item 2, Prepare Item 2", string.Join(", ", comboBox.Calls));

                comboBox.Calls.Clear();
                var first = entries[0];
                entries[0] = entries[1];
                entries[1] = first;
                Verify.AreEqual("Clear Item 0, Clear Item 1, Prepare Item 1, Prepare Item 0", string.Join(", ", comboBox.Calls));

                VerifyRowsMatchEntries(comboBox, entries, rowCount, "after the changes");
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // Scenario: Select a ComboBoxItem whose content is a UIElement, which the closed ComboBox moves to its selection
        //   box. Replace the item by itself, then move it by writing it at another index and replacing it at the old one.
        // Expected: The selection box keeps showing the content, the rows follow the entries, and the item has its
        //   content back once the list is open.
        // Failure means: Clearing and preparing an item that stays in use left its content on the wrong side, or
        //   CarouselPanel lost its row.
        [TestMethod]
        public void VerifyComboBoxSelectionBoxFollowsRewrittenComboBoxItem()
        {
            ComboBox comboBox = null;
            ObservableCollection<ComboBoxItem> entries = null;
            TextBlock element = null;

            RunOnUIThread.Execute(() =>
            {
                element = new TextBlock { Text = "Element" };
                entries = CreateComboBoxItems(5);
                entries[2].Content = element;
                comboBox = new ComboBox { Width = 280, ItemsSource = entries, SelectedIndex = 2 };
            });
            ShowOpenAndCloseComboBox(comboBox);

            bool canReopen = false;
            RunOnUIThread.Execute(() =>
            {
                var item = entries[2];
                Verify.IsTrue(Equals(element, comboBox.SelectionBoxItem));
                Verify.IsNull(item.Content, "The content should be in the selection box.");

                entries[2] = item;
                canReopen = VerifyRowsMatchEntries(comboBox, entries, 5, "after replacing the selected entry by itself");
                Verify.AreEqual(2, comboBox.SelectedIndex);
                Verify.IsTrue(Equals(element, comboBox.SelectionBoxItem));
                Verify.IsNull(item.Content, "The content should still be in the selection box.");

                entries[0] = item;
                entries[2] = new ComboBoxItem { Content = "Replaced" };
                canReopen &= VerifyRowsMatchEntries(comboBox, entries, 5, "after moving the selected entry");
                Verify.AreEqual(0, comboBox.SelectedIndex);
                Verify.IsTrue(Equals(element, comboBox.SelectionBoxItem));
                Verify.IsNull(item.Content, "The content should be in the selection box after the move.");
            });

            if (canReopen)
            {
                SetIsDropDownOpen(comboBox, true);
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(comboBox.IsDropDownOpen);
                    Verify.IsTrue(Equals(element, entries[0].Content), "The entry should have its content back.");
                    VerifyRowsMatchEntries(comboBox, entries, 5, "after opening again");
                });
                SetIsDropDownOpen(comboBox, false);
            }

            RunOnUIThread.Execute(() =>
            {
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // Scenario: Select a ComboBoxItem that has no row and whose content is a UIElement, so only the closed
        //   ComboBox's selection box uses it. Replace the item by itself and open the list.
        // Expected: The item is cleared once and prepared once, the selection box keeps showing the content, and the
        //   item has a row and its content back once the list is open.
        // Failure means: Clearing the item removed it from the generator before it was prepared again.
        [TestMethod]
        public void VerifyComboBoxReplacesSelectionBoxOnlyComboBoxItemByItself()
        {
            const int selectedIndex = 150;
            RecordingComboBox comboBox = null;
            ObservableCollection<ComboBoxItem> entries = null;
            TextBlock element = null;

            RunOnUIThread.Execute(() =>
            {
                element = new TextBlock { Text = "Element" };
                entries = CreateComboBoxItems(200);
                entries[selectedIndex].Content = element;
                comboBox = new RecordingComboBox { Width = 280, ItemsSource = entries };
            });
            ShowOpenAndCloseComboBox(comboBox);

            bool canReopen = false;
            RunOnUIThread.Execute(() =>
            {
                var item = entries[selectedIndex];
                Verify.IsNull(comboBox.ContainerFromIndex(selectedIndex), "The test needs a ComboBoxItem that has no row.");
                comboBox.SelectedIndex = selectedIndex;
                Verify.IsNull(item.Content, "The content should be in the selection box.");

                comboBox.Calls.Clear();
                entries[selectedIndex] = item;
                Verify.AreEqual("Clear, Prepare", string.Join(", ", comboBox.Calls.Select(call => call.Split(' ')[0])));
                Verify.AreEqual(selectedIndex, comboBox.IndexFromContainer(item));
                Verify.AreEqual(selectedIndex, comboBox.SelectedIndex);
                Verify.IsTrue(Equals(element, comboBox.SelectionBoxItem));
                Verify.IsNull(item.Content, "The content should still be in the selection box.");
                Verify.IsFalse(comboBox.ItemsPanelRoot.Children.Contains(item), "The entry should still have no row.");
                canReopen = comboBox.IndexFromContainer(item) == selectedIndex;
            });

            if (canReopen)
            {
                SetIsDropDownOpen(comboBox, true);
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(comboBox.IsDropDownOpen);
                    Verify.IsTrue(Equals(element, entries[selectedIndex].Content), "The entry should have its content back.");
                    Verify.IsTrue(comboBox.ItemsPanelRoot.Children.Contains(entries[selectedIndex]), "The entry should have a row.");
                });
                SetIsDropDownOpen(comboBox, false);
            }

            RunOnUIThread.Execute(() =>
            {
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // Scenario: In a ListView with a VirtualizingStackPanel, which uses the same ItemContainerGenerator as ComboBox,
        //   replace a ListViewItem by itself.
        // Expected: The ListView still knows the item and the index of that row, and the row can be selected.
        // Failure means: ItemContainerGenerator::UnlinkUnusedContainer unlinked an item that is still in use.
        [TestMethod]
        public void VerifyListViewKnowsListViewItemReplacedByItself()
        {
            ListView listView = null;
            ObservableCollection<ListViewItem> entries = null;

            RunOnUIThread.Execute(() =>
            {
                entries = new ObservableCollection<ListViewItem>(
                    Enumerable.Range(0, 5).Select(i => new ListViewItem { Content = $"Item {i}" }));
                listView = new ListView
                {
                    Width = 280,
                    Height = 400,
                    ItemContainerTransitions = new Microsoft.UI.Xaml.Media.Animation.TransitionCollection(),
                    ItemsPanel = (ItemsPanelTemplate)XamlReader.Load(
                        "<ItemsPanelTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>" +
                        "<VirtualizingStackPanel/>" +
                        "</ItemsPanelTemplate>"),
                    ItemsSource = entries,
                };
                VirtualizingStackPanel.SetVirtualizationMode(listView, VirtualizationMode.Recycling);
                Content = listView;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(listView.ItemsPanelRoot is VirtualizingStackPanel);
                var item = entries[1];
                Verify.IsTrue(Equals(item, listView.ItemFromContainer(item)), "The ListView should know the item of the row at first.");

                entries[1] = item;
                Verify.IsTrue(Equals(item, listView.ItemFromContainer(item)), "The ListView should still know the item of the row.");

                Content.UpdateLayout();
                var rowIndexes = listView.ItemsPanelRoot.Children.Select(row => listView.IndexFromContainer(row));
                Verify.AreEqual("0, 1, 2, 3, 4", string.Join(", ", rowIndexes));

                item.IsSelected = true;
                Verify.AreEqual(1, listView.SelectedIndex);
                Verify.IsTrue(Equals(item, listView.SelectedItem));

                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        [TestMethod]
        public void VerifyListBoxReplaceRemoveAndSwapWithVirtualizingStackPanel()
        {
            ListBox listBox = null;
            ObservableCollection<object> entries = null;

            RunOnUIThread.Execute(() =>
            {
                entries = new ObservableCollection<object>
                {
                    "Alpha",
                    new ListBoxItem { Content = "Own 1" },
                    "Gamma",
                    new ListBoxItem { Content = "Own 3" },
                    "Epsilon"
                };
                listBox = new ListBox
                {
                    Width = 280,
                    Height = 320,
                    ItemsSource = entries,
                };
                Content = listBox;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(listBox.ItemsPanelRoot is VirtualizingStackPanel);

                // Replace plain data item and remove another entry.
                entries[0] = "Alpha Replaced";
                entries.RemoveAt(2);
                Content.UpdateLayout();

                // Swap two own ListBoxItems (temporarily duplicating Own 3 at index 1).
                var own1 = entries[1];
                var own3 = entries[2];
                entries[1] = own3;
                entries[2] = own1;
                Content.UpdateLayout();

                // Move an own ListBoxItem via Insert + RemoveAt while visible and verify arranged visual Y order updates.
                entries.Insert(1, own1);
                entries.RemoveAt(3);
                Content.UpdateLayout();

                var realized = listBox.ItemsPanelRoot.Children;
                Verify.AreEqual(4, realized.Count);
                double previousY = -1;
                for (int i = 0; i < entries.Count; i++)
                {
                    var container = listBox.ContainerFromIndex(i) as ListBoxItem;
                    Verify.IsNotNull(container);
                    Verify.AreEqual(i, listBox.IndexFromContainer(container));
                    Verify.IsTrue(ReferenceEquals(container, realized[i]), $"Row {i} should match generator order.");
                    double y = container.TransformToVisual(listBox.ItemsPanelRoot).TransformPoint(new global::Windows.Foundation.Point(0, 0)).Y;
                    Verify.IsGreaterThan(y, previousY, $"Row {i} should be arranged below row {i - 1} after move.");
                    previousY = y;
                }

                // Clear resets generator; IndexFromContainer must return -1 for detached containers.
                var detached = listBox.ContainerFromIndex(0);
                entries.Clear();
                Content.UpdateLayout();
                Verify.AreEqual(-1, listBox.IndexFromContainer(detached));

                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        [TestMethod]
        public void VerifyComboBoxMovingSelectionBoxItemToRowAndReplacingOldIndex()
        {
            foreach (bool useVirtualizingStackPanel in new[] { false, true })
            {
                ComboBox comboBox = null;
                ObservableCollection<ComboBoxItem> entries = null;

                RunOnUIThread.Execute(() =>
                {
                    entries = CreateComboBoxItems(100);
                    comboBox = new ComboBox { Width = 280, ItemsSource = entries, SelectedIndex = 60 };
                    if (useVirtualizingStackPanel)
                    {
                        comboBox.ItemsPanel = LoadVirtualizingStackPanelTemplate();
                    }
                });
                ShowOpenAndCloseComboBox(comboBox);

                bool canReopen = false;
                RunOnUIThread.Execute(() =>
                {
                    var rows = comboBox.ItemsPanelRoot.Children;
                    int rowCountBefore = rows.Count;
                    int selectionOnlyIndex = Enumerable.Range(0, entries.Count).First(i => comboBox.ContainerFromIndex(i) == null);
                    var realizedIndices = Enumerable.Range(0, entries.Count)
                        .Where(i => comboBox.ContainerFromIndex(i) != null && rows.Contains(entries[i]))
                        .ToList();
                    // Pick the middle realized row so it falls inside the visible window (not the before-trail cache).
                    int targetRowIndex = realizedIndices[realizedIndices.Count / 2];
                    int nextSelectionIndex = realizedIndices.First(i => i != targetRowIndex);

                    // Select an unrealized entry while rows are realized elsewhere, so it is realized only for the selection box.
                    comboBox.SelectedIndex = selectionOnlyIndex;
                    Content.UpdateLayout();

                    var selectionBoxOnly = entries[selectionOnlyIndex];
                    Verify.IsFalse(rows.Contains(selectionBoxOnly), "Selected entry should only be realized for the selection box.");

                    // Insert a new selected ComboBoxItem into the realized row window while selectionOnlyIndex is selected
                    // only for the selection box: SetContentPresenter removes selectionOnlyIndex between stage 0 and stage 1,
                    // so the generator must recompute the inserted position and place the new item as a row.
                    var insertedSelected = new ComboBoxItem { Content = "Inserted Selected", IsSelected = true };
                    entries.Insert(targetRowIndex, insertedSelected);
                    Content.UpdateLayout();

                    Verify.AreEqual(targetRowIndex, comboBox.SelectedIndex);
                    Verify.AreSame(insertedSelected, comboBox.SelectedItem);

                    // Changing selection while closed swaps the inserted item out of the selection box back into the panel.
                    comboBox.SelectedIndex = nextSelectionIndex + 1;
                    Content.UpdateLayout();
                    Verify.IsTrue(comboBox.ItemsPanelRoot.Children.Contains(insertedSelected),
                        "Inserted selected ComboBoxItem must get a row in the panel even when an earlier selection-box-only item was removed.");
                    Verify.IsNotNull(comboBox.ContainerFromIndex(targetRowIndex),
                        "Generator should keep the inserted row realized after changing selection.");

                    // Move selectionBoxOnly into a realized row via Insert+RemoveAt as well.
                    // Account for index shifts when selectionOnlyIndex was after targetRowIndex.
                    int removeIndex = selectionOnlyIndex > targetRowIndex ? selectionOnlyIndex + 2 : selectionOnlyIndex;
                    entries.Insert(targetRowIndex + 1, selectionBoxOnly);
                    entries.RemoveAt(removeIndex);
                    Content.UpdateLayout();

                    int expectedRowCount = rowCountBefore + 2;
                    canReopen = VerifyRowsMatchEntries(comboBox, entries, expectedRowCount, "after inserting selected item and moving selection-box item");
                    Verify.IsTrue(comboBox.ItemsPanelRoot.Children.Contains(selectionBoxOnly), "Moved item should remain a row in the panel.");
                });

                if (canReopen)
                {
                    ReopenAndVerifyRows(comboBox, entries);
                }

                RunOnUIThread.Execute(() => { Content = null; });
                IdleSynchronizer.Wait();
            }
        }

        private static ItemsPanelTemplate LoadVirtualizingStackPanelTemplate()
        {
            return (ItemsPanelTemplate)XamlReader.Load(
                "<ItemsPanelTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>" +
                "<VirtualizingStackPanel/>" +
                "</ItemsPanelTemplate>");
        }

        private static ObservableCollection<ComboBoxItem> CreateComboBoxItems(int count)
        {
            return new ObservableCollection<ComboBoxItem>(
                Enumerable.Range(0, count).Select(i => new ComboBoxItem { Content = $"Item {i}" }));
        }

        private void ShowOpenAndCloseComboBox(ComboBox comboBox)
        {
            RunOnUIThread.Execute(() =>
            {
                Content = comboBox;
                Content.UpdateLayout();
            });
            SetIsDropDownOpen(comboBox, true);
            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(comboBox.IsDropDownOpen);
            });
            SetIsDropDownOpen(comboBox, false);
        }

        private void SetIsDropDownOpen(ComboBox comboBox, bool isOpen)
        {
            RunOnUIThread.Execute(() =>
            {
                comboBox.IsDropDownOpen = isOpen;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();
        }

        private void ReopenAndVerifyRows(ComboBox comboBox, ObservableCollection<ComboBoxItem> entries)
        {
            SetIsDropDownOpen(comboBox, true);
            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(comboBox.IsDropDownOpen);
                int containerCount = Enumerable.Range(0, entries.Count).Count(i => comboBox.ContainerFromIndex(i) != null);
                Verify.IsGreaterThan(containerCount, 1);
                VerifyRowsMatchEntries(comboBox, entries, containerCount, "after opening again");
            });
            SetIsDropDownOpen(comboBox, false);
        }

        // Opening the list while its rows don't match the entries can end the test process, so callers check the result.
        private static bool VerifyRowsMatchEntries(ComboBox comboBox, ObservableCollection<ComboBoxItem> entries, int expectedRowCount, string when)
        {
            // A row of an entry that is gone has the index -1.
            var rows = comboBox.ItemsPanelRoot.Children;
            var rowIndexes = rows.Select(row => entries.IndexOf(row as ComboBoxItem)).ToList();
            Log.Comment($"Entries of the rows {when}: " + string.Join(", ", rowIndexes));

            bool isMatch = rowIndexes.Count == expectedRowCount &&
                !rowIndexes.Contains(-1) &&
                rowIndexes.SequenceEqual(rowIndexes.Distinct().OrderBy(i => i));
            Verify.IsTrue(isMatch, $"There should be {expectedRowCount} rows in the order of the entries {when}.");

            bool isMapped = rowIndexes.SequenceEqual(rows.Select(row => comboBox.IndexFromContainer(row))) &&
                rows.All(row => Equals(row, comboBox.ItemFromContainer(row)));
            Verify.IsTrue(isMapped, $"The ComboBox should know the index and the entry of each row {when}.");
            return isMatch && isMapped;
        }

        private static List<int> GetIndexesWithContainer(ComboBox comboBox, ObservableCollection<object> entries)
        {
            return Enumerable.Range(0, entries.Count).Where(i => comboBox.ContainerFromIndex(i) != null).ToList();
        }

        // Starts from the entries, because a panel can keep recycled containers of strings as children. The container
        // at selectionBoxIndex was generated for the selection box only, so it isn't expected to be a row.
        private static bool VerifyContainersShowEntries(ComboBox comboBox, ObservableCollection<object> entries, string when, int selectionBoxIndex = -1)
        {
            var rows = comboBox.ItemsPanelRoot.Children;
            var indexes = GetIndexesWithContainer(comboBox, entries).Where(i => i != selectionBoxIndex).ToList();
            var containers = indexes.Select(i => (ComboBoxItem)comboBox.ContainerFromIndex(i)).ToList();
            var positions = containers.Select(container => rows.IndexOf(container)).ToList();
            Log.Comment($"Entries with a container {when}: " + string.Join(", ", indexes));

            bool isMatch = positions.Count > 1 &&
                !positions.Contains(-1) &&
                positions.SequenceEqual(positions.Distinct().OrderBy(position => position));
            Verify.IsTrue(isMatch, $"The rows should be in the order of the entries {when}.");

            bool isShown = indexes.Select(i => entries[i] is ComboBoxItem item ? item.Content : entries[i])
                .SequenceEqual(containers.Select(container => container.Content));
            Verify.IsTrue(isShown, $"Each row should show its own entry {when}.");
            return isMatch && isShown;
        }

        private partial class RecordingComboBox : ComboBox
        {
            public List<string> Calls { get; } = new List<string>();

            private static object GetText(object item) => item is ComboBoxItem comboBoxItem ? comboBoxItem.Content : item;

            protected override void PrepareContainerForItemOverride(DependencyObject element, object item)
            {
                Calls.Add($"Prepare {GetText(item)}");
                base.PrepareContainerForItemOverride(element, item);
            }

            protected override void ClearContainerForItemOverride(DependencyObject element, object item)
            {
                Calls.Add($"Clear {GetText(item)}");
                base.ClearContainerForItemOverride(element, item);
            }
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
