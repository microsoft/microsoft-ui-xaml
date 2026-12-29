// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "SelectorBase.h"

class MultipleSelector : public SelectorBase
{
public:
    MultipleSelector();
    ~MultipleSelector() override;
    
    void OnInteractedAction(winrt::IndexPath const& index, bool ctrl, bool shift, winrt::ItemContainerInteractionTrigger const& interactionTrigger) override;
    void OnFocusedAction(winrt::IndexPath const& index, bool ctrl, bool shift) override;
};
