// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ContentDialogAutomationIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <generic\DependencyObjectTests.h>
#include <generic\FrameworkElementTests.h>

#include <generic\ButtonBaseTests.h>
#include <AutomationClient\AutomationGenericTests.h>
#include <Patterns\InvokePatternHandler.h>
#include <TreeHelper.h>
#include <UIAutomationHelper.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Automation;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ContentDialog {

    namespace
    {
        // For UI Automation, the popup of an open dialog is a window. The dialog inside is a group with the same id.
        void VerifyDialogWindowName(const wchar_t* automationId, const wchar_t* expectedName)
        {
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                auto clientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromWindow();

                wrl::ComPtr<IUIAutomation> automation;
                clientManager->GetAutomation(&automation);
                wrl::ComPtr<IUIAutomationElement> root;
                clientManager->GetCurrentUIAutomationElement(&root);

                Common::AutoVariant controlType;
                controlType.SetInt(UIA_WindowControlTypeId);
                wrl::ComPtr<IUIAutomationCondition> controlTypeCondition;
                LogThrow_IfFailed(automation->CreatePropertyCondition(UIA_ControlTypePropertyId, *(controlType.Storage()), &controlTypeCondition));

                Common::AutoVariant id;
                id.SetString(automationId);
                wrl::ComPtr<IUIAutomationCondition> idCondition;
                LogThrow_IfFailed(automation->CreatePropertyCondition(UIA_AutomationIdPropertyId, *(id.Storage()), &idCondition));

                wrl::ComPtr<IUIAutomationCondition> condition;
                LogThrow_IfFailed(automation->CreateAndCondition(controlTypeCondition.Get(), idCondition.Get(), &condition));

                wrl::ComPtr<IUIAutomationElement> window;
                LogThrow_IfFailed(root->FindFirst(TreeScope_Descendants, condition.Get(), &window));
                VERIFY_IS_NOT_NULL(window.Get());
                if (window)
                {
                    AutoBSTR name;
                    LogThrow_IfFailed(window->get_CurrentName(name.ReleaseAndGetAddressOf()));
                    AutoBSTR::VerifyAreEqual(expectedName, name);
                }
            });
        }
    }

    WCHAR ContentDialogAutomationIntegrationTests::s_contentDialogName[] = L"TestDialog";

    bool ContentDialogAutomationIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ContentDialogAutomationIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ContentDialogAutomationIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    xaml_controls::ContentDialog^ ContentDialogAutomationIntegrationTests::SetupContentDialog()
    {
        xaml_controls::ContentDialog^ contentDialog = nullptr;

        RunOnUIThread([&]()
        {
            contentDialog = safe_cast<xaml_controls::ContentDialog^>(xaml_markup::XamlReader::Load(
                L"<ContentDialog xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                L"    PrimaryButtonText='P'"
                L"    SecondaryButtonText='S'"
                L"    Title='TestDialog'>"
                L"    <StackPanel>"
                L"        <Button Content='B1'/>"
                L"    </StackPanel>"
                L"</ContentDialog>"
                ));

            auto rootGrid = ref new xaml_controls::Grid();
            TestServices::WindowHelper->WindowContent = rootGrid;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            contentDialog->XamlRoot = TestServices::WindowHelper->WindowContent->XamlRoot;
        });

        return contentDialog;
    }

    wf::IAsyncOperation<xaml_controls::ContentDialogResult>^
        ContentDialogAutomationIntegrationTests::OpenContentDialog(xaml_controls::ContentDialog^ contentDialog)
    {
        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::ContentDialog, Opened);
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::ContentDialog, Loaded);

        auto openedEvent = std::make_shared<Event>();
        auto loadedEvent = std::make_shared<Event>();

        wf::IAsyncOperation<xaml_controls::ContentDialogResult>^ showAsyncOperation = nullptr;

        openedRegistration.Attach(contentDialog,
            ref new wf::TypedEventHandler<xaml_controls::ContentDialog^, xaml_controls::ContentDialogOpenedEventArgs^>(
                [openedEvent](xaml_controls::ContentDialog^ sender, xaml_controls::ContentDialogOpenedEventArgs^ args)
        {
            openedEvent->Set();
        }));

        loadedRegistration.Attach(contentDialog, ref new xaml::RoutedEventHandler([loadedEvent](Platform::Object^ sender, xaml::RoutedEventArgs^ e)
        {
            loadedEvent->Set();
        }));

        RunOnUIThread([&]()
        {
            showAsyncOperation = contentDialog->ShowAsync();
        });

        // There are three things that we need to wait for when opening a ContentDialog:
        //
        // First, the opened event needs to be fired, indicating that the ContentDialog has begun opening.
        // Second, the loaded event needs to be fired, indicating that the ContentDialog has been added to the visual tree.
        // Third, we need to wait for the transition-in animation to complete for the ContentDialog to be interactable.
        //
        openedEvent->WaitForDefault();
        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        return showAsyncOperation;
    }

    void ContentDialogAutomationIntegrationTests::CloseContentDialog(xaml_controls::ContentDialog^ contentDialog)
    {
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::ContentDialog, Closed);
        auto unloadedRegistration = CreateSafeEventRegistration(xaml_controls::ContentDialog, Unloaded);

        auto closedEvent = std::make_shared<Event>();
        auto unloadedEvent = std::make_shared<Event>();

        closedRegistration.Attach(contentDialog,
            ref new wf::TypedEventHandler<xaml_controls::ContentDialog^, xaml_controls::ContentDialogClosedEventArgs^>(
                [closedEvent](xaml_controls::ContentDialog^ sender, xaml_controls::ContentDialogClosedEventArgs^ args)
        {
            closedEvent->Set();
        }));

        unloadedRegistration.Attach(contentDialog, ref new xaml::RoutedEventHandler([unloadedEvent](Platform::Object^ sender, xaml::RoutedEventArgs^ e)
        {
            unloadedEvent->Set();
        }));

        RunOnUIThread([&]() { contentDialog->Hide(); });

        closedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
    }

    void ContentDialogAutomationIntegrationTests::VerifyContentDialogAutomationName(xaml_controls::ContentDialog^ contentDialog, const WCHAR *expectedName)
    {
        Automation::AutomationClient::UIAElementInfo uiaInfo;
        uiaInfo.m_Name = expectedName;

        OpenContentDialog(contentDialog);

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            wrl::ComPtr<IUIAutomationElement> spContentDialog;
            wrl::ComPtr<IUIAutomation> spUIAutomation;
            CONTROLTYPEID controlTypeId;
            AutoBSTR name;

            auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);

            spAutomationClientManager->GetAutomation(&spUIAutomation);
            spAutomationClientManager->GetCurrentUIAutomationElement(&spContentDialog);

            LOG_OUTPUT(L"Verifying that the UIA client-side node for ContentDialog exists.");
            VERIFY_IS_NOT_NULL(spContentDialog);

            LOG_OUTPUT(L"Verifying that this client-side node is the right ControlType.");
            spContentDialog->get_CurrentControlType(&controlTypeId);
            VERIFY_ARE_EQUAL(UIA_WindowControlTypeId, controlTypeId);

            LOG_OUTPUT(L"Verifying the UIA Name property from client-side node for ContentDialog.");
            spContentDialog->get_CurrentName(name.ReleaseAndGetAddressOf());
            AutoBSTR::VerifyAreEqual(expectedName, name);
        });

        CloseContentDialog(contentDialog);
    }

    // The dialog must have the title s_contentDialogName, and must not be in the page.
    void ContentDialogAutomationIntegrationTests::VerifyPopupFollowsAutomationName(xaml_controls::ContentDialog^ contentDialog)
    {
        const wchar_t* automationId = L"RenameDialog";
        auto setName = [&](const wchar_t* name)
        {
            xaml_automation::AutomationProperties::SetName(contentDialog, ref new Platform::String(name));
        };

        RunOnUIThread([&]()
        {
            xaml_automation::AutomationProperties::SetAutomationId(contentDialog, ref new Platform::String(automationId));
        });

        // An x:Bind in the markup of the dialog itself sets the name in the Loading event. For a dialog that isn't in the page,
        // that is after ShowAsync has set up the popup.
        auto loadingRegistration = CreateSafeEventRegistration(xaml_controls::ContentDialog, Loading);
        loadingRegistration.Attach(contentDialog, [&]()
        {
            setName(L"Rename report.docx");
        });

        LOG_OUTPUT(L"Open the dialog. Its window must have the name that the dialog got while it was loading.");
        OpenContentDialog(contentDialog);
        VerifyDialogWindowName(automationId, L"Rename report.docx");

        LOG_OUTPUT(L"Change the name while the dialog is open.");
        RunOnUIThread([&]()
        {
            setName(L"Rename budget.xlsx");
        });
        VerifyDialogWindowName(automationId, L"Rename budget.xlsx");

        LOG_OUTPUT(L"Change the name while the dialog is closing, and cancel the closing.");
        auto closingRegistration = CreateSafeEventRegistration(xaml_controls::ContentDialog, Closing);
        closingRegistration.Attach(contentDialog, ref new wf::TypedEventHandler<xaml_controls::ContentDialog^, xaml_controls::ContentDialogClosingEventArgs^>(
            [&](xaml_controls::ContentDialog^, xaml_controls::ContentDialogClosingEventArgs^ args)
        {
            setName(L"Rename notes.txt");
            args->Cancel = true;
        }));
        RunOnUIThread([&]()
        {
            contentDialog->Hide();
        });
        TestServices::WindowHelper->WaitForIdle();
        closingRegistration.Detach();
        VerifyDialogWindowName(automationId, L"Rename notes.txt");

        LOG_OUTPUT(L"Clear the name. The dialog's title must name the window again.");
        RunOnUIThread([&]()
        {
            contentDialog->ClearValue(xaml_automation::AutomationProperties::NameProperty);
        });
        VerifyDialogWindowName(automationId, s_contentDialogName);

        CloseContentDialog(contentDialog);
    }

    //
    // Test Cases
    //
    void ContentDialogAutomationIntegrationTests::VerifyDefaultAutomationName()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ContentDialog^ contentDialogWithName = SetupContentDialog();
        xaml_controls::ContentDialog^ contentDialogWithTitle = SetupContentDialog();
        xaml_controls::ContentDialog^ contentDialogWithContent = SetupContentDialog();
        xaml_controls::ContentDialog^ contentDialogWithLongContent = SetupContentDialog();
        xaml_controls::ContentDialog^ contentDialogWithContentWithCarriageReturn = SetupContentDialog();
        xaml_controls::ContentDialog^ contentDialogWithNothing = SetupContentDialog();

        RunOnUIThread([&]()
        {
            contentDialogWithName->Title = nullptr;
            xaml_automation::AutomationProperties::SetName(contentDialogWithName, ref new Platform::String(s_contentDialogName));

            contentDialogWithContent->Title = nullptr;
            contentDialogWithContent->Content = ref new Platform::String(s_contentDialogName);

            contentDialogWithLongContent->Title = nullptr;
            contentDialogWithLongContent->Content = ref new Platform::String(L"    1  2    3  4    5  6    7  8    9  10    11  12    13  14    15  16    17  18    19  20    21  22");

            contentDialogWithContentWithCarriageReturn->Title = nullptr;
            contentDialogWithContentWithCarriageReturn->Content = ref new Platform::String(L"1 2 3 4 5\r\n6 7 8 9 10");

            contentDialogWithNothing->Title = nullptr;
            contentDialogWithNothing->Content = nullptr;
        });

        LOG_OUTPUT(L"Performing verification on the ContentDialog with AutomationProperties.Name set.");
        VerifyContentDialogAutomationName(contentDialogWithName, s_contentDialogName);
        LOG_OUTPUT(L"Performing verification on the ContentDialog with a title.");
        VerifyContentDialogAutomationName(contentDialogWithTitle, s_contentDialogName);
        LOG_OUTPUT(L"Performing verification on the ContentDialog with content.");
        VerifyContentDialogAutomationName(contentDialogWithContent, s_contentDialogName);
        LOG_OUTPUT(L"Performing verification on the ContentDialog with long content.");
        VerifyContentDialogAutomationName(contentDialogWithLongContent, L"    1  2    3  4    5  6    7  8    9  10    11  12    13  14    15  16    17  18    19  20...");
        LOG_OUTPUT(L"Performing verification on the ContentDialog with content containing a carriage return.");
        VerifyContentDialogAutomationName(contentDialogWithContentWithCarriageReturn, L"1 2 3 4 5...");

        LOG_OUTPUT(L"Performing verification on the ContentDialog with nothing set. We have nothing with which to retrieve the ContentDialog, so we expect the automation peer to be unretrievable.");

        OpenContentDialog(contentDialogWithNothing);

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            wrl::ComPtr<IUIAutomationElement> spContentDialog;

            Automation::AutomationClient::UIAElementInfo uiaInfo;
            uiaInfo.m_Name = s_contentDialogName;

            auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);
            spAutomationClientManager->GetCurrentUIAutomationElement(&spContentDialog);

            LOG_OUTPUT(L"Verifying that we couldn't get the UIA client-side node for ContentDialog.");
            VERIFY_IS_NULL(spContentDialog);
        });

        CloseContentDialog(contentDialogWithNothing);
    }

    void ContentDialogAutomationIntegrationTests::DoesSupportEssentialPatterns()
    {
        TestCleanupWrapper cleanup;
        Automation::AutomationClient::UIAElementInfo uiaInfo;
        uiaInfo.m_Name = s_contentDialogName;
        xaml_controls::ContentDialog^ contentDialog = nullptr;

        contentDialog = SetupContentDialog();
        OpenContentDialog(contentDialog);

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            wrl::ComPtr<IUIAutomationElement> spContentDialog;
            wrl::ComPtr<IUIAutomation> spUIAutomation;
            wrl::ComPtr<IUIAutomationWindowPattern> spUIAutomationWindowPattern;
            Common::AutoVariant autoVar;

            auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);

            spAutomationClientManager->GetAutomation(&spUIAutomation);
            spAutomationClientManager->GetCurrentUIAutomationElement(&spContentDialog);

            LOG_OUTPUT(L"Verifying UIA Client side node for ContentDialog exists.");
            VERIFY_IS_NOT_NULL(spContentDialog);
            LogThrow_IfFailedWithMessage(spContentDialog->GetCurrentPatternAs(UIA_WindowPatternId, __uuidof(IUIAutomationWindowPattern), &spUIAutomationWindowPattern), L"ComboBoxAutomationIntegrationTests::VerifySizePosLevelFromMarkup: Failed getting Selection Pattern.");
            VERIFY_IS_NOT_NULL(spUIAutomationWindowPattern);
        });

        CloseContentDialog(contentDialog);
    }

    void ContentDialogAutomationIntegrationTests::DoesPopupUseDialogsAutomationId()
    {
        TestCleanupWrapper cleanup;

        Automation::AutomationClient::UIAElementInfo uiaInfo;
        uiaInfo.m_Name = s_contentDialogName;

        xaml_controls::ContentDialog^ contentDialog = nullptr;
        const wchar_t* expectedAutomationId = L"CustomContentDialogAutomationId";

        contentDialog = SetupContentDialog();

        RunOnUIThread([&]()
        {
            xaml_automation::AutomationProperties::SetAutomationId(contentDialog, ref new Platform::String(expectedAutomationId));
        });

        OpenContentDialog(contentDialog);

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto automationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);

            wrl::ComPtr<IUIAutomationElement> contentDialogPeer;
            automationClientManager->GetCurrentUIAutomationElement(&contentDialogPeer);

            AutoBSTR automationId;
            LogThrow_IfFailed(contentDialogPeer->get_CurrentAutomationId(automationId.ReleaseAndGetAddressOf()));
            AutoBSTR::VerifyAreEqual(expectedAutomationId, automationId);
        });

        CloseContentDialog(contentDialog);
    }

    void ContentDialogAutomationIntegrationTests::DoesPopupFollowDialogsAutomationName()
    {
        TestCleanupWrapper cleanup;

        VerifyPopupFollowsAutomationName(SetupContentDialog());
    }

    void ContentDialogAutomationIntegrationTests::DoesPopupFollowAutomationNameOfDialogFromCode()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            TestServices::WindowHelper->WindowContent = ref new xaml_controls::Grid();
        });
        TestServices::WindowHelper->WaitForIdle();

        // A dialog from code gets its style, and with it its template, later than one from markup.
        xaml_controls::ContentDialog^ contentDialog = nullptr;
        RunOnUIThread([&]()
        {
            contentDialog = ref new xaml_controls::ContentDialog();
            contentDialog->Title = ref new Platform::String(s_contentDialogName);
            contentDialog->CloseButtonText = L"Close";
            contentDialog->XamlRoot = TestServices::WindowHelper->WindowContent->XamlRoot;
        });

        VerifyPopupFollowsAutomationName(contentDialog);
    }

    void ContentDialogAutomationIntegrationTests::DoesAutomationNameUpdateWithInMarkupDialogs()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ContentDialog^ contentDialog = nullptr;
        const wchar_t* expectedFirstAutomationName = L"First Title";
        const wchar_t* expectedSecondAutomationName = L"Second Title";

        RunOnUIThread([&]()
        {
            contentDialog = safe_cast<xaml_controls::ContentDialog^>(xaml_markup::XamlReader::Load(
                LR"(<ContentDialog xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
                        PrimaryButtonText="Primary"
                        />)"));

            contentDialog->Title = ref new Platform::String(expectedFirstAutomationName);

            TestServices::WindowHelper->WindowContent = contentDialog;
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Open the dialog with its initial title and verify that we can find the automation peer using that title.");
        OpenContentDialog(contentDialog);

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            Automation::AutomationClient::UIAElementInfo uiaInfo;
            uiaInfo.m_Name = const_cast<wchar_t*>(expectedFirstAutomationName);

            auto automationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);

            LOG_OUTPUT(L"Verify that we can find the dialog using the title as the automation name.");
            wrl::ComPtr<IUIAutomationElement> contentDialogPeer;
            automationClientManager->GetCurrentUIAutomationElement(&contentDialogPeer);
            VERIFY_IS_NOT_NULL(contentDialogPeer.Get());

            LOG_OUTPUT(L"Make sure we found the actual dialog's peer and not just the title's textblock.");
            CONTROLTYPEID controlType;
            LogThrow_IfFailed(contentDialogPeer->get_CurrentControlType(&controlType));
            VERIFY_ARE_EQUAL(controlType, UIA_WindowControlTypeId);
        });

        LOG_OUTPUT(L"Make sure we found the actual dialog's peer and not just the title's textblock.");
        CloseContentDialog(contentDialog);

        RunOnUIThread([&]()
        {
            contentDialog->Title = ref new Platform::String(expectedSecondAutomationName);
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Re-open the dialog with its second title and verify that we can find the automation peer using that title.");
        OpenContentDialog(contentDialog);

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            Automation::AutomationClient::UIAElementInfo uiaInfo;
            uiaInfo.m_Name = const_cast<wchar_t*>(expectedSecondAutomationName);

            auto automationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);

            LOG_OUTPUT(L"Verify that we can find the dialog using the title as the automation name.");
            wrl::ComPtr<IUIAutomationElement> contentDialogPeer;
            automationClientManager->GetCurrentUIAutomationElement(&contentDialogPeer);
            VERIFY_IS_NOT_NULL(contentDialogPeer.Get());

            LOG_OUTPUT(L"Make sure we found the actual dialog's peer and not just the title's textblock.");
            CONTROLTYPEID controlType;
            LogThrow_IfFailed(contentDialogPeer->get_CurrentControlType(&controlType));
            VERIFY_ARE_EQUAL(controlType, UIA_WindowControlTypeId);
        });

        CloseContentDialog(contentDialog);
    }

    void ContentDialogAutomationIntegrationTests::DoesContentDialogSetIsDialogPropertyToTrueByDefault()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ContentDialog^ contentDialog = SetupContentDialog();
        VERIFY_IS_NOT_NULL(contentDialog);

        OpenContentDialog(contentDialog);

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            Automation::AutomationClient::UIAElementInfo uiaInfo;
            uiaInfo.m_Name = s_contentDialogName;

            // Get the popup window where IsDialog is set
            auto automationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);
            VERIFY_IS_NOT_NULL(automationClientManager);

            wrl::ComPtr<IUIAutomationElement> element;
            automationClientManager->GetCurrentUIAutomationElement(&element);
            VERIFY_IS_NOT_NULL(element);

            wrl::ComPtr<IUIAutomationElement9> element9;
            VERIFY_SUCCEEDED(element->QueryInterface(__uuidof(IUIAutomationElement9), &element9));
            VERIFY_IS_NOT_NULL(element9);

            BOOL isDialog = FALSE;
            VERIFY_SUCCEEDED(element9->get_CurrentIsDialog(&isDialog));
            VERIFY_IS_TRUE(isDialog == TRUE);
        });

        CloseContentDialog(contentDialog);
    }

    void ContentDialogAutomationIntegrationTests::IsTitleExposedAsHeading()
    {
        TestCleanupWrapper cleanup;

        const wchar_t* titleText = L"HeadingTitle";
        const wchar_t* bodyText = L"BodyText";
        xaml_controls::ContentDialog^ contentDialog = nullptr;

        RunOnUIThread([&]()
        {
            contentDialog = safe_cast<xaml_controls::ContentDialog^>(xaml_markup::XamlReader::Load(
                LR"(<ContentDialog xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
                        PrimaryButtonText="P"
                        Title="HeadingTitle"
                        Content="BodyText" />)"));

            TestServices::WindowHelper->WindowContent = ref new xaml_controls::Grid();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            contentDialog->XamlRoot = TestServices::WindowHelper->WindowContent->XamlRoot;
        });

        OpenContentDialog(contentDialog);

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            Automation::AutomationClient::UIAElementInfo uiaInfo;
            uiaInfo.m_Name = titleText;

            auto automationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);

            wrl::ComPtr<IUIAutomation> automation;
            automationClientManager->GetAutomation(&automation);

            wrl::ComPtr<IUIAutomationElement> dialogElement;
            automationClientManager->GetCurrentUIAutomationElement(&dialogElement);
            VERIFY_IS_NOT_NULL(dialogElement.Get());

            CONTROLTYPEID dialogControlType;
            LogThrow_IfFailed(dialogElement->get_CurrentControlType(&dialogControlType));
            VERIFY_ARE_EQUAL(UIA_WindowControlTypeId, dialogControlType);

            auto findTextElement = [&](const wchar_t* name)
            {
                Common::AutoVariant nameVar;
                nameVar.SetString(name);
                wrl::ComPtr<IUIAutomationCondition> nameCondition;
                LogThrow_IfFailed(automation->CreatePropertyCondition(UIA_NamePropertyId, *(nameVar.Storage()), &nameCondition));

                Common::AutoVariant controlTypeVar;
                controlTypeVar.SetInt(UIA_TextControlTypeId);
                wrl::ComPtr<IUIAutomationCondition> controlTypeCondition;
                LogThrow_IfFailed(automation->CreatePropertyCondition(UIA_ControlTypePropertyId, *(controlTypeVar.Storage()), &controlTypeCondition));

                wrl::ComPtr<IUIAutomationCondition> condition;
                LogThrow_IfFailed(automation->CreateAndCondition(nameCondition.Get(), controlTypeCondition.Get(), &condition));

                wrl::ComPtr<IUIAutomationElement> element;
                LogThrow_IfFailed(dialogElement->FindFirst(TreeScope_Descendants, condition.Get(), &element));
                VERIFY_IS_NOT_NULL(element.Get());
                if (!element) { return static_cast<HEADINGLEVELID>(0); }

                wrl::ComPtr<IUIAutomationElement8> element8;
                VERIFY_SUCCEEDED(element.As(&element8));

                HEADINGLEVELID headingLevel = 0;
                VERIFY_SUCCEEDED(element8->get_CurrentHeadingLevel(&headingLevel));
                return headingLevel;
            };

            // Log both checks instead of stopping at the first failure, so a fix-revert run shows each one.
            WEX::TestExecution::DisableVerifyExceptions disableVerifyExceptions;

            LOG_OUTPUT(L"The title text must be exposed as a level 1 heading.");
            VERIFY_ARE_EQUAL(static_cast<HEADINGLEVELID>(HeadingLevel1), findTextElement(titleText));

            LOG_OUTPUT(L"The body text must not be exposed as a heading.");
            VERIFY_ARE_EQUAL(static_cast<HEADINGLEVELID>(HeadingLevel_None), findTextElement(bodyText));
        });

        CloseContentDialog(contentDialog);
    }
    void ContentDialogAutomationIntegrationTests::TitleHeadingSurvivesTemplateChangesAndReopen()
    {
        TestCleanupWrapper cleanup;
        auto contentDialog = SetupContentDialog();

        RunOnUIThread([&]()
        {
            contentDialog->Title = ref new Platform::String(L"LifecycleInitialTitle");
            contentDialog->Content = ref new Platform::String(L"LifecycleBody");
        });
        OpenContentDialog(contentDialog);

        auto getTextHeadingLevel = [](const wchar_t* name)
        {
            HEADINGLEVELID headingLevel = 0;
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                // Match Name AND Text control type: the dialog's own window element has the title as its Name too.
                wrl::ComPtr<IUIAutomation> automation;
                LogThrow_IfFailed(CoCreateInstance(CLSID_CUIAutomation8, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&automation)));
                wrl::ComPtr<IUIAutomationElement> root;
                LogThrow_IfFailed(automation->ElementFromHandle(reinterpret_cast<UIA_HWND>(TestServices::WindowHelper->GetUIAWindowHandle()), &root));

                Common::AutoVariant nameVar;
                nameVar.SetString(name);
                wrl::ComPtr<IUIAutomationCondition> nameCondition;
                LogThrow_IfFailed(automation->CreatePropertyCondition(UIA_NamePropertyId, *(nameVar.Storage()), &nameCondition));
                Common::AutoVariant controlTypeVar;
                controlTypeVar.SetInt(UIA_TextControlTypeId);
                wrl::ComPtr<IUIAutomationCondition> controlTypeCondition;
                LogThrow_IfFailed(automation->CreatePropertyCondition(UIA_ControlTypePropertyId, *(controlTypeVar.Storage()), &controlTypeCondition));
                wrl::ComPtr<IUIAutomationCondition> condition;
                LogThrow_IfFailed(automation->CreateAndCondition(nameCondition.Get(), controlTypeCondition.Get(), &condition));

                wrl::ComPtr<IUIAutomationElement> element;
                LogThrow_IfFailed(root->FindFirst(TreeScope_Descendants, condition.Get(), &element));
                VERIFY_IS_NOT_NULL(element.Get());
                if (!element) { return; }

                wrl::ComPtr<IUIAutomationElement8> element8;
                VERIFY_SUCCEEDED(element.As(&element8));
                if (!element8) { return; }
                VERIFY_SUCCEEDED(element8->get_CurrentHeadingLevel(&headingLevel));
            });
            LOG_OUTPUT(L"'%s' HeadingLevel: %d", name, headingLevel);
            return headingLevel;
        };

        WEX::TestExecution::DisableVerifyExceptions disableVerifyExceptions;

        VERIFY_ARE_EQUAL(static_cast<HEADINGLEVELID>(HeadingLevel1), getTextHeadingLevel(L"LifecycleInitialTitle"));
        VERIFY_ARE_EQUAL(static_cast<HEADINGLEVELID>(HeadingLevel_None), getTextHeadingLevel(L"LifecycleBody"));

        LOG_OUTPUT(L"An app TitleTemplate keeps its own heading level while the dialog is open.");
        RunOnUIThread([&]()
        {
            contentDialog->TitleTemplate = safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(
                LR"(<DataTemplate xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation">
                        <TextBlock Text="{Binding}" AutomationProperties.HeadingLevel="Level3" />
                    </DataTemplate>)"));
            contentDialog->Title = ref new Platform::String(L"LifecycleTemplatedTitle");
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(static_cast<HEADINGLEVELID>(HeadingLevel3), getTextHeadingLevel(L"LifecycleTemplatedTitle"));

        LOG_OUTPUT(L"Clearing TitleTemplate while Title is null restores the built-in heading for the next string.");
        RunOnUIThread([&]()
        {
            contentDialog->Title = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            contentDialog->TitleTemplate = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            contentDialog->Title = ref new Platform::String(L"LifecycleRestoredTitle");
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(static_cast<HEADINGLEVELID>(HeadingLevel1), getTextHeadingLevel(L"LifecycleRestoredTitle"));

        LOG_OUTPUT(L"A UIElement Title is not overwritten, and switching back to a string restores Level1.");
        RunOnUIThread([&]()
        {
            auto title = ref new xaml_controls::TextBlock();
            title->Text = L"LifecycleElementTitle";
            xaml_automation::AutomationProperties::SetHeadingLevel(title, xaml_automation_peers::AutomationHeadingLevel::Level2);
            contentDialog->Title = title;
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(static_cast<HEADINGLEVELID>(HeadingLevel2), getTextHeadingLevel(L"LifecycleElementTitle"));
        RunOnUIThread([&]()
        {
            contentDialog->Title = ref new Platform::String(L"LifecycleAfterElementTitle");
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(static_cast<HEADINGLEVELID>(HeadingLevel1), getTextHeadingLevel(L"LifecycleAfterElementTitle"));

        LOG_OUTPUT(L"Reopening with no title and then supplying boxed content preserves title heading semantics.");
        CloseContentDialog(contentDialog);
        RunOnUIThread([&]()
        {
            contentDialog->Title = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();
        OpenContentDialog(contentDialog);
        RunOnUIThread([&]()
        {
            contentDialog->Title = 424242;
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(static_cast<HEADINGLEVELID>(HeadingLevel1), getTextHeadingLevel(L"424242"));
        VERIFY_ARE_EQUAL(static_cast<HEADINGLEVELID>(HeadingLevel_None), getTextHeadingLevel(L"LifecycleBody"));

        CloseContentDialog(contentDialog);
    }
} } } } } } // Microsoft::UI::Xaml::Tests::Controls::Button
