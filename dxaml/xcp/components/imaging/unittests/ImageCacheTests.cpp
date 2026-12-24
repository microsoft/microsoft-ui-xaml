// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "ImageCacheTests.h"
#include "ImageTestHelper.h"
#include <CoInitHelper.h>

#include <ImageCache.h>
#include <ImageDecodeParams.h>
#include <ImageTaskDispatcher.h>
#include <OfferableSoftwareBitmap.h>
#include <imaginginterfaces.h>
#include <PixelFormat.h>

using namespace ::Windows::UI::Xaml::Tests::Foundation::Imaging;
using namespace ImageTestHelper;

namespace
{
    struct ImageAvailableTestCallback : public CXcpObjectBase<IImageAvailableCallback>
    {
        bool callbackCalled = false;

        std::function<HRESULT(IImageAvailableResponse*)> onImageAvailable;
        _Check_return_ HRESULT OnImageAvailable(_In_ IImageAvailableResponse* response) override
        {
            callbackCalled = true;
            return onImageAvailable ? onImageAvailable(response) : S_OK;
        }
    };
}

static void WaitForDefault(_In_ IPALExecuteOnUIThread *executeOnUIThread, ImageAvailableTestCallback *cb1, ImageAvailableTestCallback *cb2 = nullptr)
{
    cb1->callbackCalled = false;
    if (cb2 != nullptr)
    {
        cb2->callbackCalled = false;
    }

    // TODO: Use event based waiting instead of polling. Current values 500*10 are chosen to limit the wait
    //       time to 5 seconds similar to Tests::Common::Event::WaitForDefault
    for(int i = 0; i < 500; ++i)
    {
        HRESULT executeHR = executeOnUIThread->Execute();
        if (FAILED(executeHR)) // to avoid noise in output
        {
            VERIFY_SUCCEEDED(executeHR);
        }

        if (!cb1->callbackCalled ||
            (cb2 && !cb2->callbackCalled))
        {
            Sleep(10);
            continue;
        }

        return; // all callbacks were called
    }
    WEX::Common::Throw::Exception(E_FAIL, L"Timed out or failed to wait for the event");
}

// Fills ops with idle requests that each own a decoder. The last one is the first in ImageCache's m_decodingRequests.
//
// Requests with equal decode params share a decoder only while its decode is in progress. A worker thread can finish a
// small decode before ProcessDecodeRequests gets to the next request, which then gets a decoder of its own. So tests that
// need to know which request owns the decoder can't just queue equal requests. Here every request has its own size, so
// ownership doesn't depend on timing, and each request gets exactly one response.
static void MakeRequestsWithDecoders(
    _In_ ImageCache* imageCache,
    _In_ ImageTaskDispatcher* dispatcher,
    std::initializer_list<xref_ptr<IAbortableImageOperation>*> ops)
{
    std::vector<xref_ptr<ImageAvailableTestCallback>> callbacks;
    unsigned int size = 64; // Not a size the tests use.
    for (auto op : ops)
    {
        auto callback = make_xref<ImageAvailableTestCallback>();
        callback->onImageAvailable = [](IImageAvailableResponse* response)
        {
            VERIFY_SUCCEEDED(response->GetDecodingResult());
            return S_OK;
        };
        auto decodeParams = make_xref<ImageDecodeParams>(
            pixelColor32bpp_A8R8G8B8,
            size,
            size,
            false /* isLoadedImageSurface */,
            0 /* imageId */,
            xstring_ptr::EmptyString());
        VERIFY_SUCCEEDED(imageCache->GetImage(decodeParams, callback, *op));
        callbacks.push_back(callback);
        ++size;
    }

    for (auto& callback : callbacks)
    {
        if (!callback->callbackCalled)
        {
            WaitForDefault(dispatcher, callback);
        }
    }
    for (auto op : ops)
    {
        VERIFY_IS_TRUE((*op)->HasDecoder());
    }
}

// Makes op wait for a decode with decodeParams without owning a decoder, as if it had joined another request's decode.
static void WaitWithoutDecoder(
    IAbortableImageOperation* op,
    const xref_ptr<ImageAvailableTestCallback>& callback,
    const xref_ptr<ImageDecodeParams>& decodeParams)
{
    op->DisconnectImageOperation(); // Drops the decoder. New decode params put the request back in use.
    VERIFY_SUCCEEDED(op->SetDecodeParams(callback, decodeParams));
    VERIFY_IS_FALSE(op->HasDecoder());
}

