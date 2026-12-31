// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <StringUtilities.h>
#include <FileLoader.h>
#include <TreeHelper.h>
#include <CustomPropertySupport.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <collection.h>
#include <Utils.h>
#include <RefArray.h>
#include "BindingIntegrationTests.h"
#include <DataSource.h>
#include <InpcDataSource.h>
#include <Behaviors.h>
#include <CustomControl.h>
#include <ControlWithAttachedProperty.h>
#include <DataStructureHolder.h>
#include <CustomTypeMetadataProvider.h>
#include <Converter.h>
#include <XamlMetadataProviderOverrider.h>
#include <NullablePropertiesButton.h>
#include "CustomTypes.XamlTypeInfo.g.h"
#include "..\..\FrameworkTestHelpers.h"

using namespace Platform;
using namespace ::Windows::Foundation;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Controls::Primitives;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Microsoft::UI::Xaml::Data;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Media::Animation;

using namespace Microsoft::UI::Xaml::Tests::Common;

using namespace test_infra;
using namespace ::Tests::Native::External::Framework;
using namespace WEX::Logging;

using Color = ::Windows::UI::Color;
using Colors = Microsoft::UI::Colors;

namespace Tests {
    namespace Native {
        namespace External {
            namespace Framework {
                public ref class ArbitraryObject sealed
                {
                };
            }
        }
    }
}

namespace 
{
    void VerifyBindingTraceHelper(Platform::String^ xamlString, Platform::String^ expectedMessage)
    {
        DebugSettings^ debugSettings;
        bool origIsBindingTracingEnabled = FALSE;
        auto bindingFailedRegistration = CreateSafeEventRegistration(DebugSettings, BindingFailed);
        Platform::String^ actualMessage;

        TestServices::Utilities->SetForceDebugSettingsTracingEvents(TRUE);

        TestCleanupWrapper cleanup([&]()
        {
            if (debugSettings != nullptr)
            {
                RunOnUIThread([&]
                {
                    debugSettings->IsBindingTracingEnabled = origIsBindingTracingEnabled;
                    TestServices::Utilities->SetForceDebugSettingsTracingEvents(FALSE);
                });
            }
            TestServices::WindowHelper->ResetWindowContentAndWaitForIdle();
        });

        RunOnUIThread([&]
        {
            debugSettings = Application::Current->DebugSettings;
            origIsBindingTracingEnabled = debugSettings->IsBindingTracingEnabled;
            debugSettings->IsBindingTracingEnabled = TRUE;

            bindingFailedRegistration.Attach(
                debugSettings,
                ref new xaml::BindingFailedEventHandler([&actualMessage](Platform::Object^ sender, xaml::BindingFailedEventArgs^ eventArgs)
                {
                    LOG_OUTPUT(L"BindingFailed Event Fired");
                    actualMessage = eventArgs->Message;
                })
            );

            auto rootStackPanel = safe_cast<StackPanel^>(XamlReader::Load(xamlString));

            TestServices::WindowHelper->WindowContent = rootStackPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_ARE_EQUAL(expectedMessage, actualMessage);
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
namespace Framework { namespace DataBinding {

    class MultiClassRegistrator
    {
    public:
        static void RegisterDependencyProperties()
        {
            Interactivity::RegisterDependencyProperties();
            MyBehavior::RegisterDependencyProperties();
            CustomControl::RegisterDependencyProperties();
        }

        static void ClearDependencyProperties()
        {
            Interactivity::ClearDependencyProperties();
            MyBehavior::ClearDependencyProperties();
            CustomControl::ClearDependencyProperties();
        }
    };

    Platform::String^ GetFilePath()
    {
        // Get the deployment directory, and then append our test's directory to the end
        auto deploymentDir = GetTestDeploymentDir();
        return ref new Platform::String(deploymentDir + L"resources\\native\\framework\\dataBinding\\");
    }

    bool BindingIntegrationTests::ClassSetup()
    {
        // It's very important to call EnsureInitialized on TestServices
        // from ClassSetup. This method will wait for the window to be
        // activated on launch, which avoids a race condition that will block
        // input from being routed to the app. It will also wait for the
        // debugger to attach when the waitForDebugger runtime parameter is
        // specified.
        CommonTestSetupHelper::CommonTestClassSetup();

        return true;
    }

    bool BindingIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml(ref new MetadataProvider(), ref new CustomMetadataRegistrar<MultiClassRegistrator>());
        return true;
    }

    bool BindingIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    ref class SCBDataSource sealed : public Microsoft::UI::Xaml::Tests::Common::CustomPropertyProviderBase
    {
        friend void BindingIntegrationTests::BindingWithMatchingSubstringPropertyName();

        xaml_media::Brush^ myBrush_;
        xaml_media::Brush^ myBrush2_;

    protected:
        void AddCustomProperties() override
        {
            AddCustomProperty(L"SCB", xaml_media::SolidColorBrush::typeid,
                MAKEPROPGET(SCBDataSource^, SCB),
                MAKEPROPSET(SCBDataSource^, SCB, xaml_media::SolidColorBrush^)
                );
            AddCustomProperty(L"MyBrush", xaml_media::Brush::typeid,
                MAKEPROPGET(SCBDataSource^, MyBrush),
                MAKEPROPSET(SCBDataSource^, MyBrush, xaml_media::Brush^)
                );
            AddCustomProperty(L"MyBrush2", xaml_media::Brush::typeid,
                MAKEPROPGET(SCBDataSource^, MyBrush2),
                MAKEPROPSET(SCBDataSource^, MyBrush2, xaml_media::Brush^)
                );
        }

    public:
        property xaml_media::SolidColorBrush^ SCB;
        property xaml_media::Brush^ MyBrush
        {
            xaml_media::Brush^ get()
            {
                return myBrush_;
            }

            void set(xaml_media::Brush^ value)
            {
                // Deliberately fire a changed event even if the value hasn't changed
                myBrush_ = value;
                FirePropertyChanged("MyBrush");
            }
        }
        property xaml_media::Brush^ MyBrush2
        {
            xaml_media::Brush^ get()
            {
                return myBrush2_;
            }

            void set(xaml_media::Brush^ value)
            {
                // Deliberately fire a changed event even if the value hasn't changed
                myBrush2_ = value;
                FirePropertyChanged("MyBrush2");
            }
        }
    };

    void BindingIntegrationTests::CanBindBackgroundToSolidColorBrush()
    {
        TestCleanupWrapper cleanup;
        using xaml_media::SolidColorBrush;

        RunOnUIThread([]()
        {
            auto dataSource = ref new SCBDataSource();
            dataSource->SCB = ref new SolidColorBrush(Microsoft::UI::Colors::Red);
            auto grid = ref new Grid;
            grid->DataContext = dataSource;

            auto binding = ref new Binding;
            binding->Path = ref new PropertyPath(L"SCB");
            grid->SetBinding(Grid::BackgroundProperty, binding);

            auto brushOnGrid = safe_cast<SolidColorBrush^>(grid->Background);
            auto brushInSource = safe_cast<SolidColorBrush^>(dataSource->SCB);
            VERIFY_IS_TRUE(
                brushOnGrid->Color.A == brushInSource->Color.A &&
                brushOnGrid->Color.R == brushInSource->Color.R &&
                brushOnGrid->Color.G == brushInSource->Color.G &&
                brushOnGrid->Color.B == brushInSource->Color.B,
                L"Grid.Background did not update");
        });
    }

    ref class PropertyOfUnknownTypeDataSource sealed : public Microsoft::UI::Xaml::Tests::Common::CustomPropertyProviderBase
    {
    protected:
        void AddCustomProperties() override
        {
            wxaml_interop::TypeName unknownTypeName = { L"UnknownNamespace.UnknownType", wxaml_interop::TypeKind::Metadata };

            AddCustomProperty(L"PropertyOfUnknownType", unknownTypeName,
                MAKEPROPGET(PropertyOfUnknownTypeDataSource^, PropertyOfUnknownType),
                MAKEPROPSET(PropertyOfUnknownTypeDataSource^, PropertyOfUnknownType, Object^)
                );
        }

    public:
        property Object^ PropertyOfUnknownType;
    };

    ref class MyConverter sealed : public IValueConverter
    {
    public:
        virtual Object^ Convert(Object^ value, wxaml_interop::TypeName, Object^, String^)
        {
            return safe_cast<double>(value) / 2.0;
        }

        virtual Object^ ConvertBack(Object^ value, wxaml_interop::TypeName, Object^, String^)
        {
            return std::wcstod(safe_cast<String^>(value)->Data(), nullptr) * 2.0;
        }
    };

    void BindingIntegrationTests::CanUpdateTwoWayBindingOnTextBox()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto bindingTarget = ref new TextBox;
            auto bindingSource = ref new TextBox;

            auto converter = ref new MyConverter;

            auto binding = ref new Binding;
            binding->Path = ref new PropertyPath(L"Width");
            binding->Mode = BindingMode::TwoWay;
            binding->Converter = converter;
            binding->Source = bindingSource;

            bindingTarget->SetBinding(TextBox::TextProperty, binding);

            bindingSource->Width = 4.0;
            VERIFY_IS_TRUE(L"2" == bindingTarget->Text, L"Invalid value of target property after changing source");

            bindingTarget->Text = L"8.0";
            VERIFY_ARE_EQUAL(16.0, bindingSource->Width, L"Invalid value of source property after changing target");
        });
    }

    void BindingIntegrationTests::CanUpdateOneWayBindingWithValueConverter()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto bindingTarget = ref new TextBox;
            auto bindingSource = ref new TextBox;

            auto converter = ref new MyConverter;

            auto binding = ref new Binding;
            binding->Path = ref new PropertyPath(L"Width");
            binding->Mode = BindingMode::OneWay;
            binding->Converter = converter;
            binding->Source = bindingSource;

            bindingTarget->SetBinding(TextBox::TextProperty, binding);

            bindingSource->Width = 4.0;
            VERIFY_IS_TRUE(L"2" == bindingTarget->Text, L"Invalid value of target property after changing source");

            // With a one-way binding, ConvertBack shouldn't be called
            bindingTarget->Text = L"8.0";
            VERIFY_ARE_EQUAL(4.0, bindingSource->Width, L"Invalid value of source property after changing target");
        });
    }

    void BindingIntegrationTests::CanBindToEnumProperty()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto bindingTarget = ref new TextBox;
            auto bindingSource = ref new TextBox;

            auto binding = ref new Binding;
            binding->Path = ref new PropertyPath(L"Visibility");
            binding->Mode = BindingMode::TwoWay;
            binding->Source = bindingSource;

            bindingTarget->SetBinding(TextBox::VisibilityProperty, binding);

            bindingSource->Visibility = Visibility::Collapsed;
            VERIFY_ARE_EQUAL(Visibility::Collapsed, bindingTarget->Visibility, L"Invalid value of target property after changing source");

            bindingTarget->Visibility = Visibility::Visible;
            VERIFY_ARE_EQUAL(Visibility::Visible, bindingSource->Visibility, L"Invalid value of source property after changing target");
        });
    }

    void BindingIntegrationTests::CanBindObjectToString()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto bindingTarget = ref new TextBox;
            auto bindingSource = ref new Button;

            auto binding = ref new Binding;
            binding->Path = ref new PropertyPath(L"Content");
            binding->Mode = BindingMode::OneWay;
            binding->Source = bindingSource;

            bindingTarget->SetBinding(TextBox::TextProperty, binding);

            auto value = ref new String(L"hello");
            bindingSource->Content = value;
            VERIFY_ARE_EQUAL(value, bindingTarget->Text, L"Invalid value of target property after changing source");

            value = ref new String(L"hello2");
            bindingSource->Content = value;
            VERIFY_ARE_EQUAL(value, bindingTarget->Text, L"Invalid value of target property after changing source");
        });
    }

    void BindingIntegrationTests::CanDefineAttachedPropertyBindingInCode()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto b1 = ref new Button;
            auto b2 = ref new Button;
            auto canvas = ref new Canvas;

            canvas->SetLeft(b1, 42.0);
            {
                auto newBinding = ref new Binding;
                newBinding->Source = b1;
                newBinding->Mode = BindingMode::OneWay;
                newBinding->Path = ref new PropertyPath(L"(Canvas.Left)");

                b2->SetBinding(canvas->LeftProperty, newBinding);
            }

            VERIFY_ARE_EQUAL(42.0, canvas->GetLeft(b2));
        });
    }

    void BindingIntegrationTests::CanDefineAttachedPropertyBindingInXaml()
    {
        TestCleanupWrapper cleanup;
        Canvas^ rootCanvas = nullptr;

        RunOnUIThread([&]()
        {
            Platform::String^ xamlContents =
                L"<Canvas xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'\r\n"
                L"        xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>\r\n"
                L"    <Button x:Name = 'rootButton' ScrollViewer.IsVerticalScrollChainingEnabled = 'true' />\r\n"
                L"    <TextBlock x:Name = 'targetTextBlock' ScrollViewer.IsVerticalScrollChainingEnabled = '{Binding ElementName=rootButton, Path=(ScrollViewer.IsVerticalScrollChainingEnabled), Mode=TwoWay}' />\r\n"
                L"</Canvas>";

            rootCanvas = safe_cast<Canvas^>(XamlReader::Load(xamlContents));
            TestServices::WindowHelper->WindowContent = rootCanvas;
        });

        TestServices::WindowHelper->WaitForIdle();

        TextBlock^ targetTextBlock = nullptr;
        Button^ rootButton = nullptr;
        RunOnUIThread([&]()
        {
            rootButton = safe_cast<Button^>(rootCanvas->FindName(L"rootButton"));
            targetTextBlock = safe_cast<TextBlock^>(rootCanvas->FindName(L"targetTextBlock"));

            VERIFY_IS_TRUE(ScrollViewer::GetIsVerticalScrollChainingEnabled(targetTextBlock), L"Binding didn't pick up expected value.");

            ScrollViewer::SetIsVerticalScrollChainingEnabled(rootButton, false);
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(ScrollViewer::GetIsVerticalScrollChainingEnabled(targetTextBlock), L"Updating binding source didn't update target.");

            ScrollViewer::SetIsVerticalScrollChainingEnabled(targetTextBlock, true);
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(ScrollViewer::GetIsVerticalScrollChainingEnabled(rootButton), L"Updating target didn't update source on a two-way binding.");
        });
    }

    void BindingIntegrationTests::BindingWithElementName()
    {
        TestCleanupWrapper cleanup;
        StackPanel^ stackPanel = nullptr;

        RunOnUIThread([&]()
        {
            Platform::String^ stackPanelXaml =
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'> "
                L"    <TextBlock x:Name = 'textBlock1' Text = 'testContent' /> "
                L"    <TextBlock x:Name = 'textBlock2' /> "
                L"</StackPanel>";

            stackPanel = safe_cast<StackPanel^>(XamlReader::Load(stackPanelXaml));
            TestServices::WindowHelper->WindowContent = stackPanel;
        });

        TestServices::WindowHelper->WaitForIdle();

        TextBlock^ textBlock1 = nullptr;
        TextBlock^ textBlock2 = nullptr;
        RunOnUIThread([&]()
        {
            textBlock1 = safe_cast<TextBlock^>(stackPanel->FindName(L"textBlock1"));
            textBlock2 = safe_cast<TextBlock^>(stackPanel->FindName(L"textBlock2"));

            VERIFY_IS_TRUE(textBlock2->Text == L"");
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            Binding^ binding = ref new Binding;
            binding->Path = ref new PropertyPath(L"Text");
            binding->ElementName = L"textBlock1";
            textBlock2->SetBinding(TextBlock::TextProperty, binding);
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(textBlock2->Text == L"testContent");
        });
    }

    void BindingIntegrationTests::CanManuallyPropagateDataContext()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto container = ref new StackPanel;

            auto tb = ref new TextBlock;
            tb->SetBinding(TextBlock::TextProperty, ref new Binding);
            tb->SetBinding(TextBlock::TagProperty, ref new Binding);
            container->Children->Append(tb);

            auto dataContextChangedRegistration = CreateSafeEventRegistration(Microsoft::UI::Xaml::Controls::StackPanel, DataContextChanged);
            dataContextChangedRegistration.Attach(
                container,
                ref new TypedEventHandler<FrameworkElement^, DataContextChangedEventArgs^>([tb](FrameworkElement^, DataContextChangedEventArgs^ args)
            {
                tb->Text = L"Set";
                args->Handled = true;
            }));

            container->DataContext = L"Test";

            VERIFY_IS_TRUE(L"Set" == tb->Text, L"DataContextChanged handler should set the TextBlock.Text");
            VERIFY_IS_NULL(tb->Tag, L"DataContext propagation should be cancelled");

            // Clear DataContext to avoid a leak
            container->ClearValue(Panel::DataContextProperty);
        });
    }

    InpcDataSource^ CreateInpcDataSource()
    {
        auto result = ref new InpcDataSource;
        result->InpcDataSourceProperty = ref new InpcDataSource;
        result->InpcDataSourceProperty->Int32Property = 1729;
        result->InpcDataSourceProperty->StringProperty = L"Inner!!!";

        result->Int32Property = 42;
        result->StringProperty = L"<Outer>";

        return result;
    }

    void BindingIntegrationTests::CanSetDataContext()
    {
        TestCleanupWrapper cleanup;
        auto rootPanel = safe_cast<Panel^>(LoadXamlFileOnUIThread(GetFilePath() + L"SingleNode.xaml"));
        RunOnUIThread([&]()
        {
            auto dataSource = CreateInpcDataSource();
            rootPanel->DataContext = dataSource;

            auto binding = ref new Binding;
            binding->Path = ref new PropertyPath(L"StringProperty");
            rootPanel->SetBinding(Panel::TagProperty, binding);

            VERIFY_ARE_EQUAL(dataSource->StringProperty, safe_cast<String^>(rootPanel->Tag), L"Binding should propagate");

            // Clear DataContext to avoid a leak
            rootPanel->ClearValue(Panel::DataContextProperty);
        });
    }

    void BindingIntegrationTests::CanSetDataContextViaSetValue()
    {
        TestCleanupWrapper cleanup;
        auto rootPanel = safe_cast<Panel^>(LoadXamlFileOnUIThread(GetFilePath() + L"SingleNode.xaml"));
        RunOnUIThread([&]()
        {
            auto dataSource = CreateInpcDataSource();
            rootPanel->SetValue(Panel::DataContextProperty, dataSource);

            auto binding = ref new Binding;
            binding->Path = ref new PropertyPath(L"StringProperty");
            rootPanel->SetBinding(Panel::TagProperty, binding);

            VERIFY_ARE_EQUAL(dataSource->StringProperty, safe_cast<String^>(rootPanel->Tag), L"Binding should propagate");

            // Clear DataContext to avoid a leak
            rootPanel->ClearValue(Panel::DataContextProperty);
        });
    }

    void BindingIntegrationTests::CanUpdateViaInpc()
    {
        TestCleanupWrapper cleanup;
        auto rootPanel = safe_cast<Panel^>(LoadXamlFileOnUIThread(GetFilePath() + L"SingleNode.xaml"));
        RunOnUIThread([&]()
        {
            auto dataSource = CreateInpcDataSource();
            rootPanel->DataContext = dataSource;

            auto binding = ref new Binding;
            binding->Path = ref new PropertyPath(L"StringProperty");
            rootPanel->SetBinding(Panel::TagProperty, binding);

            dataSource->StringProperty += L":)";

            VERIFY_ARE_EQUAL(dataSource->StringProperty, safe_cast<String^>(rootPanel->Tag), L"Binding should propagate");

            // Clear DataContext to avoid a leak
            rootPanel->ClearValue(Panel::DataContextProperty);
        });
    }

    void BindingIntegrationTests::CanUpdateOnlyAfterSettingDataContext()
    {
        TestCleanupWrapper cleanup;
        auto rootPanel = safe_cast<Panel^>(LoadXamlFileOnUIThread(GetFilePath() + L"SingleNode.xaml"));
        RunOnUIThread([&]()
        {
            auto dataSource = CreateInpcDataSource();

            auto binding = ref new Binding;
            binding->Path = ref new PropertyPath(L"StringProperty");
            rootPanel->SetBinding(Panel::TagProperty, binding);
            VERIFY_IS_NULL(rootPanel->Tag, L"Binding without data context should not propagate");

            rootPanel->DataContext = dataSource;
            VERIFY_ARE_EQUAL(dataSource->StringProperty, safe_cast<String^>(rootPanel->Tag), L"Binding should propagate");

            // Clear DataContext to avoid a leak
            rootPanel->ClearValue(Panel::DataContextProperty);
        });
    }

    void BindingIntegrationTests::CanClearValueByClearingDataContext()
    {
        TestCleanupWrapper cleanup;
        auto rootPanel = safe_cast<Panel^>(LoadXamlFileOnUIThread(GetFilePath() + L"SingleNode.xaml"));
        RunOnUIThread([&]()
        {
            auto dataSource = CreateInpcDataSource();
            rootPanel->DataContext = dataSource;

            auto binding = ref new Binding;
            binding->Path = ref new PropertyPath(L"StringProperty");
            rootPanel->SetBinding(Panel::TagProperty, binding);
            VERIFY_ARE_EQUAL(dataSource->StringProperty, rootPanel->Tag->ToString(), L"Binding should propagate");

            // Clear DataContext to avoid a leak
            rootPanel->ClearValue(Panel::DataContextProperty);

            VERIFY_IS_NULL(rootPanel->Tag, L"Clearing data context should clear bound value");
        });
    }

    // Helper to streamline setting bindings
    void SetBinding(FrameworkElement^ element, DependencyProperty^ targetProperty, String^ path, BindingMode mode = BindingMode::OneWay)
    {
        auto binding = ref new Binding;
        binding->Path = ref new PropertyPath(path);
        binding->Mode = mode;
        element->SetBinding(targetProperty, binding);
    }

    void BindingIntegrationTests::CanSetDataContextAtMultipleLevels()
    {
        TestCleanupWrapper cleanup;
        auto rootPanel = safe_cast<Panel^>(LoadXamlFileOnUIThread(GetFilePath() + L"MultipleLevels.xaml"));
        RunOnUIThread([&]()
        {
            WEX::Logging::Log::Comment(L"Find the various pieces of the tree");

            auto textBlock1 = safe_cast<TextBlock^>(rootPanel->FindName(L"textBlock1"));
            VERIFY_IS_NOT_NULL(textBlock1);
            auto panel2 = safe_cast<Panel^>(rootPanel->FindName(L"panel2"));
            VERIFY_IS_NOT_NULL(panel2);
            auto textBlock2_1 = safe_cast<TextBlock^>(rootPanel->FindName(L"textBlock2_1"));
            VERIFY_IS_NOT_NULL(textBlock2_1);
            auto canvas2_2 = safe_cast<Canvas^>(rootPanel->FindName(L"canvas2_2"));
            VERIFY_IS_NOT_NULL(canvas2_2);
            auto panel3 = safe_cast<Panel^>(rootPanel->FindName(L"panel3"));
            VERIFY_IS_NOT_NULL(panel3);
            auto panel3_1 = safe_cast<Panel^>(rootPanel->FindName(L"panel3_1"));
            VERIFY_IS_NOT_NULL(panel3_1);

            auto dataSource1 = CreateInpcDataSource();
            auto dataSource2 = CreateInpcDataSource();
            dataSource2->StringProperty = L"We are the knights...";
            dataSource2->InpcDataSourceProperty->StringProperty = L"... who say 'NI'!";

            WEX::Logging::Log::Comment(L"Set up some bindings before the data context");

            SetBinding(rootPanel, Panel::TagProperty, L"InpcDataSourceProperty.StringProperty");
            SetBinding(textBlock1, TextBlock::TextProperty, L"StringProperty");
            SetBinding(panel2, Panel::TagProperty, L"StringProperty");
            SetBinding(textBlock2_1, TextBlock::TextProperty, L"Int32Property");
            SetBinding(canvas2_2, Canvas::TagProperty, L"StringProperty");
            SetBinding(panel3, Panel::TagProperty, L"StringProperty");
            SetBinding(panel3_1, Panel::TagProperty, L"InpcDataSourceProperty.StringProperty");

            WEX::Logging::Log::Comment(L"Make sure the original default values are still set");

            VERIFY_IS_NULL(rootPanel->Tag, L"Binding without data context should not propagate");
            VERIFY_IS_TRUE(textBlock1->Text->IsEmpty(), L"Binding without data context should not propagate");
            VERIFY_IS_NULL(panel2->Tag, L"Binding without data context should not propagate");
            VERIFY_IS_TRUE(textBlock2_1->Text->IsEmpty(), L"Binding without data context should not propagate");
            VERIFY_IS_NULL(canvas2_2->Tag, L"Binding without data context should not propagate");
            VERIFY_IS_NULL(panel3->Tag, L"Binding without data context should not propagate");
            VERIFY_IS_NULL(panel3_1->Tag, L"Binding without data context should not propagate");

            WEX::Logging::Log::Comment(L"Set data context on panel2 and panel3_1. The root, textBlock1, and panel3 should be unaffected");

            panel2->DataContext = dataSource1;
            panel3_1->DataContext = dataSource2;

            VERIFY_IS_NULL(rootPanel->Tag, L"Binding without data context should not propagate");
            VERIFY_IS_TRUE(textBlock1->Text->IsEmpty(), L"Binding without data context should not propagate");
            VERIFY_ARE_EQUAL(panel2->Tag->ToString(), dataSource1->StringProperty, L"Binding should propagate");
            VERIFY_ARE_EQUAL(textBlock2_1->Text, dataSource1->Int32Property.ToString(), L"Binding should propagate via parent");
            VERIFY_ARE_EQUAL(canvas2_2->Tag->ToString(), dataSource1->StringProperty, L"Binding should propagate via parent");
            VERIFY_IS_NULL(panel3->Tag, L"Binding without data context should not propagate");
            VERIFY_ARE_EQUAL(panel3_1->Tag->ToString(), dataSource2->InpcDataSourceProperty->StringProperty, L"Binding without data context should not propagate");

            WEX::Logging::Log::Comment(L"Clear data context on panel2 and panel3_1. All values should revert to defaults");

            // Clear DataContext to avoid a leak
            panel2->ClearValue(Panel::DataContextProperty);
            panel3_1->ClearValue(Panel::DataContextProperty);
            VERIFY_IS_NULL(rootPanel->Tag, L"Binding without data context should not propagate");
            VERIFY_IS_TRUE(textBlock1->Text->IsEmpty(), L"Binding without data context should not propagate");
            VERIFY_IS_NULL(panel2->Tag, L"Binding without data context should not propagate");
            VERIFY_IS_TRUE(textBlock2_1->Text->IsEmpty(), L"Binding without data context should not propagate");
            VERIFY_IS_NULL(canvas2_2->Tag, L"Binding without data context should not propagate");
            VERIFY_IS_NULL(panel3->Tag, L"Binding without data context should not propagate");
            VERIFY_IS_NULL(panel3_1->Tag, L"Binding without data context should not propagate");
        });
    }

    void BindingIntegrationTests::CanLocalValueOverrideBinding()
    {
        TestCleanupWrapper cleanup;
        auto rootPanel = safe_cast<Panel^>(LoadXamlFileOnUIThread(GetFilePath() + L"MultipleLevels.xaml"));
        RunOnUIThread([&]()
        {
            auto textBlock1 = safe_cast<TextBlock^>(rootPanel->FindName(L"textBlock1"));
            VERIFY_IS_NOT_NULL(textBlock1);

            auto dataSource1 = CreateInpcDataSource();
            rootPanel->DataContext = dataSource1;

            SetBinding(textBlock1, TextBlock::TextProperty, L"StringProperty");

            auto explicitValue = ref new String(L"Explicit value");
            textBlock1->Text = explicitValue;

            auto dataSource2 = CreateInpcDataSource();
            dataSource2->StringProperty = L"I am the walrus...";
            rootPanel->DataContext = dataSource2;
            VERIFY_ARE_EQUAL(explicitValue, textBlock1->Text, L"Explicit value should still be set after changing data context");

            dataSource2->StringProperty = L"...surlaw eht ma I";
            VERIFY_ARE_EQUAL(explicitValue, textBlock1->Text, L"Explicit value should still be set after changing source property");

            // Clear DataContext to avoid a leak
            rootPanel->ClearValue(Panel::DataContextProperty);
        });
    }

    void BindingIntegrationTests::CanContentPresenterUpdateContentBinding()
    {
        TestCleanupWrapper cleanup;
        Button^ templatedParent = nullptr;

        RunOnUIThread([&]()
        {
            Platform::String^ xamlString =
                L"<Button xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' Visibility='Collapsed'>"
                L"  <Button.Template>"
                L"      <ControlTemplate>"
                L"          <ContentPresenter Content='{Binding StringProperty}'/>"
                L"      </ControlTemplate>"
                L"  </Button.Template>"
                L"</Button>";
            templatedParent = safe_cast<Button^>(XamlReader::Load(xamlString));
            TestServices::WindowHelper->WindowContent = templatedParent;
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto dataSource1 = CreateInpcDataSource();
            dataSource1->StringProperty = L"Hello World";
            templatedParent->DataContext = dataSource1;
            templatedParent->Visibility = Visibility::Visible;

            // UpdateLayout should cause the Button's ControlTemplate to expand
            // and the Binding to evaluate. The evaluation of the Binding
            // will create the default ContentTemplate for Button to display the
            // StringProperty.
            templatedParent->UpdateLayout();
            VERIFY_IS_NOT_NULL(templatedParent->ContentTemplateRoot);
        });
    }

    void BindingIntegrationTests::CanCreateRelativeSourceTemplatedParentBindingInCode()
    {
        TestCleanupWrapper cleanup;
        Button^ templatedParent = nullptr;
        RunOnUIThread([&]()
        {
            Platform::String^ xamlString =
                L"<Button xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <Button.Template>"
                L"      <ControlTemplate>"
                L"          <TextBlock x:Name='bindingTarget'/>"
                L"      </ControlTemplate>"
                L"  </Button.Template>"
                L"</Button>";
            templatedParent = safe_cast<Button^>(XamlReader::Load(xamlString));
            TestServices::WindowHelper->WindowContent = templatedParent;
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto bindingTarget = safe_cast<TextBlock^>(TreeHelper::GetVisualChildByName(templatedParent, L"bindingTarget"));
            auto binding = ref new Binding;
            binding->Path = ref new PropertyPath(L"TabIndex");
            binding->Mode = BindingMode::TwoWay;
            auto relativeSource = ref new RelativeSource;
            relativeSource->Mode = RelativeSourceMode::TemplatedParent;
            binding->RelativeSource = relativeSource;

            bindingTarget->SetBinding(TextBlock::TextProperty, binding);

            templatedParent->TabIndex = 2;
            VERIFY_IS_TRUE(L"2" == bindingTarget->Text, L"Binding target should update after changing source");

            bindingTarget->Text = L"4";
            VERIFY_IS_TRUE(4 == templatedParent->TabIndex, L"Binding source should update after changing target");
        });
    }

    void BindingIntegrationTests::CanBindRelativeSourceTemplatedParentInDataTemplateInControlTemplate()
    {
        TestCleanupWrapper cleanup;
        Button^ rootButton = nullptr;
        RunOnUIThread([&]()
        {
            Platform::String^ xamlString =
                L"<Button xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <Button.Template>"
                L"      <ControlTemplate>"
                L"          <ContentPresenter x:Name='templatedParent'>"
                L"              <ContentPresenter.ContentTemplate>"
                L"                  <DataTemplate>"
                L"                      <TextBlock x:Name='templateRoot' Text='{Binding Height, Mode=TwoWay, RelativeSource={RelativeSource TemplatedParent}}'/>"
                L"                  </DataTemplate>"
                L"              </ContentPresenter.ContentTemplate>"
                L"          </ContentPresenter>"
                L"      </ControlTemplate>"
                L"  </Button.Template>"
                L"</Button>";
            rootButton = safe_cast<Button^>(XamlReader::Load(xamlString));
            TestServices::WindowHelper->WindowContent = rootButton;
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto templatedParent = safe_cast<ContentPresenter^>(TreeHelper::GetVisualChildByName(rootButton, L"templatedParent"));
            auto templateRoot = safe_cast<TextBlock^>(TreeHelper::GetVisualChildByName(templatedParent, L"templateRoot"));

            rootButton->Height = 4;
            templatedParent->Height = 8;

            VERIFY_IS_TRUE(L"8" == templateRoot->Text);
        });
    }

    void BindingIntegrationTests::CanBindRelativeSourceTemplatedParentInItemsPanelTemplateInControlTemplate()
    {
        TestCleanupWrapper cleanup;
        ItemsControl^ rootItemsControl = nullptr;
        RunOnUIThread([&]()
        {
            Platform::String^ xamlString =
                L"<ItemsControl xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <ItemsControl.Template>"
                L"      <ControlTemplate>"
                L"          <ItemsControl>"
                L"              <ItemsControl.Template>"
                L"                  <ControlTemplate>"
                L"                      <ItemsPresenter x:Name='templatedParent'/>"
                L"                  </ControlTemplate>"
                L"              </ItemsControl.Template>"
                L"              <ItemsControl.ItemsPanel>"
                L"                  <ItemsPanelTemplate>"
                L"                      <StackPanel x:Name='templateRoot' Height='{Binding Height, Mode=TwoWay, RelativeSource={RelativeSource TemplatedParent}}'/>"
                L"                  </ItemsPanelTemplate>"
                L"              </ItemsControl.ItemsPanel>"
                L"          </ItemsControl>"
                L"      </ControlTemplate>"
                L"  </ItemsControl.Template>"
                L"</ItemsControl>";
            rootItemsControl = safe_cast<ItemsControl^>(XamlReader::Load(xamlString));
            TestServices::WindowHelper->WindowContent = rootItemsControl;
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto templatedParent = safe_cast<ItemsPresenter^>(TreeHelper::GetVisualChildByName(rootItemsControl, L"templatedParent"));
            auto templateRoot = safe_cast<StackPanel^>(TreeHelper::GetVisualChildByName(templatedParent, L"templateRoot"));

            rootItemsControl->Height = 4;
            templatedParent->Height = 8;

            VERIFY_ARE_EQUAL(8, templateRoot->Height);
        });
    }

    void BindingIntegrationTests::CanMoveRelativeSourceTemplatedParentBindingTarget()
    {
        TestCleanupWrapper cleanup;
        Button^ templatedParent1 = nullptr;
        Button^ templatedParent2 = nullptr;
        Canvas^ rootPanel = nullptr;
        RunOnUIThread([&]()
        {
            Platform::String^ xamlString1 =
                L"<Button xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"    <Button.Template>"
                L"        <ControlTemplate>"
                L"            <StackPanel x:Name='templateRoot'>"
                L"                <TextBlock x:Name='bindingTarget' Text='{Binding Height, Mode=OneWay, RelativeSource={RelativeSource TemplatedParent}}'/>"
                L"            </StackPanel>"
                L"        </ControlTemplate>"
                L"    </Button.Template>"
                L"</Button>";
            Platform::String^ xamlString2 =
                L"<Button xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"    <Button.Template>"
                L"        <ControlTemplate>"
                L"            <StackPanel x:Name='templateRoot'/>"
                L"        </ControlTemplate>"
                L"    </Button.Template>"
                L"</Button>";

            templatedParent1 = safe_cast<Button^>(XamlReader::Load(xamlString1));
            templatedParent2 = safe_cast<Button^>(XamlReader::Load(xamlString2));
            rootPanel = ref new Canvas;
            rootPanel->Children->Append(templatedParent1);
            rootPanel->Children->Append(templatedParent2);
            TestServices::WindowHelper->WindowContent = rootPanel;
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto templateRoot1 = safe_cast<Panel^>(TreeHelper::GetVisualChildByName(templatedParent1, L"templateRoot"));
            auto templateRoot2 = safe_cast<Panel^>(TreeHelper::GetVisualChildByName(templatedParent2, L"templateRoot"));
            auto bindingTarget = safe_cast<TextBlock^>(TreeHelper::GetVisualChildByName(templatedParent1, L"bindingTarget"));

            templatedParent1->Height = 1;
            templatedParent2->Height = 2;

            VERIFY_IS_TRUE(L"1" == bindingTarget->Text);

            templateRoot1->Children->Clear();
            templateRoot2->Children->Append(bindingTarget);

            VERIFY_IS_TRUE(L"1" == bindingTarget->Text);
        });
    }

    void BindingIntegrationTests::CanUpdateRelativeSourceTemplatedParentBindingWithValueConverter()
    {
        TestCleanupWrapper cleanup;
        Button^ templatedParent = nullptr;
        RunOnUIThread([&]()
        {
            Platform::String^ xamlString =
                L"<Button xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <Button.Template>"
                L"      <ControlTemplate>"
                L"          <TextBlock x:Name='bindingTarget'/>"
                L"      </ControlTemplate>"
                L"  </Button.Template>"
                L"</Button>";
            templatedParent = safe_cast<Button^>(XamlReader::Load(xamlString));
            TestServices::WindowHelper->WindowContent = templatedParent;
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto bindingTarget = safe_cast<TextBlock^>(TreeHelper::GetVisualChildByName(templatedParent, L"bindingTarget"));

            auto binding = ref new Binding;
            binding->Path = ref new PropertyPath(L"Width");
            binding->Mode = BindingMode::TwoWay;
            binding->Converter = ref new MyConverter;

            auto relativeSource = ref new RelativeSource;
            relativeSource->Mode = RelativeSourceMode::TemplatedParent;
            binding->RelativeSource = relativeSource;

            bindingTarget->SetBinding(TextBlock::TextProperty, binding);

            templatedParent->Width = 4.0;
            VERIFY_IS_TRUE(L"2" == bindingTarget->Text, L"Changing source should update target");

            bindingTarget->Text = "8.0";
            VERIFY_ARE_EQUAL(16.0, templatedParent->Width, L"Changing target should update source");
        });
    }

    ref class CustomConverter sealed : public IValueConverter
    {
    public:
        virtual Object^ Convert(Object^ value, wxaml_interop::TypeName targetType, Object^ parameter, String^ language)
        {
            return m_convertFunction(value, targetType, parameter, language);
        }
        virtual Object^ ConvertBack(Object^ value, wxaml_interop::TypeName targetType, Object^ parameter, String^ language)
        {
            return m_convertBackFunction(value, targetType, parameter, language);
        }
    internal:
        std::function<Object ^ (Object^, wxaml_interop::TypeName, Object^, String^)> m_convertFunction;
        std::function<Object ^ (Object^, wxaml_interop::TypeName, Object^, String^)> m_convertBackFunction;
    };

    void BindingIntegrationTests::ValidateValueConverterParameters()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto bindingTarget = ref new TextBlock;
            auto bindingSource = ref new TextBlock;

            auto converter = ref new CustomConverter;
            converter->m_convertFunction = [](Object^ value, wxaml_interop::TypeName targetType, Object^ parameter, String^ language) -> Object^
            {
                wxaml_interop::TypeName stringType = Platform::String::typeid;
                VERIFY_IS_TRUE(stringType == targetType);
                VERIFY_IS_TRUE(L"CParam" == parameter->ToString());
                VERIFY_IS_TRUE(L"en-US" == language);
                return safe_cast<double>(value) / 2.0;
            };
            converter->m_convertBackFunction = [](Object^ value, wxaml_interop::TypeName targetType, Object^ parameter, String^ language) -> Object^
            {
                wxaml_interop::TypeName doubleType = double::typeid;
                VERIFY_IS_TRUE(doubleType == targetType);
                VERIFY_IS_TRUE(L"CParam" == parameter->ToString());
                VERIFY_IS_TRUE(L"en-US" == language);
                double result = std::wcstod(safe_cast<String^>(value)->Data(), nullptr) * 2.0;
                return result.ToString();
            };

            auto binding = ref new Binding;
            binding->Path = ref new PropertyPath(L"Width");
            binding->Mode = BindingMode::TwoWay;
            binding->Converter = converter;
            binding->ConverterParameter = ref new Platform::String(L"CParam");
            binding->ConverterLanguage = L"en-US";
            binding->Source = bindingSource;

            VERIFY_IS_TRUE(L"Width" == binding->Path->Path);
            VERIFY_ARE_EQUAL(BindingMode::TwoWay, binding->Mode);
            VERIFY_ARE_EQUAL(bindingSource, binding->Source);
            VERIFY_ARE_EQUAL(converter, binding->Converter);
            VERIFY_IS_TRUE(L"CParam" == binding->ConverterParameter->ToString());
            VERIFY_IS_TRUE(L"en-US" == binding->ConverterLanguage);

            bindingTarget->SetBinding(TextBlock::TextProperty, binding);

            bindingSource->Width = 4.0;
            VERIFY_IS_TRUE(L"2" == bindingTarget->Text);

            bindingTarget->Text = L"8.0";
            VERIFY_ARE_EQUAL(16.0, bindingSource->Width);
        });
    }

    void BindingIntegrationTests::CanValueConverterExceptionPropagateToApp()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnUIThread([]()
        {
            auto bindingTarget = ref new TextBlock;
            auto bindingSource = ref new TextBlock;

            auto converter = ref new CustomConverter;
            converter->m_convertFunction = [](Object^, wxaml_interop::TypeName, Object^, String^) -> Object^
            {
                throw ref new Platform::FailureException;
            };
            converter->m_convertBackFunction = [](Object^, wxaml_interop::TypeName, Object^, String^) -> Object^
            {
                throw ref new Platform::FailureException;
            };

            auto binding = ref new Binding;
            binding->Path = ref new PropertyPath(L"Width");
            binding->Mode = BindingMode::TwoWay;
            binding->Converter = converter;
            binding->Source = bindingSource;

            VERIFY_THROWS_WINRT(
                bindingTarget->SetBinding(TextBlock::TextProperty, binding),
                Platform::Exception^,
                L"Exception thrown by Convert method should be propagated to app");

            // Verify binding wasn't set. Otherwise, we'd see another exception here
            bindingTarget->Text = L"New text";

            // Allow Convert to not throw
            converter->m_convertFunction = [](Object^ value, wxaml_interop::TypeName, Object^, String^) -> Object^
            {
                return safe_cast<double>(value) / 2.0;
            };
            bindingTarget->SetBinding(TextBlock::TextProperty, binding);

            VERIFY_THROWS_WINRT(
                bindingTarget->Text = L"Some other text",
                Platform::Exception^,
                L"Exception thrown by ConvertBack method should be propagated to app");
        });
    }

    void BindingIntegrationTests::CanValueConverterHandleSpecialXamlTypes()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto binding1 = ref new Binding;
            binding1->Source = L"Not important";

            auto converter1 = ref new CustomConverter;
            binding1->Converter = converter1;

            converter1->m_convertFunction = [](Object^ value, wxaml_interop::TypeName typeName, Object^, String^) -> Object^
            {
                auto passedType = ref new Platform::Type(typeName);
                VERIFY_ARE_EQUAL(passedType, Point::typeid);
                return Point();
            };
            auto lgb = ref new LinearGradientBrush;
            BindingOperations::SetBinding(lgb, LinearGradientBrush::StartPointProperty, binding1);

            auto binding2 = ref new Binding;
            binding2->Source = L"Not important";

            auto converter2 = ref new CustomConverter;
            binding2->Converter = converter2;

            converter2->m_convertFunction = [](Object^ value, wxaml_interop::TypeName typeName, Object^, String^) -> Object^
            {
                auto passedType = ref new Platform::Type(typeName);
                VERIFY_ARE_EQUAL(passedType, Rect::typeid);
                return Rect();
            };
            auto rg = ref new RectangleGeometry;
            BindingOperations::SetBinding(rg, RectangleGeometry::RectProperty, binding2);

            auto binding3 = ref new Binding;
            binding3->Source = L"Not important";

            auto converter3 = ref new CustomConverter;
            binding3->Converter = converter3;

            converter3->m_convertFunction = [](Object^ value, wxaml_interop::TypeName typeName, Object^, String^) -> Object^
            {
                auto passedType = ref new Platform::Type(typeName);
                VERIFY_ARE_EQUAL(passedType, Size::typeid);
                return Size();
            };
            auto arcseg = ref new ArcSegment;
            BindingOperations::SetBinding(arcseg, ArcSegment::SizeProperty, binding3);
        });
    }

    void BindingIntegrationTests::CanUnresolvedPropertyPathUseFallbackValue()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto binding = ref new Binding;
            binding->Path = ref new PropertyPath(L"ThisPropertyDoesNotExist");
            binding->FallbackValue = 1729;

            auto target = ref new TextBox;
            target->SetBinding(TextBox::TextProperty, binding);

            VERIFY_IS_TRUE(L"1729" == target->Text, L"FallbackValue should be used when PropertyPath can't be resolved");
        });
    }

    void BindingIntegrationTests::CanTypeConversionFailureUseFallbackValue()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnUIThread([]()
        {
            auto dataSource = ref new InpcDataSource;
            dataSource->StringProperty = L"abc";

            auto binding = ref new Binding;
            binding->Path = ref new PropertyPath(L"StringProperty");
            binding->FallbackValue = 16;
            binding->Mode = BindingMode::TwoWay;

            auto target = ref new Canvas;
            target->SetBinding(Canvas::WidthProperty, binding);
            target->DataContext = dataSource;

            VERIFY_ARE_EQUAL(16.0, target->Width, L"FallbackValue should be used when TypeConverter fails");

            target->Width = 32.0;
            VERIFY_IS_TRUE(L"32" == dataSource->StringProperty, L"Successful two-way TypeConverter should ignore FallbackValue");

            // Set the binding source to a convertible string, and verify that it gets picked up
            dataSource->StringProperty = L"64.0";
            VERIFY_ARE_EQUAL(64.0, target->Width, L"FallbackValue should not be used when the TypeConverter succeeds");
        });
    }

    void BindingIntegrationTests::CanTwoWayBindingRespectUpdateSourceProperty()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto testFun = [](DependencyProperty^ dp, bool useDataContext)
            {
                Platform::Object^ initialValue = ref new String(L"Initial Value");
                Platform::Object^ newValue = ref new String(L"New Value");
                auto target = ref new CustomControl;

                auto dataSource = ref new InpcDataSource;
                dataSource->ObjectProperty = initialValue;

                auto binding = ref new Binding;
                binding->Path = ref new PropertyPath(L"ObjectProperty");
                binding->Mode = BindingMode::TwoWay;
                binding->UpdateSourceTrigger = UpdateSourceTrigger::Explicit;

                if (useDataContext) {
                    target->DataContext = dataSource;
                }
                else {
                    binding->Source = dataSource;
                }

                target->SetBinding(dp, binding);
                auto bindingExpression = target->GetBindingExpression(dp);

                // Now that we are set up, let's do some actual work
                // Change the target value and verify the source isn't updated
                target->SetValue(dp, newValue);
                VERIFY_ARE_EQUAL(newValue, target->GetValue(dp), L"Target DP should always return the new value");
                VERIFY_ARE_EQUAL(initialValue, dataSource->ObjectProperty, L"Source should return the old value before UpdateSource is called");

                // Propagate update to source
                bindingExpression->UpdateSource();
                VERIFY_ARE_EQUAL(newValue, target->GetValue(dp), L"Target DP should always return the new value");
                VERIFY_ARE_EQUAL(newValue, dataSource->ObjectProperty, L"Source should return the new value after UpdateSource is called");
            };

            ref_array<DependencyProperty^, 2> propertyValues = { CustomControl::WorkingTagProperty, CustomControl::AttachedTagProperty };
            std::array<bool, 2> useDataContextValues = { false, true };

            for (auto& propertyValue : propertyValues)
            {
                for (auto& useDataContext : useDataContextValues)
                {
                    testFun(propertyValue, useDataContext);
                }
            }
        });
    }

    void BindingIntegrationTests::CanTwoWayBindingRespectUpdateSourcePropertyWithValueConverter()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto testFun = [](DependencyProperty^ dp, bool useDataContext)
            {
                Platform::Object^ initialValue = ref new String(L"Initial Value");
                Platform::Object^ newValue = ref new String(L"New Value");
                Platform::Object^ firstValueReturnedByConvert = ref new String(L"First convert");
                Platform::Object^ secondValueReturnedByConvert = ref new String(L"Second convert");
                Platform::Object^ firstValueReturnedByConvertBack = ref new String(L"First convert back");
                auto target = ref new CustomControl;

                auto dataSource = ref new InpcDataSource;
                dataSource->ObjectProperty = initialValue;

                auto binding = ref new Binding;
                binding->Path = ref new PropertyPath(L"ObjectProperty");
                binding->Mode = BindingMode::TwoWay;
                binding->UpdateSourceTrigger = UpdateSourceTrigger::Explicit;

                auto converter = ref new CustomConverter;
                converter->m_convertFunction = [=](Object^ value, wxaml_interop::TypeName typeName, Object^, String^)->Object^
                {
                    return (value == initialValue) ? firstValueReturnedByConvert : secondValueReturnedByConvert;
                };
                converter->m_convertBackFunction = [=](Object^ value, wxaml_interop::TypeName typeName, Object^, String^)->Object^
                {
                    return firstValueReturnedByConvertBack;
                };
                binding->Converter = converter;

                if (useDataContext) {
                    target->DataContext = dataSource;
                }
                else {
                    binding->Source = dataSource;
                }

                target->SetBinding(dp, binding);
                auto bindingExpression = target->GetBindingExpression(dp);

                // Now that we are set up, let's do some actual work
                VERIFY_ARE_EQUAL(firstValueReturnedByConvert, target->GetValue(dp), L"Invalid target value before target change");
                VERIFY_ARE_EQUAL(initialValue, dataSource->ObjectProperty, L"Invalid source value before target change");

                // Change the target value and verify the source isn't updated
                target->SetValue(dp, newValue);
                VERIFY_ARE_EQUAL(newValue, target->GetValue(dp), L"Target DP should always return the new value");
                VERIFY_ARE_EQUAL(initialValue, dataSource->ObjectProperty, L"Source should return the old value before UpdateSource is called");

                // Propagate update to source
                bindingExpression->UpdateSource();
                VERIFY_ARE_EQUAL(newValue, target->GetValue(dp), L"Target DP should always return the new value");
                VERIFY_ARE_EQUAL(firstValueReturnedByConvertBack, dataSource->ObjectProperty, L"Source should return the new value after UpdateSource is called");
            };

            ref_array<DependencyProperty^, 2> propertyValues = { CustomControl::WorkingTagProperty, CustomControl::AttachedTagProperty };
            std::array<bool, 2> useDataContextValues = { false, true };

            for (auto& propertyValue : propertyValues)
            {
                for (auto& useDataContext : useDataContextValues)
                {
                    testFun(propertyValue, useDataContext);
                }
            }
        });
    }

    void BindingIntegrationTests::CanTargetNullValueUpdateTarget()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto runTargetTest = [](BindingMode mode)
            {
                auto nullValue = ref new Platform::String(L"Null Value String");
                auto dataSource = ref new InpcDataSource;
                dataSource->StringProperty = nullptr;

                auto binding = ref new Binding;
                binding->Path = ref new PropertyPath(L"StringProperty");
                binding->Mode = mode;
                binding->TargetNullValue = nullValue;
                binding->Source = dataSource;

                auto target = ref new TextBox;
                target->SetBinding(TextBox::TextProperty, binding);

                VERIFY_ARE_EQUAL(nullValue, target->Text, L"TargetNullValue should have been set to target property");
            };

            const std::array<BindingMode, 3> modeArray = { BindingMode::OneTime, BindingMode::OneWay, BindingMode::TwoWay };
            for (auto& mode : modeArray)
            {
                runTargetTest(mode);
            }
        });
    }

    void BindingIntegrationTests::CanTargetNullValueUpdateSource()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto nullValueString = ref new Platform::String(L"Null Value String");
            auto dataSource = ref new InpcDataSource;
            dataSource->StringProperty = L"Some lame string";

            auto binding = ref new Binding;
            binding->Path = ref new PropertyPath(L"StringProperty");
            binding->Mode = BindingMode::TwoWay;
            binding->TargetNullValue = nullValueString;
            binding->Source = dataSource;

            auto target = ref new TextBox;
            target->SetBinding(TextBox::TextProperty, binding);

            target->Text = nullValueString;

            VERIFY_IS_NULL(dataSource->StringProperty, L"Binding should set source value to null");
        });
    }

    void BindingIntegrationTests::CanBindToUserControlContentProperty()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto myString = ref new Platform::String(L"Microsoft Bingo");
            auto binding = ref new Binding;

            binding->Mode = BindingMode::OneTime;
            binding->Source = myString;

            auto userControl = ref new UserControl;
            userControl->SetBinding(UserControl::ContentProperty, binding);
        });
    }

    void BindingIntegrationTests::CanGetBindingExpressionGetBinding()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto runTest = [](BindingMode mode, DependencyProperty^ dp, bool useDataContext)
            {
                auto target = ref new CustomControl;
                VERIFY_IS_NULL(target->GetBindingExpression(dp), L"BindingExpression should be null on target without binding set");

                auto dataSource = ref new InpcDataSource;
                dataSource->ObjectProperty = ref new Platform::String(L"Initial source value");

                auto binding = ref new Binding;
                binding->Path = ref new PropertyPath(L"ObjectProperty");
                binding->Mode = mode;

                if (useDataContext)
                {
                    target->DataContext = dataSource;
                }
                else
                {
                    binding->Source = dataSource;
                }

                target->SetBinding(dp, binding);

                auto bindingExpression = target->GetBindingExpression(dp);
                VERIFY_IS_NOT_NULL(bindingExpression, L"GetBindingExpression() should not return null for data bound target");
                VERIFY_ARE_EQUAL(dataSource, safe_cast<InpcDataSource^>(bindingExpression->DataItem), L"BindingExpression.DataItem should match the data source");
                VERIFY_ARE_EQUAL(binding, bindingExpression->ParentBinding, L"BindingExpression.ParentBinding should match binding");
            };

            std::array<bool, 2> useDataContextValues = { true, false };
            ref_array<DependencyProperty^, 2> dpValues = { CustomControl::WorkingTagProperty, CustomControl::AttachedTagProperty };
            std::array<BindingMode, 3> modeValues = { BindingMode::OneTime, BindingMode::OneWay, BindingMode::TwoWay };

            for (auto& useDataContext : useDataContextValues)
            {
                for (auto& dp : dpValues)
                {
                    for (auto& mode : modeValues)
                    {
                        runTest(mode, dp, useDataContext);
                    }
                }
            }
        });
    }

    void BindingIntegrationTests::CanBindToCollectionIndexer()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto dataSource = ref new DataStructureHolder;
            dataSource->Collection = ref new Platform::Collections::Vector < int > ;

            for (int i = 6; i >= 0; --i)
            {
                dataSource->Collection->Append(i);
            }

            // The collection is now: {6, [5], 4, 3, 2, 1, 0}

            auto binding = ref new Binding;
            binding->Path = ref new PropertyPath(L"Collection[1]");
            binding->Mode = BindingMode::TwoWay;

            auto tb = ref new TextBlock;
            tb->SetBinding(TextBlock::TextProperty, binding);
            tb->DataContext = dataSource;

            // 1) Check that the value is the current value
            // {6, [5], 4, 3, 2, 1, 0}
            VERIFY_IS_TRUE(tb->Text == L"5", L"The initial value should match");

            // 2) Insert a value at the 0th position, the previous value at the
            // 0th position should be come the new value
            // {25, [6], 5, 4, 3, 2, 1, 0}
            dataSource->Collection->InsertAt(0, 25);
            VERIFY_IS_TRUE(tb->Text == L"6", L"Value after insertion");

            // 3) Replace a value at the 1st position, that should become the new value
            // {25, [50], 5, 4, 3, 2, 1, 0}
            dataSource->Collection->SetAt(1, 50);
            VERIFY_IS_TRUE(tb->Text == L"50", L"Value after replacing");

            // 4) Remove a value at the 0th position, we should go back to 5
            // {50, [5], 4, 3, 2, 1, 0}
            dataSource->Collection->RemoveAt(0);
            VERIFY_IS_TRUE(tb->Text == L"5", L"Value after removing");

            // 5) Adding after the 1st index should not change the value
            // {50, [5], 4, 3, 2, 1, 0, 10}
            dataSource->Collection->Append(10);
            VERIFY_IS_TRUE(tb->Text == L"5", L"Adding at the end of the collection should not change the current value");

            // 6) Modifying something after the 1st index should not change the value
            // {50, [5], 25, 3, 2, 1, 0, 10}
            dataSource->Collection->SetAt(2, 25);
            VERIFY_IS_TRUE(tb->Text == L"5", L"Modifying the collection after the current value should not change the current value");

            // 7) Removing at the 1st position should change the value
            // {50, [25], 3, 2, 1, 0, 10}
            dataSource->Collection->RemoveAt(1);
            VERIFY_IS_TRUE(tb->Text == L"25", L"Removing the current value should have changed the current value");

            // 8) Clear the collection, that should make the value now empty
            // {}
            // Regression coverage for 577186 - ObservableCollection.Clear() can throw an exception when you are binding to that collection with an indexer
            dataSource->Collection->Clear();
            VERIFY_IS_TRUE(tb->Text == L"", L"The value after clearing the collection should be empty");
        });
    }

    void BindingIntegrationTests::DoesFloatBindingExpressionTriggerChange()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto dataSource = ref new InpcDataSource;
            dataSource->DoubleProperty = 0.0;

            auto binding = ref new Binding;
            binding->Path = ref new PropertyPath(L"DoubleProperty");

            auto slider = ref new Slider;

            bool propertyChanged = false;
            slider->RegisterPropertyChangedCallback(Slider::MinimumProperty,
                ref new DependencyPropertyChangedCallback([&](DependencyObject^ sender, DependencyProperty^ prop) {
                propertyChanged = true;
            }));

            slider->SetBinding(Slider::MinimumProperty, binding);
            slider->DataContext = dataSource;

            VERIFY_IS_FALSE(propertyChanged);
        });
    }

    void BindingIntegrationTests::DoesBindingExpressionPersistAfterCoercion()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto dataSource = ref new InpcDataSource;
            dataSource->DoubleProperty = 0.0;

            auto binding = ref new Binding;
            binding->Path = ref new PropertyPath(L"DoubleProperty");
            binding->Mode = BindingMode::OneWay;

            auto slider = ref new Slider;
            slider->Maximum = 100;
            double nextExpectedValue = 0;
            bool expectsNotification = true;
            slider->RegisterPropertyChangedCallback(Slider::ValueProperty,
                ref new DependencyPropertyChangedCallback([&](DependencyObject^ sender, DependencyProperty^ prop) {
                std::wstringstream s;
                s << slider->Value << L" [" << slider->Minimum << L" - " << slider->Maximum << L"]";
                Log::Comment(s.str().c_str());
                VERIFY_IS_TRUE(expectsNotification);
                if (!_isnan(nextExpectedValue))
                {
                    VERIFY_ARE_EQUAL(nextExpectedValue, slider->Value);
                }
                expectsNotification = !expectsNotification;
            }));

            slider->SetBinding(Slider::ValueProperty, binding);
            slider->DataContext = dataSource;

            // changing the minimum so that the value is coerced to be the minimum
            nextExpectedValue = 20;
            slider->Minimum = 20;
            VERIFY_IS_FALSE(expectsNotification);

            expectsNotification = true;
            // Force coercion through the bound property and verify that the Value property was coerced to Maximum (i.e. 100)
            nextExpectedValue = 100;
            dataSource->DoubleProperty = 200;
            VERIFY_IS_FALSE(expectsNotification);

            // we should not get a Value Changed notification for this:
            expectsNotification = false;
            dataSource->DoubleProperty = 400;
            // we won't have flipped this because the notification should never happen
            VERIFY_IS_FALSE(expectsNotification);

            // Verify that we haven't lost the binding when we coerced
            expectsNotification = true;
            nextExpectedValue = 50;
            dataSource->DoubleProperty = 50;
            VERIFY_IS_FALSE(expectsNotification);

            expectsNotification = true;
            nextExpectedValue = 25;
            slider->Maximum = 25;
            VERIFY_IS_FALSE(expectsNotification);
        });
    }

    void BindingIntegrationTests::CanTemplateBindCoreSourcePropertyToCustomTargetProperty()
    {
        TestCleanupWrapper cleanup;
        auto rootPanel = safe_cast<Panel^>(LoadXamlFileOnUIThread(GetFilePath() + L"TemplateBindings.xaml"));
        CustomControl^ cc1 = nullptr;
        RunOnUIThread([&]()
        {
            TestServices::WindowHelper->WindowContent = rootPanel;
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto cc1 = static_cast<CustomControl^>(TreeHelper::GetVisualChildByName(rootPanel, L"cc1"));
            auto cc1target = static_cast<CustomControl^>(TreeHelper::GetVisualChildByName(cc1, L"cc1target"));

            VERIFY_ARE_EQUAL(cc1->Width, cc1target->MyWidth);

            cc1->Width = 42;
            VERIFY_ARE_EQUAL(42, cc1target->MyWidth);

            cc1->Width = 43;
            VERIFY_ARE_EQUAL(43, cc1target->MyWidth);
        });
    }

    void BindingIntegrationTests::CanBindChildInDependencyObjectCollection()
    {
        TestCleanupWrapper cleanup;

        auto rootPanel = safe_cast<Panel^>(LoadXamlFileOnUIThread(GetFilePath() + L"Behaviors.xaml"));

        RunOnUIThread([&]()
        {
            TestServices::WindowHelper->WindowContent = rootPanel;

            auto behaviors = Interactivity::GetBehaviors(rootPanel);
            VERIFY_IS_NOT_NULL(behaviors);
            VERIFY_ARE_EQUAL(1u, behaviors->Size);

            auto actions = static_cast<MyBehavior^>(behaviors->GetAt(0))->Actions;
            VERIFY_IS_NOT_NULL(actions);
            VERIFY_ARE_EQUAL(1u, actions->Size);

            auto scb = static_cast<SolidColorBrush^>(actions->GetAt(0));
            VERIFY_IS_NOT_NULL(scb);

            rootPanel->DataContext = Colors::Red;
            VERIFY_ARE_EQUAL(Colors::Red, scb->Color);
        });

        TestServices::WindowHelper->WaitForIdle();
    }

    void BindingIntegrationTests::CanBindToAnimation()
    {
        TestCleanupWrapper cleanup;

        DoubleAnimation^ animation = nullptr;
        auto userControl = safe_cast<UserControl^>(LoadXamlFileOnUIThread(GetFilePath() + L"Animations.xaml"));

        RunOnUIThread([&]()
        {
            TestServices::WindowHelper->WindowContent = userControl;

            auto vsgs = VisualStateManager::GetVisualStateGroups(static_cast<FrameworkElement^>(userControl->Content));
            auto sb = vsgs->GetAt(0)->States->GetAt(0)->Storyboard;
            animation = static_cast<DoubleAnimation^>(sb->Children->GetAt(0));

            // WPF_HOSTING_MODE_FAILURE : To->Value is 42 here.
            // AreEqual(0.0, animation->To->Value) - Values (0.000000l, 42.000000l)
            VERIFY_ARE_EQUAL(0.0, animation->To->Value);

            userControl->UpdateLayout();
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(42.0, animation->To->Value);
        });
    }

    void BindingIntegrationTests::VerifyDataTemplateExtensions()
    {
        TestCleanupWrapper cleanup;
        ListView^ rootListView = nullptr;
        RunOnUIThread([&]()
        {
            Platform::String^ xamlString =
                L"<ListView x:Name='LV' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"</ListView>";
            rootListView = safe_cast<ListView^>(XamlReader::Load(xamlString));
            TestServices::WindowHelper->WindowContent = rootListView;
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto extension = ref new LocalDataTemplateExtension();
            DataTemplate::SetExtensionInstance(rootListView, extension);
            VERIFY_IS_TRUE(extension->Equals(DataTemplate::GetExtensionInstance(rootListView)));
        });

        TestServices::WindowHelper->WaitForIdle(false);
    }

    void BindingIntegrationTests::CanUseThemeResourceBindingBetweenColorPropertyAndSolidColorBrushValue()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            Platform::String^ xamlString =
                L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <Border.Resources>"
                L"    <SolidColorBrush x:Key='MyBrush'>Red</SolidColorBrush>"
                L"  </Border.Resources>"
                L"  <Border>"
                L"    <Border.Background>"
                L"      <SolidColorBrush Color='{ThemeResource MyBrush}' />"
                L"    </Border.Background>"
                L"  </Border>"
                L"</Border>";
            auto rootBorder = safe_cast<Border^>(XamlReader::Load(xamlString));
            auto nestedBorder = safe_cast<Border^>(rootBorder->Child);

            // Force change of theme.
            // There should not be an exception during the change, though the conversion from
            // SolidColorBrush (MyBrush) to Color should fail silently.
            rootBorder->RequestedTheme = ElementTheme::Light;
            rootBorder->RequestedTheme = ElementTheme::Dark;

            VERIFY_ARE_NOT_EQUAL(Colors::Red, safe_cast<SolidColorBrush^>(nestedBorder->Background)->Color);

            TestServices::WindowHelper->WindowContent = rootBorder;
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    void BindingIntegrationTests::DataContextChangesInParentChildTree()
    {
        TestCleanupWrapper cleanup;

        StackPanel^ parent;
        Button^ child;
        Platform::WeakReference weakRef;
        Platform::WeakReference weakRefChild;
        unsigned int changedCountParent = 0;
        unsigned int changedCountChild = 0;
        Object^ lastNewValueParent;
        Object^ lastNewValueChild;

        auto changedRegistrationParent = CreateSafeEventRegistration(Microsoft::UI::Xaml::Controls::StackPanel, DataContextChanged);
        auto changedRegistrationChild = CreateSafeEventRegistration(Microsoft::UI::Xaml::Controls::Button, DataContextChanged);

        // Setup simple parent/child tree.
        RunOnUIThread([&]()
        {
            parent = ref new StackPanel;
            child = ref new Button;

            parent->Children->Append(child);

            TestServices::WindowHelper->WindowContent = parent;
        });
        TestServices::WindowHelper->WaitForIdle(false);

        // Attach DataContextChanged listeners.
        // Do DataContext property changes and verify property values, object lifetime, events, etc.
        RunOnUIThread([&]()
        {
            changedRegistrationParent.Attach(
                parent,
                ref new TypedEventHandler<FrameworkElement^, DataContextChangedEventArgs^>(
                [&](FrameworkElement^, DataContextChangedEventArgs^ args)
                {
                    lastNewValueParent = args->NewValue;
                    changedCountParent++;
                }));
            changedRegistrationChild.Attach(
                child,
                ref new TypedEventHandler<FrameworkElement^, DataContextChangedEventArgs^>(
                [&](FrameworkElement^, DataContextChangedEventArgs^ args)
                {
                    lastNewValueChild = args->NewValue;
                    changedCountChild++;
                }));

            // Initially, set a new object on the parent's DataContext property.
            // Keep a weak ref on the object to check its lifetime later.
            auto dataContext = ref new LocalObject;
            weakRef = dataContext;

            parent->DataContext = dataContext;
            dataContext = nullptr;

            // Check the state after setting the DataContext property.
            // Both the parent's and child's DataContextChanged should have fired.
            VERIFY_IS_TRUE(changedCountParent == 1U);
            VERIFY_IS_TRUE(changedCountChild == 1U);
            VERIFY_IS_TRUE(lastNewValueParent == parent->DataContext);
            VERIFY_IS_TRUE(lastNewValueChild == child->DataContext);
            VERIFY_IS_NOT_NULL(weakRef.Resolve<LocalObject>());
            VERIFY_IS_TRUE(child->DataContext == parent->DataContext);
            VERIFY_IS_TRUE(child->GetValue(FrameworkElement::DataContextProperty) == parent->DataContext);

            // Clear DataContext on the child.
            // This should have no effect since the current value is inherited.
            child->ClearValue(FrameworkElement::DataContextProperty);

            VERIFY_IS_TRUE(changedCountParent == 1U);
            VERIFY_IS_TRUE(changedCountChild == 1U);
            VERIFY_IS_NOT_NULL(weakRef.Resolve<LocalObject>());
            VERIFY_IS_TRUE(parent->DataContext != nullptr);
            VERIFY_IS_TRUE(child->DataContext == parent->DataContext);
            VERIFY_IS_TRUE(child->GetValue(FrameworkElement::DataContextProperty) == parent->DataContext);

            // Reset the parent's DataContext to a new object.
            // Both the parent's and child's DataContextChanged should fire.
            // The original data object should be gone.
            parent->DataContext = ref new LocalObject;

            VERIFY_IS_TRUE(changedCountParent == 2U);
            VERIFY_IS_TRUE(changedCountChild == 2U);
            VERIFY_IS_TRUE(lastNewValueParent == parent->DataContext);
            VERIFY_IS_TRUE(lastNewValueChild == child->DataContext);
            VERIFY_IS_NULL(weakRef.Resolve<LocalObject>());
            VERIFY_IS_TRUE(parent->DataContext != nullptr);
            VERIFY_IS_TRUE(child->DataContext == parent->DataContext);
            VERIFY_IS_TRUE(child->GetValue(FrameworkElement::DataContextProperty) == parent->DataContext);

            weakRef = parent->DataContext;

            // Set child's DataContext to a new object.
            // Only the child's DataContextChanged should fire.
            // DataContextChangedArgs.NewValue should be the new object.
            child->DataContext = ref new LocalObject;

            VERIFY_IS_TRUE(changedCountParent == 2U);
            VERIFY_IS_TRUE(changedCountChild == 3U);
            VERIFY_IS_TRUE(lastNewValueParent == parent->DataContext);
            VERIFY_IS_TRUE(lastNewValueChild == child->DataContext);
            VERIFY_IS_NOT_NULL(weakRef.Resolve<LocalObject>());
            VERIFY_IS_TRUE(parent->DataContext != nullptr);
            VERIFY_IS_TRUE(child->DataContext != nullptr);
            VERIFY_IS_TRUE(child->DataContext != parent->DataContext);
            VERIFY_IS_TRUE(child->GetValue(FrameworkElement::DataContextProperty) != parent->DataContext);

            weakRefChild = child->DataContext;

            // Clear DataContext on the child.
            // Only the child's DataContextChanged event should fire.
            // DataContextChangedArgs.NewValue should be the inherited object.
            child->ClearValue(FrameworkElement::DataContextProperty);

            VERIFY_IS_TRUE(changedCountParent == 2U);
            VERIFY_IS_TRUE(changedCountChild == 4U);
            VERIFY_IS_TRUE(lastNewValueParent == parent->DataContext);
            VERIFY_IS_TRUE(lastNewValueChild == parent->DataContext);
            VERIFY_IS_NOT_NULL(weakRef.Resolve<LocalObject>());
            VERIFY_IS_NULL(weakRefChild.Resolve<LocalObject>());
            VERIFY_IS_TRUE(parent->DataContext != nullptr);
            VERIFY_IS_TRUE(child->DataContext != nullptr);
            VERIFY_IS_TRUE(child->DataContext == parent->DataContext);
            VERIFY_IS_TRUE(child->GetValue(FrameworkElement::DataContextProperty) == parent->DataContext);

            // Reset the parent's DataContext again to a new object.
            // Both the parent's and child's DataContextChanged events should fire.
            parent->DataContext = ref new LocalObject;

            VERIFY_IS_TRUE(changedCountParent == 3U);
            VERIFY_IS_TRUE(changedCountChild == 5U);
            VERIFY_IS_TRUE(lastNewValueParent == parent->DataContext);
            VERIFY_IS_TRUE(lastNewValueChild == parent->DataContext);
            VERIFY_IS_NULL(weakRef.Resolve<LocalObject>());
            VERIFY_IS_TRUE(parent->DataContext != nullptr);
            VERIFY_IS_TRUE(child->DataContext == parent->DataContext);
            VERIFY_IS_TRUE(child->GetValue(FrameworkElement::DataContextProperty) == parent->DataContext);

            // Finally, clear the parent's DataContext.
            // Both the parent's and child's DataContextChanged events should fire.
            // DataContextChangedArgs.NewValue should be null.
            parent->ClearValue(FrameworkElement::DataContextProperty);

            VERIFY_IS_TRUE(changedCountParent == 4U);
            VERIFY_IS_TRUE(changedCountChild == 6U);
            VERIFY_IS_NULL(lastNewValueParent);
            VERIFY_IS_NULL(lastNewValueChild);
            VERIFY_IS_NULL(parent->DataContext);
            VERIFY_IS_TRUE(child->DataContext == parent->DataContext);
            VERIFY_IS_TRUE(child->GetValue(FrameworkElement::DataContextProperty) == parent->DataContext);
        });
    }

    // Test when an InheritanceContext change occurs, to start binding
    void BindingIntegrationTests::InheritanceContextChange()
    {
        TestCleanupWrapper cleanup;

        StackPanel^ stackPanel = nullptr;
        Storyboard^ storyboard = nullptr;
        DoubleAnimationUsingKeyFrames^ animation = nullptr;
        wfc::IVector<VisualStateGroup^>^ visualStateGroups = nullptr;

        RunOnUIThread([&]()
        {
            // Create StackPanel with a VisualState without a storyboard and put it in the visual tree
            Platform::String^ stackPanelXaml =
            L"<StackPanel Width='100' Height='100' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
            L"   <VisualStateManager.VisualStateGroups>"
            L"     <VisualStateGroup>"
            L"      <VisualState>"
            L"      </VisualState>"
            L"    </VisualStateGroup>"
            L"  </VisualStateManager.VisualStateGroups>"
            L"</StackPanel>";
            stackPanel = safe_cast<StackPanel^>(XamlReader::Load(stackPanelXaml));
            TestServices::WindowHelper->WindowContent = stackPanel;

           // Set DataContext, which will be bound later to DoubleAnimationUsingKeyFrames.AutoReverse
           stackPanel->DataContext = true;

            // Create Storyboard with a binding in an animation.
            Platform::String^ storyboardXaml =
                L"<Storyboard x:Name='storyboard1' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <DoubleAnimationUsingKeyFrames"
                L"    Storyboard.TargetName='storyboardTarget'"
                L"    Storyboard.TargetProperty='Width'"
                L"    Duration='0:0:2'"
                L"    AutoReverse='{Binding}'>"
                L"    <LinearDoubleKeyFrame Value='50' KeyTime='0:0:1'/>"
                L"    <LinearDoubleKeyFrame Value='60' KeyTime='0:0:2'/>"
                L"  </DoubleAnimationUsingKeyFrames>"
                L"</Storyboard>";
            storyboard = safe_cast<Storyboard^>(XamlReader::Load(storyboardXaml));

            animation = static_cast<DoubleAnimationUsingKeyFrames^>(storyboard->Children->GetAt(0));
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // Verify that animation's AutoReverse property is not bound to StackPanel's DataContext
            VERIFY_ARE_EQUAL(false, animation->AutoReverse);

            // Add animation as a property value of StackPanel.
            stackPanel->Tag = animation;
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // Verify that animation's AutoReverse property is not bound to StackPanel's DataContext because
            // adding to Tag property will not give the animation an Inheritance Context
            VERIFY_ARE_EQUAL(false, animation->AutoReverse);

            // Add animation to StackPanel's visual state.
            visualStateGroups = VisualStateManager::GetVisualStateGroups(stackPanel);
            visualStateGroups->GetAt(0)->States->GetAt(0)->Storyboard = storyboard;
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // Verify that animation's AutoReverse property is  bound to StackPanel's DataContext because
            // adding it to the StackPanel visual tree gives the animation an Inheritance Context
            VERIFY_ARE_EQUAL(true, animation->AutoReverse);
       });
    }

    void BindingIntegrationTests::DataContextObjectIdentity()
    {
        TestCleanupWrapper cleanup;

        // WinRT object set in code
        RunOnUIThread([]()
        {
            auto parent = ref new StackPanel;
            auto child = ref new Button;
            parent->Children->Append(child);

            parent->DataContext = ref new LocalObject;
            VERIFY_IS_TRUE(child->DataContext == parent->DataContext);
        });

        // String set in code
        RunOnUIThread([]()
        {
            auto parent = ref new StackPanel;
            auto child = ref new Button;
            parent->Children->Append(child);

            parent->DataContext = L"StringDataContext";
            VERIFY_IS_TRUE(child->DataContext == parent->DataContext);
        });

        // WinRT object set in xaml
        RunOnUIThread([]()
        {
            Platform::String^ xamlString =
                L"<StackPanel"
                L"  xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <StackPanel.DataContext>"
                L"    <Grid />"
                L"  </StackPanel.DataContext>"
                L"  <Button />"
                L"</StackPanel>";

            auto parent = safe_cast<StackPanel^>(XamlReader::Load(xamlString));
            auto child = safe_cast<Button^>(parent->Children->GetAt(0));

            VERIFY_IS_TRUE(child->DataContext == parent->DataContext);
        });

        // String set in xaml
        // See Reading DataContext doesn't respect object identity (TH regression)
        /*
        RunOnUIThread([]()
        {
            Platform::String^ xamlString =
                L"<StackPanel"
                L"  xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"  DataContext='Hello'>"
                L"  <Button />"
                L"</StackPanel>";

            auto parent = safe_cast<StackPanel^>(XamlReader::Load(xamlString));
            auto child = safe_cast<Button^>(parent->Children->GetAt(0));

            VERIFY_IS_TRUE(child->DataContext == parent->DataContext);
        });
        */
    }

    template<typename T>
    T ConvertValue(::Platform::Object^ value)
    {
        ::Platform::Object^ convertedObjectValue = ::Microsoft::UI::Xaml::Markup::XamlBindingHelper::ConvertValue(T::typeid, value);
        return safe_cast<T>(convertedObjectValue);
    }

    template<typename T>
    T^ ConvertRefValue(::Platform::Object^ value)
    {
        ::Platform::Object^ convertedObjectValue = ::Microsoft::UI::Xaml::Markup::XamlBindingHelper::ConvertValue(T::typeid, value);
        return safe_cast<T^>(convertedObjectValue);
    }

    void BindingIntegrationTests::CanConvertFromStringToPrimitiveType()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            // String -> Primitive Type
            VERIFY_ARE_EQUAL(ConvertValue<short>("27"), 27);
            VERIFY_ARE_EQUAL(ConvertValue<unsigned short>("27"), (unsigned short)27);
            VERIFY_ARE_EQUAL(ConvertValue<int>("27"), 27);
            VERIFY_ARE_EQUAL(ConvertValue<unsigned int>("27"), (unsigned int)27);
            VERIFY_ARE_EQUAL(ConvertValue<__int64>("27"), 27);
            VERIFY_ARE_EQUAL(ConvertValue<unsigned __int64>("27"), (unsigned __int64)27);
            VERIFY_ARE_EQUAL(ConvertValue<float>("27"), 27.0);
            VERIFY_ARE_EQUAL(ConvertValue<double>("27"), 27.0);
        });
    }

    void BindingIntegrationTests::CanConvertFromStringToRefType()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            // String -> Solid Color Brush
            VERIFY_ARE_EQUAL(ConvertRefValue<::Microsoft::UI::Xaml::Media::SolidColorBrush>("red")->Color, ::Microsoft::UI::Colors::Red);

            // String -> Uri
            ::Platform::String^ uriStringValue = "http://static-hp-wus.s-msn.com/sc/homepage/i/65/e8a77758e8644573ba5d41ada16e8c.jpg";
            VERIFY_ARE_EQUAL(ConvertRefValue<::Windows::Foundation::Uri>(uriStringValue)->AbsoluteUri, uriStringValue);

            // String -> Bitmap Image
            VERIFY_ARE_EQUAL(ConvertRefValue<::Microsoft::UI::Xaml::Media::Imaging::BitmapImage>(uriStringValue)->UriSource->AbsoluteUri, uriStringValue);
        });
    }

    void BindingIntegrationTests::CanConvertFromStringToEnumType()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            // String -> Visibility
            VERIFY_ARE_EQUAL(ConvertValue<::Microsoft::UI::Xaml::Visibility>("Collapsed"), ::Microsoft::UI::Xaml::Visibility::Collapsed);
            VERIFY_ARE_EQUAL(ConvertValue<::Microsoft::UI::Xaml::Visibility>("1"), ::Microsoft::UI::Xaml::Visibility::Collapsed);
        });
    }

    void BindingIntegrationTests::CanConvertFromTypeToType()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            // Uri -> Bitmap Image
            ::Windows::Foundation::Uri^ uriValue = ref new ::Windows::Foundation::Uri("http://static-hp-wus.s-msn.com/sc/homepage/i/65/e8a77758e8644573ba5d41ada16e8c.jpg");
            VERIFY_ARE_EQUAL(ConvertRefValue<::Microsoft::UI::Xaml::Media::Imaging::BitmapImage>(uriValue)->UriSource->AbsoluteUri, uriValue->AbsoluteUri);
        });
    }

    // TextBlock started sending property change notifications even when its property values didn't change
    // This caused an app break in Blue, because the app also failed to filter its property change notifications
    // and in Blue, prop changes were async, meaning the Binding expression wasn't able to catch this ping-ponging
    // via its reentrancy check.
    void BindingIntegrationTests::CanCreateTwoWayBindingToTextBlocks()
    {
        TestCleanupWrapper cleanup;
        using xaml_media::SolidColorBrush;

        SCBDataSource^ dataSource;
        TextBlock^ tb;
        TextBlock^ tb2;

        RunOnUIThread([&]
        {
            dataSource = ref new SCBDataSource();
            dataSource->MyBrush = ref new SolidColorBrush(Microsoft::UI::Colors::Red);
            tb = ref new TextBlock;
            tb->DataContext = dataSource;

            auto binding = ref new Binding;
            binding->Path = ref new PropertyPath(L"MyBrush");
            binding->Mode = BindingMode::TwoWay;
            tb->SetBinding(TextBlock::ForegroundProperty, binding);

            tb2 = ref new TextBlock;
            tb2->DataContext = dataSource;

            binding = ref new Binding;
            binding->Path = ref new PropertyPath(L"MyBrush");
            binding->Mode = BindingMode::TwoWay;
            tb2->SetBinding(TextBlock::ForegroundProperty, binding);

            dataSource->MyBrush = ref new SolidColorBrush(Microsoft::UI::Colors::Blue);

            TestServices::WindowHelper->WindowContent = tb;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]
        {
            auto brushOnTb = safe_cast<SolidColorBrush^>(tb->Foreground);
            auto brushInSource = safe_cast<SolidColorBrush^>(dataSource->MyBrush);
            VERIFY_IS_TRUE(
                brushOnTb->Color.A == brushInSource->Color.A &&
                brushOnTb->Color.R == brushInSource->Color.R &&
                brushOnTb->Color.G == brushInSource->Color.G &&
                brushOnTb->Color.B == brushInSource->Color.B,
                L"TextBlock.Foreground did not update");
        });
    }

    void RunBindingUpdatesOnDOVariation(BindingMode mode)
    {
        StackPanel^ rootPanel;
        RunOnUIThread([&]
        {
            Platform::String^ xamlContent =
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' x:Name='root' "
                L" xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'> "
                L"  <TextBlock Grid.Row='0' Grid.RowSpan='1' Text='Hello World!!!' x:Name='myTextBlock' Height='30' Width='55'"
                L"            FontSize='12' Foreground='Red' LineHeight='25' RenderTransformOrigin='0.5,0.5' > "
                L"   <TextBlock.Resources>"
                L"     <SolidColorBrush x:Key='scb'/>"
                L"     <Storyboard x:Name='myStoryboard'>"
                L"          <DoubleAnimation Storyboard.TargetName='MyAnimatedRectangle' Storyboard.TargetProperty='Opacity'"
                L"                           From='0.1' To='0.8' Duration='0:0:5' FillBehavior='Stop'/> "
                L"     </Storyboard>"
                L"   </TextBlock.Resources>"
                L"   <TextBlock.RenderTransform>"
                L"      <TransformGroup>"
                L"            <ScaleTransform ScaleX='1' ScaleY='1'/>"
                L"            <SkewTransform AngleX='0' AngleY='0'/>"
                L"            <RotateTransform Angle='0'/>"
                L"            <TranslateTransform X='0' Y='0'/>"
                L"        </TransformGroup>"
                L"    </TextBlock.RenderTransform>"
                L"  </TextBlock>"
                L"  <TextBox Text='Starting text' x:Name='myTextBox' Width='200' Height='45' Padding='8,3,8,5'/> "
                L"  <TextBox Text='Starting text2' x:Name='myTextBox2' Width='200' Padding='8,3,8,5'/> "
                L"  <TextBox Text='Dummy focus target' Width='200' Padding='8,3,8,5'/> "
                L"  <TextBox Text='Dummy focus target2' Width='200' Padding='8,3,8,5'/> "
                L"  <TextBlock Height='{Binding Width, Mode=TwoWay, RelativeSource={RelativeSource Self}}' /> "
                L"  <TextBlock Text='Test ElementName' x:Name='enSource' /> "
                L"  <TextBlock Text='{Binding Text, ElementName=enSource}' /> "
                L"</StackPanel>";
            rootPanel = safe_cast<StackPanel^>(XamlReader::Load(xamlContent));
            VERIFY_IS_NOT_NULL(rootPanel);
            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        TextBlock^ textBlock1;
        TextBox^ textBox1;
        Platform::String^ newSourceValue = L"new text";
        Platform::String^ newTargetValue = L"changed text on target";
        Platform::String^ valueTargetBefore;
        Platform::String^ valueSourceBefore;
        RunOnUIThread([&]
        {
            textBlock1 = safe_cast<TextBlock^>(TreeHelper::GetVisualChildByName(rootPanel, L"myTextBlock"));
            VERIFY_IS_NOT_NULL(textBlock1);
            textBox1 = safe_cast<TextBox^>(TreeHelper::GetVisualChildByName(rootPanel, L"myTextBox"));
            VERIFY_IS_NOT_NULL(textBox1);

            auto binding = ref new Binding;
            binding->Source = textBlock1;
            binding->Mode = mode;
            binding->Path = ref new PropertyPath(L"Text");

            Log::Comment(L"1. set a binding on a target");
            valueTargetBefore = textBox1->Text;
            valueSourceBefore = textBlock1->Text;
            textBox1->SetBinding(TextBox::TextProperty, binding);

            VERIFY_ARE_EQUAL(valueSourceBefore, textBox1->Text);
            VERIFY_ARE_EQUAL(valueSourceBefore, textBlock1->Text);

            Log::Comment(L"2. change the value on the source path");
            valueTargetBefore = textBox1->Text;
            valueSourceBefore = textBlock1->Text;
            textBlock1->Text = newSourceValue;

            if (mode == BindingMode::OneTime)
            {
                VERIFY_ARE_EQUAL(valueTargetBefore, textBox1->Text);
            }
            else
            {
                VERIFY_ARE_EQUAL(newSourceValue, textBox1->Text);
            }
            VERIFY_ARE_EQUAL(newSourceValue, textBlock1->Text);

            Log::Comment(L"3. change the value on the target path");
            valueTargetBefore = textBox1->Text;
            valueSourceBefore = textBlock1->Text;
            textBox1->Text = newTargetValue;

            Log::Comment(L"Changing the focus to the control programmatically so the source updates");
            VERIFY_IS_TRUE(textBox1->Focus(FocusState::Programmatic));
        });
        TestServices::WindowHelper->WaitForIdle();
        TestServices::KeyboardHelper->Tab();
        TestServices::WindowHelper->WaitForIdle();
        TestServices::KeyboardHelper->Tab();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]
        {
            VERIFY_ARE_EQUAL(newTargetValue, textBox1->Text);
            if (mode == BindingMode::TwoWay)
            {
                VERIFY_ARE_EQUAL(newTargetValue, textBlock1->Text);
            }
            else
            {
                VERIFY_ARE_EQUAL(valueSourceBefore, textBlock1->Text);
            }

            Log::Comment(L"4. change the value on the source path again");
            Platform::String^ newSourceValue2 = L"new text again";
            valueTargetBefore = textBox1->Text;
            valueSourceBefore = textBlock1->Text;
            textBlock1->Text = newSourceValue2;

            if (mode == BindingMode::TwoWay)
            {
                VERIFY_ARE_EQUAL(newSourceValue2, textBox1->Text);
            }
            else
            {
                VERIFY_ARE_EQUAL(valueTargetBefore, textBox1->Text);
            }
            VERIFY_ARE_EQUAL(newSourceValue2, textBlock1->Text);
            TestServices::WindowHelper->WindowContent = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    void BindingIntegrationTests::TestBindingUpdatesOnDO()
    {
        TestCleanupWrapper cleanup;
        RunBindingUpdatesOnDOVariation(BindingMode::OneWay);
        RunBindingUpdatesOnDOVariation(BindingMode::OneTime);
        RunBindingUpdatesOnDOVariation(BindingMode::TwoWay);
    }

    void BindingIntegrationTests::CanCombineDataContextChangedEventWithDataContextBindingOnSameElement()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto container = ref new StackPanel();

            auto myBinding = ref new Binding();
            myBinding->Path = ref new PropertyPath(L"Tag");
            myBinding->Source = container;
            container->SetBinding(FrameworkElement::DataContextProperty, myBinding);

            String^ receivedValue = nullptr;

            auto dataContextChangedRegistration = CreateSafeEventRegistration(Microsoft::UI::Xaml::Controls::StackPanel, DataContextChanged);
            dataContextChangedRegistration.Attach(
                container,
                ref new TypedEventHandler<FrameworkElement^, DataContextChangedEventArgs^>([&receivedValue](FrameworkElement^, DataContextChangedEventArgs^ args)
            {
                receivedValue = safe_cast<String^>(args->NewValue);
            }));

            container->Tag = "hello";

            VERIFY_ARE_STRINGS_EQUAL(L"hello", receivedValue->Data());
        });
    }


    ref class StringDataSource sealed : public Microsoft::UI::Xaml::Tests::Common::CustomPropertyProviderBase
    {
        Platform::String^ value_;
    protected:
        void AddCustomProperties() override
        {
            AddCustomProperty(L"Value", Platform::String::typeid,
                MAKEPROPGET(StringDataSource^, Value),
                MAKEPROPSET(StringDataSource^, Value, Platform::String^)
                );
        }
    public:
        property Platform::String^ Value
        {
            Platform::String^ get() { return value_; }
            void set(Platform::String^ value)
            {
                if (value != value_) {
                    value_ = value;
                    FirePropertyChanged(L"Value");
                }
            }
        }
    };

    void BindingIntegrationTests::VerifySyncUpdatesFromBinding()
    {
        TestCleanupWrapper cleanup;
        TextBlock^ tb1 = nullptr;
        TextBlock^ tb2 = nullptr;
        StringDataSource^ source = ref new StringDataSource;

        RunOnUIThread([&]
        {
            tb1 = ref new TextBlock;
            tb2 = ref new TextBlock;
            source->Value = L"original";

            // Create an asymmetric ValueConverter so we can see if the TwoWay binding mistakenly bounces back to the source.
            auto converter = ref new CustomConverter;
            converter->m_convertFunction = [](Object^ value, wxaml_interop::TypeName targetType, Object^ parameter, String^ language) -> Platform::String^
            {
                auto valueString = safe_cast<Platform::String^>(value);
                if (valueString == L"original")
                    return L"converted";
                else
                    return L"changed";

            };
            converter->m_convertBackFunction = [](Object^ value, wxaml_interop::TypeName targetType, Object^ parameter, String^ language) -> Platform::String^
            {
                return L"ConvertedBack";
            };

            auto bindingMaker = [&]
            {
                auto binding = ref new Binding;
                binding->Path = ref new PropertyPath(L"Value");
                binding->Mode = BindingMode::TwoWay;
                binding->Converter = converter;
                binding->Source = source;
                return binding;
            };

            tb1->SetBinding(TextBlock::TextProperty, bindingMaker());
            tb2->SetBinding(TextBlock::TextProperty, bindingMaker());

            auto rootPanel = ref new StackPanel;
            rootPanel->Children->Append(tb1);
            rootPanel->Children->Append(tb2);

            // These updates should propagate immediately
            VERIFY_IS_TRUE(L"original" == source->Value);
            VERIFY_IS_TRUE(L"converted" == tb1->Text);
            VERIFY_IS_TRUE(L"converted" == tb2->Text);

            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]
        {
            // These values shouldn't have changed due to some async update, either
            VERIFY_IS_TRUE(L"original" == source->Value);
            VERIFY_IS_TRUE(L"converted" == tb1->Text);
            VERIFY_IS_TRUE(L"converted" == tb2->Text);

            TestServices::WindowHelper->WindowContent = nullptr;
        });
    }

    void BindingIntegrationTests::BindingWithMatchingSubstringPropertyName()
    {
        TestCleanupWrapper cleanup;

        using xaml_media::SolidColorBrush;
        SCBDataSource^ dataSource;
        TextBlock^ tb;

        RunOnUIThread([&]
        {
            dataSource = ref new SCBDataSource();
            dataSource->MyBrush = ref new SolidColorBrush(Microsoft::UI::Colors::Red);
            tb = ref new TextBlock;
            tb->DataContext = dataSource;

            auto binding = ref new Binding;
            binding->Path = ref new PropertyPath(L"MyBrush2");
            binding->Mode = BindingMode::OneWay;
            tb->SetBinding(TextBlock::ForegroundProperty, binding);

            // Set source MyBrush2 property.
            dataSource->MyBrush2 = ref new SolidColorBrush(Microsoft::UI::Colors::Blue);

            TestServices::WindowHelper->WindowContent = tb;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]
        {
            // The target brush should be blue now, same as the source.
            auto targetBrush = safe_cast<SolidColorBrush^>(tb->Foreground);
            VERIFY_ARE_EQUAL(targetBrush->Color, Microsoft::UI::Colors::Blue);

            // Quietly set the source brush -- don't through the setter
            // so it won't signal the change.
            dataSource->myBrush2_ = ref new SolidColorBrush(Microsoft::UI::Colors::Red);

            // Set MyBrush, which has a name that's a substring of MyBrush2.
            // This shouldn't cause a re-read of the MyBrush2 property,
            // so the target shouldn't change.
            dataSource->MyBrush = dataSource->myBrush2_;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]
        {
            // Verify target brush hasn't changed.
            auto targetBrush = safe_cast<SolidColorBrush^>(tb->Foreground);
            VERIFY_ARE_EQUAL(targetBrush->Color, Microsoft::UI::Colors::Blue);
        });
    }


    ref class IndexedPropertyProvider sealed
        : public Microsoft::UI::Xaml::Tests::Common::CustomPropertyProviderBase
    {
        friend void BindingIntegrationTests::BindingCustomPropertyProviderOneWayIndexLookup();
        Platform::Collections::Map<int, Object^>^ entries_;

    public:
        IndexedPropertyProvider()
        {
            entries_ = ref new Platform::Collections::Map<int, Object^ >;
        }

        property ::Windows::Foundation::Collections::IMap<int, Object^>^ Entries
        {
            ::Windows::Foundation::Collections::IMap<int, Object^>^ get()
            {
                return entries_;
            }
        }

        void OnEntriesChanged(Platform::String^ name)
        {
            FirePropertyChanged(name);
        }

    protected:
        void AddCustomProperties() override
        {
            ::Windows::UI::Xaml::Interop::TypeName typeName;
            typeName.Kind = ::Windows::UI::Xaml::Interop::TypeKind::Primitive;
            typeName.Name = L"Object";

            AddCustomIndexedProperty(L"Item", typeName,
                MAKEPROPGETIDX(IndexedPropertyProvider^, entries_, int),
                MAKEPROPSETIDX(IndexedPropertyProvider^, entries_, Object^, int));
        }
    };

    void BindingIntegrationTests::BindingCustomPropertyProviderOneWayIndexLookup()
    {
        RunOnUIThread([&] {
            SCBDataSource^ brushDataSource = ref new SCBDataSource();
            brushDataSource->MyBrush = ref new SolidColorBrush(Microsoft::UI::Colors::Red);

            auto dataSource = ref new IndexedPropertyProvider;
            dataSource->Entries->Insert(0, brushDataSource);

            auto container1 = ref new StackPanel();
            auto container2 = ref new StackPanel();

            container1->Tag = dataSource;
            auto myBinding = ref new Binding();
            myBinding->Path = ref new PropertyPath(L"Tag[0].MyBrush");
            myBinding->Source = container1;
            container2->SetBinding(FrameworkElement::TagProperty, myBinding);
            VERIFY_ARE_EQUAL(brushDataSource->MyBrush->GetHashCode(), container2->Tag->GetHashCode());
        });
    }

    void BindingIntegrationTests::BindingIVectorOneWayIndexLookup()
    {
        RunOnUIThread([&] {
            SCBDataSource^ brushDataSource = ref new SCBDataSource();
            brushDataSource->MyBrush = ref new SolidColorBrush(Microsoft::UI::Colors::Red);

            auto dataSource = ref new Platform::Collections::Vector<SCBDataSource^>();
            dataSource->Append(brushDataSource);
            auto container1 = ref new StackPanel();
            auto container2 = ref new StackPanel();

            container1->Tag = dataSource;
            auto myBinding = ref new Binding();
            myBinding->Path = ref new PropertyPath(L"Tag[0].MyBrush");
            myBinding->Source = container1;
            container2->SetBinding(FrameworkElement::TagProperty, myBinding);
            VERIFY_ARE_EQUAL(brushDataSource->MyBrush->GetHashCode(), container2->Tag->GetHashCode());
        });
    }

    void BindingIntegrationTests::BindingIVectorIndexLookupTwoWayConverter()
    {
        RunOnUIThread([&] {

            auto aObj1 = ref new ArbitraryObject;
            auto aObj2 = ref new ArbitraryObject;

            auto dataSource = ref new Platform::Collections::Vector<ArbitraryObject^>();
            dataSource->Append(aObj1);
            auto container1 = ref new StackPanel();
            auto container2 = ref new StackPanel();

            container1->Tag = dataSource;
            auto myBinding = ref new Binding();
            myBinding->Path = ref new PropertyPath(L"Tag[0]");
            myBinding->Source = container1;
            myBinding->Mode = BindingMode::TwoWay;

            auto converter = ref new CustomConverter;
            myBinding->Converter = converter;

            converter->m_convertFunction = [&](Object^ value, wxaml_interop::TypeName targetType, Object^ parameter, String^ language) -> Object^
            {
                VERIFY_ARE_EQUAL(targetType.Kind, wxaml_interop::TypeKind::Primitive);
                VERIFY_ARE_STRINGS_EQUAL(targetType.Name->Data(), L"Object");
                VERIFY_ARE_EQUAL(value->GetHashCode(), aObj1->GetHashCode());
                return value;
            };

            converter->m_convertBackFunction = [&](Object^ value, wxaml_interop::TypeName targetType, Object^ parameter, String^ language) -> Object^
            {
                VERIFY_ARE_EQUAL(targetType.Kind, wxaml_interop::TypeKind::Primitive);
                VERIFY_ARE_STRINGS_EQUAL(targetType.Name->Data(), L"Object");
                VERIFY_ARE_EQUAL(value->GetHashCode(), aObj2->GetHashCode());
                return value;
            };

            container2->SetBinding(FrameworkElement::TagProperty, myBinding);
            VERIFY_ARE_EQUAL(aObj1->GetHashCode(), container2->Tag->GetHashCode());
            container2->Tag = aObj2;
            VERIFY_ARE_EQUAL(dataSource->GetAt(0)->GetHashCode(), aObj2->GetHashCode());
        });
    }

    void BindingIntegrationTests::BindingIMapKeyLookupTwoWayConverter()
    {
        RunOnUIThread([&] {

            auto aObj1 = ref new ArbitraryObject;
            auto aObj2 = ref new ArbitraryObject;

            auto dataSource = ref new Platform::Collections::Map<String^, Object^>();
            dataSource->Insert(L"MyObj", aObj1);
            auto container1 = ref new StackPanel();
            auto container2 = ref new StackPanel();

            container1->Tag = dataSource;
            auto myBinding = ref new Binding();
            myBinding->Path = ref new PropertyPath(L"Tag[MyObj]");
            myBinding->Source = container1;
            myBinding->Mode = BindingMode::TwoWay;

            auto converter = ref new CustomConverter;
            myBinding->Converter = converter;

            converter->m_convertFunction = [&](Object^ value, wxaml_interop::TypeName targetType, Object^ parameter, String^ language) -> Object^
            {
                VERIFY_ARE_EQUAL(targetType.Kind, wxaml_interop::TypeKind::Primitive);
                VERIFY_ARE_STRINGS_EQUAL(targetType.Name->Data(), L"Object");
                VERIFY_ARE_EQUAL(value->GetHashCode(), aObj1->GetHashCode());
                return value;
            };

            converter->m_convertBackFunction = [&](Object^ value, wxaml_interop::TypeName targetType, Object^ parameter, String^ language) -> Object^
            {
                VERIFY_ARE_EQUAL(targetType.Kind, wxaml_interop::TypeKind::Primitive);
                VERIFY_ARE_STRINGS_EQUAL(targetType.Name->Data(), L"Object");
                VERIFY_ARE_EQUAL(value->GetHashCode(), aObj2->GetHashCode());
                return value;
            };

            container2->SetBinding(FrameworkElement::TagProperty, myBinding);
            VERIFY_ARE_EQUAL(aObj1->GetHashCode(), container2->Tag->GetHashCode());
            container2->Tag = aObj2;
            VERIFY_ARE_EQUAL(aObj2->GetHashCode(), dataSource->Lookup(L"MyObj")->GetHashCode());
        });
    }

    void BindingIntegrationTests::BindingCustomPropertyProviderIntLookupTwoWayConverter()
    {
        RunOnUIThread([&] {

            auto aObj1 = ref new ArbitraryObject;
            auto aObj2 = ref new ArbitraryObject;

            auto dataSource = ref new IndexedPropertyProvider;
            dataSource->Entries->Insert(0, aObj1);
            auto container1 = ref new StackPanel();
            auto container2 = ref new StackPanel();

            container1->Tag = dataSource;
            auto myBinding = ref new Binding();
            myBinding->Path = ref new PropertyPath(L"Tag[0]");
            myBinding->Source = container1;
            myBinding->Mode = BindingMode::TwoWay;

            auto converter = ref new CustomConverter;
            myBinding->Converter = converter;

            converter->m_convertFunction = [&](Object^ value, wxaml_interop::TypeName targetType, Object^ parameter, String^ language) -> Object^
            {
                VERIFY_ARE_EQUAL(targetType.Kind, wxaml_interop::TypeKind::Primitive);
                VERIFY_ARE_STRINGS_EQUAL(targetType.Name->Data(), L"Object");
                VERIFY_ARE_EQUAL(value->GetHashCode(), aObj1->GetHashCode());
                return value;
            };

            converter->m_convertBackFunction = [&](Object^ value, wxaml_interop::TypeName targetType, Object^ parameter, String^ language) -> Object^
            {
                VERIFY_ARE_EQUAL(targetType.Kind, wxaml_interop::TypeKind::Primitive);
                VERIFY_ARE_STRINGS_EQUAL(targetType.Name->Data(), L"Object");
                VERIFY_ARE_EQUAL(value->GetHashCode(), aObj2->GetHashCode());
                return value;
            };

            container2->SetBinding(FrameworkElement::TagProperty, myBinding);
            VERIFY_ARE_EQUAL(aObj1->GetHashCode(), container2->Tag->GetHashCode());
            container2->Tag = aObj2;
            VERIFY_ARE_EQUAL(dataSource->Entries->Lookup(0)->GetHashCode(), aObj2->GetHashCode());
        });
    }

    ref class GuidDataSource sealed : public Microsoft::UI::Xaml::Tests::Common::CustomPropertyProviderBase
    {
        Platform::Guid value_;
    protected:
        void AddCustomProperties() override
        {
            AddCustomProperty(L"Value", Platform::Guid::typeid,
                MAKEPROPGET(GuidDataSource^, Value),
                MAKEPROPSET(GuidDataSource^, Value, Platform::Guid)
                );
        }
    public:
        property Platform::Guid Value
        {
            Platform::Guid get() { return value_; }
            void set(Platform::Guid value)
            {
                if (value != value_)
                {
                    value_ = value;
                    FirePropertyChanged(L"Value");
                }
            }
        }
    };

    ref class UriDataSource sealed : public Microsoft::UI::Xaml::Tests::Common::CustomPropertyProviderBase
    {
        wf::Uri^ value_;
    protected:
        void AddCustomProperties() override
        {
            AddCustomProperty(L"Value", wf::Uri::typeid,
                MAKEPROPGET(UriDataSource^, Value),
                MAKEPROPSET(UriDataSource^, Value, wf::Uri^)
                );
        }
    public:
        property wf::Uri^ Value
        {
            wf::Uri^ get() { return value_; }
            void set(wf::Uri^ value)
            {
                if (value != value_)
                {
                    value_ = value;
                    FirePropertyChanged(L"Value");
                }
            }
        }
    };

    void BindingIntegrationTests::DataSourceConversions()
    {
        TestCleanupWrapper cleanup;
        TextBlock^ textBlock = nullptr;
        CustomControl^ customControl = nullptr;

        GuidDataSource^ guidDataSource = ref new GuidDataSource;
        UriDataSource^ uriDataSource = ref new UriDataSource;
        StringDataSource^ stringDataSource = ref new StringDataSource;

        // CFA2C203-A31E-4465-8CFC-B80C5AC13938
        Platform::Guid guid1(0xCFA2C203, 0xA31E, 0x4465, 0x8C, 0xFC, 0xB8, 0x0C, 0x5A, 0xC1, 0x39, 0x38);
        // 60C8E61C-110D-445C-BF56-A54520F9B82A
        Platform::Guid guid2(0x60C8E61C, 0x110D, 0x445C, 0xBF, 0x56, 0xA5, 0x45, 0x20, 0xF9, 0xB8, 0x2A);

        wf::Uri^ uri1 = ref new Uri(L"http://foo1/");

        Binding^ guidBinding = nullptr;
        Binding^ uriBinding = nullptr;

        RunOnUIThread([&]
        {
            textBlock = ref new TextBlock;
            customControl = ref new CustomControl;
            StackPanel^ stackPanel = ref new StackPanel;
            stackPanel->Children->Append(textBlock);
            stackPanel->Children->Append(customControl);
            TestServices::WindowHelper->WindowContent = stackPanel;

            LOG_OUTPUT(L"GUID->String: Convert Source to Target");
            guidDataSource->Value = guid1;
            guidBinding = ref new Binding;
            guidBinding->Path = ref new PropertyPath(L"Value");
            guidBinding->Mode = BindingMode::TwoWay;
            guidBinding->Source = guidDataSource;
            textBlock->SetBinding(TextBlock::TextProperty, guidBinding);

            VERIFY_ARE_EQUAL(guidDataSource->Value, guid1);
            VERIFY_IS_TRUE(L"{CFA2C203-A31E-4465-8CFC-B80C5AC13938}" == textBlock->Text);

            LOG_OUTPUT(L"GUID->String: ConvertBack from Target to Source");
            textBlock->Text = L"{60C8E61C-110D-445C-BF56-A54520F9B82A}";
            VERIFY_ARE_EQUAL(guidDataSource->Value, guid2);

            LOG_OUTPUT(L"String->GUID: Convert Source to Target");
            stringDataSource->Value = L"{CFA2C203-A31E-4465-8CFC-B80C5AC13938}";
            guidBinding = ref new Binding;
            guidBinding->Path = ref new PropertyPath(L"Value");
            guidBinding->Mode = BindingMode::TwoWay;
            guidBinding->Source = stringDataSource;
            customControl->SetBinding(CustomControl::MyGuidProperty, guidBinding);

            VERIFY_IS_TRUE(stringDataSource->Value == L"{CFA2C203-A31E-4465-8CFC-B80C5AC13938}");
            VERIFY_ARE_EQUAL(customControl->MyGuid, guid1);

            LOG_OUTPUT(L"String->GUID: ConvertBack from Target to Source");
            customControl->MyGuid = guid2;
            VERIFY_IS_TRUE(stringDataSource->Value == L"{60C8E61C-110D-445C-BF56-A54520F9B82A}");

            LOG_OUTPUT(L"Uri->String: Convert Source to Target");
            uriDataSource->Value = uri1;
            uriBinding = ref new Binding;
            uriBinding->Path = ref new PropertyPath(L"Value");
            uriBinding->Mode = BindingMode::TwoWay;
            uriBinding->Source = uriDataSource;
            textBlock->SetBinding(TextBlock::TextProperty, uriBinding);

            VERIFY_ARE_EQUAL(uriDataSource->Value, uri1);
            VERIFY_IS_TRUE(L"http://foo1/" == textBlock->Text);

            // Uri->String ConvertBack from Target to Source is not supported (Note that
            // UriToStringValueConverter::ConvertBack returns E_NOTIMPL
            // and MetadataAPI::GetPrimitiveClassInfo doesn't support Windows.Foundation.Uri.)

            LOG_OUTPUT(L"String->Uri: Convert from Source to Target");
            stringDataSource->Value = L"http://foo1/";
            uriBinding = ref new Binding;
            uriBinding->Path = ref new PropertyPath(L"Value");
            uriBinding->Mode = BindingMode::TwoWay;
            uriBinding->Source = stringDataSource;
            customControl->SetBinding(CustomControl::MyUriProperty, uriBinding);

            VERIFY_IS_TRUE(stringDataSource->Value == L"http://foo1/");
            VERIFY_IS_TRUE(customControl->MyUri->ToString() == L"http://foo1/");

            // String->Uri ConvertBack from Target to Source is not supported (Note that
            // StringToUriValueConverter::ConvertBack returns E_NOTIMPL)
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    void BindingIntegrationTests::DataContextChangedPreservesObjectIdentity()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            Object^ result = nullptr;
            auto obj = ref new StackPanel;

            auto dataContextChangedRegistration = CreateSafeEventRegistration(Microsoft::UI::Xaml::Controls::StackPanel, DataContextChanged);
            dataContextChangedRegistration.Attach(
                obj,
                ref new TypedEventHandler<FrameworkElement^, DataContextChangedEventArgs^>([&result](FrameworkElement^, DataContextChangedEventArgs^ args)
            {
                result = args->NewValue;
            }));

            Object^ newDataContext = L"Test";
            obj->DataContext = newDataContext;

            VERIFY_ARE_EQUAL(newDataContext, result);
        });
   }

    void BindingIntegrationTests::CanBindToComposedDOWithoutTypeInfo()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto source = ref new CanvasWithoutTypeInfo();
            auto target = ref new StackPanel();

            auto binding = ref new Binding();
            binding->Path = ref new PropertyPath(L"Visibility");
            binding->Source = source;
            target->SetBinding(FrameworkElement::VisibilityProperty, binding);

            VERIFY_ARE_EQUAL(Visibility::Visible, target->Visibility);

            source->Visibility = Visibility::Collapsed;
            VERIFY_ARE_EQUAL(Visibility::Collapsed, target->Visibility);
        });
    }

    void BindingIntegrationTests::CanBindIncompatibleObjectToUnknownTypeProperty()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto target = ref new CustomControl();
            auto binding = ref new Binding();
            binding->Source = ref new CustomControl();
            target->SetBinding(CustomControl::VectorProperty, binding);
            VERIFY_ARE_EQUAL(binding->Source, target->GetValue(CustomControl::VectorProperty));
        });
    }

    void BindingIntegrationTests::VerifyUpdateSourceTrigger_LostFocus()
    {
        TestCleanupWrapper cleanup;

        StackPanel^ stackPanel;
        ComboBox^ comboBox;
        TextBlock^ textBlock;
        Button^ button;

        RunOnUIThread([&stackPanel, &comboBox, &textBlock, &button]()
        {
            stackPanel = safe_cast<StackPanel^>(XamlReader::Load(
                L"<StackPanel"
                L"  xmlns='http://schemas.microsoft.com/client/2007' "
                L"  xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <TextBlock x:Name='m_textBlock' />"
                L"  <ComboBox x:Name='m_comboBox' SelectedItem='{Binding ElementName=m_textBlock,Path=Text,Mode=TwoWay,UpdateSourceTrigger=LostFocus}' />"
                L"  <Button x:Name='m_button' Content='Focus dummy' />"
                L"</StackPanel>"
                ));
            comboBox = safe_cast<ComboBox^>(stackPanel->FindName(L"m_comboBox"));
            textBlock = safe_cast<TextBlock^>(stackPanel->FindName(L"m_textBlock"));
            button = safe_cast<Button^>(stackPanel->FindName(L"m_button"));

            TestServices::WindowHelper->WindowContent = stackPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&comboBox]()
        {
            // Populate the ComboBox's items
            comboBox->Items->Append(ref new Platform::String(L"So then it's up with the Blue and Gold"));
            comboBox->Items->Append(ref new Platform::String(L"Down with the Red; red, red, red"));
            comboBox->Items->Append(ref new Platform::String(L"California's out for a victory"));
            comboBox->Items->Append(ref new Platform::String(L"We'll drop our battle axe on Stanford's head; chop"));
            comboBox->Items->Append(ref new Platform::String(L"When we meet her, our team will surely beat her"));
            comboBox->Items->Append(ref new Platform::String(L"Down on the Stanford farm, there'll be no sound"));
            comboBox->Items->Append(ref new Platform::String(L"When our Oski rips through the air"));
            comboBox->Items->Append(ref new Platform::String(L"Like our friend Mister Jonah, Stanford's team will be found"));
            comboBox->Items->Append(ref new Platform::String(L"In the tummy of the Golden Bear"));

            // Give focus to the ComboBox
            VERIFY_IS_TRUE(comboBox->Focus(FocusState::Programmatic));
        });
        TestServices::WindowHelper->WaitForIdle();

        // Set up a PropertyChangedCallback on TextBlock.Text so we can keep track of how many times the two-way binding updates
        int propertyChangedCount = 0;
        long long propertyChangedCallbackToken = 0;
        RunOnUIThread([&textBlock, &propertyChangedCount, &propertyChangedCallbackToken]()
        {
            propertyChangedCallbackToken = textBlock->RegisterPropertyChangedCallback(
                TextBlock::TextProperty,
                ref new DependencyPropertyChangedCallback([&propertyChangedCount](DependencyObject^ sender, DependencyProperty^ prop)
                {
                    propertyChangedCount++;
                }));
        });
        auto scopeExit = wil::scope_exit([&propertyChangedCallbackToken, &textBlock]()
        {
            if (propertyChangedCallbackToken != 0)
            {
                textBlock->UnregisterPropertyChangedCallback(TextBlock::TextProperty, propertyChangedCallbackToken);
            }
        });

        // Have the ComboBox lose focus twice just to make sure the Binding updating the first time isn't a fluke
        for (int iteration = 1; iteration < 3; iteration++)
        {
            RunOnUIThread([&comboBox, &button, &propertyChangedCount]()
            {
                // Set the ComboBox's SelectedItem to each of the Items in turn
                // Each 'iteration' will result in a different stopping point so that way we actually end up
                // with different values on the Binding's Source property
                for (unsigned int i = 0; i < comboBox->Items->Size - propertyChangedCount; i++)
                {
                    comboBox->SelectedIndex = i;
                }

                // Give focus to the Button; the Binding should now fire an update to its Source (the TextBlock's Text)
                VERIFY_IS_TRUE(button->Focus(FocusState::Programmatic));
            });
            TestServices::WindowHelper->WaitForIdle();

            VERIFY_ARE_EQUAL(propertyChangedCount, iteration, L"Binding should have updated only once per loss of focus.");

            RunOnUIThread([&comboBox]()
            {
                // Give focus to the ComboBox
                VERIFY_IS_TRUE(comboBox->Focus(FocusState::Programmatic));
            });
            TestServices::WindowHelper->WaitForIdle();
        }
    }

    void BindingIntegrationTests::VerifyUpdateSourceTrigger_LostFocus_RequiresUIElement()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            VERIFY_THROWS_WINRT(
                XamlReader::Load(
                    L"<StackPanel"
                    L"  xmlns='http://schemas.microsoft.com/client/2007' "
                    L"  xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                    L"  <Border>"
                    L"    <Border.BorderBrush>"
                    L"      <SolidColorBrush x:Name='brush0' Color='Blue' />"
                    L"    </Border.BorderBrush>"
                    L"  </Border>"
                    L"  <Border>"
                    L"    <Border.BorderBrush>"
                    L"      <SolidColorBrush x:Name='brush1' Color='{Binding ElementName=brush0,Path=Color,Mode=TwoWay,UpdateSourceTrigger=LostFocus}' />"
                    L"    </Border.BorderBrush>"
                    L"  </Border>"
                    L"</StackPanel>"
                ),
                Platform::Exception^,
                L"Exception thrown by XamlReader.Load method should be propagated to app");
        });
    }

    ref class IndexedPropertyProviderDataSource sealed
        : public Microsoft::UI::Xaml::Tests::Common::CustomPropertyProviderBase
    {
        IndexedPropertyProvider^ _value;

    protected:
        void AddCustomProperties() override
        {
            AddCustomProperty(L"Value", IndexedPropertyProvider::typeid,
                MAKEPROPGET(IndexedPropertyProviderDataSource^, Value),
                MAKEPROPSET(IndexedPropertyProviderDataSource^, Value, IndexedPropertyProvider^)
                );
        }

    public:
        property IndexedPropertyProvider^ Value
        {
            IndexedPropertyProvider^ get() { return _value; }
            void set(IndexedPropertyProvider^ value) { _value = value;}
        }
    };

    ref class StringIndexedPropertyProvider sealed
        : public Microsoft::UI::Xaml::Tests::Common::CustomPropertyProviderBase
    {
        friend void BindingIntegrationTests::BindingCustomPropertyProviderOneWayIndexLookup();
        Platform::Collections::Map<String^, Object^>^ _entries;

    public:
        StringIndexedPropertyProvider()
        {
            _entries = ref new Platform::Collections::Map<String^, Object^ >;
        }

        property ::Windows::Foundation::Collections::IMap<String^, Object^>^ Entries
        {
            ::Windows::Foundation::Collections::IMap<String^, Object^>^ get()
            {
                return _entries;
            }
        }

        void OnEntriesChanged(Platform::String^ name)
        {
            FirePropertyChanged(name);
        }

    protected:
        void AddCustomProperties() override
        {
            ::Windows::UI::Xaml::Interop::TypeName typeName;
            typeName.Kind = ::Windows::UI::Xaml::Interop::TypeKind::Primitive;
            typeName.Name = L"Object";

            AddCustomIndexedProperty(L"Item", typeName,
                MAKEPROPGETIDX(StringIndexedPropertyProvider^, _entries, String^),
                MAKEPROPSETIDX(StringIndexedPropertyProvider^, _entries, Object^, String^));
        }
    };

    ref class StringIndexedPropertyProviderDataSource sealed
        : public Microsoft::UI::Xaml::Tests::Common::CustomPropertyProviderBase
    {
        StringIndexedPropertyProvider^ _value;

    protected:
        void AddCustomProperties() override
        {
            AddCustomProperty(L"Value", StringIndexedPropertyProvider::typeid,
                MAKEPROPGET(StringIndexedPropertyProviderDataSource^, Value),
                MAKEPROPSET(StringIndexedPropertyProviderDataSource^, Value, StringIndexedPropertyProvider^)
                );
        }

    public:
        property StringIndexedPropertyProvider^ Value
        {
            StringIndexedPropertyProvider^ get() { return _value; }
            void set(StringIndexedPropertyProvider^ value) { _value = value;}
        }
    };

    void BindingIntegrationTests::PropertyPathSteps()
    {
        RunOnUIThread([&]
        {
            String^ s= "s";
            String^ t = "t";
            String^ s2 = "s2";

            // IndexerPropertyAccess property path step tests. IndexerPropertyAccess supports a custom indexed property provider
            LOG_OUTPUT(L"Bind to Custom Indexed Property Provider with integer index");

            IndexedPropertyProvider^ indexedDataSource = ref new IndexedPropertyProvider;
            indexedDataSource->Entries->Insert(0, s);
            IndexedPropertyProviderDataSource^ indexedPropertyProviderDataSource = ref new IndexedPropertyProviderDataSource;
            indexedPropertyProviderDataSource->Value = indexedDataSource;

            IndexedPropertyProvider^ indexedDataSource2 = ref new IndexedPropertyProvider;
            indexedDataSource2->Entries->Insert(0, s2);
            IndexedPropertyProviderDataSource^ indexedPropertyProviderDataSource2 = ref new IndexedPropertyProviderDataSource;
            indexedPropertyProviderDataSource2->Value = indexedDataSource2;

            TextBlock^ textBlock = ref new TextBlock();
            textBlock->DataContext = indexedPropertyProviderDataSource;

            // Bind to indexedPropertyProviderDataSource
            Binding^ binding = ref new Binding();
            binding->Path = ref new PropertyPath(L"Value[0]");
            textBlock->SetBinding(TextBlock::TextProperty, binding);
            VERIFY_ARE_EQUAL(textBlock->Text, s);

            // Change item at 0-index
            indexedDataSource->Entries->Insert(0, t);
            // Custom Indexed Property Providers with an integer index notify changes using "Item[n]"
            indexedDataSource->OnEntriesChanged(L"Item[0]");
            VERIFY_ARE_EQUAL(textBlock->Text, t);

            // Change data-context
            textBlock->DataContext = indexedPropertyProviderDataSource2;
            VERIFY_ARE_EQUAL(textBlock->Text, s2);

            textBlock->ClearValue(TextBlock::DataContextProperty);

            // IntIndexerPathStep property path step tests. IntIndexerPathStep supports an int-indexed data source
            LOG_OUTPUT(L"Bind to integer indexed data source");

            Platform::Collections::Vector<String^>^ stringVector = ref new Platform::Collections::Vector<String^>;
            stringVector->InsertAt(0, s);
            textBlock->Tag = stringVector;
            binding = ref new Binding();
            binding->Path = ref new PropertyPath(L"Tag[0]");
            RelativeSource^ relativeSource = ref new RelativeSource;
            relativeSource->Mode = RelativeSourceMode::Self;
            binding->RelativeSource = relativeSource;
            textBlock->SetBinding(TextBlock::TextProperty, binding);
            VERIFY_ARE_EQUAL(textBlock->Text, s);

            // Change item at 0-index
            stringVector->SetAt(0, s2);
            VERIFY_ARE_EQUAL(textBlock->Text, s2);

            // Bind to CollectionViewSource
            stringVector = ref new Platform::Collections::Vector<String^>;
            stringVector->InsertAt(0, s);
            CollectionViewSource^ collectionViewSource = ref new CollectionViewSource;
            collectionViewSource->Source = stringVector;
            textBlock->Tag = collectionViewSource->View;
            binding = ref new Binding();
            binding->Path = ref new PropertyPath(L"Tag[0]");
            relativeSource = ref new RelativeSource;
            relativeSource->Mode = RelativeSourceMode::Self;
            binding->RelativeSource = relativeSource;
            textBlock->SetBinding(TextBlock::TextProperty, binding);
            VERIFY_ARE_EQUAL(textBlock->Text, s);

            // Change item at 0-index
            stringVector->SetAt(0, s2);
            VERIFY_ARE_EQUAL(textBlock->Text, s2);

            // StringIndexerPathStep property path step tests. StringIndexerPathStep supports a string-indexed data source
            LOG_OUTPUT(L"Bind to string indexed data source");

            Platform::Collections::Map<String^, Object^>^ stringMap = ref new Platform::Collections::Map<String^, Object^>;
            stringMap->Insert(L"first", s);
            textBlock->Tag = stringMap;
            binding = ref new Binding();
            binding->Path = ref new PropertyPath(L"Tag[first]");
            relativeSource = ref new RelativeSource;
            relativeSource->Mode = RelativeSourceMode::Self;
            binding->RelativeSource = relativeSource;
            textBlock->SetBinding(TextBlock::TextProperty, binding);
            VERIFY_ARE_EQUAL(textBlock->Text, s);

            // Change item at 0-index
            stringMap->Insert(L"first", s2);
            VERIFY_ARE_EQUAL(textBlock->Text, s2);

            // Bind to Custom Indexed Property Provider with string index
            LOG_OUTPUT(L"Bind to Custom Indexed Property Provider with string index");

            StringIndexedPropertyProvider^ stringIndexedDataSource = ref new StringIndexedPropertyProvider;
            stringIndexedDataSource->Entries->Insert(L"first", s);
            StringIndexedPropertyProviderDataSource^ stringIndexedPropertyProviderDataSource = ref new StringIndexedPropertyProviderDataSource;
            stringIndexedPropertyProviderDataSource->Value = stringIndexedDataSource;

            textBlock->DataContext = stringIndexedPropertyProviderDataSource;
            binding = ref new Binding();
            binding->Path = ref new PropertyPath(L"Value[first]");
            textBlock->SetBinding(TextBlock::TextProperty, binding);
            VERIFY_ARE_EQUAL(textBlock->Text, s);

            // Change item at 'first' index
            stringIndexedDataSource->Entries->Insert(L"first", t);
            stringIndexedDataSource->OnEntriesChanged(L"Item[first]");
            VERIFY_ARE_EQUAL(textBlock->Text, t);

            textBlock->ClearValue(TextBlock::DataContextProperty);
        });
    }

    ref class CustomCollectionView sealed :
        public xaml::DependencyObject,
        public xaml_data::ICollectionView
    {
    public:
        CustomCollectionView(wxaml_interop::IBindableVector^ source):
            m_currentPosition(-1)
        {
            m_source = source;
        }

        // ICollectionView
        virtual wf::IAsyncOperation<xaml_data::LoadMoreItemsResult>^ LoadMoreItemsAsync(unsigned int)
        {
            throw ref new Platform::NotImplementedException();
        }
        virtual bool MoveCurrentToFirst()
        {
            throw ref new Platform::NotImplementedException();
        }
        virtual bool MoveCurrentToLast()
        {
            throw ref new Platform::NotImplementedException();
        }
        virtual bool MoveCurrentToNext()
        {
            throw ref new Platform::NotImplementedException();
        }
        virtual bool MoveCurrentToPrevious()
        {
            throw ref new Platform::NotImplementedException();
        }
        property wfc::IObservableVector<Platform::Object^>^ CollectionGroups
        {
            virtual wfc::IObservableVector<Platform::Object^>^ get()
            {
                throw ref new Platform::NotImplementedException();
            }
        }
        property bool HasMoreItems
        {
            virtual bool get()
            {
                return false;
            }
        }
        virtual bool MoveCurrentTo(Platform::Object^ item) = xaml_data::ICollectionView::MoveCurrentTo
        {
            throw ref new Platform::NotImplementedException();
        }

        virtual bool MoveCurrentToPosition(int index) = xaml_data::ICollectionView::MoveCurrentToPosition
        {
            if (index < 0 || index >= static_cast<int>(m_source->Size))
            {
                return false;
            }

            m_currentPosition = index;
            m_currentChanged(this, nullptr);
            return true;
        }

        property Platform::Object^ CurrentItem
        {
           virtual Platform::Object^ get() = xaml_data::ICollectionView::CurrentItem::get
           {
               if (m_currentPosition >= 0 && m_currentPosition < static_cast<int>(m_source->Size))
               {
                   return m_source->GetAt(m_currentPosition);
               }
               return nullptr;
           }
        }

        property int CurrentPosition
        {
           virtual int get() = xaml_data::ICollectionView::CurrentPosition::get
           {
               return m_currentPosition;
           }
        }

        property bool IsCurrentAfterLast
        {
           virtual bool get() = xaml_data::ICollectionView::IsCurrentAfterLast::get
           {
               throw ref new Platform::NotImplementedException();
           }
        }

        property bool IsCurrentBeforeFirst
        {
           virtual bool get() = xaml_data::ICollectionView::IsCurrentBeforeFirst::get
           {
               throw ref new Platform::NotImplementedException();
           }
        }

        event wf::EventHandler<Platform::Object^>^ CurrentChanged
        {
           virtual wf::EventRegistrationToken add(wf::EventHandler<Platform::Object^>^ handler)
           {
               return m_currentChanged += handler;
           }
           virtual void remove(wf::EventRegistrationToken token)
           {
               m_currentChanged -= token;
           }
        }

        event xaml_data::CurrentChangingEventHandler^ CurrentChanging
        {
           virtual wf::EventRegistrationToken add(xaml_data::CurrentChangingEventHandler^ handler)
           {
               throw ref new Platform::NotImplementedException();
           }
           virtual void remove(wf::EventRegistrationToken /* token */)
           {
               throw ref new Platform::NotImplementedException();
           }
        }

        // IVector<Object^>
        virtual void Append(Platform::Object^ /*item*/)
        {
            throw ref new Platform::NotImplementedException();
        }
        virtual void Clear()
        {
            throw ref new Platform::NotImplementedException();
        }
        virtual unsigned int GetMany(unsigned int /*startIndex*/, Platform::WriteOnlyArray<Platform::Object^>^ /*items*/)
        {
            throw ref new Platform::NotImplementedException();
        }
        virtual wfc::IVectorView<Platform::Object^>^ GetView()
        {
            throw ref new Platform::NotImplementedException();
        }
        virtual void InsertAt(unsigned int /*index*/, Platform::Object^ /*item*/)
        {
            throw ref new Platform::NotImplementedException();
        }
        virtual void RemoveAt(unsigned int /*index*/)
        {
            throw ref new Platform::NotImplementedException();
        }
        virtual void RemoveAtEnd()
        {
            throw ref new Platform::NotImplementedException();
        }
        virtual void ReplaceAll(const Platform::Array<Platform::Object^>^ /*items*/)
        {
            throw ref new Platform::NotImplementedException();
        }
        virtual void SetAt(unsigned int /*index*/, Platform::Object^ /*item*/)
        {
            throw ref new Platform::NotImplementedException();
        }
        virtual Platform::Object^ GetAt(unsigned int index)
        {
            return m_source->GetAt(index);
        }

        virtual bool IndexOf(Platform::Object^ item, unsigned int* index)
        {
            return m_source->IndexOf(item, index);
        }

        property unsigned int Size
        {
            virtual unsigned int get()
            {
                return m_source->Size;
            }
        }

        // IObservableVector<Object^>
        event wfc::VectorChangedEventHandler<Platform::Object^>^ VectorChanged
        {
            virtual wf::EventRegistrationToken add(wfc::VectorChangedEventHandler<Platform::Object^>^ handler)
            {
                return m_vectorChanged += handler;
            }
            virtual void remove(wf::EventRegistrationToken token)
            {
                m_vectorChanged -= token;
            }
        }

        // IIterable<Object^>
        virtual wfc::IIterator<Platform::Object^>^ First() = wfc::IIterable<Platform::Object^>::First
        {
            throw ref new Platform::NotImplementedException();
        }

    private:
        wxaml_interop::IBindableVector^ m_source;
        int m_currentPosition;
        event wf::EventHandler<Platform::Object^>^ m_currentChanged;
        event wfc::VectorChangedEventHandler<Platform::Object^>^ m_vectorChanged;
    };

    void BindingIntegrationTests::CollectionViewBinding()
    {
        RunOnUIThread([&]
        {
            CustomConverter^ converter = ref new CustomConverter;
            converter->m_convertFunction = [](Object^ value, wxaml_interop::TypeName targetType, Object^ parameter, String^ language)
            {
                String^ trueString = "true";
                String^ falseString = "false";
                wxaml_interop::TypeName stringType = Platform::String::typeid;
                VERIFY_IS_TRUE(targetType == stringType);
                return (safe_cast<Platform::Boolean>(value) == true) ? trueString : falseString;
            };

            Platform::Collections::Vector<String^>^ stringVector = ref new Platform::Collections::Vector<String^>;
            stringVector->InsertAt(0, L"s");
            stringVector->InsertAt(1, L"s2");
            stringVector->InsertAt(2, L"s3");

            CollectionViewSource^ collectionViewSource = ref new CollectionViewSource;
            collectionViewSource->Source = stringVector;

            StackPanel ^stackPanel = ref new StackPanel();
            TextBlock^ textBlock = ref new TextBlock();

            stackPanel->Children->Append(textBlock);
            stackPanel->DataContext = collectionViewSource;

            Binding ^ binding;
            binding = ref new Binding();
            binding->Path = ref new PropertyPath(L"CurrentItem");
            textBlock->SetBinding(TextBlock::TextProperty, binding);
            VERIFY_IS_TRUE(textBlock->Text == L"s");

            binding = ref new Binding();
            binding->Path = ref new PropertyPath(L"CurrentPosition");
            textBlock->SetBinding(TextBlock::TextProperty, binding);
            VERIFY_IS_TRUE(textBlock->Text == L"0");

            binding = ref new Binding();
            binding->Path = ref new PropertyPath(L"IsCurrentBeforeFirst");
            binding->Converter = converter;
            textBlock->SetBinding(TextBlock::TextProperty, binding);
            VERIFY_IS_TRUE(textBlock->Text == L"false");

            collectionViewSource->View->MoveCurrentToPrevious();
            VERIFY_IS_TRUE(textBlock->Text == L"true");

            binding = ref new Binding();
            binding->Path = ref new PropertyPath(L"IsCurrentAfterLast");
            binding->Converter = converter;
            textBlock->SetBinding(TextBlock::TextProperty, binding);
            VERIFY_IS_TRUE(textBlock->Text == L"false");

            collectionViewSource->View->MoveCurrentToLast();
            VERIFY_IS_TRUE(textBlock->Text == L"false");
            collectionViewSource->View->MoveCurrentToNext();
            VERIFY_IS_TRUE(textBlock->Text == L"true");
            textBlock->ClearValue(TextBlock::TextProperty);

            String^ s= "s";
            String^ t = "t";
            String^ s2 = "s2";

            // Bind to custom CollectionView. The CollectionView's data is a vector of string-indexed custom property providers.
            LOG_OUTPUT(L"Bind to custom CollectionView with string-indexed custom property providers");

            StringIndexedPropertyProvider^ stringIndexedDataSource = ref new StringIndexedPropertyProvider;
            stringIndexedDataSource->Entries->Insert(L"first", s);
            StringIndexedPropertyProvider^ stringIndexedDataSource2 = ref new StringIndexedPropertyProvider;
            stringIndexedDataSource2->Entries->Insert(L"first", s2);
            Platform::Collections::Vector<Object^>^ objectVector = ref new Platform::Collections::Vector<Object^>;
            objectVector->InsertAt(0, stringIndexedDataSource);
            objectVector->InsertAt(1, stringIndexedDataSource2);

            CustomCollectionView^ customCollectionView = ref new CustomCollectionView(objectVector);
            customCollectionView->MoveCurrentToPosition(0);

            textBlock->Tag = customCollectionView;
            binding = ref new Binding();
            binding->Path = ref new PropertyPath(L"Tag[first]");
            RelativeSource^ relativeSource = ref new RelativeSource;
            relativeSource->Mode = RelativeSourceMode::Self;
            binding->RelativeSource = relativeSource;
            textBlock->SetBinding(TextBlock::TextProperty, binding);
            VERIFY_ARE_EQUAL(textBlock->Text, s);

            customCollectionView->MoveCurrentToPosition(1);
            VERIFY_ARE_EQUAL(textBlock->Text, s2);
            textBlock->ClearValue(TextBlock::TextProperty);

            // Bind to custom CollectionView. The CollectionView's data is a vector of custom property providers.
            LOG_OUTPUT(L"Bind to custom CollectionView with custom property providers");

            StringDataSource^ stringDataSource = ref new StringDataSource;
            stringDataSource->Value = s;
            StringDataSource^ stringDataSource2 = ref new StringDataSource;
            stringDataSource2->Value = s2;
            objectVector = ref new Platform::Collections::Vector<Object^>;
            objectVector->InsertAt(0, stringDataSource);
            objectVector->InsertAt(1, stringDataSource2);
            customCollectionView = ref new CustomCollectionView(objectVector);
            customCollectionView->MoveCurrentToPosition(0);

            binding = ref new Binding();
            binding->Path = ref new PropertyPath(L"Value");
            binding->Source = customCollectionView;
            textBlock->SetBinding(TextBlock::TextProperty, binding);
            VERIFY_ARE_EQUAL(textBlock->Text, s);

            customCollectionView->MoveCurrentToPosition(1);
            VERIFY_ARE_EQUAL(textBlock->Text, s2);
        });
    }

    namespace
    {
        InpcDataSource^ MakeShapingItem(Platform::String^ name, int32 value)
        {
            auto item = ref new InpcDataSource;
            item->StringProperty = name;
            item->Int32Property = value;
            return item;
        }

        Platform::String^ ShapingNamesOf(::Windows::Foundation::Collections::IVector<Object^>^ items)
        {
            Platform::String^ result = L"";
            for (unsigned int i = 0; i < items->Size; i++)
            {
                result += safe_cast<InpcDataSource^>(items->GetAt(i))->StringProperty;
            }
            return result;
        }

        // b1 d2 a1 c0
        Platform::Collections::Vector<Object^>^ MakeShapingSource()
        {
            auto source = ref new Platform::Collections::Vector<Object^>();
            source->Append(MakeShapingItem(L"b", 1));
            source->Append(MakeShapingItem(L"d", 2));
            source->Append(MakeShapingItem(L"a", 1));
            source->Append(MakeShapingItem(L"c", 0));
            return source;
        }

        struct VectorChangeCounts
        {
            int resets = 0;
            int inserted = 0;
            int removed = 0;
            int changed = 0;
            std::wstring log; // "+i" inserted, "-i" removed, "~i" changed, "R" reset

            int Total() const { return resets + inserted + removed + changed; }
        };

        ::Windows::Foundation::EventRegistrationToken CountVectorChanges(::Windows::Foundation::Collections::IObservableVector<Object^>^ vector, std::shared_ptr<VectorChangeCounts> counts)
        {
            return vector->VectorChanged += ref new ::Windows::Foundation::Collections::VectorChangedEventHandler<Object^>(
                [counts](::Windows::Foundation::Collections::IObservableVector<Object^>^, ::Windows::Foundation::Collections::IVectorChangedEventArgs^ args)
                {
                    switch (args->CollectionChange)
                    {
                    case ::Windows::Foundation::Collections::CollectionChange::Reset: counts->resets++; counts->log += L"R"; return;
                    case ::Windows::Foundation::Collections::CollectionChange::ItemInserted: counts->inserted++; counts->log += L"+"; break;
                    case ::Windows::Foundation::Collections::CollectionChange::ItemRemoved: counts->removed++; counts->log += L"-"; break;
                    case ::Windows::Foundation::Collections::CollectionChange::ItemChanged: counts->changed++; counts->log += L"~"; break;
                    }
                    counts->log += std::to_wstring(args->Index);
                });
        }
    }

    void BindingIntegrationTests::CollectionViewSourceShaping()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto makeItem = [](Platform::String^ name, int32 group)
            {
                auto item = ref new InpcDataSource;
                item->StringProperty = name;
                item->Int32Property = group;
                return item;
            };

            auto namesOf = [](::Windows::Foundation::Collections::IVector<Object^>^ items)
            {
                Platform::String^ result = L"";
                for (unsigned int i = 0; i < items->Size; i++)
                {
                    result += safe_cast<InpcDataSource^>(items->GetAt(i))->StringProperty;
                }
                return result;
            };

            auto source = ref new Platform::Collections::Vector<Object^>();
            source->Append(makeItem(L"b", 1));
            source->Append(makeItem(L"d", 2));
            source->Append(makeItem(L"a", 1));
            source->Append(makeItem(L"c", 0));

            auto cvs = ref new CollectionViewSource();
            cvs->Source = source;

            LOG_OUTPUT(L"No descriptors: View is the unshaped source.");
            VERIFY_ARE_STRINGS_EQUAL(L"bdac", namesOf(cvs->View)->Data());
            VERIFY_IS_NULL(cvs->View->CollectionGroups);

            LOG_OUTPUT(L"Filter removes items without touching the source.");
            auto filterToken = cvs->Filter += ref new FilterEventHandler([](Object^, FilterEventArgs^ e)
            {
                e->Accepted = safe_cast<InpcDataSource^>(e->Item)->Int32Property != 0;
            });
            VERIFY_ARE_STRINGS_EQUAL(L"bda", namesOf(cvs->View)->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"bdac", namesOf(source)->Data());

            LOG_OUTPUT(L"SortDescriptions order the view by property path.");
            cvs->SortDescriptions->Append(ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Descending));
            VERIFY_ARE_STRINGS_EQUAL(L"dba", namesOf(cvs->View)->Data());

            LOG_OUTPUT(L"Source changes refresh the view and keep the current item.");
            VERIFY_IS_TRUE(cvs->View->MoveCurrentToPosition(1));
            source->Append(makeItem(L"e", 2));
            VERIFY_ARE_STRINGS_EQUAL(L"edba", namesOf(cvs->View)->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"b", safe_cast<InpcDataSource^>(cvs->View->CurrentItem)->StringProperty->Data());

            LOG_OUTPUT(L"GroupDescriptions produce ICollectionViewGroup entries in first-appearance order.");
            cvs->GroupDescriptions->Append(ref new PropertyGroupDescription(L"Int32Property"));
            VERIFY_ARE_STRINGS_EQUAL(L"edba", namesOf(cvs->View)->Data());
            auto groups = cvs->View->CollectionGroups;
            VERIFY_IS_NOT_NULL(groups);
            VERIFY_ARE_EQUAL(2u, groups->Size);

            auto firstGroup = safe_cast<ICollectionViewGroup^>(groups->GetAt(0));
            auto keyProvider = safe_cast<ICustomPropertyProvider^>(firstGroup->Group);
            VERIFY_ARE_EQUAL(2, safe_cast<int32>(keyProvider->GetCustomProperty(L"Key")->GetValue(firstGroup->Group)));
            VERIFY_ARE_STRINGS_EQUAL(L"ed", namesOf(firstGroup->GroupItems)->Data());

            LOG_OUTPUT(L"Removing all descriptors restores the source order and drops the groups.");
            cvs->GroupDescriptions->Clear();
            cvs->SortDescriptions->Clear();
            cvs->Filter -= filterToken;
            VERIFY_ARE_STRINGS_EQUAL(L"bdace", namesOf(cvs->View)->Data());
            VERIFY_IS_NULL(cvs->View->CollectionGroups);
        });
    }

    void BindingIntegrationTests::CollectionViewShapingInterface()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto makeItem = [](Platform::String^ name, int32 group)
            {
                auto item = ref new InpcDataSource;
                item->StringProperty = name;
                item->Int32Property = group;
                return item;
            };

            auto namesOf = [](::Windows::Foundation::Collections::IVector<Object^>^ items)
            {
                Platform::String^ result = L"";
                for (unsigned int i = 0; i < items->Size; i++)
                {
                    result += safe_cast<InpcDataSource^>(items->GetAt(i))->StringProperty;
                }
                return result;
            };

            auto source = ref new Platform::Collections::Vector<Object^>();
            source->Append(makeItem(L"b", 1));
            source->Append(makeItem(L"d", 2));
            source->Append(makeItem(L"a", 1));
            source->Append(makeItem(L"c", 0));

            auto cvs = ref new CollectionViewSource();
            cvs->Source = source;

            LOG_OUTPUT(L"A view over a vector offers ICollectionViewShaping before any descriptor is set.");
            auto unshapedView = cvs->View;
            VERIFY_IS_NOT_NULL(dynamic_cast<ICollectionViewShaping^>(unshapedView));

            LOG_OUTPUT(L"An IsSourceGrouped view does not.");
            auto groupedSource = ref new CollectionViewSource();
            groupedSource->IsSourceGrouped = true;
            groupedSource->Source = ref new Platform::Collections::Vector<Object^>();
            VERIFY_IS_NULL(dynamic_cast<ICollectionViewShaping^>(groupedSource->View));

            LOG_OUTPUT(L"Shaping started through the view keeps that view. As in WPF, the view has descriptor collections of its own, holding the CollectionViewSource's rules.");
            auto unshapedCounts = std::make_shared<VectorChangeCounts>();
            auto unshapedToken = CountVectorChanges(unshapedView, unshapedCounts);
            VERIFY_IS_TRUE(unshapedView->MoveCurrentToPosition(1)); // d
            dynamic_cast<ICollectionViewShaping^>(unshapedView)->Filter = ref new CollectionViewFilter([](Object^ item)
            {
                return safe_cast<InpcDataSource^>(item)->Int32Property != 0;
            });
            auto view = cvs->View;
            VERIFY_IS_TRUE(view == unshapedView);
            VERIFY_ARE_STRINGS_EQUAL(L"R", unshapedCounts->log.c_str());
            VERIFY_ARE_STRINGS_EQUAL(L"d", safe_cast<InpcDataSource^>(view->CurrentItem)->StringProperty->Data());
            unshapedView->VectorChanged -= unshapedToken;
            auto shaping = dynamic_cast<ICollectionViewShaping^>(view);
            VERIFY_IS_NOT_NULL(shaping);
            VERIFY_IS_FALSE(shaping->SortDescriptions == cvs->SortDescriptions);
            VERIFY_IS_FALSE(shaping->GroupDescriptions == cvs->GroupDescriptions);
            VERIFY_ARE_EQUAL(0u, shaping->SortDescriptions->Size);
            VERIFY_ARE_EQUAL(0u, shaping->GroupDescriptions->Size);
            VERIFY_IS_NOT_NULL(shaping->Filter);
            VERIFY_ARE_STRINGS_EQUAL(L"bda", namesOf(view)->Data());

            LOG_OUTPUT(L"Sorting through the view reshapes the same view in place; the CollectionViewSource's rules are unchanged.");
            shaping->SortDescriptions->Append(ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Ascending));
            VERIFY_IS_TRUE(cvs->View == view);
            VERIFY_ARE_STRINGS_EQUAL(L"abd", namesOf(view)->Data());
            VERIFY_ARE_EQUAL(0u, cvs->SortDescriptions->Size);

            shaping->SortDescriptions->Clear();
            shaping->SortDescriptions->Append(ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Descending));
            VERIFY_IS_TRUE(cvs->View == view);
            VERIFY_ARE_STRINGS_EQUAL(L"dba", namesOf(view)->Data());

            LOG_OUTPUT(L"Filter is the view's (WPF: ICollectionView.Filter); the CollectionViewSource has only the Filter event.");
            shaping->Filter = nullptr;
            VERIFY_IS_TRUE(cvs->View == view);
            VERIFY_ARE_STRINGS_EQUAL(L"dcba", namesOf(view)->Data());

            LOG_OUTPUT(L"Refresh re-reads property values that changed without a collection change.");
            safe_cast<InpcDataSource^>(source->GetAt(2))->StringProperty = L"z";
            VERIFY_ARE_STRINGS_EQUAL(L"dcbz", namesOf(view)->Data());
            shaping->Refresh();
            VERIFY_ARE_STRINGS_EQUAL(L"zdcb", namesOf(view)->Data());

            LOG_OUTPUT(L"Clearing every descriptor keeps the shaped view, in source order.");
            shaping->SortDescriptions->Clear();
            VERIFY_IS_TRUE(cvs->View == view);
            VERIFY_IS_NOT_NULL(dynamic_cast<ICollectionViewShaping^>(cvs->View));
            VERIFY_ARE_STRINGS_EQUAL(L"bdzc", namesOf(view)->Data());

            LOG_OUTPUT(L"Grouping through the view groups that same view in place, and it stays shapeable.");
            shaping->GroupDescriptions->Append(ref new PropertyGroupDescription(L"Int32Property"));
            auto groupedView = cvs->View;
            VERIFY_IS_TRUE(groupedView == view);
            VERIFY_IS_NOT_NULL(groupedView->CollectionGroups);
            VERIFY_ARE_EQUAL(3u, groupedView->CollectionGroups->Size);
            auto groupedShaping = dynamic_cast<ICollectionViewShaping^>(groupedView);
            VERIFY_IS_NOT_NULL(groupedShaping);

            groupedShaping->Filter = ref new CollectionViewFilter([](Object^ item)
            {
                return safe_cast<InpcDataSource^>(item)->Int32Property == 1;
            });
            VERIFY_IS_TRUE(cvs->View == groupedView);
            VERIFY_ARE_EQUAL(1u, groupedView->CollectionGroups->Size);
            VERIFY_ARE_STRINGS_EQUAL(L"bz", namesOf(groupedView)->Data());
        });
    }

    void BindingIntegrationTests::CollectionViewSourceDeferRefresh()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto source = MakeShapingSource();
            auto cvs = ref new CollectionViewSource();
            cvs->Source = source;

            LOG_OUTPUT(L"Descriptors set under a deferral shape View only when the deferral closes.");
            auto deferral = cvs->DeferRefresh();
            auto filterToken = cvs->Filter += ref new FilterEventHandler([](Object^, FilterEventArgs^ e)
            {
                e->Accepted = safe_cast<InpcDataSource^>(e->Item)->Int32Property != 0;
            });
            cvs->SortDescriptions->Append(ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Descending));
            auto view = cvs->View;
            VERIFY_ARE_STRINGS_EQUAL(L"bdac", ShapingNamesOf(view)->Data());
            delete deferral;
            VERIFY_IS_TRUE(cvs->View == view);
            VERIFY_IS_NOT_NULL(dynamic_cast<ICollectionViewShaping^>(view));
            VERIFY_ARE_STRINGS_EQUAL(L"dba", ShapingNamesOf(view)->Data());

            auto counts = std::make_shared<VectorChangeCounts>();
            auto token = CountVectorChanges(view, counts);

            LOG_OUTPUT(L"Nested deferrals: descriptor and source changes recompute once, when the outermost closes.");
            auto shaping = dynamic_cast<ICollectionViewShaping^>(view);
            auto outer = shaping->DeferRefresh();
            auto inner = cvs->DeferRefresh();
            cvs->SortDescriptions->Clear();
            cvs->SortDescriptions->Append(ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Ascending));
            cvs->Filter -= filterToken;
            source->Append(MakeShapingItem(L"e", 2));
            shaping->Refresh();
            VERIFY_ARE_STRINGS_EQUAL(L"dba", ShapingNamesOf(view)->Data());
            delete inner;
            VERIFY_ARE_EQUAL(0, counts->Total());
            delete outer;
            VERIFY_ARE_EQUAL(1, counts->resets);
            VERIFY_ARE_EQUAL(1, counts->Total());
            VERIFY_IS_TRUE(cvs->View == view);
            VERIFY_ARE_STRINGS_EQUAL(L"abcde", ShapingNamesOf(view)->Data());

            LOG_OUTPUT(L"A deferral closed without changes does not refresh.");
            auto idle = cvs->DeferRefresh();
            delete idle;
            VERIFY_ARE_EQUAL(1, counts->Total());

            view->VectorChanged -= token;
        });
    }

    void BindingIntegrationTests::CollectionViewSourceCustomSort()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto byValue = ref new CollectionViewComparer([](Object^ x, Object^ y)
            {
                return safe_cast<InpcDataSource^>(x)->Int32Property - safe_cast<InpcDataSource^>(y)->Int32Property;
            });

            LOG_OUTPUT(L"A CustomSort alone shapes the view; ties keep source order.");
            auto source = MakeShapingSource();
            auto cvs = ref new CollectionViewSource();
            cvs->Source = source;
            cvs->CustomSort = byValue;
            auto view = cvs->View;
            auto shaping = dynamic_cast<ICollectionViewShaping^>(view);
            VERIFY_IS_NOT_NULL(shaping);
            VERIFY_IS_TRUE(shaping->CustomSort == byValue);
            VERIFY_ARE_STRINGS_EQUAL(L"cbad", ShapingNamesOf(view)->Data());

            LOG_OUTPUT(L"Adding a SortDescription drops the CustomSort.");
            cvs->SortDescriptions->Append(ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Descending));
            VERIFY_IS_NULL(cvs->CustomSort);
            VERIFY_IS_TRUE(cvs->View == view);
            VERIFY_ARE_STRINGS_EQUAL(L"dcba", ShapingNamesOf(view)->Data());

            LOG_OUTPUT(L"A CustomSort set on the view clears the view's SortDescriptions and reshapes once; the CollectionViewSource keeps its rules.");
            auto counts = std::make_shared<VectorChangeCounts>();
            auto token = CountVectorChanges(view, counts);
            shaping->CustomSort = byValue;
            VERIFY_ARE_EQUAL(0u, shaping->SortDescriptions->Size);
            VERIFY_ARE_EQUAL(1u, cvs->SortDescriptions->Size);
            VERIFY_IS_NULL(cvs->CustomSort);
            VERIFY_ARE_EQUAL(1, counts->Total());
            VERIFY_ARE_STRINGS_EQUAL(L"cbad", ShapingNamesOf(view)->Data());

            LOG_OUTPUT(L"A comparer that throws fails the change and leaves the view's rows.");
            bool threw = false;
            try
            {
                cvs->CustomSort = ref new CollectionViewComparer([](Object^, Object^) -> int32
                {
                    throw ref new Platform::InvalidArgumentException();
                });
            }
            catch (Platform::Exception^)
            {
                threw = true;
            }
            VERIFY_IS_TRUE(threw);
            VERIFY_ARE_STRINGS_EQUAL(L"cbad", ShapingNamesOf(view)->Data());

            LOG_OUTPUT(L"Clearing the CustomSort restores source order.");
            cvs->CustomSort = nullptr;
            VERIFY_ARE_STRINGS_EQUAL(L"bdac", ShapingNamesOf(view)->Data());

            view->VectorChanged -= token;
        });
    }

    void BindingIntegrationTests::CollectionViewSourceCopiesRulesToView()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto groupCountOf = [](ICollectionView^ view)
            {
                return view->CollectionGroups ? view->CollectionGroups->Size : 0u;
            };

            auto byName = ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Ascending);
            auto cvs = ref new CollectionViewSource();
            cvs->SortDescriptions->Append(byName);
            cvs->Source = MakeShapingSource(); // b1 d2 a1 c0
            auto view = cvs->View;
            auto shaping = safe_cast<ICollectionViewShaping^>(view);

            LOG_OUTPUT(L"The view holds a copy of the rules: collections of its own, holding the same descriptions.");
            VERIFY_IS_FALSE(shaping->SortDescriptions == cvs->SortDescriptions);
            VERIFY_ARE_EQUAL(1u, shaping->SortDescriptions->Size);
            VERIFY_IS_TRUE(shaping->SortDescriptions->GetAt(0) == byName);
            VERIFY_ARE_STRINGS_EQUAL(L"abcd", ShapingNamesOf(view)->Data());

            LOG_OUTPUT(L"Edits on the view stay on the view.");
            shaping->SortDescriptions->Clear();
            shaping->SortDescriptions->Append(ref new SortDescription(L"Int32Property", CollectionViewSortDirection::Ascending));
            VERIFY_ARE_STRINGS_EQUAL(L"cbad", ShapingNamesOf(view)->Data());
            VERIFY_ARE_EQUAL(1u, cvs->SortDescriptions->Size);
            VERIFY_IS_TRUE(cvs->SortDescriptions->GetAt(0) == byName);

            LOG_OUTPUT(L"A new Source gets the CollectionViewSource's rules, not the old view's edits; the old view keeps its own.");
            cvs->Source = MakeShapingSource();
            auto newView = cvs->View;
            auto newShaping = safe_cast<ICollectionViewShaping^>(newView);
            VERIFY_IS_FALSE(newView == view);
            VERIFY_ARE_STRINGS_EQUAL(L"abcd", ShapingNamesOf(newView)->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"cbad", ShapingNamesOf(view)->Data());

            LOG_OUTPUT(L"A sort change on the CollectionViewSource replaces the view's sort edits.");
            newShaping->SortDescriptions->Append(ref new SortDescription(L"Int32Property", CollectionViewSortDirection::Descending));
            VERIFY_ARE_EQUAL(2u, newShaping->SortDescriptions->Size);
            cvs->SortDescriptions->Clear();
            cvs->SortDescriptions->Append(ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Descending));
            VERIFY_ARE_EQUAL(1u, newShaping->SortDescriptions->Size);
            VERIFY_ARE_STRINGS_EQUAL(L"dcba", ShapingNamesOf(newView)->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"cbad", ShapingNamesOf(view)->Data());

            LOG_OUTPUT(L"As in WPF, any change on the CollectionViewSource copies every rule: a group change replaces a sort set on the view.");
            newShaping->SortDescriptions->Clear();
            newShaping->SortDescriptions->Append(ref new SortDescription(L"Int32Property", CollectionViewSortDirection::Ascending));
            auto byValueGroup = ref new PropertyGroupDescription(L"Int32Property");
            cvs->GroupDescriptions->Append(byValueGroup);
            VERIFY_ARE_EQUAL(1u, newShaping->SortDescriptions->Size);
            VERIFY_IS_TRUE(newShaping->SortDescriptions->GetAt(0) == cvs->SortDescriptions->GetAt(0));
            VERIFY_ARE_EQUAL(3u, groupCountOf(newView));
            VERIFY_ARE_STRINGS_EQUAL(L"dcba", ShapingNamesOf(newView)->Data());

            LOG_OUTPUT(L"A group change on the CollectionViewSource replaces the view's group edits.");
            newShaping->GroupDescriptions->Clear();
            newShaping->GroupDescriptions->Append(ref new PropertyGroupDescription(L"StringProperty"));
            VERIFY_ARE_EQUAL(4u, groupCountOf(newView));
            VERIFY_ARE_EQUAL(1u, cvs->GroupDescriptions->Size);
            cvs->GroupDescriptions->Clear();
            cvs->GroupDescriptions->Append(byValueGroup);
            VERIFY_ARE_EQUAL(1u, newShaping->GroupDescriptions->Size);
            VERIFY_IS_TRUE(newShaping->GroupDescriptions->GetAt(0) == byValueGroup);
            VERIFY_ARE_EQUAL(3u, groupCountOf(newView));

            LOG_OUTPUT(L"A rule changed on the CollectionViewSource by a handler of the copy is copied after it.");
            bool isHandled = false;
            auto token = newShaping->SortDescriptions->VectorChanged += ref new ::Windows::Foundation::Collections::VectorChangedEventHandler<SortDescription^>(
                [cvs, &isHandled](::Windows::Foundation::Collections::IObservableVector<SortDescription^>^, ::Windows::Foundation::Collections::IVectorChangedEventArgs^)
                {
                    if (!isHandled)
                    {
                        isHandled = true;
                        cvs->GroupDescriptions->Clear();
                    }
                });
            cvs->SortDescriptions->Clear();
            newShaping->SortDescriptions->VectorChanged -= token;
            VERIFY_IS_TRUE(isHandled);
            VERIFY_ARE_EQUAL(0u, newShaping->SortDescriptions->Size);
            VERIFY_ARE_EQUAL(0u, newShaping->GroupDescriptions->Size);
            VERIFY_IS_NULL(newView->CollectionGroups);
            VERIFY_ARE_STRINGS_EQUAL(L"bdac", ShapingNamesOf(newView)->Data());

            LOG_OUTPUT(L"IsSourceGrouped set after an edit on the view does not throw: the CollectionViewSource has no rule.");
            auto plain = ref new CollectionViewSource();
            plain->Source = ref new Platform::Collections::Vector<Object^>();
            safe_cast<ICollectionViewShaping^>(plain->View)->SortDescriptions->Append(ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Ascending));
            plain->IsSourceGrouped = true;
            VERIFY_IS_NULL(dynamic_cast<ICollectionViewShaping^>(plain->View));

            LOG_OUTPUT(L"A group description held by a retained old view and by the new view regroups both; a view that dropped it does not.");
            auto shared = ref new PropertyGroupDescription(L"Int32Property");
            auto sharing = ref new CollectionViewSource();
            sharing->GroupDescriptions->Append(shared);
            sharing->Source = MakeShapingSource();
            auto oldView = sharing->View;
            sharing->Source = MakeShapingSource();
            auto currentView = sharing->View;
            VERIFY_IS_FALSE(oldView == currentView);
            VERIFY_ARE_EQUAL(3u, groupCountOf(oldView));
            VERIFY_ARE_EQUAL(3u, groupCountOf(currentView));
            shared->PropertyName = L"StringProperty";
            VERIFY_ARE_EQUAL(4u, groupCountOf(oldView));
            VERIFY_ARE_EQUAL(4u, groupCountOf(currentView));
            safe_cast<ICollectionViewShaping^>(oldView)->GroupDescriptions->Clear();
            shared->PropertyName = L"Int32Property";
            VERIFY_IS_NULL(oldView->CollectionGroups);
            VERIFY_ARE_EQUAL(3u, groupCountOf(currentView));

            LOG_OUTPUT(L"Adding a Filter handler copies the sort as well: a view changed from the name sort to a value sort sorts by name again, recomputing once.");
            auto byNameSource = ref new CollectionViewSource();
            byNameSource->SortDescriptions->Append(ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Ascending));
            byNameSource->Source = MakeShapingSource(); // b1 d2 a1 c0
            auto byNameView = byNameSource->View;
            auto byNameShaping = safe_cast<ICollectionViewShaping^>(byNameView);
            byNameShaping->SortDescriptions->Clear();
            byNameShaping->SortDescriptions->Append(ref new SortDescription(L"Int32Property", CollectionViewSortDirection::Ascending));
            VERIFY_ARE_STRINGS_EQUAL(L"cbad", ShapingNamesOf(byNameView)->Data());
            auto counts = std::make_shared<VectorChangeCounts>();
            auto countsToken = CountVectorChanges(byNameView, counts);
            byNameSource->Filter += ref new FilterEventHandler([](Object^, FilterEventArgs^ e)
            {
                e->Accepted = safe_cast<InpcDataSource^>(e->Item)->Int32Property != 0;
            });
            byNameView->VectorChanged -= countsToken;
            VERIFY_ARE_EQUAL(1u, byNameShaping->SortDescriptions->Size);
            VERIFY_IS_TRUE(byNameShaping->SortDescriptions->GetAt(0) == byNameSource->SortDescriptions->GetAt(0));
            VERIFY_ARE_STRINGS_EQUAL(L"abd", ShapingNamesOf(byNameView)->Data());
            VERIFY_ARE_EQUAL(1, counts->resets);
            VERIFY_ARE_EQUAL(1, counts->Total());

            LOG_OUTPUT(L"Removing a Filter handler that is not there copies the rules too, so the name sort comes back; the filter is kept.");
            byNameShaping->SortDescriptions->Clear();
            byNameShaping->SortDescriptions->Append(ref new SortDescription(L"Int32Property", CollectionViewSortDirection::Ascending));
            VERIFY_ARE_STRINGS_EQUAL(L"bad", ShapingNamesOf(byNameView)->Data());
            auto noOpCounts = std::make_shared<VectorChangeCounts>();
            auto noOpCountsToken = CountVectorChanges(byNameView, noOpCounts);
            byNameSource->Filter -= ::Windows::Foundation::EventRegistrationToken{};
            byNameView->VectorChanged -= noOpCountsToken;
            VERIFY_ARE_EQUAL(1u, byNameShaping->SortDescriptions->Size);
            VERIFY_IS_TRUE(byNameShaping->SortDescriptions->GetAt(0) == byNameSource->SortDescriptions->GetAt(0));
            VERIFY_ARE_STRINGS_EQUAL(L"abd", ShapingNamesOf(byNameView)->Data());
            VERIFY_ARE_EQUAL(1, noOpCounts->resets);
            VERIFY_ARE_EQUAL(1, noOpCounts->Total());
        });
    }

    void BindingIntegrationTests::CollectionViewSourceCustomSortHandover()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto byValue = ref new CollectionViewComparer([](Object^ x, Object^ y)
            {
                return safe_cast<InpcDataSource^>(x)->Int32Property - safe_cast<InpcDataSource^>(y)->Int32Property;
            });
            auto byNameDescending = ref new CollectionViewComparer([](Object^ x, Object^ y)
            {
                return Platform::String::CompareOrdinal(safe_cast<InpcDataSource^>(y)->StringProperty, safe_cast<InpcDataSource^>(x)->StringProperty);
            });

            auto source = MakeShapingSource(); // b1 d2 a1 c0
            auto cvs = ref new CollectionViewSource();
            cvs->Source = source;
            auto view = cvs->View;
            auto shaping = safe_cast<ICollectionViewShaping^>(view);

            LOG_OUTPUT(L"The CollectionViewSource's CustomSort is copied to the view.");
            cvs->CustomSort = byValue;
            VERIFY_IS_TRUE(shaping->CustomSort == byValue);
            VERIFY_ARE_STRINGS_EQUAL(L"cbad", ShapingNamesOf(view)->Data());

            LOG_OUTPUT(L"A CustomSort set on the view is the view's: the CollectionViewSource keeps its own.");
            shaping->CustomSort = byNameDescending;
            VERIFY_IS_TRUE(cvs->CustomSort == byValue);
            VERIFY_ARE_STRINGS_EQUAL(L"dcba", ShapingNamesOf(view)->Data());

            LOG_OUTPUT(L"Clearing the CollectionViewSource's CustomSort leaves one set on the view...");
            cvs->CustomSort = nullptr;
            VERIFY_IS_TRUE(shaping->CustomSort == byNameDescending);
            VERIFY_ARE_STRINGS_EQUAL(L"dcba", ShapingNamesOf(view)->Data());

            LOG_OUTPUT(L"...and clears the one it copied.");
            cvs->CustomSort = byValue;
            VERIFY_IS_TRUE(shaping->CustomSort == byValue);
            cvs->CustomSort = nullptr;
            VERIFY_IS_NULL(shaping->CustomSort);
            VERIFY_ARE_STRINGS_EQUAL(L"bdac", ShapingNamesOf(view)->Data());

            LOG_OUTPUT(L"Adding a SortDescription to the CollectionViewSource drops its CustomSort and replaces the view's.");
            cvs->CustomSort = byValue;
            cvs->SortDescriptions->Append(ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Descending));
            VERIFY_IS_NULL(cvs->CustomSort);
            VERIFY_IS_NULL(shaping->CustomSort);
            VERIFY_ARE_EQUAL(1u, shaping->SortDescriptions->Size);
            VERIFY_ARE_STRINGS_EQUAL(L"dcba", ShapingNamesOf(view)->Data());

            LOG_OUTPUT(L"As in WPF, emptying the view's SortDescriptions keeps a CustomSort set on the view; adding one drops it.");
            shaping->CustomSort = byValue;
            VERIFY_ARE_EQUAL(1u, cvs->SortDescriptions->Size);
            cvs->SortDescriptions->Clear();
            VERIFY_IS_TRUE(shaping->CustomSort == byValue);
            VERIFY_ARE_STRINGS_EQUAL(L"cbad", ShapingNamesOf(view)->Data());
            cvs->SortDescriptions->Append(ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Ascending));
            VERIFY_IS_NULL(shaping->CustomSort);
            VERIFY_ARE_STRINGS_EQUAL(L"abcd", ShapingNamesOf(view)->Data());

            auto counts = std::make_shared<VectorChangeCounts>();
            auto token = CountVectorChanges(view, counts);

            LOG_OUTPUT(L"Changes under a CollectionViewSource deferral nested in a view deferral reach the view when the inner one closes, and recompute it once when the outer one does.");
            auto outer = shaping->DeferRefresh();
            auto inner = cvs->DeferRefresh();
            cvs->CustomSort = byValue;
            cvs->GroupDescriptions->Append(ref new PropertyGroupDescription(L"Int32Property"));
            VERIFY_IS_NULL(shaping->CustomSort);
            VERIFY_ARE_EQUAL(1u, shaping->SortDescriptions->Size);
            VERIFY_ARE_EQUAL(0u, shaping->GroupDescriptions->Size);
            delete inner;
            VERIFY_IS_TRUE(shaping->CustomSort == byValue);
            VERIFY_ARE_EQUAL(0u, shaping->SortDescriptions->Size);
            VERIFY_ARE_EQUAL(1u, shaping->GroupDescriptions->Size);
            VERIFY_ARE_EQUAL(0, counts->Total());
            VERIFY_ARE_STRINGS_EQUAL(L"abcd", ShapingNamesOf(view)->Data());
            delete outer;
            VERIFY_ARE_EQUAL(1, counts->resets);
            VERIFY_ARE_EQUAL(1, counts->Total());
            VERIFY_ARE_EQUAL(3u, view->CollectionGroups->Size);
            VERIFY_ARE_STRINGS_EQUAL(L"cbad", ShapingNamesOf(view)->Data());

            LOG_OUTPUT(L"A source change, a Refresh and rule changes under a CollectionViewSource deferral recompute once, when it closes.");
            auto deferral = cvs->DeferRefresh();
            source->Append(MakeShapingItem(L"e", 0));
            cvs->Refresh();
            cvs->CustomSort = nullptr;
            cvs->SortDescriptions->Append(ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Descending));
            cvs->GroupDescriptions->Clear();
            cvs->Culture = L"en-US";
            VERIFY_ARE_EQUAL(1, counts->Total());
            delete deferral;
            VERIFY_ARE_EQUAL(2, counts->resets);
            VERIFY_ARE_EQUAL(2, counts->Total());
            VERIFY_IS_NULL(view->CollectionGroups);
            VERIFY_ARE_STRINGS_EQUAL(L"en-US", shaping->Culture->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"edcba", ShapingNamesOf(view)->Data());

            LOG_OUTPUT(L"Setting the CollectionViewSource's CustomSort to the value it has copies nothing: the view keeps its own sort.");
            cvs->SortDescriptions->Clear();
            shaping->SortDescriptions->Append(ref new SortDescription(L"Int32Property", CollectionViewSortDirection::Ascending));
            VERIFY_ARE_STRINGS_EQUAL(L"cebad", ShapingNamesOf(view)->Data());
            const int beforeUnchanged = counts->Total();
            cvs->CustomSort = nullptr;
            cvs->CustomSort = nullptr;
            VERIFY_ARE_EQUAL(beforeUnchanged, counts->Total());
            VERIFY_ARE_EQUAL(1u, shaping->SortDescriptions->Size);
            VERIFY_ARE_STRINGS_EQUAL(L"Int32Property", shaping->SortDescriptions->GetAt(0)->PropertyName->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"cebad", ShapingNamesOf(view)->Data());

            view->VectorChanged -= token;

            LOG_OUTPUT(L"Under a CollectionViewSource deferral a new Source leaves View as it is; the new view is published when the deferral closes, with the rules.");
            auto deferred = cvs->DeferRefresh();
            auto deferredSource = MakeShapingSource(); // b1 d2 a1 c0
            cvs->Source = deferredSource;
            VERIFY_IS_TRUE(cvs->View == view);
            delete deferred;
            auto deferredView = cvs->View;
            auto deferredShaping = safe_cast<ICollectionViewShaping^>(deferredView);
            VERIFY_IS_FALSE(deferredView == view);
            VERIFY_IS_TRUE(deferredShaping->SourceCollection == deferredSource);
            VERIFY_ARE_STRINGS_EQUAL(L"en-US", deferredShaping->Culture->Data());
            VERIFY_ARE_EQUAL(0u, deferredShaping->SortDescriptions->Size);

            LOG_OUTPUT(L"A sort a consumer then writes to the new view is kept.");
            auto deferredCounts = std::make_shared<VectorChangeCounts>();
            auto deferredToken = CountVectorChanges(deferredView, deferredCounts);
            deferredShaping->SortDescriptions->Append(ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Descending));
            VERIFY_ARE_EQUAL(1u, deferredShaping->SortDescriptions->Size);
            VERIFY_ARE_STRINGS_EQUAL(L"StringProperty", deferredShaping->SortDescriptions->GetAt(0)->PropertyName->Data());
            VERIFY_ARE_EQUAL(1, deferredCounts->resets);
            VERIFY_ARE_EQUAL(1, deferredCounts->Total());
            VERIFY_ARE_STRINGS_EQUAL(L"dcba", ShapingNamesOf(deferredView)->Data());
            deferredView->VectorChanged -= deferredToken;
        });
    }

    void BindingIntegrationTests::CollectionViewSourceNewViewDuringCopy()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto cvs = ref new CollectionViewSource();
            cvs->Source = MakeShapingSource(); // b1 d2 a1 c0
            auto oldView = cvs->View;
            auto newSource = MakeShapingSource();
            bool isArmed = false;
            ICollectionView^ observedView = nullptr;
            Platform::String^ observedNames = nullptr;
            unsigned int observedSortCount = 0;
            cvs->Filter += ref new FilterEventHandler([&](Object^, FilterEventArgs^ e)
            {
                e->Accepted = safe_cast<InpcDataSource^>(e->Item)->Int32Property != 0;
                if (isArmed)
                {
                    isArmed = false;
                    cvs->Source = newSource;
                    observedView = cvs->View;
                    auto observedShaping = safe_cast<ICollectionViewShaping^>(observedView);
                    observedSortCount = observedShaping->SortDescriptions->Size;
                    observedNames = ShapingNamesOf(observedView);

                    // A consumer's own sort on the new view.
                    observedShaping->SortDescriptions->Clear();
                    observedShaping->SortDescriptions->Append(ref new SortDescription(L"Int32Property", CollectionViewSortDirection::Descending));
                }
            });
            VERIFY_ARE_STRINGS_EQUAL(L"bda", ShapingNamesOf(oldView)->Data());

            LOG_OUTPUT(L"A Filter handler that sets Source while a rule is copied into the view: the new view has every rule when it is published.");
            isArmed = true;
            cvs->SortDescriptions->Append(ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Ascending));
            VERIFY_IS_NOT_NULL(observedView);
            VERIFY_IS_FALSE(observedView == oldView);
            VERIFY_IS_TRUE(cvs->View == observedView);
            VERIFY_ARE_EQUAL(1u, observedSortCount);
            VERIFY_ARE_STRINGS_EQUAL(L"abd", observedNames->Data());

            LOG_OUTPUT(L"The copy that was running does not copy the rules into the new view again over the consumer's sort.");
            auto newShaping = safe_cast<ICollectionViewShaping^>(observedView);
            VERIFY_ARE_EQUAL(1u, newShaping->SortDescriptions->Size);
            VERIFY_ARE_STRINGS_EQUAL(L"Int32Property", newShaping->SortDescriptions->GetAt(0)->PropertyName->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"dba", ShapingNamesOf(observedView)->Data());
        });
    }

    void BindingIntegrationTests::CollectionViewSourceCopyPassLimit()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            using namespace ::Windows::Foundation::Collections;

            auto cvs = ref new CollectionViewSource();
            cvs->SortDescriptions->Append(ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Ascending));
            cvs->Source = MakeShapingSource(); // b1 d2 a1 c0
            auto view = cvs->View;
            auto shaping = safe_cast<ICollectionViewShaping^>(view);
            VERIFY_ARE_STRINGS_EQUAL(L"abcd", ShapingNamesOf(view)->Data());

            // Once a copy has written the CollectionViewSource's sort into the view, the handler replaces that sort with a
            // new SortDescription in the other direction, so every copy is followed by another one.
            std::vector<SortDescription^> replacements;
            auto token = shaping->SortDescriptions->VectorChanged += ref new VectorChangedEventHandler<SortDescription^>(
                [cvs, &replacements](IObservableVector<SortDescription^>^, IVectorChangedEventArgs^ e)
                {
                    if (e->CollectionChange == CollectionChange::ItemInserted)
                    {
                        const auto direction = (replacements.size() % 2 == 0)
                            ? CollectionViewSortDirection::Ascending
                            : CollectionViewSortDirection::Descending;
                        replacements.push_back(ref new SortDescription(L"StringProperty", direction));
                        cvs->SortDescriptions->SetAt(0, replacements.back());
                    }
                });

            LOG_OUTPUT(L"A handler that changes the rules after every copy stops the copying after 8 passes, with an error.");
            HRESULT hr = S_OK;
            try
            {
                cvs->SortDescriptions->SetAt(0, ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Descending));
            }
            catch (Platform::Exception^ e)
            {
                hr = e->HResult;
            }
            shaping->SortDescriptions->VectorChanged -= token;
            VERIFY_ARE_EQUAL(E_ILLEGAL_METHOD_CALL, hr);
            VERIFY_ARE_EQUAL(8u, static_cast<unsigned int>(replacements.size()));

            LOG_OUTPUT(L"The view holds the last completed copy, one change behind the CollectionViewSource, and its rows follow it.");
            VERIFY_ARE_EQUAL(1u, cvs->SortDescriptions->Size);
            VERIFY_IS_TRUE(cvs->SortDescriptions->GetAt(0) == replacements[7]);
            VERIFY_ARE_EQUAL(1u, shaping->SortDescriptions->Size);
            VERIFY_IS_TRUE(shaping->SortDescriptions->GetAt(0) == replacements[6]);
            VERIFY_ARE_STRINGS_EQUAL(L"abcd", ShapingNamesOf(view)->Data());

            LOG_OUTPUT(L"With the handler gone, the next change copies the pending sort without an error.");
            cvs->Culture = L"en-US";
            VERIFY_ARE_STRINGS_EQUAL(L"en-US", shaping->Culture->Data());
            VERIFY_ARE_EQUAL(1u, shaping->SortDescriptions->Size);
            VERIFY_IS_TRUE(shaping->SortDescriptions->GetAt(0) == replacements[7]);
            VERIFY_ARE_STRINGS_EQUAL(L"dcba", ShapingNamesOf(view)->Data());
        });
    }

    void BindingIntegrationTests::CollectionViewSourceCopyFailsPartway()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            using namespace ::Windows::Foundation::Collections;

            auto cvs = ref new CollectionViewSource();
            cvs->Source = MakeShapingSource(); // b1 d2 a1 c0
            auto view = cvs->View;
            auto shaping = safe_cast<ICollectionViewShaping^>(view);
            VERIFY_ARE_STRINGS_EQUAL(L"bdac", ShapingNamesOf(view)->Data());

            // During the sort copy, the handler changes the groups (recorded for after the copy), then fails the copy.
            auto byValueGroup = ref new PropertyGroupDescription(L"Int32Property");
            bool isArmed = true;
            auto token = shaping->SortDescriptions->VectorChanged += ref new VectorChangedEventHandler<SortDescription^>(
                [cvs, byValueGroup, &isArmed](IObservableVector<SortDescription^>^, IVectorChangedEventArgs^)
                {
                    if (isArmed)
                    {
                        isArmed = false;
                        cvs->GroupDescriptions->Append(byValueGroup);
                        throw ref new Platform::InvalidArgumentException();
                    }
                });

            LOG_OUTPUT(L"The failure propagates to the change that started the copy.");
            HRESULT hr = S_OK;
            try
            {
                cvs->SortDescriptions->Append(ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Ascending));
            }
            catch (Platform::Exception^ e)
            {
                hr = e->HResult;
            }
            shaping->SortDescriptions->VectorChanged -= token;
            VERIFY_IS_FALSE(isArmed);
            VERIFY_ARE_EQUAL(E_INVALIDARG, hr);

            LOG_OUTPUT(L"The CollectionViewSource keeps its rules, and the groups were not copied.");
            VERIFY_ARE_EQUAL(1u, cvs->SortDescriptions->Size);
            VERIFY_ARE_EQUAL(1u, cvs->GroupDescriptions->Size);
            VERIFY_ARE_EQUAL(0u, shaping->GroupDescriptions->Size);
            VERIFY_IS_NULL(view->CollectionGroups);

            LOG_OUTPUT(L"The next change copies the sort and the groups that are still pending.");
            cvs->Culture = L"en-US";
            VERIFY_ARE_STRINGS_EQUAL(L"en-US", shaping->Culture->Data());
            VERIFY_ARE_EQUAL(1u, shaping->SortDescriptions->Size);
            VERIFY_IS_TRUE(shaping->SortDescriptions->GetAt(0) == cvs->SortDescriptions->GetAt(0));
            VERIFY_ARE_EQUAL(1u, shaping->GroupDescriptions->Size);
            VERIFY_IS_TRUE(shaping->GroupDescriptions->GetAt(0) == byValueGroup);
            VERIFY_IS_NOT_NULL(view->CollectionGroups);
            VERIFY_ARE_EQUAL(3u, view->CollectionGroups->Size);
            VERIFY_ARE_STRINGS_EQUAL(L"abcd", ShapingNamesOf(view)->Data());
        });
    }

    void BindingIntegrationTests::CollectionViewSourceCopyWhenHandlerShrinksRules()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            using namespace ::Windows::Foundation::Collections;

            auto cvs = ref new CollectionViewSource();
            auto byName = ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Ascending);
            cvs->SortDescriptions->Append(byName);
            cvs->Source = MakeShapingSource(); // b1 d2 a1 c0
            auto view = cvs->View;
            auto shaping = safe_cast<ICollectionViewShaping^>(view);
            VERIFY_ARE_STRINGS_EQUAL(L"abcd", ShapingNamesOf(view)->Data());

            // When the copy appends the first sort to the view, the handler removes the CollectionViewSource's last sort.
            bool isArmed = true;
            auto token = shaping->SortDescriptions->VectorChanged += ref new VectorChangedEventHandler<SortDescription^>(
                [cvs, &isArmed](IObservableVector<SortDescription^>^, IVectorChangedEventArgs^ e)
                {
                    if (isArmed && e->CollectionChange == CollectionChange::ItemInserted)
                    {
                        isArmed = false;
                        cvs->SortDescriptions->RemoveAt(cvs->SortDescriptions->Size - 1);
                    }
                });

            LOG_OUTPUT(L"A handler that removes a sort while the sorts are copied raises no error.");
            cvs->SortDescriptions->Append(ref new SortDescription(L"Int32Property", CollectionViewSortDirection::Descending));
            shaping->SortDescriptions->VectorChanged -= token;
            VERIFY_IS_FALSE(isArmed);

            LOG_OUTPUT(L"The view has the CollectionViewSource's remaining sort, and its rows follow it.");
            VERIFY_ARE_EQUAL(1u, cvs->SortDescriptions->Size);
            VERIFY_ARE_EQUAL(1u, shaping->SortDescriptions->Size);
            VERIFY_IS_TRUE(shaping->SortDescriptions->GetAt(0) == byName);
            VERIFY_ARE_STRINGS_EQUAL(L"abcd", ShapingNamesOf(view)->Data());
        });
    }

    void BindingIntegrationTests::CollectionViewSourceRefreshCopiesPendingRules()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            using namespace ::Windows::Foundation::Collections;

            auto cvs = ref new CollectionViewSource();
            cvs->Source = MakeShapingSource(); // b1 d2 a1 c0
            auto view = cvs->View;
            auto shaping = safe_cast<ICollectionViewShaping^>(view);

            // During the sort copy, the handler changes the groups (recorded for after the copy), then fails the copy.
            auto byValueGroup = ref new PropertyGroupDescription(L"Int32Property");
            bool isArmed = true;
            auto token = shaping->SortDescriptions->VectorChanged += ref new VectorChangedEventHandler<SortDescription^>(
                [cvs, byValueGroup, &isArmed](IObservableVector<SortDescription^>^, IVectorChangedEventArgs^)
                {
                    if (isArmed)
                    {
                        isArmed = false;
                        cvs->GroupDescriptions->Append(byValueGroup);
                        throw ref new Platform::InvalidArgumentException();
                    }
                });

            HRESULT hr = S_OK;
            try
            {
                cvs->SortDescriptions->Append(ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Ascending));
            }
            catch (Platform::Exception^ e)
            {
                hr = e->HResult;
            }
            shaping->SortDescriptions->VectorChanged -= token;
            VERIFY_IS_FALSE(isArmed);
            VERIFY_ARE_EQUAL(E_INVALIDARG, hr);
            VERIFY_ARE_EQUAL(0u, shaping->GroupDescriptions->Size);
            VERIFY_IS_NULL(view->CollectionGroups);

            LOG_OUTPUT(L"Refresh on the CollectionViewSource copies the sort and the groups that are still pending.");
            cvs->Refresh();
            VERIFY_ARE_EQUAL(1u, shaping->SortDescriptions->Size);
            VERIFY_IS_TRUE(shaping->SortDescriptions->GetAt(0) == cvs->SortDescriptions->GetAt(0));
            VERIFY_ARE_EQUAL(1u, shaping->GroupDescriptions->Size);
            VERIFY_IS_TRUE(shaping->GroupDescriptions->GetAt(0) == byValueGroup);
            VERIFY_IS_NOT_NULL(view->CollectionGroups);
            VERIFY_ARE_EQUAL(3u, view->CollectionGroups->Size);
            VERIFY_ARE_STRINGS_EQUAL(L"abcd", ShapingNamesOf(view)->Data());
        });
    }

    void BindingIntegrationTests::CollectionViewSourceSharedRulesDoNotLeakViews()
    {
        TestCleanupWrapper cleanup;
        PropertyGroupDescription^ shared = nullptr;
        CollectionViewSource^ kept = nullptr;
        Platform::WeakReference replacedViewRef;
        Platform::WeakReference releasedCvsRef;
        Platform::WeakReference releasedViewRef;
        Platform::WeakReference releasedCaptureRef;

        RunOnUIThread([&]()
        {
            auto byValue = [](Object^ x, Object^ y)
            {
                return safe_cast<InpcDataSource^>(x)->Int32Property - safe_cast<InpcDataSource^>(y)->Int32Property;
            };
            shared = ref new PropertyGroupDescription(L"Int32Property");

            kept = ref new CollectionViewSource();
            kept->CustomSort = ref new CollectionViewComparer(byValue);
            kept->GroupDescriptions->Append(shared);
            kept->Source = MakeShapingSource(); // b1 d2 a1 c0
            auto replacedView = kept->View;
            VERIFY_ARE_EQUAL(3u, replacedView->CollectionGroups->Size);
            replacedViewRef = replacedView;

            auto released = ref new CollectionViewSource();
            // An object the comparer captures, destroyed with it.
            auto captured = MakeShapingItem(L"captured", 0);
            released->CustomSort = ref new CollectionViewComparer([captured, byValue](Object^ x, Object^ y)
            {
                (void)captured;
                return byValue(x, y);
            });
            released->GroupDescriptions->Append(shared);
            released->Source = MakeShapingSource();
            VERIFY_ARE_EQUAL(3u, released->View->CollectionGroups->Size);
            releasedCvsRef = released;
            releasedViewRef = released->View;
            releasedCaptureRef = captured;

            LOG_OUTPUT(L"A new Source replaces the view that holds the shared rules.");
            kept->Source = MakeShapingSource();
            VERIFY_IS_FALSE(kept->View == replacedView);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"The replaced view, and the released CollectionViewSource with its view and comparer, are destroyed while the group description lives.");
            VERIFY_IS_NULL(replacedViewRef.Resolve<Object>());
            VERIFY_IS_NULL(releasedCvsRef.Resolve<CollectionViewSource>());
            VERIFY_IS_NULL(releasedViewRef.Resolve<Object>());
            VERIFY_IS_NULL(releasedCaptureRef.Resolve<InpcDataSource>());

            LOG_OUTPUT(L"The shared description still regroups the view that holds it.");
            VERIFY_ARE_EQUAL(3u, kept->View->CollectionGroups->Size);
            shared->PropertyName = L"StringProperty";
            VERIFY_ARE_EQUAL(4u, kept->View->CollectionGroups->Size);
            kept = nullptr;
            shared = nullptr;
        });
    }

    ref class ParityGroupKeyConverter sealed : public IValueConverter
    {
    public:
        virtual Object^ Convert(Object^ value, wxaml_interop::TypeName, Object^ parameter, String^ language)
        {
            LastParameter = parameter;
            LastLanguage = language;
            return (safe_cast<int32>(value) % 2 == 0) ? ref new String(L"even") : ref new String(L"odd");
        }

        property Object^ LastParameter;
        property String^ LastLanguage;

        virtual Object^ ConvertBack(Object^, wxaml_interop::TypeName, Object^, String^)
        {
            throw ref new Platform::NotImplementedException();
        }
    };

    void BindingIntegrationTests::CollectionViewSourceGroupConverter()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto groupKeyOf = [](Object^ group)
            {
                auto provider = safe_cast<ICustomPropertyProvider^>(group);
                return safe_cast<String^>(provider->GetCustomProperty(L"Key")->GetValue(group));
            };

            VERIFY_IS_NULL((ref new PropertyGroupDescription(L"Int32Property"))->Converter);

            auto converter = ref new ParityGroupKeyConverter();
            auto description = ref new PropertyGroupDescription(L"Int32Property", converter);
            VERIFY_IS_TRUE(description->Converter == converter);
            VERIFY_ARE_STRINGS_EQUAL(L"Int32Property", description->PropertyName->Data());

            LOG_OUTPUT(L"The converter maps each property value to its group key.");
            auto cvs = ref new CollectionViewSource();
            cvs->Source = MakeShapingSource();
            cvs->GroupDescriptions->Append(description);
            auto groups = cvs->View->CollectionGroups;
            VERIFY_IS_NOT_NULL(groups);
            VERIFY_ARE_EQUAL(2u, groups->Size);

            auto odd = safe_cast<ICollectionViewGroup^>(groups->GetAt(0));
            auto even = safe_cast<ICollectionViewGroup^>(groups->GetAt(1));
            VERIFY_ARE_STRINGS_EQUAL(L"odd", groupKeyOf(odd->Group)->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"ba", ShapingNamesOf(odd->GroupItems)->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"even", groupKeyOf(even->Group)->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"dc", ShapingNamesOf(even->GroupItems)->Data());

            LOG_OUTPUT(L"As in WPF, Convert gets the level as its parameter and the view's Culture as its language.");
            VERIFY_ARE_EQUAL(0, safe_cast<int32>(converter->LastParameter));
            VERIFY_IS_TRUE(converter->LastLanguage == nullptr || converter->LastLanguage->Length() == 0);
            auto innerConverter = ref new ParityGroupKeyConverter();
            cvs->Culture = L"de-DE";
            cvs->GroupDescriptions->Append(ref new PropertyGroupDescription(L"Int32Property", innerConverter));
            VERIFY_ARE_EQUAL(1, safe_cast<int32>(innerConverter->LastParameter));
            VERIFY_ARE_STRINGS_EQUAL(L"de-DE", innerConverter->LastLanguage->Data());
            VERIFY_ARE_EQUAL(0, safe_cast<int32>(converter->LastParameter));
            VERIFY_ARE_STRINGS_EQUAL(L"de-DE", converter->LastLanguage->Data());

            LOG_OUTPUT(L"PropertyGroupDescription is settable, as in WPF: a change regroups the views that use it.");
            auto settable = ref new PropertyGroupDescription();
            VERIFY_IS_NULL(settable->PropertyName);
            VERIFY_ARE_EQUAL(CollectionViewStringComparison::Ordinal, settable->StringComparison);
            auto other = ref new CollectionViewSource();
            other->Source = MakeShapingSource(); // b1 d2 a1 c0
            other->GroupDescriptions->Append(settable);
            VERIFY_ARE_EQUAL(4u, other->View->CollectionGroups->Size);
            settable->PropertyName = L"Int32Property";
            VERIFY_ARE_EQUAL(3u, other->View->CollectionGroups->Size);
            settable->Converter = converter;
            VERIFY_ARE_EQUAL(2u, other->View->CollectionGroups->Size);
        });
    }

    // WPF's GroupDescription subclass pattern: groups by the first letter, matched case-insensitively.
    ref class FirstLetterGroupDescription sealed : public GroupDescription
    {
    public:
        property int Calls;

    protected:
        virtual Object^ GroupNameFromItemCore(Object^ item, int level, String^ culture) override
        {
            Calls++;
            auto name = safe_cast<InpcDataSource^>(item)->StringProperty;
            return ref new String(name->Data(), 1);
        }

        virtual bool NamesMatchCore(Object^ groupName, Object^ itemName) override
        {
            return _wcsicmp(safe_cast<String^>(groupName)->Data(), safe_cast<String^>(itemName)->Data()) == 0;
        }
    };

    void BindingIntegrationTests::CollectionViewSourceCustomGroupDescription()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto source = ref new Platform::Collections::Vector<Object^>();
            source->Append(MakeShapingItem(L"apple", 1));
            source->Append(MakeShapingItem(L"Bean", 2));
            source->Append(MakeShapingItem(L"Avocado", 3));
            source->Append(MakeShapingItem(L"banana", 4));

            auto description = ref new FirstLetterGroupDescription();
            auto cvs = ref new CollectionViewSource();
            cvs->Source = source;
            cvs->GroupDescriptions->Append(description);

            LOG_OUTPUT(L"The view groups by the derived class's GroupNameFromItem and NamesMatch.");
            VERIFY_IS_TRUE(description->Calls >= 4);
            auto groups = cvs->View->CollectionGroups;
            VERIFY_ARE_EQUAL(2u, groups->Size);
            VERIFY_ARE_STRINGS_EQUAL(L"appleAvocado", ShapingNamesOf(safe_cast<ICollectionViewGroup^>(groups->GetAt(0))->GroupItems)->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"Beanbanana", ShapingNamesOf(safe_cast<ICollectionViewGroup^>(groups->GetAt(1))->GroupItems)->Data());

            LOG_OUTPUT(L"An added item joins the group its name matches; a new name starts a group.");
            source->Append(MakeShapingItem(L"Cherry", 5));
            source->Append(MakeShapingItem(L"bramble", 6));
            VERIFY_ARE_EQUAL(3u, groups->Size);
            VERIFY_ARE_STRINGS_EQUAL(L"Beanbananabramble", ShapingNamesOf(safe_cast<ICollectionViewGroup^>(groups->GetAt(1))->GroupItems)->Data());

            LOG_OUTPUT(L"GroupDescription's SortDescriptions order its groups, as on PropertyGroupDescription.");
            description->SortDescriptions->Append(ref new SortDescription(L"Name", CollectionViewSortDirection::Descending));
            VERIFY_ARE_EQUAL(3u, groups->Size);
            VERIFY_ARE_STRINGS_EQUAL(L"Cherry", ShapingNamesOf(safe_cast<ICollectionViewGroup^>(groups->GetAt(0))->GroupItems)->Data());
        });
    }

    // A GroupDescription whose grouping changes with its own state, which it announces with OnPropertyChanged (WPF).
    ref class ThresholdGroupDescription sealed : public GroupDescription
    {
    public:
        property int Threshold
        {
            int get() { return m_threshold; }
            void set(int value)
            {
                m_threshold = value;
                OnPropertyChanged(ref new PropertyChangedEventArgs(L"Threshold"));
            }
        }

    protected:
        virtual Object^ GroupNameFromItemCore(Object^ item, int level, String^ culture) override
        {
            return safe_cast<InpcDataSource^>(item)->Int32Property >= m_threshold ? L"high" : L"low";
        }

    private:
        int m_threshold = 2;
    };

    void BindingIntegrationTests::CollectionViewSourceWpfParityMembers()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            LOG_OUTPUT(L"CanSort, CanFilter and CanGroup are true on the view a CollectionViewSource creates over a list.");
            auto cvs = ref new CollectionViewSource();
            cvs->Source = MakeShapingSource(); // b1 d2 a1 c0
            auto shaping = safe_cast<ICollectionViewShaping^>(cvs->View);
            VERIFY_IS_TRUE(shaping->CanSort);
            VERIFY_IS_TRUE(shaping->CanFilter);
            VERIFY_IS_TRUE(shaping->CanGroup);

            LOG_OUTPUT(L"Culture is a DependencyProperty, as in WPF; set through it, it reaches the view.");
            cvs->SortDescriptions->Append(ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Ascending));
            VERIFY_IS_NOT_NULL(CollectionViewSource::CultureProperty);
            cvs->SetValue(CollectionViewSource::CultureProperty, L"sv-SE");
            VERIFY_ARE_STRINGS_EQUAL(L"sv-SE", cvs->Culture->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"sv-SE", shaping->Culture->Data());
            LOG_OUTPUT(L"An invalid tag set through the property system is undone.");
            cvs->SetValue(CollectionViewSource::CultureProperty, L"not a culture");
            VERIFY_ARE_STRINGS_EQUAL(L"sv-SE", cvs->Culture->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"sv-SE", shaping->Culture->Data());
            LOG_OUTPUT(L"As in WPF, a Culture set on the view is the view's: the CollectionViewSource keeps its own.");
            shaping->Culture = L"en-US";
            VERIFY_ARE_STRINGS_EQUAL(L"sv-SE", cvs->Culture->Data());

            LOG_OUTPUT(L"Groups answer ICollectionViewGroup2 (WPF CollectionViewGroup.ItemCount and IsBottomLevel), which requires ICollectionViewGroup. The WPF group is a CollectionGroups entry's Group (the entry's GroupItems are its leaves); it is its own Group, and its Name custom property is WPF's Name.");
            auto nameOf = [](Object^ group)
            {
                return safe_cast<ICustomPropertyProvider^>(group)->GetCustomProperty(L"Name")->GetValue(group);
            };
            cvs->GroupDescriptions->Append(ref new PropertyGroupDescription(L"Int32Property"));
            cvs->GroupDescriptions->Append(ref new PropertyGroupDescription(L"StringProperty"));
            auto top = safe_cast<ICollectionViewGroup2^>(safe_cast<ICollectionViewGroup^>(cvs->View->CollectionGroups->GetAt(0))->Group);
            VERIFY_ARE_EQUAL(1, safe_cast<int32>(nameOf(top)));
            VERIFY_ARE_EQUAL(2, top->ItemCount);
            VERIFY_IS_FALSE(top->IsBottomLevel);
            VERIFY_ARE_EQUAL(2u, top->GroupItems->Size);
            auto bottom = safe_cast<ICollectionViewGroup2^>(top->GroupItems->GetAt(0));
            VERIFY_IS_TRUE(bottom->IsBottomLevel);
            VERIFY_ARE_EQUAL(1, bottom->ItemCount);
            VERIFY_ARE_STRINGS_EQUAL(L"a", safe_cast<String^>(nameOf(bottom->Group))->Data());

            LOG_OUTPUT(L"An IsSourceGrouped view's groups answer it too.");
            auto groupedSource = ref new Platform::Collections::Vector<Object^>();
            auto firstGroup = ref new InpcDataSource();
            firstGroup->StringProperty = L"g";
            auto groupItems = MakeShapingSource();
            firstGroup->ObjectProperty = groupItems;
            groupedSource->Append(firstGroup);
            auto sourceGrouped = ref new CollectionViewSource();
            sourceGrouped->IsSourceGrouped = true;
            sourceGrouped->ItemsPath = ref new PropertyPath(L"ObjectProperty");
            sourceGrouped->Source = groupedSource;
            auto sourceGroup = safe_cast<ICollectionViewGroup2^>(sourceGrouped->View->CollectionGroups->GetAt(0));
            VERIFY_IS_TRUE(sourceGroup->Group == firstGroup);
            VERIFY_ARE_EQUAL(4, sourceGroup->ItemCount);
            VERIFY_IS_TRUE(sourceGroup->IsBottomLevel);
            {
                LOG_OUTPUT(L"GetIids reports ICollectionViewGroup2 on a group that answers it.");
                ULONG iidCount = 0;
                IID* iids = nullptr;
                VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(sourceGroup)->GetIids(&iidCount, &iids));
                bool isListed = false;
                for (ULONG i = 0; i < iidCount; ++i)
                {
                    isListed = isListed || InlineIsEqualGUID(iids[i], __uuidof(ICollectionViewGroup2^));
                }
                CoTaskMemFree(iids);
                VERIFY_IS_TRUE(isListed);
            }

            LOG_OUTPUT(L"A group name that is a collection puts the item in each of its groups, as in WPF.");
            auto tagged = ref new Platform::Collections::Vector<Object^>();
            auto both = MakeShapingItem(L"x", 0);
            auto xTags = ref new Platform::Collections::Vector<Object^>();
            xTags->Append(L"red");
            xTags->Append(L"blue");
            both->ObjectProperty = xTags;
            auto one = MakeShapingItem(L"y", 0);
            one->ObjectProperty = L"blue";
            auto none = MakeShapingItem(L"z", 0);
            none->ObjectProperty = ref new Platform::Collections::Vector<Object^>();
            tagged->Append(both);
            tagged->Append(one);
            tagged->Append(none);
            auto tags = ref new CollectionViewSource();
            tags->Source = tagged;
            tags->GroupDescriptions->Append(ref new PropertyGroupDescription(L"ObjectProperty"));
            auto tagGroups = tags->View->CollectionGroups;
            VERIFY_ARE_EQUAL(2u, tagGroups->Size);
            auto red = safe_cast<ICollectionViewGroup2^>(tagGroups->GetAt(0));
            auto blue = safe_cast<ICollectionViewGroup2^>(tagGroups->GetAt(1));
            VERIFY_ARE_STRINGS_EQUAL(L"red", safe_cast<String^>(nameOf(red->Group))->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"x", ShapingNamesOf(red->GroupItems)->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"blue", safe_cast<String^>(nameOf(blue->Group))->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"xy", ShapingNamesOf(blue->GroupItems)->Data());
            VERIFY_ARE_EQUAL(3u, tags->View->Size);

            LOG_OUTPUT(L"A source change while an item is in several groups recomputes the groups.");
            auto added = MakeShapingItem(L"w", 0);
            added->ObjectProperty = L"red";
            tagged->Append(added);
            VERIFY_ARE_STRINGS_EQUAL(L"xw", ShapingNamesOf(safe_cast<ICollectionViewGroup2^>(tags->View->CollectionGroups->GetAt(0))->GroupItems)->Data());
            tagged->RemoveAt(0);
            VERIFY_ARE_EQUAL(2u, tags->View->CollectionGroups->Size);
            VERIFY_ARE_STRINGS_EQUAL(L"w", ShapingNamesOf(safe_cast<ICollectionViewGroup2^>(tags->View->CollectionGroups->GetAt(1))->GroupItems)->Data());

            LOG_OUTPUT(L"GroupDescription.OnPropertyChanged regroups the views that use the description.");
            auto threshold = ref new ThresholdGroupDescription();
            auto byThreshold = ref new CollectionViewSource();
            byThreshold->Source = MakeShapingSource(); // b1 d2 a1 c0
            byThreshold->GroupDescriptions->Append(threshold);
            VERIFY_ARE_STRINGS_EQUAL(L"d", ShapingNamesOf(safe_cast<ICollectionViewGroup2^>(byThreshold->View->CollectionGroups->GetAt(1))->GroupItems)->Data());
            threshold->Threshold = 1;
            VERIFY_ARE_STRINGS_EQUAL(L"bda", ShapingNamesOf(safe_cast<ICollectionViewGroup2^>(byThreshold->View->CollectionGroups->GetAt(0))->GroupItems)->Data());
        });
    }

    void BindingIntegrationTests::CollectionViewSourceGroupNames()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto keyOf = [](Object^ group)
            {
                auto provider = safe_cast<ICustomPropertyProvider^>(safe_cast<ICollectionViewGroup^>(group)->Group);
                return safe_cast<int32>(provider->GetCustomProperty(L"Key")->GetValue(safe_cast<ICollectionViewGroup^>(group)->Group));
            };
            auto namesAt = [](::Windows::Foundation::Collections::IObservableVector<Object^>^ groups, unsigned int index)
            {
                return ShapingNamesOf(safe_cast<ICollectionViewGroup^>(groups->GetAt(index))->GroupItems);
            };

            auto source = MakeShapingSource(); // b1 d2 a1 c0
            auto description = ref new PropertyGroupDescription(L"Int32Property");
            description->GroupNames->Append(3);
            description->GroupNames->Append(1);
            auto cvs = ref new CollectionViewSource();
            cvs->Source = source;
            cvs->GroupDescriptions->Append(description);

            LOG_OUTPUT(L"As in WPF, the GroupNames groups come first, in order, even when empty; the others follow their first item.");
            auto groups = cvs->View->CollectionGroups;
            VERIFY_ARE_EQUAL(4u, groups->Size);
            VERIFY_ARE_EQUAL(3, keyOf(groups->GetAt(0)));
            VERIFY_ARE_EQUAL(1, keyOf(groups->GetAt(1)));
            VERIFY_ARE_EQUAL(2, keyOf(groups->GetAt(2)));
            VERIFY_ARE_EQUAL(0, keyOf(groups->GetAt(3)));
            VERIFY_ARE_STRINGS_EQUAL(L"", namesAt(groups, 0)->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"ba", namesAt(groups, 1)->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"badc", ShapingNamesOf(cvs->View)->Data());

            LOG_OUTPUT(L"An item joins its explicit group; the group stays when it empties, other groups go.");
            source->Append(MakeShapingItem(L"e", 3));
            VERIFY_ARE_EQUAL(4u, groups->Size);
            VERIFY_ARE_STRINGS_EQUAL(L"e", namesAt(groups, 0)->Data());
            source->RemoveAt(4);
            VERIFY_ARE_EQUAL(4u, groups->Size);
            VERIFY_ARE_STRINGS_EQUAL(L"", namesAt(groups, 0)->Data());
            source->RemoveAt(1); // d, the only item of group 2
            VERIFY_ARE_EQUAL(3u, groups->Size);
            VERIFY_ARE_EQUAL(0, keyOf(groups->GetAt(2)));

            LOG_OUTPUT(L"A new non-explicit group goes after the explicit ones.");
            source->InsertAt(0, MakeShapingItem(L"f", 7));
            VERIFY_ARE_EQUAL(4u, groups->Size);
            VERIFY_ARE_EQUAL(3, keyOf(groups->GetAt(0)));
            VERIFY_ARE_EQUAL(1, keyOf(groups->GetAt(1)));
            VERIFY_ARE_EQUAL(7, keyOf(groups->GetAt(2)));

            LOG_OUTPUT(L"Changing GroupNames regroups.");
            description->GroupNames->Clear();
            VERIFY_ARE_EQUAL(3u, groups->Size);
            VERIFY_ARE_EQUAL(7, keyOf(groups->GetAt(0)));
        });
    }

    void BindingIntegrationTests::CollectionViewSourceMarkup()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto panel = safe_cast<StackPanel^>(XamlReader::Load(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <StackPanel.Resources>"
                L"    <CollectionViewSource x:Key='People' IsLiveSortingRequested='True'>"
                L"      <CollectionViewSource.SortDescriptions>"
                L"        <SortDescription PropertyName='StringProperty' Direction='Descending'/>"
                L"      </CollectionViewSource.SortDescriptions>"
                L"      <CollectionViewSource.GroupDescriptions>"
                L"        <PropertyGroupDescription PropertyName='Int32Property' StringComparison='OrdinalIgnoreCase'/>"
                L"      </CollectionViewSource.GroupDescriptions>"
                L"      <CollectionViewSource.LiveSortingProperties>"
                L"        <x:String>StringProperty</x:String>"
                L"      </CollectionViewSource.LiveSortingProperties>"
                L"    </CollectionViewSource>"
                L"  </StackPanel.Resources>"
                L"</StackPanel>"));
            auto cvs = safe_cast<CollectionViewSource^>(panel->Resources->Lookup(L"People"));

            LOG_OUTPUT(L"Markup fills the descriptor collections and sets IsLive*Requested, as WPF's idiom does.");
            VERIFY_IS_TRUE(cvs->IsLiveSortingRequested);
            VERIFY_ARE_EQUAL(1u, cvs->SortDescriptions->Size);
            auto sort = cvs->SortDescriptions->GetAt(0);
            VERIFY_ARE_STRINGS_EQUAL(L"StringProperty", sort->PropertyName->Data());
            VERIFY_ARE_EQUAL(CollectionViewSortDirection::Descending, sort->Direction);
            VERIFY_ARE_EQUAL(1u, cvs->GroupDescriptions->Size);
            auto group = safe_cast<PropertyGroupDescription^>(cvs->GroupDescriptions->GetAt(0));
            VERIFY_ARE_STRINGS_EQUAL(L"Int32Property", group->PropertyName->Data());
            VERIFY_ARE_EQUAL(CollectionViewStringComparison::OrdinalIgnoreCase, group->StringComparison);
            VERIFY_ARE_EQUAL(1u, cvs->LiveSortingProperties->Size);
            VERIFY_ARE_STRINGS_EQUAL(L"StringProperty", cvs->LiveSortingProperties->GetAt(0)->Data());

            LOG_OUTPUT(L"The rules shape the view once Source is set.");
            cvs->Source = MakeShapingSource(); // b1 d2 a1 c0
            VERIFY_ARE_STRINGS_EQUAL(L"dcba", ShapingNamesOf(cvs->View)->Data());
            VERIFY_ARE_EQUAL(3u, cvs->View->CollectionGroups->Size);
            auto live = safe_cast<ICollectionViewLiveShaping^>(cvs->View);
            VERIFY_IS_TRUE(live->IsLiveSorting->Value);
            VERIFY_ARE_EQUAL(1u, live->LiveSortingProperties->Size);

            LOG_OUTPUT(L"As in WPF, a SortDescription a collection holds is sealed.");
            bool threw = false;
            try
            {
                sort->Direction = CollectionViewSortDirection::Ascending;
            }
            catch (Platform::Exception^)
            {
                threw = true;
            }
            VERIFY_IS_TRUE(threw);
            VERIFY_ARE_EQUAL(CollectionViewSortDirection::Descending, sort->Direction);

            auto ascending = ref new SortDescription();
            ascending->PropertyName = L"StringProperty";
            ascending->Direction = CollectionViewSortDirection::Ascending;
            cvs->SortDescriptions->SetAt(0, ascending);
            VERIFY_ARE_STRINGS_EQUAL(L"abcd", ShapingNamesOf(cvs->View)->Data());

            LOG_OUTPUT(L"IsLiveSortingRequested is a DependencyProperty, so it can be bound.");
            VERIFY_IS_NOT_NULL(CollectionViewSource::IsLiveSortingRequestedProperty);
            cvs->ClearValue(CollectionViewSource::IsLiveSortingRequestedProperty);
            VERIFY_IS_FALSE(cvs->IsLiveSortingRequested);
            VERIFY_IS_FALSE(live->IsLiveSorting->Value);
        });
    }

    void BindingIntegrationTests::CollectionViewSourceIncrementalUpdates()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto source = MakeShapingSource(); // b1 d2 a1 c0
            auto cvs = ref new CollectionViewSource();
            cvs->Source = source;
            cvs->SortDescriptions->Append(ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Ascending));
            safe_cast<ICollectionViewShaping^>(cvs->View)->Filter = ref new CollectionViewFilter([](Object^ item)
            {
                return safe_cast<InpcDataSource^>(item)->Int32Property != 0;
            });
            auto view = cvs->View;
            VERIFY_ARE_STRINGS_EQUAL(L"abd", ShapingNamesOf(view)->Data());

            auto counts = std::make_shared<VectorChangeCounts>();
            auto token = CountVectorChanges(view, counts);
            auto step = [&](Platform::String^ expectedNames, const wchar_t* expectedLog)
            {
                VERIFY_ARE_STRINGS_EQUAL(expectedNames->Data(), ShapingNamesOf(view)->Data());
                VERIFY_ARE_STRINGS_EQUAL(expectedLog, counts->log.c_str());
                counts->log.clear();
            };

            LOG_OUTPUT(L"An added item is inserted at its sorted position.");
            source->Append(MakeShapingItem(L"e", 2));
            step(L"abde", L"+3");

            LOG_OUTPUT(L"An item the filter rejects raises nothing, added or removed.");
            source->InsertAt(0, MakeShapingItem(L"f", 0));
            step(L"abde", L"");

            LOG_OUTPUT(L"A removed item is removed from its position, and currency stays on its item.");
            VERIFY_IS_TRUE(view->MoveCurrentToPosition(1));
            source->RemoveAt(2); // d
            step(L"abe", L"-2");
            VERIFY_ARE_STRINGS_EQUAL(L"b", safe_cast<InpcDataSource^>(view->CurrentItem)->StringProperty->Data());

            LOG_OUTPUT(L"A replaced item that sorts elsewhere moves.");
            source->SetAt(1, MakeShapingItem(L"g", 1)); // b -> g
            step(L"aeg", L"-1+2");

            LOG_OUTPUT(L"A replaced item that sorts in place is an ItemChanged.");
            source->SetAt(4, MakeShapingItem(L"c", 2)); // e -> c
            step(L"acg", L"~1");

            LOG_OUTPUT(L"A replaced item the filter now accepts is inserted.");
            source->SetAt(3, MakeShapingItem(L"b", 1)); // c0 -> b1
            step(L"abcg", L"+1");

            LOG_OUTPUT(L"The incremental result matches a full recompute.");
            cvs->Refresh();
            step(L"abcg", L"R");

            LOG_OUTPUT(L"A source Reset recomputes fully.");
            source->Clear();
            step(L"", L"R");

            view->VectorChanged -= token;

            LOG_OUTPUT(L"A grouped view applies a source change incrementally too.");
            auto grouped = ref new CollectionViewSource();
            auto groupedSource = MakeShapingSource();
            grouped->Source = groupedSource;
            grouped->GroupDescriptions->Append(ref new PropertyGroupDescription(L"Int32Property"));
            auto groupedView = grouped->View;
            auto groupedCounts = std::make_shared<VectorChangeCounts>();
            auto groupedToken = CountVectorChanges(groupedView, groupedCounts);
            groupedSource->Append(MakeShapingItem(L"e", 2));
            VERIFY_ARE_STRINGS_EQUAL(L"badec", ShapingNamesOf(groupedView)->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"+3", groupedCounts->log.c_str());
            groupedView->VectorChanged -= groupedToken;
        });
    }

    namespace
    {
        // "key:items" per group, space separated; a group above the bottom level lists its subgroups in braces.
        std::wstring DescribeGroups(::Windows::Foundation::Collections::IObservableVector<Object^>^ groups)
        {
            std::wstring result;
            for (unsigned int i = 0; i < groups->Size; i++)
            {
                auto entry = groups->GetAt(i);
                auto viewGroup = dynamic_cast<ICollectionViewGroup^>(entry);
                auto group = viewGroup ? viewGroup->Group : entry;
                auto provider = safe_cast<ICustomPropertyProvider^>(group);
                auto key = provider->GetCustomProperty(L"Key")->GetValue(group);
                auto items = safe_cast<ICollectionViewGroup^>(group)->GroupItems;

                result += (i > 0) ? L" " : L"";
                result += key ? key->ToString()->Data() : L"null";
                result += L":";
                if (items->Size > 0 && dynamic_cast<ICollectionViewGroup^>(items->GetAt(0)))
                {
                    result += L"{" + DescribeGroups(items) + L"}";
                }
                else
                {
                    result += ShapingNamesOf(items)->Data();
                }
            }
            return result;
        }

        // A group's name (WPF: CollectionViewGroup.Name), as the custom property the group answers.
        Object^ GroupNameOf(Object^ group)
        {
            return safe_cast<ICustomPropertyProvider^>(group)->GetCustomProperty(L"Name")->GetValue(group);
        }
    }

    void BindingIntegrationTests::CollectionViewSourceGroupedIncrementalUpdates()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto source = ref new Platform::Collections::Vector<Object^>();
            source->Append(MakeShapingItem(L"b", 1));
            source->Append(MakeShapingItem(L"f", 2));
            source->Append(MakeShapingItem(L"a", 1));
            source->Append(MakeShapingItem(L"d", 0));

            auto cvs = ref new CollectionViewSource();
            cvs->Source = source;
            cvs->SortDescriptions->Append(ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Ascending));
            cvs->GroupDescriptions->Append(ref new PropertyGroupDescription(L"Int32Property"));
            auto view = cvs->View;
            auto groups = view->CollectionGroups;
            VERIFY_ARE_STRINGS_EQUAL(L"abdf", ShapingNamesOf(view)->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"1:ab 0:d 2:f", DescribeGroups(groups).c_str());

            auto firstGroupItems = safe_cast<ICollectionViewGroup^>(groups->GetAt(0))->GroupItems;
            auto counts = std::make_shared<VectorChangeCounts>();
            auto groupCounts = std::make_shared<VectorChangeCounts>();
            auto itemCounts = std::make_shared<VectorChangeCounts>();
            auto token = CountVectorChanges(view, counts);
            auto groupsToken = CountVectorChanges(groups, groupCounts);
            auto itemsToken = CountVectorChanges(firstGroupItems, itemCounts);
            auto step = [&](const wchar_t* expectedNames, const wchar_t* expectedGroups, const wchar_t* expectedLog, const wchar_t* expectedGroupLog, const wchar_t* expectedItemLog)
            {
                VERIFY_ARE_STRINGS_EQUAL(expectedNames, ShapingNamesOf(view)->Data());
                VERIFY_ARE_STRINGS_EQUAL(expectedGroups, DescribeGroups(groups).c_str());
                VERIFY_ARE_STRINGS_EQUAL(expectedLog, counts->log.c_str());
                VERIFY_ARE_STRINGS_EQUAL(expectedGroupLog, groupCounts->log.c_str());
                VERIFY_ARE_STRINGS_EQUAL(expectedItemLog, itemCounts->log.c_str());
                counts->log.clear();
                groupCounts->log.clear();
                itemCounts->log.clear();
            };

            LOG_OUTPUT(L"An added item joins its group at its sorted position.");
            source->Append(MakeShapingItem(L"c", 1));
            step(L"abcdf", L"1:abc 0:d 2:f", L"+2", L"", L"+2");

            LOG_OUTPUT(L"An item with a new group name starts a group, placed before the first group whose first item sorts after it.");
            source->InsertAt(0, MakeShapingItem(L"e", 3));
            step(L"abcdef", L"1:abc 0:d 3:e 2:f", L"+4", L"+2", L"");

            LOG_OUTPUT(L"Removing the last item of a group removes the group.");
            source->RemoveAt(4); // d
            step(L"abcef", L"1:abc 3:e 2:f", L"-3", L"-1", L"");

            LOG_OUTPUT(L"A replaced item that changes group leaves one and joins the other.");
            source->SetAt(1, MakeShapingItem(L"g", 2)); // b1 -> g2
            step(L"acefg", L"1:ac 3:e 2:fg", L"-1+4", L"", L"-1");

            LOG_OUTPUT(L"A replaced item that stays in place is an ItemChanged.");
            source->SetAt(4, MakeShapingItem(L"c", 1));
            step(L"acefg", L"1:ac 3:e 2:fg", L"~1", L"", L"~1");

            LOG_OUTPUT(L"The view, its groups and the incremental result survive a full recompute unchanged.");
            VERIFY_IS_TRUE(cvs->View == view);
            VERIFY_IS_TRUE(view->CollectionGroups == groups);
            cvs->Refresh();
            VERIFY_ARE_STRINGS_EQUAL(L"acefg", ShapingNamesOf(view)->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"1:ac 3:e 2:fg", DescribeGroups(groups).c_str());

            view->VectorChanged -= token;
            groups->VectorChanged -= groupsToken;
            firstGroupItems->VectorChanged -= itemsToken;
        });
    }

    void BindingIntegrationTests::CollectionViewSourceMultiLevelGroups()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto makeItem = [](Platform::String^ name, int32 group, int16 subgroup)
            {
                auto item = MakeShapingItem(name, group);
                item->Int16Property = subgroup;
                return item;
            };

            auto source = ref new Platform::Collections::Vector<Object^>();
            source->Append(makeItem(L"a", 1, 0));
            source->Append(makeItem(L"b", 1, 1));
            source->Append(makeItem(L"c", 2, 0));
            source->Append(makeItem(L"d", 1, 0));
            source->Append(makeItem(L"e", 2, 1));

            auto cvs = ref new CollectionViewSource();
            cvs->Source = source;
            cvs->GroupDescriptions->Append(ref new PropertyGroupDescription(L"Int32Property"));
            cvs->GroupDescriptions->Append(ref new PropertyGroupDescription(L"Int16Property"));
            auto view = cvs->View;
            auto groups = view->CollectionGroups;

            LOG_OUTPUT(L"The view's items are the leaves in group order; each top-level group's GroupItems are its leaves.");
            VERIFY_ARE_STRINGS_EQUAL(L"adbce", ShapingNamesOf(view)->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"1:{0:ad 1:b} 2:{0:c 1:e}", DescribeGroups(groups).c_str());
            auto first = safe_cast<ICollectionViewGroup^>(groups->GetAt(0));
            VERIFY_ARE_STRINGS_EQUAL(L"adb", ShapingNamesOf(first->GroupItems)->Data());

            LOG_OUTPUT(L"The group object is a CollectionViewGroup: Items are its subgroups, ItemCount its leaves.");
            auto group = first->Group;
            auto provider = safe_cast<ICustomPropertyProvider^>(group);
            VERIFY_ARE_EQUAL(3, safe_cast<int32>(provider->GetCustomProperty(L"ItemCount")->GetValue(group)));
            VERIFY_IS_FALSE(safe_cast<bool>(provider->GetCustomProperty(L"IsBottomLevel")->GetValue(group)));
            auto subgroups = safe_cast<ICollectionViewGroup^>(group)->GroupItems;
            VERIFY_ARE_EQUAL(2u, subgroups->Size);
            auto subgroup = subgroups->GetAt(0);
            VERIFY_IS_TRUE(safe_cast<bool>(safe_cast<ICustomPropertyProvider^>(subgroup)->GetCustomProperty(L"IsBottomLevel")->GetValue(subgroup)));
            VERIFY_IS_TRUE(safe_cast<ICollectionViewGroup^>(subgroup)->Group == subgroup);

            auto counts = std::make_shared<VectorChangeCounts>();
            auto groupCounts = std::make_shared<VectorChangeCounts>();
            auto subgroupCounts = std::make_shared<VectorChangeCounts>();
            auto token = CountVectorChanges(view, counts);
            auto groupsToken = CountVectorChanges(groups, groupCounts);
            auto secondSubgroups = safe_cast<ICollectionViewGroup^>(safe_cast<ICollectionViewGroup^>(groups->GetAt(1))->Group)->GroupItems;
            auto subgroupsToken = CountVectorChanges(secondSubgroups, subgroupCounts);
            auto step = [&](const wchar_t* expectedNames, const wchar_t* expectedGroups, const wchar_t* expectedLog, const wchar_t* expectedGroupLog, const wchar_t* expectedSubgroupLog)
            {
                VERIFY_ARE_STRINGS_EQUAL(expectedNames, ShapingNamesOf(view)->Data());
                VERIFY_ARE_STRINGS_EQUAL(expectedGroups, DescribeGroups(groups).c_str());
                VERIFY_ARE_STRINGS_EQUAL(expectedLog, counts->log.c_str());
                VERIFY_ARE_STRINGS_EQUAL(expectedGroupLog, groupCounts->log.c_str());
                VERIFY_ARE_STRINGS_EQUAL(expectedSubgroupLog, subgroupCounts->log.c_str());
                counts->log.clear();
                groupCounts->log.clear();
                subgroupCounts->log.clear();
            };

            LOG_OUTPUT(L"An added item joins its bottom-level group.");
            source->Append(makeItem(L"f", 1, 1));
            step(L"adbfce", L"1:{0:ad 1:bf} 2:{0:c 1:e}", L"+3", L"", L"");

            LOG_OUTPUT(L"A new subgroup is inserted under its existing parent.");
            source->Append(makeItem(L"g", 2, 2));
            step(L"adbfceg", L"1:{0:ad 1:bf} 2:{0:c 1:e 2:g}", L"+6", L"", L"+2");

            LOG_OUTPUT(L"Removing the last item of a subgroup removes only that subgroup.");
            source->RemoveAt(2); // c
            step(L"adbfeg", L"1:{0:ad 1:bf} 2:{1:e 2:g}", L"-4", L"", L"-0");

            LOG_OUTPUT(L"An item with a new top-level name starts a branch of new groups.");
            source->Append(makeItem(L"h", 3, 0));
            step(L"adbfegh", L"1:{0:ad 1:bf} 2:{1:e 2:g} 3:{0:h}", L"+6", L"+2", L"");

            LOG_OUTPUT(L"The incremental result matches a full recompute.");
            cvs->Refresh();
            VERIFY_ARE_STRINGS_EQUAL(L"adbfegh", ShapingNamesOf(view)->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"1:{0:ad 1:bf} 2:{1:e 2:g} 3:{0:h}", DescribeGroups(view->CollectionGroups).c_str());

            view->VectorChanged -= token;
            groups->VectorChanged -= groupsToken;
            secondSubgroups->VectorChanged -= subgroupsToken;
        });
    }

    void BindingIntegrationTests::CollectionViewSourceGroupSort()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto source = MakeShapingSource(); // b1 d2 a1 c0
            auto description = ref new PropertyGroupDescription(L"Int32Property");
            VERIFY_ARE_EQUAL(0u, description->SortDescriptions->Size);
            VERIFY_IS_NULL(description->CustomSort);

            auto cvs = ref new CollectionViewSource();
            cvs->Source = source;
            cvs->GroupDescriptions->Append(description);
            auto view = cvs->View;
            auto groups = view->CollectionGroups;
            VERIFY_ARE_STRINGS_EQUAL(L"1:ba 2:d 0:c", DescribeGroups(groups).c_str());

            LOG_OUTPUT(L"Group SortDescriptions order the groups by a group property, in the same view.");
            description->SortDescriptions->Append(ref new SortDescription(L"Name", CollectionViewSortDirection::Ascending));
            VERIFY_IS_TRUE(cvs->View == view);
            VERIFY_ARE_STRINGS_EQUAL(L"0:c 1:ba 2:d", DescribeGroups(groups).c_str());
            VERIFY_ARE_STRINGS_EQUAL(L"cbad", ShapingNamesOf(view)->Data());

            description->SortDescriptions->Clear();
            description->SortDescriptions->Append(ref new SortDescription(L"Key", CollectionViewSortDirection::Descending));
            VERIFY_ARE_STRINGS_EQUAL(L"2:d 1:ba 0:c", DescribeGroups(groups).c_str());

            LOG_OUTPUT(L"A new group is inserted at its place in the group order.");
            auto groupCounts = std::make_shared<VectorChangeCounts>();
            auto groupsToken = CountVectorChanges(groups, groupCounts);
            source->Append(MakeShapingItem(L"e", 3));
            VERIFY_ARE_STRINGS_EQUAL(L"3:e 2:d 1:ba 0:c", DescribeGroups(groups).c_str());
            VERIFY_ARE_STRINGS_EQUAL(L"+0", groupCounts->log.c_str());
            groups->VectorChanged -= groupsToken;

            LOG_OUTPUT(L"A group CustomSort compares groups (as WPF's does), here by name, and replaces the group SortDescriptions.");
            description->CustomSort = ref new CollectionViewComparer([](Object^ x, Object^ y)
            {
                return safe_cast<int32>(GroupNameOf(x)) - safe_cast<int32>(GroupNameOf(y));
            });
            VERIFY_ARE_EQUAL(0u, description->SortDescriptions->Size);
            VERIFY_ARE_STRINGS_EQUAL(L"0:c 1:ba 2:d 3:e", DescribeGroups(groups).c_str());

            LOG_OUTPUT(L"Adding a group SortDescription drops the CustomSort.");
            description->SortDescriptions->Append(ref new SortDescription(L"ItemCount", CollectionViewSortDirection::Descending));
            VERIFY_IS_NULL(description->CustomSort);
            VERIFY_ARE_STRINGS_EQUAL(L"1:ba", DescribeGroups(groups).substr(0, 4).c_str());
        });
    }

    void BindingIntegrationTests::CollectionViewSourceGroupOrderFollowsSortAndClear()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto makeItem = [](Platform::String^ name, Platform::String^ team)
            {
                auto item = MakeShapingItem(name, 0);
                item->ObjectProperty = team;
                return item;
            };

            auto source = ref new Platform::Collections::Vector<Object^>();
            source->Append(makeItem(L"d", L"A"));
            source->Append(makeItem(L"b", L"B"));
            source->Append(makeItem(L"e", L"A"));
            source->Append(makeItem(L"a", L"B"));
            source->Append(makeItem(L"z", L"C"));

            // Three groups so the unsorted, ascending and descending group orders all differ.
            auto cvs = ref new CollectionViewSource();
            cvs->Source = source;
            cvs->GroupDescriptions->Append(ref new PropertyGroupDescription(L"ObjectProperty"));
            auto view = cvs->View;
            auto shaping = safe_cast<ICollectionViewShaping^>(view);

            LOG_OUTPUT(L"Unsorted: groups in first-appearance order of the source.");
            VERIFY_ARE_STRINGS_EQUAL(L"A:de B:ba C:z", DescribeGroups(view->CollectionGroups).c_str());

            LOG_OUTPUT(L"Ascending: groups in first-appearance order of the sorted items, items sorted within each group.");
            cvs->SortDescriptions->Append(ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Ascending));
            VERIFY_IS_TRUE(cvs->View == view);
            VERIFY_ARE_STRINGS_EQUAL(L"B:ab A:de C:z", DescribeGroups(view->CollectionGroups).c_str());

            LOG_OUTPUT(L"Descending: the groups follow the reversed items.");
            cvs->SortDescriptions->Clear();
            cvs->SortDescriptions->Append(ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Descending));
            VERIFY_IS_TRUE(cvs->View == view);
            VERIFY_ARE_STRINGS_EQUAL(L"C:z A:ed B:ba", DescribeGroups(view->CollectionGroups).c_str());

            LOG_OUTPUT(L"Clearing the CollectionViewSource's sort returns the groups and their items to source order.");
            cvs->SortDescriptions->Clear();
            VERIFY_ARE_EQUAL(0u, shaping->SortDescriptions->Size);
            VERIFY_ARE_STRINGS_EQUAL(L"A:de B:ba C:z", DescribeGroups(view->CollectionGroups).c_str());

            LOG_OUTPUT(L"The same through the view's own SortDescriptions.");
            shaping->SortDescriptions->Append(ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Ascending));
            VERIFY_ARE_STRINGS_EQUAL(L"B:ab A:de C:z", DescribeGroups(view->CollectionGroups).c_str());

            shaping->SortDescriptions->Clear();
            shaping->SortDescriptions->Append(ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Descending));
            VERIFY_ARE_STRINGS_EQUAL(L"C:z A:ed B:ba", DescribeGroups(view->CollectionGroups).c_str());

            shaping->SortDescriptions->Clear();
            VERIFY_ARE_STRINGS_EQUAL(L"A:de B:ba C:z", DescribeGroups(view->CollectionGroups).c_str());
        });
    }

    void BindingIntegrationTests::CollectionViewSourceGroupItemCountOrderIncremental()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            // Adds an item with a new group name and returns the groups, which must be those a Refresh produces.
            auto addNewGroup = [](std::initializer_list<SortDescription^> groupSorts, int32 newGroup)
            {
                auto source = MakeShapingSource(); // b1 d2 a1 c0
                auto description = ref new PropertyGroupDescription(L"Int32Property");
                for (auto sort : groupSorts)
                {
                    description->SortDescriptions->Append(sort);
                }
                auto cvs = ref new CollectionViewSource();
                cvs->Source = source;
                cvs->GroupDescriptions->Append(description);
                auto view = cvs->View;
                auto groups = view->CollectionGroups;

                auto counts = std::make_shared<VectorChangeCounts>();
                auto groupCounts = std::make_shared<VectorChangeCounts>();
                auto token = CountVectorChanges(view, counts);
                auto groupsToken = CountVectorChanges(groups, groupCounts);
                source->Append(MakeShapingItem(L"e", newGroup));
                view->VectorChanged -= token;
                groups->VectorChanged -= groupsToken;
                const std::wstring incremental = DescribeGroups(groups);

                LOG_OUTPUT(L"The new group is placed with its item counted: one insertion and no Reset.");
                VERIFY_ARE_EQUAL(0, counts->resets);
                VERIFY_ARE_EQUAL(0, groupCounts->resets);
                VERIFY_ARE_EQUAL(1, groupCounts->inserted);

                LOG_OUTPUT(L"A Refresh gives the same group order, ties included.");
                cvs->Refresh();
                VERIFY_ARE_STRINGS_EQUAL(DescribeGroups(view->CollectionGroups).c_str(), incremental.c_str());
                return incremental;
            };

            LOG_OUTPUT(L"ItemCount ascending, where the new group ties two others.");
            addNewGroup({ ref new SortDescription(L"ItemCount", CollectionViewSortDirection::Ascending) }, 3);

            LOG_OUTPUT(L"ItemCount descending then Name ascending: placed while empty, the new group would go last and need a Reset.");
            VERIFY_ARE_STRINGS_EQUAL(L"1:ba -1:e 0:c 2:d", addNewGroup({
                ref new SortDescription(L"ItemCount", CollectionViewSortDirection::Descending),
                ref new SortDescription(L"Name", CollectionViewSortDirection::Ascending) }, -1).c_str());
        });
    }

    namespace
    {
        // What a group CustomSort was given: "[x,y]" a call, each group as Name(ItemCount).
        struct GroupComparisons
        {
            std::wstring log;
            bool areGroups = true;
            bool areCountsConsistent = true;
            bool sawBottomLevel = false;
            bool sawUpperLevel = false;
        };

        // Orders groups by ItemCount, larger first, then by name, larger first.
        CollectionViewComparer^ MakeCountingGroupComparer(std::shared_ptr<GroupComparisons> comparisons)
        {
            return ref new CollectionViewComparer([comparisons](Object^ x, Object^ y)
            {
                auto left = dynamic_cast<ICollectionViewGroup2^>(x);
                auto right = dynamic_cast<ICollectionViewGroup2^>(y);
                if (!left || !right)
                {
                    comparisons->areGroups = false;
                    return 0;
                }

                auto describe = [&comparisons](ICollectionViewGroup2^ group, std::wstring* pName)
                {
                    auto count = safe_cast<int32>(safe_cast<ICustomPropertyProvider^>(group)->GetCustomProperty(L"ItemCount")->GetValue(group));
                    comparisons->areCountsConsistent = comparisons->areCountsConsistent && (count == group->ItemCount);
                    comparisons->sawBottomLevel = comparisons->sawBottomLevel || group->IsBottomLevel;
                    comparisons->sawUpperLevel = comparisons->sawUpperLevel || !group->IsBottomLevel;
                    *pName = GroupNameOf(group)->ToString()->Data();
                    return *pName + L"(" + std::to_wstring(group->ItemCount) + L")";
                };
                std::wstring leftName;
                std::wstring rightName;
                comparisons->log += L"[" + describe(left, &leftName) + L"," + describe(right, &rightName) + L"]";

                const int result = right->ItemCount - left->ItemCount;
                return (result != 0) ? result : rightName.compare(leftName);
            });
        }
    }

    void BindingIntegrationTests::CollectionViewSourceGroupCustomSortGetsGroups()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            {
                auto comparisons = std::make_shared<GroupComparisons>();
                auto description = ref new PropertyGroupDescription(L"Int32Property");
                description->CustomSort = MakeCountingGroupComparer(comparisons);
                auto source = MakeShapingSource(); // b1 d2 a1 c0
                auto cvs = ref new CollectionViewSource();
                cvs->Source = source;
                cvs->GroupDescriptions->Append(description);
                auto view = cvs->View;
                auto groups = view->CollectionGroups;

                LOG_OUTPUT(L"Loading compares a new group, with ItemCount 0, with the groups before it, with their current ItemCount.");
                comparisons->log.clear();
                cvs->Refresh();
                VERIFY_ARE_STRINGS_EQUAL(L"[2(0),1(1)][0(0),1(2)][0(0),2(1)]", comparisons->log.c_str());
                VERIFY_ARE_STRINGS_EQUAL(L"1:ba 2:d 0:c", DescribeGroups(groups).c_str());

                LOG_OUTPUT(L"An added item's new group is also compared with ItemCount 0 (with 1 it would tie group 2 and go before it).");
                comparisons->log.clear();
                source->Append(MakeShapingItem(L"e", 3));
                VERIFY_ARE_STRINGS_EQUAL(L"[3(0),1(2)][3(0),2(1)][3(0),0(1)]", comparisons->log.c_str());
                VERIFY_ARE_STRINGS_EQUAL(L"1:ba 2:d 0:c 3:e", DescribeGroups(groups).c_str());

                LOG_OUTPUT(L"As in WPF, a group is placed once: items that make it the largest do not move it.");
                comparisons->log.clear();
                source->Append(MakeShapingItem(L"f", 3));
                source->Append(MakeShapingItem(L"g", 3));
                VERIFY_ARE_STRINGS_EQUAL(L"", comparisons->log.c_str());
                VERIFY_ARE_STRINGS_EQUAL(L"1:ba 2:d 0:c 3:efg", DescribeGroups(groups).c_str());

                LOG_OUTPUT(L"A recompute places the groups again as they are created.");
                comparisons->log.clear();
                cvs->Refresh();
                VERIFY_ARE_STRINGS_EQUAL(L"[2(0),1(1)][0(0),1(2)][0(0),2(1)][3(0),1(2)][3(0),2(1)][3(0),0(1)]", comparisons->log.c_str());
                VERIFY_ARE_STRINGS_EQUAL(L"1:ba 2:d 0:c 3:efg", DescribeGroups(view->CollectionGroups).c_str());

                LOG_OUTPUT(L"The comparer gets the groups: each answers ICollectionViewGroup2, whose ItemCount is the ItemCount custom property.");
                VERIFY_IS_TRUE(comparisons->areGroups);
                VERIFY_IS_TRUE(comparisons->areCountsConsistent);
                VERIFY_IS_TRUE(comparisons->sawBottomLevel);
                VERIFY_IS_FALSE(comparisons->sawUpperLevel);
            }

            {
                auto makeItem = [](Platform::String^ name, int32 group, int16 subgroup)
                {
                    auto item = MakeShapingItem(name, group);
                    item->Int16Property = subgroup;
                    return item;
                };

                auto topComparisons = std::make_shared<GroupComparisons>();
                auto bottomComparisons = std::make_shared<GroupComparisons>();
                auto top = ref new PropertyGroupDescription(L"Int32Property");
                top->CustomSort = MakeCountingGroupComparer(topComparisons);
                auto bottom = ref new PropertyGroupDescription(L"Int16Property");
                bottom->CustomSort = MakeCountingGroupComparer(bottomComparisons);
                auto source = ref new Platform::Collections::Vector<Object^>();
                source->Append(makeItem(L"a", 1, 0));
                source->Append(makeItem(L"b", 1, 1));
                source->Append(makeItem(L"d", 1, 1));
                auto cvs = ref new CollectionViewSource();
                cvs->Source = source;
                cvs->GroupDescriptions->Append(top);
                cvs->GroupDescriptions->Append(bottom);
                auto view = cvs->View;
                auto groups = view->CollectionGroups;
                auto clearLogs = [&]()
                {
                    topComparisons->log.clear();
                    bottomComparisons->log.clear();
                };

                LOG_OUTPUT(L"With two GroupDescriptions, loading compares a new subgroup with ItemCount 0 (with 1 it would go first).");
                clearLogs();
                cvs->Refresh();
                VERIFY_ARE_STRINGS_EQUAL(L"", topComparisons->log.c_str());
                VERIFY_ARE_STRINGS_EQUAL(L"[1(0),0(1)]", bottomComparisons->log.c_str());
                VERIFY_ARE_STRINGS_EQUAL(L"1:{0:a 1:bd}", DescribeGroups(groups).c_str());

                LOG_OUTPUT(L"An added item's new top-level group is compared with ItemCount 0 and placed before its subgroup is built.");
                clearLogs();
                source->Append(makeItem(L"e", 2, 5));
                VERIFY_ARE_STRINGS_EQUAL(L"[2(0),1(3)]", topComparisons->log.c_str());
                VERIFY_ARE_STRINGS_EQUAL(L"", bottomComparisons->log.c_str());
                clearLogs();
                source->Append(makeItem(L"f", 3, 0));
                VERIFY_ARE_STRINGS_EQUAL(L"[3(0),1(3)][3(0),2(1)]", topComparisons->log.c_str());
                VERIFY_ARE_STRINGS_EQUAL(L"1:{0:a 1:bd} 2:{5:e} 3:{0:f}", DescribeGroups(groups).c_str());

                LOG_OUTPUT(L"An added item's new subgroup under an existing group is compared with ItemCount 0.");
                clearLogs();
                source->Append(makeItem(L"g", 1, 2));
                VERIFY_ARE_STRINGS_EQUAL(L"", topComparisons->log.c_str());
                VERIFY_ARE_STRINGS_EQUAL(L"[2(0),0(1)][2(0),1(2)]", bottomComparisons->log.c_str());
                VERIFY_ARE_STRINGS_EQUAL(L"1:{0:a 1:bd 2:g} 2:{5:e} 3:{0:f}", DescribeGroups(groups).c_str());

                LOG_OUTPUT(L"IsBottomLevel is false for the upper level's groups and true for the bottom level's.");
                VERIFY_IS_TRUE(topComparisons->areGroups && bottomComparisons->areGroups);
                VERIFY_IS_TRUE(topComparisons->areCountsConsistent && bottomComparisons->areCountsConsistent);
                VERIFY_IS_TRUE(topComparisons->sawUpperLevel);
                VERIFY_IS_FALSE(topComparisons->sawBottomLevel);
                VERIFY_IS_TRUE(bottomComparisons->sawBottomLevel);
                VERIFY_IS_FALSE(bottomComparisons->sawUpperLevel);
            }
        });
    }

    void BindingIntegrationTests::CollectionViewSourceGroupOrderSortsExplicitGroups()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto source = MakeShapingSource(); // b1 d2 a1 c0
            auto description = ref new PropertyGroupDescription(L"Int32Property");
            description->GroupNames->Append(9);
            description->GroupNames->Append(2);
            description->GroupNames->Append(8);
            auto cvs = ref new CollectionViewSource();
            cvs->Source = source;
            cvs->GroupDescriptions->Append(description);
            auto view = cvs->View;
            auto groups = view->CollectionGroups;

            LOG_OUTPUT(L"Without a group order, the GroupNames groups come first, in GroupNames order.");
            VERIFY_ARE_STRINGS_EQUAL(L"9: 2:d 8: 1:ba 0:c", DescribeGroups(groups).c_str());

            LOG_OUTPUT(L"Group SortDescriptions order the GroupNames groups with the others.");
            description->SortDescriptions->Append(ref new SortDescription(L"Name", CollectionViewSortDirection::Ascending));
            VERIFY_ARE_STRINGS_EQUAL(L"0:c 1:ba 2:d 8: 9:", DescribeGroups(groups).c_str());

            LOG_OUTPUT(L"A new group is placed among them.");
            source->Append(MakeShapingItem(L"e", 5));
            VERIFY_ARE_STRINGS_EQUAL(L"0:c 1:ba 2:d 5:e 8: 9:", DescribeGroups(groups).c_str());

            LOG_OUTPUT(L"Ties keep GroupNames order, before the other groups they tie: ItemCount descending.");
            description->SortDescriptions->Clear();
            description->SortDescriptions->Append(ref new SortDescription(L"ItemCount", CollectionViewSortDirection::Descending));
            VERIFY_ARE_STRINGS_EQUAL(L"1:ba 2:d 0:c 5:e 9: 8:", DescribeGroups(groups).c_str());

            LOG_OUTPUT(L"A group CustomSort places the GroupNames groups as they are created, and the others among them.");
            description->CustomSort = ref new CollectionViewComparer([](Object^ x, Object^ y)
            {
                return safe_cast<int32>(GroupNameOf(y)) - safe_cast<int32>(GroupNameOf(x));
            });
            VERIFY_ARE_STRINGS_EQUAL(L"9: 8: 5:e 2:d 1:ba 0:c", DescribeGroups(groups).c_str());
        });
    }

    void BindingIntegrationTests::CollectionViewSourceUpperGroupCountsWhileLoading()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto makeItem = [](Platform::String^ name, int32 group, int16 subgroup)
            {
                auto item = MakeShapingItem(name, group);
                item->Int16Property = subgroup;
                return item;
            };

            auto comparisons = std::make_shared<GroupComparisons>();
            auto top = ref new PropertyGroupDescription(L"Int32Property");
            top->CustomSort = MakeCountingGroupComparer(comparisons);
            auto source = ref new Platform::Collections::Vector<Object^>();
            source->Append(makeItem(L"a", 1, 0));
            source->Append(makeItem(L"b", 1, 1));
            source->Append(makeItem(L"c", 2, 0));
            source->Append(makeItem(L"d", 2, 0));
            source->Append(makeItem(L"e", 2, 1));
            auto cvs = ref new CollectionViewSource();
            cvs->Source = source;
            cvs->GroupDescriptions->Append(top);
            cvs->GroupDescriptions->Append(ref new PropertyGroupDescription(L"Int16Property"));
            auto view = cvs->View;

            LOG_OUTPUT(L"Loading compares a new upper-level group with the groups before it, each counting the items it holds so far.");
            comparisons->log.clear();
            cvs->Refresh();
            VERIFY_ARE_STRINGS_EQUAL(L"[2(0),1(2)]", comparisons->log.c_str());
            VERIFY_IS_TRUE(comparisons->areCountsConsistent);
            VERIFY_IS_TRUE(comparisons->sawUpperLevel);

            LOG_OUTPUT(L"So the larger group 1 goes first (with 0 the tie would put group 2 first).");
            VERIFY_ARE_STRINGS_EQUAL(L"1:{0:a 1:b} 2:{0:cd 1:e}", DescribeGroups(view->CollectionGroups).c_str());
        });
    }

    void BindingIntegrationTests::CollectionViewSourceGroupItemCountOrderMovesGroup()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto source = MakeShapingSource(); // b1 d2 a1 c0
            auto description = ref new PropertyGroupDescription(L"Int32Property");
            description->SortDescriptions->Append(ref new SortDescription(L"ItemCount", CollectionViewSortDirection::Descending));
            description->SortDescriptions->Append(ref new SortDescription(L"Name", CollectionViewSortDirection::Ascending));
            auto cvs = ref new CollectionViewSource();
            cvs->Source = source;
            cvs->GroupDescriptions->Append(description);
            auto view = cvs->View;
            auto groups = view->CollectionGroups;
            VERIFY_ARE_STRINGS_EQUAL(L"1:ba 0:c 2:d", DescribeGroups(groups).c_str());
            VERIFY_IS_TRUE(view->MoveCurrentTo(source->GetAt(3))); // c
            VERIFY_ARE_EQUAL(2, view->CurrentPosition);

            LOG_OUTPUT(L"An item that grows group 2 past group 0 moves group 0 after it: one removal and one insertion, no Reset.");
            auto counts = std::make_shared<VectorChangeCounts>();
            auto groupCounts = std::make_shared<VectorChangeCounts>();
            auto token = CountVectorChanges(view, counts);
            auto groupsToken = CountVectorChanges(groups, groupCounts);
            source->Append(MakeShapingItem(L"e", 2));
            view->VectorChanged -= token;
            groups->VectorChanged -= groupsToken;
            VERIFY_ARE_STRINGS_EQUAL(L"1:ba 2:de 0:c", DescribeGroups(groups).c_str());
            VERIFY_ARE_STRINGS_EQUAL(L"-1+2", groupCounts->log.c_str());
            VERIFY_ARE_STRINGS_EQUAL(L"+4-2+4", counts->log.c_str());
            VERIFY_ARE_STRINGS_EQUAL(L"badec", ShapingNamesOf(view)->Data());

            LOG_OUTPUT(L"The current item moved with its group.");
            VERIFY_ARE_STRINGS_EQUAL(L"c", safe_cast<InpcDataSource^>(view->CurrentItem)->StringProperty->Data());
            VERIFY_ARE_EQUAL(4, view->CurrentPosition);

            LOG_OUTPUT(L"A Refresh gives the same groups.");
            const std::wstring incremental = DescribeGroups(groups);
            cvs->Refresh();
            VERIFY_ARE_STRINGS_EQUAL(incremental.c_str(), DescribeGroups(view->CollectionGroups).c_str());
        });
    }

    void BindingIntegrationTests::CollectionViewSourceFirstItemCurrency()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto source = ref new Platform::Collections::Vector<Object^>();
            source->Append(MakeShapingItem(L"a", 1));
            auto cvs = ref new CollectionViewSource();
            cvs->Source = source;
            cvs->SortDescriptions->Append(ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Ascending));
            auto view = cvs->View;
            VERIFY_IS_FALSE(view->MoveCurrentToNext());
            source->RemoveAt(0);

            LOG_OUTPUT(L"Precondition: the empty view's currency is after the last item.");
            VERIFY_IS_TRUE(view->IsCurrentAfterLast);
            VERIFY_IS_FALSE(view->IsCurrentBeforeFirst);

            auto log = std::make_shared<std::wstring>();
            auto propertyToken = safe_cast<INotifyPropertyChanged^>(view)->PropertyChanged += ref new PropertyChangedEventHandler(
                [log](Object^, PropertyChangedEventArgs^ args)
                {
                    *log += L"[" + std::wstring(args->PropertyName->Data()) + L"]";
                });
            auto changingToken = view->CurrentChanging += ref new CurrentChangingEventHandler([log](Object^, CurrentChangingEventArgs^) { *log += L"[CurrentChanging]"; });
            auto changedToken = view->CurrentChanged += ref new EventHandler<Object^>([log](Object^, Object^) { *log += L"[CurrentChanged]"; });

            LOG_OUTPUT(L"The first item added puts the currency before it; the currency properties are raised, CurrentChanged is not.");
            source->Append(MakeShapingItem(L"b", 1));
            VERIFY_IS_TRUE(view->IsCurrentBeforeFirst);
            VERIFY_IS_FALSE(view->IsCurrentAfterLast);
            VERIFY_ARE_EQUAL(-1, view->CurrentPosition);
            VERIFY_IS_NULL(view->CurrentItem);
            VERIFY_ARE_STRINGS_EQUAL(L"[IsCurrentAfterLast][IsCurrentBeforeFirst][CurrentPosition]", log->c_str());

            safe_cast<INotifyPropertyChanged^>(view)->PropertyChanged -= propertyToken;
            view->CurrentChanging -= changingToken;
            view->CurrentChanged -= changedToken;
        });
    }

    void BindingIntegrationTests::CollectionViewSourceFirstItemCurrencyWithNestedInsert()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto source = ref new Platform::Collections::Vector<Object^>();
            source->Append(MakeShapingItem(L"a", 1));
            auto cvs = ref new CollectionViewSource();
            cvs->Source = source;
            cvs->SortDescriptions->Append(ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Ascending));
            auto view = cvs->View;
            VERIFY_IS_FALSE(view->MoveCurrentToNext());
            source->RemoveAt(0);

            LOG_OUTPUT(L"Precondition: the empty view's currency is after the last item.");
            VERIFY_IS_TRUE(view->IsCurrentAfterLast);

            // The value each currency property had when it was last raised.
            auto raised = std::make_shared<std::map<std::wstring, std::wstring>>();
            auto propertyToken = safe_cast<INotifyPropertyChanged^>(view)->PropertyChanged += ref new PropertyChangedEventHandler(
                [raised, view](Object^, PropertyChangedEventArgs^ args)
                {
                    const std::wstring name(args->PropertyName->Data());
                    if (name == L"IsCurrentAfterLast")
                    {
                        (*raised)[name] = view->IsCurrentAfterLast ? L"true" : L"false";
                    }
                    else if (name == L"IsCurrentBeforeFirst")
                    {
                        (*raised)[name] = view->IsCurrentBeforeFirst ? L"true" : L"false";
                    }
                    else if (name == L"CurrentPosition")
                    {
                        (*raised)[name] = std::to_wstring(view->CurrentPosition);
                    }
                });
            auto isInserted = std::make_shared<bool>(false);
            auto vectorToken = view->VectorChanged += ref new ::Windows::Foundation::Collections::VectorChangedEventHandler<Object^>(
                [source, isInserted](::Windows::Foundation::Collections::IObservableVector<Object^>^, ::Windows::Foundation::Collections::IVectorChangedEventArgs^ args)
                {
                    if (!*isInserted && args->CollectionChange == ::Windows::Foundation::Collections::CollectionChange::ItemInserted)
                    {
                        *isInserted = true;
                        source->Append(MakeShapingItem(L"c", 1));
                    }
                });

            LOG_OUTPUT(L"A VectorChanged handler inserts a second item while the first item's insertion is raised.");
            source->Append(MakeShapingItem(L"b", 1));
            VERIFY_IS_TRUE(*isInserted);
            VERIFY_ARE_STRINGS_EQUAL(L"bc", ShapingNamesOf(view)->Data());
            VERIFY_IS_TRUE(view->IsCurrentBeforeFirst);
            VERIFY_IS_FALSE(view->IsCurrentAfterLast);
            VERIFY_ARE_EQUAL(-1, view->CurrentPosition);

            LOG_OUTPUT(L"The currency properties were raised, and their last notifications match the final currency.");
            VERIFY_ARE_EQUAL(3u, static_cast<unsigned>(raised->size()));
            VERIFY_ARE_STRINGS_EQUAL(L"false", (*raised)[L"IsCurrentAfterLast"].c_str());
            VERIFY_ARE_STRINGS_EQUAL(L"true", (*raised)[L"IsCurrentBeforeFirst"].c_str());
            VERIFY_ARE_STRINGS_EQUAL(L"-1", (*raised)[L"CurrentPosition"].c_str());

            safe_cast<INotifyPropertyChanged^>(view)->PropertyChanged -= propertyToken;
            view->VectorChanged -= vectorToken;
        });
    }

    void BindingIntegrationTests::CollectionViewSourceDeferRefreshPublishesViewOnce()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto cvs = ref new CollectionViewSource();
            int viewChanges = 0;
            auto callbackToken = cvs->RegisterPropertyChangedCallback(CollectionViewSource::ViewProperty,
                ref new DependencyPropertyChangedCallback([&viewChanges](DependencyObject^, DependencyProperty^) { viewChanges++; }));

            LOG_OUTPUT(L"Under a deferral, setting Source publishes no View; the close publishes it once, shaped.");
            auto deferral = cvs->DeferRefresh();
            cvs->Source = MakeShapingSource(); // b1 d2 a1 c0
            cvs->SortDescriptions->Append(ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Ascending));
            VERIFY_IS_NULL(cvs->View);
            VERIFY_ARE_EQUAL(0, viewChanges);
            delete deferral;
            VERIFY_ARE_EQUAL(1, viewChanges);
            auto view = cvs->View;
            VERIFY_IS_NOT_NULL(view);
            VERIFY_ARE_STRINGS_EQUAL(L"abcd", ShapingNamesOf(view)->Data());

            LOG_OUTPUT(L"A new Source under a deferral keeps the previous View, untouched, until the close replaces it once.");
            auto counts = std::make_shared<VectorChangeCounts>();
            auto token = CountVectorChanges(view, counts);
            deferral = cvs->DeferRefresh();
            auto second = MakeShapingSource();
            second->Append(MakeShapingItem(L"e", 3));
            cvs->Source = second;
            cvs->SortDescriptions->Clear();
            cvs->SortDescriptions->Append(ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Descending));
            VERIFY_IS_TRUE(cvs->View == view);
            VERIFY_ARE_EQUAL(1, viewChanges);
            delete deferral;
            VERIFY_ARE_EQUAL(2, viewChanges);
            VERIFY_IS_FALSE(cvs->View == view);
            VERIFY_IS_TRUE(safe_cast<ICollectionViewShaping^>(cvs->View)->SourceCollection == second);
            VERIFY_ARE_STRINGS_EQUAL(L"edcba", ShapingNamesOf(cvs->View)->Data());
            VERIFY_ARE_EQUAL(0, counts->Total());
            view->VectorChanged -= token;

            cvs->UnregisterPropertyChangedCallback(CollectionViewSource::ViewProperty, callbackToken);
        });
    }

    void BindingIntegrationTests::CollectionViewSourceCultureAndStringComparison()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            LOG_OUTPUT(L"Culture orders strings in that culture: Swedish sorts a-umlaut after z.");
            auto source = ref new Platform::Collections::Vector<Object^>();
            source->Append(MakeShapingItem(L"z", 0));
            source->Append(MakeShapingItem(L"\u00E4", 0));
            source->Append(MakeShapingItem(L"a", 0));

            auto cvs = ref new CollectionViewSource();
            VERIFY_IS_NULL(cvs->Culture);
            cvs->Culture = L"en-US";
            cvs->Source = source;
            cvs->SortDescriptions->Append(ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Ascending));
            auto view = cvs->View;
            VERIFY_ARE_STRINGS_EQUAL(L"a\u00E4z", ShapingNamesOf(view)->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"en-US", safe_cast<ICollectionViewShaping^>(view)->Culture->Data());

            cvs->Culture = L"sv-SE";
            VERIFY_IS_TRUE(cvs->View == view);
            VERIFY_ARE_STRINGS_EQUAL(L"az\u00E4", ShapingNamesOf(view)->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"sv-SE", safe_cast<ICollectionViewShaping^>(view)->Culture->Data());

            bool threw = false;
            try
            {
                cvs->Culture = L"not a culture";
            }
            catch (Platform::InvalidArgumentException^)
            {
                threw = true;
            }
            VERIFY_IS_TRUE(threw);
            VERIFY_ARE_STRINGS_EQUAL(L"sv-SE", cvs->Culture->Data());

            LOG_OUTPUT(L"StringComparison decides which string group names match; Ordinal unless set.");
            VERIFY_ARE_EQUAL(CollectionViewStringComparison::Ordinal, (ref new PropertyGroupDescription(L"StringProperty"))->StringComparison);

            auto names = ref new Platform::Collections::Vector<Object^>();
            names->Append(MakeShapingItem(L"a", 0));
            names->Append(MakeShapingItem(L"A", 0));
            names->Append(MakeShapingItem(L"b", 0));

            auto ordinal = ref new CollectionViewSource();
            ordinal->Source = names;
            ordinal->GroupDescriptions->Append(ref new PropertyGroupDescription(L"StringProperty"));
            VERIFY_ARE_STRINGS_EQUAL(L"a:a A:A b:b", DescribeGroups(ordinal->View->CollectionGroups).c_str());

            auto ignoreCase = ref new CollectionViewSource();
            ignoreCase->Source = names;
            auto description = ref new PropertyGroupDescription(L"StringProperty", nullptr, CollectionViewStringComparison::OrdinalIgnoreCase);
            VERIFY_ARE_EQUAL(CollectionViewStringComparison::OrdinalIgnoreCase, description->StringComparison);
            ignoreCase->GroupDescriptions->Append(description);
            VERIFY_ARE_STRINGS_EQUAL(L"a:aA b:b", DescribeGroups(ignoreCase->View->CollectionGroups).c_str());

            LOG_OUTPUT(L"An item added later joins the group whose name matches it.");
            names->Append(MakeShapingItem(L"B", 0));
            VERIFY_ARE_STRINGS_EQUAL(L"a:aA b:bB", DescribeGroups(ignoreCase->View->CollectionGroups).c_str());
        });
    }

    void BindingIntegrationTests::CollectionViewShapingSourceCollection()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto source = MakeShapingSource();
            auto cvs = ref new CollectionViewSource();
            cvs->Source = source;
            auto shaping = safe_cast<ICollectionViewShaping^>(cvs->View);
            VERIFY_IS_TRUE(shaping->SourceCollection == source);

            LOG_OUTPUT(L"Shaping does not change it.");
            cvs->SortDescriptions->Append(ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Ascending));
            cvs->GroupDescriptions->Append(ref new PropertyGroupDescription(L"Int32Property"));
            VERIFY_IS_TRUE(safe_cast<ICollectionViewShaping^>(cvs->View)->SourceCollection == source);

            LOG_OUTPUT(L"A new Source gives a view over it.");
            auto other = MakeShapingSource();
            cvs->Source = other;
            VERIFY_IS_TRUE(safe_cast<ICollectionViewShaping^>(cvs->View)->SourceCollection == other);
        });
    }

    void BindingIntegrationTests::CollectionViewSourceFilterEvent()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto source = MakeShapingSource(); // b1 d2 a1 c0
            auto cvs = ref new CollectionViewSource();
            cvs->Source = source;
            auto view = cvs->View;

            LOG_OUTPUT(L"A handler alone shapes the view: Accepted starts true and the handler decides.");
            int raised = 0;
            bool sawAcceptedByDefault = true;
            auto token = cvs->Filter += ref new FilterEventHandler([&](Object^ sender, FilterEventArgs^ e)
            {
                raised++;
                sawAcceptedByDefault = sawAcceptedByDefault && e->Accepted;
                e->Accepted = safe_cast<InpcDataSource^>(e->Item)->Int32Property == 1;
            });
            VERIFY_ARE_EQUAL(4, raised);
            VERIFY_IS_TRUE(sawAcceptedByDefault);
            VERIFY_IS_TRUE(cvs->View == view);
            VERIFY_ARE_STRINGS_EQUAL(L"ba", ShapingNamesOf(view)->Data());

            LOG_OUTPUT(L"View's Filter is the event's wrapper; a Filter set on the view replaces it until the CollectionViewSource copies its rules again.");
            auto shaping = safe_cast<ICollectionViewShaping^>(view);
            VERIFY_IS_NOT_NULL(shaping->Filter);
            shaping->Filter = ref new CollectionViewFilter([](Object^ item)
            {
                return safe_cast<InpcDataSource^>(item)->Int32Property == 2;
            });
            VERIFY_ARE_STRINGS_EQUAL(L"d", ShapingNamesOf(view)->Data());
            source->Append(MakeShapingItem(L"e", 1));
            VERIFY_ARE_STRINGS_EQUAL(L"d", ShapingNamesOf(view)->Data());
            cvs->SortDescriptions->Append(ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Ascending));
            VERIFY_ARE_STRINGS_EQUAL(L"abe", ShapingNamesOf(view)->Data());

            LOG_OUTPUT(L"Removing the last handler clears View's Filter.");
            cvs->Filter -= token;
            VERIFY_IS_NULL(shaping->Filter);
            VERIFY_ARE_STRINGS_EQUAL(L"abcde", ShapingNamesOf(view)->Data());
        });
    }

    void BindingIntegrationTests::CollectionViewSourceFilterEventDoesNotLeak()
    {
        TestCleanupWrapper cleanup;
        Platform::WeakReference cvsRef;
        Platform::WeakReference viewRef;
        Platform::WeakReference keptCvsRef;
        ::Windows::Foundation::Collections::IObservableVector<Object^>^ source = nullptr;
        ICollectionView^ keptView = nullptr;
        auto sender = std::make_shared<Platform::WeakReference>();
        auto raised = std::make_shared<int>(0);

        RunOnUIThread([&]()
        {
            auto cvs = ref new CollectionViewSource();
            cvs->Source = MakeShapingSource(); // b1 d2 a1 c0
            cvs->Filter += ref new FilterEventHandler([](Object^, FilterEventArgs^ e)
            {
                e->Accepted = safe_cast<InpcDataSource^>(e->Item)->Int32Property == 1;
            });
            VERIFY_ARE_STRINGS_EQUAL(L"ba", ShapingNamesOf(cvs->View)->Data());
            cvsRef = cvs;
            viewRef = cvs->View;

            source = MakeShapingSource();
            auto kept = ref new CollectionViewSource();
            kept->Source = source;
            kept->Filter += ref new FilterEventHandler([sender, raised](Object^ eventSender, FilterEventArgs^ e)
            {
                *sender = eventSender ? Platform::WeakReference(eventSender) : Platform::WeakReference();
                ++*raised;
                e->Accepted = safe_cast<InpcDataSource^>(e->Item)->Int32Property == 1;
            });
            keptView = kept->View;
            keptCvsRef = kept;
            VERIFY_IS_TRUE(sender->Resolve<CollectionViewSource>() == kept);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Released, the CollectionViewSource and its view are destroyed: the view's Filter refers to the source weakly.");
            VERIFY_IS_NULL(cvsRef.Resolve<CollectionViewSource>());
            VERIFY_IS_NULL(viewRef.Resolve<Object>());

            LOG_OUTPUT(L"Once the source is gone, a view kept alone accepts every item it is given and raises no handler (WPF: FilterStub).");
            VERIFY_IS_NULL(keptCvsRef.Resolve<CollectionViewSource>());
            *raised = 0;
            source->Append(MakeShapingItem(L"e", 1));
            source->Append(MakeShapingItem(L"f", 2));
            VERIFY_ARE_EQUAL(0, *raised);
            VERIFY_ARE_STRINGS_EQUAL(L"baef", ShapingNamesOf(keptView)->Data());
            keptView = nullptr;
            source = nullptr;
        });
    }

    void BindingIntegrationTests::CollectionViewSourceFilterEventsUnderGCStress()
    {
        TestCleanupWrapper cleanup;
        Microsoft::UI::Dispatching::DispatcherQueue^ queue = nullptr;
        auto kept = std::make_shared<std::vector<ICollectionView^>>();
        RunOnUIThread([&]()
        {
            queue = Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();
        });

        for (int round = 0; round < 20; ++round)
        {
            VERIFY_IS_TRUE(queue->TryEnqueue(ref new Microsoft::UI::Dispatching::DispatcherQueueHandler([kept]()
            {
                for (int i = 0; i < 25; ++i)
                {
                    auto cvs = ref new CollectionViewSource();
                    cvs->Source = MakeShapingSource();
                    auto token = cvs->Filter += ref new FilterEventHandler([](Object^, FilterEventArgs^ e)
                    {
                        e->Accepted = safe_cast<InpcDataSource^>(e->Item)->Int32Property != 0;
                    });
                    auto view = cvs->View;
                    cvs->Filter += ref new FilterEventHandler([](Object^, FilterEventArgs^) {});
                    cvs->Filter -= token;
                    if (i % 5 == 0)
                    {
                        kept->push_back(view);
                    }
                    else if (i % 5 == 1 && !kept->empty())
                    {
                        kept->erase(kept->begin());
                    }
                }
            })));
            TestServices::WindowHelper->GCCollect();
            TestServices::WindowHelper->GCCollect();
        }
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            for (auto const& view : *kept)
            {
                VERIFY_IS_TRUE(view->Size > 0);
            }
            kept->clear();
        });
        TestServices::WindowHelper->GCCollect();
        TestServices::WindowHelper->WaitForIdle();
    }

    void BindingIntegrationTests::CollectionViewSourceDescriptorPropertySystem()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto panel = safe_cast<StackPanel^>(XamlReader::Load(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <StackPanel.Resources>"
                L"    <Border x:Key='Holder' Tag='StringProperty'/>"
                L"    <Border x:Key='ComparisonHolder'/>"
                L"    <PropertyGroupDescription x:Key='Bound' PropertyName='StringProperty' StringComparison='{Binding Tag, Source={StaticResource ComparisonHolder}}'/>"
                L"    <Border x:Key='TwoWayHolder'/>"
                L"    <PropertyGroupDescription x:Key='TwoWayBound' PropertyName='StringProperty' StringComparison='{Binding Tag, Source={StaticResource TwoWayHolder}, Mode=TwoWay}'/>"
                L"    <CollectionViewSource x:Key='People'>"
                L"      <CollectionViewSource.SortDescriptions>"
                L"        <SortDescription PropertyName='{Binding Tag, Source={StaticResource Holder}}'/>"
                L"      </CollectionViewSource.SortDescriptions>"
                L"      <CollectionViewSource.GroupDescriptions>"
                L"        <PropertyGroupDescription PropertyName='Int32Property'>"
                L"          <PropertyGroupDescription.GroupNames>"
                L"            <x:Int32>3</x:Int32>"
                L"            <x:Int32>1</x:Int32>"
                L"          </PropertyGroupDescription.GroupNames>"
                L"        </PropertyGroupDescription>"
                L"      </CollectionViewSource.GroupDescriptions>"
                L"    </CollectionViewSource>"
                L"  </StackPanel.Resources>"
                L"</StackPanel>"));
            auto cvs = safe_cast<CollectionViewSource^>(panel->Resources->Lookup(L"People"));
            auto holder = safe_cast<Border^>(panel->Resources->Lookup(L"Holder"));
            auto sort = cvs->SortDescriptions->GetAt(0);
            auto group = safe_cast<PropertyGroupDescription^>(cvs->GroupDescriptions->GetAt(0));
            cvs->Source = MakeShapingSource(); // b1 d2 a1 c0

            LOG_OUTPUT(L"GroupNames declared in markup are the explicit groups, first and in order.");
            VERIFY_ARE_EQUAL(2u, group->GroupNames->Size);
            auto groups = cvs->View->CollectionGroups;
            VERIFY_ARE_EQUAL(4u, groups->Size);
            VERIFY_ARE_EQUAL(0u, safe_cast<ICollectionViewGroup^>(groups->GetAt(0))->GroupItems->Size);
            VERIFY_ARE_STRINGS_EQUAL(L"ab", ShapingNamesOf(safe_cast<ICollectionViewGroup^>(groups->GetAt(1))->GroupItems)->Data());

            LOG_OUTPUT(L"A binding cannot change a SortDescription a collection holds: it stays sealed.");
            VERIFY_ARE_STRINGS_EQUAL(L"StringProperty", sort->PropertyName->Data());
            holder->Tag = L"Int32Property";
            VERIFY_ARE_STRINGS_EQUAL(L"StringProperty", sort->PropertyName->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"abcd", ShapingNamesOf(cvs->View)->Data());
            holder->Tag = L"Name";
            VERIFY_ARE_STRINGS_EQUAL(L"StringProperty", sort->PropertyName->Data());

            LOG_OUTPUT(L"A rejected value from a binding keeps the binding: the next valid value flows.");
            auto comparisonHolder = safe_cast<Border^>(panel->Resources->Lookup(L"ComparisonHolder"));
            auto bound = safe_cast<PropertyGroupDescription^>(panel->Resources->Lookup(L"Bound"));
            comparisonHolder->Tag = CollectionViewStringComparison::OrdinalIgnoreCase;
            VERIFY_ARE_EQUAL(CollectionViewStringComparison::OrdinalIgnoreCase, bound->StringComparison);
            comparisonHolder->Tag = static_cast<CollectionViewStringComparison>(99);
            VERIFY_ARE_EQUAL(CollectionViewStringComparison::OrdinalIgnoreCase, bound->StringComparison);
            comparisonHolder->Tag = CollectionViewStringComparison::CurrentCultureIgnoreCase;
            VERIFY_ARE_EQUAL(CollectionViewStringComparison::CurrentCultureIgnoreCase, bound->StringComparison);

            LOG_OUTPUT(L"The same with a TwoWay binding: the binding stays, and the restored value does not flow back to the source.");
            auto twoWayHolder = safe_cast<Border^>(panel->Resources->Lookup(L"TwoWayHolder"));
            auto twoWayBound = safe_cast<PropertyGroupDescription^>(panel->Resources->Lookup(L"TwoWayBound"));
            twoWayHolder->Tag = CollectionViewStringComparison::OrdinalIgnoreCase;
            VERIFY_ARE_EQUAL(CollectionViewStringComparison::OrdinalIgnoreCase, twoWayBound->StringComparison);
            twoWayHolder->Tag = static_cast<CollectionViewStringComparison>(99);
            VERIFY_ARE_EQUAL(CollectionViewStringComparison::OrdinalIgnoreCase, twoWayBound->StringComparison);
            VERIFY_IS_NOT_NULL(twoWayHolder->Tag);
            const auto twoWaySource = safe_cast<CollectionViewStringComparison>(twoWayHolder->Tag);
            LOG_OUTPUT(L"Source after the rejected value: %d", static_cast<int>(twoWaySource));
            VERIFY_ARE_EQUAL(static_cast<CollectionViewStringComparison>(99), twoWaySource,
                L"The restored value does not flow back: the binding is updating the target, so the source keeps its value.");
            twoWayHolder->Tag = CollectionViewStringComparison::CurrentCultureIgnoreCase;
            VERIFY_ARE_EQUAL(CollectionViewStringComparison::CurrentCultureIgnoreCase, twoWayBound->StringComparison);

            LOG_OUTPUT(L"An invalid StringComparison is rejected and not stored.");
            bool threw = false;
            try
            {
                group->StringComparison = static_cast<CollectionViewStringComparison>(99);
            }
            catch (Platform::Exception^)
            {
                threw = true;
            }
            VERIFY_IS_TRUE(threw);
            VERIFY_ARE_EQUAL(CollectionViewStringComparison::Ordinal, group->StringComparison);

            LOG_OUTPUT(L"The public GroupNameFromItem and NamesMatch call the description's overridables.");
            auto item = MakeShapingItem(L"z", 7);
            VERIFY_ARE_EQUAL(7, safe_cast<int32>(group->GroupNameFromItem(item, 0, nullptr)));
            VERIFY_IS_TRUE(group->NamesMatch(7, 7));
            VERIFY_IS_FALSE(group->NamesMatch(7, 8));
        });
    }

    void BindingIntegrationTests::CollectionViewSourceGroupingKeepsView()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto source = MakeShapingSource(); // b1 d2 a1 c0
            auto cvs = ref new CollectionViewSource();
            cvs->Source = source;
            auto view = cvs->View;

            // "P" PropertyChanged(CollectionGroups), "R" / "c" a Reset / other change of the view,
            // "g" / "x" a Reset / other change of its CollectionGroups.
            auto log = std::make_shared<std::wstring>();
            auto propertyToken = safe_cast<INotifyPropertyChanged^>(view)->PropertyChanged += ref new PropertyChangedEventHandler(
                [log](Object^, PropertyChangedEventArgs^ args)
                {
                    if (args->PropertyName == L"CollectionGroups")
                    {
                        *log += L"P";
                    }
                });
            auto viewToken = view->VectorChanged += ref new ::Windows::Foundation::Collections::VectorChangedEventHandler<Object^>(
                [log](::Windows::Foundation::Collections::IObservableVector<Object^>^, ::Windows::Foundation::Collections::IVectorChangedEventArgs^ args)
                {
                    *log += (args->CollectionChange == ::Windows::Foundation::Collections::CollectionChange::Reset) ? L"R" : L"c";
                });

            LOG_OUTPUT(L"Grouping starts on the same view: CollectionGroups turns non-null, announced before the Reset.");
            cvs->GroupDescriptions->Append(ref new PropertyGroupDescription(L"Int32Property"));
            VERIFY_IS_TRUE(cvs->View == view);
            VERIFY_ARE_STRINGS_EQUAL(L"PR", log->c_str());
            auto groups = view->CollectionGroups;
            VERIFY_IS_NOT_NULL(groups);
            VERIFY_ARE_STRINGS_EQUAL(L"1:ba 2:d 0:c", DescribeGroups(groups).c_str());
            VERIFY_ARE_STRINGS_EQUAL(L"badc", ShapingNamesOf(view)->Data());

            auto groupsToken = groups->VectorChanged += ref new ::Windows::Foundation::Collections::VectorChangedEventHandler<Object^>(
                [log](::Windows::Foundation::Collections::IObservableVector<Object^>^, ::Windows::Foundation::Collections::IVectorChangedEventArgs^ args)
                {
                    *log += (args->CollectionChange == ::Windows::Foundation::Collections::CollectionChange::Reset) ? L"g" : L"x";
                });

            LOG_OUTPUT(L"A regroup keeps the view and its CollectionGroups: one Reset of complete groups, then one of the view.");
            log->clear();
            cvs->SortDescriptions->Append(ref new SortDescription(L"StringProperty", CollectionViewSortDirection::Ascending));
            VERIFY_IS_TRUE(cvs->View == view);
            VERIFY_IS_TRUE(view->CollectionGroups == groups);
            VERIFY_ARE_STRINGS_EQUAL(L"gR", log->c_str());
            VERIFY_ARE_STRINGS_EQUAL(L"1:ab 0:c 2:d", DescribeGroups(groups).c_str());
            VERIFY_ARE_EQUAL(4u, view->Size);

            log->clear();
            auto deferral = cvs->DeferRefresh();
            cvs->GroupDescriptions->Clear();
            cvs->GroupDescriptions->Append(ref new PropertyGroupDescription(L"StringProperty"));
            delete deferral;
            VERIFY_IS_TRUE(view->CollectionGroups == groups);
            VERIFY_ARE_STRINGS_EQUAL(L"gR", log->c_str());
            VERIFY_ARE_STRINGS_EQUAL(L"a:a b:b c:c d:d", DescribeGroups(groups).c_str());

            LOG_OUTPUT(L"Source changes on the grouped view stay incremental.");
            log->clear();
            source->Append(MakeShapingItem(L"e", 0));
            VERIFY_ARE_STRINGS_EQUAL(L"a:a b:b c:c d:d e:e", DescribeGroups(groups).c_str());
            VERIFY_IS_TRUE(log->find(L'R') == std::wstring::npos);
            VERIFY_IS_TRUE(log->find(L'g') == std::wstring::npos);

            LOG_OUTPUT(L"Grouping stops on the same view: CollectionGroups turns null, announced before the Reset; the groups let go of their items.");
            log->clear();
            cvs->GroupDescriptions->Clear();
            VERIFY_IS_TRUE(cvs->View == view);
            VERIFY_IS_NULL(view->CollectionGroups);
            VERIFY_ARE_STRINGS_EQUAL(L"PRg", log->c_str());
            VERIFY_ARE_EQUAL(0u, groups->Size);
            VERIFY_ARE_STRINGS_EQUAL(L"abcde", ShapingNamesOf(view)->Data());

            LOG_OUTPUT(L"Grouping again brings back the same CollectionGroups object.");
            log->clear();
            cvs->GroupDescriptions->Append(ref new PropertyGroupDescription(L"Int32Property"));
            VERIFY_IS_TRUE(cvs->View == view);
            VERIFY_IS_TRUE(view->CollectionGroups == groups);
            VERIFY_ARE_STRINGS_EQUAL(L"gPR", log->c_str());
            VERIFY_ARE_STRINGS_EQUAL(L"1:ab 0:ce 2:d", DescribeGroups(groups).c_str());

            LOG_OUTPUT(L"A view created grouped answers CollectionGroups from the start.");
            auto groupedCvs = ref new CollectionViewSource();
            groupedCvs->GroupDescriptions->Append(ref new PropertyGroupDescription(L"Int32Property"));
            groupedCvs->Source = MakeShapingSource();
            VERIFY_ARE_STRINGS_EQUAL(L"1:ba 2:d 0:c", DescribeGroups(groupedCvs->View->CollectionGroups).c_str());

            groups->VectorChanged -= groupsToken;
            view->VectorChanged -= viewToken;
            safe_cast<INotifyPropertyChanged^>(view)->PropertyChanged -= propertyToken;
        });
    }

    // An item whose PropertyChanged handlers are counted, so a test can see what live shaping observes.
    ref class LiveShapingTestItem sealed : public ICustomPropertyProvider, public INotifyPropertyChanged
    {
    public:
        LiveShapingTestItem(Platform::String^ name, int32 value, Platform::String^ group)
            : m_name(name), m_value(value), m_group(group), m_handlerCount(0)
        {
        }

        property Platform::String^ Name
        {
            Platform::String^ get() { return m_name; }
            void set(Platform::String^ value) { m_name = value; PropertyChanged(this, ref new PropertyChangedEventArgs(L"Name")); }
        }

        property int32 Value
        {
            int32 get() { return m_value; }
            void set(int32 value) { m_value = value; PropertyChanged(this, ref new PropertyChangedEventArgs(L"Value")); }
        }

        property Platform::String^ Group
        {
            Platform::String^ get() { return m_group; }
            void set(Platform::String^ value) { m_group = value; PropertyChanged(this, ref new PropertyChangedEventArgs(L"Group")); }
        }

        property int32 HandlerCount
        {
            int32 get() { return m_handlerCount; }
        }

        virtual event PropertyChangedEventHandler^ PropertyChanged
        {
            virtual ::Windows::Foundation::EventRegistrationToken add(PropertyChangedEventHandler^ handler)
            {
                ++m_handlerCount;
                return m_propertyChanged += handler;
            }
            virtual void remove(::Windows::Foundation::EventRegistrationToken token)
            {
                --m_handlerCount;
                m_propertyChanged -= token;
            }

        protected:
            virtual void raise(Platform::Object^ sender, PropertyChangedEventArgs^ args)
            {
                m_propertyChanged(sender, args);
            }
        }

        virtual ICustomProperty^ GetCustomProperty(Platform::String^ name)
        {
            if (name == L"Name")
            {
                return ref new CustomProperty(ref new PropertyInfo(name, Platform::String::typeid,
                    ref new PropertyGetValue([](Platform::Object^ target) -> Platform::Object^ { return safe_cast<LiveShapingTestItem^>(target)->Name; }), nullptr));
            }
            if (name == L"Value")
            {
                return ref new CustomProperty(ref new PropertyInfo(name, int::typeid,
                    ref new PropertyGetValue([](Platform::Object^ target) -> Platform::Object^ { return safe_cast<LiveShapingTestItem^>(target)->Value; }), nullptr));
            }
            if (name == L"Group")
            {
                return ref new CustomProperty(ref new PropertyInfo(name, Platform::String::typeid,
                    ref new PropertyGetValue([](Platform::Object^ target) -> Platform::Object^ { return safe_cast<LiveShapingTestItem^>(target)->Group; }), nullptr));
            }
            return nullptr;
        }

        virtual ICustomProperty^ GetIndexedProperty(Platform::String^ name, ::Windows::UI::Xaml::Interop::TypeName typeName)
        {
            return nullptr;
        }

        virtual Platform::String^ GetStringRepresentation()
        {
            return m_name;
        }

        virtual property ::Windows::UI::Xaml::Interop::TypeName Type
        {
            ::Windows::UI::Xaml::Interop::TypeName get()
            {
                ::Windows::UI::Xaml::Interop::TypeName typeName;
                typeName.Name = L"Object";
                typeName.Kind = ::Windows::UI::Xaml::Interop::TypeKind::Primitive;
                return typeName;
            }
        }

    private:
        Platform::String^ m_name;
        int32 m_value;
        Platform::String^ m_group;
        int32 m_handlerCount;
        event PropertyChangedEventHandler^ m_propertyChanged;
    };

    namespace
    {
        // b1 d2 a1 c0, groups x y x z
        Platform::Collections::Vector<Object^>^ MakeLiveShapingSource()
        {
            auto source = ref new Platform::Collections::Vector<Object^>();
            source->Append(ref new LiveShapingTestItem(L"b", 1, L"x"));
            source->Append(ref new LiveShapingTestItem(L"d", 2, L"y"));
            source->Append(ref new LiveShapingTestItem(L"a", 1, L"x"));
            source->Append(ref new LiveShapingTestItem(L"c", 0, L"z"));
            return source;
        }

        LiveShapingTestItem^ LiveItem(::Windows::Foundation::Collections::IVector<Object^>^ source, const wchar_t* name)
        {
            for (unsigned int i = 0; i < source->Size; i++)
            {
                auto item = safe_cast<LiveShapingTestItem^>(source->GetAt(i));
                if (item->Name == ref new Platform::String(name))
                {
                    return item;
                }
            }
            return nullptr;
        }

        Platform::String^ LiveNamesOf(::Windows::Foundation::Collections::IVector<Object^>^ items)
        {
            Platform::String^ result = L"";
            for (unsigned int i = 0; i < items->Size; i++)
            {
                result += safe_cast<LiveShapingTestItem^>(items->GetAt(i))->Name;
            }
            return result;
        }

        Platform::String^ LiveGroupsOf(::Windows::Foundation::Collections::IObservableVector<Object^>^ groups)
        {
            Platform::String^ result = L"";
            for (unsigned int i = 0; i < groups->Size; i++)
            {
                auto group = safe_cast<ICollectionViewGroup^>(groups->GetAt(i));
                auto key = safe_cast<ICustomPropertyProvider^>(group->Group)->GetCustomProperty(L"Key")->GetValue(group->Group);
                if (i > 0)
                {
                    result += L" ";
                }
                result += safe_cast<Platform::String^>(key);
                result += L":";
                result += LiveNamesOf(group->GroupItems);
            }
            return result;
        }

        Platform::String^ HandlerCountsOf(::Windows::Foundation::Collections::IVector<Object^>^ items)
        {
            Platform::String^ result = L"";
            for (unsigned int i = 0; i < items->Size; i++)
            {
                result += ref new Platform::String(std::to_wstring(safe_cast<LiveShapingTestItem^>(items->GetAt(i))->HandlerCount).c_str());
            }
            return result;
        }
    }

    void BindingIntegrationTests::CollectionViewLiveSorting()
    {
        TestCleanupWrapper cleanup;
        Platform::Collections::Vector<Object^>^ source;
        CollectionViewSource^ cvs;
        ICollectionView^ view;
        auto counts = std::make_shared<VectorChangeCounts>();

        RunOnUIThread([&]()
        {
            source = MakeLiveShapingSource();
            cvs = ref new CollectionViewSource();
            cvs->Source = source;
            cvs->SortDescriptions->Append(ref new SortDescription(L"Value", CollectionViewSortDirection::Ascending));
            view = cvs->View;
            CountVectorChanges(view, counts);
            VERIFY_ARE_STRINGS_EQUAL(L"cbad", LiveNamesOf(view)->Data());

            LOG_OUTPUT(L"The view can change live shaping, which is off by default.");
            auto live = safe_cast<ICollectionViewLiveShaping^>(view);
            VERIFY_IS_TRUE(live->CanChangeLiveSorting);
            VERIFY_IS_TRUE(live->CanChangeLiveFiltering);
            VERIFY_IS_TRUE(live->CanChangeLiveGrouping);
            VERIFY_IS_FALSE(live->IsLiveSorting->Value);
            VERIFY_IS_FALSE(cvs->IsLiveSortingRequested);
            VERIFY_ARE_EQUAL(0u, live->LiveSortingProperties->Size);
            VERIFY_THROWS_WINRT(live->IsLiveSorting = nullptr, Platform::Exception^, L"As in WPF, IsLiveSorting cannot be set to null.");

            LOG_OUTPUT(L"Without live sorting a property change does not move the item.");
            LiveItem(source, L"b")->Value = 5;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_STRINGS_EQUAL(L"cbad", LiveNamesOf(view)->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"", counts->log.c_str());
            cvs->Refresh();
            VERIFY_ARE_STRINGS_EQUAL(L"cadb", LiveNamesOf(view)->Data());
            counts->log.clear();

            LOG_OUTPUT(L"IsLiveSortingRequested turns it on; with no LiveSortingProperties the SortDescriptions' properties are observed.");
            cvs->IsLiveSortingRequested = true;
            VERIFY_IS_TRUE(safe_cast<ICollectionViewLiveShaping^>(view)->IsLiveSorting->Value);
            LiveItem(source, L"a")->Value = 9;
            LiveItem(source, L"c")->Value = 1; // still first: in order, so nothing is raised for it
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_STRINGS_EQUAL(L"cdba", LiveNamesOf(view)->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"-1+3", counts->log.c_str());
            counts->log.clear();

            LOG_OUTPUT(L"Explicit LiveSortingProperties replace the SortDescriptions' properties.");
            cvs->LiveSortingProperties->Append(L"Name");
            LiveItem(source, L"d")->Value = 10; // Value is not observed
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_STRINGS_EQUAL(L"cdba", LiveNamesOf(view)->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"", counts->log.c_str());
            LiveItem(source, L"d")->Name = L"e"; // observed: the item is placed by its Value, 10
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_STRINGS_EQUAL(L"cbae", LiveNamesOf(view)->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"-1+3", counts->log.c_str());
            counts->log.clear();

            LOG_OUTPUT(L"Several changes in one turn are restored together, ignoring the items not yet placed.");
            cvs->LiveSortingProperties->Clear();
            LiveItem(source, L"b")->Value = 20;
            LiveItem(source, L"c")->Value = 15;
            LiveItem(source, L"e")->Value = 3;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_STRINGS_EQUAL(L"eacb", LiveNamesOf(view)->Data());
            VERIFY_IS_TRUE(counts->log.find(L'R') == std::wstring::npos);
            cvs->Refresh();
            VERIFY_ARE_STRINGS_EQUAL(L"eacb", LiveNamesOf(view)->Data());

            LOG_OUTPUT(L"Turning live sorting off on the view stops it.");
            safe_cast<ICollectionViewLiveShaping^>(view)->IsLiveSorting = false;
            counts->log.clear();
            LiveItem(source, L"e")->Value = 100;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_STRINGS_EQUAL(L"eacb", LiveNamesOf(view)->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"", counts->log.c_str());
        });
    }

    void BindingIntegrationTests::CollectionViewLiveFiltering()
    {
        TestCleanupWrapper cleanup;
        Platform::Collections::Vector<Object^>^ source;
        CollectionViewSource^ cvs;
        ICollectionView^ view;
        auto counts = std::make_shared<VectorChangeCounts>();

        RunOnUIThread([&]()
        {
            source = MakeLiveShapingSource();
            cvs = ref new CollectionViewSource();
            cvs->Source = source;
            cvs->Filter += ref new FilterEventHandler([](Object^, FilterEventArgs^ e) { e->Accepted = safe_cast<LiveShapingTestItem^>(e->Item)->Value != 0; });
            cvs->SortDescriptions->Append(ref new SortDescription(L"Name", CollectionViewSortDirection::Ascending));
            cvs->IsLiveFilteringRequested = true;
            view = cvs->View;
            CountVectorChanges(view, counts);
            VERIFY_ARE_STRINGS_EQUAL(L"abd", LiveNamesOf(view)->Data());

            LOG_OUTPUT(L"As in WPF, live filtering observes only LiveFilteringProperties, so with none nothing is filtered live.");
            LiveItem(source, L"b")->Value = 0;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_STRINGS_EQUAL(L"abd", LiveNamesOf(view)->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"", counts->log.c_str());

            LOG_OUTPUT(L"Observing Value catches up on b, changed while it was not observed (WPF: RebuildLocalArray).");
            cvs->LiveFilteringProperties->Append(L"Value");
            VERIFY_ARE_STRINGS_EQUAL(L"ad", LiveNamesOf(view)->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"R", counts->log.c_str());
            counts->log.clear();

            LOG_OUTPUT(L"With Value observed, an item the filter now rejects leaves the view.");
            LiveItem(source, L"d")->Value = 0;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_STRINGS_EQUAL(L"a", LiveNamesOf(view)->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"-1", counts->log.c_str());
            counts->log.clear();

            LOG_OUTPUT(L"An item the filter now accepts joins the view at its sorted position.");
            LiveItem(source, L"c")->Value = 4;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_STRINGS_EQUAL(L"ac", LiveNamesOf(view)->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"+1", counts->log.c_str());
            counts->log.clear();

            LOG_OUTPUT(L"A change that does not affect the filter raises nothing.");
            LiveItem(source, L"a")->Value = 7;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_STRINGS_EQUAL(L"ac", LiveNamesOf(view)->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"", counts->log.c_str());
            cvs->Refresh();
            VERIFY_ARE_STRINGS_EQUAL(L"ac", LiveNamesOf(view)->Data());
        });
    }

    void BindingIntegrationTests::CollectionViewLiveGrouping()
    {
        TestCleanupWrapper cleanup;
        Platform::Collections::Vector<Object^>^ source;
        CollectionViewSource^ cvs;
        ICollectionView^ view;

        RunOnUIThread([&]()
        {
            source = MakeLiveShapingSource();
            cvs = ref new CollectionViewSource();
            cvs->Source = source;
            cvs->SortDescriptions->Append(ref new SortDescription(L"Name", CollectionViewSortDirection::Ascending));
            cvs->GroupDescriptions->Append(ref new PropertyGroupDescription(L"Group"));
            cvs->IsLiveGroupingRequested = true;
            view = cvs->View;
            VERIFY_ARE_STRINGS_EQUAL(L"x:ab z:c y:d", LiveGroupsOf(view->CollectionGroups)->Data());

            LOG_OUTPUT(L"With no LiveGroupingProperties the GroupDescriptions' properties are observed: the item moves to its new group.");
            LiveItem(source, L"b")->Group = L"y";
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_STRINGS_EQUAL(L"x:a z:c y:bd", LiveGroupsOf(view->CollectionGroups)->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"acbd", LiveNamesOf(view)->Data());

            LOG_OUTPUT(L"A group the item empties is removed.");
            LiveItem(source, L"c")->Group = L"x";
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_STRINGS_EQUAL(L"x:ac y:bd", LiveGroupsOf(view->CollectionGroups)->Data());

            LOG_OUTPUT(L"A group the item starts is inserted before the first group whose first item sorts after it.");
            LiveItem(source, L"a")->Group = L"w";
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_STRINGS_EQUAL(L"w:a x:c y:bd", LiveGroupsOf(view->CollectionGroups)->Data());

            LOG_OUTPUT(L"Explicit LiveGroupingProperties replace the GroupDescriptions' properties; the change regroups, so groups follow their first item.");
            cvs->LiveGroupingProperties->Append(L"Name");
            VERIFY_ARE_STRINGS_EQUAL(L"w:a y:bd x:c", LiveGroupsOf(view->CollectionGroups)->Data());
            LiveItem(source, L"d")->Group = L"x";
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_STRINGS_EQUAL(L"w:a y:bd x:c", LiveGroupsOf(view->CollectionGroups)->Data());
            cvs->Refresh();
            VERIFY_ARE_STRINGS_EQUAL(L"w:a y:b x:cd", LiveGroupsOf(view->CollectionGroups)->Data());
        });
    }

    void BindingIntegrationTests::CollectionViewLiveShapingObservedItems()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto source = MakeLiveShapingSource();
            auto cvs = ref new CollectionViewSource();
            cvs->Source = source;
            cvs->SortDescriptions->Append(ref new SortDescription(L"Value", CollectionViewSortDirection::Ascending));
            auto view = cvs->View;
            VERIFY_ARE_STRINGS_EQUAL(L"0000", HandlerCountsOf(source)->Data());

            LOG_OUTPUT(L"Live sorting observes each source item with one PropertyChanged handler, whatever the number of live properties that are plain names on an INotifyPropertyChanged item.");
            cvs->IsLiveSortingRequested = true;
            VERIFY_ARE_STRINGS_EQUAL(L"1111", HandlerCountsOf(source)->Data());
            cvs->LiveSortingProperties->Append(L"Value");
            cvs->LiveSortingProperties->Append(L"Name");
            VERIFY_ARE_STRINGS_EQUAL(L"1111", HandlerCountsOf(source)->Data());
            cvs->LiveSortingProperties->Clear();

            LOG_OUTPUT(L"A removed item is no longer observed; an added one is.");
            auto removed = safe_cast<LiveShapingTestItem^>(source->GetAt(1));
            source->RemoveAt(1);
            VERIFY_ARE_EQUAL(0, removed->HandlerCount);
            auto added = ref new LiveShapingTestItem(L"e", 3, L"x");
            source->Append(added);
            VERIFY_ARE_EQUAL(1, added->HandlerCount);

            LOG_OUTPUT(L"A replaced item is no longer observed; its replacement is.");
            auto replaced = safe_cast<LiveShapingTestItem^>(source->GetAt(0));
            auto replacement = ref new LiveShapingTestItem(L"f", 4, L"y");
            source->SetAt(0, replacement);
            VERIFY_ARE_EQUAL(0, replaced->HandlerCount);
            VERIFY_ARE_EQUAL(1, replacement->HandlerCount);
            VERIFY_ARE_STRINGS_EQUAL(L"1111", HandlerCountsOf(source)->Data());

            LOG_OUTPUT(L"Turning live shaping off stops observing.");
            cvs->IsLiveSortingRequested = false;
            VERIFY_ARE_STRINGS_EQUAL(L"0000", HandlerCountsOf(source)->Data());

            LOG_OUTPUT(L"A source Reset observes the new items only.");
            cvs->IsLiveSortingRequested = true;
            auto items = ref new Platform::Collections::Vector<Object^>();
            for (unsigned int i = 0; i < source->Size; i++)
            {
                items->Append(source->GetAt(i));
            }
            source->Clear();
            VERIFY_ARE_STRINGS_EQUAL(L"0000", HandlerCountsOf(items)->Data());

            LOG_OUTPUT(L"A view the CollectionViewSource lets go of keeps its own rules, as a WPF view does, until they are turned off.");
            source->Append(items->GetAt(0));
            VERIFY_ARE_EQUAL(1, safe_cast<LiveShapingTestItem^>(items->GetAt(0))->HandlerCount);
            cvs->Source = nullptr;
            VERIFY_ARE_EQUAL(1, safe_cast<LiveShapingTestItem^>(items->GetAt(0))->HandlerCount);
            safe_cast<ICollectionViewLiveShaping^>(view)->IsLiveSorting = false;
            VERIFY_ARE_EQUAL(0, safe_cast<LiveShapingTestItem^>(items->GetAt(0))->HandlerCount);
        });
    }

    void BindingIntegrationTests::CollectionViewLiveShapingDeferRefresh()
    {
        TestCleanupWrapper cleanup;
        Platform::Collections::Vector<Object^>^ source;
        CollectionViewSource^ cvs;
        ICollectionView^ view;
        std::function<void()> closeDeferral;
        auto counts = std::make_shared<VectorChangeCounts>();

        RunOnUIThread([&]()
        {
            source = MakeLiveShapingSource();
            cvs = ref new CollectionViewSource();
            cvs->Source = source;
            cvs->SortDescriptions->Append(ref new SortDescription(L"Value", CollectionViewSortDirection::Ascending));
            cvs->IsLiveSortingRequested = true;
            view = cvs->View;
            CountVectorChanges(view, counts);
            VERIFY_ARE_STRINGS_EQUAL(L"cbad", LiveNamesOf(view)->Data());

            LOG_OUTPUT(L"Live changes made under DeferRefresh wait for the deferral.");
            auto deferral = cvs->DeferRefresh();
            closeDeferral = [deferral]() mutable { delete deferral; };
            LiveItem(source, L"a")->Value = 9;
            LiveItem(source, L"b")->Value = 7;
            LiveItem(source, L"c")->Value = 8;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_STRINGS_EQUAL(L"cbad", LiveNamesOf(view)->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"", counts->log.c_str());

            LOG_OUTPUT(L"Closing it restores them at once, incrementally.");
            closeDeferral();
            closeDeferral = nullptr;
            VERIFY_ARE_STRINGS_EQUAL(L"dbca", LiveNamesOf(view)->Data());
            VERIFY_IS_FALSE(counts->log.empty());
            VERIFY_IS_TRUE(counts->log.find(L'R') == std::wstring::npos);
            counts->log.clear();

            LOG_OUTPUT(L"With a rule change pending as well, closing recomputes once.");
            auto deferral = cvs->DeferRefresh();
            LiveItem(source, L"d")->Value = 50;
            cvs->SortDescriptions->Clear();
            cvs->SortDescriptions->Append(ref new SortDescription(L"Value", CollectionViewSortDirection::Descending));
            delete deferral;
            VERIFY_ARE_STRINGS_EQUAL(L"dacb", LiveNamesOf(view)->Data());
            VERIFY_ARE_STRINGS_EQUAL(L"R", counts->log.c_str());
        });
    }

    void BindingIntegrationTests::CollectionViewSourceLiveWithRuleChangeRecomputesOnce()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto calls = std::make_shared<int>(0);
            auto makeByValue = [calls]()
            {
                return ref new CollectionViewComparer([calls](Object^ x, Object^ y)
                {
                    ++*calls;
                    return safe_cast<LiveShapingTestItem^>(x)->Value - safe_cast<LiveShapingTestItem^>(y)->Value;
                });
            };

            auto source = MakeLiveShapingSource();
            auto cvs = ref new CollectionViewSource();
            cvs->Source = source;
            cvs->CustomSort = makeByValue();
            cvs->GroupDescriptions->Append(ref new PropertyGroupDescription(L"Group"));
            auto view = cvs->View;
            auto counts = std::make_shared<VectorChangeCounts>();
            CountVectorChanges(view, counts);

            LOG_OUTPUT(L"One recompute of the grouped view compares this many times.");
            *calls = 0;
            cvs->Refresh();
            const int onePass = *calls;
            VERIFY_IS_GREATER_THAN(onePass, 0);
            VERIFY_ARE_STRINGS_EQUAL(L"R", counts->log.c_str());
            counts->log.clear();

            LOG_OUTPUT(L"A group change and live grouping turned on under one DeferRefresh recompute once.");
            *calls = 0;
            auto deferral = cvs->DeferRefresh();
            cvs->GroupDescriptions->Clear();
            cvs->GroupDescriptions->Append(ref new PropertyGroupDescription(L"Group"));
            cvs->IsLiveGroupingRequested = true;
            delete deferral;
            VERIFY_IS_TRUE(safe_cast<ICollectionViewLiveShaping^>(view)->IsLiveGrouping->Value);
            VERIFY_ARE_STRINGS_EQUAL(L"R", counts->log.c_str());
            VERIFY_ARE_EQUAL(onePass, *calls);
            counts->log.clear();

            LOG_OUTPUT(L"So do a sort change and live sorting turned on.");
            *calls = 0;
            deferral = cvs->DeferRefresh();
            cvs->CustomSort = makeByValue();
            cvs->LiveSortingProperties->Append(L"Value");
            cvs->IsLiveSortingRequested = true;
            delete deferral;
            VERIFY_IS_TRUE(safe_cast<ICollectionViewLiveShaping^>(view)->IsLiveSorting->Value);
            VERIFY_ARE_STRINGS_EQUAL(L"R", counts->log.c_str());
            VERIFY_ARE_EQUAL(onePass, *calls);

            LOG_OUTPUT(L"A new view gets the rules and live shaping with one recompute.");
            auto liveCvs = ref new CollectionViewSource();
            liveCvs->CustomSort = makeByValue();
            liveCvs->GroupDescriptions->Append(ref new PropertyGroupDescription(L"Group"));
            liveCvs->LiveSortingProperties->Append(L"Value");
            liveCvs->IsLiveSortingRequested = true;
            *calls = 0;
            liveCvs->Source = MakeLiveShapingSource();
            auto liveView = liveCvs->View;
            const int creationCalls = *calls;
            VERIFY_IS_TRUE(safe_cast<ICollectionViewLiveShaping^>(liveView)->IsLiveSorting->Value);
            *calls = 0;
            liveCvs->Refresh();
            VERIFY_ARE_EQUAL(*calls, creationCalls);
        });
    }

    namespace
    {
        using RefreshDeferral = decltype(std::declval<xaml_data::ICollectionViewShaping^>()->DeferRefresh());

        ref class NoopDisposable sealed
        {
        public:
            virtual ~NoopDisposable() {}
        };

        ref class PartialLiveShapingView sealed :
            public xaml_data::ICollectionViewShaping,
            public xaml_data::ICollectionViewLiveShaping
        {
        public:
            PartialLiveShapingView(bool canChangeSort, Platform::IBox<bool>^ isLiveSort,
                bool canChangeFilter, Platform::IBox<bool>^ isLiveFilter,
                bool canChangeGroup, Platform::IBox<bool>^ isLiveGroup)
                : m_canChangeSort(canChangeSort), m_isLiveSort(isLiveSort),
                  m_canChangeFilter(canChangeFilter), m_isLiveFilter(isLiveFilter),
                  m_canChangeGroup(canChangeGroup), m_isLiveGroup(isLiveGroup)
            {
                m_items = ref new Platform::Collections::Vector<Platform::Object^>();
                m_sortDescriptions = ref new Platform::Collections::Vector<SortDescription^>();
                m_groupDescriptions = ref new Platform::Collections::Vector<GroupDescription^>();
                m_liveSortProps = ref new Platform::Collections::Vector<Platform::String^>();
                m_liveFilterProps = ref new Platform::Collections::Vector<Platform::String^>();
                m_liveGroupProps = ref new Platform::Collections::Vector<Platform::String^>();
            }

            // ICollectionView
            virtual property wfc::IObservableVector<Platform::Object^>^ CollectionGroups { wfc::IObservableVector<Platform::Object^>^ get() { return nullptr; } }
            virtual property Platform::Object^ CurrentItem { Platform::Object^ get() { return nullptr; } }
            virtual property int CurrentPosition { int get() { return -1; } }
            virtual property bool HasMoreItems { bool get() { return false; } }
            virtual property bool IsCurrentAfterLast { bool get() { return true; } }
            virtual property bool IsCurrentBeforeFirst { bool get() { return true; } }
            event wf::EventHandler<Platform::Object^>^ CurrentChanged
            {
                virtual wf::EventRegistrationToken add(wf::EventHandler<Platform::Object^>^) { return {}; }
                virtual void remove(wf::EventRegistrationToken) {}
            }
            event xaml_data::CurrentChangingEventHandler^ CurrentChanging
            {
                virtual wf::EventRegistrationToken add(xaml_data::CurrentChangingEventHandler^) { return {}; }
                virtual void remove(wf::EventRegistrationToken) {}
            }
            virtual wf::IAsyncOperation<xaml_data::LoadMoreItemsResult>^ LoadMoreItemsAsync(unsigned int) { return nullptr; }
            virtual bool MoveCurrentTo(Platform::Object^) { return false; }
            virtual bool MoveCurrentToFirst() { return false; }
            virtual bool MoveCurrentToLast() { return false; }
            virtual bool MoveCurrentToNext() { return false; }
            virtual bool MoveCurrentToPosition(int) { return false; }
            virtual bool MoveCurrentToPrevious() { return false; }

            // IObservableVector<Object^> / IVector<Object^> / IIterable<Object^>
            event wfc::VectorChangedEventHandler<Platform::Object^>^ VectorChanged
            {
                virtual wf::EventRegistrationToken add(wfc::VectorChangedEventHandler<Platform::Object^>^) { return {}; }
                virtual void remove(wf::EventRegistrationToken) {}
            }
            virtual property unsigned int Size { unsigned int get() { return m_items->Size; } }
            virtual Platform::Object^ GetAt(unsigned int index) { return m_items->GetAt(index); }
            virtual wfc::IVectorView<Platform::Object^>^ GetView() { return m_items->GetView(); }
            virtual bool IndexOf(Platform::Object^ value, unsigned int* index) { return m_items->IndexOf(value, index); }
            virtual void SetAt(unsigned int index, Platform::Object^ value) { m_items->SetAt(index, value); }
            virtual void InsertAt(unsigned int index, Platform::Object^ value) { m_items->InsertAt(index, value); }
            virtual void RemoveAt(unsigned int index) { m_items->RemoveAt(index); }
            virtual void Append(Platform::Object^ value) { m_items->Append(value); }
            virtual void RemoveAtEnd() { m_items->RemoveAtEnd(); }
            virtual void Clear() { m_items->Clear(); }
            virtual unsigned int GetMany(unsigned int startIndex, Platform::WriteOnlyArray<Platform::Object^>^ items) { return m_items->GetMany(startIndex, items); }
            virtual void ReplaceAll(const Platform::Array<Platform::Object^>^ items) { m_items->ReplaceAll(items); }
            virtual wfc::IIterator<Platform::Object^>^ First() { return m_items->First(); }

            // ICollectionViewShaping
            virtual property wfc::IObservableVector<SortDescription^>^ SortDescriptions { wfc::IObservableVector<SortDescription^>^ get() { return m_sortDescriptions; } }
            virtual property wfc::IObservableVector<GroupDescription^>^ GroupDescriptions { wfc::IObservableVector<GroupDescription^>^ get() { return m_groupDescriptions; } }
            virtual property CollectionViewFilter^ Filter { CollectionViewFilter^ get() { return m_filter; } void set(CollectionViewFilter^ v) { m_filter = v; } }
            virtual void Refresh() {}
            virtual RefreshDeferral DeferRefresh() { return reinterpret_cast<RefreshDeferral>(static_cast<Platform::IDisposable^>(ref new NoopDisposable())); }
            virtual property CollectionViewComparer^ CustomSort { CollectionViewComparer^ get() { return m_customSort; } void set(CollectionViewComparer^ v) { m_customSort = v; } }
            virtual property Platform::Object^ SourceCollection { Platform::Object^ get() { return m_items; } }
            virtual property Platform::String^ Culture { Platform::String^ get() { return m_culture; } void set(Platform::String^ v) { m_culture = v; } }
            virtual property bool CanSort { bool get() { return true; } }
            virtual property bool CanFilter { bool get() { return true; } }
            virtual property bool CanGroup { bool get() { return true; } }

            // ICollectionViewLiveShaping
            virtual property bool CanChangeLiveSorting { bool get() { return m_canChangeSort; } }
            virtual property bool CanChangeLiveFiltering { bool get() { return m_canChangeFilter; } }
            virtual property bool CanChangeLiveGrouping { bool get() { return m_canChangeGroup; } }
            virtual property Platform::IBox<bool>^ IsLiveSorting
            {
                Platform::IBox<bool>^ get() { return m_isLiveSort; }
                void set(Platform::IBox<bool>^ v) { m_isLiveSort = v; }
            }
            virtual property Platform::IBox<bool>^ IsLiveFiltering
            {
                Platform::IBox<bool>^ get() { return m_isLiveFilter; }
                void set(Platform::IBox<bool>^ v) { m_isLiveFilter = v; }
            }
            virtual property Platform::IBox<bool>^ IsLiveGrouping
            {
                Platform::IBox<bool>^ get() { return m_isLiveGroup; }
                void set(Platform::IBox<bool>^ v) { m_isLiveGroup = v; }
            }
            virtual property wfc::IObservableVector<Platform::String^>^ LiveSortingProperties { wfc::IObservableVector<Platform::String^>^ get() { return m_liveSortProps; } }
            virtual property wfc::IObservableVector<Platform::String^>^ LiveFilteringProperties { wfc::IObservableVector<Platform::String^>^ get() { return m_liveFilterProps; } }
            virtual property wfc::IObservableVector<Platform::String^>^ LiveGroupingProperties { wfc::IObservableVector<Platform::String^>^ get() { return m_liveGroupProps; } }

        private:
            bool m_canChangeSort;
            bool m_canChangeFilter;
            bool m_canChangeGroup;
            Platform::IBox<bool>^ m_isLiveSort;
            Platform::IBox<bool>^ m_isLiveFilter;
            Platform::IBox<bool>^ m_isLiveGroup;
            Platform::Collections::Vector<Platform::Object^>^ m_items;
            Platform::Collections::Vector<SortDescription^>^ m_sortDescriptions;
            Platform::Collections::Vector<GroupDescription^>^ m_groupDescriptions;
            Platform::Collections::Vector<Platform::String^>^ m_liveSortProps;
            Platform::Collections::Vector<Platform::String^>^ m_liveFilterProps;
            Platform::Collections::Vector<Platform::String^>^ m_liveGroupProps;
            CollectionViewFilter^ m_filter;
            CollectionViewComparer^ m_customSort;
            Platform::String^ m_culture;
        };

        ref class LiveOnlyCollectionView sealed :
            public xaml_data::ICollectionView,
            public xaml_data::ICollectionViewLiveShaping
        {
        public:
            LiveOnlyCollectionView()
            {
                m_items = ref new Platform::Collections::Vector<Platform::Object^>();
                m_liveSortProps = ref new Platform::Collections::Vector<Platform::String^>();
                m_liveFilterProps = ref new Platform::Collections::Vector<Platform::String^>();
                m_liveGroupProps = ref new Platform::Collections::Vector<Platform::String^>();
                m_isLiveSort = false;
                m_isLiveFilter = nullptr;
                m_isLiveGroup = true;
            }

            virtual property wfc::IObservableVector<Platform::Object^>^ CollectionGroups { wfc::IObservableVector<Platform::Object^>^ get() { return nullptr; } }
            virtual property Platform::Object^ CurrentItem { Platform::Object^ get() { return nullptr; } }
            virtual property int CurrentPosition { int get() { return -1; } }
            virtual property bool HasMoreItems { bool get() { return false; } }
            virtual property bool IsCurrentAfterLast { bool get() { return true; } }
            virtual property bool IsCurrentBeforeFirst { bool get() { return true; } }
            event wf::EventHandler<Platform::Object^>^ CurrentChanged
            {
                virtual wf::EventRegistrationToken add(wf::EventHandler<Platform::Object^>^) { return {}; }
                virtual void remove(wf::EventRegistrationToken) {}
            }
            event xaml_data::CurrentChangingEventHandler^ CurrentChanging
            {
                virtual wf::EventRegistrationToken add(xaml_data::CurrentChangingEventHandler^) { return {}; }
                virtual void remove(wf::EventRegistrationToken) {}
            }
            virtual wf::IAsyncOperation<xaml_data::LoadMoreItemsResult>^ LoadMoreItemsAsync(unsigned int) { return nullptr; }
            virtual bool MoveCurrentTo(Platform::Object^) { return false; }
            virtual bool MoveCurrentToFirst() { return false; }
            virtual bool MoveCurrentToLast() { return false; }
            virtual bool MoveCurrentToNext() { return false; }
            virtual bool MoveCurrentToPosition(int) { return false; }
            virtual bool MoveCurrentToPrevious() { return false; }

            event wfc::VectorChangedEventHandler<Platform::Object^>^ VectorChanged
            {
                virtual wf::EventRegistrationToken add(wfc::VectorChangedEventHandler<Platform::Object^>^) { return {}; }
                virtual void remove(wf::EventRegistrationToken) {}
            }
            virtual property unsigned int Size { unsigned int get() { return m_items->Size; } }
            virtual Platform::Object^ GetAt(unsigned int index) { return m_items->GetAt(index); }
            virtual wfc::IVectorView<Platform::Object^>^ GetView() { return m_items->GetView(); }
            virtual bool IndexOf(Platform::Object^ value, unsigned int* index) { return m_items->IndexOf(value, index); }
            virtual void SetAt(unsigned int index, Platform::Object^ value) { m_items->SetAt(index, value); }
            virtual void InsertAt(unsigned int index, Platform::Object^ value) { m_items->InsertAt(index, value); }
            virtual void RemoveAt(unsigned int index) { m_items->RemoveAt(index); }
            virtual void Append(Platform::Object^ value) { m_items->Append(value); }
            virtual void RemoveAtEnd() { m_items->RemoveAtEnd(); }
            virtual void Clear() { m_items->Clear(); }
            virtual unsigned int GetMany(unsigned int startIndex, Platform::WriteOnlyArray<Platform::Object^>^ items) { return m_items->GetMany(startIndex, items); }
            virtual void ReplaceAll(const Platform::Array<Platform::Object^>^ items) { m_items->ReplaceAll(items); }
            virtual wfc::IIterator<Platform::Object^>^ First() { return m_items->First(); }

            virtual property bool CanChangeLiveSorting { bool get() { return true; } }
            virtual property bool CanChangeLiveFiltering { bool get() { return m_canChangeFilter; } }
            virtual property bool CanChangeLiveGrouping { bool get() { return false; } }
            virtual property Platform::IBox<bool>^ IsLiveSorting
            {
                Platform::IBox<bool>^ get() { return m_isLiveSort; }
                void set(Platform::IBox<bool>^ v)
                {
                    if (m_failNextIsLiveSorting)
                    {
                        m_failNextIsLiveSorting = false;
                        throw ref new Platform::FailureException(L"Simulated live sorting failure");
                    }
                    m_isLiveSort = v;
                    if (m_onSetIsLiveSorting)
                    {
                        auto callback = std::move(m_onSetIsLiveSorting);
                        callback();
                    }
                }
            }
            virtual property Platform::IBox<bool>^ IsLiveFiltering
            {
                Platform::IBox<bool>^ get() { return m_isLiveFilter; }
                void set(Platform::IBox<bool>^ v) { m_isLiveFilter = v; }
            }
            virtual property Platform::IBox<bool>^ IsLiveGrouping
            {
                Platform::IBox<bool>^ get() { return m_isLiveGroup; }
                void set(Platform::IBox<bool>^ v) { m_isLiveGroup = v; }
            }
            virtual property wfc::IObservableVector<Platform::String^>^ LiveSortingProperties { wfc::IObservableVector<Platform::String^>^ get() { return m_liveSortProps; } }
            virtual property wfc::IObservableVector<Platform::String^>^ LiveFilteringProperties { wfc::IObservableVector<Platform::String^>^ get() { return m_liveFilterProps; } }
            virtual property wfc::IObservableVector<Platform::String^>^ LiveGroupingProperties { wfc::IObservableVector<Platform::String^>^ get() { return m_liveGroupProps; } }

        internal:
            void EnableLiveFilteringAndSortingCallback(std::function<void()> callback)
            {
                m_canChangeFilter = true;
                m_isLiveFilter = false;
                m_onSetIsLiveSorting = std::move(callback);
            }

            void FailNextIsLiveSortingSet()
            {
                m_failNextIsLiveSorting = true;
            }

        private:
            bool m_canChangeFilter = false;
            bool m_failNextIsLiveSorting = false;
            std::function<void()> m_onSetIsLiveSorting;
            Platform::IBox<bool>^ m_isLiveSort;
            Platform::IBox<bool>^ m_isLiveFilter;
            Platform::IBox<bool>^ m_isLiveGroup;
            Platform::Collections::Vector<Platform::Object^>^ m_items;
            Platform::Collections::Vector<Platform::String^>^ m_liveSortProps;
            Platform::Collections::Vector<Platform::String^>^ m_liveFilterProps;
            Platform::Collections::Vector<Platform::String^>^ m_liveGroupProps;
        };

        ref class PlainFactoryCollectionView sealed : public xaml_data::ICollectionView
        {
        public:
            PlainFactoryCollectionView()
            {
                m_items = ref new Platform::Collections::Vector<Platform::Object^>();
            }

            virtual property wfc::IObservableVector<Platform::Object^>^ CollectionGroups { wfc::IObservableVector<Platform::Object^>^ get() { return nullptr; } }
            virtual property Platform::Object^ CurrentItem { Platform::Object^ get() { return nullptr; } }
            virtual property int CurrentPosition { int get() { return -1; } }
            virtual property bool HasMoreItems { bool get() { return false; } }
            virtual property bool IsCurrentAfterLast { bool get() { return true; } }
            virtual property bool IsCurrentBeforeFirst { bool get() { return true; } }
            event wf::EventHandler<Platform::Object^>^ CurrentChanged
            {
                virtual wf::EventRegistrationToken add(wf::EventHandler<Platform::Object^>^) { return {}; }
                virtual void remove(wf::EventRegistrationToken) {}
            }
            event xaml_data::CurrentChangingEventHandler^ CurrentChanging
            {
                virtual wf::EventRegistrationToken add(xaml_data::CurrentChangingEventHandler^) { return {}; }
                virtual void remove(wf::EventRegistrationToken) {}
            }
            virtual wf::IAsyncOperation<xaml_data::LoadMoreItemsResult>^ LoadMoreItemsAsync(unsigned int) { return nullptr; }
            virtual bool MoveCurrentTo(Platform::Object^) { return false; }
            virtual bool MoveCurrentToFirst() { return false; }
            virtual bool MoveCurrentToLast() { return false; }
            virtual bool MoveCurrentToNext() { return false; }
            virtual bool MoveCurrentToPosition(int) { return false; }
            virtual bool MoveCurrentToPrevious() { return false; }

            event wfc::VectorChangedEventHandler<Platform::Object^>^ VectorChanged
            {
                virtual wf::EventRegistrationToken add(wfc::VectorChangedEventHandler<Platform::Object^>^) { return {}; }
                virtual void remove(wf::EventRegistrationToken) {}
            }
            virtual property unsigned int Size { unsigned int get() { return m_items->Size; } }
            virtual Platform::Object^ GetAt(unsigned int index) { return m_items->GetAt(index); }
            virtual wfc::IVectorView<Platform::Object^>^ GetView() { return m_items->GetView(); }
            virtual bool IndexOf(Platform::Object^ value, unsigned int* index) { return m_items->IndexOf(value, index); }
            virtual void SetAt(unsigned int index, Platform::Object^ value) { m_items->SetAt(index, value); }
            virtual void InsertAt(unsigned int index, Platform::Object^ value) { m_items->InsertAt(index, value); }
            virtual void RemoveAt(unsigned int index) { m_items->RemoveAt(index); }
            virtual void Append(Platform::Object^ value) { m_items->Append(value); }
            virtual void RemoveAtEnd() { m_items->RemoveAtEnd(); }
            virtual void Clear() { m_items->Clear(); }
            virtual unsigned int GetMany(unsigned int startIndex, Platform::WriteOnlyArray<Platform::Object^>^ items) { return m_items->GetMany(startIndex, items); }
            virtual void ReplaceAll(const Platform::Array<Platform::Object^>^ items) { m_items->ReplaceAll(items); }
            virtual wfc::IIterator<Platform::Object^>^ First() { return m_items->First(); }

        private:
            Platform::Collections::Vector<Platform::Object^>^ m_items;
        };

        ref class TestCollectionViewFactorySource sealed :
            public wfc::IIterable<Platform::Object^>,
            public xaml_data::ICollectionViewFactory
        {
        public:
            TestCollectionViewFactorySource(xaml_data::ICollectionView^ view) : m_view(view)
            {
                m_items = ref new Platform::Collections::Vector<Platform::Object^>();
            }

            virtual wfc::IIterator<Platform::Object^>^ First() { return m_items->First(); }
            virtual xaml_data::ICollectionView^ CreateView() { return m_view; }

        private:
            xaml_data::ICollectionView^ m_view;
            Platform::Collections::Vector<Platform::Object^>^ m_items;
        };
    }

    void BindingIntegrationTests::CollectionViewSourceLiveShapingMirrorProperties()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto cvs = ref new CollectionViewSource();

            LOG_OUTPUT(L"Default values before Source is set: CanChangeLive* == false, IsLive* == null.");
            VERIFY_IS_NOT_NULL(CollectionViewSource::CanChangeLiveSortingProperty);
            VERIFY_IS_NOT_NULL(CollectionViewSource::CanChangeLiveFilteringProperty);
            VERIFY_IS_NOT_NULL(CollectionViewSource::CanChangeLiveGroupingProperty);
            VERIFY_IS_NOT_NULL(CollectionViewSource::IsLiveSortingProperty);
            VERIFY_IS_NOT_NULL(CollectionViewSource::IsLiveFilteringProperty);
            VERIFY_IS_NOT_NULL(CollectionViewSource::IsLiveGroupingProperty);

            VERIFY_IS_FALSE(cvs->CanChangeLiveSorting);
            VERIFY_IS_FALSE(cvs->CanChangeLiveFiltering);
            VERIFY_IS_FALSE(cvs->CanChangeLiveGrouping);
            VERIFY_IS_NULL(cvs->IsLiveSorting);
            VERIFY_IS_NULL(cvs->IsLiveFiltering);
            VERIFY_IS_NULL(cvs->IsLiveGrouping);

            LOG_OUTPUT(L"Mirror DependencyProperties are read-only.");
            VERIFY_THROWS_WINRT(cvs->SetValue(CollectionViewSource::CanChangeLiveSortingProperty, true), Platform::Exception^, L"CanChangeLiveSorting is read-only.");
            VERIFY_THROWS_WINRT(cvs->SetValue(CollectionViewSource::IsLiveSortingProperty, true), Platform::Exception^, L"IsLiveSorting is read-only.");

            LOG_OUTPUT(L"Shapeable vector source mirrors CanChangeLive* == true and IsLive* == false.");
            auto source = MakeLiveShapingSource();
            cvs->Source = source;
            VERIFY_IS_TRUE(cvs->CanChangeLiveSorting);
            VERIFY_IS_TRUE(cvs->CanChangeLiveFiltering);
            VERIFY_IS_TRUE(cvs->CanChangeLiveGrouping);
            VERIFY_IS_NOT_NULL(cvs->IsLiveSorting);
            VERIFY_IS_NOT_NULL(cvs->IsLiveFiltering);
            VERIFY_IS_NOT_NULL(cvs->IsLiveGrouping);
            VERIFY_IS_FALSE(cvs->IsLiveSorting->Value);
            VERIFY_IS_FALSE(cvs->IsLiveFiltering->Value);
            VERIFY_IS_FALSE(cvs->IsLiveGrouping->Value);

            LOG_OUTPUT(L"Toggling IsLive*Requested updates mirrored IsLive* properties.");
            cvs->IsLiveSortingRequested = true;
            cvs->IsLiveFilteringRequested = true;
            cvs->IsLiveGroupingRequested = true;
            VERIFY_IS_TRUE(cvs->IsLiveSorting->Value);
            VERIFY_IS_TRUE(cvs->IsLiveFiltering->Value);
            VERIFY_IS_TRUE(cvs->IsLiveGrouping->Value);

            cvs->IsLiveSortingRequested = false;
            cvs->IsLiveFilteringRequested = false;
            cvs->IsLiveGroupingRequested = false;
            VERIFY_IS_FALSE(cvs->IsLiveSorting->Value);
            VERIFY_IS_FALSE(cvs->IsLiveFiltering->Value);
            VERIFY_IS_FALSE(cvs->IsLiveGrouping->Value);

            LOG_OUTPUT(L"Direct changes on View's ICollectionViewLiveShaping do not flow back until the next ApplyPropertiesToView (WPF parity).");
            safe_cast<ICollectionViewLiveShaping^>(cvs->View)->IsLiveSorting = true;
            VERIFY_IS_FALSE(cvs->IsLiveSorting->Value);

            LOG_OUTPUT(L"DeferRefresh batches IsLive*Requested updates until the deferral closes.");
            {
                auto deferral = cvs->DeferRefresh();
                cvs->IsLiveSortingRequested = true;
                VERIFY_IS_FALSE(cvs->IsLiveSorting->Value);
                delete deferral;
            }
            VERIFY_IS_TRUE(cvs->IsLiveSorting->Value);

            LOG_OUTPUT(L"Clearing Source to null resets CanChangeLive* to false and IsLive* to null.");
            cvs->Source = nullptr;
            VERIFY_IS_FALSE(cvs->CanChangeLiveSorting);
            VERIFY_IS_FALSE(cvs->CanChangeLiveFiltering);
            VERIFY_IS_FALSE(cvs->CanChangeLiveGrouping);
            VERIFY_IS_NULL(cvs->IsLiveSorting);
            VERIFY_IS_NULL(cvs->IsLiveFiltering);
            VERIFY_IS_NULL(cvs->IsLiveGrouping);

            LOG_OUTPUT(L"Setting Source under DeferRefresh defers mirroring until the deferral closes.");
            {
                auto deferral = cvs->DeferRefresh();
                cvs->Source = source;
                VERIFY_IS_FALSE(cvs->CanChangeLiveSorting);
                VERIFY_IS_NULL(cvs->IsLiveSorting);
                delete deferral;
            }
            VERIFY_IS_TRUE(cvs->CanChangeLiveSorting);
            VERIFY_IS_NOT_NULL(cvs->IsLiveSorting);
            VERIFY_IS_TRUE(cvs->IsLiveSorting->Value);

            LOG_OUTPUT(L"IsSourceGrouped = true resets CanChangeLive* to false and IsLive* to null.");
            auto groupedVector = ref new Platform::Collections::Vector<Platform::Object^>();
            groupedVector->Append(source);
            cvs->Source = groupedVector;
            VERIFY_IS_TRUE(cvs->CanChangeLiveSorting);
            cvs->IsSourceGrouped = true;
            VERIFY_IS_FALSE(cvs->CanChangeLiveSorting);
            VERIFY_IS_FALSE(cvs->CanChangeLiveFiltering);
            VERIFY_IS_FALSE(cvs->CanChangeLiveGrouping);
            VERIFY_IS_NULL(cvs->IsLiveSorting);
            VERIFY_IS_NULL(cvs->IsLiveFiltering);
            VERIFY_IS_NULL(cvs->IsLiveGrouping);

            LOG_OUTPUT(L"Unshaped IVectorView resets CanChangeLive* to false and IsLive* to null.");
            cvs->IsSourceGrouped = false;
            cvs->Source = source;
            VERIFY_IS_TRUE(cvs->CanChangeLiveSorting);
            cvs->Source = source->GetView();
            VERIFY_IS_FALSE(cvs->CanChangeLiveSorting);
            VERIFY_IS_FALSE(cvs->CanChangeLiveFiltering);
            VERIFY_IS_FALSE(cvs->CanChangeLiveGrouping);
            VERIFY_IS_NULL(cvs->IsLiveSorting);
            VERIFY_IS_NULL(cvs->IsLiveFiltering);
            VERIFY_IS_NULL(cvs->IsLiveGrouping);
        });
    }

    void BindingIntegrationTests::CollectionViewSourceLiveShapingMirrorCustomFactoryViews()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto cvs = ref new CollectionViewSource();

            LOG_OUTPUT(L"Custom ICollectionViewFactory view with ICollectionViewShaping and partial ICollectionViewLiveShaping.");
            auto partialView = ref new PartialLiveShapingView(
                true, false,     // CanChangeLiveSorting = true, IsLiveSorting = false
                false, nullptr,  // CanChangeLiveFiltering = false, IsLiveFiltering = null
                false, true);    // CanChangeLiveGrouping = false, IsLiveGrouping = true (always-live)
            cvs->Source = ref new TestCollectionViewFactorySource(partialView);

            VERIFY_IS_TRUE(cvs->CanChangeLiveSorting);
            VERIFY_IS_FALSE(cvs->CanChangeLiveFiltering);
            VERIFY_IS_FALSE(cvs->CanChangeLiveGrouping);
            VERIFY_IS_NOT_NULL(cvs->IsLiveSorting);
            VERIFY_IS_FALSE(cvs->IsLiveSorting->Value);
            VERIFY_IS_NULL(cvs->IsLiveFiltering);
            VERIFY_IS_NOT_NULL(cvs->IsLiveGrouping);
            VERIFY_IS_TRUE(cvs->IsLiveGrouping->Value);

            cvs->IsLiveSortingRequested = true;
            cvs->IsLiveFilteringRequested = true;
            cvs->IsLiveGroupingRequested = false;
            VERIFY_IS_TRUE(cvs->IsLiveSorting->Value);
            VERIFY_IS_NULL(cvs->IsLiveFiltering);
            VERIFY_IS_TRUE(cvs->IsLiveGrouping->Value);

            LOG_OUTPUT(L"Custom ICollectionViewFactory view with ICollectionViewLiveShaping only (no ICollectionViewShaping).");
            auto liveOnlyView = ref new LiveOnlyCollectionView();
            cvs->IsLiveSortingRequested = false;
            cvs->Source = ref new TestCollectionViewFactorySource(liveOnlyView);
            VERIFY_IS_TRUE(cvs->CanChangeLiveSorting);
            VERIFY_IS_FALSE(cvs->CanChangeLiveFiltering);
            VERIFY_IS_FALSE(cvs->CanChangeLiveGrouping);
            VERIFY_IS_NOT_NULL(cvs->IsLiveSorting);
            VERIFY_IS_FALSE(cvs->IsLiveSorting->Value);
            VERIFY_IS_NULL(cvs->IsLiveFiltering);
            VERIFY_IS_NOT_NULL(cvs->IsLiveGrouping);
            VERIFY_IS_TRUE(cvs->IsLiveGrouping->Value);

            cvs->IsLiveSortingRequested = true;
            VERIFY_IS_TRUE(cvs->IsLiveSorting->Value);

            {
                auto deferral = cvs->DeferRefresh();
                cvs->IsLiveSortingRequested = false;
                VERIFY_IS_TRUE(cvs->IsLiveSorting->Value);
                delete deferral;
            }
            VERIFY_IS_FALSE(cvs->IsLiveSorting->Value);

            LOG_OUTPUT(L"Custom ICollectionViewFactory view without ICollectionViewLiveShaping resets to false / null.");
            cvs->Source = ref new TestCollectionViewFactorySource(ref new PlainFactoryCollectionView());
            VERIFY_IS_FALSE(cvs->CanChangeLiveSorting);
            VERIFY_IS_FALSE(cvs->CanChangeLiveFiltering);
            VERIFY_IS_FALSE(cvs->CanChangeLiveGrouping);
            VERIFY_IS_NULL(cvs->IsLiveSorting);
            VERIFY_IS_NULL(cvs->IsLiveFiltering);
            VERIFY_IS_NULL(cvs->IsLiveGrouping);
        });
    }

    void BindingIntegrationTests::CollectionViewSourceLiveShapingMirrorBindingAndNotifications()
    {
        TestCleanupWrapper cleanup;
        CollectionViewSource^ cvs = nullptr;
        CheckBox^ canChangeCheck = nullptr;
        ContentControl^ isLiveHost = nullptr;
        int canChangeNotifications = 0;
        int isLiveNotifications = 0;
        int64 canChangeToken = 0;
        int64 isLiveToken = 0;

        RunOnUIThread([&]()
        {
            Platform::String^ xamlString =
                L"<StackPanel x:Name='Host' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <StackPanel.Tag>"
                L"    <CollectionViewSource />"
                L"  </StackPanel.Tag>"
                L"  <CheckBox x:Name='CanChangeCheck' IsChecked='{Binding Tag.CanChangeLiveSorting, ElementName=Host}' />"
                L"  <ContentControl x:Name='IsLiveHost' Content='{Binding Tag.IsLiveSorting, ElementName=Host}' />"
                L"</StackPanel>";

            auto panel = safe_cast<StackPanel^>(XamlReader::Load(xamlString));
            TestServices::WindowHelper->WindowContent = panel;
            cvs = safe_cast<CollectionViewSource^>(panel->Tag);
            canChangeCheck = safe_cast<CheckBox^>(panel->FindName(L"CanChangeCheck"));
            isLiveHost = safe_cast<ContentControl^>(panel->FindName(L"IsLiveHost"));

            canChangeToken = cvs->RegisterPropertyChangedCallback(
                CollectionViewSource::CanChangeLiveSortingProperty,
                ref new DependencyPropertyChangedCallback([&](DependencyObject^, DependencyProperty^) { ++canChangeNotifications; }));
            isLiveToken = cvs->RegisterPropertyChangedCallback(
                CollectionViewSource::IsLiveSortingProperty,
                ref new DependencyPropertyChangedCallback([&](DependencyObject^, DependencyProperty^) { ++isLiveNotifications; }));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(canChangeCheck->IsChecked);
            VERIFY_IS_FALSE(canChangeCheck->IsChecked->Value);
            VERIFY_IS_NULL(isLiveHost->Content);

            cvs->Source = MakeLiveShapingSource();
            VERIFY_ARE_EQUAL(1, canChangeNotifications);
            VERIFY_ARE_EQUAL(1, isLiveNotifications);
            VERIFY_IS_TRUE(canChangeCheck->IsChecked->Value);
            VERIFY_IS_NOT_NULL(isLiveHost->Content);
            VERIFY_IS_FALSE(safe_cast<Platform::IBox<bool>^>(isLiveHost->Content)->Value);

            cvs->IsLiveSortingRequested = true;
            VERIFY_ARE_EQUAL(1, canChangeNotifications);
            VERIFY_ARE_EQUAL(2, isLiveNotifications);
            VERIFY_IS_TRUE(safe_cast<Platform::IBox<bool>^>(isLiveHost->Content)->Value);

            cvs->Source = nullptr;
            VERIFY_ARE_EQUAL(2, canChangeNotifications);
            VERIFY_ARE_EQUAL(3, isLiveNotifications);
            VERIFY_IS_FALSE(canChangeCheck->IsChecked->Value);
            VERIFY_IS_NULL(isLiveHost->Content);

            cvs->UnregisterPropertyChangedCallback(CollectionViewSource::CanChangeLiveSortingProperty, canChangeToken);
            cvs->UnregisterPropertyChangedCallback(CollectionViewSource::IsLiveSortingProperty, isLiveToken);
        });
    }

    void BindingIntegrationTests::CollectionViewSourceLiveShapingMirrorReentrancy()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            LOG_OUTPUT(L"1. Clearing Source inside a CanChangeLiveSorting callback during initial attachment leaves View null and all mirrors default.");
            {
                auto cvs = ref new CollectionViewSource();
                bool clearedInCallback = false;
                const int64 token = cvs->RegisterPropertyChangedCallback(
                    CollectionViewSource::CanChangeLiveSortingProperty,
                    ref new DependencyPropertyChangedCallback([&](DependencyObject^, DependencyProperty^)
                    {
                        if (!clearedInCallback && cvs->CanChangeLiveSorting)
                        {
                            clearedInCallback = true;
                            cvs->Source = nullptr;
                        }
                    }));

                cvs->Source = MakeLiveShapingSource();
                VERIFY_IS_TRUE(clearedInCallback);
                VERIFY_IS_NULL(cvs->View);
                VERIFY_IS_FALSE(cvs->CanChangeLiveSorting);
                VERIFY_IS_FALSE(cvs->CanChangeLiveFiltering);
                VERIFY_IS_FALSE(cvs->CanChangeLiveGrouping);
                VERIFY_IS_NULL(cvs->IsLiveSorting);
                VERIFY_IS_NULL(cvs->IsLiveFiltering);
                VERIFY_IS_NULL(cvs->IsLiveGrouping);

                cvs->UnregisterPropertyChangedCallback(CollectionViewSource::CanChangeLiveSortingProperty, token);

                // Subsequent attach and reset still work (m_hasLiveShapingMirrorValues is not stale).
                cvs->Source = MakeLiveShapingSource();
                VERIFY_IS_NOT_NULL(cvs->View);
                VERIFY_IS_TRUE(cvs->CanChangeLiveSorting);
                cvs->Source = nullptr;
                VERIFY_IS_NULL(cvs->View);
                VERIFY_IS_FALSE(cvs->CanChangeLiveSorting);
                VERIFY_IS_NULL(cvs->IsLiveSorting);
            }

            LOG_OUTPUT(L"2. Toggling IsLiveSortingRequested inside a CanChangeLiveSorting callback during Source reset does not re-mirror the outgoing view.");
            {
                auto cvs = ref new CollectionViewSource();
                cvs->Source = MakeLiveShapingSource();
                VERIFY_IS_NOT_NULL(cvs->View);
                VERIFY_IS_TRUE(cvs->CanChangeLiveSorting);

                bool toggledInCallback = false;
                const int64 token = cvs->RegisterPropertyChangedCallback(
                    CollectionViewSource::CanChangeLiveSortingProperty,
                    ref new DependencyPropertyChangedCallback([&](DependencyObject^, DependencyProperty^)
                    {
                        if (!toggledInCallback && !cvs->CanChangeLiveSorting)
                        {
                            toggledInCallback = true;
                            cvs->IsLiveSortingRequested = true;
                        }
                    }));

                cvs->Source = nullptr;
                VERIFY_IS_TRUE(toggledInCallback);
                VERIFY_IS_NULL(cvs->View);
                VERIFY_IS_TRUE(cvs->IsLiveSortingRequested);
                VERIFY_IS_FALSE(cvs->CanChangeLiveSorting);
                VERIFY_IS_FALSE(cvs->CanChangeLiveFiltering);
                VERIFY_IS_FALSE(cvs->CanChangeLiveGrouping);
                VERIFY_IS_NULL(cvs->IsLiveSorting);
                VERIFY_IS_NULL(cvs->IsLiveFiltering);
                VERIFY_IS_NULL(cvs->IsLiveGrouping);

                cvs->UnregisterPropertyChangedCallback(CollectionViewSource::CanChangeLiveSortingProperty, token);
            }

            LOG_OUTPUT(L"3. Toggling IsLiveSortingRequested inside a CanChangeLiveSorting callback during live-only view attach replays on the new view.");
            {
                auto cvs = ref new CollectionViewSource();
                bool toggledInCallback = false;
                const int64 token = cvs->RegisterPropertyChangedCallback(
                    CollectionViewSource::CanChangeLiveSortingProperty,
                    ref new DependencyPropertyChangedCallback([&](DependencyObject^, DependencyProperty^)
                    {
                        if (!toggledInCallback && cvs->CanChangeLiveSorting)
                        {
                            toggledInCallback = true;
                            cvs->IsLiveSortingRequested = true;
                        }
                    }));

                auto liveOnlyView = ref new LiveOnlyCollectionView();
                cvs->Source = ref new TestCollectionViewFactorySource(liveOnlyView);
                VERIFY_IS_TRUE(toggledInCallback);
                VERIFY_IS_NOT_NULL(cvs->View);
                VERIFY_IS_TRUE(cvs->CanChangeLiveSorting);
                VERIFY_IS_NOT_NULL(cvs->IsLiveSorting);
                VERIFY_IS_TRUE(cvs->IsLiveSorting->Value);
                VERIFY_IS_NOT_NULL(liveOnlyView->IsLiveSorting);
                VERIFY_IS_TRUE(liveOnlyView->IsLiveSorting->Value);

                cvs->UnregisterPropertyChangedCallback(CollectionViewSource::CanChangeLiveSortingProperty, token);
            }

            LOG_OUTPUT(L"4. Toggling IsLiveFilteringRequested inside a live-only view's IsLiveSorting setter during attach is replayed instead of overwritten.");
            {
                auto cvs = ref new CollectionViewSource();
                auto liveOnlyView = ref new LiveOnlyCollectionView();
                bool toggledInSetter = false;
                liveOnlyView->EnableLiveFilteringAndSortingCallback([&]()
                {
                    toggledInSetter = true;
                    cvs->IsLiveFilteringRequested = true;
                });

                cvs->Source = ref new TestCollectionViewFactorySource(liveOnlyView);
                VERIFY_IS_TRUE(toggledInSetter);
                VERIFY_IS_NOT_NULL(cvs->View);
                VERIFY_IS_TRUE(cvs->CanChangeLiveFiltering);
                VERIFY_IS_NOT_NULL(cvs->IsLiveFiltering);
                VERIFY_IS_TRUE(cvs->IsLiveFiltering->Value);
                VERIFY_IS_NOT_NULL(liveOnlyView->IsLiveFiltering);
                VERIFY_IS_TRUE(liveOnlyView->IsLiveFiltering->Value);
            }
        });
    }

    void BindingIntegrationTests::CollectionViewSourceLiveShapingMirrorLiveOnlyCopyAndRefresh()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            LOG_OUTPUT(L"1. Attaching a live-only factory view writes CVS live-shaping settings where CanChangeLive* is true and preserves non-changeable features.");
            {
                auto cvs = ref new CollectionViewSource();
                cvs->LiveSortingProperties->Append(L"Name");
                cvs->LiveGroupingProperties->Append(L"IgnoredGroup");

                auto liveOnlyView = ref new LiveOnlyCollectionView();
                liveOnlyView->IsLiveSorting = true;
                liveOnlyView->LiveSortingProperties->Append(L"PreExisting");
                liveOnlyView->LiveGroupingProperties->Append(L"GroupProp");

                cvs->Source = ref new TestCollectionViewFactorySource(liveOnlyView);
                VERIFY_IS_NOT_NULL(liveOnlyView->IsLiveSorting);
                VERIFY_IS_FALSE(liveOnlyView->IsLiveSorting->Value);
                VERIFY_ARE_EQUAL(0u, liveOnlyView->LiveSortingProperties->Size);
                VERIFY_IS_NOT_NULL(liveOnlyView->IsLiveGrouping);
                VERIFY_IS_TRUE(liveOnlyView->IsLiveGrouping->Value);
                VERIFY_ARE_EQUAL(1u, liveOnlyView->LiveGroupingProperties->Size);
                VERIFY_ARE_EQUAL(Platform::StringReference(L"GroupProp"), liveOnlyView->LiveGroupingProperties->GetAt(0));
                VERIFY_IS_FALSE(cvs->IsLiveSorting->Value);
                VERIFY_IS_TRUE(cvs->IsLiveGrouping->Value);

                cvs->IsLiveSortingRequested = true;
                auto liveOnlyView2 = ref new LiveOnlyCollectionView();
                liveOnlyView2->LiveSortingProperties->Append(L"Old");
                cvs->Source = ref new TestCollectionViewFactorySource(liveOnlyView2);
                VERIFY_IS_TRUE(liveOnlyView2->IsLiveSorting->Value);
                VERIFY_ARE_EQUAL(1u, liveOnlyView2->LiveSortingProperties->Size);
                VERIFY_ARE_EQUAL(Platform::StringReference(L"Name"), liveOnlyView2->LiveSortingProperties->GetAt(0));
                VERIFY_IS_TRUE(cvs->IsLiveSorting->Value);
            }

            LOG_OUTPUT(L"2. Initial copy failure on a live-only factory view fails Source assignment cleanly without stale mirrors.");
            {
                auto cvs = ref new CollectionViewSource();
                auto failingView = ref new LiveOnlyCollectionView();
                failingView->FailNextIsLiveSortingSet();

                bool threw = false;
                try
                {
                    cvs->Source = ref new TestCollectionViewFactorySource(failingView);
                }
                catch (Platform::FailureException^)
                {
                    threw = true;
                }
                VERIFY_IS_TRUE(threw);
                VERIFY_IS_NULL(cvs->View);
                VERIFY_IS_FALSE(cvs->CanChangeLiveSorting);
                VERIFY_IS_FALSE(cvs->CanChangeLiveFiltering);
                VERIFY_IS_FALSE(cvs->CanChangeLiveGrouping);
                VERIFY_IS_NULL(cvs->IsLiveSorting);
                VERIFY_IS_NULL(cvs->IsLiveFiltering);
                VERIFY_IS_NULL(cvs->IsLiveGrouping);
            }

            LOG_OUTPUT(L"3. Failed live-shaping copy after attach is retried by CollectionViewSource::Refresh.");
            {
                auto cvs = ref new CollectionViewSource();
                auto liveOnlyView = ref new LiveOnlyCollectionView();
                cvs->Source = ref new TestCollectionViewFactorySource(liveOnlyView);
                VERIFY_IS_FALSE(cvs->IsLiveSorting->Value);

                liveOnlyView->FailNextIsLiveSortingSet();
                bool threw = false;
                try
                {
                    cvs->IsLiveSortingRequested = true;
                }
                catch (Platform::FailureException^)
                {
                    threw = true;
                }
                VERIFY_IS_TRUE(threw);
                VERIFY_IS_FALSE(liveOnlyView->IsLiveSorting->Value);
                VERIFY_IS_FALSE(cvs->IsLiveSorting->Value);

                cvs->Refresh();
                VERIFY_IS_TRUE(liveOnlyView->IsLiveSorting->Value);
                VERIFY_IS_TRUE(cvs->IsLiveSorting->Value);
            }
        });
    }

    void BindingIntegrationTests::VerifyBoolToVisibilityConverter()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto bindingTarget = ref new TextBox;
            auto bindingSource = ref new ToggleSwitch;

            auto binding = ref new Binding;
            binding->Path = ref new PropertyPath(L"IsOn");
            binding->Mode = BindingMode::TwoWay;
            binding->Source = bindingSource;

            bindingTarget->SetBinding(TextBox::VisibilityProperty, binding);

            bindingSource->IsOn = true;
            VERIFY_ARE_EQUAL(Visibility::Visible, bindingTarget->Visibility, L"Invalid value of target property after changing source");

            bindingSource->IsOn = false;
            VERIFY_ARE_EQUAL(Visibility::Collapsed, bindingTarget->Visibility, L"Invalid value of target property after changing source");

            bindingTarget->Visibility = Visibility::Visible;
            VERIFY_ARE_EQUAL(true, bindingSource->IsOn, L"Invalid value of source property after changing target");

            bindingTarget->Visibility = Visibility::Collapsed;
            VERIFY_ARE_EQUAL(false, bindingSource->IsOn, L"Invalid value of source property after changing target");
        });
    }

    void BindingIntegrationTests::VerifyBoolToVisibilityConverterWithINPCDataSource()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            auto dataSource = ref new InpcDataSource;
            dataSource->BooleanProperty = true;

            auto bindingTarget = ref new TextBox;

            bindingTarget->DataContext = dataSource;

            auto binding = ref new Binding;
            binding->Path = ref new PropertyPath(L"BooleanProperty");
            binding->Mode = BindingMode::TwoWay;

            bindingTarget->SetBinding(TextBox::VisibilityProperty, binding);

            dataSource->BooleanProperty = true;
            VERIFY_ARE_EQUAL(Visibility::Visible, bindingTarget->Visibility, L"Invalid value of target property after changing source");

            dataSource->BooleanProperty = false;
            VERIFY_ARE_EQUAL(Visibility::Collapsed, bindingTarget->Visibility, L"Invalid value of target property after changing source");

            bindingTarget->Visibility = Visibility::Visible;
            VERIFY_ARE_EQUAL(true, dataSource->BooleanProperty, L"Invalid value of source property after changing target");

            bindingTarget->Visibility = Visibility::Collapsed;
            VERIFY_ARE_EQUAL(false, dataSource->BooleanProperty, L"Invalid value of source property after changing target");
        });
    }

    void BindingIntegrationTests::VerifyCanUseBoolToVisibilityConverterWithMarkup()
    {
        TestCleanupWrapper cleanup;

        StackPanel^ rootStackPanel;
        xaml_controls::ToggleSwitch^ bindingSource;
        xaml_shapes::Rectangle^ bindingTarget;

        RunOnUIThread([&]()
        {
            Platform::String^ xamlString =
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <ToggleSwitch x:Name='m_switch' />"
                L"  <Rectangle Height='50' Width='50' Fill='Red' Visibility='{Binding IsOn, ElementName=m_switch, Mode=TwoWay}' />"
                L"</StackPanel>";
            rootStackPanel = safe_cast<StackPanel^>(XamlReader::Load(xamlString));
            bindingSource = safe_cast<xaml_controls::ToggleSwitch^>(rootStackPanel->Children->GetAt(0));
            bindingTarget = safe_cast<xaml_shapes::Rectangle^>(rootStackPanel->Children->GetAt(1));

            TestServices::WindowHelper->WindowContent = rootStackPanel;
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            bindingSource->IsOn = true;
            VERIFY_ARE_EQUAL(Visibility::Visible, bindingTarget->Visibility, L"Invalid value of target property after changing source");

            bindingSource->IsOn = false;
            VERIFY_ARE_EQUAL(Visibility::Collapsed, bindingTarget->Visibility, L"Invalid value of target property after changing source");

            bindingTarget->Visibility = Visibility::Visible;
            VERIFY_ARE_EQUAL(true, bindingSource->IsOn, L"Invalid value of source property after changing target");

            bindingTarget->Visibility = Visibility::Collapsed;
            VERIFY_ARE_EQUAL(false, bindingSource->IsOn, L"Invalid value of source property after changing target");
        });
    }

    template <typename TClassUnderTest>
    static void BindingWorksAfterValueCoercionHelper()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            TClassUnderTest^ rangebase = ref new TClassUnderTest;

            auto dataSource = ref new InpcDataSource;
            dataSource->DoubleProperty = 0.0;

            rangebase->DataContext = dataSource;

            auto binding = ref new Binding;
            binding->Path = ref new PropertyPath(L"DoubleProperty");
            binding->Mode = BindingMode::OneWay;

            rangebase->Minimum = 0.0;
            rangebase->SetBinding(RangeBase::ValueProperty, binding);
            rangebase->Maximum = 10.0;

            // trigger value coercion
            rangebase->Minimum = 5.0;
            VERIFY_ARE_EQUAL(5.0, rangebase->Value);

            // binding expression still works
            dataSource->DoubleProperty = 7.0;
            VERIFY_ARE_EQUAL(7.0, rangebase->Value);
        });
    }

    void BindingIntegrationTests::BindingWorksAfterValueCoercion()
    {
        BindingWorksAfterValueCoercionHelper<xaml_controls::ProgressBar>();
        BindingWorksAfterValueCoercionHelper<xaml_controls::Slider>();
    }

    template <typename TClassUnderTest>
    static void BindingWorksAfterMaximumCoercionHelper()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            TClassUnderTest^ rangebase = ref new TClassUnderTest;

            auto dataSource = ref new InpcDataSource;
            dataSource->DoubleProperty = 10.0;

            rangebase->DataContext = dataSource;

            auto binding = ref new Binding;
            binding->Path = ref new PropertyPath(L"DoubleProperty");
            binding->Mode = BindingMode::OneWay;

            rangebase->Minimum = 0.0;
            rangebase->Value = 10.0;
            rangebase->SetBinding(RangeBase::MaximumProperty, binding);

            // trigger value and maximum coercion.  also, maximum is updated
            rangebase->Minimum = 11.0;
            VERIFY_ARE_EQUAL(11.0, rangebase->Value);
            VERIFY_ARE_EQUAL(11.0, rangebase->Maximum);

            rangebase->Minimum = 0.0;

            // binding on max still works
            dataSource->DoubleProperty = 13.0;
            VERIFY_ARE_EQUAL(13.0, rangebase->Maximum);
        });
    }

    void BindingIntegrationTests::BindingWorksAfterMaximumCoercion()
    {
        BindingWorksAfterMaximumCoercionHelper<xaml_controls::ProgressBar>();
        BindingWorksAfterMaximumCoercionHelper<xaml_controls::Slider>();
    }

    void BindingIntegrationTests::VerifyFallbackValueCanUseThemeResource()
    {
        TestCleanupWrapper cleanup;

        StackPanel^ rootStackPanel;
        xaml_controls::ToggleSwitch^ bindingSource;
        xaml_shapes::Rectangle^ bindingTarget;

        RunOnUIThread([&]()
        {
            Platform::String^ xamlString =
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <StackPanel.Resources>"
                L"    <ResourceDictionary>"
                L"      <ResourceDictionary.ThemeDictionaries>"
                L"        <ResourceDictionary x:Key='Default'>"
                L"          <SolidColorBrush x:Key='DefaultFillBrush' Color='Gold' />"
                L"        </ResourceDictionary>"
                L"        <ResourceDictionary x:Key='Dark'>"
                L"          <SolidColorBrush x:Key='DefaultFillBrush' Color='Blue' />"
                L"        </ResourceDictionary>"
                L"      </ResourceDictionary.ThemeDictionaries>"
                L"    </ResourceDictionary>"
                L"  </StackPanel.Resources>"
                L"  <ToggleSwitch x:Name='m_switch' />"
                L"  <Rectangle Height='50' Width='50' Fill='{Binding FooBarProperty,ElementName=m_switch,FallbackValue={ThemeResource DefaultFillBrush},Mode=OneWay}' />"
                L"</StackPanel>";
            rootStackPanel = safe_cast<StackPanel^>(XamlReader::Load(xamlString));
            bindingSource = safe_cast<xaml_controls::ToggleSwitch^>(rootStackPanel->Children->GetAt(0));
            bindingTarget = safe_cast<xaml_shapes::Rectangle^>(rootStackPanel->Children->GetAt(1));
            rootStackPanel->RequestedTheme = xaml::ElementTheme::Light;

            TestServices::WindowHelper->WindowContent = rootStackPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(Microsoft::UI::Colors::Gold, safe_cast<xaml_media::SolidColorBrush^>(bindingTarget->Fill)->Color);
        });

        LOG_OUTPUT(L"Changing theme to dark");
        RunOnUIThread([&]()
        {
            rootStackPanel->RequestedTheme = xaml::ElementTheme::Dark;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(Microsoft::UI::Colors::Blue, safe_cast<xaml_media::SolidColorBrush^>(bindingTarget->Fill)->Color);
        });
    }

    void BindingIntegrationTests::VerifyTargetNullValueCanUseThemeResource()
    {
        TestCleanupWrapper cleanup;

        StackPanel^ rootStackPanel;
        xaml_controls::ToggleSwitch^ bindingSource;
        xaml_shapes::Rectangle^ bindingTarget;

        RunOnUIThread([&]()
        {
            Platform::String^ xamlString =
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <StackPanel.Resources>"
                L"    <ResourceDictionary>"
                L"      <ResourceDictionary.ThemeDictionaries>"
                L"        <ResourceDictionary x:Key='Default'>"
                L"          <SolidColorBrush x:Key='DefaultFillBrush' Color='Gold' />"
                L"        </ResourceDictionary>"
                L"        <ResourceDictionary x:Key='Dark'>"
                L"          <SolidColorBrush x:Key='DefaultFillBrush' Color='Blue' />"
                L"        </ResourceDictionary>"
                L"      </ResourceDictionary.ThemeDictionaries>"
                L"    </ResourceDictionary>"
                L"  </StackPanel.Resources>"
                L"  <ToggleSwitch x:Name='m_switch' />"
                L"  <Rectangle Height='50' Width='50' Fill='{Binding Tag,ElementName=m_switch,TargetNullValue={ThemeResource DefaultFillBrush},Mode=OneWay}' />"
                L"</StackPanel>";
            rootStackPanel = safe_cast<StackPanel^>(XamlReader::Load(xamlString));
            bindingSource = safe_cast<xaml_controls::ToggleSwitch^>(rootStackPanel->Children->GetAt(0));
            bindingTarget = safe_cast<xaml_shapes::Rectangle^>(rootStackPanel->Children->GetAt(1));
            rootStackPanel->RequestedTheme = xaml::ElementTheme::Light;

            TestServices::WindowHelper->WindowContent = rootStackPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(Microsoft::UI::Colors::Gold, safe_cast<xaml_media::SolidColorBrush^>(bindingTarget->Fill)->Color);
        });

        LOG_OUTPUT(L"Changing theme to dark");
        RunOnUIThread([&]()
        {
            rootStackPanel->RequestedTheme = xaml::ElementTheme::Dark;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(Microsoft::UI::Colors::Blue, safe_cast<xaml_media::SolidColorBrush^>(bindingTarget->Fill)->Color);
        });
    }

    void BindingIntegrationTests::VerifyBindingRefreshCountOnThemeChange()
    {
        TestCleanupWrapper cleanup;

        StackPanel^ rootStackPanel;
        xaml_controls::ToggleSwitch^ bindingSource;
        xaml_shapes::Rectangle^ bindingTarget;

        // Map of Rectangle's Name to tuple of DP change count, callback token, and the original Rectangle
        std::map<const wchar_t*,std::tuple<int, long long, xaml_shapes::Rectangle^>> propertyChangedCallbackResults;

        // Callbacks are hooked up after tree is made live, so this is the "initial" state before we start flipping the Theme
        // Remarks:
        // 1. m_oneTimeRect seems to pick up the Dark theme initially, and since it's a OneTime binding it will never update
        // Element x:Name, Fill color, DP change count
        std::vector<std::tuple<Platform::String^, ::Windows::UI::Color, int>> expectedValuesPre;
        expectedValuesPre.emplace_back(Platform::StringReference(L"m_targetNullValueRect"), Microsoft::UI::Colors::Gold, 1);
        expectedValuesPre.emplace_back(Platform::StringReference(L"m_fallbackValueRect"), Microsoft::UI::Colors::Gold, 0);
        expectedValuesPre.emplace_back(Platform::StringReference(L"m_oneTimeRect"), Microsoft::UI::Colors::Blue, 0);
        expectedValuesPre.emplace_back(Platform::StringReference(L"m_regularBindingRect"), Microsoft::UI::Colors::Red, 1);
        expectedValuesPre.emplace_back(Platform::StringReference(L"m_noThemeResourceBindingRect"), Microsoft::UI::Colors::Red, 1);

        // State after Theme has changed from Light to Dark
        // Element x:Name, Fill color, DP change count
        std::vector<std::tuple<Platform::String^, ::Windows::UI::Color, int>> expectedValuesPost;
        expectedValuesPost.emplace_back(Platform::StringReference(L"m_targetNullValueRect"), Microsoft::UI::Colors::Blue, 2);
        expectedValuesPost.emplace_back(Platform::StringReference(L"m_fallbackValueRect"), Microsoft::UI::Colors::Blue, 1);
        expectedValuesPost.emplace_back(Platform::StringReference(L"m_oneTimeRect"), Microsoft::UI::Colors::Blue, 0);
        expectedValuesPost.emplace_back(Platform::StringReference(L"m_regularBindingRect"), Microsoft::UI::Colors::Red, 1);
        expectedValuesPost.emplace_back(Platform::StringReference(L"m_noThemeResourceBindingRect"), Microsoft::UI::Colors::Red, 1);

        // State after Theme has changed from Dark to Light
        // Element x:Name, Fill color, DP change count
        std::vector<std::tuple<Platform::String^, ::Windows::UI::Color, int>> expectedValuesPostPost;
        expectedValuesPostPost.emplace_back(Platform::StringReference(L"m_targetNullValueRect"), Microsoft::UI::Colors::Gold, 3);
        expectedValuesPostPost.emplace_back(Platform::StringReference(L"m_fallbackValueRect"), Microsoft::UI::Colors::Gold, 2);
        expectedValuesPostPost.emplace_back(Platform::StringReference(L"m_oneTimeRect"), Microsoft::UI::Colors::Blue, 0);
        expectedValuesPostPost.emplace_back(Platform::StringReference(L"m_regularBindingRect"), Microsoft::UI::Colors::Red, 1);
        expectedValuesPostPost.emplace_back(Platform::StringReference(L"m_noThemeResourceBindingRect"), Microsoft::UI::Colors::Red, 1);

        auto verificationHelper = [&](std::vector<std::tuple<Platform::String^, ::Windows::UI::Color, int>> expectedValues)
        {
            RunOnUIThread([&]()
            {
                for (const auto& expectedValue : expectedValues)
                {
                    auto rectName = std::get<0>(expectedValue);
                    LOG_OUTPUT(L"Checking rectangle \'%s\'", rectName->Data());

                    auto rectangle = safe_cast<xaml_shapes::Rectangle^>(rootStackPanel->FindName(rectName));
                    auto callbackResult = propertyChangedCallbackResults.find(rectangle->Name->Data());
                    VERIFY_IS_TRUE(callbackResult != propertyChangedCallbackResults.end());

                    VERIFY_ARE_EQUAL(std::get<1>(expectedValue), safe_cast<xaml_media::SolidColorBrush^>(rectangle->Fill)->Color);
                    VERIFY_ARE_EQUAL(std::get<2>(expectedValue), std::get<0>(callbackResult->second));
                }
            });
        };

        RunOnUIThread([&]()
        {
            Platform::String^ xamlString =
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"   xmlns:local='using:Tests.Native.External.Framework'>"
                L"  <StackPanel.Resources>"
                L"    <ResourceDictionary>"
                L"      <ResourceDictionary.ThemeDictionaries>"
                L"        <ResourceDictionary x:Key='Default'>"
                L"          <SolidColorBrush x:Key='DefaultFillBrush' Color='Gold' />"
                L"        </ResourceDictionary>"
                L"        <ResourceDictionary x:Key='Dark'>"
                L"          <SolidColorBrush x:Key='DefaultFillBrush' Color='Blue' />"
                L"        </ResourceDictionary>"
                L"      </ResourceDictionary.ThemeDictionaries>"
                L"      <local:IdentityConverter x:Name='IdentityConverter' />"
                L"    </ResourceDictionary>"
                L"  </StackPanel.Resources>"
                L"  <ToggleSwitch x:Name='m_emptyTag' />"
                L"  <ToggleSwitch x:Name='m_tag' Tag='Red'/>"
                L"  <Rectangle x:Name='m_targetNullValueRect' Height='50' Width='50' Fill='{Binding Tag,ElementName=m_emptyTag,TargetNullValue={ThemeResource DefaultFillBrush},Mode=OneWay,Converter={StaticResource IdentityConverter}}' />"
                L"  <Rectangle x:Name='m_fallbackValueRect' Height='50' Width='50' Fill='{Binding FooBarProperty,ElementName=m_emptyTag,FallbackValue={ThemeResource DefaultFillBrush},Mode=OneWay,Converter={StaticResource IdentityConverter}}' />"
                L"  <Rectangle x:Name='m_oneTimeRect' Height='50' Width='50' Fill='{Binding FooBarProperty,ElementName=m_emptyTag,FallbackValue={ThemeResource DefaultFillBrush},Mode=OneTime,Converter={StaticResource IdentityConverter}}' />"
                L"  <Rectangle x:Name='m_regularBindingRect' Height='50' Width='50' Fill='{Binding Tag,ElementName=m_tag,FallbackValue={ThemeResource DefaultFillBrush},Mode=OneWay,Converter={StaticResource IdentityConverter}}' />"
                L"  <Rectangle x:Name='m_noThemeResourceBindingRect' Height='50' Width='50' Fill='{Binding Tag,ElementName=m_tag,Mode=OneWay,Converter={StaticResource IdentityConverter}}' />"
                L"</StackPanel>";
            rootStackPanel = safe_cast<StackPanel^>(XamlReader::Load(xamlString));
            rootStackPanel->RequestedTheme = xaml::ElementTheme::Light;

            TestServices::WindowHelper->WindowContent = rootStackPanel;

            // Set up DP change notification handlers on each Rectangle
            for (auto& expectedValue : expectedValuesPre)
            {
                auto rectName = std::get<0>(expectedValue);
                LOG_OUTPUT(L"Registering DP callback for Fill property on rectangle \'%s\'", rectName->Data());

                auto rectangle = safe_cast<xaml_shapes::Rectangle^>(rootStackPanel->FindName(rectName));
                auto token = rectangle->RegisterPropertyChangedCallback(xaml_shapes::Shape::FillProperty,
                    ref new DependencyPropertyChangedCallback([&](DependencyObject^ sender, DependencyProperty^ prop)
                    {
                        auto result = propertyChangedCallbackResults.find(safe_cast<xaml_shapes::Rectangle^>(sender)->Name->Data());
                        VERIFY_IS_TRUE(result != propertyChangedCallbackResults.end());

                        std::get<0>(result->second) += 1;
                    }));

                propertyChangedCallbackResults.emplace(rectangle->Name->Data(), std::make_tuple(0, token, rectangle));
            }

        });
        TestServices::WindowHelper->WaitForIdle();

        verificationHelper(expectedValuesPre);

        LOG_OUTPUT(L"Changing theme to dark");
        RunOnUIThread([&]()
        {
            rootStackPanel->RequestedTheme = xaml::ElementTheme::Dark;
        });
        TestServices::WindowHelper->WaitForIdle();

        verificationHelper(expectedValuesPost);

        LOG_OUTPUT(L"Changing theme back to light");
        RunOnUIThread([&]()
        {
            rootStackPanel->RequestedTheme = xaml::ElementTheme::Light;
        });
        TestServices::WindowHelper->WaitForIdle();

        verificationHelper(expectedValuesPostPost);

        RunOnUIThread([&]()
        {
            for (auto& callbackResult : propertyChangedCallbackResults)
            {
                auto token = std::get<1>(callbackResult.second);
                std::get<2>(callbackResult.second)->UnregisterPropertyChangedCallback(xaml_shapes::Shape::FillProperty, token);
            }
        });
    }

    void BindingIntegrationTests::VerifyBindingSwallowsErrorsOnThemeChange()
    {
        TestCleanupWrapper cleanup;

        StackPanel^ rootStackPanel;
        xaml_controls::ToggleSwitch^ bindingSource;
        xaml_shapes::Rectangle^ bindingTarget;

        RunOnUIThread([&]()
        {
            Platform::String^ xamlString =
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"   xmlns:local='using:Tests.Native.External.Framework'>"
                L"  <StackPanel.Resources>"
                L"    <ResourceDictionary>"
                L"      <ResourceDictionary.ThemeDictionaries>"
                L"        <ResourceDictionary x:Key='Default'>"
                L"          <SolidColorBrush x:Key='DefaultFillBrush' Color='Gold' />"
                L"        </ResourceDictionary>"
                L"        <ResourceDictionary x:Key='Dark'>"
                L"          <SolidColorBrush x:Key='DefaultFillBrush' Color='Blue' />"
                L"        </ResourceDictionary>"
                L"      </ResourceDictionary.ThemeDictionaries>"
                L"      <local:ThrowingConverter x:Key='ThrowingConverter' />"
                L"    </ResourceDictionary>"
                L"  </StackPanel.Resources>"
                L"  <ToggleSwitch x:Name='m_switch' />"
                L"  <Rectangle Height='50' Width='50' Fill='{Binding Tag,TargetNullValue={ThemeResource DefaultFillBrush},Mode=OneWay,Converter={StaticResource ThrowingConverter}}' />"
                L"</StackPanel>";
            rootStackPanel = safe_cast<StackPanel^>(XamlReader::Load(xamlString));
            bindingSource = safe_cast<xaml_controls::ToggleSwitch^>(rootStackPanel->Children->GetAt(0));
            bindingTarget = safe_cast<xaml_shapes::Rectangle^>(rootStackPanel->Children->GetAt(1));
            rootStackPanel->RequestedTheme = xaml::ElementTheme::Light;

            TestServices::WindowHelper->WindowContent = rootStackPanel;

            bindingTarget->DataContext = bindingSource;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(bindingTarget->Fill);
        });

        LOG_OUTPUT(L"Changing theme to dark");
        RunOnUIThread([&]()
        {
            rootStackPanel->RequestedTheme = xaml::ElementTheme::Dark;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(bindingTarget->Fill);
        });
    }

    void BindingIntegrationTests::VerifyTargetNullValueDoesNotCauseStackOverflow()
    {
        TestCleanupWrapper cleanup;

        StackPanel^ rootStackPanel;
        xaml_controls::ToggleSwitch^ bindingSource;
        xaml_shapes::Rectangle^ bindingTarget;

        RunOnUIThread([&]()
        {
            Platform::String^ xamlString =
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"   xmlns:local='using:Tests.Native.External.Framework'>"
                L"  <StackPanel.Resources>"
                L"    <ResourceDictionary>"
                L"      <local:NullConverter x:Key='NullConverter' />"
                L"      <SolidColorBrush x:Key='DefaultFillBrush' Color='Gold' />"
                L"    </ResourceDictionary>"
                L"  </StackPanel.Resources>"
                L"  <ToggleSwitch x:Name='m_switch' />"
                L"  <Rectangle Height='50' Width='50' Fill='{Binding Tag,ElementName=m_switch,TargetNullValue={StaticResource DefaultFillBrush},Mode=OneWay,Converter={StaticResource NullConverter}}' />"
                L"</StackPanel>";
            rootStackPanel = safe_cast<StackPanel^>(XamlReader::Load(xamlString));
            bindingSource = safe_cast<xaml_controls::ToggleSwitch^>(rootStackPanel->Children->GetAt(0));
            bindingTarget = safe_cast<xaml_shapes::Rectangle^>(rootStackPanel->Children->GetAt(1));
            rootStackPanel->RequestedTheme = xaml::ElementTheme::Light;

            TestServices::WindowHelper->WindowContent = rootStackPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(bindingTarget->Fill);
        });
    } 

    void BindingIntegrationTests::VerifyBindingTraceConvertFailed()
    {
        Platform::String^ xamlString =
            L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'\n"
            L"   xmlns:local='using:Tests.Native.External.Framework'>\n"
            L"  <StackPanel.Resources>\n"
            L"    <ResourceDictionary>\n"
            L"      <local:IdentityConverter x:Key='IdentityConverter' />\n"
            L"      <SolidColorBrush x:Key='DefaultFillBrush' Color='Gold' />\n"
            L"    </ResourceDictionary>\n"
            L"  </StackPanel.Resources>\n"
            L"  <ToggleSwitch x:Name='m_switch' Width='100' />\n"
            L"  <Rectangle Height='50' Width='50' Fill='{Binding Width,ElementName=m_switch,Mode=OneWay,Converter={StaticResource IdentityConverter}}' />\n"
            L"</StackPanel>";

        Platform::String^ expectedMessage = 
            L"Error: Converter failed to convert value of type 'Windows.Foundation.IReference`1<Double>' "
            L"to type 'Brush'; BindingExpression: Path='Width' DataItem='Microsoft.UI.Xaml.Controls.ToggleSwitch'; "
            L"target element is 'Microsoft.UI.Xaml.Shapes.Rectangle' (Name='null'); target property is 'Fill' (type 'Brush'). ";

        VerifyBindingTraceHelper(xamlString, expectedMessage);
    }

    void BindingIntegrationTests::VerifyBindingTraceIntIndexerConnectionFailed()
    {
        Platform::String^ xamlString =
            L"<StackPanel  x:Name='m_stackPanel' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'\n"
            L"   xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'\n"
            L"   xmlns:local='using:Tests.Native.External.Framework'>\n"
            L"  <StackPanel.Resources>\n"
            L"    <ResourceDictionary>\n"
            L"      <local:IdentityConverter x:Key='IdentityConverter' />\n"
            L"      <SolidColorBrush x:Key='DefaultFillBrush' Color='Gold' />\n"
            L"    </ResourceDictionary>\n"
            L"  </StackPanel.Resources>\n"
            L"  <ToggleSwitch x:Name='m_switch' Width='100' />\n"
            L"  <Rectangle Height='50' Width='50' Fill='{Binding Children[5],ElementName=m_stackPanel,Mode=OneWay}' />\n"
            L"</StackPanel>";

        Platform::String^ expectedMessage = 
            L"Error: Failed to connect to index '5' in object 'Microsoft.UI.Xaml.Controls.UIElementCollection'. "
            L"BindingExpression: Path='Children[5]' DataItem='Microsoft.UI.Xaml.Controls.StackPanel'; target element "
            L"is 'Microsoft.UI.Xaml.Shapes.Rectangle' (Name='null'); target property is 'Fill' (type 'Brush')";

        VerifyBindingTraceHelper(xamlString, expectedMessage);
    }

    void BindingIntegrationTests::VerifyBindingTracePropertyConnectionFailed()
    {
        Platform::String^ xamlString =
            L"<StackPanel  x:Name='m_stackPanel' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'\n"
            L"   xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'\n"
            L"   xmlns:local='using:Tests.Native.External.Framework'>\n"
            L"  <StackPanel.Resources>\n"
            L"    <ResourceDictionary>\n"
            L"      <local:IdentityConverter x:Key='IdentityConverter' />\n"
            L"      <SolidColorBrush x:Key='DefaultFillBrush' Color='Gold' />\n"
            L"    </ResourceDictionary>\n"
            L"  </StackPanel.Resources>\n"
            L"  <ToggleSwitch x:Name='m_switch' Width='100' />\n"
            L"  <Rectangle Height='50' Width='50' Fill='{Binding Foobar,ElementName=m_stackPanel,Mode=OneWay}' />\n"
            L"</StackPanel>";

        Platform::String^ expectedMessage = 
            L"Error: BindingExpression path error: 'Foobar' property not found on 'Microsoft.UI.Xaml.Controls.StackPanel'. "
            L"BindingExpression: Path='Foobar' DataItem='Microsoft.UI.Xaml.Controls.StackPanel'; target element is "
            L"'Microsoft.UI.Xaml.Shapes.Rectangle' (Name='null'); target property is 'Fill' (type 'Brush')";

        VerifyBindingTraceHelper(xamlString, expectedMessage);
    }

    void BindingIntegrationTests::VerifyBindingTraceNamesCustomPropertyProviderSource()
    {
        TestCleanupWrapper cleanup;
        DebugSettings^ debugSettings = nullptr;
        bool originalTracing = false;
        auto bindingFailedRegistration = CreateSafeEventRegistration(DebugSettings, BindingFailed);
        auto messages = std::make_shared<std::vector<std::wstring>>();

        TestServices::Utilities->SetForceDebugSettingsTracingEvents(TRUE);
        auto restoreTracing = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    if (bindingFailedRegistration.IsAttached())
                    {
                        bindingFailedRegistration.Detach();
                    }
                    if (debugSettings != nullptr)
                    {
                        debugSettings->IsBindingTracingEnabled = originalTracing;
                    }
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Failed to restore DebugSettings binding tracing.");
            }
            try
            {
                TestServices::Utilities->SetForceDebugSettingsTracingEvents(FALSE);
            }
            catch (...)
            {
                LOG_OUTPUT(L"Failed to reset forced DebugSettings tracing events.");
            }
        });

        RunOnUIThread([&]()
        {
            debugSettings = Application::Current->DebugSettings;
            originalTracing = debugSettings->IsBindingTracingEnabled;
            debugSettings->IsBindingTracingEnabled = TRUE;
            bindingFailedRegistration.Attach(
                debugSettings,
                ref new xaml::BindingFailedEventHandler([messages](Platform::Object^, xaml::BindingFailedEventArgs^ eventArgs)
                {
                    messages->push_back(eventArgs->Message->Data());
                }));

            // Each source is an ICustomPropertyProvider without the bound property. The trace names the source by
            // its provider TypeName when that is a public XAML type, else by its runtime class name.
            auto panel = ref new StackPanel();
            Platform::Object^ sources[] = { ref new PublicTypeNameSource(), ref new FailingRepresentationSource() };
            for (auto source : sources)
            {
                auto textBlock = ref new TextBlock();
                auto binding = ref new Binding();
                binding->Path = ref new PropertyPath(L"Unit36aMissingProperty");
                textBlock->DataContext = source;
                textBlock->SetBinding(TextBlock::TextProperty, binding);
                panel->Children->Append(textBlock);
            }
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            bindingFailedRegistration.Detach();
        });

        bool foundPublicTypeName = false;
        bool foundRuntimeClassName = false;
        for (const auto& message : *messages)
        {
            LOG_OUTPUT(L"BindingFailed: %s", message.c_str());
            foundPublicTypeName |= message.find(L"'Unit36aMissingProperty' property not found on 'Microsoft.UI.Xaml.Controls.Button'") != std::wstring::npos;
            foundRuntimeClassName |= message.find(L"FailingRepresentationSource'") != std::wstring::npos;
        }
        VERIFY_IS_TRUE(foundPublicTypeName);
        VERIFY_IS_TRUE(foundRuntimeClassName);
    }

    void BindingIntegrationTests::VerifyBindingTraceStringIndexerConnectionFailed()
    {
        Platform::String^ xamlString =
            L"<StackPanel  x:Name='m_stackPanel' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'\n"
            L"   xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'\n"
            L"   xmlns:local='using:Tests.Native.External.Framework'>\n"
            L"  <StackPanel.Resources>\n"
            L"    <ResourceDictionary>\n"
            L"      <local:IdentityConverter x:Key='IdentityConverter' />\n"
            L"      <SolidColorBrush x:Key='DefaultFillBrush' Color='Gold' />\n"
            L"    </ResourceDictionary>\n"
            L"  </StackPanel.Resources>\n"
            L"  <ToggleSwitch x:Name='m_switch' Width='100' />\n"
            L"  <Rectangle Height='50' Width='50' Fill='{Binding Resources[foobar],ElementName=m_stackPanel,Mode=OneWay}' />\n"
            L"</StackPanel>";

        Platform::String^ expectedMessage = 
            L"Error: Failed to connect to index 'foobar' in object 'Microsoft.UI.Xaml.ResourceDictionary'. "
            L"BindingExpression: Path='Resources[foobar]' DataItem='Microsoft.UI.Xaml.Controls.StackPanel'; "
            L"target element is 'Microsoft.UI.Xaml.Shapes.Rectangle' (Name='null'); target property is 'Fill' "
            L"(type 'Brush')";

        VerifyBindingTraceHelper(xamlString, expectedMessage);
    }

    void BindingIntegrationTests::TemplatedParentBindingOutsideTemplateUsesFallbackValue()
    {
        TestCleanupWrapper cleanup;
        StackPanel^ rootPanel = nullptr;

        RunOnUIThread([&]()
        {
            rootPanel = safe_cast<StackPanel^>(XamlReader::Load(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <Border x:Name='withFallback' Tag='{Binding Tag, RelativeSource={RelativeSource TemplatedParent}, FallbackValue=fallback}' />"
                L"  <Border x:Name='withoutFallback' Tag='{Binding Tag, RelativeSource={RelativeSource TemplatedParent}}' />"
                L"  <ContentControl x:Name='templated' Tag='parentTag'>"
                L"    <ContentControl.Template>"
                L"      <ControlTemplate TargetType='ContentControl'>"
                L"        <Border Tag='{Binding Tag, RelativeSource={RelativeSource TemplatedParent}, FallbackValue=fallback}' />"
                L"      </ControlTemplate>"
                L"    </ContentControl.Template>"
                L"  </ContentControl>"
                L"</StackPanel>"));
            TestServices::WindowHelper->WindowContent = rootPanel;
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Without a templated parent the binding source is empty, so the FallbackValue is used.");
            auto withFallback = safe_cast<Border^>(rootPanel->FindName(L"withFallback"));
            auto withFallbackTag = safe_cast<Platform::String^>(withFallback->Tag);
            VERIFY_IS_NOT_NULL(withFallbackTag);
            VERIFY_ARE_STRINGS_EQUAL(L"fallback", withFallbackTag->Data());

            LOG_OUTPUT(L"Without a templated parent and without a FallbackValue the target keeps its default (null) value.");
            auto withoutFallback = safe_cast<Border^>(rootPanel->FindName(L"withoutFallback"));
            VERIFY_IS_NULL(withoutFallback->Tag);

            LOG_OUTPUT(L"Inside a ControlTemplate the same binding reads the templated parent's value instead of the FallbackValue.");
            auto templated = safe_cast<ContentControl^>(rootPanel->FindName(L"templated"));
            VERIFY_ARE_EQUAL(1, VisualTreeHelper::GetChildrenCount(templated));
            auto templateRoot = safe_cast<Border^>(VisualTreeHelper::GetChild(templated, 0));
            auto templateRootTag = safe_cast<Platform::String^>(templateRoot->Tag);
            VERIFY_IS_NOT_NULL(templateRootTag);
            VERIFY_ARE_STRINGS_EQUAL(L"parentTag", templateRootTag->Data());
        });
    }

    void BindingIntegrationTests::BindingTransfersGuidToNullableGuidCustomAttachedProperty()
    {
        TestCleanupWrapper cleanup;

        const Platform::Guid first(0x11111111, 0x2222, 0x3333, 0x44, 0x44, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55);
        const Platform::Guid second(0xaaaaaaaa, 0x2222, 0x3333, 0x44, 0x44, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55);

        std::unique_ptr<XamlMetadataProviderOverrider> provider;
        StackPanel^ root = nullptr;
        auto clearDPs = wil::scope_exit([&]()
        {
            RunOnUIThread([&]()
            {
                root = nullptr;
                ControlWithAttachedProperty::ClearDependencyProperties();
                provider.reset();
            });
        });

        RunOnUIThread([&]()
        {
            provider.reset(new XamlMetadataProviderOverrider(ref new MetadataProvider));
            ControlWithAttachedProperty::RegisterDependencyProperties();

            root = safe_cast<StackPanel^>(XamlReader::Load(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                L"    xmlns:local='using:Tests.Native.External.Framework'>"
                L"  <Button local:ControlWithAttachedProperty.CustomAttachedNullableGuid='{Binding}' />"
                L"  <Button local:ControlWithAttachedProperty.CustomAttachedGuid='{Binding}' />"
                L"</StackPanel>"));
            root->DataContext = PropertyValue::CreateGuid(first);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto nullableTarget = safe_cast<Button^>(root->Children->GetAt(0));
            auto plainTarget = safe_cast<Button^>(root->Children->GetAt(1));

            LOG_OUTPUT(L"A Guid attached property gets the bound Guid.");
            VERIFY_IS_TRUE(first == ControlWithAttachedProperty::GetCustomAttachedGuid(plainTarget));

            LOG_OUTPUT(L"An IReference<Guid> (Guid?) attached property gets the bound Guid.");
            auto value = ControlWithAttachedProperty::GetCustomAttachedNullableGuid(nullableTarget);
            VERIFY_IS_NOT_NULL(value);
            VERIFY_IS_TRUE(first == value->Value);

            LOG_OUTPUT(L"A new source value is copied to the IReference<Guid> attached property.");
            root->DataContext = PropertyValue::CreateGuid(second);
            value = ControlWithAttachedProperty::GetCustomAttachedNullableGuid(nullableTarget);
            VERIFY_IS_NOT_NULL(value);
            VERIFY_IS_TRUE(second == value->Value);

            LOG_OUTPUT(L"An Int32 box is not a Guid, so it is not copied to the IReference<Guid> attached property.");
            root->DataContext = PropertyValue::CreateInt32(5);
            VERIFY_IS_NULL(ControlWithAttachedProperty::GetCustomAttachedNullableGuid(nullableTarget));
        });
    }

    void BindingIntegrationTests::BoundFlyoutPlacementIsHonoredLikeLocalPlacement()
    {
        TestCleanupWrapper cleanup;

        Canvas^ root = nullptr;
        Button^ target = nullptr;
        RunOnUIThread([&]()
        {
            root = ref new Canvas();
            target = ref new Button();
            target->Content = L"target";
            target->Width = 100;
            target->Height = 40;
            Canvas::SetLeft(target, 40);
            Canvas::SetTop(target, 200);
            root->Children->Append(target);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Opens a flyout whose Placement is Right (through a binding or a local value) and returns the bounds of its
        // content relative to the target button.
        auto showAndMeasure = [&](bool bindPlacement) -> Rect
        {
            Flyout^ flyout = nullptr;
            Border^ content = nullptr;
            auto openedEvent = std::make_shared<Event>();
            auto closedEvent = std::make_shared<Event>();
            auto openedRegistration = CreateSafeEventRegistration(FlyoutBase, Opened);
            auto closedRegistration = CreateSafeEventRegistration(FlyoutBase, Closed);
            Rect bounds = {};
            FlyoutPlacementMode placementBeforeShow = FlyoutPlacementMode::Top;

            RunOnUIThread([&]()
            {
                flyout = ref new Flyout();
                content = ref new Border();
                content->Width = 100;
                content->Height = 50;
                flyout->Content = content;
                if (bindPlacement)
                {
                    auto binding = ref new Binding();
                    binding->Source = FlyoutPlacementMode::Right;
                    BindingOperations::SetBinding(flyout, FlyoutBase::PlacementProperty, binding);
                }
                else
                {
                    flyout->Placement = FlyoutPlacementMode::Right;
                }
                placementBeforeShow = flyout->Placement;
                openedRegistration.Attach(flyout, [openedEvent]() { openedEvent->Set(); });
                closedRegistration.Attach(flyout, [closedEvent]() { closedEvent->Set(); });
                flyout->ShowAt(target);
            });
            openedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                auto origin = content->TransformToVisual(target)->TransformPoint(Point(0, 0));
                bounds = Rect(origin.X, origin.Y, static_cast<float>(content->ActualWidth), static_cast<float>(content->ActualHeight));
                LOG_OUTPUT(L"%s placement: content at (%f, %f) size %f x %f relative to the target.", bindPlacement ? L"Bound" : L"Local",
                    bounds.X, bounds.Y, bounds.Width, bounds.Height);
                flyout->Hide();
            });
            closedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                openedRegistration.Detach();
                closedRegistration.Detach();
                flyout = nullptr;
                content = nullptr;
            });
            VERIFY_ARE_EQUAL(static_cast<int>(FlyoutPlacementMode::Right), static_cast<int>(placementBeforeShow));
            return bounds;
        };

        const Rect bound = showAndMeasure(true);
        const Rect local = showAndMeasure(false);

        LOG_OUTPUT(L"A bound Right placement opens the flyout to the right of the target, overlapping it vertically.");
        VERIFY_ARE_EQUAL(100.0f, bound.Width);
        VERIFY_ARE_EQUAL(50.0f, bound.Height);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(bound.X, 100.0f);
        VERIFY_IS_LESS_THAN(bound.Y, 40.0f);
        VERIFY_IS_GREATER_THAN(bound.Y + bound.Height, 0.0f);

        LOG_OUTPUT(L"The bound placement positions the flyout exactly like the same local placement.");
        VERIFY_ARE_EQUAL(local.X, bound.X);
        VERIFY_ARE_EQUAL(local.Y, bound.Y);
        VERIFY_ARE_EQUAL(local.Width, bound.Width);
        VERIFY_ARE_EQUAL(local.Height, bound.Height);

        RunOnUIThread([&]()
        {
            root = nullptr;
            target = nullptr;
        });
    }

    // Sets the binding target's Tag the first time it converts a value, while the binding is being attached.
    ref class TagSettingConverter sealed : public IValueConverter
    {
    public:
        TagSettingConverter(FrameworkElement^ target, Object^ valueToSet)
            : m_target(target)
            , m_valueToSet(valueToSet)
        {
        }

        property int ConvertCount
        {
            int get() { return m_convertCount; }
        }

        property bool TargetTagWasSet
        {
            bool get() { return m_targetTagWasSet; }
        }

        virtual Object^ Convert(Object^ value, wxaml_interop::TypeName, Object^, String^)
        {
            ++m_convertCount;
            auto target = m_target.Resolve<FrameworkElement>();
            if (m_convertCount == 1 && target)
            {
                // The untyped DependencyObject.SetValue goes through the framework's local-value path, which finds the entry that the binding being attached has already created.
                target->SetValue(FrameworkElement::TagProperty, m_valueToSet);
                m_targetTagWasSet = Helpers::AreSameObject(target->Tag, m_valueToSet);
            }
            return value;
        }

        virtual Object^ ConvertBack(Object^ value, wxaml_interop::TypeName, Object^, String^)
        {
            return value;
        }

    private:
        Platform::WeakReference m_target;
        Object^ m_valueToSet;
        int m_convertCount = 0;
        bool m_targetTagWasSet = false;
    };

    void BindingIntegrationTests::LocalValueSetWhileAttachingBindingIsReplacedByBindingValue()
    {
        TestCleanupWrapper cleanup;

        int convertCount = 0;
        bool targetTagWasSet = false;
        bool tagIsBindingValue = false;
        bool hasBindingExpression = false;

        RunOnUIThread([&]()
        {
            auto target = ref new Border();
            auto bindingValue = ref new Border();
            auto converter = ref new TagSettingConverter(target, ref new Border());

            auto binding = ref new Binding();
            binding->Source = bindingValue;
            binding->Converter = converter;
            target->SetBinding(FrameworkElement::TagProperty, binding);

            convertCount = converter->ConvertCount;
            targetTagWasSet = converter->TargetTagWasSet;
            tagIsBindingValue = Helpers::AreSameObject(target->Tag, bindingValue);
            hasBindingExpression = target->GetBindingExpression(FrameworkElement::TagProperty) != nullptr;
        });

        LOG_OUTPUT(L"Convert was called %d time(s) while the binding was set.", convertCount);
        VERIFY_ARE_EQUAL(1, convertCount);
        VERIFY_IS_TRUE(targetTagWasSet);
        VERIFY_IS_TRUE(tagIsBindingValue);
        VERIFY_IS_TRUE(hasBindingExpression);
    }

    // Returns a fixed value for every Convert call.
    ref class FixedValueConverter sealed : public IValueConverter
    {
    public:
        FixedValueConverter(Object^ value)
            : m_value(value)
        {
        }

        virtual Object^ Convert(Object^, wxaml_interop::TypeName, Object^, String^)
        {
            return m_value;
        }

        virtual Object^ ConvertBack(Object^ value, wxaml_interop::TypeName, Object^, String^)
        {
            return value;
        }

    private:
        Object^ m_value;
    };

    // Minimal IXamlType. Describes a custom (non-WinRT) type the way the app's generated metadata describes a C#
    // System.Nullable<DateTimeOffset>: a custom TypeName, a base type, and a boxed type.
    ref class NullableTestXamlType sealed : public Microsoft::UI::Xaml::Markup::IXamlType
    {
    internal:
        NullableTestXamlType(Platform::String^ fullName, wxaml_interop::TypeKind kind, Microsoft::UI::Xaml::Markup::IXamlType^ baseType, Microsoft::UI::Xaml::Markup::IXamlType^ boxedType)
            : m_fullName(fullName), m_kind(kind), m_baseType(baseType), m_boxedType(boxedType) {}

    public:
        virtual property Microsoft::UI::Xaml::Markup::IXamlType^ BaseType { Microsoft::UI::Xaml::Markup::IXamlType^ get() { return m_baseType; } }
        virtual property Microsoft::UI::Xaml::Markup::IXamlMember^ ContentProperty { Microsoft::UI::Xaml::Markup::IXamlMember^ get() { return nullptr; } }
        virtual property Platform::String^ FullName { Platform::String^ get() { return m_fullName; } }
        virtual property bool IsArray { bool get() { return false; } }
        virtual property bool IsCollection { bool get() { return false; } }
        virtual property bool IsConstructible { bool get() { return false; } }
        virtual property bool IsDictionary { bool get() { return false; } }
        virtual property bool IsMarkupExtension { bool get() { return false; } }
        virtual property bool IsBindable { bool get() { return false; } }
        virtual property Microsoft::UI::Xaml::Markup::IXamlType^ ItemType { Microsoft::UI::Xaml::Markup::IXamlType^ get() { return nullptr; } }
        virtual property Microsoft::UI::Xaml::Markup::IXamlType^ KeyType { Microsoft::UI::Xaml::Markup::IXamlType^ get() { return nullptr; } }
        virtual property Microsoft::UI::Xaml::Markup::IXamlType^ BoxedType { Microsoft::UI::Xaml::Markup::IXamlType^ get() { return m_boxedType; } }
        virtual property wxaml_interop::TypeName UnderlyingType { wxaml_interop::TypeName get() { return { m_fullName, m_kind }; } }

        virtual Platform::Object^ ActivateInstance() { throw ref new Platform::NotImplementedException(); }
        virtual Microsoft::UI::Xaml::Markup::IXamlMember^ GetMember(Platform::String^) { return nullptr; }
        virtual void AddToVector(Platform::Object^, Platform::Object^) { throw ref new Platform::NotImplementedException(); }
        virtual void AddToMap(Platform::Object^, Platform::Object^, Platform::Object^) { throw ref new Platform::NotImplementedException(); }
        virtual void RunInitializer() {}
        virtual Platform::Object^ CreateFromString(Platform::String^) { throw ref new Platform::NotImplementedException(); }

    private:
        Platform::String^ m_fullName;
        wxaml_interop::TypeKind m_kind;
        Microsoft::UI::Xaml::Markup::IXamlType^ m_baseType;
        Microsoft::UI::Xaml::Markup::IXamlType^ m_boxedType;
    };

    // The test DLL's metadata provider plus the custom type "Tests.NullableDateTimeOffset" (base "System.ValueType",
    // boxed type Windows.Foundation.DateTime), like the entry the XAML compiler generates for a C# DateTimeOffset?.
    // Like a C# app's provider, it has no entry for the WinRT name "Windows.Foundation.IReference`1<Windows.Foundation.DateTime>",
    // so an IReference<DateTime> value doesn't resolve to a public type by its runtime class name.
    ref class NullableDateTimeOffsetMetadataProvider sealed : public Microsoft::UI::Xaml::Markup::IXamlMetadataProvider
    {
    public:
        NullableDateTimeOffsetMetadataProvider()
            : m_inner(ref new MetadataProvider())
        {
            auto valueType = ref new NullableTestXamlType(L"System.ValueType", wxaml_interop::TypeKind::Custom, nullptr, nullptr);
            auto dateTime = ref new NullableTestXamlType(L"Windows.Foundation.DateTime", wxaml_interop::TypeKind::Metadata, nullptr, nullptr);
            m_valueType = valueType;
            m_nullableType = ref new NullableTestXamlType(TypeNameString, wxaml_interop::TypeKind::Custom, valueType, dateTime);
        }

        static property Platform::String^ TypeNameString { Platform::String^ get() { return L"Tests.NullableDateTimeOffset"; } }

        virtual Microsoft::UI::Xaml::Markup::IXamlType^ GetXamlType(wxaml_interop::TypeName type)
        {
            auto own = Find(type.Name);
            return (own != nullptr || IsHidden(type.Name)) ? own : m_inner->GetXamlType(type);
        }

        virtual Microsoft::UI::Xaml::Markup::IXamlType^ GetXamlType(Platform::String^ fullName)
        {
            auto own = Find(fullName);
            return (own != nullptr || IsHidden(fullName)) ? own : m_inner->GetXamlType(fullName);
        }

        virtual Platform::Array<Microsoft::UI::Xaml::Markup::XmlnsDefinition>^ GetXmlnsDefinitions() { return m_inner->GetXmlnsDefinitions(); }

    private:
        Microsoft::UI::Xaml::Markup::IXamlType^ Find(Platform::String^ name)
        {
            if (name == nullptr) return nullptr;
            if (wcscmp(name->Data(), TypeNameString->Data()) == 0) return m_nullableType;
            if (wcscmp(name->Data(), L"System.ValueType") == 0) return m_valueType;
            return nullptr;
        }

        static bool IsHidden(Platform::String^ name)
        {
            return name != nullptr && wcscmp(name->Data(), L"Windows.Foundation.IReference`1<Windows.Foundation.DateTime>") == 0;
        }

        MetadataProvider^ m_inner;
        Microsoft::UI::Xaml::Markup::IXamlType^ m_valueType;
        Microsoft::UI::Xaml::Markup::IXamlType^ m_nullableType;
    };

    void BindingIntegrationTests::BindingTransfersValuesOfNullableCustomProperties()
    {
        TestCleanupWrapper cleanup;

        // 2019-01-01T00:00:00Z and 2020-06-15T00:00:00Z in 100 ns ticks since 1601-01-01.
        const int64 firstTicks = 131907744000000000LL;
        const int64 secondTicks = 132366528000000000LL;

        std::unique_ptr<XamlMetadataProviderOverrider> provider;
        NullablePropertiesButton^ source = nullptr;
        NullablePropertiesButton^ target = nullptr;
        auto resetDPs = wil::scope_exit([&]()
        {
            RunOnUIThread([&]()
            {
                source = nullptr;
                target = nullptr;
                NullablePropertiesButton::ResetDPs();
                provider.reset();
            });
        });

        RunOnUIThread([&]()
        {
            provider.reset(new XamlMetadataProviderOverrider(ref new MetadataProvider));
            NullablePropertiesButton::InitDPs();

            DateTime first;
            first.UniversalTime = firstTicks;
            source = ref new NullablePropertiesButton();
            source->NullableDateTime = first;
            source->NullableBoolean = false;

            auto root = safe_cast<StackPanel^>(XamlReader::Load(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                L"    xmlns:local='using:Tests.Native.External.Framework'>"
                L"  <local:NullablePropertiesButton"
                L"      NullableDateTime='{Binding NullableDateTime, Mode=TwoWay}'"
                L"      NullableBoolean='{Binding NullableBoolean, Mode=TwoWay}' />"
                L"</StackPanel>"));
            target = safe_cast<NullablePropertiesButton^>(root->Children->GetAt(0));
            root->DataContext = source;
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Source to target: the target gets the source's IReference<DateTime> and IReference<Boolean> values.");
            VERIFY_IS_NOT_NULL(target->NullableDateTime);
            VERIFY_ARE_EQUAL(firstTicks, target->NullableDateTime->Value.UniversalTime);
            VERIFY_IS_NOT_NULL(target->NullableBoolean);
            VERIFY_IS_FALSE(target->NullableBoolean->Value);

            LOG_OUTPUT(L"Target to source: a value set on the target is written back to the source.");
            DateTime second;
            second.UniversalTime = secondTicks;
            target->NullableDateTime = second;
            target->NullableBoolean = true;
            VERIFY_IS_NOT_NULL(source->NullableDateTime);
            VERIFY_ARE_EQUAL(secondTicks, source->NullableDateTime->Value.UniversalTime);
            VERIFY_IS_NOT_NULL(source->NullableBoolean);
            VERIFY_IS_TRUE(source->NullableBoolean->Value);

            LOG_OUTPUT(L"Source to target: null is copied to the target.");
            source->NullableDateTime = nullptr;
            VERIFY_IS_NULL(target->NullableDateTime);

            auto bindConverted = [&](DependencyProperty^ property, Object^ value)
            {
                auto binding = ref new Binding();
                binding->Source = source;
                binding->Converter = ref new FixedValueConverter(value);
                target->SetBinding(property, binding);
                return target->GetValue(property);
            };

            LOG_OUTPUT(L"An Int32 box is copied to an IReference<Int32> property.");
            auto int32Value = bindConverted(NullablePropertiesButton::NullableInt32Property, PropertyValue::CreateInt32(42));
            VERIFY_IS_NOT_NULL(int32Value);
            VERIFY_ARE_EQUAL(42, safe_cast<IBox<int>^>(int32Value)->Value);

            LOG_OUTPUT(L"A UInt32 box is not an IReference<Int32> value, so the same property falls back to null.");
            VERIFY_IS_NULL(bindConverted(NullablePropertiesButton::NullableInt32Property, PropertyValue::CreateUInt32(42)));

            LOG_OUTPUT(L"A UInt32 box is copied to an IReference<UInt32> property.");
            auto uint32Value = bindConverted(NullablePropertiesButton::NullableUInt32Property, PropertyValue::CreateUInt32(7));
            VERIFY_IS_NOT_NULL(uint32Value);
            VERIFY_ARE_EQUAL(7u, safe_cast<IBox<unsigned int>^>(uint32Value)->Value);
        });
    }

    void BindingIntegrationTests::BindingTransfersDateTimeToCustomNullableDateTimeType()
    {
        TestCleanupWrapper cleanup;

        // 2019-01-01T00:00:00Z in 100 ns ticks since 1601-01-01.
        const int64 firstTicks = 131907744000000000LL;

        std::unique_ptr<XamlMetadataProviderOverrider> provider;
        DependencyProperty^ customProperty = nullptr;
        NullablePropertiesButton^ source = nullptr;
        NullablePropertiesButton^ target = nullptr;
        auto resetDPs = wil::scope_exit([&]()
        {
            RunOnUIThread([&]()
            {
                source = nullptr;
                target = nullptr;
                customProperty = nullptr;
                NullablePropertiesButton::ResetDPs();
                provider.reset();
            });
        });

        RunOnUIThread([&]()
        {
            provider.reset(new XamlMetadataProviderOverrider(ref new NullableDateTimeOffsetMetadataProvider()));
            NullablePropertiesButton::InitDPs();

            // Registered the way a C# app registers typeof(DateTimeOffset?): a custom TypeName that the metadata
            // provider resolves to a type whose boxed type is DateTime. The bound IReference<DateTime> value has a
            // different runtime class name, so it does not resolve to this type.
            wxaml_interop::TypeName propertyType;
            propertyType.Name = NullableDateTimeOffsetMetadataProvider::TypeNameString;
            propertyType.Kind = wxaml_interop::TypeKind::Custom;
            customProperty = DependencyProperty::Register(L"CustomNullableDateTime", propertyType, NullablePropertiesButton::typeid, nullptr);

            DateTime first;
            first.UniversalTime = firstTicks;
            source = ref new NullablePropertiesButton();
            source->NullableDateTime = first;
            target = ref new NullablePropertiesButton();

            auto binding = ref new Binding();
            binding->Source = source;
            binding->Path = ref new PropertyPath(L"NullableDateTime");
            target->SetBinding(customProperty, binding);
        });

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Source to target: the custom IReference<DateTime> property gets the source's DateTime.");
            auto value = target->GetValue(customProperty);
            VERIFY_IS_NOT_NULL(value);
            VERIFY_ARE_EQUAL(firstTicks, safe_cast<IBox<DateTime>^>(value)->Value.UniversalTime);

            LOG_OUTPUT(L"Source to target: null is copied to the target.");
            source->NullableDateTime = nullptr;
            VERIFY_IS_NULL(target->GetValue(customProperty));
        });
    }

} } } } } }
