# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

set(_muxc_root "${WINUI_BUILD_ROOT}/muxc/metadata")
set(_muxc_inputs "${_muxc_root}/inputs")
set(_muxc_core_generated "${_muxc_root}/core/generated")
set(_muxc_midl_generated "${_muxc_root}/midl/generated")
set(_muxc_component_generated "${_muxc_root}/component/generated")
set(_muxc_generated "${_muxc_root}/normal/generated")
set(_muxc_lightup_generated "${_muxc_root}/lightup/generated")
set(
    _muxc_details_metadata
    "${WINUI_WinUIDetailsRoot}/lib/uap10.0"
)
set(_muxc_webview_metadata "${WINUI_WebView2Root}/lib")
set(
    _muxc_abi_metadata
    "${WINUI_WindowsSdkContractsRoot}/ref/netstandard2.0"
)

set(_muxc_idl_roster
    "${WINUI_REPOSITORY_ROOT}/controls/idl/Microsoft.UI.Xaml.Controls.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/TestHooks/MUXControlsTestHooks.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/Common/CornerRadiusToThicknessConverter.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/Common/CornerRadiusFilterConverters.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/SystemBackdropElement/SystemBackdropElement.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/RatingControl/RatingControl.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/RatingControl/RatingControlAutomationPeer.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/InfoBadge/InfoBadge.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/NavigationView/NavigationView.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/NavigationView/NavigationViewItemPresenter.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/NavigationView/NavigationViewItemAutomationPeer.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/ColorPicker/Common.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/ColorPicker/ColorPicker.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/ColorPicker/ColorPickerSlider.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/ColorPicker/ColorPickerSliderAutomationPeer.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/ColorPicker/ColorSpectrum.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/ColorPicker/ColorSpectrumAutomationPeer.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/ColorPicker/SpectrumBrush.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/CommandBarFlyout/CommandBarFlyout.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/CommandBarFlyout/CommandBarFlyoutCommandBar.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/Effects/Microsoft.UI.Private.Composition.Effects.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/PersonPicture/PersonPicture.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/PersonPicture/PersonPictureAutomationPeer.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/PullToRefresh/RefreshContainer/RefreshContainer.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/PullToRefresh/RefreshContainer/RefreshContainerPrivate.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/PullToRefresh/RefreshVisualizer/RefreshVisualizer.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/PullToRefresh/RefreshVisualizer/PullToRefreshHelperTestAPI.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/PullToRefresh/RefreshVisualizer/RefreshVisualizerPrivate.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/PullToRefresh/ScrollViewerIRefreshInfoProviderAdapter/ScrollViewerIRefreshInfoProviderAdapter.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/MenuBar/MenuBar.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/MenuBar/MenuBarAutomationPeer.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/Materials/Acrylic/AcrylicBrush.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/Materials/Acrylic/AcrylicTestApi.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/Materials/DesktopAcrylicBackdrop/DesktopAcrylicBackdrop.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/Materials/MicaBackdrop/MicaBackdrop.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/Materials/Reveal/RevealBrush.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/Materials/Reveal/RevealControls.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/Materials/Reveal/RevealBrushTestApi.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/TreeView/TreeView.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/TreeView/TreeViewAutomationPeers.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/ParallaxView/ParallaxView.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/ScrollPresenter/ScrollPresenter.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/ScrollPresenter/ScrollPresenterPrimitives.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/ScrollPresenter/ScrollPresenterAutomationPeer.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/ScrollPresenter/ScrollPresenterTestHooks.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/ScrollView/ScrollView.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/ScrollView/ScrollViewTestHooks.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/ItemsView/ItemsView.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/ItemsView/ItemsViewTestHooks.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/Lights/RevealBorderLight.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/Lights/RevealHoverLight.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/Lights/XamlAmbientLight.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/Lights/MaterialHelperTestApi.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/Lights/RevealTestApi.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/Repeater/ItemsRepeater.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/Repeater/RepeaterAutomationPeer.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/Repeater/RepeaterPrivate.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/Repeater/RepeaterTestHooks.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/Repeater/LayoutsTestHooks.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/SwipeControl/SwipeControl.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/SwipeControl/SwipeTestHooks.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/TwoPaneView/TwoPaneView.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/TwoPaneView/DisplayRegionHelperTestApi.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/SplitButton/SplitButton.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/SplitButton/SplitButtonAutomationPeer.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/SplitButton/SplitButtonTestApi.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/LayoutPanel/LayoutPanel.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/WrapPanel/WrapPanel.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/DropDownButton/DropDownButton.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/DropDownButton/DropDownButtonAutomationPeer.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/RadioButtons/RadioButtons.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/RadioButtons/RadioButtonsPrimitives.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/RadioButtons/RadioButtonsTestHooks.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/IconSource/IconSource.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/Interactions/ButtonInteraction/ButtonInteraction.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/Interactions/SliderInteraction/SliderInteraction.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/TeachingTip/TeachingTip.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/TeachingTip/TeachingTipAutomationPeer.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/TeachingTip/TeachingTipTestHooks.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/RadioMenuFlyoutItem/RadioMenuFlyoutItem.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/AnimatedVisualPlayer/AnimatedVisualPlayer.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/AnimatedVisualPlayer/AnimatedVisualPlayerAutomationPeer.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/TabView/TabView.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/AutoSuggestBox/AutoSuggestBoxHelper.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/ComboBox/ComboBoxHelper.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/ProgressBar/ProgressBar.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/ProgressRing/ProgressRing.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/NumberBox/NumberBox.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/RadialGradientBrush/RadialGradientBrush.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/Expander/Expander.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/Expander/ExpanderAutomationPeer.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/PagerControl/PagerControl.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/PagerControl/PagerControlAutomationPeer.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/InfoBar/InfoBar.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/Breadcrumb/BreadcrumbBar.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/Breadcrumb/BreadcrumbBarAutomationPeer.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/PipsPager/PipsPager.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/PipsPager/PipsPagerAutomationPeer.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/ImageIcon/ImageIcon.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/AnimatedIcon/AnimatedIcon.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/AnimatedIcon/AnimatedIconTestHooks.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/AnimatedIcon/AnimatedVisuals/AnimatedAcceptVisualSource.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/AnimatedIcon/AnimatedVisuals/AnimatedGlobalNavigationButtonVisualSource.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/AnimatedIcon/AnimatedVisuals/AnimatedBackVisualSource.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/AnimatedIcon/AnimatedVisuals/AnimatedSettingsVisualSource.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/AnimatedIcon/AnimatedVisuals/AnimatedFindVisualSource.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/AnimatedIcon/AnimatedVisuals/AnimatedChevronDownSmallVisualSource.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/AnimatedIcon/AnimatedVisuals/AnimatedChevronUpDownSmallVisualSource.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/AnimatedIcon/AnimatedVisuals/AnimatedChevronRightDownSmallVisualSource.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/MonochromaticOverlayPresenter/MonochromaticOverlayPresenter.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/WebView2/WebView2.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/WebView2/WebView2AutomationPeer.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/ItemContainer/ItemContainer.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/AnnotatedScrollBar/AnnotatedScrollBar.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/MapControl/MapControl.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/SelectorBar/SelectorBar.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/SelectorBar/SelectorBarTestHooks.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/TitleBar/TitleBar.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/InkCanvas/InkCanvas.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/InkCanvas/InkCanvasAutomationPeer.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/InkToolbar/InkToolbar.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/InkToolbar/InkToolbarAutomationPeer.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/InkToolbar/InkToolbarStrokeWidthSlider.idl"
    "${WINUI_REPOSITORY_ROOT}/controls/dev/InkToolbar/InkToolbarStrokeWidthSliderAutomationPeer.idl"
)

