# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

if(NOT TARGET WinUI::ComponentPchContext OR NOT TARGET ProductionPch)
    message(FATAL_ERROR
        "CriticalSection requires the production component PCH."
    )
endif()

add_library(CriticalSection STATIC
    CStaticLock.cpp
    ../inc/CStaticLock.h
)
add_library(WinUI::CriticalSection ALIAS CriticalSection)

winui_configure_native_target(CriticalSection)
target_link_libraries(CriticalSection PRIVATE WinUI::ComponentPchContext)
target_precompile_headers(CriticalSection REUSE_FROM ProductionPch)

set_target_properties(CriticalSection PROPERTIES
    OUTPUT_NAME Microsoft.UI.Xaml.CriticalSection
)
winui_set_target_output_directory(
    CriticalSection
    dxaml/xcp/components/criticalsection/lib
)
