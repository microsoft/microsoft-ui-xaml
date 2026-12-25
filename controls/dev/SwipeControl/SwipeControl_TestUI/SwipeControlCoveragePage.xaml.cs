// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Private.Controls;

namespace MUXControlsTestApp
{
    /// <summary>
    /// Hosts a SwipeControl whose template makes the InputEater part hit-testable, and reports every Tapped event
    /// that reaches the surrounding panel (including handled ones) as "count:source:handled|unhandled:open|closed".
    /// It also hosts SwipeControls that the interaction tests open by touch; the buttons change their items, size and
    /// template while they are open, and the check boxes mirror their opened state from SwipeTestHooks.
    /// </summary>
    [TopLevelTestPage(Name = "SwipeControlCoverage")]
    public sealed partial class SwipeControlCoveragePage : TestPage
    {
        private int _tapCount;

        public SwipeControlCoveragePage()
        {
            this.InitializeComponent();
            TapObserver.AddHandler(UIElement.TappedEvent, new TappedEventHandler(OnObservedTapped), handledEventsToo: true);
            Loaded += SwipeControlCoveragePage_Loaded;
            Unloaded += SwipeControlCoveragePage_Unloaded;
        }

        private void SwipeControlCoveragePage_Loaded(object sender, RoutedEventArgs e)
        {
            SwipeTestHooks.OpenedStatusChanged += SwipeTestHooks_OpenedStatusChanged;
            SwipeTestHooks.IdleStatusChanged += SwipeTestHooks_IdleStatusChanged;
        }

        private void SwipeControlCoveragePage_Unloaded(object sender, RoutedEventArgs e)
        {
            SwipeTestHooks.OpenedStatusChanged -= SwipeTestHooks_OpenedStatusChanged;
            SwipeTestHooks.IdleStatusChanged -= SwipeTestHooks_IdleStatusChanged;
        }

        private void OnObservedTapped(object sender, TappedRoutedEventArgs e)
        {
            _tapCount++;
            var sourceName = (e.OriginalSource as FrameworkElement)?.Name ?? string.Empty;
            var isOpen = SwipeTestHooks.GetIsOpen(RetemplatedSwipeControl);
            TapResult.Text = _tapCount + ":" + sourceName + ":" + (e.Handled ? "handled" : "unhandled") + ":" + (isOpen ? "open" : "closed");
        }

        private void SwipeTestHooks_OpenedStatusChanged(SwipeControl sender, object args)
        {
            bool isOpen = SwipeTestHooks.GetIsOpen(sender);
            CheckBox checkBox = null;
            if (sender == TouchSwipeH)
            {
                checkBox = TouchSwipeHOpenCheckBox;
            }
            else if (sender == TouchSwipeV)
            {
                checkBox = TouchSwipeVOpenCheckBox;
            }
            else if (sender == RetemplatedSwipeControl)
            {
                checkBox = RetemplatedOpenCheckBox;
            }

            if (isOpen)
            {
                // A swipe only opens after a user manipulation, which makes the control the last interacted one: the
                // test hooks queried without a control must then report the state of the same control.
                var lastInteracted = SwipeTestHooks.GetLastInteractedWithSwipeControl();
                bool consistent = lastInteracted == sender &&
                    SwipeTestHooks.GetIsOpen(null) == isOpen &&
                    SwipeTestHooks.GetIsIdle(null) == SwipeTestHooks.GetIsIdle(sender);
                LastInteractedState.Text = (consistent ? "consistent:" : "inconsistent:") + sender.Name;
            }

            if (checkBox != null)
            {
                checkBox.IsChecked = isOpen;
            }
        }

        private void SwipeTestHooks_IdleStatusChanged(SwipeControl sender, object args)
        {
            if (sender == TouchSwipeV)
            {
                TouchSwipeVIdleCheckBox.IsChecked = SwipeTestHooks.GetIsIdle(sender);
            }
            else if (sender == RetemplatedSwipeControl)
            {
                RetemplatedIdleCheckBox.IsChecked = SwipeTestHooks.GetIsIdle(sender);
            }
        }

