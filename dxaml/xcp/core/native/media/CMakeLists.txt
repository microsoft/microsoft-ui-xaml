# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(MediaEngine STATIC
    MediaPlayerPresenter.cpp
    MediaPlayerElement.cpp
    PowerModeRequestor.cpp
    MediaPlayerExtensions.cpp
)
add_library(WinUI::MediaEngine ALIAS MediaEngine)

winui_configure_core_product_target(MediaEngine)
target_precompile_headers(MediaEngine PRIVATE precomp.h)

set_target_properties(MediaEngine PROPERTIES OUTPUT_NAME "mediaengine")
winui_set_target_output_directory(MediaEngine "dxaml\\xcp\\core\\native\\media")
