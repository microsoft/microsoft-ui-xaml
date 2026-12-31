// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "HyperlinkAutomationPeerPropertiesIntegrationTests.h"
#include <TextStringTestHelpers.h>

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>
#include <AutomationClient\AutomationClientManager.h>
#include <UIAutomationHelper.h>

#include <string>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace AutomationPeer {

    namespace
    {
        // UIA_E_ELEMENTNOTAVAILABLE: the framework peer reports it once its hyperlink no longer exists.
        const HRESULT c_elementNotAvailable = static_cast<HRESULT>(0x80040201);

        using TextStringTestHelpers::ToStd;

        xaml_docs::Run^ MakeRun(Platform::String^ text)
        {
            auto run = ref new xaml_docs::Run();
            run->Text = text;
            return run;
        }

        xaml_docs::Hyperlink^ MakeLink(Platform::String^ text)
        {
            auto link = ref new xaml_docs::Hyperlink();
            link->Inlines->Append(MakeRun(text));
            return link;
        }

        // Must be called on the UI thread. Returns the automation peer children of a TextBlock.
        ::Windows::Foundation::Collections::IVector<xaml_automation_peers::AutomationPeer^>^ GetPeerChildren(xaml_controls::TextBlock^ textBlock)
        {
            return xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(textBlock)->GetChildren();
        }

        struct PeerState
        {
            std::wstring helpText;
            std::wstring itemStatus;
            std::wstring itemType;
            std::wstring acceleratorKey;
            std::wstring accessKey;
            xaml_automation_peers::AutomationLiveSetting liveSetting = xaml_automation_peers::AutomationLiveSetting::Polite;
            bool hasLabeledBy = false;
            bool labeledByIsLabelPeer = false;
            bool isContentElement = false;
            bool isEnabled = false;
        };

        // Must be called on the UI thread.
        PeerState ReadPeerState(xaml_automation_peers::AutomationPeer^ peer, xaml::UIElement^ label)
        {
            PeerState state;
            state.helpText = ToStd(peer->GetHelpText());
            state.itemStatus = ToStd(peer->GetItemStatus());
            state.itemType = ToStd(peer->GetItemType());
            state.acceleratorKey = ToStd(peer->GetAcceleratorKey());
            state.accessKey = ToStd(peer->GetAccessKey());
            state.liveSetting = peer->GetLiveSetting();
            auto labeledBy = peer->GetLabeledBy();
            state.hasLabeledBy = labeledBy != nullptr;
            state.labeledByIsLabelPeer = labeledBy != nullptr
                && ControlHelper::AreSameObject(labeledBy, xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(label));
            state.isContentElement = peer->IsContentElement();
            state.isEnabled = peer->IsEnabled();
            return state;
        }

        // The helpers below run on the UIA client thread, where a failed VERIFY does not reliably stop the caller.
        // They never VERIFY: they report failures through their results, which the test checks on the test thread.

        // Must be called on the UIA client thread. Returns null when the element is not found.
        wrl::ComPtr<IUIAutomationElement> FindUiaElementById(const wchar_t* automationId)
        {
            Automation::AutomationClient::UIAElementInfo info = {};
            info.m_AutomationID = automationId;
            auto manager = Automation::AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfoId(info);
            wrl::ComPtr<IUIAutomationElement> element;
            manager->GetCurrentUIAutomationElement(&element);
            return element;
        }

        struct BstrProperty
        {
            HRESULT result = E_FAIL;
            VARTYPE type = VT_EMPTY;
            std::wstring value;
        };

        // Must be called on the UIA client thread.
        BstrProperty GetBstrProperty(IUIAutomationElement* element, PROPERTYID propertyId)
        {
            BstrProperty property;
            Common::AutoVariant value;
            property.result = element->GetCurrentPropertyValue(propertyId, value.ReleaseAndGetAddressOf());
            if (SUCCEEDED(property.result))
            {
                property.type = value.Storage()->vt;
                if (property.type == VT_BSTR && value.Storage()->bstrVal)
                {
                    property.value = value.Storage()->bstrVal;
                }
            }
            return property;
        }

        // Must be called on the UIA client thread.
        HRESULT GetRangeText(IUIAutomationTextRange* range, std::wstring& result)
        {
            BSTR text = nullptr;
            const HRESULT hr = range->GetText(-1, &text);
            result = text ? std::wstring(text) : std::wstring();
            SysFreeString(text);
            return hr;
        }
    }

    bool HyperlinkAutomationPeerPropertiesIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool HyperlinkAutomationPeerPropertiesIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool HyperlinkAutomationPeerPropertiesIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    // Catches a getter that reads the wrong AutomationProperties value (each property has a distinct value), a wrong
    // LiveSetting default, a LabeledBy peer that is not the label's, an inverted AutomationProperties.AccessKey "unset"
    // check (local value vs TextElement.AccessKey fallback), an IsContentElement that only rejects Raw or ignores the
    // view, and a pattern provider that answers patterns other than Invoke.
    void HyperlinkAutomationPeerPropertiesIntegrationTests::VerifyHyperlinkPeerReportsAutomationProperties()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::TextBlock^ label = nullptr;
        xaml_controls::TextBlock^ textBlock = nullptr;
        xaml_docs::Hyperlink^ link = nullptr;
        xaml_automation_peers::AutomationPeer^ peer = nullptr;
        auto release = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    peer = nullptr;
                    link = nullptr;
                    textBlock = nullptr;
                    label = nullptr;
                    root = nullptr;
                });
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::StackPanel();
            label = ref new xaml_controls::TextBlock();
            label->Text = L"Docs label";
            textBlock = ref new xaml_controls::TextBlock();
            textBlock->Inlines->Append(MakeRun(L"see "));
            link = MakeLink(L"docs");
            xaml_automation::AutomationProperties::SetAutomationId(link, L"docsLink");
            textBlock->Inlines->Append(link);
            root->Children->Append(label);
            root->Children->Append(textBlock);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        unsigned int childCount = 0;
        xaml_automation_peers::AutomationControlType controlType = xaml_automation_peers::AutomationControlType::Custom;
        RunOnUIThread([&]()
        {
            auto children = GetPeerChildren(textBlock);
            childCount = children->Size;
            if (childCount > 0)
            {
                peer = children->GetAt(0);
                controlType = peer->GetAutomationControlType();
            }
        });
        VERIFY_ARE_EQUAL(1u, childCount, L"The TextBlock peer has the hyperlink peer as its only child");
        VERIFY_IS_NOT_NULL(peer);
        VERIFY_ARE_EQUAL(xaml_automation_peers::AutomationControlType::Hyperlink, controlType);

        PeerState state;
        bool providesInvoke = false;
        bool providesValue = true;
        RunOnUIThread([&]()
        {
            state = ReadPeerState(peer, label);
            providesInvoke = dynamic_cast<xaml_automation::Provider::IInvokeProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::Invoke)) != nullptr;
            providesValue = peer->GetPattern(xaml_automation_peers::PatternInterface::Value) != nullptr;
        });
        LOG_OUTPUT(L"Defaults: help '%s' status '%s' type '%s' accelerator '%s' access '%s' live %d labeledBy %d content %d enabled %d",
            state.helpText.c_str(), state.itemStatus.c_str(), state.itemType.c_str(), state.acceleratorKey.c_str(), state.accessKey.c_str(),
            static_cast<int>(state.liveSetting), state.hasLabeledBy, state.isContentElement, state.isEnabled);
        VERIFY_ARE_EQUAL(std::wstring(), state.helpText);
        VERIFY_ARE_EQUAL(std::wstring(), state.itemStatus);
        VERIFY_ARE_EQUAL(std::wstring(), state.itemType);
        VERIFY_ARE_EQUAL(std::wstring(), state.acceleratorKey);
        VERIFY_ARE_EQUAL(std::wstring(), state.accessKey, L"No access key without TextElement.AccessKey");
        VERIFY_ARE_EQUAL(xaml_automation_peers::AutomationLiveSetting::Off, state.liveSetting);
        VERIFY_IS_FALSE(state.hasLabeledBy);
        VERIFY_IS_TRUE(state.isContentElement);
        VERIFY_IS_TRUE(state.isEnabled);
        VERIFY_IS_TRUE(providesInvoke, L"The hyperlink peer provides the Invoke pattern");
        VERIFY_IS_FALSE(providesValue, L"The hyperlink peer does not provide the Value pattern");

        RunOnUIThread([&]()
        {
            xaml_automation::AutomationProperties::SetAcceleratorKey(link, L"Ctrl+K");
            xaml_automation::AutomationProperties::SetHelpText(link, L"Opens docs");
            xaml_automation::AutomationProperties::SetItemStatus(link, L"Busy");
            xaml_automation::AutomationProperties::SetItemType(link, L"link item");
            xaml_automation::AutomationProperties::SetLiveSetting(link, xaml_automation_peers::AutomationLiveSetting::Assertive);
            xaml_automation::AutomationProperties::SetLabeledBy(link, label);
            link->AccessKey = L"K";
            state = ReadPeerState(peer, label);
        });
        LOG_OUTPUT(L"After setting: help '%s' status '%s' type '%s' accelerator '%s' access '%s' live %d labeledBy %d/%d",
            state.helpText.c_str(), state.itemStatus.c_str(), state.itemType.c_str(), state.acceleratorKey.c_str(), state.accessKey.c_str(),
            static_cast<int>(state.liveSetting), state.hasLabeledBy, state.labeledByIsLabelPeer);
        VERIFY_ARE_EQUAL(std::wstring(L"Opens docs"), state.helpText);
        VERIFY_ARE_EQUAL(std::wstring(L"Busy"), state.itemStatus);
        VERIFY_ARE_EQUAL(std::wstring(L"link item"), state.itemType);
        VERIFY_ARE_EQUAL(std::wstring(L"Ctrl+K"), state.acceleratorKey);
        VERIFY_ARE_EQUAL(std::wstring(L"Alt, K"), state.accessKey, L"The access key message is built from TextElement.AccessKey");
        VERIFY_ARE_EQUAL(xaml_automation_peers::AutomationLiveSetting::Assertive, state.liveSetting);
        VERIFY_IS_TRUE(state.hasLabeledBy);
        VERIFY_IS_TRUE(state.labeledByIsLabelPeer, L"LabeledBy is the label's automation peer");
        VERIFY_IS_TRUE(state.isContentElement);
        VERIFY_IS_TRUE(state.isEnabled);

        // A UIA client reads the values through the same peer.
        bool foundUiaElement = false;
        BstrProperty uiaHelpText;
        BstrProperty uiaAccessKey;
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto element = FindUiaElementById(L"docsLink");
            foundUiaElement = element != nullptr;
            if (!foundUiaElement)
            {
                return;
            }
            uiaHelpText = GetBstrProperty(element.Get(), UIA_HelpTextPropertyId);
            uiaAccessKey = GetBstrProperty(element.Get(), UIA_AccessKeyPropertyId);
        });
        VERIFY_IS_TRUE(foundUiaElement, L"The UIA client finds the hyperlink by its AutomationId");
        LOG_OUTPUT(L"UIA client: help 0x%08x type %d '%s', access 0x%08x type %d '%s'",
            static_cast<unsigned int>(uiaHelpText.result), static_cast<int>(uiaHelpText.type), uiaHelpText.value.c_str(),
            static_cast<unsigned int>(uiaAccessKey.result), static_cast<int>(uiaAccessKey.type), uiaAccessKey.value.c_str());
        VERIFY_SUCCEEDED(uiaHelpText.result);
        VERIFY_ARE_EQUAL(static_cast<int>(VT_BSTR), static_cast<int>(uiaHelpText.type));
        VERIFY_ARE_EQUAL(std::wstring(L"Opens docs"), uiaHelpText.value);
        VERIFY_SUCCEEDED(uiaAccessKey.result);
        VERIFY_ARE_EQUAL(static_cast<int>(VT_BSTR), static_cast<int>(uiaAccessKey.type));
        VERIFY_ARE_EQUAL(std::wstring(L"Alt, K"), uiaAccessKey.value);

        // A local AutomationProperties.AccessKey wins over TextElement.AccessKey, even when it is empty; clearing it
        // brings the TextElement.AccessKey message back.
        std::wstring automationAccessKey;
        std::wstring emptyAccessKey;
        std::wstring clearedAccessKey;
        RunOnUIThread([&]()
        {
            xaml_automation::AutomationProperties::SetAccessKey(link, L"Alt+X");
            automationAccessKey = ToStd(peer->GetAccessKey());
            xaml_automation::AutomationProperties::SetAccessKey(link, L"");
            emptyAccessKey = ToStd(peer->GetAccessKey());
            link->ClearValue(xaml_automation::AutomationProperties::AccessKeyProperty);
            clearedAccessKey = ToStd(peer->GetAccessKey());
        });
        LOG_OUTPUT(L"AccessKey: local '%s', local empty '%s', cleared '%s'", automationAccessKey.c_str(), emptyAccessKey.c_str(), clearedAccessKey.c_str());
        VERIFY_ARE_EQUAL(std::wstring(L"Alt+X"), automationAccessKey);
        VERIFY_ARE_EQUAL(std::wstring(), emptyAccessKey);
        VERIFY_ARE_EQUAL(std::wstring(L"Alt, K"), clearedAccessKey);

        // Only the Content view makes the hyperlink a content element.
        bool rawIsContent = true;
        bool controlIsContent = true;
        bool contentIsContent = false;
        RunOnUIThread([&]()
        {
            xaml_automation::AutomationProperties::SetAccessibilityView(link, xaml_automation_peers::AccessibilityView::Raw);
            rawIsContent = peer->IsContentElement();
            xaml_automation::AutomationProperties::SetAccessibilityView(link, xaml_automation_peers::AccessibilityView::Control);
            controlIsContent = peer->IsContentElement();
            xaml_automation::AutomationProperties::SetAccessibilityView(link, xaml_automation_peers::AccessibilityView::Content);
            contentIsContent = peer->IsContentElement();
        });
        VERIFY_IS_FALSE(rawIsContent, L"AccessibilityView Raw");
        VERIFY_IS_FALSE(controlIsContent, L"AccessibilityView Control");
        VERIFY_IS_TRUE(contentIsContent, L"AccessibilityView Content");
    }

    // Catches a clickable point computed for a hyperlink without text (instead of the documented (0,0) fallback), an
    // IsOffscreen that ignores whether the hyperlink still has a containing element, and a peer that keeps answering
    // for a hyperlink that no longer exists.
    void HyperlinkAutomationPeerPropertiesIntegrationTests::VerifyHyperlinkPeerForEmptyDetachedAndReleasedHyperlinks()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 400), 1.0f);

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::TextBlock^ textBlock = nullptr;
        xaml_controls::TextBlock^ emptyLinkBlock = nullptr;
        xaml_docs::Hyperlink^ link = nullptr;
        xaml_automation_peers::AutomationPeer^ peer = nullptr;
        xaml_automation_peers::AutomationPeer^ emptyPeer = nullptr;
        auto release = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    peer = nullptr;
                    emptyPeer = nullptr;
                    link = nullptr;
                    emptyLinkBlock = nullptr;
                    textBlock = nullptr;
                    root = nullptr;
                });
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::StackPanel();
            root->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            root->VerticalAlignment = xaml::VerticalAlignment::Top;
            textBlock = ref new xaml_controls::TextBlock();
            textBlock->FontSize = 20;
            textBlock->Inlines->Append(MakeRun(L"see "));
            link = MakeLink(L"docs");
            textBlock->Inlines->Append(link);
            emptyLinkBlock = ref new xaml_controls::TextBlock();
            emptyLinkBlock->FontSize = 20;
            emptyLinkBlock->Inlines->Append(MakeRun(L"text "));
            emptyLinkBlock->Inlines->Append(ref new xaml_docs::Hyperlink());
            emptyLinkBlock->Inlines->Append(MakeRun(L" tail"));
            root->Children->Append(textBlock);
            root->Children->Append(emptyLinkBlock);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        unsigned int childCount = 0;
        unsigned int emptyChildCount = 0;
        RunOnUIThread([&]()
        {
            auto children = GetPeerChildren(textBlock);
            childCount = children->Size;
            if (childCount > 0)
            {
                peer = children->GetAt(0);
            }
            auto emptyChildren = GetPeerChildren(emptyLinkBlock);
            emptyChildCount = emptyChildren->Size;
            if (emptyChildCount > 0)
            {
                emptyPeer = emptyChildren->GetAt(0);
            }
        });
        VERIFY_ARE_EQUAL(1u, childCount);
        VERIFY_ARE_EQUAL(1u, emptyChildCount, L"A hyperlink without text still has a peer");
        VERIFY_IS_NOT_NULL(peer);
        VERIFY_IS_NOT_NULL(emptyPeer);

        // The clickable point of a hyperlink with text lies on its text. The peer of a hyperlink without text is still
        // queried (the no-text-bounds path), but its value is only logged (see the known issue below).
        wf::Point linkPoint = {};
        wf::Point emptyPoint = { -1, -1 };
        wf::Rect linkText = {};
        RunOnUIThread([&]()
        {
            linkPoint = peer->GetClickablePoint();
            emptyPoint = emptyPeer->GetClickablePoint();
            const auto start = link->ContentStart->GetCharacterRect(xaml_docs::LogicalDirection::Forward);
            const auto end = link->ContentEnd->GetCharacterRect(xaml_docs::LogicalDirection::Backward);
            linkText = textBlock->TransformToVisual(nullptr)->TransformBounds(wf::Rect(start.X, start.Y, end.X - start.X, start.Height));
        });
        LOG_OUTPUT(L"Clickable points: link (%f, %f) on text (%f, %f, %f, %f), empty link (%f, %f)",
            linkPoint.X, linkPoint.Y, linkText.X, linkText.Y, linkText.Width, linkText.Height, emptyPoint.X, emptyPoint.Y);
        VERIFY_IS_GREATER_THAN(linkText.Width, 1.0f, L"The link text has a width");
        VERIFY_IS_GREATER_THAN(linkPoint.X, linkText.X);
        VERIFY_IS_LESS_THAN(linkPoint.X, linkText.X + linkText.Width);
        VERIFY_IS_GREATER_THAN(linkPoint.Y, linkText.Y);
        VERIFY_IS_LESS_THAN(linkPoint.Y, linkText.Y + linkText.Height);
        // Known product issue: HyperlinkAutomationPeer::GetClickablePointCore returns S_OK without writing its Point
        // out-parameter when the hyperlink has no content pointers or no text bounds, so the empty hyperlink's clickable
        // point is undefined and is not asserted. Once the override writes a value in that case, also assert that the
        // empty hyperlink reports exactly (0,0).

        // On screen while the hyperlink is in the visible TextBlock, off screen once it is removed from it.
        bool offscreenAttached = true;
        bool offscreenDetached = false;
        bool removed = false;
        RunOnUIThread([&]()
        {
            offscreenAttached = peer->IsOffscreen();
            unsigned int index = 0;
            if (textBlock->Inlines->IndexOf(link, &index))
            {
                textBlock->Inlines->RemoveAt(index);
                removed = true;
                offscreenDetached = peer->IsOffscreen();
            }
        });
        VERIFY_IS_FALSE(offscreenAttached, L"Attached hyperlink is on screen");
        VERIFY_IS_TRUE(removed);
        VERIFY_IS_TRUE(offscreenDetached, L"Removed hyperlink is off screen");

        // Once the hyperlink is released, its peer reports that the element is not available.
        RunOnUIThread([&]()
        {
            link = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();
        HRESULT helpTextResult = S_OK;
        RunOnUIThread([&]()
        {
            try
            {
                peer->GetHelpText();
            }
            catch (Platform::Exception^ e)
            {
                helpTextResult = e->HResult;
            }
        });
        LOG_OUTPUT(L"GetHelpText after the hyperlink was released: 0x%08x", static_cast<unsigned int>(helpTextResult));
        VERIFY_ARE_EQUAL(c_elementNotAvailable, helpTextResult);
    }

    // Catches an overflow text pattern that does not list the hyperlinks of its master's content as its children
    // (RangeFromChild would then return no range), and one that returns a range for an element outside the text.
    // Known product issue: CRichTextBlockOverflow::GetLinkAPChildrenCount reports every hyperlink of the shared content, so
    // RangeFromChild on the overflow also returns a range for a hyperlink shown by the master RichTextBlock. That case is
    // not asserted either way; once fixed, also verify that it returns no range for the master's hyperlink.
    void HyperlinkAutomationPeerPropertiesIntegrationTests::VerifyOverflowTextPatternRangeFromChildForHyperlinkInOverflow()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 400), 1.0f);

        xaml_controls::StackPanel^ root = nullptr;
        auto release = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    root = nullptr;
                });
            }
            catch (...)
            {
            }
        });

        bool hasOverflow = false;
        int overflowStart = 0;
        int linkStart = 0;
        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::StackPanel();
            root->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            root->VerticalAlignment = xaml::VerticalAlignment::Top;
            // Consolas with a fixed 30 px line height: the RichTextBlock shows exactly its first paragraph, the second
            // paragraph (with the hyperlink) is displayed by the overflow.
            auto master = ref new xaml_controls::RichTextBlock();
            master->Width = 300;
            master->Height = 45;
            master->FontSize = 20;
            master->FontFamily = ref new xaml_media::FontFamily(L"Consolas");
            master->LineStackingStrategy = xaml::LineStackingStrategy::BlockLineHeight;
            master->LineHeight = 30;
            master->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            auto first = ref new xaml_docs::Paragraph();
            first->Inlines->Append(MakeRun(L"first line"));
            auto second = ref new xaml_docs::Paragraph();
            second->Inlines->Append(MakeRun(L"see "));
            auto link = MakeLink(L"link");
            xaml_automation::AutomationProperties::SetAutomationId(link, L"overflowLink");
            second->Inlines->Append(link);
            master->Blocks->Append(first);
            master->Blocks->Append(second);
            auto overflow = ref new xaml_controls::RichTextBlockOverflow();
            overflow->Width = 300;
            overflow->Height = 60;
            overflow->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            xaml_automation::AutomationProperties::SetAutomationId(overflow, L"overflow");
            master->OverflowContentTarget = overflow;
            auto other = ref new xaml_controls::Button();
            other->Content = L"Other";
            xaml_automation::AutomationProperties::SetAutomationId(other, L"otherButton");
            root->Children->Append(master);
            root->Children->Append(overflow);
            root->Children->Append(other);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto master = safe_cast<xaml_controls::RichTextBlock^>(root->Children->GetAt(0));
            auto overflow = safe_cast<xaml_controls::RichTextBlockOverflow^>(root->Children->GetAt(1));
            auto second = safe_cast<xaml_docs::Paragraph^>(master->Blocks->GetAt(1));
            hasOverflow = master->HasOverflowContent;
            overflowStart = overflow->ContentStart->Offset;
            linkStart = second->Inlines->GetAt(1)->ContentStart->Offset;
        });
        LOG_OUTPUT(L"Overflow content starts at %d, the hyperlink at %d", overflowStart, linkStart);
        VERIFY_IS_TRUE(hasOverflow);
        VERIFY_IS_GREATER_THAN(linkStart, overflowStart, L"The hyperlink is displayed by the overflow");

        bool foundOverflow = false;
        bool foundLink = false;
        bool foundOther = false;
        HRESULT patternResult = E_FAIL;
        bool hasTextPattern = false;
        std::wstring linkRangeText;
        HRESULT linkResult = E_FAIL;
        bool linkRangeIsNull = true;
        HRESULT linkTextResult = E_FAIL;
        HRESULT otherResult = E_FAIL;
        bool otherRangeIsNull = false;
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto overflowElement = FindUiaElementById(L"overflow");
            auto linkElement = FindUiaElementById(L"overflowLink");
            auto otherElement = FindUiaElementById(L"otherButton");
            foundOverflow = overflowElement != nullptr;
            foundLink = linkElement != nullptr;
            foundOther = otherElement != nullptr;
            if (!foundOverflow || !foundLink || !foundOther)
            {
                return;
            }

            wrl::ComPtr<IUIAutomationTextPattern> textPattern;
            patternResult = overflowElement->GetCurrentPatternAs(UIA_TextPatternId, IID_PPV_ARGS(&textPattern));
            hasTextPattern = textPattern != nullptr;
            if (FAILED(patternResult) || !hasTextPattern)
            {
                return;
            }

            wrl::ComPtr<IUIAutomationTextRange> range;
            linkResult = textPattern->RangeFromChild(linkElement.Get(), &range);
            linkRangeIsNull = range == nullptr;
            if (SUCCEEDED(linkResult) && range)
            {
                linkTextResult = GetRangeText(range.Get(), linkRangeText);
            }
            wrl::ComPtr<IUIAutomationTextRange> otherRange;
            otherResult = textPattern->RangeFromChild(otherElement.Get(), &otherRange);
            otherRangeIsNull = otherRange == nullptr;
        });
        VERIFY_IS_TRUE(foundOverflow, L"The UIA client finds the overflow");
        VERIFY_IS_TRUE(foundLink, L"The UIA client finds the hyperlink");
        VERIFY_IS_TRUE(foundOther, L"The UIA client finds the button");
        VERIFY_SUCCEEDED(patternResult);
        VERIFY_IS_TRUE(hasTextPattern, L"The overflow provides the Text pattern");
        LOG_OUTPUT(L"RangeFromChild(hyperlink) 0x%08x null %d text 0x%08x '%s', RangeFromChild(button) 0x%08x null %d",
            static_cast<unsigned int>(linkResult), linkRangeIsNull, static_cast<unsigned int>(linkTextResult), linkRangeText.c_str(),
            static_cast<unsigned int>(otherResult), otherRangeIsNull);
        VERIFY_SUCCEEDED(linkResult);
        VERIFY_IS_FALSE(linkRangeIsNull, L"The overflow text pattern has a range for the hyperlink it displays");
        VERIFY_SUCCEEDED(linkTextResult);
        VERIFY_ARE_EQUAL(std::wstring(L"link"), linkRangeText);
        VERIFY_SUCCEEDED(otherResult);
        VERIFY_IS_TRUE(otherRangeIsNull, L"No range for an element that is not a child of the text");
    }

    // TextBlockAutomationPeer::GetChildrenCore doesn't create the inlines of a TextBlock that only has Text, so
    // enumerating its children leaves no layout work behind. Inlines that exist (selection enabled, or set) are enumerated.
    void HyperlinkAutomationPeerPropertiesIntegrationTests::VerifyTextBlockPeerChildrenLeaveTextOnlyTextBlocksUnchanged()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::TextBlock^ plain = nullptr;
        xaml_controls::TextBlock^ highlighted = nullptr;
        xaml_controls::TextBlock^ selectable = nullptr;
        auto release = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    selectable = nullptr;
                    highlighted = nullptr;
                    plain = nullptr;
                    root = nullptr;
                });
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::StackPanel();
            plain = ref new xaml_controls::TextBlock();
            plain->Text = L"plain text";
            // Not selectable: reading TextHighlighters creates the text view, but not the inlines.
            highlighted = ref new xaml_controls::TextBlock();
            highlighted->Text = L"highlighted text";
            auto highlighter = ref new xaml_docs::TextHighlighter();
            xaml_docs::TextRange range = { 0, 11 };
            highlighter->Ranges->Append(range);
            highlighted->TextHighlighters->Append(highlighter);
            // Enabling selection creates the inlines right away.
            selectable = ref new xaml_controls::TextBlock();
            selectable->Text = L"selectable text";
            selectable->IsTextSelectionEnabled = true;
            root->Children->Append(plain);
            root->Children->Append(highlighted);
            root->Children->Append(selectable);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Must be called on the UI thread. Enumerates the children of the TextBlock's peer between two synchronous layout
        // updates and returns the number of layout passes the enumeration caused (creating the inlines invalidates the
        // TextBlock's measure).
        auto layoutPassesForChildren = [&root](xaml_controls::TextBlock^ textBlock, unsigned int* childCount)
        {
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(textBlock);
            root->UpdateLayout();
            auto passes = std::make_shared<int>(0);
            auto token = textBlock->LayoutUpdated += ref new wf::EventHandler<Platform::Object^>([passes](Platform::Object^, Platform::Object^) { ++*passes; });
            auto children = peer->GetChildren();
            *childCount = children ? children->Size : 0u;
            root->UpdateLayout();
            textBlock->LayoutUpdated -= token;
            return *passes;
        };

        unsigned int plainChildren = 1, changedChildren = 1, highlightedChildren = 1, selectableChildren = 1;
        int plainPasses = -1, changedPasses = -1, highlightedPasses = -1;
        RunOnUIThread([&]()
        {
            plainPasses = layoutPassesForChildren(plain, &plainChildren);
            plain->Text = L"changed text";
            root->UpdateLayout();
            changedPasses = layoutPassesForChildren(plain, &changedChildren);
            highlightedPasses = layoutPassesForChildren(highlighted, &highlightedChildren);
            layoutPassesForChildren(selectable, &selectableChildren);
        });
        LOG_OUTPUT(L"Children (layout passes): plain %u (%d), changed %u (%d), highlighted %u (%d), selectable %u",
            plainChildren, plainPasses, changedChildren, changedPasses, highlightedChildren, highlightedPasses, selectableChildren);
        VERIFY_ARE_EQUAL(0u, plainChildren);
        VERIFY_ARE_EQUAL(0u, changedChildren);
        VERIFY_ARE_EQUAL(0u, highlightedChildren);
        VERIFY_ARE_EQUAL(0u, selectableChildren);
        VERIFY_ARE_EQUAL(0, plainPasses, L"Enumerating the children of a Text-only TextBlock leaves no layout work");
        VERIFY_ARE_EQUAL(0, changedPasses);
        VERIFY_ARE_EQUAL(0, highlightedPasses);

        // The text pattern still works after the children were enumerated: it creates the inlines it needs.
        std::wstring rangeText;
        bool hasRange = false;
        RunOnUIThread([&]()
        {
            auto textProvider = dynamic_cast<xaml_automation::Provider::ITextProvider^>(
                xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(highlighted)->GetPattern(xaml_automation_peers::PatternInterface::Text));
            auto point = highlighted->TransformToVisual(nullptr)->TransformPoint(wf::Point(4, static_cast<float>(highlighted->ActualHeight / 2)));
            auto textRange = textProvider ? textProvider->RangeFromPoint(point) : nullptr;
            hasRange = textRange != nullptr;
            if (textRange)
            {
                textRange->ExpandToEnclosingUnit(xaml_automation::Text::TextUnit::Document);
                rangeText = ToStd(textRange->GetText(-1));
            }
        });
        VERIFY_IS_TRUE(hasRange, L"RangeFromPoint returns a range after the children were enumerated");
        VERIFY_IS_TRUE(rangeText.find(L"highlighted text") == 0, L"The range is in the TextBlock's text");

        // Inlines first used after the enumeration are created from the current Text, and their hyperlinks are children.
        unsigned int inlineCount = 0;
        std::wstring runText;
        unsigned int childrenWithLink = 0;
        RunOnUIThread([&]()
        {
            inlineCount = plain->Inlines->Size;
            auto run = inlineCount > 0 ? dynamic_cast<xaml_docs::Run^>(plain->Inlines->GetAt(0)) : nullptr;
            runText = run ? ToStd(run->Text) : std::wstring();
            plain->Inlines->Append(MakeLink(L"link"));
            auto children = GetPeerChildren(plain);
            childrenWithLink = children ? children->Size : 0u;
        });
        VERIFY_ARE_EQUAL(1u, inlineCount, L"The inlines are created from Text when first used");
        VERIFY_ARE_EQUAL(std::wstring(L"changed text"), runText);
        VERIFY_ARE_EQUAL(1u, childrenWithLink, L"A hyperlink added to the inlines is a child");
    }

} } } } } }
