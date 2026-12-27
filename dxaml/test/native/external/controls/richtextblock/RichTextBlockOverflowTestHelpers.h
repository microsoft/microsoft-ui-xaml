// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <XamlTailored.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace RichTextBlock {

// Helpers shared by the RichTextBlockOverflow*IntegrationTests classes.
namespace RichTextBlockOverflowTestHelpers {

    inline xaml_docs::Run^ CreateRun(Platform::String^ text)
    {
        auto run = ref new xaml_docs::Run();
        run->Text = text;
        return run;
    }

    // Appends a paragraph holding one Run with 'text' and returns that Run.
    inline xaml_docs::Run^ AppendParagraph(xaml_controls::RichTextBlock^ richTextBlock, Platform::String^ text)
    {
        auto run = CreateRun(text);
        auto paragraph = ref new xaml_docs::Paragraph();
        paragraph->Inlines->Append(run);
        richTextBlock->Blocks->Append(paragraph);
        return run;
    }

    // A 300 px wide, left-aligned RichTextBlock that shows exactly one 30 px line of 20 px Consolas text.
    inline xaml_controls::RichTextBlock^ CreateOneLineRichTextBlock()
    {
        auto richTextBlock = ref new xaml_controls::RichTextBlock();
        richTextBlock->HorizontalAlignment = xaml::HorizontalAlignment::Left;
        richTextBlock->Width = 300;
        richTextBlock->Height = 30;
        richTextBlock->FontSize = 20;
        richTextBlock->FontFamily = ref new xaml_media::FontFamily(L"Consolas");
        richTextBlock->LineStackingStrategy = xaml::LineStackingStrategy::BlockLineHeight;
        richTextBlock->LineHeight = 30;
        return richTextBlock;
    }

    // Makes 'overflow' (300 px wide, 'height' px high, left-aligned) the OverflowContentTarget of 'richTextBlock'.
    inline void LinkOverflow(xaml_controls::RichTextBlock^ richTextBlock, xaml_controls::RichTextBlockOverflow^ overflow, double height)
    {
        overflow->HorizontalAlignment = xaml::HorizontalAlignment::Left;
        overflow->Width = 300;
        overflow->Height = height;
        richTextBlock->OverflowContentTarget = overflow;
    }

    // A StackPanel aligned to the top-left corner (its children keep their natural size).
    inline xaml_controls::StackPanel^ CreateTopLeftPanel()
    {
        auto panel = ref new xaml_controls::StackPanel();
        panel->HorizontalAlignment = xaml::HorizontalAlignment::Left;
        panel->VerticalAlignment = xaml::VerticalAlignment::Top;
        return panel;
    }

} // namespace RichTextBlockOverflowTestHelpers

} } } } } }
