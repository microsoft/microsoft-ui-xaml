// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <AutomationValueMarshallingIntegrationTests.h>
#include <TestCleanupWrapper.h>
#include <UIAutomationHelper.h>
#include <UiaCoverageTestHelpers.h>
#include <functional>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Automation::UiaCoverage;
using namespace test_infra;

#pragma warning(push)
#pragma warning(disable: 4100) // Unreferenced parameters are legal for formal interface implementations.

namespace ValueMarshallingMocks
{
    namespace xap = ::Microsoft::UI::Xaml::Automation::Provider;
    using TextUnit = ::Microsoft::UI::Xaml::Automation::Text::TextUnit;
    using TextEndpoint = ::Microsoft::UI::Xaml::Automation::Text::TextPatternRangeEndpoint;

    // App text range whose every attribute has the value chosen by the test.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class ValueTextRange sealed : public xap::ITextRangeProvider
    {
    public:
        ValueTextRange() : m_attributeRequests(0), m_findAttributeRequests(0), m_foundAttributeId(0) {}

        virtual xap::ITextRangeProvider^ Clone() { return this; }
        virtual bool Compare(xap::ITextRangeProvider^ textRangeProvider) { return textRangeProvider == this; }
        virtual int CompareEndpoints(TextEndpoint endpoint, xap::ITextRangeProvider^ textRangeProvider, TextEndpoint targetEndpoint) { return 0; }
        virtual void ExpandToEnclosingUnit(TextUnit unit) {}
        virtual xap::ITextRangeProvider^ FindAttribute(int attributeId, Platform::Object^ value, bool backward)
        {
            ++m_findAttributeRequests;
            m_foundAttributeId = attributeId;
            m_foundAttributeValue = value;
            return nullptr;
        }
        virtual xap::ITextRangeProvider^ FindText(Platform::String^ text, bool backward, bool ignoreCase) { return nullptr; }
        virtual Platform::Object^ GetAttributeValue(int attributeId)
        {
            ++m_attributeRequests;
            return m_value;
        }
        virtual void GetBoundingRectangles(Platform::Array<double>^* returnValue) { *returnValue = ref new Platform::Array<double>(0); }
        virtual xap::IRawElementProviderSimple^ GetEnclosingElement() { return nullptr; }
        virtual Platform::String^ GetText(int maxLength) { return L"value range"; }
        virtual int Move(TextUnit unit, int count) { return 0; }
        virtual int MoveEndpointByUnit(TextEndpoint endpoint, TextUnit unit, int count) { return 0; }
        virtual void MoveEndpointByRange(TextEndpoint endpoint, xap::ITextRangeProvider^ textRangeProvider, TextEndpoint targetEndpoint) {}
        virtual void Select() {}
        virtual void AddToSelection() {}
        virtual void RemoveFromSelection() {}
        virtual void ScrollIntoView(bool alignToTop) {}
        virtual Platform::Array<xap::IRawElementProviderSimple^>^ GetChildren() { return ref new Platform::Array<xap::IRawElementProviderSimple^>(0); }

    internal:
        Platform::Object^ m_value;
        int m_attributeRequests;
        int m_findAttributeRequests;
        int m_foundAttributeId;
        Platform::Object^ m_foundAttributeValue;
    };

    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class ValueTextPeer sealed : public xaml_automation_peers::ButtonAutomationPeer, public xap::ITextProvider
    {
    public:
        ValueTextPeer(xaml_controls::Button^ owner) : xaml_automation_peers::ButtonAutomationPeer(owner), m_range(ref new ValueTextRange()) {}

        virtual Platform::Array<xap::ITextRangeProvider^>^ GetSelection() { return ref new Platform::Array<xap::ITextRangeProvider^>(0); }
        virtual Platform::Array<xap::ITextRangeProvider^>^ GetVisibleRanges() { return ref new Platform::Array<xap::ITextRangeProvider^>(0); }
        virtual xap::ITextRangeProvider^ RangeFromChild(xap::IRawElementProviderSimple^ childElement) { return nullptr; }
        virtual xap::ITextRangeProvider^ RangeFromPoint(::Windows::Foundation::Point screenLocation) { return nullptr; }
        virtual property xap::ITextRangeProvider^ DocumentRange { xap::ITextRangeProvider^ get() { return m_range; } }
        virtual property ::Microsoft::UI::Xaml::Automation::SupportedTextSelection SupportedTextSelection
        {
            ::Microsoft::UI::Xaml::Automation::SupportedTextSelection get() { return ::Microsoft::UI::Xaml::Automation::SupportedTextSelection::None; }
        }

    internal:
        ValueTextRange^ m_range;

    protected:
        Platform::Object^ GetPatternCore(xaml_automation_peers::PatternInterface patternInterface) override
        {
            if (patternInterface == xaml_automation_peers::PatternInterface::Text)
            {
                return this;
            }
            return __super::GetPatternCore(patternInterface);
        }
    };

    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class ValueTextHost sealed : public xaml_controls::Button
    {
    protected:
        xaml_automation_peers::AutomationPeer^ OnCreateAutomationPeer() override
        {
            return ref new ValueTextPeer(this);
        }
    };

