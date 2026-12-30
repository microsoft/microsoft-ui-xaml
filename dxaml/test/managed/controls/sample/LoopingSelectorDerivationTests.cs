// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using System.Collections.Generic;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Tests.Common;
using XamlControls = Microsoft.UI.Xaml.Controls;

#if MUX_PRERELEASE
namespace Microsoft.UI.Xaml.Tests.Controls
{
    [TestClass]
    public class LoopingSelectorDerivationTests : XamlTestsBase
    {
        private sealed class DerivedLoopingSelector : XamlControls.Primitives.LoopingSelector
        {
        }

        [ClassInitialize]
        [TestProperty("BinaryUnderTest", "Microsoft.UI.Xaml.dll")]
        [TestProperty("RunAs", "UAP")]
        [TestProperty("UAP:Praid", "XamlManagedTAEFTests")]
        [TestProperty("Classification", "Integration")]
        public static void Setup(TestContext context) => XamlTestsBase.SetupBase(context);

        [ClassCleanup]
        public void Cleanup() => base.CommonClassCleanup();

        [TestMethod]
        public void CanDerive()
        {
            UIExecutor.Execute(() =>
            {
                var selector = new DerivedLoopingSelector();
                var peer = FrameworkElementAutomationPeer.CreatePeerForElement(selector);
                Verify.IsNotNull(peer);
                var children = peer.GetChildren();
                Verify.IsTrue(children == null || children.Count == 0);

                selector.Items = new List<object>();
                selector.Items = new List<object> { "One", "Two" };
                selector.ItemHeight = 32;
                selector.Items = null;
                selector.Items = new List<object> { "Three" };
            });
        }
    }
}
#endif
