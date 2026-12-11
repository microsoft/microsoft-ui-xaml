// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Frame {

    class FrameCoverageIntegrationTests : public WEX::TestClass<FrameCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(FrameCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(TemplateBackAndForwardButtonsNavigateHistory)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the Frame's BackButton/ForwardButton template parts navigate back/forward, that after re-templating only the new parts navigate, and that a template without them leaves no button wired.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SetNavigationStateNavigatesToCurrentEntry)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that GetNavigationState calls OnNavigatedFrom (Forward) on the current page and that SetNavigationState(String) on another Frame creates the current page, calls its OnNavigatedTo (Back) without Navigating/Navigated, restores a navigable back stack and round-trips the state.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(NavigatedHandlerFailureRestoresPreviousContent)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that when a Navigated handler fails, NavigationFailed handlers get the target type and failure code and can handle it, an unhandled failure is returned from Navigate, Content returns to the previous page in both cases, a removed handler is not invoked, and later navigation works.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(NavigatingCancelRaisesNavigationStopped)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that when the current page cancels in OnNavigatingFrom, the Frame raises NavigationStopped with the target, not Navigated, keeps its content, and that the navigation completes once the page stops canceling.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DisablingCacheModeOfCachedPageEvictsIt)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that disabling NavigationCacheMode on a page cached by its Frame (Enabled or Required) evicts it, so going back creates a new instance, while an untouched cached page is reused.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DependencyPropertyIdentifiersMatchTypedGetters)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the Frame dependency property identifiers are distinct and stable and that GetValue through them matches the typed CacheSize, IsNavigationStackEnabled, CanGoBack, CanGoForward and BackStackDepth across navigation.")
        END_TEST_METHOD()
    };

} } } } } }
