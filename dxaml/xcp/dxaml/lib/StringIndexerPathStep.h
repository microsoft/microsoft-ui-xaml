// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

//  Abstract:
//      Defines the class to access a indexer with a string parameter

#pragma once

#include "PropertyAccess.h"
#include "PropertyPathStep.h"
#include "XamlTelemetry.h"

namespace DirectUI
{

class StringIndexerPathStep:
    public IIndexedPropertyAccessHost,
    public PropertyPathStep
{
public:

    StringIndexerPathStep():
        m_szIndex(NULL),
        m_fListenToChanges(FALSE),
        m_szIndexerName(NULL)
    { }

    _Check_return_ HRESULT Initialize(
        _In_ PropertyPathListener *pOwner,
        _In_ WCHAR *szIndex,
        _In_ bool fListenToChanges)
    {
        HRESULT hr = S_OK;

        IFC(PropertyPathStep::Initialize(pOwner));
        m_szIndex = szIndex;
        m_fListenToChanges = fListenToChanges;

#ifdef TRACE_BINDINGS
        TraceLoggingProviderWrite(
            XamlTelemetry, "Binding - PP - StringIndexerPathStep::Initialize",
            TraceLoggingUInt64(reinterpret_cast<uint64_t>(this), "ObjectPointer"),
            TraceLoggingWideString(m_szIndex, "Index"),
            TraceLoggingBoolean(m_fListenToChanges, "ListenToChanges"),
            TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE));
#endif

    Cleanup:

        RRETURN(hr);
    }
    using PropertyPathStep::Initialize;

    ~StringIndexerPathStep() override;

public:

    // PropertyPathStep overrides
    _Check_return_ HRESULT ReConnect(_In_ IInspectable *pSource) override;

    _Check_return_ HRESULT GetValue(_Out_ IInspectable **ppValue) override;
    _Check_return_ HRESULT SetValue(_In_  IInspectable *pValue) override;

    bool IsConnected() override
    { return m_tpPropertyAccess && m_tpPropertyAccess->IsConnected(); }

    _Check_return_ HRESULT GetType(_Outptr_ const CClassInfo **ppType) override;

    _Check_return_ HRESULT GetSourceType(_Outptr_ const CClassInfo **ppType) override;

    _Check_return_ HRESULT GetSource(_Outptr_result_maybenull_ IInspectable **ppSource) override;
    _Check_return_ HRESULT GetSourcePropertyName(_Out_ std::wstring *pName) override
    {
        // What INotifyDataErrorInfo sources call an indexer in WPF.
        *pName = L"Item[]";
        return S_OK;
    }

protected:

    // PropertyPathStep overrides
    void DisconnectCurrentItem() override;
    _Check_return_ HRESULT CollectionViewCurrentChanged() override;

private:

    _Check_return_ HRESULT InitializeFromSource(_In_ IInspectable *pRawSource);

    void TraceGetterFailure();
    void TraceConnectionFailure(_In_ IInspectable *pSource);

public:

    // IPropertyAccessHost
    _Check_return_ HRESULT SourceChanged() override;
    WCHAR *GetPropertyName() override
    { return m_szIndex; }

    // IIndexedPropertyAccessHost
    _Check_return_ HRESULT GetIndexedPropertyName(_Outptr_result_z_ WCHAR **pszPropertyName) override;

private:

    TrackerPtr<PropertyAccess> m_tpPropertyAccess;
    WCHAR *m_szIndex;
    bool m_fListenToChanges;
    WCHAR *m_szIndexerName;
};

}
