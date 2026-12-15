// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "UIElementWeakCollectionTests.h"
#include <XamlTailored.h>
#include "TestCleanupWrapper.h"
#include <DisableErrorReportingScopeGuard.h>
#include <ControlHelper.h>
#include <collection.h>
#include <functional>

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Platform::Collections;
using namespace ::Windows::Foundation::Collections;

using namespace test_infra;
using namespace Microsoft::UI::Xaml::Tests::Foundation::Graphics;

bool UIElementWeakCollectionTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

void UIElementWeakCollectionTests::ItemAccess()
{
    auto wh = TestServices::WindowHelper;
    TestCleanupWrapper cleanup;

    RunOnUIThread([&]()
    {
        Canvas^ root = ref new Canvas();
        wh->WindowContent = root;

        Canvas^ e1 = ref new Canvas();
        Canvas^ e2 = ref new Canvas();
        Canvas^ e3 = ref new Canvas();
        Canvas^ e4 = ref new Canvas();

        LOG_OUTPUT(L"> Creating UIElementWeakCollection.");
        UIElementWeakCollection^ weakCollection = ref new UIElementWeakCollection();
        VERIFY_IS_NOT_NULL(weakCollection);
        VERIFY_ARE_EQUAL(0u, weakCollection->Size);

        LOG_OUTPUT(L"> Appending to UIElementWeakCollection.");
        weakCollection->Append(e1);
        weakCollection->Append(e4);

        LOG_OUTPUT(L"> Retrieving from UIElementWeakCollection.");
        VERIFY_ARE_EQUAL(2u, weakCollection->Size);
        VERIFY_ARE_EQUAL(e1, weakCollection->GetAt(0));
        VERIFY_ARE_EQUAL(e4, weakCollection->GetAt(1));

        LOG_OUTPUT(L"> Inserting into UIElementWeakCollection.");
        weakCollection->InsertAt(2, e3);
        weakCollection->InsertAt(1, e2);

        LOG_OUTPUT(L"> Retrieving from UIElementWeakCollection.");
        VERIFY_ARE_EQUAL(4u, weakCollection->Size);
        VERIFY_ARE_EQUAL(e1, weakCollection->GetAt(0));
        VERIFY_ARE_EQUAL(e2, weakCollection->GetAt(1));
        VERIFY_ARE_EQUAL(e4, weakCollection->GetAt(2));
        VERIFY_ARE_EQUAL(e3, weakCollection->GetAt(3));

        LOG_OUTPUT(L"> Removing from UIElementWeakCollection.");
        weakCollection->RemoveAt(2);

        LOG_OUTPUT(L"> Iterating over UIElementWeakCollection.");
        VERIFY_ARE_EQUAL(3u, weakCollection->Size);
        Vector<UIElement^> expected({ e1, e2, e3 });
        IIterator<UIElement^>^ expectedIterator = expected.First();
        for (UIElement^ item : weakCollection)
        {
            VERIFY_ARE_EQUAL(expectedIterator->Current, item);
            expectedIterator->MoveNext();
        }
        VERIFY_IS_FALSE(expectedIterator->HasCurrent);

        LOG_OUTPUT(L"> Removing from UIElementWeakCollection.");
        weakCollection->RemoveAtEnd();

        LOG_OUTPUT(L"> Retrieving from UIElementWeakCollection.");
        VERIFY_ARE_EQUAL(2u, weakCollection->Size);
        VERIFY_ARE_EQUAL(e1, weakCollection->GetAt(0));
        VERIFY_ARE_EQUAL(e2, weakCollection->GetAt(1));

        LOG_OUTPUT(L"> Setting element of UIElementWeakCollection.");
        weakCollection->SetAt(0, e4);

        LOG_OUTPUT(L"> Retrieving from UIElementWeakCollection.");
        VERIFY_ARE_EQUAL(2u, weakCollection->Size);
        VERIFY_ARE_EQUAL(e4, weakCollection->GetAt(0));
        VERIFY_ARE_EQUAL(e2, weakCollection->GetAt(1));

        LOG_OUTPUT(L"> Clearing from UIElementWeakCollection.");
        weakCollection->Clear();
        VERIFY_ARE_EQUAL(0u, weakCollection->Size);

        LOG_OUTPUT(L"> Try to insert past the end of UIElementWeakCollection. Expect bounds error.");
        VERIFY_THROWS_SPECIFIC_WINRT(weakCollection->InsertAt(5, e3), Platform::Exception^, [](Platform::Exception^ ex) { return ex->HResult == E_BOUNDS; });
    });
    wh->WaitForIdle();
}

