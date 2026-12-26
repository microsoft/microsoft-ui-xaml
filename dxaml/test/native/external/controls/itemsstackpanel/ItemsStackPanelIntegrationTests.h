// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ItemsStackPanel {

    class ItemsStackPanelIntegrationTests : public WEX::TestClass<ItemsStackPanelIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ItemsStackPanelIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")

            TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"465cba5c-d9c4-40ac-933a-f238efc26016;e7de4cca-1436-4030-80b9-56ef01aa1cae;bdc5c68b-03c1-4217-832c-4c09f99946f4")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        //
        // Platform:Any
        //
        BEGIN_TEST_METHOD(CanInstantiate)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that we can successfully create an ItemsStackPanel.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanEnterAndLeaveLiveTree)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that we can successfully add/remove an ItemsStackPanel from the live tree in an ItemsControl.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanStackItemsHorizontally)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that ItemsStackPanels can stack items in a horizontal orientation.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanStackItemsVertically)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that ItemsStackPanels can stack items in a vertical orientation.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CacheIsUpdatedDuringScrolling)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that ItemsStackPanels properly updated their cached elements during scrolling.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ContentOfFixedWidthElementIsMeasuredWithinItsWidth)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the content of an element with an explicit Width inside a horizontally scrollable ListView does not get a desired size beyond that Width.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ContentOfMaxWidthElementIsMeasuredWithinItsMaxWidth)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the content of an element with a MaxWidth inside a horizontally scrollable ListView does not get a desired size beyond that MaxWidth.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(FixedWidthElementWiderThanViewportScrollsHorizontally)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that an element with an explicit Width larger than the ListView viewport keeps its Width and can be scrolled horizontally.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ContentWiderThanViewportScrollsHorizontallyWithLargerMaxWidth)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that content wider than the ListView viewport can be scrolled horizontally when its parent has a MaxWidth that is larger than the content.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ContentOfFixedWidthElementIsMeasuredWithinItsWidthAfterContentChange)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the content of an element with an explicit Width inside a horizontally scrollable ListView still does not get a desired size beyond that Width when only the content is measured again.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ContentIsMeasuredAgainWhenMaxWidthStopsOrStartsLimitingIt)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that content which keeps getting the same available size is measured again when the MaxWidth of an ancestor stops or starts being what limits it.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ContentOfItemIsMeasuredWithinWidthOfItemsStackPanel)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the content of an item does not get a desired size beyond an explicit Width of the ItemsStackPanel of a horizontally scrollable ListView.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ContentOfFixedWidthElementKeepsItsHeightInHorizontalList)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that an element with an explicit Width inside a horizontal ListView does not limit the height of its content to the viewport.")
        END_TEST_METHOD()

        //
        // Platform:Desktop
        //

        //
        // Platform:Phone
        //

    private:
        // Puts a ListView that allows horizontal scrolling, with the given XAML as the content of its only item,
        // in the window. Returns the root panel, which can be used to find the named elements of the XAML.
        static xaml_controls::Grid^ AddHorizontallyScrollableListView(const wchar_t* itemContentXaml);

        // Puts a ListView with the given attributes and property elements, and the given XAML as the content of its
        // only item, in the window.
        static xaml_controls::Grid^ AddListView(const wchar_t* listViewAttributesXaml, const wchar_t* listViewPropertiesXaml, const wchar_t* itemContentXaml);
        static xaml_controls::ScrollViewer^ GetScrollViewer(xaml_controls::Grid^ rootPanel);

        static const int s_itemCount = 3;
        static const int s_itemCountForVirtualization = 9;

    };

} } } } } }
