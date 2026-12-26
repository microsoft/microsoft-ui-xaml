# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(Base
    OUTPUT_NAME Microsoft.UI.Xaml.Base
    SOURCES
        ../Clock.cpp
        ../DebugWriter.cpp
        ../ErrorContext.cpp
        ../LoadLibraryAbs.cpp
        ../ErrorHandlerSettings.cpp
        ../MinMath.cpp
        ../DoubleUtil.cpp
        ../RectUtil.cpp
        ../FloatUtil.cpp
        ../bit_vector.cpp
        ../DesignMode.cpp
        ../RenderingResourceDiagnostics.cpp
)

target_include_directories(Base PRIVATE
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/graphics/inc"
)
