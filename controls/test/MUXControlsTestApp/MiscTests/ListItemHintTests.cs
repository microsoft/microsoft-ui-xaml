// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Resources;
using MUXControlsTestApp.Utilities;
using WEX.TestExecution;
using WEX.TestExecution.Markup;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public partial class ListItemHintTests : ApiTestBase
    {
        private sealed partial class HintResourceLoader : CustomXamlResourceLoader
        {
            public int Requests { get; private set; }

            protected override object GetResource(string resourceId, string objectType, string propertyName, string propertyType)
            {
                if (resourceId == "SelectionHintMarker")
                {
                    Requests++;
                    return "selection hint";
                }
                return null;
            }
        }

        [TestMethod]
        public void ListViewItemDefersInactiveHintStoryboard() => VerifyHintStates(false);

        [TestMethod]
        public void GridViewItemDefersInactiveHintStoryboard() => VerifyHintStates(true);

        private void VerifyHintStates(bool useGridView)
        {
            CustomXamlResourceLoader previousLoader = null;
            HintResourceLoader loader = null;
            ListViewBase list = null;
            SelectorItem item = null;
            Grid root = null;
            Border reorderMarker = null;
            int requestsBeforeHint = -1;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    previousLoader = CustomXamlResourceLoader.Current;
                    CustomXamlResourceLoader.Current = loader = new HintResourceLoader();
                    var resources = new ResourceDictionary { Source = new Uri("ms-appx:///MiscTests/ListItemHintTemplate.xaml") };
                    list = useGridView ? (ListViewBase)new GridView() : new ListView();
                    item = useGridView ? (SelectorItem)new GridViewItem() : new ListViewItem();
                    item.Template = (ControlTemplate)resources["HintTemplate"];
                    Canvas.SetZIndex(item, 7);
                    list.IsHitTestVisible = false;
                    list.Items.Add(item);
                    Content = list;
                    list.UpdateLayout();
                    root = (Grid)VisualTreeHelper.GetChild(item, 0);
                    reorderMarker = (Border)root.Children[0];
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual("rest", reorderMarker.Tag as string, "The default reorder storyboard should run.");
                    list.SelectedIndex = 0;
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(72d, root.MinWidth, "Selection should still drive the template.");
                    // Inspect the resource, not the group collection: enumerating the groups would materialize them.
                    requestsBeforeHint = loader.Requests;
                    Verify.IsTrue(VisualStateManager.GoToState(item, "NoSelectionHint", false));
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual("selection hint", root.Tag as string);
                    Verify.IsTrue(loader.Requests > 0, "Entering the custom hint must realize its storyboard.");
                    Verify.AreEqual(7, Canvas.GetZIndex(item), "Completing hint storyboards must preserve app z-order.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    CustomXamlResourceLoader.Current = previousLoader;
                    Content = null;
                });
            }

            Verify.AreEqual(0, requestsBeforeHint, "Applying the template must not realize the inactive hint storyboard.");
        }
    }
}
