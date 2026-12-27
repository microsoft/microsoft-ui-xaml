# Copyright (c) Microsoft Corporation. All rights reserved.
# Licensed under the MIT License. See LICENSE in the project root for license information.

Set-StrictMode -Version 2.0
$ErrorActionPreference = 'Stop'

Describe 'API test application thread lifetime' {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $compiler = @(& $vswhere -latest -products '*' -find 'MSBuild\**\Bin\Roslyn\csc.exe') |
        Select-Object -First 1
    if (-not $compiler) { throw 'The Visual Studio C# compiler is required for these fixture tests.' }

    $stubPath = Join-Path $TestDrive 'FixtureDependencies.cs'
    $testExe = Join-Path $TestDrive 'FixtureTests.exe'
    @'
using System;
using System.Collections;
using System.Collections.Concurrent;
using System.Threading;

namespace Common
{
    public static class WindowsOSVersion { public const string RS4 = "17134"; }
}
namespace Windows.System.Diagnostics
{
    public sealed class ProcessDiagnosticInfo
    {
        public uint ProcessId { get { return 0; } }
        public static ProcessDiagnosticInfo GetForCurrentProcess() { return new ProcessDiagnosticInfo(); }
    }
}
namespace Windows.System.Threading
{
    public static class ThreadPoolTimer
    {
        public static void CreateTimer(Action<object> callback, TimeSpan delay)
        {
            throw new InvalidOperationException("The debugger wait is not part of this test.");
        }
    }
}
namespace WEX.TestExecution
{
    public sealed class TestContext { public Hashtable Properties = new Hashtable(); }
}
namespace WEX.TestExecution.Markup
{
    public sealed class TestClassAttribute : Attribute { }
    public sealed class AssemblyInitializeAttribute : Attribute { }
    public sealed class AssemblyCleanupAttribute : Attribute { }
    [AttributeUsage(AttributeTargets.Method, AllowMultiple = true)]
    public sealed class TestPropertyAttribute : Attribute
    {
        public TestPropertyAttribute(string name, string value) { }
    }
}
namespace WEX.Logging.Interop
{
    public static class Log
    {
        public static bool ExitLogged;
        public static bool ThreadAliveWhenExitLogged;
        public static void Comment(string message)
        {
            if (message == "The XAML app exited.")
            {
                ThreadAliveWhenExitLogged = MUXControlsTestApp.Program.UiThread.IsAlive;
                ExitLogged = true;
            }
        }
        public static void Warning(string message) { throw new Exception(message); }
    }
}
namespace Microsoft.UI.Xaml
{
    public sealed class Application
    {
        public static Application Current = new Application();
        public void Exit() { MUXControlsTestApp.Program.Queue.CompleteAdding(); }
    }
}
namespace MUXControlsTestApp.Utilities
{
    public sealed class TestDispatcherQueue
    {
        public readonly ManualResetEvent EnqueueAttempted = new ManualResetEvent(false);
        public bool TryEnqueue(Action callback)
        {
            EnqueueAttempted.Set();
            if (MUXControlsTestApp.Program.Queue.IsAddingCompleted) { return false; }
            MUXControlsTestApp.Program.Queue.Add(callback);
            return true;
        }
    }
    public static class IdleSynchronizer
    {
        public static TestDispatcherQueue DispatcherQueue = new TestDispatcherQueue();
    }
    public static class ApiTestBase { public static void EnableAllXamlOptionalChanges() { } }
}
namespace MUXControlsTestApp
{
    public static class App { public static AutoResetEvent AppLaunchedEvent = new AutoResetEvent(false); }
    public static class Program
    {
        public static readonly BlockingCollection<Action> Queue = new BlockingCollection<Action>();
        public static readonly ManualResetEvent MessageLoopEnded = new ManualResetEvent(false);
        public static readonly ManualResetEvent AllowThreadExit = new ManualResetEvent(false);
        public static Thread UiThread;
        public static ApartmentState Apartment;
        public static void Main(string[] args)
        {
            UiThread = Thread.CurrentThread;
            Apartment = UiThread.GetApartmentState();
            App.AppLaunchedEvent.Set();
            foreach (Action callback in Queue.GetConsumingEnumerable()) { callback(); }
            MessageLoopEnded.Set();
            if (!AllowThreadExit.WaitOne(TimeSpan.FromSeconds(10)))
            {
                throw new TimeoutException("The fixture test did not release its UI thread.");
            }
        }
    }
}
namespace FixtureTests
{
    public static class EntryPoint
    {
        public static int Main(string[] args)
        {
            MUXControlsTestApp.ApiTestAssemblyHandling.AssemblyInitialize(new WEX.TestExecution.TestContext());
            try
            {
                if (args[0] == "apartment")
                {
                    if (MUXControlsTestApp.Program.Apartment != ApartmentState.MTA ||
                        MUXControlsTestApp.Program.UiThread.IsThreadPoolThread)
                    {
                        throw new Exception("The fixture must own its worker while preserving the original MTA apartment.");
                    }
                    MUXControlsTestApp.Program.AllowThreadExit.Set();
                    MUXControlsTestApp.ApiTestAssemblyHandling.AssemblyCleanup();
                }
                else if (args[0] == "already-exited")
                {
                    MUXControlsTestApp.Program.Queue.CompleteAdding();
                    MUXControlsTestApp.Program.AllowThreadExit.Set();
                    if (!MUXControlsTestApp.Program.UiThread.Join(TimeSpan.FromSeconds(5)))
                    {
                        throw new Exception("The test app did not exit before AssemblyCleanup.");
                    }
                    MUXControlsTestApp.ApiTestAssemblyHandling.AssemblyCleanup();
                }
                else
                {
                    if (args[0] == "rejected-enqueue")
                    {
                        MUXControlsTestApp.Program.Queue.CompleteAdding();
                    }
                    var completed = new ManualResetEvent(false);
                    Exception cleanupFailure = null;
                    var cleanup = new Thread(() =>
                    {
                        try { MUXControlsTestApp.ApiTestAssemblyHandling.AssemblyCleanup(); }
                        catch (Exception error) { cleanupFailure = error; }
                        finally { completed.Set(); }
                    });
                    cleanup.Start();
                    try
                    {
                        if (!MUXControlsTestApp.Utilities.IdleSynchronizer.DispatcherQueue.EnqueueAttempted.WaitOne(TimeSpan.FromSeconds(5)))
                        {
                            throw new Exception("Cleanup did not attempt to request application exit.");
                        }
                        if (!MUXControlsTestApp.Program.MessageLoopEnded.WaitOne(TimeSpan.FromSeconds(5)))
                        {
                            throw new Exception("The application exit callback was not dispatched.");
                        }
                        if (completed.WaitOne(0) || WEX.Logging.Interop.Log.ExitLogged)
                        {
                            throw new Exception("Cleanup reported success before the owned UI thread exited.");
                        }
                    }
                    finally
                    {
                        MUXControlsTestApp.Program.AllowThreadExit.Set();
                        if (!cleanup.Join(TimeSpan.FromSeconds(5)))
                        {
                            throw new Exception("AssemblyCleanup did not finish after UI-thread exit.");
                        }
                    }
                    if (cleanupFailure != null) { throw cleanupFailure; }
                }
                if (MUXControlsTestApp.Program.UiThread.IsAlive ||
                    !WEX.Logging.Interop.Log.ExitLogged ||
                    WEX.Logging.Interop.Log.ThreadAliveWhenExitLogged)
                {
                    throw new Exception("The clean-exit marker must follow actual UI-thread termination.");
                }
                return 0;
            }
            finally
            {
                MUXControlsTestApp.Program.AllowThreadExit.Set();
                if (!MUXControlsTestApp.Program.Queue.IsAddingCompleted)
                {
                    MUXControlsTestApp.Program.Queue.CompleteAdding();
                }
            }
        }
    }
}
'@ | Set-Content -LiteralPath $stubPath -Encoding UTF8

    & $compiler /nologo /target:exe /langversion:latest /main:FixtureTests.EntryPoint `
        "/out:$testExe" (Join-Path $PSScriptRoot 'ApiTestAssemblyHandling.cs') $stubPath
    if ($LASTEXITCODE -ne 0) { throw 'Compiling the actual assembly fixture with test dependencies failed.' }

    It 'owns the fixture worker without changing the existing MTA apartment' {
        & $testExe apartment
        $LASTEXITCODE | Should Be 0
    }

    It 'joins UI-thread termination rather than only waiting for the message loop' {
        & $testExe join
        $LASTEXITCODE | Should Be 0
    }

    It 'recognizes an already-exited app even when the dispatcher rejects enqueue' {
        & $testExe already-exited
        $LASTEXITCODE | Should Be 0
    }

    It 'still joins a shutting-down UI thread when the dispatcher rejects enqueue' {
        & $testExe rejected-enqueue
        $LASTEXITCODE | Should Be 0
    }
}
