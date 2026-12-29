// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Diagnostics;
using System.Runtime.Versioning;
using WinUIProfiler.Engine.Target;

// Covers which process a packaged launch connects to. A command prompt stands in for the activated process, and the ones
// it starts for the app's second process. Each waits for a line of input, and ends when the input closes.
[SupportedOSPlatform("windows")]
internal static class PackagedLaunchTests
{
    private const string Wait = "set /p \"line=\"";
    private const string RunSecond = "cmd.exe /c " + Wait;
    private const string StartSecond = "start \"\" /b " + RunSecond;
    private static readonly TimeSpan LongLimit = TimeSpan.FromSeconds(30);
    private static readonly TimeSpan ShortLimit = TimeSpan.FromMilliseconds(300);

    internal static async Task RunAsync()
    {
        using (var launch = new Launch($"{Wait} & {StartSecond}"))
        {
            // As Notepad usually does, the activated process starts the second one and exits.
            var follows = launch.FollowsSecondAsync(isReady: _ => false, LongLimit);
            launch.Input.WriteLine();
            Expect(await follows, "The second process must be the target once the activated one has exited.");
        }

        using (var launch = new Launch($"{Wait} & {StartSecond}"))
        {
            Expect(await launch.FollowsSecondAsync(isReady: _ => false, LongLimit, exitFirst: true),
                "The second process must be the target when the activated one had exited before the search.");
        }

        using (var launch = new Launch(Wait))
        {
            Expect(!await launch.FollowsSecondAsync(isReady: _ => false, LongLimit, exitFirst: true),
                "The activated process must be the target when it had exited before the search without starting another.");
        }

        using (var launch = new Launch(RunSecond))
        {
            // As Notepad does when it had several windows, the activated process waits for the second one to exit.
            await launch.WaitForStartedAsync(1);
            Expect(await launch.FollowsSecondAsync(isReady: id => id != launch.Id, LongLimit),
                "The second process must be the target when WinUI is ready there, though the activated one still runs.");
            Expect(!await launch.FollowsSecondAsync(isReady: _ => true, LongLimit),
                "The activated process must be the target when WinUI is ready there.");
            Expect(!await launch.FollowsSecondAsync(isReady: _ => false, ShortLimit),
                "The activated process must be the target when WinUI is ready in neither in time.");
            Expect(!await launch.FollowsSecondAsync(isReady: id => id != launch.Id, ShortLimit, isApplication: false),
                "A second process that isn't the same application must not be the target.");
        }

        using (var launch = new Launch($"{StartSecond} & {RunSecond}"))
        {
            await launch.WaitForStartedAsync(2);
            Expect(!await launch.FollowsSecondAsync(isReady: id => id != launch.Id, ShortLimit),
                "Neither of two started processes must be the target.");
        }

        using (var launch = new Launch(Wait))
        using (var other = new Launch(Wait))
        {
            Expect(!await launch.FollowsSecondAsync(isReady: id => id == other.Id, ShortLimit),
                "A process that the activated one didn't start must not be the target.");
        }

        Console.WriteLine("Passed: a packaged launch connects to the second process an app shows its UI in, and otherwise to the activated one.");
    }

    private sealed class Launch : IDisposable
    {
        private readonly Process activated;

        public Launch(string command)
        {
            activated = Process.Start(new ProcessStartInfo(Path.Combine(Environment.SystemDirectory, "cmd.exe"), "/c " + command)
            {
                RedirectStandardInput = true,
                CreateNoWindow = true,
                UseShellExecute = false
            })!;
            Id = activated.Id;
            Input = activated.StandardInput;
        }

        public int Id { get; }
        public StreamWriter Input { get; }

        public async Task WaitForStartedAsync(int count)
        {
            var waited = Stopwatch.StartNew();
            while (CountStarted() < count)
            {
                Expect(waited.Elapsed < LongLimit, $"The activated process must start {count}.");
                await Task.Delay(20);
            }
        }

        // Whether the target is the process that the activated one started, rather than the activated one. With exitFirst,
        // the activated one has exited when the search starts.
        public async Task<bool> FollowsSecondAsync(Func<int, bool> isReady, TimeSpan limit, bool isApplication = true,
            bool exitFirst = false)
        {
            var launched = Process.GetProcessById(Id);
            if (exitFirst)
            {
                // As a launch does, open it while it still runs.
                _ = launched.SafeHandle;
                Input.WriteLine();
                await activated.WaitForExitAsync();
            }

            using var target = await PackagedLaunch.FindTargetAsync(launched, ["cmd.exe"], _ => isApplication,
                process => isReady(process.Id), limit, CancellationToken.None);
            Expect(target.Id == Id || ProcessParent.Find(target)?.ProcessId == Id,
                "The target must be the activated process or one it started.");
            return target.Id != Id;
        }

        private int CountStarted()
        {
            var processes = Process.GetProcessesByName("cmd");
            try
            {
                return processes.Count(process => ProcessParent.Find(process)?.ProcessId == Id);
            }
            finally
            {
                foreach (var process in processes)
                {
                    process.Dispose();
                }
            }
        }

        public void Dispose()
        {
            Input.Dispose();
            activated.Dispose();
        }
    }

    private static void Expect(bool condition, string message)
    {
        if (!condition) throw new InvalidOperationException(message);
    }
}
