# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(MediaImaging
    OUTPUT_NAME Microsoft.UI.Xaml.Media.Imaging
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/comptree/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/graphics/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/offerableheap/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/threading/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/transforms/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/control/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/plat/win/desktop"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/pal/win/inc"
    SOURCES
        ../AsyncCopyToSurfaceTask.cpp
        ../AsyncDecodeResponse.cpp
        ../AsyncImageDecoder.cpp
        ../AsyncImageFactory.cpp
        ../DecodedImageCache.cpp
        ../EncodedImageData.cpp
        ../ImageCache.cpp
        ../ImageCacheDecodeHandlerTask.cpp
        ../ImageCacheDownloadCallbackMarshaller.cpp
        ../ImageCacheDownloadProgressTask.cpp
        ../ImageCacheDownloadResponseTask.cpp
        ../ImageDecodeRequest.cpp
        ../ImageDecoderFactory.cpp
        ../ImageMetadataViewImpl.cpp
        ../ImageProvider.cpp
        ../ImageTaskDispatcher.cpp
        ../ImageViewBase.cpp
        ../ImagingUtility.cpp
        ../OfferableSoftwareBitmap.cpp
        ../PixelFormat.cpp
        ../RenderTargetBitmapImplBase.cpp
        ../RenderTargetBitmapImplUsingSpriteVisuals.cpp
        ../SoftwareBitmapSource.cpp
        ../SoftwareBitmapUtility.cpp
        ../WicAnimatedGifDecoder.cpp
        ../WicBitmapLock.cpp
        ../WicService.cpp
        ../WicSingleImageDecoder.cpp
        ../SvgImageSource.cpp
        ../SvgImageDecoder.cpp
)
