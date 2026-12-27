// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ComboBoxCoverageIntegrationTests.h"
#include "ComboBoxCoverageTestHelpers.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include <ControlHelper.h>
#include <ComboBoxHelper.h>
#include <FocusTestHelper.h>
#include <BackButtonHelper.h>

#include <limits>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace ComboBoxCoverageIntegrationTestTypes {

    // What a derived ComboBox sees in its OnDropDownOpened/OnDropDownClosed overrides. Shared through a shared_ptr so
    // late callbacks never touch the test method's stack; 'events' counts the public events.
    struct DropDownOverrideLog
    {
        bool callBase = true;
        int openedOverrideCount = 0;
        int closedOverrideCount = 0;
        int openedEventCountSeenByOverride = -1;
        int closedEventCountSeenByOverride = -1;
        bool openedArgsSourceIsSelf = false;
        bool closedArgsSourceIsSelf = false;
        std::shared_ptr<Microsoft::UI::Xaml::Tests::Controls::ComboBox::CoverageHelpers::DropDownLog> events;
        std::shared_ptr<Event> closedOverrideEvent = std::make_shared<Event>();
    };

    // Constructing InputValidationContext directly (no derived class) makes InputValidationContextFactory::CreateInstanceImpl
    // write the new object through the null inner pointer of a non-aggregated activation and crash the process. A derived
    // class is activated through the aggregated path, which is the route used here.
    ref class CbCovValidationContext sealed : public xaml_controls::InputValidationContext
    {
    internal:
        CbCovValidationContext(Platform::String^ memberName, bool isRequired)
            : xaml_controls::InputValidationContext(memberName, isRequired)
        {
        }
    };

    ref class CbCovDropDownOverrideComboBox sealed : public xaml_controls::ComboBox
    {
    internal:
        CbCovDropDownOverrideComboBox(std::shared_ptr<DropDownOverrideLog> log)
            : m_log(log)
        {}

    public:
        virtual void OnDropDownOpened(Platform::Object^ e) override
        {
            ++m_log->openedOverrideCount;
            m_log->openedEventCountSeenByOverride = m_log->events->openedCount;
            m_log->openedArgsSourceIsSelf = IsOriginalSourceSelf(e);
            if (m_log->callBase)
            {
                xaml_controls::ComboBox::OnDropDownOpened(e);
            }
        }

        virtual void OnDropDownClosed(Platform::Object^ e) override
        {
            ++m_log->closedOverrideCount;
            m_log->closedEventCountSeenByOverride = m_log->events->closedCount;
            m_log->closedArgsSourceIsSelf = IsOriginalSourceSelf(e);
            if (m_log->callBase)
            {
                xaml_controls::ComboBox::OnDropDownClosed(e);
            }
            m_log->closedOverrideEvent->Set();
        }

    private:
        bool IsOriginalSourceSelf(Platform::Object^ e)
        {
            auto args = dynamic_cast<xaml::RoutedEventArgs^>(e);
            return args != nullptr && ControlHelper::AreSameObject(args->OriginalSource, this);
        }

        std::shared_ptr<DropDownOverrideLog> m_log;
    };

    enum class InputOverrideMode
    {
        None,
        KeyDownHandled,
        KeyDownDisables,
        KeyUpDisables,
        WheelDisables,
        PointerPressedDisables,
        PointerReleasedDisables,
        PointerPressedHandled,
        PointerReleasedHandled,
    };

    // What the next matching input override does before it calls the base ComboBox implementation. The action is
    // applied once and the mode then resets to None.
    struct InputOverrideLog
    {
        InputOverrideMode mode = InputOverrideMode::None;
        int keyDownCount = 0;
        int wheelCount = 0;
        int appliedCount = 0;
        InputOverrideMode lastApplied = InputOverrideMode::None;
        // Injected input is processed asynchronously, so WaitForIdle alone can return before it arrives.
        Event wheelEvent;
        Event appliedEvent;
    };

    ref class CbCovInputOverrideComboBox sealed : public xaml_controls::ComboBox
    {
    internal:
        CbCovInputOverrideComboBox(std::shared_ptr<InputOverrideLog> log)
            : m_log(log)
        {}

    protected:
        virtual void OnKeyDown(xaml_input::KeyRoutedEventArgs^ e) override
        {
            ++m_log->keyDownCount;
            if (TryApply(InputOverrideMode::KeyDownHandled))
            {
                e->Handled = true;
            }
            DisableIf(InputOverrideMode::KeyDownDisables);
            xaml_controls::ComboBox::OnKeyDown(e);
        }

        virtual void OnKeyUp(xaml_input::KeyRoutedEventArgs^ e) override
        {
            DisableIf(InputOverrideMode::KeyUpDisables);
            xaml_controls::ComboBox::OnKeyUp(e);
        }

        virtual void OnPointerWheelChanged(xaml_input::PointerRoutedEventArgs^ e) override
        {
            ++m_log->wheelCount;
            DisableIf(InputOverrideMode::WheelDisables);
            xaml_controls::ComboBox::OnPointerWheelChanged(e);
            m_log->wheelEvent.Set();
        }

        virtual void OnPointerPressed(xaml_input::PointerRoutedEventArgs^ e) override
        {
            DisableIf(InputOverrideMode::PointerPressedDisables);
            if (TryApply(InputOverrideMode::PointerPressedHandled))
            {
                e->Handled = true;
            }
            xaml_controls::ComboBox::OnPointerPressed(e);
        }

        virtual void OnPointerReleased(xaml_input::PointerRoutedEventArgs^ e) override
        {
            DisableIf(InputOverrideMode::PointerReleasedDisables);
            if (TryApply(InputOverrideMode::PointerReleasedHandled))
            {
                e->Handled = true;
            }
            xaml_controls::ComboBox::OnPointerReleased(e);
        }

    private:
        bool TryApply(InputOverrideMode mode)
        {
            if (m_log->mode != mode)
            {
                return false;
            }

            m_log->mode = InputOverrideMode::None;
            m_log->lastApplied = mode;
            ++m_log->appliedCount;
            m_log->appliedEvent.Set();
            return true;
        }

        void DisableIf(InputOverrideMode mode)
        {
            if (TryApply(mode))
            {
                IsEnabled = false;
            }
        }

        std::shared_ptr<InputOverrideLog> m_log;
    };

    // A display-member property whose value is always null.
    ref class CbCovNullValueProperty sealed : public Microsoft::UI::Xaml::Data::ICustomProperty
    {
    public:
        virtual property bool CanRead { bool get() { return true; } }
        virtual property bool CanWrite { bool get() { return false; } }
        virtual property Platform::String^ Name { Platform::String^ get() { return L"Nickname"; } }
        virtual property ::Windows::UI::Xaml::Interop::TypeName Type;
        virtual Platform::Object^ GetValue(Platform::Object^) { return nullptr; }
        virtual void SetValue(Platform::Object^, Platform::Object^) {}
        virtual Platform::Object^ GetIndexedValue(Platform::Object^, Platform::Object^) { return nullptr; }
        virtual void SetIndexedValue(Platform::Object^, Platform::Object^, Platform::Object^) {}
    };

    // An item that only exposes text through its custom property provider string representation.
    ref class CbCovStringRepresentationItem sealed : public Microsoft::UI::Xaml::Data::ICustomPropertyProvider
    {
    internal:
        CbCovStringRepresentationItem(Platform::String^ text)
            : m_text(text)
        {}

    public:
        virtual property ::Windows::UI::Xaml::Interop::TypeName Type;

        virtual Microsoft::UI::Xaml::Data::ICustomProperty^ GetCustomProperty(Platform::String^ name)
        {
            return (name == L"Nickname") ? ref new CbCovNullValueProperty() : nullptr;
        }

        virtual Microsoft::UI::Xaml::Data::ICustomProperty^ GetIndexedProperty(Platform::String^, ::Windows::UI::Xaml::Interop::TypeName)
        {
            return nullptr;
        }

        virtual Platform::String^ GetStringRepresentation()
        {
            return m_text;
        }

    private:
        Platform::String^ m_text;
    };

    // An item whose only string form is its IStringable text.
    ref class CbCovStringableItem sealed : public ::Windows::Foundation::IStringable
    {
    internal:
        CbCovStringableItem(Platform::String^ text)
            : m_text(text)
        {}

    public:
        virtual Platform::String^ ToString()
        {
            return m_text;
        }

    private:
        Platform::String^ m_text;
    };

} // namespace ComboBoxCoverageIntegrationTestTypes

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ComboBox {

    namespace
    {
        using namespace ::ComboBoxCoverageIntegrationTestTypes;
        using namespace CoverageHelpers;

        struct KeyRecord
        {
            int key;
            bool handled;
        };

        // The KeyDown events that reach an element: 'observed' includes events already handled below it,
        // 'unhandled' only those that arrive unhandled.
        struct KeyLog
        {
            std::vector<KeyRecord> observed;
            std::vector<int> unhandled;
        };

        struct TapLog
        {
            int observedCount = 0;
            int handledCount = 0;
            int unhandledHandlerCount = 0;
        };

        const int c_keyF2 = static_cast<int>(::Windows::System::VirtualKey::F2);
        const int c_keyF4 = static_cast<int>(::Windows::System::VirtualKey::F4);
        const int c_keyLeft = static_cast<int>(::Windows::System::VirtualKey::Left);
        const int c_keyRight = static_cast<int>(::Windows::System::VirtualKey::Right);
        const int c_keySpace = static_cast<int>(::Windows::System::VirtualKey::Space);
        const int c_keyEscape = static_cast<int>(::Windows::System::VirtualKey::Escape);

        // Helpers that take XAML objects must be called on the UI thread.
        void AttachKeyLog(xaml::UIElement^ element, std::shared_ptr<KeyLog> log)
        {
            element->AddHandler(
                xaml::UIElement::KeyDownEvent,
                ref new xaml_input::KeyEventHandler([log](Platform::Object^, xaml_input::KeyRoutedEventArgs^ args)
                {
                    log->observed.push_back({ static_cast<int>(args->Key), args->Handled });
                }),
                true /*handledEventsToo*/);
            element->KeyDown += ref new xaml_input::KeyEventHandler([log](Platform::Object^, xaml_input::KeyRoutedEventArgs^ args)
            {
                log->unhandled.push_back(static_cast<int>(args->Key));
            });
        }

        int CountObserved(const KeyLog& log, int key, bool handledOnly = false)
        {
            return static_cast<int>(std::count_if(log.observed.begin(), log.observed.end(),
                [key, handledOnly](const KeyRecord& r) { return r.key == key && (r.handled || !handledOnly); }));
        }

        int CountUnhandled(const KeyLog& log, int key)
        {
            return static_cast<int>(std::count(log.unhandled.begin(), log.unhandled.end(), key));
        }

        std::shared_ptr<Event> AttachTapLog(xaml::UIElement^ element, std::shared_ptr<TapLog> log)
        {
            auto tapped = std::make_shared<Event>();
            element->AddHandler(
                xaml::UIElement::TappedEvent,
                ref new xaml_input::TappedEventHandler([log, tapped](Platform::Object^, xaml_input::TappedRoutedEventArgs^ args)
                {
                    ++log->observedCount;
                    log->handledCount += args->Handled ? 1 : 0;
                    tapped->Set();
                }),
                true /*handledEventsToo*/);
            element->Tapped += ref new xaml_input::TappedEventHandler([log](Platform::Object^, xaml_input::TappedRoutedEventArgs^)
            {
                ++log->unhandledHandlerCount;
            });
            return tapped;
        }

        std::shared_ptr<Event> AttachPointerReleasedEvent(xaml::UIElement^ element)
        {
            auto released = std::make_shared<Event>();
            element->AddHandler(
                xaml::UIElement::PointerReleasedEvent,
                ref new xaml_input::PointerEventHandler([released](Platform::Object^, xaml_input::PointerRoutedEventArgs^)
                {
                    released->Set();
                }),
                true /*handledEventsToo*/);
            return released;
        }

        // Synchronizes asynchronous OS mouse moves injected through InputHelper::MoveMouse with XAML routing.
        // Watching both PointerEntered and PointerMoved at the root handles moves from outside the window
        // (XCP_POINTERENTER) as well as intra-window moves (XCP_POINTERUPDATE), and guarantees enter/leave and
        // descendant handlers have completed before WaitForIdle runs. Checking the center neighborhood filters out
        // EnsureInputReady's top-left corner probes.
        class PointerMoveWaiter
        {
        public:
            // Must be called on the UI thread.
            void Attach(xaml::UIElement^ root)
            {
                auto state = m_state;
                auto handler = ref new xaml_input::PointerEventHandler(
                    [state](Platform::Object^, xaml_input::PointerRoutedEventArgs^ args)
                    {
                        auto target = state->target;
                        if (target == nullptr)
                        {
                            return;
                        }

                        const auto pos = args->GetCurrentPoint(target)->Position;
                        if (std::abs(pos.X - static_cast<float>(target->ActualWidth) / 2.0f) <= 4.0f
                            && std::abs(pos.Y - static_cast<float>(target->ActualHeight) / 2.0f) <= 4.0f)
                        {
                            state->target = nullptr;
                            state->arrived->Set();
                        }
                    });
                root->AddHandler(xaml::UIElement::PointerEnteredEvent, handler, true /*handledEventsToo*/);
                root->AddHandler(xaml::UIElement::PointerMovedEvent, handler, true /*handledEventsToo*/);
            }

            // Moves the mouse to the center of 'target' and waits for XAML to route the pointer there.
            // Callers must move from a distinct location because zero-delta moves may be suppressed by Win32.
            void MoveMouseAndWait(xaml::FrameworkElement^ target)
            {
                auto state = m_state;
                RunOnUIThread([state, target]()
                {
                    state->arrived->Reset();
                    state->target = target;
                });
                TestServices::InputHelper->MoveMouse(target);
                state->arrived->WaitForDefault();
                WaitForIdle();
            }

        private:
            struct State
            {
                xaml::FrameworkElement^ target = nullptr;
                std::shared_ptr<Event> arrived = std::make_shared<Event>();
            };

            std::shared_ptr<State> m_state = std::make_shared<State>();
        };

        void AppendStrings(xaml_controls::ComboBox^ comboBox, std::initializer_list<const wchar_t*> items)
        {
            for (auto item : items)
            {
                comboBox->Items->Append(ref new Platform::String(item));
            }
        }

        xaml_controls::ComboBox^ NewComboBox(double width, std::initializer_list<const wchar_t*> items)
        {
            auto comboBox = ref new xaml_controls::ComboBox();
            comboBox->Width = width;
            AppendStrings(comboBox, items);
            return comboBox;
        }

        // Adds the children to the panel and makes the panel the window content.
        void SetContent(xaml_controls::Panel^ root, std::initializer_list<xaml::UIElement^> children)
        {
            for (auto child : children)
            {
                root->Children->Append(child);
            }
            TestServices::WindowHelper->WindowContent = root;
        }

        // Compares WinRT object identity through IUnknown.
        bool IsSameObject(Platform::Object^ first, Platform::Object^ second)
        {
            Microsoft::WRL::ComPtr<IUnknown> firstIdentity;
            Microsoft::WRL::ComPtr<IUnknown> secondIdentity;
            return first != nullptr && second != nullptr
                && SUCCEEDED(reinterpret_cast<IUnknown*>(first)->QueryInterface(IID_PPV_ARGS(&firstIdentity)))
                && SUCCEEDED(reinterpret_cast<IUnknown*>(second)->QueryInterface(IID_PPV_ARGS(&secondIdentity)))
                && firstIdentity.Get() == secondIdentity.Get();
        }

        // Bounds of the element in the coordinate space of the XAML root.
        wf::Rect GetBoundsInRoot(xaml::FrameworkElement^ element)
        {
            auto transform = element->TransformToVisual(nullptr);
            auto p1 = transform->TransformPoint(wf::Point(0, 0));
            auto p2 = transform->TransformPoint(wf::Point(static_cast<float>(element->ActualWidth), static_cast<float>(element->ActualHeight)));
            return wf::Rect((std::min)(p1.X, p2.X), (std::min)(p1.Y, p2.Y), std::abs(p2.X - p1.X), std::abs(p2.Y - p1.Y));
        }

        void LogBounds(const wchar_t* what, wf::Rect r)
        {
            LOG_OUTPUT(L"%s: (%f, %f, %f, %f).", what, r.X, r.Y, r.Width, r.Height);
        }

        xaml_primitives::Popup^ GetTemplatePopup(xaml_controls::ComboBox^ comboBox)
        {
            return TreeHelper::GetVisualChildByType<xaml_primitives::Popup>(comboBox);
        }

        // The ComboBox hosts its PopupBorder part in a Canvas that it sets as the Popup's
        // child; this finds the border whether or not the popup is open.
        xaml::FrameworkElement^ GetPopupBorder(xaml_primitives::Popup^ popup)
        {
            auto panel = dynamic_cast<xaml_controls::Panel^>(popup->Child);
            for (unsigned int i = 0; panel && i < panel->Children->Size; ++i)
            {
                auto child = dynamic_cast<xaml::FrameworkElement^>(panel->Children->GetAt(i));
                if (child != nullptr && child->Name == L"PopupBorder")
                {
                    return child;
                }
            }
            return nullptr;
        }

        xaml::FrameworkElement^ GetOpenPopupPart(xaml_controls::ComboBox^ comboBox, const wchar_t* name)
        {
            return TreeHelper::GetVisualChildByNameFromOpenPopups(ref new Platform::String(name), comboBox);
        }

        xaml_controls::ComboBox^ LoadComboBox(const wchar_t* markup)
        {
            return safe_cast<xaml_controls::ComboBox^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup)));
        }

        xaml_controls::TextBox^ GetEditableText(xaml_controls::ComboBox^ comboBox)
        {
            return dynamic_cast<xaml_controls::TextBox^>(TreeHelper::GetVisualChildByName(comboBox, L"EditableText"));
        }

        void PressKeys(const wchar_t* keySequence)
        {
            TestServices::KeyboardHelper->PressKeySequence(ref new Platform::String(keySequence));
            WaitForIdle();
        }

        void Down()
        {
            TestServices::KeyboardHelper->Down();
            WaitForIdle();
        }

        void FocusAndWait(xaml::UIElement^ element)
        {
            FocusTestHelper::EnsureFocus(element, xaml::FocusState::Keyboard);
            WaitForIdle();
        }

        void TypeCharacters(std::initializer_list<const wchar_t*> characters)
        {
            for (auto character : characters)
            {
                TestServices::KeyboardHelper->PressKeySequence(ref new Platform::String(character));
                Sleep(100);
            }
            WaitForIdle();
        }

        // Type-ahead appends characters typed within one second to the same search string.
        void WaitForTypeAheadTimeout()
        {
            Sleep(1200);
        }

        bool IsFocused(xaml::DependencyObject^ element)
        {
            auto focused = xaml_input::FocusManager::GetFocusedElement(TestServices::WindowHelper->WindowContent->XamlRoot);
            return focused != nullptr && ControlHelper::AreSameObject(focused, element);
        }

        const wchar_t* c_dataTemplateMarkup =
            L"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='{Binding}' /></DataTemplate>";
    }

    bool ComboBoxCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ComboBoxCoverageIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ComboBoxCoverageIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    //
    // Test Cases
    //
    void ComboBoxCoverageIntegrationTests::PropertyAccessorsMatchDependencyPropertyValues()
    {
        TestCleanupWrapper cleanup;
        using CB = xaml_controls::ComboBox;

        xaml_controls::ComboBox^ comboBox = nullptr;
        xaml::DataTemplate^ itemTemplate = nullptr;

        RunOnUIThread([&]()
        {
            itemTemplate = safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(ref new Platform::String(c_dataTemplateMarkup)));
            comboBox = ref new xaml_controls::ComboBox();
            comboBox->ItemTemplate = itemTemplate;
            AppendStrings(comboBox, { L"One", L"Two", L"Three" });
            SetContent(ref new xaml_controls::Grid(), { comboBox });
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Every public ComboBox DependencyProperty identifier is a distinct, stable object.");
            std::vector<xaml::DependencyProperty^> identifiers =
            {
                CB::IsDropDownOpenProperty,
                CB::MaxDropDownHeightProperty,
                CB::HeaderProperty,
                CB::HeaderTemplateProperty,
                CB::PlaceholderTextProperty,
                CB::LightDismissOverlayModeProperty,
                CB::IsTextSearchEnabledProperty,
                CB::SelectionChangedTriggerProperty,
                CB::PlaceholderForegroundProperty,
                CB::TextProperty,
                CB::TextBoxStyleProperty,
                CB::DescriptionProperty,
                CB::IsEditableProperty,
            };
            for (size_t i = 0; i < identifiers.size(); ++i)
            {
                VERIFY_IS_NOT_NULL(identifiers[i]);
                for (size_t j = 0; j < i; ++j)
                {
                    VerifySame(identifiers[i], identifiers[j], false);
                }
            }
            VerifySame(identifiers[9], CB::TextProperty);
            VerifySame(identifiers[12], CB::IsEditableProperty);

            LOG_OUTPUT(L"Read-only state reads the same through the typed getter and the identifier.");
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_IS_FALSE(safe_cast<bool>(comboBox->GetValue(CB::IsDropDownOpenProperty)));
            VERIFY_IS_FALSE(comboBox->IsEditable);
            VERIFY_IS_FALSE(safe_cast<bool>(comboBox->GetValue(CB::IsEditableProperty)));

            LOG_OUTPUT(L"MaxDropDownHeight");
            const double initialMaxDropDownHeight = comboBox->MaxDropDownHeight;
            VERIFY_ARE_EQUAL(initialMaxDropDownHeight, safe_cast<double>(comboBox->GetValue(CB::MaxDropDownHeightProperty)));
            comboBox->MaxDropDownHeight = 123.0;
            VERIFY_ARE_EQUAL(123.0, safe_cast<double>(comboBox->GetValue(CB::MaxDropDownHeightProperty)));
            comboBox->SetValue(CB::MaxDropDownHeightProperty, 222.0);
            VERIFY_ARE_EQUAL(222.0, comboBox->MaxDropDownHeight);
            comboBox->ClearValue(CB::MaxDropDownHeightProperty);
            VERIFY_ARE_EQUAL(initialMaxDropDownHeight, comboBox->MaxDropDownHeight);
            VerifySame(comboBox->ReadLocalValue(CB::MaxDropDownHeightProperty), xaml::DependencyProperty::UnsetValue);

            LOG_OUTPUT(L"Header and HeaderTemplate");
            auto headerTemplate = safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(ref new Platform::String(c_dataTemplateMarkup)));
            VERIFY_IS_NULL(comboBox->HeaderTemplate);
            comboBox->HeaderTemplate = headerTemplate;
            VerifySame(headerTemplate, comboBox->GetValue(CB::HeaderTemplateProperty));
            VerifySame(headerTemplate, comboBox->HeaderTemplate);
            comboBox->SetValue(CB::HeaderProperty, ref new Platform::String(L"Fruit"));
            VerifyString(L"Fruit", comboBox->Header);
            comboBox->ClearValue(CB::HeaderTemplateProperty);
            comboBox->ClearValue(CB::HeaderProperty);
            VERIFY_IS_NULL(comboBox->HeaderTemplate);
            VERIFY_IS_NULL(comboBox->Header);

            LOG_OUTPUT(L"PlaceholderText");
            VerifyString(L"", comboBox->PlaceholderText);
            comboBox->SetValue(CB::PlaceholderTextProperty, ref new Platform::String(L"Pick a fruit"));
            VerifyString(L"Pick a fruit", comboBox->PlaceholderText);
            comboBox->PlaceholderText = L"Pick another";
            VerifyString(L"Pick another", comboBox->GetValue(CB::PlaceholderTextProperty));
            comboBox->ClearValue(CB::PlaceholderTextProperty);
            VerifyString(L"", comboBox->PlaceholderText);

            LOG_OUTPUT(L"PlaceholderForeground");
            auto initialPlaceholderForeground = comboBox->PlaceholderForeground;
            auto placeholderBrush = ref new xaml_media::SolidColorBrush(::Windows::UI::Color{ 255, 255, 0, 0 });
            comboBox->PlaceholderForeground = placeholderBrush;
            VerifySame(placeholderBrush, comboBox->GetValue(CB::PlaceholderForegroundProperty));
            VerifySame(placeholderBrush, comboBox->PlaceholderForeground);
            comboBox->ClearValue(CB::PlaceholderForegroundProperty);
            VerifySame(initialPlaceholderForeground, comboBox->PlaceholderForeground);

            LOG_OUTPUT(L"LightDismissOverlayMode");
            const auto initialOverlayMode = comboBox->LightDismissOverlayMode;
            VERIFY_ARE_EQUAL(initialOverlayMode, safe_cast<xaml_controls::LightDismissOverlayMode>(comboBox->GetValue(CB::LightDismissOverlayModeProperty)));
            comboBox->LightDismissOverlayMode = xaml_controls::LightDismissOverlayMode::On;
            VERIFY_ARE_EQUAL(xaml_controls::LightDismissOverlayMode::On, safe_cast<xaml_controls::LightDismissOverlayMode>(comboBox->GetValue(CB::LightDismissOverlayModeProperty)));
            comboBox->SetValue(CB::LightDismissOverlayModeProperty, xaml_controls::LightDismissOverlayMode::Off);
            VERIFY_ARE_EQUAL(xaml_controls::LightDismissOverlayMode::Off, comboBox->LightDismissOverlayMode);
            comboBox->ClearValue(CB::LightDismissOverlayModeProperty);
            VERIFY_ARE_EQUAL(initialOverlayMode, comboBox->LightDismissOverlayMode);

            LOG_OUTPUT(L"IsTextSearchEnabled defaults to true.");
            VERIFY_IS_TRUE(comboBox->IsTextSearchEnabled);
            comboBox->SetValue(CB::IsTextSearchEnabledProperty, false);
            VERIFY_IS_FALSE(comboBox->IsTextSearchEnabled);
            comboBox->IsTextSearchEnabled = true;
            VERIFY_IS_TRUE(safe_cast<bool>(comboBox->GetValue(CB::IsTextSearchEnabledProperty)));
            comboBox->IsTextSearchEnabled = false;
            comboBox->ClearValue(CB::IsTextSearchEnabledProperty);
            VERIFY_IS_TRUE(comboBox->IsTextSearchEnabled);

            LOG_OUTPUT(L"SelectionChangedTrigger defaults to Committed.");
            VERIFY_ARE_EQUAL(xaml_controls::ComboBoxSelectionChangedTrigger::Committed, comboBox->SelectionChangedTrigger);
            comboBox->SetValue(CB::SelectionChangedTriggerProperty, xaml_controls::ComboBoxSelectionChangedTrigger::Always);
            VERIFY_ARE_EQUAL(xaml_controls::ComboBoxSelectionChangedTrigger::Always, comboBox->SelectionChangedTrigger);
            comboBox->ClearValue(CB::SelectionChangedTriggerProperty);
            VERIFY_ARE_EQUAL(xaml_controls::ComboBoxSelectionChangedTrigger::Committed, safe_cast<xaml_controls::ComboBoxSelectionChangedTrigger>(comboBox->GetValue(CB::SelectionChangedTriggerProperty)));

            LOG_OUTPUT(L"Text");
            VerifyString(L"", comboBox->Text);
            comboBox->SetValue(CB::TextProperty, ref new Platform::String(L"Typed"));
            VerifyString(L"Typed", comboBox->Text);
            comboBox->Text = L"Other";
            VerifyString(L"Other", comboBox->GetValue(CB::TextProperty));
            comboBox->ClearValue(CB::TextProperty);
            VerifyString(L"", comboBox->Text);

            LOG_OUTPUT(L"TextBoxStyle");
            auto initialTextBoxStyle = comboBox->TextBoxStyle;
            auto textBoxStyle = safe_cast<xaml::Style^>(xaml_markup::XamlReader::Load(
                L"<Style TargetType='TextBox' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Setter Property='FontSize' Value='20' /></Style>"));
            comboBox->TextBoxStyle = textBoxStyle;
            VerifySame(textBoxStyle, comboBox->GetValue(CB::TextBoxStyleProperty));
            VerifySame(textBoxStyle, comboBox->TextBoxStyle);
            comboBox->ClearValue(CB::TextBoxStyleProperty);
            VerifySame(initialTextBoxStyle, comboBox->TextBoxStyle);

            LOG_OUTPUT(L"Description");
            VERIFY_IS_NULL(comboBox->Description);
            comboBox->Description = ref new Platform::String(L"Choose carefully");
            VerifyString(L"Choose carefully", comboBox->GetValue(CB::DescriptionProperty));
            auto descriptionElement = ref new xaml_controls::TextBlock();
            comboBox->SetValue(CB::DescriptionProperty, descriptionElement);
            VerifySame(descriptionElement, comboBox->Description);
            comboBox->ClearValue(CB::DescriptionProperty);
            VERIFY_IS_NULL(comboBox->Description);

            LOG_OUTPUT(L"With nothing selected the selection box shows nothing.");
            VERIFY_ARE_EQUAL(-1, comboBox->SelectedIndex);
            VERIFY_IS_NULL(comboBox->SelectionBoxItem);

            comboBox->SelectedIndex = 1;
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"The selection box shows the selected item with the item template.");
            VerifyString(L"Two", comboBox->SelectionBoxItem);
            VerifySame(itemTemplate, comboBox->SelectionBoxItemTemplate);
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);

            comboBox->SelectedIndex = 2;
            VerifyString(L"Three", comboBox->SelectionBoxItem);
            VerifySame(itemTemplate, comboBox->SelectionBoxItemTemplate);

            comboBox->SelectedIndex = -1;
            VERIFY_IS_NULL(comboBox->SelectionBoxItem);
        });
    }

    void ComboBoxCoverageIntegrationTests::InputValidationPropertiesAndEventsAreExposed()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        xaml_controls::InputValidationContext^ context = nullptr;
        xaml_controls::InputValidationCommand^ command = nullptr;
        auto hasErrorsChangedCount = std::make_shared<int>(0);
        auto validationErrorCount = std::make_shared<int>(0);

        RunOnUIThread([&]()
        {
            comboBox = ref new xaml_controls::ComboBox();
            AppendStrings(comboBox, { L"One", L"Two" });
            SetContent(ref new xaml_controls::Grid(), { comboBox });
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            auto control = safe_cast<xaml_controls::IInputValidationControl^>(comboBox);
            auto commandOwner = safe_cast<xaml_controls::IInputValidationControl2^>(comboBox);

            LOG_OUTPUT(L"ErrorTemplate round-trips.");
            auto initialErrorTemplate = control->ErrorTemplate;
            auto errorTemplate = safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(ref new Platform::String(c_dataTemplateMarkup)));
            control->ErrorTemplate = errorTemplate;
            VerifySame(errorTemplate, control->ErrorTemplate);
            control->ErrorTemplate = initialErrorTemplate;
            VerifySame(initialErrorTemplate, control->ErrorTemplate);

            LOG_OUTPUT(L"InputValidationKind and InputValidationMode round-trip every value.");
            const auto initialKind = control->InputValidationKind;
            for (auto kind : { xaml_controls::InputValidationKind::Compact, xaml_controls::InputValidationKind::Inline, xaml_controls::InputValidationKind::Auto })
            {
                control->InputValidationKind = kind;
                VERIFY_ARE_EQUAL(kind, control->InputValidationKind);
            }
            control->InputValidationKind = initialKind;
            VERIFY_ARE_EQUAL(initialKind, control->InputValidationKind);

            const auto initialMode = control->InputValidationMode;
            for (auto mode : { xaml_controls::InputValidationMode::Disabled, xaml_controls::InputValidationMode::Auto, xaml_controls::InputValidationMode::Default })
            {
                control->InputValidationMode = mode;
                VERIFY_ARE_EQUAL(mode, control->InputValidationMode);
            }
            control->InputValidationMode = initialMode;
            VERIFY_ARE_EQUAL(initialMode, control->InputValidationMode);

            LOG_OUTPUT(L"A ComboBox without errors exposes an empty, stable ValidationErrors collection.");
            auto errors = control->ValidationErrors;
            VERIFY_IS_NOT_NULL(errors);
            VERIFY_ARE_EQUAL(0u, errors->Size);
            VerifySame(errors, control->ValidationErrors);
            VERIFY_IS_FALSE(control->HasValidationErrors);

            LOG_OUTPUT(L"HasValidationErrorsChanged and ValidationError handlers can be added and removed, also the last one.");
            auto hasErrorsHandler = ref new wf::TypedEventHandler<xaml_controls::IInputValidationControl^, xaml_controls::HasValidationErrorsChangedEventArgs^>(
                [hasErrorsChangedCount](xaml_controls::IInputValidationControl^, xaml_controls::HasValidationErrorsChangedEventArgs^) { ++*hasErrorsChangedCount; });
            auto errorHandler = ref new wf::TypedEventHandler<xaml_controls::IInputValidationControl^, xaml_controls::InputValidationErrorEventArgs^>(
                [validationErrorCount](xaml_controls::IInputValidationControl^, xaml_controls::InputValidationErrorEventArgs^) { ++*validationErrorCount; });

            auto hasErrorsToken1 = control->HasValidationErrorsChanged += hasErrorsHandler;
            auto hasErrorsToken2 = control->HasValidationErrorsChanged += hasErrorsHandler;
            auto errorToken1 = control->ValidationError += errorHandler;
            auto errorToken2 = control->ValidationError += errorHandler;
            control->HasValidationErrorsChanged -= hasErrorsToken1;
            control->ValidationError -= errorToken1;
            control->HasValidationErrorsChanged -= hasErrorsToken2;
            control->ValidationError -= errorToken2;

            auto hasErrorsToken3 = control->HasValidationErrorsChanged += hasErrorsHandler;
            auto errorToken3 = control->ValidationError += errorHandler;
            control->HasValidationErrorsChanged -= hasErrorsToken3;
            control->ValidationError -= errorToken3;

            VERIFY_ARE_EQUAL(0, *hasErrorsChangedCount);
            VERIFY_ARE_EQUAL(0, *validationErrorCount);
            VERIFY_ARE_EQUAL(0u, control->ValidationErrors->Size);
            VERIFY_IS_FALSE(control->HasValidationErrors);

            LOG_OUTPUT(L"ValidationContext and ValidationCommand round-trip.");
            context = ref new CbCovValidationContext(L"Fruit", true /*isRequired*/);
            command = ref new xaml_controls::InputValidationCommand();
            control->ValidationContext = context;
            commandOwner->ValidationCommand = command;
            VerifySame(context, control->ValidationContext);
            VerifySame(command, commandOwner->ValidationCommand);

            LOG_OUTPUT(L"Switching to editable mode hands the context and command to the editable TextBox.");
            comboBox->IsEditable = true;
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            auto control = safe_cast<xaml_controls::IInputValidationControl^>(comboBox);
            auto commandOwner = safe_cast<xaml_controls::IInputValidationControl2^>(comboBox);
            // Null when an earlier check failed and ended the previous step.
            VERIFY_IS_NOT_NULL(context);
            VERIFY_IS_NOT_NULL(command);
            auto textBox = GetEditableText(comboBox);
            VERIFY_IS_NOT_NULL(textBox);
            if (textBox == nullptr || context == nullptr || command == nullptr)
            {
                return;
            }

            VerifySame(context, safe_cast<xaml_controls::IInputValidationControl^>(textBox)->ValidationContext);
            VerifySame(command, safe_cast<xaml_controls::IInputValidationControl2^>(textBox)->ValidationCommand);
            VerifyString(L"Fruit", context->MemberName);
            VERIFY_IS_TRUE(context->IsInputRequired);
            VERIFY_IS_FALSE(control->HasValidationErrors);

            comboBox->IsEditable = false;
            control->ValidationContext = nullptr;
            commandOwner->ValidationCommand = nullptr;
            VERIFY_IS_NULL(control->ValidationContext);
            VERIFY_IS_NULL(commandOwner->ValidationCommand);
        });
    }

    void ComboBoxCoverageIntegrationTests::BackButtonPressClosesOpenDropDownAsCancel()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        DropDownTracker dd;

        RunOnUIThread([&]()
        {
            comboBox = ref new xaml_controls::ComboBox();
            AppendStrings(comboBox, { L"One", L"Two", L"Three", L"Four" });
            comboBox->SelectionChangedTrigger = xaml_controls::ComboBoxSelectionChangedTrigger::Always;
            comboBox->SelectedIndex = 1;
            dd.Attach(comboBox);
            SetContent(ref new xaml_controls::Grid(), { comboBox });
        });
        WaitForIdle();

        LOG_OUTPUT(L"Open with the keyboard and move to the next item; with the Always trigger this selects it.");
        ComboBoxHelper::OpenComboBox(comboBox, ComboBoxHelper::OpenMethod::Keyboard);
        Down();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(1, dd->openedCount);
            VERIFY_ARE_EQUAL(2, comboBox->SelectedIndex);
            VERIFY_ARE_EQUAL(1, dd->selectionChangedCount);
        });

        dd->closed.Reset();
        RunOnUIThread([&]()
        {
            // The back button is only delivered to an open ComboBox; never press it on a closed one.
            if (!comboBox->IsDropDownOpen)
            {
                VERIFY_FAIL(L"The drop-down must be open before the back button is pressed.");
                return;
            }

            VERIFY_IS_TRUE(BackButtonHelper::PressBackButton(comboBox));
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            // Back is a cancel: the selection made while open is reverted to the one committed before opening.
            VERIFY_ARE_EQUAL(1, comboBox->SelectedIndex);
            VerifyString(L"Two", comboBox->SelectedItem);
        });
        dd->closed.WaitForDefault();
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, dd->openedCount);
            VERIFY_ARE_EQUAL(1, dd->closedCount);
            VERIFY_ARE_EQUAL(2, dd->selectionChangedCount);
            VERIFY_ARE_EQUAL(1, comboBox->SelectedIndex);
            VERIFY_ARE_EQUAL(0u, TreeHelper::GetOpenPopups(comboBox)->Size);
        });

        LOG_OUTPUT(L"Closing without cancel keeps the selection made while open.");
        ComboBoxHelper::OpenComboBox(comboBox, ComboBoxHelper::OpenMethod::Keyboard);
        Down();
        dd.SetOpenAndWait(false);

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2, dd->openedCount);
            VERIFY_ARE_EQUAL(2, dd->closedCount);
            VERIFY_ARE_EQUAL(2, comboBox->SelectedIndex);
            VERIFY_ARE_EQUAL(3, dd->selectionChangedCount);
        });
    }

    void ComboBoxCoverageIntegrationTests::DerivedComboBoxOverridesSeeDropDownOpenedAndClosed()
    {
        TestCleanupWrapper cleanup;

        CbCovDropDownOverrideComboBox^ comboBox = nullptr;
        auto log = std::make_shared<DropDownOverrideLog>();
        DropDownTracker dd;
        log->events = dd.Log();

        RunOnUIThread([&]()
        {
            comboBox = ref new CbCovDropDownOverrideComboBox(log);
            AppendStrings(comboBox, { L"One", L"Two", L"Three" });
            dd.Attach(comboBox);
            SetContent(ref new xaml_controls::Grid(), { comboBox });
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"The derived ComboBox uses the default ComboBox template.");
            VERIFY_IS_NOT_NULL(GetTemplatePopup(comboBox));

            comboBox->IsDropDownOpen = true;

            // The override runs first; the base implementation raises the public event.
            VERIFY_ARE_EQUAL(1, log->openedOverrideCount);
            VERIFY_ARE_EQUAL(0, log->openedEventCountSeenByOverride);
            VERIFY_ARE_EQUAL(1, dd->openedCount);
            VERIFY_IS_TRUE(log->openedArgsSourceIsSelf);
            VERIFY_ARE_EQUAL(0, log->closedOverrideCount);
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(GetTemplatePopup(comboBox)->IsOpen);
            comboBox->IsDropDownOpen = false;
        });
        log->closedOverrideEvent->WaitForDefault();
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, log->closedOverrideCount);
            VERIFY_ARE_EQUAL(0, log->closedEventCountSeenByOverride);
            VERIFY_ARE_EQUAL(1, dd->closedCount);
            VERIFY_IS_TRUE(log->closedArgsSourceIsSelf);
            VERIFY_ARE_EQUAL(1, log->openedOverrideCount);
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);

            LOG_OUTPUT(L"An override that does not call the base implementation suppresses the public events.");
            log->callBase = false;
            log->closedOverrideEvent->Reset();
            comboBox->IsDropDownOpen = true;

            VERIFY_ARE_EQUAL(2, log->openedOverrideCount);
            VERIFY_ARE_EQUAL(1, log->openedEventCountSeenByOverride);
            VERIFY_ARE_EQUAL(1, dd->openedCount);
            VERIFY_IS_TRUE(comboBox->IsDropDownOpen);
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            // The drop-down itself still opens.
            VERIFY_IS_TRUE(GetTemplatePopup(comboBox)->IsOpen);
            comboBox->IsDropDownOpen = false;
        });
        log->closedOverrideEvent->WaitForDefault();
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2, log->closedOverrideCount);
            VERIFY_ARE_EQUAL(1, log->closedEventCountSeenByOverride);
            VERIFY_ARE_EQUAL(1, dd->closedCount);
            VERIFY_ARE_EQUAL(2, log->openedOverrideCount);
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_IS_FALSE(GetTemplatePopup(comboBox)->IsOpen);
        });
    }

    void ComboBoxCoverageIntegrationTests::InputOverridesHandledOrDisabledSkipComboBoxActions()
    {
        TestCleanupWrapper cleanup;

        CbCovInputOverrideComboBox^ comboBox = nullptr;
        xaml_controls::Button^ otherButton = nullptr;
        auto inputLog = std::make_shared<InputOverrideLog>();
        std::shared_ptr<Event> pointerReleased;
        DropDownTracker dd;
        PointerMoveWaiter pointerMoves;

        RunOnUIThread([&]()
        {
            comboBox = ref new CbCovInputOverrideComboBox(inputLog);
            comboBox->Width = 200;
            AppendStrings(comboBox, { L"Zero", L"One", L"Two", L"Three", L"Four" });
            comboBox->SelectedIndex = 0;
            dd.Attach(comboBox);
            otherButton = ref new xaml_controls::Button();
            otherButton->Content = ref new Platform::String(L"Other");
            auto root = ref new xaml_controls::StackPanel();
            // Transparent background keeps the root hit-testable when the override disables the ComboBox during
            // PointerPressed so the matching mouse-up still routes PointerReleased before the next step re-enables it.
            root->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Transparent);
            pointerMoves.Attach(root);
            pointerReleased = AttachPointerReleasedEvent(root);
            SetContent(root, { comboBox, otherButton });
        });
        WaitForIdle();

        auto setMode = [comboBox, inputLog](InputOverrideMode mode)
        {
            inputLog->appliedEvent.Reset();
            inputLog->wheelEvent.Reset();
            RunOnUIThread([comboBox, inputLog, mode]()
            {
                comboBox->IsEnabled = true;
                inputLog->mode = mode;
            });
            WaitForIdle();
            FocusAndWait(comboBox);
        };
        auto waitForApplied = [inputLog]()
        {
            inputLog->appliedEvent.WaitForDefault();
            WaitForIdle();
        };
        auto verifyApplied = [&](int count, InputOverrideMode mode)
        {
            VERIFY_ARE_EQUAL(count, inputLog->appliedCount);
            VERIFY_ARE_EQUAL(static_cast<int>(mode), static_cast<int>(inputLog->lastApplied));
        };

        LOG_OUTPUT(L"Without intervention Down moves the selection (control case).");
        setMode(InputOverrideMode::None);
        Down();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, comboBox->SelectedIndex);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(inputLog->keyDownCount, 1);
            VERIFY_ARE_EQUAL(0, inputLog->appliedCount);
        });

        LOG_OUTPUT(L"A KeyDown already marked handled by the override does not move the selection.");
        setMode(InputOverrideMode::KeyDownHandled);
        Down();
        waitForApplied();
        RunOnUIThread([&]()
        {
            verifyApplied(1, InputOverrideMode::KeyDownHandled);
            VERIFY_ARE_EQUAL(1, comboBox->SelectedIndex);
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(0, dd->openedCount);
        });

        LOG_OUTPUT(L"F4 does not open a ComboBox that was disabled before the base KeyDown runs.");
        setMode(InputOverrideMode::KeyDownDisables);
        PressKeys(L"$d$_f4#$u$_f4");
        waitForApplied();
        RunOnUIThread([&]()
        {
            verifyApplied(2, InputOverrideMode::KeyDownDisables);
            VERIFY_IS_FALSE(comboBox->IsEnabled);
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(0, dd->openedCount);
            VERIFY_ARE_EQUAL(1, comboBox->SelectedIndex);
        });

        LOG_OUTPUT(L"Disabling the ComboBox in KeyUp leaves the KeyDown result in place.");
        // Not discriminating for the !isEnabled guard in ComboBox::OnKeyUpPrivate: only gamepad KeyUp handling follows it.
        setMode(InputOverrideMode::KeyUpDisables);
        Down();
        waitForApplied();
        RunOnUIThread([&]()
        {
            verifyApplied(3, InputOverrideMode::KeyUpDisables);
            VERIFY_IS_FALSE(comboBox->IsEnabled);
            VERIFY_ARE_EQUAL(2, comboBox->SelectedIndex);
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
        });

        LOG_OUTPUT(L"The mouse wheel over the focused ComboBox moves the selection (control case).");
        setMode(InputOverrideMode::None);
        int selectedAfterWheel = -1;
        TestServices::InputHelper->ScrollMouseWheel(comboBox, -1);
        inputLog->wheelEvent.WaitForDefault();
        WaitForIdle();
        RunOnUIThread([&]()
        {
            selectedAfterWheel = comboBox->SelectedIndex;
            VERIFY_IS_GREATER_THAN_OR_EQUAL(inputLog->wheelCount, 1);
            VERIFY_ARE_NOT_EQUAL(2, selectedAfterWheel);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(selectedAfterWheel, 0);
            VERIFY_IS_LESS_THAN_OR_EQUAL(selectedAfterWheel, 4);
        });

        LOG_OUTPUT(L"The mouse wheel does nothing once the override disabled the ComboBox.");
        setMode(InputOverrideMode::WheelDisables);
        TestServices::InputHelper->ScrollMouseWheel(comboBox, -1);
        inputLog->wheelEvent.WaitForDefault();
        waitForApplied();
        RunOnUIThread([&]()
        {
            verifyApplied(4, InputOverrideMode::WheelDisables);
            VERIFY_IS_FALSE(comboBox->IsEnabled);
            VERIFY_ARE_EQUAL(selectedAfterWheel, comboBox->SelectedIndex);
        });

        LOG_OUTPUT(L"A left click does not open a ComboBox disabled in PointerPressed or in PointerReleased.");
        int expectedApplied = 4;
        for (auto mode : { InputOverrideMode::PointerPressedDisables, InputOverrideMode::PointerReleasedDisables })
        {
            setMode(mode);
            pointerReleased->Reset();
            TestServices::InputHelper->LeftMouseClick(comboBox);
            pointerReleased->WaitForDefault();
            waitForApplied();
            RunOnUIThread([&]()
            {
                verifyApplied(++expectedApplied, mode);
                VERIFY_IS_FALSE(comboBox->IsEnabled);
                VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
                VERIFY_ARE_EQUAL(0, dd->openedCount);
                VERIFY_ARE_EQUAL(selectedAfterWheel, comboBox->SelectedIndex);
            });
        }

        LOG_OUTPUT(L"A left click does not open the enabled ComboBox when the override marks PointerPressed or PointerReleased handled.");
        for (auto mode : { InputOverrideMode::PointerPressedHandled, InputOverrideMode::PointerReleasedHandled })
        {
            setMode(mode);
            // Entering the ComboBox from outside clears a press left over from an earlier step.
            pointerMoves.MoveMouseAndWait(otherButton);
            pointerReleased->Reset();
            TestServices::InputHelper->LeftMouseClick(comboBox);
            pointerReleased->WaitForDefault();
            waitForApplied();
            RunOnUIThread([&]()
            {
                verifyApplied(++expectedApplied, mode);
                VERIFY_IS_TRUE(comboBox->IsEnabled);
                VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
                VERIFY_ARE_EQUAL(0, dd->openedCount);
                VERIFY_ARE_EQUAL(selectedAfterWheel, comboBox->SelectedIndex);
            });
        }

        LOG_OUTPUT(L"Once enabled again, a left click opens the drop-down (control case).");
        setMode(InputOverrideMode::None);
        dd->opened.Reset();
        TestServices::InputHelper->LeftMouseClick(comboBox);
        dd->opened.WaitForDefault();
        WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(1, dd->openedCount);
            VERIFY_ARE_EQUAL(8, inputLog->appliedCount);
        });
        dd.SetOpenAndWait(false);
    }

    void ComboBoxCoverageIntegrationTests::MouseClickInEditableTextKeepsDropDownClosed()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        auto tapLog = std::make_shared<TapLog>();
        std::shared_ptr<Event> tapped;
        std::shared_ptr<Event> pointerReleased;
        DropDownTracker dd;

        RunOnUIThread([&]()
        {
            comboBox = NewComboBox(300, { L"One", L"Two", L"Three" });
            comboBox->IsEditable = true;
            dd.Attach(comboBox);
            auto root = ref new xaml_controls::Grid();
            tapped = AttachTapLog(root, tapLog);
            pointerReleased = AttachPointerReleasedEvent(root);
            SetContent(root, { comboBox });
        });
        WaitForIdle();

        auto closeOnExit = CloseDropDownOnExit(comboBox);
        RunOnUIThread([&]() { textBox = GetEditableText(comboBox); });
        VERIFY_IS_NOT_NULL(textBox);
        if (textBox == nullptr)
        {
            return;
        }

        LOG_OUTPUT(L"Clicking the editable ComboBox focuses its text box without opening the drop-down.");
        TestServices::InputHelper->LeftMouseClick(comboBox);
        pointerReleased->WaitForDefault();
        WaitForIdle();

        TapLog tapsAfterFirstClick;
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(0, dd->openedCount);
            VERIFY_IS_TRUE(IsFocused(textBox));
            VERIFY_IS_GREATER_THAN(textBox->ActualWidth, 0.0);
            VERIFY_IS_GREATER_THAN(textBox->ActualHeight, 0.0);
            tapsAfterFirstClick = *tapLog;
        });

        // Wait longer than the double-tap time so the second click is recognized as a separate tap.
        Sleep(1000);

        LOG_OUTPUT(L"Clicking into the text keeps the drop-down closed and the tap does not bubble as unhandled.");
        // Each step is logged and any infrastructure exception is reported before it ends the test, so a failure in
        // this step always names where it happened.
        try
        {
            tapped->Reset();
            TestServices::InputHelper->LeftMouseClick(textBox);
            LOG_OUTPUT(L"Second click injected.");
            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"Right after the second click: IsDropDownOpen=%d, opened=%d.", comboBox->IsDropDownOpen, dd->openedCount);
                VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            });
            tapped->WaitForDefault();
            WaitForIdle();
            LOG_OUTPUT(L"Idle after the second click.");
        }
        catch (Platform::Exception^ ex)
        {
            LOG_OUTPUT(L"The second click step threw 0x%08x.", ex->HResult);
            VERIFY_FAIL(L"The second click step threw.");
            return;
        }
        catch (const WEX::Common::Exception& ex)
        {
            LOG_OUTPUT(L"The second click step threw: %s", ex.Message());
            throw;
        }

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(0, dd->openedCount);
            VERIFY_IS_TRUE(IsFocused(textBox));
            VERIFY_ARE_EQUAL(tapsAfterFirstClick.observedCount + 1, tapLog->observedCount);
            VERIFY_ARE_EQUAL(tapsAfterFirstClick.handledCount + 1, tapLog->handledCount);
            VERIFY_ARE_EQUAL(tapsAfterFirstClick.unhandledHandlerCount, tapLog->unhandledHandlerCount);
            VERIFY_ARE_EQUAL(-1, comboBox->SelectedIndex);
            VERIFY_ARE_EQUAL(0, dd->selectionChangedCount);
        });
    }

    void ComboBoxCoverageIntegrationTests::RightClickDoesNotOpenDropDown()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        auto tapLog = std::make_shared<TapLog>();
        auto rightTapped = std::make_shared<Event>();
        DropDownTracker dd;

        RunOnUIThread([&]()
        {
            comboBox = NewComboBox(200, { L"One", L"Two", L"Three" });
            dd.Attach(comboBox);
            auto root = ref new xaml_controls::Grid();
            root->AddHandler(
                xaml::UIElement::RightTappedEvent,
                ref new xaml_input::RightTappedEventHandler([tapLog, rightTapped](Platform::Object^, xaml_input::RightTappedRoutedEventArgs^ args)
                {
                    ++tapLog->observedCount;
                    tapLog->handledCount += args->Handled ? 1 : 0;
                    rightTapped->Set();
                }),
                true /*handledEventsToo*/);
            SetContent(root, { comboBox });
        });
        WaitForIdle();

        LOG_OUTPUT(L"Right-click the ComboBox body.");
        TestServices::InputHelper->ClickMouseButton(MouseButton::Right, comboBox);
        rightTapped->WaitForDefault();
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(0, dd->openedCount);
            VERIFY_ARE_EQUAL(1, tapLog->observedCount);
            // The ComboBox has no right-tap action, so it leaves RightTapped for the app.
            VERIFY_ARE_EQUAL(0, tapLog->handledCount);
            VERIFY_ARE_EQUAL(-1, comboBox->SelectedIndex);
        });

        LOG_OUTPUT(L"A left click afterwards still opens the drop-down.");
        dd->opened.Reset();
        TestServices::InputHelper->LeftMouseClick(comboBox);
        dd->opened.WaitForDefault();
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(1, dd->openedCount);
            VERIFY_ARE_EQUAL(1, tapLog->observedCount);
        });
        dd.SetOpenAndWait(false);
    }

    void ComboBoxCoverageIntegrationTests::RotatedParentPopupOpensWithinWindow()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        xaml_controls::Grid^ host = nullptr;
        xaml_media::RotateTransform^ rotation = nullptr;
        DropDownTracker dd;

        RunOnUIThread([&]()
        {
            // The ComboBox sits in the bottom-right corner of a parent that, once rotated, exactly fills the window. In
            // the ComboBox's own orientation its drop-down only fits when it is moved up and to the left, so placing it
            // from offsets or a window size that are not mapped for the parent's rotation puts it outside the window or
            // away from the ComboBox.
            comboBox = NewComboBox(150, { L"An item that is wider than the ComboBox", L"Two", L"Three" });
            comboBox->HorizontalAlignment = xaml::HorizontalAlignment::Right;
            comboBox->VerticalAlignment = xaml::VerticalAlignment::Bottom;
            comboBox->SelectedIndex = 0;
            dd.Attach(comboBox);

            rotation = ref new xaml_media::RotateTransform();
            host = ref new xaml_controls::Grid();
            host->RenderTransformOrigin = wf::Point(0.5f, 0.5f);
            host->RenderTransform = rotation;
            host->Children->Append(comboBox);
            // A Canvas does not clamp or re-align the parent when its unrotated size exceeds the window.
            SetContent(ref new xaml_controls::Canvas(), { host });
        });

        struct RotationCase { float windowWidth; float windowHeight; double angle; };
        // A square window for every angle, then a window that is wider than tall for the quarter turns, where the
        // window's width and height trade places in the ComboBox's own orientation.
        const RotationCase cases[] =
        {
            { 600.0f, 600.0f, 0.0 }, { 600.0f, 600.0f, 90.0 }, { 600.0f, 600.0f, 180.0 }, { 600.0f, 600.0f, 270.0 },
            { 700.0f, 450.0f, 90.0 }, { 700.0f, 450.0f, 270.0 },
        };

        double unrotatedWidth = 0;
        double unrotatedHeight = 0;
        int expectedOpenCount = 0;
        for (const auto& testCase : cases)
        {
            const float windowWidth = testCase.windowWidth;
            const float windowHeight = testCase.windowHeight;
            const double angle = testCase.angle;
            const bool quarterTurn = (angle == 90.0 || angle == 270.0);
            LOG_OUTPUT(L"Window %dx%d, parent rotated by %d degrees.", static_cast<int>(windowWidth), static_cast<int>(windowHeight), static_cast<int>(angle));
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(windowWidth, windowHeight));
            RunOnUIThread([&]()
            {
                // Unrotated size of the parent, centered on the window center, so that its rotated bounds are exactly
                // the window.
                const double hostWidth = quarterTurn ? windowHeight : windowWidth;
                const double hostHeight = quarterTurn ? windowWidth : windowHeight;
                host->Width = hostWidth;
                host->Height = hostHeight;
                xaml_controls::Canvas::SetLeft(host, (windowWidth - hostWidth) / 2);
                xaml_controls::Canvas::SetTop(host, (windowHeight - hostHeight) / 2);
                rotation->Angle = angle;
            });
            WaitForIdle();
            RunOnUIThread([&]()
            {
                // Place the drop-down against the window bounds.
                auto popup = GetTemplatePopup(comboBox);
                VERIFY_IS_NOT_NULL(popup);
                if (popup != nullptr)
                {
                    popup->ShouldConstrainToRootBounds = true;
                }
            });

            dd.SetOpenAndWait(true);
            ++expectedOpenCount;

            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(comboBox->IsDropDownOpen);
                auto popup = GetTemplatePopup(comboBox);
                VERIFY_IS_TRUE(popup != nullptr && popup->IsOpen);
                VERIFY_ARE_EQUAL(expectedOpenCount, dd->openedCount);

                auto popupBorder = GetOpenPopupPart(comboBox, L"PopupBorder");
                VERIFY_IS_NOT_NULL(popupBorder);
                if (popupBorder == nullptr)
                {
                    return;
                }

                auto comboBoxBounds = GetBoundsInRoot(comboBox);
                auto popupBounds = GetBoundsInRoot(popupBorder);
                LogBounds(L"ComboBox", comboBoxBounds);
                LogBounds(L"Drop-down", popupBounds);

                // Precondition: the ComboBox touches a vertical and a horizontal window edge.
                VERIFY_IS_LESS_THAN_OR_EQUAL((std::min)(comboBoxBounds.X, windowWidth - comboBoxBounds.X - comboBoxBounds.Width), 1.0f);
                VERIFY_IS_LESS_THAN_OR_EQUAL((std::min)(comboBoxBounds.Y, windowHeight - comboBoxBounds.Y - comboBoxBounds.Height), 1.0f);

                // The drop-down opens inside the window, never narrower than the ComboBox and with its items laid out.
                VERIFY_IS_GREATER_THAN_OR_EQUAL(popupBounds.X, -1.0f);
                VERIFY_IS_LESS_THAN_OR_EQUAL(popupBounds.X + popupBounds.Width, windowWidth + 1.0f);
                VERIFY_IS_GREATER_THAN_OR_EQUAL(popupBounds.Y, -1.0f);
                VERIFY_IS_LESS_THAN_OR_EQUAL(popupBounds.Y + popupBounds.Height, windowHeight + 1.0f);
                VERIFY_IS_GREATER_THAN_OR_EQUAL(popupBorder->ActualWidth, comboBox->ActualWidth - 1.0);
                VERIFY_IS_GREATER_THAN(popupBorder->ActualHeight, comboBox->ActualHeight);

                // The drop-down is anchored at the ComboBox: the two rectangles overlap or touch.
                const float gapX = (std::max)(0.0f, (std::max)(comboBoxBounds.X - (popupBounds.X + popupBounds.Width), popupBounds.X - (comboBoxBounds.X + comboBoxBounds.Width)));
                const float gapY = (std::max)(0.0f, (std::max)(comboBoxBounds.Y - (popupBounds.Y + popupBounds.Height), popupBounds.Y - (comboBoxBounds.Y + comboBoxBounds.Height)));
                VERIFY_IS_LESS_THAN_OR_EQUAL(gapX, 1.0f);
                VERIFY_IS_LESS_THAN_OR_EQUAL(gapY, 1.0f);

                if (windowWidth == windowHeight)
                {
                    if (angle == 0.0)
                    {
                        unrotatedWidth = popupBorder->ActualWidth;
                        unrotatedHeight = popupBorder->ActualHeight;
                    }
                    else
                    {
                        // In a square window the ComboBox's surroundings are the same in every orientation, so the
                        // drop-down's size is too.
                        VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(popupBorder->ActualWidth - unrotatedWidth), 1.0);
                        VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(popupBorder->ActualHeight - unrotatedHeight), 1.0);
                    }
                }
            });

            dd.SetOpenAndWait(false);
            RunOnUIThread([&]()
            {
                VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
                VERIFY_ARE_EQUAL(expectedOpenCount, dd->closedCount);
                VERIFY_ARE_EQUAL(0, comboBox->SelectedIndex);
            });
        }
    }

    void ComboBoxCoverageIntegrationTests::OpenDropDownHandlesTabCtrlSpaceAndHorizontalArrows()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        xaml_controls::Button^ nextButton = nullptr;
        auto keyLog = std::make_shared<KeyLog>();
        DropDownTracker dd;

        RunOnUIThread([&]()
        {
            comboBox = NewComboBox(200, { L"One", L"Two", L"Three", L"Four" });
            comboBox->SelectedIndex = 1;
            dd.Attach(comboBox);
            nextButton = ref new xaml_controls::Button();
            nextButton->Content = ref new Platform::String(L"Next");
            SetContent(ref new xaml_controls::StackPanel(), { comboBox, nextButton });
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            // Keys pressed in the drop-down route through the popup's child before leaving the popup.
            auto popup = GetTemplatePopup(comboBox);
            VERIFY_IS_NOT_NULL(popup);
            VERIFY_IS_NOT_NULL(popup->Child);
            AttachKeyLog(popup->Child, keyLog);
        });

        ComboBoxHelper::OpenComboBox(comboBox, ComboBoxHelper::OpenMethod::Keyboard);
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(comboBox->IsDropDownOpen);
            // Opening with the keyboard focuses the selected item.
            VERIFY_IS_TRUE(IsFocused(comboBox->ContainerFromIndex(1)));
        });

        LOG_OUTPUT(L"Left and Right are handled in the open drop-down but change nothing.");
        TestServices::KeyboardHelper->Left();
        WaitForIdle();
        TestServices::KeyboardHelper->Right();
        WaitForIdle();

        RunOnUIThread([&]()
        {
            for (int key : { c_keyLeft, c_keyRight })
            {
                VERIFY_ARE_EQUAL(1, CountObserved(*keyLog, key));
                VERIFY_ARE_EQUAL(1, CountObserved(*keyLog, key, true));
                VERIFY_ARE_EQUAL(0, CountUnhandled(*keyLog, key));
            }
            VERIFY_IS_TRUE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(1, comboBox->SelectedIndex);
            VERIFY_ARE_EQUAL(0, dd->selectionChangedCount);
            VERIFY_IS_TRUE(IsFocused(comboBox->ContainerFromIndex(1)));
        });

        LOG_OUTPUT(L"A key the drop-down doesn't use stays unhandled (control case).");
        PressKeys(L"$d$_f2#$u$_f2");
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, CountObserved(*keyLog, c_keyF2));
            VERIFY_ARE_EQUAL(0, CountObserved(*keyLog, c_keyF2, true));
            VERIFY_ARE_EQUAL(1, CountUnhandled(*keyLog, c_keyF2));
            VERIFY_IS_TRUE(comboBox->IsDropDownOpen);
        });

        LOG_OUTPUT(L"Ctrl+Space on the selected item clears the selection and keeps the drop-down open.");
        PressKeys(L"$d$_ctrl#$d$_space#$u$_space#$u$_ctrl");
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(-1, comboBox->SelectedIndex);
            VERIFY_IS_NULL(comboBox->SelectedItem);
            VERIFY_ARE_EQUAL(1, dd->selectionChangedCount);
            VERIFY_IS_TRUE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(1, CountObserved(*keyLog, c_keySpace, true));
            VERIFY_ARE_EQUAL(0, CountUnhandled(*keyLog, c_keySpace));
            VERIFY_ARE_EQUAL(0, dd->closedCount);
        });

        LOG_OUTPUT(L"Tab closes the drop-down without committing and moves focus to the next tab stop.");
        dd->closed.Reset();
        TestServices::KeyboardHelper->Tab();
        dd->closed.WaitForDefault();
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(1, dd->closedCount);
            VERIFY_ARE_EQUAL(1, dd->openedCount);
            VERIFY_ARE_EQUAL(-1, comboBox->SelectedIndex);
            VERIFY_ARE_EQUAL(1, dd->selectionChangedCount);
            VERIFY_IS_TRUE(IsFocused(nextButton));
        });
    }

    void ComboBoxCoverageIntegrationTests::ClosedComboBoxOpensWithF4AndAltArrow()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        xaml_controls::ComboBox^ editableComboBox = nullptr;
        xaml_controls::TextBox^ editableTextBox = nullptr;
        auto keyLog = std::make_shared<KeyLog>();
        DropDownTracker dd;
        DropDownTracker editableDd;

        RunOnUIThread([&]()
        {
            comboBox = NewComboBox(200, { L"One", L"Two", L"Three", L"Four" });
            comboBox->SelectedIndex = 0;
            dd.Attach(comboBox);
            editableComboBox = NewComboBox(200, { L"One", L"Two", L"Three" });
            editableComboBox->IsEditable = true;
            editableDd.Attach(editableComboBox);
            auto root = ref new xaml_controls::StackPanel();
            AttachKeyLog(root, keyLog);
            SetContent(root, { comboBox, editableComboBox });
        });
        WaitForIdle();

        LOG_OUTPUT(L"F4 opens the focused, closed ComboBox.");
        ComboBoxHelper::FocusComboBoxIfNecessary(comboBox);
        WaitForIdle();
        dd->opened.Reset();
        PressKeys(L"$d$_f4#$u$_f4");
        dd->opened.WaitForDefault();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(1, dd->openedCount);
            VERIFY_ARE_EQUAL(0, comboBox->SelectedIndex);
        });
        dd.SetOpenAndWait(false);

        LOG_OUTPUT(L"Shift+F4 is not an open gesture and is left unhandled.");
        FocusAndWait(comboBox);
        int unhandledF4Before = 0;
        RunOnUIThread([&]() { unhandledF4Before = CountUnhandled(*keyLog, c_keyF4); });
        PressKeys(L"$d$_shift#$d$_f4#$u$_f4#$u$_shift");
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(1, dd->openedCount);
            VERIFY_ARE_EQUAL(unhandledF4Before + 1, CountUnhandled(*keyLog, c_keyF4));
            VERIFY_IS_FALSE(keyLog->observed.empty());
            if (!keyLog->observed.empty())
            {
                VERIFY_ARE_EQUAL(c_keyF4, keyLog->observed.back().key);
                VERIFY_IS_FALSE(keyLog->observed.back().handled);
            }
        });

        LOG_OUTPUT(L"Alt+Down opens the closed ComboBox without changing the selection.");
        dd->opened.Reset();
        PressKeys(L"$d$_alt#$d$_down#$u$_down#$u$_alt");
        dd->opened.WaitForDefault();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(2, dd->openedCount);
            VERIFY_ARE_EQUAL(0, comboBox->SelectedIndex);
        });
        dd.SetOpenAndWait(false);

        LOG_OUTPUT(L"Down without Alt moves the selection of a closed ComboBox instead of opening it.");
        FocusAndWait(comboBox);
        Down();
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(2, dd->openedCount);
            VERIFY_ARE_EQUAL(1, comboBox->SelectedIndex);
        });

        LOG_OUTPUT(L"Down opens a closed editable ComboBox without selecting anything.");
        RunOnUIThread([&]() { editableTextBox = GetEditableText(editableComboBox); });
        VERIFY_IS_NOT_NULL(editableTextBox);
        FocusAndWait(editableTextBox);
        editableDd->opened.Reset();
        TestServices::KeyboardHelper->Down();
        editableDd->opened.WaitForDefault();
        WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(editableComboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(1, editableDd->openedCount);
            VERIFY_ARE_EQUAL(-1, editableComboBox->SelectedIndex);
            VERIFY_ARE_EQUAL(2, dd->openedCount);
        });
        editableDd.SetOpenAndWait(false);
    }

    void ComboBoxCoverageIntegrationTests::RightToLeftPopupStaysInsideWindow()
    {
        TestCleanupWrapper cleanup;

        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 400));

        xaml_controls::ComboBox^ comboBox = nullptr;
        DropDownTracker dd;

        RunOnUIThread([&]()
        {
            comboBox = NewComboBox(100, { L"An item that is much wider than the ComboBox", L"Another rather long item text", L"Short" });
            comboBox->FlowDirection = xaml::FlowDirection::RightToLeft;
            comboBox->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            comboBox->VerticalAlignment = xaml::VerticalAlignment::Top;
            comboBox->Margin = xaml::ThicknessHelper::FromLengths(0, 100, 0, 0);
            dd.Attach(comboBox);
            SetContent(ref new xaml_controls::Grid(), { comboBox });
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            // Keep the drop-down inside the window so its placement is measured against the window bounds.
            auto popup = GetTemplatePopup(comboBox);
            VERIFY_IS_NOT_NULL(popup);
            popup->ShouldConstrainToRootBounds = true;
        });

        dd.SetOpenAndWait(true);

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(1, dd->openedCount);
            VERIFY_IS_TRUE(GetTemplatePopup(comboBox)->IsOpen);

            auto popupBorder = GetOpenPopupPart(comboBox, L"PopupBorder");
            VERIFY_IS_NOT_NULL(popupBorder);
            if (popupBorder == nullptr)
            {
                return;
            }

            auto comboBoxBounds = GetBoundsInRoot(comboBox);
            auto popupBounds = GetBoundsInRoot(popupBorder);
            LogBounds(L"ComboBox", comboBoxBounds);
            LogBounds(L"Drop-down", popupBounds);

            // Precondition: the ComboBox sits at the window's left edge and its items are wider than it.
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(comboBoxBounds.X), 1.0f);
            VERIFY_IS_GREATER_THAN(popupBounds.Width, comboBoxBounds.Width + 1.0f);

            // The drop-down opens fully inside the window.
            VERIFY_IS_GREATER_THAN_OR_EQUAL(popupBounds.X, -1.0f);
            VERIFY_IS_LESS_THAN_OR_EQUAL(popupBounds.X + popupBounds.Width, 401.0f);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(popupBounds.Y, -1.0f);
            VERIFY_IS_LESS_THAN_OR_EQUAL(popupBounds.Y + popupBounds.Height, 401.0f);
        });

        dd.SetOpenAndWait(false);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, dd->closedCount);
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
        });
    }

    void ComboBoxCoverageIntegrationTests::TemplateWithoutOptionalPartsSupportsEditing()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        std::shared_ptr<Event> pointerReleased;
        DropDownTracker dd;

        RunOnUIThread([&]()
        {
            comboBox = LoadComboBox(
                L"<ComboBox xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"    Width='200' Height='40' IsEditable='True' HorizontalAlignment='Center' VerticalAlignment='Center'>"
                L"<ComboBox.Template>"
                L"<ControlTemplate TargetType='ComboBox'>"
                L"<Grid Background='Transparent'>"
                L"<ContentPresenter x:Name='ContentPresenter' />"
                L"<Popup x:Name='Popup'>"
                L"<Border x:Name='PopupBorder' Background='White'>"
                L"<ScrollViewer x:Name='ScrollViewer'><ItemsPresenter /></ScrollViewer>"
                L"</Border>"
                L"</Popup>"
                L"</Grid>"
                L"</ControlTemplate>"
                L"</ComboBox.Template>"
                L"<x:String>One</x:String><x:String>Two</x:String><x:String>Three</x:String>"
                L"</ComboBox>");
            dd.Attach(comboBox);
            auto root = ref new xaml_controls::Grid();
            pointerReleased = AttachPointerReleasedEvent(root);
            SetContent(root, { comboBox });
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(comboBox->IsEditable);
            VERIFY_IS_NULL(TreeHelper::GetVisualChildByName(comboBox, L"EditableText"));
            VERIFY_IS_NOT_NULL(GetTemplatePopup(comboBox));
            VERIFY_ARE_EQUAL(3u, comboBox->Items->Size);
        });

        LOG_OUTPUT(L"Without a drop-down overlay a click focuses the editable ComboBox but does not open it.");
        TestServices::InputHelper->LeftMouseClick(comboBox);
        pointerReleased->WaitForDefault();
        WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(0, dd->openedCount);
            VERIFY_IS_TRUE(IsFocused(comboBox));
        });

        LOG_OUTPUT(L"Without a text box typing does not search or select.");
        TypeCharacters({ L"t" });
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(-1, comboBox->SelectedIndex);
            VERIFY_ARE_EQUAL(0, dd->selectionChangedCount);
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
        });

        LOG_OUTPUT(L"The drop-down opens and closes programmatically, at least as wide as the ComboBox.");
        dd.SetOpenAndWait(true);
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(comboBox->IsDropDownOpen);
            VERIFY_IS_TRUE(GetTemplatePopup(comboBox)->IsOpen);
            VERIFY_ARE_EQUAL(1, dd->openedCount);
            auto popupBorder = GetOpenPopupPart(comboBox, L"PopupBorder");
            VERIFY_IS_NOT_NULL(popupBorder);
            if (popupBorder != nullptr)
            {
                VERIFY_IS_GREATER_THAN_OR_EQUAL(popupBorder->ActualWidth, comboBox->ActualWidth - 1.0);
                VERIFY_IS_GREATER_THAN(popupBorder->ActualHeight, 0.0);
            }
        });
        dd.SetOpenAndWait(false);
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(1, dd->closedCount);
            VERIFY_ARE_EQUAL(-1, comboBox->SelectedIndex);
            VERIFY_ARE_EQUAL(0, dd->selectionChangedCount);

            LOG_OUTPUT(L"A programmatic selection is shown in the selection box.");
            comboBox->SelectedItem = ref new Platform::String(L"Two");
            VERIFY_ARE_EQUAL(1, comboBox->SelectedIndex);
            VerifyString(L"Two", comboBox->SelectionBoxItem);
            VERIFY_ARE_EQUAL(1, dd->selectionChangedCount);
        });
    }

    void ComboBoxCoverageIntegrationTests::HeaderPointerInteractionDoesNotActivateComboBox()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        xaml_controls::ComboBox^ buttonHeaderComboBox = nullptr;
        xaml_controls::Border^ header = nullptr;
        xaml_controls::Button^ headerButton = nullptr;
        xaml_controls::Button^ neutralButton = nullptr;
        xaml::FrameworkElement^ body = nullptr;
        xaml::FrameworkElement^ buttonHeaderBody = nullptr;
        DropDownTracker dd;
        DropDownTracker buttonHeaderDd;
        PointerMoveWaiter pointerMoves;
        auto clickCount = std::make_shared<int>(0);
        auto clickEvent = std::make_shared<Event>();
        auto clickRegistration = CreateSafeEventRegistration(xaml_controls::Button, Click);

        RunOnUIThread([&]()
        {
            // A hit-testable header that fills the header row.
            header = ref new xaml_controls::Border();
            header->Height = 24;
            header->Background = ref new xaml_media::SolidColorBrush(::Windows::UI::Color{ 255, 200, 200, 255 });

            comboBox = NewComboBox(200, { L"One", L"Two" });
            comboBox->Header = header;
            dd.Attach(comboBox);

            headerButton = ref new xaml_controls::Button();
            headerButton->Content = ref new Platform::String(L"Header button");
            clickRegistration.Attach(headerButton, [clickCount, clickEvent]()
            {
                ++*clickCount;
                clickEvent->Set();
            });

            buttonHeaderComboBox = NewComboBox(200, { L"One", L"Two" });
            buttonHeaderComboBox->Header = headerButton;
            buttonHeaderDd.Attach(buttonHeaderComboBox);

            neutralButton = ref new xaml_controls::Button();
            neutralButton->Content = ref new Platform::String(L"Neutral");
            auto root = ref new xaml_controls::StackPanel();
            pointerMoves.Attach(root);
            SetContent(root, { neutralButton, comboBox, buttonHeaderComboBox });
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            body = TreeHelper::GetVisualChildByName(comboBox, L"Background");
            buttonHeaderBody = TreeHelper::GetVisualChildByName(buttonHeaderComboBox, L"Background");
        });
        VERIFY_IS_NOT_NULL(body);
        VERIFY_IS_NOT_NULL(buttonHeaderBody);

        // Moves the mouse over the element and checks the ComboBox's CommonStates state.
        auto moveAndVerifyState = [&](xaml::FrameworkElement^ target, const wchar_t* expectedState)
        {
            pointerMoves.MoveMouseAndWait(target);
            RunOnUIThread([&]() { VerifyState(comboBox, L"CommonStates", expectedState); });
        };

        LOG_OUTPUT(L"Pointer enters the ComboBox over the header: not over the ComboBox target area.");
        pointerMoves.MoveMouseAndWait(neutralButton);
        moveAndVerifyState(header, L"Normal");

        LOG_OUTPUT(L"Moving between the header and the body enters and leaves the target area.");
        moveAndVerifyState(body, L"PointerOver");
        moveAndVerifyState(header, L"Normal");
        moveAndVerifyState(body, L"PointerOver");
        moveAndVerifyState(neutralButton, L"Normal");

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(0, dd->openedCount);
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
        });

        LOG_OUTPUT(L"Clicking a Button in the header clicks the Button and does not open the ComboBox.");
        TestServices::InputHelper->LeftMouseClick(headerButton);
        clickEvent->WaitForDefault();
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, *clickCount);
            VERIFY_IS_FALSE(buttonHeaderComboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(0, buttonHeaderDd->openedCount);
            VERIFY_IS_TRUE(IsFocused(headerButton));
            VerifyNotInState(buttonHeaderComboBox, L"CommonStates", L"Pressed");
        });

        LOG_OUTPUT(L"A click on the body of the same ComboBox still opens it (control case).");
        buttonHeaderDd->opened.Reset();
        TestServices::InputHelper->LeftMouseClick(buttonHeaderBody);
        buttonHeaderDd->opened.WaitForDefault();
        WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(buttonHeaderComboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(1, buttonHeaderDd->openedCount);
            VERIFY_ARE_EQUAL(1, *clickCount);
        });
        buttonHeaderDd.SetOpenAndWait(false);
    }

    void ComboBoxCoverageIntegrationTests::NestedComboBoxInHeaderDoesNotLeakTargetClassification()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ outerComboBox = nullptr;
        xaml_controls::ComboBox^ innerComboBox = nullptr;
        xaml_controls::Button^ neutralButton = nullptr;
        xaml::FrameworkElement^ outerBody = nullptr;
        xaml::FrameworkElement^ innerBody = nullptr;
        DropDownTracker outerDd;
        DropDownTracker innerDd;
        PointerMoveWaiter pointerMoves;

        RunOnUIThread([&]()
        {
            innerComboBox = NewComboBox(160, { L"InnerOne", L"InnerTwo" });
            innerDd.Attach(innerComboBox);

            outerComboBox = NewComboBox(200, { L"OuterOne", L"OuterTwo" });
            outerComboBox->Header = innerComboBox;
            outerDd.Attach(outerComboBox);

            neutralButton = ref new xaml_controls::Button();
            neutralButton->Content = ref new Platform::String(L"Neutral");

            auto panel = ref new xaml_controls::StackPanel();
            panel->Spacing = 12;
            panel->Margin = xaml::ThicknessHelper::FromUniformLength(20);
            panel->Children->Append(outerComboBox);
            panel->Children->Append(neutralButton);
            pointerMoves.Attach(panel);
            TestServices::WindowHelper->WindowContent = panel;
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            auto outerTemplateRoot = dynamic_cast<xaml::FrameworkElement^>(xaml_media::VisualTreeHelper::GetChild(outerComboBox, 0));
            outerBody = outerTemplateRoot ? dynamic_cast<xaml::FrameworkElement^>(outerTemplateRoot->FindName(L"Background")) : nullptr;
            auto innerTemplateRoot = dynamic_cast<xaml::FrameworkElement^>(xaml_media::VisualTreeHelper::GetChild(innerComboBox, 0));
            innerBody = innerTemplateRoot ? dynamic_cast<xaml::FrameworkElement^>(innerTemplateRoot->FindName(L"Background")) : nullptr;
        });
        VERIFY_IS_NOT_NULL(outerBody);
        VERIFY_IS_NOT_NULL(innerBody);
        VERIFY_IS_FALSE(outerBody == innerBody);
        if (!outerBody || !innerBody)
        {
            return;
        }

        // Hovering innerBody evaluates ComboBox::IsChildOfTarget on innerComboBox first (true), then bubbles the
        // same OriginalSource to outerComboBox where it belongs to outerComboBox's Header (false).
        pointerMoves.MoveMouseAndWait(neutralButton);
        RunOnUIThread([&]()
        {
            VerifyState(innerComboBox, L"CommonStates", L"Normal");
            VerifyState(outerComboBox, L"CommonStates", L"Normal");
        });

        pointerMoves.MoveMouseAndWait(innerBody);
        RunOnUIThread([&]()
        {
            VerifyState(innerComboBox, L"CommonStates", L"PointerOver");
            VerifyState(outerComboBox, L"CommonStates", L"Normal");
        });

        // Clicking innerBody opens only innerComboBox and focuses an item in its popup, exercising the logical-parent
        // lookup path in ComboBox::IsChildOfTarget (via ComboBox::HasFocus) after pointer input.
        innerDd->opened.Reset();
        TestServices::InputHelper->LeftMouseClick(innerBody);
        innerDd->opened.WaitForDefault();
        WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(innerComboBox->IsDropDownOpen);
            VERIFY_IS_FALSE(outerComboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(0, outerDd->openedCount);
            VerifyState(outerComboBox, L"CommonStates", L"Normal");
        });
        innerDd.SetOpenAndWait(false);

        pointerMoves.MoveMouseAndWait(outerBody);
        RunOnUIThread([&]()
        {
            VerifyState(innerComboBox, L"CommonStates", L"Normal");
            VerifyState(outerComboBox, L"CommonStates", L"PointerOver");
        });
    }

    void ComboBoxCoverageIntegrationTests::ConstrainedPopupRepositionsNearWindowEdges()
    {
        TestCleanupWrapper cleanup;

        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 400));

        xaml_controls::ComboBox^ editableComboBox = nullptr;
        xaml_controls::ComboBox^ shiftedComboBox = nullptr;
        xaml_controls::ComboBox^ marginComboBox = nullptr;
        DropDownTracker editableDd;
        DropDownTracker shiftedDd;
        DropDownTracker marginDd;

        RunOnUIThread([&]()
        {
            auto createComboBox = [](double left, double top)
            {
                auto comboBox = NewComboBox(150, { L"One", L"Two", L"Three" });
                comboBox->HorizontalAlignment = xaml::HorizontalAlignment::Left;
                comboBox->VerticalAlignment = xaml::VerticalAlignment::Top;
                comboBox->Margin = xaml::ThicknessHelper::FromLengths(left, top, 0, 0);
                return comboBox;
            };

            // An editable ComboBox at the bottom edge of the window.
            editableComboBox = createComboBox(200, 350);
            editableComboBox->IsEditable = true;
            editableDd.Attach(editableComboBox);

            // A ComboBox moved partly past the left edge of the window.
            shiftedComboBox = createComboBox(0, 20);
            auto shift = ref new xaml_media::TranslateTransform();
            shift->X = -40;
            shiftedComboBox->RenderTransform = shift;
            shiftedDd.Attach(shiftedComboBox);

            // A ComboBox whose drop-down border gets a negative left margin.
            marginComboBox = createComboBox(50, 120);
            marginDd.Attach(marginComboBox);

            SetContent(ref new xaml_controls::Grid(), { editableComboBox, shiftedComboBox, marginComboBox });
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            for (auto comboBox : { editableComboBox, shiftedComboBox, marginComboBox })
            {
                auto popup = GetTemplatePopup(comboBox);
                VERIFY_IS_NOT_NULL(popup);
                popup->ShouldConstrainToRootBounds = true;
            }

            auto marginBorder = GetPopupBorder(GetTemplatePopup(marginComboBox));
            VERIFY_IS_NOT_NULL(marginBorder);
            auto margin = marginBorder->Margin;
            margin.Left = -4;
            marginBorder->Margin = margin;

            editableComboBox->Focus(xaml::FocusState::Keyboard);
        });
        WaitForIdle();

        // Bounds of the open drop-down border and of the ComboBox's Background part.
        auto getBounds = [](xaml_controls::ComboBox^ comboBox, wf::Rect& popupBounds, wf::Rect& backgroundBounds) -> xaml::FrameworkElement^
        {
            auto popup = GetTemplatePopup(comboBox);
            VERIFY_IS_TRUE(popup->IsOpen);
            auto popupBorder = GetPopupBorder(popup);
            auto background = TreeHelper::GetVisualChildByName(comboBox, L"Background");
            VERIFY_IS_NOT_NULL(popupBorder);
            VERIFY_IS_NOT_NULL(background);
            if (popupBorder == nullptr || background == nullptr)
            {
                return nullptr;
            }
            popupBounds = GetBoundsInRoot(popupBorder);
            backgroundBounds = GetBoundsInRoot(background);
            LogBounds(L"Drop-down", popupBounds);
            LogBounds(L"ComboBox background", backgroundBounds);
            return popupBorder;
        };
        wf::Rect popupBounds = {};
        wf::Rect backgroundBounds = {};

        LOG_OUTPUT(L"An editable ComboBox at the bottom edge opens its drop-down above itself.");
        editableDd.SetOpenAndWait(true);
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(GetTemplatePopup(editableComboBox)->ShouldConstrainToRootBounds);
            VERIFY_IS_LESS_THAN(GetTemplatePopup(editableComboBox)->VerticalOffset, 0.0);
            auto popupBorder = safe_cast<xaml_controls::Border^>(getBounds(editableComboBox, popupBounds, backgroundBounds));
            if (popupBorder == nullptr)
            {
                return;
            }

            auto borderThickness = popupBorder->BorderThickness;
            auto padding = popupBorder->Padding;
            const float chrome = static_cast<float>(borderThickness.Top + borderThickness.Bottom + padding.Top + padding.Bottom);
            LOG_OUTPUT(L"Chrome %f.", chrome);

            // The drop-down sits above the ComboBox, inside the window.
            VERIFY_IS_GREATER_THAN_OR_EQUAL(popupBounds.Y, -1.0f);
            VERIFY_IS_LESS_THAN_OR_EQUAL(popupBounds.Y + popupBounds.Height, backgroundBounds.Y + chrome + 1.0f);
            VERIFY_IS_LESS_THAN(popupBounds.Y, backgroundBounds.Y);
            VERIFY_IS_GREATER_THAN(popupBounds.Height, backgroundBounds.Height);
        });
        editableDd.SetOpenAndWait(false);

        LOG_OUTPUT(L"A ComboBox partly past the left edge opens its drop-down at the window's left edge.");
        shiftedDd.SetOpenAndWait(true);
        RunOnUIThread([&]()
        {
            if (getBounds(shiftedComboBox, popupBounds, backgroundBounds) != nullptr)
            {
                VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(backgroundBounds.X + 40.0f), 1.0f);
                VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(popupBounds.X), 1.0f);
                VERIFY_IS_LESS_THAN_OR_EQUAL(popupBounds.X + popupBounds.Width, 401.0f);
            }
        });
        shiftedDd.SetOpenAndWait(false);

        LOG_OUTPUT(L"A negative left margin on the drop-down border is honored and the border stays inside the window.");
        marginDd.SetOpenAndWait(true);
        RunOnUIThread([&]()
        {
            if (getBounds(marginComboBox, popupBounds, backgroundBounds) != nullptr)
            {
                VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(popupBounds.X - (backgroundBounds.X - 4.0f)), 1.0f);
                VERIFY_IS_GREATER_THAN_OR_EQUAL(popupBounds.X, 0.0f);
            }
        });
        marginDd.SetOpenAndWait(false);

        RunOnUIThread([&]()
        {
            for (auto log : { editableDd.Log(), shiftedDd.Log(), marginDd.Log() })
            {
                VERIFY_ARE_EQUAL(1, log->openedCount);
                VERIFY_ARE_EQUAL(1, log->closedCount);
            }
        });
    }

    void ComboBoxCoverageIntegrationTests::EditableEscapeRestoresCommittedCustomValue()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        auto keyLog = std::make_shared<KeyLog>();
        auto textSubmittedCount = std::make_shared<int>(0);
        DropDownTracker dd;
        auto textSubmittedRegistration = CreateSafeEventRegistration(xaml_controls::ComboBox, TextSubmitted);

        RunOnUIThread([&]()
        {
            comboBox = NewComboBox(300, { L"One", L"Two", L"Three" });
            comboBox->IsEditable = true;
            comboBox->SelectionChangedTrigger = xaml_controls::ComboBoxSelectionChangedTrigger::Always;
            dd.Attach(comboBox);
            textSubmittedRegistration.Attach(comboBox, [textSubmittedCount]() { ++*textSubmittedCount; });
            auto root = ref new xaml_controls::StackPanel();
            AttachKeyLog(root, keyLog);
            SetContent(root, { comboBox });
        });
        WaitForIdle();

        RunOnUIThread([&]() { textBox = GetEditableText(comboBox); });
        VERIFY_IS_NOT_NULL(textBox);
        FocusAndWait(textBox);

        LOG_OUTPUT(L"Commit a custom value.");
        TypeCharacters({ L"c", L"u", L"s", L"t", L"o", L"m" });
        TestServices::KeyboardHelper->Enter();
        WaitForIdle();

        int selectionChangesAfterCommit = 0;
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, *textSubmittedCount);
            VERIFY_ARE_EQUAL(-1, comboBox->SelectedIndex);
            VerifyString(L"custom", comboBox->SelectedItem);
            VerifyString(L"custom", textBox->Text);
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            selectionChangesAfterCommit = dd->selectionChangedCount;
        });

        LOG_OUTPUT(L"Escape on the closed editable ComboBox is handled and keeps the custom value.");
        TestServices::KeyboardHelper->Escape();
        WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, CountObserved(*keyLog, c_keyEscape));
            VERIFY_ARE_EQUAL(1, CountObserved(*keyLog, c_keyEscape, true));
            VERIFY_ARE_EQUAL(0, CountUnhandled(*keyLog, c_keyEscape));
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(-1, comboBox->SelectedIndex);
            VerifyString(L"custom", comboBox->SelectedItem);
            VerifyString(L"custom", textBox->Text);
            VERIFY_ARE_EQUAL(selectionChangesAfterCommit, dd->selectionChangedCount);
            VERIFY_ARE_EQUAL(1, *textSubmittedCount);
        });

        LOG_OUTPUT(L"Type text that matches no item, without Enter, then Escape on the closed ComboBox: nothing is submitted and the committed custom value stays selected.");
        TypeCharacters({ L"x", L"y", L"z" });
        WaitForIdle();
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Text before Escape: %s", textBox->Text->Data());
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(1, *textSubmittedCount);
            VerifyString(L"custom", comboBox->SelectedItem);
        });
        TestServices::KeyboardHelper->Escape();
        WaitForIdle();
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Text after Escape: %s", textBox->Text->Data());
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(1, *textSubmittedCount);
            VERIFY_ARE_EQUAL(-1, comboBox->SelectedIndex);
            VerifyString(L"custom", comboBox->SelectedItem);
            VERIFY_ARE_EQUAL(selectionChangesAfterCommit, dd->selectionChangedCount);
            VERIFY_ARE_EQUAL(2, CountObserved(*keyLog, c_keyEscape, true));
            VERIFY_ARE_EQUAL(0, CountUnhandled(*keyLog, c_keyEscape));
        });
        LOG_OUTPUT(L"Open with Down and arrow to the first item, which the Always trigger selects.");
        dd->opened.Reset();
        TestServices::KeyboardHelper->Down();
        dd->opened.WaitForDefault();
        WaitForIdle();
        Down();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(0, comboBox->SelectedIndex);
            VerifyString(L"One", textBox->Text);
        });

        LOG_OUTPUT(L"Escape cancels: the drop-down closes and the committed custom value comes back.");
        dd->closed.Reset();
        TestServices::KeyboardHelper->Escape();
        dd->closed.WaitForDefault();
        WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(1, dd->closedCount);
            VERIFY_ARE_EQUAL(-1, comboBox->SelectedIndex);
            VerifyString(L"custom", comboBox->SelectedItem);
            VerifyString(L"custom", textBox->Text);
            VERIFY_ARE_EQUAL(1, *textSubmittedCount);

            LOG_OUTPUT(L"Clearing Text programmatically empties the text but keeps the selection.");
            comboBox->Text = ref new Platform::String(L"draft");
            VerifyString(L"draft", comboBox->Text);
            comboBox->Text = nullptr;
            VerifyString(L"", comboBox->Text);
            VERIFY_ARE_EQUAL(-1, comboBox->SelectedIndex);
            VerifyString(L"custom", comboBox->SelectedItem);
        });
        WaitForIdle();
        RunOnUIThread([&]()
        {
            // Text is two-way bound to the editable text box.
            VerifyString(L"", textBox->Text);
            VerifyString(L"custom", comboBox->SelectedItem);
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
        });
    }

    void ComboBoxCoverageIntegrationTests::UIElementItemFaceplateReturnsContentOnRemoval()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        xaml_controls::ComboBoxItem^ selectedItem = nullptr;
        xaml_controls::TextBlock^ selectedContent = nullptr;
        xaml_controls::ContentPresenter^ faceplate = nullptr;
        DropDownTracker dd;

        RunOnUIThread([&]()
        {
            comboBox = NewComboBox(200, {});
            for (auto text : { L"One", L"Two", L"Three" })
            {
                auto content = ref new xaml_controls::TextBlock();
                content->Text = ref new Platform::String(text);
                auto item = ref new xaml_controls::ComboBoxItem();
                item->Content = content;
                comboBox->Items->Append(item);
            }
            selectedItem = safe_cast<xaml_controls::ComboBoxItem^>(comboBox->Items->GetAt(1));
            selectedContent = safe_cast<xaml_controls::TextBlock^>(selectedItem->Content);
            comboBox->SelectedIndex = 1;
            dd.Attach(comboBox);
            SetContent(ref new xaml_controls::Grid(), { comboBox });
        });
        WaitForIdle();

        LOG_OUTPUT(L"Open and close once so the items are realized.");
        dd.SetOpenAndWait(true);
        RunOnUIThread([&]()
        {
            // While open, the selected item shows its own content in the list.
            VerifySame(selectedContent, selectedItem->Content);
        });
        dd.SetOpenAndWait(false);

        RunOnUIThread([&]()
        {
            faceplate = dynamic_cast<xaml_controls::ContentPresenter^>(TreeHelper::GetVisualChildByName(comboBox, L"ContentPresenter"));
            VERIFY_IS_NOT_NULL(faceplate);
            if (faceplate == nullptr)
            {
                return;
            }

            // Closed, the selected UIElement content is shown on the faceplate (it can only have one parent).
            VerifySame(selectedContent, faceplate->Content);
            VerifySame(selectedContent, comboBox->SelectionBoxItem);

            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
        });

        // Re-applying the template while a UIElement item is selected is not exercised: after Template is cleared and
        // restored, the new faceplate does not get the selected content back, opening the drop-down then fails with
        // E_INVALIDARG and the UI thread stops completing ticks (observed on the VM).
        LOG_OUTPUT(L"Open and close again: the selected content moves to the list and back to the faceplate.");
        dd.SetOpenAndWait(true);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2, dd->openedCount);
            auto popup = GetTemplatePopup(comboBox);
            VERIFY_IS_NOT_NULL(popup);
            VERIFY_IS_TRUE(popup != nullptr && popup->IsOpen);
            VerifySame(selectedContent, selectedItem->Content);
        });
        dd.SetOpenAndWait(false);

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2, dd->closedCount);
            VERIFY_IS_NOT_NULL(faceplate);
            if (faceplate == nullptr)
            {
                return;
            }
            VerifySame(selectedContent, faceplate->Content);

            LOG_OUTPUT(L"Removing the selected item gives its content back to it and clears the selection.");
            const int selectionChangesBefore = dd->selectionChangedCount;
            comboBox->Items->RemoveAt(1);

            VERIFY_ARE_EQUAL(2u, comboBox->Items->Size);
            VERIFY_ARE_EQUAL(-1, comboBox->SelectedIndex);
            VERIFY_IS_NULL(comboBox->SelectedItem);
            VERIFY_IS_NULL(comboBox->SelectionBoxItem);
            VerifySame(selectedContent, selectedItem->Content);
            VerifySame(selectedContent, faceplate->Content, false);
            VERIFY_ARE_EQUAL(selectionChangesBefore + 1, dd->selectionChangedCount);
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VerifySame(selectedContent, selectedItem->Content);
            VERIFY_IS_NULL(comboBox->SelectionBoxItem);
            VERIFY_ARE_EQUAL(2, dd->openedCount);
        });
    }

    void ComboBoxCoverageIntegrationTests::TemplateWithoutPopupPartDoesNotOpenPopup()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        DropDownTracker dd;

        RunOnUIThread([&]()
        {
            comboBox = LoadComboBox(
                L"<ComboBox xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"    Width='200' Height='40' SelectedIndex='0'>"
                L"<ComboBox.Template>"
                L"<ControlTemplate TargetType='ComboBox'>"
                L"<Grid Background='Transparent'><ContentPresenter x:Name='ContentPresenter' /></Grid>"
                L"</ControlTemplate>"
                L"</ComboBox.Template>"
                L"<x:String>One</x:String><x:String>Two</x:String><x:String>Three</x:String>"
                L"</ComboBox>");
            dd.Attach(comboBox);
            SetContent(ref new xaml_controls::Grid(), { comboBox });
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(GetTemplatePopup(comboBox));
            VERIFY_ARE_EQUAL(0, comboBox->SelectedIndex);
            VerifyString(L"One", comboBox->SelectionBoxItem);

            LOG_OUTPUT(L"Opening raises DropDownOpened but there is no popup to show.");
            VERIFY_IS_TRUE(CallProduct(L"Open", [&]() { comboBox->IsDropDownOpen = true; }));
            VERIFY_IS_TRUE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(1, dd->openedCount);
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(0u, xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(comboBox->XamlRoot)->Size);
            VERIFY_IS_TRUE(CallProduct(L"Close", [&]() { comboBox->IsDropDownOpen = false; }));
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
        });
        dd->closed.WaitForDefault();
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, dd->openedCount);
            VERIFY_ARE_EQUAL(1, dd->closedCount);
            VERIFY_ARE_EQUAL(0, comboBox->SelectedIndex);
            VerifyString(L"One", comboBox->SelectionBoxItem);
        });

        LOG_OUTPUT(L"The keyboard still changes the selection shown on the faceplate.");
        FocusAndWait(comboBox);
        Down();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, comboBox->SelectedIndex);
            VerifyString(L"Two", comboBox->SelectionBoxItem);
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(1, dd->openedCount);
            VERIFY_ARE_EQUAL(0u, xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(comboBox->XamlRoot)->Size);
        });
    }

    void ComboBoxCoverageIntegrationTests::EditableSearchHonorsSelectionChangedTrigger()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ committedComboBox = nullptr;
        xaml_controls::ComboBox^ alwaysComboBox = nullptr;
        xaml_controls::TextBox^ committedTextBox = nullptr;
        xaml_controls::TextBox^ alwaysTextBox = nullptr;
        xaml_controls::Button^ nextButton = nullptr;
        DropDownTracker committedDd;
        DropDownTracker alwaysDd;

        RunOnUIThread([&]()
        {
            committedComboBox = NewComboBox(300, { L"One", L"Two", L"Three" });
            committedComboBox->IsEditable = true;
            committedDd.Attach(committedComboBox);

            alwaysComboBox = NewComboBox(300, { L"One", L"Two", L"Three" });
            alwaysComboBox->IsEditable = true;
            alwaysComboBox->SelectionChangedTrigger = xaml_controls::ComboBoxSelectionChangedTrigger::Always;
            alwaysDd.Attach(alwaysComboBox);

            nextButton = ref new xaml_controls::Button();
            nextButton->Content = ref new Platform::String(L"Next");
            SetContent(ref new xaml_controls::StackPanel(), { committedComboBox, alwaysComboBox, nextButton });
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            committedTextBox = GetEditableText(committedComboBox);
            alwaysTextBox = GetEditableText(alwaysComboBox);
        });
        VERIFY_IS_NOT_NULL(committedTextBox);
        VERIFY_IS_NOT_NULL(alwaysTextBox);

        LOG_OUTPUT(L"Committed: typing completes the matching item without selecting it.");
        FocusAndWait(committedTextBox);
        TypeCharacters({ L"t", L"w" });
        RunOnUIThread([&]()
        {
            VerifyString(L"Two", committedTextBox->Text);
            VERIFY_ARE_EQUAL(-1, committedComboBox->SelectedIndex);
            VERIFY_ARE_EQUAL(0, committedDd->selectionChangedCount);
            VERIFY_IS_FALSE(committedComboBox->IsDropDownOpen);
        });

        LOG_OUTPUT(L"Opening the drop-down shows the match as selected while the selection is still uncommitted.");
        committedDd->opened.Reset();
        TestServices::KeyboardHelper->Down();
        committedDd->opened.WaitForDefault();
        WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(committedComboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(-1, committedComboBox->SelectedIndex);
            VERIFY_ARE_EQUAL(0, committedDd->selectionChangedCount);

            auto match = dynamic_cast<xaml_controls::ComboBoxItem^>(committedComboBox->ContainerFromIndex(1));
            auto other = dynamic_cast<xaml_controls::ComboBoxItem^>(committedComboBox->ContainerFromIndex(2));
            VERIFY_IS_NOT_NULL(match);
            VERIFY_IS_NOT_NULL(other);
            if (match == nullptr || other == nullptr)
            {
                return;
            }

            auto matchState = GetCurrentStateName(match, L"CommonStates");
            auto otherState = GetCurrentStateName(other, L"CommonStates");
            LOG_OUTPUT(L"Match state %s, other state %s.", matchState ? matchState->Data() : L"<none>", otherState ? otherState->Data() : L"<none>");
            auto isSelectedState = [](Platform::String^ state) { return state != nullptr && wcsncmp(state->Data(), L"Selected", 8) == 0; };
            VERIFY_IS_FALSE(match->IsSelected);
            VERIFY_IS_TRUE(isSelectedState(matchState));
            VERIFY_IS_FALSE(isSelectedState(otherState));
        });

        LOG_OUTPUT(L"Closing commits the match.");
        committedDd.SetOpenAndWait(false);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, committedComboBox->SelectedIndex);
            VERIFY_ARE_EQUAL(1, committedDd->selectionChangedCount);
            VerifyString(L"Two", committedTextBox->Text);
        });

        LOG_OUTPUT(L"Always: typing selects the matching item immediately.");
        FocusAndWait(alwaysTextBox);
        TypeCharacters({ L"t" });
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, alwaysComboBox->SelectedIndex);
            VERIFY_ARE_EQUAL(1, alwaysDd->selectionChangedCount);
            VerifyString(L"Two", alwaysTextBox->Text);
            VERIFY_IS_FALSE(alwaysComboBox->IsDropDownOpen);
        });

        LOG_OUTPUT(L"Clearing the text and tabbing away keeps the selection and restores its text.");
        PressKeys(L"$d$_ctrl#$d$_a#$u$_a#$u$_ctrl");
        TestServices::KeyboardHelper->Delete();
        WaitForIdle();
        RunOnUIThread([&]() { VerifyString(L"", alwaysTextBox->Text); });
        TestServices::KeyboardHelper->Tab();
        WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, alwaysComboBox->SelectedIndex);
            VERIFY_ARE_EQUAL(1, alwaysDd->selectionChangedCount);
            VerifyString(L"Two", alwaysTextBox->Text);
            VERIFY_IS_TRUE(IsFocused(nextButton));
            VERIFY_IS_FALSE(alwaysComboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(0, alwaysDd->openedCount);
        });
    }

    void ComboBoxCoverageIntegrationTests::TypeAheadHandlesStringableAndUnstringableItems()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ uriComboBox = nullptr;
        xaml_controls::ComboBox^ providerComboBox = nullptr;
        xaml_controls::ComboBox^ unstringableComboBox = nullptr;

        RunOnUIThread([&]()
        {
            uriComboBox = NewComboBox(300, {});
            for (auto uri : { L"mailto:someone@example.com", L"http://h.example.com/", L"ftp://f.example.com/" })
            {
                uriComboBox->Items->Append(ref new wf::Uri(ref new Platform::String(uri)));
            }

            providerComboBox = NewComboBox(300, {});
            providerComboBox->DisplayMemberPath = L"Nickname";
            for (auto text : { L"Banana", L"Cherry", L"Apple" })
            {
                providerComboBox->Items->Append(ref new CbCovStringRepresentationItem(ref new Platform::String(text)));
            }

            // The middle item is neither IStringable, an IPropertyValue nor an ICustomPropertyProvider, so it has no string form.
            unstringableComboBox = NewComboBox(300, {});
            unstringableComboBox->Items->Append(ref new CbCovStringableItem(L"Apple"));
            unstringableComboBox->Items->Append(ref new ::Windows::Foundation::Collections::PropertySet());
            unstringableComboBox->Items->Append(ref new CbCovStringableItem(L"Avocado"));
            unstringableComboBox->SelectedIndex = 0;
            SetContent(ref new xaml_controls::StackPanel(), { uriComboBox, providerComboBox, unstringableComboBox });
        });
        WaitForIdle();

        // Types the characters with a type-ahead timeout before each one and checks the resulting selections.
        auto typeAndVerify = [](xaml_controls::ComboBox^ comboBox, std::initializer_list<std::pair<const wchar_t*, int>> steps)
        {
            bool first = true;
            for (auto step : steps)
            {
                if (!first)
                {
                    WaitForTypeAheadTimeout();
                }
                first = false;
                TypeCharacters({ step.first });
                RunOnUIThread([&]()
                {
                    VERIFY_ARE_EQUAL(step.second, comboBox->SelectedIndex);
                    VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
                });
            }
        };

        LOG_OUTPUT(L"IStringable items are matched by their string form.");
        FocusAndWait(uriComboBox);
        typeAndVerify(uriComboBox, { { L"h", 1 }, { L"f", 2 } });

        LOG_OUTPUT(L"Items whose display member is null are matched by their string representation, and a character that "
            L"matches no item leaves the selection unchanged.");
        FocusAndWait(providerComboBox);
        typeAndVerify(providerComboBox, { { L"c", 1 }, { L"a", 2 }, { L"z", 2 } });

        LOG_OUTPUT(L"The search stops at an item without a string form: typing 'a' from Apple does not reach Avocado behind it.");
        FocusAndWait(unstringableComboBox);
        typeAndVerify(unstringableComboBox, { { L"a", 0 } });
    }

    void ComboBoxCoverageIntegrationTests::MaxDropDownHeightUpdatesOpenPopup()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        DropDownTracker dd;
        double fullHeight = 0;
        const double lowMaxDropDownHeight = 40;

        RunOnUIThread([&]()
        {
            comboBox = NewComboBox(200, { L"One", L"Two", L"Three" });
            dd.Attach(comboBox);
            SetContent(ref new xaml_controls::Grid(), { comboBox });
        });
        WaitForIdle();

        // Logs and returns the drop-down height and the ScrollViewer's ScrollableHeight,
        // or false if a part is missing.
        auto getHeights = [&](double& height, double& scrollableHeight)
        {
            auto popupBorder = GetOpenPopupPart(comboBox, L"PopupBorder");
            auto scrollViewer = dynamic_cast<xaml_controls::ScrollViewer^>(GetOpenPopupPart(comboBox, L"ScrollViewer"));
            VERIFY_IS_NOT_NULL(popupBorder);
            VERIFY_IS_NOT_NULL(scrollViewer);
            if (popupBorder == nullptr || scrollViewer == nullptr)
            {
                return false;
            }
            height = popupBorder->ActualHeight;
            scrollableHeight = scrollViewer->ScrollableHeight;
            LOG_OUTPUT(L"Drop-down height %f, scrollable height %f.", height, scrollableHeight);
            return true;
        };

        dd.SetOpenAndWait(true);
        RunOnUIThread([&]()
        {
            double scrollableHeight = 0;
            if (getHeights(fullHeight, scrollableHeight))
            {
                // Precondition: all three items fit and are taller than the lowered maximum.
                VERIFY_IS_GREATER_THAN(fullHeight, lowMaxDropDownHeight * 2);
                VERIFY_IS_LESS_THAN_OR_EQUAL(scrollableHeight, 0.5);

                LOG_OUTPUT(L"Lower MaxDropDownHeight while the drop-down is open.");
                comboBox->MaxDropDownHeight = lowMaxDropDownHeight;
            }
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            double height = 0;
            double scrollableHeight = 0;
            if (getHeights(height, scrollableHeight))
            {
                VERIFY_IS_TRUE(comboBox->IsDropDownOpen);
                // The open drop-down shrinks and its items become scrollable.
                VERIFY_IS_LESS_THAN(height, fullHeight - 1.0);
                VERIFY_IS_GREATER_THAN(scrollableHeight, 0.0);
                VERIFY_ARE_EQUAL(1, dd->openedCount);
            }
        });
        dd.SetOpenAndWait(false);

        LOG_OUTPUT(L"An infinite MaxDropDownHeight shows every item again.");
        RunOnUIThread([&]()
        {
            comboBox->MaxDropDownHeight = std::numeric_limits<double>::infinity();
            VERIFY_ARE_EQUAL(std::numeric_limits<double>::infinity(), comboBox->MaxDropDownHeight);
        });
        dd.SetOpenAndWait(true);
        RunOnUIThread([&]()
        {
            double height = 0;
            double scrollableHeight = 0;
            if (getHeights(height, scrollableHeight))
            {
                VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(height - fullHeight), 1.0);
                VERIFY_IS_LESS_THAN_OR_EQUAL(scrollableHeight, 0.5);
                VERIFY_ARE_EQUAL(2, dd->openedCount);
            }
        });
        dd.SetOpenAndWait(false);
    }

    void ComboBoxCoverageIntegrationTests::IsEditablePropertyIdentifierDrivesEditableMode()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;

        RunOnUIThread([&]()
        {
            comboBox = NewComboBox(200, { L"One", L"Two" });
            SetContent(ref new xaml_controls::Grid(), { comboBox });
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            auto identifier = xaml_controls::ComboBox::IsEditableProperty;
            VERIFY_IS_NOT_NULL(identifier);
            VerifySame(identifier, xaml_controls::ComboBox::IsEditableProperty);
            VerifySame(comboBox->ReadLocalValue(identifier), xaml::DependencyProperty::UnsetValue);
            VERIFY_IS_FALSE(safe_cast<bool>(comboBox->GetValue(identifier)));

            auto textBox = TreeHelper::GetVisualChildByName(comboBox, L"EditableText");
            VERIFY_IS_TRUE(textBox == nullptr || textBox->Visibility == xaml::Visibility::Collapsed);

            comboBox->SetValue(identifier, true);
            VERIFY_IS_TRUE(comboBox->IsEditable);
            VERIFY_IS_TRUE(safe_cast<bool>(comboBox->ReadLocalValue(identifier)));
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            auto textBox = TreeHelper::GetVisualChildByName(comboBox, L"EditableText");
            VERIFY_IS_NOT_NULL(textBox);
            if (textBox == nullptr)
            {
                return;
            }

            // Editable mode shows the text box.
            VERIFY_ARE_EQUAL(xaml::Visibility::Visible, textBox->Visibility);

            comboBox->ClearValue(xaml_controls::ComboBox::IsEditableProperty);
            VERIFY_IS_FALSE(comboBox->IsEditable);
            VerifySame(comboBox->ReadLocalValue(xaml_controls::ComboBox::IsEditableProperty), xaml::DependencyProperty::UnsetValue);
            VERIFY_ARE_EQUAL(xaml::Visibility::Collapsed, textBox->Visibility);
        });
    }

    void ComboBoxCoverageIntegrationTests::DegenerateComboBoxesOpenAndCloseDropDown()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ emptyComboBox = nullptr;
        xaml_controls::ComboBox^ flatComboBox = nullptr;
        DropDownTracker emptyDd;
        DropDownTracker flatDd;

        RunOnUIThread([&]()
        {
            emptyComboBox = NewComboBox(200, {});
            emptyComboBox->IsEditable = true;
            emptyDd.Attach(emptyComboBox);

            flatComboBox = NewComboBox(200, { L"One", L"Two" });
            flatComboBox->Height = 0;
            flatDd.Attach(flatComboBox);
            SetContent(ref new xaml_controls::StackPanel(), { emptyComboBox, flatComboBox });
        });
        WaitForIdle();

        LOG_OUTPUT(L"An editable ComboBox without items opens an empty drop-down.");
        emptyDd.SetOpenAndWait(true);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(0u, emptyComboBox->Items->Size);
            VERIFY_IS_TRUE(emptyComboBox->IsDropDownOpen);
            VERIFY_IS_TRUE(GetTemplatePopup(emptyComboBox)->IsOpen);
            VERIFY_ARE_EQUAL(1, emptyDd->openedCount);
            auto popupBorder = GetOpenPopupPart(emptyComboBox, L"PopupBorder");
            VERIFY_IS_NOT_NULL(popupBorder);
            if (popupBorder != nullptr)
            {
                VERIFY_IS_GREATER_THAN_OR_EQUAL(popupBorder->ActualWidth, emptyComboBox->ActualWidth - 1.0);
            }
            VERIFY_ARE_EQUAL(-1, emptyComboBox->SelectedIndex);
        });
        emptyDd.SetOpenAndWait(false);
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(emptyComboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(1, emptyDd->openedCount);
            VERIFY_ARE_EQUAL(1, emptyDd->closedCount);
            VERIFY_ARE_EQUAL(-1, emptyComboBox->SelectedIndex);
            VERIFY_IS_NULL(emptyComboBox->SelectedItem);
        });

        LOG_OUTPUT(L"A ComboBox with zero height opens and closes its drop-down.");
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(0.0, flatComboBox->ActualHeight); });
        flatDd.SetOpenAndWait(true);
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(flatComboBox->IsDropDownOpen);
            VERIFY_IS_TRUE(GetTemplatePopup(flatComboBox)->IsOpen);
            VERIFY_ARE_EQUAL(1, flatDd->openedCount);
            VERIFY_ARE_EQUAL(0, flatDd->closedCount);
        });
        flatDd.SetOpenAndWait(false);
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(flatComboBox->IsDropDownOpen);
            VERIFY_IS_FALSE(GetTemplatePopup(flatComboBox)->IsOpen);
            VERIFY_ARE_EQUAL(1, flatDd->openedCount);
            VERIFY_ARE_EQUAL(1, flatDd->closedCount);
            VERIFY_ARE_EQUAL(-1, flatComboBox->SelectedIndex);
        });

        xaml_controls::ComboBox^ emptyListComboBox = nullptr;
        xaml_controls::ComboBox^ flatPartlessComboBox = nullptr;
        DropDownTracker emptyListDd;
        DropDownTracker flatPartlessDd;
        RunOnUIThread([&]()
        {
            emptyListComboBox = NewComboBox(200, {});
            emptyListDd.Attach(emptyListComboBox);

            // Without a Background part the drop-down is placed from the ComboBox's own size, which is zero here.
            flatPartlessComboBox = LoadComboBox(
                L"<ComboBox xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"    Width='200' Height='0' MinHeight='0'>"
                L"<ComboBox.Template>"
                L"<ControlTemplate TargetType='ComboBox'>"
                L"<Grid Background='Transparent'>"
                L"<ContentPresenter x:Name='ContentPresenter' />"
                L"<Popup x:Name='Popup'>"
                L"<Border x:Name='PopupBorder' Background='White'>"
                L"<ScrollViewer x:Name='ScrollViewer'><ItemsPresenter /></ScrollViewer>"
                L"</Border>"
                L"</Popup>"
                L"</Grid>"
                L"</ControlTemplate>"
                L"</ComboBox.Template>"
                L"<x:String>One</x:String><x:String>Two</x:String>"
                L"</ComboBox>");
            flatPartlessDd.Attach(flatPartlessComboBox);
            SetContent(ref new xaml_controls::StackPanel(), { emptyListComboBox, flatPartlessComboBox });
        });
        WaitForIdle();

        LOG_OUTPUT(L"A non-editable ComboBox without items opens and closes its drop-down.");
        emptyListDd.SetOpenAndWait(true);
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(emptyListComboBox->IsDropDownOpen);
            VERIFY_IS_TRUE(GetTemplatePopup(emptyListComboBox)->IsOpen);
            VERIFY_ARE_EQUAL(1, emptyListDd->openedCount);
            VERIFY_IS_NOT_NULL(GetOpenPopupPart(emptyListComboBox, L"PopupBorder"));
        });
        emptyListDd.SetOpenAndWait(false);
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(emptyListComboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(1, emptyListDd->openedCount);
            VERIFY_ARE_EQUAL(1, emptyListDd->closedCount);
            VERIFY_ARE_EQUAL(-1, emptyListComboBox->SelectedIndex);
        });

        LOG_OUTPUT(L"A zero-height ComboBox whose template has no Background part opens and closes its drop-down.");
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(0.0, flatPartlessComboBox->ActualHeight); });
        flatPartlessDd.SetOpenAndWait(true);
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(flatPartlessComboBox->IsDropDownOpen);
            VERIFY_IS_TRUE(GetTemplatePopup(flatPartlessComboBox)->IsOpen);
            VERIFY_ARE_EQUAL(1, flatPartlessDd->openedCount);
            VERIFY_ARE_EQUAL(0, flatPartlessDd->closedCount);
        });
        flatPartlessDd.SetOpenAndWait(false);
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(flatPartlessComboBox->IsDropDownOpen);
            VERIFY_IS_FALSE(GetTemplatePopup(flatPartlessComboBox)->IsOpen);
            VERIFY_ARE_EQUAL(1, flatPartlessDd->openedCount);
            VERIFY_ARE_EQUAL(1, flatPartlessDd->closedCount);
        });
    }

    void ComboBoxCoverageIntegrationTests::RetemplatedComboBoxKeepsSelectionAndUsesNewPopup()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        xaml_primitives::Popup^ firstPopup = nullptr;
        DropDownTracker dd;

        RunOnUIThread([&]()
        {
            comboBox = NewComboBox(200, { L"One", L"Two", L"Three" });
            comboBox->SelectedIndex = 1;
            dd.Attach(comboBox);
            SetContent(ref new xaml_controls::StackPanel(), { comboBox });
        });
        WaitForIdle();

        LOG_OUTPUT(L"Open and close once with the original template.");
        dd.SetOpenAndWait(true);
        RunOnUIThread([&]()
        {
            firstPopup = GetTemplatePopup(comboBox);
            VERIFY_IS_NOT_NULL(firstPopup);
            VERIFY_IS_TRUE(firstPopup != nullptr && firstPopup->IsOpen);
        });
        dd.SetOpenAndWait(false);

        LOG_OUTPUT(L"Remove the template and apply it again.");
        RunOnUIThread([&]()
        {
            auto originalTemplate = comboBox->Template;
            VERIFY_IS_NOT_NULL(originalTemplate);
            comboBox->Template = nullptr;
            comboBox->UpdateLayout();
            VERIFY_IS_NULL(GetTemplatePopup(comboBox));
            comboBox->Template = originalTemplate;
            comboBox->UpdateLayout();
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, comboBox->SelectedIndex);
            VerifyString(L"Two", comboBox->SelectionBoxItem, L"SelectionBoxItem");
            auto newPopup = GetTemplatePopup(comboBox);
            VERIFY_IS_NOT_NULL(newPopup);
            VERIFY_IS_FALSE(IsSameObject(firstPopup, newPopup));
            VERIFY_IS_FALSE(firstPopup->IsOpen);
        });

        LOG_OUTPUT(L"The re-templated ComboBox opens its new popup and closes once.");
        dd.SetOpenAndWait(true);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2, dd->openedCount);
            auto newPopup = GetTemplatePopup(comboBox);
            VERIFY_IS_TRUE(newPopup != nullptr && newPopup->IsOpen);
            VERIFY_IS_FALSE(firstPopup->IsOpen);
            VERIFY_IS_NOT_NULL(GetOpenPopupPart(comboBox, L"PopupBorder"));
        });
        dd.SetOpenAndWait(false);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2, dd->openedCount);
            VERIFY_ARE_EQUAL(2, dd->closedCount);
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_IS_FALSE(GetTemplatePopup(comboBox)->IsOpen);
            VERIFY_ARE_EQUAL(1, comboBox->SelectedIndex);
        });
    }

} } } } } }
