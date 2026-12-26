# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(XString
    OUTPUT_NAME Microsoft.UI.Xaml.XString
    SOURCES
        ../xstringbuilder.cpp
        ../xstringutils.cpp
        ../xstring_ptr.cpp
        ../xstring_ptr_view.cpp
        ../xstrutil.cpp
        ../TrimWhitespace.cpp
        ../StringConversions.cpp
)
