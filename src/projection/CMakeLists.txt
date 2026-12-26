# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

if(NOT TARGET WinUI::ProductMetadata)
    message(FATAL_ERROR "Product projection requires WinUI::ProductMetadata.")
endif()

foreach(_name IN ITEMS
    WINUI_CsWinRTRoot
    WINUI_DotNetSdkRoot
    WINUI_FoundationMetadataRoot
    WINUI_FoundationRoot
    WINUI_ILLinkAnalyzersRoot
    WINUI_IxpMetadataRoot
    WINUI_IxpRoot
    WINUI_Net6TargetingPackRoot
    WINUI_ProductAssemblyFileVersion
    WINUI_ProductAssemblyVersion
    WINUI_ProjectionAssemblyTitle
    WINUI_SOURCE_LINK_FILE
    WINUI_WebView2Projection
    WINUI_WebView2Root
    WINUI_WINDOWS_SDK_REFERENCES
    WINUI_WindowsAppSdkTargetFrameworkMoniker
    WINUI_WindowsAppSdkTargetPlatformVersion
    WINUI_WindowsSdkNetRefPackRoot
    WINUI_WindowsTargetPlatformMinVersion
    WINUI_WinUIDetailsRoot
)
    if(NOT DEFINED "${_name}" OR "${${_name}}" STREQUAL "")
        message(FATAL_ERROR "Product projection requires ${_name}.")
    endif()
endforeach()

file(TO_CMAKE_PATH "${WINUI_CsWinRTRoot}" _cswinrt_root)
file(TO_CMAKE_PATH "${WINUI_DotNetSdkRoot}" _dotnet_sdk_root)
file(TO_CMAKE_PATH
    "${WINUI_FoundationMetadataRoot}"
    _foundation_metadata_root
)
file(TO_CMAKE_PATH "${WINUI_FoundationRoot}" _foundation_root)
file(TO_CMAKE_PATH "${WINUI_ILLinkAnalyzersRoot}" _illink_analyzers_root)
file(TO_CMAKE_PATH "${WINUI_IxpMetadataRoot}" _ixp_metadata_root)
file(TO_CMAKE_PATH "${WINUI_IxpRoot}" _ixp_root)
file(TO_CMAKE_PATH
    "${WINUI_Net6TargetingPackRoot}"
    _net6_targeting_pack_root
)
file(TO_CMAKE_PATH "${WINUI_SOURCE_LINK_FILE}" _source_link)
file(TO_CMAKE_PATH "${WINUI_WebView2Projection}" _webview_projection)
file(TO_CMAKE_PATH "${WINUI_WebView2Root}" _webview_root)
file(TO_CMAKE_PATH "${WINUI_WINDOWS_SDK_REFERENCES}" _windows_sdk_references)
file(TO_CMAKE_PATH
    "${WINUI_WindowsSdkNetRefPackRoot}"
    _windows_sdk_net_ref_pack_root
)
file(TO_CMAKE_PATH "${WINUI_WinUIDetailsRoot}" _details_root)

set(_projection_root "${WINUI_BUILD_ROOT}/product/projection")
set(_projection_sources "${_projection_root}/sources")
set(_source_working "${_projection_root}/source-working")
set(_source_state_root "${_projection_root}/source-state")
set(_source_manifest "${_source_state_root}/manifest.txt")
set(_source_state "${_source_state_root}/state.txt")
set(_source_stamp "${_source_state_root}/stamp.txt")
set(_source_sentinel "${_projection_sources}/InitalizeProjection.cs")
set(_source_response
    "${CMAKE_CURRENT_BINARY_DIR}/ProductProjectionSources.rsp"
)
set(_source_expected
    "${CMAKE_CURRENT_BINARY_DIR}/ProductProjectionSources.expected.txt"
)

set(_cswinrt "${_cswinrt_root}/cswinrt.exe")
set(_optimizer_directory
    "${_cswinrt_root}/build/tools/IIDOptimizer"
)
set(_optimizer "${_optimizer_directory}/IIDOptimizer.exe")
set(_key_file "${WINUI_REPOSITORY_ROOT}/eng/key.snk")
set(_analysis_config
    "${_dotnet_sdk_root}/Sdks/Microsoft.NET.Sdk/analyzers/build/config/analysislevel_6_default.globalconfig"
)
set(_core_webview_source
    "${CMAKE_CURRENT_SOURCE_DIR}/CoreWebView2TypeForwarders.cs"
)
set(_windows_ui_source
    "${CMAKE_CURRENT_SOURCE_DIR}/WindowsUITypeForwarders.cs"
)

