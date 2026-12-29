// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "TextNavigationHelper.h"
#include "PlainTextPosition.h"
#include "TextRangeAdapter.h"
#include "TextAdapter.h"
#include "RichTextBlockView.h"

namespace
{
    // What a text position holds, as the caret sees it.
    enum class PositionKind { Character, Whitespace, ObjectStart, ObjectEnd, Tag, LineBreakStart, ParagraphStart, Break, Barrier };

    PositionKind GetPositionKind(_In_ ITextContainer* textContainer, uint32_t position)
    {
        uint32_t positionCount = 0;
        textContainer->GetPositionCount(&positionCount);
        if (position >= positionCount)
        {
            return PositionKind::Barrier;
        }

        TextNestingType nestingType = NestedContent;
        CTextElement* element = nullptr;
        const WCHAR* characters = nullptr;
        XUINT32 runLength = 0;
        if (FAILED(textContainer->GetRun(position, nullptr, nullptr, &nestingType, &element, &characters, &runLength)))
        {
            return PositionKind::Barrier;
        }
        if (characters != nullptr && runLength > 0)
        {
            return (IsXamlWhitespace(characters[0]) && !IsXamlNewline(characters[0])) ? PositionKind::Whitespace : PositionKind::Character;
        }
        if (element == nullptr)
        {
            return PositionKind::Barrier;
        }
        switch (element->GetTypeIndex())
        {
        case KnownTypeIndex::InlineUIContainer:
            return nestingType == OpenNesting ? PositionKind::ObjectStart : PositionKind::ObjectEnd;
        case KnownTypeIndex::Paragraph:
            return nestingType == CloseNesting ? PositionKind::Break : PositionKind::ParagraphStart;
        case KnownTypeIndex::LineBreak:
            // A LineBreak's open tag holds nothing; its other position holds its character.
            return nestingType == OpenNesting ? PositionKind::LineBreakStart : PositionKind::Tag;
        default:
            // The tags of a Run, Span or Bold hold nothing.
            return PositionKind::Tag;
        }
    }

    // Moves forward, or back, over the tags of inlines such as a Run or a Bold, to sit next to the content. Forward, it
    // also goes into the paragraph that starts at the position, and stops before a LineBreak rather than inside it.
    // 'next' receives what lies beyond the stop in that direction.
    uint32_t SkipTags(_In_ ITextContainer* textContainer, uint32_t position, bool isForward, _Out_opt_ PositionKind* next = nullptr)
    {
        PositionKind kind;
        if (isForward)
        {
            kind = GetPositionKind(textContainer, position);
            while (kind == PositionKind::Tag || kind == PositionKind::ParagraphStart)
            {
                kind = GetPositionKind(textContainer, ++position);
            }
        }
        else
        {
            kind = position > 0 ? GetPositionKind(textContainer, position - 1) : PositionKind::Barrier;
            while (kind == PositionKind::Tag || kind == PositionKind::LineBreakStart)
            {
                position--;
                kind = position > 0 ? GetPositionKind(textContainer, position - 1) : PositionKind::Barrier;
            }
        }
        if (next != nullptr)
        {
            *next = kind;
        }
        return position;
    }

    // Moves next to an object, to 'edge' or past the tags beyond it in the given direction. As for the text range step, a
    // stop has to be an insertion position, which a position past the displayed text, as with MaxLines, is not. Returns
    // false, without moving, if there is none.
    bool TryMoveToObjectEdge(_In_ ITextContainer* textContainer, uint32_t edge, bool isForward, _Inout_ CPlainTextPosition* plainTextPosition)
    {
        for (uint32_t stop = SkipTags(textContainer, edge, isForward);; isForward ? stop-- : stop++)
        {
            const CPlainTextPosition position(textContainer, stop, LineForwardCharacterForward);
            bool isAtInsertionPosition = false;
            IFCFAILFAST(position.IsAtInsertionPosition(&isAtInsertionPosition));
            if (isAtInsertionPosition)
            {
                *plainTextPosition = position;
                return true;
            }
            if (stop == edge)
            {
                return false;
            }
        }
    }

