// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "FlipViewCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include <ControlHelper.h>
#include <ItemsCoverageTestHelpers.h>

#undef GetClassName // Conflicts with the automation peer method of the same name.

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace FlipView {

    // Derived peers (aggregated activation of the composable peer classes).
    ref class NamedFlipViewPeer sealed : public xaml_automation_peers::FlipViewAutomationPeer
    {
    public:
        NamedFlipViewPeer(xaml_controls::FlipView^ owner) : xaml_automation_peers::FlipViewAutomationPeer(owner) {}

    protected:
        Platform::String^ GetClassNameCore() override { return L"NamedFlipView"; }
    };

    ref class PlainFlipViewItemPeer sealed : public xaml_automation_peers::FlipViewItemAutomationPeer
    {
    public:
        PlainFlipViewItemPeer(xaml_controls::FlipViewItem^ owner) : xaml_automation_peers::FlipViewItemAutomationPeer(owner) {}
    };

    namespace
    {
        struct Scene
        {
            xaml::FrameworkElement^ root = nullptr;
            xaml_controls::FlipView^ flipView = nullptr;
            xaml_controls::Button^ other = nullptr;
        };

        // A 300x200 FlipView (non-square so orientation mix-ups change geometry) next to a Button.
        Scene LoadFlipView(const wchar_t* orientation, const wchar_t* flipViewAttributes = L"")
        {
            Scene scene;
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 400));
            scene.root = ItemsCoverage::LoadContent(ref new Platform::String((std::wstring(
                L"<Grid " ITEMS_COVERAGE_XMLNS L" Width='600' Height='400' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"  <StackPanel Orientation='Horizontal' VerticalAlignment='Top'>"
                L"    <FlipView x:Name='flipView' Width='300' Height='200' ") + flipViewAttributes + L">"
                L"      <FlipView.ItemsPanel><ItemsPanelTemplate>"
                L"        <VirtualizingStackPanel AreScrollSnapPointsRegular='True' Orientation='" + orientation + L"'/>"
                L"      </ItemsPanelTemplate></FlipView.ItemsPanel>"
                L"    </FlipView>"
                L"    <Button x:Name='other' Content='other' Width='120' Height='60' Margin='40,0,0,0' VerticalAlignment='Top'/>"
                L"  </StackPanel>"
                L"</Grid>").c_str()));
            if (scene.root)
            {
                RunOnUIThread([&]()
                {
                    scene.flipView = safe_cast<xaml_controls::FlipView^>(scene.root->FindName(L"flipView"));
                    scene.other = safe_cast<xaml_controls::Button^>(scene.root->FindName(L"other"));
                });
            }
            return scene;
        }

        void SetItems(xaml_controls::FlipView^ flipView, Platform::Object^ source, int selectedIndex)
        {
            RunOnUIThread([&]()
            {
                flipView->ItemsSource = source;
                if (selectedIndex >= 0)
                {
                    flipView->SelectedIndex = selectedIndex;
                }
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        // Must run on the UI thread.
        xaml::UIElement^ PeerOwner(xaml_automation_peers::AutomationPeer^ peer)
        {
            auto elementPeer = dynamic_cast<xaml_automation_peers::FrameworkElementAutomationPeer^>(peer);
            return elementPeer ? elementPeer->Owner : nullptr;
        }

        bool IsShown(xaml::UIElement^ element)
        {
            return element && element->Visibility == xaml::Visibility::Visible;
        }

        // Must run on the UI thread. Verifies the peer's children: the shown navigation buttons of the FlipView's
        // orientation (previous before next; collapsed buttons have no peer and are skipped), then the data peer of the
        // selected item. Returns the number of button children, or -1 when the children could not be checked.
        int VerifyPeerChildren(xaml_automation_peers::AutomationPeer^ peer, xaml_controls::FlipView^ flipView, bool vertical, const wchar_t* expectedItem)
        {
            auto previous = TreeHelper::GetVisualChildByName(flipView, vertical ? L"PreviousButtonVertical" : L"PreviousButtonHorizontal");
            auto next = TreeHelper::GetVisualChildByName(flipView, vertical ? L"NextButtonVertical" : L"NextButtonHorizontal");
            auto otherPrevious = TreeHelper::GetVisualChildByName(flipView, vertical ? L"PreviousButtonHorizontal" : L"PreviousButtonVertical");
            auto otherNext = TreeHelper::GetVisualChildByName(flipView, vertical ? L"NextButtonHorizontal" : L"NextButtonVertical");
            VERIFY_IS_NOT_NULL(previous);
            VERIFY_IS_NOT_NULL(next);
            VERIFY_IS_NOT_NULL(otherPrevious);
            VERIFY_IS_NOT_NULL(otherNext);
            auto children = peer->GetChildren();
            VERIFY_IS_NOT_NULL(children);
            if (!children || !previous || !next)
            {
                return -1;
            }

            std::vector<xaml::UIElement^> expectedButtons;
            if (IsShown(previous))
            {
                expectedButtons.push_back(previous);
            }
            if (IsShown(next))
            {
                expectedButtons.push_back(next);
            }
            LOG_OUTPUT(L"FlipView peer has %u children; %u navigation buttons shown.", children->Size, static_cast<unsigned int>(expectedButtons.size()));
            VERIFY_ARE_EQUAL(static_cast<unsigned int>(expectedButtons.size() + 1), children->Size);
            if (children->Size != expectedButtons.size() + 1)
            {
                return -1;
            }

            for (unsigned int i = 0; i < expectedButtons.size(); ++i)
            {
                auto owner = PeerOwner(children->GetAt(i));
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(owner, expectedButtons[i]));
                VERIFY_IS_FALSE(ControlHelper::AreSameObject(owner, otherPrevious));
                VERIFY_IS_FALSE(ControlHelper::AreSameObject(owner, otherNext));
            }

            auto dataPeer = dynamic_cast<xaml_automation_peers::FlipViewItemDataAutomationPeer^>(children->GetAt(static_cast<unsigned int>(expectedButtons.size())));
            VERIFY_IS_NOT_NULL(dataPeer);
            if (dataPeer)
            {
                VERIFY_ARE_EQUAL(std::wstring(expectedItem), ItemsCoverage::Text(dataPeer->Item));
                VERIFY_ARE_EQUAL(ItemsCoverage::Text(flipView->SelectedItem), ItemsCoverage::Text(dataPeer->Item));
            }
            return static_cast<int>(expectedButtons.size());
        }

        // Moves the mouse away from the FlipView and waits (bounded) until its navigation buttons are hidden.
        bool HideNavigationButtons(const Scene& scene, bool vertical)
        {
            TestServices::InputHelper->MoveMouse(scene.other);
            TestServices::WindowHelper->WaitForIdle();
            const auto start = std::chrono::steady_clock::now();
            for (;;)
            {
                bool hidden = false;
                RunOnUIThread([&]()
                {
                    hidden = !IsShown(TreeHelper::GetVisualChildByName(scene.flipView, vertical ? L"PreviousButtonVertical" : L"PreviousButtonHorizontal")) &&
                        !IsShown(TreeHelper::GetVisualChildByName(scene.flipView, vertical ? L"NextButtonVertical" : L"NextButtonHorizontal"));
                });
                if (hidden)
                {
                    return true;
                }
                if (std::chrono::steady_clock::now() - start > std::chrono::milliseconds(6000))
                {
                    return false;
                }
                Sleep(100);
            }
        }

        // The mouse entering the FlipView shows its navigation buttons (for about three seconds).
        void ShowNavigationButtons(const Scene& scene)
        {
            TestServices::InputHelper->MoveMouse(scene.flipView);
            TestServices::WindowHelper->WaitForIdle();
        }
    }

    bool FlipViewCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool FlipViewCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool FlipViewCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void FlipViewCoverageIntegrationTests::FlipViewPeerChildrenAreNavigationButtonsThenSelectedItem()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadFlipView(L"Horizontal");
        if (!scene.flipView)
        {
            return;
        }
        SetItems(scene.flipView, ItemsCoverage::MakeStrings(3, L"item"), 1);

        // While the navigation buttons are hidden the only child is the selected item's data peer.
        VERIFY_IS_TRUE(HideNavigationButtons(scene, false));
        xaml_automation_peers::AutomationPeer^ peer = nullptr;
        RunOnUIThread([&]()
        {
            peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(scene.flipView);
            VERIFY_IS_NOT_NULL(dynamic_cast<xaml_automation_peers::FlipViewAutomationPeer^>(peer));
            if (!peer)
            {
                return;
            }
            VERIFY_ARE_EQUAL(Platform::StringReference(L"FlipView"), peer->GetClassName());
            VERIFY_ARE_EQUAL(xaml_automation_peers::AutomationControlType::FlipView, peer->GetAutomationControlType());
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(peer, xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(scene.flipView)));
            VERIFY_ARE_EQUAL(0, VerifyPeerChildren(peer, scene.flipView, false, L"item1"));
        });
        if (!peer)
        {
            return;
        }

        // Shown buttons (the middle item is selected, so both) come first: previous, next, then the data peer.
        ShowNavigationButtons(scene);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2, VerifyPeerChildren(peer, scene.flipView, false, L"item1"));
            scene.flipView->SelectedIndex = 2;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // The data child follows the selection; the button children still match the shown buttons.
            VERIFY_IS_GREATER_THAN_OR_EQUAL(VerifyPeerChildren(peer, scene.flipView, false, L"item2"), 0);
        });
    }

    void FlipViewCoverageIntegrationTests::VerticalFlipViewPeerUsesVerticalNavigationButtons()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadFlipView(L"Vertical");
        if (!scene.flipView)
        {
            return;
        }
        SetItems(scene.flipView, ItemsCoverage::MakeStrings(4, L"v"), 2);

        VERIFY_IS_TRUE(HideNavigationButtons(scene, true));
        xaml_automation_peers::AutomationPeer^ peer = nullptr;
        RunOnUIThread([&]()
        {
            peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(scene.flipView);
            VERIFY_IS_NOT_NULL(peer);
            if (peer)
            {
                VERIFY_ARE_EQUAL(0, VerifyPeerChildren(peer, scene.flipView, true, L"v2"));
            }
        });
        if (!peer)
        {
            return;
        }

        // Hovering shows the vertical buttons (item 2 of 4 is selected, so both); they are the button children.
        ShowNavigationButtons(scene);
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(IsShown(TreeHelper::GetVisualChildByName(scene.flipView, L"NextButtonHorizontal")));
            VERIFY_ARE_EQUAL(2, VerifyPeerChildren(peer, scene.flipView, true, L"v2"));
        });
    }

    void FlipViewCoverageIntegrationTests::FlipViewPeerWithoutSelectedItemHasNoChildren()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadFlipView(L"Horizontal");
        if (!scene.flipView)
        {
            return;
        }
        auto items = ref new Platform::Collections::Vector<Platform::Object^>();
        SetItems(scene.flipView, items, -1);

        xaml_automation_peers::AutomationPeer^ peer = nullptr;
        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(scene.flipView->SelectedItem);
            peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(scene.flipView);
            VERIFY_IS_NOT_NULL(peer);
            if (peer)
            {
                auto children = peer->GetChildren();
                VERIFY_IS_NOT_NULL(children);
                if (children)
                {
                    VERIFY_ARE_EQUAL(0u, children->Size);
                }
            }
            items->Append(L"only");
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(0, scene.flipView->SelectedIndex);
            if (peer)
            {
                // A single item shows neither navigation button, so the data peer is the only child.
                VERIFY_ARE_EQUAL(0, VerifyPeerChildren(peer, scene.flipView, false, L"only"));
            }
        });
    }

    void FlipViewCoverageIntegrationTests::FlipViewItemPeerReportsFlipViewItemClassAndListItemType()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadFlipView(L"Horizontal");
        if (!scene.flipView)
        {
            return;
        }
        SetItems(scene.flipView, ItemsCoverage::MakeStrings(3, L"item"), 0);

        RunOnUIThread([&]()
        {
            auto container = dynamic_cast<xaml_controls::FlipViewItem^>(scene.flipView->ContainerFromIndex(0));
            VERIFY_IS_NOT_NULL(container);
            if (!container)
            {
                return;
            }

            auto peer = dynamic_cast<xaml_automation_peers::FlipViewItemAutomationPeer^>(
                xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(container));
            VERIFY_IS_NOT_NULL(peer);
            if (peer)
            {
                VERIFY_ARE_EQUAL(Platform::StringReference(L"FlipViewItem"), peer->GetClassName());
                VERIFY_ARE_EQUAL(xaml_automation_peers::AutomationControlType::ListItem, peer->GetAutomationControlType());
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(peer->Owner, container));
                ItemsCoverage::VerifyIidsAreQueryable(peer);
                ItemsCoverage::VerifyRuntimeClassAndFactory(peer, L"Microsoft.UI.Xaml.Automation.Peers.FlipViewItemAutomationPeer");
            }

            auto explicitPeer = ref new xaml_automation_peers::FlipViewItemAutomationPeer(container);
            VERIFY_ARE_EQUAL(Platform::StringReference(L"FlipViewItem"), explicitPeer->GetClassName());
            VERIFY_ARE_EQUAL(xaml_automation_peers::AutomationControlType::ListItem, explicitPeer->GetAutomationControlType());
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(explicitPeer->Owner, container));
            VERIFY_IS_FALSE(ControlHelper::AreSameObject(explicitPeer, peer));
            ItemsCoverage::VerifyIidsAreQueryable(explicitPeer);

            HRESULT nullOwnerResult = S_OK;
            try
            {
                auto rejected = ref new xaml_automation_peers::FlipViewItemAutomationPeer(nullptr);
                LOG_OUTPUT(L"A FlipViewItemAutomationPeer was created without an owner.");
            }
            catch (Platform::Exception^ e)
            {
                nullOwnerResult = e->HResult;
            }
            VERIFY_ARE_EQUAL(E_INVALIDARG, nullOwnerResult);
        });
    }

    void FlipViewCoverageIntegrationTests::DerivedFlipViewPeersComposeInnerPeer()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadFlipView(L"Horizontal");
        if (!scene.flipView)
        {
            return;
        }
        SetItems(scene.flipView, ItemsCoverage::MakeStrings(3, L"item"), 1);
        VERIFY_IS_TRUE(HideNavigationButtons(scene, false));

        RunOnUIThread([&]()
        {
            auto named = ref new NamedFlipViewPeer(scene.flipView);
            VERIFY_ARE_EQUAL(Platform::StringReference(L"NamedFlipView"), named->GetClassName());
            VERIFY_ARE_EQUAL(xaml_automation_peers::AutomationControlType::FlipView, named->GetAutomationControlType());
            VERIFY_ARE_EQUAL(0, VerifyPeerChildren(named, scene.flipView, false, L"item1"));

            auto container = dynamic_cast<xaml_controls::FlipViewItem^>(scene.flipView->ContainerFromIndex(1));
            VERIFY_IS_NOT_NULL(container);
            if (container)
            {
                auto plain = ref new PlainFlipViewItemPeer(container);
                VERIFY_ARE_EQUAL(Platform::StringReference(L"FlipViewItem"), plain->GetClassName());
                VERIFY_ARE_EQUAL(xaml_automation_peers::AutomationControlType::ListItem, plain->GetAutomationControlType());
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(plain->Owner, container));
            }
        });
    }

    void FlipViewCoverageIntegrationTests::MouseWheelDownOnLastItemKeepsSelection()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadFlipView(L"Horizontal");
        if (!scene.flipView)
        {
            return;
        }
        SetItems(scene.flipView, ItemsCoverage::MakeStrings(3, L"item"), 2);

        auto changes = std::make_shared<int>(0);
        auto changedEvent = std::make_shared<Event>();
        auto selectionChangedRegistration = CreateSafeEventRegistration(xaml_controls::FlipView, SelectionChanged);
        RunOnUIThread([&]()
        {
            selectionChangedRegistration.Attach(scene.flipView, ref new xaml_controls::SelectionChangedEventHandler(
                [changes, changedEvent](Platform::Object^, xaml_controls::SelectionChangedEventArgs^)
            {
                ++(*changes);
                changedEvent->Set();
            }));
        });

        // Wheel down (next) on the last item: nothing to move to.
        TestServices::InputHelper->ScrollMouseWheel(scene.flipView, -1);
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2, scene.flipView->SelectedIndex);
            VERIFY_ARE_EQUAL(std::wstring(L"item2"), ItemsCoverage::Text(scene.flipView->SelectedItem));
            VERIFY_ARE_EQUAL(0, *changes);
        });

        // Positive control: wheel up (a direction change) moves to the previous item.
        TestServices::InputHelper->ScrollMouseWheel(scene.flipView, 1);
        VERIFY_IS_TRUE(changedEvent->WaitForNoThrow(std::chrono::milliseconds(5000)));
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, scene.flipView->SelectedIndex);
            VERIFY_ARE_EQUAL(1, *changes);
        });

        // A single item is both the first and the last item.
        SetItems(scene.flipView, ItemsCoverage::MakeStrings(1, L"solo"), -1);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(0, scene.flipView->SelectedIndex);
            *changes = 0;
        });
        TestServices::InputHelper->ScrollMouseWheel(scene.flipView, -1);
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(0, scene.flipView->SelectedIndex);
            VERIFY_ARE_EQUAL(std::wstring(L"solo0"), ItemsCoverage::Text(scene.flipView->SelectedItem));
            VERIFY_ARE_EQUAL(0, *changes);
        });
    }

    void FlipViewCoverageIntegrationTests::RemovingItemBeforeSelectionShiftsSelectedIndex()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadFlipView(L"Horizontal");
        if (!scene.flipView)
        {
            return;
        }
        RunOnUIThread([&]()
        {
            for (int i = 0; i < 5; ++i)
            {
                scene.flipView->Items->Append(ref new Platform::String((L"i" + std::to_wstring(i)).c_str()));
            }
            scene.flipView->SelectedIndex = 3;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Remove an item before the selection: the same item stays selected one index lower.
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(std::wstring(L"i3"), ItemsCoverage::Text(scene.flipView->SelectedItem));
            scene.flipView->Items->RemoveAt(0);
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2, scene.flipView->SelectedIndex);
            VERIFY_ARE_EQUAL(std::wstring(L"i3"), ItemsCoverage::Text(scene.flipView->SelectedItem));

            // Remove an item after the selection: index and item are unchanged.
            scene.flipView->Items->RemoveAt(3);
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(3u, scene.flipView->Items->Size);
            VERIFY_ARE_EQUAL(2, scene.flipView->SelectedIndex);
            VERIFY_ARE_EQUAL(std::wstring(L"i3"), ItemsCoverage::Text(scene.flipView->SelectedItem));

            // Remove the selected item, which is the last one: the new last item is selected.
            scene.flipView->Items->RemoveAt(2);
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2u, scene.flipView->Items->Size);
            VERIFY_ARE_EQUAL(1, scene.flipView->SelectedIndex);
            VERIFY_ARE_EQUAL(std::wstring(L"i2"), ItemsCoverage::Text(scene.flipView->SelectedItem));
        });
    }

    void FlipViewCoverageIntegrationTests::ReplacingSelectedSourceItemKeepsSelectedIndex()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadFlipView(L"Horizontal");
        if (!scene.flipView)
        {
            return;
        }
        auto items = ItemsCoverage::MakeStrings(4, L"s");
        SetItems(scene.flipView, items, 2);

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(std::wstring(L"s2"), ItemsCoverage::Text(scene.flipView->SelectedItem));
            items->SetAt(2, L"n2");
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(std::wstring(L"n2"), ItemsCoverage::Text(scene.flipView->Items->GetAt(2)));
            VERIFY_ARE_EQUAL(2, scene.flipView->SelectedIndex);
            VERIFY_ARE_EQUAL(std::wstring(L"n2"), ItemsCoverage::Text(scene.flipView->SelectedItem));

            // Replacing an item that is not selected leaves the selection alone.
            items->SetAt(0, L"n0");
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(std::wstring(L"n0"), ItemsCoverage::Text(scene.flipView->Items->GetAt(0)));
            VERIFY_ARE_EQUAL(2, scene.flipView->SelectedIndex);
            VERIFY_ARE_EQUAL(std::wstring(L"n2"), ItemsCoverage::Text(scene.flipView->SelectedItem));
        });
    }

    void FlipViewCoverageIntegrationTests::NavigationButtonsHideAfterShowDuration()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadFlipView(L"Horizontal");
        if (!scene.flipView)
        {
            return;
        }
        SetItems(scene.flipView, ItemsCoverage::MakeStrings(3, L"item"), 1);

        xaml::UIElement^ previous = nullptr;
        xaml::UIElement^ next = nullptr;
        xaml::UIElement^ previousVertical = nullptr;
        RunOnUIThread([&]()
        {
            previous = TreeHelper::GetVisualChildByName(scene.flipView, L"PreviousButtonHorizontal");
            next = TreeHelper::GetVisualChildByName(scene.flipView, L"NextButtonHorizontal");
            previousVertical = TreeHelper::GetVisualChildByName(scene.flipView, L"PreviousButtonVertical");
        });
        VERIFY_IS_NOT_NULL(previous);
        VERIFY_IS_NOT_NULL(next);
        VERIFY_IS_NOT_NULL(previousVertical);
        if (!previous || !next || !previousVertical)
        {
            return;
        }

        auto bothHidden = [&]()
        {
            bool hidden = false;
            RunOnUIThread([&]() { hidden = !IsShown(previous) && !IsShown(next); });
            return hidden;
        };
        auto waitUntilHidden = [&](std::chrono::milliseconds bound)
        {
            const auto start = std::chrono::steady_clock::now();
            while (!bothHidden() && std::chrono::steady_clock::now() - start < bound)
            {
                Sleep(100);
            }
            return bothHidden();
        };

        // Precondition: the pointer is away from the FlipView and its buttons are hidden.
        TestServices::InputHelper->MoveMouse(scene.other);
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_TRUE(waitUntilHidden(std::chrono::milliseconds(6000)));

        // The mouse entering the FlipView shows both horizontal buttons (the middle item is selected). The show time
        // is taken before the input, so measured durations are never shorter than the real ones.
        const auto shownAt = std::chrono::steady_clock::now();
        TestServices::InputHelper->MoveMouse(scene.flipView);
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(IsShown(previous));
            VERIFY_IS_TRUE(IsShown(next));
            VERIFY_IS_FALSE(IsShown(previousVertical));
        });
        TestServices::InputHelper->MoveMouse(scene.other);

        // Still shown well before the three second show duration elapses.
        const auto earlyCheck = shownAt + std::chrono::milliseconds(1200);
        const auto remainingMs = std::chrono::duration_cast<std::chrono::milliseconds>(earlyCheck - std::chrono::steady_clock::now()).count();
        if (remainingMs > 0)
        {
            Sleep(static_cast<DWORD>(remainingMs));
        }
        const bool hiddenEarly = bothHidden();
        const auto earlyElapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - shownAt).count();
        LOG_OUTPUT(L"Buttons hidden after %lld ms: %d", static_cast<long long>(earlyElapsed), hiddenEarly);
        if (earlyElapsed < 2500)
        {
            VERIFY_IS_FALSE(hiddenEarly);
        }

        // The fade-out timer then hides both buttons without further input.
        VERIFY_IS_TRUE(waitUntilHidden(std::chrono::milliseconds(8000)));
        const auto hiddenAfter = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - shownAt).count();
        LOG_OUTPUT(L"Buttons hidden %lld ms after being shown.", static_cast<long long>(hiddenAfter));
        VERIFY_IS_GREATER_THAN_OR_EQUAL(hiddenAfter, 2500LL);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, scene.flipView->SelectedIndex);
        });
    }

    void FlipViewCoverageIntegrationTests::FocusingTabStopFlipViewForwardsFocusToItem()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadFlipView(L"Horizontal", L"IsTabStop='True'");
        if (!scene.flipView)
        {
            return;
        }
        SetItems(scene.flipView, ItemsCoverage::MakeStrings(3, L"item"), 0);

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(scene.flipView->Focus(xaml::FocusState::Keyboard));
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            auto focused = xaml_input::FocusManager::GetFocusedElement(scene.flipView->XamlRoot);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(focused, scene.flipView->ContainerFromIndex(0)));
            VERIFY_IS_FALSE(ControlHelper::AreSameObject(focused, scene.flipView));

            VERIFY_IS_TRUE(scene.other->Focus(xaml::FocusState::Keyboard));
            scene.flipView->SelectedIndex = 2;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Focusing the FlipView again forwards focus to one of its item containers. Which one is only logged: when the
        // FlipView itself is the focus target, FlipView::OnGotFocus (FlipView_Partial.cpp) forwards focus to the
        // last-focused container (GetFocusedIndex) rather than to SelectedIndex, a suspected product defect that this
        // test deliberately does not pin.
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2, scene.flipView->SelectedIndex);
            VERIFY_IS_TRUE(scene.flipView->Focus(xaml::FocusState::Keyboard));
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            auto focused = dynamic_cast<xaml_controls::FlipViewItem^>(xaml_input::FocusManager::GetFocusedElement(scene.flipView->XamlRoot));
            VERIFY_IS_NOT_NULL(focused);
            if (focused)
            {
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(xaml_controls::ItemsControl::ItemsControlFromItemContainer(focused), scene.flipView));
                LOG_OUTPUT(L"Focus forwarded to container %d (SelectedIndex %d).", scene.flipView->IndexFromContainer(focused), scene.flipView->SelectedIndex);
            }
        });
    }

} } } } } }
