// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "HubCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TreeHelper.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>
#include <DisableErrorReportingScopeGuard.h>

#undef GetClassName // Conflicts with automation peer method of the same name

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

#define XAML_NAMESPACES L"xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Hub {

    // A data object whose string form is the name of a class, as for a C# object without its own ToString.
    ref class HubCovDataObject sealed : public ::Windows::Foundation::IStringable
    {
    public:
        virtual Platform::String^ ToString()
        {
            return L"MyApp.NewsItem";
        }
    };

    namespace
    {
        // Hub template whose Panel part is a StackPanel inside a ScrollViewer (scrollable in both directions).
        const wchar_t* c_stackPanelHubTemplate =
            L"<ControlTemplate " XAML_NAMESPACES L" TargetType='Hub'>"
            L"  <ScrollViewer x:Name='ScrollViewer' HorizontalScrollMode='Enabled' HorizontalScrollBarVisibility='Hidden'"
            L"                VerticalScrollMode='Enabled' VerticalScrollBarVisibility='Hidden' ZoomMode='Disabled'>"
            L"    <StackPanel x:Name='Panel' Orientation='{TemplateBinding Orientation}'/>"
            L"  </ScrollViewer>"
            L"</ControlTemplate>";

        // A Hub and its section, each with a TextBlock as header, and a label for them.
        const wchar_t* c_hubWithTextBlockHeaders =
            L"<Grid " XAML_NAMESPACES L" Width='500' Height='700' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"  <TextBlock x:Name='label' Text='Label'/>"
            L"  <Hub x:Name='hub' Width='480' Height='400' HorizontalAlignment='Left'>"
            L"    <Hub.Header><TextBlock Text='News'/></Hub.Header>"
            L"    <HubSection Width='400'><HubSection.Header><TextBlock Text='Sports'/></HubSection.Header></HubSection>"
            L"  </Hub>"
            L"</Grid>";


        xaml_controls::HubSection^ MakeSection(const wchar_t* header, double width, double height)
        {
            auto section = ref new xaml_controls::HubSection();
            section->Header = ref new Platform::String(header);
            section->Width = width;
            if (height > 0)
            {
                section->Height = height;
            }
            return section;
        }

        // Loads the markup (root element containing a Hub named 'hub') and waits until it is loaded.
        xaml_controls::Hub^ LoadHub(Platform::String^ markup, xaml::FrameworkElement^* root = nullptr)
        {
            xaml_controls::Hub^ hub = nullptr;
            auto loadedEvent = std::make_shared<Event>();
            auto loadedRegistration = CreateSafeEventRegistration(xaml::FrameworkElement, Loaded);
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(500, 700));
            RunOnUIThread([&]()
            {
                try
                {
                    auto content = safe_cast<xaml::FrameworkElement^>(xaml_markup::XamlReader::Load(markup));
                    hub = safe_cast<xaml_controls::Hub^>(content->FindName(L"hub"));
                    if (root)
                    {
                        *root = content;
                    }
                    loadedRegistration.Attach(content, [loadedEvent]() { loadedEvent->Set(); });
                    TestServices::WindowHelper->WindowContent = content;
                }
                catch (Platform::Exception^ e)
                {
                    // A load failure must fail the test (the Loaded wait times out), not escape the UI-thread callback.
                    LOG_OUTPUT(L"Loading the test content failed: 0x%08x", e->HResult);
                }
            });
            loadedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            return hub;
        }

        // A 400x400 Hub using the StackPanel template with the given sections (each 300x300 unless sized otherwise).
        xaml_controls::Hub^ LoadStackPanelHub(std::initializer_list<const wchar_t*> headers, int sectionWidth = 300, int sectionHeight = 300)
        {
            std::wstring markup = L"<Grid " XAML_NAMESPACES L" Width='500' Height='700' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"<Hub x:Name='hub' Width='400' Height='400' HorizontalAlignment='Left' VerticalAlignment='Top' Padding='0'>";
            for (auto header : headers)
            {
                markup += std::wstring(L"<HubSection Header='") + header + L"' Width='" + std::to_wstring(sectionWidth) + L"' Height='" + std::to_wstring(sectionHeight) + L"' Padding='0' Margin='0'/>";
            }
            markup += L"</Hub></Grid>";
            auto hub = LoadHub(ref new Platform::String(markup.c_str()));
            RunOnUIThread([&]()
            {
                hub->Template = safe_cast<xaml_controls::ControlTemplate^>(xaml_markup::XamlReader::Load(ref new Platform::String(c_stackPanelHubTemplate)));
            });
            TestServices::WindowHelper->WaitForIdle();
            return hub;
        }

        // Must run on the UI thread. The StackPanel Panel part of a StackPanel-templated Hub.
        xaml_controls::StackPanel^ GetPanel(xaml_controls::Hub^ hub)
        {
            return TreeHelper::GetVisualChildByType<xaml_controls::StackPanel>(hub);
        }

        // Must run on the UI thread. Verifies the panel children and SectionHeaders follow Sections, in order.
        void VerifyPanelMatchesSections(xaml_controls::Hub^ hub, std::initializer_list<const wchar_t*> expectedHeaders)
        {
            auto panel = GetPanel(hub);
            VERIFY_IS_NOT_NULL(panel);
            if (!panel)
            {
                return;
            }
            const unsigned int count = static_cast<unsigned int>(expectedHeaders.size());
            VERIFY_ARE_EQUAL(count, hub->Sections->Size);
            VERIFY_ARE_EQUAL(count, panel->Children->Size);
            VERIFY_ARE_EQUAL(count, hub->SectionHeaders->Size);
            if (hub->Sections->Size != count || panel->Children->Size != count || hub->SectionHeaders->Size != count)
            {
                return;
            }
            unsigned int i = 0;
            for (auto header : expectedHeaders)
            {
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(hub->Sections->GetAt(i), panel->Children->GetAt(i)));
                VERIFY_ARE_EQUAL(Platform::StringReference(header), safe_cast<Platform::String^>(hub->Sections->GetAt(i)->Header));
                VERIFY_ARE_EQUAL(Platform::StringReference(header), safe_cast<Platform::String^>(hub->SectionHeaders->GetAt(i)));
                ++i;
            }
        }

        // Must run on the UI thread. The name that the automation peer returns, or the error that it returns instead.
        Platform::String^ GetNameOrError(xaml_automation_peers::AutomationPeer^ peer)
        {
            try
            {
                return peer->GetName();
            }
            catch (Platform::Exception^ e)
            {
                return ref new Platform::String(WEX::Common::String().Format(L"GetName failed with 0x%08x", e->HResult));
            }
        }

        // Must run on the UI thread. The owner is a Hub or a HubSection whose header is a TextBlock with the given text.
        template <typename T>
        void VerifyPeerNameComesFromHeader(T^ owner, const wchar_t* headerText, xaml::UIElement^ label)
        {
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(owner);
            VERIFY_ARE_EQUAL(ref new Platform::String(headerText), GetNameOrError(peer), L"The header is a TextBlock.");

            safe_cast<xaml_controls::TextBlock^>(owner->Header)->Text = L"Latest";
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Latest"), GetNameOrError(peer), L"The text of the TextBlock changed.");

            owner->Header = L"Weather";
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Weather"), GetNameOrError(peer), L"The header is a string.");

            owner->Header = ref new HubCovDataObject();
            VERIFY_ARE_EQUAL(ref new Platform::String(L""), GetNameOrError(peer), L"The header is a data object.");

            auto newHeader = ref new xaml_controls::TextBlock();
            newHeader->Text = L"Travel";
            owner->Header = newHeader;
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Travel"), GetNameOrError(peer), L"The header is another TextBlock.");

            xaml_automation::AutomationProperties::SetLabeledBy(owner, label);
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Label"), GetNameOrError(peer), L"A label wins over the header.");

            xaml_automation::AutomationProperties::SetName(owner, L"App name");
            VERIFY_ARE_EQUAL(ref new Platform::String(L"App name"), GetNameOrError(peer), L"A name from the app wins over both.");
        }
    }

    bool HubCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool HubCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool HubCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void HubCoverageIntegrationTests::StackPanelHubTracksSectionCollectionChanges()
    {
        TestCleanupWrapper cleanup;
        auto hub = LoadStackPanelHub({ L"s0", L"s1", L"s2" });
        RunOnUIThread([&]()
        {
            VerifyPanelMatchesSections(hub, { L"s0", L"s1", L"s2" });
            auto s0 = hub->Sections->GetAt(0);
            auto s1 = hub->Sections->GetAt(1);

            hub->Sections->InsertAt(1, MakeSection(L"n1", 300, 300));
            VerifyPanelMatchesSections(hub, { L"s0", L"n1", L"s1", L"s2" });

            hub->Sections->RemoveAt(2);
            VerifyPanelMatchesSections(hub, { L"s0", L"n1", L"s2" });
            VERIFY_IS_NULL(xaml_media::VisualTreeHelper::GetParent(s1));

            hub->Sections->SetAt(0, MakeSection(L"r0", 300, 300));
            VerifyPanelMatchesSections(hub, { L"r0", L"n1", L"s2" });
            VERIFY_IS_NULL(xaml_media::VisualTreeHelper::GetParent(s0));

            auto s2 = hub->Sections->GetAt(2);
            hub->Sections->Clear();
            VerifyPanelMatchesSections(hub, {});
            VERIFY_IS_NULL(xaml_media::VisualTreeHelper::GetParent(s2));

            hub->Sections->Append(MakeSection(L"a0", 300, 300));
            VerifyPanelMatchesSections(hub, { L"a0" });
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            // The remaining section is laid out by the panel.
            VERIFY_ARE_EQUAL(300.0, hub->Sections->GetAt(0)->ActualWidth);
        });
    }

    void HubCoverageIntegrationTests::ScrollToSectionInStackPanelHubScrollsBothOrientations()
    {
        TestCleanupWrapper cleanup;
        // Non-square sections (300 wide, 200 high): the scroll offset follows the size along the orientation.
        auto hub = LoadStackPanelHub({ L"s0", L"s1", L"s2", L"s3" }, 300, 200);
        xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        double expectedOffset = 0;

        RunOnUIThread([&]()
        {
            scrollViewer = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(hub);
            VERIFY_IS_NOT_NULL(scrollViewer);
            auto panel = GetPanel(hub);
            VERIFY_IS_TRUE(panel->Orientation == xaml_controls::Orientation::Horizontal);
            // The section starts after the two preceding sections.
            expectedOffset = hub->Sections->GetAt(2)->TransformToVisual(panel)->TransformPoint(wf::Point(0, 0)).X;
            VERIFY_ARE_EQUAL(600.0, expectedOffset);
            hub->ScrollToSection(hub->Sections->GetAt(2));
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Horizontal offset %f", scrollViewer->HorizontalOffset);
            VERIFY_ARE_EQUAL(expectedOffset, scrollViewer->HorizontalOffset);
            VERIFY_ARE_EQUAL(0.0, scrollViewer->VerticalOffset);
            hub->Orientation = xaml_controls::Orientation::Vertical;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            auto panel = GetPanel(hub);
            VERIFY_IS_TRUE(panel->Orientation == xaml_controls::Orientation::Vertical);
            scrollViewer->ChangeView(0.0, 0.0, nullptr, true);
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            auto panel = GetPanel(hub);
            expectedOffset = hub->Sections->GetAt(1)->TransformToVisual(panel)->TransformPoint(wf::Point(0, 0)).Y;
            VERIFY_ARE_EQUAL(200.0, expectedOffset);
            hub->ScrollToSection(hub->Sections->GetAt(1));
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Vertical offset %f", scrollViewer->VerticalOffset);
            VERIFY_ARE_EQUAL(expectedOffset, scrollViewer->VerticalOffset);
            VERIFY_ARE_EQUAL(0.0, scrollViewer->HorizontalOffset);
            // The first section is scrolled to offset 0.
            hub->ScrollToSection(hub->Sections->GetAt(0));
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(0.0, scrollViewer->VerticalOffset); });
    }

    void HubCoverageIntegrationTests::ScrollToSectionBeforeLoadIsAppliedOnLoad()
    {
        TestCleanupWrapper cleanup;
        const wchar_t* markup =
            L"<Grid " XAML_NAMESPACES L" Width='500' Height='700' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"  <Hub x:Name='hub' Width='480' Height='400' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"    <HubSection Header='s0' Width='400'/><HubSection Header='s1' Width='400'/><HubSection Header='s2' Width='400'/><HubSection Header='s3' Width='400'/>"
            L"  </Hub>"
            L"</Grid>";

        for (const bool removeBeforeLoad : { false, true })
        {
            LOG_OUTPUT(L"Deferred ScrollToSection; target removed before load: %d", removeBeforeLoad);
            xaml_controls::Hub^ hub = nullptr;
            xaml_controls::HubSection^ target = nullptr;
            auto loadedEvent = std::make_shared<Event>();
            auto loadedRegistration = CreateSafeEventRegistration(xaml::FrameworkElement, Loaded);
            RunOnUIThread([&]()
            {
                auto root = safe_cast<xaml::FrameworkElement^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup)));
                hub = safe_cast<xaml_controls::Hub^>(root->FindName(L"hub"));
                target = hub->Sections->GetAt(3);
                hub->ScrollToSection(target);       // not loaded yet: the request is kept
                if (removeBeforeLoad)
                {
                    hub->Sections->RemoveAt(3);
                }
                loadedRegistration.Attach(root, [loadedEvent]() { loadedEvent->Set(); });
                TestServices::WindowHelper->WindowContent = root;
            });
            loadedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                auto scrollViewer = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(hub);
                VERIFY_IS_NOT_NULL(scrollViewer);
                bool targetInView = false;
                for (auto section : hub->SectionsInView)
                {
                    targetInView = targetInView || ControlHelper::AreSameObject(section, target);
                }
                LOG_OUTPUT(L"Horizontal offset %f", scrollViewer->HorizontalOffset);
                if (removeBeforeLoad)
                {
                    VERIFY_IS_FALSE(targetInView);
                    VERIFY_ARE_EQUAL(0.0, scrollViewer->HorizontalOffset);
                }
                else
                {
                    VERIFY_IS_TRUE(targetInView);
                    VERIFY_IS_GREATER_THAN(scrollViewer->HorizontalOffset, 0.0);
                }
                TestServices::WindowHelper->WindowContent = nullptr;
            });
            TestServices::WindowHelper->WaitForIdle();
        }
    }

    void HubCoverageIntegrationTests::RetemplateAndOrientationKeepSectionsAndIdentifiersMatch()
    {
        TestCleanupWrapper cleanup;
        xaml::FrameworkElement^ root = nullptr;
        auto hub = LoadHub(ref new Platform::String(
            L"<Grid " XAML_NAMESPACES L" Width='500' Height='700' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"  <Hub x:Name='hub' Width='400' Height='400'><HubSection Header='s0' Width='300'/><HubSection Header='s1' Width='300'/></Hub>"
            L"</Grid>"), &root);

        RunOnUIThread([&]()
        {
            typedef xaml_controls::Hub H;
            VERIFY_IS_NOT_NULL(dynamic_cast<xaml_controls::ItemsStackPanel^>(TreeHelper::GetVisualChildByName(hub, L"Panel")));

            // Orientation: typed setter, identifier, the template's Vertical state and back.
            auto scrollViewer = safe_cast<xaml_controls::ScrollViewer^>(TreeHelper::GetVisualChildByName(hub, L"ScrollViewer"));
            VERIFY_IS_TRUE(scrollViewer->VerticalScrollMode == xaml_controls::ScrollMode::Disabled);
            hub->Orientation = xaml_controls::Orientation::Vertical;
            VERIFY_IS_TRUE(safe_cast<xaml_controls::Orientation>(hub->GetValue(H::OrientationProperty)) == xaml_controls::Orientation::Vertical);
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            typedef xaml_controls::Hub H;
            auto scrollViewer = safe_cast<xaml_controls::ScrollViewer^>(TreeHelper::GetVisualChildByName(hub, L"ScrollViewer"));
            // The Vertical visual state switches the template ScrollViewer to vertical scrolling.
            VERIFY_IS_TRUE(scrollViewer->HorizontalScrollMode == xaml_controls::ScrollMode::Disabled);
            VERIFY_IS_TRUE(scrollViewer->VerticalScrollMode == xaml_controls::ScrollMode::Auto);
            VERIFY_IS_TRUE(safe_cast<xaml_controls::ItemsStackPanel^>(TreeHelper::GetVisualChildByName(hub, L"Panel"))->Orientation == xaml_controls::Orientation::Vertical);
            hub->SetValue(H::OrientationProperty, xaml_controls::Orientation::Horizontal);
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            typedef xaml_controls::Hub H;
            auto scrollViewer = safe_cast<xaml_controls::ScrollViewer^>(TreeHelper::GetVisualChildByName(hub, L"ScrollViewer"));
            VERIFY_IS_TRUE(hub->Orientation == xaml_controls::Orientation::Horizontal);
            VERIFY_IS_TRUE(scrollViewer->VerticalScrollMode == xaml_controls::ScrollMode::Disabled);
            VERIFY_IS_TRUE(scrollViewer->HorizontalScrollMode != xaml_controls::ScrollMode::Disabled);

            // Other identifiers.
            hub->DefaultSectionIndex = 1;
            VERIFY_ARE_EQUAL(1, safe_cast<int>(hub->GetValue(H::DefaultSectionIndexProperty)));
            hub->SetValue(H::HeaderProperty, ref new Platform::String(L"hub header"));
            VERIFY_ARE_EQUAL(Platform::StringReference(L"hub header"), safe_cast<Platform::String^>(hub->Header));
            auto headerTemplate = safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(L"<DataTemplate " XAML_NAMESPACES L"><TextBlock Text='{Binding}'/></DataTemplate>"));
            hub->SetValue(H::HeaderTemplateProperty, headerTemplate);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(headerTemplate, hub->HeaderTemplate));
            VERIFY_ARE_EQUAL(hub->IsActiveView, safe_cast<bool>(hub->GetValue(H::IsActiveViewProperty)));
            VERIFY_ARE_EQUAL(hub->IsZoomedInView, safe_cast<bool>(hub->GetValue(H::IsZoomedInViewProperty)));
            const bool originalIsActiveView = hub->IsActiveView;
            hub->SetValue(H::IsActiveViewProperty, !originalIsActiveView);
            VERIFY_ARE_EQUAL(!originalIsActiveView, hub->IsActiveView);
            VERIFY_ARE_EQUAL(!originalIsActiveView, safe_cast<bool>(hub->GetValue(H::IsActiveViewProperty)));

            // ItemsStackPanel -> StackPanel template.
            hub->Template = safe_cast<xaml_controls::ControlTemplate^>(xaml_markup::XamlReader::Load(ref new Platform::String(c_stackPanelHubTemplate)));
            hub->UpdateLayout();
            VerifyPanelMatchesSections(hub, { L"s0", L"s1" });
            auto firstStackPanel = GetPanel(hub);

            // StackPanel -> StackPanel template: the old panel is emptied.
            hub->Template = safe_cast<xaml_controls::ControlTemplate^>(xaml_markup::XamlReader::Load(ref new Platform::String(c_stackPanelHubTemplate)));
            hub->UpdateLayout();
            auto secondStackPanel = GetPanel(hub);
            VERIFY_IS_FALSE(ControlHelper::AreSameObject(firstStackPanel, secondStackPanel));
            VERIFY_ARE_EQUAL(0u, firstStackPanel->Children->Size);
            VerifyPanelMatchesSections(hub, { L"s0", L"s1" });
        });
    }

    void HubCoverageIntegrationTests::UnsupportedPanelPartFailsTemplateApplication()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard errorGuard;
        RunOnUIThread([&]()
        {
            auto hub = ref new xaml_controls::Hub();
            hub->Sections->Append(MakeSection(L"s0", 100, 100));
            hub->Template = safe_cast<xaml_controls::ControlTemplate^>(xaml_markup::XamlReader::Load(
                L"<ControlTemplate " XAML_NAMESPACES L" TargetType='Hub'><VariableSizedWrapGrid x:Name='Panel'/></ControlTemplate>"));
            HRESULT hr = S_OK;
            try
            {
                hub->ApplyTemplate();
            }
            catch (Platform::Exception^ e)
            {
                hr = e->HResult;
            }
            // The failure surfaces through template application (as a XAML error HRESULT), not as success.
            LOG_OUTPUT(L"ApplyTemplate with a VariableSizedWrapGrid panel part: 0x%08x", hr);
            VERIFY_IS_TRUE(FAILED(hr));

            // A supported custom panel applies without error.
            auto stackHub = ref new xaml_controls::Hub();
            stackHub->Sections->Append(MakeSection(L"s0", 100, 100));
            stackHub->Template = safe_cast<xaml_controls::ControlTemplate^>(xaml_markup::XamlReader::Load(ref new Platform::String(c_stackPanelHubTemplate)));
            VERIFY_IS_TRUE(stackHub->ApplyTemplate());
        });
    }

    void HubCoverageIntegrationTests::XamlHubContentRejectsNonSectionChild()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard errorGuard;
        RunOnUIThread([&]()
        {
            auto hub = safe_cast<xaml_controls::Hub^>(xaml_markup::XamlReader::Load(
                L"<Hub " XAML_NAMESPACES L"><HubSection Header='a'/><HubSection Header='b'/></Hub>"));
            VERIFY_ARE_EQUAL(2u, hub->Sections->Size);
            VERIFY_ARE_EQUAL(Platform::StringReference(L"Microsoft.UI.Xaml.Controls.HubSectionCollection"), hub->Sections->GetType()->FullName);
            VERIFY_ARE_EQUAL(Platform::StringReference(L"a"), safe_cast<Platform::String^>(hub->Sections->GetAt(0)->Header));
            VERIFY_ARE_EQUAL(Platform::StringReference(L"b"), safe_cast<Platform::String^>(hub->Sections->GetAt(1)->Header));

            bool threw = false;
            try
            {
                xaml_markup::XamlReader::Load(L"<Hub " XAML_NAMESPACES L"><HubSection Header='a'/><Border/></Hub>");
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"Load failed with 0x%08x", e->HResult);
                threw = true;
            }
            VERIFY_IS_TRUE(threw);
        });
    }

    void HubCoverageIntegrationTests::HubAutomationPeerExposesScrollPatternAndHeaderName()
    {
        TestCleanupWrapper cleanup;
        auto hub = LoadHub(ref new Platform::String(
            L"<Grid " XAML_NAMESPACES L" Width='500' Height='700' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"  <Hub x:Name='hub' Header='Hub title' Width='480' Height='400' HorizontalAlignment='Left'>"
            L"    <HubSection Header='s0' Width='400'/><HubSection Header='s1' Width='400'/><HubSection Header='s2' Width='400'/>"
            L"  </Hub>"
            L"</Grid>"));
        Microsoft::UI::Xaml::Automation::Provider::IScrollProvider^ scroll = nullptr;

        RunOnUIThread([&]()
        {
            auto peer = dynamic_cast<xaml_automation_peers::HubAutomationPeer^>(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(hub));
            VERIFY_IS_NOT_NULL(peer);
            VERIFY_ARE_EQUAL(Platform::StringReference(L"Hub title"), peer->GetName());
            VERIFY_IS_NULL(peer->GetPattern(xaml_automation_peers::PatternInterface::Invoke));
            scroll = dynamic_cast<Microsoft::UI::Xaml::Automation::Provider::IScrollProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::Scroll));
            VERIFY_IS_NOT_NULL(scroll);
            if (scroll)
            {
                VERIFY_IS_TRUE(scroll->HorizontallyScrollable);
                VERIFY_IS_FALSE(scroll->VerticallyScrollable);
                VERIFY_ARE_EQUAL(0.0, scroll->HorizontalScrollPercent);
            }

            // A non-string (boxed integer) header gives no name; an explicit automation name wins.
            hub->Header = 42;
            auto emptyName = peer->GetName();
            VERIFY_IS_TRUE(emptyName == nullptr || emptyName->IsEmpty());
            xaml_automation::AutomationProperties::SetName(hub, L"explicit");
            VERIFY_ARE_EQUAL(Platform::StringReference(L"explicit"), peer->GetName());

            auto directPeer = ref new xaml_automation_peers::HubAutomationPeer(hub);
            VERIFY_ARE_EQUAL(Platform::StringReference(L"Microsoft.UI.Xaml.Automation.Peers.HubAutomationPeer"), directPeer->GetType()->FullName);
            VERIFY_IS_NOT_NULL(directPeer->GetPattern(xaml_automation_peers::PatternInterface::Scroll));

            hub->ScrollToSection(hub->Sections->GetAt(2));
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            if (scroll)
            {
                LOG_OUTPUT(L"Horizontal scroll percent %f", scroll->HorizontalScrollPercent);
                VERIFY_IS_GREATER_THAN(scroll->HorizontalScrollPercent, 0.0);
            }
        });
    }

    void HubCoverageIntegrationTests::HubAutomationPeerNameComesFromHeaderElement()
    {
        TestCleanupWrapper cleanup;
        xaml::FrameworkElement^ root = nullptr;
        auto hub = LoadHub(ref new Platform::String(c_hubWithTextBlockHeaders), &root);

        RunOnUIThread([&]()
        {
            VerifyPeerNameComesFromHeader(hub, L"News", safe_cast<xaml::UIElement^>(root->FindName(L"label")));
        });
    }

    void HubCoverageIntegrationTests::HubSectionAutomationPeerNameComesFromHeaderElement()
    {
        TestCleanupWrapper cleanup;
        xaml::FrameworkElement^ root = nullptr;
        auto hub = LoadHub(ref new Platform::String(c_hubWithTextBlockHeaders), &root);

        RunOnUIThread([&]()
        {
            VerifyPeerNameComesFromHeader(hub->Sections->GetAt(0), L"Sports", safe_cast<xaml::UIElement^>(root->FindName(L"label")));
        });
    }

    void HubCoverageIntegrationTests::VerticalHubUpDownMovesBetweenSections()
    {
        TestCleanupWrapper cleanup;
        // Focus assertions require the test window to be the foreground window.
        if (!TestServices::Utilities->IsOneCore && !TestServices::WindowHelper->IsFocusedWindow)
        {
            TestServices::WindowHelper->RestoreForegroundWindow();
            TestServices::WindowHelper->WaitForIdle();
        }
        auto hub = LoadHub(ref new Platform::String(
            L"<Grid " XAML_NAMESPACES L" Width='500' Height='700' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"  <Hub x:Name='hub' Orientation='Vertical' Width='400' Height='500' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"    <HubSection Header='s0' Height='600'><HubSection.HeaderTemplate><DataTemplate><Button Content='h0'/></DataTemplate></HubSection.HeaderTemplate></HubSection>"
            L"    <HubSection Header='s1' Height='600'><HubSection.HeaderTemplate><DataTemplate><Button Content='h1'/></DataTemplate></HubSection.HeaderTemplate></HubSection>"
            L"    <HubSection Header='s2' Height='600'><HubSection.HeaderTemplate><DataTemplate><Button Content='h2'/></DataTemplate></HubSection.HeaderTemplate></HubSection>"
            L"  </Hub>"
            L"</Grid>"));
        xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        auto gotFocusEvent = std::make_shared<Event>();
        auto gotFocusRegistration = CreateSafeEventRegistration(xaml_controls::HubSection, GotFocus);

        // Returns the index of the section that contains the focused element, or -1.
        auto focusedSection = [&]()
        {
            int result = -1;
            RunOnUIThread([&]()
            {
                auto focused = dynamic_cast<xaml::DependencyObject^>(xaml_input::FocusManager::GetFocusedElement(hub->XamlRoot));
                for (auto node = focused; node && result < 0; node = xaml_media::VisualTreeHelper::GetParent(node))
                {
                    for (unsigned int i = 0; i < hub->Sections->Size; ++i)
                    {
                        if (ControlHelper::AreSameObject(node, hub->Sections->GetAt(i)))
                        {
                            result = static_cast<int>(i);
                        }
                    }
                }
            });
            return result;
        };
        auto press = [&](const wchar_t* key, int expectedSection)
        {
            TestServices::KeyboardHelper->PressKeySequence(ref new Platform::String((std::wstring(L"$d$_") + key + L"#$u$_" + key).c_str()));
            TestServices::WindowHelper->WaitForIdle();
            const int actual = focusedSection();
            LOG_OUTPUT(L"After '%s': focus in section %d (expected %d)", key, actual, expectedSection);
            VERIFY_ARE_EQUAL(expectedSection, actual);
        };

        RunOnUIThread([&]()
        {
            scrollViewer = safe_cast<xaml_controls::ScrollViewer^>(TreeHelper::GetVisualChildByName(hub, L"ScrollViewer"));
            gotFocusRegistration.Attach(hub->Sections->GetAt(0), [gotFocusEvent]() { gotFocusEvent->Set(); });
            hub->Sections->GetAt(0)->Focus(xaml::FocusState::Keyboard);
        });
        VERIFY_IS_TRUE(gotFocusEvent->WaitForNoThrow(std::chrono::milliseconds(5000)));
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(0, focusedSection());

        press(L"right", 0);     // horizontal keys are ignored by a vertical Hub
        press(L"down", 1);
        RunOnUIThread([&]() { VERIFY_IS_GREATER_THAN(scrollViewer->VerticalOffset, 0.0); });
        press(L"down", 2);
        press(L"down", 2);      // no section after the last one
        press(L"up", 1);
        press(L"pageup", 0);
        press(L"pagedown", 1);
        press(L"left", 1);
    }

    void HubCoverageIntegrationTests::ZoomInToUnfocusableSectionFallsBackToNearbySection()
    {
        TestCleanupWrapper cleanup;
        // Focus assertions require the test window to be the foreground window.
        if (!TestServices::Utilities->IsOneCore && !TestServices::WindowHelper->IsFocusedWindow)
        {
            TestServices::WindowHelper->RestoreForegroundWindow();
            TestServices::WindowHelper->WaitForIdle();
        }
        xaml::FrameworkElement^ root = nullptr;
        // Sections are wider than the Hub, so at most one section and a sliver of the next are in view.
        auto hub = LoadHub(ref new Platform::String(
            L"<Grid " XAML_NAMESPACES L" Width='500' Height='700' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"  <SemanticZoom x:Name='sezo' Width='480' Height='600' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"    <SemanticZoom.ZoomedInView>"
            L"      <Hub x:Name='hub'>"
            L"        <HubSection x:Name='s0' Header='s0' Width='700' IsHeaderInteractive='True'><DataTemplate><Button x:Name='b0' Content='b0'/></DataTemplate></HubSection>"
            L"        <HubSection x:Name='s1' Header='s1' Width='700' IsHeaderInteractive='True'><DataTemplate><Button x:Name='b1' Content='b1'/></DataTemplate></HubSection>"
            L"        <HubSection x:Name='s2' Header='s2' Width='700' IsHeaderInteractive='True'><DataTemplate><Button x:Name='b2' Content='b2'/></DataTemplate></HubSection>"
            L"      </Hub>"
            L"    </SemanticZoom.ZoomedInView>"
            L"    <SemanticZoom.ZoomedOutView>"
            L"      <GridView x:Name='zoomedOut' ItemsSource='{Binding ElementName=hub, Path=SectionHeaders}'>"
            L"        <GridView.ItemContainerStyle><Style TargetType='GridViewItem'><Setter Property='Width' Value='120'/><Setter Property='Height' Value='120'/></Style></GridView.ItemContainerStyle>"
            L"      </GridView>"
            L"    </SemanticZoom.ZoomedOutView>"
            L"  </SemanticZoom>"
            L"</Grid>"), &root);
        VERIFY_IS_NOT_NULL(hub);
        if (!hub)
        {
            return;
        }

        xaml_controls::SemanticZoom^ semanticZoom = nullptr;
        xaml_controls::GridView^ zoomedOut = nullptr;
        auto completedEvent = std::make_shared<Event>();
        auto completedRegistration = CreateSafeEventRegistration(xaml_controls::SemanticZoom, ViewChangeCompleted);
        RunOnUIThread([&]()
        {
            semanticZoom = safe_cast<xaml_controls::SemanticZoom^>(root->FindName(L"sezo"));
            zoomedOut = safe_cast<xaml_controls::GridView^>(root->FindName(L"zoomedOut"));
            completedRegistration.Attach(semanticZoom, ref new xaml_controls::SemanticZoomViewChangedEventHandler(
                [completedEvent](Platform::Object^, xaml_controls::SemanticZoomViewChangedEventArgs^)
                {
                    completedEvent->Set();
                }));
        });

        // Must run on the UI thread.
        auto isInView = [&](unsigned int index)
        {
            for (xaml_controls::HubSection^ section : hub->SectionsInView)
            {
                if (ControlHelper::AreSameObject(section, hub->Sections->GetAt(index)))
                {
                    return true;
                }
            }
            return false;
        };
        // Must run on the UI thread.
        auto setEnabled = [&](bool s0, bool s1, bool s2)
        {
            hub->Sections->GetAt(0)->IsEnabled = s0;
            hub->Sections->GetAt(1)->IsEnabled = s1;
            hub->Sections->GetAt(2)->IsEnabled = s2;
        };
        auto toggle = [&]()
        {
            completedEvent->Reset();
            RunOnUIThread([&]() { semanticZoom->ToggleActiveView(); });
            VERIFY_IS_TRUE(completedEvent->WaitForNoThrow(std::chrono::milliseconds(10000)));
            TestServices::WindowHelper->WaitForIdle();
        };
        // Zooms out, focuses the zoomed-out tile of the destination section and zooms back in
        // (a programmatic zoom-in starts from the zoomed-out view's focused item).
        auto zoomInto = [&](int destination)
        {
            toggle();
            bool tileFocused = false;
            RunOnUIThread([&]()
            {
                VERIFY_IS_FALSE(semanticZoom->IsZoomedInViewActive);
                auto tile = dynamic_cast<xaml_controls::Control^>(zoomedOut->ContainerFromIndex(destination));
                VERIFY_IS_NOT_NULL(tile);
                tileFocused = tile && tile->Focus(xaml::FocusState::Keyboard);
            });
            VERIFY_IS_TRUE(tileFocused);
            TestServices::WindowHelper->WaitForIdle();
            toggle();
        };
        // The destination section is scrolled into view by a timer after focus moved into the Hub.
        auto waitUntilInView = [&](unsigned int index)
        {
            bool inView = false;
            for (int attempt = 0; attempt < 20 && !inView; ++attempt)
            {
                RunOnUIThread([&]() { inView = isInView(index); });
                if (!inView)
                {
                    Sleep(100);
                    TestServices::WindowHelper->WaitForIdle();
                }
            }
            return inView;
        };
        // Must run on the UI thread.
        auto focusedIs = [&](unsigned int sectionIndex, const wchar_t* name)
        {
            auto expected = TreeHelper::GetVisualChildByName(hub->Sections->GetAt(sectionIndex), ref new Platform::String(name));
            VERIFY_IS_NOT_NULL(expected);
            return expected && ControlHelper::AreSameObject(expected, xaml_input::FocusManager::GetFocusedElement(root->XamlRoot));
        };

        LOG_OUTPUT(L"Destination s1 cannot take focus: focus moves forward to the header of s2, then s1 is scrolled into view.");
        RunOnUIThread([&]() { setEnabled(true, false, true); });
        zoomInto(1);
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(semanticZoom->IsZoomedInViewActive);
            VERIFY_IS_TRUE(focusedIs(2, L"HeaderButton"));
        });
        VERIFY_IS_TRUE(waitUntilInView(1));

        LOG_OUTPUT(L"Destination s2 (the last section) cannot take focus: the last focusable element of s1 is focused, then s2 is scrolled into view.");
        RunOnUIThread([&]() { setEnabled(true, true, false); });
        zoomInto(2);
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(semanticZoom->IsZoomedInViewActive);
            VERIFY_IS_TRUE(focusedIs(1, L"b1"));
        });
        VERIFY_IS_TRUE(waitUntilInView(2));

        LOG_OUTPUT(L"No section can take focus: the Hub still scrolls the destination s1 into view.");
        RunOnUIThread([&]()
        {
            hub->ScrollToSection(hub->Sections->GetAt(0));
            setEnabled(false, false, false);
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(isInView(0));
            VERIFY_IS_FALSE(isInView(1));
        });
        zoomInto(1);
        // Only the timer-driven scroll to the destination is observable here: the zoom-in clears focus before the
        // fallback runs, so where focus ends up is not asserted.
        VERIFY_IS_TRUE(waitUntilInView(1));
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(semanticZoom->IsZoomedInViewActive);
            VERIFY_IS_FALSE(isInView(0));
        });
    }

    void HubCoverageIntegrationTests::ZoomInWithoutDestinationOrFromOutsideFocus()
    {
        TestCleanupWrapper cleanup;
        // Focus assertions require the test window to be the foreground window.
        if (!TestServices::Utilities->IsOneCore && !TestServices::WindowHelper->IsFocusedWindow)
        {
            TestServices::WindowHelper->RestoreForegroundWindow();
            TestServices::WindowHelper->WaitForIdle();
        }
        xaml::FrameworkElement^ root = nullptr;
        // s1 has no header, so its zoomed-out tile carries no item that identifies a section.
        auto hub = LoadHub(ref new Platform::String(
            L"<Grid " XAML_NAMESPACES L" Width='500' Height='700' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"  <SemanticZoom x:Name='sezo' Width='480' Height='600' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"    <SemanticZoom.ZoomedInView>"
            L"      <Hub x:Name='hub'>"
            L"        <HubSection x:Name='s0' Header='s0' Width='700' IsHeaderInteractive='True'><DataTemplate><Button Content='b0'/></DataTemplate></HubSection>"
            L"        <HubSection x:Name='s1' Width='700'><DataTemplate><Button Content='b1'/></DataTemplate></HubSection>"
            L"        <HubSection x:Name='s2' Header='s2' Width='700' IsHeaderInteractive='True'><DataTemplate><Button Content='b2'/></DataTemplate></HubSection>"
            L"      </Hub>"
            L"    </SemanticZoom.ZoomedInView>"
            L"    <SemanticZoom.ZoomedOutView>"
            L"      <GridView x:Name='zoomedOut' ItemsSource='{Binding ElementName=hub, Path=SectionHeaders}'>"
            L"        <GridView.ItemContainerStyle><Style TargetType='GridViewItem'><Setter Property='Width' Value='120'/><Setter Property='Height' Value='120'/></Style></GridView.ItemContainerStyle>"
            L"      </GridView>"
            L"    </SemanticZoom.ZoomedOutView>"
            L"  </SemanticZoom>"
            L"  <Button x:Name='outside' Content='outside' VerticalAlignment='Bottom' HorizontalAlignment='Left'/>"
            L"</Grid>"), &root);
        VERIFY_IS_NOT_NULL(hub);
        if (!hub)
        {
            return;
        }

        xaml_controls::SemanticZoom^ semanticZoom = nullptr;
        xaml_controls::GridView^ zoomedOut = nullptr;
        xaml_controls::Button^ outside = nullptr;
        auto completedEvent = std::make_shared<Event>();
        auto completedRegistration = CreateSafeEventRegistration(xaml_controls::SemanticZoom, ViewChangeCompleted);
        RunOnUIThread([&]()
        {
            semanticZoom = safe_cast<xaml_controls::SemanticZoom^>(root->FindName(L"sezo"));
            zoomedOut = safe_cast<xaml_controls::GridView^>(root->FindName(L"zoomedOut"));
            outside = safe_cast<xaml_controls::Button^>(root->FindName(L"outside"));
            completedRegistration.Attach(semanticZoom, ref new xaml_controls::SemanticZoomViewChangedEventHandler(
                [completedEvent](Platform::Object^, xaml_controls::SemanticZoomViewChangedEventArgs^)
                {
                    completedEvent->Set();
                }));
        });

        // Must run on the UI thread.
        auto isInView = [&](unsigned int index)
        {
            for (xaml_controls::HubSection^ section : hub->SectionsInView)
            {
                if (ControlHelper::AreSameObject(section, hub->Sections->GetAt(index)))
                {
                    return true;
                }
            }
            return false;
        };
        auto toggle = [&]()
        {
            completedEvent->Reset();
            RunOnUIThread([&]() { semanticZoom->ToggleActiveView(); });
            VERIFY_IS_TRUE(completedEvent->WaitForNoThrow(std::chrono::milliseconds(10000)));
            TestServices::WindowHelper->WaitForIdle();
        };
        auto focusTile = [&](int index)
        {
            bool tileFocused = false;
            RunOnUIThread([&]()
            {
                VERIFY_IS_FALSE(semanticZoom->IsZoomedInViewActive);
                auto tile = dynamic_cast<xaml_controls::Control^>(zoomedOut->ContainerFromIndex(index));
                VERIFY_IS_NOT_NULL(tile);
                tileFocused = tile && tile->Focus(xaml::FocusState::Keyboard);
            });
            VERIFY_IS_TRUE(tileFocused);
            TestServices::WindowHelper->WaitForIdle();
        };

        LOG_OUTPUT(L"Zooming in from the tile of the header-less section: no destination section, so focus goes to the first section and the Hub shows it.");
        RunOnUIThread([&]() { hub->ScrollToSection(hub->Sections->GetAt(2)); });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_IS_FALSE(isInView(0)); });
        toggle();
        focusTile(1);
        toggle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(semanticZoom->IsZoomedInViewActive);
            auto headerButton = TreeHelper::GetVisualChildByName(hub->Sections->GetAt(0), L"HeaderButton");
            VERIFY_IS_NOT_NULL(headerButton);
            VERIFY_IS_TRUE(headerButton && ControlHelper::AreSameObject(headerButton, xaml_input::FocusManager::GetFocusedElement(root->XamlRoot)));
            VERIFY_IS_TRUE(isInView(0));
        });

        LOG_OUTPUT(L"Toggling back in while focus is outside the SemanticZoom scrolls to the destination section without moving focus into the Hub.");
        toggle();
        focusTile(2);
        bool outsideFocused = false;
        RunOnUIThread([&]() { outsideFocused = outside->Focus(xaml::FocusState::Keyboard); });
        VERIFY_IS_TRUE(outsideFocused);
        TestServices::WindowHelper->WaitForIdle();
        toggle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(semanticZoom->IsZoomedInViewActive);
            LOG_OUTPUT(L"Sections in view after the outside toggle: s0=%d s1=%d s2=%d", isInView(0), isInView(1), isInView(2));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(outside, xaml_input::FocusManager::GetFocusedElement(root->XamlRoot)));
            // The Hub still scrolls to the destination section of the focused tile.
            VERIFY_IS_TRUE(isInView(2));
            VERIFY_IS_FALSE(isInView(0));
        });
    }

    void HubCoverageIntegrationTests::CtrlWheelOverHubZoomsOutFromClosestSectionHeader()
    {
        TestCleanupWrapper cleanup;
        xaml::FrameworkElement^ root = nullptr;
        // The zoomed-in Hub has a StackPanel panel and no ScrollViewer, so nothing inside it consumes the wheel.
        auto hub = LoadHub(ref new Platform::String(
            L"<Grid " XAML_NAMESPACES L" Width='500' Height='700' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"  <SemanticZoom x:Name='sezo' Width='420' Height='300' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"    <SemanticZoom.ZoomedInView>"
            L"      <Hub x:Name='hub'>"
            L"        <Hub.Template><ControlTemplate TargetType='Hub'><Grid Background='Transparent'><StackPanel x:Name='Panel' Orientation='Horizontal'/></Grid></ControlTemplate></Hub.Template>"
            L"        <HubSection Header='h0' Width='140' Height='200'/><HubSection Header='h1' Width='140' Height='200'/><HubSection Header='h2' Width='140' Height='200'/>"
            L"      </Hub>"
            L"    </SemanticZoom.ZoomedInView>"
            L"    <SemanticZoom.ZoomedOutView><ListView x:Name='zoomedOut' ItemsSource='{Binding ElementName=hub, Path=SectionHeaders}'/></SemanticZoom.ZoomedOutView>"
            L"  </SemanticZoom>"
            L"</Grid>"), &root);

        struct Log
        {
            int started = 0;
            Platform::Object^ sourceItem = nullptr;
            Platform::Object^ destinationItem = nullptr;
            std::shared_ptr<Event> completed = std::make_shared<Event>();
        };
        auto log = std::make_shared<Log>();
        auto startedRegistration = CreateSafeEventRegistration(xaml_controls::SemanticZoom, ViewChangeStarted);
        auto completedRegistration = CreateSafeEventRegistration(xaml_controls::SemanticZoom, ViewChangeCompleted);
        xaml_controls::SemanticZoom^ semanticZoom = nullptr;
        xaml_controls::HubSection^ target = nullptr;

        RunOnUIThread([&]()
        {
            semanticZoom = safe_cast<xaml_controls::SemanticZoom^>(root->FindName(L"sezo"));
            VERIFY_IS_NOT_NULL(dynamic_cast<xaml_controls::StackPanel^>(TreeHelper::GetVisualChildByName(hub, L"Panel")));
            target = hub->Sections->GetAt(1);
            startedRegistration.Attach(semanticZoom, ref new xaml_controls::SemanticZoomViewChangedEventHandler([log](Platform::Object^, xaml_controls::SemanticZoomViewChangedEventArgs^ args)
            {
                ++log->started;
                log->sourceItem = args->SourceItem ? args->SourceItem->Item : nullptr;
                log->destinationItem = args->DestinationItem ? args->DestinationItem->Item : nullptr;
            }));
            completedRegistration.Attach(semanticZoom, ref new xaml_controls::SemanticZoomViewChangedEventHandler([log](Platform::Object^, xaml_controls::SemanticZoomViewChangedEventArgs^)
            {
                log->completed->Set();
            }));
            // Mouse zooming requires a zoomable ScrollViewer in the SemanticZoom template.
            auto templateRoot = safe_cast<xaml::FrameworkElement^>(xaml_media::VisualTreeHelper::GetChild(semanticZoom, 0));
            safe_cast<xaml_controls::ScrollViewer^>(templateRoot->FindName(L"ScrollViewer"))->ZoomMode = xaml_controls::ZoomMode::Enabled;
        });
        TestServices::WindowHelper->WaitForIdle();

        TestServices::KeyboardHelper->PressKeySequence(L"$d$_ctrl");
        {
            auto releaseControl = wil::scope_exit([]()
            {
                try
                {
                    TestServices::KeyboardHelper->PressKeySequence(L"$u$_ctrl");
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Failed to release the Ctrl key.");
                }
            });
            // SemanticZoom reads the live Ctrl state when it handles the asynchronously delivered wheel input,
            // so Ctrl stays down until the input has been processed.
            TestServices::InputHelper->ScrollMouseWheel(target, -1);
            TestServices::WindowHelper->WaitForIdle();
        }
        VERIFY_IS_TRUE(log->completed->WaitForNoThrow(std::chrono::milliseconds(10000)));
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, log->started);
            VERIFY_IS_FALSE(semanticZoom->IsZoomedInViewActive);
            // The Hub reports the header of the section closest to the pointer as the destination item.
            auto destination = dynamic_cast<Platform::String^>(log->destinationItem);
            LOG_OUTPUT(L"Destination item: %s", destination ? destination->Data() : L"<not a string>");
            VERIFY_ARE_EQUAL(Platform::StringReference(L"h1"), destination);
            VERIFY_IS_NULL(log->sourceItem);
        });
    }

    void HubCoverageIntegrationTests::ArrowKeysSkipSectionWithoutHeader()
    {
        TestCleanupWrapper cleanup;
        // Focus assertions require the test window to be the foreground window.
        if (!TestServices::Utilities->IsOneCore && !TestServices::WindowHelper->IsFocusedWindow)
        {
            TestServices::WindowHelper->RestoreForegroundWindow();
            TestServices::WindowHelper->WaitForIdle();
        }
        // The middle section has neither a Header nor a HeaderTemplate, so its header button cannot take focus.
        auto hub = LoadHub(ref new Platform::String(
            L"<Grid " XAML_NAMESPACES L" Width='500' Height='700' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"  <Hub x:Name='hub' Width='480' Height='300' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"    <HubSection Header='s0' Width='150'><HubSection.HeaderTemplate><DataTemplate><Button Content='h0'/></DataTemplate></HubSection.HeaderTemplate></HubSection>"
            L"    <HubSection Width='150'/>"
            L"    <HubSection Header='s2' Width='150'><HubSection.HeaderTemplate><DataTemplate><Button Content='h2'/></DataTemplate></HubSection.HeaderTemplate></HubSection>"
            L"  </Hub>"
            L"</Grid>"));
        auto gotFocusEvent = std::make_shared<Event>();
        auto gotFocusRegistration = CreateSafeEventRegistration(xaml_controls::HubSection, GotFocus);

        // Returns the index of the section that contains the focused element, or -1.
        auto focusedSection = [&]()
        {
            int result = -1;
            RunOnUIThread([&]()
            {
                auto focused = dynamic_cast<xaml::DependencyObject^>(xaml_input::FocusManager::GetFocusedElement(hub->XamlRoot));
                for (auto node = focused; node && result < 0; node = xaml_media::VisualTreeHelper::GetParent(node))
                {
                    for (unsigned int i = 0; i < hub->Sections->Size; ++i)
                    {
                        if (ControlHelper::AreSameObject(node, hub->Sections->GetAt(i)))
                        {
                            result = static_cast<int>(i);
                        }
                    }
                }
            });
            return result;
        };
        auto press = [&](const wchar_t* key, int expectedSection)
        {
            TestServices::KeyboardHelper->PressKeySequence(ref new Platform::String((std::wstring(L"$d$_") + key + L"#$u$_" + key).c_str()));
            TestServices::WindowHelper->WaitForIdle();
            const int actual = focusedSection();
            LOG_OUTPUT(L"After '%s': focus in section %d (expected %d)", key, actual, expectedSection);
            VERIFY_ARE_EQUAL(expectedSection, actual);
        };

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(3u, hub->Sections->Size);
            VERIFY_IS_NULL(hub->Sections->GetAt(1)->Header);
            gotFocusRegistration.Attach(hub->Sections->GetAt(0), [gotFocusEvent]() { gotFocusEvent->Set(); });
            hub->Sections->GetAt(0)->Focus(xaml::FocusState::Keyboard);
        });
        VERIFY_IS_TRUE(gotFocusEvent->WaitForNoThrow(std::chrono::milliseconds(5000)));
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(0, focusedSection());

        press(L"right", 2);
        press(L"left", 0);
    }

    void HubCoverageIntegrationTests::DefaultSectionIndexOutOfRangeFailsPanelLoad()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard errorGuard;
        auto unhandledCount = std::make_shared<int>(0);
        wf::EventRegistrationToken unhandledToken{};
        auto removeUnhandledHandler = wil::scope_exit([&unhandledToken]()
        {
            try
            {
                RunOnUIThread([&unhandledToken]()
                {
                    if (unhandledToken.Value != 0)
                    {
                        xaml::Application::Current->UnhandledException -= unhandledToken;
                    }
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Failed to remove the UnhandledException handler.");
            }
        });
        auto unexpectedCount = std::make_shared<int>(0);
        auto lastUnexpectedHr = std::make_shared<HRESULT>(S_OK);
        // Hub::OnPanelLoaded originates E_INVALIDARG for the out-of-range index. Whether it reaches
        // Application.UnhandledException depends on the test host, so only that HRESULT is handled and its count is logged;
        // any other error is left unhandled and recorded so that it fails the test.
        RunOnUIThread([&]()
        {
            unhandledToken = xaml::Application::Current->UnhandledException += ref new xaml::UnhandledExceptionEventHandler(
                [unhandledCount, unexpectedCount, lastUnexpectedHr](Platform::Object^, xaml::UnhandledExceptionEventArgs^ args)
                {
                    const HRESULT hr = args->Exception.Value;
                    if (hr == E_INVALIDARG)
                    {
                        ++*unhandledCount;
                        args->Handled = true;
                    }
                    else
                    {
                        ++*unexpectedCount;
                        *lastUnexpectedHr = hr;
                    }
                });
        });

        xaml::FrameworkElement^ root = nullptr;
        auto hub = LoadHub(ref new Platform::String(
            L"<Grid " XAML_NAMESPACES L" Width='500' Height='700' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"  <Button x:Name='other' Content='other' HorizontalAlignment='Right' VerticalAlignment='Bottom'/>"
            L"  <Hub x:Name='hub' DefaultSectionIndex='2' Width='400' Height='300' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"    <HubSection Header='s0' Width='300'/>"
            L"    <HubSection Header='s1' Width='300'/>"
            L"  </Hub>"
            L"</Grid>"), &root);
        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(hub);
            if (!hub)
            {
                return;
            }
            LOG_OUTPUT(L"Application.UnhandledException was raised %d time(s) with E_INVALIDARG.", *unhandledCount);
            if (*unexpectedCount != 0)
            {
                LOG_OUTPUT(L"Unexpected unhandled error(s): %d, last HRESULT 0x%08X.", *unexpectedCount, static_cast<unsigned int>(*lastUnexpectedHr));
            }
            VERIFY_ARE_EQUAL(0, *unexpectedCount);
            VERIFY_ARE_EQUAL(2, hub->DefaultSectionIndex);
            VERIFY_ARE_EQUAL(2u, hub->Sections->Size);
            auto scrollViewer = dynamic_cast<xaml_controls::ScrollViewer^>(TreeHelper::GetVisualChildByName(hub, L"ScrollViewer"));
            VERIFY_IS_NOT_NULL(scrollViewer);
            if (scrollViewer)
            {
                VERIFY_ARE_EQUAL(0.0, scrollViewer->HorizontalOffset);
            }
            for (unsigned int i = 0; i < hub->Sections->Size; ++i)
            {
                VERIFY_IS_TRUE(hub->Sections->GetAt(i)->FocusState == xaml::FocusState::Unfocused);
            }
        });
    }

} } } } } }
