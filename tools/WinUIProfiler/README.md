# WinUI Profiler executable baseline

A standalone, unpackaged, Windows App SDK and .NET self-contained WinUI 3
application. Launch a packaged application by AUMID, launch an unpackaged
executable, or attach to a running process. Browse buttons supplement manual
entry. Connecting from the UI automatically uses the bundled local injector
and TAP binaries, which run native code in the selected app.

The architecture-matched native injector loads a public `IXamlDiagnostics` TAP
into the selected target. A local, same-user named pipe verifies the process
creation identity, session, nonce and correlated `hello` reply. An injector
acceptance result alone never establishes a connection. Periodic hello requests
keep the connection alive.

Only after the genuine TAP hello, an independent polling worker starts these
two live graphs:

| Graph | Series | Source and meaning |
| --- | --- | --- |
| CPU and GPU | CPU %, GPU % | NT process/system CPU snapshots with processor-group normalization; English PDH GPU Engine counters, using the busiest process engine, not their sum. |
| Process memory | Working set, private working set, private commit (MiB) | `NtQuerySystemInformation(SystemProcessInformation)` process snapshots. Commit is not resident memory. |

Metrics are acquired every 250 ms on a fixed cadence; slow acquisitions skip
missed slots without overlapping captures. Metric polling and UI updates are
independent. Connection-state, heartbeat and
new-sample notifications schedule coalesced updates on the UI dispatcher; there
is no periodic UI refresh timer. State-only notifications do not redraw unchanged
metric histories. Each live series retains at most 481 points and two minutes.
Charts start at the left and fill toward the right, then scroll over the latest
two minutes. Time labels show seconds since the first acquisition. The combined
CPU/GPU axis is `min(100, 10 * highest available utilization in the visible data)`;
an empty or all-zero window uses a 1% scale. Memory retains its independent MiB
scale. Disconnect freezes the final history and does not terminate the
target. Reconnecting starts a new metric scope. Closing the profiler cancels
connection work, joins polling and disconnects the TAP without killing the target.
Unavailable and warm-up measurements remain labelled gaps, never invented zeros.

When a live session has a recording, every acquired five-metric reading is queued
to that process's existing session writer, independently of the display ring.
The event database retains raw acquisition QPCs, the recorded QPC frequency,
PID/creation time/instance identity, percent and MiB units, sources, zero values
and explicit unavailable reasons. These readings share the session's existing
size limit; oldest readings can be trimmed with the other recorded data.
There is no decimation. Metric polling is joined before the recording closes.

Opening a saved recording shows its latest retained **Process metrics** charts.
**Earlier**, **Later** and **Latest** navigate retained windows. Each read and
chart is bounded to two minutes and 481 acquisitions; keyset paging also exposes
earlier readings when more than 481 share a time window. Labels remain seconds
since the original first acquisition, and the panel identifies budget trimming.
If an actively written recording trims a displayed page before navigation,
charts reopen the latest retained window instead of reporting an empty history.
Older recordings and imported ETL traces explicitly report metrics **not recorded**,
not invented zeros. Changing recordings or starting another target clears the
previous charts, including pending saved-file reads.
Metric charts follow the same selected session source as the other tabs: a new
live recording replaces a file opened during connection setup, while explicitly
opening a file during an active recording keeps that file selected. Saved loading,
read-error and empty states do not display the live TAP-authentication prompt.

`ProcessMetricReadings.Payload` is a versioned JSON object. Payload version 1
defines the stable names `Cpu`, `Gpu`, `WorkingSet`, `PrivateWorkingSet` and
`PrivateCommit` rather than serializing runtime enum ordinals. Its five-value
contract is fixed; changing the recorded metric set requires an explicit payload
version. Readers also accept the initial preview's unversioned arrays using their
original 0–4 mapping. Unknown payload versions report an error instead of being
silently reinterpreted. The session schema version is unchanged.

The focused writer-to-reader and shared chart-presentation regressions run with:

```powershell
dotnet run --project .\WinUIProfiler.Tests\WinUIProfiler.Tests.csproj -c Release -- --metric-tests
```

For a real capture/close/reopen smoke, on an unlocked Windows desktop with the
built connection payloads and an unpackaged WinUI target:

```powershell
dotnet run --project .\WinUIProfiler.Tests\WinUIProfiler.Tests.csproj -c Release -- `
    --metric-integration C:\Apps\Sample.exe C:\Profiler\ConnectionPayloads C:\Evidence\MetricCapture