    // One caret step by character. The text range step skips positions that hold no text, and an InlineUIContainer's
    // two positions hold none, so next to an object it jumps over the object and the character after it. The caret
    // counts the object as one character instead. UI Automation keeps the text range step.
    _Check_return_ HRESULT MoveCaretByCharacter(int count, _Out_ uint32_t* moveCount, _Inout_ CPlainTextPosition* plainTextPosition)
    {
        ASSERT(count == 1 || count == -1);
        const bool isForward = count > 0;
        ITextContainer* textContainer = plainTextPosition->GetTextContainer();
        uint32_t origOffset;
        IFCFAILFAST(plainTextPosition->GetOffset(&origOffset));

        // Next to an object, the step goes over the object, which always has two positions. Between its two tags, the
        // step goes out of it.
        PositionKind next;
        const uint32_t edge = SkipTags(textContainer, origOffset, isForward, &next);
        if (next == PositionKind::ObjectStart || next == PositionKind::ObjectEnd)
        {
            const uint32_t distance = next == (isForward ? PositionKind::ObjectStart : PositionKind::ObjectEnd) ? 2 : 1;
            if (TryMoveToObjectEdge(textContainer, isForward ? edge + distance : edge - distance, isForward, plainTextPosition))
            {
                *moveCount = 1;
                return S_OK;
            }
        }

        // Otherwise the step stops before the first displayed object it would jump over, or goes over it if only tags and
        // a paragraph start came first.
        IFCFAILFAST(CTextRangeAdapter::MoveByCharacter(count, moveCount, plainTextPosition));
        uint32_t newOffset;
        IFCFAILFAST(plainTextPosition->GetOffset(&newOffset));
        bool passedText = false;
        for (uint32_t position = origOffset; position != newOffset; isForward ? position++ : position--)
        {
            // Up to the edge there are only tags, and what lies beyond the edge is known already.
            const PositionKind kind = position == edge ? next
                : (isForward ? position < edge : position > edge) ? PositionKind::Tag
                : GetPositionKind(textContainer, isForward ? position : position - 1);
            if (kind == (isForward ? PositionKind::ObjectStart : PositionKind::ObjectEnd))
            {
                if (!isForward && position - 1 == newOffset)
                {
                    // The displayed text ends with this object, between its two tags. End stops there too, after the object.
                    return S_OK;
                }
                if ((passedText && TryMoveToObjectEdge(textContainer, position, !isForward, plainTextPosition)) ||
                    TryMoveToObjectEdge(textContainer, isForward ? position + 2 : position - 2, isForward, plainTextPosition))
                {
                    return S_OK;
                }
            }
            passedText = passedText || (kind != PositionKind::Tag && kind != PositionKind::LineBreakStart && kind != PositionKind::ParagraphStart && kind != PositionKind::Barrier);
        }
        return S_OK;
    }
}

_Check_return_ HRESULT TextNavigationHelper::MoveByCharacter(
    _In_ int count,
    _Inout_ CPlainTextPosition* plainTextPosition
    )
{
    uint32_t moveCount = 0;
    IFCFAILFAST(MoveCaretByCharacter(count, &moveCount, plainTextPosition));

    // Change the gravity to always be LineForwardCharacterForward when moving by character.
    bool foundPosition;
    IFCFAILFAST(plainTextPosition->GetPositionAtOffset(0, LineForwardCharacterForward, &foundPosition, plainTextPosition));

    return S_OK;
}

