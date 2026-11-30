# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(PhoneAllocationStubs STATIC stubs.cpp)
add_library(WinUI::PhoneAllocationStubs ALIAS PhoneAllocationStubs)

winui_configure_core_bootstrap_target(
    PhoneAllocationStubs
    EXCEPTION_POLICY COMPILER_ONLY
)
target_include_directories(PhoneAllocationStubs PRIVATE
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/criticalsection/inc"
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/allocation/inc"
)

set_target_properties(PhoneAllocationStubs PROPERTIES
    COMPILE_PDB_NAME Microsoft.UI.Xaml.Allocation.Stubs
    OUTPUT_NAME Microsoft.UI.Xaml.Allocation.Stubs
)
winui_set_target_output_directory(
    PhoneAllocationStubs
    dxaml/xcp/components/allocation/stubs
)
