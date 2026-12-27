// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "XamlProfilerTracing.h"
#include <atomic>
#include <memory>
#include <microsoft.ui.composition.h>
#include <unordered_map>

// Keep the atomic's definition in one translation unit; PCHs can give std::atomic
// different alignment annotations that conflict during link-time code generation.
static std::atomic<bool> g_profilerEnabled{false};

namespace
{
    struct AnimationTarget
    {
        wchar_t name[257]{};
        wchar_t property[257]{};
        bool truncated = false;
    };

    struct StoryboardState : XamlAnimationTraceState
    {
        uint64_t lastObservation = 0;
        uint64_t lastActiveObservation = 0;
        uint64_t budgetRootId = 0;
        uint64_t budgetRootRun = 0;
        uint64_t budgetRun = 0;
        uint32_t lastState = UINT32_MAX;
        uint32_t lifecycleEvents = 0;
        std::unique_ptr<AnimationTarget> target;
        bool destroyedRecorded = false;
    };

    using StoryboardStates = std::unordered_map<const void*, StoryboardState>;
    wil::srwlock g_storyboardLock;
    std::atomic<bool> g_hasStoryboardStates{false};
    uint64_t g_nextStoryboardId = 0;
    uint64_t g_nextHandoffId = 0;
    std::atomic<uint64_t> g_nextAnimationServiceId{0};
    XamlAnimationEventBudget g_animationBudget;
    // No static destructor: storyboard teardown can occur during module shutdown.
    // The last tracked storyboard releases the table.
    StoryboardStates* g_storyboardStates = nullptr;

    // The caller holds g_storyboardLock exclusively and has checked enablement.
    StoryboardState& GetOrCreateStoryboardState(const void* storyboard)
    {
        if (g_storyboardStates == nullptr)
        {
            auto states = std::make_unique<StoryboardStates>();
            auto& state = (*states)[storyboard];
            state.id = ++g_nextStoryboardId;
            g_storyboardStates = states.release();
        }
        auto [entry, inserted] = g_storyboardStates->try_emplace(storyboard, StoryboardState{});
        if (inserted)
        {
            entry->second.id = ++g_nextStoryboardId;
        }
        g_hasStoryboardStates.store(true, std::memory_order_release);
        return entry->second;
    }

    StoryboardState* FindAnimationState(const void* animation, bool enroll)
    {
        if (animation == nullptr)
        {
            return nullptr;
        }
        if (enroll)
        {
            return &GetOrCreateStoryboardState(animation);
        }
        if (g_storyboardStates != nullptr)
        {
            const auto entry = g_storyboardStates->find(animation);
            if (entry != g_storyboardStates->end())
            {
                return &entry->second;
            }
        }
        return nullptr;
    }

    void UpdateAnimationContext(
        StoryboardState& state, const void* parent, const void* root, bool enroll)
    {
        const auto* parentState = FindAnimationState(parent, enroll);
        state.parentId = parentState == nullptr ? 0 : parentState->id;
        const auto* rootState = FindAnimationState(root, enroll);
        state.rootId = rootState == nullptr ? 0 : rootState->id;
        state.rootRun = rootState == nullptr ? 0 : rootState->run;
    }

    void RecordAnimationOmission(StoryboardState& state, uint32_t cost)
    {
        state.omittedEvents += (std::min)(cost, UINT32_MAX - state.omittedEvents);
    }

