// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "WriteableBitmapPixelBufferIntegrationTests.h"
#include "../GraphicsCoverageTestHelpers.h"
#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <RenderingProbeTestHelpers.h>
#include <microsoft.ui.xaml.private.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Common::RenderingProbe;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

namespace
{
    const uint32_t c_green = 0xFF00FF00;
    const uint32_t c_red = 0xFFFF0000;

    // UI thread: fills every pixel of the bitmap's buffer with color (premultiplied BGRA as a little-endian uint32).
    // Returns false if the bytes are not accessible.
    bool FillPixels(wsts::IBuffer^ buffer, uint32_t color)
    {
        uint32_t* pixels = reinterpret_cast<uint32_t*>(GetBufferBytes(buffer));
        if (pixels == nullptr)
        {
            return false;
        }
        for (unsigned int i = 0; i < buffer->Capacity / 4; ++i)
        {
            pixels[i] = color;
        }
        return true;
    }
}

bool WriteableBitmapPixelBufferIntegrationTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool WriteableBitmapPixelBufferIntegrationTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool WriteableBitmapPixelBufferIntegrationTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void WriteableBitmapPixelBufferIntegrationTests::PixelBufferReportsFixedLengthAndRefreshesOnSameLength()
{
    TestCleanupWrapper cleanup;
    TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

    const int width = 7;
    const int height = 5;
    xaml_imaging::WriteableBitmap^ bitmap = nullptr;
    xaml_controls::Image^ image = nullptr;
    auto release = wil::scope_exit([&]() { ReleaseOnUIThread([&]() { bitmap = nullptr; image = nullptr; }); });
    unsigned int capacity = 0;
    unsigned int length = 0;
    bool filled = false;
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
    {
        bitmap = ref new xaml_imaging::WriteableBitmap(width, height);
        wsts::IBuffer^ buffer = bitmap->PixelBuffer;
        if (buffer != nullptr)
        {
            capacity = buffer->Capacity;
            length = buffer->Length;
            filled = FillPixels(buffer, c_green);
        }
        bitmap->Invalidate();
        image = ref new xaml_controls::Image();
        image->Stretch = xaml_media::Stretch::None;
        image->Source = bitmap;
        auto root = ref new xaml_controls::Canvas();
        root->Children->Append(image);
        TestServices::WindowHelper->WindowContent = root;
    }));
    TestServices::WindowHelper->WaitForIdle();
    LOG_OUTPUT(L"Capacity %u, Length %u", capacity, length);
    VERIFY_ARE_EQUAL(static_cast<unsigned int>(width * height * 4), capacity);
    VERIFY_ARE_EQUAL(capacity, length);
    VERIFY_IS_TRUE(filled);

    auto captured = CaptureElementWhen(image, width, 3, 2, [](uint32_t pixel) { return IsNearColor(pixel, c_green); });
    captured->VerifyColor(3, 2, c_green);

    LOG_OUTPUT(L"Pixels written without Invalidate are not shown.");
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]() { filled = FillPixels(bitmap->PixelBuffer, c_red); }));
    VERIFY_IS_TRUE(filled);
    TestServices::WindowHelper->WaitForIdle();
    CaptureElement(image, width)->VerifyColor(3, 2, c_green);

    LOG_OUTPUT(L"Setting Length to its own value shows them.");
    HRESULT sameLengthHr = E_PENDING;
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
    {
        try
        {
            bitmap->PixelBuffer->Length = length;
            sameLengthHr = S_OK;
        }
        catch (Platform::Exception^ e)
        {
            sameLengthHr = e->HResult;
        }
    }));
    VERIFY_ARE_EQUAL(S_OK, sameLengthHr);
    captured = CaptureElementWhen(image, width, 3, 2, [](uint32_t pixel) { return IsNearColor(pixel, c_red); });
    captured->VerifyColor(0, 0, c_red);
    captured->VerifyColor(3, 2, c_red);
    captured->VerifyColor(width - 1, height - 1, c_red);

    LOG_OUTPUT(L"Any other Length fails and changes nothing.");
    for (unsigned int other : { length + 4, length - 4, 0u })
    {
        HRESULT hr = S_OK;
        unsigned int lengthAfter = 0;
        unsigned int capacityAfter = 0;
        VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
        {
            try
            {
                bitmap->PixelBuffer->Length = other;
            }
            catch (Platform::Exception^ e)
            {
                hr = e->HResult;
            }
            lengthAfter = bitmap->PixelBuffer->Length;
            capacityAfter = bitmap->PixelBuffer->Capacity;
        }));
        LOG_OUTPUT(L"Length = %u -> 0x%08x; Length %u, Capacity %u", other, hr, lengthAfter, capacityAfter);
        VERIFY_ARE_EQUAL(E_FAIL, hr);
        VERIFY_ARE_EQUAL(length, lengthAfter);
        VERIFY_ARE_EQUAL(capacity, capacityAfter);
    }
}

