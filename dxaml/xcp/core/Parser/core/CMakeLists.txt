# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(ParserCore STATIC
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/CollectionInitializationStringParser.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/DeferringWriter.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/ManagedTypeInfoProvider.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/MePullParser.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/MeScanner.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/NativeTypeInfoProvider.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/NodeStreamCache.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/ObjectWriter.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/ObjectWriterCallbacksTemplateParentSetter.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/ObjectWriterCommonRuntime.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/objectwritercontext.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/ObjectWriterErrorService.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/ObjectWriterFrame.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/ObjectWriterNode.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/objectwriternodelist.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/ObjectWriterRuntimeEncoder.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/ObjectWriterRuntimeFactory.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/ObjectWriterStack.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/parser.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/ParserErrorService.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/savedcontext.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/StableXbfIndexMapping.g.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlAssembly.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlServiceProviderContext.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlContext.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlNamespace.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlName.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlNode.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlOptimizedNodeList.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlNodeStreamValidator.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlParserContext.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlParserState.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlProperty.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlPullParser.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlPropertyName.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlQualifiedName.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlQualifiedObject.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlReader.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlScanner.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlScannerNode.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlScannerStack.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlSchemaContext.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlSortedAttributes.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlText.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlTextReader.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlTextReaderSettings.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlType.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlTypeName.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlTypeNamespace.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlTypeTokens.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlXmlNamespace.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlSpecialXmlNamespace.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlUnknownXmlNamespace.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlWriter.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlBinaryFileAccessFactories.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlBinaryFormatReader.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlBinaryFormatReader2.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/xamlbinaryformatsubreader2.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlBinaryMetadataReader.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlBinaryMetadataReader2.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/WinBluePropertyTypeCompatHelper.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlBinaryFormatWriter.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlBinaryFormatWriter2.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlBinaryFormatSubWriter2.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlBinaryMetadataStore.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlBinaryFormatValidator.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlBinaryFormatStringConverter.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XbfMetadataApi.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XbfWriter.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/LineInfo.cpp
    ${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/XamlPredicateService.cpp
)
add_library(WinUI::ParserCore ALIAS ParserCore)

winui_configure_core_product_target(
    ParserCore
    EXCEPTION_POLICY COMPILER_ONLY
)
target_precompile_headers(ParserCore REUSE_FROM WinUI::ProductParserPch)

set_target_properties(ParserCore PROPERTIES OUTPUT_NAME "Parser.Core")
winui_set_target_output_directory(ParserCore "dxaml\\xcp\\core\\parser\\core")
