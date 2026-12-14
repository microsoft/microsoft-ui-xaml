// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"

#include "ResourceDictionaryDiagnosticsTests.h"
#include <CustomUserControl.h>
#include "CustomTypes.XamlTypeInfo.g.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <CustomMetadataRegistrar.h>

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace shared_types = ::Tests::Tools::Shared;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Tools {
    namespace XamlDiagnostics {

        namespace
        {
            // A deployed ResourceDictionary file that defines DiagnosticsSourceBrush as #FF0000FF.
            const wchar_t c_sourceDictionaryUri[] = L"ms-appx:///resources/native/framework/ResourceDictionary/DiagnosticsSourceDictionary.xaml";
            const wchar_t c_sourceBrushKey[] = L"DiagnosticsSourceBrush";

            ::Windows::UI::Color MakeColor(unsigned char a, unsigned char r, unsigned char g, unsigned char b)
            {
                ::Windows::UI::Color color;
                color.A = a;
                color.R = r;
                color.G = g;
                color.B = b;
                return color;
            }

            void VerifyBrushColor(const wchar_t* what, Platform::Object^ value, ::Windows::UI::Color expected)
            {
                auto brush = dynamic_cast<SolidColorBrush^>(value);
                VERIFY_IS_NOT_NULL(brush, what);
                LOG_OUTPUT(L"%s: A=%u R=%u G=%u B=%u", what, brush->Color.A, brush->Color.R, brush->Color.G, brush->Color.B);
                VERIFY_ARE_EQUAL(expected, brush->Color, what);
            }
        }

        bool ResourceDictionaryDiagnosticsTests::ClassSetup()
        {
            CommonTestSetupHelper::CommonTestClassSetup();
            return true;
        }

        bool ResourceDictionaryDiagnosticsTests::TestSetup()
        {
            TestServices::WindowHelper->InitializeXaml(ref new MetadataProvider(), ref new CustomMetadataRegistrar<shared_types::CustomUserControl>());
            return EnsureTapLoaded();
        }

        bool ResourceDictionaryDiagnosticsTests::TestCleanup()
        {
            TestServices::WindowHelper->ShutdownXaml();
            TestServices::WindowHelper->VerifyTestCleanup();
            return true;
        }

        void ResourceDictionaryDiagnosticsTests::MergedDictionarySourceSetThroughDiagnosticsLoadsResources()
        {
            TestCleanupWrapper cleanup;

            auto xamlText = ref new Platform::String(
                L"<Grid x:Name='root' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <Grid.Resources>"
                // With a sibling item the nested dictionary is a keyed resource, not the Resources value itself.
                L"    <x:String x:Key='rootItem'>r</x:String>"
                L"    <ResourceDictionary x:Key='nested'><x:String x:Key='nestedItem'>n</x:String></ResourceDictionary>"
                L"  </Grid.Resources>"
                L"  <Border x:Name='border' Width='10' Height='10'>"
                L"    <Border.Resources><x:String x:Key='borderItem'>b</x:String></Border.Resources>"
                L"  </Border>"
                L"</Grid>");
            wrl::ComPtr<VisualTreeServiceCallback> callback;
            auto adviseCleanup = m_connectionHelper->Advise(xamlText, callback);
            auto root = callback->GetElementByName(L"root");
            auto border = callback->GetElementByName(L"border");

            // Keyed resources are created on first use: look the nested dictionary up once so that it exists.
            auto rootElement = ih_cast<xaml_controls::Grid>(root.Handle);
            RunOnUIThread([&]()
            {
                auto releaseRoot = wil::scope_exit([&]() { rootElement = nullptr; });
                VERIFY_IS_NOT_NULL(dynamic_cast<ResourceDictionary^>(rootElement->Resources->Lookup(ref new Platform::String(L"nested"))));
            });
            ::Windows::Foundation::Uri^ uri = nullptr;
            RunOnUIThread([&]()
            {
                uri = ref new ::Windows::Foundation::Uri(ref new Platform::String(c_sourceDictionaryUri));
            });
            auto releaseUri = wil::scope_exit([&]()
            {
                try
                {
                    RunOnUIThread([&]() { uri = nullptr; });
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Failed to release the Uri on the UI thread.");
                }
            });
            const auto uriHandle = GetInstanceHandle(uri);
            const auto expectedColor = MakeColor(0xFF, 0x00, 0x00, 0xFF);

            struct Case
            {
                const wchar_t* name;
                InstanceHandle owner;   // the dictionary whose MergedDictionaries gets the new dictionary
            };
            const Case cases[] =
            {
                { L"merged into the Border's Resources", GetProperty(border.Handle, L"Microsoft.UI.Xaml.FrameworkElement.Resources") },
                { L"merged into a keyed ResourceDictionary resource", GetItemFromElementResources(root, L"nested") },
            };

            for (const auto& testCase : cases)
            {
                LOG_OUTPUT(L"Case: %s", testCase.name);
                VERIFY_IS_GREATER_THAN(testCase.owner, static_cast<InstanceHandle>(0));

                // Visual Studio adds the empty dictionary first and sets Source afterwards.
                auto newDictionary = CreateInstance(L"Microsoft.UI.Xaml.ResourceDictionary");
                InsertIntoCollection(testCase.owner, L"Microsoft.UI.Xaml.ResourceDictionary.MergedDictionaries", newDictionary, 0);
                SetProperty(newDictionary, uriHandle, L"Microsoft.UI.Xaml.ResourceDictionary.Source");
                TestServices::WindowHelper->WaitForIdle();

                auto loaded = ih_cast<ResourceDictionary>(newDictionary);
                auto owner = ih_cast<ResourceDictionary>(testCase.owner);
                RunOnUIThread([&]()
                {
                    auto release = wil::scope_exit([&]()
                    {
                        loaded = nullptr;
                        owner = nullptr;
                    });

                    auto key = ref new Platform::String(c_sourceBrushKey);
                    VERIFY_ARE_EQUAL(1u, loaded->Size, L"The Source's single resource is loaded into the merged dictionary.");
                    VERIFY_IS_TRUE(loaded->HasKey(key));
                    VerifyBrushColor(L"Merged dictionary resource", loaded->Lookup(key), expectedColor);
                    VERIFY_ARE_EQUAL(1u, owner->MergedDictionaries->Size);
                    VERIFY_IS_TRUE(owner->HasKey(key), L"The containing dictionary finds the resource through its merged dictionary.");
                    VerifyBrushColor(L"Lookup through the containing dictionary", owner->Lookup(key), expectedColor);
                });
            }
        }

        void ResourceDictionaryDiagnosticsTests::ResolveResourceUpdatesPartOfKeyedControlTemplate()
        {
            TestCleanupWrapper cleanup;

            auto xamlText = ref new Platform::String(
                L"<Grid x:Name='root' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <Grid.Resources>"
                L"    <SolidColorBrush x:Key='OriginalBrush' Color='Red' />"
                L"    <SolidColorBrush x:Key='OtherBrush' Color='Lime' />"
                L"    <ControlTemplate x:Key='template' TargetType='Button'>"
                L"      <Border Width='10' Height='10' Background='{StaticResource OriginalBrush}' />"
                L"    </ControlTemplate>"
                L"  </Grid.Resources>"
                L"  <Button x:Name='button' Template='{StaticResource template}' />"
                L"</Grid>");
            wrl::ComPtr<VisualTreeServiceCallback> callback;
            auto adviseCleanup = m_connectionHelper->Advise(xamlText, callback);
            auto button = ih_cast<xaml_controls::Button>(callback->GetElementByName(L"button").Handle);

            xaml_controls::Border^ part = nullptr;
            auto releaseElements = wil::scope_exit([&]()
            {
                try
                {
                    RunOnUIThread([&]()
                    {
                        part = nullptr;
                        button = nullptr;
                    });
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Failed to release the elements on the UI thread.");
                }
            });
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(1, VisualTreeHelper::GetChildrenCount(button), L"The keyed template has been applied.");
                part = dynamic_cast<xaml_controls::Border^>(VisualTreeHelper::GetChild(button, 0));
            });
            VERIFY_IS_NOT_NULL(part, L"The template root is the Border.");
            RunOnUIThread([&]()
            {
                VerifyBrushColor(L"Initial Background", part->Background, Microsoft::UI::Colors::Red);
            });

            const auto partHandle = GetInstanceHandle(part);
            ResolveResource(partHandle, L"OtherBrush", L"Microsoft.UI.Xaml.Controls.Border.Background", ResourceTypeStatic);
            RunOnUIThread([&]()
            {
                VerifyBrushColor(L"Background after resolving OtherBrush", part->Background, Microsoft::UI::Colors::Lime);
            });

            ResolveResource(partHandle, L"OriginalBrush", L"Microsoft.UI.Xaml.Controls.Border.Background", ResourceTypeStatic);
            RunOnUIThread([&]()
            {
                VerifyBrushColor(L"Background after resolving OriginalBrush again", part->Background, Microsoft::UI::Colors::Red);
            });
        }
    }
} } } } }