_Check_return_ HRESULT TextNavigationHelper::MoveByWord(
    _In_ int count,
    _Inout_ CPlainTextPosition* plainTextPosition
    )
{
    CPlainTextPosition origPosition = *plainTextPosition;
    uint32_t origOffset;
    IFCFAILFAST(origPosition.GetOffset(&origOffset));
    ITextContainer* textContainer = origPosition.GetTextContainer();

    // An inline object is a word of its own. Forward from before an object behind a tag such as a Bold, the word move
    // stops on the object and snaps back to the start, so step over the object and the whitespace after it here.
    ASSERT(count == 1 || count == -1);
    PositionKind kind = PositionKind::Barrier;
    uint32_t position = count > 0 ? SkipTags(textContainer, origOffset, true, &kind) : 0;
    if (kind == PositionKind::ObjectStart || kind == PositionKind::ObjectEnd)
    {
        // From between the object's two tags, only its end tag is left to pass.
        position += kind == PositionKind::ObjectStart ? 2 : 1;
        kind = GetPositionKind(textContainer, position);
        while (kind == PositionKind::Tag || kind == PositionKind::Whitespace)
        {
            kind = GetPositionKind(textContainer, ++position);
        }
        *plainTextPosition = CPlainTextPosition(textContainer, position, LineForwardCharacterForward);

        // Past the displayed text, as with MaxLines, move back to the last displayed position, as after a word below, but
        // not back over the object when the caret is already past it.
        bool isAtInsertionPosition = false;
        IFCFAILFAST(plainTextPosition->IsAtInsertionPosition(&isAtInsertionPosition));
        if (!isAtInsertionPosition)
        {
            IFCFAILFAST(TextNavigationHelper::SkipHiddenCharacters(false /*isMoveForward*/, plainTextPosition));
            uint32_t displayedOffset;
            IFCFAILFAST(plainTextPosition->GetOffset(&displayedOffset));
            if (displayedOffset < origOffset)
            {
                *plainTextPosition = origPosition;
            }
        }
        return S_OK;
    }

    uint32_t moveCount = 0;
    IFCFAILFAST(CTextRangeAdapter::MoveByWord(count, &moveCount, plainTextPosition));

    uint32_t newOffset;
    IFCFAILFAST(plainTextPosition->GetOffset(&newOffset));

    // If the position didn't move or only moved by one, then it is possible MoveByWord got stuck
    // on an explicit newline.  Call MoveByCharacter, which does a better job advancing in this case.
    uint32_t posCount = (newOffset > origOffset) ? (newOffset - origOffset) : (origOffset - newOffset);
    if (posCount <= 1)
    {
        *plainTextPosition = origPosition;
        IFCFAILFAST(MoveByCharacter(count > 0 ? 1 : -1, plainTextPosition));

        if (count > 0)
        {
            // When moving forward, skip any hidden characters in that direction.
            IFCFAILFAST(TextNavigationHelper::SkipHiddenCharacters(true /*isMoveForward*/, plainTextPosition));
            return S_OK;
        }
        else
        {
            // When moving backward, check if the MoveByCharacter call went farther than MoveByWord, and if it did,
            // then move back over the character and try MoveByWord again, to move to the start of the word now
            // that the hidden characters have been skipped by MoveByCharacter.  An inline object is a word of its own,
            // so when MoveByCharacter went over one, the caret is at the start of the word already.
            uint32_t newOffsetByChar;
            IFCFAILFAST(plainTextPosition->GetOffset(&newOffsetByChar));
            SkipTags(textContainer, origOffset, false, &kind);
            if (newOffsetByChar < newOffset && kind != PositionKind::ObjectStart && kind != PositionKind::ObjectEnd)
            {
                IFCFAILFAST(MoveByCharacter(1, plainTextPosition));
                IFCFAILFAST(CTextRangeAdapter::MoveByWord(count, &moveCount, plainTextPosition));
            }
        }
    }

    // CTextRangeAdapter::MoveByWord may move beyond placeholder positions at the start or end of the text.
    // Call SkipHiddenCharacters to move a character and back, starting in the opposite direction as count,
    // to ensure the position is tight to a real character, rather than out in a placeholder position.
    IFCFAILFAST(TextNavigationHelper::SkipHiddenCharacters(count < 0, plainTextPosition));

    // When the word move didn't go back, as at the start of a paragraph, where SkipHiddenCharacters steps forward over
    // the paragraph break again, move back as Left does.
    uint32_t finalOffset;
    IFCFAILFAST(plainTextPosition->GetOffset(&finalOffset));
    if (count < 0 && finalOffset >= origOffset)
    {
        *plainTextPosition = origPosition;
        IFCFAILFAST(MoveByCharacter(-1, plainTextPosition));
    }

    // Change the gravity to always be LineForwardCharacterForward when moving by word.
    bool foundPosition;
    IFCFAILFAST(plainTextPosition->GetPositionAtOffset(0, LineForwardCharacterForward, &foundPosition, plainTextPosition));

    return S_OK;
}

