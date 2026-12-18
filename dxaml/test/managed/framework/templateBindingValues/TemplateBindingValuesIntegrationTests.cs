// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.
using CustomTypes;
using Private.Infrastructure;
using System;
using System.Linq;
using WEX.Logging.Interop;
using WEX.TestExecution;
using WEX.TestExecution.Markup;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Tests.Common;

namespace Microsoft.UI.Xaml.Tests.Framework.TemplateBindingValues
{
    // Covers XamlChangeId.NativeXBindTemplateValues: the framework sets a data template's x:Bind values on the
    // template's elements itself when the page provides them through IDataTemplateBindingValuesProvider.
    [TestClass]
    public class TemplateBindingValuesIntegrationTests : XamlTestsBase
    {
        private const int ValuesTemplateRoot = 1;
        private const int ValuesTemplateText = 2;
        private const int ValuesTemplateBorder = 3;
        private const int NoValuesTemplateRoot = 4;
        private const int ObjectPropertyTemplateRoot = 6;

        [ClassInitialize]
        [TestProperty("BinaryUnderTest", "Microsoft.UI.Xaml.dll")]
        [TestProperty("RunAs", "UAP")]
        [TestProperty("Classification", "Integration")]
        [TestProperty("UAP:Praid", "XamlManagedTAEFTests")]
        public static void Setup(TestContext context)
        {
            AssemblySetup.CommonTestClassSetup();
        }

        [ClassCleanup]
        public void ClassCleanup()
        {
            base.CommonClassCleanup();
        }

        [TestMethod]
        [TestProperty("Data:XamlOptionalChanges", "{NativeXBindTemplateValues:true}")]
        public void AppliesValuesWithoutConnectingTheTemplateElements()
        {
            using (var helper = new TemplateBindingValuesTestHelper())
            {
                var first = new TemplateBindingValuesItem("first", Visibility.Visible, new Thickness(1));
                var second = new TemplateBindingValuesItem("second", Visibility.Collapsed, new Thickness(2));
                var listItems = new[]
                {
                    new TemplateBindingValuesItem("a", Visibility.Visible, new Thickness(3)),
                    new TemplateBindingValuesItem("b", Visibility.Collapsed, new Thickness(4)),
                    new TemplateBindingValuesItem("c", Visibility.Visible, new Thickness(5)),
                };
                helper.Load();

                UIExecutor.Execute(() =>
                {
                    helper.Content.Content = first;
                    helper.Items.ItemsSource = listItems;
                });
                TestServices.WindowHelper.WaitForIdle();

                UIExecutor.Execute(() =>
                {
                    VerifyValues(GetContentRoot(helper.Content), first);
                    for (int i = 0; i < listItems.Length; i++)
                    {
                        var container = (UIElement)helper.Items.ContainerFromIndex(i);
                        VerifyValues((StackPanel)VisualTreeHelper.GetChild(container, 0), listItems[i]);
                    }

                    // The page is asked once for the template, and the template's root and bound elements are not
                    // passed to it.
                    var page = helper.Page;
                    Verify.AreEqual(1, page.ValuesRequestIds.Count(id => id == ValuesTemplateRoot));
                    Verify.IsFalse(page.BindingConnectorIds.Contains(ValuesTemplateRoot));
                    Verify.IsFalse(page.ConnectedIds.Any(id => id >= ValuesTemplateRoot && id <= ValuesTemplateBorder));

                    // A new data context updates the existing elements.
                    helper.Content.Content = second;
                });
                TestServices.WindowHelper.WaitForIdle();

                UIExecutor.Execute(() =>
                {
                    VerifyValues(GetContentRoot(helper.Content), second);
                });
            }
        }

