// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "FrameworkElementApiIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <collection.h>
#include <cmath>
#include <limits>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace PropertySystem {

    namespace FrameworkElementApiTestTypes
    {
        // A control that calls the base GoToElementStateCore directly, outside VisualStateManager.GoToState.
        ref class DirectStateControl sealed : public xaml_controls::Control
        {
        public:
            bool CallBaseGoToElementStateCore(Platform::String^ stateName)
            {
                return xaml_controls::Control::GoToElementStateCore(stateName, false);
            }
        };

        // A panel whose ArrangeOverride returns a configurable size.
        ref class ConfigurableArrangePanel sealed : public xaml_controls::Panel
        {
        public:
            ConfigurableArrangePanel()
            {
                m_arrangeResult.Width = 40.0f;
                m_arrangeResult.Height = 40.0f;
            }

            void SetArrangeResult(float width, float height)
            {
                m_arrangeResult.Width = width;
                m_arrangeResult.Height = height;
            }

        protected:
            virtual wf::Size MeasureOverride(wf::Size /* availableSize */) override
            {
                return wf::Size(40.0f, 40.0f);
            }

            virtual wf::Size ArrangeOverride(wf::Size /* finalSize */) override
            {
                return m_arrangeResult;
            }

        private:
            wf::Size m_arrangeResult;
        };

        // A plain object that implements IStringable.
        ref class StringableContent sealed : public wf::IStringable
        {
        public:
            StringableContent(Platform::String^ text) : m_text(text) {}

            virtual Platform::String^ ToString()
            {
                return m_text;
            }

        private:
            Platform::String^ m_text;
        };
    }

    namespace
    {
        bool AreSameObject(Platform::Object^ a, Platform::Object^ b)
        {
            if (a == nullptr || b == nullptr)
            {
                return a == nullptr && b == nullptr;
            }

            Microsoft::WRL::ComPtr<IUnknown> unknownA;
            Microsoft::WRL::ComPtr<IUnknown> unknownB;
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(a)->QueryInterface(IID_PPV_ARGS(&unknownA)));
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(b)->QueryInterface(IID_PPV_ARGS(&unknownB)));
            return unknownA.Get() == unknownB.Get();
        }

        void VerifyThicknessEquals(xaml::Thickness expected, Platform::Object^ actualValue)
        {
            VERIFY_IS_NOT_NULL(actualValue);
            auto actual = safe_cast<xaml::Thickness>(actualValue);
            VERIFY_ARE_EQUAL(expected.Left, actual.Left);
            VERIFY_ARE_EQUAL(expected.Top, actual.Top);
            VERIFY_ARE_EQUAL(expected.Right, actual.Right);
            VERIFY_ARE_EQUAL(expected.Bottom, actual.Bottom);
        }

        // Verifies an identifier is non-null and returns the same object on each read.
        void VerifyStableIdentifier(xaml::DependencyProperty^ first, xaml::DependencyProperty^ second)
        {
            VERIFY_IS_NOT_NULL(first);
            VERIFY_IS_TRUE(AreSameObject(first, second));
        }

        const wchar_t* c_deferredMarkup =
            L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
            L"      xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
            L"  <StackPanel x:Name='innerPanel'>"
            L"    <Button x:Name='deferredButton' x:Load='False' Content='deferred'/>"
            L"    <Button x:Name='normalButton' Content='normal'/>"
            L"  </StackPanel>"
            L"</Grid>";
    }

    bool FrameworkElementApiIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool FrameworkElementApiIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool FrameworkElementApiIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void FrameworkElementApiIntegrationTests::FrameworkElementStaticIdentifiersMatchTypedPropertiesAndTriggers()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            using FE = xaml::FrameworkElement;

            VerifyStableIdentifier(FE::ActualHeightProperty, FE::ActualHeightProperty);
            VerifyStableIdentifier(FE::AllowFocusOnInteractionProperty, FE::AllowFocusOnInteractionProperty);
            VerifyStableIdentifier(FE::AllowFocusWhenDisabledProperty, FE::AllowFocusWhenDisabledProperty);
            VerifyStableIdentifier(FE::FocusVisualMarginProperty, FE::FocusVisualMarginProperty);
            VerifyStableIdentifier(FE::FocusVisualPrimaryThicknessProperty, FE::FocusVisualPrimaryThicknessProperty);
            VerifyStableIdentifier(FE::FocusVisualSecondaryThicknessProperty, FE::FocusVisualSecondaryThicknessProperty);
            VerifyStableIdentifier(FE::FocusVisualPrimaryBrushProperty, FE::FocusVisualPrimaryBrushProperty);
            VerifyStableIdentifier(FE::FocusVisualSecondaryBrushProperty, FE::FocusVisualSecondaryBrushProperty);
            VerifyStableIdentifier(FE::RequestedThemeProperty, FE::RequestedThemeProperty);
            VerifyStableIdentifier(FE::ActualThemeProperty, FE::ActualThemeProperty);
            VERIFY_IS_FALSE(AreSameObject(FE::FocusVisualPrimaryBrushProperty, FE::FocusVisualSecondaryBrushProperty));

            auto element = ref new xaml_controls::Border();

            LOG_OUTPUT(L"Values set through the typed properties are read back through the identifiers.");
            element->AllowFocusOnInteraction = false;
            VERIFY_IS_FALSE(safe_cast<bool>(element->GetValue(FE::AllowFocusOnInteractionProperty)));
            element->AllowFocusWhenDisabled = true;
            VERIFY_IS_TRUE(safe_cast<bool>(element->GetValue(FE::AllowFocusWhenDisabledProperty)));

            xaml::Thickness margin = { 1.0, 2.0, 3.0, 4.0 };
            xaml::Thickness primary = { 5.0, 6.0, 7.0, 8.0 };
            xaml::Thickness secondary = { 0.5, 1.5, 2.5, 3.5 };
            element->FocusVisualMargin = margin;
            element->FocusVisualPrimaryThickness = primary;
            element->FocusVisualSecondaryThickness = secondary;
            VerifyThicknessEquals(margin, element->GetValue(FE::FocusVisualMarginProperty));
            VerifyThicknessEquals(primary, element->GetValue(FE::FocusVisualPrimaryThicknessProperty));
            VerifyThicknessEquals(secondary, element->GetValue(FE::FocusVisualSecondaryThicknessProperty));

            auto primaryBrush = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
            auto secondaryBrush = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Blue);
            element->FocusVisualPrimaryBrush = primaryBrush;
            element->FocusVisualSecondaryBrush = secondaryBrush;
            VERIFY_IS_TRUE(AreSameObject(primaryBrush, element->GetValue(FE::FocusVisualPrimaryBrushProperty)));
            VERIFY_IS_TRUE(AreSameObject(secondaryBrush, element->GetValue(FE::FocusVisualSecondaryBrushProperty)));

            element->RequestedTheme = xaml::ElementTheme::Dark;
            VERIFY_ARE_EQUAL(xaml::ElementTheme::Dark, safe_cast<xaml::ElementTheme>(element->GetValue(FE::RequestedThemeProperty)));

            LOG_OUTPUT(L"Read-only identifiers read the same values as the typed properties.");
            VERIFY_ARE_EQUAL(element->ActualTheme, safe_cast<xaml::ElementTheme>(element->GetValue(FE::ActualThemeProperty)));
            VERIFY_ARE_EQUAL(element->ActualHeight, safe_cast<double>(element->GetValue(FE::ActualHeightProperty)));
            VERIFY_ARE_EQUAL(0.0, element->ActualHeight);

            LOG_OUTPUT(L"Triggers is an empty collection that is the same object on each read.");
            auto triggers = element->Triggers;
            VERIFY_IS_NOT_NULL(triggers);
            VERIFY_ARE_EQUAL(0u, triggers->Size);
            VERIFY_IS_TRUE(AreSameObject(triggers, element->Triggers));
        });
    }

    void FrameworkElementApiIntegrationTests::LayoutNameAndThemeIdentifiersReadDistinctProperties()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::Border^ element = nullptr;

        RunOnUIThread([&]()
        {
            auto parent = ref new xaml_controls::Grid();
            parent->RequestedTheme = xaml::ElementTheme::Dark;
            element = ref new xaml_controls::Border();
            element->Width = 100;
            element->Height = 40;
            element->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            element->VerticalAlignment = xaml::VerticalAlignment::Top;
            element->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
            parent->Children->Append(element);
            TestServices::WindowHelper->WindowContent = parent;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            using FE = xaml::FrameworkElement;

            LOG_OUTPUT(L"ActualWidth and ActualHeight identifiers read the laid-out width and height.");
            VERIFY_ARE_EQUAL(100.0, element->ActualWidth);
            VERIFY_ARE_EQUAL(40.0, element->ActualHeight);
            VERIFY_ARE_EQUAL(100.0, safe_cast<double>(element->GetValue(FE::ActualWidthProperty)));
            VERIFY_ARE_EQUAL(40.0, safe_cast<double>(element->GetValue(FE::ActualHeightProperty)));
            VERIFY_IS_FALSE(AreSameObject(FE::ActualWidthProperty, FE::ActualHeightProperty));

            LOG_OUTPUT(L"ActualTheme reads the inherited Dark theme while RequestedTheme stays Default.");
            VERIFY_ARE_EQUAL(xaml::ElementTheme::Default, element->RequestedTheme);
            VERIFY_ARE_EQUAL(xaml::ElementTheme::Dark, element->ActualTheme);
            VERIFY_ARE_EQUAL(xaml::ElementTheme::Dark, safe_cast<xaml::ElementTheme>(element->GetValue(FE::ActualThemeProperty)));
            VERIFY_ARE_EQUAL(xaml::ElementTheme::Default, safe_cast<xaml::ElementTheme>(element->GetValue(FE::RequestedThemeProperty)));
            VERIFY_IS_FALSE(AreSameObject(FE::ActualThemeProperty, FE::RequestedThemeProperty));

            LOG_OUTPUT(L"MinWidth set through the typed property and through its identifier; MaxWidth keeps its default.");
            element->MinWidth = 12;
            VERIFY_ARE_EQUAL(12.0, safe_cast<double>(element->GetValue(FE::MinWidthProperty)));
            element->SetValue(FE::MinWidthProperty, 15.0);
            VERIFY_ARE_EQUAL(15.0, element->MinWidth);
            VERIFY_IS_TRUE(std::isinf(element->MaxWidth));
            VERIFY_IS_TRUE(std::isinf(safe_cast<double>(element->GetValue(FE::MaxWidthProperty))));
            VERIFY_IS_FALSE(AreSameObject(FE::MinWidthProperty, FE::MaxWidthProperty));

            LOG_OUTPUT(L"Name set through the typed property and through its identifier; Tag stays unset.");
            element->Name = L"firstName";
            VERIFY_ARE_EQUAL(0, wcscmp(L"firstName", safe_cast<Platform::String^>(element->GetValue(FE::NameProperty))->Data()));
            element->SetValue(FE::NameProperty, L"secondName");
            VERIFY_ARE_EQUAL(0, wcscmp(L"secondName", element->Name->Data()));
            VERIFY_IS_NULL(element->Tag);
            VERIFY_IS_NULL(element->GetValue(FE::TagProperty));
            VERIFY_IS_FALSE(AreSameObject(FE::NameProperty, FE::TagProperty));
        });
    }

    void FrameworkElementApiIntegrationTests::DeferTreeRedefersRealizedElementAndRejectsOthers()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;
        xaml_controls::Grid^ root = nullptr;

        RunOnUIThread([&]()
        {
            root = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(Platform::StringReference(c_deferredMarkup)));
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto innerPanel = safe_cast<xaml_controls::StackPanel^>(root->FindName(L"innerPanel"));
            VERIFY_ARE_EQUAL(1u, innerPanel->Children->Size);

            LOG_OUTPUT(L"FindName realizes the deferred element.");
            auto realized = safe_cast<xaml_controls::Button^>(root->FindName(L"deferredButton"));
            VERIFY_IS_NOT_NULL(realized);
            VERIFY_ARE_EQUAL(2u, innerPanel->Children->Size);
            VERIFY_IS_TRUE(AreSameObject(innerPanel, realized->Parent));

            LOG_OUTPUT(L"DeferTree removes the realized element again.");
            try
            {
                xaml::FrameworkElement::DeferTree(realized);
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"DeferTree threw HRESULT 0x%08x", static_cast<unsigned int>(e->HResult));
                VERIFY_FAIL(L"DeferTree on a realized x:Load element must succeed.");
            }
            VERIFY_ARE_EQUAL(1u, innerPanel->Children->Size);
            VERIFY_IS_NULL(realized->Parent);
            auto normal = safe_cast<xaml_controls::Button^>(root->FindName(L"normalButton"));
            VERIFY_IS_TRUE(AreSameObject(normal, innerPanel->Children->GetAt(0)));

            LOG_OUTPUT(L"FindName realizes the element again.");
            auto realizedAgain = safe_cast<xaml_controls::Button^>(root->FindName(L"deferredButton"));
            VERIFY_IS_NOT_NULL(realizedAgain);
            VERIFY_ARE_EQUAL(2u, innerPanel->Children->Size);
            VERIFY_ARE_EQUAL(0, wcscmp(L"deferred", safe_cast<Platform::String^>(realizedAgain->Content)->Data()));

            LOG_OUTPUT(L"DeferTree rejects an element that was never deferred, and null.");
            VERIFY_THROWS_WINRT(xaml::FrameworkElement::DeferTree(normal), Platform::InvalidArgumentException^);
            VERIFY_ARE_EQUAL(2u, innerPanel->Children->Size);
            VERIFY_THROWS_WINRT(xaml::FrameworkElement::DeferTree(nullptr), Platform::Exception^);
            VERIFY_ARE_EQUAL(2u, innerPanel->Children->Size);
        });
    }

    void FrameworkElementApiIntegrationTests::DisconnectChildrenRecursiveClearsDataContextTagAndChildren()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::Grid^ root = nullptr;
        xaml_controls::Border^ childBorder = nullptr;
        xaml_controls::Button^ button = nullptr;

        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::Grid();
            root->DataContext = L"root data";
            root->Tag = L"root tag";

            childBorder = ref new xaml_controls::Border();
            childBorder->Tag = L"child tag";
            childBorder->DataContext = L"child data";
            childBorder->Child = ref new xaml_controls::TextBlock();

            button = ref new xaml_controls::Button();
            button->Content = L"content";

            root->Children->Append(childBorder);
            root->Children->Append(button);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2, xaml_media::VisualTreeHelper::GetChildrenCount(root));
            VERIFY_IS_TRUE(xaml_media::VisualTreeHelper::GetChildrenCount(button) > 0);

            LOG_OUTPUT(L"Take the tree out of the window, then disconnect it.");
            TestServices::WindowHelper->WindowContent = ref new xaml_controls::Grid();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            xaml_media::VisualTreeHelper::DisconnectChildrenRecursive(root);

            LOG_OUTPUT(L"The element's local DataContext and Tag are cleared.");
            VERIFY_IS_NULL(root->DataContext);
            VERIFY_IS_NULL(root->Tag);
            VERIFY_IS_TRUE(root->ReadLocalValue(xaml::FrameworkElement::DataContextProperty) == xaml::DependencyProperty::UnsetValue);
            VERIFY_IS_TRUE(root->ReadLocalValue(xaml::FrameworkElement::TagProperty) == xaml::DependencyProperty::UnsetValue);

            LOG_OUTPUT(L"Descendants are disconnected too.");
            VERIFY_IS_NULL(childBorder->Tag);
            VERIFY_IS_NULL(childBorder->DataContext);
            VERIFY_ARE_EQUAL(0, xaml_media::VisualTreeHelper::GetChildrenCount(childBorder));
            VERIFY_ARE_EQUAL(0, xaml_media::VisualTreeHelper::GetChildrenCount(button));

            LOG_OUTPUT(L"The element's own visual children are removed.");
            VERIFY_ARE_EQUAL(0, xaml_media::VisualTreeHelper::GetChildrenCount(root));
        });
    }

    void FrameworkElementApiIntegrationTests::FocusVisualSecondaryBrushRejectsNonSolidColorBrush()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnUIThread([]()
        {
            auto element = ref new xaml_controls::Border();
            auto solid = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Green);
            element->FocusVisualSecondaryBrush = solid;
            VERIFY_IS_TRUE(AreSameObject(solid, element->FocusVisualSecondaryBrush));

            LOG_OUTPUT(L"A LinearGradientBrush is rejected and the current brush is kept.");
            VERIFY_THROWS_WINRT(element->FocusVisualSecondaryBrush = ref new xaml_media::LinearGradientBrush(), Platform::InvalidArgumentException^);
            VERIFY_IS_TRUE(AreSameObject(solid, element->FocusVisualSecondaryBrush));

            LOG_OUTPUT(L"An ImageBrush is rejected as well.");
            VERIFY_THROWS_WINRT(element->FocusVisualSecondaryBrush = ref new xaml_media::ImageBrush(), Platform::InvalidArgumentException^);
            VERIFY_IS_TRUE(AreSameObject(solid, element->FocusVisualSecondaryBrush));

            LOG_OUTPUT(L"Another SolidColorBrush is accepted.");
            auto other = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Yellow);
            element->FocusVisualSecondaryBrush = other;
            VERIFY_IS_TRUE(AreSameObject(other, element->FocusVisualSecondaryBrush));
        });
    }

    void FrameworkElementApiIntegrationTests::GoToElementStateCoreCalledDirectlyFails()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnUIThread([]()
        {
            auto control = ref new FrameworkElementApiTestTypes::DirectStateControl();
            VERIFY_THROWS_SPECIFIC_WINRT(
                control->CallBaseGoToElementStateCore(L"AnyState"),
                Platform::Exception^,
                [](Platform::Exception^ e) { return e->HResult == E_UNEXPECTED; });

            LOG_OUTPUT(L"VisualStateManager.GoToState on the same control reports that the state does not exist.");
            bool wentToState = true;
            try
            {
                wentToState = xaml::VisualStateManager::GoToState(control, L"AnyState", false);
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"GoToState threw HRESULT 0x%08x", static_cast<unsigned int>(e->HResult));
                VERIFY_FAIL(L"GoToState must not throw for a control without states.");
            }
            VERIFY_IS_FALSE(wentToState);
        });
    }

    void FrameworkElementApiIntegrationTests::ArrangeOverrideReturningNonFiniteSizeFailsArrange()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;
        xaml_controls::Grid^ root = nullptr;
        FrameworkElementApiTestTypes::ConfigurableArrangePanel^ panel = nullptr;

        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::Grid();
            panel = ref new FrameworkElementApiTestTypes::ConfigurableArrangePanel();
            root->Children->Append(panel);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const float nan = std::numeric_limits<float>::quiet_NaN();
            const float infinity = std::numeric_limits<float>::infinity();
            const wf::Rect slot(0.0f, 0.0f, 40.0f, 40.0f);

            auto expectArrangeFailure = [&](float width, float height)
            {
                panel->SetArrangeResult(width, height);
                panel->InvalidateArrange();
                VERIFY_THROWS_SPECIFIC_WINRT(
                    panel->Arrange(slot),
                    Platform::Exception^,
                    [](Platform::Exception^ e) { return e->HResult == E_FAIL; });
            };

            LOG_OUTPUT(L"ArrangeOverride returning NaN fails Arrange.");
            expectArrangeFailure(nan, 10.0f);
            LOG_OUTPUT(L"ArrangeOverride returning an infinite height fails Arrange.");
            expectArrangeFailure(10.0f, infinity);

            LOG_OUTPUT(L"A finite result arranges again.");
            panel->SetArrangeResult(30.0f, 20.0f);
            panel->InvalidateArrange();
            try
            {
                panel->Arrange(slot);
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"Arrange threw HRESULT 0x%08x", static_cast<unsigned int>(e->HResult));
                VERIFY_FAIL(L"Arrange with a finite ArrangeOverride result must succeed.");
            }
        });

        TestServices::WindowHelper->SetLastLayoutExceptionElement(nullptr);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"The panel's render size is the finite size returned by ArrangeOverride.");
            VERIFY_ARE_EQUAL(30.0f, panel->RenderSize.Width);
            VERIFY_ARE_EQUAL(20.0f, panel->RenderSize.Height);
        });
    }

    void FrameworkElementApiIntegrationTests::ContentAutomationNameUsesStringableContent()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            auto content = ref new FrameworkElementApiTestTypes::StringableContent(L"stringable name");
            VERIFY_IS_NOT_NULL(dynamic_cast<wf::IStringable^>(content));

            auto button = ref new xaml_controls::Button();
            button->Content = content;
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(button);
            VERIFY_IS_NOT_NULL(peer);
            VERIFY_ARE_EQUAL(0, wcscmp(L"stringable name", peer->GetName()->Data()));

            LOG_OUTPUT(L"The name follows a content change.");
            button->Content = ref new FrameworkElementApiTestTypes::StringableContent(L"second name");
            VERIFY_ARE_EQUAL(0, wcscmp(L"second name", peer->GetName()->Data()));

            LOG_OUTPUT(L"An explicit AutomationProperties.Name takes precedence.");
            xaml_automation::AutomationProperties::SetName(button, L"explicit");
            VERIFY_ARE_EQUAL(0, wcscmp(L"explicit", peer->GetName()->Data()));
        });
    }

    void FrameworkElementApiIntegrationTests::KeyboardNavigationBetweenGroupItemsKeepsColumn()
    {
        TestCleanupWrapper cleanup;

        // A StackPanel items panel makes the grouped ListView create GroupItem containers whose group panels are
        // one-row VariableSizedWrapGrids with fixed 80x40 cells: three groups of four items.
        const UINT itemsPerGroup = 4;
        xaml_controls::ListView^ listView = nullptr;

        RunOnUIThread([&]()
        {
            auto root = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"      Width='420' Height='420' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"  <ListView x:Name='listView' Width='400' Height='400'>"
                L"    <ListView.ItemsPanel><ItemsPanelTemplate><StackPanel/></ItemsPanelTemplate></ListView.ItemsPanel>"
                L"    <ListView.ItemContainerStyle>"
                L"      <Style TargetType='ListViewItem'>"
                L"        <Setter Property='MinWidth' Value='0'/>"
                L"        <Setter Property='MinHeight' Value='0'/>"
                L"        <Setter Property='Padding' Value='0'/>"
                L"        <Setter Property='Margin' Value='0'/>"
                L"      </Style>"
                L"    </ListView.ItemContainerStyle>"
                L"    <ListView.ItemTemplate><DataTemplate><TextBlock Text='{Binding}'/></DataTemplate></ListView.ItemTemplate>"
                L"    <ListView.GroupStyle>"
                L"      <GroupStyle>"
                L"        <GroupStyle.HeaderTemplate><DataTemplate><TextBlock Text='Group' Height='20'/></DataTemplate></GroupStyle.HeaderTemplate>"
                L"        <GroupStyle.Panel>"
                L"          <ItemsPanelTemplate>"
                L"            <VariableSizedWrapGrid Orientation='Horizontal' MaximumRowsOrColumns='4' ItemWidth='80' ItemHeight='40'/>"
                L"          </ItemsPanelTemplate>"
                L"        </GroupStyle.Panel>"
                L"      </GroupStyle>"
                L"    </ListView.GroupStyle>"
                L"  </ListView>"
                L"</Grid>"));
            listView = safe_cast<xaml_controls::ListView^>(root->FindName(L"listView"));

            auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
            for (wchar_t groupName : { L'A', L'B', L'C' })
            {
                auto group = ref new Platform::Collections::Vector<Platform::Object^>();
                for (UINT i = 0; i < itemsPerGroup; ++i)
                {
                    const wchar_t text[] = { groupName, static_cast<wchar_t>(L'0' + i), L'\0' };
                    group->Append(ref new Platform::String(text));
                }
                groups->Append(group);
            }
            auto source = ref new xaml_data::CollectionViewSource();
            source->IsSourceGrouped = true;
            source->Source = groups;
            listView->ItemsSource = source->View;

            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        bool hasGroupItems = false;
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(3u * itemsPerGroup, listView->Items->Size);
            VERIFY_IS_NOT_NULL(dynamic_cast<xaml_controls::StackPanel^>(listView->ItemsPanelRoot));
            auto source = dynamic_cast<xaml_controls::Control^>(listView->ContainerFromIndex(2));
            VERIFY_IS_NOT_NULL(source);
            xaml_controls::GroupItem^ groupItem = nullptr;
            for (auto ancestor = source ? xaml_media::VisualTreeHelper::GetParent(source) : nullptr; ancestor && !groupItem; ancestor = xaml_media::VisualTreeHelper::GetParent(ancestor))
            {
                groupItem = dynamic_cast<xaml_controls::GroupItem^>(ancestor);
            }
            VERIFY_IS_NOT_NULL(groupItem);
            if (source && groupItem)
            {
                hasGroupItems = true;
                VERIFY_IS_TRUE(source->Focus(xaml::FocusState::Keyboard));
            }
        });
        if (!hasGroupItems)
        {
            return;
        }
        TestServices::WindowHelper->WaitForIdle();

        auto getFocusedIndex = [&listView]()
        {
            int index = -1;
            RunOnUIThread([&]()
            {
                auto focused = dynamic_cast<xaml::DependencyObject^>(xaml_input::FocusManager::GetFocusedElement(listView->XamlRoot));
                if (focused)
                {
                    index = listView->IndexFromContainer(focused);
                }
            });
            return index;
        };

        LOG_OUTPUT(L"Item 2 of group A has keyboard focus.");
        VERIFY_ARE_EQUAL(2, getFocusedIndex());

        LOG_OUTPUT(L"Down moves to item 2 of group B, then of group C.");
        TestServices::KeyboardHelper->Down();
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(static_cast<int>(itemsPerGroup + 2), getFocusedIndex());

        TestServices::KeyboardHelper->Down();
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(static_cast<int>(2 * itemsPerGroup + 2), getFocusedIndex());

        LOG_OUTPUT(L"Up moves back to item 2 of group B.");
        TestServices::KeyboardHelper->Up();
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(static_cast<int>(itemsPerGroup + 2), getFocusedIndex());
    }

} } } } } }
