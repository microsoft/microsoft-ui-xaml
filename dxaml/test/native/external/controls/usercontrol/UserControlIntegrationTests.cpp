// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "UserControlIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>

#include <generic\DependencyObjectTests.h>
#include <generic\FrameworkElementTests.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace UserControl {

    namespace
    {
        const std::wstring c_xmlns = L" xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'";

        // Must run on the UI thread.
        template <typename T>
        T^ LoadXaml(const std::wstring& markup)
        {
            return safe_cast<T^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str())));
        }

        std::wstring TextOf(Platform::Object^ value)
        {
            auto text = dynamic_cast<Platform::String^>(value);
            return text ? std::wstring(text->Data()) : (value ? L"(other)" : L"(null)");
        }

        void VerifyText(const wchar_t* expected, const std::wstring& actual)
        {
            LOG_OUTPUT(L"Expected '%s', actual '%s'", expected, actual.c_str());
            VERIFY_IS_TRUE(actual == expected);
        }
    }

    bool UserControlIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool UserControlIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool UserControlIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    //
    // Test Cases
    //
    void UserControlIntegrationTests::CanInstantiate()
    {
        Generic::DependencyObjectTests<xaml_controls::UserControl>::CanInstantiate();
    }

    void UserControlIntegrationTests::CanEnterAndLeaveLiveTree()
    {
        Generic::FrameworkElementTests<xaml_controls::UserControl>::CanEnterAndLeaveLiveTree();
    }

    void UserControlIntegrationTests::CanSetAndGetContentProperty()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([&]()
        {
            auto userControl = ref new xaml_controls::UserControl();
            auto rectangle = ref new xaml_shapes::Rectangle();

            userControl->Content = rectangle;
            VERIFY_IS_TRUE(userControl->Content->Equals(rectangle));
        });
    }

    void UserControlIntegrationTests::LoadingEventFiresOnUserControl()
    {
        TestCleanupWrapper cleanup;

        auto spEventFired = std::make_shared<Event>();
        auto eventRegistration = CreateSafeEventRegistration(xaml::FrameworkElement, Loading);

        RunOnUIThread([&]()
        {
            auto page = TestServices::WindowHelper->SetupSimulatedAppPage();
            auto userControl = ref new xaml_controls::UserControl();

            eventRegistration.Attach(userControl,
                ref new wf::TypedEventHandler<xaml::FrameworkElement^, Platform::Object^>([spEventFired](Platform::Object^, Platform::Object^) {
                    spEventFired->Set();
                }));

            page->Content = userControl;
            userControl->Content = ref new xaml_controls::Button();
        });

        spEventFired->WaitForDefault();
    }

    void UserControlIntegrationTests::ElementNameBindingOnUserControlSearchesParentScope()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::TextBox^ source = nullptr;
        xaml_controls::UserControl^ added = nullptr;
        xaml_controls::UserControl^ declared = nullptr;
        auto release = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { source = nullptr; added = nullptr; declared = nullptr; }); } catch (...) {}
        });
        std::wstring tagWhileDetached;

        RunOnUIThread([&]()
        {
            auto root = LoadXaml<xaml_controls::StackPanel>(L"<StackPanel" + c_xmlns + L"><TextBox x:Name='source' Text='outer'/>"
                L"<UserControl x:Name='declared' Tag='{Binding ElementName=source, Path=Text}'/></StackPanel>");
            source = safe_cast<xaml_controls::TextBox^>(root->FindName(L"source"));
            declared = safe_cast<xaml_controls::UserControl^>(root->FindName(L"declared"));

            added = ref new xaml_controls::UserControl();
            auto binding = ref new xaml_data::Binding();
            binding->ElementName = L"source";
            binding->Path = ref new xaml::PropertyPath(L"Text");
            added->SetBinding(xaml::FrameworkElement::TagProperty, binding);
            tagWhileDetached = TextOf(added->Tag);

            root->Children->Append(added);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        std::wstring addedTag;
        std::wstring declaredTag;
        RunOnUIThread([&]()
        {
            addedTag = TextOf(added->Tag);
            declaredTag = TextOf(declared->Tag);
            source->Text = L"changed";
        });
        TestServices::WindowHelper->WaitForIdle();

        std::wstring addedTagAfterChange;
        std::wstring declaredTagAfterChange;
        RunOnUIThread([&]()
        {
            addedTagAfterChange = TextOf(added->Tag);
            declaredTagAfterChange = TextOf(declared->Tag);
        });

        LOG_OUTPUT(L"A UserControl without a parent has no scope to search, so the binding has no value yet.");
        VerifyText(L"(null)", tagWhileDetached);
        LOG_OUTPUT(L"Once placed next to the source, the binding resolves the source from the parent's scope.");
        VerifyText(L"outer", addedTag);
        VerifyText(L"outer", declaredTag);
        LOG_OUTPUT(L"Both bindings follow the source.");
        VerifyText(L"changed", addedTagAfterChange);
        VerifyText(L"changed", declaredTagAfterChange);
    }

    void UserControlIntegrationTests::ElementNameBindingInUserControlResourcesSearchesDefinitionScope()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::UserControl^ userControl = nullptr;
        xaml::FrameworkElement^ innerSource = nullptr;
        auto release = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { userControl = nullptr; innerSource = nullptr; }); } catch (...) {}
        });
        auto brushOpacity = [&]()
        {
            return safe_cast<xaml_media::SolidColorBrush^>(userControl->Resources->Lookup(L"brush"))->Opacity;
        };

        RunOnUIThread([&]()
        {
            // The outer scope has its own 'source' with a different opacity, so the result shows which scope was searched.
            auto root = LoadXaml<xaml_controls::StackPanel>(L"<StackPanel" + c_xmlns + L"><Border x:Name='source' Opacity='0.5' Width='10' Height='10'/></StackPanel>");
            userControl = LoadXaml<xaml_controls::UserControl>(L"<UserControl" + c_xmlns + L"><UserControl.Resources>"
                L"<SolidColorBrush x:Key='brush' Color='Red' Opacity='{Binding ElementName=source, Path=Opacity}'/></UserControl.Resources>"
                L"<Border x:Name='source' Opacity='0.25' Width='10' Height='10'/></UserControl>");
            innerSource = safe_cast<xaml::FrameworkElement^>(userControl->FindName(L"source"));
            root->Children->Append(userControl);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        double opacity = -1;
        RunOnUIThread([&]()
        {
            opacity = brushOpacity();
            innerSource->Opacity = 0.75;
        });
        TestServices::WindowHelper->WaitForIdle();

        double opacityAfterChange = -1;
        RunOnUIThread([&]() { opacityAfterChange = brushOpacity(); });

        LOG_OUTPUT(L"Brush opacity %f, after the source change %f.", opacity, opacityAfterChange);
        VERIFY_ARE_EQUAL(0.25, opacity);
        VERIFY_ARE_EQUAL(0.75, opacityAfterChange);
    }

    void UserControlIntegrationTests::ElementNameBindingOnNestedUserControlSearchesOuterUserControlScope()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::UserControl^ inner = nullptr;
        xaml_controls::TextBlock^ outerTarget = nullptr;
        xaml_controls::TextBlock^ pageTarget = nullptr;
        auto release = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { inner = nullptr; outerTarget = nullptr; pageTarget = nullptr; }); } catch (...) {}
        });

        bool distinctTargets = false;
        RunOnUIThread([&]()
        {
            // The page scope and the outer UserControl's scope each have a 'target'; the inner UserControl is the
            // outer one's content, so the outer UserControl is the parent its binding searches from.
            auto root = LoadXaml<xaml_controls::StackPanel>(L"<StackPanel" + c_xmlns + L"><TextBlock x:Name='target' Text='page'/></StackPanel>");
            auto outer = LoadXaml<xaml_controls::UserControl>(L"<UserControl" + c_xmlns + L">"
                L"<UserControl x:Name='inner' Tag='{Binding ElementName=target, Path=Text}'><TextBlock x:Name='target' Text='outer'/></UserControl>"
                L"</UserControl>");
            pageTarget = safe_cast<xaml_controls::TextBlock^>(root->FindName(L"target"));
            outerTarget = safe_cast<xaml_controls::TextBlock^>(outer->FindName(L"target"));
            inner = safe_cast<xaml_controls::UserControl^>(outer->FindName(L"inner"));
            distinctTargets = pageTarget && outerTarget && inner &&
                Platform::String::CompareOrdinal(pageTarget->Text, L"page") == 0 && Platform::String::CompareOrdinal(outerTarget->Text, L"outer") == 0;
            root->Children->Append(outer);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        LOG_OUTPUT(L"Each scope finds its own 'target'.");
        VERIFY_IS_TRUE(distinctTargets);

        std::wstring tag;
        RunOnUIThread([&]()
        {
            tag = TextOf(inner->Tag);
            outerTarget->Text = L"outer changed";
            pageTarget->Text = L"page changed";
        });
        TestServices::WindowHelper->WaitForIdle();

        std::wstring tagAfterChange;
        RunOnUIThread([&]() { tagAfterChange = TextOf(inner->Tag); });

        LOG_OUTPUT(L"The binding resolves the outer UserControl's 'target'.");
        VerifyText(L"outer", tag);
        LOG_OUTPUT(L"It follows that element and ignores the page's 'target'.");
        VerifyText(L"outer changed", tagAfterChange);
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Controls::UserControl
