// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using Microsoft.UI.Xaml.Tests.Common;
using XamlControls = Microsoft.UI.Xaml.Controls;

namespace Microsoft.UI.Xaml.Tests.Controls
{
    [TestClass]
    public class ItemCollectionDerivationTests : XamlTestsBase
    {
        private sealed class DerivedItemCollection : XamlControls.ItemCollection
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
                var items = new DerivedItemCollection();
                items.Add("first");
                items.Insert(0, "second");
                Verify.AreEqual(2, items.Count);
                Verify.AreEqual("second", items[0]);
                items.RemoveAt(0);
                Verify.AreEqual("first", items[0]);
                items.Clear();
                Verify.AreEqual(0, items.Count);

                // Verify that normal ItemsControl-owned collections still support the same operations.
                var list = new XamlControls.ListView();
                list.Items.Add("owned");
                Verify.AreEqual(1, list.Items.Count);
                list.Items.Clear();
                Verify.AreEqual(0, list.Items.Count);
            });
        }
    }
}
