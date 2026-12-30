# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(OfferableHeap STATIC
    ../OfferableMemory.cpp
    ../inc/OfferableMemory.h
)
add_library(WinUI::OfferableHeap ALIAS OfferableHeap)

winui_configure_native_target(OfferableHeap)
target_link_libraries(OfferableHeap PRIVATE WinUI::NativeHeaders)

target_include_directories(OfferableHeap PRIVATE
    ../inc
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/base/inc
    ${WINUI_WilRoot}/include
)

target_compile_definitions(OfferableHeap PRIVATE
    CASE_SENSITIVE_COMPARE=1
    USE_COM_CONTEXT_DEF
    _WCTYPE_INLINE_DEFINED
    UNICODE
    _UNICODE
    BUILD_ON_WINDOWS=1
    BUILD_ON_WIN8
    WIL_SUPPRESS_PRIVATE_API_USE
)

set_target_properties(OfferableHeap PROPERTIES
    COMPILE_PDB_NAME Microsoft.UI.Xaml.OfferableHeap
    OUTPUT_NAME Microsoft.UI.Xaml.OfferableHeap
)
winui_set_target_output_directory(
    OfferableHeap
    dxaml/xcp/components/offerableheap/lib
)
