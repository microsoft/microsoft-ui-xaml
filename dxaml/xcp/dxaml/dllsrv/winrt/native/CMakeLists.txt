# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

set(_output_directory
    "${CMAKE_BINARY_DIR}/$<CONFIG>/dxaml/xcp/dxaml/dllsrv/winrt/native"
)
set(_resource "${_output_directory}/WinUI.res")
set(_mui_resource "${_output_directory}/WinUI.muires")
set(_resource_source
    "${CMAKE_CURRENT_SOURCE_DIR}/../Microsoft.UI.Xaml.common.rc"
)
set(_mui_config "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/inc/mui.rcconfig")
set(_etw_directory "${WINUI_BUILD_ROOT}/dxaml/xcp/dxaml/manifest")
set(_etw_message
    "${_etw_directory}/Microsoft-Windows-XAML-ETWEvents_MSG00001.bin"
)
set(_etw_template
    "${_etw_directory}/Microsoft-Windows-XAML-ETWEventsTEMP.BIN"
)

add_custom_command(
    OUTPUT "${_resource}" "${_mui_resource}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${_output_directory}"
    COMMAND
        WinUI::Rc
        /nologo
        /l0x0409
        /c1252
        /DUNICODE
        /D_UNICODE
        "$<$<CONFIG:chk>:/DDEBUG;/DDBG=1;/DXAMLPROFILER_ENABLED=1>"
        "$<$<CONFIG:fre>:/DNDEBUG>"
        /fm "${_mui_resource}"
        /q "${_mui_config}"
        /r
        /fo "${_resource}"
        "/I${WINUI_REPOSITORY_ROOT}/dxaml/xcp/inc"
        "/I${WINUI_WinUIDetailsRoot}/build/native/include/ColorHelper"
        "/I${WINUI_BUILD_ROOT}/Temp"
        "/I${_etw_directory}"
        "${_resource_source}"
    DEPENDS
        "${_resource_source}"
        "${_mui_config}"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/inc/WinUIrc.ver"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/inc/localizedResource.h"
        "${WINUI_PRODUCT_INFO_HEADER}"
        "${WINUI_SOURCE_REVISION_HEADER}"
        WinUI::Rc
        "${WINUI_RC_DLL}"
        "${_etw_message}"
        "${_etw_template}"
        WinUISourceRevisionHeader
        XamlEtwHeader
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMAND_EXPAND_LISTS
    VERBATIM
)

add_custom_target(MicrosoftUIXamlResources DEPENDS
    "${_resource}"
    "${_mui_resource}"
)
add_dependencies(MicrosoftUIXamlResources
    WinUISourceRevisionHeader
    XamlEtwHeader
)

winui_set_generated_external_objects(
    "${_resource}"
    "${_mui_resource}"
)

set(_mux_archives
    ProductionPch
    Base
    DependencyLocator
    CriticalSection
    RuntimeEnabledFeatures
    Math
    CValue
    Com
    Lifetime
    NameScope
    Deferral
    Animation
    XString
    ProductionExceptPch
    Transforms
    Elements
    EventArgs
    CompTree
    Moco
    Instrumentation
    DependencyObject
    DependencyObjectMin
    PrimitiveDependencyObjects
    VisualStateMachine
    Legacy
    RelativePanel
    ItemIndexRangeHelper
    XamlResources
    Style
    StaticPal
    Metadata
    DynamicMetadataStorage
    Brushes
    Qualifiers
    MediaImaging
    OfferableHeap
    Threading
    Input
    VisualStatesHelper
    Colors
    Theming
    ThemingInterop
    Mrt
    GraphicsUtility
    ThemeAnimationsHelper
    AKExport
    AKAccessKey
    AKParser
    AKModeContainer
    KeyTips
    LiveReorderHelper
    OneCoreTransforms
    XYFocus
    FocusSelection
    FocusProperties
    FocusObserver
    FocusMovement
    FocusExport
    DiagnosticsInterop
    KeyboardAcceleratorUtility
    Text
    Gestures
    KeyDownUp
    InputValidation
    GesturesExport
    ContentRoot
    Scaling
    Xcpcore
    Common
    ElementsPch
    CoreElements
    Elements2
    ElementsExceptPch
    ElementsExcept
    CoreInput
    CoreHW
    CoreText
    ProductParserPch
    ParserCore
    ParserRuntime
    MediaEngine
    NativeTextCommon
    NativeTextControls
    HostPalPlatMisc
    PlatWinBrowserDesktop
    PlatWinDesktop
    ControlBase
    Shared
    UIUtils
    Download
    WinrtPch
    WinrtGeneratedClasses
    WinrtFactories
    WinrtControls2
    WinrtControls3
    WinrtAutomation
    WinrtExceptPch
    WinrtExceptions
    ProductDynamicMetadata
    CoreControlsGenerated
    WinrtFoundation
    WinrtFoundation2
    WinrtControls
    ExtMetadataProvider
    Experimental
    WinUri
    Allocation
    TerminateProcessOnOOM
    InputPane
    XboxUtility
    DesktopUtility
    ValueBoxer
    Collection
    FocusRect
    UIBridgeFocus
    XamlDiagnostics
    Flyweight
    SimpleProperties
    WindowChrome
    PALDebug
)

