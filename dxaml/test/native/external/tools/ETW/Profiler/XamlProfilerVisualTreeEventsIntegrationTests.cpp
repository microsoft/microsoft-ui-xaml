// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "XamlProfilerVisualTreeEventsIntegrationTests.h"
#include <TestCleanupWrapper.h>
#include <XamlTailored.h>
#include <Microsoft.UI.Composition.h>
#include <WindowsNumerics.h>
#include "XamlProfilerTraceSession.h"
#include <string>
#include <set>
#include <vector>

using namespace test_infra;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Controls::Primitives;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Hosting;
using namespace Microsoft::UI::Composition;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Tools { namespace ETW { namespace Profiler {

    namespace
    {
        constexpr wchar_t c_childInserted[] = L"WucVisualChildInserted";
        constexpr wchar_t c_childRemoved[] = L"WucVisualChildRemoved";

        // The profiler identifies a visual by its IVisual interface pointer.
        uint64_t VisualIdentity(Visual^ visual)
        {
            Microsoft::WRL::ComPtr<ABI::Microsoft::UI::Composition::IVisual> abiVisual;
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(visual)->QueryInterface(IID_PPV_ARGS(&abiVisual)));
            return reinterpret_cast<uint64_t>(abiVisual.Get());
        }

        size_t FindFirst(const std::vector<ProfilerEvent>& events, const wchar_t* name, uint64_t childVisualId, size_t start = 0)
        {
            for (size_t i = start; i < events.size(); ++i)
            {
                if (events[i].name == name && events[i].childVisualId == childVisualId)
                {
                    return i;
                }
            }
            return events.size();
        }

        void LogEvents(const std::vector<ProfilerEvent>& events)
        {
            LOG_OUTPUT(L"%u WucVisual* events were delivered.", static_cast<unsigned int>(events.size()));
            for (const auto& e : events)
            {
                LOG_OUTPUT(L"  %s parent=0x%I64x child=0x%I64x visual=0x%I64x target=0x%I64x type='%s'",
                    e.name.c_str(), e.parentVisualId, e.childVisualId, e.visualId, e.targetId, e.visualType.c_str());
            }
        }
    }

    bool XamlProfilerVisualTreeEventsIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool XamlProfilerVisualTreeEventsIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool XamlProfilerVisualTreeEventsIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void XamlProfilerVisualTreeEventsIntegrationTests::HandOffVisualInsertRemoveTracedWithVisualIdAndType()
    {
        TestCleanupWrapper cleanup;

        Border^ host = nullptr;
        RunOnUIThread([&]()
        {
            auto root = ref new Canvas();
            host = ref new Border();
            host->Width = 100;
            host->Height = 100;
            root->Children->Append(host);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        struct Step
        {
            Visual^ visual;
            uint64_t id;
            const wchar_t* expectedType;
        };
        std::vector<Step> steps;
        Visual^ finalVisual = nullptr;

        // Created before tracing starts. The derived visual types must each be reported by their most derived type,
        // not by a base type (ShapeVisual and RedirectVisual are also ContainerVisuals). Every one of them is replaced
        // by the next visual, and the last one by a final sprite, so each is removed while the element keeps a child.
        RunOnUIThread([&]()
        {
            Compositor^ compositor = ElementCompositionPreview::GetElementVisual(host)->Compositor;
            SpriteVisual^ sprite = compositor->CreateSpriteVisual();
            sprite->Size = ::Windows::Foundation::Numerics::float2(10, 10);
            steps.push_back({ sprite, VisualIdentity(sprite), L"SpriteVisual" });
            LayerVisual^ layer = compositor->CreateLayerVisual();
            steps.push_back({ layer, VisualIdentity(layer), L"LayerVisual" });
            ShapeVisual^ shape = compositor->CreateShapeVisual();
            steps.push_back({ shape, VisualIdentity(shape), L"ShapeVisual" });
            RedirectVisual^ redirect = compositor->CreateRedirectVisual();
            steps.push_back({ redirect, VisualIdentity(redirect), L"RedirectVisual" });
            ContainerVisual^ container = compositor->CreateContainerVisual();
            steps.push_back({ container, VisualIdentity(container), L"ContainerVisual" });
            finalVisual = compositor->CreateSpriteVisual();
        });

        auto releaseVisuals = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    ElementCompositionPreview::SetElementChildVisual(host, nullptr);
                    steps.clear();
                    finalVisual = nullptr;
                });
            }
            catch (...)
            {
            }
        });

        std::vector<ProfilerEvent> events;
        {
            XamlProfilerTraceSession session(L"WucVisual");
            session.Start();

            std::vector<Visual^> sequence;
            for (const auto& step : steps)
            {
                sequence.push_back(step.visual);
            }
            sequence.push_back(finalVisual);

            for (Visual^ visual : sequence)
            {
                RunOnUIThread([host, visual]()
                {
                    ElementCompositionPreview::SetElementChildVisual(host, visual);
                });
                TestServices::WindowHelper->WaitForIdle();
            }

            events = session.StopAndCollect();
        }

        LogEvents(events);

        const uint64_t finalId = VisualIdentity(finalVisual);
        const size_t finalInsert = FindFirst(events, c_childInserted, finalId);
        VERIFY_IS_LESS_THAN(finalInsert, events.size(), L"The final sprite was reported as inserted.");
        VERIFY_ARE_EQUAL(0, wcscmp(L"SpriteVisual", events[finalInsert].visualType.c_str()));
        VERIFY_ARE_EQUAL(events.size(), FindFirst(events, c_childRemoved, finalId), L"The final sprite is still the child visual.");

        uint64_t parentId = 0;
        size_t previousInsert = 0;
        for (size_t i = 0; i < steps.size(); ++i)
        {
            const auto& step = steps[i];
            LOG_OUTPUT(L"Checking the events of the %s (id 0x%I64x).", step.expectedType, step.id);

            const size_t insert = FindFirst(events, c_childInserted, step.id);
            VERIFY_IS_LESS_THAN(insert, events.size(), L"The child visual was reported as inserted.");
            const ProfilerEvent& inserted = events[insert];
            VERIFY_ARE_NOT_EQUAL(0ULL, static_cast<unsigned long long>(inserted.parentVisualId));
            VERIFY_ARE_NOT_EQUAL(step.id, inserted.parentVisualId);
            if (i == 0)
            {
                parentId = inserted.parentVisualId;
            }
            VERIFY_ARE_EQUAL(parentId, inserted.parentVisualId, L"Every child visual of the element has the same parent visual.");

            // The first event about the visual is its insertion, and every insertion reports its most derived type.
            for (size_t j = 0; j < events.size(); ++j)
            {
                if (events[j].childVisualId == step.id || events[j].visualId == step.id)
                {
                    VERIFY_IS_GREATER_THAN_OR_EQUAL(j, insert, L"No event mentions the visual before it is inserted.");
                    if (events[j].name == c_childInserted)
                    {
                        VERIFY_ARE_EQUAL(0, wcscmp(step.expectedType, events[j].visualType.c_str()), L"VisualType is the most derived visual type.");
                    }
                }
            }

            const size_t removal = FindFirst(events, c_childRemoved, step.id, insert + 1);
            VERIFY_IS_LESS_THAN(removal, events.size(), L"The replaced child visual was reported as removed after it was inserted.");
            VERIFY_ARE_EQUAL(parentId, events[removal].parentVisualId, L"It is removed from the parent it was inserted into.");

            const uint64_t nextId = (i + 1 < steps.size()) ? steps[i + 1].id : finalId;
            VERIFY_IS_LESS_THAN(removal, FindFirst(events, c_childInserted, nextId), L"A replaced visual is removed before its replacement is inserted.");

            if (i > 0)
            {
                VERIFY_IS_GREATER_THAN(insert, previousInsert, L"Visuals are reported in the order they were set.");
            }
            previousInsert = insert;
        }
        VERIFY_IS_GREATER_THAN(finalInsert, previousInsert);
    }

    void XamlProfilerVisualTreeEventsIntegrationTests::WindowedPopupRootAndSubtreeEventsAreConsistent()
    {
        TestCleanupWrapper cleanup;

        Grid^ root = nullptr;
        Popup^ popup = nullptr;
        RunOnUIThread([&]()
        {
            root = ref new Grid();
            root->Width = 200;
            root->Height = 200;
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        auto closePopup = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    if (popup != nullptr)
                    {
                        popup->IsOpen = false;
                        popup->Child = nullptr;
                        popup = nullptr;
                    }
                });
            }
            catch (...)
            {
            }
        });

        std::vector<ProfilerEvent> openEvents;
        {
            XamlProfilerTraceSession session(L"WucVisual");
            session.Start();
            RunOnUIThread([&]()
            {
                popup = ref new Popup();
                popup->ShouldConstrainToRootBounds = false;
                auto child = ref new Border();
                child->Width = 40;
                child->Height = 40;
                child->Background = ref new SolidColorBrush(Microsoft::UI::Colors::Red);
                popup->Child = child;
                popup->XamlRoot = root->XamlRoot;
                popup->IsOpen = true;
            });
            TestServices::WindowHelper->WaitForIdle();
            openEvents = session.StopAndCollect();
        }
        LOG_OUTPUT(L"Events while the windowed popup opens:");
        LogEvents(openEvents);

        // Opening the windowed popup connects a root visual to the popup's content island.
        const ProfilerEvent* rootSet = nullptr;
        for (const auto& e : openEvents)
        {
            VERIFY_IS_FALSE(e.name == L"WucVisualRootCleared" || e.name == L"WucVisualChildrenCleared", L"Opening the popup clears nothing.");
            if (e.name == L"WucVisualRootSet")
            {
                VERIFY_IS_NULL(rootSet, L"The popup's island gets exactly one root visual.");
                rootSet = &e;
            }
        }
        VERIFY_IS_NOT_NULL(rootSet);
        VERIFY_ARE_NOT_EQUAL(0ULL, static_cast<unsigned long long>(rootSet->visualId));
        VERIFY_ARE_NOT_EQUAL(0ULL, static_cast<unsigned long long>(rootSet->targetId));
        // The island root is the popup root's composition node visual, which is always a container visual.
        VERIFY_ARE_EQUAL(0, wcscmp(L"ContainerVisual", rootSet->visualType.c_str()), L"RootSet reports the most derived visual type.");
        const uint64_t rootVisualId = rootSet->visualId;
        const uint64_t targetId = rootSet->targetId;

        // The popup's visuals form one tree under that root visual.
        std::set<uint64_t> popupSubtree{ rootVisualId };
        for (bool grew = true; grew;)
        {
            grew = false;
            for (const auto& e : openEvents)
            {
                if (e.name == c_childInserted && popupSubtree.count(e.parentVisualId) != 0 && popupSubtree.insert(e.childVisualId).second)
                {
                    grew = true;
                }
            }
        }
        LOG_OUTPUT(L"The popup's subtree has %u visuals.", static_cast<unsigned int>(popupSubtree.size()));
        std::set<uint64_t> insertedWhileOpening;
        for (const auto& e : openEvents)
        {
            if (e.name == c_childInserted)
            {
                insertedWhileOpening.insert(e.childVisualId);
            }
        }
        VERIFY_IS_GREATER_THAN(popupSubtree.size(), static_cast<size_t>(2), L"Visuals were inserted under the island root visual.");

        std::vector<ProfilerEvent> closeEvents;
        {
            XamlProfilerTraceSession session(L"WucVisual");
            session.Start();
            RunOnUIThread([&]()
            {
                popup->IsOpen = false;
            });
            TestServices::WindowHelper->WaitForIdle();
            closeEvents = session.StopAndCollect();
        }
        LOG_OUTPUT(L"Events while the windowed popup closes:");
        LogEvents(closeEvents);

        unsigned int rootCleared = 0;
        unsigned int childrenCleared = 0;
        for (const auto& e : closeEvents)
        {
            VERIFY_IS_FALSE(e.name == L"WucVisualRootSet", L"Closing the popup sets no root.");
            if (e.name == L"WucVisualRootCleared")
            {
                ++rootCleared;
                VERIFY_ARE_EQUAL(targetId, e.targetId, L"The root is cleared from the island it was set on.");
            }
            else if (e.name == L"WucVisualChildrenCleared")
            {
                ++childrenCleared;
                VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(popupSubtree.count(e.parentVisualId)), L"Only visuals of the popup's tree have their children cleared.");
            }
            else if (e.name == c_childRemoved)
            {
                VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(insertedWhileOpening.count(e.childVisualId)), L"Only visuals that were inserted while the popup opened are removed.");
            }
        }
        VERIFY_IS_GREATER_THAN_OR_EQUAL(rootCleared, 1u);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(childrenCleared, 1u);
    }

} } } } } } }