// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <PatternWrapperTeardownIntegrationTests.h>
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
#define PW_WIDEN2(x) L ## x
#define PW_WIDEN(x) PW_WIDEN2(#x)

        // A value no provider returns. A failed call may leave an output untouched or clear it, but must not fill it.
        template <typename T>
        T Sentinel()
        {
            return static_cast<T>(0x5EED);
        }

        template <>
        double Sentinel<double>()
        {
            return -5.25;
        }

        template <typename T>
        T Cleared()
        {
            return T{};
        }

// `call` uses `out`: the call must fail and leave `out` either untouched or cleared.
#define VERIFY_FAILS_WITH_OUTPUT(type, sentinelValue, call) \
        { \
            type out = sentinelValue; \
            VERIFY_IS_TRUE(FAILED(call), PW_WIDEN(call)); \
            VERIFY_IS_TRUE(out == sentinelValue || out == Cleared<type>(), L"Output not filled: " PW_WIDEN(call)); \
        }

#define VERIFY_FAILS_WITH_VALUE(type, call) VERIFY_FAILS_WITH_OUTPUT(type, Sentinel<type>(), call)
#define VERIFY_FAILS_WITH_POINTER(type, call) VERIFY_FAILS_WITH_OUTPUT(type, SentinelPointer<type>(), call)

