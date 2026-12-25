// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "VirtualizingPanelBaseIntegrationTests.h"

#include <collection.h>
#include <CommonTestSetupHelper.h>
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include <ControlHelper.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using ::Windows::UI::Xaml::Interop::TypeKind;
using ::Windows::UI::Xaml::Interop::TypeName;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ItemsStackPanel {

    // A CarouselPanel subclass that logs the VirtualizingPanel notifications it receives (then lets the base handle
    // them) and exposes the protected base BringIndexIntoView.
    ref class AppCarouselPanel sealed : public xaml_primitives::CarouselPanel
    {
    internal:
        std::wstring Log() { return m_log; }
        void ClearLog() { m_log.clear(); }
        void Request(int index) { BringIndexIntoView(index); }

    protected:
        virtual void OnItemsChanged(Platform::Object^ sender, xaml_primitives::ItemsChangedEventArgs^ args) override
        {
            // Action, then (except for a reset) the inserted item's index or the removed generator position, and the
            // item and container counts.
            const auto position = args->Position;
            m_log += L"A" + std::to_wstring(args->Action);
            if (args->Action == 1)
            {
                m_log += L" I" + std::to_wstring(ItemContainerGenerator->IndexFromGeneratorPosition(position));
            }
            else if (args->Action != 0)
            {
                m_log += L" P" + std::to_wstring(position.Index) + L"," + std::to_wstring(position.Offset);
            }
            m_log += (args->Action == 0) ? std::wstring() : L" N" + std::to_wstring(args->ItemCount) + L" U" + std::to_wstring(args->ItemUICount);
            m_log += L";";
            __super::OnItemsChanged(sender, args);
        }

        virtual void OnClearChildren() override
        {
            m_log += L"Clear;";
            __super::OnClearChildren();
        }

    private:
        std::wstring m_log;
    };

    // A direct VirtualizingPanel subclass for verifying composable construction, ItemContainerGenerator access,
    // AddInternalChild / InsertInternalChild / RemoveInternalChildRange, OnItemsChanged, OnClearChildren,
    // and BringIndexIntoViewPublic -> BringIndexIntoView override dispatch.
    ref class CustomVirtualizingPanel sealed : public xaml_controls::VirtualizingPanel
    {
    public:
        CustomVirtualizingPanel() : m_windowStart(0), m_windowSize(4), m_lastBroughtIntoViewIndex(-1), m_clearCount(0) {}

    internal:
        std::wstring Log() { return m_log; }
        void ClearLog() { m_log.clear(); }
        int LastBroughtIntoViewIndex() { return m_lastBroughtIntoViewIndex; }
        int ClearCount() { return m_clearCount; }
        void SetWindowSize(int size) { m_windowSize = size; }
        void InsertChildAt(int index, xaml::UIElement^ child) { InsertInternalChild(index, child); }
        void RemoveChildrenRange(int index, int range) { RemoveInternalChildRange(index, range); }

    protected:
        virtual ::Windows::Foundation::Size MeasureOverride(::Windows::Foundation::Size availableSize) override
        {
            auto generator = ItemContainerGenerator;
            if (!generator)
            {
                return ::Windows::Foundation::Size(0, 0);
            }

            // Clear previously realized children before realizing the current window.
            if (Children->Size > 0)
            {
                RemoveInternalChildRange(0, static_cast<int>(Children->Size));
                generator->RemoveAll();
            }

            auto startPos = generator->GeneratorPositionFromIndex(m_windowStart);
            generator->StartAt(startPos, xaml_primitives::GeneratorDirection::Forward, true);

            double totalHeight = 0;
            double maxWidth = 0;
            int realized = 0;
            while (realized < m_windowSize)
            {
                bool isNewlyRealized = false;
                auto container = dynamic_cast<xaml::UIElement^>(generator->GenerateNext(&isNewlyRealized));
                if (!container)
                {
                    break;
                }

                if (isNewlyRealized)
                {
                    AddInternalChild(container);
                    generator->PrepareItemContainer(container);
                }

                container->Measure(::Windows::Foundation::Size(availableSize.Width, 40.0f));
                totalHeight += container->DesiredSize.Height;
                if (container->DesiredSize.Width > maxWidth)
                {
                    maxWidth = container->DesiredSize.Width;
                }
                ++realized;
            }
            generator->Stop();

            return ::Windows::Foundation::Size(static_cast<float>(maxWidth), static_cast<float>(totalHeight));
        }

        virtual ::Windows::Foundation::Size ArrangeOverride(::Windows::Foundation::Size finalSize) override
        {
            float y = 0;
            for (unsigned int i = 0; i < Children->Size; ++i)
            {
                auto child = Children->GetAt(i);
                float h = child->DesiredSize.Height > 0 ? child->DesiredSize.Height : 40.0f;
                child->Arrange(::Windows::Foundation::Rect(0, y, finalSize.Width, h));
                y += h;
            }
            return finalSize;
        }

        virtual void OnItemsChanged(Platform::Object^ sender, xaml_primitives::ItemsChangedEventArgs^ args) override
        {
            m_log += L"A" + std::to_wstring(args->Action) + L";";
            if (args->Action == 0)
            {
                m_windowStart = 0;
            }
            __super::OnItemsChanged(sender, args);
        }

        virtual void OnClearChildren() override
        {
            ++m_clearCount;
            m_log += L"Clear;";
            __super::OnClearChildren();
        }

        virtual void BringIndexIntoView(int index) override
        {
            m_lastBroughtIntoViewIndex = index;
            m_log += L"Bring" + std::to_wstring(index) + L";";
            if (index >= 0)
            {
                m_windowStart = index >= 2 ? index - 2 : 0;
                InvalidateMeasure();
            }
            __super::BringIndexIntoView(index);
        }

    private:
        std::wstring m_log;
        int m_windowStart;
        int m_windowSize;
        int m_lastBroughtIntoViewIndex;
        int m_clearCount;
    };

    // A 150x40 panel whose next measure throws once FailNextMeasure is called.
    ref class FailsOncePanel sealed : public xaml_controls::Panel
    {
    internal:
        void FailNextMeasure() { m_failNextMeasure = true; }

    protected:
        virtual ::Windows::Foundation::Size MeasureOverride(::Windows::Foundation::Size) override
        {
            if (m_failNextMeasure)
            {
                m_failNextMeasure = false;
                throw ref new Platform::NotImplementedException();
            }
            return ::Windows::Foundation::Size(150, 40);
        }

    private:
        bool m_failNextMeasure = false;
    };

    // XAML type information for custom panels (and a name-only stand-in for their built-in base types).
    ref class AppPanelXamlType sealed : public xaml_markup::IXamlType
    {
    internal:
        AppPanelXamlType(Platform::String^ name, TypeKind kind, xaml_markup::IXamlType^ baseType, std::function<Platform::Object^()> activator = nullptr)
            : m_name(name), m_kind(kind), m_base(baseType), m_activator(std::move(activator)) {}

    public:
        virtual property xaml_markup::IXamlType^ BaseType { xaml_markup::IXamlType^ get() { return m_base; } }
        virtual property xaml_markup::IXamlMember^ ContentProperty { xaml_markup::IXamlMember^ get() { return nullptr; } }
        virtual property Platform::String^ FullName { Platform::String^ get() { return m_name; } }
        virtual property bool IsArray { bool get() { return false; } }
        virtual property bool IsCollection { bool get() { return false; } }
        virtual property bool IsConstructible { bool get() { return m_kind == TypeKind::Custom; } }
        virtual property bool IsDictionary { bool get() { return false; } }
        virtual property bool IsMarkupExtension { bool get() { return false; } }
        virtual property bool IsBindable { bool get() { return false; } }
        virtual property xaml_markup::IXamlType^ ItemType { xaml_markup::IXamlType^ get() { return nullptr; } }
        virtual property xaml_markup::IXamlType^ KeyType { xaml_markup::IXamlType^ get() { return nullptr; } }
        virtual property xaml_markup::IXamlType^ BoxedType { xaml_markup::IXamlType^ get() { return nullptr; } }

        virtual property TypeName UnderlyingType
        {
            TypeName get()
            {
                TypeName type;
                type.Name = m_name;
                type.Kind = m_kind;
                return type;
            }
        }

        virtual Platform::Object^ ActivateInstance()
        {
            if (m_kind != TypeKind::Custom || !m_activator)
            {
                throw ref new Platform::NotImplementedException();
            }
            return m_activator();
        }

        virtual Platform::Object^ CreateFromString(Platform::String^) { throw ref new Platform::NotImplementedException(); }
        virtual xaml_markup::IXamlMember^ GetMember(Platform::String^) { return nullptr; }
        virtual void AddToVector(Platform::Object^, Platform::Object^) { throw ref new Platform::NotImplementedException(); }
        virtual void AddToMap(Platform::Object^, Platform::Object^, Platform::Object^) { throw ref new Platform::NotImplementedException(); }
        virtual void RunInitializer() {}

    private:
        Platform::String^ m_name;
        TypeKind m_kind;
        xaml_markup::IXamlType^ m_base;
        std::function<Platform::Object^()> m_activator;
    };

    // The default (WinUI controls) metadata provider plus AppCarouselPanel and CustomVirtualizingPanel,
    // so markup can use either as an items panel.
    ref class AppPanelMetadataProvider sealed : public xaml_markup::IXamlMetadataProvider
    {
    public:
        AppPanelMetadataProvider()
            : m_fallback(ref new ::Microsoft::UI::Xaml::XamlTypeInfo::XamlControlsXamlMetaDataProvider())
            , m_panelType(ref new AppPanelXamlType(AppCarouselPanel::typeid->FullName, TypeKind::Custom,
                ref new AppPanelXamlType(L"Microsoft.UI.Xaml.Controls.Primitives.CarouselPanel", TypeKind::Metadata, nullptr),
                []() -> Platform::Object^ { return ref new AppCarouselPanel(); }))
            , m_customVirtualizingPanelType(ref new AppPanelXamlType(CustomVirtualizingPanel::typeid->FullName, TypeKind::Custom,
                ref new AppPanelXamlType(L"Microsoft.UI.Xaml.Controls.VirtualizingPanel", TypeKind::Metadata, nullptr),
                []() -> Platform::Object^ { return ref new CustomVirtualizingPanel(); }))
        {
        }

        virtual xaml_markup::IXamlType^ GetXamlType(TypeName type)
        {
            if (type.Name == m_panelType->FullName)
            {
                return m_panelType;
            }
            if (type.Name == m_customVirtualizingPanelType->FullName)
            {
                return m_customVirtualizingPanelType;
            }
            return m_fallback->GetXamlType(type);
        }

        virtual xaml_markup::IXamlType^ GetXamlType(Platform::String^ fullName)
        {
            if (fullName == m_panelType->FullName)
            {
                return m_panelType;
            }
            if (fullName == m_customVirtualizingPanelType->FullName)
            {
                return m_customVirtualizingPanelType;
            }
            return m_fallback->GetXamlType(fullName);
        }

        virtual Platform::Array<xaml_markup::XmlnsDefinition>^ GetXmlnsDefinitions() { return m_fallback->GetXmlnsDefinitions(); }

    private:
        xaml_markup::IXamlMetadataProvider^ m_fallback;
        xaml_markup::IXamlType^ m_panelType;
        xaml_markup::IXamlType^ m_customVirtualizingPanelType;
    };

    namespace
    {
        Platform::Collections::Vector<Platform::Object^>^ MakeItems(const wchar_t* prefix, int count)
        {
            auto items = ref new Platform::Collections::Vector<Platform::Object^>();
            for (int i = 0; i < count; ++i)
            {
                items->Append(ref new Platform::String((prefix + std::to_wstring(i)).c_str()));
            }
            return items;
        }

        // Must run on the UI thread: the string content of the realized container at index, or "" when not realized.
        std::wstring ContainerText(xaml_controls::ItemsControl^ host, int index)
        {
            auto container = host->ContainerFromIndex(index);
            auto contentControl = dynamic_cast<xaml_controls::ContentControl^>(container);
            auto presenter = dynamic_cast<xaml_controls::ContentPresenter^>(container);
            auto content = dynamic_cast<Platform::String^>(contentControl ? contentControl->Content : (presenter ? presenter->Content : nullptr));
            return content ? std::wstring(content->Data()) : std::wstring();
        }

        // A 200x200 ComboBox re-templated as a ScrollViewer around its ItemsPresenter (CarouselPanel is only valid as a
        // ComboBox items panel), with an AppCarouselPanel items panel and 40-pixel items. The items source is set before
        // the control enters the tree, so the panel is never measured empty inside the ScrollViewer. Without the item
        // template, UIElement items are shown as they are.
        xaml_controls::ComboBox^ LoadComboBox(Platform::Object^ items, bool useItemTemplate = true)
        {
            xaml_controls::ComboBox^ host = nullptr;
            RunOnUIThread([&]()
            {
                std::wstring markup =
                    L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                    L" xmlns:local='using:Microsoft.UI.Xaml.Tests.Controls.ItemsStackPanel' Width='400' Height='400' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                    L"<ComboBox x:Name='host' Width='200' Height='200' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                    L"<ComboBox.Template><ControlTemplate TargetType='ComboBox'><ScrollViewer><ItemsPresenter/></ScrollViewer></ControlTemplate></ComboBox.Template>"
                    L"<ComboBox.ItemContainerStyle><Style TargetType='ComboBoxItem'><Setter Property='MinHeight' Value='0'/><Setter Property='Padding' Value='0'/>"
                    L"<Setter Property='Template'><Setter.Value><ControlTemplate TargetType='ComboBoxItem'><ContentPresenter/></ControlTemplate></Setter.Value></Setter>"
                    L"</Style></ComboBox.ItemContainerStyle>"
                    L"<ComboBox.ItemsPanel><ItemsPanelTemplate><local:AppCarouselPanel/></ItemsPanelTemplate></ComboBox.ItemsPanel>";
                if (useItemTemplate)
                {
                    markup += L"<ComboBox.ItemTemplate><DataTemplate><Border Height='40' Width='150'><TextBlock Text='{Binding}'/></Border></DataTemplate></ComboBox.ItemTemplate>";
                }
                markup += L"</ComboBox></Grid>";
                auto root = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str())));
                host = dynamic_cast<xaml_controls::ComboBox^>(root->FindName(L"host"));
                if (host)
                {
                    host->ItemsSource = items;
                }
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();
            return host;
        }
    }

    bool VirtualizingPanelBaseIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool VirtualizingPanelBaseIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml(ref new AppPanelMetadataProvider());
        return true;
    }

    bool VirtualizingPanelBaseIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void VirtualizingPanelBaseIntegrationTests::VerifyDerivedCarouselPanelBaseBringIndexIntoViewIsNoOp()
    {
        TestCleanupWrapper cleanup;
        auto host = LoadComboBox(MakeItems(L"item", 40));
        VERIFY_IS_NOT_NULL(host);
        if (!host)
        {
            return;
        }
        AppCarouselPanel^ panel = nullptr;
        xaml_controls::ScrollViewer^ viewer = nullptr;
        unsigned int childrenBefore = 0;
        bool lastRealizedBefore = true;
        RunOnUIThread([&]()
        {
            panel = dynamic_cast<AppCarouselPanel^>(host->ItemsPanelRoot);
            viewer = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(host);
            if (panel && viewer)
            {
                childrenBefore = panel->Children->Size;
                lastRealizedBefore = host->ContainerFromIndex(39) != nullptr;
            }
        });
        VERIFY_IS_NOT_NULL(panel);
        VERIFY_IS_NOT_NULL(viewer);
        if (!panel || !viewer)
        {
            return;
        }
        // Precondition: the list virtualizes, so the last item starts unrealized.
        VERIFY_IS_GREATER_THAN(childrenBefore, 0u);
        VERIFY_IS_FALSE(lastRealizedBefore);

        // The base class does not implement bringing an item into view: requests for the last item and for indexes
        // outside the collection neither throw, scroll, nor realize anything.
        int failedRequests = 0;
        RunOnUIThread([&]()
        {
            for (int index : { 39, -1, 40 })
            {
                try { panel->Request(index); } catch (Platform::Exception^) { ++failedRequests; }
            }
        });
        TestServices::WindowHelper->WaitForIdle();
        double verticalOffset = -1, horizontalOffset = -1;
        unsigned int childrenAfter = 0;
        bool lastRealizedAfter = true, isItemsHost = false;
        RunOnUIThread([&]()
        {
            verticalOffset = viewer->VerticalOffset;
            horizontalOffset = viewer->HorizontalOffset;
            childrenAfter = panel->Children->Size;
            lastRealizedAfter = host->ContainerFromIndex(39) != nullptr;
            isItemsHost = panel->IsItemsHost;
        });
        VERIFY_ARE_EQUAL(0, failedRequests);
        VERIFY_ARE_EQUAL(0.0, verticalOffset);
        VERIFY_ARE_EQUAL(0.0, horizontalOffset);
        VERIFY_ARE_EQUAL(childrenBefore, childrenAfter);
        VERIFY_IS_FALSE(lastRealizedAfter);
        VERIFY_IS_TRUE(isItemsHost);

        // Positive control: scrolling to the end does realize the last item.
        RunOnUIThread([&]() { viewer->ChangeView(nullptr, ref new Platform::Box<double>(100000.0), nullptr, true /* disableAnimation */); });
        TestServices::WindowHelper->WaitForIdle();
        std::wstring lastText;
        RunOnUIThread([&]() { lastText = ContainerText(host, 39); });
        VERIFY_ARE_EQUAL(std::wstring(L"item39"), lastText);
    }

    void VirtualizingPanelBaseIntegrationTests::VerifyReplacedItemsPanelIgnoresLaterItemChanges()
    {
        TestCleanupWrapper cleanup;
        auto items = MakeItems(L"i", 5);
        xaml_controls::ItemsControl^ host = nullptr;
        RunOnUIThread([&]()
        {
            host = safe_cast<xaml_controls::ItemsControl^>(xaml_markup::XamlReader::Load(
                L"<ItemsControl xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Width='300' Height='300'>"
                L"<ItemsControl.ItemsPanel><ItemsPanelTemplate><VirtualizingStackPanel/></ItemsPanelTemplate></ItemsControl.ItemsPanel></ItemsControl>"));
            host->ItemsSource = items;
            TestServices::WindowHelper->WindowContent = host;
        });
        TestServices::WindowHelper->WaitForIdle();

        xaml_controls::VirtualizingStackPanel^ oldPanel = nullptr;
        unsigned int oldChildrenBefore = 0;
        RunOnUIThread([&]()
        {
            oldPanel = dynamic_cast<xaml_controls::VirtualizingStackPanel^>(host->ItemsPanelRoot);
            if (oldPanel)
            {
                oldChildrenBefore = oldPanel->Children->Size;
                host->ItemsPanel = safe_cast<xaml_controls::ItemsPanelTemplate^>(xaml_markup::XamlReader::Load(
                    L"<ItemsPanelTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                    L"<WrapGrid Orientation='Horizontal' ItemWidth='100' ItemHeight='40'/></ItemsPanelTemplate>"));
            }
        });
        VERIFY_IS_NOT_NULL(oldPanel);
        if (!oldPanel)
        {
            return;
        }
        VERIFY_ARE_EQUAL(5u, oldChildrenBefore);
        TestServices::WindowHelper->WaitForIdle();

        struct PanelState { bool oldIsHost = true; unsigned int oldChildren = 99, newChildren = 0; };
        auto readState = [&]()
        {
            PanelState state;
            RunOnUIThread([&]()
            {
                auto newPanel = dynamic_cast<xaml_controls::WrapGrid^>(host->ItemsPanelRoot);
                state.oldIsHost = oldPanel->IsItemsHost;
                state.oldChildren = oldPanel->Children->Size;
                state.newChildren = newPanel ? newPanel->Children->Size : 0;
            });
            return state;
        };
        const auto replaced = readState();
        VERIFY_IS_FALSE(replaced.oldIsHost);
        VERIFY_ARE_EQUAL(0u, replaced.oldChildren);
        VERIFY_ARE_EQUAL(5u, replaced.newChildren);

        // The old panel still listens to the shared generator, but only the current items host handles the change.
        RunOnUIThread([&]() { items->Append(ref new Platform::String(L"i5")); });
        TestServices::WindowHelper->WaitForIdle();
        const auto appended = readState();
        bool appendedInNewPanel = false;
        std::wstring appendedText;
        RunOnUIThread([&]()
        {
            auto container = dynamic_cast<xaml::UIElement^>(host->ContainerFromIndex(5));
            appendedInNewPanel = container && ControlHelper::AreSameObject(xaml_media::VisualTreeHelper::GetParent(container), host->ItemsPanelRoot);
            appendedText = ContainerText(host, 5);
        });
        VERIFY_IS_FALSE(appended.oldIsHost);
        VERIFY_ARE_EQUAL(0u, appended.oldChildren);
        VERIFY_ARE_EQUAL(6u, appended.newChildren);
        VERIFY_IS_TRUE(appendedInNewPanel);
        VERIFY_ARE_EQUAL(std::wstring(L"i5"), appendedText);
    }

    void VirtualizingPanelBaseIntegrationTests::VerifyDerivedCarouselPanelInComboBoxReceivesItemChanges()
    {
        TestCleanupWrapper cleanup;
        auto items = MakeItems(L"a", 4);
        auto host = LoadComboBox(items);
        VERIFY_IS_NOT_NULL(host);
        if (!host)
        {
            return;
        }
        AppCarouselPanel^ panel = nullptr;
        RunOnUIThread([&]()
        {
            panel = dynamic_cast<AppCarouselPanel^>(host->ItemsPanelRoot);
            if (panel)
            {
                panel->ClearLog();
            }
        });
        VERIFY_IS_NOT_NULL(panel);
        if (!panel)
        {
            return;
        }

        // Insert a new item at index 1, then remove the realized item now at index 3 ("a2").
        std::wstring changeLog;
        RunOnUIThread([&]()
        {
            items->InsertAt(1, ref new Platform::String(L"n1"));
            items->RemoveAt(3);
            changeLog = panel->Log();
            panel->ClearLog();
        });
        TestServices::WindowHelper->WaitForIdle();
        std::wstring shown;
        RunOnUIThread([&]()
        {
            for (int i = 0; i < 4; ++i)
            {
                shown += ContainerText(host, i) + L";";
            }
        });
        LOG_OUTPUT(L"Item change log: %s", changeLog.c_str());
        VERIFY_ARE_EQUAL(std::wstring(L"A1 I1 N1 U0;A2 P3,0 N1 U1;"), changeLog);
        VERIFY_ARE_EQUAL(std::wstring(L"a0;n1;a1;a3;"), shown);

        // Replacing the items source resets the panel: its children are cleared once, then the new items are shown.
        RunOnUIThread([&]()
        {
            panel->ClearLog();
            host->ItemsSource = MakeItems(L"b", 3);
        });
        TestServices::WindowHelper->WaitForIdle();
        std::wstring resetLog;
        shown.clear();
        RunOnUIThread([&]()
        {
            resetLog = panel->Log();
            for (int i = 0; i < 3; ++i)
            {
                shown += ContainerText(host, i) + L";";
            }
        });
        LOG_OUTPUT(L"Reset log: %s", resetLog.c_str());
        // The children are cleared exactly once and one or more Reset notifications arrive; nothing is inserted or removed.
        // The relative order of OnClearChildren and OnItemsChanged(Reset) is not part of the public contract.
        int clears = 0, resetCount = 0, others = 0;
        for (size_t start = 0; start < resetLog.size();)
        {
            const size_t end = resetLog.find(L';', start);
            const std::wstring entry = resetLog.substr(start, end == std::wstring::npos ? std::wstring::npos : end - start);
            clears += entry == L"Clear" ? 1 : 0;
            resetCount += entry == L"A0" ? 1 : 0;
            others += (entry != L"Clear" && entry != L"A0") ? 1 : 0;
            start = end == std::wstring::npos ? resetLog.size() : end + 1;
        }
        VERIFY_ARE_EQUAL(1, clears);
        VERIFY_IS_GREATER_THAN(resetCount, 0);
        VERIFY_ARE_EQUAL(0, others);
        VERIFY_ARE_EQUAL(std::wstring(L"b0;b1;b2;"), shown);
    }

    void VirtualizingPanelBaseIntegrationTests::VerifyCarouselPanelMeasuresAgainAfterItemMeasureFails()
    {
        TestCleanupWrapper cleanup;
        FailsOncePanel^ failsOnce = nullptr;
        auto items = ref new Platform::Collections::Vector<Platform::Object^>();
        RunOnUIThread([&]()
        {
            failsOnce = ref new FailsOncePanel();
            items->Append(failsOnce);
            items->Append(ref new Platform::String(L"Second"));
            items->Append(ref new Platform::String(L"Third"));
        });
        auto host = LoadComboBox(items, false /* useItemTemplate */);
        VERIFY_IS_NOT_NULL(host);
        if (!host)
        {
            return;
        }

        RunOnUIThread([&]()
        {
            auto panel = dynamic_cast<AppCarouselPanel^>(host->ItemsPanelRoot);
            VERIFY_IS_NOT_NULL(panel);
            if (!panel)
            {
                return;
            }
            // Precondition: the failing item is realized, so measuring the panel measures it.
            VERIFY_IS_NOT_NULL(host->ContainerFromIndex(0));

            failsOnce->FailNextMeasure();
            failsOnce->InvalidateMeasure();
            panel->InvalidateMeasure();
            VERIFY_THROWS_WINRT(host->UpdateLayout(), Platform::NotImplementedException^);

            // The item measures fine now, so the panel must too. A generator left started by the failed measure makes
            // this one fail with E_UNEXPECTED.
            panel->InvalidateMeasure();
            HRESULT hr = S_OK;
            try
            {
                host->UpdateLayout();
            }
            catch (Platform::Exception^ e)
            {
                hr = e->HResult;
            }
            VERIFY_ARE_EQUAL(S_OK, hr);
            VERIFY_IS_NOT_NULL(host->ContainerFromIndex(2));
        });
    }

    namespace
    {
        xaml_controls::ItemsControl^ LoadCustomVirtualizingItemsControl(Platform::Object^ items)
        {
            xaml_controls::ItemsControl^ host = nullptr;
            RunOnUIThread([&]()
            {
                std::wstring markup =
                    L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                    L" xmlns:local='using:Microsoft.UI.Xaml.Tests.Controls.ItemsStackPanel' Width='300' Height='300'>"
                    L"<ItemsControl x:Name='host' Width='200' Height='200'>"
                    L"<ItemsControl.ItemsPanel><ItemsPanelTemplate><local:CustomVirtualizingPanel/></ItemsPanelTemplate></ItemsControl.ItemsPanel>"
                    L"<ItemsControl.ItemTemplate><DataTemplate><Border Height='40' Width='180'><TextBlock Text='{Binding}'/></Border></DataTemplate></ItemsControl.ItemTemplate>"
                    L"</ItemsControl></Grid>";
                auto root = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str())));
                host = dynamic_cast<xaml_controls::ItemsControl^>(root->FindName(L"host"));
                if (host)
                {
                    host->ItemsSource = items;
                }
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();
            return host;
        }
    }

    void VirtualizingPanelBaseIntegrationTests::VerifyCustomVirtualizingPanelSubclassDetachedBehavior()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([&]()
        {
            auto panel = ref new CustomVirtualizingPanel();
            VERIFY_IS_NOT_NULL(panel);
            VERIFY_IS_FALSE(panel->IsItemsHost);

            // Detached VirtualizingPanel.ItemContainerGenerator returns null without throwing (matching WPF).
            VERIFY_IS_NULL(panel->ItemContainerGenerator);

            // BringIndexIntoViewPublic dispatches to the overridden BringIndexIntoView(int) method.
            panel->BringIndexIntoViewPublic(42);
            VERIFY_ARE_EQUAL(42, panel->LastBroughtIntoViewIndex());
            VERIFY_ARE_EQUAL(std::wstring(L"Bring42;"), panel->Log());
        });
    }

    void VirtualizingPanelBaseIntegrationTests::VerifyCustomVirtualizingPanelHostsItemsAndVirtualizes()
    {
        TestCleanupWrapper cleanup;
        auto host = LoadCustomVirtualizingItemsControl(MakeItems(L"item", 10));
        VERIFY_IS_NOT_NULL(host);
        if (!host)
        {
            return;
        }

        CustomVirtualizingPanel^ panel = nullptr;
        RunOnUIThread([&]()
        {
            panel = dynamic_cast<CustomVirtualizingPanel^>(host->ItemsPanelRoot);
            VERIFY_IS_NOT_NULL(panel);
            if (!panel)
            {
                return;
            }

            VERIFY_IS_TRUE(panel->IsItemsHost);
            VERIFY_IS_NOT_NULL(panel->ItemContainerGenerator);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(panel->ItemContainerGenerator, host->ItemContainerGenerator));

            // Only the 4-item window [0..3] is realized; items [4..9] remain virtualized.
            VERIFY_ARE_EQUAL(4u, panel->Children->Size);
            for (int i = 0; i < 4; ++i)
            {
                auto container = dynamic_cast<xaml::UIElement^>(host->ContainerFromIndex(i));
                VERIFY_IS_NOT_NULL(container);
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(xaml_media::VisualTreeHelper::GetParent(container), panel));
                VERIFY_ARE_EQUAL(L"item" + std::to_wstring(i), ContainerText(host, i));
            }
            for (int i = 4; i < 10; ++i)
            {
                VERIFY_IS_NULL(host->ContainerFromIndex(i));
            }

            // Exercise InsertInternalChild and RemoveInternalChildRange directly on the subclass.
            auto probe = ref new xaml_controls::Border();
            panel->InsertChildAt(1, probe);
            VERIFY_ARE_EQUAL(5u, panel->Children->Size);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(panel->Children->GetAt(1), probe));
            panel->RemoveChildrenRange(1, 1);
            VERIFY_ARE_EQUAL(4u, panel->Children->Size);

            // BringIndexIntoViewPublic(7) dispatches to BringIndexIntoView(7), shifting the window to [5..8].
            panel->BringIndexIntoViewPublic(7);
            VERIFY_ARE_EQUAL(7, panel->LastBroughtIntoViewIndex());
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(4u, panel->Children->Size);
            VERIFY_IS_NULL(host->ContainerFromIndex(0));
            VERIFY_IS_NOT_NULL(host->ContainerFromIndex(7));
            VERIFY_ARE_EQUAL(std::wstring(L"item7"), ContainerText(host, 7));
        });
    }

    void VirtualizingPanelBaseIntegrationTests::VerifyCustomVirtualizingPanelReceivesItemChangesAndClearChildren()
    {
        TestCleanupWrapper cleanup;
        auto items = MakeItems(L"v", 4);
        auto host = LoadCustomVirtualizingItemsControl(items);
        VERIFY_IS_NOT_NULL(host);
        if (!host)
        {
            return;
        }

        CustomVirtualizingPanel^ panel = nullptr;
        RunOnUIThread([&]()
        {
            panel = dynamic_cast<CustomVirtualizingPanel^>(host->ItemsPanelRoot);
            VERIFY_IS_NOT_NULL(panel);
            if (panel)
            {
                panel->ClearLog();
            }
        });
        if (!panel)
        {
            return;
        }

        // Insert and remove trigger OnItemsChanged with ItemInserted (1) and ItemRemoved (2).
        std::wstring changeLog;
        RunOnUIThread([&]()
        {
            items->InsertAt(1, ref new Platform::String(L"inserted"));
            items->RemoveAt(2);
            changeLog = panel->Log();
            panel->ClearLog();
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(std::wstring(L"A1;A2;"), changeLog);

        // Replacing ItemsSource triggers OnClearChildren and OnItemsChanged(Reset).
        int clearCountBeforeReset = 0;
        RunOnUIThread([&]()
        {
            clearCountBeforeReset = panel->ClearCount();
            panel->ClearLog();
            host->ItemsSource = MakeItems(L"r", 3);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_GREATER_THAN(panel->ClearCount(), clearCountBeforeReset);
            const auto resetLog = panel->Log();
            VERIFY_IS_TRUE(resetLog.find(L"Clear;") != std::wstring::npos);
            VERIFY_IS_TRUE(resetLog.find(L"A0;") != std::wstring::npos);
            VERIFY_ARE_EQUAL(3u, panel->Children->Size);
            VERIFY_ARE_EQUAL(std::wstring(L"r0"), ContainerText(host, 0));
            VERIFY_ARE_EQUAL(std::wstring(L"r2"), ContainerText(host, 2));
        });

        // Replacing ItemsPanel invokes OnClearChildren on the old panel and detaches it cleanly.
        int clearCountBeforeReplace = 0;
        RunOnUIThread([&]()
        {
            clearCountBeforeReplace = panel->ClearCount();
            host->ItemsPanel = safe_cast<xaml_controls::ItemsPanelTemplate^>(xaml_markup::XamlReader::Load(
                L"<ItemsPanelTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><StackPanel/></ItemsPanelTemplate>"));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_GREATER_THAN(panel->ClearCount(), clearCountBeforeReplace);
            VERIFY_IS_FALSE(panel->IsItemsHost);
            VERIFY_ARE_EQUAL(0u, panel->Children->Size);
            VERIFY_IS_NULL(panel->ItemContainerGenerator);
        });
    }

} } } } } }