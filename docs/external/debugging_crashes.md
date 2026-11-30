# Debugging Crashes

This document covers the following topics:
1. [How to get a crash dump](debugging_crashes.md#How-to-get-a-crash-dump)
2. [How to get a good callstack for crashes](debugging_crashes.md#How-to-get-a-good-callstack-for-crashes)

## How to get a crash dump

### Using Visual Studio

If the crash is in your app which you can launch from Visual Studio, or if you can attach to the app with Visual Studio prior to the crash, then you can use these steps:
1. If launching the app from Visual Studio, set Visual Studio to debug either as "Native Only" or as "Mixed (Managed and Native)" before launching the app.
If attaching to a running app, in the "Attach to Process" dialog be sure to change the "Attach to:" settings to include "Native" if it isn't shown for the process, and then attach.
2. Run the repro.
3. When the crash occurs and Visual Studio breaks in, select "Save Dump As..." from the Debug menu to save the dump.

Note: In some cases, Visual Studio's Diagnostic Tools may cause a crash which only occurs when debugging in Visual Studio with the Diagnostic Tools enabled.
This type of crash might manifest as a crash in your app, usually with a function name containing `Diagnostics` somewhere on the stack, or it may include a crash in a separate ScriptedSandbox64.exe process. If this situation appears to be happening, try turning off Tools | Options | Debugging | "Enable Diagnostic Tools while debugging" in Visual Studio settings and then run your scenario.

### Using WinDbg

In [WinDbg](https://learn.microsoft.com/en-us/windows-hardware/drivers/debugger/), use
`.dump /ma <filename>` to save a full memory dump to the specified file when the crash happens.
* If the crash happens sometime after app launch, then you can launch the app, attach to the app with WinDbg, and then do the repro steps to hit the crash.
* If the crash happens on launch, then WinDbg is recommended, since it contains a "Launch app package"
  option in "Start Debugging" which can launch and debug UWP and packaged apps from launch.

### Other options

Another option is to set some regkeys to tell Windows to keep some crash dumps locally (see https://learn.microsoft.com/en-us/windows/win32/wer/collecting-user-mode-dumps).
For example, running these commands in an administrative command prompt will set regkeys to tell Windows to save full (type=2) dumps into `C:\dumps`:

    reg add "HKLM\SOFTWARE\Microsoft\Windows\Windows Error Reporting\LocalDumps" /v DumpFolder /d "C:\dumps"
    reg add "HKLM\SOFTWARE\Microsoft\Windows\Windows Error Reporting\LocalDumps" /v DumpType /t REG_DWORD /d 2

After you repro the crash, you should find a dump in the specified folder.

You can automate crash dump collection and filing bugs by following these steps:
1. Download the script at https://aka.ms/RNW/analyze-crash.ps1, for example to `C:\temp`
2. Open an admin PowerShell. If you haven't enabled running unsigned scripts yet, do that by running: `Set-ExecutionPolicy Unrestricted`
3. Run the script and pass it the name of your app's exe: `C:\temp\analyze-crash.ps1 -ExeName MyApp -Repo microsoft/microsoft-ui-xaml`
The script will set up automatic crash dump collection for your app, download the native debugging tools (including the command-line debugger cdb), and ask you to reproduce the crash.

At this point you can launch the app (e.g. from Start menu if you've already deployed it to the local device). When the app crashes, it will generate a crash dump (`.dmp` file). You can then press enter to resume execution of the script, and the script will use `cdb` to automatically analyze the crash dump, and output the results to a file `analyze.log`.

The script will then copy the contents of the log to the clipboard, open the log file in notepad, and launch the browser to file an issue in the WinUI repo, where you can paste the stack trace into the bug template.

Before sharing crash dumps or analysis logs, review them for sensitive information. Full memory
dumps can contain credentials, personal data, and application content. Do not attach sensitive dumps
or logs to public issues.

## How to get a good callstack for crashes

For some crashes, such as access violations, the direct crash callstack is usually the right stack to use.
But if it is a stowed exception crash, which has exception code: 0xc000027b, then more work is required to get the right callstack.

### Stowed Exception crashes (exception code: 0xc000027b)

Stowed exception crashes save away a possible error, which gets used later if no one handles the exception.
XAML sometimes decides the error is fatal immediately, in which case the direct crash stack may be good, but more frequently the stack has unwound before it was determined to be fatal.
For stowed exception crashes, use the
[WinUI JavaScript debugger extension](../../dbgext/xamlthread/winui-dbgext.js) to recover the
original error codes, messages, and callstacks:

1. Install the public [WinDbg](https://learn.microsoft.com/en-us/windows-hardware/drivers/debugger/)
   debugger.
2. Download [winui-dbgext.js] and save it locally, for example as `C:\temp\winui-dbgext.js`.
3. Open the crash dump in WinDbg. Prefer a full memory dump (`.dump /ma` or WER `DumpType=2`) so
   that the saved exception data is available.
4. Run the following commands in the debugger command window, adjusting the local paths as needed:

    ```text
    .scriptrun C:\temp\winui-dbgext.js
    !xamltriage
    ```

If you hit any issues, try running these commands and then re-run the commands above:

```text
.symfix C:\symbols
.reload
.load jsprovider.dll
```

`.symfix` configures Microsoft's public symbol server and a local cache. The same commands work in
the command-line debugger, `cdb.exe`.

`!xamltriage` prints the HRESULT and saved callstack for each stowed exception, and the error
message and nested exception information when available.  For managed exceptions, it can also show
the original managed callstack through the debugger's SOS extension.  For example, an unhandled
`InvalidOperationException` in a WinUI `DispatcherTimer.Tick` handler can report HRESULT
`0x80131509`, the exception message, and the handler's name, even though the direct crash stack
ends in XAML's fail-fast handling.  An HRESULT may be shown as `<Unable to get error code text>`;
the numeric code, message, and callstack are still useful.

The extension automatically prints the stacks only on the first invocation. Run `!xamltriage 5` to
print up to five stacks again (or choose another count).

If the extension reports that `combase.dll` symbols are unavailable, check `.sympath` and run
`.reload /f combase.dll`.  Matching Windows symbols are required to read the stowed-exception
structures; matching XAML symbols enable additional XAML details.  Some prerelease Windows builds
do not have symbols on the public server, so use a Windows build with publicly available symbols
when reproducing the crash.  If the exception memory is unavailable, collect a full memory dump
and retry.

Frequently there will be multiple stowed exceptions, with some at the end which got handled/ignored.
Most commonly, the first stowed exception is the interesting one.
In some cases, the first stowed exception may be a re-throw of the second, so if the second stowed exception shows deeper into the same stack as the first, then the second exception may be the origination of the error.
The error code shown with each stowed exception is also valuable, since that provides the HRESULT associated with that exception.

### Additional Helpful Commands

The `!xamltriage` command is primarily useful for stowed exception crashes. Here are some additional
commands provided by the WinUI debugger extension which can be useful for any crash or even to
provide more context on unexpected behavior in an app:
* `!xamlstowed`: Similar to `!xamltriage`, this dumps the HRESULT and saved callstack for each
  exception XAML observed and stowed on the thread.
* `!xamlthreads`: This shows all of the XAML threads in the debugged dump or process, which can be
  helpful for getting to the right thread if the crash happened on a background thread.
* `dx @$curthread.UI.Xaml`: This shows some of the key XAML objects and stowed exceptions for the
  current thread.
* `!xamltools().ShowHelp()`: This shows some help output of some useful commands, including those
  mentioned above.

[winui-dbgext.js]:
https://raw.githubusercontent.com/microsoft/microsoft-ui-xaml/main/dbgext/xamlthread/winui-dbgext.js