add_library(MicrosoftUIXaml SHARED
    ../dllentry.cpp
    ../Microsoft.UI.Xaml.def
    "${_resource}"
)
add_library(WinUI::MicrosoftUIXaml ALIAS MicrosoftUIXaml)
add_dependencies(MicrosoftUIXaml MicrosoftUIXamlResources)

winui_configure_winrt_product_target(
    MicrosoftUIXaml
    EXCEPTION_POLICY COMPILER_ONLY
)
target_precompile_headers(
    MicrosoftUIXaml
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../precomp.h"
)
target_include_directories(MicrosoftUIXaml PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/.."
)
target_compile_definitions(MicrosoftUIXaml PRIVATE
    _ATL_NO_AUTOMATIC_NAMESPACE
    UNLOADABLE_DELAYLOAD_IMPLEMENTATION
)
target_link_libraries(MicrosoftUIXaml PRIVATE
    WinUI::SpectreLegacyStdioFloatRounding
    ${_mux_archives}
    runtimeobject.lib
    WindowsApp.lib
    windowscodecs.lib
    shlwapi.lib
    d3d11.lib
    dxgi.lib
    d2d1.lib
    dwrite.lib
    windows.data.pdf.lib
    dxguid.lib
    dwmapi.lib
    xmllite.lib
    CoreMessaging.lib
    urlmon.lib
    OneCoreUAP.lib
    imm32.lib
    uxtheme.lib
    Dbghelp.lib
    mfuuid.lib
    muiload.lib
    ninput.lib
    userenv.lib
    powrprof.lib
    advapi32.lib
    dcomp.lib
    gdi32.lib
    ole32.lib
    oleaut32.lib
    uuid.lib
    user32.lib
    propsys.lib
    shell32.lib
    UIAutomationCore.lib
    crypt32.lib
    setupapi.lib
    ntdll.lib
    mincore.lib
    onecore.lib
    ShCore.lib
    winspool.lib
    comdlg32.lib
    odbc32.lib
    odbccp32.lib
    WinUI::FrameworkUdk
    WinUI::XamlInternal
    WinUI::XamlInternal2
    WinUI::IxpDispatching
    "$<TARGET_FILE:WinUI::SpectreAtl>"
    dloadhelper.lib
)
winui_link_clang_legacy_stdio_definitions(MicrosoftUIXaml)
target_link_options(MicrosoftUIXaml PRIVATE
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/APPCONTAINER:NO>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/DEBUG:FULL>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/DELAYLOAD:CoreMessaging.dll>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/DELAYLOAD:crypt32.dll>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/DELAYLOAD:d2d1.dll>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/DELAYLOAD:d3d11.dll>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/DELAYLOAD:dcomp.dll>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/DELAYLOAD:dwmapi.dll>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/DELAYLOAD:dxgi.dll>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/DELAYLOAD:ext-ms-win-imm-l1-*.dll>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/DELAYLOAD:ext-ms-win-uiacore-l1-*.dll>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/DELAYLOAD:imm32.dll>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/DELAYLOAD:microsoft.ui.xaml.internal.dll>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/DELAYLOAD:propsys.dll>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/DELAYLOAD:shell32.dll>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/DELAYLOAD:uiautomationcore.dll>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/DELAYLOAD:windowscodecs.dll>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/DELAYLOAD:Windows.Data.Pdf.dll>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/DELAYLOAD:xmllite.dll>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/GUARD:CF>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/IGNORE:4099,4189,4199>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/INTEGRITYCHECK>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/MANIFEST:NO>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/MERGE:_RDATA=.rdata>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/PDBALTPATH:$<TARGET_PDB_FILE_NAME:MicrosoftUIXaml>>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/STACK:0x100000,0x10000>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/SUBSYSTEM:CONSOLE,6.02>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/VERSION:255.255>"
)
set_target_properties(MicrosoftUIXaml PROPERTIES
    COMPILE_PDB_NAME Microsoft.ui.xaml
    LINK_LIBRARIES_STRATEGY REORDER_MINIMALLY
    LINK_WARNING_AS_ERROR TRUE
    OUTPUT_NAME Microsoft.ui.xaml
    PDB_NAME Microsoft.ui.xaml
)
winui_set_target_output_directory(
    MicrosoftUIXaml
    dxaml/xcp/dxaml/dllsrv/winrt/native
)
winui_enable_pgo(
    MicrosoftUIXaml
    DATABASE Microsoft.UI.Xaml.pgd
    OUTPUT_DIRECTORY dxaml/xcp/dxaml/dllsrv/winrt/native
)

add_library(MicrosoftUIXamlMui MODULE "${_mui_resource}")
add_library(WinUI::MicrosoftUIXamlMui ALIAS MicrosoftUIXamlMui)
add_dependencies(MicrosoftUIXamlMui MicrosoftUIXamlResources)
target_link_options(MicrosoftUIXamlMui PRIVATE
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NOENTRY>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB>"
)
set_target_properties(MicrosoftUIXamlMui PROPERTIES
    LINKER_LANGUAGE CXX
    OUTPUT_NAME Microsoft.ui.xaml.dll
    PREFIX ""
    SUFFIX .mui
)
winui_set_target_output_directory(
    MicrosoftUIXamlMui
    dxaml/xcp/dxaml/dllsrv/winrt/native
)

add_custom_target(Mux DEPENDS MicrosoftUIXaml MicrosoftUIXamlMui)