void WriteableBitmapPixelBufferIntegrationTests::WriteableBitmapAndPixelBufferExposeTheirInterfaces()
{
    TestCleanupWrapper cleanup;

    xaml_imaging::WriteableBitmap^ bitmap = nullptr;
    xaml_controls::Image^ image = nullptr;
    auto release = wil::scope_exit([&]() { ReleaseOnUIThread([&]() { bitmap = nullptr; image = nullptr; }); });
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
    {
        bitmap = ref new xaml_imaging::WriteableBitmap(3, 2);
        image = ref new xaml_controls::Image();
        image->Source = bitmap;
        TestServices::WindowHelper->WindowContent = image;
    }));
    TestServices::WindowHelper->WaitForIdle();

    // Each probe runs on the UI thread and records what it observed; a product call that throws is reported as the
    // HRESULT of that probe. Everything is verified on the test thread.
    struct Observed
    {
        HRESULT bufferQi = E_PENDING;
        bool bufferQiSameObject = false;
        HRESULT unrelatedQi = E_PENDING;
        bool unrelatedIsNull = false;
        bool bufferIidsListIBuffer = false;
        bool bufferIidsListByteAccess = false;
        std::wstring runtimeClass;
        bool bitmapIidsListWriteableBitmap = false;
        bool castBackSameObject = false;
        int castBackWidth = 0;
        int castBackHeight = 0;
        std::wstring itemStatus;
        std::wstring localItemStatus;
        std::wstring helpText;
    } o;

    const HRESULT bufferProbe = RunOnUIThreadAndGetHResult([&]()
    {
        wsts::IBuffer^ buffer = bitmap->PixelBuffer;
        if (buffer == nullptr)
        {
            return;
        }
        IUnknown* bufferUnknown = reinterpret_cast<IUnknown*>(buffer);
        wrl::ComPtr<IInspectable> asBuffer;
        o.bufferQi = bufferUnknown->QueryInterface(__uuidof(wsts::IBuffer^), reinterpret_cast<void**>(asBuffer.GetAddressOf()));
        o.bufferQiSameObject = asBuffer && ControlHelper::AreSameObject(asBuffer.Get(), bufferUnknown);
        wrl::ComPtr<IUnknown> unrelated;
        o.unrelatedQi = bufferUnknown->QueryInterface(__uuidof(IStream), reinterpret_cast<void**>(unrelated.GetAddressOf()));
        o.unrelatedIsNull = (unrelated == nullptr);
        o.bufferIidsListIBuffer = ListsIid(reinterpret_cast<IInspectable*>(buffer), __uuidof(wsts::IBuffer^));
        o.bufferIidsListByteAccess = ListsIid(reinterpret_cast<IInspectable*>(buffer), __uuidof(::Windows::Storage::Streams::IBufferByteAccess));
    });
    LOG_OUTPUT(L"PixelBuffer probe 0x%08x; QueryInterface: IBuffer 0x%08x, unrelated 0x%08x", bufferProbe, o.bufferQi, o.unrelatedQi);
    VERIFY_ARE_EQUAL(S_OK, bufferProbe);
    VERIFY_ARE_EQUAL(S_OK, o.bufferQi);
    VERIFY_IS_TRUE(o.bufferQiSameObject);
    VERIFY_ARE_EQUAL(E_NOINTERFACE, o.unrelatedQi);
    VERIFY_IS_TRUE(o.unrelatedIsNull);
    VERIFY_IS_TRUE(o.bufferIidsListIBuffer);
    VERIFY_IS_TRUE(o.bufferIidsListByteAccess);

    HRESULT classNameHr = E_PENDING;
    const HRESULT bitmapProbe = RunOnUIThreadAndGetHResult([&]()
    {
        IInspectable* bitmapInspectable = reinterpret_cast<IInspectable*>(bitmap);
        HSTRING className = nullptr;
        classNameHr = bitmapInspectable->GetRuntimeClassName(&className);
        if (SUCCEEDED(classNameHr))
        {
            o.runtimeClass = WindowsGetStringRawBuffer(className, nullptr);
            WindowsDeleteString(className);
        }
        o.bitmapIidsListWriteableBitmap = ListsIid(bitmapInspectable, __uuidof(xaml_imaging::WriteableBitmap^));
    });
    LOG_OUTPUT(L"WriteableBitmap probe 0x%08x, GetRuntimeClassName 0x%08x: %s", bitmapProbe, classNameHr, o.runtimeClass.c_str());
    VERIFY_ARE_EQUAL(S_OK, bitmapProbe);
    VERIFY_ARE_EQUAL(S_OK, classNameHr);
    VERIFY_ARE_EQUAL(std::wstring(L"Microsoft.UI.Xaml.Media.Imaging.WriteableBitmap"), o.runtimeClass);
    VERIFY_IS_TRUE(o.bitmapIidsListWriteableBitmap);

    const HRESULT castProbe = RunOnUIThreadAndGetHResult([&]()
    {
        auto castBack = dynamic_cast<xaml_imaging::WriteableBitmap^>(image->Source);
        if (castBack == nullptr)
        {
            return;
        }
        o.castBackSameObject = ControlHelper::AreSameObject(castBack, bitmap);
        o.castBackWidth = castBack->PixelWidth;
        o.castBackHeight = castBack->PixelHeight;
    });
    LOG_OUTPUT(L"Image.Source cast back probe 0x%08x: same object %d, %d x %d", castProbe, o.castBackSameObject ? 1 : 0, o.castBackWidth, o.castBackHeight);
    VERIFY_ARE_EQUAL(S_OK, castProbe);
    VERIFY_IS_TRUE(o.castBackSameObject);
    VERIFY_ARE_EQUAL(3, o.castBackWidth);
    VERIFY_ARE_EQUAL(2, o.castBackHeight);

    const HRESULT attachedProbe = RunOnUIThreadAndGetHResult([&]()
    {
        xaml_automation::AutomationProperties::SetItemStatus(bitmap, L"bitmap status");
        Platform::String^ status = xaml_automation::AutomationProperties::GetItemStatus(bitmap);
        o.itemStatus = (status != nullptr) ? status->Data() : L"";
        auto local = dynamic_cast<Platform::String^>(bitmap->ReadLocalValue(xaml_automation::AutomationProperties::ItemStatusProperty));
        o.localItemStatus = (local != nullptr) ? local->Data() : L"";
        // The same through the generic DependencyObject API, which checks the property's target type against the bitmap's type.
        bitmap->SetValue(xaml_automation::AutomationProperties::HelpTextProperty, ref new Platform::String(L"bitmap help"));
        auto helpText = dynamic_cast<Platform::String^>(bitmap->GetValue(xaml_automation::AutomationProperties::HelpTextProperty));
        o.helpText = (helpText != nullptr) ? helpText->Data() : L"";
    });
    LOG_OUTPUT(L"An attached property that targets DependencyObject keeps its value on the bitmap: probe 0x%08x, '%s', local '%s', help text '%s'",
        attachedProbe, o.itemStatus.c_str(), o.localItemStatus.c_str(), o.helpText.c_str());
    VERIFY_ARE_EQUAL(S_OK, attachedProbe);
    VERIFY_ARE_EQUAL(std::wstring(L"bitmap status"), o.itemStatus);
    VERIFY_ARE_EQUAL(std::wstring(L"bitmap status"), o.localItemStatus);
    VERIFY_ARE_EQUAL(std::wstring(L"bitmap help"), o.helpText);
}
void WriteableBitmapPixelBufferIntegrationTests::EstimatedImageSizeIncludesWriteableBitmapPixels()
{
    TestCleanupWrapper cleanup;

    // The walk marks every object it visits until the next reference tracking walk, so each panel is measured once:
    // one without images, one with a 16x8 bitmap and one with a 16x8 and a 32x16 bitmap.
    xaml_controls::StackPanel^ root = nullptr;
    xaml_controls::StackPanel^ panels[3] = {};
    bool filled = true;
    auto release = wil::scope_exit([&]() { ReleaseOnUIThread([&]() { root = nullptr; panels[0] = panels[1] = panels[2] = nullptr; }); });
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
    {
        auto addBitmap = [&](xaml_controls::StackPanel^ panel, int width, int height)
        {
            auto bitmap = ref new xaml_imaging::WriteableBitmap(width, height);
            filled = FillPixels(bitmap->PixelBuffer, c_green) && filled;
            bitmap->Invalidate();
            auto image = ref new xaml_controls::Image();
            image->Stretch = xaml_media::Stretch::None;
            image->Source = bitmap;
            panel->Children->Append(image);
        };
        root = ref new xaml_controls::StackPanel();
        for (auto& panel : panels)
        {
            panel = ref new xaml_controls::StackPanel();
            root->Children->Append(panel);
        }
        addBitmap(panels[1], 16, 8);
        addBitmap(panels[2], 16, 8);
        addBitmap(panels[2], 32, 16);
        TestServices::WindowHelper->WindowContent = root;
    }));
    VERIFY_IS_TRUE(filled);
    TestServices::WindowHelper->WaitForIdle();

    UINT64 sizes[3] = { UINT64_MAX, UINT64_MAX, UINT64_MAX };
    HRESULT hrs[3] = { E_PENDING, E_PENDING, E_PENDING };
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
    {
        for (int i = 0; i < 3; ++i)
        {
            wrl::ComPtr<ABI::Microsoft::UI::Xaml::IMemoryInfoPrivate> memoryInfo;
            hrs[i] = reinterpret_cast<IUnknown*>(panels[i])->QueryInterface(IID_PPV_ARGS(&memoryInfo));
            if (SUCCEEDED(hrs[i]))
            {
                hrs[i] = memoryInfo->GetEstimatedSizeOfDescendantImages(&sizes[i]);
            }
        }
    }));
    LOG_OUTPUT(L"No images: 0x%08x %I64u; one 16x8 bitmap: 0x%08x %I64u; 16x8 and 32x16 bitmaps: 0x%08x %I64u", hrs[0], sizes[0], hrs[1], sizes[1], hrs[2], sizes[2]);
    for (HRESULT hr : hrs)
    {
        VERIFY_ARE_EQUAL(S_OK, hr);
    }
    VERIFY_ARE_EQUAL(0ULL, sizes[0]);
    // At least the 4 bytes per pixel of each bitmap. Both panels hold a 16x8 bitmap of the same estimated size, so the
    // second one adds at least the 32x16 bitmap's pixels.
    VERIFY_IS_GREATER_THAN_OR_EQUAL(sizes[1], 16ULL * 8 * 4);
    VERIFY_IS_GREATER_THAN_OR_EQUAL(sizes[2], sizes[1] + 32ULL * 16 * 4);
}

} } } } } }
