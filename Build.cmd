@echo off
if not "%winui_echo%" == "" @echo on
setlocal enabledelayedexpansion enableextensions

if "%1"=="/?" goto :usage

rem  This command file expects to be run from the same directory that contains it
pushd %~dp0
rem Save script dir before arg parsing since 'shift' changes %~dp0
set _scriptDir=%~dp0

set _targetProduct=
set _targetProdTest=
set _targetSamples=
set _targetMux=
set _targetTest=
set _clean=
set _nomock=
set _restore=
set _graph=
set _cache=
set _cmake=
set _clang=
:: The /m flag to msbuild.exe controls how many instances of msbuild.exe are spawned.
:: The default of 4 was found to be a reasonable number to ensure good build times
:: without hitting out of memory issues.
set _procCount=/m:4
set _fake=
set _muxfinal=
set _version=3.0.0-dev
set _lowpriority=%XAMLBUILD_LOWPRIORITY%
set _verbosity=/verbosity:minimal
set _analyze=
set _quiet=
set _initFlavor=
set _exitCode=0
set _solutionTimingCount=0

:parseArgs
if "%1"=="/c" (
    set _clean=1
) else if "%1"=="/cmake" (
    set _cmake=1
) else if "%1"=="/clang" (
    set _cmake=1
    set _clang=1
) else if "%1"=="prodtest" (
    set _targetProdTest=1
) else if "%1"=="product" (
    set _targetProduct=1
) else if "%1"=="samples" (
    set _targetSamples=1
) else if "%1"=="mux" (
    set _targetMux=1
) else if "%1"=="test" (
    set _targetTest=1
) else if "%1"=="all" (
    set _targetProdTest=1
    set _targetSamples=1
) else if "%1"=="/restore" (
    set _restore=1
) else if "%1" == "/graph" (
    set _graph=1
) else if "%1" == "/cache" (
    set _graph=1
    set _cache=1
) else if "%1"=="/fake" (
    set _fake=1
) else if "%1"=="/nomock" (
    set _nomock=1
) else if "%1"=="/muxfinal" (
    set _muxfinal=1
) else if "%1" == "/lowpri" (
    set _lowpriority=1
) else if "%1" == "/normalpri" (
    set _lowpriority=0
) else if "%1" == "/q" (
    rem Quiet mode: show errors, stage names, final result, and elapsed time.
    rem Useful for AI agents and CI/CD pipelines.
    set _quiet=1
    set _verbosity=/verbosity:quiet
) else if "%1" == "/i" (
    rem Inline init: run init.cmd <flavor> /envcheck before building.
    rem Allows building without a persistent shell session (e.g. from AI agents).
    set _initFlavor=%2
    shift
) else if "%1" == "/verbose" (
    rem Normal is still pretty far from full verbosity but it can have more useful details than minimal and is not
    rem nearly as verbose as detailed or diagnostic.
    set _verbosity=/verbosity:normal
) else if "%1"=="/b" (
    set _procCount=/m:2
) else if "%1"=="/analyze" (
    set _analyze=1
) else if "%1"=="/m" (
    set _procCount=/m
) else if "%1"=="/version" (
    set _version=%2
    shift
) else if "%1"=="" (
    goto:main
) else (
    echo Unrecognized option: %1
    goto :usage
)
shift
goto:parseArgs
:main

set _versionOption=/p:WinUIVersion=%_version%

set BUILDCMDSTARTTIME=%time%

rem CMake defaults to product; MSBuild defaults to prodtest.
if "%_targetProduct%%_targetProdTest%%_targetSamples%%_targetMux%%_targetTest%" == "" (
    if "%_cmake%"=="1" (
        set _targetProduct=1
    ) else (
        set _targetProdTest=1
    )
)

if "%_targetProdTest%" == "1" if "%_targetProduct%" == "1" (
    echo Target ProdTest includes Product, no need to use both.
    goto :eof
)

if "%_targetMux%" == "1" if "%_targetProduct%" == "1" (
    echo Target Product includes mux, no need to use both.
    goto :eof
)

if "%_targetMux%" == "1" if "%_targetProdTest%" == "1" (
    echo Target ProdTest includes mux, no need to use both.
    goto :eof
)