set(_text_metadata
    "${_details_root}/lib/uap10.0/Microsoft.UI.Text.winmd"
)
set(_mrt_metadata
    "${_foundation_metadata_root}/Microsoft.Windows.ApplicationModel.Resources.winmd"
)
set(_webview_metadata
    "${_webview_root}/lib/Microsoft.Web.WebView2.Core.winmd"
)
set(_ixp_foundation_metadata
    "${_ixp_metadata_root}/Microsoft.Foundation.winmd"
)
set(_ixp_graphics_metadata
    "${_ixp_metadata_root}/Microsoft.Graphics.winmd"
)
set(_ixp_ui_metadata
    "${_ixp_metadata_root}/Microsoft.UI.winmd"
)
set(_static_metadata
    "${_text_metadata}"
    "${_mrt_metadata}"
    "${_webview_metadata}"
    "${_ixp_foundation_metadata}"
    "${_ixp_graphics_metadata}"
    "${_ixp_ui_metadata}"
)

get_property(
    _product_metadata
    TARGET WinUIProductMetadataUsage
    PROPERTY WINUI_PRODUCT_METADATA_PUBLIC_OUTPUTS
)
if(NOT _product_metadata OR _product_metadata MATCHES "-NOTFOUND$")
    message(FATAL_ERROR "WinUI::ProductMetadata has no public outputs.")
endif()
set(_cswinrt_metadata
    ${_static_metadata}
    ${_product_metadata}
    "${_webview_metadata}"
)

set(_target_framework "${WINUI_WindowsAppSdkTargetFrameworkMoniker}")
set(_ixp_projection
    "${_ixp_root}/lib/${_target_framework}/Microsoft.InteractiveExperiences.Projection.dll"
)
set(_mrt_projection
    "${_foundation_root}/lib/${_target_framework}/Microsoft.Windows.ApplicationModel.Resources.Projection.dll"
)
set(_sdk_net_root "${_windows_sdk_net_ref_pack_root}/lib/net6.0")
set(_windows_sdk_net_reference
    "${_sdk_net_root}/Microsoft.Windows.SDK.NET.dll"
)
set(_winrt_runtime "${_sdk_net_root}/WinRT.Runtime.dll")
set(_net6_references "${_net6_targeting_pack_root}/ref/net6.0")

foreach(_input IN LISTS _static_metadata)
    if(NOT EXISTS "${_input}")
        message(FATAL_ERROR "Product projection input does not exist: ${_input}")
    endif()
endforeach()
foreach(_input IN ITEMS
    "${_cswinrt}"
    "${_optimizer}"
    "${_key_file}"
    "${_analysis_config}"
    "${_core_webview_source}"
    "${_windows_ui_source}"
    "${_ixp_projection}"
    "${_mrt_projection}"
    "${_webview_projection}"
    "${_windows_sdk_net_reference}"
    "${_winrt_runtime}"
)
    if(NOT EXISTS "${_input}")
        message(FATAL_ERROR "Product projection input does not exist: ${_input}")
    endif()
endforeach()

winui_add_imported_executable(WinUI::CsWinRT "${_cswinrt}")
winui_add_imported_executable(WinUI::IIDOptimizer "${_optimizer}")

file(GLOB
    _windows_sdk_metadata
    CONFIGURE_DEPENDS
    LIST_DIRECTORIES false
    "${_windows_sdk_references}/*.winmd"
)
file(GLOB
    _optimizer_inputs
    CONFIGURE_DEPENDS
    LIST_DIRECTORIES false
    "${_optimizer_directory}/*.dll"
    "${_optimizer_directory}/*.json"
)
list(APPEND _optimizer_inputs WinUI::IIDOptimizer)

set(_cswinrt_response_lines
    "-target net6.0"
    "-input \"${_windows_sdk_references}\""
)
foreach(_metadata IN LISTS _cswinrt_metadata)
    list(APPEND _cswinrt_response_lines "-input \"${_metadata}\"")
