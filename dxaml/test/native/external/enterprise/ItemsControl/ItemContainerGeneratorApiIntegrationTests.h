// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Enterprise { namespace ItemsControl {

    // Validates the public ItemContainerGenerator API (generation, position mapping, removal) of the legacy
    // generator that backs ItemsControl/ListBox items panels such as StackPanel and VirtualizingStackPanel.
    class ItemContainerGeneratorApiIntegrationTests : public WEX::TestClass<ItemContainerGeneratorApiIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ItemContainerGeneratorApiIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(GetItemContainerGeneratorForPanelReturnsOwnerGenerator)
            TEST_METHOD_PROPERTY(L"Description", L"GetItemContainerGeneratorForPanel returns the control's own generator for its items host, and rejects a null panel and a panel that is not an items host.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(GeneratorPositionMappingEdgeCases)
            TEST_METHOD_PROPERTY(L"Description", L"GeneratorPositionFromIndex/IndexFromGeneratorPosition map realized items, the -1 boundary, negative offsets and out-of-range values; generation past the end yields no container and StartAt/Stop/Remove enforce their preconditions.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(BackwardGenerationReturnsRealizedContainersInReverse)
            TEST_METHOD_PROPERTY(L"Description", L"Backward generation from the end returns the existing containers in reverse order, and with allowStartAtRealizedItem a realized start position is returned first in both directions.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(GeneratorStateFollowsItemChangesWhileGenerating)
            TEST_METHOD_PROPERTY(L"Description", L"While a generation is in progress, removing an item in an earlier block before the generator's position lets generation continue with the next item; an in-block removal detaches the removed container and a restarted generation maps correctly; after RemoveAll the next item gets a newly realized container and positions reflect the unrealized items.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(GeneratorTracksInsertAfterGeneratedItemOnVirtualizingHost)
            TEST_METHOD_PROPERTY(L"Description", L"On a virtualizing ListBox an item can be realized and removed through the generator API while an item is appended during generation, and the appended item is later realized normally.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(GenerationOverUnrealizedItemsFollowsItemChanges)
            TEST_METHOD_PROPERTY(L"Description", L"On a virtualizing ListBox, backward generation from the end or from a realized item realizes the unrealized items before it in reverse order, and an open forward generation realizes the right item at the right index after an item is removed at its position or inserted before or right after it.")
        END_TEST_METHOD()
    };

} } } } } }
