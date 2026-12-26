// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using Common;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Infra;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Common;
using System.Collections.Generic;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

using Microsoft.Windows.Apps.Test.Automation;
using Microsoft.Windows.Apps.Test.Foundation;
using Microsoft.Windows.Apps.Test.Foundation.Controls;
using Microsoft.Windows.Apps.Test.Foundation.Patterns;
using Microsoft.Windows.Apps.Test.Foundation.Waiters;
using MUXTestInfra.Shared.Infra;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests
{
    [TestClass]
    public class InfoBarTests
    {
        [ClassInitialize]
        [TestProperty("RunAs", "User")]
        [TestProperty("Classification", "Integration")]
        [TestProperty("Platform", "Any")]
        [TestProperty("MUXControlsTestSuite", "SuiteB")]
        public static void ClassInitialize(TestContext testContext)
        {
            TestEnvironment.Initialize(testContext);
        }

        public void TestCleanup()
        {
            TestCleanupHelper.Cleanup();
        }
        
        [TestMethod]
        public void VerifyAxeScanPasses()
        {
            using (var setup = new TestSetupHelper("Infobar-Axe"))
            {
                AxeTestHelper.TestForAxeIssues();
            }
        }

        [TestMethod]
        public void IsClosableTest()
        {
            using (var setup = new TestSetupHelper("InfoBar Tests"))
            {
                StatusBar infoBar = FindElement.ByName<StatusBar>("TestInfoBar");

                Button closeButton = FindCloseButton(infoBar);
                Verify.IsNotNull(closeButton, "Close button should be visible by default");

                Uncheck("IsClosableCheckBox");
                ElementCache.Clear();
                closeButton = FindCloseButton(infoBar);
                Verify.IsNull(closeButton, "Close button should not be visible when IsClosable=false");

                Check("IsClosableCheckBox");
                ElementCache.Clear();
                closeButton = FindCloseButton(infoBar);
                Verify.IsNotNull(closeButton, "Close button should be visible when IsClosable=true");
            }
        }

        [TestMethod]
        public void CloseTest()
        {
            using (var setup = new TestSetupHelper("InfoBar Tests"))
            {
                StatusBar infoBar = FindElement.ByName<StatusBar>("TestInfoBar");

                Log.Comment("Clicking the close button");
                Button closeButton = FindCloseButton(infoBar);
                closeButton.InvokeAndWait();

                ListBox events = FindElement.ByName<ListBox>("EventListBox");
                Verify.AreEqual(3, events.Items.Count);
                Verify.AreEqual("CloseButtonClick", events.Items[0].Name, "First event should be the CloseButtonClick event");
                Verify.AreEqual("Closing: CloseButton", events.Items[1].Name, "Second event should be the Closing event, reason=CloseButton");
                Verify.AreEqual("Closed: CloseButton", events.Items[2].Name, "Third event should be the Closed event, reason=CloseButton");

                CheckBox isOpenCheckBox = FindElement.ByName<CheckBox>("IsOpenCheckBox");
                Verify.AreEqual(ToggleState.Off, isOpenCheckBox.ToggleState);

                // reopen
                isOpenCheckBox.Check();
                Check("CancelCheckBox");
                Button listBoxClearButton = FindElement.ByName<Button>("ClearButton");
                listBoxClearButton.InvokeAndWait();

                Log.Comment("Clicking the close button but cancel the closing event");
                closeButton.InvokeAndWait();

                Verify.AreEqual(2, events.Items.Count);
                Verify.AreEqual("CloseButtonClick", events.Items[0].Name, "First event should be the CloseButtonClick event");
                Verify.AreEqual("Closing: CloseButton", events.Items[1].Name, "Second event should be the Closing event, reason=CloseButton");
                Verify.AreEqual(ToggleState.On, isOpenCheckBox.ToggleState);

                Uncheck("CancelCheckBox");

                Log.Comment("Close programmatically");
                listBoxClearButton.InvokeAndWait();
                isOpenCheckBox.Uncheck();
                Wait.ForIdle();

                Verify.AreEqual(2, events.Items.Count);
                Verify.AreEqual("Closing: Programmatic", events.Items[0].Name, "Second event should be the Closing event, reason=Programmatic");
                Verify.AreEqual("Closed: Programmatic", events.Items[1].Name, "Third event should be the Closed event, reason=Programmatic");
                Verify.AreEqual(ToggleState.Off, isOpenCheckBox.ToggleState);
            }
        }

        [TestMethod]
        public void AccessibilityViewTest()
        {
            using (var setup = new TestSetupHelper("InfoBar Tests"))
            {
                StatusBar infoBar = FindElement.ByName<StatusBar>("TestInfoBar");
                Verify.IsNotNull(infoBar, "TestInfoBar should be visible by default");

                Log.Comment("Close InfoBar and make sure it can't be found.");
                Uncheck("IsOpenCheckBox");
                ElementCache.Clear();

                infoBar = FindElement.ByName<StatusBar>("TestInfoBar");
                Verify.IsNull(infoBar, "TestInfoBar should not be in the accessible tree");

                infoBar = FindElement.ByName<StatusBar>("DefaultInfoBar");
                Verify.IsNull(infoBar, "By default, Infobar should not be visible");
            }
        }

        [TestMethod]
        public void LayoutTest()
        {
            using (var setup = new TestSetupHelper("InfoBar Tests"))
            {
                ComboBox actionComboBox = FindElement.ByName<ComboBox>("ActionButtonComboBox");
                actionComboBox.SelectItemByName("Button");
                Check("HasCustomContentCheckBox");
                ElementCache.Clear();

                StatusBar infoBar = FindElement.ByName<StatusBar>("TestInfoBar");
                CheckBox customContent = FindElement.ByName<CheckBox>("CustomContentCheckBox");

                // 0: icon; 1: title; 2: message; 3: action button
                Log.Comment("Verify that title, message, and action button layout is left-to-right");
                Verify.IsGreaterThan(infoBar.Children[2].BoundingRectangle.X, infoBar.Children[1].BoundingRectangle.X, "Expect Message to be on the right of Title");
                Verify.IsGreaterThan(infoBar.Children[3].BoundingRectangle.X, infoBar.Children[2].BoundingRectangle.X, "Expect action button to be on the right of Message");
                VerifyIsPrettyClose(infoBar.Children[2].BoundingRectangle.Y, infoBar.Children[1].BoundingRectangle.Y, "Expect Message to be top-aligned with Title");

                Verify.IsGreaterThan(customContent.BoundingRectangle.Y, infoBar.Children[1].BoundingRectangle.Y, "Expect custom content to be on under all other things");
                VerifyIsPrettyClose(customContent.BoundingRectangle.X, infoBar.Children[1].BoundingRectangle.X, "Expect custom content to be left-aligned with title");

                Log.Comment("Change title and message to long strings");
                Edit editTitle = FindElement.ByName<Edit>("TitleTextBox");
                Edit editMessage = FindElement.ByName<Edit>("MessageTextBox");
                editTitle.SetValueAndWait("Lorem ipsum dolor sit amet, consectetur adipiscing elit. Vivamus vel orci eros. Sed ut lectus ultrices quam hendrerit sagittis. Cras gravida eleifend eros, eu pulvinar lectus molestie dictum. Vivamus et tellus euismod, dapibus odio vel, volutpat risus.");
                editMessage.SetValueAndWait("Orci varius natoque penatibus et magnis dis parturient montes, nascetur ridiculus mus. Praesent vehicula mauris eu libero pretium ullamcorper.");

                Log.Comment("Verify that title, message, and action button layout is top-to-bottom");
                Verify.IsGreaterThan(infoBar.Children[2].BoundingRectangle.Y, infoBar.Children[1].BoundingRectangle.Y, "Expect Message to be below Title");
                Verify.IsGreaterThan(infoBar.Children[3].BoundingRectangle.Y, infoBar.Children[2].BoundingRectangle.Y, "Expect action button to be below Message");
                VerifyIsPrettyClose(infoBar.Children[2].BoundingRectangle.X, infoBar.Children[1].BoundingRectangle.X, "Expect Message to be left-aligned with Title");
                VerifyIsPrettyClose(infoBar.Children[3].BoundingRectangle.X, infoBar.Children[2].BoundingRectangle.X, "Expect action button to be left-aligned Message");

                Verify.IsGreaterThan(customContent.BoundingRectangle.Y, infoBar.Children[3].BoundingRectangle.Y, "Expect custom content to be on under all other things");
                VerifyIsPrettyClose(customContent.BoundingRectangle.X, infoBar.Children[1].BoundingRectangle.X, "Expect custom content to be left-aligned with everyone else");
            }
        }

        // A screen reader stops speaking an Informational announcement when focus moves. The clicked item takes focus only
        // after the page has opened or closed the InfoBar in Frame.Navigated, so the announcement has to wait for it.
        [TestMethod]
        public void AnnouncementComesAfterFocusWhenNavigationOpensInfoBar()
        {
            using (var setup = new TestSetupHelper("InfoBar Tests"))
            using (var recorder = new AnnouncementAndFocusRecorder())
            {
                InputHelper.LeftClick(FindElement.ByName("Page with message"));
                VerifyAnnouncedAfterFocus(recorder, OpenedAnnouncement, "Page with message");
            }
        }

        [TestMethod]
        public void AnnouncementComesAfterFocusWhenNavigationClosesInfoBar()
        {
            using (var setup = new TestSetupHelper("InfoBar Tests"))
            using (var recorder = new AnnouncementAndFocusRecorder())
            {
                OpenInfoBarByNavigation(recorder);

                InputHelper.LeftClick(FindElement.ByName("Page without message"));
                VerifyAnnouncedAfterFocus(recorder, ClosedAnnouncement, "Page without message");
            }
        }

        // Closing the menu gives focus back to its button, after the Click handler that opens the InfoBar.
        [TestMethod]
        public void AnnouncementComesAfterFocusWhenMenuItemOpensInfoBar()
        {
            using (var setup = new TestSetupHelper("InfoBar Tests"))
            using (var recorder = new AnnouncementAndFocusRecorder())
            {
                InputHelper.LeftClick(FindElement.ByName("Message menu"));
                UIObject menuItem = FindElement.ByName("Show message");
                recorder.WaitForQuiet();
                recorder.Clear();

                InputHelper.LeftClick(menuItem);
                VerifyAnnouncedAfterFocus(recorder, OpenedAnnouncement, "Message menu");
            }
        }

        // The close button is hidden together with the InfoBar, so focus moves on to the next control.
        [TestMethod]
        public void AnnouncementComesAfterFocusWhenCloseButtonClosesInfoBar()
        {
            using (var setup = new TestSetupHelper("InfoBar Tests"))
            using (var recorder = new AnnouncementAndFocusRecorder())
            {
                OpenInfoBarByNavigation(recorder);

                InputHelper.LeftClick(FindCloseButton(FindElement.ByName<StatusBar>("AnnouncementInfoBar")));
                VerifyAnnouncedAfterFocus(recorder, ClosedAnnouncement, "RemoveInfoBarWhenClosedCheckBox");
            }
        }

        // The page closes the InfoBar and opens it again as a Warning in the same handler.
        [TestMethod]
        public void ReplacedMessageRaisesItsNotificationsInOrder()
        {
            using (var setup = new TestSetupHelper("InfoBar Tests"))
            using (var recorder = new AnnouncementAndFocusRecorder())
            {
                OpenInfoBarByNavigation(recorder);

                InputHelper.LeftClick(FindElement.ByName("Page with warning"));
                recorder.WaitForBoth(ClosedAnnouncement, "Page with warning");
                List<string> events = recorder.WaitForBoth(WarningAnnouncement, "Page with warning");
                Verify.IsLessThan(events.IndexOf(ClosedAnnouncement), events.IndexOf(WarningAnnouncement),
                    "The notifications have to keep the order of the changes: first closed, then opened. Events: " + string.Join(" | ", events));
            }
        }

        // An InfoBar that the app removes in its Closed handler has left the window before a delayed announcement is raised.
        [TestMethod]
        public void ClosedAnnouncementIsRaisedWhenAppRemovesInfoBar()
        {
            using (var setup = new TestSetupHelper("InfoBar Tests"))
            {
                Check("RemoveInfoBarWhenClosedCheckBox");
                using (var recorder = new AnnouncementAndFocusRecorder())
                {
                    OpenInfoBarByNavigation(recorder);

                    InputHelper.LeftClick(FindElement.ByName("Page without message"));
                    recorder.WaitForBoth(ClosedAnnouncement, "Page without message");
                }
            }
        }

        // The same, but no client has listened to or asked for this InfoBar since it opened.
        [TestMethod]
        public void ClosedAnnouncementIsRaisedWhenAppRemovesInfoBarThatWasOpenBefore()
        {
            using (var setup = new TestSetupHelper("InfoBar Tests"))
            {
                Check("RemoveInfoBarWhenClosedCheckBox");
                UIObject pageWithMessage = FindElement.ByName("Page with message");
                UIObject pageWithoutMessage = FindElement.ByName("Page without message");
                InputHelper.LeftClick(pageWithMessage);
                using (var recorder = new AnnouncementAndFocusRecorder())
                {
                    InputHelper.LeftClick(pageWithoutMessage);
                    recorder.WaitForBoth(ClosedAnnouncement, "Page without message");
                }
            }
        }

        // Removing the InfoBar releases the last reference to it, so only the pending announcement can keep it alive.
        [TestMethod]
        public void ClosedAnnouncementIsRaisedWhenAppReleasesInfoBar()
        {
            using (var setup = new TestSetupHelper("InfoBar Tests"))
            {
                UIObject openCheckBox = FindElement.ByName("OpenUnreferencedInfoBarCheckBox");
                UIObject collectGarbageButton = FindElement.ByName("Collect garbage");
                UIObject releaseButton = FindElement.ByName("Close and release InfoBar");
                InputHelper.LeftClick(openCheckBox);
                InputHelper.LeftClick(collectGarbageButton);
                using (var recorder = new AnnouncementAndFocusRecorder())
                {
                    InputHelper.LeftClick(releaseButton);
                    recorder.WaitForBoth(ClosedAnnouncement, "Close and release InfoBar");
                }
            }
        }

        private const string OpenedAnnouncement = "announcement: Informational icon Sync paused You are offline";
        private const string WarningAnnouncement = "announcement: Warning icon Sync paused You are offline";
        private const string ClosedAnnouncement = "announcement: InfoBar dismissed";

        private static void OpenInfoBarByNavigation(AnnouncementAndFocusRecorder recorder)
        {
            InputHelper.LeftClick(FindElement.ByName("Page with message"));
            recorder.WaitForBoth(OpenedAnnouncement, "Page with message");
            recorder.WaitForQuiet();
            recorder.Clear();
        }

        private static void VerifyAnnouncedAfterFocus(AnnouncementAndFocusRecorder recorder, string announcement, string focusedName)
        {
            List<string> events = recorder.WaitForBoth(announcement, focusedName);
            Verify.IsGreaterThan(events.IndexOf(announcement), events.IndexOf("focus: " + focusedName),
                "Focus moved after the announcement, so a screen reader stops speaking it. Events: " + string.Join(" | ", events));
        }

        // Records InfoBar announcements and focus changes in the order in which a UIA client receives them.
        private sealed class AnnouncementAndFocusRecorder :
            UIAutomationClient.IUIAutomationNotificationEventHandler,
            UIAutomationClient.IUIAutomationFocusChangedEventHandler,
            IDisposable
        {
            private const int UIA_ProcessIdPropertyId = 30002;
            private const int UIA_NamePropertyId = 30005;
            private readonly int _appProcessId = TestEnvironment.Application.Process.Id;
            private readonly UIAutomationClient.IUIAutomation5 _automation = (UIAutomationClient.IUIAutomation5)new UIAutomationClient.CUIAutomation8Class();
            private readonly object _gate = new object();
            private readonly List<string> _events = new List<string>();

            public AnnouncementAndFocusRecorder()
            {
                var cacheRequest = _automation.CreateCacheRequest();
                cacheRequest.AddProperty(UIA_ProcessIdPropertyId);
                cacheRequest.AddProperty(UIA_NamePropertyId);
                _automation.AddFocusChangedEventHandler(cacheRequest, this);
                _automation.AddNotificationEventHandler(_automation.GetRootElement(), UIAutomationClient.TreeScope.TreeScope_Subtree, null, this);
            }

            public void Dispose()
            {
                _automation.RemoveAllEventHandlers();
            }

            public void HandleNotificationEvent(UIAutomationClient.IUIAutomationElement sender, UIAutomationClient.NotificationKind kind,
                UIAutomationClient.NotificationProcessing processing, string displayString, string activityId)
            {
                if (activityId == "InfoBarOpenedActivityId" || activityId == "InfoBarClosedActivityId")
                {
                    lock (_gate) { _events.Add("announcement: " + displayString); }
                }

                // Do not keep the InfoBar's UIA provider alive from here. The tests that remove the InfoBar depend on that.
                global::System.Runtime.InteropServices.Marshal.ReleaseComObject(sender);
            }

            public void HandleFocusChangedEvent(UIAutomationClient.IUIAutomationElement sender)
            {
                // Focus events come from the whole desktop.
                if (sender.CachedProcessId == _appProcessId)
                {
                    lock (_gate) { _events.Add("focus: " + sender.CachedName); }
                }
            }

            public void Clear()
            {
                lock (_gate) { _events.Clear(); }
            }

            public List<string> Events()
            {
                lock (_gate) { return new List<string>(_events); }
            }

            // UIA events arrive on another thread after the action.
            public List<string> WaitForBoth(string announcement, string focusedName, int timeoutMs = 5000)
            {
                var stopwatch = global::System.Diagnostics.Stopwatch.StartNew();
                List<string> events;
                while (!(events = Events()).Contains(announcement) || !events.Contains("focus: " + focusedName))
                {
                    if (stopwatch.ElapsedMilliseconds >= timeoutMs)
                    {
                        Verify.Fail($"Expected '{announcement}' and a focus change to '{focusedName}'. Events: {string.Join(" | ", events)}");
                    }
                    global::System.Threading.Thread.Sleep(50);
                }
                return events;
            }

            // Returns once no event has arrived for quietMs, or after timeoutMs.
            public void WaitForQuiet(int quietMs = 300, int timeoutMs = 3000)
            {
                var stopwatch = global::System.Diagnostics.Stopwatch.StartNew();
                int count = Events().Count;
                long changedAt = 0;
                while (stopwatch.ElapsedMilliseconds - changedAt < quietMs && stopwatch.ElapsedMilliseconds < timeoutMs)
                {
                    global::System.Threading.Thread.Sleep(50);
                    int current = Events().Count;
                    if (current != count)
                    {
                        count = current;
                        changedAt = stopwatch.ElapsedMilliseconds;
                    }
                }
            }
        }

        void VerifyIsPrettyClose(int a, int b, string message)
        {
            // Due to rounding between float and int, just make sure the values are pretty close
            Verify.IsTrue(a <= b + 1 && a >= b - 1, message + ": expected " + a + ", actual " + b);
        }

        Button FindCloseButton(UIObject parent)
        {
            foreach (UIObject elem in parent.Children)
            {
                if (elem.Name.Equals("Close"))
                {
                    return new Button(elem);
                }
            }
            Log.Comment("Did not find Close button for object " + parent.Name);
            return null;
        }

        void Check(string checkboxName)
        {
            CheckBox checkBox = FindElement.ByName<CheckBox>(checkboxName);
            checkBox.Check();
            Log.Comment("Checked " + checkboxName + " checkbox");
            Wait.ForIdle();
        }

        void Uncheck(string checkboxName)
        {
            CheckBox checkBox = FindElement.ByName<CheckBox>(checkboxName);
            checkBox.Uncheck();
            Log.Comment("Unchecked " + checkboxName + " checkbox");
            Wait.ForIdle();
        }
    }
}