_Check_return_ HRESULT TextNavigationHelper::MoveToStartOrEndOfLine(
    _In_ bool isMoveToEnd,
    _In_ CDependencyObject* textOwnerObject,
    _Inout_ CPlainTextPosition* plainTextPosition
    )
{
    CREATEPARAMETERS cp(textOwnerObject->GetContext());
    cp.m_value.WrapObjectNoRef(textOwnerObject);
    xref_ptr<CTextAdapter> textAdapter;
    xref_ptr<CTextRangeAdapter> textRangeAdapter;
    IFC_RETURN(CTextAdapter::Create((CDependencyObject**)textAdapter.ReleaseAndGetAddressOf(), &cp));
    IFC_RETURN(textAdapter->GetDocumentRange(textRangeAdapter.ReleaseAndGetAddressOf()));
    IFC_RETURN(CTextRangeAdapter::MoveToLine(isMoveToEnd, textRangeAdapter, plainTextPosition));
    return S_OK;
}

_Check_return_ HRESULT TextNavigationHelper::MoveToStartOrEndOfContent(
    _In_ bool isMoveToEnd,
    _In_ CDependencyObject* textOwnerObject,
    _Inout_ CPlainTextPosition* plainTextPosition
)
{
    if (textOwnerObject)
    {
        xref_ptr<CTextPointerWrapper> textPointerWrapper;
        if (isMoveToEnd)
        {
            if (textOwnerObject->GetTypeIndex() == KnownTypeIndex::TextBlock)
            {
                CTextBlock* textObject = do_pointer_cast<CTextBlock>(textOwnerObject);
                IFCFAILFAST(textObject->GetContentEnd(textPointerWrapper.ReleaseAndGetAddressOf()));
            }
            else if (textOwnerObject->GetTypeIndex() == KnownTypeIndex::RichTextBlock)
            {
                CRichTextBlock* textObject = do_pointer_cast<CRichTextBlock>(textOwnerObject);
                CRichTextBlockOverflow *overflow = nullptr;
                CRichTextBlockOverflow *targetUIElement = nullptr;
                overflow = static_cast<CRichTextBlockOverflow *>(textObject->GetNext());
                while (overflow != nullptr) // if richtextblockoverflow exist go to the last overflow
                {
                    targetUIElement = overflow;
                    overflow = static_cast<CRichTextBlockOverflow *>(overflow->GetNext());
                }
                if (targetUIElement != nullptr)  // if richtextblockoverflow exist
                {
                    IFCFAILFAST(targetUIElement->GetContentEnd(textPointerWrapper.ReleaseAndGetAddressOf()));
                }
                else   //only richtextblock
                {
                    IFCFAILFAST(textObject->GetContentEnd(textPointerWrapper.ReleaseAndGetAddressOf()));
                }
            }
            else if (textOwnerObject->GetTypeIndex() == KnownTypeIndex::RichTextBlockOverflow)
            {
                CRichTextBlockOverflow* textObject = do_pointer_cast<CRichTextBlockOverflow>(textOwnerObject);
                CRichTextBlockOverflow* targetUIElement = nullptr;
                while (textObject != nullptr)     // if richtextblockoverflow exist go to the last overflow
                {
                    targetUIElement = textObject;
                    textObject = static_cast<CRichTextBlockOverflow *>(textObject->GetNext());
                }
                IFCFAILFAST(targetUIElement->GetContentEnd(textPointerWrapper.ReleaseAndGetAddressOf()));
            }
            *plainTextPosition = textPointerWrapper->GetPlainTextPosition();
            IFCFAILFAST(TextNavigationHelper::SkipHiddenCharacters(false, plainTextPosition));
        }
        else
        {
            if (textOwnerObject->GetTypeIndex() == KnownTypeIndex::TextBlock)
            {
                CTextBlock* textObject = do_pointer_cast<CTextBlock>(textOwnerObject);
                IFCFAILFAST(textObject->GetContentStart(textPointerWrapper.ReleaseAndGetAddressOf()));
            }
            else if (textOwnerObject->GetTypeIndex() == KnownTypeIndex::RichTextBlock)
            {
                CRichTextBlock* textObject = do_pointer_cast<CRichTextBlock>(textOwnerObject);
                IFCFAILFAST(textObject->GetContentStart(textPointerWrapper.ReleaseAndGetAddressOf()));
            }
            else if (textOwnerObject->GetTypeIndex() == KnownTypeIndex::RichTextBlockOverflow)
            {
                CRichTextBlockOverflow* textObject = do_pointer_cast<CRichTextBlockOverflow>(textOwnerObject);
                RichTextServices::ILinkedTextContainer* currentUIElement = textObject;
                RichTextServices::ILinkedTextContainer* targetUIElement = nullptr;
                while (currentUIElement != nullptr)     // if richtextblockoverflow, go the the beginning richtextblock
                {
                    targetUIElement = currentUIElement;
                    currentUIElement = currentUIElement->GetPrevious();
                }
                IFCFAILFAST(static_cast<CRichTextBlock*>(targetUIElement)->GetContentStart(textPointerWrapper.ReleaseAndGetAddressOf()));
            }
            *plainTextPosition = textPointerWrapper->GetPlainTextPosition();
            IFCFAILFAST(TextNavigationHelper::SkipHiddenCharacters(true, plainTextPosition));

            // Change the gravity to be LineForwardCharacterForward for this beginning of selection.
            bool foundPosition;
            IFCFAILFAST(plainTextPosition->GetPositionAtOffset(0, LineForwardCharacterForward, &foundPosition, plainTextPosition));
        }
    }
    return S_OK;
}