set(_muxc_downlevel_winmds
    Windows.AI.MachineLearning.MachineLearningContract.winmd
    Windows.AI.MachineLearning.Preview.MachineLearningPreviewContract.winmd
    Windows.ApplicationModel.Activation.ActivatedEventsContract.winmd
    Windows.ApplicationModel.Activation.ActivationCameraSettingsContract.winmd
    Windows.ApplicationModel.Activation.ContactActivatedEventsContract.winmd
    Windows.ApplicationModel.Activation.WebUISearchActivatedEventsContract.winmd
    Windows.ApplicationModel.Background.BackgroundAlarmApplicationContract.winmd
    Windows.ApplicationModel.Calls.Background.CallsBackgroundContract.winmd
    Windows.ApplicationModel.Calls.CallsPhoneContract.winmd
    Windows.ApplicationModel.Calls.CallsVoipContract.winmd
    Windows.ApplicationModel.Calls.LockScreenCallContract.winmd
    Windows.ApplicationModel.CommunicationBlocking.CommunicationBlockingContract.winmd
    Windows.ApplicationModel.FullTrustAppContract.winmd
    Windows.ApplicationModel.Preview.InkWorkspace.PreviewInkWorkspaceContract.winmd
    Windows.ApplicationModel.Preview.Notes.PreviewNotesContract.winmd
    Windows.ApplicationModel.Resources.Management.ResourceIndexerContract.winmd
    Windows.ApplicationModel.Search.Core.SearchCoreContract.winmd
    Windows.ApplicationModel.Search.SearchContract.winmd
    Windows.ApplicationModel.SocialInfo.SocialInfoContract.winmd
    Windows.ApplicationModel.StartupTaskContract.winmd
    Windows.ApplicationModel.Wallet.WalletContract.winmd
    Windows.Devices.Custom.CustomDeviceContract.winmd
    Windows.Devices.DevicesLowLevelContract.winmd
    Windows.Devices.Portable.PortableDeviceContract.winmd
    Windows.Devices.Printers.Extensions.ExtensionsContract.winmd
    Windows.Devices.Printers.PrintersContract.winmd
    Windows.Devices.Scanners.ScannerDeviceContract.winmd
    Windows.Devices.SmartCards.SmartCardBackgroundTriggerContract.winmd
    Windows.Devices.SmartCards.SmartCardEmulatorContract.winmd
    Windows.Devices.Sms.LegacySmsApiContract.winmd
    Windows.Embedded.DeviceLockdown.DeviceLockdownContract.winmd
    Windows.Foundation.FoundationContract.winmd
    Windows.Foundation.UniversalApiContract.winmd
    Windows.Gaming.Input.GamingInputPreviewContract.winmd
    Windows.Gaming.Preview.GamesEnumerationContract.winmd
    Windows.Gaming.UI.GameChatOverlayContract.winmd
    Windows.Gaming.UI.GamingUIProviderContract.winmd
    Windows.Gaming.XboxLive.StorageApiContract.winmd
    Windows.Globalization.GlobalizationJapanesePhoneticAnalyzerContract.winmd
    Windows.Graphics.Printing3D.Printing3DContract.winmd
    Windows.Management.Deployment.Preview.DeploymentPreviewContract.winmd
    Windows.Management.Workplace.WorkplaceSettingsContract.winmd
    Windows.Media.AppBroadcasting.AppBroadcastingContract.winmd
    Windows.Media.AppRecording.AppRecordingContract.winmd
    Windows.Media.Capture.AppBroadcastContract.winmd
    Windows.Media.Capture.AppCaptureContract.winmd
    Windows.Media.Capture.AppCaptureMetadataContract.winmd
    Windows.Media.Capture.CameraCaptureUIContract.winmd
    Windows.Media.Capture.GameBarContract.winmd
    Windows.Media.Devices.CallControlContract.winmd
    Windows.Media.MediaControlContract.winmd
    Windows.Media.Playlists.PlaylistsContract.winmd
    Windows.Media.Protection.ProtectionRenewalContract.winmd
    Windows.Networking.Connectivity.WwanContract.winmd
    Windows.Networking.NetworkOperators.LegacyNetworkOperatorsContract.winmd
    Windows.Networking.NetworkOperators.NetworkOperatorsFdnContract.WinMD
    Windows.Networking.Sockets.ControlChannelTriggerContract.winmd
    Windows.Networking.XboxLive.XboxLiveSecureSocketsContract.winmd
    Windows.Perception.Automation.Core.PerceptionAutomationCoreContract.winmd
    Windows.Phone.PhoneContract.winmd
    Windows.Phone.StartScreen.DualSimTileContract.WinMD
    Windows.Security.EnterpriseData.EnterpriseDataContract.winmd
    Windows.Security.ExchangeActiveSyncProvisioning.EasContract.winmd
    Windows.Services.Maps.GuidanceContract.winmd
    Windows.Services.Maps.LocalSearchContract.winmd
    Windows.Services.Store.StoreContract.winmd
    Windows.Services.TargetedContent.TargetedContentContract.winmd
    Windows.Storage.Provider.CloudFilesContract.winmd
    Windows.System.Profile.ProfileHardwareTokenContract.winmd
    Windows.System.Profile.ProfileRetailInfoContract.winmd
    Windows.System.Profile.ProfileSharedModeContract.winmd
    Windows.System.Profile.SystemManufacturers.SystemManufacturersContract.winmd
    Windows.System.SystemManagementContract.winmd
    Windows.System.UserProfile.UserProfileContract.winmd
    Windows.System.UserProfile.UserProfileLockScreenContract.winmd
    Windows.UI.ApplicationSettings.ApplicationsSettingsContract.winmd
    Windows.UI.Core.AnimationMetrics.AnimationMetricsContract.winmd
    Windows.UI.Core.CoreWindowDialogsContract.winmd
    Windows.UI.Shell.SecurityAppManagerContract.winmd
    Windows.UI.ViewManagement.ViewManagementViewScalingContract.winmd
    Windows.UI.WebUI.Core.WebUICommandBarContract.winmd
    Windows.UI.Xaml.Core.Direct.XamlDirectContract.winmd
    Windows.UI.Xaml.Hosting.HostingContract.winmd
    Windows.Web.Http.Diagnostics.HttpDiagnosticsContract.winmd
)
set(_muxc_downlevel_references)
foreach(_winmd IN LISTS _muxc_downlevel_winmds)
    list(APPEND _muxc_downlevel_references "${_muxc_abi_metadata}/${_winmd}")
endforeach()

set(_muxc_core_inputs
    "${WINUI_IxpMetadataRoot}/Microsoft.Foundation.winmd"
    "${WINUI_IxpMetadataRoot}/Microsoft.Graphics.winmd"
    "${WINUI_IxpMetadataRoot}/Microsoft.UI.winmd"
    "${WINUI_BUILD_ROOT}/abi/controls/microsoft.ui.xaml.controls.controls/generated/microsoft.ui.xaml.controls.controls.winmd"
    "${WINUI_BUILD_ROOT}/abi/controls/microsoft.ui.xaml.controls.controls2/generated/microsoft.ui.xaml.controls.controls2.winmd"
    "${WINUI_BUILD_ROOT}/abi/core/microsoft.ui.xaml.coretypes/generated/microsoft.ui.xaml.coretypes.winmd"
    "${WINUI_BUILD_ROOT}/abi/core/microsoft.ui.xaml.coretypes2/generated/microsoft.ui.xaml.coretypes2.winmd"
    "${WINUI_BUILD_ROOT}/abi/phone/microsoft.ui.xaml.phone/generated/microsoft.ui.xaml.phone.winmd"
    "${WINUI_BUILD_ROOT}/abi/main/microsoft.ui.xaml.private/generated/microsoft.ui.xaml.private.winmd"
    "${WINUI_BUILD_ROOT}/abi/main/microsoft.ui.xaml/generated/microsoft.ui.xaml.winmd"
    "${WINUI_BUILD_ROOT}/abi/main/windows.foundation.declarations/generated/windows.foundation.declarations.winmd"
)
set(_muxc_core_outputs
    "${_muxc_core_generated}/Microsoft.Foundation.winmd"
    "${_muxc_core_generated}/Microsoft.Graphics.winmd"
    "${_muxc_core_generated}/Microsoft.UI.winmd"
    "${_muxc_core_generated}/Microsoft.UI.Xaml.winmd"
    "${_muxc_core_generated}/XamlPrivateDeclarations.winmd"
)
set(_muxc_references
    "${_muxc_details_metadata}/Microsoft.UI.Text.winmd"
    "${_muxc_webview_metadata}/Microsoft.Web.WebView2.Core.winmd"
    "${WINUI_FoundationMetadataRoot}/Microsoft.Windows.ApplicationModel.Resources.winmd"
    "${_muxc_core_generated}/Microsoft.Foundation.winmd"
    "${_muxc_core_generated}/Microsoft.Graphics.winmd"
    "${_muxc_core_generated}/Microsoft.UI.winmd"
    "${_muxc_core_generated}/Microsoft.UI.Xaml.winmd"
)

set(_aggregate_idl "${_muxc_inputs}/Microsoft.UI.Xaml.Controls.g.idl")
set(_midl_response "${_muxc_inputs}/midl.rsp")
set(_platform_response "${_muxc_inputs}/platform.rsp")
set(_reference_response "${_muxc_inputs}/reference.rsp")
set(_component_response "${_muxc_inputs}/component.rsp")
set(_lightup_response "${_muxc_inputs}/lightup.rsp")

cmake_path(NATIVE_PATH _aggregate_idl NORMALIZE _aggregate_idl_native)
cmake_path(NATIVE_PATH _midl_response NORMALIZE _midl_response_native)

set(_aggregate_lines)
foreach(_idl IN LISTS _muxc_idl_roster)
    list(APPEND _aggregate_lines "#include <${_idl}>")
endforeach()
winui_write_utf8_lines("${_aggregate_idl}" ${_aggregate_lines})

set(_midl_response_lines)
foreach(_winmd IN LISTS _muxc_references)
    cmake_path(NATIVE_PATH _winmd NORMALIZE _winmd_native)
    list(APPEND _midl_response_lines "/reference \"${_winmd_native}\"")
endforeach()
foreach(_winmd IN LISTS _muxc_downlevel_references)
    cmake_path(NATIVE_PATH _winmd NORMALIZE _winmd_native)
    list(APPEND _midl_response_lines "/reference \"${_winmd_native}\"")
endforeach()
winui_write_utf8_lines("${_midl_response}" ${_midl_response_lines})

set(_cppwinrt_options
    "-exclude Microsoft.UI.Xaml.Controls.ScrollViewer"
    -ignore_velocity
)
set(_platform_response_lines ${_cppwinrt_options})
foreach(_winmd IN LISTS _muxc_downlevel_references)
    list(APPEND _platform_response_lines "-in \"${_winmd}\"")
endforeach()
list(APPEND _platform_response_lines
    "-out \"${_muxc_root}/normal/working/.\""
)
winui_write_utf8_lines("${_platform_response}" ${_platform_response_lines})

set(_reference_response_lines ${_cppwinrt_options})
foreach(_winmd IN LISTS _muxc_references)
    list(APPEND _reference_response_lines "-in \"${_winmd}\"")
endforeach()
foreach(_winmd IN LISTS _muxc_downlevel_references)
    list(APPEND _reference_response_lines "-ref \"${_winmd}\"")
endforeach()
list(APPEND _reference_response_lines
    "-out \"${_muxc_root}/normal/working/.\""
)
winui_write_utf8_lines("${_reference_response}" ${_reference_response_lines})

set(_component_response_lines
    ${_cppwinrt_options}
    -overwrite
    "-name Microsoft.UI.Xaml"
    "-pch pch.h"
    "-comp \"${_muxc_root}/normal/working/sources\""
    -opt
    "-in \"${_muxc_component_generated}/Microsoft.winmd\""
)
foreach(_winmd IN LISTS _muxc_references)
    list(APPEND _component_response_lines "-ref \"${_winmd}\"")
endforeach()
foreach(_winmd IN LISTS _muxc_downlevel_references)
    list(APPEND _component_response_lines "-ref \"${_winmd}\"")
endforeach()
list(APPEND _component_response_lines
    "-out \"${_muxc_root}/normal/working/.\""
)
winui_write_utf8_lines("${_component_response}" ${_component_response_lines})

set(_lightup_response_lines
    ${_cppwinrt_options}
    "-in \"${WINUI_WINDOWS_SDK_REFERENCES}\""
    "-out \"${_muxc_root}/lightup/working/.\""
)
winui_write_utf8_lines("${_lightup_response}" ${_lightup_response_lines})