if "%_targetTest%" == "1" if "%_targetProdTest%" == "1" (
    echo Target ProdTest includes test, no need to use both.
    goto :eof
)

if not "%_initFlavor%" == "" (
    if "%_quiet%"=="1" (
        call "%_scriptDir%init.cmd" %_initFlavor% /envcheck /notitle >nul
    ) else (
        echo Initializing build environment for %_initFlavor%...
        call "%_scriptDir%init.cmd" %_initFlavor% /envcheck /notitle
    )
    if ERRORLEVEL 1 (
        echo ERROR: init.cmd %_initFlavor% /envcheck failed
        set _exitCode=1
        goto:showDurationAndExit
    )
) else if "%EnvironmentInitialized%" == "" (
    echo Please run init.cmd or use /i ^<flavor^> to initialize the build environment
    set _exitCode=1
    goto:showDurationAndExit
)

if "%_cmake%"=="1" (
    rem One tree per toolchain and flavor.
    set _cmakeDir=BuildOutput\cmake-%_BuildArch%%_BuildType%
    set _cmakeTarget=Product
    if "%_nomock%"=="1" set _cmakeTarget=ProductLayout
    if "%_targetMux%"=="1" set _cmakeTarget=Mux
    set _cmakeOptions=
    if "%_clang%"=="1" (
        rem Clang cannot consume the MSVC PGO database.
        set _cmakeDir=BuildOutput\cmake-clang-%_BuildArch%%_BuildType%
        set _cmakeOptions=-D CMAKE_TOOLCHAIN_FILE=build\cmake\Clang.cmake -D WINUI_ENABLE_PGO=OFF
    )
    call :callScript cmake -S . -B !_cmakeDir! -G Ninja -D CMAKE_BUILD_TYPE=%_BuildType% !_cmakeOptions!
    if ERRORLEVEL 1 goto:showDurationAndExit
    call :callScript cmake --build !_cmakeDir! --target !_cmakeTarget!
    goto:showDurationAndExit
)

if "%_clean%"=="1" (
    call :callScript clean.cmd /all
    if ERRORLEVEL 1 goto:showDurationAndExit
    set _restore=1
)

rem When we build the XAML compiler as part of the same build that consumes the XAML compiler,
rem we can hit build breaks caused by MSBuild instances trying to produce DLLs that it's
rem already loaded.  To avoid that, we'll build the parts of the XAML compiler we need to build
rem before we build the solutions that consume them.
rem
rem Build the XAML compiler from source. XamlCompilerPrerequisites.sln also builds
rem GenXbf (via the BuildGenXbfForMSBuild project it contains), so no separate step is needed.
call :buildSolution %reporoot%\XamlCompilerPrerequisites.sln
if ERRORLEVEL 1 goto:showDurationAndExit

if "%_targetMux%" == "1" (
    call :buildSolution %reporoot%\dxaml\xcp\dxaml\dllsrv\winrt\native\Microsoft.ui.xaml.vcxproj
) else if "%_targetProduct%" == "1" (
   call :buildSolution %reporoot%\Microsoft.UI.Xaml-Product.sln
   if ERRORLEVEL 1 goto:showDurationAndExit
   call :buildSolution %reporoot%\controls\dev\dll\Microsoft.UI.Xaml.Controls.vcxproj
   if ERRORLEVEL 1 goto:showDurationAndExit
   if not "%_nomock%"=="1" call :buildMockPackage
) else if "%_targetProdTest%" == "1" (
   call :buildSolution %reporoot%\dxaml\Microsoft.UI.Xaml.sln
   if ERRORLEVEL 1 goto:showDurationAndExit
   if not "%_nomock%"=="1" call :buildMockPackage
   if ERRORLEVEL 1 goto:showDurationAndExit
   call :buildSolution %reporoot%\controls\MUXControls.sln /restore
   if ERRORLEVEL 1 goto:showDurationAndExit
   call :buildSolution %reporoot%\src\XamlCompiler\XamlCompilerTests.sln /restore
) else if "%_targetTest%" == "1" (
   if not "%_nomock%"=="1" call :buildMockPackage
   if ERRORLEVEL 1 goto:showDurationAndExit
   call :buildSolution %reporoot%\controls\MUXControls.sln /restore
   if ERRORLEVEL 1 goto:showDurationAndExit
   call :buildSolution %reporoot%\src\XamlCompiler\XamlCompilerTests.sln /restore
)
if ERRORLEVEL 1 goto:showDurationAndExit

