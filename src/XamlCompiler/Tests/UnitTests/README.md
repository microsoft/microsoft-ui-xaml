# XAML Compiler Unit Tests

`src\XamlCompiler\runtests.cmd` runs the XamlCompiler unit tests produced by the
current WinUI build environment.

## Quick start

Use the same command prompt for all four steps:

```cmd
init.cmd <flavor>
msbuild src\XamlCompiler\XamlCompiler.sln /restore
msbuild src\XamlCompiler\XamlCompilerTests.sln /restore
src\XamlCompiler\runtests.cmd
```

`XamlCompiler.sln` builds the compiler and product dependencies.
`XamlCompilerTests.sln` builds the regression projects, unit-test support
projects, and runnable test payload.

`runtests.cmd` assumes that `init.cmd` initialized the prompt and that the
solution build completed for that flavor. It does not initialize tools, build
projects, modify project files, or copy test binaries.

## Usage

```cmd
src\XamlCompiler\runtests.cmd [vstest arguments]
```

All arguments are forwarded unchanged to `vstest.console.exe`.

Examples:

```cmd
src\XamlCompiler\runtests.cmd
src\XamlCompiler\runtests.cmd /Tests:TestProxies
src\XamlCompiler\runtests.cmd /TestCaseFilter:"FullyQualifiedName~Basic01"
src\XamlCompiler\runtests.cmd "/Logger:trx;LogFileName=XamlCompilerTests.trx"
```

The flavor is always taken from the initialized environment:

```text
%_BuildArch%%_BuildType%
```

There are no script arguments for selecting a configuration, platform, flavor,
runtime identifier, or Visual Studio version.

## Test payload

The script runs `UnitTests.dll` directly from:

```text
%BuildOutputRoot%\%_BuildArch%%_BuildType%\src\XamlCompiler\Tests\UnitTests\XamlCompilerUnitTests
```

The project build places the test assembly, compiler assemblies, managed test
inputs, reference closures, codegen targets, and test masters in that directory.
Running from the build output avoids a second staging directory and stale copied
files.

The build also restores the architecture-matching `Microsoft.NETCore.App.Runtime`
pack at `Net8TargetingPackVersion` and stages a private runtime under `TestDotNet`.
It contains `host\fxr\<version>` and `shared\Microsoft.NETCore.App\<version>`,
with the selected version recorded in `TestDotNet\runtime.version`. ARM64EC uses
the x64 runtime. The runtime root is recreated on staging so another version
cannot affect framework roll-forward.

Regression application launches use this payload's runtime through child-only
`DOTNET_ROOT`, overriding inherited build/architecture runtime roots. Missing
runtime inputs fail staging or launch preflight; a machine-wide .NET 8 installation
is not required. The build SDK and parent test runner environment are unchanged.

The build creates `XamlCompilerUnitTests.payload.complete` only after all required
payload inputs have been validated and copied successfully. Before starting
VSTest, the script checks that marker and `UnitTests.dll`. If either is missing,
complete the compiler/test-solution sequence above and retry.

## VSTest discovery

The script resolves `vstest.console.exe` without assuming a Visual Studio
version or edition. It checks, in order:

1. `VSTEST_CONSOLE`, when explicitly set.
2. The initialized `PATH`.
3. `DevEnvDir` and `VSINSTALLDIR` from the Visual Studio developer environment.
4. A version-independent `vswhere` lookup.

If VSTest still cannot be found, rerun `init.cmd <flavor>` and ensure the Visual
Studio Test Platform is installed.

## Test settings

The script uses `test.runsettings` from this directory. Its
`DeploymentEnabled=false` setting is required because the build output already
contains the complete dependency set next to `UnitTests.dll`; MSTest deployment
would otherwise run from a partial copied payload.

The script returns VSTest's exit code unchanged.

## Primitive and array metadata regressions

`Schema_CppWinRTArray*` and `Schema_ArrayTypeNamesPreserveOtherLanguages` cover
scalar and array type projection. `Schema_CppCXPrimitiveTypeNames` verifies that
the C++/CX scalar and array projections remain unchanged.
`Codegen_MetadataTestbedCppWinRT*` compares the generated metadata for both
ordinary and incremental C++/WinRT code generation. Scalars and array elements
use the same primitive mapping, including `winrt::guid` and `char16_t`, rather
than the unsupported `GUID` and `wchar_t` types for C++/WinRT boxing.

`Codegen_EventHandlingCppWinRT` covers XAML-attached delegates with `UInt32`,
`Guid`, and `Char` pass, fill, and receive arrays, plus a scalar out string.
The native fixture verifies that generated parameter declarations agree with
the C++/WinRT projection as well as with the codegen masters.

`Metadata_ArrayPropertiesCppWinRT*` launches each metadata testbed with
`--test-array-metadata`. This mode runs without creating a XAML application or
window. It exercises the generated `IXamlMetadataProvider` and `IXamlMember`
getters/setters on a plain WinRT model, including scalar `Char` and `Guid`
properties, empty arrays, invalid boxed array values, read-only properties, and
attached properties. Scalar `Char` cases include NUL, Unicode, surrogate, and
maximum UTF-16 code units. Both testbed projects must be built for the test
assembly's flavor; they are included in `XamlCompilerTests.sln`.

The round trips use C++/WinRT's existing array boxing support. This projection
fix does not add generalized boxing for enum, custom-struct, or runtime-class
element types.

## Two-way struct field bindings

`Bindings_TwoWayStructFieldsCppWinRT*` launches the ordinary and incremental
compiled-binding testbeds with `--test-struct-bindings`. The native fixture
loads real XAML and changes `NumberBox.Value` to exercise the generated TwoWay
callbacks for `Size.Width`, `Rect.X`, nested structs, and vector/map struct
elements. It verifies source write-back, unchanged sibling fields/elements,
and property setter counts. This mode does not instantiate the managed demo
models or display a window; their metadata provider remains a runtime dependency
of the testbed's generated metadata and is registered in its application manifest.
The generated `WinRT.Host.runtimeconfig.json` is satisfied by the private .NET 8
runtime staged with the unit-test payload, independently of the build SDK and
machine-wide runtime installations.

Both `BindTestbedCppWinRT` projects in `XamlCompilerTests.sln` compile the
fixture's generated binding code, so invalid field-as-accessor calls fail the
native build independently of generated-text comparisons.

`Bindings_TwoWayStructMembersCSharp` runs the corresponding fixture in
`BindTestbedCS`. Building that project compiles the generated C# assignments.
The runtime test covers `Size` and `Rect` properties, nested struct properties
and fields, list/dictionary element write-back, repeated updates, and unchanged
direct mutation through fields and actual array elements. Managed `Size`
dimensions are nonnegative; negative `Rect` coordinates remain valid test inputs.
