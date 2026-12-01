// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"

#include <XStringBuilder.h>
#include <XbfVersioning.h>
#include <XamlBinaryFormatSubReader2.h>
#include "DeferredElementCustomRuntimeData.h"
#include "CustomWriterRuntimeDataTypeIndex.h"

_Check_return_ HRESULT DeferredElementCustomRuntimeData::HasConnectionId(
    _In_ XamlBinaryFormatSubReader2* reader,
    _Out_ bool* hasConnectionId) const
{
    // Create the containing setter value so its placeholders exist for bound x:Load lookups.
    // The deferred element itself still follows its original realization policy.
    IFC_RETURN(reader->HasConnectionId(StreamOffsetToken().GetIndex(), hasConnectionId));
    return S_OK;
}

CustomWriterRuntimeDataTypeIndex DeferredElementCustomRuntimeData::GetTypeIndexForSerialization(_In_ const TargetOSVersion& targetOS) const
{
    return Parser::Versioning::GetDeferredElementSerializationVersion(targetOS);
}

_Check_return_ HRESULT DeferredElementCustomRuntimeData::SerializeImpl(
    _In_ XamlBinaryFormatSubWriter2* writer,
    _In_ const std::vector<unsigned int>& streamOffsetTable)
{
    IFC_RETURN(CustomRuntimeDataSerializationHelpers::Serialize(
        *this,
        writer,
        streamOffsetTable));

    return S_OK;
}

_Check_return_ HRESULT DeferredElementCustomRuntimeData::ToString(_In_ bool verboseData, _Out_ xstring_ptr& strValue) const
{
    XStringBuilder strBuilder;
    const UINT32 strCount = 256;
    WCHAR *pstrBuffer = nullptr;

    IFC_RETURN(strBuilder.InitializeAndGetFixedBuffer(strCount, &pstrBuffer));

    IFC_RETURN(StringCchPrintf(
        pstrBuffer,
        strCount,
        L"[DeferredElement]"));

    IFC_RETURN(strBuilder.DetachString(&strValue));

    return S_OK;
}
