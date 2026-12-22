// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Collections.ObjectModel;
using System.Diagnostics;
using System.Globalization;
using Microsoft.Data.Sqlite;
using Microsoft.UI.Dispatching;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using WinUIProfiler.App.ViewModels;
using WinUIProfiler.Engine.Storage;

namespace WinUIProfiler.App.Views;

public sealed record ActiveStoryboardRow(StoryboardState Source, string Storyboard, string Parent, string ActiveSince,
    string ActiveFor, string LastObserved, string Children, string Independent, string Omitted);

public sealed record AnimationTimelineRow(ulong TimelineId, string Timeline, string Kind, string LastOperation, string Omitted);

public sealed record AnimationRecordRow(long Sequence, string Time, string Source, string Operation, string State);

// The storyboards running now, from the runtime's animation bookkeeping (the ActiveStoryboards view).
public sealed partial class AnimationsView : UserControl
{
    // Room for the summary and a few rows of each list.
    private const double MinimumContentHeight = 640;
    private static readonly TimeSpan PollInterval = TimeSpan.FromSeconds(2);

    private readonly Microsoft.Windows.ApplicationModel.Resources.ResourceLoader strings = new();
    private readonly DispatcherQueueTimer timer;
    // Each list keeps one collection, updated in place, so a refresh doesn't reset its scroll position.
    private readonly ObservableCollection<ActiveStoryboardRow> activeRows = [];
    private readonly ObservableCollection<AnimationTimelineRow> timelineRows = [];
    private readonly ObservableCollection<AnimationRecordRow> historyRows = [];
    private SessionSource? source;
    private string? path;
    private ActiveAnimationsReport? displayed;
    private (ulong Id, IReadOnlyList<AnimationTimeline> Timelines, IReadOnlyList<AnimationRecord> Records)? displayedDetails;
    private int revision;
    private bool loaded;
    private bool reading;
    private bool readAgain;
    private ulong? selectedStoryboard;

    public AnimationsView()
    {
        InitializeComponent();
        ActiveList.ItemsSource = activeRows;
        TimelineList.ItemsSource = timelineRows;
        HistoryList.ItemsSource = historyRows;
        timer = DispatcherQueue.CreateTimer();
        timer.Interval = PollInterval;
        // A poll that finds a read running is dropped rather than queued, so the recording gets idle time to checkpoint.
        timer.Tick += (_, _) =>
        {
            if (!reading) _ = RefreshAsync();
        };
        Loaded += (_, _) =>
        {
            loaded = true;
            Update();
        };
        Unloaded += (_, _) =>
        {
            loaded = false;
            timer.Stop();
        };
    }

    internal void SetSource(SessionSource value)
    {
        if (source is not null) source.Changed -= SourceChanged;
        source = value;
        source.Changed += SourceChanged;
        Update();
    }

    private void SourceChanged(object? sender, EventArgs args) => Update();

    private void Scroller_SizeChanged(object sender, SizeChangedEventArgs args) =>
        Root.Height = Math.Max(args.NewSize.Height, MinimumContentHeight);

    private void Update()
    {
        if (path != source?.Path)
        {
            path = source?.Path;
            revision++;
            displayed = null;
            displayedDetails = null;
            selectedStoryboard = null;
            Clear();
        }

        if (!loaded) return;
        if (source?.Live is true)
        {
            if (!timer.IsRunning) timer.Start();
        }
        else
        {
            timer.Stop();
        }

        if (path is null) Status.Text = strings.GetString("AnimationsNoSession");
        else _ = RefreshAsync();
    }

    private void Clear()
    {
        Status.Text = "";
        Summary.Text = "";
        ActiveHeader.Text = "";
        TimelinesHeader.Text = strings.GetString("AnimationsTimelinesHeader");
        HistoryHeader.Text = strings.GetString("AnimationsHistoryHeader");
        activeRows.Clear();
        timelineRows.Clear();
        historyRows.Clear();
        ReadError.IsOpen = false;
    }

