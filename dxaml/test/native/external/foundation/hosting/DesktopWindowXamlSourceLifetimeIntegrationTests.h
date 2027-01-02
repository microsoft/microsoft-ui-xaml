// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Hosting {

    class DesktopWindowXamlSourceLifetimeIntegrationTests : public WEX::TestClass<DesktopWindowXamlSourceLifetimeIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(DesktopWindowXamlSourceLifetimeIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyInitializeParentWindowRules)
            TEST_METHOD_PROPERTY(L"Description", L"DesktopWindowXamlSource.Initialize rejects a parent window owned by another thread with E_UNEXPECTED and no partial attach; the same instance then attaches to a mirrored parent with its bridge forced to LeftToRight (content stays LeftToRight); after the app mirrors the bridge, new default-FlowDirection content becomes RightToLeft while explicit LeftToRight content is kept; Initialize after Close fails with E_UNEXPECTED.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyActivatedSourceInterfaceSurfaceAndSystemBackdrop)
            TEST_METHOD_PROPERTY(L"Description", L"A DesktopWindowXamlSource created with RoActivateInstance reports its public interfaces through GetIids (each one queryable), has no content and no composition backdrop brush, and its SystemBackdrop property round-trips with exactly one connect for the source XamlRoot and one disconnect on the same target.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyMembersOfClosedSource)
            TEST_METHOD_PROPERTY(L"Description", L"After Close, Content, SystemBackdrop, the composition backdrop brush and SiteBridge are null; setting one of the first three to null does nothing and anything else fails with E_UNEXPECTED; ShouldConstrainPopupsToWorkArea stays true; HasFocus is false and NavigateFocus moves no focus; Initialize fails with E_UNEXPECTED; event handlers can be added and removed, and Close can be called again.")
        END_TEST_METHOD()
    };

} } } } } }