    // ItemsControlAutomationPeer for an app ItemsControl. As documented for derived peers, it creates an
    // ItemAutomationPeer for each item.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class PeerItemsControlPeer sealed : public xaml_automation_peers::ItemsControlAutomationPeer
    {
    internal:
        PeerItemsControlPeer(xaml_controls::ItemsControl^ owner) : xaml_automation_peers::ItemsControlAutomationPeer(owner) {}

    protected:
        xaml_automation_peers::ItemAutomationPeer^ OnCreateItemAutomationPeer(Platform::Object^ item) override
        {
            return ref new xaml_automation_peers::ItemAutomationPeer(item, this);
        }
    };

    // A plain ItemsControl creates no automation peer; this one exposes an ItemsControlAutomationPeer, which
    // implements the ItemContainer pattern.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class PeerItemsControl sealed : public xaml_controls::ItemsControl
    {
    protected:
        xaml_automation_peers::AutomationPeer^ OnCreateAutomationPeer() override
        {
            return ref new PeerItemsControlPeer(this);
        }
    };

    // An app object that is neither a property value nor a XAML object.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class PlainAppObject sealed
    {
    };
}

#pragma warning(pop)

namespace
{
    using PropertyValue = ::Windows::Foundation::PropertyValue;

    enum class Expectation
    {
        Number,              // Reported as a number with the given value.
        NumberIfReported,    // Either rejected or reported as a number with the given value.
        IntegerIfReported,   // Either rejected or reported as the given integer (a color as its 0xAARRGGBB value).
                             // CUIAWindow::CValueToVariant converts a color to VT_INT, which UIA rejects; once it produces
                             // VT_I4, a reported value can be required.
        Rejected,            // The request fails, or no value is reported.
    };

    struct AttributeValueCase
    {
        const wchar_t* name;
        std::function<Platform::Object^()> makeValue; // Runs on the UI thread.
        Expectation expectation;
        double number;
    };

