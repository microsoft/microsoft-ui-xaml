// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using System.Text.Json;
using WinUIProfiler.Engine.Storage;

namespace WinUIProfiler.Cli;

internal static partial class CliApplication
{
    private static int Gpu(string[] args, TextWriter output, TextWriter error, CancellationToken token)
    {
        if (args is [_, "--help"])
        {
            output.WriteLine(Usage);
            return 0;
        }

        CommandArguments options;
        string path;
        GpuView view;
        GpuFilter filter;
        int offset;
        int count;
        try
        {
            options = CommandArguments.Parse(args.Skip(1),
                ["--view", "--element", "--object", "--surface", "--texture", "--texture-object", "--offset", "--count"],
                ["--json"]);
            options.RequirePositionals(1);
            path = Path.GetFullPath(options.Positionals[0]);
            if (!path.EndsWith(".sqlite", StringComparison.OrdinalIgnoreCase))
                throw new ArgumentException("gpu reads a session file (.sqlite); use 'record' to import an ETL.");
            view = options.Get("--view") is { } selected
                ? Enum.GetValues<GpuView>().Select(value => (GpuView?)value)
                    .FirstOrDefault(value => value.ToString()!.Equals(selected, StringComparison.OrdinalIgnoreCase))
                    ?? throw new ArgumentException("--view must be ElementTextures, ElementSurfaces or TextureElements.")
                : GpuView.ElementTextures;
            filter = new GpuFilter(GpuAddress(options, "--element"), PositiveLong(options, "--object"),
                GpuAddress(options, "--surface"), GpuAddress(options, "--texture"), PositiveLong(options, "--texture-object"));
            if (view == GpuView.TextureElements && filter.SurfaceAddress is not null)
                throw new ArgumentException("--surface doesn't apply to the TextureElements view; filter ElementTextures by surface.");
            if (view == GpuView.ElementSurfaces && (filter.TextureAddress ?? filter.TextureGraphicsObjectId) is not null)
                throw new ArgumentException(
                    "--texture and --texture-object don't apply to the ElementSurfaces view; use ElementTextures or TextureElements.");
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
            var result = SessionFile.ReadGpu(path, view, filter, offset, count, token);
            var returned = result.Rows.Count;
            var notes = GpuNotes(result, filter);
            if (options.Has("--json"))
            {
                WriteJson(new
                {
                    result.Session,
                    View = view,
                    Offset = offset,
                    Returned = returned,
                    result.Total,
                    NextOffset = offset + returned < result.Total ? (long?)offset + returned : null,
                    result.TemporaryViews,
                    result.Columns,
                    Rows = result.Rows.Select(values => GpuRow(result.Columns, values)),
                    Notes = notes
                }, output);
            }
            else
            {
                foreach (var note in notes) output.WriteLine(note);
                output.WriteLine(string.Join('\t', result.Columns));
                foreach (var values in result.Rows)
                {
                    token.ThrowIfCancellationRequested();
                    output.WriteLine(string.Join('\t', values.Select(GpuText)));
                }
                output.WriteLine(string.Create(CultureInfo.InvariantCulture, $"{returned} of {result.Total} {view} rows, from offset {offset}."));
            }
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

    private static long? GpuAddress(CommandArguments options, string name) =>
        options.Get(name) is not { } text ? null
            : ParseAddress(text.Trim()) ?? throw new ArgumentException($"{name} must be an address, in hex with 0x or as a decimal number.");

    private static Dictionary<string, object?> GpuRow(IReadOnlyList<string> columns, IReadOnlyList<object?> values)
    {
        var row = new Dictionary<string, object?>(columns.Count, StringComparer.Ordinal);
        for (var index = 0; index < columns.Count; index++) row[columns[index]] = values[index];
        return row;
    }

    private static string GpuText(object? value) => value switch
    {
        null => "",
        JsonElement json => json.GetRawText(),
        double number => number.ToString("0.###", CultureInfo.InvariantCulture),
        IFormattable formattable => formattable.ToString(null, CultureInfo.InvariantCulture),
        _ => value.ToString() ?? ""
    };

    private static List<string> GpuNotes(GpuRows result, GpuFilter filter)
    {
        var notes = new List<string>();
        if (result.TemporaryViews)
        {
            notes.Add("The file predates the GPU views, so this read created them as TEMP views; another SQLite reader must " +
                "create them first (see the README).");
        }

        if (result.View != GpuView.ElementSurfaces)
        {
            notes.Add("AllocationBytes is the texture's adapter allocation, shared by every element linked to the texture: " +
                "never add it up per element. TextureElements adds each allocation once, at its largest size, and caps " +
                "the total at 2^63-1.");
        }

        if (result.Total == 0 && filter == new GpuFilter())
        {
            notes.Add(result.View == GpuView.ElementSurfaces
                ? "No VisualSurfaceChanged event bound a visual to a surface; the XAML-Profiler provider writes it."
                : "No DCompSurfaceTextureObserved update linked a texture to a bound surface; WinUI writes these only at the " +
                    "XAML-Profiler provider's verbose level.");
        }

        return notes;
    }
}
