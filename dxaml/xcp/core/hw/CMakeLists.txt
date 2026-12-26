# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(CoreHW STATIC
    CompositorTreeHost.cpp
    hwwalk.cpp
    hwcompnode.cpp
    DManipData.cpp
    hwtexturemgr.cpp
    hwsurfacecache.cpp
    hwrealization.cpp
    ManipulationTransform.cpp
    ContentRenderer.cpp
    BaseContentRenderer.cpp
    VisualContentRenderer.cpp
    Effects.cpp
    MaxTextureSizeProvider.cpp
    AtlasRequestProvider.cpp
)
add_library(WinUI::CoreHW ALIAS CoreHW)

winui_configure_core_product_target(CoreHW)
target_precompile_headers(CoreHW PRIVATE precomp.h)

set_target_properties(CoreHW PROPERTIES OUTPUT_NAME "hw")
winui_set_target_output_directory(CoreHW "dxaml\\xcp\\core\\hw")
