// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using MUXControlsTestApp.Utilities;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Private.Controls;
using Windows.Foundation;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public class ScrollViewerAdapterReAdaptTests : ApiTestBase
    {
        // Scenario: adapt the same loaded ScrollViewer twice with one ScrollViewerIRefreshInfoProviderAdapter, then a second
        //           ScrollViewer, then a ScrollViewer without content (which must fail), then the second ScrollViewer again.
        // Expected: every successful Adapt returns a new IRefreshInfoProvider in its initial state (not interacting,
        //           execution ratio 0.8, "InteractionRatio" property, its own CompositionPropertySet); adapting a
        //           ScrollViewer without content fails with ArgumentException even after a successful Adapt, and the
        //           adapter still works afterwards.
        // A failure means: re-adapting (as RefreshContainer does when its content changes) reuses or leaks the previous
        //           provider, or leaves the adapter unusable after a failed Adapt.
        [TestMethod]
        [TestProperty("Description", "Verifies re-adapting ScrollViewers with one ScrollViewerIRefreshInfoProviderAdapter returns fresh providers, rejects a content-less ScrollViewer and recovers.")]
        public void AdaptTwiceReplacesInfoProvider()
        {
            RunOnUIThreadGuarded(() =>
            {
                var first = new ScrollViewer() { Content = new Button() { Content = "First" }, Height = 100 };
                var second = new ScrollViewer() { Content = new Button() { Content = "Second" }, Height = 100 };
                var empty = new ScrollViewer() { Height = 100 };
                var panel = new StackPanel();
                panel.Children.Add(first);
                panel.Children.Add(second);
                panel.Children.Add(empty);
                Content = panel;
                Content.UpdateLayout();

                try
                {
                    var size = new Size(1.0f, 1.0f);
                    var adapter = new ScrollViewerIRefreshInfoProviderAdapter(RefreshPullDirection.TopToBottom, null);

                    IRefreshInfoProvider provider1 = adapter.Adapt(first, size);
                    VerifyInitialProvider(provider1, "first Adapt");

                    IRefreshInfoProvider provider2 = adapter.Adapt(first, size);
                    VerifyInitialProvider(provider2, "second Adapt of the same ScrollViewer");
                    Verify.AreNotSame(provider1, provider2, "Re-adapting the same ScrollViewer creates a new provider");
                    Verify.AreNotSame(provider1.CompositionProperties, provider2.CompositionProperties, "Each provider has its own property set");

                    IRefreshInfoProvider provider3 = adapter.Adapt(second, size);
                    VerifyInitialProvider(provider3, "Adapt of another ScrollViewer");
                    Verify.AreNotSame(provider2, provider3, "Adapting another ScrollViewer creates a new provider");

                    Log.Comment("A ScrollViewer without content is rejected after a successful Adapt.");
                    Verify.Throws<ArgumentException>(() => { adapter.Adapt(empty, size); });

                    IRefreshInfoProvider provider4 = adapter.Adapt(second, size);
                    VerifyInitialProvider(provider4, "Adapt after a failed Adapt");
                    Verify.AreNotSame(provider3, provider4, "The adapter creates a new provider after a failed Adapt");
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

        private static void VerifyInitialProvider(IRefreshInfoProvider provider, string context)
        {
            Verify.IsNotNull(provider, "Adapt returns a provider (" + context + ")");
            Verify.IsFalse(provider.IsInteractingForRefresh, "A new provider is not interacting for refresh (" + context + ")");
            Verify.AreEqual(0.8, provider.ExecutionRatio, "A new provider has the default execution ratio (" + context + ")");
            Verify.AreEqual("InteractionRatio", provider.InteractionRatioCompositionProperty, "Interaction ratio property name (" + context + ")");
            Verify.IsNotNull(provider.CompositionProperties, "A new provider has a CompositionPropertySet (" + context + ")");
        }
    }
}
