// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using MUXControlsTestApp.Utilities;

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;

using WEX.TestExecution;
using WEX.TestExecution.Markup;

namespace MUXControlsTestApp
{
    // These controls are not in the namespace of the tests: styles for types in a namespace that starts with
    // Microsoft.UI.Xaml are never searched in the app's generic.xaml.
    public partial class ScrollViewWithOwnStyle : ScrollView
    {
        public ScrollViewWithOwnStyle()
        {
            DefaultStyleKey = typeof(ScrollViewWithOwnStyle);
        }

        public int ApplyTemplateCount { get; private set; }

        protected override void OnApplyTemplate()
        {
            ApplyTemplateCount++;
            base.OnApplyTemplate();
        }
    }

    public partial class ColorPickerWithOwnStyle : ColorPicker
    {
        public ColorPickerWithOwnStyle()
        {
            DefaultStyleKey = typeof(ColorPickerWithOwnStyle);
        }

        public int ApplyTemplateCount { get; private set; }

        protected override void OnApplyTemplate()
        {
            ApplyTemplateCount++;
            base.OnApplyTemplate();
        }
    }
}

// A string key has no assembly name, so XAML searches the style by namespace.
namespace FirstStyleTestNamespace
{
    public partial class ControlWithStringStyleKey : Control
    {
        public ControlWithStringStyleKey()
        {
            DefaultStyleKey = typeof(ControlWithStringStyleKey).FullName;
        }
    }
}

namespace SecondStyleTestNamespace
{
    public partial class ControlWithStringStyleKey : Control
    {
        public ControlWithStringStyleKey()
        {
            DefaultStyleKey = typeof(ControlWithStringStyleKey).FullName;
        }
    }
}

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // Controls that set their own DefaultStyleKey and have their style in the app's generic.xaml.
    [TestClass]
    public class DerivedControlStyleTests : ApiTestBase
    {
        [TestMethod]
        [TestProperty("Description", "Verifies that a control derived from ScrollView gets its default style from the app's generic.xaml.")]
        public void DerivedScrollViewUsesItsStyleInGenericXaml()
        {
            MUXControlsTestApp.ScrollViewWithOwnStyle scrollView = null;
            Border content = null;

            RunOnUIThread.Execute(() =>
            {
                content = new Border { Width = 50, Height = 50 };
                scrollView = new MUXControlsTestApp.ScrollViewWithOwnStyle { Width = 100, Height = 100, Content = content };
                Content = scrollView;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                VerifyOwnTemplateIsShown(scrollView, scrollView.ApplyTemplateCount);
                Verify.IsNotNull(scrollView.ScrollPresenter, "ScrollView must find the ScrollPresenter in the template of the derived control");
                Verify.AreEqual(50.0, content.ActualHeight, "The content must be laid out");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that a control derived from ColorPicker gets its default style from the app's generic.xaml.")]
        public void DerivedColorPickerUsesItsStyleInGenericXaml()
        {
            MUXControlsTestApp.ColorPickerWithOwnStyle colorPicker = null;

            RunOnUIThread.Execute(() =>
            {
                colorPicker = new MUXControlsTestApp.ColorPickerWithOwnStyle { Width = 100, Height = 100 };
                Content = colorPicker;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                VerifyOwnTemplateIsShown(colorPicker, colorPicker.ApplyTemplateCount);
                Verify.AreEqual(Microsoft.UI.Colors.Blue, colorPicker.Color, "The setters of the style must be applied");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that the app's generic.xaml is loaded once for controls from different namespaces.")]
        public void ControlsFromDifferentNamespacesShareTheAppGenericXaml()
        {
            RunOnUIThread.Execute(() =>
            {
                var first = new FirstStyleTestNamespace.ControlWithStringStyleKey();
                var second = new SecondStyleTestNamespace.ControlWithStringStyleKey();
                var root = new StackPanel();
                root.Children.Add(first);
                root.Children.Add(second);
                Content = root;
                Content.UpdateLayout();

                Brush firstBrush = first.Background;
                Brush secondBrush = second.Background;
                Verify.IsNotNull(firstBrush, "The first control must get its style from generic.xaml");
                Verify.IsNotNull(secondBrush, "The second control must get its style from generic.xaml");
                Verify.IsTrue(ReferenceEquals(firstBrush, secondBrush), "Both styles must come from the same copy of generic.xaml");
            });
        }

        private static void VerifyOwnTemplateIsShown(Control control, int applyTemplateCount)
        {
            Verify.AreEqual(1, applyTemplateCount, "OnApplyTemplate must be called once");

            int childCount = VisualTreeHelper.GetChildrenCount(control);
            Verify.AreEqual(1, childCount, "The template from generic.xaml must be applied");
            if (childCount == 1)
            {
                var root = (FrameworkElement)VisualTreeHelper.GetChild(control, 0);
                Verify.AreEqual("OwnStyleRoot", root.Name);
                Verify.AreEqual(100.0, root.ActualWidth);
                Verify.AreEqual(100.0, root.ActualHeight);
            }
        }
    }
}