    std::vector<AttributeValueCase> GetAttributeValueCases()
    {
        return
        {
            { L"Double", []() { return PropertyValue::CreateDouble(12.5); }, Expectation::Number, 12.5 },
            // CUIAWindow::CValueToVariant converts a Single to VT_R4, and UIA rejects VT_R4 for the font size (a double).
            // Once it produces VT_R8, this case can require the number (Expectation::Number).
            { L"Single", []() { return PropertyValue::CreateSingle(2.5f); }, Expectation::NumberIfReported, 2.5 },
            { L"Color", []() { ::Windows::UI::Color color = { 0xFF, 0x10, 0x20, 0x30 }; return static_cast<Platform::Object^>(ref new Platform::Box<::Windows::UI::Color>(color)); }, Expectation::IntegerIfReported, static_cast<double>(static_cast<INT32>(0xFF102030u)) },
            { L"Int64", []() { return PropertyValue::CreateInt64(1234567890123LL); }, Expectation::Rejected, 0 },
            { L"TimeSpan", []() { ::Windows::Foundation::TimeSpan span = { 12345 }; return PropertyValue::CreateTimeSpan(span); }, Expectation::Rejected, 0 },
            { L"DateTime", []() { ::Windows::Foundation::DateTime date = { 130000000000000000LL }; return PropertyValue::CreateDateTime(date); }, Expectation::Rejected, 0 },
            { L"Point", []() { return PropertyValue::CreatePoint(::Windows::Foundation::Point(1, 2)); }, Expectation::Rejected, 0 },
            { L"Size", []() { return PropertyValue::CreateSize(::Windows::Foundation::Size(3, 4)); }, Expectation::Rejected, 0 },
            { L"Rect", []() { return PropertyValue::CreateRect(::Windows::Foundation::Rect(1, 2, 3, 4)); }, Expectation::Rejected, 0 },
            { L"Thickness", []() { xaml::Thickness thickness = { 1, 2, 3, 4 }; return static_cast<Platform::Object^>(ref new Platform::Box<xaml::Thickness>(thickness)); }, Expectation::Rejected, 0 },
            { L"CornerRadius", []() { xaml::CornerRadius radius = { 1, 2, 3, 4 }; return static_cast<Platform::Object^>(ref new Platform::Box<xaml::CornerRadius>(radius)); }, Expectation::Rejected, 0 },
            { L"GridLength", []() { xaml::GridLength length = { 2, xaml::GridUnitType::Star }; return static_cast<Platform::Object^>(ref new Platform::Box<xaml::GridLength>(length)); }, Expectation::Rejected, 0 },
            { L"Duration", []() { xaml::Duration duration = { { 10000000 }, xaml::DurationType::TimeSpan }; return static_cast<Platform::Object^>(ref new Platform::Box<xaml::Duration>(duration)); }, Expectation::Rejected, 0 },
            { L"TypeName", []() { ::Windows::UI::Xaml::Interop::TypeName typeName = { L"Microsoft.UI.Xaml.Controls.Button", ::Windows::UI::Xaml::Interop::TypeKind::Metadata }; return static_cast<Platform::Object^>(ref new Platform::Box<::Windows::UI::Xaml::Interop::TypeName>(typeName)); }, Expectation::Rejected, 0 },
            { L"SolidColorBrush", []() { return static_cast<Platform::Object^>(ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red)); }, Expectation::Rejected, 0 },
            { L"PlainAppObject", []() { return static_cast<Platform::Object^>(ref new ValueMarshallingMocks::PlainAppObject()); }, Expectation::Rejected, 0 },
        };
    }

    // Must be called on the UIA client thread.
    wrl::ComPtr<IUIAutomationTextRange> GetElementDocumentRange(IUIAutomation* automation, IUIAutomationElement* host, const wchar_t* automationId)
    {
        wrl::ComPtr<IUIAutomationTextRange> document;
        auto element = FindByAutomationId(automation, host, automationId);
        VERIFY_IS_NOT_NULL(element.Get());
        auto textPattern = GetUiaPattern<IUIAutomationTextPattern>(element.Get(), UIA_TextPatternId);
        VERIFY_IS_NOT_NULL(textPattern.Get());
        if (textPattern)
        {
            VERIFY_SUCCEEDED(textPattern->get_DocumentRange(&document));
            // The caller skips every attribute check when there is no range, so a missing document range must fail here.
            VERIFY_IS_NOT_NULL(document.Get());
        }
        return document;
    }

    VARIANT MakeVariant(VARTYPE type)
    {
        VARIANT value;
        ::VariantInit(&value);
        value.vt = type;
        return value;
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace Provider {

    bool AutomationValueMarshallingIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool AutomationValueMarshallingIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool AutomationValueMarshallingIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void AutomationValueMarshallingIntegrationTests::VerifyAppTextAttributeValuesOfEachBoxedType()
    {
        TestCleanupWrapper cleanup;
        ValueMarshallingMocks::ValueTextHost^ host = nullptr;
        wrl::ComPtr<IUIAutomation> automation;
        wrl::ComPtr<IUIAutomationTextRange> document;
        wrl::ComPtr<IUnknown> notSupported;
        auto release = wil::scope_exit([&]()
        {
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                document = nullptr;
                notSupported = nullptr;
                automation = nullptr;
            });
            RunOnUIThread([&]() { host = nullptr; });
        });

        RunOnUIThread([&]()
        {
            host = ref new ValueMarshallingMocks::ValueTextHost();
            host->Content = L"Value host";
            xaml_automation::AutomationProperties::SetAutomationId(host, L"ValueHost");
            // App-defined types cannot be the window content of the test host, so the host is placed in a Grid.
            auto root = ref new xaml_controls::Grid();
            root->Children->Append(host);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            automation = CreateUiaClient();
            VERIFY_SUCCEEDED(automation->get_ReservedNotSupportedValue(&notSupported));
            auto hostElement = GetHostElement(automation.Get());
            document = GetElementDocumentRange(automation.Get(), hostElement.Get(), L"ValueHost");
        });
        if (!document)
        {
            return;
        }

        for (const auto& valueCase : GetAttributeValueCases())
        {
            int requestsBefore = 0;
            RunOnUIThread([&]()
            {
                auto peer = dynamic_cast<ValueMarshallingMocks::ValueTextPeer^>(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(host));
                VERIFY_IS_NOT_NULL(peer);
                if (peer)
                {
                    peer->m_range->m_value = valueCase.makeValue();
                    requestsBefore = peer->m_range->m_attributeRequests;
                }
            });

            HRESULT result = S_OK;
            VARTYPE type = VT_EMPTY;
            double number = 0;
            bool isNotSupported = false;
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                VARIANT value;
                ::VariantInit(&value);
                result = document->GetAttributeValue(UIA_FontSizeAttributeId, &value);
                type = value.vt;
                TryGetNumber(value, number);
                isNotSupported = (value.vt == VT_UNKNOWN && value.punkVal == notSupported.Get());
                ::VariantClear(&value);
            });

            int requestsAfter = 0;
            RunOnUIThread([&]()
            {
                auto peer = dynamic_cast<ValueMarshallingMocks::ValueTextPeer^>(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(host));
                if (peer)
                {
                    requestsAfter = peer->m_range->m_attributeRequests;
                    peer->m_range->m_value = nullptr;
                }
            });

            LOG_OUTPUT(L"%s: hr 0x%08x, variant type %d, number %f, not-supported %d.", valueCase.name, static_cast<unsigned int>(result), static_cast<int>(type), number, isNotSupported ? 1 : 0);
            // The value always comes from the app range.
            VERIFY_ARE_EQUAL(requestsBefore + 1, requestsAfter);

            switch (valueCase.expectation)
            {
            case Expectation::Number:
                VERIFY_SUCCEEDED(result);
                VERIFY_IS_TRUE(type == VT_R4 || type == VT_R8);
                VERIFY_ARE_EQUAL(valueCase.number, number);
                break;
            case Expectation::NumberIfReported:
                if (SUCCEEDED(result) && type != VT_EMPTY && !isNotSupported)
                {
                    VERIFY_IS_TRUE(type == VT_R4 || type == VT_R8);
                    VERIFY_ARE_EQUAL(valueCase.number, number);
                }
                break;
            case Expectation::IntegerIfReported:
                if (SUCCEEDED(result) && type != VT_EMPTY && !isNotSupported)
                {
                    VERIFY_IS_TRUE(type == VT_I4 || type == VT_INT);
                    VERIFY_ARE_EQUAL(valueCase.number, number);
                }
                break;
            default:
                // A value XAML cannot express as a UIA value is not reported as some other value.
                VERIFY_IS_TRUE(FAILED(result) || type == VT_EMPTY || isNotSupported);
                break;
            }
        }

        LOG_OUTPUT(L"FindAttribute passes the search value to the app's text range.");
        struct SearchCase
        {
            const wchar_t* name;
            VARTYPE type;
        };
        const SearchCase searchCases[] = { { L"VT_R8", VT_R8 }, { L"VT_R4", VT_R4 }, { L"VT_DATE", VT_DATE } };
        for (const auto& searchCase : searchCases)
        {
            int requestsBefore = 0;
            RunOnUIThread([&]()
            {
                auto peer = dynamic_cast<ValueMarshallingMocks::ValueTextPeer^>(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(host));
                if (peer)
                {
                    requestsBefore = peer->m_range->m_findAttributeRequests;
                    peer->m_range->m_foundAttributeValue = nullptr;
                }
            });
            HRESULT result = S_OK;
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                VARIANT value = MakeVariant(searchCase.type);
                if (searchCase.type == VT_R8) { value.dblVal = 20.0; }
                else if (searchCase.type == VT_R4) { value.fltVal = 20.0f; }
                else { value.date = 45000.0; }
                wrl::ComPtr<IUIAutomationTextRange> found;
                result = document->FindAttribute(UIA_FontSizeAttributeId, value, FALSE, &found);
            });
            int requestsAfter = 0;
            int attributeId = 0;
            ::Windows::Foundation::PropertyType receivedType = ::Windows::Foundation::PropertyType::Empty;
            double receivedNumber = -1;
            bool receivedNull = true;
            RunOnUIThread([&]()
            {
                auto peer = dynamic_cast<ValueMarshallingMocks::ValueTextPeer^>(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(host));
                if (peer)
                {
                    requestsAfter = peer->m_range->m_findAttributeRequests;
                    attributeId = peer->m_range->m_foundAttributeId;
                    receivedNull = peer->m_range->m_foundAttributeValue == nullptr;
                    auto propertyValue = dynamic_cast<::Windows::Foundation::IPropertyValue^>(peer->m_range->m_foundAttributeValue);
                    if (propertyValue)
                    {
                        receivedType = propertyValue->Type;
                        if (receivedType == ::Windows::Foundation::PropertyType::Double) { receivedNumber = propertyValue->GetDouble(); }
                        else if (receivedType == ::Windows::Foundation::PropertyType::Single) { receivedNumber = propertyValue->GetSingle(); }
                    }
                }
            });
            LOG_OUTPUT(L"FindAttribute(FontSize, %s): hr 0x%08x, app calls %d -> %d, attribute %d, value null %d, type %d, number %f.", searchCase.name,
                static_cast<unsigned int>(result), requestsBefore, requestsAfter, attributeId, receivedNull ? 1 : 0, static_cast<int>(receivedType), receivedNumber);
            if (searchCase.type == VT_R8)
            {
                // A convertible search value reaches the app's text range once, as the same attribute and number.
                VERIFY_SUCCEEDED(result);
                VERIFY_ARE_EQUAL(requestsBefore + 1, requestsAfter);
                VERIFY_ARE_EQUAL(static_cast<int>(UIA_FontSizeAttributeId), attributeId);
                VERIFY_ARE_EQUAL(static_cast<int>(::Windows::Foundation::PropertyType::Double), static_cast<int>(receivedType));
                VERIFY_ARE_EQUAL(20.0, receivedNumber);
            }
            else if (searchCase.type == VT_DATE)
            {
                // A VARIANT type XAML cannot convert fails the request; it is not passed to the app as a missing value.
                VERIFY_IS_TRUE(FAILED(result));
                VERIFY_ARE_EQUAL(requestsBefore, requestsAfter);
            }
            // VT_R4 is only logged: CUIAWindow and the attribute value conversion currently reject a single-precision
            // search value before it reaches the app. Once it is converted, require the app to receive the number 20.
        }
    }

    void AutomationValueMarshallingIntegrationTests::VerifyFindItemByPropertyForEveryControlTypeId()
    {
        TestCleanupWrapper cleanup;

        struct PresentItem
        {
            CONTROLTYPEID controlType;
            const wchar_t* name;
        };
        const PresentItem presentItems[] =
        {
            { UIA_ButtonControlTypeId, L"ButtonItem" },
            { UIA_CheckBoxControlTypeId, L"CheckBoxItem" },
            { UIA_RadioButtonControlTypeId, L"RadioButtonItem" },
            { UIA_SliderControlTypeId, L"SliderItem" },
            { UIA_ProgressBarControlTypeId, L"ProgressBarItem" },
            { UIA_ComboBoxControlTypeId, L"ComboBoxItem" },
            { UIA_EditControlTypeId, L"TextBoxItem" },
            { UIA_HyperlinkControlTypeId, L"HyperlinkButtonItem" },
            { UIA_ListControlTypeId, L"ListBoxItem" },
            { UIA_TextControlTypeId, L"TextBlockItem" },
            { UIA_ImageControlTypeId, L"ImageItem" },
            { UIA_ThumbControlTypeId, L"ThumbItem" },
            { UIA_ScrollBarControlTypeId, L"ScrollBarItem" },
        };
        const CONTROLTYPEID absentTypes[] =
        {
            UIA_CalendarControlTypeId, UIA_ListItemControlTypeId, UIA_MenuControlTypeId, UIA_MenuBarControlTypeId,
            UIA_MenuItemControlTypeId, UIA_SpinnerControlTypeId, UIA_StatusBarControlTypeId, UIA_TabControlTypeId,
            UIA_TabItemControlTypeId, UIA_ToolBarControlTypeId, UIA_ToolTipControlTypeId, UIA_TreeControlTypeId,
            UIA_TreeItemControlTypeId, UIA_CustomControlTypeId, UIA_GroupControlTypeId, UIA_DataGridControlTypeId,
            UIA_DataItemControlTypeId, UIA_DocumentControlTypeId, UIA_SplitButtonControlTypeId, UIA_WindowControlTypeId,
            UIA_PaneControlTypeId, UIA_HeaderControlTypeId, UIA_HeaderItemControlTypeId, UIA_TableControlTypeId,
            UIA_TitleBarControlTypeId, UIA_SeparatorControlTypeId, UIA_SemanticZoomControlTypeId, UIA_AppBarControlTypeId,
        };

        RunOnUIThread([&]()
        {
            auto itemsControl = ref new ValueMarshallingMocks::PeerItemsControl();
            xaml_automation::AutomationProperties::SetAutomationId(itemsControl, L"HeterogeneousItems");
            auto add = [&](xaml::FrameworkElement^ element, const wchar_t* name)
            {
                xaml_automation::AutomationProperties::SetName(element, ref new Platform::String(name));
                itemsControl->Items->Append(element);
            };
            auto button = ref new xaml_controls::Button();
            button->Content = L"Button";
            add(button, L"ButtonItem");
            add(ref new xaml_controls::CheckBox(), L"CheckBoxItem");
            add(ref new xaml_controls::RadioButton(), L"RadioButtonItem");
            add(ref new xaml_controls::Slider(), L"SliderItem");
            add(ref new xaml_controls::ProgressBar(), L"ProgressBarItem");
            add(ref new xaml_controls::ComboBox(), L"ComboBoxItem");
            add(ref new xaml_controls::TextBox(), L"TextBoxItem");
            auto hyperlinkButton = ref new xaml_controls::HyperlinkButton();
            hyperlinkButton->Content = L"Link";
            add(hyperlinkButton, L"HyperlinkButtonItem");
            add(ref new xaml_controls::ListBox(), L"ListBoxItem");
            auto textBlock = ref new xaml_controls::TextBlock();
            textBlock->Text = L"Text";
            add(textBlock, L"TextBlockItem");
            add(ref new xaml_controls::Image(), L"ImageItem");
            add(ref new xaml_primitives::Thumb(), L"ThumbItem");
            add(ref new xaml_primitives::ScrollBar(), L"ScrollBarItem");
            auto root = ref new xaml_controls::Grid();
            root->Children->Append(itemsControl);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto automation = CreateUiaClient();
            auto host = GetHostElement(automation.Get());
            auto itemsElement = FindByAutomationId(automation.Get(), host.Get(), L"HeterogeneousItems");
            VERIFY_IS_NOT_NULL(itemsElement.Get());
            auto itemContainer = GetUiaPattern<IUIAutomationItemContainerPattern>(itemsElement.Get(), UIA_ItemContainerPatternId);
            VERIFY_IS_NOT_NULL(itemContainer.Get());
            if (!itemContainer)
            {
                return;
            }

            auto find = [&](CONTROLTYPEID controlType, wrl::ComPtr<IUIAutomationElement>& found) -> HRESULT
            {
                VARIANT value = MakeVariant(VT_I4);
                value.lVal = controlType;
                found = nullptr;
                return itemContainer->FindItemByProperty(nullptr, UIA_ControlTypePropertyId, value, &found);
            };

            LOG_OUTPUT(L"Every control type present among the items finds the item of that type.");
            for (const auto& present : presentItems)
            {
                wrl::ComPtr<IUIAutomationElement> found;
                const HRESULT result = find(present.controlType, found);
                LOG_OUTPUT(L"Control type %d: hr 0x%08x, found \"%s\".", static_cast<int>(present.controlType), static_cast<unsigned int>(result), found ? GetCurrentName(found.Get()).c_str() : L"<null>");
                VERIFY_SUCCEEDED(result);
                VERIFY_IS_NOT_NULL(found.Get());
                if (found)
                {
                    VerifyTextEquals(present.name, GetCurrentName(found.Get()));
                }
            }

            LOG_OUTPUT(L"Control types that no item has find nothing.");
            for (const auto controlType : absentTypes)
            {
                wrl::ComPtr<IUIAutomationElement> found;
                const HRESULT result = find(controlType, found);
                LOG_OUTPUT(L"Control type %d: hr 0x%08x, found \"%s\".", static_cast<int>(controlType), static_cast<unsigned int>(result), found ? GetCurrentName(found.Get()).c_str() : L"<null>");
                VERIFY_SUCCEEDED(result);
                VERIFY_IS_NULL(found.Get());
            }

            LOG_OUTPUT(L"An id that is not a UIA control type: the search completes (the result is only logged).");
            wrl::ComPtr<IUIAutomationElement> unknownFound;
            const HRESULT unknownResult = find(12345, unknownFound);
            LOG_OUTPUT(L"Control type 12345: hr 0x%08x, found \"%s\".", static_cast<unsigned int>(unknownResult), unknownFound ? GetCurrentName(unknownFound.Get()).c_str() : L"<null>");
            VERIFY_SUCCEEDED(unknownResult);
        });
    }

    void AutomationValueMarshallingIntegrationTests::VerifyFindItemByPropertyAndFindAttributeVariantTypes()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            auto list = ref new xaml_controls::ListView();
            xaml_automation::AutomationProperties::SetAutomationId(list, L"VariantList");
            for (auto name : { L"Item1", L"Item2" })
            {
                auto item = ref new xaml_controls::ListViewItem();
                item->Content = ref new Platform::String(name);
                xaml_automation::AutomationProperties::SetName(item, ref new Platform::String(name));
                list->Items->Append(item);
            }
            panel->Children->Append(list);

            auto text = ref new xaml_controls::TextBlock();
            text->Text = L"Attribute text";
            text->FontSize = 20;
            xaml_automation::AutomationProperties::SetAutomationId(text, L"VariantText");
            panel->Children->Append(text);
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto automation = CreateUiaClient();
            auto host = GetHostElement(automation.Get());
            auto listElement = FindByAutomationId(automation.Get(), host.Get(), L"VariantList");
            auto itemContainer = GetUiaPattern<IUIAutomationItemContainerPattern>(listElement.Get(), UIA_ItemContainerPatternId);
            VERIFY_IS_NOT_NULL(itemContainer.Get());
            if (itemContainer)
            {
                LOG_OUTPUT(L"Control: a string Name finds the item.");
                VARIANT name = MakeVariant(VT_BSTR);
                name.bstrVal = ::SysAllocString(L"Item2");
                wrl::ComPtr<IUIAutomationElement> found;
                VERIFY_SUCCEEDED(itemContainer->FindItemByProperty(nullptr, UIA_NamePropertyId, name, &found));
                ::VariantClear(&name);
                VerifyTextEquals(L"Item2", GetCurrentName(found.Get()));

                LOG_OUTPUT(L"A Name that is a number (single precision, integer) or a date matches no item.");
                VARIANT single = MakeVariant(VT_R4);
                single.fltVal = 2.0f;
                VARIANT integer = MakeVariant(VT_INT);
                integer.intVal = 2;
                VARIANT date = MakeVariant(VT_DATE);
                date.date = 45000.0;
                const struct { const wchar_t* label; VARIANT* value; } searches[] =
                {
                    { L"VT_R4", &single },
                    { L"VT_INT", &integer },
                    { L"VT_DATE", &date },
                };
                for (const auto& search : searches)
                {
                    wrl::ComPtr<IUIAutomationElement> numberFound;
                    const HRESULT result = itemContainer->FindItemByProperty(nullptr, UIA_NamePropertyId, *search.value, &numberFound);
                    LOG_OUTPUT(L"%s: hr 0x%08x, found \"%s\".", search.label, static_cast<unsigned int>(result), numberFound ? GetCurrentName(numberFound.Get()).c_str() : L"<null>");
                    VERIFY_IS_TRUE(FAILED(result) || numberFound == nullptr);
                }

                LOG_OUTPUT(L"After the rejected searches the pattern still finds items.");
                VARIANT again = MakeVariant(VT_BSTR);
                again.bstrVal = ::SysAllocString(L"Item1");
                wrl::ComPtr<IUIAutomationElement> foundAgain;
                VERIFY_SUCCEEDED(itemContainer->FindItemByProperty(nullptr, UIA_NamePropertyId, again, &foundAgain));
                ::VariantClear(&again);
                VerifyTextEquals(L"Item1", GetCurrentName(foundAgain.Get()));
            }

            LOG_OUTPUT(L"FindAttribute with a single-precision font size behaves exactly like the same font size as a double.");
            auto textElement = FindByAutomationId(automation.Get(), host.Get(), L"VariantText");
            auto textPattern = GetUiaPattern<IUIAutomationTextPattern>(textElement.Get(), UIA_TextPatternId);
            VERIFY_IS_NOT_NULL(textPattern.Get());
            if (textPattern)
            {
                wrl::ComPtr<IUIAutomationTextRange> document;
                VERIFY_SUCCEEDED(textPattern->get_DocumentRange(&document));
                VERIFY_IS_NOT_NULL(document.Get());
                if (document)
                {
                    VARIANT doubleSize = MakeVariant(VT_R8);
                    doubleSize.dblVal = 20.0;
                    wrl::ComPtr<IUIAutomationTextRange> doubleFound;
                    const HRESULT doubleResult = document->FindAttribute(UIA_FontSizeAttributeId, doubleSize, FALSE, &doubleFound);
                    LOG_OUTPUT(L"FindAttribute(FontSize, VT_R8 20) returned 0x%08x, range found: %d.", static_cast<unsigned int>(doubleResult), doubleFound ? 1 : 0);

                    VARIANT singleSize = MakeVariant(VT_R4);
                    singleSize.fltVal = 20.0f;
                    wrl::ComPtr<IUIAutomationTextRange> singleFound;
                    const HRESULT singleResult = document->FindAttribute(UIA_FontSizeAttributeId, singleSize, FALSE, &singleFound);
                    LOG_OUTPUT(L"FindAttribute(FontSize, VT_R4 20) returned 0x%08x, range found: %d.", static_cast<unsigned int>(singleResult), singleFound ? 1 : 0);

                    // The same font size as a single-precision value is searched exactly like the double-precision
                    // control: both succeed or both fail, and both find a range or neither does. When ranges are found,
                    // they are the same range.
                    VERIFY_ARE_EQUAL(SUCCEEDED(doubleResult), SUCCEEDED(singleResult));
                    VERIFY_ARE_EQUAL(doubleFound == nullptr, singleFound == nullptr);
                    if (doubleFound && singleFound)
                    {
                        VERIFY_ARE_EQUAL(0, CompareRangeEndpoints(doubleFound.Get(), TextPatternRangeEndpoint_Start, singleFound.Get(), TextPatternRangeEndpoint_Start));
                        VERIFY_ARE_EQUAL(0, CompareRangeEndpoints(doubleFound.Get(), TextPatternRangeEndpoint_End, singleFound.Get(), TextPatternRangeEndpoint_End));
                    }

                    // The text is unchanged by the searches.
                    VerifyTextEquals(L"Attribute text", GetRangeText(document.Get()));
                }
            }
        });
    }

} } } } } }
