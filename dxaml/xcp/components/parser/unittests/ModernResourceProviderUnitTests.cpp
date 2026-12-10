// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"

#include "ModernResourceProviderUnitTests.h"

#include <XamlLogging.h>
#include <ModernResourceProvider.h>
#include <UriXStringGetters.h>
#include <winuri.h>
#include <wrl.h>
#include <map>
#include <string>
#include <vector>

namespace mwar = ABI::Microsoft::Windows::ApplicationModel::Resources;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Parser {

namespace
{
    class FakeResourceContext final : public wrl::RuntimeClass<
        wrl::RuntimeClassFlags<wrl::WinRtClassicComMix>,
        mwar::IResourceContext>
    {
    public:
        IFACEMETHODIMP get_QualifierValues(
            __FIMap_2_HSTRING_HSTRING** /*value*/) override
        {
            return E_NOTIMPL;
        }
    };

    class FakeResourceCandidate final : public wrl::RuntimeClass<
        wrl::RuntimeClassFlags<wrl::WinRtClassicComMix>,
        mwar::IResourceCandidate>
    {
    public:
        explicit FakeResourceCandidate(std::wstring value)
            : m_value(std::move(value))
        {
        }

        IFACEMETHODIMP get_ValueAsString(HSTRING* value) override
        {
            return WindowsCreateString(m_value.c_str(), static_cast<UINT32>(m_value.size()), value);
        }

        IFACEMETHODIMP get_ValueAsBytes(UINT32* /*valueLength*/, BYTE** /*value*/) override
        {
            return E_NOTIMPL;
        }

        IFACEMETHODIMP get_Kind(mwar::ResourceCandidateKind* value) override
        {
            *value = mwar::ResourceCandidateKind_String;
            return S_OK;
        }

        IFACEMETHODIMP get_QualifierValues(__FIMapView_2_HSTRING_HSTRING** /*value*/) override
        {
            return E_NOTIMPL;
        }

    private:
        std::wstring m_value;
    };

    class FakeNamedCandidatePair final : public wrl::RuntimeClass<
        wrl::RuntimeClassFlags<wrl::WinRtClassicComMix>,
        wfc::IKeyValuePair<HSTRING, mwar::ResourceCandidate*>>
    {
    public:
        FakeNamedCandidatePair(std::wstring key, wrl::ComPtr<mwar::IResourceCandidate> value)
            : m_key(std::move(key))
            , m_value(std::move(value))
        {
        }

        IFACEMETHODIMP get_Key(HSTRING* key) override
        {
            return WindowsCreateString(m_key.c_str(), static_cast<UINT32>(m_key.size()), key);
        }

        IFACEMETHODIMP get_Value(mwar::IResourceCandidate** value) override
        {
            return m_value.CopyTo(value);
        }

    private:
        std::wstring m_key;
        wrl::ComPtr<mwar::IResourceCandidate> m_value;
    };

