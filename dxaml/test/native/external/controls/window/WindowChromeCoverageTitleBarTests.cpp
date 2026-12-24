// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "WindowChromeCoverageTitleBarTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <roapi.h>
#include <wrl.h>

#undef GetCurrentTime
#include <Microsoft.UI.Xaml.h>
#include <microsoft.ui.xaml.private.h>
#include <HostingCoverageTestHelpers.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <memory>
#include <tuple>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Common::HostingCoverage;
using namespace test_infra;

namespace wrl = Microsoft::WRL;
namespace abi_xaml = ::ABI::Microsoft::UI::Xaml;

namespace
{
    using CaptionRect = ::Windows::Graphics::RectInt32;

    // Region rects are physical pixels derived from rounded logical bounds, so allow for rounding at any DPI.
    const int c_regionTolerancePx = 2;
    const std::chrono::milliseconds c_dialogEventTimeout(10000);

    // WaitForUICondition for conditions that read Xaml state which may not exist yet: a condition that throws is
    // logged and treated as not yet satisfied.
    bool PollUntilOnUIThread(const std::function<bool()>& condition, const wchar_t* description)
    {
        return WaitForUICondition([&]()
        {
            try
            {
                return condition();
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"Polling '%s' threw 0x%08X", description, e->HResult);
                return false;
            }
        }, description);
    }

    bool CaptionRectsMatch(const CaptionRect& actual, const CaptionRect& expected)
    {
        return std::abs(actual.X - expected.X) <= c_regionTolerancePx &&
            std::abs(actual.Y - expected.Y) <= c_regionTolerancePx &&
            std::abs(actual.Width - expected.Width) <= c_regionTolerancePx &&
            std::abs(actual.Height - expected.Height) <= c_regionTolerancePx;
    }

    bool CaptionRectsIdentical(const CaptionRect& left, const CaptionRect& right)
    {
        return left.X == right.X && left.Y == right.Y && left.Width == right.Width && left.Height == right.Height;
    }

    // The caption (drag) regions registered for the Window and where the title bar element is, in the same physical
    // client coordinates.
    struct CaptionSnapshot
    {
        std::vector<CaptionRect> rects;
        CaptionRect titleBarRect{};
        double titleBarHeight = 0;

        std::vector<CaptionRect> TitleBarMatches() const
        {
            std::vector<CaptionRect> matches;
            std::copy_if(rects.begin(), rects.end(), std::back_inserter(matches),
                [this](const CaptionRect& rect) { return rect.Width > 0 && rect.Height > 0 && CaptionRectsMatch(rect, titleBarRect); });
            return matches;
        }

        // Non-empty regions that are not the title bar's; the title bar must not change them.
        std::vector<CaptionRect> OtherRegions() const
        {
            std::vector<CaptionRect> others;
            std::copy_if(rects.begin(), rects.end(), std::back_inserter(others),
                [this](const CaptionRect& rect) { return rect.Width > 0 && rect.Height > 0 && !CaptionRectsMatch(rect, titleBarRect); });
            std::sort(others.begin(), others.end(), [](const CaptionRect& a, const CaptionRect& b)
            {
                return std::tie(a.X, a.Y, a.Width, a.Height) < std::tie(b.X, b.Y, b.Width, b.Height);
            });
            return others;
        }

        void Log(const wchar_t* label) const
        {
            LOG_OUTPUT(L"%s: title bar expected at (%d, %d, %d, %d), height %f; %u caption rects", label,
                titleBarRect.X, titleBarRect.Y, titleBarRect.Width, titleBarRect.Height, titleBarHeight,
                static_cast<unsigned int>(rects.size()));
            for (const auto& rect : rects)
            {
                LOG_OUTPUT(L"  caption rect (%d, %d, %d, %d)", rect.X, rect.Y, rect.Width, rect.Height);
            }
        }
    };

    // Call on the UI thread.
    CaptionSnapshot ReadCaptionSnapshot(
        Microsoft::UI::Input::InputNonClientPointerSource^ source,
        xaml::FrameworkElement^ titleBar,
        HWND hwnd)
    {
        CaptionSnapshot snapshot;
        auto rects = source->GetRegionRects(Microsoft::UI::Input::NonClientRegionKind::Caption);
        if (rects != nullptr)
        {
            for (unsigned int i = 0; i < rects->Length; ++i)
            {
                snapshot.rects.push_back(rects[i]);
            }
        }

        snapshot.titleBarHeight = titleBar->ActualHeight;
        if (titleBar->ActualWidth > 0 && titleBar->ActualHeight > 0)
        {
            const wf::Rect bounds = titleBar->TransformToVisual(nullptr)->TransformBounds(
                wf::Rect(0, 0, static_cast<float>(titleBar->ActualWidth), static_cast<float>(titleBar->ActualHeight)));
            const double scale = static_cast<double>(::GetDpiForWindow(hwnd)) / USER_DEFAULT_SCREEN_DPI;
            const double left = std::round(bounds.X);
            const double top = std::round(bounds.Y);
            const double right = std::round(bounds.X + bounds.Width);
            const double bottom = std::round(bounds.Y + bounds.Height);
            snapshot.titleBarRect.X = static_cast<int>(std::round(left * scale));
            snapshot.titleBarRect.Y = static_cast<int>(std::round(top * scale));
            snapshot.titleBarRect.Width = static_cast<int>(std::round((right - left) * scale));
            snapshot.titleBarRect.Height = static_cast<int>(std::round((bottom - top) * scale));
        }
        return snapshot;
    }

    void VerifySameRegions(const std::vector<CaptionRect>& expected, const std::vector<CaptionRect>& actual, const wchar_t* context)
    {
        VERIFY_ARE_EQUAL(static_cast<unsigned int>(expected.size()), static_cast<unsigned int>(actual.size()), context);
        if (expected.size() == actual.size())
        {
            for (size_t i = 0; i < expected.size(); ++i)
            {
                VERIFY_IS_TRUE(CaptionRectsIdentical(expected[i], actual[i]), context);
            }
        }
    }

    // Hides the dialog if it is still showing and waits (bounded) for Closed. Never throws.
    void HideDialogAndWaitNoThrow(xaml_controls::ContentDialog^ dialog, const std::shared_ptr<Event>& closedEvent) noexcept
    {
        if (dialog == nullptr)
        {
            return;
        }

        try
        {
            RunOnUIThread([dialog]()
            {
                try
                {
                    dialog->Hide();
                }
                catch (Platform::Exception^ e)
                {
                    LOG_OUTPUT(L"ContentDialog.Hide failed during cleanup: 0x%08X", e->HResult);
                }
            });

            if (!closedEvent->HasFired() && !closedEvent->WaitForNoThrow(c_dialogEventTimeout))
            {
                LOG_OUTPUT(L"The ContentDialog did not raise Closed during cleanup.");
            }
            TestServices::WindowHelper->WaitForIdle();
        }
        catch (...)
        {
            LOG_OUTPUT(L"Hiding the ContentDialog during cleanup failed.");
        }
    }

    // Creates a desktop Window whose content extends into the title bar, with a 32px custom title bar above a body.
    void CreateTitleBarWindow(
        ScopedDesktopWindow& window,
        xaml_controls::Grid^& root,
        xaml_controls::Border^& titleBar,
        Microsoft::UI::Input::InputNonClientPointerSource^& nonClientSource,
        HWND& hwnd)
    {
        bool ready = false;
        RunOnUIThread([&]()
        {
            window.Create();
            hwnd = GetWindowHandle(window.get());

            root = ref new xaml_controls::Grid();
            auto titleRow = ref new xaml_controls::RowDefinition();
            titleRow->Height = xaml::GridLengthHelper::FromPixels(32);
            auto bodyRow = ref new xaml_controls::RowDefinition();
            bodyRow->Height = xaml::GridLengthHelper::FromValueAndType(1, xaml::GridUnitType::Star);
            root->RowDefinitions->Append(titleRow);
            root->RowDefinitions->Append(bodyRow);

            titleBar = ref new xaml_controls::Border();
            titleBar->Height = 32;
            titleBar->VerticalAlignment = xaml::VerticalAlignment::Top;
            titleBar->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::SteelBlue);
            xaml_controls::Grid::SetRow(titleBar, 0);
            root->Children->Append(titleBar);

            auto body = ref new xaml_controls::Button();
            body->Content = L"Body";
            xaml_controls::Grid::SetRow(body, 1);
            root->Children->Append(body);

            try
            {
                window->Content = root;
                window->ExtendsContentIntoTitleBar = true;
                window->SetTitleBar(titleBar);
                nonClientSource = Microsoft::UI::Input::InputNonClientPointerSource::GetForWindowId(window->AppWindow->Id);
                window->Activate();
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"Setting up the custom title bar Window failed: 0x%08X", e->HResult);
                return;
            }

            VERIFY_IS_NOT_NULL(nonClientSource);
            VERIFY_IS_TRUE(window->ExtendsContentIntoTitleBar);
            VERIFY_IS_TRUE(window->AppWindow->TitleBar->ExtendsContentIntoTitleBar);
            ready = nonClientSource != nullptr;
        });
        VERIFY_IS_TRUE(ready);
    }

    // Gets the private WindowChrome activation factory. The class is not in the public metadata, but WinRT activation
    // knows it from the Microsoft.UI.Xaml.dll registration.
    HRESULT GetWindowChromeFactory(wrl::ComPtr<abi_xaml::IWindowChromeFactory>& factory)
    {
        const wchar_t* className = L"Microsoft.UI.Xaml.WindowChrome";
        const HRESULT hr = ::RoGetActivationFactory(wrl::Wrappers::HStringReference(className).Get(), IID_PPV_ARGS(&factory));
        LOG_OUTPUT(L"RoGetActivationFactory(%s) returned 0x%08X", className, hr);
        return hr;
    }

    bool HasRuntimeClassName(IInspectable* object, const wchar_t* expected)
    {
        wrl::Wrappers::HString className;
        if (FAILED(object->GetRuntimeClassName(className.GetAddressOf())))
        {
            return false;
        }
        LOG_OUTPUT(L"Runtime class name: %s", className.GetRawBuffer(nullptr));
        return wcscmp(expected, className.GetRawBuffer(nullptr)) == 0;
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Window {

    bool WindowChromeCoverageTitleBarTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool WindowChromeCoverageTitleBarTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool WindowChromeCoverageTitleBarTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void WindowChromeCoverageTitleBarTests::ContentDialogSuspendsAndRestoresCustomTitleBarDragRegion()
    {
        TestCleanupWrapper cleanup;

        // The dialog takes keyboard focus; start from the test host being the foreground window.
        if (!TestServices::WindowHelper->IsFocusedWindow)
        {
            TestServices::WindowHelper->RestoreForegroundWindow();
            TestServices::WindowHelper->WaitForIdle();
        }
        auto restoreForeground = wil::scope_exit([]() { RestoreHostForegroundNoThrow(); });

        ScopedDesktopWindow window;
        xaml_controls::Grid^ root = nullptr;
        xaml_controls::Border^ titleBar = nullptr;
        xaml_controls::ContentDialog^ dialog = nullptr;
        Microsoft::UI::Input::InputNonClientPointerSource^ nonClientSource = nullptr;
        wf::IAsyncOperation<xaml_controls::ContentDialogResult>^ showOperation = nullptr;
        HWND hwnd = nullptr;
        bool dialogMayBeOpen = false;

        auto openedEvent = std::make_shared<Event>();
        auto closedEvent = std::make_shared<Event>();
        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::ContentDialog, Opened);
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::ContentDialog, Closed);

        // Runs before the registrations detach and the Window closes: hide a dialog that is still open, then release
        // the Xaml objects on the UI thread.
        auto teardown = wil::scope_exit([&]()
        {
            if (dialogMayBeOpen)
            {
                HideDialogAndWaitNoThrow(dialog, closedEvent);
            }
            try
            {
                RunOnUIThread([&]()
                {
                    showOperation = nullptr;
                    dialog = nullptr;
                    nonClientSource = nullptr;
                    titleBar = nullptr;
                    root = nullptr;
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Releasing the title bar test objects on the UI thread failed.");
            }
        });

        CreateTitleBarWindow(window, root, titleBar, nonClientSource, hwnd);

        LOG_OUTPUT(L"Once laid out, the title bar element is registered as a caption (drag) region.");
        CaptionSnapshot before;
        const bool registered = PollUntilOnUIThread([&]()
        {
            before = ReadCaptionSnapshot(nonClientSource, titleBar, hwnd);
            return root->XamlRoot != nullptr && before.TitleBarMatches().size() == 1;
        }, L"the title bar caption region to be registered");
        before.Log(L"Before the dialog");
        VERIFY_IS_TRUE(registered);
        VERIFY_IS_TRUE(std::abs(before.titleBarHeight - 32.0) < 0.5, L"The title bar is laid out at its 32px height");
        const auto titleBarMatchesBefore = before.TitleBarMatches();
        VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(titleBarMatchesBefore.size()), L"Exactly one caption region covers the title bar");
        const CaptionRect titleBarRegion = titleBarMatchesBefore[0];
        const auto otherRegionsBefore = before.OtherRegions();

        RunOnUIThread([&]()
        {
            dialog = ref new xaml_controls::ContentDialog();
            dialog->Title = L"Title";
            dialog->Content = L"Content";
            dialog->CloseButtonText = L"Close";
            dialog->XamlRoot = root->XamlRoot;
        });
        VERIFY_IS_NOT_NULL(dialog);
        openedRegistration.Attach(dialog, [openedEvent]() { openedEvent->Set(); });
        closedRegistration.Attach(dialog, [closedEvent]() { closedEvent->Set(); });

        // Show twice: the region must be withdrawn and restored on every show, not only the first.
        for (int cycle = 1; cycle <= 2; ++cycle)
        {
            LOG_OUTPUT(L"Cycle %d: showing the ContentDialog.", cycle);
            openedEvent->Reset();
            closedEvent->Reset();

            HRESULT showResult = E_FAIL;
            RunOnUIThread([&]()
            {
                try
                {
                    showOperation = dialog->ShowAsync();
                    showResult = S_OK;
                    dialogMayBeOpen = true;
                }
                catch (Platform::Exception^ e)
                {
                    showResult = e->HResult;
                }
            });
            LOG_OUTPUT(L"ShowAsync returned 0x%08X", showResult);
            VERIFY_SUCCEEDED(showResult);
            const bool opened = SUCCEEDED(showResult) && openedEvent->WaitForNoThrow(c_dialogEventTimeout);
            VERIFY_IS_TRUE(opened, L"The ContentDialog raised Opened");

            LOG_OUTPUT(L"While the dialog's smoke layer is shown, the title bar is no longer a drag region.");
            CaptionSnapshot whileOpen;
            const bool withdrawn = PollUntilOnUIThread([&]()
            {
                whileOpen = ReadCaptionSnapshot(nonClientSource, titleBar, hwnd);
                return whileOpen.TitleBarMatches().empty();
            }, L"the title bar caption region to be withdrawn");
            whileOpen.Log(L"While the dialog is open");
            VERIFY_IS_TRUE(withdrawn);
            VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(whileOpen.TitleBarMatches().size()),
                L"No caption region covers the title bar while the dialog is open");
            VERIFY_IS_TRUE(CaptionRectsMatch(whileOpen.titleBarRect, before.titleBarRect),
                L"The title bar itself did not move or resize, so only the dialog explains the missing region");
            VerifySameRegions(otherRegionsBefore, whileOpen.OtherRegions(), L"Other caption regions are untouched while the dialog is open");

            RunOnUIThread([&]()
            {
                auto popups = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(root->XamlRoot);
                LOG_OUTPUT(L"Open popups for the Window's XamlRoot: %u", popups->Size);
                VERIFY_IS_TRUE(popups->Size >= 1u, L"The dialog is shown in a popup over the Window");
                VERIFY_IS_TRUE(window->ExtendsContentIntoTitleBar, L"Showing a dialog does not turn off the custom title bar");
            });

            LOG_OUTPUT(L"Cycle %d: hiding the ContentDialog.", cycle);
            RunOnUIThread([&]()
            {
                try
                {
                    dialog->Hide();
                }
                catch (Platform::Exception^ e)
                {
                    LOG_OUTPUT(L"ContentDialog.Hide failed: 0x%08X", e->HResult);
                }
            });
            const bool closed = closedEvent->WaitForNoThrow(c_dialogEventTimeout);
            VERIFY_IS_TRUE(closed, L"The ContentDialog raised Closed");
            dialogMayBeOpen = false;

            const bool completed = PollUntilOnUIThread([&]()
            {
                return showOperation->Status == wf::AsyncStatus::Completed;
            }, L"the ShowAsync operation to complete");
            VERIFY_IS_TRUE(completed);
            if (completed)
            {
                VERIFY_ARE_EQUAL(static_cast<int>(xaml_controls::ContentDialogResult::None), static_cast<int>(showOperation->GetResults()), L"Hide completes ShowAsync with None");
            }

            LOG_OUTPUT(L"After the dialog closes, the same title bar region is a drag region again.");
            CaptionSnapshot after;
            const bool restored = PollUntilOnUIThread([&]()
            {
                after = ReadCaptionSnapshot(nonClientSource, titleBar, hwnd);
                return after.TitleBarMatches().size() == 1;
            }, L"the title bar caption region to be restored");
            after.Log(L"After the dialog closed");
            VERIFY_IS_TRUE(restored);
            const auto titleBarMatchesAfter = after.TitleBarMatches();
            VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(titleBarMatchesAfter.size()), L"Exactly one caption region covers the title bar again");
            if (titleBarMatchesAfter.size() == 1)
            {
                VERIFY_IS_TRUE(CaptionRectsIdentical(titleBarRegion, titleBarMatchesAfter[0]),
                    L"The restored region is the same as the one registered before the dialog");
            }
            VerifySameRegions(otherRegionsBefore, after.OtherRegions(), L"Other caption regions are untouched after the dialog closes");
            RunOnUIThread([&]() { VERIFY_IS_TRUE(window->ExtendsContentIntoTitleBar); });
        }
    }

    void WindowChromeCoverageTitleBarTests::StackedContentDialogsKeepCustomTitleBarDragRegionWithdrawn()
    {
        TestCleanupWrapper cleanup;

        if (!TestServices::WindowHelper->IsFocusedWindow)
        {
            TestServices::WindowHelper->RestoreForegroundWindow();
            TestServices::WindowHelper->WaitForIdle();
        }
        auto restoreForeground = wil::scope_exit([]() { RestoreHostForegroundNoThrow(); });

        ScopedDesktopWindow window;
        xaml_controls::Grid^ root = nullptr;
        xaml_controls::Border^ titleBar = nullptr;
        Microsoft::UI::Input::InputNonClientPointerSource^ nonClientSource = nullptr;
        HWND hwnd = nullptr;

        struct ShownDialog
        {
            xaml_controls::ContentDialog^ dialog = nullptr;
            wf::IAsyncOperation<xaml_controls::ContentDialogResult>^ operation = nullptr;
            std::shared_ptr<Event> openedEvent = std::make_shared<Event>();
            std::shared_ptr<Event> closedEvent = std::make_shared<Event>();
        };
        ShownDialog lower;
        ShownDialog upper;
        auto lowerOpenedRegistration = CreateSafeEventRegistration(xaml_controls::ContentDialog, Opened);
        auto lowerClosedRegistration = CreateSafeEventRegistration(xaml_controls::ContentDialog, Closed);
        auto upperOpenedRegistration = CreateSafeEventRegistration(xaml_controls::ContentDialog, Opened);
        auto upperClosedRegistration = CreateSafeEventRegistration(xaml_controls::ContentDialog, Closed);

        auto teardown = wil::scope_exit([&]()
        {
            for (auto entry : { &upper, &lower })
            {
                if (entry->operation != nullptr && !entry->closedEvent->HasFired())
                {
                    HideDialogAndWaitNoThrow(entry->dialog, entry->closedEvent);
                }
            }
            try
            {
                RunOnUIThread([&]()
                {
                    lower = ShownDialog();
                    upper = ShownDialog();
                    nonClientSource = nullptr;
                    titleBar = nullptr;
                    root = nullptr;
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Releasing the title bar test objects on the UI thread failed.");
            }
        });

        CreateTitleBarWindow(window, root, titleBar, nonClientSource, hwnd);

        CaptionSnapshot snapshot;
        VERIFY_IS_TRUE(PollUntilOnUIThread([&]()
        {
            snapshot = ReadCaptionSnapshot(nonClientSource, titleBar, hwnd);
            return root->XamlRoot != nullptr && snapshot.TitleBarMatches().size() == 1;
        }, L"the title bar caption region to be registered"));

        RunOnUIThread([&]()
        {
            for (auto entry : { &lower, &upper })
            {
                entry->dialog = ref new xaml_controls::ContentDialog();
                entry->dialog->Title = entry == &lower ? L"Lower" : L"Upper";
                entry->dialog->CloseButtonText = L"Close";
                entry->dialog->XamlRoot = root->XamlRoot;
            }
        });
        lowerOpenedRegistration.Attach(lower.dialog, [ev = lower.openedEvent]() { ev->Set(); });
        lowerClosedRegistration.Attach(lower.dialog, [ev = lower.closedEvent]() { ev->Set(); });
        upperOpenedRegistration.Attach(upper.dialog, [ev = upper.openedEvent]() { ev->Set(); });
        upperClosedRegistration.Attach(upper.dialog, [ev = upper.closedEvent]() { ev->Set(); });

        LOG_OUTPUT(L"Show two dialogs, one on top of the other.");
        for (auto entry : { &lower, &upper })
        {
            RunOnUIThread([&]() { entry->operation = entry->dialog->ShowAsync(); });
            VERIFY_IS_TRUE(entry->openedEvent->WaitForNoThrow(c_dialogEventTimeout), L"The ContentDialog raised Opened");
        }
        VERIFY_IS_TRUE(PollUntilOnUIThread([&]()
        {
            snapshot = ReadCaptionSnapshot(nonClientSource, titleBar, hwnd);
            return snapshot.TitleBarMatches().empty();
        }, L"the title bar caption region to be withdrawn"));

        LOG_OUTPUT(L"Closing the lower dialog leaves the title bar withdrawn: the upper dialog still covers the window.");
        RunOnUIThread([&]() { lower.dialog->Hide(); });
        VERIFY_IS_TRUE(lower.closedEvent->WaitForNoThrow(c_dialogEventTimeout), L"The lower ContentDialog raised Closed");
        VERIFY_IS_TRUE(PollUntilOnUIThread([&]() { return lower.operation->Status == wf::AsyncStatus::Completed; }, L"the lower ShowAsync operation to complete"));
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            snapshot = ReadCaptionSnapshot(nonClientSource, titleBar, hwnd);
            snapshot.Log(L"After the lower dialog closed");
            VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(snapshot.TitleBarMatches().size()), L"No caption region covers the title bar while the upper dialog is open");
            VERIFY_ARE_EQUAL(wf::AsyncStatus::Started, upper.operation->Status);
        });

        LOG_OUTPUT(L"Closing the upper dialog makes the title bar a drag region again.");
        RunOnUIThread([&]() { upper.dialog->Hide(); });
        VERIFY_IS_TRUE(upper.closedEvent->WaitForNoThrow(c_dialogEventTimeout), L"The upper ContentDialog raised Closed");
        VERIFY_IS_TRUE(PollUntilOnUIThread([&]()
        {
            snapshot = ReadCaptionSnapshot(nonClientSource, titleBar, hwnd);
            return snapshot.TitleBarMatches().size() == 1;
        }, L"the title bar caption region to be restored"));
    }

    void WindowChromeCoverageTitleBarTests::WindowChromeFactoryCreatesDetachedChromeForWindow()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard errorReportingGuard;

        auto restoreForeground = wil::scope_exit([]() { RestoreHostForegroundNoThrow(); });
        ScopedDesktopWindow window;
        xaml_controls::Grid^ content = nullptr;
        wrl::ComPtr<abi_xaml::IWindow> abiWindow;
        wrl::ComPtr<abi_xaml::IWindowChromeFactory> chromeFactory;
        wrl::ComPtr<abi_xaml::IWindowChromeStatics> chromeStatics;
        wrl::ComPtr<abi_xaml::IWindowChrome> ownChrome;
        wrl::ComPtr<abi_xaml::IWindowChrome> chrome;
        wrl::ComPtr<abi_xaml::IWindowChrome> secondChrome;
        // Declared after the Window so these are released, on the UI thread, before it closes.
        auto releaseAbi = wil::scope_exit([&]()
        {
            ReleaseOnUIThreadNoThrow(secondChrome, chrome, ownChrome, chromeStatics, chromeFactory, abiWindow);
            try
            {
                RunOnUIThread([&]() { content = nullptr; });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Releasing the Window content on the UI thread failed.");
            }
        });

        bool ready = false;
        RunOnUIThread([&]()
        {
            window.Create();
            content = ref new xaml_controls::Grid();
            content->Children->Append(ref new xaml_controls::Button());
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window.get())->QueryInterface(IID_PPV_ARGS(&abiWindow)));
            try
            {
                window->Content = content;
                window->Activate();
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"Setting up the Window failed: 0x%08X", e->HResult);
                return;
            }
            ready = abiWindow != nullptr;
        });
        VERIFY_IS_TRUE(ready);
        VERIFY_IS_TRUE(PollUntilOnUIThread([&]() { return content->IsLoaded && content->XamlRoot != nullptr; }, L"the Window content to load"));

        LOG_OUTPUT(L"The Window hosts its content inside its own WindowChrome.");
        RunOnUIThread([&]()
        {
            xaml::DependencyObject^ ancestor = xaml_media::VisualTreeHelper::GetParent(content);
            while (ancestor != nullptr && ownChrome == nullptr)
            {
                LOG_OUTPUT(L"  ancestor %s", ancestor->GetType()->FullName->Data());
                std::ignore = reinterpret_cast<IUnknown*>(ancestor)->QueryInterface(IID_PPV_ARGS(&ownChrome));
                ancestor = xaml_media::VisualTreeHelper::GetParent(ancestor);
            }
            VERIFY_IS_NOT_NULL(ownChrome.Get(), L"An ancestor of the Window content is the Window's WindowChrome");
        });

        RunOnUIThread([&]()
        {
            VERIFY_SUCCEEDED(GetWindowChromeFactory(chromeFactory));
            VERIFY_IS_NOT_NULL(chromeFactory.Get());
            VERIFY_SUCCEEDED(chromeFactory.As(&chromeStatics), L"The factory also exposes the WindowChrome statics");
            VERIFY_IS_NOT_NULL(chromeStatics.Get());

            LOG_OUTPUT(L"A null parent Window is rejected.");
            std::ignore = TakeOriginatedError();
            abi_xaml::IWindowChrome* rejected = nullptr;
            VERIFY_ARE_EQUAL(E_INVALIDARG, chromeFactory->CreateInstance(nullptr, &rejected));
            VERIFY_IS_NULL(rejected);
            if (rejected != nullptr)
            {
                rejected->Release();
            }
            VERIFY_ARE_EQUAL(E_INVALIDARG, TakeOriginatedError(), L"The rejection originates E_INVALIDARG");

            LOG_OUTPUT(L"CreateInstance makes a WindowChrome for the Window.");
            const HRESULT createResult = chromeFactory->CreateInstance(abiWindow.Get(), &chrome);
            LOG_OUTPUT(L"CreateInstance returned 0x%08X", createResult);
            VERIFY_SUCCEEDED(createResult);
            VERIFY_IS_NOT_NULL(chrome.Get());
        });
        if (chrome == nullptr || ownChrome == nullptr || chromeStatics == nullptr)
        {
            return;
        }

        // Never set Content on (or otherwise give content to) a factory-created chrome. It belongs to no island, and
        // WindowChrome::OnContentChanged fetches the element's XamlIslandRoot and dereferences it without a null check,
        // so the host would crash. Once that null check exists, setting Content here should be accepted and leave
        // XamlRoot null.
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(HasRuntimeClassName(chrome.Get(), L"Microsoft.UI.Xaml.WindowChrome"));
            VERIFY_ARE_NOT_EQUAL(IdentityOf(chrome.Get()), IdentityOf(ownChrome.Get()),
                L"The factory makes a new chrome instead of returning the Window's own");

            wrl::ComPtr<abi_xaml::Controls::IContentControl> asContentControl;
            VERIFY_SUCCEEDED(chrome.As(&asContentControl), L"A WindowChrome is a ContentControl");

            auto chromeControl = safe_cast<xaml_controls::ContentControl^>(reinterpret_cast<Platform::Object^>(static_cast<IInspectable*>(chrome.Get())));
            auto ownChromeControl = safe_cast<xaml_controls::ContentControl^>(reinterpret_cast<Platform::Object^>(static_cast<IInspectable*>(ownChrome.Get())));

            LOG_OUTPUT(L"The new chrome is not a tab stop, like the Window's own chrome.");
            VERIFY_IS_FALSE(chromeControl->IsTabStop);
            VERIFY_IS_FALSE(ownChromeControl->IsTabStop);

            LOG_OUTPUT(L"The new chrome is not attached to the Window or to any tree.");
            VERIFY_IS_NULL(chromeControl->Content);
            VERIFY_IS_NULL(chromeControl->Parent);
            VERIFY_IS_NULL(chromeControl->XamlRoot);
            VERIFY_IS_FALSE(chromeControl->IsLoaded);
            VERIFY_IS_NULL(xaml_media::VisualTreeHelper::GetParent(chromeControl));

            LOG_OUTPUT(L"Neither chrome is active (no ExtendsContentIntoTitleBar), so neither shows caption buttons.");
            abi_xaml::Visibility captionVisibility = static_cast<abi_xaml::Visibility>(-1);
            VERIFY_SUCCEEDED(chrome->get_CaptionVisibility(&captionVisibility));
            abi_xaml::Visibility ownCaptionVisibility = static_cast<abi_xaml::Visibility>(-1);
            VERIFY_SUCCEEDED(ownChrome->get_CaptionVisibility(&ownCaptionVisibility));
            LOG_OUTPUT(L"CaptionVisibility: new chrome %d, Window's chrome %d", static_cast<int>(captionVisibility), static_cast<int>(ownCaptionVisibility));
            VERIFY_ARE_EQUAL(static_cast<int>(xaml::Visibility::Collapsed), static_cast<int>(captionVisibility));
            VERIFY_ARE_EQUAL(static_cast<int>(ownCaptionVisibility), static_cast<int>(captionVisibility));

            wrl::ComPtr<abi_xaml::IDependencyProperty> captionVisibilityProperty;
            VERIFY_SUCCEEDED(chromeStatics->get_CaptionVisibilityProperty(&captionVisibilityProperty));
            VERIFY_IS_NOT_NULL(captionVisibilityProperty.Get());
            if (captionVisibilityProperty != nullptr)
            {
                auto property = safe_cast<xaml::DependencyProperty^>(reinterpret_cast<Platform::Object^>(static_cast<IInspectable*>(captionVisibilityProperty.Get())));
                auto boxed = chromeControl->GetValue(property);
                VERIFY_IS_NOT_NULL(boxed);
                if (boxed != nullptr)
                {
                    VERIFY_ARE_EQUAL(static_cast<int>(captionVisibility), static_cast<int>(safe_cast<xaml::Visibility>(boxed)),
                        L"The property getter and the dependency property agree");
                }
            }

            LOG_OUTPUT(L"Each call makes a new chrome.");
            VERIFY_SUCCEEDED(chromeFactory->CreateInstance(abiWindow.Get(), &secondChrome));
            VERIFY_IS_NOT_NULL(secondChrome.Get());
            VERIFY_ARE_NOT_EQUAL(IdentityOf(chrome.Get()), IdentityOf(secondChrome.Get()));
            VERIFY_ARE_NOT_EQUAL(IdentityOf(ownChrome.Get()), IdentityOf(secondChrome.Get()));
        });

        LOG_OUTPUT(L"From a thread without Xaml, creating the chrome is rejected and produces nothing.");
        {
            abi_xaml::IWindowChrome* offThread = nullptr;
            const HRESULT offThreadResult = chromeFactory->CreateInstance(abiWindow.Get(), &offThread);
            LOG_OUTPUT(L"Off-thread CreateInstance returned 0x%08X", offThreadResult);
            VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, offThreadResult);
            VERIFY_IS_NULL(offThread);
            if (offThread != nullptr)
            {
                RunOnUIThread([offThread]() { offThread->Release(); });
            }
            std::ignore = TakeOriginatedError();
        }

        LOG_OUTPUT(L"Creating and releasing chromes did not change the Window.");
        ReleaseOnUIThreadNoThrow(secondChrome, chrome);
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(IdentityOf(content), IdentityOf(window->Content), L"The Window keeps its content");
            VERIFY_IS_TRUE(content->IsLoaded);
            VERIFY_IS_NOT_NULL(content->XamlRoot);
            VERIFY_IS_FALSE(window->ExtendsContentIntoTitleBar);
            VERIFY_IS_FALSE(window->AppWindow->TitleBar->ExtendsContentIntoTitleBar);

            wrl::ComPtr<abi_xaml::IWindowChrome> currentChrome;
            xaml::DependencyObject^ ancestor = xaml_media::VisualTreeHelper::GetParent(content);
            while (ancestor != nullptr && currentChrome == nullptr)
            {
                std::ignore = reinterpret_cast<IUnknown*>(ancestor)->QueryInterface(IID_PPV_ARGS(&currentChrome));
                ancestor = xaml_media::VisualTreeHelper::GetParent(ancestor);
            }
            VERIFY_ARE_EQUAL(IdentityOf(ownChrome.Get()), IdentityOf(currentChrome.Get()),
                L"The Window's content is still hosted by the Window's own chrome");
        });
    }

} } } } } }