bool ImageCacheTests::TestSetup()
{
    CoInitHelper::EnsureCoInitialized();
    m_dispatcher = make_xref<ImageTaskDispatcher>(nullptr /* core */);
    m_decodeParams16x16 = make_xref<ImageDecodeParams>(pixelColor32bpp_A8R8G8B8, 16, 16, false /* isLoadedImageSurface */, 0 /* imageId */, xstring_ptr::EmptyString());
    return true;
}

bool ImageCacheTests::TestCleanup()
{
    m_dispatcher.reset();
    m_decodeParams16x16.reset();
    return true;
}

xref_ptr<ImageCache> ImageCacheTests::MakeImageCache()
{
    auto imageCache = make_xref<ImageCache>(
        xstring_ptr::NullString() /* strCacheKey */,
        xstring_ptr::NullString() /* strUri */,
        nullptr /* absoluteUri */,
        false /* isSvg */,
        nullptr /* core */,
        m_dispatcher,
        true /* ignoreNetworkCache */,
        nullptr /* invalidateCallback */);

    auto fileName = GetImageResourcesPath() + L"Smiley.bmp";
    auto encodedImageData = GetFileEncodedData(fileName);

    imageCache->SetEncodedImageData(encodedImageData);

    return imageCache;
}

void ImageCacheTests::DecodeOne()
{
    xref_ptr<ImageCache> imageCache = MakeImageCache();

    auto callback = make_xref<ImageAvailableTestCallback>();
    callback->onImageAvailable = [&](IImageAvailableResponse *response)
    {
        VERIFY_SUCCEEDED(response->GetDecodingResult());
        return S_OK;
    };

    xref_ptr<IAbortableImageOperation> abortableImageOperation;
    VERIFY_SUCCEEDED(imageCache->GetImage(m_decodeParams16x16, callback, abortableImageOperation));

    WaitForDefault(m_dispatcher, callback);
}

void ImageCacheTests::DecodeTwo()
{
    xref_ptr<ImageCache> imageCache = MakeImageCache();

    // first
    xref_ptr<IAbortableImageOperation> abortableImageOperation1;
    auto callback1 = make_xref<ImageAvailableTestCallback>();
    callback1->onImageAvailable = [&](IImageAvailableResponse *response)
    {
        VERIFY_SUCCEEDED(response->GetDecodingResult());
        return S_OK;
    };
    VERIFY_SUCCEEDED(imageCache->GetImage(m_decodeParams16x16, callback1, abortableImageOperation1));

    // second
    xref_ptr<IAbortableImageOperation> abortableImageOperation2;
    auto callback2 = make_xref<ImageAvailableTestCallback>();
    callback2->onImageAvailable = [&](IImageAvailableResponse *response)
    {
        VERIFY_SUCCEEDED(response->GetDecodingResult());
        return S_OK;
    };
    VERIFY_SUCCEEDED(imageCache->GetImage(m_decodeParams16x16, callback2, abortableImageOperation2));

    // wait both
    WaitForDefault(m_dispatcher, callback1, callback2);
}

void ImageCacheTests::DecodeTwoCancelFirst()
{
    xref_ptr<ImageCache> imageCache = MakeImageCache();

    // first
    xref_ptr<IAbortableImageOperation> abortableImageOperation1;
    auto callback1 = make_xref<ImageAvailableTestCallback>();
    callback1->onImageAvailable = [&](IImageAvailableResponse *response)
    {
        VERIFY_SUCCEEDED(E_FAIL, L"Released request should not call the callback");
        return S_OK;
    };
    VERIFY_SUCCEEDED(imageCache->GetImage(m_decodeParams16x16, callback1, abortableImageOperation1));

    // second
    xref_ptr<IAbortableImageOperation> abortableImageOperation2;
    auto callback2 = make_xref<ImageAvailableTestCallback>();
    callback2->onImageAvailable = [&](IImageAvailableResponse *response)
    {
        VERIFY_SUCCEEDED(response->GetDecodingResult());
        return S_OK;
    };
    VERIFY_SUCCEEDED(imageCache->GetImage(m_decodeParams16x16, callback2, abortableImageOperation2));

    // cancel first
    abortableImageOperation1.reset();

    // wait second
    WaitForDefault(m_dispatcher, callback2);

    VERIFY_IS_FALSE(callback1->callbackCalled);
}