    PCWSTR AnimationOperationName(XamlAnimationOperation operation)
    {
        switch (operation)
        {
#define ANIMATION_WIDE_LITERAL(text) L##text
#define ANIMATION_OPERATION_NAME(value) case XamlAnimationOperation::value: return ANIMATION_WIDE_LITERAL(#value)
        ANIMATION_OPERATION_NAME(BeginRequested);
        ANIMATION_OPERATION_NAME(Begin);
        ANIMATION_OPERATION_NAME(BeginFailed);
        ANIMATION_OPERATION_NAME(PauseRequested);
        ANIMATION_OPERATION_NAME(ResumeRequested);
        ANIMATION_OPERATION_NAME(StopRequested);
        ANIMATION_OPERATION_NAME(SeekRequested);
        ANIMATION_OPERATION_NAME(Registered);
        ANIMATION_OPERATION_NAME(Unregistered);
        ANIMATION_OPERATION_NAME(Observed);
        ANIMATION_OPERATION_NAME(Destroyed);
        ANIMATION_OPERATION_NAME(WucCreated);
        ANIMATION_OPERATION_NAME(WucStarted);
        ANIMATION_OPERATION_NAME(WucPaused);
        ANIMATION_OPERATION_NAME(WucResumed);
        ANIMATION_OPERATION_NAME(WucSeek);
        ANIMATION_OPERATION_NAME(WucCompleted);
        ANIMATION_OPERATION_NAME(WucDetached);
        ANIMATION_OPERATION_NAME(WucResourcesReleased);
        ANIMATION_OPERATION_NAME(WucReplaced);
        ANIMATION_OPERATION_NAME(Completed);
        ANIMATION_OPERATION_NAME(Prepared);
        ANIMATION_OPERATION_NAME(StartRequested);
        ANIMATION_OPERATION_NAME(Canceled);
        ANIMATION_OPERATION_NAME(ResetRequested);
        ANIMATION_OPERATION_NAME(TimeoutCandidate);
        ANIMATION_OPERATION_NAME(PropertyStart);
        ANIMATION_OPERATION_NAME(ObservedActive);
        ANIMATION_OPERATION_NAME(CompletionTrackingDetached);
        ANIMATION_OPERATION_NAME(WucStopped);
        ANIMATION_OPERATION_NAME(Suspended);
        ANIMATION_OPERATION_NAME(ResumedFromSuspend);
#undef ANIMATION_OPERATION_NAME
#undef ANIMATION_WIDE_LITERAL
        }
        FAIL_FAST_ASSERT(false);
        return L"Unknown";
    }

    PCWSTR VisualTypeName(_In_ IUnknown* visual)
    {
        wrl::ComPtr<WUComp::ISpriteVisual> sprite;
        if (SUCCEEDED(visual->QueryInterface(IID_PPV_ARGS(&sprite))))
        {
            return L"SpriteVisual";
        }
        wrl::ComPtr<WUComp::ILayerVisual> layer;
        if (SUCCEEDED(visual->QueryInterface(IID_PPV_ARGS(&layer))))
        {
            return L"LayerVisual";
        }
        wrl::ComPtr<WUComp::IShapeVisual> shape;
        if (SUCCEEDED(visual->QueryInterface(IID_PPV_ARGS(&shape))))
        {
            return L"ShapeVisual";
        }
        wrl::ComPtr<WUComp::IRedirectVisual> redirect;
        if (SUCCEEDED(visual->QueryInterface(IID_PPV_ARGS(&redirect))))
        {
            return L"RedirectVisual";
        }
        // Check the derived visual interfaces before their container base.
        wrl::ComPtr<WUComp::IContainerVisual> container;
        if (SUCCEEDED(visual->QueryInterface(IID_PPV_ARGS(&container))))
        {
            return L"ContainerVisual";
        }
        return L"Visual";
    }

    // Normalize interface pointers to the IVisual identity used by visual-tree snapshots.
    uint64_t VisualId(_In_opt_ IUnknown* visual)
    {
        if (visual == nullptr)
        {
            return 0;
        }

        wrl::ComPtr<WUComp::IVisual> normalizedVisual;
        if (FAILED(visual->QueryInterface(IID_PPV_ARGS(&normalizedVisual))))
        {
            return 0;
        }
        return reinterpret_cast<uint64_t>(normalizedVisual.Get());
    }
}

