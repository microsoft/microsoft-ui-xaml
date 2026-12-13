// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <CustomPropertySupport.h>
#include <cmath>
#include <collection.h>
#include "BindingExpressionLifecycleIntegrationTests.h"

using namespace Platform;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Controls::Primitives;
using namespace Microsoft::UI::Xaml::Data;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace DataBinding {

    // A plain (non-UI) data object with a string Label and an object-valued Next link.
    ref class LifecycleDataNode sealed : public Microsoft::UI::Xaml::Tests::Common::CustomPropertyProviderBase
    {
    protected:
        void AddCustomProperties() override
        {
            AddCustomProperty(L"Label", Platform::String::typeid,
                MAKEPROPGET(LifecycleDataNode^, Label),
                MAKEPROPSET(LifecycleDataNode^, Label, Platform::String^));
            AddCustomProperty(L"Next", Platform::Object::typeid,
                MAKEPROPGET(LifecycleDataNode^, Next),
                MAKEPROPSET(LifecycleDataNode^, Next, Platform::Object^));
        }

    public:
        LifecycleDataNode(Platform::String^ label, Platform::Object^ next)
        {
            Label = label;
            Next = next;
        }

        property Platform::String^ Label;
        property Platform::Object^ Next;
    };

    namespace
    {
        // Runs a UI-thread step and turns an unexpected WinRT exception into a test failure instead of
        // letting it escape the dispatcher callback.
        template <typename TFunction>
        void RunOnUIThreadChecked(const wchar_t* stepName, const TFunction& function)
        {
            RunOnUIThread([&]()
            {
                try
                {
                    function();
                }
                catch (Platform::Exception^ e)
                {
                    LOG_OUTPUT(L"%s: unexpected exception 0x%08X: %s",
                        stepName,
                        static_cast<unsigned int>(e->HResult),
                        e->Message != nullptr ? e->Message->Data() : L"<no message>");
                    VERIFY_FAIL(L"A product call threw unexpectedly.");
                }
            });
        }

        // Test infrastructure enables EnforceXbfV2Stream for every test (text XAML is converted to an XBFv2
        // stream before loading), while the product default is disabled (text is written directly by the
        // ObjectWriter). Run each scenario on both routes; the body drives the UI thread itself.
        template <typename TBody>
        void RunOnBothParserRoutes(TBody body)
        {
            for (bool enforceXbfV2Stream : { true, false })
            {
                RuntimeEnabledFeatureOverride featureEnforceXbfV2Stream(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, enforceXbfV2Stream);
                LOG_OUTPUT(L"Parser route: EnforceXbfV2Stream=%s", enforceXbfV2Stream ? L"true" : L"false");
                body();
                TestServices::WindowHelper->ResetWindowContentAndWaitForIdle();
            }
        }

        const wchar_t* Str(Platform::String^ value)
        {
            return value == nullptr ? L"" : value->Data();
        }

        bool IsNullOrEmpty(Platform::String^ value)
        {
            return value == nullptr || value->Length() == 0;
        }

        bool AreSameObject(Platform::Object^ first, Platform::Object^ second)
        {
            if (first == nullptr || second == nullptr)
            {
                return first == nullptr && second == nullptr;
            }

            Microsoft::WRL::ComPtr<IUnknown> firstIdentity;
            Microsoft::WRL::ComPtr<IUnknown> secondIdentity;
            if (FAILED(reinterpret_cast<IInspectable*>(first)->QueryInterface(IID_PPV_ARGS(&firstIdentity))) ||
                FAILED(reinterpret_cast<IInspectable*>(second)->QueryInterface(IID_PPV_ARGS(&secondIdentity))))
            {
                return false;
            }

            return firstIdentity.Get() == secondIdentity.Get();
        }

        Binding^ MakeBinding(Platform::String^ path)
        {
            auto binding = ref new Binding();
            if (path != nullptr)
            {
                binding->Path = ref new PropertyPath(path);
            }
            return binding;
        }

        Binding^ MakeElementNameBinding(Platform::String^ elementName, Platform::String^ path)
        {
            auto binding = MakeBinding(path);
            binding->ElementName = elementName;
            return binding;
        }

        bool HasNoLocalValue(DependencyObject^ target, DependencyProperty^ property)
        {
            return DependencyProperty::UnsetValue->Equals(target->ReadLocalValue(property));
        }
    }

    bool BindingExpressionLifecycleIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool BindingExpressionLifecycleIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool BindingExpressionLifecycleIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void BindingExpressionLifecycleIntegrationTests::ClearedDataContextBindingCanBeReboundRepeatedly()
    {
        TestCleanupWrapper cleanup;

        // Data objects: outer.Next = inner, inner.Next = deeper; each carries a distinct Label so the grandchild's
        // {Binding Label} shows which object is the effective DataContext of the bound child.
        LifecycleDataNode^ outer = nullptr;
        LifecycleDataNode^ inner = nullptr;
        LifecycleDataNode^ deeper = nullptr;
        Border^ child = nullptr;
        TextBlock^ grandChild = nullptr;

        RunOnUIThreadChecked(L"Build the tree", [&]()
        {
            deeper = ref new LifecycleDataNode(L"deeper", nullptr);
            inner = ref new LifecycleDataNode(L"inner", deeper);
            outer = ref new LifecycleDataNode(L"outer", inner);

            auto root = ref new StackPanel();
            root->DataContext = outer;

            child = ref new Border();
            grandChild = ref new TextBlock();
            grandChild->SetBinding(TextBlock::TextProperty, MakeBinding(L"Label"));
            child->Child = grandChild;
            root->Children->Append(child);

            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThreadChecked(L"Bind the child's DataContext", [&]()
        {
            LOG_OUTPUT(L"Without a DataContext binding the grandchild sees the inherited object: '%s'", Str(grandChild->Text));
            VERIFY_ARE_EQUAL(ref new String(L"outer"), grandChild->Text);

            child->SetBinding(FrameworkElement::DataContextProperty, MakeBinding(L"Next"));
        });
        TestServices::WindowHelper->WaitForIdle();

        // Bind, clear and re-bind the same element's DataContext several times; every new binding must be
        // accepted and every clear must restore the inherited DataContext.
        struct RebindStep
        {
            const wchar_t* path;
            const wchar_t* expectedText;
        };
        const RebindStep steps[] = { { L"Next", L"inner" }, { L"Next.Next", L"deeper" }, { L"Next", L"inner" } };

        for (size_t i = 0; i < ARRAYSIZE(steps); i++)
        {
            const RebindStep& step = steps[i];
            if (i > 0)
            {
                RunOnUIThreadChecked(L"Re-bind the child's DataContext", [&]()
                {
                    LOG_OUTPUT(L"Re-binding the cleared DataContext with Path=%s", step.path);
                    child->SetBinding(FrameworkElement::DataContextProperty, MakeBinding(ref new String(step.path)));
                });
                TestServices::WindowHelper->WaitForIdle();
            }

            RunOnUIThreadChecked(L"Verify the bound DataContext", [&]()
            {
                LOG_OUTPUT(L"Path=%s: grandchild text '%s'", step.path, Str(grandChild->Text));
                VERIFY_IS_NOT_NULL(child->GetBindingExpression(FrameworkElement::DataContextProperty));
                VERIFY_ARE_EQUAL(ref new String(step.expectedText), grandChild->Text);
                VERIFY_IS_TRUE(AreSameObject(i == 1 ? deeper : inner, child->DataContext));

                child->ClearValue(FrameworkElement::DataContextProperty);
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThreadChecked(L"Verify the cleared DataContext", [&]()
            {
                LOG_OUTPUT(L"After ClearValue: grandchild text '%s'", Str(grandChild->Text));
                VERIFY_IS_NULL(child->GetBindingExpression(FrameworkElement::DataContextProperty));
                VERIFY_IS_TRUE(HasNoLocalValue(child, FrameworkElement::DataContextProperty));
                VERIFY_IS_TRUE(AreSameObject(outer, child->DataContext), L"The cleared child inherits its parent's DataContext again.");
                VERIFY_ARE_EQUAL(ref new String(L"outer"), grandChild->Text);
            });
        }

        RunOnUIThread([&]()
        {
            outer = nullptr;
            inner = nullptr;
            deeper = nullptr;
            child = nullptr;
            grandChild = nullptr;
        });
    }

    void BindingExpressionLifecycleIntegrationTests::ClearedTwoWayTextBoxBindingNoLongerUpdatesSource()
    {
        TestCleanupWrapper cleanup;

        TextBlock^ textSource = nullptr;
        CheckBox^ checkSource = nullptr;
        TextBox^ textBox = nullptr;
        CheckBox^ checkBox = nullptr;
        Button^ focusSink = nullptr;

        auto isChecked = [](CheckBox^ box)
        {
            return box->IsChecked != nullptr && box->IsChecked->Value;
        };

        RunOnUIThreadChecked(L"Build the tree", [&]()
        {
            textSource = ref new TextBlock();
            textSource->Text = L"original";
            checkSource = ref new CheckBox();
            checkSource->IsChecked = false;

            textBox = ref new TextBox();
            auto textBinding = MakeBinding(L"Text");
            textBinding->Source = textSource;
            textBinding->Mode = BindingMode::TwoWay;
            textBox->SetBinding(TextBox::TextProperty, textBinding);

            checkBox = ref new CheckBox();
            auto checkBinding = MakeBinding(L"IsChecked");
            checkBinding->Source = checkSource;
            checkBinding->Mode = BindingMode::TwoWay;
            checkBinding->UpdateSourceTrigger = UpdateSourceTrigger::LostFocus;
            checkBox->SetBinding(ToggleButton::IsCheckedProperty, checkBinding);

            focusSink = ref new Button();
            focusSink->Content = ref new String(L"Focus sink");

            auto root = ref new StackPanel();
            root->Children->Append(textBox);
            root->Children->Append(checkBox);
            root->Children->Append(focusSink);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Control: while the bindings are attached, edits are written back when focus leaves the target.
        RunOnUIThreadChecked(L"Focus the TextBox", [&]()
        {
            VERIFY_ARE_EQUAL(ref new String(L"original"), textBox->Text);
            VERIFY_IS_TRUE(textBox->Focus(FocusState::Programmatic));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThreadChecked(L"Edit the TextBox and move focus", [&]()
        {
            textBox->Text = L"first";
            VERIFY_ARE_EQUAL(ref new String(L"original"), textSource->Text, L"The default TextBox trigger defers the update until focus leaves.");
            VERIFY_IS_TRUE(checkBox->Focus(FocusState::Programmatic));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThreadChecked(L"Edit the CheckBox and move focus", [&]()
        {
            LOG_OUTPUT(L"Source text after the TextBox lost focus: '%s'", Str(textSource->Text));
            VERIFY_ARE_EQUAL(ref new String(L"first"), textSource->Text);

            checkBox->IsChecked = true;
            VERIFY_IS_FALSE(isChecked(checkSource), L"UpdateSourceTrigger=LostFocus defers the update until focus leaves.");
            VERIFY_IS_TRUE(focusSink->Focus(FocusState::Programmatic));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThreadChecked(L"Verify the CheckBox write-back and refocus the TextBox", [&]()
        {
            VERIFY_IS_TRUE(isChecked(checkSource));
            VERIFY_IS_TRUE(textBox->Focus(FocusState::Programmatic));
        });
        TestServices::WindowHelper->WaitForIdle();

        // Leave an edit pending, then clear the binding while the TextBox has focus.
        RunOnUIThreadChecked(L"Clear the TextBox binding with a pending edit", [&]()
        {
            textBox->Text = L"pending";
            VERIFY_ARE_EQUAL(ref new String(L"first"), textSource->Text);

            textBox->ClearValue(TextBox::TextProperty);
            VERIFY_IS_NULL(textBox->GetBindingExpression(TextBox::TextProperty));
            LOG_OUTPUT(L"TextBox text after ClearValue: '%s'", Str(textBox->Text));

            textBox->Text = L"second";
            VERIFY_IS_TRUE(checkBox->Focus(FocusState::Programmatic));
        });
        TestServices::WindowHelper->WaitForIdle();

        // Leave a CheckBox edit pending, then replace its binding with a OneWay binding to the same source.
        RunOnUIThreadChecked(L"Replace the CheckBox binding with a pending edit", [&]()
        {
            LOG_OUTPUT(L"Source text after the unbound TextBox lost focus: '%s'", Str(textSource->Text));
            VERIFY_ARE_EQUAL(ref new String(L"first"), textSource->Text, L"A cleared binding must not write back on LostFocus.");
            VERIFY_ARE_EQUAL(ref new String(L"second"), textBox->Text);

            checkBox->IsChecked = false;
            VERIFY_IS_TRUE(isChecked(checkSource));

            auto oneWayBinding = MakeBinding(L"IsChecked");
            oneWayBinding->Source = checkSource;
            oneWayBinding->Mode = BindingMode::OneWay;
            checkBox->SetBinding(ToggleButton::IsCheckedProperty, oneWayBinding);

            auto expression = checkBox->GetBindingExpression(ToggleButton::IsCheckedProperty);
            VERIFY_IS_NOT_NULL(expression);
            VERIFY_IS_TRUE(expression->ParentBinding->Mode == BindingMode::OneWay);
            VERIFY_IS_TRUE(isChecked(checkBox), L"The replacement binding pulls the source value.");

            VERIFY_IS_TRUE(focusSink->Focus(FocusState::Programmatic));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThreadChecked(L"Verify nothing was written back", [&]()
        {
            VERIFY_IS_TRUE(isChecked(checkSource), L"The replaced TwoWay binding must not write its pending value on LostFocus.");
            VERIFY_IS_TRUE(isChecked(checkBox));

            // The source no longer reaches the cleared TextBox, but still reaches the OneWay CheckBox.
            textSource->Text = L"source changed";
            checkSource->IsChecked = false;
            VERIFY_ARE_EQUAL(ref new String(L"second"), textBox->Text);
            VERIFY_IS_FALSE(isChecked(checkBox));
        });

        RunOnUIThread([&]()
        {
            textSource = nullptr;
            checkSource = nullptr;
            textBox = nullptr;
            checkBox = nullptr;
            focusSink = nullptr;
        });
    }

    void BindingExpressionLifecycleIntegrationTests::ClearingPendingElementNameBindingBeforeLoadDetachesIt()
    {
        TestCleanupWrapper cleanup;

        RunOnBothParserRoutes([&]()
        {
            StackPanel^ panel = nullptr;
            TextBlock^ source = nullptr;
            TextBlock^ cleared = nullptr;
            TextBlock^ bound = nullptr;

            RunOnUIThreadChecked(L"Load, bind and clear before load", [&]()
            {
                panel = safe_cast<StackPanel^>(XamlReader::Load(
                    L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                    L"  <TextBlock x:Name='src' Tag='hello' />"
                    L"</StackPanel>"));
                source = safe_cast<TextBlock^>(panel->FindName(L"src"));
                VERIFY_IS_NOT_NULL(source);

                // Neither element is in a namescope or the live tree yet, so both bindings stay pending.
                cleared = ref new TextBlock();
                bound = ref new TextBlock();
                cleared->SetBinding(TextBlock::TextProperty, MakeElementNameBinding(L"src", L"Tag"));
                bound->SetBinding(TextBlock::TextProperty, MakeElementNameBinding(L"src", L"Tag"));
                LOG_OUTPUT(L"Pending binding text before load: '%s'", Str(bound->Text));
                VERIFY_IS_TRUE(IsNullOrEmpty(bound->Text), L"The name cannot be resolved before the element loads.");
                VERIFY_IS_NOT_NULL(cleared->GetBindingExpression(TextBlock::TextProperty));

                cleared->ClearValue(TextBlock::TextProperty);
                VERIFY_IS_NULL(cleared->GetBindingExpression(TextBlock::TextProperty));
                cleared->Text = L"local";

                panel->Children->Append(cleared);
                panel->Children->Append(bound);
                TestServices::WindowHelper->WindowContent = panel;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThreadChecked(L"Verify after load", [&]()
            {
                LOG_OUTPUT(L"After load: bound='%s' cleared='%s'", Str(bound->Text), Str(cleared->Text));
                VERIFY_ARE_EQUAL(ref new String(L"hello"), bound->Text, L"The uncleared binding resolves the name when its element loads.");
                auto expression = bound->GetBindingExpression(TextBlock::TextProperty);
                VERIFY_IS_NOT_NULL(expression);
                VERIFY_IS_TRUE(AreSameObject(source, expression->DataItem));

                VERIFY_ARE_EQUAL(ref new String(L"local"), cleared->Text);
                VERIFY_IS_NULL(cleared->GetBindingExpression(TextBlock::TextProperty));

                source->Tag = ref new String(L"changed");
                VERIFY_ARE_EQUAL(ref new String(L"changed"), bound->Text);
                VERIFY_ARE_EQUAL(ref new String(L"local"), cleared->Text, L"The cleared binding must not come back after load.");
            });

            RunOnUIThread([&]()
            {
                panel = nullptr;
                source = nullptr;
                cleared = nullptr;
                bound = nullptr;
            });
        });
    }

    void BindingExpressionLifecycleIntegrationTests::ClearingPendingElementNameBindingOnBrushBeforeMentorLoads()
    {
        TestCleanupWrapper cleanup;

        RunOnBothParserRoutes([&]()
        {
            StackPanel^ panel = nullptr;
            Border^ source = nullptr;
            Border^ clearedOwner = nullptr;
            Border^ boundOwner = nullptr;
            SolidColorBrush^ clearedBrush = nullptr;
            SolidColorBrush^ boundBrush = nullptr;

            RunOnUIThreadChecked(L"Load, bind the brushes and clear one before load", [&]()
            {
                panel = safe_cast<StackPanel^>(XamlReader::Load(
                    L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                    L"  <Border x:Name='src' Opacity='0.25' />"
                    L"</StackPanel>"));
                source = safe_cast<Border^>(panel->FindName(L"src"));
                VERIFY_IS_NOT_NULL(source);

                clearedOwner = ref new Border();
                boundOwner = ref new Border();
                clearedBrush = ref new SolidColorBrush(Microsoft::UI::Colors::Red);
                boundBrush = ref new SolidColorBrush(Microsoft::UI::Colors::Red);
                clearedOwner->Background = clearedBrush;
                boundOwner->Background = boundBrush;

                BindingOperations::SetBinding(clearedBrush, Brush::OpacityProperty, MakeElementNameBinding(L"src", L"Opacity"));
                BindingOperations::SetBinding(boundBrush, Brush::OpacityProperty, MakeElementNameBinding(L"src", L"Opacity"));
                LOG_OUTPUT(L"Pending brush opacity before load: %f", boundBrush->Opacity);
                VERIFY_ARE_EQUAL(1.0, boundBrush->Opacity, L"The name cannot be resolved before the owning element loads.");
                VERIFY_IS_FALSE(HasNoLocalValue(clearedBrush, Brush::OpacityProperty), L"The binding is the brush's local value.");

                clearedBrush->ClearValue(Brush::OpacityProperty);
                VERIFY_IS_TRUE(HasNoLocalValue(clearedBrush, Brush::OpacityProperty));

                panel->Children->Append(clearedOwner);
                panel->Children->Append(boundOwner);
                TestServices::WindowHelper->WindowContent = panel;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThreadChecked(L"Verify after load", [&]()
            {
                LOG_OUTPUT(L"After load: bound brush opacity=%f, cleared brush opacity=%f", boundBrush->Opacity, clearedBrush->Opacity);
                VERIFY_ARE_EQUAL(0.25, boundBrush->Opacity, L"The uncleared brush binding resolves when its owner loads.");
                VERIFY_IS_NOT_NULL(dynamic_cast<BindingExpression^>(boundBrush->ReadLocalValue(Brush::OpacityProperty)));

                VERIFY_ARE_EQUAL(1.0, clearedBrush->Opacity);
                VERIFY_IS_TRUE(HasNoLocalValue(clearedBrush, Brush::OpacityProperty));

                source->Opacity = 0.5;
                LOG_OUTPUT(L"After the source changed: bound brush opacity=%f, cleared brush opacity=%f", boundBrush->Opacity, clearedBrush->Opacity);
                VERIFY_ARE_EQUAL(0.5, boundBrush->Opacity);
                VERIFY_ARE_EQUAL(1.0, clearedBrush->Opacity, L"The cleared brush binding must not come back after load.");
            });

            RunOnUIThread([&]()
            {
                panel = nullptr;
                source = nullptr;
                clearedOwner = nullptr;
                boundOwner = nullptr;
                clearedBrush = nullptr;
                boundBrush = nullptr;
            });
        });
    }

    void BindingExpressionLifecycleIntegrationTests::ElementNameBindingOnUserControlBrushUsesUserControlMentor()
    {
        TestCleanupWrapper cleanup;

        RunOnBothParserRoutes([&]()
        {
            StackPanel^ panel = nullptr;
            Border^ source = nullptr;
            UserControl^ userControl = nullptr;

            RunOnUIThreadChecked(L"Load the UserControl scene", [&]()
            {
                panel = safe_cast<StackPanel^>(XamlReader::Load(
                    L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                    L"  <Border x:Name='src' Opacity='0.25' />"
                    L"  <UserControl x:Name='uc'>"
                    L"    <UserControl.Background>"
                    L"      <SolidColorBrush Color='Red' Opacity='{Binding ElementName=src, Path=Opacity}' />"
                    L"    </UserControl.Background>"
                    L"    <TextBlock Text='content' />"
                    L"  </UserControl>"
                    L"</StackPanel>"));
                source = safe_cast<Border^>(panel->FindName(L"src"));
                userControl = safe_cast<UserControl^>(panel->FindName(L"uc"));
                VERIFY_IS_NOT_NULL(source);
                VERIFY_IS_NOT_NULL(userControl);
                TestServices::WindowHelper->WindowContent = panel;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThreadChecked(L"Verify the brush binding", [&]()
            {
                auto brush = dynamic_cast<SolidColorBrush^>(userControl->Background);
                VERIFY_IS_NOT_NULL(brush);
                LOG_OUTPUT(L"UserControl brush opacity after load: %f", brush->Opacity);
                VERIFY_IS_NOT_NULL(dynamic_cast<BindingExpression^>(brush->ReadLocalValue(Brush::OpacityProperty)));
                VERIFY_ARE_EQUAL(0.25, brush->Opacity);

                source->Opacity = 0.5;
                LOG_OUTPUT(L"UserControl brush opacity after the source changed: %f", brush->Opacity);
                VERIFY_ARE_EQUAL(0.5, brush->Opacity);
            });

            RunOnUIThread([&]()
            {
                panel = nullptr;
                source = nullptr;
                userControl = nullptr;
            });
        });
    }

    void BindingExpressionLifecycleIntegrationTests::ElementNameOnUserControlBrushesSearchesMatchingNamescope()
    {
        TestCleanupWrapper cleanup;

        Grid^ outer = nullptr;
        UserControl^ userControl = nullptr;
        FrameworkElement^ innerLayoutRoot = nullptr;
        FrameworkElement^ outerLayoutRoot = nullptr;
        SolidColorBrush^ backgroundBrush = nullptr;
        SolidColorBrush^ resourceBrush = nullptr;
        SolidColorBrush^ outerOnlyResourceBrush = nullptr;

        RunOnUIThreadChecked(L"Build the two-namescope scene", [&]()
        {
            // The outer namescope and the UserControl's own namescope (created by LoadComponent) both define
            // 'layoutRoot'; only the outer namescope defines 'outerOnly'.
            outer = safe_cast<Grid^>(XamlReader::Load(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"<Border x:Name='layoutRoot' Opacity='0.25' /><Border x:Name='outerOnly' Opacity='0.75' /></Grid>"));
            userControl = ref new UserControl();
            Application::LoadComponent(
                userControl,
                ref new ::Windows::Foundation::Uri(L"ms-appx:///resources/native/framework/parser/UserControlNamescopeWithoutReferencedResources.xaml"),
                ComponentResourceLocation::Application);

            innerLayoutRoot = dynamic_cast<FrameworkElement^>(userControl->FindName(L"layoutRoot"));
            outerLayoutRoot = dynamic_cast<FrameworkElement^>(outer->FindName(L"layoutRoot"));
            VERIFY_IS_NOT_NULL(dynamic_cast<Grid^>(innerLayoutRoot), L"The UserControl's namescope must contain its own layoutRoot Grid.");
            VERIFY_IS_NOT_NULL(dynamic_cast<Border^>(outerLayoutRoot), L"The outer namescope must contain the layoutRoot Border.");
            VERIFY_IS_NULL(userControl->FindName(L"outerOnly"), L"The UserControl's namescope must not contain outer names.");
            innerLayoutRoot->Opacity = 0.5;

            // A brush used as the UserControl's Background (not a resource of it).
            backgroundBrush = ref new SolidColorBrush(Microsoft::UI::Colors::Red);
            BindingOperations::SetBinding(backgroundBrush, Brush::OpacityProperty, MakeElementNameBinding(L"layoutRoot", L"Opacity"));
            userControl->Background = backgroundBrush;

            // Brushes in the UserControl's Resources.
            resourceBrush = dynamic_cast<SolidColorBrush^>(userControl->Resources->Lookup(L"globalResourceBrush"));
            VERIFY_IS_NOT_NULL(resourceBrush, L"The component defines globalResourceBrush in UserControl.Resources.");
            BindingOperations::SetBinding(resourceBrush, Brush::OpacityProperty, MakeElementNameBinding(L"layoutRoot", L"Opacity"));
            outerOnlyResourceBrush = ref new SolidColorBrush(Microsoft::UI::Colors::Blue);
            userControl->Resources->Insert(L"outerOnlyResourceBrush", outerOnlyResourceBrush);
            BindingOperations::SetBinding(outerOnlyResourceBrush, Brush::OpacityProperty, MakeElementNameBinding(L"outerOnly", L"Opacity"));

            outer->Children->Append(userControl);
            TestServices::WindowHelper->WindowContent = outer;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThreadChecked(L"Verify which namescope each binding searched", [&]()
        {
            LOG_OUTPUT(L"After load: background brush %f, resource brush %f, outer-only resource brush %f",
                backgroundBrush->Opacity, resourceBrush->Opacity, outerOnlyResourceBrush->Opacity);
            VERIFY_ARE_EQUAL(0.25, backgroundBrush->Opacity, L"The Background brush resolves the name where the UserControl lives (the outer Border).");
            VERIFY_ARE_EQUAL(0.5, resourceBrush->Opacity, L"A brush in UserControl.Resources resolves the name in the UserControl's own namescope (its Grid).");
            VERIFY_ARE_EQUAL(1.0, outerOnlyResourceBrush->Opacity, L"A name that exists only outside the UserControl is not found from its Resources.");
            VERIFY_IS_NOT_NULL(dynamic_cast<BindingExpression^>(outerOnlyResourceBrush->ReadLocalValue(Brush::OpacityProperty)), L"The unresolved binding stays set.");

            innerLayoutRoot->Opacity = 0.6;
            outerLayoutRoot->Opacity = 0.3;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThreadChecked(L"Verify the bindings follow their own sources", [&]()
        {
            LOG_OUTPUT(L"After the sources changed: background brush %f, resource brush %f, outer-only resource brush %f",
                backgroundBrush->Opacity, resourceBrush->Opacity, outerOnlyResourceBrush->Opacity);
            // Opacity is stored with single precision.
            VERIFY_IS_TRUE(std::fabs(0.3 - backgroundBrush->Opacity) < 1e-6, L"The Background brush follows the outer Border.");
            VERIFY_IS_TRUE(std::fabs(0.6 - resourceBrush->Opacity) < 1e-6, L"The resource brush follows the UserControl's Grid.");
            VERIFY_ARE_EQUAL(1.0, outerOnlyResourceBrush->Opacity);
        });

        RunOnUIThread([&]()
        {
            TestServices::WindowHelper->WindowContent = nullptr;
            outer = nullptr;
            userControl = nullptr;
            innerLayoutRoot = nullptr;
            outerLayoutRoot = nullptr;
            backgroundBrush = nullptr;
            resourceBrush = nullptr;
            outerOnlyResourceBrush = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    void BindingExpressionLifecycleIntegrationTests::UpdateSourceWithUnresolvedPathIsNoOp()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThreadChecked(L"UpdateSource with an unresolved path", [&]()
        {
            auto source = ref new TextBlock();
            source->Text = L"source";
            source->Tag = ref new String(L"tag");

            auto makeExplicitBinding = [&](Platform::String^ path)
            {
                auto binding = MakeBinding(path);
                binding->Source = source;
                binding->Mode = BindingMode::TwoWay;
                binding->UpdateSourceTrigger = UpdateSourceTrigger::Explicit;
                return binding;
            };

            auto unresolved = ref new TextBox();
            unresolved->SetBinding(TextBox::TextProperty, makeExplicitBinding(L"DoesNotExist"));
            auto unresolvedExpression = unresolved->GetBindingExpression(TextBox::TextProperty);
            VERIFY_IS_NOT_NULL(unresolvedExpression);
            LOG_OUTPUT(L"Unresolved binding initial text: '%s'", Str(unresolved->Text));

            unresolved->Text = L"x";
            unresolvedExpression->UpdateSource();

            LOG_OUTPUT(L"After UpdateSource: source Text='%s', target Text='%s'", Str(source->Text), Str(unresolved->Text));
            VERIFY_ARE_EQUAL(ref new String(L"source"), source->Text);
            VERIFY_ARE_EQUAL(ref new String(L"tag"), safe_cast<String^>(source->Tag));
            VERIFY_ARE_EQUAL(ref new String(L"x"), unresolved->Text);
            VERIFY_IS_NOT_NULL(unresolved->GetBindingExpression(TextBox::TextProperty), L"The binding stays attached.");

            // Control: the same call on a resolvable path writes the target value to the source.
            auto resolved = ref new TextBox();
            resolved->SetBinding(TextBox::TextProperty, makeExplicitBinding(L"Text"));
            VERIFY_ARE_EQUAL(ref new String(L"source"), resolved->Text);
            resolved->Text = L"y";
            VERIFY_ARE_EQUAL(ref new String(L"source"), source->Text, L"Explicit bindings wait for UpdateSource.");
            resolved->GetBindingExpression(TextBox::TextProperty)->UpdateSource();
            VERIFY_ARE_EQUAL(ref new String(L"y"), source->Text);
            VERIFY_ARE_EQUAL(ref new String(L"x"), unresolved->Text, L"A source change does not reach a target whose path is unresolved.");
        });
    }

    void BindingExpressionLifecycleIntegrationTests::ExpressionKeptAfterTargetReleaseIgnoresSourceChanges()
    {
        TestCleanupWrapper cleanup;

        Border^ source = nullptr;
        CollectionViewSource^ viewSource = nullptr;
        BindingExpression^ sourceExpression = nullptr;
        BindingExpression^ viewExpression = nullptr;
        Platform::WeakReference sourceTargetWeak;
        Platform::WeakReference viewTargetWeak;

        RunOnUIThreadChecked(L"Bind two detached TextBlocks", [&]()
        {
            source = ref new Border();
            source->Tag = L"first";
            auto items = ref new Platform::Collections::Vector<Platform::Object^>();
            items->Append(L"item");
            viewSource = ref new CollectionViewSource();
            viewSource->Source = items;

            // The targets only live in this scope; the test keeps nothing but their binding expressions.
            auto sourceTarget = ref new TextBlock();
            auto sourceBinding = MakeBinding(L"Tag");
            sourceBinding->Source = source;
            sourceTarget->SetBinding(TextBlock::TextProperty, sourceBinding);
            VERIFY_ARE_EQUAL(0, String::CompareOrdinal(L"first", sourceTarget->Text));

            // Positive control: while the target is alive, a source change reaches it.
            source->Tag = L"second";
            VERIFY_ARE_EQUAL(0, String::CompareOrdinal(L"second", sourceTarget->Text), L"A live binding follows the source.");

            auto viewTarget = ref new TextBlock();
            auto viewBinding = MakeBinding(nullptr);
            viewBinding->Source = viewSource;
            viewTarget->SetBinding(FrameworkElement::TagProperty, viewBinding);

            sourceExpression = sourceTarget->GetBindingExpression(TextBlock::TextProperty);
            viewExpression = viewTarget->GetBindingExpression(FrameworkElement::TagProperty);
            VERIFY_IS_NOT_NULL(sourceExpression);
            VERIFY_IS_NOT_NULL(viewExpression);
            sourceTargetWeak = Platform::WeakReference(sourceTarget);
            viewTargetWeak = Platform::WeakReference(viewTarget);
        });

        // Let XAML finish releasing the targets.
        TestServices::WindowHelper->WaitForIdle();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThreadChecked(L"Change the sources after the targets are gone", [&]()
        {
            auto release = wil::scope_exit([&]()
            {
                sourceExpression = nullptr;
                viewExpression = nullptr;
                viewSource = nullptr;
                source = nullptr;
            });

            VERIFY_IS_NULL(sourceTargetWeak.Resolve<TextBlock>(), L"The first target element no longer exists.");
            VERIFY_IS_NULL(viewTargetWeak.Resolve<TextBlock>(), L"The second target element no longer exists.");

            source->Tag = L"third";
            auto items = ref new Platform::Collections::Vector<Platform::Object^>();
            items->Append(L"other item");
            viewSource->Source = items;

            VERIFY_IS_TRUE(AreSameObject(source, sourceExpression->DataItem), L"The expression still reports its source.");
            VERIFY_IS_NOT_NULL(viewExpression->DataItem, L"The CollectionViewSource expression still reports a data item.");
        });
        TestServices::WindowHelper->WaitForIdle();
    }
} } } } } }