endforeach()
list(APPEND _cswinrt_response_lines
    "-output \"${_source_working}\""
    "-exclude Windows"
    "-exclude Microsoft"
    "-include Microsoft.UI.Private"
    "-include Microsoft.UI.Text"
    "-include Microsoft.UI.Xaml"
    "-include Windows.Foundation.Metadata.AttributeNameAttribute"
    "-include Windows.Foundation.Metadata.AttributeName"
)
winui_write_utf8_lines("${_source_response}" ${_cswinrt_response_lines})
winui_write_utf8_lines("${_source_expected}" "InitalizeProjection.cs")

winui_add_generated_state(ProductProjectionSources-state
    ROOT "${_projection_sources}"
    MANIFEST "${_source_manifest}"
    STATE "${_source_state}"
)
add_custom_command(
    OUTPUT
        "${_source_sentinel}"
        "${_source_manifest}"
        "${_source_stamp}"
    COMMAND
        "${CMAKE_COMMAND}" -E rm -rf "${_source_working}"
    COMMAND
        "${CMAKE_COMMAND}" -E make_directory
        "${_source_working}"
        "${_source_state_root}"
    COMMAND
        WinUI::CsWinRT "@${_source_response}"
    COMMAND
        "${CMAKE_COMMAND}"
        "-DSOURCE=${_source_working}"
        "-DDESTINATION=${_projection_sources}"
        "-DEXPECTED=${_source_expected}"
        "-DMANIFEST=${_source_manifest}"
        "-DSTATE=${_source_state}"
        -P "${WINUI_PUBLISH_GENERATED_SCRIPT}"
    COMMAND
        "${CMAKE_COMMAND}" -E touch "${_source_stamp}"
    DEPENDS
        ProductMetadata-public
        ProductProjectionSources-state
        "${_source_state}"
        WinUI::CsWinRT
        "${_source_response}"
        "${_source_expected}"
        ${_cswinrt_metadata}
        ${_windows_sdk_metadata}
        "${WINUI_PUBLISH_GENERATED_SCRIPT}"
    COMMENT "Generating C#/WinRT product projection sources"
    VERBATIM
)
add_custom_target(
    ProductProjectionSources
    DEPENDS
        "${_source_sentinel}"
        "${_source_manifest}"
        "${_source_stamp}"
)
add_custom_target(ProductProjectionSources-inputs DEPENDS
    "${_source_response}"
    "${_source_expected}"
)
add_dependencies(
    ProductProjectionSources
    ProductProjectionSources-inputs
    ProductMetadata-public
    ProductProjectionSources-state
)

