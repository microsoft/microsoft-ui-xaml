# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_managed_compilation(
    SplitGenericXaml
    OUTPUT "${WINUI_BUILD_ROOT}/@CONFIG@/SplitGenericXaml.exe"
    SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/SplitGenericXaml.cs"
    REFERENCES
        "${WINUI_NetFxReferenceRoot}/mscorlib.dll"
        "${WINUI_NetFxReferenceRoot}/System.dll"
        "${WINUI_NetFxReferenceRoot}/System.Core.dll"
        "${WINUI_NetFxReferenceRoot}/System.Xml.dll"
        "${WINUI_NetFxReferenceRoot}/System.Xml.Linq.dll"
    OPTIONS
        /nologo
        /noconfig
        /nostdlib+
        /target:exe
)

winui_add_managed_compilation(
    ProductXbfLocalAssembly
    OUTPUT
        "${WINUI_BUILD_ROOT}/@CONFIG@/product/xbf/local/GenAllXbf.dll"
    SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/Empty.cs"
    REFERENCES "${WINUI_UwpReferenceRoot}/mscorlib.dll"
    OPTIONS
        /nologo
        /noconfig
        /nostdlib+
        /target:library
        /deterministic+
)
set_property(TARGET ProductXbfLocalAssembly PROPERTY
    WINUI_XBF_LOCAL_ASSEMBLY "${ProductXbfLocalAssembly_OUTPUT}"
)
