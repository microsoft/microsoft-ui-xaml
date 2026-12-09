# Window placement prototype scenarios

These are the scenarios we want `Window.PlacementId` to support in phase 2. Phase 2 builds on the
experimental `AppWindowPlacementDetails` APIs.

This document describes prototype behavior and proposed APIs, not released support.
Running the complete prototype requires both the WinUI implementation and a matching
AppWindow prototype build; a released AppWindow package alone is not sufficient.

The examples retain A14: mutable detached Details, ApplyPlacement with required reason and null
support, and reason-aware Activate. The prototype
projection is required: the stock experimental projection does not have this surface.
Historical coverage references remain below; fresh A22-A24 checks are recorded separately.
A25's IsFullScreen property and underlying Overlapped capture/save in CompactOverlay are
selected but not yet implemented or validated. Examples below use the selected surface,
not the earlier prototype's PresenterKind property.
A26 selects static Window.TryGetCascadedPlacementDetails(placementId), returning detached
cascaded details, not a source ID. Implementation and public-entry validation are pending.
A27 renames SaveOnClose to SaveOnly, retaining value 1 and behavior. Examples use the
selected name; the prototype code still uses SaveOnClose and its rename is pending.
A28 renames Manual to None, retaining value 2. No automatic load/cascade/save is performed;
the app need not do anything. Explicit helpers, ordinary presentation and eligible
source advertisement remain available. The code rename is pending.
A29 removes AllowShowMinimized. Reason determines minimization without a separate permission
check. The revised expectations below are unexecuted; earlier passes cover the flag-based
prototype. Implementation and fresh validation are pending.
A30 preserves IsFullScreen in WinUI explicit save, eligible save on close and static load,
independently of AllowShowFullScreen. The flag remains off by default and controls
restoration. Older records without intent load false. Revised full-screen scenarios
below are unexecuted; product code still discards intent. Implementation and fresh
validation, including storage compatibility, are pending.
Focused coverage does not prove execution of every revised example or the complete scenario table.

A15 (selected 2026-11-29) retains ordinary Win32/WinUI presentation. Apply prepares
placement without showing or activating the window; Behavior restricts that operation.
Subsequent Show/Activate may honor Windows startup or Shell policy and override the
prepared state. Normal ignores launch hints during Apply, not during Windows first Show.
Remove the A14 prepared-placement HWND marker and SW_SHOWNA bridge, including the
marker-driven WinUI call to AppWindow.Show. Do not add post-show correction.
The [ADR](../../../WinAppSDK/Src/Components/LiftedIXP/docs/window-placement/window-placement-adr.md)
records the accepted decision. Bridge removal and feasible fresh validation are complete;
the coverage limits below remain.
A22 below revises presentation specifically for Activate(AppRestart); the A15 evidence
does not validate that new exception.

