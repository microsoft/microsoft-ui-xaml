// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace DirectUI
{
    class RichTextBlock;

    namespace RichTextDocumentBridge
    {
        _Check_return_ HRESULT GetDocumentLength(
            _In_ mut::ITextDocument* pDocument,
            _Out_ INT32* pLength);

        _Check_return_ HRESULT ExtractBlocksFromDocument(
            _In_ mut::ITextDocument* pDocument,
            _In_ INT32 startPosition,
            _In_ INT32 endPosition,
            _In_ xaml::FlowDirection flowDirection,
            _Outptr_ wfc::IVector<xaml_docs::Block*>** ppBlocks);

        _Check_return_ HRESULT ReplaceRangeWithBlocksInDocument(
            _In_ mut::ITextDocument* pDocument,
            _In_ INT32 startPosition,
            _In_ INT32 endPosition,
            _In_ wfc::IIterable<xaml_docs::Block*>* pBlocks,
            _In_ xaml::FlowDirection flowDirection = xaml::FlowDirection_LeftToRight,
            _In_opt_ RichTextBlock* pSourceRoot = nullptr);

        _Check_return_ HRESULT PopulateBlocksFromDocument(
            _In_ mut::ITextDocument* pDocument,
            _In_ xaml::FlowDirection flowDirection,
            _In_ wfc::IVector<xaml_docs::Block*>* pTargetBlocks);

        _Check_return_ HRESULT CopyBlocksToDocument(
            _In_opt_ RichTextBlock* pSourceRoot,
            _In_ wfc::IIterable<xaml_docs::Block*>* pBlocks,
            _In_ mut::ITextDocument* pDocument);
    }
}
