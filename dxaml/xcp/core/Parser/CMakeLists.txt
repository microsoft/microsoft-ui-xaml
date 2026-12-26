# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_subdirectory(staticpch)
add_subdirectory(staticcore)

if(NOT _winui_xcp_standalone)
    add_subdirectory(pch)
    add_subdirectory(core)
    add_subdirectory(runtime)
endif()
