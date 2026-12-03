// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using System;
using System.ComponentModel;
using System.Runtime.InteropServices;
using System.Threading.Tasks;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Data;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Navigation;

using BindTestbedModel;

// To learn more about WinUI, the WinUI project structure,
// and more about our project templates, see: http://aka.ms/winui-project-info.

namespace BindTestbed
{
    /// <summary>
    /// Provides application-specific behavior to supplement the default Application class.
    /// </summary>
    public partial class App : Application
    {
        /// <summary>
        /// Initializes the singleton application object.  This is the first line of authored code
        /// executed, and as such is the logical equivalent of main() or WinMain().
        /// </summary>
        public App()
        {
            this.InitializeComponent();
        }

        /// <summary>
        /// Invoked when the application is launched.
        /// </summary>
        /// <param name="args">Details about the launch request and process.</param>
        protected override async void OnLaunched(Microsoft.UI.Xaml.LaunchActivatedEventArgs args)
        {
            string feedbackTest = null;
            foreach (string candidate in new[] { "--test-csharp-reentrancy", "--test-csharp-struct-method", "--test-csharp-struct-delegate", "--test-csharp-deferred-twoway" })
            {
                if (Array.IndexOf(Environment.GetCommandLineArgs(), candidate) >= 0)
                {
                    feedbackTest = candidate;
                }
            }
            if (feedbackTest != null || Array.IndexOf(Environment.GetCommandLineArgs(), "--test-static-template-bindings") >= 0)
            {
                UnhandledException += (sender, error) =>
                {
                    Console.Error.WriteLine("Unhandled static template binding test failure: " + error.Exception);
                    Environment.Exit(1);
                };
                int exitCode = 0;
                try
                {
                    await VerifyStaticTemplateBindingsAsync(feedbackTest);
                    Console.WriteLine("Static template binding tests passed.");
                }
                catch (Exception error) when (error is InvalidOperationException ||
                    error is TimeoutException || error is COMException)
                {
                    Console.Error.WriteLine("Static template binding test failed: " + error);
                    exitCode = 1;
                }
                // Keep the dispatcher alive until the async result is reported; process exit
                // releases the test window without losing a failure during last-window shutdown.
                Environment.Exit(exitCode);
                return;
            }

            Frame rootFrame = new Frame();
            rootFrame.NavigationFailed += OnNavigationFailed;
            m_window = new Window();
            m_window.Content = rootFrame;
            rootFrame.Navigate(typeof(MainPage), args.Arguments);
            m_window.Activate();
        }

        private async Task VerifyStaticTemplateBindingsAsync(string feedbackTest)
        {
            var owner = new ListAndTemplateTests();
            var host = new StackPanel();
            foreach (string key in new[] { "StaticUntypedBindingTemplate", "StaticBindingTemplate" })
            {
                host.Children.Add(new ContentControl { ContentTemplate = (DataTemplate)owner.Resources[key] });
            }

            // Enter a real live tree with no item; synthesizing a data-context notification would
            // miss the original ContentControl activation failure, especially without x:DataType.
            var loaded = new TaskCompletionSource<bool>(TaskCreationOptions.RunContinuationsAsynchronously);
            RoutedEventHandler onLoaded = (sender, args) => loaded.TrySetResult(true);
            host.Loaded += onLoaded;
            m_window = new Window { Content = host };
            try
            {
                m_window.Activate();
                await loaded.Task.WaitAsync(TimeSpan.FromSeconds(30));
                host.UpdateLayout();
                foreach (ContentControl control in host.Children)
                {
                    if (control.Content != null || control.DataContext != null ||
                        FindTextBlock(control)?.Text != DataModel.StaticFunctionOnModelNoArgs())
                    {
                        throw new InvalidOperationException(
                            "An initially null-content static template did not display its function result.");
                    }
                }
                Console.WriteLine("Initial null-content templates passed.");

                if (feedbackTest != null)
                {
                    if (feedbackTest == "--test-csharp-reentrancy")
                    {
                        VerifyReentrantTemplateBindings(owner);
                        Console.WriteLine("Reentrant DataContext bindings passed.");
                    }
                    else if (feedbackTest == "--test-csharp-deferred-twoway")
                    {
                        VerifyDeferredTwoWayTemplateBindings(owner);
                        Console.WriteLine("Deferred TwoWay connection setup passed.");
                    }
                    else
                    {
                        await VerifyStructEventBindingsAsync(host, owner,
                            feedbackTest == "--test-csharp-struct-method" ? "StructEventMethodTemplate" : "StructEventDelegateTemplate");
                        Console.WriteLine("Cleared struct event bindings passed.");
                    }
                    return;
                }

                await VerifyTwoWayBindingInitializationAsync(host, owner);
                Console.WriteLine("TwoWay binding initialization passed.");
                await VerifyUntypedTemplateContextsAsync(host, owner);
                Console.WriteLine("Untyped template contexts and transitions passed.");
                VerifyUntypedTemplateComponents(owner);
                Console.WriteLine("Untyped template component entry points passed.");
                VerifyStaticTemplateBindings(owner);
                VerifyPhasedTemplateBindings(owner);
                Console.WriteLine("ProcessBindings and recycling passed.");
            }
            finally
            {
                host.Loaded -= onLoaded;
            }
        }

