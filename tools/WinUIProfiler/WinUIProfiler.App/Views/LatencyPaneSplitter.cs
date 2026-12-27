// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Input;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;

namespace WinUIProfiler.App.Views;

public sealed class LatencyPaneSplitter : UserControl
{
    private readonly Thumb grip = new();
    private readonly InputSystemCursor columns = InputSystemCursor.Create(InputSystemCursorShape.SizeWestEast);
    private readonly InputSystemCursor rows = InputSystemCursor.Create(InputSystemCursorShape.SizeNorthSouth);

    public LatencyPaneSplitter()
    {
        Content = grip;
        ProtectedCursor = columns;
        RegisterPropertyChangedCallback(TagProperty, (_, _) => ProtectedCursor = Tag is "Rows" ? rows : columns);
        RegisterPropertyChangedCallback(AutomationProperties.NameProperty,
            (_, _) => AutomationProperties.SetName(grip, AutomationProperties.GetName(this)));
        grip.DragDelta += (_, args) => DragDelta?.Invoke(this, args);
    }

    public Style GripStyle { get => grip.Style; set => grip.Style = value; }

    public event DragDeltaEventHandler? DragDelta;
}