A16 selects nullable-return TryCreateCascadedFrom (2026-11-29), replacing the throwing
factory for normal source races/ineligibility. Implementation and feasible fresh validation
are complete: 50 packaged assertions (11 new A16 assertions) and 14 rebuilt-original-sample
lifecycle/cross-process checks pass. The native run passes 140 parent checks, including
retained regressions. See the [A16 evidence and coverage limits](../../../WinAppSDK/Src/Components/LiftedIXP/docs/window-placement/window-placement-phase2.md#fresh-a16-implementation-and-validation).
Invalid arguments and unexpected failures remain errors. This does not select
serialization or an immutable Details redesign, and does not change A15 presentation.

A17 excludes persisting/restoring CompactOverlay itself (2026-11-29). A25 clarifies
that capturing and saving the underlying Overlapped placement while the live window uses
CompactOverlay is selected, not deferred. It returns IsFullScreen = false and never
the overlay rectangle. The prototype still skips these saves; implementation is pending.
Restoring CompactOverlay itself would need its own rectangle and remains deferred.
The final Apply error contract remains an
[open design issue](../../../WinAppSDK/Src/Components/LiftedIXP/docs/window-placement/window-placement-api-spec.md#63-open-questions).
Current prototype exceptions do not settle False versus exceptions or another result.

A18 removes All from the proposed public PlacementRestorationBehavior enum (2026-11-29),
without a replacement aggregate alias. Callers combine named permissions. Defaults and
private legacy masks are unchanged; the matched prototype implements this surface. Removing
the name does not prevent numeric all-bits masks, so future flags still need compatibility review.

A19 selects PlacementReason.AppRestart = 2 (2026-11-29), preserving snapshot state,
including minimization, without startup adjustment. Final Behavior and display adaptation
still apply. A19's default included a minimized permission; A29 removes it. A19 originally
excluded a fourth reason; A23 below supersedes that exclusion. Orchestration remains
deferred. A19 did not select desktop/presentation
changes; A22 below now does, without changing source discovery.
A18/A19 implementation and focused fresh native/packaged checks pass. Capture fidelity
limits remain: null cannot recover snapped restore intent omitted from a capture.

A20 selects static Window.TryLoadPlacementDetails(placementId) (2026-11-29), replacing
the parameterless instance method. It needs no Window instance and does not change modes;
automatic restore loads by the window's ID. Preserve app-scoped storage keys, record
layout, package-identity requirements and load results. There is no closed-window load
failure. The prototype retains ordinary Window factory activation checks: use initialized
WinUI UI-thread context, before any Window or after close. It does not promise any-thread
or before-Application.Start access. Focused packaged checks pass; genuine unpackaged
initialization is blocked before static load, so unpackaged null is not fresh runtime coverage.
Historical instance load tests do not establish A20 coverage. A20 itself left the Details factory unchanged;
A21 below selects its new shape.

A21 historically selected Create(normalRect) with physical screen coordinates, Normal/
Overlapped/empty snapped defaults, and SDK-derived current monitor metadata. Bounds with
no intersection with the selected work area are fitted as detached data; other bounds are
retained for later Apply adaptation. No window is moved/shown by creation.
Capture and static load preserve their captured/stored data under the existing policies,
including WinUI's record format and Overlapped normalization; they must not substitute
today's factory DPI/work area/device name or lose NormalRect during reconstruction.
The matched implementation and focused native/packaged checks pass; no
constructor/clone/serializer was added in that revision. A24 below replaces this public
factory with parameterless construction. Earlier A21 evidence and remaining limits are in the
[implementation notes](../../../WinAppSDK/Src/Components/LiftedIXP/docs/window-placement/window-placement-phase2.md).

A22 selects optional desktop identity and non-activating restart presentation
(2026-11-30). Matched implementation and focused native/packaged checks pass; earlier
runs do not establish this contract:

- Details adds mutable Windows.Foundation.IReference<Guid> VirtualDesktopId (`Guid?` in C#).
  Guid.Empty normalizes to null; A24 default construction initializes null. Copies and display
  retargeting preserve it.
- Capture/save/load retain the ID when available. Failed desktop-ID capture saves null,
  even over an old known ID. The existing version-1 GUID slot is used; zero loads as null.
  Load does not query today's desktops or replace historical fields.
- AppRestart and A23 NoReasonAdjustment honor a non-null ID; Normal/AppLaunch ignore it without editing
  Details/storage. No permission flag is added. A failed/missing desktop move is best
  effort, not failure of the overall placement solely for that move; retain geometry/state
  and the supplied ID without rollback.
- Apply does not show or request activation/foreground. Direct AppWindow restart callers
  follow ApplyPlacement(details, AppRestart) with Show(false). WinUI callers use
  Activate(AppRestart), which presents without requesting activation/foreground on
  every such call, including no-data/no-ID and all placement modes. Later calls do not
  replay placement; already-active windows are not explicitly deactivated. Ordinary
  later Activate() retains ordinary behavior.
- Current-desktop cascade eligibility and cascade-first discovery remain unchanged.
  Process/session restart orchestration and the broader A17 error policy remain open.
  Fresh fallback Windows 17763 checks verify pre-show desktop requests after first
  presentation. Hidden membership readback and modern geometry-path coverage are not established.

A23 selects PlacementReason.NoReasonAdjustment = 3 (2026-11-30), not the default.
Normal remains 0 and is supplied by parameterless Activate(). NoReasonAdjustment
preserves snapshot state, ignores startup hints and honors the optional ID, like
AppRestart during Apply. Validation, final Behavior restrictions, display/DPI fitting and
capture fidelity limits still apply. WinUI Activate(NoReasonAdjustment) instead retains
ordinary presentation/activation. Existing first-automatic-placement eligibility remains;
it adds no automatic load/cascade in None/SaveOnly or AppLaunch-style explicit
baseline preparation, and later calls do not replay Apply. Implementation and focused
checks pass; old numeric-3 rejection results describe the earlier enum.

A24 selects mutable Details with only public AppWindowPlacementDetails() (2026-11-30).
Remove Create(normalRect), not the nullable cascade factory or capture/load. Construction
queries no displays, desktop membership or window and fits no bounds. Initial values
are Normal/Overlapped, zero rectangles/DPI, empty DeviceName and null VirtualDesktopId.
These are literal incomplete data, not a default-resolution marker. Populate consistent
fields before Apply/retarget validation; copies assign all eight fields without current
monitor queries. Immutability/editing helpers are not selected. Implementation and focused
construction/reconstruction checks pass; A21 factory tests do not establish A24.

Fresh A22-A24 packaged coverage passes 291 checks plus 10 initialized-apartment/pre-Window
static checks. It covers actual desktop destinations after first presentation for all four
reasons, restart foreground preservation, mode/no-ID/later/already-active paths, failed-ID
capture/null overwrite, historical load, and the actual sample MyStore.cs eight-field
roundtrip under monitor/desktop-query failure. Native coverage passes 413 parent checks,
32 genuine STARTUPINFO child summaries and 14 separate hidden-request desktop checks.
The 32 children include retained presentation cases and all six states with min/max hints
for both AppRestart and NoReasonAdjustment. Fresh retained brokered cases pass 12 cases/101
checks, but are not genuine WinUI startup-hint coverage. The rebuilt original sample passes
14 cross-process cascade/fallback cases with loaded-binary hash verification. The original
sample was restored, installed hashes checked, temporary desktop/fixtures removed and VM
released. See the [fresh evidence and limits](../../../WinAppSDK/Src/Components/LiftedIXP/docs/window-placement/window-placement-phase2.md#fresh-a22-a24-implementation-and-validation).

Runtime coverage uses fallback Windows 17763 with one 96-DPI display. Modern geometry
path, physical multi-monitor/high-DPI behavior, TAEF execution, genuine WinUI min-startup
callbacks and unpackaged Application.Start coverage remain unverified or previously
blocked before callback. MinimizedFromSnapped capture fidelity and A17's error policy remain open.

Historical A18-A21 packaged coverage passed 166 general assertions and 9 in a separate
before-first-Window process. Twelve retained brokered startup cases pass 101 assertions,
but use ordinary SW_SHOW, not genuine min/max injection. The rebuilt original sample
passes 14 lifecycle/cross-process checks with matching current modules; restoration and VM
release are confirmed. Native genuine-startup coverage remains separate. Controls test
source compiles, but canonical test bodies, genuine unpackaged storage-null, genuine
WinUI startup min/max, and physical high-DPI/multi-monitor coverage remain blocked or
unverified. MinimizedFromSnapped capture fidelity and A17's final error policy remain open.

Historical A13 validation includes 32 packaged WinUI assertions and
14 packaged cross-process sample checks. Native placement/reason probes also passed.
The persistent regression assembly built, but the focused TAEF attempt was blocked by
dependency loading (0x8007007E), before test execution. No fresh monitor-hint runtime or
multi-monitor topology coverage was added. These counts are not A14 validation.

A14 validation before the A15 decision includes a rebuilt API, 104 parent-run checks, and eight real
startup first-presentation children. The expanded children verify normal restoration
after startup minimization when maximization is disallowed, for saved and null baselines.
Legacy startup behavior also matches preserved A13 binaries in four numeric-policy cases
with saved Normal records. Twelve additional old/new children with saved-Min records and
no STARTF_USESHOWWINDOW override restore Normal across six policies, including roundtrip
and read-modify-write.
Synchronous caller edits during fullscreen exit do not change the in-flight entry snapshot
or get overwritten by application.
This is native SDK evidence, not execution of the WinUI scenario table below. Current
WinUI core, projections, controls regression DLL, merged metadata, component package, and
sample MSIX have been rebuilt. A fresh packaged general probe passes 39 assertions for
mutable retargeting, invalid reasons/DPI, null/current-max, and fullscreen state/geometry/focus
with hash-matched current native/WinUI components. This is probe-harness coverage, not
runtime use of the restored original sample. Separate original-sample lifecycle/cascade
checks now pass all 14 assertions with distinct process IDs and loaded current DLL hashes;
this is not execution of the complete scenario table.
Twelve brokered first-activation children also pass 113 assertions, but all receive
SW_SHOW, not injected min/max. They cover reason/mode/prepared/null and later activation
behavior, not end-to-end WinUI startup minimization/maximization. Those injected-startup
harnesses currently block before the Application.Start callback.
Native TAEF test-body execution remains package-registration blocked by missing canonical
host resources.pri (0x80073CF9, extended 0x80070002, before MRTDataPopulated). Its refreshed
attempt reports one Blocked test and zero Passed/Failed. The host EXE links, but the full
host project fails later in controls packaging with WMC1007; compilation and hosting
attempts are not test-body passes.
The changed native OneTest Functional placement sources also pass a focused compile;
the complete Functional project remains dependency-blocked, and this is not runtime coverage.
Retargeting near-Int32Max geometry to a physically higher-DPI monitor remains untested;
the available monitor DPI is 96.
All counts above describe the earlier implementation, including its presentation bridge;
they must not be reused as A15 post-Show coverage.

Fresh A15 builds pass for the native SDK, WinUI core, controls DLL, component package,
and original sample. The marker, special presentation helper, ShowCommon redirect,
and marker-driven WinUI call to AppWindow.Show are removed; ordinary show-command
selection and activation conditions remain.

Fresh artifacts record 104 native parent-run checks, eight genuine native startup
children, 39 packaged general WinUI assertions, 101 brokered first-activation assertions
across twelve children, and 14 original-sample lifecycle/cascade checks. These are new
A15 runs, not relabeled A14 evidence. Native before/after records capture startup flags=1,
show=2 or 3, and ordinary SW_SHOW (5). Prepared Normal can remain Normal in these runs:
Windows policy may override preparation, but is not required to do so. Apply-time
restrictions remain checked separately from post-Show state consistency.

All brokered WinUI children still receive SW_SHOW, not injected min/max. Genuine WinUI
startup, native TAEF bodies, full Functional, and physical higher-DPI retarget coverage
remain limited as described above. The full scenario table is not newly validated.
The original sample is restored, current payload hashes are recorded, no backup or
sample processes remain, and VM ownership is released. Fresh result files are named
`a15-native-final-results.json`, `a15-native-first-final-results.json`,
`a15-winui-general-results.json`, `a15-winui-brokered-results.json`,
`a15-original-sample-results.json`, and `a15-final-vm-hashes.json`.

The WinUI prototype implementation, tests, `Samples\WindowPlacementApp`, and this
scenario document live together on `user/jessecol/window-placement-prototype`.
The examples and expected behavior below are self-contained and do not require
access to the cross-repository design notes.

Three modes, set with `Window.PlacementMode`:

| Mode | First `Activate` | Close |
|---|---|---|
| `RestoreAndSave` (default) | Cascades from an eligible matching live window, or loads saved placement, then applies details with `AppWindow.ApplyPlacement`. | WinUI saves. |
| `SaveOnly` | No automatic load/cascade. Ordinary activation does not reapply placement; explicit AppLaunch processes current placement. Windows presentation policy may override the result. | WinUI saves. |
| `None` | Same first-activation behavior as SaveOnly; the app need not apply placement. | No automatic save. Explicit SavePlacementDetails remains available. |

Normal and AppLaunch first un-minimize the snapshot baseline. AppLaunch then incorporates
startup hints; Behavior restricts maximized, snapped and full-screen intent last. The default
permits maximized and snapped intent, not full screen. No flag filters minimization.
AppLaunch honors startup minimization; AppRestart and NoReasonAdjustment preserve
snapshot minimization. Behavior still filters underlying restore intent.
A22/A23 add desktop movement for those reasons without a permission
flag; Normal/AppLaunch ignore the optional ID. Process/session orchestration remains deferred.

The selected default raw mask is 0x0d. It includes unnamed reserved 0x8 for private legacy
startup handling; ApplyPlacement ignores that bit and removed 0x10. AppLaunch alone selects startup
adjustment. Untouched legacy policy keeps 0x0d. Assignments write the raw value to both
policies; the new default no longer adds the former 0x10 permission to the legacy policy.
Legacy initialization still removes saved minimization before applying policy.

Terms used below:

- **STARTUPINFO** contains process-launch hints, including a show state and a possible
  monitor hint. For example, a shortcut can request a minimized start.
- **PlacementReason** is required by AppWindow.ApplyPlacement.
  Normal = 0 un-minimizes the baseline without launch hints. AppLaunch = 1 does that, then
  incorporates existing startup show-state and valid monitor hints. AppRestart = 2
  and NoReasonAdjustment = 3 preserve snapshot state without startup adjustment and
  honor the optional desktop ID. Only Activate(AppRestart) selects non-activating
  WinUI presentation. Activate() supplies
  Normal for automatic placement; Activate(AppLaunch) forwards explicit launch context.
  There is no public startup gate. A valid HMONITOR in STARTUPINFO.hStdOutput retargets
  placement to that monitor. Undefined reasons fail with E_INVALIDARG before mutation.
  These are preparation rules. Later Windows presentation policy is not constrained.
  After first activation completes, later activation does not replay placement or startup
  adjustment. An incomplete first attempt can retry if the window remains open, without
  rolling back partial changes. A22's non-activating Activate(AppRestart) presentation
  applies even on later calls and when automatic placement is ineligible.
- **Typed snapshot** has six windowed states: Normal, Maximized, Minimized, Snapped,
  MinimizedFromMaximized, and MinimizedFromSnapped. IsFullScreen records full-screen
  intent separately. State and rectangles describe the underlying windowed placement.
  CompactOverlay capture/save uses the underlying Overlapped placement with false.
  SnappedRect and AllowShowSnapped are the public snapped names.
- **Detached mutable data** means property edits and in-place MoveToDisplayArea do not move a
  window or save anything. ApplyPlacement prepares a working copy, validates complete input
  before live mutation, and does not modify the object. Use one owning thread or external
  synchronization, not concurrent reads/edits.
- **Null placement** means use this target's current placement as the baseline. It is not
  a skipped operation, a cleared record, or a request for new Windows-default bounds.
- **Work-area offset** is the window's position relative to the top-left corner of its display's
  work area. The work area is the display minus the taskbar.
- **Released AppWindow** means the AppWindow in a released WinAppSDK, without the prototype
  changes. The placement APIs there are experimental.
- **Scenario names** (like `restore-maximized`) are stable IDs. Don't rename them. To evaluate a
  different design, fork this doc and keep the names, so the two docs compare scenario by
  scenario. Adding new scenarios is fine.

Cascading is included in the release proposal. See [Cascade](#cascade). Packaged A13
cross-process checks and other prior results below are historical evidence, not A14 runs.

Status key:

| Status | Meaning |
|---|---|
| Supported | Historically demonstrated before A14 by a test or manual sample check. Not released support or a new A14 pass. |
| App-managed | The app does the work with public APIs, including the proposed ones. WinUI doesn't test it. |
| Open | We want it, but it doesn't work yet, or the behavior isn't decided. |
| Deferred | Not planned for phase 2. |

Tests are in `dxaml\test\native\external\controls\window\WindowIntegrationTests_Placement.cpp`
in this branch. "Manual check" means we checked it by hand with `Samples\WindowPlacementApp`.
These coverage references describe prior prototype runs, not new runs
or validation of the current `main` branch.

Code samples are C#. A scenario has a sample only when the app has to do more than this:

```cs
window.PlacementId = "Main";
window.Activate();
```

## Summary

| Scenario | Status | Prior evidence (not A14 execution) |
|---|---|---|
| `first-launch-no-data` | Supported | `WindowPlacementFallbackWithoutSavedPlacement`, manual check |
| `restore-normal` | Supported | `WindowPlacementRestoreNormal`, `WindowPlacementPersistMovedBounds`, manual check |
| `restore-maximized` | Supported | `WindowPlacementRestoreMaximized`, manual check |
| `restore-only-on-first-activate` | Supported | `WindowPlacementRestoresOnlyOnFirstActivation`, `WindowPlacementSettingIdAfterActivationDoesNotRestore` |
| `no-placement-id` | Supported | `WindowPlacementClearingIdDisablesSaving` |
| `save-on-every-close-path` | Supported | `WindowPlacementSavesOnlyConfirmedSessionEnd`, `WindowPlacementSavesFinalCloseHandlerChanges`, `WindowPlacementSavesOnDestroy`, `WindowPlacementSavesDuringNativeDestruction`, `WindowPlacementSavesDuringSentMessages` |
| `bad-saved-data` | Supported | `WindowPlacementRejectsInvalidRecords`, `WindowPlacementRecordCompatibility`, `WindowPlacementReportsHashCollision` |
| `restore-minimized-default` | Supported (historical un-minimization) | `WindowPlacementRestoreMinimizedNormal`, `WindowPlacementRestoreMinimizedMaximized`, manual check |
| `restart-keep-minimized` | A19 checks pass; A29 removal of permission pending | Preserve minimization; filter underlying restore intent. Revised no-permission checks below are unexecuted |
| `startupinfo-minimized` | A29 selects no permission check; implementation/validation pending | A15 retains Windows presentation policy; earlier flag-based passes do not validate A29 |
| `startupinfo-minimized-no-data` | Selected via null/current baseline | A14 runtime coverage required |
| `startupinfo-maximized` | Open | Not tested |
| `restart-same-virtual-desktop` | Implemented; focused fallback-17763 checks pass | ID roundtrip, pre-show request verified after presentation, failure fallback and restart presentation covered; hidden membership readback/modern geometry path not established |
| `neutral-placement-context` | Implemented; focused native/packaged checks pass | Same Apply rules as AppRestart, with ordinary WinUI presentation; public-entry reason forwarding and unchanged default covered |
| `fullscreen-not-restored` | Default remains windowed; revised A30 storage checks pending | Earlier `WindowPlacementDoesNotRestoreFullScreen` passes do not validate saved-intent retention |
| `maximized-then-fullscreen` | Default remains windowed; revised A30 checks pending | Underlying maximized-state preservation; saved full-screen intent now retained |
| `fullscreen-before-first-activate` | Supported | `WindowPlacementSkipsUnsupportedPresenters` |
| `app-restores-fullscreen` | A30 automatic restoration through permission flag selected; pending | Earlier sample's separate setting does not validate the revised example |
| `restore-snapped` | Supported | `WindowPlacementRestoreSnapped` |
| `restore-minimized-snapped` | Open | `WindowPlacementDocumentsMinimizedSnappedCaptureLimitations`, `WindowPlacementRestoreMinimizedSnapped` |
| `cascade-same-process` | Open (persistent tests compiled; execution blocked) | Native factory checks passed; automatic same-process discovery needs separate coverage |
| `cascade-new-process` | Supported by historical packaged sample checks | A13: 14 checks including source precedence, topmost selection, shared groups and concurrent initialization |
| `no-cascade-by-default` | App-managed (automatic behavior changed) | `WindowPlacementCascadeEligibility`: opt out with `SaveOnly` or `None` |
| `multiple-ids` | Supported | `WindowPlacementSavesUsingCurrentId`, `WindowPlacementIdsAreCaseSensitive` |
| `app-loads-and-applies` | Supported | `WindowPlacementModes`, manual check |
| `app-reads-after-activate` | Implemented A20; focused packaged checks | Explicit IDs, before-first-Window and after-close loading, initialized WinUI UI-thread context; compiled controls tests are not body execution |
| `app-creates-placement` | Implemented; focused native/packaged checks pass | Query-free constructor, literal defaults, incomplete rejection and eight-field copying/reconstruction under monitor/desktop-query failure |
| `app-saves-now` | Supported | `WindowPlacementSavePlacementDetails` |
| `app-overrides-size` | Supported | `WindowPlacementActivatedCanOverrideSize`, `WindowPlacementSizeChangedCanOverrideRestoredSize` |
| `app-own-storage` | App-managed | Not tested |
| `tool-window-beside-main` | App-managed | Not tested |
| `terminal-cell-sizing` | App-managed | Not tested |
| `fit-offscreen-bounds` | Supported | `WindowPlacementFitOffscreenBounds` |
| `fixed-size-window` | Supported | `WindowPlacementRespectsFixedSizing` |
| `display-changes` | Supported | `WindowPlacementPreferSameNameDisplay`, `WindowPlacementAdaptToReplacementDisplay`, `WindowPlacementPreserveLogicalSize`, `WindowPlacementMigratesChangedWorkArea` |
| `launch-on-display-hint` | Open | Not tested |
| `fallback-to-primary-display` | App-managed | Sample app only: a faked `DeviceName` on one display, and a real second display removed. No integration test. |
| `no-flash-on-apply` | Open | Manual check (stays hidden only) |
| `restore-z-order` | App-managed | Not tested |
| `compact-overlay` | Exclusion selected (A17); underlying capture and error reporting open | `WindowPlacementSkipsUnsupportedPresenters` covers the existing skip behavior, not underlying-placement capture. |
| `unpackaged-app` | Deferred | None |
| `intentionally-off-screen` | Deferred | None |

## Basic save and restore

Scenario `first-launch-no-data`

The first time an app runs on a machine, there's no saved data. That's normal, not an error.

1. Open a window with a `PlacementId` that has no saved record
2. Assert: Window opens where the app put it. If the app didn't set a size or position, Windows picks the default.
3. Assert: `TryLoadPlacementDetails` returns null
4. Move and resize the window, then close it
5. Re-open the window with the same id
6. Assert: Window opens normal, at the bounds from (4)

Scenario `restore-normal`

Unless stated otherwise, restore-state scenarios below assume no conflicting Windows
startup or Shell presentation policy. Their expected shown state is not a guarantee
that PlacementRestorationBehavior overrides Windows.

1. Open window, move and resize it fully inside the work area, then close it
2. Re-open window
3. Assert: Window is normal, with the bounds from (1)

Scenario `restore-maximized`

WinUI keeps the maximized state and the normal bounds separately.

1. Open window, move and resize it fully inside the work area
2. Maximize window, then close it
3. Re-open window
4. Assert: Window is maximized
5. Restore window
6. Assert: Window bounds are the bounds from (1)

> **STARTUPINFO.** Pass AppLaunch to the first Activate for automatic placement, or to
> ApplyPlacement for manual placement. Startup hints are subject to Behavior during Apply.
> Neutral commands such as SW_SHOW keep the baseline during preparation. Under A15,
> ordinary Windows first-show or Shell policy may still change the prepared state.
> Restore-state scenarios assume no conflicting presentation policy unless stated otherwise.

Scenario `restore-only-on-first-activate`

WinUI applies the saved record once, on the first `Activate`. Later calls only show or activate.

1. Open window with a saved record and call `Activate`
2. Move and resize the window, then call `Activate` again
3. Assert: Window keeps the bounds from (2)
4. Open a new window without an id and call `Activate`, then move it
5. Set `PlacementId` to an id that has a record, then call `Activate` again
6. Assert: Window keeps the bounds from (4). WinUI doesn't restore after the first `Activate`.

Scenario `no-placement-id`

A window with no `PlacementId` gets no save and no restore. Clearing the id before close turns off
saving for that window.
Default Activate performs no new placement operation without an ID. The new first
Activate(AppLaunch) can still prepare the current-window baseline without storage.

1. Save a placement for id "main"
2. Open a window with id "main", move it
3. Clear the id, then close the window
4. Assert: The record still has the bounds from (1)

```cs
// For example, a "don't remember window position" setting.
window.PlacementId = "";
```

Scenario `save-on-every-close-path`

WinUI saves no matter how the window goes away. The usual save limits still apply: WinUI doesn't
save a window that was never activated or a window that started full screen
(see `fullscreen-before-first-activate`). Under A25, saving in CompactOverlay captures the
underlying Overlapped placement; the prototype still skips those saves.

| Close path | Expected |
|---|---|
| `Window.Close` | Saves |
| User closes the window | Saves |
| `WM_ENDSESSION` with TRUE (logoff, shutdown) | Saves |
| `WM_ENDSESSION` with FALSE (shutdown canceled) | Doesn't save |
| `DestroyWindow` without `Close` | Saves |
| Window destroyed during a sent message | Saves |
| App moves the window in its `Closed` handler | Saves the moved bounds |

Not tested: process killed. Nothing saves. Use `SavePlacementDetails` (`app-saves-now`) if that
matters.

Scenario `bad-saved-data`

A bad record must never break the window. WinUI ignores it and opens the window as if there were
no saved data.

1. Write a bad record for the id: future version, zero or out-of-range DPI, empty or huge rects,
   unknown state, snapped state with no snap rect, wrong size, not binary
2. Open window with the id
3. Assert: Window opens at the app's size or the OS default, as in `first-launch-no-data`
4. Assert: A record for a different id in the same storage slot is not used

## Minimized windows and restart

Scenario `restore-minimized-default`

A user who closed a minimized window still expects to see it on the next launch.

1. Open window, move and resize it (optionally maximize it)
2. Minimize window, then close it without restoring it
3. Re-open window with the default `PlacementRestorationBehavior`
4. Assert: Window is not minimized. It is maximized if it was maximized before (2), otherwise normal
5. Assert: Normal bounds are the bounds from (1)

Scenario `restart-keep-minimized`

Implemented A19, with focused native/packaged checks and retained capture limits. A29 removes
the permission check; these revised no-permission expectations remain unexecuted.
Normal and AppLaunch un-minimize saved input; AppRestart preserves minimization while
Behavior filters underlying restore intent. The following checks concern preparation, not process/session
restart orchestration or a promise that later Windows presentation cannot change state:

1. Open window, move and resize it
2. Minimize window, then close it without restoring it
3. Create a hidden window in SaveOnly or None mode; load the saved Details
4. Call ApplyPlacement(details, PlacementReason.AppRestart)
5. Assert before presentation: It remains hidden and inactive, with the saved minimized
   state and underlying restore intent prepared
6. Repeat for Minimized, MinimizedFromMaximized, and MinimizedFromSnapped.
   Use valid supplied snapshots for these checks; minimized-from-snapped capture
   remains unreliable
7. With PlacementRestorationBehavior.None, assert Minimized with Normal underlying
   restore intent. Repeat with the reserved 0x10 bit set; it must not change the result
8. Supply genuine startup hints and verify AppRestart ignores them during Apply
9. Call Activate(AppRestart); assert it does not request activation/foreground.
   Fresh A22-A24 packaged checks cover this presentation step; earlier A19 passes do not.

Do not use state permissions as a restart switch. They do not change reason normalization.

Scenario `neutral-placement-context` (A23; implemented with focused fresh checks)

1. Construct/populate or load valid Details with a minimized state and known desktop ID.
2. ApplyPlacement(details, PlacementReason.NoReasonAdjustment). Assert input is unchanged,
   startup hints are ignored and state is preserved subject to final Behavior restrictions.
3. Verify the optional desktop ID is honored with the same best-effort failure behavior as
   AppRestart. This is not a promise of exact pixels or successful desktop arrival.
4. Repeat with ApplyPlacement(details, AppRestart); assert the same placement rules.
5. In eligible RestoreAndSave first activation, forward NoReasonAdjustment through Apply.
   In None/SaveOnly, explicitly Apply then use ordinary Activate().
6. Verify Activate(NoReasonAdjustment) retains ordinary presentation/activation rather than
   AppRestart suppression. On later calls, do not replay Apply.
7. Verify parameterless Activate() still supplies Normal, and undefined reasons such as
   4/-1/99 fail rather than treating the new valid value 3 as undefined.

Scenario `startupinfo-minimized`

A launcher (like a shortcut set to "Run: Minimized") can ask for a minimized start. That request
overrides the prepared saved state when the app supplies AppLaunch, in any mode.
No separate permission check filters the request during Apply (A29; validation pending).
Subsequent presentation uses ordinary Windows behavior and can minimize independently of PlacementReason.
The app chooses its launch window; WinUI does not detect it.

1. Open window, move and resize it, close it
2. Launch the process minimized (STARTUPINFO `wShowWindow` = `SW_SHOWMINNOACTIVE`)
3. Open window with Activate(AppLaunch), or ApplyPlacement(details, AppLaunch) then Activate()
4. Assert: Window is minimized
5. Restore window
6. Assert: Window bounds are the bounds from (1)

Startup minimization also applies with PlacementRestorationBehavior.None; verify the
prepared minimized state before Show separately from Windows presentation (A29, unexecuted).
Pass AppLaunch for the launch window:

```cs
var window = new MainWindow();
window.PlacementId = "Main";
window.Activate(PlacementReason.AppLaunch);
```

For app-controlled placement, use ApplyPlacement(details, AppLaunch) followed by Activate().
Combining it with first Activate(AppLaunch) requests a second startup preparation from
current placement; the calls are not deduplicated. Later Activate does not replay initial
placement or startup adjustment.

Scenario `startupinfo-maximized`

> Same context rule as startupinfo-minimized, in all modes. The default
> `PlacementRestorationBehavior` includes `AllowShowMaximized`, so we expect the window to open
> maximized when normal Windows presentation honors that request. If the app removes
> AllowShowMaximized, Apply rejects the maximize request before Show. Under A15, Windows
> can still maximize during presentation. Test pre-Show Apply state separately from
> post-Show Windows policy; the flag is not a final presentation guarantee.

1. Open window, move and resize it, close it normal
2. Launch the process maximized (STARTUPINFO `wShowWindow` = `SW_SHOWMAXIMIZED`)
3. Open window in SaveOnly mode, applying the saved details with PlacementReason.AppLaunch
4. Expected: Window is maximized
5. Restore window
6. Expected: Window bounds are the bounds from (1)

Scenario `restart-same-virtual-desktop`

> **Selected A22; implemented with focused fresh checks on fallback Windows 17763.** No new restoration
> flag is added. AppRestart and A23 NoReasonAdjustment honor the optional ID;
> Normal/AppLaunch ignore it.

1. Move a window to desktop 2. Capture/save; assert the ID is retained through close and static load.
2. With the user on desktop 1 and no eligible live cascade source, create a hidden window.
   Call Activate(AppRestart) in RestoreAndSave mode with the saved PlacementId.
3. If desktop movement succeeds, assert membership is desktop 2, geometry/state is restored,
   and presentation does not request activation/foreground or bring the user to desktop 2.
   Record membership separately from Apply's result; success does not guarantee a desktop move.
4. Repeat with None/SaveOnly: load and ApplyPlacement(details, AppRestart), then
   Activate(AppRestart). Verify there is no second automatic placement.
5. Repeat with direct AppWindow: ApplyPlacement(details, AppRestart), then Show(false).
6. With Normal/AppLaunch, assert no desktop move and no change to the supplied/stored ID.
7. With a deleted target or a failed move, retain geometry/state and the supplied ID,
   without rollback or overall failure solely for the desktop move.
8. Verify null/Guid.Empty semantics, old zero-GUID records, and failed desktop-ID capture
   saving null over an old ID. Copies/private reconstruction/retargeting preserve a known ID.
9. Verify Activate(AppRestart) does not request activation/foreground on the current
   desktop, without any ID/data, in every mode, and on later calls without replaying Apply.
   It does not explicitly deactivate an already-active window; ordinary later Activate()
   retains ordinary behavior.

Fresh native/packaged checks verify that the pre-show request survives first presentation.
On this target, hidden membership readback is unavailable even after a successful move;
pump boundedly for a nonzero post-presentation ID before asserting the destination.
Modern geometry-path coverage remains unverified. Prior A12 visible/nonforeground tests
are historical evidence, not the proof of this hidden-request path.

Scenario `startupinfo-minimized-no-data`

> Selected: Activate(AppLaunch) uses the current-window baseline when no saved record exists.
> App-controlled callers can use ApplyPlacement(null, AppLaunch). Actual Show/Activate state, not
> only pre-show capture, is the required runtime check.

1. Clear saved data
2. Launch the process minimized
3. Open window with Activate(AppLaunch)
4. Expected: Window is minimized

App-controlled callers need not capture a throwaway snapshot. Null privately captures the target's
current placement. Startup minimization and a valid monitor hint can adjust that baseline,
subject to Behavior, while ApplyPlacement preserves visibility and activation.

```cs
window.PlacementId = "Main";
window.PlacementMode = WindowPlacementMode.SaveOnly;

var details = Window.TryLoadPlacementDetails(window.PlacementId); // May be null.
window.AppWindow.ApplyPlacement(details, PlacementReason.AppLaunch);
window.Activate();
```

No CreateDefault marker object or required preparation helper is added.

## Full screen

WinUI preserves IsFullScreen with the underlying windowed State and rectangles (A30).
AllowShowFullScreen controls whether Apply honors that intent, including automatic
restoration. It remains off by default and does not affect save/load. These revised
scenarios are not yet executed against an A30 implementation.

Scenario `fullscreen-not-restored`

1. Open window, move and resize it
2. Switch to the FullScreen presenter, then close the window
3. Before opening another window, call TryLoadPlacementDetails for the ID. Assert
   IsFullScreen is true and the underlying state/bounds match (1).
4. With no eligible cascade source, re-open with the default Behavior (AllowShowFullScreen off).
5. Assert: Window uses the Overlapped presenter and is normal, with the bounds from (1).
   Load again before saving/closing; the stored full-screen intent must still be true.

Scenario `maximized-then-fullscreen`

The window should come back in the state it was in before it went full screen.

1. Open window, move and resize it, then maximize it
2. Switch to the FullScreen presenter, then close the window
3. With no eligible cascade source, re-open with the default Behavior (AllowShowFullScreen off)
4. Assert: Window uses the Overlapped presenter and is maximized
5. Restore window
6. Assert: Window bounds are the bounds from (1)

If the app wants the window to come back full screen, see `app-restores-fullscreen`.

Scenario `app-restores-fullscreen`

Enable AllowShowFullScreen before Activate to honor WinUI's saved full-screen intent.
Leave the flag off, or clear it if previously enabled, to use windowed placement instead.
No custom storage, explicit load, snapshot edit or Apply call is needed.
Apply keeps the window hidden; Windows presentation policy can still change its prepared
state. This A30 example is selected but not implemented or validated.

1. Open window, move and resize it, maximize it
2. Switch to the FullScreen presenter, then close the window
3. With no eligible cascade source, re-open in default RestoreAndSave mode. Enable
   AllowShowFullScreen, then call Activate; WinUI loads and applies saved details.
4. Expected with no conflicting Windows presentation policy: Window first appears full screen, without showing Overlapped first.
5. Switch to the Overlapped presenter
6. Expected: Window is maximized. Restore gives the bounds from (1).

```cs
bool honorSavedFullScreen = true; // App policy; set false to use windowed placement.
var window = new VideoWindow();
window.PlacementId = "Video";
if (honorSavedFullScreen)
{
    window.AppWindow.PlacementRestorationBehavior |=
        PlacementRestorationBehavior.AllowShowFullScreen;
}
// Use Normal instead for ordinary later windows.
window.Activate(PlacementReason.AppLaunch);
```

Additional A30 checks (not executed): save explicitly and on close while full screen,
with AllowShowFullScreen both on and off; static load must retain true in every case.
Disable honorSavedFullScreen and verify underlying state/bounds are retained. Clear
a previously enabled flag and verify the same windowed application without editing
Details. With the flag enabled, a saved false value must not force full screen.
Provide an eligible live source and verify its windowed cascade takes precedence over
saved full-screen intent, even with the flag enabled. Verify valid older records remain
readable and load false when intent is absent. A later save must capture the current
state, not retain stale full-screen intent from an earlier load.

> Calling `SetPresenter(FullScreen)` after `Activate` instead shows the window Overlapped first,
> then switches to full screen.

Scenario `fullscreen-before-first-activate`

An app that goes full screen before its first `Activate`, with no saved data, has no real normal
bounds. WinUI must not save the default `CreateWindow` rect over a good record.

1. Save a placement for the id (open, move, close)
2. Open a new window with the same id. Set the FullScreen presenter, then call `Activate`
3. Assert: Window stays full screen
4. Close window
5. Assert: The saved normal bounds are still the ones from (1)

```cs
var window = new VideoWindow();
window.PlacementId = "Video";
window.AppWindow.SetPresenter(AppWindowPresenterKind.FullScreen);
window.Activate(); // Full screen. WinUI doesn't apply the saved record.
```

## Snapped windows

Scenario `restore-snapped`

1. Open window with Windows snapping on, move and resize it fully inside the work area
2. Snap window to the left side of the display, then close it
3. Re-open window
4. Assert: Window is snapped to the left side, at about the same bounds as after (2)
5. Restore window out of snap
6. Assert: Window bounds are the bounds from (1)

Scenario `restore-minimized-snapped`

> **Open.** Same as phase 1. WinUI doesn't reliably capture the snapped bounds, or the fact that
> the window should return to snapped, when a snapped window is minimized and then closed without being restored. Restoring from a good
> minimized-from-snapped record works (`WindowPlacementRestoreMinimizedSnapped`). The gap is in
> saving.

1. Snap window, minimize it, close it without restoring it
2. Re-open window
3. Expected: Window is snapped

## Cascade

Automatic mode tries a live source before loading saved placement. WinUI finds the topmost
eligible HWND sharing its storage and case-sensitive `PlacementId`, including another process.
The source must be visible, not cloaked or minimized, on the current virtual desktop, and
using an Overlapped presenter. Maximized and snapped sources supply normal bounds.
Full-screen and CompactOverlay windows are not advertised as eligible sources.

`AppWindowPlacementDetails.TryCreateCascadedFrom(sourceWindow)` returns normal, unsnapped
details with the source's normal size and display information. PlacementEx offsets the
normal bounds using DPI-aware caption metrics and wraps at the right/bottom work-area edges.
The factory moves no window. It returns null for a nonzero source ID whose window has
closed, or for a child, hidden, cloaked, minimized, full-screen, or otherwise unusable source.
A zero ID is invalid usage; unexpected failures remain errors. An app in `SaveOnly`
or `None` can select its own source, handle a null result with another source or saved
placement, and apply the result before `Activate`.

A26 also exposes static Window.TryGetCascadedPlacementDetails(placementId). It shares
automatic group/current-desktop selection and tries the next candidate after a factory
miss. The result is detached normal, unsnapped Details with IsFullScreen = false, or null.
It does not load/save placement records, apply, show, change a window's ID/mode or
register a destination. Saved fallback is an explicit separate call:

```cs
// Initialized WinUI UI-thread context; query before creating the destination.
const string placementId = "Document";
var details = Window.TryGetCascadedPlacementDetails(placementId)
              ?? Window.TryLoadPlacementDetails(placementId);
var window = new MainWindow();
window.PlacementId = placementId;
window.PlacementMode = WindowPlacementMode.SaveOnly;
window.AppWindow.ApplyPlacement(details, PlacementReason.Normal);
window.Activate();
```

The static query has no destination argument or implicit exclusion. A later call can
select the window the app intends to place if it is already advertised. Automatic first
placement queries before advertising its destination. Requires initialized WinUI
UI-thread context, like static load, not a live Window or any-thread access.
Null/empty IDs return null; overlength IDs use the existing 260-character validation.
Unsupported unpackaged storage returns null; unexpected platform failures remain errors.
Calls do not reserve a source or position. A26 implementation/validation remain pending.

WinUI stores a random GUID per store and ID, initialized under a framework-wide per-user,
session-local mutex. A GUID-named HWND property with a marker value advertises membership;
it contains no pointer. Eligible windows advertise after first activation in every mode.
ID and presenter changes update the tag; destruction removes it. A future unpackaged storage
API need not expose an app identity. Unpackaged support remains unimplemented.

Discovery and placement are best-effort. A null factory result triggers another source or
saved placement. Unexpected platform failures remain explicit errors, not ordinary null results.
Simultaneous launches may overlap. Storage deletion can split existing tags from
new group membership. Tags are not a security boundary. Cascading replaces pre-activation
Width/Height just as saved placement does; callback size changes still win.

Scenario `cascade-same-process`

Sequential opens normally cascade rather than overlap. Simultaneous opens and best-effort
failures can overlap.

1. Open window A with id "doc" and move it
2. Open window B with id "doc" while A is visible
3. Expected: B has A's normal size and normal state, offset using caption/frame metrics at A's DPI
4. Move B and activate it again. Assert: it does not cascade or restore a second time
5. Open C with the same ID. Assert: it cascades from B if B is the topmost eligible source

Scenario `cascade-new-process`

Same as `cascade-same-process`, but B is in another process of the same app.

Scenario `no-cascade-by-default`

1. Save a placement for id "doc"
2. Open window A with id "doc", then move it somewhere else
3. Open window B with id "doc" in `SaveOnly` or `None` mode and apply the saved details yourself
4. Assert: B opens at the saved bounds from (1), not offset from A

Additional checks:

- Nonzero stale IDs and child, hidden, cloaked, minimized, full-screen or unusable sources return null.
- A zero source ID fails with E_INVALIDARG; unexpected platform failures remain explicit.
- The factory leaves source bounds, state, visibility and foreground activation unchanged.
- Offset past the right or bottom work-area edge wraps to the corresponding left or top edge.
- Hidden, cloaked, minimized, other-desktop and unsupported-presenter windows are not chosen.
- Matching live sources override saved data; unrelated or case-different IDs do not match.
- Changing/clearing an ID updates/removes membership without reapplying placement.
- App-controlled modes can provide a source but never automatically cascade themselves.
- Concurrent token initialization in separate processes yields one shared persisted group.
- Closing a source during discovery falls back without blocking window creation.

Additional A26 acceptance checks (not executed):

- Query before constructing any Window in initialized WinUI context; do not require a destination.
- In None/SaveOnly, explicit query returns the same eligible source's cascaded data
  without enabling automatic placement. Load saved details only after a null result.
- Return null for no eligible group source even if a saved placement record exists.
- Retry the next eligible candidate when the first disappears; preserve explicit unexpected errors.
- Do not implicitly exclude an already-advertised window with the supplied ID.
- Leave source windows, placement records, Window modes/IDs and presentation unchanged.

## Multiple ids

Scenario `multiple-ids`

Each id has its own record. Ids are case-sensitive. WinUI saves under the id the window has when it
closes.

1. Open window A with id "main" and window B with id "tools"
2. Move them to different places, then close both
3. Re-open both
4. Assert: Each window has its own saved bounds
5. Assert: Ids "Main" and "main" have separate records
6. Open a window with id "one", change its id to "two", then close it
7. Assert: The record is saved under "two". "one" has no record.

## App-controlled placement

Scenario `app-loads-and-applies`

An app can read the saved details and apply them itself, for example to center the saved size.
The app sets `PlacementMode` = `SaveOnly`, so WinUI stays out of the way on `Activate`.

1. Save a placement for the id
2. Open a new window with the same id. Set `PlacementMode` = `SaveOnly`, then call
   `TryLoadPlacementDetails` before the first `Activate`
3. Place the window itself. Either call `AppWindow.ApplyPlacement` with the details (optionally
   changed), or ignore them and call `MoveAndResize`
4. Call `Activate`
5. Assert: Window has the app's placement from (3). WinUI doesn't apply the saved record.
6. Close window
7. Assert: WinUI still saves the placement on close. (In `None` mode it doesn't.)

`TryLoadPlacementDetails` does not change the mode. In `RestoreAndSave`, first `Activate`
still discovers a live cascade source before loading saved placement, even if the app loaded
details explicitly.

This example centers the saved size within its saved work area. AppWindow then adapts
the placement to the current displays.

```cs
var window = new MainWindow();
window.PlacementId = "Main";
window.PlacementMode = WindowPlacementMode.SaveOnly;

AppWindowPlacementDetails saved = Window.TryLoadPlacementDetails(window.PlacementId);
if (saved != null)
{
    RectInt32 work = saved.WorkArea;
    RectInt32 r = saved.NormalRect;
    r.X = work.X + (work.Width - r.Width) / 2;
    r.Y = work.Y + (work.Height - r.Height) / 2;

    saved.NormalRect = r;
}
else
{
    window.AppWindow.Resize(new SizeInt32(1200, 800));
}
window.AppWindow.ApplyPlacement(saved, PlacementReason.AppLaunch);
window.Activate();
```

Scenario `app-reads-after-activate`

1. Save a placement for the id
2. Open window with the same id and call `Activate`
3. Call `Window.TryLoadPlacementDetails(window.PlacementId)`
4. Assert: It returns the saved details
5. Close the window, then load the same ID statically; assert the saved record is still available
6. Load a saved ID before creating any Window; assert no activation or placement-mode side effect
7. Verify null/empty ID, missing/invalid record and unpackaged storage return null;
   overlength IDs follow existing argument validation, and case-different IDs remain distinct

Scenario `app-creates-placement` (A24; implemented with focused fresh checks)

1. Call new AppWindowPlacementDetails() without creating a Window. Assert Normal state,
   Overlapped presenter, zero rectangles/DPI, empty DeviceName and null VirtualDesktopId.
2. Verify construction performs no display/desktop/window query or fitting, including
   under monitor-query failure. Assert no public Create overload remains.
3. Apply or retarget the initial incomplete object; verify rejection before live changes.
   Populate consistent fields and verify ordinary validation/use. Empty fields must not
   silently request Windows defaults; Apply(null, reason) remains a separate baseline path.
4. Rebuild/copy a stored snapshot by assigning all eight properties after default
   construction. Assert historical work area/DPI/device name/bounds and optional ID are
   preserved without current-monitor dependencies or construction-time fitting.
5. Load that valid stored snapshot statically before Window creation and after close in
   initialized WinUI UI-thread context. Assert no live-monitor/desktop query during
   reconstruction. Invalid records retain the null-result contract.

The earlier A21 factory fitting/default/error checks remain historical evidence only.

Scenario `app-saves-now`

An app can save at a time it chooses, for example before a risky operation, so a crash doesn't
lose the user's layout.

1. Open window with an id, move it
2. Call `SavePlacementDetails`
3. Assert: The record has the bounds from (1), without closing the window
4. Maximize window, call `SavePlacementDetails`
5. Assert: The record is maximized, with the normal bounds from (1)
6. Switch to CompactOverlay, move it, call `SavePlacementDetails`
7. Assert: WinUI captures and writes the underlying Overlapped placement with
   IsFullScreen = false, preserving its bounds and state from (4), not the moved overlay
   rectangle. This A25 expectation is pending implementation; unchanged stored bytes
   alone do not prove that a new save occurred.
8. Assert: `SavePlacementDetails` with an empty `PlacementId` does nothing
9. Assert: `SavePlacementDetails` after the window closes throws `E_INVALID_OPERATION`

Not tested: kill the process after (2) and check that the next launch uses the saved record.

Scenario `app-overrides-size`

The app can change the size in its `Activated` or `SizeChanged` handler. The app's size wins over
the restored size.

1. Save a placement for the id
2. Open window with the id. In the first `SizeChanged` (or `Activated`), set `Width` and `Height`.
3. Assert: Window has the app's size from (2)

```cs
bool sized = false;
window.SizeChanged += (s, e) =>
{
    if (!sized) { sized = true; window.Width = 360; window.Height = 270; }
};
window.Activate();
```

Scenario `app-own-storage`

An app can keep placement in its own storage (a file, the cloud, a profile) and skip
`PlacementId`. There's no serialize API. The app stores all eight `AppWindowPlacementDetails`
properties itself.

1. Open window without an id, move it
2. Before close, call `AppWindow.GetCurrentPlacement` and store the result
3. Open a new window, call `AppWindow.ApplyPlacement` with the stored details, then `Activate`
4. Expected: Window has the bounds from (1). WinUI does nothing extra.

`MyStore` below represents the app's own serialization and storage code.

```cs
AppWindowPlacementDetails current = window.AppWindow.GetCurrentPlacement();
MyStore.Save("Main", current);

var newWindow = new MainWindow();
AppWindowPlacementDetails saved = MyStore.Load("Main");
// Use AppLaunch instead when this is the process's launch window.
newWindow.AppWindow.ApplyPlacement(saved, PlacementReason.Normal);
newWindow.Activate();
```

Scenario `tool-window-beside-main`

A tool window opens next to the main window instead of at its own saved spot. The tool window has
no `PlacementId`.

1. Open the main window with an id
2. Open the tool window, positioned from the main window's bounds
3. Expected: Tool window is beside the main window

```cs
main.PlacementId = "Main";
main.Activate();

var tools = new ToolsWindow(); // No PlacementId.
PointInt32 p = main.AppWindow.Position;
SizeInt32 sz = main.AppWindow.Size;
tools.AppWindow.MoveAndResize(new RectInt32(p.X + sz.Width, p.Y, 300, sz.Height));
tools.Activate();
```

> The app has to keep the tool window on screen itself. For example, put it on the left when there
> is no room on the right.

Scenario `terminal-cell-sizing`

A terminal or grid app wants a client size that is a whole number of cells.

1. Save a placement for the id
2. Open window, apply the saved placement, round the client size down to whole cells
3. Expected: Client size is a multiple of the cell size

```cs
// SaveOnly mode, so Activate() doesn't apply the saved placement again and undo the rounding.
window.PlacementMode = WindowPlacementMode.SaveOnly;

AppWindowPlacementDetails saved = Window.TryLoadPlacementDetails(window.PlacementId);
window.AppWindow.ApplyPlacement(saved, PlacementReason.AppLaunch);
if (window.AppWindow.Presenter is OverlappedPresenter { State: OverlappedPresenterState.Restored })
{
    SizeInt32 c = window.AppWindow.ClientSize;
    window.AppWindow.ResizeClient(new SizeInt32(
        c.Width - c.Width % cellWidth, c.Height - c.Height % cellHeight));
}
window.Activate();
```

> In the prototype, `ApplyPlacement` keeps a hidden window hidden, so the user doesn't
> see the resize. Released AppWindow shows the window during the call.

## Displays

Scenario `fit-offscreen-bounds`

A usable window matters more than an exact position.

1. Open a resizable window, move it partly off-screen, close it
2. Re-open window
3. Assert: Window fits inside the work area

Scenario `fixed-size-window`

1. Save a record that is bigger than the work area
2. Open a resizable window with the id
3. Assert: Window fits inside the work area
4. Open a window with `IsResizable` = false and the same id
5. Assert: Window fits inside the work area. Windows either keeps the size the window had before
   `Activate`, or applies the shrunk saved size. The test accepts either.
6. Assert: The title bar is inside the work area, so the user can move the window

> WinUI's saved record doesn't store resizability. Public typed snapshot conversion always
> enables internal resize-to-fit, so AppWindow may shrink a fixed-size window. This does
> not change OverlappedPresenter.IsResizable. There is no public resize policy in this revision.

Scenario `display-changes`

Same rules as phase 1. AppWindow's PlacementEx now does this work.

| Change | Expected |
|---|---|
| Displays rearranged | Window opens on the display with the same name, at the same work-area offset |
| Saved display removed, new one added | Window opens on an available display, at the same work-area offset |
| Scaling changed | Window keeps about the same logical size |
| No display near the saved bounds | Window opens on the nearest display, not always the primary |
| Work area changed (taskbar moved or resized) | Window keeps its work-area offset. Works for normal, maximized, snapped, and minimized-from-snapped. |

> **Known limitation.** The prototype's `ApplyPlacement` fits the window to the monitor.
> Released AppWindow didn't. Apps that rely on off-monitor or oversized windows will see a change.
> See `intentionally-off-screen`.

Scenario `launch-on-display-hint`

> A launcher can supply a valid HMONITOR in STARTUPINFO.hStdOutput. AppLaunch incorporates it
> through automatic Activate or manual ApplyPlacement, including a null/current baseline.
> An invalid handle has no effect. Fresh runtime monitor/topology coverage is distinct from
> merely verifying the source path or launch show-state.

1. Save a placement on display 1, then close the app
2. Launch the app from the taskbar on display 2
3. Open window in SaveOnly mode, applying the saved details with PlacementReason.AppLaunch
4. Expected: Window opens on display 2, at the same work-area offset

Scenario `fallback-to-primary-display`

By default, a window whose saved display is gone opens on the nearest display (see
`display-changes`). Some apps want the primary display instead. The prototype adds two
experimental helpers on `AppWindowPlacementDetails` for this: `TryGetDisplayArea()` and
`MoveToDisplayArea(DisplayArea)`. Without them, the app can't tell that the saved display is
gone, and can't redo the work-area and DPI math itself.

1. Save a placement on display 2, normal or snapped
2. Disconnect display 2
3. Open a window with the same id. The app moves the saved details to the primary display.
4. Expected: Window opens on the primary display, in the same state, with about the same
   logical size

> **Coverage.** WindowPlacementApp runs this code with Setup `ManualSaveInClosed`. It passed for
> normal and snapped windows in two setups: one display with "Fake missing display" (a fake
> `DeviceName`), and a real second display that was removed, with the primary at 96 and then
> 144 DPI. Fresh probes cover typed retargeting, including Maximized, but do not rerun
> replacement-display topology. Persistent integration cases compiled but did not execute.

```cs
var window = new MainWindow();
window.PlacementId = "Main";

// SaveOnly mode, so Activate() doesn't apply the saved placement again on the nearest display.
window.PlacementMode = WindowPlacementMode.SaveOnly;

AppWindowPlacementDetails saved = Window.TryLoadPlacementDetails(window.PlacementId);
if (saved != null)
{
    // Experimental API. Null if the saved display is not connected.
    if (saved.TryGetDisplayArea() == null)
    {
        // Experimental API. Edits these detached details in place.
        saved.MoveToDisplayArea(DisplayArea.Primary);
    }
}

window.AppWindow.ApplyPlacement(saved, PlacementReason.AppLaunch);
window.Activate(); // Shows only. SaveOnly mode.
```

## Open and deferred

Scenario `no-flash-on-apply`

> **Open.** The earlier experimental AppWindow SetCurrentPlacement showed and activated the window before
> WinUI's own show code runs. The prototype changes the call to keep the window hidden and
> inactive. A manual check confirms the window stays hidden and inactive during the call. We haven't tested
> for a visible flash with frame recording.
>
> Earlier older-Windows probes observed extra show/activate/hide messages during maximized
> placement. Those observations do not establish behavior of the current revised API.
> The current placement-only contract preserves visibility and activation; frame-by-frame
> flash coverage remains separate from checking the final hidden and inactive state.

1. Open a window with saved data and no conflicting Windows startup or Shell presentation policy.
2. Expected under that assumption: The window appears once at the prepared bounds, with no visible move. Frame-recording validation remains open.

Smaller scenarios:

| Scenario | Status | Notes |
|---|---|---|
| `restore-z-order` | App-managed | WinUI doesn't save z-order between windows. An app that cares sets it after it opens its windows, for example `docB.AppWindow.MoveInZOrderBelow(docA.AppWindow.Id)`. |
| `compact-overlay` | Underlying capture/save selected (A25); overlay restoration deferred | Capture/save the underlying Overlapped placement with IsFullScreen = false, not the overlay rectangle. Implementation is pending. Restoring CompactOverlay itself would also need its own rectangle. Final Apply error reporting remains open. |
| `unpackaged-app` | Deferred | Same as phase 1. Without package identity, `TryLoadPlacementDetails` returns null and saving does nothing. The window still opens normally. |
| `intentionally-off-screen` | Deferred | WinUI and AppWindow always fit the window on screen. An app that wants a window off screen moves it after `Activate`. |