void UIElementWeakCollectionTests::WeakRef()
{
    auto wh = TestServices::WindowHelper;
    TestCleanupWrapper cleanup;

    UIElementWeakCollection^ weakCollection;
    Canvas^ e1;
    Canvas^ e2;
    Canvas^ e3;
    Canvas^ e4;
    RunOnUIThread([&]()
    {
        Canvas^ root = ref new Canvas();
        wh->WindowContent = root;

        e1 = ref new Canvas();
        e2 = ref new Canvas();
        e3 = ref new Canvas();
        e4 = ref new Canvas();

        LOG_OUTPUT(L"> Creating UIElementWeakCollection.");
        weakCollection = ref new UIElementWeakCollection();
        VERIFY_IS_NOT_NULL(weakCollection);
        VERIFY_ARE_EQUAL(0u, weakCollection->Size);

        LOG_OUTPUT(L"> Appending to UIElementWeakCollection.");
        weakCollection->Append(e1);
        weakCollection->Append(e2);
        weakCollection->Append(e3);
        weakCollection->Append(e4);

        LOG_OUTPUT(L"> Retrieving from UIElementWeakCollection.");
        VERIFY_ARE_EQUAL(4u, weakCollection->Size);
        VERIFY_ARE_EQUAL(e1, weakCollection->GetAt(0));
        VERIFY_ARE_EQUAL(e2, weakCollection->GetAt(1));
        VERIFY_ARE_EQUAL(e3, weakCollection->GetAt(2));
        VERIFY_ARE_EQUAL(e4, weakCollection->GetAt(3));
    });
    wh->WaitForIdle();

    RunOnUIThread([&]()
    {
        LOG_OUTPUT(L"> Releasing some items.");
        e2 = nullptr;
        e4 = nullptr;

        LOG_OUTPUT(L"> Retrieving from UIElementWeakCollection. The released items should return null.");
        VERIFY_ARE_EQUAL(4u, weakCollection->Size);
        VERIFY_ARE_EQUAL(e1, weakCollection->GetAt(0));
        VERIFY_IS_NULL(weakCollection->GetAt(1));
        VERIFY_ARE_EQUAL(e3, weakCollection->GetAt(2));
        VERIFY_IS_NULL(weakCollection->GetAt(3));

        LOG_OUTPUT(L"> Iterating over UIElementWeakCollection. The released items should return null.");
        VERIFY_ARE_EQUAL(4u, weakCollection->Size);
        Vector<UIElement^> expected({ e1, nullptr, e3, nullptr });
        IIterator<UIElement^>^ expectedIterator = expected.First();
        for (UIElement^ item : weakCollection)
        {
            VERIFY_ARE_EQUAL(expectedIterator->Current, item);
            expectedIterator->MoveNext();
        }
        VERIFY_IS_FALSE(expectedIterator->HasCurrent);
    });
}

