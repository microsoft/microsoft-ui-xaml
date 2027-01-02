// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "MenuFlyoutPresenterCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>
#include <FlyoutHelper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <KeyboardInjectionOverride.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace MenuFlyout {

    namespace
    {
        // A point of the 600x400 root that no menu of these tests covers.
        const wf::Point c_parkPoint = { 10.0f, 390.0f };

        xaml_controls::MenuFlyoutItem^ MakeItem(Platform::String^ text)
        {
            auto item = ref new xaml_controls::MenuFlyoutItem();
            item->Text = text;
            return item;
        }

        xaml_controls::MenuFlyoutSubItem^ MakeSubItem(Platform::String^ text, std::initializer_list<xaml_controls::MenuFlyoutItemBase^> items)
        {
            auto subItem = ref new xaml_controls::MenuFlyoutSubItem();
            subItem->Text = text;
            for (auto item : items)
            {
                subItem->Items->Append(item);
            }
            return subItem;
        }

        // Loads a top-left Button in a 600x400 root.
        xaml_controls::Button^ LoadTarget()
        {
            if (!TestServices::Utilities->IsOneCore && !TestServices::WindowHelper->IsFocusedWindow)
            {
                TestServices::WindowHelper->RestoreForegroundWindow();
                TestServices::WindowHelper->WaitForIdle();
            }

            xaml_controls::Button^ target = nullptr;
            RunOnUIThread([&]()
            {
                auto root = ref new xaml_controls::Grid();
                root->Width = 600;
                root->Height = 400;
                root->HorizontalAlignment = xaml::HorizontalAlignment::Left;
                root->VerticalAlignment = xaml::VerticalAlignment::Top;
                root->Background = ref new xaml_media::SolidColorBrush(mu::Colors::White);
                target = ref new xaml_controls::Button();
                target->Content = L"Target";
                target->Margin = xaml::Thickness{ 20, 10, 0, 0 };
                target->HorizontalAlignment = xaml::HorizontalAlignment::Left;
                target->VerticalAlignment = xaml::VerticalAlignment::Top;
                root->Children->Append(target);
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();
            return target;
        }

        void ParkMouse()
        {
            TestServices::InputHelper->MoveMouse(c_parkPoint);
            TestServices::WindowHelper->WaitForIdle();
        }

        // Moves the mouse onto the element and ticks past the sub menu open/close delay.
        void HoverAndWait(xaml::FrameworkElement^ element)
        {
            TestServices::InputHelper->MoveMouse(element);
            TestServices::WindowHelper->SynchronouslyTickUIThread(60);
            TestServices::WindowHelper->WaitForIdle();
        }

        // Must be called on the UI thread.
        unsigned int OpenPopupCount(xaml::UIElement^ element)
        {
            return xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(element->XamlRoot)->Size;
        }

        // Must be called on the UI thread.
        bool IsSubMenuOpen(xaml_controls::MenuFlyoutSubItem^ subItem)
        {
            auto owner = dynamic_cast<xaml_controls::ISubMenuOwner^>(subItem);
            return owner != nullptr && owner->IsSubMenuOpen;
        }

        // The current state of the control's CommonStates group. Must be called on the UI thread.
        Platform::String^ GetCommonState(xaml_controls::Control^ control)
        {
            if (xaml_media::VisualTreeHelper::GetChildrenCount(control) == 0)
            {
                return nullptr;
            }
            auto templateRoot = dynamic_cast<xaml::FrameworkElement^>(xaml_media::VisualTreeHelper::GetChild(control, 0));
            if (!templateRoot)
            {
                return nullptr;
            }
            auto groups = xaml::VisualStateManager::GetVisualStateGroups(templateRoot);
            for (unsigned int i = 0; i < groups->Size; ++i)
            {
                auto group = groups->GetAt(i);
                if (Platform::String::CompareOrdinal(group->Name, L"CommonStates") == 0)
                {
                    return group->CurrentState ? group->CurrentState->Name : L"";
                }
            }
            return nullptr;
        }

        bool IsState(Platform::String^ actual, const wchar_t* expected)
        {
            LOG_OUTPUT(L"CommonStates: '%s' (expected '%s')", actual ? actual->Data() : L"<null>", expected);
            return actual != nullptr && Platform::String::CompareOrdinal(actual, ref new Platform::String(expected)) == 0;
        }

        // The MenuFlyoutPresenter of the only open menu. Must be called on the UI thread.
        xaml_controls::MenuFlyoutPresenter^ FindMenuPresenter(xaml::UIElement^ element)
        {
            auto popups = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(element->XamlRoot);
            return popups->Size == 1 ? dynamic_cast<xaml_controls::MenuFlyoutPresenter^>(popups->GetAt(0)->Child) : nullptr;
        }

        bool IsDescendantOf(xaml::DependencyObject^ element, xaml::DependencyObject^ ancestor)
        {
            for (auto current = element; current != nullptr; current = xaml_media::VisualTreeHelper::GetParent(current))
            {
                if (ControlHelper::AreSameObject(current, ancestor))
                {
                    return true;
                }
            }
            return false;
        }

        HRESULT InvokeAndGetResult(std::function<void()> action)
        {
            try
            {
                action();
            }
            catch (Platform::Exception^ e)
            {
                return e->HResult;
            }
            return S_OK;
        }

        // GetIids must succeed with a non-empty set, and every IID it reports must be queryable (IInspectable contract).
        // No specific IID is required: the reported set is an implementation detail.
        bool ReportsOnlyQueryableIids(Platform::Object^ object)
        {
            auto inspectable = reinterpret_cast<IInspectable*>(object);
            ULONG count = 0;
            IID* iids = nullptr;
            if (FAILED(inspectable->GetIids(&count, &iids)))
            {
                return false;
            }
            auto freeIids = wil::scope_exit([iids]() { CoTaskMemFree(iids); });
            for (ULONG i = 0; i < count; ++i)
            {
                wrl::ComPtr<IUnknown> queried;
                if (FAILED(inspectable->QueryInterface(iids[i], reinterpret_cast<void**>(queried.GetAddressOf()))))
                {
                    return false;
                }
            }
            return count > 0;
        }

        // Hides the flyout on the UI thread if it is open and waits (bounded) for Closed. Never throws (used from scope_exit).
        void HideFlyoutNoThrow(xaml_controls::MenuFlyout^ menu)
        {
            try
            {
                auto closed = std::make_shared<Event>();
                bool wasOpen = false;
                wf::EventRegistrationToken token{};
                RunOnUIThread([&]()
                {
                    if (menu && menu->IsOpen)
                    {
                        wasOpen = true;
                        token = menu->Closed += ref new wf::EventHandler<Platform::Object^>([closed](Platform::Object^, Platform::Object^) { closed->Set(); });
                        menu->Hide();
                    }
                });
                if (wasOpen)
                {
                    closed->WaitForNoThrow(std::chrono::milliseconds(5000));
                    RunOnUIThread([&]() { menu->Closed -= token; });
                }
                TestServices::WindowHelper->WaitForIdle();
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: hiding the menu failed.");
            }
        }
    }

    bool MenuFlyoutPresenterCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool MenuFlyoutPresenterCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool MenuFlyoutPresenterCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void MenuFlyoutPresenterCoverageIntegrationTests::VerifyPresenterNameFromLateFlyoutNameAndInvalidItemsSource()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::MenuFlyout^ menu = nullptr;
        RunOnUIThread([&]()
        {
            menu = ref new xaml_controls::MenuFlyout();
            menu->Items->Append(MakeItem(L"A"));
            menu->Items->Append(MakeItem(L"B"));
        });
        auto target = LoadTarget();
        auto hideOnExit = wil::scope_exit([menu]() { HideFlyoutNoThrow(menu); });

        LOG_OUTPUT(L"Open once without a name: the presenter is created without a forwarded name.");
        FlyoutHelper::OpenFlyout(menu, target, FlyoutOpenMethod::Programmatic_ShowAt);
        xaml_controls::MenuFlyoutPresenter^ firstPresenter = nullptr;
        Platform::String^ unnamedPeerName = nullptr;
        RunOnUIThread([&]()
        {
            firstPresenter = FindMenuPresenter(target);
            if (firstPresenter)
            {
                unnamedPeerName = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(firstPresenter)->GetName();
            }
        });
        VERIFY_IS_NOT_NULL(firstPresenter);
        if (!firstPresenter)
        {
            return;
        }
        // An empty Platform::String is null.
        VERIFY_IS_TRUE(unnamedPeerName == nullptr || unnamedPeerName->IsEmpty());
        FlyoutHelper::HideFlyout(menu);

        LOG_OUTPUT(L"Name the MenuFlyout and reopen it: the presenter peer reports the flyout's current name.");
        RunOnUIThread([&]() { xaml_automation::AutomationProperties::SetName(menu, L"Late menu name"); });
        FlyoutHelper::OpenFlyout(menu, target, FlyoutOpenMethod::Programmatic_ShowAt);
        bool samePresenter = false;
        Platform::String^ presenterOwnName = nullptr;
        Platform::String^ namedPeerName = nullptr;
        Platform::String^ renamedPeerName = nullptr;
        RunOnUIThread([&]()
        {
            auto presenter = FindMenuPresenter(target);
            if (presenter)
            {
                samePresenter = ControlHelper::AreSameObject(presenter, firstPresenter);
                presenterOwnName = xaml_automation::AutomationProperties::GetName(presenter);
                auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(presenter);
                namedPeerName = peer->GetName();
                xaml_automation::AutomationProperties::SetName(menu, L"Renamed menu");
                renamedPeerName = peer->GetName();
            }
        });
        FlyoutHelper::HideFlyout(menu);

        VERIFY_IS_TRUE(samePresenter);
        VERIFY_IS_TRUE(presenterOwnName == nullptr || presenterOwnName->IsEmpty());
        VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"Late menu name", namedPeerName));
        VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"Renamed menu", renamedPeerName));

        LOG_OUTPUT(L"A standalone MenuFlyoutPresenter accepts an IVector<Object> ItemsSource as well as MenuFlyout.Items.");
        HRESULT objectVectorResult = E_FAIL;
        unsigned int objectVectorSize = 0;
        HRESULT validResult = E_FAIL;
        unsigned int validSize = 0;
        RunOnUIThread([&]()
        {
            auto objectPresenter = ref new xaml_controls::MenuFlyoutPresenter();
            auto objects = ref new Platform::Collections::Vector<Platform::Object^>();
            objects->Append(MakeItem(L"C"));
            objectVectorResult = InvokeAndGetResult([objectPresenter, objects]() { objectPresenter->ItemsSource = objects; });
            objectVectorSize = objectPresenter->Items->Size;

            auto accepting = ref new xaml_controls::MenuFlyoutPresenter();
            auto source = ref new xaml_controls::MenuFlyout();
            source->Items->Append(MakeItem(L"D"));
            source->Items->Append(ref new xaml_controls::MenuFlyoutSeparator());
            validResult = InvokeAndGetResult([accepting, source]() { accepting->ItemsSource = source->Items; });
            validSize = accepting->Items->Size;
        });
        LOG_OUTPUT(L"IVector<Object> ItemsSource HRESULT 0x%08x", objectVectorResult);
        VERIFY_ARE_EQUAL(S_OK, objectVectorResult);
        VERIFY_ARE_EQUAL(1u, objectVectorSize);
        VERIFY_ARE_EQUAL(S_OK, validResult);
        VERIFY_ARE_EQUAL(2u, validSize);
    }

    void MenuFlyoutPresenterCoverageIntegrationTests::VerifySubItemCloseSubMenuTreeAndDisabledState()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::MenuFlyout^ menu = nullptr;
        xaml_controls::MenuFlyoutItem^ first = nullptr;
        xaml_controls::MenuFlyoutItem^ last = nullptr;
        xaml_controls::MenuFlyoutItem^ y = nullptr;
        xaml_controls::MenuFlyoutSubItem^ subA = nullptr;
        xaml_controls::MenuFlyoutSubItem^ subB = nullptr;
        auto closedCount = std::make_shared<int>(0);
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Closed);
        RunOnUIThread([&]()
        {
            first = MakeItem(L"First");
            last = MakeItem(L"Last");
            y = MakeItem(L"Y");
            subB = MakeSubItem(L"Sub B", { MakeItem(L"Z") });
            subA = MakeSubItem(L"Sub A", { y, subB });
            menu = ref new xaml_controls::MenuFlyout();
            menu->Items->Append(first);
            menu->Items->Append(subA);
            menu->Items->Append(last);
            closedRegistration.Attach(menu, [closedCount]() { ++(*closedCount); });
        });
        auto target = LoadTarget();
        auto hideOnExit = wil::scope_exit([menu]() { HideFlyoutNoThrow(menu); });
        ParkMouse();
        FlyoutHelper::OpenFlyout(menu, target, FlyoutOpenMethod::Programmatic_ShowAt);

        unsigned int popups = 0;
        bool subAOpen = false;
        bool subBOpen = false;
        auto readState = [&]()
        {
            RunOnUIThread([&]()
            {
                popups = OpenPopupCount(target);
                subAOpen = IsSubMenuOpen(subA);
                subBOpen = IsSubMenuOpen(subB);
            });
            LOG_OUTPUT(L"Open popups=%u, Sub A open=%d, Sub B open=%d", popups, subAOpen, subBOpen);
        };

        HoverAndWait(subA);
        HoverAndWait(subB);
        readState();
        VERIFY_ARE_EQUAL(3u, popups);
        VERIFY_IS_TRUE(subAOpen && subBOpen);

        LOG_OUTPUT(L"CloseSubMenuTree on Sub B closes only Sub B's menu.");
        RunOnUIThread([&]() { dynamic_cast<xaml_controls::ISubMenuOwner^>(subB)->CloseSubMenuTree(); });
        TestServices::WindowHelper->WaitForIdle();
        readState();
        VERIFY_ARE_EQUAL(2u, popups);
        VERIFY_IS_TRUE(subAOpen);
        VERIFY_IS_FALSE(subBOpen);

        HoverAndWait(y);
        HoverAndWait(subB);
        readState();
        VERIFY_ARE_EQUAL(3u, popups);

        LOG_OUTPUT(L"CloseSubMenuTree on Sub A closes both sub menus but not the MenuFlyout.");
        RunOnUIThread([&]() { dynamic_cast<xaml_controls::ISubMenuOwner^>(subA)->CloseSubMenuTree(); });
        TestServices::WindowHelper->WaitForIdle();
        readState();
        VERIFY_ARE_EQUAL(1u, popups);
        VERIFY_IS_FALSE(subAOpen);
        VERIFY_IS_FALSE(subBOpen);
        ParkMouse();

        LOG_OUTPUT(L"Disabling Sub A shows the Disabled state; keyboard navigation skips it.");
        Platform::String^ enabledState = nullptr;
        RunOnUIThread([&]()
        {
            enabledState = GetCommonState(subA);
            subA->IsEnabled = false;
        });
        TestServices::WindowHelper->WaitForIdle();
        Platform::String^ disabledState = nullptr;
        bool firstFocused = false;
        RunOnUIThread([&]()
        {
            disabledState = GetCommonState(subA);
            firstFocused = first->Focus(xaml::FocusState::Keyboard) &&
                ControlHelper::AreSameObject(xaml_input::FocusManager::GetFocusedElement(target->XamlRoot), first);
        });
        // Down must start from First, the item just above the disabled Sub A.
        VERIFY_IS_TRUE(firstFocused);
        TestServices::WindowHelper->WaitForIdle();
        TestServices::KeyboardHelper->Down();
        TestServices::WindowHelper->WaitForIdle();
        bool lastFocused = false;
        RunOnUIThread([&]()
        {
            lastFocused = ControlHelper::AreSameObject(xaml_input::FocusManager::GetFocusedElement(target->XamlRoot), last);
            subA->IsEnabled = true;
        });
        TestServices::WindowHelper->WaitForIdle();
        Platform::String^ reenabledState = nullptr;
        bool menuOpen = false;
        RunOnUIThread([&]()
        {
            reenabledState = GetCommonState(subA);
            menuOpen = menu->IsOpen;
        });

        VERIFY_IS_TRUE(IsState(enabledState, L"Normal"));
        VERIFY_IS_TRUE(IsState(disabledState, L"Disabled"));
        VERIFY_IS_TRUE(lastFocused);
        VERIFY_IS_TRUE(IsState(reenabledState, L"Normal"));
        VERIFY_IS_TRUE(menuOpen);
        VERIFY_ARE_EQUAL(0, *closedCount);
    }

    void MenuFlyoutPresenterCoverageIntegrationTests::VerifyHoverBackFromNestedSubMenuClosesChain()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::MenuFlyout^ menu = nullptr;
        xaml_controls::MenuFlyoutItem^ x = nullptr;
        xaml_controls::MenuFlyoutItem^ y = nullptr;
        xaml_controls::MenuFlyoutItem^ z = nullptr;
        xaml_controls::MenuFlyoutSubItem^ subA = nullptr;
        xaml_controls::MenuFlyoutSubItem^ subB = nullptr;
        auto closedCount = std::make_shared<int>(0);
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Closed);
        RunOnUIThread([&]()
        {
            x = MakeItem(L"X");
            y = MakeItem(L"Y");
            z = MakeItem(L"Z");
            subB = MakeSubItem(L"Sub B", { z, MakeItem(L"Z2") });
            subA = MakeSubItem(L"Sub A", { subB, y });
            menu = ref new xaml_controls::MenuFlyout();
            menu->Items->Append(subA);
            menu->Items->Append(x);
            closedRegistration.Attach(menu, [closedCount]() { ++(*closedCount); });
        });
        auto target = LoadTarget();
        auto hideOnExit = wil::scope_exit([menu]() { HideFlyoutNoThrow(menu); });
        ParkMouse();
        FlyoutHelper::OpenFlyout(menu, target, FlyoutOpenMethod::Programmatic_ShowAt);

        unsigned int popups = 0;
        bool subAOpen = false;
        bool subBOpen = false;
        auto readState = [&]()
        {
            RunOnUIThread([&]()
            {
                popups = OpenPopupCount(target);
                subAOpen = IsSubMenuOpen(subA);
                subBOpen = IsSubMenuOpen(subB);
            });
            LOG_OUTPUT(L"Open popups=%u, Sub A open=%d, Sub B open=%d", popups, subAOpen, subBOpen);
        };

        HoverAndWait(subA);
        HoverAndWait(subB);
        readState();
        VERIFY_ARE_EQUAL(3u, popups);

        LOG_OUTPUT(L"Hovering Y next to Sub B closes Sub B's menu after the delay; Sub A's menu stays open.");
        HoverAndWait(y);
        readState();
        VERIFY_ARE_EQUAL(2u, popups);
        VERIFY_IS_TRUE(subAOpen);
        VERIFY_IS_FALSE(subBOpen);

        LOG_OUTPUT(L"Coming back to Y from Sub B's menu re-enters Sub A's menu, which cancels Sub B's pending close.");
        // Designed behavior covered here (MenuFlyoutPresenter::CancelCloseMenuFlyoutSubItem): when the pointer re-enters a
        // presenter, the presenter cancels the delayed close of its open sub menu. Y's own OnPointerEntered schedules that
        // delayed close first, so Sub B staying open is the observable of the cancellation, not an incidental ordering.
        HoverAndWait(subB);
        HoverAndWait(z);
        readState();
        VERIFY_ARE_EQUAL(3u, popups);
        HoverAndWait(y);
        TestServices::WindowHelper->SynchronouslyTickUIThread(30);
        readState();
        VERIFY_ARE_EQUAL(3u, popups);
        VERIFY_IS_TRUE(subAOpen && subBOpen);

        LOG_OUTPUT(L"Hovering X in the main menu closes the whole sub menu chain.");
        HoverAndWait(x);
        readState();
        bool menuOpen = false;
        RunOnUIThread([&]() { menuOpen = menu->IsOpen; });
        VERIFY_ARE_EQUAL(1u, popups);
        VERIFY_IS_FALSE(subAOpen);
        VERIFY_IS_FALSE(subBOpen);
        VERIFY_IS_TRUE(menuOpen);
        VERIFY_ARE_EQUAL(0, *closedCount);
    }

    void MenuFlyoutPresenterCoverageIntegrationTests::VerifyItemsSetAtRemoveAtEndAndInspectableIteration()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::MenuFlyout^ menu = nullptr;
        std::vector<xaml_controls::MenuFlyoutItem^> items;
        xaml_controls::MenuFlyoutItem^ j = nullptr;
        xaml_controls::MenuFlyoutItem^ k = nullptr;
        xaml_controls::MenuFlyoutItem^ s1 = nullptr;
        xaml_controls::MenuFlyoutSubItem^ subS = nullptr;
        RunOnUIThread([&]()
        {
            for (auto text : { L"I0", L"I1", L"I2", L"I3" })
            {
                items.push_back(MakeItem(ref new Platform::String(text)));
            }
            j = MakeItem(L"J");
            k = MakeItem(L"K");
            s1 = MakeItem(L"S1");
            subS = MakeSubItem(L"Sub S", { MakeItem(L"S0"), s1, MakeItem(L"S2") });
            menu = ref new xaml_controls::MenuFlyout();
            menu->Items->Append(items[0]);
            menu->Items->Append(items[1]);
            menu->Items->Append(items[2]);
            menu->Items->Append(subS);
            menu->Items->Append(items[3]);
        });
        auto target = LoadTarget();
        auto hideOnExit = wil::scope_exit([menu]() { HideFlyoutNoThrow(menu); });
        ParkMouse();

        FlyoutHelper::OpenFlyout(menu, target, FlyoutOpenMethod::Programmatic_ShowAt);

        LOG_OUTPUT(L"SetAt and RemoveAtEnd on both collections.");
        bool menuItemsUpdated = false;
        bool subItemsUpdated = false;
        bool i1ShownBefore = false;
        bool i3ShownBefore = false;
        RunOnUIThread([&]()
        {
            auto presenter = FindMenuPresenter(target);
            i1ShownBefore = presenter != nullptr && IsDescendantOf(items[1], presenter);
            i3ShownBefore = presenter != nullptr && IsDescendantOf(items[3], presenter);
            menu->Items->SetAt(1, j);
            menu->Items->RemoveAtEnd();
            subS->Items->SetAt(0, k);
            subS->Items->RemoveAtEnd();
            menuItemsUpdated = menu->Items->Size == 4 &&
                ControlHelper::AreSameObject(menu->Items->GetAt(0), items[0]) &&
                ControlHelper::AreSameObject(menu->Items->GetAt(1), j) &&
                ControlHelper::AreSameObject(menu->Items->GetAt(2), items[2]) &&
                ControlHelper::AreSameObject(menu->Items->GetAt(3), subS);
            subItemsUpdated = subS->Items->Size == 2 &&
                ControlHelper::AreSameObject(subS->Items->GetAt(0), k) &&
                ControlHelper::AreSameObject(subS->Items->GetAt(1), s1);
        });
        // Positive control: the replaced and the removed items were shown before the changes.
        VERIFY_IS_TRUE(i1ShownBefore);
        VERIFY_IS_TRUE(i3ShownBefore);
        VERIFY_IS_TRUE(menuItemsUpdated);
        VERIFY_IS_TRUE(subItemsUpdated);
        TestServices::WindowHelper->WaitForIdle();

        bool jShown = false;
        bool i1Removed = false;
        bool i3Removed = false;
        RunOnUIThread([&]()
        {
            auto presenter = FindMenuPresenter(target);
            jShown = presenter != nullptr && IsDescendantOf(j, presenter);
            i1Removed = xaml_media::VisualTreeHelper::GetParent(items[1]) == nullptr;
            i3Removed = xaml_media::VisualTreeHelper::GetParent(items[3]) == nullptr;
        });
        VERIFY_IS_TRUE(jShown);
        VERIFY_IS_TRUE(i1Removed);
        VERIFY_IS_TRUE(i3Removed);

        LOG_OUTPUT(L"Items and its iterator also work as IIterable<Object>/IIterator<Object>.");
        std::vector<Platform::Object^> iterated;
        bool collectionIids = false;
        bool iteratorIids = false;
        RunOnUIThread([&]()
        {
            auto asObjects = dynamic_cast<wfc::IIterable<Platform::Object^>^>(menu->Items);
            auto typedIterator = menu->Items->First();
            auto iterator = dynamic_cast<wfc::IIterator<Platform::Object^>^>(typedIterator);
            if (asObjects && iterator)
            {
                for (; iterator->HasCurrent; iterator->MoveNext())
                {
                    iterated.push_back(iterator->Current);
                }
                collectionIids = ReportsOnlyQueryableIids(menu->Items);
                iteratorIids = ReportsOnlyQueryableIids(typedIterator);
            }
        });
        VERIFY_ARE_EQUAL(4u, static_cast<unsigned int>(iterated.size()));
        if (iterated.size() == 4)
        {
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(iterated[0], items[0]));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(iterated[1], j));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(iterated[2], items[2]));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(iterated[3], subS));
        }
        VERIFY_IS_TRUE(collectionIids);
        VERIFY_IS_TRUE(iteratorIids);

        LOG_OUTPUT(L"Markup can add MenuFlyoutItemBase children to MenuFlyout.Items but not other elements.");
        HRESULT validMarkup = E_FAIL;
        HRESULT invalidMarkup = S_OK;
        RunOnUIThread([&]()
        {
            DisableErrorReportingScopeGuard disableErrorReporting;
            validMarkup = InvokeAndGetResult([]()
            {
                auto loaded = safe_cast<xaml_controls::MenuFlyout^>(xaml_markup::XamlReader::Load(L"<MenuFlyout xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><MenuFlyoutItem/><MenuFlyoutSeparator/></MenuFlyout>"));
                if (loaded->Items->Size != 2)
                {
                    throw ref new Platform::FailureException();
                }
            });
            invalidMarkup = InvokeAndGetResult([]()
            {
                xaml_markup::XamlReader::Load(L"<MenuFlyout xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><MenuFlyoutItem/><Button/></MenuFlyout>");
            });
        });
        VERIFY_ARE_EQUAL(S_OK, validMarkup);
        VERIFY_IS_TRUE(FAILED(invalidMarkup));
    }

    void MenuFlyoutPresenterCoverageIntegrationTests::VerifyArrowKeysOnFocusedPresenterAndCanceledItemPress()
    {
        TestCleanupWrapper cleanup;

        auto clicks = std::make_shared<int>(0);
        xaml_controls::MenuFlyout^ disabledMenu = nullptr;
        xaml_controls::MenuFlyout^ menu = nullptr;
        xaml_controls::MenuFlyoutItem^ first = nullptr;
        xaml_controls::MenuFlyoutItem^ second = nullptr;
        RunOnUIThread([&]()
        {
            auto disabled = MakeItem(L"Disabled");
            disabled->IsEnabled = false;
            disabledMenu = ref new xaml_controls::MenuFlyout();
            disabledMenu->Items->Append(disabled);
            disabledMenu->Items->Append(ref new xaml_controls::MenuFlyoutSeparator());

            first = MakeItem(L"First");
            second = MakeItem(L"Second");
            auto countClick = ref new xaml::RoutedEventHandler([clicks](Platform::Object^, xaml::RoutedEventArgs^) { ++(*clicks); });
            first->Click += countClick;
            second->Click += countClick;
            menu = ref new xaml_controls::MenuFlyout();
            menu->Items->Append(first);
            menu->Items->Append(second);
        });
        auto target = LoadTarget();
        auto hideDisabledOnExit = wil::scope_exit([disabledMenu]() { HideFlyoutNoThrow(disabledMenu); });
        auto hideOnExit = wil::scope_exit([menu]() { HideFlyoutNoThrow(menu); });
        ParkMouse();

        LOG_OUTPUT(L"Up and Down on the focused presenter of a menu without enabled items are handled by the presenter.");
        FlyoutHelper::OpenFlyout(disabledMenu, target, FlyoutOpenMethod::Programmatic_ShowAt);
        bool presenterFocused = false;
        RunOnUIThread([&]()
        {
            auto presenter = FindMenuPresenter(target);
            if (presenter)
            {
                presenter->Focus(xaml::FocusState::Keyboard);
                presenterFocused = ControlHelper::AreSameObject(xaml_input::FocusManager::GetFocusedElement(target->XamlRoot), presenter);
            }
        });
        VERIFY_IS_TRUE(presenterFocused);

        TestServices::KeyboardHelper->Up();
        TestServices::WindowHelper->WaitForIdle();
        TestServices::KeyboardHelper->Down();
        TestServices::WindowHelper->WaitForIdle();

        bool disabledMenuOpen = false;
        bool presenterStillFocused = false;
        RunOnUIThread([&]()
        {
            disabledMenuOpen = disabledMenu->IsOpen;
            auto presenter = FindMenuPresenter(target);
            presenterStillFocused = presenter != nullptr &&
                ControlHelper::AreSameObject(xaml_input::FocusManager::GetFocusedElement(target->XamlRoot), presenter);
        });
        VERIFY_IS_TRUE(disabledMenuOpen);
        VERIFY_IS_TRUE(presenterStillFocused);
        FlyoutHelper::HideFlyout(disabledMenu);

        LOG_OUTPUT(L"Down while Space is held on an item cancels its press: focus moves on and releasing Space invokes nothing.");
        FlyoutHelper::OpenFlyout(menu, target, FlyoutOpenMethod::Programmatic_ShowAt);
        bool firstFocused = false;
        RunOnUIThread([&]()
        {
            firstFocused = first->Focus(xaml::FocusState::Keyboard) &&
                ControlHelper::AreSameObject(xaml_input::FocusManager::GetFocusedElement(target->XamlRoot), first);
        });
        VERIFY_IS_TRUE(firstFocused);
        TestServices::WindowHelper->WaitForIdle();

        // Releases Space and Down without another wait if the sequence throws before their key-ups, so later input tests
        // are not affected. Declared after the hide guards so the keys are released first.
        bool keysMayBeHeld = true;
        auto releaseKeysOnExit = wil::scope_exit([&keysMayBeHeld]()
        {
            if (keysMayBeHeld)
            {
                ReleaseKeysNoThrow({ L"down", L"space" });
            }
        });
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_space#$d$_down#$u$_down#$u$_space");
        keysMayBeHeld = false;
        TestServices::WindowHelper->WaitForIdle();

        bool secondFocused = false;
        bool menuOpen = false;
        int clicksAfterCanceledPress = -1;
        RunOnUIThread([&]()
        {
            secondFocused = ControlHelper::AreSameObject(xaml_input::FocusManager::GetFocusedElement(target->XamlRoot), second);
            menuOpen = menu->IsOpen;
            clicksAfterCanceledPress = *clicks;
        });
        LOG_OUTPUT(L"Second focused=%d, menu open=%d, clicks=%d", secondFocused, menuOpen, clicksAfterCanceledPress);
        VERIFY_IS_TRUE(secondFocused);
        VERIFY_IS_TRUE(menuOpen);
        VERIFY_ARE_EQUAL(0, clicksAfterCanceledPress);
    }

} } } } } }
