// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "PlatformServicesCoverageIntegrationTests.h"
#include "../GraphicsCoverageTestHelpers.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <RuntimeEnabledFeaturesEnum.h>
#include <memory>
#include <string>
#include <vector>

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Media::Imaging;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

namespace
{
    constexpr uint32_t c_opaqueRed = 0xFFFF0000;

    // Clears every runtime feature override when it goes out of scope, also when a verification threw.
    struct FeatureOverridesCleanup
    {
        ~FeatureOverridesCleanup()
        {
            try
            {
                TestServices::Utilities->ClearAllRuntimeEnabledFeatureOverrides();
            }
            catch (...)
            {
            }
        }
    };

    // Sets or reads an override through the same entry point and returns whether the feature was enabled before the call.
    bool SetFeatureOverride(RuntimeFeatureBehavior::RuntimeEnabledFeature feature, bool enabled)
    {
        bool wasPreviouslyEnabled = false;
        TestServices::Utilities->SetRuntimeEnabledFeatureOverride(static_cast<int>(feature), enabled, &wasPreviouslyEnabled);
        return wasPreviouslyEnabled;
    }

    // What the first visual child of a FontIcon is.
    struct IconChild
    {
        unsigned int childCount = 0;
        bool firstChildIsGrid = false;
        std::wstring firstChildType;
    };

    // Adds a FontIcon to the host, lets layout build it, and describes its first visual child.
    IconChild AddFontIconAndDescribeItsChild(Panel^ host)
    {
        const auto& wh = TestServices::WindowHelper;
        FontIcon^ icon = nullptr;
        RunOnUIThread([&]()
        {
            icon = ref new FontIcon();
            icon->Glyph = L"\uE700";
            host->Children->Append(icon);
        });
        wh->WaitForIdle();

        IconChild result;
        RunOnUIThread([&]()
        {
            result.childCount = static_cast<unsigned int>(VisualTreeHelper::GetChildrenCount(icon));
            if (result.childCount > 0)
            {
                auto child = VisualTreeHelper::GetChild(icon, 0);
                result.firstChildIsGrid = dynamic_cast<Grid^>(child) != nullptr;
                result.firstChildType = child->GetType()->FullName->Data();
            }
            icon = nullptr;
        });
        LOG_OUTPUT(L"FontIcon: %u visual child(ren), first is %s", result.childCount, result.firstChildType.c_str());
        return result;
    }
}

bool PlatformServicesCoverageIntegrationTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool PlatformServicesCoverageIntegrationTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool PlatformServicesCoverageIntegrationTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void PlatformServicesCoverageIntegrationTests::ClearingAllFeatureOverridesRestoresEveryDefault()
{
    TestCleanupWrapper cleanup;
    using Feature = RuntimeFeatureBehavior::RuntimeEnabledFeature;

    // Overrides are process-wide: clear them whatever happens below.
    FeatureOverridesCleanup clearOverrides;

    // Start from the defaults: the test setup overrides ForcePerfOptIn.
    TestServices::Utilities->ClearAllRuntimeEnabledFeatureOverrides();

    // The defaults of the two test features are off and on. The default of the last feature defined, ForcePerfOptIn, is
    // measured, and its opposite is what gets overridden.
    VERIFY_IS_FALSE(SetFeatureOverride(Feature::TestDisabledByDefaultFeature, true), L"Disabled by default");
    VERIFY_IS_TRUE(SetFeatureOverride(Feature::TestEnabledByDefaultFeature, false), L"Enabled by default");
    const bool perfOptInDefault = SetFeatureOverride(Feature::ForcePerfOptIn, true);
    SetFeatureOverride(Feature::ForcePerfOptIn, !perfOptInDefault);

    LOG_OUTPUT(L"All three overrides are in effect.");
    VERIFY_IS_TRUE(SetFeatureOverride(Feature::TestDisabledByDefaultFeature, true), L"Override to enabled is reported as the current value");
    VERIFY_IS_FALSE(SetFeatureOverride(Feature::TestEnabledByDefaultFeature, false), L"Override to disabled is reported as the current value");
    VERIFY_ARE_EQUAL(!perfOptInDefault, SetFeatureOverride(Feature::ForcePerfOptIn, !perfOptInDefault), L"The override of the last feature is reported as the current value");

    LOG_OUTPUT(L"Clearing all overrides brings every feature back to its default.");
    TestServices::Utilities->ClearAllRuntimeEnabledFeatureOverrides();
    VERIFY_IS_FALSE(SetFeatureOverride(Feature::TestDisabledByDefaultFeature, false), L"The disabled-by-default feature reports its default again");
    VERIFY_IS_TRUE(SetFeatureOverride(Feature::TestEnabledByDefaultFeature, true), L"The enabled-by-default feature reports its default again");
    VERIFY_ARE_EQUAL(perfOptInDefault, SetFeatureOverride(Feature::ForcePerfOptIn, perfOptInDefault), L"The last feature reports its default again");

    LOG_OUTPUT(L"New overrides can be set after clearing, and clearing again removes them.");
    VERIFY_IS_FALSE(SetFeatureOverride(Feature::TestDisabledByDefaultFeature, true));
    VERIFY_IS_TRUE(SetFeatureOverride(Feature::TestDisabledByDefaultFeature, true));
    TestServices::Utilities->ClearAllRuntimeEnabledFeatureOverrides();
    TestServices::Utilities->ClearAllRuntimeEnabledFeatureOverrides();
    VERIFY_IS_FALSE(SetFeatureOverride(Feature::TestDisabledByDefaultFeature, false));
}

