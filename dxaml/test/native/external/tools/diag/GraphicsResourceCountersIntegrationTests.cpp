// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"

#include "GraphicsResourceCountersIntegrationTests.h"
#include "../ETW/Profiler/XamlProfilerTraceSession.h"
#include <XamlTailored.h>
#include <TestEvent.h>
#include <RenderingProbeTestHelpers.h>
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

            // Completion of one RenderAsync call; shared by value with its handler, which also keeps the bitmap alive.
            struct RenderRequest
            {
                Media::Imaging::RenderTargetBitmap^ bitmap = nullptr;
                std::shared_ptr<Event> done = std::make_shared<Event>();
                std::atomic<HRESULT> hr{ E_PENDING };
            };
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
            auto releaseRoot = wil::scope_exit([&]() { ReleaseOnUIThreadNoThrow([&]() { root = nullptr; shadowed = nullptr; }); });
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
                XamlProfilerTraceSession session(L"GraphicsResource");
                session.Start();
                start = TakeSnapshot(m_tap.Get(), L"start");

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
                    elevation.z = 27;
                    shadowed->Translation = elevation;
                    Canvas::SetLeft(shadowed, 20);
                    Canvas::SetTop(shadowed, 20);
                    root->Children->Append(shadowed);

                    // A ScrollViewer with content to scroll.
                    auto scrollViewer = ref new ScrollViewer();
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
    }
} } } } }
