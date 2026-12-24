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
#include <ThreadPoolService.h>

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

// Holds back the decodes that AsyncImageDecoder starts, until this is destroyed.
//
// Requests with equal decode params share a decoder only while its decode is in progress. A worker thread can finish a small
// decode before ProcessDecodeRequests gets to the next request, which then gets a decoder of its own. Tests that depend on
// the sharing use this, so that the decode is still in progress however fast the worker threads are.
class HeldDecodes
{
public:
    HeldDecodes()
        : m_factory(const_cast<wrl::ComPtr<wsyt::IThreadPoolStatics>&>(ThreadPoolService::GetInstance().GetThreadPoolFactory()))
        , m_realPool(m_factory)
        , m_queue(wrl::Make<Queue>())
    {
        m_factory = m_queue;
    }

    ~HeldDecodes()
    {
        m_factory = m_realPool;
        for (auto& handler : m_queue->m_handlers)
        {
            wrl::ComPtr<wf::IAsyncAction> action;
            VERIFY_SUCCEEDED(m_realPool->RunAsync(handler.Get(), &action));
        }
    }

    HeldDecodes(const HeldDecodes&) = delete;
    HeldDecodes& operator=(const HeldDecodes&) = delete;

    size_t GetCount() const { return m_queue->m_handlers.size(); }

private:
    class Queue : public wrl::RuntimeClass<wrl::RuntimeClassFlags<wrl::WinRtClassicComMix>, wsyt::IThreadPoolStatics>
    {
        InspectableClass(L"HeldDecodes", BaseTrust);

    public:
        IFACEMETHODIMP RunAsync(_In_ wsyt::IWorkItemHandler* handler, _COM_Outptr_ wf::IAsyncAction** operation) override
        {
            // AsyncImageDecoder doesn't use the action.
            *operation = nullptr;
            m_handlers.emplace_back(handler);
            return S_OK;
        }

        IFACEMETHODIMP RunWithPriorityAsync(_In_ wsyt::IWorkItemHandler*, wsyt::WorkItemPriority, _COM_Outptr_ wf::IAsyncAction** operation) override
        {
            *operation = nullptr;
            return E_NOTIMPL;
        }

        IFACEMETHODIMP RunWithPriorityAndOptionsAsync(_In_ wsyt::IWorkItemHandler*, wsyt::WorkItemPriority, wsyt::WorkItemOptions, _COM_Outptr_ wf::IAsyncAction** operation) override
        {
            *operation = nullptr;
            return E_NOTIMPL;
        }

        std::vector<wrl::ComPtr<wsyt::IWorkItemHandler>> m_handlers;
    };

    wrl::ComPtr<wsyt::IThreadPoolStatics>& m_factory;
    wrl::ComPtr<wsyt::IThreadPoolStatics> m_realPool;
    wrl::ComPtr<Queue> m_queue;
};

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
    // ProcessDecodeRequests pops LIFO, so queue op2 before op1 so op1 owns the decoder.
    {
        xref_ptr<ImageCache> imageCache = MakeImageCache();

        int callback2Count = 0;
        xref_ptr<IAbortableImageOperation> op2;
        auto callback2 = make_xref<ImageAvailableTestCallback>();
        callback2->onImageAvailable = [&](IImageAvailableResponse* response)
        {
            VERIFY_SUCCEEDED(response->GetDecodingResult());
            ++callback2Count;
            return S_OK;
        };
        VERIFY_SUCCEEDED(imageCache->GetImage(m_decodeParams16x16, callback2, op2));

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

        // Execute ProcessDecodeRequests while the decode can't finish, so op2 joins the decode that op1 started.
        {
            HeldDecodes heldDecodes;
            VERIFY_SUCCEEDED(m_dispatcher->Execute());
            VERIFY_ARE_EQUAL(static_cast<size_t>(1), heldDecodes.GetCount());
        }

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
    // ProcessDecodeRequests pops m_decodeRequests LIFO, so queue op3, op2, op1 to place
    // [op1 (decoder owner), op2 (disconnected), op3 (waiting)] in m_decodingRequests.
    {
        xref_ptr<ImageCache> imageCache = MakeImageCache();

        int callback3Count = 0;
        xref_ptr<IAbortableImageOperation> op3;
        auto callback3 = make_xref<ImageAvailableTestCallback>();
        callback3->onImageAvailable = [&](IImageAvailableResponse* response)
        {
            VERIFY_SUCCEEDED(response->GetDecodingResult());
            ++callback3Count;
            return S_OK;
        };
        VERIFY_SUCCEEDED(imageCache->GetImage(m_decodeParams16x16, callback3, op3));

        int callback2Count = 0;
        xref_ptr<IAbortableImageOperation> op2;
        auto callback2 = make_xref<ImageAvailableTestCallback>();
        callback2->onImageAvailable = [&](IImageAvailableResponse*)
        {
            ++callback2Count;
            return S_OK;
        };
        VERIFY_SUCCEEDED(imageCache->GetImage(m_decodeParams16x16, callback2, op2));

        xref_ptr<IAbortableImageOperation> op1;
        auto callback1 = make_xref<ImageAvailableTestCallback>();
        VERIFY_SUCCEEDED(imageCache->GetImage(m_decodeParams16x16, callback1, op1));

        // Execute ProcessDecodeRequests so all three enter m_decodingRequests (op1 owns the decoder). The decode can't finish
        // meanwhile, so op2 and op3 join it.
        auto heldDecodes = std::make_unique<HeldDecodes>();
        VERIFY_SUCCEEDED(m_dispatcher->Execute());
        VERIFY_ARE_EQUAL(static_cast<size_t>(1), heldDecodes->GetCount());
        VERIFY_IS_TRUE(op1->HasDecoder());
        VERIFY_IS_FALSE(op2->HasDecoder());
        VERIFY_IS_FALSE(op3->HasDecoder());

        // Disconnect op2 before canceling op1; OnDecoderDetached must skip op2 and hand off to op3.
        op2->DisconnectImageOperation();
        op1.reset();

        VERIFY_IS_FALSE(op2->HasDecoder());
        VERIFY_IS_TRUE(op3->HasDecoder());

        heldDecodes.reset();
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

    // ProcessDecodeRequests pops m_decodeRequests LIFO, so queue op2 before op1 so op1 owns the
    // decoder and is visited first in HandleDecodeResponse.
    int callback2Count = 0;
    uint32_t callback2Width = 0;
    xref_ptr<OfferableSoftwareBitmap> retained16Surface;
    xref_ptr<IAbortableImageOperation> op2;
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
    VERIFY_SUCCEEDED(imageCache->GetImage(m_decodeParams16x16, callback2, op2));

    int callback1Count = 0;
    uint32_t callback1FirstWidth = 0;
    uint32_t callback1SecondWidth = 0;
    xref_ptr<OfferableSoftwareBitmap> retained32Surface;
    xref_ptr<IAbortableImageOperation> op1;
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
    VERIFY_SUCCEEDED(imageCache->GetImage(m_decodeParams16x16, callback1, op1));

    // Execute ProcessDecodeRequests and verify op1 owns the decoder and precedes op2. The decode can't finish meanwhile, so
    // op2 joins it.
    {
        HeldDecodes heldDecodes;
        VERIFY_SUCCEEDED(m_dispatcher->Execute());
        VERIFY_ARE_EQUAL(static_cast<size_t>(1), heldDecodes.GetCount());
        VERIFY_IS_TRUE(op1->HasDecoder());
        VERIFY_IS_FALSE(op2->HasDecoder());
    }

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
