// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ItemsControlPublicApiCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <SafeEventRegistration.h>
#include <TreeHelper.h>
#include <FocusTestHelper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <ControlHelper.h>
#include "ItemsControlApiCoverageHelpers.h"

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using namespace ItemsControlApiCoverageHelpers;

#define XAML_NAMESPACES L"xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"

namespace ItemsControlPublicApiCoverage
{
    // Never treats an item as its own container, generates Border containers when borderContainers is set (the default
    // ContentPresenter otherwise), and records the OnGroupStyleSelectorChanged arguments before calling the base implementation.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class ContainerOverrideItemsControl sealed : public xaml_controls::ItemsControl
    {
    internal:
        ContainerOverrideItemsControl(bool borderContainers) : m_borderContainers(borderContainers) {}

        int m_selectorChangedCount = 0;
        xaml_controls::GroupStyleSelector^ m_oldSelector;
        xaml_controls::GroupStyleSelector^ m_newSelector;

    protected:
        bool IsItemItsOwnContainerOverride(Platform::Object^) override
        {
            return false;
        }

        xaml::DependencyObject^ GetContainerForItemOverride() override
        {
            if (m_borderContainers)
            {
                return ref new xaml_controls::Border();
            }
            return __super::GetContainerForItemOverride();
        }

        void OnGroupStyleSelectorChanged(xaml_controls::GroupStyleSelector^ oldSelector, xaml_controls::GroupStyleSelector^ newSelector) override
        {
            ++m_selectorChangedCount;
            m_oldSelector = oldSelector;
            m_newSelector = newSelector;
            __super::OnGroupStyleSelectorChanged(oldSelector, newSelector);
        }

    private:
        bool m_borderContainers;
    };
}

