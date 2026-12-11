// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <UIAWrapperNavigationIntegrationTests.h>
#include <TestCleanupWrapper.h>
#include <UIAutomationHelper.h>
#include <UiaCoverageTestHelpers.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Automation::UiaCoverage;
using namespace test_infra;

#pragma warning(push)
#pragma warning(disable: 4100) // Unreferenced parameters are legal for formal interface implementations.

namespace WrapperNavigationMocks
{
    enum class NonPeerMode
    {
        ElementFromPoint,
        FocusedElement,
        Parent,
    };

    // Peer that answers one query with an object that is neither an automation peer nor a UIA provider.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class NonPeerResultPeer sealed : public xaml_automation_peers::FrameworkElementAutomationPeer
    {
    internal:
        NonPeerResultPeer(xaml::FrameworkElement^ owner, NonPeerMode mode) : xaml_automation_peers::FrameworkElementAutomationPeer(owner), m_mode(mode) {}

    protected:
        Platform::Object^ GetElementFromPointCore(::Windows::Foundation::Point pointInWindowCoordinates) override
        {
            if (m_mode == NonPeerMode::ElementFromPoint)
            {
                return L"not a peer";
            }
            return __super::GetElementFromPointCore(pointInWindowCoordinates);
        }

        Platform::Object^ GetFocusedElementCore() override
        {
            if (m_mode == NonPeerMode::FocusedElement)
            {
                return L"not a peer";
            }
            return __super::GetFocusedElementCore();
        }

        Platform::Object^ NavigateCore(xaml_automation_peers::AutomationNavigationDirection direction) override
        {
            if (m_mode == NonPeerMode::Parent && direction == xaml_automation_peers::AutomationNavigationDirection::Parent)
            {
                return L"not a peer";
            }
            return __super::NavigateCore(direction);
        }

    private:
        NonPeerMode m_mode;
    };

    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class NonPeerResultHost sealed : public xaml_controls::Button
    {
    internal:
        NonPeerResultHost(NonPeerMode mode) : m_mode(mode) {}

    protected:
        xaml_automation_peers::AutomationPeer^ OnCreateAutomationPeer() override
        {
            return ref new NonPeerResultPeer(this, m_mode);
        }

    private:
        NonPeerMode m_mode;
    };
}

#pragma warning(pop)

