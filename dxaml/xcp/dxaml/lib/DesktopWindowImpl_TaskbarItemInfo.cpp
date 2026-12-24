// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "DesktopWindowImpl.h"
#include "TaskbarItemInfo.g.h"
#include "ThumbButtonInfo.g.h"
#include "BitmapImage.g.h"
#include "BitmapSource.g.h"
#include "WriteableBitmap.g.h"
#include <shobjidl_core.h>
#include <wincodec.h>
#include "WicService.h"
#include <robuffer.h>
#include <windows.applicationmodel.h>
#include <windows.storage.h>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace DirectUI;
using namespace DirectUISynonyms;

namespace
{
    constexpr UINT c_maxThumbButtons = 7;
    constexpr ULONGLONG c_progressPrecision = 1000;

    UINT GetTaskbarButtonCreatedMessage() noexcept
    {
        static const UINT s_wmTaskbarButtonCreated = ::RegisterWindowMessageW(L"TaskbarButtonCreated");
        return s_wmTaskbarButtonCreated;
    }

    struct UniqueHIcon
    {
        HICON handle = nullptr;

        UniqueHIcon() = default;
        explicit UniqueHIcon(HICON h) noexcept : handle(h) {}
        ~UniqueHIcon() { reset(); }

        UniqueHIcon(const UniqueHIcon&) = delete;
        UniqueHIcon& operator=(const UniqueHIcon&) = delete;

        UniqueHIcon(UniqueHIcon&& other) noexcept : handle(other.handle)
        {
            other.handle = nullptr;
        }

        UniqueHIcon& operator=(UniqueHIcon&& other) noexcept
        {
            if (this != &other)
            {
                reset(other.handle);
                other.handle = nullptr;
            }
            return *this;
        }

        void reset(HICON h = nullptr) noexcept
        {
            if (handle)
            {
                ::DestroyIcon(handle);
            }
            handle = h;
        }

        HICON get() const noexcept { return handle; }
        explicit operator bool() const noexcept { return handle != nullptr; }
    };

    struct UniqueHBitmap
    {
        HBITMAP handle = nullptr;

        UniqueHBitmap() = default;
        explicit UniqueHBitmap(HBITMAP h) noexcept : handle(h) {}
        ~UniqueHBitmap()
        {
            if (handle)
            {
                ::DeleteObject(handle);
            }
        }

        UniqueHBitmap(const UniqueHBitmap&) = delete;
        UniqueHBitmap& operator=(const UniqueHBitmap&) = delete;
    };

    SIZE GetSmallIconSizeForHwnd(HWND hwnd) noexcept
    {
        UINT dpi = hwnd ? ::GetDpiForWindow(hwnd) : USER_DEFAULT_SCREEN_DPI;
        if (dpi == 0)
        {
            dpi = USER_DEFAULT_SCREEN_DPI;
        }

        int cx = ::GetSystemMetricsForDpi(SM_CXSMICON, dpi);
        int cy = ::GetSystemMetricsForDpi(SM_CYSMICON, dpi);
        if (cx <= 0) cx = ::GetSystemMetrics(SM_CXSMICON);
        if (cy <= 0) cy = ::GetSystemMetrics(SM_CYSMICON);
        if (cx <= 0) cx = 16;
        if (cy <= 0) cy = 16;
        return { cx, cy };
    }

    int HexDigitToInt(wchar_t ch) noexcept
    {
        if (ch >= L'0' && ch <= L'9') return ch - L'0';
        if (ch >= L'a' && ch <= L'f') return 10 + (ch - L'a');
        if (ch >= L'A' && ch <= L'F') return 10 + (ch - L'A');
        return -1;
    }