set(_references
    "${_net6_references}/Microsoft.CSharp.dll"
    "${_ixp_projection}"
    "${_net6_references}/Microsoft.VisualBasic.Core.dll"
    "${_net6_references}/Microsoft.VisualBasic.dll"
    "${_webview_projection}"
    "${_net6_references}/Microsoft.Win32.Primitives.dll"
    "${_net6_references}/Microsoft.Win32.Registry.dll"
    "${_mrt_projection}"
    "${_windows_sdk_net_reference}"
)
set(_net6_reference_names
    mscorlib.dll
    netstandard.dll
    System.AppContext.dll
    System.Buffers.dll
    System.Collections.Concurrent.dll
    System.Collections.dll
    System.Collections.Immutable.dll
    System.Collections.NonGeneric.dll
    System.Collections.Specialized.dll
    System.ComponentModel.Annotations.dll
    System.ComponentModel.DataAnnotations.dll
    System.ComponentModel.dll
    System.ComponentModel.EventBasedAsync.dll
    System.ComponentModel.Primitives.dll
    System.ComponentModel.TypeConverter.dll
    System.Configuration.dll
    System.Console.dll
    System.Core.dll
    System.Data.Common.dll
    System.Data.DataSetExtensions.dll
    System.Data.dll
    System.Diagnostics.Contracts.dll
    System.Diagnostics.Debug.dll
    System.Diagnostics.DiagnosticSource.dll
    System.Diagnostics.FileVersionInfo.dll
    System.Diagnostics.Process.dll
    System.Diagnostics.StackTrace.dll
    System.Diagnostics.TextWriterTraceListener.dll
    System.Diagnostics.Tools.dll
    System.Diagnostics.TraceSource.dll
    System.Diagnostics.Tracing.dll
    System.dll
    System.Drawing.dll
    System.Drawing.Primitives.dll
    System.Dynamic.Runtime.dll
    System.Formats.Asn1.dll
    System.Globalization.Calendars.dll
    System.Globalization.dll
    System.Globalization.Extensions.dll
    System.IO.Compression.Brotli.dll
    System.IO.Compression.dll
    System.IO.Compression.FileSystem.dll
    System.IO.Compression.ZipFile.dll
    System.IO.dll
    System.IO.FileSystem.AccessControl.dll
    System.IO.FileSystem.dll
    System.IO.FileSystem.DriveInfo.dll
    System.IO.FileSystem.Primitives.dll
    System.IO.FileSystem.Watcher.dll
    System.IO.IsolatedStorage.dll
    System.IO.MemoryMappedFiles.dll
    System.IO.Pipes.AccessControl.dll
    System.IO.Pipes.dll
    System.IO.UnmanagedMemoryStream.dll
    System.Linq.dll
    System.Linq.Expressions.dll
    System.Linq.Parallel.dll
    System.Linq.Queryable.dll
    System.Memory.dll
    System.Net.dll
    System.Net.Http.dll
    System.Net.Http.Json.dll
    System.Net.HttpListener.dll
    System.Net.Mail.dll
    System.Net.NameResolution.dll
    System.Net.NetworkInformation.dll
    System.Net.Ping.dll
    System.Net.Primitives.dll
    System.Net.Requests.dll
    System.Net.Security.dll
    System.Net.ServicePoint.dll
    System.Net.Sockets.dll
    System.Net.WebClient.dll
    System.Net.WebHeaderCollection.dll
    System.Net.WebProxy.dll
    System.Net.WebSockets.Client.dll
    System.Net.WebSockets.dll
    System.Numerics.dll
    System.Numerics.Vectors.dll
    System.ObjectModel.dll
    System.Reflection.DispatchProxy.dll
    System.Reflection.dll
    System.Reflection.Emit.dll
    System.Reflection.Emit.ILGeneration.dll
    System.Reflection.Emit.Lightweight.dll
    System.Reflection.Extensions.dll
    System.Reflection.Metadata.dll
    System.Reflection.Primitives.dll
    System.Reflection.TypeExtensions.dll
    System.Resources.Reader.dll
    System.Resources.ResourceManager.dll
    System.Resources.Writer.dll
    System.Runtime.CompilerServices.Unsafe.dll
    System.Runtime.CompilerServices.VisualC.dll
    System.Runtime.dll
    System.Runtime.Extensions.dll
    System.Runtime.Handles.dll
    System.Runtime.InteropServices.dll
    System.Runtime.InteropServices.RuntimeInformation.dll
    System.Runtime.Intrinsics.dll
    System.Runtime.Loader.dll
    System.Runtime.Numerics.dll
    System.Runtime.Serialization.dll
    System.Runtime.Serialization.Formatters.dll
    System.Runtime.Serialization.Json.dll
    System.Runtime.Serialization.Primitives.dll
    System.Runtime.Serialization.Xml.dll
    System.Security.AccessControl.dll
    System.Security.Claims.dll
    System.Security.Cryptography.Algorithms.dll
    System.Security.Cryptography.Cng.dll
    System.Security.Cryptography.Csp.dll
    System.Security.Cryptography.Encoding.dll
    System.Security.Cryptography.OpenSsl.dll
    System.Security.Cryptography.Primitives.dll
    System.Security.Cryptography.X509Certificates.dll
    System.Security.dll
    System.Security.Principal.dll
    System.Security.Principal.Windows.dll
    System.Security.SecureString.dll
    System.ServiceModel.Web.dll
    System.ServiceProcess.dll
    System.Text.Encoding.CodePages.dll
    System.Text.Encoding.dll
    System.Text.Encoding.Extensions.dll
    System.Text.Encodings.Web.dll
    System.Text.Json.dll
    System.Text.RegularExpressions.dll
    System.Threading.Channels.dll
    System.Threading.dll
    System.Threading.Overlapped.dll
    System.Threading.Tasks.Dataflow.dll
    System.Threading.Tasks.dll
    System.Threading.Tasks.Extensions.dll
    System.Threading.Tasks.Parallel.dll
    System.Threading.Thread.dll
    System.Threading.ThreadPool.dll
    System.Threading.Timer.dll
    System.Transactions.dll
    System.Transactions.Local.dll
    System.ValueTuple.dll
    System.Web.dll
    System.Web.HttpUtility.dll
    System.Windows.dll
    System.Xml.dll
    System.Xml.Linq.dll
    System.Xml.ReaderWriter.dll
    System.Xml.Serialization.dll
    System.Xml.XDocument.dll
    System.Xml.XmlDocument.dll
    System.Xml.XmlSerializer.dll
    System.Xml.XPath.dll
    System.Xml.XPath.XDocument.dll
    WindowsBase.dll
)
foreach(_name IN LISTS _net6_reference_names)
    list(APPEND _references "${_net6_references}/${_name}")
