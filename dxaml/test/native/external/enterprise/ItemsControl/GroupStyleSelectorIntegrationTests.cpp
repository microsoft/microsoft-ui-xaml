// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "GroupStyleSelectorIntegrationTests.h"
#include <SafeEventRegistration.h>
#include <XamlTailored.h>
#include <TestEvent.h>
#include <TreeHelper.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

#define XAML_NAMESPACES L"xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Enterprise { namespace ItemsControl {

    // Chooses a GroupStyle from the first item of the group ("a*" or "b*"); defers to the base class otherwise.
    ref class FirstItemGroupStyleSelector sealed : public xaml_controls::GroupStyleSelector
    {
    internal:
        FirstItemGroupStyleSelector(xaml_controls::GroupStyle^ styleA, xaml_controls::GroupStyle^ styleB)
            : m_styleA(styleA), m_styleB(styleB)
        {
            m_calls = ref new Platform::Collections::Vector<Platform::String^>();
        }

        // One entry per call: "<first item of the group>@<level>", or "?@<level>" for a non-group argument.
        property Platform::Collections::Vector<Platform::String^>^ Calls
        {
            Platform::Collections::Vector<Platform::String^>^ get() { return m_calls; }
        }

    protected:
        xaml_controls::GroupStyle^ SelectGroupStyleCore(Platform::Object^ group, unsigned int level) override
        {
            std::wstring firstItem = L"?";
            auto collectionViewGroup = dynamic_cast<xaml_data::ICollectionViewGroup^>(group);
            if (collectionViewGroup && collectionViewGroup->GroupItems->Size > 0)
            {
                firstItem = safe_cast<Platform::String^>(collectionViewGroup->GroupItems->GetAt(0))->Data();
            }
            m_calls->Append(ref new Platform::String((firstItem + L"@" + std::to_wstring(level)).c_str()));

            if (firstItem.size() > 0 && firstItem[0] == L'a')
            {
                return m_styleA;
            }
            if (firstItem.size() > 0 && firstItem[0] == L'b')
            {
                return m_styleB;
            }
            return GroupStyleSelector::SelectGroupStyleCore(group, level);
        }

    private:
        xaml_controls::GroupStyle^ m_styleA;
        xaml_controls::GroupStyle^ m_styleB;
        Platform::Collections::Vector<Platform::String^>^ m_calls;
    };

    namespace
    {
        Platform::Collections::Vector<Platform::Object^>^ MakeGroups()
        {
            auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
            const std::vector<std::vector<const wchar_t*>> content = { { L"a0", L"a1" }, { L"b0" }, { L"c0", L"c1" } };
            for (const auto& items : content)
            {
                auto group = ref new Platform::Collections::Vector<Platform::Object^>();
                for (auto item : items)
                {
                    group->Append(ref new Platform::String(item));
                }
                groups->Append(group);
            }
            return groups;
        }

        xaml_controls::GroupStyle^ MakeGroupStyle(const wchar_t* headerText)
        {
            auto style = ref new xaml_controls::GroupStyle();
            style->HeaderTemplate = safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(ref new Platform::String(
                (std::wstring(L"<DataTemplate " XAML_NAMESPACES L"><TextBlock Text='") + headerText + L"'/></DataTemplate>").c_str())));
            return style;
        }

        // Loads a grouped ListView whose GroupStyle collection holds one 'header-fallback' style, applying the given
        // selector. The legacy StackPanel items panel gives every group a GroupItem; ItemsStackPanel gives every
        // group a ListViewHeaderItem.
        xaml_controls::ListView^ LoadList(xaml_controls::GroupStyleSelector^ selector, bool modernPanel = false)
        {
            xaml_controls::ListView^ list = nullptr;
            auto loadedEvent = std::make_shared<Event>();
            auto loadedRegistration = CreateSafeEventRegistration(xaml::FrameworkElement, Loaded);
            RunOnUIThread([&]()
            {
                try
                {
                    auto root = safe_cast<xaml::FrameworkElement^>(xaml_markup::XamlReader::Load(ref new Platform::String((std::wstring(
                        L"<Grid " XAML_NAMESPACES L" Width='400' Height='500'>"
                        L"  <Grid.Resources><CollectionViewSource x:Name='cvs'/></Grid.Resources>"
                        L"  <ListView x:Name='list' ItemsSource='{Binding Source={StaticResource cvs}}'>"
                        L"    <ListView.ItemsPanel><ItemsPanelTemplate>") + (modernPanel ? L"<ItemsStackPanel/>" : L"<StackPanel/>") + L"</ItemsPanelTemplate></ListView.ItemsPanel>"
                        L"    <ListView.GroupStyle>"
                        L"      <GroupStyle><GroupStyle.HeaderTemplate><DataTemplate><TextBlock Text='header-fallback'/></DataTemplate></GroupStyle.HeaderTemplate></GroupStyle>"
                        L"    </ListView.GroupStyle>"
                        L"  </ListView>"
                        L"</Grid>").c_str())));
                    auto cvs = safe_cast<xaml_data::CollectionViewSource^>(root->FindName(L"cvs"));
                    cvs->Source = MakeGroups();
                    cvs->IsSourceGrouped = true;
                    list = safe_cast<xaml_controls::ListView^>(root->FindName(L"list"));
                    list->GroupStyleSelector = selector;
                    loadedRegistration.Attach(root, [loadedEvent]() { loadedEvent->Set(); });
                    TestServices::WindowHelper->WindowContent = root;
                }
                catch (Platform::Exception^ e)
                {
                    // A load failure must fail the test (the Loaded wait times out), not escape the UI-thread callback.
                    LOG_OUTPUT(L"Loading the test content failed: 0x%08x", e->HResult);
                }
            });
            loadedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            return list;
        }

        // Must run on the UI thread. Header text ("header-*") shown inside the element.
        std::wstring GetHeaderText(xaml::FrameworkElement^ element)
        {
            std::wstring header;
            auto textBlocks = ref new Platform::Collections::Vector<xaml_controls::TextBlock^>();
            TreeHelper::GetVisualChildrenByType<xaml_controls::TextBlock>(element, textBlocks);
            for (xaml_controls::TextBlock^ textBlock : textBlocks)
            {
                std::wstring text = textBlock->Text->Data();
                if (text.rfind(L"header-", 0) == 0)
                {
                    header += text;
                }
            }
            return header;
        }

        // Must run on the UI thread. Header text ("header-*") shown by each GroupItem, in layout order.
        std::vector<std::wstring> GetGroupHeaderTexts(xaml_controls::ListView^ list)
        {
            std::vector<std::wstring> headers;
            auto groupItems = ref new Platform::Collections::Vector<xaml_controls::GroupItem^>();
            TreeHelper::GetVisualChildrenByType<xaml_controls::GroupItem>(list, groupItems);
            for (xaml_controls::GroupItem^ groupItem : groupItems)
            {
                headers.push_back(GetHeaderText(groupItem));
            }
            return headers;
        }
    }

    bool GroupStyleSelectorIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool GroupStyleSelectorIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool GroupStyleSelectorIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void GroupStyleSelectorIntegrationTests::DerivedGroupStyleSelectorChoosesHeaderPerGroup()
    {
        TestCleanupWrapper cleanup;
        FirstItemGroupStyleSelector^ selector = nullptr;
        RunOnUIThread([&]()
        {
            selector = ref new FirstItemGroupStyleSelector(MakeGroupStyle(L"header-A"), MakeGroupStyle(L"header-B"));
        });
        auto list = LoadList(selector, true /*modernPanel*/);

        RunOnUIThread([&]()
        {
            // Groups: a0 a1 | b0 | c0 c1. Each group's header comes from the style chosen for that group; the
            // group the selector declines (base result null) uses the GroupStyle collection.
            const int firstItemOfGroup[] = { 0, 2, 3 };
            const wchar_t* expectedHeaders[] = { L"header-A", L"header-B", L"header-fallback" };
            for (int group = 0; group < 3; ++group)
            {
                auto container = list->ContainerFromIndex(firstItemOfGroup[group]);
                auto header = dynamic_cast<xaml::FrameworkElement^>(container ? list->GroupHeaderContainerFromItemContainer(container) : nullptr);
                VERIFY_IS_NOT_NULL(header);
                if (header)
                {
                    VERIFY_ARE_EQUAL(std::wstring(expectedHeaders[group]), GetHeaderText(header));
                }
            }

            // The selector was asked for each group at level 0 with its CollectionViewGroup; any other call is
            // the panel asking at level 0 without a group.
            bool sawA = false, sawB = false, sawC = false;
            for (Platform::String^ call : selector->Calls)
            {
                const std::wstring entry = call->Data();
                LOG_OUTPUT(L"SelectGroupStyleCore(%s)", entry.c_str());
                VERIFY_IS_TRUE(entry == L"?@0" || entry == L"a0@0" || entry == L"b0@0" || entry == L"c0@0");
                sawA = sawA || entry == L"a0@0";
                sawB = sawB || entry == L"b0@0";
                sawC = sawC || entry == L"c0@0";
            }
            VERIFY_IS_TRUE(sawA && sawB && sawC);

            // Calling the selector directly runs the same override.
            const unsigned int callsBefore = selector->Calls->Size;
            VERIFY_IS_NULL(selector->SelectGroupStyle(ref new Platform::String(L"not a group"), 2));
            VERIFY_ARE_EQUAL(callsBefore + 1, selector->Calls->Size);
            VERIFY_ARE_EQUAL(Platform::StringReference(L"?@2"), selector->Calls->GetAt(callsBefore));
        });
    }

    void GroupStyleSelectorIntegrationTests::BaseGroupStyleSelectorSelectsNothing()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::GroupStyleSelector^ selector = nullptr;
        RunOnUIThread([&]()
        {
            selector = ref new xaml_controls::GroupStyleSelector();
            VERIFY_ARE_EQUAL(Platform::StringReference(L"Microsoft.UI.Xaml.Controls.GroupStyleSelector"), selector->GetType()->FullName);
            VERIFY_IS_NULL(selector->SelectGroupStyle(nullptr, 0));
            VERIFY_IS_NULL(selector->SelectGroupStyle(ref new Platform::String(L"group"), 5));

            // Every interface the selector reports is queryable.
            ULONG iidCount = 0;
            IID* iids = nullptr;
            auto inspectable = reinterpret_cast<IInspectable*>(selector);
            VERIFY_SUCCEEDED(inspectable->GetIids(&iidCount, &iids));
            auto freeIids = wil::scope_exit([&]() { ::CoTaskMemFree(iids); });
            VERIFY_IS_GREATER_THAN(iidCount, static_cast<ULONG>(0));
            for (ULONG i = 0; i < iidCount; ++i)
            {
                Microsoft::WRL::ComPtr<IUnknown> queried;
                VERIFY_SUCCEEDED(inspectable->QueryInterface(iids[i], reinterpret_cast<void**>(queried.GetAddressOf())));
            }
        });
        auto list = LoadList(selector);

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(selector, list->GroupStyleSelector));
            const auto headers = GetGroupHeaderTexts(list);
            VERIFY_ARE_EQUAL(3u, static_cast<unsigned int>(headers.size()));
            for (const auto& header : headers)
            {
                VERIFY_ARE_EQUAL(std::wstring(L"header-fallback"), header);
            }
        });
    }

} } } } } }