    std::wstring PercentDecodePath(const std::wstring& input)
    {
        std::string utf8;
        utf8.reserve(input.size());
        bool hasPercent = false;

        for (size_t i = 0; i < input.size(); ++i)
        {
            if (input[i] == L'%' && i + 2 < input.size())
            {
                const int hi = HexDigitToInt(input[i + 1]);
                const int lo = HexDigitToInt(input[i + 2]);
                if (hi >= 0 && lo >= 0)
                {
                    hasPercent = true;
                    utf8.push_back(static_cast<char>((hi << 4) | lo));
                    i += 2;
                    continue;
                }
            }

            if (input[i] < 0x80)
            {
                utf8.push_back(static_cast<char>(input[i]));
            }
            else
            {
                // Non-ASCII character already decoded; flush via simple fallback if needed.
                hasPercent = false;
                break;
            }
        }

        if (!hasPercent)
        {
            return input;
        }

        const int wideLen = ::MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
        if (wideLen <= 0)
        {
            return input;
        }

        std::wstring result(static_cast<size_t>(wideLen), L'\0');
        ::MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), result.data(), wideLen);
        return result;
    }

    std::wstring NormalizeRelativeUriPath(const wchar_t* rawPath)
    {
        std::wstring path = PercentDecodePath(rawPath ? rawPath : L"");
        std::replace(path.begin(), path.end(), L'/', L'\\');
        while (!path.empty() && path.front() == L'\\')
        {
            path.erase(path.begin());
        }
        return path;
    }

    bool TryGetPackageInstalledPath(std::wstring& outPath)
    {
        ctl::ComPtr<ABI::Windows::ApplicationModel::IPackageStatics> spPackageStatics;
        if (FAILED(ctl::GetActivationFactory(
            wrl_wrappers::HStringReference(RuntimeClass_Windows_ApplicationModel_Package).Get(),
            &spPackageStatics)))
        {
            return false;
        }

        ctl::ComPtr<ABI::Windows::ApplicationModel::IPackage> spPackage;
        if (FAILED(spPackageStatics->get_Current(&spPackage)) || !spPackage)
        {
            return false;
        }

        ctl::ComPtr<ABI::Windows::Storage::IStorageFolder> spFolder;
        if (FAILED(spPackage->get_InstalledLocation(&spFolder)) || !spFolder)
        {
            return false;
        }

        ctl::ComPtr<ABI::Windows::Storage::IStorageItem> spItem;
        if (FAILED(spFolder.As(&spItem)) || !spItem)
        {
            return false;
        }

        wrl_wrappers::HString folderPath;
        if (FAILED(spItem->get_Path(folderPath.GetAddressOf())) || !folderPath.Get())
        {
            return false;
        }

        outPath.assign(folderPath.GetRawBuffer(nullptr));
        return !outPath.empty();
    }

    bool TryGetExecutableDirectory(std::wstring& outPath)
    {
        std::wstring modulePath(MAX_PATH, L'\0');
        DWORD copied = ::GetModuleFileNameW(nullptr, modulePath.data(), static_cast<DWORD>(modulePath.size()));
        if (copied == 0)
        {
            return false;
        }
        modulePath.resize(copied);
        const size_t slash = modulePath.find_last_of(L"\\/");
        if (slash == std::wstring::npos)
        {
            return false;
        }
        outPath = modulePath.substr(0, slash);
        return true;
    }

    bool TryGetAppDataFolderPath(const wchar_t* host, std::wstring& outPath)
    {
        ctl::ComPtr<ABI::Windows::Storage::IApplicationDataStatics> spAppDataStatics;
        if (FAILED(ctl::GetActivationFactory(
            wrl_wrappers::HStringReference(RuntimeClass_Windows_Storage_ApplicationData).Get(),
            &spAppDataStatics)))
        {
            return false;
        }

        ctl::ComPtr<ABI::Windows::Storage::IApplicationData> spAppData;
        if (FAILED(spAppDataStatics->get_Current(&spAppData)) || !spAppData)
        {
            return false;
        }

        ctl::ComPtr<ABI::Windows::Storage::IStorageFolder> spFolder;
        if (_wcsicmp(host, L"local") == 0)
        {
            if (FAILED(spAppData->get_LocalFolder(&spFolder))) return false;
        }
        else if (_wcsicmp(host, L"roaming") == 0)
        {
            if (FAILED(spAppData->get_RoamingFolder(&spFolder))) return false;
        }
        else if (_wcsicmp(host, L"temp") == 0)
        {
            if (FAILED(spAppData->get_TemporaryFolder(&spFolder))) return false;
        }
        else
        {
            return false;
        }

        if (!spFolder)
        {
            return false;
        }

        ctl::ComPtr<ABI::Windows::Storage::IStorageItem> spItem;
        if (FAILED(spFolder.As(&spItem)) || !spItem)
        {
            return false;
        }

        wrl_wrappers::HString folderPath;
        if (FAILED(spItem->get_Path(folderPath.GetAddressOf())) || !folderPath.Get())
        {
            return false;
        }

        outPath.assign(folderPath.GetRawBuffer(nullptr));
        return !outPath.empty();
    }

    bool TryResolveUriToLocalFilePath(_In_ wf::IUriRuntimeClass* pUri, std::wstring& outFilePath)
    {
        if (!pUri)
        {
            return false;
        }

        wrl_wrappers::HString scheme;
        if (FAILED(pUri->get_SchemeName(scheme.GetAddressOf())) || !scheme.Get())
        {
            return false;
        }

        wrl_wrappers::HString rawPath;
        if (FAILED(pUri->get_Path(rawPath.GetAddressOf())) || !rawPath.Get())
        {
            return false;
        }

        const wchar_t* schemeStr = scheme.GetRawBuffer(nullptr);
        const wchar_t* pathStr = rawPath.GetRawBuffer(nullptr);

        if (_wcsicmp(schemeStr, L"file") == 0)
        {
            std::wstring decoded = PercentDecodePath(pathStr);
            std::replace(decoded.begin(), decoded.end(), L'/', L'\\');
            // Strip leading backslash before drive letter (e.g. "\C:\foo.png" -> "C:\foo.png").
            if (decoded.size() >= 3 && decoded[0] == L'\\' && decoded[2] == L':')
            {
                decoded.erase(decoded.begin());
            }
            outFilePath = std::move(decoded);
            return !outFilePath.empty();
        }

        if (_wcsicmp(schemeStr, L"ms-appx") == 0)
        {
            std::wstring baseDir;
            if (!TryGetPackageInstalledPath(baseDir) && !TryGetExecutableDirectory(baseDir))
            {
                return false;
            }
            const std::wstring rel = NormalizeRelativeUriPath(pathStr);
            outFilePath = baseDir + L"\\" + rel;
            return true;
        }

        if (_wcsicmp(schemeStr, L"ms-appdata") == 0)
        {
            wrl_wrappers::HString host;
            if (FAILED(pUri->get_Host(host.GetAddressOf())) || !host.Get())
            {
                return false;
            }

            std::wstring baseDir;
            if (!TryGetAppDataFolderPath(host.GetRawBuffer(nullptr), baseDir))
            {
                return false;
            }
            const std::wstring rel = NormalizeRelativeUriPath(pathStr);
            outFilePath = baseDir + L"\\" + rel;
            return true;
        }

        return false;
    }

    UniqueHIcon CreateHIconFromWicSource(
        _In_ IWICImagingFactory* pFactory,
        _In_ IWICBitmapSource* pSource,
        UINT targetWidth,
        UINT targetHeight)
    {
        if (!pFactory || !pSource || targetWidth == 0 || targetHeight == 0)
        {
            return {};
        }

        wrl::ComPtr<IWICBitmapSource> spScaled = pSource;
        UINT srcWidth = 0;
        UINT srcHeight = 0;
        if (SUCCEEDED(pSource->GetSize(&srcWidth, &srcHeight)) && (srcWidth != targetWidth || srcHeight != targetHeight))
        {
            wrl::ComPtr<IWICBitmapScaler> spScaler;
            if (SUCCEEDED(pFactory->CreateBitmapScaler(&spScaler)) &&
                SUCCEEDED(spScaler->Initialize(pSource, targetWidth, targetHeight, WICBitmapInterpolationModeFant)))
            {
                spScaled = spScaler;
            }
        }

        wrl::ComPtr<IWICFormatConverter> spConverter;
        if (FAILED(pFactory->CreateFormatConverter(&spConverter)) ||
            FAILED(spConverter->Initialize(
                spScaled.Get(),
                GUID_WICPixelFormat32bppBGRA,
                WICBitmapDitherTypeNone,
                nullptr,
                0.0,
                WICBitmapPaletteTypeCustom)))
        {
            return {};
        }

        BITMAPV5HEADER bi{};
        bi.bV5Size = sizeof(BITMAPV5HEADER);
        bi.bV5Width = static_cast<LONG>(targetWidth);
        bi.bV5Height = -static_cast<LONG>(targetHeight); // top-down DIB
        bi.bV5Planes = 1;
        bi.bV5BitCount = 32;
        bi.bV5Compression = BI_BITFIELDS;
        bi.bV5RedMask = 0x00FF0000;
        bi.bV5GreenMask = 0x0000FF00;
        bi.bV5BlueMask = 0x000000FF;
        bi.bV5AlphaMask = 0xFF000000;

        void* pBits = nullptr;
        UniqueHBitmap hColor(::CreateDIBSection(
            nullptr,
            reinterpret_cast<const BITMAPINFO*>(&bi),
            DIB_RGB_COLORS,
            &pBits,
            nullptr,
            0));
        if (!hColor.handle || !pBits)
        {
            return {};
        }

        const UINT stride = targetWidth * 4;
        const UINT bufferSize = stride * targetHeight;
        if (FAILED(spConverter->CopyPixels(nullptr, stride, bufferSize, static_cast<BYTE*>(pBits))))
        {
            return {};
        }

        UniqueHBitmap hMask(::CreateBitmap(static_cast<int>(targetWidth), static_cast<int>(targetHeight), 1, 1, nullptr));
        if (!hMask.handle)
        {
            return {};
        }

        ICONINFO ii{};
        ii.fIcon = TRUE;
        ii.hbmMask = hMask.handle;
        ii.hbmColor = hColor.handle;
        return UniqueHIcon(::CreateIconIndirect(&ii));
    }

    UniqueHIcon CreateHIconFromImageSource(_In_opt_ xaml_media::IImageSource* pImageSource, SIZE targetSize)
    {
        if (!pImageSource || targetSize.cx <= 0 || targetSize.cy <= 0)
        {
            return {};
        }

        const auto& spWicFactory = WicService::GetInstance().GetFactory();
        if (!spWicFactory)
        {
            return {};
        }

        const UINT width = static_cast<UINT>(targetSize.cx);
        const UINT height = static_cast<UINT>(targetSize.cy);

        // 1. WriteableBitmap: read BGRA8 pixels directly from PixelBuffer.
        ctl::ComPtr<xaml_imaging::IWriteableBitmap> spWriteable;
        if (SUCCEEDED(pImageSource->QueryInterface(IID_PPV_ARGS(&spWriteable))) && spWriteable)
        {
            ctl::ComPtr<xaml_imaging::IBitmapSource> spBitmapSource;
            INT pixelWidth = 0;
            INT pixelHeight = 0;
            if (SUCCEEDED(spWriteable.As(&spBitmapSource)) &&
                SUCCEEDED(spBitmapSource->get_PixelWidth(&pixelWidth)) &&
                SUCCEEDED(spBitmapSource->get_PixelHeight(&pixelHeight)) &&
                pixelWidth > 0 && pixelHeight > 0)
            {
                ctl::ComPtr<wsts::IBuffer> spBuffer;
                if (SUCCEEDED(spWriteable->get_PixelBuffer(&spBuffer)) && spBuffer)
                {
                    UINT32 bufferLength = 0;
                    ctl::ComPtr<Windows::Storage::Streams::IBufferByteAccess> spByteAccess;
                    BYTE* pPixels = nullptr;
                    const UINT stride = static_cast<UINT>(pixelWidth) * 4;
                    const UINT requiredBytes = stride * static_cast<UINT>(pixelHeight);
                    if (SUCCEEDED(spBuffer->get_Length(&bufferLength)) &&
                        bufferLength >= requiredBytes &&
                        SUCCEEDED(spBuffer.As(&spByteAccess)) &&
                        SUCCEEDED(spByteAccess->Buffer(&pPixels)) &&
                        pPixels)
                    {
                        wrl::ComPtr<IWICBitmap> spWicBitmap;
                        if (SUCCEEDED(spWicFactory->CreateBitmapFromMemory(
                            static_cast<UINT>(pixelWidth),
                            static_cast<UINT>(pixelHeight),
                            GUID_WICPixelFormat32bppPBGRA,
                            stride,
                            requiredBytes,
                            pPixels,
                            &spWicBitmap)))
                        {
                            return CreateHIconFromWicSource(spWicFactory.Get(), spWicBitmap.Get(), width, height);
                        }
                    }
                }
            }
            return {};
        }

        // 2. BitmapImage with UriSource (file://, ms-appx://, ms-appdata://).
        ctl::ComPtr<xaml_imaging::IBitmapImage> spBitmapImage;
        if (SUCCEEDED(pImageSource->QueryInterface(IID_PPV_ARGS(&spBitmapImage))) && spBitmapImage)
        {
            ctl::ComPtr<wf::IUriRuntimeClass> spUri;
            std::wstring filePath;
            if (SUCCEEDED(spBitmapImage->get_UriSource(&spUri)) &&
                spUri &&
                TryResolveUriToLocalFilePath(spUri.Get(), filePath))
            {
                wrl::ComPtr<IWICBitmapDecoder> spDecoder;
                if (SUCCEEDED(spWicFactory->CreateDecoderFromFilename(
                    filePath.c_str(),
                    nullptr,
                    GENERIC_READ,
                    WICDecodeMetadataCacheOnLoad,
                    &spDecoder)))
                {
                    wrl::ComPtr<IWICBitmapFrameDecode> spFrame;
                    if (SUCCEEDED(spDecoder->GetFrame(0, &spFrame)) && spFrame)
                    {
                        return CreateHIconFromWicSource(spWicFactory.Get(), spFrame.Get(), width, height);
                    }
                }
            }
        }

        return {};
    }
}

