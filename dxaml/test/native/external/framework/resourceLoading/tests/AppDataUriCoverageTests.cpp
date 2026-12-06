// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "AppDataUriCoverageTests.h"

#include <XamlTailored.h>
#include <DisableErrorReportingScopeGuard.h>
#include <HostingCoverageTestHelpers.h>
#include <TestCleanupWrapper.h>

#include <algorithm>
#include <cwctype>
#include <string>
#include <vector>

using namespace test_infra;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Common::HostingCoverage;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace ResourceLoading {

    namespace
    {
        // Public HRESULT of a XamlParseException, which LoadComponent reports for any resource it cannot load.
        const HRESULT c_xamlParseFailed = static_cast<HRESULT>(0x802B000A);

        const wchar_t c_subfolderName[] = L"AppDataUriCoverageTests";
        const wchar_t c_fileName[] = L"content.xaml";
        const wchar_t c_relativeUriPath[] = L"AppDataUriCoverageTests/content.xaml";

        // The same relative path holds a different marker in each folder, so a URI that resolves to the wrong
        // folder loads the wrong marker instead of failing.
        const wchar_t c_localMarker[] = L"AppDataUriCoverage-local";
        const wchar_t c_roamingMarker[] = L"AppDataUriCoverage-roaming";
        const wchar_t c_tempMarker[] = L"AppDataUriCoverage-temp";

        struct AppDataFolderPaths
        {
            std::wstring local;
            std::wstring roaming;
            std::wstring temp;
        };

        // ms-appdata needs package identity. If the host has none, log the failure so the test fails with a clear
        // message instead of crashing the host.
        bool TryGetAppDataFolderPaths(AppDataFolderPaths& paths)
        {
            try
            {
                auto appData = ::Windows::Storage::ApplicationData::Current;
                paths.local = appData->LocalFolder->Path->Data();
                paths.roaming = appData->RoamingFolder->Path->Data();
                paths.temp = appData->TemporaryFolder->Path->Data();
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"Windows.Storage.ApplicationData.Current (or a folder of it) failed with 0x%08X. "
                    L"ms-appdata URIs need a host with package identity (UAP:Host PackagedCwa).", e->HResult);
                return false;
            }

            LOG_OUTPUT(L"LocalFolder: %s", paths.local.c_str());
            LOG_OUTPUT(L"RoamingFolder: %s", paths.roaming.c_str());
            LOG_OUTPUT(L"TemporaryFolder: %s", paths.temp.c_str());
            return !paths.local.empty() && !paths.roaming.empty() && !paths.temp.empty();
        }

        bool TryGetPackageIdentityName(std::wstring& name)
        {
            try
            {
                name = ::Windows::ApplicationModel::Package::Current->Id->Name->Data();
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"Windows.ApplicationModel.Package.Current failed with 0x%08X.", e->HResult);
                return false;
            }

            LOG_OUTPUT(L"Package identity name: %s", name.c_str());
            return !name.empty();
        }

        std::string MakePanelMarkup(const wchar_t* marker)
        {
            std::string markup =
                "\xEF\xBB\xBF"
                "<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                "<TextBlock Text='";
            for (const wchar_t* current = marker; *current != L'\0'; ++current)
            {
                // The markers are ASCII.
                markup.push_back(static_cast<char>(*current));
            }
            markup += "'/></StackPanel>";
            return markup;
        }

        bool EnsureDirectory(const std::wstring& path)
        {
            if (::CreateDirectoryW(path.c_str(), nullptr))
            {
                return true;
            }

            const DWORD error = ::GetLastError();
            if (error == ERROR_ALREADY_EXISTS)
            {
                return true;
            }

            LOG_OUTPUT(L"CreateDirectoryW(%s) failed with %u.", path.c_str(), error);
            return false;
        }

        bool WriteFileContent(const std::wstring& path, const std::string& content)
        {
            wil::unique_hfile file(::CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
            if (!file)
            {
                const DWORD error = ::GetLastError();
                LOG_OUTPUT(L"CreateFileW(%s) failed with %u.", path.c_str(), error);
                return false;
            }

            DWORD written = 0;
            if (!::WriteFile(file.get(), content.data(), static_cast<DWORD>(content.size()), &written, nullptr)
                || written != content.size())
            {
                const DWORD error = ::GetLastError();
                LOG_OUTPUT(L"WriteFile(%s) failed with %u (%u of %u bytes written).",
                    path.c_str(), error, written, static_cast<DWORD>(content.size()));
                return false;
            }

            return true;
        }

        // Tracks what the test writes into the app data folders so a scope_exit can delete it on every exit path.
        class AppDataTestFiles
        {
        public:
            AppDataTestFiles() = default;
            AppDataTestFiles(const AppDataTestFiles&) = delete;
            AppDataTestFiles& operator=(const AppDataTestFiles&) = delete;

            // Writes <folder>\AppDataUriCoverageTests\content.xaml with a StackPanel holding one TextBlock(marker).
            bool Write(const std::wstring& folder, const wchar_t* marker)
            {
                const std::wstring directory = folder + L"\\" + c_subfolderName;
                if (!EnsureDirectory(folder) || !EnsureDirectory(directory))
                {
                    return false;
                }
                m_directories.push_back(directory);

                const std::wstring file = directory + L"\\" + c_fileName;
                m_files.push_back(file);
                return WriteFileContent(file, MakePanelMarkup(marker));
            }

            void DeleteAll() noexcept
            {
                try
                {
                    for (const auto& file : m_files)
                    {
                        if (!::DeleteFileW(file.c_str()))
                        {
                            const DWORD error = ::GetLastError();
                            if (error != ERROR_FILE_NOT_FOUND)
                            {
                                LOG_OUTPUT(L"Could not delete %s (%u).", file.c_str(), error);
                            }
                        }
                    }
                    for (const auto& directory : m_directories)
                    {
                        if (!::RemoveDirectoryW(directory.c_str()))
                        {
                            const DWORD error = ::GetLastError();
                            if (error != ERROR_FILE_NOT_FOUND)
                            {
                                LOG_OUTPUT(L"Could not remove %s (%u).", directory.c_str(), error);
                            }
                        }
                    }
                }
                catch (...)
                {
                    // Cleanup runs from a scope_exit and must not throw; a failed log line is not worth failing for.
                }
                m_files.clear();
                m_directories.clear();
            }

        private:
            std::vector<std::wstring> m_files;
            std::vector<std::wstring> m_directories;
        };

        Platform::String^ ToPlatformString(const std::wstring& value)
        {
            return ref new Platform::String(value.c_str(), static_cast<unsigned int>(value.size()));
        }

        // Must run on the UI thread. Returns the HRESULT LoadComponent reports so no exception escapes the UI callback.
        HRESULT TryLoadComponent(StackPanel^ component, Platform::String^ uriString, bool* uriCreated)
        {
            *uriCreated = false;
            ::Windows::Foundation::Uri^ uri = nullptr;
            const HRESULT uriResult = CallAndGetHResult([&]() { uri = ref new ::Windows::Foundation::Uri(uriString); });
            if (FAILED(uriResult))
            {
                return uriResult;
            }
            *uriCreated = true;

            return CallAndGetHResult([&]() { Application::LoadComponent(component, uri); });
        }

        void VerifyLoadComponentLoadsMarker(const std::wstring& uri, const wchar_t* expectedMarker)
        {
            Platform::String^ uriString = ToPlatformString(uri);
            RunOnUIThread([uriString, expectedMarker]()
            {
                auto panel = ref new StackPanel();
                bool uriCreated = false;
                const HRESULT hr = TryLoadComponent(panel, uriString, &uriCreated);
                LOG_OUTPUT(L"LoadComponent(%s): uriCreated=%d hr=0x%08X children=%u",
                    uriString->Data(), uriCreated, hr, panel->Children->Size);

                VERIFY_IS_TRUE(uriCreated, L"The ms-appdata URI must be a valid Windows.Foundation.Uri.");
                VERIFY_ARE_EQUAL(S_OK, hr, L"LoadComponent must resolve the ms-appdata URI.");
                if (FAILED(hr))
                {
                    return;
                }

                VERIFY_ARE_EQUAL(1u, panel->Children->Size, L"The component gets exactly the one child from the file.");
                if (panel->Children->Size != 1)
                {
                    return;
                }

                auto textBlock = dynamic_cast<TextBlock^>(panel->Children->GetAt(0));
                VERIFY_IS_NOT_NULL(textBlock, L"The loaded child is the file's TextBlock.");
                if (!textBlock)
                {
                    return;
                }

                VERIFY_ARE_EQUAL(ref new Platform::String(expectedMarker), textBlock->Text,
                    L"The content comes from the folder that the URI names.");
            });
        }

        void VerifyLoadComponentRejects(const std::wstring& uri)
        {
            Platform::String^ uriString = ToPlatformString(uri);
            RunOnUIThread([uriString]()
            {
                auto panel = ref new StackPanel();
                bool uriCreated = false;
                const HRESULT hr = TryLoadComponent(panel, uriString, &uriCreated);
                LOG_OUTPUT(L"LoadComponent(%s): uriCreated=%d hr=0x%08X children=%u",
                    uriString->Data(), uriCreated, hr, panel->Children->Size);

                VERIFY_IS_TRUE(uriCreated, L"The ms-appdata URI must be a valid Windows.Foundation.Uri.");
                VERIFY_ARE_EQUAL(c_xamlParseFailed, hr, L"LoadComponent reports an unloadable resource as a XAML parse failure.");
                VERIFY_ARE_EQUAL(0u, panel->Children->Size, L"A rejected load leaves the component empty.");
            });
        }
    }

    bool AppDataUriCoverageTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool AppDataUriCoverageTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool AppDataUriCoverageTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void AppDataUriCoverageTests::LoadComponentResolvesLocalRoamingAndTempAppDataUris()
    {
        TestCleanupWrapper cleanup;

        AppDataFolderPaths folders;
        if (!TryGetAppDataFolderPaths(folders))
        {
            VERIFY_FAIL(L"ApplicationData.Current is not available in this host; ms-appdata URIs cannot be resolved.");
            return;
        }

        std::wstring packageName;
        if (!TryGetPackageIdentityName(packageName))
        {
            VERIFY_FAIL(L"Package.Current is not available in this host; the ms-appdata authority form cannot be tested.");
            return;
        }

        AppDataTestFiles files;
        auto deleteFiles = wil::scope_exit([&files]() { files.DeleteAll(); });

        VERIFY_IS_TRUE(files.Write(folders.local, c_localMarker));
        VERIFY_IS_TRUE(files.Write(folders.roaming, c_roamingMarker));
        VERIFY_IS_TRUE(files.Write(folders.temp, c_tempMarker));

        LOG_OUTPUT(L"The reserved folders map to LocalFolder, RoamingFolder and TemporaryFolder.");
        VerifyLoadComponentLoadsMarker(std::wstring(L"ms-appdata:///local/") + c_relativeUriPath, c_localMarker);
        VerifyLoadComponentLoadsMarker(std::wstring(L"ms-appdata:///roaming/") + c_relativeUriPath, c_roamingMarker);
        VerifyLoadComponentLoadsMarker(std::wstring(L"ms-appdata:///temp/") + c_relativeUriPath, c_tempMarker);

        LOG_OUTPUT(L"The authority may name the current package; the host name is case-insensitive.");
        VerifyLoadComponentLoadsMarker(L"ms-appdata://" + packageName + L"/local/" + c_relativeUriPath, c_localMarker);

        std::wstring upperCasePackageName = packageName;
        std::transform(upperCasePackageName.begin(), upperCasePackageName.end(), upperCasePackageName.begin(),
            [](wchar_t c) { return static_cast<wchar_t>(std::towupper(c)); });
        LOG_OUTPUT(L"Upper-cased package name: %s", upperCasePackageName.c_str());
        VerifyLoadComponentLoadsMarker(L"ms-appdata://" + upperCasePackageName + L"/temp/" + c_relativeUriPath, c_tempMarker);

        LOG_OUTPUT(L"A later lookup in the same XAML core still resolves.");
        VerifyLoadComponentLoadsMarker(std::wstring(L"ms-appdata:///roaming/") + c_relativeUriPath, c_roamingMarker);
    }

    void AppDataUriCoverageTests::LoadComponentRejectsForeignHostAndUnknownFolderAppDataUris()
    {
        TestCleanupWrapper cleanup;

        AppDataFolderPaths folders;
        if (!TryGetAppDataFolderPaths(folders))
        {
            VERIFY_FAIL(L"ApplicationData.Current is not available in this host; ms-appdata URIs cannot be resolved.");
            return;
        }

        std::wstring packageName;
        if (!TryGetPackageIdentityName(packageName))
        {
            VERIFY_FAIL(L"Package.Current is not available in this host; a foreign authority cannot be told apart.");
            return;
        }

        const std::wstring foreignPackageName = L"not.this.package";
        VERIFY_ARE_NOT_EQUAL(0, _wcsicmp(foreignPackageName.c_str(), packageName.c_str()),
            L"The foreign authority must differ from the current package name.");

        AppDataTestFiles files;
        auto deleteFiles = wil::scope_exit([&files]() { files.DeleteAll(); });

        // The file exists, so each URI below would load it if its authority or folder were ignored.
        VERIFY_IS_TRUE(files.Write(folders.local, c_localMarker));

        {
            DisableErrorReportingScopeGuard disableErrors;

            LOG_OUTPUT(L"Another package's authority is rejected.");
            VerifyLoadComponentRejects(L"ms-appdata://" + foreignPackageName + L"/local/" + c_relativeUriPath);

            LOG_OUTPUT(L"A top-level folder other than local, roaming or temp is rejected.");
            VerifyLoadComponentRejects(std::wstring(L"ms-appdata:///notafolder/") + c_relativeUriPath);

            LOG_OUTPUT(L"A URI that names only the reserved folder has no file to load.");
            VerifyLoadComponentRejects(L"ms-appdata:///local");

            LOG_OUTPUT(L"An empty top-level folder is rejected.");
            VerifyLoadComponentRejects(std::wstring(L"ms-appdata:////") + c_relativeUriPath);

            LOG_OUTPUT(L"A missing file under a valid folder does not load.");
            VerifyLoadComponentRejects(L"ms-appdata:///local/AppDataUriCoverageTests/missing.xaml");
        }

        LOG_OUTPUT(L"A valid URI still loads after the rejected ones.");
        VerifyLoadComponentLoadsMarker(std::wstring(L"ms-appdata:///local/") + c_relativeUriPath, c_localMarker);
    }
} } } } } }
