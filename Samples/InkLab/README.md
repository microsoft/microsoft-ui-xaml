# InkLab

InkLab is a manual and automated test app for `InkCanvas`, `InkPresenter` and `InkToolbar` (`controls\dev\InkCanvas`,
`controls\dev\InkToolbar`). It comes in two languages with the same scenarios, the same button labels and the same
self-test:

| App | Project | Solution |
|-----|---------|----------|
| C# | `InkLab\InkLab.csproj` (PackageReference) | `InkLab.sln` |
| C++/WinRT | `InkLabCpp\InkLabCpp.vcxproj` (packages.config) | `InkLabCpp.sln` |

It replaces the earlier `InkBugBash`, `InkParityLab` and `InkA11yLab` samples.

## Build against a local WinUI build

Build and pack the product first. See [docs\ad-hoc-testing-of-local-build-with-fast-inner-loop.md](../../docs/ad-hoc-testing-of-local-build-with-fast-inner-loop.md).

```powershell
.\initrun.ps1 .\build.cmd /q product          # produces BuildOutput\bin\<flavor>\Product and PackageStore\Microsoft.WindowsAppSDK.WinUI.3.0.0-dev.nupkg
```

Then, from the repo root:

```powershell
.\initrun.ps1 msb /restore /p:Platform=x64 /p:Configuration=Debug /v:m "Samples\InkLab\InkLab.sln"
.\initrun.ps1 msb /restore /p:Platform=x64 /p:Configuration=Debug /v:m "Samples\InkLab\InkLabCpp.sln"
```

The executables are written to `BuildOutput\obj\<flavor>\Samples\InkLab\InkLab\InkLab.exe` and
`BuildOutput\obj\<flavor>\Samples\InkLab\InkLabCpp\InkLabCpp.exe` (`<flavor>` is `amd64chk` for Debug x64).

### Which WinUI the app uses

There are two separate inputs: the package the app compiles against, and the binaries it runs on.

- **Compile time: the WinUI package `3.0.0-dev`.**
  - **C#** restores the package from `PackageStore` into `packages\microsoft.windowsappsdk.winui\3.0.0-dev`.
  - **C++** uses `packages\Microsoft.WindowsAppSDK.WinUI.3.0.0-dev` (packages.config).
  - **After re-packing** (`.\initrun.ps1 .\pack.component.cmd`), make the C++ app see the new package:
    1. Extract `PackageStore\Microsoft.WindowsAppSDK.WinUI.3.0.0-dev.nupkg` into that folder.
    2. Delete `BuildOutput\obj\<flavor>\Samples\InkLab\InkLabCpp\generated` so the C++/WinRT projection is regenerated.

    Do not use `nuget install`, which can pick up an older cached 3.0.0-dev.
