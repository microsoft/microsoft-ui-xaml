// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"

#include "GraphicsResourceCountersIntegrationTests.h"
#include "../ETW/Profiler/XamlProfilerTraceSession.h"
#include <XamlTailored.h>
#include <TestEvent.h>
#include <RenderingProbeTestHelpers.h>
#include "FileLoader.h"
#include <Microsoft.UI.Composition.h>
#include <WindowsNumerics.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <Microsoft.UI.Xaml.media.dxinterop.h>
#include <atomic>
#include <vector>

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Common::RenderingProbe;
using namespace Microsoft::UI::Xaml::Tests::Tools::ETW::Profiler;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Tools {
    namespace XamlDiagnostics {

        namespace
        {
            // Graphics resource slots of XamlResourceSnapshot.Resources (persisted indices).
            enum Slot : UINT32
            {
                ContainerVisual = 0,
                SpriteVisual = 1,
                LayerVisual = 2,
                ShapeVisual = 3,
                VisualSurface = 4,
                ColorBrush = 5,
                SurfaceBrush = 6,
                DCompSurfaceWrapper = 17,
                D2DSolidColorBrushWrapper = 18,
                D2DBitmapBrushWrapper = 19,
                D2DLinearGradientBrushWrapper = 20,
                SlotCount = 25,
            };

            // Kinds from DCompSurfaceWrapper on are created and destroyed (they have a lifetime); the others are only created.
            bool HasLifetime(UINT32 slot)
            {
                return slot >= DCompSurfaceWrapper;
            }

            // GetResourceSnapshot reads each counter with an independent atomic load (RenderingResourceDiagnostics::
            // TryGetSnapshot), so a resource created or destroyed during the read can leave one snapshot inconsistent.
            // Re-read (bounded) until two consecutive snapshots agree, so that the exact checks below see a settled state.
            XamlResourceSnapshot TakeSnapshot(IXamlDiagnosticsTap* tap, const wchar_t* label)
            {
                XamlResourceSnapshot snapshot{};
                VERIFY_SUCCEEDED(tap->GetResourceSnapShot(&snapshot));
                bool stable = false;
                for (int attempt = 0; attempt < 50 && !stable; ++attempt)
                {
                    XamlResourceSnapshot next{};
                    VERIFY_SUCCEEDED(tap->GetResourceSnapShot(&next));
                    stable = (memcmp(snapshot.Resources, next.Resources, sizeof(snapshot.Resources)) == 0);
                    if (!stable)
                    {
                        snapshot = next;
                        Sleep(20);
                    }
                }
                LOG_OUTPUT(L"%s: %s snapshot", label, stable ? L"stable" : L"still changing");
                for (UINT32 slot = 0; slot < SlotCount; ++slot)
                {
                    const auto& r = snapshot.Resources[slot];
                    if (r.TotalCreated != 0 || r.TotalDestroyed != 0 || r.LiveCount != 0)
                    {
                        LOG_OUTPUT(L"%s: slot %u created %I64u destroyed %I64u live %I64u", label, slot, r.TotalCreated, r.TotalDestroyed, r.LiveCount);
                    }
                }
                return snapshot;
            }

            // Counters only grow; kinds without a lifetime never report destroyed or live resources, and kinds with a
            // lifetime report the created resources that were not destroyed as live.
            void VerifyConsistent(const XamlResourceSnapshot& before, const XamlResourceSnapshot& after)
            {
                for (UINT32 slot = 0; slot < SlotCount; ++slot)
                {
                    const auto& b = before.Resources[slot];
                    const auto& a = after.Resources[slot];
                    VERIFY_IS_GREATER_THAN_OR_EQUAL(a.TotalCreated, b.TotalCreated);
                    VERIFY_IS_GREATER_THAN_OR_EQUAL(a.TotalDestroyed, b.TotalDestroyed);
                    if (!HasLifetime(slot))
                    {
                        VERIFY_ARE_EQUAL(0ULL, a.TotalDestroyed);
                        VERIFY_ARE_EQUAL(0ULL, a.LiveCount);
                    }
                    else
                    {
                        VERIFY_ARE_EQUAL(a.TotalCreated, a.TotalDestroyed + a.LiveCount);
                    }
                }
            }

            // Created resources of slot between two snapshots; VerifyConsistent(before, after) checks first that the
            // counter did not decrease.
            UINT64 Delta(const XamlResourceSnapshot& before, const XamlResourceSnapshot& after, UINT32 slot)
            {
                return after.Resources[slot].TotalCreated - before.Resources[slot].TotalCreated;
            }

            size_t CountEvents(const std::vector<ProfilerEvent>& events, const wchar_t* name)
            {
                size_t count = 0;
                for (const auto& e : events)
                {
                    count += (e.name == name) ? 1 : 0;
                }
                return count;
            }

            template <typename TRelease>
            void ReleaseOnUIThreadNoThrow(TRelease release)
            {
                try
                {
                    RunOnUIThread(release);
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Releasing test objects on the UI thread failed.");
                }
            }

            // Whether popup is among the open popups of the XamlRoot of root (identity compared through IUnknown).
            bool IsListedOpen(Primitives::Popup^ popup, UIElement^ root)
            {
                bool listed = false;
                VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
                {
                    Microsoft::WRL::ComPtr<IUnknown> ours;
                    reinterpret_cast<IUnknown*>(popup)->QueryInterface(IID_PPV_ARGS(&ours));
                    auto openPopups = Media::VisualTreeHelper::GetOpenPopupsForXamlRoot(root->XamlRoot);
                    for (unsigned int i = 0; i < openPopups->Size; ++i)
                    {
                        Microsoft::WRL::ComPtr<IUnknown> candidate;
                        reinterpret_cast<IUnknown*>(openPopups->GetAt(i))->QueryInterface(IID_PPV_ARGS(&candidate));
                        listed = listed || (candidate.Get() == ours.Get());
                    }
                }));
                return listed;
            }

            // Completion of one RenderAsync call; shared by value with its handler, which also keeps the bitmap alive.
            struct RenderRequest
            {
                Media::Imaging::RenderTargetBitmap^ bitmap = nullptr;
                std::shared_ptr<Event> done = std::make_shared<Event>();
                std::atomic<HRESULT> hr{ E_PENDING };
            };

            // Captures element with a RenderTargetBitmap and returns the BGRA pixel at its center (0 if the capture failed).
            // The capture state is shared by value with the completion handlers, so the bitmap stays alive until both
            // operations completed; it is released on the UI thread.
            uint32_t CaptureCenterPixel(UIElement^ element)
            {
                struct Capture
                {
                    Media::Imaging::RenderTargetBitmap^ bitmap = nullptr;
                    std::shared_ptr<Event> done = std::make_shared<Event>();
                    std::atomic<HRESULT> hr{ E_PENDING };
                    std::atomic<uint32_t> pixel{ 0 };
                };
                auto capture = std::make_shared<Capture>();
                RunOnUIThread([capture, element]()
                {
                    try
                    {
                        capture->bitmap = ref new Media::Imaging::RenderTargetBitmap();
                        capture->bitmap->RenderAsync(element)->Completed = ref new wf::AsyncActionCompletedHandler([capture](wf::IAsyncAction^ action, wf::AsyncStatus status)
                        {
                            if (status != wf::AsyncStatus::Completed)
                            {
                                capture->hr = (status == wf::AsyncStatus::Error) ? action->ErrorCode.Value : E_ABORT;
                                capture->done->Set();
                                return;
                            }
                            try
                            {
                                const int width = capture->bitmap->PixelWidth;
                                const int height = capture->bitmap->PixelHeight;
                                capture->bitmap->GetPixelsAsync()->Completed = ref new wf::AsyncOperationCompletedHandler<::Windows::Storage::Streams::IBuffer^>(
                                    [capture, width, height](wf::IAsyncOperation<::Windows::Storage::Streams::IBuffer^>^ operation, wf::AsyncStatus pixelsStatus)
                                {
                                    HRESULT hr = (pixelsStatus == wf::AsyncStatus::Error) ? operation->ErrorCode.Value : E_ABORT;
                                    if (pixelsStatus == wf::AsyncStatus::Completed)
                                    {
                                        try
                                        {
                                            auto buffer = operation->GetResults();
                                            BYTE* bytes = GetBufferBytes(buffer);
                                            const size_t offset = (static_cast<size_t>(height / 2) * width + width / 2) * 4;
                                            hr = E_BOUNDS;
                                            if (bytes != nullptr && width > 0 && height > 0 && offset + 4 <= buffer->Length)
                                            {
                                                uint32_t value = 0;
                                                memcpy(&value, bytes + offset, sizeof(value));
                                                capture->pixel = value;
                                                hr = S_OK;
                                            }
                                        }
                                        catch (Platform::Exception^ e)
                                        {
                                            hr = e->HResult;
                                        }
                                    }
                                    capture->hr = hr;
                                    capture->done->Set();
                                });
                            }
                            catch (Platform::Exception^ e)
                            {
                                capture->hr = e->HResult;
                                capture->done->Set();
                            }
                        });
                    }
                    catch (Platform::Exception^ e)
                    {
                        capture->hr = e->HResult;
                        capture->done->Set();
                    }
                });
                const bool completed = capture->done->WaitForNoThrow(std::chrono::milliseconds(15000));
                if (completed)
                {
                    ReleaseOnUIThreadNoThrow([capture]() { capture->bitmap = nullptr; });
                }
                LOG_OUTPUT(L"Capture %s: 0x%08x, center pixel %08x", completed ? L"completed" : L"timed out", static_cast<HRESULT>(capture->hr), capture->pixel.load());
                VERIFY_IS_TRUE(completed);
                VERIFY_ARE_EQUAL(S_OK, static_cast<HRESULT>(capture->hr));
                return capture->pixel;
            }
        }

        bool GraphicsResourceCountersIntegrationTests::ClassSetup()
        {
            CommonTestSetupHelper::CommonTestClassSetup();
            return true;
        }

        bool GraphicsResourceCountersIntegrationTests::ClassCleanup()
        {
            return true;
        }

        bool GraphicsResourceCountersIntegrationTests::TestSetup()
        {
            TestServices::WindowHelper->InitializeXaml();
            return EnsureTapLoaded();
        }

        bool GraphicsResourceCountersIntegrationTests::TestCleanup()
        {
            TestServices::WindowHelper->ShutdownXaml();
            TestServices::WindowHelper->VerifyTestCleanup();
            return true;
        }

        void GraphicsResourceCountersIntegrationTests::SnapshotCountsCompositionResourcesCreatedWhileProfilerEnabled()
        {
            TestCleanupWrapper cleanup;

            Canvas^ root = nullptr;
            Border^ shadowed = nullptr;
            ScrollViewer^ scrollViewer = nullptr;
            auto releaseRoot = wil::scope_exit([&]() { ReleaseOnUIThreadNoThrow([&]() { root = nullptr; shadowed = nullptr; scrollViewer = nullptr; }); });
            VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
            {
                root = ref new Canvas();
                root->Width = 400;
                root->Height = 300;
                TestServices::WindowHelper->WindowContent = root;
            }));
            TestServices::WindowHelper->WaitForIdle();

            auto render = std::make_shared<RenderRequest>();
            // The bitmap is released on the UI thread once its render is no longer pending.
            auto releaseRender = wil::scope_exit([render]()
            {
                if (render->hr != E_PENDING)
                {
                    ReleaseOnUIThreadNoThrow([render]() { render->bitmap = nullptr; });
                }
            });
            std::vector<ProfilerEvent> events;
            XamlResourceSnapshot start{};
            XamlResourceSnapshot unshadowed{};
            XamlResourceSnapshot shadowedSnapshot{};
            XamlResourceSnapshot scene{};
            {
                // All profiler events: the graphics resource events and the visual tree events of the removal below.
                XamlProfilerTraceSession session(L"");
                session.Start();
                start = TakeSnapshot(m_tap.Get(), L"start");

                // Shadows of the same elevation and size share their visuals, also with an earlier run in the same process. All
                // elevations from 128 on count as the same one, so the steps are small.
                static unsigned int s_runCount = 0;
                const float shadowElevation = 27.0f + 0.25f * static_cast<float>(s_runCount++);

                VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
                {
                    // A drop shadow: Translation Z plus a ThemeShadow (set below, after a first frame without it). The odd
                    // elevation and size give it a recipe of its own.
                    shadowed = ref new Border();
                    shadowed->Width = 37;
                    shadowed->Height = 23;
                    shadowed->Background = ref new Media::SolidColorBrush(::Windows::UI::Color{ 255, 0, 128, 0 });
                    ::Windows::Foundation::Numerics::float3 elevation;
                    elevation.x = 0;
                    elevation.y = 0;
                    elevation.z = shadowElevation;
                    shadowed->Translation = elevation;
                    Canvas::SetLeft(shadowed, 20);
                    Canvas::SetTop(shadowed, 20);
                    root->Children->Append(shadowed);

                    // A ScrollViewer with content to scroll.
                    scrollViewer = ref new ScrollViewer();
                    scrollViewer->Width = 100;
                    scrollViewer->Height = 100;
                    auto content = ref new Border();
                    content->Width = 100;
                    content->Height = 600;
                    content->Background = ref new Media::SolidColorBrush(::Windows::UI::Color{ 255, 0, 0, 255 });
                    scrollViewer->Content = content;
                    Canvas::SetLeft(scrollViewer, 200);
                    root->Children->Append(scrollViewer);
                }));
                TestServices::WindowHelper->WaitForIdle();
                unshadowed = TakeSnapshot(m_tap.Get(), L"without the shadow");

                VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]() { shadowed->Shadow = ref new Media::ThemeShadow(); }));
                TestServices::WindowHelper->WaitForIdle();
                shadowedSnapshot = TakeSnapshot(m_tap.Get(), L"with the shadow");

                VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
                {
                    render->bitmap = ref new Media::Imaging::RenderTargetBitmap();
                    try
                    {
                        render->bitmap->RenderAsync(root)->Completed = ref new wf::AsyncActionCompletedHandler([render](wf::IAsyncAction^ action, wf::AsyncStatus status)
                        {
                            render->hr = (status == wf::AsyncStatus::Completed) ? S_OK : (status == wf::AsyncStatus::Error ? action->ErrorCode.Value : E_ABORT);
                            render->done->Set();
                        });
                    }
                    catch (Platform::Exception^ e)
                    {
                        render->hr = e->HResult;
                        render->done->Set();
                    }
                }));
                VERIFY_IS_TRUE(render->done->WaitForNoThrow(std::chrono::milliseconds(15000)));
                VERIFY_ARE_EQUAL(S_OK, static_cast<HRESULT>(render->hr));
                TestServices::WindowHelper->WaitForIdle();

                scene = TakeSnapshot(m_tap.Get(), L"scene");

                // Removing the ScrollViewer removes its visuals (including the hit-test visual of its scrollable content).
                VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
                {
                    unsigned int index = 0;
                    if (root->Children->IndexOf(scrollViewer, &index))
                    {
                        root->Children->RemoveAt(index);
                    }
                }));
                TestServices::WindowHelper->WaitForIdle();
                events = session.StopAndCollect();
            }
            const XamlResourceSnapshot stopped = TakeSnapshot(m_tap.Get(), L"after the provider was disabled");

            VerifyConsistent(start, unshadowed);
            VerifyConsistent(unshadowed, shadowedSnapshot);
            VerifyConsistent(shadowedSnapshot, scene);
            VerifyConsistent(start, scene);
            UINT64 createdDelta = 0;
            for (UINT32 slot = 0; slot < SlotCount; ++slot)
            {
                createdDelta += Delta(start, scene, slot);
            }
            LOG_OUTPUT(L"Created while enabled: %I64u; GraphicsResourceCreated events: %Iu", createdDelta, CountEvents(events, L"GraphicsResourceCreated"));

            // The drop shadow is a layer visual per shadow over a shape visual, drawn into a visual surface through a
            // surface brush; the comp nodes and the capture add container visuals, the shadow a sprite visual and a color brush.
            for (UINT32 slot : { ContainerVisual, SpriteVisual, LayerVisual, ShapeVisual, VisualSurface, ColorBrush, SurfaceBrush })
            {
                LOG_OUTPUT(L"Slot %u created %I64u", slot, Delta(start, scene, slot));
                VERIFY_IS_GREATER_THAN_OR_EQUAL(Delta(start, scene, slot), 1ULL);
            }
            // Adding the shadow draws it into a visual surface, which it shows through a surface brush of its own.
            LOG_OUTPUT(L"Adding the shadow created %I64u visual surface(s) and %I64u surface brush(es)", Delta(unshadowed, shadowedSnapshot, VisualSurface), Delta(unshadowed, shadowedSnapshot, SurfaceBrush));
            VERIFY_IS_GREATER_THAN_OR_EQUAL(Delta(unshadowed, shadowedSnapshot, VisualSurface), 1ULL);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(Delta(unshadowed, shadowedSnapshot, SurfaceBrush), Delta(unshadowed, shadowedSnapshot, VisualSurface));
            // Each counted creation also writes a GraphicsResourceCreated event while the provider is enabled.
            VERIFY_IS_GREATER_THAN_OR_EQUAL(static_cast<UINT64>(CountEvents(events, L"GraphicsResourceCreated")), createdDelta);
            // Removing the ScrollViewer while the provider was enabled wrote visual removal events.
            LOG_OUTPUT(L"WucVisualChildRemoved events: %Iu", CountEvents(events, L"WucVisualChildRemoved"));
            VERIFY_IS_GREATER_THAN_OR_EQUAL(CountEvents(events, L"WucVisualChildRemoved"), static_cast<size_t>(1));

            // Disabled: the counters are not reported.
            for (UINT32 slot = 0; slot < SlotCount; ++slot)
            {
                VERIFY_ARE_EQUAL(0ULL, stopped.Resources[slot].TotalCreated);
                VERIFY_ARE_EQUAL(0ULL, stopped.Resources[slot].TotalDestroyed);
                VERIFY_ARE_EQUAL(0ULL, stopped.Resources[slot].LiveCount);
            }
        }

        void GraphicsResourceCountersIntegrationTests::SnapshotTracksLiveAndDestroyedSurfaceWrappers()
        {
            TestCleanupWrapper cleanup;

            StackPanel^ panel = nullptr;
            auto releasePanel = wil::scope_exit([&]() { ReleaseOnUIThreadNoThrow([&]() { panel = nullptr; }); });
            VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
            {
                panel = ref new StackPanel();
                TestServices::WindowHelper->WindowContent = panel;
            }));
            TestServices::WindowHelper->WaitForIdle();

            const UINT64 imageCount = 3;
            std::vector<ProfilerEvent> events;
            XamlResourceSnapshot start{};
            XamlResourceSnapshot shown{};
            XamlResourceSnapshot released{};
            {
                XamlProfilerTraceSession session(L"GraphicsResource");
                session.Start();
                start = TakeSnapshot(m_tap.Get(), L"start");

                VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
                {
                    for (int i = 0; i < static_cast<int>(imageCount); ++i)
                    {
                        auto image = ref new Image();
                        image->Stretch = Media::Stretch::None;
                        image->Source = ref new Media::Imaging::WriteableBitmap(16 + i, 8);
                        panel->Children->Append(image);
                    }
                }));
                TestServices::WindowHelper->WaitForIdle();
                shown = TakeSnapshot(m_tap.Get(), L"shown");

                VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]() { panel->Children->Clear(); }));
                // Surfaces are released when the images' render data is gone; wait (bounded) until they are counted.
                const ULONGLONG begin = GetTickCount64();
                do
                {
                    TestServices::WindowHelper->WaitForIdle();
                    released = TakeSnapshot(m_tap.Get(), L"released");
                } while (released.Resources[DCompSurfaceWrapper].TotalDestroyed < shown.Resources[DCompSurfaceWrapper].TotalDestroyed + imageCount &&
                         GetTickCount64() - begin < 10000);
                events = session.StopAndCollect();
            }

            VerifyConsistent(start, shown);
            VerifyConsistent(shown, released);
            const auto& s0 = start.Resources[DCompSurfaceWrapper];
            const auto& s1 = shown.Resources[DCompSurfaceWrapper];
            const auto& s2 = released.Resources[DCompSurfaceWrapper];
            LOG_OUTPUT(L"DComp surface wrappers: created %I64u -> %I64u -> %I64u, destroyed %I64u -> %I64u -> %I64u, live %I64u -> %I64u -> %I64u",
                s0.TotalCreated, s1.TotalCreated, s2.TotalCreated, s0.TotalDestroyed, s1.TotalDestroyed, s2.TotalDestroyed, s0.LiveCount, s1.LiveCount, s2.LiveCount);

            // Each shown image has a surface of its own.
            VERIFY_IS_GREATER_THAN_OR_EQUAL(s1.TotalCreated, s0.TotalCreated + imageCount);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(s1.LiveCount, s0.LiveCount + imageCount);
            // Released surfaces are counted as destroyed and are no longer live.
            VERIFY_IS_GREATER_THAN_OR_EQUAL(s2.TotalDestroyed, s1.TotalDestroyed + imageCount);
            VERIFY_ARE_EQUAL(s2.TotalCreated, s2.TotalDestroyed + s2.LiveCount);

            const size_t destroyedEvents = CountEvents(events, L"GraphicsResourceDestroyed");
            LOG_OUTPUT(L"GraphicsResourceDestroyed events: %Iu", destroyedEvents);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(s0.TotalDestroyed + destroyedEvents, s2.TotalDestroyed);
        }

        void GraphicsResourceCountersIntegrationTests::SnapshotCountsSwapChainPanelSurfaceBrushWhileProfilerEnabled()
        {
            TestCleanupWrapper cleanup;

            // A composition swap chain on a hardware device, or on WARP where there is no hardware device.
            Microsoft::WRL::ComPtr<ID3D11Device> device;
            HRESULT deviceHr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, nullptr);
            if (FAILED(deviceHr))
            {
                LOG_OUTPUT(L"No hardware D3D11 device (0x%08x); using WARP.", deviceHr);
                VERIFY_SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                    nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, nullptr));
            }
            Microsoft::WRL::ComPtr<IDXGIDevice> dxgiDevice;
            VERIFY_SUCCEEDED(device.As(&dxgiDevice));
            Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
            VERIFY_SUCCEEDED(dxgiDevice->GetAdapter(&adapter));
            Microsoft::WRL::ComPtr<IDXGIFactory2> factory;
            VERIFY_SUCCEEDED(adapter->GetParent(IID_PPV_ARGS(&factory)));
            DXGI_SWAP_CHAIN_DESC1 desc{};
            desc.Width = 64;
            desc.Height = 48;
            desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            desc.SampleDesc.Count = 1;
            desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
            desc.BufferCount = 2;
            desc.Scaling = DXGI_SCALING_STRETCH;
            desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
            desc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
            Microsoft::WRL::ComPtr<IDXGISwapChain1> swapChain;
            VERIFY_SUCCEEDED(factory->CreateSwapChainForComposition(device.Get(), &desc, nullptr, &swapChain));

            Grid^ root = nullptr;
            SwapChainPanel^ panel = nullptr;
            auto releasePanel = wil::scope_exit([&]()
            {
                ReleaseOnUIThreadNoThrow([&]()
                {
                    if (panel != nullptr)
                    {
                        Microsoft::WRL::ComPtr<ISwapChainPanelNative> native;
                        if (SUCCEEDED(reinterpret_cast<IUnknown*>(panel)->QueryInterface(IID_PPV_ARGS(&native))))
                        {
                            native->SetSwapChain(nullptr);
                        }
                    }
                    panel = nullptr;
                    root = nullptr;
                });
            });
            VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
            {
                root = ref new Grid();
                panel = ref new SwapChainPanel();
                panel->Width = 64;
                panel->Height = 48;
                root->Children->Append(panel);
                TestServices::WindowHelper->WindowContent = root;
            }));
            TestServices::WindowHelper->WaitForIdle();

            XamlResourceSnapshot before{};
            XamlResourceSnapshot after{};
            HRESULT setHr = E_PENDING;
            {
                XamlProfilerTraceSession session(L"GraphicsResource");
                session.Start();
                TestServices::WindowHelper->WaitForIdle();
                before = TakeSnapshot(m_tap.Get(), L"panel without a swap chain");

                RunOnUIThread([&]()
                {
                    Microsoft::WRL::ComPtr<ISwapChainPanelNative> native;
                    setHr = reinterpret_cast<IUnknown*>(panel)->QueryInterface(IID_PPV_ARGS(&native));
                    if (SUCCEEDED(setHr))
                    {
                        setHr = native->SetSwapChain(swapChain.Get());
                    }
                });
                VERIFY_ARE_EQUAL(S_OK, setHr);
                TestServices::WindowHelper->WaitForIdle();
                after = TakeSnapshot(m_tap.Get(), L"panel with a swap chain");
                session.StopAndCollect();
            }

            VerifyConsistent(before, after);
            LOG_OUTPUT(L"Setting the swap chain created %I64u surface brush(es) and %I64u color brush(es)",
                Delta(before, after, SurfaceBrush), Delta(before, after, ColorBrush));
            // The swap chain is shown through a surface brush on the panel's swap chain visual; nothing in the frame needs a
            // color brush (a transparent color brush is only used for a panel without a swap chain or surface).
            VERIFY_IS_GREATER_THAN_OR_EQUAL(Delta(before, after, SurfaceBrush), 1ULL);
            VERIFY_ARE_EQUAL(0ULL, Delta(before, after, ColorBrush));
        }

        void GraphicsResourceCountersIntegrationTests::SnapshotTracksD2DBrushWrappersOfAlphaMasks()
        {
            TestCleanupWrapper cleanup;

            Canvas^ root = nullptr;
            std::vector<Microsoft::UI::Composition::CompositionBrush^> masks;
            auto releaseScene = wil::scope_exit([&]() { ReleaseOnUIThreadNoThrow([&]() { masks.clear(); root = nullptr; }); });
            VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
            {
                root = ref new Canvas();
                root->Width = 300;
                root->Height = 100;
                TestServices::WindowHelper->WindowContent = root;
            }));
            TestServices::WindowHelper->WaitForIdle();

            const UINT32 wrapperSlots[] = { D2DSolidColorBrushWrapper, D2DLinearGradientBrushWrapper, D2DBitmapBrushWrapper };
            XamlResourceSnapshot start{};
            XamlResourceSnapshot masked{};
            XamlResourceSnapshot released{};
            {
                XamlProfilerTraceSession session(L"GraphicsResource");
                session.Start();
                start = TakeSnapshot(m_tap.Get(), L"start");

                VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
                {
                    auto pixels = ref new Media::Imaging::WriteableBitmap(8, 8);
                    auto imageBrush = ref new Media::ImageBrush();
                    imageBrush->ImageSource = pixels;

                    auto gradient = ref new Media::LinearGradientBrush();
                    auto first = ref new Media::GradientStop();
                    first->Color = ::Windows::UI::Color{ 255, 255, 0, 0 };
                    first->Offset = 0;
                    auto last = ref new Media::GradientStop();
                    last->Color = ::Windows::UI::Color{ 255, 0, 0, 255 };
                    last->Offset = 1;
                    gradient->GradientStops->Append(first);
                    gradient->GradientStops->Append(last);

                    Media::Brush^ fills[] = { ref new Media::SolidColorBrush(::Windows::UI::Color{ 255, 0, 128, 0 }), gradient, imageBrush };
                    double left = 10;
                    for (auto fill : fills)
                    {
                        auto shape = ref new Shapes::Rectangle();
                        shape->Width = 40;
                        shape->Height = 30;
                        shape->Fill = fill;
                        Canvas::SetLeft(shape, left);
                        Canvas::SetTop(shape, 10);
                        left += 60;
                        root->Children->Append(shape);
                        masks.push_back(shape->GetAlphaMask());
                    }
                }));
                // The masks are rasterized when the shapes render.
                TestServices::WindowHelper->WaitForIdle();
                masked = TakeSnapshot(m_tap.Get(), L"masked");

                VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
                {
                    masks.clear();
                    root->Children->Clear();
                }));
                // Wait (bounded) until every wrapper created for the masks is counted as destroyed.
                auto allDestroyed = [&]()
                {
                    for (UINT32 slot : wrapperSlots)
                    {
                        if (released.Resources[slot].TotalDestroyed < start.Resources[slot].TotalDestroyed + Delta(start, masked, slot))
                        {
                            return false;
                        }
                    }
                    return true;
                };
                const ULONGLONG begin = GetTickCount64();
                do
                {
                    TestServices::WindowHelper->WaitForIdle();
                    released = TakeSnapshot(m_tap.Get(), L"released");
                } while (!allDestroyed() && GetTickCount64() - begin < 10000);
                session.StopAndCollect();
            }

            VerifyConsistent(start, masked);
            VerifyConsistent(masked, released);
            for (UINT32 slot : wrapperSlots)
            {
                const auto& s0 = start.Resources[slot];
                const auto& s1 = masked.Resources[slot];
                const auto& s2 = released.Resources[slot];
                LOG_OUTPUT(L"Slot %u: created %I64u -> %I64u -> %I64u, destroyed %I64u -> %I64u -> %I64u, live %I64u -> %I64u -> %I64u",
                    slot, s0.TotalCreated, s1.TotalCreated, s2.TotalCreated, s0.TotalDestroyed, s1.TotalDestroyed, s2.TotalDestroyed, s0.LiveCount, s1.LiveCount, s2.LiveCount);
                // Rasterizing the shape whose fill is of this kind created at least one wrapper of the kind ...
                VERIFY_IS_GREATER_THAN_OR_EQUAL(s1.TotalCreated, s0.TotalCreated + 1);
                // ... and every wrapper created while the masks were made is destroyed once the scene is released.
                VERIFY_IS_GREATER_THAN_OR_EQUAL(s2.TotalDestroyed, s0.TotalDestroyed + (s1.TotalCreated - s0.TotalCreated));
                VERIFY_IS_LESS_THAN_OR_EQUAL(s2.LiveCount, s0.LiveCount);
            }
        }

        void GraphicsResourceCountersIntegrationTests::SnapshotCountsD2DDeviceBrushRecreatedAfterDeviceLost()
        {
            TestCleanupWrapper cleanup;

            const UINT32 d2dSolidColorBrush = 13;
            Canvas^ root = nullptr;
            Shapes::Rectangle^ shape = nullptr;
            auto releaseScene = wil::scope_exit([&]() { ReleaseOnUIThreadNoThrow([&]() { shape = nullptr; root = nullptr; }); });
            VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
            {
                root = ref new Canvas();
                shape = ref new Shapes::Rectangle();
                shape->Width = 40;
                shape->Height = 30;
                shape->Fill = ref new Media::SolidColorBrush(::Windows::UI::Color{ 255, 0, 0, 255 });
                root->Children->Append(shape);
                TestServices::WindowHelper->WindowContent = root;
            }));
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_ARE_EQUAL(0xFF0000FFu, CaptureCenterPixel(shape));

            XamlResourceSnapshot before{};
            XamlResourceSnapshot after{};
            {
                XamlProfilerTraceSession session(L"GraphicsResource");
                session.Start();
                before = TakeSnapshot(m_tap.Get(), L"before the device lost");
                TestServices::WindowHelper->SimulateDeviceLost();
                TestServices::WindowHelper->WaitForIdle();
                after = TakeSnapshot(m_tap.Get(), L"after the recovery");
                session.StopAndCollect();
            }

            VerifyConsistent(before, after);
            LOG_OUTPUT(L"D2D solid color brushes created during the recovery: %I64u", Delta(before, after, d2dSolidColorBrush));
            // The recreated device gets a new Direct2D device context with its default solid color brush.
            VERIFY_IS_GREATER_THAN_OR_EQUAL(Delta(before, after, d2dSolidColorBrush), 1ULL);
            // The scene renders on the new device.
            VERIFY_ARE_EQUAL(0xFF0000FFu, CaptureCenterPixel(shape));
        }

        void GraphicsResourceCountersIntegrationTests::AlphaMaskRasterizesAfterSuspendReleasedD2DResources()
        {
            TestCleanupWrapper cleanup;

            Canvas^ root = nullptr;
            Shapes::Rectangle^ shape = nullptr;
            Border^ maskHost = nullptr;
            Microsoft::UI::Composition::CompositionBrush^ mask = nullptr;
            bool resumed = true;
            auto resume = wil::scope_exit([&]()
            {
                if (!resumed)
                {
                    TestServices::WindowHelper->TriggerResume();
                }
            });
            auto releaseScene = wil::scope_exit([&]() { ReleaseOnUIThreadNoThrow([&]() { mask = nullptr; maskHost = nullptr; shape = nullptr; root = nullptr; }); });
            VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
            {
                root = ref new Canvas();
                shape = ref new Shapes::Rectangle();
                shape->Width = 40;
                shape->Height = 30;
                shape->Fill = ref new Media::SolidColorBrush(::Windows::UI::Color{ 255, 0, 128, 0 });
                root->Children->Append(shape);
                TestServices::WindowHelper->WindowContent = root;
            }));
            TestServices::WindowHelper->WaitForIdle();

            // Suspending trims the Direct2D scratch resources on a background thread about a second later; stay suspended
            // long enough for that to happen.
            resumed = false;
            TestServices::WindowHelper->TriggerSuspend(true /* isTriggeredByResourceTimer */, true /* allowOfferResources */);
            Sleep(2000);
            TestServices::WindowHelper->TriggerResume();
            resumed = true;
            TestServices::WindowHelper->WaitForIdle();

            XamlResourceSnapshot before{};
            XamlResourceSnapshot after{};
            {
                XamlProfilerTraceSession session(L"GraphicsResource");
                session.Start();
                before = TakeSnapshot(m_tap.Get(), L"resumed");
                VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]() { mask = shape->GetAlphaMask(); }));
                TestServices::WindowHelper->WaitForIdle();
                after = TakeSnapshot(m_tap.Get(), L"masked");
                session.StopAndCollect();
            }

            VerifyConsistent(before, after);
            VERIFY_IS_NOT_NULL(mask);
            LOG_OUTPUT(L"D2D solid color brush wrappers created for the mask: %I64u", Delta(before, after, D2DSolidColorBrushWrapper));
            VERIFY_IS_GREATER_THAN_OR_EQUAL(Delta(before, after, D2DSolidColorBrushWrapper), 1ULL);
            VERIFY_ARE_EQUAL(0xFF008000u, CaptureCenterPixel(shape));

            // The returned mask holds the opaque coverage of the shape: blue shown through it is opaque blue (a blank mask
            // would leave the sprite transparent).
            VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
            {
                maskHost = ref new Border();
                maskHost->Width = 40;
                maskHost->Height = 30;
                Canvas::SetLeft(maskHost, 60);
                auto compositor = Hosting::ElementCompositionPreview::GetElementVisual(maskHost)->Compositor;
                auto maskBrush = compositor->CreateMaskBrush();
                maskBrush->Source = compositor->CreateColorBrush(::Windows::UI::Color{ 255, 0, 0, 255 });
                maskBrush->Mask = mask;
                auto sprite = compositor->CreateSpriteVisual();
                sprite->Size = ::Windows::Foundation::Numerics::float2(40, 30);
                sprite->Brush = maskBrush;
                Hosting::ElementCompositionPreview::SetElementChildVisual(maskHost, sprite);
                root->Children->Append(maskHost);
            }));
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_ARE_EQUAL(0xFF0000FFu, CaptureCenterPixel(maskHost));
        }

        void GraphicsResourceCountersIntegrationTests::SnapshotCountsMediaPlayerElementVideoVisual()
        {
            TestCleanupWrapper cleanup;

            Grid^ root = nullptr;
            MediaPlayerElement^ player = nullptr;
            auto releaseScene = wil::scope_exit([&]()
            {
                ReleaseOnUIThreadNoThrow([&]()
                {
                    if (player != nullptr)
                    {
                        player->Source = nullptr;
                    }
                    player = nullptr;
                    root = nullptr;
                });
            });
            VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
            {
                root = ref new Grid();
                TestServices::WindowHelper->WindowContent = root;
            }));
            TestServices::WindowHelper->WaitForIdle();

            XamlResourceSnapshot before{};
            XamlResourceSnapshot playing{};
            bool isPlaying = false;
            {
                XamlProfilerTraceSession session(L"GraphicsResource");
                session.Start();
                before = TakeSnapshot(m_tap.Get(), L"before the video");

                auto uri = ref new wf::Uri(GetPackageFolder() + L"resources\\native\\external\\foundation\\graphics\\media\\blueframe_video.mp4");
                VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
                {
                    player = ref new MediaPlayerElement();
                    player->Width = 160;
                    player->Height = 90;
                    player->AutoPlay = true;
                    player->Source = ::Windows::Media::Core::MediaSource::CreateFromUri(uri);
                    root->Children->Append(player);
                }));
                // Wait (bounded) until the video plays with its natural size known, then for the frame to be presented.
                const ULONGLONG begin = GetTickCount64();
                do
                {
                    Sleep(100);
                    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
                    {
                        auto playbackSession = player->MediaPlayer != nullptr ? player->MediaPlayer->PlaybackSession : nullptr;
                        isPlaying = playbackSession != nullptr &&
                            playbackSession->PlaybackState == ::Windows::Media::Playback::MediaPlaybackState::Playing &&
                            playbackSession->NaturalVideoWidth > 0;
                    }));
                } while (!isPlaying && GetTickCount64() - begin < 15000);
                TestServices::WindowHelper->WaitForIdle();
                playing = TakeSnapshot(m_tap.Get(), L"playing");
                session.StopAndCollect();
            }

            VERIFY_IS_TRUE(isPlaying, L"Precondition: the video plays");
            VerifyConsistent(before, playing);
            LOG_OUTPUT(L"Showing the video created %I64u sprite visual(s) and %I64u surface brush(es)", Delta(before, playing, SpriteVisual), Delta(before, playing, SurfaceBrush));
            VERIFY_IS_GREATER_THAN_OR_EQUAL(Delta(before, playing, SpriteVisual), 1ULL);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(Delta(before, playing, SurfaceBrush), 1ULL);
        }

        void GraphicsResourceCountersIntegrationTests::ProfilerTracesRemovalOfAppChildVisual()
        {
            TestCleanupWrapper cleanup;

            Canvas^ root = nullptr;
            Border^ host = nullptr;
            uint64_t childVisualId = 0;
            auto releaseScene = wil::scope_exit([&]() { ReleaseOnUIThreadNoThrow([&]() { host = nullptr; root = nullptr; }); });
            VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
            {
                root = ref new Canvas();
                root->Width = 300;
                root->Height = 200;

                // An element that hosts an app child visual.
                host = ref new Border();
                host->Width = 50;
                host->Height = 50;
                auto compositor = Hosting::ElementCompositionPreview::GetElementVisual(host)->Compositor;
                auto sprite = compositor->CreateSpriteVisual();
                sprite->Size = ::Windows::Foundation::Numerics::float2(10, 10);
                Hosting::ElementCompositionPreview::SetElementChildVisual(host, sprite);
                Microsoft::WRL::ComPtr<ABI::Microsoft::UI::Composition::IVisual> abiVisual;
                if (SUCCEEDED(reinterpret_cast<IInspectable*>(sprite)->QueryInterface(IID_PPV_ARGS(&abiVisual))))
                {
                    // The profiler identifies a visual by its IVisual interface pointer.
                    childVisualId = reinterpret_cast<uint64_t>(abiVisual.Get());
                }
                root->Children->Append(host);
                TestServices::WindowHelper->WindowContent = root;
            }));
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_ARE_NOT_EQUAL(0ULL, childVisualId);

            std::vector<ProfilerEvent> events;
            {
                XamlProfilerTraceSession session(L"");
                session.Start();
                VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
                {
                    unsigned int index = 0;
                    if (root->Children->IndexOf(host, &index))
                    {
                        root->Children->RemoveAt(index);
                    }
                }));
                TestServices::WindowHelper->WaitForIdle();
                events = session.StopAndCollect();
            }

            size_t childRemoved = 0;
            for (const auto& e : events)
            {
                childRemoved += (e.name == L"WucVisualChildRemoved" && e.childVisualId == childVisualId) ? 1 : 0;
            }
            LOG_OUTPUT(L"Removing the host: %Iu event(s), %Iu WucVisualChildRemoved for its child visual 0x%I64x", events.size(), childRemoved, childVisualId);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(childRemoved, static_cast<size_t>(1));
        }

        void GraphicsResourceCountersIntegrationTests::ProfilerTracesCompNodeOfClosingPopupTransition()
        {
            TestCleanupWrapper cleanup;

            // Two identical popups; only the first one's child plays a PopupThemeTransition.
            Canvas^ root = nullptr;
            Primitives::Popup^ popups[2] = {};
            auto releaseScene = wil::scope_exit([&]()
            {
                ReleaseOnUIThreadNoThrow([&]()
                {
                    for (auto& popup : popups)
                    {
                        if (popup != nullptr)
                        {
                            popup->IsOpen = false;
                        }
                        popup = nullptr;
                    }
                    root = nullptr;
                });
            });
            VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
            {
                root = ref new Canvas();
                root->Width = 300;
                root->Height = 200;
                for (int i = 0; i < 2; ++i)
                {
                    auto popup = ref new Primitives::Popup();
                    popup->ShouldConstrainToRootBounds = true;
                    if (i == 0)
                    {
                        auto transitions = ref new Media::Animation::TransitionCollection();
                        transitions->Append(ref new Media::Animation::PopupThemeTransition());
                        popup->ChildTransitions = transitions;
                    }
                    auto child = ref new Border();
                    child->Width = 60;
                    child->Height = 40;
                    child->Background = ref new Media::SolidColorBrush(::Windows::UI::Color{ 255, 0, 128, 0 });
                    popup->Child = child;
                    Canvas::SetLeft(popup, 40 + 120 * i);
                    Canvas::SetTop(popup, 40);
                    root->Children->Append(popup);
                    popups[i] = popup;
                }
                TestServices::WindowHelper->WindowContent = root;
            }));
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]() { popups[0]->IsOpen = true; popups[1]->IsOpen = true; }));
            TestServices::WindowHelper->WaitForIdle();

            VERIFY_IS_TRUE(IsListedOpen(popups[0], root), L"Precondition: the open popup with the transition is listed.");
            VERIFY_IS_TRUE(IsListedOpen(popups[1], root), L"Precondition: the open popup without a transition is listed.");

            // Closes one popup while the profiler is enabled; returns the comp node insertions it caused.
            auto closeAndCountInsertions = [&](Primitives::Popup^ popup, const wchar_t* label)
            {
                std::vector<ProfilerEvent> events;
                bool listedOpen = true;
                {
                    XamlProfilerTraceSession session(L"");
                    session.Start();
                    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]() { popup->IsOpen = false; }));
                    // WaitForIdle also waits for a closing transition to finish.
                    TestServices::WindowHelper->WaitForIdle();
                    listedOpen = IsListedOpen(popup, root);
                    events = session.StopAndCollect();
                }
                const size_t inserted = CountEvents(events, L"CompNodeChildInserted");
                LOG_OUTPUT(L"Closing the popup %s: %Iu event(s), %Iu CompNodeChildInserted", label, events.size(), inserted);
                VERIFY_IS_FALSE(listedOpen);
                return inserted;
            };
            const size_t withoutTransition = closeAndCountInsertions(popups[1], L"without a transition");
            const size_t withTransition = closeAndCountInsertions(popups[0], L"with a transition");
            // The closing transition of the popup's child needs a comp node of its own to be positioned.
            VERIFY_IS_GREATER_THAN(withTransition, withoutTransition);
        }

        void GraphicsResourceCountersIntegrationTests::ProfilerTracesCompNodesOfPopupOpenedUnderTransparentAncestor()
        {
            TestCleanupWrapper cleanup;

            // Two identical scenes: an outer Grid holding an inner Grid holding a closed popup. Both Grids need a comp node of
            // their own (non-zero CenterPoint). The first outer Grid is transparent, so the render walk skips both Grids
            // and neither has a comp node.
            Canvas^ root = nullptr;
            Grid^ parents[2] = {};
            Primitives::Popup^ popups[2] = {};
            auto releaseScene = wil::scope_exit([&]()
            {
                ReleaseOnUIThreadNoThrow([&]()
                {
                    for (auto& popup : popups)
                    {
                        if (popup != nullptr)
                        {
                            popup->IsOpen = false;
                        }
                        popup = nullptr;
                    }
                    for (auto& parent : parents)
                    {
                        parent = nullptr;
                    }
                    root = nullptr;
                });
            });
            VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
            {
                root = ref new Canvas();
                root->Width = 300;
                root->Height = 200;
                for (int i = 0; i < 2; ++i)
                {
                    auto parent = ref new Grid();
                    parent->Width = 100;
                    parent->Height = 100;
                    parent->Background = ref new Media::SolidColorBrush(::Windows::UI::Color{ 255, 0, 0, 255 });
                    parent->CenterPoint = ::Windows::Foundation::Numerics::float3(1, 1, 0);
                    parent->Opacity = (i == 0) ? 0.0 : 1.0;
                    Canvas::SetLeft(parent, 20 + 140 * i);
                    Canvas::SetTop(parent, 20);

                    auto inner = ref new Grid();
                    inner->Margin = ThicknessHelper::FromUniformLength(10);
                    inner->Background = ref new Media::SolidColorBrush(::Windows::UI::Color{ 255, 255, 255, 0 });
                    inner->CenterPoint = ::Windows::Foundation::Numerics::float3(1, 1, 0);

                    auto popup = ref new Primitives::Popup();
                    popup->ShouldConstrainToRootBounds = true;
                    auto child = ref new Border();
                    child->Width = 60;
                    child->Height = 40;
                    child->Background = ref new Media::SolidColorBrush(::Windows::UI::Color{ 255, 0, 128, 0 });
                    popup->Child = child;
                    inner->Children->Append(popup);
                    parent->Children->Append(inner);
                    root->Children->Append(parent);
                    parents[i] = parent;
                    popups[i] = popup;
                }
                TestServices::WindowHelper->WindowContent = root;
            }));
            TestServices::WindowHelper->WaitForIdle();

            // Opens one popup while the profiler is enabled; returns the comp node insertions it caused.
            auto openAndCountInsertions = [&](Primitives::Popup^ popup, const wchar_t* label)
            {
                std::vector<ProfilerEvent> events;
                bool listedOpen = false;
                {
                    XamlProfilerTraceSession session(L"");
                    session.Start();
                    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]() { popup->IsOpen = true; }));
                    TestServices::WindowHelper->WaitForIdle();
                    listedOpen = IsListedOpen(popup, root);
                    // Temporary comp nodes of a frame are removed when the next frame renders.
                    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]() { root->Background = ref new Media::SolidColorBrush(::Windows::UI::Color{ 255, 240, 240, 240 }); }));
                    TestServices::WindowHelper->WaitForIdle();
                    events = session.StopAndCollect();
                }
                const size_t inserted = CountEvents(events, L"CompNodeChildInserted");
                LOG_OUTPUT(L"Opening the popup %s: %Iu event(s), %Iu CompNodeChildInserted", label, events.size(), inserted);
                VERIFY_IS_TRUE(listedOpen);
                return inserted;
            };
            const size_t underVisibleParent = openAndCountInsertions(popups[1], L"under the visible parent");
            const size_t underTransparentParent = openAndCountInsertions(popups[0], L"under the transparent parent");
            // Positioning the popup inserts temporary comp nodes for the two Grids, the inner one under the outer one; when
            // the next frame removes the outer temporary node, the inner one is inserted into the outer node's parent.
            VERIFY_IS_GREATER_THAN(underTransparentParent, underVisibleParent);
        }
    }
} } } } }
