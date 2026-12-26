// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using Microsoft.UI.Xaml.Tests.Common;
using XamlControls = Microsoft.UI.Xaml.Controls;

namespace Microsoft.UI.Xaml.Tests.Controls
{
    [TestClass]
    public class UIElementCollectionDerivationTests : XamlTestsBase
    {
        private sealed class DerivedUIElementCollection : XamlControls.UIElementCollection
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
                var elements = new DerivedUIElementCollection();
                var first = new XamlControls.Border();
                var second = new XamlControls.Border();
                elements.Add(first);
                elements.Insert(0, second);
                Verify.AreEqual(2, elements.Count);
                Verify.AreEqual(second, elements[0]);
                elements.RemoveAt(0);
                Verify.AreEqual(first, elements[0]);
                elements.Clear();
                Verify.AreEqual(0, elements.Count);

                // Removed standalone elements can subsequently be used in an actual visual tree.
                var panel = new XamlControls.StackPanel();
                panel.Children.Add(first);
                panel.Children.Add(second);
                Verify.AreEqual(2, panel.Children.Count);
                panel.Children.Clear();
            });
        }
    }
}
