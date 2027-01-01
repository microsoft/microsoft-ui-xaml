// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.

#include "pch.h"
#include "Telemetry.h"
#include "Workload.h"
#include <winrt/Windows.UI.Xaml.Interop.h>
#include <winrt/Microsoft.UI.Xaml.XamlTypeInfo.h>
#include <winrt/Microsoft.UI.Windowing.h>

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace winrt::Microsoft::UI::Xaml::Markup;

namespace
{
    struct PerformanceApp : ApplicationT<PerformanceApp, IXamlMetadataProvider>
    {
        PerformanceApp(perf::LaunchOptions options, int& exitCode) :
            m_options(std::move(options)), m_exitCode(exitCode)
        {
            perf::WritePhase(m_options, L"App initialized");
        }

        IXamlType GetXamlType(const winrt::Windows::UI::Xaml::Interop::TypeName& type)
        {
            return Metadata().GetXamlType(type);
        }

        IXamlType GetXamlType(const hstring& name)
        {
            return Metadata().GetXamlType(name);
        }

        com_array<XmlnsDefinition> GetXmlnsDefinitions()
        {
            return Metadata().GetXmlnsDefinitions();
        }

        void OnLaunched(const LaunchActivatedEventArgs&)
        {
            RunAsync();
        }

    private:
        winrt::Microsoft::UI::Xaml::XamlTypeInfo::XamlControlsXamlMetaDataProvider Metadata()
        {
            if (!m_metadata)
            {
                m_metadata = winrt::Microsoft::UI::Xaml::XamlTypeInfo::XamlControlsXamlMetaDataProvider{};
            }
            return m_metadata;
        }

        fire_and_forget RunAsync()
        {
            [[maybe_unused]] auto lifetime = get_strong();
            try
            {
                perf::WritePhase(m_options, L"Window creation");
                Resources().MergedDictionaries().Append(XamlControlsResources{});
                m_window = Window{};
                m_window.Title(L"WinUI TreeView performance scenarios");
                m_window.AppWindow().Resize({ 960, 640 });
                Grid content;
                perf::WritePhase(m_options, L"Control creation");
                TreeView tree;
                content.Children().Append(tree);
                m_window.Content(content);
                perf::WritePhase(m_options, L"Window activation");
                m_window.Activate();
                m_exitCode = co_await perf::RunScenarioAsync(tree, m_options) ? 0 : 1;
            }
            catch (const hresult_error& error)
            {
                perf::WriteFailure(m_options, error.code(), error.message().c_str());
                m_exitCode = 1;
            }
            catch (const std::exception& error)
            {
                const auto message = to_hstring(error.what());
                perf::WriteFailure(m_options, E_FAIL, message.c_str());
                m_exitCode = 1;
            }
            if (m_window) { m_window.Close(); }
            else { Application::Current().Exit(); }
        }

        perf::LaunchOptions m_options;
        int& m_exitCode;
        Window m_window{ nullptr };
        winrt::Microsoft::UI::Xaml::XamlTypeInfo::XamlControlsXamlMetaDataProvider m_metadata{ nullptr };
    };
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    perf::LaunchOptions options;
    int exitCode = 1;
    bool registered = false;
    try
    {
        options = perf::ParseLaunchOptions();
        perf::RegisterProvider();
        registered = true;
        init_apartment(apartment_type::single_threaded);
        com_ptr<PerformanceApp> app;
        Application::Start([&](auto&&) { app = make_self<PerformanceApp>(options, exitCode); });
    }
    catch (const hresult_error& error)
    {
        perf::WriteFailure(options, error.code(), error.message().c_str());
    }
    catch (const std::exception& error)
    {
        const auto message = to_hstring(error.what());
        perf::WriteFailure(options, E_FAIL, message.c_str());
    }
    if (registered) { perf::UnregisterProvider(); }
    return exitCode;
}