        [TestMethod]
        [TestProperty("Data:XamlOptionalChanges", "{NativeXBindTemplateValues:true}")]
        public void KeepsValuesWhenAValueIsUnsetOrTheDataContextIsNull()
        {
            using (var helper = new TemplateBindingValuesTestHelper())
            {
                var first = new TemplateBindingValuesItem("first", Visibility.Visible, new Thickness(1));
                var noName = new TemplateBindingValuesItem(null, Visibility.Collapsed, new Thickness(2));
                var values = helper.Load();

                UIExecutor.Execute(() =>
                {
                    helper.Content.Content = first;
                });
                TestServices.WindowHelper.WaitForIdle();

                UIExecutor.Execute(() =>
                {
                    VerifyValues(GetContentRoot(helper.Content), first);

                    // UnsetValue leaves its target unchanged; the other values are set.
                    helper.Content.Content = noName;
                });
                TestServices.WindowHelper.WaitForIdle();

                UIExecutor.Execute(() =>
                {
                    var root = GetContentRoot(helper.Content);
                    Verify.AreEqual("first", ((TextBlock)root.Children[0]).Text);
                    Verify.AreEqual(Visibility.Collapsed, root.Children[0].Visibility);
                    Verify.AreEqual(new Thickness(2), ((Border)root.Children[1]).Margin);

                    // A null data context leaves all values unchanged, without asking for them.
                    int count = values.GetValuesCount;
                    root.DataContext = null;
                    Verify.AreEqual("first", ((TextBlock)root.Children[0]).Text);
                    Verify.AreEqual(Visibility.Collapsed, root.Children[0].Visibility);
                    Verify.AreEqual(new Thickness(2), ((Border)root.Children[1]).Margin);
                    Verify.AreEqual(count, values.GetValuesCount);
                });
            }
        }

        [TestMethod]
        [TestProperty("Data:XamlOptionalChanges", "{NativeXBindTemplateValues:true}")]
        public void AppliedValueReplacesABindingTheAppSet()
        {
            using (var helper = new TemplateBindingValuesTestHelper())
            {
                helper.Load();
                TextBlock bindingSource = null;

                UIExecutor.Execute(() =>
                {
                    bindingSource = new TextBlock { Text = "from binding" };
                    helper.Content.Content = new TemplateBindingValuesItem("first", Visibility.Visible, new Thickness(1));
                });
                TestServices.WindowHelper.WaitForIdle();

                UIExecutor.Execute(() =>
                {
                    var text = (TextBlock)GetContentRoot(helper.Content).Children[0];
                    text.SetBinding(TextBlock.TextProperty, new Microsoft.UI.Xaml.Data.Binding { Source = bindingSource, Path = new PropertyPath("Text") });
                    Verify.AreEqual("from binding", text.Text);

                    helper.Content.Content = new TemplateBindingValuesItem("second", Visibility.Visible, new Thickness(1));
                });
                TestServices.WindowHelper.WaitForIdle();

                UIExecutor.Execute(() =>
                {
                    // The x:Bind value replaces the app's binding, as the generated setter's value does.
                    var text = (TextBlock)GetContentRoot(helper.Content).Children[0];
                    Verify.AreEqual("second", text.Text);
                    bindingSource.Text = "changed";
                    Verify.AreEqual("second", text.Text);
                });
            }
        }

        [TestMethod]
        [TestProperty("Data:PerfOptIn", "{false}")]
        [TestProperty("Data:XamlOptionalChanges", "{NativeXBindTemplateValues:false}")]
        public void UsesTheBindingConnectorWhenTheChangeIsDisabled()
        {
            using (var helper = new TemplateBindingValuesTestHelper())
            {
                var values = helper.Load();

                UIExecutor.Execute(() =>
                {
                    helper.Content.Content = new TemplateBindingValuesItem("first", Visibility.Collapsed, new Thickness(1));
                });
                TestServices.WindowHelper.WaitForIdle();

                UIExecutor.Execute(() =>
                {
                    var page = helper.Page;
                    Verify.AreEqual(0, page.ValuesRequestIds.Count);
                    Verify.IsTrue(page.BindingConnectorIds.Contains(ValuesTemplateRoot));
                    Verify.IsTrue(page.ConnectedIds.Contains(ValuesTemplateText));
                    Verify.IsTrue(page.ConnectedIds.Contains(ValuesTemplateBorder));
                    Verify.AreEqual(0, values.GetValuesCount);
                    Verify.AreEqual("initial", ((TextBlock)GetContentRoot(helper.Content).Children[0]).Text);
                });
            }
        }

