// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Linq;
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
using Windows.Globalization;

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
                Verify.AreSame(firstPresenter, reopened);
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
        public void ReopenedPresenterUsesCurrentImplicitStyle()
        {
            TimePicker picker = null;
            ResourceDictionary styles = null;
            Style MakeStyle(string tag)
            {
                var style = new Style { TargetType = typeof(TimePickerFlyoutPresenter) };
                style.Setters.Add(new Setter(FrameworkElement.TagProperty, tag));
                return style;
            }
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    styles = new ResourceDictionary();
                    styles[typeof(TimePickerFlyoutPresenter)] = MakeStyle("First");
                    Application.Current.Resources.MergedDictionaries.Add(styles);
                    Content = picker = new TimePicker();
                });
                IdleSynchronizer.Wait();
                var first = Open<TimePickerFlyoutPresenter>(picker);
                RunOnUIThread.Execute(() => Verify.AreEqual("First", first.Tag as string));
                Close(first);
                RunOnUIThread.Execute(() => styles[typeof(TimePickerFlyoutPresenter)] = MakeStyle("Second"));
                var next = Open<TimePickerFlyoutPresenter>(picker);
                RunOnUIThread.Execute(() => Verify.AreEqual("Second", next.Tag as string));
                Close(next);
            }
            finally
            {
                RunOnUIThread.Execute(() => Application.Current.Resources.MergedDictionaries.Remove(styles));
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
                var button = picker.FindVisualChildByName("FlyoutButton");
                button.Language = button.Language == "fr-FR" ? "de-DE" : "fr-FR";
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
