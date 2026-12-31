// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "PropertyProviderPropertyAccess.h"
#include "DynamicValueConverter.h"
#include "XamlTelemetry.h"

using namespace DirectUI;
using namespace DirectUISynonyms;
using namespace xaml_data;

namespace
{
    // For "Windows.Foundation.IReference`1<T>" with a built-in T (as CsWinRT names a C# T? property), returns T.
    const CClassInfo* TryGetBoxedTypeFromReferenceTypeName(_In_opt_ HSTRING name)
    {
        static constexpr wchar_t c_prefix[] = L"Windows.Foundation.IReference`1<";
        constexpr size_t prefixLength = ARRAYSIZE(c_prefix) - 1;

        UINT32 length = 0;
        const wchar_t* buffer = WindowsGetStringRawBuffer(name, &length);
        if (length <= prefixLength + 1 || buffer[length - 1] != L'>' || wcsncmp(buffer, c_prefix, prefixLength) != 0)
        {
            return nullptr;
        }

        return MetadataAPI::GetBuiltinClassInfoByName(
            XSTRING_PTR_EPHEMERAL2(buffer + prefixLength, static_cast<XUINT32>(length - prefixLength - 1)));
    }
}

void
PropertyProviderPropertyAccess::Initialize(
    _In_ IPropertyAccessHost *pOwner,
    _In_ xaml_data::ICustomPropertyProvider *pSource,
    _In_ xaml_data::ICustomProperty *pProperty,
    _In_ const CClassInfo *pPropertyType)
{
    m_pOwnerNoRef = pOwner;

    SetPtrValue(m_tpSource, pSource);
    SetPtrValue(m_tpProperty, pProperty);

    m_pPropertyType = pPropertyType;

#ifdef TRACE_BINDINGS
    TraceLoggingProviderWrite(
        XamlTelemetry, "Binding - PP - PropertyProviderPropertyAccess::Initialize",
        TraceLoggingUInt64(reinterpret_cast<uint64_t>(this), "ObjectPointer"),
        TraceLoggingUInt64(reinterpret_cast<uint64_t>(pSource), "SourcePointer"),
        TraceLoggingUInt64(reinterpret_cast<uint64_t>(pProperty), "PropertyPointer"),
        TraceLoggingWideString(pPropertyType->GetFullName().GetBuffer(), "PropertyType"),
        TraceLoggingUInt64(reinterpret_cast<uint64_t>(pOwner), "OwnerPointer"),
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE));
#endif
}


PropertyProviderPropertyAccess::~PropertyProviderPropertyAccess()
{
    auto spSource = m_tpSource.GetSafeReference();
    if (spSource)
    {
        IGNOREHR(DisconnectPropertyChangedHandler(spSource.Get()));
    }
}

