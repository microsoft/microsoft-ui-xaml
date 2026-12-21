// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <memory>
#include <string>
#include <vector>

// Helpers shared by the data binding path step coverage tests. Binding objects are created and read on the UI thread.
namespace BindingCoverage
{
    inline Platform::Object^ BoxString(const wchar_t* value)
    {
        return ref new Platform::String(value);
    }

    inline ::Windows::UI::Xaml::Interop::TypeName MakeTypeName(Platform::String^ name)
    {
        ::Windows::UI::Xaml::Interop::TypeName typeName;
        typeName.Name = name;
        typeName.Kind = ::Windows::UI::Xaml::Interop::TypeKind::Primitive;
        return typeName;
    }

    inline Microsoft::UI::Xaml::Data::Binding^ MakeBinding(const wchar_t* path, Platform::Object^ source, const wchar_t* fallback)
    {
        auto binding = ref new Microsoft::UI::Xaml::Data::Binding();
        binding->Path = ref new Microsoft::UI::Xaml::PropertyPath(ref new Platform::String(path));
        if (source != nullptr)
        {
            binding->Source = source;
        }
        if (fallback != nullptr)
        {
            binding->FallbackValue = BoxString(fallback);
        }
        return binding;
    }

    inline Microsoft::UI::Xaml::Controls::TextBlock^ BindText(const wchar_t* path, Platform::Object^ source, const wchar_t* fallback)
    {
        auto textBlock = ref new Microsoft::UI::Xaml::Controls::TextBlock();
        textBlock->SetBinding(Microsoft::UI::Xaml::Controls::TextBlock::TextProperty, MakeBinding(path, source, fallback));
        return textBlock;
    }

    inline void VerifyText(Microsoft::UI::Xaml::Controls::TextBlock^ textBlock, const wchar_t* expected, const wchar_t* context)
    {
        VERIFY_ARE_EQUAL(ref new Platform::String(expected), textBlock->Text, context);
    }

    // Records BindingFailed messages. Restores the tracing state on destruction (UI thread only).
    class BindingFailedRecorder
    {
    public:
        BindingFailedRecorder()
            : m_messages(std::make_shared<std::vector<std::wstring>>())
            , m_debugSettings(Microsoft::UI::Xaml::Application::Current->DebugSettings)
        {
            m_originalTracing = m_debugSettings->IsBindingTracingEnabled;
            auto messages = m_messages;
            m_token = m_debugSettings->BindingFailed += ref new Microsoft::UI::Xaml::BindingFailedEventHandler(
                [messages](Platform::Object^, Microsoft::UI::Xaml::BindingFailedEventArgs^ args)
                {
                    messages->push_back(args->Message ? args->Message->Data() : L"");
                });
        }

        ~BindingFailedRecorder()
        {
            try
            {
                m_debugSettings->BindingFailed -= m_token;
                m_debugSettings->IsBindingTracingEnabled = m_originalTracing;
                test_infra::TestServices::Utilities->SetForceDebugSettingsTracingEvents(FALSE);
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"Failed to restore binding tracing: 0x%08X", static_cast<unsigned int>(e->HResult));
            }
        }

        BindingFailedRecorder(const BindingFailedRecorder&) = delete;
        BindingFailedRecorder& operator=(const BindingFailedRecorder&) = delete;

        void ForceTracing()
        {
            m_debugSettings->IsBindingTracingEnabled = true;
            test_infra::TestServices::Utilities->SetForceDebugSettingsTracingEvents(TRUE);
        }

        unsigned int Count() const { return static_cast<unsigned int>(m_messages->size()); }

        bool HasMessageSince(unsigned int start, const wchar_t* part1, const wchar_t* part2) const
        {
            bool found = false;
            for (size_t i = start; i < m_messages->size(); ++i)
            {
                const auto& message = (*m_messages)[i];
                LOG_OUTPUT(L"BindingFailed: %s", message.c_str());
                found = found || (message.find(part1) != std::wstring::npos && message.find(part2) != std::wstring::npos);
            }
            return found;
        }

        // Highest number of occurrences of part within a single message recorded since start.
        unsigned int MaxOccurrencesSince(unsigned int start, const wchar_t* part) const
        {
            unsigned int best = 0;
            const size_t length = wcslen(part);
            for (size_t i = start; i < m_messages->size(); ++i)
            {
                const auto& message = (*m_messages)[i];
                unsigned int count = 0;
                for (size_t pos = message.find(part); pos != std::wstring::npos; pos = message.find(part, pos + length))
                {
                    ++count;
                }
                best = count > best ? count : best;
            }
            return best;
        }

    private:
        std::shared_ptr<std::vector<std::wstring>> m_messages;
        Microsoft::UI::Xaml::DebugSettings^ m_debugSettings;
        bool m_originalTracing = false;
        ::Windows::Foundation::EventRegistrationToken m_token{};
    };
}