        private async Task WaitForTemplateUpdateAsync(StackPanel host)
        {
            // Observe after live-tree template connections and their dispatcher work complete.
            host.UpdateLayout();
            var ready = new TaskCompletionSource<bool>(TaskCreationOptions.RunContinuationsAsynchronously);
            if (!m_window.DispatcherQueue.TryEnqueue(Microsoft.UI.Dispatching.DispatcherQueuePriority.Low,
                () => ready.TrySetResult(true)))
            {
                throw new InvalidOperationException("Could not queue the template update observation.");
            }
            await ready.Task.WaitAsync(TimeSpan.FromSeconds(10));
        }

        private static void VerifyReentrantTemplateBindings(ListAndTemplateTests owner)
        {
            var ordinaryDeferredRoot = (StackPanel)((DataTemplate)owner.Resources["ReentrantDeferredTargetNullItemTemplate"]).LoadContent();
            int creations = ParseableTemplateValue.Creations;
            ordinaryDeferredRoot.DataContext = new ReentrantTemplateItem();
            if (ParseableTemplateValue.Creations != creations)
            {
                throw new InvalidOperationException("TargetNullValue was materialized before the deferred target connected.");
            }
            var ordinaryDeferredTarget = (NullableTemplateValueTarget)ordinaryDeferredRoot.FindName("deferredValue");
            if (ordinaryDeferredTarget.Value?.Text != "fallback" || ParseableTemplateValue.Creations != creations + 1)
            {
                throw new InvalidOperationException("Deferred TargetNullValue must materialize once at connection.");
            }

            var deferredRoot = (StackPanel)((DataTemplate)owner.Resources["ReentrantDeferredTargetNullItemTemplate"]).LoadContent();
            var deferredFirst = new ReentrantTemplateItem { ParsedValue = new ParseableTemplateValue { Text = "first" } };
            var deferredReplacement = new ReentrantTemplateItem { ParsedValue = new ParseableTemplateValue { Text = "replacement" } };
            deferredRoot.DataContext = deferredFirst;
            deferredFirst.ParsedValue = null;
            deferredFirst.OnUnsubscribe = () => deferredRoot.DataContext = deferredReplacement;
            ParseableTemplateValue.OnCreate = () => deferredRoot.DataContext = null;
            var deferredTarget = (NullableTemplateValueTarget)deferredRoot.FindName("deferredValue");
            if (!ReferenceEquals(deferredRoot.DataContext, deferredReplacement) ||
                !ReferenceEquals(deferredTarget.Value, deferredReplacement.ParsedValue))
            {
                throw new InvalidOperationException("The deferred TargetNullValue factory overwrote the replacement item.");
            }

            var root = (TextBlock)((DataTemplate)owner.Resources["ReentrantItemTemplate"]).LoadContent();
            var first = new ReentrantTemplateItem { Title = "first" };
            var replacement = new ReentrantTemplateItem { Title = "replacement" };
            root.DataContext = first;
            first.OnUnsubscribe = () => root.DataContext = replacement;
            root.DataContext = null;
            replacement.Title = "updated";
            if (!ReferenceEquals(root.DataContext, replacement) || !Equals(root.Tag, "Title: updated"))
            {
                throw new InvalidOperationException("The null transition overwrote the reentrant replacement's binding state.");
            }

            var directRoot = (TextBlock)((DataTemplate)owner.Resources["ReentrantDirectItemTemplate"]).LoadContent();
            var incoming = new ReentrantTemplateItem { Title = "superseded" };
            var newest = new ReentrantTemplateItem { Title = "newest" };
            incoming.OnUnsubscribe = () => directRoot.DataContext = newest;
            directRoot.DataContext = incoming;
            if (!Equals(directRoot.Tag, "newest"))
            {
                throw new InvalidOperationException("The superseded forward traversal overwrote the newest item's target.");
            }
            newest.Title = "updated newest";
            if (!Equals(directRoot.Tag, "updated newest"))
            {
                throw new InvalidOperationException("The newest item's listener was lost during forward traversal.");
            }

            var convertedRoot = (TextBlock)((DataTemplate)owner.Resources["ReentrantConvertedItemTemplate"]).LoadContent();
            var converter = (ReentrantTemplateConverter)owner.Resources["ReentrantTemplateConverter"];
            var convertedFirst = new ReentrantTemplateItem { Title = "first" };
            var convertedReplacement = new ReentrantTemplateItem { Title = "replacement" };
            convertedRoot.DataContext = convertedFirst;
            convertedFirst.OnUnsubscribe = () => convertedRoot.DataContext = convertedReplacement;
            converter.OnConvert = () => convertedRoot.DataContext = null;
            convertedFirst.Title = "superseded";
            if (!ReferenceEquals(convertedRoot.DataContext, convertedReplacement) ||
                !Equals(convertedRoot.Tag, "replacement"))
            {
                throw new InvalidOperationException("The superseded converter result overwrote the replacement item.");
            }
            convertedReplacement.Title = "updated replacement";
            if (!Equals(convertedRoot.Tag, "updated replacement"))
            {
                throw new InvalidOperationException("The replacement listener did not survive reentrant conversion.");
            }

            var nullableRoot = (NullableTemplateValueTarget)((DataTemplate)owner.Resources["ReentrantTargetNullItemTemplate"]).LoadContent();
            var nullableFirst = new ReentrantTemplateItem { ParsedValue = new ParseableTemplateValue { Text = "first" } };
            var nullableReplacement = new ReentrantTemplateItem { ParsedValue = new ParseableTemplateValue { Text = "replacement" } };
            nullableRoot.DataContext = nullableFirst;
            nullableFirst.ParsedValue = null;
            if (nullableRoot.Value?.Text != "fallback")
            {
                throw new InvalidOperationException("Ordinary TargetNullValue materialization changed its value.");
            }
            nullableFirst.ParsedValue = new ParseableTemplateValue { Text = "first" };
            nullableFirst.OnUnsubscribe = () => nullableRoot.DataContext = nullableReplacement;
            ParseableTemplateValue.OnCreate = () => nullableRoot.DataContext = null;
            nullableFirst.ParsedValue = null;
            if (!ReferenceEquals(nullableRoot.DataContext, nullableReplacement) ||
                !ReferenceEquals(nullableRoot.Value, nullableReplacement.ParsedValue))
            {
                throw new InvalidOperationException("The superseded TargetNullValue factory overwrote the replacement item.");
            }
            nullableReplacement.ParsedValue = new ParseableTemplateValue { Text = "updated replacement" };
            if (!ReferenceEquals(nullableRoot.Value, nullableReplacement.ParsedValue))
            {
                throw new InvalidOperationException("The replacement listener did not survive TargetNullValue materialization.");
            }
        }

