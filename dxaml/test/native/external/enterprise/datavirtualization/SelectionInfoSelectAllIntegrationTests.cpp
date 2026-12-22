// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "SelectionInfoSelectAllIntegrationTests.h"

#include <collection.h>
#include <XamlTailored.h>
#include <SafeEventRegistration.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <FocusTestHelper.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Enterprise { namespace DataVirtualization {

    // Read-only items source that reports a fixed list of selected ranges (in the given order, unmerged) and records
    // every SelectRange/DeselectRange call the ListView makes.
    ref class FixedRangesSelectionSource sealed
        : public ::Windows::Foundation::Collections::IVector<Platform::Object^>
        , public Microsoft::UI::Xaml::Data::ISelectionInfo
    {
    private:
        Platform::Collections::Vector<Platform::Object^>^ m_items;
        Platform::Collections::Vector<Microsoft::UI::Xaml::Data::ItemIndexRange^>^ m_ranges;
        Platform::Collections::Vector<Platform::String^>^ m_calls;

    internal:
        FixedRangesSelectionSource(unsigned int itemCount, const std::vector<std::pair<int, unsigned int>>& ranges)
        {
            m_items = ref new Platform::Collections::Vector<Platform::Object^>();
            for (unsigned int i = 0; i < itemCount; ++i)
            {
                m_items->Append(ref new Platform::String(std::to_wstring(i).c_str()));
            }
            m_ranges = ref new Platform::Collections::Vector<Microsoft::UI::Xaml::Data::ItemIndexRange^>();
            for (const auto& range : ranges)
            {
                m_ranges->Append(ref new Microsoft::UI::Xaml::Data::ItemIndexRange(range.first, range.second));
            }
            m_calls = ref new Platform::Collections::Vector<Platform::String^>();
        }

        // Calls made since the last ResetCalls, formatted as "select(first,length)" / "deselect(first,length)".
        property Platform::Collections::Vector<Platform::String^>^ Calls
        {
            Platform::Collections::Vector<Platform::String^>^ get() { return m_calls; }
        }

        void ResetCalls() { m_calls->Clear(); }

    public:
        virtual void SelectRange(Microsoft::UI::Xaml::Data::ItemIndexRange^ itemIndexRange)
        {
            m_calls->Append(ref new Platform::String((L"select(" + std::to_wstring(itemIndexRange->FirstIndex) + L"," + std::to_wstring(itemIndexRange->Length) + L")").c_str()));
        }

        virtual void DeselectRange(Microsoft::UI::Xaml::Data::ItemIndexRange^ itemIndexRange)
        {
            m_calls->Append(ref new Platform::String((L"deselect(" + std::to_wstring(itemIndexRange->FirstIndex) + L"," + std::to_wstring(itemIndexRange->Length) + L")").c_str()));
        }

        virtual bool IsSelected(int index)
        {
            for (auto range : m_ranges)
            {
                if (index >= range->FirstIndex && index < range->FirstIndex + static_cast<int>(range->Length))
                {
                    return true;
                }
            }
            return false;
        }

        virtual ::Windows::Foundation::Collections::IVectorView<Microsoft::UI::Xaml::Data::ItemIndexRange^>^ GetSelectedRanges()
        {
            return m_ranges->GetView();
        }

        virtual ::Windows::Foundation::Collections::IIterator<Platform::Object^>^ First() { return m_items->First(); }
        property unsigned int Size { virtual unsigned int get() { return m_items->Size; } }
        virtual Platform::Object^ GetAt(unsigned int index) { return m_items->GetAt(index); }
        virtual ::Windows::Foundation::Collections::IVectorView<Platform::Object^>^ GetView() { return m_items->GetView(); }
        virtual bool IndexOf(Platform::Object^ value, unsigned int* index) { return m_items->IndexOf(value, index); }
        virtual unsigned int GetMany(unsigned int startIndex, Platform::WriteOnlyArray<Platform::Object^>^ items) { return m_items->GetMany(startIndex, items); }
        virtual void SetAt(unsigned int, Platform::Object^) { throw ref new Platform::NotImplementedException(); }
        virtual void InsertAt(unsigned int, Platform::Object^) { throw ref new Platform::NotImplementedException(); }
        virtual void RemoveAt(unsigned int) { throw ref new Platform::NotImplementedException(); }
        virtual void Append(Platform::Object^) { throw ref new Platform::NotImplementedException(); }
        virtual void RemoveAtEnd() { throw ref new Platform::NotImplementedException(); }
        virtual void Clear() { throw ref new Platform::NotImplementedException(); }
        virtual void ReplaceAll(const Platform::Array<Platform::Object^>^) { throw ref new Platform::NotImplementedException(); }
    };

    namespace
    {
        const unsigned int c_itemCount = 10;

        struct RangesCase
        {
            const wchar_t* description;
            std::vector<std::pair<int, unsigned int>> ranges; // (first index, length), reported in this order
        };

        // Loads a multi-select ListView over the source, focuses its first item, presses Ctrl+A once and verifies
        // that the source received exactly the expected call.
        void RunCtrlACase(const RangesCase& testCase, const wchar_t* expectedCall)
        {
            LOG_OUTPUT(L"Case: %s; expecting %s.", testCase.description, expectedCall);
            FixedRangesSelectionSource^ source = nullptr;
            xaml_controls::ListView^ list = nullptr;
            xaml_controls::ListViewItem^ firstContainer = nullptr;

            RunOnUIThread([&]()
            {
                source = ref new FixedRangesSelectionSource(c_itemCount, testCase.ranges);
                list = ref new xaml_controls::ListView();
                list->SelectionMode = xaml_controls::ListViewSelectionMode::Multiple;
                list->Width = 200;
                list->Height = 600;
                list->ItemsSource = source;
                TestServices::WindowHelper->WindowContent = list;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(c_itemCount, list->Items->Size);
                firstContainer = dynamic_cast<xaml_controls::ListViewItem^>(list->ContainerFromIndex(0));
            });
            VERIFY_IS_NOT_NULL(firstContainer);
            if (!firstContainer)
            {
                return;
            }
            FocusTestHelper::EnsureFocus(firstContainer, xaml::FocusState::Keyboard, 3);

            RunOnUIThread([&]() { source->ResetCalls(); });
            TestServices::KeyboardHelper->PressKeySequence(L"$d$_ctrl#$d$_a#$u$_a#$u$_ctrl");
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                std::wstring calls;
                for (auto call : source->Calls)
                {
                    calls += std::wstring(call->Data()) + L" ";
                }
                LOG_OUTPUT(L"Calls: %s", calls.c_str());
                VERIFY_ARE_EQUAL(1u, source->Calls->Size);
                if (source->Calls->Size > 0)
                {
                    VERIFY_ARE_EQUAL(Platform::StringReference(expectedCall), source->Calls->GetAt(0));
                }
                TestServices::WindowHelper->WindowContent = nullptr;
            });
            TestServices::WindowHelper->WaitForIdle();
        }
    }

    bool SelectionInfoSelectAllIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool SelectionInfoSelectAllIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool SelectionInfoSelectAllIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void SelectionInfoSelectAllIntegrationTests::CtrlADeselectsAllWhenSelectedRangesCoverEveryItem()
    {
        TestCleanupWrapper cleanup;
        const RangesCase cases[] =
        {
            { L"adjacent ranges [0-3][4-9]", { { 0, 4 }, { 4, 6 } } },
            { L"range adjacent to the front of a later range [1-9][0]", { { 1, 9 }, { 0, 1 } } },
            { L"out of order, then a range bridging the gap [6-9][0-2][2-6]", { { 6, 4 }, { 0, 3 }, { 2, 5 } } },
            { L"nested range inside a full range [0-9][3-4]", { { 0, 10 }, { 3, 2 } } },
            { L"range spanning three ranges and two gaps [0-1][4-5][8-9][1-8]", { { 0, 2 }, { 4, 2 }, { 8, 2 }, { 1, 8 } } },
            { L"range extending an existing range at both ends [3-5][0-9]", { { 3, 3 }, { 0, 10 } } },
        };
        for (const auto& testCase : cases)
        {
            RunCtrlACase(testCase, L"deselect(0,10)");
        }
    }

    void SelectionInfoSelectAllIntegrationTests::CtrlASelectsAllWhenMergedRangesLeaveAGap()
    {
        TestCleanupWrapper cleanup;
        const RangesCase cases[] =
        {
            { L"one-item gap between ranges [0-3][5-9]", { { 0, 4 }, { 5, 5 } } },
            { L"last item missing [0-8]", { { 0, 9 } } },
            { L"first item missing after merging [1-4][5-9]", { { 1, 4 }, { 5, 5 } } },
            { L"disjoint ranges inserted before and after [2-4][0][6-9]", { { 2, 3 }, { 0, 1 }, { 6, 4 } } },
            { L"empty range next to a partial range [1-9][0 length 0]", { { 1, 9 }, { 0, 0 } } },
            { L"overlapping ranges that still miss the end [0-5][3-8]", { { 0, 6 }, { 3, 6 } } },
        };
        for (const auto& testCase : cases)
        {
            RunCtrlACase(testCase, L"select(0,10)");
        }
    }

} } } } } }