void ImageCacheTests::ReleaseRequestInCallback()
{
    xref_ptr<ImageCache> imageCache = MakeImageCache();

    // first
    xref_ptr<IAbortableImageOperation> abortableImageOperation1;
    auto callback1 = make_xref<ImageAvailableTestCallback>();
    callback1->onImageAvailable = [&](IImageAvailableResponse *response)
    {
        abortableImageOperation1.reset();
        return S_OK;
    };
    VERIFY_SUCCEEDED(imageCache->GetImage(m_decodeParams16x16, callback1, abortableImageOperation1));

    // second
    xref_ptr<IAbortableImageOperation> abortableImageOperation2;
    auto callback2 = make_xref<ImageAvailableTestCallback>();
    callback2->onImageAvailable = [&](IImageAvailableResponse *response)
    {
        abortableImageOperation2.reset();
        return S_OK;
    };
    VERIFY_SUCCEEDED(imageCache->GetImage(m_decodeParams16x16, callback2, abortableImageOperation2));

    // wait all
    WaitForDefault(m_dispatcher, callback1, callback2);
}

void ImageCacheTests::RedecodeOtherRelease()
{
    xref_ptr<ImageCache> imageCache = MakeImageCache();

    {
        // first
        xref_ptr<IAbortableImageOperation> abortableImageOperation1;
        auto callback1 = make_xref<ImageAvailableTestCallback>();
        VERIFY_SUCCEEDED(imageCache->GetImage(m_decodeParams16x16, callback1, abortableImageOperation1));

        // second
        xref_ptr<IAbortableImageOperation> abortableImageOperation2;
        auto callback2 = make_xref<ImageAvailableTestCallback>();
        VERIFY_SUCCEEDED(imageCache->GetImage(m_decodeParams16x16, callback2, abortableImageOperation2));

        // wait both
        WaitForDefault(m_dispatcher, callback1, callback2);

        // release first
        abortableImageOperation1.reset();

        // repeat second
        VERIFY_SUCCEEDED(abortableImageOperation2->SetDecodeParams(callback2, m_decodeParams16x16));
        WaitForDefault(m_dispatcher, callback2);
    }

    // ...and in reverse order
    {
        // first
        xref_ptr<IAbortableImageOperation> abortableImageOperation1;
        auto callback1 = make_xref<ImageAvailableTestCallback>();
        VERIFY_SUCCEEDED(imageCache->GetImage(m_decodeParams16x16, callback1, abortableImageOperation1));

        // second
        xref_ptr<IAbortableImageOperation> abortableImageOperation2;
        auto callback2 = make_xref<ImageAvailableTestCallback>();
        VERIFY_SUCCEEDED(imageCache->GetImage(m_decodeParams16x16, callback2, abortableImageOperation2));

        // wait both
        WaitForDefault(m_dispatcher, callback1, callback2);

        // release second
        abortableImageOperation2.reset();

        // repeat first
        VERIFY_SUCCEEDED(abortableImageOperation1->SetDecodeParams(callback1, m_decodeParams16x16));
        WaitForDefault(m_dispatcher, callback1);
    }
}