endforeach()
list(APPEND _references "${_winrt_runtime}")

set(_analyzers
    "${_dotnet_sdk_root}/Sdks/Microsoft.NET.Sdk/analyzers/Microsoft.CodeAnalysis.CSharp.NetAnalyzers.dll"
    "${_dotnet_sdk_root}/Sdks/Microsoft.NET.Sdk/analyzers/Microsoft.CodeAnalysis.NetAnalyzers.dll"
    "${_illink_analyzers_root}/analyzers/dotnet/cs/ILLink.CodeFixProvider.dll"
    "${_illink_analyzers_root}/analyzers/dotnet/cs/ILLink.RoslynAnalyzer.dll"
    "${_net6_targeting_pack_root}/analyzers/dotnet/cs/System.Text.Json.SourceGeneration.dll"
    "${_windows_sdk_net_ref_pack_root}/analyzers/dotnet/cs/WinRT.SourceGenerator.dll"
)
foreach(_input IN LISTS _references _analyzers)
    if(NOT EXISTS "${_input}")
        message(FATAL_ERROR "Product projection input does not exist: ${_input}")
    endif()
endforeach()

set(_object_root "${_projection_root}/@CONFIG@/obj")
set(_raw_assembly "${_object_root}/Microsoft.WinUI.dll")
set(_raw_pdb "${_object_root}/Microsoft.WinUI.pdb")
set(_raw_reference "${_object_root}/Microsoft.WinUI.ref.dll")
set(_compiler_response
    "${CMAKE_CURRENT_BINARY_DIR}/ProductProjection.@CONFIG@.rsp"
)
set(_assembly_info
    "${_object_root}/Microsoft.WinUI.AssemblyInfo.cs"
)
set(_framework_info
    "${_object_root}/.NETCoreApp,Version=v6.0.AssemblyAttributes.cs"
)
set(_revision "${_object_root}/RevisionInfo.g.cs")
set(_editor_config
    "${_object_root}/Microsoft.WinUI.GeneratedMSBuildEditorConfig.editorconfig"
)

winui_add_managed_revision(ProductProjectionRevision
    OUTPUT "${_revision}"
    VERSION "${WINUI_ProductAssemblyVersion}"
)

