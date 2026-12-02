// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ComboBoxAutomationCoverageIntegrationTests.h"
#include "ComboBoxCoverageTestHelpers.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include <ControlHelper.h>
#include <DisableErrorReportingScopeGuard.h>

#undef GetClassName // Conflicts with automation peer method of the same name

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ComboBox {

    namespace
    {
        using namespace CoverageHelpers;
        using PatternInterface = xaml_automation_peers::PatternInterface;

        // UIA_E_ELEMENTNOTENABLED and UIA_E_INVALIDOPERATION from UIAutomationCoreApi.h.
        const int c_uiaElementNotEnabled = static_cast<int>(0x80040200);
        const int c_uiaInvalidOperation = static_cast<int>(0x80131509);

        xaml_automation_peers::AutomationPeer^ PeerFor(xaml::UIElement^ element)
        {
            return xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(element);
        }

        // Helpers that take XAML objects must be called on the UI thread.

        // Adds a ComboBox with three string items to the panel, or to a new StackPanel that becomes the window content.
        xaml_controls::ComboBox^ CreateComboBoxWithStringItems(xaml_controls::Panel^ root = nullptr)
        {
            if (!root)
            {
                root = ref new xaml_controls::StackPanel();
                TestServices::WindowHelper->WindowContent = root;
            }
            auto comboBox = ref new xaml_controls::ComboBox();
            comboBox->Width = 200;
            comboBox->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            for (auto text : { L"One", L"Two", L"Three" })
            {
                comboBox->Items->Append(ref new Platform::String(text));
            }
            root->Children->Append(comboBox);
            return comboBox;
        }

        void VerifySameRect(wf::Rect expected, wf::Rect actual, const wchar_t* what)
        {
            LOG_OUTPUT(L"%s: (%f, %f, %f, %f), expected (%f, %f, %f, %f).", what,
                actual.X, actual.Y, actual.Width, actual.Height, expected.X, expected.Y, expected.Width, expected.Height);
            VERIFY_ARE_EQUAL(expected.X, actual.X);
            VERIFY_ARE_EQUAL(expected.Y, actual.Y);
            VERIFY_ARE_EQUAL(expected.Width, actual.Width);
            VERIFY_ARE_EQUAL(expected.Height, actual.Height);
        }

        void VerifyEmptyRect(wf::Rect rect, const wchar_t* what)
        {
            VerifySameRect(wf::Rect(0, 0, 0, 0), rect, what);
        }

        void VerifyNonEmptyRect(wf::Rect rect, const wchar_t* what)
        {
            LOG_OUTPUT(L"%s: (%f, %f, %f, %f), expected a non-empty rect.", what, rect.X, rect.Y, rect.Width, rect.Height);
            VERIFY_IS_TRUE(rect.Width > 0.0f);
            VERIFY_IS_TRUE(rect.Height > 0.0f);
        }

        // The peer must have exactly one child, a TextBlock with the given text.
        void VerifySingleTextBlockChild(xaml_automation_peers::AutomationPeer^ peer, const wchar_t* expectedText)
        {
            VERIFY_IS_NOT_NULL(peer);
            auto children = peer != nullptr ? peer->GetChildren() : nullptr;
            VERIFY_IS_NOT_NULL(children);
            if (children)
            {
                VERIFY_ARE_EQUAL(1u, children->Size);
                auto child = children->Size == 1 ? children->GetAt(0) : nullptr;
                VERIFY_IS_NOT_NULL(child);
                if (child != nullptr)
                {
                    VerifyString(L"TextBlock", child->GetClassName(), L"Child class name");
                    VerifyString(expectedText, child->GetName(), L"Child name");
                }
            }
        }

        // Returns the child peers whose AutomationId is "Light Dismiss".
        std::vector<xaml_automation_peers::AutomationPeer^> FindLightDismissChildren(xaml_automation_peers::AutomationPeer^ comboBoxPeer)
        {
            std::vector<xaml_automation_peers::AutomationPeer^> result;
            auto children = comboBoxPeer->GetChildren();
            for (unsigned int i = 0; children && i < children->Size; ++i)
            {
                auto child = children->GetAt(i);
                if (child && child->GetAutomationId() == L"Light Dismiss")
                {
                    result.push_back(child);
                }
            }
            return result;
        }

        void VerifyThrowsHResult(int expectedHResult, const wchar_t* operationName, std::function<void()> operation)
        {
            bool threw = false;
            try
            {
                operation();
            }
            catch (Platform::Exception^ e)
            {
                threw = true;
                LOG_OUTPUT(L"%s failed with 0x%08x.", operationName, e->HResult);
                VERIFY_ARE_EQUAL(expectedHResult, e->HResult);
            }
            VERIFY_IS_TRUE(threw, operationName);
        }
    }

    bool ComboBoxAutomationCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ComboBoxAutomationCoverageIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ComboBoxAutomationCoverageIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    //
    // Test Cases
    //
    void ComboBoxAutomationCoverageIntegrationTests::ClosedSelectedItemPeerUsesFaceplate()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        xaml_controls::ContentPresenter^ faceplate = nullptr;
        xaml_automation_peers::AutomationPeer^ itemPeers[3] = {};
        bool peersReady = false;
        DropDownTracker dd;

        RunOnUIThread([&]()
        {
            auto root = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <ComboBox x:Name='comboBox' Width='200' HorizontalAlignment='Left' SelectedIndex='1'>"
                L"    <ComboBoxItem><TextBlock Text='One'/></ComboBoxItem>"
                L"    <ComboBoxItem><TextBlock Text='Two'/></ComboBoxItem>"
                L"    <ComboBoxItem><TextBlock Text='Three'/></ComboBoxItem>"
                L"  </ComboBox>"
                L"</StackPanel>"));
            comboBox = safe_cast<xaml_controls::ComboBox^>(root->FindName(L"comboBox"));
            dd.Attach(comboBox);
            TestServices::WindowHelper->WindowContent = root;
        });
        WaitForIdle();

        LOG_OUTPUT(L"Open and close once so that every item container is prepared.");
        dd.SetOpenAndWait(true);
        dd.SetOpenAndWait(false);

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(1, comboBox->SelectedIndex);
            VERIFY_ARE_EQUAL(3u, comboBox->Items->Size);

            faceplate = dynamic_cast<xaml_controls::ContentPresenter^>(TreeHelper::GetVisualChildByName(comboBox, L"ContentPresenter"));
            VERIFY_IS_NOT_NULL(faceplate);

            peersReady = faceplate != nullptr && comboBox->Items->Size == 3;
            for (unsigned int i = 0; i < 3 && i < comboBox->Items->Size; ++i)
            {
                itemPeers[i] = PeerFor(safe_cast<xaml_controls::ComboBoxItem^>(comboBox->Items->GetAt(i)));
                VERIFY_IS_NOT_NULL(itemPeers[i]);
                if (itemPeers[i] == nullptr)
                {
                    peersReady = false;
                    continue;
                }
                VerifyString(L"ComboBoxItem", itemPeers[i]->GetClassName(), L"Item peer class name");
                VERIFY_ARE_EQUAL(xaml_automation_peers::AutomationControlType::ListItem, itemPeers[i]->GetAutomationControlType());
                // The remaining steps assume ComboBoxItem peers.
                peersReady = peersReady && itemPeers[i]->GetClassName() == L"ComboBoxItem";
            }
            if (!peersReady)
            {
                return;
            }

            LOG_OUTPUT(L"Closed: the selected item is shown by the faceplate.");
            VERIFY_IS_FALSE(itemPeers[1]->IsOffscreen());
            VERIFY_IS_TRUE(itemPeers[0]->IsOffscreen());
            VERIFY_IS_TRUE(itemPeers[2]->IsOffscreen());
            VerifySingleTextBlockChild(itemPeers[1], L"Two");

            auto faceplatePeer = PeerFor(faceplate);
            VERIFY_IS_NOT_NULL(faceplatePeer);
            if (faceplatePeer == nullptr)
            {
                return;
            }
            auto faceplateBounds = faceplatePeer->GetBoundingRectangle();
            VerifyNonEmptyRect(faceplateBounds, L"Faceplate bounds");
            VerifySameRect(faceplateBounds, itemPeers[1]->GetBoundingRectangle(), L"Selected item bounds");
            VerifyEmptyRect(itemPeers[0]->GetBoundingRectangle(), L"First item bounds");
            VerifyEmptyRect(itemPeers[2]->GetBoundingRectangle(), L"Third item bounds");

        });
        if (!peersReady)
        {
            // A failed precondition above: the remaining steps would only dereference missing peers.
            return;
        }

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Select the first item while closed.");
            comboBox->SelectedIndex = 0;
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_IS_FALSE(itemPeers[0]->IsOffscreen());
            VERIFY_IS_TRUE(itemPeers[1]->IsOffscreen());
            VERIFY_IS_TRUE(itemPeers[2]->IsOffscreen());
            VerifySingleTextBlockChild(itemPeers[0], L"One");

            auto faceplatePeer = PeerFor(faceplate);
            VERIFY_IS_NOT_NULL(faceplatePeer);
            if (faceplatePeer == nullptr)
            {
                return;
            }
            auto faceplateBounds = faceplatePeer->GetBoundingRectangle();
            VerifyNonEmptyRect(faceplateBounds, L"Faceplate bounds");
            VerifySameRect(faceplateBounds, itemPeers[0]->GetBoundingRectangle(), L"Selected item bounds");
            VerifyEmptyRect(itemPeers[1]->GetBoundingRectangle(), L"Second item bounds");
        });
        dd.SetOpenAndWait(true);

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Open: every item reports its own bounds and children.");
            VERIFY_IS_TRUE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(2, dd->openedCount);

            for (int i = 0; i < 3; ++i)
            {
                VERIFY_IS_FALSE(itemPeers[i]->IsOffscreen());
                VerifyNonEmptyRect(itemPeers[i]->GetBoundingRectangle(), L"Open item bounds");
            }

            VerifySingleTextBlockChild(itemPeers[0], L"One");
            VerifySingleTextBlockChild(itemPeers[1], L"Two");

            // The open items are stacked, so the selected (first) item's bounds differ from the second item's.
            VERIFY_IS_TRUE(itemPeers[0]->GetBoundingRectangle().Y != itemPeers[1]->GetBoundingRectangle().Y);
        });
        dd.SetOpenAndWait(false);

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2, dd->closedCount);
            VERIFY_ARE_EQUAL(0, comboBox->SelectedIndex);
            VERIFY_IS_FALSE(itemPeers[0]->IsOffscreen());
            VERIFY_IS_TRUE(itemPeers[1]->IsOffscreen());
        });
    }

    void ComboBoxAutomationCoverageIntegrationTests::EditableComboBoxExposesValuePattern()
    {
        TestCleanupWrapper cleanup;
        // SetValue reports its failure as an originated error.
        DisableErrorReportingScopeGuard disableErrors;

        xaml_controls::ComboBox^ editable = nullptr;
        xaml_controls::ComboBox^ plain = nullptr;

        RunOnUIThread([&]()
        {
            editable = CreateComboBoxWithStringItems();
            plain = CreateComboBoxWithStringItems(safe_cast<xaml_controls::Panel^>(TestServices::WindowHelper->WindowContent));
            editable->IsEditable = true;
            editable->SelectedIndex = 1;
            plain->SelectedIndex = 2;
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            auto editablePeer = PeerFor(editable);
            VERIFY_IS_NOT_NULL(editablePeer);
            auto valueProvider = dynamic_cast<xaml_automation::Provider::IValueProvider^>(editablePeer->GetPattern(PatternInterface::Value));
            VERIFY_IS_NOT_NULL(valueProvider);
            if (!valueProvider)
            {
                return;
            }

            LOG_OUTPUT(L"Editable and enabled: the value is the selected item and can be edited.");
            VerifyString(L"Two", valueProvider->Value);
            VERIFY_IS_FALSE(valueProvider->IsReadOnly);

            LOG_OUTPUT(L"SetValue either applies the value or fails with UIA_E_INVALIDOPERATION and leaves it unchanged.");
            HRESULT setValueResult = S_OK;
            try
            {
                valueProvider->SetValue(L"Three");
            }
            catch (Platform::Exception^ e)
            {
                setValueResult = e->HResult;
            }
            LOG_OUTPUT(L"SetValue returned 0x%08x.", static_cast<unsigned int>(setValueResult));
            if (SUCCEEDED(setValueResult))
            {
                VerifyString(L"Three", valueProvider->Value);
            }
            else
            {
                VERIFY_ARE_EQUAL(static_cast<HRESULT>(c_uiaInvalidOperation), setValueResult);
                VERIFY_ARE_EQUAL(1, editable->SelectedIndex);
                VerifyString(L"Two", valueProvider->Value);
            }

            LOG_OUTPUT(L"Disabled: read-only.");
            editable->IsEnabled = false;
            VERIFY_IS_TRUE(valueProvider->IsReadOnly);
            editable->IsEnabled = true;
            VERIFY_IS_FALSE(valueProvider->IsReadOnly);

            editable->SelectedIndex = 0;
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            auto editablePeer = PeerFor(editable);
            auto valueProvider = safe_cast<xaml_automation::Provider::IValueProvider^>(editablePeer);
            VerifyString(L"One", valueProvider->Value);
            VERIFY_IS_FALSE(valueProvider->IsReadOnly);

            LOG_OUTPUT(L"Not editable: no Value pattern, and the peer's value provider is read-only.");
            auto plainPeer = PeerFor(plain);
            VERIFY_IS_NOT_NULL(plainPeer);
            VERIFY_IS_NULL(plainPeer->GetPattern(PatternInterface::Value));
            auto plainValueProvider = safe_cast<xaml_automation::Provider::IValueProvider^>(plainPeer);
            VERIFY_IS_TRUE(plainValueProvider->IsReadOnly);
            VerifyString(L"Three", plainValueProvider->Value);

            LOG_OUTPUT(L"Turning IsEditable off removes the Value pattern and makes the value read-only.");
            VERIFY_IS_TRUE(CallProduct(L"IsEditable = false", [&]() { editable->IsEditable = false; }));
            VERIFY_IS_NULL(editablePeer->GetPattern(PatternInterface::Value));
            VERIFY_IS_TRUE(valueProvider->IsReadOnly);
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(0, editable->SelectedIndex);
            VERIFY_ARE_EQUAL(2, plain->SelectedIndex);
        });
    }

    void ComboBoxAutomationCoverageIntegrationTests::LightDismissPeerInvokeClosesDropDown()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        xaml_automation_peers::AutomationPeer^ comboBoxPeer = nullptr;
        xaml_automation_peers::AutomationPeer^ lightDismissPeer = nullptr;
        DropDownTracker dd;

        RunOnUIThread([&]()
        {
            comboBox = CreateComboBoxWithStringItems();
            comboBox->SelectedIndex = 1;
            dd.Attach(comboBox);
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            comboBoxPeer = PeerFor(comboBox);
            VERIFY_IS_NOT_NULL(comboBoxPeer);
            LOG_OUTPUT(L"Closed: no light-dismiss child.");
            VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(FindLightDismissChildren(comboBoxPeer).size()));
        });
        dd.SetOpenAndWait(true);

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(comboBox->IsDropDownOpen);

            auto lightDismissChildren = FindLightDismissChildren(comboBoxPeer);
            VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(lightDismissChildren.size()));
            if (lightDismissChildren.size() != 1)
            {
                return;
            }

            lightDismissPeer = lightDismissChildren[0];
            VerifyString(L"ComboBoxLightDismiss", lightDismissPeer->GetClassName(), L"Light-dismiss class name");
            VerifyString(L"Light Dismiss", lightDismissPeer->GetAutomationId(), L"Light-dismiss AutomationId");
            VERIFY_ARE_EQUAL(xaml_automation_peers::AutomationControlType::Button, lightDismissPeer->GetAutomationControlType());

            VERIFY_IS_NOT_NULL(lightDismissPeer->GetPattern(PatternInterface::Invoke));
            VERIFY_IS_NULL(lightDismissPeer->GetPattern(PatternInterface::Value));
            VERIFY_IS_NULL(lightDismissPeer->GetPattern(PatternInterface::ExpandCollapse));

            auto lightDismissFePeer = dynamic_cast<xaml_automation_peers::FrameworkElementAutomationPeer^>(lightDismissPeer);
            VERIFY_IS_NOT_NULL(lightDismissFePeer);
            auto lightDismissElement = lightDismissFePeer != nullptr ? lightDismissFePeer->Owner : nullptr;
            VERIFY_IS_NOT_NULL(lightDismissElement);
            if (lightDismissElement == nullptr)
            {
                return;
            }
            VerifySame(lightDismissPeer, xaml_automation_peers::FrameworkElementAutomationPeer::FromElement(lightDismissElement));

            LOG_OUTPUT(L"Invoke the light-dismiss peer.");
            auto invokeProvider = dynamic_cast<xaml_automation::Provider::IInvokeProvider^>(lightDismissPeer->GetPattern(PatternInterface::Invoke));
            VERIFY_IS_NOT_NULL(invokeProvider);
            if (invokeProvider == nullptr)
            {
                return;
            }
            VERIFY_IS_TRUE(CallProduct(L"Invoke", [&]() { invokeProvider->Invoke(); }));
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);

            // The invoked peer is discarded so that screen readers drop their cached light-dismiss element: the element
            // no longer hands out that peer.
            VerifySame(lightDismissPeer, xaml_automation_peers::FrameworkElementAutomationPeer::FromElement(lightDismissElement), false);
        });
        dd->closed.WaitForDefault();
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, dd->openedCount);
            VERIFY_ARE_EQUAL(1, dd->closedCount);
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(1, comboBox->SelectedIndex);
            VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(FindLightDismissChildren(comboBoxPeer).size()));

            LOG_OUTPUT(L"Invoking the light-dismiss peer again while closed changes nothing.");
            VERIFY_IS_NOT_NULL(lightDismissPeer);
            if (lightDismissPeer)
            {
                CallProduct(L"Second Invoke", [&]() { safe_cast<xaml_automation::Provider::IInvokeProvider^>(lightDismissPeer)->Invoke(); });
            }
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, dd->openedCount);
            VERIFY_ARE_EQUAL(1, dd->closedCount);
            VERIFY_ARE_EQUAL(1, comboBox->SelectedIndex);
        });
    }

    void ComboBoxAutomationCoverageIntegrationTests::HelpTextFallsBackToPlaceholderWhenUnselected()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;

        RunOnUIThread([&]()
        {
            comboBox = CreateComboBoxWithStringItems();
            comboBox->PlaceholderText = L"Pick one";
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            auto peer = PeerFor(comboBox);
            VERIFY_IS_NOT_NULL(peer);

            LOG_OUTPUT(L"Nothing selected: the placeholder text.");
            VERIFY_ARE_EQUAL(-1, comboBox->SelectedIndex);
            VerifyString(L"Pick one", peer->GetHelpText(), L"HelpText");

            LOG_OUTPUT(L"First item selected: no help text.");
            comboBox->SelectedIndex = 0;
            VerifyString(L"", peer->GetHelpText(), L"HelpText");

            LOG_OUTPUT(L"Selection cleared: the placeholder text again.");
            comboBox->SelectedIndex = -1;
            VerifyString(L"Pick one", peer->GetHelpText(), L"HelpText");

            LOG_OUTPUT(L"An explicit HelpText wins, with or without a selection.");
            xaml_automation::AutomationProperties::SetHelpText(comboBox, L"Explicit help");
            VerifyString(L"Explicit help", peer->GetHelpText(), L"HelpText");
            comboBox->SelectedIndex = 2;
            VerifyString(L"Explicit help", peer->GetHelpText(), L"HelpText");

            LOG_OUTPUT(L"Clearing the explicit HelpText falls back again.");
            comboBox->ClearValue(xaml_automation::AutomationProperties::HelpTextProperty);
            VerifyString(L"", peer->GetHelpText(), L"HelpText");
            comboBox->SelectedIndex = -1;
            VerifyString(L"Pick one", peer->GetHelpText(), L"HelpText");

            LOG_OUTPUT(L"Without PlaceholderText there is no help text.");
            comboBox->PlaceholderText = nullptr;
            VerifyString(L"", peer->GetHelpText(), L"HelpText");
        });
    }

    void ComboBoxAutomationCoverageIntegrationTests::SelectionPatternReportsSelectionRequired()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;

        RunOnUIThread([&]()
        {
            comboBox = CreateComboBoxWithStringItems();
            comboBox->SelectedIndex = 1;
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            auto peer = PeerFor(comboBox);
            VERIFY_IS_NOT_NULL(peer);
            auto selectionProvider = dynamic_cast<xaml_automation::Provider::ISelectionProvider^>(peer->GetPattern(PatternInterface::Selection));
            VERIFY_IS_NOT_NULL(selectionProvider);
            if (!selectionProvider)
            {
                return;
            }

            VERIFY_IS_TRUE(selectionProvider->IsSelectionRequired);
            VERIFY_IS_FALSE(selectionProvider->CanSelectMultiple);
            auto selection = selectionProvider->GetSelection();
            VERIFY_IS_NOT_NULL(selection);
            if (selection)
            {
                VERIFY_ARE_EQUAL(1u, selection->Length);
            }

            LOG_OUTPUT(L"Without a selection, a selection is still required.");
            comboBox->SelectedIndex = -1;
            VERIFY_IS_TRUE(selectionProvider->IsSelectionRequired);
            VERIFY_IS_FALSE(selectionProvider->CanSelectMultiple);
            auto emptySelection = selectionProvider->GetSelection();
            VERIFY_ARE_EQUAL(0u, emptySelection ? emptySelection->Length : 0u);

            LOG_OUTPUT(L"Editable ComboBoxes require a selection too.");
            VERIFY_IS_TRUE(CallProduct(L"IsEditable = true", [&]() { comboBox->IsEditable = true; }));
            VERIFY_IS_TRUE(selectionProvider->IsSelectionRequired);
        });
    }

    void ComboBoxAutomationCoverageIntegrationTests::ExpandCollapseOnDisabledComboBoxThrowsElementNotEnabled()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        xaml_automation::Provider::IExpandCollapseProvider^ provider = nullptr;
        DropDownTracker dd;

        RunOnUIThread([&]()
        {
            comboBox = CreateComboBoxWithStringItems();
            comboBox->IsEnabled = false;
            dd.Attach(comboBox);
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            auto peer = PeerFor(comboBox);
            VERIFY_IS_NOT_NULL(peer);
            provider = dynamic_cast<xaml_automation::Provider::IExpandCollapseProvider^>(peer->GetPattern(PatternInterface::ExpandCollapse));
            VERIFY_IS_NOT_NULL(provider);
            if (!provider)
            {
                return;
            }

            VERIFY_IS_FALSE(peer->IsEnabled());
            auto p = provider;
            VerifyThrowsHResult(c_uiaElementNotEnabled, L"Expand", [p]() { p->Expand(); });
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(xaml_automation::ExpandCollapseState::Collapsed, provider->ExpandCollapseState);

            VerifyThrowsHResult(c_uiaElementNotEnabled, L"Collapse", [p]() { p->Collapse(); });
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(xaml_automation::ExpandCollapseState::Collapsed, provider->ExpandCollapseState);
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(0, dd->openedCount);
            VERIFY_ARE_EQUAL(0, dd->closedCount);

            LOG_OUTPUT(L"Enabled: Expand opens the drop-down.");
            comboBox->IsEnabled = true;
            if (provider)
            {
                VERIFY_IS_TRUE(CallProduct(L"Expand", [&]() { provider->Expand(); }));
            }
        });
        dd->opened.WaitForDefault();
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(provider);
            VERIFY_ARE_EQUAL(1, dd->openedCount);
            VERIFY_IS_TRUE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(xaml_automation::ExpandCollapseState::Expanded, provider->ExpandCollapseState);

            LOG_OUTPUT(L"Collapse closes it.");
            VERIFY_IS_TRUE(CallProduct(L"Collapse", [&]() { provider->Collapse(); }));
        });
        dd->closed.WaitForDefault();
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, dd->openedCount);
            VERIFY_ARE_EQUAL(1, dd->closedCount);
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_IS_NOT_NULL(provider);
            VERIFY_ARE_EQUAL(xaml_automation::ExpandCollapseState::Collapsed, provider->ExpandCollapseState);
        });
    }

    void ComboBoxAutomationCoverageIntegrationTests::ComboBoxAutomationPeerCreatedForOwnerDescribesComboBox()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;

        RunOnUIThread([&]()
        {
            comboBox = CreateComboBoxWithStringItems();
            comboBox->SelectedIndex = 0;
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            auto constructedPeer = ref new xaml_automation_peers::ComboBoxAutomationPeer(comboBox);
            VERIFY_IS_NOT_NULL(constructedPeer);
            VerifySame(comboBox, constructedPeer->Owner);
            VerifyString(L"ComboBox", constructedPeer->GetClassName(), L"Class name");
            VERIFY_ARE_EQUAL(xaml_automation_peers::AutomationControlType::ComboBox, constructedPeer->GetAutomationControlType());

            auto expandCollapseProvider = dynamic_cast<xaml_automation::Provider::IExpandCollapseProvider^>(constructedPeer->GetPattern(PatternInterface::ExpandCollapse));
            VERIFY_IS_NOT_NULL(expandCollapseProvider);
            if (expandCollapseProvider)
            {
                VERIFY_ARE_EQUAL(xaml_automation::ExpandCollapseState::Collapsed, expandCollapseProvider->ExpandCollapseState);
            }

            // Closed and not editable: no Window and no Value pattern.
            VERIFY_IS_NULL(constructedPeer->GetPattern(PatternInterface::Window));
            VERIFY_IS_NULL(constructedPeer->GetPattern(PatternInterface::Value));
            VERIFY_IS_NOT_NULL(constructedPeer->GetPattern(PatternInterface::Selection));

            // The constructed peer reads the same owner state as the ComboBox's own peer.
            auto ownPeer = PeerFor(comboBox);
            VERIFY_IS_NOT_NULL(ownPeer);
            VERIFY_ARE_EQUAL(ownPeer->GetClassName(), constructedPeer->GetClassName());
            VERIFY_ARE_EQUAL(ownPeer->GetAutomationControlType(), constructedPeer->GetAutomationControlType());
            VerifyString(L"One", safe_cast<xaml_automation::Provider::IValueProvider^>(constructedPeer)->Value);

            LOG_OUTPUT(L"The activation factory can be retrieved as an IActivationFactory.");
            Microsoft::WRL::ComPtr<IActivationFactory> factory;
            VERIFY_SUCCEEDED(RoGetActivationFactory(
                Microsoft::WRL::Wrappers::HStringReference(L"Microsoft.UI.Xaml.Automation.Peers.ComboBoxAutomationPeer").Get(),
                IID_PPV_ARGS(&factory)));
            VERIFY_IS_NOT_NULL(factory.Get());
        });
    }

} } } } } }
