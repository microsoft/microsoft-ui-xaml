// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace DirectUI
{
    // The shipped parameterized factory used this IID and a two-argument ABI.
    // Do not use the new composable factory IID for existing clients.
    MIDL_INTERFACE("d4430447-567c-5aad-996a-a547774e2c3c")
    ISymbolIconLegacyFactory : public IInspectable
    {
        virtual HRESULT STDMETHODCALLTYPE CreateInstanceWithSymbol(
            xaml_controls::Symbol symbol,
            _Outptr_ xaml_controls::ISymbolIcon** ppInstance) = 0;
    };

    class SymbolIconFactory :
        public SymbolIconFactoryGenerated,
        public ISymbolIconLegacyFactory
    {
    public:
        BEGIN_INTERFACE_MAP(SymbolIconFactory, SymbolIconFactoryGenerated)
            INTERFACE_ENTRY(SymbolIconFactory, ISymbolIconLegacyFactory)
        END_INTERFACE_MAP(SymbolIconFactory, SymbolIconFactoryGenerated)

        IFACEMETHOD(CreateInstanceWithSymbol)(
            xaml_controls::Symbol symbol,
            _Outptr_ xaml_controls::ISymbolIcon** ppInstance) override;

    protected:
        HRESULT QueryInterfaceImpl(_In_ REFIID iid, _Outptr_ void** ppObject) override;
    };
}
