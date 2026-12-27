// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.
using Private.Infrastructure;
using System;
using System.Collections;
using System.Collections.Generic;
using System.ComponentModel;
using System.Linq;
using System.Runtime.CompilerServices;
using WEX.Logging.Interop;
using WEX.TestExecution;
using WEX.TestExecution.Markup;
using Windows.Foundation;
using Windows.Foundation.Collections;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Data;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Settings;
using Microsoft.UI.Xaml.Tests.Common;
using DescriptionAttribute = WEX.TestExecution.Markup.DescriptionAttribute;

namespace Microsoft.UI.Xaml.Tests.Framework.BindingValidation
{
    // The expected values come from running the same steps in WPF. See docs\design-notes\input-validation.md.
    [TestClass]
    public class BindingValidationTests : XamlTestsBase
    {
        private const string Xmlns = "xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'";

        [ClassInitialize]
        [TestProperty("BinaryUnderTest", "Microsoft.UI.Xaml.dll")]
        [TestProperty("RunAs", "UAP")]
        [TestProperty("Hosting:Mode", "WPF")]
        [TestProperty("Classification", "Integration")]
        public static void Setup(TestContext context)
        {
            AssemblySetup.CommonTestClassSetup();
        }

        [ClassCleanup]
        public void ClassCleanup()
        {
            base.CommonClassCleanup();
        }

        // WindowHelper opts in for all tests. Apps have to do that themselves, see DoesNothingUntilTheAppOptsIn.
        [TestInitialize]
        public void TestSetup()
        {
            UIExecutor.Execute(() => Verify.IsTrue(XamlOptionalChanges.IsChangeEnabled(XamlChangeId.BindingValidation)));
        }

        [TestCleanup]
        public void TestCleanup()
        {
            TestServices.WindowHelper.ResetWindowContentAndWaitForIdle();
        }

        [TestMethod]
        [Description("The defaults of the validation settings are those of WPF. Markup and code can set them until the binding is used.")]
        public void BindingSettings()
        {
            UIExecutor.Execute(() =>
            {
                var binding = new Binding();
                Verify.IsTrue(binding.ValidatesOnNotifyDataErrors);
                Verify.IsFalse(binding.ValidatesOnExceptions);
                Verify.IsFalse(binding.NotifyOnValidationError);

                var box = (TextBox)XamlReader.Load(
                    $"<TextBox {Xmlns} Text='{{Binding Name, ValidatesOnNotifyDataErrors=False, ValidatesOnExceptions=True, NotifyOnValidationError=True}}' />");
                binding = box.GetBindingExpression(TextBox.TextProperty).ParentBinding;
                Verify.IsFalse(binding.ValidatesOnNotifyDataErrors);
                Verify.IsTrue(binding.ValidatesOnExceptions);
                Verify.IsTrue(binding.NotifyOnValidationError);
                VerifyThrows(() => binding.ValidatesOnNotifyDataErrors = true);
                VerifyThrows(() => binding.ValidatesOnExceptions = false);
                VerifyThrows(() => binding.NotifyOnValidationError = false);

                VerifyThrows(() => XamlReader.Load($"<TextBox {Xmlns} Text='{{Binding Name, ValidatesOnExceptions=text}}' />"));
            });
        }

        [TestMethod]
        [Description("Elements have no errors at first, and Errors is never null.")]
        public void Defaults()
        {
            UIExecutor.Execute(() =>
            {
                var box = new TextBox();
                VerifyErrors(box, "");
                var defaultTemplate = Validation.GetErrorTemplate(box);
                Verify.IsNotNull(defaultTemplate);

                box.SetValue(Validation.ErrorTemplateProperty, null);
                Verify.IsNull(Validation.GetErrorTemplate(box));
                box.ClearValue(Validation.ErrorTemplateProperty);
                Verify.AreSame(defaultTemplate, Validation.GetErrorTemplate(box));
            });
        }

        [TestMethod]
        [Description("The shared empty collection does not keep elements alive that are bound to it.")]
        public void EmptyCollectionDoesNotLeak()
        {
            var elements = new List<WeakReference>();
            WeakReference inTree = null;
            UIExecutor.Execute(() =>
            {
                AddElementsBoundToErrors(elements);
                inTree = AddElementToTree();
            });
            CollectGarbageWhileAnyExists(elements);
            Verify.AreEqual(4, elements.Count);
            Verify.AreEqual(0, elements.Count(Exists));

            // An element that only the tree holds, so this can tell the element from its managed wrapper.
            Verify.IsTrue(Exists(inTree));
        }

        [TestMethod]
        [Description("The shared empty collection does not keep an object alive that listens to it and never stops.")]
        public void EmptyCollectionDoesNotKeepHandlers()
        {
            var listeners = new List<WeakReference>();
            UIExecutor.Execute(() => listeners.Add(AddListenerToEmptyErrors()));
            CollectGarbageWhileAnyExists(listeners);
            Verify.AreEqual(0, listeners.Count(Exists));
        }

