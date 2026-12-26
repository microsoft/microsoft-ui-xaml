# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(NativeTextControls STATIC
    HWRenderTarget.cpp
    HWSolidColorBrush.cpp
    HWStrokeStyle.cpp
    HwTextBitmap.cpp
    PasswordBox.cpp
    RichEditBox.cpp
    RichEditOleCallback.cpp
    RichTextBlockCommandHandler.cpp
    TextBlockCommandHandler.cpp
    RichEditBoxAutomationPeer.cpp
    TextBoxAutomationPeer.cpp
    PasswordBoxAutomationPeer.cpp
    TextBoxBaseAutomationPeer.cpp
    TextBox.cpp
    TextBoxBase.cpp
    TextBoxCommandHandler.cpp
    TextControlsPinvokes.cpp
    TextBoxView.cpp
    TextServicesHost.cpp
    TextContextMenu.cpp
    TextContextMenuCommandHandler.cpp
    TextBoxUIManagerEventSink.cpp
    PrivateTextInputSettings.cpp
    LinguisticsHelper.cpp
    Util.cpp
)
add_library(WinUI::NativeTextControls ALIAS NativeTextControls)

winui_configure_core_product_target(NativeTextControls)
target_precompile_headers(NativeTextControls PRIVATE precomp.h)
target_include_directories(NativeTextControls PRIVATE
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/text/Classification"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/text/RichTextServices/inci"
)

set_target_properties(NativeTextControls PROPERTIES OUTPUT_NAME "Native.Text.Controls")
winui_set_target_output_directory(NativeTextControls "dxaml\\xcp\\core\\native\\text\\Controls")