        private async Task VerifyStructEventBindingsAsync(StackPanel host, ListAndTemplateTests owner, string key)
        {
            var button = (Button)((DataTemplate)owner.Resources[key]).LoadContent();
            var item = new StructEventItem { Value = "first", ClickHandler = (sender, args) => StructEventItem.RecordClick("first") };
            button.DataContext = item;
            host.Children.Add(button);
            await WaitForTemplateUpdateAsync(host);
            var invoke = new ButtonAutomationPeer(button).GetPattern(PatternInterface.Invoke) as IInvokeProvider;
            if (invoke == null)
            {
                throw new InvalidOperationException("The compiled event test button has no invoke pattern.");
            }
            StructEventItem.Calls = 0;
            invoke.Invoke();
            await WaitForTemplateUpdateAsync(host);
            if (StructEventItem.Calls != 1)
            {
                throw new InvalidOperationException("The valid struct event did not run.");
            }
            Console.WriteLine("Clearing the struct event item: " + key);
            button.DataContext = null;
            invoke.Invoke();
            await WaitForTemplateUpdateAsync(host);
            if (StructEventItem.Calls != 1)
            {
                throw new InvalidOperationException("The event invoked an absent struct item.");
            }
            button.DataContext = item;
            invoke.Invoke();
            await WaitForTemplateUpdateAsync(host);
            if (StructEventItem.Calls != 2)
            {
                throw new InvalidOperationException("The struct event did not resume for a replacement item.");
            }
            host.Children.Remove(button);
        }

