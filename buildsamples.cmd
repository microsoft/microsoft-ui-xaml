@rem Copyright (c) Microsoft Corporation.
@rem Licensed under the MIT License.
@echo off
if not "%winui_echo%" == "" @echo on
setlocal enabledelayedexpansion enableextensions

set _samplesFake=
set _scriptArgs=%*
if /i "%1"=="/fake" (
    set _samplesFake=1
    set _scriptArgs=
    for /f "tokens=1,* delims= " %%a in ("%*") do set _scriptArgs=%%b
)

REM This script uses the VS16.8 build tools installed with the repository, or if running in 16.8 command prompt
REM will just use that

REM We can't use the /m switch for C++ Desktop apps because the .wapproj
REM will cause MSBuild to be invoked on the referenced project with an additional
REM property (GenerateAppxPackageOnBuild) compared to the top-level MSBuild invocation
REM of the same project triggered by the .sln.metaproj. Because of the different sets of
REM properties, the second MSBuild process won't defer to the first (they don't think they're
REM identical) and we can end up trying to build the same project twice at the same time.
REM This is the case for our C++ Desktop apps (but not C# Desktop) because our C++ Desktop
REM project system is derived from the C++ UWP project system; there's logic in the WAP build
REM task (Microsoft.Build.DesktopBridge.SetPublishProperties) that will add that additional
REM property if the project has a TargetPlatformIdentifier=UAP.

REM This app is a single-project MSIX app, so it only emits its .msix when published.
call :buildSamplesSolution %reporoot%\Samples\WinUICsDesktopSampleApp\WinUICsDesktopSampleApp.sln /m /t:Publish
if ERRORLEVEL 1 goto:eof
call :buildSamplesSolution %reporoot%\Samples\WinUICppDesktopSampleApp\WinUICppDesktopSampleApp.sln
if ERRORLEVEL 1 goto:eof
call :buildSamplesSolution %reporoot%\Samples\WinUICppIsland2SampleApp\WinUICppIsland2SampleApp.sln
if ERRORLEVEL 1 goto:eof
call :buildSamplesSolution %reporoot%\Samples\WinUICppIslandsSampleApp\WinUICppIslandsSampleApp.sln
if ERRORLEVEL 1 goto:eof
call :buildSamplesSolution %reporoot%\Samples\WinUICsIslandsSampleApp\WinUICsIslandsSampleApp.sln /m
if ERRORLEVEL 1 goto:eof
call :buildSamplesSolution %reporoot%\Samples\DisableXamlGeneratedMain\DisableXamlGeneratedMain.sln
if ERRORLEVEL 1 goto:eof
REM The C# projects in the solution above are single-project MSIX apps and so only emit their MSIX 
REM when published
call :buildSamplesSolution %reporoot%\Samples\DisableXamlGeneratedMain\Cs\DisableXamlGeneratedMainCs.csproj /t:Publish /p:PublishProfile=win-%BUILDPLATFORM%.pubxml
if ERRORLEVEL 1 goto:eof
call :buildSamplesSolution %reporoot%\Samples\DisableXamlGeneratedMain\CsNoCtor\DisableXamlGeneratedMainNoCtorCs.csproj /t:Publish /p:PublishProfile=win-%BUILDPLATFORM%.pubxml
if ERRORLEVEL 1 goto:eof
if "%Configuration%"=="Release" (
    REM PublishAot must be specified at restore, as it conditionally generates nuget.g.* imports
    set _publishAot=/p:PublishAot=true
)
call :buildSamplesSolution %reporoot%\Samples\WinUIGallery\WinUIGallery.slnx /m /p:PublishProfile=win-%BUILDPLATFORM%.pubxml /t:Publish %_publishAot% 
if ERRORLEVEL 1 goto:eof
call :buildSamplesSolution %reporoot%\Samples\WinUIDesktop\NativeDX12DesktopSample.sln
if ERRORLEVEL 1 goto:eof
call :checkChartsSupport
if defined _hasCharts (
    call :buildSamplesSolution %reporoot%\Samples\ChartApp\ChartApp.sln
    if ERRORLEVEL 1 goto:eof
    call :buildSamplesSolution %reporoot%\Samples\ChartApp\ChartAppCsUnpackaged\ChartAppCsUnpackaged.csproj /t:Publish /p:PublishProfile=win-%BUILDPLATFORM%.pubxml
    if ERRORLEVEL 1 goto:eof
    REM The C# packaged Chart app is a single-project MSIX app, so it only emits its .msix when published.
    call :buildSamplesSolution %reporoot%\Samples\ChartApp\ChartAppCsPackaged\ChartAppCsPackaged.csproj /t:Publish /p:PublishProfile=win-%BUILDPLATFORM%.pubxml
    if ERRORLEVEL 1 goto:eof
) else (
    echo Skipping ChartApp: Microsoft.UI.Xaml.Controls.Charts is not included in the configured WinUI/WinUIDetails package.
)
call :buildSamplesSolution %reporoot%\Samples\TableViewSampleApp\TableViewSampleApp.csproj
if ERRORLEVEL 1 goto:eof
call :buildSamplesSolution %reporoot%\Samples\TableViewApp\TableViewApp.sln
if ERRORLEVEL 1 goto:eof
call :buildSamplesSolution %reporoot%\Samples\TableViewApp\TableViewAppCsUnpackaged\TableViewAppCsUnpackaged.csproj /t:Publish /p:PublishProfile=win-%BUILDPLATFORM%.pubxml
if ERRORLEVEL 1 goto:eof
REM The C# packaged TableView app is a single-project MSIX app, so it only emits its .msix when published.
call :buildSamplesSolution %reporoot%\Samples\TableViewApp\TableViewAppCsPackaged\TableViewAppCsPackaged.csproj /t:Publish /p:PublishProfile=win-%BUILDPLATFORM%.pubxml
if ERRORLEVEL 1 goto:eof

exit /b 0

:buildSamplesSolution
set _solution=%1
set _titleExtension=%2

if "%_titleExtension%" neq "Universal" (
    set _titleExtension=
)

for %%i in (%_solution%) do set _title=%%~ni

if "%_titleExtension%" neq "" (
    set _title=%_title%.%_titleExtension%
    for /f "tokens=2,* delims= " %%a in ("%*") do set _args=%%b
) else (
    for /f "tokens=1,* delims= " %%a in ("%*") do set _args=%%b
)

set _binlog=%reporoot%\BuildOutput\%_title%.%_BuildArch%%_BuildType%.binlog
set _options=/restore /bl:!_binlog! %_scriptArgs% %_args% 
set _command=call msbuild !_solution! !_options!

if "%_samplesFake%"=="1" (
    echo +   COMMAND: !_command!
    goto :eof
)

echo %_command%
%_command%

if ERRORLEVEL 1  (
    echo ---
    echo ERROR: buildSolution for !_solution! FAILED.  Binlog is here: !_binlog!
)

goto:eof

:checkChartsSupport
set _hasCharts=
if /i "%MUXFinalRelease%"=="true" exit /b 0
set "_msbuildProbe=msbuild "%reporoot%\Samples\ChartApp\ChartAppCsUnpackaged\ChartAppCsUnpackaged.csproj" /nologo %_scriptArgs%"
set _winUIVersion=
for /f "usebackq delims=" %%i in (`%%_msbuildProbe%% /getProperty:WinUIVersion 2^>nul ^|^| echo __ERR__`) do set "_winUIVersion=%%i"
if "!_winUIVersion!"=="__ERR__" set _winUIVersion=
set _winUIPkgDir=
if defined _winUIVersion (
    if exist "%reporoot%\packages\Microsoft.WindowsAppSDK.WinUI.!_winUIVersion!" (
        set "_winUIPkgDir=%reporoot%\packages\Microsoft.WindowsAppSDK.WinUI.!_winUIVersion!"
    ) else if exist "%reporoot%\packages\microsoft.windowsappsdk.winui\!_winUIVersion!" (
        set "_winUIPkgDir=%reporoot%\packages\microsoft.windowsappsdk.winui\!_winUIVersion!"
    )
)
if defined _winUIPkgDir (
    if exist "!_winUIPkgDir!\runtimes-framework\win-%BUILDPLATFORM%\native\Microsoft.UI.Xaml.Controls.Charts.dll" set _hasCharts=1
    exit /b 0
)
set _winUIDetailsLibPath=
for /f "usebackq delims=" %%i in (`%%_msbuildProbe%% /getProperty:WinUIDetailsLibPath 2^>nul ^|^| echo __ERR__`) do set "_winUIDetailsLibPath=%%i"
if "!_winUIDetailsLibPath!"=="__ERR__" set _winUIDetailsLibPath=
if defined _winUIDetailsLibPath (
    if exist "!_winUIDetailsLibPath!\Microsoft.UI.Xaml.Controls.Charts.winmd" set _hasCharts=1
)
exit /b 0