```

This explicitly launches the target, connects the TAP, samples for 123 seconds,
disconnects, and reopens the saved charts through `SessionSource`, including an
earlier retained window. It closes only its own target and preserves its recording
and JSON evidence. It does not automate UI input or verify chart pixels.

The chart visuals, legends and searchable target-selection dialog are declared
in XAML. Executable and trace file browsing use
`Microsoft.Windows.Storage.Pickers.FileOpenPicker`, including when elevated;
they do not use the older, brokered `Windows.Storage.Pickers` API. Cancelling a
picker preserves the existing target input.

`WinUIProfiler.Core\Ingestion\NativeMetricAbi.cs` mirrors the fixed-width C ABI
in `WinUIProfiler.Native\Exports.h`: explicit pack-8 structs, named statuses,
sources, clocks and units, and inline CPU-group/GPU-engine arrays. Native calls
use typed pointers rather than byte buffers and numeric decoding offsets.
Unsafe code is confined to synchronous native calls with bounded caller-owned
storage. Size/version, process identity, counts, reserved fields, intervals,
units, missing-value sentinels and busiest-engine validation remain enforced.
Native compile-time size assertions protect the x64 and ARM64 layouts.

This is the executable/connection/metrics baseline, not the full profiler.
While connected, the app saves the target's XAML, Direct3D11 and DirectComposition ETW events, and
the kernel's GPU memory, allocation and window focus events for it, to a session file. It can also read
them from a recorded trace (`.etl`) into a session file. The Launch tab shows
the launch's milestones, including an app's own (see
[Launch timeline](#launch-timeline)), the Frames tab its UI-thread ticks and
the regions of interest in them, the Objects tab its UI elements and
composition visuals, and the CPU (Sampled) tab its sampled call stacks (see
[CPU sampling and symbols](#cpu-sampling-and-symbols)).
There is no heap capture or instrumented-product
dependency in the app yet. The profiler UI uses its pinned SDK runtime. It
replaces the target's WinUI runtime only when it launches the target with
private WinUI DLLs (see "Profile an app with private WinUI DLLs").

## Animation observations (managed reader)

`SessionFile.ReadAnimationActivities(path)` returns typed observations from
self-describing `AnimationActivity` events on `Microsoft-Windows-XAML-Profiler`.
For live/incremental reads, use
`SessionFile.OpenSnapshot(path).ReadAnimationActivities(afterSeq, sink)` and
dispose the snapshot. Its returned cursor and `Info.CompleteFromSeq` have the
same retention contract as `Snapshot.ReadEvents`. The original fields remain in generic events;
the Animations tab reads them through views (see below).

`CurrentAttempt` describes current root/local Begin generations. Each Begin
attempt of a storyboard, animation or connected animation, including one that
fails, starts its next local generation.
`SuccessfulStart` uses **only** that row's `StartedRootTimelineId`,
`StartedRunGeneration`, and `StartedTimelineRunGeneration`, gated by
`IsStartKnown`. A late capture can therefore report current run 4 with successful
start run 3 without having captured `WucStarted`. Failed restarts never rewrite
that start; inactive/released handoffs may retain its historical identity.
Missing/zero start fields remain unknown, never inferred from current or later
events. Raw optional fields remain nullable, except the optional `SourceName`
and `DestinationName` strings, which default to empty for older events; unsigned
IDs retain all 64 bits. For connected animations, `Name` is the animation key,
`SourceName` and `DestinationName` label the endpoints, `PropertyPath` identifies
the property, and `TargetName` remains the effective target (source during
prepare, destination at accepted start and afterward).

Parent/root/base keys include recording path, PID and recorded process creation
time when available. They are recording-local, not global lifetime guarantees;
do not combine recordings or infer pointer ownership from `ObjectAddress`.
Legacy `StoryboardActivity`, other providers and manifest events remain generic.
`RequestedDelay` is milliseconds; `SourceLocation` packs line in the high 32
bits and column in the low 32 bits. `OmittedEvents` counts cumulatively suppressed
physical records per object across Begin attempts, not row deltas or animations;
`Flags` retains history-unknown (1), source-unavailable (2), truncation (4) and
downstream-unverified (8) bits. Missing/trimmed events and unavailable creation
identity limit correlation. There is no full rundown; observed WUC operations
do not prove downstream execution or completion.

Run the focused managed regressions from this directory:

```powershell
dotnet run --project .\WinUIProfiler.Tests -- --animation-tests
```

## Animations tab: active storyboards

The **Animations** tab lists the storyboards running now: those whose latest
`StoryboardActivity` state is `Active` and that no paused, stopped or filling
ancestor storyboard holds, longest running first. They are candidates to
investigate for a "VSync leak" (the screen looks idle but the UI thread keeps
waking up), of which a storyboard nobody stops is a common cause. The tab reads
only the runtime's animation bookkeeping on `Microsoft-Windows-XAML-Profiler`:

| Event | Gives |
| --- | --- |
| `StoryboardActivity` | A storyboard's run (`RunId`), state (`NotStarted`, `Active`, `Paused`, `Filling`, `Stopped` or `Destroyed`), operation, child count and whether it has an independent animation. |
| `AnimationActivity` | Every storyboard and timeline: its parent and root (`ParentTimelineId`, `RootTimelineId`), target and property, operation and `OmittedEvents`. |

So the tab shows which storyboards are active, not what is causing a VSync
leak. Its active storyboards are candidates: the bookkeeping doesn't record
which storyboard, if any, made the UI thread request a frame, or whether its
target is visible, and other sources of UI-thread work, such as timers,
`CompositionTarget.Rendering` handlers or layout, don't appear here. To confirm
a candidate, check whether the ticks stop when it's stopped.

Both use one ID space, so a storyboard's timelines are the `AnimationActivity`
rows whose parent or root is its ID. The runtime records lifecycle operations as
they happen and observes a running storyboard about once a second. It writes at
most 512 records a second over all timelines and 64 lifecycle records a run (a
storyboard's lifecycle operation is two records: `AnimationActivity` and
`StoryboardActivity`), and counts the rest in `OmittedEvents`, so a storyboard's
latest state can lag when records were omitted. A running storyboard's next
observation corrects that within about a second. The operations after which a
storyboard stops ticking (`StopRequested`, `PauseRequested`, `Unregistered`,
`Completed` and `BeginFailed`) have no later observation to correct them, so
the per-run limit never drops them. Of the shared 512 a second, the last 64 are
kept for them and for teardown records (`Destroyed`, `WucStopped`), so other
records can't crowd them out; only more than 64 of them in one second can still
be dropped. A storyboard whose final records were dropped reports nothing more,
so not even its `OmittedEvents` count changes. The tab therefore marks an active
storyboard **unconfirmed** when it wasn't observed for over 3 seconds before the
end of the recording (two observations in a row missing): it may have stopped,
or it ticks rarely, as with key frames seconds apart.

For each active storyboard the tab shows its run and the storyboard it is in,
when its latest run was first seen `Active` (later than its start when the
recording began after it), how long it has been active, its latest observation,
its child count, whether it has an independent animation, and its omitted
records. Selecting one lists its timelines, those last recorded in an earlier
run (such as ones removed before it restarted, or left behind when it moved to
another storyboard) marked and listed last, and its lifecycle records. During a
live session the tab reads the file again every 2 seconds, each time from one
snapshot, so its panes always agree. It updates its lists in place, so they keep
their scroll positions: new lifecycle records are added at the end. The summary
counts the unconfirmed storyboards, and the storyboards destroyed while active, without being stopped: a
recording that ends with the app's exit destroys every storyboard, and that
count shows the ones that ran until then.

The tab, the `animations` CLI command and these session file views read the same
rows:

| View | Rows |
| --- | --- |
| `ActiveStoryboards` | Storyboards running, the candidates to investigate: latest state `Active` and not held by an ancestor (`HeldByStoryboardId` null), with `ActiveForMs` and `SinceObservedMs` to the end of the recording (`EndMs`), and `Unconfirmed` when not observed for over 3 seconds. |
| `StoryboardStates` | Every storyboard: latest run, state and operation, `ActiveSinceMs`, `LastObservedMs`, `LastLiveState` (its latest state other than `Destroyed`) and its place in the tree. A nested storyboard's own state can stay `Active` while an ancestor holds its clock: `HeldByStoryboardId` is its nearest ancestor storyboard, at any depth, whose latest state isn't `Active`, with that `InheritedState`. |
| `AnimationTimelines` | Every storyboard and timeline: parent, root, target, property, latest operation and omitted records. Parent and root are its latest record's other than at teardown (`Destroyed` and `WucStopped` report none), so a nested storyboard later started on its own leaves its former parent's tree. Target and property come together from its latest record that names either, so a target name cleared on retargeting stays cleared. `LastRun` is its root's run generation at that record: a timeline is in its storyboard's current run when their `RootTimelineId` and `LastRun` both match. |
| `AnimationRecords` | Every `StoryboardActivity` and `AnimationActivity` record, in recording order. |

IDs and runs are unsigned 64-bit values. The views keep them exact, storing one
above 2^63-1 as its two's-complement `INTEGER`, as the GPU views store pointers;
the readers and the CLI return them as `ulong`. Each `Ms` column has a raw QPC
timestamp beside it (`Qpc`, `FirstQpc`, `LastQpc`, `StateQpc`, `ActiveSinceQpc`,
`LastObservedQpc`, `EndQpc`). A short recording can end before its QPC frequency
is known, which leaves the `Ms` columns null; the readers, the tab and the CLI
then convert the timestamps with this machine's frequency, as other session
readers do.

```powershell
dotnet run --project .\WinUIProfiler.Cli -- animations session.sqlite
dotnet run --project .\WinUIProfiler.Cli -- animations session.sqlite --storyboard 42 --json
```

To capture with WPR instead, add the provider to a profile, for example
`<EventProvider Id="XamlProfiler" Name="b3f4d2db-9f31-4f20-a04a-b9b16d5961a1" Level="5" />`,
then import the trace with `record`.
## Build and run

Requires Windows 11, Visual Studio 2022 or 2026 (any edition, including Build
Tools) with MSBuild and the x64 and ARM64 C++ build tools, Windows SDK
10.0.26100.0, .NET SDK 10.0.403 or a later 10.0 SDK, and Git. This tool has a
standalone build boundary and does not require a WinUI product build or product
initialization.

`scripts\Install-Prerequisites.ps1` checks these and lists the missing ones.
When you approve, it installs them all and asks for administrator rights once:
the .NET SDK and Git with winget, and the C++ build tools and Windows SDK with
the Visual Studio Installer, or as Visual Studio Build Tools 2022 from winget
when no Visual Studio can take them. `-WhatIf` only lists them; `-Force`
installs them without asking. Like `Profile-App.ps1`, it needs PowerShell 7.4
or later.

Run from this directory:

```powershell
.\scripts\Install-Prerequisites.ps1
.\scripts\Build-App.ps1 -Configuration Release -Platform x64
$output = (Get-Content .\WinUIProfiler.App\obj\ProfilerAppOutput.x64.Release.txt -Raw).Trim()
& (Join-Path $output 'WinUIProfiler.App.exe')
```

Use `-Platform ARM64` to cross-build an ARM64 application; `-Architecture` is an
alias for `-Platform`. Both target-architecture TAP/injector pairs are built,
hash-verified and staged in `ConnectionPayloads`, and both private WinUI
launchers in `NativeLauncher`. The first build downloads Microsoft Detours for
the launcher with git (see `WinUIProfiler.Launcher\README.md`). The host's native metric DLL
is staged beside the executable. Distribute the complete output directory,
not the executable alone.

The **Dlls** tab lists image loads observed during a live launch or attach, or in an
imported ETL. It reads the session SQLite file's `DllLoads` view. `LoadTimeMs` is
the image mapping timestamp relative to the recording start, not a load duration.
`FaultCount` counts retained hard page faults within that mapping's address range
and observed lifetime. Live hard-fault capture requires administrator rights; an
ETL must include kernel hard-fault events. A recording with hard-fault capture
enabled, live or from an ETL, shows zero when no faults were observed for a DLL. A
dash means capture was unavailable or could not be confirmed. DLLs already loaded
before capture are not listed.
The writer indexes image events in `DllImageEvents` and hard faults in `HardFaults`,
so the view reads in time proportional to the matching rows. When an image is seen
from both the Kernel-Process and classic kernel image sources, the classic row is
kept for that mapping; mappings seen by only one source are kept as they are. A hard
fault whose thread's process is not yet known is held until the thread is identified.
Kernel image, process and memory events are excluded from region event lists.
The CLI's `record` command also stores DLL loads for the selected process from an ETL,
and its `dlls` command lists a session's.

Run the event compatibility, DirectX capture/storage and snapshot resource regression checks from this directory:

```powershell
dotnet run --project .\WinUIProfiler.Tests\WinUIProfiler.Tests.csproj
```

These check object timelines across new TraceLogging and legacy manifest events,
and verify that migrated performance regions distinguish Start/Stop without
also matching legacy manifest events. Snapshot checks cover allocator deltas,
named graphics resources, untracked versus observed lifetimes, four-group
classification, missing captures and full-range 64-bit graphics comparisons.
They also run the Copilot plugin server's checks (see Copilot plugin below).
DirectX checks cover device/resource event selection, allocation ownership
(including frees written by System or DWM, late frees after handle reuse,
out-of-order Starts and allocations shared through rundown),
process isolation, original ETW IDs/versions, and lossless 64-bit handles in
stored payloads and readable JSON. Processed-index checks cover lifetimes,
rundown and missing endpoints, correlations in either observation order,
multiple allocations, handle reuse, delayed observations, ambiguous/changed
bridge handles, zero/missing handles, adapter scoping and rolling retention.
Review regressions also cover late endpoints in closed history, promoted device
creation bounds, stale rundown, explicit bridge clearing, independent allocation
links, partial correlation intervals, fieldless JSON and CLI provider labels.

For an opt-in live DirectX smoke test, run:

```powershell
dotnet run --project .\WinUIProfiler.Tests\WinUIProfiler.Tests.csproj -- --graphics-integration
```

The smoke test also starts a separate D3D11-only probe process to verify that
capture-state requests preserve the selected PID filter on success and failure,
and that CLI trace discovery does not list graphics-only processes as XAML apps.

This needs ETW permissions (elevation or Performance Log Users membership).
It creates and releases a D3D11 device, a buffer, all three texture
dimensions and a shared texture, then checks real provider decoding, creation
phases, processed lifetimes and kernel-allocation links.
It owns and stops only its unique test ETW session
and deletes its temporary recording.

For existing native composition creation/release capture, run:

```powershell
dotnet run --project .\WinUIProfiler.Tests\WinUIProfiler.Tests.csproj -- --composition-integration
```

This opt-in test needs ETW permissions. It creates and releases real system
DirectComposition visuals, verifies live and recorded event decoding, preserves
the native payloads, and checks process filtering and XAML-only process discovery.
It stops only its own ETW sessions and removes its temporary recordings.

The profiler enables `Microsoft-Windows-DirectComposition`
(`c44219d0-f344-11df-a5e2-b307dfd72085`) at Verbose level, keyword `0x1`, for
resource creation (event ID 1) and release (event ID 30). These client-side events
are captured for the selected application process, not by selecting `dwm.exe`.
Both native creation call sites use ID 1; every observation is retained alongside
WinUI events with its original PID, TID, QPC, event identity and payload.
No compositor changes or new per-composition-object tracking fields are required.

Native releases are matched to creation generations by the process-local
`resourcePointer` and `resourceHandle` pair. The creation's `channelHandle`
is a channel ID; the release's is a channel pointer representation. Both are
retained separately, not equated. Reuse creates a new `NativeResourceId`
(a graphics-index surrogate, not a public COM or XAML ID). A native resource/proxy
release is not proof of final COM destruction or GPU retirement. A missing release
remains `EndNotObserved`, including when reuse bounds the old generation.

`WinUICompositionLifetimes` associates creation-only WinUI Composition counters
with native creation observations. It looks backward on the same thread, after
the preceding WinUI Composition counter, within a conservative 1 ms window.
A single candidate is `InferredSequence`, **not confirmed ownership**. Multiple
candidates are `Ambiguous`, with no selected native ID; all candidates remain in
`WinUICompositionCandidates`. No candidate is `Unattributed`. Already-ended
generations and trimmed raw creations are not borrowed. The WinRT and proxy-slot
creation paths do not guarantee three events for one object, and this inference
does not map native resources to XAML tree elements.

Inspect both sides with the CLI:

```powershell
dotnet run --project .\WinUIProfiler.Cli -- composition capture.sqlite --count 20
dotnet run --project .\WinUIProfiler.Cli -- composition capture.sqlite --view native --count 20 --json
dotnet run --project .\WinUIProfiler.Cli -- composition capture.sqlite --resource <NativeResourceId> --json
```

Counts describe retained creation/release observations, not live objects or leaks.
Open native identity metadata survives rolling retention and is marked `Trimmed`;
closed history leaves with its evidence. Sessions written before this index remain
readable by existing commands; re-import the original ETL to use `composition`.
The focused, non-elevated correlation regressions run with `--composition-tests`;
the opt-in `--composition-integration` test additionally verifies real native matches.

In the app, open a **particular snapshot** from its history, then expand
**Resources > Composition lifetimes (recorded ETW)**. The native and WinUI lists,
creation/release counts, and **Released by snapshot** filter include only evidence
through that snapshot's end QPC. Later releases and pointer reuse do not appear as
already observed in an earlier snapshot. Select a row to see original pointer/handle
values, separate creation/release channels, event sequence numbers and confidence.
Search by name, native ID, pointer, handle or evidence state.

This is process-wide recording evidence at the selected snapshot, not an
automatic ownership join to the selected XAML or Composition tree node. The reader
requires the snapshot's associated live recording, matching process ID **and
creation time**, QPC frequency, and retained history. Missing or older recordings,
trace-clock mismatch and trimmed snapshot history remain unavailable rather than
substituting newer state or inventing zero objects. **Refresh** incorporates newly
flushed observations but keeps the same snapshot timestamp cutoff. The main window
does not acquire another tab; snapshot comparisons keep their existing resources
and textures rather than pretending native IDs across recordings are comparable.
The CLI's `snapshot resources --session` counts the same objects by kind, also
for a session made from a trace
(see [below](#headless-live-profiling-and-snapshot-analysis)).

To validate the opt-in surface-to-texture producer against real app captures, start
recording before launching the same WinUI workload twice, with Direct3D11 and the
default XAML provider enabled. Enable `Microsoft-Windows-XAML-Profiler` at Verbose level only for the first capture:

```powershell
dotnet run --project .\WinUIProfiler.Tests\WinUIProfiler.Tests.csproj -- --surface-texture-integration enabled.etl <enabled-pid> disabled.etl <disabled-pid>
```

This verifies the real `DCompSurfaceTextureObserved` payload, requires every observation
to join surface-initialization and Direct3D11 resource events, and checks the active-rendering
control without the opt-in provider. Offsets identify the gutter-excluded content origin.
Observations describe transient update textures, not exclusive surface or element GPU bytes.
The test reads existing ETLs and does not require elevated capture permissions.

Fresh `VisualSurfaceChanged` events carry `VisualId`, `SurfaceId`, `Role`, and
`UIElementId`, in that order. The element ID is the core UI element pointer
already held by the renderer, not its WinRT identity. Role 0 is the brush and
role 1 is the mask. A zero surface clears that role while retaining the current
element; unlinking a primitive clears both roles with zero surface and element
IDs. Reused primitives report their new element with their new bindings.
The producer does not walk the XAML, visual, or composition tree to obtain this
identity, and adds no separate ownership event. The integration check now needs
fresh captures containing this four-field contract; it does not infer owners
for older captures.

Select a mode and target, optionally arguments/working directory and diagnostics
endpoint, then connect. The target settings include a note that connecting
trusts the bundled injector and TAP binaries to run native code in the target.
Connection status shows the actual target PID, creation time, runtime path and
latest hello. Errors and timeouts remain visible; connecting to a non-WinUI
process cannot produce graph samples.
The selected target must expose WinUI diagnostics, use a compatible runtime and
have matching architecture and access rights. Access denial is reported, not
silently elevated. A target whose UI thread is too busy to take the TAP request
within about a second, as in a slow startup, makes the injector return
`0x80070490`; Connect then retries until its 45-second deadline. Select
**Recorded trace (.etl)** to read a recorded trace instead (see "Recorded, from
a trace file" below).

## Profile an app with private WinUI DLLs

`scripts\Profile-App.ps1` profiles a WinUI 3 app that loads private builds of
`Microsoft.UI.Xaml.dll` and `Microsoft.UI.Xaml.Controls.dll`, such as your own
build of this repo, instead of its own. Run it from this directory with
PowerShell 7.4 or later:

```powershell
.\scripts\Profile-App.ps1 -MuxPath D:\out\Microsoft.UI.Xaml.dll -MuxcPath D:\out\Microsoft.UI.Xaml.Controls.dll -ExePath C:\Apps\MyApp\MyApp.exe
.\scripts\Profile-App.ps1 -MuxPath D:\out\Microsoft.UI.Xaml.dll -MuxcPath D:\out\Microsoft.UI.Xaml.Controls.dll -Aumid 'Microsoft.WinUI3ControlsGallery_8wekyb3d8bbwe!App'
```

Use `-ExePath`, with optional `-Arguments`, for an unpackaged app, and `-Aumid`
for a full-trust packaged app (`Get-StartApps` lists AUMIDs). `-SymbolPath`,
such as `'D:\out;srv*C:\Symbols*https://msdl.microsoft.com/download/symbols'`,
names the functions in the sampled CPU call stacks when each session ends (see
[CPU sampling and symbols](#cpu-sampling-and-symbols)). The script:

1. Builds the profiler with `Build-App.ps1` (Release, for this machine's
   architecture) when this checkout has no build. It first runs
   `Install-Prerequisites.ps1`, which offers to install the missing build tools
   (see "Build and run"). `-Build` rebuilds it; `-ProfilerPath` uses another
   `WinUIProfiler.App.exe`.
2. Asks for administrator rights with a UAC prompt, because reading ETW live
   and creating the links below need them. The app runs without them.
3. Checks that the DLLs are MUX and MUXC builds for the app's architecture,
   x64 or ARM64, that the app is not running and that it has no `.local`
   redirection.
4. Finds the WinUI runtime the app loads now: in its folder, its package or its
   package's framework dependencies. An unpackaged app that uses the Windows
   App SDK framework package needs `-MuxResourceDirectory` with that folder.
5. Stages a runtime folder,
   `%LOCALAPPDATA%\WinUIProfiler\PrivateRuntime\<run>\runtime`: copies of the
   two DLLs and symbolic links to the original runtime's other files and
   language folders. When the private MUX expects different MUI resource files
   than the original runtime has, the copy is associated with the original's
   with the Windows SDK's `muirct.exe`, and a signed DLL is refused.
6. Opens WinUI Profiler, which launches the app with `ProfilerLauncher.exe`
   (see `WinUIProfiler.Launcher\README.md`) so that it loads the private DLLs,
   and connects from process start. The connection fails if the app loaded
   another `Microsoft.UI.Xaml.dll`. Each Connect launches the app again with
   the same DLLs. For a same-executable startup handoff, such as Notepad's,
   the helper propagates to validated startup descendants and the connection
   selects the process that loads private WinUI.
7. Waits for you to close the profiler. Then it closes only the exact launched
   process instances if they are
   running, deletes the staged runtime (the links, not the files they point
   to), and prints each launch's process ID, the private DLLs it loaded and the
   session files saved. `<run>\launch\<n>` keeps each launch's `launch.json`
   and per-process redirect logs. `recordings.json` maps startup processes to
   their separate SQLite recordings. The UI child remains the displayed
   process; other processes' samples, objects and frames are not combined with it.

It exits with 0 when the app ran with the private DLLs and the staged runtime
was deleted, 4 when the UAC prompt in step 2 was declined and 1 otherwise. A
runtime that cannot be deleted, for example because the app is still running,
is kept and reported.

The private DLLs must match the app's Windows App SDK version: the launcher
replaces the two DLLs, not the rest of the runtime. UWP (AppContainer) apps are
not supported.

The script starts the profiler with these options, which can also be used
directly:

| Option | Meaning |
| --- | --- |
| `--launch-exe <path>` or `--launch-aumid <AUMID>` | The app to launch: a full path, or a packaged app. |
| `--arguments <text>` | The unpackaged app's command line. |
| `--private-runtime <folder>` | The staged runtime the app loads MUX from. |
| `--runtime-source <folder>` | The original runtime folder, whose MUX requests are redirected. |
| `--redirect-controls` | Also load MUXC from the staged runtime. |
| `--launch-directory <folder>` | Where each launch writes its results, in `<n>` subfolders. |
| `--trust-local-binaries` | Authorizes the bundled local injector and TAP for command-line auto-connect. |
| `--symbol-path <path>` | Fills in **Symbol path**. It can be used alone, with any connection mode. |
| `--connect` | Connects once the window opens; requires `--trust-local-binaries`. |

`--private-runtime`, `--runtime-source` and `--launch-directory` go together,
as full paths. Each launch runs the launcher from `<n>\native` in the launch
directory; see Limits in `WinUIProfiler.Launcher\README.md` for the characters
that path can have.

`--open <session.sqlite>` shows a saved session file instead of a new
connection; see [Frames tab](#frames-tab).

### Start an app with private WinUI DLLs from the command line

`private-runtime` in the CLI (see [Headless live profiling and snapshot
analysis](#headless-live-profiling-and-snapshot-analysis) for how to build it)
prepares and launches an app the same way, in separate steps. It records
nothing and leaves the app running, for a script or tool that measures the app
itself:

```powershell
$cli = '.\artifacts\cli\win-x64\Release\WinUIProfiler.Cli.exe'
$prepared = (& $cli private-runtime prepare --exe C:\Apps\MyApp\MyApp.exe --dlls D:\out --json | ConvertFrom-Json).prepared
& $cli private-runtime launch --prepared $prepared --trust-local-binaries --json
# Use the app and close it.
& $cli private-runtime remove --prepared $prepared --json
```

- **`prepare`** makes the checks in step 3 and the runtime folder in step 5.
  `--dlls` is the folder with the two private DLLs, `--aumid` selects a
  packaged app, and `--staging` puts the prepared folder somewhere else. The
  app's own runtime is found as in step 4, and also for an unpackaged app that
  uses the Windows App SDK framework package: the app's files name its release,
  and the newest installed version of that release is used. Pass
  `--runtime-source` with the runtime's folder when it can't be found or isn't
  the right one. The folder has copies of the private DLLs, so prepare the app
  again after building them.
- **`launch`** starts the app with normal rights, waits up to 30 seconds for the
  process that loads WinUI, and fails when it loaded other WinUI DLLs. It also
  fails when the app's own runtime or the prepared folder changed since
  `prepare`. `--arguments` passes an unpackaged app's command line. `processId`
  and `creationTimeFileTime` in the result identify the process with the UI,
  for example for `snapshot capture --pid` and `--creation-time`, and
  `processes` lists all processes of a startup handoff. An app can still appear
  after Ctrl+C.
- **`remove`** deletes the prepared folder of an app that has closed: the links,
  not the files they point to. While the app runs, or when the folder has a file
  that isn't from the profiler, it keeps the whole folder and returns exit
  code 3.
- **`cleanup`** does this for all prepared folders, and lists the ones it kept
  with the reason. It keeps a folder that was never launched for an hour.

Only the symbolic links can need administrator rights: turn on Developer Mode
in Windows Settings to do without. With `--json`, an error says only what is
wrong and doesn't suggest options of these commands, so that a script or tool can
show it to its own users.

## Tree snapshots

Each capture also calls the target's private `IXamlDiagnosticsPrivate::GetResourceSnapShot`
once, before tree enumeration, and saves the result and its QPC interval in the
snapshot JSON (schema 4, `resourceSnapshot`). The **Resource allocations** view shows
four collapsible groups: **Allocation statistics**, **Composition objects**,
**D2D objects**, and **WinUI wrappers**. Each allocator metric or populated graphics
type occupies one row. Composition and raw D2D objects show only creation totals,
with a group-level note that destruction and live counts are not tracked. Native
WinUI wrappers show observed creation, destruction and live counts, not the lifetime
of underlying graphics objects or GPU allocations. Unknown slots appear separately
with their numeric labels and raw counters, without assigning an invented category.
The same groups in comparisons show **Before**, **After**, and
signed **Delta (After - Before)** values, in counts or bytes; resource-only changes
are included even when the trees are unchanged. Deltas preserve the full 64-bit
counter range, including decreases. All five allocator/GC metrics use signed 64-bit
values: `-1` means unavailable, while zero is a measured value. Unavailable metrics
and resources absent from either capture have no delta, not an assumed zero.

The private interface requires a target runtime containing resource diagnostics.
Its IID changed with the signed allocator-counter contract so older runtimes fail
the interface query safely instead of writing an incompatible snapshot layout.
Missing support or a failed call preserves the tree capture and reports unavailable
resources with the HRESULT. Schema-1 snapshots remain readable and report resources not
recorded. Existing schema-3 resource captures and allocation-only schema-2 memory
captures remain readable when their allocator values fit the signed 64-bit range;
schema-2 captures are normalized on read. Larger legacy unsigned allocator values
are rejected rather than wrapped. Graphics counters retain their unsigned 64-bit range;
old named graphics entries without fixed-slot identities are rejected, not assigned
invented identities. Allocator totals cover DBG accounting or enabled profiling,
not the process heap. The first resource snapshot ensures the provider is registered.
DBG builds track allocator statistics even without a profiler listener. Other builds
miss earlier allocations, and allocation/free pairs across profiling transitions can
be unbalanced. Disabled or unrepresentable allocator metrics are returned as `-1`;
retained internal totals are not presented as measured zeros when tracking stops.
`AllocatedMemory` is the independent managed-runtime GC heuristic and returns `-1`
when managed-memory tracking is disabled. Resource and tree intervals are not atomic.
Graphics counters require a target runtime containing rendering resource diagnostics
and an enabled profiler provider. Totals accumulate across enabled profiling periods
and exclude earlier creations; they are not scoped to the captured tree nodes.
All-zero slots are omitted: an empty graphics section can mean unsupported or disabled
tracking, or no observed creations, not that no graphics resources exist.

As soon as a connection succeeds after the genuine TAP hello, the app
automatically captures and saves an **Initial snapshot** as the first snapshot
of that connection. Manual capture is disabled until this initial attempt
finishes. A failed initial capture is reported without failing the connection;
**Take tree snapshot** remains available to retry or capture later states.
Each reconnect takes its own initial snapshot, retaining earlier history.

The very first snapshot of an app can have a single composition node: WinUI connects
the rest of the composition tree when the app draws its next frame. Take another
snapshot for the whole tree. `snapshot capture` does that by itself, at most twice,
before it writes the file.

### Understand missing capture data

Missing data is not a measured zero. Check which feature supplied the data:

| Observation | What remains usable and what to do |
| --- | --- |
| Resource capture returns `E_NOINTERFACE` (`0x80004002`) | The target lacks the matching private resource-snapshot contract. Public tree capture is independent. Check the target runtime's diagnostics support; elevation and provider enablement cannot add an interface. The error alone does not identify a required runtime version. |
| Resource capture returns another failure | Keep the HRESULT. The cause is not established by that code alone; retry and inspect the target runtime's diagnostics. Successfully captured trees remain usable, but resource counters are unknown. |
| No XAML-Profiler events observed | This does not prove no rendering occurred. Check provider enablement and the target build's instrumentation support, then reproduce activity. The recording alone may not distinguish unsupported instrumentation from no matching activity. |
| Recording starts on attach | Earlier events were not recorded. Launch through the profiler to capture startup when supported, or record an ETL before starting the app. A later tree snapshot can still contain objects whose earlier history is absent. |
| A snapshot node has no object history | Creation may predate recording, history may have been trimmed, or the necessary identity events were not observed. Inspect coverage and capture limitations; do not infer that the node did not exist. |

The live process graphs and XAML resource counters are separate measurements.
The graphs describe the whole target process. Neither a successful tree capture
nor zero ETW loss proves that every optional measurement was recorded.

The TAP captures exactly two
trees: the realized XAML visual tree and its publicly exposed Composition visual
tree, with object-to-visual correlations and a bounded set of SDK properties.
The validated JSON is saved atomically under `%LOCALAPPDATA%\WinUIProfiler\Snapshots`;
the UI shows the node counts and saved path. Repeated captures are independent.
Each successful capture appears in **Snapshot history**, newest first. Select an
entry to open its viewer: expandable XAML and Composition trees, selected-node
properties, and direct object-to-visual mapping/highlighting for existing peers
when supported by the target runtime (otherwise root-only links). Descendant XAML
elements are not forced to have dedicated Composition visuals merely to create links. The same snapshot
reuses its open viewer; different snapshots can be compared in separate windows.
Tree labels include the XAML object's COM identity address or the Composition
visual's IVisual interface address. Each tree has Expand all and Collapse all
buttons; expanding includes descendants that have not yet been realized.
XAML and Composition node details hide known default-valued properties, including
the XAML identity render-transform matrix. Non-default values, unknown properties,
computed XAML geometry and property errors remain visible. Theme-dependent brush
colors are not assumed to be defaults. The complete saved snapshot JSON and
comparisons retain all captured values, including changes back to defaults.
History remains available across disconnect/reconnect for the current profiler
session, and the saved JSON files are retained after exit. The history list is
not reloaded on startup. Missing or invalid snapshot files produce visible errors.
The trees and resource counters do not require a recording database, heap capture,
or MUX changes. The **Textures** section uses the snapshot's original ETW
recording, when one is available.

When the connection has a recording database, each successful capture is also
committed to its `TreeSnapshots` table before capture completion is reported.
The complete validated JSON is stored in `Document`, independently of the
export file. This includes both trees, root intervals, correlations, properties,
limitations and resource capture status/counters. A database write failure is
reported with the path of the JSON that was saved; it is not reported as a
successful database capture. Connections without a database still export JSON.
If ETW fails to start after creating a recording file, captures also remain
JSON-only; the failed recording is kept for diagnostics, not used for snapshots.
Saved documents have separate size bounds from native transfers because JSON
escaping can expand icon, emoji and other text. They remain subject to the
recording's actual byte budget and the same schema and identity validation.

Start with `SnapshotSummary`, or find the snapshot views in `QueryCatalog`:

```sql
SELECT CaptureId, SavedUtc, JsonPath, EndQpc, XamlNodes, CompositionNodes,
       ResourceStatus, OutstandingAllocSize
FROM SnapshotSummary ORDER BY EndQpc;

SELECT * FROM SnapshotNodes WHERE CaptureId = :capture AND Tree = 'Xaml';
SELECT * FROM SnapshotRoots WHERE CaptureId = :capture;
SELECT * FROM SnapshotCorrelations WHERE CaptureId = :capture;
SELECT * FROM SnapshotResources WHERE CaptureId = :capture;
```

`SnapshotNodes.Properties` retains the complete property JSON, including
unknown/nested properties and explicit nulls. For example, compare opacity on
objects present in both captures from the same database:

```sql
WITH Nodes AS MATERIALIZED (
    SELECT * FROM SnapshotNodes WHERE CaptureId IN (:before, :after)),
Roots AS MATERIALIZED (
    SELECT * FROM SnapshotRoots WHERE CaptureId IN (:before, :after))
SELECT b.Tree, b.ObjectAddress, b.Type,
       b.Properties -> '$.opacity' AS BeforeOpacity,
       a.Properties -> '$.opacity' AS AfterOpacity
FROM Nodes b
JOIN Roots br ON br.CaptureId = b.CaptureId AND br.RootId = b.RootId
JOIN Nodes a ON a.Tree = b.Tree
    AND a.ObjectAddress = b.ObjectAddress AND a.Type = b.Type
JOIN Roots ar ON ar.CaptureId = a.CaptureId AND ar.RootId = a.RootId
    AND ar.ThreadId = br.ThreadId AND ar.XamlRootAddress = br.XamlRootAddress
WHERE b.CaptureId = :before AND a.CaptureId = :after
    AND (b.Properties -> '$.opacity') IS NOT (a.Properties -> '$.opacity');
```

The views expand snapshot JSON on demand. When joining them, materialize the
capture-filtered rows once as above; otherwise SQLite can repeatedly parse the
documents for each candidate node, making comparisons of real trees very slow.

Node/root IDs are capture-local, not cross-capture identities. The example
matches root thread/address and object address/type, as the tree comparison
does; addresses alone cannot prove continuous lifetimes between captures.
IDs and unsigned graphics counters are exposed as exact decimal **text**,
not SQLite REAL or signed integers. Use `->` to preserve large numeric property
tokens; calculate full-range unsigned counter deltas with decimal arithmetic
outside SQLite. Signed allocator counters remain integers, with `-1` unavailable.
The existing session size limit includes snapshot documents: rolling retention
can delete whole oldest captures as well as events/samples, but never parts of a
capture. JSON exports are not deleted. Older databases have no stored snapshots.
Snapshot insertion and event/snapshot retention share a main-database
transaction. CPU retention is staged on its own writer connection and commits
after main: a rejected main write rolls back both, while a later CPU commit
failure stops recording and leaves main's committed capture and cutoff intact.

In snapshot viewers and comparisons, expand **Textures** inside
**Resource allocations**, after the existing resource groups. The section lists
process-wide D3D11 Texture1D/2D/3D lifetimes at the tree capture's end QPC.
Select a row for its captured descriptor (including
dimensions and numeric DXGI format), owning device, and observed resource ->
device-allocation -> adapter-allocation links. It does not capture texture pixels
or map textures to XAML nodes. Missing creation or destruction events remain
unknown; this is recorded evidence, not an exhaustive live-object census.
Allocation sizes are the linked adapter allocations, not pixel-size estimates.
The known-byte subtotal deduplicates shared allocations; an incomplete chain has
unknown size, not zero. Links require retained bridge evidence from both endpoints
at or before the snapshot QPC, including when ETW events arrive out of timestamp
order. A resource handle must have a unique recorded claimant across buffers and
all texture kinds at that QPC; competing claims or lost bridge history leave
attribution unknown. Allocation sizes and owning-device handles also use
point-in-time evidence;
later mappings or metadata enrichment are not copied into earlier snapshots.
**About texture data** shows these limits and the original recording path.

Texture comparisons match database-local lifetime IDs only within the same
recording, so reused handles appear as separate removals and additions. They
show before/after linked bytes and signed deltas, with a changes-only filter.
Different recordings remain unpaired, and unavailable evidence has no delta.
The recording must identify the exact process creation time and have the
snapshot's QPC clock. The CLI can also use a session made from a trace that
does (see [below](#headless-live-profiling-and-snapshot-analysis)).
Older snapshots without an associated recording, old databases, missing files,
and times already removed by rolling retention show explicit unavailable states
without preventing tree inspection. Retained lifetimes can have incomplete
descriptors or link timing after trimming. **Refresh recorded data** rereads the
original file for late ETW events; it does not recapture the trees. Both sides
of a same-file comparison use one consistent SQLite read transaction.

Double-clicking a node, in a snapshot's viewer or in a comparison, shows its
history in the main window's Objects tab: a XAML node's element, or a
Composition node's visual (see below).

XAML properties include margin, horizontal/vertical alignment, layout slot,
transformed bounds relative to the visual parent, render transform and origin,
and backgrounds on controls, panels and borders. Parentless bounds use the visual
root; bounds do not account for clipping or prove on-screen visibility.
TextBlocks also include text and foreground. Brushes include type/opacity and,
for solid brushes, `#AARRGGBB` color; other brush content is not captured.
Standard render transforms include their numeric properties; transform groups
include their combined `[m11, m12, m21, m22, offsetX, offsetY]` matrix.
Text over 4,096 UTF-16 code units is recorded as an explicit property error, not
silently truncated. This is a fixed SDK-property list, not arbitrary app getters,
all dependency properties, bindings or resources. New properties appear in both
the viewer and comparison; existing saved snapshots are not modified.

