// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Text.Json;
using WinUIProfiler.Engine.Metrics;

namespace WinUIProfiler.Engine.Storage;

// Payload version 1 defines these five names independently of ProcessMetric's enum ordinals.
// Changing the recorded metric set requires an explicit payload version, not a session schema change.
internal static class MetricPayload
{
    private sealed record Payload(int Version, StoredValue[] Values);
    private sealed record StoredValue(string Metric, double? Value, string Source, string? UnavailableReason);
    private sealed record LegacyValue(int Metric, double? Value, string Source, string? UnavailableReason);

    internal static string Encode(IReadOnlyList<MetricValue> values) =>
        JsonSerializer.Serialize(new Payload(1, values.Select(value =>
            new StoredValue(Name(value.Metric), value.Value, value.Source, value.UnavailableReason)).ToArray()));

    internal static MetricValue[] Decode(string text)
    {
        using var document = JsonDocument.Parse(text);
        // Recordings from this feature's initial preview wrote an unversioned ordinal array. Freeze its mapping
        // here rather than letting an enum reorder reinterpret existing files.
        if (document.RootElement.ValueKind == JsonValueKind.Array)
        {
            var legacy = document.Deserialize<LegacyValue[]>()
                ?? throw new InvalidDataException("A saved metric reading has no values.");
            if (legacy.Any(value => value is null))
                throw new InvalidDataException("A saved metric reading contains a null value.");
            return legacy.Select(value => new MetricValue(value.Metric switch
            {
                0 => ProcessMetric.Cpu, 1 => ProcessMetric.Gpu, 2 => ProcessMetric.WorkingSet,
                3 => ProcessMetric.PrivateWorkingSet, 4 => ProcessMetric.PrivateCommit,
                _ => throw new InvalidDataException("An initial-preview metric ordinal is unknown.")
            }, value.Value, value.Source, value.UnavailableReason)).ToArray();
        }

        var payload = document.Deserialize<Payload>()
            ?? throw new InvalidDataException("A saved metric reading has no payload.");
        if (payload.Version != 1)
            throw new InvalidDataException($"Unsupported process metric payload version: {payload.Version}.");
        if (payload.Values is null || payload.Values.Any(value => value is null))
            throw new InvalidDataException("A saved metric reading has no values.");
        return payload.Values.Select(value => new MetricValue(value.Metric switch
        {
            "Cpu" => ProcessMetric.Cpu, "Gpu" => ProcessMetric.Gpu, "WorkingSet" => ProcessMetric.WorkingSet,
            "PrivateWorkingSet" => ProcessMetric.PrivateWorkingSet, "PrivateCommit" => ProcessMetric.PrivateCommit,
            _ => throw new InvalidDataException($"An unknown metric name was stored in payload version 1: {value.Metric}.")
        }, value.Value, value.Source, value.UnavailableReason)).ToArray();
    }

    private static string Name(ProcessMetric metric) => metric switch
    {
        ProcessMetric.Cpu => "Cpu", ProcessMetric.Gpu => "Gpu", ProcessMetric.WorkingSet => "WorkingSet",
        ProcessMetric.PrivateWorkingSet => "PrivateWorkingSet", ProcessMetric.PrivateCommit => "PrivateCommit",
        _ => throw new ArgumentOutOfRangeException(nameof(metric))
    };
}
