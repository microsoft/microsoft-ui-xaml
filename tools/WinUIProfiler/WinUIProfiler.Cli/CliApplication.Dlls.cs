// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using WinUIProfiler.Engine.Storage;

namespace WinUIProfiler.Cli;

internal static partial class CliApplication
{
    private static int Dlls(string[] args, TextWriter output, TextWriter error, CancellationToken token)
    {
        if (args is [_, "--help"])
        {
            output.WriteLine(Usage);
            return 0;
        }

        CommandArguments options;
        string path;
        SessionTimeRange range;
        DllLoadOrder order;
        int offset;
        int count;
        try
        {
            options = CommandArguments.Parse(args.Skip(1),
                ["--from-ms", "--to-ms", "--filter", "--sort", "--offset", "--count"], ["--json"]);
            options.RequirePositionals(1);
            path = Path.GetFullPath(options.Positionals[0]);
            if (!path.EndsWith(".sqlite", StringComparison.OrdinalIgnoreCase))
                throw new ArgumentException("dlls reads a session file (.sqlite); use 'record' to import an ETL.");
            range = options.TimeRange();
            order = options.Get("--sort") switch
            {
                null or "time" => DllLoadOrder.Time,
                "faults" => DllLoadOrder.Faults,
                _ => throw new ArgumentException("--sort must be time or faults.")
            };
            offset = options.Integer("--offset", 0);
            count = options.Integer("--count", DefaultDumpLimit);
        }
        catch (ArgumentException exception)
        {
            error.WriteLine(exception.Message);
            error.WriteLine(Usage);
            return 2;
        }

        try
        {
            token.ThrowIfCancellationRequested();
            var page = SessionFile.ReadDllLoads(path, range, options.Get("--filter"), order, offset, count);
            var returned = page.Loads.Count;
            var note = DllsNote(page);
            if (options.Has("--json"))
            {
                WriteJson(new
                {
                    page.Session,
                    page.Recorded,
                    page.Session.HardFaultsRecorded,
                    Note = note,
                    Offset = offset,
                    Returned = returned,
                    page.Total,
                    NextOffset = offset + returned < page.Total && returned > 0 ? (long?)offset + returned : null,
                    Dlls = page.Loads.Select(load => new
                    {
                        Path = load.DllPath,
                        LoadMilliseconds = load.LoadTimeMilliseconds,
                        HardFaults = load.FaultCount
                    })
                }, output);
                return 0;
            }

            if (note is not null) output.WriteLine(note);
            if (!page.Recorded) return 0;
            if (!page.Session.HardFaultsRecorded) output.WriteLine("The recording has no hard page faults.");
            output.WriteLine("LoadMilliseconds\tHardFaults\tPath");
            foreach (var load in page.Loads)
            {
                output.WriteLine(string.Create(CultureInfo.InvariantCulture,
                    $"{Milliseconds(load.LoadTimeMilliseconds)}\t{load.FaultCount}\t{load.DllPath}"));
            }
            output.WriteLine(string.Create(CultureInfo.InvariantCulture, $"{returned} of {page.Total} DLL loads, from offset {offset}."));
            return 0;
        }
        catch (OperationCanceledException)
        {
            error.WriteLine("Cancelled.");
            return 4;
        }
        catch (Exception exception) when (exception is IOException or InvalidDataException or UnauthorizedAccessException or
            Microsoft.Data.Sqlite.SqliteException or InvalidOperationException)
        {
            error.WriteLine($"Could not query '{path}': {exception.Message}");
            return 3;
        }
    }

    // What the list doesn't tell: why it's empty, or which loads it can't have.
    private static string? DllsNote(DllLoadPage page)
    {
        if (page.Outdated) return "The file predates DLL load recording. Record it again.";
        if (!page.Recorded) return "The recording has no image load events, so the DLLs the process loaded aren't known.";

        var notes = new List<string>();
        if (page.Session.Attached || page.Session is { Coverage: SessionCoverage.Trace, ProcessStartMilliseconds: null })
        {
            notes.Add("DLLs the process loaded before the recording started aren't listed.");
        }
        if (page.Session.CompleteFromSeq is not null)
        {
            notes.Add("The oldest events were deleted to stay within the file's size limit, so earlier DLL loads are missing.");
        }
        return notes.Count == 0 ? null : string.Join(' ', notes);
    }
}