void ImageCacheTests::RedecodeOtherDisconnect()
{
    xref_ptr<ImageCache> imageCache = MakeImageCache();

    {
        // first
        xref_ptr<IAbortableImageOperation> abortableImageOperation1;
        auto callback1 = make_xref<ImageAvailableTestCallback>();
        VERIFY_SUCCEEDED(imageCache->GetImage(m_decodeParams16x16, callback1, abortableImageOperation1));

        // second
        xref_ptr<IAbortableImageOperation> abortableImageOperation2;
        auto callback2 = make_xref<ImageAvailableTestCallback>();
        VERIFY_SUCCEEDED(imageCache->GetImage(m_decodeParams16x16, callback2, abortableImageOperation2));

        // wait both
        WaitForDefault(m_dispatcher, callback1, callback2);

        // disconnect first
        abortableImageOperation1->DisconnectImageOperation();

        // repeat second
        VERIFY_SUCCEEDED(abortableImageOperation2->SetDecodeParams(callback2, m_decodeParams16x16));
        WaitForDefault(m_dispatcher, callback2);
    }

    // ...and in reverse order
    {
        // first
        xref_ptr<IAbortableImageOperation> abortableImageOperation1;
        auto callback1 = make_xref<ImageAvailableTestCallback>();
        VERIFY_SUCCEEDED(imageCache->GetImage(m_decodeParams16x16, callback1, abortableImageOperation1));

        // second
        xref_ptr<IAbortableImageOperation> abortableImageOperation2;
        auto callback2 = make_xref<ImageAvailableTestCallback>();
        VERIFY_SUCCEEDED(imageCache->GetImage(m_decodeParams16x16, callback2, abortableImageOperation2));

        // wait both
        WaitForDefault(m_dispatcher, callback1, callback2);

        // disconnect second
        abortableImageOperation2->DisconnectImageOperation();

        // repeat first
        VERIFY_SUCCEEDED(abortableImageOperation1->SetDecodeParams(callback1, m_decodeParams16x16));
        WaitForDefault(m_dispatcher, callback1);
    }
}

void ImageCacheTests::CompletedRequestNotReNotifiedBySubsequentDecode()
{
    xref_ptr<ImageCache> imageCache = MakeImageCache();

    auto decodeParams32x32 = make_xref<ImageDecodeParams>(
        pixelColor32bpp_A8R8G8B8,
        32,
        32,
        false /* isLoadedImageSurface */,
        0 /* imageId */,
        xstring_ptr::EmptyString());

    int callback1Count = 0;
    xref_ptr<IAbortableImageOperation> op1;
    auto callback1 = make_xref<ImageAvailableTestCallback>();
    callback1->onImageAvailable = [&](IImageAvailableResponse* response)
    {
        VERIFY_SUCCEEDED(response->GetDecodingResult());
        ++callback1Count;
        return S_OK;
    };
    VERIFY_SUCCEEDED(imageCache->GetImage(m_decodeParams16x16, callback1, op1));
    WaitForDefault(m_dispatcher, callback1);
    VERIFY_ARE_EQUAL(1, callback1Count);

    // Issue a second request with different size so it owns its own decoder, then re-decode at 16x16.
    int callback2Count = 0;
    xref_ptr<IAbortableImageOperation> op2;
    auto callback2 = make_xref<ImageAvailableTestCallback>();
    callback2->onImageAvailable = [&](IImageAvailableResponse* response)
    {
        VERIFY_SUCCEEDED(response->GetDecodingResult());
        ++callback2Count;
        return S_OK;
    };
    VERIFY_SUCCEEDED(imageCache->GetImage(decodeParams32x32, callback2, op2));
    WaitForDefault(m_dispatcher, callback2);
    VERIFY_ARE_EQUAL(1, callback2Count);

    VERIFY_SUCCEEDED(op2->SetDecodeParams(callback2, m_decodeParams16x16));
    WaitForDefault(m_dispatcher, callback2);
    VERIFY_ARE_EQUAL(2, callback2Count);
    VERIFY_ARE_EQUAL(1, callback1Count);
}

