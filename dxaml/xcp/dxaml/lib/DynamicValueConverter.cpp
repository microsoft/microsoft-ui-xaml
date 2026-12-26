// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "DynamicValueConverter.h"
#include <cmath>

using namespace DirectUI;

_Check_return_
HRESULT
DynamicValueConverter::CreateConverter(_Outptr_ IValueConverterInternal **ppConverter)
{
    HRESULT hr = S_OK;
    IValueConverterInternal *pNewConverter = NULL;

    IFCPTR(ppConverter);
    *ppConverter = NULL;

    pNewConverter = new DynamicValueConverter();

    *ppConverter = pNewConverter;
    pNewConverter = NULL;

Cleanup:
    ReleaseInterface(pNewConverter);
    RRETURN(hr);
}


//------------------------------------------------------------------------
//
//  Method:   Convert
//
//  Synopsis: Converts source value to the target's type value.
//
//------------------------------------------------------------------------
_Check_return_
HRESULT
DynamicValueConverter::Convert(
    _In_ IInspectable *pSource,
    _In_ const CClassInfo *pTargetType,
    _In_opt_ IUnknown * pConverterParameter,
    //_In_opt_ CultureInfo culture,
    _Outptr_ IInspectable **ppTargetValue)
{
    HRESULT hr = S_OK;
    const CClassInfo* pSourceType = nullptr;

    IFCPTR(ppTargetValue);
    if (!PropertyValue::IsNullOrEmpty(pSource))
    {
        bool bIsInstanceOfType = false;
        IFC(MetadataAPI::IsInstanceOfType(pSource, pTargetType, &bIsInstanceOfType));
        if (bIsInstanceOfType)
        {
            *ppTargetValue = pSource;
            AddRefInterface(pSource);
        }
        else
        {
            IFC(MetadataAPI::GetClassInfoFromObject_SkipWinRTPropertyOtherType(pSource, &pSourceType));

            // Convert the value if we can
            IFC(EnsureConverter(pSourceType, pTargetType));
            if (!m_pConverter)
            {
                // This failure is handled by the caller (see BindingExpression::ConvertToTarget).
                IFC_NOTRACE(E_FAIL);
            }

            IFC_NOTRACE(m_pConverter->Convert(pSource, pTargetType, pConverterParameter/*, culture*/, ppTargetValue));
        }
    }
    else
    {
        if (!pTargetType->IsValueType())
        {
            *ppTargetValue = pSource;
            AddRefInterface(pSource);
        }
        else
        {
            IFC(E_FAIL);
        }
    }

Cleanup:
    RRETURN(hr);
}

//------------------------------------------------------------------------
//
//  Method:   ConvertBack
//
//  Synopsis: Converts target value back to the source's type value.
//
//------------------------------------------------------------------------
_Check_return_
HRESULT
DynamicValueConverter::ConvertBack(
    _In_ IInspectable *pTarget,
    _In_ const CClassInfo *pSourceType,
    _In_opt_ IUnknown * pConverterParameter,
    //_In_opt_ CultureInfo culture,
    _Outptr_ IInspectable **ppSourceValue)
{
    HRESULT hr = S_OK;
    const CClassInfo* pTargetType = nullptr;

    IFCPTR(ppSourceValue);

    if (!PropertyValue::IsNullOrEmpty(pTarget))
    {
        // A Nullable<T> (IReference<T>) source property takes a T value, so convert to T.
        if (const CClassInfo* pBoxedType = MetadataAPI::TryGetBoxedType(pSourceType))
        {
            // An integer value going to an integer T is converted exactly, or not at all if it doesn't fit T.
            bool isIntegerConversion = false;
            const HRESULT hrInteger = TryConvertIntegerToNullableValue(pTarget, pBoxedType, &isIntegerConversion, ppSourceValue);
            if (isIntegerConversion)
            {
                IFC_NOTRACE(hrInteger);
                goto Cleanup;
            }

            // A non-finite or out-of-range number can't be represented by an integer T (NumberBox sets NaN when
            // cleared); fail as before rather than write an undefined value.
            if (!IsRepresentableAsNullableValue(pTarget, pBoxedType))
            {
                IFC_NOTRACE(E_FAIL);
            }
            pSourceType = pBoxedType;
        }

        // Use the type of the value to establish the converter.
        IFC(MetadataAPI::GetClassInfoFromObject_ResolveWinRTPropertyOtherType(pTarget, &pTargetType));
        if (MetadataAPI::IsAssignableFrom(pSourceType, pTargetType))
        {
            *ppSourceValue = pTarget;
            AddRefInterface(pTarget);
        }
        else
        {
            // Convert the value if we can
            IFC(EnsureConverter(pSourceType, pTargetType));
            if (!m_pConverter)
            {
                IFC(E_FAIL);
            }

            IFC(m_pConverter->ConvertBack(pTarget, pSourceType, pConverterParameter/*, culture*/, ppSourceValue));
        }
    }
    else
    {
        // Null is ok as long as the target type accepts null
        if (!pSourceType->IsValueType())
        {
            *ppSourceValue = pTarget;
            AddRefInterface(pTarget);
        }
        else
        {
            // We can't convert NULL to a value type
            IFC(E_FAIL);
        }
    }

Cleanup:
    RRETURN(hr);
}

