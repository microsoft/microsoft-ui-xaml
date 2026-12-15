// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.
using System;
using System.Collections.Generic;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Threading;
using Private.Infrastructure;
using WEX.Logging.Interop;
using WEX.TestExecution;
using WEX.TestExecution.Markup;
using Windows.Foundation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Data;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Animation;
using Microsoft.UI.Xaml.Navigation;
using Microsoft.UI.Xaml.Printing;
using Microsoft.UI.Xaml.Tests.Common;

namespace Microsoft.UI.Xaml.Tests.Framework.ApiSurface
{
#if CSWINRT3_0
    using UIElementProcessKeyboardAcceleratorHandler = global::System.EventHandler<UIElement, ProcessKeyboardAcceleratorEventArgs>;
#else
    using UIElementProcessKeyboardAcceleratorHandler = global::Windows.Foundation.TypedEventHandler<UIElement, ProcessKeyboardAcceleratorEventArgs>;
#endif

    // Generated members that the default-activatable sweeps cannot reach: members of objects that only exist inside a
    // scenario (TemplateSettings of templated controls, event args of raised events, composed C# subclasses whose
    // overrides the framework calls back) and factories of classes the public projection does not expose. Each method
    // walks a table of scenarios, reads every public member of the object it obtains and records any unexpected
    // exception per entry, so one failing entry does not hide the others. Each method runs in its own test host: the
    // default-activatable sweeps that run earlier in this class leave framework state behind that made later scenario steps
    // fail in a shared host (setting the window content returned E_FAIL).
    public partial class GeneratedApiSurfaceSweepTests
    {
        private static readonly TimeSpan ScenarioEventTimeout = TimeSpan.FromSeconds(10);

        [TestMethod]
        [TestProperty("IsolationLevel", "Method")]
        [Description("TemplateSettings objects of templated controls (detached, loaded, in an open CommandBar overflow and in an open MenuFlyout) answer every public property.")]
        public void VerifyScenarioTemplateSettingsMembers()
        {
            var recorder = new ScenarioRecorder("TemplateSettings");
            var loadedTypes = new[]
            {
                typeof(AppBar), typeof(CommandBar), typeof(CalendarView), typeof(ComboBox), typeof(GridViewItem), typeof(ListViewItem),
                typeof(MenuFlyoutSubItem), typeof(MenuFlyoutPresenter), typeof(SplitView), typeof(ToggleSwitch),
            };
            // A ToolTip is only hosted by its popup, so its TemplateSettings are read on the detached instance.
            var detachedTypes = loadedTypes.Concat(new[] { typeof(ToolTip) }).ToArray();

            UIExecutor.Execute(() =>
            {
                foreach (Type type in detachedTypes)
                {
                    var control = (Control)Activator.CreateInstance(type);
                    ReadTemplateSettings(recorder, control, type.Name + " (detached)");
                }
            });

            var controls = new List<Control>();
            CommandBar overflowBar = null;
            Button flyoutTarget = null;
            MenuFlyout menuFlyout = null;
            UIExecutor.Execute(() =>
            {
                var panel = new StackPanel();
                foreach (Type type in loadedTypes)
                {
                    var control = (Control)Activator.CreateInstance(type);
                    controls.Add(control);
                    panel.Children.Add(control);
                }

                // AppBarButton/AppBarToggleButton/MenuFlyoutItem TemplateSettings are only created when an open overflow
                // or menu lays out items that show keyboard accelerator text.
                overflowBar = new CommandBar();
                overflowBar.SecondaryCommands.Add(new AppBarButton { Label = "button", KeyboardAcceleratorTextOverride = "Ctrl+B" });
                overflowBar.SecondaryCommands.Add(new AppBarToggleButton { Label = "toggle", KeyboardAcceleratorTextOverride = "Ctrl+T" });
                flyoutTarget = new Button { Content = "menu" };
                menuFlyout = new MenuFlyout();
                menuFlyout.Items.Add(new MenuFlyoutItem { Text = "item", KeyboardAcceleratorTextOverride = "Ctrl+I" });
                menuFlyout.Items.Add(new ToggleMenuFlyoutItem { Text = "toggle", KeyboardAcceleratorTextOverride = "Ctrl+Shift+T" });
                var root = new StackPanel();
                root.Children.Add(overflowBar);
                root.Children.Add(flyoutTarget);
                root.Children.Add(new ScrollViewer { Content = panel, Height = 300 });
                TestServices.WindowHelper.WindowContent = root;
            });
            TestServices.WindowHelper.WaitForIdle();

            UIExecutor.Execute(() =>
            {
                foreach (Control control in controls)
                {
                    ReadTemplateSettings(recorder, control, control.GetType().Name + " (loaded)");
                }
            });

            try
            {
                UIExecutor.Execute(() => overflowBar.IsOpen = true);
                TestServices.WindowHelper.WaitForIdle();
                UIExecutor.Execute(() =>
                {
                    foreach (ICommandBarElement command in overflowBar.SecondaryCommands)
                    {
                        ReadTemplateSettings(recorder, (Control)command, command.GetType().Name + " (overflow)");
                    }
                });
            }
            finally
            {
                UIExecutor.Execute(() => overflowBar.IsOpen = false);
                TestServices.WindowHelper.WaitForIdle();
            }

            // The first opening applies the item templates; only a later opening measures their keyboard accelerator
            // text and creates the item TemplateSettings.
            var menuOpened = new EventCounter();
            var menuClosed = new EventCounter();
            try
            {
                UIExecutor.Execute(() =>
                {
                    menuFlyout.Opened += (s, e) => menuOpened.Signal();
                    menuFlyout.Closed += (s, e) => menuClosed.Signal();
                    menuFlyout.ShowAt(flyoutTarget);
                });
                recorder.Require("MenuFlyout.Opened raised", WaitUntil(() => menuOpened.Count >= 1));
                UIExecutor.Execute(() => menuFlyout.Hide());
                recorder.Require("MenuFlyout.Closed raised", WaitUntil(() => menuClosed.Count >= 1));
                UIExecutor.Execute(() => menuFlyout.ShowAt(flyoutTarget));
                if (recorder.Require("MenuFlyout.Opened raised again", WaitUntil(() => menuOpened.Count >= 2)))
                {
                    UIExecutor.Execute(() =>
                    {
                        foreach (MenuFlyoutItemBase item in menuFlyout.Items)
                        {
                            ReadTemplateSettings(recorder, item, item.GetType().Name + " (menu)");
                        }
                        foreach (var popup in VisualTreeHelper.GetOpenPopupsForXamlRoot(flyoutTarget.XamlRoot))
                        {
                            if (popup.Child is MenuFlyoutPresenter presenter)
                            {
                                ReadTemplateSettings(recorder, presenter, "MenuFlyoutPresenter (menu)");
                            }
                        }
                    });
                }
            }
            finally
            {
                UIExecutor.Execute(() => menuFlyout.Hide());
                TestServices.WindowHelper.WaitForIdle();
            }

            recorder.Report(minimumPassed: 100, requiredLabels: new[]
            {
                "AppBar (loaded).TemplateSettings", "CommandBar (loaded).CommandBarTemplateSettings", "CalendarView (loaded).TemplateSettings",
                "ComboBox (loaded).TemplateSettings", "ToggleSwitch (loaded).TemplateSettings", "SplitView (loaded).TemplateSettings",
                "ToolTip (detached).TemplateSettings", "AppBarButton (overflow).TemplateSettings", "AppBarToggleButton (overflow).TemplateSettings",
                "MenuFlyoutItem (menu).TemplateSettings", "ToggleMenuFlyoutItem (menu).TemplateSettings", "MenuFlyoutPresenter (menu).TemplateSettings",
            });
        }

        [TestMethod]
        [TestProperty("IsolationLevel", "Method")]
        [Description("Event args of programmatically raised events (commands, focus, SplitView, clipboard, rendering, item generator, virtualization, ContentDialog, image download) answer every public property and accept their own values back; a key forwarded to an open ContentDialog's LayoutRoot accelerators comes back as handled without impeding text input.")]
        public void VerifyScenarioRaisedEventArgsMembers()
        {
            var recorder = new ScenarioRecorder("RaisedEventArgs");

            // XamlUICommand raises CanExecuteRequested/ExecuteRequested synchronously from CanExecute/Execute.
            UIExecutor.Execute(() =>
            {
                var command = new XamlUICommand();
                command.CanExecuteRequested += (s, e) => recorder.ReadMembers(e, "CanExecuteRequestedEventArgs");
                command.ExecuteRequested += (s, e) => recorder.ReadMembers(e, "ExecuteRequestedEventArgs");
                recorder.Run("XamlUICommand.CanExecute", () => command.CanExecute("parameter"));
                recorder.Run("XamlUICommand.Execute", () => command.Execute("parameter"));
            });

            Button first = null, second = null;
            SplitView splitView = null;
            TextBox textBox = null;
           ListBox generatorList = null, virtualizedList = null;
            UIExecutor.Execute(() =>
            {
                first = new Button { Content = "first" };
                second = new Button { Content = "second" };
                splitView = new SplitView { DisplayMode = SplitViewDisplayMode.Inline, IsPaneOpen = true, Pane = new Border(), Content = new Border(), Height = 60 };
                textBox = new TextBox { Text = "clipboard" };
               generatorList = new ListBox { Height = 120 };
                virtualizedList = new ListBox { Height = 80 };
                for (int i = 0; i < 5; i++)
                {
                    generatorList.Items.Add("item " + i);
                }
                for (int i = 0; i < 200; i++)
                {
                    virtualizedList.Items.Add("row " + i);
                }
                var root = new StackPanel();
                foreach (UIElement element in new UIElement[] { first, second, splitView, textBox, generatorList, virtualizedList })
                {
                    root.Children.Add(element);
                }
                TestServices.WindowHelper.WindowContent = root;
            });
            TestServices.WindowHelper.WaitForIdle();

            // FocusManager.GotFocus/LostFocus are raised asynchronously after a focus change.
            var gotFocus = new EventCounter();
            var lostFocus = new EventCounter();
            EventHandler<FocusManagerGotFocusEventArgs> gotFocusHandler = (s, e) => { recorder.ReadMembers(e, "FocusManagerGotFocusEventArgs"); gotFocus.Signal(); };
            EventHandler<FocusManagerLostFocusEventArgs> lostFocusHandler = (s, e) => { recorder.ReadMembers(e, "FocusManagerLostFocusEventArgs"); lostFocus.Signal(); };
            UIExecutor.Execute(() =>
            {
                FocusManager.GotFocus += gotFocusHandler;
                FocusManager.LostFocus += lostFocusHandler;
            });
            try
            {
                UIExecutor.Execute(() => first.Focus(FocusState.Programmatic));
                TestServices.WindowHelper.WaitForIdle();
                UIExecutor.Execute(() => second.Focus(FocusState.Programmatic));
                recorder.Require("FocusManager.GotFocus raised", WaitUntil(() => gotFocus.Count >= 1));
                recorder.Require("FocusManager.LostFocus raised", WaitUntil(() => lostFocus.Count >= 1));
            }
            finally
            {
                UIExecutor.Execute(() =>
                {
                    FocusManager.GotFocus -= gotFocusHandler;
                    FocusManager.LostFocus -= lostFocusHandler;
                });
            }

            // SplitView raises PaneClosing before it closes an open pane.
            var paneClosing = new EventCounter();
            UIExecutor.Execute(() =>
            {
                splitView.PaneClosing += (s, e) => { recorder.ReadMembers(e, "SplitViewPaneClosingEventArgs"); paneClosing.Signal(); };
                splitView.IsPaneOpen = false;
            });
            recorder.Require("SplitView.PaneClosing raised", WaitUntil(() => paneClosing.Count >= 1));

            // Handled = true keeps the clipboard untouched; the args are read before that.
            var clipboard = new EventCounter();
            UIExecutor.Execute(() =>
            {
                textBox.CopyingToClipboard += (s, e) => { recorder.ReadMembers(e, "TextControlCopyingToClipboardEventArgs"); e.Handled = true; clipboard.Signal(); };
                textBox.CuttingToClipboard += (s, e) => { recorder.ReadMembers(e, "TextControlCuttingToClipboardEventArgs"); e.Handled = true; clipboard.Signal(); };
                textBox.Paste += (s, e) => { recorder.ReadMembers(e, "TextControlPasteEventArgs"); e.Handled = true; clipboard.Signal(); };
                textBox.SelectAll();
                recorder.Run("TextBox.CopySelectionToClipboard", () => textBox.CopySelectionToClipboard());
                recorder.Run("TextBox.CutSelectionToClipboard", () => textBox.CutSelectionToClipboard());
                recorder.Run("TextBox.PasteFromClipboard", () => textBox.PasteFromClipboard());
            });
            recorder.Require("TextBox clipboard events raised", WaitUntil(() => clipboard.Count >= 3));

            // CompositionTarget.Rendering passes a RenderingEventArgs as its object argument.
            var rendering = new EventCounter();
            EventHandler<object> renderingHandler = (s, e) =>
            {
                if (rendering.Count == 0)
                {
                    recorder.ReadMembers(e, "RenderingEventArgs");
                }
                rendering.Signal();
            };
            UIExecutor.Execute(() => CompositionTarget.Rendering += renderingHandler);
            try
            {
                UIExecutor.Execute(() => first.Width = 101);
                recorder.Require("CompositionTarget.Rendering raised", WaitUntil(() => rendering.Count >= 1));
            }
            finally
            {
                UIExecutor.Execute(() => CompositionTarget.Rendering -= renderingHandler);
            }


            // Removing an item makes the legacy item container generator raise ItemsChanged with the old position.
            var itemsChanged = new EventCounter();
            UIExecutor.Execute(() =>
            {
                generatorList.ItemContainerGenerator.ItemsChanged += (s, e) => { recorder.ReadMembers(e, "ItemsChangedEventArgs"); itemsChanged.Signal(); };
                generatorList.Items.RemoveAt(1);
            });
            recorder.Require("ItemContainerGenerator.ItemsChanged raised", WaitUntil(() => itemsChanged.Count >= 1));

            // Scrolling a virtualizing list cleans up the containers that leave the viewport.
            var cleanUp = new EventCounter();
            UIExecutor.Execute(() =>
            {
                if (recorder.Require("ListBox items panel is a VirtualizingStackPanel", virtualizedList.ItemsPanelRoot is VirtualizingStackPanel))
                {
                    ((VirtualizingStackPanel)virtualizedList.ItemsPanelRoot).CleanUpVirtualizedItemEvent += (s, e) =>
                    {
                        if (cleanUp.Count == 0)
                        {
                            recorder.ReadMembers(e, "CleanUpVirtualizedItemEventArgs");
                        }
                        cleanUp.Signal();
                    };
                    virtualizedList.ScrollIntoView(virtualizedList.Items[199]);
                }
            });
            recorder.Require("VirtualizingStackPanel.CleanUpVirtualizedItemEvent raised", WaitUntil(() => cleanUp.Count >= 1));

            VerifyContentDialogClosedArgs(recorder);
            VerifyDownloadProgressArgs(recorder);

            recorder.Report(minimumPassed: 40, requiredLabels: new[]
            {
                "CanExecuteRequestedEventArgs", "ExecuteRequestedEventArgs", "FocusManagerGotFocusEventArgs", "FocusManagerLostFocusEventArgs",
                "SplitViewPaneClosingEventArgs", "TextControlCopyingToClipboardEventArgs", "TextControlCuttingToClipboardEventArgs",
                "TextControlPasteEventArgs", "RenderingEventArgs", "ItemsChangedEventArgs",
                "CleanUpVirtualizedItemEventArgs", "ContentDialogClosedEventArgs", "DownloadProgressEventArgs",
            });
        }

