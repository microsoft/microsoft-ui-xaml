// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <PatternWrapperDirectProviderIntegrationTests.h>
#include <PatternWrapperTestMocks.h>
#include <TestCleanupWrapper.h>
#include <AutoBSTR.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using namespace PatternWrapperMocks;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace Provider {

    namespace
    {
        // A getter called with a null output pointer may treat it as a no-op or reject it, but must not fail otherwise.
        void VerifyNullOutputHandled(HRESULT hr, const wchar_t* getter)
        {
            LOG_OUTPUT(L"%s(nullptr) returned 0x%08x.", getter, hr);
            VERIFY_IS_TRUE(hr == S_OK || hr == E_POINTER || hr == E_INVALIDARG, getter);
        }

        // Every UIA pattern provider interface declared by UIAutomationCore.h plus the element provider interfaces. A
        // pattern provider object may only answer the interfaces of its own pattern.
        const IID c_providerIids[] = {
            __uuidof(::IRawElementProviderSimple), __uuidof(::IRawElementProviderSimple2), __uuidof(::IRawElementProviderFragment),
            __uuidof(::IRawElementProviderFragmentRoot), __uuidof(::IRawElementProviderAdviseEvents),
            __uuidof(::IInvokeProvider), __uuidof(::IDockProvider), __uuidof(::IExpandCollapseProvider),
            __uuidof(::IGridItemProvider), __uuidof(::IGridProvider), __uuidof(::IMultipleViewProvider),
            __uuidof(::IRangeValueProvider), __uuidof(::IScrollItemProvider), __uuidof(::IScrollProvider),
            __uuidof(::ISelectionItemProvider), __uuidof(::ISelectionProvider), __uuidof(::ISelectionProvider2),
            __uuidof(::IToggleProvider), __uuidof(::IValueProvider), __uuidof(::ILegacyIAccessibleProvider),
            __uuidof(::ITableItemProvider), __uuidof(::ITableProvider),
            __uuidof(::ITransformProvider), __uuidof(::ITransformProvider2), __uuidof(::IWindowProvider),
            __uuidof(::IItemContainerProvider), __uuidof(::IVirtualizedItemProvider), __uuidof(::ISynchronizedInputProvider),
            __uuidof(::ITextProvider), __uuidof(::ITextProvider2), __uuidof(::ITextRangeProvider),
            __uuidof(::ITextRangeProvider2), __uuidof(::ITextChildProvider), __uuidof(::ITextEditProvider),
            __uuidof(::IAnnotationProvider), __uuidof(::IDragProvider), __uuidof(::IDropTargetProvider),
            __uuidof(::IObjectModelProvider), __uuidof(::ISpreadsheetProvider), __uuidof(::ISpreadsheetItemProvider),
            __uuidof(::IStylesProvider), __uuidof(::ICustomNavigationProvider),
        };

        // The provider answers each of ownIids and IUnknown with one identity, and rejects every other pattern provider
        // interface (including the sibling patterns) and the element provider interfaces.
        void VerifyRejectsForeignInterface(IUnknown* provider, std::initializer_list<IID> ownIids, const wchar_t* name, bool clearsOutputOnFailure = true)
        {
            LOG_OUTPUT(L"Checking QueryInterface of the %s provider.", name);
            VERIFY_IS_NOT_NULL(provider, name);
            for (const IID& ownIid : ownIids)
            {
                wrl::ComPtr<IUnknown> own;
                VERIFY_SUCCEEDED(provider->QueryInterface(ownIid, reinterpret_cast<void**>(own.GetAddressOf())), name);
                VERIFY_IS_NOT_NULL(own.Get(), name);
                VERIFY_IS_TRUE(Identity(own.Get()) == Identity(provider), name);
            }

            int foreignCount = 0;
            for (const IID& iid : c_providerIids)
            {
                if (std::find(ownIids.begin(), ownIids.end(), iid) != ownIids.end())
                {
                    continue;
                }
                ++foreignCount;
                wchar_t iidText[40] = {};
                VERIFY_IS_GREATER_THAN(StringFromGUID2(iid, iidText, ARRAYSIZE(iidText)), 0);
                WEX::Common::String context;
                context.Format(L"%s must reject %s", name, iidText);
                void* foreign = SentinelPointer<void*>();
                VERIFY_ARE_EQUAL(E_NOINTERFACE, provider->QueryInterface(iid, &foreign), context);
                if (clearsOutputOnFailure)
                {
                    VERIFY_IS_NULL(foreign, context);
                }
            }
            VERIFY_ARE_EQUAL(static_cast<int>(ARRAYSIZE(c_providerIids) - ownIids.size()), foreignCount, name);
        }

        // Builds the standard two-peer scene plus the extra standalone peers that addPeers appends, sets it as the window
        // content and waits for idle. Callers locate the peers through UIA afterwards.
        void BuildScene(SourceScene& scene, std::function<void()> addPeers)
        {
            RunOnUIThread([&]()
            {
                auto root = scene.Build(L"DirectSource", L"DirectSurvivor");
                addPeers();
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();
        }
    }

    namespace
    {
        // Requests firstPattern and then Invoke from a peer that provides both through the same object, and verifies
        // that each provider forwards to the members of its own pattern only.
        void VerifySharedObjectPatternsReachOwnMembers(SharedObjectPatternPeer^ peer, PATTERNID firstPattern, const wchar_t* name)
        {
            LOG_OUTPUT(L"%s: requesting pattern %d before Invoke.", name, firstPattern);
            auto provider = GetRawProvider(peer);
            VERIFY_IS_NOT_NULL(provider.Get());
            auto first = GetRawPattern<IUnknown>(provider.Get(), firstPattern);
            VERIFY_IS_NOT_NULL(first.Get());
            auto invoke = GetRawPattern<::IInvokeProvider>(provider.Get(), UIA_InvokePatternId);
            VERIFY_IS_NOT_NULL(invoke.Get());

            VERIFY_SUCCEEDED(invoke->Invoke());
            VERIFY_ARE_EQUAL(1, peer->m_invokeCalls, name);
            VERIFY_ARE_EQUAL(0, peer->m_objectModelCalls, name);
            VERIFY_ARE_EQUAL(0, peer->m_navigationCalls, name);

            // The provider requested first still reaches its own pattern.
            if (firstPattern == UIA_ObjectModelPatternId)
            {
                wrl::ComPtr<::IObjectModelProvider> objectModel;
                VERIFY_SUCCEEDED(first.As(&objectModel));
                wrl::ComPtr<IUnknown> model;
                VERIFY_SUCCEEDED(objectModel->GetUnderlyingObjectModel(&model));
                VERIFY_IS_NULL(model.Get());
                VERIFY_ARE_EQUAL(1, peer->m_objectModelCalls, name);
                VERIFY_ARE_EQUAL(0, peer->m_navigationCalls, name);
            }
            else
            {
                wrl::ComPtr<::ICustomNavigationProvider> navigation;
                VERIFY_SUCCEEDED(first.As(&navigation));
                wrl::ComPtr<::IRawElementProviderSimple> target;
                VERIFY_SUCCEEDED(navigation->Navigate(NavigateDirection_FirstChild, &target));
                VERIFY_IS_NULL(target.Get());
                VERIFY_ARE_EQUAL(1, peer->m_navigationCalls, name);
                VERIFY_ARE_EQUAL(0, peer->m_objectModelCalls, name);
            }
            VERIFY_ARE_EQUAL(1, peer->m_invokeCalls, name);
        }
    }

    bool PatternWrapperDirectProviderIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool PatternWrapperDirectProviderIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool PatternWrapperDirectProviderIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void PatternWrapperDirectProviderIntegrationTests::VerifyPatternWrappersRejectUnsupportedInterfaces()
    {
        TestCleanupWrapper cleanup;
        SourceScene scene;
        PatternSourcePeer^ transformOnlyPeer = nullptr;
        NavigationSourcePeer^ navigationPeer = nullptr;
        wrl::ComPtr<IUIAutomationElement> elements[3];
        auto release = wil::scope_exit([&]()
        {
            for (auto& element : elements)
            {
                ReleaseOnUiaThread(element);
            }
            RunOnUIThread([&]()
            {
                transformOnlyPeer = nullptr;
                navigationPeer = nullptr;
                scene.Release();
            });
        });

        BuildScene(scene, [&]()
        {
            transformOnlyPeer = ref new PatternSourcePeer(L"TransformOnlySource");
            transformOnlyPeer->SetPattern(xapeers::PatternInterface::Transform, ref new TransformOnlyMock());
            navigationPeer = ref new NavigationSourcePeer(L"NavigationSource");
            scene.host->m_children->Append(transformOnlyPeer);
            scene.host->m_children->Append(navigationPeer);
        });
        elements[0] = FindOnUiaThread(L"DirectSource");
        elements[1] = FindOnUiaThread(L"TransformOnlySource");
        elements[2] = FindOnUiaThread(L"NavigationSource");

        RunOnUIThread([&]()
        {
            auto provider = GetRawProvider(scene.source);
            VERIFY_IS_NOT_NULL(provider.Get());
            WrapperSet w;
            w.Acquire(provider.Get());

            VerifyRejectsForeignInterface(w.invoke.Get(), { __uuidof(::IInvokeProvider) }, L"Invoke");
            VerifyRejectsForeignInterface(w.dock.Get(), { __uuidof(::IDockProvider) }, L"Dock");
            VerifyRejectsForeignInterface(w.expandCollapse.Get(), { __uuidof(::IExpandCollapseProvider) }, L"ExpandCollapse");
            VerifyRejectsForeignInterface(w.gridItem.Get(), { __uuidof(::IGridItemProvider) }, L"GridItem");
            VerifyRejectsForeignInterface(w.grid.Get(), { __uuidof(::IGridProvider) }, L"Grid");
            VerifyRejectsForeignInterface(w.multipleView.Get(), { __uuidof(::IMultipleViewProvider) }, L"MultipleView");
            VerifyRejectsForeignInterface(w.rangeValue.Get(), { __uuidof(::IRangeValueProvider) }, L"RangeValue");
            VerifyRejectsForeignInterface(w.scrollItem.Get(), { __uuidof(::IScrollItemProvider) }, L"ScrollItem");
            VerifyRejectsForeignInterface(w.scroll.Get(), { __uuidof(::IScrollProvider) }, L"Scroll");
            VerifyRejectsForeignInterface(w.selectionItem.Get(), { __uuidof(::ISelectionItemProvider) }, L"SelectionItem");
            VerifyRejectsForeignInterface(w.selection.Get(), { __uuidof(::ISelectionProvider) }, L"Selection");
            VerifyRejectsForeignInterface(w.toggle.Get(), { __uuidof(::IToggleProvider) }, L"Toggle");
            VerifyRejectsForeignInterface(w.value.Get(), { __uuidof(::IValueProvider) }, L"Value");
            VerifyRejectsForeignInterface(w.tableItem.Get(), { __uuidof(::ITableItemProvider) }, L"TableItem");
            VerifyRejectsForeignInterface(w.table.Get(), { __uuidof(::ITableProvider) }, L"Table");
            VerifyRejectsForeignInterface(w.transform.Get(), { __uuidof(::ITransformProvider), __uuidof(::ITransformProvider2) }, L"Transform2");
            VerifyRejectsForeignInterface(w.window.Get(), { __uuidof(::IWindowProvider) }, L"Window");
            VerifyRejectsForeignInterface(w.itemContainer.Get(), { __uuidof(::IItemContainerProvider) }, L"ItemContainer");
            VerifyRejectsForeignInterface(w.virtualizedItem.Get(), { __uuidof(::IVirtualizedItemProvider) }, L"VirtualizedItem");
            VerifyRejectsForeignInterface(w.synchronizedInput.Get(), { __uuidof(::ISynchronizedInputProvider) }, L"SynchronizedInput");
            VerifyRejectsForeignInterface(w.text.Get(), { __uuidof(::ITextProvider), __uuidof(::ITextProvider2) }, L"Text2");
            VerifyRejectsForeignInterface(w.textRange.Get(), { __uuidof(::ITextRangeProvider), __uuidof(::ITextRangeProvider2) }, L"TextRange");
            VerifyRejectsForeignInterface(w.textChild.Get(), { __uuidof(::ITextChildProvider) }, L"TextChild");
            VerifyRejectsForeignInterface(w.annotation.Get(), { __uuidof(::IAnnotationProvider) }, L"Annotation");
            VerifyRejectsForeignInterface(w.drag.Get(), { __uuidof(::IDragProvider) }, L"Drag");
            VerifyRejectsForeignInterface(w.dropTarget.Get(), { __uuidof(::IDropTargetProvider) }, L"DropTarget");
            VerifyRejectsForeignInterface(w.objectModel.Get(), { __uuidof(::IObjectModelProvider) }, L"ObjectModel");
            VerifyRejectsForeignInterface(w.spreadsheet.Get(), { __uuidof(::ISpreadsheetProvider) }, L"Spreadsheet");
            VerifyRejectsForeignInterface(w.spreadsheetItem.Get(), { __uuidof(::ISpreadsheetItemProvider) }, L"SpreadsheetItem");
            VerifyRejectsForeignInterface(w.styles.Get(), { __uuidof(::IStylesProvider) }, L"Styles");

            // TextEdit also answers ITextProvider (same object). Only QueryInterface is used here: the TextEdit provider
            // object's ITextProvider members are not exercised by this test. Its QueryInterface does not reset the
            // output pointer when it fails, so only the HRESULT is checked for the rejected interfaces.
            auto textEdit = GetRawPattern<::ITextEditProvider>(provider.Get(), UIA_TextEditPatternId);
            VERIFY_IS_NOT_NULL(textEdit.Get());
            VerifyRejectsForeignInterface(textEdit.Get(), { __uuidof(::ITextProvider), __uuidof(::ITextEditProvider) }, L"TextEdit", false /* clearsOutputOnFailure */);

            // The app provider implements only ITransformProvider: XAML's provider must refuse ITransformProvider2
            // (checked with the other foreign interfaces) and still forward ITransformProvider.
            auto transformOnlyProvider = GetRawProvider(transformOnlyPeer);
            VERIFY_IS_NOT_NULL(transformOnlyProvider.Get());
            auto transformOnly = GetRawPattern<::ITransformProvider>(transformOnlyProvider.Get(), UIA_TransformPatternId);
            VerifyRejectsForeignInterface(transformOnly.Get(), { __uuidof(::ITransformProvider) }, L"Transform");
            BOOL canMove = FALSE;
            VERIFY_SUCCEEDED(transformOnly->get_CanMove(&canMove));
            VERIFY_IS_TRUE(!!canMove);

            auto navigationProvider = GetRawProvider(navigationPeer);
            VERIFY_IS_NOT_NULL(navigationProvider.Get());
            auto customNavigation = GetRawPattern<::ICustomNavigationProvider>(navigationProvider.Get(), UIA_CustomNavigationPatternId);
            VerifyRejectsForeignInterface(customNavigation.Get(), { __uuidof(::ICustomNavigationProvider) }, L"CustomNavigation");
        });
    }

    void PatternWrapperDirectProviderIntegrationTests::VerifyRepeatedPatternRequestsStayIndependentlyUsable()
    {
        TestCleanupWrapper cleanup;
        ChildHostButton^ host = nullptr;
        SelfPatternPeer^ peer = nullptr;
        wrl::ComPtr<IUIAutomationElement> element;
        auto release = wil::scope_exit([&]()
        {
            ReleaseOnUiaThread(element);
            RunOnUIThread([&]()
            {
                peer = nullptr;
                host = nullptr;
            });
        });

        RunOnUIThread([&]()
        {
            auto root = CreateHostTree(L"ReuseHost", &host);
            peer = ref new SelfPatternPeer(L"ReuseSource");
            host->m_children->Append(peer);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        element = FindOnUiaThread(L"ReuseSource");

        RunOnUIThread([&]()
        {
            auto provider = GetRawProvider(peer);
            VERIFY_IS_NOT_NULL(provider.Get());

            // Each pattern is requested twice while the object from the first request is still alive.
            const PATTERNID repeatedPatterns[] = {
                UIA_ScrollItemPatternId, UIA_VirtualizedItemPatternId, UIA_TextChildPatternId, UIA_SpreadsheetPatternId,
                UIA_ObjectModelPatternId, UIA_SynchronizedInputPatternId, UIA_CustomNavigationPatternId };
            std::vector<wrl::ComPtr<IUnknown>> firsts;
            std::vector<wrl::ComPtr<IUnknown>> seconds;
            for (PATTERNID pattern : repeatedPatterns)
            {
                auto first = GetRawPattern<IUnknown>(provider.Get(), pattern);
                auto second = GetRawPattern<IUnknown>(provider.Get(), pattern);
                VERIFY_IS_NOT_NULL(first.Get());
                VERIFY_IS_NOT_NULL(second.Get());
                firsts.push_back(first);
                seconds.push_back(second);
            }

            // A pattern that was not requested before also forwards to the app.
            auto dock = GetRawPattern<::IDockProvider>(provider.Get(), UIA_DockPatternId);
            VERIFY_IS_NOT_NULL(dock.Get());
            const int callsBefore = peer->m_calls;
            ::DockPosition position = DockPosition_None;
            VERIFY_SUCCEEDED(dock->get_DockPosition(&position));
            VERIFY_ARE_EQUAL(DockPosition_Bottom, position);

            // Releasing the objects from the first requests does not affect the ones from the second requests: they
            // still work and still reach the app.
            firsts.clear();
            wrl::ComPtr<::IScrollItemProvider> scrollItem;
            VERIFY_SUCCEEDED(seconds[0].As(&scrollItem));
            VERIFY_SUCCEEDED(scrollItem->ScrollIntoView());
            wrl::ComPtr<::IVirtualizedItemProvider> virtualizedItem;
            VERIFY_SUCCEEDED(seconds[1].As(&virtualizedItem));
            VERIFY_SUCCEEDED(virtualizedItem->Realize());
            wrl::ComPtr<::ITextChildProvider> textChild;
            VERIFY_SUCCEEDED(seconds[2].As(&textChild));
            wrl::ComPtr<::ITextRangeProvider> childRange;
            VERIFY_SUCCEEDED(textChild->get_TextRange(&childRange));
            VERIFY_IS_NULL(childRange.Get());
            wrl::ComPtr<::ISpreadsheetProvider> spreadsheet;
            VERIFY_SUCCEEDED(seconds[3].As(&spreadsheet));
            // XAML's GetItemByName reads the argument's BSTR length prefix (SysStringLen), so a real BSTR is passed: a
            // string literal has no length prefix.
            AutoBSTR itemName(L"A1");
            VERIFY_IS_NOT_NULL(itemName.Get());
            wrl::ComPtr<::IRawElementProviderSimple> item;
            VERIFY_SUCCEEDED(spreadsheet->GetItemByName(itemName, &item));
            VERIFY_IS_NULL(item.Get());
            wrl::ComPtr<::IObjectModelProvider> objectModel;
            VERIFY_SUCCEEDED(seconds[4].As(&objectModel));
            wrl::ComPtr<IUnknown> model;
            VERIFY_SUCCEEDED(objectModel->GetUnderlyingObjectModel(&model));
            VERIFY_IS_NULL(model.Get());
            wrl::ComPtr<::ISynchronizedInputProvider> synchronizedInput;
            VERIFY_SUCCEEDED(seconds[5].As(&synchronizedInput));
            VERIFY_SUCCEEDED(synchronizedInput->StartListening(SynchronizedInputType_KeyDown));
            wrl::ComPtr<::ICustomNavigationProvider> customNavigation;
            VERIFY_SUCCEEDED(seconds[6].As(&customNavigation));
            wrl::ComPtr<::IRawElementProviderSimple> navigated;
            VERIFY_SUCCEEDED(customNavigation->Navigate(NavigateDirection_FirstChild, &navigated));
            VERIFY_IS_NULL(navigated.Get());
            VERIFY_ARE_EQUAL(callsBefore + 1 + 7, peer->m_calls);

            // Once every reference is gone, a new request yields a provider object that works.
            scrollItem = nullptr;
            virtualizedItem = nullptr;
            textChild = nullptr;
            spreadsheet = nullptr;
            objectModel = nullptr;
            synchronizedInput = nullptr;
            customNavigation = nullptr;
            seconds.clear();
            auto scrollItemAgain = GetRawPattern<::IScrollItemProvider>(provider.Get(), UIA_ScrollItemPatternId);
            VERIFY_IS_NOT_NULL(scrollItemAgain.Get());
            VERIFY_SUCCEEDED(scrollItemAgain->ScrollIntoView());
            VERIFY_ARE_EQUAL(callsBefore + 1 + 7 + 1, peer->m_calls);

            // The same DependencyObject text range returned twice: each range object stays usable on its own.
            auto text = GetRawPattern<::ITextProvider>(provider.Get(), UIA_TextPatternId);
            VERIFY_IS_NOT_NULL(text.Get());
            wrl::ComPtr<::ITextRangeProvider> firstRange;
            wrl::ComPtr<::ITextRangeProvider> secondRange;
            VERIFY_SUCCEEDED(text->get_DocumentRange(&firstRange));
            VERIFY_SUCCEEDED(text->get_DocumentRange(&secondRange));
            VERIFY_IS_NOT_NULL(firstRange.Get());
            VERIFY_IS_NOT_NULL(secondRange.Get());
            firstRange = nullptr;
            AutoBSTR rangeText;
            VERIFY_SUCCEEDED(secondRange->GetText(-1, rangeText.ReleaseAndGetAddressOf()));
            VerifyStringEquals(L"document", rangeText.Get());
        });
    }

    void PatternWrapperDirectProviderIntegrationTests::VerifyPatternsSharingOneObjectReachTheirOwnMembers()
    {
        TestCleanupWrapper cleanup;
        ChildHostButton^ host = nullptr;
        SharedObjectPatternPeer^ objectModelFirst = nullptr;
        SharedObjectPatternPeer^ navigationFirst = nullptr;
        wrl::ComPtr<IUIAutomationElement> elements[2];
        auto release = wil::scope_exit([&]()
        {
            for (auto& element : elements)
            {
                ReleaseOnUiaThread(element);
            }
            RunOnUIThread([&]()
            {
                objectModelFirst = nullptr;
                navigationFirst = nullptr;
                host = nullptr;
            });
        });

        RunOnUIThread([&]()
        {
            auto root = CreateHostTree(L"SharedObjectHost", &host);
            objectModelFirst = ref new SharedObjectPatternPeer(L"ObjectModelFirst");
            navigationFirst = ref new SharedObjectPatternPeer(L"NavigationFirst");
            host->m_children->Append(objectModelFirst);
            host->m_children->Append(navigationFirst);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        elements[0] = FindOnUiaThread(L"ObjectModelFirst");
        elements[1] = FindOnUiaThread(L"NavigationFirst");

        RunOnUIThread([&]()
        {
            VerifySharedObjectPatternsReachOwnMembers(objectModelFirst, UIA_ObjectModelPatternId, L"ObjectModelFirst");
            VerifySharedObjectPatternsReachOwnMembers(navigationFirst, UIA_CustomNavigationPatternId, L"NavigationFirst");
        });
    }

    void PatternWrapperDirectProviderIntegrationTests::VerifyWrapperGettersHandleNullOutPointerWithoutCallingApp()
    {
        TestCleanupWrapper cleanup;
        SourceScene scene;
        wrl::ComPtr<IUIAutomationElement> element;
        auto release = wil::scope_exit([&]()
        {
            ReleaseOnUiaThread(element);
            RunOnUIThread([&]() { scene.Release(); });
        });

        BuildScene(scene, []() {});
        element = FindOnUiaThread(L"DirectSource");

        RunOnUIThread([&]()
        {
            auto provider = GetRawProvider(scene.source);
            VERIFY_IS_NOT_NULL(provider.Get());
            WrapperSet w;
            w.Acquire(provider.Get());

            const int text = scene.mocks.text->m_calls;
            const int document = scene.mocks.document->m_calls;
            const int dropTarget = scene.mocks.dropTarget->m_calls;

            LOG_OUTPUT(L"A null output pointer is handled (accepted as a no-op or rejected) without calling the app.");
            VerifyNullOutputHandled(w.annotation->get_AnnotationTypeName(nullptr), L"annotation->get_AnnotationTypeName");
            VerifyNullOutputHandled(w.annotation->get_Author(nullptr), L"annotation->get_Author");
            VerifyNullOutputHandled(w.annotation->get_DateTime(nullptr), L"annotation->get_DateTime");
            VerifyNullOutputHandled(w.drag->get_DropEffect(nullptr), L"drag->get_DropEffect");
            VerifyNullOutputHandled(w.drag->get_DropEffects(nullptr), L"drag->get_DropEffects");
            VerifyNullOutputHandled(w.drag->GetGrabbedItems(nullptr), L"drag->GetGrabbedItems");
            VerifyNullOutputHandled(w.dropTarget->get_DropTargetEffect(nullptr), L"dropTarget->get_DropTargetEffect");
            VerifyNullOutputHandled(w.dropTarget->get_DropTargetEffects(nullptr), L"dropTarget->get_DropTargetEffects");
            VerifyNullOutputHandled(w.objectModel->GetUnderlyingObjectModel(nullptr), L"objectModel->GetUnderlyingObjectModel");
            VerifyNullOutputHandled(w.spreadsheetItem->get_Formula(nullptr), L"spreadsheetItem->get_Formula");
            VerifyNullOutputHandled(w.styles->get_ExtendedProperties(nullptr), L"styles->get_ExtendedProperties");
            VerifyNullOutputHandled(w.styles->get_FillPatternStyle(nullptr), L"styles->get_FillPatternStyle");
            VerifyNullOutputHandled(w.styles->get_Shape(nullptr), L"styles->get_Shape");
            VerifyNullOutputHandled(w.styles->get_StyleName(nullptr), L"styles->get_StyleName");
            VERIFY_ARE_EQUAL(text, scene.mocks.text->m_calls);
            VERIFY_ARE_EQUAL(document, scene.mocks.document->m_calls);
            VERIFY_ARE_EQUAL(dropTarget, scene.mocks.dropTarget->m_calls);

            LOG_OUTPUT(L"The same getters with an output pointer return the app values.");
            AutoBSTR value;
            VERIFY_SUCCEEDED(w.annotation->get_AnnotationTypeName(value.ReleaseAndGetAddressOf()));
            VerifyStringEquals(L"Comment", value.Get());
            VERIFY_SUCCEEDED(w.annotation->get_Author(value.ReleaseAndGetAddressOf()));
            VerifyStringEquals(L"Ann", value.Get());
            VERIFY_SUCCEEDED(w.annotation->get_DateTime(value.ReleaseAndGetAddressOf()));
            VerifyStringEquals(L"2026-01-02", value.Get());
            VERIFY_SUCCEEDED(w.drag->get_DropEffect(value.ReleaseAndGetAddressOf()));
            VerifyStringEquals(L"copy", value.Get());
            VERIFY_SUCCEEDED(w.dropTarget->get_DropTargetEffect(value.ReleaseAndGetAddressOf()));
            VerifyStringEquals(L"move", value.Get());
            VERIFY_SUCCEEDED(w.spreadsheetItem->get_Formula(value.ReleaseAndGetAddressOf()));
            VerifyStringEquals(L"=A1", value.Get());
            VERIFY_SUCCEEDED(w.styles->get_ExtendedProperties(value.ReleaseAndGetAddressOf()));
            VerifyStringEquals(L"ext=1", value.Get());
            VERIFY_SUCCEEDED(w.styles->get_FillPatternStyle(value.ReleaseAndGetAddressOf()));
            VerifyStringEquals(L"dots", value.Get());
            VERIFY_SUCCEEDED(w.styles->get_Shape(value.ReleaseAndGetAddressOf()));
            VerifyStringEquals(L"circle", value.Get());
            VERIFY_SUCCEEDED(w.styles->get_StyleName(value.ReleaseAndGetAddressOf()));
            VerifyStringEquals(L"Custom Style", value.Get());
            for (auto getter : { &::IDragProvider::get_DropEffects, &::IDragProvider::GetGrabbedItems })
            {
                SAFEARRAY* items = nullptr;
                VERIFY_SUCCEEDED((w.drag.Get()->*getter)(&items));
                auto destroyItems = wil::scope_exit([&]() { if (items) { SafeArrayDestroy(items); } });
                VERIFY_ARE_EQUAL(0, SafeArrayCount(items));
            }
            {
                SAFEARRAY* effects = nullptr;
                VERIFY_SUCCEEDED(w.dropTarget->get_DropTargetEffects(&effects));
                auto destroyEffects = wil::scope_exit([&]() { if (effects) { SafeArrayDestroy(effects); } });
                VERIFY_ARE_EQUAL(0, SafeArrayCount(effects));
            }
            wrl::ComPtr<IUnknown> model;
            VERIFY_SUCCEEDED(w.objectModel->GetUnderlyingObjectModel(&model));
            VERIFY_IS_NULL(model.Get());

            // Each getter reached the app at least once.
            VERIFY_IS_GREATER_THAN_OR_EQUAL(scene.mocks.text->m_calls, text + 3);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(scene.mocks.dropTarget->m_calls, dropTarget + 2);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(scene.mocks.document->m_calls, document + 9);
        });
    }

    void PatternWrapperDirectProviderIntegrationTests::VerifyTextRangeWrapperRejectsForeignRangesAndUnsupportedAttributes()
    {
        TestCleanupWrapper cleanup;
        SourceScene scene;
        wrl::ComPtr<IUIAutomationElement> element;
        auto release = wil::scope_exit([&]()
        {
            ReleaseOnUiaThread(element);
            RunOnUIThread([&]() { scene.Release(); });
        });

        BuildScene(scene, []() {});
        element = FindOnUiaThread(L"DirectSource");

        RunOnUIThread([&]()
        {
            auto provider = GetRawProvider(scene.source);
            VERIFY_IS_NOT_NULL(provider.Get());
            WrapperSet w;
            w.Acquire(provider.Get());
            ::ITextRangeProvider* range = w.textRange.Get();
            wrl::ComPtr<ForeignTextRange> foreign;
            foreign.Attach(new ForeignTextRange());
            const int rangeCalls = scene.mocks.text->m_range->m_calls;

            LOG_OUTPUT(L"Ranges that XAML did not create are rejected without calling either range.");
            int comparison = 0;
            VERIFY_ARE_EQUAL(E_INVALIDARG, range->CompareEndpoints(TextPatternRangeEndpoint_Start, foreign.Get(), TextPatternRangeEndpoint_End, &comparison));
            VERIFY_ARE_EQUAL(E_INVALIDARG, range->MoveEndpointByRange(TextPatternRangeEndpoint_Start, foreign.Get(), TextPatternRangeEndpoint_End));
            BOOL same = FALSE;
            VERIFY_ARE_EQUAL(E_INVALIDARG, range->Compare(foreign.Get(), &same));
            VERIFY_ARE_EQUAL(0L, foreign->m_calls);
            VERIFY_ARE_EQUAL(rangeCalls, scene.mocks.text->m_range->m_calls);

            // XAML's text range wrapper deliberately does not support FindAttribute for the AnnotationObjects and Link
            // attributes yet: UIA does not translate those provider objects back to XAML's wrappers, and the product
            // code states that UIA must be fixed first. Once XAML supports them, replace this block with a positive
            // check that the request reaches the app's range.
            LOG_OUTPUT(L"FindAttribute fails for the AnnotationObjects and Link attributes without calling the app.");
            for (TEXTATTRIBUTEID attribute : { UIA_AnnotationObjectsAttributeId, UIA_LinkAttributeId })
            {
                VARIANT empty;
                VariantInit(&empty);
                ::ITextRangeProvider* found = SentinelPointer<::ITextRangeProvider*>();
                VERIFY_IS_TRUE(FAILED(range->FindAttribute(attribute, empty, FALSE, &found)));
                VERIFY_IS_TRUE(found == SentinelPointer<::ITextRangeProvider*>() || found == nullptr, L"FindAttribute output not filled");
            }
            VERIFY_ARE_EQUAL(rangeCalls, scene.mocks.text->m_range->m_calls);

            LOG_OUTPUT(L"The same calls with XAML's own range and a supported attribute reach the app.");
            comparison = 0x5EED;
            VERIFY_SUCCEEDED(range->CompareEndpoints(TextPatternRangeEndpoint_Start, range, TextPatternRangeEndpoint_End, &comparison));
            VERIFY_ARE_EQUAL(0, comparison);
            VERIFY_SUCCEEDED(range->MoveEndpointByRange(TextPatternRangeEndpoint_Start, range, TextPatternRangeEndpoint_End));
            VARIANT weight;
            VariantInit(&weight);
            weight.vt = VT_I4;
            weight.lVal = 700;
            wrl::ComPtr<::ITextRangeProvider> found;
            VERIFY_SUCCEEDED(range->FindAttribute(UIA_FontWeightAttributeId, weight, FALSE, &found));
            VERIFY_IS_NULL(found.Get());
            VERIFY_ARE_EQUAL(rangeCalls + 3, scene.mocks.text->m_range->m_calls);
            VERIFY_ARE_EQUAL(0L, foreign->m_calls);
        });
    }

    void PatternWrapperDirectProviderIntegrationTests::VerifyProvidersRejectNullOutputsAndMalformedArrayValues()
    {
        TestCleanupWrapper cleanup;
        SourceScene scene;
        wrl::ComPtr<IUIAutomationElement> element;
        auto release = wil::scope_exit([&]()
        {
            ReleaseOnUiaThread(element);
            RunOnUIThread([&]() { scene.Release(); });
        });

        BuildScene(scene, []() {});
        element = FindOnUiaThread(L"DirectSource");
        VERIFY_IS_NOT_NULL(element.Get());

        struct Call
        {
            const wchar_t* name;
            HRESULT result = E_PENDING;
        };
        struct
        {
            bool haveWindow = false;
            bool haveElement = false;
            std::vector<Call> nullOutputs;
            std::vector<Call> malformedArrays;
            bool malformedArraysAllocated = false;
            HRESULT windowRuntimeId = E_PENDING;
            HRESULT windowFirstChild = E_PENDING;
            HRESULT windowFocus = E_PENDING;
            int rangeCallsBefore = 0;
            int rangeCallsAfter = 0;
        } r;

        RunOnUIThread([&]()
        {
            Platform::Object^ windowObject = nullptr;
            TestServices::WindowHelper->GetUIAWindow(&windowObject);
            wrl::ComPtr<::IRawElementProviderFragment> window;
            wrl::ComPtr<::IRawElementProviderFragmentRoot> windowRoot;
            if (windowObject)
            {
                reinterpret_cast<IInspectable*>(windowObject)->QueryInterface(IID_PPV_ARGS(&window));
                reinterpret_cast<IInspectable*>(windowObject)->QueryInterface(IID_PPV_ARGS(&windowRoot));
            }
            r.haveWindow = window && windowRoot;

            auto provider = GetRawProvider(scene.source);
            wrl::ComPtr<::IRawElementProviderFragment> fragment;
            if (provider)
            {
                provider.As(&fragment);
            }
            r.haveElement = fragment != nullptr;
            if (!r.haveWindow || !r.haveElement)
            {
                return;
            }

            r.nullOutputs.push_back({ L"window GetRuntimeId", window->GetRuntimeId(nullptr) });
            r.nullOutputs.push_back({ L"window Navigate(FirstChild)", window->Navigate(NavigateDirection_FirstChild, nullptr) });
            r.nullOutputs.push_back({ L"window ElementProviderFromPoint", windowRoot->ElementProviderFromPoint(0.0, 0.0, nullptr) });
            r.nullOutputs.push_back({ L"window GetFocus", windowRoot->GetFocus(nullptr) });
            r.nullOutputs.push_back({ L"element Navigate(Parent)", fragment->Navigate(NavigateDirection_Parent, nullptr) });

            SAFEARRAY* runtimeId = nullptr;
            r.windowRuntimeId = window->GetRuntimeId(&runtimeId);
            if (runtimeId)
            {
                SafeArrayDestroy(runtimeId);
            }
            wrl::ComPtr<::IRawElementProviderFragment> firstChild;
            r.windowFirstChild = window->Navigate(NavigateDirection_FirstChild, &firstChild);
            wrl::ComPtr<::IRawElementProviderFragment> focused;
            r.windowFocus = windowRoot->GetFocus(&focused);

            WrapperSet w;
            w.Acquire(provider.Get());
            r.rangeCallsBefore = scene.mocks.text->m_range->m_calls;

            // FindAttribute converts an array value with SafeArrayAccessor, which only accepts a 1-D array of the
            // VARIANT's element type.
            SAFEARRAYBOUND bounds[2] = { { 2, 0 }, { 2, 0 } };
            using OwnedSafeArray = wil::unique_any<SAFEARRAY*, decltype(&::SafeArrayDestroy), ::SafeArrayDestroy>;
            OwnedSafeArray twoDimensional(SafeArrayCreate(VT_R8, 2, bounds));
            OwnedSafeArray integers(SafeArrayCreateVector(VT_I4, 0, 2));
            r.malformedArraysAllocated = twoDimensional && integers;
            struct ArrayCase
            {
                const wchar_t* name;
                SAFEARRAY* array;
            };
            const ArrayCase arrayCases[] = {
                { L"null SAFEARRAY", nullptr },
                { L"two-dimensional SAFEARRAY", twoDimensional.get() },
                { L"Int32 SAFEARRAY declared as Double", integers.get() },
            };
            for (const auto& arrayCase : arrayCases)
            {
                VARIANT value;
                VariantInit(&value);
                value.vt = VT_ARRAY | VT_R8;
                value.parray = arrayCase.array;
                wrl::ComPtr<::ITextRangeProvider> found;
                r.malformedArrays.push_back({ arrayCase.name, w.textRange->FindAttribute(UIA_FontSizeAttributeId, value, FALSE, &found) });
            }
            r.rangeCallsAfter = scene.mocks.text->m_range->m_calls;
        });

        VERIFY_IS_TRUE(r.haveWindow);
        VERIFY_IS_TRUE(r.haveElement);
        VERIFY_ARE_EQUAL(static_cast<size_t>(5), r.nullOutputs.size());
        for (const auto& call : r.nullOutputs)
        {
            LOG_OUTPUT(L"%s with a null output pointer returned 0x%08X.", call.name, static_cast<unsigned int>(call.result));
            VERIFY_ARE_EQUAL(E_INVALIDARG, call.result, call.name);
        }

        LOG_OUTPUT(L"Window GetRuntimeId 0x%08X, Navigate(FirstChild) 0x%08X, GetFocus 0x%08X with output pointers.",
            static_cast<unsigned int>(r.windowRuntimeId), static_cast<unsigned int>(r.windowFirstChild), static_cast<unsigned int>(r.windowFocus));
        VERIFY_SUCCEEDED(r.windowRuntimeId);
        VERIFY_SUCCEEDED(r.windowFirstChild);
        VERIFY_SUCCEEDED(r.windowFocus);

        VERIFY_IS_TRUE(r.malformedArraysAllocated);
        VERIFY_ARE_EQUAL(static_cast<size_t>(3), r.malformedArrays.size());
        for (const auto& call : r.malformedArrays)
        {
            LOG_OUTPUT(L"FindAttribute with a %s returned 0x%08X.", call.name, static_cast<unsigned int>(call.result));
            VERIFY_ARE_EQUAL(E_INVALIDARG, call.result, call.name);
        }
        VERIFY_ARE_EQUAL(r.rangeCallsBefore, r.rangeCallsAfter);
    }

} } } } } }