void XamlProfilerTracing::SetProfilerEnabled(bool enabled) noexcept
{
    g_profilerEnabled.store(enabled, std::memory_order_relaxed);
}

bool XamlProfilerTracing::IsProfilerEnabled() noexcept
{
    return g_profilerEnabled.load(std::memory_order_relaxed);
}

void XamlProfilerTracing::BeginStoryboard(_In_ const void* storyboard)
{
    if (!IsProfilerEnabled() && !g_hasStoryboardStates.load(std::memory_order_acquire))
    {
        return;
    }

    auto lock = g_storyboardLock.lock_exclusive();
    StoryboardState* state = nullptr;
    if (IsProfilerEnabled())
    {
        state = &GetOrCreateStoryboardState(storyboard);
    }
    else if (g_storyboardStates != nullptr)
    {
        const auto entry = g_storyboardStates->find(storyboard);
        if (entry != g_storyboardStates->end())
        {
            state = &entry->second;
        }
    }
    if (state != nullptr)
    {
        // Keep tracked runs distinct across provider disable/re-enable without enrolling new objects.
        ++state->run;
        state->lastState = UINT32_MAX;
        state->lifecycleEvents = 0;
    }
}

bool XamlProfilerTracing::TryGetStoryboardState(
    _In_ const void* storyboard, uint32_t stateKey, bool observation, bool destroyed,
    _Out_ uint64_t& storyboardId, _Out_ uint64_t& runId)
{
    storyboardId = runId = 0;
    if (!IsProfilerEnabled())
    {
        return false;
    }

    auto lock = g_storyboardLock.lock_exclusive();
    if (!IsProfilerEnabled())
    {
        return false;
    }

    StoryboardState* state = nullptr;
    if (destroyed)
    {
        if (g_storyboardStates != nullptr)
        {
            const auto entry = g_storyboardStates->find(storyboard);
            if (entry != g_storyboardStates->end())
            {
                state = &entry->second;
            }
        }
        if (state == nullptr)
        {
            return false;
        }
    }
    else
    {
        state = &GetOrCreateStoryboardState(storyboard);
    }

    const auto now = GetTickCount64();
    if (observation && stateKey == state->lastState && now - state->lastObservation < 1000)
    {
        return false;
    }
    state->lastState = stateKey;
    state->lastObservation = now;
    storyboardId = state->id;
    runId = state->run;
    return true;
}

void XamlProfilerTracing::ForgetStoryboard(_In_ const void* storyboard)
{
    if (!g_hasStoryboardStates.load(std::memory_order_acquire))
    {
        return;
    }

    auto lock = g_storyboardLock.lock_exclusive();
    if (g_storyboardStates != nullptr)
    {
        g_storyboardStates->erase(storyboard);
        if (g_storyboardStates->empty())
        {
            delete g_storyboardStates;
            g_storyboardStates = nullptr;
            g_hasStoryboardStates.store(false, std::memory_order_release);
        }
    }
}

bool XamlProfilerTracing::HasAnimationState(const void *animation)
{
    if (!g_hasStoryboardStates.load(std::memory_order_acquire))
    {
        return false;
    }
    auto lock = g_storyboardLock.lock_exclusive();
    return FindAnimationState(animation, false) != nullptr;
}

PCWSTR XamlProfilerTracing::GetAnimationOperationName(XamlAnimationOperation operation)
{
    return AnimationOperationName(operation);
}

