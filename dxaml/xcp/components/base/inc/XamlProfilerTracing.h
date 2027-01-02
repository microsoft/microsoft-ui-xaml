// Copyright (c) Microsoft Corporation. All rights reserved. Licensed under the MIT License. See LICENSE in the project
// root for license information.

#pragma once

#include <TraceLoggingInterop.h>
#include <cstdint>
#include <evntrace.h>
#include <unknwn.h>

namespace XcpAllocation
{
    struct AllocationSnapshot
    {
        int64_t allocCount = -1; // Tracked allocation calls; -1 when unavailable.
        int64_t allocSize = -1; // Cumulative requested bytes, excluding reallocations; -1 when unavailable.
        int64_t allocatedMemory = -1; // Managed-runtime GC byte estimate, independent of profiling; -1 when unavailable.
        int64_t outstandingAllocCount = -1; // Tracked successful allocations minus non-null frees; -1 when unavailable.
        int64_t outstandingAllocSize = -1; // Net actual heap bytes, including realloc deltas; -1 when unavailable.
        bool memoryTrackingEnabled; // The independent managed-runtime GC allocation heuristic is enabled.
    };

    AllocationSnapshot GetAllocationSnapshot() noexcept;
}

class XamlProfilerLogging : public wil::TraceLoggingProvider
{
    #pragma warning (suppress : 6387)
    IMPLEMENT_TRACELOGGING_CLASS_WITH_MICROSOFT_TELEMETRY_AND_CALLBACK(
        XamlProfilerLogging, "Microsoft-Windows-XAML-Profiler",
        (0xb3f4d2db, 0x9f31, 0x4f20, 0xa0, 0x4a, 0xb9, 0xb1, 0x6d, 0x59, 0x61, 0xa1));

public:
    ~XamlProfilerLogging() override;
};

// Instrumentation is compiled in all configurations.
// Event emission is controlled by runtime ETW enablement.

#include "XamlTelemetry.h"

class CDependencyObject;

uint64_t XamlProfilerGetPeerHandle(_In_opt_ const CDependencyObject* obj) noexcept;

#ifdef ALLOCATION_TAG_TRACKING
#include "XamlMemoryMap.h"
#endif

enum class XamlAnimationOperation : uint32_t
{
    BeginRequested,
    Begin,
    BeginFailed,
    PauseRequested,
    ResumeRequested,
    StopRequested,
    SeekRequested,
    Registered,
    Unregistered,
    Observed,
    Destroyed,
    WucCreated,
    WucStarted,
    WucPaused,
    WucResumed,
    WucSeek,
    WucCompleted,
    WucDetached,
    WucResourcesReleased,
    WucReplaced,
    Completed,
    Prepared,
    StartRequested,
    Canceled,
    ResetRequested,
    TimeoutCandidate,
    PropertyStart,
    ObservedActive,
    CompletionTrackingDetached,
    WucStopped,
    Suspended,
    ResumedFromSuspend,
};

struct XamlAnimationTraceState
{
    uint64_t id = 0;
    uint64_t parentId = 0;
    uint64_t rootId = 0;
    uint64_t rootRun = 0;
    uint64_t run = 0;
    uint64_t handoffId = 0;
    uint64_t startedRootId = 0;
    uint64_t startedRootRun = 0;
    uint64_t startedRun = 0;
    uint64_t serviceId = 0;
    uint64_t baseId = 0;
    uint32_t omittedEvents = 0;
    bool handoffActive = false;
    bool startKnown = false;
};

// Used under the animation-state lock. A fixed window can burst at its boundary. The last ReservedTerminalEventsPerSecond
// records of each second are kept for terminal records, after which an object stops ticking and reports nothing that
// would correct a dropped one, so other records can't crowd them out.
class XamlAnimationEventBudget
{
public:
    static constexpr uint32_t MaxEventsPerSecond = 512;
    static constexpr uint32_t ReservedTerminalEventsPerSecond = 64;
    static constexpr uint32_t MaxLifecycleEventsPerRun = 64;

