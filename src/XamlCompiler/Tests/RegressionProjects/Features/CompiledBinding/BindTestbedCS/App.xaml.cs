// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using System;
using System.Runtime.CompilerServices;
using System.Threading.Tasks;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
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
            string bindingScenario = null;
            foreach (string candidate in new[] { "--test-csharp-struct-method", "--test-csharp-struct-delegate" })
            {
                if (Array.IndexOf(Environment.GetCommandLineArgs(), candidate) >= 0)
                {
                    bindingScenario = candidate;
                }
            }
            if (bindingScenario != null || Array.IndexOf(Environment.GetCommandLineArgs(), "--test-static-template-bindings") >= 0)
            {
                UnhandledException += (sender, error) =>
                {
                    Console.Error.WriteLine("Unhandled static template binding test failure: " + error.Exception);
                    Environment.Exit(1);
                };
                int exitCode = 0;
                try
                {
                    await VerifyStaticTemplateBindingsAsync(bindingScenario);
                    Console.WriteLine("Static template binding tests passed.");
                }
                catch (Exception error)
                {
                    Console.Error.WriteLine("Static template binding test failed: " + error);
                    exitCode = 1;
                }
                // Keep the test window open so the dispatcher stays alive until the async test finishes,
                // then exit directly with exitCode to avoid losing a failure during last-window shutdown.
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

        private async Task VerifyStaticTemplateBindingsAsync(string bindingScenario)
        {
            var owner = new ListAndTemplateTests();
            var host = new StackPanel();
            var initialControls = new System.Collections.Generic.List<(string Key, ContentControl Control)>();
            ContentControl untypedTransitionControl = null;
            foreach (string key in new[]
            {
                "StaticUntypedBindingTemplate",
                "StaticBindingTemplate",
                "StaticValueBindingTemplate",
                "StaticNamedRootTemplate",
                "StaticUntypedNamedRootTemplate"
            })
            {
                var control = new ContentControl { ContentTemplate = (DataTemplate)owner.Resources[key] };
                if (key == "StaticUntypedBindingTemplate")
                {
                    untypedTransitionControl = control;
                }
                initialControls.Add((key, control));
                host.Children.Add(control);
            }

            // Attach the ContentControls to a live window with null Content and DataContext so
            // WinUI's real template activation path runs, including templates without x:DataType.
            var loaded = new TaskCompletionSource<bool>(TaskCreationOptions.RunContinuationsAsynchronously);
            RoutedEventHandler onLoaded = (sender, args) => loaded.TrySetResult(true);
            host.Loaded += onLoaded;
            m_window = new Window { Content = host };
            try
            {
                m_window.Activate();
                await loaded.Task.WaitAsync(TimeSpan.FromSeconds(30));
                host.UpdateLayout();
                foreach (var (key, control) in initialControls)
                {
                    var text = FindTextBlock(control);
                    if (control.Content != null || control.DataContext != null ||
                        text?.Text != DataModel.StaticFunctionOnModelNoArgs())
                    {
                        throw new InvalidOperationException(
                            $"Initially null-content static template '{key}' did not display its function result.");
                    }
                    if (key == "StaticValueBindingTemplate" && text.Tag != null)
                    {
                        throw new InvalidOperationException(
                            "StaticValueBindingTemplate initialized its value-type item binding while DataContext was null.");
                    }
                    if (key == "StaticNamedRootTemplate" || key == "StaticUntypedNamedRootTemplate")
                    {
                        var panel = VisualTreeHelper.GetParent(text) as StackPanel;
                        var widthTarget = panel?.Children.Count > 1 ? panel.Children[1] as TextBlock : null;
                        if (widthTarget == null || !Equals(widthTarget.Tag, 100.0))
                        {
                            throw new InvalidOperationException(
                                $"Named-root template '{key}' did not initialize its named visual-root Tag on null Content.");
                        }
                    }
                }
                Console.WriteLine("Initial null-content templates passed.");

                if (bindingScenario != null)
                {
                    await VerifyStructEventBindingsAsync(host, owner,
                        bindingScenario == "--test-csharp-struct-method" ? "StructEventMethodTemplate" : "StructEventDelegateTemplate");
                    Console.WriteLine("Cleared struct event bindings passed.");
                    return;
                }

                await VerifyTwoWayBindingInitializationAsync(host, owner);
                Console.WriteLine("TwoWay binding initialization passed.");
                await VerifyUntypedTemplateContextsAsync(host, owner, untypedTransitionControl);
                Console.WriteLine("Untyped template contexts and transitions passed.");
                VerifyUntypedTemplateComponents(owner);
                Console.WriteLine("Untyped template component entry points passed.");
                VerifyUnaffectedTemplateBindings(host, owner);
                Console.WriteLine("Unaffected template behavior passed.");
                VerifyStaticTemplateBindings(owner);
                VerifyPhasedTemplateBindings(owner);
                Console.WriteLine("ProcessBindings and recycling passed.");
                await VerifyNamedRootLifetimeAsync(host, owner);
                Console.WriteLine("Named template root lifetimes passed.");
            }
            finally
            {
                host.Loaded -= onLoaded;
            }
        }

        // Verifies that bindings referencing a named DataTemplate visual root (x:Name="templateRoot")
        // hold only weak references to that root so GC can reclaim it without an explicit Recycle() call.
        private async Task VerifyNamedRootLifetimeAsync(StackPanel host, ListAndTemplateTests owner)
        {
            foreach (string key in new[] { "StaticBindingTemplate", "StaticNamedRootTemplate", "StaticUntypedNamedRootTemplate" })
            {
                Console.WriteLine($"Testing template root lifetime: {key}");
                WeakReference rootReference = CreateAndBindTemplateRoot(owner, key);
                for (int attempt = 0; attempt < 5 && rootReference.IsAlive; attempt++)
                {
                    await WaitForTemplateUpdateAsync(host);
                    GC.Collect();
                    GC.WaitForPendingFinalizers();
                    GC.Collect();
                }
                if (rootReference.IsAlive)
                {
                    throw new InvalidOperationException(
                        $"Template '{key}' retained its visual root without an explicit Recycle call.");
                }
            }
        }

        // Kept out-of-line so the strong root local leaves scope and becomes eligible for GC before GC.Collect().
        [MethodImpl(MethodImplOptions.NoInlining)]
        private static WeakReference CreateAndBindTemplateRoot(ListAndTemplateTests owner, string key)
        {
            var template = (DataTemplate)owner.Resources[key];
            var root = (FrameworkElement)template.LoadContent();
            root.DataContext = "item";
            var text = FindTextBlock(root);
            if (text == null || text.Text != DataModel.StaticFunctionOnModelNoArgs())
            {
                throw new InvalidOperationException("The template must initialize before checking root teardown.");
            }
            return new WeakReference(root);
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

        // Verifies that C# event bindings on a struct DataContext (both method and delegate property
        // bindings) do not invoke the default struct instance after DataContext is cleared to null,
        // and resume when a replacement item arrives.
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
            // Compare StaticInitializationBindBackTemplate (which initializes a static binding while
            // DataContext is null) against ItemInitializationBindBackTemplate (the legacy baseline).
            // Both must ignore target edits before the first item arrives, skip BindBack during the
            // first item-to-target update, and preserve the legacy BindBack callback sequence for
            // subsequent item updates, null removal (because SetFormattedSettingStatic is static),
            // and Recycle()/ProcessBindings().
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
                    // Set DataContext directly on the existing template visual instead of replacing
                    // ContentControl.Content, which could re-instantiate the template and hide state
                    // carried over from initial static binding.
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

        private async Task VerifyUntypedTemplateContextsAsync(StackPanel host, ListAndTemplateTests owner, ContentControl transitionControl)
        {
            var template = (DataTemplate)owner.Resources["StaticUntypedBindingTemplate"];
            string expected = DataModel.StaticFunctionOnModelNoArgs();
            var contentControl = new ContentControl { ContentTemplate = template, Content = "ordinary item" };
            var inheritedControl = new ContentControl { ContentTemplate = template };
            var inheritedHost = new StackPanel { DataContext = FakeSettings.Instance };
            inheritedHost.Children.Add(inheritedControl);
            host.Children.Add(contentControl);
            host.Children.Add(inheritedHost);
            // Exercise ContentPresenter with both direct Content and inherited DataContext. Neither
            // may fail trying to cast the item to the synthetic DataTemplate fallback type when no
            // binding uses the item.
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
        }

        private static void VerifyUnaffectedTemplateBindings(StackPanel host, ListAndTemplateTests owner)
        {
            var ordinary = (TextBlock)((DataTemplate)owner.Resources["InstanceOnlyBindingTemplate"]).LoadContent();
            ordinary.DataContext = null;
            if (ordinary.Tag != null)
            {
                throw new InvalidOperationException("An ordinary item template initialized unexpectedly on null DataContext.");
            }
            var settings = new FakeSettings();
            ordinary.DataContext = settings;
            settings.BoolSetting = true;
            if (!Equals(ordinary.Tag, true))
            {
                throw new InvalidOperationException("An ordinary item binding did not receive its source update.");
            }
            // Templates without forward static bindings keep their legacy null-DataContext behavior
            // (retaining the previous dataRoot and reverse assignments).
            ordinary.DataContext = null;
            ordinary.Tag = false;
            if (settings.BoolSetting)
            {
                throw new InvalidOperationException("An ordinary item binding changed its legacy null-context reverse assignment.");
            }
            ordinary.Tag = true;
            if (!settings.BoolSetting)
            {
                throw new InvalidOperationException("An ordinary item binding lost its legacy reverse assignment.");
            }

            // Entering a live tree with no item must not initialize a template whose only independent source is a named element.
            var namedTemplate = (DataTemplate)owner.Resources["NamedSourceTemplate"];
            var namedRoot = (StackPanel)namedTemplate.LoadContent();
            var source = (TextBlock)namedRoot.FindName("deferredSource");
            var target = (TextBlock)namedRoot.FindName("namedTarget");
            host.Children.Add(namedRoot);
            host.UpdateLayout();
            source.Text = "before an item";
            if (!string.IsNullOrEmpty(target.Text))
            {
                throw new InvalidOperationException("A named-only template gained initial null-item activation.");
            }
            namedRoot.DataContext = settings;
            source.Text = "after an item";
            if (target.Text != "after an item")
            {
                throw new InvalidOperationException("The named-only template did not initialize after receiving an item.");
            }
            host.Children.Remove(namedRoot);
        }

        private static void VerifyUntypedTemplateComponents(ListAndTemplateTests owner)
        {
            var template = (DataTemplate)owner.Resources["StaticUntypedPhasedBindingTemplate"];
            foreach (object item in new object[] { null, "ordinary item", new FakeSettings() })
            {
                var root = (TextBlock)template.LoadContent();
                var component = XamlBindingHelper.GetDataTemplateComponent(root);
                // Invoke IDataTemplateComponent.ProcessBindings directly so DataContextChanged cannot
                // mask a bad cast to DataTemplate, and verify phase 0 still defers the x:Phase="1" binding.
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

            // IDataTemplateComponent.ProcessBindings owns item delivery and phase scheduling.
            // Phase 0 unsubscribes DataContextChanged, so mutating root.DataContext before phase 1
            // must not replace the item delivered to ProcessBindings.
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

            // Named sources belong to the template namescope, not its item. After item replacement,
            // listeners must be restored in both templates. After DataContext = null, only the
            // static-enabled template re-subscribes independent listeners via UpdateStaticBindings;
            // a non-static C# template keeps its legacy SetDataRoot(null) behavior (detaching all
            // listeners until a new item arrives).
            foreach (string templateKey in new[] { "StaticNamedSourceTemplate", "NamedSourceTemplate" })
            {
                Console.WriteLine($"Testing deferred named source: {templateKey}");
                var namedTemplate = (DataTemplate)owner.Resources[templateKey];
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
                if (templateKey == "StaticNamedSourceTemplate")
                {
                    if (namedTarget.Text != "after null")
                    {
                        throw new InvalidOperationException("The independent named-source listener was not restored after item removal.");
                    }
                }
                else if (namedTarget.Text != "after replacement")
                {
                    throw new InvalidOperationException("An ordinary named-only C# template unexpectedly restored listeners on null DataContext.");
                }
            }

            var valueTemplate = (DataTemplate)owner.Resources["StaticValueBindingTemplate"];
            var valueTarget = (TextBlock)valueTemplate.LoadContent();
            valueTarget.DataContext = 42;
            if (valueTarget.Text != DataModel.StaticFunctionOnModelNoArgs() || !Equals(valueTarget.Tag, 42))
            {
                throw new InvalidOperationException("StaticValueBindingTemplate did not bind its value-type item.");
            }
            valueTarget.DataContext = null;
            if (valueTarget.Text != DataModel.StaticFunctionOnModelNoArgs())
            {
                throw new InvalidOperationException("StaticValueBindingTemplate lost its static binding on null DataContext.");
            }

            foreach (string templateKey in new[] { "StaticNamedRootTemplate", "StaticUntypedNamedRootTemplate" })
            {
                var visualRootTemplate = (DataTemplate)owner.Resources[templateKey];
                var visualRoot = (StackPanel)visualRootTemplate.LoadContent();
                var functionTarget = (TextBlock)visualRoot.Children[0];
                var widthTarget = (TextBlock)visualRoot.Children[1];
                visualRoot.DataContext = "item";
                if (functionTarget.Text != DataModel.StaticFunctionOnModelNoArgs() ||
                    !Equals(widthTarget.Tag, 100.0))
                {
                    throw new InvalidOperationException("The static binding and named visual-root binding did not initialize.");
                }
                visualRoot.Width = 125.0;
                if (!Equals(widthTarget.Tag, 125.0))
                {
                    throw new InvalidOperationException("The named visual-root binding did not receive a property notification.");
                }
                visualRoot.DataContext = null;
                visualRoot.Width = 150.0;
                if (!Equals(widthTarget.Tag, 150.0))
                {
                    throw new InvalidOperationException("The named visual-root listener was not restored after item removal.");
                }

                var component = XamlBindingHelper.GetDataTemplateComponent(visualRoot);
                component.Recycle();
                visualRoot.Width = 175.0;
                if (!Equals(widthTarget.Tag, 150.0))
                {
                    throw new InvalidOperationException("A recycled component still listened to its named visual root.");
                }
                component.ProcessBindings("replacement", 0, 0, out int nextPhase);
                if (nextPhase != -1 || !Equals(widthTarget.Tag, 175.0))
                {
                    throw new InvalidOperationException("A reused component did not restore its named visual-root binding.");
                }
                component.Recycle();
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
}
