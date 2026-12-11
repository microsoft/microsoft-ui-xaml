// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using MUXControlsTestApp.Utilities;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using System;
using System.Collections.Generic;
using WEX.TestExecution;
using WEX.TestExecution.Markup;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.NavigationView41BTestHelpers;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public partial class NavigationView41BItemPresentationTests : ApiTestBase
    {
        [TestMethod]
        public void FixedContainerStyleWinsAndSelectorMayDeclineAnItem()
        {
            var snapshots = new List<(string Styled, string Other, string Fallback, bool HasSelection, int SelectorCalls)>();
            ObserveContainerStyles(snapshots);
            Verify.AreEqual(2, snapshots.Count, "Observe the selector and fixed-style paths.");
            if (snapshots.Count != 2)
            {
                return;
            }
            Verify.AreEqual("selected-style", snapshots[0].Styled);
            Verify.AreEqual("other-style", snapshots[0].Other);
            Verify.IsNull(snapshots[0].Fallback, "Declining an item must not apply a style intended for a different item.");
            Verify.IsGreaterThanOrEqual(snapshots[0].SelectorCalls, 3, "The selector must be consulted for all three items, including the declined item.");
            Verify.AreEqual("fixed-style", snapshots[1].Styled);
            Verify.AreEqual("fixed-style", snapshots[1].Other);
            Verify.AreEqual("fixed-style", snapshots[1].Fallback);
            Verify.AreEqual(0, snapshots[1].SelectorCalls, "A fixed style must bypass the app's selector, not call it and discard its result.");
            Verify.IsFalse(snapshots[0].HasSelection, "Preparing selector-styled containers must not select an item.");
            Verify.IsFalse(snapshots[1].HasSelection, "Preparing fixed-style containers must not select an item.");
        }

        private void ObserveContainerStyles(List<(string Styled, string Other, string Fallback, bool HasSelection, int SelectorCalls)> snapshots)
        {
            RunOnUIThread.Execute(() =>
            {
                foreach (bool fixedStyle in new[] { false, true })
                {
                    var nav = CreateLeftNavigation();
                    var selector = new ContainerStyleSelector(MakeContainerStyle("selected-style"),
                        MakeContainerStyle("other-style"));
                    nav.MenuItemContainerStyleSelector = selector;
                    if (fixedStyle)
                    {
                        nav.MenuItemContainerStyle = MakeContainerStyle("fixed-style");
                    }

                    nav.MenuItemsSource = new[] { "styled", "other", "default" };
                    Content = nav;
                    try
                    {
                        nav.UpdateLayout();
                        var styled = nav.ContainerFromMenuItem("styled") as NavigationViewItem;
                        var other = nav.ContainerFromMenuItem("other") as NavigationViewItem;
                        var fallback = nav.ContainerFromMenuItem("default") as NavigationViewItem;
                        Verify.IsNotNull(styled);
                        Verify.IsNotNull(other);
                        Verify.IsNotNull(fallback);
                        if (styled == null || other == null || fallback == null)
                        {
                            return;
                        }
                        snapshots.Add(((string)styled.Tag, (string)other.Tag, (string)fallback.Tag, nav.SelectedItem != null, selector.CallCount));
                        Verify.AreEqual("styled", nav.MenuItemFromContainer(styled));
                        Verify.AreEqual("other", nav.MenuItemFromContainer(other));
                        Verify.AreEqual("default", nav.MenuItemFromContainer(fallback));
                        Verify.IsTrue(styled.IsEnabled && other.IsEnabled && fallback.IsEnabled);
                        if (!fixedStyle)
                        {
                            Verify.IsTrue(selector.StyledContainer == styled);
                            Verify.IsTrue(selector.OtherContainer == other);
                            Verify.IsTrue(selector.DeclinedContainer == fallback,
                                "The selector must receive the real container even when it returns no style.");
                        }
                    }
                    finally
                    {
                        Content = null;
                    }
                }
            });
        }

        [TestMethod]
        public void FixedMenuTemplateTakesPrecedenceOverSelector()
        {
            var snapshots = new List<(string FirstMarker, string SecondMarker, string FirstContent, string SecondContent,
                bool HasSelection, int SelectorCalls)>();
            ObserveMenuTemplates(snapshots);
            Verify.AreEqual(3, snapshots.Count, "Observe the selector alone and both setter orders.");
            if (snapshots.Count != 3)
            {
                return;
            }
            Verify.AreEqual("selector-a", snapshots[0].FirstMarker);
            Verify.AreEqual("selector-b", snapshots[0].SecondMarker);
            Verify.IsGreaterThan(snapshots[0].SelectorCalls, 0, "The selector-only control must actually dispatch selector callbacks.");
            Verify.AreEqual("fixed-template", snapshots[1].FirstMarker, "The fixed template wins when set second.");
            Verify.AreEqual("fixed-template", snapshots[1].SecondMarker);
            Verify.AreEqual(0, snapshots[1].SelectorCalls, "A fixed template assigned second must bypass the selector.");
            Verify.AreEqual("fixed-template", snapshots[2].FirstMarker, "Setting the selector second must not override the fixed template.");
            Verify.AreEqual("fixed-template", snapshots[2].SecondMarker);
            Verify.AreEqual(0, snapshots[2].SelectorCalls, "A fixed template assigned first must bypass the selector.");
            foreach (var snapshot in snapshots)
            {
                Verify.AreEqual("A", snapshot.FirstContent);
                Verify.AreEqual("B", snapshot.SecondContent);
                Verify.IsFalse(snapshot.HasSelection);
            }
        }

        private void ObserveMenuTemplates(List<(string FirstMarker, string SecondMarker, string FirstContent, string SecondContent,
            bool HasSelection, int SelectorCalls)> snapshots)
        {
            RunOnUIThread.Execute(() =>
            {
                var configurations = new[]
                {
                    (UseFixedTemplate: false, SelectorFirst: true),
                    (UseFixedTemplate: true, SelectorFirst: true),
                    (UseFixedTemplate: true, SelectorFirst: false)
                };
                foreach (var configuration in configurations)
                {
                    var nav = CreateLeftNavigation();
                    var selector = new MenuTemplateSelector(LoadMarkedItemTemplate("selector-a"), LoadMarkedItemTemplate("selector-b"));
                    if (configuration.UseFixedTemplate && !configuration.SelectorFirst)
                    {
                        nav.MenuItemTemplate = LoadMarkedItemTemplate("fixed-template");
                        Verify.IsNotNull(nav.MenuItemTemplate);
                        Verify.IsNull(nav.MenuItemTemplateSelector, "In the fixed-first case the selector is not assigned yet.");
                    }
                    nav.MenuItemTemplateSelector = selector;
                    if (configuration.UseFixedTemplate && configuration.SelectorFirst)
                    {
                        Verify.IsNotNull(nav.MenuItemTemplateSelector);
                        Verify.IsNull(nav.MenuItemTemplate, "In the selector-first case the fixed template is not assigned yet.");
                        nav.MenuItemTemplate = LoadMarkedItemTemplate("fixed-template");
                    }
                    nav.MenuItemsSource = new[] { "A", "B" };
                    Content = nav;
                    try
                    {
                        nav.UpdateLayout();
                        var first = nav.ContainerFromMenuItem("A") as NavigationViewItem;
                        var second = nav.ContainerFromMenuItem("B") as NavigationViewItem;
                        Verify.IsNotNull(first);
                        Verify.IsNotNull(second);
                        if (first == null || second == null)
                        {
                            return;
                        }
                        Verify.IsFalse(first == second);
                        snapshots.Add(((string)first.Tag, (string)second.Tag, (string)first.Content, (string)second.Content,
                            nav.SelectedItem != null, selector.CallCount));
                        Verify.AreEqual("A", nav.MenuItemFromContainer(first));
                        Verify.AreEqual("B", nav.MenuItemFromContainer(second));
                    }
                    finally
                    {
                        Content = null;
                    }
                }
            });
        }

        private static Style MakeContainerStyle(string tag)
        {
            var style = new Style(typeof(NavigationViewItem));
            style.Setters.Add(new Setter(FrameworkElement.TagProperty, tag));
            return style;
        }

        private static DataTemplate LoadMarkedItemTemplate(string tag)
        {
            return (DataTemplate)XamlReader.Load(
                @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                       <NavigationViewItem Content='{Binding}' Tag='" + tag + @"'/>
                   </DataTemplate>");
        }

        private sealed partial class ContainerStyleSelector : StyleSelector
        {
            private readonly Style _styled;
            private readonly Style _other;

            public ContainerStyleSelector(Style styled, Style other)
            {
                _styled = styled;
                _other = other;
            }

            public NavigationViewItem StyledContainer { get; private set; }
            public NavigationViewItem OtherContainer { get; private set; }
            public NavigationViewItem DeclinedContainer { get; private set; }
            public int CallCount { get; private set; }

            protected override Style SelectStyleCore(object item, DependencyObject container)
            {
                CallCount++;
                switch (item as string)
                {
                    case "styled":
                        StyledContainer = container as NavigationViewItem;
                        return _styled;
                    case "other":
                        OtherContainer = container as NavigationViewItem;
                        return _other;
                    case "default":
                        DeclinedContainer = container as NavigationViewItem;
                        return null;
                    default:
                        return null;
                }
            }
        }

        private sealed partial class MenuTemplateSelector : DataTemplateSelector
        {
            private readonly DataTemplate _first;
            private readonly DataTemplate _second;

            public MenuTemplateSelector(DataTemplate first, DataTemplate second)
            {
                _first = first;
                _second = second;
            }

            public int CallCount { get; private set; }

            protected override DataTemplate SelectTemplateCore(object item)
            {
                CallCount++;
                return Equals(item, "A") ? _first : _second;
            }

            protected override DataTemplate SelectTemplateCore(object item, DependencyObject container) => SelectTemplateCore(item);
        }
    }
}
