// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;

using MUXControlsTestApp.Utilities;

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public class XamlControlsResourcesRevealLightsTests : ApiTestBase
    {
        // Scenario: call XamlControlsResources.EnsureRevealLights (kept for compatibility; it only applied to RS3 XAML) on an
        //           element in the live tree, on a detached element and with null, twice each.
        // Expected: no call throws and none of the elements changes: no XamlLight is added to the elements or to the root,
        //           and their tree position and Background stay the same.
        // A failure means: the compatibility API started to modify elements (adding lights) or throws for apps that still
        //           call it.
        [TestMethod]
        [TestProperty("Description", "Verifies XamlControlsResources.EnsureRevealLights is a no-op for live, detached and null elements.")]
        public void EnsureRevealLightsLeavesElementUnchanged()
        {
            RunOnUIThreadGuarded(() =>
            {
                var background = new SolidColorBrush();
                var live = new Border() { Width = 50, Height = 50, Background = background };
                var root = new StackPanel();
                root.Children.Add(live);
                Content = root;
                Content.UpdateLayout();
                var detached = new Button() { Content = "Detached" };

                try
                {
                    UIElement xamlRootContent = live.XamlRoot.Content;
                    Verify.IsNotNull(xamlRootContent, "The live element has a XamlRoot content");
                    int rootLights = xamlRootContent.Lights.Count;
                    Verify.AreEqual(0, live.Lights.Count, "Precondition: the live element has no lights");
                    Verify.AreEqual(0, detached.Lights.Count, "Precondition: the detached element has no lights");

                    for (int call = 1; call <= 2; call++)
                    {
                        XamlControlsResources.EnsureRevealLights(live);
                        XamlControlsResources.EnsureRevealLights(detached);
                        XamlControlsResources.EnsureRevealLights(null);

                        Verify.AreEqual(0, live.Lights.Count, "No light is added to the live element (call " + call + ")");
                        Verify.AreEqual(0, root.Lights.Count, "No light is added to the live element's parent (call " + call + ")");
                        Verify.AreEqual(rootLights, xamlRootContent.Lights.Count, "No light is added to the root (call " + call + ")");
                        Verify.AreEqual(0, detached.Lights.Count, "No light is added to the detached element (call " + call + ")");
                        Verify.AreSame(background, live.Background, "The live element keeps its Background (call " + call + ")");
                        Verify.AreSame(root, live.Parent, "The live element stays in the tree (call " + call + ")");
                        Verify.AreEqual(1, root.Children.Count, "The tree is unchanged (call " + call + ")");
                        Verify.IsNull(detached.Parent, "The detached element stays detached (call " + call + ")");
                        Verify.IsNull(detached.XamlRoot, "The detached element gets no XamlRoot (call " + call + ")");
                    }
                }
                finally
                {
                    Content = null;
                }
            });
            IdleSynchronizer.Wait();
        }

        // Runs a test body on the UI thread and turns an unexpected exception into a test failure. RunOnUIThread rethrows
        // on the UI thread, which would end the test host instead of failing the test.
        private static void RunOnUIThreadGuarded(Action body)
        {
            RunOnUIThread.Execute(() =>
            {
                try
                {
                    body();
                }
                catch (Exception e)
                {
                    Verify.Fail("Unexpected exception on the UI thread: " + e);
                }
            });
        }
    }
}
