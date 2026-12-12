// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "TextSegmentAnalysisIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>

#include <cmath>
#include <functional>
#include <string>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Text {

    namespace
    {
        const float c_layoutTolerance = 0.5f;

        xaml_controls::RichTextBlock^ AddRichTextBlock(xaml_controls::Panel^ root, double fontSize, Platform::String^ fontFamily)
        {
            auto richTextBlock = ref new xaml_controls::RichTextBlock();
            richTextBlock->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            richTextBlock->Width = 400;
            richTextBlock->TextWrapping = xaml::TextWrapping::NoWrap;
            richTextBlock->FontSize = fontSize;
            richTextBlock->FontFamily = ref new xaml_media::FontFamily(fontFamily);
            richTextBlock->Blocks->Append(ref new xaml_docs::Paragraph());
            root->Children->Append(richTextBlock);
            return richTextBlock;
        }

        xaml_docs::Run^ AppendRun(xaml_controls::RichTextBlock^ richTextBlock, Platform::String^ text)
        {
            auto run = ref new xaml_docs::Run();
            run->Text = text;
            safe_cast<xaml_docs::Paragraph^>(richTextBlock->Blocks->GetAt(0))->Inlines->Append(run);
            return run;
        }

        xaml_controls::StackPanel^ LoadRoot(std::function<void(xaml_controls::StackPanel^)> fill)
        {
            xaml_controls::StackPanel^ root = nullptr;
            RunOnUIThread([&]()
            {
                root = ref new xaml_controls::StackPanel();
                root->HorizontalAlignment = xaml::HorizontalAlignment::Left;
                root->VerticalAlignment = xaml::VerticalAlignment::Top;
                fill(root);
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();
            return root;
        }

        float CaretX(xaml_docs::TextPointer^ position, xaml_docs::LogicalDirection direction = xaml_docs::LogicalDirection::Forward)
        {
            return position->GetCharacterRect(direction).X;
        }

        // Window X of the center of the character 'index' characters into 'run' (between its two caret edges).
        // GetCharacterRect is in the owner's coordinate space, which a RightToLeft owner mirrors, so the caret
        // edges are transformed to the (left-to-right) window space before visual positions are compared.
        float CharacterCenter(xaml::UIElement^ owner, xaml_docs::Run^ run, int index)
        {
            auto toWindow = owner->TransformToVisual(nullptr);
            auto before = run->ContentStart->GetPositionAtOffset(index, xaml_docs::LogicalDirection::Forward);
            auto after = run->ContentStart->GetPositionAtOffset(index + 1, xaml_docs::LogicalDirection::Forward);
            const float leading = toWindow->TransformPoint(wf::Point(CaretX(before, xaml_docs::LogicalDirection::Forward), 0)).X;
            const float trailing = toWindow->TransformPoint(wf::Point(CaretX(after, xaml_docs::LogicalDirection::Backward), 0)).X;
            return (leading + trailing) / 2;
        }

        // Window X centers of every character of 'run', in logical order.
        std::vector<float> CharacterCenters(xaml::UIElement^ owner, xaml_docs::Run^ run, const wchar_t* name)
        {
            std::vector<float> centers;
            for (int i = 0; i < static_cast<int>(run->Text->Length()); i++)
            {
                centers.push_back(CharacterCenter(owner, run, i));
                LOG_OUTPUT(L"%s[%d] '%c': %f", name, i, run->Text->Data()[i], centers.back());
            }
            return centers;
        }

        bool IsAtEitherEdge(float x, float leading, float trailing)
        {
            return std::abs(x - leading) <= c_layoutTolerance || std::abs(x - trailing) <= c_layoutTolerance;
        }

        int OffsetAtPoint(xaml_controls::RichTextBlock^ richTextBlock, float x, float y)
        {
            auto position = richTextBlock->GetPositionFromPoint(wf::Point(x, y));
            return position != nullptr ? position->Offset : -1;
        }
    }

    bool TextSegmentAnalysisIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool TextSegmentAnalysisIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool TextSegmentAnalysisIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void TextSegmentAnalysisIntegrationTests::VerifyRunFlowDirectionInsertsEmbeddingAndMark()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(700, 500), 1.0f);

        // Right-to-left paragraphs (TextReadingOrder=UseFlowDirection keeps the paragraph RTL for Latin content):
        //   embedded: Run{FlowDirection=LeftToRight "abc!"}        plain: Run "abc!"
        //   marked:   Run{FlowDirection=RightToLeft "abc!"} Run "def"  unmarked: Run "abc!" Run "def"
        std::vector<xaml_controls::RichTextBlock^> blocks;
        xaml_docs::Run^ embedded = nullptr;
        xaml_docs::Run^ plain = nullptr;
        xaml_docs::Run^ marked = nullptr;
        xaml_docs::Run^ markedNext = nullptr;
        xaml_docs::Run^ unmarked = nullptr;
        xaml_docs::Run^ unmarkedNext = nullptr;
        LoadRoot([&](xaml_controls::StackPanel^ root)
        {
            for (int i = 0; i < 4; i++)
            {
                auto richTextBlock = AddRichTextBlock(root, 20, L"Segoe UI");
                richTextBlock->FlowDirection = xaml::FlowDirection::RightToLeft;
                richTextBlock->TextReadingOrder = xaml::TextReadingOrder::UseFlowDirection;
                blocks.push_back(richTextBlock);
            }
            embedded = AppendRun(blocks[0], L"abc!");
            embedded->FlowDirection = xaml::FlowDirection::LeftToRight;
            plain = AppendRun(blocks[1], L"abc!");
            marked = AppendRun(blocks[2], L"abc!");
            marked->FlowDirection = xaml::FlowDirection::RightToLeft;
            markedNext = AppendRun(blocks[2], L"def");
            unmarked = AppendRun(blocks[3], L"abc!");
            unmarkedNext = AppendRun(blocks[3], L"def");
        });
        VERIFY_ARE_EQUAL(4u, static_cast<unsigned int>(blocks.size()));

        std::vector<float> e, p, m, mn, u, un;
        RunOnUIThread([&]()
        {
            e = CharacterCenters(blocks[0], embedded, L"embedded");
            p = CharacterCenters(blocks[1], plain, L"plain");
            m = CharacterCenters(blocks[2], marked, L"marked");
            mn = CharacterCenters(blocks[2], markedNext, L"markedNext");
            u = CharacterCenters(blocks[3], unmarked, L"unmarked");
            un = CharacterCenters(blocks[3], unmarkedNext, L"unmarkedNext");
        });
        VERIFY_ARE_EQUAL(4u, static_cast<unsigned int>(e.size()));
        VERIFY_ARE_EQUAL(4u, static_cast<unsigned int>(p.size()));
        VERIFY_ARE_EQUAL(4u, static_cast<unsigned int>(m.size()));
        VERIFY_ARE_EQUAL(3u, static_cast<unsigned int>(mn.size()));
        VERIFY_ARE_EQUAL(4u, static_cast<unsigned int>(u.size()));
        VERIFY_ARE_EQUAL(3u, static_cast<unsigned int>(un.size()));

        // Latin letters always read left to right on screen.
        for (const auto* centers : { &e, &p, &m, &mn, &u, &un })
        {
            VERIFY_IS_LESS_THAN((*centers)[0], (*centers)[1]);
            VERIFY_IS_LESS_THAN((*centers)[1], (*centers)[2]);
        }

        // A left-to-right Run in a right-to-left paragraph is a left-to-right embedding: its trailing '!' stays
        // after "abc" (to the right). Without Run.FlowDirection the trailing neutral takes the paragraph direction
        // and is placed to the left of "abc".
        VERIFY_IS_GREATER_THAN(e[3], e[2], L"'!' inside the LTR embedding is right of 'c'");
        VERIFY_IS_LESS_THAN(p[3], p[0], L"'!' in the plain RTL paragraph is left of 'a'");

        // A right-to-left Run in a right-to-left paragraph is bounded by right-to-left marks: the '!' between "abc"
        // and the mark resolves right-to-left, so the screen order is "def!abc". Without the marks the '!' between
        // two Latin letters resolves left-to-right and "abc!def" reads as one left-to-right sequence.
        VERIFY_IS_LESS_THAN(mn[2], m[3], L"'!' after the RTL Run is right of \"def\"");
        VERIFY_IS_LESS_THAN(m[3], m[0], L"'!' after the RTL Run is left of \"abc\"");
        VERIFY_IS_LESS_THAN(u[2], u[3], L"'!' without marks is right of 'c'");
        VERIFY_IS_LESS_THAN(u[3], un[0], L"'!' without marks is left of 'd'");
    }

    void TextSegmentAnalysisIntegrationTests::VerifyCaretStopsStayOutsideIndivisibleClusters()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(700, 500), 1.0f);

        // Devanagari restricts the caret to whole clusters: KA + VOWEL SIGN I is one cluster.
        // Control: two Latin letters of the same font. Latin 'e' + COMBINING ACUTE ACCENT (after 'a', in one Run)
        // is one cluster as well, because a combining mark never gets its own caret stop.
        xaml_controls::RichTextBlock^ devanagariBlock = nullptr;
        xaml_controls::RichTextBlock^ latinBlock = nullptr;
        xaml_controls::RichTextBlock^ markBlock = nullptr;
        xaml_controls::RichTextBlock^ ligatureBlock = nullptr;
        xaml_controls::RichTextBlock^ noLigatureBlock = nullptr;
        xaml_docs::Run^ devanagari = nullptr;
        xaml_docs::Run^ latin = nullptr;
        xaml_docs::Run^ marked = nullptr;
        xaml_docs::Run^ ligature = nullptr;
        xaml_docs::Run^ noLigature = nullptr;
        LoadRoot([&](xaml_controls::StackPanel^ root)
        {
            devanagariBlock = AddRichTextBlock(root, 30, L"Nirmala UI");
            devanagari = AppendRun(devanagariBlock, L"\u0915\u093F\u0915\u093F");
            latinBlock = AddRichTextBlock(root, 30, L"Nirmala UI");
            latin = AppendRun(latinBlock, L"abab");
            markBlock = AddRichTextBlock(root, 30, L"Segoe UI");
            marked = AppendRun(markBlock, L"ae\u0301x");
            // Palatino Linotype forms an "fi" ligature (standard ligatures are on by default): one glyph cell for two letters
            // that are still separate caret stops. The same text with ligatures off shows whether the ligature formed.
            ligatureBlock = AddRichTextBlock(root, 30, L"Palatino Linotype");
            ligature = AppendRun(ligatureBlock, L"fix");
            noLigatureBlock = AddRichTextBlock(root, 30, L"Palatino Linotype");
            xaml_docs::Typography::SetStandardLigatures(noLigatureBlock, false);
            noLigature = AppendRun(noLigatureBlock, L"fix");
        });

        struct ClusterResult
        {
            float leading, inside, insideBackward, trailing;
            int leadingOffset, insideOffset, trailingOffset;
            int hitAt40, hitAt60;
        };
        auto measure = [](xaml_controls::RichTextBlock^ owner, xaml_docs::Run^ run, int first, const wchar_t* name)
        {
            auto at = [run](int offset) { return run->ContentStart->GetPositionAtOffset(offset, xaml_docs::LogicalDirection::Forward); };
            auto start = at(first);
            auto inside = at(first + 1);
            auto end = at(first + 2);
            ClusterResult result = {};
            const wf::Rect leadingRect = start->GetCharacterRect(xaml_docs::LogicalDirection::Forward);
            result.leading = leadingRect.X;
            result.inside = CaretX(inside, xaml_docs::LogicalDirection::Forward);
            result.insideBackward = CaretX(inside, xaml_docs::LogicalDirection::Backward);
            result.trailing = CaretX(end, xaml_docs::LogicalDirection::Backward);
            result.leadingOffset = start->Offset;
            result.insideOffset = inside->Offset;
            result.trailingOffset = end->Offset;
            const float y = leadingRect.Y + leadingRect.Height / 2;
            const float width = result.trailing - result.leading;
            result.hitAt40 = OffsetAtPoint(owner, result.leading + width * 0.4f, y);
            result.hitAt60 = OffsetAtPoint(owner, result.leading + width * 0.6f, y);
            LOG_OUTPUT(L"%s: leading %f, inside %f/%f, trailing %f; offsets %d/%d/%d; hit 40%% -> %d, 60%% -> %d", name,
                result.leading, result.inside, result.insideBackward, result.trailing,
                result.leadingOffset, result.insideOffset, result.trailingOffset, result.hitAt40, result.hitAt60);
            return result;
        };

        ClusterResult cluster = {}, control = {}, mark = {}, lig = {}, noLig = {};
        RunOnUIThread([&]()
        {
            cluster = measure(devanagariBlock, devanagari, 0, L"Devanagari cluster");
            control = measure(latinBlock, latin, 0, L"Latin control");
            mark = measure(markBlock, marked, 1, L"Base + combining mark");
            lig = measure(ligatureBlock, ligature, 0, L"Palatino fi (ligatures on)");
            noLig = measure(noLigatureBlock, noLigature, 0, L"Palatino fi (ligatures off)");
        });

        // Environment precondition for the ligature case only: the font forms the fi ligature, so "fi" is narrower than
        // with ligatures off (layout widths are deterministic: 18.15 vs 18.72 px with the test font collection).
        const float ligatureWidth = lig.trailing - lig.leading;
        const float separateWidth = noLig.trailing - noLig.leading;
        const bool ligatureFormed = std::abs(ligatureWidth - separateWidth) > 0.25f;
        LOG_OUTPUT(L"Palatino 'fi' width: ligatures on %f, off %f; ligature formed: %d", ligatureWidth, separateWidth, ligatureFormed);
        std::vector<const ClusterResult*> divisible = { &control };
        if (ligatureFormed)
        {
            divisible.push_back(&lig);
        }
        else
        {
            LOG_OUTPUT(L"Skipping the ligature case: Palatino Linotype does not form an fi ligature on this machine.");
        }

        // Control: the two Latin letters are separate caret stops, so the hit test splits at their boundary. A Latin
        // ligature is divisible too: it keeps a caret stop between its letters.
        for (const auto* result : divisible)
        {
            VERIFY_IS_GREATER_THAN(result->trailing - result->leading, 10.0f);
            VERIFY_IS_TRUE(result->inside > result->leading + c_layoutTolerance && result->inside < result->trailing - c_layoutTolerance);
            VERIFY_ARE_EQUAL(result->insideOffset, result->hitAt40);
            VERIFY_ARE_EQUAL(result->insideOffset, result->hitAt60);
        }

        // Neither cluster has a caret stop after its first character: the in-cluster position is drawn at a cluster
        // edge and hit testing inside the cluster returns only its leading or trailing boundary.
        for (const auto* result : { &cluster, &mark })
        {
            VERIFY_IS_GREATER_THAN(result->trailing - result->leading, 5.0f);
            VERIFY_IS_TRUE(IsAtEitherEdge(result->inside, result->leading, result->trailing), L"In-cluster position is drawn at a cluster edge");
            VERIFY_IS_TRUE(IsAtEitherEdge(result->insideBackward, result->leading, result->trailing), L"In-cluster position (backward) is drawn at a cluster edge");
            VERIFY_ARE_EQUAL(result->leadingOffset, result->hitAt40);
            VERIFY_ARE_EQUAL(result->trailingOffset, result->hitAt60);
        }
    }

    void TextSegmentAnalysisIntegrationTests::VerifyCombiningMarkAfterSubstitutedDigitStaysInItsCluster()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(700, 500), 1.0f);

        // Environment precondition: bn-BD substitutes native Bengali digits for "0"-"9".
        int digitSubstitution = -1;
        const int read = ::GetLocaleInfoEx(L"bn-BD", LOCALE_IDIGITSUBSTITUTION | LOCALE_RETURN_NUMBER,
            reinterpret_cast<LPWSTR>(&digitSubstitution), sizeof(digitSubstitution) / sizeof(wchar_t));
        wchar_t nativeDigits[11] = {};
        ::GetLocaleInfoEx(L"bn-BD", LOCALE_SNATIVEDIGITS, nativeDigits, ARRAYSIZE(nativeDigits));
        LOG_OUTPUT(L"bn-BD digit substitution %d, native zero U+%04X", digitSubstitution, static_cast<unsigned int>(nativeDigits[0]));
        if (read == 0 || digitSubstitution != 2 || nativeDigits[0] != L'\u09E6')
        {
            WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped, L"bn-BD does not use native Bengali digit substitution on this machine.");
            return;
        }

        // bn-BD substitutes native (Bengali) digits for "0"-"9"; en-US keeps the Western digits. In both, a COMBINING
        // ACUTE ACCENT after the digit '2' belongs to that digit's cluster.
        const wchar_t* const languages[] = { L"bn-BD", L"en-US" };
        xaml_docs::Run^ runs[ARRAYSIZE(languages)] = {};
        xaml_controls::RichTextBlock^ blocks[ARRAYSIZE(languages)] = {};
        LoadRoot([&](xaml_controls::StackPanel^ root)
        {
            for (size_t i = 0; i < ARRAYSIZE(languages); i++)
            {
                blocks[i] = AddRichTextBlock(root, 40, L"Segoe UI");
                blocks[i]->Language = ref new Platform::String(languages[i]);
                runs[i] = AppendRun(blocks[i], L"12\u0301x");
            }
        });

        struct Cluster
        {
            float leading = 0, trailing = 0, inside = 0;
            int startOffset = 0, endOffset = 0;
            std::vector<int> hits;
        };
        Cluster clusters[ARRAYSIZE(languages)];
        RunOnUIThread([&]()
        {
            for (size_t i = 0; i < ARRAYSIZE(languages); i++)
            {
                auto at = [&](int offset) { return runs[i]->ContentStart->GetPositionAtOffset(offset, xaml_docs::LogicalDirection::Forward); };
                Cluster& cluster = clusters[i];
                const wf::Rect leadingRect = at(1)->GetCharacterRect(xaml_docs::LogicalDirection::Forward);
                cluster.leading = leadingRect.X;
                const float y = leadingRect.Y + leadingRect.Height / 2;
                cluster.inside = CaretX(at(2), xaml_docs::LogicalDirection::Forward);
                cluster.trailing = CaretX(at(3), xaml_docs::LogicalDirection::Backward);
                cluster.startOffset = at(1)->Offset;
                cluster.endOffset = at(3)->Offset;
                for (int step = 1; step < 10; step++)
                {
                    cluster.hits.push_back(OffsetAtPoint(blocks[i], cluster.leading + (cluster.trailing - cluster.leading) * step / 10.0f, y));
                }
            }
        });

        for (size_t i = 0; i < ARRAYSIZE(languages); i++)
        {
            const Cluster& cluster = clusters[i];
            std::wstring hitList;
            for (int hit : cluster.hits)
            {
                hitList += std::to_wstring(hit) + L" ";
            }
            LOG_OUTPUT(L"%s: cluster %f-%f (offsets %d-%d), in-cluster caret %f, hits %s", languages[i],
                cluster.leading, cluster.trailing, cluster.startOffset, cluster.endOffset, cluster.inside, hitList.c_str());

            VERIFY_IS_GREATER_THAN(cluster.trailing - cluster.leading, 5.0f);
            VERIFY_IS_TRUE(IsAtEitherEdge(cluster.inside, cluster.leading, cluster.trailing), L"The position between the digit and its mark is drawn at a cluster edge");
            for (int hit : cluster.hits)
            {
                VERIFY_IS_TRUE(hit == cluster.startOffset || hit == cluster.endOffset, L"Hit testing inside the cluster returns only its boundaries");
            }
            VERIFY_ARE_EQUAL(cluster.startOffset, cluster.hits.front());
            VERIFY_ARE_EQUAL(cluster.endOffset, cluster.hits.back());
        }

        // The bn-BD digit really is substituted: its cluster (a Bengali digit two with the mark) is laid out with a
        // different width than the Western digit two of the en-US Run.
        const float bengaliWidth = clusters[0].trailing - clusters[0].leading;
        const float westernWidth = clusters[1].trailing - clusters[1].leading;
        LOG_OUTPUT(L"Cluster width bn-BD %f, en-US %f", bengaliWidth, westernWidth);
        VERIFY_IS_GREATER_THAN(std::abs(bengaliWidth - westernWidth), 1.0f);
    }
} } } } } }
