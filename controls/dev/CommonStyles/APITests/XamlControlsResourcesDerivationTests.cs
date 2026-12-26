// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using MUXControlsTestApp.Utilities;

using WEX.TestExecution;
using WEX.TestExecution.Markup;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public class XamlControlsResourcesDerivationTests : ApiTestBase
    {
        private sealed class DerivedXamlControlsResources : XamlControlsResources
        {
        }

        [TestMethod]
        public void CanDeriveFromXamlControlsResources()
        {
            RunOnUIThread.Execute(() =>
            {
                var resources = new DerivedXamlControlsResources();
                Verify.IsNotNull(resources["TreeViewItemMinHeight"]);
                resources["DerivedResourcesTestKey"] = "derived";

                var element = new Border();
                element.Resources.MergedDictionaries.Add(resources);
                Verify.AreEqual("derived", element.Resources["DerivedResourcesTestKey"]);
                Verify.IsNotNull(element.Resources["TreeViewItemMinHeight"]);
            });
        }
    }
}
