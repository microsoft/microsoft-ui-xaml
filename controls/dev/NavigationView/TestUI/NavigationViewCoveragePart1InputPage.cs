// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using System.Linq;
using Microsoft.UI.Input;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Markup;
using MUXControlsTestApp.Utilities;

namespace MUXControlsTestApp
{
    [TopLevelTestPage(Name = "NavigationView Template Input", Icon = "NavigationView.png")]
    public sealed partial class NavigationViewCoveragePart1InputPage : TestPage
    {
        private readonly NavigationView navigationView;
        private readonly NavigationViewItem target;
        private readonly TextBlock capture;
        private readonly TextBlock invocations;
        private readonly TextBlock selected;
        private readonly TextBlock selectionChanges;
        private int invocationCount;
        private int selectionChangeCount;

        public NavigationViewCoveragePart1InputPage()
        {
            this.InitializeComponent();
            target = new NavigationViewItem
            {
                Content = "Custom navigation item",
                Template = (ControlTemplate)XamlReader.Load(@"
                    <ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' TargetType='NavigationViewItem'>
                        <Grid Background='Transparent' MinHeight='44'>
                            <ContentPresenter Content='{TemplateBinding Content}' VerticalAlignment='Center'/>
                        </Grid>
                    </ControlTemplate>")
            };
            AutomationProperties.SetAutomationId(target, "CustomNavItem");

            var outside = new Button { Content = "Outside the navigation item" };
            AutomationProperties.SetAutomationId(outside, "OutsideNavItem");
            capture = CreateStatus("CustomItemCapture", "Released");
            var outsideMove = new TextBox { IsReadOnly = true, IsTabStop = false, Text = "Pending" };
            AutomationProperties.SetAutomationId(outsideMove, "CustomItemOutsideMove");
            var targetRelease = new TextBox { IsReadOnly = true, IsTabStop = false, Text = "Pending" };
            AutomationProperties.SetAutomationId(targetRelease, "CustomItemTargetRelease");
            invocations = CreateStatus("CustomItemInvocations", "0");
            selected = CreateStatus("CustomItemSelected", "No selection");
            selectionChanges = CreateStatus("CustomItemSelectionChanges", "Not armed");
            navigationView = new NavigationView
            {
                IsPaneOpen = true,
                IsSettingsVisible = false,
                IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                PaneDisplayMode = NavigationViewPaneDisplayMode.Left,
                Width = 480,
                Height = 200
            };
            navigationView.MenuItems.Add(target);
            navigationView.MenuItems.Add(new NavigationViewItem { Content = "Other item" });

            var root = new StackPanel { Spacing = 8 };
            root.Children.Add(navigationView);
            root.Children.Add(outside);
            root.Children.Add(outsideMove);
            root.Children.Add(targetRelease);
            root.Children.Add(capture);
            root.Children.Add(invocations);
            root.Children.Add(selected);
            root.Children.Add(selectionChanges);

            // Observe the routed input after the item has processed it. The observer never captures or handles input.
            root.AddHandler(UIElement.PointerPressedEvent, new PointerEventHandler(UpdateCapture), true);
            root.AddHandler(UIElement.PointerReleasedEvent, new PointerEventHandler(UpdateCapture), true);
            root.AddHandler(UIElement.PointerCaptureLostEvent, new PointerEventHandler(UpdateCapture), true);
            uint? primaryPressPointerId = null;
            int primaryPressNumber = 0;
            target.AddHandler(UIElement.PointerPressedEvent, new PointerEventHandler((sender, args) =>
            {
                if (args.Pointer.PointerDeviceType == PointerDeviceType.Mouse &&
                    args.GetCurrentPoint(target).Properties.PointerUpdateKind == PointerUpdateKind.LeftButtonPressed)
                {
                    primaryPressPointerId = args.Pointer.PointerId;
                    primaryPressNumber++;
                }
            }), true);
            target.AddHandler(UIElement.PointerReleasedEvent, new PointerEventHandler((sender, args) =>
            {
                var point = args.GetCurrentPoint(target);
                if (args.Pointer.PointerDeviceType != PointerDeviceType.Mouse ||
                    args.Pointer.PointerId != primaryPressPointerId ||
                    point.Properties.PointerUpdateKind != PointerUpdateKind.LeftButtonReleased)
                {
                    return;
                }

                // The product can release capture while processing mouse-up, before this handler runs.
                // Report delivery to this item, not whether it still holds capture here.
                primaryPressPointerId = null;
                var position = point.Position;
                bool outsideTarget = position.X < 0 || position.X >= target.ActualWidth ||
                    position.Y < 0 || position.Y >= target.ActualHeight;
                targetRelease.Text = primaryPressNumber.ToString(CultureInfo.InvariantCulture) +
                    (outsideTarget ? ":Outside" : ":Inside");
            }), true);
            // Either the captured item or an uncaptured hit on the outside button routes through the root.
            root.AddHandler(UIElement.PointerMovedEvent, new PointerEventHandler((sender, args) =>
            {
                var point = args.GetCurrentPoint(outside);
                var position = point.Position;
                if (outsideMove.Text == "Pending" && args.Pointer.PointerId == primaryPressPointerId &&
                    point.Properties.IsLeftButtonPressed &&
                    position.X >= 0 && position.X < outside.ActualWidth &&
                    position.Y >= 0 && position.Y < outside.ActualHeight)
                {
                    // Latch the first qualifying move, not the last press or capture-loss report.
                    outsideMove.Text = target.PointerCaptures?.Any(pointer => pointer.PointerId == args.Pointer.PointerId) == true
                        ? "Captured"
                        : "Released";
                }
            }), true);
            navigationView.ItemInvoked += OnItemInvoked;
            navigationView.SelectionChanged += OnSelectionChanged;
            // Publish readiness only after subscribing, before the page can receive input.
            selectionChanges.Text = "0";
            Content = root;
        }

        private static TextBlock CreateStatus(string id, string initialText)
        {
            var element = new TextBlock { Text = initialText };
            AutomationProperties.SetAutomationId(element, id);
            return element;
        }

        private void UpdateCapture(object sender, PointerRoutedEventArgs args)
        {
            capture.Text = GetCaptureStatus();
        }

        private string GetCaptureStatus() => target.PointerCaptures?.Count > 0 ? "Captured" : "Released";

        private void OnItemInvoked(NavigationView sender, NavigationViewItemInvokedEventArgs args)
        {
            invocations.Text = (++invocationCount).ToString(CultureInfo.InvariantCulture);
        }

        private void OnSelectionChanged(NavigationView sender, NavigationViewSelectionChangedEventArgs args)
        {
            selectionChanges.Text = (++selectionChangeCount).ToString(CultureInfo.InvariantCulture);
            selected.Text = ReferenceEquals(target, args.SelectedItemContainer)
                ? "Custom item"
                : args.SelectedItem == null ? "No selection" : "Other item";
        }
    }
}
