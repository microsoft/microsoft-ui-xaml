// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "PanelIntegrationTests.h"

#include <cmath>
#include <mutex>
#include <thread>
#include <vector>
#include <collection.h>
#include <d3d11.h>
#include <DocumentSource.h>
#include <DocumentTarget.h>
#include <PrintPreview.h>
#include <windows.graphics.printing.h>
#include <SafeEventRegistration.h>
#include <StoryboardMonitorWrapper.h>
#include <TestCleanupWrapper.h>
#include <WUCRenderingScopeGuard.h>
#include <XamlTailored.h>

using namespace test_infra;
using namespace Microsoft::UI::Xaml::Tests::Common;

namespace xaml_printing = ::Microsoft::UI::Xaml::Printing;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Framework { namespace Layout {

    namespace
    {
        const double c_childWidth = 100.0;
        const double c_childHeight = 50.0;
        const double c_grownHeight = 100.0;
        const int c_childCount = 3;

        Platform::String^ TranslateYProperty()
        {
            return L"(UIElement.TransitionTarget).(TransitionTarget.CompositeTransform).TranslateY";
        }

        // Compares WinRT object identity through IUnknown, independent of the interface the hats refer to.
        bool AreSameObject(Platform::Object^ first, Platform::Object^ second)
        {
            if (first == nullptr || second == nullptr)
            {
                return first == nullptr && second == nullptr;
            }

            Microsoft::WRL::ComPtr<IUnknown> firstUnknown;
            Microsoft::WRL::ComPtr<IUnknown> secondUnknown;
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(first)->QueryInterface(IID_PPV_ARGS(&firstUnknown)));
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(second)->QueryInterface(IID_PPV_ARGS(&secondUnknown)));
            return firstUnknown.Get() == secondUnknown.Get();
        }

        struct StartedStoryboard
        {
            xaml_animation::Storyboard^ storyboard;
            xaml::UIElement^ target;
        };

        // Written by the storyboard monitor on the UI thread and read only on the UI thread.
        struct StartedLog
        {
            std::vector<StartedStoryboard> entries;
        };

        // The key frame values of every TranslateY key frame animation started for 'target', in order.
        std::vector<double> GetTranslateYKeyFrames(const StartedLog& log, xaml::UIElement^ target, unsigned int* storyboardCount)
        {
            std::vector<double> values;
            *storyboardCount = 0;

            for (const auto& entry : log.entries)
            {
                if (!AreSameObject(entry.target, target))
                {
                    continue;
                }

                ++(*storyboardCount);
                for (xaml_animation::Timeline^ timeline : entry.storyboard->Children)
                {
                    auto animation = dynamic_cast<xaml_animation::DoubleAnimationUsingKeyFrames^>(timeline);
                    if (animation != nullptr && xaml_animation::Storyboard::GetTargetProperty(animation) == TranslateYProperty())
                    {
                        for (unsigned int i = 0; i < animation->KeyFrames->Size; ++i)
                        {
                            values.push_back(animation->KeyFrames->GetAt(i)->Value);
                        }
                    }
                }
            }

            return values;
        }

        xaml_controls::StackPanel^ CreateColumn(std::vector<xaml_shapes::Rectangle^>& children)
        {
            auto panel = ref new xaml_controls::StackPanel();
            panel->VerticalAlignment = xaml::VerticalAlignment::Top;
            panel->Width = c_childWidth;
            panel->UseLayoutRounding = false;

            for (int i = 0; i < c_childCount; ++i)
            {
                auto child = ref new xaml_shapes::Rectangle();
                child->Width = c_childWidth;
                child->Height = c_childHeight;
                child->Fill = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Blue);
                panel->Children->Append(child);
                children.push_back(child);
            }

