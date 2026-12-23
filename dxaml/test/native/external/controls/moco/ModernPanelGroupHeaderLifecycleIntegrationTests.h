// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace MoCo {

    class ModernPanelGroupHeaderLifecycleIntegrationTests : public WEX::TestClass<ModernPanelGroupHeaderLifecycleIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ModernPanelGroupHeaderLifecycleIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(ScrollIntoViewEarlierGroupFromEndAlignsHeaderAtTop)
            TEST_METHOD_PROPERTY(L"Description", L"ScrollIntoView(group, Leading) for an unrealized group before the realized range puts that group's header at the viewport top.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(PendingGroupScrollIntoViewSurvivesGroupInsertAndRemove)
            TEST_METHOD_PROPERTY(L"Description", L"Groups inserted or removed while a group ScrollIntoView is pending keep the list laid out contiguously around the target; a ScrollIntoView of a group (or item) inserted in the same tick brings it into view.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(TabIntoListAfterGroupScrollIntoViewFocusesElementInView)
            TEST_METHOD_PROPERTY(L"Description", L"Tabbing into a grouped ListView after a completed group ScrollIntoView focuses one of its items or headers, inside the viewport.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ChoosingGroupHeaderContainerReusesAppAssignedHeaderPerGroup)
            TEST_METHOD_PROPERTY(L"Description", L"Headers supplied through ChoosingGroupHeaderContainer are used for their groups even when XAML suggested a different recycled header.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(EmptyGroupsWithLargeGroupPaddingFollowRequestedOffset)
            TEST_METHOD_PROPERTY(L"Description", L"A list of empty groups with large GroupPadding honors offsets inside the padding gaps, lays headers out at the group pitch and keeps the first visible header in place across a grouped reset.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RemovingEdgeItemsOfGroupsAtWindowEdgesKeepsLayoutContiguous)
            TEST_METHOD_PROPERTY(L"Description", L"Removing the first realized item (last of its group) or the first item of the last realized group keeps headers directly above their first items.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(HeaderFromGroupReturnsRealizedHeaderOfGroup)
            TEST_METHOD_PROPERTY(L"Description", L"HeaderFromGroup returns the realized header of the group (null when unrealized) before and after layout following group replacement, removal, insertion and recycling, and after a header is shown again at the same realized index for another group.")
        END_TEST_METHOD()
    };

} } } } } }