struct DesktopWindowImpl::TaskbarItemState
{
    ctl::ComPtr<TaskbarItemInfo> taskbarItemInfo;
    wrl::ComPtr<ITaskbarList3> taskbarList;
    bool messageFilterConfigured = false;
    bool thumbButtonsRegistered = false;
};

void DesktopWindowImpl::TaskbarItemStateDeleter::operator()(TaskbarItemState* p) const noexcept
{
    delete p;
}

_Check_return_ HRESULT DesktopWindowImpl::get_TaskbarItemInfoImpl(
    _Outptr_result_maybenull_ xaml::ITaskbarItemInfo** ppValue)
{
    *ppValue = nullptr;
    IFC_RETURN(CheckIsWindowClosed());

    if (m_taskbarItemState && m_taskbarItemState->taskbarItemInfo)
    {
        IFC_RETURN(ctl::do_query_interface(*ppValue, m_taskbarItemState->taskbarItemInfo.Get()));
    }

    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::put_TaskbarItemInfoImpl(
    _In_opt_ xaml::ITaskbarItemInfo* pValue)
{
    IFC_RETURN(CheckIsWindowClosed());

    // Zero-overhead fast path: setting null when never configured does nothing.
    if (!pValue && !m_taskbarItemState)
    {
        return S_OK;
    }

    ctl::ComPtr<TaskbarItemInfo> spNewInfo;
    if (pValue)
    {
        IFC_RETURN(ctl::do_query_interface(spNewInfo, pValue));
    }

    if (m_taskbarItemState && m_taskbarItemState->taskbarItemInfo.Get() == spNewInfo.Get())
    {
        return S_OK;
    }

    if (!m_taskbarItemState)
    {
        m_taskbarItemState.reset(new TaskbarItemState());
    }

    if (m_taskbarItemState->taskbarItemInfo)
    {
        m_taskbarItemState->taskbarItemInfo->RemoveOwner(this);
    }

    m_taskbarItemState->taskbarItemInfo = spNewInfo;

    if (m_taskbarItemState->taskbarItemInfo)
    {
        EnsureTaskbarMessageFilter();
        m_taskbarItemState->taskbarItemInfo->AddOwner(this);
    }

    ApplyTaskbarItemInfo();
    return S_OK;
}

void DesktopWindowImpl::EnsureTaskbarMessageFilter()
{
    if (!m_taskbarItemState || m_taskbarItemState->messageFilterConfigured || !m_hwnd)
    {
        return;
    }

    const UINT wmTaskbarButtonCreated = GetTaskbarButtonCreatedMessage();
    if (wmTaskbarButtonCreated != 0)
    {
        ::ChangeWindowMessageFilterEx(m_hwnd.get(), wmTaskbarButtonCreated, MSGFLT_ALLOW, nullptr);
    }
    ::ChangeWindowMessageFilterEx(m_hwnd.get(), WM_COMMAND, MSGFLT_ALLOW, nullptr);
    m_taskbarItemState->messageFilterConfigured = true;
}

void DesktopWindowImpl::ApplyTaskbarItemInfo()
{
    if (m_bIsClosed || !m_hwnd || !m_taskbarItemState)
    {
        return;
    }

    if (!m_taskbarItemState->taskbarList)
    {
        if (!m_taskbarItemState->taskbarItemInfo)
        {
            return;
        }

        wrl::ComPtr<ITaskbarList3> spTaskbarList;
        if (FAILED(::CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&spTaskbarList))) ||
            !spTaskbarList ||
            FAILED(spTaskbarList->HrInit()))
        {
            return;
        }

        m_taskbarItemState->taskbarList = std::move(spTaskbarList);
    }

    RegisterTaskbarThumbButtons();
    UpdateTaskbarProgressState();
    UpdateTaskbarOverlay();
    UpdateTaskbarDescription();
    UpdateTaskbarThumbnailClipping();
    UpdateTaskbarThumbButtons();
}

