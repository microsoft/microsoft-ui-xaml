// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <wex.common.h>
#include <wextestclass.h>
#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace ApiSurface {

    // Sweeps the IInspectable surface of the generated DXaml classes (winrtgeneratedclasses): every object a method
    // obtains is asked for each generated class's internal class IID (GeneratedTypeSweepTable.h), for its IIDs (each
    // of which is queried back), for its runtime class name and, for dependency objects, for a value of a
    // DependencyObject-targeted attached property (the property system asks the object for its type index).
    class GeneratedTypeSweepTests
    {
    public:
        BEGIN_TEST_CLASS(GeneratedTypeSweepTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(SweepActivatableGeneratedTypes)
            TEST_METHOD_PROPERTY(L"Description", L"Activates every default-activatable public class of the table through its activation factory (the DLL's own factory for the base classes that are not registered for activation) and inspects each instance: every internal class IID, GetIids (each IID queried back), GetRuntimeClassName, an unknown IID (E_NOINTERFACE) and, for dependency objects, GetValue of a DependencyObject-targeted attached property. Each activation must succeed. Then inspects the activation factory of every generated class the DLL serves (asked from Microsoft.UI.Xaml.dll!DllGetActivationFactory).")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SweepComposedGeneratedTypes)
            TEST_METHOD_PROPERTY(L"Description", L"Composes every composable public class of the table (plain factories, automation peers with an owner element, item automation peers with a parent peer and an item) with an app outer object, inspects the composed object and asks the non-delegating inner object for its IIDs and runtime class name. Each composition must succeed, except the abstract bases and compiled-out features the product rejects, which must fail at the expected step (getting the factory or creating the instance) with their exact HRESULT.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SweepVisualTreeAndAutomationPeers)
            TEST_METHOD_PROPERTY(L"Description", L"Loads a scene with most controls (with open popups), then inspects every element of the visual and popup trees, every automation peer (with its children and pattern providers) and each control's template settings.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SweepEventArgsAndScenarioObjects)
            TEST_METHOD_PROPERTY(L"Description", L"Raises the events of text, date/time, range, split view, scroll viewer, focus, items, frame, flyout, hyperlink, command, content dialog, image source, binding and rendering scenarios and inspects every event args object the handlers receive, plus objects that are only created with constructor arguments.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SweepInternalAndPrivateRoutes)
            TEST_METHOD_PROPERTY(L"Description", L"Inspects objects that only dedicated routes reach: internal classes created from markup with a using:Microsoft.UI.Xaml.Internal namespace, boxes of enums no public property uses (also unboxed by internal properties), command binding expressions, collection change args, a composed NavigationTransitionInfo's storyboards, a ListView's container recycling context, a failed Frame navigation, bitmap and SVG image source events, mouse manipulation inertia and a XamlIsland.")
        END_TEST_METHOD()
    };
} } } } } }