        private static void VerifyDeferredTwoWayTemplateBindings(ListAndTemplateTests owner)
        {
            var root = (StackPanel)((DataTemplate)owner.Resources["ReentrantDeferredTwoWayTargetNullItemTemplate"]).LoadContent();
            var first = new ReentrantTemplateItem { ParsedValue = new ParseableTemplateValue { Text = "first" } };
            var replacement = new ReentrantTemplateItem { ParsedValue = new ParseableTemplateValue { Text = "replacement" } };
            root.DataContext = first;
            first.ParsedValue = null;
            first.OnUnsubscribe = () => root.DataContext = replacement;
            ParseableTemplateValue.OnCreate = () => root.DataContext = null;
            var target = (NullableTemplateValueTarget)root.FindName("deferredValue");
            if (!ReferenceEquals(target.Value, replacement.ParsedValue))
            {
                throw new InvalidOperationException("The deferred TwoWay target did not display the replacement value.");
            }
            if (replacement.ParsedValueWrites != 1)
            {
                throw new InvalidOperationException("Deferred connection performed a premature reverse write.");
            }
            var edited = new ParseableTemplateValue { Text = "edited" };
            target.Value = edited;
            if (!ReferenceEquals(replacement.ParsedValue, edited))
            {
                throw new InvalidOperationException("Superseded publication skipped deferred TwoWay listener registration.");
            }
            if (replacement.ParsedValueWrites != 2)
            {
                throw new InvalidOperationException("The deferred target edit must perform one reverse write.");
            }

            var eventRoot = (StackPanel)((DataTemplate)owner.Resources["ReentrantDeferredEventAddItemTemplate"]).LoadContent();
            var eventFirst = new ReentrantTemplateItem { ParsedValue = new ParseableTemplateValue { Text = "first" } };
            var eventReplacement = new ReentrantTemplateItem { ParsedValue = new ParseableTemplateValue { Text = "replacement" } };
            eventRoot.DataContext = eventFirst;
            eventFirst.ParsedValue = null;
            eventFirst.OnUnsubscribe = () => eventRoot.DataContext = eventReplacement;
            NullableTemplateValueTarget.OnEventAdd = () => eventRoot.DataContext = null;
            var eventTarget = (NullableTemplateValueTarget)eventRoot.FindName("deferredValue");
            if (!ReferenceEquals(eventTarget.Value, eventReplacement.ParsedValue))
            {
                throw new InvalidOperationException("Connection captured a new epoch for an obsolete deferred cache.");
            }
            var eventEdited = new ParseableTemplateValue { Text = "edited after event add" };
            eventTarget.Value = eventEdited;
            if (!ReferenceEquals(eventReplacement.ParsedValue, eventEdited))
            {
                throw new InvalidOperationException("Event-add supersession skipped required TwoWay setup.");
            }
        }

        private static void AssertStaticBindBack(int calls, string value)
        {
            Console.WriteLine($"Static BindBack: expected={calls}, observed={FakeSettings.StaticBindBackCalls}, value='{FakeSettings.StaticBindBackValue}'.");
            if (FakeSettings.StaticBindBackCalls != calls || FakeSettings.StaticBindBackValue != value)
            {
                throw new InvalidOperationException("Unexpected static BindBack calls or value.");
            }
        }