void DesktopWindowImpl::RegisterTaskbarThumbButtons()
{
    if (!m_taskbarItemState || !m_taskbarItemState->taskbarList || !m_hwnd || m_taskbarItemState->thumbButtonsRegistered)
    {
        return;
    }

    THUMBBUTTON nativeButtons[c_maxThumbButtons]{};
    for (UINT i = 0; i < c_maxThumbButtons; ++i)
    {
        nativeButtons[i].dwMask = THB_FLAGS | THB_ICON | THB_TOOLTIP;
        nativeButtons[i].iId = i;
        nativeButtons[i].dwFlags = THBF_NOBACKGROUND | THBF_DISABLED | THBF_HIDDEN | THBF_NONINTERACTIVE;
    }

    const HRESULT hr = m_taskbarItemState->taskbarList->ThumbBarAddButtons(
        m_hwnd.get(),
        c_maxThumbButtons,
        nativeButtons);

    if (SUCCEEDED(hr) || hr == E_INVALIDARG)
    {
        m_taskbarItemState->thumbButtonsRegistered = true;
    }
}

void DesktopWindowImpl::UpdateTaskbarProgressState()
{
    if (!m_taskbarItemState || !m_taskbarItemState->taskbarList || !m_hwnd)
    {
        return;
    }

    TBPFLAG flag = TBPF_NOPROGRESS;
    if (m_taskbarItemState->taskbarItemInfo)
    {
        xaml::TaskbarItemProgressState state = xaml::TaskbarItemProgressState_None;
        if (SUCCEEDED(m_taskbarItemState->taskbarItemInfo->get_ProgressState(&state)))
        {
            switch (state)
            {
                case xaml::TaskbarItemProgressState_Indeterminate:
                    flag = TBPF_INDETERMINATE;
                    break;
                case xaml::TaskbarItemProgressState_Normal:
                    flag = TBPF_NORMAL;
                    break;
                case xaml::TaskbarItemProgressState_Error:
                    flag = TBPF_ERROR;
                    break;
                case xaml::TaskbarItemProgressState_Paused:
                    flag = TBPF_PAUSED;
                    break;
                case xaml::TaskbarItemProgressState_None:
                default:
                    flag = TBPF_NOPROGRESS;
                    break;
            }
        }
    }

    if (SUCCEEDED(m_taskbarItemState->taskbarList->SetProgressState(m_hwnd.get(), flag)))
    {
        UpdateTaskbarProgressValue();
    }
}

