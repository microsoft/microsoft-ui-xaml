// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <FileLoader.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <RuntimeEnabledFeatureOverride.h>
#include "ControlTemplateIntegrationTests.h"
#include "..\..\FrameworkTestHelpers.h"
#include <CustomControl.h>
#include <ChildControl.h>
#include <XDeferCustomControl.h>
#include "CustomTypes.XamlTypeInfo.g.h"
#include <cmath>
#include <limits>

using namespace Platform;
using namespace ::Windows::Foundation;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Microsoft::UI::Xaml::Data;
using namespace Microsoft::UI::Xaml::Media;

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace ::Tests::Native::External::Framework;

using namespace test_infra;
using namespace std;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework {
        namespace ControlTemplates {

    void RunTargetTypeTest(Control^ instance, Platform::String^ templateTargetType, bool isValid);

    bool ControlTemplateIntegrationTests::ClassSetup()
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
     
        bool ControlTemplateIntegrationTests::TestSetup()
        {
            TestServices::WindowHelper->InitializeXaml(ref new MetadataProvider());
            return true;
        }

    bool ControlTemplateIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    Platform::String^ GetFilePath()
    {
        // Get the deployment directory, and then append our test's directory to the end
        auto deploymentDir = GetTestDeploymentDir();
        return ref new Platform::String(deploymentDir + L"resources\\native\\framework\\controlTemplates\\");
    }

    void ControlTemplateIntegrationTests::CanApplyTemplateToTargetType()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            // Instantiate various classes and subclasses and verify everything checks out
            RunTargetTypeTest(ref new CustomControl, L"CustomControl", true);
            RunTargetTypeTest(ref new CustomControl, L"OtherCustomControl", false);
            RunTargetTypeTest(ref new ChildControl, L"GrandchildControl", false);
            RunTargetTypeTest(ref new OtherCustomControl, L"NonExistentType", false);
        });
    }


    void RunTargetTypeTest(Control^ instance, Platform::String^ templateTargetType, bool isValid)
    {
        DisableErrorReportingScopeGuard disableErrors;

        Platform::String^ xamlString =
            L"<ControlTemplate xmlns='http://schemas.microsoft.com/client/2007' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
            L"    xmlns:local='using:Tests.Native.External.Framework'"
            L"    TargetType='local:" + templateTargetType + L"'>"
            L"    <Grid>"
            L"        <TextBlock Text='I am from template!'/>"
            L"    </Grid>"
            L"</ControlTemplate>";

        try {
            auto controlTemplate = safe_cast<ControlTemplate^>(XamlReader::Load(xamlString));
            auto rootCanvas = ref new Canvas;
            rootCanvas->Children->Append(instance);
            instance->Template = controlTemplate;
            instance->ApplyTemplate();
        }
        catch(Platform::COMException^ ex) {
            auto message = L"Unexpectedly failed to apply ControlTemplate: " + ex->Message;
            VERIFY_IS_FALSE(isValid, message->Data());
            return;
        }
        VERIFY_IS_TRUE(
            isValid,
            WEX::Common::String().Format(
            L"Expected exception for ControlTemplate with TargetType %s applied to control with type %s",
            templateTargetType->Data(), instance->GetType()->FullName->Data()));
    }

    void ControlTemplateIntegrationTests::CanObserveOnApplyTemplateCall()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            Platform::String^ xamlString =
                L"<ControlTemplate xmlns='http://schemas.microsoft.com/client/2007' "
                L"                 xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"                 xmlns:local='using:Tests.Native.External.Framework'>"
                L"  <Canvas x:Name='templateChild'/>"
                L"</ControlTemplate>";
            auto controlTemplate = safe_cast<ControlTemplate^>(XamlReader::Load(xamlString));
            auto control = ref new CustomControl;
            control->OnApplyTemplateInvoked = false;
            control->Template = controlTemplate;
            control->ApplyTemplate();
            VERIFY_IS_TRUE(control->OnApplyTemplateInvoked, L"OnApplyTemplate should be invoked");
        });
    }

    void ControlTemplateIntegrationTests::CantApplyControlTemplateToUserControl()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnUIThread([]()
        {
            Platform::String^ xamlString =
                L"<ControlTemplate xmlns='http://schemas.microsoft.com/client/2007' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <TextBlock x:Name='UserControlExplostionTest' Text='I am from template!'/>"
                L"</ControlTemplate>";
            auto controlTemplate = safe_cast<ControlTemplate^>(XamlReader::Load(xamlString));
            auto control = ref new UserControl;

            VERIFY_THROWS_WINRT(control->Template = controlTemplate, Platform::COMException^, L"UserControl.Template setter should throw an exception");
        });
    }

    CustomControl^ CreateNamedCustomControl(Platform::String^ name)
    {
        Platform::String^ xamlString =
            L"<local:CustomControl"
            L"  xmlns='http://schemas.microsoft.com/client/2007' "
            L"  xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
            L"  xmlns:local='using:Tests.Native.External.Framework'"
            L"  x:Name='" + name + L"'/>";
        CustomControl^ result = nullptr;
        RunOnUIThread([&]()
        {
            result = safe_cast<CustomControl^>(XamlReader::Load(xamlString));
        });
        return result;
    }

    void ControlTemplateIntegrationTests::CanApplyControlTemplateWithRootElementNamedAsExistingElementInTree()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            Platform::String^ templateXaml =
                L"<ControlTemplate xmlns='http://schemas.microsoft.com/client/2007' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"     <TextBlock x:Name='templateNamescopeTest' Text='I am from template!'/>"
                L"</ControlTemplate>";
            auto controlTemplate = safe_cast<ControlTemplate^>(XamlReader::Load(templateXaml));

            auto control = CreateNamedCustomControl(L"templateNamescopeTest");
            auto rootCanvas = ref new Canvas;
            control->Template = controlTemplate;
            control->ApplyTemplate();
        });
    }

    void ControlTemplateIntegrationTests::CanGetTemplateChildFindControlTemplateChildren()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            Platform::String^ templateXaml =
                L"<ControlTemplate xmlns='http://schemas.microsoft.com/client/2007' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"     <Grid x:Name='grid'>"
                L"         <Canvas x:Name='canvas'>"
                L"             <TextBox x:Name='textBox'/>"
                L"         </Canvas>"
                L"         <TextBlock x:Name='textBlock' Text='I am from template!'/>"
                L"     </Grid>"
                L"</ControlTemplate>";
            auto controlTemplate = safe_cast<ControlTemplate^>(XamlReader::Load(templateXaml));

            auto control = CreateNamedCustomControl(L"templateNamescopeTest");
            auto rootCanvas = ref new Canvas;
            control->Template = controlTemplate;
            control->ApplyTemplate();

            auto grid = safe_cast<Grid^>(control->PublicGetTemplateChild(L"grid"));
            VERIFY_IS_NOT_NULL(grid, L"GetTemplateChild(\"grid\") shouldn't return null");

            auto canvas = safe_cast<Canvas^>(control->PublicGetTemplateChild(L"canvas"));
            VERIFY_IS_NOT_NULL(canvas, L"GetTemplateChild(\"canvas\") shouldn't return null");

            auto textBox = safe_cast<TextBox^>(control->PublicGetTemplateChild(L"textBox"));
            VERIFY_IS_NOT_NULL(textBox, L"GetTemplateChild(\"textBox\") shouldn't return null");

            auto textBlock = safe_cast<TextBlock^>(control->PublicGetTemplateChild(L"textBlock"));
            VERIFY_IS_NOT_NULL(textBlock, L"GetTemplateChild(\"textBlock\") shouldn't return null");
        });
    }

    void ControlTemplateIntegrationTests::CanGetTemplateChildIgnoreUnnamedChildrenAndOutOfScopeNames()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            Platform::String^ templateXaml =
                L"<ControlTemplate xmlns='http://schemas.microsoft.com/client/2007' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"      <TextBlock Text='I am from template!'/>"
                L"</ControlTemplate>";
            auto controlTemplate = safe_cast<ControlTemplate^>(XamlReader::Load(templateXaml));

            auto control = CreateNamedCustomControl(L"templateNamescopeTest");
            auto rootCanvas = ref new Canvas;
            control->Template = controlTemplate;
            control->ApplyTemplate();

            VERIFY_IS_NULL(control->PublicGetTemplateChild(L"nonexistentName"), L"GetTemplateChild(\"nonExistentName\") should return null");
            VERIFY_IS_NULL(control->PublicGetTemplateChild(L"templateNamescopeTest"), L"GetTemplateChild(\"templateNamescopeTest\") should return null");
        });
    }

    void ControlTemplateIntegrationTests::CanFindNamedStringsAfterTemplateExpansion()
    {
        // TextBlock.Text retains only text, so each template namescope must keep its named
        // CString wrappers alive. Verify lookup through both text and XBFv2 parsing paths.
        TestCleanupWrapper cleanup;

        for (const bool enforceXbfV2 : { false, true })
        {
            RuntimeEnabledFeatureOverride featureEnforceXbfV2Stream(
                RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, enforceXbfV2);

            RunOnUIThread([]()
            {
                auto ordinaryTextBlock = safe_cast<TextBlock^>(XamlReader::Load(
                    L"<TextBlock xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                    L" xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                    L" <TextBlock.Text><x:String x:Name='namedString'>foobar</x:String></TextBlock.Text>"
                    L"</TextBlock>"));

                // Named-string lookup in an ordinary namescope must remain unchanged.
                VERIFY_ARE_EQUAL(Platform::StringReference(L"foobar"), safe_cast<Platform::String^>(ordinaryTextBlock->FindName(L"namedString")));

                auto controlTemplate = safe_cast<ControlTemplate^>(XamlReader::Load(
                    L"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                    L" xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='Control'>"
                    L" <StackPanel x:Name='root'>"
                    L"  <TextBlock x:Name='presenter'>"
                    L"   <TextBlock.Text><x:String x:Name='namedString'>foobar</x:String></TextBlock.Text>"
                    L"  </TextBlock>"
                    L"  <TextBlock>"
                    L"   <TextBlock.Text><x:String x:Name='emptyString'/></TextBlock.Text>"
                    L"  </TextBlock>"
                    L" </StackPanel>"
                    L"</ControlTemplate>"));

                auto first = ref new CustomControl;
                auto second = ref new CustomControl;
                first->Template = controlTemplate;
                second->Template = controlTemplate;
                first->ApplyTemplate();
                second->ApplyTemplate();

                auto firstRoot = safe_cast<StackPanel^>(first->PublicGetTemplateChild(L"root"));
                auto secondRoot = safe_cast<StackPanel^>(second->PublicGetTemplateChild(L"root"));
                auto firstPresenter = safe_cast<TextBlock^>(first->PublicGetTemplateChild(L"presenter"));
                auto secondPresenter = safe_cast<TextBlock^>(second->PublicGetTemplateChild(L"presenter"));

                // The template root and its descendants can resolve the string after parsing ends.
                VERIFY_IS_NOT_NULL(firstRoot->FindName(L"namedString"));
                VERIFY_ARE_EQUAL(Platform::StringReference(L"foobar"), safe_cast<Platform::String^>(firstRoot->FindName(L"namedString")));
                VERIFY_ARE_EQUAL(Platform::StringReference(L"foobar"), safe_cast<Platform::String^>(firstPresenter->FindName(L"namedString")));

                // An empty named string is a retained value, not a missing namescope entry.
                VERIFY_IS_NOT_NULL(firstRoot->FindName(L"emptyString"));
                VERIFY_ARE_EQUAL(0u, safe_cast<Platform::String^>(firstRoot->FindName(L"emptyString"))->Length());

                firstPresenter->Text = L"changed";
                secondPresenter->Text = L"another value";

                // Changing the consuming properties preserves each instance's original named string.
                VERIFY_ARE_EQUAL(Platform::StringReference(L"foobar"), safe_cast<Platform::String^>(firstRoot->FindName(L"namedString")));
                VERIFY_ARE_EQUAL(Platform::StringReference(L"foobar"), safe_cast<Platform::String^>(secondRoot->FindName(L"namedString")));

                first->Template = safe_cast<ControlTemplate^>(XamlReader::Load(
                    L"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                    L" xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='Control'>"
                    L" <TextBlock x:Name='replacement'>"
                    L"  <TextBlock.Text><x:String x:Name='replacementString'>replacement</x:String></TextBlock.Text>"
                    L" </TextBlock>"
                    L"</ControlTemplate>"));
                first->ApplyTemplate();

                auto replacement = safe_cast<TextBlock^>(first->PublicGetTemplateChild(L"replacement"));

                // Replacing one template drops its old names without disturbing the other instance.
                VERIFY_IS_NULL(replacement->FindName(L"namedString"));
                VERIFY_ARE_EQUAL(Platform::StringReference(L"replacement"), safe_cast<Platform::String^>(replacement->FindName(L"replacementString")));
                VERIFY_ARE_EQUAL(Platform::StringReference(L"foobar"), safe_cast<Platform::String^>(secondRoot->FindName(L"namedString")));
            });
        }
    }

    void ControlTemplateIntegrationTests::GetTemplateChildIgnoresNamedStrings()
    {
        // GetTemplateChild must return null for strings rather than create DependencyObject peers.
        // A resource-backed string stays alive independently of namescope retention, allowing
        // this contract to be checked during OnApplyTemplate and after template expansion.
        TestCleanupWrapper cleanup;

        for (const bool enforceXbfV2 : { false, true })
        {
            RuntimeEnabledFeatureOverride featureEnforceXbfV2Stream(
                RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, enforceXbfV2);

            RunOnUIThread([]()
            {
                namespace xdefer = ::Tests::Native::External::Framework::XDefer;

                auto controlTemplate = safe_cast<ControlTemplate^>(XamlReader::Load(
                    L"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                    L" xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='Control'>"
                    L" <TextBlock x:Name='presenter'>"
                    L"  <TextBlock.Resources>"
                    L"   <x:String x:Key='resource' x:Name='namedResource'>resource value</x:String>"
                    L"  </TextBlock.Resources>"
                    L"  <TextBlock.Text><x:String x:Name='namedString'>foobar</x:String></TextBlock.Text>"
                    L" </TextBlock>"
                    L"</ControlTemplate>"));

                auto control = ref new xdefer::CustomControl;
                bool onApplyTemplateInvoked = false;
                auto resetCallback = wil::scope_exit([]()
                {
                    xdefer::s_onApplyTemplateCallback = nullptr;
                });
                xdefer::s_onApplyTemplateCallback = [&](xdefer::CustomControl^ sender)
                {
                    onApplyTemplateInvoked = true;
                    auto presenter = safe_cast<TextBlock^>(sender->PublicGetTemplateChild(L"presenter"));

                    // Normal template-child lookup works, and FindName can resolve the live resource string.
                    VERIFY_IS_NOT_NULL(presenter);
                    VERIFY_ARE_EQUAL(Platform::StringReference(L"resource value"), safe_cast<Platform::String^>(presenter->FindName(L"namedResource")));

                    // Neither string entries nor missing names are dependency-object template children.
                    VERIFY_IS_NULL(sender->PublicGetTemplateChild(L"namedResource"));
                    VERIFY_IS_NULL(sender->PublicGetTemplateChild(L"namedString"));
                    VERIFY_IS_NULL(sender->PublicGetTemplateChild(L"missing"));
                };

                control->Template = controlTemplate;
                control->ApplyTemplate();

                // After ApplyTemplate, the override has run and GetTemplateChild still excludes strings.
                VERIFY_IS_TRUE(onApplyTemplateInvoked);
                VERIFY_IS_NOT_NULL(control->PublicGetTemplateChild(L"presenter"));
                VERIFY_IS_NULL(control->PublicGetTemplateChild(L"namedResource"));
                VERIFY_IS_NULL(control->PublicGetTemplateChild(L"namedString"));
            });
        }
    }

    void ControlTemplateIntegrationTests::TargetTypeInXmlNamespacesTest()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]()
        {
            Platform::String^ customXmlNamespaceXaml =
                L"<Canvas xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' xmlns:local='using:Tests.Native.External.Framework'>"
                L"  <Canvas.Resources>"
                L"    <SolidColorBrush x:Name='brush' Color='Blue' />"
                L"    <ControlTemplate x:Name='template' TargetType='local:CustomControl'>"
                L"      <TextBlock />"
                L"    </ControlTemplate>"
                L"  </Canvas.Resources>"
                L"</Canvas>";
            Platform::String^ notExistingXmlNamespaceXaml =
                L"<Canvas xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <Canvas.Resources>"
                L"    <SolidColorBrush x:Name='brush' Color='Blue' />"
                L"    <ControlTemplate x:Name='template' TargetType='local:CustomControl'>"
                L"      <TextBlock />"
                L"    </ControlTemplate>"
                L"  </Canvas.Resources>"
                L"</Canvas>";
            Platform::String^ redefineXmlNamespaceXaml =
                L"<Canvas xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' xmlns:local='using:Tests.Native.External'>"
                L"  <Canvas.Resources>"
                L"    <SolidColorBrush x:Name='brush' Color='Blue' />"
                L"    <ControlTemplate x:Name='template' TargetType='local:CustomControl' xmlns:local='using:Tests.Native.External.Framework'>"
                L"      <TextBlock />"
                L"    </ControlTemplate>"
                L"  </Canvas.Resources>"
                L"</Canvas>";

            auto runTest = [](Platform::String^ xamlString, bool isValid)
            {
                DisableErrorReportingScopeGuard disableErrors;

                try
                {
                    auto rootControl = safe_cast<Canvas^>(XamlReader::Load(xamlString));
                    auto controlTemplate = safe_cast<ControlTemplate^>(rootControl->Resources->Lookup(Platform::StringReference(L"template")));
                    auto instance = ref new CustomControl;
                    rootControl->Children->Append(instance);
                    instance->Template = controlTemplate;
                    instance->ApplyTemplate();

                    VERIFY_IS_TRUE(isValid, L"Exception should have been thrown by XamlReader::Load or Control::ApplyTemplate");
                }
                catch (Platform::Exception^ ex)
                {
                    if (isValid)
                    {
                        VERIFY_FAIL((L"Exception should not have been thrown. Exception message: " + ex->Message)->Data());
                    }
                }
            };

            runTest(customXmlNamespaceXaml, true);
            runTest(notExistingXmlNamespaceXaml, false);
            runTest(redefineXmlNamespaceXaml, true);
        });
    }

    void ControlTemplateIntegrationTests::DefaultControlTemplateTargetTypeIsControlTest()
    {
        TestCleanupWrapper cleanup;
        Grid^ grid = nullptr;
        Button^ button = nullptr;

        RunOnUIThread([&] () {
            Platform::String^ templateXaml =
                L"<ControlTemplate xmlns='http://schemas.microsoft.com/client/2007' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>\r\n"
                L"    <Rectangle x:Name='innerRectangle' Width='{TemplateBinding Width}' Height='300' />\r\n"
                L"</ControlTemplate>\r\n";

            auto controlTemplate = safe_cast<ControlTemplate^>(XamlReader::Load(templateXaml));
            auto control = CreateNamedCustomControl(L"defaultTargetTypeTest");
            control->Template = controlTemplate;
            control->Width = 200;
            control->ApplyTemplate();

            auto innerRectangle = safe_cast<Microsoft::UI::Xaml::Shapes::Rectangle^>(control->PublicGetTemplateChild(L"innerRectangle"));
            VERIFY_IS_NOT_NULL(innerRectangle, L"GetTemplateChild(\"innerRectangle\") shouldn't return null");
            VERIFY_ARE_EQUAL(innerRectangle->Width, 200);
            VERIFY_ARE_EQUAL(innerRectangle->Height, 300);
        });
    }

    void ControlTemplateIntegrationTests::TemplateBindingInItemsPanelTemplateLoadsItemsHost()
    {
        TestCleanupWrapper cleanup;

        Platform::String^ panelName = nullptr;
        int panelChildCount = -1;
        int itemCount = -1;

        HRESULT loadResult = E_FAIL;
        RunOnUIThread([&]()
        {
            // The panel created from an ItemsPanelTemplate gets the ItemsPresenter, which is not a Control, as its templated parent.
            ItemsControl^ itemsControl = nullptr;
            loadResult = Framework::Helpers::CaptureHResult([&]()
            {
                itemsControl = safe_cast<ItemsControl^>(XamlReader::Load(
                    L"<ItemsControl xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                    L"  <ItemsControl.ItemsPanel>"
                    L"    <ItemsPanelTemplate>"
                    L"      <StackPanel x:Name='panel' Orientation='Horizontal' Margin='{TemplateBinding FrameworkElement.Margin}'/>"
                    L"    </ItemsPanelTemplate>"
                    L"  </ItemsControl.ItemsPanel>"
                    L"  <Border Width='10' Height='10'/>"
                    L"  <Border Width='10' Height='10'/>"
                    L"  <Border Width='10' Height='10'/>"
                    L"</ItemsControl>"));
            });
            TestServices::WindowHelper->WindowContent = itemsControl;
        });
        VERIFY_ARE_EQUAL(S_OK, loadResult);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto itemsControl = safe_cast<ItemsControl^>(TestServices::WindowHelper->WindowContent);
            auto panel = dynamic_cast<StackPanel^>(itemsControl->ItemsPanelRoot);
            if (panel)
            {
                panelName = panel->Name;
                panelChildCount = static_cast<int>(panel->Children->Size);
                LOG_OUTPUT(L"Items panel margin: %f,%f,%f,%f", panel->Margin.Left, panel->Margin.Top, panel->Margin.Right, panel->Margin.Bottom);
            }
            itemCount = static_cast<int>(itemsControl->Items->Size);
            TestServices::WindowHelper->WindowContent = nullptr;
        });

        VERIFY_ARE_EQUAL(Platform::StringReference(L"panel"), panelName);
        VERIFY_ARE_EQUAL(3, itemCount);
        VERIFY_ARE_EQUAL(3, panelChildCount);
    }

    void ControlTemplateIntegrationTests::TemplateBindingFailuresFallBackOrThrow()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        HRESULT unexpectedHr = S_OK;
        HRESULT incompatibleHr = E_FAIL;
        HRESULT invalidMinWidthHr = S_OK;
        HRESULT outsideTemplateHr = S_OK;
        double widthFromNumber = 0;
        double widthFromText = 0;
        double minWidthBefore = 0;
        double minWidthAfter = 0;

        auto capture = [](std::function<void()> action) -> HRESULT
        {
            try
            {
                action();
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"  failed with HRESULT 0x%08x", static_cast<unsigned int>(e->HResult));
                return e->HResult;
            }
            return S_OK;
        };

        // Applies a ContentControl template whose root is the given Border and returns the Border.
        auto applyTemplate = [](ContentControl^ control, const wchar_t* border)
        {
            control->Template = safe_cast<ControlTemplate^>(XamlReader::Load(
                ref new Platform::String(L"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' TargetType='ContentControl'>")
                + ref new Platform::String(border) + L"</ControlTemplate>"));
            auto rootCanvas = ref new Canvas();
            rootCanvas->Children->Append(control);
            control->ApplyTemplate();
            return safe_cast<Border^>(VisualTreeHelper::GetChild(control, 0));
        };

        RunOnUIThread([&]()
        {
            unexpectedHr = capture([&]()
            {
                // Content is object-typed, so binding it to the double-typed Width needs a type check when the value changes.
                auto control = ref new ContentControl();
                auto part = applyTemplate(control, L"<Border Width='{TemplateBinding Content}'/>");

                LOG_OUTPUT(L"A double Content is applied to Width.");
                control->Content = 50.0;
                widthFromNumber = part->Width;

                LOG_OUTPUT(L"A Content that is not a number is not applied; Width falls back to its default.");
                incompatibleHr = capture([control]() { control->Content = L"abc"; });
                widthFromText = part->Width;
            });
        });
        VERIFY_ARE_EQUAL(S_OK, unexpectedHr);

        RunOnUIThread([&]()
        {
            unexpectedHr = capture([&]()
            {
                // Width and MinWidth are both double-typed, so a value MinWidth rejects is a real error.
                auto control = ref new ContentControl();
                control->Width = 100.0;
                auto part = applyTemplate(control, L"<Border MinWidth='{TemplateBinding Width}'/>");

                LOG_OUTPUT(L"Width -> MinWidth: a valid Width is applied, NaN is rejected by MinWidth and the error is propagated.");
                minWidthBefore = part->MinWidth;
                invalidMinWidthHr = capture([control]() { control->Width = std::numeric_limits<double>::quiet_NaN(); });
                minWidthAfter = part->MinWidth;
            });

            LOG_OUTPUT(L"{TemplateBinding} on an element that is not in a template.");
            outsideTemplateHr = capture([]()
            {
                XamlReader::Load(L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Width='{TemplateBinding Tag}'/>");
            });
        });

        VERIFY_ARE_EQUAL(S_OK, unexpectedHr);
        VERIFY_ARE_EQUAL(50.0, widthFromNumber);
        VERIFY_ARE_EQUAL(S_OK, incompatibleHr);
        VERIFY_IS_TRUE(std::isnan(widthFromText));
        VERIFY_ARE_EQUAL(100.0, minWidthBefore);
        VERIFY_ARE_EQUAL(E_INVALIDARG, invalidMinWidthHr);
        VERIFY_ARE_EQUAL(100.0, minWidthAfter);
        VERIFY_ARE_EQUAL(static_cast<HRESULT>(0x802B000A) /* E_XAMLPARSEFAILED */, outsideTemplateHr);
    }

} } } } } }
