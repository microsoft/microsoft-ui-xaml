// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.
using Private.Infrastructure;
using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.IO;
using System.Linq;
using System.Threading;
using WEX.Logging.Interop;
using WEX.TestExecution;
using WEX.TestExecution.Markup;
using Windows.ApplicationModel.DataTransfer;
using Windows.Foundation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Data;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Shapes;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Tests.Common;

namespace Microsoft.UI.Xaml.Tests.Controls.ContextFlyout
{
    [TestClass]
    public class ContextFlyoutIntegrationTests : XamlTestsBase
    {
        private const uint HOLD_DURATION = 2000;
        private const uint SHORT_HOLD_DURATION = 600;
        private const double DRAG_VELOCITY_FACTOR = 0.1;

        [ClassInitialize]
        [TestProperty("BinaryUnderTest", "Microsoft.UI.Xaml.dll")]
        [TestProperty("RunAs", "UAP")]
        [TestProperty("Classification", "Integration")]
        [TestProperty("UAP:Praid", "XamlManagedTAEFTests")]
        public static void Setup(TestContext context)
        {
            AssemblySetup.CommonTestClassSetup();
        }

        [ClassCleanup]
        public void ClassCleanup()
        {
            base.CommonClassCleanup();
        }

        [TestMethod]
        [TestProperty("TestPass:ExcludeOn", "WindowsCore")]
        [TestProperty("Hosting:Mode", "WPF")]
        public void VerifyCorrectFlyoutOpensOnParentAndChild0()
        {
            // No flyouts
            RunBasicParentChildTest(
                false, /* childHasFlyout */
                false, /* parentHasFlyout */
                false, /* childCanDrag */
                false /* parentCanDrag */);
        }

        [TestMethod]
        [TestProperty("TestPass:ExcludeOn", "WindowsCore")]
        [TestProperty("Hosting:Mode", "WPF")]
        public void VerifyCorrectFlyoutOpensOnParentAndChild1()
        {
            // Both child & parent have flyout, NO drag
            RunBasicParentChildTest(
                true, /* childHasFlyout */
                true, /* parentHasFlyout */
                false, /* childCanDrag */
                false /* parentCanDrag */);
        }

        [TestMethod]
        [TestProperty("TestPass:ExcludeOn", "WindowsCore")]
        [TestProperty("Hosting:Mode", "WPF")]
        public void VerifyCorrectFlyoutOpensOnParentAndChild2()
        {
            // Both child & parent have flyout, WITH drag
            RunBasicParentChildTest(
                true, /* childHasFlyout */
                true, /* parentHasFlyout */
                true, /* childCanDrag */
                true /* parentCanDrag */);
        }

        [TestMethod]
        [TestProperty("TestPass:ExcludeOn", "WindowsCore")]
        [TestProperty("Hosting:Mode", "WPF")]
        public void VerifyCorrectFlyoutOpensOnParentAndChild3()
        {
            // Only child has flyout, NO drag
            RunBasicParentChildTest(
                true, /* childHasFlyout */
                false, /* parentHasFlyout */
                false, /* childCanDrag */
                false /* parentCanDrag */);
        }

        [TestMethod]
        [TestProperty("TestPass:ExcludeOn", "WindowsCore")]
        [TestProperty("Hosting:Mode", "WPF")]
        public void VerifyCorrectFlyoutOpensOnParentAndChild4()
        {
            // Only child has flyout, WITH drag
            RunBasicParentChildTest(
                true, /* childHasFlyout */
                false, /* parentHasFlyout */
                false, /* childCanDrag */
                true /* parentCanDrag */);
        }

        [TestMethod]
        [TestProperty("TestPass:ExcludeOn", "WindowsCore")]
        [TestProperty("Hosting:Mode", "WPF")]
        public void VerifyCorrectFlyoutOpensOnParentAndChild5()
        {
            // Only parent has flyout, NO drag
            RunBasicParentChildTest(
                false, /* childHasFlyout */
                true, /* parentHasFlyout */
                false, /* childCanDrag */
                false /* parentCanDrag */);
        }

        [TestMethod]
        [TestProperty("TestPass:ExcludeOn", "WindowsCore")]
        [TestProperty("Hosting:Mode", "WPF")]
        public void VerifyCorrectFlyoutOpensOnParentAndChild6()
        {
            // Only parent has flyout, WITH drag
            RunBasicParentChildTest(
                false, /* childHasFlyout */
                true, /* parentHasFlyout */
                true, /* childCanDrag */
                false /* parentCanDrag */);
        }

        [TestMethod]
        [TestProperty("TestPass:IncludeOnlyOn", "Desktop")] // Disabled on OneCore pending fix
        [TestProperty("Ignore", "True")]                    // TODO: Disable until the complete Drag and Drop story is implemented
        public void VerifyFlyoutClosesOnDragOrPan()
        {
            using (TestServices.InputHelper.SuppressGestureStateReset())
            {
                Grid root = null;

                Border dragParent = null;
                Flyout dragParentFlyout = null;
                bool dragParentOpened = false;
                bool dragParentClosed = false;

                Rectangle dragChild = null;
                MenuFlyout dragChildFlyout = null;
                bool dragChildOpened = false;
                bool dragChildClosed = false;

                Border panParent = null;
                Flyout panParentFlyout = null;
                bool panParentOpened = false;
                bool panParentClosed = false;

                Rectangle panChild = null;
                MenuFlyout panChildFlyout = null;
                bool panChildOpened = false;
                bool panChildClosed = false;

                UIExecutor.Execute(() =>
                {
                    root = SetupDraggingAndPanningTestXaml();

                    dragParent = (Border)root.FindName("dragParent");
                    dragParentFlyout = (Flyout)root.FindName("dragParentFlyout");
                    dragChild = (Rectangle)root.FindName("dragChild");
                    dragChildFlyout = (MenuFlyout)root.FindName("dragChildFlyout");
                    panParent = (Border)root.FindName("panParent");
                    panParentFlyout = (Flyout)root.FindName("panParentFlyout");
                    panChild = (Rectangle)root.FindName("panChild");
                    panChildFlyout = (MenuFlyout)root.FindName("panChildFlyout");

                    TestServices.WindowHelper.WindowContent = root;
                });
                TestServices.WindowHelper.WaitForIdle();

                UIExecutor.Execute(() =>
                {
                    dragParentFlyout.Opened += (s, e) =>
                    {
                        Verify.AreEqual(dragParent, dragParentFlyout.Target, "Flyout Target does not match the Drag parent!");
                        dragParentOpened = true;
                    };

                    dragParentFlyout.Closed += (s, e) =>
                    {
                        dragParentClosed = true;
                    };

                    dragChildFlyout.Opened += (s, e) =>
                    {
                        Verify.AreEqual(dragChild, dragChildFlyout.Target, "Flyout Target does not match the Drag child!");
                        dragChildOpened = true;
                    };

                    dragChildFlyout.Closed += (s, e) =>
                    {
                        dragChildClosed = true;
                    };

                    panParentFlyout.Opened += (s, e) =>
                    {
                        Verify.AreEqual(panParent, panParentFlyout.Target, "Flyout Target does not match the Pan parent!");
                        panParentOpened = true;
                    };

                    panParentFlyout.Closed += (s, e) =>
                    {
                        panParentClosed = true;
                    };

                    panChildFlyout.Opened += (s, e) =>
                    {
                        Verify.AreEqual(panChild, panChildFlyout.Target, "Flyout Target does not match the Pan child!");
                        panChildOpened = true;
                    };

                    panChildFlyout.Closed += (s, e) =>
                    {
                        panChildClosed = true;
                    };
                });
                TestServices.WindowHelper.WaitForIdle();

                // Scenario 1 (Drag Parent): Hold -> Open flyout -> Drag -> Close flyout
                TestServices.InputHelper.PressHoldAndPanFromCenter(dragParent, 100, 100, DRAG_VELOCITY_FACTOR, HOLD_DURATION);
                TestServices.WindowHelper.WaitForIdle();
                Verify.IsTrue(dragParentOpened, "Drag parent flyout did not open!");
                Verify.IsTrue(dragParentClosed, "Drag parent flyout did not close!");

                // Scenario 2 (Drag Child): Hold -> Open flyout -> Drag -> Close flyout
                TestServices.InputHelper.PressHoldAndPanFromCenter(dragChild, -100, 100, DRAG_VELOCITY_FACTOR, HOLD_DURATION);
                TestServices.WindowHelper.WaitForIdle();
                Verify.IsTrue(dragChildOpened, "Drag child flyout did not open!");
                Verify.IsTrue(dragChildClosed, "Drag child flyout did not close!");

                // Scenario 3 (Pan Parent): Hold -> Open flyout -> Pan -> Close flyout
                TestServices.InputHelper.PressHoldAndPanFromCenter(panParent, 0, -100, DRAG_VELOCITY_FACTOR, HOLD_DURATION);
                TestServices.WindowHelper.WaitForIdle();
                Verify.IsTrue(panParentOpened, "Pan parent flyout did not open!");
                Verify.IsTrue(panParentClosed, "Pan parent flyout did not close!");
                TestServices.WindowHelper.WaitForIdle();

                // Scenario 4 (Pan Child): Hold -> Open flyout -> Pan -> Close flyout
                TestServices.InputHelper.PressHoldAndPanFromCenter(panChild, 0, 100, DRAG_VELOCITY_FACTOR, HOLD_DURATION);
                TestServices.WindowHelper.WaitForIdle();
                Verify.IsTrue(panChildOpened, "Pan child flyout did not open!");
                Verify.IsTrue(panChildClosed, "Pan child flyout did not close!");
            }
        }

        [TestMethod]
        [TestProperty("TestPass:IncludeOnlyOn", "Desktop")] // Disabled on OneCore pending fix
        [TestProperty("Hosting:Mode", "UAP")]
        public void VerifyFlyoutOnListViewWithDrag()
        {
            RunListViewTest(
                true, /* canDrag */
                false /* canReorder */);
        }

        [TestMethod]
        [TestProperty("TestPass:IncludeOnlyOn", "Phone")] // Disabled on OneCore pending fix
        public void VerifyFlyoutOnListViewWithReorder()
        {
            RunListViewTest(
                false, /* canDrag */
                true /* canReorder */);
        }

        [TestMethod]
        [TestProperty("TestPass:ExcludeOn", "WindowsCore")]
        public void VerifyCanOpenFlyoutDefinedInItemContainerStyle()
        {
            Grid root = null;
            ListViewItem item1 = null;
            AutoResetEvent flyoutOpenedEvent = new AutoResetEvent(false);

            UIExecutor.Execute(() =>
            {
                root = SetupTestListViewWithItemContainerStyle();
                item1 = (ListViewItem)root.FindName("item1");

                TestServices.WindowHelper.WindowContent = root;
            });
            TestServices.WindowHelper.WaitForIdle();

            UIExecutor.Execute(() =>
            {
                item1.ContextFlyout.Opened += (s, e) =>
                {
                    flyoutOpenedEvent.Set();
                };
            });

            TestServices.InputHelper.ClickMouseButton(MouseButton.Right, item1);
            flyoutOpenedEvent.WaitOne();
            TestServices.WindowHelper.WaitForIdle();

            UIExecutor.Execute(() =>
            {
                item1.ContextFlyout.Hide();
            });
            TestServices.WindowHelper.WaitForIdle();
        }