void DesktopWindowImpl::UpdateTaskbarProgressValue()
{
    if (!m_taskbarItemState || !m_taskbarItemState->taskbarList || !m_hwnd || !m_taskbarItemState->taskbarItemInfo)
    {
        return;
    }

    xaml::TaskbarItemProgressState state = xaml::TaskbarItemProgressState_None;
    if (FAILED(m_taskbarItemState->taskbarItemInfo->get_ProgressState(&state)) ||
        state == xaml::TaskbarItemProgressState_None ||
        state == xaml::TaskbarItemProgressState_Indeterminate)
    {
        return;
    }

    DOUBLE value = 0.0;
    if (FAILED(m_taskbarItemState->taskbarItemInfo->get_ProgressValue(&value)))
    {
        return;
    }

    if (std::isnan(value) || value < 0.0)
    {
        value = 0.0;
    }
    else if (value > 1.0)
    {
        value = 1.0;
    }

    const ULONGLONG completed = static_cast<ULONGLONG>(value * static_cast<double>(c_progressPrecision));
    IGNOREHR(m_taskbarItemState->taskbarList->SetProgressValue(m_hwnd.get(), completed, c_progressPrecision));
}

void DesktopWindowImpl::UpdateTaskbarOverlay()
{
    if (!m_taskbarItemState || !m_taskbarItemState->taskbarList || !m_hwnd)
    {
        return;
    }

    UniqueHIcon hIcon;
    if (m_taskbarItemState->taskbarItemInfo)
    {
        ctl::ComPtr<xaml_media::IImageSource> spOverlay;
        if (SUCCEEDED(m_taskbarItemState->taskbarItemInfo->get_Overlay(spOverlay.ReleaseAndGetAddressOf())) && spOverlay)
        {
            hIcon = CreateHIconFromImageSource(spOverlay.Get(), GetSmallIconSizeForHwnd(m_hwnd.get()));
        }
    }

    IGNOREHR(m_taskbarItemState->taskbarList->SetOverlayIcon(m_hwnd.get(), hIcon.get(), nullptr));
}

