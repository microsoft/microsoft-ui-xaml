// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <TextRangeAdapterDirectApiIntegrationTests.h>
#include <TestCleanupWrapper.h>
#include <UiaCoverageTestHelpers.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Automation::UiaCoverage;
using namespace test_infra;

#pragma warning(push)
#pragma warning(disable: 4100) // Unreferenced parameters are legal for formal interface implementations.

namespace DirectTextRangeMocks
{
    namespace xap = ::Microsoft::UI::Xaml::Automation::Provider;
    using TextUnit = ::Microsoft::UI::Xaml::Automation::Text::TextUnit;
    using TextEndpoint = ::Microsoft::UI::Xaml::Automation::Text::TextPatternRangeEndpoint;

    // A text range implemented by the app; XAML ranges cannot compare themselves with it. Counts the calls it receives
    // through the methods a XAML range could use while comparing or moving against it.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class ForeignTextRange sealed : public xap::ITextRangeProvider
    {
    internal:
        int CallCount() { return m_calls; }

    public:
        virtual xap::ITextRangeProvider^ Clone() { ++m_calls; return ref new ForeignTextRange(); }
        virtual bool Compare(xap::ITextRangeProvider^ textRangeProvider) { ++m_calls; return textRangeProvider == this; }
        virtual int CompareEndpoints(TextEndpoint endpoint, xap::ITextRangeProvider^ textRangeProvider, TextEndpoint targetEndpoint) { ++m_calls; return 0; }
        virtual void ExpandToEnclosingUnit(TextUnit unit) {}
        virtual xap::ITextRangeProvider^ FindAttribute(int attributeId, Platform::Object^ value, bool backward) { return nullptr; }
        virtual xap::ITextRangeProvider^ FindText(Platform::String^ text, bool backward, bool ignoreCase) { return nullptr; }
        virtual Platform::Object^ GetAttributeValue(int attributeId) { return nullptr; }
        virtual void GetBoundingRectangles(Platform::Array<double>^* returnValue) { *returnValue = ref new Platform::Array<double>(0); }
        virtual xap::IRawElementProviderSimple^ GetEnclosingElement() { return nullptr; }
        virtual Platform::String^ GetText(int maxLength) { ++m_calls; return L"foreign"; }
        virtual int Move(TextUnit unit, int count) { return 0; }
        virtual int MoveEndpointByUnit(TextEndpoint endpoint, TextUnit unit, int count) { return 0; }
        virtual void MoveEndpointByRange(TextEndpoint endpoint, xap::ITextRangeProvider^ textRangeProvider, TextEndpoint targetEndpoint) { ++m_calls; }
        virtual void Select() {}
        virtual void AddToSelection() {}
        virtual void RemoveFromSelection() {}
        virtual void ScrollIntoView(bool alignToTop) {}
        virtual Platform::Array<xap::IRawElementProviderSimple^>^ GetChildren() { return ref new Platform::Array<xap::IRawElementProviderSimple^>(0); }

    private:
        int m_calls = 0;
    };

    // Maps a provider returned by a XAML text range back to its automation peer through the protected
    // AutomationPeer.PeerFromProvider.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class ProviderResolverPeer sealed : public xaml_automation_peers::FrameworkElementAutomationPeer
    {
    internal:
        ProviderResolverPeer(xaml::FrameworkElement^ owner) : xaml_automation_peers::FrameworkElementAutomationPeer(owner) {}

        xaml_automation_peers::AutomationPeer^ Resolve(xap::IRawElementProviderSimple^ provider)
        {
            return PeerFromProvider(provider);
        }
    };
}

#pragma warning(pop)

namespace
{
    namespace docs = ::Microsoft::UI::Xaml::Documents;
    namespace xap = ::Microsoft::UI::Xaml::Automation::Provider;
    using TextEndpoint = ::Microsoft::UI::Xaml::Automation::Text::TextPatternRangeEndpoint;

