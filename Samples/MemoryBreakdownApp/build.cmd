@echo off
rem Usage: build.cmd [compositor-package-version compositor-package-folder]
rem Run from any prompt after building WinUI and its local package.
setlocal
cd /d "%~dp0"
set NUGET_PACKAGES=
set NUGET=%~dp0..\..\.tools\nuget.exe
set IXP=%~1
set IXPARG=
if not "%IXP%"=="" if "%~2"=="" echo A compositor version also needs its package folder. & exit /b 1
if not "%IXP%"=="" set IXPARG=/p:IXPVersion=%IXP%
"%NUGET%" restore packages.config -PackagesDirectory packages -ConfigFile nuget.config -NonInteractive || exit /b 1
if not "%IXP%"=="" "%NUGET%" install Microsoft.WindowsAppSDK.InteractiveExperiences -Version %IXP% -Source "%~2" -DependencyVersion Ignore -OutputDirectory packages -ConfigFile nuget.config -NonInteractive || exit /b 1
if defined VSCMD_VER goto build
set VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe
set VSDIR=
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products Microsoft.VisualStudio.Product.Enterprise Microsoft.VisualStudio.Product.Professional Microsoft.VisualStudio.Product.Community Microsoft.VisualStudio.Product.BuildTools -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set VSDIR=%%i
if not defined VSDIR echo Visual Studio with the C++ x64 tools was not found. & exit /b 1
call "%VSDIR%\Common7\Tools\VsDevCmd.bat" -arch=amd64 -no_logo || exit /b 1
:build
msbuild MemoryBreakdownApp.vcxproj /p:Configuration=Release /p:Platform=x64 /v:m /nologo %IXPARG%
