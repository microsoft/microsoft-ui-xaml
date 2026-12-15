// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft::UI::Xaml::Tests::Foundation::Hosting {

ref class XamlIslandTests_ApplicationWithMuxc sealed
    : public Microsoft::UI::Xaml::Application
    , public IXamlMetadataProvider
{
public:
    XamlIslandTests_ApplicationWithMuxc()
    {
        LOG_OUTPUT(L"    > [XamlIslandTests_ApplicationWithMuxc] Set MUXC MetadataProvider");
        m_metadataProvider = ref new Microsoft::UI::Xaml::XamlTypeInfo::XamlControlsXamlMetaDataProvider();

        s_didDestructorRun = false;
    }

    virtual ~XamlIslandTests_ApplicationWithMuxc()
    {
        LOG_OUTPUT(L"    > [XamlIslandTests_ApplicationWithMuxc] Destructor");
        s_didDestructorRun = true;
    }

    void OnLaunched(Microsoft::UI::Xaml::LaunchActivatedEventArgs^) override
    {
        LOG_OUTPUT(L"    > [XamlIslandTests_ApplicationWithMuxc] Load MUXC Resources");
        this->Resources->MergedDictionaries->Append(ref new Microsoft::UI::Xaml::Controls::XamlControlsResources());
    }

    // IXamlMetadataProvider
    virtual IXamlType^ GetXamlType(::Windows::UI::Xaml::Interop::TypeName type) /*override*/
    {
        return m_metadataProvider->GetXamlType(type);
    }

    virtual IXamlType^ GetXamlType(Platform::String^ fullName) /*override*/
    {
        return m_metadataProvider->GetXamlType(fullName);
    }

    virtual ::Platform::Array<XmlnsDefinition>^ GetXmlnsDefinitions() /*override*/
    {
        return m_metadataProvider->GetXmlnsDefinitions();
    }

    // Only for isolated tests that simulate DLL detach via PerformProcessWideLeakDetection.
    void CleanupForLeakDetection()
    {
        m_metadataProvider = nullptr;
        if (HMODULE hModuleMuxc = GetModuleHandle(L"Microsoft.UI.Xaml.Controls.dll"))
        {
            typedef void(__stdcall* PfnDeinitializeMUXC)();
            if (auto pfnDeinitializeMUXC = reinterpret_cast<PfnDeinitializeMUXC>(GetProcAddress(hModuleMuxc, "DeinitializeMUXC")))
            {
                LOG_OUTPUT(L"  > Call DeinitializeMUXC.");
                pfnDeinitializeMUXC();
            }
        }
    }

    static bool DidDestructorRun()
    {
        return s_didDestructorRun;
    }

private:
    IXamlMetadataProvider^ m_metadataProvider;

    inline static bool s_didDestructorRun {false};
};

inline Microsoft::WRL::ComPtr<IInspectable>& SharedXamlIslandTestApplicationStorage()
{
    static Microsoft::WRL::ComPtr<IInspectable> application;
    return application;
}

inline XamlIslandTests_ApplicationWithMuxc^ EnsureXamlIslandTestApplication()
{
    auto& application = SharedXamlIslandTestApplicationStorage();
    if (!application)
    {
        LOG_OUTPUT(L"> Creating shared Application object...");
        auto instance = ref new XamlIslandTests_ApplicationWithMuxc();
        CopyObjectTo(instance, application.ReleaseAndGetAddressOf());
        return instance;
    }

    LOG_OUTPUT(L"> Reusing shared Application object...");
    return safe_cast<XamlIslandTests_ApplicationWithMuxc^>(ToObject(application.Get()));
}

inline void ReleaseSharedXamlIslandTestApplication()
{
    SharedXamlIslandTestApplicationStorage().Reset();
}

inline void VerifyCurrentXamlIslandTestApplication(XamlIslandTests_ApplicationWithMuxc^ application)
{
    auto currentApplication = Microsoft::UI::Xaml::Application::Current;
    VERIFY_IS_NOT_NULL(currentApplication);
    auto expectedIdentity = CastHatTo<IUnknown>(application);
    auto currentIdentity = CastHatTo<IUnknown>(currentApplication);
    VERIFY_ARE_EQUAL(expectedIdentity.Get(), currentIdentity.Get());
}

} // namespace Microsoft::UI::Xaml::Tests::Foundation::Hosting