Select **Compare snapshots...** in history to choose **Before** and **After**
captures from the same process instance (PID and creation time). The comparison
highlights additions, removals, reparenting, sibling reordering, changed properties,
and affected ancestor subtrees in both trees. Select a node for before/after values
and parent locations; turn off **Show only changed subtrees** for unchanged context.
Selecting either tree also reveals its directly mapped counterparts in the other
tree. The match picker identifies mappings from Before, After, or both captures.
Unchanged matches and their ancestors remain visible while the changes-only filter
is enabled; link icons distinguish these correlations from actual changes.
The merged view uses the After hierarchy, retaining removed nodes at their old
parents. Matching is best-effort by UI thread, XamlRoot address, canonical COM
identity address and type, never capture-local node IDs. Address reuse cannot be
distinguished from a surviving object; cross-root moves appear as removals/additions.
All captured properties are compared, including default values, with semantic JSON
equality. Insertions/removals alone do not mark surviving siblings as reordered.
Visibility-property changes are shown, not inferred rendered visibility.

Root discovery uses public `IVisualTreeService` callbacks on the target's UI
threads; traversal uses `VisualTreeHelper`, `ElementCompositionPreview` and
Composition APIs. Captures are bounded to 20 seconds, 64 MiB and 131,072 records.
Roots have individual capture intervals, not a globally atomic timestamp.
Unrealized/logical objects, internal HWCompNodes and private compositor trees
are not exposed. `GetElementVisual` is requested only for each XamlRoot's content
and open popup roots, never their descendants. It may materialize a root handout;
for non-perturbing visual-count comparisons, expose the same measurement root in
both variants before waiting for steady state. Composition enumeration then uses
the public ancestors and `ContainerVisual.Children`, without manufacturing
descendant peers or counting disconnected descendant handouts. When the runtime
supports the matching `IXamlDiagnosticsPrivate` contract, the profiler calls
`TryGetExistingElementVisual` on each element's owning UI thread to correlate
existing composition peers to their primary visuals in the captured hierarchy.
The lookup never creates a visual or changes composition requirements; elements
without peers and additional visuals without direct primary-visual ownership
remain unlinked. The private interface is extended directly, with an updated IID
shared by the runtime and TAP so that an older vtable cannot be called accidentally.
Older runtimes retain root-only correlations and report that read-only descendant
mapping is unavailable in the saved snapshot limitations. Resource snapshots
remain readable through the previous private resource-only contract. Older snapshots
that acquired every element's handout can contain
capture-induced visuals and are not comparable to root-only counts. Restart such
targets before measuring: disconnecting the profiler does not remove their
cached handouts. Property errors and scope limitations are included in the JSON
rather than fabricated values.

## XAML events

`WinUIProfiler.Core` reads all the events of the XAML providers for one process,
selected Direct3D11 device/resource events, and the kernel's GPU memory,
allocation and window focus events for it, live or from a
recorded `.etl` file. Each event becomes a `ProfilerEvent`
(`Events\ProfilerEvent.cs`).

| Provider | GUID | Events read |
| --- | --- | --- |
| Microsoft-Windows-XAML | `531a35ab-63ce-4bcf-aa98-f88c7a89e455` | Manifest events for frames, layout, parsing, resources, rendering, input and other runtime work. TraceLogging events for frames (`CoreServices_Frame`), objects entering the tree (`DependencyObject_Enter`), and layout, focus and other operations with element IDs |
| Microsoft-Windows-XAML-Diagnostics | `59e7a714-73a4-4147-b47e-0957048c75c4` | Elements created (with their XAML file), added to and removed from the tree, property changes, measure and arrange overrides, invalidation, bindings, resources, animations and input |
| Microsoft-Windows-XAML-Profiler | `b3f4d2db-9f31-4f20-a04a-b9b16d5961a1` | Tree, composition and graphics events |
| Microsoft.UI.Xaml | `2dc72f6e-e4d1-5f58-3245-09a4243799dd` | The runtime's telemetry events, such as the first UI thread frame (`FirstUiThreadFrameEnd`), D3D device sharing and loss, XAML islands, GC durations and fail-fasts |
| Microsoft.UI.Xaml.Controls | `21e0ae07-56a7-55b5-12f9-011e6bc08cca` | The controls' telemetry events, such as NavigationView, ink, WebView2 and TableView usage and errors |
| Microsoft-Windows-Direct3D11 | `db6f6ddb-ac77-4e88-8253-819df9bbf140` | Devices/resources, keywords `0x6`: `Device/Start`, `/Stop`, `/DCStart` (3-5); `Buffer` and `Texture1D/2D/3D` Start/Stop/DCStart (6-17); `D3D11CoreCreateDevice` Start/Stop (20-21), `KMDDeviceCreate` Start/Stop (22-23), and `UMDDeviceCreate` Start/Stop (24-25) |
| Microsoft-Windows-DxgKrnl | `802ec45a-1e99-4b83-9920-87c98277ba9d` | GPU memory, keyword `0x4`: `VidMmProcessUsageChange` (367) and `VidMmProcessBudgetChange` (366), the process's usage and budget per adapter and memory segment group (`MemorySegmentGroup` 0 is local, 1 is non-local). Allocations, keyword `0x40`: `AdapterAllocation` Start/Stop/DCStart (33-35) and `DeviceAllocation` Start/Stop/DCStart (36-38). Combined keywords: `0x44` |
| Microsoft-Windows-Win32k | `8c416c79-d49b-4f01-a467-e56d3aa8234c` | Window focus changes, keyword `0x2000` at level 4: event 2, the only event with that keyword, once per focus change. Its fields are the thread that lost focus and the thread that got it |

Layout, focus, virtualization, navigation, hit-testing and PasswordBox TraceLogging
events carry element identities in all builds. Tree-specific events and
Microsoft-Windows-XAML-Profiler instrumentation are also compiled in all builds;
event emission is controlled by runtime ETW enablement.
The GPU memory events come
from Windows, whatever the build. They carry the values
The providers of the marker configuration, such as an app's own, are read too,
for the same process only: see [Launch timeline](#launch-timeline).

Projection-layer activities, peer association and surface initialization use
runtime ETW enablement in all build configurations. Remaining element and
composition instrumentation still requires `XamlProfilerEnabled`. The GPU memory
events come from Windows, whatever the build. They carry the values
`IDXGIAdapter3::QueryVideoMemoryInfo` returns, which earlier builds also
reported in the profiler's `GpuMemorySnapshot` event. The kernel writes them
when the usage or budget changes, and writes the current values when the
process opens a GPU adapter and when a session requests capture state. The
System process writes some of them, such as those written when the process
exits, which bring the usage down to 0. So they are matched to the process by
their `ProcessId` field, which becomes the event's process ID.

D3D11 events use the event header's process ID. Kernel allocation events use
their payload's `hProcessId`, not the header PID, which can be System.
Missing or invalid owners are discarded, not attributed to the writer.
Both graphics providers are requested to capture state on attach and after
launch selection, so existing devices, resources and allocations can emit
DCStart rundown. Rundown identifies existing objects; it does not recover
their creation times. `Device/Stop` ends a device lifetime, whereas
`D3D11CoreCreateDevice/Stop` only ends device creation. No DXGI provider is enabled.

An allocation's Stop is the exception to `hProcessId` ownership: Windows writes
it in the process that frees the allocation, which is seldom the one that
created it. When an app releases an allocation the GPU may still be using, the
kernel frees it later on a System thread, and DWM frees an allocation it shares
with the app, so the Stop's `hProcessId` and header name System (4) or DWM. So
the profiler keeps a timeline of each allocation identity's events
(`hVidMmGlobalAlloc` and `pDxgAdapter` for an `AdapterAllocation`,
`hVidMmAlloc` and `hDevice` for a `DeviceAllocation`, as `GraphicsObjects`
keys them): every process's Starts and Stops, and the target's rundown. A Stop
frees the allocation the identity held just before it, which the latest Start
or Stop before the Stop tells: the target's Start, or the target's rundown
since the last Start or Stop, makes it the target's, and the Stop is recorded
as the target's, whichever process wrote it, which closes the allocation's
lifetime. At one timestamp, a Stop comes before a Start, as a handle is freed
before it's reused.
The stored event keeps its `hProcessId` and thread ID, which name the process
and thread that freed it. Handles are reused once freed, so a Stop another
process writes for an allocation the target never had, already freed, or
whose handle another process reused since, is not recorded; the target's own
Stops are, as before. Another process's rundown is ignored, as it may report
an allocation it shares with the target. When a startup group records several
processes, another selected process's rundown of a selected process's
allocation reports the same, shared allocation, so its Stop goes to both
recordings. This applies to live sessions, `record` from an `.etl` and
Recorded trace mode. A live session gets the kernel's buffers out of time
order, by up to 2 seconds, so nothing is decided until a Stop is read, and
each event is kept for at least 2 seconds of trace time: a Stop is matched
with every earlier event of its allocation identity read before it, in
whatever order. An earlier event read after the Stop, such as its
allocation's Start or another process's Start that bounds the allocation,
can't change the match, so the Stop may be missed (that lifetime keeps
`StopKnown` false in `GraphicsLifetimes`) or go to an earlier holder of the
identity. Older events are forgotten once they can't decide a later Stop: an
identity keeps the last Start or Stop before the window only if it's the
target's Start, and the target's rundown after it.

The focus events also come from Windows, for every process with windows. They
are matched to the process by the event header, and only start the Frames
tab's regions of interest (see Frames tab below).

The XAML providers are enabled with every keyword at level 5 (Verbose). That
includes the telemetry events, which have keyword bits, and the TraceLogging
events the runtime writes only while the matching manifest event is enabled,
such as the start of each `FrameworkElement_ApplyTemplate`, which carries the
element's class and name. Not included are Microsoft-Windows-XAML's 16 events
at its own levels above Verbose, written for every API call and for every
object or property the parser sets, such as `ApiFunctionCallStart` and
`CreateInstanceBegin`.

TraceLogging events carry their own field names and types. Manifest events are
decoded with the manifest Windows registers for their provider. WinUI does not
register one: its Microsoft-Windows-XAML and Microsoft-Windows-XAML-Diagnostics
events share their IDs and fields with system XAML's (`Windows.UI.Xaml.dll`), so
they are decoded with system XAML's manifest. One event differs: WinUI's
`FrameInfo` (event 64, named `Frame`) has one field, `Value`, which is whether
the frame drew, so `Ingestion\XamlEventSubscription.cs` decodes it. An event
the registered manifest does not describe, such as one WinUI added that the
installed Windows does not have, is not delivered. The GPU memory events are
decoded with the kernel's manifest. `ProfilerEvent.TraceLogging` tells
TraceLogging events from manifest events: the same field name can hold
different objects in the two.

Profiler tree and composition events carry identities, relationships and state,
not debug labels, core allocation sizes or XAML source positions. Older traces'
label metadata remains readable.

While Microsoft-Windows-XAML-Diagnostics is enabled, the runtime keeps the XAML
source position of the objects it parses, which `ElementCreatedWithSource`
carries, and
keeps setters and resource references for XAML diagnostics. That costs the
target some memory and CPU time, as in any trace that enables the provider.
Only XAML parsed while the provider is enabled has positions: a launch has them
from the start, an attach only for XAML parsed after it. Compiled XAML without
line information, as in the Store's WinUI 3 Gallery, has `LineNumber` and
`ColumnNumber` 0.

Launching the WinUI 3 Gallery from the app and recording for about 11 seconds
wrote 116,000 to 138,000 events, 70 to 75 percent from Microsoft-Windows-XAML
and nearly all the rest from Microsoft-Windows-XAML-Diagnostics: a 6 to 7 MB
session file, with no events lost or dropped.

Reading ETW live, or recording a trace, needs an elevated process, or
membership in the local Performance Log Users group. Reading a trace file does
not. Live CPU sampling needs an elevated process; see
[CPU sampling and symbols](#cpu-sampling-and-symbols).

### Live, from the app

The app reads ETW with one real-time session per connection
(`Ingestion\LiveEtwSource.cs`):

- **Launch:** the session starts before the process is created, so the target's
  first events are included. The process has no ID yet, so ETW filters on its
  executable name: the file name of the selected executable, or for a packaged
  app the `Executable` of the matching `<Application>` in the installed
  package's `AppxManifest.xml`. As soon as the launch returns the process ID,
  the same session switches to a process ID filter. Events stay in the
  session's buffers until then, and events from other processes with the same
  executable name are skipped. The target is launched normally, not suspended,
  so its launch timing is unchanged. With private WinUI DLLs, the launcher
  creates it suspended to add its helper first, which adds to the launch time.
- **Private-runtime startup handoff:** the same session keeps all validated
  startup process IDs enabled, up to eight, not only the activation or UI PID.
  Each process has its own queue, counters and SQLite writer. Retained process
  handles prevent PID reuse during recording, and the consumer rejects events
  predating each instance. Unrelated same-image processes are excluded.
  TAP, live process metrics and the default displayed recording stay attached
  to the selected UI child; the connection UI is unchanged. `recordings.json`
  and the capture script list the other session paths and identify processes
  with no observed XAML telemetry.
- **Attach:** the session filters on the process ID from the start and reads
  from the time of connection.

The GPU memory events are enabled without a process filter, because the System
process writes some of the target's; the events of other processes are skipped
as they are read. When reading starts, the session requests capture state, so
an attached target also gets its current values. If the GPU memory events
cannot be enabled, the session still reads the XAML events.

The panel says whether the counts start at process start or at connection. A
launch starts at connection when activation returns a packaged app that was
already running, when the app declares no executable, or when the launched
process runs a different executable than its manifest declares.

Events go through a queue of 262,144 events to one processing thread that runs
the event processors (`Processing\EventPipeline.cs`) in arrival order, numbering
the events 1, 2, 3... Today the processors count events
(`Processing\EventCounter.cs`) and save them (`Storage\SessionWriter.cs`).

The connection panel shows the event counts, events lost by ETW, and events
dropped because the queue was full. When the queue is full, new events are
dropped and counted rather than stopping the session. The session stops when
the connection ends; its reader drains the final ETW buffers before the
recordings close, and the last counts stay visible. If the session cannot start,
the panel shows why and the metrics keep working.

An ETW session outlives a profiler that crashes or is killed, and keeps the
providers enabled in the processes it filters on. Sessions are named
`WinUIProfiler-<profiler process ID>-<unique ID>`; starting a session stops any
whose profiler process no longer exists. To stop one by hand, find it with
`logman query -ets` and run `logman stop <name> -ets`.

### Session files

While connected, or while it reads a trace, the app saves every event it
receives to a SQLite file, one per process in a connection or one per trace read, in
`%LOCALAPPDATA%\WinUIProfiler\Sessions`, named
`<date>-<time>-<process>-<pid>.sqlite`. A writer thread commits a batch every
2,000 events or 250 ms; if it falls behind, the processing thread waits for it,
so events are still only dropped at the queue.

CPU samples, call-stack nodes, code addresses, modules and symbol results live
in a separate `<session>.sqlite.cpu` SQLite database, created only when CPU
sampling records data or a sampling result. `SessionInfo.CpuDatabaseVersion`
identifies recordings with a companion. The app and `cpu`/`symbolize` CLI
commands attach it automatically; event-only reads do not open or require it.
Keep both files together with their original names when copying a CPU recording.
CPU reads report missing or mismatched companions rather than silently omitting
samples. Older version-1 recordings with inline CPU tables remain supported.
Session listings count both databases and their nonempty WAL files for total
size and latest recording activity, without opening the CPU database.
The CPU schema and matching `SessionId` are committed and flushed before the
main database advertises the companion. WAL commits are atomic per database,
not across both files. The recording clock stays only in main `SessionInfo`;
CPU samples retain raw QPC timestamps on that same clock.

Startup members share one ETW session, but not process-local object/frame/graphics
indexes or metric histories. The ETW lost-event count describes the shared
session; queue drops and stored-event counts are per process. A bootstrap that
does not load WinUI can have no XAML events without invalidating the UI capture.
Analyze a particular startup process by passing its own session file to the
existing CLI commands. Live collection writes SQLite, not a raw `.etl` file;
recorded-ETL replay remains supported as before.

| Table | Contents |
| --- | --- |
| `SessionInfo` | One row: the process, source (live or trace), coverage, time zero and QPC frequency, size limit, how and when the session ended, events lost by ETW and dropped by the profiler. For a live session, `StartedUtc` and `StartedQpc` are read together, which places the process's creation time on the event clock. For a trace, `TraceStartQpc` is when its recording started, `TraceEndQpc` when it ended (null when a part of the trace is missing or wasn't read), `TraceClockIsQpc` is 1 when its timestamps are QPC values, and `ProcessStartQpc` is the process's creation, when the trace has the kernel's process events or `record` was given the creation time, which `ProcessCreatedUtc` then holds. `LauncherProcessId` and `LauncherName` are the process that created it, when known: its parent for a launch from the app, such as the profiler, or for a trace, the parent the kernel's event for the process's creation names, or the launcher `record` was given. `HardFaultCaptureEnabled` is 1 when hard page faults were recorded, and `ImageCaptureEnabled` when image loads were, which for a trace its own kernel events say |
| `EventTypes` | One row per provider, event name, opcode, original ETW ID/version, field layout and kind: the field names and their .NET types, such as `Int64,Int32,String,Boolean`, and `TraceLogging`, 1 for a TraceLogging event and 0 for a manifest event. `ProviderName` and `ProviderId` are the ETW provider's name and GUID; `Provider` is `Marker` for a provider of the marker configuration. `EventId` and `Version` retain the original ETW identity, independently of the database-local `TypeId`; they are null when unknown. `Launcher` is 1 for an event of the launcher (see [Launcher milestones](#launcher-milestones)), and 0 for the app's |
| `Events` | One row per event: `Seq` (arrival order), `Qpc`, thread, `TypeId` (its row in `EventTypes`), and the field values as a JSON array in field order |
| `Objects` | One row per UI element or composition visual the events mention: `Kind` (`Element` or `Visual`), address, type, and an element's `x:Name` or a visual's owner element label (see below) |
| `ObjectEvents` | One row per mention: `Seq`, `ObjectId`, and the index of the event's field that holds the object's address. An event can mention several objects, such as `ChildAdded`'s parent and child. `-1 - i` marks a visual whose parent, in field `i`, had its children cleared |
| `Frames` | One row per tick on a UI thread: thread, frame number, start and end (see below) |
| `FrameEvents` | One row per UI-thread event: `Seq`, the `FrameId` of its tick, and its bucket: `Xaml`, `Composition` or `Other` |
| `GraphicsObjects` | Process-local device, buffer, texture, allocation and native Composition resource/proxy lifetimes: surrogate `GraphicsObjectId`, kind, original handle/qualifier, observations, nullable Start/Stop, end bound/reason and `Trimmed`. Also holds kind-specific handles/metadata, optional owning `DeviceId`, and exact unsigned decimal-text `SizeBytes` |
| `GraphicsObjectEvents` | Raw-event evidence for each graphics lifetime: `Seq`, `GraphicsObjectId`, and Start/Stop/Rundown/Reference role |
| `GraphicsLinks` | Resource-to-device-allocation and device-allocation-to-adapter-allocation relationships, their original bridge handle/qualifier, observed interval `[StartSeq, EndSeq)`, end reason and `Trimmed` |
| `WinUICompositionCreations` | Retained creation-only WinUI Composition counters, their original Seq/QPC/thread and resource kind/name; these carry no native identity |

JSON has no Infinity or NaN, so those values are stored as the strings
`"Infinity"`, `"-Infinity"` and `"NaN"`; the field type restores the number.