namespace
{
    template <typename T>
    T^ LoadXaml(const wchar_t* markup)
    {
        auto element = safe_cast<T^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup)));
        VERIFY_IS_NOT_NULL(element);
        return element;
    }

    void EnsureFocusedWindow()
    {
        if (!TestServices::Utilities->IsOneCore && !TestServices::WindowHelper->IsFocusedWindow)
        {
            TestServices::WindowHelper->RestoreForegroundWindow();
            TestServices::WindowHelper->WaitForIdle();
        }
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ItemsControl {

    bool ItemsControlPublicApiCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ItemsControlPublicApiCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ItemsControlPublicApiCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ItemsControlPublicApiCoverageIntegrationTests::MappingApisOnFreshAndForeignInputs()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ListView^ listView = nullptr;

        RunOnUIThread([&]()
        {
            listView = ref new xaml_controls::ListView();
            listView->ItemsSource = MakeStrings(L"Item ", 3);
            TestServices::WindowHelper->WindowContent = listView;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto foreign = ref new xaml_controls::Border();

            LOG_OUTPUT(L"Each query runs on a new ItemsControl whose Items collection was never accessed.");
            {
                // An element that is not a container of this ItemsControl maps to DependencyProperty.UnsetValue.
                auto itemsControl = ref new xaml_controls::ItemsControl();
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(xaml::DependencyProperty::UnsetValue, itemsControl->ItemFromContainer(foreign)));
                VERIFY_ARE_EQUAL(0u, itemsControl->Items->Size);
            }
            {
                auto itemsControl = ref new xaml_controls::ItemsControl();
                VERIFY_IS_NULL(itemsControl->ContainerFromItem(ref new Platform::String(L"x")));
                VERIFY_ARE_EQUAL(0u, itemsControl->Items->Size);
            }
            {
                auto itemsControl = ref new xaml_controls::ItemsControl();
                VERIFY_ARE_EQUAL(-1, itemsControl->IndexFromContainer(foreign));
                VERIFY_ARE_EQUAL(0u, itemsControl->Items->Size);
            }
            {
                auto itemsControl = ref new xaml_controls::ItemsControl();
                VERIFY_IS_NULL(itemsControl->ContainerFromIndex(0));
                VERIFY_ARE_EQUAL(0u, itemsControl->Items->Size);
            }
            {
                // Verified: no header container is returned for a container the ItemsControl does not own (a null result or a
                // failure). Product behaviour: ItemsControl::GroupHeaderContainerFromItemContainerImpl asks the items host for its
                // group-header mapping, which only modern panels (ItemsStackPanel/ItemsWrapGrid) provide, and fails with E_UNEXPECTED
                // instead of returning null without one; E_UNEXPECTED is the only failure accepted. Once fixed, drop the try/catch.
                DisableErrorReportingScopeGuard errorReportingGuard;
                auto itemsControl = ref new xaml_controls::ItemsControl();
                xaml::DependencyObject^ headerContainer = nullptr;
                try
                {
                    headerContainer = itemsControl->GroupHeaderContainerFromItemContainer(foreign);
                }
                catch (Platform::Exception^ e)
                {
                    LOG_OUTPUT(L"GroupHeaderContainerFromItemContainer failed with 0x%08x.", e->HResult);
                    VERIFY_ARE_EQUAL(static_cast<int>(E_UNEXPECTED), e->HResult);
                }
                VERIFY_IS_NULL(headerContainer);
                VERIFY_ARE_EQUAL(0u, itemsControl->Items->Size);
            }

            LOG_OUTPUT(L"Static owner lookups.");
            auto panel = listView->ItemsPanelRoot;
            VERIFY_IS_NOT_NULL(panel);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(listView, xaml_controls::ItemsControl::GetItemsOwner(panel)));
            VERIFY_IS_NULL(xaml_controls::ItemsControl::GetItemsOwner(ref new xaml_controls::StackPanel()));
            VERIFY_IS_NULL(xaml_controls::ItemsControl::GetItemsOwner(ref new xaml_controls::Button()));
            {
                DisableErrorReportingScopeGuard errorReportingGuard;
                VERIFY_THROWS_WINRT(xaml_controls::ItemsControl::GetItemsOwner(nullptr), Platform::InvalidArgumentException^);
            }

            auto container = listView->ContainerFromIndex(1);
            VERIFY_IS_NOT_NULL(container);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(listView, xaml_controls::ItemsControl::ItemsControlFromItemContainer(container)));
            VERIFY_IS_NULL(xaml_controls::ItemsControl::ItemsControlFromItemContainer(ref new xaml_media::SolidColorBrush()));
        });
    }

    void ItemsControlPublicApiCoverageIntegrationTests::NestedTemplateItemsPresenterResolvesItemsOwner()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ItemsControl^ itemsControl = nullptr;

        RunOnUIThread([&]()
        {
            // The ItemsPresenter's templated parent is the inner ContentControl, not the ItemsControl.
            itemsControl = LoadXaml<xaml_controls::ItemsControl>(
                L"<ItemsControl " XAML_NAMESPACES L" Width='200' Height='200' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"  <ItemsControl.Template>"
                L"    <ControlTemplate TargetType='ItemsControl'>"
                L"      <ContentControl IsTabStop='False' HorizontalContentAlignment='Stretch' VerticalContentAlignment='Stretch'>"
                L"        <ContentControl.Template>"
                L"          <ControlTemplate TargetType='ContentControl'><ItemsPresenter/></ControlTemplate>"
                L"        </ContentControl.Template>"
                L"      </ContentControl>"
                L"    </ControlTemplate>"
                L"  </ItemsControl.Template>"
                L"</ItemsControl>");
            TestServices::WindowHelper->WindowContent = itemsControl;
        });
        TestServices::WindowHelper->WaitForIdle();
        if (itemsControl == nullptr)
        {
            return;
        }

        RunOnUIThread([&]()
        {
            auto presenter = TreeHelper::GetVisualChildByType<xaml_controls::ItemsPresenter>(itemsControl);
            VERIFY_IS_NOT_NULL(presenter);
            auto panel = itemsControl->ItemsPanelRoot;
            VERIFY_IS_NOT_NULL(panel);
            if (presenter == nullptr || panel == nullptr)
            {
                return;
            }
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(presenter, xaml_media::VisualTreeHelper::GetParent(panel)));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(itemsControl, xaml_controls::ItemsControl::GetItemsOwner(panel)));
            VERIFY_ARE_EQUAL(0u, panel->Children->Size);

            itemsControl->Items->Append(ref new Platform::String(L"first"));
            itemsControl->Items->Append(ref new Platform::String(L"second"));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto panel = itemsControl->ItemsPanelRoot;
            VERIFY_IS_NOT_NULL(panel);
            if (panel == nullptr)
            {
                return;
            }
            VERIFY_ARE_EQUAL(2u, panel->Children->Size);
            if (panel->Children->Size < 2)
            {
                return;
            }
            auto container = itemsControl->ContainerFromIndex(1);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(panel->Children->GetAt(1), container));
            VerifyStringValue(L"second", itemsControl->ItemFromContainer(container));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(itemsControl, xaml_controls::ItemsControl::ItemsControlFromItemContainer(container)));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(itemsControl, xaml_controls::ItemsControl::GetItemsOwner(panel)));
        });
    }

    void ItemsControlPublicApiCoverageIntegrationTests::SubclassedItemsControlContainerOverrides()
    {
        TestCleanupWrapper cleanup;
        ItemsControlPublicApiCoverage::ContainerOverrideItemsControl^ itemsControl = nullptr;
        ItemsControlPublicApiCoverage::ContainerOverrideItemsControl^ borderItemsControl = nullptr;
        xaml::DataTemplate^ itemTemplate = nullptr;
        xaml_controls::DataTemplateSelector^ templateSelector = nullptr;
        xaml_controls::TextBlock^ firstItem = nullptr;
        xaml_controls::ContentPresenter^ firstContainer = nullptr;

        RunOnUIThread([&]()
        {
            itemsControl = ref new ItemsControlPublicApiCoverage::ContainerOverrideItemsControl(false /*borderContainers*/);
            itemTemplate = safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(
                L"<DataTemplate " XAML_NAMESPACES L"><Grid/></DataTemplate>"));
            templateSelector = ref new xaml_controls::DataTemplateSelector();
            itemsControl->ItemTemplate = itemTemplate;
            itemsControl->ItemTemplateSelector = templateSelector;
            firstItem = ref new xaml_controls::TextBlock();
            firstItem->Text = L"first";
            auto secondItem = ref new xaml_controls::TextBlock();
            secondItem->Text = L"second";
            itemsControl->Items->Append(firstItem);
            itemsControl->Items->Append(secondItem);

            borderItemsControl = ref new ItemsControlPublicApiCoverage::ContainerOverrideItemsControl(true /*borderContainers*/);
            borderItemsControl->Items->Append(ref new Platform::String(L"border"));

            // App-derived controls are hosted in a panel; the test window host does not accept them as its direct content.
            auto root = ref new xaml_controls::StackPanel();
            root->Children->Append(itemsControl);
            root->Children->Append(borderItemsControl);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto panel = itemsControl->ItemsPanelRoot;
            auto borderPanel = borderItemsControl->ItemsPanelRoot;
            VERIFY_IS_NOT_NULL(panel);
            VERIFY_IS_NOT_NULL(borderPanel);
            if (panel == nullptr || borderPanel == nullptr)
            {
                return;
            }
            VERIFY_ARE_EQUAL(2u, panel->Children->Size);
            VERIFY_ARE_EQUAL(1u, borderPanel->Children->Size);

            firstContainer = dynamic_cast<xaml_controls::ContentPresenter^>(itemsControl->ContainerFromIndex(0));
            VERIFY_IS_NOT_NULL(firstContainer);
            auto border = dynamic_cast<xaml_controls::Border^>(borderItemsControl->ContainerFromIndex(0));
            VERIFY_IS_NOT_NULL(border);
            if (firstContainer == nullptr || border == nullptr)
            {
                return;
            }
            LOG_OUTPUT(L"An element item that is not its own container is hosted by a prepared ContentPresenter.");
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(firstItem, firstContainer->Content));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(itemTemplate, firstContainer->ContentTemplate));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(templateSelector, firstContainer->ContentTemplateSelector));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(firstContainer, itemsControl->ContainerFromItem(firstItem)));

            LOG_OUTPUT(L"A container that is neither a ContentPresenter nor a ContentControl is not filled by the base preparation.");
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(border, borderPanel->Children->GetAt(0)));
            VERIFY_IS_NULL(border->Child);
            VerifyStringValue(L"border", borderItemsControl->ItemFromContainer(border));
            VERIFY_ARE_EQUAL(0, borderItemsControl->IndexFromContainer(border));

            LOG_OUTPUT(L"OnGroupStyleSelectorChanged receives the old and the new selector.");
            auto groupStyleSelector = ref new xaml_controls::GroupStyleSelector();
            itemsControl->GroupStyleSelector = groupStyleSelector;
            VERIFY_ARE_EQUAL(1, itemsControl->m_selectorChangedCount);
            VERIFY_IS_NULL(itemsControl->m_oldSelector);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(groupStyleSelector, itemsControl->m_newSelector));
            itemsControl->GroupStyleSelector = nullptr;
            VERIFY_ARE_EQUAL(2, itemsControl->m_selectorChangedCount);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(groupStyleSelector, itemsControl->m_oldSelector));
            VERIFY_IS_NULL(itemsControl->m_newSelector);

            itemsControl->Items->Clear();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto panel = itemsControl->ItemsPanelRoot;
            VERIFY_IS_NOT_NULL(panel);
            if (panel != nullptr)
            {
                VERIFY_ARE_EQUAL(0u, panel->Children->Size);
            }
            if (firstContainer != nullptr)
            {
                LOG_OUTPUT(L"Clearing the generated ContentPresenter of an element item resets its template and selector.");
                VERIFY_IS_NULL(firstContainer->ContentTemplateSelector);
                VERIFY_IS_NULL(firstContainer->ContentTemplate);
            }
            firstContainer = nullptr;
            firstItem = nullptr;
            templateSelector = nullptr;
            itemTemplate = nullptr;
            borderItemsControl = nullptr;
            itemsControl = nullptr;
        });
    }

    void ItemsControlPublicApiCoverageIntegrationTests::ModernPanelItemsControlGroupHeadersAndCacheWindow()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ItemsControl^ itemsControl = nullptr;
        xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        xaml_controls::ItemsStackPanel^ panel = nullptr;
        const int groupCount = 20;
        const int itemsPerGroup = 10;
        const int lastIndex = groupCount * itemsPerGroup - 1;
        // CacheLength is the total cache in viewports, half before and half after the viewport: 300px + 2 * 150px = 600px.
        // That window touches at most 600 / 30 + 1 = 21 items of 30px; the default CacheLength (4) would realize about 50.
        const int maxCachedItems = 21;

        RunOnUIThread([&]()
        {
            itemsControl = LoadXaml<xaml_controls::ItemsControl>(
                L"<ItemsControl " XAML_NAMESPACES L" Width='200' Height='300' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"  <ItemsControl.Template>"
                L"    <ControlTemplate TargetType='ItemsControl'><ScrollViewer><ItemsPresenter/></ScrollViewer></ControlTemplate>"
                L"  </ItemsControl.Template>"
                L"  <ItemsControl.ItemsPanel><ItemsPanelTemplate><ItemsStackPanel CacheLength='1'/></ItemsPanelTemplate></ItemsControl.ItemsPanel>"
                L"  <ItemsControl.ItemTemplate><DataTemplate><TextBlock Height='30' Text='{Binding}'/></DataTemplate></ItemsControl.ItemTemplate>"
                L"  <ItemsControl.GroupStyle>"
                L"    <GroupStyle><GroupStyle.HeaderTemplate><DataTemplate><TextBlock Height='40' Text='header'/></DataTemplate></GroupStyle.HeaderTemplate></GroupStyle>"
                L"  </ItemsControl.GroupStyle>"
                L"</ItemsControl>");
            auto source = ref new xaml_data::CollectionViewSource();
            source->IsSourceGrouped = true;
            source->Source = MakeGroups(groupCount, itemsPerGroup);
            itemsControl->ItemsSource = source->View;
            TestServices::WindowHelper->WindowContent = itemsControl;
        });
        TestServices::WindowHelper->WaitForIdle();
        if (itemsControl == nullptr)
        {
            return;
        }

        RunOnUIThread([&]()
        {
            scrollViewer = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(itemsControl);
            panel = dynamic_cast<xaml_controls::ItemsStackPanel^>(itemsControl->ItemsPanelRoot);
            VERIFY_IS_NOT_NULL(scrollViewer);
            VERIFY_IS_NOT_NULL(panel);
            VERIFY_ARE_EQUAL(static_cast<unsigned int>(lastIndex + 1), itemsControl->Items->Size);

            auto firstContainer = dynamic_cast<xaml_controls::ContentPresenter^>(itemsControl->ContainerFromIndex(0));
            VERIFY_IS_NOT_NULL(firstContainer);
            if (firstContainer == nullptr)
            {
                return;
            }
            VerifyStringValue(L"g0-0", itemsControl->ItemFromContainer(firstContainer));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(firstContainer, itemsControl->ContainerFromItem(itemsControl->Items->GetAt(0))));

            LOG_OUTPUT(L"The default group header container is a focusable ContentControl that shows system focus visuals.");
            auto firstHeader = dynamic_cast<xaml_controls::ContentControl^>(itemsControl->GroupHeaderContainerFromItemContainer(firstContainer));
            VERIFY_IS_NOT_NULL(firstHeader);
            if (firstHeader == nullptr)
            {
                return;
            }
            VERIFY_IS_TRUE(firstHeader->UseSystemFocusVisuals);
            VERIFY_IS_TRUE(firstHeader->IsTabStop);

            auto lastOfFirstGroup = itemsControl->ContainerFromIndex(itemsPerGroup - 1);
            auto firstOfSecondGroup = itemsControl->ContainerFromIndex(itemsPerGroup);
            VERIFY_IS_NOT_NULL(lastOfFirstGroup);
            VERIFY_IS_NOT_NULL(firstOfSecondGroup);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(firstHeader, itemsControl->GroupHeaderContainerFromItemContainer(lastOfFirstGroup)));
            auto secondHeader = itemsControl->GroupHeaderContainerFromItemContainer(firstOfSecondGroup);
            VERIFY_IS_NOT_NULL(secondHeader);
            VERIFY_IS_FALSE(ControlHelper::AreSameObject(firstHeader, secondHeader));
        });
        if (scrollViewer == nullptr || panel == nullptr)
        {
            return;
        }

        LOG_OUTPUT(L"Scrolling to the end (bounded number of attempts while the extent estimate settles).");
        bool lastRealized = false;
        for (int attempt = 0; attempt < 4 && !lastRealized; attempt++)
        {
            RunOnUIThread([&]()
            {
                lastRealized = itemsControl->ContainerFromIndex(lastIndex) != nullptr &&
                    scrollViewer->VerticalOffset >= scrollViewer->ScrollableHeight - 1;
                LOG_OUTPUT(L"Offset %f of %f (viewport %f), realized children %u, cache indices %d..%d.",
                    scrollViewer->VerticalOffset, scrollViewer->ScrollableHeight, scrollViewer->ViewportHeight, panel->Children->Size,
                    panel->FirstCacheIndex, panel->LastCacheIndex);
                if (!lastRealized)
                {
                    scrollViewer->ChangeView(nullptr, scrollViewer->ScrollableHeight, nullptr, true /*disableAnimation*/);
                }
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"At the end: offset %f of %f, cache indices %d..%d, visible indices %d..%d.",
                scrollViewer->VerticalOffset, scrollViewer->ScrollableHeight, panel->FirstCacheIndex, panel->LastCacheIndex,
                panel->FirstVisibleIndex, panel->LastVisibleIndex);
            // Re-evaluate after the last ChangeView so that every scroll attempt counts.
            lastRealized = itemsControl->ContainerFromIndex(lastIndex) != nullptr &&
                scrollViewer->VerticalOffset >= scrollViewer->ScrollableHeight - 1;
            VERIFY_IS_TRUE(lastRealized);
            VERIFY_ARE_EQUAL(lastIndex, panel->LastVisibleIndex);
            VERIFY_ARE_EQUAL(lastIndex, panel->LastCacheIndex);
            VERIFY_IS_LESS_THAN_OR_EQUAL(panel->LastCacheIndex - panel->FirstCacheIndex + 1, maxCachedItems);
            // Containers scrolled out of the cache window are recycled: the panel holds the cached items, the headers of their
            // groups and at most a few elements awaiting reuse, not every container realized on the way down.
            const int cachedItems = panel->LastCacheIndex - panel->FirstCacheIndex + 1;
            const int cachedHeaders = panel->LastCacheIndex / itemsPerGroup - panel->FirstCacheIndex / itemsPerGroup + 1;
            // The bound is the cache window + its group headers + a small recycle slack (independent of the recycle pool
            // size); an implementation that does not recycle realizes far more (41 children where the window holds 21).
            const int recycleAllowance = 8;
            LOG_OUTPUT(L"Panel children %u for %d cached items and %d group headers.", panel->Children->Size, cachedItems, cachedHeaders);
            VERIFY_IS_LESS_THAN_OR_EQUAL(static_cast<int>(panel->Children->Size), cachedItems + cachedHeaders + recycleAllowance);
            auto lastContainer = itemsControl->ContainerFromIndex(lastIndex);
            VERIFY_IS_NOT_NULL(lastContainer);
            if (lastContainer == nullptr)
            {
                return;
            }
            VerifyStringValue(L"g19-9", itemsControl->ItemFromContainer(lastContainer));
            auto lastHeader = dynamic_cast<xaml_controls::ContentControl^>(itemsControl->GroupHeaderContainerFromItemContainer(lastContainer));
            VERIFY_IS_NOT_NULL(lastHeader);
            if (lastHeader != nullptr)
            {
                VERIFY_IS_TRUE(lastHeader->UseSystemFocusVisuals);
            }
            scrollViewer->ChangeView(nullptr, 0.0, nullptr, true /*disableAnimation*/);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Scrolling back to the start realizes the first item again (cache indices %d..%d).", panel->FirstCacheIndex, panel->LastCacheIndex);
            VERIFY_ARE_EQUAL(0, panel->FirstVisibleIndex);
            VERIFY_ARE_EQUAL(0, panel->FirstCacheIndex);
            VERIFY_IS_LESS_THAN_OR_EQUAL(panel->LastCacheIndex + 1, maxCachedItems);
            auto firstContainer = itemsControl->ContainerFromIndex(0);
            VERIFY_IS_NOT_NULL(firstContainer);
            if (firstContainer != nullptr)
            {
                VerifyStringValue(L"g0-0", itemsControl->ItemFromContainer(firstContainer));
            }
            panel = nullptr;
            scrollViewer = nullptr;
        });
    }

    void ItemsControlPublicApiCoverageIntegrationTests::TabIntoVirtualizedModernPanelItemsControl()
    {
        TestCleanupWrapper cleanup;
        EnsureFocusedWindow();

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::Button^ beforeButton = nullptr;
        xaml_controls::Button^ afterButton = nullptr;
        xaml_controls::ItemsControl^ emptyItemsControl = nullptr;
        xaml_controls::ItemsControl^ itemsControl = nullptr;
        const int lastIndex = 99;

        RunOnUIThread([&]()
        {
            // The ItemsControls keep their default template; the ItemsStackPanel virtualizes against the outer ScrollViewer.
            root = LoadXaml<xaml_controls::StackPanel>(
                L"<StackPanel " XAML_NAMESPACES L" Width='300' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"  <Button x:Name='beforeButton' Content='before' Tag='before'/>"
                L"  <ItemsControl x:Name='emptyItemsControl' IsTabStop='False'/>"
                L"  <ScrollViewer Height='250'>"
                L"    <ItemsControl x:Name='itemsControl' IsTabStop='False' TabNavigation='Local'>"
                L"      <ItemsControl.ItemsPanel><ItemsPanelTemplate><ItemsStackPanel CacheLength='1'/></ItemsPanelTemplate></ItemsControl.ItemsPanel>"
                L"      <ItemsControl.ItemTemplate><DataTemplate><Button Height='40' Content='{Binding}' Tag='{Binding}'/></DataTemplate></ItemsControl.ItemTemplate>"
                L"    </ItemsControl>"
                L"  </ScrollViewer>"
                L"  <Button x:Name='afterButton' Content='after' Tag='after'/>"
                L"</StackPanel>");
            beforeButton = safe_cast<xaml_controls::Button^>(root->FindName(L"beforeButton"));
            afterButton = safe_cast<xaml_controls::Button^>(root->FindName(L"afterButton"));
            emptyItemsControl = safe_cast<xaml_controls::ItemsControl^>(root->FindName(L"emptyItemsControl"));
            itemsControl = safe_cast<xaml_controls::ItemsControl^>(root->FindName(L"itemsControl"));
            itemsControl->ItemsSource = MakeStrings(L"", lastIndex + 1);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        if (itemsControl == nullptr)
        {
            return;
        }

        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(dynamic_cast<xaml_controls::ItemsStackPanel^>(itemsControl->ItemsPanelRoot));
            VERIFY_IS_NOT_NULL(itemsControl->ContainerFromIndex(0));
            LOG_OUTPUT(L"Precondition: the last item is not realized.");
            VERIFY_IS_NULL(itemsControl->ContainerFromIndex(lastIndex));

            VERIFY_IS_NULL(xaml_input::FocusManager::FindFirstFocusableElement(emptyItemsControl));
            auto firstFocusable = dynamic_cast<xaml_controls::Button^>(xaml_input::FocusManager::FindFirstFocusableElement(itemsControl));
            VERIFY_IS_NOT_NULL(firstFocusable);
            if (firstFocusable != nullptr)
            {
                VerifyStringValue(L"0", firstFocusable->Tag);
            }
        });

        LOG_OUTPUT(L"Shift+Tab from the button after the list lands on the last item.");
        FocusTestHelper::EnsureFocus(afterButton, xaml::FocusState::Keyboard);
        TestServices::KeyboardHelper->ShiftTab();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto focused = dynamic_cast<xaml_controls::Button^>(xaml_input::FocusManager::GetFocusedElement(root->XamlRoot));
            VERIFY_IS_NOT_NULL(focused);
            auto lastContainer = itemsControl->ContainerFromIndex(lastIndex);
            VERIFY_IS_NOT_NULL(lastContainer);
            if (focused == nullptr || lastContainer == nullptr)
            {
                return;
            }
            VerifyStringValue(L"99", focused->Tag);
            VERIFY_IS_TRUE(TreeHelper::IsAncestorOf(lastContainer, focused));
            LOG_OUTPUT(L"First item realized after Shift+Tab: %d", itemsControl->ContainerFromIndex(0) != nullptr);
        });

        LOG_OUTPUT(L"Tab from the button before the lists skips the empty ItemsControl and lands on the first item.");
        FocusTestHelper::EnsureFocus(beforeButton, xaml::FocusState::Keyboard);
        TestServices::KeyboardHelper->Tab();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto focused = dynamic_cast<xaml_controls::Button^>(xaml_input::FocusManager::GetFocusedElement(root->XamlRoot));
            VERIFY_IS_NOT_NULL(focused);
            auto firstContainer = itemsControl->ContainerFromIndex(0);
            VERIFY_IS_NOT_NULL(firstContainer);
            if (focused == nullptr || firstContainer == nullptr)
            {
                return;
            }
            VerifyStringValue(L"0", focused->Tag);
            VERIFY_IS_TRUE(TreeHelper::IsAncestorOf(firstContainer, focused));
        });
    }

    void ItemsControlPublicApiCoverageIntegrationTests::ItemsEventsDropDisconnectedHandlers()
    {
        TestCleanupWrapper cleanup;
        // The handlers that report a disconnected delegate originate errors while the list loads and selects.
        DisableErrorReportingScopeGuard errorReportingGuard;

        struct Counts
        {
            int disconnectedContainerContentChanging = 0;
            int containerContentChanging = 0;
            int disconnectedSingleSelectionChanged = 0;
            int disconnectedSelectionChanged = 0;
            int selectionChanged = 0;
            Platform::String^ lastAddedItem;
        };
        auto counts = std::make_shared<Counts>();
        xaml_controls::ListView^ listView = nullptr;
        wf::EventRegistrationToken containerContentChangingToken = {};
        wf::EventRegistrationToken selectionChangedToken = {};

        RunOnUIThread([&]()
        {
            listView = ref new xaml_controls::ListView();
            listView->Height = 300;
            listView->ItemsSource = MakeStrings(L"", 50);

            LOG_OUTPUT(L"Two ContainerContentChanging handlers; the first reports a disconnected delegate.");
            listView->ContainerContentChanging += ref new wf::TypedEventHandler<xaml_controls::ListViewBase^, xaml_controls::ContainerContentChangingEventArgs^>(
                [counts](xaml_controls::ListViewBase^, xaml_controls::ContainerContentChangingEventArgs^)
                {
                    ++counts->disconnectedContainerContentChanging;
                    throw ref new Platform::DisconnectedException();
                });
            containerContentChangingToken = listView->ContainerContentChanging += ref new wf::TypedEventHandler<xaml_controls::ListViewBase^, xaml_controls::ContainerContentChangingEventArgs^>(
                [counts](xaml_controls::ListViewBase^, xaml_controls::ContainerContentChangingEventArgs^)
                {
                    ++counts->containerContentChanging;
                });

            LOG_OUTPUT(L"A single SelectionChanged handler that reports a disconnected delegate.");
            listView->SelectionChanged += ref new xaml_controls::SelectionChangedEventHandler(
                [counts](Platform::Object^, xaml_controls::SelectionChangedEventArgs^)
                {
                    ++counts->disconnectedSingleSelectionChanged;
                    throw ref new Platform::DisconnectedException();
                });

            TestServices::WindowHelper->WindowContent = listView;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto panel = listView->ItemsPanelRoot;
            VERIFY_IS_NOT_NULL(panel);
            const int realizedContainers = panel != nullptr ? static_cast<int>(panel->Children->Size) : -1;
            LOG_OUTPUT(L"ContainerContentChanging raised %d times for %d realized containers.", counts->containerContentChanging, realizedContainers);
            LOG_OUTPUT(L"Each realized container was reported once, also after the first handler was dropped.");
            VERIFY_IS_GREATER_THAN(realizedContainers, 1);
            VERIFY_ARE_EQUAL(realizedContainers, counts->containerContentChanging);
            VERIFY_ARE_EQUAL(1, counts->disconnectedContainerContentChanging);
            auto secondContainer = dynamic_cast<xaml_controls::ListViewItem^>(listView->ContainerFromIndex(1));
            VERIFY_IS_NOT_NULL(secondContainer);
            if (secondContainer != nullptr)
            {
                VerifyStringValue(L"1", secondContainer->Content);
            }

            listView->SelectedIndex = 1;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { listView->SelectedIndex = 2; });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, counts->disconnectedSingleSelectionChanged);
            VERIFY_ARE_EQUAL(2, listView->SelectedIndex);
            VerifyStringValue(L"2", listView->SelectedItem);

            LOG_OUTPUT(L"Two SelectionChanged handlers; the first reports a disconnected delegate.");
            listView->SelectionChanged += ref new xaml_controls::SelectionChangedEventHandler(
                [counts](Platform::Object^, xaml_controls::SelectionChangedEventArgs^)
                {
                    ++counts->disconnectedSelectionChanged;
                    throw ref new Platform::DisconnectedException();
                });
            selectionChangedToken = listView->SelectionChanged += ref new xaml_controls::SelectionChangedEventHandler(
                [counts](Platform::Object^, xaml_controls::SelectionChangedEventArgs^ args)
                {
                    ++counts->selectionChanged;
                    counts->lastAddedItem = args->AddedItems->Size == 1 ? dynamic_cast<Platform::String^>(args->AddedItems->GetAt(0)) : nullptr;
                });
            listView->SelectedIndex = 3;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, counts->disconnectedSelectionChanged);
            VERIFY_ARE_EQUAL(1, counts->selectionChanged);
            VERIFY_ARE_EQUAL(ref new Platform::String(L"3"), counts->lastAddedItem);
            listView->SelectedIndex = 4;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, counts->disconnectedSelectionChanged);
            VERIFY_ARE_EQUAL(2, counts->selectionChanged);
            VERIFY_ARE_EQUAL(ref new Platform::String(L"4"), counts->lastAddedItem);
            VERIFY_ARE_EQUAL(1, counts->disconnectedSingleSelectionChanged);
            VERIFY_ARE_EQUAL(1, counts->disconnectedContainerContentChanging);
            VERIFY_ARE_EQUAL(4, listView->SelectedIndex);

            listView->ContainerContentChanging -= containerContentChangingToken;
            listView->SelectionChanged -= selectionChangedToken;
        });
    }

    void ItemsControlPublicApiCoverageIntegrationTests::TabWithinListViewTemplateWithoutItemsPresenter()
    {
        TestCleanupWrapper cleanup;
        EnsureFocusedWindow();

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::ListView^ listView = nullptr;
        xaml_controls::Button^ firstButton = nullptr;
        xaml_controls::Button^ secondButton = nullptr;
        xaml_controls::Button^ afterButton = nullptr;

        RunOnUIThread([&]()
        {
            // The template replaces the ItemsPresenter by two buttons; the ListView keeps its default TabNavigation (Once).
            root = LoadXaml<xaml_controls::StackPanel>(
                L"<StackPanel " XAML_NAMESPACES L" Width='300' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"  <ListView x:Name='listView'>"
                L"    <ListView.Template>"
                L"      <ControlTemplate TargetType='ListView'>"
                L"        <StackPanel>"
                L"          <Button x:Name='firstButton' Content='first' Tag='first'/>"
                L"          <Button x:Name='secondButton' Content='second' Tag='second'/>"
                L"        </StackPanel>"
                L"      </ControlTemplate>"
                L"    </ListView.Template>"
                L"  </ListView>"
                L"  <Button x:Name='afterButton' Content='after' Tag='after'/>"
                L"</StackPanel>");
            listView = safe_cast<xaml_controls::ListView^>(root->FindName(L"listView"));
            afterButton = safe_cast<xaml_controls::Button^>(root->FindName(L"afterButton"));
            listView->ItemsSource = MakeStrings(L"item", 3);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        if (listView == nullptr || afterButton == nullptr)
        {
            return;
        }

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Precondition: the template has no items host.");
            VERIFY_IS_NULL(listView->ItemsPanelRoot);
            firstButton = dynamic_cast<xaml_controls::Button^>(TreeHelper::GetVisualChildByName(listView, L"firstButton"));
            secondButton = dynamic_cast<xaml_controls::Button^>(TreeHelper::GetVisualChildByName(listView, L"secondButton"));
            VERIFY_IS_NOT_NULL(firstButton);
            VERIFY_IS_NOT_NULL(secondButton);
        });
        if (firstButton == nullptr || secondButton == nullptr)
        {
            return;
        }

        auto getFocusedButton = [&]()
        {
            xaml_controls::Button^ focused = nullptr;
            RunOnUIThread([&]()
            {
                focused = dynamic_cast<xaml_controls::Button^>(xaml_input::FocusManager::GetFocusedElement(root->XamlRoot));
            });
            return focused;
        };

        FocusTestHelper::EnsureFocus(firstButton, xaml::FocusState::Keyboard);

        LOG_OUTPUT(L"With TabNavigation Once the list is a single tab stop: Tab from inside the template leaves the list.");
        TestServices::KeyboardHelper->Tab();
        TestServices::WindowHelper->WaitForIdle();
        auto focused = getFocusedButton();
        VERIFY_IS_NOT_NULL(focused);
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(afterButton, focused));
        });

        LOG_OUTPUT(L"Shift+Tab from the following button enters the list on one of the template's buttons.");
        TestServices::KeyboardHelper->ShiftTab();
        TestServices::WindowHelper->WaitForIdle();
        focused = getFocusedButton();
        VERIFY_IS_NOT_NULL(focused);
        if (focused != nullptr)
        {
            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"Focused button after Shift+Tab: %s", focused->Content != nullptr ? focused->Content->ToString()->Data() : L"(null)");
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(firstButton, focused) || ControlHelper::AreSameObject(secondButton, focused));
                VERIFY_IS_TRUE(TreeHelper::IsAncestorOf(listView, focused));
            });
        }
    }

    void ItemsControlPublicApiCoverageIntegrationTests::LegacyGroupHeaderFocusFromOutsideReturnsToLastFocusedGroup()
    {
        TestCleanupWrapper cleanup;
        EnsureFocusedWindow();

        // More groups than the 16 entries of one generator item block, so the last focused group lives in a later block.
        const int groupCount = 18;
        const int lastFocusedGroup = groupCount - 1;
        const int enteredGroup = 1;
        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::ListView^ listView = nullptr;
        xaml_controls::Button^ beforeButton = nullptr;
        auto headers = ref new Platform::Collections::Vector<xaml_controls::ContentControl^>();

        RunOnUIThread([&]()
        {
            // StackPanel items panel = GroupItem containers; the GroupItem template makes its HeaderContent part focusable.
            root = LoadXaml<xaml_controls::StackPanel>(
                L"<StackPanel " XAML_NAMESPACES L" Width='300' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"  <Button x:Name='beforeButton' Content='before'/>"
                L"  <ListView x:Name='listView' Width='200' Height='300'>"
                L"    <ListView.ItemsPanel><ItemsPanelTemplate><StackPanel/></ItemsPanelTemplate></ListView.ItemsPanel>"
                L"    <ListView.GroupStyle>"
                L"      <GroupStyle>"
                L"        <GroupStyle.HeaderTemplate><DataTemplate><TextBlock Text='header'/></DataTemplate></GroupStyle.HeaderTemplate>"
                L"        <GroupStyle.ContainerStyle>"
                L"          <Style TargetType='GroupItem'>"
                L"            <Setter Property='Template'>"
                L"              <Setter.Value>"
                L"                <ControlTemplate TargetType='GroupItem'>"
                L"                  <StackPanel>"
                L"                    <ContentControl x:Name='HeaderContent' IsTabStop='True' Content='{TemplateBinding Content}' ContentTemplate='{TemplateBinding ContentTemplate}'/>"
                L"                    <ItemsControl x:Name='ItemsControl' ItemsSource='{Binding GroupItems}' IsTabStop='False'/>"
                L"                  </StackPanel>"
                L"                </ControlTemplate>"
                L"              </Setter.Value>"
                L"            </Setter>"
                L"          </Style>"
                L"        </GroupStyle.ContainerStyle>"
                L"      </GroupStyle>"
                L"    </ListView.GroupStyle>"
                L"  </ListView>"
                L"</StackPanel>");
            beforeButton = safe_cast<xaml_controls::Button^>(root->FindName(L"beforeButton"));
            listView = safe_cast<xaml_controls::ListView^>(root->FindName(L"listView"));
            auto source = ref new xaml_data::CollectionViewSource();
            source->IsSourceGrouped = true;
            source->Source = MakeGroups(groupCount, 1);
            listView->ItemsSource = source->View;
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        if (listView == nullptr || beforeButton == nullptr)
        {
            return;
        }

        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(dynamic_cast<xaml_controls::StackPanel^>(listView->ItemsPanelRoot));
            auto groupItems = ref new Platform::Collections::Vector<xaml_controls::GroupItem^>();
            TreeHelper::GetVisualChildrenByType<xaml_controls::GroupItem>(listView, groupItems);
            VERIFY_ARE_EQUAL(static_cast<unsigned int>(groupCount), groupItems->Size);
            if (groupItems->Size != static_cast<unsigned int>(groupCount))
            {
                return;
            }
            for (int group = 0; group < groupCount; group++)
            {
                auto groupItem = groupItems->GetAt(group);
                auto header = dynamic_cast<xaml_controls::ContentControl^>(TreeHelper::GetVisualChildByName(groupItem, L"HeaderContent"));
                auto groupItemsControl = dynamic_cast<xaml_controls::ItemsControl^>(TreeHelper::GetVisualChildByName(groupItem, L"ItemsControl"));
                VERIFY_IS_NOT_NULL(header);
                VERIFY_IS_NOT_NULL(groupItemsControl);
                if (header == nullptr || groupItemsControl == nullptr)
                {
                    return;
                }
                LOG_OUTPUT(L"GroupItem %d shows the items of group %d.", group, group);
                VERIFY_ARE_EQUAL(1u, groupItemsControl->Items->Size);
                if (groupItemsControl->Items->Size > 0)
                {
                    VerifyStringValue((L"g" + std::to_wstring(group) + L"-0").c_str(), groupItemsControl->Items->GetAt(0));
                }
                headers->Append(header);
            }
        });
        if (headers->Size != static_cast<unsigned int>(groupCount))
        {
            return;
        }

        auto verifyFocused = [&](Platform::Object^ expected, const wchar_t* description)
        {
            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"Expecting focus on %s.", description);
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(expected, xaml_input::FocusManager::GetFocusedElement(root->XamlRoot)));
            });
        };

        LOG_OUTPUT(L"A pointer focus on the last group's header makes it the last focused group.");
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(headers->GetAt(lastFocusedGroup)->Focus(xaml::FocusState::Pointer));
        });
        TestServices::WindowHelper->WaitForIdle();
        verifyFocused(headers->GetAt(lastFocusedGroup), L"the last group's header");

        LOG_OUTPUT(L"Focus leaves the list.");
        FocusTestHelper::EnsureFocus(beforeButton, xaml::FocusState::Keyboard);
        verifyFocused(beforeButton, L"the button before the list");

        LOG_OUTPUT(L"Keyboard focus that enters the second group's header from outside is forwarded to the last focused group's header.");
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(headers->GetAt(enteredGroup)->Focus(xaml::FocusState::Keyboard));
        });
        TestServices::WindowHelper->WaitForIdle();
        verifyFocused(headers->GetAt(lastFocusedGroup), L"the last group's header");
    }

} } } } } }
