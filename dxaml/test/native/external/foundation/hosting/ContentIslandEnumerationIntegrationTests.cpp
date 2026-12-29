// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ContentIslandEnumerationIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <ControlHelper.h>
#include <Microsoft.UI.Content.h>
#include <Microsoft.UI.Interop.h>
#include <cmath>
#include <functional>
#include <memory>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

#pragma warning(disable:4698) // Content and dispatching APIs used here are marked experimental.

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Hosting {

    namespace
    {
        const wchar_t c_hostWindowClass[] = L"ContentIslandEnumerationIntegrationTests_Host";

        const float c_popupChildWidth = 120.0f;
        const float c_popupChildHeight = 80.0f;

        template <typename TFunction>
        void RunOnIsland(IslandHelper^ ih, const TFunction& function)
        {
            RunOnDispatcherThread(ih->DispatcherQueue, true, function);
        }

        // Returns when the island's UI thread has run all work queued before a low-priority item, or after 10 s.
        bool WaitForIslandIdle(IslandHelper^ ih)
        {
            auto ran = std::make_shared<Event>();
            ih->DispatcherQueue->TryEnqueue(
                msy::DispatcherQueuePriority::Low,
                ref new msy::DispatcherQueueHandler([ran]() { ran->Set(); }));
            return ran->WaitForNoThrow(std::chrono::milliseconds(10000));
        }

        // Waits (bounded) for the island to complete at least frameCount composition render ticks so elements
        // (such as a newly opened popup child with an implicit hide animation) are committed as visible before close.
        bool WaitForIslandRenderFrames(IslandHelper^ ih, int frameCount)
        {
            auto rendered = std::make_shared<Event>();
            auto remaining = std::make_shared<int>(frameCount);
            wf::EventRegistrationToken token = {};
            RunOnIsland(ih, [&]()
            {
                auto handler = ref new wf::EventHandler<Platform::Object^>([rendered, remaining](Platform::Object^, Platform::Object^)
                {
                    if (--(*remaining) <= 0)
                    {
                        rendered->Set();
                    }
                });
                token = xaml_media::CompositionTarget::Rendering::add(handler);
            });
            const bool signaled = rendered->WaitForNoThrow(std::chrono::milliseconds(5000));
            RunOnIsland(ih, [&]()
            {
                if (token.Value != 0)
                {
                    xaml_media::CompositionTarget::Rendering::remove(token);
                }
            });
            return signaled && WaitForIslandIdle(ih);
        }

        template <typename T>
        bool Supports(Platform::Object^ object)
        {
            Microsoft::WRL::ComPtr<T> result;
            return object != nullptr && SUCCEEDED(reinterpret_cast<IInspectable*>(object)->QueryInterface(IID_PPV_ARGS(&result)));
        }

        template <typename TBridge>
        HWND GetWindowOf(Platform::Object^ bridge)
        {
            Microsoft::WRL::ComPtr<TBridge> typedBridge;
            ABI::Microsoft::UI::WindowId windowId = {};
            HWND hwnd = nullptr;
            if (bridge == nullptr
                || FAILED(reinterpret_cast<IInspectable*>(bridge)->QueryInterface(IID_PPV_ARGS(&typedBridge)))
                || FAILED(typedBridge->get_WindowId(&windowId))
                || FAILED(ABI::Microsoft::UI::GetWindowFromWindowId(windowId, &hwnd)))
            {
                return nullptr;
            }
            return hwnd;
        }

        // The HWND behind a desktop site bridge (DesktopChildSiteBridge, PopupWindowSiteBridge or DesktopPopupSiteBridge).
        HWND GetBridgeWindow(Platform::Object^ bridge)
        {
            HWND hwnd = GetWindowOf<ABI::Microsoft::UI::Content::IDesktopSiteBridge>(bridge);
            return hwnd ? hwnd : GetWindowOf<ABI::Microsoft::UI::Content::IDesktopPopupSiteBridge>(bridge);
        }

        bool HasHostWindowClass(HWND hwnd)
        {
            wchar_t className[128] = {};
            return hwnd != nullptr && ::GetClassNameW(hwnd, className, ARRAYSIZE(className)) > 0 && wcscmp(className, c_hostWindowClass) == 0;
        }

        // A button plus two in-tree popups: a windowed one (not constrained to the island) and a constrained one.
        // Created, used and released on the island's UI thread.
        struct PopupScene
        {
            xaml_controls::Button^ button;
            xaml_primitives::Popup^ windowedPopup;
            xaml_controls::Border^ windowedChild;
            xaml_controls::TextBlock^ windowedText;
            xaml_primitives::Popup^ constrainedPopup;
            xaml_controls::Border^ constrainedChild;
            xaml_controls::Border^ islandHost;
            Platform::Object^ mainIsland;
            Platform::Object^ mainBridge;
            Platform::Object^ popupIsland;
        };

        // Fills the caller's scene, so that the caller's cleanup also releases a partly loaded scene on the UI thread.
        void LoadPopupScene(IslandHelper^ ih, const std::shared_ptr<PopupScene>& scene)
        {
            RunOnIsland(ih, [&]()
            {
                auto root = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(
                    LR"(<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                            Width='240' Height='160' HorizontalAlignment='Left' VerticalAlignment='Top' Background='White'>
                        <Button x:Name='HostButton' Content='B' Width='90' Height='40' HorizontalAlignment='Left' VerticalAlignment='Top'/>
                        <Popup x:Name='WindowedPopup' ShouldConstrainToRootBounds='False' HorizontalOffset='17' VerticalOffset='29'>
                            <Border x:Name='WindowedChild' Width='120' Height='80' Background='Red'>
                                <TextBlock x:Name='WindowedText' Text='W'/>
                            </Border>
                        </Popup>
                        <Popup x:Name='ConstrainedPopup' ShouldConstrainToRootBounds='True' HorizontalOffset='5' VerticalOffset='7'>
                            <Border x:Name='ConstrainedChild' Width='50' Height='30' Background='Blue'/>
                        </Popup>
                        <Border x:Name='IslandHost' Width='130' Height='70' HorizontalAlignment='Right' VerticalAlignment='Bottom'/>
                    </Grid>)"));
                scene->button = safe_cast<xaml_controls::Button^>(root->FindName(L"HostButton"));
                scene->windowedPopup = safe_cast<xaml_primitives::Popup^>(root->FindName(L"WindowedPopup"));
                scene->windowedChild = safe_cast<xaml_controls::Border^>(root->FindName(L"WindowedChild"));
                scene->windowedText = safe_cast<xaml_controls::TextBlock^>(root->FindName(L"WindowedText"));
                scene->constrainedPopup = safe_cast<xaml_primitives::Popup^>(root->FindName(L"ConstrainedPopup"));
                scene->constrainedChild = safe_cast<xaml_controls::Border^>(root->FindName(L"ConstrainedChild"));
                scene->islandHost = safe_cast<xaml_controls::Border^>(root->FindName(L"IslandHost"));
                auto dwxs = safe_cast<xaml_hosting::DesktopWindowXamlSource^>(ih->DesktopWindowXamlSource);
                dwxs->Content = root;
                scene->mainBridge = dwxs->SiteBridge;
            });
            VERIFY_IS_TRUE(WaitForIslandIdle(ih));
            VERIFY_IS_NOT_NULL(scene->button);
            VERIFY_IS_NOT_NULL(scene->windowedPopup);
            VERIFY_IS_NOT_NULL(scene->windowedChild);
            VERIFY_IS_NOT_NULL(scene->windowedText);
            VERIFY_IS_NOT_NULL(scene->constrainedPopup);
            VERIFY_IS_NOT_NULL(scene->constrainedChild);
            VERIFY_IS_NOT_NULL(scene->islandHost);

            bool loaded = false;
            RunOnIsland(ih, [&]()
            {
                loaded = scene->button->XamlRoot != nullptr;
                if (loaded)
                {
                    scene->mainIsland = scene->button->XamlRoot->ContentIsland;
                }
            });
            VERIFY_IS_TRUE(loaded, L"The scene is in the island's tree.");
            VERIFY_IS_NOT_NULL(scene->mainIsland);
            VERIFY_IS_NOT_NULL(scene->mainBridge);
        }

        // Closes the popups and releases the scene on the island's UI thread. Doesn't throw.
        void ReleasePopupScene(IslandHelper^ ih, std::shared_ptr<PopupScene>& scene)
        {
            if (!scene || ih == nullptr)
            {
                return;
            }
            try
            {
                auto owned = scene;
                RunOnIsland(ih, [owned]()
                {
                    try
                    {
                        if (owned->windowedPopup)
                        {
                            owned->windowedPopup->IsOpen = false;
                        }
                        if (owned->constrainedPopup)
                        {
                            owned->constrainedPopup->IsOpen = false;
                        }
                    }
                    catch (...)
                    {
                    }
                    *owned = PopupScene{};
                });
                WaitForIslandIdle(ih);
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: releasing the popup scene failed.");
            }
            scene.reset();
        }

        // Releases the scene, then the IslandHelper, which shuts its UI thread and Xaml down. Doesn't throw.
        void ReleaseIslandHost(IslandHelper^& ih, std::shared_ptr<PopupScene>& scene)
        {
            ReleasePopupScene(ih, scene);
            try
            {
                ih = nullptr;
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: shutting the island's UI thread down failed.");
            }
        }

        // Opens or closes a popup on the UI thread and waits (bounded) for its Opened or Closed event.
        bool SetPopupOpen(IslandHelper^ ih, xaml_primitives::Popup^ popup, bool open)
        {
            auto raised = std::make_shared<Event>();
            wf::EventRegistrationToken token = {};
            RunOnIsland(ih, [&]()
            {
                auto handler = ref new wf::EventHandler<Platform::Object^>([raised](Platform::Object^, Platform::Object^) { raised->Set(); });
                token = open ? (popup->Opened += handler) : (popup->Closed += handler);
                popup->IsOpen = open;
            });
            const bool signaled = raised->WaitForNoThrow(std::chrono::milliseconds(10000));
            RunOnIsland(ih, [&]()
            {
                if (open)
                {
                    popup->Opened -= token;
                }
                else
                {
                    popup->Closed -= token;
                }
            });
            return signaled && WaitForIslandIdle(ih);
        }

        struct IslandList
        {
            unsigned int count = 0;
            bool firstIsMainIsland = false;
            bool secondIsWindowedPopupIsland = false;
            bool secondDiffersFromFirst = false;
            float secondWidth = 0.0f;
            float secondHeight = 0.0f;
        };

        // Enumerates the islands on the UI thread; the windowed popup's own island comes from the island hook.
        IslandList ReadIslands(IslandHelper^ ih, const std::shared_ptr<PopupScene>& scene)
        {
            IslandList list;
            RunOnIsland(ih, [&]()
            {
                auto islands = ih->GetAllContentIslands();
                list.count = islands->Size;
                if (list.count > 0)
                {
                    list.firstIsMainIsland = ControlHelper::AreSameObject(islands->GetAt(0), scene->mainIsland);
                }
                if (list.count > 1)
                {
                    Platform::Object^ popupIsland = nullptr;
                    Platform::Object^ popupBridge = nullptr;
                    ih->GetIslandAndBridge(scene->windowedChild, true /* followPopups */, &popupIsland, &popupBridge);
                    auto second = islands->GetAt(1);
                    list.secondIsWindowedPopupIsland = popupIsland != nullptr && ControlHelper::AreSameObject(second, popupIsland);
                    list.secondDiffersFromFirst = !ControlHelper::AreSameObject(second, islands->GetAt(0));
                    auto contentIsland = dynamic_cast<Microsoft::UI::Content::ContentIsland^>(second);
                    if (contentIsland != nullptr)
                    {
                        list.secondWidth = contentIsland->ActualSize.x;
                        list.secondHeight = contentIsland->ActualSize.y;
                    }
                }
            });
            LOG_OUTPUT(L"Islands: %u (first is main: %d, second is popup's: %d, second size %.2f x %.2f)", list.count,
                list.firstIsMainIsland, list.secondIsWindowedPopupIsland, list.secondWidth, list.secondHeight);
            return list;
        }

        // Windowed popup islands come, go and resize with layout; poll (bounded) until the condition holds.
        IslandList ReadIslandsUntil(IslandHelper^ ih, const std::shared_ptr<PopupScene>& scene, const std::function<bool(const IslandList&)>& done)
        {
            IslandList list = ReadIslands(ih, scene);
            for (int attempt = 0; attempt < 20 && !done(list); ++attempt)
            {
                ::Sleep(100);
                WaitForIslandIdle(ih);
                list = ReadIslands(ih, scene);
            }
            return list;
        }

        IslandList ReadIslandsUntilCount(IslandHelper^ ih, const std::shared_ptr<PopupScene>& scene, unsigned int expected)
        {
            return ReadIslandsUntil(ih, scene, [expected](const IslandList& list) { return list.count == expected; });
        }

        // A windowed popup's island is enumerated as soon as the popup opens, but its window, and so the island, is only
        // sized by a later render walk, which can come after Opened (e.g. on RS5). Waits (bounded) for the popup island's
        // StateChanged reporting at least the given size, then polls for it in case the event wait timed out.
        IslandList ReadIslandsUntilPopupSized(IslandHelper^ ih, const std::shared_ptr<PopupScene>& scene, float minWidth, float minHeight)
        {
            using Microsoft::UI::Content::ContentIsland;
            using Microsoft::UI::Content::ContentIslandStateChangedEventArgs;

            auto isSized = [minWidth, minHeight](ContentIsland^ island)
            {
                return island->ActualSize.x >= minWidth && island->ActualSize.y >= minHeight;
            };
            auto sized = std::make_shared<Event>();
            ContentIsland^ popupIsland = nullptr;
            wf::EventRegistrationToken token = {};
            ReadIslandsUntilCount(ih, scene, 2u);
            RunOnIsland(ih, [&]()
            {
                auto islands = ih->GetAllContentIslands();
                popupIsland = islands->Size > 1 ? dynamic_cast<ContentIsland^>(islands->GetAt(1)) : nullptr;
                if (popupIsland != nullptr)
                {
                    token = popupIsland->StateChanged += ref new wf::TypedEventHandler<ContentIsland^, ContentIslandStateChangedEventArgs^>(
                        [sized, isSized](ContentIsland^ island, ContentIslandStateChangedEventArgs^ args)
                        {
                            if (args->DidActualSizeChange && isSized(island))
                            {
                                sized->Set();
                            }
                        });
                    // Subscribed and checked on the UI thread, which raises StateChanged, so no size change is missed.
                    if (isSized(popupIsland))
                    {
                        sized->Set();
                    }
                }
            });
            bool signaled = false;
            if (popupIsland != nullptr)
            {
                signaled = sized->WaitForNoThrow(std::chrono::milliseconds(5000));
                RunOnIsland(ih, [&]()
                {
                    popupIsland->StateChanged -= token;
                    popupIsland = nullptr;
                });
            }
            LOG_OUTPUT(L"Popup island sized (StateChanged): %d", signaled);
            return ReadIslandsUntil(ih, scene, [minWidth, minHeight](const IslandList& list)
            {
                return list.count == 2 && list.secondWidth >= minWidth && list.secondHeight >= minHeight;
            });
        }

        struct Resolution
        {
            bool hasIsland = false;
            bool hasBridge = false;
            bool islandIsMain = false;
            bool bridgeIsMain = false;
            bool islandIsPopupIsland = false;
            bool isChildSiteBridge = false;
            bool isPopupWindowBridge = false;
            bool isDesktopPopupBridge = false;
            HWND bridgeWindow = nullptr;
            float islandWidth = 0.0f;
            float islandHeight = 0.0f;
        };

        Resolution Resolve(IslandHelper^ ih, const std::shared_ptr<PopupScene>& scene, xaml::FrameworkElement^ element, bool followPopups,
            Platform::Object^ popupIsland)
        {
            Resolution r;
            Platform::Object^ island = nullptr;
            Platform::Object^ bridge = nullptr;
            ih->GetIslandAndBridge(element, followPopups, &island, &bridge);
            r.hasIsland = island != nullptr;
            r.hasBridge = bridge != nullptr;
            r.islandIsMain = r.hasIsland && ControlHelper::AreSameObject(island, scene->mainIsland);
            r.bridgeIsMain = r.hasBridge && ControlHelper::AreSameObject(bridge, scene->mainBridge);
            r.islandIsPopupIsland = r.hasIsland && popupIsland != nullptr && ControlHelper::AreSameObject(island, popupIsland);
            r.isChildSiteBridge = Supports<ABI::Microsoft::UI::Content::IDesktopChildSiteBridge>(bridge);
            r.isPopupWindowBridge = Supports<ABI::Microsoft::UI::Content::IPopupWindowSiteBridge>(bridge);
            r.isDesktopPopupBridge = Supports<ABI::Microsoft::UI::Content::IDesktopPopupSiteBridge>(bridge);
            r.bridgeWindow = GetBridgeWindow(bridge);
            auto contentIsland = dynamic_cast<Microsoft::UI::Content::ContentIsland^>(island);
            if (contentIsland != nullptr)
            {
                r.islandWidth = contentIsland->ActualSize.x;
                r.islandHeight = contentIsland->ActualSize.y;
            }
            return r;
        }

        IslandHelper^ CreateIslandHost(ATOM windowClassAtom)
        {
            return IslandHelper::CreateOnNewUIThreadAndNewWindow(windowClassAtom);
        }
    }

    bool ContentIslandEnumerationIntegrationTests::ClassSetup()
    {
        return true;
    }

    bool ContentIslandEnumerationIntegrationTests::TestSetup()
    {
        WNDCLASSEXW windowClass = {};
        windowClass.cbSize = sizeof(windowClass);
        windowClass.lpfnWndProc = ::DefWindowProcW;
        windowClass.hInstance = ::GetModuleHandleW(nullptr);
        windowClass.lpszClassName = c_hostWindowClass;
        m_windowClassAtom = ::RegisterClassExW(&windowClass);
        return m_windowClassAtom != 0;
    }

    bool ContentIslandEnumerationIntegrationTests::TestCleanup()
    {
        ::UnregisterClassW(MAKEINTATOM(m_windowClassAtom), ::GetModuleHandleW(nullptr));
        m_windowClassAtom = 0;
        return true;
    }

    void ContentIslandEnumerationIntegrationTests::OpenWindowedPopupsAddContentIslands()
    {
        // TestServices is unavailable in Win32Explicit; the IslandHelper shuts its own UI thread and Xaml down.
        TestCleanupWrapper cleanup([]() {});

        const HRESULT apartment = ::RoInitialize(RO_INIT_MULTITHREADED);
        VERIFY_SUCCEEDED(apartment);
        auto uninitialize = wil::scope_exit([]() { ::RoUninitialize(); });

        IslandHelper^ ih = CreateIslandHost(m_windowClassAtom);
        auto scene = std::make_shared<PopupScene>();
        auto release = wil::scope_exit([&]() { ReleaseIslandHost(ih, scene); });
        LoadPopupScene(ih, scene);

        LOG_OUTPUT(L"(1) No popup open: only the DesktopWindowXamlSource's island.");
        IslandList list = ReadIslands(ih, scene);
        VERIFY_ARE_EQUAL(1u, list.count);
        VERIFY_IS_TRUE(list.firstIsMainIsland, L"The first island is the one behind the content's XamlRoot.");

        LOG_OUTPUT(L"(2) A popup constrained to the island has no island of its own.");
        VERIFY_IS_TRUE(SetPopupOpen(ih, scene->constrainedPopup, true));
        list = ReadIslands(ih, scene);
        VERIFY_ARE_EQUAL(1u, list.count);
        VERIFY_IS_TRUE(list.firstIsMainIsland);

        LOG_OUTPUT(L"(3) A windowed popup adds its own island after the main one.");
        VERIFY_IS_TRUE(SetPopupOpen(ih, scene->windowedPopup, true));
        list = ReadIslandsUntilPopupSized(ih, scene, c_popupChildWidth, c_popupChildHeight);
        VERIFY_ARE_EQUAL(2u, list.count);
        VERIFY_IS_TRUE(list.firstIsMainIsland);
        VERIFY_IS_TRUE(list.secondDiffersFromFirst);
        VERIFY_IS_TRUE(list.secondIsWindowedPopupIsland, L"The second island is the windowed popup's island.");
        // The popup window may add a gutter (e.g. for a drop shadow) around the child, so the island is at least the
        // child's size, and it follows the child's size changes one to one.
        VERIFY_IS_GREATER_THAN_OR_EQUAL(list.secondWidth, c_popupChildWidth);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(list.secondHeight, c_popupChildHeight);

        LOG_OUTPUT(L"(3b) Resizing the popup's child (wider, shorter) resizes its island by the same amounts.");
        const float openWidth = list.secondWidth;
        const float openHeight = list.secondHeight;
        RunOnIsland(ih, [&]()
        {
            scene->windowedChild->Width = c_popupChildWidth + 80.0f;
            scene->windowedChild->Height = c_popupChildHeight - 30.0f;
        });
        list = ReadIslandsUntil(ih, scene, [openWidth, openHeight](const IslandList& l)
        {
            return l.count == 2 && l.secondWidth != openWidth && l.secondHeight != openHeight;
        });
        VERIFY_ARE_EQUAL(2u, list.count);
        VERIFY_IS_TRUE(list.secondIsWindowedPopupIsland, L"The resized popup keeps its island.");
        VERIFY_IS_LESS_THAN_OR_EQUAL(std::fabs((list.secondWidth - openWidth) - 80.0f), 1.0f);
        VERIFY_IS_LESS_THAN_OR_EQUAL(std::fabs((list.secondHeight - openHeight) + 30.0f), 1.0f);

        LOG_OUTPUT(L"(4) Closing the windowed popup removes its island.");
        VERIFY_IS_TRUE(SetPopupOpen(ih, scene->windowedPopup, false));
        list = ReadIslandsUntilCount(ih, scene, 1u);
        VERIFY_ARE_EQUAL(1u, list.count);
        VERIFY_IS_TRUE(list.firstIsMainIsland);

        LOG_OUTPUT(L"(5) Closing the constrained popup leaves the main island alone.");
        VERIFY_IS_TRUE(SetPopupOpen(ih, scene->constrainedPopup, false));
        list = ReadIslands(ih, scene);
        VERIFY_ARE_EQUAL(1u, list.count);
        VERIFY_IS_TRUE(list.firstIsMainIsland);

        LOG_OUTPUT(L"(6) A closed windowed popup that still plays an implicit hide animation keeps its island.");
        RunOnIsland(ih, [&]()
        {
            auto compositor = xaml_hosting::ElementCompositionPreview::GetElementVisual(scene->windowedChild)->Compositor;
            auto hide = compositor->CreateScalarKeyFrameAnimation();
            hide->InsertKeyFrame(1.0f, 0.0f);
            hide->Duration = wf::TimeSpan{ 600000000LL }; // 60 s: far longer than the checks below, which never wait for it.
            hide->Target = L"Opacity";
            xaml_hosting::ElementCompositionPreview::SetImplicitHideAnimation(scene->windowedChild, hide);
        });
        VERIFY_IS_TRUE(SetPopupOpen(ih, scene->windowedPopup, true));
        const float reopenedMinWidth = c_popupChildWidth + 80.0f;
        const float reopenedMinHeight = c_popupChildHeight - 30.0f;
        list = ReadIslandsUntilPopupSized(ih, scene, reopenedMinWidth, reopenedMinHeight);
        VERIFY_ARE_EQUAL(2u, list.count);
        VERIFY_IS_TRUE(list.secondIsWindowedPopupIsland);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(list.secondWidth, reopenedMinWidth);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(list.secondHeight, reopenedMinHeight);
        // Ensure at least two composition render frames commit windowedChild as visible so DCompTreeHost tracks its
        // effective visibility and plays the implicit hide animation when the popup closes.
        VERIFY_IS_TRUE(WaitForIslandRenderFrames(ih, 2), L"Reopened popup should render before testing implicit hide.");
        RunOnIsland(ih, [&]()
        {
            auto islands = ih->GetAllContentIslands();
            scene->popupIsland = islands->Size > 1 ? islands->GetAt(1) : nullptr;
        });
        VERIFY_IS_NOT_NULL(scene->popupIsland);

        VERIFY_IS_TRUE(SetPopupOpen(ih, scene->windowedPopup, false), L"Closed is raised while the popup still hides.");
        bool stillOpen = true;
        unsigned int hidingCount = 0;
        bool hidingFirstIsMain = false;
        bool hidingSecondIsPopupIsland = false;
        RunOnIsland(ih, [&]()
        {
            stillOpen = scene->windowedPopup->IsOpen;
            auto islands = ih->GetAllContentIslands();
            hidingCount = islands->Size;
            hidingFirstIsMain = hidingCount > 0 && ControlHelper::AreSameObject(islands->GetAt(0), scene->mainIsland);
            hidingSecondIsPopupIsland = hidingCount > 1 && ControlHelper::AreSameObject(islands->GetAt(1), scene->popupIsland);
        });
        LOG_OUTPUT(L"Hiding: IsOpen %d, islands %u (first is main: %d, second is popup's: %d)", stillOpen, hidingCount, hidingFirstIsMain,
            hidingSecondIsPopupIsland);
        VERIFY_IS_FALSE(stillOpen);
        VERIFY_ARE_EQUAL(2u, hidingCount, L"The hiding popup's island is still enumerated.");
        VERIFY_IS_TRUE(hidingFirstIsMain);
        VERIFY_IS_TRUE(hidingSecondIsPopupIsland);

        LOG_OUTPUT(L"(6b) Reopening cancels the hide; closed without a hide animation, the popup's island goes away.");
        RunOnIsland(ih, [&]() { xaml_hosting::ElementCompositionPreview::SetImplicitHideAnimation(scene->windowedChild, nullptr); });
        VERIFY_IS_TRUE(SetPopupOpen(ih, scene->windowedPopup, true));
        VERIFY_IS_TRUE(SetPopupOpen(ih, scene->windowedPopup, false));
        list = ReadIslandsUntilCount(ih, scene, 1u);
        VERIFY_ARE_EQUAL(1u, list.count);
        VERIFY_IS_TRUE(list.firstIsMainIsland);
    }

    void ContentIslandEnumerationIntegrationTests::IslandAndBridgeResolveToHostingWindows()
    {
        // TestServices is unavailable in Win32Explicit; the IslandHelper shuts its own UI thread and Xaml down.
        TestCleanupWrapper cleanup([]() {});

        const HRESULT apartment = ::RoInitialize(RO_INIT_MULTITHREADED);
        VERIFY_SUCCEEDED(apartment);
        auto uninitialize = wil::scope_exit([]() { ::RoUninitialize(); });

        IslandHelper^ ih = CreateIslandHost(m_windowClassAtom);
        auto scene = std::make_shared<PopupScene>();
        auto release = wil::scope_exit([&]() { ReleaseIslandHost(ih, scene); });
        LoadPopupScene(ih, scene);

        VERIFY_IS_TRUE(SetPopupOpen(ih, scene->constrainedPopup, true));
        VERIFY_IS_TRUE(SetPopupOpen(ih, scene->windowedPopup, true));
        VERIFY_ARE_EQUAL(2u, ReadIslandsUntilPopupSized(ih, scene, c_popupChildWidth, c_popupChildHeight).count);

        Resolution inMain, inPopup, inPopupNotFollowed, inConstrained, detached;
        HWND mainRoot = nullptr;
        bool popupWindowVisible = false;
        RECT popupRect = {};
        double scale = 0;
        RunOnIsland(ih, [&]()
        {
            Platform::Object^ popupIsland = nullptr;
            auto islands = ih->GetAllContentIslands();
            if (islands->Size > 1)
            {
                popupIsland = islands->GetAt(1);
            }
            scale = scene->button->XamlRoot->RasterizationScale;

            inMain = Resolve(ih, scene, scene->button, false /* followPopups */, popupIsland);
            inPopup = Resolve(ih, scene, scene->windowedText, true /* followPopups */, popupIsland);
            inPopupNotFollowed = Resolve(ih, scene, scene->windowedText, false /* followPopups */, popupIsland);
            inConstrained = Resolve(ih, scene, scene->constrainedChild, true /* followPopups */, popupIsland);
            detached = Resolve(ih, scene, ref new xaml_controls::Border(), true /* followPopups */, popupIsland);

            mainRoot = inMain.bridgeWindow ? ::GetAncestor(inMain.bridgeWindow, GA_ROOT) : nullptr;
            if (inPopup.bridgeWindow)
            {
                popupWindowVisible = ::IsWindowVisible(inPopup.bridgeWindow) != FALSE;
                ::GetWindowRect(inPopup.bridgeWindow, &popupRect);
            }
        });

        LOG_OUTPUT(L"(a) An element in the main tree resolves to the DesktopWindowXamlSource's island and SiteBridge.");
        VERIFY_IS_TRUE(inMain.islandIsMain);
        VERIFY_IS_TRUE(inMain.bridgeIsMain, L"The bridge is DesktopWindowXamlSource.SiteBridge.");
        VERIFY_IS_TRUE(inMain.isChildSiteBridge);
        VERIFY_IS_FALSE(inMain.isPopupWindowBridge);
        VERIFY_IS_TRUE(HasHostWindowClass(mainRoot), L"The bridge's window lives in the test's host window.");

        LOG_OUTPUT(L"(b) Windowed popup content resolves to the popup's island and its own top-level window.");
        LOG_OUTPUT(L"Popup window %d x %d, island %.2f x %.2f at scale %.3f, visible %d", popupRect.right - popupRect.left, popupRect.bottom - popupRect.top,
            inPopup.islandWidth, inPopup.islandHeight, scale, popupWindowVisible);
        VERIFY_IS_TRUE(inPopup.hasIsland && inPopup.hasBridge);
        VERIFY_IS_FALSE(inPopup.islandIsMain);
        VERIFY_IS_TRUE(inPopup.islandIsPopupIsland);
        VERIFY_IS_FALSE(inPopup.bridgeIsMain);
        VERIFY_IS_TRUE(inPopup.isPopupWindowBridge);
        VERIFY_IS_FALSE(inPopup.isChildSiteBridge);
        VERIFY_IS_NOT_NULL(inPopup.bridgeWindow);
        VERIFY_IS_TRUE(popupWindowVisible);
        VERIFY_ARE_EQUAL(inPopup.bridgeWindow, ::GetAncestor(inPopup.bridgeWindow, GA_ROOT), L"The popup window is top-level.");
        VERIFY_ARE_NOT_EQUAL(mainRoot, inPopup.bridgeWindow);
        // The window hosts the popup's island (which may add a gutter around the child): same size, in physical pixels.
        VERIFY_IS_GREATER_THAN_OR_EQUAL(inPopup.islandWidth, c_popupChildWidth);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(inPopup.islandHeight, c_popupChildHeight);
        VERIFY_IS_LESS_THAN_OR_EQUAL(std::fabs((popupRect.right - popupRect.left) - inPopup.islandWidth * scale), 1.0);
        VERIFY_IS_LESS_THAN_OR_EQUAL(std::fabs((popupRect.bottom - popupRect.top) - inPopup.islandHeight * scale), 1.0);

        LOG_OUTPUT(L"(c) Without following popups, the same element resolves to the main island and bridge.");
        VERIFY_IS_TRUE(inPopupNotFollowed.islandIsMain);
        VERIFY_IS_TRUE(inPopupNotFollowed.bridgeIsMain);

        LOG_OUTPUT(L"(d) Non-windowed popup content resolves to the main island and bridge.");
        VERIFY_IS_TRUE(inConstrained.islandIsMain);
        VERIFY_IS_TRUE(inConstrained.bridgeIsMain);

        LOG_OUTPUT(L"(e) An element outside any tree resolves to nothing.");
        VERIFY_IS_FALSE(detached.hasIsland);
        VERIFY_IS_FALSE(detached.hasBridge);

        LOG_OUTPUT(L"(f) Closing the windowed popup hides its window.");
        VERIFY_IS_TRUE(SetPopupOpen(ih, scene->windowedPopup, false));
        bool stillVisible = true;
        for (int attempt = 0; attempt < 20 && stillVisible; ++attempt)
        {
            RunOnIsland(ih, [&]() { stillVisible = ::IsWindow(inPopup.bridgeWindow) && ::IsWindowVisible(inPopup.bridgeWindow); });
            if (stillVisible)
            {
                ::Sleep(100);
            }
        }
        VERIFY_IS_FALSE(stillVisible);
    }

    void ContentIslandEnumerationIntegrationTests::XamlIslandWindowedPopupResolvesToDesktopPopupBridge()
    {
        // TestServices is unavailable in Win32Explicit; the IslandHelper shuts its own UI thread and Xaml down.
        TestCleanupWrapper cleanup([]() {});

        const HRESULT apartment = ::RoInitialize(RO_INIT_MULTITHREADED);
        VERIFY_SUCCEEDED(apartment);
        auto uninitialize = wil::scope_exit([]() { ::RoUninitialize(); });

        IslandHelper^ ih = CreateIslandHost(m_windowClassAtom);
        auto scene = std::make_shared<PopupScene>();
        auto release = wil::scope_exit([&]() { ReleaseIslandHost(ih, scene); });
        LoadPopupScene(ih, scene);

        // A XamlIsland (no desktop child bridge of its own) connected under the DesktopWindowXamlSource's island.
        struct HostedIsland
        {
            Microsoft::UI::Content::ChildSiteLink^ link;
            xaml::XamlIsland^ island;
            xaml_primitives::Popup^ popup;
            xaml_controls::TextBlock^ popupText;
        };
        auto hosted = std::make_shared<HostedIsland>();
        auto releaseHosted = wil::scope_exit([&ih, hosted]()
        {
            try
            {
                RunOnIsland(ih, [hosted]()
                {
                    try
                    {
                        if (hosted->popup)
                        {
                            hosted->popup->IsOpen = false;
                        }
                    }
                    catch (...)
                    {
                    }
                    Microsoft::WRL::ComPtr<ABI::Windows::Foundation::IClosable> closable;
                    if (hosted->link && SUCCEEDED(reinterpret_cast<IInspectable*>(hosted->link)->QueryInterface(IID_PPV_ARGS(&closable))))
                    {
                        closable->Close();
                    }
                    *hosted = HostedIsland{};
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: releasing the XamlIsland failed.");
            }
        });

        RunOnIsland(ih, [&]()
        {
            auto host = scene->islandHost;
            auto visual = safe_cast<Microsoft::UI::Composition::ContainerVisual^>(xaml_hosting::ElementCompositionPreview::GetElementVisual(host));
            hosted->link = Microsoft::UI::Content::ChildSiteLink::Create(host->XamlRoot->ContentIsland, visual);
            hosted->island = ref new xaml::XamlIsland();
            hosted->link->Connect(hosted->island->ContentIsland);
            hosted->link->ActualSize = host->ActualSize;
            auto root = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(
                LR"(<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                        <Popup x:Name='IslandPopup' ShouldConstrainToRootBounds='False' HorizontalOffset='11' VerticalOffset='23'>
                            <Border Width='120' Height='80' Background='Green'><TextBlock x:Name='IslandPopupText' Text='I'/></Border>
                        </Popup>
                    </Grid>)"));
            hosted->popup = safe_cast<xaml_primitives::Popup^>(root->FindName(L"IslandPopup"));
            hosted->popupText = safe_cast<xaml_controls::TextBlock^>(root->FindName(L"IslandPopupText"));
            hosted->island->Content = root;
        });
        VERIFY_IS_TRUE(WaitForIslandIdle(ih));
        VERIFY_IS_NOT_NULL(hosted->popup);
        VERIFY_IS_NOT_NULL(hosted->popupText);
        VERIFY_IS_TRUE(SetPopupOpen(ih, hosted->popup, true));

        // Bridge requests are only made for the windowed popup's content: they resolve at the popup, before reaching
        // the XamlIsland's root, which has no desktop bridge to report.
        // Like OpenWindowedPopupsAddContentIslands, the popup island can appear visible at 0x0 before the layout/render
        // walk commits its first non-zero size, so wait (bounded) for both visibility and island/window sizing.
        Resolution r;
        bool resolvedIsXamlIsland = true;
        bool visible = false;
        bool sized = false;
        RECT rect = {};
        double scale = 0;

        auto sizeChanged = std::make_shared<Event>();
        Microsoft::UI::Content::ContentIsland^ popupIsland = nullptr;
        wf::EventRegistrationToken stateChangedToken = {};
        auto isReady = [&](const Resolution& res, bool isVis, const RECT& wndRect, double currentScale)
        {
            return res.hasIsland && res.hasBridge && isVis &&
                res.islandWidth >= c_popupChildWidth && res.islandHeight >= c_popupChildHeight &&
                std::fabs((wndRect.right - wndRect.left) - res.islandWidth * currentScale) <= 1.0 &&
                std::fabs((wndRect.bottom - wndRect.top) - res.islandHeight * currentScale) <= 1.0;
        };

        auto readPopupState = [&]()
        {
            RunOnIsland(ih, [&]()
            {
                r = Resolve(ih, scene, hosted->popupText, true /* followPopups */, nullptr);
                Platform::Object^ island = nullptr;
                Platform::Object^ bridge = nullptr;
                ih->GetIslandAndBridge(hosted->popupText, true /* followPopups */, &island, &bridge);
                resolvedIsXamlIsland = ControlHelper::AreSameObject(island, hosted->island->ContentIsland);
                scale = hosted->popupText->XamlRoot->RasterizationScale;
                visible = r.bridgeWindow && ::IsWindowVisible(r.bridgeWindow);
                if (visible)
                {
                    ::GetWindowRect(r.bridgeWindow, &rect);
                }
                else
                {
                    rect = {};
                }
                if (popupIsland == nullptr && !r.islandIsMain && !resolvedIsXamlIsland)
                {
                    popupIsland = dynamic_cast<Microsoft::UI::Content::ContentIsland^>(island);
                    if (popupIsland != nullptr)
                    {
                        stateChangedToken = popupIsland->StateChanged +=
                            ref new wf::TypedEventHandler<Microsoft::UI::Content::ContentIsland^, Microsoft::UI::Content::ContentIslandStateChangedEventArgs^>(
                                [sizeChanged](Microsoft::UI::Content::ContentIsland^ ci, Microsoft::UI::Content::ContentIslandStateChangedEventArgs^ args)
                                {
                                    if (args->DidActualSizeChange &&
                                        ci->ActualSize.x >= c_popupChildWidth &&
                                        ci->ActualSize.y >= c_popupChildHeight)
                                    {
                                        sizeChanged->Set();
                                    }
                                });
                        if (popupIsland->ActualSize.x >= c_popupChildWidth &&
                            popupIsland->ActualSize.y >= c_popupChildHeight)
                        {
                            sizeChanged->Set();
                        }
                    }
                }
            });
            sized = isReady(r, visible, rect, scale);
        };

        auto detachStateChanged = wil::scope_exit([&]()
        {
            if (popupIsland != nullptr)
            {
                try
                {
                    RunOnIsland(ih, [&]()
                    {
                        popupIsland->StateChanged -= stateChangedToken;
                        popupIsland = nullptr;
                    });
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Cleanup: detaching popup island StateChanged failed.");
                }
            }
        });

        readPopupState();
        if (!sized && popupIsland != nullptr)
        {
            sizeChanged->WaitForNoThrow(std::chrono::milliseconds(5000));
            WaitForIslandIdle(ih);
            readPopupState();
        }
        for (int attempt = 0; attempt < 20 && !sized; ++attempt)
        {
            ::Sleep(100);
            WaitForIslandIdle(ih);
            readPopupState();
        }
        LOG_OUTPUT(L"XamlIsland popup: desktop popup bridge %d, popup window bridge %d, window %d x %d, island %.2f x %.2f",
            r.isDesktopPopupBridge, r.isPopupWindowBridge, rect.right - rect.left, rect.bottom - rect.top, r.islandWidth, r.islandHeight);

        VERIFY_IS_TRUE(r.hasIsland && r.hasBridge);
        VERIFY_IS_FALSE(r.islandIsMain);
        VERIFY_IS_FALSE(resolvedIsXamlIsland, L"The popup has an island of its own, not the XamlIsland's.");
        VERIFY_IS_TRUE(r.isDesktopPopupBridge);
        VERIFY_IS_FALSE(r.isPopupWindowBridge);
        VERIFY_IS_FALSE(r.isChildSiteBridge);
        VERIFY_IS_FALSE(r.bridgeIsMain);
        VERIFY_IS_TRUE(visible, L"The popup's window is visible.");
        VERIFY_ARE_EQUAL(r.bridgeWindow, ::GetAncestor(r.bridgeWindow, GA_ROOT), L"The popup window is top-level.");
        VERIFY_IS_GREATER_THAN_OR_EQUAL(r.islandWidth, c_popupChildWidth);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(r.islandHeight, c_popupChildHeight);
        VERIFY_IS_LESS_THAN_OR_EQUAL(std::fabs((rect.right - rect.left) - r.islandWidth * scale), 1.0);
        VERIFY_IS_LESS_THAN_OR_EQUAL(std::fabs((rect.bottom - rect.top) - r.islandHeight * scale), 1.0);
    }
} } } } } }