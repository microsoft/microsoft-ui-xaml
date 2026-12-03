// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.

using System.Globalization;
using System.Text.Json;
using Microsoft.Diagnostics.Tracing;

try
{
    if (args.Length != 14)
    {
        throw new ArgumentException("Expected --trace, --pid, --scenario, --run-id, --manifest, --exit-code and --output.");
    }
    var options = new Dictionary<string, string>(StringComparer.Ordinal);
    for (var i = 0; i < args.Length; i += 2)
    {
        options.Add(args[i], args[i + 1]);
    }
    var tracePath = options["--trace"];
    var processId = int.Parse(options["--pid"], CultureInfo.InvariantCulture);
    var scenario = options["--scenario"];
    var runId = options["--run-id"];
    var exitCode = int.Parse(options["--exit-code"], CultureInfo.InvariantCulture);
    var jsonOptions = new JsonSerializerOptions { PropertyNameCaseInsensitive = true, WriteIndented = true };
    var manifest = JsonSerializer.Deserialize<PayloadManifest>(
        File.ReadAllText(options["--manifest"]), jsonOptions)
        ?? throw new InvalidDataException("The payload manifest is empty.");
    var expectedNames = scenario switch
    {
        "BrowseWorkspace" => new[] { "ExpandFolder", "CollapseFolder" },
        "LoadFolder" => ["PopulateBatch1", "PopulateBatch2", "PopulateBatch3"],
        "RefreshFolder" => ["InsertEntries", "RemoveEntries", "ReplaceEntries"],
        _ => throw new ArgumentException("Unknown TreeView scenario.")
    };
    var appProvider = Guid.Parse("c6f6a4f0-6e53-4b6b-9b61-9b9f6b6c8e21");
    var xamlProvider = Guid.Parse("531a35ab-63ce-4bcf-aa98-f88c7a89e455");
    var appEvents = new List<CapturedEvent>();
    var xamlTimes = new List<long>();
    var images = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
    var processStarts = new List<long>();
    var processExits = new List<ProcessExit>();
    double traceFrequency = 0, clockEstimate = 0, clockMilliseconds = 0;
    long? clockQpc = null;
    int eventsLost;
    using (var source = new ETWTraceEventSource(tracePath))
    {
#pragma warning disable CS0618 // The app records raw QPC values, not converted wall-clock timestamps.
        source.Kernel.ProcessStart += data =>
        {
            if (data.ProcessID == processId) { processStarts.Add(data.TimeStampQPC); }
        };
        source.Kernel.ProcessStop += data =>
        {
            if (data.ProcessID == processId) { processExits.Add(new(data.TimeStampQPC, data.ExitStatus)); }
        };
        source.Kernel.ImageLoad += data =>
        {
            if (data.ProcessID == processId) { images.Add(Path.GetFileName(data.FileName)); }
        };
        source.AllEvents += data =>
        {
            if (data.ProcessID == processId && data.ProviderGuid == xamlProvider)
            {
                xamlTimes.Add(data.TimeStampQPC);
            }

            // TraceEvent exposes converted milliseconds but not its header's QPC frequency.
            // Require two agreeing ratios, separated by at least a millisecond, to recover it.
            var milliseconds = data.TimeStampRelativeMSec;
            if (traceFrequency == 0 && milliseconds > 0)
            {
                if (clockQpc is not { } previousQpc)
                {
                    clockQpc = data.TimeStampQPC;
                    clockMilliseconds = milliseconds;
                }
                else if (Math.Abs(milliseconds - clockMilliseconds) >= 1)
                {
                    var ratio = Math.Round((data.TimeStampQPC - previousQpc) * 1000.0 /
                        (milliseconds - clockMilliseconds));
                    if (ratio is > 0 and < long.MaxValue && Math.Abs(ratio - clockEstimate) <= ratio / 1_000_000)
                    {
                        traceFrequency = ratio;
                    }
                    clockEstimate = ratio;
                    clockQpc = data.TimeStampQPC;
                    clockMilliseconds = milliseconds;
                }
            }
        };
        source.Dynamic.All += data =>
        {
            if (data.ProcessID != processId || data.ProviderGuid != appProvider) { return; }
            appEvents.Add(new(data.EventName, data.TimeStampQPC, data.ThreadID,
                data.PayloadNames.Select(name => new EventField(name, data.PayloadByName(name))).ToArray()));
        };
#pragma warning restore CS0618
        source.Process();
        eventsLost = source.EventsLost;
    }
    if (eventsLost != 0) { throw new InvalidDataException($"ETW lost {eventsLost} events."); }
    if (appEvents.Any(data => Text(data, "RunId") != runId || Text(data, "Scenario") != scenario))
    {
        throw new InvalidDataException("App events belong to another trial or scenario.");
    }
    var failure = appEvents.FirstOrDefault(data => data.Name == "Failure");
    if (failure is not null)
    {
        throw new InvalidDataException($"App failure: {Text(failure, "Message")}");
    }
    if (exitCode != 0) { throw new InvalidDataException($"The app exited with code {exitCode}."); }
    if (xamlTimes.Count == 0) { throw new InvalidDataException("No XAML framework events were recorded."); }

    CapturedEvent Single(string name)
    {
        var matches = appEvents.Where(data => data.Name == name).ToArray();
        return matches.Length == 1 ? matches[0] :
            throw new InvalidDataException($"Expected one {name} event, found {matches.Length}.");
    }

    var start = Single("ScenarioStart");
    var stop = Single("ScenarioStop");
    var frequency = Number(start, "QpcFrequency");
    var startQpc = Number(start, "StartQpc");
    var stopQpc = Number(stop, "StopQpc");
    if (Number(start, "SchemaVersion") != 1 || frequency <= 0 || stopQpc <= startQpc || !Flag(stop, "Succeeded"))
    {
        throw new InvalidDataException("The scenario did not finish correctly with valid clock metadata.");
    }
    if (traceFrequency <= 0) { throw new InvalidDataException("The trace clock could not be determined."); }
    if (Math.Abs(traceFrequency - frequency) > Math.Max(1, frequency / 1_000_000))
    {
        throw new InvalidDataException("The app and trace clocks do not match.");
    }

    var processStart = processStarts.Where(time => time <= startQpc).DefaultIfEmpty(0).Max();
    var processExit = processExits.Where(data => data.TimestampQpc >= processStart)
        .OrderBy(data => data.TimestampQpc).FirstOrDefault();
    if (processStart <= 0 || processExit is null || processExit.TimestampQpc < stopQpc ||
        processExit.ExitCode != exitCode)
    {
        throw new InvalidDataException("The ETL does not contain the expected clean process lifetime.");
    }

    var modules = new List<ModuleIdentity>();
    foreach (var expected in manifest.FrameworkModules)
    {
        var observed = appEvents.Where(data => data.Name == "FrameworkModule" &&
            Text(data, "Name").Equals(expected.Name, StringComparison.OrdinalIgnoreCase)).ToArray();
        if (observed.Length != 1) { throw new InvalidDataException($"Missing or duplicate module identity: {expected.Name}."); }
        var path = Text(observed[0], "Path");
        var hash = Text(observed[0], "Sha256");
        if (!Path.GetFullPath(path).Equals(Path.GetFullPath(expected.Path), StringComparison.OrdinalIgnoreCase) ||
            !hash.Equals(expected.Sha256, StringComparison.OrdinalIgnoreCase) || !images.Contains(expected.Name))
        {
            throw new InvalidDataException($"The loaded {expected.Name} does not match the payload and kernel image events.");
        }
        modules.Add(new(expected.Name, path, hash));
    }
    if (modules.Count != 2) { throw new InvalidDataException("Both WinUI framework modules must be verified."); }

    var starts = appEvents.Where(data => data.Name == "ActionStart").ToArray();
    var stops = appEvents.Where(data => data.Name == "ActionStop").ToArray();
    if (starts.Length != expectedNames.Length || stops.Length != expectedNames.Length)
    {
        throw new InvalidDataException("The trace is missing actions or contains duplicates.");
    }
    var actions = new List<ActionMeasurement>();
    var previousStop = startQpc;
    for (var i = 0; i < expectedNames.Length; ++i)
    {
        var begin = starts[i];
        var end = stops[i];
        var actionStart = Number(end, "StartQpc");
        var actionStop = Number(end, "StopQpc");
        var layoutStop = Number(end, "LayoutStopQpc");
        var frame = Number(end, "FrameQpc");
        var expectedRows = Number(end, "ExpectedRows");
        var actualRows = Number(end, "ActualRows");
        if (Text(begin, "ActionName") != expectedNames[i] || Text(end, "ActionName") != expectedNames[i] ||
            Number(begin, "ActionId") != i + 1 || Number(end, "ActionId") != i + 1 ||
            begin.ThreadId != end.ThreadId || begin.TimestampQpc < previousStop ||
            actionStart < begin.TimestampQpc || actionStop <= actionStart || layoutStop < actionStop ||
            frame < layoutStop || end.TimestampQpc < frame || end.TimestampQpc > stopQpc ||
            actualRows != expectedRows || !Flag(end, "OrderCorrect") || !Flag(end, "SelectionCorrect") ||
            !Flag(end, "Succeeded"))
        {
            throw new InvalidDataException($"Invalid boundaries, row order or selection for {expectedNames[i]}.");
        }
        actions.Add(new(i + 1, expectedNames[i], actionStart, actionStop, layoutStop, frame,
            expectedRows, actualRows, true,
            (actionStop - actionStart) * 1000.0 / frequency,
            (layoutStop - actionStop) * 1000.0 / frequency,
            (frame - actionStart) * 1000.0 / frequency,
            xamlTimes.Count(time => time >= actionStart && time <= frame)));
        previousStop = end.TimestampQpc;
    }
    var result = new
    {
        SchemaVersion = 1,
        Scenario = scenario,
        RunId = runId,
        ProcessId = processId,
        ProcessStartQpc = processStart,
        ProcessStopQpc = processExit.TimestampQpc,
        ProcessExitCode = exitCode,
        QpcFrequency = frequency,
        ScenarioStartQpc = startQpc,
        ScenarioStopQpc = stopQpc,
        EventsLost = eventsLost,
        XamlEventCount = xamlTimes.Count,
        Succeeded = true,
        FrameworkModules = modules,
        Actions = actions
    };
    File.WriteAllText(options["--output"], JsonSerializer.Serialize(result, jsonOptions));
    return 0;
}
catch (Exception error) when (error is not OutOfMemoryException)
{
    Console.Error.WriteLine(error.Message);
    return 1;
}

