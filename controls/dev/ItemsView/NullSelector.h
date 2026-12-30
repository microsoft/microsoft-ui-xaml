// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "SelectorBase.h"

class NullSelector : public SelectorBase
{
public:
    NullSelector();
    ~NullSelector() override;
};