bool XamlProfilerTracing::TryGetAnimationTraceState(const void* animation, const void* parent, const void* root,
                                                    XamlAnimationOperation operation, XamlAnimationTraceState& snapshot, uint32_t eventCost)
{
    snapshot = {};
    FAIL_FAST_ASSERT(eventCost != 0 && eventCost <= XamlAnimationEventBudget::MaxEventsPerSecond);
    if (!IsProfilerEnabled())
    {
        return false;
    }
    auto lock = g_storyboardLock.lock_exclusive();
    if (!IsProfilerEnabled())
    {
        return false;
    }
    const bool destroying = operation == XamlAnimationOperation::Destroyed || operation == XamlAnimationOperation::WucStopped;
    auto* state = FindAnimationState(animation, !destroying);
    if (state == nullptr)
    {
        return false;
    }
    if (operation == XamlAnimationOperation::Destroyed && state->destroyedRecorded)
    {
        return false;
    }
    UpdateAnimationContext(*state, destroying ? nullptr : parent, destroying ? nullptr : root, !destroying);
    if (state->budgetRootId != state->rootId || state->budgetRootRun != state->rootRun || state->budgetRun != state->run)
    {
        state->budgetRootId = state->rootId;
        state->budgetRootRun = state->rootRun;
        state->budgetRun = state->run;
        state->lifecycleEvents = 0;
    }
    const auto now = GetTickCount64();
    const bool activeObservation = operation == XamlAnimationOperation::ObservedActive;
    if (activeObservation && state->lastActiveObservation != 0 && now - state->lastActiveObservation < 1000)
    {
        return false;
    }
    // After these a storyboard stops ticking, so no later observation would correct a dropped one: they are kept out of
    // the per-run limit, and they and teardown records can use the shared rate's reserve.
    const bool ending = operation == XamlAnimationOperation::StopRequested
        || operation == XamlAnimationOperation::PauseRequested
        || operation == XamlAnimationOperation::Unregistered
        || operation == XamlAnimationOperation::Completed
        || operation == XamlAnimationOperation::BeginFailed;
    const bool lifecycle = !destroying && !activeObservation && !ending && operation != XamlAnimationOperation::Observed;
    // eventCost is the physical records written (2 for a storyboard), so both limits count records, not operations.
    if ((lifecycle && eventCost > XamlAnimationEventBudget::MaxLifecycleEventsPerRun - state->lifecycleEvents) ||
        !g_animationBudget.TryAcquire(now / 1000, eventCost, ending || destroying))
    {
        RecordAnimationOmission(*state, eventCost);
        return false;
    }
    if (lifecycle)
    {
        state->lifecycleEvents += eventCost;
    }
    if (activeObservation)
    {
        state->lastActiveObservation = now;
    }
    if (operation == XamlAnimationOperation::Destroyed)
    {
        state->destroyedRecorded = true;
    }
    snapshot = *state;
    return true;
}

void XamlProfilerTracing::StartAnimationHandoff(const void* animation, const void* parent, const void* root)
{
    if (!IsProfilerEnabled() && !g_hasStoryboardStates.load(std::memory_order_acquire))
    {
        return;
    }
    auto lock = g_storyboardLock.lock_exclusive();
    const bool enroll = IsProfilerEnabled();
    auto* state = FindAnimationState(animation, enroll);
    if (state == nullptr)
    {
        return;
    }
    UpdateAnimationContext(*state, parent, root, enroll);
    state->handoffId = ++g_nextHandoffId;
    state->startedRootId = state->rootId;
    state->startedRootRun = state->rootRun;
    state->startedRun = state->run;
    state->handoffActive = true;
    state->startKnown = true;
}

void XamlProfilerTracing::ObserveAnimationHandoff(const void* animation)
{
    if (!IsProfilerEnabled())
    {
        return;
    }
    auto lock = g_storyboardLock.lock_exclusive();
    if (!IsProfilerEnabled())
    {
        return;
    }
    auto& state = GetOrCreateStoryboardState(animation);
    if (state.handoffId == 0)
    {
        state.handoffId = ++g_nextHandoffId;
    }
    state.handoffActive = true;
}

void XamlProfilerTracing::EndAnimationHandoff(const void* animation)
{
    if (!g_hasStoryboardStates.load(std::memory_order_acquire))
    {
        return;
    }
    auto lock = g_storyboardLock.lock_exclusive();
    if (auto* state = FindAnimationState(animation, false))
    {
        state->handoffActive = false;
    }
}

