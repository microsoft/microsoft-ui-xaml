// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "PlatformServicesCoverageIntegrationTests.h"
#include "../GraphicsCoverageTestHelpers.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <RuntimeEnabledFeaturesEnum.h>
#include <FocusTestHelper.h>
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

    // Builds a scene with a focused source button at (100, 0, 100 x 50) and two focusable candidates below and to the right
    // of it, neither in its horizontal shadow, and returns the Name of the element directional focus picks going Down:
    //   "nearer":  10 px below the source, 30 px to the side;
    //   "aligned": 50 px below the source, 5 px to the side.
    // The default primary axis distance weight (15) prefers "nearer"; a weight of 0 leaves only the sideways distance, which
    // prefers "aligned".
    std::wstring FindDownCandidateFromFocusedSource()
    {
        const auto& wh = TestServices::WindowHelper;
        wh->SetWindowSizeOverride(wf::Size(400, 300));

        Canvas^ root = nullptr;
        Button^ source = nullptr;
        RunOnUIThread([&]()
        {
            root = ref new Canvas();
            root->Width = 400;
            root->Height = 300;
            root->HorizontalAlignment = HorizontalAlignment::Left;
            root->VerticalAlignment = VerticalAlignment::Top;
            const auto addButton = [&root](Platform::String^ name, double left, double top, double width, double height)
            {
                auto button = ref new Button();
                button->Name = name;
                button->Width = width;
                button->Height = height;
                Canvas::SetLeft(button, left);
                Canvas::SetTop(button, top);
                root->Children->Append(button);
                return button;
            };
            source = addButton(L"source", 100, 0, 100, 50);
            addButton(L"aligned", 205, 100, 40, 40);
            addButton(L"nearer", 230, 60, 40, 40);
            wh->WindowContent = root;
        });
        wh->WaitForIdle();
        FocusTestHelper::EnsureFocus(source, FocusState::Keyboard);

        std::wstring found = L"(not run)";
        RunOnUIThread([&]()
        {
            try
            {
                auto options = ref new Microsoft::UI::Xaml::Input::FindNextElementOptions();
                options->SearchRoot = root;
                // The projection strategy is the one that ranks candidates with the focus manager's distance weights.
                options->XYFocusNavigationStrategyOverride = Microsoft::UI::Xaml::Input::XYFocusNavigationStrategyOverride::Projection;
                auto element = dynamic_cast<FrameworkElement^>(
                    Microsoft::UI::Xaml::Input::FocusManager::FindNextElement(Microsoft::UI::Xaml::Input::FocusNavigationDirection::Down, options));
                found = element != nullptr ? std::wstring(element->Name->Data()) : std::wstring(L"(none)");
            }
            catch (Platform::Exception^ e)
            {
                found = L"(error)";
                LOG_OUTPUT(L"FindNextElement failed with 0x%08X", static_cast<unsigned int>(e->HResult));
            }
            source = nullptr;
            root->Children->Clear();
            root = nullptr;
            wh->WindowContent = nullptr;
        });
        wh->WaitForIdle();
        return found;
    }

    // Recreates the Xaml core, which creates a new content root with its own focus manager.
    void RecreateContentRoot()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->InitializeXaml();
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

    // The defaults of the two test features are off and on. The default of the last feature defined (the one before
    // LastValue) is measured, and its opposite is what gets overridden.
    const auto lastFeature = static_cast<Feature>(static_cast<int>(Feature::LastValue) - 1);
    VERIFY_IS_FALSE(SetFeatureOverride(Feature::TestDisabledByDefaultFeature, true), L"Disabled by default");
    VERIFY_IS_TRUE(SetFeatureOverride(Feature::TestEnabledByDefaultFeature, false), L"Enabled by default");
    const bool lastFeatureDefault = SetFeatureOverride(lastFeature, true);
    SetFeatureOverride(lastFeature, !lastFeatureDefault);

    LOG_OUTPUT(L"All three overrides are in effect.");
    VERIFY_IS_TRUE(SetFeatureOverride(Feature::TestDisabledByDefaultFeature, true), L"Override to enabled is reported as the current value");
    VERIFY_IS_FALSE(SetFeatureOverride(Feature::TestEnabledByDefaultFeature, false), L"Override to disabled is reported as the current value");
    VERIFY_ARE_EQUAL(!lastFeatureDefault, SetFeatureOverride(lastFeature, !lastFeatureDefault), L"The override of the last feature is reported as the current value");

    LOG_OUTPUT(L"Clearing all overrides brings every feature back to its default.");
    TestServices::Utilities->ClearAllRuntimeEnabledFeatureOverrides();
    VERIFY_IS_FALSE(SetFeatureOverride(Feature::TestDisabledByDefaultFeature, false), L"The disabled-by-default feature reports its default again");
    VERIFY_IS_TRUE(SetFeatureOverride(Feature::TestEnabledByDefaultFeature, true), L"The enabled-by-default feature reports its default again");
    VERIFY_ARE_EQUAL(lastFeatureDefault, SetFeatureOverride(lastFeature, lastFeatureDefault), L"The last feature reports its default again");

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

