// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using Windows.Foundation;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Data;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // PipsPager behaviors that need no real input: MaxVisiblePips and pip style changes after the template is applied,
    // selection clamping, re-templated pagers (no repeater / no usable pip template / always-enabled navigation
    // buttons), replacing the repeater layout and the automation peer's name and selection.
    [TestClass]
    public partial class PipsPagerCoverageTests : ApiTestBase
    {
        private const string XamlNamespaces =
            "xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' " +
            "xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' " +
            "xmlns:controls='using:Microsoft.UI.Xaml.Controls'";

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
        [TestProperty("Description", "Changing MaxVisiblePips after the template is applied resizes the pips viewport (capped by NumberOfPages, zero for 0 or negative values), disables the navigation buttons when no pip can be shown, and grows/clears the pip list in infinite mode.")]
        public void VerifyMaxVisiblePipsChangeUpdatesSizeAndButtons()
        {
            PipsPager pager = null;
            PipsPager infinitePager = null;

            RunOnUI(() =>
            {
                pager = new PipsPager
                {
                    NumberOfPages = 10,
                    SelectedPageIndex = 3,
                    PreviousButtonVisibility = PipsPagerButtonVisibility.Visible,
                    NextButtonVisibility = PipsPagerButtonVisibility.Visible,
                };
                infinitePager = new PipsPager();
                var panel = new StackPanel();
                panel.Children.Add(pager);
                panel.Children.Add(infinitePager);
                Content = panel;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                var scrollViewer = GetPart<ScrollViewer>(pager, "PipsPagerScrollViewer");
                var previousButton = GetPart<Button>(pager, "PreviousPageButton");
                var nextButton = GetPart<Button>(pager, "NextPageButton");
                if (scrollViewer == null || previousButton == null || nextButton == null)
                {
                    Verify.Fail("The PipsPager template parts were not found.");
                    return;
                }

                double widthFor5 = scrollViewer.MaxWidth;
                double height = scrollViewer.MaxHeight;
                Verify.IsGreaterThan(widthFor5, 0.0, "Precondition: five visible pips need some width.");
                Verify.IsGreaterThan(height, 0.0, "Precondition: the pips need some height.");
                Verify.IsTrue(previousButton.IsEnabled && nextButton.IsEnabled, "Precondition: both navigation buttons are enabled on page 4 of 10.");

                pager.MaxVisiblePips = 1;
                double selectedWidth = scrollViewer.MaxWidth;
                Verify.IsTrue(selectedWidth > 0 && selectedWidth < widthFor5, "One visible pip should only need the selected pip's width (" + Format(selectedWidth) + ").");
                double normalWidth = (widthFor5 - selectedWidth) / 4;
                Verify.IsGreaterThan(normalWidth, 0.0, "Every additional pip adds a normal pip's width.");
                Verify.IsTrue(previousButton.IsEnabled && nextButton.IsEnabled, "One visible pip still allows navigation.");

                pager.MaxVisiblePips = 3;
                VerifyAreClose(selectedWidth + 2 * normalWidth, scrollViewer.MaxWidth, "Three visible pips");

                pager.MaxVisiblePips = 10;
                VerifyAreClose(selectedWidth + 9 * normalWidth, scrollViewer.MaxWidth, "MaxVisiblePips equal to NumberOfPages");

                pager.MaxVisiblePips = 20;
                VerifyAreClose(selectedWidth + 9 * normalWidth, scrollViewer.MaxWidth, "MaxVisiblePips above NumberOfPages is capped at NumberOfPages");
                VerifyAreClose(height, scrollViewer.MaxHeight, "The viewport height does not depend on MaxVisiblePips");

                pager.MaxVisiblePips = 0;
                Verify.AreEqual(0.0, scrollViewer.MaxWidth, "No visible pips need no width.");
                Verify.IsFalse(previousButton.IsEnabled, "Without visible pips the previous button should be disabled.");
                Verify.IsFalse(nextButton.IsEnabled, "Without visible pips the next button should be disabled.");
                Verify.AreEqual("1,2,3,4,5,6,7,8,9,10", Join(pager.TemplateSettings.PipsPagerItems), "A finite pager keeps one pip per page.");
                Verify.AreEqual(3, pager.SelectedPageIndex, "The selection does not change.");

                pager.MaxVisiblePips = -2;
                Verify.AreEqual(0.0, scrollViewer.MaxWidth, "A negative MaxVisiblePips is treated as zero.");
                Verify.IsFalse(previousButton.IsEnabled || nextButton.IsEnabled, "A negative MaxVisiblePips disables navigation.");

                pager.MaxVisiblePips = 5;
                VerifyAreClose(widthFor5, scrollViewer.MaxWidth, "Restoring MaxVisiblePips restores the width");
                Verify.IsTrue(previousButton.IsEnabled && nextButton.IsEnabled, "Restoring MaxVisiblePips enables navigation again.");

                Log.Comment("Infinite NumberOfPages: the pip list follows MaxVisiblePips and the selection.");
                var infiniteScrollViewer = GetPart<ScrollViewer>(infinitePager, "PipsPagerScrollViewer");
                var items = infinitePager.TemplateSettings.PipsPagerItems;
                Verify.AreEqual("1,2,3,4,5", Join(items), "Initial infinite pip list");

                infinitePager.MaxVisiblePips = 8;
                Verify.AreEqual("1,2,3,4,5,6,7,8", Join(items), "Growing MaxVisiblePips appends pips.");

                infinitePager.MaxVisiblePips = 3;
                Verify.AreEqual("1,2,3,4,5,6,7,8", Join(items), "Shrinking MaxVisiblePips keeps the existing pips.");

                infinitePager.MaxVisiblePips = 0;
                Verify.AreEqual(string.Empty, Join(items), "MaxVisiblePips 0 clears the pips.");
                Verify.AreEqual(0.0, infiniteScrollViewer.MaxWidth, "No visible pips need no width in infinite mode either.");

                infinitePager.MaxVisiblePips = 5;
                Verify.AreEqual("1,2,3,4,5", Join(items), "MaxVisiblePips 5 recreates five pips.");

                infinitePager.SelectedPageIndex = 6;
                Verify.AreEqual("1,2,3,4,5,6,7", Join(items), "Selecting page 7 creates pips up to it.");

                infinitePager.MaxVisiblePips = 2;
                Verify.AreEqual("1,2,3,4,5,6,7,8", Join(items), "With the last pip selected, one more pip is offered after it.");
                Verify.AreEqual(6, infinitePager.SelectedPageIndex, "The selection does not change.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "SelectedPageIndex above the last page or below zero and NumberOfPages shrinking below the selection are clamped into the page range (including a single-page pager, whose only valid selection is page 0); SelectedIndexChanged handlers never see an out-of-range selection; NumberOfPages 0 clears the pips.")]
        public void VerifySelectionClampedToPageRange()
        {
            PipsPager pager = null;
            var observed = new List<int>();
            TypedEventHandler<PipsPager, PipsPagerSelectedIndexChangedEventArgs> handler = (sender, args) => observed.Add(sender.SelectedPageIndex);

            RunOnUI(() =>
            {
                pager = new PipsPager { NumberOfPages = 10 };
                pager.SelectedIndexChanged += handler;
                Content = pager;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            try
            {
                RunOnUI(() =>
                {
                    var scrollViewer = GetPart<ScrollViewer>(pager, "PipsPagerScrollViewer");
                    if (scrollViewer == null)
                    {
                        Verify.Fail("PipsPagerScrollViewer was not found.");
                        return;
                    }

                    ChangeAndVerify(pager, observed, () => pager.SelectedPageIndex = 15, 9, 0, 9, "SelectedPageIndex 15 of 10 pages");
                    ChangeAndVerify(pager, observed, () => pager.SelectedPageIndex = 5, 5, 0, 9, "SelectedPageIndex 5 of 10 pages");
                    Verify.AreEqual(1, observed.Count, "An in-range selection change raises SelectedIndexChanged once.");
                    ChangeAndVerify(pager, observed, () => pager.SelectedPageIndex = 10, 9, 0, 9, "SelectedPageIndex equal to NumberOfPages");
                    ChangeAndVerify(pager, observed, () => pager.SelectedPageIndex = 8, 8, 0, 9, "SelectedPageIndex 8");
                    ChangeAndVerify(pager, observed, () => pager.SelectedPageIndex = 9, 9, 0, 9, "SelectedPageIndex of the last page");
                    Verify.AreEqual(1, observed.Count, "Selecting the last page is not clamped and raises one event.");
                    ChangeAndVerify(pager, observed, () => pager.SelectedPageIndex = -3, 0, 0, 9, "Negative SelectedPageIndex");

                    ChangeAndVerify(pager, observed, () => pager.SelectedPageIndex = 7, 7, 0, 9, "SelectedPageIndex 7");
                    ChangeAndVerify(pager, observed, () => pager.NumberOfPages = 5, 4, 0, 4, "NumberOfPages 5 with page 8 selected");
                    Verify.AreEqual("1,2,3,4,5", Join(pager.TemplateSettings.PipsPagerItems), "Pips for five pages");

                    observed.Clear();
                    pager.NumberOfPages = 6;
                    Verify.AreEqual(4, pager.SelectedPageIndex, "Growing NumberOfPages keeps the selection.");
                    Verify.AreEqual(0, observed.Count, "Growing NumberOfPages does not raise SelectedIndexChanged.");
                    Verify.AreEqual("1,2,3,4,5,6", Join(pager.TemplateSettings.PipsPagerItems), "Pips for six pages");

                    ChangeAndVerify(pager, observed, () => pager.NumberOfPages = 0, 0, 0, 0, "NumberOfPages 0");
                    Verify.AreEqual(string.Empty, Join(pager.TemplateSettings.PipsPagerItems), "No pages, no pips.");
                    Verify.AreEqual(0.0, scrollViewer.MaxWidth, "No pages need no width.");

                    // Documented special case: with NumberOfPages 0 there is no upper bound to enforce.
                    ChangeAndVerify(pager, observed, () => pager.SelectedPageIndex = 3, 3, 3, 3, "SelectedPageIndex 3 without pages");

                    observed.Clear();
                    pager.NumberOfPages = 4;
                    Verify.AreEqual(3, pager.SelectedPageIndex, "Selecting the last of four pages is in range and kept.");
                    Verify.AreEqual(0, observed.Count, "No selection change, no event.");

                    ChangeAndVerify(pager, observed, () => pager.NumberOfPages = 3, 2, 0, 2, "NumberOfPages equal to the selected index");
                    Verify.AreEqual("1,2,3", Join(pager.TemplateSettings.PipsPagerItems), "Pips for three pages");

                    // A single page: the only valid selection is page 0, also when the selection is set directly
                    // (a one-page pager still has an upper bound, unlike NumberOfPages 0).
                    ChangeAndVerify(pager, observed, () => pager.NumberOfPages = 1, 0, 0, 0, "NumberOfPages 1 with page 3 selected");
                    Verify.AreEqual("1", Join(pager.TemplateSettings.PipsPagerItems), "Pips for one page");
                    ChangeAndVerify(pager, observed, () => pager.SelectedPageIndex = 2, 0, 0, 0, "SelectedPageIndex 2 of 1 page");
                    ChangeAndVerify(pager, observed, () => pager.SelectedPageIndex = 1, 0, 0, 0, "SelectedPageIndex equal to NumberOfPages of 1 page");
                    ChangeAndVerify(pager, observed, () => pager.SelectedPageIndex = -2, 0, 0, 0, "Negative SelectedPageIndex of 1 page");
                    Verify.AreEqual(1, pager.NumberOfPages, "Clamping the selection leaves NumberOfPages alone.");
                });
            }
            finally
            {
                RunOnUI(() => pager.SelectedIndexChanged -= handler);
            }
        }

        [TestMethod]
        [TestProperty("Description", "Changing SelectedPipStyle and NormalPipStyle after the template is applied resizes the pips viewport from the new pip sizes in both orientations and restyles the selected and previously selected pips.")]
        public void VerifyPipStyleChangesResizeScrollViewer()
        {
            PipsPager pager = null;

            RunOnUI(() =>
            {
                pager = new PipsPager { NumberOfPages = 5 };
                Content = pager;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                var scrollViewer = GetPart<ScrollViewer>(pager, "PipsPagerScrollViewer");
                var repeater = GetPart<ItemsRepeater>(pager, "PipsPagerItemsRepeater");
                if (scrollViewer == null || repeater == null)
                {
                    Verify.Fail("The PipsPager template parts were not found.");
                    return;
                }
                double defaultNormalWidth = (scrollViewer.MaxWidth - GetSelectedPipWidthFromViewport(pager, scrollViewer)) / 4;

                pager.SelectedPipStyle = CreatePipStyle(30, 10);
                Verify.IsGreaterThan(scrollViewer.MaxWidth, 30.0, "Four default pips plus a 30 wide selected pip.");
                VerifyAreClose(30 + 4 * defaultNormalWidth, scrollViewer.MaxWidth, "Only the selected pip size changed");
                var selectedPip = repeater.TryGetElement(0) as FrameworkElement;
                if (selectedPip == null)
                {
                    Verify.Fail("The selected pip was not realized.");
                    return;
                }
                Verify.AreEqual(30.0, selectedPip.Width, "The selected pip should use the new SelectedPipStyle.");

                pager.NormalPipStyle = CreatePipStyle(20, 40);
                Verify.AreEqual(110.0, scrollViewer.MaxWidth, "Horizontal: four 20 wide pips plus the 30 wide selected pip.");
                Verify.AreEqual(40.0, scrollViewer.MaxHeight, "Horizontal: the taller of the two pip styles.");
                Verify.AreEqual(30.0, ((FrameworkElement)repeater.TryGetElement(0)).Width, "The selected pip keeps the selected style.");

                pager.SelectedPageIndex = 2;
                var previouslySelected = repeater.TryGetElement(0) as FrameworkElement;
                var newlySelected = repeater.TryGetElement(2) as FrameworkElement;
                if (previouslySelected == null || newlySelected == null)
                {
                    Verify.Fail("Pips 1 and 3 were not realized.");
                    return;
                }
                Verify.AreEqual(20.0, previouslySelected.Width, "The previously selected pip gets the new NormalPipStyle.");
                Verify.AreEqual(40.0, previouslySelected.Height, "The previously selected pip gets the new NormalPipStyle height.");
                Verify.AreEqual(30.0, newlySelected.Width, "The newly selected pip gets SelectedPipStyle.");
                Verify.AreEqual(10.0, newlySelected.Height, "The newly selected pip gets the SelectedPipStyle height.");

                pager.Orientation = Orientation.Vertical;
                Verify.AreEqual(170.0, scrollViewer.MaxHeight, "Vertical: four 40 tall pips plus the 10 tall selected pip.");
                Verify.AreEqual(30.0, scrollViewer.MaxWidth, "Vertical: the wider of the two pip styles.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Re-templated pagers without a pips repeater, with a repeater without ItemTemplate, or with an empty DataTemplate get a zero-size pips viewport, survive orientation and selection changes and report an empty UIA selection.")]
        public void VerifyCustomTemplatesWithoutUsablePipTemplate()
        {
            PipsPager defaultPager = null;
            PipsPager noRepeaterPager = null;
            PipsPager noItemTemplatePager = null;
            PipsPager emptyTemplatePager = null;

            RunOnUI(() =>
            {
                defaultPager = new PipsPager { NumberOfPages = 5 };
                noRepeaterPager = CreateTemplatedPager(CreateTemplate(string.Empty));
                noItemTemplatePager = CreateTemplatedPager(CreateTemplate(
                    "<controls:ItemsRepeater x:Name='PipsPagerItemsRepeater' ItemsSource='{Binding TemplateSettings.PipsPagerItems, RelativeSource={RelativeSource TemplatedParent}}'/>"));
                emptyTemplatePager = CreateTemplatedPager(CreateTemplate(
                    "<controls:ItemsRepeater x:Name='PipsPagerItemsRepeater' ItemsSource='{Binding TemplateSettings.PipsPagerItems, RelativeSource={RelativeSource TemplatedParent}}'>" +
                    "<controls:ItemsRepeater.ItemTemplate><DataTemplate/></controls:ItemsRepeater.ItemTemplate>" +
                    "</controls:ItemsRepeater>"));

                var panel = new StackPanel();
                panel.Children.Add(defaultPager);
                panel.Children.Add(noRepeaterPager);
                panel.Children.Add(noItemTemplatePager);
                panel.Children.Add(emptyTemplatePager);
                Content = panel;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                var defaultViewer = GetPart<ScrollViewer>(defaultPager, "PipsPagerScrollViewer");
                Verify.IsGreaterThan(defaultViewer.MaxWidth, 0.0, "Control: the default template measures real pips.");

                foreach (var entry in new[]
                {
                    Tuple.Create(noRepeaterPager, "without a pips repeater"),
                    Tuple.Create(noItemTemplatePager, "whose repeater has no ItemTemplate"),
                    Tuple.Create(emptyTemplatePager, "whose repeater has an empty DataTemplate"),
                })
                {
                    var viewer = GetPart<ScrollViewer>(entry.Item1, "PipsPagerScrollViewer");
                    if (viewer == null)
                    {
                        Verify.Fail("PipsPagerScrollViewer was not found in the template " + entry.Item2 + ".");
                        continue;
                    }
                    Verify.AreEqual(0.0, viewer.MaxWidth, "A template " + entry.Item2 + " has no measurable pip, so the viewport has no width.");
                    Verify.AreEqual(0.0, viewer.MaxHeight, "A template " + entry.Item2 + " has no measurable pip, so the viewport has no height.");
                    Verify.AreEqual("1,2,3,4,5", Join(entry.Item1.TemplateSettings.PipsPagerItems), "The pip list does not depend on the template " + entry.Item2 + ".");
                }

                Verify.IsNull(GetPart<ItemsRepeater>(noRepeaterPager, "PipsPagerItemsRepeater"), "Precondition: no repeater in the template.");
                noRepeaterPager.Orientation = Orientation.Vertical;
                var noRepeaterViewer = GetPart<ScrollViewer>(noRepeaterPager, "PipsPagerScrollViewer");
                Verify.AreEqual(0.0, noRepeaterViewer.MaxHeight, "Vertical without a repeater: no height.");
                Verify.AreEqual(0.0, noRepeaterViewer.MaxWidth, "Vertical without a repeater: no width.");

                noRepeaterPager.SelectedPageIndex = 2;
                Verify.AreEqual(2, noRepeaterPager.SelectedPageIndex, "The selection still changes without a repeater.");
                VerifySelectionIsEmpty(noRepeaterPager, "A pager without a pips repeater has no selected pip element.");

                emptyTemplatePager.SelectedPageIndex = 4;
                noItemTemplatePager.SelectedPageIndex = 1;
                Verify.AreEqual(4, emptyTemplatePager.SelectedPageIndex, "Selection with an empty pip template");
                Verify.AreEqual(1, noItemTemplatePager.SelectedPageIndex, "Selection with the repeater's default template");
            });
        }

        [TestMethod]
        [TestProperty("Description", "With navigation buttons that stay enabled (re-templated pager), Previous and Next change the page for three pages but are ignored for one page (also with wrapping) and for zero pages.")]
        public void VerifyNavigationIgnoredWithZeroOrOnePage()
        {
            PipsPager pager = null;
            Button previousButton = null;
            Button nextButton = null;
            var events = 0;
            TypedEventHandler<PipsPager, PipsPagerSelectedIndexChangedEventArgs> handler = (sender, args) => events++;

            RunOnUI(() =>
            {
                pager = new PipsPager { NumberOfPages = 3, Template = CreateTemplate(string.Empty) };
                pager.SelectedIndexChanged += handler;
                Content = pager;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            try
            {
                RunOnUI(() =>
                {
                    previousButton = GetPart<Button>(pager, "PreviousPageButton");
                    nextButton = GetPart<Button>(pager, "NextPageButton");
                    if (previousButton == null || nextButton == null)
                    {
                        Verify.Fail("The navigation buttons were not found.");
                        return;
                    }
                    Verify.IsTrue(previousButton.IsEnabled && nextButton.IsEnabled, "Precondition: the re-templated buttons have no visual states and stay enabled.");
                    events = 0;
                });

                InvokeAndVerify(nextButton, pager, () => events, 1, 1, "Next on page 1 of 3");
                InvokeAndVerify(previousButton, pager, () => events, 0, 2, "Previous on page 2 of 3");

                RunOnUI(() =>
                {
                    pager.NumberOfPages = 1;
                    Verify.AreEqual(0, pager.SelectedPageIndex, "Page 1 of 1 stays selected.");
                    events = 0;
                });
                InvokeAndVerify(nextButton, pager, () => events, 0, 0, "Next with one page");
                InvokeAndVerify(previousButton, pager, () => events, 0, 0, "Previous with one page");

                RunOnUI(() => pager.WrapMode = PipsPagerWrapMode.Wrap);
                InvokeAndVerify(previousButton, pager, () => events, 0, 0, "Previous with one page and wrapping");
                InvokeAndVerify(nextButton, pager, () => events, 0, 0, "Next with one page and wrapping");

                RunOnUI(() =>
                {
                    pager.NumberOfPages = 0;
                    Verify.AreEqual(0, pager.SelectedPageIndex, "No pages: selection 0.");
                    events = 0;
                });
                InvokeAndVerify(nextButton, pager, () => events, 0, 0, "Next without pages");
                InvokeAndVerify(previousButton, pager, () => events, 0, 0, "Previous without pages");
            }
            finally
            {
                RunOnUI(() => pager.SelectedIndexChanged -= handler);
            }
        }

        [TestMethod]
        [TestProperty("Description", "Replacing the pips repeater's Layout restores the previous StackLayout's own IsVirtualizationEnabled value and applies the wrap-mode rule (virtualization off while wrapping) only to the current StackLayout.")]
        public void VerifyRepeaterLayoutReplacementRestoresVirtualization()
        {
            PipsPager pager = null;

            RunOnUI(() =>
            {
                pager = new PipsPager { NumberOfPages = 5, WrapMode = PipsPagerWrapMode.Wrap };
                Content = pager;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                var repeater = GetPart<ItemsRepeater>(pager, "PipsPagerItemsRepeater");
                var templateLayout = repeater?.Layout as StackLayout;
                if (templateLayout == null)
                {
                    Verify.Fail("The template's StackLayout was not found.");
                    return;
                }
                Verify.IsFalse(templateLayout.IsVirtualizationEnabled, "Precondition: wrapping turns virtualization off.");

                var appLayout = new StackLayout { Orientation = Orientation.Horizontal, IsVirtualizationEnabled = false };
                repeater.Layout = appLayout;
                Verify.IsTrue(templateLayout.IsVirtualizationEnabled, "The replaced layout gets its original value (true) back.");
                Verify.IsFalse(appLayout.IsVirtualizationEnabled, "The new layout follows the wrap rule.");

                pager.WrapMode = PipsPagerWrapMode.None;
                Verify.IsTrue(appLayout.IsVirtualizationEnabled, "Without wrapping the current layout virtualizes.");
                Verify.IsTrue(templateLayout.IsVirtualizationEnabled, "The old layout is no longer managed.");

                var gridLayout = new UniformGridLayout();
                repeater.Layout = gridLayout;
                Verify.IsFalse(appLayout.IsVirtualizationEnabled, "The app's layout gets its own original value (false) back, not a default.");

                pager.WrapMode = PipsPagerWrapMode.Wrap;
                pager.WrapMode = PipsPagerWrapMode.None;
                Verify.IsFalse(appLayout.IsVirtualizationEnabled, "A layout that was replaced is no longer changed by WrapMode.");
                Verify.AreEqual(gridLayout, repeater.Layout, "The non-stack layout stays in place.");

                Content.UpdateLayout();
                Verify.IsNotNull(repeater.TryGetElement(0), "The pips are still realized with the new layout.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "PipsPagerAutomationPeer: empty name before a name exists, AutomationProperties.Name otherwise, Menu control type; the Selection pattern returns the selected pip, and nothing when there are no pages or the selected pip has no automation peer.")]
        public void VerifyAutomationPeerNameAndSelection()
        {
            PipsPager inTreePager = null;

            RunOnUI(() =>
            {
                var unnamed = new PipsPager();
                var unnamedPeer = FrameworkElementAutomationPeer.CreatePeerForElement(unnamed);
                Verify.IsTrue(unnamedPeer is PipsPagerAutomationPeer, "A PipsPager should create a PipsPagerAutomationPeer.");
                Verify.AreEqual(string.Empty, unnamedPeer.GetName(), "An untemplated PipsPager without AutomationProperties.Name has an empty name.");
                Verify.AreEqual("Microsoft.UI.Xaml.Controls.PipsPager", unnamedPeer.GetClassName(), "Peer class name");
                Verify.AreEqual(AutomationControlType.Menu, unnamedPeer.GetAutomationControlType(), "Peer control type");

                var named = new PipsPager();
                AutomationProperties.SetName(named, "Photo pages");
                Verify.AreEqual("Photo pages", FrameworkElementAutomationPeer.CreatePeerForElement(named).GetName(), "AutomationProperties.Name is the peer name.");

                inTreePager = new PipsPager { NumberOfPages = 0 };
                Content = inTreePager;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                var peer = FrameworkElementAutomationPeer.CreatePeerForElement(inTreePager);
                Verify.IsFalse(string.IsNullOrEmpty(peer.GetName()), "A templated PipsPager has a name.");
                var selectionProvider = peer.GetPattern(PatternInterface.Selection) as ISelectionProvider;
                if (selectionProvider == null)
                {
                    Verify.Fail("PipsPagerAutomationPeer should support the Selection pattern.");
                    return;
                }
                Verify.IsFalse(selectionProvider.CanSelectMultiple, "CanSelectMultiple");
                Verify.IsTrue(selectionProvider.IsSelectionRequired, "IsSelectionRequired");
                VerifySelectionIsEmpty(inTreePager, "Without pages there is no selected pip.");

                inTreePager.NumberOfPages = 5;
                inTreePager.SelectedPageIndex = 2;
                Content.UpdateLayout();
                var selection = selectionProvider.GetSelection();
                Verify.IsNotNull(selection, "With pages the selection should not be null.");
                if (selection != null)
                {
                    Verify.AreEqual(1, selection.Length, "Exactly the selected pip is selected.");
                }
            });

            PipsPager noPeerPipsPager = null;
            RunOnUI(() =>
            {
                // The pip size (10x10) sizes the pips viewport; the factory then replaces the pips with same-size elements
                // that have no automation peer.
                noPeerPipsPager = CreateTemplatedPager(CreateTemplate(
                    "<controls:ItemsRepeater x:Name='PipsPagerItemsRepeater' ItemsSource='{Binding TemplateSettings.PipsPagerItems, RelativeSource={RelativeSource TemplatedParent}}'>" +
                    "<controls:ItemsRepeater.ItemTemplate><DataTemplate><Border Width='10' Height='10'/></DataTemplate></controls:ItemsRepeater.ItemTemplate>" +
                    "</controls:ItemsRepeater>"));
                noPeerPipsPager.SelectedPageIndex = 2;
                Content = noPeerPipsPager;
                Content.UpdateLayout();
                var repeater = GetPart<ItemsRepeater>(noPeerPipsPager, "PipsPagerItemsRepeater");
                if (repeater == null)
                {
                    Verify.Fail("Precondition: the template has a pips repeater.");
                    return;
                }
                repeater.ItemTemplate = new NoAutomationPeerPipFactory();
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                var repeater = GetPart<ItemsRepeater>(noPeerPipsPager, "PipsPagerItemsRepeater");
                var selectedPip = repeater?.TryGetElement(2) as NoAutomationPeerPip;
                if (selectedPip == null)
                {
                    Verify.Fail("Precondition: the selected pip (index 2) should be a realized pip from the factory.");
                    return;
                }
                Verify.IsNull(FrameworkElementAutomationPeer.CreatePeerForElement(selectedPip), "Precondition: the pip opts out of UI Automation.");
                Verify.AreEqual(2, noPeerPipsPager.SelectedPageIndex, "Precondition: page 3 is selected.");
                VerifySelectionIsEmpty(noPeerPipsPager, "A selected pip without an automation peer cannot be reported as the UIA selection.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "A screen reader gets the name that the app gave the pager: from markup, a style, a label, code, or a binding that delivers it after loading. A new template does not change that. Without a name, or once the app has cleared it, the pager has its built-in name.")]
        public void VerifyPagerKeepsNameFromApp()
        {
            string builtInName = null;
            PipsPager unnamed = null;
            PipsPager named = null;
            PipsPager styled = null;
            PipsPager labeled = null;
            PipsPager bound = null;
            TextBlock heading = null;

            RunOnUI(() =>
            {
                unnamed = new PipsPager();
                named = (PipsPager)XamlReader.Load("<controls:PipsPager " + XamlNamespaces + " AutomationProperties.Name='Photo pages'/>");

                var style = new Style(typeof(PipsPager));
                style.Setters.Add(new Setter(AutomationProperties.NameProperty, "Album pages"));
                styled = new PipsPager { Style = style };

                var label = new TextBlock { Text = "Video pages" };
                labeled = new PipsPager();
                AutomationProperties.SetLabeledBy(labeled, label);

                heading = new TextBlock();
                bound = new PipsPager();
                bound.SetBinding(AutomationProperties.NameProperty, new Binding { Source = heading, Path = new PropertyPath("Text") });

                var panel = new StackPanel();
                foreach (var child in new UIElement[] { unnamed, named, styled, label, labeled, heading, bound })
                {
                    panel.Children.Add(child);
                }
                Content = panel;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                builtInName = FrameworkElementAutomationPeer.CreatePeerForElement(unnamed).GetName();
                Log.Comment("Built-in name of a pager: " + builtInName);
                Verify.IsFalse(string.IsNullOrEmpty(builtInName), "A pager without a name from the app has its built-in name.");

                VerifyName("Photo pages", named, "A name from markup");
                VerifyName("Album pages", styled, "A name from a style");
                VerifyName("Video pages", labeled, "A name from a label");
                VerifyName(builtInName, bound, "A binding that has no value yet");

                heading.Text = "Story pages";
                AutomationProperties.SetName(styled, "Trip pages");
                unnamed.Template = CreateTemplate(string.Empty);
                named.Template = CreateTemplate(string.Empty);
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                VerifyName("Story pages", bound, "A name that the binding delivered after loading");
                VerifyName("Trip pages", styled, "A name from code after loading");
                VerifyName(builtInName, unnamed, "A new template for a pager without a name");
                VerifyName("Photo pages", named, "A new template for a pager with a name");

                named.ClearValue(AutomationProperties.NameProperty);
                VerifyName(builtInName, named, "A name that the app cleared");
                AutomationProperties.SetName(bound, string.Empty);
                VerifyName(builtInName, bound, "A name that the app set to an empty text");
            });
        }

        [TestMethod]
        [TestProperty("Description", "The page buttons keep the names that the app gave them in a button style or in a custom template. Without a name they have their built-in names, also after a new template.")]
        public void VerifyPageButtonsKeepNamesFromApp()
        {
            PipsPager unnamed = null;
            PipsPager styled = null;
            PipsPager templated = null;

            RunOnUI(() =>
            {
                unnamed = new PipsPager
                {
                    NumberOfPages = 5,
                    PreviousButtonVisibility = PipsPagerButtonVisibility.Visible,
                    NextButtonVisibility = PipsPagerButtonVisibility.Visible,
                };

                var previousButtonStyle = new Style(typeof(Button));
                previousButtonStyle.Setters.Add(new Setter(AutomationProperties.NameProperty, "Previous photo"));
                styled = new PipsPager
                {
                    NumberOfPages = 5,
                    PreviousButtonVisibility = PipsPagerButtonVisibility.Visible,
                    NextButtonVisibility = PipsPagerButtonVisibility.Visible,
                    PreviousButtonStyle = previousButtonStyle,
                };

                templated = new PipsPager
                {
                    NumberOfPages = 5,
                    Template = (ControlTemplate)XamlReader.Load(
                        "<ControlTemplate " + XamlNamespaces + " TargetType='controls:PipsPager'>" +
                        "<StackPanel>" +
                        "<Button x:Name='PreviousPageButton' AutomationProperties.Name='Previous album'/>" +
                        "<Button x:Name='NextPageButton' AutomationProperties.Name='Next album'/>" +
                        "</StackPanel>" +
                        "</ControlTemplate>"),
                };

                var panel = new StackPanel();
                panel.Children.Add(unnamed);
                panel.Children.Add(styled);
                panel.Children.Add(templated);
                Content = panel;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                var previousButton = GetPart<Button>(unnamed, "PreviousPageButton");
                var nextButton = GetPart<Button>(unnamed, "NextPageButton");
                if (previousButton == null || nextButton == null)
                {
                    Verify.Fail("The navigation buttons were not found.");
                    return;
                }

                // Read from the property, because the peer of a button without a name returns the glyph on it.
                string builtInPrevious = AutomationProperties.GetName(previousButton);
                string builtInNext = AutomationProperties.GetName(nextButton);
                Log.Comment("Built-in names of the page buttons: " + builtInPrevious + ", " + builtInNext);
                Verify.IsFalse(string.IsNullOrEmpty(builtInPrevious), "A previous page button without a name from the app has its built-in name.");
                Verify.IsFalse(string.IsNullOrEmpty(builtInNext), "A next page button without a name from the app has its built-in name.");
                Verify.AreNotEqual(builtInPrevious, builtInNext, "The two page buttons have different built-in names.");

                VerifyPageButtonNames("Previous photo", builtInNext, styled, "A name in PreviousButtonStyle only");
                VerifyPageButtonNames("Previous album", "Next album", templated, "Names in a custom template");

                templated.Template = CreateTemplate(string.Empty);
                Content.UpdateLayout();
                VerifyPageButtonNames(builtInPrevious, builtInNext, templated, "A new template without names");
            });
        }

        [TestMethod]
        [TestProperty("Description", "The names of the page buttons follow the button styles while the pager is shown. A style with a name gives the button that name. When a style without a name replaces it, the button has its built-in name again. A name or a binding that the app put on the button stays.")]
        public void VerifyPageButtonNamesFollowButtonStyles()
        {
            PipsPager unnamed = null;
            PipsPager styled = null;
            PipsPager bound = null;

            RunOnUI(() =>
            {
                unnamed = new PipsPager
                {
                    NumberOfPages = 5,
                    PreviousButtonVisibility = PipsPagerButtonVisibility.Visible,
                    NextButtonVisibility = PipsPagerButtonVisibility.Visible,
                };

                styled = new PipsPager
                {
                    NumberOfPages = 5,
                    PreviousButtonVisibility = PipsPagerButtonVisibility.Visible,
                    NextButtonVisibility = PipsPagerButtonVisibility.Visible,
                    PreviousButtonStyle = CreateNamedButtonStyle("Previous photo"),
                    NextButtonStyle = CreateNamedButtonStyle("Next photo"),
                };

                bound = new PipsPager
                {
                    NumberOfPages = 5,
                    Template = (ControlTemplate)XamlReader.Load(
                        "<ControlTemplate " + XamlNamespaces + " TargetType='controls:PipsPager'>" +
                        "<Button x:Name='PreviousPageButton' Style='{TemplateBinding PreviousButtonStyle}' AutomationProperties.Name='{Binding}'/>" +
                        "</ControlTemplate>"),
                };

                var panel = new StackPanel();
                panel.Children.Add(unnamed);
                panel.Children.Add(styled);
                panel.Children.Add(bound);
                Content = panel;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                var previousButton = GetPart<Button>(unnamed, "PreviousPageButton");
                var nextButton = GetPart<Button>(unnamed, "NextPageButton");
                var styledButton = GetPart<Button>(styled, "PreviousPageButton");
                if (previousButton == null || nextButton == null || styledButton == null)
                {
                    Verify.Fail("The navigation buttons were not found.");
                    return;
                }

                string builtInPrevious = AutomationProperties.GetName(previousButton);
                string builtInNext = AutomationProperties.GetName(nextButton);
                Verify.IsFalse(string.IsNullOrEmpty(builtInPrevious), "Precondition: the previous page button has a built-in name.");
                Verify.IsFalse(string.IsNullOrEmpty(builtInNext), "Precondition: the next page button has a built-in name.");
                VerifyPageButtonNames("Previous photo", "Next photo", styled, "Styles with names");

                styled.PreviousButtonStyle = new Style(typeof(Button));
                styled.NextButtonStyle = new Style(typeof(Button));
                VerifyPageButtonNames(builtInPrevious, builtInNext, styled, "Styles without names, set while the pager is shown");
                Verify.AreEqual(builtInPrevious, ToolTipService.GetToolTip(styledButton) as string, "The tooltip shows the built-in name again.");

                unnamed.PreviousButtonStyle = CreateNamedButtonStyle("Previous album");
                unnamed.NextButtonStyle = CreateNamedButtonStyle("Next album");
                VerifyPageButtonNames("Previous album", "Next album", unnamed, "Styles with names, set while the pager is shown");

                // The app can choose the same words as the built-in name. The name is still the app's.
                AutomationProperties.SetName(previousButton, builtInPrevious);
                unnamed.PreviousButtonStyle = CreateNamedButtonStyle("Previous trip");
                VerifyName(builtInPrevious, previousButton, "A name that the app put on the button, after a style change");

                bound.PreviousButtonStyle = new Style(typeof(Button));
                bound.DataContext = "Previous story";
                VerifyName("Previous story", GetPart<Button>(bound, "PreviousPageButton"), "A binding that gets its value after a style change");
            });
        }

        // A pip element that opts out of UI Automation (it creates no automation peer).
        private partial class NoAutomationPeerPip : Grid
        {
            protected override AutomationPeer OnCreateAutomationPeer()
            {
                return null;
            }
        }

        private partial class NoAutomationPeerPipFactory : ElementFactory
        {
            protected override UIElement GetElementCore(ElementFactoryGetArgs args)
            {
                return new NoAutomationPeerPip { Width = 10, Height = 10 };
            }

            protected override void RecycleElementCore(ElementFactoryRecycleArgs args)
            {
            }
        }

        private static void ChangeAndVerify(PipsPager pager, List<int> observed, Action change, int expectedSelection, int minObserved, int maxObserved, string description)
        {
            observed.Clear();
            change();
            Verify.AreEqual(expectedSelection, pager.SelectedPageIndex, description + ": final SelectedPageIndex");
            Verify.IsGreaterThanOrEqual(observed.Count, 1, description + ": SelectedIndexChanged should be raised.");
            foreach (var value in observed)
            {
                Verify.IsTrue(value >= minObserved && value <= maxObserved,
                    string.Format(CultureInfo.InvariantCulture, "{0}: handlers should only see selections in [{1},{2}], saw {3}.", description, minObserved, maxObserved, value));
            }
            if (observed.Count > 0)
            {
                Verify.AreEqual(expectedSelection, observed[observed.Count - 1], description + ": the last event reports the final selection.");
            }
        }

        private static void InvokeAndVerify(Button button, PipsPager pager, Func<int> eventCount, int expectedSelection, int expectedEvents, string description)
        {
            if (button == null)
            {
                Verify.Fail(description + ": button not found.");
                return;
            }
            RunOnUI(() =>
            {
                var invokeProvider = new ButtonAutomationPeer(button).GetPattern(PatternInterface.Invoke) as IInvokeProvider;
                if (invokeProvider == null)
                {
                    Verify.Fail(description + ": the button has no Invoke pattern.");
                    return;
                }
                invokeProvider.Invoke();
            });
            IdleSynchronizer.Wait();
            RunOnUI(() =>
            {
                Verify.AreEqual(expectedSelection, pager.SelectedPageIndex, description + ": SelectedPageIndex");
                Verify.AreEqual(expectedEvents, eventCount(), description + ": number of SelectedIndexChanged events");
            });
        }

        private static void VerifySelectionIsEmpty(PipsPager pager, string message)
        {
            var provider = FrameworkElementAutomationPeer.CreatePeerForElement(pager).GetPattern(PatternInterface.Selection) as ISelectionProvider;
            if (provider == null)
            {
                Verify.Fail("PipsPagerAutomationPeer should support the Selection pattern.");
                return;
            }
            var selection = provider.GetSelection();
            // An empty WinRT array can reach C# as null.
            Verify.IsTrue(selection == null || selection.Length == 0, message);
        }

        // Checks the name that a screen reader gets.
        private static void VerifyName(string expected, UIElement element, string message)
        {
            if (element == null)
            {
                Verify.Fail(message + ": the element was not found.");
                return;
            }
            Verify.AreEqual(expected, FrameworkElementAutomationPeer.CreatePeerForElement(element).GetName(), message);
        }

        private static void VerifyPageButtonNames(string expectedPrevious, string expectedNext, PipsPager pager, string message)
        {
            VerifyName(expectedPrevious, GetPart<Button>(pager, "PreviousPageButton"), message + ", previous page button");
            VerifyName(expectedNext, GetPart<Button>(pager, "NextPageButton"), message + ", next page button");
        }

        private static PipsPager CreateTemplatedPager(ControlTemplate template)
        {
            // The default pip styles target Button; the custom pips below are not buttons.
            return new PipsPager
            {
                NumberOfPages = 5,
                NormalPipStyle = null,
                SelectedPipStyle = null,
                Template = template,
            };
        }

        // A PipsPager template with always-enabled navigation buttons (no visual states) around the pips viewport.
        private static ControlTemplate CreateTemplate(string viewportContent)
        {
            return (ControlTemplate)XamlReader.Load(
                "<ControlTemplate " + XamlNamespaces + " TargetType='controls:PipsPager'>" +
                "<StackPanel Orientation='Horizontal'>" +
                "<Button x:Name='PreviousPageButton' Content='Previous'/>" +
                "<ScrollViewer x:Name='PipsPagerScrollViewer'>" + viewportContent + "</ScrollViewer>" +
                "<Button x:Name='NextPageButton' Content='Next'/>" +
                "</StackPanel>" +
                "</ControlTemplate>");
        }

        private static Style CreateNamedButtonStyle(string automationName)
        {
            var style = new Style(typeof(Button));
            style.Setters.Add(new Setter(AutomationProperties.NameProperty, automationName));
            return style;
        }

        private static Style CreatePipStyle(int width, int height)
        {
            return (Style)XamlReader.Load(string.Format(CultureInfo.InvariantCulture,
                "<Style {0} TargetType='Button'>" +
                "<Setter Property='Width' Value='{1}'/>" +
                "<Setter Property='Height' Value='{2}'/>" +
                "<Setter Property='MinWidth' Value='0'/>" +
                "<Setter Property='MinHeight' Value='0'/>" +
                "<Setter Property='Margin' Value='0'/>" +
                "<Setter Property='Padding' Value='0'/>" +
                "</Style>", XamlNamespaces, width, height));
        }

        // The width the viewport needs for exactly one (the selected) pip.
        private static double GetSelectedPipWidthFromViewport(PipsPager pager, ScrollViewer scrollViewer)
        {
            int maxVisiblePips = pager.MaxVisiblePips;
            pager.MaxVisiblePips = 1;
            double width = scrollViewer.MaxWidth;
            pager.MaxVisiblePips = maxVisiblePips;
            return width;
        }

        private static T GetPart<T>(PipsPager pager, string name) where T : class
        {
            return pager.FindVisualChildByName(name) as T;
        }

        private static string Join(IList<int> items)
        {
            return string.Join(",", items.Select(i => i.ToString(CultureInfo.InvariantCulture)));
        }

        private static string Format(double value)
        {
            return value.ToString(CultureInfo.InvariantCulture);
        }

        private static void VerifyAreClose(double expected, double actual, string message)
        {
            Verify.IsTrue(Math.Abs(expected - actual) <= 0.01,
                string.Format(CultureInfo.InvariantCulture, "{0}: expected {1}, actual {2}.", message, expected, actual));
        }
    }
}