if "%_targetSamples%" == "1" (
    rem If not fake and not building prodtest (so already built the mock), do so
    if "%_fake%%_targetProdTest%%_nomock%"=="" call :buildMockPackage
    if ERRORLEVEL 1 goto:showDurationAndExit

    rem Note that buildsamples.cmd does it's own check for "fake", so we just call it directly.
    call :callScript buildsamples.cmd %_versionOption%

    if "%_fake%"=="1" (
        rem buildsamples.cmd has its own /fake support, so we call it here to show the user what it will do.
        call buildsamples.cmd /fake %_versionOption%
    )
    if ERRORLEVEL 1 goto :showDurationAndExit
)
git diff --exit-code "controls/dev/dll/XamlMetadataProviderGenerated.h" > nul
if ERRORLEVEL 1 (
    set _muxcIXMPChanged=1
)
if "%_muxcIXMPChanged%"=="1" (
    echo ---
    echo:
    echo Generated file 'controls/dev/dll/XamlMetadataProviderGenerated.h' has changed.
    echo If this is intended then use the following command to include it in your commit:
    echo     git add controls/dev/dll/XamlMetadataProviderGenerated.h
    echo: 
)



goto:showDurationAndExit

:buildSolution
set _solutionStartTime=%time: =0%
set _solution=%1
shift
set _args=%*

for %%i in (%_solution%) do set _title=%%~ni

set _binlog=%RepoRoot%\BuildOutput\%_title%.%_BuildArch%%_BuildType%.binlog
if "%_quiet%"=="1" (
    set _options=/bl:!_binlog! !_verbosity! /clp:ErrorsOnly /ds:false !_procCount! %_args% %_versionOption% /nr:false
) else (
    set _options=/bl:!_binlog! !_verbosity! /clp:Summary,ForceNoAlign /ds:false !_procCount! %_args% %_versionOption% /nr:false
)

if "%_restore%"=="1" (
    if not "%_quiet%"=="1" echo Adding restore option...
    set _options=/restore /p:DisableWarnForInvalidRestoreProjects=true !_options!
)

if "%_graph%"=="1" (
    if not "%_quiet%"=="1" echo Adding graph option...
    set _options=!_options! /graph
)

if "%_cache%"=="1" (
    if not "%_quiet%"=="1" echo Enabling project cache
    set _options=!_options! /reportfileaccesses /p:MSBuildCacheEnabled=true /p:MSBuildCacheLogDirectory=%reporoot%\MSBuildCacheLogs\%_title%.%_BuildArch%%_BuildType%
)

if "%_lowpriority%"=="1" (
    set _options=!_options! /lowPriority
)

rem Define Configuration and Platform as global properties instead of just env vars to ensure consistent behavior with VS.
if defined Configuration set _options=!_options! /p:Configuration=%Configuration%
if defined Platform set _options=!_options! /p:Platform=%Platform%
if defined PGOBuildMode set _options=!_options! /p:PGOBuildMode=%PGOBuildMode%

if "%_muxfinal%"=="1" (
    if not "%_quiet%"=="1" echo Setting MUXFinalRelease...
    set _options=!_options! /p:MUXFinalRelease=true
)

if "%_analyze%"=="1" (
    if not "%_quiet%"=="1" echo Turning on Code Analysis...
    set _options=!_options! /p:ExperimentalAnalysis=true
)

set _command=call msbuild !_options!

if "%_fake%"=="1" (
    echo COMMAND: %_command%
    call :recordSolutionDuration
    exit /b %_exitCode%
)

rem Clear the PSModulePath environment variable. This avoids issues when the caller is a version of
rem powershell that does not match the version of powershell that msbuild invokes. (Ex: pwsh.exe vs
rem powershell.exe)
rem This is safe because cmd.exe is its own process and setting the environment variable here will
rem not affect the parent process.
if NOT "%PSModulePath%" == "" (
    set PSModulePath=
)

