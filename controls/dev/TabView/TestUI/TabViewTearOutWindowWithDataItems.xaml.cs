// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Navigation;
using System;
using System.Collections;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Collections.Specialized;
using System.Linq;
using Windows.Foundation.Collections;
using Windows.Graphics;

namespace MUXControlsTestApp
{
    public sealed partial class TabViewTearOutWindowWithDataItems : Window
    {
        public static readonly SizeInt32 DefaultWindowSize = new(1000, 300);

        public IList StringList { get; set; }

        public TabViewTearOutWindowWithDataItems()
        {
            this.InitializeComponent();

            StringList = new ObservableCollection<object>
            {
                "Document 1",
                "Document 2",
                "Document 3",
            };

            Title = "MUXControlsTestApp.Desktop - Secondary TabViewTearOutWindow";
        }

        // A user has begun interacting with a tab, such that they might want to tear it out into its own window.
        // We'll create a hidden window with the tab's contents that will be shown if the user tears out the tab.
        private void OnTabTearOutWindowRequested(TabView _, TabViewTabTearOutWindowRequestedEventArgs args)
        {
            TabViewTearOutWindowWithDataItems newWindow = new() { StringList = new ObservableCollection<object>(args.Items), ExtendsContentIntoTitleBar = true };

            // The template of the strings can't show documents.
            if (args.Items.FirstOrDefault() is TearOutDocument)
            {
                newWindow.ShowDocuments(new ObservableCollection<TearOutDocument>(args.Items.Cast<TearOutDocument>()));
            }

            newWindow.AppWindow.Hide();
            newWindow.AppWindow.Resize(DefaultWindowSize);
            args.NewWindowId = newWindow.AppWindow.Id;
        }

        // A user has torn out a tab, so now is the time we need to remove the torn-out item from our item list.
        private void OnTabTearOutRequested(TabView _, TabViewTabTearOutRequestedEventArgs args)
        {
            for (int i = 0; i < args.Items.Length; i++)
            {
                int index = StringList.IndexOf(args.Items[i]);

                if (index >= 0)
                {
                    StringList.RemoveAt(index);
                }
            }
        }

        // A tab being dragged from within this process has been dropped on another tab view.  This gives the tab view
        // the opportunity to check to see whether it actually want to accepts the new tab.  In the case of this test app,
        // however, we'll just always accept a dropped tab.
        private void OnExternalTornOutTabsDropping(TabView _, TabViewExternalTornOutTabsDroppingEventArgs args)
        {
            args.AllowDrop = true;
        }

        // The tab being dragged has now been dropped onto another tab view.  We'll add its item to our item list.
        // The tab view will take care of disposing of the window.
        private void OnExternalTornOutTabsDropped(TabView _, TabViewExternalTornOutTabsDroppedEventArgs args)
        {
            for (int i = 0; i < args.Items.Length; i++)
            {
                int index = StringList.IndexOf(args.Items[i]);

                if (index >= 0)
                {
                    StringList.RemoveAt(index);
                }
            }

            for (int i = 0; i < args.Items.Length; i++)
            {
                StringList.Insert(Math.Min(args.DropIndex + i, StringList.Count), args.Items[i]);
            }
        }

        private void ThreeDocumentsButton_Click(object sender, RoutedEventArgs e)
        {
            ShowDocuments(new ObservableCollection<TearOutDocument> { new("Document 1"), new("Document 2"), new("Document 3") });
        }

        private void OneDocumentButton_Click(object sender, RoutedEventArgs e)
        {
            ShowDocuments(new ObservableCollection<TearOutDocument> { new("Document 1") });
        }

        private void PinnedDocumentsButton_Click(object sender, RoutedEventArgs e)
        {
            ShowDocuments(new PinnedFirstItemCollection<TearOutDocument> { new("Document 1"), new("Document 2"), new("Document 3") });
        }

        private void PinnedObjectsButton_Click(object sender, RoutedEventArgs e)
        {
            ShowDocuments(new PinnedFirstItemCollection<object> { new TearOutDocument("Document 1"), new TearOutDocument("Document 2"), new TearOutDocument("Document 3") });
        }

        private void ShowDocuments(IList documents)
        {
            StringList = documents;

            // The template of the strings can't show documents, so the strings go first.
            TearOutTabsTabView.TabItemsSource = null;
            TearOutTabsTabView.TabItemTemplate = (DataTemplate)((FrameworkElement)Content).Resources["DocumentTemplate"];
            TearOutTabsTabView.TabItemsSource = documents;
            TearOutTabsTabView.SelectedIndex = 0;
        }
    }

    // A class of the app. WinUI gets an ObservableCollection of it from .NET without IVector<Object>.
    public sealed class TearOutDocument
    {
        public TearOutDocument(string name)
        {
            Name = name;
        }

        public string Name { get; }
    }

    // Every item can be removed, but nothing can be put in front of the first one.
    public sealed partial class PinnedFirstItemCollection<T> : ObservableCollection<T>
    {
        protected override void InsertItem(int index, T item)
        {
            if (index == 0 && Count > 0)
            {
                throw new InvalidOperationException("The first item is pinned.");
            }

            base.InsertItem(index, item);
        }
    }
}