        [TestMethod]
        public void VerifyContextRequestedFiresOnPointerUp()
        {
            Grid root = null;
            Border border = null;
            bool contextRequestedFired = false;

            UIExecutor.Execute(() =>
            {
                root = (Grid)XamlReader.Load(@"
                    <Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                        <Border x:Name='border' Width='400' Height='400' HorizontalAlignment='Center' VerticalAlignment='Center' BorderThickness='2' Background='YellowGreen'/>
                    </Grid>
                    ");
                border = (Border)root.FindName("border");

                TestServices.WindowHelper.WindowContent = root;
            });
            TestServices.WindowHelper.WaitForIdle();

            UIExecutor.Execute(() =>
            {
                border.ContextRequested += (s, e) =>
                {
                    contextRequestedFired = true;
                };

                border.RightTapped += (s, e) =>
                {
                    e.Handled = true;
                };
            });
            TestServices.WindowHelper.WaitForIdle();

            TestServices.InputHelper.MouseButtonDown(border, 0, 0, MouseButton.Right);
            TestServices.WindowHelper.WaitForIdle();
            Verify.IsFalse(contextRequestedFired, "ContextRequested got fired on right mouse down!");
            TestServices.InputHelper.MouseButtonUp(border, 0, 0, MouseButton.Right);
            TestServices.WindowHelper.WaitForIdle();
            Verify.IsTrue(contextRequestedFired, "ContextRequested did not fire on right mouse up!");
        }

        [TestMethod]
        [TestProperty("TestPass:IncludeOnlyOn", "Desktop")]
        [TestProperty("Hosting:Mode", "WPF")]
        public void VerifyContextRequestedCanBeFiredWithPen()
        {
            Grid root = null;
            Border border = null;
            AutoResetEvent contextRequestedEvent = new AutoResetEvent(false);

            UIExecutor.Execute(() =>
            {
                root = (Grid)XamlReader.Load(@"
                    <Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                        <Border x:Name='border' Width='400' Height='400' HorizontalAlignment='Center' VerticalAlignment='Center' BorderThickness='2' Background='YellowGreen'/>
                    </Grid>
                    ");
                border = (Border)root.FindName("border");

                TestServices.WindowHelper.WindowContent = root;
            });
            TestServices.WindowHelper.WaitForIdle();

            UIExecutor.Execute(() =>
            {
                border.ContextRequested += (s, e) =>
                {
                    contextRequestedEvent.Set();
                };

                border.RightTapped += (s, e) =>
                {
                    e.Handled = true;
                };
            });
            TestServices.WindowHelper.WaitForIdle();

            TestServices.InputHelper.PenBarrelTap(border);

            contextRequestedEvent.WaitOne();
            TestServices.WindowHelper.WaitForIdle();
        }

        [TestMethod]
        [TestProperty("Hosting:Mode", "WPF")]
        public void VerifyContextRequestedEventCanBeSeenWhenHandled()
        {
            Grid root = null;
            Border border = null;

            var contextRequestedHandler = new Action<object, ContextRequestedEventArgs>((source, args) =>
            {
                Log.Comment("Context Requested fired on Border: Setting Handled to true.");
                args.Handled = true;
            });

            UIExecutor.Execute(() =>
            {
                root = (Grid)XamlReader.Load(@"
                    <Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                        <Border x:Name='border' Width='400' Height='400' HorizontalAlignment='Center' VerticalAlignment='Center' BorderThickness='2' Background='YellowGreen'/>
                    </Grid>
                    ");
                border = (Border)root.FindName("border");

                TestServices.WindowHelper.WindowContent = root;
            });
            TestServices.WindowHelper.WaitForIdle();

            // Let the mouse arrive before pressing the button. If it hasn't, for example because the pen of the previous test
            // is still active, the move and the press are merged into one update. Xaml then raises no PointerPressed, and
            // without that there is no right-tap to request the context menu. That pen can enter the border too, so only the
            // mouse counts.
            using (var mouseEnteredEvent = new AutoResetEvent(false))
            {
                PointerEventHandler onPointerEntered = (s, e) =>
                {
                    if (e.Pointer.PointerDeviceType == Microsoft.UI.Input.PointerDeviceType.Mouse)
                    {
                        mouseEnteredEvent.Set();
                    }
                };

                UIExecutor.Execute(() => { border.PointerEntered += onPointerEntered; });
                try
                {
                    TestServices.InputHelper.MoveMouse(border);
                    Verify.IsTrue(mouseEnteredEvent.WaitOne(TimeSpan.FromSeconds(10)), "The mouse should enter the border.");
                }
                finally
                {
                    UIExecutor.Execute(() => { border.PointerEntered -= onPointerEntered; });
                }
            }

            using (var borderContextRequested = new EventTester<Border, ContextRequestedEventArgs>(border, "ContextRequested", contextRequestedHandler))
            using (var rootContextRequested = EventTester<Grid, ContextRequestedEventArgs>.FromRoutedEvent(root, "ContextRequested", (t, u) => { } /*No action required*/))
            {
                TestServices.InputHelper.MouseButtonDown(border, 0, 0, MouseButton.Right);
                TestServices.WindowHelper.WaitForIdle();
                TestServices.InputHelper.MouseButtonUp(border, 0, 0, MouseButton.Right);

                borderContextRequested.Wait();
                rootContextRequested.Wait();
                TestServices.WindowHelper.WaitForIdle();
                UIExecutor.Execute(() =>
                {
                    Verify.IsTrue(rootContextRequested.HasFired);
                });
            }
        }

        [TestMethod]
        public void VerifyContextMenuCanBeOpenedThroughUIA()
        {
            Button button = null;
            MenuFlyout flyout = null;
            bool flyoutOpened = false;

            UIExecutor.Execute(() =>
            {
                button = new Button();
                flyout = new MenuFlyout();
                flyout.Items.Add(new MenuFlyoutItem { Text = "Item #1" });
                flyout.Opened += delegate { flyoutOpened = true; };

                button.ContextFlyout = flyout;
                TestServices.WindowHelper.WindowContent = button;
            });
            TestServices.WindowHelper.WaitForIdle();

            UIExecutor.Execute(() =>
            {
                FrameworkElementAutomationPeer.FromElement(button).ShowContextMenu();
            });
            TestServices.WindowHelper.WaitForIdle();
            Verify.IsTrue(flyoutOpened);

            UIExecutor.Execute(() =>
            {
                flyout.Hide();
            });
            TestServices.WindowHelper.WaitForIdle();
        }

        [TestMethod]
        [TestProperty("Description", "Validates position of ContextFlyout when right-clicking a Button at various scale factors.")]
        [TestProperty("Hosting:Mode", "WPF")]
        [TestProperty("TestPass:MaxOSVer", WindowsOSVersion._22H2)]    // This test is currently failing on 23h2.
        public void VerifyContextMenuPositionWithMouse()
        {
            VerifyContextMenuPosition(scale: 1.0f, withMouse: true, canDrag: false);
            VerifyContextMenuPosition(scale: 1.5f, withMouse: true, canDrag: false);
            VerifyContextMenuPosition(scale: 2.0f, withMouse: true, canDrag: false);
        }

        [TestMethod]
        [TestProperty("Description", "Validates position of ContextFlyout when holding a Button at various scale factors.")]
        [TestProperty("Hosting:Mode", "WPF")]
        [TestProperty("TestPass:MaxOSVer", WindowsOSVersion._22H2)]    // This test is currently failing on 23h2.
        public void VerifyContextMenuPositionWithTouch()
        {
            VerifyContextMenuPosition(scale: 1.0f, withMouse: false, canDrag: false);
            VerifyContextMenuPosition(scale: 1.5f, withMouse: false, canDrag: false);
            VerifyContextMenuPosition(scale: 2.0f, withMouse: false, canDrag: false);
        }

        [TestMethod]
        [TestProperty("Description", "Validates position of ContextFlyout when holding a ListViewItem at various scale factors.")]
        [TestProperty("Hosting:Mode", "WPF")]
        public void VerifyContextMenuPositionWithTouchOnDraggableElement()
        {
            VerifyContextMenuPosition(scale: 1.0f, withMouse: false, canDrag: true);
            VerifyContextMenuPosition(scale: 1.5f, withMouse: false, canDrag: true);
            VerifyContextMenuPosition(scale: 2.0f, withMouse: false, canDrag: true);
        }

        [TestMethod]
        [TestProperty("Description", "Validates that Shift+F10 on a focused ListViewItem with its own ContextFlyout brings the item back into view when it was scrolled away. Regression test for microsoft-ui-xaml#12284.")]
        [TestProperty("Hosting:Mode", "WPF")]
        public void VerifyShiftF10BringsScrolledAwayListViewItemIntoViewWithItemFlyout()
        {
            VerifyShiftF10BringsScrolledAwayListViewItemIntoView(flyoutOnList: false, scrollToEnd: false);
            VerifyShiftF10BringsScrolledAwayListViewItemIntoView(flyoutOnList: false, scrollToEnd: true);
        }

        [TestMethod]
        [TestProperty("Description", "Validates that Shift+F10 on a focused ListViewItem whose ListView has the ContextFlyout brings the item back into view when it was scrolled away. Regression test for microsoft-ui-xaml#12284.")]
        [TestProperty("Hosting:Mode", "WPF")]
        public void VerifyShiftF10BringsScrolledAwayListViewItemIntoViewWithListFlyout()
        {
            VerifyShiftF10BringsScrolledAwayListViewItemIntoView(flyoutOnList: true, scrollToEnd: false);
            VerifyShiftF10BringsScrolledAwayListViewItemIntoView(flyoutOnList: true, scrollToEnd: true);
        }

        private void VerifyShiftF10BringsScrolledAwayListViewItemIntoView(bool flyoutOnList, bool scrollToEnd)
        {
            Log.Comment($">> VerifyShiftF10BringsScrolledAwayListViewItemIntoView flyoutOnList={flyoutOnList}, scrollToEnd={scrollToEnd}");

            ListView listView = null;
            ScrollViewer scrollViewer = null;
            MenuFlyout menuFlyout = null;
            AutoResetEvent menuFlyoutOpenedEvent = new AutoResetEvent(false);

            UIExecutor.Execute(() =>
            {
                listView = new ListView()
                {
                    Width = 300,
                    Height = 300,
                    HorizontalAlignment = HorizontalAlignment.Left,
                    VerticalAlignment = VerticalAlignment.Top,
                    ItemsSource = Enumerable.Range(0, 500).Select(i => $"Item {i}").ToList()
                };

                menuFlyout = new MenuFlyout();
                menuFlyout.Items.Add(new MenuFlyoutItem() { Text = "Item #1" });
                menuFlyout.Opened += delegate { menuFlyoutOpenedEvent.Set(); };

                if (flyoutOnList)
                {
                    listView.ContextFlyout = menuFlyout;
                }
                else
                {
                    listView.ContainerContentChanging += (sender, args) =>
                    {
                        if (args.ItemIndex == 0)
                        {
                            args.ItemContainer.ContextFlyout = menuFlyout;
                        }
                    };
                }

                TestServices.WindowHelper.WindowContent = listView;
            });
            TestServices.WindowHelper.WaitForIdle();

            bool focused = false;
            UIExecutor.Execute(() =>
            {
                scrollViewer = listView.FindElementOfTypeInSubtree<ScrollViewer>();
                focused = ((ListViewItem)listView.ContainerFromIndex(0)).Focus(FocusState.Keyboard);
            });
            TestServices.WindowHelper.WaitForIdle();
            Verify.IsTrue(focused, "Item 0 should take keyboard focus");

            // Scrolling with the wheel or ChangeView doesn't move focus, so item 0 stays focused but out of view.
            UIExecutor.Execute(() =>
            {
                scrollViewer.ChangeView(null, scrollToEnd ? scrollViewer.ScrollableHeight : scrollViewer.ViewportHeight, null, true);
            });
            TestServices.WindowHelper.WaitForIdle();

            bool itemFullyVisibleBefore = true;
            double offsetBefore = 0;
            UIExecutor.Execute(() =>
            {
                offsetBefore = scrollViewer.VerticalOffset;
                itemFullyVisibleBefore = IsListViewItemFullyInViewport(listView, scrollViewer, 0);
            });
            Verify.IsTrue(offsetBefore > 0, "ListView should have been scrolled");
            Verify.IsFalse(itemFullyVisibleBefore, "Precondition: focused item 0 must be scrolled out of view");

            Log.Comment("Hit Shift-F10 on the focused, scrolled-away ListViewItem");
            TestServices.KeyboardHelper.PressKeySequence("$d$_shift#$d$_f10#$u$_f10#$u$_shift");
            TestServices.WindowHelper.WaitForIdle();
            Verify.IsTrue(menuFlyoutOpenedEvent.WaitOne(TimeSpan.FromSeconds(5)), "Wait for menuFlyoutOpenedEvent");

            bool itemFullyVisibleAfter = false;
            bool flyoutTargetIsItem0 = false;
            UIExecutor.Execute(() =>
            {
                itemFullyVisibleAfter = IsListViewItemFullyInViewport(listView, scrollViewer, 0);
                flyoutTargetIsItem0 = ReferenceEquals(menuFlyout.Target, listView.ContainerFromIndex(0));
                menuFlyout.Hide();
            });
            TestServices.WindowHelper.WaitForIdle();

            Verify.IsTrue(flyoutTargetIsItem0, "The flyout should be anchored to the focused item");
            Verify.IsTrue(itemFullyVisibleAfter, "Shift-F10 should bring the focused item into view so the flyout is not anchored off-screen");
        }

        [TestMethod]
        [TestProperty("Description", "Validates that Shift+F10 on a focused ListViewItem brings it into view when the ListView itself was scrolled partly or fully out of view in an outer ScrollViewer. Regression test for microsoft-ui-xaml#12284.")]
        [TestProperty("Hosting:Mode", "WPF")]
        public void VerifyShiftF10BringsListViewItemIntoViewInOuterScrollViewer()
        {
            VerifyShiftF10BringsListViewItemIntoViewInOuterScrollViewer(listFullyOutOfView: false, scrollInnerListAway: false);
            VerifyShiftF10BringsListViewItemIntoViewInOuterScrollViewer(listFullyOutOfView: true, scrollInnerListAway: false);
            VerifyShiftF10BringsListViewItemIntoViewInOuterScrollViewer(listFullyOutOfView: false, scrollInnerListAway: true);
            VerifyShiftF10BringsListViewItemIntoViewInOuterScrollViewer(listFullyOutOfView: true, scrollInnerListAway: true);

            // A StackPanel items panel (not a modern panel) applies the list's own scroll differently.
            VerifyShiftF10BringsListViewItemIntoViewInOuterScrollViewer(listFullyOutOfView: false, scrollInnerListAway: true, stackPanelItemsPanel: true);
            VerifyShiftF10BringsListViewItemIntoViewInOuterScrollViewer(listFullyOutOfView: true, scrollInnerListAway: true, stackPanelItemsPanel: true);
        }

        private void VerifyShiftF10BringsListViewItemIntoViewInOuterScrollViewer(bool listFullyOutOfView, bool scrollInnerListAway, bool stackPanelItemsPanel = false)
        {
            Log.Comment($">> VerifyShiftF10BringsListViewItemIntoViewInOuterScrollViewer listFullyOutOfView={listFullyOutOfView}, scrollInnerListAway={scrollInnerListAway}, stackPanelItemsPanel={stackPanelItemsPanel}");

            ScrollViewer outerScrollViewer = null;
            ScrollViewer innerScrollViewer = null;
            ListView listView = null;
            MenuFlyout menuFlyout = null;
            AutoResetEvent menuFlyoutOpenedEvent = new AutoResetEvent(false);

            UIExecutor.Execute(() =>
            {
                listView = new ListView()
                {
                    Height = 200,
                    ItemsSource = Enumerable.Range(0, 50).Select(i => $"Item {i}").ToList()
                };

                if (stackPanelItemsPanel)
                {
                    listView.ItemsPanel = (ItemsPanelTemplate)XamlReader.Load(
                        "<ItemsPanelTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><StackPanel /></ItemsPanelTemplate>");
                }

                menuFlyout = new MenuFlyout();
                menuFlyout.Items.Add(new MenuFlyoutItem() { Text = "Item #1" });
                menuFlyout.Opened += delegate { menuFlyoutOpenedEvent.Set(); };

                if (stackPanelItemsPanel)
                {
                    // A non-virtualizing panel never raises ContainerContentChanging, so put the flyout on the list.
                    listView.ContextFlyout = menuFlyout;
                }
                else
                {
                    listView.ContainerContentChanging += (sender, args) =>
                    {
                        if (args.ItemIndex == 0)
                        {
                            args.ItemContainer.ContextFlyout = menuFlyout;
                        }
                    };
                }

                // 500px spacers around the 200px list: the outer extent is 1200px for a 300px viewport.
                var panel = new StackPanel();
                panel.Children.Add(new Border() { Height = 500 });
                panel.Children.Add(listView);
                panel.Children.Add(new Border() { Height = 500 });

                outerScrollViewer = new ScrollViewer()
                {
                    Width = 300,
                    Height = 300,
                    HorizontalAlignment = HorizontalAlignment.Left,
                    VerticalAlignment = VerticalAlignment.Top,
                    Content = panel
                };

                TestServices.WindowHelper.WindowContent = outerScrollViewer;
            });
            TestServices.WindowHelper.WaitForIdle();

            UIExecutor.Execute(() =>
            {
                outerScrollViewer.ChangeView(null, 450, null, true);
            });
            TestServices.WindowHelper.WaitForIdle();

            bool focused = false;
            UIExecutor.Execute(() =>
            {
                focused = ((ListViewItem)listView.ContainerFromIndex(0)).Focus(FocusState.Keyboard);
            });
            TestServices.WindowHelper.WaitForIdle();
            Verify.IsTrue(focused, "Item 0 should take keyboard focus");

            if (scrollInnerListAway)
            {
                // Item 0 also leaves the list's own viewport, so both scrollers must bring it back.
                UIExecutor.Execute(() =>
                {
                    innerScrollViewer = listView.FindElementOfTypeInSubtree<ScrollViewer>();
                    innerScrollViewer.ChangeView(null, innerScrollViewer.ScrollableHeight, null, true);
                });
                TestServices.WindowHelper.WaitForIdle();
            }

            // Scrolling the outer viewer doesn't move focus: item 0 stays focused but is no longer in view.
            UIExecutor.Execute(() =>
            {
                outerScrollViewer.ChangeView(null, listFullyOutOfView ? outerScrollViewer.ScrollableHeight : 600, null, true);
            });
            TestServices.WindowHelper.WaitForIdle();

            bool itemFullyVisibleBefore = true;
            UIExecutor.Execute(() =>
            {
                itemFullyVisibleBefore = IsListViewItemFullyInViewport(listView, outerScrollViewer, 0);
            });
            Verify.IsFalse(itemFullyVisibleBefore, "Precondition: focused item 0 must be scrolled out of view of the outer ScrollViewer");

            Log.Comment("Hit Shift-F10 on the focused ListViewItem");
            TestServices.KeyboardHelper.PressKeySequence("$d$_shift#$d$_f10#$u$_f10#$u$_shift");
            TestServices.WindowHelper.WaitForIdle();
            UIExecutor.Execute(() =>
            {
                var container = listView.ContainerFromIndex(0);
                Log.Comment($"After Shift-F10: outer offset={outerScrollViewer.VerticalOffset}, inner offset={innerScrollViewer?.VerticalOffset}, " +
                    $"item 0 container realized={container != null}, focused element is item 0={ReferenceEquals(FocusManager.GetFocusedElement(listView.XamlRoot), container)}");
                IsListViewItemFullyInViewport(listView, outerScrollViewer, 0);
            });
            Verify.IsTrue(menuFlyoutOpenedEvent.WaitOne(TimeSpan.FromSeconds(5)), "Wait for menuFlyoutOpenedEvent");

            bool itemFullyVisibleAfter = false;
            bool itemFullyVisibleInList = true;
            bool flyoutTargetIsItem0 = false;
            UIExecutor.Execute(() =>
            {
                itemFullyVisibleAfter = IsListViewItemFullyInViewport(listView, outerScrollViewer, 0);
                itemFullyVisibleInList = innerScrollViewer == null || IsListViewItemFullyInViewport(listView, innerScrollViewer, 0);
                flyoutTargetIsItem0 = ReferenceEquals(menuFlyout.Target, listView.ContainerFromIndex(0));
                menuFlyout.Hide();
            });
            TestServices.WindowHelper.WaitForIdle();

            Verify.IsTrue(flyoutTargetIsItem0, "The flyout should be anchored to the focused item");
            Verify.IsTrue(itemFullyVisibleInList, "Shift-F10 should bring the focused item into view of the list itself");
            Verify.IsTrue(itemFullyVisibleAfter, "Shift-F10 should bring the focused item into view of the outer ScrollViewer too, so the flyout is not anchored off-screen");
        }

        [TestMethod]
        [TestProperty("Description", "Validates that Shift+F10 still brings the focused item into view and anchors its flyout to it when items were inserted above it while it was scrolled away, so its container is no longer mapped to an index. Regression test for microsoft-ui-xaml#12284.")]
        [TestProperty("Hosting:Mode", "WPF")]
        public void VerifyShiftF10BringsFocusedItemIntoViewAfterItemsInsertedAbove()
        {
            ListView listView = null;
            ScrollViewer scrollViewer = null;
            ObservableCollection<string> items = null;
            object flyoutTarget = null;
            AutoResetEvent menuFlyoutOpenedEvent = new AutoResetEvent(false);
            MenuFlyout openedFlyout = null;

            UIExecutor.Execute(() =>
            {
                items = new ObservableCollection<string>(Enumerable.Range(0, 500).Select(i => $"Item {i}"));
                listView = new ListView()
                {
                    Width = 300,
                    Height = 300,
                    HorizontalAlignment = HorizontalAlignment.Left,
                    VerticalAlignment = VerticalAlignment.Top,
                    ItemsSource = items
                };

                // Every container gets its own flyout: the container realized for the item after the insert is a different one.
                listView.ContainerContentChanging += (sender, args) =>
                {
                    if (args.ItemContainer.ContextFlyout == null)
                    {
                        var flyout = new MenuFlyout();
                        flyout.Items.Add(new MenuFlyoutItem() { Text = "Item #1" });
                        flyout.Opened += (s, e) =>
                        {
                            openedFlyout = (MenuFlyout)s;
                            flyoutTarget = openedFlyout.Target;
                            menuFlyoutOpenedEvent.Set();
                        };
                        args.ItemContainer.ContextFlyout = flyout;
                    }
                };

                TestServices.WindowHelper.WindowContent = listView;
            });
            TestServices.WindowHelper.WaitForIdle();

            bool focused = false;
            UIExecutor.Execute(() =>
            {
                scrollViewer = listView.FindElementOfTypeInSubtree<ScrollViewer>();
                focused = ((ListViewItem)listView.ContainerFromIndex(0)).Focus(FocusState.Keyboard);
            });
            TestServices.WindowHelper.WaitForIdle();
            Verify.IsTrue(focused, "Item 0 should take keyboard focus");

            UIExecutor.Execute(() =>
            {
                scrollViewer.ChangeView(null, scrollViewer.ScrollableHeight, null, true);
            });
            TestServices.WindowHelper.WaitForIdle();

            // The focused item moves from index 0 to index 5. Its container keeps focus but is no longer mapped to an index.
            UIExecutor.Execute(() =>
            {
                for (int i = 0; i < 5; i++)
                {
                    items.Insert(0, $"New {i}");
                }
            });
            TestServices.WindowHelper.WaitForIdle();

            double offsetBefore = 0;
            UIExecutor.Execute(() =>
            {
                offsetBefore = scrollViewer.VerticalOffset;
            });
            Verify.IsTrue(offsetBefore > 0, "The list should still be scrolled away from the focused item");

            Log.Comment("Hit Shift-F10 on the focused item whose container is no longer mapped to an index");
            TestServices.KeyboardHelper.PressKeySequence("$d$_shift#$d$_f10#$u$_f10#$u$_shift");
            TestServices.WindowHelper.WaitForIdle();
            Verify.IsTrue(menuFlyoutOpenedEvent.WaitOne(TimeSpan.FromSeconds(5)), "Wait for menuFlyoutOpenedEvent");

            bool targetHoldsFocusedItem = false;
            bool targetFullyVisible = false;
            double offsetAfter = 0;
            UIExecutor.Execute(() =>
            {
                var target = flyoutTarget as ListViewItem;
                targetHoldsFocusedItem = target != null && Equals(target.Content, "Item 0");
                targetFullyVisible = targetHoldsFocusedItem && ReferenceEquals(target, listView.ContainerFromIndex(5)) && IsListViewItemFullyInViewport(listView, scrollViewer, 5);
                offsetAfter = scrollViewer.VerticalOffset;
                openedFlyout.Hide();
            });
            TestServices.WindowHelper.WaitForIdle();

            Verify.IsTrue(targetHoldsFocusedItem, "The flyout should be anchored to a container holding the focused item");
            Verify.IsTrue(offsetAfter < offsetBefore, "Shift-F10 should scroll the list towards the focused item");
            Verify.IsTrue(targetFullyVisible, "The container the flyout is anchored to should be fully in view");
        }

        [TestMethod]
        [TestProperty("Description", "Validates that Shift+F10 still shows the flyout when the focused item's container went stale and only that original container had a ContextFlyout. Regression test for microsoft-ui-xaml#12284.")]
        [TestProperty("Hosting:Mode", "WPF")]
        public void VerifyShiftF10ShowsFlyoutOfOriginalContainerAfterItemsInsertedAbove()
        {
            VerifyShiftF10AfterItemsInsertedAbove(flyoutOnList: false);
        }

        [TestMethod]
        [TestProperty("Description", "Validates that Shift+F10 shows the ListView's ContextFlyout on the realized container after items were inserted above the focused, scrolled-away item. Regression test for microsoft-ui-xaml#12284.")]
        [TestProperty("Hosting:Mode", "WPF")]
        public void VerifyShiftF10ShowsListFlyoutAfterItemsInsertedAbove()
        {
            VerifyShiftF10AfterItemsInsertedAbove(flyoutOnList: true);
        }

        private void VerifyShiftF10AfterItemsInsertedAbove(bool flyoutOnList)
        {
            Log.Comment($">> VerifyShiftF10AfterItemsInsertedAbove flyoutOnList={flyoutOnList}");

            ListView listView = null;
            ScrollViewer scrollViewer = null;
            ObservableCollection<string> items = null;
            MenuFlyout menuFlyout = null;
            object flyoutTarget = null;
            AutoResetEvent menuFlyoutOpenedEvent = new AutoResetEvent(false);

            UIExecutor.Execute(() =>
            {
                items = new ObservableCollection<string>(Enumerable.Range(0, 500).Select(i => $"Item {i}"));
                listView = new ListView()
                {
                    Width = 300,
                    Height = 300,
                    HorizontalAlignment = HorizontalAlignment.Left,
                    VerticalAlignment = VerticalAlignment.Top,
                    ItemsSource = items
                };

                menuFlyout = new MenuFlyout();
                menuFlyout.Items.Add(new MenuFlyoutItem() { Text = "Item #1" });
                menuFlyout.Opened += (s, e) =>
                {
                    flyoutTarget = ((MenuFlyout)s).Target;
                    menuFlyoutOpenedEvent.Set();
                };

                if (flyoutOnList)
                {
                    listView.ContextFlyout = menuFlyout;
                }
                else
                {
                    // Only the first container realized for item 0 gets a flyout. After the insert, the container
                    // realized for that item at index 5 has none, so the original container's flyout must be used.
                    bool assigned = false;
                    listView.ContainerContentChanging += (sender, args) =>
                    {
                        if (!assigned && args.ItemIndex == 0)
                        {
                            assigned = true;
                            args.ItemContainer.ContextFlyout = menuFlyout;
                        }
                    };
                }

                TestServices.WindowHelper.WindowContent = listView;
            });
            TestServices.WindowHelper.WaitForIdle();

            bool focused = false;
            UIExecutor.Execute(() =>
            {
                scrollViewer = listView.FindElementOfTypeInSubtree<ScrollViewer>();
                focused = ((ListViewItem)listView.ContainerFromIndex(0)).Focus(FocusState.Keyboard);
            });
            TestServices.WindowHelper.WaitForIdle();
            Verify.IsTrue(focused, "Item 0 should take keyboard focus");

            UIExecutor.Execute(() =>
            {
                scrollViewer.ChangeView(null, scrollViewer.ScrollableHeight, null, true);
            });
            TestServices.WindowHelper.WaitForIdle();

            UIExecutor.Execute(() =>
            {
                for (int i = 0; i < 5; i++)
                {
                    items.Insert(0, $"New {i}");
                }
            });
            TestServices.WindowHelper.WaitForIdle();

            Log.Comment("Hit Shift-F10 on the focused item whose container is no longer mapped to an index");
            TestServices.KeyboardHelper.PressKeySequence("$d$_shift#$d$_f10#$u$_f10#$u$_shift");
            TestServices.WindowHelper.WaitForIdle();
            Verify.IsTrue(menuFlyoutOpenedEvent.WaitOne(TimeSpan.FromSeconds(5)), "Wait for menuFlyoutOpenedEvent");

            bool targetHoldsFocusedItem = false;
            bool targetFullyVisible = false;
            UIExecutor.Execute(() =>
            {
                var target = flyoutTarget as ListViewItem;
                targetHoldsFocusedItem = target != null && Equals(target.Content, "Item 0");
                targetFullyVisible = targetHoldsFocusedItem && ReferenceEquals(target, listView.ContainerFromIndex(5)) && IsListViewItemFullyInViewport(listView, scrollViewer, 5);
                menuFlyout.Hide();
            });
            TestServices.WindowHelper.WaitForIdle();

            Verify.IsTrue(targetHoldsFocusedItem, "The flyout should be anchored to a container holding the focused item");
            Verify.IsTrue(targetFullyVisible, "The container the flyout is anchored to should be fully in view");
        }

        [TestMethod]
        [TestProperty("Description", "Validates that Shift+F10 shows the flyout on the right item when the collection gains items above it while the list is scrolled to it. Regression test for microsoft-ui-xaml#12284.")]
        [TestProperty("Hosting:Mode", "WPF")]
        public void VerifyShiftF10TargetsTheFocusedItemWhenItemsAreInsertedDuringScroll()
        {
            VerifyShiftF10WhenCollectionChangesDuringScroll(removeFocusedItem: false);
        }

        [TestMethod]
        [TestProperty("Description", "Validates that Shift+F10 doesn't show a flyout for another item when the focused item is removed while the list is scrolled to it. Regression test for microsoft-ui-xaml#12284.")]
        [TestProperty("Hosting:Mode", "WPF")]
        public void VerifyShiftF10ShowsNoFlyoutWhenFocusedItemIsRemovedDuringScroll()
        {
            VerifyShiftF10WhenCollectionChangesDuringScroll(removeFocusedItem: true);
        }

        private void VerifyShiftF10WhenCollectionChangesDuringScroll(bool removeFocusedItem)
        {
            Log.Comment($">> VerifyShiftF10WhenCollectionChangesDuringScroll removeFocusedItem={removeFocusedItem}");

            ListView listView = null;
            ScrollViewer scrollViewer = null;
            ObservableCollection<string> items = null;
            MenuFlyout menuFlyout = null;
            object flyoutTarget = null;
            AutoResetEvent menuFlyoutOpenedEvent = new AutoResetEvent(false);
            bool changeOnScroll = false;
            bool changedDuringScroll = false;
            bool changedBeforeFlyoutOpened = false;

            UIExecutor.Execute(() =>
            {
                items = new ObservableCollection<string>(Enumerable.Range(0, 500).Select(i => $"Item {i}"));
                listView = new ListView()
                {
                    Width = 300,
                    Height = 300,
                    HorizontalAlignment = HorizontalAlignment.Left,
                    VerticalAlignment = VerticalAlignment.Top,
                    ItemsSource = items
                };

                menuFlyout = new MenuFlyout();
                menuFlyout.Items.Add(new MenuFlyoutItem() { Text = "Item #1" });
                menuFlyout.Opened += (s, e) =>
                {
                    changedBeforeFlyoutOpened = changedDuringScroll;
                    flyoutTarget = ((MenuFlyout)s).Target;
                    menuFlyoutOpenedEvent.Set();
                };

                if (removeFocusedItem)
                {
                    // Only on the container of the item that is removed: a list-level flyout would still open on
                    // the list when the item declines the request, which is expected.
                    bool assigned = false;
                    listView.ContainerContentChanging += (sender, args) =>
                    {
                        if (!assigned && args.ItemIndex == 0)
                        {
                            assigned = true;
                            args.ItemContainer.ContextFlyout = menuFlyout;
                        }
                    };
                }
                else
                {
                    listView.ContextFlyout = menuFlyout;
                }

                // An app can change the collection from LayoutUpdated, which UpdateLayout raises synchronously, so it
                // can run while the list is scrolled to the item. Arm when F10 goes down, then change the collection
                // on the next LayoutUpdated, which is inside that scroll.
                listView.PreviewKeyDown += (s, e) =>
                {
                    if (e.Key == global::Windows.System.VirtualKey.F10)
                    {
                        changeOnScroll = true;
                    }
                };

                listView.LayoutUpdated += (s, e) =>
                {
                    if (changeOnScroll)
                    {
                        changeOnScroll = false;
                        changedDuringScroll = true;
                        if (removeFocusedItem)
                        {
                            items.RemoveAt(0);
                        }
                        else
                        {
                            items.Insert(0, "Inserted during layout");
                        }
                    }
                };

                TestServices.WindowHelper.WindowContent = listView;
            });
            TestServices.WindowHelper.WaitForIdle();

            bool focused = false;
            UIExecutor.Execute(() =>
            {
                scrollViewer = listView.FindElementOfTypeInSubtree<ScrollViewer>();
                focused = ((ListViewItem)listView.ContainerFromIndex(0)).Focus(FocusState.Keyboard);
            });
            TestServices.WindowHelper.WaitForIdle();
            Verify.IsTrue(focused, "Item 0 should take keyboard focus");

            UIExecutor.Execute(() =>
            {
                scrollViewer.ChangeView(null, scrollViewer.ScrollableHeight, null, true);
            });
            TestServices.WindowHelper.WaitForIdle();

            Log.Comment("Hit Shift-F10 on the focused, scrolled-away item");
            TestServices.KeyboardHelper.PressKeySequence("$d$_shift#$d$_f10#$u$_f10#$u$_shift");
            TestServices.WindowHelper.WaitForIdle();
            Verify.IsTrue(changedDuringScroll, "Precondition: the collection must change while the list scrolls to the item");

            if (removeFocusedItem)
            {
                bool opened = menuFlyoutOpenedEvent.WaitOne(TimeSpan.FromSeconds(2));
                UIExecutor.Execute(() =>
                {
                    Log.Comment($"Flyout opened={opened}, target content={(flyoutTarget as ListViewItem)?.Content}, first item now={items[0]}, count={items.Count}");
                });
                Verify.IsFalse(opened, "No flyout should open for an item that no longer exists");
                return;
            }

            Verify.IsTrue(menuFlyoutOpenedEvent.WaitOne(TimeSpan.FromSeconds(5)), "Wait for menuFlyoutOpenedEvent");
            Verify.IsTrue(changedBeforeFlyoutOpened, "Precondition: the collection must change before the flyout opens, while the list scrolls to the item");

            bool targetHoldsFocusedItem = false;
            bool targetFullyVisible = false;
            UIExecutor.Execute(() =>
            {
                var target = flyoutTarget as ListViewItem;
                targetHoldsFocusedItem = target != null && Equals(target.Content, "Item 0");
                int index = items.IndexOf("Item 0");
                targetFullyVisible = targetHoldsFocusedItem && ReferenceEquals(target, listView.ContainerFromIndex(index)) && IsListViewItemFullyInViewport(listView, scrollViewer, index);
                menuFlyout.Hide();
            });
            TestServices.WindowHelper.WaitForIdle();

            Verify.IsTrue(targetHoldsFocusedItem, "The flyout should be anchored to the item that had focus, not to another item");
            Verify.IsTrue(targetFullyVisible, "The container the flyout is anchored to should be fully in view");
        }

        [TestMethod]
        [TestProperty("Description", "Validates that Shift+F10 brings a focused item into view when its ListView sits inside a row of an outer ListView that was scrolled far away. Regression test for microsoft-ui-xaml#12284.")]
        [TestProperty("Hosting:Mode", "WPF")]
        public void VerifyShiftF10BringsItemIntoViewInsideScrolledAwayOuterListViewRow()
        {
            const int focusedRow = 100;
            ListView outerList = null;
            ListView innerList = null;
            ScrollViewer outerScrollViewer = null;
            ScrollViewer innerScrollViewer = null;
            MenuFlyout menuFlyout = null;
            object flyoutTarget = null;
            AutoResetEvent menuFlyoutOpenedEvent = new AutoResetEvent(false);

            UIExecutor.Execute(() =>
            {
                menuFlyout = new MenuFlyout();
                menuFlyout.Items.Add(new MenuFlyoutItem() { Text = "Item #1" });
                menuFlyout.Opened += (s, e) =>
                {
                    flyoutTarget = ((MenuFlyout)s).Target;
                    menuFlyoutOpenedEvent.Set();
                };

                outerList = new ListView()
                {
                    Width = 300,
                    Height = 300,
                    HorizontalAlignment = HorizontalAlignment.Left,
                    VerticalAlignment = VerticalAlignment.Top,
                    ItemsSource = Enumerable.Range(0, 200).Select(i => $"Row {i}").ToList(),
                    ItemTemplate = (DataTemplate)XamlReader.Load(
                        "<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><StackPanel><TextBlock Text='{Binding}' /><ListView Height='120' /></StackPanel></DataTemplate>")
                };

                outerList.ContainerContentChanging += (sender, args) =>
                {
                    // Containers are recycled between rows, so set the inner list up on every preparation.
                    var inner = args.ItemContainer.FindElementOfTypeInSubtree<ListView>();
                    if (!args.InRecycleQueue && inner != null)
                    {
                        inner.ItemsSource = Enumerable.Range(0, 20).Select(i => $"Inner {args.ItemIndex}.{i}").ToList();
                        inner.ContextFlyout = args.ItemIndex == focusedRow ? menuFlyout : null;
                    }
                };

                TestServices.WindowHelper.WindowContent = outerList;
            });
            TestServices.WindowHelper.WaitForIdle();

            // A row in the middle: moving the outer list to its top can't accidentally bring it into view.
            UIExecutor.Execute(() =>
            {
                outerList.ScrollIntoView(outerList.Items[focusedRow]);
            });
            TestServices.WindowHelper.WaitForIdle();

            bool focused = false;
            UIExecutor.Execute(() =>
            {
                outerScrollViewer = outerList.FindElementOfTypeInSubtree<ScrollViewer>();
                innerList = ((ListViewItem)outerList.ContainerFromIndex(focusedRow)).FindElementOfTypeInSubtree<ListView>();
                innerScrollViewer = innerList.FindElementOfTypeInSubtree<ScrollViewer>();
                focused = ((ListViewItem)innerList.ContainerFromIndex(0)).Focus(FocusState.Keyboard);
            });
            TestServices.WindowHelper.WaitForIdle();
            Verify.IsTrue(focused, "Inner item 0 should take keyboard focus");

            // Far enough that the focused row is well beyond the outer list's cache.
            UIExecutor.Execute(() =>
            {
                outerScrollViewer.ChangeView(null, outerScrollViewer.ScrollableHeight, null, true);
            });
            TestServices.WindowHelper.WaitForIdle();

            bool visibleBefore = true;
            bool stillFocused = false;
            UIExecutor.Execute(() =>
            {
                visibleBefore = IsListViewItemFullyInViewport(innerList, outerScrollViewer, 0);
                stillFocused = ReferenceEquals(FocusManager.GetFocusedElement(outerList.XamlRoot), innerList.ContainerFromIndex(0));
            });
            Verify.IsTrue(stillFocused, "Precondition: the inner item should keep focus while its row is scrolled away");
            Verify.IsFalse(visibleBefore, "Precondition: the focused inner item must be out of view");

            Log.Comment("Hit Shift-F10 on the focused inner item");
            TestServices.KeyboardHelper.PressKeySequence("$d$_shift#$d$_f10#$u$_f10#$u$_shift");
            TestServices.WindowHelper.WaitForIdle();
            UIExecutor.Execute(() =>
            {
                var container = innerList.ContainerFromIndex(0);
                Log.Comment($"After Shift-F10: outer offset={outerScrollViewer.VerticalOffset}, inner offset={innerScrollViewer.VerticalOffset}, " +
                    $"inner item 0 realized={container != null}, focused element is inner item 0={ReferenceEquals(FocusManager.GetFocusedElement(outerList.XamlRoot), container)}");
                IsListViewItemFullyInViewport(innerList, outerScrollViewer, 0);
            });
            Verify.IsTrue(menuFlyoutOpenedEvent.WaitOne(TimeSpan.FromSeconds(5)), "Wait for menuFlyoutOpenedEvent");

            bool targetIsInnerItem0 = false;
            bool visibleInOuter = false;
            bool visibleInInner = false;
            UIExecutor.Execute(() =>
            {
                targetIsInnerItem0 = ReferenceEquals(flyoutTarget, innerList.ContainerFromIndex(0));
                visibleInOuter = IsListViewItemFullyInViewport(innerList, outerScrollViewer, 0);
                visibleInInner = IsListViewItemFullyInViewport(innerList, innerScrollViewer, 0);
                menuFlyout.Hide();
            });
            TestServices.WindowHelper.WaitForIdle();

            Verify.IsTrue(targetIsInnerItem0, "The flyout should be anchored to the focused inner item");
            Verify.IsTrue(visibleInInner, "The focused item should be in view of the inner list");
            Verify.IsTrue(visibleInOuter, "The focused item should be in view of the outer list, so the flyout is not anchored off-screen");
        }

        private static bool IsListViewItemFullyInViewport(ListView listView, ScrollViewer scrollViewer, int index)
        {
            const double tolerance = 1.0;

            // An unrealized container can't be in view.
            var container = listView.ContainerFromIndex(index) as FrameworkElement;
            if (container == null)
            {
                return false;
            }

            Rect bounds = container.TransformToVisual(scrollViewer).TransformBounds(new Rect(0, 0, container.ActualWidth, container.ActualHeight));
            Log.Comment($"Item {index} bounds relative to the ScrollViewer: {bounds}; viewport height: {scrollViewer.ViewportHeight}");
            return bounds.Top >= -tolerance && bounds.Bottom <= scrollViewer.ViewportHeight + tolerance;
        }

        private void VerifyContextMenuPosition(float scale, bool withMouse, bool canDrag)
        {
            Log.Comment($">> ----------------------------------------------------------------");
            Log.Comment($">> VerifyContextMenuPosition scale={scale}, withMouse={withMouse}, canDrag={canDrag}");

            int padding = 30;
            int contextMenuClickHorizontalOffset = 50;
            int contextMenuClickVerticalOffset = withMouse ? 30 : -20;  // Touch will open the context menu to the top, and click will open the menu to the bottom
            Point gesturePosition = new Point();
            Control control = null;
            MenuFlyout menuFlyout = null;
            bool menuFlyoutOpen = false;
            AutoResetEvent menuFlyoutOpenedEvent = new AutoResetEvent(false);
            AutoResetEvent menuFlyoutClosedEvent = new AutoResetEvent(false);
            AutoResetEvent menuFlyoutItemClickEvent = new AutoResetEvent(false);

            TestServices.WindowHelper.SetWindowSizeOverrideWithScale(new Size(300, 300), scale);

            UIExecutor.Execute(() =>
            {
                Control rootElement = null;

                if (canDrag)
                {
                    control = new ListViewItem()
                    {
                        Content = "ListViewItem",
                    };

                    ListView listView = new ListView()
                    {
                        CanDragItems = true,
                        Padding = new Thickness(padding),
                        VerticalAlignment = VerticalAlignment.Top
                    };

                    listView.Items.Add(control);
                    rootElement = listView;
                }
                else
                {
                    control = new Button()
                    {
                        Content = "Button",
                        Margin = new Thickness(padding),
                        Padding = new Thickness(padding),
                        VerticalAlignment = VerticalAlignment.Top
                    };

                    rootElement = control;
                }

                menuFlyout = new MenuFlyout();

                var menuFlyoutItem = new MenuFlyoutItem
                {
                    Text = "Item #1"
                };
                menuFlyoutItem.Click += delegate
                {
                    Log.Comment("MenuFlyoutItem.Click event.");
                    menuFlyoutItemClickEvent.Set();
                };

                menuFlyout.Items.Add(menuFlyoutItem);

                menuFlyout.Opened += delegate
                {
                    Log.Comment("MenuFlyout.Opened event.");
                    menuFlyoutOpen = true;
                    menuFlyoutOpenedEvent.Set();
                };

                menuFlyout.Closed += delegate
                {
                    Log.Comment("MenuFlyout.Closed event.");
                    menuFlyoutOpen = false;
                    menuFlyoutClosedEvent.Set();
                };

                control.ContextFlyout = menuFlyout;
                TestServices.WindowHelper.WindowContent = rootElement;
            });
            TestServices.WindowHelper.WaitForIdle();

            UIExecutor.Execute(() =>
            {
                Log.Comment($"Control actual size: {control.ActualWidth}, {control.ActualHeight}");
                gesturePosition.X = (control.ActualWidth / 2.0 + padding) / scale;
                gesturePosition.Y = (control.ActualHeight / 2.0 + padding) / scale;
            });

            if (withMouse)
            {
                Log.Comment("Right-clicking control...");
                TestServices.InputHelper.ClickMouseButton(MouseButton.Right, gesturePosition);
            }
            else
            {
                Log.Comment("Holding control...");
                TestServices.InputHelper.Hold(gesturePosition);
            }
            TestServices.WindowHelper.WaitForIdle();

            Verify.IsTrue(menuFlyoutOpenedEvent.WaitOne(TimeSpan.FromSeconds(5)), "Wait for menuFlyoutOpenedEvent");
            Log.Comment("MenuFlyout opened.");
            Verify.IsTrue(menuFlyoutOpen);

            Log.Comment("Moving mouse over MenuFlyoutItem...");
            TestServices.InputHelper.MoveMouse(new Point(
                    gesturePosition.X + contextMenuClickHorizontalOffset / scale + 1.0,
                    gesturePosition.Y + contextMenuClickVerticalOffset / scale + 1.0));
            TestServices.WindowHelper.WaitForIdle();

            Log.Comment("Left-clicking MenuFlyoutItem...");
            TestServices.InputHelper.LeftMouseClick(new Point(
                    gesturePosition.X + contextMenuClickHorizontalOffset / scale,
                    gesturePosition.Y + contextMenuClickVerticalOffset / scale));
            TestServices.WindowHelper.WaitForIdle();

            Verify.IsTrue(menuFlyoutItemClickEvent.WaitOne(TimeSpan.FromSeconds(5)), "Wait for menuFlyoutItemClickEvent");
            Verify.IsTrue(menuFlyoutClosedEvent.WaitOne(TimeSpan.FromSeconds(5)), "Wait for menuFlyoutClosedEvent");
            Log.Comment("MenuFlyoutItem clicked and MenuFlyout closed.");
            Verify.IsFalse(menuFlyoutOpen);
        }

        #region Helpers

        private void RunListViewTest(bool canDrag, bool canReorder)
        {
            using (TestServices.InputHelper.SuppressGestureStateReset())
            {
                Grid root = null;

                ListView list = null;
                Flyout listFlyout = null;
                bool listFlyoutOpened = false;
                bool listFlyoutClosed = false;
                ListViewItem item1 = null;
                MenuFlyout itemFlyout = null;
                bool itemFlyoutOpened = false;
                bool itemFlyoutClosed = false;
                ListViewItem item2 = null;

                UIExecutor.Execute(() =>
                {
                    root = SetupTestListView(canDrag, canReorder);

                    list = (ListView)root.FindName("list");
                    listFlyout = (Flyout)root.FindName("listFlyout");
                    item1 = (ListViewItem)root.FindName("item1");
                    itemFlyout = (MenuFlyout)root.FindName("itemFlyout");
                    item2 = (ListViewItem)root.FindName("item2");

                    TestServices.WindowHelper.WindowContent = root;
                });
                TestServices.WindowHelper.WaitForIdle();

                UIExecutor.Execute(() =>
                {
                    listFlyout.Opened += (s, e) =>
                    {
                        Verify.AreEqual(item2, listFlyout.Target, "List flyout Target was not Item2!");
                        listFlyoutOpened = true;
                    };

                    listFlyout.Closed += (s, e) =>
                    {
                        listFlyoutClosed = true;
                    };

                    itemFlyout.Opened += (s, e) =>
                    {
                        Verify.AreEqual(item1, itemFlyout.Target, "Item flyout Target was not Item1!");
                        itemFlyoutOpened = true;
                    };

                    itemFlyout.Closed += (s, e) =>
                    {
                        itemFlyoutClosed = true;
                    };
                });
                TestServices.WindowHelper.WaitForIdle();

                // Scenario 1: Item with ContextFlyout displays its own flyout
                if (canDrag)
                {
                    TestServices.InputHelper.PressHoldAndPanFromCenter(item1, 100, 100, DRAG_VELOCITY_FACTOR, HOLD_DURATION);
                }
                else
                {
                    TestServices.InputHelper.PressHoldAndPanFromCenter(item1, 0, 100, DRAG_VELOCITY_FACTOR, HOLD_DURATION);
                }
                TestServices.WindowHelper.WaitForIdle();
                Verify.IsTrue(itemFlyoutOpened, "Item flyout did not open!");
                Verify.IsTrue(itemFlyoutClosed, "Item flyout did not close!");

                // Scenario 2: Item without ContextFlyout displays the parent LV's flyout
                if (canDrag)
                {
                    TestServices.InputHelper.PressHoldAndPanFromCenter(item2, 100, 100, DRAG_VELOCITY_FACTOR, HOLD_DURATION);
                }
                else
                {
                    TestServices.InputHelper.PressHoldAndPanFromCenter(item2, 0, 100, DRAG_VELOCITY_FACTOR, HOLD_DURATION);
                }
                TestServices.WindowHelper.WaitForIdle();
                Verify.IsTrue(listFlyoutOpened, "List flyout did not open!");
                Verify.IsTrue(listFlyoutClosed, "List flyout did not close!");

                // Scenario 3: Dragging into the flyout layer while press-hold-drag also closes flyout
                itemFlyoutOpened = false;
                itemFlyoutClosed = false;
                TestServices.InputHelper.PressHoldAndPanFromCenter(item1, 100, -100, DRAG_VELOCITY_FACTOR, HOLD_DURATION);
                TestServices.WindowHelper.WaitForIdle();
                Verify.IsTrue(itemFlyoutOpened, "Item flyout did not open!");
                Verify.IsTrue(itemFlyoutClosed, "Item flyout did not close!");

                // Scenario 4: Press-hold-drag by holding long enough for holding visual, but not enough for ContextMenu will not open flyout
                itemFlyoutOpened = false;
                itemFlyoutClosed = false;
                TestServices.InputHelper.PressHoldAndPanFromCenter(item1, 0, 100, 0.5, SHORT_HOLD_DURATION); // Drag velocity is faster (0.5) in order to beat the context menu timer clock
                TestServices.WindowHelper.WaitForIdle();
                Verify.IsFalse(itemFlyoutOpened, "Item flyout opened anyway!");
                Verify.IsFalse(itemFlyoutClosed, "Item flyout closed anyway!");

                // Scenario 5: Press-hold and lifting up finger by holding long enough for holding visual, but not enough for ContextMenu will not open flyout
                itemFlyoutOpened = false;
                itemFlyoutClosed = false;
                TestServices.InputHelper.Hold(item1, SHORT_HOLD_DURATION);
                TestServices.WindowHelper.WaitForIdle();
                Verify.IsFalse(itemFlyoutOpened, "Item flyout opened anyway!");
                Verify.IsFalse(itemFlyoutClosed, "Item flyout closed anyway!");
            }
        }

        private void RunBasicParentChildTest(bool childHasFlyout, bool parentHasFlyout, bool childCanDrag, bool parentCanDrag)
        {
            using (TestCleanupWrapper testCleanup = new TestCleanupWrapper())
            using (TestServices.InputHelper.SuppressGestureStateReset())
            {
                DateTime start = DateTime.Now;
                DateTime end = DateTime.Now;

                Grid root = null;

                Border parent = null;
                Flyout parentFlyout = null;
                bool parentFlyoutOpen = false;

                Rectangle childUIE = null;
                MenuFlyout childUIEFlyout = null;
                bool childUIEFlyoutOpen = false;

                ToggleSwitch childControl = null;
                FrameworkElement switchKnob = null;
                MenuFlyout childControlFlyout = null;
                bool childControlFlyoutOpen = false;

                AutoResetEvent parentFlyoutOpenedEvent = new AutoResetEvent(false);
                AutoResetEvent childUIEFlyoutOpenedEvent = new AutoResetEvent(false);
                AutoResetEvent childControlFlyoutOpenedEvent = new AutoResetEvent(false);

                UIExecutor.Execute(() =>
                {
                    root = SetupXamlForBasicParentChildTest(childHasFlyout, parentHasFlyout, childCanDrag, parentCanDrag);

                    parent = (Border)root.FindName("border");
                    if (parentHasFlyout)
                    {
                        parentFlyout = (Flyout)root.FindName("borderFlyout");
                    }

                    childUIE = (Rectangle)root.FindName("rectangle");
                    childControl = (ToggleSwitch)root.FindName("switch");
                    if (childHasFlyout)
                    {
                        childUIEFlyout = (MenuFlyout)root.FindName("rectangleFlyout");
                        childControlFlyout = (MenuFlyout)root.FindName("switchFlyout");
                    }

                    TestServices.WindowHelper.WindowContent = root;
                });
                TestServices.WindowHelper.WaitForIdle();

                UIExecutor.Execute(() =>
                {
                    switchKnob = VisualTreeUtils.FindNameInSubtree(childControl, "SwitchKnob");
                    Verify.IsNotNull(switchKnob);

                    Log.Comment("Setting up flyout handlers for verification.");

                    if (parentHasFlyout)
                    {
                        parentFlyout.Opened += (s, e) =>
                        {
                            Log.Comment("Flyout.Opened event raised for parentFlyout.");
                            end = DateTime.Now;
                            parentFlyoutOpen = true;
                            parentFlyoutOpenedEvent.Set();
                        };
                        parentFlyout.Closed += (s, e) =>
                        {
                            Log.Comment("Flyout.Closed event raised for parentFlyout.");
                            parentFlyoutOpen = false;
                        };
                    }

                    if (childHasFlyout)
                    {
                        childUIEFlyout.Opened += (s, e) =>
                        {
                            Log.Comment("MenuFlyout.Opened event raised for childUIEFlyout.");
                            end = DateTime.Now;
                            childUIEFlyoutOpen = true;
                            childUIEFlyoutOpenedEvent.Set();
                        };
                        childUIEFlyout.Closed += (s, e) =>
                        {
                            Log.Comment("MenuFlyout.Closed event raised for childUIEFlyout.");
                            childUIEFlyoutOpen = false;
                        };

                        childControlFlyout.Opened += (s, e) =>
                        {
                            Log.Comment("MenuFlyout.Opened event raised for childControlFlyout.");
                            end = DateTime.Now;
                            childControlFlyoutOpen = true;
                            childControlFlyoutOpenedEvent.Set();
                        };
                        childControlFlyout.Closed += (s, e) =>
                        {
                            Log.Comment("MenuFlyout.Closed event raised for childControlFlyout.");
                            childControlFlyoutOpen = false;
                        };
                    }

                    Log.Comment("Handlers have been set up for flyout verification, now listening for flyout Opened/Closed.");
                });
                TestServices.WindowHelper.WaitForIdle();

                VerifyInitialState(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);

                Log.Comment("Scenario 1a: Mouse right-click on parent");
                parentFlyoutOpenedEvent.Reset();
                childUIEFlyoutOpenedEvent.Reset();
                childControlFlyoutOpenedEvent.Reset();
                TestServices.InputHelper.ClickMouseButton(MouseButton.Right, parent);
                TestServices.WindowHelper.WaitForIdle();

                if (parentHasFlyout)
                {
                    Verify.IsTrue(parentFlyoutOpenedEvent.WaitOne(TimeSpan.FromSeconds(5)), "Wait for parentFlyoutOpenedEvent");
                    VerifyParentFlyoutOpen(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);

                    HideFlyout(parentFlyout);
                    TestServices.WindowHelper.WaitForIdle();
                    VerifyInitialState(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);
                }
                else
                {
                    // No flyout
                    VerifyInitialState(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);
                }

                Log.Comment("Scenario 1b: Mouse right-click on child UIE");
                parentFlyoutOpenedEvent.Reset();
                childUIEFlyoutOpenedEvent.Reset();
                childControlFlyoutOpenedEvent.Reset();
                TestServices.InputHelper.ClickMouseButton(MouseButton.Right, childUIE);
                TestServices.WindowHelper.WaitForIdle();

                if (childHasFlyout)
                {
                    Verify.IsTrue(childUIEFlyoutOpenedEvent.WaitOne(TimeSpan.FromSeconds(5)), "Wait for childUIEFlyoutOpenedEvent");
                    VerifyChildUIEFlyoutOpen(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);

                    HideFlyout(childUIEFlyout);
                    TestServices.WindowHelper.WaitForIdle();
                    VerifyInitialState(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);
                }
                else if (parentHasFlyout)
                {
                    Verify.IsTrue(parentFlyoutOpenedEvent.WaitOne(TimeSpan.FromSeconds(5)), "Wait for parentFlyoutOpenedEvent");
                    VerifyParentFlyoutOpen(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);

                    HideFlyout(parentFlyout);
                    TestServices.WindowHelper.WaitForIdle();
                    VerifyInitialState(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);
                }
                else
                {
                    // No flyout
                    VerifyInitialState(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);
                }

                Log.Comment("Scenario 1c: Mouse right-click on child Control");
                // Right-clicking the center of the SwitchKnob element instead of the center of the ToggleSwitch
                // because it is not hit-test-visible and it would open the parent flyout.
                parentFlyoutOpenedEvent.Reset();
                childUIEFlyoutOpenedEvent.Reset();
                childControlFlyoutOpenedEvent.Reset();
                TestServices.InputHelper.ClickMouseButton(MouseButton.Right, switchKnob);
                TestServices.WindowHelper.WaitForIdle();

                if (childHasFlyout)
                {
                    Verify.IsTrue(childControlFlyoutOpenedEvent.WaitOne(TimeSpan.FromSeconds(5)), "Wait for childControlFlyoutOpenedEvent");
                    VerifyChildControlFlyoutOpen(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);

                    HideFlyout(childControlFlyout);
                    TestServices.WindowHelper.WaitForIdle();
                    VerifyInitialState(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);
                }
                else if (parentHasFlyout)
                {
                    Verify.IsTrue(parentFlyoutOpenedEvent.WaitOne(TimeSpan.FromSeconds(5)), "Wait for parentFlyoutOpenedEvent");
                    VerifyParentFlyoutOpen(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);

                    HideFlyout(parentFlyout);
                    TestServices.WindowHelper.WaitForIdle();
                    VerifyInitialState(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);
                }
                else
                {
                    // No flyout
                    VerifyInitialState(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);
                }

                Log.Comment("Scenario 2: Set keyboard focus on child Control and hit Shift-F10");
                parentFlyoutOpenedEvent.Reset();
                childUIEFlyoutOpenedEvent.Reset();
                childControlFlyoutOpenedEvent.Reset();
                UIExecutor.Execute(() =>
                {
                    childControl.Focus(FocusState.Programmatic);
                });
                TestServices.WindowHelper.WaitForIdle();
                TestServices.KeyboardHelper.PressKeySequence("$d$_shift#$d$_f10#$u$_f10#$u$_shift");
                TestServices.WindowHelper.WaitForIdle();
                if (childHasFlyout)
                {
                    Verify.IsTrue(childControlFlyoutOpenedEvent.WaitOne(TimeSpan.FromSeconds(5)), "Wait for childControlFlyoutOpenedEvent");
                    VerifyChildControlFlyoutOpen(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);

                    HideFlyout(childControlFlyout);
                    TestServices.WindowHelper.WaitForIdle();
                    VerifyInitialState(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);
                }
                else if (parentHasFlyout)
                {
                    Verify.IsTrue(parentFlyoutOpenedEvent.WaitOne(TimeSpan.FromSeconds(5)), "Wait for parentFlyoutOpenedEvent");
                    VerifyParentFlyoutOpen(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);

                    HideFlyout(parentFlyout);
                    TestServices.WindowHelper.WaitForIdle();
                    VerifyInitialState(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);
                }
                else
                {
                    // No flyout
                    VerifyInitialState(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);
                }

                Log.Comment("Scenario 3: Keyboard Menu key on parent, child UIE, and child Control");
                parentFlyoutOpenedEvent.Reset();
                childUIEFlyoutOpenedEvent.Reset();
                childControlFlyoutOpenedEvent.Reset();
                UIExecutor.Execute(() =>
                {
                    childControl.Focus(FocusState.Programmatic);
                });
                TestServices.WindowHelper.WaitForIdle();
                TestServices.KeyboardHelper.PressKeySequence("$d$_apps#$u$_apps");
                TestServices.WindowHelper.WaitForIdle();
                if (childHasFlyout)
                {
                    Verify.IsTrue(childControlFlyoutOpenedEvent.WaitOne(TimeSpan.FromSeconds(5)), "Wait for childControlFlyoutOpenedEvent");
                    VerifyChildControlFlyoutOpen(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);

                    HideFlyout(childControlFlyout);
                    TestServices.WindowHelper.WaitForIdle();
                    VerifyInitialState(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);
                }
                else if (parentHasFlyout)
                {
                    Verify.IsTrue(parentFlyoutOpenedEvent.WaitOne(TimeSpan.FromSeconds(5)), "Wait for parentFlyoutOpenedEvent");
                    VerifyParentFlyoutOpen(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);

                    HideFlyout(parentFlyout);
                    TestServices.WindowHelper.WaitForIdle();
                    VerifyInitialState(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);
                }
                else
                {
                    // No flyout
                    VerifyInitialState(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);
                }

                Log.Comment("Scenario 4: XBOX Gamepad Menu key on child Control");
                parentFlyoutOpenedEvent.Reset();
                childUIEFlyoutOpenedEvent.Reset();
                childControlFlyoutOpenedEvent.Reset();
                UIExecutor.Execute(() =>
                {
                    childControl.Focus(FocusState.Programmatic);
                });
                TestServices.WindowHelper.WaitForIdle();
                TestServices.KeyboardHelper.GamePadMenu();
                TestServices.WindowHelper.WaitForIdle();
                if (childHasFlyout)
                {
                    Verify.IsTrue(childControlFlyoutOpenedEvent.WaitOne(TimeSpan.FromSeconds(5)), "Wait for childControlFlyoutOpenedEvent");
                    VerifyChildControlFlyoutOpen(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);

                    HideFlyout(childControlFlyout);
                    TestServices.WindowHelper.WaitForIdle();
                    VerifyInitialState(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);
                }
                else if (parentHasFlyout)
                {
                    Verify.IsTrue(parentFlyoutOpenedEvent.WaitOne(TimeSpan.FromSeconds(5)), "Wait for parentFlyoutOpenedEvent");
                    VerifyParentFlyoutOpen(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);

                    HideFlyout(parentFlyout);
                    TestServices.WindowHelper.WaitForIdle();
                    VerifyInitialState(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);
                }
                else
                {
                    // No flyout
                    VerifyInitialState(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);
                }

                Log.Comment("Scenario 5: Touch Press & Hold on parent, and child");
                parentFlyoutOpenedEvent.Reset();
                childUIEFlyoutOpenedEvent.Reset();
                childControlFlyoutOpenedEvent.Reset();
                start = DateTime.Now;
                TestServices.InputHelper.Hold(parent, HOLD_DURATION);
                TestServices.WindowHelper.WaitForIdle();

                if (parentHasFlyout)
                {
                    var elapsed = end - start;
                    double tolerance = 100.0;
                    if (parentCanDrag)
                    {
                        Verify.IsGreaterThanOrEqual(elapsed.TotalMilliseconds, 1000.0 - tolerance, "Draggable item took less than 1000ms!");
                    }
                    else
                    {
                        Verify.IsGreaterThanOrEqual(elapsed.TotalMilliseconds, 500.0 - tolerance, "Non-Draggable item took less than 500ms!");
                    }

                    Verify.IsTrue(parentFlyoutOpenedEvent.WaitOne(TimeSpan.FromSeconds(5)), "Wait for parentFlyoutOpenedEvent");
                    VerifyParentFlyoutOpen(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);

                    HideFlyout(parentFlyout);
                    TestServices.WindowHelper.WaitForIdle();
                    VerifyInitialState(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);
                }
                else
                {
                    // No flyout
                    VerifyInitialState(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);
                }

                start = DateTime.Now;
                TestServices.InputHelper.Hold(childUIE, HOLD_DURATION);
                TestServices.WindowHelper.WaitForIdle();

                if (childHasFlyout)
                {
                    var elapsed = end - start;
                    if (childCanDrag || parentCanDrag)
                    {
                        Verify.IsGreaterThanOrEqual(elapsed.TotalMilliseconds, 1000.0, "Draggable item took less than 1000ms!");
                    }
                    else
                    {
                        Verify.IsGreaterThanOrEqual(elapsed.TotalMilliseconds, 500.0, "Non-Draggable item took less than 500ms!");
                    }

                    Verify.IsTrue(childUIEFlyoutOpenedEvent.WaitOne(TimeSpan.FromSeconds(5)), "Wait for childUIEFlyoutOpenedEvent");
                    VerifyChildUIEFlyoutOpen(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);

                    HideFlyout(childUIEFlyout);
                    TestServices.WindowHelper.WaitForIdle();
                    VerifyInitialState(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);
                }
                else if (parentHasFlyout)
                {
                    var elapsed = end - start;
                    if (childCanDrag || parentCanDrag)
                    {
                        Verify.IsGreaterThanOrEqual(elapsed.TotalMilliseconds, 1000.0, "Draggable item took less than 1000ms!");
                    }
                    else
                    {
                        Verify.IsGreaterThanOrEqual(elapsed.TotalMilliseconds, 500.0, "Non-Draggable item took less than 500ms!");
                    }

                    Verify.IsTrue(parentFlyoutOpenedEvent.WaitOne(TimeSpan.FromSeconds(5)), "Wait for parentFlyoutOpenedEvent");
                    VerifyParentFlyoutOpen(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);

                    HideFlyout(parentFlyout);
                    TestServices.WindowHelper.WaitForIdle();
                    VerifyInitialState(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);
                }
                else
                {
                    // No flyout
                    VerifyInitialState(parentFlyoutOpen, childUIEFlyoutOpen, childControlFlyoutOpen);
                }
            }
        }

        private Grid SetupXamlForBasicParentChildTest(bool childHasFlyout, bool parentHasFlyout, bool childCanDrag, bool parentCanDrag)
        {
            string xamlFormat = @"
                <Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' x:Name='root'>
                    <Border x:Name='border' Width='400' Height='400' HorizontalAlignment='Center' VerticalAlignment='Center' BorderThickness='2' Background='YellowGreen' {3}>
                        <StackPanel Orientation='Horizontal'>
                            <Rectangle x:Name='rectangle' Width='50' Height='50' Fill='Red' Margin='10' {4}>
                                {1}
                            </Rectangle>

                            <ToggleSwitch x:Name='switch' {4}>
                                {2}
                            </ToggleSwitch>
                        </StackPanel>
                        {0}
                    </Border>
                </Grid>
                ";

            string parentFlyoutXaml0 = @"
                <Border.ContextFlyout>
                    <Flyout x:Name='borderFlyout'>
                        <StackPanel>
                            <TextBlock FontSize='15' Text='foo'/>
                            <TextBlock FontSize='15' Text='bar'/>
                        </StackPanel>
                    </Flyout>
                </Border.ContextFlyout>
                ";

            string childUIEFlyoutXaml1 = @"
                <Rectangle.ContextFlyout>
                    <MenuFlyout x:Name='rectangleFlyout'>
                        <MenuFlyoutItem>FOO</MenuFlyoutItem>
                        <MenuFlyoutItem>BAR</MenuFlyoutItem>
                    </MenuFlyout>
                </Rectangle.ContextFlyout>
                ";

            string childControlFlyoutXaml2 = @"
                <ToggleSwitch.ContextFlyout>
                    <MenuFlyout x:Name='switchFlyout'>
                        <MenuFlyoutItem>123</MenuFlyoutItem>
                        <MenuFlyoutItem>789</MenuFlyoutItem>
                    </MenuFlyout>
                </ToggleSwitch.ContextFlyout>
                ";

            string canDragXaml = "CanDrag='true'";

            string xaml = string.Format(
                xamlFormat,
                parentHasFlyout ? parentFlyoutXaml0 : string.Empty,
                childHasFlyout ? childUIEFlyoutXaml1 : string.Empty,
                childHasFlyout ? childControlFlyoutXaml2 : string.Empty,
                parentCanDrag ? canDragXaml : string.Empty,
                childCanDrag ? canDragXaml : string.Empty);

            Log.Comment("Test XAML:");
            Log.Comment(xaml);

            return (Grid)XamlReader.Load(xaml);
        }

        private void VerifyInitialState(bool parentFlyoutOpen, bool childUIEFlyoutOpen, bool childControlFlyoutOpen)
        {
            Verify.IsFalse(parentFlyoutOpen, "Parent flyout is not in closed state!");
            Verify.IsFalse(childUIEFlyoutOpen, "Child UIElement flyout is not in closed state!");
            Verify.IsFalse(childControlFlyoutOpen, "Child control flyout is not in closed state!");
        }

        private void VerifyParentFlyoutOpen(bool parentFlyoutOpen, bool childUIEFlyoutOpen, bool childControlFlyoutOpen)
        {
            Verify.IsTrue(parentFlyoutOpen, "Parent flyout is not opened!");
            Verify.IsFalse(childUIEFlyoutOpen, "Child UIElement flyout is not in closed state!");
            Verify.IsFalse(childControlFlyoutOpen, "Child control flyout is not in closed state!");
        }

        private void VerifyChildUIEFlyoutOpen(bool parentFlyoutOpen, bool childUIEFlyoutOpen, bool childControlFlyoutOpen)
        {
            Verify.IsFalse(parentFlyoutOpen, "Parent flyout is not in closed state!");
            Verify.IsTrue(childUIEFlyoutOpen, "Child UIElement flyout is not opened!");
            Verify.IsFalse(childControlFlyoutOpen, "Child control flyout is not in closed state!");
        }

        private void VerifyChildControlFlyoutOpen(bool parentFlyoutOpen, bool childUIEFlyoutOpen, bool childControlFlyoutOpen)
        {
            Verify.IsFalse(parentFlyoutOpen, "Parent flyout is not in closed state!");
            Verify.IsFalse(childUIEFlyoutOpen, "Child UIElement flyout is not in closed state!");
            Verify.IsTrue(childControlFlyoutOpen, "Child control flyout is not opened!");
        }

        private Grid SetupDraggingAndPanningTestXaml()
        {
            string xamlFormat = @"
                <Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' x:Name='root'>
                    <ScrollViewer>
                        <StackPanel>
                            <Border x:Name='dragParent' Width='200' Height='200' BorderThickness='2' Background='YellowGreen' CanDrag='true'>
                                <StackPanel Orientation='Horizontal'>
                                    <Rectangle x:Name='dragChild' Width='50' Height='50' Fill='Red' Margin='10'>
                                        <Rectangle.ContextFlyout>
                                            <MenuFlyout x:Name='dragChildFlyout'>
                                                <MenuFlyoutItem>FOO</MenuFlyoutItem>
                                                <MenuFlyoutItem>BAR</MenuFlyoutItem>
                                            </MenuFlyout>
                                        </Rectangle.ContextFlyout>
                                    </Rectangle>
                                    <Rectangle Width='50' Height='10' Fill='Yellow'/>
                                </StackPanel>

                                <Border.ContextFlyout>
                                    <Flyout x:Name='dragParentFlyout'>
                                        <StackPanel>
                                            <TextBlock Text='foo'/>
                                            <TextBlock Text='bar'/>
                                        </StackPanel>
                                    </Flyout>
                                </Border.ContextFlyout>
                            </Border>

                            <Border x:Name='panParent' Width='200' Height='200' BorderThickness='2' Background='YellowGreen'>
                                <StackPanel Orientation='Horizontal'>
                                    <Rectangle x:Name='panChild' Width='50' Height='50' Fill='Red' Margin='10'>
                                        <Rectangle.ContextFlyout>
                                            <MenuFlyout x:Name='panChildFlyout'>
                                                <MenuFlyoutItem>FOO</MenuFlyoutItem>
                                                <MenuFlyoutItem>BAR</MenuFlyoutItem>
                                            </MenuFlyout>
                                        </Rectangle.ContextFlyout>
                                    </Rectangle>
                                    <Rectangle Width='50' Height='10' Fill='Yellow'/>
                                </StackPanel>

                                <Border.ContextFlyout>
                                    <Flyout x:Name='panParentFlyout'>
                                        <StackPanel>
                                            <TextBlock Text='foo'/>
                                            <TextBlock Text='bar'/>
                                        </StackPanel>
                                    </Flyout>
                                </Border.ContextFlyout>
                            </Border>

                            {0}
                            {1}
                            {2}
                            {3}
                            {4}
                            {5}
                            {6}
                            {7}
                            {8}
                            {9}
                        </StackPanel>
                    </ScrollViewer>
                </Grid>
                ";

            string repeatedElementsXaml = @"
                <Border Width='200' Height='200' BorderThickness='2' Background='YellowGreen'>
                    <StackPanel Orientation='Horizontal'>
                        <Rectangle Width='50' Height='50' Fill='Red' Margin='10'/>
                        <Rectangle Width='50' Height='10' Fill='Yellow'/>
                    </StackPanel>
                </Border>
                ";

            string xaml = string.Format(
                xamlFormat,
                repeatedElementsXaml,
                repeatedElementsXaml,
                repeatedElementsXaml,
                repeatedElementsXaml,
                repeatedElementsXaml,
                repeatedElementsXaml,
                repeatedElementsXaml,
                repeatedElementsXaml,
                repeatedElementsXaml,
                repeatedElementsXaml);

            Log.Comment("Test XAML:");
            Log.Comment(xaml);

            return (Grid)XamlReader.Load(xaml);
        }

        private Grid SetupTestListView(bool canDrag, bool canReorder)
        {
            string xamlFormat = @"
                <Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' x:Name='root'>
                    <ListView x:Name='list' Width='200' HorizontalAlignment='Center' VerticalAlignment='Center' ItemContainerStyle='{{ThemeResource ListViewItemExpanded}}' {0} {1}>
                        <ListViewItem x:Name='item1' Background='Gray' Content='Item1'>
                            <ListViewItem.ContextFlyout>
                                <MenuFlyout x:Name='itemFlyout'>
                                    <MenuFlyoutItem>FOO</MenuFlyoutItem>
                                    <MenuFlyoutItem>BAR</MenuFlyoutItem>
                                </MenuFlyout>
                            </ListViewItem.ContextFlyout>
                        </ListViewItem>
                        <ListViewItem x:Name='item2' Background='Aqua'>Item2</ListViewItem>

                        <ListView.ContextFlyout>
                            <Flyout x:Name='listFlyout'>
                                <StackPanel>
                                    <TextBlock Text='foo'/>
                                    <TextBlock Text='bar'/>
                                </StackPanel>
                            </Flyout>
                        </ListView.ContextFlyout>
                    </ListView>
                </Grid>
                ";
            string xaml = string.Format(
                xamlFormat,
                canDrag ? "CanDragItems='true'" : string.Empty,
                canReorder ? "CanReorderItems='true'" : string.Empty);

            Log.Comment("Test ListView XAML:");
            Log.Comment(xaml);

            return (Grid)XamlReader.Load(xaml);
        }

        private Grid SetupTestListViewWithItemContainerStyle()
        {
            string xaml = @"
                <Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' x:Name='root'>
                    <ListView x:Name='list' Width='200' HorizontalAlignment='Center' VerticalAlignment='Center' CanReorderItems='true'>
                        <ListViewItem x:Name='item1' Background='Gray'>Item1</ListViewItem>
                        <ListViewItem x:Name='item2' Background='Aqua'>Item2</ListViewItem>

                        <ListView.ItemContainerStyle>
                            <Style TargetType='ListViewItem'>
                                <Setter Property='ContextFlyout'>
                                    <Setter.Value>
                                        <MenuFlyout>
                                            <MenuFlyoutItem>FOO</MenuFlyoutItem>
                                            <MenuFlyoutItem>BAR</MenuFlyoutItem>
                                        </MenuFlyout>
                                    </Setter.Value>
                                </Setter>
                            </Style>
                        </ListView.ItemContainerStyle>
                    </ListView>
                </Grid>
                ";

            Log.Comment("Test ListView XAML:");
            Log.Comment(xaml);

            return (Grid)XamlReader.Load(xaml);
        }

        private void HideFlyout(FlyoutBase flyout)
        {
            Log.Comment("Closing flyout");
            AutoResetEvent flyoutClosedEvent = new AutoResetEvent(false);
            EventHandler<object> flyoutClosedHandler = (s, e) =>
            {
                Log.Comment("Flyout Closed event fired");
                flyoutClosedEvent.Set();
            };
            UIExecutor.Execute(() =>
            {
                flyout.Closed += flyoutClosedHandler;
                flyout.Hide();
            });
            Verify.IsTrue(flyoutClosedEvent.WaitOne(TimeSpan.FromSeconds(5)), "Wait for Flyout.Closed event");
            UIExecutor.Execute(() =>
            {
                flyout.Closed -= flyoutClosedHandler;
            });
        }

        #endregion
    }
}