    class FakeResourceMap final : public wrl::RuntimeClass<
        wrl::RuntimeClassFlags<wrl::WinRtClassicComMix>,
        mwar::IResourceMap>
    {
    public:
        void AddFile(std::wstring key, std::wstring value)
        {
            m_files[std::move(key)] = std::move(value);
        }

        void AddSubtree(std::wstring subtreePath, std::vector<std::pair<std::wstring, std::wstring>> entries)
        {
            m_subtrees[std::move(subtreePath)] = std::move(entries);
        }

        void SetExpectedContext(mwar::IResourceContext* expectedContext)
        {
            m_expectedContext = expectedContext;
        }

        void SetFailLookup(HRESULT hr)
        {
            m_failLookupHr = hr;
        }

        const std::vector<std::wstring>& QueriedKeys() const { return m_queriedKeys; }
        const std::vector<std::wstring>& QueriedSubtrees() const { return m_queriedSubtrees; }

        void ResetQueries()
        {
            m_queriedKeys.clear();
            m_queriedSubtrees.clear();
        }

        IFACEMETHODIMP get_ResourceCount(UINT32* value) override
        {
            *value = static_cast<UINT32>(m_subtreeEntries.size());
            return S_OK;
        }

        IFACEMETHODIMP GetSubtree(HSTRING /*reference*/, mwar::IResourceMap** /*result*/) override
        {
            return E_NOTIMPL;
        }

        IFACEMETHODIMP TryGetSubtree(HSTRING reference, mwar::IResourceMap** result) override
        {
            *result = nullptr;
            std::wstring key(WindowsGetStringRawBuffer(reference, nullptr));
            m_queriedSubtrees.push_back(key);

            if (FAILED(m_failLookupHr))
            {
                return m_failLookupHr;
            }

            auto it = m_subtrees.find(key);
            if (it == m_subtrees.end())
            {
                return S_OK;
            }

            auto child = wrl::Make<FakeResourceMap>();
            child->m_subtreeEntries = it->second;
            child->m_expectedContext = m_expectedContext;
            *result = child.Detach();
            return S_OK;
        }

        IFACEMETHODIMP GetValue(HSTRING /*resource*/, mwar::IResourceCandidate** /*result*/) override
        {
            return E_NOTIMPL;
        }

        IFACEMETHODIMP GetValueWithContext(
            HSTRING /*resource*/,
            mwar::IResourceContext* /*context*/,
            mwar::IResourceCandidate** /*result*/) override
        {
            return E_NOTIMPL;
        }

        IFACEMETHODIMP GetValueByIndex(
            UINT32 /*index*/,
            wfc::IKeyValuePair<HSTRING, mwar::ResourceCandidate*>** /*result*/) override
        {
            return E_NOTIMPL;
        }

        IFACEMETHODIMP GetValueByIndexWithContext(
            UINT32 index,
            mwar::IResourceContext* context,
            wfc::IKeyValuePair<HSTRING, mwar::ResourceCandidate*>** result) override
        {
            *result = nullptr;
            if (m_expectedContext && context != m_expectedContext)
            {
                return E_INVALIDARG;
            }
            if (index >= m_subtreeEntries.size())
            {
                return E_BOUNDS;
            }

            auto candidate = wrl::Make<FakeResourceCandidate>(m_subtreeEntries[index].second);
            auto pair = wrl::Make<FakeNamedCandidatePair>(m_subtreeEntries[index].first, candidate);
            *result = pair.Detach();
            return S_OK;
        }

        IFACEMETHODIMP TryGetValue(HSTRING /*resource*/, mwar::IResourceCandidate** /*result*/) override
        {
            return E_NOTIMPL;
        }

        IFACEMETHODIMP TryGetValueWithContext(
            HSTRING resource,
            mwar::IResourceContext* context,
            mwar::IResourceCandidate** result) override
        {
            *result = nullptr;
            std::wstring key(WindowsGetStringRawBuffer(resource, nullptr));
            m_queriedKeys.push_back(key);

            if (m_expectedContext && context != m_expectedContext)
            {
                return E_INVALIDARG;
            }

            if (FAILED(m_failLookupHr))
            {
                return m_failLookupHr;
            }

            auto it = m_files.find(key);
            if (it == m_files.end())
            {
                return S_OK;
            }

            auto candidate = wrl::Make<FakeResourceCandidate>(it->second);
            *result = candidate.Detach();
            return S_OK;
        }

    private:
        std::map<std::wstring, std::wstring> m_files;
        std::map<std::wstring, std::vector<std::pair<std::wstring, std::wstring>>> m_subtrees;
        std::vector<std::pair<std::wstring, std::wstring>> m_subtreeEntries;
        std::vector<std::wstring> m_queriedKeys;
        std::vector<std::wstring> m_queriedSubtrees;
        mwar::IResourceContext* m_expectedContext = nullptr;
        HRESULT m_failLookupHr = S_OK;
    };

    class FakeResourceManager final : public wrl::RuntimeClass<
        wrl::RuntimeClassFlags<wrl::WinRtClassicComMix>,
        mwar::IResourceManager>
    {
    public:
        FakeResourceManager()
            : m_map(wrl::Make<FakeResourceMap>())
            , m_context(wrl::Make<FakeResourceContext>())
        {
            m_map->SetExpectedContext(m_context.Get());
        }

        FakeResourceMap* Map() const { return m_map.Get(); }
        mwar::IResourceContext* Context() const { return m_context.Get(); }

        IFACEMETHODIMP get_MainResourceMap(mwar::IResourceMap** value) override
        {
            return m_map.CopyTo(value);
        }

        IFACEMETHODIMP CreateResourceContext(mwar::IResourceContext** result) override
        {
            return m_context.CopyTo(result);
        }

        IFACEMETHODIMP add_ResourceNotFound(
            __FITypedEventHandler_2_Microsoft__CWindows__CApplicationModel__CResources__CResourceManager_Microsoft__CWindows__CApplicationModel__CResources__CResourceNotFoundEventArgs* /*handler*/,
            EventRegistrationToken* /*token*/) override
        {
            return E_NOTIMPL;
        }

        IFACEMETHODIMP remove_ResourceNotFound(EventRegistrationToken /*token*/) override
        {
            return E_NOTIMPL;
        }

    private:
        wrl::ComPtr<FakeResourceMap> m_map;
        wrl::ComPtr<FakeResourceContext> m_context;
    };

    xref_ptr<IPALUri> CreateMsResourceUri(const wchar_t* uriString)
    {
        xref_ptr<IPALUri> uri;
        VERIFY_SUCCEEDED(CWinUriFactory::Create(static_cast<XUINT32>(wcslen(uriString)), uriString, uri.ReleaseAndGetAddressOf()));

        xstring_ptr scheme;
        VERIFY_SUCCEEDED(UriXStringGetters::GetScheme(uri.get(), &scheme));
        if (scheme.Equals(XSTRING_PTR_EPHEMERAL(L"ms-appx"), xstrCompareCaseInsensitive))
        {
            xref_ptr<IPALUri> transformed;
            VERIFY_SUCCEEDED(uri->TransformToMsResourceUri(transformed.ReleaseAndGetAddressOf()));
            return transformed;
        }

        return uri;
    }

