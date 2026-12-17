// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "PopupPrintPreviewCoverageIntegrationTests.h"

#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <d3d11.h>
#include <d2derr.h>
#include <DocumentSource.h>
#include <PrintPreview.h>
#include <windows.graphics.printing.h>
#include <wil/resource.h>
#include <wrl/implements.h>
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using Microsoft::WRL::ComPtr;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Printing {

    namespace
    {
        const float c_pageWidth = 300.0f;
        const float c_pageHeight = 200.0f;
        const UINT32 c_white = 0xFFFFFFFF;
        const UINT32 c_gray = 0xFFC0C0C0;
        const UINT32 c_red = 0xFFFF0000;
        const UINT32 c_green = 0xFF00FF00;

        struct PageImage
        {
            UINT32 pageNumber = 0;
            HRESULT readback = E_PENDING;
            UINT width = 0;
            UINT height = 0;
            std::vector<UINT32> argb;
        };

        // What the stand-in preview pane received; DrawPage runs on the UI thread. The next 'failDrawsRemaining' DrawPage
        // calls fail with 'drawFailure' without capturing the page.
        struct PreviewCapture
        {
            std::mutex lock;
            std::condition_variable drawn;
            std::vector<PageImage> pages;
            int failDrawsRemaining = 0;
            HRESULT drawFailure = S_OK;
            int failedDraws = 0;
        };

        HRESULT ReadSurface(IDXGISurface* surface, PageImage& image)
        {
            DXGI_SURFACE_DESC desc = {};
            RETURN_IF_FAILED(surface->GetDesc(&desc));
            RETURN_HR_IF(E_NOTIMPL, desc.Format != DXGI_FORMAT_B8G8R8A8_UNORM);

            ComPtr<ID3D11Texture2D> texture;
            RETURN_IF_FAILED(surface->QueryInterface(IID_PPV_ARGS(&texture)));
            ComPtr<ID3D11Device> device;
            texture->GetDevice(&device);
            D3D11_TEXTURE2D_DESC stagingDesc = {};
            texture->GetDesc(&stagingDesc);
            stagingDesc.Usage = D3D11_USAGE_STAGING;
            stagingDesc.BindFlags = 0;
            stagingDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            stagingDesc.MiscFlags = 0;
            ComPtr<ID3D11Texture2D> staging;
            RETURN_IF_FAILED(device->CreateTexture2D(&stagingDesc, nullptr, &staging));
            ComPtr<ID3D11DeviceContext> context;
            device->GetImmediateContext(&context);
            context->CopyResource(staging.Get(), texture.Get());

            D3D11_MAPPED_SUBRESOURCE mapped = {};
            RETURN_IF_FAILED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped));
            auto unmap = wil::scope_exit([&]() { context->Unmap(staging.Get(), 0); });

            image.width = desc.Width;
            image.height = desc.Height;
            image.argb.resize(static_cast<size_t>(desc.Width) * desc.Height);
            for (UINT y = 0; y < desc.Height; ++y)
            {
                memcpy(&image.argb[static_cast<size_t>(y) * desc.Width], static_cast<const BYTE*>(mapped.pData) + static_cast<size_t>(y) * mapped.RowPitch, desc.Width * 4);
            }
            return S_OK;
        }

        class PreviewDxgiTarget : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IPrintPreviewDxgiPackageTarget>
        {
        public:
            explicit PreviewDxgiTarget(std::shared_ptr<PreviewCapture> capture) : m_capture(std::move(capture)) {}

            IFACEMETHODIMP SetJobPageCount(PageCountType, UINT32) override { return S_OK; }
            IFACEMETHODIMP InvalidatePreview() override { return S_OK; }

            IFACEMETHODIMP DrawPage(UINT32 jobPageNumber, IDXGISurface* pageImage, FLOAT, FLOAT) override
            {
                {
                    std::lock_guard<std::mutex> guard(m_capture->lock);
                    if (m_capture->failDrawsRemaining > 0)
                    {
                        --m_capture->failDrawsRemaining;
                        ++m_capture->failedDraws;
                        return m_capture->drawFailure;
                    }
                }

                PageImage image;
                image.pageNumber = jobPageNumber;
                image.readback = pageImage ? ReadSurface(pageImage, image) : E_POINTER;
                {
                    std::lock_guard<std::mutex> guard(m_capture->lock);
                    m_capture->pages.push_back(std::move(image));
                }
                m_capture->drawn.notify_all();
                return S_OK;
            }

        private:
            std::shared_ptr<PreviewCapture> m_capture;
        };

        class PreviewPackageTarget : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IPrintDocumentPackageTarget>
        {
        public:
            explicit PreviewPackageTarget(ComPtr<IPrintPreviewDxgiPackageTarget> target) : m_target(std::move(target)) {}

            IFACEMETHODIMP GetPackageTargetTypes(UINT32* targetCount, GUID** targetTypes) override
            {
                *targetCount = 0;
                *targetTypes = static_cast<GUID*>(::CoTaskMemAlloc(sizeof(GUID)));
                RETURN_IF_NULL_ALLOC(*targetTypes);
                (*targetTypes)[0] = ID_PREVIEWPACKAGETARGET_DXGI;
                *targetCount = 1;
                return S_OK;
            }

            IFACEMETHODIMP GetPackageTarget(REFGUID targetType, REFIID riid, void** target) override
            {
                *target = nullptr;
                RETURN_HR_IF(E_NOINTERFACE, targetType != ID_PREVIEWPACKAGETARGET_DXGI);
                return m_target.CopyTo(riid, target);
            }

            IFACEMETHODIMP Cancel() override { return S_OK; }

        private:
            ComPtr<IPrintPreviewDxgiPackageTarget> m_target;
        };

        // Every page has the explicit test page size and is fully imageable.
        class PrintTaskOptionsDouble : public Microsoft::WRL::RuntimeClass<ABI::Windows::Graphics::Printing::IPrintTaskOptionsCore>
        {
            InspectableClass(L"Microsoft.UI.Xaml.Tests.Foundation.Printing.PopupPrintTaskOptionsDouble", BaseTrust);

        public:
            IFACEMETHODIMP GetPageDescription(UINT32, ABI::Windows::Graphics::Printing::PrintPageDescription* description) override
            {
                *description = {};
                description->PageSize = { c_pageWidth, c_pageHeight };
                description->ImageableRect = { 0.0f, 0.0f, c_pageWidth, c_pageHeight };
                description->DpiX = 96;
                description->DpiY = 96;
                return S_OK;
            }
        };

        // App side of the preview: page N of the document is pages[N - 1]. UI thread only.
        struct PreviewApp
        {
            int paginateCount = 0;
            HRESULT pageCountResult = E_PENDING;
            HRESULT previewPageResult = S_OK;
            std::vector<int> requestedPages;
            std::vector<xaml::UIElement^> pages;
        };

        struct PrintSystemCalls
        {
            ComPtr<IPrintDocumentPageSource> pageSource;
            ComPtr<IPrintPreviewPageCollection> pageCollection;
        };

        // Makes a print-system call from an MTA thread, like the print dialog does.
        HRESULT CallFromMta(std::function<HRESULT()> call)
        {
            auto result = std::make_shared<HRESULT>(E_PENDING);
            std::thread printSystem([call, result]()
            {
                *result = ::RoInitialize(RO_INIT_MULTITHREADED);
                if (SUCCEEDED(*result))
                {
                    *result = call();
                    ::RoUninitialize();
                }
            });
            printSystem.join();
            return *result;
        }

        // Asks the preview pane for one page and waits (bounded) until it is drawn.
        bool MakePage(const std::shared_ptr<PrintSystemCalls>& calls, const std::shared_ptr<PreviewCapture>& capture, UINT32 pageNumber, PageImage* image)
        {
            // MakePage posts the drawing to the UI thread, so the page may be captured before MakePage returns:
            // take the page count before triggering it.
            size_t expected = 0;
            {
                std::lock_guard<std::mutex> countGuard(capture->lock);
                expected = capture->pages.size() + 1;
            }
            const HRESULT hr = CallFromMta([calls, pageNumber]() { return calls->pageCollection->MakePage(pageNumber, c_pageWidth, c_pageHeight); });
            VERIFY_ARE_EQUAL(S_OK, hr);

            std::unique_lock<std::mutex> guard(capture->lock);
            const bool drawn = SUCCEEDED(hr) && capture->drawn.wait_for(guard, std::chrono::seconds(10), [&]() { return capture->pages.size() >= expected; });
            VERIFY_IS_TRUE(drawn);
            if (!drawn)
            {
                return false;
            }

            *image = capture->pages[expected - 1];
            LOG_OUTPUT(L"MakePage(%u): drew page %u, %ux%u, readback 0x%08X.", pageNumber, image->pageNumber, image->width, image->height, static_cast<unsigned int>(image->readback));
            VERIFY_ARE_EQUAL(pageNumber, image->pageNumber);
            VERIFY_ARE_EQUAL(S_OK, image->readback);
            return image->readback == S_OK && image->width > 0 && image->height > 0 && image->argb.size() == static_cast<size_t>(image->width) * image->height;
        }

        bool IsNear(UINT32 actual, UINT32 expected)
        {
            for (int shift = 0; shift < 32; shift += 8)
            {
                if (abs(static_cast<int>((actual >> shift) & 0xFF) - static_cast<int>((expected >> shift) & 0xFF)) > 12) { return false; }
            }
            return true;
        }

        // Verifies the color at page point (x, y) in DIPs.
        void VerifyPixel(const PageImage& image, const wchar_t* what, float x, float y, UINT32 expected)
        {
            const UINT px = static_cast<UINT>(x * image.width / c_pageWidth);
            const UINT py = static_cast<UINT>(y * image.height / c_pageHeight);
            VERIFY_IS_TRUE(px < image.width && py < image.height);
            const UINT32 argb = (px < image.width && py < image.height) ? image.argb[static_cast<size_t>(py) * image.width + px] : 0;
            LOG_OUTPUT(L"%s at (%.0f, %.0f): 0x%08X, expected 0x%08X.", what, x, y, argb, expected);
            VERIFY_IS_TRUE(IsNear(argb, expected));
        }

        // Page background, no green (unparented popup) anywhere and, if expected, the red popup child only over the page
        // rect [left, left + 48) x [top, top + 24).
        void VerifyPrintedPage(const PageImage& image, UINT32 background, bool expectPopup, float left, float top)
        {
            const float scale = image.width / c_pageWidth;
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(image.height - c_pageHeight * scale), 1.0f);
            VerifyPixel(image, L"page top-left", 4, 4, background);
            VerifyPixel(image, L"page bottom-right", c_pageWidth - 4, c_pageHeight - 4, background);

            int red = 0;
            int green = 0;
            float minX = c_pageWidth, minY = c_pageHeight, maxX = -1.0f, maxY = -1.0f;
            for (UINT y = 0; y < image.height; ++y)
            {
                for (UINT x = 0; x < image.width; ++x)
                {
                    const UINT32 argb = image.argb[static_cast<size_t>(y) * image.width + x];
                    green += IsNear(argb, c_green) ? 1 : 0;
                    if (IsNear(argb, c_red))
                    {
                        ++red;
                        minX = (std::min)(minX, x / scale);
                        maxX = (std::max)(maxX, (x + 1) / scale);
                        minY = (std::min)(minY, y / scale);
                        maxY = (std::max)(maxY, (y + 1) / scale);
                    }
                }
            }
            LOG_OUTPUT(L"Red pixels %d in [%.1f, %.1f) x [%.1f, %.1f); green pixels %d.", red, minX, maxX, minY, maxY, green);
            VERIFY_ARE_EQUAL(0, green);
            if (!expectPopup)
            {
                VERIFY_ARE_EQUAL(0, red);
                return;
            }

            VERIFY_IS_TRUE(minX >= left - 1 && maxX <= left + 49 && minY >= top - 1 && maxY <= top + 25);
            VerifyPixel(image, L"child top-left", left + 3, top + 3, c_red);
            VerifyPixel(image, L"child bottom-right", left + 45, top + 21, c_red);
        }

        xaml_media::SolidColorBrush^ Solid(UINT32 argb)
        {
            return ref new xaml_media::SolidColorBrush(Microsoft::UI::ColorHelper::FromArgb(
                static_cast<BYTE>(argb >> 24), static_cast<BYTE>(argb >> 16), static_cast<BYTE>(argb >> 8), static_cast<BYTE>(argb)));
        }

        xaml_controls::Canvas^ CreatePage(xaml_controls::Canvas^ host, UINT32 background, double x, double y)
        {
            auto page = ref new xaml_controls::Canvas();
            page->Width = c_pageWidth;
            page->Height = c_pageHeight;
            page->Background = Solid(background);
            xaml_controls::Canvas::SetLeft(page, x);
            xaml_controls::Canvas::SetTop(page, y);
            host->Children->Append(page);
            return page;
        }

        xaml_primitives::Popup^ CreatePopup(UINT32 color, double horizontalOffset, double verticalOffset)
        {
            auto child = ref new xaml_controls::Border();
            child->Width = 48;
            child->Height = 24;
            child->Background = Solid(color);
            auto popup = ref new xaml_primitives::Popup();
            popup->Child = child;
            popup->HorizontalOffset = horizontalOffset;
            popup->VerticalOffset = verticalOffset;
            return popup;
        }

        bool IsSameObject(Platform::Object^ first, Platform::Object^ second)
        {
            ComPtr<IUnknown> firstUnknown;
            ComPtr<IUnknown> secondUnknown;
            return first && second &&
                SUCCEEDED(reinterpret_cast<IInspectable*>(first)->QueryInterface(IID_PPV_ARGS(&firstUnknown))) &&
                SUCCEEDED(reinterpret_cast<IInspectable*>(second)->QueryInterface(IID_PPV_ARGS(&secondUnknown))) &&
                firstUnknown == secondUnknown;
        }
    }

    bool PopupPrintPreviewCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool PopupPrintPreviewCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void PopupPrintPreviewCoverageIntegrationTests::VerifyPrintPreviewIncludesOpenParentedPopupContent()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 400));

        auto capture = std::make_shared<PreviewCapture>();
        auto app = std::make_shared<PreviewApp>();
        auto calls = std::make_shared<PrintSystemCalls>();
        auto packageTarget = Microsoft::WRL::Make<PreviewPackageTarget>(Microsoft::WRL::Make<PreviewDxgiTarget>(capture));
        auto options = Microsoft::WRL::Make<PrintTaskOptionsDouble>();
        xaml::Printing::PrintDocument^ document = nullptr;
        xaml_primitives::Popup^ parented = nullptr;
        xaml_primitives::Popup^ unparented = nullptr;
        xaml_controls::Canvas^ pageA = nullptr;

        auto release = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    if (parented) { parented->IsOpen = false; }
                    if (unparented) { unparented->IsOpen = false; }
                    parented = nullptr;
                    unparented = nullptr;
                    pageA = nullptr;
                    app->pages.clear();
                    calls->pageCollection = nullptr;
                    calls->pageSource = nullptr;
                    document = nullptr;
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: releasing the print preview objects failed.");
            }
        });

        // Page B (gray) is the origin of the window; page A (white) is offset by (100, 30) with x != y. The parented popup
        // sits at (50, 20) in page A and opens its 48x24 red child 16/28 further, i.e. at (66, 48) in page A.
        RunOnUIThread([&]()
        {
            auto host = ref new xaml_controls::Canvas();
            auto pageB = CreatePage(host, c_gray, 0, 0);
            pageA = CreatePage(host, c_white, 100, 30);
            parented = CreatePopup(c_red, 16, 28);
            xaml_controls::Canvas::SetLeft(parented, 50);
            xaml_controls::Canvas::SetTop(parented, 20);
            pageA->Children->Append(parented);
            // Open over both pages, but not part of either page.
            unparented = CreatePopup(c_green, 180, 140);
            app->pages = { pageA, pageB };
            TestServices::WindowHelper->WindowContent = host;
        });
        TestServices::WindowHelper->WaitForIdle();

        HRESULT pageSourceResult = E_PENDING;
        RunOnUIThread([&]()
        {
            unparented->XamlRoot = pageA->XamlRoot;
            parented->IsOpen = true;
            unparented->IsOpen = true;

            document = ref new xaml::Printing::PrintDocument();
            document->Paginate += ref new xaml::Printing::PaginateEventHandler([app](Platform::Object^ sender, xaml::Printing::PaginateEventArgs^)
            {
                ++app->paginateCount;
                try
                {
                    safe_cast<xaml::Printing::PrintDocument^>(sender)->SetPreviewPageCount(2, xaml::Printing::PreviewPageCountType::Final);
                    app->pageCountResult = S_OK;
                }
                catch (Platform::Exception^ e)
                {
                    app->pageCountResult = e->HResult;
                }
            });
            document->GetPreviewPage += ref new xaml::Printing::GetPreviewPageEventHandler([app](Platform::Object^ sender, xaml::Printing::GetPreviewPageEventArgs^ args)
            {
                app->requestedPages.push_back(args->PageNumber);
                try
                {
                    if (args->PageNumber >= 1 && args->PageNumber <= static_cast<int>(app->pages.size()))
                    {
                        safe_cast<xaml::Printing::PrintDocument^>(sender)->SetPreviewPage(args->PageNumber, app->pages[args->PageNumber - 1]);
                    }
                }
                catch (Platform::Exception^ e)
                {
                    app->previewPageResult = e->HResult;
                }
            });

            Platform::Object^ documentSource = document->DocumentSource;
            pageSourceResult = reinterpret_cast<IInspectable*>(documentSource)->QueryInterface(IID_PPV_ARGS(&calls->pageSource));
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_SUCCEEDED(pageSourceResult);

        // Both popups are open in the window, and the red child is laid out at (66, 48) in page A on screen.
        bool bothOpen = false;
        wf::Point childOnScreen = { -1, -1 };
        RunOnUIThread([&]()
        {
            auto openPopups = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(pageA->XamlRoot);
            bool parentedFound = false;
            bool unparentedFound = false;
            for (unsigned int i = 0; i < openPopups->Size; ++i)
            {
                parentedFound = parentedFound || IsSameObject(openPopups->GetAt(i), parented);
                unparentedFound = unparentedFound || IsSameObject(openPopups->GetAt(i), unparented);
            }
            bothOpen = parentedFound && unparentedFound;
            childOnScreen = parented->Child->TransformToVisual(pageA)->TransformPoint(wf::Point(0, 0));
        });
        VERIFY_IS_TRUE(bothOpen);
        VERIFY_ARE_EQUAL(66.0f, childOnScreen.X);
        VERIFY_ARE_EQUAL(48.0f, childOnScreen.Y);
        VERIFY_IS_NOT_NULL(calls->pageSource.Get());
        if (!calls->pageSource)
        {
            return;
        }

        VERIFY_ARE_EQUAL(S_OK, CallFromMta([calls, packageTarget]() { return calls->pageSource->GetPreviewPageCollection(packageTarget.Get(), &calls->pageCollection); }));
        VERIFY_IS_NOT_NULL(calls->pageCollection.Get());
        if (!calls->pageCollection)
        {
            return;
        }
        VERIFY_ARE_EQUAL(S_OK, CallFromMta([calls, options]() { return calls->pageCollection->Paginate(1, options.Get()); }));

        PageImage first;
        PageImage second;
        PageImage third;
        const bool printed = MakePage(calls, capture, 1, &first) && MakePage(calls, capture, 2, &second) && MakePage(calls, capture, 1, &third);
        TestServices::WindowHelper->WaitForIdle();

        int paginateCount = 0;
        HRESULT pageCountResult = E_PENDING;
        HRESULT previewPageResult = E_PENDING;
        std::vector<int> requestedPages;
        RunOnUIThread([&]()
        {
            paginateCount = app->paginateCount;
            pageCountResult = app->pageCountResult;
            previewPageResult = app->previewPageResult;
            requestedPages = app->requestedPages;
        });
        VERIFY_ARE_EQUAL(1, paginateCount);
        VERIFY_ARE_EQUAL(S_OK, pageCountResult);
        VERIFY_ARE_EQUAL(S_OK, previewPageResult);
        VERIFY_IS_TRUE(requestedPages == std::vector<int>({ 1, 2, 1 }));
        if (!printed)
        {
            return;
        }

        VerifyPrintedPage(first, c_white, true, 66, 48);
        // Page A's popup is not part of page B.
        VerifyPrintedPage(second, c_gray, false, 0, 0);
        // Printing page A again prints its popup again.
        VerifyPrintedPage(third, c_white, true, 66, 48);
    }

    void PopupPrintPreviewCoverageIntegrationTests::VerifyPrintPreviewRecoversFromLostTargetAndRejectsAssociatedPage()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 400));

        struct PageResults
        {
            std::vector<int> requestedPages;
            std::vector<HRESULT> setPreviewPageResults;
        };

        auto capture = std::make_shared<PreviewCapture>();
        auto app = std::make_shared<PreviewApp>();
        auto results = std::make_shared<PageResults>();
        auto calls = std::make_shared<PrintSystemCalls>();
        auto packageTarget = Microsoft::WRL::Make<PreviewPackageTarget>(Microsoft::WRL::Make<PreviewDxgiTarget>(capture));
        auto options = Microsoft::WRL::Make<PrintTaskOptionsDouble>();
        xaml::Printing::PrintDocument^ document = nullptr;
        xaml_primitives::Popup^ owner = nullptr;

        auto release = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    owner = nullptr;
                    app->pages.clear();
                    calls->pageCollection = nullptr;
                    calls->pageSource = nullptr;
                    document = nullptr;
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: releasing the print preview objects failed.");
            }
        });

        // Page 1 is a white page in the window. Page 2 is the child of a popup that is neither open nor in the tree, so it
        // is associated with the popup but not active.
        HRESULT pageSourceResult = E_PENDING;
        RunOnUIThread([&]()
        {
            auto host = ref new xaml_controls::Canvas();
            auto page = CreatePage(host, c_white, 0, 0);
            auto associated = ref new xaml_controls::Border();
            associated->Width = c_pageWidth;
            associated->Height = c_pageHeight;
            associated->Background = Solid(c_gray);
            owner = ref new xaml_primitives::Popup();
            owner->Child = associated;
            app->pages = { page, associated };
            TestServices::WindowHelper->WindowContent = host;

            document = ref new xaml::Printing::PrintDocument();
            document->Paginate += ref new xaml::Printing::PaginateEventHandler([app](Platform::Object^ sender, xaml::Printing::PaginateEventArgs^)
            {
                ++app->paginateCount;
                try
                {
                    safe_cast<xaml::Printing::PrintDocument^>(sender)->SetPreviewPageCount(2, xaml::Printing::PreviewPageCountType::Final);
                    app->pageCountResult = S_OK;
                }
                catch (Platform::Exception^ e)
                {
                    app->pageCountResult = e->HResult;
                }
            });
            document->GetPreviewPage += ref new xaml::Printing::GetPreviewPageEventHandler([app, results](Platform::Object^ sender, xaml::Printing::GetPreviewPageEventArgs^ args)
            {
                results->requestedPages.push_back(args->PageNumber);
                HRESULT hr = S_OK;
                try
                {
                    if (args->PageNumber >= 1 && args->PageNumber <= static_cast<int>(app->pages.size()))
                    {
                        safe_cast<xaml::Printing::PrintDocument^>(sender)->SetPreviewPage(args->PageNumber, app->pages[args->PageNumber - 1]);
                    }
                }
                catch (Platform::Exception^ e)
                {
                    hr = e->HResult;
                }
                results->setPreviewPageResults.push_back(hr);
            });

            Platform::Object^ documentSource = document->DocumentSource;
            pageSourceResult = reinterpret_cast<IInspectable*>(documentSource)->QueryInterface(IID_PPV_ARGS(&calls->pageSource));
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_SUCCEEDED(pageSourceResult);
        VERIFY_IS_NOT_NULL(calls->pageSource.Get());
        if (!calls->pageSource)
        {
            return;
        }

        VERIFY_ARE_EQUAL(S_OK, CallFromMta([calls, packageTarget]() { return calls->pageSource->GetPreviewPageCollection(packageTarget.Get(), &calls->pageCollection); }));
        VERIFY_IS_NOT_NULL(calls->pageCollection.Get());
        if (!calls->pageCollection)
        {
            return;
        }
        VERIFY_ARE_EQUAL(S_OK, CallFromMta([calls, options]() { return calls->pageCollection->Paginate(1, options.Get()); }));

        LOG_OUTPUT(L"The preview pane fails the first draw of page 1 with D2DERR_RECREATE_TARGET; the page is drawn again on a new target.");
        {
            std::lock_guard<std::mutex> guard(capture->lock);
            capture->failDrawsRemaining = 1;
            capture->drawFailure = D2DERR_RECREATE_TARGET;
        }
        PageImage recovered;
        const bool printed = MakePage(calls, capture, 1, &recovered);
        int failedDraws = 0;
        {
            std::lock_guard<std::mutex> guard(capture->lock);
            failedDraws = capture->failedDraws;
        }
        VERIFY_ARE_EQUAL(1, failedDraws);
        if (printed)
        {
            VerifyPrintedPage(recovered, c_white, false, 0, 0);
        }

        LOG_OUTPUT(L"Page 2 is associated with a popup outside the tree: SetPreviewPage rejects it and nothing is drawn.");
        size_t pagesBefore = 0;
        {
            std::lock_guard<std::mutex> guard(capture->lock);
            pagesBefore = capture->pages.size();
        }
        const HRESULT makeAssociatedPage = CallFromMta([calls]() { return calls->pageCollection->MakePage(2, c_pageWidth, c_pageHeight); });
        LOG_OUTPUT(L"MakePage(2) returned 0x%08X.", static_cast<unsigned int>(makeAssociatedPage));
        TestServices::WindowHelper->WaitForIdle();

        // GetPreviewPage(2) runs on the UI thread after MakePage posts it; wait (bounded) for its result.
        PageResults observed;
        for (int attempt = 0; attempt < 50; ++attempt)
        {
            RunOnUIThread([&]() { observed = *results; });
            if (observed.setPreviewPageResults.size() >= 2)
            {
                break;
            }
            TestServices::WindowHelper->WaitForIdle();
            Sleep(100);
        }
        size_t pagesAfter = 0;
        {
            std::lock_guard<std::mutex> guard(capture->lock);
            pagesAfter = capture->pages.size();
        }

        int paginateCount = 0;
        HRESULT pageCountResult = E_PENDING;
        RunOnUIThread([&]()
        {
            paginateCount = app->paginateCount;
            pageCountResult = app->pageCountResult;
        });
        VERIFY_ARE_EQUAL(1, paginateCount);
        VERIFY_ARE_EQUAL(S_OK, pageCountResult);
        VERIFY_IS_TRUE(observed.requestedPages == std::vector<int>({ 1, 2 }));
        VERIFY_ARE_EQUAL(static_cast<size_t>(2), observed.setPreviewPageResults.size());
        if (observed.setPreviewPageResults.size() == 2)
        {
            LOG_OUTPUT(L"SetPreviewPage(1) -> 0x%08X, SetPreviewPage(2) -> 0x%08X.",
                static_cast<unsigned int>(observed.setPreviewPageResults[0]), static_cast<unsigned int>(observed.setPreviewPageResults[1]));
            VERIFY_ARE_EQUAL(S_OK, observed.setPreviewPageResults[0]);
            // CPrintPageEventArgs::put_PageVisual rejects an inactive element that is already associated with another
            // parent with E_NER_INVALID_OPERATION.
            const HRESULT c_eNerInvalidOperation = static_cast<HRESULT>(0x800F1000);
            VERIFY_ARE_EQUAL(c_eNerInvalidOperation, observed.setPreviewPageResults[1]);
        }
        VERIFY_ARE_EQUAL(pagesBefore, pagesAfter);
    }

} } } } } }
