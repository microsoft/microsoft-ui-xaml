// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "PagerControlSelectedIndexChangedEventArgs.g.h"

class PagerControlSelectedIndexChangedEventArgs :
    public winrt::implementation::PagerControlSelectedIndexChangedEventArgsT<PagerControlSelectedIndexChangedEventArgs>
{
public:
    PagerControlSelectedIndexChangedEventArgs(const int previousIndex,const int newIndex) :
        m_newPageIndex(newIndex), m_previousPageIndex(previousIndex) {};

    int NewPageIndex() { return m_newPageIndex; };
    int PreviousPageIndex() { return m_previousPageIndex; };

private:

    int m_newPageIndex = -1;
    int m_previousPageIndex = -1;

};
