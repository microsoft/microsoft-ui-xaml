// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "XamlLogging.h"
#include "SolidColorBrushUnitTests.h"
#include "SolidColorBrush.h"
#include <MockDComp-UnitTestHelpers.h>
#include "UIElement.h"
#include "BrushParams.h"
#include "WUCBrushManager.h"
#include "SharedTransitionAnimations.h"
#include "MockEasingFunctions.h"
#include "PropertyTransitions.h"

extern int g_activeBrushTransitionCount; // CoreServices_Stub.cpp

namespace Windows { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Brushes {

void SolidColorBrushUnitTests::ValidateSetUpSolidColorBrushTransition()
{
    SharedTransitionAnimations sharedTransitionAnimations;
    WUCBrushManager brushManager;
    CSolidColorBrush brush;
    CSolidColorBrush brush2;
    brush2.m_rgb = 0x12345678;
    CUIElement element1;
    CUIElement element2;

    wrl::ComPtr<MockEasingFunctionStatics> easingFunctionStatics;
    easingFunctionStatics.Attach(new MockEasingFunctionStatics());

    Microsoft::WRL::ComPtr<WUComp::ICompositor> compositor;
    VERIFY_SUCCEEDED(MockDComp::CreateMockCompositor(&compositor));
    brushManager.m_sharedTransitionAnimationsNoRef = &sharedTransitionAnimations;
    brushManager.m_easingFunctionStatics = easingFunctionStatics.Get();
    brushManager.m_compositor = compositor.Get();

    WUComp::ICompositionBrush* defaultBrush = brush.GetWUCBrush(compositor.Get());
    WUComp::ICompositionBrush* wucTransitioningBrush = nullptr;
    WUComp::ICompositionScopedBatch* wucScopedBatch = nullptr;

    {
        LOG_OUTPUT(L"> Neither element has a brush transition. Both should return the same default brush.");
        WUComp::ICompositionBrush* wucBrush1 = brushManager.GetColorBrush(&brush, { &element1, ElementBrushProperty::Fill }).Get();
        VERIFY_ARE_EQUAL(defaultBrush, wucBrush1);

        WUComp::ICompositionBrush* wucBrush2 = brushManager.GetColorBrush(&brush, { &element2, ElementBrushProperty::Fill }).Get();
        VERIFY_ARE_EQUAL(defaultBrush, wucBrush2);
    }

    {
        LOG_OUTPUT(L"> Set up a SolidColorBrush transition for element1.Fill.");
        wf::TimeSpan duration = {0};
        brushManager.SetUpBrushTransitionIfAllowedHelper(&brush2, &brush, element1, ElementBrushProperty::Fill, duration);

        LOG_OUTPUT(L"  > Verify the brush transition has been set up.");
        VERIFY_ARE_EQUAL(static_cast<size_t>(1), brushManager.m_wucColorBrushTransitions->size());
        {
            const SolidColorBrushTransitionState& transitionState = brushManager.m_wucColorBrushTransitions->at(0);
            VERIFY_IS_NULL(transitionState.m_wucBrush.Get());
            VERIFY_ARE_EQUAL(0x12345678, transitionState.m_fromARGB.value());
            VERIFY_IS_NULL(transitionState.m_wucScopedBatch.Get());
            VERIFY_ARE_EQUAL(0, transitionState.m_wucCompletedEventToken.value);
        }

        LOG_OUTPUT(L"> Access the WUC brush. That WUC brush should no longer be the default.");
        wucTransitioningBrush = brushManager.GetColorBrush(&brush, { &element1, ElementBrushProperty::Fill }).Get();
        VERIFY_ARE_NOT_EQUAL(defaultBrush, wucTransitioningBrush);

        LOG_OUTPUT(L"  > Verify the brush transition animation has started.");
        VERIFY_ARE_EQUAL(static_cast<size_t>(1), brushManager.m_wucColorBrushTransitions->size());
        {
            const SolidColorBrushTransitionState& transitionState = brushManager.m_wucColorBrushTransitions->at(0);
            VERIFY_ARE_EQUAL(0x12345678, transitionState.m_fromARGB.value());
            wucScopedBatch = transitionState.m_wucScopedBatch.Get();
            VERIFY_IS_NOT_NULL(wucScopedBatch);
            LOG_OUTPUT(L"  > This token should exist if we were running against real DComp.");
            VERIFY_ARE_EQUAL(0, transitionState.m_wucCompletedEventToken.value);
        }

        LOG_OUTPUT(L"  > Verify other usages of this brush still return the default.");
        WUComp::ICompositionBrush* wucBrush2 = brushManager.GetColorBrush(&brush, { &element1, ElementBrushProperty::Stroke }).Get();
        VERIFY_ARE_EQUAL(defaultBrush, wucBrush2);

        WUComp::ICompositionBrush* wucBrush3 = brushManager.GetColorBrush(&brush, { &element2, ElementBrushProperty::Fill }).Get();
        VERIFY_ARE_EQUAL(defaultBrush, wucBrush3);

        LOG_OUTPUT(L"> Access the WUC brush again should return the same transitioning brush.");
        WUComp::ICompositionBrush* wucBrush4 = brushManager.GetColorBrush(&brush, { &element1, ElementBrushProperty::Fill }).Get();
        VERIFY_ARE_EQUAL(wucTransitioningBrush, wucBrush4);

        LOG_OUTPUT(L"> Tearing down the SolidColorBrush transition for element1.Fill. That WUC brush revert to the default.");
        WUCBrushManager::OnBrushTransitionCompleted(brushManager.m_wucColorBrushTransitions, wucScopedBatch);

        LOG_OUTPUT(L"  > Verify the brush transition has been cleaned up.");
        VERIFY_ARE_EQUAL(static_cast<size_t>(0), brushManager.m_wucColorBrushTransitions->size());
        WUComp::ICompositionBrush* wucBrush5 = brushManager.GetColorBrush(&brush, { &element1, ElementBrushProperty::Fill }).Get();
        VERIFY_ARE_EQUAL(defaultBrush, wucBrush5);
    }
}

void SolidColorBrushUnitTests::SkipBrushTransitionsBeforeFirstDraw()
{
    WUCBrushManager brushManager;
    CSolidColorBrush firstBrush;
    CSolidColorBrush secondBrush;
    secondBrush.m_rgb = 0xff123456;
    CUIElement element;

    #pragma warning(suppress: 6387) // This test does not need core services.
    CREATEPARAMETERS cp(nullptr);
    xref_ptr<CDependencyObject> transition;
    VERIFY_SUCCEEDED(CBrushTransition::Create(transition.ReleaseAndGetAddressOf(), &cp));
    const auto& brushTransition = *static_cast<CBrushTransition*>(transition.get());

    VERIFY_IS_FALSE(element.IsInPCScene());

    LOG_OUTPUT(L"> An initial background must not fade in from transparent before the first draw.");
    brushManager.SetUpBrushTransitionIfAllowed(nullptr, &firstBrush, element, ElementBrushProperty::Fill, brushTransition);
    VERIFY_IS_FALSE(brushManager.HasActiveBrushTransitions(&element));

    LOG_OUTPUT(L"> Repeated background changes before the first draw must not queue a transition.");
    brushManager.SetUpBrushTransitionIfAllowed(&firstBrush, &secondBrush, element, ElementBrushProperty::Fill, brushTransition);
    VERIFY_IS_TRUE(brushManager.m_wucColorBrushTransitions->empty());

    LOG_OUTPUT(L"> A background change after the first draw must queue a transition.");
    element.SetHasRenderedContent(true);
    brushManager.SetUpBrushTransitionIfAllowed(&firstBrush, &secondBrush, element, ElementBrushProperty::Fill, brushTransition);
    VERIFY_IS_TRUE(brushManager.HasActiveBrushTransition(&element, ElementBrushProperty::Fill));
}

void SolidColorBrushUnitTests::CleanUpUndrawnBrushTransition()
{
    WUCBrushManager brushManager;
    CSolidColorBrush firstBrush;
    CSolidColorBrush secondBrush;
    CUIElement element;
    CUIElement otherElement;
    const wf::TimeSpan duration = {0};

    #pragma warning(suppress: 6387) // This test does not need core services.
    CREATEPARAMETERS cp(nullptr);
    xref_ptr<CDependencyObject> transition;
    VERIFY_SUCCEEDED(CBrushTransition::Create(transition.ReleaseAndGetAddressOf(), &cp));
    const auto& brushTransition = *static_cast<CBrushTransition*>(transition.get());

    LOG_OUTPUT(L"> Seed pending transitions to model a background change followed by leaving the scene.");
    brushManager.SetUpBrushTransitionIfAllowedHelper(&firstBrush, &secondBrush, element, ElementBrushProperty::Fill, duration);
    brushManager.SetUpBrushTransitionIfAllowedHelper(&firstBrush, &secondBrush, element, ElementBrushProperty::Stroke, duration);
    brushManager.SetUpBrushTransitionIfAllowedHelper(&firstBrush, &secondBrush, otherElement, ElementBrushProperty::Fill, duration);
    VERIFY_ARE_EQUAL(static_cast<size_t>(3), brushManager.m_wucColorBrushTransitions->size());
    VERIFY_IS_FALSE(element.IsInPCScene());

    LOG_OUTPUT(L"> Even a same-brush assignment must clear the pending transition while outside the scene.");
    brushManager.SetUpBrushTransitionIfAllowed(&secondBrush, &secondBrush, element, ElementBrushProperty::Fill, brushTransition);
    VERIFY_IS_FALSE(brushManager.HasActiveBrushTransition(&element, ElementBrushProperty::Fill));
    VERIFY_IS_TRUE(brushManager.HasActiveBrushTransition(&element, ElementBrushProperty::Stroke));
    VERIFY_IS_TRUE(brushManager.HasActiveBrushTransition(&otherElement, ElementBrushProperty::Fill));
    VERIFY_ARE_EQUAL(static_cast<size_t>(2), brushManager.m_wucColorBrushTransitions->size());

    LOG_OUTPUT(L"> Clearing the brush must also clear a pending transition without affecting other elements.");
    brushManager.SetUpBrushTransitionIfAllowed(&secondBrush, nullptr, element, ElementBrushProperty::Stroke, brushTransition);
    VERIFY_IS_FALSE(brushManager.HasActiveBrushTransitions(&element));
    VERIFY_IS_TRUE(brushManager.HasActiveBrushTransitions(&otherElement));
    VERIFY_ARE_EQUAL(static_cast<size_t>(1), brushManager.m_wucColorBrushTransitions->size());
}

namespace
{
    // MockDComp doesn't issue Completed tokens. Record actual unsubscriptions when entries move or leave the vector.
    class TrackedBatch final : public wrl::RuntimeClass<WUComp::ICompositionScopedBatch>
    {
        InspectableClass(L"TrackedBatch", BaseTrust);

