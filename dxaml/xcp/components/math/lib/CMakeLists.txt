# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(Math
    OUTPUT_NAME Microsoft.UI.Xaml.Math
    SOURCES
        ../Math.cpp
        ../Inlined.cpp
        ../CMatrix.cpp
        ../MILMatrix.cpp
        ../MILMatrix4x4.cpp
        ../HitTestPolygon.cpp
)
