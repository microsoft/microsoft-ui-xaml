// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ComboBoxAutomationCoverageIntegrationTests.h"
#include "ComboBoxCoverageTestHelpers.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include <ControlHelper.h>
#include <FocusTestHelper.h>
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

        xaml_controls::TextBox^ EditableTextOf(xaml_controls::ComboBox^ comboBox)
        {
            auto textBox = dynamic_cast<xaml_controls::TextBox^>(TreeHelper::GetVisualChildByName(comboBox, L"EditableText"));
            VERIFY_IS_NOT_NULL(textBox);
            return textBox;
        }

        xaml_controls::ContentPresenter^ FaceplateOf(xaml_controls::ComboBox^ comboBox)
        {
            auto faceplate = dynamic_cast<xaml_controls::ContentPresenter^>(TreeHelper::GetVisualChildByName(comboBox, L"ContentPresenter"));
            VERIFY_IS_NOT_NULL(faceplate);
            return faceplate;
        }

        // Verifies the SelectionBoxItem and the value of the automation peer of an editable ComboBox. Null means empty.
        void VerifySelectionBox(xaml_controls::ComboBox^ comboBox, const wchar_t* expectedValue)
        {
            if (expectedValue)
            {
                VerifyString(expectedValue, comboBox->SelectionBoxItem, L"SelectionBoxItem");
            }
            else
            {
                VERIFY_IS_NULL(comboBox->SelectionBoxItem);
            }

            auto peer = PeerFor(comboBox);
            auto valueProvider = peer != nullptr
                ? dynamic_cast<xaml_automation::Provider::IValueProvider^>(peer->GetPattern(PatternInterface::Value))
                : nullptr;
            VERIFY_IS_NOT_NULL(valueProvider);
            if (valueProvider != nullptr)
            {
                VerifyString(expectedValue ? expectedValue : L"", valueProvider->Value, L"Value of the automation peer");
            }
        }

        // The faceplate shows the string itself for an item of the list, and a TextBlock for a custom value.
        void VerifyFaceplate(xaml_controls::ComboBox^ comboBox, int expectedIndex, const wchar_t* expectedText)
        {
            auto faceplate = FaceplateOf(comboBox);
            if (faceplate == nullptr)
            {
                return;
            }
            if (expectedIndex >= 0)
            {
                VerifyString(expectedText, faceplate->Content, L"Content of the faceplate");
                return;
            }
            auto textBlock = dynamic_cast<xaml_controls::TextBlock^>(faceplate->Content);
            VERIFY_IS_NOT_NULL(textBlock);
            if (textBlock != nullptr)
            {
                VerifyString(expectedText, textBlock->Text, L"Text of the faceplate");
            }
        }

        // Verifies that a closed editable ComboBox shows the selected string everywhere.
        void VerifySelectedString(xaml_controls::ComboBox^ comboBox, int expectedIndex, const wchar_t* expectedValue)
        {
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(expectedIndex, comboBox->SelectedIndex);
            VerifyString(expectedValue, comboBox->Text, L"Text");
            VerifySelectionBox(comboBox, expectedValue);
            VerifyFaceplate(comboBox, expectedIndex, expectedValue);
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

    void ComboBoxAutomationCoverageIntegrationTests::EditableEscapeKeepsValue()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        xaml_automation::Provider::IValueProvider^ valueProvider = nullptr;
        DropDownTracker dd;

        RunOnUIThread([&]()
        {
            comboBox = CreateComboBoxWithStringItems();
            comboBox->IsEditable = true;
            comboBox->SelectedIndex = 1;
            dd.Attach(comboBox);
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            textBox = dynamic_cast<xaml_controls::TextBox^>(TreeHelper::GetVisualChildByName(comboBox, L"EditableText"));
            VERIFY_IS_NOT_NULL(textBox);
            auto peer = PeerFor(comboBox);
            VERIFY_IS_NOT_NULL(peer);
            if (peer != nullptr)
            {
                valueProvider = dynamic_cast<xaml_automation::Provider::IValueProvider^>(peer->GetPattern(PatternInterface::Value));
            }
            VERIFY_IS_NOT_NULL(valueProvider);
        });
        if (textBox == nullptr || valueProvider == nullptr)
        {
            return;
        }

        auto verifySecondItem = [&]()
        {
            RunOnUIThread([&]()
            {
                VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
                VERIFY_ARE_EQUAL(1, comboBox->SelectedIndex);
                VerifyString(L"Two", textBox->Text, L"Text");
                VerifyString(L"Two", comboBox->SelectionBoxItem, L"SelectionBoxItem");
                VerifyString(L"Two", valueProvider->Value, L"Value of the automation peer");
                VerifyFaceplate(comboBox, 1, L"Two");
                VERIFY_ARE_EQUAL(0, dd->selectionChangedCount);
            });
        };
        auto verifyTextBeforeEscape = [&](const wchar_t* expectedText)
        {
            RunOnUIThread([&]()
            {
                VerifyString(expectedText, textBox->Text, L"Text before Escape");
                VERIFY_ARE_EQUAL(1, comboBox->SelectedIndex);
            });
        };

        verifySecondItem();

        LOG_OUTPUT(L"Open the list, move to the third item with Down and close the list with Escape.");
        FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
        dd->opened.Reset();
        TestServices::KeyboardHelper->Down();
        dd->opened.WaitForDefault();
        WaitForIdle();
        TestServices::KeyboardHelper->Down();
        WaitForIdle();
        verifyTextBeforeEscape(L"Three");

        dd->closed.Reset();
        TestServices::KeyboardHelper->Escape();
        dd->closed.WaitForDefault();
        WaitForIdle();
        verifySecondItem();

        LOG_OUTPUT(L"With the list closed, type a letter and press Escape.");
        FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
        RunOnUIThread([&]() { textBox->SelectAll(); });
        TestServices::KeyboardHelper->PressKeySequence(L"o");
        WaitForIdle();

        // Which character the key types, and so whether it completes to "One", depends on the keyboard layout.
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Text before Escape: '%s'", textBox->Text->Data());
            VERIFY_IS_TRUE(textBox->Text != L"Two");
            VERIFY_ARE_EQUAL(1, comboBox->SelectedIndex);
        });

        TestServices::KeyboardHelper->Escape();
        WaitForIdle();
        verifySecondItem();
    }

    void ComboBoxAutomationCoverageIntegrationTests::EditableCommitWithoutNewSelectionKeepsValue()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        xaml_controls::Button^ button = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        auto textSubmittedCount = std::make_shared<int>(0);
        DropDownTracker dd;
        auto textSubmittedRegistration = CreateSafeEventRegistration(xaml_controls::ComboBox, TextSubmitted);

        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            TestServices::WindowHelper->WindowContent = root;
            comboBox = CreateComboBoxWithStringItems(root);
            button = ref new xaml_controls::Button();
            button->Content = L"Button";
            root->Children->Append(button);
            comboBox->IsEditable = true;
            comboBox->SelectedIndex = 1;
            dd.Attach(comboBox);
            textSubmittedRegistration.Attach(comboBox,
                ref new wf::TypedEventHandler<xaml_controls::ComboBox^, xaml_controls::ComboBoxTextSubmittedEventArgs^>(
                    [textSubmittedCount](xaml_controls::ComboBox^, xaml_controls::ComboBoxTextSubmittedEventArgs^ args)
                    {
                        ++*textSubmittedCount;
                        args->Handled = true;
                    }));
        });
        WaitForIdle();

        RunOnUIThread([&]() { textBox = EditableTextOf(comboBox); });
        if (textBox == nullptr)
        {
            return;
        }

        auto setTextAndCommit = [&](const wchar_t* text, bool pressEnter, int expectedTextSubmittedCount)
        {
            LOG_OUTPUT(L"Set the text to '%s' and %s.", text, pressEnter ? L"press Enter" : L"move the focus to the button");
            FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
            RunOnUIThread([&]() { textBox->Text = ref new Platform::String(text); });
            WaitForIdle();
            if (pressEnter)
            {
                TestServices::KeyboardHelper->Enter();
            }
            else
            {
                FocusTestHelper::EnsureFocus(button, xaml::FocusState::Keyboard);
            }
            WaitForIdle();
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(expectedTextSubmittedCount, *textSubmittedCount);
                VERIFY_ARE_EQUAL(0, dd->selectionChangedCount);
                VerifySelectedString(comboBox, 1, L"Two");
            });
        };

        setTextAndCommit(L"", true /* pressEnter */, 0);
        setTextAndCommit(L"no such item", true /* pressEnter */, 1);
        setTextAndCommit(L"", false /* pressEnter */, 1);
    }

    void ComboBoxAutomationCoverageIntegrationTests::EditableTurnedOnAgainKeepsValue()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;

        RunOnUIThread([&]()
        {
            comboBox = CreateComboBoxWithStringItems();
            comboBox->IsEditable = true;
            comboBox->SelectedIndex = 1;
        });
        WaitForIdle();
        RunOnUIThread([&]() { VerifySelectedString(comboBox, 1, L"Two"); });

        for (bool changeText : { false, true })
        {
            LOG_OUTPUT(L"Turn IsEditable off and on, %s.", changeText ? L"after a new text that isn't committed" : L"with the text of the selected item");
            RunOnUIThread([&]()
            {
                if (changeText)
                {
                    comboBox->Text = L"no such item";
                }
                VERIFY_IS_TRUE(CallProduct(L"IsEditable = false", [&]() { comboBox->IsEditable = false; }));
            });
            WaitForIdle();
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(1, comboBox->SelectedIndex);
                VerifyString(L"Two", comboBox->SelectionBoxItem, L"SelectionBoxItem");
                VERIFY_IS_TRUE(CallProduct(L"IsEditable = true", [&]() { comboBox->IsEditable = true; }));
            });
            WaitForIdle();
            RunOnUIThread([&]() { VerifySelectedString(comboBox, 1, L"Two"); });
        }

        LOG_OUTPUT(L"Remove the template and apply it again.");
        RunOnUIThread([&]()
        {
            auto originalTemplate = comboBox->Template;
            VERIFY_IS_NOT_NULL(originalTemplate);
            comboBox->Template = nullptr;
            comboBox->UpdateLayout();
            comboBox->Template = originalTemplate;
            comboBox->UpdateLayout();
        });
        WaitForIdle();
        RunOnUIThread([&]() { VerifySelectedString(comboBox, 1, L"Two"); });

        LOG_OUTPUT(L"With no item selected, turn IsEditable off after a new text that isn't committed.");
        xaml_controls::ContentPresenter^ faceplate = nullptr;
        Platform::Object^ placeholder = nullptr;
        RunOnUIThread([&]()
        {
            faceplate = FaceplateOf(comboBox);
            comboBox->SelectedIndex = -1;
        });
        WaitForIdle();
        if (faceplate == nullptr)
        {
            return;
        }
        RunOnUIThread([&]()
        {
            placeholder = faceplate->Content;
            VERIFY_IS_NOT_NULL(placeholder);
            comboBox->Text = L"no such item";
            VerifySame(placeholder, faceplate->Content, false /* same */);
            VERIFY_IS_TRUE(CallProduct(L"IsEditable = false", [&]() { comboBox->IsEditable = false; }));
        });
        WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(-1, comboBox->SelectedIndex);
            VERIFY_IS_NULL(comboBox->SelectionBoxItem);
            VerifySame(placeholder, faceplate->Content);
        });
    }

    void ComboBoxAutomationCoverageIntegrationTests::EditableCustomSelectedItemUpdatesValue()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        xaml_controls::Button^ button = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        DropDownTracker dd;

        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            TestServices::WindowHelper->WindowContent = root;
            comboBox = CreateComboBoxWithStringItems(root);
            button = ref new xaml_controls::Button();
            button->Content = L"Button";
            root->Children->Append(button);
            comboBox->IsEditable = true;
            comboBox->SelectedIndex = 1;
            dd.Attach(comboBox);
        });
        WaitForIdle();

        RunOnUIThread([&]() { textBox = EditableTextOf(comboBox); });
        if (textBox == nullptr)
        {
            return;
        }

        auto clearSelection = [&]()
        {
            LOG_OUTPUT(L"Set SelectedItem to null.");
            RunOnUIThread([&]() { VERIFY_IS_TRUE(CallProduct(L"SelectedItem", [&]() { comboBox->SelectedItem = nullptr; })); });
            WaitForIdle();
            RunOnUIThread([&]()
            {
                VERIFY_IS_NULL(comboBox->SelectedItem);
                VerifySelectionBox(comboBox, nullptr);
            });
        };

        auto selectCustomValue = [&](const wchar_t* value)
        {
            LOG_OUTPUT(L"Set SelectedItem to '%s', which isn't in the list.", value);
            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(CallProduct(L"SelectedItem", [&]() { comboBox->SelectedItem = ref new Platform::String(value); }));
            });
            WaitForIdle();
        };

        selectCustomValue(L"first");
        RunOnUIThread([&]() { VerifySelectedString(comboBox, -1, L"first"); });

        selectCustomValue(L"second");
        RunOnUIThread([&]() { VerifySelectedString(comboBox, -1, L"second"); });

        clearSelection();

        // Clearing the selection keeps the text, so this value doesn't change it.
        RunOnUIThread([&]() { VerifyString(L"second", comboBox->Text, L"Text"); });
        selectCustomValue(L"second");
        RunOnUIThread([&]() { VerifySelectedString(comboBox, -1, L"second"); });

        LOG_OUTPUT(L"With the list open, the selection box stays empty until the list is closed.");
        dd.SetOpenAndWait(true);
        selectCustomValue(L"third");
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(comboBox->IsDropDownOpen);
            VERIFY_IS_NULL(comboBox->SelectionBoxItem);
        });
        dd.SetOpenAndWait(false);
        RunOnUIThread([&]() { VerifySelectedString(comboBox, -1, L"third"); });

        LOG_OUTPUT(L"Commit a new text by moving the focus to the button.");
        FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
        RunOnUIThread([&]() { textBox->Text = L"no such item"; });
        WaitForIdle();
        FocusTestHelper::EnsureFocus(button, xaml::FocusState::Keyboard);
        WaitForIdle();
        RunOnUIThread([&]() { VerifySelectedString(comboBox, -1, L"no such item"); });

        clearSelection();

        LOG_OUTPUT(L"Pressing Escape after clearing a committed custom value keeps selection cleared.");
        FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
        WaitForIdle();
        TestServices::KeyboardHelper->Escape();
        WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(comboBox->SelectedItem);
            VERIFY_IS_NULL(comboBox->SelectionBoxItem);
            VerifyString(L"", comboBox->Text, L"Text");
            VerifySelectionBox(comboBox, nullptr);
        });

        // Clearing a list selection while the drop-down is open must still let Escape restore the pre-open custom value.
        FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
        RunOnUIThread([&]() { textBox->Text = L"restore-on-open-cancel"; });
        WaitForIdle();
        FocusTestHelper::EnsureFocus(button, xaml::FocusState::Keyboard);
        WaitForIdle();
        RunOnUIThread([&]() { VerifySelectedString(comboBox, -1, L"restore-on-open-cancel"); });

        dd.SetOpenAndWait(true);
        RunOnUIThread([&]()
        {
            comboBox->SelectedIndex = 0;
            comboBox->SelectedIndex = -1;
        });
        WaitForIdle();
        dd->closed.Reset();
        TestServices::KeyboardHelper->Escape();
        VERIFY_IS_TRUE(dd->closed.WaitForNoThrow(std::chrono::milliseconds(5000)), L"DropDownClosed after Escape");
        WaitForIdle();
        RunOnUIThread([&]() { VerifySelectedString(comboBox, -1, L"restore-on-open-cancel"); });

        // Clearing SelectedItem while open and closing normally must not let a later Escape resurrect it.
        dd.SetOpenAndWait(true);
        RunOnUIThread([&]() { comboBox->SelectedItem = nullptr; });
        WaitForIdle();
        dd.SetOpenAndWait(false);
        FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
        WaitForIdle();
        TestServices::KeyboardHelper->Escape();
        WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(comboBox->SelectedItem);
            VERIFY_IS_NULL(comboBox->SelectionBoxItem);
            VerifyString(L"", comboBox->Text, L"Text");
        });

        // Commit the same text again and clear, then verify moving focus away still suppresses resubmission.
        FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
        RunOnUIThread([&]() { textBox->Text = L"no such item 2"; });
        WaitForIdle();
        FocusTestHelper::EnsureFocus(button, xaml::FocusState::Keyboard);
        WaitForIdle();
        RunOnUIThread([&]() { VerifySelectedString(comboBox, -1, L"no such item 2"); });

        clearSelection();

        LOG_OUTPUT(L"The next commit doesn't bring the cleared value back.");
        FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
        WaitForIdle();
        FocusTestHelper::EnsureFocus(button, xaml::FocusState::Keyboard);
        WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(comboBox->SelectedItem);
            VerifyString(L"", comboBox->Text, L"Text");
            VerifySelectionBox(comboBox, nullptr);
        });

        // Nothing is selected and the text is empty, so the faceplate shows the placeholder now.
        Platform::Object^ placeholder = nullptr;
        RunOnUIThread([&]()
        {
            placeholder = TreeHelper::GetVisualChildByName(comboBox, L"PlaceholderTextBlock");
            VERIFY_IS_NOT_NULL(placeholder);
        });

        LOG_OUTPUT(L"Select an item of the list again.");
        RunOnUIThread([&]() { comboBox->SelectedIndex = 0; });
        WaitForIdle();
        RunOnUIThread([&]() { VerifySelectedString(comboBox, 0, L"One"); });

        auto selectEmptyString = [&]()
        {
            LOG_OUTPUT(L"Set SelectedItem to an empty string: the placeholder replaces the text before.");
            RunOnUIThread([&]()
            {
                // An empty Platform::String^ is null and would clear the selection.
                VERIFY_IS_TRUE(CallProduct(L"SelectedItem", [&]() { comboBox->SelectedItem = wf::PropertyValue::CreateString(L""); }));
            });
            WaitForIdle();
            RunOnUIThread([&]()
            {
                VERIFY_IS_NOT_NULL(comboBox->SelectedItem);
                VERIFY_ARE_EQUAL(-1, comboBox->SelectedIndex);
                VerifyString(L"", comboBox->Text, L"Text");
                auto faceplate = FaceplateOf(comboBox);
                if (faceplate != nullptr)
                {
                    VerifySame(placeholder, faceplate->Content);
                }
            });
        };

        selectEmptyString();
        selectCustomValue(L"fourth");
        RunOnUIThread([&]() { VerifySelectedString(comboBox, -1, L"fourth"); });
        selectEmptyString();
    }

    ref class MutatingStringableItem sealed : public wf::IStringable
    {
    internal:
        MutatingStringableItem(Platform::String^ text, std::function<void()> onToString)
            : m_text(text)
            , m_onToString(std::move(onToString))
        {
        }

    public:
        virtual Platform::String^ ToString()
        {
            if (m_onToString)
            {
                auto fn = std::move(m_onToString);
                m_onToString = nullptr;
                fn();
            }
            return m_text;
        }

    private:
        Platform::String^ m_text;
        std::function<void()> m_onToString;
    };

    void ComboBoxAutomationCoverageIntegrationTests::EditableCustomSelectedItemCallbacksRevalidateState()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        DropDownTracker dd;

        RunOnUIThread([&]()
        {
            comboBox = CreateComboBoxWithStringItems();
            comboBox->IsEditable = true;
            dd.Attach(comboBox);
        });
        WaitForIdle();

        // 1) TryGetStringValue invokes app code (ToString) that clears SelectedItem.
        RunOnUIThread([&]()
        {
            auto mutating = ref new MutatingStringableItem(L"transient", [comboBox]()
            {
                comboBox->SelectedItem = nullptr;
            });
            comboBox->SelectedItem = mutating;
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(comboBox->SelectedItem);
            VERIFY_IS_NULL(comboBox->SelectionBoxItem);
            VerifySelectionBox(comboBox, nullptr);
        });

        // Opening and closing with Escape must not resurrect the cleared item from m_customValueRef.
        dd.SetOpenAndWait(true);
        dd->closed.Reset();
        TestServices::KeyboardHelper->Escape();
        VERIFY_IS_TRUE(dd->closed.WaitForNoThrow(std::chrono::milliseconds(5000)), L"DropDownClosed after Escape");
        WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_IS_NULL(comboBox->SelectedItem);
            VerifyString(L"", comboBox->Text, L"Text");
            VerifySelectionBox(comboBox, nullptr);
        });

        // 2) Faceplate TextBlock.Text callback opens the drop-down before SelectionBoxItem is published.
        RunOnUIThread([&]()
        {
            comboBox->SelectedItem = ref new Platform::String(L"seed");
        });
        WaitForIdle();

        xaml_controls::TextBlock^ faceplateTextBlock = nullptr;
        long long textToken = 0;
        auto callbackCount = std::make_shared<int>(0);
        RunOnUIThread([&]()
        {
            auto faceplate = FaceplateOf(comboBox);
            VERIFY_IS_NOT_NULL(faceplate);
            faceplateTextBlock = dynamic_cast<xaml_controls::TextBlock^>(faceplate->Content);
            VERIFY_IS_NOT_NULL(faceplateTextBlock);
            if (faceplateTextBlock != nullptr)
            {
                textToken = faceplateTextBlock->RegisterPropertyChangedCallback(
                    xaml_controls::TextBlock::TextProperty,
                    ref new xaml::DependencyPropertyChangedCallback([comboBox, callbackCount](xaml::DependencyObject^, xaml::DependencyProperty^)
                    {
                        if (++*callbackCount == 1)
                        {
                            comboBox->IsDropDownOpen = true;
                        }
                    }));
                comboBox->SelectedItem = ref new Platform::String(L"after-open");
            }
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            if (faceplateTextBlock != nullptr)
            {
                faceplateTextBlock->UnregisterPropertyChangedCallback(xaml_controls::TextBlock::TextProperty, textToken);
            }
            VERIFY_IS_TRUE(*callbackCount > 0);
            VERIFY_IS_TRUE(comboBox->IsDropDownOpen);
            VERIFY_IS_NULL(comboBox->SelectionBoxItem);
        });
        dd.SetOpenAndWait(false);
        RunOnUIThread([&]()
        {
            VerifySelectedString(comboBox, -1, L"after-open");
        });

        // 3) SelectedIndex callback setting a custom SelectedItem while a UIElement ComboBoxItem is swapped
        // onto the faceplate must restore the swapped ComboBoxItem before replacing ContentPresenter content.
        xaml_controls::ComboBox^ elementCombo = nullptr;
        xaml_controls::ComboBoxItem^ elementItem = nullptr;
        xaml_controls::TextBlock^ itemContent = nullptr;
        long long selectedIndexToken = 0;
        auto indexCallbackCount = std::make_shared<int>(0);
        RunOnUIThread([&]()
        {
            elementCombo = ref new xaml_controls::ComboBox();
            elementCombo->IsEditable = true;
            elementCombo->Width = 240;
            itemContent = ref new xaml_controls::TextBlock();
            itemContent->Text = L"Element Item";
            elementItem = ref new xaml_controls::ComboBoxItem();
            elementItem->Content = itemContent;
            elementCombo->Items->Append(elementItem);
            elementCombo->Items->Append(ref new Platform::String(L"Second"));
            TestServices::WindowHelper->WindowContent = elementCombo;
            elementCombo->SelectedIndex = 0;
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            selectedIndexToken = elementCombo->RegisterPropertyChangedCallback(
                xaml_primitives::Selector::SelectedIndexProperty,
                ref new xaml::DependencyPropertyChangedCallback([elementCombo, indexCallbackCount](xaml::DependencyObject^, xaml::DependencyProperty^)
                {
                    if (elementCombo->SelectedIndex == -1 && ++*indexCallbackCount == 1)
                    {
                        elementCombo->SelectedItem = ref new Platform::String(L"from-index-callback");
                    }
                }));
            elementCombo->SelectedIndex = -1;
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            elementCombo->UnregisterPropertyChangedCallback(xaml_primitives::Selector::SelectedIndexProperty, selectedIndexToken);
            VERIFY_ARE_EQUAL(1, *indexCallbackCount);
            VERIFY_IS_TRUE(elementItem->Content == itemContent, L"Swapped ComboBoxItem should have its UIElement content restored.");
            VerifySelectedString(elementCombo, -1, L"from-index-callback");
        });

        // 4) Committing text where TextSubmitted selects a list item clears m_customValueRef so re-submitting
        // the prior custom text ("from-index-callback") raises TextSubmitted again rather than being suppressed.
        auto submittedRegistration = CreateSafeEventRegistration(xaml_controls::ComboBox, TextSubmitted);
        auto submittedCount = std::make_shared<int>(0);
        xaml_controls::TextBox^ elementTextBox = nullptr;
        RunOnUIThread([&]()
        {
            submittedRegistration.Attach(elementCombo,
                ref new wf::TypedEventHandler<xaml_controls::ComboBox^, xaml_controls::ComboBoxTextSubmittedEventArgs^>(
                    [submittedCount](xaml_controls::ComboBox^ sender, xaml_controls::ComboBoxTextSubmittedEventArgs^ args)
                    {
                        if (++*submittedCount == 1)
                        {
                            sender->SelectedIndex = 1;
                        }
                        args->Handled = true;
                    }));
            elementTextBox = EditableTextOf(elementCombo);
        });
        WaitForIdle();
        if (elementTextBox != nullptr)
        {
            FocusTestHelper::EnsureFocus(elementTextBox, xaml::FocusState::Keyboard);
            RunOnUIThread([&]() { elementTextBox->Text = L"typed-value"; });
            WaitForIdle();
            TestServices::KeyboardHelper->Enter();
            WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(1, *submittedCount);
                VERIFY_ARE_EQUAL(1, elementCombo->SelectedIndex);
                elementTextBox->Text = L"from-index-callback";
            });
            WaitForIdle();
            TestServices::KeyboardHelper->Enter();
            WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(2, *submittedCount, L"TextSubmitted must fire again for prior custom text after committing a list item.");
            });
        }
    }

    void ComboBoxAutomationCoverageIntegrationTests::EditableMarkupSelectedItemOutsideListIsNotShown()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;

        RunOnUIThread([&]()
        {
            // IsEditable has to be set before SelectedItem.
            auto root = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <ComboBox x:Name='comboBox' Width='200' IsEditable='True' SelectedItem='no such item'>"
                L"    <x:String>One</x:String><x:String>Two</x:String><x:String>Three</x:String>"
                L"  </ComboBox>"
                L"</StackPanel>"));
            comboBox = safe_cast<xaml_controls::ComboBox^>(root->FindName(L"comboBox"));
            TestServices::WindowHelper->WindowContent = root;
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"The value from markup isn't selected, so nothing may report it.");
            VERIFY_IS_NULL(comboBox->SelectedItem);
            VERIFY_ARE_EQUAL(-1, comboBox->SelectedIndex);
            VerifyString(L"", comboBox->Text, L"Text");
            VerifySelectionBox(comboBox, nullptr);

            LOG_OUTPUT(L"Set the same value again, now that the ComboBox is loaded.");
            VERIFY_IS_TRUE(CallProduct(L"SelectedItem", [&]() { comboBox->SelectedItem = L"no such item"; }));
        });
        WaitForIdle();
        RunOnUIThread([&]() { VerifySelectedString(comboBox, -1, L"no such item"); });
    }

    void ComboBoxAutomationCoverageIntegrationTests::EditableTextCallbackDuringEscape()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        DropDownTracker dd;

        RunOnUIThread([&]()
        {
            comboBox = CreateComboBoxWithStringItems();
            comboBox->IsEditable = true;
            comboBox->SelectedIndex = 1;
            dd.Attach(comboBox);
        });
        WaitForIdle();

        RunOnUIThread([&]() { textBox = EditableTextOf(comboBox); });
        if (textBox == nullptr)
        {
            return;
        }

        // Changes the text and presses Escape. The action runs once, in the first Text callback that Escape causes.
        auto escapeWithTextCallback = [&](std::function<void(xaml_controls::ComboBox^)> action)
        {
            auto callCount = std::make_shared<int>(0);
            long long token = 0;

            FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
            RunOnUIThread([&]() { textBox->Text = L"no such item"; });
            WaitForIdle();
            RunOnUIThread([&]()
            {
                token = comboBox->RegisterPropertyChangedCallback(xaml_controls::ComboBox::TextProperty,
                    ref new xaml::DependencyPropertyChangedCallback([callCount, action](xaml::DependencyObject^ sender, xaml::DependencyProperty^)
                    {
                        if (++*callCount == 1)
                        {
                            action(safe_cast<xaml_controls::ComboBox^>(sender));
                        }
                    }));
            });

            TestServices::KeyboardHelper->Escape();
            WaitForIdle();
            RunOnUIThread([&]()
            {
                comboBox->UnregisterPropertyChangedCallback(xaml_controls::ComboBox::TextProperty, token);
                VERIFY_IS_TRUE(*callCount > 0);
            });
        };

        LOG_OUTPUT(L"The callback opens the drop-down: the selection box is empty until the drop-down is closed.");
        dd->opened.Reset();
        escapeWithTextCallback([](xaml_controls::ComboBox^ sender) { sender->IsDropDownOpen = true; });
        dd->opened.WaitForDefault();
        WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(1, comboBox->SelectedIndex);
            VERIFY_IS_NULL(comboBox->SelectionBoxItem);
        });
        dd.SetOpenAndWait(false);
        RunOnUIThread([&]() { VerifySelectedString(comboBox, 1, L"Two"); });

        LOG_OUTPUT(L"The callback selects the third item: the selection box shows that item.");
        escapeWithTextCallback([](xaml_controls::ComboBox^ sender) { sender->SelectedIndex = 2; });
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(2, comboBox->SelectedIndex);
            // ComboBox.Text and textBox->Text aren't checked: the two-way binding transfer from Escape's restore overwrites textBox->Text after the re-entrant SelectedIndex change returns.
            VerifySelectionBox(comboBox, L"Three");
        });
    }

    void ComboBoxAutomationCoverageIntegrationTests::EditableElementItemsKeepSelectionOnCommit()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        xaml_controls::ComboBoxItem^ secondItem = nullptr;
        Platform::Object^ secondContent = nullptr;
        xaml_controls::Button^ button = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        auto textSubmittedCount = std::make_shared<int>(0);
        DropDownTracker dd;
        auto textSubmittedRegistration = CreateSafeEventRegistration(xaml_controls::ComboBox, TextSubmitted);

        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            comboBox = ref new xaml_controls::ComboBox();
            comboBox->Width = 200;
            comboBox->IsEditable = true;
            for (auto text : { L"One", L"Two", L"Three" })
            {
                auto content = ref new xaml_controls::TextBlock();
                content->Text = ref new Platform::String(text);
                auto item = ref new xaml_controls::ComboBoxItem();
                item->Content = content;
                comboBox->Items->Append(item);
            }
            secondItem = safe_cast<xaml_controls::ComboBoxItem^>(comboBox->Items->GetAt(1));
            secondContent = secondItem->Content;
            button = ref new xaml_controls::Button();
            button->Content = L"Button";
            root->Children->Append(comboBox);
            root->Children->Append(button);
            TestServices::WindowHelper->WindowContent = root;
            dd.Attach(comboBox);
            textSubmittedRegistration.Attach(comboBox, [textSubmittedCount]() { ++*textSubmittedCount; });
        });
        WaitForIdle();

        RunOnUIThread([&]() { textBox = EditableTextOf(comboBox); });
        if (textBox == nullptr)
        {
            return;
        }

        auto verifySecondItem = [&]()
        {
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(1, comboBox->SelectedIndex);
                VerifySame(secondItem, comboBox->SelectedItem);
                VerifySame(secondContent, comboBox->SelectionBoxItem);
                VERIFY_ARE_EQUAL(1, dd->selectionChangedCount);
                VERIFY_ARE_EQUAL(0, *textSubmittedCount);
            });
        };

        LOG_OUTPUT(L"Select the second item in the open list and close the list.");
        dd.SetOpenAndWait(true);
        RunOnUIThread([&]() { comboBox->SelectedIndex = 1; });
        WaitForIdle();
        dd.SetOpenAndWait(false);
        verifySecondItem();

        LOG_OUTPUT(L"Press Enter with the list closed.");
        FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
        TestServices::KeyboardHelper->Enter();
        WaitForIdle();
        verifySecondItem();

        LOG_OUTPUT(L"Move the focus to the button.");
        FocusTestHelper::EnsureFocus(button, xaml::FocusState::Keyboard);
        WaitForIdle();
        verifySecondItem();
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
