// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace DirectUI
{
    // The shipped ISelectorFactory was empty. The new constructor belongs to
    // ISelectorFactory2, while this interface preserves the original IID.
    MIDL_INTERFACE("21a42024-af07-58f9-8789-848d3324d901")
    ISelectorLegacyFactory : public IInspectable
    {
    };

    class SelectorFactory :
        public SelectorFactoryGenerated,
        public ISelectorLegacyFactory
    {
    public:
        BEGIN_INTERFACE_MAP(SelectorFactory, SelectorFactoryGenerated)
            INTERFACE_ENTRY(SelectorFactory, ISelectorLegacyFactory)
        END_INTERFACE_MAP(SelectorFactory, SelectorFactoryGenerated)

    protected:
        HRESULT QueryInterfaceImpl(_In_ REFIID iid, _Outptr_ void** ppObject) override;
    };
}
