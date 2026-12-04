// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <ControlHelper.h>

// Helpers shared by ComboBoxCoverageIntegrationTests, ComboBoxInlineModeIntegrationTests and
// ComboBoxAutomationCoverageIntegrationTests.
namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ComboBox { namespace CoverageHelpers {

    using namespace ::Microsoft::UI::Xaml::Tests::Common;

    inline void WaitForIdle()
    {
        test_infra::TestServices::WindowHelper->WaitForIdle();
    }

    // Runs a product call that may fail and logs the failure instead of letting the exception escape the UI-thread
    // callback (which would terminate the test host).
    template <typename TFunc>
    bool CallProduct(const wchar_t* what, TFunc&& func)
    {
        try
        {
            func();
            return true;
        }
        catch (Platform::Exception^ e)
        {
            LOG_OUTPUT(L"%s failed with 0x%08x.", what, e->HResult);
        }
        return false;
    }

    // Null and empty strings compare equal.
    inline void VerifyString(const wchar_t* expected, Platform::String^ actual, const wchar_t* what = L"Value")
    {
        LOG_OUTPUT(L"%s: '%s', expected '%s'.", what, actual ? actual->Data() : L"", expected);
        VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(ref new Platform::String(expected), actual));
    }

    // The value must be a string.
    inline void VerifyString(const wchar_t* expected, Platform::Object^ actual, const wchar_t* what = L"Value")
    {
        auto actualString = dynamic_cast<Platform::String^>(actual);
        VERIFY_IS_NOT_NULL(actualString);
        VerifyString(expected, actualString, what);
    }

    // Compares WinRT object identity (through IUnknown).
    inline void VerifySame(Platform::Object^ expected, Platform::Object^ actual, bool same = true)
    {
        VERIFY_ARE_EQUAL(same, ControlHelper::AreSameObject(expected, actual));
    }

    // Must be called on the UI thread. Name of the current state of a visual state group of the control's template
    // root, or null if there is no such group or it has no current state.
    inline Platform::String^ GetCurrentStateName(xaml_controls::Control^ control, Platform::String^ groupName)
    {
        auto root = xaml_media::VisualTreeHelper::GetChildrenCount(control) > 0
            ? dynamic_cast<xaml::FrameworkElement^>(xaml_media::VisualTreeHelper::GetChild(control, 0))
            : nullptr;
        if (root)
        {
            for (auto group : xaml::VisualStateManager::GetVisualStateGroups(root))
            {
                if (group->Name == groupName)
                {
                    return group->CurrentState ? group->CurrentState->Name : nullptr;
                }
            }
        }
        return nullptr;
    }

    // Must be called on the UI thread.
    inline void VerifyState(xaml_controls::Control^ control, const wchar_t* groupName, const wchar_t* expectedState, bool expected = true)
    {
        auto actual = GetCurrentStateName(control, ref new Platform::String(groupName));
        LOG_OUTPUT(L"%s: '%s', %s '%s'.", groupName, actual ? actual->Data() : L"<none>", expected ? L"expected" : L"must not be", expectedState);
        VERIFY_IS_NOT_NULL(actual);
        VERIFY_ARE_EQUAL(expected, Platform::String::CompareOrdinal(ref new Platform::String(expectedState), actual) == 0);
    }

    inline void VerifyNotInState(xaml_controls::Control^ control, const wchar_t* groupName, const wchar_t* unexpectedState)
    {
        VerifyState(control, groupName, unexpectedState, false);
    }

    // Closes the drop-down on the UI thread if it is open and waits for idle. Never throws.
    inline void CloseDropDown(xaml_controls::ComboBox^ comboBox)
    {
        if (!comboBox)
        {
            return;
        }
        try
        {
            RunOnUIThread([comboBox]()
            {
                try
                {
                    if (comboBox->IsDropDownOpen)
                    {
                        comboBox->IsDropDownOpen = false;
                    }
                }
                catch (...) {}
            });
            WaitForIdle();
        }
        catch (...) {}
    }

    // Closes the drop-down when the test exits, so a failed assertion cannot leave it open for the next test.
    inline auto CloseDropDownOnExit(xaml_controls::ComboBox^ comboBox)
    {
        return wil::scope_exit([comboBox]() { CloseDropDown(comboBox); });
    }

    struct DropDownLog
    {
        int openedCount = 0;
        int closedCount = 0;
        int selectionChangedCount = 0;
        Event opened;
        Event closed;
    };

    // Records DropDownOpened, DropDownClosed and SelectionChanged of one ComboBox. The handlers share the log by value and
    // are removed when the tracker goes out of scope; the tracker also closes the drop-down then.
    class DropDownTracker
    {
    public:
        ~DropDownTracker()
        {
            CloseDropDown(m_comboBox);
        }

        DropDownLog* operator->() const { return m_log.get(); }
        std::shared_ptr<DropDownLog> Log() const { return m_log; }

        // Must be called on the UI thread.
        void Attach(xaml_controls::ComboBox^ comboBox)
        {
            auto log = m_log;
            m_comboBox = comboBox;
            m_openedRegistration.Attach(comboBox, [log]() { ++log->openedCount; log->opened.Set(); });
            m_closedRegistration.Attach(comboBox, [log]() { ++log->closedCount; log->closed.Set(); });
            m_selectionRegistration.Attach(comboBox, [log]() { ++log->selectionChangedCount; });
        }

        // Opens or closes the drop-down programmatically and waits for the matching event.
        void SetOpenAndWait(bool open)
        {
            auto& raised = open ? m_log->opened : m_log->closed;
            auto comboBox = m_comboBox;
            raised.Reset();
            RunOnUIThread([comboBox, open]()
            {
                VERIFY_IS_TRUE(CallProduct(L"IsDropDownOpen", [&]() { comboBox->IsDropDownOpen = open; }));
            });
            raised.WaitForDefault();
            WaitForIdle();
        }

    private:
        std::shared_ptr<DropDownLog> m_log = std::make_shared<DropDownLog>();
        xaml_controls::ComboBox^ m_comboBox = nullptr;
        SafeEventRegistrationType(xaml_controls::ComboBox, DropDownOpened) m_openedRegistration = CreateSafeEventRegistration(xaml_controls::ComboBox, DropDownOpened);
        SafeEventRegistrationType(xaml_controls::ComboBox, DropDownClosed) m_closedRegistration = CreateSafeEventRegistration(xaml_controls::ComboBox, DropDownClosed);
        SafeEventRegistrationType(xaml_controls::ComboBox, SelectionChanged) m_selectionRegistration = CreateSafeEventRegistration(xaml_controls::ComboBox, SelectionChanged);
    };

} } } } } } }