DirectX events remain in `Events`/`EventTypes`; `GraphicsIndex` additionally
maintains the three graphics tables in the same transaction. The existing
`Objects`/`ObjectEvents` and `Frames`/`FrameEvents` retain their XAML/Composition
and UI-tick meanings. Original graphics IDs retain their field names and integer widths:
`pID3D11Device` is a runtime device pointer, `pID3D11Resource` a resource
pointer, `hKMResource` a kernel resource handle, and `hVidMmGlobalAlloc` a
global allocation handle. They are distinct identity domains, not XAML
`ObjectId`s, graphics surrogate IDs or event `TypeId`s. Processed handles are
exact, fixed-width hexadecimal text (`0x` plus 16 digits), so SQLite cannot
round large unsigned values. A device allocation is identified by its
`hVidMmAlloc` and `hDevice`; an adapter allocation by `hVidMmGlobalAlloc` and
`pDxgAdapter`. Runtime device/resource pointers use separate identity domains.
In particular, D3D11 `hKMDevice` is not equated with DxgKrnl `hDevice`.
Kind-specific metadata stays on the same lifetime row, using the original ETW
handle field names; fields unrelated to that kind remain null. A resource's
`DeviceId` references a `GraphicsObjects` row of kind `Device`. Devices,
resources and allocations remain distinct lifetimes, not separate metadata
tables. `GraphicsObjectEvents` links them to raw evidence; `GraphicsLinks`
instead records relationships between lifetime IDs, including multiple
allocations and changes over time.

The index matches a resource's `hKMResource` with a device allocation's
`hThunkResource` within the recording's process, then its `hVidMmGlobalAlloc`
with an adapter allocation's on the same adapter. Multiple allocations per
resource are supported. Ambiguous resource claims do not create links.
Private resources can report zero `hKMResource`/`hThunkResource` handles;
these stay unattributed rather than being matched by timing or thread.
Relationships retain their original bridge values and close on Stop, reuse,
ambiguity or identity changes; equal handles are not permanent mappings.
Unobserved shared/global allocations remain absent, rather than borrowing
another process's ownership.
The relationship view leaves an unobserved adapter allocation's bridge fields
null; the latest declared kernel handles remain in `GraphicsObjects`,
separate from historical correlation intervals.

Only actual Start/Stop events establish creation/destruction times for DirectX;
CompositionResource's Stop instead means native resource/proxy release.
Rundown identifies an existing object, a resource can establish a
reference-only device, and a Stop without a Start has unknown creation.
`FirstSeq`/`FirstQpc` retain the first-arrival observation, while
`KnownFromSeq`/`KnownFromQpc` retain the earliest accepted observation even
after rolling retention. These existence bounds do not establish creation.
Reuse creates a new surrogate and bounds the old lifetime without fabricating
a destruction. An unknown end does not prove that the object is still alive.
`GraphicsLifetimes` exposes endpoint availability, trimming and capture-loss
counts; complete durations require ordered observed Start and Stop events.
Device-creation call phases (IDs 20–25) remain raw timing events because their
payloads do not identify a device; their Stops are not destruction events.
These tables/views are available to SQLite analysis without adding UI panels.

`EventDetails.Fields` preserves full-width
unsigned JSON numbers too. When querying a handle, use JSON's `->` operator
to retain its exact JSON text; `json_extract`/`->>` can round integers above
SQLite's signed 64-bit range.

A recording has a shared 500 MB limit across its event and CPU databases, including live process
readings in `ProcessMetricInfo` and `ProcessMetricReadings` in the event database. Before a batch would
take it past the limit, the oldest data is deleted: the oldest events, with the
CPU samples from before the first event left, or else, when samples are older
than every event, the oldest samples. Process readings participate by acquisition
QPC; event trimming also removes readings before the committed event boundary.
`ProcessMetricInfo.Trimmed` records metric loss without changing event-only coverage.
Process metric batches commit main-database retention and insertion together; a
rejected insert leaves previously saved history intact. CPU cleanup is staged in
its own transaction and commits only after the main batch's retention is visible.
The call stacks and code addresses no
sample has any more go with them. `SessionInfo.CompleteFromSeq` records the
first event still stored, the connection panel says from when the file is
complete, and `CpuSampling.Note` says when samples were deleted. Closed
graphics history leaves with its raw evidence; open graphics
lifetimes and referenced parent devices retain continuity and are marked
`Trimmed` when evidence has been removed. Freed pages are reclaimed when one
database needs the space released by the other. While recording, both files
use WAL mode, so they can be read at the same time, for example with the CLI.
The event writer's connection disables automatic checkpoints: a separate connection
and thread run `PRAGMA wal_checkpoint(PASSIVE)` every 250 ms, keeping that
checkpoint work off the event batch commit path. Disk contention can still affect
both threads. The thread stops before the final checkpoint.
When the session ends, each database is checkpointed and no longer needs its
`-wal` and `-shm` files. A write error stops the recording, keeps what was saved,
and the panel shows why. Session files are not deleted by the profiler.
Event trimming commits its coverage boundary before CPU cleanup. If that
cleanup fails or is interrupted, CPU readers omit samples before the committed
`CompleteFromQpc` and report their omission. CPU-only trimming records a loss
flag in `CpuSessionInfo` with the deletion, so it remains visible even if the
recording's final sampling summary could not be written.

ETW timestamps an event separately in each session that receives it, so the
same event recorded by `logman` and by the app differs by a few microseconds.

`Seq` numbers the events 1, 2, 3... in arrival order, without gaps (after
trimming it starts later). In the sessions measured, arrival order matched
timestamp order, but ETW does not guarantee that across processors, and two
events can have the same timestamp: to order events by time, sort by `Qpc`,
then `Seq`.

### Shared queries (views)

The rules that turn the tables into the Frames tab's data are SQL views in the
session file (`Storage\SessionSchema.cs`), not C# code. The app, the CLI and
any SQLite reader, such as an AI agent with only the file, read the same rows
from them. Each view's description is inside its definition, so
`SELECT sql FROM sqlite_master WHERE type = 'view'` shows it, and
`SELECT * FROM QueryCatalog` lists the views with an example query each.
Times are in ms from the start of the recording.

`CpuFrames` and raw `HotFunctions` live in the companion
(`Storage\CpuSchema.cs`). The profiler installs connection-local `CpuSamples`,
`CpuSampleDetails` and `HotFunctions` views that use main `SessionInfo`'s
clock and retained event boundary. In an external SQLite connection to
`session.sqlite`, attach the CPU file and apply that same boundary and clock
when querying samples or correlating them with XAML events:

```sql
ATTACH DATABASE 'session.sqlite.cpu' AS cpu;
SELECT x.rowid AS SampleId, x.ThreadId, f.Frame,
       (x.Qpc - s.StartQpc) * 1000.0 / s.QpcFrequency AS Ms
FROM main.SessionInfo s
JOIN cpu.CpuSessionInfo c ON c.SessionId = s.SessionId
JOIN cpu.CpuSamples x ON s.CompleteFromQpc IS NULL OR x.Qpc >= s.CompleteFromQpc
JOIN cpu.CpuFrames f ON f.StackId = x.StackId;
SELECT sql FROM cpu.sqlite_master WHERE type = 'view';
```

| View | Rows | Used by |
| --- | --- | --- |
| `EventDetails` | Every event, with its fields by name (JSON object), its tick and bucket, and the UI elements and visuals it mentions | The events of a region or row |
| `TickEvents` | The same columns for each tick's events, read through the tick's index | The events of a tick, `frames --frame` |
| `Ticks` | Every tick: times, `Drew`, `Slow` (over 16.7 ms), event counts by bucket | `frames` |
| `InterestingRows` | The regions of interest and the interesting rows (rules in Frames tab below), with `RegionId` and `TickId` | `interesting`, a region's rows |
| `InterestingRowEvents` | The events of each interesting row | Agents |
| `FrameList` | The Frames tab's list in order, with what each Show choice keeps (`InInteresting`, `InSlow`) | The Frames tab, `frames --list` |
| `LaunchSummary` | When the first 10 ticks that drew ended, from process start or recording start | The Frames tab |
| `CpuSampleDetails` | Every CPU sample of the target's threads: its time, thread and the frame it was in | `cpu`, agents |
| `HotFunctions` | Each thread's CPU samples by the frame they were in, most first, with the time they stand for | `cpu`, agents |
| `CpuFrames` | Every node of the sampled call stacks, with its frame and its caller's node | `cpu`, agents |
| `GraphicsLifetimes` | Process-local graphics lifetimes, observed/unknown endpoints, reuse bounds, trimming and capture-loss counts | SQLite analysis |
| `GraphicsResourceAllocations` | Resource → device allocation → optional adapter allocation, restricted to overlapping observed link intervals | SQLite analysis |
| `CompositionLifetimes` | Native resource/proxy generations, observed releases, unknown ends, separate channel representations and capture completeness | `composition --view native`, SQLite analysis |
| `WinUICompositionCandidates` | All bounded same-thread WinUI/native creation candidates, ranked by proximity; not confirmed ownership | SQLite analysis |
| `WinUICompositionLifetimes` | One row per WinUI Composition creation counter, its inference confidence and a selected native generation only for a single candidate | `composition`, SQLite analysis |
| `ElementSurfaces` | Each binding of a visual's brush or mask to a DCompSurface, with the UI element that rendered it, its peer and its composition node (see GPU links below) | `gpu`, agents |
| `ElementTextures` | Each element/texture link: a binding, an update of its surface's texture, and that texture's allocations at the update | `gpu`, agents |
| `TextureElements` | Each linked texture with the distinct elements that showed it, and its allocations' bytes, each counted once | `gpu`, agents |
| `QueryCatalog` | The views and an example query each | Agents |

```sql
SELECT * FROM FrameList WHERE InInteresting ORDER BY ListIndex;                 -- the tab with Show = Regions of interest
SELECT * FROM InterestingRows WHERE RegionId = :region ORDER BY StartSeq;       -- a region and the rows in it
SELECT Seq, Ms, Name, Bucket, Fields FROM TickEvents WHERE TickId = :tick ORDER BY Seq;   -- a tick's events
SELECT * FROM GraphicsLifetimes WHERE Kind = 'Texture2D' ORDER BY FirstSeq;      -- observed texture lifetimes
SELECT * FROM GraphicsResourceAllocations WHERE ResourceId = :resource ORDER BY StartSeq;
SELECT * FROM TextureElements ORDER BY ElementCount DESC;                       -- the textures most elements share
```

`InterestingRows` uses the `EventsByType` index. On a 148 MB file, it takes
about 0.15 s, and `FrameList` about 0.65 s. Files written before the views were
added are not read; record them again. A file written before the GPU views is
still read: see GPU links below.

SQLite 3.54.0 and 3.54.1 can't read `InterestingRows`, `InterestingRowEvents`
or `FrameList`: they stop with "VIEWs and/or subqueries nested too deep", a
nesting limit 3.54.0 added. Read them with another version, such as 3.53,
which the app, the CLI and the Copilot plugin bundle.

The app, the CLI and the Copilot plugin read session files with `SessionFile`
(`Storage\SessionFile.cs`). `SessionQueries.Observe` shows a caller each
statement those reads run for it, once its rows are read: the file, the SQL
with its parameters' values written in, so that it runs as is in the `sqlite3`
shell, and how many rows it read. The statements that check a file's version,
views and columns, and statements that fail, aren't shown. The plugin uses it
to show the SQL behind each answer (see Copilot plugin below).

### GPU links

Three views link each UI element to the GPU resources it showed: element →
peer → composition node → visual → DCompSurface → texture → allocation. The
links are many-to-many: one texture, such as an atlas, can serve many
elements, and an element's visuals can show many surfaces and textures over
time. The views read the stored events, so they add no work to recording.

| View | One row per | Key columns |
| --- | --- | --- |
| `ElementSurfaces` | Binding of a visual's brush or mask to a DCompSurface (`VisualSurfaceChanged`), with the element that rendered it | `BindingSeq`, `StartMs`, `EndMs`, `EndReason`, `ElementState`, `ElementId`, `PeerHandle`, `CompNodeId`, `VisualId`, `Role`, `SurfaceId`, `SurfaceInitSeq` |
| `ElementTextures` | Binding × update of its surface's texture (`DCompSurfaceTextureObserved`) × allocation of that texture at the update | The binding's columns and `ObservationMs`, `ObservationTiming`, `TextureHandle`, `TextureGraphicsObjectId`, `TextureResolution`, `Width`, `Height`, `Format`, `DeviceAllocationId`, `AdapterAllocationId`, `AllocationBytes` |
| `TextureElements` | Texture, with the distinct elements that showed it | `TextureHandle`, `TextureGraphicsObjectId`, `ElementCount`, `SurfaceCount`, `AllocationCount`, `AllocationBytes`, and `Elements`, a JSON array of each element's `ElementId`, `ElementType`, `ElementName`, `ElementObjectId`, `Roles` and `Bindings` |

- A binding starts with a visual's report of a surface for its `Brush` or
  `Mask` (`Role`); identical reports extend it. `EndReason` is
  `SurfaceChanged` or `SurfaceCleared` when that role changes,
  `ElementChanged` or `ElementUnlinked` when the visual's element changes
  (ending both roles), and `VisualReused` or `SurfaceReused` when a new object
  reuses the pointer. A null end was not recorded. Equal QPCs are ordered by
  `Seq`.
- `ElementState` is `Reported`, `Unattributed` (the event named no element)
  or `NotRecorded` (a WinUI build whose `VisualSurfaceChanged` has no
  `UIElementId`). An element is never inferred.
- `PeerHandle` is the element's latest reported peer when the binding
  started: null when none was recorded, `0x0000000000000000` when the element
  reported having none. `CompNodeId` is the composition node of the element's
  latest `CompPeerLinked`, null when none was recorded or after a
  `CompPeerUnlinked`. A composition node is not a visual: the views never join
  `CompNodeId` to `VisualId`.
- `SurfaceInitSeq` is the surface's `DCompSurfaceInit`. Another
  `DCompSurfaceInit` of the same pointer is a new surface, except a pointer's
  first one after a binding named it, which is that surface's late
  initialization (`SurfaceInitAfterBinding` 1) when the recording has the
  process's whole history: `Coverage` `ProcessStart`, or a recorded trace that
  has `ProcessStartQpc` and started before it, not trimmed and with no lost
  events.
  Otherwise it can be a new surface reusing the pointer of one the recording
  never saw initialized, so it ends the binding like any other
  (`SurfaceReused`), and `SurfaceInitAfterBinding` is null.
- `ObservationTiming` is `DuringBinding`, or `BeforeBinding` for the
  surface's last update before the binding: the content it then showed.
- `TextureResolution` is `ObservedLifetime` when exactly one recorded
  Direct3D11 lifetime held the handle at the update, `AddressOnly` when none
  did and `AmbiguousLifetime` otherwise. Only `ObservedLifetime` rows have a
  `TextureGraphicsObjectId` and allocations. Allocations, like the texture,
  are resolved at the update's QPC, with `Seq` breaking ties, from each
  object's latest start or rundown values then, so events that arrive out of
  time order don't move them: each device allocation alive then whose
  `GraphicsLinks` link to the texture held then, when its `hThunkResource`
  was the texture's `hKMResource` and no other live buffer or texture had
  that `hKMResource`, and its adapter allocation. They're null when none was
  recorded, the handle was ambiguous, or a live resource whose history was
  trimmed could have had it. The adapter allocation, and so
  `AllocationBytes`, is also null unless exactly one was alive and linked to
  the device allocation by `AllocationGlobal` then, with the link's
  `hVidMmGlobalAlloc` and `pDxgAdapter` as both allocations' values then.
- `AllocationBytes` is the adapter allocation's `allocSize` at the update,
  from its latest start or rundown with a nonnegative one, and at most
  2^63-1. It's shared by every element linked to the texture: never add it
  up or divide it per element. `TextureElements` adds each allocation once,
  at the largest size an update saw, and caps the total at 2^63-1; its
  `SurfaceCount` counts a surface pointer again when a new surface reuses
  it. It groups a texture without a `TextureGraphicsObjectId` by its handle,
  which can stand for several textures over time.
- Addresses are text, `0x` and 16 lowercase hex digits, exact for every
  64-bit pointer. `ElementId` is the core UI element pointer that `objects`
  shows, not its peer.
- `LostByEtw`, `DroppedByProfiler` and `CompleteFromSeq` say whether events,
  and so links, can be missing.

The links come from Microsoft-Windows-XAML-Profiler's surface, peer and
composition-node events, and the allocations from the Direct3D11 and DxgKrnl
events (see XAML events below). The provider writes the texture updates only
at Verbose level, at which the app enables it.

Read them with the CLI:

```powershell
dotnet run --project .\WinUIProfiler.Cli -- gpu capture.sqlite --element <ElementId> --json
dotnet run --project .\WinUIProfiler.Cli -- gpu capture.sqlite --view ElementSurfaces --object <ElementObjectId>
dotnet run --project .\WinUIProfiler.Cli -- gpu capture.sqlite --view TextureElements --count 20 --json
```

`--element`, `--surface` and `--texture` take an address, in hex with `0x` or
as a decimal number, `--object` an element's object ID and `--texture-object`
a `TextureGraphicsObjectId`. A row matches every filter given, and a
`TextureElements` row matches `--element` and `--object` together when one
of its elements matches both. `--count` defaults to 1000; 0 reads all. The
Copilot plugin's `gpu` tool reads the same rows with the same filters (see
Copilot plugin below), and any SQLite reader can query the views:

```sql
SELECT * FROM ElementTextures WHERE ElementId = :element ORDER BY ObservationQpc, BindingSeq;
SELECT t.TextureHandle, t.AllocationBytes, e.value ->> 'ElementId' AS ElementId, e.value ->> 'ElementType' AS ElementType
FROM TextureElements t, json_each(t.Elements) e
ORDER BY t.ElementCount DESC, t.TextureHandle;
```

A file written before the GPU views were added is still read: the app, the
CLI and the plugin create them as TEMP views on their own read-only
connection, and the file doesn't change. Another SQLite reader must create
them first: take their `CREATE VIEW` statements from a newer recording's
`sqlite_master`, and run them in the order `ElementSurfaces`,
`ElementTextures`, `TextureElements`, as `CREATE TEMP VIEW`, which
`sqlite3 -readonly` allows. On a file whose `EventTypes` has no `Launcher`
column, replace `NOT t.Launcher` with `NOT 0`, and on one whose `SessionInfo`
has no `ProcessStartQpc` or `TraceStartQpc` column, replace
`s.ProcessStartQpc` or `s.TraceStartQpc` with `NULL`.
`SessionFile.EnsureGpuViews` (`Storage\SessionFile.Gpu.cs`) does all of this.
`ElementTextures` and
`TextureElements` need the `GraphicsObjects` and `GraphicsLinks` tables; a
file without them has only `ElementSurfaces`. The focused checks run with
`--gpu-tests`:

```powershell
dotnet run --project .\WinUIProfiler.Tests\WinUIProfiler.Tests.csproj -- --gpu-tests
```

### UI elements

While saving events, the writer also indexes the UI elements they mention
(`Storage\ObjectIndex.cs`), in the same transaction, so trimming removes old
mentions with their events. The TraceLogging events of
Microsoft-Windows-XAML and Microsoft-Windows-XAML-Profiler are indexed, along
with older traces' `VirtualizationIsEnabledByLayout` manifest observation
when it has the version-1 element-data layout. New traces emit this observation
only as TraceLogging. None
creates or destroys an object, so an element's lifetime in the file is from
the first to the last event that mentions it. Other manifest events are not
indexed because they use the same field names for other objects too: `BeginStoryboard`'s
`ElementId` is the storyboard, and the `ParentId` of
Microsoft-Windows-XAML-Diagnostics' `PeerCreated` is a framework peer.

- An address is a UI element once it appears in a field that only ever holds a
  `CUIElement*` (listed in `ObjectIndex.RoleOf`).
- `DependencyObject_Enter`, `PeerAssociated` and `ContentChanged`'s content
  also carry other objects, so their mentions of an address are kept back until
  the address is known to be a UI element, then saved with it. The type and
  `x:Name` come from `DependencyObject_Enter`. When its type was not observed,
  existing template and render events can supply a fallback class name without
  adding metadata to the runtime's profiler events.
- The runtime reuses freed addresses. When `DependencyObject_Enter` reports a
  different type at a known address, a new element starts there. The new
  object's peer, parent and layout events can come first, so the old element's
  mentions since it (or its last child) left the tree move to the new one.
  Reuse by an object of the same type can't be told apart.
- `DependencyObject_Enter` reports the nearest built-in type: a `TabViewItem`
  shows as `ListViewItem`, and an app's own control as its built-in base class.
  Its type takes precedence over fallback class names; differences between a
  fallback class name and an enter type do not imply pointer reuse.
- Other objects (brushes, transforms, composition nodes, surfaces) are not
  indexed; they can still be found in `Events`.

### Visuals

The same index records the composition visuals (`IVisual`) the WUC visual and
visual surface events mention.

- `ParentVisualId`, `ChildVisualId` and `VisualId` only ever hold an `IVisual`
  pointer, so a visual is known from its first mention.
- Tree events carry visual/parent/child IDs and, for root changes, the target
  ID. `WucVisualChildInserted` and `WucVisualRootSet` also capture the concrete
  `VisualType`. They do not capture properties, insertion indices or owner
  comp-node IDs. ID-only traces remain readable but show `type not seen` for
  visuals unless a later event supplies their type.