namespace
{
    // Builds a Button without content so that hit testing lands on the Button itself, not on a content TextBlock.
    template <typename T>
    T SizedButton(T button, const wchar_t* automationId)
    {
        button->Width = 120;
        button->Height = 40;
        button->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Gray);
        xaml_automation::AutomationProperties::SetAutomationId(button, ref new Platform::String(automationId));
        return button;
    }

    // Returns the UIA element at the center of the given element, or null (with the HRESULT logged) when the call fails.
    wrl::ComPtr<IUIAutomationElement> ElementAtCenter(IUIAutomation* automation, IUIAutomationElement* element, HRESULT* result)
    {
        RECT bounds = {};
        VERIFY_SUCCEEDED(element->get_CurrentBoundingRectangle(&bounds));
        POINT center = { (bounds.left + bounds.right) / 2, (bounds.top + bounds.bottom) / 2 };
        LOG_OUTPUT(L"Hit testing at (%d, %d).", static_cast<int>(center.x), static_cast<int>(center.y));
        wrl::ComPtr<IUIAutomationElement> hit;
        *result = automation->ElementFromPoint(center, &hit);
        return hit;
    }

    bool IsWindowLevelElement(IUIAutomationElement* element)
    {
        CONTROLTYPEID controlType = 0;
        VERIFY_SUCCEEDED(element->get_CurrentControlType(&controlType));
        return GetCurrentAutomationId(element).empty() && (controlType == UIA_PaneControlTypeId || controlType == UIA_WindowControlTypeId);
    }

    // The UIA property XAML registers for PreventKeyboardDisplayOnProgrammaticFocus. Registering the same GUID with the
    // same name and type returns the property id that XAML uses.
    const GUID c_preventKeyboardDisplayPropertyGuid = { 0x0d48814c, 0x1e01, 0x49b1, { 0x91, 0xe8, 0x61, 0xab, 0x2f, 0x24, 0x9f, 0x4f } };
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace Provider {

    bool UIAWrapperNavigationIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool UIAWrapperNavigationIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool UIAWrapperNavigationIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void UIAWrapperNavigationIntegrationTests::VerifyLastChildNavigationThroughUia()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            auto list = ref new xaml_controls::ListView();
            xaml_automation::AutomationProperties::SetAutomationId(list, L"NavigationList");
            for (auto name : { L"Item1", L"Item2", L"Item3" })
            {
                auto item = ref new xaml_controls::ListViewItem();
                item->Content = ref new Platform::String(name);
                xaml_automation::AutomationProperties::SetName(item, ref new Platform::String(name));
                list->Items->Append(item);
            }
            panel->Children->Append(list);

            auto leaf = ref new xaml_controls::Button();
            leaf->Width = 40;
            leaf->Height = 20;
            xaml_automation::AutomationProperties::SetAutomationId(leaf, L"LeafButton");
            panel->Children->Append(leaf);

            auto textBox = ref new xaml_controls::TextBox();
            textBox->Text = L"Text content";
            xaml_automation::AutomationProperties::SetAutomationId(textBox, L"NavigationTextBox");
            panel->Children->Append(textBox);

            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto automation = CreateUiaClient();
            auto host = GetHostElement(automation.Get());
            wrl::ComPtr<IUIAutomationTreeWalker> walker;
            VERIFY_SUCCEEDED(automation->get_RawViewWalker(&walker));

            LOG_OUTPUT(L"The last child of the list is its last item, and its first child is its first item.");
            auto list = FindByAutomationId(automation.Get(), host.Get(), L"NavigationList");
            VERIFY_IS_NOT_NULL(list.Get());
            if (list)
            {
                wrl::ComPtr<IUIAutomationElement> last;
                VERIFY_SUCCEEDED(walker->GetLastChildElement(list.Get(), &last));
                VerifyTextEquals(L"Item3", GetCurrentName(last.Get()));
                wrl::ComPtr<IUIAutomationElement> first;
                VERIFY_SUCCEEDED(walker->GetFirstChildElement(list.Get(), &first));
                VerifyTextEquals(L"Item1", GetCurrentName(first.Get()));
                if (last)
                {
                    wrl::ComPtr<IUIAutomationElement> afterLast;
                    VERIFY_SUCCEEDED(walker->GetNextSiblingElement(last.Get(), &afterLast));
                    VERIFY_IS_NULL(afterLast.Get());
                }
            }

            LOG_OUTPUT(L"An element without children has no last child.");
            auto leaf = FindByAutomationId(automation.Get(), host.Get(), L"LeafButton");
            VERIFY_IS_NOT_NULL(leaf.Get());
            if (leaf)
            {
                wrl::ComPtr<IUIAutomationElement> leafLast;
                VERIFY_SUCCEEDED(walker->GetLastChildElement(leaf.Get(), &leafLast));
                VERIFY_IS_NULL(leafLast.Get());
            }

            LOG_OUTPUT(L"A TextBox, whose text is provided by a windowless control, has a last child with no next sibling.");
            auto textBox = FindByAutomationId(automation.Get(), host.Get(), L"NavigationTextBox");
            VERIFY_IS_NOT_NULL(textBox.Get());
            if (textBox)
            {
                wrl::ComPtr<IUIAutomationElement> textLast;
                VERIFY_SUCCEEDED(walker->GetLastChildElement(textBox.Get(), &textLast));
                VERIFY_IS_NOT_NULL(textLast.Get());
                if (textLast)
                {
                    wrl::ComPtr<IUIAutomationElement> afterTextLast;
                    VERIFY_SUCCEEDED(walker->GetNextSiblingElement(textLast.Get(), &afterTextLast));
                    VERIFY_IS_NULL(afterTextLast.Get());
                    wrl::ComPtr<IUIAutomationElement> textLastParent;
                    VERIFY_SUCCEEDED(walker->GetParentElement(textLast.Get(), &textLastParent));
                    VERIFY_IS_TRUE(AreSameElement(automation.Get(), textLastParent.Get(), textBox.Get()));
                }
            }
        });
    }

    void UIAWrapperNavigationIntegrationTests::VerifyTextBoxChildrenWalkBackToFirstChild()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            auto textBox = ref new xaml_controls::TextBox();
            textBox->Header = L"Header text";
            textBox->Text = L"Body text";
            xaml_automation::AutomationProperties::SetAutomationId(textBox, L"HeaderTextBox");
            TestServices::WindowHelper->WindowContent = textBox;
        });
        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto automation = CreateUiaClient();
            auto host = GetHostElement(automation.Get());
            wrl::ComPtr<IUIAutomationTreeWalker> walker;
            VERIFY_SUCCEEDED(automation->get_RawViewWalker(&walker));
            auto textBox = FindByAutomationId(automation.Get(), host.Get(), L"HeaderTextBox");
            VERIFY_IS_NOT_NULL(textBox.Get());
            if (!textBox)
            {
                return;
            }

            wrl::ComPtr<IUIAutomationElement> first;
            wrl::ComPtr<IUIAutomationElement> last;
            VERIFY_SUCCEEDED(walker->GetFirstChildElement(textBox.Get(), &first));
            VERIFY_SUCCEEDED(walker->GetLastChildElement(textBox.Get(), &last));
            VERIFY_IS_NOT_NULL(first.Get());
            VERIFY_IS_NOT_NULL(last.Get());
            if (!first || !last)
            {
                return;
            }

            // Walk backwards from the last child. The walk must stay among the TextBox's children and end at the
            // first child (the windowless text content), however many XAML children come after it.
            auto current = last;
            int steps = 0;
            for (; steps < 20; ++steps)
            {
                wrl::ComPtr<IUIAutomationElement> parent;
                VERIFY_SUCCEEDED(walker->GetParentElement(current.Get(), &parent));
                VERIFY_IS_TRUE(AreSameElement(automation.Get(), parent.Get(), textBox.Get()));

                wrl::ComPtr<IUIAutomationElement> previous;
                VERIFY_SUCCEEDED(walker->GetPreviousSiblingElement(current.Get(), &previous));
                if (!previous)
                {
                    break;
                }
                LOG_OUTPUT(L"Previous sibling: \"%s\".", GetCurrentName(previous.Get()).c_str());
                current = previous;
            }
            LOG_OUTPUT(L"Walked back %d sibling(s).", steps);
            VERIFY_IS_LESS_THAN(steps, 20);
            VERIFY_IS_TRUE(AreSameElement(automation.Get(), current.Get(), first.Get()));
        });
    }

    void UIAWrapperNavigationIntegrationTests::VerifyPreventKeyboardDisplayCustomPropertyThroughUia()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            auto preventing = ref new xaml_controls::TextBox();
            preventing->PreventKeyboardDisplayOnProgrammaticFocus = true;
            xaml_automation::AutomationProperties::SetAutomationId(preventing, L"PreventingTextBox");
            auto allowing = ref new xaml_controls::TextBox();
            allowing->PreventKeyboardDisplayOnProgrammaticFocus = false;
            xaml_automation::AutomationProperties::SetAutomationId(allowing, L"AllowingTextBox");
            auto button = ref new xaml_controls::Button();
            button->Content = L"Not a text box";
            xaml_automation::AutomationProperties::SetAutomationId(button, L"PlainButton");
            panel->Children->Append(preventing);
            panel->Children->Append(allowing);
            panel->Children->Append(button);
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto automation = CreateUiaClient();
            auto host = GetHostElement(automation.Get());

            wrl::ComPtr<IUIAutomationRegistrar> registrar;
            VERIFY_SUCCEEDED(::CoCreateInstance(CLSID_CUIAutomationRegistrar, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&registrar)));
            if (!registrar)
            {
                return;
            }
            UIAutomationPropertyInfo info = { c_preventKeyboardDisplayPropertyGuid, L"DisableKeyboardDisplayOnProgrammaticFocus ", UIAutomationType_Bool };
            PROPERTYID propertyId = 0;
            VERIFY_SUCCEEDED(registrar->RegisterProperty(&info, &propertyId));
            LOG_OUTPUT(L"PreventKeyboardDisplayOnProgrammaticFocus is UIA property %d.", static_cast<int>(propertyId));
            VERIFY_ARE_NOT_EQUAL(0, static_cast<int>(propertyId));

            struct Expectation
            {
                const wchar_t* automationId;
                bool expected;
            };
            const Expectation expectations[] =
            {
                { L"PreventingTextBox", true },
                { L"AllowingTextBox", false },
                { L"PlainButton", false },
            };
            for (const auto& expectation : expectations)
            {
                auto element = FindByAutomationId(automation.Get(), host.Get(), expectation.automationId);
                VERIFY_IS_NOT_NULL(element.Get());
                if (!element)
                {
                    continue;
                }
                VARIANT value;
                ::VariantInit(&value);
                VERIFY_SUCCEEDED(element->GetCurrentPropertyValue(propertyId, &value));
                LOG_OUTPUT(L"%s: variant type %d, value %d.", expectation.automationId, static_cast<int>(value.vt), value.vt == VT_BOOL ? (value.boolVal == VARIANT_TRUE ? 1 : 0) : -1);
                VERIFY_ARE_EQUAL(static_cast<int>(VT_BOOL), static_cast<int>(value.vt));
                VERIFY_ARE_EQUAL(expectation.expected, value.boolVal == VARIANT_TRUE);
                ::VariantClear(&value);
            }
        });
    }

    void UIAWrapperNavigationIntegrationTests::VerifyNonPeerResultsOfPointFocusAndParentQueries()
    {
        TestCleanupWrapper cleanup;
        using WrapperNavigationMocks::NonPeerMode;
        WrapperNavigationMocks::NonPeerResultHost^ parentHostButton = nullptr;
        WrapperNavigationMocks::NonPeerResultHost^ focusHost = nullptr;
        auto release = wil::scope_exit([&]()
        {
            RunOnUIThread([&]()
            {
                parentHostButton = nullptr;
                focusHost = nullptr;
            });
        });

        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            panel->Children->Append(SizedButton(ref new WrapperNavigationMocks::NonPeerResultHost(NonPeerMode::ElementFromPoint), L"PointHost"));
            parentHostButton = SizedButton(ref new WrapperNavigationMocks::NonPeerResultHost(NonPeerMode::Parent), L"ParentHost");
            panel->Children->Append(parentHostButton);
            focusHost = SizedButton(ref new WrapperNavigationMocks::NonPeerResultHost(NonPeerMode::FocusedElement), L"FocusHost");
            panel->Children->Append(focusHost);
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto automation = CreateUiaClient();
            auto host = GetHostElement(automation.Get());

            LOG_OUTPUT(L"A hit-tested peer that returns a non-provider object: the hit test fails instead of reporting an element.");
            auto pointHost = FindByAutomationId(automation.Get(), host.Get(), L"PointHost");
            VERIFY_IS_NOT_NULL(pointHost.Get());
            if (pointHost)
            {
                HRESULT hitResult = S_OK;
                auto hit = ElementAtCenter(automation.Get(), pointHost.Get(), &hitResult);
                LOG_OUTPUT(L"ElementFromPoint returned 0x%08x, element \"%s\".", static_cast<unsigned int>(hitResult), hit ? GetCurrentAutomationId(hit.Get()).c_str() : L"<null>");
                // XAML's window provider queries the returned object for IRawElementProviderFragment and fails, and the
                // failure reaches the client.
                VERIFY_IS_TRUE(FAILED(hitResult));
                VERIFY_IS_NULL(hit.Get());
            }

            LOG_OUTPUT(L"A hit-tested peer whose parent is a non-peer object is still returned for its own bounds.");
            auto parentHost = FindByAutomationId(automation.Get(), host.Get(), L"ParentHost");
            VERIFY_IS_NOT_NULL(parentHost.Get());
            if (parentHost)
            {
                HRESULT hitResult = S_OK;
                auto hit = ElementAtCenter(automation.Get(), parentHost.Get(), &hitResult);
                LOG_OUTPUT(L"ElementFromPoint returned 0x%08x, element \"%s\".", static_cast<unsigned int>(hitResult), hit ? GetCurrentAutomationId(hit.Get()).c_str() : L"<null>");
                VERIFY_SUCCEEDED(hitResult);
                VERIFY_IS_NOT_NULL(hit.Get());
                if (hit)
                {
                    VerifyTextEquals(L"ParentHost", GetCurrentAutomationId(hit.Get()));
                }
            }

            wrl::ComPtr<IUIAutomationTreeWalker> walker;
            VERIFY_SUCCEEDED(automation->get_RawViewWalker(&walker));
            if (!walker || !pointHost || !parentHost)
            {
                return;
            }

            LOG_OUTPUT(L"Control: a sibling whose peer navigates normally has a parent.");
            wrl::ComPtr<IUIAutomationElement> normalParent;
            VERIFY_SUCCEEDED(walker->GetParentElement(pointHost.Get(), &normalParent));
            VERIFY_IS_NOT_NULL(normalParent.Get());

            LOG_OUTPUT(L"A peer whose parent is a non-peer object: no XAML element is reported as its parent.");
            wrl::ComPtr<IUIAutomationElement> parent;
            const HRESULT parentResult = walker->GetParentElement(parentHost.Get(), &parent);
            LOG_OUTPUT(L"GetParentElement returned 0x%08x, element \"%s\".", static_cast<unsigned int>(parentResult), parent ? GetCurrentAutomationId(parent.Get()).c_str() : L"<null>");
            // XAML rejects the returned object because it is not a UIA fragment (the UIA wrapper queries it for
            // IRawElementProviderFragment and fails), and UIA reports that the element has no parent. Neither the object
            // nor another element is reported as the parent.
            VERIFY_SUCCEEDED(parentResult);
            VERIFY_IS_NULL(parent.Get());
        });

        LOG_OUTPUT(L"Control: a focused peer that reports focus normally is the UIA focused element.");
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(parentHostButton->Focus(xaml::FocusState::Keyboard));
        });
        TestServices::WindowHelper->WaitForIdle();
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto automation = CreateUiaClient();
            wrl::ComPtr<IUIAutomationElement> focused;
            VERIFY_SUCCEEDED(automation->GetFocusedElement(&focused));
            VERIFY_IS_NOT_NULL(focused.Get());
            VerifyTextEquals(L"ParentHost", GetCurrentAutomationId(focused.Get()));
        });

        LOG_OUTPUT(L"The focused peer returns a non-provider object as its focused element: no XAML element is reported as focused.");
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(focusHost->Focus(xaml::FocusState::Keyboard));
        });
        TestServices::WindowHelper->WaitForIdle();
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto automation = CreateUiaClient();
            wrl::ComPtr<IUIAutomationElement> focused;
            const HRESULT focusResult = automation->GetFocusedElement(&focused);
            LOG_OUTPUT(L"GetFocusedElement returned 0x%08x, element \"%s\".", static_cast<unsigned int>(focusResult), focused ? GetCurrentAutomationId(focused.Get()).c_str() : L"<null>");
            // XAML's window provider rejects the object (it is queried for IRawElementProviderFragment), so its GetFocus
            // fails and the failure reaches the client: no element, neither FocusHost nor the previously focused
            // ParentHost, is reported as focused.
            VERIFY_IS_TRUE(FAILED(focusResult));
            VERIFY_IS_NULL(focused.Get());
        });
    }

    void UIAWrapperNavigationIntegrationTests::VerifyRootPeerEventsSourceIsReturnedAsWindowChild()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::Button^ redirected = nullptr;
        xaml_controls::Button^ target = nullptr;
        auto release = wil::scope_exit([&]()
        {
            RunOnUIThread([&]()
            {
                redirected = nullptr;
                target = nullptr;
            });
        });

        RunOnUIThread([&]()
        {
            auto grid = ref new xaml_controls::Grid();
            redirected = ref new xaml_controls::Button();
            redirected->Content = L"Redirected";
            redirected->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            xaml_automation::AutomationProperties::SetAutomationId(redirected, L"RedirectedButton");
            target = ref new xaml_controls::Button();
            target->Content = L"Target";
            target->HorizontalAlignment = xaml::HorizontalAlignment::Right;
            xaml_automation::AutomationProperties::SetAutomationId(target, L"EventsTarget");
            grid->Children->Append(redirected);
            grid->Children->Append(target);
            TestServices::WindowHelper->WindowContent = grid;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto redirectedPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(redirected);
            auto targetPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(target);
            VERIFY_IS_NOT_NULL(redirectedPeer);
            VERIFY_IS_NOT_NULL(targetPeer);
            if (redirectedPeer && targetPeer)
            {
                redirectedPeer->EventsSource = targetPeer;
            }
        });

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto automation = CreateUiaClient();
            auto host = GetHostElement(automation.Get());
            wrl::ComPtr<IUIAutomationTreeWalker> walker;
            VERIFY_SUCCEEDED(automation->get_RawViewWalker(&walker));
            auto targetElement = FindByAutomationId(automation.Get(), host.Get(), L"EventsTarget");
            VERIFY_IS_NOT_NULL(targetElement.Get());
            if (!targetElement)
            {
                return;
            }

            // The parent of the root content is the XAML window fragment; navigate down from it again.
            wrl::ComPtr<IUIAutomationElement> window;
            VERIFY_SUCCEEDED(walker->GetParentElement(targetElement.Get(), &window));
            VERIFY_IS_NOT_NULL(window.Get());
            if (!window)
            {
                return;
            }

            wrl::ComPtr<IUIAutomationElement> first;
            wrl::ComPtr<IUIAutomationElement> last;
            VERIFY_SUCCEEDED(walker->GetFirstChildElement(window.Get(), &first));
            VERIFY_SUCCEEDED(walker->GetLastChildElement(window.Get(), &last));
            LOG_OUTPUT(L"First child \"%s\", last child \"%s\".", GetCurrentAutomationId(first.Get()).c_str(), GetCurrentAutomationId(last.Get()).c_str());
            // The first root peer is redirected to its EventsSource, so the window reports the target in its place.
            VerifyTextEquals(L"EventsTarget", GetCurrentAutomationId(first.Get()));
            VerifyTextEquals(L"EventsTarget", GetCurrentAutomationId(last.Get()));
            VERIFY_IS_NULL(FindByAutomationId(automation.Get(), host.Get(), L"RedirectedButton").Get());
        });
    }

    void UIAWrapperNavigationIntegrationTests::VerifyChildWindowInsideXamlWindowIsReachableThroughUia()
    {
        TestCleanupWrapper cleanup;
        HWND child = nullptr;
        auto destroyChild = wil::scope_exit([&]()
        {
            RunOnUIThread([&]()
            {
                if (child)
                {
                    ::DestroyWindow(child);
                    child = nullptr;
                }
            });
        });

        RunOnUIThread([&]()
        {
            auto button = ref new xaml_controls::Button();
            button->Content = L"Next to a child window";
            xaml_automation::AutomationProperties::SetAutomationId(button, L"XamlButton");
            TestServices::WindowHelper->WindowContent = button;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const HWND parent = reinterpret_cast<HWND>(TestServices::WindowHelper->GetUIAWindowHandle());
            child = ::CreateWindowExW(0, L"STATIC", L"ChildWindowProbe", WS_CHILD | WS_VISIBLE, 0, 0, 60, 20, parent, nullptr, nullptr, nullptr);
            LOG_OUTPUT(L"Created child window %p under %p (error %u).", child, parent, child ? 0u : static_cast<unsigned int>(::GetLastError()));
            VERIFY_IS_NOT_NULL(child);
        });
        if (!child)
        {
            return;
        }
        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto automation = CreateUiaClient();
            auto host = GetHostElement(automation.Get());

            VARIANT nameValue;
            ::VariantInit(&nameValue);
            nameValue.vt = VT_BSTR;
            nameValue.bstrVal = ::SysAllocString(L"ChildWindowProbe");
            wrl::ComPtr<IUIAutomationCondition> condition;
            VERIFY_SUCCEEDED(automation->CreatePropertyCondition(UIA_NamePropertyId, nameValue, &condition));
            ::VariantClear(&nameValue);

            wrl::ComPtr<IUIAutomationElement> childElement;
            VERIFY_SUCCEEDED(host->FindFirst(TreeScope_Descendants, condition.Get(), &childElement));
            VERIFY_IS_NOT_NULL(childElement.Get());
            if (childElement)
            {
                UIA_HWND childHandle = nullptr;
                VERIFY_SUCCEEDED(childElement->get_CurrentNativeWindowHandle(&childHandle));
                VERIFY_IS_TRUE(reinterpret_cast<HWND>(childHandle) == child);
            }

            // The XAML content next to the child window is still reachable.
            VERIFY_IS_NOT_NULL(FindByAutomationId(automation.Get(), host.Get(), L"XamlButton").Get());
        });
    }

    void UIAWrapperNavigationIntegrationTests::VerifyRootLevelPeersNavigateAsSiblings()
    {
        TestCleanupWrapper cleanup;

        // A StackPanel has no peer, so the Buttons' peers are direct children of the XAML window: they have no parent
        // peer and their siblings are found among the children of the window.
        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            for (auto automationId : { L"RootSiblingFirst", L"RootSiblingMiddle", L"RootSiblingLast" })
            {
                auto button = ref new xaml_controls::Button();
                button->Width = 80;
                button->Height = 30;
                button->Content = ref new Platform::String(automationId);
                xaml_automation::AutomationProperties::SetAutomationId(button, ref new Platform::String(automationId));
                panel->Children->Append(button);
            }
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Collected on the UIA client thread and verified on the test thread.
        struct SiblingWalk
        {
            bool found = false;
            HRESULT walkerResult = E_PENDING;
            HRESULT previousResults[3] = { E_PENDING, E_PENDING, E_PENDING };
            HRESULT nextResults[3] = { E_PENDING, E_PENDING, E_PENDING };
            bool previousOfLastIsMiddle = false;
            bool previousOfMiddleIsFirst = false;
            bool previousOfFirstIsNull = false;
            bool nextOfFirstIsMiddle = false;
            bool nextOfMiddleIsLast = false;
            bool nextOfLastIsNull = false;
        };
        SiblingWalk walk;
        UiaClientScope client;
        client.Run([&](IUIAutomation* automation, IUIAutomationElement* host, RecordingUiaEventHandler*)
        {
            wrl::ComPtr<IUIAutomationTreeWalker> walker;
            walk.walkerResult = automation->get_RawViewWalker(&walker);

            auto first = FindByAutomationId(automation, host, L"RootSiblingFirst");
            auto middle = FindByAutomationId(automation, host, L"RootSiblingMiddle");
            auto last = FindByAutomationId(automation, host, L"RootSiblingLast");
            walk.found = walker && first && middle && last;
            if (!walk.found)
            {
                return;
            }

            wrl::ComPtr<IUIAutomationElement> previousOfLast;
            walk.previousResults[0] = walker->GetPreviousSiblingElement(last.Get(), &previousOfLast);
            walk.previousOfLastIsMiddle = AreSameElement(automation, previousOfLast.Get(), middle.Get());
            wrl::ComPtr<IUIAutomationElement> previousOfMiddle;
            walk.previousResults[1] = walker->GetPreviousSiblingElement(middle.Get(), &previousOfMiddle);
            walk.previousOfMiddleIsFirst = AreSameElement(automation, previousOfMiddle.Get(), first.Get());
            wrl::ComPtr<IUIAutomationElement> previousOfFirst;
            walk.previousResults[2] = walker->GetPreviousSiblingElement(first.Get(), &previousOfFirst);
            walk.previousOfFirstIsNull = previousOfFirst.Get() == nullptr;

            wrl::ComPtr<IUIAutomationElement> nextOfFirst;
            walk.nextResults[0] = walker->GetNextSiblingElement(first.Get(), &nextOfFirst);
            walk.nextOfFirstIsMiddle = AreSameElement(automation, nextOfFirst.Get(), middle.Get());
            wrl::ComPtr<IUIAutomationElement> nextOfMiddle;
            walk.nextResults[1] = walker->GetNextSiblingElement(middle.Get(), &nextOfMiddle);
            walk.nextOfMiddleIsLast = AreSameElement(automation, nextOfMiddle.Get(), last.Get());
            wrl::ComPtr<IUIAutomationElement> nextOfLast;
            walk.nextResults[2] = walker->GetNextSiblingElement(last.Get(), &nextOfLast);
            walk.nextOfLastIsNull = nextOfLast.Get() == nullptr;
        });

        VERIFY_SUCCEEDED(walk.walkerResult);
        VERIFY_IS_TRUE(walk.found);

        LOG_OUTPUT(L"Previous siblings walk from the last button back to the first one.");
        for (const HRESULT result : walk.previousResults)
        {
            VERIFY_SUCCEEDED(result);
        }
        VERIFY_IS_TRUE(walk.previousOfLastIsMiddle);
        VERIFY_IS_TRUE(walk.previousOfMiddleIsFirst);
        VERIFY_IS_TRUE(walk.previousOfFirstIsNull);

        LOG_OUTPUT(L"Next siblings walk the other way, and the last button has no next sibling.");
        for (const HRESULT result : walk.nextResults)
        {
            VERIFY_SUCCEEDED(result);
        }
        VERIFY_IS_TRUE(walk.nextOfFirstIsMiddle);
        VERIFY_IS_TRUE(walk.nextOfMiddleIsLast);
        VERIFY_IS_TRUE(walk.nextOfLastIsNull);
    }

} } } } } }