    bool TryAcquire(uint64_t second, uint32_t cost = 1, bool terminal = false) noexcept
    {
        if (second > m_second)
        {
            m_second = second;
            m_count = 0;
        }
        const uint32_t limit = terminal ? MaxEventsPerSecond : MaxEventsPerSecond - ReservedTerminalEventsPerSecond;
        if (m_count > limit || cost > limit - m_count)
        {
            return false;
        }
        m_count += cost;
        return true;
    }

private:
    uint64_t m_second = 0;
    uint32_t m_count = 0;
};

class XamlProfilerTracing final : public TelemetryBase
{
    #pragma warning (suppress : 6387)
    IMPLEMENT_TELEMETRY_CLASS(XamlProfilerTracing, XamlProfilerLogging);

public:

    // Shared cached ETW state; querying must not initialize the provider on allocation paths.
    static void SetProfilerEnabled(bool enabled) noexcept;
    static bool IsProfilerEnabled() noexcept;
    static void BeginStoryboard(_In_ const void* storyboard);
    static bool TryGetStoryboardState(
        _In_ const void* storyboard, uint32_t stateKey, bool observation, bool destroyed,
        _Out_ uint64_t& storyboardId, _Out_ uint64_t& runId);
    static void ForgetStoryboard(_In_ const void* storyboard);

    static bool HasAnimationState(_In_ const void* animation);
    static PCWSTR GetAnimationOperationName(XamlAnimationOperation operation);
    static bool TryGetAnimationTraceState(
        _In_ const void* animation, _In_opt_ const void* parent, _In_opt_ const void* root,
        XamlAnimationOperation operation, _Out_ XamlAnimationTraceState& state, uint32_t eventCost = 1);
    // Called at the successful native start, even while disabled for an already-tracked lifetime.
    static void StartAnimationHandoff(
        _In_ const void* animation, _In_opt_ const void* parent, _In_opt_ const void* root);
    static void ObserveAnimationHandoff(_In_ const void* animation);
    static void EndAnimationHandoff(_In_ const void* animation);
    static void SetConnectedAnimationContext(
        _In_ const void* animation, uint64_t serviceId, _In_opt_ const void* baseAnimation);
    static uint64_t AllocateAnimationServiceId();
    static void CacheAnimationTarget(
        _In_ const void* animation, _In_reads_opt_(nameLength) const wchar_t* name, uint32_t nameLength,
        _In_reads_opt_(propertyLength) const wchar_t* property, uint32_t propertyLength);
    static bool GetAnimationTarget(
        _In_ const void* animation, _Out_ wchar_t (&name)[257], _Out_ wchar_t (&property)[257]);
    static bool CopyAnimationLabel(
        _In_reads_opt_(length) const wchar_t* source, uint32_t length, _Out_ wchar_t (&output)[257]);
    static void AnimationActivity(
        const XamlAnimationTraceState& state, XamlAnimationOperation operation, int32_t result, uint64_t objectAddress,
        _In_z_ const wchar_t* name, _In_z_ const wchar_t* targetName, _In_z_ const wchar_t* propertyPath,
        _In_z_ const wchar_t* sourceUri, uint64_t sourceLocation, uint32_t type, uint32_t flags,
        _In_z_ const wchar_t* kind = L"Timeline", uint64_t requestedDelay = 0,
        _In_z_ const wchar_t* sourceName = L"", _In_z_ const wchar_t* destinationName = L"");