void UIElementWeakCollectionTests::NonDependencyObject()
{
    auto wh = TestServices::WindowHelper;
    TestCleanupWrapper cleanup;

    RunOnUIThread([&]()
    {
        Canvas^ root = ref new Canvas();
        wh->WindowContent = root;

        LOG_OUTPUT(L"> Creating UIElementWeakCollection.");
        UIElementWeakCollection^ weakCollection = ref new UIElementWeakCollection();
        VERIFY_IS_NOT_NULL(weakCollection);

        LOG_OUTPUT(L"> Casting to IInspectable.");
        wrl::ComPtr<IInspectable> weakCollectionII = reinterpret_cast<IInspectable*>(weakCollection);
        VERIFY_IS_NOT_NULL(weakCollectionII);

        {
            LOG_OUTPUT(L"> QI to DependencyObject. This should fail.");
            void* dependencyObject = nullptr;
            HRESULT castHR = weakCollectionII->QueryInterface(__uuidof(DependencyObject^), &dependencyObject);
            VERIFY_ARE_EQUAL(E_NOINTERFACE, castHR);
            VERIFY_IS_NULL(dependencyObject);
        }

        {
            LOG_OUTPUT(L"> QI to IDependencyObject. This should fail.");
            void* dependencyObject = nullptr;
            HRESULT castHR = weakCollectionII->QueryInterface(__uuidof(IDependencyObject^), &dependencyObject);
            VERIFY_ARE_EQUAL(E_NOINTERFACE, castHR);
            VERIFY_IS_NULL(dependencyObject);
        }
    });
}

namespace
{
    // Runs a product call that may throw and returns its HRESULT, so a failure can be checked on the test thread.
    HRESULT HResultOf(const std::function<void()>& call)
    {
        try
        {
            call();
        }
        catch (Platform::Exception^ e)
        {
            return e->HResult;
        }
        return S_OK;
    }
}

