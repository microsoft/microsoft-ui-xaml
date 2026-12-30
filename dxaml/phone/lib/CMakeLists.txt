# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(PhoneSignatureControls STATIC
    PhoneTypes.g.cpp
    AutomationHelper.cpp
    DatePickerFlyout_Partial.cpp
    DatePickerFlyoutPresenter_Partial.cpp
    DatePickerFlyoutPresenterAutomationPeer_Partial.cpp
    DatePickerFlyoutItem_Partial.cpp
    DateTimePickerFlyoutHelper.cpp
    ElevationHelper.cpp
    NavigateTransitionHelper.cpp
    LoopingSelector_Partial.cpp
    LoopingSelectorAutomationPeer_Partial.cpp
    LoopingSelectorItem_Partial.cpp
    LoopingSelectorItemAutomationPeer_Partial.cpp
    LoopingSelectorItemDataAutomationPeer_Partial.cpp
    LoopingSelectorPanel_Partial.cpp
    Pivot_Partial.cpp
    PivotHeaderManager.cpp
    Pivot_Automation_Partial.cpp
    Pivot_SlideInEffect_Partial.cpp
    PivotPanel_Partial.cpp
    PivotAutomationPeer_Partial.cpp
    PivotItem_Partial.cpp
    PivotItemAutomationPeer_Partial.cpp
    PivotItemDataAutomationPeer_Partial.cpp
    PivotHeaderItem.cpp
    PivotItemEventArgs.cpp
    SelectionExports.cpp
    ThemeTransitions.cpp
    TimePickerFlyout_Partial.cpp
    TimePickerFlyoutPresenter_Partial.cpp
    TimePickerFlyoutPresenterAutomationPeer_Partial.cpp
    PickerFlyoutBase_Partial.cpp
    PickerFlyout_Partial.cpp
    PickerFlyoutPresenter_Partial.cpp
    PickerFlyoutPresenterAutomationPeer_Partial.cpp
    ListPickerFlyout_Partial.cpp
    ListPickerFlyoutPresenter_Partial.cpp
    ListPickerFlyoutPresenterAutomationPeer_Partial.cpp
    JumpListHelper.cpp
    JumpListItemForegroundConverter_Partial.cpp
    JumpListItemBackgroundConverter_Partial.cpp
    PlatformHelpers.cpp
    ValueHelpers.cpp
    PivotHeaderPanel_Partial.cpp
)
add_library(WinUI::PhoneSignatureControls ALIAS PhoneSignatureControls)

winui_configure_native_target(PhoneSignatureControls)
target_link_libraries(
    PhoneSignatureControls
    PRIVATE WinUI::ComponentCompileContext
)
target_precompile_headers(PhoneSignatureControls PRIVATE precomp.h)

set(_xcp "${WINUI_REPOSITORY_ROOT}/dxaml/xcp")
set(_details "${WINUI_WinUIDetailsRoot}/build/native/include")
target_include_directories(PhoneSignatureControls BEFORE PRIVATE
    "${_details}"
    "${_details}/abi"
    "${_details}/Ptls6"
    "${_details}/ColorHelper"
    "${_details}/OrientationSupportedLegacy"
    "${_details}/Misc"
    "${WINUI_BUILD_ROOT}/dxaml/publicHeaders"
    "${WINUI_BUILD_ROOT}/$<CONFIG>/abi/com/inc"
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${WINUI_WINDOWS_SDK_INCLUDE}/ucrt"
    "${WINUI_WilRoot}/include"
    "${WINUI_IxpRoot}/include"
    "${_details}/LiftedIXP"
    "${WINUI_FrameworkUdkRoot}/include"
    "${WINUI_BUILD_ROOT}/projections/ixp/generated/inc"
    "${WINUI_FrameworkUdkRoot}/include/FrameworkUdk"
    "${_xcp}/components/base/inc"
    "${_xcp}/components/lifetime/inc"
    "${_xcp}/components/OneCoreTransforms/inc"
    "${_xcp}/components/pivot/inc"
    "${_xcp}/components/Telemetry/inc"
    "${_xcp}/components/XboxUtility/inc"
    "${_xcp}/components"
    "${_xcp}/inc"
    "${_xcp}/pal/inc"
    "${WINUI_BUILD_ROOT}/$<CONFIG>/abi/units/phone/microsoft.ui.xaml.phone/generated"
    "${WINUI_REPOSITORY_ROOT}/dxaml/phone/inc"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/SatelliteBase/inc"
    "${WINUI_BUILD_ROOT}/$<CONFIG>/dxaml/phone/lib"
)
target_compile_definitions(PhoneSignatureControls PRIVATE
    STRICT
    _WCTYPE_INLINE_DEFINED
)
target_compile_options(PhoneSignatureControls PRIVATE
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/W4>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/sdl>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/wd4458>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/wd4481>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/wd4702>"
    "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/Zm400>"
    "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/Zc:lambda>"
    "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/await:strict>"
)

set_target_properties(PhoneSignatureControls PROPERTIES
    COMPILE_PDB_NAME PhoneSignatureControls
    OUTPUT_NAME PhoneSignatureControls
)
winui_set_target_output_directory(
    PhoneSignatureControls
    dxaml/phone/lib
)
