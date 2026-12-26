# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

winui_add_component_library(Animation
    OUTPUT_NAME Microsoft.UI.Xaml.Animation
    INCLUDE_DIRECTORIES
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/colors/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/comptree/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/graphics/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/transforms/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/components/vsm/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/control/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/dxaml/lib"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/plat/win/desktop"
    SOURCES
        ../DCompAnimationConversionContext.cpp
        ../DCompAnimationConversionContextWUC.cpp
        ../Timeline.cpp
        ../Animation.cpp
        ../DoubleAnimation.cpp
        ../ColorAnimation.cpp
        ../ParallelTimeline.cpp
        ../DoubleAnimationUsingKeyFrames.cpp
        ../ColorAnimationUsingKeyFrames.cpp
        ../KeyFrameCollection.cpp
        ../KeyFrame.cpp
        ../DoubleKeyFrames.cpp
        ../ColorKeyFrames.cpp
        ../KeySpline.cpp
        ../EasingFunctions.cpp
        ../TimeManager.cpp
        ../Storyboard.cpp
        ../PointerKeyFrameCollection.cpp
        ../TimelineGroup.cpp
        ../ConnectedAnimationService.cpp
        ../ConnectedAnimation.cpp
)