        private void OnSwipeItemInvoked(SwipeItem sender, SwipeItemInvokedEventArgs args)
        {
            InvokedItems.Text = InvokedItems.Text == "None" ? sender.Text : InvokedItems.Text + "," + sender.Text;
        }

        private SwipeItem CreateItem(string text)
        {
            var item = new SwipeItem() { Text = text };
            item.Invoked += OnSwipeItemInvoked;
            return item;
        }

        private static SwipeItems CreateItems(SwipeItem item, SwipeMode mode = SwipeMode.Reveal)
        {
            var items = new SwipeItems() { Mode = mode };
            items.Add(item);
            return items;
        }

        private void RunAction(string name, Action action)
        {
            try
            {
                action();
                ActionResult.Text = name + ":ok";
            }
            catch (Exception ex)
            {
                ActionResult.Text = name + ":" + ex.GetType().Name + ":" + ex.Message;
            }
        }

        private void AppendRightItem_Click(object sender, RoutedEventArgs e)
        {
            RunAction("AppendRightItem", () => TouchSwipeH.RightItems.Add(CreateItem("RightB")));
        }

        private void ReplaceRightItems_Click(object sender, RoutedEventArgs e)
        {
            RunAction("ReplaceRightItems", () => TouchSwipeH.RightItems = CreateItems(CreateItem("RightC")));
        }

        private void AssignLeftItems_Click(object sender, RoutedEventArgs e)
        {
            RunAction("AssignLeftItems", () => TouchSwipeH.LeftItems = CreateItems(CreateItem("LeftA")));
        }

        private void AppendLeftItem_Click(object sender, RoutedEventArgs e)
        {
            RunAction("AppendLeftItem", () => TouchSwipeH.LeftItems.Add(CreateItem("LeftB")));
        }

        private void ReplaceLeftItems_Click(object sender, RoutedEventArgs e)
        {
            RunAction("ReplaceLeftItems", () => TouchSwipeH.LeftItems = CreateItems(CreateItem("LeftC")));
        }

        private void AppendTopItem_Click(object sender, RoutedEventArgs e)
        {
            RunAction("AppendTopItem", () => TouchSwipeV.TopItems.Add(CreateItem("TopB")));
        }

        private void ReplaceTopItems_Click(object sender, RoutedEventArgs e)
        {
            RunAction("ReplaceTopItems", () => TouchSwipeV.TopItems = CreateItems(CreateItem("TopC")));
        }

        private SwipeItem CreateRemainOpenItem(string text)
        {
            var item = CreateItem(text);
            item.BehaviorOnInvoked = SwipeBehaviorOnInvoked.RemainOpen;
            return item;
        }

        private void SetBottomItem_Click(object sender, RoutedEventArgs e)
        {
            // An Execute-mode SwipeItems holds a single item: replace it in place.
            RunAction("SetBottomItem", () => TouchSwipeV.BottomItems[0] = CreateRemainOpenItem("BottomExecuteB"));
        }

        private void ReplaceBottomItems_Click(object sender, RoutedEventArgs e)
        {
            RunAction("ReplaceBottomItems", () => TouchSwipeV.BottomItems = CreateItems(CreateRemainOpenItem("BottomExecuteC"), SwipeMode.Execute));
        }

        private void ResizeTouchSwipeV_Click(object sender, RoutedEventArgs e)
        {
            RunAction("ResizeTouchSwipeV", () => TouchSwipeV.Width = TouchSwipeV.Width == 300 ? 260 : 300);
        }

        private void ReapplyRetemplatedTemplate_Click(object sender, RoutedEventArgs e)
        {
            RunAction("ReapplyRetemplatedTemplate", () => RetemplatedSwipeControl.Template = (ControlTemplate)Resources["HitTestableInputEaterTemplate2"]);
        }

        private void CloseAllSwipeControls_Click(object sender, RoutedEventArgs e)
        {
            RunAction("CloseAllSwipeControls", () =>
            {
                TouchSwipeH.Close();
                TouchSwipeV.Close();
                RetemplatedSwipeControl.Close();
            });
        }
    }
}
