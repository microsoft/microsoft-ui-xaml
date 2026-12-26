// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <functional>
#include <vector>

namespace DirectUI
{
    class VectorCollectionView;

    // The views that shape by a description (GroupDescription, HierarchyDescription), held weakly. A change to the
    // description is applied by each of them.
    class ShapingDescriptionOwners
    {
    public:
        _Check_return_ HRESULT Add(_In_ VectorCollectionView* pView);
        void Remove(_In_ VectorCollectionView* pView);

        // Calls notify for each live owner, also after one fails, and returns the first failure: a view whose rebuild
        // fails (a CurrentChanging handler that throws) does not leave the others on the old rules.
        _Check_return_ HRESULT NotifyAll(const std::function<HRESULT(VectorCollectionView*)>& notify);

    private:
        std::vector<ctl::WeakRefPtr> m_owners;
    };
}