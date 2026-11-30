# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(Xcpcore STATIC
    animation/Timeline.cpp
    animation/TimelineGroup.cpp
    animation/TimingCollection.cpp
    animation/TimelineCollection.cpp
    animation/ParallelTimeline.cpp
    animation/DynamicTimeline.cpp
    animation/animation.cpp
    animation/DoubleAnimation.cpp
    animation/ColorAnimation.cpp
    animation/PointAnimation.cpp
    animation/ObjectAnimationUsingKeyFrames.cpp
    animation/PointerAnimationUsingKeyFrames.cpp
    animation/KeyFrame.cpp
    animation/KeyFrameCollection.cpp
    animation/KeySpline.cpp
    animation/KeyTime.cpp
    animation/DoubleKeyFrame.cpp
    animation/ColorKeyFrame.cpp
    animation/PointKeyFrame.cpp
    animation/ObjectKeyFrame.cpp
    animation/PointerKeyFrame.cpp
    animation/storyboard.cpp
    animation/timemgr.cpp
    animation/timespan.cpp
    animation/Duration.cpp
    animation/RepeatBehavior.cpp
    animation/triggers.cpp
    animation/timer.cpp
    animation/DeferredAnimationOperation.cpp
    packaging/deployment.cpp
    packaging/application.cpp
    common/memorysurface.cpp
    common/values.cpp
    common/HeaderDependencyBridges.cpp
    compositor/compositorscheduler.cpp
    compositor/compositortree.cpp
    compositor/hardwarecommand.cpp
    compositor/windowrendertarget.cpp
    compositor/CompositorDirectManipulationViewport.cpp
    compositor/UIThreadScheduler.cpp
    compositor/RefreshAlignedClock.cpp
    compositor/RefreshRateInfo.cpp
    dll/eventmgr.cpp
    dll/focusmgr.cpp
    dll/purecall.cpp
    dll/rendertargetbitmapmgr.cpp
    dll/xcpcore.cpp
    dll/xcpcore_namescope.cpp
    dll/CoreImports.cpp
    dll/services.cpp
    dll/VisualTree.cpp
    dll/UriValidator.cpp
    dll/ImageReloadManager.cpp
    dll/DebugSource.cpp
    error/ErrorService.cpp
    error/ErrorEventArgs.cpp
    networking/networkingutilities.cpp
    native/elements/PrintDocument.cpp
    native/elements/image.cpp
    optional/elements/printing/printpageeventargs.cpp
    optional/elements/printing/printroot.cpp
    optional/elements/touch/UIDMContainer.cpp
    optional/elements/touch/UIDMContainerHandler.cpp
    layout/LayoutManager.cpp
    layout/LayoutStorage.cpp
    layout/EffectiveViewportChangedEventArgs.cpp
    sw/utils.cpp
    sw/BezierFlattener.cpp
    sw/bezierd.cpp
    sw/FigureTask.cpp
    sw/cpen.cpp
    sw/strokefigure.cpp
    dethunk/elements/MediaQueue.cpp
    imaging/ImagingProvider/AsyncImageFactory.cpp
    imaging/ImagingProvider/ImageProvider.cpp
    imaging/ImagingProvider/ImageProviderDecodeHandlerTask.cpp
    imaging/ImagingProvider/LoadedImageSurface.cpp
)
add_library(WinUI::Xcpcore ALIAS Xcpcore)

winui_configure_core_product_target(Xcpcore)
target_precompile_headers(Xcpcore PRIVATE precomp.h)

set_target_properties(Xcpcore PROPERTIES OUTPUT_NAME xcpcore)
winui_set_target_output_directory(Xcpcore "dxaml\\xcp\\core")

add_subdirectory(core/elements)
add_subdirectory(input)
add_subdirectory(hw)
add_subdirectory(text)
add_subdirectory(native/media)
add_subdirectory(native/text/Common)
add_subdirectory(native/text/Controls)
add_subdirectory(metadata/dynamic)
add_subdirectory(controls/generated)