    // XAML bookkeeping only: neither an active clock nor an independent animation proves presentation.
    DEFINE_TRACELOGGING_EVENT_PARAM10(StoryboardActivity,
        uint64_t, StoryboardId,
        uint64_t, ObjectAddress,
        uint64_t, RunId,
        PCWSTR,   Operation,
        PCWSTR,   Name,
        PCWSTR,   State,
        bool,     IsPaused,
        bool,     HasIndependentAnimation,
        bool,     IsInTimeManager,
        uint32_t, ChildCount,
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE));

    static void NotifyChildInserted(_In_opt_ IUnknown* parentVisual, _In_opt_ IUnknown* childVisual);
    static void NotifyChildRemoved(_In_opt_ IUnknown* parentVisual, _In_opt_ IUnknown* childVisual);
    static void NotifyChildrenCleared(_In_opt_ IUnknown* parentVisual);
    static void NotifyRootSet(_In_opt_ IUnknown* visual, uint64_t targetId);
    static void NotifyRootCleared(uint64_t targetId);

    DEFINE_TRACELOGGING_EVENT_PARAM2(PeerAssociated,
        uint64_t, ElementId,
        uint64_t, PeerHandle,
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE));

    // Reports successful native surface creation before WinRT wrapping. Width/Height exclude
    // gutters; Format/AlphaMode are the actual creation arguments, not backing-texture attributes.
    DEFINE_TRACELOGGING_EVENT_PARAM10(DCompSurfaceInit,
        uint64_t, SurfaceId,
        uint64_t, NativeSurfaceId,
        uint32_t, Width,
        uint32_t, Height,
        uint32_t, Format,
        uint32_t, AlphaMode,
        bool,     IsVirtual,
        bool,     IncludesGutters,
        bool,     RequestAtlas,
        bool,     IsAlphaMask,
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE));

    // Reports a transient BeginDraw update texture. Atlased surfaces may share this resource;
    // its interface is not retained after the observation. OffsetX/OffsetY identify the
    // gutter-excluded content origin within the update texture.
    DEFINE_TRACELOGGING_EVENT_PARAM10(DCompSurfaceTextureObserved,
        uint64_t, SurfaceId,
        uint64_t, ResourceId,
        uint32_t, Width,
        uint32_t, Height,
        uint32_t, MipLevels,
        uint32_t, ArraySize,
        uint32_t, Format,
        uint32_t, SampleCount,
        int32_t,  OffsetX,
        int32_t,  OffsetY,
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE));

    DEFINE_TRACELOGGING_EVENT_PARAM3(GraphicsResourceCreated,
        uint32_t, ResourceKind,
        PCWSTR,   ResourceName,
        bool,     HasLifetime,
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE));

    DEFINE_TRACELOGGING_EVENT_PARAM3(GraphicsResourceDestroyed,
        uint32_t, ResourceKind,
        PCWSTR,   ResourceName,
        bool,     HasLifetime,
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE));

    DEFINE_TRACELOGGING_EVENT_PARAM5(ChildAdded,
        uint64_t, ParentId,
        uint64_t, ChildId,
        uint32_t, Index,
        bool,     IsTemplateChild,
        uint64_t, ChildPeerHandle,
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE));

    DEFINE_TRACELOGGING_EVENT_PARAM5(ChildInserted,
        uint64_t, ParentId,
        uint64_t, ChildId,
        uint32_t, Index,
        bool,     IsTemplateChild,
        uint64_t, ChildPeerHandle,
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE));

    DEFINE_TRACELOGGING_EVENT_PARAM2(ChildRemoved,
        uint64_t, ParentId,
        uint64_t, ChildId,
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE));

    DEFINE_TRACELOGGING_EVENT_PARAM5(ElementEnteredTree,
        uint64_t, ElementId,
        uint64_t, ParentId,
        bool,     IsLive,
        bool,     IsTemplateChild,
        uint64_t, PeerHandle,
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE));

    // Fired when a UIElement leaves the live tree.
    DEFINE_TRACELOGGING_EVENT_PARAM3(ElementLeftTree,
        uint64_t, ElementId,
        uint64_t, ParentId,
        bool, IsLive,
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE));

    DEFINE_TRACELOGGING_EVENT_PARAM4(ContentChanged,
        uint64_t, ParentId,
        uint64_t, OldContentId,
        uint64_t, NewContentId,
        uint64_t, NewContentPeerHandle,
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE));

    DEFINE_TRACELOGGING_EVENT_PARAM3(PopupOpened,
        uint64_t, PopupId,
        uint64_t, ChildId,
        uint64_t, ChildPeerHandle,
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE));

    DEFINE_TRACELOGGING_EVENT_PARAM2(PopupClosed,
        uint64_t, PopupId,
        uint64_t, ChildId,
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE));

    DEFINE_TRACELOGGING_EVENT_PARAM4(CompPeerLinked,
        uint64_t, UIElementId,
        uint64_t, CompNodeId,
        uint64_t, ParentCompNodeId,
        uint64_t, UIElementPeerHandle,
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE));

    // Fired when a UIElement's composition peer is unlinked.
    DEFINE_TRACELOGGING_EVENT_PARAM2(CompPeerUnlinked,
        uint64_t, UIElementId,
        uint64_t, CompNodeId,
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE));

    // Fired when a comp node child is inserted into a parent comp node.
    DEFINE_TRACELOGGING_EVENT_PARAM2(CompNodeChildInserted,
        uint64_t, ParentCompNodeId,
        uint64_t, ChildCompNodeId,
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE));

    // Fired when a comp node child is removed from a parent comp node.
    DEFINE_TRACELOGGING_EVENT_PARAM2(CompNodeChildRemoved,
        uint64_t, ParentCompNodeId,
        uint64_t, ChildCompNodeId,
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE));

    // Fired when a WUC visual is inserted as a child of another WUC visual.
    DEFINE_TRACELOGGING_EVENT_PARAM3(WucVisualChildInserted,
        uint64_t, ParentVisualId,
        uint64_t, ChildVisualId,
        PCWSTR,   VisualType,
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE));

    // Fired when a WUC visual is removed from its parent's children collection.
    DEFINE_TRACELOGGING_EVENT_PARAM2(WucVisualChildRemoved,
        uint64_t, ParentVisualId,
        uint64_t, ChildVisualId,
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE));

    DEFINE_TRACELOGGING_EVENT_PARAM1(WucVisualChildrenCleared,
        uint64_t, ParentVisualId,
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE));

    DEFINE_TRACELOGGING_EVENT_PARAM3(WucVisualRootSet,
        uint64_t, VisualId,
        uint64_t, TargetId,
        PCWSTR,   VisualType,
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE));

    // Fired when a composition target/island root is cleared (Root set to null).
    DEFINE_TRACELOGGING_EVENT_PARAM1(WucVisualRootCleared,
        uint64_t, TargetId,
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE));

    DEFINE_TRACELOGGING_EVENT_PARAM7(DCompSurfaceMemoryChanged,
        uint64_t, SurfaceId,
        bool,     IsAllocation,
        uint64_t, EstimatedSizeBytes,
        uint32_t, Width,
        uint32_t, Height,
        uint32_t, PixelStride,
        bool,     IsVirtual,
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE));

    // Role is 0 for brush, 1 for mask. UIElementId is the current core element;
    // unlinking clears both SurfaceId and UIElementId.
    DEFINE_TRACELOGGING_EVENT_PARAM4(VisualSurfaceChanged,
        uint64_t, VisualId,
        uint64_t, SurfaceId,
        uint32_t, Role,
        uint64_t, UIElementId,
        TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE));

};

inline void NTAPI XamlProfilerLogging::Callback(
    const GUID*, ULONG control, UCHAR,
#ifdef ALLOCATION_TAG_TRACKING
    ULONGLONG matchAnyKeyword,
#else
    ULONGLONG,
#endif
    ULONGLONG, EVENT_FILTER_DESCRIPTOR*, void*)
{
    if (control == EVENT_CONTROL_CODE_ENABLE_PROVIDER || control == EVENT_CONTROL_CODE_DISABLE_PROVIDER)
    {
        XamlProfilerTracing::SetProfilerEnabled(control == EVENT_CONTROL_CODE_ENABLE_PROVIDER);
    }
#ifdef ALLOCATION_TAG_TRACKING
    else if (control == EVENT_CONTROL_CODE_CAPTURE_STATE)
    {
        XamlMemoryMap::RequestRundown(matchAnyKeyword);
    }
#endif
}

inline XamlProfilerLogging::~XamlProfilerLogging()
{
    XamlProfilerTracing::SetProfilerEnabled(false);
}
