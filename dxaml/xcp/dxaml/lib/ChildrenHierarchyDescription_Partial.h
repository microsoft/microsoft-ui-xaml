// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "ChildrenHierarchyDescription.g.h"

namespace DirectUI
{
    PARTIAL_CLASS(ChildrenHierarchyDescription)
    {
    protected:
        _Check_return_ HRESULT OnPropertyChanged2(_In_ const PropertyChangedParams& args) override;
    };
}