    public:
        using Handler = wf::ITypedEventHandler<IInspectable*, WUComp::CompositionBatchCompletedEventArgs*>;
        wrl::ComPtr<Handler> handler;
        unsigned removals{};

        IFACEMETHODIMP add_Completed(Handler* callback, EventRegistrationToken* token) override
        {
            handler = callback;
            *token = {1};
            return S_OK;
        }
        IFACEMETHODIMP remove_Completed(EventRegistrationToken token) override
        {
            VERIFY_ARE_EQUAL(1LL, token.value);
            ++removals;
            handler.Reset();
            return S_OK;
        }
        IFACEMETHODIMP get_IsActive(boolean*) override { return E_NOTIMPL; }
        IFACEMETHODIMP get_IsEnded(boolean*) override { return E_NOTIMPL; }
        IFACEMETHODIMP End() override { return E_NOTIMPL; }
        IFACEMETHODIMP Resume() override { return E_NOTIMPL; }
        IFACEMETHODIMP Suspend() override { return E_NOTIMPL; }
    };
}

void SolidColorBrushUnitTests::CleanUpInterruptedBrushTransitions()
{
    CSolidColorBrush firstBrush, runningBrush, pendingBrush;
    CUIElement elements[2];
    SharedTransitionAnimations animations;
    WUCBrushManager manager;
    wrl::ComPtr<MockEasingFunctionStatics> easing;
    easing.Attach(new MockEasingFunctionStatics());
    manager.m_sharedTransitionAnimationsNoRef = &animations;
    manager.m_easingFunctionStatics = easing.Get();
    VERIFY_SUCCEEDED(MockDComp::CreateMockCompositor(&manager.m_compositor));

    auto start = [&](CUIElement& element)
    {
        manager.SetUpBrushTransitionIfAllowedHelper(&firstBrush, &runningBrush, element, ElementBrushProperty::Fill, {});
        manager.GetColorBrush(&runningBrush, { &element, ElementBrushProperty::Fill });
        auto transitions = manager.m_wucColorBrushTransitions;
        auto entry = std::find_if(transitions->begin(), transitions->end(), [&](const auto& t) { return t.m_element == &element; });
        VERIFY_IS_NOT_NULL(entry->m_wucScopedBatch.Get());
        auto batch = wrl::Make<TrackedBatch>();
        entry->m_wucScopedBatch = batch;
        auto callback = wrl::Callback<TrackedBatch::Handler>([transitions](IInspectable* sender, WUComp::ICompositionBatchCompletedEventArgs*)
        {
            WUCBrushManager::OnBrushTransitionCompleted(transitions, sender);
            return S_OK;
        });
        VERIFY_SUCCEEDED(batch->add_Completed(callback.Get(), &entry->m_wucCompletedEventToken));
        return batch;
    };

    g_activeBrushTransitionCount = 0;
    auto canceled = start(elements[0]);
    auto queuedCompletion = canceled->handler;
    auto unrelated = start(elements[1]);
    VERIFY_ARE_EQUAL(2, g_activeBrushTransitionCount);
    // An intervening null brush breaks the handoff chain and leaves a second entry for the same property.
    manager.SetUpBrushTransitionIfAllowedHelper(&runningBrush, nullptr, elements[0], ElementBrushProperty::Fill, {});
    manager.SetUpBrushTransitionIfAllowedHelper(nullptr, &pendingBrush, elements[0], ElementBrushProperty::Fill, {});
    manager.SetUpBrushTransitionIfAllowedHelper(nullptr, &pendingBrush, elements[0], ElementBrushProperty::Stroke, {});

    manager.CleanUpBrushTransition(elements[0], ElementBrushProperty::Fill);
    VERIFY_IS_FALSE(manager.HasActiveBrushTransition(&elements[0], ElementBrushProperty::Fill));
    VERIFY_IS_TRUE(manager.HasActiveBrushTransition(&elements[0], ElementBrushProperty::Stroke));
    VERIFY_ARE_EQUAL(1u, canceled->removals);
    VERIFY_ARE_EQUAL(1, g_activeBrushTransitionCount);
    VERIFY_SUCCEEDED(queuedCompletion->Invoke(canceled.Get(), nullptr));
    VERIFY_ARE_EQUAL(1, g_activeBrushTransitionCount);

    manager.SetUpBrushTransitionIfAllowedHelper(nullptr, &pendingBrush, elements[0], ElementBrushProperty::Fill, {});
    manager.CleanUpBrushTransitions(elements[0]);
    VERIFY_IS_FALSE(manager.HasActiveBrushTransitions(&elements[0]));
    VERIFY_IS_TRUE(manager.HasActiveBrushTransitions(&elements[1]));
    VERIFY_ARE_EQUAL(0u, unrelated->removals);
    VERIFY_ARE_EQUAL(1, g_activeBrushTransitionCount);
    auto completion = unrelated->handler;
    VERIFY_IS_NOT_NULL(completion.Get());
    VERIFY_SUCCEEDED(completion->Invoke(unrelated.Get(), nullptr));
    VERIFY_ARE_EQUAL(1u, unrelated->removals);
    VERIFY_IS_TRUE(manager.m_wucColorBrushTransitions->empty());
    VERIFY_ARE_EQUAL(0, g_activeBrushTransitionCount);

    // Releasing the DComp resources also ends a running transition. Its queued completion must not count it twice.
    auto released = start(elements[0]);
    queuedCompletion = released->handler;
    VERIFY_ARE_EQUAL(1, g_activeBrushTransitionCount);
    manager.ReleaseDCompResources();
    VERIFY_ARE_EQUAL(1u, released->removals);
    VERIFY_ARE_EQUAL(0, g_activeBrushTransitionCount);
    VERIFY_SUCCEEDED(queuedCompletion->Invoke(released.Get(), nullptr));
    VERIFY_ARE_EQUAL(0, g_activeBrushTransitionCount);
}

} } } } } }