        private async Task VerifyTwoWayBindingInitializationAsync(StackPanel host, ListAndTemplateTests owner)
        {
            foreach (string key in new[] { "StaticInitializationBindBackTemplate", "ItemInitializationBindBackTemplate" })
            {
                foreach (bool editBeforeItem in new[] { true, false })
                {
                    Console.WriteLine($"Testing TwoWay initialization {key}, initial edit={editBeforeItem}.");
                    var control = new ContentControl { ContentTemplate = (DataTemplate)owner.Resources[key] };
                    host.Children.Add(control);
                    await WaitForTemplateUpdateAsync(host);
                    var target = FindTextBlock(control);
                    if (target == null || control.Content != null || target.DataContext != null ||
                        (key == "StaticInitializationBindBackTemplate" &&
                            target.Text != DataModel.StaticFunctionOnModelNoArgs()))
                    {
                        throw new InvalidOperationException("The TwoWay template did not initialize its null-item static binding.");
                    }

                    FakeSettings.ResetStaticBindBack();
                    if (editBeforeItem)
                    {
                        target.Tag = "edited before an item";
                        AssertStaticBindBack(0, "");
                    }
                    // Keep the visual/connector: replacing Content could create a new binding
                    // instance and conceal initialization inherited from the independent path.
                    var item = new FakeSettings { BoolSetting = true };
                    target.DataContext = item;
                    if (!Equals(target.Tag, "setting: true"))
                    {
                        throw new InvalidOperationException("The first item did not update its TwoWay target.");
                    }
                    AssertStaticBindBack(0, "");
                    target.Tag = "edited with an item";
                    AssertStaticBindBack(1, "edited with an item");

                    target.DataContext = new FakeSettings();
                    AssertStaticBindBack(2, "setting: false");
                    target.DataContext = null;
                    target.Tag = "edited after removal";
                    AssertStaticBindBack(3, "edited after removal");
                    var component = XamlBindingHelper.GetDataTemplateComponent(target);
                    component.Recycle();
                    component.ProcessBindings(new FakeSettings { BoolSetting = true }, 0, 0, out int nextPhase);
                    if (nextPhase != -1)
                    {
                        throw new InvalidOperationException("The recycled TwoWay template did not complete phase zero.");
                    }
                    AssertStaticBindBack(4, "setting: true");
                    target.Tag = "edited after recycling";
                    AssertStaticBindBack(5, "edited after recycling");
                    component.Recycle();
                    host.Children.Remove(control);
                }
            }

            var independentControl = new ContentControl
            {
                ContentTemplate = (DataTemplate)owner.Resources["IndependentStaticBindBackTemplate"]
            };
            host.Children.Add(independentControl);
            await WaitForTemplateUpdateAsync(host);
            var independent = FindTextBlock(independentControl);
            if (!Equals(independent?.Tag, DataModel.StaticFunctionOnModelNoArgs()))
            {
                throw new InvalidOperationException("The independent static TwoWay binding did not initialize without an item.");
            }
            FakeSettings.ResetStaticBindBack();
            independent.Tag = "independent edit";
            AssertStaticBindBack(1, "independent edit");

            var namedControl = new ContentControl
            {
                ContentTemplate = (DataTemplate)owner.Resources["IndependentNamedTwoWayTemplate"]
            };
            host.Children.Add(namedControl);
            await WaitForTemplateUpdateAsync(host);
            var source = FindTextBlock(namedControl, "independentSource");
            var namedTarget = FindTextBlock(namedControl, "independentTarget");
            if (source == null || namedTarget == null)
            {
                throw new InvalidOperationException("The independent named TwoWay sources did not connect.");
            }
            namedTarget.Tag = "named edit";
            if (namedTarget.DataContext != null || source.Text != "named edit")
            {
                throw new InvalidOperationException("The independent named TwoWay binding did not write without an item.");
            }
        }