void UIElementWeakCollectionTests::ThemeShadowReceiversValidateItems()
{
    TestCleanupWrapper cleanup;
    auto wh = TestServices::WindowHelper;
    DisableErrorReportingScopeGuard disableErrorReporting;

    // Tree: root > outer > owner (owner.Shadow = shadow), plus siblings s1 and s2 under root.
    HRESULT nullAppendHr = S_OK, nullInsertHr = S_OK, siblingAppendHr = E_FAIL, siblingInsertHr = E_FAIL;
    HRESULT ownerAppendHr = S_OK, outerAppendHr = S_OK, rootAppendHr = S_OK;
    unsigned int sizeAfterNull = 99, sizeAfterAncestors = 99;
    bool insertedFirst = false, appendedSecond = false, itemsKept = false;

    RunOnUIThread([&]()
    {
        Canvas^ root = ref new Canvas();
        Canvas^ outer = ref new Canvas();
        Canvas^ owner = ref new Canvas();
        Canvas^ s1 = ref new Canvas();
        Canvas^ s2 = ref new Canvas();
        outer->Children->Append(owner);
        root->Children->Append(outer);
        root->Children->Append(s1);
        root->Children->Append(s2);
        wh->WindowContent = root;

        ThemeShadow^ shadow = ref new ThemeShadow();
        owner->Shadow = shadow;
        UIElementWeakCollection^ receivers = shadow->Receivers;

        LOG_OUTPUT(L"> Null receivers are rejected.");
        nullAppendHr = HResultOf([&]() { receivers->Append(nullptr); });
        nullInsertHr = HResultOf([&]() { receivers->InsertAt(0, nullptr); });
        sizeAfterNull = receivers->Size;

        LOG_OUTPUT(L"> A non-ancestor receiver is appended, a second one is inserted first.");
        siblingAppendHr = HResultOf([&]() { receivers->Append(s1); });
        siblingInsertHr = HResultOf([&]() { receivers->InsertAt(0, s2); });
        insertedFirst = receivers->Size == 2 && ControlHelper::AreSameObject(receivers->GetAt(0), s2);
        appendedSecond = receivers->Size == 2 && ControlHelper::AreSameObject(receivers->GetAt(1), s1);

        LOG_OUTPUT(L"> The element using the shadow and its ancestors are rejected.");
        ownerAppendHr = HResultOf([&]() { receivers->Append(owner); });
        outerAppendHr = HResultOf([&]() { receivers->Append(outer); });
        rootAppendHr = HResultOf([&]() { receivers->Append(root); });
        sizeAfterAncestors = receivers->Size;
        itemsKept = sizeAfterAncestors == 2 && ControlHelper::AreSameObject(receivers->GetAt(0), s2) && ControlHelper::AreSameObject(receivers->GetAt(1), s1);

        // Product bug: CUIElementWeakCollection doesn't override CCollection::IndexOf, which always fails with
        // E_INVALIDARG, so IndexOf reports every element as not found, even a present receiver. Once fixed, verify
        // here that IndexOf(s1) returns true with index 1 and that IndexOf(outer) returns false.
    });
    wh->WaitForIdle();

    VERIFY_ARE_EQUAL(E_INVALIDARG, nullAppendHr);
    VERIFY_ARE_EQUAL(E_INVALIDARG, nullInsertHr);
    VERIFY_ARE_EQUAL(0u, sizeAfterNull);
    VERIFY_ARE_EQUAL(S_OK, siblingAppendHr);
    VERIFY_ARE_EQUAL(S_OK, siblingInsertHr);
    VERIFY_IS_TRUE(insertedFirst);
    VERIFY_IS_TRUE(appendedSecond);
    VERIFY_ARE_EQUAL(E_INVALIDARG, ownerAppendHr);
    VERIFY_ARE_EQUAL(E_INVALIDARG, outerAppendHr);
    VERIFY_ARE_EQUAL(E_INVALIDARG, rootAppendHr);
    VERIFY_ARE_EQUAL(2u, sizeAfterAncestors);
    VERIFY_IS_TRUE(itemsKept);

    // Unlike the typed collection API, markup can try to add a non-UIElement item to Receivers: loading such markup
    // fails, while the same markup with a Canvas item loads.
    HRESULT brushMarkupHr = S_OK, canvasMarkupHr = E_FAIL;
    unsigned int markupReceiverCount = 0;
    RunOnUIThread([&]()
    {
        auto loadShadow = [](const wchar_t* receiver)
        {
            return safe_cast<ThemeShadow^>(Markup::XamlReader::Load(ref new Platform::String((
                std::wstring(L"<ThemeShadow xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><ThemeShadow.Receivers>")
                + receiver + L"</ThemeShadow.Receivers></ThemeShadow>").c_str())));
        };
        brushMarkupHr = HResultOf([&]() { loadShadow(L"<SolidColorBrush/>"); });
        canvasMarkupHr = HResultOf([&]() { markupReceiverCount = loadShadow(L"<Canvas/>")->Receivers->Size; });
    });
    const HRESULT xamlParseFailed = static_cast<HRESULT>(0x802B000A); // E_XAMLPARSEFAILED (no test-visible symbol)
    VERIFY_ARE_EQUAL(S_OK, canvasMarkupHr);
    VERIFY_ARE_EQUAL(1u, markupReceiverCount);
    VERIFY_ARE_EQUAL(xamlParseFailed, brushMarkupHr);

    // A shadow kept in a live Grid's resources reaches the Grid through the dictionary's parent.
    HRESULT gridAppendHr = S_OK, gridChildAppendHr = E_FAIL;
    unsigned int resourceReceiverCount = 99;
    RunOnUIThread([&]()
    {
        Grid^ grid = ref new Grid();
        Border^ gridChild = ref new Border();
        grid->Children->Append(gridChild);
        wh->WindowContent = grid;

        ThemeShadow^ shadow = ref new ThemeShadow();
        grid->Resources->Insert(ref new Platform::String(L"shadow"), shadow);
        gridAppendHr = HResultOf([&]() { shadow->Receivers->Append(grid); });
        gridChildAppendHr = HResultOf([&]() { shadow->Receivers->Append(gridChild); });
        resourceReceiverCount = shadow->Receivers->Size;
    });
    wh->WaitForIdle();

    VERIFY_ARE_EQUAL(E_INVALIDARG, gridAppendHr);
    VERIFY_ARE_EQUAL(S_OK, gridChildAppendHr);
    VERIFY_ARE_EQUAL(1u, resourceReceiverCount);
}