            return panel;
        }

        // The layout slot is not affected by the transition's render-time translation.
        double OffsetY(xaml::FrameworkElement^ child, xaml::UIElement^ panel)
        {
            VERIFY_IS_TRUE(AreSameObject(xaml_media::VisualTreeHelper::GetParent(child), panel));
            return xaml_controls::Primitives::LayoutInformation::GetLayoutSlot(child).Y;
        }

        // Print preview: the print task options describe a 600x600 page, which the preview pane shows at 300x300.
        const float c_previewPageSize = 600.0f;
        const float c_previewPaneSize = 300.0f;
        const DWORD c_previewTimeoutMs = 10000;
        // The previewed panel: 200x200 at the page origin, with a 20 px border.
        const double c_printedPanelSize = 200.0;
        const double c_printedBorderThickness = 20.0;
        const UINT32 c_opaqueRed = 0xFFFF0000;
        const UINT32 c_opaqueBlue = 0xFF0000FF;
        const UINT32 c_opaqueWhite = 0xFFFFFFFF;

        // A point on the page and the ARGB color expected there in the preview image.
        struct PreviewSample
        {
            const wchar_t* description;
            float x;
            float y;
            UINT32 expectedArgb;
        };

        const PreviewSample c_previewSamples[] =
        {
            { L"left border", 10.0f, 100.0f, c_opaqueBlue },
            { L"top border", 100.0f, 10.0f, c_opaqueBlue },
            { L"right border", 190.0f, 100.0f, c_opaqueBlue },
            { L"bottom border", 100.0f, 190.0f, c_opaqueBlue },
            { L"background", 100.0f, 100.0f, c_opaqueRed },
            { L"page outside the panel", 400.0f, 400.0f, c_opaqueWhite },
        };

        // What the preview package target receives. XAML calls it on its own threads, so every access takes the lock.
        struct PreviewLog
        {
            std::mutex lock;
            std::vector<std::pair<PageCountType, UINT32>> pageCounts;
            int drawCount = 0;
            UINT32 drawnPage = 0;
            float dpiX = 0.0f;
            float dpiY = 0.0f;
            UINT surfaceWidth = 0;
            UINT surfaceHeight = 0;
            HRESULT readbackResult = E_PENDING;
            std::vector<UINT32> samples; // ARGB, one per c_previewSamples entry
            wil::unique_event drawn{ wil::EventOptions::ManualReset };
        };

        // Copies the preview image to a CPU-readable texture and reads the ARGB color at each c_previewSamples point,
        // scaling page coordinates to the image size.
        HRESULT ReadPreviewSamples(IDXGISurface* surface, PreviewLog& log)
        {
            DXGI_SURFACE_DESC surfaceDesc = {};
            HRESULT hr = surface->GetDesc(&surfaceDesc);
            if (FAILED(hr))
            {
                return hr;
            }

            log.surfaceWidth = surfaceDesc.Width;
            log.surfaceHeight = surfaceDesc.Height;
            const bool isBgra = surfaceDesc.Format == DXGI_FORMAT_B8G8R8A8_UNORM;
            if (!isBgra && surfaceDesc.Format != DXGI_FORMAT_R8G8B8A8_UNORM)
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

            log.samples.clear();
            for (const auto& sample : c_previewSamples)
            {
                const UINT x = static_cast<UINT>(sample.x * surfaceDesc.Width / c_previewPageSize);
                const UINT y = static_cast<UINT>(sample.y * surfaceDesc.Height / c_previewPageSize);
                if (x >= surfaceDesc.Width || y >= surfaceDesc.Height)
                {
                    return E_BOUNDS;
                }

                const BYTE* pixel = static_cast<const BYTE*>(mapped.pData) + static_cast<size_t>(y) * mapped.RowPitch + static_cast<size_t>(x) * 4;
                const BYTE red = isBgra ? pixel[2] : pixel[0];
                const BYTE blue = isBgra ? pixel[0] : pixel[2];
                log.samples.push_back((static_cast<UINT32>(pixel[3]) << 24) | (static_cast<UINT32>(red) << 16) | (static_cast<UINT32>(pixel[1]) << 8) | blue);
            }

            return S_OK;
        }

        bool IsCloseColor(UINT32 actual, UINT32 expected)
        {
            for (int shift = 0; shift < 32; shift += 8)
            {
                const int difference = static_cast<int>((actual >> shift) & 0xFF) - static_cast<int>((expected >> shift) & 0xFF);
                if (difference > 2 || difference < -2)
                {
                    return false;
                }
            }
            return true;
        }

        // Stands in for the print dialog's preview pane: records the page count and reads back each drawn page.
        class PreviewDxgiTarget : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IPrintPreviewDxgiPackageTarget>
        {
        public:
            explicit PreviewDxgiTarget(std::shared_ptr<PreviewLog> log) : m_log(std::move(log)) {}

            IFACEMETHODIMP SetJobPageCount(PageCountType countType, UINT32 count) override
            {
                std::lock_guard<std::mutex> guard(m_log->lock);
                m_log->pageCounts.emplace_back(countType, count);
                return S_OK;
            }

            IFACEMETHODIMP DrawPage(UINT32 jobPageNumber, IDXGISurface* pageImage, FLOAT dpiX, FLOAT dpiY) override
            {
                std::lock_guard<std::mutex> guard(m_log->lock);
                ++m_log->drawCount;
                m_log->drawnPage = jobPageNumber;
                m_log->dpiX = dpiX;
                m_log->dpiY = dpiY;
                m_log->readbackResult = pageImage ? ReadPreviewSamples(pageImage, *m_log) : E_POINTER;
                m_log->drawn.SetEvent();
                return S_OK;
            }

            IFACEMETHODIMP InvalidatePreview() override
            {
                return S_OK;
            }

        private:
            std::shared_ptr<PreviewLog> m_log;
        };

        // The document package target the print system passes to IPrintDocumentPageSource for the preview phase.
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

        // The print settings the print system passes to Paginate: every page has the same size.
        class PrintTaskOptionsDouble : public Microsoft::WRL::RuntimeClass<ABI::Windows::Graphics::Printing::IPrintTaskOptionsCore>
        {
            InspectableClass(L"Microsoft.UI.Xaml.Tests.Framework.Layout.PrintTaskOptionsDouble", BaseTrust);

        public:
            IFACEMETHODIMP GetPageDescription(UINT32, ABI::Windows::Graphics::Printing::PrintPageDescription* description) override
            {
                *description = {};
                description->PageSize = { c_previewPageSize, c_previewPageSize };
                description->ImageableRect = { 0.0f, 0.0f, c_previewPageSize, c_previewPageSize };
                description->DpiX = 96;
                description->DpiY = 96;
                return S_OK;
            }
        };

        // The app side of the preview; only touched on the UI thread.
        struct PreviewApp
        {
            int paginateCount = 0;
            HRESULT setPageCountResult = E_PENDING;
            int requestedPage = 0;
            HRESULT setPreviewPageResult = E_PENDING;
            xaml_controls::Grid^ page = nullptr;
        };
    }

    bool PanelIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool PanelIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool PanelIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void PanelIntegrationTests::VerifyChildrenTransitionsSetOnPopulatedPanelAnimateExistingChildren()
    {
        TestCleanupWrapper cleanup;
        RuntimeEnabledFeatureScopeGuard<RuntimeFeatureBehavior::RuntimeEnabledFeature::EnableGlobalAnimations> enableAnimations;

        xaml_controls::StackPanel^ animatedPanel = nullptr;
        xaml_controls::StackPanel^ plainPanel = nullptr;
        // Holding the children keeps their peers alive for deferred storyboard creation.
        std::vector<xaml_shapes::Rectangle^> animatedChildren;
        std::vector<xaml_shapes::Rectangle^> plainChildren;
        auto log = std::make_shared<StartedLog>();
        auto storyboardMonitor = ref new StoryboardMonitorWrapper();
        // StoryboardMonitor is not thread safe and is invoked on the UI thread, so detach there; must not throw while unwinding.
        auto detachMonitor = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]() { storyboardMonitor->DetachStartedHandler(); });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Detaching the storyboard monitor on the UI thread failed.");
            }
        });

        RunOnUIThread([&]()
        {
            animatedPanel = CreateColumn(animatedChildren);
            plainPanel = CreateColumn(plainChildren);

            auto root = ref new xaml_controls::StackPanel();
            root->Orientation = xaml_controls::Orientation::Horizontal;
            root->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            root->VerticalAlignment = xaml::VerticalAlignment::Top;
            root->Children->Append(animatedPanel);
            root->Children->Append(plainPanel);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(static_cast<size_t>(c_childCount), animatedChildren.size());
            VERIFY_ARE_EQUAL(static_cast<size_t>(c_childCount), plainChildren.size());
            for (int i = 0; i < c_childCount; ++i)
            {
                VERIFY_ARE_EQUAL(i * c_childHeight, OffsetY(animatedChildren[i], animatedPanel));
                VERIFY_ARE_EQUAL(i * c_childHeight, OffsetY(plainChildren[i], plainPanel));
            }

            storyboardMonitor->AttachStartedHandler([log](xaml_animation::Storyboard^ storyboard, xaml::UIElement^ target)
            {
                log->entries.push_back({ storyboard, target });
            });

            LOG_OUTPUT(L"Setting ChildrenTransitions on a panel that already has %d children.", c_childCount);
            auto transitions = ref new xaml_animation::TransitionCollection();
            transitions->Append(ref new xaml_animation::RepositionThemeTransition());
            animatedPanel->ChildrenTransitions = transitions;
            VERIFY_IS_NOT_NULL(animatedPanel->ChildrenTransitions);
            VERIFY_ARE_EQUAL(1u, animatedPanel->ChildrenTransitions->Size);
            // The control panel never gets a ChildrenTransitions value (reading the property would create a default collection).
            VERIFY_IS_TRUE(AreSameObject(xaml::DependencyProperty::UnsetValue, plainPanel->ReadLocalValue(xaml_controls::Panel::ChildrenTransitionsProperty)));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // Setting the transitions alone does not move or animate anything.
            for (int i = 0; i < c_childCount; ++i)
            {
                unsigned int count = 0;
                GetTranslateYKeyFrames(*log, animatedChildren[i], &count);
                VERIFY_ARE_EQUAL(0u, count);
                VERIFY_ARE_EQUAL(i * c_childHeight, OffsetY(animatedChildren[i], animatedPanel));
            }

            LOG_OUTPUT(L"Growing the first child of both panels so the other children move down by %d.",
                static_cast<int>(c_grownHeight - c_childHeight));
            animatedChildren[0]->Height = c_grownHeight;
            plainChildren[0]->Height = c_grownHeight;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const double moveDistance = c_grownHeight - c_childHeight;

            // Children that existed before the transitions were set animate from their old position.
            for (int i = 1; i < c_childCount; ++i)
            {
                unsigned int count = 0;
                const auto keyFrames = GetTranslateYKeyFrames(*log, animatedChildren[i], &count);
                LOG_OUTPUT(L"Animated child %d: %u storyboards, %u TranslateY key frames.", i, count, static_cast<unsigned int>(keyFrames.size()));
                VERIFY_IS_GREATER_THAN_OR_EQUAL(count, 1u);
                VERIFY_IS_FALSE(keyFrames.empty());
                if (!keyFrames.empty())
                {
                    LOG_OUTPUT(L"  TranslateY %f -> %f", keyFrames.front(), keyFrames.back());
                    VERIFY_IS_LESS_THAN(std::abs(keyFrames.front() + moveDistance), 0.5);
                    VERIFY_IS_LESS_THAN(std::abs(keyFrames.back()), 0.5);
                }

                VERIFY_ARE_EQUAL(c_grownHeight + (i - 1) * c_childHeight, OffsetY(animatedChildren[i], animatedPanel));
            }

            // The first child did not move, so it is not translated.
            {
                unsigned int count = 0;
                const auto keyFrames = GetTranslateYKeyFrames(*log, animatedChildren[0], &count);
                for (double value : keyFrames)
                {
                    VERIFY_IS_LESS_THAN(std::abs(value), 0.5);
                }
                VERIFY_ARE_EQUAL(0.0, OffsetY(animatedChildren[0], animatedPanel));
                VERIFY_ARE_EQUAL(c_grownHeight, animatedChildren[0]->ActualHeight);
            }

            // A panel without ChildrenTransitions moves its children without any storyboard.
            for (int i = 0; i < c_childCount; ++i)
            {
                unsigned int count = 0;
                GetTranslateYKeyFrames(*log, plainChildren[i], &count);
                VERIFY_ARE_EQUAL(0u, count);
            }
            VERIFY_ARE_EQUAL(c_grownHeight, OffsetY(plainChildren[1], plainPanel));
            VERIFY_ARE_EQUAL(c_grownHeight + c_childHeight, OffsetY(plainChildren[2], plainPanel));

            storyboardMonitor->DetachStartedHandler();
        });
    }

    void PanelIntegrationTests::VerifyPrintPreviewDrawsPanelBackgroundAndBorder()
    {
        TestCleanupWrapper cleanup;

        auto log = std::make_shared<PreviewLog>();
        auto app = std::make_shared<PreviewApp>();
        auto previewTarget = Microsoft::WRL::Make<PreviewDxgiTarget>(log);
        auto packageTarget = Microsoft::WRL::Make<PreviewPackageTarget>(previewTarget);
        xaml_printing::PrintDocument^ printDocument = nullptr;
        Microsoft::WRL::ComPtr<IPrintDocumentPageSource> pageSource;
        auto paginateRegistration = CreateSafeEventRegistration(xaml_printing::PrintDocument, Paginate);
        auto previewPageRegistration = CreateSafeEventRegistration(xaml_printing::PrintDocument, GetPreviewPage);

        // Release the XAML objects on the UI thread; must not throw while unwinding.
        auto releaseDocument = wil::scope_exit([&]()
        {
            try
            {
                // Each registration holds a strong reference to the document; drop those while printDocument still holds one.
                if (paginateRegistration.IsAttached())
                {
                    paginateRegistration.Detach();
                }
                if (previewPageRegistration.IsAttached())
                {
                    previewPageRegistration.Detach();
                }
            }
            catch (...)
            {
                LOG_OUTPUT(L"Detaching the print document handlers failed.");
            }

            try
            {
                RunOnUIThread([&]()
                {
                    app->page = nullptr;
                    pageSource = nullptr;
                    printDocument = nullptr;
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Releasing the print document on the UI thread failed.");
            }
        });

        RunOnUIThread([&]()
        {
            app->page = ref new xaml_controls::Grid();
            app->page->Width = c_printedPanelSize;
            app->page->Height = c_printedPanelSize;
            app->page->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            app->page->VerticalAlignment = xaml::VerticalAlignment::Top;
            app->page->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
            app->page->BorderBrush = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Blue);
            app->page->BorderThickness = xaml::ThicknessHelper::FromUniformLength(c_printedBorderThickness);
            // The page is printed only when its layout is not dirty, so lay it out on the page size first.
            app->page->Measure(::Windows::Foundation::Size(c_previewPageSize, c_previewPageSize));
            app->page->Arrange(::Windows::Foundation::Rect(0.0f, 0.0f, c_previewPageSize, c_previewPageSize));

            printDocument = ref new xaml_printing::PrintDocument();
            paginateRegistration.Attach(printDocument, ref new xaml_printing::PaginateEventHandler(
                [app](Platform::Object^ sender, xaml_printing::PaginateEventArgs^)
                {
                    ++app->paginateCount;
                    try
                    {
                        safe_cast<xaml_printing::PrintDocument^>(sender)->SetPreviewPageCount(1, xaml_printing::PreviewPageCountType::Final);
                        app->setPageCountResult = S_OK;
                    }
                    catch (Platform::Exception^ e)
                    {
                        app->setPageCountResult = e->HResult;
                    }
                }));
            previewPageRegistration.Attach(printDocument, ref new xaml_printing::GetPreviewPageEventHandler(
                [app](Platform::Object^ sender, xaml_printing::GetPreviewPageEventArgs^ args)
                {
                    app->requestedPage = args->PageNumber;
                    try
                    {
                        safe_cast<xaml_printing::PrintDocument^>(sender)->SetPreviewPage(args->PageNumber, app->page);
                        app->setPreviewPageResult = S_OK;
                    }
                    catch (Platform::Exception^ e)
                    {
                        app->setPreviewPageResult = e->HResult;
                    }
                }));

            auto documentSource = reinterpret_cast<IInspectable*>(printDocument->DocumentSource);
            VERIFY_SUCCEEDED(documentSource->QueryInterface(IID_PPV_ARGS(&pageSource)));
        });


        VERIFY_IS_NOT_NULL(pageSource.Get());

        // The print system calls the page source on its own threads, like this MTA worker that is joined right away.
        HRESULT collectionResult = E_PENDING;
        HRESULT paginateResult = E_PENDING;
        HRESULT makePageResult = E_PENDING;
        std::thread printSystem([&]()
        {
            const HRESULT initializeResult = ::RoInitialize(RO_INIT_MULTITHREADED);
            if (FAILED(initializeResult))
            {
                collectionResult = initializeResult;
                return;
            }

            {
                Microsoft::WRL::ComPtr<IPrintPreviewPageCollection> pageCollection;
                collectionResult = pageSource->GetPreviewPageCollection(packageTarget.Get(), &pageCollection);
                if (SUCCEEDED(collectionResult) && pageCollection)
                {
                    auto printTaskOptions = Microsoft::WRL::Make<PrintTaskOptionsDouble>();
                    paginateResult = pageCollection->Paginate(1, printTaskOptions.Get());
                    makePageResult = pageCollection->MakePage(1, c_previewPaneSize, c_previewPaneSize);
                }
            }

            ::RoUninitialize();
        });
        printSystem.join();

        VERIFY_ARE_EQUAL(S_OK, collectionResult);
        VERIFY_ARE_EQUAL(S_OK, paginateResult);
        VERIFY_ARE_EQUAL(S_OK, makePageResult);

        LOG_OUTPUT(L"Waiting for the preview page to be drawn.");
        const bool drawn = log->drawn.wait(c_previewTimeoutMs);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Paginate raised %d time(s), SetPreviewPageCount 0x%08X; GetPreviewPage for page %d, SetPreviewPage 0x%08X.",
                app->paginateCount, static_cast<unsigned int>(app->setPageCountResult), app->requestedPage, static_cast<unsigned int>(app->setPreviewPageResult));
            VERIFY_ARE_EQUAL(1, app->paginateCount);
            VERIFY_ARE_EQUAL(S_OK, app->setPageCountResult);
            VERIFY_ARE_EQUAL(1, app->requestedPage);
            VERIFY_ARE_EQUAL(S_OK, app->setPreviewPageResult);
        });

        VERIFY_IS_TRUE(drawn);
        std::lock_guard<std::mutex> guard(log->lock);
        LOG_OUTPUT(L"DrawPage called %d time(s) for page %u at %f x %f dpi; image %u x %u; readback 0x%08X.",
            log->drawCount, log->drawnPage, log->dpiX, log->dpiY, log->surfaceWidth, log->surfaceHeight, static_cast<unsigned int>(log->readbackResult));

        // The app reported one final page to the preview pane.
        VERIFY_ARE_EQUAL(static_cast<size_t>(1), log->pageCounts.size());
        if (!log->pageCounts.empty())
        {
            VERIFY_ARE_EQUAL(static_cast<int>(PageCountType::FinalPageCount), static_cast<int>(log->pageCounts[0].first));
            VERIFY_ARE_EQUAL(1u, log->pageCounts[0].second);
        }

        VERIFY_ARE_EQUAL(1, log->drawCount);
        VERIFY_ARE_EQUAL(1u, log->drawnPage);
        VERIFY_IS_GREATER_THAN(log->dpiX, 0.0f);
        VERIFY_ARE_EQUAL(log->dpiX, log->dpiY);
        VERIFY_ARE_EQUAL(S_OK, log->readbackResult);
        VERIFY_IS_GREATER_THAN(log->surfaceWidth, 0u);
        VERIFY_ARE_EQUAL(log->surfaceWidth, log->surfaceHeight);

        // The preview image shows the panel's border and background at the page origin on a white page.
        VERIFY_ARE_EQUAL(ARRAYSIZE(c_previewSamples), log->samples.size());
        for (size_t i = 0; i < ARRAYSIZE(c_previewSamples) && i < log->samples.size(); ++i)
        {
            const auto& sample = c_previewSamples[i];
            LOG_OUTPUT(L"%s at (%.0f, %.0f): 0x%08X, expected 0x%08X.", sample.description, sample.x, sample.y, log->samples[i], sample.expectedArgb);
            VERIFY_IS_TRUE(IsCloseColor(log->samples[i], sample.expectedArgb));
        }
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Framework::Layout
