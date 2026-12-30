# Loading / Loaded / Unloaded event investigation

Assistant-maintained investigation, TODOs, and experiments. The concise handwritten note remains in
[loading-loaded-unloaded-events.md](loading-loaded-unloaded-events.md).

## Current implementation: XOC-gated existing events

The current revision supersedes the separate-event prototype described in the
historical research below. `ControlsUseLoaded2` now selects the semantics of the
existing `Loaded`, `Unloaded`, and `IsLoaded` APIs; it does not select which
events controls subscribe to. The handwritten note remains design context and
now also describes symmetric delivery-time subscriber selection.

With the XOC disabled, legacy Loaded scheduling, asynchronous Unloaded queued from Leave, and
the pending-Loaded-aware IsLoaded getter remain in place. With it enabled,
Enter/Leave enqueue the existing event IDs in the ordered post-layout,
pre-render lifecycle queue. IsLoaded reports current live-tree attachment.
Both pending attachment and departure notifications select subscribers at
delivery, including when there were no subscribers at the original transition.
Already-delivered notifications are not replayed. Sender lifetimes are retained
for delivery, including same-turn attachment and departure. This symmetric
contract supersedes the departure-recipient retention discussed in the historical
research below.

Normal ticks drain lifecycle events once after initial layout, then update layout once, matching
the legacy Loaded pattern. Events queued by that layout or later rendering, phased work, or
transition cleanup are dispatched on the next tick; there is no end-of-tick lifecycle drain.

Per-thread shutdown has an explicit exception: the dispatcher's existing final
drain, after live trees close but before peer/core disconnection, delivers only
pending Unloaded notifications. It discards pending Loaded notifications and
repeats for lifecycle or deferred-invoke work created by cleanup callbacks.
This exception is limited to shutdown; the later core-shutdown guards remain intact.

The legacy IsLoaded getter is asymmetric: it requires IsActive and no pending
Loaded event, but has no corresponding pending-Unloaded check. An element outside
the live tree already reports false while its asynchronous Unloaded is pending.
The new getter removes the Loaded-specific delay, not a symmetric notification-state model.
The legacy pending list also deduplicates elements and removes a whole batch before
invoking its handlers; that check is not a guarantee that Loaded callbacks have completed.

