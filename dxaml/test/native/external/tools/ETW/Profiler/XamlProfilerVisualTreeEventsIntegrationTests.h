// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Tools { namespace ETW { namespace Profiler {

    class XamlProfilerVisualTreeEventsIntegrationTests : public WEX::TestClass<XamlProfilerVisualTreeEventsIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(XamlProfilerVisualTreeEventsIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(HandOffVisualInsertRemoveTracedWithVisualIdAndType)
            TEST_METHOD_PROPERTY(L"Description",
                L"With the Microsoft-Windows-XAML-Profiler provider enabled in a private in-process ETW session, every visual set with "
                L"ElementCompositionPreview.SetElementChildVisual is reported as WucVisualChildInserted with its IVisual identity "
                L"and its most derived visual type, and as WucVisualChildRemoved from the same parent when it is replaced.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(WindowedPopupRootAndSubtreeEventsAreConsistent)
            TEST_METHOD_PROPERTY(L"Description",
                L"With the XAML profiler provider enabled, opening a windowed popup reports one WucVisualRootSet for its island and "
                L"inserts the popup's visuals under that root; closing it reports WucVisualRootCleared for the same island and "
                L"WucVisualChildrenCleared/WucVisualChildRemoved only for visuals of the popup's tree.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ContentChildInsertAndHandOffVisualEventsAreTraced)
            TEST_METHOD_PROPERTY(L"Description",
                L"With the XAML profiler provider enabled, clearing a ContentControl's content reports ContentChanged with no new "
                L"content and peer handle 0; the Border and Grid of a control template enter the tree with peer handle 0 while the "
                L"control reports its peer; realizing an x:Load element reports one ChildInserted at its index; and the first "
                L"GetElementVisual of an element reports one ContainerVisual GraphicsResourceCreated, a second call none.")
        END_TEST_METHOD()
    };

} } } } } } }
