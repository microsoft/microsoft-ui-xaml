// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.
using Private.Infrastructure;
using System;
using System.Threading;
using WEX.TestExecution;
using WEX.TestExecution.Markup;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media.Animation;
using Microsoft.UI.Xaml.Navigation;
using Microsoft.UI.Xaml.Tests.Common;

namespace Microsoft.UI.Xaml.Tests.Controls.FrameIntegrationTests
{
    [TestClass]
    public partial class FrameReleasedPagesTests : XamlTestsBase
    {
        [ClassInitialize]
        [TestProperty("BinaryUnderTest", "Microsoft.UI.Xaml.dll")]
        [TestProperty("RunAs", "UAP")]
        [TestProperty("Classification", "Integration")]
        [TestProperty("UAP:Praid", "XamlManagedTAEFTests")]
        public static void Setup(TestContext context)
        {
            AssemblySetup.CommonTestClassSetup();
        }

        [ClassCleanup]
        public void ClassCleanup()
        {
            base.CommonClassCleanup();
        }

        [TestMethod]
        [TestProperty("Description", "With CollectPagesAfterNavigation (on in the test harness), the tree of a page that a Frame navigated away from and doesn't cache is collected once navigation settles, without the app calling the garbage collector.")]
        public void ReleasedPageIsCollectedAfterNavigation()
        {
            Frame frame = null;
            WeakReference releasedContent = null;

            UIExecutor.Execute(() =>
            {
                frame = new Frame();
                TestServices.WindowHelper.WindowContent = frame;
                Verify.IsTrue(frame.Navigate(typeof(Page), null, new SuppressNavigationTransitionInfo()));

                var page = (Page)frame.Content;
                Verify.AreEqual(NavigationCacheMode.Disabled, page.NavigationCacheMode);
                var content = new PageContent();
                page.Content = content;
                releasedContent = new WeakReference(content);
            });
            TestServices.WindowHelper.WaitForIdle();

            // Pages in apps live long enough to reach the oldest generation, where only a full collection frees them.
            // Move this page's content there while the Frame still shows it.
            GC.Collect();
            GC.WaitForPendingFinalizers();
            GC.Collect();
            Verify.AreEqual(GC.MaxGeneration, GC.GetGeneration(releasedContent.Target));

            UIExecutor.Execute(() =>
            {
                Verify.IsTrue(frame.Navigate(typeof(Page), null, new SuppressNavigationTransitionInfo()));
            });
            TestServices.WindowHelper.WaitForIdle();

            // The test doesn't collect from here on. XAML asks for a collection about a second after the navigation.
            bool collected = false;
            for (int attempt = 0; attempt < 50 && !collected; attempt++)
            {
                Thread.Sleep(100);
                collected = !releasedContent.IsAlive;
            }
            Verify.IsTrue(collected, "The tree of the page the Frame navigated away from must be collected without the app calling the garbage collector.");

            UIExecutor.Execute(() =>
            {
                TestServices.WindowHelper.WindowContent = null;
            });
            TestServices.WindowHelper.WaitForIdle();
        }

        // A derived class, like an app's own page: XAML keeps its managed object alive exactly as long as the element.
        private sealed partial class PageContent : UserControl
        {
            public PageContent()
            {
                var panel = new StackPanel();
                for (int i = 0; i < 200; i++)
                {
                    panel.Children.Add(new TextBlock { Text = i.ToString() });
                }
                Content = panel;
            }
        }
    }
}
