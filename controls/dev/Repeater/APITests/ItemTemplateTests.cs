// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Linq;
using System.Runtime.InteropServices;
using System.Threading;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common;
using Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common.Mocks;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Private.Controls;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common.HResults;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests
{
    using RecyclingElementFactory = Microsoft.UI.Xaml.Controls.RecyclingElementFactory;

    [TestClass]
    public partial class ItemTemplateTests : ApiTestBase
    {
        [TestMethod]
        public void ValidateRecycling()
        {
            RunOnUIThread.Execute(() =>
            {
                var elementFactory = new RecyclingElementFactory()
                {
                    RecyclePool = new RecyclePool(),
                };
                elementFactory.Templates["even"] = (DataTemplate)XamlReader.Load(
                    @"<DataTemplate  xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                        <TextBlock Text='even' />
                    </DataTemplate>");
                elementFactory.Templates["odd"] = (DataTemplate)XamlReader.Load(
                    @"<DataTemplate  xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                        <TextBlock Text='odd' />
                    </DataTemplate>");

                elementFactory.SelectTemplateKey +=
                delegate (RecyclingElementFactory sender, SelectTemplateEventArgs args)
                {
                    args.TemplateKey = ((int)args.DataContext % 2 == 0) ? "even" : "odd";
                };

                const int numItems = 10;
                ItemsRepeater repeater = new ItemsRepeater()
                {
                    ItemsSource = Enumerable.Range(0, numItems),
                    ItemTemplate = elementFactory,
                };

                var context = new ElementFactoryGetArgs();
                context.Parent = repeater;
                var clearContext = new ElementFactoryRecycleArgs();
                clearContext.Parent = repeater;

                // Element0 is of type even, a new one should be created
                context.Data = 0;
                var element0 = elementFactory.GetElement(context);
                Verify.IsNotNull(element0);
                Verify.AreEqual("even", (element0 as TextBlock).Text);
                clearContext.Element = element0;
                elementFactory.RecycleElement(clearContext);

                // Element1 is of type odd, a new one should be created
                context.Data = 1;
                var element1 = elementFactory.GetElement(context);
                Verify.IsNotNull(element1);
                Verify.AreNotSame(element0, element1);
                Verify.AreEqual("odd", (element1 as TextBlock).Text);
                clearContext.Element = element1;
                elementFactory.RecycleElement(clearContext);

                // Element0 should be recycled for element2
                context.Data = 2;
                var element2 = elementFactory.GetElement(context);
                Verify.AreEqual("even", (element2 as TextBlock).Text);
                Verify.AreSame(element0, element2);

                // Element1 should be recycled for element3
                context.Data = 3;
                var element3 = elementFactory.GetElement(context);
                Verify.AreEqual("odd", (element3 as TextBlock).Text);
                Verify.AreSame(element1, element3);
            });
        }

        // Validate data context propagation and template selection
        [TestMethod]
        public void ValidateBindingAndTemplateSelection()
        {
            RunOnUIThread.Execute(() =>
            {
                var staticTemplate = (DataTemplate)XamlReader.Load(
                   @"<DataTemplate  xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                        <TextBlock Text='static' />
                    </DataTemplate>");
                var bindTemplate = (DataTemplate)XamlReader.Load(
                    @"<DataTemplate  xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                        <TextBlock Text='{Binding}' />
                    </DataTemplate>");
                var elementFactory = new RecyclingElementFactory()
                {
                    RecyclePool = new RecyclePool(),
                    Templates =
                    {
                        { "static", staticTemplate },
                        { "bind", bindTemplate }
                    }
                };

                elementFactory.SelectTemplateKey +=
                delegate (RecyclingElementFactory sender, SelectTemplateEventArgs args)
                {
                    args.TemplateKey = ((int)args.DataContext % 2 == 0) ? "bind" : "static";
                };

                const int numItems = 10;
                ItemsRepeater repeater = null;
                Content = CreateAndInitializeRepeater
                (
                    itemsSource: Enumerable.Range(0, numItems),
                    elementFactory: elementFactory,
                    layout: new StackLayout(),
                    repeater: ref repeater
                );

                Content.UpdateLayout();

                Verify.AreEqual(numItems, VisualTreeHelper.GetChildrenCount(repeater));
                for (int i = 0; i < numItems; i++)
                {
                    var element = (TextBlock)repeater.TryGetElement(i);
                    if (i % 2 == 0)
                    {
                        // Text is bound to the data for even indicies
                        Verify.AreEqual(i.ToString(), element.Text);
                        Verify.AreEqual(i, element.DataContext);
                    }
                    else
                    {
                        // Text explicitly set on the element only for odd indicies
                        Verify.AreEqual("static", element.Text);
                    }
                }
            });
        }

        [TestMethod]
        [TestProperty("Data:XamlOptionalChanges", "{DeferContextFlyoutInit:false}")]
        public void ValidateKeyedStaticResourceMenuFlyoutPeerLifetime()
        {
            MUXControlsTestApp.Samples.ContextFlyoutTestPage page = null;
            RunOnUIThread.Execute(() =>
            {
                page = new MUXControlsTestApp.Samples.ContextFlyoutTestPage();
                Content = page;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();
            Log.Comment("ContextFlyout page is loaded and idle.");

            GC.Collect();
            GC.WaitForPendingFinalizers();
            GC.Collect();
            IdleSynchronizer.Wait();
            Log.Comment("Initial peer release work has drained.");

            for (int index = 0; index < 2; index++)
            {
                Log.Comment($"Opening context menu for item {index}.");
                RunOnUIThread.Execute(() => page.OpenContextFlyout(index));
                Log.Comment($"Context-menu request for item {index} completed.");
                WaitForContextMenu(page, isOpen: true);

                RunOnUIThread.Execute(() =>
                {
                    var popups = VisualTreeHelper.GetOpenPopupsForXamlRoot(page.XamlRoot);
                    var presenter = popups
                        .Select(popup => popup.Child)
                        .OfType<MenuFlyoutPresenter>()
                        .Single();
                    var items = GetVisualDescendants(presenter)
                        .OfType<MenuFlyoutItem>()
                        .ToArray();

                    try
                    {
                        Verify.AreEqual(3, items.Length);
                        Verify.AreEqual("Menu 1", items[0].Text);
                        Verify.AreEqual("Menu 2", items[1].Text);
                        Verify.AreEqual("Menu 3", items[2].Text);

                        foreach (var item in items)
                        {
                            Verify.IsTrue(item.IsLoaded);
                            Verify.AreEqual(Visibility.Visible, item.Visibility);
                            Verify.IsGreaterThan(item.ActualWidth, 0.0);
                            Verify.IsGreaterThan(item.ActualHeight, 0.0);
                            Verify.IsGreaterThan(item.Opacity, 0.0);
                        }
                    }
                    finally
                    {
                        foreach (var popup in popups)
                        {
                            popup.IsOpen = false;
                        }
                    }
                });
                WaitForContextMenu(page, isOpen: false);
            }
        }

        private static IEnumerable<DependencyObject> GetVisualDescendants(DependencyObject root)
        {
            for (int index = 0; index < VisualTreeHelper.GetChildrenCount(root); index++)
            {
                var child = VisualTreeHelper.GetChild(root, index);
                yield return child;

                foreach (var descendant in GetVisualDescendants(child))
                {
                    yield return descendant;
                }
            }
        }

        private static void WaitForContextMenu(MUXControlsTestApp.Samples.ContextFlyoutTestPage page, bool isOpen)
        {
            for (int attempt = 0; attempt < 100; attempt++)
            {
                bool ready = false;
                RunOnUIThread.Execute(() =>
                {
                    var presenters = VisualTreeHelper.GetOpenPopupsForXamlRoot(page.XamlRoot)
                        .Select(popup => popup.Child)
                        .OfType<MenuFlyoutPresenter>()
                        .ToArray();

                    ready = isOpen
                        ? presenters.Any(presenter => GetVisualDescendants(presenter)
                            .OfType<MenuFlyoutItem>()
                            .Count(item => item.IsLoaded && item.ActualWidth > 0 && item.ActualHeight > 0) == 3)
                        : presenters.Length == 0;
                });

                if (ready)
                {
                    return;
                }

                global::System.Threading.Thread.Sleep(50);
            }

            Verify.Fail($"Context menu did not become {(isOpen ? "open" : "closed")}.");
        }

        [TestMethod]
        public void ValidateCustomRecyclingElementFactory()
        {
            RunOnUIThread.Execute(() =>
            {
                var itemTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate  xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <TextBlock Text='uninitialized' />
                        </DataTemplate>");
                ItemsRepeater repeater = null;
                const int numItems = 10;
                Content = CreateAndInitializeRepeater
                (
                   itemsSource: Enumerable.Range(0, numItems).Select(i => string.Format("Item #{0}", i)),
                   elementFactory: new RecyclingElementFactoryDerived()
                   {
                       Templates = { { "key", itemTemplate } },
                       RecyclePool = new RecyclePool(),
                       GetElementFunc = delegate (int index, UIElement owner, UIElement elementFromBase)
                       {
                           ((TextBlock)elementFromBase).Text = index.ToString();
                           return elementFromBase;
                       },
                       ClearElementFunc = delegate (UIElement element, UIElement owner)
                       {
                           ((TextBlock)element).Text = "uninitialized";
                       },
                       SelectTemplateIdFunc = delegate (object data, UIElement owner)
                       {
                           return "key";
                       },
                   },
                   layout: new StackLayout(),
                   repeater: ref repeater
                );

                Content.UpdateLayout();
                Verify.AreEqual(numItems, VisualTreeHelper.GetChildrenCount(repeater));
                for (int i = 0; i < numItems; i++)
                {
                    var element = (TextBlock)repeater.TryGetElement(i);
                    Verify.AreEqual(i.ToString(), element.Text);
                }
            });
        }

        [TestMethod]
        public void ValidateRecyclingElementFactoryWithSingleTemplate()
        {
            RunOnUIThread.Execute(() =>
            {
                var itemTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate  xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <TextBlock Text='uninitialized' />
                        </DataTemplate>");
                ItemsRepeater repeater = null;
                const int numItems = 10;
                var elementFactory = new RecyclingElementFactoryDerived()
                {
                    Templates = { { "key", itemTemplate } },
                    RecyclePool = new RecyclePool(),
                    GetElementFunc = delegate (int index, UIElement owner, UIElement elementFromBase)
                    {
                        ((TextBlock)elementFromBase).Text = index.ToString();
                        return elementFromBase;
                    },
                    ClearElementFunc = delegate (UIElement element, UIElement owner)
                    {
                        ((TextBlock)element).Text = "uninitialized";
                    },
                };

                elementFactory.SelectTemplateKey += delegate (RecyclingElementFactory sender, SelectTemplateEventArgs args)
                {
                    Verify.Fail("SelectTemplateKey event should not be raised when using a single template");
                };

                Content = CreateAndInitializeRepeater
                (
                   itemsSource: Enumerable.Range(0, numItems).Select(i => string.Format("Item #{0}", i)),
                   elementFactory: elementFactory,
                   layout: new StackLayout(),
                   repeater: ref repeater
                );

                Content.UpdateLayout();
                Verify.AreEqual(numItems, VisualTreeHelper.GetChildrenCount(repeater));
                for (int i = 0; i < numItems; i++)
                {
                    var element = (TextBlock)repeater.TryGetElement(i);
                    Verify.AreEqual(i.ToString(), element.Text);
                }
            });
        }

        [TestMethod]
        public void ValidateDataTemplateWithElementNameBinding()
        {
            ValidateDataTemplateWithElementNameBinding(useNestedElements: false, useDerivedRepeater: false);
        }

        [TestMethod]
        public void ValidateDataTemplateWithNestedElementNameBinding()
        {
            ValidateDataTemplateWithElementNameBinding(useNestedElements: true, useDerivedRepeater: false);
        }

        [TestMethod]
        public void ValidateDataTemplateWithElementNameBindingInDerivedRepeater()
        {
            ValidateDataTemplateWithElementNameBinding(useNestedElements: false, useDerivedRepeater: true);
        }

        [TestMethod]
        public void ValidateDataTemplateWithNestedElementNameBindingInDerivedRepeater()
        {
            ValidateDataTemplateWithElementNameBinding(useNestedElements: true, useDerivedRepeater: true);
        }

        private void ValidateDataTemplateWithElementNameBinding(bool useNestedElements, bool useDerivedRepeater)
        {
            const int numItems = 5;
            ItemsRepeater itemsRepeater = null;

            RunOnUIThread.Execute(() =>
            {
                DataTemplate dataTemplate = null;

                if (useNestedElements)
                {
                    dataTemplate = XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <Border BorderThickness='1'>
                                <TextBlock Text='{Binding}' Tag='{Binding ElementName=siblingTextBlock, Path=Text}'/>
                            </Border>
                        </DataTemplate>") as DataTemplate;
                }
                else
                {
                    dataTemplate = XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <TextBlock Text='{Binding}' Tag='{Binding ElementName=siblingTextBlock, Path=Text}'/>
                        </DataTemplate>") as DataTemplate;
                }

                var stackPanel = new StackPanel()
                {
                    Name = "stackPanel",
                    Width = 200
                };

                var siblingTextBlock = new TextBlock()
                {
                    Name = "siblingTextBlock",
                    Text = "DataSource"
                };

                itemsRepeater = useDerivedRepeater ? new DerivedItemsRepeater() : new ItemsRepeater();
                itemsRepeater.Name = "itemsRepeater";
                itemsRepeater.ItemsSource = Enumerable.Range(0, numItems).Select(i => i.ToString());
                itemsRepeater.Layout = new StackLayout();
                itemsRepeater.ItemTemplate = dataTemplate;

                stackPanel.Children.Add(siblingTextBlock);
                stackPanel.Children.Add(itemsRepeater);

                Content = stackPanel;

                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(useDerivedRepeater, itemsRepeater is DerivedItemsRepeater);
                VerifyElementNameBoundItems(itemsRepeater, numItems, firstItem: 0, useNestedElements, expectedTag: "DataSource");

                // Sequence: replace the ItemsSource after the first bind. The newly realized items must bind as well.
                itemsRepeater.ItemsSource = Enumerable.Range(100, numItems).Select(i => i.ToString());
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                VerifyElementNameBoundItems(itemsRepeater, numItems, firstItem: 100, useNestedElements, expectedTag: "DataSource");

                // Sequence: change the named source after the bind. The bound items must follow it.
                var siblingTextBlock = (TextBlock)((StackPanel)Content).Children[0];
                siblingTextBlock.Text = "DataSourceChanged";
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                VerifyElementNameBoundItems(itemsRepeater, numItems, firstItem: 100, useNestedElements, expectedTag: "DataSourceChanged");

                itemsRepeater.ItemsSource = null;
                Content.UpdateLayout();
            });
        }

        private static void VerifyElementNameBoundItems(ItemsRepeater itemsRepeater, int numItems, int firstItem, bool useNestedElements, string expectedTag)
        {
            Verify.AreEqual(numItems, VisualTreeHelper.GetChildrenCount(itemsRepeater));

            for (int i = 0; i < numItems; i++)
            {
                TextBlock itemTextBlock = null;

                if (useNestedElements)
                {
                    Border itemBorder = itemsRepeater.TryGetElement(i) as Border;
                    itemTextBlock = itemBorder.Child as TextBlock;
                }
                else
                {
                    itemTextBlock = itemsRepeater.TryGetElement(i) as TextBlock;
                }

                Verify.IsNotNull(itemTextBlock);
                Verify.AreEqual((firstItem + i).ToString(), itemTextBlock.Text);
                Verify.AreEqual(expectedTag, itemTextBlock.Tag, "Tag of item " + i + " (ElementName=siblingTextBlock)");
            }
        }

        // ElementName lookup from an inner repeater's ItemTemplate, with nested repeaters. The lookup uses the nearest
        // repeater ancestor first (its namescope is the outer item's template namescope), then the next repeater
        // ancestor (the page namescope). This must hold whether each repeater is an ItemsRepeater or a subclass.
        [TestMethod]
        public void ValidateNestedRepeatersElementNameBinding()
        {
            ValidateNestedRepeatersElementNameBinding(useDerivedOuterRepeater: false, useDerivedInnerRepeater: false);
        }

        [TestMethod]
        public void ValidateNestedRepeatersElementNameBindingWithDerivedInnerRepeater()
        {
            ValidateNestedRepeatersElementNameBinding(useDerivedOuterRepeater: false, useDerivedInnerRepeater: true);
        }

        [TestMethod]
        public void ValidateNestedRepeatersElementNameBindingWithDerivedOuterRepeater()
        {
            ValidateNestedRepeatersElementNameBinding(useDerivedOuterRepeater: true, useDerivedInnerRepeater: false);
        }

        [TestMethod]
        public void ValidateNestedRepeatersElementNameBindingWithDerivedRepeaters()
        {
            ValidateNestedRepeatersElementNameBinding(useDerivedOuterRepeater: true, useDerivedInnerRepeater: true);
        }

        private void ValidateNestedRepeatersElementNameBinding(bool useDerivedOuterRepeater, bool useDerivedInnerRepeater)
        {
            const int numOuterItems = 2;
            const int numInnerItems = 3;
            ItemsRepeater outerRepeater = null;

            RunOnUIThread.Execute(() =>
            {
                // MUXControlsTestApp.Samples.MyItemsRepeater is an app subclass known to the app's XAML metadata.
                string outerTag = useDerivedOuterRepeater ? "local:MyItemsRepeater" : "controls:ItemsRepeater";
                string innerTag = useDerivedInnerRepeater ? "local:MyItemsRepeater" : "controls:ItemsRepeater";

                var root = (StackPanel)XamlReader.Load(
                    @"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                  xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                                  xmlns:controls='using:Microsoft.UI.Xaml.Controls'
                                  xmlns:local='using:MUXControlsTestApp.Samples'
                                  Width='300'>
                        <TextBlock x:Name='pageTextBlock' Text='PageSource'/>
                        <TextBlock x:Name='sharedTextBlock' Text='PageShared'/>
                        <" + outerTag + @" x:Name='outerRepeater'>
                            <" + outerTag + @".ItemTemplate>
                                <DataTemplate>
                                    <StackPanel>
                                        <TextBlock x:Name='outerItemTextBlock' Text='OuterItemSource'/>
                                        <TextBlock x:Name='sharedTextBlock' Text='OuterItemShared'/>
                                        <" + innerTag + @" x:Name='innerRepeater' ItemsSource='{Binding}'>
                                            <" + innerTag + @".ItemTemplate>
                                                <DataTemplate>
                                                    <Border>
                                                        <StackPanel>
                                                            <TextBlock Text='{Binding}' Tag='{Binding ElementName=pageTextBlock, Path=Text}'/>
                                                            <TextBlock Tag='{Binding ElementName=outerItemTextBlock, Path=Text}'/>
                                                            <TextBlock Tag='{Binding ElementName=sharedTextBlock, Path=Text}'/>
                                                        </StackPanel>
                                                    </Border>
                                                </DataTemplate>
                                            </" + innerTag + @".ItemTemplate>
                                        </" + innerTag + @">
                                    </StackPanel>
                                </DataTemplate>
                            </" + outerTag + @".ItemTemplate>
                        </" + outerTag + @">
                    </StackPanel>");

                outerRepeater = (ItemsRepeater)root.FindName("outerRepeater");
                outerRepeater.ItemsSource = Enumerable.Range(0, numOuterItems)
                    .Select(o => Enumerable.Range(0, numInnerItems).Select(i => o + "." + i).ToList())
                    .ToList();

                Content = root;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(useDerivedOuterRepeater, outerRepeater is MUXControlsTestApp.Samples.MyItemsRepeater);
                Verify.AreEqual(numOuterItems, VisualTreeHelper.GetChildrenCount(outerRepeater));

                for (int o = 0; o < numOuterItems; o++)
                {
                    var outerItem = (StackPanel)outerRepeater.TryGetElement(o);
                    Verify.IsNotNull(outerItem);
                    var innerRepeater = (ItemsRepeater)outerItem.Children[2];
                    Verify.AreEqual(useDerivedInnerRepeater, innerRepeater is MUXControlsTestApp.Samples.MyItemsRepeater);
                    Verify.AreEqual(numInnerItems, VisualTreeHelper.GetChildrenCount(innerRepeater));

                    for (int i = 0; i < numInnerItems; i++)
                    {
                        var innerItem = (Border)innerRepeater.TryGetElement(i);
                        Verify.IsNotNull(innerItem);
                        var innerItemPanel = (StackPanel)innerItem.Child;
                        var toPage = (TextBlock)innerItemPanel.Children[0];
                        var toOuterItem = (TextBlock)innerItemPanel.Children[1];
                        var toShared = (TextBlock)innerItemPanel.Children[2];
                        string item = o + "." + i;

                        Verify.AreEqual(item, toPage.Text);
                        Verify.AreEqual("PageSource", toPage.Tag, "Item " + item + ": ElementName=pageTextBlock (page namescope)");
                        Verify.AreEqual("OuterItemSource", toOuterItem.Tag, "Item " + item + ": ElementName=outerItemTextBlock (outer item namescope)");
                        // The name exists in the outer item and in the page namescopes. The nearest repeater's namescope wins.
                        Verify.AreEqual("OuterItemShared", toShared.Tag, "Item " + item + ": ElementName=sharedTextBlock (nearest namescope wins)");
                    }
                }

                outerRepeater.ItemsSource = null;
                Content.UpdateLayout();
            });
        }

        // Re-entrancy: the ElementName binding's target property-changed callback mutates the subclass's ItemsSource when
        // the bound value first arrives. The repeater must realize the new items, their bindings must resolve, and the
        // TwoWay binding must keep flowing in both directions afterwards.
        [TestMethod]
        public void ValidateElementNameBindingInDerivedRepeaterWithReentrantItemsSourceChange()
        {
            const int numItems = 3;
            const int numAddedItems = 2;
            ItemsRepeater itemsRepeater = null;
            TextBlock siblingTextBlock = null;
            var items = new ObservableCollection<string>(Enumerable.Range(0, numItems).Select(i => i.ToString()));
            int reentrantChangeCount = 0;
            var hookedElements = new HashSet<UIElement>();

            RunOnUIThread.Execute(() =>
            {
                var dataTemplate = XamlReader.Load(
                    @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                        <TextBlock Text='{Binding}' Tag='{Binding ElementName=siblingTextBlock, Path=Text, Mode=TwoWay}'/>
                    </DataTemplate>") as DataTemplate;

                var stackPanel = new StackPanel() { Width = 200 };

                siblingTextBlock = new TextBlock()
                {
                    Name = "siblingTextBlock",
                    Text = "DataSource"
                };

                itemsRepeater = new DerivedItemsRepeater()
                {
                    ItemsSource = items,
                    Layout = new StackLayout(),
                    ItemTemplate = dataTemplate
                };

                itemsRepeater.ElementPrepared += (sender, args) =>
                {
                    var element = (TextBlock)args.Element;
                    if (!hookedElements.Add(element))
                    {
                        return;
                    }

                    element.RegisterPropertyChangedCallback(FrameworkElement.TagProperty, (d, dp) =>
                    {
                        if (((FrameworkElement)d).Tag != null && reentrantChangeCount == 0)
                        {
                            reentrantChangeCount++;
                            for (int i = 0; i < numAddedItems; i++)
                            {
                                items.Add("added" + i);
                            }
                        }
                    });
                };

                stackPanel.Children.Add(siblingTextBlock);
                stackPanel.Children.Add(itemsRepeater);

                Content = stackPanel;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // Let the repeater realize the items added by the callback.
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, reentrantChangeCount, "The bound value reached the item and the callback mutated ItemsSource once");
                Verify.AreEqual(numItems + numAddedItems, VisualTreeHelper.GetChildrenCount(itemsRepeater));

                for (int i = 0; i < numItems + numAddedItems; i++)
                {
                    var itemTextBlock = (TextBlock)itemsRepeater.TryGetElement(i);
                    Verify.IsNotNull(itemTextBlock);
                    Verify.AreEqual(items[i], itemTextBlock.Text);
                    Verify.AreEqual("DataSource", itemTextBlock.Tag, "Tag of item " + i);
                }

                // Source -> target still flows.
                siblingTextBlock.Text = "DataSourceChanged";
                Content.UpdateLayout();

                for (int i = 0; i < numItems + numAddedItems; i++)
                {
                    Verify.AreEqual("DataSourceChanged", ((TextBlock)itemsRepeater.TryGetElement(i)).Tag, "Tag of item " + i + " after the source changed");
                }

                // Target -> source (TwoWay) still flows.
                ((TextBlock)itemsRepeater.TryGetElement(0)).Tag = "FromItem";
                Verify.AreEqual("FromItem", siblingTextBlock.Text);

                itemsRepeater.ItemsSource = null;
                Content.UpdateLayout();
            });
        }

        [TestMethod]
        [TestProperty("IsolationLevel", "Method")] // Task 28232821: DCPP Test: ItemsRepeater tests are running in isolation mode due to test instability.
        public void ValidateDataTemplateAsItemTemplate()
        {
            RunOnUIThread.Execute(() =>
            {
                var dataTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate  xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <TextBlock Text='{Binding}' />
                        </DataTemplate>");
                ItemsRepeater repeater = null;
                const int numItems = 10;

                Content = CreateAndInitializeRepeater
                (
                   itemsSource: Enumerable.Range(0, numItems).Select(i => i.ToString()),
                   elementFactory: dataTemplate,
                   layout: new StackLayout(),
                   repeater: ref repeater
                );

                Content.UpdateLayout();
                Verify.AreEqual(numItems, VisualTreeHelper.GetChildrenCount(repeater));
                for (int i = 0; i < numItems; i++)
                {
                    var element = (TextBlock)repeater.TryGetElement(i);
                    Verify.AreEqual(i.ToString(), element.Text);
                }

                repeater.ItemsSource = null;
                Content.UpdateLayout();
            });
        }

        [TestMethod]
        public void ValidateDataTemplateSelectorAsItemTemplate()
        {
            RunOnUIThread.Execute(() =>
            {
                var dataTemplateOdd = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate  xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <TextBlock Text='{Binding}' Height='30' />
                        </DataTemplate>");
                var dataTemplateEven = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate  xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <TextBlock Text='{Binding}' Height='40' />
                        </DataTemplate>");
                ItemsRepeater repeater = null;
                const int numItems = 10;
                var selector = new MySelector()
                {
                    TemplateOdd = dataTemplateOdd,
                    TemplateEven = dataTemplateEven
                };

                Content = CreateAndInitializeRepeater
                (
                   itemsSource: Enumerable.Range(0, numItems),
                   elementFactory: selector,
                   layout: new StackLayout(),
                   repeater: ref repeater
                );

                Content.UpdateLayout();
                Verify.AreEqual(numItems, VisualTreeHelper.GetChildrenCount(repeater));
                for (int i = 0; i < numItems; i++)
                {
                    var element = (TextBlock)repeater.TryGetElement(i);
                    Verify.AreEqual(i.ToString(), element.Text);
                    Verify.AreEqual(i % 2 == 0 ? 40 : 30, element.Height);
                }

                repeater.ItemsSource = null;
                Content.UpdateLayout();
            });
        }

        // Scenario: show items with empty DataTemplates (markup, code, live tree) next to a template of 20px items.
        // Expected: empty templates take no space; 10 non-empty items take 200px (within 1px), also after switching
        //           templates.
        // A failure means: empty templates could reserve space or crash, or a template switch would not refresh the
        //                  items.
        [TestMethod]
        public void ValidateNoSizeWhenEmptyDataTemplate()
        {
            ItemsRepeater repeater = null;
            RunOnUIThread.Execute(() =>
            {
                var elementFactory = new RecyclingElementFactory();
                elementFactory.RecyclePool = new RecyclePool();
                elementFactory.Templates["Item"] = (DataTemplate)XamlReader.Load(
                    @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' />");

                repeater = new ItemsRepeater() {
                    ItemsSource = Enumerable.Range(0, 10).Select(i => string.Format("Item #{0}", i)),
                    ItemTemplate = elementFactory,
                    // Default is StackLayout, so do not have to explicitly set.
                    // Layout = new StackLayout(),
                };
                repeater.UpdateLayout();

                // Asserting render size is zero
                Verify.IsLessThan(repeater.RenderSize.Width, 0.0001);
                Verify.IsLessThan(repeater.RenderSize.Height, 0.0001);

                // A code-authored DataTemplate whose factory produces no subtree (returns null) must
                // behave like the empty markup <DataTemplate/> above: render nothing, not crash.
                var codeAuthoredRepeater = new ItemsRepeater() {
                    ItemsSource = Enumerable.Range(0, 10).Select(i => string.Format("Item #{0}", i)),
                    ItemTemplate = new DataTemplate(() => (UIElement)null),
                };
                codeAuthoredRepeater.UpdateLayout();

                Verify.IsLessThan(codeAuthoredRepeater.RenderSize.Width, 0.0001);
                Verify.IsLessThan(codeAuthoredRepeater.RenderSize.Height, 0.0001);

                // An empty markup DataTemplate set directly as ItemTemplate on a repeater hosted in the live tree
                // must request no space, while the same items with a non-empty template do get laid out.
                var emptyTemplateRepeater = new ItemsRepeater() {
                    ItemsSource = Enumerable.Range(0, 10).Select(i => string.Format("Item #{0}", i)),
                    ItemTemplate = (DataTemplate)XamlReader.Load(@"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' />"),
                    VerticalAlignment = VerticalAlignment.Top
                };
                var nonEmptyTemplateRepeater = new ItemsRepeater() {
                    ItemsSource = Enumerable.Range(0, 10).Select(i => string.Format("Item #{0}", i)),
                    ItemTemplate = (DataTemplate)XamlReader.Load(@"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Border Height='20' Width='20'/></DataTemplate>"),
                    VerticalAlignment = VerticalAlignment.Top
                };
                var panel = new StackPanel();
                panel.Children.Add(emptyTemplateRepeater);
                panel.Children.Add(nonEmptyTemplateRepeater);
                Content = panel;
                Content.UpdateLayout();

                Verify.AreEqual(0.0, emptyTemplateRepeater.DesiredSize.Height, "Empty DataTemplate: no height requested.");
                Verify.AreEqual(0.0, emptyTemplateRepeater.ActualHeight, "Empty DataTemplate: no height rendered.");
                // 20px items are whole physical pixels at 100/125/150/175/200% scale; the tolerance only absorbs
                // layout rounding and is far below one item height, so the item count is still asserted.
                VerifyHeight(200.0, nonEmptyTemplateRepeater.ActualHeight, "Non-empty template control: 10 items x 20px.");

                // Switching to a non-empty template clears the empty-template state.
                emptyTemplateRepeater.ItemTemplate = (DataTemplate)XamlReader.Load(@"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Border Height='20' Width='20'/></DataTemplate>");
                Content.UpdateLayout();
                VerifyHeight(200.0, emptyTemplateRepeater.ActualHeight, "After switching to a non-empty template, items are laid out.");
            });
        }

        private static void VerifyHeight(double expected, double actual, string message)
        {
            Verify.IsLessThan(Math.Abs(expected - actual), 1.0, string.Format("{0} Expected {1}, actual {2}.", message, expected, actual));
        }

        [TestMethod]
        public void ValidateCorrectSizeWhenEmptyDataTemplateInSelector()
        {
            RunOnUIThread.Execute(() =>
            {
                var dataTemplateOdd = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <TextBlock Text='{Binding}' Height='30' Width='50' />
                        </DataTemplate>");
                var dataTemplateEven = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate  xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' />");
                ItemsRepeater repeater = null;
                const int numItems = 10;
                var selector = new MySelector() {
                    TemplateOdd = dataTemplateOdd,
                    TemplateEven = dataTemplateEven
                };

                repeater = new ItemsRepeater() {
                    ItemTemplate = selector,
                    Layout = new StackLayout(),
                    ItemsSource = Enumerable.Range(0, numItems)
                };

                repeater.VerticalAlignment = VerticalAlignment.Top;
                repeater.HorizontalAlignment = HorizontalAlignment.Left;
                Content = repeater;

                Content.UpdateLayout();
                Verify.AreEqual(numItems, VisualTreeHelper.GetChildrenCount(repeater));
                for (int i = 0; i < numItems; i++)
                {
                    var element = (FrameworkElement)repeater.TryGetElement(i);
                    if (i % 2 == 0)
                    {
                        Verify.AreEqual(element.Height, 0);
                    }
                    else
                    {
                        Verify.AreEqual(element.Height, 30);
                    }
                }

                Verify.AreEqual(5 * 30, repeater.ActualHeight);

                // ItemsRepeater stretches page, so actual width is width of page and not 50
                //Verify.AreEqual(50, repeater.ActualWidth);


                repeater.ItemsSource = null;
                Content.UpdateLayout();
            });
        }

        [TestMethod]
        public void ValidateReyclingElementFactoryWithNoTemplate()
        {
            RunOnUIThread.Execute(() =>
            {
                var elementFactory = new RecyclingElementFactoryDerived()
                {
                    RecyclePool = new RecyclePool()
                };

                Verify.Throws<COMException>(delegate
                {
                    var context = new ElementFactoryGetArgs();
                    context.Parent = null;
                    context.Data = 0;

                    elementFactory.GetElement(context);
                });
            });
        }

        // Validate ability to create and use a view generator from scratch
        [TestMethod]
        [TestProperty("IsolationLevel", "Method")] // Task 28232821: DCPP Test: ItemsRepeater tests are running in isolation mode due to test instability.
        public void ValidateCustomElementFactory()
        {
            RunOnUIThread.Execute(() =>
            {
                ItemsRepeater repeater = null;
                const int numItems = 10;
                Content = CreateAndInitializeRepeater
                (
                   itemsSource: Enumerable.Range(0, numItems),
                   elementFactory: new MockElementFactory()
                   {
                       GetElementFunc = delegate (int index, UIElement owner)
                       {
                           return new Button() { Content = index.ToString() };
                       },
                       ClearElementFunc = delegate (UIElement element, UIElement owner)
                       {
                           Verify.AreEqual(typeof(Button), element.GetType());
                       }
                   },
                   layout: new StackLayout(),
                   repeater: ref repeater
                );

                Content.UpdateLayout();
                for (int i = 0; i < numItems; i++)
                {
                    var element = (Button)repeater.TryGetElement(i);
                    Verify.AreEqual(i.ToString(), element.Content.ToString());
                }
            });
        }

        [TestMethod]
        public void ValidateTemplateSwitchingRefreshesElementsVirtualizingLayout()
        {
            RunOnUIThread.Execute(() =>
            {
                ValidateTemplateSwitchingRefreshesElements(new StackLayout());
            });
        }

        [TestMethod]
        public void ValidateTemplateSwitchingRefreshesElementsNonVirtualizingLayout()
        {
            RunOnUIThread.Execute(() =>
            {
                ValidateTemplateSwitchingRefreshesElements(new NonVirtualStackLayout());
            });
        }

        public void ValidateTemplateSwitchingRefreshesElements(Layout layout)
        {
            var dataTemplate1 = (DataTemplate)XamlReader.Load(
                     @"<DataTemplate  xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <TextBlock Text='{Binding}' />
                       </DataTemplate>");

            var dataTemplate2 = (DataTemplate)XamlReader.Load(
                    @"<DataTemplate  xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <Button Content='{Binding}' />
                      </DataTemplate>");
            ItemsRepeater repeater = null;
            const int numItems = 10;
            Content = CreateAndInitializeRepeater
            (
               itemsSource: Enumerable.Range(0, numItems).Select(i => i.ToString()),
               elementFactory: dataTemplate1,
               layout: layout,
               repeater: ref repeater
            );

            Content.UpdateLayout();
            Verify.AreEqual(numItems, VisualTreeHelper.GetChildrenCount(repeater));
            for (int i = 0; i < numItems; i++)
            {
                var element = (TextBlock)repeater.TryGetElement(i);
                Verify.AreEqual(i.ToString(), element.Text);
            }

            repeater.ItemTemplate = dataTemplate2;
            Content.UpdateLayout();

            // The old elements have been recycled but still parented under this repeater.
            Verify.AreEqual(numItems * 2, VisualTreeHelper.GetChildrenCount(repeater));
            for (int i = 0; i < numItems; i++)
            {
                var element = (Button)repeater.TryGetElement(i);
                Verify.AreEqual(i.ToString(), element.Content);
            }
        }

        [TestMethod]
        public void ValidateNullItemTemplateAndContainerInItems()
        {
            RunOnUIThread.Execute(() =>
            {
                const int numItems = 10;
                ItemsRepeater repeater = null;
                Content = CreateAndInitializeRepeater
                (
                    itemsSource: Enumerable.Range(0, numItems).Select(i => new Button() { Content = i }), // ItemsSource is UIElements
                    elementFactory: null, // No ItemTemplate
                    layout: new StackLayout(),
                    repeater: ref repeater
                );

                Content.UpdateLayout();

                Verify.AreEqual(numItems, VisualTreeHelper.GetChildrenCount(repeater));
                
                for (int i = 0; i < numItems; i++)
                {
                    var element = (Button)repeater.TryGetElement(i);
                    Verify.AreEqual(i, element.Content);
                }

                Button button0 = (Button)repeater.TryGetElement(0);
                Verify.IsNotNull(button0.Parent);

                repeater.ItemsSource = null;
                Verify.IsNull(button0.Parent);
            });
        }

        [TestMethod]
        public void VerifySelectTemplateLayoutFallback()
        {
            RunOnUIThread.Execute(() =>
            {
                var dataTemplateOdd = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate  xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <TextBlock Text='static' Height='30' />
                        </DataTemplate>");
                var dataTemplateEven = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate  xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <TextBlock Text='{Binding}' Height='30' />
                        </DataTemplate>");
                ItemsRepeater repeater = null;
                const int numItems = 10;
                var selector = new MyContainerSelector() {
                    TemplateOdd = dataTemplateOdd,
                    TemplateEven = dataTemplateEven
                };

                Content = CreateAndInitializeRepeater
                (
                   itemsSource: Enumerable.Range(0, numItems),
                   elementFactory: selector,
                   layout: new StackLayout(),
                   repeater: ref repeater
                );

                Content.UpdateLayout();

                Verify.AreEqual(numItems, VisualTreeHelper.GetChildrenCount(repeater));
                for (int i = 0; i < numItems; i++)
                {
                    var element = (TextBlock)repeater.TryGetElement(i);
                    if (i % 2 == 0)
                    {
                        // Text is bound to the data for even indices
                        Verify.AreEqual(i.ToString(), element.Text);
                        Verify.AreEqual(i, element.DataContext);
                    }
                    else
                    {
                        // Text explicitly set on the element only for odd indices
                        Verify.AreEqual("static", element.Text);
                    }
                }
            });
        }

        [TestMethod]
        [TestProperty("Ignore", "True")] // TODO 33512007: ThrowExceptionForHR ignoring previous error message
        public void VerifyNullTemplateGivesMeaningfullError()
        {
            RunOnUIThread.Execute(() =>
            {
                ItemsRepeater repeater = null;
                const int numItems = 10;

                Content = CreateAndInitializeRepeater
                (
                    itemsSource: Enumerable.Range(0, numItems),
                    // DataTemplateSelector always returns null, but throws hresult_invalid_argument when container is null
                    elementFactory: new DataTemplateSelector(),
                    layout: new StackLayout(),
                    repeater: ref repeater
                );
                bool threwException = false;
                try
                {
                    Content.UpdateLayout();
                } catch(Exception e)
                {
                    threwException = true;
                    Verify.IsTrue(e.Message.Contains("Null encountered as data template. That is not a valid value for a data template, and can not be used."));
                }
                Verify.IsTrue(threwException);
                // Set content to null so testapp does not try to update layout again
                Content = null;
            });
        }

        private ItemsRepeaterScrollHost CreateAndInitializeRepeater(
            object itemsSource,
            Layout layout,
            object elementFactory,
            ref ItemsRepeater repeater)
        {
            repeater = new ItemsRepeater()
            {
                ItemsSource = itemsSource,
                Layout = layout,
                ItemTemplate = elementFactory,
            };

            return new ItemsRepeaterScrollHost()
            {
                Width = 400,
                Height = 400,
                ScrollViewer = new Microsoft.UI.Xaml.Controls.ScrollViewer()
                {
                    Content = repeater
                }
            };
        }

        // Scenario: resolve elements through a RecyclingElementFactory with no SelectTemplateKey handler, an unknown
        //           key and an empty key.
        // Expected: the handler receives the item and owner, its key selects the template, and invalid setups fail with
        //           E_FAIL.
        // A failure means: items could be created from the wrong template or fail without a clear error.
        [TestMethod]
        [TestProperty("Description", "Verifies RecyclingElementFactory template key resolution: RecyclePool getter, SelectTemplateKey arguments, and E_FAIL for missing handler, unknown key and empty key.")]
        public void VerifyRecyclingElementFactoryTemplateKeyValidation()
        {
            RunOnUIThread.Execute(() =>
            {
                var pool = new RecyclePool();
                var factory = new RecyclingElementFactory() { RecyclePool = pool };
                Verify.AreSame(pool, factory.RecyclePool);

                factory.Templates["Text"] = (DataTemplate)XamlReader.Load(@"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='{Binding}'/></DataTemplate>");
                factory.Templates["Button"] = (DataTemplate)XamlReader.Load(@"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Button Content='{Binding}'/></DataTemplate>");
                var owner = new StackPanel();

                Log.Comment("Multiple templates and no SelectTemplateKey handler.");
                Verify.AreEqual(E_FAIL, CaptureHResult(() => factory.GetElement(new ElementFactoryGetArgs() { Data = 1, Parent = owner })));

                string keyToReturn = "Missing";
                object observedData = null;
                UIElement observedOwner = null;
                factory.SelectTemplateKey += (sender, args) =>
                {
                    Verify.AreSame(factory, sender);
                    observedData = args.DataContext;
                    observedOwner = args.Owner;
                    args.TemplateKey = keyToReturn;
                };

                Log.Comment("SelectTemplateKey returns a key that is not in Templates.");
                Verify.AreEqual(E_FAIL, CaptureHResult(() => factory.GetElement(new ElementFactoryGetArgs() { Data = 2, Parent = owner })));
                Verify.AreEqual(2, observedData);
                Verify.AreSame(owner, observedOwner);

                Log.Comment("SelectTemplateKey returns an empty key.");
                keyToReturn = string.Empty;
                Verify.AreEqual(E_FAIL, CaptureHResult(() => factory.GetElement(new ElementFactoryGetArgs() { Data = 3, Parent = owner })));

                Log.Comment("SelectTemplateKey returns a valid key.");
                keyToReturn = "Button";
                var element = factory.GetElement(new ElementFactoryGetArgs() { Data = 4, Parent = owner });
                Verify.IsTrue(element is Button, "The template selected by key is used.");
                keyToReturn = "Text";
                element = factory.GetElement(new ElementFactoryGetArgs() { Data = 5, Parent = owner });
                Verify.IsTrue(element is TextBlock, "The template selected by key is used.");
            });
        }

        // Scenario: assign a Templates map with one template to a RecyclingElementFactory, and register one template
        //           under an empty key.
        // Expected: the single template is used without a SelectTemplateKey handler; the empty-key setup fails with
        //           E_FAIL.
        // A failure means: apps replacing the template map would still get elements from the old templates.
        [TestMethod]
        [TestProperty("Description", "Verifies that a Templates map assigned to RecyclingElementFactory is used, and that a single template registered under an empty key is rejected.")]
        public void VerifyRecyclingElementFactoryTemplatesSetter()
        {
            RunOnUIThread.Execute(() =>
            {
                var template = (DataTemplate)XamlReader.Load(@"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Button Content='{Binding}'/></DataTemplate>");
                var owner = new StackPanel();

                var factory = new RecyclingElementFactory() { RecyclePool = new RecyclePool() };
                factory.Templates = new Dictionary<string, DataTemplate>() { { "Only", template } };
                Verify.AreEqual(1, factory.Templates.Count);
                Verify.IsTrue(factory.Templates.ContainsKey("Only"));
                var element = factory.GetElement(new ElementFactoryGetArgs() { Data = 1, Parent = owner });
                Verify.IsTrue(element is Button, "The single template is used without a SelectTemplateKey handler.");

                var emptyKeyFactory = new RecyclingElementFactory() { RecyclePool = new RecyclePool() };
                emptyKeyFactory.Templates = new Dictionary<string, DataTemplate>() { { string.Empty, template } };
                Verify.AreEqual(E_FAIL, CaptureHResult(() => emptyKeyFactory.GetElement(new ElementFactoryGetArgs() { Data = 1, Parent = owner })));
            });
        }

        // Scenario: use a DataTemplateSelector that returns null for an item.
        // Expected: layout fails with E_INVALIDARG.
        // A failure means: a selector bug in an app would be hidden instead of reported clearly.
        [TestMethod]
        [TestProperty("Description", "Verifies a DataTemplateSelector returning null for an item makes layout fail with E_INVALIDARG (message intentionally not asserted, see VerifyNullTemplateGivesMeaningfullError).")]
        public void VerifyNullTemplateFromSelectorFailsWithInvalidArgument()
        {
            RunOnUIThread.Execute(() =>
            {
                var repeater = new ItemsRepeater() {
                    ItemsSource = Enumerable.Range(0, 3),
                    ItemTemplate = new DataTemplateSelector()
                };
                Content = repeater;

                int hresult = CaptureHResult(() => Content.UpdateLayout());
                // Set content to null so the test app does not try to run layout again.
                Content = null;
                Verify.AreEqual(E_INVALIDARG, hresult);
            });
        }

        // Scenario: subscribe two SelectTemplateKey handlers on a RecyclingElementFactory, create an element, remove one
        //           handler and create another element.
        // Expected: the removed handler is not called for the second element, while the remaining handler still picks the
        //           template.
        // A failure means: removed template-selection handlers would keep running and could pick the wrong template.
        [TestMethod]
        [TestProperty("Description", "Verifies SelectTemplateKey handlers stop being called once removed.")]
        public void VerifySelectTemplateKeyHandlerRemoval()
        {
            RunOnUIThread.Execute(() =>
            {
                var factory = new RecyclingElementFactory() { RecyclePool = new RecyclePool() };
                factory.Templates["Text"] = (DataTemplate)XamlReader.Load("<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock/></DataTemplate>");
                factory.Templates["Button"] = (DataTemplate)XamlReader.Load("<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Button/></DataTemplate>");
                int removedHandlerCalls = 0;
                int remainingHandlerCalls = 0;
                var keysSeenByRemainingHandler = new List<string>();
                global::Windows.Foundation.TypedEventHandler<RecyclingElementFactory, SelectTemplateEventArgs> removedHandler = (sender, args) =>
                {
                    removedHandlerCalls++;
                    args.TemplateKey = "Button";
                };
                factory.SelectTemplateKey += (sender, args) =>
                {
                    remainingHandlerCalls++;
                    keysSeenByRemainingHandler.Add(args.TemplateKey ?? "<null>");
                    args.TemplateKey = "Text";
                    Verify.AreEqual("Text", args.TemplateKey);
                };
                factory.SelectTemplateKey += removedHandler;
                var owner = new StackPanel();

                var first = factory.GetElement(new ElementFactoryGetArgs() { Data = 1, Parent = owner });
                Verify.AreEqual(1, removedHandlerCalls);
                Verify.AreEqual(1, remainingHandlerCalls);
                Verify.IsTrue(first is Button, "The last handler to set TemplateKey wins while both are subscribed.");

                factory.SelectTemplateKey -= removedHandler;
                var second = factory.GetElement(new ElementFactoryGetArgs() { Data = 2, Parent = owner });
                Verify.AreEqual(1, removedHandlerCalls, "The removed handler is not called again.");
                Verify.AreEqual(2, remainingHandlerCalls);
                Verify.IsTrue(second is TextBlock, "Only the remaining handler picks the template now.");
                Log.Comment("TemplateKey seen on entry: " + string.Join(",", keysSeenByRemainingHandler));
                Verify.AreEqual(2, keysSeenByRemainingHandler.Count);
                Verify.IsTrue(string.IsNullOrEmpty(keysSeenByRemainingHandler[0]), "TemplateKey starts empty for the first element.");
                Verify.IsTrue(string.IsNullOrEmpty(keysSeenByRemainingHandler[1]), "TemplateKey starts empty again for the second element (not left over from the first).");
            });
        }

        // Scenario: use a DataTemplateSelector that returns null for an item and throws InvalidOperationException from the
        //           container overload that ItemsRepeater tries next.
        // Expected: layout fails with that exception's HRESULT (COR_E_INVALIDOPERATION), not a generic invalid-argument error.
        // A failure means: errors raised by an app's template selector would be swallowed or replaced, hiding the real cause.
        [TestMethod]
        [TestProperty("Description", "Verifies an error other than E_INVALIDARG thrown by DataTemplateSelector.SelectTemplate(item, container) is propagated by layout.")]
        public void VerifySelectorErrorIsPropagated()
        {
            RunOnUIThread.Execute(() =>
            {
                var repeater = new ItemsRepeater() {
                    ItemsSource = Enumerable.Range(0, 3),
                    ItemTemplate = new ThrowingContainerSelector()
                };
                Content = repeater;

                int hresult = CaptureHResult(() => Content.UpdateLayout());
                // Set content to null so the test app does not try to run layout again.
                Content = null;
                Verify.AreEqual(COR_E_INVALIDOPERATION, hresult);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that GC finalization of RecyclingElementFactory and C#-derived RecyclingElementFactoryDerived instances marshals cleanup to the UI thread without leaking TrackerPtrs (triggers ValidateTrackerPtrs assertion in debug XAML builds without the fix).")]
        public void VerifyRecyclingElementFactoryFinalizationMarshalsCleanupToUIThread()
        {
            var factoryRef = CreateAndUseRecyclingElementFactory(useDerivedFactory: false);
            var derivedFactoryRef = CreateAndUseRecyclingElementFactory(useDerivedFactory: true);

            for (int gcPass = 0; gcPass < 4; gcPass++)
            {
                GC.Collect();
                GC.WaitForPendingFinalizers();
                GC.Collect();

                // Pump the UI thread so queued final releases and PerFrameCallback tracker validation execute.
                RunOnUIThread.Execute(() => { });
                IdleSynchronizer.Wait();
            }

            Verify.IsFalse(factoryRef.IsAlive, "Expected RecyclingElementFactory instance to be collected.");
            Verify.IsFalse(derivedFactoryRef.IsAlive, "Expected C#-derived RecyclingElementFactory instance to be collected.");
        }

        [DllImport("kernel32.dll", ExactSpelling = true)]
        private static extern uint GetCurrentThreadId();

        [DllImport("kernel32.dll", ExactSpelling = true, CharSet = CharSet.Unicode)]
        private static extern IntPtr CreateEventW(IntPtr lpEventAttributes, [MarshalAs(UnmanagedType.Bool)] bool bManualReset, [MarshalAs(UnmanagedType.Bool)] bool bInitialState, string lpName);

        [DllImport("kernel32.dll", ExactSpelling = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool SetEvent(IntPtr hEvent);

        [DllImport("kernel32.dll", ExactSpelling = true)]
        private static extern uint WaitForSingleObject(IntPtr hHandle, uint dwMilliseconds);

        [DllImport("kernel32.dll", ExactSpelling = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool CloseHandle(IntPtr hObject);

        [TestMethod]
        [TestProperty("Description", "Verifies that resolving a native IWeakReference to ElementFactory before a queued off-thread final_release callback runs keeps the factory alive until the reacquired owner releases it.")]
        public unsafe void VerifyOffThreadReleaseHonorsReacquiredNativeWeakReference()
        {
            IntPtr weakRef = IntPtr.Zero;
            IntPtr revived = IntPtr.Zero;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    IntPtr inner = IntPtr.Zero;
                    IntPtr instance = IntPtr.Zero;
                    IntPtr weakRefSource = IntPtr.Zero;
                    IntPtr releaseDoneEvent = IntPtr.Zero;

                    try
                    {
                        uint uiThreadId = GetCurrentThreadId();
                        var activationFactory = global::WinRT.ActivationFactory.Get("Microsoft.UI.Xaml.Controls.ElementFactory");
                        Guid iidElementFactoryFactory = new Guid("D892556F-A875-534F-8D7F-681803342732");
                        int hr = Marshal.QueryInterface(activationFactory.ThisPtr, ref iidElementFactoryFactory, out IntPtr elementFactoryFactory);
                        Verify.AreEqual(0, hr, "QI IElementFactoryFactory");

                        try
                        {
                            // IElementFactoryFactory::CreateInstance is vtable slot 6.
                            void** factoryVtbl = *(void***)elementFactoryFactory;
                            hr = ((delegate* unmanaged[Stdcall]<IntPtr, IntPtr, IntPtr*, IntPtr*, int>)factoryVtbl[6])(
                                elementFactoryFactory, IntPtr.Zero, &inner, &instance);
                            Verify.AreEqual(0, hr, "IElementFactoryFactory::CreateInstance");
                        }
                        finally
                        {
                            Marshal.Release(elementFactoryFactory);
                        }

                        if (inner != IntPtr.Zero)
                        {
                            Marshal.Release(inner);
                            inner = IntPtr.Zero;
                        }

                        Guid iidWeakReferenceSource = new Guid("00000038-0000-0000-C000-000000000046");
                        hr = Marshal.QueryInterface(instance, ref iidWeakReferenceSource, out weakRefSource);
                        Verify.AreEqual(0, hr, "QI IWeakReferenceSource");

                        // IWeakReferenceSource::GetWeakReference is vtable slot 3.
                        IntPtr localWeakRef = IntPtr.Zero;
                        void** weakSourceVtbl = *(void***)weakRefSource;
                        hr = ((delegate* unmanaged[Stdcall]<IntPtr, IntPtr*, int>)weakSourceVtbl[3])(weakRefSource, &localWeakRef);
                        Verify.AreEqual(0, hr, "IWeakReferenceSource::GetWeakReference");
                        Verify.AreNotEqual(IntPtr.Zero, localWeakRef, "Expected non-null IWeakReference");
                        weakRef = localWeakRef;

                        Marshal.Release(weakRefSource);
                        weakRefSource = IntPtr.Zero;

                        // Release the sole strong reference on a dedicated background thread and wait with raw
                        // WaitForSingleObject (never Task.Wait/Thread.Join, which can inline onto the UI thread
                        // or pump STA DispatcherQueue messages before IWeakReference::Resolve runs).
                        releaseDoneEvent = CreateEventW(IntPtr.Zero, true, false, null);
                        Verify.AreNotEqual(IntPtr.Zero, releaseDoneEvent, "CreateEventW");

                        IntPtr offThreadPtr = instance;
                        instance = IntPtr.Zero;
                        uint releasedThreadId = 0;
                        var releaseThread = new global::System.Threading.Thread(() =>
                        {
                            try
                            {
                                releasedThreadId = GetCurrentThreadId();
                                Marshal.Release(offThreadPtr);
                            }
                            finally
                            {
                                SetEvent(releaseDoneEvent);
                            }
                        });
                        releaseThread.IsBackground = true;
                        releaseThread.Start();

                        uint waitResult = WaitForSingleObject(releaseDoneEvent, 10000);
                        Verify.AreEqual(0u, waitResult, "WaitForSingleObject for off-thread release");
                        Verify.AreNotEqual(uiThreadId, releasedThreadId, "Expected release to run off the UI thread");

                        // Resolve the projected weak reference before the queued UI-thread callback runs.
                        Guid iidInspectable = new Guid("AF86E2E0-B12D-4C6A-9C5A-D7AA65101E90");
                        IntPtr localRevived = IntPtr.Zero;
                        void** weakRefVtbl = *(void***)localWeakRef;
                        hr = ((delegate* unmanaged[Stdcall]<IntPtr, Guid*, IntPtr*, int>)weakRefVtbl[3])(
                            localWeakRef, &iidInspectable, &localRevived);
                        Verify.AreEqual(0, hr, "IWeakReference::Resolve before queued callback");
                        Verify.AreNotEqual(IntPtr.Zero, localRevived, "Expected projected weak reference to resolve before queued callback ran");
                        revived = localRevived;
                    }
                    finally
                    {
                        if (releaseDoneEvent != IntPtr.Zero)
                        {
                            CloseHandle(releaseDoneEvent);
                        }
                        if (weakRefSource != IntPtr.Zero)
                        {
                            Marshal.Release(weakRefSource);
                        }
                        if (inner != IntPtr.Zero)
                        {
                            Marshal.Release(inner);
                        }
                        if (instance != IntPtr.Zero)
                        {
                            Marshal.Release(instance);
                        }
                    }
                });

                if (revived == IntPtr.Zero)
                {
                    return;
                }

                // Pump the UI thread so the queued off-thread final_release callback executes.
                RunOnUIThread.Execute(() => { });
                IdleSynchronizer.Wait();

                // The reacquired strong owner must still be alive and valid after the queued callback ran,
                // and releasing it must tear down the factory and disconnect the weak reference.
                RunOnUIThread.Execute(() =>
                {
                    Guid iidInspectable = new Guid("AF86E2E0-B12D-4C6A-9C5A-D7AA65101E90");
                    void** weakRefVtbl = *(void***)weakRef;

                    IntPtr probe = IntPtr.Zero;
                    int hr = ((delegate* unmanaged[Stdcall]<IntPtr, Guid*, IntPtr*, int>)weakRefVtbl[3])(
                        weakRef, &iidInspectable, &probe);
                    Verify.AreEqual(0, hr, "IWeakReference::Resolve after queued callback");
                    Verify.AreNotEqual(IntPtr.Zero, probe, "Expected factory to remain alive while reacquired owner holds a strong reference");
                    if (probe != IntPtr.Zero)
                    {
                        Marshal.Release(probe);
                    }

                    // Call IInspectable::GetRuntimeClassName (vtable slot 4) directly so no managed RCW AddRef outlives revived.
                    IntPtr rawClassName = IntPtr.Zero;
                    try
                    {
                        void** inspectableVtbl = *(void***)revived;
                        hr = ((delegate* unmanaged[Stdcall]<IntPtr, IntPtr*, int>)inspectableVtbl[4])(revived, &rawClassName);
                        Verify.AreEqual(0, hr, "IInspectable::GetRuntimeClassName on revived factory");
                        string className = global::WinRT.MarshalString.FromAbi(rawClassName);
                        Verify.AreEqual("Microsoft.UI.Xaml.Controls.ElementFactory", className);
                    }
                    finally
                    {
                        global::WinRT.MarshalString.DisposeAbi(rawClassName);
                    }

                    int remainingRefs = Marshal.Release(revived);
                    revived = IntPtr.Zero;
                    Verify.AreEqual(0, remainingRefs, "Expected releasing the reacquired owner to be the final release");

                    IntPtr afterRelease = IntPtr.Zero;
                    hr = ((delegate* unmanaged[Stdcall]<IntPtr, Guid*, IntPtr*, int>)weakRefVtbl[3])(
                        weakRef, &iidInspectable, &afterRelease);
                    if (afterRelease != IntPtr.Zero)
                    {
                        Marshal.Release(afterRelease);
                    }
                    Verify.AreEqual(0, hr, "IWeakReference::Resolve after final release");
                    Verify.AreEqual(IntPtr.Zero, afterRelease, "Expected factory to be destroyed once reacquired owner released it");
                });
            }
            finally
            {
                if (revived != IntPtr.Zero)
                {
                    RunOnUIThread.Execute(() => Marshal.Release(revived));
                }
                if (weakRef != IntPtr.Zero)
                {
                    Marshal.Release(weakRef);
                }
            }
        }

        [global::System.Runtime.CompilerServices.MethodImpl(global::System.Runtime.CompilerServices.MethodImplOptions.NoInlining)]
        private WeakReference CreateAndUseRecyclingElementFactory(bool useDerivedFactory)
        {
            RecyclingElementFactory factory = null;

            RunOnUIThread.Execute(() =>
            {
                factory = useDerivedFactory
                    ? new RecyclingElementFactoryDerived()
                    : new RecyclingElementFactory();

                factory.RecyclePool = new RecyclePool();
                factory.Templates["Text"] = (DataTemplate)XamlReader.Load("<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock/></DataTemplate>");
                factory.Templates["Button"] = (DataTemplate)XamlReader.Load("<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Button/></DataTemplate>");
                factory.SelectTemplateKey += (sender, args) =>
                {
                    args.TemplateKey = "Text";
                };

                var owner = new StackPanel();
                var element = factory.GetElement(new ElementFactoryGetArgs() { Data = 1, Parent = owner });
                Verify.IsTrue(element is TextBlock);
            });

            IdleSynchronizer.Wait();

            return new WeakReference(factory);
        }

        // The tests below check that an ItemsRepeater is destroyed once it is removed and dropped, also when some of its
        // elements were recycled. A recycled element stays a child of its repeater, so the pool that holds the element must
        // not keep the repeater alive.

        [TestMethod]
        [TestProperty("Description", "Verifies that an ItemsRepeater with recycled elements is destroyed when only the repeater uses its DataTemplate.")]
        public void VerifyRepeaterWithDataTemplateIsDestroyed()
        {
            VerifyRepeaterIsDestroyed(repeater => CreateItemTemplate());
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that an ItemsRepeater with recycled elements is destroyed when its item template is a DataTemplateSelector that keeps its templates.")]
        public void VerifyRepeaterWithDataTemplateSelectorIsDestroyed()
        {
            VerifyRepeaterIsDestroyed(repeater => CreateSelector());
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that an ItemsRepeater is destroyed when its DataTemplateSelector references it.")]
        public void VerifyRepeaterReferencedByItsDataTemplateSelectorIsDestroyed()
        {
            VerifyRepeaterIsDestroyed(repeater =>
            {
                var selector = CreateSelector();
                selector.Owner = repeater;
                return selector;
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that an ItemsRepeater is destroyed when its custom element factory recycles elements into its own RecyclePool.")]
        public void VerifyRepeaterWithPoolingElementFactoryIsDestroyed()
        {
            VerifyRepeaterIsDestroyed(repeater => new PoolingElementFactory());
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that an ItemsRepeater is destroyed when its custom element factory references it.")]
        public void VerifyRepeaterReferencedByItsElementFactoryIsDestroyed()
        {
            VerifyRepeaterIsDestroyed(repeater => new ParentCachingElementFactory());
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that a DataTemplate that outlives an ItemsRepeater, for example an application resource, doesn't keep it alive.")]
        public void VerifyRepeaterIsDestroyedWhenItsDataTemplateLivesOn()
        {
            VerifyRepeaterIsDestroyedWhenItsItemTemplateLivesOn(CreateItemTemplate);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that a DataTemplateSelector that outlives an ItemsRepeater doesn't keep it alive.")]
        public void VerifyRepeaterIsDestroyedWhenItsDataTemplateSelectorLivesOn()
        {
            VerifyRepeaterIsDestroyedWhenItsItemTemplateLivesOn(CreateSelector);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that a RecyclingElementFactory with several templates that outlives an ItemsRepeater doesn't keep it alive.")]
        public void VerifyRepeaterIsDestroyedWhenItsRecyclingElementFactoryLivesOn()
        {
            VerifyRepeaterIsDestroyedWhenItsItemTemplateLivesOn(() =>
            {
                var factory = new RecyclingElementFactory() { RecyclePool = new RecyclePool() };
                factory.Templates["even"] = CreateItemTemplate();
                factory.Templates["odd"] = CreateItemTemplate();
                factory.SelectTemplateKey += (sender, args) => args.TemplateKey = (int)args.DataContext % 2 == 0 ? "even" : "odd";
                return factory;
            });
        }

        // Scenario: the app holds on to a recycled element, but not to the repeater it belongs to. Then another repeater uses
        //           the same template.
        // Expected: the first repeater is destroyed, and the second one shows its items.
        // A failure means: the pool handed out an element that can't be added to the second repeater.
        [TestMethod]
        [TestProperty("Description", "Verifies that a DataTemplate can be used again after an ItemsRepeater was destroyed while the app holds one of its recycled elements.")]
        public void VerifyDataTemplateIsUsableWhenRecycledElementOutlivesItsRepeater()
        {
            DataTemplate template = null;
            UIElement recycledElement = null;
            RunOnUIThread.Execute(() => template = CreateItemTemplate());

            VerifyRepeaterIsDestroyed(repeater => template, repeater => recycledElement = repeater.TryGetElement(4));
            Verify.IsNotNull(recycledElement);
            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(RecyclePool.GetPoolInstance(template).TryGetElement(string.Empty), "The pool must not hand out elements of a destroyed repeater.");
            });
            VerifyItemsAreShownAndRecycled(template);

            GC.KeepAlive(recycledElement);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that a recycled element that references its ItemsRepeater doesn't keep it alive through a DataTemplate that lives on.")]
        public void VerifyRepeaterReferencedByItsRecycledElementIsDestroyed()
        {
            DataTemplate template = null;
            RunOnUIThread.Execute(() => template = CreateItemTemplate());

            VerifyRepeaterIsDestroyed(repeater => template, repeater => ((FrameworkElement)repeater.TryGetElement(4)).Tag = repeater);
            VerifyItemsAreShownAndRecycled(template);

            GC.KeepAlive(template);
        }

        // Scenario: an ItemCollectionTransitionProvider outlives the repeater that used it. Then another repeater uses it to
        //           remove an item.
        // Expected: the provider notifies the second repeater, which recycles the element.
        // A failure means: the provider still notifies the destroyed repeater. That can crash.
        [TestMethod]
        [TestProperty("Description", "Verifies that an ItemCollectionTransitionProvider can be used again after an ItemsRepeater that used it was destroyed.")]
        public void VerifyTransitionProviderIsUsableAfterItsRepeaterIsDestroyed()
        {
            ItemCollectionTransitionProviderDerived provider = null;
            ObservableCollection<int> items = null;
            ItemsRepeater secondRepeater = null;
            UIElement removedElement = null;
            var removed = new ManualResetEvent(false);

            RunOnUIThread.Execute(() => provider = new ItemCollectionTransitionProviderDerived());
            VerifyRepeaterIsDestroyed(repeater =>
            {
                repeater.ItemTransitionProvider = provider;
                return CreateItemTemplate();
            });

            RunOnUIThread.Execute(() =>
            {
                items = new ObservableCollection<int>(Enumerable.Range(0, 5));
                secondRepeater = new ItemsRepeater() { ItemsSource = items, ItemTemplate = CreateItemTemplate(), ItemTransitionProvider = provider };
                Content = secondRepeater;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                provider.ShouldAnimateFunc = transition => transition.Operation == ItemCollectionTransitionOperation.Remove;
                provider.TransitionCompleted += (sender, args) =>
                {
                    if (args.Transition.Operation == ItemCollectionTransitionOperation.Remove)
                    {
                        removed.Set();
                    }
                };
                removedElement = secondRepeater.TryGetElement(4);
                items.RemoveAt(4);
            });
            Verify.IsTrue(removed.WaitOne(DefaultWaitTimeInMS), "The removal should complete.");
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                provider.ShouldAnimateFunc = null;
                items.Add(6);
                Content.UpdateLayout();
                Verify.AreSame(removedElement, secondRepeater.TryGetElement(4), "The removed element should be recycled and reused.");
                Content = null;
            });
        }

        // Scenario: a custom element factory puts an element in a pool that isn't a child of the repeater, for example only
        //           the content of the recycled element.
        // Expected: the pool keeps the element alive, because nothing else does.
        // A failure means: custom element factories that pool such elements would have to create them again.
        [TestMethod]
        [TestProperty("Description", "Verifies that RecyclePool keeps an element alive when it isn't a child of the ItemsRepeater that owns it.")]
        public void VerifyRecyclePoolKeepsElementThatIsNotInItsRepeater()
        {
            RecyclePool pool = null;
            ItemsRepeater repeater = null;
            RunOnUIThread.Execute(() =>
            {
                pool = new RecyclePool();
                repeater = new ItemsRepeater();
                Content = repeater;
                pool.PutElement(new TextBlock() { Text = "Pooled" }, string.Empty, repeater);
            });
            CollectGarbage();
            CollectGarbage();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Pooled", ((TextBlock)pool.TryGetElement(string.Empty, repeater))?.Text);
                Content = null;
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that RadioButtons is destroyed when elements of its ItemTemplate were recycled.")]
        public void VerifyRadioButtonsWithItemTemplateIsDestroyed()
        {
            // See VerifyRepeaterIsDestroyed for why this checks the items source.
            WeakReference source = null;
            RunOnUIThread.Execute(() =>
            {
                var items = new KeyedItems(Enumerable.Range(0, 5));
                source = new WeakReference(items);
                Content = new RadioButtons()
                {
                    ItemsSource = items,
                    ItemTemplate = XamlReader.Load("<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><RadioButton Content='{Binding}'/></DataTemplate>")
                };
            });
            IdleSynchronizer.Wait();
            CollectGarbage();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(source.IsAlive, "The items source must live as long as RadioButtons.");
                ((KeyedItems)source.Target).RemoveAt(4);
                Content.UpdateLayout();
                Content = null;
            });
            IdleSynchronizer.Wait();

            for (int i = 0; i < 10 && source.IsAlive; i++)
            {
                CollectGarbage();
            }

            Verify.IsFalse(source.IsAlive, "The native repeater should be destroyed and release its items source.");
        }

        // Scenario: two repeaters share a DataTemplate. The first one loses its items, then the second one gets items. Only
        //           the repeaters keep the recycled elements alive in between, during a garbage collection. The first repeater
        //           is in the live tree in one case, and outside of it in the other. The elements are a native type in one
        //           case, and a managed type in the other.
        // Expected: the second repeater reuses the elements of the first one, and becomes their parent.
        // A failure means: elements are no longer reused across repeaters, or are reused while they still have another parent.
        [TestMethod]
        [TestProperty("Description", "Verifies that repeaters that share a DataTemplate reuse each other's recycled elements, also after a garbage collection.")]
        public void VerifyRepeatersThatShareDataTemplateReuseElements()
        {
            VerifyRepeatersThatShareDataTemplateReuseElements(() => new TextBlock(), isFirstRepeaterInTree: true);
            VerifyRepeatersThatShareDataTemplateReuseElements(() => new TextBlock(), isFirstRepeaterInTree: false);
            VerifyRepeatersThatShareDataTemplateReuseElements(() => new ManagedElement(), isFirstRepeaterInTree: true);
            VerifyRepeatersThatShareDataTemplateReuseElements(() => new ManagedElement(), isFirstRepeaterInTree: false);
        }

        private void VerifyRepeatersThatShareDataTemplateReuseElements(Func<FrameworkElement> createElement, bool isFirstRepeaterInTree)
        {
            const int numItems = 5;
            var firstItems = new ObservableCollection<int>(Enumerable.Range(0, numItems));
            var secondItems = new ObservableCollection<int>();
            ItemsRepeater firstRepeater = null;
            ItemsRepeater secondRepeater = null;
            int createdElements = 0;
            int createdElementsBeforeReuse = 0;

            RunOnUIThread.Execute(() =>
            {
                var template = new DataTemplate(() =>
                {
                    var element = createElement();
                    element.Height = 20;
                    createdElements++;
                    return element;
                });
                firstRepeater = new ItemsRepeater() { ItemsSource = firstItems, ItemTemplate = template };
                secondRepeater = new ItemsRepeater() { ItemsSource = secondItems, ItemTemplate = template };
                var panel = new StackPanel();
                panel.Children.Add(firstRepeater);
                panel.Children.Add(secondRepeater);
                Content = panel;
                Content.UpdateLayout();
                Verify.AreEqual(numItems, VisualTreeHelper.GetChildrenCount(firstRepeater));

                if (!isFirstRepeaterInTree)
                {
                    panel.Children.Remove(firstRepeater);
                }

                firstItems.Clear();
                Content.UpdateLayout();
                createdElementsBeforeReuse = createdElements;
            });

            CollectGarbage();
            CollectGarbage();

            RunOnUIThread.Execute(() =>
            {
                foreach (int i in Enumerable.Range(0, numItems))
                {
                    secondItems.Add(i);
                }
                Content.UpdateLayout();

                Verify.AreEqual(createdElementsBeforeReuse, createdElements, "All the elements should come from the first repeater.");
                Verify.AreEqual(numItems, VisualTreeHelper.GetChildrenCount(secondRepeater));
                for (int i = 0; i < numItems; i++)
                {
                    var element = (FrameworkElement)secondRepeater.TryGetElement(i);
                    Verify.AreSame(secondRepeater, element.Parent);
                    Verify.AreEqual(i, element.DataContext);
                }
                Content = null;
            });

            GC.KeepAlive(firstRepeater);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that SelectTemplateKey handlers can keep their arguments, and can make the same factory select another template.")]
        public void VerifySelectTemplateKeyArgsBelongToOneRequest()
        {
            RunOnUIThread.Execute(() =>
            {
                var factory = new RecyclingElementFactory() { RecyclePool = new RecyclePool() };
                factory.Templates["even"] = CreateItemTemplate();
                factory.Templates["odd"] = (DataTemplate)XamlReader.Load("<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Button/></DataTemplate>");
                var owner = new StackPanel();
                SelectTemplateEventArgs firstArgs = null;
                factory.SelectTemplateKey += (sender, args) =>
                {
                    int data = (int)args.DataContext;
                    firstArgs ??= args;
                    if (data == 0)
                    {
                        sender.GetElement(new ElementFactoryGetArgs() { Data = 1, Parent = new StackPanel() });
                    }

                    Verify.AreEqual(data, args.DataContext);
                    args.TemplateKey = data % 2 == 0 ? "even" : "odd";
                };

                var element = factory.GetElement(new ElementFactoryGetArgs() { Data = 0, Parent = owner });
                Verify.IsTrue(element is TextBlock);
                Verify.AreEqual(0, firstArgs.DataContext);
                Verify.AreSame(owner, firstArgs.Owner);
            });
        }

        private void VerifyRepeaterIsDestroyedWhenItsItemTemplateLivesOn(Func<object> createItemTemplate)
        {
            object itemTemplate = null;
            RunOnUIThread.Execute(() => itemTemplate = createItemTemplate());

            VerifyRepeaterIsDestroyed(repeater => itemTemplate);
            VerifyItemsAreShownAndRecycled(itemTemplate);

            // Without this, the item template could be collected before the repeater, and the test would prove nothing.
            GC.KeepAlive(itemTemplate);
        }

        // Shows a repeater, recycles some of its elements, removes it, and checks that the native object is destroyed.
        // onShown can look at the repeater before that, but must not keep it alive.
        private void VerifyRepeaterIsDestroyed(Func<ItemsRepeater, object> getItemTemplate, Action<ItemsRepeater> onShown = null)
        {
            // A weak reference to the repeater isn't enough. It only tells whether the managed wrapper was collected, and
            // that happens even when the native repeater leaks. But the native repeater owns the ItemsSourceView it creates
            // for its items source, and that one holds a source with an IKeyIndexMapping with a plain COM reference until it
            // is destroyed. So the source can only be collected once the native repeater is gone.
            WeakReference source = null;

            RunOnUIThread.Execute(() =>
            {
                var items = new KeyedItems(Enumerable.Range(0, 5));
                source = new WeakReference(items);
                var repeater = new ItemsRepeater() { ItemsSource = items };
                repeater.ItemTemplate = getItemTemplate(repeater);
                Content = repeater;
            });
            IdleSynchronizer.Wait();
            CollectGarbage();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(source.IsAlive, "The items source must live as long as the repeater.");

                var repeater = (ItemsRepeater)Content;
                Verify.IsNotNull(repeater.TryGetElement(4));
                onShown?.Invoke(repeater);

                int childrenCount = VisualTreeHelper.GetChildrenCount(repeater);
                var items = (KeyedItems)source.Target;
                items.RemoveAt(4);
                items.RemoveAt(3);
                Content.UpdateLayout();
                Verify.IsNull(repeater.TryGetElement(3));
                Verify.AreEqual(childrenCount, VisualTreeHelper.GetChildrenCount(repeater), "Recycled elements stay in their repeater.");

                Content = null;
            });
            IdleSynchronizer.Wait();

            for (int i = 0; i < 10 && source.IsAlive; i++)
            {
                CollectGarbage();
            }

            Verify.IsFalse(source.IsAlive, "The native repeater should be destroyed and release its items source.");
        }

        private void VerifyItemsAreShownAndRecycled(object itemTemplate)
        {
            RunOnUIThread.Execute(() =>
            {
                var items = new ObservableCollection<int>(Enumerable.Range(0, 5));
                var repeater = new ItemsRepeater() { ItemsSource = items, ItemTemplate = itemTemplate };
                Content = repeater;
                Content.UpdateLayout();

                var recycledElement = repeater.TryGetElement(4);
                items.RemoveAt(4);
                Content.UpdateLayout();
                items.Add(6);
                Content.UpdateLayout();
                Verify.AreSame(recycledElement, repeater.TryGetElement(4), "The recycled element should be reused.");

                for (int i = 0; i < items.Count; i++)
                {
                    var element = (TextBlock)repeater.TryGetElement(i);
                    Verify.AreSame(repeater, element.Parent);
                    Verify.AreEqual(items[i].ToString(), element.Text);
                }
                Content = null;
            });
        }

        private static void CollectGarbage()
        {
            GC.Collect();
            GC.WaitForPendingFinalizers();
            GC.Collect();
            IdleSynchronizer.Wait();
        }

        private static DataTemplate CreateItemTemplate()
        {
            return (DataTemplate)XamlReader.Load("<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='{Binding}' Height='20'/></DataTemplate>");
        }

        private static SelectorWithOwner CreateSelector()
        {
            return new SelectorWithOwner() { TemplateEven = CreateItemTemplate(), TemplateOdd = CreateItemTemplate() };
        }

        private sealed partial class SelectorWithOwner : MySelector
        {
            public ItemsRepeater Owner { get; set; }
        }

        private sealed partial class ManagedElement : ContentControl
        {
        }

        private sealed partial class PoolingElementFactory : IElementFactory
        {
            private readonly RecyclePool _pool = new RecyclePool();
            private readonly DataTemplate _template = CreateItemTemplate();

            public UIElement GetElement(ElementFactoryGetArgs args)
            {
                return _pool.TryGetElement(string.Empty, args.Parent) ?? (UIElement)_template.LoadContent();
            }

            public void RecycleElement(ElementFactoryRecycleArgs args)
            {
                _pool.PutElement(args.Element, string.Empty, args.Parent);
            }
        }

        private sealed partial class ParentCachingElementFactory : IElementFactory
        {
            private readonly DataTemplate _template = CreateItemTemplate();
            private UIElement _parent;

            public UIElement GetElement(ElementFactoryGetArgs args)
            {
                _parent ??= args.Parent;
                Verify.AreSame(_parent, args.Parent);
                return (UIElement)_template.LoadContent();
            }

            public void RecycleElement(ElementFactoryRecycleArgs args)
            {
            }
        }

        private partial class ThrowingContainerSelector : DataTemplateSelector
        {
            protected override DataTemplate SelectTemplateCore(object item)
            {
                return null;
            }

            protected override DataTemplate SelectTemplateCore(object item, DependencyObject container)
            {
                throw new InvalidOperationException("Selector failure");
            }
        }

        private static int CaptureHResult(Action action)
        {
            try
            {
                action();
            }
            catch (Exception e)
            {
                Log.Comment($"Caught {e.GetType().Name}: HResult=0x{e.HResult:X8} '{e.Message}'");
                return e.HResult;
            }
            return 0;
        }

        private List<UIElement> GetAllElementsFromPool(RecyclePool pool, string key="")
        {
            List<UIElement> elements = new List<UIElement>();
            bool poolEmpty = false;
            while(!poolEmpty)
            {
                var next = pool.TryGetElement(key);
                if(next != null)
                {
                    elements.Add(next);
                }

                poolEmpty = next == null;
            }

            return elements;
        }
    }

    public partial class MySelector : DataTemplateSelector
    {
        public DataTemplate TemplateOdd { get; set; }

        public DataTemplate TemplateEven { get; set; }

        protected override DataTemplate SelectTemplateCore(object item)
        {
            return (((int)item) % 2 == 0) ? TemplateEven : TemplateOdd;
        }
    }

    public partial class MyContainerSelector : DataTemplateSelector
    {
        public DataTemplate TemplateOdd { get; set; }

        public DataTemplate TemplateEven { get; set; }

        protected override DataTemplate SelectTemplateCore(object item, DependencyObject container)
        {
            return (((int)item) % 2 == 0) ? TemplateEven : TemplateOdd;
        }

    }

    // A native ItemsRepeater keeps an items source of this type alive until it is destroyed. See
    // ItemTemplateTests.VerifyRepeaterIsDestroyed.
    public partial class KeyedItems : ObservableCollection<int>, IKeyIndexMapping
    {
        public KeyedItems(IEnumerable<int> items) : base(items)
        {
        }

        public string KeyFromIndex(int index) => this[index].ToString();

        public int IndexFromKey(string key) => IndexOf(int.Parse(key));
    }

    // An app-style ItemsRepeater subclass created only from code (not referenced from XAML). ElementName lookup
    // in its ItemTemplate must work as it does for ItemsRepeater.
    public partial class DerivedItemsRepeater : ItemsRepeater
    {
    }
}