void DesktopWindowImpl::UpdateTaskbarDescription()
{
    if (!m_taskbarItemState || !m_taskbarItemState->taskbarList || !m_hwnd)
    {
        return;
    }

    wrl_wrappers::HString description;
    if (m_taskbarItemState->taskbarItemInfo)
    {
        IGNOREHR(m_taskbarItemState->taskbarItemInfo->get_Description(description.GetAddressOf()));
    }

    const wchar_t* tooltip = description.Get() ? description.GetRawBuffer(nullptr) : L"";
    IGNOREHR(m_taskbarItemState->taskbarList->SetThumbnailTooltip(m_hwnd.get(), tooltip));
}

void DesktopWindowImpl::UpdateTaskbarThumbnailClipping()
{
    if (!m_taskbarItemState || !m_taskbarItemState->taskbarList || !m_hwnd)
    {
        return;
    }

    if (::IsIconic(m_hwnd.get()))
    {
        return;
    }

    RECT clipRect{};
    RECT* pClipRect = nullptr;

    if (m_taskbarItemState->taskbarItemInfo)
    {
        xaml::Thickness margin{};
        if (SUCCEEDED(m_taskbarItemState->taskbarItemInfo->get_ThumbnailClipMargin(&margin)))
        {
            const bool isZero =
                margin.Left == 0.0 && margin.Top == 0.0 &&
                margin.Right == 0.0 && margin.Bottom == 0.0;

            const bool isValid =
                !std::isnan(margin.Left) && !std::isinf(margin.Left) && margin.Left >= 0.0 &&
                !std::isnan(margin.Top) && !std::isinf(margin.Top) && margin.Top >= 0.0 &&
                !std::isnan(margin.Right) && !std::isinf(margin.Right) && margin.Right >= 0.0 &&
                !std::isnan(margin.Bottom) && !std::isinf(margin.Bottom) && margin.Bottom >= 0.0;

            if (isValid && !isZero)
            {
                RECT clientRc{};
                if (::GetClientRect(m_hwnd.get(), &clientRc))
                {
                    UINT dpi = ::GetDpiForWindow(m_hwnd.get());
                    if (dpi == 0)
                    {
                        dpi = USER_DEFAULT_SCREEN_DPI;
                    }
                    const double scale = static_cast<double>(dpi) / static_cast<double>(USER_DEFAULT_SCREEN_DPI);

                    const LONG clientW = clientRc.right - clientRc.left;
                    const LONG clientH = clientRc.bottom - clientRc.top;
                    const LONG leftPx = std::lround(margin.Left * scale);
                    const LONG topPx = std::lround(margin.Top * scale);
                    const LONG rightPx = std::lround(margin.Right * scale);
                    const LONG bottomPx = std::lround(margin.Bottom * scale);

                    if (leftPx + rightPx >= clientW || topPx + bottomPx >= clientH)
                    {
                        clipRect = { 0, 0, 0, 0 };
                    }
                    else
                    {
                        clipRect = { leftPx, topPx, clientW - rightPx, clientH - bottomPx };
                    }
                    pClipRect = &clipRect;
                }
            }
        }
    }

    IGNOREHR(m_taskbarItemState->taskbarList->SetThumbnailClip(m_hwnd.get(), pClipRect));
}