set(_compiler_options_before_configuration
    "/unsafe+"
    "/checked-"
    "/nowarn:0108,0618,0628,8305,1701,1702"
    "/fullpaths"
    "/nostdlib+"
    "/platform:AnyCPU"
    "/errorreport:prompt"
    "/warn:4"
)
set(_compiler_options_before_optimization
    "/highentropyva+"
    "/debug-"
    "/debug:Full"
    "/filealign:512"
    "/keyfile:\"${_key_file}\""
)
set(_compiler_options_after_optimization
    "/refout:\"${_raw_reference}\""
    "/target:library"
    "/warnaserror-"
    "/utf8output"
    "/deterministic+"
    "/sourcelink:\"${_source_link}\""
    "/langversion:preview"
    "/analyzerconfig:\"${_editor_config}\""
    "/analyzerconfig:\"${_analysis_config}\""
)
set(_managed_defines
    "MUX_PRERELEASE__WINUI_MANAGED_SEMICOLON__WINUI_PRERELEASE__WINUI_MANAGED_SEMICOLON__TRACE__WINUI_MANAGED_SEMICOLON__@CONFIGURATION_DEFINE@__WINUI_MANAGED_SEMICOLON__NET__WINUI_MANAGED_SEMICOLON__NET6_0__WINUI_MANAGED_SEMICOLON__NETCOREAPP__WINUI_MANAGED_SEMICOLON__WINDOWS__WINUI_MANAGED_SEMICOLON__WINDOWS10_0_17763_0__WINUI_MANAGED_SEMICOLON__NET5_0_OR_GREATER__WINUI_MANAGED_SEMICOLON__NET6_0_OR_GREATER__WINUI_MANAGED_SEMICOLON__NETCOREAPP1_0_OR_GREATER__WINUI_MANAGED_SEMICOLON__NETCOREAPP1_1_OR_GREATER__WINUI_MANAGED_SEMICOLON__NETCOREAPP2_0_OR_GREATER__WINUI_MANAGED_SEMICOLON__NETCOREAPP2_1_OR_GREATER__WINUI_MANAGED_SEMICOLON__NETCOREAPP2_2_OR_GREATER__WINUI_MANAGED_SEMICOLON__NETCOREAPP3_0_OR_GREATER__WINUI_MANAGED_SEMICOLON__NETCOREAPP3_1_OR_GREATER__WINUI_MANAGED_SEMICOLON__WINDOWS10_0_17763_0_OR_GREATER__WINUI_MANAGED_SEMICOLON__WINDOWS8_0_OR_GREATER__WINUI_MANAGED_SEMICOLON__WINDOWS7_0_OR_GREATER"
)
string(REPLACE "@CONFIGURATION_DEFINE@" "DEBUG" _chk_defines "${_managed_defines}")
string(REPLACE "@CONFIGURATION_DEFINE@" "RELEASE" _fre_defines "${_managed_defines}")
set(_chk_options
    ${_compiler_options_before_configuration}
    "/define:${_chk_defines}"
    ${_compiler_options_before_optimization}
    "/optimize-"
    ${_compiler_options_after_optimization}
)
set(_fre_options
    ${_compiler_options_before_configuration}
    "/define:${_fre_defines}"
    ${_compiler_options_before_optimization}
    "/optimize+"
    ${_compiler_options_after_optimization}
)

set(_assembly_attributes
    "[assembly: System.Reflection.AssemblyMetadata(\"IsTrimmable\", \"True\")]"
    "[assembly: System.Reflection.AssemblyCompanyAttribute(\"Microsoft.WinUI\")]"
    "[assembly: System.Reflection.AssemblyConfigurationAttribute(\"@BUILD_CONFIGURATION@\")]"
    "[assembly: System.Reflection.AssemblyCopyrightAttribute(\"Copyright (c) Microsoft Corporation. All rights reserved.\")]"
    "[assembly: System.Reflection.AssemblyFileVersionAttribute(\"${WINUI_ProductAssemblyFileVersion}\")]"
    "[assembly: System.Reflection.AssemblyProductAttribute(\"Microsoft.WinUI\")]"
    "[assembly: System.Reflection.AssemblyTitleAttribute(\"${WINUI_ProjectionAssemblyTitle}\")]"
    "[assembly: System.Reflection.AssemblyVersionAttribute(\"${WINUI_ProductAssemblyVersion}\")]"
    "[assembly: System.Runtime.Versioning.TargetPlatformAttribute(\"Windows${WINUI_WindowsAppSdkTargetPlatformVersion}\")]"
    "[assembly: System.Runtime.Versioning.SupportedOSPlatformAttribute(\"Windows${WINUI_WindowsTargetPlatformMinVersion}\")]"
)
set(_framework_attributes
    "[assembly: global::System.Runtime.Versioning.TargetFrameworkAttribute(\".NETCoreApp,Version=v6.0\", FrameworkDisplayName = \".NET 6.0\")]"
)
set(_editor_config_lines
    "is_global = true"
    "build_property.EnableAotAnalyzer = "
    "build_property.EnableSingleFileAnalyzer = "
    "build_property.EnableTrimAnalyzer = true"
    "build_property.IncludeAllContentForSelfExtract = "
    "build_property.CsWinRTAotOptimizerEnabled = true"
    "build_property.CsWinRTAotExportsEnabled = false"
    "build_property.CsWinRTRcwFactoryFallbackGeneratorForceOptIn = false"
    "build_property.CsWinRTRcwFactoryFallbackGeneratorForceOptOut = false"
    "build_property.CsWinRTCcwLookupTableGeneratorEnabled = false"
    "build_property.CsWinRTMergeReferencedActivationFactories = false"
    "build_property.CsWinRTAotWarningLevel = 0"
    "build_property.TargetFramework = ${WINUI_WindowsAppSdkTargetFrameworkMoniker}"
    "build_property.TargetPlatformMinVersion = ${WINUI_WindowsTargetPlatformMinVersion}"
    "build_property.UsingMicrosoftNETSdkWeb = "
    "build_property.ProjectTypeGuids = "
    "build_property.InvariantGlobalization = "
    "build_property.PlatformNeutralAssembly = "
    "build_property.EnforceExtendedAnalyzerRules = "
    "build_property._SupportedPlatformList = Linux,macOS,Windows"
    "build_property.RootNamespace = Microsoft.WinUI"
    "build_property.ProjectDir = ${CMAKE_CURRENT_SOURCE_DIR}/"
    "build_property.EnableComHosting = "
    "build_property.EnableGeneratedComInterfaceComImportInterop = "
    "build_property.CsWinRTUseWindowsUIXamlProjections = false"
    "build_property.EffectiveAnalysisLevelStyle = 6.0"
    "build_property.EnableCodeStyleSeverity = "
)

