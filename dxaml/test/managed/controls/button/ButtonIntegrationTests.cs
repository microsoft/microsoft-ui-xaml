// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.
using System;
using System.Runtime.CompilerServices;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;
using Private.Infrastructure;
using Microsoft.UI.Xaml.Tests.Common;
using Microsoft.UI.Xaml.Tests.Common.EventsListeners;

using XamlControls = Microsoft.UI.Xaml.Controls;
using XamlMarkup = Microsoft.UI.Xaml.Markup;
using XamlPeers = Microsoft.UI.Xaml.Automation.Peers;

namespace Microsoft.UI.Xaml.Tests.Controls
{
    [TestClass]
    public class ButtonIntegrationTests : XamlTestsBase
    {
        [ClassInitialize]
        [TestProperty("BinaryUnderTest", "Microsoft.UI.Xaml.dll")]
        [TestProperty("RunAs", "UAP")]
        [TestProperty("UAP:Praid", "XamlManagedTAEFTests")]
        [TestProperty("Classification", "Integration")]
        public static void Setup(TestContext context)
        {
            // Make sure you always call XamlTestsBase.SetupBase
            // here to ensure the test services are initialized.
            XamlTestsBase.SetupBase(context);
        }

        [ClassCleanup]
        public void ClassCleanup()
        {
            base.CommonClassCleanup();
        }

        [TestMethod]
        [TestProperty("Ignore", "True")]
        [TestProperty("Description", "Validates that we can create a button instance instance.")]
        [TestProperty("TestPass:ExcludeOn", "WindowsCore")]
        public void CanInstantiate()
        {
            UIExecutor.Execute(() =>
            {
                var button = new XamlControls.Button();
                Verify.IsNotNull(button);

                var buttonFromParser = XamlMarkup.XamlReader.Load(@"<Button xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'/>"); ;
                Verify.IsNotNull(buttonFromParser);
            });
        }

        [TestMethod]
        [TestProperty("Ignore", "True")]
        [TestProperty("Description", "Validates that we can successfully add/remove a Button from the live tree.")]
        [TestProperty("TestPass:ExcludeOn", "WindowsCore")]
        public void CanEnterAndLeaveLiveTree()
        {
            XamlControls.Button button = null;

            UIExecutor.Execute(() =>
            {
                button = new XamlControls.Button();
            });

            using (var btnLoaded = new EventTester<FrameworkElement, RoutedEventArgs>(button, "Loaded"))
            using (var btnUnloaded = new EventTester<FrameworkElement, RoutedEventArgs>(button, "Unloaded"))
            {
                UIExecutor.Execute(() =>
                {
                    TestServices.WindowHelper.WindowContent = button;
                });
                btnLoaded.Wait();

                UIExecutor.Execute(() =>
                {
                    TestServices.WindowHelper.WindowContent = null;
                });
                btnUnloaded.Wait();
            }
        }

        [TestMethod]
        [TestProperty("Ignore", "True")]
        [TestProperty("Description", "Validates that an event is launched when the button is tapped.")]
        [TestProperty("TestPass:ExcludeOn", "WindowsCore")]
        public void CanClickUsingTap()
        {
            XamlControls.Button button = null;

            UIExecutor.Execute(() =>
            {
                button = new XamlControls.Button();
                TestServices.WindowHelper.WindowContent = button;
            });
            TestServices.WindowHelper.WaitForIdle();
            using (var btnClicked = new EventTester<FrameworkElement, RoutedEventArgs>(button, "Click"))
            {
                UIExecutor.Execute(() =>
                {
                    TestServices.InputHelper.Tap(button);
                });
                btnClicked.Wait();
            }
        }