uint64_t XamlProfilerTracing::AllocateAnimationServiceId()
{
    return ++g_nextAnimationServiceId;
}

void XamlProfilerTracing::SetConnectedAnimationContext(const void* animation, uint64_t serviceId, const void* baseAnimation)
{
    if (!IsProfilerEnabled())
    {
        return;
    }
    auto lock = g_storyboardLock.lock_exclusive();
    if (!IsProfilerEnabled())
    {
        return;
    }
    auto& state = GetOrCreateStoryboardState(animation);
    state.serviceId = serviceId;
    if (const auto* base = FindAnimationState(baseAnimation, true))
    {
        state.baseId = base->id;
    }
}

bool XamlProfilerTracing::CopyAnimationLabel(const wchar_t* source, uint32_t length, wchar_t (&output)[257])
{
    FAIL_FAST_ASSERT(source != nullptr || length == 0);
    const bool truncated = length > 256;
    const auto limit = (std::min)(length, 256u);
    auto copied = limit;
    if (truncated && source[copied - 1] >= 0xD800 && source[copied - 1] <= 0xDBFF)
    {
        --copied;
    }
    if (copied != 0)
    {
        memcpy(output, source, copied * sizeof(wchar_t));
    }
    output[copied] = L'\0';
    return truncated;
}

void XamlProfilerTracing::CacheAnimationTarget(const void* animation, const wchar_t* name, uint32_t nameLength, const wchar_t* property,
                                               uint32_t propertyLength)
{
    // While disabled, an already-tracked lifetime's labels stay current (its later records and teardown report them), but
    // nothing new is enrolled.
    if (!IsProfilerEnabled() && !g_hasStoryboardStates.load(std::memory_order_acquire))
    {
        return;
    }
    wchar_t boundedName[257]{};
    wchar_t boundedProperty[257]{};
    const bool nameTruncated = CopyAnimationLabel(name, nameLength, boundedName);
    const bool propertyTruncated = CopyAnimationLabel(property, propertyLength, boundedProperty);
    auto lock = g_storyboardLock.lock_exclusive();
    auto* state = FindAnimationState(animation, IsProfilerEnabled());
    if (state == nullptr)
    {
        return;
    }
    if (state->target == nullptr)
    {
        state->target = std::make_unique<AnimationTarget>();
    }
    memcpy(state->target->name, boundedName, sizeof(boundedName));
    memcpy(state->target->property, boundedProperty, sizeof(boundedProperty));
    state->target->truncated = nameTruncated || propertyTruncated;
}

bool XamlProfilerTracing::GetAnimationTarget(const void* animation, wchar_t (&name)[257], wchar_t (&property)[257])
{
    name[0] = property[0] = L'\0';
    if (!g_hasStoryboardStates.load(std::memory_order_acquire))
    {
        return false;
    }
    auto lock = g_storyboardLock.lock_exclusive();
    const auto* state = FindAnimationState(animation, false);
    if (state == nullptr || state->target == nullptr)
    {
        return false;
    }
    memcpy(name, state->target->name, sizeof(name));
    memcpy(property, state->target->property, sizeof(property));
    return state->target->truncated;
}