- Older traces can also supply a visual's type and owner comp node. The
  owner's `CompPeerLinked` label (the element's `x:Name`, or its class name)
  becomes the visual's name. A comp node usually
  creates its visuals before it is linked, so the label is added when the link
  comes. Visuals inserted with owner 0, mostly leaf visuals, have no name.
- In older traces, an insertion with a different type or owner means a new
  visual reused the pointer, so a new visual starts there. Visuals get their
  children before they are inserted, so the old visual's mentions since it left
  the tree move to the new one. Reuse by a visual without type/owner metadata,
  or with the same type and owner, can't be told apart. A hand-in or hand-off
  visual that its element's re-created comp node inserts again also gets a new
  owner, so its history splits there.
- `WucVisualChildrenCleared` names only the parent, so each child it removes
  gets a mention through the parent's field (`child of ParentVisualId`).

### Frames

The writer also records which UI-thread tick each event belongs to
(`Storage\FrameIndex.cs`), in the same transaction. Each tick is a row of the
`Frames` table.

- `CoreServices_Frame` marks the start and end of every UI-thread tick with the
  core's frame counter, which only advances after a tick submits composition
  commands. A tick with nothing to submit keeps the number. So a frame number
  usually has one tick, and sometimes a few short ticks that drew nothing and
  then the one that drew. A tick drew if the thread's next tick has a higher
  number. For the thread's latest tick, this is not known yet.
- WinAppSDK 1.8 and earlier don't write `CoreServices_Frame`. There a tick
  starts at `Frame/Start` and ends at `Frame/Stop`, and the writer counts the
  number itself, from 1 at the thread's first tick in the recording. The
  `Frame` event before the stop says whether the tick drew.
- Events between a tick's start and its stop belong to that tick. Events
  between ticks belong to the thread's next tick, the one that renders them.
  So do a thread's events before its first tick. A stop without a start ends
  a tick that was in progress when the recording started. That tick has no
  `StartQpc`.
- Events on threads that never tick (the render and image decode threads) are
  not attributed. Nor are a UI thread's last events if no tick follows them.
- Buckets: `Xaml` for the tree, `DependencyObject_Enter`, templates, visual
  states and loading; `Composition` for composition node, WUC visual and
  surface events; `Other` for everything else (layout, rendering, scheduling).
  They go by the TraceLogging events' names, so manifest events about the same
  work, such as `ApplyTemplate/Start` or Microsoft-Windows-XAML-Diagnostics'
  `ElementAdded`, are `Other`. So are marker providers' events, whatever their
  names.

### Frames tab

The app's Frames tab (`Views\FramesView.xaml`) reads the session file of the
connection, or of the trace being read, once a second until the connection or
the reading ends: the `FrameList` view, when the file has new events. It keeps
the rows it read before, so the selection and the scroll position stay. When the
writer trims the oldest events, the tab reads the file again. **Open session
file...** shows a saved file instead, in this tab and the Objects tab, until the
next connection or trace read. A new connection or trace read clears both tabs
right away.

`--open` does the same when the app starts:

```powershell
& (Join-Path $output 'WinUIProfiler.App.exe') --open .\session.sqlite
```