    private async Task RefreshAsync()
    {
        if (!loaded || path is not { } file) return;
        if (reading)
        {
            readAgain = true;
            return;
        }

        reading = true;
        var current = revision;
        var selected = selectedStoryboard;
        var started = Stopwatch.GetTimestamp();
        try
        {
            var (report, details) = await Task.Run(() =>
            {
                // One snapshot, so a Stop the recording commits meanwhile can't show in only some panes.
                var snapshot = SessionFile.ReadAnimationSnapshot(file, selected);
                (ulong, IReadOnlyList<AnimationTimeline>, IReadOnlyList<AnimationRecord>)? details = selected is { } id
                    ? (id, snapshot.Timelines[id], snapshot.Records)
                    : null;
                return (snapshot.Report, details);
            });
            if (current != revision) return;
            ReadError.IsOpen = false;
            if (displayed is null || !SameReport(displayed, report)) Show(report);
            displayed = report;
            if (selected == selectedStoryboard && details is { } shown && !SameDetails(displayedDetails, shown))
            {
                ShowDetails(shown);
            }
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or SqliteException or InvalidDataException)
        {
            if (current != revision) return;
            ReadError.Message = error.Message;
            ReadError.IsOpen = true;
        }
        finally
        {
            reading = false;
            // A live read holds a snapshot that keeps the recording from checkpointing its write-ahead log, so the next
            // poll waits at least as long as this read took.
            var elapsed = Stopwatch.GetElapsedTime(started);
            timer.Interval = elapsed > PollInterval ? elapsed : PollInterval;
            if (readAgain || selected != selectedStoryboard)
            {
                readAgain = false;
                _ = RefreshAsync();
            }
        }
    }

    private static bool SameReport(ActiveAnimationsReport a, ActiveAnimationsReport b) =>
        a with { Session = b.Session, Active = b.Active } == b && a.Active.SequenceEqual(b.Active);

    private static bool SameDetails(
        (ulong Id, IReadOnlyList<AnimationTimeline> Timelines, IReadOnlyList<AnimationRecord> Records)? a,
        (ulong Id, IReadOnlyList<AnimationTimeline> Timelines, IReadOnlyList<AnimationRecord> Records) b) =>
        a is { } value && value.Id == b.Id && value.Timelines.SequenceEqual(b.Timelines) && value.Records.SequenceEqual(b.Records);

    private void Show(ActiveAnimationsReport report)
    {
        Status.Text = report.Storyboards == 0 && report.Timelines == 0 ? strings.GetString("AnimationsNoRecords") : "";
        Summary.Text = string.Format(CultureInfo.CurrentCulture, strings.GetString("AnimationsSummary"), report.Active.Count,
            report.Storyboards, Ms(report.EndMs), report.DestroyedWhileActive, report.Timelines, report.OmittedEvents,
            report.UnconfirmedStoryboards);
        ActiveHeader.Text = string.Format(CultureInfo.CurrentCulture, strings.GetString("AnimationsActiveHeader"),
            report.Active.Count);

        var names = report.Active.ToDictionary(row => row.StoryboardId, row => row.Label);
        var unconfirmed = strings.GetString("AnimationsUnconfirmed");
        var rows = report.Active.Select(row => new ActiveStoryboardRow(row,
            string.Create(CultureInfo.CurrentCulture,
                $"{row.Label} (#{row.StoryboardId}, {strings.GetString("AnimationsRun")} {row.Run}{(row.Unconfirmed ? ", " + unconfirmed : "")})"),
            row.ParentTimelineId is not { } parent ? "-" : names.GetValueOrDefault(parent, $"#{parent}"),
            Ms(row.ActiveSinceMs), Seconds(row.ActiveForMs),
            row.SinceObservedMs is { } since
                ? string.Format(CultureInfo.CurrentCulture, strings.GetString("AnimationsAgo"), Seconds(since))
                : "-",
            row.ChildCount?.ToString(CultureInfo.CurrentCulture) ?? "-",
            row.HasIndependentAnimation is { } independent ? strings.GetString(independent ? "AnimationsYes" : "AnimationsNo") : "-",
            row.OmittedEvents.ToString("N0", CultureInfo.CurrentCulture))).ToArray();
        Sync(activeRows, rows, row => row.Source.StoryboardId);
        // Replacing the selected row clears the selection; select it again (SelectionChanged ignores the same storyboard).
        if (selectedStoryboard is { } id && activeRows.FirstOrDefault(row => row.Source.StoryboardId == id) is { } selected &&
            !ReferenceEquals(ActiveList.SelectedItem, selected))
        {
            ActiveList.SelectedItem = selected;
        }
    }

