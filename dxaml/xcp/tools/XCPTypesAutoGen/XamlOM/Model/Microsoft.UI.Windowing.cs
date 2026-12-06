// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.
using XamlOM;
using XamlOM.NewBuilders;

namespace Microsoft.UI.Windowing
{
    [Imported("microsoft.ui.windowing.idl")]
    [WindowsTypePattern]
    public sealed class AppWindow
    {
    }

    // Experimental in IXP. Used by Window.TryLoadPlacementDetails.
    [Imported("microsoft.ui.windowing.idl", IsExperimental = true)]
    [WindowsTypePattern]
    public sealed class AppWindowPlacementDetails
    {
    }

    [Imported("microsoft.ui.windowing.idl", IsExperimental = true)]
    [WindowsTypePattern]
    public enum PlacementReason
    {
        Normal = 0,
        AppLaunch = 1,
        AppRestart = 2,
        NoReasonAdjustment = 3,
    }
}
