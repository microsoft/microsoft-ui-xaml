// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <windows.h>
#include <inspectable.h>
#include <XamlLogging.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Common {

    // Asks a XAML object for the internal class IID of its generated DXaml class (#define __<Class>_GUID in
    // dxaml\xcp\dxaml\lib\winrtgeneratedclasses\<Class>.g.h), for an IID that no XAML object implements, for its IIDs
    // (each of which is queried back) and for its runtime class name. The pointer returned for the internal class IID is
    // opaque: it is only released, through the object's controlling IUnknown. Returns whether the class IID was answered.
    inline bool ProbeGeneratedClass(Platform::Object^ object, const wchar_t* classIid)
    {
        if (object == nullptr)
        {
            return false;
        }

        GUID classId = {};
        if (FAILED(::IIDFromString(classIid, &classId)))
        {
            LOG_OUTPUT(L"ProbeGeneratedClass: invalid class IID %s", classIid);
            return false;
        }

        auto inspectable = reinterpret_cast<::IInspectable*>(object);
        ::IUnknown* identity = nullptr;
        if (FAILED(inspectable->QueryInterface(IID_PPV_ARGS(&identity))))
        {
            return false;
        }

        bool answered = false;
        void* result = nullptr;
        if (SUCCEEDED(identity->QueryInterface(classId, &result)) && result != nullptr)
        {
            identity->Release();
            answered = true;
        }

        // An IID no XAML object implements.
        constexpr GUID unknownIid = { 0x5b0d3e57, 0x1f4a, 0x4c3e, { 0x9a, 0x61, 0x2d, 0x7c, 0x83, 0x55, 0x0e, 0x19 } };
        result = nullptr;
        if (SUCCEEDED(identity->QueryInterface(unknownIid, &result)) && result != nullptr)
        {
            identity->Release();
        }

        ULONG count = 0;
        IID* iids = nullptr;
        if (SUCCEEDED(inspectable->GetIids(&count, &iids)))
        {
            for (ULONG i = 0; i < count; ++i)
            {
                ::IUnknown* reported = nullptr;
                if (SUCCEEDED(identity->QueryInterface(iids[i], reinterpret_cast<void**>(&reported))) && reported != nullptr)
                {
                    reported->Release();
                }
            }
            ::CoTaskMemFree(iids);
        }

        HSTRING name = nullptr;
        if (SUCCEEDED(inspectable->GetRuntimeClassName(&name)))
        {
            ::WindowsDeleteString(name);
        }

        identity->Release();
        LOG_OUTPUT(L"ProbeGeneratedClass: class IID %s %s", classIid, answered ? L"answered" : L"not answered");
        return answered;
    }

} } } } }
