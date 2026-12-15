// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "LargeImageDownloadCoverageIntegrationTests.h"
#include "../GraphicsCoverageTestHelpers.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#if !defined(_WINSOCKAPI_) && !defined(_WINSOCK2API_)
#include <winsock2.h>
#endif
#include <atomic>
#include <cmath>
#include <thread>
#include <string>
#include <map>

using namespace ::Windows::Foundation;
using namespace ::Windows::Storage::Streams;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Media::Imaging;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

namespace
{
    constexpr uint32_t c_bmpHeaderSize = 14 + 40;
    constexpr uint32_t c_mediaStreamMinSize = 10240000;  // Download buffers of at least this size are file mapped.
    constexpr uint32_t c_mappingGrowSize = 20971520;     // The file mapping grows in steps of this size.
    constexpr int c_colorTolerance = 2;

    struct StripeColor { BYTE b; BYTE g; BYTE r; };

    // Stripe s (top to bottom) has a different color in its left and right halves.
    StripeColor GetStripeColor(uint32_t stripe, bool rightHalf)
    {
        return { static_cast<BYTE>(10 + 30 * stripe), static_cast<BYTE>(250 - 30 * stripe), static_cast<BYTE>(rightHalf ? 220 : 35) };
    }

    void PutUInt16(std::vector<BYTE>& data, size_t offset, uint16_t value)
    {
        data[offset] = static_cast<BYTE>(value & 0xFF);
        data[offset + 1] = static_cast<BYTE>(value >> 8);
    }

    void PutUInt32(std::vector<BYTE>& data, size_t offset, uint32_t value)
    {
        for (int i = 0; i < 4; ++i)
        {
            data[offset + i] = static_cast<BYTE>((value >> (8 * i)) & 0xFF);
        }
    }

    // Bottom-up 32bpp BI_RGB BMP of exactly totalSize bytes; the bytes not needed by the headers and pixels
    // become a gap between the headers and the pixel data (bfOffBits).
    std::vector<BYTE> MakeStripedBmp(uint32_t width, uint32_t height, uint32_t stripes, uint32_t totalSize)
    {
        const uint32_t rowBytes = width * 4;
        const uint32_t pixelBytes = rowBytes * height;
        VERIFY_IS_TRUE(totalSize >= c_bmpHeaderSize + pixelBytes);
        const uint32_t pixelOffset = totalSize - pixelBytes;

        std::vector<BYTE> data(totalSize, 0);
        data[0] = 'B';
        data[1] = 'M';
        PutUInt32(data, 2, totalSize);
        PutUInt32(data, 10, pixelOffset);
        PutUInt32(data, 14, 40);
        PutUInt32(data, 18, width);
        PutUInt32(data, 22, height);
        PutUInt16(data, 26, 1);
        PutUInt16(data, 28, 32);
        PutUInt32(data, 30, 0 /* BI_RGB */);
        PutUInt32(data, 34, pixelBytes);
        PutUInt32(data, 38, 2835);
        PutUInt32(data, 42, 2835);

        std::vector<std::vector<BYTE>> stripeRows(stripes, std::vector<BYTE>(rowBytes));
        for (uint32_t s = 0; s < stripes; ++s)
        {
            for (uint32_t x = 0; x < width; ++x)
            {
                const StripeColor color = GetStripeColor(s, x >= width / 2);
                BYTE* pixel = &stripeRows[s][x * 4];
                pixel[0] = color.b;
                pixel[1] = color.g;
                pixel[2] = color.r;
                pixel[3] = 0xFF;
            }
        }

        for (uint32_t fileRow = 0; fileRow < height; ++fileRow)
        {
            const uint32_t topRow = height - 1 - fileRow;
            const uint32_t stripe = static_cast<uint32_t>((static_cast<uint64_t>(topRow) * stripes) / height);
            memcpy(&data[pixelOffset + static_cast<size_t>(fileRow) * rowBytes], stripeRows[stripe].data(), rowBytes);
        }
        return data;
    }

    std::wstring MakeUniqueToken()
    {
        static std::atomic<int> counter{ 0 };
        return std::to_wstring(GetCurrentProcessId()) + L"_" + std::to_wstring(GetTickCount64()) + L"_" + std::to_wstring(++counter);
    }