void DesktopWindowImpl::UpdateTaskbarThumbButtons()
{
    if (!m_taskbarItemState || !m_taskbarItemState->taskbarList || !m_hwnd)
    {
        return;
    }

    if (!m_taskbarItemState->thumbButtonsRegistered)
    {
        RegisterTaskbarThumbButtons();
        if (!m_taskbarItemState->thumbButtonsRegistered)
        {
            return;
        }
    }

    THUMBBUTTON nativeButtons[c_maxThumbButtons]{};
    std::vector<UniqueHIcon> ownedIcons;
    ownedIcons.reserve(c_maxThumbButtons);

    const SIZE iconSize = GetSmallIconSizeForHwnd(m_hwnd.get());
    UINT currentButton = 0;

    if (m_taskbarItemState->taskbarItemInfo)
    {
        ctl::ComPtr<wfc::IObservableVector<xaml::ThumbButtonInfo*>> spObservable;
        ctl::ComPtr<wfc::IVector<xaml::ThumbButtonInfo*>> spVector;
        if (SUCCEEDED(m_taskbarItemState->taskbarItemInfo->get_ThumbButtonInfosImpl(spObservable.ReleaseAndGetAddressOf())) &&
            spObservable &&
            SUCCEEDED(spObservable.As(&spVector)) &&
            spVector)
        {
            UINT count = 0;
            if (SUCCEEDED(spVector->get_Size(&count)))
            {
                const UINT limit = std::min(count, c_maxThumbButtons);
                for (UINT i = 0; i < limit; ++i)
                {
                    THUMBBUTTON& nativeTB = nativeButtons[currentButton];
                    nativeTB.iId = currentButton;
                    nativeTB.dwMask = THB_FLAGS | THB_TOOLTIP | THB_ICON;

                    ctl::ComPtr<xaml::IThumbButtonInfo> spItem;
                    ctl::ComPtr<ThumbButtonInfo> spButton;
                    if (FAILED(spVector->GetAt(i, spItem.ReleaseAndGetAddressOf())) || !spItem ||
                        FAILED(ctl::do_query_interface(spButton, spItem.Get())) || !spButton)
                    {
                        nativeTB.dwFlags = THBF_NOBACKGROUND | THBF_DISABLED | THBF_HIDDEN;
                        ++currentButton;
                        continue;
                    }

                    xaml::Visibility visibility = xaml::Visibility_Visible;
                    IGNOREHR(spButton->get_Visibility(&visibility));

                    if (visibility == xaml::Visibility_Collapsed)
                    {
                        nativeTB.dwFlags = THBF_HIDDEN;
                    }
                    else
                    {
                        wrl_wrappers::HString tip;
                        if (SUCCEEDED(spButton->get_Description(tip.GetAddressOf())) && tip.Get())
                        {
                            wcsncpy_s(nativeTB.szTip, ARRAYSIZE(nativeTB.szTip), tip.GetRawBuffer(nullptr), _TRUNCATE);
                        }

                        ctl::ComPtr<xaml_media::IImageSource> spImageSource;
                        if (SUCCEEDED(spButton->get_ImageSource(spImageSource.ReleaseAndGetAddressOf())) && spImageSource)
                        {
                            UniqueHIcon icon = CreateHIconFromImageSource(spImageSource.Get(), iconSize);
                            if (icon)
                            {
                                nativeTB.hIcon = icon.get();
                                ownedIcons.push_back(std::move(icon));
                            }
                        }

                        BOOLEAN isBgVisible = TRUE;
                        IGNOREHR(spButton->get_IsBackgroundVisible(&isBgVisible));
                        if (!isBgVisible)
                        {
                            nativeTB.dwFlags |= THBF_NOBACKGROUND;
                        }

                        bool effectivelyEnabled = true;
                        IGNOREHR(spButton->IsEffectivelyEnabled(&effectivelyEnabled));
                        nativeTB.dwFlags |= effectivelyEnabled ? THBF_ENABLED : THBF_DISABLED;

                        BOOLEAN isInteractive = TRUE;
                        IGNOREHR(spButton->get_IsInteractive(&isInteractive));
                        if (!isInteractive)
                        {
                            nativeTB.dwFlags |= THBF_NONINTERACTIVE;
                        }

                        BOOLEAN dismissWhenClicked = FALSE;
                        IGNOREHR(spButton->get_DismissWhenClicked(&dismissWhenClicked));
                        if (dismissWhenClicked)
                        {
                            nativeTB.dwFlags |= THBF_DISMISSONCLICK;
                        }
                    }

                    ++currentButton;
                }
            }
        }
    }

    for (; currentButton < c_maxThumbButtons; ++currentButton)
    {
        THUMBBUTTON& nativeTB = nativeButtons[currentButton];
        nativeTB.iId = currentButton;
        nativeTB.dwMask = THB_FLAGS | THB_ICON | THB_TOOLTIP;
        nativeTB.dwFlags = THBF_NOBACKGROUND | THBF_DISABLED | THBF_HIDDEN;
    }

    IGNOREHR(m_taskbarItemState->taskbarList->ThumbBarUpdateButtons(
        m_hwnd.get(),
        c_maxThumbButtons,
        nativeButtons));
}