void PlatformServicesCoverageIntegrationTests::ClearingFeatureOverridesRestoresTheDefaultPerfOptInBehavior()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;
    using Feature = RuntimeFeatureBehavior::RuntimeEnabledFeature;
    wh->SetWindowSizeOverride(wf::Size(400, 300));

    FeatureOverridesCleanup clearOverrides;
    TestServices::Utilities->ClearAllRuntimeEnabledFeatureOverrides();

    // The default of the perf opt-in feature is measured; the test then overrides it to the opposite.
    const bool perfOptInDefault = SetFeatureOverride(Feature::ForcePerfOptIn, true);
    TestServices::Utilities->ClearAllRuntimeEnabledFeatureOverrides();

    StackPanel^ host = nullptr;
    RunOnUIThread([&]()
    {
        host = ref new StackPanel();
        wh->WindowContent = host;
    });
    wh->WaitForIdle();

    // With the feature in its default state: the icon has no wrapper Grid exactly when the feature is on.
    const IconChild byDefault = AddFontIconAndDescribeItsChild(host);

    // An override to the opposite state flips that; the feature value is read while the override is in effect.
    SetFeatureOverride(Feature::ForcePerfOptIn, !perfOptInDefault);
    const IconChild overridden = AddFontIconAndDescribeItsChild(host);

    // Clearing the overrides restores the default state, also after the feature value was read while overridden.
    TestServices::Utilities->ClearAllRuntimeEnabledFeatureOverrides();
    const IconChild cleared = AddFontIconAndDescribeItsChild(host);

    RunOnUIThread([&]()
    {
        host->Children->Clear();
        host = nullptr;
        wh->WindowContent = nullptr;
    });
    wh->WaitForIdle();

    VERIFY_IS_TRUE(byDefault.childCount > 0, L"The icon has a visual child");
    VERIFY_ARE_EQUAL(!perfOptInDefault, byDefault.firstChildIsGrid, L"By default the icon has the wrapper Grid exactly when perf opt-in is off");
    VERIFY_IS_TRUE(overridden.childCount > 0, L"The icon has a visual child");
    VERIFY_ARE_EQUAL(perfOptInDefault, overridden.firstChildIsGrid, L"With the opposite override the icon is built the other way");
    VERIFY_IS_TRUE(cleared.childCount > 0, L"The icon has a visual child");
    VERIFY_ARE_EQUAL(!perfOptInDefault, cleared.firstChildIsGrid, L"After clearing the overrides the icon is built the default way again");
}