    // The path is appended to files (whose owner deletes them) as soon as the file exists, so a failed write does not
    // leave it behind.
    std::wstring WriteTempFile(const std::vector<BYTE>& data, std::vector<std::wstring>& files)
    {
        wchar_t tempDir[MAX_PATH + 1] = {};
        VERIFY_IS_TRUE(GetTempPathW(ARRAYSIZE(tempDir), tempDir) > 0);
        std::wstring path = std::wstring(tempDir) + L"MuxLargeImage_" + MakeUniqueToken() + L".bmp";

        wil::unique_hfile file(CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr));
        VERIFY_IS_TRUE(file.is_valid());
        files.push_back(path);
        DWORD written = 0;
        VERIFY_IS_TRUE(!!WriteFile(file.get(), data.data(), static_cast<DWORD>(data.size()), &written, nullptr));
        VERIFY_ARE_EQUAL(static_cast<DWORD>(data.size()), written);
        return path;
    }

    struct LoadOutcome
    {
        bool signaled = false;
        bool opened = false;
        bool failed = false;
        int pixelWidth = 0;
        int pixelHeight = 0;
        int progressEvents = 0;
        int lastProgress = -1;
        int rtbWidth = 0;
        int rtbHeight = 0;
        std::vector<BYTE> pixels;
    };

    struct HandlerState
    {
        std::atomic<bool> opened{ false };
        std::atomic<bool> failed{ false };
        std::atomic<int> progressEvents{ 0 };
        std::atomic<int> lastProgress{ -1 };
    };

    // Shows uri in a (displayWidth x displayHeight) Image in the live tree, waits for ImageOpened/ImageFailed and
    // captures the rendered Image with a RenderTargetBitmap. The Image is removed from the tree before returning.
    LoadOutcome LoadAndCapture(Grid^ root, Uri^ uri, double displayWidth, double displayHeight)
    {
        LoadOutcome outcome;
        auto state = std::make_shared<HandlerState>();
        auto doneEvent = std::make_shared<Event>();
        auto openedRegistration = CreateSafeEventRegistration(BitmapImage, ImageOpened);
        auto failedRegistration = CreateSafeEventRegistration(BitmapImage, ImageFailed);
        auto progressRegistration = CreateSafeEventRegistration(BitmapImage, DownloadProgress);
        Microsoft::UI::Xaml::Controls::Image^ image = nullptr;
        BitmapImage^ bitmap = nullptr;

        auto removeImage = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    if (image)
                    {
                        image->Source = nullptr;
                        unsigned int index = 0;
                        if (root->Children->IndexOf(image, &index))
                        {
                            root->Children->RemoveAt(index);
                        }
                    }
                    image = nullptr;
                    bitmap = nullptr;
                });
                TestServices::WindowHelper->WaitForIdle();
            }
            catch (...)
            {
                LOG_OUTPUT(L"Removing the image failed.");
            }
        });

        RunOnUIThread([&]()
        {
            image = ref new Microsoft::UI::Xaml::Controls::Image();
            image->Width = displayWidth;
            image->Height = displayHeight;
            image->Stretch = Stretch::Fill;
            image->HorizontalAlignment = HorizontalAlignment::Left;
            image->VerticalAlignment = VerticalAlignment::Top;
            root->Children->Append(image);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            bitmap = ref new BitmapImage();
            openedRegistration.Attach(bitmap, ref new RoutedEventHandler([state, doneEvent](Platform::Object^, RoutedEventArgs^)
            {
                state->opened = true;
                doneEvent->Set();
            }));
            failedRegistration.Attach(bitmap, ref new ExceptionRoutedEventHandler([state, doneEvent](Platform::Object^, ExceptionRoutedEventArgs^ args)
            {
                LOG_OUTPUT(L"ImageFailed: %s", args->ErrorMessage ? args->ErrorMessage->Data() : L"");
                state->failed = true;
                doneEvent->Set();
            }));
            progressRegistration.Attach(bitmap, ref new DownloadProgressEventHandler([state](Platform::Object^, DownloadProgressEventArgs^ args)
            {
                ++state->progressEvents;
                state->lastProgress = args->Progress;
            }));
            image->Source = bitmap;
            bitmap->UriSource = uri;
        });

        outcome.signaled = doneEvent->WaitForNoThrow(std::chrono::milliseconds(30000));
        TestServices::WindowHelper->WaitForIdle();
        outcome.opened = state->opened;
        outcome.failed = state->failed;
        outcome.progressEvents = state->progressEvents;
        outcome.lastProgress = state->lastProgress;
        LOG_OUTPUT(L"%s: signaled=%d opened=%d failed=%d progressEvents=%d lastProgress=%d", uri->AbsoluteUri->Data(),
            outcome.signaled, outcome.opened, outcome.failed, outcome.progressEvents, outcome.lastProgress);
        if (!outcome.opened || outcome.failed)
        {
            return outcome;
        }

        RunOnUIThread([&]()
        {
            outcome.pixelWidth = bitmap->PixelWidth;
            outcome.pixelHeight = bitmap->PixelHeight;
        });

        // Decode and present are asynchronous: capture until the center pixel is opaque, for at most 3 s.
        const auto centerIsOpaque = [](const RenderCaptureResult& result)
        {
            const size_t center = (static_cast<size_t>(result.height / 2) * result.width + result.width / 2) * 4;
            return result.width > 0 && result.height > 0 && center + 3 < result.bgra.size() && result.bgra[center + 3] == 0xFF;
        };
        RenderCaptureResult capture;
        bool captured = false;
        const ULONGLONG captureStart = GetTickCount64();
        for (;;)
        {
            captured = TryCaptureElement(image, &capture);
            if (!captured || FAILED(capture.hr) || centerIsOpaque(capture) || GetTickCount64() - captureStart >= 3000)
            {
                break;
            }
            Sleep(50);
        }
        if (captured)
        {
            if (SUCCEEDED(capture.hr))
            {
                outcome.rtbWidth = capture.width;
                outcome.rtbHeight = capture.height;
                outcome.pixels = std::move(capture.bgra);
            }
            else
            {
                LOG_OUTPUT(L"RenderTargetBitmap capture failed with 0x%08x.", capture.hr);
            }
        }
        return outcome;
    }

    void VerifyOpenedWithStripes(const LoadOutcome& outcome, int width, int height, uint32_t stripes)
    {
        VERIFY_IS_TRUE(outcome.signaled, L"ImageOpened or ImageFailed is raised");
        VERIFY_IS_FALSE(outcome.failed, L"ImageFailed is not raised");
        VERIFY_IS_TRUE(outcome.opened, L"ImageOpened is raised");
        VERIFY_ARE_EQUAL(width, outcome.pixelWidth);
        VERIFY_ARE_EQUAL(height, outcome.pixelHeight);

        VERIFY_IS_TRUE(outcome.rtbWidth > 0 && outcome.rtbHeight > 0);
        VERIFY_ARE_EQUAL(static_cast<size_t>(outcome.rtbWidth) * outcome.rtbHeight * 4, outcome.pixels.size());
        if (outcome.pixels.size() != static_cast<size_t>(outcome.rtbWidth) * outcome.rtbHeight * 4)
        {
            return;
        }

        for (uint32_t s = 0; s < stripes; ++s)
        {
            for (bool rightHalf : { false, true })
            {
                const int x = static_cast<int>(outcome.rtbWidth * (rightHalf ? 0.75 : 0.25));
                const int y = static_cast<int>(outcome.rtbHeight * (s + 0.5) / stripes);
                VERIFY_IS_TRUE(x >= 0 && x < outcome.rtbWidth && y >= 0 && y < outcome.rtbHeight);
                const size_t index = (static_cast<size_t>(y) * outcome.rtbWidth + x) * 4;
                VERIFY_IS_TRUE(index + 3 < outcome.pixels.size());
                const BYTE* pixel = &outcome.pixels[index];
                const StripeColor expected = GetStripeColor(s, rightHalf);
                LOG_OUTPUT(L"Stripe %u %s half at (%d,%d): BGRA %d,%d,%d,%d expected %d,%d,%d,255", s, rightHalf ? L"right" : L"left", x, y,
                    pixel[0], pixel[1], pixel[2], pixel[3], expected.b, expected.g, expected.r);
                VERIFY_IS_TRUE(abs(pixel[0] - expected.b) <= c_colorTolerance);
                VERIFY_IS_TRUE(abs(pixel[1] - expected.g) <= c_colorTolerance);
                VERIFY_IS_TRUE(abs(pixel[2] - expected.r) <= c_colorTolerance);
                VERIFY_ARE_EQUAL(255, static_cast<int>(pixel[3]));
            }
        }
    }

    // Every captured pixel at least c_margin px away from the image edges, the stripe edges and the vertical center
    // has its stripe color, so local damage anywhere in the downloaded pixel data is detected.
    void VerifyAllStripePixels(const LoadOutcome& outcome, uint32_t stripes)
    {
        constexpr int c_margin = 3;
        const int w = outcome.rtbWidth;
        const int h = outcome.rtbHeight;
        if (w <= 2 * c_margin || h <= 2 * c_margin || outcome.pixels.size() != static_cast<size_t>(w) * h * 4)
        {
            VERIFY_FAIL(L"No usable capture to scan.");
            return;
        }

        int checked = 0;
        int mismatches = 0;
        for (int y = c_margin; y < h - c_margin; ++y)
        {
            const double stripePos = (y + 0.5) * stripes / h;
            const uint32_t s = static_cast<uint32_t>(stripePos);
            const double frac = stripePos - s;
            if (s >= stripes || (std::min)(frac, 1.0 - frac) * h / stripes < c_margin)
            {
                continue;
            }
            for (int x = c_margin; x < w - c_margin; ++x)
            {
                const double fromCenter = x + 0.5 - w / 2.0;
                if (std::fabs(fromCenter) < c_margin)
                {
                    continue;
                }
                const BYTE* pixel = &outcome.pixels[(static_cast<size_t>(y) * w + x) * 4];
                const StripeColor expected = GetStripeColor(s, fromCenter > 0);
                ++checked;
                if (abs(pixel[0] - expected.b) > c_colorTolerance || abs(pixel[1] - expected.g) > c_colorTolerance ||
                    abs(pixel[2] - expected.r) > c_colorTolerance || pixel[3] != 255)
                {
                    if (++mismatches <= 5)
                    {
                        LOG_OUTPUT(L"Pixel (%d,%d): BGRA %d,%d,%d,%d expected %d,%d,%d,255", x, y, pixel[0], pixel[1], pixel[2], pixel[3],
                            expected.b, expected.g, expected.r);
                    }
                }
            }
        }
        LOG_OUTPUT(L"Scanned %d pixels, %d mismatches.", checked, mismatches);
        VERIFY_IS_TRUE(checked > w * h / 2);
        VERIFY_ARE_EQUAL(0, mismatches);
    }

    Grid^ CreateRoot()
    {
        Grid^ root = nullptr;
        RunOnUIThread([&]()
        {
            root = ref new Grid();
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        return root;
    }

    struct HttpResponse
    {
        std::string head;
        std::shared_ptr<const std::vector<BYTE>> body;
        size_t firstPieceSize;
    };

    struct LoopbackServer
    {
        SOCKET listenSocket = INVALID_SOCKET;
        std::map<std::string, HttpResponse> responses;
        std::map<std::string, std::atomic<int>> requestCounts;
        std::atomic<bool> stop{ false };
    };

    bool SendAll(SOCKET socket, const char* data, size_t size, const std::atomic<bool>& stop)
    {
        while (size > 0 && !stop)
        {
            const int sent = send(socket, data, static_cast<int>((std::min)(size, static_cast<size_t>(65536))), 0);
            if (sent <= 0)
            {
                return false;
            }
            data += sent;
            size -= sent;
        }
        return size == 0;
    }

    void ServeConnection(SOCKET socket, LoopbackServer& server)
    {
        const DWORD timeoutMs = 5000;
        setsockopt(socket, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs));
        setsockopt(socket, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs));

        std::string request;
        char buffer[4096];
        while (request.find("\r\n\r\n") == std::string::npos && request.size() < 16384)
        {
            const int received = recv(socket, buffer, sizeof(buffer), 0);
            if (received <= 0)
            {
                return;
            }
            request.append(buffer, received);
        }

        // Request line: "GET /path?query HTTP/1.1"
        const size_t targetStart = request.find(' ');
        const size_t targetEnd = (targetStart == std::string::npos) ? std::string::npos : request.find(' ', targetStart + 1);
        std::string path = (targetEnd == std::string::npos) ? std::string() : request.substr(targetStart + 1, targetEnd - targetStart - 1);
        path = path.substr(0, path.find('?'));

        auto response = server.responses.find(path);
        if (response == server.responses.end())
        {
            const std::string notFound = "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
            SendAll(socket, notFound.data(), notFound.size(), server.stop);
            return;
        }
        // Keys are inserted before the server thread starts; lookups never modify the map.
        ++server.requestCounts.at(path);

        const std::vector<BYTE>& body = *response->second.body;
        const size_t firstPiece = (std::min)(response->second.firstPieceSize, body.size());
        if (SendAll(socket, response->second.head.data(), response->second.head.size(), server.stop) &&
            SendAll(socket, reinterpret_cast<const char*>(body.data()), firstPiece, server.stop))
        {
            // Delay the rest so the client receives the body in separate notifications.
            for (int i = 0; i < 8 && !server.stop; ++i)
            {
                Sleep(50);
            }
            SendAll(socket, reinterpret_cast<const char*>(body.data()) + firstPiece, body.size() - firstPiece, server.stop);
        }

        shutdown(socket, 1 /* SD_SEND */);
        while (recv(socket, buffer, sizeof(buffer), 0) > 0)
        {
        }
    }

    // Owns the listening socket; serves one connection at a time until stop is set or 120 s elapsed.
    void RunServer(std::shared_ptr<LoopbackServer> server)
    {
        const ULONGLONG deadline = GetTickCount64() + 120000;
        while (!server->stop && GetTickCount64() < deadline)
        {
            fd_set readSet;
            FD_ZERO(&readSet);
            FD_SET(server->listenSocket, &readSet);
            timeval timeout = { 0, 200000 };
            const int ready = select(0, &readSet, nullptr, nullptr, &timeout);
            if (ready == SOCKET_ERROR)
            {
                break;
            }
            if (ready == 0)
            {
                continue;
            }
            SOCKET client = accept(server->listenSocket, nullptr, nullptr);
            if (client != INVALID_SOCKET)
            {
                ServeConnection(client, *server);
                closesocket(client);
            }
        }
        closesocket(server->listenSocket);
        server->listenSocket = INVALID_SOCKET;
    }
}

bool LargeImageDownloadCoverageIntegrationTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool LargeImageDownloadCoverageIntegrationTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool LargeImageDownloadCoverageIntegrationTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void LargeImageDownloadCoverageIntegrationTests::VerifyLargeFileUriBitmapImageDecodesExactly()
{
    TestCleanupWrapper cleanup;

    std::vector<std::wstring> files;
    auto deleteFiles = wil::scope_exit([&files]()
    {
        for (const auto& file : files)
        {
            if (!DeleteFileW(file.c_str()))
            {
                LOG_OUTPUT(L"Could not delete %s (%u).", file.c_str(), GetLastError());
            }
        }
    });

    struct FileCase { const wchar_t* name; uint32_t width; uint32_t height; uint32_t totalSize; double displayWidth; double displayHeight; };
    const uint32_t stripes = 8;
    const FileCase cases[] =
    {
        // Larger than one mapping step, so the download buffer must grow its file mapping while writing.
        { L"2400x2200 (21,120,054 bytes)", 2400, 2200, c_bmpHeaderSize + 2400 * 2200 * 4, 240, 220 },
        // One byte below and exactly at the size from which downloads are buffered in a mapped file.
        { L"1600x1599 (10,239,999 bytes)", 1600, 1599, c_mediaStreamMinSize - 1, 160, 160 },
        { L"1600x1599 (10,240,000 bytes)", 1600, 1599, c_mediaStreamMinSize, 160, 160 },
        { L"16x32 (4,095 bytes)", 16, 32, 4095, 64, 128 },
        { L"16x32 (4,096 bytes)", 16, 32, 4096, 64, 128 },
        { L"16x32 (4,097 bytes)", 16, 32, 4097, 64, 128 },
        { L"16x32 (65,535 bytes)", 16, 32, 65535, 64, 128 },
        { L"16x32 (65,536 bytes)", 16, 32, 65536, 64, 128 },
        { L"16x32 (65,537 bytes)", 16, 32, 65537, 64, 128 },
    };
    VERIFY_IS_TRUE(cases[0].totalSize > c_mappingGrowSize);

    Grid^ root = CreateRoot();

    for (const auto& fileCase : cases)
    {
        LOG_OUTPUT(L"> Loading %s through a file URI.", fileCase.name);
        std::wstring path;
        {
            const std::vector<BYTE> data = MakeStripedBmp(fileCase.width, fileCase.height, stripes, fileCase.totalSize);
            VERIFY_ARE_EQUAL(static_cast<size_t>(fileCase.totalSize), data.size());
            path = WriteTempFile(data, files);
        }

        auto uri = ref new Uri(ref new Platform::String(path.c_str()));
        VERIFY_ARE_EQUAL(0, _wcsicmp(L"file", uri->SchemeName->Data()));

        const LoadOutcome outcome = LoadAndCapture(root, uri, fileCase.displayWidth, fileCase.displayHeight);
        VerifyOpenedWithStripes(outcome, static_cast<int>(fileCase.width), static_cast<int>(fileCase.height), stripes);
    }

    RunOnUIThread([&]()
    {
        TestServices::WindowHelper->WindowContent = nullptr;
        root = nullptr;
    });
    TestServices::WindowHelper->WaitForIdle();
}

