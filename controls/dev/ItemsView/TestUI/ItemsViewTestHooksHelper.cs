// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using Microsoft.UI.Xaml.Controls;
using Windows.Foundation;

using PrivateHooks = Microsoft.UI.Private.Controls.ItemsViewTestHooks;

namespace MUXControlsTestApp.Utilities
{
    // Release builds of the product do not contain Microsoft.UI.Private.Controls.ItemsViewTestHooks, and using it there fails
    // with CLASS_E_CLASSNOTAVAILABLE. The template parts are therefore read through public API, which works in every build.
    // Members marked "Debug only" have no public equivalent: check ArePrivateHooksAvailable before using them.
    public static class ItemsViewTestHooksHelper
    {
        public static bool ArePrivateHooksAvailable => PlatformConfiguration.IsDebugBuildConfiguration();

        public static ScrollView GetScrollViewPart(ItemsView itemsView) => itemsView?.ScrollView;

        // The ItemsView templates used by the tests host PART_ItemsRepeater directly in PART_ScrollView.
        public static ItemsRepeater GetItemsRepeaterPart(ItemsView itemsView) => itemsView?.ScrollView?.Content as ItemsRepeater;

        // Debug only.
        public static SelectionModel GetSelectionModel(ItemsView itemsView) => PrivateHooks.GetSelectionModel(itemsView);

        // Debug only.
        public static Point GetKeyboardNavigationReferenceOffset(ItemsView itemsView) => PrivateHooks.GetKeyboardNavigationReferenceOffset(itemsView);

        // Debug only.
        public static event TypedEventHandler<ItemsView, object> KeyboardNavigationReferenceOffsetChanged
        {
            add => PrivateHooks.KeyboardNavigationReferenceOffsetChanged += value;
            remove => PrivateHooks.KeyboardNavigationReferenceOffsetChanged -= value;
        }
    }
}
