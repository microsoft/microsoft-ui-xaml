<!-- Copyright (c) Microsoft Corporation. Licensed under the MIT License. See LICENSE in the project root. -->

# Quick start

```cmd
init amd64chk
Build.cmd /cmake            :: MSVC, into BuildOutput\cmake using Ninja
Build.cmd /clang            :: Clang, into BuildOutput\cmake-clang using Ninja
```

Or in one step: `Build.cmd /i amd64chk /clang`. `init` also takes `arm64chk`,
`amd64fre`, `arm64fre`, and `/nopgo`.  `/i` works only if you’ve already init’d
once.

# Dependencies

Follow the [repository setup](../../GettingStarted.md), including importing
[.vsconfig](../../.vsconfig). Additional CMake requirements:

| Tool | Minimum / requirement |
| ---- | --------------------- |
| Visual Studio | 2022+ |
| CMake | 3.31.6+ (4.2+ for the `FASTBuild`) |
| Clang (if preferred) | 19.1.5 |
| Ninja (if preferred) | 1.13.2 |
| FASTBuild (if preferred) | 1.20 |

Install these Visual Studio components:

* _C++ CMake tools for Windows_ (includes Ninja)
* _C++ Clang Compiler for Windows_
* _MSBuild support for LLVM (clang-cl) toolset_

# Build Matrix

Upstream reported testing on 20 builds across

* Toolchains
  1. MSVC (`cl`, `link`, etc.)
  2. LLVM (`clang-cl`, `lld`, etc.)
* Build systems/CMake generators
  1. Ninja
  2. Ninja Multi-Config
  3. NMake
  4. Visual Studio 2022
  5. Visual Studio 2026
  6. FASTBuild
* Configurations
  1. `chk`
  2. `fre`
* Architectures
  1. x64
  2. ARM64

# Use

## Single Configuration

CMake, a meta-build system, generates scripts for a chosen build system (`-G`).
In an init’d shell, generate and build using `ninja` with

```cmd
cmake -B BuildOutput\cmake-nj -G Ninja
cmake --build BuildOutput\cmake-nj
```

Don’t like Ninja?  Try some other build system like FASTBuild:

```cmd
cmake -B BuildOutput\cmake-fb -G FASTBuild
cmake --build BuildOutput\cmake-fb --target Product
```

* Init picks the flavor
* Override PGO with `-DWINUI_ENABLE_PGO=ON|OFF`
* Check available generators with `cmake --help`

## Multi-Config

With multi-config generators init’d flavor is the default but `--config` can
override e.g. `Ninja Multi-Config`, VS, etc.

``` cmd
cmake -B BuildOutput\cmake -G "Ninja Multi-Config"
cmake --build BuildOutput\cmake --config fre --target Product
```

# Clang

Switch to Clang with `-DCMAKE_TOOLCHAIN_FILE=build\cmake\Clang.cmake`.
For Visual Studio generators, also pass `-T ClangCL`.

## Differences from MSBuild

* PGO is turned off
  - Pipelines only collect MSVC PGO data
  - `lld` rejects `/USEPROFILE`; explicitly enable with `-DWINUI_ENABLE_PGO=ON`
  - `Build.cmd /clang` always turns it off.
* TestInProduction (TiP) pinned to stub 0.1.5 in `packages.config` (no-op
  tests, no telemetry)
  + Newer TiPs (like 2.0.2) rife with cl-isms Clang rejects
* Visual Studio-generated Clang Core/Phone targets retain the legacy MSBuild
  Clang exceptions for `-Wreorder-ctor`, `-Wmissing-braces`,
  `-Woverloaded-virtual`, `-Wunused-function`, and `-Wunused-local-typedef`
  (including WPP-generated code), plus `-Wunknown-pragmas` for MC-generated
  MSVC `#pragma prefast` annotations. `/WX` stays enabled; MSVC and other
  generators are unchanged.
* The VS ClangCL task drops numeric warning controls, so the existing `/wd4100`
  exception is also passed explicitly as Clang `-Wno-unused-parameter`.
* ARM64 `fre` with Clang omits `-mspeculative-load-hardening` (it breaks SEH unwind
  sizing at link time). MSVC keeps `/Qspectre`.

# Interesting Targets

| Target | Builds |
| ------ | ------ |
| `Product` | Product, manifests, layout, NuGet package + installs to `//packages` |
| `Mux` | MUX DLL |
| `Muxc` | MUXC DLL |
| `NativeProduct` | MUX, Phone, MUXC, Tabular |
| `ProductXaml` | Merged controls and Tabular XAML |
| `ProductLayout` | Only the layout artifacts |
| `NativeHeaders` | Generated native inputs |
| `ManagedTools` | XamlCompiler, SplitGenericXaml, C#/WinRT projection |
| `ProductXbf` | XBF files (GenXbf) |
| `ProductResources` | PRI files, resource-only DLLs |
| `ProductMetadata` | Public/private WinMDs, class registrations |

# Notes

* The product-info header currently uses the checked-in developer stub, whose
  Windows App SDK version defaults to 0.0.
* Charts is omitted from metadata, class registration, and packaging because the
  pinned public WinUIDetails package does not contain its artifacts.
* The CMake port omits nine source files added or referenced by newer
  `mux-lift` CMake work but absent from mux-open. Seven PCH translation units
  were never tracked in mux-open history; `WucVisualTreeProfiler.cpp` was removed
  by commit `04a5ab53b15a26092c24b316c62572417ca135a1` when runtime profiler
  enablement replaced compile-time gates, and `MetadataResetter.cpp` was removed
  by commit `d0cf13fc063b1e2baec999dc69f40beb977e173a` when WinUI shutdown began
  preserving metadata instead of clearing it.
* CMake owns its build tree and does not consume MSBuild outputs; only the XamlCompiler
  task runs through MSBuild due to [a known issue][xc-bug].
* No `/external:W4`: warnings in `SYSTEM` includes are not reported, which keeps
  logs and `/WX` on product code.
* `init` selects VS instance (and its tools), independently of CMake
  - Use a separate build tree when changing the toolchain.
* MSBuild and the GenXbf DLL it loads use the build host's architecture
  - Cross-builds build GenXbf separately for the host
  - Layouts and NuGet packages retain both host and target GenXbf variants
* Cross-builds host GenXbf is a separate CMake `ExternalProject`
  - Need host GenXbf for `.xaml` -> `.xbf`
  - Uses host compiler/library paths and parent's restored package metadata
  - Avoids `init` rerun

# Known Issues

* CMake 4.3.1-msvc1 with Ninja Multi-Config can select the first configuration's
  native-header dependencies when building another configuration.
  Use a single `CMAKE_CONFIGURATION_TYPES` value to avoid this issue.
* FASTBuild + Clang doesn’t work due to upstream issues
  - Use Ninja until FASTBuild fixes it
  - FASTBuild 1.20 with Clang 20+ fails PCH preprocessing under `/WX`
    + Issue: `fbuild` retains compile-only `-c` when adding `/E`
  - FASTBuild with Clang 19 hits a CMake PCH-generation bug
    + CMake 4.5.1 (and earlier) emits `/Fo%2` instead of `/Fo%3`
      i.e. companion object overwrites the PCH.
    + [Upstream fix][cmake-fastbuild-pch] should fix upcoming CMake


[xc-bug]: https://github.com/microsoft/microsoft-ui-xaml#10027
[cmake-fastbuild-pch]: https://github.com/Kitware/CMake/blob/4207edd6abcaa33719037ec1095d7767f4c684b4/Source/cmFastbuildNormalTargetGenerator.cxx#L590-L605
