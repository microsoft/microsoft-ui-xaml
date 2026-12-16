// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "TextGripperDataIntegrationTests.h"
#include "TextGripperTestHooks.h"
#include "TextLayoutTestHelpers.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Foundation::Text::TextLayoutTestHelpers;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Text {

    namespace
    {
        const float c_sentinel = 1234.5f;

        TextGripperTestHooks::JupiterGripperData SentinelData()
        {
            TextGripperTestHooks::JupiterGripperData data;
            data.Start.CenterLocalCoordinate.X = c_sentinel;
            data.Start.CenterLocalCoordinate.Y = c_sentinel;
            data.End.CenterLocalCoordinate.X = c_sentinel;
            data.End.CenterLocalCoordinate.Y = c_sentinel;
            return data;
        }

        bool IsUnchanged(const TextGripperTestHooks::JupiterGripperData& data)
        {
            return data.Start.CenterLocalCoordinate.X == c_sentinel && data.Start.CenterLocalCoordinate.Y == c_sentinel
                && data.End.CenterLocalCoordinate.X == c_sentinel && data.End.CenterLocalCoordinate.Y == c_sentinel;
        }
    }

    bool TextGripperDataIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool TextGripperDataIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void TextGripperDataIntegrationTests::VerifyGripperDataHookRequiresShownGrippers()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 500), 1.0f);

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::TextBlock^ textBlock = nullptr;
        xaml_controls::RichTextBlock^ richTextBlock = nullptr;
        xaml_controls::RichTextBlock^ readOnlyBlock = nullptr;
        xaml_controls::RichTextBlockOverflow^ linkedOverflow = nullptr;
        xaml_controls::RichTextBlockOverflow^ unlinkedOverflow = nullptr;
        xaml_controls::Border^ border = nullptr;
        xaml_docs::Run^ textBlockRun = nullptr;
        xaml_docs::Run^ richTextRun = nullptr;

        RunOnUIThread([&]()
        {
            textBlock = ref new xaml_controls::TextBlock();
            textBlock->IsTextSelectionEnabled = true;
            textBlockRun = ref new xaml_docs::Run();
            textBlockRun->Text = L"selectable text";
            textBlock->Inlines->Append(textBlockRun);

            // One 30 px line fits; the second paragraph flows into the linked overflow.
            richTextBlock = CreateRichTextBlock(300, 20, L"Segoe UI");
            richTextBlock->IsTextSelectionEnabled = true;
            richTextBlock->LineStackingStrategy = xaml::LineStackingStrategy::BlockLineHeight;
            richTextBlock->LineHeight = 30;
            richTextBlock->Height = 45;
            richTextRun = AppendParagraphWithRun(richTextBlock, L"first paragraph");
            AppendParagraphWithRun(richTextBlock, L"second paragraph");
            linkedOverflow = ref new xaml_controls::RichTextBlockOverflow();
            richTextBlock->OverflowContentTarget = linkedOverflow;

            readOnlyBlock = CreateRichTextBlock(300, 20, L"Segoe UI");
            readOnlyBlock->IsTextSelectionEnabled = false;
            AppendParagraphWithRun(readOnlyBlock, L"not selectable");

            unlinkedOverflow = ref new xaml_controls::RichTextBlockOverflow();
            border = ref new xaml_controls::Border();
            border->Width = 20;
            border->Height = 20;

            root = CreateTopLeftPanel();
            root->Children->Append(textBlock);
            root->Children->Append(richTextBlock);
            root->Children->Append(linkedOverflow);
            root->Children->Append(readOnlyBlock);
            root->Children->Append(unlinkedOverflow);
            root->Children->Append(border);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(richTextBlock->HasOverflowContent);
            VERIFY_IS_NULL(unlinkedOverflow->ContentSource);

            // Programmatic selections: grippers are only shown for touch and pen selection.
            textBlock->Select(PositionAt(textBlockRun->ContentStart, 0), PositionAt(textBlockRun->ContentStart, 10));
            richTextBlock->Select(PositionAt(richTextRun->ContentStart, 0), PositionAt(richTextRun->ContentStart, 5));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(std::wstring(L"selectable"), std::wstring(textBlock->SelectedText->Data()));
            VERIFY_ARE_EQUAL(std::wstring(L"first"), std::wstring(richTextBlock->SelectedText->Data()));

            auto hooks = TextGripperTestHooks::GetForCurrentThread();
            VERIFY_IS_NOT_NULL(hooks.Get());

            struct Case
            {
                const wchar_t* name;
                Platform::Object^ element;
            };
            const Case textElements[] = {
                { L"selectable TextBlock", textBlock },
                { L"selectable RichTextBlock", richTextBlock },
                // Safe only while no grippers are shown: the hook fails before its overflow handling, which would otherwise treat the overflow like a TextBlock.
                { L"overflow of the selectable RichTextBlock", linkedOverflow },
                { L"RichTextBlock without selection support", readOnlyBlock },
                { L"overflow without a source", unlinkedOverflow },
            };
            for (const auto& testCase : textElements)
            {
                auto data = SentinelData();
                const HRESULT hr = hooks->GetGripperData(reinterpret_cast<IInspectable*>(testCase.element), &data);
                LOG_OUTPUT(L"%s: 0x%08x", testCase.name, hr);
                VERIFY_IS_TRUE(FAILED(hr), testCase.name);
                VERIFY_ARE_NOT_EQUAL(E_NOTIMPL, hr, L"Text elements are supported by the hook");
                VERIFY_IS_TRUE(IsUnchanged(data), L"No gripper data is written");
            }

            auto data = SentinelData();
            const HRESULT hr = hooks->GetGripperData(reinterpret_cast<IInspectable*>(border), &data);
            LOG_OUTPUT(L"Border: 0x%08x", hr);
            VERIFY_ARE_EQUAL(E_NOTIMPL, hr, L"Elements without text selection are not supported");
            VERIFY_IS_TRUE(IsUnchanged(data), L"No gripper data is written");
        });
    }

    } }
} } } }
