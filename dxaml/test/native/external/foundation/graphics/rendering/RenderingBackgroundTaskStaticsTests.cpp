// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "RenderingBackgroundTaskStaticsTests.h"
#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <SafeEventRegistration.h>
#include <DisableErrorReportingScopeGuard.h>
#include <FileLoader.h>
#include <Microsoft.UI.Xaml.h>
#include "..\XamlApiTestHelpers.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <string>
#include <vector>

using namespace Microsoft::UI::Xaml::Media::Imaging;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace ::Windows::ApplicationModel::Background;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Graphics { namespace BackgroundTaskStatics {

        // An app task that calls the base OnRun implementation and counts calls of its own override.
        ref class BaseOnRunForwardingTask sealed : public XamlRenderingBackgroundTask
        {
        internal:
            void CallBaseOnRun(IBackgroundTaskInstance^ taskInstance)
            {
                XamlRenderingBackgroundTask::OnRun(taskInstance);
            }

            property int OverrideCalls { int get() { return m_overrideCalls; } }

        protected:
            virtual void OnRun(IBackgroundTaskInstance^ taskInstance) override
            {
                ++m_overrideCalls;
            }

        private:
            int m_overrideCalls = 0;
        };

        // A task instance that counts every member access.
        ref class InertTaskInstance sealed : public IBackgroundTaskInstance
        {
        public:
            virtual property Platform::Guid InstanceId { Platform::Guid get() { ++m_accesses; return Platform::Guid(); } }
            virtual property BackgroundTaskRegistration^ Task { BackgroundTaskRegistration^ get() { ++m_accesses; return nullptr; } }
            virtual property unsigned int Progress { unsigned int get() { ++m_accesses; return 0; } void set(unsigned int) { ++m_accesses; } }
            virtual property Platform::Object^ TriggerDetails { Platform::Object^ get() { ++m_accesses; return nullptr; } }
            virtual property unsigned int SuspendedCount { unsigned int get() { ++m_accesses; return 0; } }

            virtual event BackgroundTaskCanceledEventHandler^ Canceled
            {
                wf::EventRegistrationToken add(BackgroundTaskCanceledEventHandler^)
                {
                    ++m_accesses;
                    return wf::EventRegistrationToken();
                }
                void remove(wf::EventRegistrationToken)
                {
                    ++m_accesses;
                }
            }

            virtual BackgroundTaskDeferral^ GetDeferral()
            {
                ++m_accesses;
                return nullptr;
            }

        internal:
            property int Accesses { int get() { return m_accesses; } }

        private:
            int m_accesses = 0;
        };

        namespace
        {
            namespace abi_imaging = ABI::Microsoft::UI::Xaml::Media::Imaging;

            const wchar_t c_taskClassName[] = L"Microsoft.UI.Xaml.Media.Imaging.XamlRenderingBackgroundTask";

            // Can be called on any thread: the activation factory is free-threaded.
            IXamlRenderingBackgroundTaskStaticsPrivate^ GetPrivateStatics()
            {
                Platform::Object^ factory = nullptr;
                VERIFY_SUCCEEDED(::Windows::Foundation::GetActivationFactory(
                    Microsoft::WRL::Wrappers::HStringReference(c_taskClassName).Get(),
                    reinterpret_cast<IInspectable**>(&factory)));
                auto statics = dynamic_cast<IXamlRenderingBackgroundTaskStaticsPrivate^>(factory);
                VERIFY_IS_NOT_NULL(statics, L"Precondition: the factory implements IXamlRenderingBackgroundTaskStaticsPrivate");
                return statics;
            }

            using XamlApiTesting::CallAndGetHResult;
            using XamlApiTesting::IsSameObject;
            using XamlApiTesting::ToString;

            // App outer object that composes XamlRenderingBackgroundTask through its factory and keeps only the
            // non-delegating inner object (the delegating interface returned by CreateInstance would reference the outer).
            class ComposingTaskOuter : public Microsoft::WRL::RuntimeClass<
                Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::WinRt>,
                abi_imaging::IXamlRenderingBackgroundTaskOverrides>
            {
                InspectableClass(L"Microsoft.UI.Xaml.Tests.Foundation.Graphics.ComposingTaskOuter", BaseTrust)

            public:
                HRESULT RuntimeClassInitialize(_In_ abi_imaging::IXamlRenderingBackgroundTaskFactory* factory)
                {
                    Microsoft::WRL::ComPtr<abi_imaging::IXamlRenderingBackgroundTask> instance;
                    return factory->CreateInstance(
                        static_cast<abi_imaging::IXamlRenderingBackgroundTaskOverrides*>(this),
                        m_inner.ReleaseAndGetAddressOf(),
                        instance.GetAddressOf());
                }

                IFACEMETHODIMP OnRun(_In_opt_ ABI::Windows::ApplicationModel::Background::IBackgroundTaskInstance*) override
                {
                    return S_OK;
                }

                IInspectable* GetInner() const
                {
                    return m_inner.Get();
                }

            private:
                Microsoft::WRL::ComPtr<IInspectable> m_inner;
            };
        }

        bool RenderingBackgroundTaskStaticsTests::ClassSetup()
        {
            CommonTestSetupHelper::CommonTestClassSetup();
            return true;
        }

        bool RenderingBackgroundTaskStaticsTests::TestSetup()
        {
            TestServices::WindowHelper->InitializeXaml();
            return true;
        }

        bool RenderingBackgroundTaskStaticsTests::TestCleanup()
        {
            TestServices::WindowHelper->ShutdownXaml();
            TestServices::WindowHelper->VerifyTestCleanup();
            return true;
        }

        //------------------------------------------------------------------------
        // Test case: the private Resources static
        //------------------------------------------------------------------------
        void RenderingBackgroundTaskStaticsTests::ResourcesReturnsApplicationResourcesOnlyOnUIThread()
        {
            TestCleanupWrapper cleanup;
            auto statics = GetPrivateStatics();

            LOG_OUTPUT(L"On the test thread (no XAML core): RPC_E_WRONG_THREAD.");
            const HRESULT offThreadHr = CallAndGetHResult([&]() { auto resources = statics->Resources; });
            VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, offThreadHr, L"Resources off the UI thread");

            xaml::ResourceDictionary^ original = nullptr;
            xaml::ResourceDictionary^ replacement = nullptr;
            bool replaced = false;
            auto restoreResources = wil::scope_exit([&]()
            {
                try
                {
                    RunOnUIThread([&]()
                    {
                        if (replaced)
                        {
                            xaml::Application::Current->Resources = original;
                        }
                        original = nullptr;
                        replacement = nullptr;
                    });
                }
                catch (...)
                {
                    WEX::Logging::Log::Warning(L"Failed to restore Application.Resources");
                }
            });

            bool hasApplication = false;
            bool repeatedReadIsSame = false;
            bool matchesApplicationResources = false;
            bool followsReplacement = false;
            bool restoredMatches = false;
            RunOnUIThread([&]()
            {
                auto app = xaml::Application::Current;
                hasApplication = (app != nullptr);
                if (!hasApplication)
                {
                    return;
                }
                original = app->Resources;
                auto first = statics->Resources;
                auto second = statics->Resources;
                repeatedReadIsSame = (first != nullptr) && IsSameObject(first, second);
                matchesApplicationResources = IsSameObject(first, original);

                replacement = ref new xaml::ResourceDictionary();
                app->Resources = replacement;
                replaced = true;
                followsReplacement = IsSameObject(statics->Resources, replacement);

                app->Resources = original;
                replaced = false;
                restoredMatches = IsSameObject(statics->Resources, original);
            });

            VERIFY_IS_TRUE(hasApplication, L"Precondition: the test host has an Application");
            VERIFY_IS_TRUE(repeatedReadIsSame, L"Resources returns the same non-null dictionary on repeated reads");
            VERIFY_IS_TRUE(matchesApplicationResources, L"Resources is Application.Resources");
            VERIFY_IS_TRUE(followsReplacement, L"Resources follows a replaced Application.Resources");
            VERIFY_IS_TRUE(restoredMatches, L"Resources follows the restored Application.Resources");
        }

        //------------------------------------------------------------------------
        // Test case: the private SetScalePercentage static in an island host
        //------------------------------------------------------------------------
        void RenderingBackgroundTaskStaticsTests::SetScalePercentageRequiresUIThreadAndLeavesIslandScale()
        {
            TestCleanupWrapper cleanup;
            auto statics = GetPrivateStatics();

            LOG_OUTPUT(L"On the test thread (no XAML core): RPC_E_WRONG_THREAD.");
            const HRESULT offThreadHr = CallAndGetHResult([&]() { statics->SetScalePercentage(150); });
            VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, offThreadHr, L"SetScalePercentage off the UI thread");

            xaml_controls::Grid^ root = nullptr;
            xaml_controls::Border^ border = nullptr;
            auto releaseScene = wil::scope_exit([&]()
            {
                try
                {
                    RunOnUIThread([&]() { border = nullptr; root = nullptr; });
                }
                catch (...)
                {
                    WEX::Logging::Log::Warning(L"Failed to release the scene on the UI thread");
                }
            });
            // No test override scale: an override pins the effective scale of every content root (the island's too), so a
            // SetScalePercentage that wrongly scaled the island would not show. The island keeps the host's scale.
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 300));
            RunOnUIThread([&]()
            {
                root = ref new xaml_controls::Grid();
                border = ref new xaml_controls::Border();
                border->Width = 100;
                border->Height = 50;
                border->HorizontalAlignment = xaml::HorizontalAlignment::Left;
                border->VerticalAlignment = xaml::VerticalAlignment::Top;
                border->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
                root->Children->Append(border);
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();

            // Renders the border and returns the bitmap's pixel size. The bitmap is kept in shared state until the
            // render completes and is released on the UI thread.
            const auto renderBorder = [&](const wchar_t* what)
            {
                struct RenderResult
                {
                    Event done;
                    std::atomic<bool> failed{ false };
                    xaml_media::Imaging::RenderTargetBitmap^ bitmap = nullptr;
                };
                auto rendered = std::make_shared<RenderResult>();
                auto releaseBitmap = wil::scope_exit([rendered]()
                {
                    try
                    {
                        RunOnUIThread([rendered]() { rendered->bitmap = nullptr; });
                    }
                    catch (...)
                    {
                        WEX::Logging::Log::Warning(L"Failed to release the RenderTargetBitmap on the UI thread");
                    }
                });
                RunOnUIThread([&]()
                {
                    rendered->bitmap = ref new xaml_media::Imaging::RenderTargetBitmap();
                    concurrency::create_task(rendered->bitmap->RenderAsync(border)).then([rendered](concurrency::task<void> render)
                    {
                        try
                        {
                            render.get();
                        }
                        catch (...)
                        {
                            rendered->failed.store(true);
                        }
                        rendered->done.Set();
                    });
                });
                VERIFY_IS_TRUE(rendered->done.WaitForNoThrow(std::chrono::milliseconds(10000)), WEX::Common::String().Format(L"%s: RenderAsync completes", what));
                VERIFY_IS_FALSE(rendered->failed.load(), WEX::Common::String().Format(L"%s: RenderAsync succeeds", what));
                wf::Size pixelSize = {};
                RunOnUIThread([&]()
                {
                    pixelSize.Width = static_cast<float>(rendered->bitmap->PixelWidth);
                    pixelSize.Height = static_cast<float>(rendered->bitmap->PixelHeight);
                });
                LOG_OUTPUT(L"%s: rendered %.0fx%.0f pixels", what, pixelSize.Width, pixelSize.Height);
                return pixelSize;
            };

            auto xamlRootChanges = std::make_shared<std::atomic<int>>(0);
            auto xamlRootChanged = CreateSafeEventRegistration(xaml::XamlRoot, Changed);
            double scaleBefore = 0.0;
            RunOnUIThread([&]()
            {
                scaleBefore = border->XamlRoot->RasterizationScale;
                xamlRootChanged.Attach(
                    border->XamlRoot,
                    ref new wf::TypedEventHandler<xaml::XamlRoot^, xaml::XamlRootChangedEventArgs^>([xamlRootChanges](xaml::XamlRoot^, xaml::XamlRootChangedEventArgs^)
                {
                    ++(*xamlRootChanges);
                }));
            });
            LOG_OUTPUT(L"Island rasterization scale before: %.3f", scaleBefore);
            VERIFY_IS_TRUE(scaleBefore > 0.0, L"Precondition: the island has a rasterization scale");
            // A percentage that differs from the island's own scale, so scaling the island would change it.
            const unsigned int percentage = (scaleBefore == 1.5) ? 200 : 150;
            const wf::Size sizeBefore = renderBorder(L"Before SetScalePercentage");
            VERIFY_IS_TRUE(sizeBefore.Width > 0 && sizeBefore.Height > 0, L"Precondition: the border renders");

            // The guard restores 100 percent: the CoreWindow content root that SetScalePercentage scales has no content
            // island in this host, so its original system scale is RootScale::GetSystemScale's default 1.0 (measured by
            // SetScalePercentageScalesCoreWindowRootImageNaturalSize through LoadedImageSurface.NaturalSize).
            bool scaled = false;
            auto restoreScale = wil::scope_exit([&]()
            {
                if (scaled)
                {
                    try
                    {
                        RunOnUIThread([&]() { statics->SetScalePercentage(100); });
                    }
                    catch (...)
                    {
                        WEX::Logging::Log::Warning(L"Failed to restore the scale percentage to 100");
                    }
                }
            });

            HRESULT zeroHr = E_FAIL;
            HRESULT scaleHr = E_FAIL;
            RunOnUIThread([&]()
            {
                zeroHr = CallAndGetHResult([&]() { statics->SetScalePercentage(0); });
                scaled = true;
                scaleHr = CallAndGetHResult([&]() { statics->SetScalePercentage(percentage); });
            });
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_ARE_EQUAL(S_OK, zeroHr, L"SetScalePercentage(0) on the UI thread");
            VERIFY_ARE_EQUAL(S_OK, scaleHr, WEX::Common::String().Format(L"SetScalePercentage(%u) on the UI thread", percentage));

            double scaleAfter = 0.0;
            RunOnUIThread([&]() { scaleAfter = border->XamlRoot->RasterizationScale; });
            VERIFY_ARE_EQUAL(scaleBefore, scaleAfter, L"The island's rasterization scale is unchanged");
            VERIFY_ARE_EQUAL(0, xamlRootChanges->load(), L"The island's XamlRoot does not report a change");

            const wf::Size sizeAfter = renderBorder(L"After SetScalePercentage");
            VERIFY_IS_TRUE(sizeAfter.Width == sizeBefore.Width && sizeAfter.Height == sizeBefore.Height, L"The border renders at the same pixel size as before");
            double scaleAfterRender = 0.0;
            RunOnUIThread([&]() { scaleAfterRender = border->XamlRoot->RasterizationScale; });
            LOG_OUTPUT(L"After a later frame was rendered, the island still has not changed.");
            VERIFY_ARE_EQUAL(scaleBefore, scaleAfterRender, L"The island's rasterization scale is unchanged after rendering");
            VERIFY_ARE_EQUAL(0, xamlRootChanges->load(), L"The island's XamlRoot has not reported a change after rendering");
        }
        //------------------------------------------------------------------------
        // Test case: the private SetScalePercentage static scales the CoreWindow content root
        //------------------------------------------------------------------------
        void RenderingBackgroundTaskStaticsTests::SetScalePercentageScalesCoreWindowRootImageNaturalSize()
        {
            TestCleanupWrapper cleanup;
            auto statics = GetPrivateStatics();
            // No test override scale: an override on a content root (SetWindowSizeOverrideWithScale) would hide the
            // system scale that SetScalePercentage sets.
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 300));

            // LoadedImageSurface.NaturalSize is the image's pixel size divided by the rasterization scale of the
            // CoreWindow content root.
            auto imageStream = LoadBinaryFile(GetPackageFolder() + L"resources\\native\\external\\foundation\\graphics\\image\\rainier_2048x1536.png");
            VERIFY_IS_NOT_NULL(imageStream, L"Precondition: the 2048x1536 PNG resource opens");

            struct LoadResult
            {
                Event done;
                std::atomic<int> status{ -1 };
            };
            auto loaded = std::make_shared<LoadResult>();
            auto loadCompleted = CreateSafeEventRegistration(xaml_media::LoadedImageSurface, LoadCompleted);
            xaml_media::LoadedImageSurface^ surface = nullptr;
            xaml_shapes::Rectangle^ host = nullptr;
            auto releaseScene = wil::scope_exit([&]()
            {
                try
                {
                    RunOnUIThread([&]()
                    {
                        surface = nullptr;
                        host = nullptr;
                        imageStream = nullptr;
                    });
                }
                catch (...)
                {
                    WEX::Logging::Log::Warning(L"Failed to release the image surface on the UI thread");
                }
            });
            RunOnUIThread([&]()
            {
                surface = xaml_media::LoadedImageSurface::StartLoadFromStream(imageStream);
                loadCompleted.Attach(
                    surface,
                    ref new wf::TypedEventHandler<xaml_media::LoadedImageSurface^, xaml_media::LoadedImageSourceLoadCompletedEventArgs^>(
                        [loaded](xaml_media::LoadedImageSurface^, xaml_media::LoadedImageSourceLoadCompletedEventArgs^ args)
                {
                    loaded->status.store(static_cast<int>(args->Status));
                    loaded->done.Set();
                }));

                // Show the surface in the window through a sprite visual.
                host = ref new xaml_shapes::Rectangle();
                host->Width = 100;
                host->Height = 100;
                host->HorizontalAlignment = xaml::HorizontalAlignment::Left;
                host->VerticalAlignment = xaml::VerticalAlignment::Top;
                auto compositor = Microsoft::UI::Xaml::Hosting::ElementCompositionPreview::GetElementVisual(host)->Compositor;
                auto sprite = compositor->CreateSpriteVisual();
                sprite->Size = ::Windows::Foundation::Numerics::float2(100.0f, 100.0f);
                sprite->Brush = compositor->CreateSurfaceBrush(surface);
                Microsoft::UI::Xaml::Hosting::ElementCompositionPreview::SetElementChildVisual(host, sprite);
                TestServices::WindowHelper->WindowContent = host;
            });
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_IS_TRUE(loaded->done.WaitForNoThrow(std::chrono::milliseconds(10000)), L"Precondition: the image surface completes loading");
            VERIFY_ARE_EQUAL(static_cast<int>(xaml_media::LoadedImageSourceLoadStatus::Success), loaded->status.load(), L"Precondition: the image surface loads successfully");

            auto readNaturalSize = [&]()
            {
                wf::Size size = {};
                RunOnUIThread([&]() { size = surface->NaturalSize; });
                return size;
            };
            auto verifyNaturalSize = [](wf::Size actual, float expectedWidth, float expectedHeight, const wchar_t* what)
            {
                VERIFY_IS_TRUE(std::fabs(actual.Width - expectedWidth) < 0.01f && std::fabs(actual.Height - expectedHeight) < 0.01f,
                    WEX::Common::String().Format(L"%s: expected natural size %.2fx%.2f, actual %.2fx%.2f", what, expectedWidth, expectedHeight, actual.Width, actual.Height));
            };

            verifyNaturalSize(readNaturalSize(), 2048.0f, 1536.0f, L"Before: the CoreWindow content root (no content island) has scale 1");

            bool scaled = false;
            auto restoreScale = wil::scope_exit([&]()
            {
                if (scaled)
                {
                    try
                    {
                        RunOnUIThread([&]() { statics->SetScalePercentage(100); });
                    }
                    catch (...)
                    {
                        WEX::Logging::Log::Warning(L"Failed to restore the scale percentage to 100");
                    }
                }
            });

            LOG_OUTPUT(L"0 percent leaves the scale unchanged.");
            HRESULT hr = E_FAIL;
            RunOnUIThread([&]()
            {
                scaled = true;
                hr = CallAndGetHResult([&]() { statics->SetScalePercentage(0); });
            });
            VERIFY_ARE_EQUAL(S_OK, hr, L"SetScalePercentage(0)");
            verifyNaturalSize(readNaturalSize(), 2048.0f, 1536.0f, L"After 0 percent");

            LOG_OUTPUT(L"150 percent: the natural size is the pixel size / 1.5.");
            hr = E_FAIL;
            RunOnUIThread([&]() { hr = CallAndGetHResult([&]() { statics->SetScalePercentage(150); }); });
            VERIFY_ARE_EQUAL(S_OK, hr, L"SetScalePercentage(150)");
            verifyNaturalSize(readNaturalSize(), 2048.0f / 1.5f, 1024.0f, L"After 150 percent");

            LOG_OUTPUT(L"100 percent restores the original natural size.");
            hr = E_FAIL;
            RunOnUIThread([&]() { hr = CallAndGetHResult([&]() { statics->SetScalePercentage(100); }); });
            VERIFY_ARE_EQUAL(S_OK, hr, L"SetScalePercentage(100)");
            scaled = false;
            verifyNaturalSize(readNaturalSize(), 2048.0f, 1536.0f, L"After 100 percent");
        }

        //------------------------------------------------------------------------
        // Test case: the base OnRun of a derived task
        //------------------------------------------------------------------------
        void RenderingBackgroundTaskStaticsTests::DerivedTaskBaseOnRunValidatesInstanceAndDoesNothing()
        {
            TestCleanupWrapper cleanup;
            DisableErrorReportingScopeGuard disableErrorReporting;

            HRESULT nullInstanceHr = S_OK;
            HRESULT instanceHr = E_FAIL;
            int overrideCalls = -1;
            int instanceAccesses = -1;
            RunOnUIThread([&]()
            {
                auto task = ref new BaseOnRunForwardingTask();
                auto instance = ref new InertTaskInstance();
                nullInstanceHr = CallAndGetHResult([&]() { task->CallBaseOnRun(nullptr); });
                instanceHr = CallAndGetHResult([&]() { task->CallBaseOnRun(instance); });
                overrideCalls = task->OverrideCalls;
                instanceAccesses = instance->Accesses;
            });

            VERIFY_ARE_EQUAL(E_INVALIDARG, nullInstanceHr, L"Base OnRun rejects a null task instance");
            VERIFY_ARE_EQUAL(S_OK, instanceHr, L"Base OnRun succeeds with a task instance");
            VERIFY_ARE_EQUAL(0, overrideCalls, L"Calling the base OnRun does not re-enter the app override");
            VERIFY_ARE_EQUAL(0, instanceAccesses, L"The default OnRun does not use the task instance");
        }

        //------------------------------------------------------------------------
        // Test case: traced calls of the statics and the base OnRun
        //------------------------------------------------------------------------
        void RenderingBackgroundTaskStaticsTests::TracedStaticsAndBaseOnRunReportTheirResults()
        {
            TestCleanupWrapper cleanup;
            DisableErrorReportingScopeGuard disableErrorReporting;
            using XamlApiTesting::CallAndWaitForPublicApiCallStop;
            auto statics = GetPrivateStatics();

            LOG_OUTPUT(L"SetScalePercentage on the test thread (no XAML core) fails; the stop event carries the failure.");
            HRESULT setScaleHr = S_OK;
            const bool setScaleTraced = CallAndWaitForPublicApiCallStop(L"XamlRenderingBackgroundTask_SetScalePercentage", RPC_E_WRONG_THREAD, [&]()
            {
                setScaleHr = CallAndGetHResult([&]() { statics->SetScalePercentage(100); });
            });

            LOG_OUTPUT(L"The base OnRun of a derived task with a null instance fails; the stop event carries the failure.");
            HRESULT onRunHr = S_OK;
            const bool onRunTraced = CallAndWaitForPublicApiCallStop(L"XamlRenderingBackgroundTask_OnRun", E_INVALIDARG, [&]()
            {
                RunOnUIThread([&]()
                {
                    auto task = ref new BaseOnRunForwardingTask();
                    onRunHr = CallAndGetHResult([&]() { task->CallBaseOnRun(nullptr); });
                });
            });

            // EnableStandaloneHosting only sets a process-wide flag that nothing reads (BackgroundTaskFrameworkContext).
            LOG_OUTPUT(L"EnableStandaloneHosting on the UI thread succeeds; the stop event carries S_OK.");
            HRESULT enableHr = E_FAIL;
            const bool enableTraced = CallAndWaitForPublicApiCallStop(L"XamlRenderingBackgroundTask_EnableStandaloneHosting", S_OK, [&]()
            {
                RunOnUIThread([&]() { enableHr = CallAndGetHResult([&]() { statics->EnableStandaloneHosting(); }); });
            });

            VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, setScaleHr, L"SetScalePercentage off the UI thread");
            VERIFY_IS_TRUE(setScaleTraced, L"SetScalePercentage wrote a stop event with RPC_E_WRONG_THREAD");
            VERIFY_ARE_EQUAL(E_INVALIDARG, onRunHr, L"Base OnRun rejects a null task instance");
            VERIFY_IS_TRUE(onRunTraced, L"OnRun wrote a stop event with E_INVALIDARG");
            VERIFY_ARE_EQUAL(S_OK, enableHr, L"EnableStandaloneHosting on the UI thread");
            VERIFY_IS_TRUE(enableTraced, L"EnableStandaloneHosting wrote a stop event with S_OK");
        }

        //------------------------------------------------------------------------
        // Test case: the composed inner object of an app-derived task
        //------------------------------------------------------------------------
        void RenderingBackgroundTaskStaticsTests::ComposedTaskInnerReportsRuntimeClassAndInterfaces()
        {
            TestCleanupWrapper cleanup;

            std::wstring runtimeClassName;
            std::vector<GUID> iids;
            std::vector<HRESULT> queryResults;
            std::vector<bool> hasExpectedIdentity;
            bool innerIsDistinct = false;
            RunOnUIThread([&]()
            {
                Microsoft::WRL::ComPtr<abi_imaging::IXamlRenderingBackgroundTaskFactory> factory;
                VERIFY_SUCCEEDED(::Windows::Foundation::GetActivationFactory(Microsoft::WRL::Wrappers::HStringReference(c_taskClassName).Get(), &factory));
                Microsoft::WRL::ComPtr<ComposingTaskOuter> outer;
                VERIFY_SUCCEEDED(Microsoft::WRL::MakeAndInitialize<ComposingTaskOuter>(&outer, factory.Get()));
                IInspectable* inner = outer->GetInner();
                VERIFY_IS_NOT_NULL(inner, L"CreateInstance returned the inner object");

                Microsoft::WRL::ComPtr<IUnknown> outerIdentity;
                VERIFY_SUCCEEDED(outer.As(&outerIdentity));
                // COM aggregation: the inner answers IUnknown/IInspectable with its own (non-delegating) identity, and
                // every other interface it hands out delegates its identity to the outer object.
                Microsoft::WRL::ComPtr<IUnknown> innerIdentity;
                VERIFY_SUCCEEDED(inner->QueryInterface(IID_PPV_ARGS(&innerIdentity)));
                innerIsDistinct = (innerIdentity.Get() != outerIdentity.Get());

                Microsoft::WRL::Wrappers::HString className;
                VERIFY_SUCCEEDED(inner->GetRuntimeClassName(className.GetAddressOf()));
                runtimeClassName = std::wstring(className.GetRawBuffer(nullptr));

                ULONG count = 0;
                IID* rawIids = nullptr;
                VERIFY_SUCCEEDED(inner->GetIids(&count, &rawIids));
                auto freeIids = wil::scope_exit([&]() { ::CoTaskMemFree(rawIids); });
                for (ULONG i = 0; i < count; i++)
                {
                    iids.push_back(rawIids[i]);
                    Microsoft::WRL::ComPtr<IUnknown> queried;
                    const HRESULT hr = inner->QueryInterface(rawIids[i], reinterpret_cast<void**>(queried.GetAddressOf()));
                    queryResults.push_back(hr);
                    Microsoft::WRL::ComPtr<IUnknown> identity;
                    const bool isIdentityInterface = InlineIsEqualGUID(rawIids[i], IID_IUnknown) || InlineIsEqualGUID(rawIids[i], IID_IInspectable);
                    IUnknown* expectedIdentity = isIdentityInterface ? innerIdentity.Get() : outerIdentity.Get();
                    hasExpectedIdentity.push_back(SUCCEEDED(hr) && SUCCEEDED(queried.As(&identity)) && identity.Get() == expectedIdentity);
                }
            });

            VERIFY_IS_TRUE(runtimeClassName == c_taskClassName, WEX::Common::String().Format(L"Inner runtime class name: '%s'", runtimeClassName.c_str()));
            VERIFY_IS_TRUE(innerIsDistinct, L"The composed inner has its own identity, distinct from the outer");
            VERIFY_IS_TRUE(std::find(iids.begin(), iids.end(), __uuidof(abi_imaging::IXamlRenderingBackgroundTask)) != iids.end(), L"GetIids lists IXamlRenderingBackgroundTask");
            VERIFY_IS_TRUE(std::find(iids.begin(), iids.end(), __uuidof(abi_imaging::IXamlRenderingBackgroundTaskOverrides)) != iids.end(), L"GetIids lists IXamlRenderingBackgroundTaskOverrides");
            for (size_t i = 0; i < iids.size(); i++)
            {
                VERIFY_SUCCEEDED(queryResults[i], WEX::Common::String().Format(L"The inner answers QueryInterface for listed interface %s", ToString(iids[i]).c_str()));
                VERIFY_IS_TRUE(hasExpectedIdentity[i], WEX::Common::String().Format(L"Listed interface %s has the aggregation identity (inner for IUnknown/IInspectable, otherwise the outer)", ToString(iids[i]).c_str()));
            }
        }

    } } }
} } } }