void XamlProfilerTracing::AnimationActivity(const XamlAnimationTraceState& state, XamlAnimationOperation operation, int32_t result,
                                            uint64_t objectAddress, const wchar_t* name, const wchar_t* targetName,
                                            const wchar_t* propertyPath, const wchar_t* sourceUri, uint64_t sourceLocation, uint32_t type,
                                            uint32_t flags, const wchar_t* kind, uint64_t requestedDelay,
                                            const wchar_t* sourceName, const wchar_t* destinationName)
{
    TraceLoggingWrite(
        TraceLoggingType::Provider(), "AnimationActivity", TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE),
        TraceLoggingValue(state.id, "TimelineId"), TraceLoggingValue(state.parentId, "ParentTimelineId"),
        TraceLoggingValue(state.rootId, "RootTimelineId"), TraceLoggingValue(state.rootRun, "RunGeneration"),
        TraceLoggingValue(state.run, "TimelineRunGeneration"), TraceLoggingValue(state.handoffId, "HandoffId"),
        TraceLoggingValue(state.startedRootId, "StartedRootTimelineId"), TraceLoggingValue(state.startedRootRun, "StartedRunGeneration"),
        TraceLoggingValue(state.startedRun, "StartedTimelineRunGeneration"), TraceLoggingBool(state.handoffActive, "IsHandoffActive"),
        TraceLoggingBool(state.startKnown, "IsStartKnown"), TraceLoggingValue(state.serviceId, "ServiceId"),
        TraceLoggingValue(state.baseId, "BaseTimelineId"), TraceLoggingWideString(AnimationOperationName(operation), "Operation"),
        TraceLoggingValue(result, "Result"), TraceLoggingValue(state.omittedEvents, "OmittedEvents"),
        TraceLoggingValue(objectAddress, "ObjectAddress"), TraceLoggingWideString(name, "Name"),
        TraceLoggingWideString(targetName, "TargetName"), TraceLoggingWideString(propertyPath, "PropertyPath"),
        TraceLoggingWideString(sourceUri, "SourceUri"), TraceLoggingValue(sourceLocation, "SourceLocation"),
        TraceLoggingValue(type, "TimelineType"), TraceLoggingValue(flags, "Flags"), TraceLoggingWideString(kind, "AnimationKind"),
        TraceLoggingValue(requestedDelay, "RequestedDelay"), TraceLoggingWideString(sourceName, "SourceName"),
        TraceLoggingWideString(destinationName, "DestinationName"));
}

void XamlProfilerTracing::NotifyChildInserted(_In_opt_ IUnknown* parentVisual, _In_opt_ IUnknown* childVisual)
{
    if (!IsProfilerEnabled())
    {
        return;
    }

    const uint64_t parentVisualId = VisualId(parentVisual);
    const uint64_t childVisualId = VisualId(childVisual);
    if (parentVisualId == 0 || childVisualId == 0)
    {
        return;
    }

    WucVisualChildInserted(parentVisualId, childVisualId, VisualTypeName(childVisual));
}

void XamlProfilerTracing::NotifyChildRemoved(_In_opt_ IUnknown* parentVisual, _In_opt_ IUnknown* childVisual)
{
    if (!IsProfilerEnabled())
    {
        return;
    }

    const uint64_t parentVisualId = VisualId(parentVisual);
    const uint64_t childVisualId = VisualId(childVisual);
    if (parentVisualId == 0 || childVisualId == 0)
    {
        return;
    }

    WucVisualChildRemoved(parentVisualId, childVisualId);
}

void XamlProfilerTracing::NotifyChildrenCleared(_In_opt_ IUnknown* parentVisual)
{
    if (!IsProfilerEnabled())
    {
        return;
    }

    const uint64_t parentVisualId = VisualId(parentVisual);
    if (parentVisualId == 0)
    {
        return;
    }

    WucVisualChildrenCleared(parentVisualId);
}

void XamlProfilerTracing::NotifyRootSet(
    _In_opt_ IUnknown* visual,
    uint64_t targetId)
{
    if (!IsProfilerEnabled())
    {
        return;
    }

    const uint64_t visualId = VisualId(visual);
    if (visualId == 0)
    {
        return;
    }

    WucVisualRootSet(visualId, targetId, VisualTypeName(visual));
}

void XamlProfilerTracing::NotifyRootCleared(uint64_t targetId)
{
    if (IsProfilerEnabled())
    {
        WucVisualRootCleared(targetId);
    }
}
