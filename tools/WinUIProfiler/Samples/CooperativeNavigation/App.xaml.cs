// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Diagnostics;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media.Animation;

namespace CooperativeNavigation;

public partial class App : Application
{
    private Window? window;
    private readonly Frame frame = new();
    internal static int ItemCount { get; private set; } = 100;

    public App() => InitializeComponent();

    protected override void OnLaunched(LaunchActivatedEventArgs args)
    {
        var arguments = Environment.GetCommandLineArgs()[1..];
        string? pipe = null, nonce = null;
        try
        {
            for (var i = 0; i < arguments.Length; i++)
            {
                if (arguments[i] == "--items")
                {
                    if (++i >= arguments.Length || !int.TryParse(arguments[i], out var count) || count is < 1 or > 10000)
                        throw new ArgumentException("--items requires an integer from 1 to 10000.");
                    ItemCount = count;
                }
                else if (arguments[i] == "--winui-profiler-scenario" && i + 2 < arguments.Length)
                {
                    pipe = arguments[++i];
                    nonce = arguments[++i];
                }
                else throw new ArgumentException("Use [--items 1..10000]; the scenario runner supplies its pipe arguments.");
            }
            window = new Window { Title = "Cooperative WinUI navigation sample", Content = frame };
            window.AppWindow.Resize(new(900, 650));
            frame.Navigate(typeof(HomePage));
            window.Activate();
            if (pipe is not null) _ = RunAsync(pipe, nonce!);
        }
        catch (Exception ex)
        {
            Console.Error.WriteLine(ex);
            Environment.ExitCode = 2;
            Exit();
        }
    }

    private async Task RunAsync(string pipe, string nonce)
    {
        try
        {
            await OnUiAsync(async () => { await LayoutAsync((Page)frame.Content); return new(0, 0); });
            await Task.Run(() => ScenarioClient.RunAsync(pipe, nonce, request => OnUiAsync(() => ApplyAsync(request))));
        }
        catch (Exception ex)
        {
            Console.Error.WriteLine(ex);
            Environment.ExitCode = 1;
        }
        finally { frame.DispatcherQueue.TryEnqueue(() => window!.Close()); }
    }

    private Task<WorkInterval> OnUiAsync(Func<Task<WorkInterval>> action)
    {
        var result = new TaskCompletionSource<WorkInterval>(TaskCreationOptions.RunContinuationsAsynchronously);
        if (!frame.DispatcherQueue.TryEnqueue(async () =>
        {
            try { result.TrySetResult(await action()); }
            catch (Exception ex) { result.TrySetException(ex); }
        })) result.TrySetException(new IOException("The sample UI dispatcher is closed."));
        return result.Task;
    }

    private async Task<WorkInterval> ApplyAsync(ScenarioRequest request)
    {
        var start = Stopwatch.GetTimestamp();
        if (request.Kind == "setup")
        {
            if (request.StartingState != "home") throw new InvalidOperationException("The sample supports startingState 'home' only.");
            if (!frame.Navigate(typeof(HomePage), null, new SuppressNavigationTransitionInfo()))
                throw new InvalidOperationException("Reset navigation failed.");
            await LayoutAsync((Page)frame.Content);
            frame.BackStack.Clear();
            frame.ForwardStack.Clear();
            RequireHome();
        }
        else if (request.Kind == "step")
        {
            var correlation = $"{request.RunId:D}:{request.Id}";
            var outcome = "failed";
            SampleEvents.Log.ActionStart(correlation, request.Name!, request.RunId.ToString("D"), request.Id);
            try
            {
                if (request.Name == "out" && request.Argument == "detail")
                {
                    RequireHome();
                    if (!frame.Navigate(typeof(DetailPage), null, new SuppressNavigationTransitionInfo()))
                        throw new InvalidOperationException("Detail navigation failed.");
                    await LayoutAsync((Page)frame.Content);
                    if (frame.Content is not DetailPage detail || frame.BackStack.Count != 1)
                        throw new InvalidOperationException("Detail page or back stack did not match.");
                    detail.CheckItems();
                }
                else if (request.Name == "back" && request.Argument == "home")
                {
                    if (frame.Content is not DetailPage || !frame.CanGoBack || frame.BackStack.Count != 1)
                        throw new InvalidOperationException("Back requires the detail page and one home entry.");
                    frame.GoBack(new SuppressNavigationTransitionInfo());
                    await LayoutAsync((Page)frame.Content);
                    RequireHome();
                    frame.ForwardStack.Clear();
                }
                else throw new InvalidOperationException("Use out/detail followed by back/home.");
                outcome = "completed";
            }
            finally { SampleEvents.Log.ActionStop(correlation, request.Name!, request.RunId.ToString("D"), request.Id, outcome); }
        }
        else if (request.Kind == "finish") RequireHome();
        else throw new InvalidOperationException("Unknown sample operation.");
        return new(start, Stopwatch.GetTimestamp());
    }

    private void RequireHome()
    {
        if (frame.Content is not HomePage || frame.BackStack.Count != 0)
            throw new InvalidOperationException("Expected the home page and an empty back stack.");
    }

    private static async Task LayoutAsync(Page page)
    {
        if (!page.IsLoaded)
        {
            var loaded = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
            RoutedEventHandler handler = (_, _) => loaded.TrySetResult();
            page.Loaded += handler;
            try { await loaded.Task; }
            finally { page.Loaded -= handler; }
        }
        page.UpdateLayout();
        if (page.ActualWidth <= 0 || page.ActualHeight <= 0)
            throw new InvalidOperationException("The navigated page did not complete nonempty layout.");
        // This is a UI layout boundary, not a composition/presentation acknowledgement.
    }
}

public sealed partial class HomePage : Page
{
    public HomePage()
    {
        InitializeComponent();
        var button = new Button { Content = "Open detail" };
        button.Click += (_, _) => Frame.Navigate(typeof(DetailPage));
        Content = new StackPanel
        {
            Margin = new Thickness(24), Spacing = 16,
            Children = { new TextBlock { Text = "Home", FontSize = 28 }, button }
        };
    }
}

public sealed partial class DetailPage : Page
{
    private readonly ListView items = new() { Height = 470 };
    public DetailPage()
    {
        InitializeComponent();
        items.ItemsSource = Enumerable.Range(1, App.ItemCount).Select(index => $"Navigation item {index}").ToArray();
        var back = new Button { Content = "Back to home" };
        back.Click += (_, _) => { if (Frame.CanGoBack) Frame.GoBack(); };
        Content = new StackPanel
        {
            Margin = new Thickness(24), Spacing = 12,
            Children = { new TextBlock { Text = "Detail", FontSize = 28 }, back, items }
        };
    }
    internal void CheckItems()
    {
        if (items.Items.Count != App.ItemCount || items.ActualHeight <= 0)
            throw new InvalidOperationException("The detail ListView did not contain and lay out the configured items.");
    }
}