        [TestMethod]
        [TestProperty("IsolationLevel", "Method")]
        [Description("Event args of mouse and keyboard driven events (pointer, keyboard accelerator, editable ComboBox submit) and the ToggleSwitch drag answer every public property.")]
        public void VerifyScenarioInputEventArgsMembers()
        {
            var recorder = new ScenarioRecorder("InputEventArgs");

            Border pointerTarget = null;
            Button acceleratorOwner = null;
            KeyboardAccelerator accelerator = null;
            ComboBox comboBox = null;
            ToggleSwitch toggleSwitch = null;
            UIExecutor.Execute(() =>
            {
                pointerTarget = new Border { Width = 120, Height = 40, Background = new SolidColorBrush(Microsoft.UI.Colors.Gray) };
                accelerator = new KeyboardAccelerator { Key = global::Windows.System.VirtualKey.A, Modifiers = global::Windows.System.VirtualKeyModifiers.Control };
                acceleratorOwner = new Button { Content = "accelerator" };
                acceleratorOwner.KeyboardAccelerators.Add(accelerator);
                comboBox = new ComboBox { IsEditable = true, Width = 160 };
                comboBox.Items.Add("one");
                // A template with the optional SwitchCurtain part (the default template has none), so a knob drag also
                // moves the curtain.
                toggleSwitch = (ToggleSwitch)XamlReader.Load(
                    $@"<ToggleSwitch xmlns='{PresentationXmlns}' xmlns:x='{XamlXmlns}'>
                         <ToggleSwitch.Template>
                           <ControlTemplate TargetType='ToggleSwitch'>
                             <Grid Width='160' Height='40' Background='Transparent'>
                               <Border x:Name='SwitchCurtainBounds' Width='80' HorizontalAlignment='Left'>
                                 <Border x:Name='SwitchCurtain' Width='80' Background='Gray'>
                                   <Border.RenderTransform><TranslateTransform/></Border.RenderTransform>
                                 </Border>
                               </Border>
                               <Border x:Name='SwitchKnobBounds' Width='80' HorizontalAlignment='Left'>
                                 <Border x:Name='SwitchKnob' Width='20' Height='20' HorizontalAlignment='Left' Background='Black'>
                                   <Border.RenderTransform><TranslateTransform/></Border.RenderTransform>
                                 </Border>
                               </Border>
                               <Thumb x:Name='SwitchThumb' Width='80' HorizontalAlignment='Left' Opacity='0'/>
                             </Grid>
                           </ControlTemplate>
                         </ToggleSwitch.Template>
                       </ToggleSwitch>");
                var root = new StackPanel();
                foreach (UIElement element in new UIElement[] { pointerTarget, acceleratorOwner, comboBox, toggleSwitch })
                {
                    root.Children.Add(element);
                }
                TestServices.WindowHelper.WindowContent = root;
            });
            TestServices.WindowHelper.WaitForIdle();

            var pointerEntered = new EventCounter();
            UIExecutor.Execute(() => pointerTarget.PointerEntered += (s, e) =>
            {
                if (pointerEntered.Count == 0)
                {
                    recorder.ReadMembers(e.Pointer, "Pointer");
                }
                pointerEntered.Signal();
            });
            TestServices.InputHelper.MoveMouse(pointerTarget);
            recorder.Require("PointerEntered raised", WaitUntil(() => pointerEntered.Count >= 1));

            var invoked = new EventCounter();
            UIExecutor.Execute(() => accelerator.Invoked += (s, e) => { recorder.ReadMembers(e, "KeyboardAcceleratorInvokedEventArgs"); invoked.Signal(); });
            FocusHelper.EnsureFocus(acceleratorOwner, FocusState.Keyboard);
            TestServices.KeyboardHelper.PressKeySequence("$d$_ctrlscan#$d$_a#$u$_a#$u$_ctrlscan");
            recorder.Require("KeyboardAccelerator.Invoked raised", WaitUntil(() => invoked.Count >= 1));

            var submitted = new EventCounter();
            UIExecutor.Execute(() => comboBox.TextSubmitted += (s, e) => { recorder.ReadMembers(e, "ComboBoxTextSubmittedEventArgs"); submitted.Signal(); });
            FocusHelper.EnsureFocus(comboBox, FocusState.Keyboard);
            TestServices.KeyboardHelper.PressKeySequence("xyz");
            TestServices.KeyboardHelper.Enter();
            recorder.Require("ComboBox.TextSubmitted raised", WaitUntil(() => submitted.Count >= 1));

            // Dragging the thumb of the curtain template updates the curtain/knob offsets of the ToggleSwitch TemplateSettings.
            FrameworkElement thumb = null;
            UIExecutor.Execute(() => thumb = FindDescendantByName(toggleSwitch, "SwitchThumb") as FrameworkElement);
            if (recorder.Require("ToggleSwitch SwitchThumb template part found", thumb != null))
            {
                try
                {
                    TestServices.InputHelper.MouseDrag(thumb, 0, 0, thumb, 30, 0, MouseButton.Left);
                }
                finally
                {
                    TestServices.InputHelper.MouseButtonUp(thumb, 30, 0, MouseButton.Left);
                }
                TestServices.WindowHelper.WaitForIdle();
                UIExecutor.Execute(() => ReadTemplateSettings(recorder, toggleSwitch, "ToggleSwitch (dragged)"));
            }

            recorder.Report(minimumPassed: 8, requiredLabels: new[]
            {
                "Pointer", "KeyboardAcceleratorInvokedEventArgs", "ComboBoxTextSubmittedEventArgs", "ToggleSwitch (dragged).TemplateSettings",
            });
        }

        [TestMethod]
        [TestProperty("IsolationLevel", "Method")]
        [Description("Frame navigation with an app NavigationTransitionInfo raises Navigating/Navigated args that answer every public property, and the navigation state of that history can be serialized.")]
        public void VerifyScenarioNavigationEventArgsAndTransitionState()
        {
            var recorder = new ScenarioRecorder("Navigation");
            var navigated = new EventCounter();
            Frame frame = null;
            SweepNavigationTransitionInfo transitionInfo = null;
            UIExecutor.Execute(() =>
            {
                frame = new Frame();
                transitionInfo = new SweepNavigationTransitionInfo();
                frame.Navigating += (s, e) => recorder.ReadMembers(e, "NavigatingCancelEventArgs");
                frame.Navigated += (s, e) => { recorder.ReadMembers(e, "NavigationEventArgs"); navigated.Signal(); };
                TestServices.WindowHelper.WindowContent = frame;
            });
            TestServices.WindowHelper.WaitForIdle();

            UIExecutor.Execute(() => recorder.Run("Frame.Navigate(Page, transition)", () => frame.Navigate(typeof(Page), "first", transitionInfo)));
            recorder.Require("Frame.Navigated raised", WaitUntil(() => navigated.Count >= 1));
            UIExecutor.Execute(() => recorder.Run("Frame.Navigate(Page, transition) again", () => frame.Navigate(typeof(Page), "second", transitionInfo)));
            recorder.Require("Frame.Navigated raised twice", WaitUntil(() => navigated.Count >= 2));

            string state = null;
            UIExecutor.Execute(() => recorder.Run("Frame.GetNavigationState", () => state = frame.GetNavigationState()));
            recorder.Require("GetNavigationState returned a state", !string.IsNullOrEmpty(state));
            recorder.Report(minimumPassed: 10, requiredLabels: new[] { "NavigatingCancelEventArgs", "NavigationEventArgs" });
        }

        [TestMethod]
        [TestProperty("IsolationLevel", "Method")]
        [Description("A mouse drag from a CanDrag element onto an AllowDrop element raises DragStarting/DragEnter/DragOver/Drop args that answer every public property and accept their own values back; the internal deferral target of DragStartingEventArgs rejects a null source.")]
        public void VerifyScenarioDragDropEventArgsMembers()
        {
            var recorder = new ScenarioRecorder("DragDropEventArgs");
            var dragStarting = new EventCounter();
            var dragEnter = new EventCounter();
            var drop = new EventCounter();
            var dropCompleted = new EventCounter();
            Border source = null, target = null;
            UIExecutor.Execute(() =>
            {
                source = new Border { Width = 80, Height = 80, CanDrag = true, Background = new SolidColorBrush(Microsoft.UI.Colors.Gray) };
                target = new Border { Width = 80, Height = 80, AllowDrop = true, Background = new SolidColorBrush(Microsoft.UI.Colors.Gray), Margin = new Thickness(40, 0, 0, 0) };
                source.DragStarting += (s, e) =>
                {
                    recorder.ReadMembers(e, "DragStartingEventArgs");
                    recorder.Run("DragStartingEventArgs.Data.SetText", () => e.Data.SetText("sweep"));
                    // The internal IDragOperationDeferralTarget.SetAcceptedOperation (slot 8) rejects a null source.
                    recorder.Run("DragStartingEventArgs IDragOperationDeferralTarget.SetAcceptedOperation(null)", () =>
                    {
                        int hr = CallSlotWithInt32(e, IID_IDragOperationDeferralTarget, 8, IntPtr.Zero, 0);
                        recorder.Require($"SetAcceptedOperation(null) returned 0x{hr:X8}, expected E_INVALIDARG", hr == InspectableAbiHelper.E_INVALIDARG);
                    });
                    dragStarting.Signal();
                };
                source.DropCompleted += (s, e) => { recorder.ReadMembers(e, "DropCompletedEventArgs"); dropCompleted.Signal(); };
                target.DragEnter += (s, e) =>
                {
                    if (dragEnter.Count == 0)
                    {
                        recorder.ReadMembers(e, "DragEventArgs (enter)");
                    }
                    e.AcceptedOperation = global::Windows.ApplicationModel.DataTransfer.DataPackageOperation.Copy;
                    dragEnter.Signal();
                };
                target.DragOver += (s, e) => e.AcceptedOperation = global::Windows.ApplicationModel.DataTransfer.DataPackageOperation.Copy;
                target.Drop += (s, e) => { recorder.ReadMembers(e, "DragEventArgs (drop)"); drop.Signal(); };
                var root = new StackPanel { Orientation = Orientation.Horizontal };
                root.Children.Add(source);
                root.Children.Add(target);
                TestServices.WindowHelper.WindowContent = root;
            });
            TestServices.WindowHelper.WaitForIdle();

            try
            {
                TestServices.InputHelper.MouseDrag(source, 0, 0, target, 0, 0, MouseButton.Left);
                recorder.Require("DragStarting raised", WaitUntil(() => dragStarting.Count >= 1));
                recorder.Require("DragEnter raised on the drop target", WaitUntil(() => dragEnter.Count >= 1));
            }
            finally
            {
                TestServices.InputHelper.MouseButtonUp(target, 0, 0, MouseButton.Left);
            }
            // DropCompleted can report DropResult=None without the target's Drop handler running, so require Drop itself.
            recorder.Require("Drop raised on the drop target", WaitUntil(() => drop.Count >= 1));
            recorder.Require("DropCompleted raised on the drag source", WaitUntil(() => dropCompleted.Count >= 1));

            recorder.Report(minimumPassed: 10, requiredLabels: new[] { "DragStartingEventArgs", "DragEventArgs (enter)", "DragEventArgs (drop)", "DropCompletedEventArgs" });
        }

        [TestMethod]
        [TestProperty("IsolationLevel", "Method")]
        [Description("A secondary desktop Window raises Activated, SizeChanged, VisibilityChanged and Closed args that answer every public property and accept Handled back.")]
        public void VerifyScenarioWindowEventArgsMembers()
        {
            var recorder = new ScenarioRecorder("WindowEventArgs");
            var activated = new EventCounter();
            var sizeChanged = new EventCounter();
            var visibilityChanged = new EventCounter();
            var closed = new EventCounter();
            Window window = null;
            try
            {
                UIExecutor.Execute(() =>
                {
                    window = new Window { Content = new Grid() };
                    window.Activated += (s, e) => { recorder.ReadMembers(e, "WindowActivatedEventArgs"); activated.Signal(); };
                    window.SizeChanged += (s, e) => { recorder.ReadMembers(e, "WindowSizeChangedEventArgs"); sizeChanged.Signal(); };
                    window.VisibilityChanged += (s, e) => { recorder.ReadMembers(e, "WindowVisibilityChangedEventArgs"); visibilityChanged.Signal(); };
                    window.Closed += (s, e) => { recorder.ReadMembers(e, "WindowEventArgs"); closed.Signal(); };
                    window.Activate();
                });
                recorder.Require("Window.Activated raised", WaitUntil(() => activated.Count >= 1));

                UIExecutor.Execute(() => window.AppWindow.Resize(new global::Windows.Graphics.SizeInt32 { Width = 420, Height = 330 }));
                recorder.Require("Window.SizeChanged raised", WaitUntil(() => sizeChanged.Count >= 1));

                UIExecutor.Execute(() => window.AppWindow.Hide());
                recorder.Require("Window.VisibilityChanged raised", WaitUntil(() => visibilityChanged.Count >= 1));
            }
            finally
            {
                if (window != null)
                {
                    UIExecutor.Execute(() => window.Close());
                    WaitUntil(() => closed.Count >= 1);
                }
                TestServicesExtensions.EnsureForegroundWindow();
            }
            recorder.Require("Window.Closed raised", closed.Count >= 1);
            recorder.Report(minimumPassed: 8, requiredLabels: new[]
            {
                "WindowActivatedEventArgs", "WindowSizeChangedEventArgs", "WindowVisibilityChangedEventArgs",
            });
        }

        [TestMethod]
        [TestProperty("IsolationLevel", "Method")]
        [Description("C# subclasses of composable classes (GeneralTransform, MarkupExtension, ContentPresenter, ContentControl) get their overrides called by the framework and can call the default implementations of the generated overridable members.")]
        public void VerifyScenarioComposedOverrides()
        {
            var recorder = new ScenarioRecorder("ComposedOverrides");

            UIExecutor.Execute(() =>
            {
                var transform = new SweepGeneralTransform();
                // CsWinRT does not route the InverseCore property override, so Inverse reaches the composed branch and then
                // the abstract default; the two method overrides are called.
                recorder.Expect("GeneralTransform.Inverse (composed)", InspectableAbiHelper.E_NOTIMPL, () => { GeneralTransform unused = transform.Inverse; });
                recorder.Run("GeneralTransform.TransformBounds (composed)", () => transform.TransformBounds(new Rect(1, 2, 3, 4)));
                recorder.Run("GeneralTransform.TryTransform (composed)", () => transform.TryTransform(new Point(1, 2), out Point unused));
                recorder.Require($"GeneralTransform method overrides called ({transform.CoreCalls})", transform.CoreCalls == 2);
                foreach (KeyValuePair<string, int> result in transform.DefaultResults)
                {
                    recorder.Require($"GeneralTransform.{result.Key} default returned 0x{result.Value:X8}, expected E_NOTIMPL", result.Value == InspectableAbiHelper.E_NOTIMPL);
                }

                var extension = new SweepMarkupExtension();
                recorder.Run("MarkupExtension.ProvideValue (default)", () => extension.CallDefaultProvideValue());
                recorder.Expect("MarkupExtension.ProvideValue(null service provider)", InspectableAbiHelper.E_INVALIDARG, () => extension.CallDefaultProvideValueWithProvider());

                var peerHost = new SweepAutomationPeerHost();
                recorder.Run("UIElement.OnCreateAutomationPeer (default)", () => peerHost.CallDefaultOnCreateAutomationPeer());
            });

            SweepContentPresenter presenter = null;
            UIExecutor.Execute(() =>
            {
                presenter = new SweepContentPresenter { Content = "content" };
                TestServices.WindowHelper.WindowContent = presenter;
            });
            TestServices.WindowHelper.WaitForIdle();
            UIExecutor.Execute(() => presenter.ContentTemplateSelector = new DataTemplateSelector());
            TestServices.WindowHelper.WaitForIdle();
            recorder.Require("ContentPresenter.OnContentTemplateSelectorChanged override called", presenter.SelectorChanges > 0);
            recorder.Report(minimumPassed: 10, requiredLabels: Array.Empty<string>());
        }

        [TestMethod]
        [TestProperty("IsolationLevel", "Method")]
        [Description("Generated members that need a specific object state or argument: ListViewBase.IsDragSource, PrintDocument page methods outside a print job, EventTrigger.RoutedEvent validation, SymbolIcon.Symbol, PointHelper, CollectionViewSource live-shaping members, LinearGradientBrush properties and angle constructor, XamlIsland.SystemBackdrop, AppBarElementContainer.UseOverflowStyle, conditional-XAML predicates, automation peer owners/items and ConnectedAnimation.Configuration.")]
        public void VerifyScenarioDirectMemberCalls()
        {
            var recorder = new ScenarioRecorder("DirectMemberCalls");

            UIExecutor.Execute(() =>
            {
                var listView = new ListView();
                recorder.Run("ListViewBase.IsDragSource", () => listView.IsDragSource());

                // Outside a print job AddPage rejects a null visual before it reaches the print target; AddPagesComplete
                // and InvalidatePreview are no-ops.
                var printDocument = new PrintDocument();
                recorder.Expect("PrintDocument.AddPage(null)", InspectableAbiHelper.E_INVALIDARG, () => printDocument.AddPage(null));
                recorder.Run("PrintDocument.AddPagesComplete", () => printDocument.AddPagesComplete());
                recorder.Run("PrintDocument.InvalidatePreview", () => printDocument.InvalidatePreview());

                // The core EventTrigger only accepts the Loaded event, which has no public RoutedEvent identifier.
                var trigger = new EventTrigger();
                recorder.Expect("EventTrigger.RoutedEvent = Tapped", InspectableAbiHelper.E_INVALIDARG, () => trigger.RoutedEvent = UIElement.TappedEvent);

                var symbolIcon = new SymbolIcon();
                recorder.Run("SymbolIcon.Symbol = Accept", () => symbolIcon.Symbol = Symbol.Accept);
                recorder.Require("SymbolIcon.Symbol round-trips", symbolIcon.Symbol == Symbol.Accept);

                recorder.Run("PointHelper.FromCoordinates", () => recorder.Require("PointHelper.FromCoordinates value", PointHelper.FromCoordinates(3, 4) == new Point(3, 4)));

                recorder.Run("CollectionViewSource.IsLiveFilteringRequestedProperty", () => recorder.Require("IsLiveFilteringRequestedProperty", CollectionViewSource.IsLiveFilteringRequestedProperty != null));
                recorder.Run("CollectionViewSource.IsLiveGroupingRequestedProperty", () => recorder.Require("IsLiveGroupingRequestedProperty", CollectionViewSource.IsLiveGroupingRequestedProperty != null));
                recorder.ReadMembers(new CollectionViewSource(), "CollectionViewSource");
                recorder.ReadMembers(new LinearGradientBrush(), "LinearGradientBrush");
                recorder.Run("LinearGradientBrush(stops, angle)", () => recorder.Require("LinearGradientBrush(stops, angle) keeps its stops",
                    new LinearGradientBrush(new GradientStopCollection { new GradientStop { Offset = 0 }, new GradientStop { Offset = 1 } }, 45).GradientStops.Count == 2));

                var island = new XamlIsland();
                try
                {
                    recorder.Run("XamlIsland.SystemBackdrop", () => { SystemBackdrop unused = island.SystemBackdrop; });
                }
                finally
                {
                    island.Dispose();
                }

                var overflowElement = (ICommandBarOverflowElement)new AppBarElementContainer();
                recorder.Run("AppBarElementContainer.UseOverflowStyle", () => overflowElement.UseOverflowStyle = !overflowElement.UseOverflowStyle);

                // Conditional-XAML predicates are DependencyObjects that the parser also creates as object elements; their
                // internal IXamlPredicate.Evaluate rejects null arguments.
                foreach (string predicate in new[] { "IsApiContractPresent", "IsApiContractNotPresent", "IsPropertyPresent", "IsPropertyNotPresent" })
                {
                    object instance = null;
                    if (recorder.Run($"XamlReader.Load({predicate})", () => instance = XamlReader.Load($"<{predicate} xmlns='{PresentationXmlns}'/>")))
                    {
                        recorder.Run($"{predicate}.Evaluate(null, result)", () => recorder.Require($"{predicate}: Evaluate rejects null arguments",
                            EvaluatePredicateWithNullPointer(instance, nullArguments: true) == InspectableAbiHelper.E_INVALIDARG));
                        recorder.Run($"{predicate}.Evaluate(arguments, null)", () => recorder.Require($"{predicate}: Evaluate rejects a null result pointer",
                            EvaluatePredicateWithNullPointer(instance, nullArguments: false) == InspectableAbiHelper.E_INVALIDARG));
                    }
                }
            });

            ListView itemsList = null;
            Border animationSource = null;
            UIExecutor.Execute(() =>
            {
                itemsList = new ListView { Height = 120 };
                itemsList.Items.Add("alpha");
                itemsList.Items.Add("beta");
                animationSource = new Border { Width = 40, Height = 40, Background = new SolidColorBrush(Microsoft.UI.Colors.Gray) };
                TestServices.WindowHelper.WindowContent = new StackPanel { Children = { itemsList, animationSource } };
            });
            TestServices.WindowHelper.WaitForIdle();

            UIExecutor.Execute(() =>
            {
                var listPeer = (FrameworkElementAutomationPeer)FrameworkElementAutomationPeer.CreatePeerForElement(itemsList);
                recorder.Require("FrameworkElementAutomationPeer.Owner is the list", listPeer.Owner == itemsList);
                int itemPeers = 0;
                foreach (AutomationPeer child in listPeer.GetChildren() ?? new List<AutomationPeer>())
                {
                    if (child is ItemAutomationPeer itemPeer)
                    {
                        itemPeers++;
                        recorder.Run("ItemAutomationPeer.Item", () => recorder.Require("ItemAutomationPeer.Item is a list item", itemPeer.Item is string));
                        // ItemAutomationPeer.ItemsControlAutomationPeer is not read: reading it terminates the test host.
                    }
                }
                recorder.Require("ListView peer exposes item automation peers", itemPeers > 0);

                ConnectedAnimation animation = null;
                if (recorder.Run("ConnectedAnimationService.PrepareToAnimate", () => animation = ConnectedAnimationService.GetForCurrentView().PrepareToAnimate("sweep", animationSource)))
                {
                    // ConnectedAnimation::get_ConfigurationImpl dereferences the core configuration without a null check,
                    // so Configuration is only read after one was assigned.
                    recorder.Run("ConnectedAnimation.Configuration = Direct", () => animation.Configuration = new DirectConnectedAnimationConfiguration());
                    recorder.ReadMembers(animation, "ConnectedAnimation");
                    recorder.Run("ConnectedAnimation.Cancel", () => animation.Cancel());
                }
            });

            recorder.Report(minimumPassed: 30, requiredLabels: new[] { "CollectionViewSource", "LinearGradientBrush", "ConnectedAnimation" });
        }

        [TestMethod]
        [TestProperty("IsolationLevel", "Method")]
        [Description("Microsoft.UI.Xaml.dll serves activation factories for classes outside the public projection; ActivateInstance either creates an instance or reports E_NOTIMPL, and the DataErrorsChangedEventArgs factory creates args that keep their property name.")]
        public void VerifyScenarioNonPublicActivationFactories()
        {
            var recorder = new ScenarioRecorder("NonPublicActivationFactories");
            // Each class name is served by Microsoft.UI.Xaml.dll!DllGetActivationFactory (Factories.g.cpp) but is not a
            // public projected class, so VerifyActivationFactoryInspectableSurface never asks for it.
            var classNames = new[]
            {
                "Microsoft.UI.Xaml.WindowCreatedEventArgs",
                "Microsoft.UI.Xaml.Controls.CommandingContextChangedEventArgs",
                "Microsoft.UI.Xaml.Input.FocusedElementRemovedEventArgs",
                "Microsoft.UI.Xaml.Controls.Primitives.GeneratorPositionHelper",
                "Microsoft.UI.Xaml.Controls.InputValidationErrorEventArgs",
                "Microsoft.UI.Xaml.Controls.HasValidationErrorsChangedEventArgs",
                "Microsoft.UI.Xaml.Data.DataErrorsChangedEventArgs",
                "Microsoft.UI.Xaml.InteractionBase",
                "Microsoft.UI.Xaml.FrameworkElementEx",
                "Microsoft.UI.Xaml.PanelEx",
                "Microsoft.UI.Xaml.MediaFailedRoutedEventArgs",
                "Microsoft.UI.Xaml.UnhandledExceptionEventArgs",
            };

            UIExecutor.Execute(() =>
            {
                foreach (string className in classNames)
                {
                    int hr = InspectableAbiHelper.GetMuxActivationFactory(className, out IntPtr factory);
                    if (!recorder.Require($"{className}: DllGetActivationFactory returned 0x{hr:X8}", hr == 0 && factory != IntPtr.Zero))
                    {
                        continue;
                    }
                    try
                    {
                        int activateHr = ActivateInstance(factory, out IntPtr instance);
                        Log.Comment($"[NonPublicActivationFactories] {className}: ActivateInstance returned 0x{activateHr:X8}");
                        InspectableAbiHelper.Release(instance);
                        recorder.Require($"{className}: ActivateInstance returned 0x{activateHr:X8}", activateHr == 0 || activateHr == InspectableAbiHelper.E_NOTIMPL);
                    }
                    finally
                    {
                        InspectableAbiHelper.Release(factory);
                    }
                }

                VerifyDataErrorsChangedEventArgsFactory(recorder);

                recorder.Run("XamlSourceFocusNavigationRequest(reason)", () => new Microsoft.UI.Xaml.Hosting.XamlSourceFocusNavigationRequest(Microsoft.UI.Xaml.Hosting.XamlSourceFocusNavigationReason.First));
            });

            recorder.Report(minimumPassed: 15, requiredLabels: Array.Empty<string>());
        }

        [TestMethod]
        [TestProperty("IsolationLevel", "Method")]
        [Description("Generated members that only Microsoft.UI.Xaml.dll-internal interfaces or non-projected instances reach: the argument checks of the back-button listener, group-header mapping and scroll-info interfaces, the deferred-work shutdown of the tree builder, the automation peer of a layout transition element, a non-composed MarkupExtension, a GeneralTransform composed with a test outer object, the GroupDescription override forwarder and PrintDocument.AddPage during a print preview.")]
        public void VerifyScenarioInternalInterfaceCalls()
        {
            var recorder = new ScenarioRecorder("InternalInterfaces");
            Border transitionSource = null;
            StackPanel root = null;
            UIExecutor.Execute(() =>
            {
                transitionSource = new Border { Width = 40, Height = 40, Background = new SolidColorBrush(Microsoft.UI.Colors.Gray) };
                root = new StackPanel();
                root.Children.Add(transitionSource);
                TestServices.WindowHelper.WindowContent = root;
            });
            TestServices.WindowHelper.WaitForIdle();

            UIExecutor.Execute(() =>
            {
                // Each row QueryInterfaces a framework object for an internal interface and calls one vtable slot with a
                // null argument that the generated argument check rejects before the implementation runs.
                IntPtr nonNullArgument = InspectableAbiHelper.GetInspectable(transitionSource);
                try
                {
                    // Arguments are built from the address of a zeroed [out] slot, which the rejected call never writes.
                    var rows = new (string Label, object Target, Guid Iid, int Slot, Func<IntPtr, IntPtr[]> Arguments)[]
                    {
                        ("MediaTransportControls IBackButtonPressedListener.OnBackButtonPressed(null)", new MediaTransportControls(), IID_IBackButtonPressedListener, 6, result => new[] { IntPtr.Zero }),
                        ("ItemsControl IGroupHeaderMapping.GroupFromHeader(null, result)", new ItemsControl(), IID_IGroupHeaderMapping, 6, result => new[] { IntPtr.Zero, result }),
                        ("ItemsControl IGroupHeaderMapping.GroupFromHeader(header, null)", new ItemsControl(), IID_IGroupHeaderMapping, 6, result => new[] { nonNullArgument, IntPtr.Zero }),
                        ("ItemsControl IGroupHeaderMapping.HeaderFromGroup(null, result)", new ItemsControl(), IID_IGroupHeaderMapping, 7, result => new[] { IntPtr.Zero, result }),
                        ("ItemsControl IGroupHeaderMapping.HeaderFromGroup(group, null)", new ItemsControl(), IID_IGroupHeaderMapping, 7, result => new[] { nonNullArgument, IntPtr.Zero }),
                        ("VirtualizingStackPanel IScrollInfo.get_MinHorizontalOffset(null)", new VirtualizingStackPanel(), IID_IScrollInfo, 14, result => new[] { IntPtr.Zero }),
                        ("VirtualizingStackPanel IScrollInfo.get_MinVerticalOffset(null)", new VirtualizingStackPanel(), IID_IScrollInfo, 15, result => new[] { IntPtr.Zero }),
                    };
                    foreach (var row in rows)
                    {
                        using (var result = new OutPointer())
                        {
                            IntPtr[] arguments = row.Arguments(result.Address);
                            recorder.Run(row.Label, () =>
                            {
                                int hr = CallSlot(row.Target, row.Iid, row.Slot, arguments);
                                recorder.Require($"{row.Label} returned 0x{hr:X8}, expected E_INVALIDARG", hr == InspectableAbiHelper.E_INVALIDARG);
                            });
                        }
                    }
                }
                finally
                {
                    InspectableAbiHelper.Release(nonNullArgument);
                }

                // ITreeBuilder.ShutDownDeferredWork (slot 10) on a list without an items host has nothing to shut down.
                recorder.Run("ListView ITreeBuilder.ShutDownDeferredWork", () =>
                {
                    int hr = CallSlot(new ListView(), IID_ITreeBuilder, 10);
                    recorder.Require($"ListView ITreeBuilder.ShutDownDeferredWork returned 0x{hr:X8}", hr == 0);
                });

                // A layout transition element is a UIElement that is not a FrameworkElement, so its automation peer request
                // reaches the generated UIElement.OnCreateAutomationPeer (IUIElementOverrides slot 6).
                UIElement transitionElement = null;
                if (recorder.Run("LayoutTransitionElementUtilities.CreateLayoutTransitionElement",
                    () => transitionElement = Microsoft.UI.Xaml.Internal.LayoutTransitionElementUtilities.CreateLayoutTransitionElement(transitionSource, root)))
                {
                    try
                    {
                        using (var peer = new OutPointer())
                        {
                            int hr = CallSlot(transitionElement, IID_IUIElementOverrides, 6, peer.Address);
                            recorder.Require($"Layout transition element OnCreateAutomationPeer returned 0x{hr:X8}", hr >= 0);
                        }
                    }
                    finally
                    {
                        recorder.Run("LayoutTransitionElementUtilities.DestroyLayoutTransitionElement",
                            () => Microsoft.UI.Xaml.Internal.LayoutTransitionElementUtilities.DestroyLayoutTransitionElement(transitionSource, root, transitionElement));
                    }
                }

                VerifyNonComposedMarkupExtension(recorder);
                VerifyComposedGeneralTransformInverse(recorder);

                var groupDescription = new SweepGroupDescription();
                recorder.Run("GroupDescription.GroupNameFromItemCore (default)", () => recorder.Require("The default GroupNameFromItemCore returns null",
                    groupDescription.CallDefaultGroupNameFromItemCore("item") == null));
            });

            VerifyPreviewStageAddPage(recorder);

            recorder.Report(minimumPassed: 12, requiredLabels: Array.Empty<string>());
        }

        [TestMethod]
        [TestProperty("IsolationLevel", "Method")]
        [Description("XamlBindingHelper.ConvertValue boxes members of enum types that no projected property exposes (CollectionViewSortDirection and the framework-internal GestureModes, MarkupExtensionType, PointerDirection and TextOptions enums); storing two different boxes on an Object attached property compares them by value, and storing a box on a property of the enum's own type unboxes it.")]
        public void VerifyScenarioEnumBoxComparisons()
        {
            var recorder = new ScenarioRecorder("EnumBoxes");
            var cases = new (string TypeName, string First, string Second)[]
            {
                ("Microsoft.UI.Xaml.Data.CollectionViewSortDirection", "Ascending", "Descending"),
                ("Microsoft.UI.Xaml.Input.GestureModes", "1", "2"),
                ("Microsoft.UI.Xaml.MarkupExtensionType", "1", "2"),
                ("Microsoft.UI.Xaml.Internal.PointerDirection", "0", "1"),
                ("Microsoft.UI.Xaml.Media.TextFormattingMode", "0", "1"),
                ("Microsoft.UI.Xaml.Media.TextHintingMode", "0", "1"),
                ("Microsoft.UI.Xaml.Media.TextRenderingMode", "1", "3"),
            };

            UIExecutor.Execute(() =>
            {
                int changes = 0;
                DependencyProperty store = DependencyProperty.RegisterAttached("GeneratedApiSweepEnumBoxStore", typeof(object), typeof(GeneratedApiSurfaceSweepTests),
                    new PropertyMetadata(null, (d, e) => changes++));
                var holder = new Border();
                using (var binding = new EnumBoxStore(holder, store))
                {
                    foreach (var enumCase in cases)
                    {
                        IntPtr first = IntPtr.Zero, second = IntPtr.Zero;
                        try
                        {
                            int firstHr = binding.ConvertValue(enumCase.TypeName, enumCase.First, out first);
                            int secondHr = binding.ConvertValue(enumCase.TypeName, enumCase.Second, out second);
                            if (!recorder.Require($"{enumCase.TypeName}: ConvertValue returned 0x{firstHr:X8} / 0x{secondHr:X8}", firstHr == 0 && secondHr == 0 && first != IntPtr.Zero && second != IntPtr.Zero))
                            {
                                continue;
                            }
                            int before = changes;
                            int storeFirstHr = binding.SetValue(first);
                            int storeSecondHr = binding.SetValue(second);
                            recorder.Require($"{enumCase.TypeName}: SetValue returned 0x{storeFirstHr:X8} / 0x{storeSecondHr:X8}", storeFirstHr == 0 && storeSecondHr == 0);
                            recorder.Require($"{enumCase.TypeName}: two different members raised the changed callback {changes - before} times, expected 2", changes - before == 2);
                        }
                        finally
                        {
                            InspectableAbiHelper.Release(first);
                            InspectableAbiHelper.Release(second);
                            holder.ClearValue(store);
                        }
                    }
                }

                // Storing a box on a property of the enum's own type unboxes it through the enum's case. The properties are
                // not public; their identifiers come from Style setters, which resolve them by name.
                var typedCases = new (string TargetType, string Property, string TypeName, string Value)[]
                {
                    ("TextBlock", "TextOptions.TextFormattingMode", "Microsoft.UI.Xaml.Media.TextFormattingMode", "1"),
                    ("TextBlock", "TextOptions.TextHintingMode", "Microsoft.UI.Xaml.Media.TextHintingMode", "1"),
                    ("TextBlock", "TextOptions.TextRenderingMode", "Microsoft.UI.Xaml.Media.TextRenderingMode", "3"),
                };
                foreach (var typedCase in typedCases)
                {
                    string label = $"{typedCase.TargetType}.{typedCase.Property}";
                    DependencyObject target = null;
                    DependencyProperty property = null;
                    if (!recorder.Run($"{label}: load target and setter", () =>
                        {
                            target = (DependencyObject)XamlReader.Load($"<{typedCase.TargetType} xmlns='{PresentationXmlns}'/>");
                            var style = (Style)XamlReader.Load($"<Style xmlns='{PresentationXmlns}' TargetType='{typedCase.TargetType}'><Setter Property='{typedCase.Property}' Value='{typedCase.Value}'/></Style>");
                            property = ((Setter)style.Setters[0]).Property;
                        }))
                    {
                        continue;
                    }
                    using (var binding = new EnumBoxStore(target, property))
                    {
                        IntPtr box = IntPtr.Zero;
                        try
                        {
                            int convertHr = binding.ConvertValue(typedCase.TypeName, typedCase.Value, out box);
                            int storeHr = convertHr < 0 ? convertHr : binding.SetValue(box);
                            recorder.Require($"{label}: ConvertValue 0x{convertHr:X8}, SetValue 0x{storeHr:X8}", convertHr == 0 && storeHr == 0);
                        }
                        finally
                        {
                            InspectableAbiHelper.Release(box);
                        }
                    }
                }
            });

            recorder.Report(minimumPassed: cases.Length * 3, requiredLabels: Array.Empty<string>());
        }

        #region Scenario helpers

        private static void ReadTemplateSettings(ScenarioRecorder recorder, Control control, string label)
        {
            foreach (PropertyInfo property in control.GetType().GetProperties(BindingFlags.Public | BindingFlags.Instance)
                .Where(p => p.Name.EndsWith("TemplateSettings", StringComparison.Ordinal)))
            {
                object settings = null;
                string key = $"{label}.{property.Name}";
                if (recorder.Run(key + ":get", () => settings = property.GetValue(control)) && recorder.Require(key + " is not null", settings != null))
                {
                    recorder.ReadMembers(settings, key, writeBack: false);
                }
            }
        }

        private static void VerifyDownloadProgressArgs(ScenarioRecorder recorder)
        {
            // A 1x1 PNG written to a unique temp file and loaded through a file URI.
            string path = global::System.IO.Path.Combine(global::System.IO.Path.GetTempPath(), $"GeneratedApiSweep_{Guid.NewGuid():N}.png");
            global::System.IO.File.WriteAllBytes(path, Convert.FromBase64String("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mNkYAAAAAYAAjCB0C8AAAAASUVORK5CYII="));
            var progress = new EventCounter();
            var finished = new EventCounter();
            try
            {
                UIExecutor.Execute(() =>
                {
                    var bitmap = new Microsoft.UI.Xaml.Media.Imaging.BitmapImage();
                    bitmap.DownloadProgress += (s, e) =>
                    {
                        if (progress.Count == 0)
                        {
                            recorder.ReadMembers(e, "DownloadProgressEventArgs");
                        }
                        progress.Signal();
                    };
                    bitmap.ImageOpened += (s, e) => finished.Signal();
                    bitmap.ImageFailed += (s, e) => finished.Signal();
                    bitmap.UriSource = new Uri(path);
                    TestServices.WindowHelper.WindowContent = new Image { Source = bitmap, Width = 10, Height = 10 };
                });
                recorder.Require("BitmapImage finished loading", WaitUntil(() => finished.Count >= 1));
                recorder.Require("BitmapImage.DownloadProgress raised for the file URI", progress.Count >= 1);
            }
            finally
            {
                UIExecutor.Execute(() => TestServices.WindowHelper.WindowContent = null);
                TestServices.WindowHelper.WaitForIdle();
                try
                {
                    global::System.IO.File.Delete(path);
                }
                catch (Exception e) when (e is global::System.IO.IOException || e is UnauthorizedAccessException)
                {
                    Log.Comment($"Could not delete {path}: {e.Message}");
                }
            }
        }

        private static void VerifyContentDialogClosedArgs(ScenarioRecorder recorder)
        {
            var opened = new EventCounter();
            var closedEvents = new EventCounter();
            ContentDialog dialog = null;
            Button dialogButton = null;
            try
            {
                UIExecutor.Execute(() =>
                {
                    dialogButton = new Button { Content = "dialog" };
                    dialog = new ContentDialog { Content = dialogButton, CloseButtonText = "close", XamlRoot = ((UIElement)TestServices.WindowHelper.WindowContent).XamlRoot };
                    dialog.Opened += (s, e) => opened.Signal();
                    dialog.Closed += (s, e) => { recorder.ReadMembers(e, "ContentDialogClosedEventArgs"); closedEvents.Signal(); };
                    recorder.Run("ContentDialog.ShowAsync", () => { _ = dialog.ShowAsync(); });
                });
                if (recorder.Require("ContentDialog.Opened raised", WaitUntil(() => opened.Count >= 1)))
                {
                    ForwardKeyToContentDialogLayoutRoot(recorder, dialog, dialogButton);
                }
            }
            finally
            {
                if (dialog != null)
                {
                    UIExecutor.Execute(() => recorder.Run("ContentDialog.Hide", () => dialog.Hide()));
                }
            }
            recorder.Require("ContentDialog.Closed raised", WaitUntil(() => closedEvents.Count >= 1));
        }

        // An open ContentDialog marks keys that reach the ProcessKeyboardAccelerators event of its LayoutRoot part as handled
        // without impeding text input. A Control whose own ProcessKeyboardAccelerators handler forwards the key to that
        // LayoutRoot gets the flag back, and the Control's KeyDown processing copies it into the KeyRoutedEventArgs.
        private static void ForwardKeyToContentDialogLayoutRoot(ScenarioRecorder recorder, ContentDialog dialog, Button dialogButton)
        {
            var forwarded = new EventCounter();
            UIElement layoutRoot = null;
            bool forwarding = false;
            UIElementProcessKeyboardAcceleratorHandler handler = (s, e) =>
            {
                // TryInvokeKeyboardAccelerator raises the event on the LayoutRoot's descendants, this button included.
                if (forwarding)
                {
                    return;
                }
                forwarding = true;
                try
                {
                    recorder.Run("ContentDialog LayoutRoot.TryInvokeKeyboardAccelerator", () => layoutRoot.TryInvokeKeyboardAccelerator(e));
                    forwarded.Signal();
                }
                finally
                {
                    forwarding = false;
                }
            };
            UIExecutor.Execute(() =>
            {
                layoutRoot = FindDescendantByName(dialog, "LayoutRoot") as UIElement;
                if (layoutRoot != null)
                {
                    dialogButton.ProcessKeyboardAccelerators += handler;
                }
            });
            if (!recorder.Require("ContentDialog LayoutRoot template part found", layoutRoot != null))
            {
                return;
            }
            try
            {
                FocusHelper.EnsureFocus(dialogButton, FocusState.Keyboard);
                TestServices.KeyboardHelper.PressKeySequence("$d$_ctrlscan#$d$_q#$u$_q#$u$_ctrlscan");
                recorder.Require("ProcessKeyboardAccelerators forwarded to the ContentDialog LayoutRoot", WaitUntil(() => forwarded.Count >= 1));
            }
            finally
            {
                UIExecutor.Execute(() => dialogButton.ProcessKeyboardAccelerators -= handler);
            }
        }

        [UnmanagedFunctionPointer(CallingConvention.StdCall)]
        private delegate int ActivateInstanceFn(IntPtr self, out IntPtr instance);

        [UnmanagedFunctionPointer(CallingConvention.StdCall)]
        private delegate int CreateWithStringFn(IntPtr self, IntPtr hstring, out IntPtr instance);

        [UnmanagedFunctionPointer(CallingConvention.StdCall)]
        private delegate int GetStringFn(IntPtr self, out IntPtr hstring);

        [UnmanagedFunctionPointer(CallingConvention.StdCall)]
        private delegate int PutStringFn(IntPtr self, IntPtr hstring);

        [DllImport("combase.dll", PreserveSig = true)]
        private static extern int WindowsCreateString([MarshalAs(UnmanagedType.LPWStr)] string sourceString, int length, out IntPtr hstring);

        [DllImport("combase.dll", PreserveSig = true)]
        private static extern int WindowsDeleteString(IntPtr hstring);

        [DllImport("combase.dll", PreserveSig = true)]
        private static extern IntPtr WindowsGetStringRawBuffer(IntPtr hstring, out uint length);

        private static Delegate GetSlot(IntPtr comPointer, int slot, Type delegateType)
        {
            IntPtr vtable = Marshal.ReadIntPtr(comPointer);
            return Marshal.GetDelegateForFunctionPointer(Marshal.ReadIntPtr(vtable, slot * IntPtr.Size), delegateType);
        }

        [UnmanagedFunctionPointer(CallingConvention.StdCall)]
        private delegate int EvaluatePredicateFn(IntPtr self, IntPtr arguments, IntPtr result);

        // DirectUI::IXamlPredicate (winrtgeneratedclasses\IXamlPredicate.g.h): Evaluate is vtable slot 6.
        private static readonly Guid IID_IXamlPredicate = new Guid("9d571fda-ed2c-42c7-9f0f-e201180fbb96");

        // Calls Evaluate with either a null argument vector or a null result pointer. In the second case the argument is
        // the predicate's own (non-null) pointer: Evaluate checks the result pointer before it reads the arguments.
        private static int EvaluatePredicateWithNullPointer(object predicate, bool nullArguments)
        {
            IntPtr inspectable = InspectableAbiHelper.GetInspectable(predicate);
            try
            {
                int hr = InspectableAbiHelper.QueryInterface(inspectable, IID_IXamlPredicate, out IntPtr xamlPredicate, out IntPtr _);
                if (hr < 0)
                {
                    return hr;
                }
                try
                {
                    IntPtr result = Marshal.AllocCoTaskMem(sizeof(int));
                    try
                    {
                        return ((EvaluatePredicateFn)GetSlot(xamlPredicate, 6, typeof(EvaluatePredicateFn)))(
                            xamlPredicate, nullArguments ? IntPtr.Zero : xamlPredicate, nullArguments ? result : IntPtr.Zero);
                    }
                    finally
                    {
                        Marshal.FreeCoTaskMem(result);
                    }
                }
                finally
                {
                    InspectableAbiHelper.Release(xamlPredicate);
                }
            }
            finally
            {
                InspectableAbiHelper.Release(inspectable);
                GC.KeepAlive(predicate);
            }
        }

        // IActivationFactory::ActivateInstance is vtable slot 6 (after IUnknown and IInspectable).
        private static int ActivateInstance(IntPtr factory, out IntPtr instance)
        {
            instance = IntPtr.Zero;
            int hr = InspectableAbiHelper.QueryInterface(factory, InspectableAbiHelper.IID_IActivationFactory, out IntPtr activationFactory, out IntPtr _);
            if (hr < 0)
            {
                return hr;
            }
            try
            {
                return ((ActivateInstanceFn)GetSlot(activationFactory, 6, typeof(ActivateInstanceFn)))(activationFactory, out instance);
            }
            finally
            {
                InspectableAbiHelper.Release(activationFactory);
            }
        }

        // The class is not projected, so its factory (CreateInstance: slot 6) and default interface (get_PropertyName:
        // slot 6, put_PropertyName: slot 7) are called through the vtable with the IIDs of the internal projected interfaces.
        private static void VerifyDataErrorsChangedEventArgsFactory(ScenarioRecorder recorder)
        {
            Assembly projection = typeof(Window).Assembly;
            Type factoryInterface = projection.GetType("Microsoft.UI.Xaml.Data.IDataErrorsChangedEventArgsFactory");
            Type argsInterface = projection.GetType("Microsoft.UI.Xaml.Data.IDataErrorsChangedEventArgs");
            if (!recorder.Require("DataErrorsChangedEventArgs interfaces are in the projection", factoryInterface != null && argsInterface != null))
            {
                return;
            }
            int hr = InspectableAbiHelper.GetMuxActivationFactory("Microsoft.UI.Xaml.Data.DataErrorsChangedEventArgs", out IntPtr factory);
            if (!recorder.Require($"DataErrorsChangedEventArgs factory: 0x{hr:X8}", hr == 0))
            {
                return;
            }
            IntPtr typedFactory = IntPtr.Zero, args = IntPtr.Zero, argsInterfacePointer = IntPtr.Zero, name = IntPtr.Zero;
            try
            {
                hr = InspectableAbiHelper.QueryInterface(factory, factoryInterface.GUID, out typedFactory, out IntPtr _);
                if (!recorder.Require($"QI IDataErrorsChangedEventArgsFactory: 0x{hr:X8}", hr == 0))
                {
                    return;
                }
                Marshal.ThrowExceptionForHR(WindowsCreateString("Name", 4, out name));
                hr = ((CreateWithStringFn)GetSlot(typedFactory, 6, typeof(CreateWithStringFn)))(typedFactory, name, out args);
                if (!recorder.Require($"DataErrorsChangedEventArgs CreateInstance: 0x{hr:X8}", hr == 0 && args != IntPtr.Zero))
                {
                    return;
                }
                hr = InspectableAbiHelper.QueryInterface(args, argsInterface.GUID, out argsInterfacePointer, out IntPtr _);
                if (!recorder.Require($"QI IDataErrorsChangedEventArgs: 0x{hr:X8}", hr == 0))
                {
                    return;
                }
                recorder.Require("DataErrorsChangedEventArgs.PropertyName is the constructor argument", ReadHString(argsInterfacePointer, recorder) == "Name");
                hr = ((PutStringFn)GetSlot(argsInterfacePointer, 7, typeof(PutStringFn)))(argsInterfacePointer, IntPtr.Zero);
                recorder.Require($"DataErrorsChangedEventArgs.put_PropertyName(null): 0x{hr:X8}", hr == 0);
                recorder.Require("DataErrorsChangedEventArgs.PropertyName is empty after a null write", ReadHString(argsInterfacePointer, recorder) == string.Empty);
            }
            finally
            {
                WindowsDeleteString(name);
                InspectableAbiHelper.Release(argsInterfacePointer);
                InspectableAbiHelper.Release(args);
                InspectableAbiHelper.Release(typedFactory);
                InspectableAbiHelper.Release(factory);
            }
        }

        private static string ReadHString(IntPtr self, ScenarioRecorder recorder)
        {
            int hr = ((GetStringFn)GetSlot(self, 6, typeof(GetStringFn)))(self, out IntPtr value);
            if (!recorder.Require($"get_PropertyName: 0x{hr:X8}", hr == 0))
            {
                return null;
            }
            try
            {
                if (value == IntPtr.Zero)
                {
                    return string.Empty;
                }
                IntPtr raw = WindowsGetStringRawBuffer(value, out uint length);
                return Marshal.PtrToStringUni(raw, (int)length);
            }
            finally
            {
                WindowsDeleteString(value);
            }
        }

        // Internal (DirectUI) interfaces of Microsoft.UI.Xaml.dll (winrtgeneratedclasses\I*.g.h) and the FrameworkUdk
        // back-button listener; their methods are called through the vtable.
        private static readonly Guid IID_IBackButtonPressedListener = new Guid("9804facf-195d-5ea9-9fc0-218b11aea7eb");
        private static readonly Guid IID_IGroupHeaderMapping = new Guid("785ff7cd-7787-45bd-bc64-5fa4b48d619e");
        private static readonly Guid IID_IScrollInfo = new Guid("7a0b0a1e-b4eb-4451-88ad-98721a8d5881");
        private static readonly Guid IID_ITreeBuilder = new Guid("a28ba838-4842-42bd-abdd-8d271c1b6d3e");
        private static readonly Guid IID_IDragOperationDeferralTarget = new Guid("3fdacf14-c29f-4963-856e-ec390d1f1107");

        // Projected interfaces that the C# projection does not let a test call directly.
        private static readonly Guid IID_IUIElementOverrides = new Guid("9034f41e-ab7b-59e7-8168-50de6b689dde");
        private static readonly Guid IID_IMarkupExtensionFactory = new Guid("20651afa-5f3a-5f0c-adb1-b6551f53a6a0");
        private static readonly Guid IID_IMarkupExtensionOverrides = new Guid("a12aa575-5d31-5b68-a30f-8495412a351d");
        private static readonly Guid IID_IXamlBindingHelperStatics = new Guid("93c7dad3-f9c2-5372-84dc-9e9c4661d083");
        private static readonly Guid IID_IDependencyObject = new Guid("e7beaee7-160e-50f7-8789-d63463f979fa");
        private static readonly Guid IID_IDependencyProperty = new Guid("960eab49-9672-58a0-995b-3a42e5ea6278");
        private static readonly Guid IID_IGeneralTransformFactory = new Guid("2f1025a3-5391-5d1b-8382-3caaa1d26a96");

        // Windows SDK printing interfaces (DocumentSource.h, printpreview.h).
        private static readonly Guid IID_IPrintDocumentPageSource = new Guid("a96bb1db-172e-4667-82b5-ad97a252318f");
        private const int E_UNEXPECTED = unchecked((int)0x8000FFFF);

        [UnmanagedFunctionPointer(CallingConvention.StdCall)]
        private delegate int NoArgumentFn(IntPtr self);

        [UnmanagedFunctionPointer(CallingConvention.StdCall)]
        private delegate int OnePointerFn(IntPtr self, IntPtr first);

        [UnmanagedFunctionPointer(CallingConvention.StdCall)]
        private delegate int TwoPointerFn(IntPtr self, IntPtr first, IntPtr second);

        [UnmanagedFunctionPointer(CallingConvention.StdCall)]
        private delegate int PointerAndInt32Fn(IntPtr self, IntPtr first, int second);

        [UnmanagedFunctionPointer(CallingConvention.StdCall)]
        private delegate int CreateComposableInstanceFn(IntPtr self, IntPtr outer, out IntPtr inner, out IntPtr instance);

        // QueryInterfaces a projected object for an interface and calls one vtable slot with pointer arguments.
        private static int CallSlot(object target, Guid iid, int slot, params IntPtr[] arguments)
        {
            return CallTyped(target, iid, typed =>
            {
                switch (arguments.Length)
                {
                    case 0:
                        return ((NoArgumentFn)GetSlot(typed, slot, typeof(NoArgumentFn)))(typed);
                    case 1:
                        return ((OnePointerFn)GetSlot(typed, slot, typeof(OnePointerFn)))(typed, arguments[0]);
                    case 2:
                        return ((TwoPointerFn)GetSlot(typed, slot, typeof(TwoPointerFn)))(typed, arguments[0], arguments[1]);
                    default:
                        throw new ArgumentException($"CallSlot supports up to two arguments, got {arguments.Length}.");
                }
            });
        }

        private static int CallSlotWithInt32(object target, Guid iid, int slot, IntPtr first, int second)
        {
            return CallTyped(target, iid, typed => ((PointerAndInt32Fn)GetSlot(typed, slot, typeof(PointerAndInt32Fn)))(typed, first, second));
        }

        // Returns the QueryInterface failure, or the result of 'call' on the interface pointer.
        private static int CallTyped(object target, Guid iid, Func<IntPtr, int> call)
        {
            IntPtr inspectable = InspectableAbiHelper.GetInspectable(target);
            try
            {
                int hr = InspectableAbiHelper.QueryInterface(inspectable, iid, out IntPtr typed, out IntPtr _);
                if (hr < 0)
                {
                    return hr;
                }
                try
                {
                    return call(typed);
                }
                finally
                {
                    InspectableAbiHelper.Release(typed);
                }
            }
            finally
            {
                InspectableAbiHelper.Release(inspectable);
                GC.KeepAlive(target);
            }
        }

        // The MarkupExtension factory is aggregable, not abstract: CreateInstance without an outer object creates a
        // non-composed instance, whose default ProvideValue(serviceProvider) calls ProvideValue through the non-composed
        // branch of the generated dispatcher.
        private static void VerifyNonComposedMarkupExtension(ScenarioRecorder recorder)
        {
            int hr = InspectableAbiHelper.GetMuxActivationFactory("Microsoft.UI.Xaml.Markup.MarkupExtension", out IntPtr factory);
            if (!recorder.Require($"MarkupExtension factory: 0x{hr:X8}", hr == 0 && factory != IntPtr.Zero))
            {
                return;
            }
            IntPtr typedFactory = IntPtr.Zero, inner = IntPtr.Zero, instance = IntPtr.Zero, overrides = IntPtr.Zero;
            try
            {
                hr = InspectableAbiHelper.QueryInterface(factory, IID_IMarkupExtensionFactory, out typedFactory, out IntPtr _);
                if (!recorder.Require($"QI IMarkupExtensionFactory: 0x{hr:X8}", hr == 0))
                {
                    return;
                }
                hr = ((CreateComposableInstanceFn)GetSlot(typedFactory, 6, typeof(CreateComposableInstanceFn)))(typedFactory, IntPtr.Zero, out inner, out instance);
                if (!recorder.Require($"MarkupExtension CreateInstance without an outer object: 0x{hr:X8}", hr == 0 && instance != IntPtr.Zero))
                {
                    return;
                }
                hr = InspectableAbiHelper.QueryInterface(instance, IID_IMarkupExtensionOverrides, out overrides, out IntPtr _);
                if (!recorder.Require($"QI IMarkupExtensionOverrides: 0x{hr:X8}", hr == 0))
                {
                    return;
                }
                using (var value = new OutPointer())
                {
                    // ProvideValueWithIXamlServiceProvider (slot 7) only checks that the service provider is not null.
                    hr = ((TwoPointerFn)GetSlot(overrides, 7, typeof(TwoPointerFn)))(overrides, instance, value.Address);
                    recorder.Require($"Non-composed MarkupExtension.ProvideValue(serviceProvider): 0x{hr:X8}", hr == 0 && value.Value == IntPtr.Zero);
                }
            }
            finally
            {
                InspectableAbiHelper.Release(overrides);
                InspectableAbiHelper.Release(instance);
                InspectableAbiHelper.Release(inner);
                InspectableAbiHelper.Release(typedFactory);
                InspectableAbiHelper.Release(factory);
            }
        }

        // A composed GeneralTransform whose outer object is a test COM object: the generated get_Inverse calls the outer's
        // IGeneralTransformOverrides.get_InverseCore (CsWinRT subclasses do not route that property override).
        private static void VerifyComposedGeneralTransformInverse(ScenarioRecorder recorder)
        {
            int hr = InspectableAbiHelper.GetMuxActivationFactory("Microsoft.UI.Xaml.Media.GeneralTransform", out IntPtr factory);
            if (!recorder.Require($"GeneralTransform factory: 0x{hr:X8}", hr == 0 && factory != IntPtr.Zero))
            {
                return;
            }
            var outer = new SweepGeneralTransformOuter();
            IntPtr outerUnknown = Marshal.GetIUnknownForObject(outer);
            IntPtr typedFactory = IntPtr.Zero, inner = IntPtr.Zero, instance = IntPtr.Zero;
            try
            {
                hr = InspectableAbiHelper.QueryInterface(factory, IID_IGeneralTransformFactory, out typedFactory, out IntPtr _);
                if (!recorder.Require($"QI IGeneralTransformFactory: 0x{hr:X8}", hr == 0))
                {
                    return;
                }
                hr = ((CreateComposableInstanceFn)GetSlot(typedFactory, 6, typeof(CreateComposableInstanceFn)))(typedFactory, outerUnknown, out inner, out instance);
                if (!recorder.Require($"GeneralTransform CreateInstance with a test outer object: 0x{hr:X8}", hr == 0 && instance != IntPtr.Zero))
                {
                    return;
                }
                using (var inverse = new OutPointer())
                {
                    // IGeneralTransform.get_Inverse is slot 6.
                    hr = ((OnePointerFn)GetSlot(instance, 6, typeof(OnePointerFn)))(instance, inverse.Address);
                    recorder.Require($"Composed GeneralTransform.Inverse: 0x{hr:X8}", hr == 0 && inverse.Value == IntPtr.Zero);
                }
                recorder.Require($"The outer object's InverseCore was called {outer.InverseCoreCalls} times, expected 1", outer.InverseCoreCalls == 1);
            }
            finally
            {
                // 'instance' delegates its reference counting to the outer object; 'inner' owns the framework object.
                InspectableAbiHelper.Release(instance);
                InspectableAbiHelper.Release(inner);
                InspectableAbiHelper.Release(typedFactory);
                InspectableAbiHelper.Release(factory);
                Marshal.Release(outerUnknown);
                GC.KeepAlive(outer);
            }
        }

        // Between IPrintDocumentPageSource.GetPreviewPageCollection and MakeDocument a PrintDocument is in its preview
        // stage, where AddPage reaches the core print document and is rejected without printing. The document package
        // target is a test double; GetPreviewPageCollection is called from the test thread, as a print dialog would call
        // it from a worker thread, and the document handles it on the UI thread.
        private static void VerifyPreviewStageAddPage(ScenarioRecorder recorder)
        {
            PrintDocument printDocument = null;
            IntPtr pageSource = IntPtr.Zero;
            UIExecutor.Execute(() =>
            {
                printDocument = new PrintDocument();
                IntPtr documentSource = InspectableAbiHelper.GetInspectable(printDocument.DocumentSource);
                try
                {
                    int hr = InspectableAbiHelper.QueryInterface(documentSource, IID_IPrintDocumentPageSource, out pageSource, out IntPtr _);
                    recorder.Require($"QI IPrintDocumentPageSource: 0x{hr:X8}", hr == 0);
                }
                finally
                {
                    InspectableAbiHelper.Release(documentSource);
                }
            });
            if (pageSource == IntPtr.Zero)
            {
                return;
            }

            var packageTarget = new SweepPrintDocumentPackageTarget();
            IntPtr target = Marshal.GetComInterfaceForObject(packageTarget, typeof(ISweepPrintDocumentPackageTarget));
            try
            {
                using (var collection = new OutPointer())
                {
                    // IPrintDocumentPageSource.GetPreviewPageCollection is slot 3 (IUnknown-based interface).
                    int hr = ((TwoPointerFn)GetSlot(pageSource, 3, typeof(TwoPointerFn)))(pageSource, target, collection.Address);
                    recorder.Require($"GetPreviewPageCollection: 0x{hr:X8}", hr == 0);
                }
                recorder.Require("The PrintDocument requested the DXGI preview package target", WaitUntil(() => packageTarget.PreviewTargetRequests >= 1));
                TestServices.WindowHelper.WaitForIdle();
                UIExecutor.Execute(() => recorder.Expect("PrintDocument.AddPage(page) in the preview stage", E_UNEXPECTED, () => printDocument.AddPage(new Border())));
            }
            finally
            {
                Marshal.Release(target);
                InspectableAbiHelper.Release(pageSource);
                GC.KeepAlive(packageTarget);
            }
        }

        // A zeroed native slot for an [out] interface pointer; releases whatever the callee wrote.
        private sealed class OutPointer : IDisposable
        {
            public OutPointer()
            {
                Address = Marshal.AllocCoTaskMem(IntPtr.Size);
                Marshal.WriteIntPtr(Address, IntPtr.Zero);
            }

            public IntPtr Address { get; }

            public IntPtr Value => Marshal.ReadIntPtr(Address);

            public void Dispose()
            {
                InspectableAbiHelper.Release(Value);
                Marshal.FreeCoTaskMem(Address);
            }
        }

        [StructLayout(LayoutKind.Sequential)]
        private struct TypeNameAbi
        {
            public IntPtr Name;
            public int Kind;
        }

        [UnmanagedFunctionPointer(CallingConvention.StdCall)]
        private delegate int ConvertValueFn(IntPtr self, TypeNameAbi type, IntPtr value, out IntPtr result);

        // Converts strings to enum boxes with XamlBindingHelper.ConvertValue (IXamlBindingHelperStatics slot 11) and stores
        // them on one property of one object with IDependencyObject.SetValue (slot 7). Both run through the ABI because
        // the C# projection cannot name the framework-internal enum types nor marshal boxes of them.
        private sealed class EnumBoxStore : IDisposable
        {
            private const int TypeKindMetadata = 1;
            private readonly IntPtr _statics;
            private readonly IntPtr _holder;
            private readonly IntPtr _property;

            public EnumBoxStore(DependencyObject holder, DependencyProperty property)
            {
                Marshal.ThrowExceptionForHR(InspectableAbiHelper.GetMuxActivationFactory("Microsoft.UI.Xaml.Markup.XamlBindingHelper", out IntPtr factory));
                try
                {
                    _statics = QueryOrThrow(factory, IID_IXamlBindingHelperStatics);
                }
                finally
                {
                    InspectableAbiHelper.Release(factory);
                }
                _holder = QueryProjectedOrThrow(holder, IID_IDependencyObject);
                _property = QueryProjectedOrThrow(property, IID_IDependencyProperty);
            }

            public int ConvertValue(string typeName, string text, out IntPtr box)
            {
                box = IntPtr.Zero;
                int hr = WindowsCreateString(typeName, typeName.Length, out IntPtr name);
                if (hr < 0)
                {
                    return hr;
                }
#if CSWINRT3_0
                IntPtr value;
                unsafe
                {
                    value = (IntPtr)global::WindowsRuntime.InteropServices.WindowsRuntimeMarshal.ConvertToUnmanaged(text);
                }
#else
                IntPtr value = global::WinRT.MarshalInspectable<object>.FromManaged(text);
#endif
                try
                {
                    var type = new TypeNameAbi { Name = name, Kind = TypeKindMetadata };
                    return ((ConvertValueFn)GetSlot(_statics, 11, typeof(ConvertValueFn)))(_statics, type, value, out box);
                }
                finally
                {
#if CSWINRT3_0
                    InspectableAbiHelper.Release(value);
#else
                    global::WinRT.MarshalInspectable<object>.DisposeAbi(value);
#endif
                    WindowsDeleteString(name);
                }
            }

            public int SetValue(IntPtr value) => ((TwoPointerFn)GetSlot(_holder, 7, typeof(TwoPointerFn)))(_holder, _property, value);

            public void Dispose()
            {
                InspectableAbiHelper.Release(_property);
                InspectableAbiHelper.Release(_holder);
                InspectableAbiHelper.Release(_statics);
            }

            private static IntPtr QueryProjectedOrThrow(object projected, Guid iid)
            {
                IntPtr inspectable = InspectableAbiHelper.GetInspectable(projected);
                try
                {
                    return QueryOrThrow(inspectable, iid);
                }
                finally
                {
                    InspectableAbiHelper.Release(inspectable);
                }
            }

            private static IntPtr QueryOrThrow(IntPtr pointer, Guid iid)
            {
                Marshal.ThrowExceptionForHR(InspectableAbiHelper.QueryInterface(pointer, iid, out IntPtr typed, out IntPtr _));
                return typed;
            }
        }

        private static DependencyObject FindDescendantByName(DependencyObject root, string name)
        {
            int count = VisualTreeHelper.GetChildrenCount(root);
            for (int i = 0; i < count; i++)
            {
                DependencyObject child = VisualTreeHelper.GetChild(root, i);
                if (child is FrameworkElement element && element.Name == name)
                {
                    return child;
                }
                DependencyObject match = FindDescendantByName(child, name);
                if (match != null)
                {
                    return match;
                }
            }
            return null;
        }

        // Polls with a bound, letting the UI thread go idle between checks.
        private static bool WaitUntil(Func<bool> condition)
        {
            DateTime deadline = DateTime.UtcNow + ScenarioEventTimeout;
            while (!condition())
            {
                if (DateTime.UtcNow >= deadline)
                {
                    return false;
                }
                TestServices.WindowHelper.WaitForIdle();
                Thread.Sleep(50);
            }
            return true;
        }

        private sealed class EventCounter
        {
            private int _count;

            public int Count => Volatile.Read(ref _count);

            public void Signal() => Interlocked.Increment(ref _count);
        }

        // Collects per-entry outcomes from the test and UI threads; Report logs them and fails on any unexpected result.
        private sealed class ScenarioRecorder
        {
            private readonly string _scenario;
            private readonly object _lock = new object();
            private readonly List<string> _failures = new List<string>();
            private readonly HashSet<string> _labels = new HashSet<string>(StringComparer.Ordinal);
            private int _passed;

            public ScenarioRecorder(string scenario)
            {
                _scenario = scenario;
            }

            // Reads every public property declared by the object's runtime class; settable ones are written back with
            // the value just read. A member of a feature interface ("I<Type>...Feature_<name>") whose feature is not
            // enabled in this build fails the interface cast (E_NOINTERFACE); that is logged, not counted as a failure.
            public void ReadMembers(object instance, string label, bool writeBack = true)
            {
                // Called from event handlers: nothing may escape to the framework.
                Run(label + ":read", () => ReadMembersCore(instance, label, writeBack));
            }

            private void ReadMembersCore(object instance, string label, bool writeBack)
            {
                if (!Require($"{label}: instance is not null", instance != null))
                {
                    return;
                }
                HashSet<string> featureGated = GetFeatureGatedMembers(instance.GetType());
                foreach (PropertyInfo property in instance.GetType().GetProperties(BindingFlags.Public | BindingFlags.Instance | BindingFlags.DeclaredOnly)
                    .Where(p => p.GetIndexParameters().Length == 0 && p.GetMethod != null && p.GetMethod.IsPublic)
                    .OrderBy(p => p.Name, StringComparer.Ordinal))
                {
                    string key = $"{label}.{property.Name}";
                    object value = null;
                    if (featureGated.Contains(property.Name))
                    {
                        Exception featureError = CatchException(() => value = property.GetValue(instance));
                        if (featureError is InvalidCastException)
                        {
                            Log.Comment($"[{_scenario}] not exercised: {key} - its feature interface is not implemented in this build");
                            continue;
                        }
                        if (!Require($"{key}:get: unexpected {DescribeException(featureError)}", featureError == null))
                        {
                            continue;
                        }
                    }
                    else if (!Run(key + ":get", () => value = property.GetValue(instance)))
                    {
                        continue;
                    }
                    if (writeBack && property.SetMethod != null && property.SetMethod.IsPublic)
                    {
                        Run(key + ":set", () => property.SetValue(instance, value));
                    }
                }
                lock (_lock)
                {
                    _labels.Add(label);
                }
            }

            private static readonly Dictionary<Type, HashSet<string>> s_featureGatedMembers = new Dictionary<Type, HashSet<string>>();

            // The projection references types that are not loadable in the test process; keep the loadable ones.
            private static readonly Dictionary<Assembly, Type[]> s_loadableTypes = new Dictionary<Assembly, Type[]>();

            private static Type[] GetLoadableTypes(Assembly assembly)
            {
                lock (s_loadableTypes)
                {
                    if (!s_loadableTypes.TryGetValue(assembly, out Type[] types))
                    {
                        try
                        {
                            types = assembly.GetTypes();
                        }
                        catch (ReflectionTypeLoadException e)
                        {
                            types = e.Types.Where(t => t != null).ToArray();
                        }
                        s_loadableTypes.Add(assembly, types);
                    }
                    return types;
                }
            }

            private static HashSet<string> GetFeatureGatedMembers(Type type)
            {
                lock (s_featureGatedMembers)
                {
                    if (s_featureGatedMembers.TryGetValue(type, out HashSet<string> cached))
                    {
                        return cached;
                    }
                }
                var members = new HashSet<string>(StringComparer.Ordinal);
                string prefix = "I" + type.Name;
                foreach (Type featureInterface in GetLoadableTypes(type.Assembly).Where(t => t.IsInterface && t.Namespace == type.Namespace &&
                    t.Name.StartsWith(prefix, StringComparison.Ordinal) && t.Name.Contains("Feature_")))
                {
                    foreach (MemberInfo member in featureInterface.GetMembers(BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.Instance | BindingFlags.DeclaredOnly))
                    {
                        members.Add(member.Name);
                    }
                }
                lock (s_featureGatedMembers)
                {
                    s_featureGatedMembers[type] = members;
                }
                return members;
            }

            public bool Run(string key, Action action)
            {
                if (!key.EndsWith(":get", StringComparison.Ordinal) && !key.EndsWith(":set", StringComparison.Ordinal))
                {
                    Log.Comment($"[{_scenario}] {key}");
                }
                Exception error = CatchException(action);
                lock (_lock)
                {
                    if (error == null)
                    {
                        _passed++;
                        return true;
                    }
                    _failures.Add($"{key}: unexpected {DescribeException(error)}");
                    return false;
                }
            }

            public void Expect(string key, int expectedHResult, Action action)
            {
                Exception error = CatchException(action);
                Require($"{key}: expected 0x{expectedHResult:X8}, got {DescribeException(error)}", error != null && error.HResult == expectedHResult);
            }

            public bool Require(string description, bool condition)
            {
                lock (_lock)
                {
                    if (condition)
                    {
                        _passed++;
                    }
                    else
                    {
                        _failures.Add(description);
                    }
                }
                return condition;
            }

            public void Report(int minimumPassed, string[] requiredLabels)
            {
                foreach (string label in requiredLabels)
                {
                    bool seen;
                    lock (_lock)
                    {
                        seen = _labels.Contains(label);
                    }
                    Require($"{label}: members were never read", seen);
                }
                lock (_lock)
                {
                    Log.Comment($"[{_scenario}] passed={_passed} failures={_failures.Count} objects read={_labels.Count}");
                    foreach (string failure in _failures)
                    {
                        Log.Comment($"[{_scenario}] FAILURE: {failure}");
                    }
                    Verify.AreEqual(0, _failures.Count, $"[{_scenario}] unexpected failures (see FAILURE comments above).");
                    Verify.IsTrue(_passed >= minimumPassed, $"[{_scenario}] expected at least {minimumPassed} passing checks, got {_passed}.");
                }
            }
        }

        #endregion
    }