- **Run time: the product binaries.**
  - **Default:** after every build, `Directory.Build.targets` (`StageLocalWinUIProduct`) copies
    `Microsoft.UI.Xaml*.dll/.winmd/.pri` from `BuildOutput\bin\<flavor>\Product` next to the exe. It falls back
    to `amd64fre` when only the fre product was built.
  - **Another product build:** stage it with `/p:InkLabProductDir=<dir>\` (and optionally `/p:InkLabSymbolsDir=<dir>\`).
  - **Package binaries only:** use `/p:InkLabStageProduct=false`.
  - **Mismatches:** the staged binaries and the package winmd must come from builds with the same API. A mismatch
    shows up as an `InvalidCastException` or `E_NOINTERFACE` at startup. When switching, delete the stale
    `Microsoft.UI.Xaml*` files from the output folder.
- **Building against a different package without touching `packages\`** (for example, a saved nupkg from another
  branch):

  ```powershell
  # C++: a package folder that contains Microsoft.WindowsAppSDK.WinUI.3.0.0-dev (extracted nupkg) plus the
  #      other packages (junctions to the repo's packages\ folders are fine).
  .\initrun.ps1 msb /restore /p:Platform=x64 /p:Configuration=Debug /v:m "Samples\InkLab\InkLabCpp.sln" /p:NugetPackageDirectory=D:\pkgs /p:InkLabStageProduct=false
  # C#: restore only WinUI from a folder that holds the nupkg; everything else comes from the repo's packages\.
  .\initrun.ps1 msb /restore /p:Platform=x64 /p:Configuration=Debug /v:m "Samples\InkLab\InkLab.sln" /p:RestorePackagesPath=D:\gp /p:RestoreSources=D:\nupkg /p:RestoreFallbackFolders=%CD%\packages /p:RestoreForce=true /p:InkLabStageProduct=false
  ```

- **Reg-free activation:** `Directory.Build.targets` also works around an empty `runtimes-framework\package.appxfragment`
  in the local package (`AddWinUIRegFreeFragment`).
  - **Symptom without it:** the reg-free manifest has no `Microsoft.UI.Xaml*.dll` classes, and startup fails with
    `0xC000027B` (`CLASS_E_CLASSNOTAVAILABLE` for `XamlControlsXamlMetaDataProvider`).
  - **What it does:** generates the fragment from the package's `LiftedWinRTClassRegistrations.xml`.

### API gating

The apps compile against main's ink API and also against the newer UWP-parity APIs that land in separate PRs.
`Directory.Build.props` reads `controls\dev\InkCanvas\InkCanvas.idl` and `controls\dev\InkToolbar\InkToolbar.idl`
at build time and defines:

| Define | Detected by | APIs |
|--------|-------------|------|
| `INK_CONTAINER_PARITY` | `InkStrokeContainer()` in InkCanvas.idl | `InkStrokeContainer` default ctor, settable `InkPresenter.StrokeContainer`, `SaveAsync`/`LoadAsync` with progress, `Get/UpdateRecognitionResults`, `InkInputConfiguration.IsPenHapticFeedbackEnabled` |
| `INK_STENCIL_PARITY` | `IInkPresenterStencil` in InkCanvas.idl and `IsRulerButtonCheckedChanged` in InkToolbar.idl | `IInkPresenterStencil`, `InkPresenterRuler`/`InkPresenterProtractor(InkPresenter)`, `InkToolbarRulerButton.Ruler`, `InkToolbarStencilButton.Ruler/Protractor` typed, `InkToolbar.IsRulerButtonCheckedChanged`, public `InkToolbarIsStencilButtonCheckedChangedEventArgs()` |

The build prints `InkLab: INK_CONTAINER_PARITY=... INK_STENCIL_PARITY=...`. To override detection, for example when
the package was built from a different branch than the working tree, use:

- `/p:InkLabParity=on|off` to set both defines;
- `/p:InkContainerParity=true|false` and `/p:InkStencilParity=true|false` to set each one.

Scenarios and self-test checks that need a missing API say `not available in this build` (SKIP).

## Lifted vs system compositor

The composition engine is process-wide, so it is chosen at startup:

- `--compositor=lifted|system` on the command line, or
- the `INKLAB_COMPOSITOR=lifted|system` environment variable (the command line wins). The default is lifted.

The window title shows the language and the engine actually in use, e.g. `InkLab (C#) [system]`. The header shows
what was requested and the `TrySetProcessEngine` result. **Relaunch with System / Relaunch with Lifted** starts a
new instance on the other engine and closes this one.

- **How the opt-in works:** both apps call `CompositionEngine.TrySetProcessEngine(System)` through the ABI: C++
  in `pch.h`, C# in `InkLab\CompositionEngineInterop.cs`. The public IXP projection has no `CompositionEngine`
  type. Both `app.manifest` files register the class from `dcompi.dll`.
- **Unlocking it:** `TrySetProcessEngine(System)` returns `False` until the process is allowed to use the system
  engine.
  - **With a token:** CI unlocks the Limited Access Feature `com.microsoft.windows.composition.engine` with
    `COMPOSITION_ENGINE_LAF_TOKEN`. See `dxaml\test\infra\Win32Hosting\winmd\SystemCompositionEngineTestSupport.cs`.
  - **Without a token, on an internal OS build:** add a per-executable override from an elevated prompt:

    ```bat
    for %e in (InkLab InkLabCpp) do reg add HKLM\Software\Microsoft\WinUI\RenderingEngine\Switcher\ProcessOverrides /v %e.exe /t REG_DWORD /d 1 /f
    rem remove when done:
    for %e in (InkLab InkLabCpp) do reg delete HKLM\Software\Microsoft\WinUI\RenderingEngine\Switcher\ProcessOverrides /v %e.exe /f
    ```

  - **If a different exe name already has an override:** copy `InkLab.exe` + `InkLab.pri` to that name in the
    same folder; the `.pri` must match the exe name.
  - **Otherwise** the header says `TrySetProcessEngine => False` and the app runs lifted. Self-test S01 reports
    SKIP in that case.

## Scenarios (tabs)

| Tab | Covers |
|-----|--------|
| 1. DPI | Stroke points are in DIPs at any scale. After each stroke the log compares the last point with the pointer-up position (`OK` / `MISMATCH`). Check 100–200% and after moving between monitors. |
| 2. Custom drying | `ActivateCustomDrying`, `InkSynchronizer.BeginDry/EndDry`, app-rendered `Polyline`s, optional 100 ms EndDry delay (wet ink must not blink), eraser through `UnprocessedInput` (`Mode=None`). |
| 3. Save / Load | ISF and GIF save/load (memory and file pickers), "save every 250 ms" while inking, Load replaces strokes. Saves also go to `%TEMP%\InkLab\<exe>-<engine>.isf/.gif`. |
| 4. Lifetime | Create/move/re-parent, Unload + reload, Collapse/show, move to a 2nd window, new window with ink, remove, 50x add/remove stress, use an `InkPresenter` after its canvas died. |
| 5. Toolbar | `InitialControls`, `ButtonFlyoutPlacement`, `Orientation`, eraser `IsClearAllVisible`/`EraseAllClicked`, custom pen/tool/toggle, ruler toggle, ruler/protractor via the stencil button and the API, `IsRulerButtonChecked`, `ActiveTool`, `TargetInkCanvas`/`TargetInkPresenter` switching, dump of the toolbar. |
| 6. Input | `InputDeviceTypes` (pen/mouse/touch), `IsInputEnabled`, `InputProcessingConfiguration.Mode` None/Inking/Erasing and `RightDragAction`, barrel button / eraser tip (`InputConfiguration`), `HighContrastAdjustment`, `StrokeInput` / `UnprocessedInput` logging, `CoreWetStrokeUpdateSource`, `SetPredefinedConfiguration`. |
| 7. Attributes | Pen / pencil / highlighter, color, size, `FitToCurve`, `IgnorePressure`, `IgnoreTilt`, `PenTip`, `UpdateDefaultDrawingAttributes` / `CopyDefaultDrawingAttributes`, `StrokesCollected` / `StrokesErased`. |
| 8. Selection | Lasso (`SelectWithPolyLine` from `UnprocessedInput` with right-drag), select all, `SelectWithLine`, `MoveSelected`, `DeleteSelected`, clipboard copy/paste, `GetStrokeById`, 500-stroke stress, scroll/zoom (`ScrollViewer`). |
| 9. Two surfaces | Two canvases with one toolbar overlaid on surface B; retarget between them; one-way custom drying on B. |
| 10. Accessibility | UIA report of InkCanvas / InkToolbar peers, names and control types; the toolbar children without a name. |
| 11. API parity | P1–P14 (below); gated, `not available in this build` when off. |

### API parity (tab 11)

| # | API | Expected |
|---|-----|----------|
| P1 | `InkStrokeContainer.SaveAsync` returns `IAsyncOperationWithProgress<UInt32,UInt32>` | byte count equals stream size |
| P2 | `InkStrokeContainer.LoadAsync` returns `IAsyncActionWithProgress<UInt64>` | strokes round-trip |
| P3 | `new InkStrokeContainer()` (stand-alone) | add, bounding rect and save without a presenter |
| P4 | `GetRecognitionResults` / `UpdateRecognitionResults` | callable on the container |
| P5 | settable `InkPresenter.StrokeContainer` | the getter returns the assigned object |
| P6 | `StrokeContainer` shared between two presenters | a stroke added on A shows on B |
| P7 | `InkInputConfiguration.IsPenHapticFeedbackEnabled` | defaults to true and round-trips (manual: feel the pen) |
| P8 | `new InkPresenterRuler(presenter)` and `IInkPresenterStencil` | properties round-trip and the ruler is shown |
| P9 | `new InkPresenterProtractor(presenter)` | properties round-trip and the protractor is shown |
| P10 | `InkToolbarStencilButton.Ruler` / `.Protractor` | typed, live while the button is checked |
| P11 | `InkToolbar.IsRulerButtonCheckedChanged` and `InkToolbarRulerButton.Ruler` | the event fires on check and uncheck |
| P12 | public `InkToolbarIsStencilButtonCheckedChangedEventArgs()` ctor | constructible |
| P13 | toolbar retarget, with a stencil shown by the app on the new target | the button state follows the target |
| P14 | high-contrast palette refresh | manual: toggle high contrast and press P14 |

## Self-test (`--selftest`)

`InkLab.exe --selftest [--compositor=lifted|system] [--selftest-log=<path>]` opens the window, runs every check on
its own canvases and writes one `PASS|FAIL|SKIP|INFO <id>: <details>` line per check. The default log is
`%TEMP%\InkLab\<exe>-<engine>-selftest.log`. The run ends with `SUMMARY pass=N fail=N skip=N`, and the app exits with
the number of FAILs. The **Run self-test** button runs the same checks interactively.

| ID | Check |
|----|-------|
| S01 | Requested compositor is in use (SKIP when the system engine is refused) |
| S02 | `InputDeviceTypes` round-trip |
| S03 | `IsInputEnabled` round-trip |
| S04 | `InputProcessingConfiguration.Mode` and `RightDragAction` |
| S05 | `InputConfiguration` barrel button / eraser tip |
| S06 | `HighContrastAdjustment` |
| S07 | Pen / pencil / highlighter attributes; `CopyDefaultDrawingAttributes` returns a copy |
| S08 | `SetPredefinedConfiguration` |
| S09 | Stroke container: `AddStrokes`, `GetStrokeById`, `BoundingRect` |
| S10 | Selection: select all, `MoveSelected`, `SelectWithLine`, `DeleteSelected` |
| S11 | Clipboard copy / paste |
| S12 | ISF and GIF save/load (load replaces) |
| S13 | `StrokesCollected/Erased`, `StrokeInput`, `UnprocessedInput` events and back-pointers |
| S14 | `CoreWetStrokeUpdateSource` |
| S15 | `ActivateCustomDrying` / `BeginDry` / `EndDry` |
| S16 | Toolbar `InitialControls` (All, None, PensOnly, AllExceptPens) |
| S17 | `ButtonFlyoutPlacement` and `Orientation` |
| S18 | `ActiveTool` and `ActiveToolChanged` |
| S19 | Pen button palette / width → target drawing attributes |
| S20 | Eraser `IsClearAllVisible` |
| S21 | Custom pen (`CreateInkDrawingAttributesCore`), custom tool → `Mode=None` |
| S22 | `TargetInkCanvas` / `TargetInkPresenter` switching |
| S23 | Stencil button: ruler, protractor, `SelectedStencil`, `IsStencilButtonCheckedChanged` |
| S24 | Ruler toggle and `IsRulerButtonChecked` |
| S25 | Toolbar without a target |
| S26 | Unload / reload keeps strokes |
| S27 | 30× create/remove stress |
| S28 | Orphaned presenter after its canvas is gone |
| S29 | Multiple windows, move a canvas to another window's `XamlRoot` |
| S30 | 500-stroke stress |
| S31 | Accessibility peers and names |
| S32 | DPI: `RasterizationScale` and DIP bounds |
| P1–P14 | The parity checks above (SKIP when gated off; P14 is INFO/manual) |

## Scripts

- **`Run-Smoke.ps1 -Exe <exe> [-SelfTest] [-Compositor lifted|system] [-Title <text>] [-Draw 0|1] [-TimeoutSec N] [-Log <path>]`**
  - With `-SelfTest` it runs `--selftest`, prints the log and exits with the FAIL count.
  - Without it, the script drives every tab through UI Automation and draws mouse strokes when `-Draw 1`. It
    prints the in-app log, then checks that the app is still alive and that the title contains `-Title`.
  - Drawing needs an unlocked, interactive desktop.

  ```powershell
  .\Samples\InkLab\Run-Smoke.ps1 -Exe BuildOutput\obj\amd64chk\Samples\InkLab\InkLab\InkLab.exe -SelfTest -Compositor lifted
  .\Samples\InkLab\Run-Smoke.ps1 -Exe BuildOutput\obj\amd64chk\Samples\InkLab\InkLabCpp\InkLabCpp.exe -Title 'InkLab (C++)' -Draw 1
  ```

- **`Capture-Pen.ps1 -Exe <exe> -OutDir <dir> [-Strokes 4] [-Compositor lifted|system] [-Page '2. Custom drying'] [-Anchor 'Clear app ink']`**
  - Injects synthetic pen strokes (`InjectSyntheticPointerInput`) and captures the canvas region below `-Anchor`
    as fast as possible.
  - Writes `fNNNN.png`, `frames.csv` and `events.csv`.
- **`make_gif.py <capdir> <label> <out.gif> [slow]`** (`pip install numpy pillow`)
  - Builds an annotated, slowed-down GIF from a capture.
  - Prints, per stroke, the frames after pen-up that showed neither wet nor dry ink: the wet-to-dry handoff gap.
    These frames are outlined in red.

  ```powershell
  .\Samples\InkLab\Capture-Pen.ps1 -Exe ...\InkLab.exe -OutDir .\cap-system -Compositor system
  python .\Samples\InkLab\make_gif.py .\cap-system "InkLab system compositor" .\system.gif
  ```