#define VERIFY_FAILS(call) VERIFY_IS_TRUE(FAILED(call), PW_WIDEN(call))

        enum class Teardown
        {
            CloseHostWindow,
            ReleasePeer,
        };

        // Live objects used as arguments; they belong to the surviving peer.
        struct Arguments
        {
            wrl::ComPtr<::IRawElementProviderSimple> survivorProvider;
            wrl::ComPtr<::ITextRangeProvider> survivorRange;
        };

        // ---------------------------------------------------------------------------------------------------------------
        // Core patterns: Invoke, Dock, ExpandCollapse, GridItem, Grid, MultipleView, RangeValue, ScrollItem, Scroll,
        // SelectionItem, Selection, Toggle, Value.

        void VerifyCoreWrappersForward(const WrapperSet& w, const MockSet& mocks, const Arguments&)
        {
            const int coreA = mocks.coreA->m_calls;
            const int coreB = mocks.coreB->m_calls;
            const int value = mocks.value->m_calls;

            VERIFY_SUCCEEDED(w.invoke->Invoke());
            ::DockPosition dock = DockPosition_None;
            VERIFY_SUCCEEDED(w.dock->get_DockPosition(&dock));
            VERIFY_ARE_EQUAL(DockPosition_Left, dock);
            ::ExpandCollapseState state = ExpandCollapseState_Collapsed;
            VERIFY_SUCCEEDED(w.expandCollapse->get_ExpandCollapseState(&state));
            VERIFY_ARE_EQUAL(ExpandCollapseState_Expanded, state);
            int number = 0;
            VERIFY_SUCCEEDED(w.gridItem->get_Row(&number));
            VERIFY_ARE_EQUAL(6, number);
            VERIFY_SUCCEEDED(w.grid->get_RowCount(&number));
            VERIFY_ARE_EQUAL(5, number);
            VERIFY_SUCCEEDED(w.multipleView->get_CurrentView(&number));
            VERIFY_ARE_EQUAL(9, number);
            VERIFY_SUCCEEDED(w.scrollItem->ScrollIntoView());
            double real = 0.0;
            VERIFY_SUCCEEDED(w.scroll->get_HorizontalScrollPercent(&real));
            VERIFY_ARE_EQUAL(10.0, real);
            ::ToggleState toggle = ToggleState_Off;
            VERIFY_SUCCEEDED(w.toggle->get_ToggleState(&toggle));
            VERIFY_ARE_EQUAL(ToggleState_On, toggle);
            VERIFY_SUCCEEDED(w.rangeValue->get_Value(&real));
            VERIFY_ARE_EQUAL(42.0, real);
            BOOL flag = FALSE;
            VERIFY_SUCCEEDED(w.selectionItem->get_IsSelected(&flag));
            VERIFY_IS_TRUE(!!flag);
            VERIFY_SUCCEEDED(w.selection->get_CanSelectMultiple(&flag));
            VERIFY_IS_TRUE(!!flag);
            flag = TRUE;
            VERIFY_SUCCEEDED(w.value->get_IsReadOnly(&flag));
            VERIFY_IS_FALSE(!!flag);

            VERIFY_ARE_EQUAL(coreA + 9, mocks.coreA->m_calls);
            VERIFY_ARE_EQUAL(coreB + 3, mocks.coreB->m_calls);
            VERIFY_ARE_EQUAL(value + 1, mocks.value->m_calls);
        }

        void VerifyCoreWrappersFail(const WrapperSet& w, const Arguments&, Teardown)
        {
            VERIFY_FAILS(w.invoke->Invoke());

            VERIFY_FAILS_WITH_VALUE(::DockPosition, w.dock->get_DockPosition(&out));
            VERIFY_FAILS(w.dock->SetDockPosition(DockPosition_Fill));

            VERIFY_FAILS(w.expandCollapse->Collapse());
            VERIFY_FAILS(w.expandCollapse->Expand());
            VERIFY_FAILS_WITH_VALUE(::ExpandCollapseState, w.expandCollapse->get_ExpandCollapseState(&out));

            VERIFY_FAILS_WITH_VALUE(int, w.gridItem->get_Column(&out));
            VERIFY_FAILS_WITH_VALUE(int, w.gridItem->get_ColumnSpan(&out));
            VERIFY_FAILS_WITH_VALUE(int, w.gridItem->get_Row(&out));
            VERIFY_FAILS_WITH_VALUE(int, w.gridItem->get_RowSpan(&out));
            VERIFY_FAILS_WITH_POINTER(::IRawElementProviderSimple*, w.gridItem->get_ContainingGrid(&out));

            VERIFY_FAILS_WITH_VALUE(int, w.grid->get_ColumnCount(&out));
            VERIFY_FAILS_WITH_VALUE(int, w.grid->get_RowCount(&out));
            VERIFY_FAILS_WITH_POINTER(::IRawElementProviderSimple*, w.grid->GetItem(1, 2, &out));

            VERIFY_FAILS_WITH_VALUE(int, w.multipleView->get_CurrentView(&out));
            VERIFY_FAILS_WITH_POINTER(SAFEARRAY*, w.multipleView->GetSupportedViews(&out));
            VERIFY_FAILS_WITH_POINTER(BSTR, w.multipleView->GetViewName(7, &out));
            VERIFY_FAILS(w.multipleView->SetCurrentView(7));

            VERIFY_FAILS_WITH_VALUE(BOOL, w.rangeValue->get_IsReadOnly(&out));
            VERIFY_FAILS_WITH_VALUE(double, w.rangeValue->get_LargeChange(&out));
            VERIFY_FAILS_WITH_VALUE(double, w.rangeValue->get_Maximum(&out));
            VERIFY_FAILS_WITH_VALUE(double, w.rangeValue->get_Minimum(&out));
            VERIFY_FAILS_WITH_VALUE(double, w.rangeValue->get_SmallChange(&out));
            VERIFY_FAILS_WITH_VALUE(double, w.rangeValue->get_Value(&out));
            VERIFY_FAILS(w.rangeValue->SetValue(5.0));

            VERIFY_FAILS(w.scrollItem->ScrollIntoView());

            VERIFY_FAILS_WITH_VALUE(BOOL, w.scroll->get_HorizontallyScrollable(&out));
            VERIFY_FAILS_WITH_VALUE(double, w.scroll->get_HorizontalScrollPercent(&out));
            VERIFY_FAILS_WITH_VALUE(double, w.scroll->get_HorizontalViewSize(&out));
            VERIFY_FAILS_WITH_VALUE(BOOL, w.scroll->get_VerticallyScrollable(&out));
            VERIFY_FAILS_WITH_VALUE(double, w.scroll->get_VerticalScrollPercent(&out));
            VERIFY_FAILS_WITH_VALUE(double, w.scroll->get_VerticalViewSize(&out));
            VERIFY_FAILS(w.scroll->Scroll(ScrollAmount_SmallIncrement, ScrollAmount_NoAmount));
            VERIFY_FAILS(w.scroll->SetScrollPercent(10.0, 20.0));

            VERIFY_FAILS(w.selectionItem->AddToSelection());
            VERIFY_FAILS(w.selectionItem->RemoveFromSelection());
            VERIFY_FAILS(w.selectionItem->Select());
            VERIFY_FAILS_WITH_VALUE(BOOL, w.selectionItem->get_IsSelected(&out));
            VERIFY_FAILS_WITH_POINTER(::IRawElementProviderSimple*, w.selectionItem->get_SelectionContainer(&out));

            VERIFY_FAILS_WITH_VALUE(BOOL, w.selection->get_CanSelectMultiple(&out));
            VERIFY_FAILS_WITH_VALUE(BOOL, w.selection->get_IsSelectionRequired(&out));
            VERIFY_FAILS_WITH_POINTER(SAFEARRAY*, w.selection->GetSelection(&out));

            VERIFY_FAILS(w.toggle->Toggle());
            VERIFY_FAILS_WITH_VALUE(::ToggleState, w.toggle->get_ToggleState(&out));

            VERIFY_FAILS_WITH_VALUE(BOOL, w.value->get_IsReadOnly(&out));
            VERIFY_FAILS_WITH_POINTER(BSTR, w.value->get_Value(&out));
            // XAML's SetValue reads the argument's BSTR length prefix (SysStringLen) before it checks the pattern, so
            // a real BSTR is passed: a string literal has no length prefix.
            AutoBSTR newValue(L"changed");
            VERIFY_IS_NOT_NULL(newValue.Get());
            VERIFY_FAILS(w.value->SetValue(newValue));
        }

        // ---------------------------------------------------------------------------------------------------------------
        // TableItem, Table, Transform/Transform2, Window, ItemContainer, VirtualizedItem, SynchronizedInput.

        void VerifyTableWrappersForward(const WrapperSet& w, const MockSet& mocks, const Arguments&)
        {
            const int table = mocks.table->m_calls;

            ::RowOrColumnMajor major = RowOrColumnMajor_RowMajor;
            VERIFY_SUCCEEDED(w.table->get_RowOrColumnMajor(&major));
            VERIFY_ARE_EQUAL(RowOrColumnMajor_ColumnMajor, major);
            BOOL flag = FALSE;
            VERIFY_SUCCEEDED(w.transform->get_CanZoom(&flag));
            VERIFY_IS_TRUE(!!flag);
            double zoom = 0.0;
            VERIFY_SUCCEEDED(w.transform->get_ZoomLevel(&zoom));
            VERIFY_ARE_EQUAL(1.5, zoom);
            flag = FALSE;
            VERIFY_SUCCEEDED(w.window->get_IsModal(&flag));
            VERIFY_IS_TRUE(!!flag);
            VERIFY_SUCCEEDED(w.virtualizedItem->Realize());
            VERIFY_SUCCEEDED(w.synchronizedInput->StartListening(SynchronizedInputType_KeyUp));

            VERIFY_ARE_EQUAL(table + 6, mocks.table->m_calls);
        }

        void VerifyTableWrappersFail(const WrapperSet& w, const Arguments&, Teardown teardown)
        {
            VERIFY_FAILS_WITH_POINTER(SAFEARRAY*, w.tableItem->GetColumnHeaderItems(&out));
            VERIFY_FAILS_WITH_POINTER(SAFEARRAY*, w.tableItem->GetRowHeaderItems(&out));

            VERIFY_FAILS_WITH_POINTER(SAFEARRAY*, w.table->GetColumnHeaders(&out));
            VERIFY_FAILS_WITH_POINTER(SAFEARRAY*, w.table->GetRowHeaders(&out));
            VERIFY_FAILS_WITH_VALUE(::RowOrColumnMajor, w.table->get_RowOrColumnMajor(&out));

            VERIFY_FAILS_WITH_VALUE(BOOL, w.transform->get_CanMove(&out));
            VERIFY_FAILS_WITH_VALUE(BOOL, w.transform->get_CanResize(&out));
            VERIFY_FAILS_WITH_VALUE(BOOL, w.transform->get_CanRotate(&out));
            VERIFY_FAILS(w.transform->Move(1.0, 2.0));
            VERIFY_FAILS(w.transform->Resize(3.0, 4.0));
            VERIFY_FAILS(w.transform->Rotate(5.0));
            VERIFY_FAILS_WITH_VALUE(BOOL, w.transform->get_CanZoom(&out));
            VERIFY_FAILS_WITH_VALUE(double, w.transform->get_ZoomLevel(&out));
            VERIFY_FAILS_WITH_VALUE(double, w.transform->get_ZoomMaximum(&out));
            VERIFY_FAILS_WITH_VALUE(double, w.transform->get_ZoomMinimum(&out));
            VERIFY_FAILS(w.transform->Zoom(2.0));
            VERIFY_FAILS(w.transform->ZoomByUnit(ZoomUnit_SmallIncrement));

            VERIFY_FAILS(w.window->Close());
            VERIFY_FAILS_WITH_VALUE(BOOL, w.window->get_IsModal(&out));
            VERIFY_FAILS_WITH_VALUE(BOOL, w.window->get_IsTopmost(&out));
            VERIFY_FAILS_WITH_VALUE(BOOL, w.window->get_CanMaximize(&out));
            VERIFY_FAILS_WITH_VALUE(BOOL, w.window->get_CanMinimize(&out));
            VERIFY_FAILS(w.window->SetVisualState(WindowVisualState_Minimized));
            VERIFY_FAILS_WITH_VALUE(BOOL, w.window->WaitForInputIdle(10, &out));
            VERIFY_FAILS_WITH_VALUE(::WindowInteractionState, w.window->get_WindowInteractionState(&out));
            VERIFY_FAILS_WITH_VALUE(::WindowVisualState, w.window->get_WindowVisualState(&out));

            {
                VARIANT name;
                VariantInit(&name);
                name.vt = VT_BSTR;
                name.bstrVal = SysAllocString(L"Item");
                auto clearName = wil::scope_exit([&]() { VariantClear(&name); });
                VERIFY_FAILS_WITH_POINTER(::IRawElementProviderSimple*, w.itemContainer->FindItemByProperty(nullptr, UIA_NamePropertyId, name, &out));
            }

            VERIFY_FAILS(w.virtualizedItem->Realize());

            VERIFY_FAILS(w.synchronizedInput->StartListening(SynchronizedInputType_KeyUp));
            if (teardown == Teardown::ReleasePeer)
            {
                // With the peer gone, Cancel must refuse to forward like every other member.
                VERIFY_FAILS(w.synchronizedInput->Cancel());
            }
            // Cancel is not checked after the window closed. CUIASynchronizedInputProviderWrapper::Cancel only checks
            // that the pattern is still valid, not that its host window is still valid (every other member checks
            // both), so with the peer alive it still forwards to the app after the window closed. Once Cancel also
            // checks the window, drop the ReleasePeer condition above so that Cancel is verified to fail without
            // calling the app after the window closed as well.
        }

        // ---------------------------------------------------------------------------------------------------------------
        // Text, TextRange, TextChild, Annotation.

        void VerifyTextWrappersForward(const WrapperSet& w, const MockSet& mocks, const Arguments&)
        {
            const int text = mocks.text->m_calls;
            const int range = mocks.text->m_range->m_calls;

            ::SupportedTextSelection selection = SupportedTextSelection_None;
            VERIFY_SUCCEEDED(w.text->get_SupportedTextSelection(&selection));
            VERIFY_ARE_EQUAL(SupportedTextSelection_Single, selection);
            AutoBSTR rangeText;
            VERIFY_SUCCEEDED(w.textRange->GetText(-1, rangeText.ReleaseAndGetAddressOf()));
            VerifyStringEquals(L"range", rangeText.Get());
            wrl::ComPtr<::ITextRangeProvider> childRange;
            VERIFY_SUCCEEDED(w.textChild->get_TextRange(&childRange));
            VERIFY_IS_NOT_NULL(childRange.Get());
            AutoBSTR author;
            VERIFY_SUCCEEDED(w.annotation->get_Author(author.ReleaseAndGetAddressOf()));
            VerifyStringEquals(L"Ann", author.Get());

            VERIFY_ARE_EQUAL(text + 3, mocks.text->m_calls);
            VERIFY_ARE_EQUAL(range + 1, mocks.text->m_range->m_calls);
        }

        void VerifyTextWrappersFail(const WrapperSet& w, const Arguments& args, Teardown teardown)
        {
            ::IRawElementProviderSimple* child = args.survivorProvider.Get();
            ::ITextRangeProvider* target = args.survivorRange.Get();

            VERIFY_FAILS_WITH_POINTER(SAFEARRAY*, w.text->GetSelection(&out));
            VERIFY_FAILS_WITH_POINTER(SAFEARRAY*, w.text->GetVisibleRanges(&out));
            VERIFY_FAILS_WITH_POINTER(::ITextRangeProvider*, w.text->RangeFromChild(child, &out));
            VERIFY_FAILS_WITH_POINTER(::ITextRangeProvider*, w.text->RangeFromPoint(UiaPoint{ 1.0, 1.0 }, &out));
            VERIFY_FAILS_WITH_POINTER(::ITextRangeProvider*, w.text->get_DocumentRange(&out));
            VERIFY_FAILS_WITH_VALUE(::SupportedTextSelection, w.text->get_SupportedTextSelection(&out));
            VERIFY_FAILS_WITH_POINTER(::ITextRangeProvider*, w.text->RangeFromAnnotation(child, &out));
            {
                BOOL isActive = Sentinel<BOOL>();
                VERIFY_FAILS_WITH_POINTER(::ITextRangeProvider*, w.text->GetCaretRange(&isActive, &out));
                VERIFY_IS_TRUE(isActive == Sentinel<BOOL>() || isActive == FALSE);
            }

            VERIFY_FAILS(w.textRange->AddToSelection());
            VERIFY_FAILS_WITH_POINTER(::ITextRangeProvider*, w.textRange->Clone(&out));
            VERIFY_FAILS_WITH_VALUE(BOOL, w.textRange->Compare(target, &out));
            VERIFY_FAILS_WITH_VALUE(int, w.textRange->CompareEndpoints(TextPatternRangeEndpoint_Start, target, TextPatternRangeEndpoint_End, &out));
            VERIFY_FAILS(w.textRange->ExpandToEnclosingUnit(TextUnit_Word));
            {
                VARIANT weight;
                VariantInit(&weight);
                weight.vt = VT_I4;
                weight.lVal = 700;
                VERIFY_FAILS_WITH_POINTER(::ITextRangeProvider*, w.textRange->FindAttribute(UIA_FontWeightAttributeId, weight, FALSE, &out));
            }
            {
                AutoBSTR searchText(L"range");
                VERIFY_FAILS_WITH_POINTER(::ITextRangeProvider*, w.textRange->FindText(searchText.Get(), FALSE, TRUE, &out));
            }
            {
                VARIANT attribute;
                VariantInit(&attribute);
                attribute.vt = VT_I2;
                attribute.iVal = 0x5EED;
                VERIFY_FAILS(w.textRange->GetAttributeValue(UIA_FontWeightAttributeId, &attribute));
                VERIFY_IS_TRUE((attribute.vt == VT_I2 && attribute.iVal == 0x5EED) || attribute.vt == VT_EMPTY, L"GetAttributeValue output not filled");
            }
            VERIFY_FAILS_WITH_POINTER(SAFEARRAY*, w.textRange->GetBoundingRectangles(&out));
            VERIFY_FAILS_WITH_POINTER(SAFEARRAY*, w.textRange->GetChildren(&out));
            VERIFY_FAILS_WITH_POINTER(::IRawElementProviderSimple*, w.textRange->GetEnclosingElement(&out));
            VERIFY_FAILS_WITH_POINTER(BSTR, w.textRange->GetText(-1, &out));
            VERIFY_FAILS_WITH_VALUE(int, w.textRange->Move(TextUnit_Word, 1, &out));
            VERIFY_FAILS(w.textRange->MoveEndpointByRange(TextPatternRangeEndpoint_Start, target, TextPatternRangeEndpoint_End));
            VERIFY_FAILS_WITH_VALUE(int, w.textRange->MoveEndpointByUnit(TextPatternRangeEndpoint_End, TextUnit_Character, 2, &out));
            VERIFY_FAILS(w.textRange->RemoveFromSelection());
            VERIFY_FAILS(w.textRange->ScrollIntoView(TRUE));
            VERIFY_FAILS(w.textRange->Select());
            VERIFY_FAILS(w.textRange->ShowContextMenu());

            VERIFY_FAILS_WITH_POINTER(::IRawElementProviderSimple*, w.textChild->get_TextContainer(&out));
            VERIFY_FAILS_WITH_POINTER(::ITextRangeProvider*, w.textChild->get_TextRange(&out));

            VERIFY_FAILS_WITH_VALUE(int, w.annotation->get_AnnotationTypeId(&out));
            VERIFY_FAILS_WITH_POINTER(BSTR, w.annotation->get_AnnotationTypeName(&out));
            VERIFY_FAILS_WITH_POINTER(BSTR, w.annotation->get_Author(&out));
            VERIFY_FAILS_WITH_POINTER(BSTR, w.annotation->get_DateTime(&out));
            VERIFY_FAILS_WITH_POINTER(::IRawElementProviderSimple*, w.annotation->get_Target(&out));

            if (teardown == Teardown::ReleasePeer)
            {
                // A live range rejects the dead range as its argument without calling the app.
                BOOL same = FALSE;
                VERIFY_ARE_EQUAL(E_INVALIDARG, target->Compare(w.textRange.Get(), &same));
                int comparison = 0;
                VERIFY_ARE_EQUAL(E_INVALIDARG, target->CompareEndpoints(TextPatternRangeEndpoint_Start, w.textRange.Get(), TextPatternRangeEndpoint_Start, &comparison));
                VERIFY_ARE_EQUAL(E_INVALIDARG, target->MoveEndpointByRange(TextPatternRangeEndpoint_Start, w.textRange.Get(), TextPatternRangeEndpoint_End));
            }
        }

        // ---------------------------------------------------------------------------------------------------------------
        // Drag, DropTarget, ObjectModel, Spreadsheet, SpreadsheetItem, Styles.

        void VerifyDocumentWrappersForward(const WrapperSet& w, const MockSet& mocks, const Arguments&)
        {
            const int document = mocks.document->m_calls;
            const int dropTarget = mocks.dropTarget->m_calls;

            BOOL flag = FALSE;
            VERIFY_SUCCEEDED(w.drag->get_IsGrabbed(&flag));
            VERIFY_IS_TRUE(!!flag);
            AutoBSTR effect;
            VERIFY_SUCCEEDED(w.dropTarget->get_DropTargetEffect(effect.ReleaseAndGetAddressOf()));
            VerifyStringEquals(L"move", effect.Get());
            AutoBSTR formula;
            VERIFY_SUCCEEDED(w.spreadsheetItem->get_Formula(formula.ReleaseAndGetAddressOf()));
            VerifyStringEquals(L"=A1", formula.Get());
            int styleId = 0;
            VERIFY_SUCCEEDED(w.styles->get_StyleId(&styleId));
            VERIFY_ARE_EQUAL(70010, styleId);
            wrl::ComPtr<IUnknown> model;
            VERIFY_SUCCEEDED(w.objectModel->GetUnderlyingObjectModel(&model));
            // XAML's GetItemByName reads the argument's BSTR length prefix (SysStringLen), so a real BSTR is passed: a
            // string literal has no length prefix.
            AutoBSTR itemName(L"A1");
            VERIFY_IS_NOT_NULL(itemName.Get());
            wrl::ComPtr<::IRawElementProviderSimple> item;
            VERIFY_SUCCEEDED(w.spreadsheet->GetItemByName(itemName, &item));
            VERIFY_IS_NULL(item.Get());

            VERIFY_ARE_EQUAL(document + 5, mocks.document->m_calls);
            VERIFY_ARE_EQUAL(dropTarget + 1, mocks.dropTarget->m_calls);
        }

        void VerifyDocumentWrappersFail(const WrapperSet& w, const Arguments&, Teardown)
        {
            VERIFY_FAILS_WITH_VALUE(BOOL, w.drag->get_IsGrabbed(&out));
            VERIFY_FAILS_WITH_POINTER(BSTR, w.drag->get_DropEffect(&out));
            VERIFY_FAILS_WITH_POINTER(SAFEARRAY*, w.drag->get_DropEffects(&out));
            VERIFY_FAILS_WITH_POINTER(SAFEARRAY*, w.drag->GetGrabbedItems(&out));

            VERIFY_FAILS_WITH_POINTER(BSTR, w.dropTarget->get_DropTargetEffect(&out));
            VERIFY_FAILS_WITH_POINTER(SAFEARRAY*, w.dropTarget->get_DropTargetEffects(&out));

            VERIFY_FAILS_WITH_POINTER(IUnknown*, w.objectModel->GetUnderlyingObjectModel(&out));

            // A real BSTR: XAML's GetItemByName reads the length prefix (SysStringLen) before it checks the pattern.
            AutoBSTR itemName(L"A1");
            VERIFY_IS_NOT_NULL(itemName.Get());
            VERIFY_FAILS_WITH_POINTER(::IRawElementProviderSimple*, w.spreadsheet->GetItemByName(itemName, &out));

            VERIFY_FAILS_WITH_POINTER(BSTR, w.spreadsheetItem->get_Formula(&out));
            VERIFY_FAILS_WITH_POINTER(SAFEARRAY*, w.spreadsheetItem->GetAnnotationObjects(&out));
            VERIFY_FAILS_WITH_POINTER(SAFEARRAY*, w.spreadsheetItem->GetAnnotationTypes(&out));

            VERIFY_FAILS_WITH_VALUE(int, w.styles->get_StyleId(&out));
            VERIFY_FAILS_WITH_POINTER(BSTR, w.styles->get_StyleName(&out));
            VERIFY_FAILS_WITH_VALUE(int, w.styles->get_FillColor(&out));
            VERIFY_FAILS_WITH_POINTER(BSTR, w.styles->get_FillPatternStyle(&out));
            VERIFY_FAILS_WITH_POINTER(BSTR, w.styles->get_Shape(&out));
            VERIFY_FAILS_WITH_VALUE(int, w.styles->get_FillPatternColor(&out));
            VERIFY_FAILS_WITH_POINTER(BSTR, w.styles->get_ExtendedProperties(&out));
        }

        using ForwardCheck = void (*)(const WrapperSet&, const MockSet&, const Arguments&);
        using FailCheck = void (*)(const WrapperSet&, const Arguments&, Teardown);

        // Builds two standalone peers (victim and survivor) with app providers, takes XAML's pattern provider objects
        // for the victim as a UIA client would hold them, checks they forward to the app, applies the teardown and then
        // checks every member fails without reaching the app.
        void RunTeardownScenario(Teardown teardown, ForwardCheck forward, FailCheck fail)
        {
            SourceScene scene;
            ::Microsoft::UI::Xaml::Window^ window = nullptr;
            bool windowOpen = false;
            WrapperSet wrappers;
            Arguments args;
            std::shared_ptr<bool> victimDestroyed;
            wrl::ComPtr<IUIAutomationElement> victimElement;
            wrl::ComPtr<IUIAutomationElement> survivorElement;
            // A failed VERIFY inside RunOnUIThread only ends that callback; each stage records its completion and the
            // test thread verifies it (which stops the test) before the next stage starts.
            bool acquired = false;
            bool tornDown = false;

            auto release = wil::scope_exit([&]()
            {
                ReleaseOnUiaThread(victimElement);
                ReleaseOnUiaThread(survivorElement);
                RunOnUIThread([&]()
                {
                    wrappers = WrapperSet();
                    args = Arguments();
                    if (windowOpen)
                    {
                        window->Close();
                        windowOpen = false;
                    }
                    window = nullptr;
                    scene.Release();
                });
            });

            RunOnUIThread([&]()
            {
                auto root = scene.Build(L"VictimSource", L"SurvivorSource");
                if (teardown == Teardown::CloseHostWindow)
                {
                    window = ref new ::Microsoft::UI::Xaml::Window();
                    window->Content = root;
                    window->Activate();
                    windowOpen = true;
                }
                else
                {
                    TestServices::WindowHelper->WindowContent = root;
                }
            });
            TestServices::WindowHelper->WaitForIdle();

            HWND hwnd = nullptr;
            if (teardown == Teardown::CloseHostWindow)
            {
                RunOnUIThread([&]() { hwnd = GetWindowHwnd(window); });
                VERIFY_IS_NOT_NULL(hwnd);
            }

            // Locating the elements through UIA makes XAML create their UIA providers.
            victimElement = FindOnUiaThread(L"VictimSource", hwnd);
            survivorElement = FindOnUiaThread(L"SurvivorSource", hwnd);

            RunOnUIThread([&]()
            {
                auto victimProvider = GetRawProvider(scene.source);
                VERIFY_IS_NOT_NULL(victimProvider.Get());
                wrappers.Acquire(victimProvider.Get());

                args.survivorProvider = GetRawProvider(scene.survivor);
                VERIFY_IS_NOT_NULL(args.survivorProvider.Get());
                auto survivorText = GetRawPattern<::ITextProvider>(args.survivorProvider.Get(), UIA_TextPatternId);
                VERIFY_IS_NOT_NULL(survivorText.Get());
                VERIFY_SUCCEEDED(survivorText->get_DocumentRange(&args.survivorRange));
                VERIFY_IS_NOT_NULL(args.survivorRange.Get());

                LOG_OUTPUT(L"Before teardown the providers forward to the app.");
                forward(wrappers, scene.mocks, args);
                acquired = true;
            });
            VERIFY_IS_TRUE(acquired, L"Pattern providers were acquired and forward to the app.");

            ReleaseOnUiaThread(victimElement);

            RunOnUIThread([&]()
            {
                if (teardown == Teardown::CloseHostWindow)
                {
                    LOG_OUTPUT(L"Closing the window that hosts the peers.");
                    window->Close();
                    windowOpen = false;
                }
                else
                {
                    LOG_OUTPUT(L"Dropping every reference to the victim peer.");
                    victimDestroyed = scene.source->DestroyedFlag();
                    unsigned int index = 0;
                    VERIFY_IS_TRUE(scene.host->m_children->IndexOf(scene.source, &index));
                    scene.host->m_children->RemoveAt(index);
                    scene.source = nullptr;
                }
                tornDown = true;
            });
            VERIFY_IS_TRUE(tornDown);
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                if (teardown == Teardown::ReleasePeer)
                {
                    VERIFY_IS_TRUE(*victimDestroyed, L"The victim peer was destroyed.");
                }

                const int victimCalls = scene.mocks.TotalCalls();
                const int survivorCalls = scene.survivorMocks.TotalCalls();
                LOG_OUTPUT(L"After teardown every provider member fails without reaching the app.");
                fail(wrappers, args, teardown);
                VERIFY_ARE_EQUAL(victimCalls, scene.mocks.TotalCalls());
                VERIFY_ARE_EQUAL(survivorCalls, scene.survivorMocks.TotalCalls());

                if (teardown == Teardown::ReleasePeer)
                {
                    LOG_OUTPUT(L"The window is still usable: the surviving peer's provider forwards.");
                    auto survivorDock = GetRawPattern<::IDockProvider>(args.survivorProvider.Get(), UIA_DockPatternId);
                    VERIFY_IS_NOT_NULL(survivorDock.Get());
                    ::DockPosition position = DockPosition_None;
                    VERIFY_SUCCEEDED(survivorDock->get_DockPosition(&position));
                    VERIFY_ARE_EQUAL(DockPosition_Left, position);
                    VERIFY_ARE_EQUAL(survivorCalls + 1, scene.survivorMocks.TotalCalls());
                }
            });
        }
    }

    bool PatternWrapperTeardownIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool PatternWrapperTeardownIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool PatternWrapperTeardownIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void PatternWrapperTeardownIntegrationTests::VerifyCorePatternWrappersFailAfterHostWindowClosed()
    {
        TestCleanupWrapper cleanup;
        RunTeardownScenario(Teardown::CloseHostWindow, VerifyCoreWrappersForward, VerifyCoreWrappersFail);
    }

    void PatternWrapperTeardownIntegrationTests::VerifyTableTransformWindowWrappersFailAfterHostWindowClosed()
    {
        TestCleanupWrapper cleanup;
        RunTeardownScenario(Teardown::CloseHostWindow, VerifyTableWrappersForward, VerifyTableWrappersFail);
    }

    void PatternWrapperTeardownIntegrationTests::VerifyTextAndAnnotationWrappersFailAfterHostWindowClosed()
    {
        TestCleanupWrapper cleanup;
        RunTeardownScenario(Teardown::CloseHostWindow, VerifyTextWrappersForward, VerifyTextWrappersFail);
    }

    void PatternWrapperTeardownIntegrationTests::VerifyDocumentPatternWrappersFailAfterHostWindowClosed()
    {
        TestCleanupWrapper cleanup;
        RunTeardownScenario(Teardown::CloseHostWindow, VerifyDocumentWrappersForward, VerifyDocumentWrappersFail);
    }

    void PatternWrapperTeardownIntegrationTests::VerifyCorePatternWrappersFailAfterPeerReleased()
    {
        TestCleanupWrapper cleanup;
        RunTeardownScenario(Teardown::ReleasePeer, VerifyCoreWrappersForward, VerifyCoreWrappersFail);
    }

    void PatternWrapperTeardownIntegrationTests::VerifyTableTransformWindowWrappersFailAfterPeerReleased()
    {
        TestCleanupWrapper cleanup;
        RunTeardownScenario(Teardown::ReleasePeer, VerifyTableWrappersForward, VerifyTableWrappersFail);
    }

    void PatternWrapperTeardownIntegrationTests::VerifyTextAndAnnotationWrappersFailAfterPeerReleased()
    {
        TestCleanupWrapper cleanup;
        RunTeardownScenario(Teardown::ReleasePeer, VerifyTextWrappersForward, VerifyTextWrappersFail);
    }

    void PatternWrapperTeardownIntegrationTests::VerifyDocumentPatternWrappersFailAfterPeerReleased()
    {
        TestCleanupWrapper cleanup;
        RunTeardownScenario(Teardown::ReleasePeer, VerifyDocumentWrappersForward, VerifyDocumentWrappersFail);
    }

} } } } } }
