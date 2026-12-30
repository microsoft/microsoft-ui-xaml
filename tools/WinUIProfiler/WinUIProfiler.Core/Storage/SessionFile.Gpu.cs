// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using System.Text.Json;
using Microsoft.Data.Sqlite;
using SQLitePCL;

namespace WinUIProfiler.Engine.Storage;

/// <summary>The views that link UI elements to the surfaces, textures and GPU allocations they showed.</summary>
public enum GpuView
{
    ElementSurfaces,
    ElementTextures,
    TextureElements,
}

/// <summary>
/// Which rows of a GPU view to read: those that match every filter given. An address is compared as the views write it,
/// 0x and 16 lowercase hex digits. TextureElements matches the element filters when one of its elements matches them
/// all; it has no surface, and ElementSurfaces has no texture.
/// </summary>
public sealed record GpuFilter(long? ElementAddress = null, long? ElementObjectId = null, long? SurfaceAddress = null,
    long? TextureAddress = null, long? TextureGraphicsObjectId = null);

/// <summary>
/// A page of a GPU view's rows in the view's order, each with its values in the order of Columns (TextureElements'
/// Elements as a JSON array), and the number of rows that match the filter. TemporaryViews is true when the file was
/// written before the views were added, so the read created them as TEMP views: the SQL it reported then runs only on a
/// connection that has them.
/// </summary>
public sealed record GpuRows(SessionFileInfo Session, GpuView View, IReadOnlyList<string> Columns,
    IReadOnlyList<IReadOnlyList<object?>> Rows, long Total, bool TemporaryViews);

public static partial class SessionFile
{
    /// <summary>
    /// Reads a page of a GPU view's rows; a count of 0 reads them all. Cancelling throws OperationCanceledException, also
    /// while a statement runs.
    /// </summary>
    public static GpuRows ReadGpu(string path, GpuView view, GpuFilter? filter = null, int offset = 0, int count = 0,
        CancellationToken cancellationToken = default)
    {
        if (!Enum.IsDefined(view))
        {
            throw new ArgumentOutOfRangeException(nameof(view), view, "Not a GPU view.");
        }

        ArgumentOutOfRangeException.ThrowIfNegative(offset);
        ArgumentOutOfRangeException.ThrowIfNegative(count);
        var (where, parameters) = GpuWhere(view, filter ?? new());
        cancellationToken.ThrowIfCancellationRequested();
        using var connection = Open(path);
        var created = EnsureGpuViews(connection);
        using var transaction = connection.BeginTransaction(deferred: true);

        // A view's statement does all its work before its first row, so a check per row comes too late: SQLite asks every
        // 1000 instructions whether to go on, and cancelling interrupts the statement it runs, the count of a page past the
        // last row too. SQLite calls the handler from native code, where an exception would end the process, so it only
        // reads the token.
        raw.sqlite3_progress_handler(connection.Handle, 1000, _ => cancellationToken.IsCancellationRequested ? 1 : 0, null);
        try
        {
            var (info, _, _) = ReadSession(connection, transaction);
            var name = view.ToString();
            if (!HasView(connection, transaction, name))
            {
                throw new InvalidDataException($"'{path}' was written before WinUI Profiler recorded graphics objects, so " +
                    $"it has no {name} view. Record it again.");
            }

            var columns = new List<string>();
            var rows = new List<IReadOnlyList<object?>>();
            long total = 0;

            // The count is written in, not bound: SQLite plans with a LIMIT's value, so binding one compiles the statement
            // again at its first step, a compile the progress handler rarely gets to interrupt.
            var limit = count == 0 ? "-1" : count.ToString(CultureInfo.InvariantCulture);
            using (var command = Command(connection, transaction, $"""
                SELECT *, COUNT(*) OVER () AS TotalRows FROM {name}{where}
                ORDER BY {GpuOrder(view)} LIMIT {limit} OFFSET $offset
                """, [.. parameters, ("$offset", offset)]))
            {
                using var reader = command.ExecuteReader();
                var fields = reader.FieldCount - 1;
                for (var field = 0; field < fields; field++)
                {
                    columns.Add(reader.GetName(field));
                }

                var elements = view == GpuView.TextureElements ? columns.IndexOf("Elements") : -1;
                while (reader.Read())
                {
                    cancellationToken.ThrowIfCancellationRequested();
                    var row = new object?[fields];
                    for (var field = 0; field < fields; field++)
                    {
                        row[field] = reader.IsDBNull(field) ? null
                            : field == elements ? ParseJson(reader.GetString(field))
                            : reader.GetValue(field);
                    }

                    rows.Add(row);
                    total = reader.GetInt64(fields);
                }

                SessionQueries.Report(command, rows.Count);
            }

            // A page past the last row has no row to give the total.
            if (rows.Count == 0 && offset > 0)
            {
                using var command = Command(connection, transaction, $"SELECT COUNT(*) FROM {name}{where}", [.. parameters]);
                total = command.ExecuteScalar() is long value ? value : 0;
                SessionQueries.Report(command, 1);
            }

            // A cancel since SQLite last asked would otherwise return the page.
            cancellationToken.ThrowIfCancellationRequested();
            return new(info, view, columns, rows, total, created.Count > 0);
        }
        catch (SqliteException error) when (error.SqliteErrorCode == raw.SQLITE_INTERRUPT &&
            cancellationToken.IsCancellationRequested)
        {
            throw new OperationCanceledException("The operation was canceled.", error, cancellationToken);
        }
        finally
        {
            raw.sqlite3_progress_handler(connection.Handle, 0, null, null);
        }
    }

