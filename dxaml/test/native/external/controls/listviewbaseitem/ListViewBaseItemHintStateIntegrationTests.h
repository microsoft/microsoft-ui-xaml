// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ListViewBaseItem {

    // Validates ListViewBaseItem's handling of the NoSelectionHint/NoReorderHint template states, runtime
    // BorderThickness changes and the transition context of a standalone item.
    class ListViewBaseItemHintStateIntegrationTests : public WEX::TestClass<ListViewBaseItemHintStateIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ListViewBaseItemHintStateIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(NoHintStoryboardsCompleteWithoutRaisingZIndex)
            TEST_METHOD_PROPERTY(L"Description", L"When a ListViewItem template's NoSelectionHint and NoReorderHint state storyboards run to completion, the item keeps its app-set Canvas.ZIndex (an item that was never raised for a hint is not reset or raised) and the state animations reach their end values.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RuntimeBorderThicknessAndStandaloneContentTransition)
            TEST_METHOD_PROPERTY(L"Description", L"Changing a realized ListViewItem's BorderThickness at runtime re-measures its ListViewItemPresenter chrome (item grows by the added top+bottom thickness, content moves by the added left/top thickness); for a Load trigger, a ContentThemeTransition creates storyboards for a ListViewItem outside any ItemsControl (the item reports a content-transition context) and none for a ListViewItem owned by an idle ItemsControl.")
        END_TEST_METHOD()
    };

} } } } } }