echo Building %_title%...
%_command%

if ERRORLEVEL 1  (
    set _exitCode=!ERRORLEVEL!
    echo ---
    echo ERROR: buildSolution for !_solution! FAILED.  Binlog is here: !_binlog!
)

call :recordSolutionDuration
exit /b %_exitCode%

:recordSolutionDuration
set _solutionEndTime=%time: =0%
rem Convert to hundredths of a second, accounting for leading zeroes and midnight.
set /a _solutionDuration=(1%_solutionEndTime:~0,2%-1%_solutionStartTime:~0,2%)*360000 + (1%_solutionEndTime:~3,2%-1%_solutionStartTime:~3,2%)*6000 + (1%_solutionEndTime:~6,2%-1%_solutionStartTime:~6,2%)*100 + 1%_solutionEndTime:~9,2%-1%_solutionStartTime:~9,2%
if %_solutionDuration% lss 0 set /a _solutionDuration+=8640000
set /a _solutionHours=_solutionDuration/360000, _solutionMinutes=_solutionDuration/6000%%60, _solutionSeconds=_solutionDuration/100%%60, _solutionHundredths=_solutionDuration%%100
set _solutionHours=0%_solutionHours%
set _solutionMinutes=0%_solutionMinutes%
set _solutionSeconds=0%_solutionSeconds%
set _solutionHundredths=0%_solutionHundredths%
set /a _solutionTimingCount+=1
set "_solutionTiming[%_solutionTimingCount%]=%_solution%: %_solutionHours:~-2%:%_solutionMinutes:~-2%:%_solutionSeconds:~-2%.%_solutionHundredths:~-2%"
exit /b 0

:callScript

if "%_fake%"=="1" (
    echo COMMAND: %*
    goto :eof
)

echo Running %*...
call %*

if ERRORLEVEL 1  (
    set _exitCode=!ERRORLEVEL!
    echo ---
    echo ERROR: callScript FAILED.
)
exit /b %_exitCode%


:buildMockPackage
if "%_fake%"=="1" (
    echo COMMAND: call %RepoRoot%\pack.component.cmd /version %_version%
    goto :eof
)
echo Building mock package...
call %RepoRoot%\pack.component.cmd /version %_version%
if ERRORLEVEL 1 set _exitCode=%ERRORLEVEL%
exit /b %_exitCode%


:showDurationAndExit
set BUILDCMDENDTIME=%time%
:: Note: The '1's in this line are to convert a value like "08" to "108", since numbers which
::       begin with '0' are interpreted as octal, which makes "08" and "09" invalid. Adding the
::       '1's effectively adds 100 to both sides of the subtraction, avoiding this issue.
::       Hours has a leading space instead of 0, so the '1's trick isn't used on that one.
set /a BUILDDURATION_HRS= %BUILDCMDENDTIME:~0,2%- %BUILDCMDSTARTTIME:~0,2%
set /a BUILDDURATION_MIN=1%BUILDCMDENDTIME:~3,2%-1%BUILDCMDSTARTTIME:~3,2%
set /a BUILDDURATION_SEC=1%BUILDCMDENDTIME:~6,2%-1%BUILDCMDSTARTTIME:~6,2%
set /a BUILDDURATION_HSC=1%BUILDCMDENDTIME:~9,2%-1%BUILDCMDSTARTTIME:~9,2%
if %BUILDDURATION_HSC% lss 0 (
    set /a BUILDDURATION_HSC=!BUILDDURATION_HSC!+100
    set /a BUILDDURATION_SEC=!BUILDDURATION_SEC!-1
)
if %BUILDDURATION_SEC% lss 0 (
    set /a BUILDDURATION_SEC=!BUILDDURATION_SEC!+60
    set /a BUILDDURATION_MIN=!BUILDDURATION_MIN!-1
)
if %BUILDDURATION_MIN% lss 0 (
    set /a BUILDDURATION_MIN=!BUILDDURATION_MIN!+60
    set /a BUILDDURATION_HRS=!BUILDDURATION_HRS!-1
)
if %BUILDDURATION_HRS% lss 0 (
    set /a BUILDDURATION_HRS=!BUILDDURATION_HRS!+24
)
:: Add a '0' at the start to ensure at least two digits. The output will then just
:: show the last two digits for each.
set BUILDDURATION_HRS=0%BUILDDURATION_HRS%
set BUILDDURATION_MIN=0%BUILDDURATION_MIN%
set BUILDDURATION_SEC=0%BUILDDURATION_SEC%
set BUILDDURATION_HSC=0%BUILDDURATION_HSC%
if not "%_quiet%"=="1" (
    echo ---
    echo Start time: %BUILDCMDSTARTTIME%. End time: %BUILDCMDENDTIME%
)
echo    Elapsed: %BUILDDURATION_HRS:~-2%:%BUILDDURATION_MIN:~-2%:%BUILDDURATION_SEC:~-2%.%BUILDDURATION_HSC:~-2%
if not "%_quiet%"=="1" (
    if %_solutionTimingCount% gtr 0 (
        echo:
        echo    Build solution timings:
        for /l %%i in (1,1,%_solutionTimingCount%) do echo       !_solutionTiming[%%i]!
    )
)
if not "%_exitCode%"=="0" (
    echo BUILD FAILED ^(exit code %_exitCode%^).
) else if "%_fake%"=="1" (
    echo DRY RUN COMPLETE.
) else (
    echo BUILD SUCCEEDED.
)
endlocal & exit /b %_exitCode%

