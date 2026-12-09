// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <PatternProviderMarshallingEdgeIntegrationTests.h>
#include <PatternWrapperTestMocks.h>
#include <TestCleanupWrapper.h>
#include <UIAutomationHelper.h>
#include <AutoBSTR.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using namespace PatternWrapperMocks;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace Provider {

    namespace
    {
        // A very large app array (2^24 entries, 64 MB of ints).
        constexpr LONG c_oversizedCount = 16777216;

        int IntAt(SAFEARRAY* values, LONG index)
        {
            int value = 0;
            VERIFY_SUCCEEDED(SafeArrayGetElement(values, &index, &value));
            return value;
        }

        int ElementArrayLength(IUIAutomationElementArray* elements)
        {
            VERIFY_IS_NOT_NULL(elements);
            int length = -1;
            VERIFY_SUCCEEDED(elements->get_Length(&length));
            return length;
        }

        int TextRangeArrayLength(IUIAutomationTextRangeArray* ranges)
        {
            VERIFY_IS_NOT_NULL(ranges);
            int length = -1;
            VERIFY_SUCCEEDED(ranges->get_Length(&length));
            return length;
        }

        template <typename TPattern>
        wrl::ComPtr<TPattern> GetUiaPattern(IUIAutomationElement* element, PATTERNID patternId)
        {
            wrl::ComPtr<TPattern> pattern;
            VERIFY_SUCCEEDED(element->GetCurrentPatternAs(patternId, IID_PPV_ARGS(&pattern)));
            VERIFY_IS_NOT_NULL(pattern.Get());
            return pattern;
        }

        // An empty app list read through XAML's provider object directly: the call succeeds and returns no entries
        // (either no array or an empty one).
        template <typename TCall>
        void VerifyRawGetterReturnsNoEntries(TCall call, const wchar_t* what)
        {
            SAFEARRAY* values = nullptr;
            const HRESULT hr = call(&values);
            auto destroyValues = wil::scope_exit([&]() { if (values) { SafeArrayDestroy(values); } });
            LOG_OUTPUT(L"%s returned 0x%08x with %s array.", what, hr, values ? L"an" : L"no");
            VERIFY_SUCCEEDED(hr, what);
            if (values)
            {
                VERIFY_ARE_EQUAL(0L, SafeArrayCount(values), what);
            }
        }

        // Reads a mock call counter on the UI thread.
        template <typename TGetter>
        int ReadCalls(TGetter getter)
        {
            int calls = 0;
            RunOnUIThread([&]() { calls = getter(); });
            return calls;
        }

        void BuildEdgeScene(SourceScene& scene, std::function<void()> configure)
        {
            RunOnUIThread([&]()
            {
                auto root = scene.Build(L"EdgeSource", L"EdgeSurvivor");
                configure();
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();
        }
    }

    bool PatternProviderMarshallingEdgeIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool PatternProviderMarshallingEdgeIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool PatternProviderMarshallingEdgeIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void PatternProviderMarshallingEdgeIntegrationTests::VerifyEmptyGridTableAndViewArraysReachClients()
    {
        TestCleanupWrapper cleanup;
        SourceScene scene;
        wrl::ComPtr<IUIAutomationElement> element;
        auto release = wil::scope_exit([&]()
        {
            ReleaseOnUiaThread(element);
            RunOnUIThread([&]() { scene.Release(); });
        });

        BuildEdgeScene(scene, [&]() { scene.mocks.coreA->m_supportedViewCount = 0; });
        element = FindOnUiaThread(L"EdgeSource");
        auto coreACalls = [&]() { return scene.mocks.coreA->m_calls; };
        auto tableCalls = [&]() { return scene.mocks.table->m_calls; };

        LOG_OUTPUT(L"An empty supported-view list reaches the client as an empty array.");
        int before = ReadCalls(coreACalls);
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto multipleView = GetUiaPattern<IUIAutomationMultipleViewPattern>(element.Get(), UIA_MultipleViewPatternId);
            SAFEARRAY* views = nullptr;
            VERIFY_SUCCEEDED(multipleView->GetCurrentSupportedViews(&views));
            auto destroyViews = wil::scope_exit([&]() { if (views) { SafeArrayDestroy(views); } });
            VERIFY_ARE_EQUAL(0L, SafeArrayCount(views));
        });
        VERIFY_IS_GREATER_THAN_OR_EQUAL(ReadCalls(coreACalls), before + 1);

        // A UIA client reads supported views as a property and may substitute a default for a failure, so the provider
        // object is also called directly.
        LOG_OUTPUT(L"XAML's MultipleView provider object returns no entries for the empty list.");
        RunOnUIThread([&]()
        {
            auto provider = GetRawProvider(scene.source);
            VERIFY_IS_NOT_NULL(provider.Get());
            auto multipleView = GetRawPattern<::IMultipleViewProvider>(provider.Get(), UIA_MultipleViewPatternId);
            VERIFY_IS_NOT_NULL(multipleView.Get());
            const int calls = scene.mocks.coreA->m_calls;
            VerifyRawGetterReturnsNoEntries([&](SAFEARRAY** values) { return multipleView->GetSupportedViews(values); }, L"GetSupportedViews");
            VERIFY_IS_GREATER_THAN_OR_EQUAL(scene.mocks.coreA->m_calls, calls + 1);
        });

        LOG_OUTPUT(L"A single-entry list reaches the client with that one value.");
        RunOnUIThread([&]() { scene.mocks.coreA->m_supportedViewCount = 1; });
        before = ReadCalls(coreACalls);
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto multipleView = GetUiaPattern<IUIAutomationMultipleViewPattern>(element.Get(), UIA_MultipleViewPatternId);
            SAFEARRAY* views = nullptr;
            VERIFY_SUCCEEDED(multipleView->GetCurrentSupportedViews(&views));
            auto destroyViews = wil::scope_exit([&]() { if (views) { SafeArrayDestroy(views); } });
            VERIFY_ARE_EQUAL(1L, SafeArrayCount(views));
            VERIFY_ARE_EQUAL(7, IntAt(views, 0));
        });
        VERIFY_IS_GREATER_THAN_OR_EQUAL(ReadCalls(coreACalls), before + 1);

        LOG_OUTPUT(L"A non-empty list reaches the client with its values in order.");
        RunOnUIThread([&]() { scene.mocks.coreA->m_supportedViewCount = 2; });
        before = ReadCalls(coreACalls);
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto multipleView = GetUiaPattern<IUIAutomationMultipleViewPattern>(element.Get(), UIA_MultipleViewPatternId);
            SAFEARRAY* views = nullptr;
            VERIFY_SUCCEEDED(multipleView->GetCurrentSupportedViews(&views));
            auto destroyViews = wil::scope_exit([&]() { if (views) { SafeArrayDestroy(views); } });
            VERIFY_ARE_EQUAL(2L, SafeArrayCount(views));
            VERIFY_ARE_EQUAL(7, IntAt(views, 0));
            VERIFY_ARE_EQUAL(8, IntAt(views, 1));
        });
        VERIFY_IS_GREATER_THAN_OR_EQUAL(ReadCalls(coreACalls), before + 1);

        LOG_OUTPUT(L"Empty table and table item header lists reach the client as empty element arrays.");
        before = ReadCalls(tableCalls);
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto tableItem = GetUiaPattern<IUIAutomationTableItemPattern>(element.Get(), UIA_TableItemPatternId);
            wrl::ComPtr<IUIAutomationElementArray> headers;
            VERIFY_SUCCEEDED(tableItem->GetCurrentColumnHeaderItems(&headers));
            VERIFY_ARE_EQUAL(0, ElementArrayLength(headers.Get()));
            VERIFY_SUCCEEDED(tableItem->GetCurrentRowHeaderItems(headers.ReleaseAndGetAddressOf()));
            VERIFY_ARE_EQUAL(0, ElementArrayLength(headers.Get()));

            auto table = GetUiaPattern<IUIAutomationTablePattern>(element.Get(), UIA_TablePatternId);
            VERIFY_SUCCEEDED(table->GetCurrentColumnHeaders(headers.ReleaseAndGetAddressOf()));
            VERIFY_ARE_EQUAL(0, ElementArrayLength(headers.Get()));
            VERIFY_SUCCEEDED(table->GetCurrentRowHeaders(headers.ReleaseAndGetAddressOf()));
            VERIFY_ARE_EQUAL(0, ElementArrayLength(headers.Get()));
        });
        VERIFY_IS_GREATER_THAN_OR_EQUAL(ReadCalls(tableCalls), before + 4);

        LOG_OUTPUT(L"XAML's TableItem and Table provider objects return no entries for the empty header lists.");
        RunOnUIThread([&]()
        {
            auto provider = GetRawProvider(scene.source);
            VERIFY_IS_NOT_NULL(provider.Get());
            auto tableItem = GetRawPattern<::ITableItemProvider>(provider.Get(), UIA_TableItemPatternId);
            VERIFY_IS_NOT_NULL(tableItem.Get());
            auto table = GetRawPattern<::ITableProvider>(provider.Get(), UIA_TablePatternId);
            VERIFY_IS_NOT_NULL(table.Get());
            const int calls = scene.mocks.table->m_calls;
            VerifyRawGetterReturnsNoEntries([&](SAFEARRAY** values) { return tableItem->GetColumnHeaderItems(values); }, L"GetColumnHeaderItems");
            VerifyRawGetterReturnsNoEntries([&](SAFEARRAY** values) { return tableItem->GetRowHeaderItems(values); }, L"GetRowHeaderItems");
            VerifyRawGetterReturnsNoEntries([&](SAFEARRAY** values) { return table->GetColumnHeaders(values); }, L"GetColumnHeaders");
            VerifyRawGetterReturnsNoEntries([&](SAFEARRAY** values) { return table->GetRowHeaders(values); }, L"GetRowHeaders");
            VERIFY_IS_GREATER_THAN_OR_EQUAL(scene.mocks.table->m_calls, calls + 4);
        });
    }

    void PatternProviderMarshallingEdgeIntegrationTests::VerifyEmptyTextAndSpreadsheetArraysReachClients()
    {
        TestCleanupWrapper cleanup;
        SourceScene scene;
        wrl::ComPtr<IUIAutomationElement> element;
        auto release = wil::scope_exit([&]()
        {
            ReleaseOnUiaThread(element);
            RunOnUIThread([&]() { scene.Release(); });
        });

        BuildEdgeScene(scene, [&]()
        {
            scene.mocks.text->m_range->m_emptyRectangles = true;
            scene.mocks.document->m_annotationTypeCount = 0;
        });
        element = FindOnUiaThread(L"EdgeSource");
        auto textCalls = [&]() { return scene.mocks.text->m_calls; };
        auto rangeCalls = [&]() { return scene.mocks.text->m_range->m_calls; };
        auto documentCalls = [&]() { return scene.mocks.document->m_calls; };

        LOG_OUTPUT(L"Empty text selection and visible ranges.");
        int before = ReadCalls(textCalls);
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto text = GetUiaPattern<IUIAutomationTextPattern>(element.Get(), UIA_TextPatternId);
            wrl::ComPtr<IUIAutomationTextRangeArray> ranges;
            VERIFY_SUCCEEDED(text->GetSelection(&ranges));
            VERIFY_ARE_EQUAL(0, TextRangeArrayLength(ranges.Get()));
            VERIFY_SUCCEEDED(text->GetVisibleRanges(ranges.ReleaseAndGetAddressOf()));
            VERIFY_ARE_EQUAL(0, TextRangeArrayLength(ranges.Get()));
        });
        VERIFY_IS_GREATER_THAN_OR_EQUAL(ReadCalls(textCalls), before + 2);

        LOG_OUTPUT(L"A range without rectangles reports an empty rectangle array.");
        before = ReadCalls(rangeCalls);
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto text = GetUiaPattern<IUIAutomationTextPattern>(element.Get(), UIA_TextPatternId);
            wrl::ComPtr<IUIAutomationTextRange> document;
            VERIFY_SUCCEEDED(text->get_DocumentRange(&document));
            VERIFY_IS_NOT_NULL(document.Get());
            SAFEARRAY* rectangles = nullptr;
            VERIFY_SUCCEEDED(document->GetBoundingRectangles(&rectangles));
            auto destroyRectangles = wil::scope_exit([&]() { if (rectangles) { SafeArrayDestroy(rectangles); } });
            VERIFY_ARE_EQUAL(0L, SafeArrayCount(rectangles));
        });
        VERIFY_IS_GREATER_THAN_OR_EQUAL(ReadCalls(rangeCalls), before + 1);

        LOG_OUTPUT(L"Empty spreadsheet item annotation objects and types reach the client as empty arrays.");
        before = ReadCalls(documentCalls);
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto spreadsheetItem = GetUiaPattern<IUIAutomationSpreadsheetItemPattern>(element.Get(), UIA_SpreadsheetItemPatternId);
            wrl::ComPtr<IUIAutomationElementArray> objects;
            VERIFY_SUCCEEDED(spreadsheetItem->GetCurrentAnnotationObjects(&objects));
            VERIFY_ARE_EQUAL(0, ElementArrayLength(objects.Get()));
            SAFEARRAY* types = nullptr;
            VERIFY_SUCCEEDED(spreadsheetItem->GetCurrentAnnotationTypes(&types));
            auto destroyTypes = wil::scope_exit([&]() { if (types) { SafeArrayDestroy(types); } });
            VERIFY_ARE_EQUAL(0L, SafeArrayCount(types));
        });
        VERIFY_IS_GREATER_THAN_OR_EQUAL(ReadCalls(documentCalls), before + 2);

        // A UIA client reads these lists as properties and may substitute a default for a failure, so the provider
        // object is also called directly.
        LOG_OUTPUT(L"XAML's SpreadsheetItem provider object returns no entries for the empty lists.");
        RunOnUIThread([&]()
        {
            auto provider = GetRawProvider(scene.source);
            VERIFY_IS_NOT_NULL(provider.Get());
            auto spreadsheetItem = GetRawPattern<::ISpreadsheetItemProvider>(provider.Get(), UIA_SpreadsheetItemPatternId);
            VERIFY_IS_NOT_NULL(spreadsheetItem.Get());
            const int calls = scene.mocks.document->m_calls;
            VerifyRawGetterReturnsNoEntries([&](SAFEARRAY** values) { return spreadsheetItem->GetAnnotationObjects(values); }, L"GetAnnotationObjects");
            VerifyRawGetterReturnsNoEntries([&](SAFEARRAY** values) { return spreadsheetItem->GetAnnotationTypes(values); }, L"GetAnnotationTypes");
            VERIFY_IS_GREATER_THAN_OR_EQUAL(scene.mocks.document->m_calls, calls + 2);
        });

        LOG_OUTPUT(L"A single annotation type reaches the client as that one value.");
        RunOnUIThread([&]() { scene.mocks.document->m_annotationTypeCount = 1; });
        before = ReadCalls(documentCalls);
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto spreadsheetItem = GetUiaPattern<IUIAutomationSpreadsheetItemPattern>(element.Get(), UIA_SpreadsheetItemPatternId);
            SAFEARRAY* types = nullptr;
            VERIFY_SUCCEEDED(spreadsheetItem->GetCurrentAnnotationTypes(&types));
            auto destroyTypes = wil::scope_exit([&]() { if (types) { SafeArrayDestroy(types); } });
            VERIFY_ARE_EQUAL(1L, SafeArrayCount(types));
            VERIFY_ARE_EQUAL(static_cast<int>(AnnotationType_Comment), IntAt(types, 0));
        });
        VERIFY_IS_GREATER_THAN_OR_EQUAL(ReadCalls(documentCalls), before + 1);

        LOG_OUTPUT(L"Non-empty annotation types reach the client in order.");
        RunOnUIThread([&]() { scene.mocks.document->m_annotationTypeCount = 3; });
        before = ReadCalls(documentCalls);
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto spreadsheetItem = GetUiaPattern<IUIAutomationSpreadsheetItemPattern>(element.Get(), UIA_SpreadsheetItemPatternId);
            SAFEARRAY* types = nullptr;
            VERIFY_SUCCEEDED(spreadsheetItem->GetCurrentAnnotationTypes(&types));
            auto destroyTypes = wil::scope_exit([&]() { if (types) { SafeArrayDestroy(types); } });
            VERIFY_ARE_EQUAL(3L, SafeArrayCount(types));
            VERIFY_ARE_EQUAL(static_cast<int>(AnnotationType_Comment), IntAt(types, 0));
            VERIFY_ARE_EQUAL(static_cast<int>(AnnotationType_SpellingError), IntAt(types, 1));
            VERIFY_ARE_EQUAL(static_cast<int>(AnnotationType_Comment), IntAt(types, 2));
        });
        VERIFY_IS_GREATER_THAN_OR_EQUAL(ReadCalls(documentCalls), before + 1);
    }

    void PatternProviderMarshallingEdgeIntegrationTests::VerifyDropTargetEffectsAreMarshalledInOrder()
    {
        TestCleanupWrapper cleanup;
        SourceScene scene;
        wrl::ComPtr<IUIAutomationElement> element;
        auto release = wil::scope_exit([&]()
        {
            ReleaseOnUiaThread(element);
            RunOnUIThread([&]() { scene.Release(); });
        });

        BuildEdgeScene(scene, [&]() { scene.mocks.dropTarget->m_effects = { L"copy", L"move", L"link" }; });
        element = FindOnUiaThread(L"EdgeSource");

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto dropTarget = GetUiaPattern<IUIAutomationDropTargetPattern>(element.Get(), UIA_DropTargetPatternId);
            SAFEARRAY* effects = nullptr;
            VERIFY_SUCCEEDED(dropTarget->get_CurrentDropTargetEffects(&effects));
            auto destroyEffects = wil::scope_exit([&]() { if (effects) { SafeArrayDestroy(effects); } });
            VARTYPE type = VT_EMPTY;
            VERIFY_SUCCEEDED(SafeArrayGetVartype(effects, &type));
            VERIFY_ARE_EQUAL(static_cast<VARTYPE>(VT_BSTR), type);
            VERIFY_ARE_EQUAL(3L, SafeArrayCount(effects));
            const wchar_t* expected[] = { L"copy", L"move", L"link" };
            for (LONG i = 0; i < 3; ++i)
            {
                AutoBSTR effect;
                VERIFY_SUCCEEDED(SafeArrayGetElement(effects, &i, effect.ReleaseAndGetAddressOf()));
                AutoBSTR::VerifyAreEqual(expected[i], effect);
            }

            AutoBSTR effect;
            VERIFY_SUCCEEDED(dropTarget->get_CurrentDropTargetEffect(effect.ReleaseAndGetAddressOf()));
            AutoBSTR::VerifyAreEqual(L"move", effect);
        });
    }

    void PatternProviderMarshallingEdgeIntegrationTests::VerifyCustomNavigationReturnsNativeNodeAndEventsSource()
    {
        TestCleanupWrapper cleanup;
        SourceScene scene;
        NavigationSourcePeer^ navigationPeer = nullptr;
        PatternSourcePeer^ redirectedPeer = nullptr;
        PatternSourcePeer^ eventsTarget = nullptr;
        wrl::ComPtr<IInspectable> nativeNode;
        wrl::ComPtr<IUIAutomationElement> element;
        auto release = wil::scope_exit([&]()
        {
            ReleaseOnUiaThread(element);
            RunOnUIThread([&]()
            {
                if (navigationPeer)
                {
                    navigationPeer->m_firstChild = nullptr;
                }
                navigationPeer = nullptr;
                redirectedPeer = nullptr;
                eventsTarget = nullptr;
                nativeNode = nullptr;
                scene.Release();
            });
        });

        BuildEdgeScene(scene, [&]()
        {
            navigationPeer = ref new NavigationSourcePeer(L"NavigationSource");
            eventsTarget = ref new PatternSourcePeer(L"EventsTarget");
            redirectedPeer = ref new PatternSourcePeer(L"RedirectedPeer");
            redirectedPeer->EventsSource = eventsTarget;
            scene.host->m_children->Append(navigationPeer);
        });
        element = FindOnUiaThread(L"NavigationSource");

        RunOnUIThread([&]()
        {
            auto navigationProvider = GetRawProvider(navigationPeer);
            VERIFY_IS_NOT_NULL(navigationProvider.Get());
            auto customNavigation = GetRawPattern<::ICustomNavigationProvider>(navigationProvider.Get(), UIA_CustomNavigationPatternId);
            VERIFY_IS_NOT_NULL(customNavigation.Get());
            const int callsBefore = navigationPeer->m_calls;

            LOG_OUTPUT(L"A non-XAML UIA node returned by the app is passed through as that node.");
            nativeNode.Attach(static_cast<IInspectable*>(new NativeElementNode()));
            navigationPeer->m_firstChild = reinterpret_cast<Platform::Object^>(nativeNode.Get());
            wrl::ComPtr<::IRawElementProviderSimple> navigated;
            VERIFY_SUCCEEDED(customNavigation->Navigate(NavigateDirection_FirstChild, &navigated));
            VERIFY_IS_NOT_NULL(navigated.Get());
            VERIFY_IS_TRUE(Identity(navigated.Get()) == Identity(nativeNode.Get()));
            // The returned interface is the node's own IRawElementProviderSimple: calling it reaches the node.
            ProviderOptions options = ProviderOptions_ClientSideProvider;
            VERIFY_SUCCEEDED(navigated->get_ProviderOptions(&options));
            VERIFY_ARE_EQUAL(static_cast<int>(ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading), static_cast<int>(options));

            LOG_OUTPUT(L"A peer with an EventsSource is reported as its events source.");
            navigationPeer->m_firstChild = redirectedPeer;
            VERIFY_SUCCEEDED(customNavigation->Navigate(NavigateDirection_FirstChild, navigated.ReleaseAndGetAddressOf()));
            VERIFY_IS_NOT_NULL(navigated.Get());
            auto eventsTargetProvider = GetRawProvider(eventsTarget);
            VERIFY_IS_NOT_NULL(eventsTargetProvider.Get());
            VERIFY_IS_TRUE(Identity(navigated.Get()) == Identity(eventsTargetProvider.Get()));
            VARIANT name;
            VariantInit(&name);
            VERIFY_SUCCEEDED(navigated->GetPropertyValue(UIA_NamePropertyId, &name));
            auto clearName = wil::scope_exit([&]() { VariantClear(&name); });
            VERIFY_ARE_EQUAL(static_cast<VARTYPE>(VT_BSTR), name.vt);
            VERIFY_ARE_EQUAL(0, wcscmp(L"EventsTarget", name.bstrVal));

            LOG_OUTPUT(L"No target yields no element.");
            VERIFY_SUCCEEDED(customNavigation->Navigate(NavigateDirection_Parent, navigated.ReleaseAndGetAddressOf()));
            VERIFY_IS_NULL(navigated.Get());
            VERIFY_ARE_EQUAL(callsBefore + 3, navigationPeer->m_calls);
        });
    }

    namespace
    {
        // No public contract bounds these arrays, so an oversized int array may come back complete or shortened; it
        // never holds more entries than the app supplied, and every returned value is the app's value at its position.
        // Running out of memory for the 64 MB arrays (possible in a 32-bit process) is an environment limit: it is
        // reported as Blocked, never as a pass. Any other failure fails the test.
        void VerifyOversizedIntArray(HRESULT hr, SAFEARRAY* values, int (*expectedAt)(LONG), const wchar_t* what)
        {
            LOG_OUTPUT(L"%s returned 0x%08x.", what, hr);
            if (hr == E_OUTOFMEMORY)
            {
                VERIFY_IS_NULL(values, what);
                WEX::Common::String message;
                message.Format(L"%s ran out of memory; the oversized array could not be checked.", what);
                WEX::Logging::Log::Result(WEX::Logging::TestResults::Blocked, message);
                return;
            }
            VERIFY_SUCCEEDED(hr, what);
            VERIFY_IS_NOT_NULL(values, what);
            VERIFY_ARE_EQUAL(1u, SafeArrayGetDim(values), what);
            VARTYPE type = VT_EMPTY;
            VERIFY_SUCCEEDED(SafeArrayGetVartype(values, &type), what);
            VERIFY_ARE_EQUAL(static_cast<VARTYPE>(VT_I4), type, what);
            const LONG count = SafeArrayCount(values);
            LOG_OUTPUT(L"%s returned %d entries.", what, count);
            VERIFY_IS_TRUE(count >= 2 && count <= c_oversizedCount, what);

            int* data = nullptr;
            VERIFY_SUCCEEDED(SafeArrayAccessData(values, reinterpret_cast<void**>(&data)), what);
            auto unaccess = wil::scope_exit([&]() { SafeArrayUnaccessData(values); });
            VERIFY_IS_NOT_NULL(data, what);
            LONG firstMismatch = -1;
            for (LONG i = 0; i < count; ++i)
            {
                if (data[i] != expectedAt(i))
                {
                    firstMismatch = i;
                    break;
                }
            }
            if (firstMismatch >= 0)
            {
                LOG_OUTPUT(L"%s: entry %d is %d, the app supplied %d.", what, firstMismatch, data[firstMismatch], expectedAt(firstMismatch));
            }
            VERIFY_ARE_EQUAL(-1L, firstMismatch, what);
        }

        int SupportedViewAt(LONG index)
        {
            return static_cast<int>(index) + 7;
        }

        int AnnotationTypeAt(LONG index)
        {
            return static_cast<int>(index % 2 == 0 ? AnnotationType_Comment : AnnotationType_SpellingError);
        }
    }

    void PatternProviderMarshallingEdgeIntegrationTests::VerifyOversizedIntArraysKeepAppValues()
    {
        TestCleanupWrapper cleanup;
        SourceScene scene;
        wrl::ComPtr<IUIAutomationElement> element;
        auto release = wil::scope_exit([&]()
        {
            ReleaseOnUiaThread(element);
            RunOnUIThread([&]() { scene.Release(); });
        });

        BuildEdgeScene(scene, [&]()
        {
            scene.mocks.coreA->m_supportedViewCount = static_cast<unsigned int>(c_oversizedCount);
            scene.mocks.document->m_annotationTypeCount = static_cast<unsigned int>(c_oversizedCount);
        });
        element = FindOnUiaThread(L"EdgeSource");

        // The arrays are read from XAML's provider objects directly so that 64 MB arrays are not copied again by UIA.
        RunOnUIThread([&]()
        {
            auto provider = GetRawProvider(scene.source);
            VERIFY_IS_NOT_NULL(provider.Get());

            auto multipleView = GetRawPattern<::IMultipleViewProvider>(provider.Get(), UIA_MultipleViewPatternId);
            VERIFY_IS_NOT_NULL(multipleView.Get());
            {
                const int before = scene.mocks.coreA->m_calls;
                SAFEARRAY* views = nullptr;
                const HRESULT hr = multipleView->GetSupportedViews(&views);
                auto destroyViews = wil::scope_exit([&]() { if (views) { SafeArrayDestroy(views); } });
                VerifyOversizedIntArray(hr, views, SupportedViewAt, L"GetSupportedViews");
                VERIFY_IS_GREATER_THAN_OR_EQUAL(scene.mocks.coreA->m_calls, before + 1);
            }

            auto spreadsheetItem = GetRawPattern<::ISpreadsheetItemProvider>(provider.Get(), UIA_SpreadsheetItemPatternId);
            VERIFY_IS_NOT_NULL(spreadsheetItem.Get());
            {
                const int before = scene.mocks.document->m_calls;
                SAFEARRAY* types = nullptr;
                const HRESULT hr = spreadsheetItem->GetAnnotationTypes(&types);
                auto destroyTypes = wil::scope_exit([&]() { if (types) { SafeArrayDestroy(types); } });
                VerifyOversizedIntArray(hr, types, AnnotationTypeAt, L"GetAnnotationTypes");
                VERIFY_IS_GREATER_THAN_OR_EQUAL(scene.mocks.document->m_calls, before + 1);
            }
        });
    }

} } } } } }