void LargeImageDownloadCoverageIntegrationTests::VerifyLoopbackHttpImageDownloadPieces()
{
    TestCleanupWrapper cleanup;

    WSADATA wsaData = {};
    VERIFY_ARE_EQUAL(0, WSAStartup(MAKEWORD(2, 2), &wsaData));
    auto server = std::make_shared<LoopbackServer>();
    std::thread serverThread;
    auto stopServer = wil::scope_exit([&]()
    {
        server->stop = true;
        if (serverThread.joinable())
        {
            serverThread.join();
        }
        else if (server->listenSocket != INVALID_SOCKET)
        {
            closesocket(server->listenSocket);
        }
        WSACleanup();
    });

    server->listenSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    VERIFY_IS_TRUE(server->listenSocket != INVALID_SOCKET);
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = 0;
    VERIFY_ARE_EQUAL(0, bind(server->listenSocket, reinterpret_cast<sockaddr*>(&address), sizeof(address)));
    int addressLength = sizeof(address);
    VERIFY_ARE_EQUAL(0, getsockname(server->listenSocket, reinterpret_cast<sockaddr*>(&address), &addressLength));
    VERIFY_ARE_EQUAL(0, listen(server->listenSocket, 4));
    const unsigned int port = ntohs(address.sin_port);
    LOG_OUTPUT(L"Loopback server listens on port %u.", port);

    // 4097 bytes: one full 4096-byte read, then a single trailing byte after a delay.
    const uint32_t smallStripes = 4;
    std::shared_ptr<const std::vector<BYTE>> smallBody = std::make_shared<std::vector<BYTE>>(MakeStripedBmp(16, 63, smallStripes, 4097));
    const uint32_t largeStripes = 8;
    std::shared_ptr<const std::vector<BYTE>> largeBody = std::make_shared<std::vector<BYTE>>(MakeStripedBmp(1600, 1599, largeStripes, c_mediaStreamMinSize));

    const std::string commonHeaders = "Content-Type: image/bmp\r\nCache-Control: no-store\r\n";
    server->responses["/nolength.bmp"] = { "HTTP/1.1 200 OK\r\n" + commonHeaders + "Connection: close\r\n\r\n", smallBody, 4096 };
    server->responses["/length.bmp"] = { "HTTP/1.1 200 OK\r\n" + commonHeaders + "Content-Length: 4097\r\nConnection: close\r\n\r\n", smallBody, 4096 };
    server->responses["/http10.bmp"] = { "HTTP/1.0 200 OK\r\n" + commonHeaders + "Content-Length: " + std::to_string(c_mediaStreamMinSize) + "\r\n\r\n", largeBody, 65536 };

    // Larger than one mapping step and announced by Content-Length, so it is buffered in a file mapping viewed in 512 KiB pieces.
    // The client copies the body in 4096-byte reads; a first piece of 100000 bytes (not a multiple of 4096) makes the later
    // reads start misaligned, so reads straddle the 512 KiB view boundaries and the 20 MiB mapping step.
    const uint32_t hugeSize = c_bmpHeaderSize + 2400 * 2200 * 4;
    VERIFY_IS_TRUE(hugeSize > c_mappingGrowSize);
    std::shared_ptr<const std::vector<BYTE>> hugeBody = std::make_shared<std::vector<BYTE>>(MakeStripedBmp(2400, 2200, largeStripes, hugeSize));
    server->responses["/misaligned.bmp"] = { "HTTP/1.1 200 OK\r\n" + commonHeaders + "Content-Length: " + std::to_string(hugeSize) + "\r\nConnection: close\r\n\r\n", hugeBody, 100000 };
    for (const auto& response : server->responses)
    {
        server->requestCounts[response.first] = 0;
    }
    serverThread = std::thread([server]() { RunServer(server); });

    // The server sends firstPieceSize bytes of the body, then the rest 400 ms later. With a Content-Length, DownloadProgress
    // (raised only when the percentage grows) reports the first piece before the end, so it is raised at least twice.
    // Without one, the percentage is unknown until the body is complete, so only the final 100 is reported.
    struct HttpCase { const char* path; uint32_t width; uint32_t height; uint32_t stripes; double displayWidth; double displayHeight; bool scanAllPixels; bool hasContentLength; };
    const HttpCase cases[] =
    {
        { "/nolength.bmp", 16, 63, smallStripes, 64, 252, false, false },
        { "/length.bmp", 16, 63, smallStripes, 64, 252, false, true },
        { "/http10.bmp", 1600, 1599, largeStripes, 160, 160, false, true },
        { "/misaligned.bmp", 2400, 2200, largeStripes, 240, 220, true, true },
    };

    Grid^ root = CreateRoot();

    for (const auto& httpCase : cases)
    {
        std::wstring path(httpCase.path, httpCase.path + strlen(httpCase.path));
        std::wstring url = L"http://127.0.0.1:" + std::to_wstring(port) + path + L"?u=" + MakeUniqueToken();
        LOG_OUTPUT(L"> Downloading %s", url.c_str());
        auto uri = ref new Uri(ref new Platform::String(url.c_str()));

        const LoadOutcome outcome = LoadAndCapture(root, uri, httpCase.displayWidth, httpCase.displayHeight);
        const int requests = server->requestCounts.at(httpCase.path).load();
        LOG_OUTPUT(L"The loopback server answered %d request(s) for this path.", requests);
        VERIFY_IS_TRUE(requests >= 1, L"The image is requested from the loopback server");
        VerifyOpenedWithStripes(outcome, static_cast<int>(httpCase.width), static_cast<int>(httpCase.height), httpCase.stripes);
        VERIFY_ARE_EQUAL(100, outcome.lastProgress);
        if (httpCase.hasContentLength)
        {
            VERIFY_IS_TRUE(outcome.progressEvents >= 2, L"The first piece is reported before the rest of the body arrives");
        }
        else
        {
            VERIFY_IS_TRUE(outcome.progressEvents >= 1);
        }
        if (httpCase.scanAllPixels && outcome.opened)
        {
            VerifyAllStripePixels(outcome, httpCase.stripes);
        }
    }

    RunOnUIThread([&]()
    {
        TestServices::WindowHelper->WindowContent = nullptr;
        root = nullptr;
    });
    TestServices::WindowHelper->WaitForIdle();
}

} } } } } }
