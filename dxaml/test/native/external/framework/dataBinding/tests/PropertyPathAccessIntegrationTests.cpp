// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "PropertyPathAccessIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <RuntimeEnabledFeatureOverride.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace DataBinding {

    namespace
    {
        // These tests are data driven on PerfOptIn ({true,false}). The row value selects the property-path accessor used
        // for DependencyObject path steps: false forces the classic DependencyObjectPropertyAccess path, true the inline
        // accessor. WindowHelper::InitializeXamlCore already applies the row value during TestSetup; the scenario also
        // applies it explicitly through a scoped override, which restores the previous state when it ends.
        bool GetPerfOptInRowValue()
        {
            WEX::Common::String value;
            VERIFY_SUCCEEDED(WEX::TestExecution::TestData::TryGetValue(L"PerfOptIn", value));
            return value.CompareNoCase(L"true") == 0;
        }

        template <typename TScenario>
        void RunWithPerfOptInRow(TScenario&& scenario)
        {
            const bool perfOptIn = GetPerfOptInRowValue();
            LOG_OUTPUT(L"PerfOptIn row %s: %s property-path accessor.",
                perfOptIn ? L"true" : L"false",
                perfOptIn ? L"inline" : L"classic DependencyObjectPropertyAccess");
            RuntimeEnabledFeatureOverride perfOptInOverride(RuntimeFeatureBehavior::RuntimeEnabledFeature::ForcePerfOptIn, perfOptIn);
            scenario();
        }

        xaml_data::Binding^ CreateBinding(Platform::Object^ source, Platform::String^ path, xaml_data::BindingMode mode)
        {
            auto binding = ref new xaml_data::Binding();
            binding->Source = source;
            binding->Path = ref new xaml::PropertyPath(path);
            binding->Mode = mode;
            return binding;
        }

        xaml_data::Binding^ CreateDataContextBinding(Platform::String^ path)
        {
            auto binding = ref new xaml_data::Binding();
            if (path != nullptr)
            {
                binding->Path = ref new xaml::PropertyPath(path);
            }
            return binding;
        }

        // A DataContext source object: a Border whose Tag holds a string.
        xaml_controls::Border^ CreateTagSource(Platform::String^ tag)
        {
            auto source = ref new xaml_controls::Border();
            source->Tag = tag;
            return source;
        }

        Platform::String^ GetRuntimeClassNameOf(Platform::Object^ value)
        {
            Microsoft::WRL::Wrappers::HString name;
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(value)->GetRuntimeClassName(name.GetAddressOf()));
            return ref new Platform::String(name.GetRawBuffer(nullptr));
        }

        Platform::String^ AsString(Platform::Object^ value)
        {
            return dynamic_cast<Platform::String^>(value);
        }

        void VerifyString(const wchar_t* expected, Platform::Object^ value)
        {
            auto actual = AsString(value);
            VERIFY_IS_NOT_NULL(actual);
            LOG_OUTPUT(L"  value '%s' (expected '%s')", actual->Data(), expected);
            VERIFY_ARE_EQUAL(0, wcscmp(expected, actual->Data()));
        }
    }

    bool PropertyPathAccessIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool PropertyPathAccessIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool PropertyPathAccessIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void PropertyPathAccessIntegrationTests::TwoWayBindingWritesBackToDependencyObjectSource()
    {
        TestCleanupWrapper cleanup;

        RunWithPerfOptInRow([]()
        {
            RunOnUIThread([]()
            {
                auto source = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
                auto target = ref new xaml_controls::Border();
                target->SetBinding(xaml::UIElement::OpacityProperty, CreateBinding(source, L"Opacity", xaml_data::BindingMode::TwoWay));
                VERIFY_ARE_EQUAL(1.0, target->Opacity);

                LOG_OUTPUT(L"A target change is written back to the source property.");
                target->Opacity = 0.25;
                VERIFY_ARE_EQUAL(0.25, source->Opacity);
                VERIFY_ARE_EQUAL(0.25, target->Opacity);

                LOG_OUTPUT(L"The binding still follows source changes after the write-back.");
                source->Opacity = 0.5;
                VERIFY_ARE_EQUAL(0.5, target->Opacity);

                target->Opacity = 0.0;
                VERIFY_ARE_EQUAL(0.0, source->Opacity);
            });
        });
    }

    void PropertyPathAccessIntegrationTests::BindingFollowsSourceDependencyPropertyChanges()
    {
        TestCleanupWrapper cleanup;

        RunWithPerfOptInRow([]()
        {
            RunOnUIThread([]()
            {
                auto source = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
                source->Opacity = 0.75;
                auto target = ref new xaml_controls::Border();
                target->SetBinding(xaml::UIElement::OpacityProperty, CreateBinding(source, L"Opacity", xaml_data::BindingMode::OneWay));
                VERIFY_ARE_EQUAL(0.75, target->Opacity);

                source->Opacity = 0.5;
                VERIFY_ARE_EQUAL(0.5, target->Opacity);

                LOG_OUTPUT(L"Changing another property of the source does not change the target.");
                source->Color = Microsoft::UI::Colors::Blue;
                VERIFY_ARE_EQUAL(0.5, target->Opacity);

                LOG_OUTPUT(L"After the binding is cleared, source changes no longer reach the target.");
                target->ClearValue(xaml::UIElement::OpacityProperty);
                VERIFY_ARE_EQUAL(1.0, target->Opacity);
                source->Opacity = 0.25;
                VERIFY_ARE_EQUAL(1.0, target->Opacity);
            });
        });
    }

    void PropertyPathAccessIntegrationTests::BindingReconnectsWhenIntermediateSourceIsReplaced()
    {
        TestCleanupWrapper cleanup;

        RunWithPerfOptInRow([]()
        {
            RunOnUIThread([]()
            {
                auto firstBrush = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
                firstBrush->Opacity = 0.25;
                auto rectangle = ref new xaml_shapes::Rectangle();
                rectangle->Fill = firstBrush;

                auto target = ref new xaml_controls::Border();
                target->SetBinding(xaml::UIElement::OpacityProperty, CreateBinding(rectangle, L"Fill.Opacity", xaml_data::BindingMode::OneWay));
                VERIFY_ARE_EQUAL(0.25, target->Opacity);

                LOG_OUTPUT(L"Replacing Fill with a brush of the same type.");
                auto secondBrush = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Green);
                secondBrush->Opacity = 0.5;
                rectangle->Fill = secondBrush;
                VERIFY_ARE_EQUAL(0.5, target->Opacity);

                LOG_OUTPUT(L"The replaced brush is no longer observed; the new one is.");
                firstBrush->Opacity = 0.875;
                VERIFY_ARE_EQUAL(0.5, target->Opacity);
                secondBrush->Opacity = 0.625;
                VERIFY_ARE_EQUAL(0.625, target->Opacity);

                LOG_OUTPUT(L"Replacing Fill with a brush of a different type.");
                auto gradient = ref new xaml_media::LinearGradientBrush();
                gradient->Opacity = 0.375;
                rectangle->Fill = gradient;
                VERIFY_ARE_EQUAL(0.375, target->Opacity);
                secondBrush->Opacity = 0.125;
                VERIFY_ARE_EQUAL(0.375, target->Opacity);

                LOG_OUTPUT(L"Clearing Fill breaks the path; the target falls back to the Opacity default.");
                rectangle->Fill = nullptr;
                VERIFY_ARE_EQUAL(1.0, target->Opacity);
            });
        });
    }

    void PropertyPathAccessIntegrationTests::DataContextBindingResolvesFromParentDataContext()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::Grid^ root = nullptr;
        xaml_controls::Border^ child = nullptr;
        xaml_controls::TextBlock^ grandchild = nullptr;

        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::Grid();
            root->DataContext = CreateTagSource(L"first");

            child = ref new xaml_controls::Border();
            child->Tag = L"own tag";
            child->SetBinding(xaml::FrameworkElement::DataContextProperty, CreateDataContextBinding(L"Tag"));

            LOG_OUTPUT(L"Without a parent, the DataContext binding has no source.");
            VERIFY_IS_NULL(child->DataContext);

            grandchild = ref new xaml_controls::TextBlock();
            grandchild->SetBinding(xaml_controls::TextBlock::TextProperty, CreateDataContextBinding(nullptr));
            child->Child = grandchild;

            root->Children->Append(child);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"The binding resolves against the parent's DataContext, not the element's own Tag.");
            VerifyString(L"first", child->DataContext);

            LOG_OUTPUT(L"Descendants inherit the bound DataContext.");
            VerifyString(L"first", grandchild->DataContext);
            VERIFY_ARE_EQUAL(0, wcscmp(L"first", grandchild->Text->Data()));

            LOG_OUTPUT(L"The parent's own DataContext is unchanged.");
            VerifyString(L"first", safe_cast<xaml_controls::Border^>(root->DataContext)->Tag);
        });
    }

    void PropertyPathAccessIntegrationTests::BoundDataContextChildTracksAncestorDataContextChanges()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::Grid^ root = nullptr;
        xaml_controls::StackPanel^ middle = nullptr;
        xaml_controls::Border^ child = nullptr;
        xaml_controls::TextBlock^ grandchild = nullptr;
        auto grandchildDataContexts = std::make_shared<std::vector<Platform::Object^>>();

        // The grandchild inherits the DataContext of its bound parent, so every DataContextChanged it receives must carry
        // that parent's resolved value (a string), never the ancestor's DataContext object or another value.
        auto verifyNotifications = [grandchildDataContexts](const wchar_t* expected)
        {
            LOG_OUTPUT(L"  %u DataContextChanged notification(s) on the grandchild.", static_cast<unsigned int>(grandchildDataContexts->size()));
            VERIFY_IS_TRUE(grandchildDataContexts->size() >= 1);
            for (auto value : *grandchildDataContexts)
            {
                auto text = dynamic_cast<Platform::String^>(value);
                LOG_OUTPUT(L"    NewValue: %s", value == nullptr ? L"(null)" : (text != nullptr ? text->Data() : L"(not a string)"));
                if (expected == nullptr)
                {
                    VERIFY_IS_NULL(value);
                }
                else
                {
                    VERIFY_IS_NOT_NULL(text);
                    if (text != nullptr)
                    {
                        VERIFY_ARE_EQUAL(0, wcscmp(expected, text->Data()));
                    }
                }
            }
        };

        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::Grid();
            root->DataContext = CreateTagSource(L"first");

            middle = ref new xaml_controls::StackPanel();
            child = ref new xaml_controls::Border();
            child->SetBinding(xaml::FrameworkElement::DataContextProperty, CreateDataContextBinding(L"Tag"));
            grandchild = ref new xaml_controls::TextBlock();
            grandchild->SetBinding(xaml_controls::TextBlock::TextProperty, CreateDataContextBinding(nullptr));
            child->Child = grandchild;
            middle->Children->Append(child);
            root->Children->Append(middle);

            grandchild->DataContextChanged += ref new wf::TypedEventHandler<xaml::FrameworkElement^, xaml::DataContextChangedEventArgs^>(
                [grandchildDataContexts](xaml::FrameworkElement^, xaml::DataContextChangedEventArgs^ args)
                {
                    grandchildDataContexts->push_back(args->NewValue);
                });

            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VerifyString(L"first", child->DataContext);
            VerifyString(L"first", grandchild->DataContext);
            LOG_OUTPUT(L"While entering the tree the grandchild only ever saw the bound parent's value.");
            verifyNotifications(L"first");
            grandchildDataContexts->clear();

            LOG_OUTPUT(L"Changing the root DataContext re-evaluates the bound child DataContext.");
            root->DataContext = CreateTagSource(L"second");
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VerifyString(L"second", child->DataContext);
            VerifyString(L"second", grandchild->DataContext);
            VERIFY_ARE_EQUAL(0, wcscmp(L"second", grandchild->Text->Data()));
            VERIFY_IS_TRUE(middle->ReadLocalValue(xaml::FrameworkElement::DataContextProperty) == xaml::DependencyProperty::UnsetValue);

            LOG_OUTPUT(L"The grandchild was notified only with the re-evaluated value.");
            verifyNotifications(L"second");
            grandchildDataContexts->clear();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Setting the root DataContext to null clears the bound child DataContext.");
            root->DataContext = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(child->DataContext);
            VERIFY_IS_NULL(grandchild->DataContext);
            verifyNotifications(nullptr);
        });
    }

    void PropertyPathAccessIntegrationTests::BindingReconnectsTypeSpecificPropertyAcrossSourceTypes()
    {
        TestCleanupWrapper cleanup;

        RunWithPerfOptInRow([]()
        {
            RunOnUIThread([]()
            {
                // TextBlock.Text and TextBox.Text are different properties with the same name, so replacing the intermediate
                // object with the other type must resolve the last path step again instead of reusing the previous property.
                auto host = ref new xaml_controls::Border();
                auto textBlock = ref new xaml_controls::TextBlock();
                textBlock->Text = L"block one";
                host->Child = textBlock;

                auto target = ref new xaml_controls::TextBlock();
                target->SetBinding(xaml_controls::TextBlock::TextProperty, CreateBinding(host, L"Child.Text", xaml_data::BindingMode::OneWay));
                VERIFY_ARE_EQUAL(0, wcscmp(L"block one", target->Text->Data()));

                LOG_OUTPUT(L"Replacing the TextBlock child with a TextBox reads TextBox.Text.");
                auto textBox = ref new xaml_controls::TextBox();
                textBox->Text = L"box one";
                host->Child = textBox;
                VERIFY_ARE_EQUAL(0, wcscmp(L"box one", target->Text->Data()));
                textBox->Text = L"box two";
                VERIFY_ARE_EQUAL(0, wcscmp(L"box two", target->Text->Data()));
                textBlock->Text = L"block ignored";
                VERIFY_ARE_EQUAL(0, wcscmp(L"box two", target->Text->Data()));

                LOG_OUTPUT(L"Replacing the TextBox with another TextBox keeps following TextBox.Text.");
                auto secondTextBox = ref new xaml_controls::TextBox();
                secondTextBox->Text = L"box three";
                host->Child = secondTextBox;
                VERIFY_ARE_EQUAL(0, wcscmp(L"box three", target->Text->Data()));
                textBox->Text = L"box ignored";
                VERIFY_ARE_EQUAL(0, wcscmp(L"box three", target->Text->Data()));

                LOG_OUTPUT(L"Replacing it with a TextBlock again reads TextBlock.Text.");
                auto secondTextBlock = ref new xaml_controls::TextBlock();
                secondTextBlock->Text = L"block two";
                host->Child = secondTextBlock;
                VERIFY_ARE_EQUAL(0, wcscmp(L"block two", target->Text->Data()));
                secondTextBlock->Text = L"block three";
                VERIFY_ARE_EQUAL(0, wcscmp(L"block three", target->Text->Data()));
                secondTextBox->Text = L"box ignored";
                VERIFY_ARE_EQUAL(0, wcscmp(L"block three", target->Text->Data()));
            });
        });
    }

    void PropertyPathAccessIntegrationTests::DataContextBindingInsideInlineUIContainerUsesVisualParent()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::RichTextBlock^ richTextBlock = nullptr;
        xaml_controls::Border^ child = nullptr;
        xaml_controls::TextBlock^ grandchild = nullptr;

        // An element hosted by an InlineUIContainer has the container (a TextElement, not a FrameworkElement) as its
        // logical parent. A {Binding} on its DataContext therefore resolves against the DataContext of its visual
        // parent, the hosting RichTextBlock.
        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            root->DataContext = L"root context";
            richTextBlock = ref new xaml_controls::RichTextBlock();
            richTextBlock->DataContext = L"host context";

            child = ref new xaml_controls::Border();
            child->Width = 40;
            child->Height = 20;
            child->SetBinding(xaml::FrameworkElement::DataContextProperty, CreateDataContextBinding(nullptr));
            grandchild = ref new xaml_controls::TextBlock();
            grandchild->SetBinding(xaml_controls::TextBlock::TextProperty, CreateDataContextBinding(nullptr));
            child->Child = grandchild;

            auto container = ref new xaml_docs::InlineUIContainer();
            container->Child = child;
            auto paragraph = ref new xaml_docs::Paragraph();
            paragraph->Inlines->Append(container);
            richTextBlock->Blocks->Append(paragraph);
            root->Children->Append(richTextBlock);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto visualParent = xaml_media::VisualTreeHelper::GetParent(child);
            LOG_OUTPUT(L"Logical parent is %s; visual parent is %s.",
                child->Parent == nullptr ? L"null" : L"set",
                visualParent == nullptr ? L"null" : GetRuntimeClassNameOf(visualParent)->Data());

            LOG_OUTPUT(L"The bound DataContext resolves to the hosting RichTextBlock's DataContext.");
            VerifyString(L"host context", child->DataContext);
            VerifyString(L"host context", grandchild->DataContext);
            VERIFY_ARE_EQUAL(0, wcscmp(L"host context", grandchild->Text->Data()));
        });
    }

    void PropertyPathAccessIntegrationTests::SourceBoundDataContextIsForwardedOnAncestorDataContextChange()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::Grid^ root = nullptr;
        xaml_controls::Border^ child = nullptr;
        xaml_controls::TextBlock^ grandchild = nullptr;
        xaml_controls::Border^ source = nullptr;
        auto grandchildDataContexts = std::make_shared<std::vector<Platform::Object^>>();

        // The child's DataContext is bound to an explicit Source, so it does not depend on the inherited DataContext and
        // has no DataContextChanged listener of its own. When an ancestor's DataContext changes, the child must pass its
        // own bound DataContext (not the ancestor's new value) on to its descendants.
        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::Grid();
            root->DataContext = CreateTagSource(L"root first");

            source = ref new xaml_controls::Border();
            source->Tag = L"bound value";

            child = ref new xaml_controls::Border();
            child->SetBinding(xaml::FrameworkElement::DataContextProperty, CreateBinding(source, L"Tag", xaml_data::BindingMode::OneWay));
            grandchild = ref new xaml_controls::TextBlock();
            grandchild->SetBinding(xaml_controls::TextBlock::TextProperty, CreateDataContextBinding(nullptr));
            child->Child = grandchild;
            root->Children->Append(child);

            grandchild->DataContextChanged += ref new wf::TypedEventHandler<xaml::FrameworkElement^, xaml::DataContextChangedEventArgs^>(
                [grandchildDataContexts](xaml::FrameworkElement^, xaml::DataContextChangedEventArgs^ args)
                {
                    grandchildDataContexts->push_back(args->NewValue);
                });

            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VerifyString(L"bound value", child->DataContext);
            VerifyString(L"bound value", grandchild->DataContext);
            VERIFY_ARE_EQUAL(0, wcscmp(L"bound value", grandchild->Text->Data()));
            grandchildDataContexts->clear();

            LOG_OUTPUT(L"Changing the root DataContext.");
            root->DataContext = CreateTagSource(L"root second");
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"The child keeps its bound DataContext and the grandchild still sees it.");
            VerifyString(L"bound value", child->DataContext);
            VerifyString(L"bound value", grandchild->DataContext);
            VERIFY_ARE_EQUAL(0, wcscmp(L"bound value", grandchild->Text->Data()));

            LOG_OUTPUT(L"%u DataContextChanged notification(s) on the grandchild.", static_cast<unsigned int>(grandchildDataContexts->size()));
            VERIFY_IS_TRUE(grandchildDataContexts->size() >= 1);
            for (auto value : *grandchildDataContexts)
            {
                auto text = dynamic_cast<Platform::String^>(value);
                LOG_OUTPUT(L"  NewValue: %s", value == nullptr ? L"(null)" : (text != nullptr ? text->Data() : L"(not a string)"));
                VERIFY_IS_NOT_NULL(text);
                if (text != nullptr)
                {
                    VERIFY_ARE_EQUAL(0, wcscmp(L"bound value", text->Data()));
                }
            }
            grandchildDataContexts->clear();

            LOG_OUTPUT(L"Changing the bound source value updates the child and the grandchild.");
            source->Tag = L"bound second";
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VerifyString(L"bound second", child->DataContext);
            VerifyString(L"bound second", grandchild->DataContext);
            VERIFY_ARE_EQUAL(0, wcscmp(L"bound second", grandchild->Text->Data()));
        });
    }

} } } } } }
