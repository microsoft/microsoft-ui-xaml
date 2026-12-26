# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(HostPalPlatMisc STATIC
    win/browserdesktop/PlatWinBrowserHost.cpp
    win/browserdesktop/WinBrowserHost.cpp
    win/browserdesktop/windwnreq.cpp
    win/desktop/BrowserHost.cpp
    ../pal/common/CommonPlatformUtilities.cpp
    ../pal/common/CommonPrintingData.cpp
    ../pal/common/ctypes.cpp
    ../pal/common/downloadrequestinfo.cpp
    ../pal/common/matrix.cpp
    ../pal/common/MemoryStream.cpp
    ../pal/common/MemoryStreamBuffer.cpp
    ../pal/common/MsResourceHelpers.cpp
    ../pal/common/refcounting.cpp
    ../pal/common/UriXStringGetters.cpp
    ../pal/common/BasePALResource.cpp
    ../pal/win/DWriteFontAndScriptServices.cpp
    ../pal/win/DWriteTextAnalyzer.cpp
    ../pal/win/DWriteFontCollection.cpp
    ../pal/win/DWriteFontFamily.cpp
    ../pal/win/DWriteFontFace.cpp
    ../pal/win/WinPlatformUtilities.cpp
    ../plat/win/common/math.cpp
    ../plat/win/common/memory.cpp
    ../plat/win/common/purecall.cpp
    ../plat/win/common/WinFile.cpp
    ../plat/win/common/WinPrintingData.cpp
    ../plat/win/common/WinStream.cpp
)
add_library(WinUI::HostPalPlatMisc ALIAS HostPalPlatMisc)

winui_configure_core_bootstrap_target(HostPalPlatMisc)
target_compile_definitions(HostPalPlatMisc PRIVATE ENABLE_UIAUTOMATION)
target_precompile_headers(
    HostPalPlatMisc
    PRIVATE "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/precomp.h"
)

set_target_properties(HostPalPlatMisc PROPERTIES
    COMPILE_PDB_NAME hostpalplatmisc
    OUTPUT_NAME hostpalplatmisc
)
winui_set_target_output_directory(HostPalPlatMisc dxaml/xcp)
