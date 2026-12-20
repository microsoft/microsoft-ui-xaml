// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <cmath>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>
#include <d3d11.h>
#include <DocumentSource.h>
#include <PrintPreview.h>
#include <windows.graphics.printing.h>
#include <wil/resource.h>
#include <wrl/client.h>
#include <wrl/implements.h>
#include <XamlTailored.h>
#include "../graphics/GraphicsCoverageTestHelpers.h"

// Plays the print system and the print dialog's preview pane for one preview page of a PrintDocument, and reads the
// previewed page back as pixels. Header-only; XAML objects are created, used and released on the UI thread only.
namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Printing { namespace PrintPreview {

    const DWORD c_drawTimeoutMs = 10000;

    // What the stand-in preview pane received. DrawPage runs on the UI thread and the test thread reads afterwards.
    struct PreviewCapture
    {
        std::mutex lock;
        std::vector<std::pair<PageCountType, UINT32>> pageCounts;
        int drawCount = 0;
        UINT32 drawnPage = 0;
        float dpiX = 0.0f;
        float dpiY = 0.0f;
        UINT width = 0;
        UINT height = 0;
        HRESULT readbackResult = E_PENDING;
        std::vector<UINT32> argb; // width * height, row-major
        int pageDescriptionRequests = 0;
        wil::unique_event drawn{ wil::EventOptions::ManualReset };
    };

    // Copies the BGRA preview image into capture.argb through a CPU-readable staging texture.
    inline HRESULT ReadSurface(IDXGISurface* surface, PreviewCapture& capture)
    {
        DXGI_SURFACE_DESC surfaceDesc = {};
        HRESULT hr = surface->GetDesc(&surfaceDesc);
        if (FAILED(hr))
        {
            return hr;
        }

        capture.width = surfaceDesc.Width;
        capture.height = surfaceDesc.Height;
        if (surfaceDesc.Format != DXGI_FORMAT_B8G8R8A8_UNORM)
        {
            LOG_OUTPUT(L"Unexpected preview image format %d.", static_cast<int>(surfaceDesc.Format));
            return E_NOTIMPL;
        }

        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
        hr = surface->QueryInterface(IID_PPV_ARGS(&texture));
        if (FAILED(hr))
        {
            return hr;
        }

        Microsoft::WRL::ComPtr<ID3D11Device> device;
        texture->GetDevice(&device);
        D3D11_TEXTURE2D_DESC stagingDesc = {};
        texture->GetDesc(&stagingDesc);
        stagingDesc.Usage = D3D11_USAGE_STAGING;
        stagingDesc.BindFlags = 0;
        stagingDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        stagingDesc.MiscFlags = 0;

        Microsoft::WRL::ComPtr<ID3D11Texture2D> staging;
        hr = device->CreateTexture2D(&stagingDesc, nullptr, &staging);
        if (FAILED(hr))
        {
            return hr;
        }

        Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
        device->GetImmediateContext(&context);
        context->CopyResource(staging.Get(), texture.Get());

        D3D11_MAPPED_SUBRESOURCE mapped = {};
        hr = context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped);
        if (FAILED(hr))
        {
            return hr;
        }
        auto unmap = wil::scope_exit([&]() { context->Unmap(staging.Get(), 0); });

        capture.argb.assign(static_cast<size_t>(surfaceDesc.Width) * surfaceDesc.Height, 0);
        for (UINT y = 0; y < surfaceDesc.Height; ++y)
        {
            const BYTE* row = static_cast<const BYTE*>(mapped.pData) + static_cast<size_t>(y) * mapped.RowPitch;
            for (UINT x = 0; x < surfaceDesc.Width; ++x)
            {
                const BYTE* pixel = row + static_cast<size_t>(x) * 4;
                capture.argb[static_cast<size_t>(y) * surfaceDesc.Width + x] =
                    (static_cast<UINT32>(pixel[3]) << 24) | (static_cast<UINT32>(pixel[2]) << 16) | (static_cast<UINT32>(pixel[1]) << 8) | pixel[0];
            }
        }

        return S_OK;
    }

    // The print dialog's preview pane: records the page count and reads back each drawn page.
    class PreviewDxgiTarget : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IPrintPreviewDxgiPackageTarget>
    {
    public:
        explicit PreviewDxgiTarget(std::shared_ptr<PreviewCapture> capture) : m_capture(std::move(capture)) {}

        IFACEMETHODIMP SetJobPageCount(PageCountType countType, UINT32 count) override
        {
            std::lock_guard<std::mutex> guard(m_capture->lock);
            m_capture->pageCounts.emplace_back(countType, count);
            return S_OK;
        }

        IFACEMETHODIMP DrawPage(UINT32 jobPageNumber, IDXGISurface* pageImage, FLOAT dpiX, FLOAT dpiY) override
        {
            std::lock_guard<std::mutex> guard(m_capture->lock);
            ++m_capture->drawCount;
            m_capture->drawnPage = jobPageNumber;
            m_capture->dpiX = dpiX;
            m_capture->dpiY = dpiY;
            m_capture->readbackResult = pageImage ? ReadSurface(pageImage, *m_capture) : E_POINTER;
            m_capture->drawn.SetEvent();
            return S_OK;
        }

        IFACEMETHODIMP InvalidatePreview() override
        {
            return S_OK;
        }

    private:
        std::shared_ptr<PreviewCapture> m_capture;
    };

    // The document package target handed to IPrintDocumentPageSource for the preview phase.
    class PreviewPackageTarget : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IPrintDocumentPackageTarget>
    {
    public:
        explicit PreviewPackageTarget(Microsoft::WRL::ComPtr<IPrintPreviewDxgiPackageTarget> previewTarget) : m_previewTarget(std::move(previewTarget)) {}

        IFACEMETHODIMP GetPackageTargetTypes(UINT32* targetCount, GUID** targetTypes) override
        {
            *targetCount = 0;
            *targetTypes = static_cast<GUID*>(::CoTaskMemAlloc(sizeof(GUID)));
            if (*targetTypes == nullptr)
            {
                return E_OUTOFMEMORY;
            }

            (*targetTypes)[0] = ID_PREVIEWPACKAGETARGET_DXGI;
            *targetCount = 1;
            return S_OK;
        }

        IFACEMETHODIMP GetPackageTarget(REFGUID guidTargetType, REFIID riid, void** ppvTarget) override
        {
            *ppvTarget = nullptr;
            if (guidTargetType != ID_PREVIEWPACKAGETARGET_DXGI)
            {
                return E_NOINTERFACE;
            }

            return m_previewTarget.CopyTo(riid, ppvTarget);
        }

        IFACEMETHODIMP Cancel() override
        {
            return S_OK;
        }

    private:
        Microsoft::WRL::ComPtr<IPrintPreviewDxgiPackageTarget> m_previewTarget;
    };

    // The print settings passed to Paginate: every page has the given size and is fully imageable.
    class PrintTaskOptionsDouble : public Microsoft::WRL::RuntimeClass<ABI::Windows::Graphics::Printing::IPrintTaskOptionsCore>
    {
        InspectableClass(L"Microsoft.UI.Xaml.Tests.Foundation.Printing.PrintTaskOptionsDouble", BaseTrust);

    public:
        PrintTaskOptionsDouble(float pageWidth, float pageHeight, std::shared_ptr<PreviewCapture> capture)
            : m_pageWidth(pageWidth), m_pageHeight(pageHeight), m_capture(std::move(capture)) {}

        IFACEMETHODIMP GetPageDescription(UINT32, ABI::Windows::Graphics::Printing::PrintPageDescription* description) override
        {
            {
                std::lock_guard<std::mutex> guard(m_capture->lock);
                ++m_capture->pageDescriptionRequests;
            }

            *description = {};
            description->PageSize = { m_pageWidth, m_pageHeight };
            description->ImageableRect = { 0.0f, 0.0f, m_pageWidth, m_pageHeight };
            description->DpiX = 96;
            description->DpiY = 96;
            return S_OK;
        }

    private:
        float m_pageWidth;
        float m_pageHeight;
        std::shared_ptr<PreviewCapture> m_capture;
    };

    // The app side of the preview; only touched on the UI thread.
    struct PreviewApp
    {
        int paginateCount = 0;
        HRESULT setPageCountResult = E_PENDING;
        int requestedPage = 0;
        HRESULT setPreviewPageResult = E_PENDING;
        ::Microsoft::UI::Xaml::UIElement^ page = nullptr;
    };

    // The print system's calls into the document source. The COM pointers are released on the UI thread.
    struct PrintSystemCalls
    {
        Microsoft::WRL::ComPtr<IPrintDocumentPageSource> pageSource;
        Microsoft::WRL::ComPtr<IPrintPreviewPageCollection> pageCollection;
        HRESULT initializeResult = E_PENDING;
        HRESULT collectionResult = E_PENDING;
        HRESULT paginateResult = E_PENDING;
        HRESULT makePageResult = E_PENDING;
    };

    inline int Channel(UINT32 argb, int shift)
    {
        return static_cast<int>((argb >> shift) & 0xFF);
    }

    inline int Red(UINT32 argb) { return Channel(argb, 16); }
    inline int Green(UINT32 argb) { return Channel(argb, 8); }
    inline int Blue(UINT32 argb) { return Channel(argb, 0); }

    using Graphics::IsNearColor;

    // Previews one page of the given size. The preview pane is the page size, so one page DIP maps to dpi / 96 image pixels.
    class PrintPreviewHarness
    {
    public:
        PrintPreviewHarness(float pageWidth, float pageHeight)
            : m_pageWidth(pageWidth), m_pageHeight(pageHeight)
        {
            m_previewTarget = Microsoft::WRL::Make<PreviewDxgiTarget>(m_capture);
            m_packageTarget = Microsoft::WRL::Make<PreviewPackageTarget>(m_previewTarget);
            m_options = Microsoft::WRL::Make<PrintTaskOptionsDouble>(pageWidth, pageHeight, m_capture);
        }

        ~PrintPreviewHarness()
        {
            Release();
        }

        PrintPreviewHarness(const PrintPreviewHarness&) = delete;
        PrintPreviewHarness& operator=(const PrintPreviewHarness&) = delete;

        // UI thread: creates the PrintDocument whose Paginate/GetPreviewPage handlers preview 'page' as the only page.
        void AttachOnUIThread(::Microsoft::UI::Xaml::UIElement^ page)
        {
            using namespace ::Microsoft::UI::Xaml::Printing;

            m_app->page = page;
            m_document = ref new PrintDocument();

            auto app = m_app;
            m_paginateToken = m_document->Paginate += ref new PaginateEventHandler(
                [app](Platform::Object^ sender, PaginateEventArgs^)
                {
                    ++app->paginateCount;
                    try
                    {
                        safe_cast<PrintDocument^>(sender)->SetPreviewPageCount(1, PreviewPageCountType::Final);
                        app->setPageCountResult = S_OK;
                    }
                    catch (Platform::Exception^ e)
                    {
                        app->setPageCountResult = e->HResult;
                    }
                });
            m_previewPageToken = m_document->GetPreviewPage += ref new GetPreviewPageEventHandler(
                [app](Platform::Object^ sender, GetPreviewPageEventArgs^ args)
                {
                    app->requestedPage = args->PageNumber;
                    try
                    {
                        safe_cast<PrintDocument^>(sender)->SetPreviewPage(args->PageNumber, app->page);
                        app->setPreviewPageResult = S_OK;
                    }
                    catch (Platform::Exception^ e)
                    {
                        app->setPreviewPageResult = e->HResult;
                    }
                });

            Platform::Object^ managedDocumentSource = m_document->DocumentSource;
            auto documentSource = reinterpret_cast<IInspectable*>(managedDocumentSource);
            VERIFY_SUCCEEDED(documentSource->QueryInterface(IID_PPV_ARGS(&m_calls->pageSource)));
        }

        // Test thread: makes the print system's preview calls from an MTA thread, waits for the page to be drawn and
        // verifies the preview pane received one final page drawn from the explicit page size.
        bool Preview()
        {
            if (!m_calls->pageSource)
            {
                VERIFY_FAIL(L"AttachOnUIThread did not provide a page source.");
                return false;
            }

            auto calls = m_calls;
            auto packageTarget = m_packageTarget;
            auto options = m_options;
            const float paneWidth = m_pageWidth;
            const float paneHeight = m_pageHeight;
            std::thread printSystem([calls, packageTarget, options, paneWidth, paneHeight]()
            {
                calls->initializeResult = ::RoInitialize(RO_INIT_MULTITHREADED);
                if (FAILED(calls->initializeResult))
                {
                    return;
                }

                calls->collectionResult = calls->pageSource->GetPreviewPageCollection(packageTarget.Get(), &calls->pageCollection);
                if (SUCCEEDED(calls->collectionResult) && calls->pageCollection)
                {
                    calls->paginateResult = calls->pageCollection->Paginate(1, options.Get());
                    calls->makePageResult = calls->pageCollection->MakePage(1, paneWidth, paneHeight);
                }

                ::RoUninitialize();
            });
            printSystem.join();

            VERIFY_SUCCEEDED(calls->initializeResult);
            VERIFY_ARE_EQUAL(S_OK, calls->collectionResult);
            VERIFY_ARE_EQUAL(S_OK, calls->paginateResult);
            VERIFY_ARE_EQUAL(S_OK, calls->makePageResult);

            LOG_OUTPUT(L"Waiting for the preview page to be drawn.");
            const bool drawn = m_capture->drawn.wait(c_drawTimeoutMs);
            test_infra::TestServices::WindowHelper->WaitForIdle();

            auto app = m_app;
            ::Microsoft::UI::Xaml::Tests::Common::RunOnUIThread([app]()
            {
                LOG_OUTPUT(L"Paginate x%d -> 0x%08X; GetPreviewPage(%d) -> 0x%08X.", app->paginateCount,
                    static_cast<unsigned int>(app->setPageCountResult), app->requestedPage, static_cast<unsigned int>(app->setPreviewPageResult));
                VERIFY_ARE_EQUAL(1, app->paginateCount);
                VERIFY_ARE_EQUAL(S_OK, app->setPageCountResult);
                VERIFY_ARE_EQUAL(1, app->requestedPage);
                VERIFY_ARE_EQUAL(S_OK, app->setPreviewPageResult);
            });

            VERIFY_IS_TRUE(drawn);
            std::lock_guard<std::mutex> guard(m_capture->lock);
            LOG_OUTPUT(L"DrawPage x%d for page %u at %f x %f dpi; image %u x %u for a %f x %f page; readback 0x%08X.",
                m_capture->drawCount, m_capture->drawnPage, m_capture->dpiX, m_capture->dpiY, m_capture->width, m_capture->height,
                m_pageWidth, m_pageHeight, static_cast<unsigned int>(m_capture->readbackResult));

            VERIFY_ARE_EQUAL(static_cast<size_t>(1), m_capture->pageCounts.size());
            if (!m_capture->pageCounts.empty())
            {
                VERIFY_ARE_EQUAL(static_cast<int>(PageCountType::FinalPageCount), static_cast<int>(m_capture->pageCounts[0].first));
                VERIFY_ARE_EQUAL(1u, m_capture->pageCounts[0].second);
            }

            VERIFY_IS_GREATER_THAN(m_capture->pageDescriptionRequests, 0);
            VERIFY_ARE_EQUAL(1, m_capture->drawCount);
            VERIFY_ARE_EQUAL(1u, m_capture->drawnPage);
            VERIFY_IS_GREATER_THAN(m_capture->dpiX, 0.0f);
            VERIFY_ARE_EQUAL(m_capture->dpiX, m_capture->dpiY);
            VERIFY_ARE_EQUAL(S_OK, m_capture->readbackResult);

            // The image is the requested pane (the explicit page size) at the reported dpi.
            const float scale = m_capture->dpiX / 96.0f;
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(static_cast<float>(m_capture->width) - m_pageWidth * scale), 1.0f);
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(static_cast<float>(m_capture->height) - m_pageHeight * scale), 1.0f);
            VERIFY_ARE_EQUAL(static_cast<size_t>(m_capture->width) * m_capture->height, m_capture->argb.size());

            m_previewed = drawn && m_capture->readbackResult == S_OK && m_capture->width > 0 && m_capture->height > 0 &&
                m_capture->argb.size() == static_cast<size_t>(m_capture->width) * m_capture->height;
            return m_previewed;
        }

        // ARGB of the image pixel covering page point (x, y) in DIPs. False for points outside the image.
        bool TryGetPixel(float x, float y, UINT32* argb)
        {
            *argb = 0;
            std::lock_guard<std::mutex> guard(m_capture->lock);
            if (!m_previewed || x < 0.0f || y < 0.0f)
            {
                return false;
            }

            const UINT px = static_cast<UINT>(x * m_capture->width / m_pageWidth);
            const UINT py = static_cast<UINT>(y * m_capture->height / m_pageHeight);
            if (px >= m_capture->width || py >= m_capture->height)
            {
                return false;
            }

            *argb = m_capture->argb[static_cast<size_t>(py) * m_capture->width + px];
            return true;
        }

        UINT32 Pixel(float x, float y)
        {
            UINT32 argb = 0;
            VERIFY_IS_TRUE(TryGetPixel(x, y, &argb));
            return argb;
        }

        void VerifyColor(const wchar_t* description, float x, float y, UINT32 expectedArgb, int tolerance = 2)
        {
            const UINT32 actual = Pixel(x, y);
            LOG_OUTPUT(L"%s at (%.0f, %.0f): 0x%08X, expected 0x%08X.", description, x, y, actual, expectedArgb);
            VERIFY_IS_TRUE(IsNearColor(actual, expectedArgb, tolerance));
        }

        // UI thread release of the handlers, the document, the page and the document source. Must not throw.
        void Release() noexcept
        {
            try
            {
                auto app = m_app;
                auto calls = m_calls;
                ::Microsoft::UI::Xaml::Tests::Common::RunOnUIThread([this, app, calls]()
                {
                    try
                    {
                        if (m_document)
                        {
                            m_document->Paginate -= m_paginateToken;
                            m_document->GetPreviewPage -= m_previewPageToken;
                        }
                    }
                    catch (...)
                    {
                        LOG_OUTPUT(L"Detaching the print document handlers failed.");
                    }

                    app->page = nullptr;
                    calls->pageCollection = nullptr;
                    calls->pageSource = nullptr;
                    m_document = nullptr;
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Releasing the print document on the UI thread failed.");
            }
        }

    private:
        float m_pageWidth;
        float m_pageHeight;
        bool m_previewed = false;
        std::shared_ptr<PreviewCapture> m_capture = std::make_shared<PreviewCapture>();
        std::shared_ptr<PreviewApp> m_app = std::make_shared<PreviewApp>();
        std::shared_ptr<PrintSystemCalls> m_calls = std::make_shared<PrintSystemCalls>();
        Microsoft::WRL::ComPtr<PreviewDxgiTarget> m_previewTarget;
        Microsoft::WRL::ComPtr<PreviewPackageTarget> m_packageTarget;
        Microsoft::WRL::ComPtr<PrintTaskOptionsDouble> m_options;
        ::Microsoft::UI::Xaml::Printing::PrintDocument^ m_document = nullptr;
        ::Windows::Foundation::EventRegistrationToken m_paginateToken = {};
        ::Windows::Foundation::EventRegistrationToken m_previewPageToken = {};
    };

} } } } } } }
