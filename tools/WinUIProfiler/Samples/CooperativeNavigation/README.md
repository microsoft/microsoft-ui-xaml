# Cooperative WinUI navigation sample

This is a runnable, unpackaged WinUI app for `scenario run`, not an automation
driver for other apps. It uses the profiler's existing Windows App SDK package
pin and a self-contained .NET runtime. Build on Windows with .NET SDK 10.0.403
and the Windows SDK prerequisites in the profiler README. From `tools\WinUIProfiler`:

```powershell
dotnet build .\Samples\CooperativeNavigation\CooperativeNavigation.csproj -c Release -p:Platform=x64 -p:RuntimeIdentifiers=win-x64
dotnet build .\WinUIProfiler.Cli\WinUIProfiler.Cli.csproj -c Release
$sample = (Resolve-Path .\Samples\CooperativeNavigation\bin\x64\Release\net10.0-windows10.0.26100.0\win-x64\CooperativeNavigation.exe).Path
$cli = (Resolve-Path .\WinUIProfiler.Cli\bin\Release\net10.0\WinUIProfiler.Cli.exe).Path
$plan = (Resolve-Path .\Samples\CooperativeNavigation\plan.json).Path

# No TAP or ETW. The same real navigation and layout protocol.
& $cli scenario run --exe $sample --arguments '--items 100' --plan $plan --out .\navigation-baseline.ndjson --baseline

# Build-App.ps1 stages native TAP/injector payloads and the native sampler.
.\scripts\Build-App.ps1 -Configuration Release -Platform x64
$profiler = (Get-Content .\WinUIProfiler.App\obj\ProfilerAppOutput.x64.Release.txt -Raw).Trim()
& $cli scenario run --exe $sample --arguments '--items 100' --plan $plan --out .\navigation-profiled.ndjson `
  --profiled --trust-local-binaries --payload-directory (Join-Path $profiler 'ConnectionPayloads') `
  --markers .\Samples\CooperativeNavigation\markers.json
```

Run the profiled command from an elevated interactive shell (or an account
permitted to record ETW). Keep the whole sample output folder together. It is
also possible to launch the EXE normally without protocol arguments; it stays
open with ordinary navigation buttons until closed. `--items` accepts 1–10,000
and defaults to 100. A missing, nonnumeric or out-of-range value exits with code
2 before the protocol handshake, even when the runner's pipe switch follows
`--items`. No keyboard/mouse injection is used.

After building the sample, its actual-process argument regressions can be run
from the same directory:

```powershell
dotnet run --project .\WinUIProfiler.Tests\WinUIProfiler.Tests.csproj -c Release -- --scenario-sample-tests $sample
```

## What runs

Each repetition resets a real `Frame` to a new `HomePage` and clears its
navigation stacks. `out/detail` calls `Frame.Navigate` to a new `DetailPage`
containing a `ListView` with the configured items. `back/home` calls
`Frame.GoBack` and clears the forward stack. The app verifies the actual page
types, stack counts and ListView item count. Pages use default disabled
navigation caching and suppress navigation transitions.
Reset does not clear process-wide WinUI caches or turn each repetition into a
cold launch.

The app acknowledges each action **after the new page's `Loaded` event and
`UpdateLayout`**, with nonempty dimensions. Its QPC work interval starts on the
UI thread before navigation and ends after the layout/state checks. This is
layout completion, **not a rendered/presented-frame or animation-completion
claim**. A page/state/layout failure sends an explicit failed reply. The runner
owns repeats, deadlines, cancellation, snapshots and process cleanup.

The checked-in plan runs 5 repetitions of 50 out/back pairs: **250 roundtrips,
500 actions**, with snapshots/metrics at offsets 0 and 100 in each repetition.
For a quick smoke, copy the plan and reduce repetitions/iterations and adjust
snapshot positions to stay within the completed-action count per repetition.
Do not compare runs with changed item counts/plans as if only the app build
changed. Snapshot capture itself affects the target; baseline takes only
process metrics at the same offsets.

## Recorded events

The real `Frame` calls generate WinUI navigation events for the existing
`InterestingRows`/region queries. `markers.json` additionally enables this
app's self-describing EventSource:

- Provider: `WinUIProfiler-CooperativeSample`
- GUID: `2c7156ab-f447-5ea7-9560-52beca9a7165`
- `ActionStart/Start` (Start opcode 1), `ActionStop/Stop` (Stop opcode 2)
  are the names recorded by the profiler (`ActionStart`/`ActionStop` methods,
  EventSource declaration IDs 1/2). Self-describing ETW assigns transport
  event IDs separately: match provider/name/opcode, not raw event ID 1/2.
- Both carry `CorrelationId` (`<runId:D>:<requestId>`), `Stage` (`out` or `back`),
  `RunId` (GUID D format), and `RequestId` (Int64). Stop also carries `Outcome`
  (`completed` or `failed`).

These are real application events surrounding navigation/layout, not injected
input events. Use the same `CorrelationId` field to pair start/stop for an
interaction query; use `Stage` to group out/back independently. The provider
configuration is separate from the scenario plan. `--markers` uses the same
loader/default fallback rules as `live`.

The runner's durable NDJSON is the producer ledger for scenario comparisons:
use the actual `--out` files from repeated captures, not hand-entered timing
JSON. See [the profiler ledger contract](..\..\README.md#repeatable-cooperative-workloads).
The image SHA256 identifies the build being measured; a before/after image
change is intentional. Missing runtime identity and mismatched machine/OS,
arguments, plan, capture mode or checkpoint policy must not silently become
performance claims.