A relative path is resolved against the current directory. The only option it
can be combined with is `--symbol-path`, which the analysis in the **CPU
(Precise)** tab then uses. A trace (`.etl`) must first be imported into a session
file, in the app or with the CLI's `record` (see [Recorded, from a trace
file](#recorded-from-a-trace-file)).

The list has one row for each tick, in time order. **Show** selects the rows:

- **All ticks**: every tick. A region of interest (see below) is a teal header
  row right above the tick it ends with, and that tick is tinted. An
  interesting row outside the regions, such as graphics device creation on a
  worker thread, is a gray row.
- **Regions of interest**: only the regions, their ticks and the gray rows.
  The `InterestingRows` view finds them with the rules below.
- **Slow ticks (over 16.7 ms)**: only the ticks that took more than 16.7 ms.

A tick shows its frame number, when it started, how long it took, a check mark
if it drew a frame, and its events per bucket. The bar is full at 50 ms, and a
warning icon marks more than 16.7 ms. A region header shows what started the
region, such as `Frame::Navigating`, and its span. The tints and accent bars
are in `App.xaml`. They give way to the list's hover and selection colors.

- Selecting a tick shows its events, 100 per page, all or one bucket. The
  filter keeps events whose name or a string field contains the text; a number
  (`42`, `0x1A2B`) matches numeric fields with exactly that value. When the
  selected event mentions UI elements or visuals, its details link to each
  one's history in the Objects tab. Each link has the same Element or Visual
  badge as the Objects tab.
- Selecting a region lists the interesting rows in it: its tick, `UpdateLayout`
  passes, operations, navigations and focus changes. Below them are its
  thread's events from the region's start to its end, with the same buckets,
  filter and pages. Selecting a gray row shows its thread's events from its
  start to its stop.
- Selecting a tick or a region also shows **Where the time went**: its CPU
  samples, runtime phases and runtime-reported waits (see
  [Where a slow tick's time went](#where-a-slow-ticks-time-went)). A tick
  still running, or one whose start was trimmed, says why it can't be
  attributed.
- For a launch recorded from process start, or a trace that has the process's
  creation, the tab gives when the first ten ticks that drew on the first UI
  thread ended, from the process's creation; otherwise from the start of the
  recording. A trimmed file no longer has them.
- `WinUIProfiler.Cli frames` prints the ticks, `frames --list` the tab's list
  (`--show interesting` or `slow` as the Show filter), and `interesting` the
  interesting rows (`--region <id>` for one region). `--json` prints the views'
  values.

The regions answer a different question from the tick time: which ticks
render a large change to the tree, not which ticks were slow. A slow tick with
no trigger before it is not interesting, and a fast one after a navigation is.
The rules:

- A region of interest starts on a UI thread at a navigation
  (`FrameNavigating`, `FrameNavigated`), at the start of a `PerfXamlEvent`
  (`WXM::InitializeForCurrentThread`, `DWXS::Initialize`, `MenuFlyout::ShowAt`,
  `FlyoutBase::ShowAt[WithOptions]`, `ContentDialog::ShowAsync[WithPlacement]`)
  or at a window focus change, and ends at the end of that thread's next tick.
  So a region holds one tick, and the time before it, such as building a page.
  A trigger during a tick moves the start back to that tick's start, and a
  trigger while a region is open is ignored. A focus change on a thread with
  no rows yet is held, and the next trigger's region starts at it.
- The rows are the region, and the ticks (`Frame`), `UpdateLayout` passes,
  `PerfXamlEvent` operations, navigations and focus changes that start in it.
  Operations, focus changes and graphics device creation
  (`CreateGraphicsDevice`, on a worker thread) are interesting anyway.
- A start while one of the same kind is open on the thread is ignored, as is a
  stop without a start, such as the end of a tick in progress when the
  recording started.

Limits:

- A row's CPU time is sampled, not exact, and only for ticks and regions (see
  [Where a slow tick's time went](#where-a-slow-ticks-time-went)); exact
  running, ready and waiting time needs the kernel's context switch events
  in the original ETL.
- WinAppSDK 1.4 and earlier trigger regions with `ApiFunctionCall` events,
  which are not read.

### Where a slow tick's time went

A tick's or region's elapsed time alone doesn't say whether the UI thread was
working or waiting, or in what. Selecting one in the Frames tab, the CLI's
`attribution` command and the Copilot plugin's `frames` view `attribution`
(`Processing\IntervalAttribution.cs`) split that time on its UI thread, from
its start to its end (a region's from its trigger):

- **Sampled CPU:** the UI thread's CPU samples in the interval (see
  [CPU sampling and symbols](#cpu-sampling-and-symbols)), the time they stand
  for, the rest as time **not observed running**, and the functions with the
  most samples in it. A sample is taken only while the thread runs, so the
  CPU time is an estimate, to about a sample at each end; time not observed
  running is waiting, ready to run or between samples, and samples don't say
  which. Without samples (an unelevated live session, or a trace without a
  CPU profile), or once trimming deleted the interval's, CPU time is
  **Unavailable**, not zero. It's **Partial** when trimming deleted the
  samples before a point inside the interval (the session's recorded cutoff),
  when the recording dropped samples, or when it noted lost events, samples
  left out or sampling that stopped early, since any interval may be missing
  some; compressed stacks keep every sample, with only its leaf frame. While
  the session is still being recorded, the sampling interval isn't stored
  yet, so the CPU time is Partial until the recording ends. The CLI and the
  plugin mark the functions that **ran around the interval**, such as the
  app's `Main` or the message loop, which don't explain where its time went:
  those on at least 95% of the interval's samples and on every one of the
  thread's nearest samples outside it, up to five before and five after.
- **Runtime phases:** the runtime's Start/Stop tasks on the UI thread, such
  as `Layout`, `Measure`, `Arrange`, `ApplyTemplate`, `ParseXaml`,
  `EventCallback` or `RenderWalk` (opcodes 1 and 2 of the XAML providers and
  the marker configuration's providers), and `PerfXamlEvent` operations. A
  Stop ends the latest open Start of its phase on the thread (for a
  `PerfXamlEvent`, of its object). A phase's **exclusive** time is the time it
  was the innermost phase open; the exclusive times and the time **outside
  every phase** add up to the elapsed time, and its CPU samples are those
  taken then. Its **inclusive** time counts nested repeats, such as a
  recursive `ApplyTemplate`, once; don't add inclusive times together. A
  phase already open when the interval started, such as an app marker phase
  around a whole tick, counts. To find it, the UI thread's own events of
  each phase from its 1,024th latest Start before the interval are replayed,
  so another thread's events of the phase, or a Stop whose Start was lost,
  don't hide it. A phase's older events are read too unless, over all
  threads, they hold as many Starts as Stops and end with a Stop (counted
  from the type index, without reading them). So a Start can be missed only
  when it's older than that, still open on the UI thread, and balanced out
  by a Stop another thread recorded without its Start. A
  phase that began before the interval or ended after it is cut at its
  boundaries and counted as cut (**clipped**). A Stop without a recorded
  Start, or a Start without a recorded Stop, as when events were lost or
  trimmed or the recording ended first, is counted as **unpaired**: its time
  isn't known, so it isn't attributed to the phase (or to the runtime waits)
  and counts toward the enclosing phase or the time outside every phase. The
  stops of the phases open at the interval's end are looked for in the next
  1,024 of their events on the thread. A Start from before the interval whose
  stop isn't found, such as one whose Stop was lost or written on another
  thread, isn't known to be open, so it's left out rather than reported in
  every later interval.
  XAML's `Frame` task, which wraps every tick,
  isn't a phase, nor are the graphics and kernel providers' events, whose
  opcodes 1 and 2 begin and end lifetimes, nor other threads' events.
- **Runtime-reported waits:** the time in phases in which the runtime says the
  UI thread waits: `UIThreadWaitGPUWork`, `UIThreadSoftwareRasterizeWait`,
  `UIThreadTextRasterizeWait`, `BlockOnGPU`, `ThreadedJobQueueWait` and
  `ThreadedJobQueueShutdownWait`.
- **Scheduling (CLI `--scheduling`):** for a session read from a trace whose
  original ETL still exists, [CPU (Precise)](#cpu-precise-and-optional-critical-path-analysis)
  splits the interval, and each phase's exclusive time, into running, ready
  and waiting time, with the longest waits by wait reason and by the thread
  that ended them. The waits [a timer or device](#what-ended-a-wait) ended
  are one row for each reason. The Frames tab and the plugin name the CPU
  (Precise) interval (`frame:<tick>` or `scenario:<region>`) instead; live
  recordings keep no ETL.

Time outside every phase has no runtime event to explain it, such as app code
that isn't in a runtime callback, or a wait the runtime doesn't mark. A tick's
events include those between the previous tick and this one, but its elapsed
time doesn't; select the region of interest to include its trigger's work.
A tick whose start event wasn't recorded or was trimmed can't be attributed,
nor can a region that crosses one: its trigger's region closes at the next
complete tick and would hold both ticks' time. The Frames tab attributes the
region row it lists, checking the row's start and stop events against the
file instead of reading the regions again. While a session is still being
recorded the result is **provisional**: samples and events stored later can
change it, so the Frames tab reads the selected interval again every second
until the recording ends.
The analysis reads the session file and its CPU database without changing
either, and stores nothing.

```powershell
& $cli attribution session.sqlite --tick <tick-id>
& $cli attribution session.sqlite --region <region-id> --json
& $cli attribution session.sqlite --tick <tick-id> --group-unnamed --top 20
& $cli attribution imported.sqlite --tick <tick-id> --scheduling
```

`--top` sets how many phases, functions and waits the text lists (10);
`--json` lists every phase. `--group-unnamed` counts all of a module's
functions without a name as one, `Module!?`. In the JSON, `named` says whether
a function has a name (`frame` is null for such a group), and `enclosing`, in
the `inclusive` list, whether it ran around the interval. Exit codes are 0 for
a result (including unavailable CPU or scheduling, which the result explains),
2 for invalid options, 3 for a missing or unattributable interval or an
unreadable file, and 4 for cancellation.

Focused checks, the second with a real trace's scheduling:

```powershell
dotnet run --project .\WinUIProfiler.Tests -- --attribution-tests
dotnet run --project .\WinUIProfiler.Tests -- --attribution-trace-tests `
    ..\..\dxaml\test\resources\res\AppAnalysis\UIThreadUtilizationRuleFired.etl 5720
```

### Investigate one slow update

Start with a saved session from a repeatable action in your app, such as opening
a page. Keep the original ETL too if you want CPU (Precise) analysis.

1. Choose **Open session file...**, then **Frames** and **Slow ticks (over
   16.7 ms)**. Select a tick. Check its thread, start and duration, and the
   recording's coverage and lost/dropped-event notes before comparing it with
   another run. A long tick is elapsed time, not necessarily CPU work.
2. Read **Where the time went** for the selected tick (see
   [Where a slow tick's time went](#where-a-slow-ticks-time-went)): how much of
   it the UI thread was sampled running, which runtime phases held the time
   and whether the thread ran in them, the time outside every phase, and the
   waits the runtime reports. A phase with much exclusive time but few samples
   waited in it; the samples don't say on what. Select the region of interest
   instead to include the trigger's work before the tick.
3. Inspect the selected tick's events. Filter by `ApplyTemplate` or a relevant
   operation and follow an event's object link to **Objects**. Template calls
   do not each mean a control was rebuilt. Look for supporting creation and
   tree-change events; absent events leave the answer unknown.
4. Compare event timestamps with the tick's start. The tick's associated counts
   also include work between the previous tick and this one, such as a click
   handler. Its duration measures only the tick itself. Neither measure alone
   is the entire user interaction. A recorded region of interest includes its
   trigger-to-tick span, but not every app action has a recognized trigger.
5. Use **CPU (Sampled)**, select the same UI thread, and inspect the hot
   functions and callers as recording-wide context. This view and `cpu --thread`
   aggregate all retained samples for that thread, not just the selected tick;
   the tick's own hot functions are in **Where the time went**. These are
   samples, not exact executing durations or proof of why the thread waited.
   For scheduling, open **CPU (Precise)** and
   select the recorded frame or scenario, or run `attribution --scheduling` to
   split it by runtime phase. It requires the original ETL with
   context-switch, ready-thread and identity events; a live-only SQLite
   recording cannot supply them. Keep Running, Ready, Waiting and Unknown
   separate. See [CPU (Precise)](#cpu-precise-and-optional-critical-path-analysis)
   for capture prerequisites.
6. If objects appear to grow, distinguish observations from retained memory.
   Object history spans recorded mentions, not GC reachability. Cumulative
   creations, outstanding allocations, realized tree nodes and process memory
   answer different questions. Missing release events do not prove survival
   or a memory leak. Repeated snapshots can also perturb the target; compare
   equivalent capture setups and consult each snapshot's limitations.

The same first steps are available read-only from the CLI. Use IDs and thread
numbers returned by your own recording, not the placeholders below:

```powershell
& $cli info session.sqlite --json
& $cli frames session.sqlite --list --show slow --json
& $cli attribution session.sqlite --tick <tick-id>
& $cli events session.sqlite --frame <tick-id> --filter ApplyTemplate --json
& $cli timeline session.sqlite --object <object-id>
& $cli cpu session.sqlite --thread <ui-thread-id> --json
& $cli cpu session.sqlite --thread <ui-thread-id> --from-ms <start> --to-ms <end> --tree
& $cli latency imported.sqlite --interval frame:<tick-id> --json
& $cli attribution imported.sqlite --tick <tick-id> --scheduling
```

Finish with what the evidence establishes, rather than a guessed fix: "This
tick was slow and had template calls associated with it. Some calls preceded
the tick. The UI thread was sampled running for part of the tick, most of it
in `ApplyTemplate`; the recording does not establish how many rebuilt controls
or why the remaining time was spent." Add measured values and source evidence
only when your recording supplies them.

### Objects tab

The Objects tab (`Views\ObjectsView.xaml`) lists the UI elements and
composition visuals of the same session file, in the order they were first
seen, with their kind, type and name (a visual's is its owner element's label),
address, when an event first and last mentioned them, and how many events do.
The kind list shows all objects, only elements or only visuals; the search box
keeps the objects whose type, name or address contains the text. Selecting one
shows its history: the events that mention it, 100 per page, each with the
frame it belongs to. While connected or reading a trace, the tab reads the file
once a second while it is shown, keeping the list's scroll position and
selection.

Each row starts with an Element or Visual badge, and element rows have a light
blue background, visual rows a light amber one (darker shades in the dark
theme; the brushes are in `App.xaml`). The background gives way to the list's
own hover and selection colors, and high contrast uses the system colors, so
the badge is what always shows the kind. Opening an object from a tick's
event or a snapshot resets the kind list to all objects.

Snapshots don't record the runtime's element addresses, only each XAML
object's WinRT addresses (its `IUnknown` and its XAML diagnostics handle).
`PeerAssociated`, `ElementEnteredTree`, `ChildAdded` and `ChildInserted` carry
both an element's address and its WinRT object's, so
`SessionFile.FindSnapshotElement` maps a snapshot node to the element that was
at that address when the snapshot was taken (a marker provider's events of
those names aren't used). That needs the recording to have seen the element
being created or added to the tree: a session attached to a running app finds
only the elements added since.

A Composition node's address is its `IVisual` pointer, which the visual events
carry too, so `SessionFile.FindSnapshotVisual` finds the visual at that
address when the snapshot was taken. A visual inserted before the recording
started and not mentioned since isn't found.

Both lookups use the time the node's root finished being captured, not the end
of the whole snapshot: a root's objects can be released while other roots are
still being captured, and a new object can reuse the address.

### Recorded, from a trace file

To record a trace, use `logman`. Start it before the app: the kernel writes the
app's starting GPU memory values when the app opens a GPU adapter, and after
that only changes. `logman` enables the providers in every process, so other
XAML processes, such as explorer, write to the trace too; the larger buffers
(`-bs`, `-nb`) keep ETW from losing events. Then inspect the trace with
`WinUIProfiler.Cli`, which reads the file through `Ingestion\OfflineEtlSource.cs`.
The CLI reads session files the same way, and `record` writes a session file
from a trace. Run from this directory:

```powershell
'{531A35AB-63CE-4BCF-AA98-F88C7A89E455} 0xFFFFFFFFFFFFFFFF 5',
'{59E7A714-73A4-4147-B47E-0957048C75C4} 0xFFFFFFFFFFFFFFFF 5',
'{B3F4D2DB-9F31-4F20-A04A-B9B16D5961A1} 0xFFFFFFFFFFFFFFFF 5',
'{2DC72F6E-E4D1-5F58-3245-09A4243799DD} 0xFFFFFFFFFFFFFFFF 5',
'{21E0AE07-56A7-55B5-12F9-011E6BC08CCA} 0xFFFFFFFFFFFFFFFF 5',
'{DB6F6DDB-AC77-4E88-8253-819DF9BBF140} 0x6 5',
'{802EC45A-1E99-4B83-9920-87C98277BA9D} 0x44 5',
'{C44219D0-F344-11DF-A5E2-B307DFD72085} 0x1 5',
'{8C416C79-D49B-4F01-A467-E56D3AA8234C} 0x2000 4' | Set-Content providers.txt
logman create trace XamlTrace -o xaml.etl -pf providers.txt -bs 1024 -nb 16 256 -ets
# ... use the target app ...
logman stop XamlTrace -ets

dotnet build .\WinUIProfiler.Cli\WinUIProfiler.Cli.csproj -c Release
$cli = '.\WinUIProfiler.Cli\bin\Release\net10.0\WinUIProfiler.Cli.exe'
& $cli processes xaml.etl                      # event counts of the processes with XAML events, to find the PID
& $cli summary xaml.etl --pid <pid>            # event counts for that process
& $cli dump xaml.etl --pid <pid> --name CoreServices_Frame --max 20   # the events themselves
& $cli record xaml.etl --pid <pid> --out session.sqlite [--limit-mb 500] [--symbol-path <path>]  # a session file from the trace
& $cli record xaml.etl --pid <pid> --out session.sqlite [--creation-time <filetime>] [--launcher <pid>]  # the same, with what you know of the process's launch
& $cli summary session.sqlite                  # a session file holds one process; --pid is optional
& $cli objects session.sqlite --type Button    # UI elements and visuals (--kind element|visual), with first/last seen and event counts
& $cli timeline session.sqlite --object <id>   # the events that mention one object, with their frames (or --address 0x...)
& $cli frames session.sqlite                   # ticks per UI thread, with timing, whether each drew, and events per bucket
& $cli frames session.sqlite --frame <id> --bucket Xaml --filter Measure   # one tick's events, as in the Frames tab
& $cli interesting session.sqlite              # the regions of interest and the interesting rows in them, with what started each region
& $cli frames session.sqlite --list --show interesting   # the Frames tab's list, as Show = Regions of interest keeps it, with region IDs
& $cli interesting session.sqlite --region <id> --json   # one region and its rows, as JSON
& $cli launch xaml.etl --pid <pid> [--markers markers.json]   # the launch timeline, as in the Launch tab
& $cli launch session.sqlite                   # the same, from a session file
& $cli symbolize session.sqlite --symbol-path <path> [--force]   # names the functions in the CPU call stacks
& $cli cpu session.sqlite [--thread <tid>] [--top 30] [--json]   # the hottest functions, per thread and in all
& $cli cpu session.sqlite [--from-ms 0] [--to-ms 500] [--functions | --tree | --function <text>]   # every function, the call tree, or one function's callers and callees, in a part of the recording
& $cli dlls session.sqlite [--from-ms 0] [--to-ms 500] [--filter xaml] [--sort faults]   # the DLLs the process loaded, with their hard page faults
```

All these commands accept `--json`, including full event fields for `dump`,
`timeline` and `frames --frame`. JSON is written only to standard output;
diagnostics go to standard error. Enum values are strings. Null still means
unknown or unavailable, not zero. Integer tokens retain their full signed or
unsigned 64-bit values; consumers must not round them through floating-point
numbers. Existing human-readable output remains the default. `launch` still
analyzes a recorded launch, and `record` still imports an ETL; use `live` to
launch or attach to a running application.

The `events` command exposes the same event drill-down and linked object IDs as
the app's tick, region and interesting-row selections:

```powershell
& $cli info session.sqlite --json
& $cli frames session.sqlite --frame 1 --offset 0 --count 100 --json
& $cli events session.sqlite --frame 1 --bucket Xaml --filter Measure --count 100 --json
& $cli events session.sqlite --region 2 --count 100 --json
& $cli interesting session.sqlite --json
& $cli events session.sqlite --row 3 --thread 100 --json
& $cli events session.sqlite --thread 100 --first-seq 3 --last-seq 9 --json
& $cli events session.sqlite --from-ms 1200 --to-ms 1450 --json
& $cli timeline session.sqlite --object 1 --offset 100 --count 100 --json
& $cli dump session.sqlite --offset 100 --count 100 --json
```

Replace the example IDs with values returned by the corresponding query.
`--row` is an interesting row's `StartSeq`, scoped by its `ThreadId`; use an
explicit sequence range if multiple spans start there. A region automatically
selects its UI thread and sequence range. `events` returns bucket labels,
complete fields, object mentions, and pagination metadata; use each mention's
`ObjectId` with `timeline`. Its default page size is 1000. `--count 0` reads
all matches. `dump`, `timeline`, and `frames --frame` also accept `--offset`
and `--count`; without them their original limits are unchanged. `dump` accepts
either the existing `--max` or `--count`, not both.

`events` also reads a part of the recording: `--from-ms` and `--to-ms` are
milliseconds from its start, as in the events' `RelativeMilliseconds`, and
either one can be left out. The events are every thread's, or one thread's with
`--thread`; `--thread` alone reads all of the thread's events. They are in the
order in which they were recorded, which can differ a little from the order of
their times. The kernel's DLL events are left out, as in a sequence range;
`dlls` lists the loads.

`dlls` lists the DLLs that the process loaded during the recording, as the
**Dlls** tab does: each one's path, when it was mapped (`LoadMilliseconds`) and
the hard page faults in it (`HardFaults`, null when they weren't recorded). They
are in the order of their loads; `--sort faults` puts the ones with the most
hard faults first. `--from-ms` and `--to-ms` keep the loads in a part of the
recording, and `--filter` the paths that contain a text. A trace has DLL loads
only when the kernel's image load events were recorded, as by WPR's profiles.
In one without them, such as the `logman` trace above, `Recorded` is false: the
empty list then doesn't mean that no DLL was loaded. `Note` says so, and also
when earlier loads are missing, as in a recording of a process that was running
already.

`info` reports coverage, recording state, retained event bounds, and ETW loss
and profiler drops separately. Queries can read a SQLite session while the
live profiler is still writing it. A page and its separately read total can
change between queries while recording; use the returned IDs to navigate
rather than assuming an immutable list.

Exit codes are 0 for success, 2 for invalid usage, 3 for input/connection/storage
errors, and 4 for cancellation. Use `--help` for the command families.

A trace names its process by ID only. If you know more about the process, give
it to `record`:

- `--creation-time` is the process's creation time as a UTC FILETIME, a decimal
  number of 100 ns, as `targets processes --json` lists it and `live` takes it.
  A trace without the kernel's process events, such as the `logman` trace
  above, then has a launch timeline from the process's creation: `record`
  places the time on the trace's clock, with the start time that the trace's
  header has on both clocks. When the trace has the kernel's event for the
  creation, within a second of that time, the event is used as before; in the
  traces measured, it came 0.1 to 0.2 ms after the creation time. The time also
  tells the process from others that had its ID earlier or later in the trace:
  their events are left out. If the computer's clock was changed between the
  creation and the recording, the time can miss the trace; `record` then warns
  and doesn't use it for the launch. With the time, the trace's session can also
  be used with a tree snapshot of the process (see
  [below](#headless-live-profiling-and-snapshot-analysis)).
- `--launcher` is the ID of the process that asked Windows to start the app,
  such as a script or a tool. It replaces the parent process that the kernel's
  event names, which can be another one, since Windows can start a packaged app
  from a process of its own. The launch timeline then has that process's
  [launcher milestones](#launcher-milestones).

```powershell
$app = Get-Process -Id <pid>
& $cli record xaml.etl --pid $app.Id --creation-time $app.StartTime.ToFileTimeUtc() --out session.sqlite
```

The session's JSON, as `record`, `info`, `events` and `launch` print it, has
the creation time given (`ProcessCreatedUtc`), and what converts times:
`StartQpc` is the QPC value of time zero, from which every `...Milliseconds`
counts, and `QpcFrequency` is the clock's ticks per second. `CompleteFromQpc`
is from when the file is complete, null when it's not trimmed, and
`HardFaultsRecorded` says whether hard page faults were recorded.

A `logman` trace of these providers has no CPU samples; see
[CPU sampling and symbols](#cpu-sampling-and-symbols) for a trace that has them.

The app reads a trace too (`Ingestion\TraceReplay.cs`). Select **Recorded
trace (.etl)** as the connection mode, then type the trace's path or browse for
it. The app lists the processes with XAML events in the trace, most events
first, with their event counts and the trace times of their first and last
events, and selects the process if there is only one. A process is named only
when the trace has the kernel's process events, as a WPR trace has. **Open
trace** reads the selected process's events into a new session file, named
after the process, or after the trace when the process has no name. The events
go through the same pipeline and processors as a live session's, so the file
holds the same events, UI elements, visuals and ticks as one `record` writes
from the trace, and the Launch, Frames and Objects tabs follow it as it grows.

- A reader thread reads the file in its order and posts the process's events to
  the processing thread's queue, which holds as many events as a live
  session's. When the queue is full, the reader waits instead of dropping
  events, so no event of the process is dropped, and the connection panel's
  dropped count stays 0. Its lost count is the number of events ETW lost while
  the trace was recorded, of any process. As in a live session, the 500 MB
  limit can still delete the oldest events from the session file (see Session
  files above); the panel then says from when the file is complete.
- ETW delivers a trace's events in timestamp order, merging the processors'
  buffers, but events with the same timestamp on different processors can come
  in any order. The events keep the file's order; the connection panel
  counts the process's events whose timestamp is earlier than the event before
  them as out of order. In the traces measured, there were none.
- Timestamps in a trace count ticks of the recording machine's clock, whose
  frequency can differ from this machine's, such as 24 MHz on many Arm64 PCs
  and 10 MHz on many x64 PCs. Before reading the process's events, the app
  works out the trace's frequency from its first events and stores it in the
  session file, so their times are right from the first frame; `record` does
  the same. When it can't be worked out, as in a damaged or very short trace, it
  is derived from the process's events once they span a second.
- The connection panel shows how much of the trace has been read. **Stop**
  ends the reading, as does closing the app: the events already read are
  stored, so the session file holds the process's events from the start of the
  trace to about where the reading stopped.
- Most events of other providers, such as the kernel's in a WPR trace, are
  skipped without being decoded, in the CLI too. The kernel's process events,
  which name the processes in the list, and the graphics kernel's events, among
  them the GPU memory events, are still decoded. On the machine measured,
  listing the processes of a 17.9-second WPR trace of the WinUI 3 Gallery took
  about a second, and reading the app's 101,281 events less than two.
- A trace has no running process, so there are no live metrics or tree
  snapshots for it. The CLI can use the trace's session with a tree snapshot
  taken while the trace was recorded.

## Headless live profiling and snapshot analysis

The CLI uses the same connection, sampling, recording, snapshot and comparison
engines as the desktop app. It does not load WinUI or open a profiler window.
Live commands require Windows, compatible x64/ARM64 payloads, a target exposing
WinUI diagnostics, appropriate process/ETW permissions, and explicit trust in
the local binaries. Offline queries do not require native connection payloads.

Build and stage the complete console frontend from this directory:

```powershell
.\scripts\Build-Cli.ps1 -Configuration Release -Platform x64
$cli = '.\artifacts\cli\win-x64\Release\WinUIProfiler.Cli.exe'
# Add -Publish for a self-contained deployment, or -OutputDirectory for another destination.
& $cli targets processes --json
& $cli targets apps --json
& $cli live --exe 'C:\Apps\MyApp\MyApp.exe' --trust-local-binaries --duration 30 --json
& $cli live --aumid 'Contoso.App_abcdefghijklm!App' --trust-local-binaries --interactive
& $cli live --pid 1234 --trust-local-binaries --session-directory C:\Captures\Run1 `
    --snapshot-directory C:\Captures\Run1\Snapshots --snapshot-interval 10 --duration 60 --json
```

Distribute the whole build/publish output, including `ConnectionPayloads`,
`NativeLauncher` and `WinUIProfiler.Native.dll`. `Build-App.ps1` and
`Build-Cli.ps1` share native payload building/staging and hash verification.
Use `-Platform ARM64` for an ARM64 host; both target TAP/injector and launcher
architectures are staged. Packaged-app discovery uses Windows' inbox
`Get-StartApps`, filtered to packaged AUMIDs.

Specify exactly one target. `--arguments` passes an unpackaged app's command
line; `--working-directory` selects its initial directory. Attach can also take
`--creation-time` with the FILETIME returned by process discovery, preventing a
reused PID from selecting another process. `--endpoint` chooses the TAP endpoint
(default 1). `--payload-directory` overrides the executable-relative payload
directory, and `--markers` selects the same marker configuration as the app.

`live` keeps one foreground connection, automatically captures the initial
snapshot, and emits metrics until the target exits, the duration expires, or
Ctrl+C is pressed. `--interactive` also accepts `status`, `snapshot` and `stop`
lines on stdin. These commands reuse the same authenticated connection rather
than repeatedly attaching. Stopping disconnects and finalizes recording; it
does not terminate the target. Read the reported recording path with the
analysis commands, including while recording continues in another terminal, or
show it in the desktop app with `WinUIProfiler.App.exe --open <path>`.

With `--json`, live output is NDJSON: one `{"type":"...","data":...}` record per
line. Types include `status`, `metrics`, `snapshot` and final `summary`.
Target discovery uses a `targets` envelope. Status and summary expose recording
and snapshot paths, connection health and unavailable telemetry. Diagnostics
remain on stderr; ETW/recording failure is not reported as a successful complete
capture. Samples include their timestamps, units and unavailable reasons.

For private WinUI DLLs, prepare and launch headlessly using the existing script.
(To launch without recording, see [Start an app with private WinUI DLLs from the
command line](#start-an-app-with-private-winui-dlls-from-the-command-line).)

```powershell
.\scripts\Profile-App.ps1 -MuxPath D:\out\Microsoft.UI.Xaml.dll `
    -MuxcPath D:\out\Microsoft.UI.Xaml.Controls.dll -ExePath C:\Apps\MyApp\MyApp.exe `
    -Headless -Duration 30 -Json -SessionDirectory C:\Captures\PrivateRun
```

Headless preparation requires an already elevated shell instead of a UAC
relaunch that loses console I/O. It retains the staged runtime and never
terminates the target on exit; remove that staging only after the target exits.
For an already prepared runtime, `live` accepts `--private-runtime`,
`--runtime-source`, `--launch-directory`, optional `--redirect-controls` and
`--launcher-directory`. `private-runtime prepare` returns the first three as
`runtimeDirectory`, `runtimeSource` and `launchDirectory`. See the
private-runtime section for compatibility limits.

Capture, inspect and compare snapshots without the desktop app:

```powershell
& $cli snapshot capture --pid 1234 --trust-local-binaries --out C:\Captures\Before.json --json
# Change the target's UI, then capture again.
& $cli snapshot capture --pid 1234 --trust-local-binaries --out C:\Captures\After.json --json
& $cli snapshot list C:\Captures --json
& $cli snapshot tree C:\Captures\Before.json --tree xaml --depth 3 --json
& $cli snapshot node C:\Captures\Before.json --tree xaml --node 1 --json
& $cli snapshot matches C:\Captures\Before.json --tree xaml --node 1 --json
& $cli snapshot diff C:\Captures\Before.json C:\Captures\After.json --changes added,removed --json
& $cli snapshot diff C:\Captures\Before.json C:\Captures\After.json --tree composition --properties changed --json
& $cli snapshot resources C:\Captures\Before.json C:\Captures\After.json --json
& $cli snapshot resources C:\Captures\Before.json C:\Captures\After.json --session C:\Captures\session.sqlite --json
& $cli snapshot history C:\Captures\After.json --tree xaml --node 1 --session C:\Captures\session.sqlite --json
```

`snapshot capture` records a session while it is connected, and returns exit code 3
when ETW or the recording is unavailable, although the snapshot itself was saved.
`--no-recording` takes the snapshot only, without ETW, CPU samples, metrics or a
session file. It works with normal rights and without membership in Performance Log
Users; only an app that runs as administrator needs an elevated profiler. The result
then has `off` as `etwState` and `recordingState`.

`--count` (1 to 1000) and `--interval` (1 to 3600 seconds) take several snapshots over
one connection, for example to find what grows over time:

```powershell
& $cli snapshot capture --pid 1234 --trust-local-binaries --no-recording `
    --out C:\Captures\Tree.json --count 5 --interval 10 --json
```

This writes `Tree.json` and `Tree-2.json` to `Tree-5.json`, which must all be new files.
The interval is the time from the start of one snapshot to the start of the next. Ctrl+C
ends the series with exit code 4, and an app that closes ends it with exit code 3; the
snapshots taken so far are kept in both cases. `startQpc` and `endQpc` of each `snapshot`
line say when it was taken, on the same clock as a recorded session.

Capture requires a new output file and saves atomically without overwriting an
existing capture. Node IDs are positive decimal IDs local to a capture and
tree, not object addresses. Tree depth defaults to unlimited; depth zero shows
only starting nodes. `node` includes all captured properties, including values
the UI hides as defaults. `matches` provides cross-tree IDs instead of requiring
a click. Tree/diff JSON is flat and acyclic, retaining parent, child, root and
matching IDs for reconstructing or navigating arbitrarily deep hierarchies.

Diffs require the same process instance. They expose added, removed, property,
moved and reordered changes; `--changes` accepts comma-separated categories,
`all`, or `unchanged`. Ancestor context and correlated nodes are preserved, with
explicit context flags, so added/removed results can still navigate both trees.
`--node ID --side before|after` selects a merged comparison subtree (default
side `after`). `--properties all|changed` controls property details; presence
flags distinguish a missing property from a captured JSON null.

`resources` accepts one snapshot or a before/after pair. Counter values and
deltas retain full precision; unsupported lifetimes and unavailable captures
remain explicit rather than becoming zero. `history` resolves a node using
its root's capture-end QPC, validated process identity, and the proper XAML or
composition address domain. A matching session with no retained correlation
returns `status: "unavailable"` and a null object ID, not an invented match.

With `--session`, `resources` adds what a recording of the same process knew at
the time of each snapshot: `textures`, its Direct3D 11 textures with the sizes of
their allocations, and `composition`, the number of its composition objects of
each kind. `resources` and `history` take a session that `live` or the app
recorded. They also take one that `record` made from a trace, when:

- `record` was given the process's creation time, since another process can have
  had the same ID. The snapshot file has it as `creationTimeFileTime`.
- The trace's timestamps are QPC values, as in the traces of `logman` and WPR.
- The snapshot was taken while the trace was recorded, and no part of the trace
  is missing, as in a file that was cut off or a circular one that was full. WPR
  replaces the oldest events too when its memory is full, unless it was started
  with `-filemode`.

```powershell
& $cli record C:\Captures\trace.etl --pid 1234 --creation-time <filetime> --out C:\Captures\session.sqlite
& $cli snapshot resources C:\Captures\Before.json C:\Captures\After.json --session C:\Captures\session.sqlite
```

The textures come from Microsoft-Windows-Direct3D11, their sizes from
Microsoft-Windows-DxgKrnl and the composition objects from
Microsoft-Windows-DirectComposition. The `logman` trace
[above](#recorded-from-a-trace-file) has all of them.

Each part has a status for each snapshot, `beforeStatus` and `afterStatus`:

| Status | Meaning |
| --- | --- |
| `available` | The values are what the recording knew at the snapshot's time |
| `noEvents` | The recording has no such events of the process up to then |
| `differentProcess` | The session is of another process, or doesn't say when its process was created |
| `differentClock` | The recording's times aren't known to be on the snapshot's clock |
| `outsideRecording` | The snapshot was taken before the recording started or after it ended, or a part of the trace is missing |
| `historyTrimmed` | The recording's events up to then were removed to limit its size |
| `notRecorded` | An older profiler wrote the session file, without this data |

`note` says it in words, and also what can be missing from available values,
such as the objects that were created before the recording started. With one
snapshot, its values are in `after...`, as for the counters, and the ones in
`before...` are null. Null means that a value isn't known, not zero.

A texture's `beforeBytes` and `afterBytes` are the sizes of its allocations, and
those of `textures` are the sums of the known ones. `change` is `added`,
`removed`, `changed` or `unchanged`, and `notComparable` when only one snapshot
has values. The numbers in `composition` are the native objects that were
created by then and whose release wasn't recorded by then, which doesn't prove
that they still existed. `resourceName` is WinUI's name for the kind when most
of its objects could be linked to that name, which is inferred from the order of
the events, and otherwise the number of the native type. `nativeTypes` has the
number either way. WinUI's own creation counters stay in `resources`.

`snapshot list` validates top-level JSON files, retaining malformed entries
with their errors and returning exit code 3 when any cannot be read. Its file
timestamp is the last-write UTC time, not an inferred capture UTC time.

## Compare repeated runs

`compare-runs` reads existing **saved profiler SQLite recordings** directly,
read-only. No runner, manifest, app instrumentation or copied measurement values
are required. First list the profiler's recognized regions and UI-thread ticks,
then explicitly select corresponding action boundaries in each recording:

```powershell
& $cli compare-runs C:\Captures\before.sqlite --list
& $cli compare-runs C:\Captures\after.sqlite --list --json
& $cli compare-runs C:\Captures\before.sqlite C:\Captures\after.sqlite `
    --before-region 12,39 --after-region 8,25 --json
# To compare ticks instead, use --before-tick and --after-tick.
```

IDs are local to each file, not cross-recording identities or object pointers.
Regions use `InterestingRows` boundaries and their thread's recorded events,
as in the app. A region ends at the next tick's stop; it need not cover an entire
user action or end at presentation. Ticks use `Ticks`, including its attribution
of events between ticks to the next tick. Do not mix tick and region selections.
Inspect `interesting` and `events` when choosing boundaries; matching triggers
alone do not establish equivalent actions.

For repeated captures, repeat `--before` and `--after`, placing each file's
selector before the next file on that side. Each file can have different IDs:

```powershell
& $cli compare-runs `
    --before C:\Captures\before1.sqlite --before-region 12,39 `
    --before C:\Captures\before2.sqlite --before-region 18,47 `
    --after C:\Captures\after1.sqlite --after-region 8,25 `
    --after C:\Captures\after2.sqlite --after-region 14,33 --json
```

Output retains every selected observation, source path, saved session identity
and capture health. Each recording has count, median, min/max and nearest-rank
P95 for elapsed milliseconds and recorded event counts, with per-observation
XAML/Composition/Other buckets. Overall differences compare **run medians**, not
pooled repetitions. One file per side is supported but cannot show between-run
variation. Selecting the same saved session twice, including a copied file, is
an error.

Missing IDs, empty selections, incomplete ticks and selected boundaries affected
by trimming are errors, never zero-duration successes. Listed regions come from
the existing region view; selected regions are also checked for partially
trimmed ticks that could extend a region past its original end.
Capture loss, unknown loss and size-limit trimming remain explicit;
retained scopes can still show observed differences, not complete-work claims.
The optional sampled-CPU sidecar is not needed or read by this command.

The files do not establish matching inputs, starting state, builds, machines or
provider settings. Keep these conditions consistent yourself. Differences are
observations, not statistical significance or proof that a fix helped. Counts
are recorded events, not inferred control rebuilds, allocations or leaks.

## Launch timeline

The Launch tab (`Views\LaunchView.xaml`) shows when the target reached each
milestone of its launch: the built-in ones, the process's creation and the
first frame drawn, and those of the marker configuration, such as the first
event an app writes when it is ready to use, or one its launcher writes as it
starts the app (see [Launcher milestones](#launcher-milestones)). It reads the
session file the Frames and Objects tabs show, once a second while it is
recorded, so it follows a launch from the app as it happens. The CLI's `launch`
command prints the same timeline for a trace or a session file.
`Launch\LaunchTimeline.cs` finds the milestones.

- Times are in milliseconds from the earliest launcher milestone before the
  process's creation, if there is one, or else from the creation, which the
  session knows for a launch from the app, an attach, and a trace with the
  kernel's process events, as a WPR trace has, or whose `record` was given the
  creation time (`--creation-time`); the summary says which.
  Otherwise, as in a trace recorded with the `logman` commands above, they are
  from the start of the recording, the process's first event in the trace,
  and the tab says so.
- The milestones are in time order. Each shows its time, the time since the
  milestone before, a bar from the milestone before to it on a scale that ends
  at the last milestone, the event that marked it, "(launcher)" for a launcher
  milestone, its thread, and how many events marked it; its time is the first
  one's, or for a launcher milestone, the one nearest the process's creation.
  The milestones not reached are listed below them.
- The first frame drawn is when the first tick that drew on the first UI thread
  ended, the first of the ticks the Frames tab gives for a launch.
- Attached to a running process, or in a trace of one whose creation time is
  known, the recording starts after the launch: the tab says when, from the
  process's creation, and the milestones before it are missing, as are the
  first frame drawn and the milestones whose event repeats (`repeats`), such
  as **First frame start**: the first such event the recording saw need not be
  the launch's.
- When the session file has deleted its oldest events to stay within its size
  limit before the tab read them, as when **Reload** reads a long recording
  again, milestones among them may be missing or show a later event, and the
  tab says so. The first frame drawn is then not reached unless the tab found
  it before, as the Frames tab shows no launch frames for such a file.

### Marker configuration

The marker configuration is a JSON file, which can have comments and trailing
commas: the providers to record along with the XAML providers, and the
milestones. The profiler uses `%LOCALAPPDATA%\WinUIProfiler\markers.json` when
it exists, and otherwise the default, `Launch\markers.json`, whose milestones
are the steps a WinUI app's launch goes through:

| Milestone | Event |
| --- | --- |
| User click, Activation requested, ShellExecute | Windows' launch events, from the launcher (see [Launcher milestones](#launcher-milestones)) |
| Process created | Built in |
| XAML init | Microsoft-Windows-XAML `InitializeCore/Start`: WinUI starts initializing on the app's UI thread |
| First XAML load | Microsoft-Windows-XAML `ApplicationLoadComponent/Start`: the first XAML the app loads, usually its `App.xaml` |
| Window creation | Microsoft-Windows-XAML `CreateWindow/Start` |
| Root visual set | Microsoft-Windows-XAML `PutRootVisual/Start` |
| Window shown | Win32kTraceLogging `FirstMainWindowShownForProcess`: Windows first shows the app's main window |
| First frame start | Microsoft-Windows-XAML `Frame/Start`: the first UI thread frame starts |
| First layout done | Microsoft-Windows-XAML `Layout/Stop` |
| Loaded events | Microsoft-Windows-XAML `RaiseAllLoadedEvents/Stop` |
| First UI thread frame | Microsoft.UI.Xaml `FirstUiThreadFrameEnd`: the first UI thread frame ends, whether or not it drew |
| First frame drawn | Built in |
| UI responsive, Visible complete | Microsoft.Windows.AppLifeCycle `ModernAppLaunch_UIResponsive/Stop` and `ModernAppLaunch_VisibleComplete/Stop`: Windows' measures of when the app's UI responded and was complete, which some apps log, such as Paint |

No event marks an app's `WinMain`; the nearest is **XAML init**. The tab
shows the milestones in time order, which can differ from the table's: an app
can draw its first frame before Windows shows its window, so **Window shown**
can come after **First frame drawn**. **Edit markers** in the Launch tab
creates the file from the default the first time and opens it in Notepad, or
in the app that opens `.json` files if Notepad can't start; once it is saved,
**Reload** reads it again and shows its milestones. The file is a copy, so it
doesn't get the default's later changes, such as new milestones; delete it to
use the default again. When the file is not valid, the tab says why and uses
the default, so a mistake in it never stops a connection. The CLI does the
same, with a warning; it reads another file with `--markers`, and stops with
exit code 3 when that file is not valid.

The configuration's providers are recorded for the same process as the XAML
providers, live at their level and keywords, and from a trace as the trace has
them; those a launcher milestone names are recorded for the launcher too.
Their events are saved to the session file. Live, Win32kTraceLogging is
enabled for every process, because Windows registers it in the kernel, and ETW
doesn't enable a provider registered in the kernel for a session that filters
by process; the events of other processes are skipped as they are read. A
provider added to the configuration is recorded from the next connection or
trace read; a milestone added for a provider already recorded shows at once.

An app marks a milestone by writing an event, such as with an `EventSource` in
C#:

```csharp
private static readonly EventSource Markers = new("Contoso.App");

// When the app is ready to use:
Markers.Write("ReadyToInteract");
```

and a configuration that names it:

```json
{
  "version": 1,
  "providers": [
    { "name": "Contoso.App" }
  ],
  "milestones": [
    { "builtin": "ProcessCreated" },
    { "builtin": "FirstFrameDrawn" },
    { "provider": "Contoso.App", "event": "ReadyToInteract", "label": "Ready to interact" }
  ]
}
```

The file has `version` 1, `providers` (optional) and `milestones`. A provider
has:

| Property | Meaning |
| --- | --- |
| `name` | Required. Without `guid`, the provider's GUID is the one EventSource and TraceLogging derive from its name |
| `guid` | The GUID of a provider whose GUID is not derived from its name |
| `level` | From 1 (critical) to 5 (verbose, the default), or a provider's own higher level |
| `keywords` | A number, or a string such as `"0x400000000000"`; all by default |

The XAML providers, Microsoft-Windows-Direct3D11, Microsoft-Windows-DxgKrnl and Microsoft-Windows-Win32k,
which the profiler always records, can't be in `providers`; milestones name
them without listing them. A milestone has:

| Property | Meaning |
| --- | --- |
| `builtin` | `ProcessCreated` or `FirstFrameDrawn`, labelled "Process created" and "First frame drawn" unless it has a `label` |
| `provider`, `event` | Instead of `builtin`: the first event of this name from this provider marks the milestone. The provider is one in `providers`, or one the profiler always records, such as `Microsoft.UI.Xaml` or `Microsoft-Windows-XAML` |
| `where` | Field values the event needs, such as `{ "Items": 200 }`. A number matches a numeric field with that value; a string, `true` or `false` matches the field's value as text, case-insensitively |
| `label` | The milestone's name |
| `labelFrom` | Instead of `label`: a field of the event. The first event with each value of the field is a milestone named by the value, for an app that writes one event for all its milestones and names each in a field |
| `process` | An executable name, with or without `.exe`: the milestone is only for that app, and for a session whose process name is not known |
| `from` | `app`, the default, or `launcher`: an event of the process that launched the app marks the milestone (see [Launcher milestones](#launcher-milestones)). Its provider is one in `providers`; a built-in milestone has no `from` |
| `repeats` | `true` for an event the app writes again after its launch, such as once a frame or once a UI thread, as the default's XAML events are. A session attached to a running app doesn't reach the milestone, as the first such event it records need not be the launch's. A built-in or launcher milestone has no `repeats` |

Provider, event and field names match case-insensitively. Property names are
case-sensitive, and an unknown one is an error. An EventSource method named
`XxxStart` or `XxxStop` writes the event `Xxx/Start` or `Xxx/Stop`, and `Write`
the event it names.

A trace has an app's events only if its provider was recorded: add its GUID to
`providers.txt` (see [Recorded, from a trace file](#recorded-from-a-trace-file)).
PowerShell gives an EventSource's:
`[System.Diagnostics.Tracing.EventSource]::new('Contoso.App').Guid`.

### Launcher milestones

A milestone with `"from": "launcher"` is marked by an event of the target's
launcher, the process that created it: for a launch from the app, the
profiler, or with private WinUI DLLs, the process that starts the app for it;
in a trace, such as File Explorer or PowerShell. The default configuration has
three, from Windows' launch events: **User click** (`AppLaunch_UserClick`),
which the shell writes for a user's click that launches an app, but not for a
launch from the profiler or by UI Automation,
**Activation requested** (`TryActivateDesktopAppXApplication/Start`), when a
packaged desktop app is activated, and **ShellExecute**
(`ShellExecuteExW/Start`). The times are from the earliest of them before the
process's creation, so the timeline starts where the launch did; the summary
says which, and names the launcher.

- The session knows the launcher for a launch from the app, the process's
  parent, and for a trace with the kernel's process events, from the event for
  the process's creation, which names its parent. `record --launcher <pid>`
  names another one, for an app whose parent isn't the process that asked for
  it. With `--creation-time` too, a trace without the kernel's process events
  can have launcher milestones. An attach, or another trace without those
  events, has no launcher milestones, and doesn't list them as not reached.
- A launcher can launch other apps, so only its events within 10 seconds of
  the process's creation count, and the one nearest the creation marks the
  milestone. A start event after the creation started something else, such as
  a `ShellExecuteExW/Start` when the launcher opens another file, and doesn't
  count.
- In a trace, only the launcher's events that are part of the launch count, so
  each app a script launches gets its own:
  - An event with an activity ID, as the start and stop events of
    `ShellExecuteExW` and `TryActivateDesktopAppXApplication` have, counts
    when the launcher created the process during the activity, whose stop
    event is at most 10 seconds after the creation, and the thread of the
    activity's start event created the process; or else no thread created it
    while running another of the launcher's activities, but one did create
    each other process the launcher created during the activity. So when a
    script's launches overlap, each app gets its own; but when the trace
    doesn't say which threads created them, an activity during which the
    launcher created more than one process counts for none of them. The
    thread that created a process is the parent of its first thread, from the
    kernel's thread events, when it is a thread of the process's parent. Such
    a call starts up to hundreds of milliseconds before the creation, so its
    start can be nearer the launcher's previous creation; it can create the
    process on another of its threads; and a call that created no process, as
    when the launch's process is created by another process, doesn't count
    for a process the launcher creates later.
  - An event without an activity ID counts as an event of the activity its
    thread was in: that of the thread's latest event with an activity ID,
    when the activity's start event is one of the launcher's events within 10
    seconds of the creation and the activity hadn't stopped before it.
    `ShellExecuteExW` writes `AppLaunch_UserClick` without one on a thread of
    its own, as for PowerShell's `Start-Process ms-settings:`, a call that
    creates no process itself, so that click doesn't count for a process
    PowerShell creates later.
  - A start event of no activity, or whose stop event is more than 10 seconds
    after the creation or not in the trace, counts when the process was the
    first the launcher created after it.
  - Any other event counts when it is nearer the creation than the launcher's
    creation of any other process.
  - The launcher is the process with its ID from its start until its end, so
    the events of another process with the same ID don't count.
- File Explorer opening an app's executable writes no `ShellExecuteExW/Start`,
  and writes `AppLaunch_UserClick` after it creates the process, 34 ms after in
  the trace measured, so the times of such a launch are from the creation, and
  User click comes after it.
- The launcher's events are saved to the session file, but the Frames and
  Objects tabs show only the target's.
- For a launch from the app, the profiler activates a packaged app itself, so
  the launch has **Activation requested** and **ShellExecute**, but creates an
  unpackaged app's process directly, which writes neither. With private WinUI
  DLLs, `ProfilerLauncher.exe` starts the app: it activates a packaged app
  through a COM surrogate, `dllhost.exe`, which creates the process and is its
  launcher, so the launch has both; it creates an unpackaged app's process
  directly, so the launch has neither, and has exited by the time the profiler
  looks, so the summary shows only its process ID.
- A UWP app's process is created by a Windows service, svchost.exe, rather
  than by the process that launched it, so its launcher is that service.

A trace has the launcher milestones only if it has, in one file, the kernel's
process events and the configuration's providers, and tells overlapping
launches apart with the kernel's thread events. The `logman` commands of
[Recorded, from a trace file](#recorded-from-a-trace-file) don't record the
kernel's process and thread events. WPR can record them in one file with the
providers: use a profile with the kernel's process and thread events, the
providers in `providers.txt`, and the configuration's providers, such as an
app's own. Microsoft-Windows-DxgKrnl, Microsoft-Windows-Win32k and
Win32kTraceLogging write from the kernel, so only to a session in nonpaged
memory, which WPR uses only for a provider with `NonPagedMemory="true"`: give
them that, in a small collector of their own, or their GPU memory, window
focus and window shown events are lost. The default configuration's providers
are:

| Provider | GUID |
| --- | --- |
| Microsoft.Windows.AppLifeCycle.UI | `ee97cdc4-b095-5c70-6e37-a541eb74c2b5` |
| Microsoft.Windows.ApplicationModel.DesktopAppx | `5526aed1-f6e5-5896-cbf0-27d9f59b6be7` |
| Microsoft.Windows.ShellExecute | `382b5e24-181e-417f-a8d6-2155f749e724` |
| Microsoft.Windows.AppLifeCycle | `ef00584a-2655-462c-bc24-e7de630e7fbf` |
| Win32kTraceLogging | `487d6e37-1b9d-46d3-a8fd-54ce8bdf8a53` |

Record Win32kTraceLogging with keywords `0x400000000000`, as the configuration
does, which keeps it to a few events.

Then, with the profile in `launch.wprp` and `$cli` as above:

```powershell
wpr -start launch.wprp -filemode               # from an elevated prompt, before the launch
# ... launch the app ...
wpr -stop launch.etl
& $cli processes launch.etl                    # to find the app's PID
& $cli launch launch.etl --pid <pid>
```

## CPU sampling and symbols

Each session's separate CPU database holds the target's sampled CPU call stacks, as WPA's
**CPU Usage (Sampled)** shows them. The functions in them are named from a
symbol path you give, and a trace's [C# functions](#c-functions) from the .NET
runtime's events in it.

Where the samples come from:

- **Live:** while connected, the profiler runs its own real-time kernel session.
  It samples every processor's call stack every millisecond, as WPR's CPU
  profile does, and keeps the target's samples. The kernel allows this only to
  an elevated (administrator) profiler. Unelevated, the profiler says so and
  records events only.
- **From a trace file:** `record` and the App's trace import keep the target's
  samples when the trace has them. That takes a CPU profile with stacks, such
  as WPR's `GeneralProfile` or `CPU`, started with a file-mode WPR profile of
  the providers in `providers.txt`, say `xaml.wprp`, from an elevated prompt:
  `wpr -start CPU -start xaml.wprp -filemode`. Give that profile's collector
  large buffers, as the `logman` command's `-bs` and `-nb` do, or ETW loses
  events. The `logman` trace above has no samples. A trace whose stacks were
  compressed (stack keys) keeps only each sample's leaf frame. A trace's
  samples are matched to the target by process ID alone, so if another process
  had that ID earlier or later in the trace, its samples are kept too, unless
  `record` was given the target's creation time (`--creation-time`); live
  sampling also checks that a sample is from after the target's creation.

A module's PDB identity (PDB name, GUID and age) is the one the trace recorded.
When it recorded none, it's read from the module's file, if that is still the
image that was loaded (same time stamp and size). The samples are stored in:

| Table or view | What it holds |
| --- | --- |
| `CpuSessionInfo` | The main recording's `SessionId` and a durable `Trimmed` flag for CPU sampling loss; no separate recording clock |
| `CpuSampling` | One row: the time each sample stands for (`IntervalMs`), the `Samples` and `Dropped` counts, whether stacks were compressed, the last symbol path, and why samples are missing or partial (`Note`) |
| `CpuSamples` | Each sample's time, process, thread and call stack (`StackId`, its leaf frame) |
| `CallStacks`, `CodeAddresses` | The call stacks as a tree from their root frames, and each frame's address, offset in its module (`Rva`) and `Function`. `Managed` is 1 for a function named from the trace's .NET events; one compiled while the app ran is in its assembly's module, without an `Rva`. |
| `Modules` | The images and drivers the stacks ran in (`ProcessId` -1 for a driver), their PDB identity, and `SymbolStatus`: `Resolved`, `NotFound` (no location in the path has the PDB), `NoIdentity` (no PDB identity was recorded or read), `Portable` (managed code, whose portable PDBs have no native function names) or `Error`; null for a module that wasn't looked up. `SymbolFile` is the PDB used, or why none was found. |
| `CpuFrames`, `CpuSampleDetails`, `HotFunctions` | The [shared views](#shared-queries-views). A frame is `Module!Function`, or `Module!0xRva` until it's named. |

The symbol path takes WPA's forms, separated by `;`. Only the locations in it
are searched: `_NT_SYMBOL_PATH` is never read, and no server is added. What the
profiler stores or shows of the path, such as `CpuSampling.SymbolPath` and its
messages, leaves out a URL's user name, password, query (such as a SAS token)
and fragment; searching uses the path as given.

| Element | Searches |
| --- | --- |
| `D:\out\bin` or `\\server\share\symbols` | The folder, flat and as a symbol store |
| `srv*C:\Symbols*https://msdl.microsoft.com/download/symbols` | The server, downloading into `C:\Symbols` |
| `srv*https://msdl.microsoft.com/download/symbols` | The server, downloading into the path's cache: the first `cache*dir` or `srv*dir*server`, else the first local `srv*dir`, else `%TEMP%\SymbolCache` |
| `srv*C:\Symbols*\\server\share*https://server` | Each location in turn, downloading into `C:\Symbols` |
| `cache*C:\Symbols` | The folder as a symbol store; it's also the path's cache |
| `https://server/symbols` | The server |

`http://symweb` is read as `https://symweb.azurefd.net`, which needs an Azure
CLI sign-in (`az login`): the profiler gets its token from
`az account get-access-token`. Other servers get your Windows credentials. A
server that doesn't answer within 30 seconds, or a share within 10, isn't asked
again. The first run downloads the PDBs and can take minutes; the cache makes
later runs fast.

To name the functions:

- **App:** fill in **Symbol path** before connecting or opening a trace, or
  pass `--symbol-path`. While the session records, or the trace is read, the
  **CPU** tab names the functions of the stacks it shows, in memory, as their
  PDBs are found (see [CPU tab](#cpu-tab)). When the session or the trace's
  reading ends, the functions are named in the session file in the background,
  and after a private-runtime startup handoff in each of its processes' files,
  the displayed one first. The **CPU** line shows the samples and how many
  modules and code addresses were named, and its tooltip has the details.
  Closing the window stops naming; modules already done stay named.
- **Script:** `Profile-App.ps1 -SymbolPath <path>` passes the path to the App.
  Include the folder with your private DLLs' PDBs, such as `D:\out`. The script
  resolves relative folders from the current folder and expands environment
  variables, which an elevated relaunch wouldn't have, before passing it on.
- **CLI:** `record --symbol-path <path>` names them once the session file is
  written. `symbolize session.sqlite --symbol-path <path>` names them in an
  existing session file. Run again, it skips the modules already named, so
  another path can fill in the rest; `--force` names them all again. Both
  print a line for each module as soon as it's done. With `--json` these lines
  go to standard error, with how many of the modules to look up are done, so a
  program can show the progress while it waits:
  `[3/120] ntdll.dll: named 355 of 355 addresses from ...`. It has to read both
  outputs at the same time. The `cpu` command shows the functions (see
  [CPU samples in the CLI](#cpu-samples-in-the-cli)).

### C# functions

When `record` or the App reads a trace, it names the C# functions in the stacks
from the .NET runtime's events, without a symbol path:
`MyApp.dll!MyApp.MainPage.LoadRows` is the assembly's file, and the namespace,
type and method. Overloads have the same name. A generic type has its
arguments, `System.Collections.Generic.List<System.Int32>.Add`;
`System.__Canon` stands for any class, since .NET compiles such code once for
all of them. `record` says how many functions it named (`ManagedFunctions` in
its JSON), and `symbolize` keeps these names, also with `--force`.

The functions that the C# compiler makes of parts of a method are named after
the method. `MyApp.MainPage.LoadRows (lambda 2)` is a lambda in `LoadRows`, and
`MyApp.MainPage.LoadRows.Parse` its local function `Parse`. The number counts
the method's lambdas and local functions in the order of the code, those in
inner blocks last. The code of an `async` method or an iterator has the method's
own name, so in a call tree an `async` method calls itself, through .NET's
`AsyncMethodBuilderCore.Start`.

WPR's `CPU` and `GeneralProfile` record the methods that .NET compiles while the
app runs. Another recorder needs these providers, at level 5: below it, .NET
leaves out the names.

| Provider | Keywords | What it records |
| --- | --- | --- |
| `Microsoft-Windows-DotNETRuntime` `{E13C0D23-CCBC-4E12-931B-D9CC2EEE27E4}` | `0x2000000018` | Methods when they are compiled, precompiled methods when they are first called, and assemblies when they are loaded |
| `Microsoft-Windows-DotNETRuntimeRundown` `{A669021C-C450-4609-A035-5AF59AF4DF18}` | `0x78` | The methods and assemblies an app had loaded before the recording started |

- **Precompiled (ReadyToRun) code**, such as most of .NET's own, has only its
  start in the event of its first call, which WPR's profiles don't record. The
  rest comes from the assembly's file, which has to be on this PC, unchanged.
  `symbolize` names this code too, in the same form, when the symbol path has
  the assembly's `.ni.pdb`; Microsoft's symbol server has those of .NET.
- **An assembly** whose load isn't in the trace is found by the methods compiled
  of it, among the images the process loaded. When that doesn't tell, its
  functions are in the module `?`.
- **Up to .NET 9**, Windows can follow a stack through compiled C# code only
  while the runtime's events are recorded. In a trace without them, stacks end
  at such code, and the functions that called it are missing.
- The runtime's own helper code has no name. Live sessions don't record these
  events, so C# functions have no name there unless they are precompiled and the
  symbol path has their `.ni.pdb`.

### CPU samples in the CLI

`cpu session.sqlite` prints the threads by samples, the functions with the
most samples, exclusive (running) and inclusive (anywhere on the stack), and
each module's PDB: its name, GUID and age, or, once symbols were looked up, the
PDB used or why none was found. The UI thread, the one XAML ticked frames on,
is marked. `--thread <tid>` keeps one thread, and `--top <count>` sets the
length of each list (30). `--from-ms` and `--to-ms` keep the samples in a part
of the recording, such as one tick, in milliseconds from its start; either can
be left out. Three options print something else instead:

```powershell
& $cli cpu session.sqlite --functions --sort inclusive --count 50
& $cli cpu session.sqlite --thread <tid> --from-ms 1366.9 --to-ms 1958.6 --tree --depth 20 --min-percent 2
& $cli cpu session.sqlite --function MeasureOverride --module MyApp.dll
```

- `--functions` lists every sampled function with its exclusive and inclusive
  samples, `--count` at a time (100; 0 reads all) from `--offset`, by exclusive
  samples or with `--sort inclusive`.
- `--tree` prints the call tree from the threads' first functions down, as the
  App's CPU tab shows it: `--depth` levels of it (12, at most 1000), without
  the functions that have less than `--min-percent` of the samples (1).
- `--function` prints what called a function, out to the thread's start, and
  what it called, up to `--depth` levels each. The text is any part of the
  function's name, in any case, or `Module!Function`; a function with exactly
  that name wins. When it fits several functions, they are listed instead, most
  samples first: name one of them, or its module with `--module`. A recursive
  function's callers and callees are those of its outermost call.

A function counts once per sample in inclusive numbers, also when it calls
itself. `--group-unnamed` counts all of a module's functions without a name as
one, `Module!?`, or `?!?` for code outside any module; in the trees, those that
called each other are then one level. The totals stay the same.

`--json` always has the lists that `cpu` prints without these options, for the
same thread and range (`Sampling` and `Modules` describe the whole recording),
and `Functions`, `Tree` and `Function`, which are null when not asked for.
Their rows have the `Module` and the function (`Frame`) apart, while the lists'
`Frame` is `Module!Function`. `Named` is false for a function without a name:
`Frame` is then its offset in the module, or null with `--group-unnamed`.
`Function.Selected` is null when none or several functions match, which
`Function.Matches` lists. `Truncated` marks a call when `--depth` or
`--min-percent` left out some of what it called. First functions with too few
samples are left out without a mark; the difference between `Samples` and the
sum of the `Tree`'s shows their share. Each level of calls takes two levels of
JSON: a reader that allows 64, such as .NET's `JsonDocument` by default, needs
a higher limit to read more than about 30 levels of calls.

### CPU tab

The App's **CPU** tab (`Views\CpuView.xaml`) shows the session file's call
stacks, as WPA's CPU Usage (Sampled) does. While a session records, or a trace
is read, it shows the stacks saved so far; it counts the saved samples every 5
seconds, showing the first ones as they come and offering newer ones in the
notice, so the lists don't change while they're read. With a symbol path, it
names their functions meanwhile, module by module, the module with the most
samples first, and shows the names as they're found; there's no need to
disconnect. The names are kept in memory, since the recording writes the file
meanwhile, and the downloaded PDBs stay in the path's cache, so naming them in
the file when the session ends is quick. Functions without a name show as
`Module!0xRva`. It reads the stacks again when the recording or the trace's
reading ends, which names a trace's C# functions, and once the functions are
named in the file.
**Open session file...** shows a saved one, and **Refresh** reads it again,
say after the CLI's `symbolize` or for a recording's newer samples, whose
functions are then named.

- The left list has the sampled functions, hottest first. **Self** is the share
  of the samples running the function itself (exclusive), **Total** the share
  with it anywhere on the stack (inclusive). The search box filters it by
  function or module, and the order is by self or total. Addresses without a
  name (`Module!0xRva`) are dimmed.
- The right tree is the **call tree** of all the samples, from the threads'
  outermost frames down, or, for the function selected on the left, its
  **callers** (what called it, out to the thread's start) or **callees** (what
  it called), merged over all its calls. Selecting a function shows its
  callers. Each node has its total and self share and, once the recording or
  the trace's reading ends, the CPU milliseconds its samples stand for. The
  heaviest path, the children with at least half of the samples, opens with
  the tree; a node's children past 300 are summed into one row.
- The thread list keeps one thread's samples, busiest first. The UI thread,
  the one XAML ticked frames on, is listed as **UI thread**.
- The notice above the lists says why there are no stacks, that a recording
  has newer samples than those shown, or that the functions are addresses
  until a symbol path names them.

## CPU (Precise) and optional critical path analysis

The **CPU (Precise)** tab analyzes an existing ETL without opening WPA. Select a
recorded frame or scenario and click **Analyze**. The selected interval's UI
thread is the ending thread; no busiest-thread guess, arbitrary time range or
thread override is used. Scenarios reuse the Frames tab's existing regions of
interest, ending at the next completed tick on their UI thread. This measures
UI-thread completion, not presentation to the screen. **CPU (Sampled)**
remains the separate sampled-call-stack view.

The workspace separates **CPU scheduling** and **Critical path** into tabs,
with a selection inspector alongside them (below them in narrower windows).
Drag the pane separators, or focus them and use arrow keys, to adjust the
space. The four time cards show milliseconds and percentage of the selected
interval. The stack pane starts at 40% of the analysis width and grows when
the window is maximized; **Pane size** offers balanced/wider presets and a
reset. **Wrap** fits long function names to the pane without altering copied
stack frames. Dragging either separator preserves the chosen split as the
window resizes.
Clicking a time card filters scheduling to that state. Scheduling can
be searched by wait reason, readying process, PID/TID or function, and ordered
chronologically or longest-first. Critical-path search retains matching nodes
and their ancestors in the engine's original causal order; tree children load as
they are expanded. **Copy** copies the selected row's details and stacks.
Partial/unavailable evidence remains visible, with full diagnostics in
**Evidence and scope**. **Focus analysis** hides connection settings and
recording metadata; entering CPU (Precise) after import enables it automatically.
Turn it off to restore those controls. Target settings stay collapsed after
trace import, and empty snapshot history no longer occupies space above the
analysis.

Public builds use `Microsoft.Windows.EventTracing.Processing.All` and its CPU
scheduling data source, the data behind WPA's CPU Usage (Precise). The view
shows Running, Ready, Waiting and Unknown time, scheduling intervals, and
switch-in/readying stacks when recorded. Unknown gaps are not called waiting.
For off-CPU intervals, the switch-in stack belongs to the following dispatch,
not the beginning of the wait. These are not sampled executing stacks.

A function on these stacks is `module!Function`, or `module!0x<RVA>` while it
has no name. [C# functions](#c-functions) have the names they have in the
sampled stacks, without a symbol path. The native ones need a symbol path: only
those of the selected scheduling stacks are named, using the profiler's existing
cancellable symbol resolver, matched by recorded PDB identity or a verified
original image. The tracing SDK's uncancellable whole-trace symbol loader is
not used. A note says when the symbol path didn't name all of them, which
doesn't alter CPU times.

A verified original image has the time stamp and size that the trace recorded.
Windows records no time stamp for a DLL that was loaded before the recording
started, as nearly all are when an app is recorded that already runs. Its file
then has to have the same size and to have been written before the recording
started.

### What ended a wait

The readying process and thread are those that ended a wait, or made the thread
ready again. `ReadyingProcessName` is the process's name, when the trace has it.
When a timer or a device ended it, such as a `Thread.Sleep` or a read from a
disk, Windows records the process and thread that the processor happened to run
at the time, which often have nothing to do with it. Then `ReadyingByInterrupt`
is true and there's no `ReadyingProcessName`, and the App and the CLI's text say
"a timer or device".

### Persistence and the existing recording budget

| Data | SQLite persistence |
| --- | --- |
| Raw target events, object/frame/graphics indexes and session/ETL provenance | Existing session tables, retained within the configured budget |
| Sampled CPU observations | Existing `.sqlite.cpu` sidecar's `CpuSamples`, retained by the existing recording-budget policy |
| Sampled call stacks and symbols | Existing `.sqlite.cpu` sidecar's deduplicated `CallStacks`, `CodeAddresses`, `Modules`; resolved function names in `CodeAddresses.Function` |
| Frame/scenario choices for CPU (Precise) | Read from existing `Frames` and the `InterestingRows` view; no new catalog/result copy |
| CPU Precise scheduling intervals, switch-in/readying stacks and CPA dependency graph | **Not persisted**; computed on demand from the original ETL and held only in analysis memory |
| Original ETL, PDB files and symbol caches | External files, not embedded in SQLite |

Analyzing an interval does not append a scheduling timeline or CPA graph to
either database. This feature does not change the existing 500 MB default,
retention or checkpointing policy. Switching recordings clears the in-memory result; reopening
a saved session needs its original ETL for another analysis. CPU sample
trimming prunes unused stack nodes and code addresses. Kept SQLite frame
boundaries can still be used to analyze the full original ETL, independently
of which sampled CPU rows remain in the rolling database.

The original ETL must still exist and contain context-switch events,
ready-thread events and process/thread identity. Lost events, absent readiness
evidence and scheduling gaps are explicitly partial or unavailable. The
intersection of conflicting native scheduling observations is reported as
Unknown with a partial-result note, without discarding uncontested coverage.
The interval's raw QPC boundaries are converted using the original trace clock;
the SQLite recording's time zero is not assumed to be the ETL's time zero.
Incomplete intervals and imports still being written cannot be analyzed.
Live recordings do not retain an ETL and are not supported here.

The same analysis is available from the CLI:

```powershell
dotnet run --project .\WinUIProfiler.Cli -- latency trace.etl --pid 1234 --json
# Use an ID from the catalog returned above.
dotnet run --project .\WinUIProfiler.Cli -- latency trace.etl --pid 1234 --interval frame:12 --json
dotnet run --project .\WinUIProfiler.Cli -- latency imported.sqlite --interval scenario:35 --json
# A part of the recording on one thread, in milliseconds from the recording's start.
dotnet run --project .\WinUIProfiler.Cli -- latency imported.sqlite --thread 7204 --from-ms 8300 --to-ms 8750 --json
```

Without `--interval`, the command lists frames/scenarios and their ending UI
threads. WinUI reports no event for a click or a timer, so their handlers are in
no frame or scenario: `--thread`, `--from-ms` and `--to-ms`, only in the CLI,
analyze the time of such a handler. ETL input is imported through the existing
trace reader into a temporary session, including its `.sqlite.cpu` sidecar and
SQLite journals, that is removed when the command finishes; the catalog's
`SessionPath` is not a persistent recording. SQLite input reads its saved ETL
provenance and needs no `--pid`. `--markers` applies only to ETL imports.
`--symbol-path` uses the existing WPA-style explicit symbol-path rules, and is
only needed for the names of native functions.
Analysis times are milliseconds relative to the selected interval.
Exit codes are 0 for available/partial analysis, 2 for invalid options, 3 for
an error or unavailable CPU scheduling data, and 4 for cancellation.
The existing `latency` CLI command and result contracts are retained for
compatibility; only the user-facing tab names changed.

CPA uses an optional approved **private adapter**, not a public reimplementation.
Community builds neither reference nor restore that adapter. Their result
explicitly says CPA is unavailable while retaining CPU Precise. For an
internal build, supply the private project's path and its approved restore
configuration:

```powershell
dotnet build .\WinUIProfiler.Cli -p:ProfilerInternalBuild=true `
    "-p:ProfilerCriticalPathProject=C:\private\WinUIProfiler.CriticalPath.csproj" `
    "-p:ProfilerCoreProject=$PWD\WinUIProfiler.Core\WinUIProfiler.Core.csproj" `
    "-p:RestoreConfigFile=C:\private\NuGet.Config"
```

The App uses the same properties. The adapter assembly
`WinUIProfiler.CriticalPath` supplies `WinUIProfiler.CriticalPath.Backend`
implementing `ICriticalPathBackend`, including its worker/runtime payload.
Internal output and intermediate/lock files are isolated under `bin\internal`
and `obj\internal`, so they cannot contaminate a community build's payload or
checked-in package locks. Its engine needs a suitable complete trace, including
DPC/ISR data, and reports missing prerequisites rather than inventing a path.
The private adapter runs its native toolkit in a separate self-contained worker
process to avoid mixing public and internal native DLLs. The worker/runtime
payload is staged under `cpa-worker`; no separate .NET installation is required
to run it. CPA preserves the
engine's dependency hierarchy and cross-process evidence; inclusive parent
durations must not be added to their children's.

Focused and native scheduling checks:

```powershell
dotnet run --project .\WinUIProfiler.Tests -- --latency-tests
dotnet run --project .\WinUIProfiler.Tests -- --latency-trace-tests `
    ..\..\dxaml\test\resources\res\AppAnalysis\UIThreadUtilizationRuleFired.etl 5720
# A scheduling trace with image/PDB identities also supports the stalled-server cancellation regression.
dotnet run --project .\WinUIProfiler.Tests -- --latency-symbol-cancel-test trace.etl 1234
```

Build the App from a short checkout path. Its packaged legacy XAML compiler
can report WMC1006 for existing reference DLLs whose paths exceed 260 characters.

## Copilot plugin

This folder is also a plugin for GitHub Copilot CLI, `winui-profiler`. It
answers questions about session files from what the app's processors stored:
how the launch went, UI-thread ticks and slow ticks, where a slow tick's or
region's time went, regions of interest, the
UI elements and composition visuals the events mention, and the surfaces,
textures and GPU allocations those elements showed. Its MCP server,
`WinUIProfiler.Mcp`, reads session files with `SessionFile` and the views
above, where they are and without changing them, even while the app is still
recording one. It never returns the events' field values, except the
addresses, sizes and formats the GPU views take from them. It doesn't read
traces: read a trace into a session file first, with **Open trace** or the
CLI's `record` command (see "Recorded, from a trace file" above).

To install it from a clone, run from this directory:

```powershell
copilot plugin marketplace add $PWD.Path
copilot plugin install winui-profiler@microsoft-ui-xaml
```

`marketplace.json` makes this folder a plugin marketplace, `microsoft-ui-xaml`,
whose one plugin is this folder, so Copilot loads the plugin from the clone and
doesn't copy it. To use the plugin in one session without installing it, start
Copilot with `copilot --plugin-dir $PWD.Path` from this directory.

The first time Copilot starts the server, and again after its sources or the
.NET SDK change, `scripts\Start-McpServer.ps1` builds it into
`%LOCALAPPDATA%\WinUIProfiler\Mcp\<hash>`. Building needs the .NET SDK that
`global.json` names and usually takes well under a minute. When NuGet doesn't
have the packages yet, the first build also downloads them (about 36 MB). The
build logs are in the `logs` folder there, and each build deletes the builds
that no session has started for 30 days.

| Tool | Views | What they answer |
| --- | --- | --- |
| `sessions` | `list`, `summary` | Which session files there are; what one holds, and which tools have data in it |
| `launch` | `milestones`, `frames` | How the launch went, from `LaunchSummary`, `InterestingRows` and `Ticks`, and how soon the first frames drew |
| `frames` | `summary`, `slowest`, `regions`, `rows`, `tick`, `attribution` | Each UI thread's ticks, as the Frames tab shows them: the slowest, the regions of interest and their rows, what one tick did, and where a tick's or region's time went (CPU samples, runtime phases, runtime-reported waits; see [Where a slow tick's time went](#where-a-slow-ticks-time-went)) |
| `objects` | `types`, `list`, `history` | The UI elements and visuals, as the Objects tab shows them, and what happened to one |
| `gpu` | `ElementTextures`, `ElementSurfaces`, `TextureElements` | Which surfaces and textures each UI element showed, through its peer, composition node and visual, with the textures' allocations, and which elements share a texture (see GPU links above) |

One skill, `analyze-session`, tells Copilot how to use the tools. Copilot
reads it for questions about a WinUI app's performance, and
`/winui-profiler:analyze-session [session.sqlite | folder]` runs it to
summarize a session or list a folder's sessions. When no session file is
given, the tools use the newest one in `%LOCALAPPDATA%\WinUIProfiler\Sessions`.

Each tool's result also says how it got its answer. Copilot doesn't write SQL:
each view runs fixed statements, then sorts, groups, counts and pages their
rows in code. `queries` lists the statements the call ran, in the order they
first ran and each once, with the arguments' values written in, so each runs
as is with `sqlite3 -readonly` on a SQLite version that reads the session
file's views (see Shared queries above). Each has `rows`, the rows it read in
all its runs, and `runs`, when it ran more than once. The statements ran on
the session file the result describes, or, for `sessions` view `list`, once
on each file it lists that could be read; one that ran on another file would
also have `files`, the files it ran on. `computed` says what the call did
with the rows. The statements that check a file's version, views and columns,
and statements that fail, aren't listed; a call that fails returns only its
error. The skill ends every answer with a **How I got this** section that
shows each call with its `queries` and `computed`, copied as returned, so the
answer can be checked by running the statements.

The plugin answers only what a processor stores. It doesn't answer questions
about the events' field values, the process's GPU memory use, CPU samples,
call stacks, thread waits or the XAML and composition trees; tools for them
come with the processors that store them. `gpu` gives the allocations behind
the textures an element showed, but their elements share them, so they
aren't the element's own GPU memory. The plugin's `launch` milestones are its
own, from `LaunchSummary`, `InterestingRows` and `Ticks`, not the Launch tab's:
it doesn't give the marker configuration's milestones, such as an app's own
markers, or the launcher's.

The server's checks run with the other checks in WinUIProfiler.Tests (see
Build and run above). They write their session files with the app's
`SessionWriter`, so the processors build the tables the tools read, and also
check the plugin's manifests and skills. To list the server's tools:

```powershell
dotnet build .\WinUIProfiler.Mcp\WinUIProfiler.Mcp.csproj -c Release
& '.\WinUIProfiler.Mcp\bin\Release\net10.0\WinUIProfiler.Mcp.exe' --listtools
```

## Data collection

The app, `WinUIProfiler.Cli` and the MCP server send a few usage events to
Microsoft, to show the WinUI team how many people use the profiler and which
features they use. Events go to the WinUI tools telemetry endpoint with a
Microsoft Entra token, which Windows gives a signed-in Microsoft work account
without a prompt. Where Windows has no such account, nothing is sent. An event
that cannot be sent at once is kept in `%LOCALAPPDATA%\WinUITools\pending` and
sent by a later run; saved events are dropped after two days. No key
ships with the tools. The endpoint records no location. It records a keyed hash
of the sender's Entra object ID, so that one person's use counts once across
machines and tools. Set `WINUI_TOOLS_TELEMETRY_OPTOUT=1` to turn it off.

When it is on, the first run shows a notice (in the app, or on standard error
for the CLI), and the tools send these events, each with the tool's version and
a random install ID kept in `%LOCALAPPDATA%\WinUITools\install-id`:

| Event | When | Values |
| --- | --- | --- |
| `Profiler.SessionStarted` | A connection, a trace reading or an opened session file starts | Online or offline, and the target app |
| `Profiler.SessionEnded` | It ends | Completed, cancelled or failed, and its duration |
| `Profiler.ViewOpened` | The user first opens a tab | The tab |
| `Profiler.CliCommand` | A CLI command ends | The command, its outcome and duration |
| `Profiler.McpToolCall` | An MCP tool call ends | The tool, its outcome and duration |

The target app is named only when it is a Microsoft app; for any other app, the
event holds a short hash of its executable's name. The events never hold source
code, XAML, file paths, user or machine names, prompts, model output, event
contents, call stacks, exception messages, or MCP tool arguments or results.
`WINUI_TOOLS_CHANNEL` names how the tool was obtained, `unknown` by default.

## Limitations

CPU uses processor-time utilization, not Task Manager's frequency-adjusted
utility. Aligned hardware parity with Task Manager and native ARM64 execution
are separate qualification gates, not implied by a successful build or matching
collection APIs. NT process layouts are validated at the compatibility boundary;
unsupported layouts and missing GPU counters produce explicit diagnostics.
The TAP's bounded replay guard rejects duplicates without eviction; its Bloom
filter can conservatively reject a fresh request after very long sessions.
Such a rejection stops the connection visibly rather than silently reconnecting.
