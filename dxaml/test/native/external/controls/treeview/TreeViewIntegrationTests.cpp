// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "TreeViewIntegrationTests.h"

#include <thread>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TreeView {

bool TreeViewIntegrationTests::ClassSetup()
{
    return true;
}

bool TreeViewIntegrationTests::TestSetup()
{
    return true;
}

bool TreeViewIntegrationTests::TestCleanup()
{
    return true;
}

void TreeViewIntegrationTests::RemoveAtEndRemovesLastChild()
{
    HRESULT result = S_OK;
    uint32_t sizeAfterFirstRemove = 0;
    uint32_t sizeAfterSecondRemove = 0;
    uint32_t finalSize = 0;
    bool firstRemoveKeptExpectedNodes = false;
    bool secondRemoveKeptExpectedNode = false;
    bool removedNodesWereDetached = false;

    std::thread uiThread([&]()
    {
        result = ::RoInitialize(RO_INIT_SINGLETHREADED);
        if (FAILED(result))
        {
            return;
        }

        try
        {
            auto dispatcherQueueController =
                Microsoft::UI::Dispatching::DispatcherQueueController::CreateOnCurrentThread();
            auto windowsXamlManager =
                Microsoft::UI::Xaml::Hosting::WindowsXamlManager::InitializeForCurrentThread();

            {
                auto parent = ref new xaml_controls::TreeViewNode();
                auto first = ref new xaml_controls::TreeViewNode();
                auto second = ref new xaml_controls::TreeViewNode();
                auto third = ref new xaml_controls::TreeViewNode();
                auto children = parent->Children;

                children->Append(first);
                children->Append(second);
                children->Append(third);

                children->RemoveAtEnd();
                sizeAfterFirstRemove = children->Size;
                firstRemoveKeptExpectedNodes =
                    children->GetAt(0) == first &&
                    children->GetAt(1) == second &&
                    third->Parent == nullptr &&
                    third->Depth == -1;

                children->RemoveAtEnd();
                sizeAfterSecondRemove = children->Size;
                secondRemoveKeptExpectedNode =
                    children->GetAt(0) == first &&
                    second->Parent == nullptr &&
                    second->Depth == -1;

                children->RemoveAtEnd();
                finalSize = children->Size;
                removedNodesWereDetached = first->Parent == nullptr && first->Depth == -1;
            }

            windowsXamlManager = nullptr;
            dispatcherQueueController->ShutdownQueue();
        }
        catch (Platform::Exception^ e)
        {
            result = e->HResult;
        }

        ::RoUninitialize();
    });
    uiThread.join();

    VERIFY_SUCCEEDED(result);
    VERIFY_ARE_EQUAL(2u, sizeAfterFirstRemove);
    VERIFY_IS_TRUE(firstRemoveKeptExpectedNodes);
    VERIFY_ARE_EQUAL(1u, sizeAfterSecondRemove);
    VERIFY_IS_TRUE(secondRemoveKeptExpectedNode);
    VERIFY_ARE_EQUAL(0u, finalSize);
    VERIFY_IS_TRUE(removedNodesWereDetached);
}

void TreeViewIntegrationTests::ReplaceAllGivesChildrenToNodeWithoutChildren()
{
    HRESULT result = S_OK;
    uint32_t emptyNodeSize = 0;
    bool emptyNodeGotChildren = false;
    uint32_t populatedNodeSize = 0;
    bool populatedNodeReplacedChildren = false;

    std::thread uiThread([&]()
    {
        result = ::RoInitialize(RO_INIT_SINGLETHREADED);
        if (FAILED(result))
        {
            return;
        }

        try
        {
            auto dispatcherQueueController =
                Microsoft::UI::Dispatching::DispatcherQueueController::CreateOnCurrentThread();
            auto windowsXamlManager =
                Microsoft::UI::Xaml::Hosting::WindowsXamlManager::InitializeForCurrentThread();

            {
                // An expanded node without children, as when an app fills a node the first time it is expanded.
                auto parent = ref new xaml_controls::TreeViewNode();
                auto node = ref new xaml_controls::TreeViewNode();
                parent->Children->Append(node);
                node->IsExpanded = true;
                auto first = ref new xaml_controls::TreeViewNode();
                auto second = ref new xaml_controls::TreeViewNode();
                auto values = ref new Platform::Array<xaml_controls::TreeViewNode^>(2);
                values[0] = first;
                values[1] = second;

                node->Children->ReplaceAll(values);
                emptyNodeSize = node->Children->Size;
                emptyNodeGotChildren =
                    node->Children->Size == 2 &&
                    node->Children->GetAt(0) == first &&
                    node->Children->GetAt(1) == second &&
                    first->Parent == node &&
                    second->Parent == node &&
                    node->HasChildren &&
                    node->IsExpanded;

                auto populated = ref new xaml_controls::TreeViewNode();
                auto old = ref new xaml_controls::TreeViewNode();
                populated->Children->Append(old);
                auto replacement = ref new xaml_controls::TreeViewNode();
                auto replacements = ref new Platform::Array<xaml_controls::TreeViewNode^>(1);
                replacements[0] = replacement;

                populated->Children->ReplaceAll(replacements);
                populatedNodeSize = populated->Children->Size;
                populatedNodeReplacedChildren =
                    populated->Children->Size == 1 &&
                    populated->Children->GetAt(0) == replacement &&
                    replacement->Parent == populated &&
                    old->Parent == nullptr &&
                    old->Depth == -1;
            }

            windowsXamlManager = nullptr;
            dispatcherQueueController->ShutdownQueue();
        }
        catch (Platform::Exception^ e)
        {
            result = e->HResult;
        }

        ::RoUninitialize();
    });
    uiThread.join();

    VERIFY_SUCCEEDED(result);
    VERIFY_ARE_EQUAL(2u, emptyNodeSize);
    VERIFY_IS_TRUE(emptyNodeGotChildren);
    VERIFY_ARE_EQUAL(1u, populatedNodeSize);
    VERIFY_IS_TRUE(populatedNodeReplacedChildren);
}

} } } } } }
