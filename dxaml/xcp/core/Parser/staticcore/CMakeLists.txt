# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root.

add_library(ParserCoreStatic STATIC
    ../CollectionInitializationStringParser.cpp
    ../deferringwriter.cpp
    ../managedtypeinfoprovider.cpp
    ../mepullparser.cpp
    ../mescanner.cpp
    ../nativetypeinfoprovider.cpp
    ../nodestreamcache.cpp
    ../objectwriter.cpp
    ../objectwritercallbackstemplateparentsetter.cpp
    ../objectwritercommonruntime.cpp
    ../objectwritercontext.cpp
    ../objectwritererrorservice.cpp
    ../objectwriterframe.cpp
    ../objectwriternode.cpp
    ../objectwriternodelist.cpp
    ../objectwriterruntimeencoder.cpp
    ../ObjectWriterRuntimeFactory.cpp
    ../objectwriterstack.cpp
    ../parser.cpp
    ../parsererrorservice.cpp
    ../savedcontext.cpp
    ../StableXbfIndexMapping.g.cpp
    ../xamlassembly.cpp
    ../xamlserviceprovidercontext.cpp
    ../xamlcontext.cpp
    ../xamlnamespace.cpp
    ../xamlname.cpp
    ../xamlnode.cpp
    ../xamloptimizednodelist.cpp
    ../xamlnodestreamvalidator.cpp
    ../xamlparsercontext.cpp
    ../xamlparserstate.cpp
    ../xamlproperty.cpp
    ../xamlpullparser.cpp
    ../xamlpropertyname.cpp
    ../xamlqualifiedname.cpp
    ../xamlqualifiedobject.cpp
    ../xamlreader.cpp
    ../xamlscanner.cpp
    ../xamlscannernode.cpp
    ../xamlscannerstack.cpp
    ../xamlschemacontext.cpp
    ../xamlsortedattributes.cpp
    ../xamltext.cpp
    ../xamltextreader.cpp
    ../xamltextreadersettings.cpp
    ../xamltype.cpp
    ../xamltypename.cpp
    ../xamltypenamespace.cpp
    ../xamltypetokens.cpp
    ../xamlxmlnamespace.cpp
    ../xamlspecialxmlnamespace.cpp
    ../xamlunknownxmlnamespace.cpp
    ../xamlwriter.cpp
    ../XamlBinaryFileAccessFactories.cpp
    ../XamlBinaryFormatReader.cpp
    ../XamlBinaryFormatReader2.cpp
    ../XamlBinaryFormatSubReader2.cpp
    ../XamlBinaryMetadataReader.cpp
    ../XamlBinaryMetadataReader2.cpp
    ../WinBluePropertyTypeCompatHelper.cpp
    ../XamlBinaryFormatWriter.cpp
    ../XamlBinaryFormatWriter2.cpp
    ../XamlBinaryFormatSubWriter2.cpp
    ../XamlBinaryMetadataStore.cpp
    ../XamlBinaryFormatValidator.cpp
    ../XamlBinaryFormatStringConverter.cpp
    ../XbfMetadataApi.cpp
    ../XbfWriter.cpp
    ../LineInfo.cpp
    ../XamlPredicateService.cpp
)
add_library(WinUI::ParserCoreStatic ALIAS ParserCoreStatic)

winui_configure_core_bootstrap_target(
    ParserCoreStatic
    EXCEPTION_POLICY COMPILER_ONLY
)
target_include_directories(ParserCoreStatic BEFORE PRIVATE
    "${WINUI_REPOSITORY_ROOT}/dxaml/xcp/core/Parser/staticpch"
)
target_precompile_headers(
    ParserCoreStatic
    REUSE_FROM ParserStaticPchLibrary
)
target_compile_options(ParserCoreStatic PRIVATE
    "$<$<CXX_COMPILER_FRONTEND_VARIANT:MSVC>:/bigobj>"
)

set_target_properties(ParserCoreStatic PROPERTIES
    OUTPUT_NAME Parser.Core.Static
)
winui_set_target_output_directory(
    ParserCoreStatic
    dxaml/xcp/core/Parser/staticcore
)