void ImageCacheTests::DetachedDecoderDoesNotRenotifyIdleOrSelectDisconnected()
{
    // Part 1: Handing a detached decoder to an idle sibling must not trigger an unrequested decode,
    // while still allowing a subsequent explicit SetDecodeParams to reuse the handed-off decoder.
    {
        xref_ptr<ImageCache> imageCache = MakeImageCache();
        xref_ptr<IAbortableImageOperation> op1;
        xref_ptr<IAbortableImageOperation> op2;
        MakeRequestsWithDecoders(imageCache, m_dispatcher, { &op2, &op1 });

        int callback2Count = 0;
        auto callback2 = make_xref<ImageAvailableTestCallback>();
        callback2->onImageAvailable = [&](IImageAvailableResponse* response)
        {
            VERIFY_SUCCEEDED(response->GetDecodingResult());
            ++callback2Count;
            return S_OK;
        };
        WaitWithoutDecoder(op2, callback2, m_decodeParams16x16);

        int callback1Count = 0;
        auto callback1 = make_xref<ImageAvailableTestCallback>();
        callback1->onImageAvailable = [&](IImageAvailableResponse* response)
        {
            VERIFY_SUCCEEDED(response->GetDecodingResult());
            ++callback1Count;
            return S_OK;
        };
        VERIFY_SUCCEEDED(op1->SetDecodeParams(callback1, m_decodeParams16x16));

        WaitForDefault(m_dispatcher, callback1, callback2);
        VERIFY_ARE_EQUAL(1, callback1Count);
        VERIFY_ARE_EQUAL(1, callback2Count);
        VERIFY_IS_TRUE(op1->HasDecoder());
        VERIFY_IS_FALSE(op2->HasDecoder());

        // Release op1 so OnDecoderDetached hands its decoder to idle op2.
        op1.reset();
        VERIFY_IS_TRUE(op2->HasDecoder());

        // Pump dispatcher to verify no unrequested decode completes for idle op2.
        for (int i = 0; i < 20; ++i)
        {
            VERIFY_SUCCEEDED(m_dispatcher->Execute());
            Sleep(10);
        }
        VERIFY_ARE_EQUAL(1, callback2Count);

        // Explicit re-decode on op2 should still work with the handed-off decoder.
        VERIFY_SUCCEEDED(op2->SetDecodeParams(callback2, m_decodeParams16x16));
        WaitForDefault(m_dispatcher, callback2);
        VERIFY_ARE_EQUAL(2, callback2Count);
    }

    // Part 2: OnDecoderDetached skips a disconnected sibling and hands the decoder to a waiting sibling.
    // m_decodingRequests is [op1 (decoder owner), op2 (disconnected), op3 (waiting)].
    {
        xref_ptr<ImageCache> imageCache = MakeImageCache();
        xref_ptr<IAbortableImageOperation> op1;
        xref_ptr<IAbortableImageOperation> op2;
        xref_ptr<IAbortableImageOperation> op3;
        MakeRequestsWithDecoders(imageCache, m_dispatcher, { &op3, &op2, &op1 });

        int callback3Count = 0;
        auto callback3 = make_xref<ImageAvailableTestCallback>();
        callback3->onImageAvailable = [&](IImageAvailableResponse* response)
        {
            VERIFY_SUCCEEDED(response->GetDecodingResult());
            ++callback3Count;
            return S_OK;
        };
        WaitWithoutDecoder(op3, callback3, m_decodeParams16x16);

        int callback2Count = 0;
        auto callback2 = make_xref<ImageAvailableTestCallback>();
        callback2->onImageAvailable = [&](IImageAvailableResponse*)
        {
            ++callback2Count;
            return S_OK;
        };
        WaitWithoutDecoder(op2, callback2, m_decodeParams16x16);

        // Start op1's decode. All three are now waiting for it.
        auto callback1 = make_xref<ImageAvailableTestCallback>();
        VERIFY_SUCCEEDED(op1->SetDecodeParams(callback1, m_decodeParams16x16));
        VERIFY_IS_TRUE(op1->HasDecoder());
        VERIFY_IS_FALSE(op2->HasDecoder());
        VERIFY_IS_FALSE(op3->HasDecoder());

        // Disconnect op2 before canceling op1; OnDecoderDetached must skip op2 and hand off to op3.
        op2->DisconnectImageOperation();
        op1.reset();

        VERIFY_IS_FALSE(op2->HasDecoder());
        VERIFY_IS_TRUE(op3->HasDecoder());

        WaitForDefault(m_dispatcher, callback3);
        VERIFY_ARE_EQUAL(0, callback2Count);
        VERIFY_ARE_EQUAL(1, callback3Count);
    }
}