The template-part rationale is already described in the handwritten proposal's
[Timing - delayed synchronous](loading-loaded-unloaded-events.md#timing---delayed-synchronous)
section. A control's template parts can enter the tree before `OnApplyTemplate`
subscribes to their Loaded events. Those handlers may need the parts' own templates
and layout, not just the parts' existence or a previously delivered parent Loaded
event. `OnApplyTemplate` can run during measure, so running layout-dependent
initialization immediately is not generally equivalent to the later checkpoint.
Initialization that has all its prerequisites can still run immediately and be
idempotent; current IsLoaded alone does not prove layout readiness. The current
contract applies the same delivery-time subscriber selection to Unloaded for
consistent app state tracking, as reflected in the updated handwritten note.

The separate API declarations and generated metadata have been removed.
Controls use ordinary subscriptions and revokers. Duplicate lifecycle handlers
are folded into the original handlers, retaining XOC-conditional attachment,
host, cancellation, focus, and cleanup paths. The two event-selection adapter
headers are removed.

Apart from the explicitly requested ContentDialog checkpoint fix below, only the
new lifecycle-contract tests are adapted to the existing API. The six
separate test-readiness/fragility adjustments remain excluded. The unchanged
baseline stability result remains 80/80; it is not evidence that this revised
implementation passes. The full amd64chk product/test build passed in 20m50s.
The following focused VM results predate symmetric subscriber selection and the
rebase to baseline commit `76e3bc4a30d40f2751eb0d5280a5694b170269b9`; they do not
validate those changes:

| Scope | Result |
| --- | --- |
| New lifecycle contract, XOC enabled | 16/16 passed, including a repeat after rebuilding the native test infrastructure |
| Eight unchanged baseline-stability methods, XOC enabled | 5 passed, 3 failed |
| Three failing unchanged methods, XOC disabled | 3/3 passed |
| Four additional legacy lifecycle methods, XOC disabled | 3 passed; the popup add/remove ordering assertion also fails identically on the unchanged baseline |

The two unchanged x:Load methods, `ValidateCanRedeferInNonTemplate` and
`ValidateCanRedeferWhenRealizedElementIsRemoved`, assert immediate collection
inside the UI-thread operation. Queued notifications intentionally retain their
senders until delivery; the realization/re-deferral assertions before those
collection checks pass. These historical failures are now resolved: the weak-reference
assertions run after WaitForIdle, while child-count, re-realization, and removed-name
assertions remain synchronous. The three re-deferral iterations each wait and verify
release before the next iteration. Both methods passed on the comparison VM after
rebuilding the native framework tests; neither forced GC nor production lifetime
changes were needed. Applying the same test-only timing changes to the matching
baseline, rebuilding its framework tests, and running its VM also passed both methods.
The subsequent TableView readiness fix below resolves the last identified comparison failure.
The original `DoesAutomationNameUpdateWithInMarkupDialogs` attaches
the dialog to WindowContent and waits for idle before its open helper subscribes
to Loaded and waits for that handler's first invocation. Legacy Loaded can provide
this first delivery to a handler registered after the attachment's Loaded-delivery
checkpoint; the new contract does not. These are contract-sensitive expectations,
not evidence of random baseline fragility.

The markup test now subscribes to Loaded during creation, before assigning the
dialog to WindowContent, and waits for that actual notification and idle. It then
passes false for alsoWaitForLoaded to the opening helper for both opens: the dialog stays
attached while ShowAsync transplants its LayoutRoot into the popup. Other callers
still subscribe before ShowAsync and wait for Loaded afterward. No IsLoaded check
is used to infer that a pending notification has completed. The Opened and final
idle waits remain separate.

The native test infrastructure now accepts the runtime parameter
`/p:XamlOptionalChanges=ControlsUseLoaded2:false` when per-test XOC metadata is
absent. It was rebuilt and redeployed for the valid off-mode run. Two earlier
attempts did not disable the XOC: one had a malformed braced argument, and the
other reached a harness that read only TestData, not RuntimeParameters. Neither
attempt is evidence about the disabled path. Raw logs and exact selections are
saved in the session artifacts. Historical adjusted-test results below do not
validate this revision.

Using the same pre-migration base and the same control-layer paths
(`controls/dev`, `dxaml/xcp/dxaml/lib`, and `dxaml/phone/lib`), the previous
migration changed 120 files with 2,134 added lines; this revision changes 63
files with 723 added lines. This path scope includes shared/generated library
files; it is not the whole-feature diff.

## Matching-baseline validation after symmetric subscriber selection

The baseline checkout and the comparison feature's parent now use the same
upstream commit, `76e3bc4a30d40f2751eb0d5280a5694b170269b9`. The comparison
feature commit rebased to `7b2dfdc6d97b3c057f277986f914f70a0944fbd2`; symmetric
subscriber selection and the consolidated tests are subsequent working-tree
changes. The baseline full amd64chk build passed in 27m42s and the comparison
full amd64chk build passed in 20m14s. Neither the rebase nor these pending changes
has been pushed by the assistant.

| Scope | Updated baseline VM | Updated comparison VM, XOC enabled |
| --- | --- | --- |
| Native lifecycle contract suite | Not run | 15/15 passed |
| Consolidated late-subscription test after adding late-unsubscription assertions | Not run | 1/1 passed after rebuilding and redeploying the native framework test DLL |
| `InfoBarShutdownTests.VerifyClosingInUnloadedDuringXamlShutdownDoesNotCrash` | Passed | Failed |
| `TableViewVirtualizationTests.VerifyStartBringItemIntoViewBeforeLoaded` | Passed | Failed |

`VerifyDeferredLoadedUnloadedSubscriptionsAfterTransition` combines late Loaded
and Unloaded subscriptions, including an element without subscribers at the
transition, and two attachment/departure cycles. It also verifies that removing
an existing handler after the transition but before delivery prevents its call.
The two API failures match pipeline build `169459318`. The three native
compatibility failures described above were not rerun on these updated builds;
their results remain historical evidence. The updated baseline provides legacy
behavior; the comparison was not run with the XOC disabled.

### InfoBar shutdown: preserving cleanup before core teardown

The test opens an InfoBar on a second STA UI thread and shuts down that thread's
DispatcherQueue while its Window remains open. The Unloaded handler closes the
InfoBar, queues an automation notification, and queues a marker that verifies
execution after XAML has shut down. Its original purpose is to prevent a queued
notification from accessing a disconnected automation peer, not merely to check
Unloaded counts.

The initial comparison failed the precondition that the InfoBar closed in Unloaded; the
thread terminates without an observed access violation. Legacy Unloaded is
asynchronous, queued from Leave through the ordinary deferred-invoke path, and
can be processed while the thread's shutdown still drains queued work. The new
shared lifecycle path instead requires a layout/render checkpoint:
`QueueLifecycleEvent` refuses new work during core shutdown,
`RaiseLifecycleEvents` discards pending work during shutdown, and
`CEventManager::Disable` and `ClearRequests` clear the queue. The UI thread need
not have stopped for this event to be suppressed.

Suppressing all queued lifecycle events at shutdown lost legitimate per-thread
cleanup while the process could continue running. Existing XAML shutdown
documentation explicitly requires remaining asynchronous Unloaded events to be
drained before per-thread teardown. The fix extends `CXcpDispatcher::Drain` at
that existing safe point: call `RaiseLifecycleEvents(unloadedOnly: true)` and
continue draining lifecycle and deferred-invoke work until neither produces
work. Loaded entries are discarded, not initialized during shutdown. The ordinary
drain path still delivers both lifecycle kinds at the layout/render checkpoint.

The original InfoBar regression test and its preconditions are unchanged. A new
isolated test, `VerifyPendingLoadedIsSkippedButUnloadedRunsDuringXamlShutdown`,
now lives in the native `WindowsXamlManagerShutdownIntegrationTests` fixture,
not the InfoBar managed tests, because it has no InfoBar dependency. It
explicitly enables ControlsUseLoaded2 before XAML initialization: Win32Explicit
does not apply the managed host's default optional-change setup. The relocated
native case passed on the VM after its foundation test project was rebuilt. It
attaches a child from FrameworkShutdownStarting, with its handler registered
before XAML initialization so XAML's shutdown callback closes the tree next. It verifies
that its pending Loaded handler never runs, Unloaded cleanup runs exactly once
after detachment, and the application's primary UI thread remains alive.

### TableView: additional idle/layout passes do not finish the scroll

The test requests row 300 of a 500-row TableView before assigning it to the
Window, disables animation, waits for idle once, and requires the realized row
to be fully inside the body viewport. On the comparison build the row is
realized but lies just below that viewport. Temporary test-only diagnostics
recorded identical values after the original idle, another idle, and an explicit
`UpdateLayout` followed by idle: IsLoaded true, vertical offset 9234, viewport
height 366, row top 366, and row height 32. Those extra passes did not resolve
the original failure. The instrumentation was removed and the original managed
test assembly rebuilt; no TableView product or test change is retained.

The pending-bring-into-view implementation posts attempts and retries through
LayoutUpdated, tests IsLoaded, and uses bounded waits/corrective passes. The new
IsLoaded becomes true on attachment rather than after legacy Loaded delivery,
so the readiness gate changes. The diagnostics establish a persistent missed
scroll correction rather than a failure cured by one additional idle/layout
pass; they do not identify which pending attempt consumed or lost the correction.

### Latest clean-build validation

After removing verified generated outputs and rebuilding the comparison from
scratch, the full amd64chk build passed in 41m18s. The managed test app initialized
successfully, unlike the earlier MaterialHelper class-factory startup failures.
The clean baseline full amd64chk build passed in 43m43s, and both the original
InfoBar shutdown regression and unchanged TableView test passed on its VM.

| Scope | Clean comparison result |
| --- | --- |
| Native lifecycle contract suite | 15/15 passed |
| Original InfoBar shutdown regression | Passed, including its unchanged cleanup preconditions |
| New pending-Loaded shutdown case, before the checkpoint correction | Failed: expected zero Loaded callbacks, observed one; the later Unloaded assertions were not reached |
| Both InfoBar shutdown cases, after the framework-checkpoint correction and targeted rebuild | 2/2 passed, including zero Loaded, one Unloaded, detachment before cleanup, and the primary UI thread remaining alive |
| Unchanged TableView bring-into-view test | Failed: row 300 remained below the viewport, with top 366 |
| ContentDialog automation suite, after the creation-time Loaded checkpoint fix and targeted rebuild | 5/5 passed, including both opens of the markup dialog |
| Two x:Load lifetime cases, after moving weak-reference checks past idle and rebuilding framework tests | 2/2 passed; all checked objects were released after pending lifecycle work drained |

The new shutdown test initially attached its child before calling ShutdownQueue.
That does not guarantee Loaded remains pending until XAML's final drain: XAML
closes at FrameworkShutdownStarting, after earlier orderly-shutdown work. The
test now attaches at that framework checkpoint rather than changing the
production drain or weakening its assertions. The corrected case and original
InfoBar regression both passed after the targeted managed rebuild and regenerated
full-copy payload. Both clean builds and their VM runs are now complete; TableView
remains a comparison-only failure.

### TableView scroller-readiness fix

TryBringPendingItemIntoView now leaves the request pending until m_bodyScroller
has been resolved by the rows repeater's Loaded handler. Attachment-based IsLoaded
alone does not establish that dependency. The generic no-scroller viewport fallback
used by focus remains unchanged, as do all scrolling assertions.

The identical guard was applied to both the comparison and matching baseline.
Both native Tabular projects built successfully, and nine targeted scrolling tests
passed on each VM, including VerifyStartBringItemIntoViewBeforeLoaded, alignment,
frozen-column offsets, grouped indices, cancellation, and anchor release.

Initial targeted runs still used an old Tabular DLL in the managed test-app staging
directory despite a freshly linked Product DLL. Rebuilding the managed app did not
refresh that copy. Validation therefore staged the built Product DLL into the app's
generated output before regenerating/deploying the payload, and verified the deployed
DLL hash against Product on both VMs. The earlier unsuccessful guard/viewport runs
are not evidence against the guard; the speculative viewport-height change was removed.

## Already covered by the handwritten proposal

Comparison as of 2026-11-25. The handwritten proposal owns the contract described below; this file
retains supporting source evidence and tracks implementation work. "Covered" means documented,
not implemented or validated. Legacy Loaded/Unloaded behavior remains separate from the new pair.

| Topic already described | Handwritten section | Supporting material in this investigation |
| --- | --- | --- |
| Existing Loading, Loaded, Unloaded scheduling and IsLoaded's pending-Loaded dependency | [Existing events](loading-loaded-unloaded-events.md#loading--loaded--unloaded-events) | [Loading consumers](#loading-consumers), [legacy compatibility analysis](#compatibility-consequences) |
| Add Loaded2/Unloaded2 rather than changing the legacy pair | [Loaded2 / Unloaded2](loading-loaded-unloaded-events.md#loaded2--unloaded2) | [Primary-feature TODOs](#primary-feature-todos) |
| Delay direct handler execution until the post-layout, pre-render tick checkpoint; avoid Enter/Leave and Popup.Close reentrancy | [Timing](loading-loaded-unloaded-events.md#timing---delayed-synchronous) | [Inline versus tick call-order evidence](#compatibility-of-inline-versus-tick-delivery) |
| Post-layout timing makes template/layout output potentially available, not guaranteed for collapsed elements | [Timing](loading-loaded-unloaded-events.md#timing---delayed-synchronous) | [Confirmed AutoSuggestBox counterexample](#autosuggestbox-confirmed-false-positive-readiness), [layout-output audit](#layout-output-consumers-initial-calculations-and-change-coverage) |
| Preserve pending Loaded2 across Leave and deliver historical attachment/departure occurrences in order, even while currently detached | [Differences](loading-loaded-unloaded-events.md#differences-with-loaded--unloaded) | [Concern 4 and recipient-retention details](#delayed-sync-reassessment-2026-11-24) |
| Defer historical parent/root context and generation counters; current properties do not identify historical context or whether notifications have caught up | [Potential future expansion](loading-loaded-unloaded-events.md#potential-future-expansion) | No generation ID required on current evidence. An event-side ID alone cannot check freshness; an element-side current value would also be needed. |

These are no longer unanswered design questions in this investigation. The detailed audit below
includes earlier alternatives and legacy-handler assumptions; those do not override the handwritten
proposal's choice of a new, ordered, delayed pair.

## Not yet covered by the handwritten proposal

These are additional findings, implementation requirements, or optional follow-ups, not edits requested
for the handwritten note.

| Topic not yet described | Current finding or direction | Detail / tracking |
| --- | --- | --- |
| Unified lifecycle drain and relayout (concern 5) | Use one ordered Loaded2/Unloaded2 queue. Append handler-generated occurrences and drain both kinds; process layout-generated occurrences before rendering too. | [Primary-feature TODOs](#primary-feature-todos) |
| Retain recipients, not just queue entries (implementation part of concern 4) | Leave disables registrations. Keeping a pending occurrence alone does not bypass today's active-handler filter; retain eligible recipients for the new path. Pairing is per occurrence, not a requirement that every subscriber listen to both events. | [Delayed-sync reassessment](#delayed-sync-reassessment-2026-11-24) |
| Request a frame for pending events | Removal can happen in input/async work outside a tick; delivery must request a tick rather than depend on unrelated rendering. | [Primary-feature TODOs](#primary-feature-todos) |
| Preserve actual Leave's transition/keep-alive gates | Popup.Close can return while its child remains in unloading storage. Actual Leave waits for retention reasons to finish; moving notification delivery must not bypass that gate. | [Transition versus queue timing](#compatibility-of-inline-versus-tick-delivery) |
| IsLoaded usability inside Loaded2 | IsLoaded depends on legacy Loaded delivery. Ensure suitable legacy-before-new ordering, or revise the property with compatibility assessment; include handler-driven mutations. XamlRoot alone is not proof of live attachment. | [Primary-feature TODOs](#primary-feature-todos) |
| Current root association can survive detachment | Live-tree Leave deactivates the element without clearing its cached weak visual-tree association. Use a reliable current-attachment check alongside XamlRoot for presentation work. | Getter path: UIElement_Partial.cpp:3229 -> XamlRoot_Partial.cpp:219 -> VisualTree.cpp:1397; tree storage/deactivation: depends.cpp:818,1256,4073 |
| Control migration and rapid-reentry policy (concerns 1-3) | Ordered notifications do not rewind tree mutations or layout/property work. ItemsRepeater needs reset/reconnection adaptation; ScrollPresenter needs viewport/cancellation policy; ColorSpectrum needs generation/cancellation policy. | [Reassessment](#delayed-sync-reassessment-2026-11-24), [control checklist](#control-adaptation-checklist) |
| Close-completion consumers | ContentDialog, flyout handoff, and ApplicationBarService need eligible completion notifications even when listeners were attached only for closing. Their obligations are operation-driven, not necessarily setup performed in Loaded. | [Closure work](#two-distinct-kinds-of-closure-work), [call-order traces](#compatibility-of-inline-versus-tick-delivery) |
| Separate dependency-complete initialization | IsInitialized/InitializedChanged remains a candidate mechanism; Loaded2 does not guarantee template/dependency readiness. Hard descendant dependencies, retemplating, external retry notifications, and API reporting rules need separate design. | [Initialization proposal](#proposed-initialization-api-scope-dependencies-and-naming), [ASB reproduction](#autosuggestbox-confirmed-false-positive-readiness) |
| Loading / x:Bind timing | Generated Loading handlers initialize bindings. Moving initialization to live entry can sample app data earlier, especially for OneTime bindings; first measure is normally deferred but can be forced explicitly. | [Loading consumers](#loading-consumers) |
| Optional inline timing and flyout staging work | Inline Enter/Leave callbacks and late popup child Enter/Leave remain experiments, not the primary contract. Stage-before-Hide is an independent latest-request-wins improvement, not required for delayed Unloaded2. | [Six experiments](#experiment-backlog) |
| Detailed consumer evidence | Loaded/Unloaded responsibility buckets, subscriber inventory, layout/VSM invalidation paths, and source-backed failure traces are supporting research rather than additional API promises. | [Audit](#control-subscriber-and-compatibility-audit-2026-11-19), [Unloaded buckets](#unloaded-scenario-breakdown-2026-11-23), [source references](#source-references) |

The [implementation backlog](#primary-feature-todos) separates contract work already described by the
handwritten proposal from additional work it has not described. All six primary-feature TODOs and six
experiments below are historical research tracking. This branch now contains the framework's
separate-event implementation. That implementation and the historical
[Gated control migration](#gated-control-migration) are superseded by
[the current XOC-gated existing-event implementation](#current-implementation-xoc-gated-existing-events).

## Control functional regression baseline (2026-12-22)

Establish one implementation-independent suite against the existing control implementations first. Do not enable
`ControlsUseLoaded2` in these tests and do not add an off/on test matrix. After the baseline passes, migrate the
controls behind that `XamlOptionalChange` key, enable it for the migration run before XAML initialization, and run
the same tests unchanged. Assert public control behavior, not which lifecycle event an internal handler uses.
The framework's direct Loaded2/Unloaded2 contract tests remain separate.

### New functional tests

All new methods use the `LifecycleRegression_` prefix so they can be selected together on the test VM.

| Suite / source | New test | Observable behavior protected |
| --- | --- | --- |
| [FlyoutIntegrationTests](../../dxaml/test/native/external/controls/flyout/FlyoutIntegrationTests.cpp) | `LifecycleRegression_HideBeforeOpenedAndReopen` | For both Flyout and MenuFlyout, ShowAt followed by Hide in one UI turn closes exactly once without a phantom Opened or focus theft. The same instance can subsequently open and close normally, leaving no open popup. |
| [FlyoutIntegrationTests](../../dxaml/test/native/external/controls/flyout/FlyoutIntegrationTests.cpp) | `LifecycleRegression_StagedFlyoutHandoff` | With animations disabled and enabled, replacing an open flyout raises the old Closed before the new Opened, leaves exactly the replacement presenter open, and permits reuse of the original flyout without duplicate close notifications. |
| [PopupIntegrationTests](../../dxaml/test/native/external/controls/primitives/popup/PopupIntegrationTests.cpp) | `LifecycleRegression_ReplaceChildBeforeFirstRender` | Replacing the child in the same UI turn as opening detaches the old child and positions/sizes the current child against its placement target. Changing the old child and closing/reopening must not corrupt placement or popup bookkeeping. |
| [ContentDialogIntegrationTests](../../dxaml/test/native/external/controls/contentdialog/ContentDialogIntegrationTests.cpp) | `LifecycleRegression_ReopenFromAsyncCompletion` | Closing clears the popup child before ShowAsync completion, raises Closed once, and permits showing the same dialog from the completion callback. The second operation also completes once and leaves no popup behind. |
| [ContentDialogIntegrationTests](../../dxaml/test/native/external/controls/contentdialog/ContentDialogIntegrationTests.cpp) | `LifecycleRegression_CancelBeforeOpenedAndShowAnotherDialog` | Canceling the first ShowAsync before Opened completes with Canceled exactly once. A second dialog can show immediately, close once, and complete its operation without leaving a popup. |
| [CommandBarFlyoutTests](../../controls/dev/CommandBarFlyout/APITests/CommandBarFlyoutTests.cs) | `LifecycleRegression_HideBeforeOpenedAndReopen` | Dismissing before the first Opened does not steal focus or strand popup state. Reopening realizes commands and a subsequent close completes once. |
| [RepeaterTests](../../controls/dev/Repeater/APITests/RepeaterTests.cs) | `LifecycleRegression_ReparentBetweenScrollers` | Same-host re-entry and moves between two ScrollViewers preserve scrolling, element/index mapping, realization of the new viewport, and collection updates to a visible item. |
| [AnimatedVisualPlayerTests](../../controls/dev/AnimatedVisualPlayer/APITests/AnimatedVisualPlayerTests.cs) | `LifecycleRegression_RestorePlaybackAfterReentry` | Both same-turn detach/re-entry and a settled unload followed by re-entry restore valid content and permit PlayAsync to finish after the source is replaced while detached. |
| [ComboBoxIntegrationTests](../../dxaml/test/native/external/controls/combobox/ComboBoxIntegrationTests.cpp) | `LifecycleRegression_ReopenAndSelectAfterUnloading` | Removing an open ComboBox closes its dropdown once. Reattaching preserves selection, reopening realizes items, and clicking a different item commits selection and closes without leaving a popup. |
| [AutoSuggestBoxIntegrationTests](../../dxaml/test/native/external/controls/autosuggestbox/AutoSuggestBoxIntegrationTests.cpp) | `LifecycleRegression_QueryOnceAfterRepeatedReparenting` | Same-host re-entry and moves between two hosts keep the query button working: each click submits exactly one event with the current query text, without losing text. |
| [ScrollPresenterTests](../../controls/dev/ScrollPresenter/APITests/ScrollPresenterViewChangeTests.cs) | `LifecycleRegression_ScrollAfterReparentingWithPendingViewChange` | A pending scroll completes exactly once across same-turn reparenting. The new viewport/content dimensions take effect and a subsequent scroll completes at its requested offsets. The old request may complete or be interrupted, but cannot remain stranded or complete twice. |
| [TableViewTests](../../controls/dev/TableView/APITests/TableViewTests.cs) | `LifecycleRegression_RowsAndSelectionAfterSameTurnReentry` | Repeated same-turn same-host/cross-host moves preserve source identity and selection, render replacements made while detached, and continue realizing collection additions and accepting selection changes after re-entry. |
| [ButtonIntegrationTests](../../dxaml/test/native/external/controls/button/ButtonIntegrationTests.cpp) | `LifecycleRegression_StateAndInvocationAfterReentry` | Disabled visuals recover after same-turn and settled re-entry; enabling, focusing, and pressing Space invokes exactly once. |
| [CommandBarIntegrationTests](../../dxaml/test/native/external/controls/commandbar/CommandBarIntegrationTests.cpp) | `LifecycleRegression_OverflowCommandAfterReentry` | Both re-entry timings preserve usable overflow; a real secondary-command click invokes once, closes overflow, and restores compact mode. |
| [SplitViewIntegrationTests](../../dxaml/test/native/external/controls/splitview/SplitViewIntegrationTests.cpp) | `LifecycleRegression_LightDismissAfterReentry` | An outside click light-dismisses an open Overlay pane exactly once after either re-entry timing. |
| [MoCoIntegrationTests](../../dxaml/test/native/external/controls/moco/MoCoIntegrationTests.cpp) | `LifecycleRegression_DeferredScrollAfterReentry` | Both ListView and GridView honor ScrollIntoView issued while detached, realize the target inside the viewport, preserve selection/focus, and scroll back after same-turn and settled re-entry. |
| [ListBoxIntegrationTests](../../dxaml/test/native/external/controls/listbox/ListBoxIntegrationTests.cpp) | `LifecycleRegression_SelectionAndStateAfterReentry` | Selected containers and disabled item visuals survive both re-entry timings; reenabling and keyboard navigation select the next item exactly once. |
| [AnimatedIconTests](../../controls/dev/AnimatedIcon/APITests/AnimatedIconTests.cs) | `LifecycleRegression_FallbackRemainsCurrentAfterReentry` | Replacing fallback glyph/type while detached produces the current fallback after immediate and settled re-entry. |
| [AutoSuggestBoxTests](../../controls/dev/AutoSuggestBox/APITests/AutoSuggestBoxTests.cs) | `LifecycleRegression_SuggestionCornersUpdateAfterReentry` | Opening and closing suggestions after both re-entry timings updates the text-box corners and restores them on close. |
| [BreadcrumbTests](../../controls/dev/Breadcrumb/APITests/BreadcrumbTests.cs) | `LifecycleRegression_ReplacementItemsRemainInvokableAfterReentry` | Replacing ItemsSource while detached realizes the current items; invoking an inline breadcrumb reports the current item and index. |
| [ColorPickerTests](../../controls/dev/ColorPicker/APITests/ColorPickerTests.cs) | `LifecycleRegression_CheckerboardsResizeAfterPendingRemoval` | Re-entry after potentially pending generation produces preview and alpha checkerboard bitmaps with the newly requested dimensions. |
| [ColorPickerTests](../../controls/dev/ColorPicker/APITests/ColorPickerTests.cs) | `LifecycleRegression_SpectrumUpdatesAfterPendingRemoval` | Re-entry and replacement spectrum ranges/dimensions produce current rendered pixels rather than stale or permanently canceled image work. |
| [CommandBarFlyoutTests](../../controls/dev/CommandBarFlyout/APITests/CommandBarFlyoutTests.cs) | `LifecycleRegression_ReplacementCommandReceivesFocusAndInvokesAfterReopen` | Reopening after replacing commands focuses the new first command and permits a real command invocation. |
| [ItemsViewTests](../../controls/dev/ItemsView/APITests/ItemsViewTests.cs) | `LifecycleRegression_ReplacementScrollControllerWorksAfterReentry` | Controllers provided before load or replaced while detached receive scrollable ranges; selection, scrollbar visibility, and bring-into-view remain functional. |
| [NavigationViewTests](../../controls/dev/NavigationView/NavigationView_ApiTests/NavigationViewTests.cs) | `LifecycleRegression_PaneAndSelectionAfterRootReentry` | Whole-control same-turn and settled re-entry preserve the selected container and restore actual compact pane-toggle geometry. |
| [NumberBoxTests](../../controls/dev/NumberBox/APITests/NumberBoxTests.cs) | `LifecycleRegression_SpinPlacementAfterReentry` | The templated input uses the current spin-placement visual state after both re-entry timings. |
| [ParallaxViewTests](../../controls/dev/ParallaxView/APITests/ParallaxViewTests.cs) | `LifecycleRegression_ParallaxAfterSourceAndTargetReentry` | A source supplied before load still drives actual parallax translations after immediate and settled re-entry. |
| [ProgressRingTests](../../controls/dev/ProgressRing/APITests/ProgressRingTests.cs) | `LifecycleRegression_ActiveAnimationRestartsAfterReentry` | An active ring's animation player resumes playback after both re-entry timings and source replacement while detached. |
| [RadioButtonsTests](../../controls/dev/RadioButtons/APITests/RadioButtonsTests.cs) | `LifecycleRegression_SelectionAfterReentryAndSourceReplacement` | Source replacement clears selection and realizes current unchecked content; explicitly selecting after realization agrees with every checked state and survives settled re-entry. Pre-realization selection replay is a separately recorded baseline inconsistency below. |
| [ScrollViewTests](../../controls/dev/ScrollView/APITests/ScrollViewTests.cs) | `LifecycleRegression_BringIntoViewAfterReentry` | BringIntoView produces real scrolling to the first and last items after same-turn and settled re-entry. |
| [SelectorBarTests](../../controls/dev/SelectorBar/APITests/SelectorBarTests.cs) | `LifecycleRegression_SelectionAfterReentry` | Outer and inner selection agree through re-entry, detached selected-item replacement, and subsequent clearing. |
| [SystemBackdropElementTests](../../controls/dev/SystemBackdropElement/APITests/SystemBackdropElementTests.cs) | `LifecycleRegression_BackdropVisualRestoredAfterReentry` | Placement visual size and clip bounds/radii recover after both re-entry timings and replacement of Acrylic with Mica while detached. This does not claim pixel validation of the material effect. |
| [TabViewLifecycleTests](../../controls/dev/TabView/APITests/TabViewTests.cs) | `LifecycleRegression_SelectedContentAfterReentry` | An active sibling of the ignored legacy API class verifies the current selected-content presenter and nonzero layout after both re-entry timings. |
| [TwoPaneViewTests](../../controls/dev/TwoPaneView/APITests/TwoPaneViewTests.cs) | `LifecycleRegression_PaneLayoutAfterReentry` | Actual wide-pane dimensions and reversed positions match the current pane configuration after immediate and settled re-entry. |

### Validation results

The current-branch full amd64chk build succeeded with `.\initrun.ps1 .\build.cmd /q` (5 minutes 44 seconds
for the complete expanded test batch). Subsequent fixture corrections were rebuilt successfully with the native
controls project (39 seconds) and managed MUXControlsTestApp project (1 minute 41 seconds). Builds reported
non-failing packaging/projection warnings; these are successful builds, not a warning-free-build claim.

Earlier batches passed 8/8, 12/12 and 16/16. The first complete expanded run passed 31/34 and exposed three
managed fixture issues: suggestion-corner verification needed to await the actual popup Closed event rather
than idle alone; SelectorBar replacement needed to respect removal clearing selection; RadioButtons selection
before replacement-container realization exposed the separately documented baseline inconsistency. The
native ListBox fixture was also corrected before that run to own an explicit parent, inspect the item's
Disabled state (ListBox itself has no such template state), and settle focus before keyboard input. The first
batch's flyout C++/CX identity assertion uses `Equals`, matching existing focus tests, without weakening focus
verification.

The final fresh-payload run on `ge-directwinpd-261220-Desktop`, using WPF hosting and a one-minute per-test
timeout, and the separately verified existing ResizeGripper regression produced:

| Selection | Total | Passed | Failed / blocked / not run / skipped |
| --- | --- | --- | --- |
| `*LifecycleRegression*` (all 34 new methods; final combined run) | 34 | 34 | 0 / 0 / 0 / 0 |
| `*VerifyReparentingGripperMidDragKeepsDrag*` (earlier separate run; existing regression unchanged) | 1 | 1 | 0 / 0 / 0 / 0 |

Reproduce the combined new-test run from a PowerShell 7 (`pwsh`) prompt in the enlistment:

```powershell
.\initrun.ps1 .\build.cmd /q
.\initrun.ps1 .\tools\run-tests-on-vm.ps1 -VMName ge-directwinpd-261220-Desktop '*LifecycleRegression*' -HostingMode WPF '/testtimeout:0:1:0'
.\initrun.ps1 .\tools\run-tests-on-vm.ps1 -VMName ge-directwinpd-261220-Desktop '*VerifyReparentingGripperMidDragKeepsDrag*' -HostingMode WPF '/testtimeout:0:1:0'
```

The final combined run and the separate gripper verification returned exit code zero with nonempty passing
TAEF summaries. TAEF also reported test-host
shutdown RPC warnings (`0x800706BE` / `0x800706BA`); the unchanged ResizeGripper run reported a shutdown warning
too. These results establish passing test methods, not warning-free host teardown. No VM restart was needed.
Existing binaries from the earlier main-branch build are not baseline evidence. No control implementation or
optional-change state is changed by this test-only work. The 34 tests cover selected gaps across MUX,
MUXC, and MUXTabular. The available-source inventory below is complete; functional coverage is not exhaustive,
and source-audited existing tests are not implicitly claimed VM-validated by this run.

### Complete-inventory audit (2026-12-22)

The audit now starts from the repository inventory, not just the earlier handwritten subscriber list.
For MUX, both `XamlOM/Model` and `Modules` under `dxaml/xcp/tools/XCPTypesAutoGen` were inspected: the latter
contains controls such as AutoSuggestBox, ComboBox, Hub, Page, and the phone/picker controls that a scan of
`Microsoft.UI.Xaml.Controls.cs` alone would miss. Following the declared base types yields 134 control/popup
declarations, including abstract bases and internal presenters/panels. Native registrations and callback aliases
were checked across `dxaml/xcp/dxaml/lib` and `dxaml/phone/lib`, including subscriptions on template parts and
shared helpers. This is a source inventory, not a promise that every historical/feature-gated type is present in
every shipped configuration.

Of those 134 declarations, 29 have a direct or associated-helper consumer, 23 inherit a consumer, and 82 have
no such registration in the scanned native implementation/base chain. "No direct consumer" does not mean no
tree-dependent behavior: Enter/Leave, template application, property callbacks, and shared framework services
still apply. It means no separate control-owned Loaded/Unloaded subscription was found to migrate. Framework
event dispatch, ElementName binding retries, EventTrigger's explicit legacy contract, and automatic-tooltip
cleanup remain separate framework work; they must not be mechanically converted with the controls.

#### MUX consumer families and inherited coverage

Source paths below are relative to `dxaml/xcp/dxaml/lib` unless prefixed with `dxaml/phone/lib`.
Existing tests are source-audited evidence unless a VM result is explicitly recorded; an ignored test is not
passing coverage. The type lists include every declaration with its own or inherited registered consumer.

| Controls / associated helper | Handler evidence and responsibility | Coverage / disposition |
| --- | --- | --- |
| ButtonBase; Button, HyperlinkButton, RepeatButton, ToggleButton, CheckBox, RadioButton, AppBarButton, AppBarToggleButton | `ButtonBase_Partial.cpp:373`: refresh visual state without transitions. | New `LifecycleRegression_StateAndInvocationAfterReentry` covers disabled appearance and exactly-once keyboard invocation after same-turn and settled re-entry. Existing button visual-tree snapshot test is ignored. Derived-specific toggle/repeat semantics remain their own functional suites. |
| ListBox, ListBoxItem | `ListBox_Partial.cpp:890`, `ListBoxItem_Partial.cpp:55`: reset visual state. | New `LifecycleRegression_SelectionAndStateAfterReentry` checks disabled visuals, selected containers, and exactly-once keyboard selection after both re-entry timings. Existing ListBox visual-tree snapshot test is ignored. |
| ComboBox, ComboBoxItem | `ComboBox_Partial.cpp:730,2145`, `ComboBoxItem_Partial.cpp:117`: popup-part setup, dropdown closure, container visual state. | New reopen/select test exercises real item clicks after unloading an open dropdown; retain the existing unload-closes-dropdown test. |
| ListViewBase, ListView, GridView; ListViewBaseItem, ListViewItem, GridViewItem | `ListViewBase_Partial.cpp:2757`, `ListViewBaseItem_Partial.cpp:252`: resume phased work/deferred scrolling and refresh container states. | New `LifecycleRegression_DeferredScrollAfterReentry` exercises both ListView and GridView, deferred requests issued while detached, visible target realization, selection, and focus. Existing startup scrolling and phasing tests remain useful; re-entry during a partially completed phase is an additional stress gap. |
| ModernCollectionBasePanel, ItemsStackPanel, ItemsWrapGrid, CalendarPanel | `ModernCollectionBasePanel_Partial.cpp:2625`: detach panel components and invalidate measure for re-entry. | The new ListView/GridView test covers their default stack/wrap panel reconnection. CalendarPanel remains covered by its calendar-specific suite rather than assumed equivalent to ListView. |
| ItemsPresenter | `ItemsPresenter_Partial.cpp:194,247`: replace ScrollViewer subscriptions and load a deferred footer. | Existing `ValidateLargeFooterDoesNotRecycleElements` covers footer behavior; the new ListView/GridView test exercises host/presenter re-entry. Exact deferred-footer realization after changing hosts is still a separate gap. |
| ScrollViewer, ScrollContentPresenter | `ScrollViewer_Partial.cpp:15095,15110`, `ScrollContentPresenter_Partial.cpp:3477`: synchronize transforms, reset input/indicator flags, unparent headers. | Repeater reparenting tests exercise new ScrollViewer hosts; ListView/GridView tests exercise internal scrollers/presenters. Direct-manipulation and touch cancellation are not inferred from programmatic scrolling. |
| AppBar; CommandBar | `AppBar_Partial.cpp:106,161`, `CommandBar_Partial.cpp:1818`: host registration/overlay teardown, overflow closure and compact-mode restoration. | New `LifecycleRegression_OverflowCommandAfterReentry` verifies overflow presentation, real command invocation, close, and compact restoration. Existing AppBar focus tests and `CanReopenInClosedHandler` remain relevant. Floating/page AppBar service shutdown with pending unload remains a dedicated host-lifetime gap. |
| AutoSuggestBox | `AutoSuggestBox_Partial.cpp:139,265,269,342`: reconnect query-button and suggestion-part state. | New repeated-reparenting query test checks current text and exactly-once submission; existing Loaded-callback reparent regression retained. Retemplating and delayed suggestion responses need distinct coverage. |
| Popup | `Popup_Partial.cpp:179,307`: position the current child after load. | New replace-child-before-first-render test checks placement, old-child detachment, and reuse; existing animated Unloaded2/reopen framework test remains separate. |
| FlyoutBase; Flyout, MenuFlyout, PickerFlyoutBase, PickerFlyout, DatePickerFlyout, TimePickerFlyout, ListPickerFlyout | `FlyoutBase_partial.cpp:1952,1956,3024`: presenter focus/open/close, staging, placement-target removal. | New early-dismiss/reopen and handoff tests; retain existing retargeting, presenter reinsertion, and staged-theme cases. Picker-specific value/accept/cancel tests remain necessary; common FlyoutBase coverage is not a claim that every picker was VM-run. |
| MenuFlyoutPresenter | `MenuFlyoutPresenter_Partial.cpp:990`: repair initial focus. | Existing `ValidateSingleItemGetsInitialKeyboardFocus` and submenu keyboard tests; new MenuFlyout reopening adds lifetime coverage. |
| MenuFlyoutItem, ToggleMenuFlyoutItem; MenuFlyoutSubItem, SplitMenuFlyoutItem and CascadingMenuHelper | `MenuFlyoutItem_Partial.cpp:38`, `CascadingMenuHelper.cpp:67`: clear stale press/navigation flags. | Existing `ValidateCollapsingResetsVisualState` includes ordinary, submenu, and split-menu items. Re-entry with a delayed submenu-open timer remains distinct from collapse. |
| ContentDialog | `ContentDialog_Partial.cpp:220,604`: presentation setup and popup-child close completion. | New async-completion reopen and cancel-before-open/show-another tests; retain existing reentrant Hide and legacy-event timing cases. |
| Page | `Page_Partial.cpp:481,541`: initial focus/UIA notification and layout-bounds callback removal. | Existing Page entry and frame/navigation suites; no claim that generic entry tests prove narrator notifications or shutdown callback balance. |
| SplitView | `SplitView_Partial.cpp:201,224`: reconnect and remove the outer dismiss layer. | New `LifecycleRegression_LightDismissAfterReentry` covers real outside clicks after both re-entry timings. The old broad `ValidateLightDismissBehavior` is ignored, so it was not treated as passing coverage. |
| TimePicker | `TimePicker_Partial.cpp:110`: reconnect host-window activation for locale/time setup refresh. | Existing time selection and clock-identifier tests; repeated activation across host/window changes is a host-dependent gap, not proven by value-property tests. |
| Hub, HubSection | `Hub_Partial.cpp:429,546`, `HubSection_Partial.cpp:33,51,111`: panel/section loaded state, deferred/default section scrolling, header focus/style. | Existing `CanAddRemoveSections` validates sections, headers, panel children, and viewport changes; `HubSectionHeaderClick` checks interaction. Rapid whole-Hub re-entry with a queued default-section request remains a gap. |
| Pivot, PivotItem and PivotSlideInManager | `dxaml/phone/lib/Pivot_Partial.cpp:2737,3108`, `dxaml/phone/lib/Pivot_SlideInEffect_Partial.cpp:266,270`: parallax synchronization, animation completion, slide-in registration. | Existing `CanSelectItemDuringUnloading` actually removes, changes selection while detached, reattaches, and changes selection again; do not duplicate it as if it only asserted survival. Pending slide-in registration across a different parent Pivot remains a separate gap. |
| MediaTransportControls | `MediaTransportControls_partial.cpp:1924,6055`: download progress and CommandBar part visibility/measurement. | Requires media/session-specific functional validation; no claim that CommandBar-only tests validate playback/casting/progress reconnection. |
| ApplicationBarService, WindowChrome (framework/host support outside the 134 control declarations) | `ApplicationBarService_Partial.cpp:1157`, `WindowChrome_Partial.cpp:43`: finish appbar popup lifetime and establish native-window focus. | Review with AppBar and window-host tests. These services were not silently dropped because they are not public Control subclasses. |

#### MUX types with no separate registered consumer found

The following 82 declarations were included in the base-chain/registration inventory, not skipped. Their
functional suites still matter, but there is no control-specific event subscription to switch solely because
the type derives from FrameworkElement:

AppBarElementContainer, AppBarLightDismiss, AppBarSeparator, BitmapIcon, Border, CalendarDatePicker,
CalendarView, CalendarViewBaseItem, CalendarViewDayItem, CalendarViewItem, Canvas, CarouselPanel,
ComboBoxLightDismiss, CommandBarOverflowPresenter, CommandingContainer, ContentControl, ContentPresenter,
Control, DatePicker, DatePickerFlyoutPresenter, FlipView, FlipViewItem, FlyoutPresenter, FontIcon, Frame,
Grid, GridViewHeaderItem, GridViewItemPresenter, GroupItem, IconElement, IconSourceElement, Image,
ItemsControl, ListPickerFlyoutPresenter, ListViewBaseHeaderItem, ListViewBaseItemPresenter,
ListViewBaseItemSecondaryChrome, ListViewHeaderItem, ListViewItemPresenter, LoopingSelector,
LoopingSelectorItem, LoopingSelectorPanel, MediaPlayerElement, MediaPlayerPresenter, MenuFlyoutItemBase,
MenuFlyoutSeparator, OrientedVirtualizingPanel, Panel, PasswordBox, PathIcon, PickerFlyoutPresenter,
PivotHeaderItem, PivotHeaderPanel, PivotPanel, RangeBase, RelativePanel, RichEditBox, RichTextBlock,
RichTextBlockOverflow, ScrollBar, ScrollContentControl, Selector, SelectorItem, SemanticZoom, Slider,
StackPanel, SwapChainBackgroundPanel, SwapChainPanel, SymbolIcon, TextBlock, TextBox, Thumb, TickBar,
TimePickerFlyoutPresenter, ToggleSwitch, ToolTip, UserControl, VariableSizedWrapGrid, Viewbox,
VirtualizingPanel, VirtualizingStackPanel, WrapGrid.

#### MUXC complete component inventory

All 77 component directories under `controls/dev` were included, including components without a direct consumer,
template parts, helper subscriptions, nonvisual data/layout/composition types, and generated/build infrastructure.
The tables below join implementation responsibilities with existing functional test bodies and the new tests
listed above. "Existing" means inspected in source, not rerun on the VM unless explicitly recorded in validation.
An inherited framework handler is covered by the MUX inventory, not incorrectly classified as absent because
its implementation is outside `controls/dev`.

| Component / visual types | Handler evidence and responsibility | Coverage / remaining gap |
| --- | --- | --- |
| AnimatedIcon | `AnimatedIcon/AnimatedIcon.cpp:72`: discover ancestor State, reconnect observation, restore current fallback. | Existing `ChangingVisualTrees` verifies real state propagation from the new ancestor and disconnection from the old. New fallback replacement/re-entry test; settled ancestor rebinding remains separate. |
| AnimatedVisualPlayer | `AnimatedVisualPlayer/AnimatedVisualPlayer.cpp:374,439`: composition child, visibility listener, source reload/disposal on genuine detach. | New completed-playback re-entry test; existing source invalidation and visibility tests. Cross-XamlRoot visibility reconnection remains. |
| AnnotatedScrollBar | `AnnotatedScrollBar/AnnotatedScrollBar.cpp:145`: DBG-only Loaded handler only traces. | No functional event consumer to migrate. Its real scroll-controller behavior is exercised by the new ItemsView case. |
| AutoSuggestBox styles/helper | `AutoSuggestBox/AutoSuggestBoxHelper.cpp:71,103`: install popup Opened/Closed handlers and update adjoining corners. | Original corner test is ignored. New active corner/re-entry test complements the native query test; not every popup screen placement is covered. |
| BreadcrumbBar, BreadcrumbBarItem | `Breadcrumb/BreadcrumbBar.cpp:86`, `BreadcrumbBarItem.cpp:115`: source/last-item refresh and inner Button readiness/click setup. | New source replacement and real inline invocation; existing initial template/source tests. Ellipsis invocation and last-item visuals specifically after re-entry remain. |
| ColorPicker, ColorSpectrum, ColorPickerSlider | `ColorPicker/ColorPicker.cpp:666`, `ColorSpectrum.cpp:432`: cancel checkerboard/spectrum work; Spectrum ignores stale detach. Slider has no own registration. | New current-dimension checkerboards and rendered-spectrum result tests after pending removal. They do not force a deterministic worker cancellation boundary. |
| CommandBarFlyout, CommandBarFlyoutCommandBar, TextCommandBarFlyout | `CommandBarFlyout/CommandBarFlyoutCommandBar.cpp:20,55,390,412`, `TextCommandBarFlyout.cpp:208`: first-command focus, backdrop, item visuals/layout, delayed proofing-menu invocation. | Two new flyout tests; existing `VerifyPrimaryCommandLabelsAffectLayout` reopens and checks measured labels/layout. Secondary visuals after re-entry and proofing-service delayed dismissal remain; ignored proofing/keyboard tests are not passing evidence. |
| InkCanvas | `InkCanvas/InkCanvas.cpp:126,318`: presenter/composition/XamlRoot/size connections; genuine-unload cleanup. | Active destruction-before-pending-callback test is crash-only; load/unload and visual-tree cases are ignored. Restored ink rendering/input/size behavior still needs actual ink/compositor validation. |
| InkToolbar and toolbar controls | `InkToolbar/InkToolbar.cpp:59`: only registered Unloaded work flushes telemetry inside a catch-all. Header-only OnLoaded declaration is not a consumer. | Tool/button types inherit their native bases; existing stencil tests verify actual ruler/protractor effects, not retained-instance re-entry. No separate functional subscription to migrate. |
| ItemsView | `ItemsView/ItemsView.cpp:1585,1606`: cache/install scroll controller, revoke rendering and clear pending navigation on real detach. | New replacement-controller, range, selection and scrolling test. Pending keyboard navigation/focus cancellation across re-entry remains. |
| NavigationView, NavigationViewItemBase, NavigationViewItem, NavigationViewItemHeader, NavigationViewItemSeparator, NavigationViewItemPresenter | `NavigationView/NavigationView.cpp:4666,4685,4691`, `NavigationViewItem.cpp:184`, `NavigationViewItemBase.cpp:20`: selection, title-bar listeners, pane geometry and ancestor/child-repeater connections. Header/Separator inherit ItemBase; Presenter has no own handler. | New root re-entry selection/pane geometry case plus active item-host moves. Core title-bar metrics/visibility reconnection is not yet functionally established. |
| NumberBox | `NumberBox/NumberBox.cpp:237`: apply spin-placement state after InputBox states exist. | New re-entry visual-state test. Existing disabled-state test is ignored, not reused as passing coverage. |
| ParallaxView / ScrollInputHelper | `ParallaxView/ParallaxView.cpp:247`, `ScrollInputHelper.cpp:1058,1064`: geometry expressions and deferred source/target scroller discovery. | New actual composition-translation re-entry case and existing scroll tests. Deferred wrapper-source replacement remains; disposal tests are ignored. |
| PersonPicture | `PersonPicture/PersonPicture.cpp:619`: cancel pending contact-thumbnail read. | Active `ImageLoading` checks actual image-filled state. No controllably pending Contact-thumbnail fixture; ordinary ProfilePicture assignment would not prove cancellation recovery. |
| ProgressRing | `ProgressRing/ProgressRing.cpp:69`: restore animation source/state/playback/accessibility. | New active-player recovery through both timings and source replacement. Determinate progress-position recovery remains separate. |
| RefreshContainer, RefreshVisualizer / ScrollViewerIRefreshInfoProviderAdapter | `PullToRefresh/ScrollViewerIRefreshInfoProviderAdapter/ScrollViewerIRefreshInfoProviderAdapter.cpp:241`: resolve loaded content and create interaction source. Controls have no own handler. | Existing adapter smoke, removal leak case and refresh-provider effects do not establish deferred replacement or actual pull gesture after retained-container re-entry. |
| RadioButtons | `RadioButtons/RadioButtons.cpp:112`: unblock selection and synchronize realized radios. | New source replacement/re-entry verifies clearing, current content and realized checked-state preservation. Pre-realization replacement-selection replay exposed a baseline inconsistency described below; it is not claimed covered by the passing case. Its layout class is nonvisual. |
| RadioMenuFlyoutItem / MenuFlyoutSubItem helper | `RadioMenuFlyoutItem/RadioMenuFlyoutItem.cpp:30,35,120`: checked-group map and submenu checked visuals. | Active `BasicTest` repeatedly reopens and checks real groups. `SubMenuTest` is ignored; pending group-map replacement and submenu re-entry visuals remain. |
| ItemsRepeater, ItemsRepeaterScrollHost | `Repeater/ItemsRepeater.cpp:492,506`: recover out-of-order legacy delivery, reset scroller/cache/measure state. ScrollHost has no direct registration. | New same-turn host moves/realization case. Ignored unbounded `ValidateLoadUnload` is not reused; settled detach and deterministic subscription leak checks remain. Layouts/factories/selection/transition objects are nonvisual. |
| ScrollPresenter | `ScrollPresenter/ScrollPresenter.cpp:4314,4365`: reconnect interaction/controller sources and expressions; interrupt operations on genuine unload. | New pending-scroll completion/recovery case and existing `InterruptViewChangeWithUnloading`. Zoom/controller-panning reconnection still needs focused coverage. |
| ScrollView | `ScrollView/ScrollView.cpp:553`: clear indicators/pending bring-into-view tracking, rendering subscription and hide timer. | New real scrolling after re-entry. Existing visual-state suite is ignored; pointer indicators and stale focus work are not inferred from offset assertions. |
| SelectorBar, SelectorBarItem | `SelectorBar/SelectorBar.cpp:129`: synchronize selection from ItemsView when outer selection is null. Item inherits ItemContainer. | New outer/inner selection agreement, detached replacement and clearing test. |
| SwipeControl | `SwipeControl/SwipeControl.cpp:540`: initial tracker/visual setup and close-without-animation on recycled entry. | Existing actual swipe/invoke tests do not cover open-control removal/re-entry. Need rendered closed state and another successful real swipe command, not a tracker-property substitute. |
| SystemBackdropElement | `SystemBackdropElement/SystemBackdropElement.cpp:13,19`: placement resources/target connection and genuine-detach teardown. | New restored visual/clip geometry with backdrop replacement. Actual material pixels and target connection balance remain separate. |
| TabView, TabViewItem, TabViewListView | `TabView/TabView.cpp:533,541,546,638`, `TabViewItem.cpp:125`: selected content, tear-out/move-size-loop registry, scroll parts, nonclient regions and separators. ListView inherits native ListView. | New active sibling API class verifies selected-content layout; original API class is ignored. Existing tear-out case is OS-limited; re-entry registry/nonclient/scroll-button behavior remains. |
| TeachingTip | `TeachingTip/TeachingTip.cpp:1389,1630`: self/target removal closes popup; target Loaded positions it. | Existing active target/control removal and previous-target revocation tests reused. Pending retarget placement and retained-tip reopen remain. |
| TwoPaneView | `TwoPaneView/TwoPaneView.cpp:78`: initialize pane ScrollContentPresenter sizing. | New actual wide/reversed pane geometry after both timings. Physical spanning/multiple-display behavior is not validated. |
| WebView2 | `WebView2/WebView2.cpp:1946,1965`: host/root/rendering/visibility setup and guarded teardown. | Active `ReparentElementTest` uses real rendering verification. Pending CoreWebView2 creation, detached rendering and cross-XamlRoot moves remain; Source-before-load test itself has a rendering TODO. |
| Charts: Chart, axes and series | Closed implementation consumed through WinUIDetails: `eng/productmetadata.props:50-57,108-109`; experimental test gating at `controls/FeatureAreas.props:292-295`. | This checkout has tests/integration, not the implementation bodies. Existing chart reload test asserts legacy events/series count; source-swap tests do not prove restored rendering. Closed-source lifecycle audit and rendered re-entry coverage remain explicitly unverified. |

Paths in the table are relative to `controls/dev` except the explicit Charts metadata references. The remainder
of the component inventory has no separate functional Loaded/Unloaded registration to migrate:

| Component / types | Source-audited disposition and useful existing coverage |
| --- | --- |
| ComboBox; SplitView | These directories own resources/tests, not the native implementations. Their actual native consumers and new tests are in the MUX table. |
| DropDownButton; Expander; ImageIcon; InfoBadge; InfoBar, InfoBarPanel; ItemContainer; LayoutPanel | Use native bases, OnApplyTemplate/property/input/measure callbacks, or explicit layout initialization. No direct or part/helper subscription found. Icon/image/child controls retain their own audited lifecycle. |
| MapControl; MenuBar, MenuBarItem, MenuBarItemFlyout; MonochromaticOverlayPresenter | WebView navigation/template listeners, menu template/input/flyout callbacks, or deferred composition rendering respectively. No direct subscriber. Retained-instance map rendering (external service), menu functionality and effect output are not claimed covered by source absence. |
| PagerControl; PipsPager; ProgressBar; RatingControl | Active page-list updates, real next/previous interaction, and indicator-width/state tests remain useful. ProgressBar visibility recovery is not tree re-entry; RatingControl recycling test is crash-only. No own event consumer found. |
| SplitButton, ToggleSplitButton; TitleBar; TreeView, TreeViewList, TreeViewItem; WrapPanel | Native button/list/container inheritance, template/input callbacks, TitleBar LayoutUpdated, or panel layout. Active command effects, window-detach title/icon state, recycled-item UIA expansion and orientation geometry exist. No own subscriber; retained-instance second-window/input scenarios remain distinct. |
| InkToolbar visual type inventory | InkToolbarPenConfigurationControl, InkToolbarFlyoutItem, InkToolbarMenuButton, InkToolbarStencilButton, InkToolbarToggleButton, InkToolbarToolButton, InkToolbarCustomToggleButton, InkToolbarRulerButton, InkToolbarCustomToolButton, InkToolbarEraserButton, InkToolbarPenButton, InkToolbarBallpointPenButton, InkToolbarCustomPenButton, InkToolbarHighlighterButton, InkToolbarPencilButton, InkToolbarStrokeWidthSlider; all audited with the telemetry-only toolbar owner above. |
| Materials; Lights; RadialGradientBrush; IconSource | Brush/backdrop/light/source objects are not FrameworkElement lifecycle owners. They use composition/target OnConnected/OnDisconnected or factory/property propagation. E.g. `RadialGradientBrush/RadialGradientBrush.cpp:24,37` owns brush/vector revocation that way. RevealListViewItemPresenter inherits native ListViewItemPresenter. Ignored reveal/light tests do not establish reconnection coverage. |
| Collections; GroupedSourceAdapter; HierarchicalSourceAdapter; ShapedItemsSource; TabularShaping | Nonvisual collections/projections/shaping pipelines with explicit ownership and collection/property subscriptions. Not controls; their consuming controls own functional lifecycle coverage. |
| Common; CommonManaged; CommonStyles; Effects; Interactions; ResourceHelper; Telemetry; TestHooks | Shared utilities/resources, composition effects, InteractionBase/DependencyObject input helpers or static hooks. No new visual consumer. CommonStyles templates contain no additional Loaded/Unloaded attributes. |
| Lightup; DllHost; Generated; dll; dll-tabular; inc; design/PRI projects | Build/generated/activation/design infrastructure and shared headers, not additional handwritten controls. The 450 indexed C++/header/IDL files in the remaining generated/DLL/include/brush scopes were checked for registrations; no extra owner was found. Generic DeriveFromPanel/BitmapIcon/PathIcon/RangeBase helpers are base infrastructure, not independent runtime controls. |

This completes the available-source inventory, not every possible functional scenario. Before claiming a fully
covered migration, retain the explicit pending-work, accessibility, host/OS/service and closed-Charts gaps;
do not replace those with IsLoaded/property-only or internal event-count assertions.

##### RadioButtons baseline inconsistency found during validation

The original draft selected C/index 2, detached and settled, replaced the source with D/E, assigned
`SelectedIndex = 1` before replacement containers realized, and reattached. On the existing implementation,
`SelectedIndex` was 1 and `SelectedItem` was E, but both realized RadioButtons were unchecked. This is a
confirmed baseline inconsistency, not an established unsupported-usage contract or an automatic-selection
assumption. The source clears selection on source changes (`RadioButtons.cpp:503`), skips Select when the
index is unchanged (`:332`), checks only already-realized containers (`:372`), does not replay selection in
OnRepeaterElementPrepared (`:251`), and retries the same index on repeater load (`:112`).

The baseline test now separately verifies source-change selection clearing and current realized content, then
explicitly selects after realization and verifies checked-state preservation across settled re-entry. That
case does not establish pre-realization replay correctness. Keep the sequence above as a separate product
bug/future regression scenario, not passing coverage; no product fix or optional-change adjustment was made.
SelectorBar's separate replacement case was a fixture expectation:
removing the selected item legitimately clears both selection owners, so its test verifies clearing before
explicitly selecting the newly inserted item and checking later re-entry.

#### MUXTabular complete visual/column inventory

All seven visual declarations were checked: TableView, TableViewRow, TableViewColumnHeader,
TableViewGroupHeader, TableViewCellsPanel, ResizeGripper, and SortIndicator. TableViewColumn,
TableViewTextColumn, TableViewTemplateColumn, TableViewRowTemplateSelector, TableViewGroupInfo, and the
cell automation-peer callback were included as associated nonvisual/helper consumers too.

| Type / responsibility | Evidence | Coverage / disposition |
| --- | --- | --- |
| TableView: source ownership, repeater/header readiness, host/theme connections, edit/interaction teardown | `controls/dev/TableView/TableView.cpp:728,738,748,1029,1087,4073` | New same-turn row/selection test; existing `ValidateLoadUnload`, `VerifyRepeatedLoadUnloadDoesNotLeakSubscriptions`, `VerifyNewTableAdoptsSourceAfterOwnerUnloads`, and `VerifyReclaimedTableReflectsSortChangedWhileUnloaded`. |
| TableViewRow: geometry/state refresh and restoration of suppressed content tab stops | `controls/dev/TableView/TableViewRow.cpp:224,236` | Existing row/cell keyboard/focus suites and newly exercised row realization after re-entry. Exact unload-before-the-queued-tab-stop-restore-turn is not claimed covered by a row-count test. |
| TableViewColumnHeader: padding and visual state after template binding readiness | `controls/dev/TableView/TableViewColumnHeader.cpp:40` | Existing header geometry, high-contrast, local IsTabStop, and theming tests; no new parallel owner or lifecycle assertion. |
| TableViewTextColumn: discover editor internals and refresh editing metrics | `controls/dev/TableView/TableViewTextColumn.cpp:215` | Existing `VerifyUnloadWhileEditingClosesEditSafely` verifies actual edit cancellation and a successful post-reload edit; preserve editor metric/font/theme tests too. |
| TableViewCellAutomationPeer: release a pinned pre-edit accessibility name when its cell unloads | `controls/dev/TableView/TableViewCellAutomationPeer.cpp:355` | Existing automation edit-name tests; rapid unload before the queued final-name publication remains a precise accessibility gap rather than assumed covered by normal edit completion. |
| ResizeGripper: cancel a real departing drag, but retain an ongoing reparented drag | `controls/dev/ResizeGripper/ResizeGripper.cpp:39,44` | Existing `VerifyReparentingGripperMidDragKeepsDrag` passed on the VM. `VerifyUnloadMidDragRevertsWidthAndAllowsANewDrag` covers resize cancellation/recovery. The reparenting contract must not be weakened during migration. |
| SortIndicator, TableViewGroupHeader, TableViewCellsPanel | No direct Loaded/Unloaded registration found; e.g. SortIndicator refreshes from OnApplyTemplate/property changes (`controls/dev/SortIndicator/SortIndicator.cpp:20,32`). | Existing indicator/theme/geometry, grouping, and layout tests; no separate event migration identified. |
| TableViewColumn, TableViewTemplateColumn, TableViewRowTemplateSelector, TableViewGroupInfo | Nonvisual declarations with no direct registration found; TextColumn's editor callback is recorded separately above. | Existing column/template/selection/grouping/source suites; do not fabricate one lifecycle test per nonvisual type. |

### Other-control coverage audit and remaining gaps

This earlier targeted list is retained as a scenario backlog after the complete component inventory above.
Every available control family has now been inspected, but not every scenario/configuration has been exercised.
Existing legacy-event assertions can stay: the new event pair is additive.

| Control family | Existing evidence | Remaining functional coverage to add or strengthen |
| --- | --- | --- |
| ItemsRepeater | `ViewportTests.ValidateLoadUnload` covers subscription balance, but is ignored and loops until it observes legacy event disorder. | The new bounded functional test covers reparenting without depending on that disorder. A deterministic host-subscription leak test remains useful; do not simply re-enable the old unbounded stress loop. |
| AnimatedVisualPlayer | Existing tests cover source replacement/invalidation, fallback, playback, and host visibility, but not tree re-entry followed by playback. | The new re-entry test covers this gap. A separate cross-XamlRoot move would exercise compositor/host replacement. |
| ScrollPresenter | `InterruptViewChangeWithUnloading` checks interruption and reset after an actual unload; there are also scroll/zoom-before-load tests. The new test adds pending-scroll completion, changed viewport dimensions, and scrolling after same-turn reparenting. | Add corresponding recovery with pending zoom/interaction work. Do not infer restored viewport state from a non-crashing detach. |
| ItemsView / ScrollView | Existing ItemsView tests collapse or detach a pending bring-into-view target and test recovery after target recycling. | Detach/re-enter the control itself while keyboard navigation or bring-into-view work is queued; verify no stale navigation/focus jump and that a new request works. |
| TableView / ResizeGripper | `ValidateLoadUnload`, `VerifyRepeatedLoadUnloadDoesNotLeakSubscriptions`, source-ownership tests, editing-unload tests, and mid-drag tests already provide substantial coverage. The new test adds same-turn re-entry with source updates and selection preservation. | Add re-entry with edit work queued and a shared-source ownership handoff. Preserve and run `VerifyReparentingGripperMidDragKeepsDrag`: it explicitly requires a drag to survive reparenting. Blindly canceling every historical departure during migration conflicts with this existing observable-behavior regression. |
| SystemBackdropElement | `CanRemoveFromVisualTree` only checks removal from the parent's collection. The new re-entry test adds actual composition visual/clip geometry and backdrop replacement. | Material pixels, cross-host behavior and provider-connection balance still need focused validation. |
| InkCanvas | `InkCanvasDestroyedBeforePendingCallbacksDoesNotCrash` is active. `InkCanvasLoadUnloadDoesNotCrash` is ignored. | Verify useful input/composition and host/size updates after re-entry, not only survival of pending callbacks during destruction. |
| WebView2 | `ReparentElementTest` checks the moved WebView remains visible; it explicitly leaves visibility while detached as a TODO. | Verify detached rendering/input stops and host subscriptions reconnect after rapid same-host and cross-host moves, without duplicate host callbacks. |
| AutoSuggestBox / ComboBox | `ValidateUnloadAndReloadReregistersQuerySubmittedEvent` reparents AutoSuggestBox from a Loaded callback and checks query submission. `DropDownClosesOnComboBoxUnloaded` checks closing on removal. The new tests add exactly-once query submission after repeated re-entry, and dropdown reattachment/reopening/selection. | Retain the original regressions and add AutoSuggestBox query-button invocation after retemplating and pending suggestion updates across re-entry. |
| TeachingTip | `TargetUnloadingClosesTeachingTip`, `PreviousTargetUnloadingLeavesTeachingTipOpen`, and `TeachingTipRemovalClosesPopup` already cover target/control removal and stale target subscriptions. | Add same-turn retarget/removal before the pending target-load checkpoint; verify final placement and that a historical target cannot close or move the current tip. |
| ColorPicker / ColorSpectrum / PersonPicture | New picker/spectrum regressions request current-size bitmaps and verify actual output after removal with work potentially pending. | A deterministic worker cancellation boundary and pending PersonPicture contact-thumbnail replacement remain; do not infer those from ordinary property assignment. |
| TextCommandBarFlyout | `ValidateProofingMenu` verifies normal spelling-menu invocation; CommandBarFlyout also has animated/nonanimated Hide-from-Closed coverage. | Dismiss before the proofing button's pending load/delayed callback; verify no delayed menu reopening or focus theft. The new CommandBarFlyout test is not a substitute for this proofing-specific case. |
| Popup / FlyoutBase / ContentDialog | Existing tests cover legacy event counts, immediate retargeting, presenter reinsertion, staged theme propagation, and same-tick dialog cancellation. The framework already has animated popup U2/reopen coverage. | Retain those tests alongside the new cases. Still add unexpected popup removal/host shutdown while a handoff or dialog close is pending; verify no reopen into a destroyed host and no stranded completion. The new dialog completion test does not claim to cover closure before any load notification. |

## Gated control migration

The functional baseline above was established with the legacy control implementation at
`d8bbb6947` (`New regression tests`). The same 34 methods remain unchanged for migration validation;
there is no gate-off/gate-on test matrix.

### Servicing-friendly implementation

`ControlsUseLoaded2` remains default-disabled in the product. Native control subscriptions use the
local `ControlsLifecycleEvent.h` callback traits/direct registration helpers, not a change to the
framework's general event callbacks. MUXC and MUXTabular query the public optional-change API through
`SharedHelpers::AreControlsUsingLoaded2()`. Each selected event has matching removal/revocation.

Trivial migrations reuse the existing handler with gated subscriptions and, where needed, a small
gated current-tree check. Nontrivial migrations retain the legacy body and add separate Loaded2/
Unloaded2 handlers so servicing can compare the two implementations directly.

| Scope | Handler strategy |
| --- | --- |
| Native controls and phone helpers | Migrate 43 registrations through local gated helpers. Copy ItemsPresenter::OnLoaded2, AutoSuggestBox::OnTextBoxUnloaded2, TimePicker::OnLoaded2 and the SplitView pair; retain their legacy bodies. Reuse other native callbacks with minimal readiness adjustments. Phone uses a separate WRL/public-ABI helper because it is a separate DLL. |
| ApplicationBarService | Migrate operation-driven app-bar Unloaded registration and matching removal; retain close completion without current-tree suppression. |
| Popup child positioning; ContentDialog popup-child close completion | Reuse existing handlers through gated subscriptions. Close completion remains operation-driven, including closing subscriptions without prior Loaded. |
| ContentDialog layout-root setup | Copy OnLayoutRootLoaded2. Save the external focus target at ShowAsync on the gated path, before popup focus can change; later initial-focus setup must not replace that snapshot. Preserve the legacy handler and capture timing. |
| FlyoutBase presenter and placement-target subscriptions | Reuse existing handlers. Historical presenter entry must not move focus into an already-detached presenter. Preserve existing staged-flyout handoff. |
| TableView, row/header/editor callbacks and cell automation-name release | Reuse existing handlers. Select the corresponding part event and revoker; preserve template replacement cleanup and the one-frame automation-name backstop. |
| TableView source ownership and ResizeGripper live drag | Retain current-tree guards, selecting IsLoaded2 on the new path. Historical departure must not drain a currently live table or cancel an ongoing reparented drag. These are not obsolete out-of-order workarounds. |
| AnimatedVisualPlayer, InkCanvas, ItemsView | Copy nontrivial handlers; ordered exit cleans up owned resources and later entry restores them. Keep host/current-tree prerequisites for presentation. |
| ColorPicker and ColorSpectrum | Copy cancellation handlers and add Loaded2 restoration so unconditional ordered cancellation cannot strand an unchanged-size reentered control without its bitmap. |
| CommandBarFlyoutCommandBar and TextCommandBarFlyout proofing callbacks | Copy nontrivial focus/backdrop/first-command/proofing handlers. Validate current attachment and command identity before delayed work; retain legacy bodies. |
| Other A-M MUXC consumers | Reuse trivial handlers, including AnimatedIcon, AnnotatedScrollBar, AutoSuggestBoxHelper, BreadcrumbBar/item and InkToolbar telemetry. |
| ItemsRepeater | Copy the pair. Ordered exit resets scroller/cache state; entry invalidates measure to reconnect the current host without legacy load/unload counters. |
| ScrollPresenter | Copy the pair. Complete pending operations and unhook rendering on exit, but do not erase the current attached viewport during same-turn reparenting. Retain active-tree prerequisites for native resource setup. |
| WebView2 and SystemBackdropElement | Copy the pair. Disconnect host/composition resources on ordered exit, and recreate them on entry only when currently active and host-ready. |
| Remaining N-Z MUXC consumers | Reuse handlers with matching event-specific cleanup and minimal current-tree checks. This includes NavigationView/items, NumberBox, ParallaxView/ScrollInputHelper, PersonPicture, ProgressRing, refresh adapter, RadioButtons/menu item, ScrollView, SelectorBar, SwipeControl, TabView/items, TeachingTip and TwoPaneView. |

Charts implementation is supplied by the closed WinUIDetails binary and cannot be migrated from
this checkout. The complete-inventory audit above identifies inherited and no-direct-consumer
controls; those do not require new, artificial lifecycle handlers.

### Gate-enabled validation configuration

Native `WindowHelper` defaults, managed `ApiTestBase` defaults and test-app startup enable
`ControlsUseLoaded2` before XAML initialization. The standalone interaction app is covered as well
as the managed API host. Per-test optional-change overrides remain supported; product defaults do
not change. The common functional tests themselves are not rewritten to match the new lifecycle.

`runtests -RuntimeTestsOnly` excludes `ScenarioTestSuite` and `CompilerTestSuite` classifications
and native/managed Tools.XamlCompiler namespaces. The latter also catches a compiled-binding test
which is present in the UAP runtime inventory without a compiler-suite classification. The normal
assembly set does not include XamlCompiler unit/regression projects. Enumerating
the deployed baseline metadata found 8,776 WPF/no-host, 59 Win32Explicit and 115 UAP test names.
These are inventory counts, not passing results. Ignored tests remain ignored.

| Validation | Result |
| --- | --- |
| Full amd64chk build (`initrun.ps1 build.cmd /q`) | Passed, 14m 53s. Runtime, MUXControls, Tabular and tests built. Compiler-test projects built as part of the normal full build, but compiler/scenario test execution is excluded. |
| First run of the same 34 functional lifecycle tests with the key enabled | 9 passed, 3 failed, 22 blocked. CommandBar, MenuFlyout's hide/reopen cycle and MoCo lose their native host; all managed cases are blocked by startup `E_NOINTERFACE` in `Page._IPageFactoryMethods.CreateInstance` while constructing MainPage. Subsequent rows record the fixes and retests; this initial run was not passing. |
| Full amd64chk rebuild after constructor-safe callback fix | Passed, 7m 46s. The first implementation of the fix exposed ambiguous native `Release` calls; the local callback adapter now uses existing `ctl::ComPtr` ownership rather than changing general refcount helpers. |
| First post-constructor-fix smoke run (34 functional + 16 framework methods) | 43 passed, 7 failed, 0 blocked. All 16 framework lifecycle methods passed and managed startup succeeded. Popup/list cases exposed a native access violation reached from ItemsPresenter::OnLoaded2 while attaching ScrollViewer.ViewChanged, resolved by the QueryInterface fix and retests below. |
| Seven failing smoke methods after ItemsPresenter fix and complete package refresh | 7 passed, 0 failed/blocked. The copied handler now retains legacy's QueryInterface normalization of the IInspectable scroll owner before subscribing as IScrollViewer. Full amd64chk rebuild passed in 7m 37s; all four runtime copies in the payload have identical hashes. The intermediate native-only build passed native cases but left managed apps with older packaged copies, so that mixed-payload result was discarded. |
| Full Win32Explicit inventory | 59 executed: 46 passed, 13 failed, 0 blocked. Rerunning the 13 failures yielded 9 passed and 4 failed. A captured creation crash is in Microsoft.UI.Input called from CXamlIslandRoot::RegisterIslandDropTarget, consistent with the existing OS bug #63350935 notes in XamlIslandTests.cpp. Its enabled-change mask is zero, so this isolated host was not executing the gated control migration. Do not count these failures as passing or assume every failure has the same cause. |
| Full UAP inventory (initial classifier-only selection) | 115 executed: 67 passed, 12 failed, 36 blocked. One passing Tools::XamlCompiler compiled-binding method is outside the requested scope and is now excluded explicitly. The blocked managed host loads Microsoft.NET.CoreFramework.Debug.2.2 while the test assemblies target .NET 8; CLR loader ETW evidence is retained. Input failures include pointer-readiness timeouts. These are not passing results. |
| First full WPF/no-host runtime inventory, excluding compiler/scenario tests | Complete: 8,776 results, comprising 8,668 passed, 104 failed, 3 blocked and 1 skipped. Exact inventory join found no missing or duplicate results. All 50 focused methods (34 functional + 16 framework) passed in this single run. This is not a passing full suite; isolated diagnosis and fixed-build reruns remain. |
| First fixed-build validation (50 focused methods + 8 targeted cases) | 58 executed: 55 passed, 3 failed, 0 blocked. All original 50 passed again. SplitView stress, NavigationView's AutoSuggestBox visual-state case, both corrected Breadcrumb template cases and dialog same-tick cancellation passed. Remaining failures: dialog focus restoration, NavigationView closed-compact crash, and the newly added TitleBar XamlRoot-null assertion. |

Build log: session artifact `winui-l2u2-build-full.log`. First migration-run log:
`winui-l2u2-lifecycle-vm.log`. Managed startup dump/stack artifacts are retained in the session.

The first startup failure exposed a native registration-helper issue: querying an experimental
interface through a composable control's outer object during native base initialization can fail
before the outer receives its inner instance. Self registrations now preserve native source typing
and call the concrete native event implementation; initialized interface-based parts retain normal
QI. This does not bypass the optional-change gate or silently select the legacy event. The rebuild
passed. The subsequent complete runtime run passed all 50 smoke methods together. The
smoke selection includes the 16 existing direct
Loaded2/Unloaded2 framework contract tests alongside the unchanged 34 functional methods.

Optional-change defaults apply to the WindowHelper-based native host and managed API/interaction
hosts. Isolated island tests construct their own application/manager and retain their own optional-
change initialization; the captured island crash had a zero mask. Full-suite inventory includes
these isolated hosts as well as the gate-enabled control tests. No gate-off/gate-on matrix was added.

### First-pass results and open diagnostics

All 50 smoke-selection methods passed in the completed broad run. Other existing tests exposed failures requiring
isolated gate-enabled repros, including ContentDialog focus restoration and same-tick cancellation,
ScrollViewer/VSP assertions, legacy popup event ordering, input, and rendering-baseline comparisons.
Do not classify every broad-run failure as a migration regression or as preexisting without evidence.

The complete VM `testrun-output.log` is authoritative. The runner's streamed copy can omit lines,
and a blocked-only result can return exit code zero; neither the stream nor the process exit code
alone proves success. Complete failed-case records are retained in the session artifact
`l2u2-fullrun-failures-snapshot.json`. The complete first-pass raw bytes are preserved as
`l2u2-runtime-WPF-initial-raw.log`, with all parsed results in `l2u2-fullrun-results-final.json`.

An interaction-test app stopped answering UI Automation calls, leaving subsequent tests unable to
find page buttons until their five-minute timeouts. Its full hang dump and private-symbol stack
are retained as `l2u2-live-app-8220.dmp` and `l2u2-live-app-8220-stack.log`. The UI thread was in a
non-client/system-menu message loop; its enabled-change mask was `0x40` (`ControlsUseLoaded2`).
That stack alone does not establish a migration cause. After capturing it, only that verified
test-app process was stopped. The VM and TAEF controller were left running, and the app relaunched.
After the recovery-adjacent failures, a subsequent 81-test window completed without additional
failures. Product/test sources and deployed
runtime binaries were unchanged during this recovery.

Two focus tests were blocked before execution by a TAEF/AppX manifest mismatch: the host expected
`TE.ProcessHost.UAP.exe`, while the manifest specified `taefhostapp.exe`. Separately, both private
metadata checks failed before their contract comparisons because their probing context could not
load `Microsoft.Web.WebView2.Core.Projection, Version=1.0.3719.77`. The exact matching assembly is
present in the deployed test app's directory; the metadata rerun still needs that dependency made
available to its loader. These are recorded separately from control behavior failures.

The accessibility scan failures reached so far throw `Automation003` because `desktopElements` is
empty, before evaluating accessibility rules. `AxeTestHelper` caches a scanner for the first
`MUXControlsTestApp` process returned by name; multiple test-app instances were present after app
restarts. A stale scanner target is a candidate explanation, not a confirmed accessibility result.
Rerun these methods with a clean app and test host.

A separate app-exit dump, `l2u2-interaction-app-13656.dmp`, records an input fail-fast during
`Window.Close`: `TitleBar::OnInputActivationChanged` calls `UpdateIconRegion`, then
`GetInputNonClientPointerSource` / `GetAppWindowId`, which releases an input source while its window
is being destroyed. Exact product symbols resolved this path; the input DLL's nearest exported
symbol does not identify its internal failure. The captured enabled-change mask is `0x40`, with
optional changes locked. Delayed lifecycle cleanup is under investigation; this stack does not
yet establish timing causality. A candidate gated `UpdateIconRegion` fix (originally a separate
`UpdateIconRegion2` helper) now
requires a live matching window and uses its cached input source without refreshing/releasing it
inside that callback. The existing `TitleBarTests.VerifyTitleBarChangesAfterWindowClosed` case now
also exercises an active window with a realized icon before closure, without acquiring an extra
input-source reference that could hide the last-release crash. The full rebuild passed in 7m07
(`winui-l2u2-build-titlebar.log`). The first full run completed with its original deployed binaries;
VM validation of the fix is pending.

The API-phase `StressSplitViewPaneChurn` assertion was preserved in
`l2u2-api-TE.ProcessHost.exe.11720.dmp`. A disabled visual-state callback received the template Grid
as sender; its deferred self-removal failed QI for `IVisualStateGroup`. New gated SplitView handler
copies now remove subscriptions from their stored group during Unloaded2 and restore only
previously detached subscriptions during Loaded2. Legacy bodies and common callback assertions are
unchanged. The full rebuild passed in 6m03 (`winui-l2u2-build-splitview.log`); VM validation is pending.
That API-host dump has enabled-change mask `0x7f`, including `ControlsUseLoaded2`.

`ItemsViewTests.AlternateLayoutPathsWithSizeArrays` later failed during reference-tracker validation.
Its preserved dump, `l2u2-api-TE.ProcessHost.exe.2636.dmp`, records an unwalked, nonstatic tracker
handle with a managed target and enabled-change mask `0x7f`. This is distinct from the SplitView
callback assertion; ownership and migration causality still require an isolated reproduction.
The tracker-creation stack capture recommended by the validation code was not enabled in this dump.
Dump `l2u2-api-TE.ProcessHost.exe.5272.dmp` records the same validation assertion later in the run.

The clean fixed-build run reproduced the dialog focus sequence mismatch independently of the long
run. A gated correction now captures the restoration target at ShowAsync and preserves it when
Loaded2 later sets initial dialog focus; its full rebuild passed in 5m26. All four placements in
`ValidateFocusShift` passed in the subsequent clean three-case run and again in a 60-case follow-up.

The extended TitleBar close case reached active-icon setup, input deactivation after detachment,
and Unloaded2 without the previous input fail-fast. Its newly added XamlRoot-null assertion was
invalid: a retained detached control can still have a XamlRoot association. It now asserts
IsLoaded2 is false instead, retaining all synchronization and post-close property exercise.
The corrected test compiled successfully and passed in the clean three-case run and the 60-case
follow-up, including the input-deactivation and queued-Unloaded2 observations.

NavigationView's closed-compact case still crashed in the clean fixed-build run. Dump
`l2u2-fixed-TE.ProcessHost.exe.3200.dmp` contains a stowed managed-origin E_FAIL reported through
CoreMessagingXP. Per-step diagnostics subsequently identified `GetChild(MenuItemsHost, 0)` with
zero realized children. An explicit Loaded-data/layout synchronization removed the unsafe access,
but its new wait for Loaded-time source assignment failed in the 60-case follow-up. The missing
assignment was traced to registering legacy Loaded after attachment: the old internal Loaded
subscription armed legacy delivery at entry, whereas the migrated internal Loaded2 subscription
queues the separate notification. Following the requested test policy, this existing test now
subscribes to Loaded2 when ControlsUseLoaded2 is enabled and Loaded otherwise, preserving the
post-attachment registration scenario and matching unsubscription to the selected event. The
assignment wait, subsequent layout, realization checks, and ClosedCompact assertion remain.
The updated managed test project built successfully. Its isolated VM run passed with the
conditional hookup and the original post-attachment subscription scenario.

Two Breadcrumb dropdown-template tests raised asynchronous `NullReferenceException` from legacy
Loaded callbacks: `VerifyDropdownItemTemplate` and `VerifyDropdownItemTemplateWithNoControl`.
The callbacks cast dropdown `BreadcrumbBarItem` containers to `TextBlock`, producing null, and
the tests did not wait for those late callbacks. The tests now inspect rendered template text after
the existing common idle wait, retain their foreground assertions, and also verify bound text.
No Breadcrumb product change or gate-specific test branch was added; both corrected methods passed
in the 58-case fixed-build run.

Two additional dumps (`3804` and `15108`) assert in `CImageSource::SetBitmapState` during asynchronous
decode completion. Dump `14240` records recursive unhandled-exception reporting ending in a test-helper
stack overflow; the first reported error is `E_FAIL` on an inking background thread. These paths
remain unclassified pending isolated reruns; neither stacks nor a passing per-method result prove
that the corresponding process remained healthy after the method returned.

Two existing x:Load weak-reference assertions execute inside the realization/removal UI callback,
before a frame drain. `PendingLifecycleEvent` deliberately retains its sender and pegs the peer until
delivery. Gate-enabled weak-expiration checks now occur after one idle drain, while legacy immediate
checks and materialization/identity assertions remain. Both corrected methods passed in the 60-case
follow-up; all original 50 focused methods passed again. That run finished with 59 passed and only
the NavigationView assignment-wait failure described above.

A native-debugger reproduction of `ChangeZoomFactorOfVSP` captured the original assertion at
`CDependencyObject::OnManagedPeerCreated`, `depends.cpp:2489`, not a viewport-size assertion.
The stateless native TextBlock had a freed previous peer and managed-tree participation enabled.
`QueueLifecycleEvent` used `PegManagedPeer`, which permanently enables participation even for
senders without lifecycle subscribers. A correction uses reference-counted peer retention through
`TryEnsureManagedPeer` without that state promotion. The full build passed in 5m30. A six-method
VM run passed both VSP zoom variants, ItemsView's AlternateLayoutPathsWithSizeArrays, and both
sender-retention contract tests. The remaining failure is the existing legacy Popup add/remove
ordering test; its U-before-L assertion remains unchanged and is still under investigation.

The next broad follow-up selected 282 distinct methods: all 104 original failures and three blocked
methods, 53 additional focused/targeted checks, and 122 additional ContentDialog/TitleBar matches
after overlap removal. It completed 128 methods (109 passed, 19 failed) before test-host shutdown
stalled; the remaining 154 methods did not run. The preserved full dump shows the foundation test
DLL unloading through the static destructor for MediaHelperMPE::s_CurrentPlaybackItem into
Media Foundation shutdown. The last reported AccessKeys test had already passed. This does not
establish migration causality. The log and dump were preserved and the VM restarted. After the
isolated NavigationView pass, the remaining 153 methods were run separately. That continuation
was paused after 52 exact results (26 passed, 24 failed, two blocked) because successive interaction
tests were timing out against the same busy app. Together with the first 128 results and the
isolated NavigationView pass, 181 of the 282 distinct methods have results: 136 passed, 43 failed,
two blocked, with 101 not yet completed. This is partial coverage across interrupted runs, not a
clean suite result. The monitor detects five minutes without test-result or log progress, but
repeated two-minute test timeouts can still advance its counters while the app remains unusable.

The first 38 failures received a parallel, exact-method source/log triage. Seventeen of the first
19 are rendering/tree comparisons; their baseline status remains unproved. Two metadata tests
fail during reflection dependency resolution before their policy assertions: the required
Microsoft.Web.WebView2.Core.Projection assembly exists under the unpackaged app, but is not staged
beside the reflected assembly or at the test root. Staging the existing matching projection at
the test root made both metadata methods pass, without changing their assertions. The payload
generator now includes that dependency so a normal refresh preserves the correction.

The ItemsView sequence is not four independent scenario failures. StartBringItemIntoView passed
visible scrolling assertions before an edit/idle timeout; the next three tests fail top-level
navigation before reaching their scenarios. A full app dump shows the busy UI thread in UIA
navigation through RepeaterAutomationPeer, destroying peer vectors and unregistering tracker
handles. The checked-build tracker implementation shrinks its vector on every removal. This is
not evidence of an infinite Loaded2 queue loop, and neither its migration causality nor the
actual realized-peer count has been established.

An isolated native mouse test succeeds at the top-left, top-right and bottom-left positions,
then fails at the bottom-right. Its requested coordinates are correct in the log; this does not
support a global all-zero input offset. The failure screenshot contains a Show Desktop tooltip
over the bottom-right target. A pointer-parking diagnostic did not observe the parking coordinate,
so it neither establishes nor excludes tooltip interception. No input helper or assertion was
changed. Temporary event-only diagnostics also establish that AppBar's Tap returns without an
observed Click/Opening/Opened, while the markup ContentDialog's second Opened succeeds and its
subsequent legacy Loaded wait times out. The dialog's legacy event contract still needs validation;
its wait has not been removed or replaced merely to make the test pass.

### Unchanged-main baseline failures (2026-12-23)

The comparison enlistment is `C:\gh-baseline`, built as amd64chk without source changes at
GitHub main commit `e054820941a625079c033fa95272e1951ccc9cb7`. It runs on `baseline-vm`.
This is a pinned baseline, not a moving main tip. Its managed test host targets .NET 10;
the modified L2U2 enlistment currently targets .NET 8, and starts from older source.

The baseline comparison completed **107 exact methods: 46 passed, 59 failed, 2 blocked**,
with no missing or duplicate method results. The first 43-method batch returned 12 passes
and 31 failures; the remaining 64-method batch completed the selection. All 107 are from the
original 282-method follow-up and cover every currently failed or blocked modified-build method.
The failures below were observed on the
unchanged baseline; failure details still need comparison before treating a matching L2U2
failure as the same issue. They may represent test, product, payload, or environment problems.
In particular, the two metadata methods already pass on L2U2 after its payload dependency fix;
that fix was intentionally not copied into the unchanged baseline.

Observed baseline failures (59 full test names, suitable for a follow-up selection):

```text
Microsoft::UI::Xaml::Tests::Controls::AppBar::AppBarIntegrationTests::CanOpenAndCloseUsingExpandButton
Microsoft::UI::Xaml::Tests::Controls::ComboBox::ComboBoxIntegrationTests::ValidateEditableComboBoxHasLightDismissLayer
Microsoft::UI::Xaml::Tests::Controls::ScrollViewer::ScrollViewerInListBoxTests::ChangeZoomFactorOfVSPWithPen
Microsoft::UI::Xaml::Tests::Foundation::Graphics::Image::SvgImageSourceTests::DocumentWidthHeight
Microsoft::UI::Xaml::Tests::Foundation::Graphics::Media::MediaCCTestsMPE::MediaPlayerElementWithCustomStyle
Microsoft::UI::Xaml::Tests::Foundation::Graphics::Media::MediaCCTestsMPE::MediaPlayerElementWithCustomRegion
Microsoft::UI::Xaml::Tests::Foundation::Graphics::Media::MediaCCTestsMPE::MediaPlayerElementWithLines
Microsoft::UI::Xaml::Tests::Foundation::Graphics::Media::MediaCCTestsMPE::MediaPlayerElementWithSubformatting
Microsoft::UI::Xaml::Tests::Foundation::Graphics::Media::MediaCCTestsMPE::MediaPlayerElementWithMultipleColors
Microsoft::UI::Xaml::Tests::Foundation::Graphics::Media::MediaCCTestsMPE::MediaPlayerElementWithOutline
Microsoft::UI::Xaml::Tests::Foundation::Graphics::ColorTextTests::BasicColorTest
Microsoft::UI::Xaml::Tests::Foundation::Graphics::ColorTextTests::PropertyChanges
Microsoft::UI::Xaml::Tests::Foundation::Graphics::RenderTargetBitmapTests::RasterizationScale
Microsoft::UI::Xaml::Tests::Foundation::Graphics::TextBlockTests::RenderFastPathTextBlocksWUCFull
Microsoft::UI::Xaml::Tests::Foundation::Graphics::TextBlockTests::TestTextBlockLineStackingStrategies
Microsoft::UI::Xaml::Tests::Foundation::Input::Pointer::BasicPointerTests::CanLeftMouseClick
Microsoft::UI::Xaml::Tests::Foundation::Shell::ThemingTests::LightDarkThemeChangeDetected
Microsoft::UI::Xaml::Tests::Foundation::Text::TextBoxKeyInputTests::FamilyEmoji
Microsoft::UI::Xaml::Tests::Foundation::Text::TextBoxKeyInputTests::DetectiveEmoji
Microsoft::UI::Xaml::Tests::Framework::Lifetime::LoadUnloadTests::VerifyEventOrderingForPopupAddAndRemove
Microsoft.UI.Xaml.Tests.Controls.TextEditingTests.TextControlPropertyAndMethodTests
Microsoft.UI.Xaml.Tests.Controls.TextEditingTests.DoRichEditBoxControlAcceptReturnTests
Microsoft.UI.Xaml.Tests.Controls.TextEditingTests.ProgrammaticRichEditBoxContentTests
Microsoft.UI.Xaml.Tests.Foundation.Graphics.Media.MediaPlayerElementTests.CanZoomInVideo
Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.PrivateMetaDataTests.PrivateNamespacesTest
Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.PrivateMetaDataTests.PrivateAPIContractTest
Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.ItemsViewTestsWithInputHelper.StartBringItemIntoView
Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.ItemsViewTestsWithInputHelper.BringFocusedItemIntoView
Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.ItemsViewTestsWithInputHelper.ClickedItemBroughtIntoView
Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.ItemsViewTestsWithInputHelper.VerifyItemCollectionTransitionProviderAnimations
Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.ItemsViewTestsWithInputHelper.UseLinedFlowLayoutWithoutMinWidth
Microsoft::UI::Xaml::Tests::Enterprise::CalendarView::CalendarViewIntegrationTests::CanChangeYearCalendarIdentifier
Microsoft.UI.Xaml.Tests.Foundation.Graphics.Media.MPEAndMTCIntegrationTests.ZoomButtonTest
Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.SwipeControlTests.AdditionalGridDoesntOverExtendHorizontal
Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.CommonStylesTests.RunCompactTests
Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.CommonStylesTests.MenuFlyoutItemSizeTest
Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.WebView2Tests.MoveTest
Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.AnnotatedScrollBarInteractionTests.CollidingLabelsAreRemoved
Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.NavigationViewTests.CommonTests.VerifyExpandCollapseFunctionality
Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.NavigationViewTests.VerifyVisualTree_OptimizedStyles
Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.NavigationViewTests.VerifyVisualTree_OldStyles#metadataSet0
Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.NavigationViewTests.VerifyHeaderContentMarginOnTopNav
Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.NavigationViewTests.VerifyHeaderContentMarginOnMinimalNav
Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.PersonPictureTests.VerifyPersonPictureVisualTree
Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TreeViewTests.VerifyVisualTree
Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.CommonStylesApiTests.VerifyVisualTreeForControlsInCommonStyles
Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.CommonStylesApiTests.VerifyVisualTreeForCommandBarCornerRadius
Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.CommonStylesApiTests.VerifyVisualTreeForCommandBarOverflowMenu
Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.CommonStylesVisualTreeTestSamples.VerifyVisualTreeForAppBarAndAppBarToggleButton
Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.CommonStylesVisualTreeTestSamples.VerifyVisualTreeExampleWithCustomerFilter
Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.ComboBoxTests.VerifyVisualTree
Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.FlowLayoutTests.ValidateResizingFirstItemResizesOtherItemsInGridLayout
Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.FlowLayoutTests.ValidateDefaultWidthForGridLayoutItemsIsBasedOnFirstItem
Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.FlowLayoutTests.ValidateDefaultHeightForGridLayoutItemsIsBasedOnFirstItem
Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.FlowLayoutTests.ValidateDefaultSizeForGridLayoutItemsIsBasedOnFirstItem
Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.FlowLayoutTests.ValidateAdaptabilityWhenChangingFirstElementWidthForGridLayout
Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.FlowLayoutTests.ValidateAdaptabilityWhenChangingFirstElementHeightForGridLayout
Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.FlowLayoutTests.ValidateAdaptabilityWhenChangingFirstElementSizeForGridLayout
Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.FlowLayoutTests.ValidateFlowLayout
```

Of the pre-alignment modified build's 67 failures, **55 also failed baseline and 12 passed baseline**;
none await a baseline result. Both modified-build blocked methods are also blocked on baseline:
`WindowLoseFocusTest::LoseFocusVisualsOnControlWhenWindowLosesFocus` and
`WindowLoseFocusTest::LoseFocusVisualsOnHyperlinkWhenWindowLosesFocus`. A matching failed status
alone does not establish a matching failure signature.

The following 12 methods passed baseline but failed on the pre-alignment modified build. These were priority
comparison candidates, not proven L2U2 regressions: source-version differences, failure details,
and test-order/environment effects still need analysis. In particular, the pinned main commit
contains a ComboBox placeholder foreground race fix absent from the older branch base.
It also fixes `VisualStatesHelperUnitTests.cpp`'s `ValidateStates`: initialize varargs from
`firstState`, check that first expected state, and compare string contents rather than pointers.
The older modified-build fixture still uses the incorrect varargs initialization and pointer
comparison. These source differences should come across with the requested baseline alignment,
not be mistaken for demonstrated lifecycle regressions.
The completed native comparison also identifies main commit
`4d8364637940136507a44654f1e558f98764dabb` (#13305), an exact-test Hyperlink fix that
adds cache invalidation and PointerMoved synchronization and updates the matching expectation.
Main's expected blue equals the blue observed on the older modified build. The LTE case also
has a separate main entrance-transition change (#13041), although its observed solid-to-effect
brush difference remains unexplained. Flyout, LTE, and the parent-owned XamlDiagnostics case
share that material substitution; capture the actual brush/material policy before blaming
lifecycle delivery. High-contrast selection still needs its resolved accent expectation checked.

The native investigation also established that XML variable substitutions happen in memory,
while the human-readable diff reopens the original files (`VerificationComparer.cpp:129-180`).
A visible placeholder in that diff does not prove failed expansion. Preserve the assertions
and compare resolved expected values instead of accepting new masters or increasing tolerance.

A direct comparison of all twelve test bodies between pre-merge `d8bbb6947` and baseline
`e05482094` finds five changed bodies: Hyperlink, the VisualStates helper unit test, ComboBox,
and both CommonStyles ListView tests. Main includes `c105becc2` (#12846), explicitly titled
"CommonStylesTests: avoid 5-minute timeouts in ListView focus-entry tests". The two ListView
methods now own one test-page setup across their configuration loops instead of opening and
disposing a page inside each helper invocation; the helper explicitly resets both checkboxes.
That change is directly relevant to the observed back-navigation/disposal timeout; both methods
passed the aligned run recorded below, without isolating which incoming change resolved it.
The other seven method bodies are unchanged;
LTE and XamlDiagnostics nevertheless have changed master expectations. The XamlDiagnostics
change removes a transparent icon visual from all four masters, not the observed material-brush
substitution. In total, seven candidates have changed method bodies and/or master files.
The detailed exact-body comparison is
preserved in session artifact `l2u2-priority12-test-source-comparison.json`.

```text
Microsoft::UI::Xaml::Tests::Controls::ContentDialog::ContentDialogAutomationIntegrationTests::DoesAutomationNameUpdateWithInMarkupDialogs
Microsoft::UI::Xaml::Tests::Controls::Flyout::FlyoutIntegrationTests::ValidateThemeChangeWhileOpen
Microsoft::UI::Xaml::Tests::Foundation::Graphics::LTETests::GridViewEntranceInFlyoutEntranceWUC
Microsoft::UI::Xaml::Tests::Foundation::Graphics::HighContrastAdjustmentTests::VerifySelectedTextBoxDCompTree
Microsoft::UI::Xaml::Tests::Foundation::Text::HyperlinkInTextTests::ValidateHyperlinkInTextWithoutPointerOverUnderline
Microsoft::UI::Xaml::Tests::Tools::XamlDiagnostics::ElementStateChangedTests::VerifyStateChangeWhenNotInTree
Windows::UI::Xaml::Tests::Enterprise::VisualStatesHelper::VisualStatesHelperUnitTests::ValidateGetValidVisualStatesListViewBaseItem
Microsoft.UI.Xaml.Tests.Controls.ComboBoxTests.VerifyComboBoxPlaceholderForegroundHC
Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.CommonStylesTests.ListViewTabEntryTargetsSelectedItemWithoutScrollingNeighbor
Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.CommonStylesTests.ListViewFocusEntryStillPadsHiddenSelectedItem
Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.NavigationViewTests.VerifyAutoSuggestBoxCanBeClearedByVisualStateSetter
Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.EffectiveViewportTests.CanBringIntoViewElements
```

Four earlier candidates subsequently passed in a fresh-app L2U2 rerun with no source changes:
`UseLinedFlowLayoutWithoutLineHeight`, `InsertAndRemoveItems`, `BasicInteractionTest`, and
`ControlSizing`. All four exact names were selected and all four passed, with no failures,
blocked, skipped, or unrun cases. Their earlier failures occurred in the interrupted busy-app
sequence and are not independently reproduced migration regressions. These four latest results
are passes and they are no longer in the priority failure list above.

The two CommonStyles ListView priority methods were also rerun with a fresh app; both timed
out again. The first reached its selected-item/focus and zero-scroll checks before stalling
at back navigation, so this is not cleared by the four unrelated fresh-app passes. The second
also reached assertions and disposal, but shares the same app sequence and is not yet a
separately isolated reproduction. A full dump of the leftover app was captured before stopping
only that verified owned process. Source/log tracing locates the boundary at
`TestSetupHelper.Dispose` -> `Application.GoBack` -> `__GoBackInvoker` -> the test frame's
`GoBack`; UIA traversal versus lifecycle-drain/teardown remains under investigation.

The additional Repeater priority failure is specifically the root's legacy `Loaded` wait at
`EffectiveViewportScrollViewerTests.cs:432`, after assigning `Content`, before the bring-into-view
scenario starts. Baseline uses the same late legacy subscription. This is a selected-lifecycle
readiness candidate, not evidence that the scrolling assertion failed. The additional
NavigationView candidate reports a `0xC000027B` stowed-exception crash in `CoreMessagingXP.dll`;
its underlying exception still needs identification.

Managed-dump inspection identifies the NavigationView stowed exception as
`System.Runtime.InteropServices.SEHException` (`E_FAIL`), thrown through
`IUIElementMethods.UpdateLayout` in the test's initial UI-thread setup callback. This is before
the later visual-state setter checks, not a reported failed setter assertion. The original
native exception context is not preserved by that managed wrapper and still needs a
first-chance reproduction.

The first fresh ListView app dump was captured after TAEF had terminated both test hosts;
its main UI thread is idle in the desktop message loop, so it does not establish the active
stall's stack. A subsequent high-log run advanced through one back navigation and into a
second configuration, then reported UIA invocation error `0x80040201`. The debugger capture
overlapped that period; this diagnostic run cannot cleanly distinguish the original failure
from debugger-pause effects. Neither snapshot establishes a lifecycle queue loop.

The baseline also stalled after 22 completed methods during foundation test-DLL unload.
Its preserved dump shows the test thread in `MFShutdown` / `RtwqShutdown` beneath the DLL's
CRT exit handlers, matching the shutdown-wait pattern previously seen on the modified build.
The last reported test had passed. After preserving the partial log and full dump, only the
verified stalled test-host process was terminated; the runner created fresh hosts and advanced.
This hang therefore does not require the L2U2 changes.

The modified build's 282-method follow-up has exact-name coverage with no missing or
duplicate methods. Its latest outcomes are **213 passed, 67 failed, 2 blocked**, including
the two repaired metadata results and the four fresh-app passes (previously 209/71/2).
Baseline failures with matching failure signatures are lower-priority follow-ups,
not evidence that every failure with the same test name has the same cause. The pinned-baseline
alignment and focused priority/conflict validation are recorded below. Matching baseline failures
remain deferred. Do not run the full runtime suite for this work.

### Pinned baseline source alignment

The requested source alignment was initially merged locally as `07961caaf` on
`user/gegao18/L2U2-4`, incorporating exactly baseline commit
`e054820941a625079c033fa95272e1951ccc9cb7`, not moving GitHub main. The 213/67/2
results above describe the pre-alignment binaries; they are not results for the new build.
All 34 original committed regression-test bodies were verified unchanged during the merge.
The uncommitted migration was preserved separately, restored, and left unstaged; `.vscode`
was excluded from the preservation operation and left untouched. Nothing was pushed.

At the user's request, that merge was subsequently replaced by a linear rebase onto the same
pinned baseline. The ten L2U2 commits now follow `e05482094` directly, with branch HEAD
`b13006ac6`; the merge commit is no longer in this branch's history. The resulting committed
tree is identical to `07961caaf`, and all 133 preserved working-tree files were restored
byte-for-byte before this status update. The validated code and test results below therefore
remain applicable; no build or VM rerun was needed for this history-only change. The original
merge remains available on local recovery branch
`user/gegao18/L2U2-4-before-rebase-e054-20261223`; preservation stashes were retained.

Integration preserves main's optional-change bit and stable-event assignments, appending
the experimental lifecycle entries without collisions. It also retains main's TimePicker
and DatePicker activation cleanup, SystemBackdropElement theme/visual fixes, and new
Breadcrumb, NavigationViewItem, and InkToolbar lifecycle consumers on the selected event.
Removed TableView editing code was not resurrected. Temporary native timeout logging was
removed without changing the existing assertions. The remaining native and MUX copied
handlers were checked for missed incoming-main behavior changes.

A read-only VM settings comparison found both guests on OS `26737.1008`, with the same
Hyper-V video-driver version, transparency enabled, light app theme, high-contrast flags,
highlight color, and DWM accent value. This does not substitute for capturing the actual
brush policy or resolved comparison variables inside a failing test.

The first aligned rebuild stopped at `MRTResource.cpp` because the published resource header
in `BuildOutput\obj\amd64chk\dxaml\PublicHeaders` exposed MRT contract version 2,
while its generated source and the successful baseline expose version 3 (`IResourceCandidate2`).
The precompiled-header dependency trace confirmed it consumed that stale published copy.
Its newer timestamp caused the incremental copy target to skip the correct generated header.
Only the stale generated copy and generation stamp were invalidated; the existing MRT-header
generation project republished a header verified byte-identical to baseline. No product-code
workaround was made. The aligned amd64chk rebuild retry succeeded in 21 minutes 50 seconds.
The refreshed VM payload was deployed with forced prerun setup for the net10 test host.

#### Aligned focused validation results

All twelve priority candidates now have passing aligned-build results. The first exact-name
twelve-method run produced **10 passed, 2 failed**, with no blocked, skipped, missing, or duplicate
methods. Both CommonStyles ListView tests and the NavigationView initial-layout crash candidate
passed. The two remaining failures were test-readiness waits, not failed UIA or scrolling assertions:

- ContentDialog's helper unconditionally waited for another `Loaded` on the dialog during its
  second opening. In-markup placement keeps the dialog attached and transplants only its layout
  root into the popup (`ContentDialog_Partial.cpp`, `HostDialogWithinPopup`). The helper now checks
  current attachment through `IsLoaded2` before `ShowAsync` and requires a new `Loaded` only for
  a detached dialog. It still waits for `Opened` and transition/layout idle in both cases.
- Repeater's `CanBringIntoViewElements` subscribed to the root's `Loaded` after assigning `Content`.
  The subscription now precedes attachment; the existing loaded wait and all scrolling, offset,
  and realized-range assertions are unchanged.

The native Controls test DLL and managed MUXControlsTestApp were rebuilt successfully. A fresh
payload update then ran only these two candidates plus ContentDialog `VerifyDefaultAutomationName`
as detached-dialog coverage: **3 passed, 0 failed**. An initial deploy encountered the completed
conflict run's leftover app holding its DLL; only that verified payload-owned app was stopped
before the successful deploy/retry. No product-code or master workaround was needed for these
two readiness fixes, and the original 34 committed regression-test bodies remain unchanged.

The five focused merge-conflict regression checks also passed: Breadcrumb, NavigationView,
NumberBox, SystemBackdropElement, and TableView. Thus the latest focused results are **12/12
priority candidates passed, 5/5 conflict checks passed**, plus the additional detached-dialog
check. The twelve latest results combine the first aligned run's ten passes with the two passing
readiness reruns; all twelve were not redundantly rerun after these test-only corrections.

Raw per-method evidence and exact-name coverage are preserved in session artifacts
`l2u2-aligned-main-priority12-raw.log`, `l2u2-aligned-main-conflict5-raw.log`, and
`l2u2-aligned-main-readiness3-raw.log`; the consolidated current priority map is
`l2u2-aligned-main-priority12-final-results.json`.
The full suite and the complete 282-method selection were not rerun. The earlier **213/67/2**
totals remain pre-alignment historical results, not a new whole-selection measurement; the
baseline-failure list above is retained for lower-priority follow-up.

### Existing-test readiness audit

#### Unchanged-test baseline stability and scope separation

At the user's request, existing-test fragility fixes are separate from the controls migration.
The six test-file adjustments (Breadcrumb, NavigationView, TitleBar, Repeater, ContentDialog,
and ElementDeferralTests) were preserved in session artifact
`l2u2-test-adjustments-separate.patch` and removed from the migration worktree. Test-host
configuration that enables the lifecycle gate remains separate from those test-body changes.

The unchanged pinned-baseline build ran the eight relevant methods ten times each using
TAEF loop mode: **80 passed, 0 failed, 0 blocked, 0 skipped**, with exact-name coverage.
This includes both Breadcrumb methods, the TitleBar window-close test, NavigationView's
closed-compact visual-state test, Repeater bring-into-view, both x:Load release tests, and
ContentDialog in-markup reopening. The baseline worktree remained clean. Evidence is in
`l2u2-baseline-stability8-raw.log` and `l2u2-baseline-stability8-results.json`.
Ten successful executions are bounded stability evidence, not proof against all flakiness;
in particular they do not prove an unawaited callback's assertions executed.

The same unchanged tests are being rebuilt for comparison against the L2U2 runtime with
its gate enabled. The earlier passing results with readiness-adjusted tests above are
historical and must not be reported as current unchanged-test comparison results.

The follow-up source audit includes managed/native hooks, unqualified C# constructor hooks,
safe native event wrappers, and XAML-wired Loaded callbacks. Apart from the NavigationView
conditional hookup and the two validated readiness corrections recorded above, these findings
remain recommendations, not additional runtime-proven failures.

ControlStateViewer forces preview visual states from legacy Loaded, but migrated ButtonBase
initialization subsequently updates those states in Loaded2. Its preview hook should follow the
selected event. CommandBarFlyoutPage's dynamic-overflow-width fallback also subscribes after
attachment and should register/remove the selected event consistently. AnnotatedScrollBar's
late repeater hook, TableView's secondary-thread lifetime setup, and Repeater readiness callbacks
need more careful validation: some run during another legacy Loaded dispatch or before activation.

Managed ItemsPresenter/ListView readiness helpers contain additional post-attachment subscriptions.
Native TreeHelper::AddElementIntoLivetree and PanelsHelper::AddItemsControlWithPanel wait only for
legacy Loaded without a following idle boundary. These are candidates for an effective-lifecycle
barrier, not a reason to mechanically replace every Loaded subscription. Pivot header setup needs
its child ScrollViewer initialization completed; changing only the parent event does not prove that.

Keep explicit legacy Loaded/Unloaded order/count tests, startup ScrollIntoView calls, and reparenting
stress unchanged. Register-before-attachment plus idle already provides suitable synchronization in
many helpers. The corrected Breadcrumb tests keep their settled functional assertions, and all 34
new common functional regressions remain unchanged.

## Supporting evidence and earlier design exploration

The following sections preserve the detailed investigation. Statements about changing the legacy
events or trying inline delivery are historical alternatives, not changes to the current additive
Loaded2/Unloaded2 proposal. New-event delivery is post-layout/pre-render; IsInitialized and inline
delivery are separate experiments. Only the AutoSuggestBox case below records a runtime reproduction.

## Control subscriber and compatibility audit (2026-11-19)

This section records a static source investigation of production code in `dxaml\xcp`, `dxaml\phone`, and
`controls\dev`, including subscriptions to template parts, ancestors, targets, and host elements. Tests, samples,
and generated API event declarations are not counted as control consumers. Source presence does not imply that
every consumer ships in every configuration. TableView consumers are listed separately because they belong to
the adjacent Tabular controls DLL.

The subscriber tables identify dependencies and compatibility risks, not experimentally confirmed failures of
a proposed change. A later focused AutoSuggestBox reproduction is recorded below. No product implementation
change was made as part of this investigation.

### Summary

The events are used as several different contracts, rather than as one consistently paired state machine:

* `Loading` is a pre-template measurement hook and an initialization trigger for compiler-generated `x:Bind`.
* `Loaded` commonly means that templates, bindings, layout, and host relationships are ready to inspect or use.
  Handlers discover parts, set focus, synchronize selection, connect composition resources, and resume deferred work.
* `Unloaded` is not just resource cleanup. Handlers also close popups, complete async operations, advance flyout
  state machines, cancel interactions, maintain group membership, and balance registration counts.

Here, "Loaded is synchronous" means that handlers run synchronously at the delivery point during tick, not that
they run synchronously with the original tree insertion. That distinction reconciles the terminology used above
with comments in controls and issue discussions.

### Loading consumers

No direct production control subscriptions to `FrameworkElement.Loading` were found in the audited MUX and MUXC
runtime source. However, compiler-generated `x:Bind` code is a major consumer:

* For FrameworkElement file roots, the compiler subscribes to `Loading` and calls `Bindings.Initialize()`.
* `Initialize()` performs the initial binding update unless the bindings are already initialized.
* The generated C# and C++/WinRT paths both use this mechanism. Window roots use a different activation path;
  this is not a claim that every binding universe initializes from `Loading`.

Sources: [C# subscription][cs-loading-subscription], [C# handler][cs-loading-handler],
[C# initialization][cs-binding-initialization], [C++/WinRT initialization and handler][cpp-loading-handler].

Currently, [`MeasureCore` raises Loading before applying the template][measure-loading].
Changing when it fires can therefore change when initial binding evaluation, getters, converters, and bound
property assignments execute. Raising it for collapsed elements would initialize bindings that currently wait
until measurement, unless another initialization path has already run.

### MUX subscriber inventory

`L` means `Loaded`; `U` means `Unloaded`. Events may be subscribed on the control itself or on its parts.
Inherited subscriptions also affect derived controls.

| Controls or support code | Events | Handler behavior |
| --- | --- | --- |
| ButtonBase, ListBox, ListBoxItem, ComboBoxItem, ListViewBaseItem | L | Refresh visual states without transitions. Representative: [ButtonBase][button-loaded]. |
| Page, MenuFlyoutPresenter, WindowChrome | L; Page also U | Establish or repair initial focus; Page can notify accessibility clients and removes a layout-bounds callback on unload. [Page][page-loaded], [MenuFlyoutPresenter][menu-presenter-loaded], [WindowChrome][window-chrome-loaded]. |
| AppBar, SplitView | L/U | Set up host/layout subscriptions, registration, focus, overlays, and dismiss layers. Unload tears down overlays/dismiss layers and registrations. [AppBar][appbar-loaded], [SplitView][splitview-loaded]. |
| AutoSuggestBox | L/U | Child Loaded locates the query button, attaches Click, sets its accessibility name, and sizes/positions suggestions. Unloaded removes query-button subscriptions or overlay state, with active/live-tree guards. [Part handlers][autosuggest-parts], [control unload][autosuggest-unloaded]. |
| ComboBox, CommandBar | L/U | Part Loaded realizes/scrolls selection, discovers nested parts, hooks keyboard handling, and sets focus. Unloaded closes dropdown/overflow; CommandBar also restores compact mode. [ComboBox unload][combobox-unloaded], [ComboBox part Loaded][combobox-part-loaded], [CommandBar unload][commandbar-unloaded], [CommandBar part Loaded][commandbar-part-loaded]. |
| ContentDialog, FlyoutBase, ApplicationBarService | L/U | Lifecycle orchestration: focus/position/open notifications on Loaded; close completion, async completion, staged-flyout opening, or popup lifetime management on Unloaded. [ContentDialog][dialog-unloaded], [FlyoutBase][flyout-unloaded], [ApplicationBarService][appbar-service-subscription]. |
| ItemsPresenter | L/U | Find the owning ScrollViewer, attach viewport subscriptions, and delay-load the footer. Unload detaches subscriptions. Loaded first removes any old subscription because Unloaded can be missing. [Handlers][items-presenter-loaded]. |
| ListViewBase, ModernCollectionBasePanel | L and/or U | Resume phased work and deferred scroll commands on Loaded. Panel unload detaches components, removes sticky headers, and invalidates measure. [ListViewBase][listview-loaded], [panel unload][panel-unloaded], [component cleanup][panel-detach]. |
| ScrollViewer, ScrollContentPresenter | L/U | ScrollViewer maintains its own loaded flag and synchronizes DirectManipulation transforms after viewport sizing; unload resets input/indicator state. ScrollContentPresenter unparents headers on unload. [ScrollViewer][scrollviewer-loaded], [ScrollContentPresenter][scroll-content-unloaded]. |
| Popup, MediaTransportControls, TimePicker | L | Position popup; update progress UI and discover/measure CommandBar parts; subscribe to host-window activation. [Popup][popup-child-loaded], [media progress][media-root-loaded], [media CommandBar][media-commandbar-loaded], [TimePicker][timepicker-loaded]. |
| MenuFlyoutItem, CascadingMenuHelper | L | Clear menu interaction state flags. [MenuFlyoutItem][menu-item-loaded], [CascadingMenuHelper][cascading-menu-loaded]. |
| Hub, HubSection | L/U | Maintain loaded flags; process deferred/default-section scrolling and focus; update header styling. [Hub][hub-panel-loaded], [HubSection][hub-section-loaded]. |
| Pivot and slide-in support | L/U | Synchronize parallax after ScrollViewer load, complete animations on unload, and register/unregister slide-in elements with their parent PivotItem. [Pivot load][pivot-loaded], [Pivot unload][pivot-unloaded], [slide-in handlers][pivot-slide-in]. |

Additional framework-wide consumers:

* ElementName binding resolution can retry on Loaded, then disconnect that handler:
  [`BindingExpression::TargetLoaded`][element-name-loaded].
* FrameworkElement uses Unloaded to cancel an open automatic tooltip:
  [`FrameworkElement::OnUnloaded`][tooltip-unloaded].
* `EventTrigger` supports `FrameworkElement.Loaded`:
  [event trigger implementation][event-trigger].

### MUXC subscriber inventory

| Controls or support code | Events | Handler behavior |
| --- | --- | --- |
| AnimatedIcon, ProgressRing, NumberBox, TabViewItem | L | Apply inherited/bound icon state and fallback; refresh animation/VSM state, spin-button placement, or tab separators. AnimatedIcon explicitly waits for bound properties. [AnimatedIcon][animated-icon-loaded], [ProgressRing][progress-ring-loaded], [NumberBox][numberbox-loaded], [TabViewItem][tab-item-loaded]. |
| BreadcrumbBar, BreadcrumbBarItem, AutoSuggestBoxHelper, TwoPaneView | L | Refresh repeater items; discover/configure child parts; attach Click/popup handlers; adjust nested ScrollContentPresenter behavior. [BreadcrumbBar][breadcrumb-loaded], [BreadcrumbBarItem][breadcrumb-item-loaded], [AutoSuggestBoxHelper][autosuggest-helper-loaded], [TwoPaneView][two-pane-loaded]. |
| RadioButtons, SelectorBar, NavigationView's repeaters | L | Reconcile initial selection with realized containers/selection models and update selection animation. [RadioButtons][radio-buttons-loaded], [SelectorBar][selectorbar-loaded], [NavigationView repeaters][navigation-repeater-loaded]. |
| NavigationView, NavigationViewItemBase, NavigationViewItem, TabView | L/U or L | Establish/rebind ancestor and host relationships; title-bar subscriptions; deferred visual updates; tab content, tear-out registration, and nonclient regions. [NavigationView][navigation-lifecycle], [item base][navigation-item-base-loaded], [item][navigation-item-loaded], [TabView][tabview-lifecycle]. |
| CommandBarFlyoutCommandBar, TextCommandBarFlyout | L | Update command states/geometry, establish initial focus, connect backdrop, and invoke the proofing button to open its menu, sometimes after a delay. [CommandBar][commandbar-flyout-loaded], [proofing menu][proofing-loaded]. |
| AnimatedVisualPlayer, WebView2, InkCanvas, SystemBackdropElement | L/U | Attach/rebind composition and host resources, restore content, and disconnect/release on actual unload. Each has stale-event/current-state defenses, directly or through callees. [AnimatedVisualPlayer][animated-player-lifecycle], [WebView2][webview-lifecycle], [InkCanvas load][ink-loaded], [InkCanvas unload][ink-unloaded], [SystemBackdropElement][backdrop-lifecycle]. |
| ScrollPresenter, ItemsView | L/U | Initialize manipulation/scroll-controller plumbing after layout. On actual unload, interrupt pending operations, remove rendering callbacks, and clear navigation/bring-into-view state. Both guard unload with `!IsLoaded()`. [ScrollPresenter][scroll-presenter-lifecycle], [ItemsView][itemsview-lifecycle]. |
| ItemsRepeater | L/U | Maintain Loaded/Unloaded counters to recognize delayed unloads; reset scrollers and realization-window caches when appropriate. [Handlers][repeater-lifecycle]. |
| ParallaxView, ScrollInputHelper, pull-to-refresh ScrollViewer adapter, SwipeControl | L | Discover source/target relationships and initialize composition interactions. SwipeControl initializes once but closes on every reload, including recycling. [ParallaxView][parallax-loaded], [ScrollInputHelper][scroll-input-loaded], [refresh adapter][refresh-adapter-loaded], [SwipeControl][swipe-loaded]. |
| ColorPicker, ColorSpectrum, PersonPicture | U | Cancel outstanding bitmap generation/image reads. ColorSpectrum checks `!IsLoaded()`; ColorPicker and PersonPicture do not. [ColorSpectrum][spectrum-unloaded], [ColorPicker][colorpicker-unloaded], [PersonPicture][person-picture-unloaded]. |
| TeachingTip | U on itself/target; L on target | Close the tip when it or its target unloads; reposition when its target loads. [Close handler][teaching-tip-unloaded], [target Loaded][teaching-tip-loaded]. |
| RadioMenuFlyoutItem | L/U; submenu L | Restore/remove radio-group membership and update submenu checked visual state. [Lifecycle handlers][radio-menu-lifecycle], [submenu handler][radio-submenu-loaded]. |
| ScrollView, ResizeGripper | U | Reset indicators, bring-into-view work, rendering callbacks, and timers; cancel an active resize drag and release pointer capture. ResizeGripper guards against stale unloads. [ScrollView][scrollview-unloaded], [ResizeGripper][resize-unloaded]. |
| InkToolbar, AnnotatedScrollBar | U or L | InkToolbar flushes session telemetry on Unloaded. AnnotatedScrollBar's Loaded subscription is debug-only tracing. [InkToolbar][ink-toolbar-unloaded], [AnnotatedScrollBar][annotated-loaded]. |

Adjacent Tabular consumers:

* TableView uses Loaded/Unloaded to acquire/release source ownership, drain/restore its repeater, manage
  host/theme subscriptions, cancel pending work, and record telemetry. Its unload handler checks `IsLoaded()`
  to avoid tearing down a reparented live control. [Load][table-loaded], [unload][table-unloaded],
  [rows repeater reload][table-repeater-loaded].
* TableViewRow and TableViewColumnHeader use Loaded for geometry and visual states.
  Row Unloaded restores temporarily suppressed cell-content tab stops.
  [Row handlers][table-row-lifecycle], [column header][table-header-loaded].
* TableViewTextColumn uses editor Loaded to discover TextBox internals and refresh editing metrics.
  [Editor handler][table-editor-loaded].
* TableViewCellAutomationPeer uses Unloaded as one path to release a held pre-edit accessibility name.
  [Automation cleanup][table-peer-unloaded].

### Loaded scenario summary and initialization-signal coverage

The discussion now consolidates the observed Loaded buckets into two primary mechanisms:

1. **Correct control initialization:** finish the setup that depends on templates, bindings, realized children,
   and required initialization dependencies before dependent presentation/input.
2. **Entering/tree-context reconciliation:** connect to current owners, ancestors, roots, and hosts.
   Root/host attachment (original bucket 2) is a specialization of structural relationship reconciliation
   (bucket 3), not a separate fundamental mechanism. WebView2 is a concrete root/host example.
   This includes the scenario behind item 5 of the [Reactor wishlist][reactor-wishlist], independently of its proposed API.

**Earlier initialization exploration:** splitting dependency-complete initialization from attachment
remains useful, but is not part of the handwritten Loaded2/Unloaded2 contract. The initial naming
discussion considered retaining Loaded; the current proposal instead adds Loaded2/Unloaded2 and keeps
legacy behavior intact.

When continuing this design, start from **initialized versus entered**: required local/subtree readiness
belongs to IsInitialized/InitializedChanged; attachment/context reconciliation and per-entry actions
belong to the Loaded/entered mechanism. Controls doing both will need to coordinate both conditions.
The reporting/invalidation API, subtree enforcement, and treatment of owned popup/detached dependencies
remain open. This note records an investigation and candidate design, not an implemented product change.

**Contract already covered:** see the handwritten proposal's
[timing](loading-loaded-unloaded-events.md#timing---delayed-synchronous) and
[differences](loading-loaded-unloaded-events.md#differences-with-loaded--unloaded) sections.
New occurrences preserve live Enter/Leave order, including transient attachments; pending Loaded2
survives Leave. The additional queue-draining, frame-request, recipient-retention, IsLoaded integration,
and transition-gate work is tracked [above](#not-yet-covered-by-the-handwritten-proposal).

**U6 flyout handoff:** no further flyout-specific blocker was identified for delayed-sync delivery after
Popup.Close finishes. Presenter Unloaded raises the old flyout's Closed, clears the open-flyout slot, and
opens the staged successor. The tick policy must accommodate that successor's layout and Loaded before
rendering, preserving A.Closed -> B.Opening -> B.Loaded/Opened ordering. Deferred delivery lets the current
stage-after-Hide code finish staging, and avoids reopening the same popup while its old Close still has
it registered in the open-popup list.

**Independent stage-before-Hide experiment:** record B as staged before calling A.Hide.
If A.Closing requests C, the newer C should replace B instead of the older B request overwriting C after
Hide returns. If Hide fails or Closing is canceled, B should remain staged as the outstanding request;
that does not guarantee eventual opening if A never closes. Staging is a single latest-request-wins slot,
not a FIFO queue. This improvement is useful even with delayed-sync Unloaded, but is not required
for the new event pair: delayed completion lets the existing Hide-then-stage sequence finish first.

Preserving pending Loaded2 across Leave is a required
[primary-feature TODO](#primary-feature-todos), not an optional experiment.
The six items in the [experiment backlog](#experiment-backlog) remain pending. Inline Loaded-on-enter,
late Enter in Popup.Open, and coordinated end-of-Leave Unloaded/late child Leave in Popup.Close are
exploratory follow-ups, not prerequisites for the delayed-sync Unloaded first step. The current placement
of bookkeeping after child removal does not prove that all of it must remain there; any future reordering
must preserve actual removal-result, lifetime, animation, focus, and collection invariants.

**U6 ContentDialog reviewed:** its popup-child Unloaded reaches OnFinishedClosing, which clears Popup.Child,
raises Closed, restores temporary state, and completes ShowAsync after clearing the current-operation
pointer. The previously traced Child-clearing conflict concerns inline delivery inside Popup.Close;
it disappears with delivery after Close returns. Preserve final-departure timing and exactly-once
completion, including Closed-before-ShowAsync-completion ordering. No additional need for ordinary
dispatcher delivery was established. No lifecycle implementation changes or new experiment results
are recorded here.

**Delayed-sync reassessment:** the ContentDialog inline conflict likewise disappears after Close
returns. The [reassessment below](#delayed-sync-reassessment-2026-11-24) identifies the next concrete
compatibility work: post-layout unload can invalidate a reattached ItemsRepeater's scroller hookups,
zero a reattached ScrollPresenter's viewport, or cancel ColorSpectrum's newly started bitmap work.
Ordering notifications Unloaded-before-Loaded does not by itself order them before layout/property
initialization for the new attachment. These are control/checkpoint issues to resolve, not reasons to
retain ordinary dispatcher delivery or the old stale-event guards wholesale.

Track the known control-side changes in the [control adaptation checklist](#control-adaptation-checklist).
ItemsRepeater's reset already runs in today's Loaded recovery path; moving reset to ordered Unloaded
and requesting reconnection on Loaded does not inherently add another reset/measure cycle.

Buckets 4-6 and 8 describe actions driven by entry/exit, with initialization prerequisites where necessary.
For now, bucket 7 does not establish an independent need for Loaded: initial calculation, ongoing change
handling, and dependency-readiness recovery can cover it. This is a classification/design conclusion,
not an experimentally verified claim that every current Loaded handler can simply be deleted.

A "correct control initialization signal" here is a hypothetical contract, not an existing API or a proposal to
rename Loaded. It must cover the control's required dependency chain recursively, including completion of
dependency initialization handlers and relevant binding/template work. Delivery must finish before the first
dependent presentation/input, but need not be an inline callback from each `ApplyTemplate` call. Its contract
must define collapsed/deferred dependencies, externally supplied dependencies, late subscribers, and renewed
initialization after retemplating or dependency replacement. It cannot simply declare every descendant ready
when the parent's template objects have been created.

The remaining observed responsibilities are not all reducible to that signal:

| Observed Loaded responsibility | Examples | What a correct initialization signal would cover |
| --- | --- | --- |
| Dependency-complete control initialization | AutoSuggestBox query-button hookup; nested parts in CommandBar, MediaTransportControls, TabView, TwoPaneView; ParallaxView's external Source; child-state setup in NumberBox and BreadcrumbBarItem; refresh adapter's template-generated parent | The initialization work, if the necessary dependencies are included. These are nine identified control-level scenarios, not nine removable handlers or an exhaustive count. Initial binding, selection, and VSM setup can also fit here. |
| Root/host attachment and migration | [WebView2][webview-lifecycle], InkCanvas, SystemBackdropElement; host subscriptions in NavigationView and TabView | Only initial setup that happens to share this timing. A once-only signal does not report attachment to a different root/host. |
| Structural ownership/ancestor rebinding | [NavigationViewItemBase][navigation-item-base-loaded] finding its NavigationView; [ItemsPresenter][items-presenter-loaded] finding its ScrollViewer; Pivot slide-in registration | Initial discovery can fit. Moving between owners within the same root needs a relationship-change mechanism, not just initialization or root migration. |
| Per-presentation actions | Initial focus in Page, MenuFlyoutPresenter, ContentDialog and FlyoutBase; [FlyoutBase focus and Opened notification][flyout-presentation] | First-presentation readiness can fit, but focusing or reporting each subsequent presentation is a separate responsibility. |
| Interaction-state reset on reuse | [SwipeControl][swipe-loaded] initializes once but closes on every load, including recycling; menu handlers clear interaction flags | Initial state can fit. An already initialized, reused instance may still need a reset. |
| Restart deferred work that needs the control to be in the tree | [ListViewBase][listview-loaded] re-registers pending phased realization work; the worker gates phase advancement on live-tree membership rather than waiting for Unloaded to pause it | Tree presence is the execution policy for this work, not necessarily a fundamental inability to execute it off-tree. Restarting after a later detach/re-entry is not one-time initialization. Work deferred solely for template or layout readiness belongs under initialization or layout output instead. |
| Obtaining usable layout output | AutoSuggestBox suggestion placement, [Popup positioning][popup-child-loaded], ScrollViewer DirectManipulation setup, Pivot parallax; deferred scrolling in ListViewBase and Hub also overlaps initialization/layout readiness | Recursive template readiness alone does not provide measured/arranged sizes, positions, viewport/extents, or bounds in the needed coordinate space. However, initial calculation plus complete change notifications can maintain derived layout output; the audit below distinguishes missing invalidation from setup-order retries. These consumers do not establish that a separate Loaded-like layout signal is inherently necessary. |
| Restoring resources released while detached | [AnimatedVisualPlayer][animated-player-lifecycle] restores content; composition-backed controls reconnect resources | Initial creation can fit. Restoration depends on the separate release policy and attachment lifetime. Unloaded policy is not being redesigned here. |

These are responsibilities, not a prescription for eight new events. One handler can serve several rows, and
some rows may share a future signal. ItemsRepeater's Loaded/Unloaded counters are compatibility machinery,
not an additional user-facing scenario.

#### Proposed initialization API: scope, dependencies, and naming

The candidate public shape is **FrameworkElement.IsInitialized** plus an **InitializedChanged** event.
These are hypothetical APIs, not existing WinUI members or a finalized design.
The bool would be publicly read-only; individual controls would report their own readiness only after
their required initialization work and dependencies are complete. How controls report that state is not
specified here.

**FrameworkElement is the natural API owner, rather than Control.** Core template application already
lives at FrameworkElement. The public ApplyTemplate/Template/GetTemplateChild surface belongs to Control,
but ContentPresenter and ItemsPresenter derive directly from FrameworkElement and have specialized
template-application implementations. Non-templated elements can also have initialization work.
[Core application machinery][apply-template-order], [FrameworkElement hook declaration][initialization-api-base],
[Control public ApplyTemplate][control-public-apply-template],
[ContentPresenter inheritance][content-presenter-inheritance], [ItemsPresenter inheritance][items-presenter-inheritance].

Candidate state semantics:

* True means required local/subtree initialization is complete, including relevant setup performed by
  dependency initialization handlers. Merely constructing template objects does not establish that.
* Template replacement or replacement/invalidation of a required dependency can make readiness false
  again. Detachment/re-entry alone does not reset it; attachment is a separate mechanism.
* Change notifications are synchronous so dependent setup can finish before presentation/input.
  Consumers subscribe, then examine current readiness, accounting for dependencies already initialized.
* Each control is responsible for waiting for the descendants it actually needs. Readiness does not
  automatically require every visual descendant, including unrelated or unrealized collapsed content.

**Candidate cycle-prevention rule:** hard IsInitialized prerequisites are restricted to strict visual
descendants. Every hard edge then points downward in an acyclic tree; self, ancestor, and external hard
prerequisites are excluded. Reparenting/template changes require reevaluating those relationships.
The scope of owned popup/detached content remains to be defined: a strict visual-subtree rule excludes it.
With only independently managed bools and event subscriptions this is a convention; framework-enforced
cycle prevention would require explicit dependency registration/validation.

External references can instead be **soft readiness notifications**: attempt setup immediately and
subscribe to the external element's initialization changes to retry, without withholding the consumer's
own IsInitialized. This is the proposed treatment of ParallaxView.Source.

Today, [ScrollInputHelper first searches the Source's visual subtree][parallax-source-discovery] for a
ScrollViewer/ScrollPresenter. If discovery fails, it subscribes to Source.Loaded and retries on delivery;
it does not follow Source references recursively. Two ParallaxViews referencing each other therefore
do not prevent each other's Loaded notifications. Each can discover the other's actual scroll subtree,
if one exists, without waiting for the other's parallax hookup to finish.
Requiring both to wait for the other's complete IsInitialized would introduce a readiness deadlock.

While discovery is pending, ParallaxView still measures/arranges its child and does not disable, hide,
or suppress child input. If the scroll source is already discoverable, setup can run before Source.Loaded.
Otherwise the parallax effect waits: the source property set remains null, and prior parallax animations,
if any, are stopped with translation reset.
[Source availability][parallax-source-discovery], [animation fallback][parallax-no-source].
Thus the proposed initialization scope is not "every externally configured feature is operational."

**Naming conclusion: prefer IsInitialized over IsInteractable.** Dependency-complete setup covers input
behavior, appearance, layout, and accessibility. An initialized element can still be collapsed, disabled,
detached, or noninteractive by design. Conversely, some ordinary interaction remains possible before a
particular setup step finishes. "Interactable" would imply a different capability/state contract.

The other audited initialization consumers illustrate that breadth:

| Consumer and dependency | Setup once the dependency is available |
| --- | --- |
| [AutoSuggestBox -> TextBox][autosuggest-query-initialization] | Find QueryButton; attach its submission Click handler; configure icon and accessibility name. |
| [CommandBar -> overflow presenter][commandbar-part-loaded] | Find ItemsPresenter and intercept arrow keys to move focus instead of scrolling. The same handler also performs pending presentation-specific focus work. |
| [MediaTransportControls -> CommandBar][media-commandbar-loaded] | Find/configure internal buttons, hide inappropriate ones, and remeasure the command bar. |
| [TabView -> ListView -> ScrollViewer][tabview-child-initialization] | Initialize items/selection; discover presenters and scroll buttons; attach scrolling handlers and localized tooltips. |
| [TwoPaneView -> ScrollViewer][two-pane-loaded] | Find ScrollContentPresenter and configure its content-sizing behavior. |
| [NumberBox -> TextBox][numberbox-loaded] | Apply the child's visual state corresponding to spin-button placement. |
| [BreadcrumbBarItem -> Button][breadcrumb-item-loaded] | Attach Click behavior and configure ellipsis/last-item appearance. |
| [Refresh adapter -> ScrollViewer][refresh-adapter-loaded] | Obtain the template-generated content parent and create the composition interaction source used for pull-to-refresh. |

These are current Loaded consumers, not proof that their handlers all have identical hard prerequisites
or should be moved wholesale. For example, missing ASB setup breaks query-button submission, whereas
missing TwoPaneView setup affects sizing and missing NumberBox setup affects visual states.

Bucket 8 is principally resource-lifetime optimization driven by leave/entry, not another readiness
mechanism. AnimatedVisualPlayer's [unload path][animated-player-release] stops playback, removes
composition children, closes/releases the animated visual, and clears exposed state. Re-entry recreates
content from Source. This is destroy/recreate, not necessarily reconnecting the same objects; moving its
timing must deliberately preserve playback-completion, property-change, and source-callback semantics.

#### AutoSuggestBox: confirmed false-positive readiness

AutoSuggestBox's own template application obtains its TextBox, then waits for **TextBox.Loaded** to discover
the QueryButton inside the TextBox template and attach its Click handler. If that TextBox is collapsed before
its first measure, it can receive Loaded with no template visuals. The lookup finds no QueryButton. Revealing
the TextBox later creates the button but does not raise Loaded again, so the hookup remains missing.

The focused [native reproduction][autosuggest-readiness-test] confirmed this sequence on the local VM:

* Initially: TextBox Loading count 0, Loaded count 1, no visual children.
* After reveal: Loading count 1, Loaded still 1; QueryButton exists, but its query icon is missing.
* An injected mouse click reaches QueryButton.Click, but AutoSuggestBox.QuerySubmitted remains at 0.
* Removing/reinserting the same AutoSuggestBox raises another Loaded, configures the icon, and restores submission.

The test ran against the local amd64chk build on `ge-dev1-261003-Desktop`. It fails the intended
correct-behavior assertion (expected one submission after reveal, actual zero); this is a confirmed defect
reproduction, not a passing regression test or a product fix.

Collapsing only QueryButton is different: its object can already exist inside the applied TextBox template,
and attaching Click does not require the button's own template. `Loading` is not a replacement for the
TextBox dependency because it runs before template application. A post-template notification on TextBox
could support this particular lookup, but would not itself guarantee recursively initialized descendants.

#### Layout-output consumers: initial calculations and change coverage

This source inspection follows the four continuing-calculation examples in the layout-output bucket:
AutoSuggestBox, Popup, ScrollViewer, and Pivot. It does not remove Loaded handlers or claim experimentally
verified equivalence of a replacement.

**Timing correction:** SizeChanged and LayoutUpdated are not ordinary dispatcher-queued callbacks.
They can be deferred relative to a property assignment that invalidates layout, but the layout manager
[drains SizeChanged and invokes LayoutUpdated synchronously inside layout processing][layout-event-delivery],
before the frame is rendered. If those handlers dirty layout, the layout loop continues.
[LayoutUpdated dispatch visits all registered event sources][layout-updated-dispatch], rather than notifying
only the element whose bounds changed. There is therefore no inherent extra dispatcher-turn delay that
requires Loaded for these calculations.

| Consumer | Initial work and ongoing update path | Coverage and remaining Loaded responsibility |
| --- | --- | --- |
| AutoSuggestBox | SuggestionsContainer.Loaded updates suggestion position and size; Popup.Opened updates position. Item changes schedule a batched position/size update; candidate-window and input-pane paths also update placement. Its own SizeChanged updates suggestion width only. | **Incomplete invalidation.** The calculations consume root/monitor bounds, anchor position and height, and suggestion height/margins, but there is no general position/size refresh for changes to those inputs. Loaded is an initial calculation, not coverage for subsequent changes. |
| Popup using PlacementTarget and non-Auto DesiredPlacement | Opening subscribes to target.LayoutUpdated and child events, then immediately calculates placement. Target/placement/child replacement also recalculates. LayoutUpdated, child.SizeChanged on the open-time hookup, and child.Loaded call the same placement method. | **Ordinary layout-driven changes have a continuing update path**, including same-size target movement and child-size changes, because LayoutUpdated is global. Child.Loaded is another calculation, not the sole post-layout trigger. This is not a guarantee of tracking compositor-only motion or external display changes that do not cause layout. |
| ScrollViewer | IScrollInfo invalidation pushes offset/extent/viewport changes into DirectManipulation synchronously. Setting a manipulation handler immediately catches up its transform; live-tree entry also refreshes it. | **Ongoing numeric changes are handled, but setup ordering has an explicit retry.** Loaded forces another full transform synchronization because an earlier attempt may encounter a zero pixel viewport. Finding the numeric change paths does not establish that this retry can be deleted. |
| Pivot parallax | Header measurement/arrangement and the state machine update curve inputs and secondary-content relationships. Header/item changes invalidate layout; the input manager queues relationships when a manipulatable element or viewport is not ready and retries after viewport configuration. | **There is a continuing layout path and native readiness recovery.** ScrollViewer.Loaded requests another header arrange as an additional synchronization workaround. It does not itself calculate parallax immediately. No missing ordinary layout-input notification was established; necessity of this additional retry was not proven. |

**AutoSuggestBox's gaps are narrower and more concrete than "it needs layout."**
[UpdateSuggestionListPosition][autosuggest-position] reads the TextBox/internal ScrollViewer's location and
height, suggestion margin, and (for above placement) suggestion-container height.
[MaximizeSuggestionAreaWithoutInputPane][autosuggest-available-space] also reads available root/monitor
bounds and chooses above/below placement and available height.
[UpdateSuggestionListSize][autosuggest-size] copies the resulting height limit and the control's width.

However, [its SizeChanged handler][autosuggest-width-update] only copies width. The template-part hookups
do not subscribe to the TextBox/internal ScrollViewer's SizeChanged or the suggestion container's
SizeChanged. Its [LayoutUpdated handler][autosuggest-overlay-layout] exists only while the light-dismiss
overlay is active and only repositions layout-transition elements; it does not refresh these suggestion
calculations. Consequently, changes to the internal anchor's size/position or suggestion height without
a collection change have no general recalculation trigger. The same applies to available root height
when host dismissal policy leaves the popup open; root-size dismissal can instead end that presentation.
An unrelated later item/input-pane/candidate-window/opening notification can mask the missing
invalidation. These are source-identified coverage gaps, not additional reproduced visual defects.

The [default AutoSuggestBox template][autosuggest-popup-template] does not set Popup.PlacementTarget or
DesiredPlacement, so Popup's automatic-placement calculation is not an alternate implementation of
AutoSuggestBox's above/below and MaxHeight decisions.
[Item-change updates really are dispatcher-deferred][autosuggest-deferred-layout]: the source explicitly
avoids forcing layout before the inner ListView has processed the same collection notification.

**Popup's bounded result:** [opening follows subscribe-then-calculate][popup-placement-subscriptions].
The [placement calculation][popup-placement-calculation] consumes child size, target global bounds,
available window bounds, and flow direction; it skips placement while either child dimension is zero.
Its global layout subscription provides a catch-up after layout, including changes that do not raise
target.SizeChanged. The child-replacement branch currently attaches child.SizeChanged to inherited
FrameworkElement.OnSizeChanged rather than OnChildSizeChanged; that handler does not itself recalculate
placement. The global LayoutUpdated path still recalculates for the automatic-placement case, so this
wiring discrepancy alone does not prove a visible placement failure or a need for child.Loaded.

**ScrollViewer's ordering dependency:** ScrollContentPresenter
[VerifyScrollData][presenter-scroll-invalidation] directly calls its owner's InvalidateScrollInfoImpl when
viewport, extent, or coerced offsets differ. The owner
[updates viewport/configuration/alignment and transform state][scrollviewer-layout-invalidation] internally;
deferred public ViewChanged delivery is not the mechanism used to synchronize DirectManipulation.
[Installing the manipulation handler][scrollviewer-handler-catchup] also forces an immediate catch-up.
For logical-scrolling providers, [pixel viewport dimensions can come from provider ActualWidth/Height][scrollviewer-pixel-viewport],
not just IScrollInfo's advertised viewport. The [ZoomToRect path requires positive pixel dimensions][scrollviewer-zero-viewport].
[Loaded explicitly retries synchronization][scrollviewer-loaded] after an earlier zero-pixel-viewport
attempt. A replacement must handle that readiness boundary, rather than assuming an unchanged logical
viewport necessarily produces another notification.

**Pivot's ordering dependency:** [header Arrange calls the manager][pivot-header-layout], which reaches
the state machine and [sets parallax when no parent arrange is pending][pivot-header-state-machine].
[ApplyParallax explicitly requires measured header sizes before compositor submission][pivot-parallax-layout].
[SyncParallax only invalidates header arrange][pivot-parallax-invalidation]; that is what
[ScrollViewer.Loaded invokes][pivot-loaded]. There is also an
[explicit parent-arrange invalidation workaround][pivot-dm-readiness] for header layout preceding
DirectManipulation-container initialization.
[The input manager separately queues and retries relationships][secondary-relationship-readiness] when
native dependencies are absent, including a retry after adding a viewport configuration. These paths
establish ongoing layout updates and readiness recovery, not proof that every overlapping workaround is
necessary or removable.

Deferred scrolling in ListViewBase and Hub is a different shape of work: completing a pending command,
not maintaining a calculated value forever. [ListViewBase.Loaded executes the command selected for that defer point][listview-loaded];
[Hub.Panel.Loaded processes a deferred ScrollToSection request][hub-panel-loaded].
The [Hub StackPanel path sums section DesiredSize][hub-scroll-layout] when executing the command and
[clears the deferred request][hub-deferred-scroll] afterward. Repeating that scroll on every later size
change would impose a new persistent scroll-anchoring behavior, not merely keep a derived calculation current.

**Compatibility conclusion:** initial calculation plus complete dependency/change handling remains a
valid replacement model. AutoSuggestBox does not currently implement complete invalidation; ScrollViewer
and Pivot also need dependency-readiness/order handling, which can be distinct from numeric changes.
The source does not establish an inherent need for a one-time Loaded layout calculation, nor justify
wholesale removal of these existing Loaded callbacks.

#### Own-VSM refreshes: source-inspection results

Five audited MUX base/control types refresh their own visual states on Loaded. The investigation traced their
state inputs, earlier update paths, container preparation, template-binding refreshes, and VSM leave/re-entry
behavior. It did not remove handlers or experimentally test their removal.

| Type | Existing earlier state-update paths | What the inspection establishes |
| --- | --- | --- |
| ButtonBase | [OnApplyTemplate refreshes states][button-apply]; enabled, pressed, pointer and focus paths also refresh them. ChangeVisualState dispatches to the derived control. Command.CanExecute is explicitly refreshed on live entry after reconnecting its subscription. | Loaded is an additional transition-free replay, not the only initialization update. No ButtonBase-specific missed-update sequence was established that proves this replay necessary. Its inherited reach means inspecting Button alone cannot prove it redundant for all derived controls/templates. |
| ListBox | Enabled and focus changes refresh its CommonStates/FocusStates. Its inherited [Selector.OnApplyTemplate][selector-apply] and Control.OnApplyTemplate do not select those states. [Loaded performs that selection][listbox-loaded]. | There is a concrete initial-state responsibility: a state request before template creation can find no implementation root, and template application alone does not retry it. A correct initialization callback could supply that retry. The [current default ListBox template][listbox-default-template] has no own VSM groups, so this is not evidence of a visible defect in that template; custom/legacy templates with those groups are relevant. |
| ListBoxItem | [OnApplyTemplate selects states][listboxitem-apply]. [Selector container preparation][selector-prepare] sets its parent, reconciles selection, then explicitly refreshes states. Enabled, focus, pointer, visibility and parent selection-active paths also refresh them. | The early return when no parent Selector exists is not by itself proof that Loaded is required: both template-after-preparation and preparation-after-template have refresh paths. No unique remaining missed-update sequence was established. |
| ComboBoxItem | [OnApplyTemplate][comboboxitem-apply] explicitly applies its ContentPresenter's template before selecting its own states. Selector preparation also refreshes it; selected-state override methods refresh immediately. | A descendant-template ordering hazard is explicitly documented and mitigated here: later ContentPresenter initialization can reset VSM-written template-bound properties and change input-mode sizing. That proves a recursive initialization dependency, not that this additional Loaded replay is necessary. Its states also read the parent's current dropdown/input mode, so a replacement must not silently discard repeated-presentation behavior. |
| ListViewBaseItem | [OnApplyTemplate][listviewitem-apply] connects chrome and selects states. [Container preparation][listview-prepare] clears interaction state and batches a final refresh. Parent selection-mode/checkbox changes explicitly update visible and cached items; local enabled/focus/input paths also update states. | Ordinary preparation/recycling is not a demonstrated missing-refresh gap. Loaded supplies another replay of local and parent-dependent state; no unique remaining sequence was established that proves that replay necessary. |

Shared mechanisms explain why merely finding an earlier `UpdateVisualState` is insufficient proof of redundancy:

* [InvokeApplyTemplate][apply-template-order] refreshes the parent's template bindings, invokes OnApplyTemplate,
  then refreshes newly realized bindings. It has no unconditional final call to the control's ChangeVisualState.
  State triggers are initialized there, but do not replace control code selecting named states.
* A [ContentPresenter can later add implicit bindings][presenter-refresh] and call its templated parent's
  `RefreshTemplateBindings(All)`. An [ItemsPresenter has a related refresh path][items-presenter-refresh].
  The [ComboBoxItem comment and workaround][comboboxitem-apply] document the VSM overwrite consequence.
  This is concrete initialization-ordering evidence, but does not establish that every default template of
  the other controls experiences that overwrite or relies on Loaded to repair it.
* [GoToState with no implementation root does nothing][vsm-no-root]. Conversely,
  [requesting the same state with transitions disabled][vsm-same-state] is not necessarily a no-op:
  it snaps storyboards to their end and reevaluates applied setters, including binding expressions.
  Inspecting only current state names would miss these effects.
* [StateChangeSuspender resumes with a refresh][state-change-suspender]. Suspension alone is therefore not
  evidence of an update that only Loaded can replay.
* The [VSM group-collection leave path][vsm-leave] snaps active groups to their end rather than unconditionally
  resetting their current state to null. This does not prove that every effective property survives every
  detach/re-entry path, but it does not establish a blanket "all states must be selected again on entry" rule.

**Classification:** ListBox has a demonstrated initial-state-selection role (template-dependent);
ComboBoxItem has a demonstrated descendant-initialization ordering hazard already handled by OnApplyTemplate.
The other three remain additional state-replay consumers whose necessity was not proven by this inspection.
None of these findings establishes a new, independent Loaded scenario beyond initialization and
state/presentation resynchronization, or proves that any of the five Loaded handlers can simply be deleted.
Do not count all five as additional scenarios definitively eliminated by the proposed initialization signal.

### Unloaded scenario breakdown (2026-11-23)

This groups the audited MUX, MUXC, and adjacent Tabular consumers by the work they perform, rather than
by control type. A handler can serve several buckets. These are observed responsibilities, not a
prescription for eight separate APIs or proof that every current subscription is necessary.

Unloaded is not simply the inverse of initialized. The element can remain alive and retain its template
and local initialization after detachment. The [core schedules Unloaded on live Leave][unloaded-raise];
delivery is deferred as described at the beginning of this note. Calling a cancellation or completion
function synchronously inside the handler does not make the notification synchronous with tree removal.
The current core also skips scheduling this event when shutting down, so it is not a guaranteed
object-destruction/process-exit notification.

| Bucket | Observed responsibility | Examples and work performed | Important distinction |
| --- | --- | --- | --- |
| 1 | Release/detach visual and host resources | [AnimatedVisualPlayer][animated-player-release] stops playback, closes/releases its animated visual, and clears exposed state. [SystemBackdropElement][backdrop-resource-release] disconnects its backdrop target and drops composition resources. [WebView2][webview-lifecycle] disconnects its root visual target; [InkCanvas][ink-unloaded] detaches its visual link. | Resource/attachment lifetime can end without the control being destroyed or becoming uninitialized. Teardown can invoke external callbacks and change observable state, not just save memory. |
| 2 | End external subscriptions, registrations, and ownership | [ItemsPresenter][items-presenter-detach] removes its ScrollViewer subscription; [NavigationView][navigation-lifecycle] revokes title-bar subscriptions; [RadioMenuFlyoutItem][radio-menu-lifecycle] removes checked-group membership. [ModernCollectionBasePanel][panel-detach] drops scroller/presenter relationships and sticky headers. [TableView][table-unloaded] releases owning-table access to its source. | This ends participation in a relationship. It can prevent off-tree callbacks or allow another consumer to acquire ownership; it is not exclusively a performance optimization. |
| 3 | Stop pending asynchronous/deferred work and callbacks | [ColorPicker][colorpicker-unloaded], [ColorSpectrum][spectrum-unloaded], and [PersonPicture][person-picture-unloaded] request cancellation of image work. [ScrollPresenter][scroll-presenter-unload] completes pending view-change operations as Interrupted and removes its rendering callback. [ItemsView][itemsview-unload] clears queued keyboard navigation/bring-into-view work; [ScrollView][scrollview-unloaded] clears work and resets its timer. | Pending requests are canceled, interrupted, or discarded; they are not necessarily paused for automatic continuation on entry. Completing a request can notify callers. |
| 4 | End active interactions and reset transient interaction/animation state | [ResizeGripper][resize-unloaded] cancels an active drag, releases capture, and raises DragCompleted with cancellation. [ScrollViewer][scrollviewer-unload-state] clears pointer-pressed and indicator state. [Pivot][pivot-unloaded] completes animations so later callbacks do not modify detached-control state. TableView cancels column resizing and pending focus restoration. | This prevents an interaction from remaining stuck when its usual completion/input event will no longer arrive. It is distinct from merely releasing an animation or visual resource. |
| 5 | Dismiss transient UI when its owner/target leaves | [ComboBox][combobox-unloaded] closes its dropdown; [CommandBar][commandbar-unloaded] closes overflow and restores compact mode where appropriate; [TeachingTip][teaching-tip-unloaded] closes when it or its target unloads; [FrameworkElement][tooltip-unloaded] cancels an automatic tooltip. | The departure initiates dismissal of another presentation. Open-state changes and closure behavior are observable, even if the original owner will be reused. |
| 6 | Observe presentation teardown, finish a close operation, and advance lifecycle state | [ContentDialog popup-child Unloaded][dialog-unloaded] reaches close completion, Closed, and completion of ShowAsync. [FlyoutBase presenter Unloaded][flyout-unloaded] processes closure and can open a staged flyout. [ApplicationBarService][appbar-service-unload] removes an unloading appbar from its pending set and reevaluates whether its containing popup can close. | This is a completion/orchestration boundary, not just cleanup. The listened-to child/host leaving can complete an operation on another object. |
| 7 | Undo temporary property/policy overrides | ContentDialog's [close-completion path][dialog-close-restoration] restores temporarily disabled hit testing and window dragging. [TableViewRow][table-row-unload-restore] restores authored cell-content tab stops if unload precedes the scheduled restore turn. [TableViewCellAutomationPeer][table-peer-unloaded] drops its temporarily pinned pre-edit accessibility name. | Do not strand reused objects or callers with a temporary interaction/accessibility override after its normal restoration path stops running. This is restoration of state, not disposal of the object. |
| 8 | Record/flush session diagnostics and telemetry | [InkToolbar][ink-toolbar-unloaded] and [InkCanvas][ink-unloaded] use Unloaded to report session summaries, with destructor backstops/deduplication. [TableView][table-unloaded] samples telemetry and ends a session. | This treats departure as a session boundary. It neither requires template readiness nor establishes that Unloaded is guaranteed during process shutdown. |

#### Two distinct kinds of closure work

Buckets 5 and 6 deliberately separate **initiating dismissal** from **observing teardown and finishing
an operation**. ComboBox's OnUnloaded sets IsDropDownOpen false. In contrast, a popup-hosted ContentDialog
attaches to its popup child's Unloaded during closing; the handler either finishes an in-progress hide
or routes unexpected popup removal through HideInternal.

The [ContentDialog completion path][dialog-close-restoration] raises Closed, disconnects the old button
deferral manager, restores temporary policies, clears the current async-operation pointer, and fires
completion. Clearing that pointer allows a completion handler to show the dialog again.
The in-place dialog path uses other state notifications; the dependency described here is specifically
the popup-hosted path.

FlyoutBase's presenter handler calls OnClosed, clears open-flyout metadata, and opens a staged flyout
when its root context still exists. ApplicationBarService deliberately attaches an Unloaded listener
when removing an appbar; its [popup-state decision][appbar-popup-lifetime] keeps the popup open while
any appbars remain in the unloading set. The source uses Unloaded as a presentation-lifetime boundary;
this does not make Unloaded a general-purpose animation-completed event.

#### Cancellation and interaction termination are observable

For ScrollPresenter, pending view-change requests receive an Interrupted result rather than waiting
indefinitely or being silently resumed after re-entry. ResizeGripper's
[EndDrag][resize-drag-completion] clears IsDragging, updates visual state, and invokes DragCompleted
with the cancellation flag. Its unload comment specifically explains that removing the control mid-gesture
can prevent the normal manipulation-completion event from arriving.

AnimatedVisualPlayer illustrates bucket overlap: its unload both releases resources (bucket 1) and
completes playback/changes properties (buckets 3-4). TableView's unload spans subscriptions, ownership,
work cancellation, interaction cleanup, temporary overrides, cache/resource release, and telemetry.
These side effects must not be treated as interchangeable "free some memory" actions.

#### Event accounting is compatibility machinery, not another scenario

[ItemsRepeater][repeater-lifecycle] increments Loaded/Unloaded counters and only resets scrollers/cache
when the counts indicate an in-sync unload. Hub's panel-loaded flag and ScrollViewer's loaded flag also
record lifecycle state for later behavior. Counters and flags explain how controls cope with delivery
anomalies; they do not themselves establish a ninth independent user-facing responsibility.

Current defenses differ:

* AnimatedVisualPlayer, WebView2, InkCanvas, SystemBackdropElement, ScrollPresenter, ItemsView,
  ColorSpectrum, ResizeGripper, and TableView check current loaded state before destructive unload work.
* ItemsRepeater uses event counts instead.
* ItemsPresenter reconciles/removes an old subscription on Loaded because Unloaded may be missing.
* Other handlers, including ComboBox, NavigationView, RadioMenuFlyoutItem, ColorPicker, PersonPicture,
  and TableViewRow's restore callback, do not use that same current-state guard.
* Some closure listeners are intentionally attached only when removal/closing starts, rather than
  paired with a preceding Loaded subscription.

#### Starting points for evaluating a leave mechanism

Most buckets describe work triggered by departure, with different release/cancellation/restoration
policies; they do not by themselves require different leave events. Bucket 6 warrants separate scrutiny
because consumers use a departing child's notification to finish an existing presentation/operation.

The key compatibility questions are:

1. Does the handler concern the element's **current attachment**, an **old attachment/presentation**,
   a pending **operation**, or a temporary **override**?
2. Must it still execute after rapid re-entry, or would executing it then tear down newly established state?
3. Does moving it earlier change access to the old host, relationships, visuals, or teardown state, or introduce
   app callbacks during the framework's Leave traversal?
4. Does suppression/coalescing lose a cancellation/completion signal or ownership handoff?

These questions remain open for individual consumers. The breakdown does not establish that invoking
all existing handlers inline inside Leave is safe, or that one blanket IsLoaded/pairing rule preserves
every responsibility.

#### Correspondence with the original eight Loaded buckets

The numbers in this table refer to the original Loaded scenario table, not the later consolidation
into initialized/entered. Correspondence is not a requirement for symmetric handlers.

| Unloaded bucket | Closest Loaded bucket(s) | Relationship |
| --- | --- | --- |
| U1: release visual/host resources | L8: restore released resources; L2: root/host attachment | Direct release/restore or disconnect/reconnect pair. |
| U2: end subscriptions, registrations, ownership | L2: root/host attachment; L3: structural ownership | End the relationship that entry establishes/reconciles. |
| U3: stop pending work | L6: restart deferred tree-dependent work | Related execution-lifetime policy, but cancellation/interruption is not necessarily a pause that Loaded reverses. |
| U4: terminate interactions/reset transient state | L5: reset interaction state on reuse | Cleanup at exit versus reset at entry. Neither requires that the other event was observed. |
| U5: dismiss transient UI | L4: per-presentation actions | End an owner's presentation-dependent UI; subsequent entry does not necessarily reopen it. |
| U6: finish closure/advance lifecycle | L4: per-presentation actions, including Opened | The closing/completion side of presentation orchestration. Can also start another presentation. |
| U7: restore temporary overrides | L4/L5: presentation/interaction policy; no exact inverse | Undo temporary state, sometimes set during closing rather than during Loaded. Not "uninitialize." |
| U8: flush diagnostics/telemetry | No distinct Loaded bucket | Session bookkeeping can start at entry or first use, but was not an independent Loaded scenario. |

L1 (dependency-complete initialization) has no general inverse in Unloaded: removal does not erase
templates and local readiness. L7 (layout-output calculation) has no mandatory cleanup inverse either;
invalidating scroller/layout caches is work associated with ending those relationships/resources.

#### Compatibility of inline versus tick delivery

This analysis distinguishes two changes that are sometimes both called "synchronous Unloaded":

* **A: inline during Leave.** The handler runs before the removal/close call stack has unwound.
  At the existing CFrameworkElement raise site it also runs before the element is deactivated.
  Moving it later within Leave fixes some state checks but not the surrounding mutation/caller ordering.
* **B: synchronous dispatch at a safe tick checkpoint, like Loaded.** The removal/close call has
  returned before delivery; only the notification scheduling moves from regular deferred dispatch to tick.
  This assumes final-removal/transition gates remain intact, queued notifications/recipients are retained,
  and a tick is requested. Before/after Loaded ordering and handling new events during that checkpoint
  are separate policy choices, not specified by the word "tick."

The findings below are static call-order consequences and identified risks, not executed reproductions
of a modified event implementation. A bucket can contain both a straightforward cleanup and a
timing-sensitive consumer.

| Unloaded bucket | A: inline compatibility | B: tick compatibility |
| --- | --- | --- |
| U1: resource release | At the current raise site, current-state guards skip genuine teardown. After fixing that, destruction/property/source callbacks can still reenter an active removal stack. | No intrinsic need for regular dispatcher delivery established for an isolated completed departure. Re-entry and old/new resource identity must be handled. |
| U2: relationships/ownership | Guarded consumers can skip cleanup; ownership release and callback revocation occur earlier. TableView source release synchronously runs other tables' waiters, so it is not an inert pointer clear. | Ordinary detach work fits; stale events must not remove a new subscription/registration. ItemsRepeater has an additional post-layout ordering trap described below. |
| U3: pending work | Guarded cancellation can be skipped. Completion/cancellation callbacks now occur inside removal; even after deactivation, ScrollPresenter's expected post-removal layout state may not exist yet. | Ordinary cancellation after actual removal fits. Results/completion ordering relative to Loaded, rendering, and other queued work changes. |
| U4: interaction termination | ResizeGripper's guard skips EndDrag at the current site; moving it later permits DragCompleted and other app callbacks during tree mutation. | No inherent regular-dispatcher dependency established. Pending re-entry must not cause cancellation/reset of a new interaction. |
| U5: initiate dismissal | Popup closures become nested inside owner removal; their internal U6 consumers inherit the concrete failures below. An independent failure of every dismissing control was not established. | Fits post-removal processing, provided closures/newly queued lifecycle events are processed consistently. |
| U6: finish presentation | Concrete source-level failures: ContentDialog can clear Popup.Child inside Popup.Close; flyout replacement can receive completion before it has staged its successor. | Those particular caller-stack failures do not follow from a later safe tick. Completion must still be delivered after final removal, not suppressed just because a prior Loaded was absent. |
| U7: restore overrides | TableViewRow's restoration has no demonstrated requirement for delay. ContentDialog's restoration lives in the failing close-completion path; property/accessibility callbacks can reenter removal. | No independent late-dispatch requirement established. Old restoration must not overwrite a newer presentation's temporary policy. |
| U8: telemetry | Unguarded flushes run earlier; guarded InkCanvas/TableView cleanup can be skipped at the current site. No intrinsic need for a dispatcher turn established. | Generally compatible as a session-boundary policy; session timestamps/order can change. Shutdown delivery is still not guaranteed. |

**A1. Current raise-site guards skip real cleanup.** CFrameworkElement queues Unloaded before calling
CUIElement::LeaveImpl; CDependencyObject deactivates the element later. An ordinary previously loaded
element therefore still reports IsLoaded true at that point.
[Raise/deactivation][unloaded-raise], [IsLoaded computation][isloaded-getter].
Changing only the dispatch flag causes guarded teardown in AnimatedVisualPlayer, WebView2, InkCanvas,
SystemBackdropElement, ScrollPresenter, ItemsView, ColorSpectrum, ResizeGripper, and TableView to skip.
That is a source-demonstrable behavior failure, not merely a potential reentrancy issue.

Nor is deactivation necessarily the final safe boundary:
[collection removal calls ChildLeave, clears the parent, then performs removal cleanup][collection-remove-order].
[UIElementCollection removal cleanup calls Shutdown][collection-removal-shutdown], which
[resets layout storage][element-shutdown-layout].
[ScrollPresenter's handler asserts RenderSize is zero][scroll-presenter-unload], whereas
[RenderSize reads existing layout storage][render-size-storage].
For an ordinarily measured collection child, dispatch just after deactivation but still inside Leave
can violate those assertions before Shutdown has run.

**A2. ContentDialog has a concrete Popup.Close reentrancy conflict.** In a popup-hosted hide with no
transition/keep-visible delay, the call chain would become:

```text
ContentDialog hide -> popup.IsOpen = false -> CPopup::Close
  -> PopupRoot.RemoveChild -> live Leave -> inline Unloaded
    -> ContentDialog.OnPopupChildUnloaded -> OnFinishedClosing
      -> popup.Child = null
```

But [CPopup::Close holds m_isClosing true across RemoveChild][popup-close-mutation], and
[CPopup::SetChild explicitly fail-fasts on m_isClosing && !pChild][popup-child-close-guard].
ContentDialog's [completion path clears Popup.Child][dialog-close-restoration] even without any
application Closed handler. Simply moving Unloaded after element deactivation inside the same call
stack does not remove this conflict. The safe-tick alternative lets Close unwind first.

**A3. Flyout staging assumes Hide returns before Unloaded completion.**
The [replacement path][flyout-stage-after-hide] does this:

```text
oldFlyout.Hide();
metadata.SetStagedFlyout(newFlyout, target);
```

With inline Unloaded and immediate removal, oldFlyout.OnPresenterUnloaded runs inside Hide, sees no
staged successor, and clears open-flyout metadata. When Hide returns, staging occurs too late:
[SetStagedFlyout asserts there is an open flyout][flyout-stage-invariant], and the setter does not open
anything by itself. There is no remaining old-presenter unload to consume that newly staged request.
This is a concrete ordering failure when closing does not defer Leave for animations/keep-alive.
A later tick retains the required return-before-completion order.

Staging before Hide repairs that missing-stage dependency, but same-instance reopening has a
separate inline-delivery conflict. The replacement path also handles reopening the same flyout at
another target/position. Its presenter Unloaded can then call Open on the same popup while the old
CPopup::Close is still removing the presenter. Close removes the popup from the open-popup list only
after RemoveChild returns, whereas Open calls
[StartAdditionToOpenPopupList, which asserts the popup is not already in that list][popup-open-list-invariant].
This establishes an additional checked-build invariant conflict for immediate inline handoff, even
after staging is reordered. It requires a later completion boundary or changes to popup lifecycle
ordering, not necessarily ordinary dispatcher delivery.

**Transition timing is not the same as notification-queue timing.**
[UIElementCollection unloading storage][unloading-storage-gate] retains elements for theme transitions,
connected animations, implicit hide animations, and keep-alive requirements. It defers actual removal/
Leave until the reasons are released; [RemoveUnloadedElement performs final cleanup][unloading-final-removal].
Therefore, neither inline-at-final-Leave nor tick dispatch inherently means firing at the initial
Remove request before the animation finishes. Moving the event ahead of this gate would be a different
change and could prematurely close ApplicationBarService's popup. Keeping the gate avoids that specific
prematurity, though inline final cleanup still has the reentrancy problems above.

**B1. Tick order and pending Loaded state still matter.**
For a completed departure with no re-entry, the ordinary U1-U5/U7-U8 actions do not show an intrinsic
requirement for regular deferred dispatch rather than a safe tick. Bucket U6 also need not inherently
use that queue if the close/removal stack and transition gate have finished. This is not a proof of
equivalence for every consumer or application handler.

A remove/re-add before tick is harder. If Unloaded runs before the new Loaded, IsLoaded is false even
though the element is active, because Loaded remains pending. Guarded handlers can tear down the new
attachment, and ScrollPresenter's zero-size assertion can fail after that tick's layout has sized it.
If Unloaded instead runs after the new Loaded, guarded handlers normally skip it, but unguarded handlers
such as NavigationView/RadioMenuFlyoutItem can revoke/remove the newly established state. These are
existing stale-event weaknesses; a fixed tick ordering can expose them predictably rather than
automatically curing them.

There is a specific post-layout counter trap in [ItemsRepeater][repeater-lifecycle]. Start with L=1,
U=0, remove/re-add, and run layout for the new attachment. If tick dispatches old Unloaded before new
Loaded, Unloaded makes U=1 and resets the newly established scrollers. Loaded then sees L==U, does not
invalidate measure, and advances L to 2. [ResetScrollers revokes viewport/scroller handlers][repeater-reset-scrollers];
[EnsureScroller normally runs during measure][repeater-ensure-scroller]. There is no repair requested
by that Loaded path, so reconnection waits for another measure trigger. This is an identified
subscription-loss path absent an additional measure invalidation; a visible scrolling failure has not
been reproduced. Delivering Unloaded before the new attachment's layout would avoid this particular
post-layout reset, which is why the precise tick checkpoint matters.

**B2. Preserve occurrence and process new lifecycle work before rendering.**
Suppressing/coalescing events changes more than their scheduling: ItemsRepeater's counts and U6
completion listeners must be considered separately. A queued Unloaded must retain its eligible
recipients despite Leave disabling live event registrations; blindly reusing Loaded's live-element
delivery rules is not sufficient.

Unloaded handlers can open a staged flyout or add/reinsert other content. If the tick checkpoint runs
after its only Loaded pass, those new Loaded events can otherwise be deferred until a later frame.
The [existing tick explicitly relayouts after Loaded][loaded-dispatch]; integrating Unloaded requires
an explicit policy for new events and dirty layout before rendering as well. This is a scheduling
requirement/risk, not an experimentally demonstrated defect of a particular tick implementation.

**Conclusion:** dispatch-flag-only inline Unloaded is incompatible with current consumers. Even
post-deactivation inline delivery retains concrete popup/flyout caller-order failures. A safe tick
checkpoint is a materially different, plausible approach; no bucket has been shown to fundamentally
require the regular dispatcher queue, but its event-ordering, recipient, final-removal, and relayout
policies must be specified. Those policies, rather than a bucket-wide "sync safe/unsafe" label, determine
the remaining compatibility consequences.

#### Delayed-sync reassessment (2026-11-24)

This supersedes the dispatch-flag-only/inline assumptions when evaluating the preferred first step.
For the current additive proposal, apply the findings to Unloaded2/Loaded2: preserve actual
Leave/transition gates, dispatch after the triggering removal stack unwinds, and preserve occurrence
order. Existing out-of-order workarounds need control-side adaptation. Stage-before-Hide is an
independent experiment, not a prerequisite.
No implementation or runtime reproduction was performed for this reassessment.

**What no longer counts as a blocker:** callback execution inside Leave, ContentDialog clearing Child
inside Popup.Close, same-popup reopening while old Close still owns its open-list registration, and
the current-site IsLoaded guards skipping teardown. Those were consequences of inline delivery or
today's stale-event workarounds, not intrinsic delayed-sync requirements. The staging reorder remains
a useful independent latest-request-wins improvement.

**Remaining control adaptations: ordered notifications are not ordered tree mutations.**
With remove/re-add before tick, the element is physically active again before old Unloaded delivery.
At a checkpoint immediately before today's Loaded pass, it can also already have been laid out:

```text
remove -> reinsert -> new attachment's layout/setup -> Unloaded(old) -> Loaded(new)
```

Three source-backed cases need attention even with that correct notification order:

| Consumer | Remaining issue with post-layout Unloaded, then Loaded | Scope of finding |
| --- | --- | --- |
| ItemsRepeater | Starting with L=1/U=0, Unloaded increments U to 1 and resets scrollers/subscriptions after layout. Loaded sees equal counts, does not invalidate measure, then increments L. Reconnection occurs during measure, not simply because Loaded fired. | The existing counter workaround also needs reconsideration, not just IsLoaded guards. No remeasure is requested by this event path; an incidental later invalidation may repair it. |
| ScrollPresenter | Without its IsLoaded guard, Unloaded still asserts RenderSize is zero and explicitly writes viewport width/height zero. A reattached, already arranged presenter can have nonzero RenderSize. Its Loaded handler configures tracker/interaction sources but does not restore the viewport dimensions written during arrange. | Direct checked-build assertion mismatch and state-reset path. A fresh arrange or changed cleanup policy is needed; deleting only the guard is insufficient. |
| ColorSpectrum | Bitmap generation starts from template/property/SizeChanged paths, not a Loaded handler. An old Unloaded can cancel the current action after new setup has started it; the new Loaded has no control-specific restart to repair that cancellation. | Conditional cancellation-without-restart path if work is still pending. This is not a reproduced visible regression, and is related to an existing lifetime weakness rather than unique to the proposed scheduler. |

Sources: [Repeater event counts][repeater-lifecycle], [scroller reset][repeater-reset-scrollers],
[measure hookup][repeater-ensure-scroller]; [ScrollPresenter unload][scroll-presenter-unload],
[Loaded][scroll-presenter-loaded], [arrange viewport update][scroll-presenter-arrange-viewport];
[ColorSpectrum template setup][spectrum-template-setup], [size-triggered generation][spectrum-size-rebuild],
[cancellation][spectrum-unloaded], and [non-successful bitmap completion][spectrum-bitmap-completion].

These are not arguments for preserving out-of-order Unloaded. They identify further migration work:
reconsider obsolete counter logic, ensure re-entry invalidates/reestablishes derived state, or drain
unloads before the relevant setup. A pre-layout checkpoint avoids the ordinary post-layout examples,
but is not a universal cure: explicit ApplyTemplate/UpdateLayout and property-driven work can run
before tick. In particular, "new work" cannot always be identified by whether new Loaded has fired.

**Covered occurrence contract; additional recipient implementation work.**
The handwritten proposal preserves ordered attachment/departure occurrences. Existing
[DisableEvents][event-disable-loaded] removes
pending Loaded on departure. An element can therefore leave before its first Loaded is delivered.
ContentDialog/ApplicationBarService can attach Unloaded specifically for close completion, without a
corresponding earlier Loaded handler. Do not silently drop such Unloaded notifications to force balanced
pairs, or coalesce them solely because the element is active again.

**Concern 4 resolution:** preserve pending Loaded2 across Leave and deliver ordered historical pairs.
This is a required [primary-feature TODO](#primary-feature-todos). Leave continues to cancel pending
legacy Loaded; preserve the new event's occurrences and eligible recipients separately.

The existing IsLoaded guards and ItemsRepeater counters defend against Loaded(new) preceding
Unloaded(old); they do not demonstrate a need for attachment-generation IDs once notifications are
ordered. No concrete consumer requiring generation IDs under the proposed ordered semantics has been
established. Do not add a generation ID now; evaluate captured root/parent context separately against
concrete consumer needs.

A tick implementation must retain eligible notification recipients across Leave. Existing
[handler filtering requires active registrations][event-handler-eligibility], whereas Leave disables
them; delaying the ordinary Raise call until tick and then filtering current handlers would lose events.
Preserve the intended queued notification semantics rather than blindly copying Loaded's filtering.
This is an implementation requirement, not evidence that the dispatcher queue itself is needed.

**Delivery must accommodate work created by handlers.** U5 dismissal can trigger more actual departures,
and U6 completion can open a successor or show another dialog. Process or explicitly schedule the
resulting lifecycle/layout work so a successor does not render before its intended readiness/Loaded
work. The [existing tick][loaded-dispatch] already relayouts after Loaded; adding an Unloaded pass
without defining its relationship to that layout and Loaded processing is incomplete.

**Concern 5 resolution:** drain Loaded2/Unloaded2 identically in one ordered queue, including newly
generated occurrences and post-delivery layout work. This is a required
[primary-feature TODO](#primary-feature-todos).

**Other buckets:** no additional independent failure was established for ordinary completed departure
in resource release (U1), detach/ownership (U2), cancellation (U3), interaction termination (U4),
dismissal (U5), override restoration (U7), or telemetry (U8). U6 flyout and ContentDialog completion fit
the delayed boundary, as does ApplicationBarService when final Leave gates remain intact. Removal of
the stale-event guards is not itself a compatibility failure; the specific rapid-reentry assumptions
above are what still need adjustment. Migrated handlers observe different timing relative to
DispatcherQueue work, input, and async continuations. Legacy Unloaded subscribers keep their existing
delivery path under the additive proposal.

**Bottom line:** no further intrinsic need for ordinary asynchronous Unloaded was found. There is
concrete work beyond removing IsLoaded checks, concentrated in
rapid-reentry state repair and the lifecycle checkpoint's occurrence/order/layout contract.

### Primary-feature TODOs

These are required work for delayed, tick-dispatched Loaded2/Unloaded2, not optional experiments.
The framework entries below retain the original investigation backlog, not a fresh assessment of
the implementation already present in this branch. Current control work and validation are tracked
in [Gated control migration](#gated-control-migration).

#### Contract already described; implementation pending

The handwritten proposal already specifies these behaviors. The source-level implementation and
validation details below remain work, including eligible-recipient retention and frame requests.

- [ ] **Add delayed-async Loaded2.** Add the new attachment notification without changing legacy
  Loaded semantics. Record attachment occurrences and deliver them at the safe pre-render tick
  checkpoint through the ordered lifecycle queue. Request a tick when necessary and preserve
  occurrences and eligible recipients across Leave, including historical delivery while detached.
- [ ] **Add delayed-async Unloaded2.** Add the new departure notification without changing legacy
  Unloaded semantics. Queue it at actual Leave, after transition/keep-alive retention permits final
  removal, and deliver at the safe pre-render tick checkpoint after removal stacks unwind.
  Request a tick when necessary and preserve eligible recipients across event disabling.
- [ ] **Preserve pending Loaded2 across Leave and deliver ordered historical pairs (concern 4).**
  Preserve the new event's eligible recipients despite inactive registrations; retaining a queue
  entry alone does not bypass the active-registration filter. Keep legacy Loaded cancellation intact.
  An enter/leave before the checkpoint must produce Loaded2(old) -> Unloaded2(old), and rapid re-entry
  must produce Loaded2(old) -> Unloaded2(old) -> Loaded2(new), without dropping occurrences.
  Loaded2 may arrive while detached; adapt current-state-dependent handlers accordingly.
  Cover same-parent/root re-entry, root migration, handler-driven mutations, and ContentDialog/
  ApplicationBarService completion, with and without transition-delayed Leave. Pairing concerns
  occurrences, not requiring every recipient to subscribe to both events. No generation ID.

#### Additional work not yet described in the handwritten proposal

- [ ] **Drain Loaded2 and Unloaded2 identically in one ordered lifecycle queue (concern 5).**
  Dispatch the next occurrence synchronously, append handler-generated occurrences to the tail,
  and continue until neither kind remains. Neither event gets special priority.
  Preserve post-delivery layout processing and drain its generated lifecycle occurrences before
  completing the pre-render checkpoint. Queue Unloaded2 only at actual Leave, preserving transition/
  keep-alive gates and eligible recipients. This generalizes today's Loaded drain; indefinitely
  generated work is not a new Unloaded-specific concern.
- [ ] **Make IsLoaded usable from Loaded2.** The latest proposal adds Loaded2/Unloaded2 while
  preserving legacy Loaded/Unloaded behavior. IsLoaded currently means
  `IsActive() && !IsLoadedEventPending()` and therefore depends on legacy Loaded delivery.
  For a currently attached element, ensure legacy Loaded fires before Loaded2, or update IsLoaded's
  behavior so pending legacy delivery does not incorrectly defer work from Loaded2 handlers.
  Assess compatibility if changing the property. Cover first attachment, historical Loaded2 while
  detached, and rapid re-entry, including legacy Loaded handlers that mutate the tree. Reactor's
  deferred presentation paths need a reliable current-state check, not an attachment-generation ID.
  Tracking only; no implementation or validation performed.
- [ ] **Migrate controls and adapt their lifecycle policies.** Follow the
  [control adaptation checklist](#control-adaptation-checklist), including ItemsRepeater's reset/
  reconnection policy, ScrollPresenter's viewport/cancellation policy, and ColorSpectrum's generation/
  cancellation policy. Preserve unrelated legitimate live-tree gating.

### Control adaptation checklist

Initial design checklist for migration to ordered, tick-dispatched Loaded2/Unloaded2. Current
implementation and validation status is recorded in [Gated control migration](#gated-control-migration).
Remove out-of-order-event workarounds only once the framework guarantees the new ordering. Do not remove
unrelated IsLoaded checks that legitimately gate live-tree-dependent work.

| Status | Control | Adaptation to examine |
| --- | --- | --- |
| Implemented; validation pending | [ItemsRepeater][repeater-lifecycle] | Replace counter-based out-of-order recovery with ordered exit reset and entry measure invalidation to reconnect the current host. |
| Implemented; validation pending | [AnimatedVisualPlayer][animated-player-lifecycle] | Remove stale-exit suppression in the copied new handler; preserve resource/playback teardown, host readiness and subsequent content restoration. |
| Implemented; validation pending | [WebView2][webview-lifecycle] | Preserve host-subscription and visual-target disconnect/reconnect work with separate ordered handlers and current-tree presentation guards. |
| Implemented; validation pending | [InkCanvas][ink-unloaded] | Preserve subscription/visual-link cleanup and telemetry semantics in the copied ordered handlers. |
| Implemented; validation pending | [SystemBackdropElement][backdrop-unloaded-guard] | Release composition resources on ordered exit and restore them on current-tree entry. |
| Implemented; validation pending | [ScrollPresenter][scroll-presenter-unload] | Complete pending operations and unhook rendering on exit; preserve the current viewport when already reentered. |
| Implemented; validation pending | [ItemsView][itemsview-unload] | Remove stale-exit suppression in the copied handler while preserving rendering/navigation/bring-into-view cleanup. |
| Implemented; validation pending | [ColorSpectrum][spectrum-unloaded] | Cancel bitmap work on every ordered exit and regenerate on current-tree entry even when size/properties have not changed. |
| Implemented; validation pending | [ResizeGripper][resize-unloaded] | Preserve the legitimate current-tree guard using gated IsLoaded2; only real departure cancels drag, releases capture and resets interaction. |
| Implemented; validation pending | [TableView][table-unloaded] | Preserve the legitimate current-tree guard using gated IsLoaded2; only real departure releases source ownership, repeater/scroller state, subscriptions, interactions and sessions. This control is in the adjacent Tabular DLL. |

FlyoutBase's stage-before-Hide reorder is an independent experiment for chronological latest-request-wins
behavior, not a prerequisite for delayed-sync Loaded2/Unloaded2. Delayed delivery after Close returns
allows the current Hide-then-stage order and avoids the inline Close conflict.

### Experiment backlog

These are pending experiments, not implemented changes or completed validation.
None is required by the handwritten delayed-sync event contract.

- [ ] **Stage the replacement flyout before hiding the current flyout.** In
  [CheckAndHandleOpenFlyout][flyout-stage-after-hide], move
  `SetStagedFlyout(this, m_tpPlacementTarget.Get())` before `openFlyout->Hide()`.
  Keep B staged if A's Hide fails or Closing is canceled. If A.Closing requests C, C replaces B,
  honoring chronological latest-request-wins rather than allowing older B to overwrite C.
  Cover immediate and transition-delayed removal, same-flyout retargeting, and reentrant replacement.
  This fixes an independent staging-policy issue; delayed-sync Unloaded2 works with the existing
  Hide-then-stage order. Staging first does not by itself make inline same-popup reopening safe.
- [ ] **Prototype the IsInitialized mechanism.** Explore the proposed
  FrameworkElement.IsInitialized/InitializedChanged contract for dependency-complete initialization,
  distinct from live-tree entry. Include required subtree dependencies, readiness invalidation after
  retemplating/dependency replacement, and external dependencies as retry notifications rather than
  hard readiness blockers.
- [ ] **Try firing Loaded on live enter, before layout.** Separate entry/context reconciliation
  from dependency-complete initialization and layout-output work, then investigate the consequences
  of delivering Loaded during live entry rather than at its current post-layout tick checkpoint.
  Include entry of a previously disconnected subtree, collapsed/unmeasured elements, re-entry,
  event ordering, and handler-driven tree mutation.
- [ ] **Replace redundant Loaded handlers with property-change handling.** Identify handlers
  that recalculate derived state better maintained by property-change notifications or the
  appropriate size/layout change signals. Ensure an initial calculation and complete invalidation
  coverage before removing the Loaded retry; do not assume every audited retry is already redundant.
- [ ] **Move synchronous Unloaded to the end of Leave and move popup child Leave late in Close.**
  Treat these as one coordinated reentrancy experiment: complete Leave's other work before invoking
  Unloaded, and reorganize Popup.Close so its child-removal/Leave-triggering work runs as late as
  possible. Close currently reaches child Leave through PopupRoot.RemoveChild, not a direct Leave
  call. Separate genuine removal-result/lifetime/animation dependencies from incidental bookkeeping
  order. Check that Enter/Leave processing flags and scope-guard cleanup are settled appropriately
  before the callback, and account for parent/collection cleanup outside Leave that could otherwise
  undo a handler's reattachment. Exercise same-flyout reopening and the ContentDialog close-completion
  path; the intended outcome is safer reentrancy, not an assumption that moving the callback alone
  makes every enclosing operation reentrant.
- [ ] **Move popup child Enter as late as possible in Popup.Open.** As the opening-side counterpart,
  prepare the popup before the child-addition/Enter-triggering work, so an inline Loaded handler sees
  as little unfinished opening work as possible. Open currently reaches child Enter through
  PopupRoot.AddChild. Preserve genuine dependencies: initial registration in the open-popup list
  already precedes AddChild so entering ScrollViewers can discover the correct input site. Determine
  which remaining setup can move earlier and which requires the entered child, and account for
  Enter processing flags and enclosing collection work. Exercise Loaded handlers that hide, reopen,
  or retarget the flyout, including the resulting Flyout.Opened notification.

### Compatibility consequences

This is supporting analysis of the legacy consumers and earlier alternatives. The new proposal does
not move legacy Loaded/Unloaded; these risks guide handler migration or the optional experiments.
The timing/ordering decisions themselves are already described in the handwritten note.

#### Preserve the post-layout, pre-render role of Loaded

The core deliberately raises Loaded after layout, before rendering, and performs layout again if handlers
changed the tree. [Dispatch point][loaded-dispatch].

Moving Loaded earlier can expose missing nested template parts, stale bindings, unavailable host objects,
incorrect geometry, unrealized selection containers, or visual states overwritten by later template binding.
Focus initialization and popup placement use this opportunity for readiness. It is not a guarantee:
collapsed/unmeasured elements and elements added during the drain may lack template/layout output.
The refresh adapter explicitly throws when the expected content parent is absent.

Moving Loaded later, past rendering, instead risks a wrong first frame or a visible correction.
Changing ordering also deserves separate review: NavigationViewItem's handler explicitly expects its base
class's Loaded handler to have established the NavigationView reference first.

#### Making Unloaded synchronous requires a safe delivery point

At the current raise site, Unloaded is queued before the base Leave implementation deactivates the element:
[raise site][unloaded-raise], [deactivation][leave-deactivation].

Simply making that call synchronous would let an ordinary previously loaded element still report
`IsLoaded == true` inside the handler. Existing guards could then skip genuine cleanup.

Handlers also close popups, change properties, complete operations, and invoke application code. Synchronous
delivery introduces those callouts during tree mutation, potentially while Enter/Leave processing is active.
A synchronous design needs a deliberately chosen safe delivery point, not just a dispatch-flag change.

ApplicationBarService additionally uses Unloaded as a signal around unloading transitions so that its popup
is not closed too soon. The unloading-storage gate described above can preserve final-removal timing
independently of the notification queue. Preserving that gate does not by itself make inline callouts safe.

#### Suppressing stale unloads can break counter-based workarounds

ItemsRepeater is a concrete dependency on event accounting. Its Loaded handler checks whether the loaded
count is ahead of the unloaded count; its Unloaded handler resets scrollers/cache only when the counts match.

For example, suppressing a stale Unloaded while retaining both Loaded notifications produces:

```text
Initial Loaded:             L=1 U=0
Remove/re-add; new Loaded:  L=2 U=0
Suppress old Unloaded:     L=2 U=0
Final genuine Unloaded:    L=2 U=1
```

The final equality check fails and that cleanup path is skipped. Suppressing Unloaded alone is therefore
not compatible with this implementation. Event coalescing and the counter workaround must be considered together.

Conversely, coalescing away reload notifications can bypass legitimate host rebinding, such as
NavigationViewItem moving between NavigationViews or WebView2 reconnecting to a new host.

#### Requiring a preceding Loaded can suppress required completion signals

ContentDialog attaches its popup-child Unloaded handler during close. That handler reaches
`OnFinishedClosing()`, raises `Closed`, and completes `ShowAsync`.
[Subscription][dialog-unload-subscription], [handler][dialog-unloaded], [async completion][dialog-completion].

FlyoutBase uses presenter Unloaded to process closure and open a staged flyout. ApplicationBarService
waits for Unloaded to manage popup lifetime. These are priority consumers for any rule that suppresses
Unloaded unless Loaded has already occurred, especially show/hide-before-first-layout scenarios.

The source establishes the completion dependencies; whether a particular suppression rule strands an
operation requires scenario verification. Pairing per element is also different from pairing per subscriber:
some internal listeners intentionally attach only when removal/close is about to happen.

#### IsLoaded semantics and event ordering are coupled

`IsLoaded` is computed as active and not in the pending Loaded list, rather than being an independent
lifecycle flag. [Getter][isloaded-getter].

Changing queueing, batching, or coalescing can therefore change both notifications and the guards controls
use to interpret them. Existing defenses fall into distinct patterns:

* State checks: WebView2, InkCanvas, AnimatedVisualPlayer, ColorSpectrum, ScrollPresenter, ItemsView,
  SystemBackdropElement, ResizeGripper, and TableView.
* Active/live-tree checks: AutoSuggestBox.
* Event accounting: ItemsRepeater.
* Defensive rebinding despite a missing Unloaded: ItemsPresenter.
* Unguarded unload actions: examples include NavigationView's title-bar revocation, ComboBox dropdown closing,
  RadioMenuFlyoutItem's group-map removal, and image-work cancellation in ColorPicker and PersonPicture.

Avoid assuming that all controls share the same workaround, or that removing one anomaly makes all of
these defenses redundant.

### Implications for evaluating a change

Evaluate these independently:

1. Delivery timing: measurement, post-layout/pre-render tick, deferred dispatch, or synchronous removal.
2. Ordering: Loading versus Loaded, Loaded versus old Unloaded, and handler/element delivery order.
3. Pairing/coalescing: suppressing stale unloads, suppressing reloads, or requiring prior Loaded.
4. State: what `IsLoaded`, active-tree membership, parent relationships, and host identity mean during callbacks.

The first compatibility hotspots are ItemsRepeater accounting, popup/dialog completion, host rebinding,
generated binding initialization, and existing `IsLoaded` guards. The handwritten proposal now selects
an additive event contract; this audit supplies migration evidence, not proof that all migrated
handlers or optional timing changes are safe.

### Related GitHub reports

Statuses below were observed during the 2026-11-18 issue search, not maintained automatically:

* [#1900: Loaded/Unloaded/IsLoaded APIs break down on quick swapping][issue-1900] (open).
* [#8342: Unexpected Unloaded for ContentDialog content][issue-8342] (open).
  The [detailed explanation][issue-8342-explanation] discusses synchronous tick delivery versus deferred
  Unloaded, reparenting, and compatibility concerns.
* [#9778: Collapsed UserControl receives Loaded without Loading][issue-9778]
  (closed as a duplicate of #8342). The [response][issue-9778-explanation] explains measurement-dependent
  Loading and the collapsed-element ordering.
* [#11800: FlipView can unload an element multiple times][issue-11800] (open).

### Source references

Links identify the audited implementation locations. Line anchors may drift as source evolves.

[cs-loading-subscription]: ../../src/XamlCompiler/BuildTasks/Microsoft/Xaml/XamlCompiler/CodeGenerators/CSharpPagePass2.tt#L316
[cs-loading-handler]: ../../src/XamlCompiler/BuildTasks/Microsoft/Xaml/XamlCompiler/CodeGenerators/CSharpPagePass2.tt#L1031
[cs-binding-initialization]: ../../src/XamlCompiler/BuildTasks/Microsoft/Xaml/XamlCompiler/CodeGenerators/CSharpPagePass2.tt#L895
[cpp-loading-handler]: ../../src/XamlCompiler/BuildTasks/Microsoft/Xaml/XamlCompiler/CodeGenerators/CppWinRT/CppWinRT_BindingInfoPass2.tt#L42
[measure-loading]: ../../dxaml/xcp/core/core/elements/framework.cpp#L1624
[button-loaded]: ../../dxaml/xcp/dxaml/lib/ButtonBase_Partial.cpp#L373
[page-loaded]: ../../dxaml/xcp/dxaml/lib/Page_Partial.cpp#L481
[menu-presenter-loaded]: ../../dxaml/xcp/dxaml/lib/MenuFlyoutPresenter_Partial.cpp#L990
[window-chrome-loaded]: ../../dxaml/xcp/dxaml/lib/WindowChrome_Partial.cpp#L43
[appbar-loaded]: ../../dxaml/xcp/dxaml/lib/AppBar_Partial.cpp#L106
[splitview-loaded]: ../../dxaml/xcp/dxaml/lib/SplitView_Partial.cpp#L201
[autosuggest-parts]: ../../dxaml/xcp/dxaml/lib/AutoSuggestBox_Partial.cpp#L695
[autosuggest-unloaded]: ../../dxaml/xcp/dxaml/lib/AutoSuggestBox_Partial.cpp#L439
[combobox-unloaded]: ../../dxaml/xcp/dxaml/lib/ComboBox_Partial.cpp#L2145
[combobox-part-loaded]: ../../dxaml/xcp/dxaml/lib/ComboBox_Partial.cpp#L3678
[commandbar-unloaded]: ../../dxaml/xcp/dxaml/lib/CommandBar_Partial.cpp#L1818
[commandbar-part-loaded]: ../../dxaml/xcp/dxaml/lib/CommandBar_Partial.cpp#L1933
[dialog-unloaded]: ../../dxaml/xcp/dxaml/lib/ContentDialog_Partial.cpp#L1381
[flyout-unloaded]: ../../dxaml/xcp/dxaml/lib/FlyoutBase_partial.cpp#L2323
[appbar-service-subscription]: ../../dxaml/xcp/dxaml/lib/ApplicationBarService_Partial.cpp#L1139
[items-presenter-loaded]: ../../dxaml/xcp/dxaml/lib/ItemsPresenter_Partial.cpp#L194
[listview-loaded]: ../../dxaml/xcp/dxaml/lib/ListViewBase_Partial.cpp#L2757
[panel-unloaded]: ../../dxaml/xcp/dxaml/lib/ModernCollectionBasePanel_Partial.cpp#L2625
[panel-detach]: ../../dxaml/xcp/dxaml/lib/ModernCollectionBasePanel_WindowManagement_Partial.cpp#L420
[scrollviewer-loaded]: ../../dxaml/xcp/dxaml/lib/ScrollViewer_Partial.cpp#L15095
[scroll-content-unloaded]: ../../dxaml/xcp/dxaml/lib/ScrollContentPresenter_Partial.cpp#L3477
[popup-child-loaded]: ../../dxaml/xcp/dxaml/lib/Popup_Partial.cpp#L1697
[media-root-loaded]: ../../dxaml/xcp/dxaml/lib/MediaTransportControls_partial.cpp#L1924
[media-commandbar-loaded]: ../../dxaml/xcp/dxaml/lib/MediaTransportControls_partial.cpp#L6055
[timepicker-loaded]: ../../dxaml/xcp/dxaml/lib/TimePicker_Partial.cpp#L110
[menu-item-loaded]: ../../dxaml/xcp/dxaml/lib/MenuFlyoutItem_Partial.cpp#L38
[cascading-menu-loaded]: ../../dxaml/xcp/dxaml/lib/CascadingMenuHelper.cpp#L67
[hub-panel-loaded]: ../../dxaml/xcp/dxaml/lib/Hub_Partial.cpp#L546
[hub-section-loaded]: ../../dxaml/xcp/dxaml/lib/HubSection_Partial.cpp#L33
[pivot-loaded]: ../../dxaml/phone/lib/Pivot_Partial.cpp#L2737
[pivot-unloaded]: ../../dxaml/phone/lib/Pivot_Partial.cpp#L3108
[pivot-slide-in]: ../../dxaml/phone/lib/Pivot_SlideInEffect_Partial.cpp#L304
[element-name-loaded]: ../../dxaml/xcp/dxaml/lib/BindingExpression_Partial.cpp#L1750
[tooltip-unloaded]: ../../dxaml/xcp/dxaml/lib/FrameworkElement_partial.cpp#L1594
[event-trigger]: ../../dxaml/xcp/dxaml/lib/EventTrigger_Partial.cpp#L11
[animated-icon-loaded]: ../../controls/dev/AnimatedIcon/AnimatedIcon.cpp#L72
[progress-ring-loaded]: ../../controls/dev/ProgressRing/ProgressRing.cpp#L69
[numberbox-loaded]: ../../controls/dev/NumberBox/NumberBox.cpp#L237
[tab-item-loaded]: ../../controls/dev/TabView/TabViewItem.cpp#L125
[breadcrumb-loaded]: ../../controls/dev/Breadcrumb/BreadcrumbBar.cpp#L86
[breadcrumb-item-loaded]: ../../controls/dev/Breadcrumb/BreadcrumbBarItem.cpp#L115
[autosuggest-helper-loaded]: ../../controls/dev/AutoSuggestBox/AutoSuggestBoxHelper.cpp#L71
[two-pane-loaded]: ../../controls/dev/TwoPaneView/TwoPaneView.cpp#L78
[radio-buttons-loaded]: ../../controls/dev/RadioButtons/RadioButtons.cpp#L112
[selectorbar-loaded]: ../../controls/dev/SelectorBar/SelectorBar.cpp#L129
[navigation-repeater-loaded]: ../../controls/dev/NavigationView/NavigationView.cpp#L4666
[navigation-lifecycle]: ../../controls/dev/NavigationView/NavigationView.cpp#L4682
[navigation-item-base-loaded]: ../../controls/dev/NavigationView/NavigationViewItemBase.cpp#L20
[navigation-item-loaded]: ../../controls/dev/NavigationView/NavigationViewItem.cpp#L184
[tabview-lifecycle]: ../../controls/dev/TabView/TabView.cpp#L533
[commandbar-flyout-loaded]: ../../controls/dev/CommandBarFlyout/CommandBarFlyoutCommandBar.cpp#L20
[proofing-loaded]: ../../controls/dev/CommandBarFlyout/TextCommandBarFlyout.cpp#L208
[animated-player-lifecycle]: ../../controls/dev/AnimatedVisualPlayer/AnimatedVisualPlayer.cpp#L374
[webview-lifecycle]: ../../controls/dev/WebView2/WebView2.cpp#L1946
[ink-loaded]: ../../controls/dev/InkCanvas/InkCanvas.cpp#L126
[ink-unloaded]: ../../controls/dev/InkCanvas/InkCanvas.cpp#L318
[backdrop-lifecycle]: ../../controls/dev/SystemBackdropElement/SystemBackdropElement.cpp#L13
[scroll-presenter-lifecycle]: ../../controls/dev/ScrollPresenter/ScrollPresenter.cpp#L4314
[itemsview-lifecycle]: ../../controls/dev/ItemsView/ItemsView.cpp#L1585
[repeater-lifecycle]: ../../controls/dev/Repeater/ItemsRepeater.cpp#L492
[parallax-loaded]: ../../controls/dev/ParallaxView/ParallaxView.cpp#L247
[scroll-input-loaded]: ../../controls/dev/ParallaxView/ScrollInputHelper.cpp#L1058
[refresh-adapter-loaded]: ../../controls/dev/PullToRefresh/ScrollViewerIRefreshInfoProviderAdapter/ScrollViewerIRefreshInfoProviderAdapter.cpp#L241
[swipe-loaded]: ../../controls/dev/SwipeControl/SwipeControl.cpp#L540
[spectrum-unloaded]: ../../controls/dev/ColorPicker/ColorSpectrum.cpp#L432
[colorpicker-unloaded]: ../../controls/dev/ColorPicker/ColorPicker.cpp#L666
[person-picture-unloaded]: ../../controls/dev/PersonPicture/PersonPicture.cpp#L619
[teaching-tip-unloaded]: ../../controls/dev/TeachingTip/TeachingTip.cpp#L1389
[teaching-tip-loaded]: ../../controls/dev/TeachingTip/TeachingTip.cpp#L1630
[radio-menu-lifecycle]: ../../controls/dev/RadioMenuFlyoutItem/RadioMenuFlyoutItem.cpp#L30
[radio-submenu-loaded]: ../../controls/dev/RadioMenuFlyoutItem/RadioMenuFlyoutItem.cpp#L114
[scrollview-unloaded]: ../../controls/dev/ScrollView/ScrollView.cpp#L553
[resize-unloaded]: ../../controls/dev/ResizeGripper/ResizeGripper.cpp#L44
[ink-toolbar-unloaded]: ../../controls/dev/InkToolbar/InkToolbar.cpp#L59
[annotated-loaded]: ../../controls/dev/AnnotatedScrollBar/AnnotatedScrollBar.cpp#L34
[table-loaded]: ../../controls/dev/TableView/TableView.cpp#L748
[table-unloaded]: ../../controls/dev/TableView/TableView.cpp#L4073
[table-repeater-loaded]: ../../controls/dev/TableView/TableView.cpp#L1195
[table-row-lifecycle]: ../../controls/dev/TableView/TableViewRow.cpp#L224
[table-header-loaded]: ../../controls/dev/TableView/TableViewColumnHeader.cpp#L40
[table-editor-loaded]: ../../controls/dev/TableView/TableViewTextColumn.cpp#L215
[table-peer-unloaded]: ../../controls/dev/TableView/TableViewCellAutomationPeer.cpp#L355
[loaded-dispatch]: ../../dxaml/xcp/core/dll/xcpcore.cpp#L6587
[unloaded-raise]: ../../dxaml/xcp/core/core/elements/framework.cpp#L2567
[leave-deactivation]: ../../dxaml/xcp/core/core/elements/depends.cpp#L1247
[dialog-unload-subscription]: ../../dxaml/xcp/dxaml/lib/ContentDialog_Partial.cpp#L604
[dialog-completion]: ../../dxaml/xcp/dxaml/lib/ContentDialog_Partial.cpp#L1485
[isloaded-getter]: ../../dxaml/xcp/dxaml/lib/FrameworkElement_partial.cpp#L1710
[issue-1900]: https://github.com/microsoft/microsoft-ui-xaml/issues/1900
[issue-8342]: https://github.com/microsoft/microsoft-ui-xaml/issues/8342
[issue-8342-explanation]: https://github.com/microsoft/microsoft-ui-xaml/issues/8342#issuecomment-2031017667
[issue-9778]: https://github.com/microsoft/microsoft-ui-xaml/issues/9778
[issue-9778-explanation]: https://github.com/microsoft/microsoft-ui-xaml/issues/9778#issuecomment-2240900253
[issue-11800]: https://github.com/microsoft/microsoft-ui-xaml/issues/11800
[reactor-wishlist]: https://gist.github.com/kennykerr/eab2e1a3650d79b7a6a475e9eb58bd46
[flyout-presentation]: ../../dxaml/xcp/dxaml/lib/FlyoutBase_partial.cpp#L2235
[autosuggest-readiness-test]: ../../dxaml/test/native/external/controls/autosuggestbox/AutoSuggestBoxIntegrationTests.cpp#L2819
[button-apply]: ../../dxaml/xcp/dxaml/lib/ButtonBase_Partial.cpp#L863
[selector-apply]: ../../dxaml/xcp/dxaml/lib/Selector_Partial.cpp#L113
[listbox-loaded]: ../../dxaml/xcp/dxaml/lib/ListBox_Partial.cpp#L890
[listbox-default-template]: ../../controls/dev/CommonStyles/ListBox_themeresources.xaml#L224
[listboxitem-apply]: ../../dxaml/xcp/dxaml/lib/ListBoxItem_Partial.cpp#L69
[selector-prepare]: ../../dxaml/xcp/dxaml/lib/Selector_Partial.cpp#L1427
[comboboxitem-apply]: ../../dxaml/xcp/dxaml/lib/ComboBoxItem_Partial.cpp#L131
[listviewitem-apply]: ../../dxaml/xcp/dxaml/lib/ListViewBaseItem_Partial.cpp#L260
[listview-prepare]: ../../dxaml/xcp/dxaml/lib/ListViewBase_Partial.cpp#L238
[apply-template-order]: ../../dxaml/xcp/core/core/elements/framework.cpp#L1275
[presenter-refresh]: ../../dxaml/xcp/core/core/elements/ContentPresenter.cpp#L580
[items-presenter-refresh]: ../../dxaml/xcp/core/core/elements/ItemsPresenter.cpp#L97
[vsm-no-root]: ../../dxaml/xcp/dxaml/lib/VisualStateManager_Partial.cpp#L382
[vsm-same-state]: ../../dxaml/xcp/components/vsm/CVisualStateManager2.cpp#L127
[state-change-suspender]: ../../dxaml/xcp/dxaml/lib/Control_Partial.cpp#L1187
[vsm-leave]: ../../dxaml/xcp/components/vsm/CVisualStateManager2.cpp#L441
[layout-event-delivery]: ../../dxaml/xcp/core/layout/LayoutManager.cpp#L393
[layout-updated-dispatch]: ../../dxaml/xcp/dxaml/lib/DXamlCore.cpp#L2278
[autosuggest-position]: ../../dxaml/xcp/dxaml/lib/AutoSuggestBox_Partial.cpp#L1329
[autosuggest-available-space]: ../../dxaml/xcp/dxaml/lib/AutoSuggestBox_Partial.cpp#L2021
[autosuggest-size]: ../../dxaml/xcp/dxaml/lib/AutoSuggestBox_Partial.cpp#L1252
[autosuggest-width-update]: ../../dxaml/xcp/dxaml/lib/AutoSuggestBox_Partial.cpp#L554
[autosuggest-overlay-layout]: ../../dxaml/xcp/dxaml/lib/AutoSuggestBox_Partial.cpp#L2856
[autosuggest-popup-template]: ../../controls/dev/AutoSuggestBox/AutoSuggestBox_themeresources.xaml#L281
[autosuggest-deferred-layout]: ../../dxaml/xcp/dxaml/lib/AutoSuggestBox_Partial.cpp#L1498
[popup-placement-subscriptions]: ../../dxaml/xcp/dxaml/lib/Popup_Partial.cpp#L110
[popup-placement-calculation]: ../../dxaml/xcp/dxaml/lib/Popup_Partial.cpp#L975
[presenter-scroll-invalidation]: ../../dxaml/xcp/dxaml/lib/ScrollContentPresenter_Partial.cpp#L3123
[scrollviewer-layout-invalidation]: ../../dxaml/xcp/dxaml/lib/ScrollViewer_Partial.cpp#L4784
[scrollviewer-handler-catchup]: ../../dxaml/xcp/dxaml/lib/ScrollViewer_Partial.cpp#L10981
[scrollviewer-pixel-viewport]: ../../dxaml/xcp/dxaml/lib/ScrollViewer_Partial.cpp#L5757
[scrollviewer-zero-viewport]: ../../dxaml/xcp/dxaml/lib/ScrollViewer_Partial.cpp#L4008
[pivot-header-layout]: ../../dxaml/phone/lib/PivotHeaderPanel_Partial.cpp#L75
[pivot-header-state-machine]: ../../dxaml/xcp/components/pivot/PivotStateMachine.cpp#L720
[pivot-parallax-layout]: ../../dxaml/phone/lib/PivotHeaderManager.cpp#L736
[pivot-parallax-invalidation]: ../../dxaml/phone/lib/PivotHeaderManager.cpp#L702
[pivot-dm-readiness]: ../../dxaml/phone/lib/Pivot_Partial.cpp#L3184
[secondary-relationship-readiness]: ../../dxaml/xcp/core/input/InputServices.cpp#L10825
[hub-scroll-layout]: ../../dxaml/xcp/dxaml/lib/Hub_Partial.cpp#L733
[hub-deferred-scroll]: ../../dxaml/xcp/dxaml/lib/Hub_Partial.cpp#L1004
[initialization-api-base]: ../../dxaml/xcp/tools/XCPTypesAutoGen/XamlOM/Model/Microsoft.UI.Xaml.cs#L1885
[control-public-apply-template]: ../../dxaml/xcp/tools/XCPTypesAutoGen/XamlOM/Model/Microsoft.UI.Xaml.Controls.cs#L3254
[content-presenter-inheritance]: ../../dxaml/xcp/tools/XCPTypesAutoGen/XamlOM/Model/Microsoft.UI.Xaml.Controls.cs#L5849
[items-presenter-inheritance]: ../../dxaml/xcp/tools/XCPTypesAutoGen/XamlOM/Model/Microsoft.UI.Xaml.Controls.cs#L6146
[parallax-source-discovery]: ../../controls/dev/ParallaxView/ScrollInputHelper.cpp#L520
[parallax-no-source]: ../../controls/dev/ParallaxView/ParallaxView.cpp#L550
[autosuggest-query-initialization]: ../../dxaml/xcp/dxaml/lib/AutoSuggestBox_Partial.cpp#L711
[tabview-child-initialization]: ../../controls/dev/TabView/TabView.cpp#L546
[animated-player-release]: ../../controls/dev/AnimatedVisualPlayer/AnimatedVisualPlayer.cpp#L924
[backdrop-resource-release]: ../../controls/dev/SystemBackdropElement/SystemBackdropElement.cpp#L221
[items-presenter-detach]: ../../dxaml/xcp/dxaml/lib/ItemsPresenter_Partial.cpp#L245
[scroll-presenter-unload]: ../../controls/dev/ScrollPresenter/ScrollPresenter.cpp#L4362
[itemsview-unload]: ../../controls/dev/ItemsView/ItemsView.cpp#L1605
[scrollviewer-unload-state]: ../../dxaml/xcp/dxaml/lib/ScrollViewer_Partial.cpp#L15110
[appbar-service-unload]: ../../dxaml/xcp/dxaml/lib/ApplicationBarService_Partial.cpp#L1437
[appbar-popup-lifetime]: ../../dxaml/xcp/dxaml/lib/ApplicationBarService_Partial.cpp#L704
[dialog-close-restoration]: ../../dxaml/xcp/dxaml/lib/ContentDialog_Partial.cpp#L1427
[table-row-unload-restore]: ../../controls/dev/TableView/TableViewRow.cpp#L235
[resize-drag-completion]: ../../controls/dev/ResizeGripper/ResizeGripper.cpp#L332
[collection-remove-order]: ../../dxaml/xcp/components/Collection/DOCollection.cpp#L714
[collection-removal-shutdown]: ../../dxaml/xcp/components/Collection/UIElementCollection.cpp#L140
[element-shutdown-layout]: ../../dxaml/xcp/core/core/elements/uielement.cpp#L7722
[render-size-storage]: ../../dxaml/xcp/core/core/elements/uielement.cpp#L3911
[popup-close-mutation]: ../../dxaml/xcp/core/core/elements/Popup.cpp#L708
[popup-child-close-guard]: ../../dxaml/xcp/core/core/elements/Popup.cpp#L2673
[flyout-stage-after-hide]: ../../dxaml/xcp/dxaml/lib/FlyoutBase_partial.cpp#L1765
[flyout-stage-invariant]: ../../dxaml/xcp/dxaml/lib/FlyoutMetadata.cpp#L41
[unloading-storage-gate]: ../../dxaml/xcp/components/Collection/UIElementCollection.cpp#L955
[unloading-final-removal]: ../../dxaml/xcp/components/Collection/UIElementCollection.cpp#L685
[repeater-reset-scrollers]: ../../controls/dev/Repeater/ViewportManager.cpp#L722
[repeater-ensure-scroller]: ../../controls/dev/Repeater/ViewportManager.cpp#L455
[popup-open-list-invariant]: ../../dxaml/xcp/core/core/elements/Popup.cpp#L4369
[scroll-presenter-loaded]: ../../controls/dev/ScrollPresenter/ScrollPresenter.cpp#L4314
[scroll-presenter-arrange-viewport]: ../../controls/dev/ScrollPresenter/ScrollPresenter.cpp#L957
[spectrum-template-setup]: ../../controls/dev/ColorPicker/ColorSpectrum.cpp#L42
[spectrum-size-rebuild]: ../../controls/dev/ColorPicker/ColorSpectrum.cpp#L776
[spectrum-bitmap-completion]: ../../controls/dev/ColorPicker/ColorSpectrum.cpp#L1012
[event-disable-loaded]: ../../dxaml/xcp/core/dll/eventmgr.cpp#L237
[event-handler-eligibility]: ../../dxaml/xcp/core/dll/eventmgr.cpp#L704
[backdrop-unloaded-guard]: ../../controls/dev/SystemBackdropElement/SystemBackdropElement.cpp#L19
