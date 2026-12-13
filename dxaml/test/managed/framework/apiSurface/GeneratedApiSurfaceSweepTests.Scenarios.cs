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
        [Description("Event args of programmatically raised events (commands, focus, SplitView, clipboard, rendering, item generator, virtualization, ContentDialog, image download) answer every public property and accept their own values back.")]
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
        [Description("A mouse drag from a CanDrag element onto an AllowDrop element raises DragStarting/DragEnter/DragOver/Drop args that answer every public property and accept their own values back.")]
        public void VerifyScenarioDragDropEventArgsMembers()
        {
            var recorder = new ScenarioRecorder("DragDropEventArgs");
            var dragStarting = new EventCounter();
            var dragEnter = new EventCounter();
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
                target.Drop += (s, e) => recorder.ReadMembers(e, "DragEventArgs (drop)");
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
            recorder.Require("DropCompleted raised on the drag source", WaitUntil(() => dropCompleted.Count >= 1));

            recorder.Report(minimumPassed: 10, requiredLabels: new[] { "DragStartingEventArgs", "DragEventArgs (enter)", "DropCompletedEventArgs" });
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
            try
            {
                UIExecutor.Execute(() =>
                {
                    dialog = new ContentDialog { Content = "dialog", CloseButtonText = "close", XamlRoot = ((UIElement)TestServices.WindowHelper.WindowContent).XamlRoot };
                    dialog.Opened += (s, e) => opened.Signal();
                    dialog.Closed += (s, e) => { recorder.ReadMembers(e, "ContentDialogClosedEventArgs"); closedEvents.Signal(); };
                    recorder.Run("ContentDialog.ShowAsync", () => { _ = dialog.ShowAsync(); });
                });
                recorder.Require("ContentDialog.Opened raised", WaitUntil(() => opened.Count >= 1));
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
