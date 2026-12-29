# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_subdirectory(XamlCompiler)
add_subdirectory(projection)

add_custom_target(
    ManagedTools
    DEPENDS
        ProductXaml
        ProductProjection
        SplitGenericXaml
        XamlCompiler
)
