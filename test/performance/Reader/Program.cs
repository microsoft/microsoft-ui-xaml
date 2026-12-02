// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.

using System.Globalization;
using System.Text.Json;
using Microsoft.Diagnostics.Tracing;
using WinUIProfiler.Engine.Events;
using WinUIProfiler.Engine.Ingestion;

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
    var provider = new MarkerProvider("TreeViewPerfApp", Guid.Parse("c6f6a4f0-6e53-4b6b-9b61-9b9f6b6c8e21"));
    var appEvents = new List<ProfilerEvent>();
    var xamlTimes = new List<long>();
    var images = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
    var read = OfflineEtlSource.Read(tracePath, processId, [new(provider)], data =>
    {
        if (data.ProviderId == provider.Id)
        {
            if (Text(data, "RunId") != runId || Text(data, "Scenario") != scenario)
            {
                throw new InvalidDataException("App events belong to another trial or scenario.");
            }
            appEvents.Add(data);
        }
        else if (data.Provider == XamlProvider.Xaml)
        {
            xamlTimes.Add(data.TimestampQpc);
        }
        else if (data.Provider == XamlProvider.KernelImage)
        {
            images.Add(Path.GetFileName(Text(data, "ImageName")));
        }
    }, dllEvents: true);
    if (read.EventsLost != 0) { throw new InvalidDataException($"ETW lost {read.EventsLost} events."); }
    var failure = appEvents.FirstOrDefault(data => data.Name == "Failure");
    if (failure is not null)
    {
        throw new InvalidDataException($"App failure: {Text(failure, "Message")}");
    }
    if (exitCode != 0) { throw new InvalidDataException($"The app exited with code {exitCode}."); }
    if (xamlTimes.Count == 0) { throw new InvalidDataException("No XAML framework events were recorded."); }

    ProfilerEvent Single(string name)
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
    var traceFrequency = OfflineEtlSource.ReadQpcFrequency(tracePath)
        ?? throw new InvalidDataException("The trace clock could not be determined.");
    if (Math.Abs(traceFrequency - frequency) > Math.Max(1, frequency / 1_000_000))
    {
        throw new InvalidDataException("The app and trace clocks do not match.");
    }

    long processStart = 0, processStop = 0;
    int? recordedExitCode = null;
    using (var source = new ETWTraceEventSource(tracePath))
    {
#pragma warning disable CS0618
        source.Kernel.ProcessStart += data =>
        {
            if (data.ProcessID == processId && data.TimeStampQPC <= startQpc)
            {
                processStart = data.TimeStampQPC;
            }
        };
        source.Kernel.ProcessStop += data =>
        {
            if (data.ProcessID == processId && data.TimeStampQPC >= stopQpc)
            {
                processStop = data.TimeStampQPC;
                recordedExitCode = data.ExitStatus;
            }
        };
#pragma warning restore CS0618
        source.Process();
        if (source.EventsLost != 0) { throw new InvalidDataException("Kernel event loss was reported."); }
    }
    if (processStart <= 0 || processStop < stopQpc || processStart > startQpc || recordedExitCode != exitCode)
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
        ProcessStopQpc = processStop,
        ProcessExitCode = exitCode,
        QpcFrequency = frequency,
        ScenarioStartQpc = startQpc,
        ScenarioStopQpc = stopQpc,
        EventsLost = read.EventsLost,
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

static object Value(ProfilerEvent data, string name)
{
    var fields = data.Fields.Where(field => field.Name == name).ToArray();
    return fields.Length == 1 && fields[0].Value is { } value ? value :
        throw new InvalidDataException($"Event {data.Name} has a missing or duplicate {name} field.");
}

static string Text(ProfilerEvent data, string name) =>
    Value(data, name) is string text && text.Length != 0 ? text :
        throw new InvalidDataException($"Event {data.Name} has an invalid {name} string.");

static long Number(ProfilerEvent data, string name) => Value(data, name) switch
{
    long number => number,
    int number => number,
    uint number => number,
    ulong number when number <= long.MaxValue => (long)number,
    _ => throw new InvalidDataException($"Event {data.Name} has an invalid {name} integer.")
};

static bool Flag(ProfilerEvent data, string name) =>
    Value(data, name) is bool value ? value :
        throw new InvalidDataException($"Event {data.Name} has an invalid {name} boolean.");

sealed record PayloadManifest(ModuleIdentity[] FrameworkModules);
sealed record ModuleIdentity(string Name, string Path, string Sha256);
sealed record ActionMeasurement(int Id, string Name, long StartQpc, long StopQpc, long LayoutStopQpc,
    long FrameQpc, long ExpectedRows, long ActualRows, bool Succeeded, double SynchronousMilliseconds,
    double UpdateLayoutMilliseconds, double ThroughNextRenderingCallbackMilliseconds, int FrameworkEventCount);