    std::wstring ReadCandidateString(mwar::IResourceCandidate* candidate)
    {
        VERIFY_IS_NOT_NULL(candidate);
        wrl_wrappers::HString value;
        VERIFY_SUCCEEDED(candidate->get_ValueAsString(value.GetAddressOf()));
        return std::wstring(value.GetRawBuffer(nullptr));
    }
}

    void ModernResourceProviderUnitTests::FrameworkPackageSubcomponentFilesResolveFromFrameworkPri()
    {
        auto appManager = wrl::Make<FakeResourceManager>();
        auto frameworkManager = wrl::Make<FakeResourceManager>();

        const std::pair<const wchar_t*, const wchar_t*> cases[] = {
            { L"ms-appx:///Microsoft.UI.Xaml/Themes/themeresources.xaml",
              L"Files/Microsoft.UI.Xaml/Themes/themeresources.xaml" },
            { L"ms-appx:///Microsoft.UI.Xaml.Controls.Charts/Themes/ThemeResources.xaml",
              L"Files/Microsoft.UI.Xaml.Controls.Charts/Themes/ThemeResources.xaml" },
            { L"ms-appx:///Microsoft.UI.Xaml.Controls.Charts/Themes/Generic.xaml",
              L"Files/Microsoft.UI.Xaml.Controls.Charts/Themes/Generic.xaml" },
            { L"ms-appx:///Microsoft.UI.Xaml.Controls.Tabular/Themes/themeresources.xaml",
              L"Files/Microsoft.UI.Xaml.Controls.Tabular/Themes/themeresources.xaml" },
            { L"ms-appx:///Microsoft.UI.Xaml.Controls.Tabular/Themes/generic.xaml",
              L"Files/Microsoft.UI.Xaml.Controls.Tabular/Themes/generic.xaml" },
            { L"ms-appx:///Microsoft.UI.Xaml.Controls.Inking/Themes/Generic.xaml",
              L"Files/Microsoft.UI.Xaml.Controls.Inking/Themes/Generic.xaml" },
            { L"ms-appx:///microsoft.ui.xaml.controls.charts/themes/themeresources.xaml",
              L"Files/microsoft.ui.xaml.controls.charts/themes/themeresources.xaml" },
        };

        for (const auto& c : cases)
        {
            frameworkManager->Map()->AddFile(c.second, L"from-framework");
            appManager->Map()->AddFile(c.second, L"from-app");
        }

        xref_ptr<ModernResourceProvider> provider;
        provider.attach(new ModernResourceProvider(nullptr));
        provider->m_appResourceManager = appManager;
        provider->m_appResourceContext = appManager->Context();
        provider->m_frameworkPackageResourceManager = frameworkManager;
        provider->m_frameworkPackageResourceContext = frameworkManager->Context();

        for (const auto& c : cases)
        {
            frameworkManager->Map()->ResetQueries();
            appManager->Map()->ResetQueries();

            auto uri = CreateMsResourceUri(c.first);
            wrl::ComPtr<mwar::IResourceCandidate> candidate;
            VERIFY_SUCCEEDED(provider->TryGetResourceCandidate(uri.get(), candidate));

            VERIFY_IS_NOT_NULL(candidate.Get());
            VERIFY_ARE_EQUAL(std::wstring(L"from-framework"), ReadCandidateString(candidate.Get()));
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), frameworkManager->Map()->QueriedKeys().size());
            VERIFY_ARE_EQUAL(static_cast<size_t>(0), appManager->Map()->QueriedKeys().size());
        }
    }

    void ModernResourceProviderUnitTests::FrameworkPackageMissFallsBackToAppPri()
    {
        auto appManager = wrl::Make<FakeResourceManager>();
        auto frameworkManager = wrl::Make<FakeResourceManager>();

        // Resource under Microsoft.UI.Xaml.* that only exists in the app's PRI (e.g. DXamlCore's
        // Microsoft.UI.Xaml.Controls/Themes/generic.xaml or an extension library bundled in App.pri).
        const wchar_t* uriStr = L"ms-appx:///Microsoft.UI.Xaml.Controls/Themes/generic.xaml";
        const wchar_t* mrtKey = L"Files/Microsoft.UI.Xaml.Controls/Themes/generic.xaml";
        appManager->Map()->AddFile(mrtKey, L"from-app-fallback");

        xref_ptr<ModernResourceProvider> provider;
        provider.attach(new ModernResourceProvider(nullptr));
        provider->m_appResourceManager = appManager;
        provider->m_appResourceContext = appManager->Context();
        provider->m_frameworkPackageResourceManager = frameworkManager;
        provider->m_frameworkPackageResourceContext = frameworkManager->Context();

        // Case 1: Framework PRI returns S_OK with nullptr candidate -> falls back to app PRI.
        {
            auto uri = CreateMsResourceUri(uriStr);
            wrl::ComPtr<mwar::IResourceCandidate> candidate;
            VERIFY_SUCCEEDED(provider->TryGetResourceCandidate(uri.get(), candidate));
            VERIFY_ARE_EQUAL(std::wstring(L"from-app-fallback"), ReadCandidateString(candidate.Get()));
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), frameworkManager->Map()->QueriedKeys().size());
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), appManager->Map()->QueriedKeys().size());
        }

        // Case 2: Framework PRI returns a failing HRESULT -> still falls back to app PRI.
        {
            frameworkManager->Map()->ResetQueries();
            appManager->Map()->ResetQueries();
            frameworkManager->Map()->SetFailLookup(E_FAIL);

            auto uri = CreateMsResourceUri(uriStr);
            wrl::ComPtr<mwar::IResourceCandidate> candidate;
            VERIFY_SUCCEEDED(provider->TryGetResourceCandidate(uri.get(), candidate));
            VERIFY_ARE_EQUAL(std::wstring(L"from-app-fallback"), ReadCandidateString(candidate.Get()));
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), frameworkManager->Map()->QueriedKeys().size());
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), appManager->Map()->QueriedKeys().size());
        }
    }

    void ModernResourceProviderUnitTests::NonFrameworkAndNamedMapResourcesSkipFrameworkPri()
    {
        auto appManager = wrl::Make<FakeResourceManager>();
        auto frameworkManager = wrl::Make<FakeResourceManager>();

        const std::pair<const wchar_t*, const wchar_t*> cases[] = {
            { L"ms-appx:///MainPage.xaml",
              L"Files/MainPage.xaml" },
            { L"ms-appx:///Themes/Generic.xaml",
              L"Files/Themes/Generic.xaml" },
            { L"ms-appx:///Microsoft.UI.XamlExtra/Themes/Generic.xaml",
              L"Files/Microsoft.UI.XamlExtra/Themes/Generic.xaml" },
            { L"ms-resource://CustomMap/Files/Microsoft.UI.Xaml.Controls.Charts/Themes/ThemeResources.xaml",
              L"ms-resource://CustomMap/Files/Microsoft.UI.Xaml.Controls.Charts/Themes/ThemeResources.xaml" },
        };

        for (const auto& c : cases)
        {
            appManager->Map()->AddFile(c.second, L"from-app");
            frameworkManager->Map()->AddFile(c.second, L"wrong-framework");
        }

        xref_ptr<ModernResourceProvider> provider;
        provider.attach(new ModernResourceProvider(nullptr));
        provider->m_appResourceManager = appManager;
        provider->m_appResourceContext = appManager->Context();
        provider->m_frameworkPackageResourceManager = frameworkManager;
        provider->m_frameworkPackageResourceContext = frameworkManager->Context();

        for (const auto& c : cases)
        {
            frameworkManager->Map()->ResetQueries();
            appManager->Map()->ResetQueries();

            auto uri = CreateMsResourceUri(c.first);
            wrl::ComPtr<mwar::IResourceCandidate> candidate;
            VERIFY_SUCCEEDED(provider->TryGetResourceCandidate(uri.get(), candidate));

            VERIFY_ARE_EQUAL(std::wstring(L"from-app"), ReadCandidateString(candidate.Get()));
            VERIFY_ARE_EQUAL(static_cast<size_t>(0), frameworkManager->Map()->QueriedKeys().size());
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), appManager->Map()->QueriedKeys().size());
        }
    }

    void ModernResourceProviderUnitTests::SelfContainedUsesAppPriDirectly()
    {
        auto appManager = wrl::Make<FakeResourceManager>();
        appManager->Map()->AddFile(
            L"Files/Microsoft.UI.Xaml.Controls.Charts/Themes/ThemeResources.xaml",
            L"from-self-contained-app");

        xref_ptr<ModernResourceProvider> provider;
        provider.attach(new ModernResourceProvider(nullptr));
        provider->m_appResourceManager = appManager;
        provider->m_appResourceContext = appManager->Context();

        auto uri = CreateMsResourceUri(L"ms-appx:///Microsoft.UI.Xaml.Controls.Charts/Themes/ThemeResources.xaml");
        wrl::ComPtr<mwar::IResourceCandidate> candidate;
        VERIFY_SUCCEEDED(provider->TryGetResourceCandidate(uri.get(), candidate));
        VERIFY_ARE_EQUAL(std::wstring(L"from-self-contained-app"), ReadCandidateString(candidate.Get()));
    }

    void ModernResourceProviderUnitTests::GetPropertyBagRoutesFrameworkResourcesAndFallsBackToAppPri()
    {
        auto appManager = wrl::Make<FakeResourceManager>();
        auto frameworkManager = wrl::Make<FakeResourceManager>();

        frameworkManager->Map()->AddSubtree(
            L"ms-resource:///Microsoft.UI.Xaml/Resources/CoreUid",
            { { L"Text", L"fw-core" } });
        frameworkManager->Map()->AddSubtree(
            L"ms-resource:///Microsoft.UI.Xaml.Controls.Tabular/Resources/TableUid",
            { { L"Text", L"fw-tabular" } });
        appManager->Map()->AddSubtree(
            L"ms-resource:///Microsoft.UI.Xaml.Controls.Custom/Resources/AppUid",
            { { L"Text", L"app-fallback" } });
        appManager->Map()->AddSubtree(
            L"ms-resource:///MyApp/Resources/PageUid",
            { { L"Text", L"app-direct" } });
        appManager->Map()->AddSubtree(
            L"ms-resource://CustomLib/Microsoft.UI.Xaml/Resources/NamedUid",
            { { L"Text", L"app-named" } });
        appManager->Map()->AddSubtree(
            L"ms-resource://Microsoft.UI.Xaml/Resources/NamedWinUiUid",
            { { L"Text", L"app-named-winui" } });

        xref_ptr<ModernResourceProvider> provider;
        provider.attach(new ModernResourceProvider(nullptr));
        provider->m_appResourceManager = appManager;
        provider->m_appResourceContext = appManager->Context();
        provider->m_frameworkPackageResourceManager = frameworkManager;
        provider->m_frameworkPackageResourceContext = frameworkManager->Context();

        // 1. Core WinUI framework x:Uid resolves from framework PRI without querying app PRI.
        {
            frameworkManager->Map()->ResetQueries();
            appManager->Map()->ResetQueries();
            auto uri = CreateMsResourceUri(L"ms-resource:///Microsoft.UI.Xaml/Resources/CoreUid");
            PropertyBag bag;
            VERIFY_SUCCEEDED(provider->GetPropertyBag(uri.get(), bag));
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), bag.size());
            VERIFY_ARE_EQUAL(std::wstring(L"fw-core"), std::wstring(bag[0].second.GetBuffer()));
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), frameworkManager->Map()->QueriedSubtrees().size());
            VERIFY_ARE_EQUAL(static_cast<size_t>(0), appManager->Map()->QueriedSubtrees().size());
        }

        // 2. Split WinUI component (Tabular) x:Uid resolves from framework PRI.
        {
            frameworkManager->Map()->ResetQueries();
            appManager->Map()->ResetQueries();
            auto uri = CreateMsResourceUri(L"ms-resource:///Microsoft.UI.Xaml.Controls.Tabular/Resources/TableUid");
            PropertyBag bag;
            VERIFY_SUCCEEDED(provider->GetPropertyBag(uri.get(), bag));
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), bag.size());
            VERIFY_ARE_EQUAL(std::wstring(L"fw-tabular"), std::wstring(bag[0].second.GetBuffer()));
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), frameworkManager->Map()->QueriedSubtrees().size());
            VERIFY_ARE_EQUAL(static_cast<size_t>(0), appManager->Map()->QueriedSubtrees().size());
        }

        // 3. Miss or error in framework PRI falls back to app PRI with app context.
        {
            frameworkManager->Map()->ResetQueries();
            appManager->Map()->ResetQueries();
            auto uri = CreateMsResourceUri(L"ms-resource:///Microsoft.UI.Xaml.Controls.Custom/Resources/AppUid");
            PropertyBag bag;
            VERIFY_SUCCEEDED(provider->GetPropertyBag(uri.get(), bag));
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), bag.size());
            VERIFY_ARE_EQUAL(std::wstring(L"app-fallback"), std::wstring(bag[0].second.GetBuffer()));
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), frameworkManager->Map()->QueriedSubtrees().size());
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), appManager->Map()->QueriedSubtrees().size());

            frameworkManager->Map()->ResetQueries();
            appManager->Map()->ResetQueries();
            frameworkManager->Map()->SetFailLookup(E_FAIL);
            bag.clear();
            VERIFY_SUCCEEDED(provider->GetPropertyBag(uri.get(), bag));
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), bag.size());
            VERIFY_ARE_EQUAL(std::wstring(L"app-fallback"), std::wstring(bag[0].second.GetBuffer()));
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), frameworkManager->Map()->QueriedSubtrees().size());
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), appManager->Map()->QueriedSubtrees().size());
            frameworkManager->Map()->SetFailLookup(S_OK);
        }

        // 4. App-owned and named-host maps skip framework PRI completely.
        for (const auto& pair : std::vector<std::pair<const wchar_t*, const wchar_t*>>{
                 { L"ms-resource:///MyApp/Resources/PageUid", L"app-direct" },
                 { L"ms-resource://CustomLib/Microsoft.UI.Xaml/Resources/NamedUid", L"app-named" },
                 { L"ms-resource://Microsoft.UI.Xaml/Resources/NamedWinUiUid", L"app-named-winui" },
             })
        {
            frameworkManager->Map()->ResetQueries();
            appManager->Map()->ResetQueries();
            auto uri = CreateMsResourceUri(pair.first);
            PropertyBag bag;
            VERIFY_SUCCEEDED(provider->GetPropertyBag(uri.get(), bag));
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), bag.size());
            VERIFY_ARE_EQUAL(std::wstring(pair.second), std::wstring(bag[0].second.GetBuffer()));
            VERIFY_ARE_EQUAL(static_cast<size_t>(0), frameworkManager->Map()->QueriedSubtrees().size());
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), appManager->Map()->QueriedSubtrees().size());
        }
    }

    void ModernResourceProviderUnitTests::NamedFrameworkResourceMapResolvesFromFrameworkPriWhileIsolatingOtherMaps()
    {
        auto appManager = wrl::Make<FakeResourceManager>();
        auto frameworkManager = wrl::Make<FakeResourceManager>();

        const wchar_t* fwCoreThemeKey = L"ms-resource://Microsoft.WindowsAppRuntime.1.8/Files/Microsoft.UI.Xaml/Themes/themeresources.xbf";
        const wchar_t* fwCoreThemeLowerKey = L"ms-resource://microsoft.windowsappruntime.1.8/Files/Microsoft.UI.Xaml/Themes/themeresources.xbf";
        const wchar_t* otherVersionKey = L"ms-resource://Microsoft.WindowsAppRuntime.1.7/Files/Microsoft.UI.Xaml/Themes/themeresources.xbf";
        const wchar_t* customMapKey = L"ms-resource://CustomMap/Files/Microsoft.UI.Xaml/Themes/themeresources.xbf";

        frameworkManager->Map()->AddFile(fwCoreThemeKey, L"from-framework-named");
        frameworkManager->Map()->AddFile(fwCoreThemeLowerKey, L"from-framework-named-lower");
        frameworkManager->Map()->AddFile(otherVersionKey, L"wrong-framework-version");
        frameworkManager->Map()->AddFile(customMapKey, L"wrong-framework-custom");
        appManager->Map()->AddFile(otherVersionKey, L"from-app-other-version");
        appManager->Map()->AddFile(customMapKey, L"from-app-custom");

        frameworkManager->Map()->AddSubtree(
            L"ms-resource://Microsoft.WindowsAppRuntime.1.8/Microsoft.UI.Xaml/Resources/CoreUid",
            { { L"Text", L"fw-named-uid" } });
        appManager->Map()->AddSubtree(
            L"ms-resource://Microsoft.WindowsAppRuntime.1.7/Microsoft.UI.Xaml/Resources/CoreUid",
            { { L"Text", L"app-other-version-uid" } });

        xref_ptr<ModernResourceProvider> provider;
        provider.attach(new ModernResourceProvider(nullptr));
        provider->m_appResourceManager = appManager;
        provider->m_appResourceContext = appManager->Context();
        provider->m_frameworkPackageResourceManager = frameworkManager;
        provider->m_frameworkPackageResourceContext = frameworkManager->Context();
        VERIFY_SUCCEEDED(xstring_ptr::CloneBuffer(L"Microsoft.WindowsAppRuntime.1.8", &provider->m_frameworkPackageResourceMapName));

        // 1. Named framework map URIs (exact and case-insensitive) resolve from framework PRI
        // even when absent from app PRI.
        for (const auto& c : std::vector<std::pair<const wchar_t*, const wchar_t*>>{
                 { fwCoreThemeKey, L"from-framework-named" },
                 { fwCoreThemeLowerKey, L"from-framework-named-lower" },
             })
        {
            frameworkManager->Map()->ResetQueries();
            appManager->Map()->ResetQueries();

            auto uri = CreateMsResourceUri(c.first);
            wrl::ComPtr<mwar::IResourceCandidate> candidate;
            VERIFY_SUCCEEDED(provider->TryGetResourceCandidate(uri.get(), candidate));
            VERIFY_ARE_EQUAL(std::wstring(c.second), ReadCandidateString(candidate.Get()));
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), frameworkManager->Map()->QueriedKeys().size());
            VERIFY_ARE_EQUAL(static_cast<size_t>(0), appManager->Map()->QueriedKeys().size());
        }

        // 2. Unrelated named maps (including a different framework package version) skip framework PRI.
        for (const auto& c : std::vector<std::pair<const wchar_t*, const wchar_t*>>{
                 { otherVersionKey, L"from-app-other-version" },
                 { customMapKey, L"from-app-custom" },
             })
        {
            frameworkManager->Map()->ResetQueries();
            appManager->Map()->ResetQueries();

            auto uri = CreateMsResourceUri(c.first);
            wrl::ComPtr<mwar::IResourceCandidate> candidate;
            VERIFY_SUCCEEDED(provider->TryGetResourceCandidate(uri.get(), candidate));
            VERIFY_ARE_EQUAL(std::wstring(c.second), ReadCandidateString(candidate.Get()));
            VERIFY_ARE_EQUAL(static_cast<size_t>(0), frameworkManager->Map()->QueriedKeys().size());
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), appManager->Map()->QueriedKeys().size());
        }

        // 3. GetPropertyBag resolves the framework's own named map from framework PRI while isolating other maps.
        {
            frameworkManager->Map()->ResetQueries();
            appManager->Map()->ResetQueries();
            auto uri = CreateMsResourceUri(L"ms-resource://Microsoft.WindowsAppRuntime.1.8/Microsoft.UI.Xaml/Resources/CoreUid");
            PropertyBag bag;
            VERIFY_SUCCEEDED(provider->GetPropertyBag(uri.get(), bag));
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), bag.size());
            VERIFY_ARE_EQUAL(std::wstring(L"fw-named-uid"), std::wstring(bag[0].second.GetBuffer()));
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), frameworkManager->Map()->QueriedSubtrees().size());
            VERIFY_ARE_EQUAL(static_cast<size_t>(0), appManager->Map()->QueriedSubtrees().size());
        }
        {
            frameworkManager->Map()->ResetQueries();
            appManager->Map()->ResetQueries();
            auto uri = CreateMsResourceUri(L"ms-resource://Microsoft.WindowsAppRuntime.1.7/Microsoft.UI.Xaml/Resources/CoreUid");
            PropertyBag bag;
            VERIFY_SUCCEEDED(provider->GetPropertyBag(uri.get(), bag));
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), bag.size());
            VERIFY_ARE_EQUAL(std::wstring(L"app-other-version-uid"), std::wstring(bag[0].second.GetBuffer()));
            VERIFY_ARE_EQUAL(static_cast<size_t>(0), frameworkManager->Map()->QueriedSubtrees().size());
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), appManager->Map()->QueriedSubtrees().size());
        }
    }

    void ModernResourceProviderUnitTests::CbsFrameworkPackageResolvesNonCbsNamedResourceMapWhileIsolatingOtherMaps()
    {
        auto appManager = wrl::Make<FakeResourceManager>();
        auto frameworkManager = wrl::Make<FakeResourceManager>();

        const wchar_t* nonCbsThemeKey = L"ms-resource://Microsoft.WindowsAppRuntime.2/Files/Microsoft.UI.Xaml/Themes/themeresources.xbf";
        const wchar_t* nonCbsThemeLowerKey = L"ms-resource://microsoft.windowsappruntime.2/Files/Microsoft.UI.Xaml/Themes/themeresources.xbf";
        const wchar_t* exactCbsThemeKey = L"ms-resource://Microsoft.WindowsAppRuntime.CBS.2/Files/Microsoft.UI.Xaml/Themes/themeresources.xbf";
        const wchar_t* otherVersionKey = L"ms-resource://Microsoft.WindowsAppRuntime.1.8/Files/Microsoft.UI.Xaml/Themes/themeresources.xbf";
        const wchar_t* customMapKey = L"ms-resource://CustomExtensionMap/Files/Microsoft.UI.Xaml.Controls.Custom/Themes/Generic.xbf";

        frameworkManager->Map()->AddFile(nonCbsThemeKey, L"from-cbs-non-cbs-map");
        frameworkManager->Map()->AddFile(nonCbsThemeLowerKey, L"from-cbs-non-cbs-map-lower");
        frameworkManager->Map()->AddFile(exactCbsThemeKey, L"from-cbs-exact-map");
        frameworkManager->Map()->AddFile(otherVersionKey, L"wrong-framework-version");
        frameworkManager->Map()->AddFile(customMapKey, L"wrong-framework-custom");
        appManager->Map()->AddFile(otherVersionKey, L"from-app-other-version");
        appManager->Map()->AddFile(customMapKey, L"from-app-custom");

        frameworkManager->Map()->AddSubtree(
            L"ms-resource://Microsoft.WindowsAppRuntime.2/Microsoft.UI.Xaml/Resources/CoreUid",
            { { L"Text", L"cbs-non-cbs-uid" } });
        appManager->Map()->AddSubtree(
            L"ms-resource://Microsoft.WindowsAppRuntime.1.8/Microsoft.UI.Xaml/Resources/CoreUid",
            { { L"Text", L"app-other-version-uid" } });

        xref_ptr<ModernResourceProvider> provider;
        provider.attach(new ModernResourceProvider(nullptr));
        provider->m_appResourceManager = appManager;
        provider->m_appResourceContext = appManager->Context();
        provider->m_frameworkPackageResourceManager = frameworkManager;
        provider->m_frameworkPackageResourceContext = frameworkManager->Context();
        VERIFY_SUCCEEDED(xstring_ptr::CloneBuffer(L"Microsoft.WindowsAppRuntime.CBS.2", &provider->m_frameworkPackageResourceMapName));

        // 1. Versioned CBS package resolves both its non-CBS PRI ResourceMap name and its exact package name.
        for (const auto& c : std::vector<std::pair<const wchar_t*, const wchar_t*>>{
                 { nonCbsThemeKey, L"from-cbs-non-cbs-map" },
                 { nonCbsThemeLowerKey, L"from-cbs-non-cbs-map-lower" },
                 { exactCbsThemeKey, L"from-cbs-exact-map" },
             })
        {
            frameworkManager->Map()->ResetQueries();
            appManager->Map()->ResetQueries();

            auto uri = CreateMsResourceUri(c.first);
            wrl::ComPtr<mwar::IResourceCandidate> candidate;
            VERIFY_SUCCEEDED(provider->TryGetResourceCandidate(uri.get(), candidate));
            VERIFY_ARE_EQUAL(std::wstring(c.second), ReadCandidateString(candidate.Get()));
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), frameworkManager->Map()->QueriedKeys().size());
            VERIFY_ARE_EQUAL(static_cast<size_t>(0), appManager->Map()->QueriedKeys().size());
        }

        // 2. Other framework versions and unrelated named maps remain isolated from CBS framework PRI.
        for (const auto& c : std::vector<std::pair<const wchar_t*, const wchar_t*>>{
                 { otherVersionKey, L"from-app-other-version" },
                 { customMapKey, L"from-app-custom" },
             })
        {
            frameworkManager->Map()->ResetQueries();
            appManager->Map()->ResetQueries();

            auto uri = CreateMsResourceUri(c.first);
            wrl::ComPtr<mwar::IResourceCandidate> candidate;
            VERIFY_SUCCEEDED(provider->TryGetResourceCandidate(uri.get(), candidate));
            VERIFY_ARE_EQUAL(std::wstring(c.second), ReadCandidateString(candidate.Get()));
            VERIFY_ARE_EQUAL(static_cast<size_t>(0), frameworkManager->Map()->QueriedKeys().size());
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), appManager->Map()->QueriedKeys().size());
        }

        // 3. GetPropertyBag resolves non-CBS named map on CBS package while isolating other versions.
        {
            frameworkManager->Map()->ResetQueries();
            appManager->Map()->ResetQueries();
            auto uri = CreateMsResourceUri(L"ms-resource://Microsoft.WindowsAppRuntime.2/Microsoft.UI.Xaml/Resources/CoreUid");
            PropertyBag bag;
            VERIFY_SUCCEEDED(provider->GetPropertyBag(uri.get(), bag));
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), bag.size());
            VERIFY_ARE_EQUAL(std::wstring(L"cbs-non-cbs-uid"), std::wstring(bag[0].second.GetBuffer()));
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), frameworkManager->Map()->QueriedSubtrees().size());
            VERIFY_ARE_EQUAL(static_cast<size_t>(0), appManager->Map()->QueriedSubtrees().size());
        }
        {
            frameworkManager->Map()->ResetQueries();
            appManager->Map()->ResetQueries();
            auto uri = CreateMsResourceUri(L"ms-resource://Microsoft.WindowsAppRuntime.1.8/Microsoft.UI.Xaml/Resources/CoreUid");
            PropertyBag bag;
            VERIFY_SUCCEEDED(provider->GetPropertyBag(uri.get(), bag));
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), bag.size());
            VERIFY_ARE_EQUAL(std::wstring(L"app-other-version-uid"), std::wstring(bag[0].second.GetBuffer()));
            VERIFY_ARE_EQUAL(static_cast<size_t>(0), frameworkManager->Map()->QueriedSubtrees().size());
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), appManager->Map()->QueriedSubtrees().size());
        }

        // 4. Versionless CBS package name ("Microsoft.WindowsAppRuntime.CBS") resolves versioned non-CBS map
        // while keeping other CBS versions and unrelated maps isolated.
        VERIFY_SUCCEEDED(xstring_ptr::CloneBuffer(L"Microsoft.WindowsAppRuntime.CBS", &provider->m_frameworkPackageResourceMapName));
        {
            frameworkManager->Map()->ResetQueries();
            appManager->Map()->ResetQueries();
            auto uri = CreateMsResourceUri(nonCbsThemeKey);
            wrl::ComPtr<mwar::IResourceCandidate> candidate;
            VERIFY_SUCCEEDED(provider->TryGetResourceCandidate(uri.get(), candidate));
            VERIFY_ARE_EQUAL(std::wstring(L"from-cbs-non-cbs-map"), ReadCandidateString(candidate.Get()));
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), frameworkManager->Map()->QueriedKeys().size());
            VERIFY_ARE_EQUAL(static_cast<size_t>(0), appManager->Map()->QueriedKeys().size());
        }
        {
            frameworkManager->Map()->ResetQueries();
            appManager->Map()->ResetQueries();
            auto uri = CreateMsResourceUri(exactCbsThemeKey);
            wrl::ComPtr<mwar::IResourceCandidate> candidate;
            VERIFY_SUCCEEDED(provider->TryGetResourceCandidate(uri.get(), candidate));
            VERIFY_IS_NULL(candidate.Get());
            VERIFY_ARE_EQUAL(static_cast<size_t>(0), frameworkManager->Map()->QueriedKeys().size());
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), appManager->Map()->QueriedKeys().size());
        }
        {
            frameworkManager->Map()->ResetQueries();
            appManager->Map()->ResetQueries();
            auto uri = CreateMsResourceUri(customMapKey);
            wrl::ComPtr<mwar::IResourceCandidate> candidate;
            VERIFY_SUCCEEDED(provider->TryGetResourceCandidate(uri.get(), candidate));
            VERIFY_ARE_EQUAL(std::wstring(L"from-app-custom"), ReadCandidateString(candidate.Get()));
            VERIFY_ARE_EQUAL(static_cast<size_t>(0), frameworkManager->Map()->QueriedKeys().size());
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), appManager->Map()->QueriedKeys().size());
        }
    }

} } } } }
