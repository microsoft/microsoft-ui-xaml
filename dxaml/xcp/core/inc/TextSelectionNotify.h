// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

struct ITextSelectionNotify
{
    virtual ~ITextSelectionNotify() = default;

    virtual void OnSelectionChanged() = 0;
};