        private async Task VerifyUntypedTemplateContextsAsync(StackPanel host, ListAndTemplateTests owner)
        {
            var template = (DataTemplate)owner.Resources["StaticUntypedBindingTemplate"];
            string expected = DataModel.StaticFunctionOnModelNoArgs();
            var contentControl = new ContentControl { ContentTemplate = template, Content = "ordinary item" };
            var inheritedControl = new ContentControl { ContentTemplate = template };
            var inheritedHost = new StackPanel { DataContext = FakeSettings.Instance };
            inheritedHost.Children.Add(inheritedControl);
            host.Children.Add(contentControl);
            host.Children.Add(inheritedHost);
            // Exercise the real ContentPresenter's item and inheritance paths. Neither may
            // require conversion to the synthetic DataTemplate root when no binding uses it.
            await WaitForTemplateUpdateAsync(host);
            if (FindTextBlock(contentControl)?.Text != expected)
            {
                throw new InvalidOperationException("An untyped static template failed with non-null Content.");
            }
            if (inheritedControl.Content != null || inheritedControl.DataContext == null ||
                FindTextBlock(inheritedControl)?.Text != expected)
            {
                throw new InvalidOperationException("An untyped static template failed with inherited non-null context.");
            }

            var transitionControl = (ContentControl)host.Children[0];
            foreach (object item in new object[] { "replacement item", null })
            {
                transitionControl.Content = item;
                await WaitForTemplateUpdateAsync(host);
                if (FindTextBlock(transitionControl)?.Text != expected)
                {
                    throw new InvalidOperationException("An untyped static template failed across null/item/null Content.");
                }
            }
            foreach (object item in new object[] { null, new FakeSettings(), null })
            {
                // Context changes reuse the visual, so overwrite its previous result to
                // distinguish a fresh update from stale text left by earlier initialization.
                FindTextBlock(inheritedControl).Text = "not updated";
                inheritedHost.DataContext = item;
                await WaitForTemplateUpdateAsync(host);
                if (FindTextBlock(inheritedControl)?.Text != expected)
                {
                    throw new InvalidOperationException("An untyped static template skipped a context transition.");
                }
            }

            var ordinary = (TextBlock)((DataTemplate)owner.Resources["InstanceOnlyBindingTemplate"]).LoadContent();
            var settings = new FakeSettings();
            ordinary.DataContext = settings;
            settings.BoolSetting = true;
            if (!Equals(ordinary.Tag, true))
            {
                throw new InvalidOperationException("An ordinary item binding did not receive its source update.");
            }
            ordinary.Tag = false;
            if (settings.BoolSetting)
            {
                throw new InvalidOperationException("An ordinary item binding lost its reverse assignment.");
            }
        }

        private static void VerifyUntypedTemplateComponents(ListAndTemplateTests owner)
        {
            var template = (DataTemplate)owner.Resources["StaticUntypedPhasedBindingTemplate"];
            foreach (object item in new object[] { null, "ordinary item", new FakeSettings() })
            {
                var root = (TextBlock)template.LoadContent();
                var component = XamlBindingHelper.GetDataTemplateComponent(root);
                // The component owns item delivery and phases; no fake DataContext change may
                // conceal its own placeholder cast or initialize a deferred phase early.
                component.ProcessBindings(item, 0, 0, out int nextPhase);
                if (nextPhase != 1 || root.Text != "")
                {
                    throw new InvalidOperationException("The untyped component did not defer phase one.");
                }
                component.ProcessBindings(item, 0, 1, out nextPhase);
                if (nextPhase != -1 || root.Text != DataModel.StaticFunctionOnModelNoArgs())
                {
                    throw new InvalidOperationException("The untyped component failed to update its independent binding.");
                }
                component.Recycle();
            }
        }

        private static TextBlock FindTextBlock(DependencyObject root, string name = null)
        {
            if (root is TextBlock text && (name == null || text.Name == name))
            {
                return text;
            }
            for (int index = 0; index < VisualTreeHelper.GetChildrenCount(root); index++)
            {
                var child = FindTextBlock(VisualTreeHelper.GetChild(root, index), name);
                if (child != null)
                {
                    return child;
                }
            }
            return null;
        }

