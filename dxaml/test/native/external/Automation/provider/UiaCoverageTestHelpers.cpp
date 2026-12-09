// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <UiaCoverageTestHelpers.h>

#pragma warning(push)
#pragma warning(disable: 4100) // Unreferenced parameters are legal for formal interface implementations.

namespace UiaCoverageMocks
{
    // A boxed value of type PropertyType::Empty. Only its type is ever read.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class EmptyPropertyValue sealed : public ::Windows::Foundation::IPropertyValue
    {
    public:
        property ::Windows::Foundation::PropertyType Type { virtual ::Windows::Foundation::PropertyType get() { return ::Windows::Foundation::PropertyType::Empty; } }
        property bool IsNumericScalar { virtual bool get() { return false; } }

        virtual uint8 GetUInt8() { throw NoValue(); }
        virtual int16 GetInt16() { throw NoValue(); }
        virtual uint16 GetUInt16() { throw NoValue(); }
        virtual int32 GetInt32() { throw NoValue(); }
        virtual uint32 GetUInt32() { throw NoValue(); }
        virtual int64 GetInt64() { throw NoValue(); }
        virtual uint64 GetUInt64() { throw NoValue(); }
        virtual float32 GetSingle() { throw NoValue(); }
        virtual float64 GetDouble() { throw NoValue(); }
        virtual char16 GetChar16() { throw NoValue(); }
        virtual bool GetBoolean() { throw NoValue(); }
        virtual Platform::String^ GetString() { throw NoValue(); }
        virtual Platform::Guid GetGuid() { throw NoValue(); }
        virtual ::Windows::Foundation::DateTime GetDateTime() { throw NoValue(); }
        virtual ::Windows::Foundation::TimeSpan GetTimeSpan() { throw NoValue(); }
        virtual ::Windows::Foundation::Point GetPoint() { throw NoValue(); }
        virtual ::Windows::Foundation::Size GetSize() { throw NoValue(); }
        virtual ::Windows::Foundation::Rect GetRect() { throw NoValue(); }
        virtual void GetUInt8Array(Platform::Array<uint8>^*) { throw NoValue(); }
        virtual void GetInt16Array(Platform::Array<int16>^*) { throw NoValue(); }
        virtual void GetUInt16Array(Platform::Array<uint16>^*) { throw NoValue(); }
        virtual void GetInt32Array(Platform::Array<int32>^*) { throw NoValue(); }
        virtual void GetUInt32Array(Platform::Array<uint32>^*) { throw NoValue(); }
        virtual void GetInt64Array(Platform::Array<int64>^*) { throw NoValue(); }
        virtual void GetUInt64Array(Platform::Array<uint64>^*) { throw NoValue(); }
        virtual void GetSingleArray(Platform::Array<float32>^*) { throw NoValue(); }
        virtual void GetDoubleArray(Platform::Array<float64>^*) { throw NoValue(); }
        virtual void GetChar16Array(Platform::Array<char16>^*) { throw NoValue(); }
        virtual void GetBooleanArray(Platform::Array<bool>^*) { throw NoValue(); }
        virtual void GetStringArray(Platform::Array<Platform::String^>^*) { throw NoValue(); }
        virtual void GetInspectableArray(Platform::Array<Platform::Object^>^*) { throw NoValue(); }
        virtual void GetGuidArray(Platform::Array<Platform::Guid>^*) { throw NoValue(); }
        virtual void GetDateTimeArray(Platform::Array<::Windows::Foundation::DateTime>^*) { throw NoValue(); }
        virtual void GetTimeSpanArray(Platform::Array<::Windows::Foundation::TimeSpan>^*) { throw NoValue(); }
        virtual void GetPointArray(Platform::Array<::Windows::Foundation::Point>^*) { throw NoValue(); }
        virtual void GetSizeArray(Platform::Array<::Windows::Foundation::Size>^*) { throw NoValue(); }
        virtual void GetRectArray(Platform::Array<::Windows::Foundation::Rect>^*) { throw NoValue(); }

    private:
        static Platform::Exception^ NoValue() { return ref new Platform::COMException(E_ILLEGAL_METHOD_CALL); }
    };
}

#pragma warning(pop)

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace UiaCoverage {

    Platform::Object^ MakeEmptyValue()
    {
        return ref new UiaCoverageMocks::EmptyPropertyValue();
    }

    std::vector<xaml_controls::Button^> CreateSenderButtons(const std::vector<std::wstring>& automationIds)
    {
        std::vector<xaml_controls::Button^> buttons;
        auto panel = ref new xaml_controls::VariableSizedWrapGrid();
        panel->Orientation = xaml_controls::Orientation::Horizontal;
        panel->ItemWidth = 36;
        panel->ItemHeight = 16;
        for (const auto& automationId : automationIds)
        {
            auto button = ref new xaml_controls::Button();
            auto id = ref new Platform::String(automationId.c_str());
            button->Content = id;
            xaml_automation::AutomationProperties::SetAutomationId(button, id);
            panel->Children->Append(button);
            buttons.push_back(button);
        }
        test_infra::TestServices::WindowHelper->WindowContent = panel;
        return buttons;
    }

} } } } } }