winui_add_managed_assembly(ProductProjectionCompile
    OUTPUT "${_raw_assembly}"
    PDB "${_raw_pdb}"
    RESPONSE "${_compiler_response}"
    ASSEMBLY_INFO "${_assembly_info}"
    FRAMEWORK_INFO "${_framework_info}"
    EDITOR_CONFIG "${_editor_config}"
    ADDITIONAL_OUTPUTS "${_raw_reference}"
    SOURCES
        "${_core_webview_source}"
        "${_windows_ui_source}"
    RESPONSE_SOURCES "${_projection_sources}/*.cs"
    TRAILING_SOURCES "${_revision}"
    REFERENCES ${_references}
    ANALYZERS ${_analyzers}
    TRAILING_OPTIONS
        "/embed:\"${_projection_sources}/*.cs\""
        "/embed:\"${_framework_info}\""
        "/embed:\"${_assembly_info}\""
        "/embed:\"${_revision}\""
        "/warnaserror+:NU1605"
    CHK_OPTIONS ${_chk_options}
    FRE_OPTIONS ${_fre_options}
    INPUTS
        "${_source_manifest}"
        "${_source_stamp}"
        "${_key_file}"
        "${_analysis_config}"
        "${_source_link}"
    DEPENDS
        ProductProjectionRevision
        ProductProjectionSources
        WinUISourceLink
    ASSEMBLY_ATTRIBUTES ${_assembly_attributes}
    FRAMEWORK_ATTRIBUTES ${_framework_attributes}
    EDITOR_CONFIG_LINES ${_editor_config_lines}
)

set(_optimizer_responses)
foreach(_configuration IN LISTS WINUI_BUILD_CONFIGURATIONS)
    set(_raw_configuration_root
        "${_projection_root}/${_configuration}/obj"
    )
    set(_optimizer_configuration_output
        "${_projection_root}/${_configuration}/IIDOptimizer"
    )
    set(_optimizer_response
        "${CMAKE_CURRENT_BINARY_DIR}/ProductProjectionOptimizer.${_configuration}.rsp"
    )
    set(_optimizer_response_lines
        "--target"
        "${_raw_configuration_root}/Microsoft.WinUI.dll"
        "--outdir"
        "${_optimizer_configuration_output}"
    )
    foreach(_reference IN LISTS _references)
        list(APPEND _optimizer_response_lines "--refs" "${_reference}")
    endforeach()
    winui_write_utf8_lines(
        "${_optimizer_response}"
        ${_optimizer_response_lines}
    )
    list(APPEND _optimizer_responses
        "$<$<CONFIG:${_configuration}>:${_optimizer_response}>"
    )
endforeach()