// This function would move text position up or down by a line in that textview.
// It will keep in the same X coordinate and move Y corridinate.
// if no line above or below, it won't move.
_Check_return_ HRESULT TextNavigationHelper::MoveToLineUpOrDownPosition(
    _In_ bool isMoveDown,
    _In_ CDependencyObject* textOwnerObject,
    _Inout_ CPlainTextPosition* plainTextPosition
    )
{
    XRECTF currentRect;
    EmptyRectF(&currentRect);
    XUINT32 textOffset;
    TextGravity gravity;

    CPlainTextPosition origPosition = *plainTextPosition;

    // It's possible the given text position is past the end of the visible area, which will cause us to not
    // be able to find the owning object.  Thus we move the text position back if this is the case.
    IFCFAILFAST(plainTextPosition->GetOffset(&textOffset));
    if (textOffset > 0)
    {
        bool found;
        IFCFAILFAST(plainTextPosition->IsAtInsertionPosition(&found));
        if (!found)
        {
            IFCFAILFAST(plainTextPosition->GetPreviousInsertionPosition(&found, plainTextPosition));
        }
    }

    textOwnerObject = FindOwnerForPosition(textOwnerObject, plainTextPosition);
    if (textOwnerObject != nullptr)
    {
        XFLOAT currentLineOffset;
        IFCFAILFAST(plainTextPosition->GetOffset(&textOffset));
        IFCFAILFAST(plainTextPosition->GetGravity(&gravity));
        ITextView* textView = CTextAdapter::GetTextView(textOwnerObject);
        IFCFAILFAST(textView->TextPositionToPixelPosition(
            textOffset,
            gravity,
            &currentRect.X,
            nullptr,
            nullptr,
            &currentRect.Y,
            &currentRect.Height,
            nullptr,
            &currentLineOffset));
        currentRect.X += currentLineOffset;
    }
    else
    {
        IFCFAILFAST(E_FAIL);
    }

    if (isMoveDown)
    {
        //move to the end of this line
        IFCFAILFAST(TextNavigationHelper::MoveToStartOrEndOfLine(true, textOwnerObject, plainTextPosition));
        //move one to the beginning of nextline. This is used to extract the Y coordinate of that line.
        IFCFAILFAST(TextNavigationHelper::MoveByCharacter(1, plainTextPosition));
    }
    else
    {
        IFCFAILFAST(TextNavigationHelper::MoveToStartOrEndOfLine(false, textOwnerObject, plainTextPosition));
        IFCFAILFAST(TextNavigationHelper::MoveByCharacter(-1, plainTextPosition));
    }

    // Update to the offset/gravity being used for the new position
    textOwnerObject = FindOwnerForPosition(textOwnerObject, plainTextPosition);
    if (textOwnerObject != nullptr)
    {
        IFCFAILFAST(plainTextPosition->GetGravity(&gravity));
        IFCFAILFAST(plainTextPosition->GetOffset(&textOffset));
        XRECTF newRect;
        EmptyRectF(&newRect);
        XFLOAT newLineOffset;
        ITextView* textView = CTextAdapter::GetTextView(textOwnerObject);
        IFCFAILFAST(textView->TextPositionToPixelPosition(
            textOffset,
            gravity,
            &newRect.X,
            nullptr,
            nullptr,
            &newRect.Y,
            &newRect.Height,
            nullptr,
            &newLineOffset));

        XPOINTF pixelCoordinate;
        pixelCoordinate.x = currentRect.X;
        pixelCoordinate.y = newRect.Y + newRect.Height/2;
        XUINT32 resultTextOffset;
        IFCFAILFAST(textView->PixelPositionToTextPosition(pixelCoordinate, TRUE, &resultTextOffset, &gravity));

        *plainTextPosition = CPlainTextPosition(plainTextPosition->GetTextContainer(), resultTextOffset, gravity);
    }
    else    // if not find the position, don't move
    {
        *plainTextPosition = origPosition;
    }
    return S_OK;
}

