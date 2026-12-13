// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"

#include "SetterTargetAndPropertyNameDiagnosticsTests.h"
#include <CustomUserControl.h>
#include "CustomTypes.XamlTypeInfo.g.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <CustomMetadataRegistrar.h>
#include <cmath>

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace shared_types = ::Tests::Tools::Shared;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Tools {
    namespace XamlDiagnostics {

        namespace
        {
            // NaN means "not set" (Auto) for FrameworkElement Width/Height.
            void VerifyDimension(const wchar_t* what, double expected, double actual)
            {
                LOG_OUTPUT(L"  %s: expected %f, actual %f", what, expected, actual);
                if (std::isnan(expected))
                {
                    VERIFY_IS_TRUE(std::isnan(actual));
                }
                else
                {
                    VERIFY_ARE_EQUAL(expected, actual);
                }
            }

            void VerifySize(const wchar_t* name, xaml_controls::TextBlock^ element, double expectedHeight, double expectedWidth)
            {
                LOG_OUTPUT(L"%s:", name);
                VerifyDimension(L"Height", expectedHeight, element->Height);
                VerifyDimension(L"Width", expectedWidth, element->Width);
            }
        }

        bool SetterTargetAndPropertyNameDiagnosticsTests::ClassSetup()
        {
            CommonTestSetupHelper::CommonTestClassSetup();
            return true;
        }

        bool SetterTargetAndPropertyNameDiagnosticsTests::ClassCleanup()
        {
            return true;
        }

        bool SetterTargetAndPropertyNameDiagnosticsTests::TestSetup()
        {
            TestServices::WindowHelper->InitializeXaml(ref new MetadataProvider(), ref new CustomMetadataRegistrar<shared_types::CustomUserControl>());
            return EnsureTapLoaded();
        }

        bool SetterTargetAndPropertyNameDiagnosticsTests::TestCleanup()
        {
            TestServices::WindowHelper->ShutdownXaml();
            TestServices::WindowHelper->VerifyTestCleanup();
            return true;
        }
        void SetterTargetAndPropertyNameDiagnosticsTests::GetPropertyIndexRejectsMalformedPropertyNames()
        {
            TestCleanupWrapper cleanup;

            auto xamlText = ref new Platform::String(
                L"<Grid x:Name='root' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <Button x:Name='button' Content='Button' Background='Red' />"
                L"</Grid>");
            wrl::ComPtr<VisualTreeServiceCallback> callback;
            auto adviseCleanup = m_connectionHelper->Advise(xamlText, callback);
            auto button = callback->GetElementByName(L"button");

            const std::wstring validName(L"Microsoft.UI.Xaml.Controls.Control.Background");
            unsigned int backgroundIndex = 0;
            HRESULT hr = m_tap->GetPropertyIndex(button.Handle, validName, &backgroundIndex);
            LOG_OUTPUT(L"GetPropertyIndex('%s') -> 0x%08X, index %u", validName.c_str(), hr, backgroundIndex);
            VERIFY_SUCCEEDED(hr);

            // The index of a valid name is usable: it reads the Button's Background.
            InstanceHandle backgroundHandle = 0;
            VERIFY_SUCCEEDED(m_tap->GetProperty(button.Handle, backgroundIndex, &backgroundHandle));
            VERIFY_IS_GREATER_THAN(backgroundHandle, static_cast<InstanceHandle>(0));
            auto background = ih_cast<SolidColorBrush>(backgroundHandle);
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(Microsoft::UI::Colors::Red, background->Color);
                background = nullptr;
            });

            const wchar_t* const malformedNames[] =
            {
                L"Background",                                          // no owner type
                L"NoDotName",                                           // no owner type
                L"",                                                    // empty
                L"Contoso.NoSuch.Type.Background",                      // unknown owner type
                L"Microsoft.UI.Xaml.Controls.Control.",                 // missing property name
                L"Microsoft.UI.Xaml.Controls.Control.NoSuchProperty",   // unknown property
            };
            for (const auto name : malformedNames)
            {
                unsigned int index = 0;
                hr = m_tap->GetPropertyIndex(button.Handle, name, &index);
                LOG_OUTPUT(L"GetPropertyIndex('%s') -> 0x%08X, index %u", name, hr, index);
                VERIFY_ARE_EQUAL(E_INVALIDARG, hr, L"A malformed or unknown property name is an invalid argument.");
            }

            // The failures leave the lookup working.
            unsigned int indexAfterFailures = 0;
            VERIFY_SUCCEEDED(m_tap->GetPropertyIndex(button.Handle, validName, &indexAfterFailures));
            VERIFY_ARE_EQUAL(backgroundIndex, indexAfterFailures);

            // Creating a DependencyProperty instance by name applies the same name rules.
            for (const auto name : { L"NoDotName", L"Contoso.NoSuch.Type.Background", L"Microsoft.UI.Xaml.FrameworkElement.NoSuchProperty" })
            {
                HRESULT createHr = S_OK;
                InstanceHandle handle = 0;
                try
                {
                    handle = m_tap->CreateInstance(std::wstring(L"Microsoft.UI.Xaml.DependencyProperty"), std::wstring(name), GetCurrentDispatcher());
                }
                catch (const WEX::Common::Exception& ex)
                {
                    createHr = ex.ErrorCode();
                }
                LOG_OUTPUT(L"CreateInstance(DependencyProperty, '%s') -> 0x%08X, handle %I64u", name, createHr, handle);
                if (handle != 0)
                {
                    m_tap->UnregisterInstance(handle);
                }
                VERIFY_ARE_EQUAL(E_INVALIDARG, createHr, L"A malformed or unknown property name is an invalid argument.");
                VERIFY_ARE_EQUAL(static_cast<InstanceHandle>(0), handle);
            }

            auto widthProperty = CreateTemporaryInstance(L"Microsoft.UI.Xaml.DependencyProperty", L"Microsoft.UI.Xaml.FrameworkElement.Width");
            VERIFY_IS_GREATER_THAN(widthProperty.Handle, static_cast<InstanceHandle>(0));
            auto createdProperty = ih_cast<DependencyProperty>(widthProperty.Handle);
            RunOnUIThread([&]()
            {
                wrl::ComPtr<IUnknown> createdIdentity;
                wrl::ComPtr<IUnknown> expectedIdentity;
                DependencyProperty^ expectedProperty = FrameworkElement::WidthProperty;
                VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(createdProperty)->QueryInterface(IID_PPV_ARGS(&createdIdentity)));
                VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(expectedProperty)->QueryInterface(IID_PPV_ARGS(&expectedIdentity)));
                VERIFY_IS_TRUE(expectedIdentity.Get() == createdIdentity.Get(), L"A valid full name creates the FrameworkElement.Width property.");
                createdProperty = nullptr;
            });
        }

        void SetterTargetAndPropertyNameDiagnosticsTests::ChangingStyleSetterTargetMovesTheStyledValue()
        {
            TestCleanupWrapper cleanup;

            auto xamlText = ref new Platform::String(
                L"<Grid x:Name='root' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <Grid.Resources>"
                L"    <Style x:Key='S1' TargetType='TextBlock'>"
                L"      <Setter Property='Text' Value='styled' />"
                L"    </Style>"
                L"  </Grid.Resources>"
                L"  <StackPanel>"
                L"    <TextBlock x:Name='text' Style='{StaticResource S1}' />"
                L"    <TextBlock x:Name='text2' Style='{StaticResource S1}' />"
                L"    <TextBlock x:Name='unstyled' Text='plain' />"
                L"  </StackPanel>"
                L"</Grid>");
            wrl::ComPtr<VisualTreeServiceCallback> callback;
            auto adviseCleanup = m_connectionHelper->Advise(xamlText, callback);
            auto root = callback->GetElementByName(L"root");
            auto text = ih_cast<xaml_controls::TextBlock>(callback->GetElementByName(L"text").Handle);
            auto text2 = ih_cast<xaml_controls::TextBlock>(callback->GetElementByName(L"text2").Handle);
            auto unstyled = ih_cast<xaml_controls::TextBlock>(callback->GetElementByName(L"unstyled").Handle);
            const double notSet = std::nan("");

            auto verifyAll = [&](const wchar_t* step, double expectedHeight, double expectedWidth)
            {
                LOG_OUTPUT(L"Step: %s", step);
                RunOnUIThread([&]()
                {
                    VerifySize(L"text", text, expectedHeight, expectedWidth);
                    VerifySize(L"text2", text2, expectedHeight, expectedWidth);
                    VerifySize(L"unstyled", unstyled, notSet, notSet);
                    VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"styled", text->Text), L"The Style's other setter stays applied.");
                    VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"styled", text2->Text));
                });
            };

            verifyAll(L"initial", notSet, notSet);

            // A setter that only has a Value targets no property yet.
            auto style = GetItemFromElementResources(root, L"S1");
            auto value = CreateInstance(L"Windows.Foundation.Double", L"20");
            auto setter = CreateSetterWithValueOnly(value);
            AddSetterToStyle(style, setter);
            verifyAll(L"value-only setter added", notSet, notSet);

            TargetPropertyPath^ heightPath = nullptr;
            TargetPropertyPath^ widthPath = nullptr;
            RunOnUIThread([&]()
            {
                heightPath = ref new TargetPropertyPath(FrameworkElement::HeightProperty);
                widthPath = ref new TargetPropertyPath(FrameworkElement::WidthProperty);
            });
            InstanceHandle heightPathHandle = 0;
            InstanceHandle widthPathHandle = 0;
            VERIFY_SUCCEEDED(m_tap->GetHandleFromIInspectable(reinterpret_cast<IInspectable*>(heightPath), &heightPathHandle));
            VERIFY_SUCCEEDED(m_tap->GetHandleFromIInspectable(reinterpret_cast<IInspectable*>(widthPath), &widthPathHandle));

            SetProperty(setter, heightPathHandle, L"Microsoft.UI.Xaml.Setter.Target");
            TestServices::WindowHelper->WaitForIdle();
            verifyAll(L"setter targets Height", 20.0, notSet);

            SetProperty(setter, widthPathHandle, L"Microsoft.UI.Xaml.Setter.Target");
            TestServices::WindowHelper->WaitForIdle();
            verifyAll(L"setter retargeted to Width", notSet, 20.0);

            RunOnUIThread([&]()
            {
                heightPath = nullptr;
                widthPath = nullptr;
                text = nullptr;
                text2 = nullptr;
                unstyled = nullptr;
            });
        }
    }
} } } } }