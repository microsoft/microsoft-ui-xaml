// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include "TestCleanupWrapper.h"
#include "MediaPlayerElementPeerAndPropertyTests.h"
#include "MediaTransportControlsTestHelpers.h"
#include <AutomationClient\AutomationClientInitializer.h>
#include <provider\UiaCoverageTestHelpers.h>
#include <wil/resource.h>
#include <map>

#undef GetClassName // Conflicts with the automation peer method of the same name

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace MediaPlayerElementPeerMocks
{
    // Classes of an app that derive from MediaPlayerElement, without and with a peer of their own.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class DerivedPlayer sealed : public xaml_controls::MediaPlayerElement
    {
    };

    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class DerivedPlayerWithOwnPeer sealed : public xaml_controls::MediaPlayerElement
    {
    protected:
        xaml_automation_peers::AutomationPeer^ OnCreateAutomationPeer() override
        {
            return ref new xaml_automation_peers::FrameworkElementAutomationPeer(this);
        }
    };
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Graphics { namespace Media {

        using namespace MediaTestHelpers;

        bool MediaPlayerElementPeerAndPropertyTests::ClassSetup()
        {
            CommonTestSetupHelper::CommonTestClassSetup();
            return true;
        }

        bool MediaPlayerElementPeerAndPropertyTests::TestSetup()
        {
            TestServices::WindowHelper->InitializeXaml();
            return true;
        }

        bool MediaPlayerElementPeerAndPropertyTests::TestCleanup()
        {
            TestServices::WindowHelper->ShutdownXaml();
            TestServices::WindowHelper->VerifyTestCleanup();
            return true;
        }

        namespace
        {
            std::wstring GetRuntimeClassName(Platform::Object^ object)
            {
                Microsoft::WRL::Wrappers::HString name;
                VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(object)->GetRuntimeClassName(name.GetAddressOf()));
                return name.GetRawBuffer(nullptr);
            }

            // Every interface that an object reports through IInspectable::GetIids can be queried on it.
            void VerifyIidsAreQueryable(IInspectable* object, const wchar_t* what)
            {
                ULONG count = 0;
                IID* iids = nullptr;
                VERIFY_SUCCEEDED(object->GetIids(&count, &iids), WEX::Common::String().Format(L"%s: GetIids", what));
                auto freeIids = wil::scope_exit([&]() { CoTaskMemFree(iids); });
                VERIFY_IS_GREATER_THAN(count, 0u, WEX::Common::String().Format(L"%s reports its interfaces", what));
                VERIFY_IS_NOT_NULL(iids, WEX::Common::String().Format(L"%s returns the list of its interfaces", what));
                for (ULONG i = 0; i < count && iids != nullptr; i++)
                {
                    Microsoft::WRL::ComPtr<IUnknown> unknown;
                    VERIFY_SUCCEEDED(object->QueryInterface(iids[i], reinterpret_cast<void**>(unknown.GetAddressOf())),
                        WEX::Common::String().Format(L"%s: reported interface %u can be queried", what, i));
                }
            }

            void VerifyActivationFactoryIidsAreQueryable(const wchar_t* runtimeClassName)
            {
                Microsoft::WRL::ComPtr<IActivationFactory> factory;
                VERIFY_SUCCEEDED(RoGetActivationFactory(Microsoft::WRL::Wrappers::HStringReference(runtimeClassName).Get(), IID_PPV_ARGS(&factory)),
                    WEX::Common::String().Format(L"Activation factory of %s", runtimeClassName));
                VerifyIidsAreQueryable(factory.Get(), WEX::Common::String().Format(L"The activation factory of %s", runtimeClassName));
            }

            // Must be called on the UI thread. A peer is a DependencyObject, so attached properties that target
            // DependencyObject (here AutomationProperties.ItemStatus) can be set on it, read back and cleared.
            void VerifyAttachedPropertyOnPeer(xaml::DependencyObject^ peer, const wchar_t* what)
            {
                auto isEmpty = [](Platform::String^ value) { return value == nullptr || value->Length() == 0; };
                VERIFY_IS_TRUE(isEmpty(xaml_automation::AutomationProperties::GetItemStatus(peer)), WEX::Common::String().Format(L"%s: no ItemStatus by default", what));
                xaml_automation::AutomationProperties::SetItemStatus(peer, L"Buffering");
                VerifyText(L"Buffering", xaml_automation::AutomationProperties::GetItemStatus(peer), WEX::Common::String().Format(L"%s: ItemStatus set on the peer", what));
                peer->ClearValue(xaml_automation::AutomationProperties::ItemStatusProperty);
                VERIFY_IS_TRUE(isEmpty(xaml_automation::AutomationProperties::GetItemStatus(peer)), WEX::Common::String().Format(L"%s: ItemStatus cleared", what));
            }

            namespace UiaClient = ::Microsoft::UI::Xaml::Tests::Automation::UiaCoverage;

            enum class AutomationView
            {
                Raw,
                Control,
                Content,
            };

            // Shows the elements between two buttons, which every view of UI Automation has, and waits until a client can read them.
            xaml_controls::StackPanel^ ShowBetweenButtons(const wchar_t* elements)
            {
                xaml_controls::StackPanel^ page = nullptr;
                RunOnUIThread([&]()
                {
                    std::wstring markup(LR"(<StackPanel xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" x:Name="page" AutomationProperties.Name="Page"><Button x:Name="before" Content="Before" />)");
                    markup += elements;
                    markup += LR"(<Button x:Name="after" Content="After" /></StackPanel>)";
                    page = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str())));
                    TestServices::WindowHelper->WindowContent = page;
                });
                TestServices::WindowHelper->WaitForIdle();
                ::Microsoft::UI::Xaml::Tests::Automation::AutomationClient::AutomationClientInitializer::TEMP_WaitForDefault();
                return page;
            }

            wrl::ComPtr<IUIAutomationElement> FindElement(IUIAutomation* automation, const wchar_t* automationId)
            {
                auto element = UiaClient::FindByAutomationId(automation, UiaClient::GetHostElement(automation).Get(), automationId);
                VERIFY_IS_NOT_NULL(element.Get(), WEX::Common::String().Format(L"UI Automation finds '%s'", automationId));
                return element;
            }

            // The automation ids of the elements that a view of UI Automation has directly below the page, in reading order.
            Platform::String^ ReadPage(IUIAutomation* automation, AutomationView view)
            {
                wrl::ComPtr<IUIAutomationTreeWalker> walker;
                switch (view)
                {
                case AutomationView::Raw:
                    VERIFY_SUCCEEDED(automation->get_RawViewWalker(&walker));
                    break;
                case AutomationView::Control:
                    VERIFY_SUCCEEDED(automation->get_ControlViewWalker(&walker));
                    break;
                case AutomationView::Content:
                    VERIFY_SUCCEEDED(automation->get_ContentViewWalker(&walker));
                    break;
                }

                std::wstring ids;
                wrl::ComPtr<IUIAutomationElement> child;
                VERIFY_SUCCEEDED(walker->GetFirstChildElement(FindElement(automation, L"page").Get(), &child));
                while (child)
                {
                    ids += (ids.empty() ? L"" : L" ") + UiaClient::GetCurrentAutomationId(child.Get());
                    wrl::ComPtr<IUIAutomationElement> next;
                    VERIFY_SUCCEEDED(walker->GetNextSiblingElement(child.Get(), &next));
                    child = next;
                }
                return ref new Platform::String(ids.c_str());
            }

            // What a client gets for an element: what it is, its name in brackets, and its class name.
            Platform::String^ ReadElement(IUIAutomation* automation, const wchar_t* automationId)
            {
                auto element = FindElement(automation, automationId);
                wil::unique_bstr controlType;
                wil::unique_bstr name;
                wil::unique_bstr className;
                VERIFY_SUCCEEDED(element->get_CurrentLocalizedControlType(&controlType));
                VERIFY_SUCCEEDED(element->get_CurrentName(&name));
                VERIFY_SUCCEEDED(element->get_CurrentClassName(&className));

                std::wstring text(controlType ? controlType.get() : L"");
                text += L" [";
                text += name ? name.get() : L"";
                text += L"] ";
                text += className ? className.get() : L"";
                return ref new Platform::String(text.c_str());
            }
        }

        //------------------------------------------------------------------------
        // Test case: MediaTransportControlsAutomationPeer created by the app
        //------------------------------------------------------------------------
        void MediaPlayerElementPeerAndPropertyTests::TransportControlsAutomationPeerReportsClassAndCustomType()
        {
            TestCleanupWrapper cleanup;
            MediaScene scene;
            CreateMediaScene(scene, 640, 360, true /*transportControls*/);

            RunOnUIThread([&]()
            {
                auto peer = ref new xaml_automation_peers::MediaTransportControlsAutomationPeer(scene.mtc);
                VerifyText(L"MediaTransportControls", peer->GetClassName(), L"Class name");
                VERIFY_ARE_EQUAL(xaml_automation_peers::AutomationControlType::Custom, peer->GetAutomationControlType(), L"Control type");
                VERIFY_IS_TRUE(IsSameObject(scene.mtc, peer->Owner), L"The peer is owned by the transport controls");
                VERIFY_IS_TRUE(GetRuntimeClassName(peer) == L"Microsoft.UI.Xaml.Automation.Peers.MediaTransportControlsAutomationPeer", L"Runtime class name");
                VerifyIidsAreQueryable(reinterpret_cast<IInspectable*>(peer), L"The transport controls peer");
                VerifyActivationFactoryIidsAreQueryable(L"Microsoft.UI.Xaml.Automation.Peers.MediaTransportControlsAutomationPeer");
                VerifyAttachedPropertyOnPeer(peer, L"The transport controls peer");

                auto second = ref new xaml_automation_peers::MediaTransportControlsAutomationPeer(scene.mtc);
                VERIFY_IS_FALSE(IsSameObject(peer, second), L"Each construction creates a new peer");
                VERIFY_IS_TRUE(IsSameObject(scene.mtc, second->Owner), L"The second peer has the same owner");

                LOG_OUTPUT(L"A null owner is rejected.");
                HRESULT hr = S_OK;
                try
                {
                    auto invalid = ref new xaml_automation_peers::MediaTransportControlsAutomationPeer(nullptr);
                    (void)invalid;
                }
                catch (Platform::Exception^ e)
                {
                    hr = e->HResult;
                }
                VERIFY_ARE_EQUAL(E_INVALIDARG, hr, L"Creating the peer without an owner fails with E_INVALIDARG");
            });
        }

        //------------------------------------------------------------------------
        // Test case: MediaPlayerElementAutomationPeer class name
        //------------------------------------------------------------------------
        void MediaPlayerElementPeerAndPropertyTests::MediaPlayerElementPeerReportsClassName()
        {
            TestCleanupWrapper cleanup;
            MediaScene scene;
            CreateMediaScene(scene, 640, 360, false /*transportControls*/);

            RunOnUIThread([&]()
            {
                auto peer = ref new xaml_automation_peers::MediaPlayerElementAutomationPeer(scene.mpe);
                VerifyText(L"MediaPlayerElement", peer->GetClassName(), L"Class name");
                VerifyText(L"media player", peer->GetLocalizedControlType(), L"Localized control type");
                VERIFY_IS_TRUE(IsSameObject(scene.mpe, peer->Owner), L"The peer is owned by the element");
                VERIFY_IS_TRUE(GetRuntimeClassName(peer) == L"Microsoft.UI.Xaml.Automation.Peers.MediaPlayerElementAutomationPeer", L"Runtime class name");
                VerifyIidsAreQueryable(reinterpret_cast<IInspectable*>(peer), L"The media player element peer");
                VerifyActivationFactoryIidsAreQueryable(L"Microsoft.UI.Xaml.Automation.Peers.MediaPlayerElementAutomationPeer");
                VerifyAttachedPropertyOnPeer(peer, L"The media player element peer");

                LOG_OUTPUT(L"A null owner is rejected.");
                HRESULT hr = S_OK;
                try
                {
                    auto invalid = ref new xaml_automation_peers::MediaPlayerElementAutomationPeer(nullptr);
                    (void)invalid;
                }
                catch (Platform::Exception^ e)
                {
                    hr = e->HResult;
                }
                VERIFY_ARE_EQUAL(E_INVALIDARG, hr, L"Creating the peer without an owner fails with E_INVALIDARG");
            });
        }

        //------------------------------------------------------------------------
        // Test case: players with a name, their own or that of a label
        //------------------------------------------------------------------------
        void MediaPlayerElementPeerAndPropertyTests::NamedPlayerIsMediaPlayerForScreenReaders()
        {
            TestCleanupWrapper cleanup;
            EnglishResourcesScope englishResources;
            ShowBetweenButtons(LR"(
                <MediaPlayerElement x:Name="named" AutomationProperties.Name="Holiday film" Width="320" Height="90" />
                <TextBlock x:Name="label" Text="Garden film" />
                <MediaPlayerElement x:Name="labeled" AutomationProperties.LabeledBy="{Binding ElementName=label}" Width="320" Height="90" />
                <MediaPlayerElement x:Name="picture" AutomationProperties.Name="Poster" AutomationProperties.AutomationControlType="Image" Width="320" Height="90" />)");

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                auto automation = UiaClient::CreateUiaClient();
                VerifyText(L"before named label labeled picture after", ReadPage(automation.Get(), AutomationView::Control), L"Control view");
                VerifyText(L"before named label labeled picture after", ReadPage(automation.Get(), AutomationView::Content), L"Content view");
                VerifyText(L"media player [Holiday film] MediaPlayerElement", ReadElement(automation.Get(), L"named"), L"Player with a name");
                VerifyText(L"media player [Garden film] MediaPlayerElement", ReadElement(automation.Get(), L"labeled"), L"Player with a label");
                VerifyText(L"image [Poster] MediaPlayerElement", ReadElement(automation.Get(), L"picture"), L"Player with a role that the app chose");
            });
        }

        //------------------------------------------------------------------------
        // Test case: a player with transport controls and without a name
        //------------------------------------------------------------------------
        void MediaPlayerElementPeerAndPropertyTests::PlayerWithTransportControlsIsMediaPlayerAroundThem()
        {
            TestCleanupWrapper cleanup;
            EnglishResourcesScope englishResources;
            ShowBetweenButtons(LR"(<MediaPlayerElement x:Name="player" AreTransportControlsEnabled="True" Width="640" Height="160" />)");

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                auto automation = UiaClient::CreateUiaClient();
                VerifyText(L"before player after", ReadPage(automation.Get(), AutomationView::Control), L"Control view");
                VerifyText(L"before player after", ReadPage(automation.Get(), AutomationView::Content), L"Content view");
                VerifyText(L"media player [] MediaPlayerElement", ReadElement(automation.Get(), L"player"), L"Player with transport controls");
                auto playButton = UiaClient::FindByAutomationId(automation.Get(), FindElement(automation.Get(), L"player").Get(), L"PlayPauseButton");
                VERIFY_IS_NOT_NULL(playButton.Get(), L"The play button is inside of the player");
            });
        }

        //------------------------------------------------------------------------
        // Test case: a player that may be decoration, and one that is a landmark
        //------------------------------------------------------------------------
        void MediaPlayerElementPeerAndPropertyTests::PlayerWithoutNameAndTransportControlsIsInNoView()
        {
            TestCleanupWrapper cleanup;
            ShowBetweenButtons(LR"(
                <MediaPlayerElement x:Name="player" Width="320" Height="90" />
                <MediaPlayerElement x:Name="landmark" AutomationProperties.LandmarkType="Main" Width="320" Height="90" />)");

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                auto automation = UiaClient::CreateUiaClient();
                VerifyText(L"before landmark after", ReadPage(automation.Get(), AutomationView::Raw), L"Raw view");
                VerifyText(L"before landmark after", ReadPage(automation.Get(), AutomationView::Control), L"Control view");
                VerifyText(L"before landmark after", ReadPage(automation.Get(), AutomationView::Content), L"Content view");
            });
        }

        //------------------------------------------------------------------------
        // Test case: the app decides with AutomationProperties.AccessibilityView
        //------------------------------------------------------------------------
        void MediaPlayerElementPeerAndPropertyTests::AccessibilityViewOfTheAppWins()
        {
            TestCleanupWrapper cleanup;
            ShowBetweenButtons(LR"(
                <MediaPlayerElement x:Name="raw" AutomationProperties.Name="Holiday film" AutomationProperties.AccessibilityView="Raw" Width="320" Height="90" />
                <MediaPlayerElement x:Name="control" AutomationProperties.AccessibilityView="Control" Width="320" Height="90" />
                <MediaPlayerElement x:Name="content" AutomationProperties.AccessibilityView="Content" Width="320" Height="90" />)");

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                auto automation = UiaClient::CreateUiaClient();
                VerifyText(L"before raw control content after", ReadPage(automation.Get(), AutomationView::Raw), L"Raw view");
                VerifyText(L"before control content after", ReadPage(automation.Get(), AutomationView::Control), L"Control view");
                VerifyText(L"before content after", ReadPage(automation.Get(), AutomationView::Content), L"Content view");
            });
        }

        //------------------------------------------------------------------------
        // Test case: a name and transport controls that come after a client has read the page
        //------------------------------------------------------------------------
        void MediaPlayerElementPeerAndPropertyTests::PlayerIsMediaPlayerWhenNameOrTransportControlsComeLater()
        {
            TestCleanupWrapper cleanup;
            EnglishResourcesScope englishResources;
            auto page = ShowBetweenButtons(LR"(
                <MediaPlayerElement x:Name="named" Width="320" Height="90" />
                <MediaPlayerElement x:Name="controlled" Width="640" Height="160" />)");

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                auto automation = UiaClient::CreateUiaClient();
                VerifyText(L"before after", ReadPage(automation.Get(), AutomationView::Control), L"Precondition: control view without a name and transport controls");
            });

            RunOnUIThread([&]()
            {
                xaml_automation::AutomationProperties::SetName(safe_cast<xaml_controls::MediaPlayerElement^>(page->FindName(L"named")), L"Holiday film");
                safe_cast<xaml_controls::MediaPlayerElement^>(page->FindName(L"controlled"))->AreTransportControlsEnabled = true;
            });
            TestServices::WindowHelper->WaitForIdle();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                auto automation = UiaClient::CreateUiaClient();
                VerifyText(L"before named controlled after", ReadPage(automation.Get(), AutomationView::Control), L"Control view");
                VerifyText(L"media player [Holiday film] MediaPlayerElement", ReadElement(automation.Get(), L"named"), L"Player that got a name");
                VerifyText(L"media player [] MediaPlayerElement", ReadElement(automation.Get(), L"controlled"), L"Player that got transport controls");
            });
        }

        //------------------------------------------------------------------------
        // Test case: classes of apps that derive from MediaPlayerElement
        //------------------------------------------------------------------------
        void MediaPlayerElementPeerAndPropertyTests::DerivedPlayerIsMediaPlayerUnlessItHasItsOwnPeer()
        {
            TestCleanupWrapper cleanup;
            EnglishResourcesScope englishResources;
            RunOnUIThread([&]()
            {
                using xaml_automation_peers::FrameworkElementAutomationPeer;

                auto playerWithOwnPeer = ref new MediaPlayerElementPeerMocks::DerivedPlayerWithOwnPeer();
                xaml_automation::AutomationProperties::SetName(playerWithOwnPeer, L"Garden film");
                auto ownPeer = FrameworkElementAutomationPeer::CreatePeerForElement(playerWithOwnPeer);
                VERIFY_IS_NOT_NULL(ownPeer);
                VERIFY_IS_NULL(dynamic_cast<xaml_automation_peers::MediaPlayerElementAutomationPeer^>(ownPeer), L"The peer that the app creates is used");

                auto player = ref new MediaPlayerElementPeerMocks::DerivedPlayer();
                xaml_automation::AutomationProperties::SetName(player, L"Holiday film");
                auto peer = FrameworkElementAutomationPeer::CreatePeerForElement(player);
                VERIFY_IS_NOT_NULL(peer);
                VerifyText(L"media player", peer->GetLocalizedControlType(), L"Localized control type of a class without its own peer");
            });
        }

        //------------------------------------------------------------------------
        // Test case: AutoPlay with and without a MediaPlayer
        //------------------------------------------------------------------------
        void MediaPlayerElementPeerAndPropertyTests::AutoPlayReadsStoreWithoutPlayerAndUpdatesExistingPlayer()
        {
            TestCleanupWrapper cleanup;

            LOG_OUTPUT(L"An element without a MediaPlayer reads AutoPlay from its property store (only reads: writing would create a player).");
            RunOnUIThread([&]()
            {
                auto detached = ref new xaml_controls::MediaPlayerElement();
                VERIFY_IS_NULL(detached->MediaPlayer, L"Precondition: no MediaPlayer yet");
                VERIFY_IS_FALSE(detached->AutoPlay, L"Default AutoPlay");
                VERIFY_IS_FALSE(safe_cast<Platform::IBox<bool>^>(detached->GetValue(xaml_controls::MediaPlayerElement::AutoPlayProperty))->Value, L"AutoPlay in the property store");
                VERIFY_IS_NULL(detached->PosterSource, L"Default PosterSource");
                VERIFY_IS_NULL(detached->MediaPlayer, L"Reading the properties does not create a MediaPlayer");
                detached = nullptr;
            });

            MediaScene scene;
            CreateMediaScene(scene, 640, 360, false /*transportControls*/);
            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(IsSameObject(scene.player, scene.mpe->MediaPlayer), L"Precondition: the app MediaPlayer is set");
                VERIFY_IS_FALSE(scene.player->AutoPlay);
                VERIFY_IS_FALSE(scene.mpe->AutoPlay, L"AutoPlay reads the player's value");

                scene.mpe->AutoPlay = true;
                VERIFY_IS_TRUE(scene.player->AutoPlay, L"Setting AutoPlay updates the player");
                VERIFY_IS_TRUE(scene.mpe->AutoPlay);
                VERIFY_IS_TRUE(safe_cast<Platform::IBox<bool>^>(scene.mpe->GetValue(xaml_controls::MediaPlayerElement::AutoPlayProperty))->Value, L"AutoPlay in the property store");

                scene.mpe->AutoPlay = false;
                VERIFY_IS_FALSE(scene.player->AutoPlay, L"Clearing AutoPlay updates the player");
                VERIFY_IS_FALSE(scene.mpe->AutoPlay);
                VERIFY_IS_TRUE(IsSameObject(scene.player, scene.mpe->MediaPlayer), L"The element keeps the app MediaPlayer");
            });
        }

        //------------------------------------------------------------------------
        // Test case: pointer events with IsFullWindow set
        //------------------------------------------------------------------------
        void MediaPlayerElementPeerAndPropertyTests::InputEventsForwardOnceWithElementSenderWhileFullWindowIsSet()
        {
            TestCleanupWrapper cleanup;
            MediaScene scene;
            CreateMediaScene(scene, 640, 360, false /*transportControls*/);

            struct Presses
            {
                std::atomic<int> count{ 0 };
                std::atomic<bool> senderIsElement{ true };
                Event pressed;
            };
            auto presses = std::make_shared<Presses>();
            auto pressedRegistration = CreateSafeEventRegistration(xaml_controls::MediaPlayerElement, PointerPressed);
            // Declared after pressedRegistration, so this runs first on a failure path: revoke the handler while IsFullWindow is
            // still set (as the success path does), then reset the flag.
            auto restoreFullWindow = wil::scope_exit([&]()
            {
                try { if (pressedRegistration.IsAttached()) { pressedRegistration.Detach(); } }
                catch (...) { WEX::Logging::Log::Warning(L"Failed to detach the PointerPressed handler"); }
                try { RunOnUIThread([&]() { scene.mpe->IsFullWindow = false; }); }
                catch (...) { WEX::Logging::Log::Warning(L"Failed to reset IsFullWindow"); }
            });

            // Product bug: MediaPlayerElement::add_<Event> (EVENT_IMPL_ADD in MediaPlayerElement_partial.cpp) calls RedirectEvents(),
            // i.e. DependencyObject::MoveEventSources(layout root), on every add while IsFullWindow is true. MoveEventSources replaces
            // the layout root's event list with the element's, so the registrations moved there by an earlier add are lost (a debug
            // assertion fails on checked builds). Once fixed, also attach a second input handler (for example PointerReleased) here
            // and verify that both handlers run exactly once per click with the element as sender.
            RunOnUIThread([&]()
            {
                scene.mpe->IsFullWindow = true;
                VERIFY_IS_TRUE(scene.mpe->IsFullWindow);
                auto element = scene.mpe;
                pressedRegistration.Attach(
                    scene.mpe,
                    ref new xaml_input::PointerEventHandler([presses, element](Platform::Object^ sender, xaml_input::PointerRoutedEventArgs^)
                {
                    if (!IsSameObject(sender, element))
                    {
                        presses->senderIsElement = false;
                    }
                    ++presses->count;
                    presses->pressed.Set();
                }));
            });
            TestServices::WindowHelper->WaitForIdle();

            TestServices::InputHelper->LeftMouseClick(scene.mpe);
            presses->pressed.WaitFor(c_eventTimeout);
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_ARE_EQUAL(1, presses->count.load(), L"One click raises the handler once");
            VERIFY_IS_TRUE(presses->senderIsElement.load(), L"The handler gets the MediaPlayerElement as sender");

            RunOnUIThread([&]() { pressedRegistration.Detach(); });
            TestServices::InputHelper->LeftMouseClick(scene.mpe);
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_ARE_EQUAL(1, presses->count.load(), L"A removed handler is not called");
        }

        //------------------------------------------------------------------------
        // Test case: input event handlers added to the element
        //------------------------------------------------------------------------
        void MediaPlayerElementPeerAndPropertyTests::InputEventHandlersReceiveElementAsSenderUntilRemoved()
        {
            TestCleanupWrapper cleanup;
            MediaScene scene;
            CreateMediaScene(scene, 640, 360, false /*transportControls*/);

            struct EventLog
            {
                wil::srwlock lock;
                std::map<std::wstring, int> counts;
                std::atomic<int> total{ 0 };
                std::atomic<bool> senderIsElement{ true };

                void Record(const wchar_t* name, Platform::Object^ sender, uintptr_t elementIdentity)
                {
                    Microsoft::WRL::ComPtr<IUnknown> senderIdentity;
                    if (sender == nullptr ||
                        FAILED(reinterpret_cast<IInspectable*>(sender)->QueryInterface(IID_PPV_ARGS(&senderIdentity))) ||
                        reinterpret_cast<uintptr_t>(senderIdentity.Get()) != elementIdentity)
                    {
                        senderIsElement = false;
                    }
                    {
                        auto guard = lock.lock_exclusive();
                        ++counts[name];
                    }
                    ++total;
                }

                int Count(const wchar_t* name)
                {
                    auto guard = lock.lock_shared();
                    auto it = counts.find(name);
                    return it == counts.end() ? 0 : it->second;
                }
            };
            auto log = std::make_shared<EventLog>();
            std::vector<std::function<void()>> removers;
            auto removeAll = wil::scope_exit([&]()
            {
                try { RunOnUIThread([&]() { for (auto& remove : removers) { remove(); } removers.clear(); }); }
                catch (...) { WEX::Logging::Log::Warning(L"Failed to remove the input event handlers"); }
            });

            RunOnUIThread([&]()
            {
                auto mpe = scene.mpe;
                Microsoft::WRL::ComPtr<IUnknown> identity;
                VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(mpe)->QueryInterface(IID_PPV_ARGS(&identity)));
                const uintptr_t elementIdentity = reinterpret_cast<uintptr_t>(identity.Get());

#define ADD_ELEMENT_HANDLER(EventName, HandlerType, SenderType, ArgsType) \
                { \
                    auto token = mpe->EventName += ref new HandlerType([log, elementIdentity](SenderType sender, ArgsType) { log->Record(L"" #EventName, sender, elementIdentity); }); \
                    removers.push_back([mpe, token]() { mpe->EventName -= token; }); \
                }
                using DragStartingHandler = wf::TypedEventHandler<xaml::UIElement^, xaml::DragStartingEventArgs^>;
                using DropCompletedHandler = wf::TypedEventHandler<xaml::UIElement^, xaml::DropCompletedEventArgs^>;
                using ContextRequestedHandler = wf::TypedEventHandler<xaml::UIElement^, xaml_input::ContextRequestedEventArgs^>;
                using ContextCanceledHandler = wf::TypedEventHandler<xaml::UIElement^, xaml::RoutedEventArgs^>;
                ADD_ELEMENT_HANDLER(KeyUp, xaml_input::KeyEventHandler, Platform::Object^, xaml_input::KeyRoutedEventArgs^)
                ADD_ELEMENT_HANDLER(KeyDown, xaml_input::KeyEventHandler, Platform::Object^, xaml_input::KeyRoutedEventArgs^)
                ADD_ELEMENT_HANDLER(GotFocus, xaml::RoutedEventHandler, Platform::Object^, xaml::RoutedEventArgs^)
                ADD_ELEMENT_HANDLER(LostFocus, xaml::RoutedEventHandler, Platform::Object^, xaml::RoutedEventArgs^)
                ADD_ELEMENT_HANDLER(DragStarting, DragStartingHandler, xaml::UIElement^, xaml::DragStartingEventArgs^)
                ADD_ELEMENT_HANDLER(DropCompleted, DropCompletedHandler, xaml::UIElement^, xaml::DropCompletedEventArgs^)
                ADD_ELEMENT_HANDLER(DragEnter, xaml::DragEventHandler, Platform::Object^, xaml::DragEventArgs^)
                ADD_ELEMENT_HANDLER(DragLeave, xaml::DragEventHandler, Platform::Object^, xaml::DragEventArgs^)
                ADD_ELEMENT_HANDLER(DragOver, xaml::DragEventHandler, Platform::Object^, xaml::DragEventArgs^)
                ADD_ELEMENT_HANDLER(Drop, xaml::DragEventHandler, Platform::Object^, xaml::DragEventArgs^)
                ADD_ELEMENT_HANDLER(PointerPressed, xaml_input::PointerEventHandler, Platform::Object^, xaml_input::PointerRoutedEventArgs^)
                ADD_ELEMENT_HANDLER(PointerMoved, xaml_input::PointerEventHandler, Platform::Object^, xaml_input::PointerRoutedEventArgs^)
                ADD_ELEMENT_HANDLER(PointerReleased, xaml_input::PointerEventHandler, Platform::Object^, xaml_input::PointerRoutedEventArgs^)
                ADD_ELEMENT_HANDLER(PointerEntered, xaml_input::PointerEventHandler, Platform::Object^, xaml_input::PointerRoutedEventArgs^)
                ADD_ELEMENT_HANDLER(PointerExited, xaml_input::PointerEventHandler, Platform::Object^, xaml_input::PointerRoutedEventArgs^)
                ADD_ELEMENT_HANDLER(PointerCaptureLost, xaml_input::PointerEventHandler, Platform::Object^, xaml_input::PointerRoutedEventArgs^)
                ADD_ELEMENT_HANDLER(PointerCanceled, xaml_input::PointerEventHandler, Platform::Object^, xaml_input::PointerRoutedEventArgs^)
                ADD_ELEMENT_HANDLER(PointerWheelChanged, xaml_input::PointerEventHandler, Platform::Object^, xaml_input::PointerRoutedEventArgs^)
                ADD_ELEMENT_HANDLER(Tapped, xaml_input::TappedEventHandler, Platform::Object^, xaml_input::TappedRoutedEventArgs^)
                ADD_ELEMENT_HANDLER(DoubleTapped, xaml_input::DoubleTappedEventHandler, Platform::Object^, xaml_input::DoubleTappedRoutedEventArgs^)
                ADD_ELEMENT_HANDLER(Holding, xaml_input::HoldingEventHandler, Platform::Object^, xaml_input::HoldingRoutedEventArgs^)
                ADD_ELEMENT_HANDLER(ContextRequested, ContextRequestedHandler, xaml::UIElement^, xaml_input::ContextRequestedEventArgs^)
                ADD_ELEMENT_HANDLER(ContextCanceled, ContextCanceledHandler, xaml::UIElement^, xaml::RoutedEventArgs^)
                ADD_ELEMENT_HANDLER(RightTapped, xaml_input::RightTappedEventHandler, Platform::Object^, xaml_input::RightTappedRoutedEventArgs^)
                ADD_ELEMENT_HANDLER(ManipulationStarting, xaml_input::ManipulationStartingEventHandler, Platform::Object^, xaml_input::ManipulationStartingRoutedEventArgs^)
                ADD_ELEMENT_HANDLER(ManipulationInertiaStarting, xaml_input::ManipulationInertiaStartingEventHandler, Platform::Object^, xaml_input::ManipulationInertiaStartingRoutedEventArgs^)
                ADD_ELEMENT_HANDLER(ManipulationStarted, xaml_input::ManipulationStartedEventHandler, Platform::Object^, xaml_input::ManipulationStartedRoutedEventArgs^)
                ADD_ELEMENT_HANDLER(ManipulationDelta, xaml_input::ManipulationDeltaEventHandler, Platform::Object^, xaml_input::ManipulationDeltaRoutedEventArgs^)
                ADD_ELEMENT_HANDLER(ManipulationCompleted, xaml_input::ManipulationCompletedEventHandler, Platform::Object^, xaml_input::ManipulationCompletedRoutedEventArgs^)
#undef ADD_ELEMENT_HANDLER
                VERIFY_ARE_EQUAL(29u, static_cast<unsigned int>(removers.size()), L"A handler is added for every input event");
            });
            TestServices::WindowHelper->WaitForIdle();

            LOG_OUTPUT(L"Mouse input over the element: enter, move, left click, right click, wheel and leave.");
            TestServices::InputHelper->MoveMouse(scene.outside);
            TestServices::WindowHelper->WaitForIdle();
            TestServices::InputHelper->MoveMouse(scene.mpe);
            TestServices::InputHelper->LeftMouseClick(scene.mpe);
            TestServices::InputHelper->ClickMouseButton(test_infra::MouseButton::Right, scene.mpe);
            TestServices::InputHelper->ScrollMouseWheel(scene.mpe, 1);
            TestServices::InputHelper->MoveMouse(scene.outside);
            TestServices::WindowHelper->WaitForIdle();

            const wchar_t* raised[] = { L"PointerEntered", L"PointerMoved", L"PointerPressed", L"PointerReleased", L"Tapped", L"RightTapped", L"PointerWheelChanged", L"PointerExited" };
            for (auto name : raised)
            {
                std::wstring eventName(name);
                WaitUntil([log, eventName]() { return log->Count(eventName.c_str()) > 0; }, WEX::Common::String().Format(L"the %s handler on the element", name));
            }
            VERIFY_IS_TRUE(log->senderIsElement.load(), L"Every handler gets the MediaPlayerElement as sender");
            LOG_OUTPUT(L"Handler calls before removal: %d", log->total.load());

            LOG_OUTPUT(L"After every handler is removed, the same input calls none of them.");
            RunOnUIThread([&]() { for (auto& remove : removers) { remove(); } removers.clear(); });
            const int totalBeforeRemoval = log->total.load();

            // A RightTapped handler on the parent proves that the replayed input reached the element.
            auto parentRightTapped = std::make_shared<Event>();
            RunOnUIThread([&]()
            {
                auto root = scene.root;
                auto handler = ref new xaml_input::RightTappedEventHandler([parentRightTapped](Platform::Object^, xaml_input::RightTappedRoutedEventArgs^) { parentRightTapped->Set(); });
                root->AddHandler(xaml::UIElement::RightTappedEvent, handler, true /*handledEventsToo*/);
                removers.push_back([root, handler]() { root->RemoveHandler(xaml::UIElement::RightTappedEvent, handler); });
            });
            TestServices::InputHelper->MoveMouse(scene.mpe);
            TestServices::InputHelper->LeftMouseClick(scene.mpe);
            TestServices::InputHelper->ClickMouseButton(test_infra::MouseButton::Right, scene.mpe);
            TestServices::InputHelper->ScrollMouseWheel(scene.mpe, 1);
            TestServices::InputHelper->MoveMouse(scene.outside);
            parentRightTapped->WaitFor(c_eventTimeout);
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_ARE_EQUAL(totalBeforeRemoval, log->total.load(), L"Removed handlers (including RightTapped) are not called");
        }

    } } }
} } } }