// Returns false for a number that is NaN, infinite or outside the range of an integer type T, so a conversion to an
// integer Nullable<T> fails instead of casting it (undefined behavior). NumberTypeValueConverter converts through
// double, so the check uses the value as a double. True for a value of exactly T and for anything else.
bool
DynamicValueConverter::IsRepresentableAsNullableValue(
    _In_ IInspectable *pValue,
    _In_ const CClassInfo *pBoxedType)
{
    double minValue = 0;
    double maxExclusive = 0;
    wf::PropertyType boxedPropertyType = wf::PropertyType_Empty;
    switch (pBoxedType->GetIndex())
    {
        case KnownTypeIndex::Int16:  boxedPropertyType = wf::PropertyType_Int16;  minValue = -32768.0; maxExclusive = 32768.0; break;
        case KnownTypeIndex::UInt16: boxedPropertyType = wf::PropertyType_UInt16; minValue = 0.0; maxExclusive = 65536.0; break;
        case KnownTypeIndex::Char16: boxedPropertyType = wf::PropertyType_Char16; minValue = 0.0; maxExclusive = 65536.0; break;
        case KnownTypeIndex::Int32:  boxedPropertyType = wf::PropertyType_Int32;  minValue = -2147483648.0; maxExclusive = 2147483648.0; break;
        case KnownTypeIndex::UInt32: boxedPropertyType = wf::PropertyType_UInt32; minValue = 0.0; maxExclusive = 4294967296.0; break;
        case KnownTypeIndex::Int64:  boxedPropertyType = wf::PropertyType_Int64;  minValue = -9223372036854775808.0; maxExclusive = 9223372036854775808.0; break;
        case KnownTypeIndex::UInt64: boxedPropertyType = wf::PropertyType_UInt64; minValue = 0.0; maxExclusive = 18446744073709551616.0; break;
        default:
            return true;
    }

    ctl::ComPtr<wf::IPropertyValue> spValue;
    spValue.Attach(ctl::get_property_value(pValue));
    wf::PropertyType valueType = wf::PropertyType_Empty;
    if (!spValue || FAILED(spValue->get_Type(&valueType)) || valueType == boxedPropertyType)
    {
        return true;
    }

    double value = 0;
    switch (valueType)
    {
        case wf::PropertyType_Double: { DOUBLE v = 0; if (FAILED(spValue->GetDouble(&v))) return true; value = v; break; }
        case wf::PropertyType_Single: { FLOAT v = 0; if (FAILED(spValue->GetSingle(&v))) return true; value = v; break; }
        case wf::PropertyType_Int64:  { INT64 v = 0; if (FAILED(spValue->GetInt64(&v))) return true; value = static_cast<double>(v); break; }
        case wf::PropertyType_UInt64: { UINT64 v = 0; if (FAILED(spValue->GetUInt64(&v))) return true; value = static_cast<double>(v); break; }
        case wf::PropertyType_Int32:  { INT32 v = 0; if (FAILED(spValue->GetInt32(&v))) return true; value = v; break; }
        case wf::PropertyType_UInt32: { UINT32 v = 0; if (FAILED(spValue->GetUInt32(&v))) return true; value = v; break; }
        case wf::PropertyType_Int16:  { INT16 v = 0; if (FAILED(spValue->GetInt16(&v))) return true; value = v; break; }
        case wf::PropertyType_UInt16: { UINT16 v = 0; if (FAILED(spValue->GetUInt16(&v))) return true; value = v; break; }
        case wf::PropertyType_Char16: { WCHAR v = 0; if (FAILED(spValue->GetChar16(&v))) return true; value = v; break; }
        case wf::PropertyType_UInt8:  { BYTE v = 0; if (FAILED(spValue->GetUInt8(&v))) return true; value = v; break; }
        default:
            return true;
    }

    // The cast truncates toward zero, so (min - 1, max + 1) exclusive is representable; NaN fails every comparison.
    const double truncated = std::trunc(value);
    return truncated >= minValue && truncated < maxExclusive;
}

