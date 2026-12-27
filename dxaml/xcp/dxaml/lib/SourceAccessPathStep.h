// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

//  Abstract:
//      Defines the step that connects directly to the source

#pragma once

#include "PropertyPathStep.h"
#include "XamlTelemetry.h"

namespace DirectUI
{

class SourceAccessPathStep: public PropertyPathStep
{
public:

    _Check_return_ HRESULT ReConnect(_In_ IInspectable *pSource) override
    {
        UpdateSourceVersion();
        SetPtrValue(m_Source, pSource);

#ifdef TRACE_BINDINGS
        TraceLoggingProviderWrite(
            XamlTelemetry, "Binding - PP - SourceAccessPathStep::ReConnect",
            TraceLoggingUInt64(reinterpret_cast<uint64_t>(this), "ObjectPointer"),
            TraceLoggingUInt64(reinterpret_cast<uint64_t>(pSource), "SourcePointer"),
            TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE));
#endif
        return S_OK;
    }

    _Check_return_ HRESULT GetValue(_Out_ IInspectable **ppValue) override;
    _Check_return_ HRESULT SetValue(_In_  IInspectable *pValue) override
    { return E_NOTIMPL; }

    _Check_return_ HRESULT GetType(_Outptr_ const CClassInfo **ppType) override;

    _Check_return_ HRESULT GetSourceType(_Outptr_ const CClassInfo **ppType) override;
    _Check_return_ HRESULT GetSource(_Outptr_result_maybenull_ IInspectable **ppSource) override
    {
        ResolveSource(m_Source.Get(), ppSource);
        return S_OK;
    }

    _Check_return_ HRESULT GetSourcePropertyName(_Out_ std::wstring *pName) override
    {
        pName->clear();
        return S_OK;
    }

    bool IsConnected() override
    { return m_Source.Get() != NULL; }

private:

    TrackerPtr<IInspectable> m_Source;
};

}