        [TestMethod]        
        [TestProperty("Description", "Validates that raising an automation event does not crash")]
        public void ValidateAutomationEventDoesNotCrash()
        {
            XamlControls.Grid grid = null;
            XamlControls.Button button = null;
            UIExecutor.Execute(() =>
            {
                grid = new XamlControls.Grid();
                button = new XamlControls.Button();

                grid.Children.Add(button);

                TestServices.WindowHelper.WindowContent = grid;
            });

            TestServices.WindowHelper.WaitForIdle();

            UIExecutor.Execute(() =>
            {
                XamlPeers.AutomationPeer peer = XamlPeers.FrameworkElementAutomationPeer.FromElement(button);
                peer.RaiseAutomationEvent(XamlPeers.AutomationEvents.MenuOpened);
                grid = null;
                button = null;
                TestServices.WindowHelper.WindowContent = null;
            });

            TestServices.WindowHelper.WaitForIdle();
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static WeakReference AttachAndDetachRadioButtonsInGrid(XamlControls.Panel host, params XamlControls.RadioButton[] buttons)
        {
            var root = new XamlControls.Grid();
            foreach (var button in buttons)
            {
                root.Children.Add(button);
            }
            host.Children.Add(root);
            host.UpdateLayout();
            host.Children.Remove(root);
            host.UpdateLayout();
            return new WeakReference(root);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies checking a RadioButton in a detached tree whose root was garbage-collected does not throw, raises Checked, and unchecks siblings in the same group.")]
        public void CheckRadioButtonInDetachedTreeWithCollectedRoot()
        {
            XamlControls.StackPanel host = null;
            try
            {
                UIExecutor.Execute(() =>
                {
                    host = new XamlControls.StackPanel();
                    TestServices.WindowHelper.WindowContent = host;
                });
                TestServices.WindowHelper.WaitForIdle();

                var cases = new (string Label, string GroupName, bool WithSibling, bool SecondGc)[]
                {
                    ("NamedGroupSingle", "DetachedGroupA", false, false),
                    ("UnnamedGroupSingle", null, false, false),
                    ("NamedGroupSibling", "DetachedGroupB", true, false),
                    ("UnnamedGroupSibling", null, true, false),
                    ("NamedGroupPostFinalizer", "DetachedGroupC", true, true),
                };

                foreach (var testCase in cases)
                {
                    XamlControls.RadioButton button1 = null;
                    XamlControls.RadioButton button2 = null;
                    WeakReference rootRef = null;

                    UIExecutor.Execute(() =>
                    {
                        button1 = new XamlControls.RadioButton();
                        if (testCase.GroupName != null)
                        {
                            button1.GroupName = testCase.GroupName;
                        }

                        if (testCase.WithSibling)
                        {
                            button2 = new XamlControls.RadioButton();
                            if (testCase.GroupName != null)
                            {
                                button2.GroupName = testCase.GroupName;
                            }
                            button2.IsChecked = true;
                            rootRef = AttachAndDetachRadioButtonsInGrid(host, button1, button2);
                        }
                        else
                        {
                            rootRef = AttachAndDetachRadioButtonsInGrid(host, button1);
                        }
                    });

                    TestServices.WindowHelper.WaitForIdle();

                    if (testCase.SecondGc)
                    {
                        for (int attempt = 0; attempt < 10 && rootRef.IsAlive; attempt++)
                        {
                            GC.Collect();
                        }
                        Verify.IsFalse(rootRef.IsAlive, $"{testCase.Label}: detached root should be collected before checking");
                        GC.WaitForPendingFinalizers();
                        GC.Collect();
                        GC.WaitForPendingFinalizers();
                        TestServices.WindowHelper.WaitForIdle();
                        GC.Collect();
                    }

                    UIExecutor.Execute(() =>
                    {
                        if (!testCase.SecondGc)
                        {
                            for (int attempt = 0; attempt < 10 && rootRef.IsAlive; attempt++)
                            {
                                GC.Collect();
                            }
                            Verify.IsFalse(rootRef.IsAlive, $"{testCase.Label}: detached root should be collected before checking");
                        }

                        bool checkedRaised = false;
                        bool siblingUncheckedRaised = false;
                        button1.Checked += (s, e) => checkedRaised = true;
                        if (button2 != null)
                        {
                            button2.Unchecked += (s, e) => siblingUncheckedRaised = true;
                        }

                        button1.IsChecked = true;

                        Verify.AreEqual(true, button1.IsChecked, $"{testCase.Label}: button1 should be checked");
                        Verify.IsTrue(checkedRaised, $"{testCase.Label}: Checked event should be raised");

                        // Without WaitForPendingFinalizers, the detached Grid's native core still parents both
                        // buttons while its managed peer is unreachable, so mutual exclusion must still uncheck
                        // button2. After WaitForPendingFinalizers destroys the detached Grid, both buttons are
                        // orphaned and no longer share a parent.
                        if (button2 != null && !testCase.SecondGc)
                        {
                            Verify.AreEqual(false, button2.IsChecked, $"{testCase.Label}: sibling should be unchecked");
                            Verify.IsTrue(siblingUncheckedRaised, $"{testCase.Label}: sibling Unchecked event should be raised");
                        }
                    });
                }

                // Re-entrant detach during peer creation: when DataContextChanged on an unnamed
                // RadioButton detaches it from an initially unpeered parent, UpdateRadioButtonGroup
                // must return cleanly without touching unrelated checked orphans while raising Checked.
                UIExecutor.Execute(() =>
                {
                    var checkedOrphan = new XamlControls.RadioButton { IsChecked = true };
                    var xaml = "<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' " +
                               "xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>" +
                               "<Grid><RadioButton x:Name='TargetRadio'/></Grid></Border>";
                    var outerBorder = (XamlControls.Border)XamlMarkup.XamlReader.Load(xaml);
                    var target = (XamlControls.RadioButton)outerBorder.FindName("TargetRadio");
                    bool checkedRaised = false;
                    target.Checked += (s, e) => checkedRaised = true;
                    target.DataContextChanged += (s, e) =>
                    {
                        if (Microsoft.UI.Xaml.Media.VisualTreeHelper.GetParent(target) is XamlControls.Panel parentPanel)
                        {
                            parentPanel.Children.Remove(target);
                        }
                    };
                    outerBorder.DataContext = new object();

                    target.IsChecked = true;

                    Verify.AreEqual(true, target.IsChecked, "ReentrantDetach: target should be checked");
                    Verify.IsTrue(checkedRaised, "ReentrantDetach: Checked event should be raised");
                    Verify.AreEqual(true, checkedOrphan.IsChecked, "ReentrantDetach: unrelated checked orphan must remain checked");
                });
            }
            finally
            {
                UIExecutor.Execute(() =>
                {
                    host = null;
                    TestServices.WindowHelper.WindowContent = null;
                });
                TestServices.WindowHelper.WaitForIdle();
            }
        }
    }
}