void ImageCacheTests::ReentrantSetDecodeParamsNotifiesSiblingAndCachesOriginalParams()
{
    xref_ptr<ImageCache> imageCache = MakeImageCache();

    auto decodeParams32x32 = make_xref<ImageDecodeParams>(
        pixelColor32bpp_A8R8G8B8,
        32,
        32,
        false /* isLoadedImageSurface */,
        0 /* imageId */,
        xstring_ptr::EmptyString());

    // op1 owns the decoder and is visited first in HandleDecodeResponse.
    xref_ptr<IAbortableImageOperation> op1;
    xref_ptr<IAbortableImageOperation> op2;
    MakeRequestsWithDecoders(imageCache, m_dispatcher, { &op2, &op1 });

    int callback2Count = 0;
    uint32_t callback2Width = 0;
    xref_ptr<OfferableSoftwareBitmap> retained16Surface;
    auto callback2 = make_xref<ImageAvailableTestCallback>();
    callback2->onImageAvailable = [&](IImageAvailableResponse* response)
    {
        VERIFY_SUCCEEDED(response->GetDecodingResult());
        VERIFY_IS_NOT_NULL(response->GetSurface().get());
        ++callback2Count;
        retained16Surface = response->GetSurface();
        callback2Width = retained16Surface->GetWidth();
        return S_OK;
    };
    WaitWithoutDecoder(op2, callback2, m_decodeParams16x16);

    int callback1Count = 0;
    uint32_t callback1FirstWidth = 0;
    uint32_t callback1SecondWidth = 0;
    xref_ptr<OfferableSoftwareBitmap> retained32Surface;
    auto callback1 = make_xref<ImageAvailableTestCallback>();
    callback1->onImageAvailable = [&](IImageAvailableResponse* response)
    {
        VERIFY_SUCCEEDED(response->GetDecodingResult());
        VERIFY_IS_NOT_NULL(response->GetSurface().get());
        ++callback1Count;
        if (callback1Count == 1)
        {
            callback1FirstWidth = response->GetSurface()->GetWidth();
            // Re-entrantly change op1's decode params to 32x32 during the 16x16 notification.
            return op1->SetDecodeParams(callback1, decodeParams32x32);
        }
        else if (callback1Count == 2)
        {
            retained32Surface = response->GetSurface();
            callback1SecondWidth = retained32Surface->GetWidth();
        }
        return S_OK;
    };
    VERIFY_SUCCEEDED(op1->SetDecodeParams(callback1, m_decodeParams16x16));
    VERIFY_IS_TRUE(op1->HasDecoder());
    VERIFY_IS_FALSE(op2->HasDecoder());

    // Wait for both 16x16 notifications (op2 must not be stranded by op1's re-entrant SetDecodeParams).
    WaitForDefault(m_dispatcher, callback1, callback2);
    VERIFY_ARE_EQUAL(1, callback2Count);
    VERIFY_ARE_EQUAL(16u, callback1FirstWidth);
    VERIFY_ARE_EQUAL(16u, callback2Width);

    // Wait for op1's re-entrant 32x32 decode to complete if it hasn't already.
    if (callback1Count < 2)
    {
        WaitForDefault(m_dispatcher, callback1);
    }
    VERIFY_ARE_EQUAL(2, callback1Count);
    VERIFY_ARE_EQUAL(32u, callback1SecondWidth);

    // Verify DecodedImageCache keyed the 16x16 surface under 16x16 and the 32x32 surface under 32x32.
    uint32_t cached16Width = 0;
    xref_ptr<IAbortableImageOperation> opCached16;
    auto cbCached16 = make_xref<ImageAvailableTestCallback>();
    cbCached16->onImageAvailable = [&](IImageAvailableResponse* response)
    {
        VERIFY_SUCCEEDED(response->GetDecodingResult());
        VERIFY_IS_NOT_NULL(response->GetSurface().get());
        cached16Width = response->GetSurface()->GetWidth();
        return S_OK;
    };
    VERIFY_SUCCEEDED(imageCache->GetImage(m_decodeParams16x16, cbCached16, opCached16));
    VERIFY_IS_TRUE(cbCached16->callbackCalled);
    VERIFY_ARE_EQUAL(16u, cached16Width);

    uint32_t cached32Width = 0;
    xref_ptr<IAbortableImageOperation> opCached32;
    auto cbCached32 = make_xref<ImageAvailableTestCallback>();
    cbCached32->onImageAvailable = [&](IImageAvailableResponse* response)
    {
        VERIFY_SUCCEEDED(response->GetDecodingResult());
        VERIFY_IS_NOT_NULL(response->GetSurface().get());
        cached32Width = response->GetSurface()->GetWidth();
        return S_OK;
    };
    VERIFY_SUCCEEDED(imageCache->GetImage(decodeParams32x32, cbCached32, opCached32));
    VERIFY_IS_TRUE(cbCached32->callbackCalled);
    VERIFY_ARE_EQUAL(32u, cached32Width);
}