set(_raw_configuration_root "${_projection_root}/$<CONFIG>/obj")
set(_optimizer_output "${_projection_root}/$<CONFIG>/IIDOptimizer")
set(_optimizer_response
    "${CMAKE_CURRENT_BINARY_DIR}/ProductProjectionOptimizer.$<CONFIG>.rsp"
)
set(_published_root
    "${_projection_root}/$<CONFIG>/product/projection"
)
set(_published_assembly "${_published_root}/Microsoft.WinUI.dll")
set(_published_pdb "${_published_root}/Microsoft.WinUI.pdb")
add_custom_command(
    OUTPUT
        "${_published_assembly}"
        "${_published_pdb}"
    COMMAND
        "${CMAKE_COMMAND}"
        "-DEXECUTABLE=$<TARGET_FILE:WinUI::IIDOptimizer>"
        "-DRESPONSE=${_optimizer_response}"
        "-DOPTIMIZER_OUTPUT_DIRECTORY=${_optimizer_output}"
        "-DOPTIMIZED_ASSEMBLY=${_optimizer_output}/Microsoft.WinUI.dll"
        "-DOPTIMIZED_PDB=${_optimizer_output}/Microsoft.WinUI.pdb"
        "-DRAW_ASSEMBLY=${_raw_configuration_root}/Microsoft.WinUI.dll"
        "-DRAW_PDB=${_raw_configuration_root}/Microsoft.WinUI.pdb"
        "-DOUTPUT_ASSEMBLY=${_published_assembly}"
        "-DOUTPUT_PDB=${_published_pdb}"
        -P "${WINUI_RUN_MANAGED_OPTIMIZER_SCRIPT}"
    DEPENDS
        ProductProjectionCompile
        "${_raw_configuration_root}/Microsoft.WinUI.dll"
        "${_raw_configuration_root}/Microsoft.WinUI.pdb"
        "${_optimizer_response}"
        ${_references}
        ${_optimizer_inputs}
        "${WINUI_RUN_MANAGED_OPTIMIZER_SCRIPT}"
    COMMENT "Optimizing product projection"
    VERBATIM
)
add_custom_target(
    ProductProjectionAssembly
    DEPENDS
        "${_published_assembly}"
        "${_published_pdb}"
)
add_custom_target(ProductProjectionAssembly-inputs DEPENDS ${_optimizer_responses})
add_dependencies(ProductProjectionAssembly
    ProductProjectionAssembly-inputs
    ProductProjectionCompile
)

set(_published_reference
    "${_projection_root}/$<CONFIG>/product/projection/ref/Microsoft.WinUI.dll"
)
string(REPLACE "@CONFIG@" "$<CONFIG>" _raw_reference "${_raw_reference}")
add_custom_command(
    OUTPUT "${_published_reference}"
    COMMAND
        "${CMAKE_COMMAND}"
        "-DSOURCE=${_raw_reference}"
        "-DDESTINATION=${_published_reference}"
        -P "${WINUI_MANAGED_COPY_FILE_SCRIPT}"
    DEPENDS
        ProductProjectionCompile
        "${_raw_reference}"
        "${WINUI_MANAGED_COPY_FILE_SCRIPT}"
    VERBATIM
)
add_custom_target(ProductProjectionReference DEPENDS "${_published_reference}")
add_dependencies(ProductProjectionReference ProductProjectionCompile)

winui_add_managed_stage(ProductProjectionRuntime
    DESTINATION "${_projection_root}/@CONFIG@/product/projection"
    SOURCES
        "${_webview_projection}"
        "${_mrt_projection}"
        "${_windows_sdk_net_reference}"
        "${_winrt_runtime}"
)

add_custom_target(ProductProjection)
add_dependencies(
    ProductProjection
    ProductProjectionAssembly
    ProductProjectionReference
    ProductProjectionRuntime
)

add_library(WinUIProductProjectionUsage INTERFACE)
add_library(WinUI::ProductProjection ALIAS WinUIProductProjectionUsage)
add_dependencies(WinUIProductProjectionUsage ProductProjection)
set_property(
    TARGET WinUIProductProjectionUsage
    PROPERTY WINUI_PROJECTION_ROOT
    "${_projection_root}/$<CONFIG>/product/projection"
)
set_property(
    TARGET WinUIProductProjectionUsage
    PROPERTY WINUI_PROJECTION_ASSEMBLY
    "${_projection_root}/$<CONFIG>/product/projection/Microsoft.WinUI.dll"
)
set_property(
    TARGET WinUIProductProjectionUsage
    PROPERTY WINUI_PROJECTION_REFERENCE
    "${_projection_root}/$<CONFIG>/product/projection/ref/Microsoft.WinUI.dll"
)
