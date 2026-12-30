// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Tests.Common;
using XamlControls = Microsoft.UI.Xaml.Controls;

#if MUX_PRERELEASE
namespace Microsoft.UI.Xaml.Tests.Controls
{
    [TestClass]
    public class LoopingSelectorItemDerivationTests : XamlTestsBase
    {
        private sealed class DerivedLoopingSelectorItem : XamlControls.Primitives.LoopingSelectorItem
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
                var item = new DerivedLoopingSelectorItem { Content = "Standalone item" };
                var peer = FrameworkElementAutomationPeer.CreatePeerForElement(item);
                Verify.IsNotNull(peer);
                var selectionProvider = (ISelectionItemProvider)peer.GetPattern(PatternInterface.SelectionItem);
                Verify.IsFalse(selectionProvider.IsSelected);
                Verify.IsNull(selectionProvider.SelectionContainer);
            });
        }
    }
}
#endif