    // ITextRangeProvider, from the Microsoft.UI.Xaml metadata.
    const GUID c_iidITextRangeProvider = { 0x84210361, 0x6CE2, 0x5084, { 0xBF, 0x3B, 0x28, 0xAF, 0xA6, 0xE9, 0x85, 0x1F } };

    docs::Run^ MakeRun(const wchar_t* text)
    {
        auto run = ref new docs::Run();
        run->Text = ref new Platform::String(text);
        return run;
    }

    // A TextBlock with a Hyperlink in the middle of its text.
    xaml_controls::TextBlock^ CreateTextBlock()
    {
        auto textBlock = ref new xaml_controls::TextBlock();
        textBlock->Inlines->Append(MakeRun(L"Alpha "));
        auto link = ref new docs::Hyperlink();
        link->Inlines->Append(MakeRun(L"Link"));
        xaml_automation::AutomationProperties::SetAutomationId(link, L"LinkChild");
        textBlock->Inlines->Append(link);
        textBlock->Inlines->Append(MakeRun(L" Omega"));
        return textBlock;
    }

    // The document range of the TextBlock's Text pattern, as app code sees it. Must run on the UI thread.
    xap::ITextRangeProvider^ GetDocumentRange(xaml_controls::TextBlock^ textBlock)
    {
        auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(textBlock);
        VERIFY_IS_NOT_NULL(peer);
        if (!peer)
        {
            return nullptr;
        }
        auto textProvider = dynamic_cast<xap::ITextProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::Text));
        VERIFY_IS_NOT_NULL(textProvider);
        if (!textProvider)
        {
            return nullptr;
        }
        // Callers skip their range checks when there is no range, so a missing document range must fail here.
        auto document = textProvider->DocumentRange;
        VERIFY_IS_NOT_NULL(document);
        return document;
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace TextRange {

    bool TextRangeAdapterDirectApiIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool TextRangeAdapterDirectApiIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool TextRangeAdapterDirectApiIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void TextRangeAdapterDirectApiIntegrationTests::VerifyDirectRangeCompareMoveAndChildren()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::TextBlock^ textBlock = nullptr;
        auto release = wil::scope_exit([&]()
        {
            RunOnUIThread([&]() { textBlock = nullptr; });
        });

        RunOnUIThread([&]()
        {
            textBlock = CreateTextBlock();
            TestServices::WindowHelper->WindowContent = textBlock;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto document = GetDocumentRange(textBlock);
            if (!document)
            {
                return;
            }
            VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"Alpha Link Omega", document->GetText(-1)));

            LOG_OUTPUT(L"A clone compares equal to its source, endpoint by endpoint.");
            auto clone = document->Clone();
            VERIFY_IS_NOT_NULL(clone);
            VERIFY_IS_TRUE(document->Compare(clone));
            VERIFY_ARE_EQUAL(0, document->CompareEndpoints(TextEndpoint::Start, clone, TextEndpoint::Start));
            VERIFY_ARE_EQUAL(0, document->CompareEndpoints(TextEndpoint::End, clone, TextEndpoint::End));
            VERIFY_IS_GREATER_THAN(document->CompareEndpoints(TextEndpoint::End, clone, TextEndpoint::Start), 0);
            VERIFY_IS_LESS_THAN(document->CompareEndpoints(TextEndpoint::Start, clone, TextEndpoint::End), 0);

            LOG_OUTPUT(L"Collapsing the clone to its start makes it empty and different from the document.");
            clone->MoveEndpointByRange(TextEndpoint::End, clone, TextEndpoint::Start);
            VERIFY_ARE_EQUAL(0, clone->CompareEndpoints(TextEndpoint::Start, clone, TextEndpoint::End));
            VERIFY_ARE_EQUAL(0, clone->CompareEndpoints(TextEndpoint::End, document, TextEndpoint::Start));
            VERIFY_IS_FALSE(document->Compare(clone));
            VERIFY_IS_FALSE(clone->Compare(document));
            VERIFY_IS_TRUE(clone->GetText(-1) == nullptr || clone->GetText(-1)->Length() == 0);

            LOG_OUTPUT(L"Moving the clone's end to the document's end makes them equal again.");
            clone->MoveEndpointByRange(TextEndpoint::End, document, TextEndpoint::End);
            VERIFY_IS_TRUE(document->Compare(clone));

            LOG_OUTPUT(L"The document range's only child is the provider of the Hyperlink.");
            auto children = document->GetChildren();
            VERIFY_IS_NOT_NULL(children);
            if (children)
            {
                VERIFY_ARE_EQUAL(1u, children->Length);
                if (children->Length > 0)
                {
                    VERIFY_IS_NOT_NULL(children[0]);
                    auto resolver = ref new DirectTextRangeMocks::ProviderResolverPeer(textBlock);
                    auto childPeer = resolver->Resolve(children[0]);
                    VERIFY_IS_NOT_NULL(childPeer);
                    if (childPeer)
                    {
                        VERIFY_ARE_EQUAL(xaml_automation_peers::AutomationControlType::Hyperlink, childPeer->GetAutomationControlType());
                        VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"LinkChild", childPeer->GetAutomationId()));
                    }
                }
            }
        });
    }

    void TextRangeAdapterDirectApiIntegrationTests::VerifyDirectRangeOperationsRejectForeignRanges()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::TextBlock^ textBlock = nullptr;
        auto release = wil::scope_exit([&]()
        {
            RunOnUIThread([&]() { textBlock = nullptr; });
        });

        RunOnUIThread([&]()
        {
            textBlock = CreateTextBlock();
            TestServices::WindowHelper->WindowContent = textBlock;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto document = GetDocumentRange(textBlock);
            if (!document)
            {
                return;
            }
            auto snapshot = document->Clone();
            auto foreign = ref new DirectTextRangeMocks::ForeignTextRange();

            bool compared = true;
            VERIFY_ARE_EQUAL(E_INVALIDARG, CaptureHResult([&]() { compared = document->Compare(foreign); }));
            // The rejected call produced no result.
            VERIFY_IS_TRUE(compared);
            int comparison = 42;
            VERIFY_ARE_EQUAL(E_INVALIDARG, CaptureHResult([&]() { comparison = document->CompareEndpoints(TextEndpoint::Start, foreign, TextEndpoint::End); }));
            VERIFY_ARE_EQUAL(42, comparison);
            VERIFY_ARE_EQUAL(E_INVALIDARG, CaptureHResult([&]() { document->MoveEndpointByRange(TextEndpoint::Start, foreign, TextEndpoint::End); }));

            LOG_OUTPUT(L"The rejected calls left the range unchanged.");
            VERIFY_IS_TRUE(document->Compare(snapshot));
            VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"Alpha Link Omega", document->GetText(-1)));
            // The foreign range itself was not used either.
            VERIFY_ARE_EQUAL(0, foreign->CallCount());
        });
    }

    void TextRangeAdapterDirectApiIntegrationTests::VerifyTextRangeInterfacesAndCloneIndependence()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::TextBlock^ textBlock = nullptr;
        auto release = wil::scope_exit([&]()
        {
            RunOnUIThread([&]() { textBlock = nullptr; });
        });

        RunOnUIThread([&]()
        {
            textBlock = CreateTextBlock();
            TestServices::WindowHelper->WindowContent = textBlock;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto document = GetDocumentRange(textBlock);
            if (!document)
            {
                return;
            }

            LOG_OUTPUT(L"The range reports ITextRangeProvider among its queryable interfaces.");
            const auto iids = GetQueryableIids(reinterpret_cast<IInspectable*>(document));
            VERIFY_IS_TRUE(ContainsIid(iids, c_iidITextRangeProvider));

            LOG_OUTPUT(L"A clone is a separate range: changing it leaves the original unchanged.");
            auto clone = document->Clone();
            VERIFY_IS_NOT_NULL(clone);
            if (!clone)
            {
                return;
            }
            VERIFY_IS_FALSE(AreSameObject(document, clone));
            VERIFY_IS_TRUE(ContainsIid(GetQueryableIids(reinterpret_cast<IInspectable*>(clone)), c_iidITextRangeProvider));
            VERIFY_IS_TRUE(document->Compare(clone));

            // Collapse the clone to the start of the document.
            clone->MoveEndpointByRange(TextEndpoint::End, clone, TextEndpoint::Start);
            VERIFY_ARE_EQUAL(0, clone->CompareEndpoints(TextEndpoint::Start, clone, TextEndpoint::End));
            VERIFY_IS_FALSE(document->Compare(clone));
            VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"Alpha Link Omega", document->GetText(-1)));
            VERIFY_IS_GREATER_THAN(document->CompareEndpoints(TextEndpoint::End, document, TextEndpoint::Start), 0);

            // Collapse the original to its end; the clone keeps its own position.
            document->MoveEndpointByRange(TextEndpoint::Start, document, TextEndpoint::End);
            VERIFY_ARE_EQUAL(0, document->CompareEndpoints(TextEndpoint::Start, document, TextEndpoint::End));
            VERIFY_IS_LESS_THAN(clone->CompareEndpoints(TextEndpoint::Start, document, TextEndpoint::Start), 0);
        });
    }

    void TextRangeAdapterDirectApiIntegrationTests::VerifyTextProviderInterfacesAndAttachedProperties()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::TextBlock^ textBlock = nullptr;
        auto release = wil::scope_exit([&]()
        {
            RunOnUIThread([&]() { textBlock = nullptr; });
        });

        RunOnUIThread([&]()
        {
            textBlock = CreateTextBlock();
            TestServices::WindowHelper->WindowContent = textBlock;
        });
        TestServices::WindowHelper->WaitForIdle();

        bool hasPeer = false;
        bool hasTextProvider = false;
        bool hasTextProviderIid = false;
        bool isDependencyObject = false;
        Platform::String^ nameReadBack = nullptr;
        Platform::String^ helpTextReadBack = nullptr;
        RunOnUIThread([&]()
        {
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(textBlock);
            hasPeer = peer != nullptr;
            auto pattern = peer ? peer->GetPattern(xaml_automation_peers::PatternInterface::Text) : nullptr;
            hasTextProvider = dynamic_cast<xap::ITextProvider^>(pattern) != nullptr;
            if (!hasTextProvider)
            {
                return;
            }

            // GetQueryableIids also checks that every reported interface can be queried.
            hasTextProviderIid = ContainsIid(GetQueryableIids(reinterpret_cast<IInspectable*>(pattern)), __uuidof(xap::ITextProvider^));

            // The pattern object is a DependencyObject: attached automation properties can be stored on it.
            auto patternObject = dynamic_cast<xaml::DependencyObject^>(pattern);
            isDependencyObject = patternObject != nullptr;
            if (patternObject)
            {
                xaml_automation::AutomationProperties::SetName(patternObject, L"Pattern name");
                patternObject->SetValue(xaml_automation::AutomationProperties::HelpTextProperty, L"Pattern help");
                nameReadBack = xaml_automation::AutomationProperties::GetName(patternObject);
                helpTextReadBack = dynamic_cast<Platform::String^>(patternObject->GetValue(xaml_automation::AutomationProperties::HelpTextProperty));
            }
        });

        VERIFY_IS_TRUE(hasPeer);
        VERIFY_IS_TRUE(hasTextProvider);
        LOG_OUTPUT(L"The Text pattern object reports ITextProvider among its queryable interfaces: %d", hasTextProviderIid);
        VERIFY_IS_TRUE(hasTextProviderIid);
        VERIFY_IS_TRUE(isDependencyObject);
        VERIFY_IS_NOT_NULL(nameReadBack);
        VERIFY_IS_NOT_NULL(helpTextReadBack);
        VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"Pattern name", nameReadBack));
        VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"Pattern help", helpTextReadBack));
    }

} } } } } }