    private void ShowDetails((ulong Id, IReadOnlyList<AnimationTimeline> Timelines, IReadOnlyList<AnimationRecord> Records) details)
    {
        if (displayedDetails?.Id != details.Id)
        {
            // Another storyboard's details start at the top.
            timelineRows.Clear();
            historyRows.Clear();
        }
        displayedDetails = details;
        var label = displayed?.Active.FirstOrDefault(row => row.StoryboardId == details.Id)?.Label ?? $"#{details.Id}";
        TimelinesHeader.Text = string.Format(CultureInfo.CurrentCulture, strings.GetString("AnimationsTimelinesFor"), label);
        HistoryHeader.Text = string.Format(CultureInfo.CurrentCulture, strings.GetString("AnimationsHistoryFor"), label);
        var earlier = strings.GetString("AnimationsEarlierRun");
        Sync(timelineRows, details.Timelines.Select(row => new AnimationTimelineRow(row.TimelineId,
            string.Create(CultureInfo.CurrentCulture,
                $"{row.Label} (#{row.TimelineId}{(row.InCurrentRun ? "" : ", " + earlier)})"),
            row.AnimationKind ?? "-",
            string.Create(CultureInfo.CurrentCulture, $"{row.LastOperation} at {Ms(row.LastMs)}"),
            row.OmittedEvents.ToString("N0", CultureInfo.CurrentCulture))).ToArray(), row => row.TimelineId);
        // The latest records, by sequence: new ones are appended and those past the read's limit leave from the top.
        Sync(historyRows, details.Records.Select(row => new AnimationRecordRow(row.Sequence, Ms(row.Milliseconds),
            row.Source, row.Operation ?? "-", row.State ?? "-")).ToArray(), row => row.Sequence);
    }

    // Updates rows in place to match next, matching rows by key: an unchanged row is left alone, so the list keeps its scroll
    // position, a changed one is replaced, and the others are inserted, moved or removed.
    private static void Sync<T, TKey>(ObservableCollection<T> rows, IReadOnlyList<T> next, Func<T, TKey> key)
        where TKey : notnull
    {
        var keys = next.Select(key).ToHashSet();
        for (var index = rows.Count - 1; index >= 0; index--)
        {
            if (!keys.Contains(key(rows[index]))) rows.RemoveAt(index);
        }

        var comparer = EqualityComparer<TKey>.Default;
        for (var index = 0; index < next.Count; index++)
        {
            var wanted = key(next[index]);
            if (index >= rows.Count || !comparer.Equals(key(rows[index]), wanted))
            {
                var found = -1;
                for (var other = index + 1; other < rows.Count && found < 0; other++)
                {
                    if (comparer.Equals(key(rows[other]), wanted)) found = other;
                }
                if (found < 0)
                {
                    rows.Insert(index, next[index]);
                    continue;
                }
                rows.Move(found, index);
            }
            if (!EqualityComparer<T>.Default.Equals(rows[index], next[index])) rows[index] = next[index];
        }
    }

    private static string Ms(double? value) => value?.ToString("N1", CultureInfo.CurrentCulture) ?? "-";

    private static string Seconds(double? ms) => ms is not { } value ? "-"
        : string.Create(CultureInfo.CurrentCulture, $"{value / 1000:N1} s");

    private void ActiveList_SelectionChanged(object sender, SelectionChangedEventArgs args)
    {
        if (ActiveList.SelectedItem is not ActiveStoryboardRow row || row.Source.StoryboardId == selectedStoryboard) return;
        selectedStoryboard = row.Source.StoryboardId;
        displayedDetails = null;
        _ = RefreshAsync();
    }
}