_Check_return_
HRESULT
PropertyProviderPropertyAccess::CreateInstance(
    _In_ IPropertyAccessHost *pOwner,
    _In_ xaml_data::ICustomPropertyProvider *pSource,
    _In_ bool fListenToChanges,
    _Outptr_ PropertyAccess **ppPropertyAccess)
{
    // By default there's no property access
    *ppPropertyAccess = nullptr;

    // First try to resolve the property
    ctl::ComPtr<xaml_data::ICustomProperty> spProperty;
    IFC_RETURN(pSource->GetCustomProperty(
        wrl_wrappers::HStringReference(pOwner->GetPropertyName()).Get(),
        spProperty.ReleaseAndGetAddressOf()));

    // If no property with that name exists then we're done
    if (!spProperty)
    {
        return S_OK;
    }

    TypeNamePtr typeName;
    IFC_RETURN(spProperty->get_Type(typeName.ReleaseAndGetAddressOf()));

    const CClassInfo *pPropertyType = nullptr;
    {
        auto hr = MetadataAPI::GetClassInfoByTypeName(typeName.Get(), &pPropertyType);

        // We really want to fail, but unfortunately because we didn't in Windows 8.1, we can't do so now either.
        // TODO: [Add quirk.] TFS#677191: Quirk: GetClassInfoFromObject and PropertyProviderPropertyAccess should not swallow errors from GetClassInfoByTypeName anymore in Threshold and beyond.
        ASSERTSUCCEEDED(hr);
        if (FAILED(hr))
        {
            // Fall back on Object for compatibility with Windows 8.1.
            pPropertyType = MetadataAPI::GetClassInfoByIndex(KnownTypeIndex::Object);
        }
    }

    // A Nullable<T> (IReference<T>) property of a primitive T is reported as Object like other complex types, but
    // remember T so SetValue can convert a TwoWay value to it (a double written back to a float?, for example).
    const CClassInfo* pBoxedType = pPropertyType ? MetadataAPI::TryGetBoxedType(pPropertyType) : nullptr;
    if (!pBoxedType && typeName.Get().Kind == wxaml_interop::TypeKind_Metadata)
    {
        // The app's metadata provider only describes Nullable<T> for types its XAML uses, so a view model set from
        // code can have a float? property whose type is unknown. Read T from the WinRT name IReference`1<T> instead.
        pBoxedType = TryGetBoxedTypeFromReferenceTypeName(typeName.Get().Name);
    }
    const CClassInfo* pPrimitiveBoxedType = nullptr;
    IFC_RETURN(MetadataAPI::GetPrimitiveClassInfo(pBoxedType, &pPrimitiveBoxedType));

    // Translate to a primitive WinRT type (int, string, ..., object).
    IFC_RETURN(MetadataAPI::GetPrimitiveClassInfo(pPropertyType, &pPropertyType));

    ctl::ComPtr<PropertyProviderPropertyAccess> spResult;
    IFC_RETURN(ctl::make<PropertyProviderPropertyAccess>(&spResult));
    spResult->Initialize(
        pOwner,
        pSource,
        spProperty.Get(),
        pPropertyType);
    if (pPrimitiveBoxedType->GetIndex() != KnownTypeIndex::Object)
    {
        spResult->m_pBoxedPropertyType = pPrimitiveBoxedType;
    }

    if (fListenToChanges)
    {
        IFC_RETURN(spResult->AddPropertyChangedHandler(pSource));
    }

    *ppPropertyAccess = spResult.Detach();

    return S_OK;
}

_Check_return_
HRESULT
PropertyProviderPropertyAccess::GetValue(_COM_Outptr_result_maybenull_ IInspectable **ppValue)
{
    if (IsConnected())
    {
        IFC_RETURN(m_tpProperty->GetValue(m_tpSource.Get(), ppValue));
    }
    else
    {
        *ppValue = nullptr;
    }
    return S_OK;
}

_Check_return_
HRESULT
PropertyProviderPropertyAccess::SetValue(_In_ IInspectable *pValue)
{
    IFCEXPECT_RETURN(IsConnected());

    ctl::ComPtr<IInspectable> spConverted;
    bool isIntegerConversion = false;
    if (m_pBoxedPropertyType && !PropertyValue::IsNullOrEmpty(pValue) &&
        SUCCEEDED(DynamicValueConverter::TryConvertIntegerToNullableValue(pValue, m_pBoxedPropertyType, &isIntegerConversion, &spConverted)) &&
        isIntegerConversion)
    {
        // An integer converted exactly to an integer T. (One that doesn't fit T goes to the setter unchanged, as before.)
        pValue = spConverted.Get();
    }
    else if (m_pBoxedPropertyType && !isIntegerConversion && !PropertyValue::IsNullOrEmpty(pValue) &&
        DynamicValueConverter::IsRepresentableAsNullableValue(pValue, m_pBoxedPropertyType))
    {
        ctl::ComPtr<IValueConverterInternal> spConverter;
        IFC_RETURN(DynamicValueConverter::CreateConverter(&spConverter));
        if (SUCCEEDED(spConverter->ConvertBack(pValue, m_pBoxedPropertyType, nullptr, &spConverted)))
        {
            // Keep a value that already has the right type (a UInt64 box would lose precision through double).
            wf::PropertyType valueType = wf::PropertyType_Empty;
            wf::PropertyType convertedType = wf::PropertyType_Empty;
            if (FAILED(ctl::do_get_property_type(pValue, &valueType)) ||
                FAILED(ctl::do_get_property_type(spConverted.Get(), &convertedType)) ||
                valueType != convertedType)
            {
                pValue = spConverted.Get();
            }
        }
        else
        {
            // Let the property's setter decide, as before.
            IFC_RETURN(ErrorHelper::ClearError());
        }
    }

    IFC_RETURN(m_tpProperty->SetValue(m_tpSource.Get(), pValue));
    return S_OK;
}