set(_muxc_metadata_dependencies
    "${_muxc_details_metadata}/Microsoft.UI.Text.winmd"
    "${_muxc_webview_metadata}/Microsoft.Web.WebView2.Core.winmd"
    "${WINUI_FoundationMetadataRoot}/Microsoft.Windows.ApplicationModel.Resources.winmd"
    ${_muxc_downlevel_references}
)

set(_core_working "${_muxc_root}/core/working")
set(_core_state "${_muxc_root}/core/state")
set(_core_manifest "${_core_state}/manifest.txt")
set(_core_expected "${_core_state}/expected.txt")
winui_write_utf8_lines(
    "${_core_expected}"
    Microsoft.Foundation.winmd
    Microsoft.Graphics.winmd
    Microsoft.UI.winmd
    Microsoft.UI.Xaml.winmd
    XamlPrivateDeclarations.winmd
)
set(_core_arguments
    -metadata_dir "${_muxc_details_metadata}"
    -metadata_dir "${WINUI_FoundationMetadataRoot}"
    -metadata_dir "${_muxc_abi_metadata}"
)
foreach(_file IN LISTS _muxc_core_inputs)
    list(APPEND _core_arguments -i "${_file}")
endforeach()
list(APPEND _core_arguments
    -o "${_core_working}"
    -partial
    -n:2
    -n:Microsoft.UI.Xaml:3
    -n:Microsoft.UI.Private:3
)
add_custom_command(
    OUTPUT ${_muxc_core_outputs} "${_core_manifest}"
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${_core_working}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${_core_working}"
    COMMAND WinUI::MdMerge ${_core_arguments}
    COMMAND
        "${CMAKE_COMMAND}"
        "-DSOURCE=${_core_working}"
        "-DDESTINATION=${_muxc_core_generated}"
        "-DMANIFEST=${_core_manifest}"
        "-DEXPECTED=${_core_expected}"
        -P "${WINUI_PUBLISH_GENERATED_SCRIPT}"
    DEPENDS
        "NativeAbi-${WINUI_METADATA_CONFIGURATION}"
        WinUI::MdMerge
        ${_muxc_core_inputs}
        ${_muxc_metadata_dependencies}
        "${_core_expected}"
        "${WINUI_PUBLISH_GENERATED_SCRIPT}"
    VERBATIM
)
add_custom_target(MuxcMetadata-core DEPENDS
    ${_muxc_core_outputs}
    "${_core_manifest}"
)
add_custom_target(MuxcMetadata-core-inputs DEPENDS "${_core_expected}")
add_dependencies(
    MuxcMetadata-core
    MuxcMetadata-core-inputs
    "NativeAbi-${WINUI_METADATA_CONFIGURATION}"
)

set(_midl_working "${_muxc_root}/midl/working")
set(_midl_state "${_muxc_root}/midl/state")
set(_midl_manifest "${_midl_state}/manifest.txt")
set(_midl_expected "${_midl_state}/expected.txt")
set(
    _midl_output
    "${_muxc_midl_generated}/Unmerged/Microsoft.UI.Xaml.Controls.g.winmd"
)
set(
    _midl_working_winmd
    "${_midl_working}/Unmerged/Microsoft.UI.Xaml.Controls.g.winmd"
)
set(_midl_working_header "${_midl_working}/Microsoft.UI.Xaml.Controls.g.h")
set(_midl_working_dlldata "${_midl_working}/dlldata.c")
set(_midl_working_iid "${_midl_working}/Microsoft.UI.Xaml.Controls.g_i.c")
set(_midl_working_proxy "${_midl_working}/Microsoft.UI.Xaml.Controls.g_p.c")
set(_midl_working_tlb "${_midl_working}/Microsoft.UI.Xaml.Controls.g.tlb")
set(_muxc_controls_dev "${WINUI_REPOSITORY_ROOT}/controls/dev")
set(_muxc_controls_idl "${WINUI_REPOSITORY_ROOT}/controls/idl")
set(_muxc_sdk_winrt "${WINUI_WINDOWS_SDK_INCLUDE}/winrt")
set(_muxc_sdk_shared "${WINUI_WINDOWS_SDK_INCLUDE}/shared")
set(_muxc_sdk_um "${WINUI_WINDOWS_SDK_INCLUDE}/um")
set(_muxc_vc_include "${WINUI_VC_TOOLS_ROOT}/include")
cmake_path(NATIVE_PATH _midl_working NORMALIZE _midl_working_native)
cmake_path(NATIVE_PATH _midl_working_winmd NORMALIZE _midl_working_winmd_native)
cmake_path(NATIVE_PATH _midl_working_header NORMALIZE _midl_working_header_native)
cmake_path(NATIVE_PATH _midl_working_dlldata NORMALIZE _midl_working_dlldata_native)
cmake_path(NATIVE_PATH _midl_working_iid NORMALIZE _midl_working_iid_native)
cmake_path(NATIVE_PATH _midl_working_proxy NORMALIZE _midl_working_proxy_native)
cmake_path(NATIVE_PATH _midl_working_tlb NORMALIZE _midl_working_tlb_native)
cmake_path(NATIVE_PATH _muxc_controls_dev NORMALIZE _muxc_controls_dev_native)
cmake_path(NATIVE_PATH _muxc_controls_idl NORMALIZE _muxc_controls_idl_native)
cmake_path(NATIVE_PATH _muxc_abi_metadata NORMALIZE _muxc_abi_metadata_native)
cmake_path(NATIVE_PATH _muxc_sdk_winrt NORMALIZE _muxc_sdk_winrt_native)
cmake_path(NATIVE_PATH _muxc_sdk_shared NORMALIZE _muxc_sdk_shared_native)
cmake_path(NATIVE_PATH _muxc_sdk_um NORMALIZE _muxc_sdk_um_native)
cmake_path(NATIVE_PATH _muxc_vc_include NORMALIZE _muxc_vc_include_native)
winui_write_utf8_lines(
    "${_midl_expected}"
    "Unmerged/Microsoft.UI.Xaml.Controls.g.winmd"
)
winui_get_midl_tool_files(_muxc_midl_tools)
add_custom_command(
    OUTPUT "${_midl_output}" "${_midl_manifest}"
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${_midl_working}"
    COMMAND
        "${CMAKE_COMMAND}" -E make_directory
        "${_midl_working}/Unmerged"
    COMMAND
        "${CMAKE_COMMAND}" -E env
        "PATH=${WINUI_MIDL_ENVIRONMENT_PATH}"
        "TEMP=${_midl_working_native}"
        "TMP=${_midl_working_native}"
        "$<TARGET_FILE:WinUI::Midl>"
        /D _STL140_
        /D _MT=1
        /D MUX_PRERELEASE
        /D WINUI_PRERELEASE
        "/I${_muxc_controls_dev_native}"
        "/I${_muxc_controls_idl_native}"
        /metadata_dir "${_muxc_abi_metadata_native}"
        "/I${_muxc_sdk_winrt_native}"
        "/I${_muxc_sdk_shared_native}"
        "/I${_muxc_sdk_um_native}"
        "/I${_muxc_vc_include_native}"
        /cpp_cmd cl.exe
        /no_def_idir
        /winrt
        /W1
        /nologo
        /char unsigned
        /env "${WINUI_NATIVE_ARCH}"
        /lcid 1033
        /winmd
            "${_midl_working_winmd_native}"
        /h "${_midl_working_header_native}"
        /dlldata "${_midl_working_dlldata_native}"
        /iid "${_midl_working_iid_native}"
        /proxy "${_midl_working_proxy_native}"
        /tlb "${_midl_working_tlb_native}"
        /ns_prefix
        /target NT100
        "@${_midl_response_native}"
        /noattributename
        /nomidl
        "${_aggregate_idl_native}"
    COMMAND
        "${CMAKE_COMMAND}"
        "-DSOURCE=${_midl_working}"
        "-DDESTINATION=${_muxc_midl_generated}"
        "-DMANIFEST=${_midl_manifest}"
        "-DEXPECTED=${_midl_expected}"
        -P "${WINUI_PUBLISH_GENERATED_SCRIPT}"
    DEPENDS
        ${_muxc_midl_tools}
        ${_muxc_idl_roster}
        ${_muxc_core_outputs}
        "${_aggregate_idl}"
        "${_midl_response}"
        "${_midl_expected}"
        "${WINUI_PUBLISH_GENERATED_SCRIPT}"
    VERBATIM
)
add_custom_target(MuxcMetadata-midl DEPENDS
    "${_midl_output}"
    "${_midl_manifest}"
)
add_custom_target(MuxcMetadata-midl-inputs DEPENDS
    "${_aggregate_idl}"
    "${_midl_response}"
    "${_midl_expected}"
)
add_dependencies(MuxcMetadata-midl MuxcMetadata-midl-inputs MuxcMetadata-core)

set(_component_working "${_muxc_root}/component/working")
set(_component_state "${_muxc_root}/component/state")
set(_component_manifest "${_component_state}/manifest.txt")
set(_component_expected "${_component_state}/expected.txt")
set(
    _component_output
    "${_muxc_component_generated}/Microsoft.winmd"
)
winui_write_utf8_lines("${_component_expected}" Microsoft.winmd)
add_custom_command(
    OUTPUT "${_component_output}" "${_component_manifest}"
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${_component_working}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${_component_working}"
    COMMAND
        WinUI::MdMerge
        -metadata_dir "${_muxc_details_metadata}/."
        -metadata_dir "${_muxc_webview_metadata}/."
        -metadata_dir "${WINUI_FoundationMetadataRoot}/."
        -metadata_dir "${_muxc_core_generated}/."
        -metadata_dir "${_muxc_abi_metadata}/."
        -i "${_midl_output}"
        -o "${_component_working}"
        -partial
        -n:1
    COMMAND
        "${CMAKE_COMMAND}"
        "-DSOURCE=${_component_working}"
        "-DDESTINATION=${_muxc_component_generated}"
        "-DMANIFEST=${_component_manifest}"
        "-DEXPECTED=${_component_expected}"
        -P "${WINUI_PUBLISH_GENERATED_SCRIPT}"
    DEPENDS
        WinUI::MdMerge
        "${_midl_output}"
        ${_muxc_core_outputs}
        ${_muxc_metadata_dependencies}
        "${_component_expected}"
        "${WINUI_PUBLISH_GENERATED_SCRIPT}"
    VERBATIM
)
add_custom_target(MuxcMetadata-component DEPENDS
    "${_component_output}"
    "${_component_manifest}"
)
add_custom_target(MuxcMetadata-component-inputs DEPENDS "${_component_expected}")
add_dependencies(MuxcMetadata-component
    MuxcMetadata-component-inputs
    MuxcMetadata-midl
)