_Check_return_ HRESULT DesktopWindowImpl::OnTaskbarItemInfoPropertyChanged(_In_ KnownPropertyIndex propertyIndex)
{
    if (m_bIsClosed || !m_taskbarItemState || !m_taskbarItemState->taskbarList)
    {
        return S_OK;
    }

    switch (propertyIndex)
    {
        case KnownPropertyIndex::TaskbarItemInfo_ProgressState:
            UpdateTaskbarProgressState();
            break;
        case KnownPropertyIndex::TaskbarItemInfo_ProgressValue:
            UpdateTaskbarProgressValue();
            break;
        case KnownPropertyIndex::TaskbarItemInfo_Overlay:
            UpdateTaskbarOverlay();
            break;
        case KnownPropertyIndex::TaskbarItemInfo_Description:
            UpdateTaskbarDescription();
            break;
        case KnownPropertyIndex::TaskbarItemInfo_ThumbnailClipMargin:
            UpdateTaskbarThumbnailClipping();
            break;
        case KnownPropertyIndex::TaskbarItemInfo_ThumbButtonInfos:
            UpdateTaskbarThumbButtons();
            break;
        default:
            break;
    }

    return S_OK;
}

bool DesktopWindowImpl::HandleTaskbarMessage(
    UINT uMsg,
    WPARAM wParam,
    LPARAM /*lParam*/,
    _Out_ LRESULT* pResult)
{
    *pResult = 0;

    if (m_bIsClosed || !m_taskbarItemState)
    {
        return false;
    }

    const UINT wmTaskbarButtonCreated = GetTaskbarButtonCreatedMessage();
    if (wmTaskbarButtonCreated != 0 && uMsg == wmTaskbarButtonCreated)
    {
        // Explorer created or recreated the taskbar button; re-register thumb buttons and re-apply all state.
        m_taskbarItemState->thumbButtonsRegistered = false;
        ApplyTaskbarItemInfo();
        return true;
    }

    if (uMsg == WM_COMMAND && HIWORD(wParam) == THBN_CLICKED)
    {
        const UINT index = LOWORD(wParam);
        if (m_taskbarItemState->taskbarItemInfo && index < c_maxThumbButtons)
        {
            ctl::ComPtr<wfc::IObservableVector<xaml::ThumbButtonInfo*>> spObservable;
            ctl::ComPtr<wfc::IVector<xaml::ThumbButtonInfo*>> spVector;
            if (SUCCEEDED(m_taskbarItemState->taskbarItemInfo->get_ThumbButtonInfosImpl(spObservable.ReleaseAndGetAddressOf())) &&
                spObservable &&
                SUCCEEDED(spObservable.As(&spVector)) &&
                spVector)
            {
                UINT count = 0;
                if (SUCCEEDED(spVector->get_Size(&count)) && index < count)
                {
                    ctl::ComPtr<xaml::IThumbButtonInfo> spItem;
                    if (SUCCEEDED(spVector->GetAt(index, spItem.ReleaseAndGetAddressOf())) && spItem)
                    {
                        ctl::ComPtr<ThumbButtonInfo> spButton;
                        if (SUCCEEDED(ctl::do_query_interface(spButton, spItem.Get())) && spButton)
                        {
                            IGNOREHR(spButton->InvokeClick());
                        }
                    }
                }
            }
        }
        return true;
    }

    return false;
}

void DesktopWindowImpl::CleanupTaskbarItemInfo()
{
    if (!m_taskbarItemState)
    {
        return;
    }

    if (m_taskbarItemState->taskbarItemInfo)
    {
        m_taskbarItemState->taskbarItemInfo->RemoveOwner(this);
        m_taskbarItemState->taskbarItemInfo.Reset();
    }

    m_taskbarItemState->taskbarList.Reset();
    m_taskbarItemState.reset();
}
