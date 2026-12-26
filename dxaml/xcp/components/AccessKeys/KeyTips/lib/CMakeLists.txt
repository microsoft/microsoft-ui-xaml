# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(KeyTips
    OUTPUT_NAME AccessKeys.KeyTips
    SOURCES
        ../KeytipAutomaticPlacementAlgorithm.cpp
        ../KeyTip.cpp
)
