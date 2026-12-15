// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.Linq;
using System.Runtime.InteropServices;
using System.Threading;
using Microsoft.UI;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using MUXControlsTestApp.Utilities;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;


using AccessibilitySettings = global::Windows.UI.ViewManagement.AccessibilitySettings;
using UISettings = global::Windows.UI.ViewManagement.UISettings;
using UIElementType = global::Windows.UI.ViewManagement.UIElementType;
using WinColor = global::Windows.UI.Color;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
#if CSWINRT3_0
    using AccessibilitySettingsObjectHandler = global::System.EventHandler<AccessibilitySettings, object>;
#else
    using AccessibilitySettingsObjectHandler = global::Windows.Foundation.TypedEventHandler<AccessibilitySettings, object>;
#endif

    // Functional tests for the InkToolbar tool buttons: the eraser flyout modes, the stencil (measuring
    // tools) menu button and its automation peer, and the pen button's palette selection. Each test drives
    // the real Microsoft.UI.Xaml.Controls implementation through public API and UI Automation providers.
    [TestClass]
    public class InkToolbarToolButtonsCoverageTests : ApiTestBase
    {
        private const string RulerGlyph = "\uECC6";
        private const string ProtractorGlyph = "\uF0B4";
        private const int UIA_E_ELEMENTNOTENABLED = unchecked((int)0x80040200);

        // ------------------------------------------------------------------------------------------
        // Eraser flyout modes
        // ------------------------------------------------------------------------------------------

        // Checking the (initially hidden) small precision eraser selects it; the next time the eraser
        // flyout opens both precision modes are shown as a two-item set, the selected mode gets focus, and
        // invoking the large precision mode through UIA moves the selection to it.
        [TestMethod]
        public void VerifyEraserPrecisionModeSelectionShowsPrecisionModesOnReopen()
        {
            var scenario = CreateActiveEraserScenario();
            if (scenario == null)
            {
                return;
            }

            try
            {
                if (!ShowFlyoutThroughAutomation(scenario.ExpandCollapse, scenario.Flyout, "The eraser flyout (first open)"))
                {
                    return;
                }

                EraserItems items = null;
                RunOnUIThread.Execute(() =>
                {
                    items = GetEraserItems(scenario.Flyout);
                    if (items == null)
                    {
                        return;
                    }

                    VerifyEraserModesHidden(items, "Before any precision mode is chosen");
                    Verify.AreEqual(Visibility.Visible, items.ClearAll.Visibility, "Clear all should be offered by default.");
                    Verify.IsFalse(items.Stroke.IsChecked || items.Small.IsChecked || items.Large.IsChecked,
                        "No hidden eraser mode should be checked when the flyout first opens.");
                });
                if (items == null)
                {
                    return;
                }

                if (!HideFlyoutThroughAutomation(scenario.ExpandCollapse, scenario.Flyout, "The eraser flyout (first close)"))
                {
                    return;
                }

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment(Inv("Eraser IsExtensionGlyphShown before choosing a precision mode: {0}", scenario.Eraser.IsExtensionGlyphShown));

                    items.Small.IsChecked = true;

                    Verify.IsTrue(items.Small.IsChecked, "Checking the small precision eraser should keep it checked.");
                    Verify.IsFalse(items.Stroke.IsChecked, "The stroke eraser should not be checked with the small precision eraser.");
                    Verify.IsFalse(items.Large.IsChecked, "The large precision eraser should not be checked with the small precision eraser.");
                    Verify.AreEqual(scenario.Eraser, scenario.Toolbar.ActiveTool, "Choosing an eraser mode should keep the eraser active.");

                    // PC1 evidence only (not asserted): the eraser is active and has a flyout, but the extension
                    // glyph is recomputed through a self try_as that cannot succeed on this composed button.
                    Log.Comment(Inv("PRODUCT CONCERN PC1 evidence: eraser IsChecked={0}, IsExtensionGlyphShown={1} after the precision modes became available.", scenario.Eraser.IsChecked, scenario.Eraser.IsExtensionGlyphShown));
                });

                if (!ShowFlyoutThroughAutomation(scenario.ExpandCollapse, scenario.Flyout, "The eraser flyout (reopen)"))
                {
                    return;
                }

                bool largeInvoked = false;
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(Visibility.Visible, items.Small.Visibility, "The small precision eraser should be shown once a precision mode was chosen.");
                    Verify.AreEqual(Visibility.Visible, items.Large.Visibility, "The precision erasers are shown together.");
                    Verify.AreEqual(Visibility.Collapsed, items.Stroke.Visibility, "The stroke eraser stays hidden until it is chosen.");
                    Verify.AreEqual(Visibility.Visible, items.ClearAll.Visibility, "Clear all should still be offered.");
                    VerifySetInfo(items.Small, 1, 2, "SmallEraser");
                    VerifySetInfo(items.Large, 2, 2, "LargeEraser");
                    VerifySetInfo(items.Stroke, 0, 0, "StrokeEraser");
                    Verify.IsTrue(items.Small.IsChecked, "The chosen precision mode should still be checked after reopening.");
                    Verify.AreNotEqual(FocusState.Unfocused, items.Small.FocusState,
                        "Opening the eraser flyout should move focus to the selected eraser mode.");

                    var largePeer = FrameworkElementAutomationPeer.CreatePeerForElement(items.Large);
                    var invoke = largePeer?.GetPattern(PatternInterface.Invoke) as IInvokeProvider;
                    Verify.IsNotNull(invoke, "The large precision eraser should expose IInvokeProvider.");
                    if (invoke == null)
                    {
                        return;
                    }

                    invoke.Invoke();

                    Verify.IsTrue(items.Large.IsChecked, "Invoking the large precision eraser should select it.");
                    Verify.IsFalse(items.Small.IsChecked, "Selecting the large precision eraser should clear the small one.");
                    Verify.IsFalse(items.Stroke.IsChecked, "The stroke eraser should stay unselected.");
                    Verify.AreEqual(scenario.Eraser, scenario.Toolbar.ActiveTool, "The eraser should stay the active tool.");
                    VerifySetInfo(items.Large, 2, 2, "LargeEraser");
                    largeInvoked = true;
                });
                if (!largeInvoked)
                {
                    return;
                }

                // The eraser keeps the large precision mode as its selection: the next open checks and focuses it.
                if (!HideFlyoutThroughAutomation(scenario.ExpandCollapse, scenario.Flyout, "The eraser flyout (after choosing large)")
                    || !ShowFlyoutThroughAutomation(scenario.ExpandCollapse, scenario.Flyout, "The eraser flyout (reopen after choosing large)"))
                {
                    return;
                }

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(items.Large.IsChecked, "The large precision eraser should still be selected after reopening.");
                    Verify.IsFalse(items.Small.IsChecked, "The small precision eraser should not be re-selected on reopen.");
                    Verify.AreNotEqual(FocusState.Unfocused, items.Large.FocusState,
                        "Opening the eraser flyout should move focus to the selected large precision eraser.");
                    Verify.AreEqual(FocusState.Unfocused, items.Small.FocusState,
                        "The small precision eraser should not get focus when the large one is selected.");

                    // Choosing a mode by checking its item (without a click) must also change the eraser's selection.
                    items.Small.IsChecked = true;
                    items.Large.IsChecked = true;
                    Verify.IsTrue(items.Large.IsChecked, "Checking the large precision eraser should select it.");
                    Verify.IsFalse(items.Small.IsChecked, "Checking the large precision eraser should clear the small one.");
                });

                if (!HideFlyoutThroughAutomation(scenario.ExpandCollapse, scenario.Flyout, "The eraser flyout (after checking large)")
                    || !ShowFlyoutThroughAutomation(scenario.ExpandCollapse, scenario.Flyout, "The eraser flyout (reopen after checking large)"))
                {
                    return;
                }

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(items.Large.IsChecked, "The checked large precision eraser should stay the eraser's selection after reopening.");
                    Verify.IsFalse(items.Small.IsChecked, "Reopening should not switch the selection back to the small precision eraser.");
                    Verify.AreNotEqual(FocusState.Unfocused, items.Large.FocusState,
                        "Opening the eraser flyout should move focus to the checked large precision eraser.");
                    Verify.AreEqual(FocusState.Unfocused, items.Small.FocusState,
                        "The small precision eraser should not get focus.");
                });
            }
            finally
            {
                HideFlyoutThroughAutomation(scenario.ExpandCollapse, scenario.Flyout, "The eraser flyout (cleanup)");
            }
        }

        // Once a precision mode was chosen, choosing the stroke eraser (while every mode is still hidden)
        // selects it and makes it part of the visible mode set the next time the flyout opens.
        [TestMethod]
        public void VerifyEraserStrokeModeIsShownWithPrecisionModes()
        {
            var scenario = CreateActiveEraserScenario();
            if (scenario == null)
            {
                return;
            }

            try
            {
                if (!ShowFlyoutThroughAutomation(scenario.ExpandCollapse, scenario.Flyout, "The eraser flyout (first open)"))
                {
                    return;
                }

                EraserItems items = null;
                RunOnUIThread.Execute(() => items = GetEraserItems(scenario.Flyout));
                if (items == null)
                {
                    return;
                }

                if (!HideFlyoutThroughAutomation(scenario.ExpandCollapse, scenario.Flyout, "The eraser flyout (first close)"))
                {
                    return;
                }

                RunOnUIThread.Execute(() =>
                {
                    items.Small.IsChecked = true;
                    Verify.IsTrue(items.Small.IsChecked, "The small precision eraser should be selected first.");

                    items.Stroke.IsChecked = true;

                    Verify.IsTrue(items.Stroke.IsChecked, "Choosing the stroke eraser should select it.");
                    Verify.IsFalse(items.Small.IsChecked, "Choosing the stroke eraser should clear the small precision eraser.");
                    Verify.IsFalse(items.Large.IsChecked, "The large precision eraser should stay unselected.");
                    Verify.AreEqual(scenario.Eraser, scenario.Toolbar.ActiveTool, "The eraser should stay the active tool.");
                });

                if (!ShowFlyoutThroughAutomation(scenario.ExpandCollapse, scenario.Flyout, "The eraser flyout (reopen)"))
                {
                    return;
                }

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(Visibility.Visible, items.Stroke.Visibility, "The stroke eraser should be shown alongside the precision erasers.");
                    Verify.AreEqual(Visibility.Visible, items.Small.Visibility, "The small precision eraser should be shown.");
                    Verify.AreEqual(Visibility.Visible, items.Large.Visibility, "The large precision eraser should be shown.");
                    VerifySetInfo(items.Stroke, 1, 3, "StrokeEraser");
                    VerifySetInfo(items.Small, 2, 3, "SmallEraser");
                    VerifySetInfo(items.Large, 3, 3, "LargeEraser");
                    Verify.IsTrue(items.Stroke.IsChecked, "The stroke eraser should still be the selected mode.");
                    Verify.IsFalse(items.Small.IsChecked || items.Large.IsChecked, "Only one eraser mode can be selected.");
                    Verify.AreNotEqual(FocusState.Unfocused, items.Stroke.FocusState,
                        "Opening the eraser flyout should move focus to the selected stroke eraser.");
                });
            }
            finally
            {
                HideFlyoutThroughAutomation(scenario.ExpandCollapse, scenario.Flyout, "The eraser flyout (cleanup)");
            }
        }

        // The stroke eraser is offered whenever the precision erasers are offered, even when Clear all is
        // hidden: with Clear all turned off after a precision mode was chosen, choosing the stroke eraser
        // makes it part of the visible three-mode set on the next open, and Clear all stays hidden.
        [TestMethod]
        public void VerifyEraserStrokeModeIsShownWithoutClearAll()
        {
            var scenario = CreateActiveEraserScenario();
            if (scenario == null)
            {
                return;
            }

            try
            {
                if (!ShowFlyoutThroughAutomation(scenario.ExpandCollapse, scenario.Flyout, "The eraser flyout (first open)"))
                {
                    return;
                }

                EraserItems items = null;
                RunOnUIThread.Execute(() => items = GetEraserItems(scenario.Flyout));
                if (items == null)
                {
                    return;
                }

                if (!HideFlyoutThroughAutomation(scenario.ExpandCollapse, scenario.Flyout, "The eraser flyout (first close)"))
                {
                    return;
                }

                RunOnUIThread.Execute(() =>
                {
                    items.Small.IsChecked = true;
                    Verify.IsTrue(items.Small.IsChecked, "The small precision eraser should be selected first.");

                    scenario.Eraser.IsClearAllVisible = false;
                    Verify.IsFalse(scenario.Eraser.IsClearAllVisible, "Clear all should be turned off.");

                    items.Stroke.IsChecked = true;

                    Verify.IsTrue(items.Stroke.IsChecked, "Choosing the stroke eraser should select it.");
                    Verify.IsFalse(items.Small.IsChecked || items.Large.IsChecked, "Only the stroke eraser should be selected.");
                    Verify.AreEqual(scenario.Eraser, scenario.Toolbar.ActiveTool, "The eraser should stay the active tool.");
                });

                if (!ShowFlyoutThroughAutomation(scenario.ExpandCollapse, scenario.Flyout, "The eraser flyout without Clear all (reopen)"))
                {
                    return;
                }

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(Visibility.Visible, items.Stroke.Visibility, "The stroke eraser should be shown with the precision erasers even without Clear all.");
                    Verify.AreEqual(Visibility.Visible, items.Small.Visibility, "The small precision eraser should be shown.");
                    Verify.AreEqual(Visibility.Visible, items.Large.Visibility, "The large precision eraser should be shown.");
                    Verify.AreEqual(Visibility.Collapsed, items.ClearAll.Visibility, "Clear all should stay hidden.");
                    VerifySetInfo(items.Stroke, 1, 3, "StrokeEraser");
                    VerifySetInfo(items.Small, 2, 3, "SmallEraser");
                    VerifySetInfo(items.Large, 3, 3, "LargeEraser");
                    Verify.IsTrue(items.Stroke.IsChecked, "The stroke eraser should still be the selected mode.");
                    Verify.AreNotEqual(FocusState.Unfocused, items.Stroke.FocusState,
                        "Opening the eraser flyout should move focus to the selected stroke eraser.");
                });
            }
            finally
            {
                HideFlyoutThroughAutomation(scenario.ExpandCollapse, scenario.Flyout, "The eraser flyout (cleanup)");
                RunOnUIThread.Execute(() => scenario.Eraser.IsClearAllVisible = true);
            }
        }

        // An eraser mode that is not shown cannot stay selected: choosing the still-hidden stroke eraser
        // while the precision erasers are shown selects the first shown mode instead, and the stroke eraser
        // becomes available the next time the flyout opens.
        [TestMethod]
        public void VerifyEraserCollapsedModeSelectionFallsBackToFirstVisibleMode()
        {
            var scenario = CreateActiveEraserScenario();
            if (scenario == null)
            {
                return;
            }

            try
            {
                if (!ShowFlyoutThroughAutomation(scenario.ExpandCollapse, scenario.Flyout, "The eraser flyout (first open)"))
                {
                    return;
                }

                EraserItems items = null;
                RunOnUIThread.Execute(() =>
                {
                    items = GetEraserItems(scenario.Flyout);
                    if (items != null)
                    {
                        items.Small.IsChecked = true;
                    }
                });
                if (items == null)
                {
                    return;
                }

                if (!HideFlyoutThroughAutomation(scenario.ExpandCollapse, scenario.Flyout, "The eraser flyout (first close)")
                    || !ShowFlyoutThroughAutomation(scenario.ExpandCollapse, scenario.Flyout, "The eraser flyout (second open)"))
                {
                    return;
                }

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(Visibility.Visible, items.Small.Visibility, "The precision erasers should be shown.");
                    Verify.AreEqual(Visibility.Collapsed, items.Stroke.Visibility, "The stroke eraser should still be hidden.");

                    items.Stroke.IsChecked = true;

                    Verify.IsTrue(items.Small.IsChecked, "Choosing a hidden mode should fall back to the first shown eraser mode.");
                    Verify.IsFalse(items.Stroke.IsChecked, "The hidden stroke eraser should not stay selected.");
                    Verify.IsFalse(items.Large.IsChecked, "The large precision eraser should stay unselected.");
                    Verify.AreEqual(scenario.Eraser, scenario.Toolbar.ActiveTool, "The eraser should stay the active tool.");
                });

                if (!HideFlyoutThroughAutomation(scenario.ExpandCollapse, scenario.Flyout, "The eraser flyout (second close)")
                    || !ShowFlyoutThroughAutomation(scenario.ExpandCollapse, scenario.Flyout, "The eraser flyout (third open)"))
                {
                    return;
                }

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(Visibility.Visible, items.Stroke.Visibility, "The stroke eraser should now be offered.");
                    VerifySetInfo(items.Stroke, 1, 3, "StrokeEraser");
                    VerifySetInfo(items.Small, 2, 3, "SmallEraser");
                    VerifySetInfo(items.Large, 3, 3, "LargeEraser");
                    Verify.IsTrue(items.Small.IsChecked, "The fallback selection should be kept.");
                    Verify.IsFalse(items.Stroke.IsChecked, "The stroke eraser should not be selected.");
                    Verify.AreNotEqual(FocusState.Unfocused, items.Small.FocusState,
                        "Opening the eraser flyout should move focus to the selected small precision eraser.");
                });
            }
            finally
            {
                HideFlyoutThroughAutomation(scenario.ExpandCollapse, scenario.Flyout, "The eraser flyout (cleanup)");
            }
        }

        // An app may wrap or omit the eraser flyout items. The eraser must keep working: it opens and
        // closes without throwing, leaves the app's content alone, finds a mode item nested in a wrapper,
        // skips names that are missing or not controls, and still applies its visibility rules to the
        // wrapped item.
        [TestMethod]
        public void VerifyEraserFlyoutToleratesAppReplacedContent()
        {
            var scenario = CreateActiveEraserScenario();
            if (scenario == null)
            {
                return;
            }

            StackPanel appContent = null;
            TextBlock appLabel = null;
            InkToolbarFlyoutItem wrappedLarge = null;
            RunOnUIThread.Execute(() =>
            {
                appLabel = new TextBlock { Name = "StrokeEraser", Text = "App label" };
                wrappedLarge = new InkToolbarFlyoutItem { Name = "LargeEraser", Kind = InkToolbarFlyoutItemKind.RadioCheck, Content = "Large" };
                appContent = new StackPanel();
                appContent.Children.Add(appLabel);
                appContent.Children.Add(new Border { Child = wrappedLarge });
                scenario.Flyout.Content = appContent;
            });

            try
            {
                if (!ShowFlyoutThroughAutomation(scenario.ExpandCollapse, scenario.Flyout, "The eraser flyout with app content"))
                {
                    return;
                }

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(ExpandCollapseState.Expanded, scenario.ExpandCollapse.ExpandCollapseState, "The eraser should report its open flyout.");
                    Verify.AreEqual(appContent, scenario.Flyout.Content, "The eraser should keep the app's flyout content.");
                    Verify.AreEqual(Visibility.Visible, appLabel.Visibility, "A non-control element that reuses an item name should be left alone.");
                    Verify.AreEqual("App label", appLabel.Text, "The app's label text should be left alone.");
                    Verify.AreEqual(Visibility.Collapsed, wrappedLarge.Visibility, "The wrapped precision eraser follows the eraser's visibility rules (hidden by default).");
                    Verify.IsFalse(wrappedLarge.IsChecked, "The wrapped precision eraser should not be selected yet.");
                    Verify.AreEqual(scenario.Eraser, scenario.Toolbar.ActiveTool, "The eraser should stay the active tool.");

                    // The wrapped item is wired up like a built-in one: choosing it enables the precision erasers.
                    wrappedLarge.IsChecked = true;
                    Verify.IsTrue(wrappedLarge.IsChecked, "The wrapped precision eraser should accept the selection.");
                });

                if (!HideFlyoutThroughAutomation(scenario.ExpandCollapse, scenario.Flyout, "The eraser flyout with app content")
                    || !ShowFlyoutThroughAutomation(scenario.ExpandCollapse, scenario.Flyout, "The eraser flyout with app content (reopen)"))
                {
                    return;
                }

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(Visibility.Visible, wrappedLarge.Visibility, "Once chosen, the wrapped precision eraser should be shown.");
                    Verify.IsTrue(wrappedLarge.IsChecked, "The wrapped precision eraser should stay selected.");
                    Verify.AreEqual(Visibility.Visible, appLabel.Visibility, "The app's label should still be left alone.");
                    Verify.AreEqual(appContent, scenario.Flyout.Content, "The eraser should still keep the app's flyout content.");
                });
            }
            finally
            {
                HideFlyoutThroughAutomation(scenario.ExpandCollapse, scenario.Flyout, "The eraser flyout with app content (cleanup)");
            }
        }

        // An eraser mode item must be an InkToolbarFlyoutItem. If the app gives a plain Button a mode
        // item's name, opening the eraser flyout fails at the caller and the flyout stays closed. Once the
        // app restores valid content, the flyout opens and wires up the real mode items again.
        [TestMethod]
        public void VerifyEraserFlyoutRejectsModeNameOnPlainButton()
        {
            const int E_UNEXPECTED = unchecked((int)0x8000FFFF);

            var scenario = CreateActiveEraserScenario();
            if (scenario == null)
            {
                return;
            }

            object builtInContent = null;
            StackPanel appContent = null;
            Button appButton = null;
            Exception expandError = null;
            int openedCount = 0;
            EventHandler<object> openedHandler = (s, e) => Interlocked.Increment(ref openedCount);
            RunOnUIThread.Execute(() =>
            {
                builtInContent = scenario.Flyout.Content;
                appButton = new Button { Name = "StrokeEraser", Content = "App button" };
                appContent = new StackPanel();
                appContent.Children.Add(appButton);
                scenario.Flyout.Content = appContent;
                scenario.Flyout.Opened += openedHandler;
                expandError = CaptureException(() => scenario.ExpandCollapse.Expand());
            });

            try
            {
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsNotNull(builtInContent, "The templated eraser should have built its flyout content.");
                    Verify.IsNotNull(expandError, "Opening the eraser flyout with a plain Button as a mode item should fail.");
                    if (expandError != null)
                    {
                        Verify.IsFalse(expandError is NullReferenceException, "The failure should not be an accidental NullReferenceException.");
                        Verify.AreEqual(E_UNEXPECTED, expandError.HResult, "The eraser should reject the mode item with E_UNEXPECTED.");
                    }
                    Verify.IsFalse(scenario.Flyout.IsOpen, "The eraser flyout should stay closed after the failure.");
                    Verify.AreEqual(0, Volatile.Read(ref openedCount), "The eraser flyout should not raise Opened after the failure.");
                    Verify.AreEqual(ExpandCollapseState.Collapsed, scenario.ExpandCollapse.ExpandCollapseState, "The eraser should not report an open flyout.");
                    Verify.AreEqual(appContent, scenario.Flyout.Content, "The eraser should keep the app's flyout content.");
                    Verify.AreEqual(appButton, appContent.Children.Count > 0 ? appContent.Children[0] : null, "The app's button should be left in place.");
                    Verify.AreEqual(scenario.Eraser, scenario.Toolbar.ActiveTool, "The eraser should stay the active tool.");

                    scenario.Flyout.Content = builtInContent as UIElement;
                });
                if (builtInContent == null)
                {
                    return;
                }

                if (!ShowFlyoutThroughAutomation(scenario.ExpandCollapse, scenario.Flyout, "The eraser flyout with its built-in content restored"))
                {
                    return;
                }

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(ExpandCollapseState.Expanded, scenario.ExpandCollapse.ExpandCollapseState, "The eraser should report its open flyout.");
                    var items = GetEraserItems(scenario.Flyout);
                    if (items == null)
                    {
                        return;
                    }
                    // The built-in items are created visible; the eraser hides the modes when it configures them.
                    VerifyEraserModesHidden(items, "After the built-in content is restored");
                    Verify.AreEqual(Visibility.Visible, items.ClearAll.Visibility, "Clear all should be shown in the restored flyout.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => scenario.Flyout.Opened -= openedHandler);
                HideFlyoutThroughAutomation(scenario.ExpandCollapse, scenario.Flyout, "The eraser flyout with its built-in content restored (cleanup)");
            }
        }

        // ------------------------------------------------------------------------------------------
        // Stencil (measuring tools) button
        // ------------------------------------------------------------------------------------------

        // The Is<Stencil>ItemVisible properties win over SelectedStencil when the template is applied: a
        // hidden selected stencil is replaced by the visible one, and a visible selected protractor is kept.
        [TestMethod]
        public void VerifyStencilTemplateResolvesHiddenSelectedStencil()
        {
            RunOnUIThread.Execute(() =>
            {
                // Ruler selected (default) but hidden: the protractor is selected instead.
                var rulerHidden = CreateTemplatedStencil(b => b.IsRulerItemVisible = false);
                VerifyTemplatedStencil(rulerHidden, "Ruler hidden before templating",
                    InkToolbarStencilKind.Protractor, ProtractorGlyph, "Protractor", rulerVisible: false, protractorVisible: true);
                Verify.IsFalse(rulerHidden.IsRulerItemVisible, "Templating should not re-show the hidden ruler.");

                // Protractor selected and visible: kept.
                var protractorSelected = CreateTemplatedStencil(b => b.SelectedStencil = InkToolbarStencilKind.Protractor);
                VerifyTemplatedStencil(protractorSelected, "Protractor selected before templating",
                    InkToolbarStencilKind.Protractor, ProtractorGlyph, "Protractor", rulerVisible: true, protractorVisible: true);

                // Protractor selected but then hidden: the ruler is selected instead.
                var protractorHidden = CreateTemplatedStencil(b =>
                {
                    b.SelectedStencil = InkToolbarStencilKind.Protractor;
                    b.IsProtractorItemVisible = false;
                });
                VerifyTemplatedStencil(protractorHidden, "Protractor hidden before templating",
                    InkToolbarStencilKind.Ruler, RulerGlyph, "Ruler", rulerVisible: true, protractorVisible: false);
                Verify.IsFalse(protractorHidden.IsProtractorItemVisible, "Templating should not re-show the hidden protractor.");

                Content = null;
            });
        }

        // A stencil button cannot be templated with no stencil to show, or with an out-of-range
        // SelectedStencil; applying the template fails at the caller. The same template applies cleanly to
        // a valid stencil button, so the failures come from the invalid configuration.
        [TestMethod]
        public void VerifyStencilTemplateRejectsInvalidConfiguration()
        {
            ControlTemplate template = null;
            RunOnUIThread.Execute(() =>
            {
                var realized = new InkToolbarStencilButton();
                Content = realized;
                Content.UpdateLayout();
                template = realized.Template;
                Content = null;
                Verify.IsNotNull(template, "A realized stencil button should expose its control template.");
            });
            if (template == null)
            {
                return;
            }

            RunOnUIThread.Execute(() =>
            {
                var valid = new InkToolbarStencilButton { Template = template };
                var validError = CaptureException(() => valid.ApplyTemplate());
                Verify.IsNull(validError, "The same template should apply to a valid stencil button.");
                if (validError != null)
                {
                    return;
                }

                var neither = new InkToolbarStencilButton { IsRulerItemVisible = false, IsProtractorItemVisible = false, Template = template };
                var noStencilError = CaptureException(() => neither.ApplyTemplate());
                Verify.IsNotNull(noStencilError, "Templating a stencil button with neither stencil visible should fail.");
                Verify.IsFalse(noStencilError is NullReferenceException, "The failure should not be an accidental NullReferenceException.");
                Verify.AreEqual(InkToolbarStencilKind.Ruler, neither.SelectedStencil, "A failed template should not select another stencil.");
                Verify.IsFalse(neither.IsRulerItemVisible || neither.IsProtractorItemVisible, "A failed template should not re-show a hidden stencil.");

                var invalid = new InkToolbarStencilButton { Template = template };
                invalid.SelectedStencil = (InkToolbarStencilKind)7;
                Verify.AreEqual(7, (int)invalid.SelectedStencil, "SelectedStencil should store the out-of-range value.");
                var invalidKindError = CaptureException(() => invalid.ApplyTemplate());
                Verify.IsNotNull(invalidKindError, "Templating with an out-of-range SelectedStencil should fail.");
                Verify.IsFalse(invalidKindError is NullReferenceException, "The failure should not be an accidental NullReferenceException.");
                Verify.AreEqual(7, (int)invalid.SelectedStencil, "A failed template should not replace the out-of-range SelectedStencil.");
            });
        }

        // Selecting the ruler while the toolbar shows the protractor hides the protractor and makes the
        // ruler the selected (and visible in the dropdown) stencil with its icon and name.
        [TestMethod]
        public void VerifyStencilSelectionChangeHidesShownProtractor()
        {
            InkToolbar toolbar = CreateLoadedToolbar(withCanvas: true);
            if (toolbar == null)
            {
                return;
            }

            RunOnUIThread.Execute(() =>
            {
                var stencil = toolbar.GetMenuButton(InkToolbarMenuKind.Stencil) as InkToolbarStencilButton;
                Verify.IsNotNull(stencil, "The default toolbar should have a stencil button.");
                if (stencil == null)
                {
                    return;
                }

                try
                {
                    stencil.SelectedStencil = InkToolbarStencilKind.Protractor;
                    toolbar.IsStencilButtonChecked = true;
                    var protractor = stencil.Protractor;
                    Verify.IsNotNull(protractor, "Showing the protractor should fill InkToolbarStencilButton.Protractor.");
                    if (protractor == null)
                    {
                        return;
                    }
                    Verify.IsTrue(protractor.IsVisible, "The protractor should be shown.");
                    var flyout = FlyoutBase.GetAttachedFlyout(stencil) as Flyout;
                    var protractorItem = flyout == null ? null : FindByName(flyout.Content, "StencilProtractor") as InkToolbarFlyoutItem;
                    Verify.IsNotNull(protractorItem, "The stencil dropdown should contain the protractor item.");
                    if (protractorItem == null)
                    {
                        return;
                    }
                    Verify.IsTrue(protractorItem.IsChecked, "The shown protractor should be checked in the dropdown.");

                    stencil.SelectedStencil = InkToolbarStencilKind.Ruler;

                    Verify.IsFalse(protractor.IsVisible, "Selecting another stencil should hide the shown protractor.");
                    Verify.IsFalse(protractorItem.IsChecked, "The hidden protractor should be unchecked in the dropdown.");
                    Verify.AreEqual(InkToolbarStencilKind.Ruler, stencil.SelectedStencil, "The ruler should be the selected stencil.");
                    Verify.IsTrue(stencil.IsRulerItemVisible, "The selected ruler should be offered in the dropdown.");
                    Verify.AreEqual(RulerGlyph, GetGlyph(stencil, "Content"), "The button should show the ruler icon.");
                    Verify.AreEqual(RulerGlyph, GetGlyph(stencil, "CheckedContent"), "The checked content should show the ruler icon.");
                    Verify.AreEqual("Ruler", ToolTipService.GetToolTip(stencil) as string, "The tooltip should name the ruler.");
                    Verify.AreEqual("Ruler", AutomationProperties.GetName(stencil), "The automation name should name the ruler.");

                    // PC1 evidence only (not asserted): nothing is selected any more, but the button cannot uncheck
                    // itself through its self try_as.
                    Log.Comment(Inv("PRODUCT CONCERN PC1 evidence: stencil IsChecked={0}, IsStencilButtonChecked={1} after the shown protractor was deselected.", stencil.IsChecked, toolbar.IsStencilButtonChecked));
                }
                finally
                {
                    toolbar.IsStencilButtonChecked = false;
                    Content = null;
                }
            });
            IdleSynchronizer.Wait();
        }

        // Changing SelectedStencil on a stencil button whose template (and dropdown) does not exist yet
        // still hides the stencil it exposes.
        [TestMethod]
        public void VerifyStencilSelectionChangeBeforeTemplateHidesStencil()
        {
            InkToolbar toolbar = CreateLoadedToolbar(withCanvas: true);
            if (toolbar == null)
            {
                return;
            }

            RunOnUIThread.Execute(() =>
            {
                var stencil = toolbar.GetMenuButton(InkToolbarMenuKind.Stencil) as InkToolbarStencilButton;
                Verify.IsNotNull(stencil, "The default toolbar should have a stencil button.");
                if (stencil == null)
                {
                    return;
                }

                try
                {
                    stencil.SelectedStencil = InkToolbarStencilKind.Ruler;
                    toolbar.IsStencilButtonChecked = true;
                    var ruler = stencil.Ruler;
                    Verify.IsNotNull(ruler, "Showing the ruler should fill InkToolbarStencilButton.Ruler.");
                    if (ruler == null)
                    {
                        return;
                    }
                    Verify.IsTrue(ruler.IsVisible, "The ruler should be shown.");

                    var detached = new InkToolbarStencilButton();
                    detached.SetValue(InkToolbarStencilButton.RulerProperty, ruler);
                    Verify.AreEqual(ruler, detached.Ruler, "The detached stencil button should expose the ruler.");
                    Verify.IsNull(FlyoutBase.GetAttachedFlyout(detached) is Flyout f ? f.Content : null,
                        "The detached stencil button has no dropdown content before templating.");

                    detached.SelectedStencil = InkToolbarStencilKind.Protractor;

                    Verify.IsFalse(ruler.IsVisible, "Selecting the protractor should hide the exposed ruler.");
                    Verify.AreEqual(InkToolbarStencilKind.Protractor, detached.SelectedStencil, "The protractor should be selected.");
                    Verify.IsTrue(detached.IsProtractorItemVisible, "The selected protractor should be offered.");
                    Verify.AreEqual(ruler, detached.Ruler, "Hiding the ruler should not clear the exposed object.");
                }
                finally
                {
                    toolbar.IsStencilButtonChecked = false;
                    Content = null;
                }
            });
            IdleSynchronizer.Wait();
        }

        // An out-of-range SelectedStencil is stored but ignored: the icon and tooltip keep showing the last
        // valid stencil and visibility changes still work. The first valid selection after it is only logged
        // (the product returns early when the old value is out of range, PC4); later valid selections update
        // the icon and tooltip again.
        [TestMethod]
        public void VerifyStencilOutOfRangeSelectedStencilIsIgnored()
        {
            RunOnUIThread.Execute(() =>
            {
                var stencil = CreateTemplatedStencil(b => { });
                Verify.AreEqual(RulerGlyph, GetGlyph(stencil, "Content"), "The default stencil button should show the ruler icon.");
                Verify.AreEqual("Ruler", ToolTipService.GetToolTip(stencil) as string, "The default tooltip should name the ruler.");
                var flyout = FlyoutBase.GetAttachedFlyout(stencil) as Flyout;
                var protractorItem = flyout == null ? null : FindByName(flyout.Content, "StencilProtractor") as InkToolbarFlyoutItem;
                Verify.IsNotNull(protractorItem, "The dropdown should contain the protractor item.");
                if (protractorItem == null)
                {
                    return;
                }

                stencil.SelectedStencil = (InkToolbarStencilKind)7;
                Verify.AreEqual(7, (int)stencil.SelectedStencil, "SelectedStencil should store the out-of-range value.");
                Verify.AreEqual(RulerGlyph, GetGlyph(stencil, "Content"), "An out-of-range stencil should not change the icon.");
                Verify.AreEqual("Ruler", ToolTipService.GetToolTip(stencil) as string, "An out-of-range stencil should not change the tooltip.");
                Verify.IsTrue(stencil.IsRulerItemVisible && stencil.IsProtractorItemVisible, "An out-of-range stencil should not change item visibility.");

                stencil.IsProtractorItemVisible = false;
                Verify.AreEqual(Visibility.Collapsed, protractorItem.Visibility, "Hiding the protractor should still update the dropdown.");
                Verify.AreEqual("Ruler", ToolTipService.GetToolTip(stencil) as string,
                    "Without a valid stencil name the tooltip should keep its last value, not become empty.");
                stencil.IsProtractorItemVisible = true;
                Verify.AreEqual(Visibility.Visible, protractorItem.Visibility, "Showing the protractor should update the dropdown.");

                stencil.SelectedStencil = InkToolbarStencilKind.Protractor;
                Verify.AreEqual(InkToolbarStencilKind.Protractor, stencil.SelectedStencil, "Leaving the out-of-range value should be accepted.");
                // PRODUCT CONCERN PC4 (logged, not asserted): OnSelectedStencilChanged returns early when the old
                // value is out of range (InkToolbarStencilButton.cpp:287-288), so this selection may not update
                // the icon, tooltip or automation name.
                Log.Comment(Inv("PC4 evidence after leaving the out-of-range value: Content={0}, CheckedContent={1}, ToolTip={2}, Name={3}",
                    GlyphCode(GetGlyph(stencil, "Content")), GlyphCode(GetGlyph(stencil, "CheckedContent")),
                    ToolTipService.GetToolTip(stencil) as string, AutomationProperties.GetName(stencil)));

                stencil.SelectedStencil = InkToolbarStencilKind.Ruler;
                Verify.AreEqual(RulerGlyph, GetGlyph(stencil, "Content"), "A valid selection should show the ruler icon.");
                Verify.AreEqual("Ruler", ToolTipService.GetToolTip(stencil) as string, "A valid selection should name the ruler.");

                stencil.SelectedStencil = InkToolbarStencilKind.Protractor;
                Verify.AreEqual(ProtractorGlyph, GetGlyph(stencil, "Content"), "A valid selection should show the protractor icon.");
                Verify.AreEqual("Protractor", ToolTipService.GetToolTip(stencil) as string, "A valid selection should name the protractor.");

                Content = null;
            });
        }

        // A stencil button used outside an InkToolbar opens and closes its own dropdown through UIA
        // ExpandCollapse, and UIA Toggle (which needs a toolbar) leaves it unchanged.
        [TestMethod]
        public void VerifyStandaloneStencilButtonPeerOpensClosesOwnFlyout()
        {
            InkToolbarStencilButton stencil = null;
            IExpandCollapseProvider expandCollapse = null;
            IToggleProvider toggle = null;
            Flyout flyout = null;
            RunOnUIThread.Execute(() =>
            {
                stencil = CreateTemplatedStencil(b => { });
                var peer = FrameworkElementAutomationPeer.CreatePeerForElement(stencil);
                expandCollapse = peer?.GetPattern(PatternInterface.ExpandCollapse) as IExpandCollapseProvider;
                toggle = peer?.GetPattern(PatternInterface.Toggle) as IToggleProvider;
                flyout = FlyoutBase.GetAttachedFlyout(stencil) as Flyout;
                Verify.IsNotNull(expandCollapse, "A stand-alone stencil button with two stencils should expose ExpandCollapse.");
                Verify.IsNotNull(toggle, "A stand-alone stencil button should expose Toggle.");
                Verify.IsNotNull(flyout, "A stand-alone stencil button should have a dropdown.");
            });
            if (expandCollapse == null || toggle == null || flyout == null)
            {
                return;
            }

            try
            {
                if (!ShowFlyoutThroughAutomation(expandCollapse, flyout, "The stand-alone stencil dropdown"))
                {
                    return;
                }

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(flyout.IsOpen, "UIA Expand should open the stand-alone stencil dropdown.");
                    var ruler = FindByName(flyout.Content, "StencilRuler") as InkToolbarFlyoutItem;
                    var protractor = FindByName(flyout.Content, "StencilProtractor") as InkToolbarFlyoutItem;
                    Verify.IsNotNull(ruler, "The open dropdown should list the ruler.");
                    Verify.IsNotNull(protractor, "The open dropdown should list the protractor.");
                    if (ruler != null && protractor != null)
                    {
                        Verify.AreEqual(Visibility.Visible, ruler.Visibility, "The ruler item should be shown.");
                        Verify.AreEqual(Visibility.Visible, protractor.Visibility, "The protractor item should be shown.");
                    }

                    // PC3 evidence only: without a toolbar the peer cannot track its open dropdown.
                    Log.Comment(Inv("Stand-alone stencil ExpandCollapseState while open: {0}", expandCollapse.ExpandCollapseState));
                });

                if (!HideFlyoutThroughAutomation(expandCollapse, flyout, "The stand-alone stencil dropdown"))
                {
                    return;
                }

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsFalse(flyout.IsOpen, "UIA Collapse should close the stand-alone stencil dropdown.");

                    var checkedBefore = stencil.IsChecked;
                    var stateBefore = toggle.ToggleState;
                    var error = CaptureException(() => toggle.Toggle());
                    Verify.IsNull(error, "UIA Toggle without a toolbar should not throw.");
                    Verify.AreEqual(checkedBefore, stencil.IsChecked, "UIA Toggle without a toolbar should not change IsChecked.");
                    Verify.AreEqual(stateBefore, toggle.ToggleState, "UIA Toggle without a toolbar should not change ToggleState.");
                    Verify.IsFalse(flyout.IsOpen, "UIA Toggle should not open the dropdown.");
                });
            }
            finally
            {
                HideFlyoutThroughAutomation(expandCollapse, flyout, "The stand-alone stencil dropdown (cleanup)");
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        // The measuring-tools peer reports an indeterminate check state, rejects UIA Toggle while the
        // button is disabled (UIA_E_ELEMENTNOTENABLED) without changing the toolbar, and defers patterns it
        // does not implement to the base peer.
        [TestMethod]
        public void VerifyMenuButtonPeerIndeterminateDisabledAndUnsupportedPatterns()
        {
            InkToolbar toolbar = CreateLoadedToolbar(withCanvas: false);
            if (toolbar == null)
            {
                return;
            }

            RunOnUIThread.Execute(() =>
            {
                var stencil = toolbar.GetMenuButton(InkToolbarMenuKind.Stencil) as InkToolbarStencilButton;
                Verify.IsNotNull(stencil, "The default toolbar should have a stencil button.");
                if (stencil == null)
                {
                    return;
                }

                var peer = FrameworkElementAutomationPeer.CreatePeerForElement(stencil);
                var toggle = peer?.GetPattern(PatternInterface.Toggle) as IToggleProvider;
                Verify.IsNotNull(toggle, "The stencil button should expose Toggle.");
                if (toggle == null)
                {
                    return;
                }

                try
                {
                    stencil.IsChecked = null;
                    Verify.AreEqual(ToggleState.Indeterminate, toggle.ToggleState, "A null IsChecked should be reported as Indeterminate.");
                    stencil.IsChecked = false;
                    Verify.AreEqual(ToggleState.Off, toggle.ToggleState, "An unchecked stencil button should report Off.");

                    stencil.IsEnabled = false;
                    var error = CaptureException(() => toggle.Toggle());
                    Verify.IsNotNull(error, "UIA Toggle on a disabled stencil button should fail.");
                    if (error != null)
                    {
                        Verify.AreEqual(UIA_E_ELEMENTNOTENABLED, error.HResult, "The failure should be UIA_E_ELEMENTNOTENABLED.");
                    }
                    Verify.AreEqual<bool?>(false, stencil.IsChecked, "A rejected Toggle should not check the stencil button.");
                    Verify.IsFalse(toolbar.IsStencilButtonChecked, "A rejected Toggle should not show a stencil.");
                    Verify.AreEqual(ToggleState.Off, toggle.ToggleState, "A rejected Toggle should leave the state Off.");

                    Verify.IsNull(peer.GetPattern(PatternInterface.Value), "The stencil button should not expose Value.");
                    Verify.IsNull(peer.GetPattern(PatternInterface.Scroll), "The stencil button should not expose Scroll.");
                    Verify.IsNull(peer.GetPattern(PatternInterface.RangeValue), "The stencil button should not expose RangeValue.");
                    Verify.IsNotNull(peer.GetPattern(PatternInterface.Toggle), "The stencil button should still expose Toggle.");
                }
                finally
                {
                    stencil.IsEnabled = true;
                    Content = null;
                }
            });
        }

        // An out-of-range ButtonFlyoutPlacement falls back to the bottom flyout-direction visual state on
        // the menu (stencil) button, like Auto/Bottom.
        [TestMethod]
        public void VerifyInvalidFlyoutPlacementFallsBackToBottomDirection()
        {
            InkToolbar toolbar = CreateLoadedToolbar(withCanvas: false);
            if (toolbar == null)
            {
                return;
            }

            RunOnUIThread.Execute(() =>
            {
                var stencil = toolbar.GetMenuButton(InkToolbarMenuKind.Stencil) as InkToolbarStencilButton;
                Verify.IsNotNull(stencil, "The default toolbar should have a stencil button.");
                if (stencil == null)
                {
                    return;
                }

                var directionGroup = GetVisualStateGroup(stencil, "ButtonFlyoutDirectionStates");
                Verify.IsNotNull(directionGroup, "The stencil button template should have ButtonFlyoutDirectionStates.");
                if (directionGroup == null)
                {
                    return;
                }

                try
                {
                    toolbar.ButtonFlyoutPlacement = InkToolbarButtonFlyoutPlacement.Top;
                    Verify.AreEqual("TopDirection", directionGroup.CurrentState?.Name, "Top placement should use TopDirection.");

                    toolbar.ButtonFlyoutPlacement = (InkToolbarButtonFlyoutPlacement)99;
                    Verify.AreEqual(99, (int)toolbar.ButtonFlyoutPlacement, "The out-of-range placement should be stored.");
                    Verify.AreEqual("BottomDirection", directionGroup.CurrentState?.Name, "An out-of-range placement should fall back to BottomDirection.");

                    toolbar.ButtonFlyoutPlacement = InkToolbarButtonFlyoutPlacement.Left;
                    Verify.AreEqual("LeftDirection", directionGroup.CurrentState?.Name, "A valid placement afterwards should apply normally.");
                }
                finally
                {
                    toolbar.ButtonFlyoutPlacement = InkToolbarButtonFlyoutPlacement.Auto;
                    Content = null;
                }
            });
        }

        // ------------------------------------------------------------------------------------------
        // Pen button palette selection
        // ------------------------------------------------------------------------------------------

        // A negative SelectedBrushIndex is stored but does not change the selected brush, its help text or
        // the toolbar's drawing attributes; a valid index afterwards applies normally.
        [TestMethod]
        public void VerifyNegativeSelectedBrushIndexKeepsSelectedBrush()
        {
            InkToolbar toolbar = CreateLoadedToolbar(withCanvas: true);
            if (toolbar == null)
            {
                return;
            }

            RunOnUIThread.Execute(() =>
            {
                var pen = toolbar.GetToolButton(InkToolbarTool.BallpointPen) as InkToolbarPenButton;
                Verify.IsNotNull(pen, "The default toolbar should have a ballpoint pen.");
                if (pen == null || pen.Palette == null || pen.Palette.Count < 3)
                {
                    Verify.IsTrue(pen?.Palette?.Count >= 3, "The default pen palette should have at least three colors.");
                    return;
                }

                try
                {
                    toolbar.ActiveTool = pen;
                    pen.SelectedBrushIndex = 2;
                    var selected = pen.SelectedBrush;
                    Verify.AreEqual(pen.Palette[2], selected, "Index 2 should select the third palette brush.");
                    var selectedColor = ((SolidColorBrush)selected).Color;
                    var helpText = AutomationProperties.GetHelpText(pen);
                    Verify.IsNotNull(toolbar.InkDrawingAttributes, "The active pen should produce drawing attributes.");
                    if (toolbar.InkDrawingAttributes == null)
                    {
                        return;
                    }
                    Verify.AreEqual(selectedColor, toolbar.InkDrawingAttributes.Color, "The drawing color should follow the selected brush.");

                    pen.SelectedBrushIndex = -1;

                    Verify.AreEqual(-1, pen.SelectedBrushIndex, "SelectedBrushIndex should store -1.");
                    Verify.AreEqual(selected, pen.SelectedBrush, "A negative index should keep the selected brush.");
                    Verify.AreEqual(helpText, AutomationProperties.GetHelpText(pen), "A negative index should keep the color help text.");
                    Verify.AreEqual(selectedColor, toolbar.InkDrawingAttributes.Color, "A negative index should keep the drawing color.");
                    Verify.AreEqual(pen, toolbar.ActiveTool, "The pen should stay active.");

                    pen.SelectedBrushIndex = 0;
                    Verify.AreEqual(pen.Palette[0], pen.SelectedBrush, "A valid index afterwards should select that brush.");
                    Verify.AreEqual(((SolidColorBrush)pen.Palette[0]).Color, toolbar.InkDrawingAttributes.Color,
                        "The drawing color should follow the new selection.");
                }
                finally
                {
                    Content = null;
                }
            });
        }

        // With Windows high contrast on, the pen's color flyout offers a high-contrast palette chosen by the
        // target InkPresenter's HighContrastAdjustment: original colors (plus the system text color),
        // only the system text color, or the original colors with at least 7:1 contrast against the system
        // background (plus the system text color). The OS setting is restored afterwards.
        [TestMethod]
        public void VerifyPenHighContrastPaletteFollowsHighContrastAdjustment()
        {
            bool initialHighContrast = new AccessibilitySettings().HighContrast;
            Log.Comment(Inv("OS high contrast before the test: {0}", initialHighContrast));
            bool turnedOn = false;
            try
            {
                if (!initialHighContrast)
                {
                    int error;
                    bool set = SystemHighContrast.TrySet(true, out error);
                    Verify.IsTrue(set, Inv("SystemParametersInfo(SPI_SETHIGHCONTRAST, on) should succeed (error {0}).", error));
                    if (!set)
                    {
                        return;
                    }
                    turnedOn = true;
                    bool on = SystemHighContrast.WaitForState(true, TimeSpan.FromSeconds(60));
                    Verify.IsTrue(on, "AccessibilitySettings.HighContrast should report high contrast within 60 seconds.");
                    if (!on)
                    {
                        return;
                    }
                }
                IdleSynchronizer.Wait();

                RunHighContrastPaletteChecks();
            }
            finally
            {
                if (turnedOn)
                {
                    int error;
                    bool reset = SystemHighContrast.TrySet(false, out error);
                    bool off = SystemHighContrast.WaitForState(false, TimeSpan.FromSeconds(60));
                    Verify.IsTrue(reset && off, Inv("The OS high contrast setting should be restored to off (set={0}, error {1}, off={2}).", reset, error, off));
                    IdleSynchronizer.Wait();
                }
                Log.Comment(Inv("OS high contrast after the test: {0} (initially {1}).", new AccessibilitySettings().HighContrast, initialHighContrast));
            }
        }

        private void RunHighContrastPaletteChecks()
        {
            InkToolbar toolbar = CreateLoadedToolbar(withCanvas: true);
            if (toolbar == null)
            {
                return;
            }

            var originalColors = new[]
            {
                Colors.White,
                Colors.Black,
                ColorHelper.FromArgb(255, 255, 255, 0),
                ColorHelper.FromArgb(255, 0, 0, 128),
                ColorHelper.FromArgb(255, 128, 128, 128),
                // Red-dominant colors near the 7:1 threshold against a dark high-contrast background, so the
                // keep/drop decision depends on the red luminance weight.
                ColorHelper.FromArgb(255, 255, 140, 140),
                ColorHelper.FromArgb(255, 255, 128, 128),
            };

            InkToolbarPenButton pen = null;
            InkCanvas canvas = null;
            Flyout flyout = null;
            IExpandCollapseProvider expandCollapse = null;
            RunOnUIThread.Execute(() =>
            {
                pen = toolbar.GetToolButton(InkToolbarTool.BallpointPen) as InkToolbarPenButton;
                canvas = toolbar.TargetInkCanvas;
                Verify.IsNotNull(pen, "The default toolbar should have a ballpoint pen.");
                Verify.IsNotNull(canvas?.InkPresenter, "The target canvas should have an InkPresenter.");
                if (pen == null || canvas?.InkPresenter == null)
                {
                    return;
                }

                pen.Palette = originalColors.Select(c => (Brush)new SolidColorBrush(c)).ToList();
                pen.SelectedBrushIndex = 1;
                toolbar.ActiveTool = pen;
                flyout = FlyoutBase.GetAttachedFlyout(pen) as Flyout;
                expandCollapse = FrameworkElementAutomationPeer.CreatePeerForElement(pen)?.GetPattern(PatternInterface.ExpandCollapse) as IExpandCollapseProvider;
                Verify.IsNotNull(flyout, "The pen should have a configuration flyout.");
                Verify.IsNotNull(expandCollapse, "The pen should expose ExpandCollapse.");
            });
            if (pen == null || canvas == null || flyout == null || expandCollapse == null)
            {
                return;
            }

            try
            {
                foreach (var adjustment in new[]
                {
                    InkHighContrastAdjustment.UseOriginalColors,
                    InkHighContrastAdjustment.UseSystemColors,
                    InkHighContrastAdjustment.UseSystemColorsWhenNecessary,
                })
                {
                    RunOnUIThread.Execute(() =>
                    {
                        canvas.InkPresenter.HighContrastAdjustment = adjustment;
                        Verify.AreEqual(adjustment, canvas.InkPresenter.HighContrastAdjustment, "The presenter should store the adjustment.");
                    });

                    if (!ShowFlyoutThroughAutomation(expandCollapse, flyout, Inv("The pen flyout ({0})", adjustment)))
                    {
                        return;
                    }

                    bool verified = false;
                    RunOnUIThread.Execute(() =>
                    {
                        var configuration = flyout.Content as InkToolbarPenConfigurationControl;
                        var palette = configuration == null ? null : FindByName(configuration, "PenColorPalette") as ItemsControl;
                        Verify.IsNotNull(palette, "The pen flyout should contain the color palette.");
                        if (palette == null)
                        {
                            return;
                        }

                        var settings = new UISettings();
                        var systemText = settings.UIElementColor(UIElementType.WindowText);
                        var background = settings.UIElementColor(UIElementType.Background);
                        var expected = ExpectedHighContrastPalette(originalColors, adjustment, systemText, background);
                        Log.Comment(Inv("{0}: WCAG contrast against Background: {1}", adjustment,
                            string.Join(", ", originalColors.Select(c => FormatColor(c) + "=" + WcagContrastRatio(c, background).ToString("F2", CultureInfo.InvariantCulture)))));
                        var actual = palette.Items.Select(item => (item as SolidColorBrush)?.Color).ToList();
                        Log.Comment(Inv("{0}: WindowText={1}, Background={2}, expected=[{3}], actual=[{4}]", adjustment, FormatColor(systemText), FormatColor(background), string.Join(", ", expected.Select(FormatColor)), string.Join(", ", actual.Select(c => c.HasValue ? FormatColor(c.Value) : "non-solid"))));

                        Verify.AreEqual(expected.Length, actual.Count, Inv("{0}: the high-contrast palette should have the expected number of colors.", adjustment));
                        for (int i = 0; i < Math.Min(expected.Length, actual.Count); i++)
                        {
                            Verify.AreEqual<WinColor?>(expected[i], actual[i], Inv("{0}: high-contrast palette entry {1}.", adjustment, i));
                        }
                        Verify.IsTrue(actual.Contains(systemText),
                            Inv("{0}: the system text color should always be offered.", adjustment));

                        if (adjustment == InkHighContrastAdjustment.UseSystemColors)
                        {
                            pen.SelectedBrushIndex = 0;
                            Verify.AreEqual<WinColor?>(systemText, (pen.SelectedBrush as SolidColorBrush)?.Color,
                                "In high contrast the selected brush should come from the high-contrast palette.");
                        }
                        verified = true;
                    });

                    if (!HideFlyoutThroughAutomation(expandCollapse, flyout, Inv("The pen flyout ({0})", adjustment)) || !verified)
                    {
                        return;
                    }
                }
            }
            finally
            {
                HideFlyoutThroughAutomation(expandCollapse, flyout, "The pen flyout (cleanup)");
                RunOnUIThread.Execute(() => Content = null);
                IdleSynchronizer.Wait();
            }
        }

        // Expected high-contrast palette from the documented contract: originals kept per the adjustment
        // (all / none / WCAG contrast >= 7:1 against the system background), then the system text color
        // appended unless an identical color is already kept.
        private static WinColor[] ExpectedHighContrastPalette(
            IEnumerable<WinColor> originals, InkHighContrastAdjustment adjustment, WinColor systemText, WinColor background)
        {
            var kept = originals.Where(c =>
                adjustment == InkHighContrastAdjustment.UseOriginalColors ? true :
                adjustment == InkHighContrastAdjustment.UseSystemColors ? false :
                WcagContrastRatio(c, background) >= 7.0).ToList();
            if (!kept.Contains(systemText))
            {
                kept.Add(systemText);
            }
            return kept.ToArray();
        }

        // WCAG 2.x relative luminance and contrast ratio.
        private static double WcagContrastRatio(WinColor a, WinColor b)
        {
            double la = WcagLuminance(a);
            double lb = WcagLuminance(b);
            return (Math.Max(la, lb) + 0.05) / (Math.Min(la, lb) + 0.05);
        }

        private static double WcagLuminance(WinColor c)
        {
            static double Channel(byte value)
            {
                double s = value / 255.0;
                return s <= 0.03928 ? s / 12.92 : Math.Pow((s + 0.055) / 1.055, 2.4);
            }
            return 0.2126 * Channel(c.R) + 0.7152 * Channel(c.G) + 0.0722 * Channel(c.B);
        }

        private static string FormatColor(WinColor c)
        {
            return Inv("#{0:X2}{1:X2}{2:X2}{3:X2}", c.A, c.R, c.G, c.B);
        }

        // ------------------------------------------------------------------------------------------
        // App-replaced stencil dropdown content
        // ------------------------------------------------------------------------------------------

        // An app may wrap or omit the stencil dropdown items. The stencil button must keep working: it opens
        // and closes without throwing, keeps the app's content, and a wrapped protractor item still shows the
        // protractor on the target canvas.
        [TestMethod]
        public void VerifyStencilFlyoutToleratesAppReplacedContent()
        {
            InkToolbar toolbar = CreateLoadedToolbar(withCanvas: true);
            if (toolbar == null)
            {
                return;
            }

            InkToolbarStencilButton stencil = null;
            Flyout flyout = null;
            IExpandCollapseProvider expandCollapse = null;
            StackPanel appContent = null;
            TextBlock appLabel = null;
            InkToolbarFlyoutItem wrappedProtractor = null;
            RunOnUIThread.Execute(() =>
            {
                stencil = toolbar.GetMenuButton(InkToolbarMenuKind.Stencil) as InkToolbarStencilButton;
                flyout = stencil == null ? null : FlyoutBase.GetAttachedFlyout(stencil) as Flyout;
                expandCollapse = stencil == null ? null :
                    FrameworkElementAutomationPeer.CreatePeerForElement(stencil)?.GetPattern(PatternInterface.ExpandCollapse) as IExpandCollapseProvider;
                Verify.IsNotNull(stencil, "The default toolbar should have a stencil button.");
                Verify.IsNotNull(flyout, "The stencil button should have a dropdown.");
                Verify.IsNotNull(expandCollapse, "The stencil button should expose ExpandCollapse.");
                if (flyout == null)
                {
                    return;
                }

                appLabel = new TextBlock { Name = "StencilRuler", Text = "Straightedge" };
                wrappedProtractor = new InkToolbarFlyoutItem { Name = "StencilProtractor", Kind = InkToolbarFlyoutItemKind.RadioCheck, Content = "Angle" };
                appContent = new StackPanel();
                appContent.Children.Add(appLabel);
                appContent.Children.Add(new Border { Child = wrappedProtractor });
                flyout.Content = appContent;
            });
            if (stencil == null || flyout == null || expandCollapse == null)
            {
                return;
            }

            try
            {
                if (!ShowFlyoutThroughAutomation(expandCollapse, flyout, "The stencil dropdown with app content"))
                {
                    return;
                }

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(flyout.IsOpen, "The stencil dropdown with app content should open.");
                    Verify.AreEqual(appContent, flyout.Content, "The stencil button should keep the app's dropdown content.");
                    Verify.AreEqual("Straightedge", appLabel.Text, "A non-control element that reuses an item name should be left alone.");
                    Verify.AreEqual(Visibility.Visible, appLabel.Visibility, "The app's label should stay visible.");

                    var itemPeer = FrameworkElementAutomationPeer.CreatePeerForElement(wrappedProtractor);
                    var invoke = itemPeer?.GetPattern(PatternInterface.Invoke) as IInvokeProvider;
                    Verify.IsNotNull(invoke, "The wrapped protractor item should expose IInvokeProvider.");
                    if (invoke == null)
                    {
                        return;
                    }

                    invoke.Invoke();

                    Verify.IsTrue(wrappedProtractor.IsChecked, "Invoking the wrapped protractor item should check it.");
                    Verify.AreEqual(InkToolbarStencilKind.Protractor, stencil.SelectedStencil, "The wrapped protractor item should select the protractor.");
                    Verify.IsNotNull(stencil.Protractor, "The wrapped protractor item should show the protractor on the canvas.");
                    Verify.IsTrue(stencil.Protractor?.IsVisible == true, "The protractor should be visible.");
                    Verify.AreEqual(ProtractorGlyph, GetGlyph(stencil, "Content"), "The button should show the protractor icon.");
                });

                if (!HideFlyoutThroughAutomation(expandCollapse, flyout, "The stencil dropdown with app content"))
                {
                    return;
                }

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsFalse(flyout.IsOpen, "The stencil dropdown should close.");
                    Verify.AreEqual(appContent, flyout.Content, "The app's dropdown content should still be in place after closing.");
                    Log.Comment(Inv("After closing with app content: stencil IsChecked={0}, IsExtensionGlyphShown={1}, IsStencilButtonChecked={2}", stencil.IsChecked, stencil.IsExtensionGlyphShown, toolbar.IsStencilButtonChecked));
                });
            }
            finally
            {
                HideFlyoutThroughAutomation(expandCollapse, flyout, "The stencil dropdown with app content (cleanup)");
                RunOnUIThread.Execute(() =>
                {
                    toolbar.IsStencilButtonChecked = false;
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }

        // An app's dropdown may give a plain Button the ruler item's name. The stencil dropdown must still
        // open and close cleanly around it, keep the app's content and button, and keep working afterwards.
        [TestMethod]
        public void VerifyStencilDropDownToleratesPlainButtonNamedLikeRulerItem()
        {
            InkToolbar toolbar = CreateLoadedToolbar(withCanvas: true);
            if (toolbar == null)
            {
                return;
            }

            InkToolbarStencilButton stencil = null;
            Flyout flyout = null;
            IExpandCollapseProvider expandCollapse = null;
            StackPanel appContent = null;
            Button appButton = null;
            RunOnUIThread.Execute(() =>
            {
                stencil = toolbar.GetMenuButton(InkToolbarMenuKind.Stencil) as InkToolbarStencilButton;
                flyout = stencil == null ? null : FlyoutBase.GetAttachedFlyout(stencil) as Flyout;
                expandCollapse = stencil == null ? null :
                    FrameworkElementAutomationPeer.CreatePeerForElement(stencil)?.GetPattern(PatternInterface.ExpandCollapse) as IExpandCollapseProvider;
                Verify.IsNotNull(stencil, "The default toolbar should have a stencil button.");
                Verify.IsNotNull(flyout, "The stencil button should have a dropdown.");
                Verify.IsNotNull(expandCollapse, "The stencil button should expose ExpandCollapse.");
                if (flyout == null)
                {
                    return;
                }

                appButton = new Button { Name = "StencilRuler", Content = "Straightedge" };
                appContent = new StackPanel();
                appContent.Children.Add(appButton);
                appContent.Children.Add(new Border { Child = new InkToolbarFlyoutItem { Name = "StencilProtractor", Kind = InkToolbarFlyoutItemKind.RadioCheck, Content = "Angle" } });
                flyout.Content = appContent;
            });
            if (stencil == null || flyout == null || expandCollapse == null)
            {
                return;
            }

            try
            {
                for (int round = 1; round <= 2; round++)
                {
                    string description = Inv("The stencil dropdown with an app button named like the ruler item (open {0})", round);
                    if (!ShowFlyoutThroughAutomation(expandCollapse, flyout, description))
                    {
                        return;
                    }

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.IsTrue(flyout.IsOpen, description + " should be open.");
                        Verify.AreEqual(ExpandCollapseState.Expanded, expandCollapse.ExpandCollapseState, description + ": the stencil should report its open dropdown.");
                        Verify.AreEqual(appContent, flyout.Content, description + ": the stencil should keep the app's dropdown content.");
                    });

                    if (!HideFlyoutThroughAutomation(expandCollapse, flyout, description))
                    {
                        return;
                    }

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.IsFalse(flyout.IsOpen, description + " should close.");
                        Verify.AreEqual(ExpandCollapseState.Collapsed, expandCollapse.ExpandCollapseState, description + ": the stencil should report a closed dropdown.");
                        Verify.AreEqual(appContent, flyout.Content, description + ": the app's dropdown content should stay in place after closing.");
                        Verify.AreEqual(appButton, appContent.Children.Count > 0 ? appContent.Children[0] : null, description + ": the app's button should stay in place.");
                        Verify.AreEqual("Straightedge", appButton.Content as string, description + ": the app's button content should be left alone.");
                        Log.Comment(Inv("{0}: stencil IsChecked={1}, IsExtensionGlyphShown={2}, IsStencilButtonChecked={3}",
                            description, stencil.IsChecked, stencil.IsExtensionGlyphShown, toolbar.IsStencilButtonChecked));
                    });
                }
            }
            finally
            {
                HideFlyoutThroughAutomation(expandCollapse, flyout, "The stencil dropdown with an app button named like the ruler item (cleanup)");
                RunOnUIThread.Execute(() =>
                {
                    toolbar.IsStencilButtonChecked = false;
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }

        // ------------------------------------------------------------------------------------------
        // Helpers
        // ------------------------------------------------------------------------------------------

        private sealed class EraserScenario
        {
            public InkToolbar Toolbar;
            public InkToolbarEraserButton Eraser;
            public Flyout Flyout;
            public IExpandCollapseProvider ExpandCollapse;
        }

        private sealed class EraserItems
        {
            public InkToolbarFlyoutItem Stroke;
            public InkToolbarFlyoutItem Small;
            public InkToolbarFlyoutItem Large;
            public InkToolbarFlyoutItem ClearAll;
        }

        // A loaded default toolbar whose eraser is the active tool, with its flyout and UIA ExpandCollapse.
        private EraserScenario CreateActiveEraserScenario()
        {
            InkToolbar toolbar = CreateLoadedToolbar(withCanvas: false);
            if (toolbar == null)
            {
                return null;
            }

            EraserScenario scenario = null;
            RunOnUIThread.Execute(() =>
            {
                var eraser = toolbar.GetToolButton(InkToolbarTool.Eraser) as InkToolbarEraserButton;
                Verify.IsNotNull(eraser, "The default toolbar should have an eraser.");
                if (eraser == null)
                {
                    return;
                }
                toolbar.ActiveTool = eraser;
                toolbar.UpdateLayout();
                var flyout = FlyoutBase.GetAttachedFlyout(eraser) as Flyout;
                var expandCollapse = FrameworkElementAutomationPeer.CreatePeerForElement(eraser)?.GetPattern(PatternInterface.ExpandCollapse) as IExpandCollapseProvider;
                Verify.IsNotNull(flyout, "The eraser should have a flyout.");
                Verify.IsNotNull(expandCollapse, "The eraser (with Clear all) should expose ExpandCollapse.");
                Verify.AreEqual(eraser, toolbar.ActiveTool, "The eraser should become the active tool.");
                if (flyout == null || expandCollapse == null)
                {
                    return;
                }
                scenario = new EraserScenario { Toolbar = toolbar, Eraser = eraser, Flyout = flyout, ExpandCollapse = expandCollapse };
            });
            return scenario;
        }

        private static EraserItems GetEraserItems(Flyout flyout)
        {
            var items = new EraserItems
            {
                Stroke = FindByName(flyout.Content, "StrokeEraser") as InkToolbarFlyoutItem,
                Small = FindByName(flyout.Content, "SmallEraser") as InkToolbarFlyoutItem,
                Large = FindByName(flyout.Content, "LargeEraser") as InkToolbarFlyoutItem,
                ClearAll = FindByName(flyout.Content, "ClearAll") as InkToolbarFlyoutItem,
            };
            bool complete = items.Stroke != null && items.Small != null && items.Large != null && items.ClearAll != null;
            Verify.IsTrue(complete, "The eraser flyout should contain the stroke, small, large and clear-all items.");
            return complete ? items : null;
        }

        private static void VerifyEraserModesHidden(EraserItems items, string context)
        {
            Verify.AreEqual(Visibility.Collapsed, items.Stroke.Visibility, context + ": the stroke eraser should be hidden.");
            Verify.AreEqual(Visibility.Collapsed, items.Small.Visibility, context + ": the small precision eraser should be hidden.");
            Verify.AreEqual(Visibility.Collapsed, items.Large.Visibility, context + ": the large precision eraser should be hidden.");
        }

        private static void VerifySetInfo(InkToolbarFlyoutItem item, int position, int size, string name)
        {
            Verify.AreEqual(position, AutomationProperties.GetPositionInSet(item), Inv("{0} PositionInSet.", name));
            Verify.AreEqual(size, AutomationProperties.GetSizeOfSet(item), Inv("{0} SizeOfSet.", name));
            if (item.Visibility == Visibility.Visible)
            {
                var peer = FrameworkElementAutomationPeer.CreatePeerForElement(item);
                Verify.AreEqual(position, peer == null ? -1 : peer.GetPositionInSet(), Inv("{0} peer PositionInSet.", name));
                Verify.AreEqual(size, peer == null ? -1 : peer.GetSizeOfSet(), Inv("{0} peer SizeOfSet.", name));
            }
        }

        private InkToolbar CreateLoadedToolbar(bool withCanvas)
        {
            InkToolbar toolbar = null;
            using (var loaded = new ManualResetEvent(false))
            {
                RoutedEventHandler loadedHandler = (s, e) => loaded.Set();
                RunOnUIThread.Execute(() =>
                {
                    toolbar = new InkToolbar();
                    toolbar.Loaded += loadedHandler;
                    var root = new StackPanel();
                    root.Children.Add(toolbar);
                    if (withCanvas)
                    {
                        var canvas = new InkCanvas { Width = 400, Height = 300 };
                        toolbar.TargetInkCanvas = canvas;
                        root.Children.Add(canvas);
                    }
                    Content = root;
                    Content.UpdateLayout();
                });
                bool isLoaded = loaded.WaitOne(DefaultWaitTimeInMS);
                RunOnUIThread.Execute(() => toolbar.Loaded -= loadedHandler);
                Verify.IsTrue(isLoaded, "The InkToolbar should raise Loaded.");
                if (!isLoaded)
                {
                    return null;
                }
            }
            IdleSynchronizer.Wait();
            return toolbar;
        }

        // Must run on the UI thread. Configures a new stand-alone stencil button, then templates it.
        private InkToolbarStencilButton CreateTemplatedStencil(Action<InkToolbarStencilButton> configure)
        {
            var stencil = new InkToolbarStencilButton();
            configure(stencil);
            Content = stencil;
            Content.UpdateLayout();
            return stencil;
        }

        private static void VerifyTemplatedStencil(
            InkToolbarStencilButton stencil, string context, InkToolbarStencilKind expectedKind, string expectedGlyph,
            string expectedName, bool rulerVisible, bool protractorVisible)
        {
            Verify.AreEqual(expectedKind, stencil.SelectedStencil, context + ": SelectedStencil.");
            Verify.AreEqual(expectedGlyph, GetGlyph(stencil, "Content"), context + ": button icon.");
            Verify.AreEqual(expectedGlyph, GetGlyph(stencil, "CheckedContent"), context + ": checked icon.");
            Verify.AreEqual(expectedName, ToolTipService.GetToolTip(stencil) as string, context + ": tooltip.");

            var peer = FrameworkElementAutomationPeer.CreatePeerForElement(stencil);
            Verify.AreEqual("Measuring tools, " + expectedName, peer?.GetName(), context + ": automation name.");
            bool hasDropDown = rulerVisible && protractorVisible;
            Verify.AreEqual(hasDropDown, peer?.GetPattern(PatternInterface.ExpandCollapse) != null,
                context + ": ExpandCollapse is offered only when both stencils are visible.");

            var flyout = FlyoutBase.GetAttachedFlyout(stencil) as Flyout;
            var ruler = flyout == null ? null : FindByName(flyout.Content, "StencilRuler") as InkToolbarFlyoutItem;
            var protractor = flyout == null ? null : FindByName(flyout.Content, "StencilProtractor") as InkToolbarFlyoutItem;
            Verify.IsNotNull(ruler, context + ": the dropdown should contain the ruler item.");
            Verify.IsNotNull(protractor, context + ": the dropdown should contain the protractor item.");
            if (ruler == null || protractor == null)
            {
                return;
            }
            int size = (rulerVisible ? 1 : 0) + (protractorVisible ? 1 : 0);
            Verify.AreEqual(rulerVisible ? Visibility.Visible : Visibility.Collapsed, ruler.Visibility, context + ": ruler item visibility.");
            Verify.AreEqual(protractorVisible ? Visibility.Visible : Visibility.Collapsed, protractor.Visibility, context + ": protractor item visibility.");
            Verify.AreEqual(rulerVisible ? 1 : 0, AutomationProperties.GetPositionInSet(ruler), context + ": ruler PositionInSet.");
            Verify.AreEqual(protractorVisible ? size : 0, AutomationProperties.GetPositionInSet(protractor), context + ": protractor PositionInSet.");
            Verify.AreEqual(rulerVisible ? size : 0, AutomationProperties.GetSizeOfSet(ruler), context + ": ruler SizeOfSet.");
            Verify.AreEqual(protractorVisible ? size : 0, AutomationProperties.GetSizeOfSet(protractor), context + ": protractor SizeOfSet.");
        }

        private static string GlyphCode(string glyph)
        {
            return glyph == null ? "null" : string.Join(" ", glyph.Select(c => Inv("U+{0:X4}", (int)c)));
        }

        private static string GetGlyph(FrameworkElement root, string partName)
        {
            return (FindByName(root, partName) as TextBlock)?.Text;
        }

        private static VisualStateGroup GetVisualStateGroup(Control control, string groupName)
        {
            if (VisualTreeHelper.GetChildrenCount(control) == 0)
            {
                return null;
            }
            var templateRoot = VisualTreeHelper.GetChild(control, 0) as FrameworkElement;
            return templateRoot == null ? null :
                VisualStateManager.GetVisualStateGroups(templateRoot).FirstOrDefault(g => g.Name == groupName);
        }

        // Depth-first search of the visual subtree, including the root.
        private static FrameworkElement FindByName(DependencyObject root, string name)
        {
            if (root == null)
            {
                return null;
            }
            if (root is FrameworkElement element && element.Name == name)
            {
                return element;
            }
            int count = VisualTreeHelper.GetChildrenCount(root);
            for (int i = 0; i < count; i++)
            {
                var found = FindByName(VisualTreeHelper.GetChild(root, i), name);
                if (found != null)
                {
                    return found;
                }
            }
            return null;
        }

        private static string Inv(string format, params object[] args)
        {
            return string.Format(CultureInfo.InvariantCulture, format, args);
        }

        private static Exception CaptureException(Action action)
        {
            try
            {
                action();
                return null;
            }
            catch (Exception e)
            {
                Log.Comment(Inv("Caught {0} (HRESULT 0x{1:X8}): {2}", e.GetType().Name, e.HResult, e.Message));
                return e;
            }
        }

        // Opens a flyout through UIA ExpandCollapse and waits (bounded) for Opened.
        private static bool ShowFlyoutThroughAutomation(IExpandCollapseProvider provider, FlyoutBase flyout, string description)
        {
            using (var opened = new ManualResetEvent(false))
            {
                EventHandler<object> handler = (s, e) => opened.Set();
                RunOnUIThread.Execute(() => flyout.Opened += handler);
                try
                {
                    RunOnUIThread.Execute(() => provider.Expand());
                    bool isOpened = opened.WaitOne(DefaultWaitTimeInMS);
                    Verify.IsTrue(isOpened, description + " should raise Opened after UIA Expand.");
                    IdleSynchronizer.Wait();
                    return isOpened;
                }
                finally
                {
                    RunOnUIThread.Execute(() => flyout.Opened -= handler);
                }
            }
        }

        // Closes an open flyout through UIA ExpandCollapse and waits (bounded) for Closed. No-op if closed.
        private static bool HideFlyoutThroughAutomation(IExpandCollapseProvider provider, FlyoutBase flyout, string description)
        {
            using (var closed = new ManualResetEvent(false))
            {
                EventHandler<object> handler = (s, e) => closed.Set();
                bool wasOpen = false;
                RunOnUIThread.Execute(() =>
                {
                    flyout.Closed += handler;
                    wasOpen = flyout.IsOpen;
                    if (wasOpen)
                    {
                        provider.Collapse();
                    }
                });
                try
                {
                    if (!wasOpen)
                    {
                        return true;
                    }
                    bool isClosed = closed.WaitOne(DefaultWaitTimeInMS);
                    Verify.IsTrue(isClosed, description + " should raise Closed after UIA Collapse.");
                    IdleSynchronizer.Wait();
                    return isClosed;
                }
                finally
                {
                    RunOnUIThread.Execute(() => flyout.Closed -= handler);
                }
            }
        }

        // Turns Windows high contrast on/off for the interactive session (test thread only).
        private static class SystemHighContrast
        {
            private const uint SPI_GETHIGHCONTRAST = 0x0042;
            private const uint SPI_SETHIGHCONTRAST = 0x0043;
            private const uint SPIF_SENDCHANGE = 0x0002;
            private const uint HCF_HIGHCONTRASTON = 0x0001;

            [StructLayout(LayoutKind.Sequential)]
            private sealed class HighContrastInfo
            {
                public uint Size;
                public uint Flags;
                public IntPtr DefaultScheme;
            }

            [DllImport("user32.dll", EntryPoint = "SystemParametersInfoW", SetLastError = true)]
            [return: MarshalAs(UnmanagedType.Bool)]
            private static extern bool SystemParametersInfo(uint action, uint param, [In, Out] HighContrastInfo info, uint winIni);

            public static bool TrySet(bool on, out int error)
            {
                var info = new HighContrastInfo { Size = (uint)Marshal.SizeOf<HighContrastInfo>() };
                if (!SystemParametersInfo(SPI_GETHIGHCONTRAST, info.Size, info, 0))
                {
                    error = Marshal.GetLastWin32Error();
                    return false;
                }
                var update = new HighContrastInfo
                {
                    Size = info.Size,
                    Flags = on ? (info.Flags | HCF_HIGHCONTRASTON) : (info.Flags & ~HCF_HIGHCONTRASTON),
                    DefaultScheme = IntPtr.Zero,
                };
                bool ok = SystemParametersInfo(SPI_SETHIGHCONTRAST, update.Size, update, SPIF_SENDCHANGE);
                error = ok ? 0 : Marshal.GetLastWin32Error();
                Log.Comment(Inv("SPI_SETHIGHCONTRAST {0}: flags 0x{1:X} -> 0x{2:X}, result={3}, error={4}", on ? "on" : "off", info.Flags, update.Flags, ok, error));
                return ok;
            }

            // Bounded wait for AccessibilitySettings.HighContrast to reach the expected state, woken by
            // HighContrastChanged when that event is available.
            public static bool WaitForState(bool expected, TimeSpan timeout)
            {
                var settings = new AccessibilitySettings();
                using (var changed = new AutoResetEvent(false))
                {
                    AccessibilitySettingsObjectHandler handler = (s, e) => changed.Set();
                    bool subscribed = false;
                    try
                    {
                        settings.HighContrastChanged += handler;
                        subscribed = true;
                    }
                    catch (Exception e)
                    {
                        Log.Comment(Inv("HighContrastChanged is not available ({0}); waiting on the property.", e.GetType().Name));
                    }

                    try
                    {
                        var stopwatch = Stopwatch.StartNew();
                        while (true)
                        {
                            if (settings.HighContrast == expected)
                            {
                                Log.Comment(Inv("High contrast reached {0} after {1} ms.", expected, stopwatch.ElapsedMilliseconds));
                                return true;
                            }
                            if (stopwatch.Elapsed >= timeout)
                            {
                                return false;
                            }
                            changed.WaitOne(500);
                        }
                    }
                    finally
                    {
                        if (subscribed)
                        {
                            settings.HighContrastChanged -= handler;
                        }
                    }
                }
            }
        }
    }
}