set(_normal_working "${_muxc_root}/normal/working")
set(_normal_state_directory "${_muxc_root}/normal/state")
set(_normal_manifest "${_normal_state_directory}/manifest.txt")
set(_normal_state "${_normal_state_directory}/outputs.state")
set(_normal_expected "${_normal_state_directory}/expected.txt")
set(_normal_outputs
    "${_muxc_generated}/winrt/base.h"
    "${_muxc_generated}/module.g.cpp"
    "${_muxc_generated}/Controls/NavigationView.g.h"
)
winui_write_utf8_lines(
    "${_normal_expected}"
    winrt/base.h
    module.g.cpp
    Controls/NavigationView.g.h
)
winui_add_generated_state(
    MuxcMetadata-normal-state
    ROOT "${_muxc_generated}"
    MANIFEST "${_normal_manifest}"
    STATE "${_normal_state}"
)
add_custom_command(
    OUTPUT ${_normal_outputs} "${_normal_manifest}"
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${_normal_working}"
    COMMAND
        "${CMAKE_COMMAND}" -E make_directory
        "${_normal_working}/Unmerged"
    COMMAND WinUI::CppWinRT "@${_platform_response}"
    COMMAND WinUI::CppWinRT "@${_reference_response}"
    COMMAND WinUI::CppWinRT "@${_component_response}"
    COMMAND
        "${CMAKE_COMMAND}"
        "-DSOURCE=${_normal_working}"
        "-DDESTINATION=${_muxc_generated}"
        "-DMANIFEST=${_normal_manifest}"
        "-DEXPECTED=${_normal_expected}"
        "-DSTATE=${_normal_state}"
        -P "${WINUI_PUBLISH_GENERATED_SCRIPT}"
    DEPENDS
        "${_normal_state}"
        WinUI::CppWinRT
        "${_platform_response}"
        "${_reference_response}"
        "${_component_response}"
        "${_component_output}"
        ${_muxc_references}
        ${_muxc_downlevel_references}
        ${_muxc_metadata_dependencies}
        "${_normal_expected}"
        "${WINUI_PUBLISH_GENERATED_SCRIPT}"
    VERBATIM
)
add_custom_target(MuxcMetadata-normal DEPENDS
    ${_normal_outputs}
    "${_normal_manifest}"
)
add_custom_target(MuxcMetadata-normal-inputs DEPENDS
    "${_platform_response}"
    "${_reference_response}"
    "${_component_response}"
    "${_normal_expected}"
)
add_dependencies(
    MuxcMetadata-normal
    MuxcMetadata-normal-inputs
    MuxcMetadata-component
    MuxcMetadata-normal-state
)

set(_lightup_working "${_muxc_root}/lightup/working")
set(_lightup_state_directory "${_muxc_root}/lightup/state")
set(_lightup_manifest "${_lightup_state_directory}/manifest.txt")
set(_lightup_state "${_lightup_state_directory}/outputs.state")
set(_lightup_expected "${_lightup_state_directory}/expected.txt")
set(_lightup_outputs
    "${_muxc_lightup_generated}/winrt/base.h"
    "${_muxc_lightup_generated}/winrt/Windows.Foundation.h"
)
winui_write_utf8_lines(
    "${_lightup_expected}"
    winrt/base.h
    winrt/Windows.Foundation.h
)
winui_add_generated_state(
    MuxcMetadata-lightup-state
    ROOT "${_muxc_lightup_generated}"
    MANIFEST "${_lightup_manifest}"
    STATE "${_lightup_state}"
)
set(_lightup_reference_winmds)
file(GLOB _lightup_reference_winmds CONFIGURE_DEPENDS "${WINUI_WINDOWS_SDK_REFERENCES}/*.winmd")

add_custom_command(
    OUTPUT ${_lightup_outputs} "${_lightup_manifest}"
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${_lightup_working}"
    COMMAND
        "${CMAKE_COMMAND}" -E make_directory
        "${_lightup_working}/Unmerged"
    COMMAND WinUI::CppWinRT "@${_lightup_response}"
    COMMAND
        "${CMAKE_COMMAND}"
        "-DSOURCE=${_lightup_working}"
        "-DDESTINATION=${_muxc_lightup_generated}"
        "-DMANIFEST=${_lightup_manifest}"
        "-DEXPECTED=${_lightup_expected}"
        "-DSTATE=${_lightup_state}"
        -P "${WINUI_PUBLISH_GENERATED_SCRIPT}"
    DEPENDS
        "${_lightup_state}"
        WinUI::CppWinRT
        "${_lightup_response}"
        "${_lightup_expected}"
        "${WINUI_PUBLISH_GENERATED_SCRIPT}"
        ${_lightup_reference_winmds}
    VERBATIM
)
add_custom_target(MuxcMetadata-lightup DEPENDS
    ${_lightup_outputs}
    "${_lightup_manifest}"
)
add_custom_target(MuxcMetadata-lightup-inputs DEPENDS
    "${_lightup_response}"
    "${_lightup_expected}"
)
add_dependencies(MuxcMetadata-lightup
    MuxcMetadata-lightup-inputs
    MuxcMetadata-lightup-state
)

add_custom_target(MuxcProjections)
add_dependencies(
    MuxcProjections
    MuxcMetadata-normal
    MuxcMetadata-lightup
)

add_library(WinUIMuxcProjectionUsage INTERFACE)
add_library(WinUI::MuxcProjections ALIAS WinUIMuxcProjectionUsage)
add_dependencies(WinUIMuxcProjectionUsage MuxcProjections)
target_include_directories(WinUIMuxcProjectionUsage INTERFACE
    "${_muxc_generated}"
    "${_muxc_lightup_generated}"
)
target_compile_definitions(WinUIMuxcProjectionUsage INTERFACE
    "$<$<COMPILE_LANG_AND_ID:CXX,Clang>:WINUI_MUXC_PROJECTION_BASE_HEADER=\"${_muxc_generated}/winrt/base.h\">"
)
set_property(TARGET WinUIMuxcProjectionUsage PROPERTY
    WINUI_MUXC_CORE_DIRECTORY "${_muxc_core_generated}"
)
set_property(TARGET WinUIMuxcProjectionUsage PROPERTY
    WINUI_MUXC_CORE_OUTPUTS "${_muxc_core_outputs}"
)
set_property(TARGET WinUIMuxcProjectionUsage PROPERTY
    WINUI_MUXC_CPPWINRT_OPTIONS "${_cppwinrt_options}"
)
set_property(TARGET WinUIMuxcProjectionUsage PROPERTY
    WINUI_MUXC_DOWNLEVEL_REFERENCES "${_muxc_downlevel_references}"
)
set_property(TARGET WinUIMuxcProjectionUsage PROPERTY
    WINUI_MUXC_GENERATED_DIRECTORY "${_muxc_generated}"
)
set_property(TARGET WinUIMuxcProjectionUsage PROPERTY
    WINUI_MUXC_MIDL_OUTPUT "${_midl_output}"
)
set_property(TARGET WinUIMuxcProjectionUsage PROPERTY
    WINUI_MUXC_COMPONENT_OUTPUT "${_component_output}"
)

