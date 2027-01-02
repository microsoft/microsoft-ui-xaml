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

namespace ComboBoxAutomationCoverageIntegrationTestTypes {

    // The automation peer of an app's own panel. It takes the name of the first child, and fails if there is none.
    ref class NamedByFirstChildPeer sealed : public xaml_automation_peers::FrameworkElementAutomationPeer
    {
    public:
        NamedByFirstChildPeer(xaml::FrameworkElement^ owner) : xaml_automation_peers::FrameworkElementAutomationPeer(owner) {}

    protected:
        Platform::String^ GetNameCore() override
        {
            auto children = GetChildren();
            if (children->Size == 0)
            {
                throw ref new Platform::NotImplementedException();
            }
            return children->GetAt(0)->GetName();
        }
    };

    // Without a child, it can't even create its automation peer.
    ref class NamedByFirstChildPanel sealed : public xaml_controls::StackPanel
    {
    protected:
        xaml_automation_peers::AutomationPeer^ OnCreateAutomationPeer() override
        {
            if (Children->Size == 0)
            {
                throw ref new Platform::NotImplementedException();
            }
            return ref new NamedByFirstChildPeer(this);
        }
    };
}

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

    void ComboBoxAutomationCoverageIntegrationTests::EditableComboBoxLabelNamesTextBox()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::StackPanel^ root = nullptr;

        RunOnUIThread([&]()
        {
            // Like an app's copy of the default template, appTemplate passes on the name, the header and the placeholder, but no label.
            root = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <TextBlock x:Name='city' Text='City'/>"
                L"  <TextBlock x:Name='town' Text='Town'/>"
                L"  <ComboBox x:Name='defaultTemplate' IsEditable='True' PlaceholderText='Type here' AutomationProperties.LabeledBy='{Binding ElementName=city}'/>"
                L"  <ComboBox x:Name='appTemplate' IsEditable='True' PlaceholderText='Type here' AutomationProperties.LabeledBy='{Binding ElementName=city}'>"
                L"    <ComboBox.Template>"
                L"      <ControlTemplate TargetType='ComboBox'>"
                L"        <Grid>"
                L"          <ContentPresenter x:Name='ContentPresenter'/>"
                L"          <TextBox x:Name='EditableText' AutomationProperties.Name='{TemplateBinding AutomationProperties.Name}'"
                L"              Header='{TemplateBinding Header}' PlaceholderText='{TemplateBinding PlaceholderText}'/>"
                L"          <TextBox x:Name='FilterBox' PlaceholderText='Filter'/>"
                L"        </Grid>"
                L"      </ControlTemplate>"
                L"    </ComboBox.Template>"
                L"  </ComboBox>"
                L"</StackPanel>"));
            TestServices::WindowHelper->WindowContent = root;
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            auto city = safe_cast<xaml_controls::TextBlock^>(root->FindName(L"city"));
            auto town = safe_cast<xaml_controls::TextBlock^>(root->FindName(L"town"));

            for (auto name : { L"defaultTemplate", L"appTemplate" })
            {
                LOG_OUTPUT(L"ComboBox with %s.", name);
                auto comboBox = safe_cast<xaml_controls::ComboBox^>(root->FindName(ref new Platform::String(name)));
                auto textBox = dynamic_cast<xaml_controls::TextBox^>(TreeHelper::GetVisualChildByName(comboBox, L"EditableText"));
                VERIFY_IS_NOT_NULL(textBox);

                auto comboBoxPeer = PeerFor(comboBox);
                auto textBoxPeer = PeerFor(textBox);
                auto verifyNames = [&](const wchar_t* expected, const wchar_t* when)
                {
                    VERIFY_ARE_EQUAL(ref new Platform::String(expected), textBoxPeer->GetName(), when);
                    VERIFY_ARE_EQUAL(ref new Platform::String(expected), comboBoxPeer->GetName(), when);
                };

                verifyNames(L"City", L"The label comes from the markup.");
                VerifySame(PeerFor(city), textBoxPeer->GetLabeledBy());

                comboBox->Header = L"Place";
                verifyNames(L"City", L"The label wins over a header.");

                xaml_automation::AutomationProperties::SetLabeledBy(comboBox, town);
                verifyNames(L"Town", L"The label is another one.");

                xaml_automation::AutomationProperties::SetLabeledBy(comboBox, textBox);
                verifyNames(L"Place", L"The label is the TextBox itself, so the header names both.");

                comboBox->ClearValue(xaml_automation::AutomationProperties::LabeledByProperty);
                verifyNames(L"Place", L"The label is gone, so the header names both.");

                comboBox->Header = nullptr;
                VERIFY_ARE_EQUAL(ref new Platform::String(L"Type here"), textBoxPeer->GetName(), L"The header is gone too, so the placeholder names the TextBox.");

                xaml_automation::AutomationProperties::SetLabeledBy(comboBox, city);
                verifyNames(L"City", L"The label is set after loading.");

                xaml_automation::AutomationProperties::SetName(comboBox, L"Destination");
                verifyNames(L"Destination", L"A name wins over the label.");

                comboBox->IsEditable = false;
                VERIFY_IS_NULL(textBoxPeer->GetLabeledBy(), L"The ComboBox is not editable any more, so its TextBox does not take the label.");

                comboBox->IsEditable = true;
                VerifySame(PeerFor(city), textBoxPeer->GetLabeledBy());
            }

            auto filterBox = TreeHelper::GetVisualChildByName(safe_cast<xaml_controls::ComboBox^>(root->FindName(L"appTemplate")), L"FilterBox");
            VERIFY_IS_NOT_NULL(filterBox);
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Filter"), PeerFor(filterBox)->GetName(), L"Another TextBox in the template does not take the label.");
        });
    }

    void ComboBoxAutomationCoverageIntegrationTests::EditableComboBoxTextBoxIgnoresUnusableLabel()
    {
        TestCleanupWrapper cleanup;
        // Two of the labels below fail on purpose.
        DisableErrorReportingScopeGuard disableErrors;

        xaml_controls::Panel^ label = nullptr;
        xaml_controls::Panel^ row = nullptr;
        xaml_controls::ComboBox^ comboBox = nullptr;

        RunOnUIThread([&]()
        {
            auto city = ref new xaml_controls::TextBlock();
            city->Text = L"City";
            label = ref new ComboBoxAutomationCoverageIntegrationTestTypes::NamedByFirstChildPanel();
            label->Children->Append(city);

            row = ref new ComboBoxAutomationCoverageIntegrationTestTypes::NamedByFirstChildPanel();
            comboBox = CreateComboBoxWithStringItems(row);
            comboBox->IsEditable = true;
            comboBox->PlaceholderText = L"Type here";
            xaml_automation::AutomationProperties::SetLabeledBy(comboBox, label);

            auto root = ref new xaml_controls::StackPanel();
            root->Children->Append(label);
            root->Children->Append(row);
            TestServices::WindowHelper->WindowContent = root;
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            auto textBox = TreeHelper::GetVisualChildByName(comboBox, L"EditableText");
            THROW_IF_NULL(textBox);
            auto textBoxPeer = PeerFor(textBox);
            THROW_IF_NULL(textBoxPeer);

            // Only the TextBox is asked. With such a label, the ComboBox itself fails or never answers, like every other control.
            auto verifyName = [&](const wchar_t* expected, const wchar_t* when)
            {
                Platform::String^ name = nullptr;
                VERIFY_IS_TRUE(CallProduct(L"GetName", [&]() { name = textBoxPeer->GetName(); }), when);
                VERIFY_ARE_EQUAL(ref new Platform::String(expected), name, when);
            };

            verifyName(L"City", L"The label answers.");

            label->Children->Clear();
            VERIFY_IS_FALSE(CallProduct(L"GetName of the label", [&]() { PeerFor(label)->GetName(); }));
            verifyName(L"Type here", L"The label fails when it is asked for its name, so the placeholder names the TextBox.");

            auto labelWithoutPeer = ref new ComboBoxAutomationCoverageIntegrationTestTypes::NamedByFirstChildPanel();
            VERIFY_IS_FALSE(CallProduct(L"Creating the peer of the label", [&]() { PeerFor(labelWithoutPeer); }));
            xaml_automation::AutomationProperties::SetLabeledBy(comboBox, labelWithoutPeer);
            verifyName(L"Type here", L"The label fails to create its automation peer.");

            xaml_automation::AutomationProperties::SetLabeledBy(comboBox, comboBox);
            verifyName(L"Type here", L"The label is the ComboBox itself.");

            xaml_automation::AutomationProperties::SetLabeledBy(comboBox, row);
            verifyName(L"Type here", L"The label is the panel around the ComboBox, which takes its name from the ComboBox.");

            // Leave no such label behind for a client that asks the ComboBox later.
            comboBox->ClearValue(xaml_automation::AutomationProperties::LabeledByProperty);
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

    void ComboBoxAutomationCoverageIntegrationTests::VerifyComboBoxItemDataPeerSelectionAndScroll()
    {
        TestCleanupWrapper cleanup;

        LOG_OUTPUT(L"AddToSelection on an item data peer of an open ComboBox with no selection selects the item and closes the drop-down.");
        xaml_controls::ComboBox^ comboBox = nullptr;
        xaml_automation_peers::AutomationPeer^ dataPeer = nullptr;
        auto releasePeer = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { dataPeer = nullptr; }); } catch (...) {}
        });
        DropDownTracker dd;
        RunOnUIThread([&]()
        {
            comboBox = CreateComboBoxWithStringItems();
            dd.Attach(comboBox);
        });
        WaitForIdle();
        dd.SetOpenAndWait(true);

        bool isDataPeer = false;
        bool added = false;
        int selectedBefore = -2;
        RunOnUIThread([&]()
        {
            auto comboPeer = safe_cast<xaml_automation_peers::ItemsControlAutomationPeer^>(PeerFor(comboBox));
            dataPeer = comboPeer->CreateItemAutomationPeer(comboBox->Items->GetAt(1));
            isDataPeer = dynamic_cast<xaml_automation_peers::ComboBoxItemDataAutomationPeer^>(dataPeer) != nullptr;
            selectedBefore = comboBox->SelectedIndex;
            dd->closed.Reset();
            if (isDataPeer)
            {
                added = CallProduct(L"AddToSelection", [&]() { safe_cast<xaml_automation::Provider::ISelectionItemProvider^>(dataPeer)->AddToSelection(); });
            }
        });
        VERIFY_ARE_EQUAL(-1, selectedBefore);
        VERIFY_IS_TRUE(isDataPeer);
        VERIFY_IS_TRUE(added);
        VERIFY_IS_TRUE(dd->closed.WaitForNoThrow(std::chrono::milliseconds(5000)));
        WaitForIdle();
        int selectedIndex = -2;
        bool isOpen = true;
        int closedCount = -1;
        int selectionChangedCount = -1;
        auto readState = [&]()
        {
            RunOnUIThread([&]()
            {
                selectedIndex = comboBox->SelectedIndex;
                isOpen = comboBox->IsDropDownOpen;
            });
            closedCount = dd->closedCount;
            selectionChangedCount = dd->selectionChangedCount;
            LOG_OUTPUT(L"SelectedIndex=%d IsDropDownOpen=%d closed=%d selectionChanged=%d", selectedIndex, isOpen, closedCount, selectionChangedCount);
        };
        readState();
        VERIFY_ARE_EQUAL(1, selectedIndex);
        VERIFY_IS_FALSE(isOpen);
        VERIFY_ARE_EQUAL(1, closedCount);
        VERIFY_ARE_EQUAL(1, selectionChangedCount);

        // A ComboBox requires a selection; RemoveFromSelection must not deselect the item.
        LOG_OUTPUT(L"RemoveFromSelection on the selected item succeeds and keeps the selection.");
        bool removed = false;
        RunOnUIThread([&]()
        {
            removed = CallProduct(L"RemoveFromSelection", [&]() { safe_cast<xaml_automation::Provider::ISelectionItemProvider^>(dataPeer)->RemoveFromSelection(); });
            dataPeer = nullptr;
        });
        VERIFY_IS_TRUE(removed);
        WaitForIdle();
        readState();
        VERIFY_ARE_EQUAL(1, selectedIndex);
        VERIFY_ARE_EQUAL(1, selectionChangedCount);

        LOG_OUTPUT(L"In an open drop-down, ScrollIntoView and Realize of unrealized item data peers bring their containers into the drop-down viewport.");
        xaml_controls::ComboBox^ longComboBox = nullptr;
        xaml_automation_peers::AutomationPeer^ scrollPeer = nullptr;
        xaml_automation_peers::AutomationPeer^ realizePeer = nullptr;
        auto releasePeers = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { scrollPeer = nullptr; realizePeer = nullptr; }); } catch (...) {}
        });
        DropDownTracker longDd;
        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            longComboBox = ref new xaml_controls::ComboBox();
            longComboBox->Width = 200;
            longComboBox->MaxDropDownHeight = 150;
            longComboBox->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            for (int i = 0; i < 100; ++i)
            {
                longComboBox->Items->Append(ref new Platform::String((L"item" + std::to_wstring(i)).c_str()));
            }
            longComboBox->SelectedIndex = 0;
            root->Children->Append(longComboBox);
            longDd.Attach(longComboBox);
            TestServices::WindowHelper->WindowContent = root;
        });
        WaitForIdle();
        longDd.SetOpenAndWait(true);

        // Must run on the UI thread. Whether the item's container exists and lies inside the viewport of the drop-down's ScrollViewer.
        auto isShown = [](xaml_controls::ComboBox^ combo, int index)
        {
            auto container = dynamic_cast<xaml::FrameworkElement^>(combo->ContainerFromIndex(index));
            xaml_controls::ScrollViewer^ viewer = nullptr;
            for (auto parent = container ? xaml_media::VisualTreeHelper::GetParent(container) : nullptr; parent && !viewer; parent = xaml_media::VisualTreeHelper::GetParent(parent))
            {
                viewer = dynamic_cast<xaml_controls::ScrollViewer^>(parent);
            }
            if (!container || !viewer)
            {
                LOG_OUTPUT(L"Item %d: container %d, ScrollViewer %d.", index, container != nullptr, viewer != nullptr);
                return false;
            }
            const auto top = container->TransformToVisual(viewer)->TransformPoint(wf::Point(0, 0)).Y;
            LOG_OUTPUT(L"Item %d spans %f..%f of %f.", index, top, top + container->ActualHeight, viewer->ActualHeight);
            return top >= -0.5 && top + container->ActualHeight <= viewer->ActualHeight + 0.5;
        };
        bool unrealizedBefore = false;
        bool scrollItemIsPeer = false;
        bool virtualizedItemIsPeer = false;
        bool scrolled = false;
        RunOnUIThread([&]()
        {
            unrealizedBefore = !longComboBox->ContainerFromIndex(60) && !longComboBox->ContainerFromIndex(95);
            auto comboPeer = safe_cast<xaml_automation_peers::ItemsControlAutomationPeer^>(PeerFor(longComboBox));
            scrollPeer = comboPeer->CreateItemAutomationPeer(longComboBox->Items->GetAt(60));
            realizePeer = comboPeer->CreateItemAutomationPeer(longComboBox->Items->GetAt(95));
            if (!unrealizedBefore || !scrollPeer || !realizePeer)
            {
                return;
            }
            auto scrollPattern = scrollPeer->GetPattern(PatternInterface::ScrollItem);
            scrollItemIsPeer = ControlHelper::AreSameObject(scrollPeer, scrollPattern);
            virtualizedItemIsPeer = ControlHelper::AreSameObject(realizePeer, realizePeer->GetPattern(PatternInterface::VirtualizedItem));
            if (scrollItemIsPeer)
            {
                scrolled = CallProduct(L"ScrollIntoView", [&]() { safe_cast<xaml_automation::Provider::IScrollItemProvider^>(scrollPattern)->ScrollIntoView(); });
            }
        });
        VERIFY_IS_TRUE(unrealizedBefore);
        VERIFY_IS_TRUE(scrollItemIsPeer);
        VERIFY_IS_TRUE(virtualizedItemIsPeer);
        VERIFY_IS_TRUE(scrolled);
        WaitForIdle();

        bool scrolledShown = false;
        bool realized = false;
        RunOnUIThread([&]()
        {
            scrolledShown = isShown(longComboBox, 60);
            realized = CallProduct(L"Realize", [&]() { safe_cast<xaml_automation::Provider::IVirtualizedItemProvider^>(realizePeer)->Realize(); });
        });
        VERIFY_IS_TRUE(scrolledShown);
        VERIFY_IS_TRUE(realized);
        WaitForIdle();

        bool realizedShown = false;
        RunOnUIThread([&]() { realizedShown = isShown(longComboBox, 95); });
        VERIFY_IS_TRUE(realizedShown);
        VERIFY_ARE_EQUAL(0, longDd->closedCount);
        VERIFY_ARE_EQUAL(0, longDd->selectionChangedCount);
    }

} } } } } }