// For an integer value going to an integer Nullable<T>'s T, converts exactly (NumberTypeValueConverter goes through
// double, which rounds integers above 2^53). Fails if the value doesn't fit T, so the write-back keeps the old value.
_Check_return_ HRESULT
DynamicValueConverter::TryConvertIntegerToNullableValue(
    _In_ IInspectable *pValue,
    _In_ const CClassInfo *pBoxedType,
    _Out_ bool *pIsIntegerConversion,
    _COM_Outptr_result_maybenull_ IInspectable **ppResult)
{
    *pIsIntegerConversion = false;
    *ppResult = nullptr;

    INT64 minValue = 0;
    UINT64 maxValue = 0;
    wf::PropertyType boxedPropertyType = wf::PropertyType_Empty;
    switch (pBoxedType->GetIndex())
    {
        case KnownTypeIndex::Int16:  boxedPropertyType = wf::PropertyType_Int16;  minValue = INT16_MIN; maxValue = INT16_MAX;  break;
        case KnownTypeIndex::UInt16: boxedPropertyType = wf::PropertyType_UInt16; maxValue = UINT16_MAX; break;
        case KnownTypeIndex::Char16: boxedPropertyType = wf::PropertyType_Char16; maxValue = UINT16_MAX; break;
        case KnownTypeIndex::Int32:  boxedPropertyType = wf::PropertyType_Int32;  minValue = INT32_MIN; maxValue = INT32_MAX;  break;
        case KnownTypeIndex::UInt32: boxedPropertyType = wf::PropertyType_UInt32; maxValue = UINT32_MAX; break;
        case KnownTypeIndex::Int64:  boxedPropertyType = wf::PropertyType_Int64;  minValue = INT64_MIN; maxValue = INT64_MAX;  break;
        case KnownTypeIndex::UInt64: boxedPropertyType = wf::PropertyType_UInt64; maxValue = UINT64_MAX; break;
        default:
            return S_OK;
    }

    ctl::ComPtr<wf::IPropertyValue> spValue;
    spValue.Attach(ctl::get_property_value(pValue));
    wf::PropertyType valueType = wf::PropertyType_Empty;
    if (!spValue || FAILED(spValue->get_Type(&valueType)))
    {
        return S_OK;
    }

    // The value as a sign and a magnitude, so every Int64 and UInt64 value is exact.
    bool isNegative = false;
    INT64 signedValue = 0;
    UINT64 unsignedValue = 0;
    switch (valueType)
    {
        case wf::PropertyType_Int16:  { INT16 v = 0;  IFC_RETURN(spValue->GetInt16(&v));  signedValue = v; isNegative = v < 0; break; }
        case wf::PropertyType_Int32:  { INT32 v = 0;  IFC_RETURN(spValue->GetInt32(&v));  signedValue = v; isNegative = v < 0; break; }
        case wf::PropertyType_Int64:  { INT64 v = 0;  IFC_RETURN(spValue->GetInt64(&v));  signedValue = v; isNegative = v < 0; break; }
        case wf::PropertyType_UInt8:  { BYTE v = 0;   IFC_RETURN(spValue->GetUInt8(&v));  unsignedValue = v; break; }
        case wf::PropertyType_UInt16: { UINT16 v = 0; IFC_RETURN(spValue->GetUInt16(&v)); unsignedValue = v; break; }
        case wf::PropertyType_Char16: { WCHAR v = 0;  IFC_RETURN(spValue->GetChar16(&v)); unsignedValue = v; break; }
        case wf::PropertyType_UInt32: { UINT32 v = 0; IFC_RETURN(spValue->GetUInt32(&v)); unsignedValue = v; break; }
        case wf::PropertyType_UInt64: { UINT64 v = 0; IFC_RETURN(spValue->GetUInt64(&v)); unsignedValue = v; break; }
        default:
            return S_OK;
    }
    if (!isNegative && signedValue > 0)
    {
        unsignedValue = static_cast<UINT64>(signedValue);
    }

    *pIsIntegerConversion = true;

    if (valueType == boxedPropertyType)
    {
        *ppResult = pValue;
        AddRefInterface(pValue);
        return S_OK;
    }

    const bool fits = isNegative ? (signedValue >= minValue) : (unsignedValue <= maxValue);
    if (!fits)
    {
        return E_FAIL;
    }

    ctl::ComPtr<IInspectable> spResult;
    switch (boxedPropertyType)
    {
        case wf::PropertyType_Int16:  IFC_RETURN(PropertyValue::CreateFromInt16(isNegative ? static_cast<INT16>(signedValue) : static_cast<INT16>(unsignedValue), &spResult)); break;
        case wf::PropertyType_UInt16: IFC_RETURN(PropertyValue::CreateFromUInt16(static_cast<UINT16>(unsignedValue), &spResult)); break;
        case wf::PropertyType_Char16: IFC_RETURN(PropertyValue::CreateFromChar16(static_cast<WCHAR>(unsignedValue), &spResult)); break;
        case wf::PropertyType_Int32:  IFC_RETURN(PropertyValue::CreateFromInt32(isNegative ? static_cast<INT32>(signedValue) : static_cast<INT32>(unsignedValue), &spResult)); break;
        case wf::PropertyType_UInt32: IFC_RETURN(PropertyValue::CreateFromUInt32(static_cast<UINT32>(unsignedValue), &spResult)); break;
        case wf::PropertyType_Int64:  IFC_RETURN(PropertyValue::CreateFromInt64(isNegative ? signedValue : static_cast<INT64>(unsignedValue), &spResult)); break;
        case wf::PropertyType_UInt64: IFC_RETURN(PropertyValue::CreateFromUInt64(unsignedValue, &spResult)); break;
        default:
            return E_UNEXPECTED;
    }

    *ppResult = spResult.Detach();
    return S_OK;
}

//------------------------------------------------------------------------
//
//  Method:   EnsureConverter
//
//  Synopsis: Creates the appropriate converter for the source & target types
//
//------------------------------------------------------------------------
_Check_return_
HRESULT
DynamicValueConverter::EnsureConverter(
    _In_ const CClassInfo *pSourceType,
    _In_ const CClassInfo *pTargetType)
{
    HRESULT hr = S_OK;

    // See if our cached converter is OK.
    if ((m_pSourceType != pSourceType) || (m_pTargetType != pTargetType))
    {
        // Types have changed - get a new converter
        ReleaseInterface(m_pConverter);
        IFC(DefaultValueConverter::CreateConverter(pSourceType, pTargetType, &m_pConverter));

        m_pSourceType = pSourceType;
        m_pTargetType = pTargetType;
    }

Cleanup:
    RRETURN(hr);
}