// Given a potential "owner" for a text position, determine the actual owner, searching across
// linked RichTextBlockOverflows if necessary.
_Ret_maybenull_ CDependencyObject* TextNavigationHelper::FindOwnerForPosition(
    _In_ CDependencyObject* textOwnerCandidate,
    _In_ CPlainTextPosition* plainTextPosition
    )
{
    XUINT32 textOffset;
    TextGravity gravity;
    IFCFAILFAST(plainTextPosition->GetOffset(&textOffset));
    IFCFAILFAST(plainTextPosition->GetGravity(&gravity));

    // Start with RichTextBlock if the candidate is an overflow.
    CDependencyObject* master = textOwnerCandidate;
    if (textOwnerCandidate->OfTypeByIndex<KnownTypeIndex::RichTextBlockOverflow>())
    {
        master = static_cast<CRichTextBlockOverflow*>(textOwnerCandidate)->GetMaster();
    }

    // See if we can early detect a hit in this "master" element.
    ITextView* textView = CTextAdapter::GetTextView(master);
    bool found = false;
    IFCFAILFAST(textView->ContainsPosition(textOffset, gravity, &found));
    if (found)
    {
        return master;
    }

    if (textOwnerCandidate->OfTypeByIndex<KnownTypeIndex::TextBlock>())
    {
        // If we get here, we've already searched the TextBlock, which has no overflows, no hit.
        return nullptr;
    }

    // Now search RichTextBlock's linked overflows
    ASSERT(master->OfTypeByIndex<KnownTypeIndex::RichTextBlock>());
    CRichTextBlock *richTextBlock = static_cast<CRichTextBlock*>(master);
    CRichTextBlockOverflow *overflow = static_cast<CRichTextBlockOverflow *>(richTextBlock->GetNext());

    while (overflow != nullptr)
    {
        textView = static_cast<ITextView*>(overflow->GetSingleElementTextView());
        IFCFAILFAST(textView->ContainsPosition(textOffset, gravity, &found));

        if (found)
        {
            return overflow;
        }

        overflow = static_cast<CRichTextBlockOverflow *>(overflow->GetNext());
    }

    return nullptr;
}

_Check_return_ HRESULT TextNavigationHelper::SkipHiddenCharacters(
    _In_ bool isMoveForward,
    _Inout_ CPlainTextPosition* plainTextPosition
    )
{
    uint32_t moveCount = 0;
    if (isMoveForward)
    {
        // move forward by one char, this will skip the hidden characters
        IFCFAILFAST(MoveCaretByCharacter(1, &moveCount, plainTextPosition));
        // if the above call moved, then move back by one char, the result of these two steps skips the hidden characters.
        if (moveCount > 0)
        {
            IFCFAILFAST(MoveCaretByCharacter(-1, &moveCount, plainTextPosition));
        }
    }
    else
    {
        IFCFAILFAST(MoveCaretByCharacter(-1, &moveCount, plainTextPosition));
        // if the above call moved, then move back by one char, the result of these two steps skips the hidden characters.
        if (moveCount > 0)
        {
            IFCFAILFAST(MoveCaretByCharacter(1, &moveCount, plainTextPosition));
        }
    }
    return S_OK;
}