void PlatformServicesCoverageIntegrationTests::DecodedImageKeepsItsPixelsAcrossSuspendAndResume()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;
    wh->SetWindowSizeOverride(wf::Size(400, 300));

    const int c_size = 64;

    // An uncompressed 32 bit BMP file in memory whose pixels are all opaque red.
    std::vector<uint8_t> bytes;
    const auto put = [&bytes](uint32_t value, int byteCount)
    {
        for (int i = 0; i < byteCount; ++i)
        {
            bytes.push_back(static_cast<uint8_t>((value >> (8 * i)) & 0xFF));
        }
    };
    const uint32_t imageBytes = c_size * c_size * 4;
    bytes.push_back('B');
    bytes.push_back('M');
    put(54 + imageBytes, 4);
    put(0, 4);
    put(54, 4);
    put(40, 4);
    put(c_size, 4);
    put(c_size, 4);
    put(1, 2);
    put(32, 2);
    put(0, 4);
    put(imageBytes, 4);
    put(2835, 4);
    put(2835, 4);
    put(0, 4);
    put(0, 4);
    for (int i = 0; i < c_size * c_size; ++i)
    {
        put(0xFFFF0000, 4);
    }

    auto stream = ref new ::Windows::Storage::Streams::InMemoryRandomAccessStream();
    auto writer = ref new ::Windows::Storage::Streams::DataWriter(stream);
    writer->WriteBytes(Platform::ArrayReference<uint8_t>(bytes.data(), static_cast<unsigned int>(bytes.size())));
    auto storeCompleted = std::make_shared<Event>();
    writer->StoreAsync()->Completed = ref new ::Windows::Foundation::AsyncOperationCompletedHandler<unsigned int>(
        [storeCompleted](::Windows::Foundation::IAsyncOperation<unsigned int>^, ::Windows::Foundation::AsyncStatus)
    {
        storeCompleted->Set();
    });
    VERIFY_IS_TRUE(storeCompleted->WaitForNoThrow(std::chrono::seconds(30)), L"The BMP bytes are written to the stream");
    writer->DetachStream();
    stream->Seek(0);

    auto state = std::make_shared<ImageLoadState>();
    BitmapImage^ bitmap = nullptr;
    RunOnUIThread([&]()
    {
        bitmap = CreateObservedBitmapImage(state);
        bitmap->SetSourceAsync(stream);
    });
    VERIFY_IS_TRUE(WaitForImageOpened(state), L"The BMP decodes");

    // The decoded image is not in the tree while the app is suspended with resource offering and resumed.
    wh->TriggerSuspend(true /* isTriggeredByResourceTimer */, true /* allowOfferResources */);
    wh->TriggerResume();
    wh->WaitForIdle();

    Grid^ root = nullptr;
    int pixelWidth = 0;
    int pixelHeight = 0;
    RunOnUIThread([&]()
    {
        pixelWidth = bitmap->PixelWidth;
        pixelHeight = bitmap->PixelHeight;

        root = ref new Grid();
        root->Width = c_size;
        root->Height = c_size;
        root->HorizontalAlignment = HorizontalAlignment::Left;
        root->VerticalAlignment = VerticalAlignment::Top;
        auto image = ref new Microsoft::UI::Xaml::Controls::Image();
        image->Width = c_size;
        image->Height = c_size;
        image->Stretch = Stretch::Fill;
        image->Source = bitmap;
        root->Children->Append(image);
        wh->WindowContent = root;
    });
    wh->WaitForIdle();
    VERIFY_ARE_EQUAL(c_size, pixelWidth);
    VERIFY_ARE_EQUAL(c_size, pixelHeight);

    auto pixels = CaptureElementWhen(root, c_size, 32, 32, [](uint32_t color) { return IsNearColor(color, c_opaqueRed); });
    pixels->VerifyColor(32, 32, c_opaqueRed);
    pixels->VerifyColor(2, 2, c_opaqueRed);
    pixels->VerifyColor(61, 61, c_opaqueRed);

    RunOnUIThread([&]()
    {
        root->Children->Clear();
        root = nullptr;
        bitmap = nullptr;
        wh->WindowContent = nullptr;
    });
    wh->WaitForIdle();
}

} } } } } }