set(_muxc_sources
    DllHost/XamlType.cpp
    DllHost/XamlMember.cpp
    DllHost/SharedHelpers.cpp
    TestHooks/MUXControlsTestHooks.cpp
    TestHooks/MUXControlsTestHooksFactory.cpp
    TestHooks/MUXControlsTestHooksLoggingMessageEventArgs.cpp
    Common/ColorConversion.cpp
    Common/CornerRadiusFilterConverter.cpp
    Common/LifetimeHandler.cpp
    Generated/CornerRadiusFilterConverter.properties.cpp
    Common/CornerRadiusToThicknessConverter.cpp
    Generated/CornerRadiusToThicknessConverter.properties.cpp
    Generated/SystemBackdropElement.properties.cpp
    SystemBackdropElement/SystemBackdropElement.cpp
    Generated/RatingControl.properties.cpp
    Generated/RatingItemFontInfo.properties.cpp
    Generated/RatingItemImageInfo.properties.cpp
    RatingControl/RatingItemFontInfo.cpp
    RatingControl/RatingItemImageInfo.cpp
    RatingControl/RatingItemInfo.cpp
    RatingControl/RatingControl.cpp
    RatingControl/RatingControlAutomationPeer.cpp
    Generated/InfoBadge.properties.cpp
    Generated/InfoBadgeTemplateSettings.properties.cpp
    InfoBadge/InfoBadge.cpp
    InfoBadge/InfoBadgeTemplateSettings.cpp
    Generated/NavigationView.properties.cpp
    Generated/NavigationViewItem.properties.cpp
    Generated/NavigationViewItemBase.properties.cpp
    Generated/NavigationViewItemPresenter.properties.cpp
    Generated/NavigationViewItemPresenterTemplateSettings.properties.cpp
    Generated/NavigationViewTemplateSettings.properties.cpp
    NavigationView/NavigationViewAutomationPeer.cpp
    NavigationView/NavigationViewItemCollapsedEventArgs.cpp
    NavigationView/NavigationViewItemExpandingEventArgs.cpp
    NavigationView/NavigationViewItemPresenterTemplateSettings.cpp
    NavigationView/NavigationViewItemsFactory.cpp
    NavigationView/NavigationViewItemPresenter.cpp
    NavigationView/NavigationViewTemplateSettings.cpp
    NavigationView/NavigationViewBackRequestedEventArgs.cpp
    NavigationView/NavigationViewDisplayModeChangedEventArgs.cpp
    NavigationView/NavigationViewItem.cpp
    NavigationView/NavigationViewItemAutomationPeer.cpp
    NavigationView/NavigationView.cpp
    NavigationView/NavigationViewTip.cpp
    NavigationView/NavigationViewItemBase.cpp
    NavigationView/NavigationViewItemHeader.cpp
    NavigationView/NavigationViewItemInvokedEventArgs.cpp
    NavigationView/NavigationViewItemSeparator.cpp
    NavigationView/NavigationViewPaneClosingEventArgs.cpp
    NavigationView/NavigationViewSelectionChangedEventArgs.cpp
    NavigationView/TopNavigationViewDataProvider.cpp
    Generated/ColorPicker.properties.cpp
    Generated/ColorPickerSlider.properties.cpp
    Generated/ColorSpectrum.properties.cpp
    Generated/SpectrumBrush.properties.cpp
    ColorPicker/ColorChangedEventArgs.cpp
    ColorPicker/ColorHelpers.cpp
    ColorPicker/ColorPicker.cpp
    ColorPicker/ColorPickerSlider.cpp
    ColorPicker/ColorPickerSliderAutomationPeer.cpp
    ColorPicker/ColorSpectrum.cpp
    ColorPicker/ColorSpectrumAutomationPeer.cpp
    ColorPicker/SpectrumBrush.cpp
    Generated/CommandBarFlyoutCommandBar.properties.cpp
    Generated/CommandBarFlyoutCommandBarAutomationProperties.properties.cpp
    Generated/CommandBarFlyoutCommandBarTemplateSettings.properties.cpp
    CommandBarFlyout/CommandBarFlyout.cpp
    CommandBarFlyout/CommandBarFlyoutCommandBar.cpp
    CommandBarFlyout/CommandBarFlyoutCommandBarAutomationProperties.cpp
    CommandBarFlyout/CommandBarFlyoutCommandBarTemplateSettings.cpp
    CommandBarFlyout/TextCommandBarFlyout.cpp
    Generated/PersonPicture.properties.cpp
    Generated/PersonPictureTemplateSettings.properties.cpp
    PersonPicture/InitialsGenerator.cpp
    PersonPicture/PersonPicture.cpp
    PersonPicture/PersonPictureAutomationPeer.cpp
    ResourceHelper/ResourceAccessor.cpp
    ResourceHelper/Utils.cpp
    Generated/RefreshContainer.properties.cpp
    PullToRefresh/RefreshContainer/RefreshContainer.cpp
    Generated/RefreshVisualizer.properties.cpp
    PullToRefresh/RefreshVisualizer/PullToRefreshHelperTestApi.cpp
    PullToRefresh/RefreshVisualizer/PullToRefreshHelperTestApiFactory.cpp
    PullToRefresh/RefreshVisualizer/RefreshInteractionRatioChangedEventArgs.cpp
    PullToRefresh/RefreshVisualizer/RefreshVisualizer.cpp
    PullToRefresh/RefreshVisualizer/RefreshVisualizerEventArgs.cpp
    PullToRefresh/ScrollViewerIRefreshInfoProviderAdapter/ScrollViewerIRefreshInfoProviderDefaultAnimationHandler.cpp
    PullToRefresh/ScrollViewerIRefreshInfoProviderAdapter/RefreshInfoProviderImpl.cpp
    PullToRefresh/ScrollViewerIRefreshInfoProviderAdapter/ScrollViewerIRefreshInfoProviderAdapter.cpp
    PullToRefresh/ScrollViewerIRefreshInfoProviderAdapter/ScrollViewerIRefreshInfoProviderAdapterFactory.cpp
    Generated/MenuBar.properties.cpp
    Generated/MenuBarItem.properties.cpp
    MenuBar/MenuBar.cpp
    MenuBar/MenuBarAutomationPeer.cpp
    MenuBar/MenuBarItem.cpp
    MenuBar/MenuBarItemAutomationPeer.cpp
    MenuBar/MenuBarItemFlyout.cpp
    Generated/AcrylicBrush.properties.cpp
    Materials/Acrylic/AcrylicBrush.cpp
    Materials/Acrylic/AcrylicBrushFactory.cpp
    Materials/Acrylic/AcrylicTestApi.cpp
    Generated/DesktopAcrylicBackdrop.properties.cpp
    Materials/DesktopAcrylicBackdrop/DesktopAcrylicBackdrop.cpp
    Generated/MicaBackdrop.properties.cpp
    Materials/MicaBackdrop/MicaBackdrop.cpp
    Generated/RevealBrush.properties.cpp
    Materials/Reveal/RevealBrush.cpp
    Materials/Reveal/RevealListViewItemPresenter.cpp
    Materials/Reveal/RevealBrushTestApi.cpp
    Generated/TreeView.properties.cpp
    Generated/TreeViewItem.properties.cpp
    Generated/TreeViewItemTemplateSettings.properties.cpp
    Generated/TreeViewNode.properties.cpp
    TreeView/TreeViewCollapsedEventArgs.cpp
    TreeView/TreeViewDragItemsCompletedEventArgs.cpp
    TreeView/TreeViewDragItemsStartingEventArgs.cpp
    TreeView/TreeViewExpandingEventArgs.cpp
    TreeView/TreeViewItemTemplateSettings.cpp
    TreeView/TreeViewNode.cpp
    TreeView/TreeView.cpp
    TreeView/TreeViewListAutomationPeer.cpp
    TreeView/TreeViewItem.cpp
    TreeView/TreeViewItemAutomationPeer.cpp
    TreeView/TreeViewItemDataAutomationPeer.cpp
    TreeView/TreeViewItemInvokedEventArgs.cpp
    TreeView/TreeViewList.cpp
    TreeView/TreeViewSelectionChangedEventArgs.cpp
    TreeView/ViewModel.cpp
    Telemetry/TypeLogging.cpp
    Telemetry/MuxcTraceLogging.cpp
    Telemetry/RuntimeProfiler.cpp
    Telemetry/InkTelemetry.cpp
    Generated/ParallaxView.properties.cpp
    ParallaxView/ParallaxView.cpp
    ParallaxView/ScrollInputHelper.cpp
    Generated/ScrollPresenter.properties.cpp
    ScrollPresenter/ScrollControllerPanRequestedEventArgs.cpp
    ScrollPresenter/ScrollControllerScrollByRequestedEventArgs.cpp
    ScrollPresenter/ScrollControllerAddScrollVelocityRequestedEventArgs.cpp
    ScrollPresenter/ScrollControllerScrollToRequestedEventArgs.cpp
    ScrollPresenter/ScrollPresenter.cpp
    ScrollPresenter/ScrollPresenterAutomationPeer.cpp
    ScrollPresenter/ScrollingBringingIntoViewEventArgs.cpp
    ScrollPresenter/ScrollingScrollCompletedEventArgs.cpp
    ScrollPresenter/ScrollingScrollAnimationStartingEventArgs.cpp
    ScrollPresenter/ScrollingScrollStartingEventArgs.cpp
    ScrollPresenter/ScrollingZoomStartingEventArgs.cpp
    ScrollPresenter/ScrollingZoomAnimationStartingEventArgs.cpp
    ScrollPresenter/ScrollingAnchorRequestedEventArgs.cpp
    ScrollPresenter/ScrollPresenterPrivate.cpp
    ScrollPresenter/ScrollPresenterAnchoring.cpp
    ScrollPresenter/ScrollingScrollOptions.cpp
    ScrollPresenter/ScrollingZoomCompletedEventArgs.cpp
    ScrollPresenter/ScrollingZoomOptions.cpp
    ScrollPresenter/ScrollPresenterTypeLogging.cpp
    ScrollPresenter/InteractionTrackerAsyncOperation.cpp
    ScrollPresenter/InteractionTrackerOwner.cpp
    ScrollPresenter/BringIntoViewOffsetsChange.cpp
    ScrollPresenter/OffsetsChange.cpp
    ScrollPresenter/OffsetsChangeWithAdditionalVelocity.cpp
    ScrollPresenter/SnapPoint.cpp
    ScrollPresenter/SnapPointWrapper.cpp
    ScrollPresenter/ViewChange.cpp
    ScrollPresenter/ZoomFactorChange.cpp
    ScrollPresenter/ZoomFactorChangeWithAdditionalVelocity.cpp
    Generated/ScrollView.properties.cpp
    ScrollView/ScrollBarController.cpp
    ScrollView/ScrollView.cpp
    ScrollView/ScrollViewBringIntoViewOperation.cpp
    Generated/ItemsView.properties.cpp
    ItemsView/ItemsView.cpp
    ItemsView/ItemsViewAutomationPeer.cpp
    ItemsView/ItemsViewInteractions.cpp
    ItemsView/ItemsViewItemInvokedEventArgs.cpp
    ItemsView/ItemsViewSelectionChangedEventArgs.cpp
    ItemsView/SelectorBase.cpp
    ItemsView/NullSelector.cpp
    ItemsView/SingleSelector.cpp
    ItemsView/MultipleSelector.cpp
    ItemsView/ExtendedSelector.cpp
    Generated/XamlAmbientLight.properties.cpp
    Lights/AnimationUtility.cpp
    Lights/MaterialHelper.cpp
    Lights/MaterialHelperTestApi.cpp
    Lights/MaterialHelperTestApiFactory.cpp
    Lights/RevealTestApi.cpp
    Lights/RevealBorderLight.cpp
    Lights/RevealHoverLight.cpp
    Lights/SpotLightStateHelper.cpp
    Lights/XamlAmbientLight.cpp
    Generated/FlowLayout.properties.cpp
    Generated/ItemsRepeater.properties.cpp
    Generated/StackLayout.properties.cpp
    Generated/UniformGridLayout.properties.cpp
    Generated/LinedFlowLayout.properties.cpp
    Repeater/ItemCollectionTransition.cpp
    Repeater/ItemCollectionTransitionCompletedEventArgs.cpp
    Repeater/ItemCollectionTransitionProgress.cpp
    Repeater/TransitionManager.cpp
    Repeater/ChildrenInTabFocusOrderIterable.cpp
    Repeater/BuildTreeScheduler.cpp
    Repeater/CustomProperty.cpp
    Repeater/ItemsSourceView.cpp
    Repeater/ItemCollectionTransitionProvider.cpp
    Repeater/ItemsRepeaterElementClearingEventArgs.cpp
    Repeater/ItemsRepeaterElementIndexChangedEventArgs.cpp
    Repeater/ItemsRepeaterElementPreparedEventArgs.cpp
    Repeater/ItemsSourceViewFactory.cpp
    Repeater/ItemsRepeaterScrollHost.cpp
    Repeater/ElementManager.cpp
    Repeater/ItemTemplateWrapper.cpp
    Repeater/LayoutContextAdapter.cpp
    Repeater/NonVirtualizingLayout.cpp
    Repeater/NonvirtualizingLayoutContext.cpp
    Repeater/SelectionModelChildrenRequestedEventArgs.cpp
    Repeater/UniformGridLayout.cpp
    Repeater/LinedFlowLayout.cpp
    Repeater/LinedFlowLayoutItemCollectionTransitionProvider.cpp
    Repeater/LinedFlowLayoutItemAspectRatios.cpp
    Repeater/LinedFlowLayoutItemsInfoRequestedEventArgs.cpp
    Repeater/FlowLayout.cpp
    Repeater/FlowLayoutAlgorithm.cpp
    Repeater/UniformGridLayoutState.cpp
    Repeater/FlowLayoutState.cpp
    Repeater/IndexPath.cpp
    Repeater/IndexRange.cpp
    Repeater/InspectingDataSource.cpp
    Repeater/OrientationBasedMeasures.cpp
    Repeater/RecyclePoolFactory.cpp
    Repeater/Phaser.cpp
    Repeater/QPCTimer.cpp
    Repeater/RecyclingElementFactory.cpp
    Repeater/ItemsRepeater.common.cpp
    Repeater/RepeaterAutomationPeer.cpp
    Repeater/SelectionModelSelectionChangedEventArgs.cpp
    Repeater/SelectionModel.cpp
    Repeater/SelectionNode.cpp
    Repeater/SelectionTreeHelper.cpp
    Repeater/StackLayout.cpp
    Repeater/StackLayoutState.cpp
    Repeater/Layout.cpp
    Repeater/LayoutContext.cpp
    Repeater/RecyclePool.cpp
    Repeater/ItemsRepeater.cpp
    Repeater/RepeaterLayoutContext.cpp
    Repeater/SelectTemplateEventArgs.cpp
    Repeater/UniqueIdElementPool.cpp
    Repeater/ViewManager.cpp
    Repeater/ElementFactory.cpp
    Repeater/ViewportManager.cpp
    Repeater/VirtualizationInfo.cpp
    Repeater/VirtualizingLayout.cpp
    Repeater/VirtualizingLayoutContext.cpp
    Repeater/VirtualLayoutContextAdapter.cpp
    Repeater/RepeaterTestHooks.cpp
    Repeater/RepeaterTestHooksFactory.cpp
    Repeater/LayoutsTestHooks.cpp
    Repeater/LayoutsTestHooksFactory.cpp
    Repeater/LayoutsTestHooksLinedFlowLayoutInvalidatedEventArgs.cpp
    Repeater/LayoutsTestHooksLinedFlowLayoutItemLockedEventArgs.cpp
    Generated/SwipeControl.properties.cpp
    Generated/SwipeItem.properties.cpp
    Generated/SwipeItems.properties.cpp
    SwipeControl/SwipeControl.cpp
    SwipeControl/SwipeControlInteractionTrackerOwner.cpp
    SwipeControl/SwipeItems.cpp
    SwipeControl/SwipeItem.cpp
    SwipeControl/SwipeItemInvokedEventArgs.cpp
    Generated/TwoPaneView.properties.cpp
    TwoPaneView/DisplayRegionHelper.cpp
    TwoPaneView/DisplayRegionHelperTestApi.cpp
    TwoPaneView/DisplayRegionHelperTestApiFactory.cpp
    TwoPaneView/TwoPaneView.cpp
    Generated/SplitButton.properties.cpp
    Generated/ToggleSplitButton.properties.cpp
    SplitButton/SplitButton.cpp
    SplitButton/SplitButtonAutomationPeer.cpp
    SplitButton/SplitButtonTestApi.cpp
    SplitButton/SplitButtonTestHelper.cpp
    SplitButton/ToggleSplitButton.cpp
    SplitButton/ToggleSplitButtonAutomationPeer.cpp
    LayoutPanel/LayoutPanel.cpp
    LayoutPanel/LayoutPanelLayoutContext.cpp
    WrapPanel/WrapPanel.cpp
    DropDownButton/DropDownButton.cpp
    DropDownButton/DropDownButtonAutomationPeer.cpp
    Generated/ColumnMajorUniformToLargestGridLayout.properties.cpp
    RadioButtons/ColumnMajorUniformToLargestGridLayout.cpp
    RadioButtons/RadioButtonsAutomationPeer.cpp
    RadioButtons/RadioButtonsElementFactory.cpp
    Generated/RadioButtons.properties.cpp
    RadioButtons/RadioButtons.cpp
    Generated/AnimatedIconSource.properties.cpp
    Generated/ImageIconSource.properties.cpp
    IconSource/AnimatedIconSource.cpp
    IconSource/ImageIconSource.cpp
    Interactions/ButtonInteraction/ButtonInteraction.cpp
    Interactions/ButtonInteraction/ButtonInteractionInvokedEventArgs.cpp
    Interactions/SliderInteraction/SliderInteraction.cpp
    Generated/TeachingTip.properties.cpp
    Generated/TeachingTipTemplateSettings.properties.cpp
    TeachingTip/TeachingTip.cpp
    TeachingTip/TeachingTipAutomationPeer.cpp
    TeachingTip/TeachingTipClosedEventArgs.cpp
    TeachingTip/TeachingTipOpenedEventArgs.cpp
    TeachingTip/TeachingTipClosingEventArgs.cpp
    TeachingTip/TeachingTipTemplateSettings.cpp
    Generated/RadioMenuFlyoutItem.properties.cpp
    RadioMenuFlyoutItem/RadioMenuFlyoutItem.cpp
    AnimatedVisualPlayer/AnimatedVisualPlayer.cpp
    Generated/AnimatedVisualPlayer.properties.cpp
    AnimatedVisualPlayer/AnimatedVisualPlayerAutomationPeer.cpp
    Generated/TabView.properties.cpp
    Generated/TabViewItem.properties.cpp
    Generated/TabViewItemTemplateSettings.properties.cpp
    TabView/TabView.cpp
    TabView/TabViewItem.cpp
    TabView/TabViewAutomationPeer.cpp
    TabView/TabViewItemAutomationPeer.cpp
    TabView/TabViewListView.cpp
    AutoSuggestBox/AutoSuggestBoxHelper.cpp
    Generated/AutoSuggestBoxHelper.properties.cpp
    ComboBox/ComboBoxHelper.cpp
    Generated/ComboBoxHelper.properties.cpp
    Generated/ProgressBar.properties.cpp
    Generated/ProgressBarTemplateSettings.properties.cpp
    ProgressBar/ProgressBar.cpp
    ProgressBar/ProgressBarAutomationPeer.cpp
    ProgressBar/ProgressBarTemplateSettings.cpp
    Generated/ProgressRing.properties.cpp
    Generated/ProgressRingTemplateSettings.properties.cpp
    ProgressRing/AnimatedVisuals/ProgressRingDeterminate.cpp
    ProgressRing/AnimatedVisuals/ProgressRingIndeterminate.cpp
    ProgressRing/ProgressRingAutomationPeer.cpp
    ProgressRing/ProgressRing.cpp
    ProgressRing/ProgressRingTemplateSettings.cpp
    Generated/NumberBox.properties.cpp
    NumberBox/NumberBox.cpp
    NumberBox/NumberBoxAutomationPeer.cpp
    NumberBox/NumberBoxParser.cpp
    Generated/RadialGradientBrush.properties.cpp
    RadialGradientBrush/RadialGradientBrush.cpp
    Generated/Expander.properties.cpp
    Generated/ExpanderTemplateSettings.properties.cpp
    Expander/Expander.cpp
    Expander/ExpanderAutomationPeer.cpp
    Expander/ExpanderTemplateSettings.cpp
    Generated/PagerControl.properties.cpp
    Generated/PagerControlTemplateSettings.properties.cpp
    PagerControl/PagerControl.cpp
    PagerControl/PagerControlAutomationPeer.cpp
    PagerControl/PagerControlTemplateSettings.cpp
    Generated/InfoBar.properties.cpp
    Generated/InfoBarPanel.properties.cpp
    Generated/InfoBarTemplateSettings.properties.cpp
    InfoBar/InfoBar.cpp
    InfoBar/InfoBarAutomationPeer.cpp
    InfoBar/InfoBarClosedEventArgs.cpp
    InfoBar/InfoBarClosingEventArgs.cpp
    InfoBar/InfoBarOpenedEventArgs.cpp
    InfoBar/InfoBarPanel.cpp
    InfoBar/InfoBarTemplateSettings.cpp
    Generated/BreadcrumbBar.properties.cpp
    Breadcrumb/BreadcrumbBar.cpp
    Breadcrumb/BreadcrumbBarItem.cpp
    Breadcrumb/BreadcrumbBarElementFactory.cpp
    Breadcrumb/BreadcrumbBarItemAutomationPeer.cpp
    Breadcrumb/BreadcrumbBarItemClickedEventArgs.cpp
    Breadcrumb/BreadcrumbIterable.cpp
    Breadcrumb/BreadcrumbIterator.cpp
    Breadcrumb/BreadcrumbLayout.cpp
    Generated/PipsPager.properties.cpp
    Generated/PipsPagerTemplateSettings.properties.cpp
    PipsPager/PipsPager.cpp
    PipsPager/PipsPagerAutomationPeer.cpp
    PipsPager/PipsPagerTemplateSettings.cpp
    Generated/ImageIcon.properties.cpp
    ImageIcon/ImageIcon.cpp
    Generated/AnimatedIcon.properties.cpp
    AnimatedIcon/AnimatedIcon.cpp
    AnimatedIcon/AnimatedVisuals/AnimatedAcceptVisualSource.cpp
    AnimatedIcon/AnimatedVisuals/AnimatedGlobalNavigationButtonVisualSource.cpp
    AnimatedIcon/AnimatedVisuals/AnimatedBackVisualSource.cpp
    AnimatedIcon/AnimatedVisuals/AnimatedSettingsVisualSource.cpp
    AnimatedIcon/AnimatedVisuals/AnimatedFindVisualSource.cpp
    AnimatedIcon/AnimatedVisuals/AnimatedChevronDownSmallVisualSource.cpp
    AnimatedIcon/AnimatedVisuals/AnimatedChevronUpDownSmallVisualSource.cpp
    AnimatedIcon/AnimatedVisuals/AnimatedChevronRightDownSmallVisualSource.cpp
    Generated/MonochromaticOverlayPresenter.properties.cpp
    MonochromaticOverlayPresenter/MonochromaticOverlayPresenter.cpp
    Generated/WebView2.properties.cpp
    Generated/WebView2AutomationPeer.properties.cpp
    WebView2/WebView2.cpp
    WebView2/WebView2AutomationPeer.cpp
    Generated/ItemContainer.properties.cpp
    ItemContainer/ItemContainer.cpp
    ItemContainer/ItemContainerAutomationPeer.cpp
    ItemContainer/ItemContainerInvokedEventArgs.cpp
    Generated/AnnotatedScrollBar.properties.cpp
    Generated/AnnotatedScrollBarLabel.properties.cpp
    AnnotatedScrollBar/AnnotatedScrollBar.cpp
    AnnotatedScrollBar/AnnotatedScrollBarDetailLabelRequestedEventArgs.cpp
    AnnotatedScrollBar/AnnotatedScrollBarScrollingEventArgs.cpp
    AnnotatedScrollBar/AnnotatedScrollBarLabel.cpp
    AnnotatedScrollBar/AnnotatedScrollBarPanningInfo.cpp
    Generated/MapControl.properties.cpp
    Generated/MapElementsLayer.properties.cpp
    Generated/MapIcon.properties.cpp
    MapControl/MapControl.cpp
    MapControl/MapLayer.cpp
    MapControl/MapElement.cpp
    MapControl/MapElementClickEventArgs.cpp
    MapControl/MapControlMapServiceErrorOccurredEventArgs.cpp
    MapControl/MapElementsLayer.cpp
    MapControl/MapIcon.cpp
    Generated/SelectorBar.properties.cpp
    Generated/SelectorBarItem.properties.cpp
    SelectorBar/SelectorBar.cpp
    SelectorBar/SelectorBarItem.cpp
    SelectorBar/SelectorBarItemAutomationPeer.cpp
    SelectorBar/SelectorBarSelectionChangedEventArgs.cpp
    SelectorBar/SelectorBarTestHooks.cpp
    SelectorBar/SelectorBarTestHooksFactory.cpp
    Generated/TitleBar.properties.cpp
    Generated/TitleBarTemplateSettings.properties.cpp
    TitleBar/TitleBar.cpp
    TitleBar/TitleBarAutomationPeer.cpp
    TitleBar/TitleBarTemplateSettings.cpp
    Generated/InkCanvas.properties.cpp
    InkCanvas/InkCanvas.cpp
    InkCanvas/InkCanvasAutomationPeer.cpp
    InkCanvas/InkCommitScheduler.cpp
    InkCanvas/InkPresenter.cpp
    InkToolbar/InkToolbar.cpp
    InkToolbar/ButtonManager.cpp
    InkToolbar/InkToolbarToolButton.cpp
    InkToolbar/InkToolbarPenButton.cpp
    InkToolbar/InkToolbarToggleButton.cpp
    InkToolbar/InkToolbarMenuButton.cpp
    InkToolbar/InkToolbarFlyoutItem.cpp
    InkToolbar/InkToolbarEraserButton.cpp
    InkToolbar/InkToolbarStencilButton.cpp
    InkToolbar/InkToolbarPenConfigurationControl.cpp
    Generated/InkToolbar.properties.cpp
    Generated/InkToolbarAutomationPeer.properties.cpp
    Generated/InkToolbarBallpointPenButton.properties.cpp
    Generated/InkToolbarCustomPen.properties.cpp
    Generated/InkToolbarCustomPenButton.properties.cpp
    Generated/InkToolbarCustomToggleButton.properties.cpp
    Generated/InkToolbarRulerButton.properties.cpp
    Generated/InkToolbarCustomToolButton.properties.cpp
    Generated/InkToolbarEraserButton.properties.cpp
    Generated/InkToolbarFlyoutItem.properties.cpp
    Generated/InkToolbarFlyoutItemAutomationPeer.properties.cpp
    Generated/InkToolbarHighlighterButton.properties.cpp
    Generated/InkToolbarMenuButton.properties.cpp
    Generated/InkToolbarMenuButtonAutomationPeer.properties.cpp
    Generated/InkToolbarPenButton.properties.cpp
    Generated/InkToolbarToolButton.properties.cpp
    Generated/InkToolbarToolButtonAutomationPeer.properties.cpp
    Generated/InkToolbarPencilButton.properties.cpp
    Generated/InkToolbarPenConfigurationControl.properties.cpp
    Generated/InkToolbarStencilButton.properties.cpp
    Generated/InkToolbarStrokeWidthSlider.properties.cpp
    InkToolbar/InkToolbarAutomationPeer.cpp
    InkToolbar/InkToolbarStrokeWidthSlider.cpp
    InkToolbar/InkToolbarStrokeWidthSliderAutomationPeer.cpp
    dll/CommandingHelpers.cpp
    dll/MUXControlsFactory.cpp
    dll/dllmain.cpp
    dll/DoubleUtil.cpp
    dll/FloatUtil.cpp
    dll/RegUtil.cpp
    Generated/XamlControlsResources.properties.cpp
    dll/XamlControlsResources.cpp
    dll/XamlMetadataProvider.cpp
)
list(TRANSFORM _muxc_sources
    PREPEND "${WINUI_REPOSITORY_ROOT}/controls/dev/"
)
set_property(
    SOURCE "${WINUI_REPOSITORY_ROOT}/controls/dev/dll/XamlMetadataProvider.cpp"
    APPEND PROPERTY COMPILE_OPTIONS
        "$<$<COMPILE_LANG_AND_ID:CXX,Clang>:/clang:-Wno-missing-field-initializers>"
)
set(_muxc_chk_sources
    AnimatedIcon/AnimatedIconTestHooks.cpp
    ItemsView/ItemsViewTestHooks.cpp
    ItemsView/ItemsViewTestHooksFactory.cpp
    RadioButtons/RadioButtonsTestHooks.cpp
    ScrollPresenter/ScrollPresenterTestHooksExpressionAnimationStatusChangedEventArgs.cpp
    ScrollPresenter/ScrollPresenterTestHooks.cpp
    ScrollPresenter/ScrollPresenterTestHooksFactory.cpp
    ScrollPresenter/ScrollPresenterTestHooksAnchorEvaluatedEventArgs.cpp
    ScrollPresenter/ScrollPresenterTestHooksInteractionSourcesChangedEventArgs.cpp
    ScrollView/ScrollViewTestHooks.cpp
    ScrollView/ScrollViewTestHooksFactory.cpp
    SwipeControl/SwipeTestHooks.cpp
    SwipeControl/SwipeTestHooksFactory.cpp
    TeachingTip/TeachingTipTestHooks.cpp
)
foreach(_source IN LISTS _muxc_chk_sources)
    list(APPEND _muxc_sources
        "$<$<CONFIG:chk>:${WINUI_REPOSITORY_ROOT}/controls/dev/${_source}>"
    )