        [TestMethod]
        [TestProperty("Data:XamlOptionalChanges", "{NativeXBindTemplateValues:true}")]
        public void UsesTheBindingConnectorWhenThePageHasNoValuesItCanApply()
        {
            using (var helper = new TemplateBindingValuesTestHelper())
            {
                var objectPropertyValues = new TemplateBindingValuesForTest(
                    new[] { ObjectPropertyTemplateRoot + 1 },
                    new[] { FrameworkElement.TagProperty },
                    dataItem => new object[] { dataItem });
                helper.Load(connectionId => connectionId == ObjectPropertyTemplateRoot ? objectPropertyValues : null);

                UIExecutor.Execute(() =>
                {
                    helper.NoValuesContent.Content = "item";
                    helper.ObjectPropertyContent.Content = "item";
                });
                TestServices.WindowHelper.WaitForIdle();

                UIExecutor.Execute(() =>
                {
                    // A template is left to its x:Bind connector when the page returns no values for it, or when its
                    // values target a property that holds objects.
                    var page = helper.Page;
                    Verify.IsTrue(page.ValuesRequestIds.Contains(NoValuesTemplateRoot));
                    Verify.IsTrue(page.ValuesRequestIds.Contains(ObjectPropertyTemplateRoot));
                    Verify.IsTrue(page.BindingConnectorIds.Contains(NoValuesTemplateRoot));
                    Verify.IsTrue(page.BindingConnectorIds.Contains(ObjectPropertyTemplateRoot));
                    Verify.IsTrue(page.ConnectedIds.Contains(NoValuesTemplateRoot + 1));
                    Verify.IsTrue(page.ConnectedIds.Contains(ObjectPropertyTemplateRoot + 1));
                    Verify.AreEqual(0, objectPropertyValues.GetValuesCount);
                });
            }
        }

        private static StackPanel GetContentRoot(ContentControl contentControl)
        {
            var presenter = FindDescendant<ContentPresenter>(contentControl);
            return (StackPanel)VisualTreeHelper.GetChild(presenter, 0);
        }

        private static T FindDescendant<T>(DependencyObject parent) where T : DependencyObject
        {
            int count = VisualTreeHelper.GetChildrenCount(parent);
            for (int i = 0; i < count; i++)
            {
                var child = VisualTreeHelper.GetChild(parent, i);
                if (child is T match)
                {
                    return match;
                }
                var descendant = FindDescendant<T>(child);
                if (descendant != null)
                {
                    return descendant;
                }
            }
            return null;
        }

        private static void VerifyValues(StackPanel root, TemplateBindingValuesItem item)
        {
            var text = (TextBlock)root.Children[0];
            var border = (Border)root.Children[1];
            Log.Comment($"Verifying the template of item '{item.Name}'");
            Verify.AreEqual(item.Name, text.Text);
            Verify.AreEqual(item.Visibility, text.Visibility);
            Verify.AreEqual(item.Margin, border.Margin);
        }
    }

    internal class TemplateBindingValuesTestHelper : IDisposable
    {
        private bool _disposed;

        public TemplateBindingValuesTestHelper()
        {
            TestServices.WindowHelper.InitializeXaml();
        }

        public TemplateBindingValuesPage Page => (TemplateBindingValuesPage)TestServices.WindowHelper.WindowContent;
        public ContentControl Content => (ContentControl)Page.FindName("content");
        public ItemsControl Items => (ItemsControl)Page.FindName("items");
        public ContentControl NoValuesContent => (ContentControl)Page.FindName("noValuesContent");
        public ContentControl ObjectPropertyContent => (ContentControl)Page.FindName("objectPropertyContent");

        // Loads the page with values for ValuesTemplate, as generated code would provide them: TextBlock.Text,
        // UIElement.Visibility and FrameworkElement.Margin, and UnsetValue for a missing name.
        public TemplateBindingValuesForTest Load()
        {
            var values = new TemplateBindingValuesForTest(
                new[] { 2, 2, 3 },
                new[] { TextBlock.TextProperty, UIElement.VisibilityProperty, FrameworkElement.MarginProperty },
                dataItem =>
                {
                    var item = (TemplateBindingValuesItem)dataItem;
                    return new object[] { (object)item.Name ?? DependencyProperty.UnsetValue, item.Visibility, item.Margin };
                });
            Load(connectionId => connectionId == 1 ? values : null);
            return values;
        }

        public void Load(Func<int, IDataTemplateBindingValues> valuesProvider)
        {
            UIExecutor.Execute(() =>
            {
                var page = new TemplateBindingValuesPage { ValuesProvider = valuesProvider };
                Application.LoadComponent(
                    page,
                    new Uri("ms-appx:///resources/managed/framework/templatebindingvalues/TemplateBindingValuesPage.xaml"),
                    Microsoft.UI.Xaml.Controls.Primitives.ComponentResourceLocation.Application);
                TestServices.WindowHelper.WindowContent = page;
            });
            TestServices.WindowHelper.WaitForIdle();
        }

        public void Dispose()
        {
            if (!_disposed)
            {
                _disposed = true;
                UIExecutor.Execute(() =>
                {
                    TestServices.WindowHelper.WindowContent = null;
                });
                TestServices.WindowHelper.WaitForIdle();
                TestServices.WindowHelper.ShutdownXaml();
                TestServices.WindowHelper.VerifyTestCleanup();
            }
        }
    }
}