        private static void VerifyPhasedTemplateBindings(ListAndTemplateTests owner)
        {
            var template = (DataTemplate)owner.Resources["StaticPhasedBindingTemplate"];
            var root = (StackPanel)template.LoadContent();
            var itemTarget = (TextBlock)root.Children[0];
            var staticTarget = (TextBlock)root.Children[1];
            var functionTarget = (TextBlock)root.Children[2];
            var component = XamlBindingHelper.GetDataTemplateComponent(root);
            var settings = FakeSettings.Instance;
            settings.BoolSetting = false;

            // The component, rather than DataContext inheritance, owns the item and phase schedule.
            component.ProcessBindings(settings, 0, 0, out int nextPhase);
            if (nextPhase != 1 || itemTarget.Tag != null || (bool)staticTarget.Tag)
            {
                throw new InvalidOperationException("Phase zero did not defer the item binding to phase one.");
            }
            root.DataContext = new FakeSettings { BoolSetting = true };
            component.ProcessBindings(settings, 0, 1, out nextPhase);
            if (nextPhase != -1 || (bool)itemTarget.Tag ||
                functionTarget.Text != DataModel.StaticFunctionOnModelNoArgs())
            {
                throw new InvalidOperationException("Phase one did not complete the component's item/static function bindings.");
            }

            // Recycling must detach both aliased listener paths, then rebuild independent and new
            // item paths when the same template instance is assigned a different item.
            component.Recycle();
            settings.BoolSetting = true;
            if ((bool)itemTarget.Tag || (bool)staticTarget.Tag)
            {
                throw new InvalidOperationException("A recycled component still received source notifications.");
            }
            var replacement = new FakeSettings();
            component.ProcessBindings(replacement, 1, 0, out nextPhase);
            component.ProcessBindings(replacement, 1, 1, out nextPhase);
            // Check restoration before the singleton returns to the target's old value.
            if ((bool)itemTarget.Tag || !(bool)staticTarget.Tag)
            {
                throw new InvalidOperationException("Reusing the component did not restore its static source's current value.");
            }
            replacement.BoolSetting = true;
            settings.BoolSetting = false;
            if (!(bool)itemTarget.Tag || (bool)staticTarget.Tag)
            {
                throw new InvalidOperationException("A recycled component did not reconnect independent and replacement-item listeners.");
            }

            component.Recycle();
        }

        private static void VerifyStaticTemplateBindings(ListAndTemplateTests owner)
        {
            Console.WriteLine("Testing observable source notifications.");
            // Use the same observable object as both the item and a static source so notifications
            // after item removal can expose stale item paths without disabling the static paths.
            var dataTemplate = (DataTemplate)owner.Resources["StaticObservableBindingTemplate"];
            var root = (StackPanel)dataTemplate.LoadContent();
            var itemTarget = (TextBlock)root.Children[0];
            var staticTarget = (TextBlock)root.Children[1];
            var settings = FakeSettings.Instance;
            settings.BoolSetting = false;
            root.DataContext = settings;
            settings.BoolSetting = true;
            Console.WriteLine("Observable source notifications initialized.");
            if (!(bool)itemTarget.Tag || !(bool)staticTarget.Tag)
            {
                throw new InvalidOperationException("The item and static bindings did not receive the initial notification.");
            }

            root.DataContext = null;
            settings.BoolSetting = false;
            Console.WriteLine("Observable source null transition completed.");
            if (!(bool)itemTarget.Tag || (bool)staticTarget.Tag)
            {
                throw new InvalidOperationException("A static-source notification updated the removed item binding.");
            }

            // Force a target callback while the item is absent, then verify the static reverse path.
            itemTarget.Tag = false;
            itemTarget.Tag = true;
            if (settings.BoolSetting)
            {
                throw new InvalidOperationException("A TwoWay target wrote to the removed item.");
            }

            staticTarget.Tag = true;
            if (!settings.BoolSetting)
            {
                throw new InvalidOperationException("The independent static TwoWay binding stopped updating its source.");
            }

            // Supplying the item again must rebuild the listeners that removal detached.
            root.DataContext = settings;
            settings.BoolSetting = false;
            if ((bool)itemTarget.Tag || (bool)staticTarget.Tag)
            {
                throw new InvalidOperationException("The bindings did not reconnect when the item was restored.");
            }

            // Named sources belong to the template namescope, not its item; their listeners must
            // survive both replacement and removal after deferred creation through FindName.
            var namedTemplate = (DataTemplate)owner.Resources["StaticNamedSourceTemplate"];
            Console.WriteLine("Testing deferred named source.");
            var namedRoot = (StackPanel)namedTemplate.LoadContent();
            var deferredSource = (TextBlock)namedRoot.FindName("deferredSource");
            var namedTarget = (TextBlock)namedRoot.FindName("namedTarget");
            namedRoot.DataContext = settings;
            deferredSource.Text = "connected";
            if (namedTarget.Text != "connected")
            {
                throw new InvalidOperationException("The deferred named source did not connect.");
            }

            namedRoot.DataContext = new FakeSettings();
            deferredSource.Text = "after replacement";
            if (namedTarget.Text != "after replacement")
            {
                throw new InvalidOperationException("The independent named-source listener was not restored after item replacement.");
            }

            namedRoot.DataContext = null;
            deferredSource.Text = "after null";
            if (namedTarget.Text != "after null")
            {
                throw new InvalidOperationException("The independent named-source listener was not restored after item removal.");
            }
        }

