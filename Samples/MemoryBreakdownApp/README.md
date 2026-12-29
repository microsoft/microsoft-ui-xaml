# MemoryBreakdownApp

An unpackaged, self-contained x64 C++ app for measuring the memory of a WinUI process. It shows one
scene per process and signals when the scene has settled. `main.cpp` lists every option.

1. Build WinUI and its local `Microsoft.WindowsAppSDK.WinUI` package into `PackageStore`. To include
   allocation tags and memory-map events, set the MSBuild property `AllocationTagTracking=true` for
   that build. It is off by default.
2. Run `build.cmd`. To use a locally built compositor, run
   `build.cmd <version> <folder with the InteractiveExperiences package>`.
   The WinUI package version never changes, so delete `packages\Microsoft.WindowsAppSDK.WinUI.3.0.0-dev`
   after each WinUI rebuild.
3. For the rich scene, create the test images: `MemoryBreakdownApp.exe --make-images <dir>`.
4. Run a scene with `run-scene.ps1`, for example:
   `.\run-scene.ps1 -Scene rich -Exe <exe> -OutDir <dir> -Label local -SceneArgs '--assets','<dir>'`

`check-local-binaries.ps1` reports the path, version and hash of the WinUI and compositor DLLs that a
running process loaded, and fails if any did not come from the local builds.
