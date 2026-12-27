// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <XamlTailored.h>
#include <cmath>

// Small layout helpers shared by the RichTextBlock layout, caret navigation and font tests in this folder.
// All of them must be called on the UI thread.
namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Text {
namespace TextLayoutTestHelpers {

    // Layout values of text are computed in fixed-point text units, so allow half a pixel.
    const float c_layoutTolerance = 0.5f;

    inline xaml_controls::StackPanel^ CreateTopLeftPanel()
    {
        auto panel = ref new xaml_controls::StackPanel();
        panel->HorizontalAlignment = xaml::HorizontalAlignment::Left;
        panel->VerticalAlignment = xaml::VerticalAlignment::Top;
        return panel;
    }

    inline xaml_controls::RichTextBlock^ CreateRichTextBlock(double width, double fontSize, Platform::String^ fontFamily)
    {
        auto richTextBlock = ref new xaml_controls::RichTextBlock();
        richTextBlock->HorizontalAlignment = xaml::HorizontalAlignment::Left;
        richTextBlock->Width = width;
        richTextBlock->FontSize = fontSize;
        richTextBlock->FontFamily = ref new xaml_media::FontFamily(fontFamily);
        return richTextBlock;
    }

    inline xaml_docs::Run^ AppendParagraphWithRun(xaml_controls::RichTextBlock^ richTextBlock, Platform::String^ text)
    {
        auto run = ref new xaml_docs::Run();
        run->Text = text;
        auto paragraph = ref new xaml_docs::Paragraph();
        paragraph->Inlines->Append(run);
        richTextBlock->Blocks->Append(paragraph);
        return run;
    }

    inline xaml_docs::TextPointer^ PositionAt(xaml_docs::TextPointer^ start, int offset)
    {
        auto position = start->GetPositionAtOffset(offset, xaml_docs::LogicalDirection::Forward);
        VERIFY_IS_NOT_NULL(position);
        return position;
    }

    // Rect of the caret position 'offset' characters after 'start', on the side given by 'direction'.
    inline wf::Rect CharacterRect(xaml_docs::TextPointer^ start, int offset, xaml_docs::LogicalDirection direction)
    {
        return PositionAt(start, offset)->GetCharacterRect(direction);
    }

    inline bool AreClose(float expected, float actual, float tolerance = c_layoutTolerance)
    {
        return std::abs(expected - actual) <= tolerance;
    }

    inline void VerifyAreClose(float expected, float actual, const wchar_t* what, float tolerance = c_layoutTolerance)
    {
        LOG_OUTPUT(L"%s: expected %f, actual %f", what, expected, actual);
        VERIFY_IS_TRUE(AreClose(expected, actual, tolerance), what);
    }

} // namespace TextLayoutTestHelpers
} } } } } }
