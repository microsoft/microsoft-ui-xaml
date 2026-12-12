// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "DCompTreeHostCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <SafeEventRegistration.h>
#include <ControlHelper.h>
#include <Microsoft.UI.Xaml.media.dxinterop.h>
#include <D3D11.h>
#include <TestEvent.h>
#include <atomic>
#include <memory>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

    namespace
    {
        xaml_shapes::Rectangle^ MakeRectangle(double width, double height)
        {
            auto rectangle = ref new xaml_shapes::Rectangle();
            rectangle->Width = width;
            rectangle->Height = height;
            rectangle->Fill = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Blue);
            return rectangle;
        }

        // Hardware device, WARP when no hardware device is available on the machine.
        Microsoft::WRL::ComPtr<IDXGIDevice> CreateDxgiDevice(bool bgraSupport)
        {
            const UINT flags = bgraSupport ? D3D11_CREATE_DEVICE_BGRA_SUPPORT : 0;
            Microsoft::WRL::ComPtr<ID3D11Device> d3dDevice;
            HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, nullptr, 0, D3D11_SDK_VERSION, &d3dDevice, nullptr, nullptr);
            if (FAILED(hr))
            {
                LOG_OUTPUT(L"Hardware D3D11 device unavailable (0x%08x); using WARP.", hr);
                hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags, nullptr, 0, D3D11_SDK_VERSION, &d3dDevice, nullptr, nullptr);
            }
            VERIFY_SUCCEEDED(hr);

            Microsoft::WRL::ComPtr<IDXGIDevice> dxgiDevice;
            VERIFY_SUCCEEDED(d3dDevice.As(&dxgiDevice));
            VERIFY_ARE_EQUAL(flags & D3D11_CREATE_DEVICE_BGRA_SUPPORT, d3dDevice->GetCreationFlags() & D3D11_CREATE_DEVICE_BGRA_SUPPORT);
            return dxgiDevice;
        }

        Microsoft::WRL::ComPtr<ISurfaceImageSourceNative> GetSisNative(xaml_imaging::SurfaceImageSource^ sis)
        {
            Microsoft::WRL::ComPtr<ISurfaceImageSourceNative> native;
            (reinterpret_cast<IUnknown*>(sis))->QueryInterface(IID_PPV_ARGS(&native));
            return native;
        }

        struct DrawResult
        {
            HRESULT beginHr = E_PENDING;
            HRESULT endHr = E_PENDING;
            bool hasSurface = false;
            HRESULT fillHr = E_PENDING;
        };

        // UI thread only. Clears the drawn surface to opaque red when 'fillRed' is set.
        DrawResult BeginAndEndDraw(ISurfaceImageSourceNative* native, LONG width, LONG height, bool fillRed = false)
        {
            DrawResult result;
            RECT rect = { 0, 0, width, height };
            POINT offset = {};
            Microsoft::WRL::ComPtr<IDXGISurface> surface;
            result.beginHr = native->BeginDraw(rect, &surface, &offset);
            result.hasSurface = (surface != nullptr);
            if (SUCCEEDED(result.beginHr))
            {
                if (fillRed && surface != nullptr)
                {
                    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
                    Microsoft::WRL::ComPtr<ID3D11Device> device;
                    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
                    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> renderTargetView;
                    result.fillHr = surface.As(&texture);
                    if (SUCCEEDED(result.fillHr))
                    {
                        texture->GetDevice(&device);
                        device->GetImmediateContext(&context);
                        result.fillHr = device->CreateRenderTargetView(texture.Get(), nullptr, &renderTargetView);
                    }
                    if (SUCCEEDED(result.fillHr))
                    {
                        const float red[4] = { 1.0f, 0.0f, 0.0f, 1.0f };
                        context->ClearRenderTargetView(renderTargetView.Get(), red);
                    }
                }
                result.endHr = native->EndDraw();
            }
            return result;
        }

        void VerifyDrew(const DrawResult& result, const wchar_t* what)
        {
            LOG_OUTPUT(L"%s: BeginDraw 0x%08x, surface %d, EndDraw 0x%08x", what, result.beginHr, result.hasSurface ? 1 : 0, result.endHr);
            VERIFY_SUCCEEDED(result.beginHr);
            VERIFY_IS_TRUE(result.hasSurface);
            VERIFY_SUCCEEDED(result.endHr);
        }

        struct ElementCapture
        {
            int renderStatus = -1;
            int pixelsStatus = -1;
            int pixelWidth = -1;
            int pixelHeight = -1;
            std::vector<uint8_t> bytes;
        };

        // Completion state shared by value with the RenderAsync/GetPixelsAsync handlers, which also hold the bitmap
        // until each operation completes.
        struct CaptureState
        {
            std::shared_ptr<Event> rendered = std::make_shared<Event>();
            std::shared_ptr<Event> pixelsRead = std::make_shared<Event>();
            std::atomic<int> renderStatus { -1 };
            std::atomic<int> pixelsStatus { -1 };
            std::vector<uint8_t> bytes;
        };

        // Captures 'target' with a new RenderTargetBitmap; failed or partial pixel reads leave 'bytes' empty.
        ElementCapture CaptureElement(xaml::UIElement^ target)
        {
            const std::chrono::milliseconds timeout(20000);
            using RenderTargetBitmap = ::Microsoft::UI::Xaml::Media::Imaging::RenderTargetBitmap;
            auto state = std::make_shared<CaptureState>();
            RenderTargetBitmap^ rtb = nullptr;
            auto releaseBitmap = wil::scope_exit([&]()
            {
                try
                {
                    RunOnUIThread([&]() { rtb = nullptr; });
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Cleanup: releasing the RenderTargetBitmap failed.");
                }
            });

            RunOnUIThread([&]()
            {
                rtb = ref new RenderTargetBitmap();
                auto bitmap = rtb;
                rtb->RenderAsync(target)->Completed = ref new wf::AsyncActionCompletedHandler([state, bitmap](wf::IAsyncAction^, wf::AsyncStatus status)
                {
                    (void)bitmap;
                    state->renderStatus = static_cast<int>(status);
                    state->rendered->Set();
                });
            });

            ElementCapture capture;
            if (!state->rendered->WaitForNoThrow(timeout))
            {
                LOG_OUTPUT(L"RenderAsync did not complete within the timeout.");
                return capture;
            }
            capture.renderStatus = state->renderStatus;
            TestServices::WindowHelper->WaitForIdle();

            bool readingPixels = false;
            RunOnUIThread([&]()
            {
                capture.pixelWidth = rtb->PixelWidth;
                capture.pixelHeight = rtb->PixelHeight;
                if (capture.renderStatus != static_cast<int>(wf::AsyncStatus::Completed))
                {
                    return;
                }
                auto bitmap = rtb;
                rtb->GetPixelsAsync()->Completed = ref new wf::AsyncOperationCompletedHandler<::Windows::Storage::Streams::IBuffer^>(
                    [state, bitmap](wf::IAsyncOperation<::Windows::Storage::Streams::IBuffer^>^ operation, wf::AsyncStatus status)
                {
                    (void)bitmap;
                    try
                    {
                        if (status == wf::AsyncStatus::Completed)
                        {
                            auto buffer = operation->GetResults();
                            if (buffer != nullptr && buffer->Length > 0)
                            {
                                auto data = ref new Platform::Array<byte>(buffer->Length);
                                ::Windows::Storage::Streams::DataReader::FromBuffer(buffer)->ReadBytes(data);
                                state->bytes.assign(data->begin(), data->end());
                            }
                        }
                    }
                    catch (Platform::Exception^ e)
                    {
                        LOG_OUTPUT(L"GetPixelsAsync result could not be read: 0x%08x", e->HResult);
                    }
                    state->pixelsStatus = static_cast<int>(status);
                    state->pixelsRead->Set();
                });
                readingPixels = true;
            });

            if (readingPixels)
            {
                if (state->pixelsRead->WaitForNoThrow(timeout))
                {
                    capture.pixelsStatus = state->pixelsStatus;
                    capture.bytes = state->bytes;
                }
                else
                {
                    LOG_OUTPUT(L"GetPixelsAsync did not complete within the timeout.");
                }
            }
            return capture;
        }
    }

    bool DCompTreeHostCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool DCompTreeHostCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool DCompTreeHostCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void DCompTreeHostCoverageIntegrationTests::VerifyKeepAliveRetainsRemovedAndCollapsedElementsUntilReleased()
    {
        TestCleanupWrapper cleanup;
        const auto& wh = TestServices::WindowHelper;

        xaml_controls::Grid^ grandparent = nullptr;
        xaml_controls::Grid^ parent = nullptr;
        xaml_controls::Grid^ self = nullptr;
        xaml_shapes::Rectangle^ content = nullptr;
        xaml_shapes::Rectangle^ plain = nullptr;
        xaml_shapes::Rectangle^ sibling = nullptr;
        xaml_shapes::Rectangle^ animated = nullptr;
        auto contentUnloaded = std::make_shared<std::atomic<int>>(0);
        auto plainUnloaded = std::make_shared<std::atomic<int>>(0);
        auto contentUnloadedRegistration = CreateSafeEventRegistration(xaml::FrameworkElement, Unloaded);
        auto plainUnloadedRegistration = CreateSafeEventRegistration(xaml::FrameworkElement, Unloaded);

        // Keep-alive counts live in the process-wide DCompTreeHost; every request must be released, and
        // RequestKeepAlive must never run on an element with an implicit animation (chk assert).
        bool hideAnimationSet = false;
        bool contentHeld = false;
        bool selfHeld = false;
        auto restore = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    if (hideAnimationSet)
                    {
                        xaml_hosting::ElementCompositionPreview::SetImplicitHideAnimation(animated, nullptr);
                    }
                    if (contentHeld)
                    {
                        wh->ReleaseKeepAlive(content);
                    }
                    if (selfHeld)
                    {
                        wh->ReleaseKeepAlive(self);
                    }
                    if (parent != nullptr)
                    {
                        parent->Visibility = xaml::Visibility::Visible;
                    }
                });
                wh->WaitForIdle();
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: releasing keep-alive requests failed.");
            }
        });

        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::Canvas();
            grandparent = ref new xaml_controls::Grid();
            parent = ref new xaml_controls::Grid();
            self = ref new xaml_controls::Grid();
            content = MakeRectangle(40, 20);
            plain = MakeRectangle(30, 10);
            sibling = MakeRectangle(20, 30);
            animated = MakeRectangle(10, 40);
            root->Children->Append(grandparent);
            root->Children->Append(animated);
            grandparent->Children->Append(parent);
            grandparent->Children->Append(sibling);
            parent->Children->Append(self);
            self->Children->Append(content);
            self->Children->Append(plain);
            wh->WindowContent = root;
        });
        wh->WaitForIdle();

        LOG_OUTPUT(L"Effective-visibility tracking follows the implicit Hide animation.");
        RunOnUIThread([&]()
        {
            auto compositor = xaml_hosting::ElementCompositionPreview::GetElementVisual(animated)->Compositor;
            auto hide = compositor->CreateScalarKeyFrameAnimation();
            hide->InsertKeyFrame(1.0f, 0.0f);
            hide->Duration = wf::TimeSpan{ 2000000 };
            hide->Target = L"Opacity";
            xaml_hosting::ElementCompositionPreview::SetImplicitHideAnimation(animated, hide);
            hideAnimationSet = true;
        });
        wh->WaitForIdle();
        const bool trackedWithAnimation = wh->IsTrackingEffectiveVisibility(animated);
        const bool plainElementTracked = wh->IsTrackingEffectiveVisibility(content);
        RunOnUIThread([&]()
        {
            xaml_hosting::ElementCompositionPreview::SetImplicitHideAnimation(animated, nullptr);
            hideAnimationSet = false;
        });
        wh->WaitForIdle();
        const bool trackedAfterClear = wh->IsTrackingEffectiveVisibility(animated);
        VERIFY_IS_TRUE(trackedWithAnimation);
        VERIFY_IS_FALSE(plainElementTracked);
        VERIFY_IS_FALSE(trackedAfterClear);

        LOG_OUTPUT(L"An element that is not an ancestor of the kept-alive element is not kept visible when collapsed.");
        wh->RequestKeepAlive(content);
        contentHeld = true;
        RunOnUIThread([&]() { sibling->Visibility = xaml::Visibility::Collapsed; });
        wh->WaitForIdle();
        VERIFY_IS_FALSE(wh->IsKeepingVisible(sibling));
        RunOnUIThread([&]() { sibling->Visibility = xaml::Visibility::Visible; });
        wh->WaitForIdle();

        LOG_OUTPUT(L"The kept-alive element and a plain element are removed from their panel in one UI task.");
        unsigned int childrenAfterRemoval = 99;
        RunOnUIThread([&]()
        {
            contentUnloadedRegistration.Attach(content, [contentUnloaded]() { ++(*contentUnloaded); });
            plainUnloadedRegistration.Attach(plain, [plainUnloaded]() { ++(*plainUnloaded); });
            self->Children->RemoveAt(1);
            self->Children->RemoveAt(0);
            childrenAfterRemoval = self->Children->Size;
        });
        wh->WaitForIdle();
        VERIFY_ARE_EQUAL(0u, childrenAfterRemoval);
        VERIFY_IS_TRUE(wh->IsKeepingVisible(content));
        VERIFY_IS_FALSE(wh->IsKeepingVisible(plain));
        VERIFY_ARE_EQUAL(1, plainUnloaded->load());
        VERIFY_ARE_EQUAL(0, contentUnloaded->load());

        // Keep-visible state is re-evaluated every frame.
        wh->SynchronouslyTickUIThread(2);
        VERIFY_IS_TRUE(wh->IsKeepingVisible(content));
        VERIFY_ARE_EQUAL(0, contentUnloaded->load());

        LOG_OUTPUT(L"Releasing the keep-alive finishes unloading the removed element.");
        wh->ReleaseKeepAlive(content);
        contentHeld = false;
        wh->WaitForIdle();
        VERIFY_IS_FALSE(wh->IsKeepingVisible(content));
        VERIFY_ARE_EQUAL(1, contentUnloaded->load());
        VERIFY_ARE_EQUAL(1, plainUnloaded->load());

        LOG_OUTPUT(L"Collapsing an ancestor of a kept-alive element keeps that ancestor, and only it, visible.");
        wh->RequestKeepAlive(self);
        selfHeld = true;
        RunOnUIThread([&]() { parent->Visibility = xaml::Visibility::Collapsed; });
        wh->WaitForIdle();
        VERIFY_IS_TRUE(wh->IsKeepingVisible(parent));
        VERIFY_IS_FALSE(wh->IsKeepingVisible(self));
        VERIFY_IS_FALSE(wh->IsKeepingVisible(grandparent));
        wh->SynchronouslyTickUIThread(2);
        VERIFY_IS_TRUE(wh->IsKeepingVisible(parent));

        wh->ReleaseKeepAlive(self);
        selfHeld = false;
        wh->WaitForIdle();
        VERIFY_IS_FALSE(wh->IsKeepingVisible(parent));

        RunOnUIThread([&]()
        {
            contentUnloadedRegistration.Detach();
            plainUnloadedRegistration.Detach();
        });
    }

    void DCompTreeHostCoverageIntegrationTests::VerifySurfaceImageSourceDeviceRejectedWithoutBgraAndOfferedWhileSuspended()
    {
        TestCleanupWrapper cleanup;
        const auto& wh = TestServices::WindowHelper;

        auto nonBgraDevice = CreateDxgiDevice(false);
        auto firstDevice = CreateDxgiDevice(true);
        auto secondDevice = CreateDxgiDevice(true);

        xaml_imaging::SurfaceImageSource^ firstSis = nullptr;
        xaml_imaging::SurfaceImageSource^ secondSis = nullptr;
        Microsoft::WRL::ComPtr<ISurfaceImageSourceNative> firstNative;
        Microsoft::WRL::ComPtr<ISurfaceImageSourceNative> secondNative;
        xaml_controls::Image^ firstImage = nullptr;
        auto release = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    firstImage = nullptr;
                    firstNative.Reset();
                    secondNative.Reset();
                    firstSis = nullptr;
                    secondSis = nullptr;
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: releasing the SurfaceImageSources failed.");
            }
        });

        HRESULT nonBgraHr = E_PENDING;
        HRESULT firstDeviceHr = E_PENDING;
        DrawResult firstDraw;
        // Exact DIP-to-pixel capture of the first source.
        wh->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);
        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            firstSis = ref new xaml_imaging::SurfaceImageSource(160, 90);
            secondSis = ref new xaml_imaging::SurfaceImageSource(120, 60);
            firstImage = ref new xaml_controls::Image();
            firstImage->Source = firstSis;
            firstImage->Stretch = xaml_media::Stretch::None;
            firstImage->Width = 160;
            firstImage->Height = 90;
            firstImage->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            auto secondImage = ref new xaml_controls::Image();
            secondImage->Source = secondSis;
            root->Children->Append(firstImage);
            root->Children->Append(secondImage);
            wh->WindowContent = root;

            firstNative = GetSisNative(firstSis);
            secondNative = GetSisNative(secondSis);
            if (firstNative != nullptr)
            {
                nonBgraHr = firstNative->SetDevice(nonBgraDevice.Get());
                firstDeviceHr = firstNative->SetDevice(firstDevice.Get());
                if (SUCCEEDED(firstDeviceHr))
                {
                    firstDraw = BeginAndEndDraw(firstNative.Get(), 160, 90, true /* fillRed */);
                }
            }
        });
        wh->WaitForIdle();
        VERIFY_IS_NOT_NULL(firstNative.Get());
        VERIFY_IS_NOT_NULL(secondNative.Get());
        LOG_OUTPUT(L"SetDevice without BGRA support: 0x%08x; with BGRA support: 0x%08x", nonBgraHr, firstDeviceHr);
        VERIFY_FAILED(nonBgraHr);
        VERIFY_SUCCEEDED(firstDeviceHr);
        VerifyDrew(firstDraw, L"First source before suspend");
        LOG_OUTPUT(L"Red fill of the first source: 0x%08x", firstDraw.fillHr);
        VERIFY_SUCCEEDED(firstDraw.fillHr);

        // While the app is active, the surfaces of a newly created device's surface factory are presented normally,
        // so the drawn content is visible in a capture of the Image.
        const auto activeCapture = CaptureElement(firstImage);
        LOG_OUTPUT(L"Capture of the first source while active: render status %d, %dx%d, pixels status %d, %u bytes",
            activeCapture.renderStatus, activeCapture.pixelWidth, activeCapture.pixelHeight, activeCapture.pixelsStatus, static_cast<unsigned>(activeCapture.bytes.size()));
        VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Completed), activeCapture.renderStatus);
        VERIFY_ARE_EQUAL(160, activeCapture.pixelWidth);
        VERIFY_ARE_EQUAL(90, activeCapture.pixelHeight);
        VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Completed), activeCapture.pixelsStatus);
        VERIFY_ARE_EQUAL(static_cast<size_t>(160) * 90 * 4, activeCapture.bytes.size());
        const size_t centerIndex = (static_cast<size_t>(45) * 160 + 80) * 4;
        VERIFY_IS_TRUE(centerIndex + 3 < activeCapture.bytes.size());
        LOG_OUTPUT(L"Center pixel BGRA: %02x %02x %02x %02x", activeCapture.bytes[centerIndex], activeCapture.bytes[centerIndex + 1],
            activeCapture.bytes[centerIndex + 2], activeCapture.bytes[centerIndex + 3]);
        VERIFY_ARE_EQUAL(static_cast<uint8_t>(0x00), activeCapture.bytes[centerIndex]);
        VERIFY_ARE_EQUAL(static_cast<uint8_t>(0x00), activeCapture.bytes[centerIndex + 1]);
        VERIFY_ARE_EQUAL(static_cast<uint8_t>(0xFF), activeCapture.bytes[centerIndex + 2]);
        VERIFY_ARE_EQUAL(static_cast<uint8_t>(0xFF), activeCapture.bytes[centerIndex + 3]);

        // ISurfaceImageSourceNativeWithD2D refuses BeginDraw only while the app's surface resources are offered (suspended).
        // While the app is active it must succeed, also after another source's device created a new surface factory.
        HRESULT d2dSetDeviceHr = E_PENDING;
        HRESULT d2dBeginHr = E_PENDING;
        HRESULT d2dEndHr = E_PENDING;
        RunOnUIThread([&]()
        {
            auto d2dSis = ref new xaml_imaging::SurfaceImageSource(32, 32);
            Microsoft::WRL::ComPtr<ISurfaceImageSourceNativeWithD2D> d2dNative;
            if (SUCCEEDED(reinterpret_cast<IUnknown*>(d2dSis)->QueryInterface(IID_PPV_ARGS(&d2dNative))))
            {
                d2dSetDeviceHr = d2dNative->SetDevice(firstDevice.Get());
                if (SUCCEEDED(d2dSetDeviceHr))
                {
                    RECT updateRect = { 0, 0, 32, 32 };
                    Microsoft::WRL::ComPtr<IDXGISurface> surface;
                    POINT offset = {};
                    d2dBeginHr = d2dNative->BeginDraw(updateRect, IID_PPV_ARGS(&surface), &offset);
                    if (SUCCEEDED(d2dBeginHr))
                    {
                        surface.Reset();
                        d2dEndHr = d2dNative->EndDraw();
                    }
                }
            }
        });
        LOG_OUTPUT(L"WithD2D source while active: SetDevice 0x%08x, BeginDraw 0x%08x, EndDraw 0x%08x", d2dSetDeviceHr, d2dBeginHr, d2dEndHr);
        VERIFY_SUCCEEDED(d2dSetDeviceHr);
        VERIFY_SUCCEEDED(d2dBeginHr, L"BeginDraw through ISurfaceImageSourceNativeWithD2D succeeds while the app is active.");
        VERIFY_SUCCEEDED(d2dEndHr);

        LOG_OUTPUT(L"A new BGRA device is set while the app is suspended with offered resources.");
        HRESULT offeredHr = E_PENDING;
        RunOnUIThread([&]()
        {
            wh->TriggerSuspend(true /* isTriggeredByResourceTimer */, true /* allowOfferResources */);
            auto resume = wil::scope_exit([&]()
            {
                try
                {
                    wh->TriggerResume();
                }
                catch (...)
                {
                    LOG_OUTPUT(L"TriggerResume failed.");
                }
            });
            offeredHr = secondNative->SetDevice(secondDevice.Get());
        });
        wh->WaitForIdle();
        LOG_OUTPUT(L"SetDevice while suspended: 0x%08x", offeredHr);
        VERIFY_SUCCEEDED(offeredHr);

        DrawResult secondDraw;
        DrawResult firstDrawAfterResume;
        RunOnUIThread([&]()
        {
            secondDraw = BeginAndEndDraw(secondNative.Get(), 120, 60);
            firstDrawAfterResume = BeginAndEndDraw(firstNative.Get(), 160, 90);
        });
        wh->WaitForIdle();
        VerifyDrew(secondDraw, L"Source whose device was set while suspended");
        VerifyDrew(firstDrawAfterResume, L"First source after resume");
    }

    void DCompTreeHostCoverageIntegrationTests::VerifyPointerPositionPropertySetRepeatedRequestsAreIndependent()
    {
        TestCleanupWrapper cleanup;
        const auto& wh = TestServices::WindowHelper;

        xaml_shapes::Rectangle^ target = nullptr;
        xaml_shapes::Rectangle^ other = nullptr;
        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::Canvas();
            target = MakeRectangle(200, 100);
            other = MakeRectangle(60, 80);
            xaml_controls::Canvas::SetLeft(other, 250);
            root->Children->Append(target);
            root->Children->Append(other);
            wh->WindowContent = root;
        });
        wh->WaitForIdle();

        using Microsoft::UI::Composition::CompositionGetValueStatus;
        bool firstNotNull = false;
        bool secondNotNull = false;
        bool distinct = false;
        CompositionGetValueStatus firstPositionStatus = CompositionGetValueStatus::NotFound;
        CompositionGetValueStatus secondPositionStatus = CompositionGetValueStatus::NotFound;
        CompositionGetValueStatus otherPositionStatus = CompositionGetValueStatus::NotFound;
        wfn::float3 secondPosition = { -1.0f, -1.0f, -1.0f };
        CompositionGetValueStatus probeInFirst = CompositionGetValueStatus::NotFound;
        float probeValue = 0.0f;
        CompositionGetValueStatus probeInSecond = CompositionGetValueStatus::Succeeded;
        CompositionGetValueStatus secondAfterClose = CompositionGetValueStatus::NotFound;
        CompositionGetValueStatus laterRequestStatus = CompositionGetValueStatus::NotFound;
        wfn::float3 laterPosition = { -1.0f, -1.0f, -1.0f };
        bool laterDistinctFromSecond = false;

        RunOnUIThread([&]()
        {
            auto first = xaml_hosting::ElementCompositionPreview::GetPointerPositionPropertySet(target);
            auto second = xaml_hosting::ElementCompositionPreview::GetPointerPositionPropertySet(target);
            auto forOther = xaml_hosting::ElementCompositionPreview::GetPointerPositionPropertySet(other);
            firstNotNull = (first != nullptr);
            secondNotNull = (second != nullptr);
            if (first == nullptr || second == nullptr || forOther == nullptr)
            {
                return;
            }
            distinct = !ControlHelper::AreSameObject(first, second);

            wfn::float3 value = {};
            firstPositionStatus = first->TryGetVector3(L"Position", &value);
            secondPositionStatus = second->TryGetVector3(L"Position", &secondPosition);
            otherPositionStatus = forOther->TryGetVector3(L"Position", &value);

            first->InsertScalar(L"Probe", 3.5f);
            probeInFirst = first->TryGetScalar(L"Probe", &probeValue);
            float unused = 0.0f;
            probeInSecond = second->TryGetScalar(L"Probe", &unused);

            // The app owns each returned set and may close it.
            delete first;
            secondAfterClose = second->TryGetVector3(L"Position", &value);

            auto later = xaml_hosting::ElementCompositionPreview::GetPointerPositionPropertySet(target);
            if (later != nullptr)
            {
                laterDistinctFromSecond = !ControlHelper::AreSameObject(later, second);
                laterRequestStatus = later->TryGetVector3(L"Position", &laterPosition);
            }
        });

        VERIFY_IS_TRUE(firstNotNull);
        VERIFY_IS_TRUE(secondNotNull);
        VERIFY_IS_TRUE(distinct);
        VERIFY_ARE_EQUAL(CompositionGetValueStatus::Succeeded, firstPositionStatus);
        VERIFY_ARE_EQUAL(CompositionGetValueStatus::Succeeded, secondPositionStatus);
        VERIFY_ARE_EQUAL(CompositionGetValueStatus::Succeeded, otherPositionStatus);
        VERIFY_ARE_EQUAL(0.0f, secondPosition.x);
        VERIFY_ARE_EQUAL(0.0f, secondPosition.y);
        VERIFY_ARE_EQUAL(0.0f, secondPosition.z);
        VERIFY_ARE_EQUAL(CompositionGetValueStatus::Succeeded, probeInFirst);
        VERIFY_ARE_EQUAL(3.5f, probeValue);
        VERIFY_ARE_EQUAL(CompositionGetValueStatus::NotFound, probeInSecond);
        VERIFY_ARE_EQUAL(CompositionGetValueStatus::Succeeded, secondAfterClose);
        VERIFY_IS_TRUE(laterDistinctFromSecond);
        VERIFY_ARE_EQUAL(CompositionGetValueStatus::Succeeded, laterRequestStatus);
        VERIFY_ARE_EQUAL(0.0f, laterPosition.x);
        VERIFY_ARE_EQUAL(0.0f, laterPosition.y);
    }

} } } } } }