static object Value(CapturedEvent data, string name)
{
    var fields = data.Fields.Where(field => field.Name == name).ToArray();
    return fields.Length == 1 && fields[0].Value is { } value ? value :
        throw new InvalidDataException($"Event {data.Name} has a missing or duplicate {name} field.");
}

static string Text(CapturedEvent data, string name) =>
    Value(data, name) is string text && text.Length != 0 ? text :
        throw new InvalidDataException($"Event {data.Name} has an invalid {name} string.");

static long Number(CapturedEvent data, string name) => Value(data, name) switch
{
    long number => number,
    int number => number,
    uint number => number,
    ulong number when number <= long.MaxValue => (long)number,
    _ => throw new InvalidDataException($"Event {data.Name} has an invalid {name} integer.")
};

static bool Flag(CapturedEvent data, string name) =>
    Value(data, name) is bool value ? value :
        throw new InvalidDataException($"Event {data.Name} has an invalid {name} boolean.");

sealed record PayloadManifest(ModuleIdentity[] FrameworkModules);
sealed record ModuleIdentity(string Name, string Path, string Sha256);
sealed record CapturedEvent(string Name, long TimestampQpc, int ThreadId, EventField[] Fields);
sealed record EventField(string Name, object? Value);
sealed record ProcessExit(long TimestampQpc, int ExitCode);
sealed record ActionMeasurement(int Id, string Name, long StartQpc, long StopQpc, long LayoutStopQpc,
    long FrameQpc, long ExpectedRows, long ActualRows, bool Succeeded, double SynchronousMilliseconds,
    double UpdateLayoutMilliseconds, double ThroughNextRenderingCallbackMilliseconds, int FrameworkEventCount);
