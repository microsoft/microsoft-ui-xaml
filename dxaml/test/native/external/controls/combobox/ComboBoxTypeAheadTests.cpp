// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ComboBoxTypeAheadTests.h"

#include <generic\DependencyObjectTests.h>
#include <generic\FrameworkElementTests.h>

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>

#include <ComboBoxHelper.h>
#include <ControlHelper.h>
#include <FocusTestHelper.h>
#include <TreeHelper.h>

#include <chrono>
#include <random>
#include <string>
#include <vector>
#include <FileLoader.h>

#include "KeyboardInjectionOverride.h"

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ComboBox {

    // An item that counts how often its text is read. That shows each search, also one that finds nothing.
    ref class SearchedItem sealed : public ::Windows::Foundation::IStringable
    {
    internal:
        SearchedItem(Platform::String^ text)
            : m_text(text)
            , m_readCount(0)
        {}

        int GetReadCount() { return m_readCount; }

    public:
        virtual Platform::String^ ToString()
        {
            m_readCount++;
            return m_text;
        }

    private:
        Platform::String^ m_text;
        int m_readCount;
    };

    // A new ComboBox with the focus, for characters that KeyboardHelper can't type.
    class SearchedComboBox
    {
    public:
        SearchedComboBox(std::initializer_list<std::wstring> itemTexts, bool isEditable = false)
        {
            RunOnUIThread([&]()
            {
                m_comboBox = ref new xaml_controls::ComboBox();
                if (isEditable)
                {
                    m_comboBox->IsEditable = true;
                    m_comboBox->SelectionChangedTrigger = xaml_controls::ComboBoxSelectionChangedTrigger::Always;
                }

                for (const auto& text : itemTexts)
                {
                    auto item = ref new SearchedItem(ref new Platform::String(text.c_str()));
                    m_items.push_back(item);
                    m_comboBox->Items->Append(item);
                }

                m_button = ref new xaml_controls::Button();

                auto rootPanel = ref new xaml_controls::StackPanel();
                rootPanel->Children->Append(m_comboBox);
                rootPanel->Children->Append(m_button);
                TestServices::WindowHelper->WindowContent = rootPanel;
            });
            TestServices::WindowHelper->WaitForIdle();

            SetFocus(m_comboBox);
        }

        xaml_controls::ComboBox^ Get() { return m_comboBox; }

        // Waits only for the focus events. Waiting for idle could take longer than the search text lasts.
        void MoveFocusAwayAndBack()
        {
            FocusTestHelper::EnsureFocus(m_button, xaml::FocusState::Programmatic);
            FocusTestHelper::EnsureFocus(m_comboBox, xaml::FocusState::Programmatic);
        }

        // Has to be called on the UI thread.
        void PressEnter()
        {
            // With the release, because no characters are received after a handled key press.
            auto xamlRoot = m_comboBox->XamlRoot;
            TestServices::WindowHelper->InjectWindowMessage(WM_KEYDOWN, VK_RETURN, 0x00000001, xamlRoot);
            TestServices::WindowHelper->InjectWindowMessage(WM_KEYUP, VK_RETURN, 0xC0000001, xamlRoot);
        }

        // Sends one WM_CHAR for each UTF-16 unit, as Windows does, and returns how many item texts were read meanwhile.
        // Has to be called on the UI thread.
        int Type(const std::wstring& units)
        {
            const int readCountBefore = GetReadCount();
            for (wchar_t unit : units)
            {
                TestServices::WindowHelper->InjectWindowMessage(WM_CHAR, unit, 1, m_comboBox->XamlRoot);
            }
            return GetReadCount() - readCountBefore;
        }

    private:
        void SetFocus(xaml_controls::Control^ control)
        {
            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(control->Focus(xaml::FocusState::Programmatic));
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        int GetReadCount()
        {
            int readCount = 0;
            for (auto item : m_items)
            {
                readCount += item->GetReadCount();
            }
            return readCount;
        }

        xaml_controls::ComboBox^ m_comboBox;
        xaml_controls::Button^ m_button;
        std::vector<SearchedItem^> m_items;
    };

    // U+20BB7, and U+20B9F, which starts with the same UTF-16 unit.
    static const wchar_t* const c_character = L"\xD842\xDFB7";
    static const wchar_t* const c_firstHalf = L"\xD842";
    static const wchar_t* const c_secondHalf = L"\xDFB7";
    static const wchar_t* const c_otherCharacter = L"\xD842\xDF9F";

    bool ComboBoxTypeAheadTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ComboBoxTypeAheadTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ComboBoxTypeAheadTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ComboBoxTypeAheadTests::CanChangeSelectionWhileComboBoxIsOpenedShort()
    {
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendExpectedString(L"Lizard");

        runnerParams->SetNumberOfItems(NumberOfItems::Twenty);
        runnerParams->SetShouldOpenDropDown(true);

        CanChangeSelectionRunner(runnerParams, ConvertNumberOfItemsEnumToInt(ComboBox::NumberOfItems::Twenty) / 2);
    }

    void ComboBoxTypeAheadTests::CanChangeSelectionWhileComboBoxIsOpenedLong()
    {
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendExpectedString(L"Lizard");

        runnerParams->SetNumberOfItems(NumberOfItems::TwoHundred);
        runnerParams->SetShouldOpenDropDown(true);

        CanChangeSelectionRunner(runnerParams, ConvertNumberOfItemsEnumToInt(ComboBox::NumberOfItems::TwoHundred) / 2);
    }

    void ComboBoxTypeAheadTests::CanChangeSelectionWhileComboBoxIsClosedShort()
    {
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendExpectedString(L"Lizard");

        runnerParams->SetNumberOfItems(NumberOfItems::Twenty);

        CanChangeSelectionRunner(runnerParams, ConvertNumberOfItemsEnumToInt(ComboBox::NumberOfItems::Twenty) / 2);
    }

    void ComboBoxTypeAheadTests::CanChangeSelectionWhileComboBoxIsClosedLong()
    {
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendExpectedString(L"Lizard");

        runnerParams->SetNumberOfItems(NumberOfItems::TwoHundred);

        CanChangeSelectionRunner(runnerParams, ConvertNumberOfItemsEnumToInt(ComboBox::NumberOfItems::TwoHundred) / 2);
    }

    void ComboBoxTypeAheadTests::NoResultsFoundOpenedShort()
    {
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"Q");

        runnerParams->SetNumberOfItems(NumberOfItems::Twenty);
        runnerParams->SetShouldOpenDropDown(true);
        TypeAheadRunner(runnerParams);

        runnerParams->SetStartIndex(0);
        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::NoResultsFoundClosedShort()
    {
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"Q");

        runnerParams->SetNumberOfItems(NumberOfItems::Twenty);
        TypeAheadRunner(runnerParams);

        runnerParams->SetStartIndex(0);
        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::NoResultsFoundOpenedLong()
    {
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"Q");

        runnerParams->SetNumberOfItems(NumberOfItems::TwoHundred);
        runnerParams->SetShouldOpenDropDown(true);
        TypeAheadRunner(runnerParams);

        runnerParams->SetStartIndex(0);
        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::NoResultsFoundClosedLong()
    {
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"Q");

        runnerParams->SetNumberOfItems(NumberOfItems::TwoHundred);
        TypeAheadRunner(runnerParams);

        runnerParams->SetStartIndex(0);
        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::NoResultsFoundComboBoxItems()
    {
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"Q");

        runnerParams->SetNumberOfItems(NumberOfItems::Twenty);
        runnerParams->SetShouldOpenDropDown(true);
        runnerParams->SetItemType(ComboBoxItemType::ComboBoxItem);
        TypeAheadRunner(runnerParams);

        runnerParams->SetStartIndex(0);
        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::NoResultsFoundStackPanelItemsPanel()
    {
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"Q");

        runnerParams->SetNumberOfItems(NumberOfItems::Twenty);
        runnerParams->SetShouldOpenDropDown(true);
        runnerParams->SetSetupType(ComboBoxSetupType::StackPanelItemsPanel);
        TypeAheadRunner(runnerParams);

        runnerParams->SetStartIndex(0);
        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::NoResultsFoundBecauseSearchIsDisabled()
    {
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"K");

        runnerParams->SetSetupType(ComboBoxSetupType::TextSearchIsDisabled);
        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::CanHitFirstResultOpenedShort()
    {
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"K");
        runnerParams->AppendExpectedString(L"Kangaroo");

        runnerParams->SetNumberOfItems(NumberOfItems::Twenty);
        runnerParams->SetShouldOpenDropDown(true);
        TypeAheadRunner(runnerParams);

        runnerParams->SetStartIndex(0);
        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::CanHitFirstResultClosedShort()
    {
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"K");
        runnerParams->AppendExpectedString(L"Kangaroo");

        runnerParams->SetNumberOfItems(NumberOfItems::Twenty);
        TypeAheadRunner(runnerParams);

        runnerParams->SetStartIndex(0);
        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::CanHitFirstResultOpenedLong()
    {
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"K");
        runnerParams->AppendExpectedString(L"Kangaroo");

        runnerParams->SetNumberOfItems(NumberOfItems::TwoHundred);
        runnerParams->SetShouldOpenDropDown(true);
        TypeAheadRunner(runnerParams);

        runnerParams->SetStartIndex(0);
        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::CanHitFirstResultClosedLong()
    {
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"K");
        runnerParams->AppendExpectedString(L"Kangaroo");

        runnerParams->SetNumberOfItems(NumberOfItems::TwoHundred);
        TypeAheadRunner(runnerParams);

        runnerParams->SetStartIndex(0);
        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::CanHitFirstResultComboBoxItems()
    {
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"K");
        runnerParams->AppendExpectedString(L"Kangaroo");

        runnerParams->SetNumberOfItems(NumberOfItems::Twenty);
        runnerParams->SetShouldOpenDropDown(true);
        runnerParams->SetItemType(ComboBoxItemType::ComboBoxItem);
        TypeAheadRunner(runnerParams);

        runnerParams->SetStartIndex(0);
        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::CanHitFirstResultStackPanelItemsPanel()
    {
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"K");
        runnerParams->AppendExpectedString(L"Kangaroo");

        runnerParams->SetNumberOfItems(NumberOfItems::Twenty);
        runnerParams->SetShouldOpenDropDown(true);
        runnerParams->SetSetupType(ComboBoxSetupType::StackPanelItemsPanel);
        TypeAheadRunner(runnerParams);

        runnerParams->SetStartIndex(0);
        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::CanHitFirstResultLoopingOpenedShort()
    {
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"K");
        runnerParams->AppendExpectedString(L"Kangaroo");

        runnerParams->SetNumberOfItems(NumberOfItems::Twenty);
        runnerParams->SetStartIndex(ConvertNumberOfItemsEnumToInt(ComboBox::NumberOfItems::Twenty) - 1);
        runnerParams->SetShouldOpenDropDown(true);
        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::CanHitFirstResultLoopingClosedShort()
    {
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"K");
        runnerParams->AppendExpectedString(L"Kangaroo");

        runnerParams->SetNumberOfItems(NumberOfItems::Twenty);
        runnerParams->SetStartIndex(ConvertNumberOfItemsEnumToInt(ComboBox::NumberOfItems::Twenty) - 1);
        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::CanHitFirstResultLoopingOpenedLong()
    {
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"K");
        runnerParams->AppendExpectedString(L"Kangaroo");

        runnerParams->SetNumberOfItems(NumberOfItems::TwoHundred);
        runnerParams->SetStartIndex(ConvertNumberOfItemsEnumToInt(ComboBox::NumberOfItems::TwoHundred) - 1);
        runnerParams->SetShouldOpenDropDown(true);
        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::CanHitFirstResultLoopingClosedLong()
    {
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"K");
        runnerParams->AppendExpectedString(L"Kangaroo");

        runnerParams->SetNumberOfItems(NumberOfItems::TwoHundred);
        runnerParams->SetStartIndex(ConvertNumberOfItemsEnumToInt(ComboBox::NumberOfItems::TwoHundred) - 1);
        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::CanHitFirstResultLoopingStackPanelItemsPanel()
    {
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"K");
        runnerParams->AppendExpectedString(L"Kangaroo");

        runnerParams->SetNumberOfItems(NumberOfItems::TwoHundred);
        runnerParams->SetStartIndex(ConvertNumberOfItemsEnumToInt(ComboBox::NumberOfItems::TwoHundred) - 1);
        runnerParams->SetShouldOpenDropDown(true);
        runnerParams->SetSetupType(ComboBoxSetupType::StackPanelItemsPanel);
        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::CanHitFirstResultThenHitSecondResultSequentiallyAfterOpenedLong()
    {
        KeyboardInjectionIgnoreEventWaitOverride keyboardEventsOverride;

        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"a");
        runnerParams->AppendKeySequence(L"r");
        runnerParams->AppendExpectedString(L"Aardvark");
        runnerParams->AppendExpectedString(L"Arrow crab");

        runnerParams->SetNumberOfItems(NumberOfItems::TwoHundred);
        runnerParams->SetShouldOpenDropDown(true);
        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::CanHitFirstResultThenHitSecondResultSequentiallyAfterClosedLong()
    {
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"a");
        runnerParams->AppendKeySequence(L"r");
        runnerParams->AppendExpectedString(L"Aardvark");
        runnerParams->AppendExpectedString(L"Arrow crab");

        runnerParams->SetNumberOfItems(NumberOfItems::TwoHundred);
        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::CanHitFirstResultThenHitSecondResultSequentiallyAfterOpenedShort()
    {
        KeyboardInjectionIgnoreEventWaitOverride keyboardEventsOverride;

        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"a");
        runnerParams->AppendKeySequence(L"r");
        runnerParams->AppendExpectedString(L"Aardvark");
        runnerParams->AppendExpectedString(L"Arrow crab");

        runnerParams->SetShouldOpenDropDown(true);
        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::CanHitFirstResultThenHitSecondResultSequentiallyAfterClosedShort()
    {
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"a");
        runnerParams->AppendKeySequence(L"r");
        runnerParams->AppendExpectedString(L"Aardvark");
        runnerParams->AppendExpectedString(L"Arrow crab");

        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::CanHitFirstAndSecondResultAndStayAfterThirdLetterNoResultsFoundOpened()
    {
        KeyboardInjectionIgnoreEventWaitOverride keyboardEventsOverride;

        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"a");
        runnerParams->AppendKeySequence(L"r");
        runnerParams->AppendKeySequence(L"q");
        runnerParams->AppendExpectedString(L"Aardvark");
        runnerParams->AppendExpectedString(L"Arrow crab");

        runnerParams->SetShouldOpenDropDown(true);
        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::CanHitFirstAndSecondResultAndStayAfterThirdLetterNoResultsFoundClosed()
    {
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"a");
        runnerParams->AppendKeySequence(L"r");
        runnerParams->AppendKeySequence(L"q");
        runnerParams->AppendExpectedString(L"Aardvark");
        runnerParams->AppendExpectedString(L"Arrow crab");

        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::EnsureLeadingSpaceOpensClosesComboBox()
    {
        LeadingSpaceRunner(ComboBoxSetupType::Default);
    }

    void ComboBoxTypeAheadTests::EnsureLeadingSpaceOpensClosesComboBoxInsideControlThatHandlesSpace()
    {
        LeadingSpaceRunner(ComboBoxSetupType::InsideControlThatHandlesSpace);
    }

    void ComboBoxTypeAheadTests::CanHitFirstResultLeadingSpaces()
    {
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"K");
        runnerParams->AppendExpectedString("  Kangaroo");
        runnerParams->SetItemType(ComboBoxItemType::StringWithLeadingSpaces);

        // 20, popup is closed
        runnerParams->SetNumberOfItems(NumberOfItems::Twenty);
        TypeAheadRunner(runnerParams);

        // 20, popup is open
        runnerParams->SetShouldOpenDropDown(true);
        TypeAheadRunner(runnerParams);

        // 200, popup is open
        runnerParams->SetNumberOfItems(NumberOfItems::TwoHundred);
        TypeAheadRunner(runnerParams);

        // 200, popup is closed
        runnerParams->SetShouldOpenDropDown(false);
        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::CanHitResultIncludingInteriorSpaces()
    {
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"a");
        runnerParams->AppendKeySequence(L"f");
        runnerParams->AppendKeySequence(L"r");
        runnerParams->AppendKeySequence(L"i");
        runnerParams->AppendKeySequence(L"c");
        runnerParams->AppendKeySequence(L"a");
        runnerParams->AppendKeySequence(L"n");
        runnerParams->AppendKeySequence(L" ");
        runnerParams->AppendKeySequence(L"l");

        runnerParams->AppendExpectedString(L"Aardvark");
        runnerParams->AppendExpectedString(L"African buffalo");
        runnerParams->AppendExpectedString(L"African leopard");

        runnerParams->SetNumberOfItems(NumberOfItems::TwoHundred);

        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::EnsureTypeAheadWithSpacesDoesntTriggerButtonClickOpened()
    {
        KeyboardInjectionIgnoreEventWaitOverride keyboardEventsOverride;

        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"a");
        runnerParams->AppendKeySequence(L"f");
        runnerParams->AppendKeySequence(L"r");
        runnerParams->AppendKeySequence(L"i");
        runnerParams->AppendKeySequence(L"c");
        runnerParams->AppendKeySequence(L"a");
        runnerParams->AppendKeySequence(L"n");
        runnerParams->AppendKeySequence(L" ");
        runnerParams->AppendKeySequence(L"l");

        runnerParams->AppendExpectedString(L"Aardvark");
        runnerParams->AppendExpectedString(L"African buffalo");
        runnerParams->AppendExpectedString(L"African leopard");

        runnerParams->SetNumberOfItems(NumberOfItems::TwoHundred);
        runnerParams->SetSetupType(ComboBoxSetupType::InsideControlThatHandlesSpace);

        runnerParams->SetShouldOpenDropDown(true);

        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::EnsureTypeAheadWithSpacesDoesntTriggerButtonClickClosed()
    {
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"a");
        runnerParams->AppendKeySequence(L"f");
        runnerParams->AppendKeySequence(L"r");
        runnerParams->AppendKeySequence(L"i");
        runnerParams->AppendKeySequence(L"c");
        runnerParams->AppendKeySequence(L"a");
        runnerParams->AppendKeySequence(L"n");
        runnerParams->AppendKeySequence(L" ");
        runnerParams->AppendKeySequence(L"l");

        runnerParams->AppendExpectedString(L"Aardvark");
        runnerParams->AppendExpectedString(L"African buffalo");
        runnerParams->AppendExpectedString(L"African leopard");

        runnerParams->SetNumberOfItems(NumberOfItems::TwoHundred);
        runnerParams->SetSetupType(ComboBoxSetupType::InsideControlThatHandlesSpace);

        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::CanFindTextInObjectWithNullDisplayMemberPath()
    {
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"m");
        runnerParams->AppendExpectedString(L"Matt");

        runnerParams->SetStartIndex(0);
        runnerParams->SetItemType(ComboBoxItemType::PersonObject);

        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::CanFindTextInObjectWithSimpleDisplayMemberPath()
    {
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"m");
        runnerParams->AppendExpectedString(L"Matt");

        runnerParams->SetStartIndex(0);
        runnerParams->SetItemType(ComboBoxItemType::PersonObject);

        runnerParams->AppendDisplayMemberPaths(L"FirstName");

        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::CanFindTextInObjectWithComplexDisplayMemberPath()
    {
        // Matt's pet is a Newt, so typing N should result in Matt's object returning.
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"N");
        runnerParams->AppendExpectedString(L"Matt");

        runnerParams->SetStartIndex(0);
        runnerParams->SetItemType(ComboBoxItemType::PersonObject);
        runnerParams->SetShouldOpenDropDown(true);

        runnerParams->AppendDisplayMemberPaths(L"PetAnimal.CommonName");

        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::CanFindTextInObjectAfterResettingDisplayMemberPath()
    {
        KeyboardInjectionIgnoreEventWaitOverride keyboardEventsOverride(KeyboardWaitKind::WaitForIdleBeforeAndAfter);

        // First, DisplayMemberPath is empty, so we're searching a list of names. Go from 'M' to 'Matt'.
        // Then, we set DMP to the names of the pets. Go from 'B' to 'Cleffa' since we'll match "Blue bird", which is Cleffa's pet.
        // This ensures that we can get the correct strings out of the same objects if the DisplayMemberPath changes between searches.
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"M");
        runnerParams->AppendKeySequence(L"B");
        runnerParams->AppendExpectedString(L"Matt");
        runnerParams->AppendExpectedString(L"Cleffa");

        runnerParams->SetStartIndex(0);
        runnerParams->SetItemType(ComboBoxItemType::PersonObject);
        runnerParams->SetShouldOpenDropDown(true);

        runnerParams->SetTimeBetweenKeyPressesInMs(2000);

        runnerParams->AppendDisplayMemberPaths(L"");
        runnerParams->AppendDisplayMemberPaths(L"PetAnimal.CommonName");

        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::CanFindFirstStringThenNextAfterTimeout()
    {
        // If the timeout isn't hit (ie. we end up appending to the old search string rather than creating a new one as intended),
        // then this test will fail by waiting for selectionChangedEvent - we'll effectively have searched for "aa" which will stay on Aardvark
        // rather than starting at Aardvark and going to Arrow Crab as intended.
        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->AppendKeySequence(L"a");
        runnerParams->AppendKeySequence(L"a");

        runnerParams->AppendExpectedString(L"Aardvark");
        runnerParams->AppendExpectedString(L"Arrow crab");

        runnerParams->SetShouldOpenDropDown(true);
        runnerParams->SetTimeBetweenKeyPressesInMs(2000);

        TypeAheadRunner(runnerParams);
    }

    void ComboBoxTypeAheadTests::SearchWaitsForBothHalvesOfACharacter()
    {
        TestCleanupWrapper cleanup;

        auto typeIntoNewComboBox = [](bool isEditable, bool openDropDown, const wchar_t* lastItem, int expectedIndex)
        {
            LOG_OUTPUT(L"isEditable: %d, openDropDown: %d, expectedIndex: %d", isEditable, openDropDown, expectedIndex);
            SearchedComboBox comboBox({ L"\x674E", c_otherCharacter, lastItem }, isEditable);

            if (openDropDown)
            {
                // Not with a key: no characters are received after a handled key press.
                ComboBoxHelper::OpenComboBox(comboBox.Get(), ComboBoxHelper::OpenMethod::Programmatic);
            }

            RunOnUIThread([&]()
            {
                if (openDropDown)
                {
                    auto focusedElement = xaml_input::FocusManager::GetFocusedElement(comboBox.Get()->XamlRoot);
                    VERIFY_IS_NOT_NULL(dynamic_cast<xaml_controls::ComboBoxItem^>(focusedElement), L"The drop-down must receive the characters.");
                }

                const int readCount = comboBox.Type(c_firstHalf);
                VERIFY_ARE_EQUAL(-1, comboBox.Get()->SelectedIndex, L"The first half of U+20BB7 must not select anything.");
                VERIFY_ARE_EQUAL(0, readCount, L"The first half of U+20BB7 must not start a search.");

                VERIFY_IS_GREATER_THAN(comboBox.Type(c_secondHalf), 0, L"The second half must start the search.");
                VERIFY_ARE_EQUAL(expectedIndex, comboBox.Get()->SelectedIndex, L"Only an item that starts with U+20BB7 may be selected.");
            });
            TestServices::WindowHelper->WaitForIdle();

            if (openDropDown)
            {
                ComboBoxHelper::CloseComboBox(comboBox.Get());
            }
        };

        const std::pair<bool, bool> modes[] = { { false, false }, { false, true }, { true, false } };
        for (const auto& mode : modes)
        {
            typeIntoNewComboBox(mode.first, mode.second, L"apple", -1);
            typeIntoNewComboBox(mode.first, mode.second, L"\xD842\xDFB7\x91CE", 2);
        }

        LOG_OUTPUT(L"As with any other character, a new search starts after the selected item.");
        SearchedComboBox comboBox({ L"apple", c_character, L"\xD842\xDFB7\x91CE" });
        RunOnUIThread([&]()
        {
            comboBox.Get()->SelectedIndex = 1;
            comboBox.Type(c_character);
            VERIFY_ARE_EQUAL(2, comboBox.Get()->SelectedIndex);
        });
    }

    void ComboBoxTypeAheadTests::HalfOfACharacterIsNotSearched()
    {
        TestCleanupWrapper cleanup;

        auto verifySecondHalfIsIgnored = [](SearchedComboBox& comboBox)
        {
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(0, comboBox.Type(c_secondHalf), L"A second half alone must not start a search.");
                VERIFY_ARE_EQUAL(-1, comboBox.Get()->SelectedIndex);

                comboBox.Type(L"a");
                VERIFY_ARE_EQUAL(2, comboBox.Get()->SelectedIndex, L"The next character must start a search.");
            });
        };

        // Types a first half, moves the focus away and back, and then verifies. After the timeout of the search text the
        // result would be the same without the focus change, so repeat a run that the machine has delayed.
        auto verifyAfterFocusChange = [](bool openDropDown, int selectedIndex, void (*verify)(SearchedComboBox&))
        {
            for (int attempt = 0; attempt < 5; attempt++)
            {
                SearchedComboBox comboBox({ L"\x674E", c_character, L"apple", L"avocado" });
                RunOnUIThread([&]() { comboBox.Get()->SelectedIndex = selectedIndex; });

                if (openDropDown)
                {
                    ComboBoxHelper::OpenComboBox(comboBox.Get(), ComboBoxHelper::OpenMethod::Programmatic);
                }

                const auto start = std::chrono::steady_clock::now();
                RunOnUIThread([&]()
                {
                    VERIFY_ARE_EQUAL(0, comboBox.Type(c_firstHalf), L"A first half alone must not start a search.");
                });
                comboBox.MoveFocusAwayAndBack();
                verify(comboBox);
                const bool isInTime = std::chrono::steady_clock::now() - start < std::chrono::seconds(1);
                TestServices::WindowHelper->WaitForIdle();

                bool isDropDownOpen = false;
                RunOnUIThread([&]() { isDropDownOpen = comboBox.Get()->IsDropDownOpen; });
                if (isDropDownOpen)
                {
                    ComboBoxHelper::CloseComboBox(comboBox.Get());
                }

                if (isInTime)
                {
                    return;
                }
                LOG_OUTPUT(L"The machine was too slow for this run.");
            }

            VERIFY_FAIL(L"The machine was too slow for every run.");
        };

        {
            LOG_OUTPUT(L"A second half without a first half.");
            SearchedComboBox comboBox({ L"\x674E", c_character, L"apple" });
            verifySecondHalfIsIgnored(comboBox);
        }

        {
            LOG_OUTPUT(L"A first half and then another character.");
            SearchedComboBox comboBox({ L"\x674E", c_character, L"apple" });
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(0, comboBox.Type(c_firstHalf), L"A first half alone must not start a search.");
                comboBox.Type(L"a");
                VERIFY_ARE_EQUAL(2, comboBox.Get()->SelectedIndex, L"The first half must not stay in the search text.");
            });
        }

        LOG_OUTPUT(L"The focus moves away and back between the halves.");
        verifyAfterFocusChange(false, -1, verifySecondHalfIsIgnored);

        LOG_OUTPUT(L"The focus moves from the open drop-down to another element and then to the ComboBox.");
        verifyAfterFocusChange(true, -1, verifySecondHalfIsIgnored);

        LOG_OUTPUT(L"A first half, a focus change and then another character, which starts a new search.");
        verifyAfterFocusChange(false, 2, [](SearchedComboBox& comboBox)
        {
            RunOnUIThread([&]()
            {
                comboBox.Type(L"a");
                VERIFY_ARE_EQUAL(3, comboBox.Get()->SelectedIndex, L"A new search must start after the selected item.");
            });
        });

        LOG_OUTPUT(L"A first half, a focus change and then Enter, which opens the drop-down when no search is going on.");
        verifyAfterFocusChange(false, -1, [](SearchedComboBox& comboBox)
        {
            RunOnUIThread([&]()
            {
                comboBox.PressEnter();
                VERIFY_IS_TRUE(comboBox.Get()->IsDropDownOpen);
            });
        });

        {
            LOG_OUTPUT(L"The search text times out between the halves.");
            SearchedComboBox comboBox({ L"\x674E", c_character, L"apple" });
            RunOnUIThread([&]() { comboBox.Type(c_firstHalf); });
            Sleep(1200);
            verifySecondHalfIsIgnored(comboBox);
        }
    }

    void ComboBoxTypeAheadTests::FirstHalfOfACharacterKeepsTheSearchText()
    {
        TestCleanupWrapper cleanup;

        // The search text times out one second after the last input. The second half comes later than that after the 'a',
        // but not after the first half. The search uses the real clock, so repeat a run that the machine has delayed.
        const auto timeout = std::chrono::seconds(1);
        const wchar_t* const inputs[] = { L"a", c_firstHalf, c_secondHalf };

        for (int attempt = 0; attempt < 5; attempt++)
        {
            SearchedComboBox comboBox({ L"a", L"b", L"a\xD842\xDFB7" });
            std::chrono::steady_clock::time_point before[3];
            std::chrono::steady_clock::time_point after[3];
            int selectedIndex = -1;

            for (int i = 0; i < 3; i++)
            {
                if (i > 0)
                {
                    Sleep(600);
                }

                RunOnUIThread([&]()
                {
                    before[i] = std::chrono::steady_clock::now();
                    comboBox.Type(inputs[i]);
                    after[i] = std::chrono::steady_clock::now();
                    selectedIndex = comboBox.Get()->SelectedIndex;
                });
            }

            if (after[1] - before[0] < timeout && before[2] - after[0] > timeout && after[2] - before[1] < timeout)
            {
                VERIFY_ARE_EQUAL(2, selectedIndex, L"The 'a' must still be in the search text.");
                return;
            }
            LOG_OUTPUT(L"The machine was too slow for this run.");
        }

        VERIFY_FAIL(L"The machine was too slow for every run.");
    }

    void ComboBoxTypeAheadTests::SearchTextLimitDoesNotSplitACharacter()
    {
        TestCleanupWrapper cleanup;

        // The search text holds at most 257 UTF-16 units.
        auto typeAfterPrefix = [](size_t prefixLength, int expectedIndex)
        {
            const std::wstring prefix(prefixLength, L'a');
            SearchedComboBox comboBox({ prefix + L"b", prefix + c_character });

            RunOnUIThread([&]()
            {
                comboBox.Type(prefix);
                VERIFY_ARE_EQUAL(0, comboBox.Get()->SelectedIndex);

                VERIFY_ARE_EQUAL(0, comboBox.Type(c_firstHalf), L"The first half must not start a search.");
                comboBox.Type(c_secondHalf);
                VERIFY_ARE_EQUAL(expectedIndex, comboBox.Get()->SelectedIndex);
            });
        };

        LOG_OUTPUT(L"Both halves fit.");
        typeAfterPrefix(255, 1);

        LOG_OUTPUT(L"Only one half would fit, so neither is added.");
        typeAfterPrefix(256, 0);
    }
    // -- Runners --
    // This runner ensures that programatically setting the selected index on a ComboBox does the
    // correct thing, even if the selected index is outside of the currently realized items, and regardless
    // of if the box is opened or closed. Note that this is not explicitly testing TypeAhead, but rather the underlying
    // framework upon which typeahead is built.
    void ComboBoxTypeAheadTests::CanChangeSelectionRunner(TypeAheadRunnerParameters* runnerParams, int endingIndex)
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = SetupTypeAheadComboBoxTest(runnerParams);

        RunOnUIThread([&]()
        {
            comboBox->SelectedIndex = 0;
        });
        TestServices::WindowHelper->WaitForIdle();

        if (runnerParams->GetShouldOpenDropDown())
        {
            LOG_OUTPUT(L"Open the ComboBox.");
            ComboBoxHelper::OpenComboBox(comboBox, ComboBoxHelper::OpenMethod::Keyboard);
        }

        RunOnUIThread([&]()
        {
            comboBox->SelectedIndex = endingIndex;

            auto selectedValue = comboBox->SelectedValue;
            VERIFY_IS_NOT_NULL(selectedValue);

            VerifySelectedValueMatchesExpectedString(selectedValue, runnerParams->GetExpectedStrings()->GetAt(0));
        });
        TestServices::WindowHelper->WaitForIdle();

        if (runnerParams->GetShouldOpenDropDown())
        {
            LOG_OUTPUT(L"Close the ComboBox.");
            ComboBoxHelper::CloseComboBox(comboBox);
        }
    }

    // This runner ensures that the TypeAhead scenario works in a number of different configurations.
    // First, the runner sets up the ComboBox, and opens it (or not).
    // Then, the runner presses some keys on the keyboard to simulate a user attempting to TypeAhead.
    // Since TypeAhead changes the SelectedIndex of the ComboBox, we listen for SelectionChange events and
    //   we verify that the pressed keys produce the expected selection string.
    // This method utilizes a TypeAheadRunnerParameters object to inform the setup and execution of the test.
    // It has a number of settable knobs:
    // - NumberOfItems : an enum that specifies the number of items in the ComboBox (see note at def of NumberOfItems)
    // - KeySequences : a vector of strings representing the keys to be pressed.
    // - ExpectedStrings : a vector of strings representing the expected values that the search should produce.
    //      We expect a SelectionChanged event to be fired for every string in this Vector.
    //      If ExpectedStrings is null, then we didn't expect a key sequence to produce a string, so no SelectionChanged
    //      events should be raised in this scenario.
    // - StartIndex : The initially set SelectedIndex value. Defaults to -1.
    // - ShouldOpenDropDown : Determines if the DropDown should be opened/closed. Flexes the character routing from the popup
    // - ComboBoxSetupType : An enum that specifies parameters about the ComboBox. (See note at def of ComboBoxSetupType)
    // - ComboBoxItemType : An enum that specifies the parameters about the ComboBox Items. (See note at def of ComboBoxItemType)
    // - DisplayMemberPaths : A vector of DisplayMemberPath strings. The first string will be used in initial setup, and
    //      secondary DMPs will be set after every character press. This tests the corner case of DMP changing between searches.
    // - TimeBetweenKeyPressesInMs : Informs a timeout between character presses, in ms. Can be used to reset the search string.
    void ComboBoxTypeAheadTests::TypeAheadRunner(TypeAheadRunnerParameters* runnerParams)
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = SetupTypeAheadComboBoxTest(runnerParams);
        bool errorOccurred = false;

        if (runnerParams->GetSetupType() == ComboBoxSetupType::InsideControlThatHandlesSpace)
        {
            xaml_controls::Button^ button;
            RunOnUIThread([&]()
            {
                button = safe_cast<xaml_controls::Button^>(comboBox->Parent);
                THROW_IF_NULL(button);
            });

            auto clickRegistration = CreateSafeEventRegistration(xaml_controls::Button, Click);
            clickRegistration.Attach(button,
                [&](){
                    // If the button ever gets the click, we should fail the test.
                    VERIFY_FAIL(L"The button should never have been clicked via Spacebar.");
                });
        }

        if (runnerParams->GetStartIndex() >= 0)
        {
            RunOnUIThread([&]()
            {
                comboBox->SelectedIndex = runnerParams->GetStartIndex();
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        UINT selectionChangedCounter = 0;
        auto selectionChangedCorrectNumberOfTimesEvent = std::make_shared<Event>();
        auto selectionChangedRegistration = CreateSafeEventRegistration(xaml_controls::ComboBox, SelectionChanged);
        selectionChangedRegistration.Attach(comboBox,
        [&]()
        {
            try
            {
                if (runnerParams->GetExpectedStrings()->Size == 0)
                {
                    // We didn't expect to get a selection changed if expectedStrings is null.
                    VERIFY_FAIL(L"SelectionChanged was fired, which we didn't expect.");
                }

                if (selectionChangedCounter >= runnerParams->GetExpectedStrings()->Size)
                {
                    // If we get more selection changes than we expect, fail the test.
                    VERIFY_FAIL(L"SelectionChanged fired more times than we expected.");
                }

                Platform::Object^ selectedValue = comboBox->SelectedValue;
                VERIFY_IS_NOT_NULL(selectedValue);

                VerifySelectedValueMatchesExpectedString(selectedValue, runnerParams->GetExpectedStrings()->GetAt(selectionChangedCounter));

                selectionChangedCounter++;

                if (selectionChangedCounter == runnerParams->GetExpectedStrings()->Size)
                {
                    selectionChangedCorrectNumberOfTimesEvent->Set();
                }
            }
            catch (...)
            {
                // Catching exceptions to prevent unhandled exception in an event handler which is reported as a Watson crash.
                errorOccurred = true;
            }
        });

        RunOnUIThread([&]()
        {
            comboBox->Focus(xaml::FocusState::Programmatic);
        });
        TestServices::WindowHelper->WaitForIdle();

        if (runnerParams->GetShouldOpenDropDown())
        {
            LOG_OUTPUT(L"Open the ComboBox.");
            ComboBoxHelper::OpenComboBox(comboBox, ComboBoxHelper::OpenMethod::Keyboard);
        }

        bool shouldUpdateDisplayMemberPath = runnerParams->GetDisplayMemberPaths()->Size > 1;

        for (UINT i = 0; i < runnerParams->GetKeySequences()->Size && !errorOccurred; i++)
        {
            LOG_OUTPUT(L"ComboBox: Injecting key sequence");
            LOG_OUTPUT(L"%s", runnerParams->GetKeySequences()->GetAt(i)->Data());

            TestServices::KeyboardHelper->PressKeySequence(runnerParams->GetKeySequences()->GetAt(i));

            Sleep(runnerParams->GetTimeBetweenKeyPressesInMs());

            // The first DMP was set in the original setup. After each keypress, update the DMP.
            // Only update the DMP if there are more to update.
            if (shouldUpdateDisplayMemberPath && runnerParams->GetDisplayMemberPaths()->Size > i + 1)
            {
                RunOnUIThread([&]()
                {
                    comboBox->DisplayMemberPath = runnerParams->GetDisplayMemberPaths()->GetAt(i + 1);
                });
            }
        }

        VERIFY_IS_FALSE(errorOccurred, L"Checking if an error occurred in the SelectionChanged event handler.");

        if (runnerParams->GetExpectedStrings()->Size != 0)
        {
            LOG_OUTPUT(L"Waiting for selectionChanged event.");
            selectionChangedCorrectNumberOfTimesEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
        }
        else
        {
            // If expectedStrings == nullptr, then our startIndex should not have changed.
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(runnerParams->GetStartIndex(), comboBox->SelectedIndex);
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        if (runnerParams->GetShouldOpenDropDown())
        {
            // Close the comboBox programatically (instead of space) for two reasons:
            // 1) Don't want to change selection.
            // 2) Keyboard->Accept = Space, which will be appended to the search string in typing mode and not close the box.

            LOG_OUTPUT(L"Open the ComboBox.");
            ComboBoxHelper::CloseComboBox(comboBox);
        }
    }

    // Since we're potentially affecting the way we handle the space bar, this runner ensures that just pressing space will open and close the ComboBox
    // (even when it is in a control that would otherwise eat it). As with the SelectionChanged tests, this runner is a "make sure that the baseline works" runner.
    // If this behavior was broken and text search was incorrectly eating spaces, then our Opening event would time out.
    void ComboBoxTypeAheadTests::LeadingSpaceRunner(ComboBoxSetupType setupType)
    {
        TestCleanupWrapper cleanup;

        auto runnerParams = new TypeAheadRunnerParameters();
        runnerParams->SetNumberOfItems(NumberOfItems::TwoHundred);
        runnerParams->SetSetupType(setupType);

        xaml_controls::ComboBox^ comboBox = SetupTypeAheadComboBoxTest(runnerParams);

        RunOnUIThread([&]()
        {
            comboBox->SelectedIndex = 0;
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Open the ComboBox with space");
        ComboBoxHelper::OpenComboBox(comboBox, ComboBoxHelper::OpenMethod::Keyboard);

        LOG_OUTPUT(L"Close the ComboBox.");
        ComboBoxHelper::CloseComboBox(comboBox);
    }

    // -- Setup Methods --
    xaml_controls::ComboBox^ ComboBoxTypeAheadTests::SetupTypeAheadComboBoxTest(TypeAheadRunnerParameters* runnerParams)
    {
        xaml_controls::ComboBox^ comboBox = nullptr;
        xaml_controls::Control^ subtree = nullptr;

        RunOnUIThread([&]()
        {
            switch(runnerParams->GetSetupType())
            {
                case ComboBox::ComboBoxSetupType::StackPanelItemsPanel:
                {
                    subtree = comboBox = CreateStackPanelComboBox();
                    break;
                }
                case ComboBox::ComboBoxSetupType::InsideControlThatHandlesSpace:
                {
                    auto button = CreateComboBoxInsideControlThatHandlesSpace();
                    comboBox = dynamic_cast<xaml_controls::ComboBox^>(button->FindName(L"comboBox"));

                    subtree = button;
                    break;
                }
                case ComboBox::ComboBoxSetupType::TextSearchIsDisabled:
                {
                    subtree = comboBox = ref new xaml_controls::ComboBox();
                    comboBox->IsTextSearchEnabled = false;
                    break;
                }
                case ComboBox::ComboBoxSetupType::Default:
                default:
                {
                    subtree = comboBox = ref new xaml_controls::ComboBox();
                    break;
                }
            }
        });

        // We can't do this work on the UI Thread because we can't await for the file to be loaded on the UI thread.
        Platform::Object^ comboBoxItems = nullptr;
        switch (runnerParams->GetItemType())
        {
            case ComboBoxItemType::String:
            {
                comboBoxItems = GetListOfAnimalStrings(runnerParams->GetNumberOfItems());
                break;
            }
            case ComboBoxItemType::StringWithLeadingSpaces:
            {
                comboBoxItems = GetListOfAnimalStrings(runnerParams->GetNumberOfItems(), L"  ");
                break;
            }
            case ComboBoxItemType::ComboBoxItem:
            {
                AddComboBoxItems(comboBox, runnerParams->GetNumberOfItems());
                break;
            }
            case ComboBoxItemType::PersonObject:
            {
                comboBoxItems = GetListOfPersonObjects();
                break;
            }
            default:
            {
                comboBoxItems = ref new Platform::Collections::Vector<Platform::String^>();
                break;
            }
        }

        RunOnUIThread([&]()
        {
            auto rootPanel = ref new xaml_controls::Grid();

            comboBox->ItemsSource = comboBoxItems;

            if (runnerParams->GetDisplayMemberPaths()->Size > 0)
            {
                comboBox->DisplayMemberPath = runnerParams->GetDisplayMemberPaths()->GetAt(0);
            }

            rootPanel->Children->Append(subtree);
            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        return comboBox;
    }

    void ComboBoxTypeAheadTests::AddComboBoxItems(xaml_controls::ComboBox^ comboBox, ComboBox::NumberOfItems numberOfItems)
    {
        Platform::Collections::Vector<Platform::String^>^ animalList = GetListOfAnimalStrings(numberOfItems);

        RunOnUIThread([&]()
        {
            for (UINT i = 0; i < animalList->Size; i++)
            {
                xaml_controls::TextBlock^ itemTextBlock = ref new xaml_controls::TextBlock();
                itemTextBlock->Text = animalList->GetAt(i);

                xaml_controls::ComboBoxItem^ comboItem = ref new xaml_controls::ComboBoxItem();
                comboItem->Content = itemTextBlock;

                comboBox->Items->Append(comboItem);
            }
        });
    }

    Platform::Collections::Vector<Platform::String^>^ ComboBoxTypeAheadTests::GetListOfAnimalStrings(ComboBox::NumberOfItems numberOfItems, Platform::String^ prefix)
    {
        Platform::String^ fileName = L"TypeAheadAnimals" + ConvertNumberOfItemsEnumToInt(numberOfItems) + L".txt";

        auto animalList = ReadLinesFromFile(GetPackageFolder() + L"resources\\native\\controls\\ComboBox\\" + fileName);

        auto itemList = ref new Platform::Collections::Vector<Platform::String^>();

        for (UINT i = 0; i < animalList->Size; i++)
        {
            itemList->Append(Platform::String::Concat(prefix, animalList->GetAt(i)));
        }

        LOG_OUTPUT(L"Number of items: %d", itemList->Size);
        return itemList;
    }

    Platform::Collections::Vector<PetOwnerObject^>^ ComboBoxTypeAheadTests::GetListOfPersonObjects()
    {
        auto personList = ref new Platform::Collections::Vector<PetOwnerObject^>();

        // There are 20 people objects, to match up with our 20 animal objects. Each person gets an animal as a pet.
        Platform::String^ fileName = L"TypeAheadPeople20.txt";
        auto namesList = ReadLinesFromFile(GetPackageFolder() + L"resources\\native\\controls\\ComboBox\\" + fileName);

        VERIFY_ARE_EQUAL(namesList->Size, ConvertNumberOfItemsEnumToInt(ComboBox::NumberOfItems::Twenty));

        auto animalList = GetListOfAnimalStrings(ComboBox::NumberOfItems::Twenty);
        for (UINT i = 0; i < namesList->Size; i++)
        {
            personList->Append(ref new PetOwnerObject(namesList->GetAt(i)));
            personList->GetAt(i)->SetPetAnimal(animalList->GetAt(i));
        }

        return personList;
    }

    xaml_controls::ComboBox^ ComboBoxTypeAheadTests::CreateStackPanelComboBox()
    {
        auto comboBox = dynamic_cast<xaml_controls::ComboBox^> (xaml_markup::XamlReader::Load(
            L"<ComboBox xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' >"
            L"    <ComboBox.ItemsPanel> "
            L"        <ItemsPanelTemplate> "
            L"            <StackPanel /> "
            L"        </ItemsPanelTemplate> "
            L"    </ComboBox.ItemsPanel> "
            L"</ComboBox>"
            ));

        return comboBox;
    }

    xaml_controls::Button^ ComboBoxTypeAheadTests::CreateComboBoxInsideControlThatHandlesSpace()
    {
        auto button = dynamic_cast<xaml_controls::Button^> (xaml_markup::XamlReader::Load(
            L"<Button x:Name='parentButton' VerticalAlignment='Top' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' >"
            L"  <Button.Content>"
            L"    <ComboBox x:Name='comboBox' />"
            L"  </Button.Content>"
            L"</Button>"));

        return button;
    }

    // -- Verification helpers --
    void ComboBoxTypeAheadTests::VerifySelectedValueMatchesExpectedString(Platform::Object^ selectedValue, Platform::String^ expectedString)
    {
        LOG_OUTPUT(L"VerifySelectedValueMatchesExpectedString - expectedString: %s", expectedString->Data());

        Platform::String^ selectedValueString;
        if (dynamic_cast<Platform::String^>(selectedValue) != nullptr)
        {
            selectedValueString = dynamic_cast<Platform::String^>(selectedValue);
            LOG_OUTPUT(L"String^ case - selectedValueString: %s", selectedValueString->Data());
        }
        else if (dynamic_cast<PetOwnerObject^>(selectedValue) != nullptr)
        {
            selectedValueString = dynamic_cast<PetOwnerObject^>(selectedValue)->ToString();
            LOG_OUTPUT(L"PetOwnerObject^ case - selectedValueString: %s", selectedValueString->Data());
        }
        else if (dynamic_cast<PetObject^>(selectedValue) != nullptr)
        {
            selectedValueString = dynamic_cast<PetObject^>(selectedValue)->ToString();
            LOG_OUTPUT(L"PetObject^ case - selectedValueString: %s", selectedValueString->Data());
        }
        else if (dynamic_cast<xaml_controls::ComboBoxItem^>(selectedValue) != nullptr)
        {
            // Assumes our ComboBoxItem just has a plain old TextBlock (default case).
            auto comboBoxItem = dynamic_cast<xaml_controls::ComboBoxItem^>(selectedValue);
            auto comboBoxTextBlock = safe_cast<xaml_controls::TextBlock^>(comboBoxItem->Content);
            selectedValueString = comboBoxTextBlock->Text;
            LOG_OUTPUT(L"ComboBoxItem^ case - selectedValueString: %s", selectedValueString->Data());
        }
        else
        {
            VERIFY_FAIL(L"The selectedItem is of an unexpected type.");
        }

        // Long term, flat string comparison isn't the way to go here, since our matching logic doesn't use literal ARE_EQUAL.
        // TODO [6750500]: Write test for inexact text matching (special character cases)
        VERIFY_ARE_EQUAL(expectedString, selectedValueString);
    }

    UINT ComboBoxTypeAheadTests::ConvertNumberOfItemsEnumToInt(ComboBox::NumberOfItems numberOfItemsEnum)
    {
        return static_cast<UINT>(numberOfItemsEnum);
    }

    void ComboBoxTypeAheadTests::VerifyTextSearchTimeoutAndFirstLetterCyclingPropertyDefaultsValidationAndClearValue()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ComboBox^ comboBox = nullptr;

        RunOnUIThread([&]()
        {
            comboBox = ref new xaml_controls::ComboBox();
            comboBox->Items->Append(L"Apple");
            comboBox->Items->Append(L"Apricot");
            comboBox->Items->Append(L"Avocado");
            comboBox->Items->Append(L"Banana");

            // Verify defaults via typed getters and DependencyObject::GetValue
            VERIFY_ARE_EQUAL(1000, comboBox->TextSearchTimeout);
            VERIFY_ARE_EQUAL(1000, safe_cast<int>(comboBox->GetValue(xaml_controls::ComboBox::TextSearchTimeoutProperty)));
            VERIFY_IS_FALSE(comboBox->IsFirstLetterCyclingEnabled);
            VERIFY_IS_FALSE(safe_cast<bool>(comboBox->GetValue(xaml_controls::ComboBox::IsFirstLetterCyclingEnabledProperty)));

            // Valid updates via typed setters
            comboBox->TextSearchTimeout = 250;
            comboBox->IsFirstLetterCyclingEnabled = true;
            VERIFY_ARE_EQUAL(250, comboBox->TextSearchTimeout);
            VERIFY_IS_TRUE(comboBox->IsFirstLetterCyclingEnabled);

            // Invalid typed setter values (0 and negative) must throw InvalidArgumentException and preserve previous value
            VERIFY_THROWS_WINRT(comboBox->TextSearchTimeout = 0, Platform::InvalidArgumentException^);
            VERIFY_ARE_EQUAL(250, comboBox->TextSearchTimeout);
            VERIFY_THROWS_WINRT(comboBox->TextSearchTimeout = -100, Platform::InvalidArgumentException^);
            VERIFY_ARE_EQUAL(250, comboBox->TextSearchTimeout);

            // Invalid boxed DependencyObject::SetValue inputs (0 and negative) must also be rejected
            VERIFY_THROWS_WINRT(
                comboBox->SetValue(xaml_controls::ComboBox::TextSearchTimeoutProperty, wf::PropertyValue::CreateInt32(0)),
                Platform::InvalidArgumentException^);
            VERIFY_ARE_EQUAL(250, comboBox->TextSearchTimeout);
            VERIFY_THROWS_WINRT(
                comboBox->SetValue(xaml_controls::ComboBox::TextSearchTimeoutProperty, wf::PropertyValue::CreateInt32(-50)),
                Platform::InvalidArgumentException^);
            VERIFY_ARE_EQUAL(250, comboBox->TextSearchTimeout);

            // Valid boxed SetValue works
            comboBox->SetValue(xaml_controls::ComboBox::TextSearchTimeoutProperty, wf::PropertyValue::CreateInt32(400));
            VERIFY_ARE_EQUAL(400, comboBox->TextSearchTimeout);

            // ClearValue restores defaults (1000ms and false)
            comboBox->ClearValue(xaml_controls::ComboBox::TextSearchTimeoutProperty);
            comboBox->ClearValue(xaml_controls::ComboBox::IsFirstLetterCyclingEnabledProperty);
            VERIFY_ARE_EQUAL(1000, comboBox->TextSearchTimeout);
            VERIFY_IS_FALSE(comboBox->IsFirstLetterCyclingEnabled);

            TestServices::WindowHelper->WindowContent = comboBox;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            comboBox->Focus(xaml::FocusState::Programmatic);
        });
        TestServices::WindowHelper->WaitForIdle();

        // With default IsFirstLetterCyclingEnabled == false, repeated 'a' accumulates "aa" and does not cycle to Apricot
        TestServices::KeyboardHelper->PressKeySequence(L"a");
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(0, comboBox->SelectedIndex);
        });

        TestServices::KeyboardHelper->PressKeySequence(L"a");
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(0, comboBox->SelectedIndex);
        });
    }

    void ComboBoxTypeAheadTests::VerifyCustomShortTextSearchTimeoutResetsSearchBuffer()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ComboBox^ comboBox = nullptr;

        RunOnUIThread([&]()
        {
            comboBox = ref new xaml_controls::ComboBox();
            comboBox->TextSearchTimeout = 150;
            comboBox->Items->Append(L"Apple");
            comboBox->Items->Append(L"Apricot");
            comboBox->Items->Append(L"Avocado");
            comboBox->Items->Append(L"Banana");
            TestServices::WindowHelper->WindowContent = comboBox;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            comboBox->Focus(xaml::FocusState::Programmatic);
        });
        TestServices::WindowHelper->WaitForIdle();

        TestServices::KeyboardHelper->PressKeySequence(L"a");
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(0, comboBox->SelectedIndex);
        });

        // Wait longer than 150ms custom timeout, but well below the 1000ms default timeout
        Sleep(350);

        TestServices::KeyboardHelper->PressKeySequence(L"a");
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, comboBox->SelectedIndex);
        });
    }

    void ComboBoxTypeAheadTests::VerifyFirstLetterCyclingCyclesAndWrapsAround()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ComboBox^ comboBox = nullptr;

        RunOnUIThread([&]()
        {
            comboBox = ref new xaml_controls::ComboBox();
            comboBox->IsFirstLetterCyclingEnabled = true;
            comboBox->TextSearchTimeout = 5000;
            comboBox->Items->Append(L"Apple");
            comboBox->Items->Append(L"Apricot");
            comboBox->Items->Append(L"Avocado");
            comboBox->Items->Append(L"Banana");
            TestServices::WindowHelper->WindowContent = comboBox;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            comboBox->Focus(xaml::FocusState::Programmatic);
        });
        TestServices::WindowHelper->WaitForIdle();

        // First 'a' -> Apple (0)
        TestServices::KeyboardHelper->PressKeySequence(L"a");
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(0, comboBox->SelectedIndex); });

        // Second 'A' (uppercase, case-insensitive) -> Apricot (1)
        TestServices::KeyboardHelper->PressKeySequence(L"A");
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(1, comboBox->SelectedIndex); });

        // Third 'a' -> Avocado (2)
        TestServices::KeyboardHelper->PressKeySequence(L"a");
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(2, comboBox->SelectedIndex); });

        // Fourth 'a' -> wraps around to Apple (0)
        TestServices::KeyboardHelper->PressKeySequence(L"a");
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(0, comboBox->SelectedIndex); });

        // Also verify cycling when dropdown is open (open programmatically since Space is consumed during active TextSearch)
        ComboBoxHelper::OpenComboBox(comboBox, ComboBoxHelper::OpenMethod::Programmatic);
        TestServices::KeyboardHelper->PressKeySequence(L"a");
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(1, comboBox->SelectedIndex); });

        TestServices::KeyboardHelper->PressKeySequence(L"a");
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(2, comboBox->SelectedIndex); });

        ComboBoxHelper::CloseComboBox(comboBox);
    }

    void ComboBoxTypeAheadTests::VerifyFirstLetterCyclingPreservesMixedLetterPrefixSearch()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ComboBox^ comboBox = nullptr;

        RunOnUIThread([&]()
        {
            comboBox = ref new xaml_controls::ComboBox();
            comboBox->IsFirstLetterCyclingEnabled = true;
            comboBox->TextSearchTimeout = 5000;
            comboBox->Items->Append(L"Apple");
            comboBox->Items->Append(L"Apricot");
            comboBox->Items->Append(L"Avocado");
            comboBox->Items->Append(L"Banana");
            TestServices::WindowHelper->WindowContent = comboBox;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            comboBox->Focus(xaml::FocusState::Programmatic);
        });
        TestServices::WindowHelper->WaitForIdle();

        // Mixed-letter prefix search: 'a', 'p', 'r' -> Apricot (1)
        TestServices::KeyboardHelper->PressKeySequence(L"a");
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(0, comboBox->SelectedIndex); });

        TestServices::KeyboardHelper->PressKeySequence(L"p");
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(0, comboBox->SelectedIndex); });

        TestServices::KeyboardHelper->PressKeySequence(L"r");
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(1, comboBox->SelectedIndex); });

        // Verify doubled non-first letter ('a', 'p', 'p') still matches Apple (0) on a fresh ComboBox
        RunOnUIThread([&]()
        {
            comboBox = ref new xaml_controls::ComboBox();
            comboBox->IsFirstLetterCyclingEnabled = true;
            comboBox->TextSearchTimeout = 5000;
            comboBox->Items->Append(L"Apple");
            comboBox->Items->Append(L"Apricot");
            comboBox->Items->Append(L"Avocado");
            comboBox->Items->Append(L"Banana");
            TestServices::WindowHelper->WindowContent = comboBox;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            comboBox->Focus(xaml::FocusState::Programmatic);
        });
        TestServices::WindowHelper->WaitForIdle();

        TestServices::KeyboardHelper->PressKeySequence(L"a");
        TestServices::KeyboardHelper->PressKeySequence(L"p");
        TestServices::KeyboardHelper->PressKeySequence(L"p");
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(0, comboBox->SelectedIndex); });

        // When IsTextSearchEnabled is false, typing does not search or cycle
        RunOnUIThread([&]()
        {
            comboBox->IsTextSearchEnabled = false;
        });
        TestServices::KeyboardHelper->PressKeySequence(L"b");
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(0, comboBox->SelectedIndex); });
    }

    void ComboBoxTypeAheadTests::VerifyFirstLetterCyclingEdgeCases()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ComboBox^ comboBox = nullptr;

        // 1. Single-match list
        RunOnUIThread([&]()
        {
            comboBox = ref new xaml_controls::ComboBox();
            comboBox->IsFirstLetterCyclingEnabled = true;
            comboBox->TextSearchTimeout = 5000;
            comboBox->Items->Append(L"Apple");
            comboBox->Items->Append(L"Banana");
            TestServices::WindowHelper->WindowContent = comboBox;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]() { comboBox->Focus(xaml::FocusState::Programmatic); });
        TestServices::WindowHelper->WaitForIdle();

        TestServices::KeyboardHelper->PressKeySequence(L"a");
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(0, comboBox->SelectedIndex); });

        TestServices::KeyboardHelper->PressKeySequence(L"a");
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(0, comboBox->SelectedIndex); });

        // 2. Empty list
        RunOnUIThread([&]()
        {
            comboBox->Items->Clear();
        });
        TestServices::WindowHelper->WaitForIdle();

        TestServices::KeyboardHelper->PressKeySequence(L"a");
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(-1, comboBox->SelectedIndex); });

        // 3. DisplayMemberPath with custom objects
        RunOnUIThread([&]()
        {
            auto people = ref new Platform::Collections::Vector<PetOwnerObject^>();
            people->Append(ref new PetOwnerObject(L"Alice"));
            people->Append(ref new PetOwnerObject(L"Adam"));
            people->Append(ref new PetOwnerObject(L"Bob"));
            comboBox->DisplayMemberPath = L"FirstName";
            comboBox->ItemsSource = people;
        });
        TestServices::WindowHelper->WaitForIdle();

        TestServices::KeyboardHelper->PressKeySequence(L"a");
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(0, comboBox->SelectedIndex); });

        TestServices::KeyboardHelper->PressKeySequence(L"a");
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(1, comboBox->SelectedIndex); });

        TestServices::KeyboardHelper->PressKeySequence(L"a");
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(0, comboBox->SelectedIndex); });
    }

} } } } } }