_Check_return_ HRESULT
PropertyProviderPropertyAccess::SetSource(_In_opt_ IInspectable *pSource, _In_ BOOLEAN fListenToChanges)
{
    // If we're clearing out the source, it's possible we by-pass the code in TryReconnect. Make sure we
    // get the source's type while we still can, so we have an opportunity in the future to re-use this path.
    if (!m_sourceType && m_tpSource)
    {
        TypeNamePtr sourceType;
        if (SUCCEEDED(m_tpSource->get_Type(sourceType.ReleaseAndGetAddressOf())))
        {
            m_sourceType = std::move(sourceType);
        }
    }

    if (fListenToChanges)
    {
        // Disconnect the handler on the previous source, and attach to the new source. Both
        // old and new source are allowed to be NULL.
        IFC_RETURN(UpdatePropertyChangedHandler(m_tpSource.Get(), pSource));
    }
    else
    {
        IFC_RETURN(DisconnectEventHandlers());
    }
    SetPtrValue(m_tpSource, pSource);

    return S_OK;
}

_Check_return_ HRESULT
PropertyProviderPropertyAccess::TryReconnect(_In_ IInspectable* pSource, _In_ BOOLEAN fListenToChanges, _Inout_ BOOLEAN& bConnected, _Inout_ const CClassInfo*& pResolvedType)
{
    bConnected = FALSE;

    auto spCPP = ctl::query_interface_cast<xaml_data::ICustomPropertyProvider>(pSource);
    if (spCPP)
    {
        // Make sure we've resolved the type of the previous source.
        if (!m_sourceType && m_tpSource)
        {
            TypeNamePtr sourceType;
            if (SUCCEEDED(m_tpSource->get_Type(sourceType.ReleaseAndGetAddressOf())))
            {
                m_sourceType = std::move(sourceType);
            }
        }

        TypeNamePtr newSourceType;
        if (m_sourceType.Get().Name && SUCCEEDED(spCPP->get_Type(newSourceType.ReleaseAndGetAddressOf())) && m_sourceType.Get().Kind == newSourceType.Get().Kind)
        {
            INT nResult = 0;
            IFC_RETURN(WindowsCompareStringOrdinal(m_sourceType.Get().Name, newSourceType.Get().Name, &nResult));
            if (nResult == 0)
            {
                IFC_RETURN(SetSource(pSource, fListenToChanges));
                bConnected = TRUE;
            }
        }
    }

    return S_OK;
}

_Check_return_
HRESULT
PropertyProviderPropertyAccess::GetSource(_COM_Outptr_result_maybenull_ IInspectable **ppSource)
{
    IFCEXPECT_RETURN(IsConnected());
    IFC_RETURN(m_tpSource.CopyTo(ppSource));
    return S_OK;
}

_Check_return_
HRESULT
PropertyProviderPropertyAccess::DisconnectEventHandlers()
{
    if (IsConnected())
    {
        IFC_RETURN(DisconnectPropertyChangedHandler(m_tpSource.Get()));
    }
    return S_OK;
}

_Check_return_
HRESULT
PropertyProviderPropertyAccess::OnPropertyChanged()
{
    IFC_RETURN(m_pOwnerNoRef->SourceChanged());
    return S_OK;
}

_Ret_notnull_
const wchar_t*
PropertyProviderPropertyAccess::GetPropertyName()
{
    return m_pOwnerNoRef->GetPropertyName();
}

_Check_return_
HRESULT
PropertyProviderPropertyAccess::GetSourceType(_Outptr_ const CClassInfo** ppSourceType)
{
    IFC_RETURN(MetadataAPI::GetClassInfoFromObject_SkipWinRTPropertyOtherType(m_tpSource.Get(), ppSourceType));
    return S_OK;
}
