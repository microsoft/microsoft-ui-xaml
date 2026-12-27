// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "TextElementCoverageIntegrationTests.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <limits>

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Documents;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Text {

    namespace
    {
        const wchar_t c_xmlns[] = L" xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'";

        Platform::Object^ LoadMarkup(const std::wstring& before, const std::wstring& after)
        {
            return XamlReader::Load(ref new Platform::String((before + c_xmlns + after).c_str()));
        }

        // XamlReader.Load reports a markup value rejected by the property as E_XAMLPARSEFAILED (no test-visible symbol).
        const HRESULT c_xamlParseFailed = static_cast<HRESULT>(0x802B000A);

        // Runs a call that is expected to fail and returns its HRESULT (S_OK if it did not throw).
        template <typename TAction>
        HRESULT CaptureHResult(TAction action)
        {
            try
            {
                action();
                return S_OK;
            }
            catch (Platform::Exception^ e)
            {
                return e->HResult;
            }
        }

        bool AreSame(Platform::Object^ first, Platform::Object^ second)
        {
            return ControlHelper::AreSameObject(first, second);
        }

        bool AreEqual(Thickness a, Thickness b)
        {
            return a.Left == b.Left && a.Top == b.Top && a.Right == b.Right && a.Bottom == b.Bottom;
        }

        Thickness MakeThickness(double left, double top, double right, double bottom)
        {
            return ThicknessHelper::FromLengths(left, top, right, bottom);
        }

        template <typename T>
        T LoadAsWindowContent(const std::wstring& before, const std::wstring& after)
        {
            T root = nullptr;
            RunOnUIThread([&]()
            {
                root = safe_cast<T>(LoadMarkup(before, after));
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();
            return root;
        }
    }

    bool TextElementCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool TextElementCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool TextElementCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void TextElementCoverageIntegrationTests::VerifyFindNameResolvesWithinNamescope()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard errorGuard;
        auto root = LoadAsWindowContent<StackPanel^>(L"<StackPanel",
            L"><Button x:Name='btn' Content='b'/><TextBlock><Run x:Name='r1' Text='one '/><Bold><Run x:Name='r2' Text='two'/></Bold></TextBlock></StackPanel>");

        RunOnUIThread([&]()
        {
            // A separately loaded fragment has its own namescope, even after it joins the same tree.
            auto other = safe_cast<TextBlock^>(LoadMarkup(L"<TextBlock", L"><Run x:Name='r2' Text='other'/></TextBlock>"));
            root->Children->Append(other);
            auto otherRun = safe_cast<Run^>(other->Inlines->GetAt(0));

            auto r1 = dynamic_cast<Run^>(root->FindName(L"r1"));
            auto r2 = dynamic_cast<Run^>(root->FindName(L"r2"));
            auto button = dynamic_cast<Button^>(root->FindName(L"btn"));
            VERIFY_IS_NOT_NULL(r1);
            VERIFY_IS_NOT_NULL(r2);
            VERIFY_IS_NOT_NULL(button);
            if (!r1 || !r2 || !button) { return; }

            VERIFY_IS_TRUE(AreSame(r2, r1->FindName(L"r2")));
            VERIFY_IS_TRUE(AreSame(button, r1->FindName(L"btn")));
            VERIFY_IS_TRUE(AreSame(r1, r2->FindName(L"r1")));
            VERIFY_IS_NULL(r1->FindName(L"missing"));
            VERIFY_IS_TRUE(AreSame(otherRun, otherRun->FindName(L"r2")));
            VERIFY_IS_FALSE(AreSame(r2, otherRun->FindName(L"r2")));
            VERIFY_IS_NULL(otherRun->FindName(L"btn"));

            // An empty C++/CX string is a null HSTRING, which FindName rejects.
            HRESULT hr = CaptureHResult([&]() { r1->FindName(ref new Platform::String(L"")); });
            LOG_OUTPUT(L"FindName(empty) hr=0x%08x", hr);
            VERIFY_ARE_EQUAL(E_INVALIDARG, hr);
        });
    }

    void TextElementCoverageIntegrationTests::VerifyAccessKeyScopeOwnerValidation()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard errorGuard;
        RunOnUIThread([&]()
        {
            auto run = ref new Run();
            auto span = ref new Span();
            auto brush = ref new SolidColorBrush();

            // Not a UIElement/TextElement/flyout.
            HRESULT hr = CaptureHResult([&]() { run->AccessKeyScopeOwner = brush; });
            LOG_OUTPUT(L"Brush owner hr=0x%08x", hr);
            VERIFY_ARE_EQUAL(E_INVALIDARG, hr);
            VERIFY_IS_NULL(run->AccessKeyScopeOwner);

            // A text element that is not an access key scope.
            hr = CaptureHResult([&]() { run->AccessKeyScopeOwner = span; });
            LOG_OUTPUT(L"Non-scope Span owner hr=0x%08x", hr);
            VERIFY_ARE_EQUAL(E_INVALIDARG, hr);
            VERIFY_IS_NULL(run->AccessKeyScopeOwner);

            span->IsAccessKeyScope = true;
            run->AccessKeyScopeOwner = span;
            VERIFY_IS_TRUE(AreSame(span, run->AccessKeyScopeOwner));

            // A rejected assignment keeps the previous owner.
            auto otherSpan = ref new Span();
            VERIFY_ARE_EQUAL(E_INVALIDARG, CaptureHResult([&]() { run->AccessKeyScopeOwner = otherSpan; }));
            VERIFY_ARE_EQUAL(E_INVALIDARG, CaptureHResult([&]() { run->AccessKeyScopeOwner = brush; }));
            VERIFY_IS_TRUE(AreSame(span, run->AccessKeyScopeOwner));

            auto button = ref new Button();
            button->IsAccessKeyScope = true;
            run->AccessKeyScopeOwner = button;
            VERIFY_IS_TRUE(AreSame(button, run->AccessKeyScopeOwner));

            run->AccessKeyScopeOwner = nullptr;
            VERIFY_IS_NULL(run->AccessKeyScopeOwner);
        });
    }

    void TextElementCoverageIntegrationTests::VerifyXamlRootAssignmentRules()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard errorGuard;
        auto textBlock = LoadAsWindowContent<TextBlock^>(L"<TextBlock", L"><Run Text='in tree'/></TextBlock>");

        RunOnUIThread([&]()
        {
            auto xamlRoot = textBlock->XamlRoot;
            VERIFY_IS_NOT_NULL(xamlRoot);
            auto inTree = textBlock->Inlines->GetAt(0);
            VERIFY_IS_TRUE(AreSame(xamlRoot, inTree->XamlRoot));

            auto detached = ref new Run();
            VERIFY_IS_NULL(detached->XamlRoot);
            detached->XamlRoot = nullptr;
            VERIFY_IS_NULL(detached->XamlRoot);

            detached->XamlRoot = xamlRoot;
            VERIFY_IS_TRUE(AreSame(xamlRoot, detached->XamlRoot));
            detached->XamlRoot = xamlRoot;
            VERIFY_IS_TRUE(AreSame(xamlRoot, detached->XamlRoot));

            // Once set, the XamlRoot cannot be cleared (for detached and in-tree elements alike).
            HRESULT hr = CaptureHResult([&]() { detached->XamlRoot = nullptr; });
            LOG_OUTPUT(L"Clear detached XamlRoot hr=0x%08x", hr);
            VERIFY_ARE_EQUAL(E_UNEXPECTED, hr);
            VERIFY_IS_TRUE(AreSame(xamlRoot, detached->XamlRoot));
            VERIFY_ARE_EQUAL(E_UNEXPECTED, CaptureHResult([&]() { inTree->XamlRoot = nullptr; }));
            VERIFY_IS_TRUE(AreSame(xamlRoot, inTree->XamlRoot));
        });
    }

    void TextElementCoverageIntegrationTests::VerifyTextPointerParentAndNegativeOffsetsAtContentEdges()
    {
        TestCleanupWrapper cleanup;
        auto root = LoadAsWindowContent<StackPanel^>(L"<StackPanel",
            L"><TextBlock x:Name='tb' Text='Hello World'/>"
            L"<RichTextBlock><Paragraph x:Name='first'><Run x:Name='abc' Text='abc'/></Paragraph><Paragraph x:Name='empty'/></RichTextBlock></StackPanel>");

        RunOnUIThread([&]()
        {
            auto textBlock = safe_cast<TextBlock^>(root->FindName(L"tb"));
            auto empty = safe_cast<Paragraph^>(root->FindName(L"empty"));
            auto run = safe_cast<Run^>(root->FindName(L"abc"));

            // At the container edges no inline contains the position, so Parent is the owning TextBlock.
            VERIFY_IS_TRUE(AreSame(textBlock, textBlock->ContentStart->Parent));
            VERIFY_IS_TRUE(AreSame(textBlock, textBlock->ContentEnd->Parent));
            // An empty Paragraph contains its own start and end.
            VERIFY_IS_TRUE(AreSame(empty, empty->ContentStart->Parent));
            VERIFY_IS_TRUE(AreSame(empty, empty->ContentEnd->Parent));
            // Control: a position inside a Run reports the Run.
            VERIFY_IS_TRUE(AreSame(run, run->ContentStart->GetPositionAtOffset(1, LogicalDirection::Forward)->Parent));

            auto end = textBlock->ContentEnd;
            const int endOffset = end->Offset;
            LOG_OUTPUT(L"TextBlock ContentStart=%d ContentEnd=%d", textBlock->ContentStart->Offset, endOffset);
            VERIFY_IS_GREATER_THAN(endOffset, 3);

            auto back3 = end->GetPositionAtOffset(-3, LogicalDirection::Backward);
            VERIFY_IS_NOT_NULL(back3);
            if (!back3) { return; }
            VERIFY_ARE_EQUAL(endOffset - 3, back3->Offset);
            VERIFY_ARE_EQUAL(LogicalDirection::Backward, back3->LogicalDirection);

            auto toStart = end->GetPositionAtOffset(-endOffset, LogicalDirection::Forward);
            VERIFY_IS_NOT_NULL(toStart);
            if (!toStart) { return; }
            VERIFY_ARE_EQUAL(0, toStart->Offset);
            VERIFY_ARE_EQUAL(LogicalDirection::Forward, toStart->LogicalDirection);

            // One position past the start cannot be reached.
            VERIFY_IS_NULL(end->GetPositionAtOffset(-(endOffset + 1), LogicalDirection::Backward));
            VERIFY_IS_NULL(toStart->GetPositionAtOffset(-1, LogicalDirection::Backward));
            VERIFY_ARE_EQUAL(endOffset, end->Offset);

            auto same = back3->GetPositionAtOffset(0, LogicalDirection::Forward);
            VERIFY_ARE_EQUAL(endOffset - 3, same->Offset);
            VERIFY_ARE_EQUAL(LogicalDirection::Forward, same->LogicalDirection);
        });
    }

    void TextElementCoverageIntegrationTests::VerifyInvalidParagraphMarginIsRejected()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard errorGuard;
        auto rtb = LoadAsWindowContent<RichTextBlock^>(L"<RichTextBlock", L"><Paragraph><Run Text='in tree'/></Paragraph></RichTextBlock>");

        RunOnUIThread([&]()
        {
            const double nan = std::numeric_limits<double>::quiet_NaN();
            const double inf = std::numeric_limits<double>::infinity();
            const Thickness invalid[] = {
                MakeThickness(-1, 0, 0, 0), MakeThickness(0, -0.5, 0, 0), MakeThickness(0, 0, -1, 0), MakeThickness(0, 0, 0, -0.25),
                MakeThickness(nan, 0, 0, 0), MakeThickness(0, 0, 0, nan), MakeThickness(0, -inf, 0, 0) };
            const Thickness initial = MakeThickness(4, 3, 2, 1);

            std::vector<Block^> paragraphs = { ref new Paragraph(), rtb->Blocks->GetAt(0) };
            for (auto paragraph : paragraphs)
            {
                paragraph->Margin = initial;
                VERIFY_IS_TRUE(AreEqual(initial, paragraph->Margin));
                for (const auto& margin : invalid)
                {
                    HRESULT hr = CaptureHResult([&]() { paragraph->Margin = margin; });
                    LOG_OUTPUT(L"Margin {%f,%f,%f,%f} hr=0x%08x", margin.Left, margin.Top, margin.Right, margin.Bottom, hr);
                    VERIFY_ARE_EQUAL(E_INVALIDARG, hr);
                    VERIFY_IS_TRUE(AreEqual(initial, paragraph->Margin));
                }

                // Zero is the boundary and is accepted.
                const Thickness zero = MakeThickness(0, 0, 0, 0);
                paragraph->Margin = zero;
                VERIFY_IS_TRUE(AreEqual(zero, paragraph->Margin));
            }
        });
    }

    void TextElementCoverageIntegrationTests::VerifyParagraphMarginFromMarkupOnBothParserRoutes()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard errorGuard;
        // Each entry: markup after the RichTextBlock tag name, and the expected margin (Left < 0 marks a load that must fail).
        const struct { const wchar_t* markup; double left, top, right, bottom; } cases[] = {
            { L"><Paragraph Margin='8,4,2,1'/></RichTextBlock>", 8, 4, 2, 1 },
            { L"><RichTextBlock.Resources><Thickness x:Key='pm'>7,3,5,1</Thickness></RichTextBlock.Resources><Paragraph Margin='{StaticResource pm}'/></RichTextBlock>", 7, 3, 5, 1 },
            { L"><Paragraph><Paragraph.Margin><Thickness>1,2,3,4</Thickness></Paragraph.Margin></Paragraph></RichTextBlock>", 1, 2, 3, 4 },
            { L"><Paragraph Margin='0,-2,0,0'/></RichTextBlock>", -1, 0, 0, 0 },
            { L"><RichTextBlock.Resources><Thickness x:Key='pm'>0,0,0,-3</Thickness></RichTextBlock.Resources><Paragraph Margin='{StaticResource pm}'/></RichTextBlock>", -1, 0, 0, 0 },
        };
        // Not tested: a {StaticResource} to an x:String terminates the process (both routes), while Border.Margin accepts it.
        // CBlock::ValidateMargin treats every object value as a Thickness object and dereferences the failed cast. Once fixed,
        // add an x:String resource case that expects the parsed margin.
        // The test infrastructure loads markup through XBF by default; the product default writes text XAML directly.
        for (bool enforceXbfV2Stream : { true, false })
        {
            RuntimeEnabledFeatureOverride route(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, enforceXbfV2Stream);
            RunOnUIThread([&]()
            {
                for (const auto& testCase : cases)
                {
                    RichTextBlock^ rtb = nullptr;
                    HRESULT hr = CaptureHResult([&]() { rtb = safe_cast<RichTextBlock^>(LoadMarkup(L"<RichTextBlock", testCase.markup)); });
                    LOG_OUTPUT(L"EnforceXbfV2Stream=%d: hr=0x%08x for %s", enforceXbfV2Stream, hr, testCase.markup);
                    if (testCase.left < 0)
                    {
                        VERIFY_ARE_EQUAL(c_xamlParseFailed, hr, testCase.markup);
                        continue;
                    }
                    VERIFY_SUCCEEDED(hr, testCase.markup);
                    const unsigned int blockCount = (SUCCEEDED(hr) && rtb) ? rtb->Blocks->Size : 0u;
                    VERIFY_ARE_EQUAL(1u, blockCount, testCase.markup);
                    if (blockCount != 1) { continue; } // Guard only: avoid reading a missing block after the failure above.
                    VERIFY_IS_TRUE(AreEqual(MakeThickness(testCase.left, testCase.top, testCase.right, testCase.bottom), rtb->Blocks->GetAt(0)->Margin), testCase.markup);
                }
            });
        }
    }

}}}}}}