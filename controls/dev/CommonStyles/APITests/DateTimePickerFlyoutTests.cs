// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Linq;
using System.Numerics;
using System.Threading;
using Common;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using MUXControlsTestApp.Utilities;
using WEX.TestExecution;
using WEX.TestExecution.Markup;
using Windows.Foundation;
using Windows.Globalization;
using WinRT;
using WinRT.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public class DateTimePickerFlyoutTests : ApiTestBase
    {
        private static DateTimeOffset Date(int day, int year = 2025) =>
            new DateTimeOffset(new DateTime(year, 5, day, 12, 0, 0, DateTimeKind.Local));

        private static void Invoke(FrameworkElement button)
        {
            var peer = FrameworkElementAutomationPeer.CreatePeerForElement(button);
            ((IInvokeProvider)peer.GetPattern(PatternInterface.Invoke)).Invoke();
        }

        private static T Open<T>(Control picker) where T : Control
        {
            RunOnUIThread.Execute(() => Invoke(picker.FindVisualChildByName("FlyoutButton")));
            IdleSynchronizer.Wait();
            return OpenPresenter<T>(picker);
        }

        private static T OpenPresenter<T>(Control picker) where T : Control
        {
            T presenter = null;
            RunOnUIThread.Execute(() =>
            {
                presenter = VisualTreeHelper.GetOpenPopupsForXamlRoot(picker.XamlRoot)
                    .Select(popup => popup.Child.FindVisualChildByType<T>()).Single(p => p != null);
            });
            return presenter;
        }

        private static void Close(Control presenter, bool accept = false)
        {
            RunOnUIThread.Execute(() => Invoke(presenter.FindVisualChildByName(accept ? "AcceptButton" : "DismissButton")));
            IdleSynchronizer.Wait();
        }

        private static LoopingSelector Selector(DependencyObject root, string id)
        {
            if (root is LoopingSelector selector && AutomationProperties.GetAutomationId(selector) == id)
            {
                return selector;
            }
            for (int i = 0; i < VisualTreeHelper.GetChildrenCount(root); ++i)
            {
                var match = Selector(VisualTreeHelper.GetChild(root, i), id);
                if (match != null) return match;
            }
            return null;
        }

        private static void Advance(LoopingSelector selector)
        {
            using (var changed = new ManualResetEventSlim())
            {
                SelectionChangedEventHandler handler = (_, __) => changed.Set();
                try
                {
                    RunOnUIThread.Execute(() =>
                    {
                        selector.SelectionChanged += handler;
                        var peer = FrameworkElementAutomationPeer.CreatePeerForElement(selector);
                        ((IScrollProvider)peer.GetPattern(PatternInterface.Scroll)).Scroll(
                            ScrollAmount.NoAmount, ScrollAmount.SmallIncrement);
                    });
                    Verify.IsTrue(changed.Wait(DefaultWaitTimeInMS), "The selector must actually change before closing.");
                    IdleSynchronizer.Wait();
                }
                finally
                {
                    RunOnUIThread.Execute(() => selector.SelectionChanged -= handler);
                }
            }
        }

        [TestMethod]
        public void DatePickerReopensWithCurrentDate()
        {
            DatePicker picker = null;
            int changed = 0, selectedChanged = 0;
            RunOnUIThread.Execute(() =>
            {
                Content = picker = new DatePicker { CalendarIdentifier = CalendarIdentifiers.Gregorian,
                    MinYear = Date(1, 2020), MaxYear = Date(1, 2030), SelectedDate = Date(12) };
                picker.DateChanged += (_, __) => ++changed;
                picker.SelectedDateChanged += (_, __) => ++selectedChanged;
            });
            IdleSynchronizer.Wait();
            var first = Open<DatePickerFlyoutPresenter>(picker);
            LoopingSelector days = null;
            RunOnUIThread.Execute(() => days = Selector(first, "DayLoopingSelector"));
            Advance(days);
            Close(first);
            var second = Open<DatePickerFlyoutPresenter>(picker);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreSame(first, second);
                Verify.AreSame(days, Selector(second, "DayLoopingSelector"));
                Verify.AreEqual(11, days.SelectedIndex, "Canceled edits must not survive reopening.");
                Verify.AreEqual(Date(12), picker.SelectedDate.Value);
                Verify.AreEqual(0, changed);
                Verify.AreEqual(0, selectedChanged);
            });
            Close(second);
            RunOnUIThread.Execute(() => picker.Date = Date(19));
            var third = Open<DatePickerFlyoutPresenter>(picker);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(18, Selector(third, "DayLoopingSelector").SelectedIndex);
            });
            Advance(days);
            Close(third, accept: true);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(20, picker.SelectedDate.Value.LocalDateTime.Day);
                Verify.AreEqual(2, changed);
                Verify.AreEqual(2, selectedChanged);
                picker.MinYear = Date(1, 2024);
                picker.MaxYear = Date(1, 2026);
                picker.DayFormat = "{day.integer(2)}";
            });
            var reshaped = Open<DatePickerFlyoutPresenter>(picker);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreNotSame(third, reshaped);
                Verify.AreEqual(3, Selector(reshaped, "YearLoopingSelector").Items.Count);
            });
            Close(reshaped);
            VerifyNewPresenterAfterUnload(picker, reshaped);
        }

        [TestMethod]
        public void TimePickerReopensWithCurrentTime()
        {
            TimePicker picker = null;
            var initial = new TimeSpan(10, 15, 0);
            int changed = 0, selectedChanged = 0;
            RunOnUIThread.Execute(() =>
            {
                Content = picker = new TimePicker { ClockIdentifier = ClockIdentifiers.TwentyFourHour,
                    MinuteIncrement = 5, SelectedTime = initial };
                picker.TimeChanged += (_, __) => ++changed;
                picker.SelectedTimeChanged += (_, __) => ++selectedChanged;
            });
            IdleSynchronizer.Wait();
            var first = Open<TimePickerFlyoutPresenter>(picker);
            LoopingSelector minutes = null;
            RunOnUIThread.Execute(() => minutes = Selector(first, "MinuteLoopingSelector"));
            Advance(minutes);
            Close(first);
            var second = Open<TimePickerFlyoutPresenter>(picker);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreSame(first, second);
                Verify.AreSame(minutes, Selector(second, "MinuteLoopingSelector"));
                Verify.AreEqual(3, minutes.SelectedIndex);
                Verify.AreEqual(initial, picker.SelectedTime.Value);
                Verify.AreEqual(0, changed);
                Verify.AreEqual(0, selectedChanged);
            });
            Close(second);
            RunOnUIThread.Execute(() => picker.Time = new TimeSpan(12, 35, 0));
            var third = Open<TimePickerFlyoutPresenter>(picker);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(7, Selector(third, "MinuteLoopingSelector").SelectedIndex);
            });
            Advance(minutes);
            Close(third, accept: true);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(new TimeSpan(12, 40, 0), picker.SelectedTime.Value);
                Verify.AreEqual(2, changed);
                Verify.AreEqual(2, selectedChanged);
                picker.ClockIdentifier = ClockIdentifiers.TwelveHour;
                picker.MinuteIncrement = 15;
            });
            var reshaped = Open<TimePickerFlyoutPresenter>(picker);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreNotSame(third, reshaped);
                Verify.AreEqual(4, Selector(reshaped, "MinuteLoopingSelector").Items.Count);
                Verify.AreEqual(12, Selector(reshaped, "HourLoopingSelector").Items.Count);
            });
            Close(reshaped);
            VerifyNewPresenterAfterUnload(picker, reshaped);
        }

        [TestMethod]
        public void TimePickersHaveIndependentFlyoutsAndCanReopenOnAcceptance()
        {
            TimePicker first = null, second = null;
            RunOnUIThread.Execute(() =>
            {
                var panel = new StackPanel();
                panel.Children.Add(first = new TimePicker { Time = new TimeSpan(9, 10, 0) });
                panel.Children.Add(second = new TimePicker { Time = new TimeSpan(11, 20, 0) });
                Content = panel;
            });
            IdleSynchronizer.Wait();
            var firstPresenter = Open<TimePickerFlyoutPresenter>(first);
            Close(firstPresenter);
            var secondPresenter = Open<TimePickerFlyoutPresenter>(second);
            RunOnUIThread.Execute(() => Verify.AreNotSame(firstPresenter, secondPresenter));
            Close(secondPresenter);
            var reopened = Open<TimePickerFlyoutPresenter>(first);
            LoopingSelector minutes = null;
            RunOnUIThread.Execute(() =>
            {
                Verify.AreNotSame(firstPresenter, reopened);
                Verify.AreNotSame(secondPresenter, reopened);
                first.TimeChanged += (_, __) => Invoke(first.FindVisualChildByName("FlyoutButton"));
                minutes = Selector(reopened, "MinuteLoopingSelector");
            });
            Advance(minutes);
            Close(reopened, accept: true);
            var chained = OpenPresenter<TimePickerFlyoutPresenter>(first);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(11, Selector(chained, "MinuteLoopingSelector").SelectedIndex);
                Verify.AreEqual(new TimeSpan(11, 20, 0), second.Time);
            });
            Close(chained);
        }

        [TestMethod]
        public void OpeningAnotherDatePickerReleasesTheFirstPresenterButKeepsTheTimePickerWarm()
        {
            DatePicker first = null, second = null;
            TimePicker time = null;
            RunOnUIThread.Execute(() =>
            {
                var panel = new StackPanel();
                panel.Children.Add(first = new DatePicker());
                panel.Children.Add(second = new DatePicker());
                panel.Children.Add(time = new TimePicker());
                Content = panel;
            });
            IdleSynchronizer.Wait();
            IWeakReference firstPresenter = null;
            var presenter = Open<DatePickerFlyoutPresenter>(first);
            RunOnUIThread.Execute(() => firstPresenter = presenter.As<IWeakReferenceSource>().GetWeakReference());
            Close(presenter);
            presenter = null;
            var firstTime = Open<TimePickerFlyoutPresenter>(time);
            Close(firstTime);

            bool FirstPresenterIsAlive()
            {
                bool alive = false;
                RunOnUIThread.Execute(() =>
                {
                    using var target = firstPresenter.Resolve(typeof(IInspectable).GUID);
                    alive = target != null;
                });
                return alive;
            }

            Verify.IsTrue(FirstPresenterIsAlive(), "Opening a TimePicker must not evict the DatePicker.");
            Close(Open<DatePickerFlyoutPresenter>(second));
            for (int i = 0; i < 5 && FirstPresenterIsAlive(); ++i)
            {
                GC.Collect();
                GC.WaitForPendingFinalizers();
                IdleSynchronizer.Wait();
            }
            Verify.IsFalse(FirstPresenterIsAlive(), "The first presenter must be released while its picker is still loaded.");
            var reopenedTime = Open<TimePickerFlyoutPresenter>(time);
            RunOnUIThread.Execute(() => Verify.AreSame(firstTime, reopenedTime));
            Close(reopenedTime);
        }

        [TestMethod]
        public void ReopenedPresenterUsesCurrentImplicitStyle()
        {
            TimePicker picker = null;
            ResourceDictionary styles = null;
            Style MakeStyle(string tag, bool shadow)
            {
                return (Style)XamlReader.Load(
                    "<Style xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' TargetType='TimePickerFlyoutPresenter'>" +
                    $"<Setter Property='Tag' Value='{tag}'/><Setter Property='IsDefaultShadowEnabled' Value='{shadow}'/></Style>");
            }
            bool HasShadow(Control presenter) =>
                presenter.Shadow != null || presenter.FindVisualChildByName("Background")?.Shadow != null;
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    styles = new ResourceDictionary();
                    styles[typeof(TimePickerFlyoutPresenter)] = MakeStyle("First", true);
                    styles["TimePickerFlyoutPresenterItemHeight"] = 40.0;
                    Application.Current.Resources.MergedDictionaries.Add(styles);
                    Content = picker = new TimePicker();
                });
                IdleSynchronizer.Wait();
                var first = Open<TimePickerFlyoutPresenter>(picker);
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual("First", first.Tag as string);
                    Verify.IsTrue(HasShadow(first));
                    Verify.AreEqual(40, Selector(first, "MinuteLoopingSelector").ItemHeight);
                });
                Close(first);
                RunOnUIThread.Execute(() => styles[typeof(TimePickerFlyoutPresenter)] = MakeStyle("Second", false));
                var next = Open<TimePickerFlyoutPresenter>(picker);
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual("Second", next.Tag as string);
                    Verify.IsFalse(HasShadow(next), "Disabling the default shadow must remove the previous elevation.");
                });
                Close(next);
                RunOnUIThread.Execute(() =>
                {
                    // This open is queued against the old template metrics.
                    Invoke(picker.FindVisualChildByName("FlyoutButton"));
                    styles["TimePickerFlyoutPresenterItemHeight"] = 32.0;
                    styles["TimePickerFlyoutPresenterItemPadding"] = new Thickness(7, 0, 3, 0);
                });
                IdleSynchronizer.Wait();
                TimePickerFlyoutPresenter resized = null;
                RunOnUIThread.Execute(() => resized = VisualTreeHelper.GetOpenPopupsForXamlRoot(picker.XamlRoot)
                    .Select(p => p.Child.FindVisualChildByType<TimePickerFlyoutPresenter>()).SingleOrDefault(p => p != null));
                resized ??= Open<TimePickerFlyoutPresenter>(picker);
                RunOnUIThread.Execute(() =>
                {
                    var selector = Selector(resized, "MinuteLoopingSelector");
                    Verify.AreEqual(32, selector.ItemHeight);
                    var item = selector.FindVisualChildByType<LoopingSelectorItem>();
                    Verify.AreEqual(32.0, item.Height);
                    Verify.AreEqual(new Thickness(7, 0, 3, 0), item.Padding);
                });
                Close(resized);
            }
            finally
            {
                RunOnUIThread.Execute(() => Application.Current.Resources.MergedDictionaries.Remove(styles));
            }
        }

        [TestMethod]
        public void SameTurnAcceptAndReopenUsesCurrentPlacementTarget()
        {
            Grid panel = null;
            TimePicker picker = null;
            RunOnUIThread.Execute(() =>
            {
                Content = panel = new Grid();
                picker = new TimePicker { Width = 210, HorizontalAlignment = HorizontalAlignment.Center,
                    VerticalAlignment = VerticalAlignment.Center };
                panel.Children.Add(picker);
            });
            IdleSynchronizer.Wait();
            Point Center(FrameworkElement element) => element.TransformToVisual(null).TransformPoint(
                new Point(element.ActualWidth / 2, element.ActualHeight / 2));
            Point initialOffset = default;
            var first = Open<TimePickerFlyoutPresenter>(picker);
            RunOnUIThread.Execute(() =>
            {
                var button = picker.FindVisualChildByName("FlyoutButton");
                var anchor = Center(button);
                var row = Center(first.FindVisualChildByName("HighlightRect"));
                initialOffset = new Point(row.X - anchor.X, row.Y - anchor.Y);
                Invoke(first.FindVisualChildByName("AcceptButton"));
                picker.Width = 300;
                panel.UpdateLayout();
                Invoke(button);
            });
            IdleSynchronizer.Wait();
            var reopened = OpenPresenter<TimePickerFlyoutPresenter>(picker);
            RunOnUIThread.Execute(() =>
            {
                var button = picker.FindVisualChildByName("FlyoutButton");
                Verify.IsTrue(Math.Abs(reopened.MinWidth - button.ActualWidth) < 1, "Use the current target width.");
                var anchor = Center(button);
                var row = Center(reopened.FindVisualChildByName("HighlightRect"));
                Verify.IsTrue(Math.Abs(row.X - anchor.X - initialOffset.X) <= 2 &&
                    Math.Abs(row.Y - anchor.Y - initialOffset.Y) <= 2, "Keep the selected row aligned with its placement target.");
            });
            Close(reopened);
        }

        [TestMethod]
        public void RetemplatingDoesNotClearAppAuthoredShadowOrTranslation()
        {
            static void Retemplate(TimePickerFlyoutPresenter presenter, Vector3 translation)
            {
                var custom = new ThemeShadow();
                var target = ElevationTarget(presenter);
                presenter.IsDefaultShadowEnabled = false;
                target.Shadow = custom;
                target.Translation = translation;
                presenter.Template = (ControlTemplate)XamlReader.Load(
                    "<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' " +
                    "xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='TimePickerFlyoutPresenter'>" +
                    "<Border x:Name='Background'/></ControlTemplate>");
                presenter.ApplyTemplate();
                Verify.AreSame(custom, target.Shadow);
                Verify.AreEqual(translation, target.Translation);
            }

            Button anchor = null;
            TimePickerFlyout direct = null;
            try
            {
                RunOnUIThread.Execute(() => Content = anchor = new Button());
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    direct = new TimePickerFlyout();
                    _ = direct.ShowAtAsync(anchor);
                });
                IdleSynchronizer.Wait();
                var presenter = OpenPresenter<TimePickerFlyoutPresenter>(anchor);
                RunOnUIThread.Execute(() => Retemplate(presenter, new Vector3(3, 5, 11)));
            }
            finally
            {
                RunOnUIThread.Execute(() => direct?.Hide());
                IdleSynchronizer.Wait();
            }

            foreach (var translation in new[] { new Vector3(3, 5, 11), new Vector3(0, 0, 32) })
            {
                TimePicker picker = null;
                RunOnUIThread.Execute(() => Content = picker = new TimePicker());
                IdleSynchronizer.Wait();
                var managed = Open<TimePickerFlyoutPresenter>(picker);
                try
                {
                    RunOnUIThread.Execute(() => Retemplate(managed, translation));
                }
                finally
                {
                    RunOnUIThread.Execute(() => Content = null);
                    IdleSynchronizer.Wait();
                }
            }
        }

        private static UIElement ElevationTarget(TimePickerFlyoutPresenter presenter) =>
            presenter.Shadow != null ? presenter : presenter.FindVisualChildByName("Background");

        [TestMethod]
        public void ReentrantShadowChangePreservesAppElevation()
        {
            TimePicker picker = null;
            RunOnUIThread.Execute(() => Content = picker = new TimePicker());
            IdleSynchronizer.Wait();
            var presenter = Open<TimePickerFlyoutPresenter>(picker);
            UIElement target = null;
            RunOnUIThread.Execute(() =>
            {
                target = ElevationTarget(presenter);
                presenter.IsDefaultShadowEnabled = false;
            });
            Close(presenter);
            presenter = Open<TimePickerFlyoutPresenter>(picker);
            ThemeShadow custom = null;
            var translation = new Vector3(3, 5, 11);
            var replacements = 0;
            long? token = null;
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(target.Shadow == null);
                    custom = new ThemeShadow();
                    token = target.RegisterPropertyChangedCallback(UIElement.ShadowProperty, (_, __) =>
                    {
                        if (target.Shadow != null && replacements == 0)
                        {
                            ++replacements;
                            target.Shadow = custom;
                            target.Translation = translation;
                        }
                    });
                    presenter.IsDefaultShadowEnabled = true;
                });
                Close(presenter);
                presenter = Open<TimePickerFlyoutPresenter>(picker);
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(1, replacements);
                    Verify.AreSame(custom, target.Shadow);
                    presenter.IsDefaultShadowEnabled = false;
                });
                Close(presenter);
                presenter = Open<TimePickerFlyoutPresenter>(picker);
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreSame(custom, target.Shadow);
                    Verify.AreEqual(translation, target.Translation);
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (token.HasValue)
                    {
                        target.UnregisterPropertyChangedCallback(UIElement.ShadowProperty, token.Value);
                    }
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        public void ClosedPickerDoesNotKeepPreviousDataContext()
        {
            DatePicker picker = null;
            WeakReference model = null;
            RunOnUIThread.Execute(() =>
            {
                Content = picker = new DatePicker();
                picker.DataContext = new object();
                model = new WeakReference(picker.DataContext);
            });
            IdleSynchronizer.Wait();
            var presenter = Open<DatePickerFlyoutPresenter>(picker);
            RunOnUIThread.Execute(() => Verify.AreSame(model.Target, presenter.DataContext));
            Close(presenter);
            RunOnUIThread.Execute(() => picker.DataContext = new object());
            for (int i = 0; i < 5 && model.IsAlive; i++)
            {
                IdleSynchronizer.Wait();
                GC.Collect();
                GC.WaitForPendingFinalizers();
            }
            Verify.IsFalse(model.IsAlive, "The closed presenter must not keep the previous view model alive.");
            GC.KeepAlive(picker);
        }

        [TestMethod]
        public void MovingTargetDuringQueuedReopenDoesNotStrandSelection()
        {
            static bool HasPickerPopup(XamlRoot root) => VisualTreeHelper.GetOpenPopupsForXamlRoot(root)
                .Any(popup => popup.Child.FindVisualChildByType<TimePickerFlyoutPresenter>() != null);

            var initial = new TimeSpan(9, 15, 0);
            TimePicker picker = null;
            Border source = null, destination = null;
            Window otherWindow = null;
            int changes = 0;
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    picker = new TimePicker { Time = initial };
                    picker.TimeChanged += (_, __) => ++changes;
                    Content = source = new Border { Child = picker };
                    otherWindow = new Window { Content = destination = new Border() };
                    otherWindow.Activate();
                });
                IdleSynchronizer.Wait();
                Close(Open<TimePickerFlyoutPresenter>(picker));
                RunOnUIThread.Execute(() =>
                {
                    Invoke(picker.FindVisualChildByName("FlyoutButton"));
                    source.Child = null;
                    destination.Child = picker;
                    destination.UpdateLayout();
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreNotSame(source.XamlRoot, destination.XamlRoot);
                    Verify.AreSame(destination.XamlRoot, picker.XamlRoot);
                    Verify.AreEqual(initial, picker.Time);
                    Verify.AreEqual(0, changes);
                    Verify.IsFalse(HasPickerPopup(source.XamlRoot), "The queued reopen must not open in the original XamlRoot.");
                    Verify.IsFalse(HasPickerPopup(destination.XamlRoot), "The queued reopen must not open in the destination XamlRoot.");
                });
                var reopened = Open<TimePickerFlyoutPresenter>(picker);
                RunOnUIThread.Execute(() => Verify.AreSame(destination.XamlRoot, reopened.XamlRoot));
                Close(reopened);
            }
            finally
            {
                RunOnUIThread.Execute(() => otherWindow?.Close());
            }
        }

        [TestMethod]
        public void OffscreenYearsRealizedForAutomationAreRecycledOnReopen()
        {
            DatePicker picker = null;
            RunOnUIThread.Execute(() => Content = picker = new DatePicker
            {
                CalendarIdentifier = CalendarIdentifiers.Gregorian,
                MinYear = Date(1, 1920), MaxYear = Date(1, 2120), SelectedDate = Date(12)
            });
            IdleSynchronizer.Wait();
            int warmCount = 0;
            for (int i = 0; i < 5; i++)
            {
                var presenter = Open<DatePickerFlyoutPresenter>(picker);
                RunOnUIThread.Execute(() =>
                {
                    var years = Selector(presenter, "YearLoopingSelector");
                    var peers = FrameworkElementAutomationPeer.CreatePeerForElement(years).GetChildren();
                    Verify.IsTrue(peers.Count >= 8);
                    foreach (var item in peers.Take(8))
                    {
                        ((IVirtualizedItemProvider)item.GetPattern(PatternInterface.VirtualizedItem)).Realize();
                    }
                    var container = years.FindVisualChildByType<LoopingSelectorItem>();
                    var count = VisualTreeHelper.GetChildrenCount(VisualTreeHelper.GetParent(container));
                    if (i == 1) warmCount = count;
                    else if (i > 1) Verify.AreEqual(warmCount, count, "Offscreen UIA realization must not grow the panel each time.");
                });
                Close(presenter);
            }
        }

        private void VerifyNewPresenterAfterUnload<T>(Control picker, T previous) where T : Control
        {
            RunOnUIThread.Execute(() => Content = null);
            IdleSynchronizer.Wait();
            Border parent = null;
            RunOnUIThread.Execute(() => Content = parent = new Border { Child = picker });
            IdleSynchronizer.Wait();
            var reloaded = Open<T>(picker);
            RunOnUIThread.Execute(() => Verify.AreNotSame(previous, reloaded));
            Close(reloaded);
            ElementTheme theme = ElementTheme.Default;
            RunOnUIThread.Execute(() =>
            {
                theme = parent.ActualTheme == ElementTheme.Light ? ElementTheme.Dark : ElementTheme.Light;
                parent.RequestedTheme = theme;
            });
            IdleSynchronizer.Wait();
            var rethemed = Open<T>(picker);
            RunOnUIThread.Execute(() => Verify.AreEqual(theme, rethemed.ActualTheme));
            Close(rethemed);
            RunOnUIThread.Execute(() =>
            {
                parent.Language = parent.Language == "fr-FR" ? "de-DE" : "fr-FR";
            });
            var relocalized = Open<T>(picker);
            RunOnUIThread.Execute(() => Verify.AreNotSame(rethemed, relocalized));
            Close(relocalized);
            RunOnUIThread.Execute(() =>
            {
                picker.Template = (ControlTemplate)XamlReader.Load(
                    $"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' " +
                    $"xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='{picker.GetType().Name}'>" +
                    "<Button x:Name='FlyoutButton'/></ControlTemplate>");
                picker.ApplyTemplate();
            });
            var retemplated = Open<T>(picker);
            RunOnUIThread.Execute(() => Verify.AreNotSame(relocalized, retemplated));
            Close(retemplated);
        }
    }
}