void PlatformServicesCoverageIntegrationTests::AutoFocusDistanceOverrideRanksDirectionalCandidatesOfNewContentRoots()
{
    TestCleanupWrapper cleanup;
    using Feature = RuntimeFeatureBehavior::RuntimeEnabledFeature;

    // Overrides are process-wide: clear them whatever happens below.
    FeatureOverridesCleanup clearOverrides;
    TestServices::Utilities->ClearAllRuntimeEnabledFeatureOverrides();

    // The weight comes from the machine's Xaml feature configuration; the expectations below hold for an unconfigured weight.
    DWORD configuredWeight = 0;
    DWORD configuredWeightSize = sizeof(configuredWeight);
    if (::RegGetValueW(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\WinUI\\Xaml", L"AutoFocus_Distance", RRF_RT_REG_DWORD, nullptr,
        &configuredWeight, &configuredWeightSize) == ERROR_SUCCESS)
    {
        LOG_OUTPUT(L"This machine configures AutoFocus_Distance (%u); the test expects the unconfigured value.", static_cast<unsigned int>(configuredWeight));
        WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped);
        return;
    }

    const std::wstring byDefault = FindDownCandidateFromFocusedSource();

    // A focus manager applies the auto-focus distance weight when it is created while the overrides are on; the weight
    // then comes from the feature value (0 unless the machine configures it), which is read once and cached.
    SetFeatureOverride(Feature::EnableAutoFocusOverride, true);
    SetFeatureOverride(Feature::AutoFocus_Distance, true);
    RecreateContentRoot();
    const std::wstring firstNewRootWithOverrides = FindDownCandidateFromFocusedSource();
    RecreateContentRoot();
    const std::wstring secondNewRootWithOverrides = FindDownCandidateFromFocusedSource();

    LOG_OUTPUT(L"Default: %s; new content roots with the overrides: %s, %s",
        byDefault.c_str(), firstNewRootWithOverrides.c_str(), secondNewRootWithOverrides.c_str());
    VERIFY_ARE_EQUAL(std::wstring(L"nearer"), byDefault, L"With the default weights the nearer candidate wins");
    VERIFY_ARE_EQUAL(std::wstring(L"aligned"), firstNewRootWithOverrides, L"A content root created with the overrides ignores the primary axis distance");
    VERIFY_ARE_EQUAL(std::wstring(L"aligned"), secondNewRootWithOverrides, L"A second content root created with the overrides reads the cached feature value and ranks the same way");
}

void PlatformServicesCoverageIntegrationTests::EnumTypedCustomPropertyKeepsADependencyObjectValueAsIs()
{
    TestCleanupWrapper cleanup;

    bool sameFromGetValue = false;
    bool sameFromReadLocalValue = false;
    HRESULT setObjectHr = E_PENDING;
    HRESULT setEnumHr = E_PENDING;
    bool enumValueStored = false;
    RunOnUIThread([&]()
    {
        auto property = DependencyProperty::RegisterAttached(
            L"PlatformServicesCoverageIntegrationTests_EnumTyped", Visibility::typeid, Border::typeid, nullptr);
        auto holder = ref new Border();
        auto button = ref new Button();

        // For a custom property, a dependency object that is not an instance of the property's type is kept as is.
        try
        {
            holder->SetValue(property, button);
            setObjectHr = S_OK;
            Microsoft::WRL::ComPtr<IUnknown> expected;
            Microsoft::WRL::ComPtr<IUnknown> fromGetValue;
            Microsoft::WRL::ComPtr<IUnknown> fromReadLocalValue;
            reinterpret_cast<IInspectable*>(button)->QueryInterface(IID_PPV_ARGS(&expected));
            Platform::Object^ value = holder->GetValue(property);
            Platform::Object^ localValue = holder->ReadLocalValue(property);
            if (value != nullptr)
            {
                reinterpret_cast<IInspectable*>(value)->QueryInterface(IID_PPV_ARGS(&fromGetValue));
            }
            if (localValue != nullptr)
            {
                reinterpret_cast<IInspectable*>(localValue)->QueryInterface(IID_PPV_ARGS(&fromReadLocalValue));
            }
            sameFromGetValue = expected != nullptr && expected.Get() == fromGetValue.Get();
            sameFromReadLocalValue = expected != nullptr && expected.Get() == fromReadLocalValue.Get();
        }
        catch (Platform::Exception^ e)
        {
            setObjectHr = e->HResult;
        }

        // A value of the property's own type is still stored as that value.
        try
        {
            holder->SetValue(property, Visibility::Collapsed);
            setEnumHr = S_OK;
            enumValueStored = safe_cast<Visibility>(holder->GetValue(property)) == Visibility::Collapsed;
        }
        catch (Platform::Exception^ e)
        {
            setEnumHr = e->HResult;
        }
    });

    VERIFY_ARE_EQUAL(S_OK, setObjectHr, L"A Button can be set on the Visibility-typed custom property");
    VERIFY_IS_TRUE(sameFromGetValue, L"GetValue returns the same Button");
    VERIFY_IS_TRUE(sameFromReadLocalValue, L"ReadLocalValue returns the same Button");
    VERIFY_ARE_EQUAL(S_OK, setEnumHr);
    VERIFY_IS_TRUE(enumValueStored, L"An enum value replaces the Button");
}

} } } } } }
