// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "VisualTreeHelperApiIntegrationTests.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <WindowAutoCloser.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace
{
    template <typename TFunc>
    HRESULT CaptureHResult(TFunc&& func)
    {
        try
        {
            func();
        }
        catch (Platform::Exception^ e)
        {
            return e->HResult;
        }
        return S_OK;
    }

    bool IsSameObject(Platform::Object^ first, Platform::Object^ second)
    {
        if (first == nullptr || second == nullptr)
        {
            return first == nullptr && second == nullptr;
        }
        Microsoft::WRL::ComPtr<IUnknown> firstUnknown;
        Microsoft::WRL::ComPtr<IUnknown> secondUnknown;
        VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(first)->QueryInterface(IID_PPV_ARGS(&firstUnknown)));
        VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(second)->QueryInterface(IID_PPV_ARGS(&secondUnknown)));
        return firstUnknown.Get() == secondUnknown.Get();
    }

    bool ContainsPopup(wfc::IVectorView<xaml_primitives::Popup^>^ popups, xaml_primitives::Popup^ popup)
    {
        for (unsigned int i = 0; i < popups->Size; ++i)
        {
            if (IsSameObject(popups->GetAt(i), popup))
            {
                return true;
            }
        }
        return false;
    }

    void VerifyAllOpen(wfc::IVectorView<xaml_primitives::Popup^>^ popups)
    {
        for (unsigned int i = 0; i < popups->Size; ++i)
        {
            auto popup = popups->GetAt(i);
            VERIFY_IS_NOT_NULL(popup);
            if (popup != nullptr)
            {
                VERIFY_IS_TRUE(popup->IsOpen);
            }
        }
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Framework { namespace Collections {

    bool VisualTreeHelperApiIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool VisualTreeHelperApiIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool VisualTreeHelperApiIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void VisualTreeHelperApiIntegrationTests::GetOpenPopupsForWindowReturnsStableViewOfOpenPopups()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;
        xaml_controls::Grid^ root = nullptr;
        xaml_primitives::Popup^ popup = nullptr;

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            root = ref new xaml_controls::Grid();
            popup = ref new xaml_primitives::Popup();
            auto popupChild = ref new xaml_controls::Border();
            popupChild->Width = 50;
            popupChild->Height = 50;
            popup->Child = popupChild;
            root->Children->Append(popup);
            window->Content = root;
            window->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            popup->IsOpen = true;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(popup->XamlRoot);
            if (popup->XamlRoot == nullptr)
            {
                return;
            }
            LOG_OUTPUT(L"The open popup is reported for its own XamlRoot.");
            VERIFY_IS_TRUE(ContainsPopup(xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(popup->XamlRoot), popup));

            LOG_OUTPUT(L"GetOpenPopups for the window returns a view of open popups only, consistently across calls.");
            auto forWindow = xaml_media::VisualTreeHelper::GetOpenPopups(window.get());
            VERIFY_IS_NOT_NULL(forWindow);
            if (forWindow == nullptr)
            {
                return;
            }
            LOG_OUTPUT(L"GetOpenPopups(Window) returned %u popup(s).", forWindow->Size);
            VerifyAllOpen(forWindow);
            auto again = xaml_media::VisualTreeHelper::GetOpenPopups(window.get());
            VERIFY_ARE_EQUAL(forWindow->Size, again->Size);
            for (unsigned int i = 0; i < forWindow->Size && i < again->Size; ++i)
            {
                VERIFY_IS_TRUE(IsSameObject(forWindow->GetAt(i), again->GetAt(i)));
            }

            popup->IsOpen = false;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"After the popup closes neither query reports it.");
            auto afterClose = xaml_media::VisualTreeHelper::GetOpenPopups(window.get());
            VERIFY_IS_NOT_NULL(afterClose);
            if (afterClose != nullptr)
            {
                VERIFY_IS_FALSE(ContainsPopup(afterClose, popup));
                VerifyAllOpen(afterClose);
            }
            VERIFY_IS_FALSE(ContainsPopup(xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(root->XamlRoot), popup));
        });
    }

    void VisualTreeHelperApiIntegrationTests::ChildAndParentQueriesRejectInvalidArguments()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::StackPanel^ panel = nullptr;
        xaml_controls::Border^ child = nullptr;
        xaml_controls::RichTextBlock^ richTextBlock = nullptr;
        xaml_controls::Button^ embedded = nullptr;

        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            panel = ref new xaml_controls::StackPanel();
            child = ref new xaml_controls::Border();
            panel->Children->Append(child);

            richTextBlock = ref new xaml_controls::RichTextBlock();
            auto paragraph = ref new xaml::Documents::Paragraph();
            auto container = ref new xaml::Documents::InlineUIContainer();
            embedded = ref new xaml_controls::Button();
            embedded->Content = ref new Platform::String(L"e");
            container->Child = embedded;
            paragraph->Inlines->Append(container);
            richTextBlock->Blocks->Append(paragraph);

            root->Children->Append(panel);
            root->Children->Append(richTextBlock);
            TestServices::WindowHelper->WindowContent = root;

            LOG_OUTPUT(L"Before layout, the parent of an inline-hosted element is never a non-UIElement.");
            auto earlyParent = xaml_media::VisualTreeHelper::GetParent(embedded);
            VERIFY_IS_TRUE(earlyParent == nullptr || IsSameObject(earlyParent, richTextBlock));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            DisableErrorReportingScopeGuard errorGuard;
            ::Windows::UI::Color red;
            red.A = 255;
            red.R = 255;
            red.G = 0;
            red.B = 0;
            auto brush = ref new xaml_media::SolidColorBrush(red);

            LOG_OUTPUT(L"Child queries on a non-UIElement fail; its parent is null while it is detached.");
            VERIFY_ARE_EQUAL(E_UNEXPECTED, CaptureHResult([&]() { xaml_media::VisualTreeHelper::GetChildrenCount(brush); }));
            VERIFY_ARE_EQUAL(E_UNEXPECTED, CaptureHResult([&]() { xaml_media::VisualTreeHelper::GetChild(brush, 0); }));
            VERIFY_IS_NULL(xaml_media::VisualTreeHelper::GetParent(brush));

            LOG_OUTPUT(L"Valid queries still describe the unchanged tree.");
            VERIFY_ARE_EQUAL(1, xaml_media::VisualTreeHelper::GetChildrenCount(panel));
            VERIFY_IS_TRUE(IsSameObject(xaml_media::VisualTreeHelper::GetChild(panel, 0), child));
            VERIFY_IS_TRUE(IsSameObject(xaml_media::VisualTreeHelper::GetParent(child), panel));
            VERIFY_ARE_EQUAL(1u, panel->Children->Size);

            LOG_OUTPUT(L"The parent of an element hosted in an InlineUIContainer is the RichTextBlock.");
            VERIFY_IS_TRUE(IsSameObject(xaml_media::VisualTreeHelper::GetParent(embedded), richTextBlock));
        });
    }

} } } } } }