endforeach()
list(APPEND _muxc_sources
    "$<$<CONFIG:fre>:${WINUI_REPOSITORY_ROOT}/controls/dev/TestHooks/TestHooksReleaseStubs.cpp>"
)

set(_muxc_source_include_directories
    DllHost
    dll
    TestHooks
    Common
    SystemBackdropElement
    CommonStyles
    RatingControl
    InfoBadge
    NavigationView
    ColorPicker
    Collections
    CommandBarFlyout
    Effects
    PersonPicture
    ResourceHelper
    PullToRefresh/RefreshContainer
    PullToRefresh/RefreshVisualizer
    PullToRefresh/ScrollViewerIRefreshInfoProviderAdapter
    MenuBar
    Materials/Acrylic
    Materials/DesktopAcrylicBackdrop
    Materials/MicaBackdrop
    Materials/Reveal
    TreeView
    Telemetry
    ParallaxView
    ScrollPresenter
    ScrollView
    ItemsView
    Lights
    Repeater
    SwipeControl
    TwoPaneView
    PullToRefresh/PTRTracing
    SplitButton
    LayoutPanel
    WrapPanel
    DropDownButton
    RadioButtons
    IconSource
    Interactions/ButtonInteraction
    Interactions/SliderInteraction
    TeachingTip
    RadioMenuFlyoutItem
    AnimatedVisualPlayer
    TabView
    AutoSuggestBox
    ComboBox
    SplitView
    ProgressBar
    ProgressRing
    NumberBox
    RadialGradientBrush
    Expander
    PagerControl
    InfoBar
    Breadcrumb
    PipsPager
    ImageIcon
    AnimatedIcon
    MonochromaticOverlayPresenter
    WebView2
    ItemContainer
    AnnotatedScrollBar
    MapControl
    SelectorBar
    TitleBar
    InkCanvas
    InkToolbar
)
list(TRANSFORM _muxc_source_include_directories
    PREPEND "${WINUI_REPOSITORY_ROOT}/controls/dev/"
)

