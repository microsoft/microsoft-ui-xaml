// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

// Shared helpers for the in-proc UI Automation client tests in this folder and in the automationpeer/patterns folders.
// Only native helpers live here; C++/CX ref classes stay in the .cpp files that use them.

#include <UIAutomation.h>
#include <UIAutomationHelper.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace UiaCoverage {

    enum class UiaEventKind
    {
        Automation,
        PropertyChanged,
        FocusChanged,
        Notification,
        TextEditTextChanged,
        StructureChanged,
    };

    // One event as seen by the UIA client. The value fields hold the payload of property, notification and
    // text-edit events, decoded on the UIA event thread so that no VARIANT/BSTR outlives the callback.
    struct UiaEventRecord
    {
        UiaEventKind kind = UiaEventKind::Automation;
        EVENTID eventId = 0;
        PROPERTYID propertyId = 0;
        std::wstring senderAutomationId;
        wrl::ComPtr<IUIAutomationElement> sender;
        VARTYPE valueType = VT_EMPTY;
        double number = 0.0;
        std::wstring text;
        int changeType = 0;
        int processing = -1;     // Notification events: the NotificationProcessing value.
        std::wstring activityId; // Notification events: the activity id.
    };

    inline bool TryGetNumber(const VARIANT& value, double& number)
    {
        switch (value.vt)
        {
        case VT_I4: number = static_cast<double>(value.lVal); return true;
        case VT_INT: number = static_cast<double>(value.intVal); return true;
        case VT_UI4: number = static_cast<double>(value.ulVal); return true;
        case VT_UINT: number = static_cast<double>(value.uintVal); return true;
        case VT_R4: number = static_cast<double>(value.fltVal); return true;
        case VT_R8: number = value.dblVal; return true;
        case VT_BOOL: number = (value.boolVal == VARIANT_TRUE) ? 1.0 : 0.0; return true;
        default: return false;
        }
    }

    // A UIA client event handler that records every event it receives. All handler interfaces are implemented by one
    // object so a test can subscribe the same recorder to several event kinds. The object is reference counted and
    // captures nothing from the test, so UIA may call it on its own threads at any time, including after the test
    // body has returned.
    class RecordingUiaEventHandler :
        public IUIAutomationEventHandler,
        public IUIAutomationPropertyChangedEventHandler,
        public IUIAutomationFocusChangedEventHandler,
        public IUIAutomationNotificationEventHandler,
        public IUIAutomationTextEditTextChangedEventHandler,
        public IUIAutomationStructureChangedEventHandler
    {
    public:
        static wrl::ComPtr<RecordingUiaEventHandler> Create()
        {
            wrl::ComPtr<RecordingUiaEventHandler> handler;
            handler.Attach(new RecordingUiaEventHandler());
            return handler;
        }

        // IUnknown
        IFACEMETHODIMP_(ULONG) AddRef() override
        {
            return ++m_refCount;
        }

        IFACEMETHODIMP_(ULONG) Release() override
        {
            const ULONG count = --m_refCount;
            if (count == 0)
            {
                delete this;
            }
            return count;
        }

        IFACEMETHODIMP QueryInterface(REFIID riid, void** ppInterface) override
        {
            if (ppInterface == nullptr)
            {
                return E_POINTER;
            }
            *ppInterface = nullptr;

            if (riid == __uuidof(IUnknown) || riid == __uuidof(IUIAutomationEventHandler))
            {
                *ppInterface = static_cast<IUIAutomationEventHandler*>(this);
            }
            else if (riid == __uuidof(IUIAutomationPropertyChangedEventHandler))
            {
                *ppInterface = static_cast<IUIAutomationPropertyChangedEventHandler*>(this);
            }
            else if (riid == __uuidof(IUIAutomationFocusChangedEventHandler))
            {
                *ppInterface = static_cast<IUIAutomationFocusChangedEventHandler*>(this);
            }
            else if (riid == __uuidof(IUIAutomationNotificationEventHandler))
            {
                *ppInterface = static_cast<IUIAutomationNotificationEventHandler*>(this);
            }
            else if (riid == __uuidof(IUIAutomationTextEditTextChangedEventHandler))
            {
                *ppInterface = static_cast<IUIAutomationTextEditTextChangedEventHandler*>(this);
            }
            else if (riid == __uuidof(IUIAutomationStructureChangedEventHandler))
            {
                *ppInterface = static_cast<IUIAutomationStructureChangedEventHandler*>(this);
            }
            else
            {
                return E_NOINTERFACE;
            }

            AddRef();
            return S_OK;
        }

        // IUIAutomationEventHandler
        IFACEMETHODIMP HandleAutomationEvent(_In_ IUIAutomationElement* sender, EVENTID eventId) override
        {
            UiaEventRecord record;
            record.kind = UiaEventKind::Automation;
            record.eventId = eventId;
            FillSender(sender, record);
            Add(std::move(record));
            return S_OK;
        }

        // IUIAutomationPropertyChangedEventHandler
        IFACEMETHODIMP HandlePropertyChangedEvent(_In_ IUIAutomationElement* sender, PROPERTYID propertyId, VARIANT newValue) override
        {
            UiaEventRecord record;
            record.kind = UiaEventKind::PropertyChanged;
            record.propertyId = propertyId;
            record.valueType = newValue.vt;
            TryGetNumber(newValue, record.number);
            if (newValue.vt == VT_BSTR && newValue.bstrVal != nullptr)
            {
                record.text.assign(newValue.bstrVal, ::SysStringLen(newValue.bstrVal));
            }
            FillSender(sender, record);
            Add(std::move(record));
            return S_OK;
        }

        // IUIAutomationFocusChangedEventHandler
        IFACEMETHODIMP HandleFocusChangedEvent(_In_ IUIAutomationElement* sender) override
        {
            UiaEventRecord record;
            record.kind = UiaEventKind::FocusChanged;
            FillSender(sender, record);
            Add(std::move(record));
            return S_OK;
        }

        // IUIAutomationNotificationEventHandler
        IFACEMETHODIMP HandleNotificationEvent(
            _In_ IUIAutomationElement* sender,
            NotificationKind notificationKind,
            NotificationProcessing notificationProcessing,
            _In_opt_ BSTR displayString,
            _In_opt_ BSTR activityId) override
        {
            UiaEventRecord record;
            record.kind = UiaEventKind::Notification;
            record.changeType = static_cast<int>(notificationKind);
            record.processing = static_cast<int>(notificationProcessing);
            if (displayString != nullptr)
            {
                record.text.assign(displayString, ::SysStringLen(displayString));
            }
            if (activityId != nullptr)
            {
                record.activityId.assign(activityId, ::SysStringLen(activityId));
            }
            FillSender(sender, record);
            Add(std::move(record));
            return S_OK;
        }

        // IUIAutomationTextEditTextChangedEventHandler
        IFACEMETHODIMP HandleTextEditTextChangedEvent(_In_ IUIAutomationElement* sender, TextEditChangeType textEditChangeType, _In_ SAFEARRAY* eventStrings) override
        {
            UiaEventRecord record;
            record.kind = UiaEventKind::TextEditTextChanged;
            record.changeType = static_cast<int>(textEditChangeType);
            if (eventStrings != nullptr)
            {
                LONG lower = 0;
                LONG upper = -1;
                if (SUCCEEDED(::SafeArrayGetLBound(eventStrings, 1, &lower)) && SUCCEEDED(::SafeArrayGetUBound(eventStrings, 1, &upper)) && upper >= lower)
                {
                    BSTR first = nullptr;
                    if (SUCCEEDED(::SafeArrayGetElement(eventStrings, &lower, &first)) && first != nullptr)
                    {
                        record.text.assign(first, ::SysStringLen(first));
                        ::SysFreeString(first);
                    }
                }
            }
            FillSender(sender, record);
            Add(std::move(record));
            return S_OK;
        }

        // IUIAutomationStructureChangedEventHandler. The sender is the added element for ChildAdded and the element that lost
        // the child for ChildRemoved; changeType holds the StructureChangeType.
        IFACEMETHODIMP HandleStructureChangedEvent(_In_ IUIAutomationElement* sender, StructureChangeType changeType, _In_ SAFEARRAY*) override
        {
            UiaEventRecord record;
            record.kind = UiaEventKind::StructureChanged;
            record.changeType = static_cast<int>(changeType);
            FillSender(sender, record);
            Add(std::move(record));
            return S_OK;
        }

        std::vector<UiaEventRecord> Snapshot()
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            return m_records;
        }

        size_t Count()
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            return m_records.size();
        }

        void Clear()
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_records.clear();
        }

        // Waits (bounded) until the recorded events satisfy the predicate. Must not be called on the UI thread: UIA
        // delivers in-proc events on its own threads and may need the UI thread to build the sender cache.
        bool WaitFor(std::function<bool(const std::vector<UiaEventRecord>&)> predicate, std::chrono::milliseconds timeout)
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            return m_changed.wait_for(lock, timeout, [&]() { return predicate(m_records); });
        }

    private:
        RecordingUiaEventHandler() = default;
        virtual ~RecordingUiaEventHandler() = default;

        static void FillSender(_In_opt_ IUIAutomationElement* sender, UiaEventRecord& record)
        {
            record.sender = sender;
            if (sender != nullptr)
            {
                BSTR automationId = nullptr;
                // Only the cached value is read: the subscription passes a cache request for the AutomationId, so the
                // handler never calls back into the provider from the event thread.
                if (SUCCEEDED(sender->get_CachedAutomationId(&automationId)) && automationId != nullptr)
                {
                    record.senderAutomationId.assign(automationId, ::SysStringLen(automationId));
                    ::SysFreeString(automationId);
                }
            }
        }

        void Add(UiaEventRecord&& record)
        {
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                m_records.push_back(std::move(record));
            }
            m_changed.notify_all();
        }

        std::atomic<ULONG> m_refCount{ 1 };
        std::mutex m_mutex;
        std::condition_variable m_changed;
        std::vector<UiaEventRecord> m_records;
    };

    inline bool HasEvent(const std::vector<UiaEventRecord>& records, UiaEventKind kind, int id, const wchar_t* senderAutomationId)
    {
        for (const auto& record : records)
        {
            const int recordId = (kind == UiaEventKind::PropertyChanged) ? static_cast<int>(record.propertyId) : static_cast<int>(record.eventId);
            if (record.kind == kind &&
                (kind == UiaEventKind::FocusChanged || kind == UiaEventKind::Notification || kind == UiaEventKind::TextEditTextChanged || recordId == id) &&
                (senderAutomationId == nullptr || record.senderAutomationId == senderAutomationId))
            {
                return true;
            }
        }
        return false;
    }

    // True when a StructureChanged event of the given StructureChangeType was received from the sender.
    inline bool HasStructureChange(const std::vector<UiaEventRecord>& records, StructureChangeType changeType, const wchar_t* senderAutomationId)
    {
        for (const auto& record : records)
        {
            if (record.kind == UiaEventKind::StructureChanged && record.changeType == static_cast<int>(changeType) &&
                record.senderAutomationId == senderAutomationId)
            {
                return true;
            }
        }
        return false;
    }

    // The records whose sender has the given AutomationId.
    inline std::vector<UiaEventRecord> RecordsFromSender(const std::vector<UiaEventRecord>& records, const std::wstring& senderAutomationId)
    {
        std::vector<UiaEventRecord> result;
        for (const auto& record : records)
        {
            if (record.senderAutomationId == senderAutomationId)
            {
                result.push_back(record);
            }
        }
        return result;
    }

    inline const UiaEventRecord* FindLastPropertyEvent(const std::vector<UiaEventRecord>& records, PROPERTYID propertyId, const wchar_t* senderAutomationId)
    {
        const UiaEventRecord* found = nullptr;
        for (const auto& record : records)
        {
            if (record.kind == UiaEventKind::PropertyChanged && record.propertyId == propertyId &&
                (senderAutomationId == nullptr || record.senderAutomationId == senderAutomationId))
            {
                found = &record;
            }
        }
        return found;
    }

    // Must be called on the UIA client thread (see UIAutomationHelper::RunOnCorrectThreadForUIA).
    inline wrl::ComPtr<IUIAutomation> CreateUiaClient()
    {
        wrl::ComPtr<IUIAutomation> automation;
        VERIFY_SUCCEEDED(::CoCreateInstance(CLSID_CUIAutomation8, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&automation)));
        return automation;
    }

    // The UIA element of the XAML host window. Must be called on the UIA client thread.
    inline wrl::ComPtr<IUIAutomationElement> GetHostElement(IUIAutomation* automation)
    {
        wrl::ComPtr<IUIAutomationElement> host;
        VERIFY_SUCCEEDED(automation->ElementFromHandle(reinterpret_cast<UIA_HWND>(test_infra::TestServices::WindowHelper->GetUIAWindowHandle()), &host));
        VERIFY_IS_NOT_NULL(host.Get());
        return host;
    }

    // Finds a descendant of root by AutomationId. Returns null when it is not found. Must be called on the UIA client thread.
    inline wrl::ComPtr<IUIAutomationElement> FindByAutomationId(IUIAutomation* automation, IUIAutomationElement* root, const wchar_t* automationId)
    {
        wrl::ComPtr<IUIAutomationElement> element;
        if (automation == nullptr || root == nullptr)
        {
            return element;
        }

        VARIANT idValue;
        ::VariantInit(&idValue);
        idValue.vt = VT_BSTR;
        idValue.bstrVal = ::SysAllocString(automationId);
        wrl::ComPtr<IUIAutomationCondition> condition;
        const HRESULT conditionResult = automation->CreatePropertyCondition(UIA_AutomationIdPropertyId, idValue, &condition);
        ::VariantClear(&idValue);
        VERIFY_SUCCEEDED(conditionResult);
        if (SUCCEEDED(conditionResult))
        {
            VERIFY_SUCCEEDED(root->FindFirst(TreeScope_Descendants, condition.Get(), &element));
        }
        return element;
    }

    // A cache request that caches the AutomationId, so event handlers can identify the sender without calling back
    // into the provider.
    inline wrl::ComPtr<IUIAutomationCacheRequest> CreateAutomationIdCacheRequest(IUIAutomation* automation)
    {
        wrl::ComPtr<IUIAutomationCacheRequest> cacheRequest;
        VERIFY_SUCCEEDED(automation->CreateCacheRequest(&cacheRequest));
        VERIFY_SUCCEEDED(cacheRequest->AddProperty(UIA_AutomationIdPropertyId));
        return cacheRequest;
    }

    template <typename TPattern>
    wrl::ComPtr<TPattern> GetUiaPattern(IUIAutomationElement* element, PATTERNID patternId)
    {
        wrl::ComPtr<TPattern> pattern;
        if (element != nullptr)
        {
            VERIFY_SUCCEEDED(element->GetCurrentPatternAs(patternId, __uuidof(TPattern), reinterpret_cast<void**>(pattern.GetAddressOf())));
        }
        return pattern;
    }

    inline std::wstring GetCurrentName(IUIAutomationElement* element)
    {
        std::wstring result;
        BSTR name = nullptr;
        if (element != nullptr && SUCCEEDED(element->get_CurrentName(&name)) && name != nullptr)
        {
            result.assign(name, ::SysStringLen(name));
            ::SysFreeString(name);
        }
        return result;
    }

    inline std::wstring GetCurrentAutomationId(IUIAutomationElement* element)
    {
        std::wstring result;
        BSTR automationId = nullptr;
        if (element != nullptr && SUCCEEDED(element->get_CurrentAutomationId(&automationId)) && automationId != nullptr)
        {
            result.assign(automationId, ::SysStringLen(automationId));
            ::SysFreeString(automationId);
        }
        return result;
    }

    inline bool AreSameElement(IUIAutomation* automation, IUIAutomationElement* first, IUIAutomationElement* second)
    {
        if (first == nullptr || second == nullptr)
        {
            return first == second;
        }
        BOOL same = FALSE;
        VERIFY_SUCCEEDED(automation->CompareElements(first, second, &same));
        return !!same;
    }

    inline std::wstring GetRangeText(IUIAutomationTextRange* range)
    {
        std::wstring result;
        BSTR text = nullptr;
        VERIFY_IS_NOT_NULL(range);
        if (range != nullptr)
        {
            VERIFY_SUCCEEDED(range->GetText(-1, &text));
            if (text != nullptr)
            {
                result.assign(text, ::SysStringLen(text));
                ::SysFreeString(text);
            }
        }
        return result;
    }

    inline int CompareRangeEndpoints(IUIAutomationTextRange* range, TextPatternRangeEndpoint endpoint, IUIAutomationTextRange* target, TextPatternRangeEndpoint targetEndpoint)
    {
        int result = 0;
        VERIFY_SUCCEEDED(range->CompareEndpoints(endpoint, target, targetEndpoint, &result));
        return result;
    }

    inline wrl::ComPtr<IUIAutomationTextRange> CloneRange(IUIAutomationTextRange* range)
    {
        wrl::ComPtr<IUIAutomationTextRange> clone;
        VERIFY_SUCCEEDED(range->Clone(&clone));
        VERIFY_IS_NOT_NULL(clone.Get());
        return clone;
    }

    // Collects the ranges of a UIA range array. Returns an empty vector for a null array.
    inline std::vector<wrl::ComPtr<IUIAutomationTextRange>> GetRanges(IUIAutomationTextRangeArray* ranges)
    {
        std::vector<wrl::ComPtr<IUIAutomationTextRange>> result;
        if (ranges != nullptr)
        {
            int length = 0;
            VERIFY_SUCCEEDED(ranges->get_Length(&length));
            for (int i = 0; i < length; ++i)
            {
                wrl::ComPtr<IUIAutomationTextRange> range;
                VERIFY_SUCCEEDED(ranges->GetElement(i, &range));
                result.push_back(range);
            }
        }
        return result;
    }

    inline bool ContainsText(const std::wstring& text, const wchar_t* part)
    {
        return text.find(part) != std::wstring::npos;
    }

    inline void VerifyTextEquals(const wchar_t* expected, const std::wstring& actual)
    {
        LOG_OUTPUT(L"Expected \"%s\", actual \"%s\".", expected, actual.c_str());
        VERIFY_IS_TRUE(actual == expected);
    }

    // Identity of two WinRT objects, compared through IUnknown.
    inline bool AreSameObject(Platform::Object^ first, Platform::Object^ second)
    {
        if (first == nullptr || second == nullptr)
        {
            return first == second;
        }
        wrl::ComPtr<IUnknown> firstUnknown;
        wrl::ComPtr<IUnknown> secondUnknown;
        reinterpret_cast<IUnknown*>(first)->QueryInterface(IID_PPV_ARGS(&firstUnknown));
        reinterpret_cast<IUnknown*>(second)->QueryInterface(IID_PPV_ARGS(&secondUnknown));
        return firstUnknown.Get() == secondUnknown.Get();
    }

    // Runs a call that may throw a WinRT exception and returns its HRESULT (S_OK when it did not throw).
    inline HRESULT CaptureHResult(const std::function<void()>& call)
    {
        try
        {
            call();
        }
        catch (Platform::Exception^ e)
        {
            return e->HResult;
        }
        return S_OK;
    }

    // Returns the IIDs that IInspectable::GetIids reports, after checking that each of them can be queried.
    inline std::vector<GUID> GetQueryableIids(IInspectable* object)
    {
        std::vector<GUID> result;
        ULONG count = 0;
        IID* iids = nullptr;
        VERIFY_SUCCEEDED(object->GetIids(&count, &iids));
        if (iids != nullptr)
        {
            result.assign(iids, iids + count);
            ::CoTaskMemFree(iids);
        }
        for (const auto& iid : result)
        {
            wrl::ComPtr<IUnknown> unknown;
            VERIFY_SUCCEEDED(object->QueryInterface(iid, reinterpret_cast<void**>(unknown.GetAddressOf())));
            VERIFY_IS_NOT_NULL(unknown.Get());
        }
        return result;
    }

    inline bool ContainsIid(const std::vector<GUID>& iids, const GUID& iid)
    {
        for (const auto& candidate : iids)
        {
            if (::IsEqualGUID(candidate, iid))
            {
                return true;
            }
        }
        return false;
    }

    // Returns a new boxed value of type PropertyType::Empty: the WinRT "no value" that is not a null reference.
    // AutomationPeer.RaisePropertyChangedEvent rejects null old and new values, so tests that report a change without a
    // value pass this object. Defined in UiaCoverageTestHelpers.cpp.
    Platform::Object^ MakeEmptyValue();

    // Creates one small Button per AutomationId in a wrapping panel and makes the panel the window content, so a test can
    // raise each case of a table from its own UIA sender and tie every delivered event to the case that raised it. Must
    // run on the UI thread. Defined in UiaCoverageTestHelpers.cpp.
    std::vector<xaml_controls::Button^> CreateSenderButtons(const std::vector<std::wstring>& automationIds);

    // An in-process UIA client with one recording event handler. Every handler of the client is removed on the UIA client
    // thread when the scope ends, also when the test fails. Use it from the test thread.
    class UiaClientScope
    {
    public:
        UiaClientScope() : m_handler(RecordingUiaEventHandler::Create()) {}

        ~UiaClientScope()
        {
            try
            {
                ::Microsoft::UI::Xaml::Tests::Common::UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
                {
                    if (m_automation)
                    {
                        m_automation->RemoveAllEventHandlers();
                    }
                    m_automation = nullptr;
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Removing the UIA event handlers failed.");
            }
        }

        UiaClientScope(const UiaClientScope&) = delete;
        UiaClientScope& operator=(const UiaClientScope&) = delete;

        RecordingUiaEventHandler* Handler() const { return m_handler.Get(); }

        // Runs action(client, XAML host element, handler) on the UIA client thread; the client is created on first use.
        // A failed VERIFY inside the action only ends the action: return results through captured locals and verify them on
        // the test thread.
        void Run(const std::function<void(IUIAutomation*, IUIAutomationElement*, RecordingUiaEventHandler*)>& action)
        {
            ::Microsoft::UI::Xaml::Tests::Common::UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                if (!m_automation)
                {
                    m_automation = CreateUiaClient();
                }
                auto host = GetHostElement(m_automation.Get());
                action(m_automation.Get(), host.Get(), m_handler.Get());
            });
        }

    private:
        wrl::ComPtr<IUIAutomation> m_automation;
        wrl::ComPtr<RecordingUiaEventHandler> m_handler;
    };
} } } } } }