        private sealed class ErrorsListener
        {
            public List<string> Changes { get; } = new List<string>();

            public void OnVectorChanged(IObservableVector<object> sender, IVectorChangedEventArgs args)
                => Changes.Add($"{args.CollectionChange} {args.Index}");
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static WeakReference AddListenerToEmptyErrors()
        {
            var listener = new ErrorsListener();
            ((IObservableVector<object>)Validation.GetErrors(new Border())).VectorChanged += listener.OnVectorChanged;
            return new WeakReference(listener);
        }

        private static void CollectGarbageWhileAnyExists(List<WeakReference> references)
        {
            for (int i = 0; i < 10 && references.Any(Exists); i++)
            {
                TestServices.WindowHelper.WaitForIdle();
                GC.Collect();
                GC.WaitForPendingFinalizers();
            }
        }

        // Not IsAlive, which can be false when only the managed wrapper is gone.
        [MethodImpl(MethodImplOptions.NoInlining)]
        private static bool Exists(WeakReference reference) => reference.Target != null;

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static WeakReference AddElementToTree()
        {
            var element = new Border();
            TestServices.WindowHelper.WindowContent = element;
            return new WeakReference(element);
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static void AddElementsBoundToErrors(List<WeakReference> elements)
        {
            var box = new TextBox();
            var text = new TextBlock();
            var items = new ItemsControl();
            var source = new CollectionViewSource();
            BindingOperations.SetBinding(text, TextBlock.TextProperty, new Binding { Source = box, Path = new PropertyPath("(Validation.Errors)[0].ErrorContent") });
            BindingOperations.SetBinding(items, ItemsControl.ItemsSourceProperty, new Binding { Source = box, Path = new PropertyPath("(Validation.Errors)") });
            BindingOperations.SetBinding(source, CollectionViewSource.SourceProperty, new Binding { Source = box, Path = new PropertyPath("(Validation.Errors)") });
            Verify.AreSame(Validation.GetErrors(box), items.ItemsSource);
            Verify.AreSame(Validation.GetErrors(box), source.Source);
            Verify.AreEqual(0, source.View.Count);
            elements.AddRange(new DependencyObject[] { box, text, items, source }.Select(element => new WeakReference(element)));
        }

        [TestMethod]
        [Description("Errors follow the model. Errors that stay keep their ValidationError, and new ones are added after them.")]
        public void ErrorsFollowTheModel()
        {
            UIExecutor.Execute(() =>
            {
                var model = new Model();
                model.SetErrors("Name", "a", "b", "c");
                var box = Bind(new TextBox(), TextBox.TextProperty, model, "Name");
                VerifyErrors(box, "a|b|c");
                var c = Validation.GetErrors(box)[2];
                Verify.AreSame(box.GetBindingExpression(TextBox.TextProperty), c.BindingInError);

                model.SetErrors("Name", "c", "d", "e");
                VerifyErrors(box, "c|e|d");
                Verify.AreSame(c, Validation.GetErrors(box)[0]);

                model.SetErrors("Name", "d", "d");
                VerifyErrors(box, "d|d");

                int calls = model.GetErrorsCalls;
                model.SetErrors("Other", "o");
                VerifyErrors(box, "d|d");
                Verify.AreEqual(calls, model.GetErrorsCalls);

                model.SetErrors("Name");
                VerifyErrors(box, "");
            });
        }

        [TestMethod]
        [Description("A binding only ever changes its own errors.")]
        public void BindingsKeepTheirOwnErrors()
        {
            UIExecutor.Execute(() =>
            {
                var model = new Model();
                var box = Bind(new TextBox(), TextBox.TextProperty, model, "Name");
                Bind(box, FrameworkElement.TagProperty, model, "Other");
                Bind(box, AutomationProperties.NameProperty, model, "Name", b => b.ValidatesOnNotifyDataErrors = false);

                model.SetErrors("Name", "n");
                model.SetErrors("Other", "o");
                VerifyErrors(box, "n|o");

                model.SetErrors("Name");
                VerifyErrors(box, "o");

                model.SetErrors("Name", "n2");
                box.ClearValue(FrameworkElement.TagProperty);
                VerifyErrors(box, "n2");

                box.ClearValue(AutomationProperties.NameProperty);
                VerifyErrors(box, "n2");

                var expression = box.GetBindingExpression(TextBox.TextProperty);
                box.ClearValue(TextBox.TextProperty);
                VerifyErrors(box, "");
                Verify.AreEqual(0, model.Subscribers);
                GC.KeepAlive(expression);
            });
        }

        [TestMethod]
        [Description("A setter that throws is an error if the binding asks for it, and a later update clears it.")]
        public void ValidatesOnExceptions()
        {
            UIExecutor.Execute(() =>
            {
                var model = new Model();
                var silent = Bind(new TextBox(), TextBox.TextProperty, model, "Strict", TwoWay);
                silent.Text = "bad";
                VerifyErrors(silent, "");

                var box = Bind(new TextBox(), TextBox.TextProperty, model, "Strict", b => { TwoWay(b); b.ValidatesOnExceptions = true; });
                box.Text = "bad";
                VerifyErrors(box, "Bad value");
                Verify.IsTrue(Validation.GetErrors(box)[0].Exception is ArgumentException);

                box.Text = "good";
                VerifyErrors(box, "");

                box.Text = "bad";
                model.SetErrors("Strict", "data");
                VerifyErrors(box, "Bad value|data");

                model.Raise("Strict");
                VerifyErrors(box, "data");
                Verify.AreEqual("good", box.Text);
            });
        }

        [TestMethod]
        [Description("Input that cannot be converted is an error, whether or not the binding validates on exceptions.")]
        public void ConversionErrors()
        {
            UIExecutor.Execute(() =>
            {
                var model = new Model();
                var box = Bind(new TextBox(), TextBox.TextProperty, model, "Age", TwoWay);
                box.Text = "abc";
                VerifyErrors(box, "Value 'abc' could not be converted.");
                Verify.IsNull(Validation.GetErrors(box)[0].Exception);
                Verify.AreEqual(5, model.Age);

                box.Text = "7";
                VerifyErrors(box, "");
                Verify.AreEqual(7, model.Age);
            });
        }

        [TestMethod]
        [Description("The event is raised synchronously for each error, and bubbles until it is handled.")]
        public void ErrorEvent()
        {
            UIExecutor.Execute(() =>
            {
                var log = new List<string>();
                var model = new Model();
                var box = new TextBox();
                var panel = new StackPanel();
                var root = new Grid();
                panel.Children.Add(box);
                root.Children.Add(panel);
                TestServices.WindowHelper.WindowContent = root;

                bool isHandled = false;
                EventHandler<ValidationErrorEventArgs> handler = (sender, args) =>
                {
                    Verify.AreSame(box, args.OriginalSource);
                    log.Add($"{sender.GetType().Name} {args.Action} {args.Error.ErrorContent} {Validation.GetErrors(box).Count}");
                    args.Handled = isHandled;
                };
                Validation.AddErrorHandler(box, handler);
                Validation.AddErrorHandler(root, handler);

                Bind(box, TextBox.TextProperty, model, "Name", b => b.NotifyOnValidationError = true);
                Bind(box, FrameworkElement.TagProperty, model, "Other");
                model.SetErrors("Other", "not reported");
                model.SetErrors("Other");
                Verify.AreEqual("", string.Join("; ", log));

                model.SetErrors("Name", "a");
                model.SetErrors("Name", "b");
                Verify.AreEqual("TextBox Added a 1; Grid Added a 1; TextBox Added b 2; Grid Added b 2; TextBox Removed a 1; Grid Removed a 1", string.Join("; ", log));

                log.Clear();
                isHandled = true;
                box.ClearValue(TextBox.TextProperty);
                Verify.AreEqual("TextBox Removed b 0", string.Join("; ", log));

                log.Clear();
                Validation.RemoveErrorHandler(box, handler);
                Bind(box, TextBox.TextProperty, model, "Name", b => b.NotifyOnValidationError = true);
                Verify.AreEqual("Grid Added b 1", string.Join("; ", log));
            });
        }

        [TestMethod]
        [Description("If an event handler or GetErrors changes the errors, the element has the latest ones, and so does its template.")]
        public void ErrorsCanChangeWhileTheyAreReported()
        {
            UIExecutor.Execute(() =>
            {
                Log.Comment("A handler replaces the errors that are being added");
                var model = new Model();
                var box = new TextBox();
                bool isFirst = true;
                Validation.AddErrorHandler(box, (sender, args) =>
                {
                    if (isFirst)
                    {
                        isFirst = false;
                        model.SetErrors("Name", "c");
                    }
                });
                Bind(box, TextBox.TextProperty, model, "Name", b => b.NotifyOnValidationError = true);
                model.SetErrors("Name", "a", "b");
                VerifyErrors(box, "c");
                model.SetErrors("Name");
                VerifyErrors(box, "");

                Log.Comment("A handler replaces the last error while it is removed");
                var second = new ErrorWithVisual();
                var element = new Border { Width = 50, Height = 20 };
                TestServices.WindowHelper.WindowContent = element;
                Validation.SetErrorTemplate(element, ErrorWithVisual.Template);
                Validation.AddErrorHandler(element, (sender, args) =>
                {
                    if (args.Action == ValidationErrorEventAction.Removed && args.Error.ErrorContent != second)
                    {
                        model.SetErrors("Name", second);
                    }
                });
                Bind(element, FrameworkElement.TagProperty, model, "Name", b => b.NotifyOnValidationError = true);
                model.SetErrors("Name", new ErrorWithVisual());
                element.UpdateLayout();
                model.SetErrors("Name");
                element.UpdateLayout();
                Verify.AreSame(second, Validation.GetErrors(element).Single().ErrorContent);
                VerifyCovers(second.Visual, element);

                Log.Comment("GetErrors removes the binding");
                box = Bind(new TextBox(), TextBox.TextProperty, model, "Name");
                model.GetErrorsOverride = () =>
                {
                    box.ClearValue(TextBox.TextProperty);
                    return new[] { "too late" };
                };
                model.SetErrors("Name", "a");
                VerifyErrors(box, "");
            });
        }

        [TestMethod]
        [Description("Reading the text of a value or an error can remove the binding or the errors.")]
        public void ToStringCanChangeTheErrors()
        {
            UIExecutor.Execute(() =>
            {
                var model = new Model();
                var target = Bind(new Border(), FrameworkElement.TagProperty, model, "Age", TwoWay);
                target.Tag = new CallbackText(() => target.ClearValue(FrameworkElement.TagProperty));
                VerifyErrors(target, "");

                var box = Bind(new TextBox(), TextBox.TextProperty, model, "Name");
                TestServices.WindowHelper.WindowContent = box;
                box.UpdateLayout();
                var peer = FrameworkElementAutomationPeer.CreatePeerForElement(box);
                model.SetErrors("Name", new CallbackText(() => model.SetErrors("Name")), "b", "c");
                peer.GetHelpText();
                VerifyErrors(box, "");
                Verify.AreEqual("", peer.GetHelpText());
            });
        }

        [TestMethod]
        [Description("If an event handler fails, the errors are still updated completely.")]
        public void ErrorEventHandlersCanFail()
        {
            UIExecutor.Execute(() =>
            {
                var error = new ErrorWithVisual();
                var model = new Model();
                var box = new Border { Width = 50, Height = 20 };
                Validation.SetErrorTemplate(box, ErrorWithVisual.Template);
                Validation.AddErrorHandler(box, (sender, args) => throw new InvalidOperationException());
                TestServices.WindowHelper.WindowContent = box;
                Bind(box, FrameworkElement.TagProperty, model, "Name", b => b.NotifyOnValidationError = true);

                VerifyThrows(() => model.SetErrors("Name", error));
                box.UpdateLayout();
                Verify.IsTrue(IsInTree(error.Visual));

                VerifyThrows(() => model.SetErrors("Name", "b", "c"));
                VerifyErrors(box, "c|b");

                VerifyThrows(() => box.ClearValue(FrameworkElement.TagProperty));
                box.UpdateLayout();
                VerifyErrors(box, "");
                Verify.IsFalse(IsInTree(error.Visual));
                box.Tag = "still works";
                Verify.AreEqual("still works", box.Tag);

                Log.Comment("The binding follows a new source and a new value");
                var invalidChild = new Model();
                invalidChild.SetErrors("", "child");
                var newModel = new Model();
                newModel.SetErrors("Age", "new model");
                model = new Model();
                box = new Border();
                Validation.AddErrorHandler(box, (sender, args) =>
                {
                    if (args.Action == ValidationErrorEventAction.Removed)
                    {
                        throw new InvalidOperationException();
                    }
                });
                Bind(box, FrameworkElement.TagProperty, model, "Age", b => { TwoWay(b); b.NotifyOnValidationError = true; });
                box.Tag = "abc";
                box.DataContext = newModel; // Ignores failures
                VerifyErrors(box, "new model");
                Verify.AreEqual(1, newModel.Subscribers);

                Bind(box, FrameworkElement.TagProperty, model, "Child", b => { TwoWay(b); b.NotifyOnValidationError = true; b.ValidatesOnExceptions = true; });
                box.Tag = "not a model";
                Verify.IsTrue(Validation.GetHasError(box));
                VerifyThrows(() => box.Tag = invalidChild);
                VerifyErrors(box, "child");
            });
        }

        [TestMethod]
        [Description("Markup can set the new properties, also with resources, and rejects values of other types.")]
        public void Markup()
        {
            UIExecutor.Execute(() =>
            {
                var panel = (StackPanel)XamlReader.Load($@"
                    <StackPanel {Xmlns}>
                        <StackPanel.Resources>
                            <ControlTemplate x:Key='template'><Border /></ControlTemplate>
                            <Style TargetType='CheckBox'><Setter Property='Validation.ErrorTemplate' Value='{{StaticResource template}}' /></Style>
                        </StackPanel.Resources>
                        <TextBox Text='{{Binding Name, ValidatesOnNotifyDataErrors=False, ValidatesOnExceptions=True, NotifyOnValidationError=True}}'
                                 Validation.ErrorTemplate='{{StaticResource template}}' />
                        <TextBox Text='{{Binding Name}}' Validation.ErrorTemplate='{{ThemeResource template}}' />
                        <TextBox Text='{{Binding Name}}' Validation.ErrorTemplate='{{x:Null}}' />
                        <CheckBox Tag='{{Binding Name}}' />
                    </StackPanel>");
                var model = new Model();
                model.SetErrors("Name", "a");
                panel.DataContext = model;
                TestServices.WindowHelper.WindowContent = panel;
                panel.UpdateLayout();

                var template = panel.Resources["template"];
                var boxes = panel.Children.Cast<FrameworkElement>().ToList();
                VerifyErrors(boxes[0], "");
                VerifyErrors(boxes[1], "a");
                VerifyErrors(boxes[2], "a");
                VerifyErrors(boxes[3], "a");
                Verify.AreSame(template, Validation.GetErrorTemplate(boxes[0]));
                Verify.AreSame(template, Validation.GetErrorTemplate(boxes[1]));
                Verify.IsNull(Validation.GetErrorTemplate(boxes[2]));
                Verify.AreSame(template, Validation.GetErrorTemplate(boxes[3]));

                foreach (var markup in new[]
                {
                    $"<TextBox {Xmlns} Validation.ErrorTemplate='text' />",
                    $"<TextBox {Xmlns} Validation.HasError='True' />",
                })
                {
                    VerifyThrows(() => XamlReader.Load(markup));
                }
            });
        }

        [TestMethod]
        [Description("The template covers the element, follows it, and is only there while it is needed.")]
        public void ErrorTemplateFollowsTheElement()
        {
            UIExecutor.Execute(() =>
            {
                var error = new ErrorWithVisual();
                var model = new Model();
                var box = Bind(new Border { Width = 100, Height = 30 }, FrameworkElement.TagProperty, model, "Name");
                var spacer = new Border { Height = 20 };
                var panel = new StackPanel { Children = { spacer, box } };
                TestServices.WindowHelper.WindowContent = panel;
                Validation.SetErrorTemplate(box, ErrorWithVisual.Template);
                panel.UpdateLayout();
                Verify.IsFalse(IsInTree(error.Visual));

                model.SetErrors("Name", error);
                panel.UpdateLayout();
                VerifyCovers(error.Visual, box);

                Log.Comment("Move and resize");
                spacer.Height = 50;
                box.Width = 60;
                box.Height = 40;
                panel.UpdateLayout();
                VerifyCovers(error.Visual, box);

                Log.Comment("Remove from the tree and add again");
                panel.Children.Remove(box);
                panel.UpdateLayout();
                Verify.IsFalse(IsInTree(error.Visual));
                panel.Children.Add(box);
                panel.UpdateLayout();
                VerifyCovers(error.Visual, box);

                Log.Comment("The element's size and children do not change");
                error.Visual.Width = 500;
                error.Visual.Height = 500;
                panel.UpdateLayout();
                Verify.AreEqual(new Size(60, 40), new Size(box.ActualWidth, box.ActualHeight));
                Verify.AreEqual(0, VisualTreeHelper.GetChildrenCount(box));

                Validation.SetErrorTemplate(box, null);
                panel.UpdateLayout();
                Verify.IsFalse(IsInTree(error.Visual));

                Validation.SetErrorTemplate(box, ErrorWithVisual.Template);
                panel.UpdateLayout();
                Verify.IsTrue(IsInTree(error.Visual));

                model.SetErrors("Name");
                panel.UpdateLayout();
                Verify.IsFalse(IsInTree(error.Visual));
            });
        }

        [TestMethod]
        [Description("Elements that cannot have children can show errors too, also as the only content of a viewport.")]
        public void ErrorTemplateOfElementsWithoutChildren()
        {
            UIExecutor.Execute(() =>
            {
                foreach (var element in new FrameworkElement[] { new Image(), new TextBlock(), new Microsoft.UI.Xaml.Shapes.Rectangle() })
                {
                    var error = new ErrorWithVisual();
                    var model = new Model();
                    model.SetErrors("Name", error);
                    element.Width = 50;
                    element.Height = 20;
                    Validation.SetErrorTemplate(element, ErrorWithVisual.Template);
                    Bind(element, FrameworkElement.TagProperty, model, "Name");
                    var viewer = new ScrollViewer { Content = element };
                    TestServices.WindowHelper.WindowContent = viewer;
                    viewer.UpdateLayout();
                    Verify.IsTrue(IsInTree(error.Visual));
                    Verify.AreEqual(new Size(50, 20), new Size(error.Visual.ActualWidth, error.Visual.ActualHeight));
                }
            });
        }

        [TestMethod]
        [Description("Code in the template can remove the error while the template is laid out.")]
        public void ErrorTemplateCanRemoveTheError()
        {
            UIExecutor.Execute(() =>
            {
                var error = new ErrorWithVisual();
                var model = new Model();
                var box = Bind(new Border { Width = 50, Height = 20 }, FrameworkElement.TagProperty, model, "Name");
                Validation.SetErrorTemplate(box, ErrorWithVisual.Template);
                error.Visual.Child = new CallbackPanel(() => model.SetErrors("Name"));
                var panel = new StackPanel { Children = { box } };
                TestServices.WindowHelper.WindowContent = panel;
                panel.UpdateLayout();

                model.SetErrors("Name", error);
                panel.UpdateLayout();
                VerifyErrors(box, "");
                Verify.IsFalse(IsInTree(error.Visual));
            });
        }

        [TestMethod]
        [Description("UI Automation clients can read the errors, unless the app supplies these properties itself.")]
        public void Automation()
        {
            UIExecutor.Execute(() =>
            {
                var model = new Model();
                var box = Bind(new TextBox(), TextBox.TextProperty, model, "Name");
                TestServices.WindowHelper.WindowContent = box;
                box.UpdateLayout();
                var peer = FrameworkElementAutomationPeer.CreatePeerForElement(box);
                Verify.AreEqual("", peer.GetHelpText());
                Verify.IsTrue(peer.IsDataValidForForm());

                model.SetErrors("Name", "a", "a", "b");
                Verify.AreEqual("a\nb", peer.GetHelpText());
                Verify.IsFalse(peer.IsDataValidForForm());

                AutomationProperties.SetHelpText(box, "from the app");
                AutomationProperties.SetIsDataValidForForm(box, true);
                Verify.AreEqual("from the app", peer.GetHelpText());
                Verify.IsTrue(peer.IsDataValidForForm());

                AutomationProperties.SetHelpText(box, "");
                Verify.AreEqual("", peer.GetHelpText());

                box.ClearValue(AutomationProperties.HelpTextProperty);
                Verify.AreEqual("a\nb", peer.GetHelpText());
                AutomationProperties.SetIsDataValidForForm(box, false);
                model.SetErrors("Name");
                Verify.AreEqual("", peer.GetHelpText());
                Verify.IsFalse(peer.IsDataValidForForm());

                box.ClearValue(AutomationProperties.IsDataValidForFormProperty);
                Verify.IsTrue(peer.IsDataValidForForm());
            });
        }

        [TestMethod]
        [Description("Neither a source nor an element with errors is kept alive.")]
        public void DoesNotLeak()
        {
            var model = new Model();
            TextBox longLivedBox = null;
            WeakReference box = null;
            WeakReference shortLivedModel = null;
            UIExecutor.Execute(() =>
            {
                box = CreateBoxWithError(model);
                longLivedBox = new TextBox();
                shortLivedModel = BindToNewModel(longLivedBox);
            });
            TestServices.WindowHelper.WaitForIdle();
            UIExecutor.Execute(() => longLivedBox.DataContext = null);

            CollectGarbageWhileAnyExists(new List<WeakReference> { box, shortLivedModel });
            TestServices.WindowHelper.WaitForIdle();

            Verify.IsFalse(Exists(box));
            Verify.IsFalse(Exists(shortLivedModel));
            Verify.AreEqual(0, model.Subscribers);
            UIExecutor.Execute(() => model.SetErrors("Name", "after"));
            GC.KeepAlive(longLivedBox);
        }

        [TestMethod]
        [Description("An element with an error is not kept alive by its error visual, or by an error that refers to it.")]
        public void ErrorsAndTheirVisualsDoNotLeak()
        {
            StackPanel panel = null;
            WeakReference shown = null;
            WeakReference shownWithOwner = null;
            WeakReference hiddenWithOwner = null;
            UIExecutor.Execute(() =>
            {
                // The error visuals are in the ScrollViewer, which stays.
                panel = new StackPanel();
                TestServices.WindowHelper.WindowContent = new ScrollViewer { Content = panel };
                shown = AddBoxWithVisual(panel, hasOwner: false);
                shownWithOwner = AddBoxWithVisual(panel, hasOwner: true);
                hiddenWithOwner = AddBoxWithVisual(new StackPanel(), hasOwner: true);
            });
            TestServices.WindowHelper.WaitForIdle();

            // Nothing in this test refers to the boxes now, so this also shows that Exists finds elements that only the framework has.
            CollectGarbageWhileAnyExists(new List<WeakReference> { hiddenWithOwner });
            Verify.IsFalse(Exists(hiddenWithOwner));
            Verify.IsTrue(Exists(shown));
            Verify.IsTrue(Exists(shownWithOwner));

            UIExecutor.Execute(() =>
            {
                VerifyVisualIsShown(shown);
                VerifyVisualIsShown(shownWithOwner);
                panel.Children.Clear();
            });
            CollectGarbageWhileAnyExists(new List<WeakReference> { shown, shownWithOwner });
            Verify.IsFalse(Exists(shown));
            Verify.IsFalse(Exists(shownWithOwner));
            GC.KeepAlive(panel);
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static WeakReference AddBoxWithVisual(StackPanel panel, bool hasOwner)
        {
            var model = new Model();
            var box = Bind(new TextBox(), TextBox.TextProperty, model, "Name");
            Validation.SetErrorTemplate(box, ErrorWithVisual.Template);
            model.SetErrors("Name", new ErrorWithVisual { Owner = hasOwner ? box : null });
            panel.Children.Add(box);
            return new WeakReference(box);
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static void VerifyVisualIsShown(WeakReference box)
        {
            var element = (TextBox)box.Target;
            VerifyCovers(((ErrorWithVisual)Validation.GetErrors(element)[0].ErrorContent).Visual, element);
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static WeakReference CreateBoxWithError(Model model)
        {
            model.SetErrors("Name", "a");
            return new WeakReference(Bind(new TextBox(), TextBox.TextProperty, model, "Name"));
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static WeakReference BindToNewModel(TextBox box)
        {
            var model = new Model();
            model.SetErrors("Name", "a");
            Bind(box, TextBox.TextProperty, model, "Name");
            return new WeakReference(model);
        }

        [TestMethod]
        [Description("In an app that does not opt in, bindings work as they did before, even if they ask for validation.")]
        public void DoesNothingUntilTheAppOptsIn()
        {
            try
            {
                UIExecutor.Execute(() =>
                {
                    // Back to the state that an app starts with.
                    TestServices.Utilities.ResetOptionalChanges();
                    Verify.IsFalse(XamlOptionalChanges.IsChangeEnabled(XamlChangeId.BindingValidation));

                    var error = new ErrorWithVisual();
                    var model = new Model();
                    int events = 0;
                    var box = new TextBox();
                    TestServices.WindowHelper.WindowContent = box;
                    Validation.AddErrorHandler(box, (sender, args) => events++);
                    Validation.SetErrorTemplate(box, ErrorWithVisual.Template);

                    Bind(box, FrameworkElement.TagProperty, model, "Name", b =>
                    {
                        b.NotifyOnValidationError = true;
                        Verify.IsTrue(b.ValidatesOnNotifyDataErrors);
                    });
                    model.SetErrors("Name", error);
                    VerifyErrors(box, "");
                    Verify.AreEqual(0, model.Subscribers);
                    Verify.AreEqual(0, model.GetErrorsCalls);

                    Bind(box, TextBox.TextProperty, model, "Strict", b => { TwoWay(b); b.ValidatesOnExceptions = true; b.NotifyOnValidationError = true; });
                    box.Text = "bad";
                    VerifyErrors(box, "");
                    Verify.AreEqual("bad", box.Text);
                    Verify.AreEqual("strict", model.Strict);

                    Bind(box, TextBox.TextProperty, model, "Age", TwoWay);
                    box.Text = "abc";
                    VerifyErrors(box, "");
                    Verify.AreEqual(5, model.Age);

                    box.UpdateLayout();
                    var peer = FrameworkElementAutomationPeer.CreatePeerForElement(box);
                    Verify.AreEqual("", peer.GetHelpText());
                    Verify.IsTrue(peer.IsDataValidForForm());
                    Verify.AreEqual(0, events);
                    Verify.IsFalse(IsInTree(error.Visual));
                    Verify.AreEqual(0, model.Subscribers);
                    Verify.AreEqual(0, model.GetErrorsCalls);
                });
            }
            finally
            {
                try
                {
                    TestServices.WindowHelper.ResetWindowContentAndWaitForIdle();
                }
                finally
                {
                    TestServices.WindowHelper.InitializeXaml();
                }
            }

            UIExecutor.Execute(() => Verify.IsTrue(XamlOptionalChanges.IsChangeEnabled(XamlChangeId.BindingValidation)));
        }

        private static void TwoWay(Binding binding)
        {
            binding.Mode = BindingMode.TwoWay;
            binding.UpdateSourceTrigger = UpdateSourceTrigger.PropertyChanged;
        }

        private static T Bind<T>(T element, DependencyProperty property, Model model, string path, Action<Binding> configure = null)
            where T : FrameworkElement
        {
            var binding = new Binding { Path = new PropertyPath(path), Mode = BindingMode.OneWay };
            configure?.Invoke(binding);
            element.DataContext = model;
            BindingOperations.SetBinding(element, property, binding);
            return element;
        }

        private static void VerifyErrors(DependencyObject element, string expected)
        {
            Verify.AreEqual(expected, string.Join("|", Validation.GetErrors(element).Select(error => error.ErrorContent)));
            Verify.AreEqual(expected.Length > 0, Validation.GetHasError(element));
        }

        private static void VerifyThrows(Action action)
        {
            Exception exception = null;
            try
            {
                action();
            }
            catch (Exception e)
            {
                exception = e;
            }
            Verify.IsNotNull(exception);
        }

        private static bool IsInTree(FrameworkElement visual)
        {
            return visual.XamlRoot != null && VisualTreeHelper.GetParent(visual) != null;
        }

        private static void VerifyCovers(FrameworkElement visual, FrameworkElement element)
        {
            Verify.IsTrue(IsInTree(visual));
            Verify.AreEqual(element.ActualWidth, visual.ActualWidth);
            Verify.AreEqual(element.ActualHeight, visual.ActualHeight);
            Verify.AreEqual(new Point(0, 0), visual.TransformToVisual(element).TransformPoint(new Point(0, 0)));
        }

        // An error whose template shows an element that the test can examine.
        private class ErrorWithVisual
        {
            public Border Visual { get; } = new Border();
            public object Owner { get; set; }

            public static ControlTemplate Template => (ControlTemplate)XamlReader.Load(
                $"<ControlTemplate {Xmlns}><ContentPresenter Content='{{Binding [0].ErrorContent.Visual}}' HorizontalContentAlignment='Stretch' VerticalContentAlignment='Stretch' /></ControlTemplate>");
        }

        private class CallbackText
        {
            private Action _callback;

            public CallbackText(Action callback) => _callback = callback;

            public override string ToString()
            {
                // Once, so that an error that is read again does not start over.
                var callback = _callback;
                _callback = null;
                callback?.Invoke();
                return "text";
            }
        }

        private class CallbackPanel : Panel
        {
            private readonly Action _callback;

            public CallbackPanel(Action callback) => _callback = callback;

            protected override Size ArrangeOverride(Size finalSize)
            {
                _callback();
                return finalSize;
            }
        }

        private class Model : INotifyPropertyChanged, INotifyDataErrorInfo
        {
            private readonly Dictionary<string, object[]> _errors = new Dictionary<string, object[]>();
            private string _name = "name";
            private string _strict = "strict";
            private Model _child;

            public event PropertyChangedEventHandler PropertyChanged;
            private EventHandler<DataErrorsChangedEventArgs> _errorsChanged;

            public event EventHandler<DataErrorsChangedEventArgs> ErrorsChanged
            {
                add
                {
                    var subscribing = Subscribing;
                    Subscribing = null;
                    subscribing?.Invoke();
                    _errorsChanged += ThrowOnSubscribe ? throw new NotSupportedException() : value;
                }
                remove
                {
                    var unsubscribing = Unsubscribing;
                    Unsubscribing = null;
                    unsubscribing?.Invoke();
                    _errorsChanged -= value;
                }
            }

            public bool ThrowOnSubscribe { get; set; }

            // Run once, the next time that ErrorsChanged gets or loses a handler, or that Child is set.
            public Action Subscribing { get; set; }
            public Action Unsubscribing { get; set; }
            public Action ChildSet { get; set; }

            // Runs each time that Name is set.
            public Action NameSet { get; set; }

            // Runs each time that Name is read.
            public Action NameGet { get; set; }

            // Name, without running NameGet.
            public string StoredName => _name;

            public string Name { get { NameGet?.Invoke(); return _name; } set { _name = value; Raise(nameof(Name)); NameSet?.Invoke(); } }
            public string Other { get; set; } = "other";
            public int Age { get; set; } = 5;
            public Model Child
            {
                get => _child;
                set
                {
                    _child = value;
                    var childSet = ChildSet;
                    ChildSet = null;
                    childSet?.Invoke();
                    Raise(nameof(Child));
                }
            }


            public string this[string key] => key;

            public string Strict
            {
                get => _strict;
                set => _strict = value == "bad" ? throw new ArgumentException("Bad value") : value;
            }

            public int Subscribers => _errorsChanged?.GetInvocationList().Length ?? 0;
            public int GetErrorsCalls { get; private set; }
            public Func<IEnumerable> GetErrorsOverride { get; set; }

            public bool HasErrors
            {
                get
                {
                    lock (_errors)
                    {
                        return _errors.Values.Any(errors => errors.Length > 0);
                    }
                }
            }

            public IEnumerable GetErrors(string propertyName)
            {
                GetErrorsCalls++;
                if (GetErrorsOverride != null)
                {
                    return GetErrorsOverride();
                }
                lock (_errors)
                {
                    return _errors.TryGetValue(propertyName ?? "", out var errors) ? errors : Array.Empty<object>();
                }
            }

            public void SetErrors(string propertyName, params object[] errors)
            {
                lock (_errors)
                {
                    _errors[propertyName] = errors;
                }
                _errorsChanged?.Invoke(this, new DataErrorsChangedEventArgs(propertyName));
            }

            public void Raise(string propertyName) => PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(propertyName));
        }
    }
}
