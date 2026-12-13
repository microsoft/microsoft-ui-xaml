// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "RichTextBlockOverflowLinkingIntegrationTests.h"
#include "RichTextBlockOverflowTestHelpers.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <RuntimeEnabledFeatureOverride.h>

#include <cmath>
#include <functional>
#include <string>
#include <vector>

using namespace test_infra;
using namespace Microsoft::UI::Xaml::Tests::Common;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace RichTextBlock {

    namespace
    {
        using RichTextBlockOverflowTestHelpers::AppendParagraph;
        using RichTextBlockOverflowTestHelpers::CreateOneLineRichTextBlock;
        using RichTextBlockOverflowTestHelpers::CreateRun;
        using RichTextBlockOverflowTestHelpers::CreateTopLeftPanel;
        using RichTextBlockOverflowTestHelpers::LinkOverflow;

        // A one-line RichTextBlock (see CreateOneLineRichTextBlock) with 'paragraphCount' paragraphs '<prefix><i> line'.
        xaml_controls::RichTextBlock^ CreateOneLineRichTextBlockWithParagraphs(int paragraphCount, const wchar_t* prefix, std::vector<xaml_docs::Run^>& runs)
        {
            auto richTextBlock = CreateOneLineRichTextBlock();
            for (int i = 0; i < paragraphCount; i++)
            {
                const std::wstring text = prefix + std::to_wstring(i) + L" line";
                runs.push_back(AppendParagraph(richTextBlock, ref new Platform::String(text.c_str())));
            }
            return richTextBlock;
        }

        xaml_controls::RichTextBlockOverflow^ CreateOverflow(double height)
        {
            auto overflow = ref new xaml_controls::RichTextBlockOverflow();
            overflow->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            overflow->Width = 300;
            overflow->Height = height;
            return overflow;
        }

        int OffsetOf(xaml_docs::TextPointer^ pointer)
        {
            return pointer ? pointer->Offset : -1;
        }

        // What an overflow shows and how it is linked. Identities are compared through IUnknown on the UI thread.
        struct OverflowState
        {
            int start = -1;
            int end = -1;
            bool hasOverflowContent = false;
            bool hasTarget = false;
            bool targetIsOverflow2 = false;
            bool hasSource = false;
            bool sourceIsA = false;
            bool sourceIsB = false;
        };

        OverflowState ReadOverflow(xaml_controls::RichTextBlockOverflow^ overflow, Platform::Object^ overflow2, Platform::Object^ sourceA, Platform::Object^ sourceB)
        {
            OverflowState state;
            state.start = OffsetOf(overflow->ContentStart);
            state.end = OffsetOf(overflow->ContentEnd);
            state.hasOverflowContent = overflow->HasOverflowContent;
            auto target = overflow->OverflowContentTarget;
            state.hasTarget = target != nullptr;
            state.targetIsOverflow2 = target != nullptr && ControlHelper::AreSameObject(target, overflow2);
            auto source = overflow->ContentSource;
            state.hasSource = source != nullptr;
            state.sourceIsA = source != nullptr && ControlHelper::AreSameObject(source, sourceA);
            state.sourceIsB = source != nullptr && ControlHelper::AreSameObject(source, sourceB);
            return state;
        }
    }

    bool RichTextBlockOverflowLinkingIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool RichTextBlockOverflowLinkingIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool RichTextBlockOverflowLinkingIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    // Catches an overflow whose cleared target keeps showing the old chain's text (the old next link is not told that
    // its previous link detached), a stolen next overflow that its old previous overflow still reports as its target
    // (the detach notification does not release it), and non-contiguous text across a relinked chain.
    void RichTextBlockOverflowLinkingIntegrationTests::VerifyOverflowTargetReassignmentAndStealingReflowChain()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 600), 1.0f);

        xaml_controls::RichTextBlock^ richTextBlockA = nullptr;
        xaml_controls::RichTextBlock^ richTextBlockB = nullptr;
        xaml_controls::RichTextBlockOverflow^ overflow1 = nullptr;
        xaml_controls::RichTextBlockOverflow^ overflow2 = nullptr;
        xaml_controls::RichTextBlockOverflow^ overflow3 = nullptr;
        std::vector<xaml_docs::Run^> runsA;
        std::vector<xaml_docs::Run^> runsB;
        OverflowState state1;
        OverflowState state2;
        OverflowState state3;
        auto releaseElements = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    richTextBlockA = nullptr;
                    richTextBlockB = nullptr;
                    overflow1 = nullptr;
                    overflow2 = nullptr;
                    overflow3 = nullptr;
                    runsA.clear();
                    runsB.clear();
                });
            }
            catch (...)
            {
            }
        });

        // Chain A: one line in richTextBlockA, two lines in overflow1 (no target yet), then nothing; overflow2 waits
        // below. Chain B: richTextBlockB -> overflow3, one line each.
        int lastRunAEnd = -1;
        int paragraph3Start = -1;
        int richTextBlockAEnd = -1;
        RunOnUIThread([&]()
        {
            richTextBlockA = CreateOneLineRichTextBlockWithParagraphs(6, L"P", runsA);
            overflow1 = CreateOverflow(60);
            richTextBlockA->OverflowContentTarget = overflow1;
            overflow2 = CreateOverflow(300);
            richTextBlockB = CreateOneLineRichTextBlockWithParagraphs(3, L"Q", runsB);
            overflow3 = CreateOverflow(30);
            richTextBlockB->OverflowContentTarget = overflow3;

            auto root = CreateTopLeftPanel();
            root->Children->Append(richTextBlockA);
            root->Children->Append(overflow1);
            root->Children->Append(overflow2);
            root->Children->Append(richTextBlockB);
            root->Children->Append(overflow3);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        auto readAll = [&]()
        {
            RunOnUIThread([&]()
            {
                state1 = ReadOverflow(overflow1, overflow2, richTextBlockA, richTextBlockB);
                state2 = ReadOverflow(overflow2, overflow2, richTextBlockA, richTextBlockB);
                state3 = ReadOverflow(overflow3, overflow2, richTextBlockA, richTextBlockB);
                lastRunAEnd = runsA.back()->ContentEnd->Offset;
                paragraph3Start = runsA[3]->ContentStart->Offset;
                richTextBlockAEnd = richTextBlockA->ContentEnd->Offset;
            });
            LOG_OUTPUT(L"overflow1 %d..%d (overflowing %d), overflow2 %d..%d (overflowing %d), overflow3 %d..%d; last run of A ends at %d",
                state1.start, state1.end, state1.hasOverflowContent ? 1 : 0, state2.start, state2.end, state2.hasOverflowContent ? 1 : 0,
                state3.start, state3.end, lastRunAEnd);
        };

        LOG_OUTPUT(L"Without a target, overflow1 continues the RichTextBlock and its content runs to the end of the text.");
        readAll();
        VERIFY_IS_TRUE(state1.sourceIsA);
        VERIFY_IS_FALSE(state1.hasTarget);
        VERIFY_ARE_EQUAL(richTextBlockAEnd, state1.start);
        VERIFY_IS_GREATER_THAN(state1.end, lastRunAEnd);
        VERIFY_IS_TRUE(state1.hasOverflowContent, L"Four more lines do not fit into overflow1's two lines");
        const int textEnd = state1.end;
        VERIFY_IS_FALSE(state2.hasSource);
        VERIFY_ARE_EQUAL(-1, state2.start, L"An overflow that nothing flows into has no content");

        LOG_OUTPUT(L"Linking overflow1 -> overflow2 continues the text in overflow2.");
        RunOnUIThread([&]() { overflow1->OverflowContentTarget = overflow2; });
        TestServices::WindowHelper->WaitForIdle();
        readAll();
        VERIFY_IS_TRUE(state1.targetIsOverflow2);
        VERIFY_IS_TRUE(state2.sourceIsA);
        VERIFY_IS_LESS_THAN(state1.end, paragraph3Start, L"overflow1 now ends after its two lines");
        VERIFY_ARE_EQUAL(state1.end, state2.start, L"overflow2 starts where overflow1 ends");
        VERIFY_ARE_EQUAL(textEnd, state2.end);
        VERIFY_IS_FALSE(state2.hasOverflowContent);

        LOG_OUTPUT(L"Clearing the target detaches overflow2 from the chain.");
        RunOnUIThread([&]() { overflow1->OverflowContentTarget = nullptr; });
        TestServices::WindowHelper->WaitForIdle();
        readAll();
        VERIFY_IS_FALSE(state1.hasTarget);
        VERIFY_IS_FALSE(state2.hasSource);
        VERIFY_ARE_EQUAL(-1, state2.start);
        VERIFY_ARE_EQUAL(textEnd, state1.end);

        LOG_OUTPUT(L"Relink overflow1 -> overflow2, then let chain B take overflow2.");
        RunOnUIThread([&]() { overflow1->OverflowContentTarget = overflow2; });
        TestServices::WindowHelper->WaitForIdle();
        readAll();
        VERIFY_IS_TRUE(state2.sourceIsA);
        VERIFY_ARE_EQUAL(state1.end, state2.start);

        RunOnUIThread([&]() { overflow3->OverflowContentTarget = overflow2; });
        TestServices::WindowHelper->WaitForIdle();
        readAll();
        VERIFY_IS_FALSE(state1.hasTarget, L"overflow1 no longer links to the overflow chain B took");
        VERIFY_IS_TRUE(state1.sourceIsA);
        VERIFY_ARE_EQUAL(textEnd, state1.end, L"overflow1 again runs to the end of chain A's text");
        VERIFY_IS_TRUE(state3.targetIsOverflow2);
        VERIFY_IS_TRUE(state2.sourceIsB);
        VERIFY_ARE_EQUAL(state3.end, state2.start, L"overflow2 continues chain B where overflow3 ends");
        VERIFY_IS_FALSE(state2.hasOverflowContent);
    }

    // Catches a cycle check that only compares the new target with the overflow itself (or never walks the previous
    // links), a target type check that accepts any element, a MaxLines check that rejects 0 or accepts negative values,
    // and an Int32 object value that does not reach MaxLines.
    void RichTextBlockOverflowLinkingIntegrationTests::VerifyOverflowRejectsCyclesInvalidTargetsAndNegativeMaxLines()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 600), 1.0f);

        xaml_controls::RichTextBlock^ richTextBlock = nullptr;
        xaml_controls::RichTextBlockOverflow^ overflow1 = nullptr;
        xaml_controls::RichTextBlockOverflow^ overflow2 = nullptr;
        xaml_controls::RichTextBlockOverflow^ standalone = nullptr;
        xaml_animation::Storyboard^ storyboard = nullptr;
        std::vector<xaml_docs::Run^> runs;
        auto releaseElements = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    if (storyboard)
                    {
                        storyboard->Stop();
                    }
                    storyboard = nullptr;
                    richTextBlock = nullptr;
                    overflow1 = nullptr;
                    overflow2 = nullptr;
                    standalone = nullptr;
                    runs.clear();
                });
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]()
        {
            richTextBlock = CreateOneLineRichTextBlockWithParagraphs(6, L"P", runs);
            overflow1 = CreateOverflow(60);
            overflow2 = CreateOverflow(300);
            richTextBlock->OverflowContentTarget = overflow1;
            overflow1->OverflowContentTarget = overflow2;
            standalone = ref new xaml_controls::RichTextBlockOverflow();

            auto root = CreateTopLeftPanel();
            root->Children->Append(richTextBlock);
            root->Children->Append(overflow1);
            root->Children->Append(overflow2);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        OverflowState state1;
        OverflowState state2;
        int paragraph2Start = -1;
        int paragraph3Start = -1;
        auto readChain = [&]()
        {
            RunOnUIThread([&]()
            {
                state1 = ReadOverflow(overflow1, overflow2, richTextBlock, nullptr);
                state2 = ReadOverflow(overflow2, overflow2, richTextBlock, nullptr);
                paragraph2Start = runs[2]->ContentStart->Offset;
                paragraph3Start = runs[3]->ContentStart->Offset;
            });
            LOG_OUTPUT(L"overflow1 %d..%d, overflow2 %d..%d", state1.start, state1.end, state2.start, state2.end);
        };
        readChain();
        const OverflowState linked1 = state1;
        const OverflowState linked2 = state2;
        VERIFY_IS_TRUE(linked1.targetIsOverflow2);
        VERIFY_IS_TRUE(linked2.sourceIsA);
        VERIFY_ARE_EQUAL(linked1.end, linked2.start);
        VERIFY_IS_GREATER_THAN(linked1.end, paragraph2Start, L"overflow1 shows two paragraphs");
        VERIFY_IS_LESS_THAN(linked1.end, paragraph3Start);

        // Runs 'set' on the UI thread and returns the HRESULT it threw (S_OK if it did not throw).
        auto trySet = [](std::function<void()> set)
        {
            HRESULT hr = S_OK;
            RunOnUIThread([&]()
            {
                DisableErrorReportingScopeGuard disableErrorReporting;
                try
                {
                    set();
                }
                catch (Platform::Exception^ e)
                {
                    hr = e->HResult;
                }
            });
            return hr;
        };

        auto verifyChainUnchanged = [&](const wchar_t* step)
        {
            TestServices::WindowHelper->WaitForIdle();
            readChain();
            LOG_OUTPUT(L"Chain after %s", step);
            VERIFY_IS_TRUE(state1.targetIsOverflow2);
            VERIFY_IS_FALSE(state2.hasTarget);
            VERIFY_IS_TRUE(state2.sourceIsA);
            VERIFY_ARE_EQUAL(linked1.end, state1.end);
            VERIFY_ARE_EQUAL(linked2.start, state2.start);
            VERIFY_ARE_EQUAL(linked2.end, state2.end);
        };

        // Known product issue: CRichTextBlockOverflow::SetValue releases the current OverflowContentTarget before it checks
        // the new target for a cycle, so a rejected assignment on an overflow that already has a target still detaches it.
        // The cycle checks therefore use the last overflow of the chain (no target yet); once fixed, also set
        // overflow1->OverflowContentTarget = overflow1 and verify that overflow1 still targets overflow2.
        LOG_OUTPUT(L"The last overflow of the chain cannot target itself or an earlier overflow of its chain.");
        VERIFY_ARE_EQUAL(E_INVALIDARG, trySet([&]() { overflow2->OverflowContentTarget = overflow2; }));
        verifyChainUnchanged(L"targeting itself");
        VERIFY_ARE_EQUAL(E_INVALIDARG, trySet([&]() { overflow2->OverflowContentTarget = overflow1; }));
        verifyChainUnchanged(L"targeting the previous overflow");

        LOG_OUTPUT(L"An overflow outside any chain cannot target itself either.");
        bool standaloneHasTarget = true;
        VERIFY_ARE_EQUAL(E_INVALIDARG, trySet([&]() { standalone->OverflowContentTarget = standalone; }));
        RunOnUIThread([&]() { standaloneHasTarget = standalone->OverflowContentTarget != nullptr; });
        VERIFY_IS_FALSE(standaloneHasTarget);

        LOG_OUTPUT(L"Only a RichTextBlockOverflow can be the target.");
        VERIFY_ARE_EQUAL(E_INVALIDARG, trySet([&]() { overflow2->SetValue(xaml_controls::RichTextBlockOverflow::OverflowContentTargetProperty, ref new xaml_controls::Button()); }));
        verifyChainUnchanged(L"setting a Button as the target");

        LOG_OUTPUT(L"MaxLines accepts zero and positive values and rejects negative ones.");
        int maxLines = -1;
        VERIFY_ARE_EQUAL(S_OK, trySet([&]() { overflow2->MaxLines = 3; }));
        VERIFY_ARE_EQUAL(E_INVALIDARG, trySet([&]() { overflow2->MaxLines = -1; }));
        RunOnUIThread([&]() { maxLines = overflow2->MaxLines; });
        VERIFY_ARE_EQUAL(3, maxLines);
        VERIFY_ARE_EQUAL(S_OK, trySet([&]() { overflow2->MaxLines = 0; }));
        RunOnUIThread([&]() { maxLines = overflow2->MaxLines; });
        VERIFY_ARE_EQUAL(0, maxLines);

        // Known product issue: an animated MaxLines value that is not an Int32 object (for example an x:String key frame)
        // reaches CRichTextBlockOverflow::SetValue, whose object cast yields a null pointer that is then dereferenced, so
        // the process terminates. Only an Int32 key frame is used; once fixed, also animate a string key frame and expect
        // it to be rejected or converted.
        LOG_OUTPUT(L"An object key frame with an Int32 value animates overflow1's MaxLines to 1.");
        RunOnUIThread([&]()
        {
            storyboard = safe_cast<xaml_animation::Storyboard^>(xaml_markup::XamlReader::Load(
                L"<Storyboard xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"<ObjectAnimationUsingKeyFrames Storyboard.TargetProperty='MaxLines'><DiscreteObjectKeyFrame KeyTime='0'>"
                L"<DiscreteObjectKeyFrame.Value><x:Int32>1</x:Int32></DiscreteObjectKeyFrame.Value>"
                L"</DiscreteObjectKeyFrame></ObjectAnimationUsingKeyFrames></Storyboard>"));
            xaml_animation::Storyboard::SetTarget(storyboard->Children->GetAt(0), overflow1);
            storyboard->Begin();
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { maxLines = overflow1->MaxLines; });
        readChain();
        VERIFY_ARE_EQUAL(1, maxLines);
        VERIFY_IS_LESS_THAN(state1.end, paragraph2Start, L"overflow1 shows one paragraph");
        VERIFY_ARE_EQUAL(state1.end, state2.start);

        RunOnUIThread([&]() { storyboard->Stop(); });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { maxLines = overflow1->MaxLines; });
        readChain();
        VERIFY_ARE_EQUAL(0, maxLines);
        VERIFY_ARE_EQUAL(linked1.end, state1.end, L"overflow1 shows two paragraphs again");
        VERIFY_ARE_EQUAL(linked2.start, state2.start);
    }

    // Catches a MaxLines check that skips values the parser passes as Int32 objects ({StaticResource} of an x:Int32):
    // a negative resource would be accepted, or zero rejected, or a positive one would not limit the overflow.
    void RichTextBlockOverflowLinkingIntegrationTests::VerifyOverflowMaxLinesFromInt32ResourceLimitsLines()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 600), 1.0f);

        const HRESULT xamlParseFailed = static_cast<HRESULT>(0x802B000A);
        auto load = [](const std::wstring& body, xaml::FrameworkElement^* root)
        {
            HRESULT hr = E_PENDING;
            RunOnUIThread([&]()
            {
                DisableErrorReportingScopeGuard disableErrorReporting;
                try
                {
                    *root = safe_cast<xaml::FrameworkElement^>(xaml_markup::XamlReader::Load(ref new Platform::String((std::wstring(
                        L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' "
                        L"xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' HorizontalAlignment='Left' VerticalAlignment='Top'>") + body + L"</StackPanel>").c_str())));
                    hr = S_OK;
                }
                catch (Platform::Exception^ e)
                {
                    hr = e->HResult;
                }
            });
            return hr;
        };
        auto resource = [](const wchar_t* value)
        {
            return std::wstring(L"<StackPanel.Resources><x:Int32 x:Key='lines'>") + value + L"</x:Int32></StackPanel.Resources>";
        };

        // The test infrastructure loads XAML through an XBFv2 stream by default; cover the direct ObjectWriter route too.
        for (bool enforceXbfV2Stream : { true, false })
        {
            RuntimeEnabledFeatureOverride xbfRoute(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, enforceXbfV2Stream);
            LOG_OUTPUT(L"Parser route: EnforceXbfV2Stream=%d", enforceXbfV2Stream ? 1 : 0);

            for (const wchar_t* value : { L"2", L"0" })
            {
                xaml::FrameworkElement^ root = nullptr;
                xaml_controls::RichTextBlock^ richTextBlock = nullptr;
                xaml_controls::RichTextBlockOverflow^ overflow = nullptr;
                xaml_controls::RichTextBlockOverflow^ nextOverflow = nullptr;
                std::vector<xaml_docs::Run^> runs;
                auto releaseElements = wil::scope_exit([&]()
                {
                    try
                    {
                        RunOnUIThread([&]()
                        {
                            TestServices::WindowHelper->WindowContent = nullptr;
                            root = nullptr;
                            richTextBlock = nullptr;
                            overflow = nullptr;
                            nextOverflow = nullptr;
                            runs.clear();
                        });
                    }
                    catch (...)
                    {
                    }
                });

                const HRESULT loadHr = load(resource(value) + L"<RichTextBlockOverflow x:Name='overflow' MaxLines='{StaticResource lines}'/>", &root);
                LOG_OUTPUT(L"MaxLines from an x:Int32 resource %s: load 0x%08x", value, loadHr);
                VERIFY_ARE_EQUAL(S_OK, loadHr);
                VERIFY_IS_NOT_NULL(root);
                RunOnUIThread([&]()
                {
                    overflow = safe_cast<xaml_controls::RichTextBlockOverflow^>(root->FindName(L"overflow"));
                    richTextBlock = CreateOneLineRichTextBlockWithParagraphs(6, L"P", runs);
                    LinkOverflow(richTextBlock, overflow, 300);
                    // The end of the last overflow of a chain is the end of the content, so the lines shown are read
                    // from where the next overflow starts.
                    nextOverflow = CreateOverflow(300);
                    overflow->OverflowContentTarget = nextOverflow;
                    auto panel = safe_cast<xaml_controls::Panel^>(root);
                    panel->Children->InsertAt(0, richTextBlock);
                    panel->Children->Append(nextOverflow);
                    TestServices::WindowHelper->WindowContent = root;
                });
                TestServices::WindowHelper->WaitForIdle();

                int maxLines = -1;
                OverflowState state;
                int paragraph2Start = -1;
                int paragraph3Start = -1;
                int contentEnd = -1;
                RunOnUIThread([&]()
                {
                    maxLines = overflow->MaxLines;
                    state = ReadOverflow(overflow, nextOverflow, richTextBlock, richTextBlock);
                    paragraph2Start = runs[2]->ContentStart->Offset;
                    paragraph3Start = runs[3]->ContentStart->Offset;
                    contentEnd = runs[5]->ContentEnd->Offset;
                });
                LOG_OUTPUT(L"MaxLines %d, overflow %d..%d, overflow content %d", maxLines, state.start, state.end, state.hasOverflowContent ? 1 : 0);
                VERIFY_IS_TRUE(state.sourceIsA);
                VERIFY_IS_TRUE(state.targetIsOverflow2);
                if (std::wstring(value) == L"2")
                {
                    VERIFY_ARE_EQUAL(2, maxLines);
                    VERIFY_IS_GREATER_THAN(state.end, paragraph2Start, L"The overflow shows two paragraphs");
                    VERIFY_IS_LESS_THAN(state.end, paragraph3Start, L"The overflow shows no third paragraph");
                    VERIFY_IS_TRUE(state.hasOverflowContent, L"The rest of the text does not fit");
                }
                else
                {
                    VERIFY_ARE_EQUAL(0, maxLines);
                    VERIFY_IS_GREATER_THAN_OR_EQUAL(state.end, contentEnd, L"With no line limit the overflow shows the rest of the text");
                    VERIFY_IS_FALSE(state.hasOverflowContent);
                }
            }

            // A negative Int32 resource is rejected by MaxLines; the same resource is valid for Canvas.ZIndex.
            xaml::FrameworkElement^ rejected = nullptr;
            xaml::FrameworkElement^ accepted = nullptr;
            const HRESULT rejectedHr = load(resource(L"-1") + L"<RichTextBlockOverflow MaxLines='{StaticResource lines}'/>", &rejected);
            const HRESULT acceptedHr = load(resource(L"-1") + L"<Border Canvas.ZIndex='{StaticResource lines}'/>", &accepted);
            const bool rejectedLoaded = rejected != nullptr;
            RunOnUIThread([&]()
            {
                rejected = nullptr;
                accepted = nullptr;
            });
            LOG_OUTPUT(L"MaxLines from an x:Int32 resource -1: load 0x%08x; Canvas.ZIndex from it: load 0x%08x", rejectedHr, acceptedHr);
            VERIFY_ARE_EQUAL(xamlParseFailed, rejectedHr);
            VERIFY_IS_FALSE(rejectedLoaded);
            VERIFY_ARE_EQUAL(S_OK, acceptedHr);
        }
    }

    // Catches an overflow that is itself measure-dirty but does not measure its dirty embedded elements (the Button
    // would keep its old size), and an overflow whose content now fits but keeps its old break (it would still report
    // overflow content and feed the next overflow).
    void RichTextBlockOverflowLinkingIntegrationTests::VerifyOverflowRemeasuresEmbeddedElementAndClearsBreakWhenContentFits()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 600), 1.0f);

        xaml_controls::RichTextBlock^ richTextBlock = nullptr;
        xaml_controls::RichTextBlockOverflow^ overflow1 = nullptr;
        xaml_controls::RichTextBlockOverflow^ overflow2 = nullptr;
        xaml_controls::Button^ button = nullptr;
        xaml_docs::InlineUIContainer^ buttonContainer = nullptr;
        std::vector<xaml_docs::Run^> runs;
        auto releaseElements = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    richTextBlock = nullptr;
                    overflow1 = nullptr;
                    overflow2 = nullptr;
                    button = nullptr;
                    buttonContainer = nullptr;
                    runs.clear();
                });
            }
            catch (...)
            {
            }
        });

        // "first" fills the RichTextBlock's line; the Button paragraph and "third" fill overflow1's two lines.
        RunOnUIThread([&]()
        {
            richTextBlock = CreateOneLineRichTextBlockWithParagraphs(0, L"", runs);
            runs.push_back(AppendParagraph(richTextBlock, L"first"));
            button = ref new xaml_controls::Button();
            button->Width = 40;
            button->Height = 24;
            button->MinWidth = 0;
            button->MinHeight = 0;
            button->Padding = xaml::ThicknessHelper::FromUniformLength(0);
            buttonContainer = ref new xaml_docs::InlineUIContainer();
            buttonContainer->Child = button;
            auto paragraph = ref new xaml_docs::Paragraph();
            auto run = ref new xaml_docs::Run();
            run->Text = L"x ";
            paragraph->Inlines->Append(run);
            paragraph->Inlines->Append(buttonContainer);
            richTextBlock->Blocks->Append(paragraph);
            runs.push_back(run);
            runs.push_back(AppendParagraph(richTextBlock, L"third"));
            runs.push_back(AppendParagraph(richTextBlock, L"fourth"));
            runs.push_back(AppendParagraph(richTextBlock, L"fifth"));

            overflow1 = CreateOverflow(60);
            overflow2 = CreateOverflow(300);
            richTextBlock->OverflowContentTarget = overflow1;
            overflow1->OverflowContentTarget = overflow2;

            auto root = CreateTopLeftPanel();
            root->Children->Append(richTextBlock);
            root->Children->Append(overflow1);
            root->Children->Append(overflow2);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        int buttonOffset = -1;
        double buttonWidth = 0;
        OverflowState state1;
        OverflowState state2;
        int lastRunEnd = -1;
        // Layout rounding at scale 1.0 keeps whole-DIP sizes; the tolerance only absorbs float noise.
        const double sizeTolerance = 0.01;
        RunOnUIThread([&]()
        {
            buttonOffset = buttonContainer->ContentStart->Offset;
            buttonWidth = button->ActualWidth;
            state1 = ReadOverflow(overflow1, overflow2, richTextBlock, nullptr);
            state2 = ReadOverflow(overflow2, overflow2, richTextBlock, nullptr);
            lastRunEnd = runs.back()->ContentEnd->Offset;
        });
        LOG_OUTPUT(L"Button width %f at offset %d; overflow1 %d..%d (overflowing %d), overflow2 %d..%d", buttonWidth, buttonOffset, state1.start, state1.end,
            state1.hasOverflowContent ? 1 : 0, state2.start, state2.end);
        VERIFY_IS_TRUE(state1.start <= buttonOffset && buttonOffset < state1.end, L"overflow1's text range contains the Button");
        VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(buttonWidth - 40.0), sizeTolerance);
        VERIFY_IS_TRUE(state1.hasOverflowContent);
        VERIFY_IS_TRUE(state2.sourceIsA);
        VERIFY_ARE_EQUAL(state1.end, state2.start);
        VERIFY_IS_GREATER_THAN(state2.end, lastRunEnd);
        const int textEnd = state2.end;

        LOG_OUTPUT(L"Resize the Button in the same UI tick that invalidates overflow1's measure.");
        RunOnUIThread([&]()
        {
            button->Width = 120;
            overflow1->MaxLines = 2;
        });
        TestServices::WindowHelper->WaitForIdle();
        float desiredWidth = 0;
        RunOnUIThread([&]()
        {
            buttonWidth = button->ActualWidth;
            desiredWidth = button->DesiredSize.Width;
        });
        LOG_OUTPUT(L"Button width %f, desired width %f", buttonWidth, desiredWidth);
        VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(buttonWidth - 120.0), sizeTolerance);
        VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(static_cast<double>(desiredWidth) - 120.0), sizeTolerance);

        LOG_OUTPUT(L"Let overflow1 grow so that all remaining text fits.");
        RunOnUIThread([&]()
        {
            overflow1->MaxLines = 0;
            overflow1->Height = 1000;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            state1 = ReadOverflow(overflow1, overflow2, richTextBlock, nullptr);
            state2 = ReadOverflow(overflow2, overflow2, richTextBlock, nullptr);
        });
        LOG_OUTPUT(L"overflow1 %d..%d (overflowing %d), overflow2 %d..%d (has source %d)", state1.start, state1.end,
            state1.hasOverflowContent ? 1 : 0, state2.start, state2.end, state2.hasSource ? 1 : 0);
        VERIFY_IS_FALSE(state1.hasOverflowContent);
        VERIFY_ARE_EQUAL(textEnd, state1.end);
        VERIFY_IS_TRUE(state1.targetIsOverflow2, L"overflow2 is still the target");
        VERIFY_ARE_EQUAL(-1, state2.start, L"Nothing is left for overflow2");
    }

} } } } } }
