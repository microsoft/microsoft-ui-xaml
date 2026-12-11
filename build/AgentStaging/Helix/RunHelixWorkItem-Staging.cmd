@echo off
rem Agentic staging copy of Helix\common\test\RunHelixWorkItem.cmd that runs RunHelixWorkItem-Staging.ps1.
rem usage: RunHelixWorkItem-Staging [testbinaries] (/taefQuery [taefQuery] /taefParameters [taefParameters])

echo %* > args.txt
copy /y %HELIX_CORRELATION_PAYLOAD%\RunHelixWorkItem-Staging.ps1 . >nul
powershell -NonInteractive -ExecutionPolicy Bypass .\RunHelixWorkItem-Staging.ps1 -ArgsFile .\args.txt
set "runExitCode=%ERRORLEVEL%"
if exist args.txt del /q args.txt
exit /b %runExitCode%