    // Records the framework's calls into the overridable GeneralTransform members and the HRESULTs of their default
    // implementations (abstract in the framework).
    internal sealed partial class SweepGeneralTransform : GeneralTransform
    {
        public int CoreCalls { get; private set; }

        public List<KeyValuePair<string, int>> DefaultResults { get; } = new List<KeyValuePair<string, int>>();

        protected override GeneralTransform InverseCore
        {
            get
            {
                CoreCalls++;
                RecordDefault(() => { GeneralTransform unused = base.InverseCore; }, "InverseCore");
                return null;
            }
        }

        protected override Rect TransformBoundsCore(Rect rect)
        {
            CoreCalls++;
            RecordDefault(() => base.TransformBoundsCore(rect), "TransformBoundsCore");
            return rect;
        }

        protected override bool TryTransformCore(Point inPoint, out Point outPoint)
        {
            CoreCalls++;
            RecordDefault(() => base.TryTransformCore(inPoint, out Point unused), "TryTransformCore");
            outPoint = inPoint;
            return true;
        }

        private void RecordDefault(Action callDefault, string member)
        {
            int hr = 0;
            try
            {
                callDefault();
            }
            catch (Exception e)
            {
                hr = e.HResult;
            }
            DefaultResults.Add(new KeyValuePair<string, int>(member, hr));
        }
    }

