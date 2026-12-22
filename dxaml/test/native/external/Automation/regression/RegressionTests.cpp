// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <collection.h>
#include <TestEvent.h>
#include <RegressionTests.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <UIAutomationHelper.h>
#include <functional>

#undef GetClassName // Conflicts with automation peer method of the same name

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Automation;
using namespace test_infra;
using namespace Tests::Native::External::Automation::Regression;

namespace RegressionMocks
{
    // ItemsControl that reports each IsItemItsOwnContainerOverride call before answering it.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class ContainerQueryItemsControl sealed : public xaml_controls::ItemsControl
    {
    internal:
        std::function<void(Platform::Object^)> ContainerQueried;

    protected:
        xaml_automation_peers::AutomationPeer^ OnCreateAutomationPeer() override
        {
            return ref new RegressionItemsControlAutomationPeer(this);
        }

        bool IsItemItsOwnContainerOverride(Platform::Object^ item) override
        {
            if (ContainerQueried)
            {
                ContainerQueried(item);
            }
            return dynamic_cast<xaml::UIElement^>(item) != nullptr;
        }
    };

    // ItemsControl peer that reports each item before it creates the item's peer.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class ItemPeerCreationAutomationPeer sealed : public xaml_automation_peers::ItemsControlAutomationPeer
    {
    public:
        ItemPeerCreationAutomationPeer(xaml_controls::ItemsControl^ owner) : ItemsControlAutomationPeer(owner) {}

    internal:
        std::function<void(Platform::Object^)> ItemPeerCreating;

    protected:
        xaml_automation_peers::ItemAutomationPeer^ OnCreateItemAutomationPeer(Platform::Object^ item) override
        {
            if (ItemPeerCreating)
            {
                ItemPeerCreating(item);
            }
            return ref new RegressionItemAutomationPeer(item, this);
        }
    };

    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class ItemPeerCreationItemsControl sealed : public xaml_controls::ItemsControl
    {
    protected:
        xaml_automation_peers::AutomationPeer^ OnCreateAutomationPeer() override
        {
            return ref new ItemPeerCreationAutomationPeer(this);
        }
    };
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace Regression {

    bool RegressionTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        RunOnUIThread([]()
        {
            auto runtime = GetModuleHandleW(L"Microsoft.UI.Xaml.dll");
            VERIFY_IS_NOT_NULL(runtime);
            std::wstring runtimePath(MAX_PATH, L'\0');
            for (;;)
            {
                auto length = GetModuleFileNameW(runtime, runtimePath.data(), static_cast<DWORD>(runtimePath.size()));
                VERIFY_IS_TRUE(length > 0);
                if (length < runtimePath.size())
                {
                    break;
                }
                runtimePath.resize(runtimePath.size() * 2);
            }
            LOG_OUTPUT(L"Runtime under test: %s", runtimePath.c_str());
        });
        return true;
    }