if("$ENV{NETFXSDKDir}" STREQUAL "")
    message(FATAL_ERROR "The initialized environment does not define NETFXSDKDir.")
endif()
file(TO_CMAKE_PATH "$ENV{NETFXSDKDir}" _netfx_sdk_root)

set(_muxc_output_directory
    "${CMAKE_BINARY_DIR}/$<CONFIG>/controls/dev/dll"
)
set(_muxc_resource
    "${_muxc_output_directory}/Microsoft.UI.Xaml.Controls.res"
)
set(_muxc_module "${_muxc_generated}/module.g.cpp")

function(_winui_configure_muxc_compile_target target generated_directory)
    winui_configure_controls_target("${target}" ${ARGN})
    target_link_libraries("${target}" PRIVATE
        WinUI::ProductVersion
        WinUI::NativeHeaders
        WinUI::MuxcProjections
    )
    target_include_directories("${target}" BEFORE PRIVATE
        "${generated_directory}"
        "${generated_directory}/Automation/Peers"
        "${generated_directory}/Controls"
        "${generated_directory}/Controls/Primitives"
        "${generated_directory}/Media"
        "${generated_directory}/XamlTypeInfo"
        "${generated_directory}/Microsoft/UI/Private/Composition/Effects"
        "${generated_directory}/Microsoft/UI/Private/Controls"
        "${generated_directory}/Microsoft/UI/Private/Media"
    )
    target_include_directories("${target}" PRIVATE
        "${WINUI_BUILD_ROOT}/$<CONFIG>/abi/com/inc"
        "${WINUI_REPOSITORY_ROOT}/controls/dev/Generated"
        "${WINUI_REPOSITORY_ROOT}/controls/dev/GeneratedExperimental"
        "${WINUI_REPOSITORY_ROOT}/controls/dev/dll"
        "${_muxc_generated}/Microsoft/UI/Private/Controls"
        "${_muxc_generated}/Controls"
        "${_muxc_generated}/Controls/Primitives"
        "${_muxc_generated}/Controls/ScrollPresenter"
        ${_muxc_source_include_directories}
        "${WINUI_REPOSITORY_ROOT}/controls/dev/inc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/inc"
        "${_muxc_output_directory}"
        "${WINUI_BUILD_ROOT}/Temp"
    )
    target_include_directories("${target}" SYSTEM BEFORE PRIVATE
        "${WINUI_TestInProductionStubRoot}/inc"
        "${WINUI_ControlsWilRoot}/include"
        "${WINUI_WebView2Root}/build/native/include-winrt"
        "${WINUI_WebView2Root}/build/native/include"
        "${WINUI_WilRoot}/include"
        "${WINUI_WINDOWS_SDK_INCLUDE}/um"
        "${WINUI_WINDOWS_SDK_INCLUDE}/shared"
        "${WINUI_WINDOWS_SDK_INCLUDE}/winrt"
        "${WINUI_WINDOWS_SDK_INCLUDE}/cppwinrt"
        "${_netfx_sdk_root}/Include/um/winrt"
        "${WINUI_IxpRoot}/include"
        "${WINUI_WinUIDetailsRoot}/build/native/include/LiftedIXP"
        "${WINUI_WinUIDetailsRoot}/build/native/include/Misc"
        "${WINUI_FrameworkUdkRoot}/include"
    )
    target_compile_definitions("${target}" PRIVATE
        INFOBADGE_INCLUDED
        NAVIGATIONVIEW_INCLUDED
        COMMANDBARFLYOUT_INCLUDED
        EFFECTS_INCLUDED
        PULLTOREFRESH_INCLUDED
        MENUBAR_INCLUDED
        MATERIALS_INCLUDED
        TREEVIEW_INCLUDED
        PARALLAXVIEW_INCUDED
        SCROLLPRESENTER_INCLUDED
        SCROLLVIEW_INCLUDED
        ITEMSVIEW_INCLUDED
        REPEATER_INCLUDED
        SWIPECONTROL_INCLUDED
        TWOPANEVIEW_INCLUDED
        ICONSOURCE_INCLUDED
        TEACHINGTIP_INCLUDED
        TABVIEW_INCLUDED
        SPLITVIEW_INCLUDED
        PROGRESSBAR_INCLUDED
        PROGRESSRING_INCLUDED
        RADIALGRADIENTBRUSH_INCLUDED
        EXPANDER_INCLUDED
        PAGERCONTROL_INCLUDED
        INFOBAR_INCLUDED
        BREADCRUMB_INCLUDED
        PipsPager_INCLUDED
        IMAGEICON_INCLUDED
        ANIMATEDICON_INCLUDED
        MonochromaticOverlayPresenter_INCLUDED
        WEBVIEW2_INCLUDED
        ITEMCONTAINER_INCLUDED
        ANNOTATEDSCROLLBAR_INCLUDED
        MAPCONTROL_INCLUDED
        SELECTORBAR_INCLUDED
        TITLEBAR_INCLUDED
    )
    target_compile_options("${target}" PRIVATE
        "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/FU${WINUI_VC_TOOLS_ROOT}/lib/x86/store/references/platform.winmd>"
    )
