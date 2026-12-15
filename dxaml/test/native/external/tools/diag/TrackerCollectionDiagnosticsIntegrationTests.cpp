// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"

#include "TrackerCollectionDiagnosticsIntegrationTests.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <vector>

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Tools {
    namespace XamlDiagnostics {

        bool TrackerCollectionDiagnosticsIntegrationTests::ClassSetup()
        {
            CommonTestSetupHelper::CommonTestClassSetup();
            return true;
        }

        bool TrackerCollectionDiagnosticsIntegrationTests::ClassCleanup()
        {
            return true;
        }

        bool TrackerCollectionDiagnosticsIntegrationTests::TestSetup()
        {
            TestServices::WindowHelper->InitializeXaml();
            return EnsureTapLoaded();
        }

        bool TrackerCollectionDiagnosticsIntegrationTests::TestCleanup()
        {
            TestServices::WindowHelper->ShutdownXaml();
            TestServices::WindowHelper->VerifyTestCleanup();
            return true;
        }

        static bool IsSameObject(IInspectable* left, Platform::Object^ right)
        {
            if (!left || !right)
            {
                return left == nullptr && right == nullptr;
            }

            wrl::ComPtr<IUnknown> leftUnknown;
            wrl::ComPtr<IUnknown> rightUnknown;
            VERIFY_SUCCEEDED(left->QueryInterface(IID_PPV_ARGS(&leftUnknown)));
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(right)->QueryInterface(IID_PPV_ARGS(&rightUnknown)));
            return leftUnknown.Get() == rightUnknown.Get();
        }

        void TrackerCollectionDiagnosticsIntegrationTests::VisualTreeServiceEditsTrackerBackedCollection()
        {
            TestCleanupWrapper cleanup;

            wrl::ComPtr<VisualTreeServiceCallback> callback;
            auto adviseCleanup = m_connectionHelper->Advise(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <ListView x:Name='list' SelectionMode='Multiple' Width='200' Height='200'/>"
                L"</Grid>",
                callback);

            // SolidColorBrush items are DependencyObjects, so the diagnostics service reports them as instance handles
            // (string-convertible values such as Uri are reported as text instead) and they keep a stable identity.
            std::vector<Media::SolidColorBrush^> items;
            // Release the brushes on the UI thread even if a verification ends the test early.
            auto releaseItems = wil::scope_exit([&]()
            {
                try { RunOnUIThread([&]() { items.clear(); }); } catch (...) {}
            });

            auto getList = []()
            {
                auto root = safe_cast<FrameworkElement^>(TestServices::WindowHelper->WindowContent);
                return safe_cast<ListView^>(root->FindName(L"list"));
            };

            // ListView.SelectedItems is a tracker-backed collection; exposing it through Tag lets the visual tree service
            // reach it as a property value.
            RunOnUIThread([&]()
            {
                const ::Windows::UI::Color colors[] = { { 255, 255, 0, 0 }, { 255, 0, 255, 0 }, { 255, 0, 0, 255 } };
                auto list = getList();
                for (const auto& color : colors)
                {
                    auto item = ref new Media::SolidColorBrush(color);
                    items.push_back(item);
                    list->Items->Append(item);
                }
                // Select three items out of order through the public API before diagnostics first reads the collection,
                // so the diagnostics enumeration has to fetch every index.
                list->SelectedItems->Append(items[0]);
                list->SelectedItems->Append(items[2]);
                list->SelectedItems->Append(items[1]);
                list->Tag = list->SelectedItems;
            });
            TestServices::WindowHelper->WaitForIdle();

            auto listHandle = callback->GetElementByName(L"list").Handle;
            InstanceHandle selectedItemsHandle = GetProperty(listHandle, L"Microsoft.UI.Xaml.FrameworkElement.Tag");
            VERIFY_ARE_NOT_EQUAL(static_cast<InstanceHandle>(0), selectedItemsHandle);

            // Checks that both the diagnostics view and the public collection hold exactly 'expected', in order.
            auto verifyContents = [&](std::vector<int> expected)
            {
                const unsigned int expectedCount = static_cast<unsigned int>(expected.size());
                auto diagView = GetCollectionElements(selectedItemsHandle);
                VERIFY_ARE_EQUAL(expectedCount, diagView.Count);
                std::vector<wrl::ComPtr<IInspectable>> diagElements;
                for (unsigned int i = 0; i < diagView.Count && i < expectedCount; ++i)
                {
                    const auto& element = diagView.Elements.Get()[i];
                    VERIFY_ARE_EQUAL(i, element.Index);
                    VERIFY_ARE_EQUAL(element.MetadataBits & MetadataBit::IsValueHandle, MetadataBit::IsValueHandle);
                    wrl::ComPtr<IInspectable> instance;
                    VERIFY_SUCCEEDED(m_tap->GetIInspectableFromHandle(ih_cast(element.Value), &instance));
                    diagElements.push_back(instance);
                }

                RunOnUIThread([&]()
                {
                    for (size_t i = 0; i < diagElements.size(); ++i)
                    {
                        VERIFY_IS_TRUE(IsSameObject(diagElements[i].Get(), items[expected[i]]));
                    }
                    diagElements.clear();

                    auto list = getList();
                    auto selectedItems = list->SelectedItems;
                    VERIFY_ARE_EQUAL(expectedCount, selectedItems->Size);
                    for (unsigned int i = 0; i < selectedItems->Size && i < expectedCount; ++i)
                    {
                        VERIFY_IS_TRUE(IsSameObject(reinterpret_cast<IInspectable*>(selectedItems->GetAt(i)), items[expected[i]]));
                    }
                    if (expected.empty())
                    {
                        VERIFY_ARE_EQUAL(-1, list->SelectedIndex);
                        VERIFY_IS_NULL(list->SelectedItem);
                    }
                });
            };

            unsigned int count = 0;
            VERIFY_SUCCEEDED(m_tap->GetCollectionCount(selectedItemsHandle, &count));
            VERIFY_ARE_EQUAL(3u, count);
            verifyContents({ 0, 2, 1 });

            // Removing through the diagnostics API unselects exactly that item.
            VERIFY_SUCCEEDED(m_tap->RemoveChild(selectedItemsHandle, 1u));
            VERIFY_SUCCEEDED(m_tap->GetCollectionCount(selectedItemsHandle, &count));
            VERIFY_ARE_EQUAL(2u, count);
            verifyContents({ 0, 1 });

            // Appending through the diagnostics API selects the item, exactly like SelectedItems.Append.
            VERIFY_SUCCEEDED(m_tap->AddChild(selectedItemsHandle, GetInstanceHandle(items[2]), 2u));
            verifyContents({ 0, 1, 2 });

            VERIFY_SUCCEEDED(m_tap->RemoveChild(selectedItemsHandle, 0u));
            VERIFY_SUCCEEDED(m_tap->GetCollectionCount(selectedItemsHandle, &count));
            VERIFY_ARE_EQUAL(2u, count);
            verifyContents({ 1, 2 });

            VERIFY_SUCCEEDED(m_tap->ClearChildren(selectedItemsHandle));
            VERIFY_SUCCEEDED(m_tap->GetCollectionCount(selectedItemsHandle, &count));
            VERIFY_ARE_EQUAL(0u, count);
            verifyContents({});

            RunOnUIThread([&]()
            {
                getList()->Tag = nullptr;
                items.clear();
            });
            TestServices::WindowHelper->WaitForIdle();
        }
    }
} } } } }