    bool RegressionTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool RegressionTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    //
    // Test Cases
    //
    void RegressionTests::ValidateEmptyItemInContainer()
    {
        TestCleanupWrapper cleanup;
        Platform::Collections::Vector<Platform::String^>^ itemsList;
        xaml_controls::ListView^ listView;
        Automation::AutomationClient::UIAElementInfo uiaInfo;
        uiaInfo.m_Name = L"TestList";
        uiaInfo.m_AutomationID = L"TestList";
        uiaInfo.m_cType = UIA_ListControlTypeId;

        RunOnUIThread([&]()
        {
            itemsList = ref new Platform::Collections::Vector<Platform::String^>();
            itemsList->Append(nullptr);
            listView = ref new xaml_controls::ListView();
            xaml_automation::AutomationProperties::SetName(listView, ref new Platform::String(uiaInfo.m_Name));
            listView->ItemsSource = itemsList;
            TestServices::WindowHelper->WindowContent = listView;
        });

        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            wrl::ComPtr<IUIAutomationElement> spUIAutomationElement;
            auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);
            spAutomationClientManager->GetCurrentUIAutomationElement(&spUIAutomationElement);
            VERIFY_IS_NOT_NULL(spUIAutomationElement.Get());
        });

        RunOnUIThread([&]()
        {
            xaml_automation_peers::AutomationPeer^ listviewAP = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(listView);

            listView->SelectedIndex = 0;

            VERIFY_IS_NULL(listView->SelectedItem);
            VERIFY_ARE_EQUAL(listView->SelectedIndex, 0);
        });

        TestServices::WindowHelper->WaitForIdle();

        TestServices::InputHelper->Tap(listView);
    }

    void RegressionTests::ValidateAutomationPeerSetup()
    {
        TestCleanupWrapper cleanup;
        xaml_automation_peers::ButtonAutomationPeer^ buttonAP = nullptr;
        RunOnUIThread([&]()
        {
            xaml_controls::Button^ button;
            button = ref new xaml_controls::Button();

            // This shouldn't be utilized to obtain AP directly instead use CreatePeerFromElement
            // As a lot of people already doing this, we want to add a regression test for a related
            // crash fix.
            buttonAP = ref new xaml_automation_peers::ButtonAutomationPeer(button);
        });

        RunOnUIThread([&]()
        {
            try
            {
                buttonAP->IsControlElement();
                VERIFY_IS_TRUE(false, L"UIA_E_ELEMENTNOTAVAILABLE exception was expected.");
            }
            catch (Platform::Exception^ e)
            {
                VERIFY_ARE_EQUAL(e->HResult, int(UIA_E_ELEMENTNOTAVAILABLE));
            }
        });
    }

    void RegressionTests::ValidateItemPeerStorageRetention()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ItemsControl^ control = nullptr;
        Platform::Collections::Vector<Platform::Object^>^ items = nullptr;
        xaml_automation_peers::AutomationPeer^ peer = nullptr;
        wfc::IVector<xaml_automation_peers::AutomationPeer^>^ children = nullptr;

        RunOnUIThread([&]()
        {
            // The default StackPanel items host publishes peers that only the children storage references.
            control = ref new RegressionItemsControl();
            items = ref new Platform::Collections::Vector<Platform::Object^>();
            for (int i = 0; i < 6; ++i)
            {
                items->Append(ref new Platform::String((L"item" + std::to_wstring(i)).c_str()));
            }
            control->ItemsSource = items;
            auto root = ref new xaml_controls::Grid();
            root->Children->Append(control);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(control);
            VERIFY_IS_NOT_NULL(peer);
            children = peer->GetChildren();
            VERIFY_ARE_EQUAL(6u, children->Size);

            // Rebuilding unchanged children keeps every peer and its item.
            auto again = peer->GetChildren();
            VERIFY_ARE_EQUAL(children->Size, again->Size);
            for (unsigned int i = 0; i < again->Size; ++i)
            {
                VERIFY_IS_TRUE(AreSamePeer(children->GetAt(i), again->GetAt(i)));
                VERIFY_IS_NOT_NULL(safe_cast<xaml_automation_peers::ItemAutomationPeer^>(again->GetAt(i))->Item);
            }

            // A peer handed out through the ItemContainer pattern is also referenced by the pattern storage.
            auto provider = dynamic_cast<xaml_automation::Provider::IItemContainerProvider^>(
                peer->GetPattern(xaml_automation_peers::PatternInterface::ItemContainer));
            VERIFY_IS_NOT_NULL(provider);
            VERIFY_IS_NOT_NULL(provider->FindItemByProperty(nullptr, nullptr, nullptr));

            items->SetAt(0, ref new Platform::String(L"replaced0"));
            items->SetAt(1, ref new Platform::String(L"replaced1"));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto after = peer->GetChildren();
            VERIFY_ARE_EQUAL(6u, after->Size);
            auto oldFirst = safe_cast<xaml_automation_peers::ItemAutomationPeer^>(children->GetAt(0));
            auto oldSecond = safe_cast<xaml_automation_peers::ItemAutomationPeer^>(children->GetAt(1));
            VERIFY_IS_FALSE(AreSamePeer(after->GetAt(0), oldFirst));
            VERIFY_IS_FALSE(AreSamePeer(after->GetAt(1), oldSecond));
            VERIFY_IS_NOT_NULL(oldFirst->Item, L"A peer still referenced by the pattern storage keeps its item.");
            VERIFY_IS_NULL(oldSecond->Item, L"A peer that is no longer referenced releases its item.");
            for (unsigned int i = 2; i < after->Size; ++i)
            {
                VERIFY_IS_TRUE(AreSamePeer(children->GetAt(i), after->GetAt(i)));
                VERIFY_IS_NOT_NULL(safe_cast<xaml_automation_peers::ItemAutomationPeer^>(after->GetAt(i))->Item);
            }
            children = after;

            // Same peers in a different order: none of them is dropped.
            auto moved = items->GetAt(5);
            items->RemoveAt(5);
            items->InsertAt(2, moved);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto reordered = peer->GetChildren();
            VERIFY_ARE_EQUAL(6u, reordered->Size);
            const unsigned int expected[] = { 0, 1, 5, 2, 3, 4 };
            for (unsigned int i = 0; i < reordered->Size; ++i)
            {
                VERIFY_IS_TRUE(AreSamePeer(children->GetAt(expected[i]), reordered->GetAt(i)));
                VERIFY_IS_NOT_NULL(safe_cast<xaml_automation_peers::ItemAutomationPeer^>(reordered->GetAt(i))->Item);
            }
            TestServices::WindowHelper->WindowContent = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    void RegressionTests::ValidateItemPeerStorageReentrantRetention()
    {
        TestCleanupWrapper cleanup;
        RegressionMocks::ContainerQueryItemsControl^ control = nullptr;
        Platform::Collections::Vector<Platform::Object^>^ items = nullptr;
        xaml_automation_peers::ItemsControlAutomationPeer^ peer = nullptr;
        xaml_automation_peers::ItemAutomationPeer^ firstPeer = nullptr;
        xaml_automation_peers::ItemAutomationPeer^ secondPeer = nullptr;
        xaml_automation_peers::ItemAutomationPeer^ peerFromCallback = nullptr;

        RunOnUIThread([&]()
        {
            control = ref new RegressionMocks::ContainerQueryItemsControl();
            items = ref new Platform::Collections::Vector<Platform::Object^>();
            for (auto name : { L"first", L"second", L"third", L"fourth" })
            {
                items->Append(ref new Platform::String(name));
            }
            control->ItemsSource = items;
            auto root = ref new xaml_controls::Grid();
            root->Children->Append(control);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            peer = safe_cast<xaml_automation_peers::ItemsControlAutomationPeer^>(
                xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(control));
            auto children = peer->GetChildren();
            VERIFY_ARE_EQUAL(4u, children->Size);
            firstPeer = safe_cast<xaml_automation_peers::ItemAutomationPeer^>(children->GetAt(0));
            secondPeer = safe_cast<xaml_automation_peers::ItemAutomationPeer^>(children->GetAt(1));

            // The next rebuild drops both peers, the first one first.
            items->RemoveAt(0);
            items->RemoveAt(0);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // Releasing the first peer asks the control whether its item is its own container. The app answers by
            // handing out the second item's existing peer, which adds that peer to the pattern storage.
            control->ContainerQueried = [&](Platform::Object^ item)
            {
                auto value = dynamic_cast<::Windows::Foundation::IPropertyValue^>(item);
                if (!peerFromCallback && value && value->Type == ::Windows::Foundation::PropertyType::String && wcscmp(value->GetString()->Data(), L"first") == 0)
                {
                    peerFromCallback = peer->CreateItemAutomationPeer(ref new Platform::String(L"second"));
                }
            };
            VERIFY_ARE_EQUAL(2u, peer->GetChildren()->Size);
            control->ContainerQueried = nullptr;

            VERIFY_IS_NOT_NULL(peerFromCallback, L"Releasing the dropped peer queried the control.");
            VERIFY_IS_TRUE(AreSamePeer(peerFromCallback, secondPeer));
            VERIFY_IS_NULL(firstPeer->Item);
            VERIFY_IS_NOT_NULL(secondPeer->Item, L"A peer handed out while the children are rebuilt keeps its item.");
            TestServices::WindowHelper->WindowContent = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    void RegressionTests::ValidateRatingControlValueInArabic()
    {
        TestCleanupWrapper cleanup;

        // The other RatingControl tests can't do this: their test app has no package identity, which it needs to override its language.
        Platform::String^ previousLanguage = wg::ApplicationLanguages::PrimaryLanguageOverride;
        wg::ApplicationLanguages::PrimaryLanguageOverride = L"ar-SA";
        auto restoreLanguage = wil::scope_exit([previousLanguage]()
        {
            try
            {
                wg::ApplicationLanguages::PrimaryLanguageOverride = previousLanguage;
            }
            catch (...)
            {
                LOG_ERROR(L"Restoring PrimaryLanguageOverride failed.");
            }
        });

        RunOnUIThread([&]()
        {
            // The spaces are part of the expected rating, so that a rating with needless decimals fails too.
            const auto validateValue = [](xaml_controls::RatingControl^ ratingControl, const wchar_t* expectedRating)
            {
                ratingControl->MaxRating = 12;
                auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(ratingControl);
                auto valueProvider = safe_cast<xaml_automation::Provider::IValueProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::Value));
                std::wstring value(valueProvider->Value->Data());
                LOG_OUTPUT(L"Value: %s", value.c_str());
                VERIFY_IS_TRUE(value.find(expectedRating) != std::wstring::npos, L"The rating should be in Arabic digits, with only the decimals it has.");
                VERIFY_IS_TRUE(value.find(L"\u0661\u0662") != std::wstring::npos, L"The maximum, 12, should be in Arabic digits like the rating.");
            };

            auto rated = ref new xaml_controls::RatingControl();
            rated->Value = 4.5;
            validateValue(rated, L" \u0664\u066b\u0665 ");

            auto unrated = ref new xaml_controls::RatingControl();
            unrated->PlaceholderValue = 3;
            validateValue(unrated, L" \u0663 ");
        });
    }

    void RegressionTests::ValidateListViewDuplicateItemPeers()
    {
        ValidateDuplicateItemPeers(ItemPeerControl::ListView, false, false);
        ValidateDuplicateItemPeers(ItemPeerControl::ListView, true, false);
    }

    void RegressionTests::ValidateGridViewDuplicateItemPeers()
    {
        ValidateDuplicateItemPeers(ItemPeerControl::GridView, false, false);
        ValidateDuplicateItemPeers(ItemPeerControl::GridView, true, false);
    }

    void RegressionTests::ValidateItemsControlDuplicateItemPeers()
    {
        ValidateDuplicateItemPeers(ItemPeerControl::ItemsControl, true, false);
    }

    void RegressionTests::ValidateGroupedDuplicateItemPeers()
    {
        ValidateDuplicateItemPeers(ItemPeerControl::ListView, false, true);
        ValidateDuplicateItemPeers(ItemPeerControl::ListView, true, true);
        ValidateDuplicateItemPeers(ItemPeerControl::GridView, false, true);
        ValidateDuplicateItemPeers(ItemPeerControl::GridView, true, true);
    }

    bool RegressionTests::AreSamePeer(Platform::Object^ first, Platform::Object^ second)
    {
        if (!first || !second)
        {
            return first == second;
        }

        // Navigate returns IInspectable; compare canonical identities, not projected interface addresses.
        wrl::ComPtr<IUnknown> firstIdentity;
        wrl::ComPtr<IUnknown> secondIdentity;
        VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(first)->QueryInterface(IID_PPV_ARGS(&firstIdentity)));
        VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(second)->QueryInterface(IID_PPV_ARGS(&secondIdentity)));
        return firstIdentity.Get() == secondIdentity.Get();
    }

    void RegressionTests::ValidateItemPeerChildren(xaml_automation_peers::AutomationPeer^ peer, bool validateNavigation)
    {
        auto children = peer->GetChildren();
        VERIFY_IS_NOT_NULL(children);
        if (!children)
        {
            return;
        }

        for (unsigned int i = 0; i < children->Size; ++i)
        {
            auto child = children->GetAt(i);
            VERIFY_IS_NOT_NULL(child);
            for (unsigned int j = 0; j < i; ++j)
            {
                VERIFY_IS_FALSE(AreSamePeer(child, children->GetAt(j)), L"A logical peer must appear only once among siblings.");
            }
            if (child && validateNavigation)
            {
                auto previous = i == 0 ? nullptr : children->GetAt(i - 1);
                auto next = i + 1 == children->Size ? nullptr : children->GetAt(i + 1);
                VERIFY_IS_TRUE(AreSamePeer(child->GetParent(), peer));
                VERIFY_IS_TRUE(AreSamePeer(child->Navigate(xaml_automation_peers::AutomationNavigationDirection::PreviousSibling), previous));
                VERIFY_IS_TRUE(AreSamePeer(child->Navigate(xaml_automation_peers::AutomationNavigationDirection::NextSibling), next));
            }
        }
        if (validateNavigation && children->Size > 0)
        {
            VERIFY_IS_TRUE(AreSamePeer(peer->Navigate(xaml_automation_peers::AutomationNavigationDirection::FirstChild), children->GetAt(0)));
            VERIFY_IS_TRUE(AreSamePeer(peer->Navigate(xaml_automation_peers::AutomationNavigationDirection::LastChild), children->GetAt(children->Size - 1)));
        }
    }

    void RegressionTests::ValidateDuplicateItemPeers(ItemPeerControl controlType, bool useStackPanel, bool grouped)
    {
        TestCleanupWrapper cleanup;
        for (int dataSet = 0; dataSet < 3; ++dataSet)
        {
            xaml_controls::ItemsControl^ control = nullptr;
            xaml::Data::CollectionViewSource^ view = nullptr;
            Platform::Collections::Vector<Platform::Object^>^ items = nullptr;
            xaml_automation_peers::AutomationPeer^ peer = nullptr;
            xaml_automation_peers::AutomationPeer^ representative = nullptr;

            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"Item peer case: control=%d, stackPanel=%d, grouped=%d, dataSet=%d", static_cast<int>(controlType), useStackPanel, grouped, dataSet);
                switch (controlType)
                {
                case ItemPeerControl::ListView:
                    control = ref new xaml_controls::ListView();
                    break;
                case ItemPeerControl::GridView:
                    control = ref new xaml_controls::GridView();
                    break;
                case ItemPeerControl::ItemsControl:
                    control = ref new RegressionItemsControl();
                    break;
                }
                control->Width = 500;
                control->Height = 600;
                if (useStackPanel)
                {
                    control->ItemsPanel = safe_cast<xaml_controls::ItemsPanelTemplate^>(xaml::Markup::XamlReader::Load(
                        L"<ItemsPanelTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><StackPanel /></ItemsPanelTemplate>"));
                }

                auto createItems = [&](const wchar_t* prefix)
                {
                    auto result = ref new Platform::Collections::Vector<Platform::Object^>();
                    const wchar_t* interleaved[] = { L"repeat", L"middle", L"repeat", L"last", L"middle", L"tail" };
                    for (int i = 0; i < 6; ++i)
                    {
                        std::wstring name(prefix);
                        name += dataSet == 0 ? std::to_wstring(i) : dataSet == 1 ? L"duplicate" : interleaved[i];
                        result->Append(ref new Platform::String(name.c_str()));
                    }
                    return result;
                };
                items = createItems(L"");
                if (grouped)
                {
                    auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
                    groups->Append(createItems(L"first-"));
                    groups->Append(createItems(L"second-"));
                    view = ref new xaml::Data::CollectionViewSource();
                    view->IsSourceGrouped = true;
                    view->Source = groups;
                    control->ItemsSource = view->View;
                    auto style = ref new xaml_controls::GroupStyle();
                    style->HeaderTemplate = safe_cast<xaml::DataTemplate^>(xaml::Markup::XamlReader::Load(
                        L"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='Group header' /></DataTemplate>"));
                    control->GroupStyle->Append(style);
                }
                else
                {
                    control->ItemsSource = items;
                }
                auto root = ref new xaml_controls::Grid();
                root->Children->Append(control);
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(control);
                VERIFY_IS_NOT_NULL(peer);
                if (!peer)
                {
                    return;
                }
                if (dataSet == 1)
                {
                    auto provider = dynamic_cast<xaml_automation::Provider::IItemContainerProvider^>(
                        peer->GetPattern(xaml_automation_peers::PatternInterface::ItemContainer));
                    VERIFY_IS_NOT_NULL(provider);
                    if (provider)
                    {
                        VERIFY_IS_NOT_NULL(provider->FindItemByProperty(nullptr, nullptr, nullptr));
                    }
                }

                ValidateItemPeerChildren(peer, false);
                // Cache reuse must not reintroduce a repeated peer on subsequent navigation queries.
                for (int pass = 0; pass < 2; ++pass)
                {
                    ValidateItemPeerChildren(peer, true);
                }
                auto children = peer->GetChildren();
                const unsigned int expectedItemCount = dataSet == 0 ? 6u : dataSet == 1 ? 1u : 4u;
                if (grouped)
                {
                    VERIFY_ARE_EQUAL(2u, children->Size);
                    for (auto child : children)
                    {
                        VERIFY_ARE_EQUAL(xaml_automation_peers::AutomationControlType::Group, child->GetAutomationControlType());
                        ValidateItemPeerChildren(child, false);
                        ValidateItemPeerChildren(child, true);
                        auto groupChildren = child->GetChildren();
                        VERIFY_ARE_EQUAL(expectedItemCount + 1, groupChildren->Size);
                        VERIFY_ARE_EQUAL(ref new Platform::String(L"Group header"), groupChildren->GetAt(0)->GetName());
                    }
                }
                else
                {
                    VERIFY_ARE_EQUAL(expectedItemCount, children->Size);
                    if (dataSet == 2 && children->Size == 4)
                    {
                        const wchar_t* expected[] = { L"repeat", L"middle", L"last", L"tail" };
                        for (unsigned int i = 0; i < 4; ++i)
                        {
                            VERIFY_ARE_EQUAL(ref new Platform::String(expected[i]), children->GetAt(i)->GetName());
                        }
                    }
                    if (children->Size > 0)
                    {
                        representative = children->GetAt(0);
                    }
                    auto list = dynamic_cast<xaml_controls::ListViewBase^>(control);
                    if (list)
                    {
                        list->SelectedIndex = 0;
                        auto selection = dynamic_cast<xaml_automation::Provider::ISelectionProvider^>(
                            peer->GetPattern(xaml_automation_peers::PatternInterface::Selection));
                        VERIFY_IS_NOT_NULL(selection);
                        if (selection)
                        {
                            auto selected = selection->GetSelection();
                            VERIFY_IS_NOT_NULL(selected);
                            if (selected)
                            {
                                VERIFY_ARE_EQUAL(1u, selected->Length);
                            }
                        }
                    }
                    items->RemoveAt(0);
                    items->Append(L"added tail");
                }
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                if (!grouped && peer)
                {
                    ValidateItemPeerChildren(peer, false);
                    ValidateItemPeerChildren(peer, true);
                    if (dataSet != 0 && representative)
                    {
                        unsigned int index = 0;
                        VERIFY_IS_TRUE(peer->GetChildren()->IndexOf(representative, &index), L"A surviving logical peer retains its identity.");
                    }
                }
                TestServices::WindowHelper->WindowContent = nullptr;
            });
            TestServices::WindowHelper->WaitForIdle();
        }
    }

    void RegressionTests::ValidateModernItemPeerContainers()
    {
        TestCleanupWrapper cleanup;
        for (int controlType = 0; controlType < 3; ++controlType)
        {
            xaml_controls::ListViewBase^ list = nullptr;
            Platform::Collections::Vector<Platform::Object^>^ items = nullptr;
            xaml_automation_peers::AutomationPeer^ peer = nullptr;
            xaml_automation_peers::AutomationPeer^ sharedPeer = nullptr;
            xaml::UIElement^ duplicateContainer = nullptr;
            xaml_automation_peers::ItemAutomationPeer^ movedItemPeer = nullptr;
            xaml::UIElement^ recycledContainer = nullptr;
            xaml_automation_peers::AutomationPeer^ recycledContainerPeer = nullptr;

            auto createItems = [](const wchar_t* prefix)
            {
                auto result = ref new Platform::Collections::Vector<Platform::Object^>();
                for (int i = 0; i < 80; ++i)
                {
                    result->Append(ref new RegressionDataItem(ref new Platform::String((std::wstring(prefix) + std::to_wstring(i)).c_str())));
                }
                return result;
            };

            // Each published item peer is the events source of the container that holds its item, in container order.
            auto validateContainers = [&]()
            {
                ValidateItemPeerChildren(peer, true);
                auto children = peer->GetChildren();
                VERIFY_IS_TRUE(children->Size > 0);
                int previousIndex = -1;
                for (xaml_automation_peers::AutomationPeer^ child : children)
                {
                    auto itemPeer = dynamic_cast<xaml_automation_peers::ItemAutomationPeer^>(child);
                    VERIFY_IS_NOT_NULL(itemPeer);
                    if (!itemPeer)
                    {
                        continue;
                    }
                    auto container = dynamic_cast<xaml::UIElement^>(list->ContainerFromItem(itemPeer->Item));
                    VERIFY_IS_NOT_NULL(container);
                    if (!container)
                    {
                        continue;
                    }
                    const int index = list->IndexFromContainer(container);
                    VERIFY_IS_TRUE(index > previousIndex);
                    previousIndex = index;
                    auto containerPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(container);
                    VERIFY_IS_NOT_NULL(containerPeer);
                    if (containerPeer)
                    {
                        VERIFY_IS_TRUE(AreSamePeer(containerPeer->EventsSource, itemPeer));
                    }
                }
            };

            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"Modern item peer container case: control=%d", controlType);
                switch (controlType)
                {
                case 0:
                    list = ref new xaml_controls::ListView();
                    break;
                case 1:
                    list = ref new xaml_controls::GridView();
                    break;
                case 2:
                    list = ref new RegressionListView();
                    break;
                }
                list->Width = 400;
                list->Height = 300;
                items = createItems(L"item");
                // The same object at two indexes shares one peer.
                items->SetAt(7, items->GetAt(6));
                list->ItemsSource = items;
                auto root = ref new xaml_controls::Grid();
                root->Children->Append(list);
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(list);
                VERIFY_IS_NOT_NULL(peer);
                validateContainers();
                validateContainers();

                // The object at indexes 6 and 7 has one published peer. As with the reverse lookup, only its first
                // container forwards to it.
                for (xaml_automation_peers::AutomationPeer^ child : peer->GetChildren())
                {
                    auto itemPeer = dynamic_cast<xaml_automation_peers::ItemAutomationPeer^>(child);
                    if (itemPeer && AreSamePeer(itemPeer->Item, items->GetAt(6)))
                    {
                        sharedPeer = itemPeer;
                    }
                }
                VERIFY_IS_NOT_NULL(sharedPeer);
                auto firstContainerPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(
                    safe_cast<xaml::UIElement^>(list->ContainerFromIndex(6)));
                VERIFY_IS_TRUE(AreSamePeer(firstContainerPeer->EventsSource, sharedPeer));
                duplicateContainer = safe_cast<xaml::UIElement^>(list->ContainerFromIndex(7));
                VERIFY_IS_FALSE(AreSamePeer(
                    xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(duplicateContainer)->EventsSource, sharedPeer));

                // Replacing the second occurrence recycles its container for another item.
                items->SetAt(7, ref new RegressionDataItem(L"replaced7"));
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                validateContainers();
                VERIFY_IS_FALSE(AreSamePeer(
                    xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(duplicateContainer)->EventsSource, sharedPeer));

                // Replacing an item with itself moves it to a new container and recycles the one it was in, as when an
                // item is scrolled out and back into another container. The recycled container keeps forwarding to the
                // item's peer until something links it again.
                for (xaml_automation_peers::AutomationPeer^ child : peer->GetChildren())
                {
                    auto itemPeer = dynamic_cast<xaml_automation_peers::ItemAutomationPeer^>(child);
                    if (itemPeer && AreSamePeer(itemPeer->Item, items->GetAt(2)))
                    {
                        movedItemPeer = itemPeer;
                    }
                }
                VERIFY_IS_NOT_NULL(movedItemPeer);
                recycledContainer = safe_cast<xaml::UIElement^>(list->ContainerFromIndex(2));
                recycledContainerPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(recycledContainer);
                VERIFY_IS_TRUE(AreSamePeer(recycledContainerPeer->EventsSource, movedItemPeer));
                items->SetAt(2, items->GetAt(2));
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                auto movedContainer = safe_cast<xaml::UIElement^>(list->ContainerFromIndex(2));
                VERIFY_IS_FALSE(AreSamePeer(movedContainer, recycledContainer), L"The item moved to another container.");
                // The walk links the new container and unlinks the recycled one, which no longer holds the item.
                for (int walk = 0; walk < 2; ++walk)
                {
                    validateContainers();
                    unsigned int index = 0;
                    VERIFY_IS_TRUE(peer->GetChildren()->IndexOf(movedItemPeer, &index), L"The item keeps its peer.");
                    VERIFY_IS_TRUE(AreSamePeer(
                        xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(movedContainer)->EventsSource, movedItemPeer));
                    VERIFY_IS_FALSE(AreSamePeer(recycledContainerPeer->EventsSource, movedItemPeer), L"The recycled container no longer forwards to the item's peer.");
                }

                // Recycle containers and change items before the next enumeration.
                items->SetAt(3, ref new RegressionDataItem(L"replaced"));
                items->RemoveAt(0);
                items->Append(ref new RegressionDataItem(L"appended"));
                list->ScrollIntoView(items->GetAt(items->Size - 1));
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                validateContainers();
                list->ScrollIntoView(items->GetAt(0));
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                validateContainers();
                list->ItemsSource = createItems(L"other");
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                validateContainers();
                TestServices::WindowHelper->WindowContent = nullptr;
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        // An item peer parented to another list's peer still resolves its container through that peer.
        RegressionListView^ list = nullptr;
        xaml_controls::ListView^ otherList = nullptr;
        auto items = ref new Platform::Collections::Vector<Platform::Object^>();
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Modern item peer container case: item peers parented to another list");
            for (int i = 0; i < 6; ++i)
            {
                items->Append(ref new RegressionDataItem(ref new Platform::String((L"shared" + std::to_wstring(i)).c_str())));
            }
            list = ref new RegressionListView();
            otherList = ref new xaml_controls::ListView();
            auto root = ref new xaml_controls::StackPanel();
            auto addList = [&](xaml_controls::ListView^ control)
            {
                control->Width = 400;
                control->Height = 300;
                control->ItemsSource = items;
                root->Children->Append(control);
            };
            addList(list);
            addList(otherList);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto peer = safe_cast<RegressionListViewAutomationPeer^>(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(list));
            peer->ItemPeerParent = safe_cast<xaml_automation_peers::ListViewBaseAutomationPeer^>(
                xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(otherList));
            auto children = peer->GetChildren();
            VERIFY_ARE_EQUAL(items->Size, children->Size);
            for (xaml_automation_peers::AutomationPeer^ child : children)
            {
                auto itemPeer = safe_cast<xaml_automation_peers::ItemAutomationPeer^>(child);
                auto otherContainerPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(
                    safe_cast<xaml::UIElement^>(otherList->ContainerFromItem(itemPeer->Item)));
                auto ownContainerPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(
                    safe_cast<xaml::UIElement^>(list->ContainerFromItem(itemPeer->Item)));
                VERIFY_IS_TRUE(AreSamePeer(otherContainerPeer->EventsSource, itemPeer));
                VERIFY_IS_NULL(ownContainerPeer->EventsSource);
            }
            TestServices::WindowHelper->WindowContent = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();

        // App code that runs while an item's peer is created can replace the item, which recycles the container the
        // enumeration got the item from. The peer must not be attached to that stale container.
        RegressionListView^ replacingList = nullptr;
        Platform::Collections::Vector<Platform::Object^>^ replacingItems = nullptr;
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Modern item peer container case: item replaced while its peer is created");
            replacingList = ref new RegressionListView();
            replacingList->Width = 400;
            replacingList->Height = 300;
            replacingItems = ref new Platform::Collections::Vector<Platform::Object^>();
            for (int i = 0; i < 6; ++i)
            {
                replacingItems->Append(ref new RegressionDataItem(ref new Platform::String((L"replacing" + std::to_wstring(i)).c_str())));
            }
            replacingList->ItemsSource = replacingItems;
            auto root = ref new xaml_controls::Grid();
            root->Children->Append(replacingList);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto listPeer = safe_cast<RegressionListViewAutomationPeer^>(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(replacingList));
            Platform::Object^ replacedItem = replacingItems->GetAt(2);
            xaml_automation_peers::ItemAutomationPeer^ createdPeer = nullptr;
            xaml::UIElement^ staleContainer = nullptr;
            listPeer->ItemPeerCreated = ref new RegressionItemPeerCallback([&](xaml_automation_peers::ItemAutomationPeer^ itemPeer)
            {
                if (!createdPeer && AreSamePeer(itemPeer->Item, replacedItem))
                {
                    createdPeer = itemPeer;
                    staleContainer = safe_cast<xaml::UIElement^>(replacingList->ContainerFromIndex(2));
                    replacingItems->SetAt(2, ref new RegressionDataItem(L"replacement"));
                }
            });
            auto children = listPeer->GetChildren();
            listPeer->ItemPeerCreated = nullptr;

            VERIFY_IS_NOT_NULL(createdPeer);
            VERIFY_IS_NOT_NULL(staleContainer);
            VERIFY_IS_FALSE(AreSamePeer(replacingList->ItemFromContainer(staleContainer), replacedItem), L"Replacing the item unlinked the enumerated container.");
            VERIFY_IS_FALSE(AreSamePeer(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(staleContainer)->EventsSource, createdPeer));
            // The replaced item has no container any more, so its peer is not published.
            VERIFY_ARE_EQUAL(replacingItems->Size - 1, children->Size);
            for (xaml_automation_peers::AutomationPeer^ child : children)
            {
                VERIFY_IS_FALSE(AreSamePeer(child, createdPeer));
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // The next enumeration publishes every item, the replacement included, from its own container.
            auto listPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(replacingList);
            auto children = listPeer->GetChildren();
            VERIFY_ARE_EQUAL(replacingItems->Size, children->Size);
            for (unsigned int i = 0; i < children->Size; ++i)
            {
                auto itemPeer = safe_cast<xaml_automation_peers::ItemAutomationPeer^>(children->GetAt(i));
                VERIFY_IS_TRUE(AreSamePeer(itemPeer->Item, replacingItems->GetAt(i)));
                auto containerPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(
                    safe_cast<xaml::UIElement^>(replacingList->ContainerFromIndex(i)));
                VERIFY_IS_TRUE(AreSamePeer(containerPeer->EventsSource, itemPeer));
            }
            TestServices::WindowHelper->WindowContent = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Each group's header walk links the container of an item that is repeated across groups. One occurrence of
        // shared item 1 and then one of shared item 2 is removed: walking only the group that still holds the item must
        // unlink the recycled container while the peer stays published. Shared item 0 is then removed from both groups:
        // releasing its peer must clear the link in every group, not just the one the reverse lookup resolves the item to.
        // Items are removed rather than replaced, so no container is generated that could reuse a recycled one.
        xaml_controls::GridView^ groupedList = nullptr;
        xaml::Data::CollectionViewSource^ groupedView = nullptr;
        Platform::Collections::Vector<Platform::Object^>^ groups = nullptr;
        const int sharedCount = 3;
        const int groupSize = sharedCount + 2;
        std::vector<Platform::Object^> sharedItems;
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Modern item peer container case: items repeated across groups");
            for (int shared = 0; shared < sharedCount; ++shared)
            {
                sharedItems.push_back(ref new RegressionDataItem(ref new Platform::String((L"shared" + std::to_wstring(shared)).c_str())));
            }
            groups = ref new Platform::Collections::Vector<Platform::Object^>();
            for (int group = 0; group < 2; ++group)
            {
                auto groupItems = ref new Platform::Collections::Vector<Platform::Object^>();
                groupItems->Append(ref new RegressionDataItem(ref new Platform::String((L"group" + std::to_wstring(group) + L"first").c_str())));
                for (Platform::Object^ sharedItem : sharedItems)
                {
                    groupItems->Append(sharedItem);
                }
                groupItems->Append(ref new RegressionDataItem(ref new Platform::String((L"group" + std::to_wstring(group) + L"last").c_str())));
                groups->Append(groupItems);
            }
            groupedView = ref new xaml::Data::CollectionViewSource();
            groupedView->IsSourceGrouped = true;
            groupedView->Source = groups;
            groupedList = ref new xaml_controls::GridView();
            groupedList->Width = 400;
            groupedList->Height = 600;
            groupedList->ItemsSource = groupedView->View;
            // Removed items' containers are recycled without a remove animation.
            groupedList->ItemContainerTransitions = ref new ::Microsoft::UI::Xaml::Media::Animation::TransitionCollection();
            auto style = ref new xaml_controls::GroupStyle();
            style->HeaderTemplate = safe_cast<xaml::DataTemplate^>(xaml::Markup::XamlReader::Load(
                L"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='Group header' /></DataTemplate>"));
            groupedList->GroupStyle->Append(style);
            auto root = ref new xaml_controls::Grid();
            root->Children->Append(groupedList);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Per shared item, its one peer and its container and container peer in each group; and each group's header peer.
        std::vector<xaml_automation_peers::ItemAutomationPeer^> sharedPeers(sharedCount);
        std::vector<std::vector<xaml::UIElement^>> sharedContainers(sharedCount);
        std::vector<std::vector<xaml_automation_peers::AutomationPeer^>> sharedContainerPeers(sharedCount);
        std::vector<xaml_automation_peers::AutomationPeer^> headerPeers;
        auto countShared = [&](xaml_automation_peers::AutomationPeer^ headerPeer, int shared)
        {
            unsigned int count = 0;
            for (xaml_automation_peers::AutomationPeer^ child : headerPeer->GetChildren())
            {
                count += AreSamePeer(child, sharedPeers[shared]) ? 1 : 0;
            }
            return count;
        };
        RunOnUIThread([&]()
        {
            // Walk each group without enumerating the list, as a client that navigates into the groups does.
            for (int group = 0; group < 2; ++group)
            {
                for (int shared = 0; shared < sharedCount; ++shared)
                {
                    auto container = safe_cast<xaml::UIElement^>(groupedList->ContainerFromIndex(group * groupSize + 1 + shared));
                    VERIFY_IS_NOT_NULL(container);
                    VERIFY_IS_TRUE(AreSamePeer(groupedList->ItemFromContainer(container), sharedItems[shared]));
                    sharedContainers[shared].push_back(container);
                    sharedContainerPeers[shared].push_back(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(container));
                }
                auto headerPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(
                    safe_cast<xaml::UIElement^>(groupedList->GroupHeaderContainerFromItemContainer(groupedList->ContainerFromIndex(group * groupSize))));
                VERIFY_IS_NOT_NULL(headerPeer);
                headerPeers.push_back(headerPeer);
                std::vector<unsigned int> counts(sharedCount);
                for (xaml_automation_peers::AutomationPeer^ child : headerPeer->GetChildren())
                {
                    auto itemPeer = dynamic_cast<xaml_automation_peers::ItemAutomationPeer^>(child);
                    for (int shared = 0; itemPeer && shared < sharedCount; ++shared)
                    {
                        if (AreSamePeer(itemPeer->Item, sharedItems[shared]))
                        {
                            ++counts[shared];
                            if (!sharedPeers[shared])
                            {
                                sharedPeers[shared] = itemPeer;
                            }
                            VERIFY_IS_TRUE(AreSamePeer(itemPeer, sharedPeers[shared]), L"Both groups publish the item's one peer.");
                        }
                    }
                }
                for (int shared = 0; shared < sharedCount; ++shared)
                {
                    VERIFY_ARE_EQUAL(1u, counts[shared]);
                }
            }
            for (int shared = 0; shared < sharedCount; ++shared)
            {
                VERIFY_IS_NOT_NULL(sharedPeers[shared]);
                for (xaml_automation_peers::AutomationPeer^ containerPeer : sharedContainerPeers[shared])
                {
                    VERIFY_IS_TRUE(AreSamePeer(containerPeer->EventsSource, sharedPeers[shared]), L"Each group links its own container.");
                }
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        auto removeShared = [&](int shared, int group)
        {
            auto groupItems = safe_cast<Platform::Collections::Vector<Platform::Object^>^>(groups->GetAt(group));
            unsigned int index = 0;
            VERIFY_IS_TRUE(groupItems->IndexOf(sharedItems[shared], &index));
            groupItems->RemoveAt(index);
        };

        // { shared item, group it is removed from }. The initial walks remembered the first group's containers inline and
        // the second group's in the vector, so the first case walks the inline container's group while a vector entry is
        // recycled, and the second walks the vector entry's group while the inline container is recycled.
        const int removals[2][2] = { { 1, 1 }, { 2, 0 } };
        for (const auto& removal : removals)
        {
            const int shared = removal[0];
            const int removedGroup = removal[1];
            const int walkedGroup = 1 - removedGroup;
            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"Shared item %d removed from group %d; group %d walked", shared, removedGroup, walkedGroup);
                removeShared(shared, removedGroup);
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                // Before any walk, the recycled container no longer holds the item but still forwards to its peer.
                VERIFY_IS_FALSE(AreSamePeer(groupedList->ItemFromContainer(sharedContainers[shared][removedGroup]), sharedItems[shared]));
                VERIFY_IS_TRUE(AreSamePeer(sharedContainerPeers[shared][removedGroup]->EventsSource, sharedPeers[shared]),
                    L"The recycled container still forwards before the walk.");
                for (int walk = 0; walk < 2; ++walk)
                {
                    VERIFY_ARE_EQUAL(1u, countShared(headerPeers[walkedGroup], shared));
                    VERIFY_IS_FALSE(AreSamePeer(sharedContainerPeers[shared][removedGroup]->EventsSource, sharedPeers[shared]),
                        L"Walking the other group unlinked the recycled container.");
                    VERIFY_IS_TRUE(AreSamePeer(sharedContainerPeers[shared][walkedGroup]->EventsSource, sharedPeers[shared]));
                }
                VERIFY_IS_NOT_NULL(sharedPeers[shared]->Item);
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        RunOnUIThread([&]()
        {
            removeShared(0, 0);
            removeShared(0, 1);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            for (xaml_automation_peers::AutomationPeer^ containerPeer : sharedContainerPeers[0])
            {
                VERIFY_IS_TRUE(AreSamePeer(containerPeer->EventsSource, sharedPeers[0]), L"The recycled containers still forward before the enumeration.");
            }
            // The next list enumeration no longer finds the item, so it releases the item's peer.
            auto listPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(groupedList);
            listPeer->GetChildren();
            VERIFY_IS_NULL(sharedPeers[0]->Item, L"The peer of the dropped item was released.");
            for (xaml_automation_peers::AutomationPeer^ containerPeer : sharedContainerPeers[0])
            {
                VERIFY_IS_FALSE(AreSamePeer(containerPeer->EventsSource, sharedPeers[0]), L"No container still forwards to the released peer.");
            }
            TestServices::WindowHelper->WindowContent = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();

        // A group header's first walk creates its containers' automation peers after checking what each container holds.
        // A container's OnCreateAutomationPeer can replace its item, which recycles the container; the replaced item's
        // peer must not be linked to it.
        RegressionContainerListView^ containerList = nullptr;
        xaml::Data::CollectionViewSource^ containerView = nullptr;
        Platform::Collections::Vector<Platform::Object^>^ containerGroup = nullptr;
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Modern item peer container case: item replaced while its container's peer is created");
            containerGroup = ref new Platform::Collections::Vector<Platform::Object^>();
            for (int i = 0; i < 4; ++i)
            {
                containerGroup->Append(ref new RegressionDataItem(ref new Platform::String((L"container" + std::to_wstring(i)).c_str())));
            }
            auto containerGroups = ref new Platform::Collections::Vector<Platform::Object^>();
            containerGroups->Append(containerGroup);
            containerView = ref new xaml::Data::CollectionViewSource();
            containerView->IsSourceGrouped = true;
            containerView->Source = containerGroups;
            containerList = ref new RegressionContainerListView();
            containerList->Width = 400;
            containerList->Height = 600;
            containerList->ItemsSource = containerView->View;
            auto style = ref new xaml_controls::GroupStyle();
            style->HeaderTemplate = safe_cast<xaml::DataTemplate^>(xaml::Markup::XamlReader::Load(
                L"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='Group header' /></DataTemplate>"));
            containerList->GroupStyle->Append(style);
            auto root = ref new xaml_controls::Grid();
            root->Children->Append(containerList);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            Platform::Object^ replacedItem = containerGroup->GetAt(2);
            auto staleContainer = safe_cast<xaml::UIElement^>(containerList->ContainerFromIndex(2));
            VERIFY_IS_NOT_NULL(staleContainer);
            bool replaced = false;
            containerList->ContainerPeerCreating = [&](xaml_controls::ListViewItem^ container)
            {
                if (!replaced && AreSamePeer(container, staleContainer))
                {
                    replaced = true;
                    containerGroup->SetAt(2, ref new RegressionDataItem(L"containerReplacement"));
                }
            };
            auto headerPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(
                safe_cast<xaml::UIElement^>(containerList->GroupHeaderContainerFromItemContainer(staleContainer)));
            VERIFY_IS_NOT_NULL(headerPeer);
            auto children = headerPeer->GetChildren();
            containerList->ContainerPeerCreating = nullptr;

            VERIFY_IS_TRUE(replaced, L"The walk created the container's peer after checking its item.");
            VERIFY_IS_FALSE(AreSamePeer(containerList->ItemFromContainer(staleContainer), replacedItem), L"Replacing the item unlinked the container.");
            VERIFY_IS_NULL(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(staleContainer)->EventsSource,
                L"The replaced item's peer is not linked to the recycled container.");
            for (xaml_automation_peers::AutomationPeer^ child : children)
            {
                auto itemPeer = dynamic_cast<xaml_automation_peers::ItemAutomationPeer^>(child);
                VERIFY_IS_FALSE(itemPeer != nullptr && AreSamePeer(itemPeer->Item, replacedItem), L"The replaced item has no container, so its peer is not published.");
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // The next walk publishes every item of the group, the replacement included, from its own container.
            auto headerPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(
                safe_cast<xaml::UIElement^>(containerList->GroupHeaderContainerFromItemContainer(containerList->ContainerFromIndex(0))));
            unsigned int published = 0;
            for (xaml_automation_peers::AutomationPeer^ child : headerPeer->GetChildren())
            {
                auto itemPeer = dynamic_cast<xaml_automation_peers::ItemAutomationPeer^>(child);
                if (!itemPeer || published >= containerGroup->Size)
                {
                    continue;
                }
                VERIFY_IS_TRUE(AreSamePeer(itemPeer->Item, containerGroup->GetAt(published)));
                auto containerPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(
                    safe_cast<xaml::UIElement^>(containerList->ContainerFromIndex(published)));
                VERIFY_IS_TRUE(AreSamePeer(containerPeer->EventsSource, itemPeer));
                ++published;
            }
            VERIFY_ARE_EQUAL(containerGroup->Size, published);
            TestServices::WindowHelper->WindowContent = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    void RegressionTests::ValidateItemPeerLookupAcrossEnumerations()
    {
        TestCleanupWrapper cleanup;
        // 0: GridView, 1: ItemsControl with a custom peer, 2: grouped GridView (header peers),
        // 3: grouped GridView with a StackPanel (group item peers).
        for (int controlType = 0; controlType < 4; ++controlType)
        {
            const bool grouped = controlType >= 2;
            xaml_controls::ItemsControl^ control = nullptr;
            xaml::Data::CollectionViewSource^ view = nullptr;
            Platform::Collections::Vector<Platform::Object^>^ items = nullptr;
            xaml_automation_peers::AutomationPeer^ peer = nullptr;
            Platform::Collections::Vector<xaml_automation_peers::AutomationPeer^>^ before = nullptr;

            // Item peers in publication order; grouped lists publish them under their group headers.
            auto getItemPeers = [&]()
            {
                auto result = ref new Platform::Collections::Vector<xaml_automation_peers::AutomationPeer^>();
                for (xaml_automation_peers::AutomationPeer^ child : peer->GetChildren())
                {
                    if (grouped)
                    {
                        for (xaml_automation_peers::AutomationPeer^ groupChild : child->GetChildren())
                        {
                            if (dynamic_cast<xaml_automation_peers::ItemAutomationPeer^>(groupChild))
                            {
                                result->Append(groupChild);
                            }
                        }
                    }
                    else
                    {
                        result->Append(child);
                    }
                }
                return result;
            };

            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"Item peer lookup case: control=%d", controlType);
                control = controlType == 1 ? static_cast<xaml_controls::ItemsControl^>(ref new RegressionItemsControl()) : ref new xaml_controls::GridView();
                control->Width = 500;
                control->Height = 600;
                if (controlType == 3)
                {
                    control->ItemsPanel = safe_cast<xaml_controls::ItemsPanelTemplate^>(xaml::Markup::XamlReader::Load(
                        L"<ItemsPanelTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><StackPanel /></ItemsPanelTemplate>"));
                }

                // Reference items match by identity; strings and boxed integers match by value.
                auto shared = ref new RegressionDataItem(L"shared");
                Platform::Object^ firstFive = 5;
                Platform::Object^ secondFive = 5;
                items = ref new Platform::Collections::Vector<Platform::Object^>();
                items->Append(shared);
                items->Append(ref new RegressionDataItem(L"b"));
                items->Append(ref new Platform::String(L"text"));
                items->Append(shared);
                items->Append(ref new Platform::String(L"text"));
                items->Append(firstFive);
                items->Append(secondFive);
                items->Append(ref new RegressionDataItem(L"c"));
                if (grouped)
                {
                    auto otherGroup = ref new Platform::Collections::Vector<Platform::Object^>();
                    otherGroup->Append(ref new RegressionDataItem(L"d"));
                    otherGroup->Append(ref new RegressionDataItem(L"e"));
                    auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
                    groups->Append(items);
                    groups->Append(otherGroup);
                    view = ref new xaml::Data::CollectionViewSource();
                    view->IsSourceGrouped = true;
                    view->Source = groups;
                    control->ItemsSource = view->View;
                    auto style = ref new xaml_controls::GroupStyle();
                    style->HeaderTemplate = safe_cast<xaml::DataTemplate^>(xaml::Markup::XamlReader::Load(
                        L"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='Group header' /></DataTemplate>"));
                    control->GroupStyle->Append(style);
                }
                else
                {
                    control->ItemsSource = items;
                }
                auto root = ref new xaml_controls::Grid();
                root->Children->Append(control);
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(control);
                VERIFY_IS_NOT_NULL(peer);
                // Without existing peers, the first enumeration of the custom ItemsControl creates a peer for every
                // occurrence of a repeated item. Later enumerations keep the first one, as the ordered search did.
                auto firstPass = getItemPeers();
                before = getItemPeers();
                VERIFY_ARE_EQUAL(grouped ? 7u : 5u, before->Size);
                if (controlType == 1)
                {
                    VERIFY_ARE_EQUAL(8u, firstPass->Size);
                    const unsigned int firstOccurrences[] = { 0, 1, 2, 5, 7 };
                    for (unsigned int i = 0; i < before->Size && i < ARRAYSIZE(firstOccurrences) && firstOccurrences[i] < firstPass->Size; ++i)
                    {
                        VERIFY_IS_TRUE(AreSamePeer(firstPass->GetAt(firstOccurrences[i]), before->GetAt(i)));
                    }
                }

                // Later enumerations find the same peers in the same order.
                for (int pass = 0; pass < 2; ++pass)
                {
                    auto again = getItemPeers();
                    VERIFY_ARE_EQUAL(before->Size, again->Size);
                    for (unsigned int i = 0; i < again->Size; ++i)
                    {
                        VERIFY_IS_TRUE(AreSamePeer(before->GetAt(i), again->GetAt(i)));
                    }
                }
                if (grouped)
                {
                    for (xaml_automation_peers::AutomationPeer^ group : peer->GetChildren())
                    {
                        ValidateItemPeerChildren(group, true);
                    }
                }
                else
                {
                    ValidateItemPeerChildren(peer, true);
                    items->InsertAt(0, ref new RegressionDataItem(L"front"));
                    items->Append(ref new Platform::String(L"text"));
                }
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                if (!grouped)
                {
                    // Existing items keep their peers; the new equal string reuses the existing value peer.
                    auto after = getItemPeers();
                    VERIFY_ARE_EQUAL(6u, after->Size);
                    for (unsigned int i = 0; i < before->Size; ++i)
                    {
                        VERIFY_IS_TRUE(AreSamePeer(before->GetAt(i), after->GetAt(i + 1)));
                    }
                    ValidateItemPeerChildren(peer, true);
                }
                TestServices::WindowHelper->WindowContent = nullptr;
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        // Group header peers create peers for items the list has not published yet and append them to the list
        // peer's children storage while they enumerate; later lookups in the same and in other enumerations find them.
        xaml_controls::ListView^ groupedList = nullptr;
        xaml::Data::CollectionViewSource^ view = nullptr;
        Platform::Collections::Vector<Platform::Object^>^ firstGroup = nullptr;
        Platform::Collections::Vector<Platform::Object^>^ lastGroup = nullptr;
        xaml_automation_peers::AutomationPeer^ listPeer = nullptr;

        auto getItemPeers = [](xaml_automation_peers::AutomationPeer^ parent)
        {
            auto result = ref new Platform::Collections::Vector<xaml_automation_peers::AutomationPeer^>();
            for (xaml_automation_peers::AutomationPeer^ child : parent->GetChildren())
            {
                if (dynamic_cast<xaml_automation_peers::ItemAutomationPeer^>(child))
                {
                    result->Append(child);
                }
            }
            return result;
        };

        // Enumerates the header of the group that holds the item twice; both calls return the same peers once each.
        auto getHeaderItemPeers = [&](Platform::Object^ item)
        {
            auto header = safe_cast<xaml::UIElement^>(groupedList->GroupHeaderContainerFromItemContainer(groupedList->ContainerFromItem(item)));
            auto headerPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(header);
            auto first = getItemPeers(headerPeer);
            auto second = getItemPeers(headerPeer);
            VERIFY_IS_TRUE(first->Size > 0);
            VERIFY_ARE_EQUAL(first->Size, second->Size);
            for (unsigned int i = 0; i < first->Size && i < second->Size; ++i)
            {
                VERIFY_IS_TRUE(AreSamePeer(first->GetAt(i), second->GetAt(i)));
            }
            ValidateItemPeerChildren(headerPeer, true);
            return first;
        };

        // The list's own enumeration publishes the peers the header enumerations created.
        auto verifyPublished = [&](Platform::Collections::Vector<xaml_automation_peers::AutomationPeer^>^ peers)
        {
            auto published = ref new Platform::Collections::Vector<xaml_automation_peers::AutomationPeer^>();
            for (xaml_automation_peers::AutomationPeer^ header : listPeer->GetChildren())
            {
                for (xaml_automation_peers::AutomationPeer^ itemPeer : getItemPeers(header))
                {
                    published->Append(itemPeer);
                }
            }
            for (xaml_automation_peers::AutomationPeer^ itemPeer : peers)
            {
                bool found = false;
                for (xaml_automation_peers::AutomationPeer^ publishedPeer : published)
                {
                    found = found || AreSamePeer(itemPeer, publishedPeer);
                }
                VERIFY_IS_TRUE(found);
            }
        };

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Item peer lookup case: group headers enumerated before the list");
            groupedList = ref new xaml_controls::ListView();
            groupedList->Width = 400;
            groupedList->Height = 300;
            auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
            for (int g = 0; g < 8; ++g)
            {
                auto group = ref new Platform::Collections::Vector<Platform::Object^>();
                for (int i = 0; i < 30; ++i)
                {
                    group->Append(ref new RegressionDataItem(ref new Platform::String((L"group" + std::to_wstring(g) + L"-" + std::to_wstring(i)).c_str())));
                }
                groups->Append(group);
                firstGroup = g == 0 ? group : firstGroup;
                lastGroup = group;
            }
            // The same object twice in one group.
            lastGroup->SetAt(lastGroup->Size - 2, lastGroup->GetAt(lastGroup->Size - 1));
            view = ref new xaml::Data::CollectionViewSource();
            view->IsSourceGrouped = true;
            view->Source = groups;
            groupedList->ItemsSource = view->View;
            auto style = ref new xaml_controls::GroupStyle();
            style->HeaderTemplate = safe_cast<xaml::DataTemplate^>(xaml::Markup::XamlReader::Load(
                L"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='Group header' /></DataTemplate>"));
            groupedList->GroupStyle->Append(style);
            auto root = ref new xaml_controls::Grid();
            root->Children->Append(groupedList);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            listPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(groupedList);
            VERIFY_IS_NOT_NULL(listPeer);
            // No list enumeration yet: the header creates the children storage and appends to it.
            verifyPublished(getHeaderItemPeers(firstGroup->GetAt(0)));
            groupedList->ScrollIntoView(lastGroup->GetAt(lastGroup->Size - 1));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // The newly realized items of the last group are not in the storage the list published before scrolling.
            verifyPublished(getHeaderItemPeers(lastGroup->GetAt(lastGroup->Size - 1)));
            TestServices::WindowHelper->WindowContent = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    void RegressionTests::ValidateItemPeerLookupAfterReentrantEnumeration()
    {
        TestCleanupWrapper cleanup;
        RegressionMocks::ItemPeerCreationItemsControl^ control = nullptr;
        Platform::Collections::Vector<Platform::Object^>^ items = nullptr;
        RegressionMocks::ItemPeerCreationAutomationPeer^ peer = nullptr;
        wfc::IVector<xaml_automation_peers::AutomationPeer^>^ primed = nullptr;

        RunOnUIThread([&]()
        {
            control = ref new RegressionMocks::ItemPeerCreationItemsControl();
            items = ref new Platform::Collections::Vector<Platform::Object^>();
            for (int i = 0; i < 4; ++i)
            {
                items->Append(ref new RegressionDataItem(ref new Platform::String((L"item" + std::to_wstring(i)).c_str())));
            }
            control->ItemsSource = items;
            auto root = ref new xaml_controls::Grid();
            root->Children->Append(control);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            peer = safe_cast<RegressionMocks::ItemPeerCreationAutomationPeer^>(
                xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(control));
            primed = peer->GetChildren();
            VERIFY_ARE_EQUAL(4u, primed->Size);
            items->Append(ref new RegressionDataItem(L"new0"));
            items->Append(ref new RegressionDataItem(L"new1"));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // While the outer enumeration creates the first new item's peer, a nested enumeration replaces the
            // children storage and creates the second new item's peer.
            auto firstNewItem = items->GetAt(4);
            bool nestedStarted = false;
            wfc::IVector<xaml_automation_peers::AutomationPeer^>^ nested = nullptr;
            peer->ItemPeerCreating = [&](Platform::Object^ item)
            {
                if (!nestedStarted && AreSamePeer(item, firstNewItem))
                {
                    nestedStarted = true;
                    nested = peer->GetChildren();
                }
            };
            auto outer = peer->GetChildren();
            peer->ItemPeerCreating = nullptr;

            VERIFY_IS_NOT_NULL(nested);
            VERIFY_ARE_EQUAL(6u, nested->Size);
            VERIFY_ARE_EQUAL(6u, outer->Size);
            for (unsigned int i = 0; i < 4; ++i)
            {
                VERIFY_IS_TRUE(AreSamePeer(primed->GetAt(i), nested->GetAt(i)));
                VERIFY_IS_TRUE(AreSamePeer(primed->GetAt(i), outer->GetAt(i)));
            }
            VERIFY_IS_TRUE(AreSamePeer(nested->GetAt(5), outer->GetAt(5)), L"The outer enumeration reuses the peer the nested one created.");

            auto again = peer->GetChildren();
            VERIFY_ARE_EQUAL(outer->Size, again->Size);
            for (unsigned int i = 0; i < outer->Size && i < again->Size; ++i)
            {
                VERIFY_IS_TRUE(AreSamePeer(outer->GetAt(i), again->GetAt(i)));
            }
            ValidateItemPeerChildren(peer, true);
            TestServices::WindowHelper->WindowContent = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    void RegressionTests::VerifyAutomationFocusAfterSuspend()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Button^ button1 = nullptr;
        xaml_controls::Button^ button2 = nullptr;

        auto focusChangeEvent = std::make_shared<Event>();

        Automation::AutomationClient::UIAElementInfo uiaInfo;
        uiaInfo.m_Name = L"TestButton1Name";
        uiaInfo.m_AutomationID = L"TestButton1Id";
        uiaInfo.m_ItemStatus = L"TestButton1";
        uiaInfo.m_cType = UIA_ButtonControlTypeId;

        Automation::AutomationClient::UIAElementInfo uiaInfo2;
        uiaInfo2.m_Name = L"TestButton2Name";
        uiaInfo2.m_AutomationID = L"TestButton2Id";
        uiaInfo2.m_ItemStatus = L"TestButton2";
        uiaInfo2.m_cType = UIA_ButtonControlTypeId;

        xaml_controls::Page^ page1;

        wrl::ComPtr<AutomationClient::AutomationFocusChangeHandler> spAutomationFocusChangeHandler;

        auto pageLoadedRegistration = CreateSafeEventRegistration(xaml_controls::Page, Loaded);
        auto pageLoadedEvent = std::make_shared<Event>();

        LOG_OUTPUT(L"Creating page and adding two buttons with automation properties.");
        RunOnUIThread([&]()
        {
            page1 = TestServices::WindowHelper->SetupSimulatedAppPage();

            button1 = ref new xaml_controls::Button();
            button1->Content = "Button1";
            xaml_automation::AutomationProperties::SetName(button1, ref new Platform::String(uiaInfo.m_Name));
            xaml_automation::AutomationProperties::SetAutomationId(button1, ref new Platform::String(uiaInfo.m_AutomationID));

            button2 = ref new xaml_controls::Button();
            button2->Content = "Button2";
            xaml_automation::AutomationProperties::SetName(button2, ref new Platform::String(uiaInfo2.m_Name));
            xaml_automation::AutomationProperties::SetAutomationId(button2, ref new Platform::String(uiaInfo2.m_AutomationID));

            xaml_controls::StackPanel^ stackPanel = ref new xaml_controls::StackPanel();

            stackPanel->Children->Append(button1);
            stackPanel->Children->Append(button2);

            page1->Content = stackPanel;

            pageLoadedRegistration.Attach(page1, ref new xaml::RoutedEventHandler(
                [&](Platform::Object^ sender, xaml::RoutedEventArgs^ e)
            {
                pageLoadedEvent->Set();
            }));
        });
        pageLoadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Reading automation properties for button1 to attach AutomationFocusChangeHandler.");
        wrl::ComPtr<IUIAutomationElement> spUIAutomationElement;
        wrl::ComPtr<IUIAutomationCondition> spUIAutomationTrueCondition;
        wrl::ComPtr<IUIAutomationTreeWalker> spUIAutomationTreeWalker;
        wrl::ComPtr<IUIAutomation> spUIAutomation;

        auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);

        LOG_OUTPUT(L"Creating and attaching AutomationFocusChangeHandler.");
        // Attach an AutomationFocusChangeHandler to listen for focus changes while navigating between pages.
        RunOnUIThread([&]()
        {
            spAutomationFocusChangeHandler.Attach(new AutomationClient::AutomationFocusChangeHandler(spAutomationClientManager, focusChangeEvent, TreeScope_Subtree));
            spAutomationFocusChangeHandler->Init();
            spAutomationFocusChangeHandler->AttachEventHandler();

            // We move focus to another element first to make sure button1 is not already focused.
            LOG_OUTPUT(L"Moving focus to button2.");
            button2->Focus(xaml::FocusState::Pointer);
        });
        TestServices::WindowHelper->WaitForIdle();

        auto removeAutomationFocusChangeEventHandler = wil::scope_exit([&] {
            RunOnUIThread([&]()
            {
                spAutomationFocusChangeHandler->RemoveEventHandler();
            });
        });

        RunOnUIThread([&]()
        {
            button1->Focus(xaml::FocusState::Pointer);
        });

        LOG_OUTPUT(L"Validating automation focus moved to button.");
        // Validate AutomationFocusChangeHandler follows focus for normal cases.
        ValidateAutomationFocus(uiaInfo, spAutomationFocusChangeHandler, true);

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Moving focus to button2.");
            button2->Focus(xaml::FocusState::Pointer);
        });
        TestServices::WindowHelper->WaitForIdle();

        // Validate AutomationFocusChangeHandler follows focus for different controls in same page.
        ValidateAutomationFocus(uiaInfo2, spAutomationFocusChangeHandler, true);

        // Simulate Suspend and Resume cycle.
        TestServices::WindowHelper->ForceDisconnectRootOnSuspend(true);
        LOG_OUTPUT(L"Triggering Suspension.");
        TestServices::WindowHelper->TriggerSuspend(false /* isTriggeredByResourceTimer */, true /* allowOfferResources */);
        LOG_OUTPUT(L"Triggering Resume.");
        TestServices::WindowHelper->TriggerResume();
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Validating automation focus is still with button.");
        // Validate focus is still on last element after suspension.
        ValidateAutomationFocus(uiaInfo2, spAutomationFocusChangeHandler, false);

        xaml_controls::Button^ button3 = nullptr;

        Automation::AutomationClient::UIAElementInfo uiaInfo3;
        uiaInfo3.m_Name = L"TestButton3Name";
        uiaInfo3.m_AutomationID = L"TestButton3Id";
        uiaInfo3.m_ItemStatus = L"TestButton3";
        uiaInfo3.m_cType = UIA_ButtonControlTypeId;

        xaml_controls::Page^ page2;

        LOG_OUTPUT(L"Navigating to new page and adding new button with automation properties.");
        RunOnUIThread([&]()
        {
            page2 = TestServices::WindowHelper->SetupSimulatedAppPage();
            button3 = ref new xaml_controls::Button();
            button3->Content = "Button3";
            xaml_automation::AutomationProperties::SetName(button3, ref new Platform::String(uiaInfo3.m_Name));
            xaml_automation::AutomationProperties::SetAutomationId(button3, ref new Platform::String(uiaInfo3.m_AutomationID));
            page2->Content = button3;
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Validate automation focus moved to element in new page.");
        // Validate focus changes to element in new page after a suspension.
        ValidateAutomationFocus(uiaInfo3, spAutomationFocusChangeHandler, true);
    }

    void RegressionTests::ValidateAutomationPeerHasFocusInAutomationFocusChangedEvent()
    {
        // We want to verify the case where a control has a fully custom AutomationPeer (i.e. not derrived from FrameworkElementAutomationPeer).
        // When that AutomationPeer raises its AutomationFocusChanged in response to a call to SetFocus, it should report that it has focus
        // when the event is raised.
        // Regression coverage for bug:
        // - Narrator not announcing autosuggestions in universal mail app
        TestCleanupWrapper cleanup;

         // Leak: CUIAWrapper reports as being leaked
        TestServices::ErrorHandlingHelper->IgnoreLeaksForTest();

        ControlWithCustomAutomationPeer^ customControl;
        auto focusChangeEvent = std::make_shared<Event>();

        Automation::AutomationClient::UIAElementInfo uiaInfo;
        uiaInfo.m_Name = L"CustomControlName";
        uiaInfo.m_AutomationID = L"CustomControlId";
        wrl::ComPtr<AutomationClient::AutomationFocusChangeHandler> spAutomationFocusChangeHandler;
        bool eventFired = false;
        bool hasKeyboardFocus = false;

        RunOnUIThread([&]()
        {
            customControl = ref new ControlWithCustomAutomationPeer();
            xaml_automation::AutomationProperties::SetName(customControl, ref new Platform::String(uiaInfo.m_Name));
            xaml_automation::AutomationProperties::SetAutomationId(customControl, ref new Platform::String(uiaInfo.m_AutomationID));

            auto rootPanel = ref new xaml_controls::StackPanel();
            rootPanel->Children->Append(customControl);

            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            spAutomationFocusChangeHandler.Attach(new AutomationClient::AutomationFocusChangeHandler(spAutomationClientManager, focusChangeEvent, TreeScope_Subtree));
            spAutomationFocusChangeHandler->Init();
            spAutomationFocusChangeHandler->AttachEventHandler();
        });

        xaml_automation_peers::AutomationPeer^ ap; // need the peer to live longer than the RunOnUIThread lambda
        RunOnUIThread([&]()
        {
            ap = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(customControl);

            spAutomationFocusChangeHandler->focusChangedCallback = [ap, &eventFired, &hasKeyboardFocus]()
            {
                eventFired = true;
                hasKeyboardFocus = ap->HasKeyboardFocus();
                LOG_OUTPUT(L"AutomationFocusChanged event raised. AutomationPeer HasKeyboardFocus = %d", hasKeyboardFocus);
            };

            ap->SetFocus();
        });
        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            if (!eventFired)
            {
                spAutomationFocusChangeHandler->Confirm();
            }

            VERIFY_IS_TRUE(hasKeyboardFocus, L"The AutomationPeer should have focus when its focus changed event is raised.");
        });

        RunOnUIThread([&]()
        {
            // There can be an issue with the order of event as we shut down.  As we shut down the test, we end up firing another
            // another focus event and if that gets processed after we have destructed the tree (and the corresponding automation
            // peer), the handler will attempt to access the now destructed peer.  So remove the event handler before we exit.
            spAutomationFocusChangeHandler->focusChangedCallback = nullptr;
        });
    }

    void RegressionTests::ValidateAutomationFocus(Automation::AutomationClient::UIAElementInfo uiaInfo, wrl::ComPtr<AutomationClient::AutomationFocusChangeHandler> spAutomationFocusChangeHandler, bool waitingFocusChange)
    {
        // Gets automation properties from the UIAElemenInfo and the AutomationFocusChangeHandler to validate focus is on the provided UIAElement
        wrl::ComPtr<IUIAutomationElement> spUIAutomationElement;
        wrl::ComPtr<IUIAutomation> spUIAutomation;

        auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);

        spAutomationClientManager->GetAutomation(&spUIAutomation);
        spAutomationClientManager->GetCurrentUIAutomationElement(&spUIAutomationElement);

        if (waitingFocusChange)
        {
            spAutomationFocusChangeHandler->Confirm();
        }

        Common::AutoVariant autoVar;
        Platform::String^ buttonName = nullptr;
        Platform::String^ focusedElementName = nullptr;

        spUIAutomationElement->GetCurrentPropertyValue(UIA_NamePropertyId, autoVar.ReleaseAndGetAddressOf());
        buttonName = UIAutomationHelper::StringFromVariant(autoVar.Storage());

        spAutomationFocusChangeHandler->GetLastFocusedElement()->GetCurrentPropertyValue(UIA_NamePropertyId, autoVar.ReleaseAndGetAddressOf());
        focusedElementName = UIAutomationHelper::StringFromVariant(autoVar.Storage());

        VERIFY_ARE_EQUAL(buttonName, focusedElementName);
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Automation::Regression