endfunction()

add_library(MuxcLightup OBJECT
    "${WINUI_REPOSITORY_ROOT}/controls/dev/ScrollView/ScrollViewLightup.cpp"
)
_winui_configure_muxc_compile_target(
    MuxcLightup
    "${_muxc_lightup_generated}"
    DISABLE_CODE_ANALYSIS
)

add_custom_command(
    OUTPUT "${_muxc_resource}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${_muxc_output_directory}"
    COMMAND
        WinUI::Rc
        /nologo
        /l0x0409
        "$<$<CONFIG:chk>:/DDEBUG;/DDBG>"
        /D_UNICODE
        /DUNICODE
        "/DWINUI_MAJOR_VERSION=${WINUI_ProductMajorVersion}"
        "/DWINUI_MINOR_VERSION=${WINUI_ProductMinorVersion}"
        "/DWINUI_BUILD_VERSION=${WINUI_ProductBuildVersion}"
        "/DWINUI_PATCH_VERSION=${WINUI_ProductPatchVersion}"
        "/I${WINUI_REPOSITORY_ROOT}/dxaml/xcp/inc"
        "/I${WINUI_BUILD_ROOT}/Temp"
        /fo "${_muxc_resource}"
        "${CMAKE_CURRENT_SOURCE_DIR}/Microsoft.UI.Xaml.Controls.rc"
    DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/Microsoft.UI.Xaml.Controls.rc"
        "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/inc/WinUIrc.ver"
        "${WINUI_PRODUCT_INFO_HEADER}"
        "${WINUI_SOURCE_REVISION_HEADER}"
        WinUI::Rc
        "${WINUI_RC_DLL}"
        WinUISourceRevisionHeader
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMAND_EXPAND_LISTS
    VERBATIM
)
set_source_files_properties(
    "${_muxc_module}"
    PROPERTIES
        GENERATED TRUE
)
winui_set_generated_external_objects(
    "${_muxc_resource}"
)

add_library(MicrosoftUIXamlControls SHARED
    ${_muxc_sources}
    "${_muxc_module}"
    "${CMAKE_CURRENT_SOURCE_DIR}/Microsoft.UI.Xaml.Controls.def"
    "${_muxc_resource}"
    "$<TARGET_OBJECTS:MuxcLightup>"
)
add_library(WinUI::MicrosoftUIXamlControls ALIAS MicrosoftUIXamlControls)
add_custom_target(MicrosoftUIXamlControlsResources DEPENDS "${_muxc_resource}")
add_dependencies(MicrosoftUIXamlControlsResources WinUISourceRevisionHeader)
add_dependencies(MicrosoftUIXamlControls MicrosoftUIXamlControlsResources)

_winui_configure_muxc_compile_target(
    MicrosoftUIXamlControls
    "${_muxc_generated}"
)
target_precompile_headers(MicrosoftUIXamlControls PRIVATE pch.h)

target_link_libraries(MicrosoftUIXamlControls PRIVATE
    WinUI::WebView2Loader
    user32
    mincore
    dxguid
    dcomp
    WinUI::XamlInternal2
    WindowsApp
    WindowsApp
    ucrt
    "$<TARGET_FILE:WinUI::SpectreLibCmt>"
    "$<TARGET_FILE:WinUI::SpectreLibCpmt>"
    "$<TARGET_FILE:WinUI::SpectreLibVcruntime>"
)
target_link_options(MicrosoftUIXamlControls PRIVATE
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/APPCONTAINER>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/DEBUG:FULL>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/DEFAULTLIB:ucrt.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/GUARD:CF>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/INCREMENTAL:NO>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/MANIFEST:NO>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/MAP:${_muxc_output_directory}/Microsoft.UI.Xaml.Controls.map>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:libucrt.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:libucrtd.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:libcmt.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:libcmtd.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:libcpmt.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:libcpmtd.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:ucrt.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:ucrtd.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:msvcrt.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:msvcrtd.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:msvcprt.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:msvcprtd.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:vccorlib.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/NODEFAULTLIB:vccorlibd.lib>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/SUBSYSTEM:CONSOLE,6.02>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/TLBID:1>"
    "$<$<LINK_LANG_AND_ID:CXX,MSVC>:/WINMD>"
    "$<$<LINK_LANG_AND_ID:CXX,MSVC>:/WINMDFILE:${_muxc_output_directory}/Microsoft.UI.Xaml.Controls.winmd>"
    "$<$<AND:$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>,$<CONFIG:chk>>:/OPT:NOREF;/OPT:NOICF>"
    "$<$<AND:$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>,$<CONFIG:fre>>:/OPT:REF;/OPT:ICF>"
    "$<$<AND:$<LINK_LANG_AND_ID:CXX,MSVC>,$<CONFIG:fre>>:/LTCGOUT:${_muxc_output_directory}/Microsoft.UI.Xaml.Controls.iobj;/DEBUGTYPE:CV,FIXUP>"
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/Brepro>"
)
set_target_properties(MicrosoftUIXamlControls PROPERTIES
    COMPILE_PDB_NAME vc143
    LINK_LIBRARIES_STRATEGY REORDER_MINIMALLY
    OUTPUT_NAME Microsoft.UI.Xaml.Controls
    PDB_NAME Microsoft.UI.Xaml.Controls
    PREFIX ""
)
winui_set_target_output_directory(
    MicrosoftUIXamlControls
    controls/dev/dll
)
winui_enable_pgo(
    MicrosoftUIXamlControls
    DATABASE Microsoft.UI.Xaml.Controls.pgd
    OUTPUT_DIRECTORY controls/dev/dll
)

add_custom_target(Muxc DEPENDS MicrosoftUIXamlControls)