        /// <summary>
        /// Invoked when Navigation to a certain page fails
        /// </summary>
        /// <param name="sender">The Frame which failed navigation</param>
        /// <param name="e">Details about the navigation failure</param>
        void OnNavigationFailed(object sender, NavigationFailedEventArgs e)
        {
            throw new Exception("Failed to load Page " + e.SourcePageType.FullName);
        }

        private Window m_window;
        internal static DataModel Model = new DataModel();
        internal static DOModel DOModel = new DOModel();
        internal static LanguageSpecific LanguageModel = new LanguageSpecific();
    }

    public class ReentrantTemplateItem : INotifyPropertyChanged
    {
        private PropertyChangedEventHandler handlers;
        private string title;
        private ParseableTemplateValue parsedValue;
        public int ParsedValueWrites { get; private set; }
        public Action OnUnsubscribe { get; set; }
        public static string Format(string value) => "Title: " + value;
        public string Title
        {
            get => title;
            set
            {
                title = value;
                handlers?.Invoke(this, new PropertyChangedEventArgs(nameof(Title)));
            }
        }
        public ParseableTemplateValue ParsedValue
        {
            get => parsedValue;
            set
            {
                parsedValue = value;
                ParsedValueWrites++;
                handlers?.Invoke(this, new PropertyChangedEventArgs(nameof(ParsedValue)));
            }
        }
        public event PropertyChangedEventHandler PropertyChanged
        {
            add => handlers += value;
            remove
            {
                handlers -= value;
                var callback = OnUnsubscribe;
                OnUnsubscribe = null;
                callback?.Invoke();
            }
        }
    }

    public struct StructEventItem
    {
        public static int Calls;
        public string Value { get; set; }
        public RoutedEventHandler ClickHandler { get; set; }
        public void OnClick() => RecordClick(Value);
        public static void RecordClick(string value)
        {
            if (value == null)
            {
                throw new InvalidOperationException("The default struct event receiver was invoked.");
            }
            Calls++;
        }
    }

    public sealed partial class ReentrantTemplateConverter : IValueConverter
    {
        public Action OnConvert { get; set; }
        public object Convert(object value, Type targetType, object parameter, string language)
        {
            var callback = OnConvert;
            OnConvert = null;
            callback?.Invoke();
            return value;
        }
        public object ConvertBack(object value, Type targetType, object parameter, string language)
        {
            throw new NotSupportedException("The reentrant converter is used only by OneWay bindings.");
        }
    }

    public sealed partial class NullableTemplateValueTarget : Control
    {
        private RoutedEventHandler reentrantEvent;
        public static Action OnEventAdd { get; set; }
        public static void OnReentrantEvent() { }
        public event RoutedEventHandler ReentrantEvent
        {
            add
            {
                reentrantEvent += value;
                var callback = OnEventAdd;
                OnEventAdd = null;
                callback?.Invoke();
            }
            remove => reentrantEvent -= value;
        }
        public static readonly DependencyProperty ValueProperty = DependencyProperty.Register(
            nameof(Value), typeof(object), typeof(NullableTemplateValueTarget), new PropertyMetadata(null));
        public ParseableTemplateValue Value
        {
            get => (ParseableTemplateValue)GetValue(ValueProperty);
            set => SetValue(ValueProperty, value);
        }
    }

    [Windows.Foundation.Metadata.CreateFromString(MethodName = "BindTestbed.ParseableTemplateValue.Parse")]
    public sealed class ParseableTemplateValue
    {
        public static Action OnCreate { get; set; }
        public static int Creations { get; private set; }
        public string Text { get; set; }
        public static ParseableTemplateValue Parse(string value)
        {
            Creations++;
            var callback = OnCreate;
            OnCreate = null;
            callback?.Invoke();
            return new ParseableTemplateValue { Text = value };
        }
    }
}