:usage
echo Usage:
echo     build.cmd [targets] [options]
echo.
echo    Available targets:
echo        prodtest ^(default^)  Builds product code and tests ^(no samples^)
echo        product             Builds product code only ^(no tests or samples, subset of prodtest^)
echo        mux                 Builds Microsoft.UI.Xaml.dll ^(subset of product^)
echo        test                Builds tests only ^(subset of prodtest^)
echo        samples             Builds sample apps
echo        all                 Builds the world
echo.
echo    Options:
echo        /cmake          Build through CMake (Ninja) in BuildOutput\cmake-^<arch^>^<type^>, using init's chk/fre.
echo                        Supports product ^(default^), mux, /i, /fake and /nomock.
echo        /clang          Like /cmake, with the Clang toolchain in BuildOutput\cmake-clang-^<arch^>^<type^> ^(PGO off^).
echo        /q              Quiet mode. Errors, stage names, result, and elapsed time.
echo        /i [flavor]     Initialize build environment inline (e.g. /i amd64chk, /i arm64fre).
echo                        Runs init.cmd with /envcheck so no restore is performed. Use when
echo                        the build environment has not been initialized in the current session.
echo        /c              Deletes bin, obj, temp, and packaging directories before building. 
echo                        Kills all existing instances of msbuild.exe, so should not be run alongside another build
echo        /restore        Add the Nuget restore option
echo        /graph          (experimental: requires VS 17.7+) Perform graph-based MSBuild scheduling. See: https://github.com/dotnet/msbuild/blob/main/documentation/specs/static-graph.md
echo        /cache          (experimental: requires VS 17.8+) Perform a build with MSBuild project caching. Implies /graph. See: https://github.com/dotnet/msbuild/blob/main/documentation/specs/project-cache.md
echo        /b              Background mode (spawn fewer instances of msbuild.exe; 2 instead of 4).
echo        /m              Passes the /m flag to msbuild. This will spawn as many msbuild.exe instances as you have cores on your machine.
echo                        This could result in faster builds, but may result in failures due to out of memory. Do not combine with /b.
echo        /muxfinal       Set MUXFinalRelease to true to simulate a release build
echo        /fake           Don't actually do the build--just tell me what you're going to build.
echo        /nomock         Skip building the mock package
echo        /lowpri         Launch MSBuild using below normal priority (default if environment variable XAMLBUILD_LOWPRIORITY = 1)
echo        /normalpri      Launch MSBuild using normal priority (default if environment variable XAMLBUILD_LOWPRIORITY ^^!= 1)
echo        /version [ver]  Override WinUIVersion property (default is %_version%)
echo.
echo    There is also a build command in the controls directory, with options specific to building controls
echo.

exit /b 1
