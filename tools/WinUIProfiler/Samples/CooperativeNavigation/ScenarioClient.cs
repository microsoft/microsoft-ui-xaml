// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Diagnostics;
using System.Diagnostics.Tracing;
using System.IO.Pipes;
using System.Text;
using System.Text.Json;
using System.Text.Json.Serialization;

namespace CooperativeNavigation;

internal sealed record ScenarioRequest(int Version, Guid RunId, long Id, string Kind, int Repetition, int Iteration,
    int StepIndex, string StartingState, string InputMethod, string? Name, string? Argument);
internal sealed record WorkInterval(long StartQpc, long EndQpc);

// Sample-local implementation, not a general app automation SDK.
internal static class ScenarioClient
{
    private static readonly JsonSerializerOptions JsonOptions = new()
    {
        PropertyNamingPolicy = JsonNamingPolicy.CamelCase, UnmappedMemberHandling = JsonUnmappedMemberHandling.Disallow
    };

    internal static async Task RunAsync(string name, string nonce, Func<ScenarioRequest, Task<WorkInterval>> apply)
    {
        var runId = Guid.ParseExact(name["WinUIProfiler-Scenario-".Length..], "N");
        using var process = Process.GetCurrentProcess();
        var created = process.StartTime.ToFileTimeUtc();
        using var pipe = new NamedPipeClientStream(".", name, PipeDirection.InOut, PipeOptions.Asynchronous);
        await pipe.ConnectAsync(60000);
        using var reader = new StreamReader(pipe, new UTF8Encoding(false, true), false, 4096, leaveOpen: true);
        await using var writer = new StreamWriter(pipe, new UTF8Encoding(false), 4096, leaveOpen: true) { AutoFlush = true };
        await Reply(0, "hello", "ready");
        long lastId = 0;
        while (await reader.ReadLineAsync() is { } line)
        {
            var request = JsonSerializer.Deserialize<ScenarioRequest>(line, JsonOptions) ?? throw new IOException("Null request.");
            if (request.Version != 1 || request.RunId != runId || request.Id != lastId + 1 ||
                request.InputMethod != "cooperative") throw new IOException("Invalid scenario request identity/order/input.");
            lastId = request.Id;
            try
            {
                var interval = await apply(request);
                await Reply(request.Id, request.Kind, "completed", request.StartingState,
                    interval: request.Kind == "step" ? interval : null);
            }
            catch (Exception ex)
            {
                await Reply(request.Id, request.Kind, "failed", error: ex.Message);
                throw;
            }
            if (request.Kind == "finish") return;
        }
        throw new EndOfStreamException("The runner disconnected without finish.");

        Task Reply(long id, string kind, string status, string? startingState = null, string? error = null, WorkInterval? interval = null) =>
            writer.WriteLineAsync(JsonSerializer.Serialize(new
            {
                version = 1, runId, id, kind, status, processId = process.Id, creationTimeFileTime = created,
                nonce = kind == "hello" ? nonce : null, startingState, error,
                workStartQpc = interval?.StartQpc, workEndQpc = interval?.EndQpc,
                qpcFrequency = interval is null ? (long?)null : Stopwatch.Frequency
            }, JsonOptions));
    }
}

[EventSource(Name = "WinUIProfiler-CooperativeSample", Guid = "2c7156ab-f447-5ea7-9560-52beca9a7165")]
internal sealed class SampleEvents : EventSource
{
    internal static readonly SampleEvents Log = new();
    private SampleEvents() : base(EventSourceSettings.EtwSelfDescribingEventFormat) { }
    [Event(1, Level = EventLevel.Informational, Opcode = EventOpcode.Start, Task = (EventTask)1)]
    public void ActionStart(string CorrelationId, string Stage, string RunId, long RequestId) =>
        WriteEvent(1, CorrelationId, Stage, RunId, RequestId);
    [Event(2, Level = EventLevel.Informational, Opcode = EventOpcode.Stop, Task = (EventTask)1)]
    public void ActionStop(string CorrelationId, string Stage, string RunId, long RequestId, string Outcome) =>
        WriteEvent(2, CorrelationId, Stage, RunId, RequestId, Outcome);
}