    /// <summary>
    /// Gives a file written before the GPU views were added those views, as TEMP views that last as long as the
    /// connection. The texture views also need the graphics objects' tables, which an older file can lack; they're then
    /// left out. Returns the views created.
    /// </summary>
    internal static IReadOnlyList<string> EnsureGpuViews(SqliteConnection connection)
    {
        var created = new List<string>();
        bool? launcher = null;
        string[]? missing = null;
        foreach (var (name, sql) in SessionSchema.GpuViews)
        {
            if (HasView(connection, null, name) ||
                name != nameof(GpuView.ElementSurfaces) && !HasTable(connection, "GraphicsLinks"))
            {
                continue;
            }

            // Files written before EventTypes.Launcher was added have no launcher events, and those written before
            // SessionInfo.ProcessStartQpc or TraceStartQpc was added don't have a recorded trace's process start or its own.
            launcher ??= HasColumn(connection, null, "EventTypes", "Launcher");
            missing ??= [.. new[] { "ProcessStartQpc", "TraceStartQpc" }.Where(column => !HasColumn(connection, null, "SessionInfo", column))];
            var text = "CREATE TEMP VIEW" + sql["CREATE VIEW".Length..];
            text = launcher.Value ? text : text.Replace("NOT t.Launcher", "NOT 0", StringComparison.Ordinal);
            Sql.Execute(connection, missing.Aggregate(text, (current, column) => current.Replace($"s.{column}", "NULL", StringComparison.Ordinal)));
            created.Add(name);
        }

        return created;
    }

    private static bool HasView(SqliteConnection connection, SqliteTransaction? transaction, string name) =>
        Sql.Scalar(connection, """
            SELECT (SELECT COUNT(*) FROM sqlite_master WHERE type = 'view' AND name = $name)
                + (SELECT COUNT(*) FROM sqlite_temp_master WHERE type = 'view' AND name = $name)
            """, transaction, ("$name", name)) > 0;

    private static bool HasTable(SqliteConnection connection, string name) =>
        Sql.Scalar(connection, "SELECT COUNT(*) FROM sqlite_master WHERE type = 'table' AND name = $name", null,
            ("$name", name)) > 0;

    private static (string Where, List<(string Name, object? Value)> Parameters) GpuWhere(GpuView view, GpuFilter filter)
    {
        if (view == GpuView.TextureElements && filter.SurfaceAddress is not null)
        {
            throw new ArgumentException("TextureElements has no surface; filter ElementTextures by surface instead.",
                nameof(filter));
        }

        if (view == GpuView.ElementSurfaces && (filter.TextureAddress is not null || filter.TextureGraphicsObjectId is not null))
        {
            throw new ArgumentException("ElementSurfaces has no texture; filter ElementTextures or TextureElements by " +
                "texture instead.", nameof(filter));
        }

        var conditions = new List<string>();
        var parameters = new List<(string Name, object? Value)>();
        void Add(string condition, string name, object value)
        {
            conditions.Add(condition);
            parameters.Add((name, value));
        }

        // The element filters must match the same element: a row's in the other views, one of its elements' in
        // TextureElements.
        var perElement = view == GpuView.TextureElements;
        var element = new List<string>();
        if (filter.ElementAddress is { } address)
        {
            element.Add(perElement ? "json_extract(value, '$.ElementId') = $element" : "ElementId = $element");
            parameters.Add(("$element", Hex(address)));
        }

        if (filter.ElementObjectId is { } objectId)
        {
            element.Add(perElement ? "json_extract(value, '$.ElementObjectId') = $object" : "ElementObjectId = $object");
            parameters.Add(("$object", objectId));
        }

        if (element.Count > 0)
        {
            var all = string.Join(" AND ", element);
            conditions.Add(perElement ? $"EXISTS (SELECT 1 FROM json_each(Elements) WHERE {all})" : all);
        }

        if (filter.SurfaceAddress is { } surface)
        {
            Add("SurfaceId = $surface", "$surface", Hex(surface));
        }

        if (filter.TextureAddress is { } texture)
        {
            Add("TextureHandle = $texture", "$texture", Hex(texture));
        }

        if (filter.TextureGraphicsObjectId is { } resource)
        {
            Add("TextureGraphicsObjectId = $resource", "$resource", resource);
        }

        return (conditions.Count == 0 ? "" : " WHERE " + string.Join(" AND ", conditions), parameters);
    }

    // Each order ends with the columns that tell rows apart, so pages don't overlap.
    private static string GpuOrder(GpuView view) => view switch
    {
        GpuView.ElementSurfaces => "StartQpc, BindingSeq",
        GpuView.ElementTextures => "ObservationQpc, ObservationSeq, BindingSeq, DeviceAllocationId, AdapterAllocationId",
        _ => "ElementCount DESC, TextureGraphicsObjectId, TextureHandle",
    };

    private static string Hex(long value) => string.Create(CultureInfo.InvariantCulture, $"0x{value:x16}");

    private static JsonElement ParseJson(string text)
    {
        using var document = JsonDocument.Parse(text);
        return document.RootElement.Clone();
    }
}