    internal sealed partial class SweepMarkupExtension : MarkupExtension
    {
        public object CallDefaultProvideValue() => base.ProvideValue();

        public object CallDefaultProvideValueWithProvider() => base.ProvideValue(null);
    }

    internal sealed partial class SweepGroupDescription : GroupDescription
    {
        public object CallDefaultGroupNameFromItemCore(object item) => base.GroupNameFromItemCore(item, 0, string.Empty);
    }

    // IGeneralTransformOverrides (IInspectable-based): the three IInspectable methods precede get_InverseCore.
    [ComImport]
    [Guid("ce8970f1-83f8-543f-9cf5-439c461601f1")]
    [InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    internal interface ISweepGeneralTransformOverrides
    {
        [PreserveSig]
        int GetIids(out uint count, out IntPtr iids);

        [PreserveSig]
        int GetRuntimeClassName(out IntPtr className);

        [PreserveSig]
        int GetTrustLevel(out int trustLevel);

        [PreserveSig]
        int GetInverseCore(out IntPtr value);

        [PreserveSig]
        int TryTransformCore(Point inPoint, out Point outPoint, out byte succeeded);

        [PreserveSig]
        int TransformBoundsCore(Rect rect, out Rect result);
    }

    // Outer (controlling) object of a composed GeneralTransform. It answers IGeneralTransformOverrides, and IInspectable
    // with the same vtable; the framework never asks the outer object for anything else in this scenario.
    [ComVisible(true)]
    internal sealed class SweepGeneralTransformOuter : ISweepGeneralTransformOverrides, ICustomQueryInterface
    {
        private static readonly Guid IID_IInspectable = new Guid("AF86E2E0-B12D-4C6A-9C5A-D7AA65101E90");

        public int InverseCoreCalls { get; private set; }

        public int GetIids(out uint count, out IntPtr iids)
        {
            count = 0;
            iids = IntPtr.Zero;
            return 0;
        }

        public int GetRuntimeClassName(out IntPtr className)
        {
            className = IntPtr.Zero;
            return 0;
        }

        public int GetTrustLevel(out int trustLevel)
        {
            trustLevel = 0;
            return 0;
        }

        public int GetInverseCore(out IntPtr value)
        {
            InverseCoreCalls++;
            value = IntPtr.Zero;
            return 0;
        }

        public int TryTransformCore(Point inPoint, out Point outPoint, out byte succeeded)
        {
            outPoint = inPoint;
            succeeded = 1;
            return 0;
        }

        public int TransformBoundsCore(Rect rect, out Rect result)
        {
            result = rect;
            return 0;
        }

        public CustomQueryInterfaceResult GetInterface(ref Guid iid, out IntPtr ppv)
        {
            if (iid == IID_IInspectable)
            {
                ppv = Marshal.GetComInterfaceForObject(this, typeof(ISweepGeneralTransformOverrides), CustomQueryInterfaceMode.Ignore);
                return CustomQueryInterfaceResult.Handled;
            }
            ppv = IntPtr.Zero;
            return CustomQueryInterfaceResult.NotHandled;
        }
    }

    // IPrintDocumentPackageTarget (DocumentTarget.h).
    [ComImport]
    [Guid("1b8efec4-3019-4c27-964e-367202156906")]
    [InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    internal interface ISweepPrintDocumentPackageTarget
    {
        [PreserveSig]
        int GetPackageTargetTypes(out uint targetCount, out IntPtr targetTypes);

        [PreserveSig]
        int GetPackageTarget(ref Guid targetType, ref Guid riid, out IntPtr target);

        [PreserveSig]
        int Cancel();
    }

    // IPrintPreviewDxgiPackageTarget (printpreview.h); its IID is also the ID_PREVIEWPACKAGETARGET_DXGI target type.
    [ComImport]
    [Guid("1a6dd0ad-1e2a-4e99-a5ba-91f17818290e")]
    [InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    internal interface ISweepPrintPreviewDxgiPackageTarget
    {
        [PreserveSig]
        int SetJobPageCount(int countType, uint count);

        [PreserveSig]
        int DrawPage(uint jobPageNumber, IntPtr pageImage, float dpiX, float dpiY);

        [PreserveSig]
        int InvalidatePreview();
    }

    // Document package target of a print preview that never renders: it only hands out its DXGI preview target.
    [ComVisible(true)]
    internal sealed class SweepPrintDocumentPackageTarget : ISweepPrintDocumentPackageTarget, ISweepPrintPreviewDxgiPackageTarget
    {
        private const int E_NOINTERFACE = unchecked((int)0x80004002);
        private static readonly Guid IID_IPrintPreviewDxgiPackageTarget = new Guid("1a6dd0ad-1e2a-4e99-a5ba-91f17818290e");
        private int _previewTargetRequests;

        public int PreviewTargetRequests => Volatile.Read(ref _previewTargetRequests);

        public int GetPackageTargetTypes(out uint targetCount, out IntPtr targetTypes)
        {
            targetCount = 0;
            targetTypes = IntPtr.Zero;
            return 0;
        }

        public int GetPackageTarget(ref Guid targetType, ref Guid riid, out IntPtr target)
        {
            if (targetType == IID_IPrintPreviewDxgiPackageTarget && riid == IID_IPrintPreviewDxgiPackageTarget)
            {
                Interlocked.Increment(ref _previewTargetRequests);
                target = Marshal.GetComInterfaceForObject(this, typeof(ISweepPrintPreviewDxgiPackageTarget));
                return 0;
            }
            target = IntPtr.Zero;
            return E_NOINTERFACE;
        }

        public int Cancel() => 0;

        public int SetJobPageCount(int countType, uint count) => 0;

        public int DrawPage(uint jobPageNumber, IntPtr pageImage, float dpiX, float dpiY) => 0;

        public int InvalidatePreview() => 0;
    }

    internal sealed partial class SweepAutomationPeerHost : ContentControl
    {
        public AutomationPeer CallDefaultOnCreateAutomationPeer() => base.OnCreateAutomationPeer();
    }

    internal sealed partial class SweepNavigationTransitionInfo : NavigationTransitionInfo
    {
        public int StateRequests { get; private set; }

        protected override string GetNavigationStateCore()
        {
            StateRequests++;
            return "sweep";
        }

        protected override void SetNavigationStateCore(string navigationState)
        {
        }
    }

    internal sealed partial class SweepContentPresenter : ContentPresenter
    {
        public int SelectorChanges { get; private set; }

        protected override void OnContentTemplateSelectorChanged(DataTemplateSelector oldContentTemplateSelector, DataTemplateSelector newContentTemplateSelector)
        {
            SelectorChanges++;
            base.OnContentTemplateSelectorChanged(oldContentTemplateSelector, newContentTemplateSelector);
        }
    }
}
