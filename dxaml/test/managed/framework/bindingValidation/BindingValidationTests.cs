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
        [Description("All elements without errors have the same empty collection, as in WPF, and it stays empty.")]
        public void ElementsWithoutErrorsShareAnEmptyCollection()
        {
            UIExecutor.Execute(() =>
            {
                var model = new Model();
                var box = Bind(new TextBox(), TextBox.TextProperty, model, "Name");
                var other = new Border();
                var empty = Validation.GetErrors(box);
                Verify.AreSame(empty, Validation.GetErrors(box));
                Verify.AreSame(empty, box.GetValue(Validation.ErrorsProperty));
                Verify.AreSame(empty, Validation.GetErrors(other));

                model.SetErrors("Name", "a");
                VerifyErrors(box, "a");
                VerifyErrors(other, "");
                Verify.AreEqual(0, empty.Count);
                Verify.AreSame(Validation.GetErrors(box), box.GetValue(Validation.ErrorsProperty));

                model.SetErrors("Name");
                VerifyErrors(box, "");
                Verify.AreSame(empty, Validation.GetErrors(box));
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

        [TestMethod]
        [Description("Handlers can be added to and removed from the empty collection. A collection with errors raises VectorChanged.")]
        public void VectorChangedIsRaisedForErrors()
        {
            UIExecutor.Execute(() =>
            {
                var model = new Model();
                var box = Bind(new TextBox(), TextBox.TextProperty, model, "Name");
                var items = new ItemsControl();
                BindingOperations.SetBinding(items, ItemsControl.ItemsSourceProperty, new Binding { Source = box, Path = new PropertyPath("(Validation.Errors)") });

                var listener = new ErrorsListener();
                var empty = (IObservableVector<object>)Validation.GetErrors(box);
                empty.VectorChanged += listener.OnVectorChanged;
                empty.VectorChanged -= listener.OnVectorChanged;
                empty.VectorChanged += listener.OnVectorChanged;

                model.SetErrors("Name", "a");
                Verify.AreEqual(0, listener.Changes.Count);
                Verify.AreEqual(1, items.Items.Count);

                var errors = (IObservableVector<object>)Validation.GetErrors(box);
                errors.VectorChanged += listener.OnVectorChanged;
                model.SetErrors("Name", "a", "b");
                Verify.AreEqual("ItemInserted 1", string.Join("|", listener.Changes));
                Verify.AreEqual(2, items.Items.Count);

                errors.VectorChanged -= listener.OnVectorChanged;
                model.SetErrors("Name", "a", "b", "c");
                Verify.AreEqual(1, listener.Changes.Count);

                model.SetErrors("Name");
                Verify.AreEqual(0, items.Items.Count);
                model.SetErrors("Name", "d");
                Verify.AreEqual(1, items.Items.Count);
                Verify.AreEqual(1, listener.Changes.Count);
                empty.VectorChanged -= listener.OnVectorChanged;
            });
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
        [Description("Errors come from the object that has the bound property, also after that object changes.")]
        public void ErrorsFollowTheSource()
        {
            UIExecutor.Execute(() =>
            {
                var child = new Model();
                child.SetErrors("Name", "c1");
                var model = new Model { Child = child };
                model.SetErrors("Child", "about the child");
                var box = Bind(new TextBox(), TextBox.TextProperty, null, "Child.Name");
                VerifyErrors(box, "");

                box.DataContext = model;
                VerifyErrors(box, "c1");

                var child2 = new Model();
                child2.SetErrors("Name", "c2");
                model.Child = child2;
                VerifyErrors(box, "c2");
                Verify.AreEqual(0, child.Subscribers);

                box.DataContext = null;
                VerifyErrors(box, "");
                Verify.AreEqual(0, child2.Subscribers);
            });
        }

        [TestMethod]
        [Description("Indexers report errors under the name Item[], as in WPF.")]
        public void IndexerErrors()
        {
            UIExecutor.Execute(() =>
            {
                var model = new Model();
                model.SetErrors("Item[]", "indexer");
                var box = Bind(new TextBox(), TextBox.TextProperty, model, "[key]");
                VerifyErrors(box, "indexer");

                model.SetErrors("Item[]");
                VerifyErrors(box, "");
            });
        }

        [TestMethod]
        [Description("The bound value's errors about itself are reported too. An empty path has the object as both source and value.")]
        public void EntityErrors()
        {
            UIExecutor.Execute(() =>
            {
                var child = new Model();
                var model = new Model { Child = child };
                var box = Bind(new TextBox(), FrameworkElement.TagProperty, model, "Child");
                model.SetErrors("Child", "property");
                child.SetErrors("", "value");
                VerifyErrors(box, "property|value");

                model.Child = new Model();
                VerifyErrors(box, "property");
                Verify.AreEqual(0, child.Subscribers);

                var text = Bind(new TextBlock(), FrameworkElement.TagProperty, child, "");
                VerifyErrors(text, "value|value");
            });
        }

        [TestMethod]
        [Description("When the user picks another object, its errors replace those of the previous one.")]
        public void EntityErrorsFollowTheTarget()
        {
            UIExecutor.Execute(() =>
            {
                var first = new Model();
                first.SetErrors("", "first");
                var second = new Model();
                second.SetErrors("", "second");
                var model = new Model { Child = first };
                var list = new ListView { ItemsSource = new[] { first, new Model(), second } };
                Bind(list, ListView.SelectedItemProperty, model, "Child", b => b.Mode = BindingMode.TwoWay);
                VerifyErrors(list, "first");

                list.SelectedIndex = 1;
                VerifyErrors(list, "");
                Verify.AreEqual(0, first.Subscribers);

                list.SelectedIndex = 2;
                VerifyErrors(list, "second");
                second.SetErrors("");
                VerifyErrors(list, "");
            });
        }

        [TestMethod]
        [Description("Models can raise ErrorsChanged on any thread.")]
        public void ErrorsChangedOnAnotherThread()
        {
            var model = new Model();
            TextBox box = null;
            UIExecutor.Execute(() => box = Bind(new TextBox(), TextBox.TextProperty, model, "Name"));

            for (int i = 0; i < 100; i++)
            {
                model.SetErrors("Name", "error " + i);
            }
            TestServices.WindowHelper.WaitForIdle();
            UIExecutor.Execute(() => VerifyErrors(box, "error 99"));

            model.SetErrors("Name");
            TestServices.WindowHelper.WaitForIdle();
            UIExecutor.Execute(() => VerifyErrors(box, ""));
        }

        [TestMethod]
        [Description("OneTime bindings read the errors once.")]
        public void OneTimeBindings()
        {
            UIExecutor.Execute(() =>
            {
                var model = new Model();
                model.SetErrors("Name", "first");
                var box = Bind(new TextBox(), TextBox.TextProperty, model, "Name", b => b.Mode = BindingMode.OneTime);
                model.SetErrors("Name", "second");
                VerifyErrors(box, "first");
                Verify.AreEqual(0, model.Subscribers);
            });
        }

        [TestMethod]
        [Description("A GetErrors that fails does not change the errors, and one that returns null means that there are none.")]
        public void GetErrorsThrowsOrReturnsNull()
        {
            UIExecutor.Execute(() =>
            {
                var model = new Model();
                model.SetErrors("Name", "a");
                model.SetErrors("Other", "o");
                var box = Bind(new TextBox(), TextBox.TextProperty, model, "Name");

                model.GetErrorsOverride = () => throw new NotSupportedException();
                model.SetErrors("Name", "b");
                VerifyErrors(box, "a");

                model.GetErrorsOverride = () => null;
                model.SetErrors("Name");
                VerifyErrors(box, "");
            });
        }

        [TestMethod]
        [Description("A model that does not let others listen to ErrorsChanged does not break the binding.")]
        public void CannotListenToErrorsChanged()
        {
            UIExecutor.Execute(() =>
            {
                var model = new Model { ThrowOnSubscribe = true };
                model.SetErrors("Name", "a");
                var box = Bind(new TextBox(), TextBox.TextProperty, model, "Name");
                Verify.AreEqual("name", box.Text);
                VerifyErrors(box, "a");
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
        [Description("Event handlers can change the source, and remove the binding that the event is about.")]
        public void ErrorEventHandlersCanChangeTheBinding()
        {
            UIExecutor.Execute(() =>
            {
                var model = new Model();
                var box = new TextBox();
                bool isFirst = true;
                Validation.AddErrorHandler(box, (sender, args) =>
                {
                    if (isFirst)
                    {
                        isFirst = false;
                        model.Name = "from the handler";
                        Verify.AreEqual("from the handler", box.Text);
                        box.ClearValue(TextBox.TextProperty);
                    }
                });
                Bind(box, TextBox.TextProperty, model, "Name", b => b.NotifyOnValidationError = true);
                model.SetErrors("Name", "a", "b", "c");

                VerifyErrors(box, "");
                Verify.AreEqual(0, model.Subscribers);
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
        [Description("If an event handler changes the value while the target is updated, the errors are those of the latest value.")]
        public void ErrorEventHandlersCanChangeTheValueDuringATargetUpdate()
        {
            VerifyValueChangedByErrorEventHandler((target, model, value) => model.Child = value);
        }

        [TestMethod]
        [Description("If an event handler changes the value while the source is updated, the errors are those of the latest value.")]
        public void ErrorEventHandlersCanChangeTheValueDuringASourceUpdate()
        {
            VerifyValueChangedByErrorEventHandler((target, model, value) => target.Tag = value);
        }

        private static void VerifyValueChangedByErrorEventHandler(Action<Border, Model, Model> update)
        {
            UIExecutor.Execute(() =>
            {
                var first = new Model();
                first.SetErrors("", "first");
                var second = new Model();
                second.SetErrors("", "second");
                var model = new Model();
                var target = new Border();
                Validation.AddErrorHandler(target, (sender, args) =>
                {
                    if (args.Action == ValidationErrorEventAction.Removed && model.Child == first)
                    {
                        model.Child = second;
                    }
                });
                Bind(target, FrameworkElement.TagProperty, model, "Child", b => { TwoWay(b); b.ValidatesOnExceptions = true; b.NotifyOnValidationError = true; });
                target.Tag = "not a model";
                Verify.AreEqual(1, Validation.GetErrors(target).Count);

                update(target, model, first);
                Verify.AreSame(second, model.Child);
                Verify.AreSame(second, target.Tag);
                VerifyErrors(target, "second");
                Verify.AreEqual(0, first.Subscribers);

                second.SetErrors("");
                VerifyErrors(target, "");
            });
        }

        [TestMethod]
        [Description("A model can change the value, or remove the binding, while the binding subscribes to its errors.")]
        public void ErrorsChangedAccessorsCanChangeTheBinding()
        {
            UIExecutor.Execute(() =>
            {
                foreach (bool isValueSubscribed in new[] { true, false })
                {
                    Log.Comment(isValueSubscribed ? "The value changes the value" : "The object that has the bound property changes the value");
                    var first = new Model();
                    first.SetErrors("", "first");
                    var second = new Model();
                    second.SetErrors("", "second");
                    var model = new Model { Child = first };
                    (isValueSubscribed ? first : model).Subscribing = () => model.Child = second;
                    var target = Bind(new Border(), FrameworkElement.TagProperty, model, "Child");
                    Verify.AreSame(second, target.Tag);
                    VerifyErrors(target, "second");
                    Verify.AreEqual(0, first.Subscribers);
                    Verify.AreEqual(1, second.Subscribers);
                    Verify.AreEqual(1, model.Subscribers);

                    second.SetErrors("", "changed");
                    VerifyErrors(target, "changed");

                    target.ClearValue(FrameworkElement.TagProperty);
                    VerifyErrors(target, "");
                    Verify.AreEqual(0, first.Subscribers + second.Subscribers + model.Subscribers);
                }

                Log.Comment("The model removes the binding");
                var other = new Model();
                other.SetErrors("Name", "a");
                var box = new TextBox();
                other.Subscribing = () => box.ClearValue(TextBox.TextProperty);
                Bind(box, TextBox.TextProperty, other, "Name");
                VerifyErrors(box, "");
                Verify.AreEqual(0, other.Subscribers);
            });
        }

        [TestMethod]
        [Description("A model can change the value, or remove the binding, while the binding unsubscribes from its errors.")]
        public void ErrorsChangedRemoveAccessorsCanChangeTheBinding()
        {
            UIExecutor.Execute(() =>
            {
                Log.Comment("The old value changes the value");
                var first = CreateModel("", "first");
                var middle = CreateModel("", "middle");
                var second = CreateModel("", "second");
                var model = new Model { Child = first };
                var target = Bind(new Border(), FrameworkElement.TagProperty, model, "Child");
                first.Unsubscribing = () => model.Child = second;
                model.Child = middle;
                Verify.AreEqual(0, first.Subscribers);
                VerifyHasOnlyErrorsOf(second, middle, target);

                Log.Comment("The model removes a binding that is being removed");
                model = CreateModel("Name", "a");
                var box = Bind(new TextBox(), TextBox.TextProperty, model, "Name");
                model.Unsubscribing = () => box.ClearValue(TextBox.TextProperty);
                box.ClearValue(TextBox.TextProperty);
                VerifyErrors(box, "");
                Verify.AreEqual(0, model.Subscribers);
                Verify.IsNull(box.GetBindingExpression(TextBox.TextProperty));
            });
        }

        [TestMethod]
        [Description("If an event handler sets the target while the source changes, the errors are those of the new source.")]
        public void ErrorEventHandlersCanSetTheTargetWhileTheSourceChanges()
        {
            UIExecutor.Execute(() =>
            {
                var first = CreateModel("Age", "first");
                var second = CreateModel("Age", "second");
                var box = new TextBox();
                Validation.AddErrorHandler(box, (sender, args) =>
                {
                    if (args.Action == ValidationErrorEventAction.Removed && box.DataContext == second && second.Age == 5)
                    {
                        box.Text = "7";
                    }
                });
                Bind(box, TextBox.TextProperty, first, "Age", b => { TwoWay(b); b.NotifyOnValidationError = true; });
                box.Text = "abc";
                Verify.AreEqual(2, Validation.GetErrors(box).Count);

                box.DataContext = second;
                Verify.AreEqual(7, second.Age);
                VerifyErrors(box, "second");
                Verify.AreEqual(0, first.Subscribers);
                Verify.AreEqual(1, second.Subscribers);
            });
        }

        [TestMethod]
        [Description("If a callback for the target property changes the source, the errors are those of the latest value.")]
        public void TargetCallbacksCanChangeTheSource()
        {
            UIExecutor.Execute(() =>
            {
                foreach (bool isBinding in new[] { true, false })
                {
                    Log.Comment(isBinding ? "While the binding is set" : "While the target is updated");
                    var first = CreateModel("", "first");
                    var second = CreateModel("", "second");
                    var model = new Model { Child = isBinding ? first : null };
                    var target = new Border();
                    target.RegisterPropertyChangedCallback(FrameworkElement.TagProperty, (sender, args) =>
                    {
                        if (target.Tag == first)
                        {
                            target.DataContext = new Model { Child = second };
                        }
                    });
                    Bind(target, FrameworkElement.TagProperty, model, "Child");
                    if (!isBinding)
                    {
                        model.Child = first;
                    }
                    VerifyHasOnlyErrorsOf(second, first, target);
                }
            });
        }

        [TestMethod]
        [Description("If the property's setter changes the source, for example to show another page, the errors are those of the new source.")]
        public void SettersCanChangeTheSource()
        {
            UIExecutor.Execute(() =>
            {
                var first = CreateModel("", "first");
                var second = CreateModel("", "second");
                var model = new Model();
                var target = Bind(new Border(), FrameworkElement.TagProperty, model, "Child", TwoWay);
                model.ChildSet = () => target.DataContext = new Model { Child = second };
                target.Tag = first;
                Verify.AreEqual(0, model.Subscribers);
                VerifyHasOnlyErrorsOf(second, first, target);
            });
        }

        [TestMethod]
        [Description("A getter, converter or callback can report an error. Its handler can then change the value or remove the binding.")]
        public void ErrorsCanBeReportedWhileTheTargetIsUpdated()
        {
            UIExecutor.Execute(() =>
            {
                foreach (string reporter in new[] { "getter", "converter", "callback" })
                {
                    foreach (string handler in new[] { "removes", "corrects source", "corrects target" })
                    {
                        Log.Comment($"The {reporter} reports an error, the handler {handler}");
                        var model = new Model();
                        var target = new Border();
                        Action report = () =>
                        {
                            if (model.StoredName == "bad")
                            {
                                model.SetErrors("Name", "a");
                            }
                        };
                        if (reporter == "getter")
                        {
                            model.NameGet = report;
                        }
                        else if (reporter == "callback")
                        {
                            target.RegisterPropertyChangedCallback(FrameworkElement.TagProperty, (sender, args) => report());
                        }
                        int added = 0;
                        Validation.AddErrorHandler(target, (sender, args) =>
                        {
                            if (args.Action == ValidationErrorEventAction.Added && added++ == 0)
                            {
                                switch (handler)
                                {
                                    case "removes": target.ClearValue(FrameworkElement.TagProperty); break;
                                    case "corrects source": model.Name = "good"; break;
                                    case "corrects target": target.Tag = "good"; break;
                                }
                            }
                        });
                        Bind(target, FrameworkElement.TagProperty, model, "Name", b =>
                        {
                            TwoWay(b);
                            b.NotifyOnValidationError = true;
                            b.Converter = reporter == "converter" ? new CallbackConverter(report) : null;
                        });
                        model.Name = "bad";
                        Verify.AreEqual(1, added);
                        if (handler == "removes")
                        {
                            Verify.IsNull(target.Tag);
                            VerifyErrors(target, "");
                            Verify.AreEqual(0, model.Subscribers);
                        }
                        else
                        {
                            Verify.AreEqual("good", target.Tag);
                            Verify.AreEqual("good", model.StoredName);
                            VerifyErrors(target, "a");
                            model.SetErrors("Name");
                            VerifyErrors(target, "");
                        }
                    }
                }
            });
        }

        [TestMethod]
        [Description("Errors that a getter reports while the binding is set, or before a converter fails, are not lost.")]
        public void ErrorsReportedWhileBindingOrBeforeAFailureAreKept()
        {
            UIExecutor.Execute(() =>
            {
                var model = new Model();
                model.NameGet = () => model.SetErrors("Name", "from the getter");
                var target = Bind(new Border(), FrameworkElement.TagProperty, model, "Name");
                VerifyErrors(target, "from the getter");
                Verify.AreEqual(1, model.Subscribers);

                model = new Model();
                target = Bind(new Border(), FrameworkElement.TagProperty, model, "Name", b =>
                {
                    TwoWay(b);
                    b.Converter = new CallbackConverter(null, () =>
                    {
                        model.SetErrors("Name", "from the converter");
                        throw new FormatException("rejected");
                    });
                });
                VerifyThrows(() => target.Tag = "x");
                VerifyErrors(target, "from the converter");
            });
        }

        [TestMethod]
        [Description("An error from an edit is kept if the target was updated earlier in the same operation.")]
        public void UpdateErrorsAfterATargetUpdateAreKept()
        {
            UIExecutor.Execute(() =>
            {
                Log.Comment("While a binding is replaced");
                var model = new Model();
                var target = Bind(new Border(), FrameworkElement.TagProperty, CreateModel("Name", "old"), "Name", b => b.NotifyOnValidationError = true);
                Validation.AddErrorHandler(target, (sender, args) =>
                {
                    if (args.Action == ValidationErrorEventAction.Removed)
                    {
                        model.Age = 6;
                        model.Raise("Age");
                        target.Tag = "abc";
                    }
                });
                BindingOperations.SetBinding(target, FrameworkElement.TagProperty, new Binding { Path = new PropertyPath("Age"), Source = model, Mode = BindingMode.TwoWay });
                Verify.AreEqual("abc", target.Tag);
                Verify.AreEqual(6, model.Age);
                Verify.AreEqual(1, Validation.GetErrors(target).Count);

                foreach (bool isConversion in new[] { true, false })
                {
                    Log.Comment(isConversion ? "While a value is converted, and then the conversion fails" : "While a value is converted, and then the setter fails");
                    model = new Model();
                    string path = isConversion ? "Age" : "Strict";
                    target = Bind(new Border(), FrameworkElement.TagProperty, model, path, b =>
                    {
                        TwoWay(b);
                        b.ValidatesOnExceptions = true;
                        b.Converter = new CallbackConverter(null, () => model.Raise(path));
                    });
                    target.Tag = "bad";
                    Verify.AreEqual(1, Validation.GetErrors(target).Count);
                }
            });
        }

        [TestMethod]
        [Description("The app gets the message of its converter's exception, even if the converter also changes the errors.")]
        public void ConverterExceptionsKeepTheirMessage()
        {
            UIExecutor.Execute(() =>
            {
                var model = CreateModel("Name", "a");
                model.SetErrors("Other", "keeps HasErrors true");
                var target = Bind(new Border(), FrameworkElement.TagProperty, model, "Name", b =>
                {
                    TwoWay(b);
                    b.Converter = new CallbackConverter(null, () =>
                    {
                        model.GetErrorsOverride = () => throw new InvalidOperationException("from GetErrors");
                        model.SetErrors("Name");
                        throw new FormatException("rejected");
                    });
                });
                string message = null;
                try
                {
                    target.Tag = "x";
                }
                catch (Exception e)
                {
                    message = e.Message;
                }
                Verify.AreEqual("rejected", message);
            });
        }

        [TestMethod]
        [Description("A theme change can read the value again. If that reports an error, its handler can remove the binding.")]
        public void ErrorsCanBeReportedWhileTheThemeChanges()
        {
            UIExecutor.Execute(() =>
            {
                foreach (bool removes in new[] { true, false })
                {
                    // The value is read to see whether it changes with the theme, and once more to update the property.
                    foreach (int readThatReports in new[] { 1, 2, 3 })
                    {
                        Log.Comment($"Read {readThatReports} reports an error, the handler {(removes ? "removes the binding" : "does nothing")}");
                        var model = new Model { Name = null };
                        var target = (Border)XamlReader.Load(
                            $"<Border {Xmlns} Tag='{{Binding Name, TargetNullValue={{ThemeResource TextFillColorPrimaryBrush}}, NotifyOnValidationError=True}}' />");
                        target.DataContext = model;
                        target.RequestedTheme = ElementTheme.Light;
                        TestServices.WindowHelper.WindowContent = target;
                        target.UpdateLayout();
                        var lightBrush = target.Tag;
                        Verify.IsNotNull(lightBrush);
                        Validation.AddErrorHandler(target, (sender, args) =>
                        {
                            if (removes)
                            {
                                target.ClearValue(FrameworkElement.TagProperty);
                            }
                        });
                        int reads = 0;
                        model.NameGet = () =>
                        {
                            if (++reads == readThatReports)
                            {
                                model.SetErrors("Name", "a");
                            }
                        };
                        target.RequestedTheme = ElementTheme.Dark;
                        target.UpdateLayout();
                        Verify.IsTrue(reads >= readThatReports);
                        VerifyErrors(target, removes ? "" : "a");
                        Verify.AreEqual(removes ? 0 : 1, model.Subscribers);
                        if (removes)
                        {
                            Verify.IsNull(target.Tag);
                        }
                        else
                        {
                            Verify.IsNotNull(target.Tag);
                            Verify.AreNotSame(lightBrush, target.Tag);
                        }
                    }
                }
            });
        }

        [TestMethod]
        [Description("A successful edit reads the errors again, for models that do not raise ErrorsChanged.")]
        public void EditsReadTheErrorsAgain()
        {
            UIExecutor.Execute(() =>
            {
                var model = new Model { ThrowOnSubscribe = true };
                var target = Bind(new Border(), FrameworkElement.TagProperty, model, "Name", TwoWay);
                VerifyErrors(target, "");
                model.SetErrors("Name", "a");
                target.Tag = "bad";
                VerifyErrors(target, "a");
                model.SetErrors("Name");
                int calls = model.GetErrorsCalls;
                target.Tag = "good";
                VerifyErrors(target, "");
                Verify.AreEqual(calls, model.GetErrorsCalls);
            });
        }

        [TestMethod]
        [Description("When a binding is replaced, removing the old errors can change the new source.")]
        public void ErrorEventHandlersCanChangeTheSourceOfTheNewBinding()
        {
            UIExecutor.Execute(() =>
            {
                var first = CreateModel("", "first");
                var second = CreateModel("", "second");
                var model = new Model { Child = first };
                var target = Bind(new Border(), FrameworkElement.TagProperty, CreateModel("Name", "old"), "Name", b => b.NotifyOnValidationError = true);
                Validation.AddErrorHandler(target, (sender, args) =>
                {
                    if (args.Action == ValidationErrorEventAction.Removed && model.Child == first)
                    {
                        model.Child = second;
                    }
                });
                BindingOperations.SetBinding(target, FrameworkElement.TagProperty, new Binding { Path = new PropertyPath("Child"), Source = model, Mode = BindingMode.OneWay });
                VerifyHasOnlyErrorsOf(second, first, target);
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
        [Description("If the property's setter selects another object in the path, the errors are those of the new object.")]
        public void SettersCanChangeThePath()
        {
            UIExecutor.Execute(() =>
            {
                foreach (bool throws in new[] { false, true })
                {
                    foreach (bool isSameObject in new[] { false, true })
                    {
                        Log.Comment($"The setter {(throws ? "throws" : "succeeds")}, {(isSameObject ? "same" : "next")} object");
                        var first = CreateModel("Name", "first");
                        var second = CreateModel("Name", "second");
                        var model = new Model { Child = first };
                        var target = Bind(new Border(), FrameworkElement.TagProperty, model, "Child.Name", b => { TwoWay(b); b.ValidatesOnExceptions = true; });
                        first.NameSet = () =>
                        {
                            model.Child = isSameObject ? first : second;
                            if (throws)
                            {
                                throw new ArgumentException("rejected");
                            }
                        };
                        target.Tag = "typed";
                        Verify.AreEqual("typed", first.Name);
                        Verify.AreEqual("name", second.Name);
                        Verify.AreEqual(isSameObject || throws ? "typed" : "name", target.Tag);
                        VerifyErrors(target, !isSameObject ? "second" : throws ? "first|rejected" : "first");
                        Verify.AreEqual(isSameObject ? 1 : 0, first.Subscribers);
                        Verify.AreEqual(isSameObject ? 0 : 1, second.Subscribers);
                    }
                }
            });
        }

        [TestMethod]
        [Description("The property's setter can report an error and then remove the binding.")]
        public void SettersCanReportAnErrorAndRemoveTheBinding()
        {
            UIExecutor.Execute(() =>
            {
                var model = new Model();
                var target = Bind(new Border(), FrameworkElement.TagProperty, model, "Name", TwoWay);
                model.NameSet = () =>
                {
                    model.SetErrors("Name", "a");
                    target.ClearValue(FrameworkElement.TagProperty);
                };
                target.Tag = "typed";
                VerifyErrors(target, "");
                Verify.AreEqual(0, model.Subscribers);
            });
        }

        [TestMethod]
        [Description("If the property's setter reports an error, an event handler can correct the value in the source or the target.")]
        public void ErrorEventHandlersCanCorrectTheValueThatTheSetterRejects()
        {
            UIExecutor.Execute(() =>
            {
                foreach (bool setsTarget in new[] { true, false })
                {
                    var model = new Model();
                    model.NameSet = () => model.SetErrors("Name", model.Name == "bad" ? new object[] { "a" } : Array.Empty<object>());
                    var target = new Border();
                    int added = 0;
                    Validation.AddErrorHandler(target, (sender, args) =>
                    {
                        if (args.Action == ValidationErrorEventAction.Added)
                        {
                            added++;
                            if (setsTarget)
                            {
                                target.Tag = "good";
                            }
                            else
                            {
                                model.Name = "good";
                            }
                        }
                    });
                    Bind(target, FrameworkElement.TagProperty, model, "Name", b => { TwoWay(b); b.NotifyOnValidationError = true; });
                    target.Tag = "bad";
                    Verify.AreEqual(1, added);
                    Verify.AreEqual("good", target.Tag);
                    Verify.AreEqual("good", model.Name);
                    VerifyErrors(target, "");
                }
            });
        }

        private static Model CreateModel(string propertyName, string error)
        {
            var model = new Model();
            model.SetErrors(propertyName, error);
            return model;
        }

        private static void VerifyHasOnlyErrorsOf(Model second, Model first, Border target)
        {
            Verify.AreSame(second, target.Tag);
            VerifyErrors(target, "second");
            Verify.AreEqual(0, first.Subscribers);
            Verify.AreEqual(1, second.Subscribers);
            second.SetErrors("");
            VerifyErrors(target, "");
        }

        [TestMethod]
        [Description("If an error is removed while it is being added, the events have the same order as in WPF.")]
        public void EventOrderWhenAnErrorIsRemovedWhileItIsAdded()
        {
            UIExecutor.Execute(() =>
            {
                foreach (bool isHandler in new[] { true, false })
                {
                    var model = new Model();
                    var box = new TextBox();
                    var panel = new StackPanel();
                    panel.Children.Add(box);
                    var events = new List<string>();
                    bool isFirst = true;
                    Action clear = () =>
                    {
                        if (isFirst)
                        {
                            isFirst = false;
                            model.SetErrors("Name");
                        }
                    };
                    Validation.AddErrorHandler(panel, (sender, args) => events.Add("panel " + args.Action));
                    Validation.AddErrorHandler(box, (sender, args) =>
                    {
                        events.Add("box " + args.Action);
                        if (isHandler)
                        {
                            clear();
                        }
                    });
                    if (!isHandler)
                    {
                        box.RegisterPropertyChangedCallback(Validation.HasErrorProperty, (sender, args) => clear());
                    }
                    Bind(box, TextBox.TextProperty, model, "Name", b => b.NotifyOnValidationError = true);
                    model.SetErrors("Name", "a");
                    Verify.AreEqual(
                        isHandler ? "box Added, box Removed, panel Removed, panel Added" : "box Removed, panel Removed, box Added, panel Added",
                        string.Join(", ", events));
                    VerifyErrors(box, "");
                }
            });
        }

        [TestMethod]
        [Description("Event handlers can remove the binding whose source is being updated.")]
        public void ErrorEventHandlersCanRemoveTheBindingDuringAnUpdate()
        {
            UIExecutor.Execute(() =>
            {
                var model = new Model();
                var target = new Border();
                Validation.AddErrorHandler(target, (sender, args) => target.ClearValue(FrameworkElement.TagProperty));
                Bind(target, FrameworkElement.TagProperty, model, "Age", b => { TwoWay(b); b.NotifyOnValidationError = true; });
                target.Tag = "abc";
                VerifyErrors(target, "");
                Verify.IsNull(target.GetBindingExpression(FrameworkElement.TagProperty));
                Verify.AreEqual(5, model.Age);
            });
        }

        [TestMethod]
        [Description("Event handlers run once the old binding is completely gone, so they can set or remove the property again.")]
        public void ErrorEventHandlersCanReplaceTheRemovedBinding()
        {
            UIExecutor.Execute(() =>
            {
                Action<TextBox, Model>[] actions =
                {
                    (box, model) => box.ClearValue(TextBox.TextProperty),
                    (box, model) => box.Text = "local",
                    (box, model) => Bind(box, TextBox.TextProperty, model, "Child.Name"),
                };
                foreach (var remove in actions)
                {
                    foreach (bool rebind in new[] { false, true })
                    {
                        var model = new Model { Other = "other" };
                        model.SetErrors("Name", "a");
                        var box = new TextBox();
                        bool isFirst = true;
                        Validation.AddErrorHandler(box, (sender, args) =>
                        {
                            if (args.Action == ValidationErrorEventAction.Removed && isFirst)
                            {
                                isFirst = false;
                                if (rebind)
                                {
                                    Bind(box, TextBox.TextProperty, model, "Other", TwoWay);
                                }
                                else
                                {
                                    box.ClearValue(TextBox.TextProperty);
                                }
                            }
                        });
                        Bind(box, TextBox.TextProperty, model, "Name", b => b.NotifyOnValidationError = true);
                        remove(box, model);

                        Verify.IsFalse(isFirst);
                        VerifyErrors(box, "");
                        Verify.AreEqual(rebind ? "other" : "", box.Text);
                        Verify.AreEqual(rebind, box.GetBindingExpression(TextBox.TextProperty) != null);
                        box.Text = "new";
                        Verify.AreEqual(rebind ? "new" : "other", model.Other);
                    }
                }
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
        [Description("HasError and Errors agree, even if a callback for one of them changes the errors.")]
        public void PropertyCallbacksCanChangeTheErrors()
        {
            UIExecutor.Execute(() =>
            {
                foreach (var property in new[] { Validation.HasErrorProperty, Validation.ErrorsProperty })
                {
                    var model = new Model();
                    var box = Bind(new TextBox(), TextBox.TextProperty, model, "Name");
                    model.SetErrors("Name", "a");
                    int calls = 0;
                    box.RegisterPropertyChangedCallback(property, (sender, args) =>
                    {
                        if (calls++ == 0)
                        {
                            model.SetErrors("Name", "again");
                        }
                    });
                    model.SetErrors("Name");
                    Verify.IsTrue(calls > 0);
                    VerifyErrors(box, "again");

                    calls = 100;
                    model.SetErrors("Name");
                    VerifyErrors(box, "");
                }
            });
        }

        [TestMethod]
        [Description("Only bindings can change HasError and Errors.")]
        public void StateIsReadOnly()
        {
            UIExecutor.Execute(() =>
            {
                var model = new Model();
                model.SetErrors("Name", "a");
                var box = Bind(new TextBox(), TextBox.TextProperty, model, "Name");
                foreach (var property in new[] { Validation.HasErrorProperty, Validation.ErrorsProperty })
                {
                    var value = box.GetValue(property);
                    VerifyThrows(() => box.SetValue(property, value));
                    VerifyThrows(() => box.ClearValue(property));
                }
                VerifyErrors(box, "a");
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
        [Description("Other bindings can use the errors.")]
        public void BindingToErrors()
        {
            StackPanel panel = null;
            var model = new Model();
            UIExecutor.Execute(() =>
            {
                panel = (StackPanel)XamlReader.Load($@"
                    <StackPanel {Xmlns}>
                        <TextBox x:Name='box' Text='{{Binding Name}}' />
                        <TextBlock Text='{{Binding (Validation.Errors)[0].ErrorContent, ElementName=box}}' />
                        <ItemsControl ItemsSource='{{Binding (Validation.Errors), ElementName=box}}' />
                    </StackPanel>");
                panel.DataContext = model;
                TestServices.WindowHelper.WindowContent = panel;
            });
            TestServices.WindowHelper.WaitForIdle();
            UIExecutor.Execute(() =>
            {
                var text = (TextBlock)panel.Children[1];
                var items = (ItemsControl)panel.Children[2];
                var source = new CollectionViewSource();
                BindingOperations.SetBinding(source, CollectionViewSource.SourceProperty, new Binding { Source = panel.Children[0], Path = new PropertyPath("(Validation.Errors)") });

                void VerifyFollows(params string[] errors)
                {
                    model.SetErrors("Name", errors);
                    Verify.AreEqual(errors.FirstOrDefault() ?? "", text.Text);
                    Verify.AreEqual(errors.Length, items.Items.Count);
                    Verify.AreEqual(errors.Length, source.View.Count);
                }

                VerifyFollows();
                VerifyFollows("a");
                VerifyFollows("a", "b");
                VerifyFollows("b");
                VerifyFollows("b", "c");
                VerifyFollows();
                VerifyFollows("d");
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
        [Description("The corners of the default outline are parallel to those of the element, also when they change.")]
        public void DefaultOutlineFollowsTheCornerRadius()
        {
            WithProbeInDefaultTemplate(() =>
            {
                foreach (var (element, property) in new (FrameworkElement, DependencyProperty)[]
                {
                    (new Border(), Border.CornerRadiusProperty),
                    (new Grid(), Grid.CornerRadiusProperty),
                    (new StackPanel(), StackPanel.CornerRadiusProperty),
                    (new RelativePanel(), RelativePanel.CornerRadiusProperty),
                    (new ContentPresenter(), ContentPresenter.CornerRadiusProperty),
                    (new TextBox(), Control.CornerRadiusProperty),
                    (new PasswordBox(), Control.CornerRadiusProperty),
                    (new ComboBox(), Control.CornerRadiusProperty),
                    (new TextBlock(), null),
                })
                {
                    var error = new ErrorWithVisual();
                    var panel = ShowError(element, error);
                    VerifyOutlineRadius(error, property == null ? default : (CornerRadius)element.GetValue(property));
                    if (property == null)
                    {
                        continue;
                    }

                    // Square, the usual radius, a pill, and different corners.
                    foreach (var radius in new[] { new CornerRadius(0), new CornerRadius(4), new CornerRadius(100), new CornerRadius(0, 3, 8.5, 16), new CornerRadius(0) })
                    {
                        element.SetValue(property, radius);
                        VerifyOutlineRadius(error, radius);

                        // The outline is created again with the same radius.
                        panel.Children.Clear();
                        panel.Children.Add(element);
                        panel.UpdateLayout();
                        VerifyOutlineRadius(error, radius);
                    }
                }
            });
        }

        [TestMethod]
        [Description("The default outline goes around the input area, not around the header and the description, also when they change.")]
        public void DefaultOutlineLeavesOutTheHeader()
        {
            WithProbeInDefaultTemplate(() =>
            {
                foreach (var (box, inputPart) in new (Control, string)[]
                {
                    (new TextBox(), "BorderElement"),
                    (new PasswordBox(), "BorderElement"),
                    (new RichEditBox(), "BorderElement"),
                    (new AutoSuggestBox(), "BorderElement"),
                    (new ComboBox(), "Background"),
                })
                {
                    Log.Comment(box.GetType().Name);
                    var error = new ErrorWithVisual();
                    var panel = ShowError(box, error);
                    VerifyCovers(error.Visual, box);

                    foreach (double height in new[] { double.NaN, 150 })
                    {
                        box.Height = height;
                        foreach (var (header, description) in new[] { ("header", null), ("two\nlines", null), ("header", "description"), (null, "description"), (null, null) })
                        {
                            ((dynamic)box).Header = header;
                            ((dynamic)box).Description = description;
                            panel.UpdateLayout();
                            VerifyOutline(error, box, FindDescendant(box, inputPart));
                            Verify.AreEqual(header != null || description != null, error.Visual.ActualHeight < box.ActualHeight);
                        }
                    }
                }
            });
        }

        [TestMethod]
        [Description("A header in a hidden panel does not count, whether it had a layout before or not.")]
        public void DefaultOutlineWithAHiddenHeader()
        {
            WithProbeInDefaultTemplate(() =>
            {
                var control = new ContentControl
                {
                    Template = (ControlTemplate)XamlReader.Load(
                        $"<ControlTemplate {Xmlns} TargetType='ContentControl'><StackPanel><Grid x:Name='panel' Visibility='Collapsed'><Border x:Name='HeaderContentPresenter' Height='12' /></Grid><Border Height='30' /></StackPanel></ControlTemplate>"),
                };
                var error = new ErrorWithVisual();
                var panel = ShowError(control, error);
                VerifyCovers(error.Visual, control);

                FindDescendant(control, "panel").Visibility = Visibility.Visible;
                panel.UpdateLayout();
                Verify.AreEqual(42.0, control.ActualHeight);
                Verify.AreEqual(30.0, error.Visual.ActualHeight);

                FindDescendant(control, "panel").Visibility = Visibility.Collapsed;
                panel.UpdateLayout();
                Verify.AreEqual(30.0, control.ActualHeight);
                VerifyCovers(error.Visual, control);
            });
        }

        [TestMethod]
        [Description("In a template with the header or the description beside the input area, the default outline covers the whole element.")]
        public void DefaultOutlineWithTheHeaderBesideTheInput()
        {
            WithProbeInDefaultTemplate(() =>
            {
                foreach (var part in new[] { "HeaderContentPresenter", "DescriptionPresenter" })
                {
                    // The same parts, below each other and side by side, and with the part in a nested panel.
                    foreach (var (start, end, isBeside) in new[]
                    {
                        ("", "", false),
                        ("", "", true),
                        ("<StackPanel>", "</StackPanel>", false),
                        ("<StackPanel>", "</StackPanel>", true),
                    })
                    {
                        var label = $"{start}<Border x:Name='{part}' Width='50' Height='12' VerticalAlignment='Top' HorizontalAlignment='Left' />{end}";
                        var input = "<Border x:Name='input' Width='100' Height='30' />";
                        var children = part == "HeaderContentPresenter" ? label + input : input + label;
                        var control = new ContentControl
                        {
                            Template = (ControlTemplate)XamlReader.Load(
                                $"<ControlTemplate {Xmlns} TargetType='ContentControl'><Border Padding='5'><StackPanel Orientation='{(isBeside ? "Horizontal" : "Vertical")}'>{children}</StackPanel></Border></ControlTemplate>"),
                        };
                        var error = new ErrorWithVisual();
                        ShowError(control, error);
                        Log.Comment($"{part}, beside: {isBeside}, nested: {start.Length > 0}");
                        if (isBeside)
                        {
                            VerifyCovers(error.Visual, control);
                        }
                        else
                        {
                            // Without the part, but with the padding on the other side.
                            Verify.AreEqual(35.0, error.Visual.ActualHeight);
                            double top = error.Visual.TransformToVisual(control).TransformPoint(new Point(0, 0)).Y;
                            Verify.AreEqual(part == "HeaderContentPresenter" ? 17.0 : 0.0, top);
                        }
                    }
                }
            });
        }

        [TestMethod]
        [Description("Many outlines can appear and change in one layout pass.")]
        public void ManyOutlines()
        {
            UIExecutor.Execute(() =>
            {
                var model = new Model();
                var template = (ControlTemplate)XamlReader.Load(
                    $"<ControlTemplate {Xmlns} TargetType='ContentControl'><StackPanel><Border x:Name='HeaderContentPresenter' Height='{{Binding Age}}' /><Border Height='30' /></StackPanel></ControlTemplate>");
                var panel = new StackPanel();
                for (int i = 0; i < 300; i++)
                {
                    panel.Children.Add(Bind(new ContentControl { Template = template }, FrameworkElement.TagProperty, model, "Name"));
                }
                TestServices.WindowHelper.WindowContent = panel;
                panel.UpdateLayout();

                model.SetErrors("Name", "e");
                panel.UpdateLayout();
                model.Age = 12;
                model.Raise("Age");
                panel.UpdateLayout();
                Verify.AreEqual(300 * 42.0, panel.ActualHeight);
            });
        }

        [TestMethod]
        [Description("A template that the app sets gets the size of the whole element and no radius.")]
        public void CustomErrorTemplatesCoverTheWholeElement()
        {
            WithProbeInDefaultTemplate(() =>
            {
                var error = new ErrorWithVisual();
                var box = new TextBox { Header = "header", CornerRadius = new CornerRadius(8) };
                Validation.SetErrorTemplate(box, ErrorWithVisual.TemplateWithRadius);
                var panel = ShowError(box, error);
                VerifyCovers(error.Visual, box);
                VerifyOutlineRadius(error, default);

                box.CornerRadius = new CornerRadius(6);
                panel.UpdateLayout();
                VerifyCovers(error.Visual, box);
                VerifyOutlineRadius(error, default);

                box.ClearValue(Validation.ErrorTemplateProperty);
                panel.UpdateLayout();
                VerifyOutline(error, box, FindDescendant(box, "BorderElement"));
                VerifyOutlineRadius(error, box.CornerRadius);
            });
        }

        [TestMethod]
        [Description("The default outline has the critical color of the theme, and the text color in high contrast.")]
        public void DefaultOutlineFollowsTheTheme()
        {
            ContentControl host = null;
            Border text = null;
            UIExecutor.Execute(() =>
            {
                host = new ContentControl { Template = Validation.GetErrorTemplate(new Border()), CornerRadius = new CornerRadius(1, 2, 3, 4), Padding = new Thickness(0, 20, 0, 5) };
                text = (Border)XamlReader.Load($"<Border {Xmlns} Background='{{ThemeResource SystemColorWindowTextColorBrush}}' />");
                TestServices.WindowHelper.WindowContent = new Grid { Children = { host, text } };
            });
            TestServices.WindowHelper.WaitForIdle();

            Border GetOutline() => (Border)((Border)VisualTreeHelper.GetChild(host, 0)).Child;
            UIExecutor.Execute(() =>
            {
                var critical = global::Windows.UI.Color.FromArgb(0xFF, 0xC4, 0x2B, 0x1C);
                var criticalDark = global::Windows.UI.Color.FromArgb(0xFF, 0xFF, 0x99, 0xA4);
                foreach (var (theme, color) in new[] { (ElementTheme.Light, critical), (ElementTheme.Dark, criticalDark), (ElementTheme.Light, critical) })
                {
                    host.RequestedTheme = theme;
                    Verify.AreEqual(color, ((SolidColorBrush)GetOutline().BorderBrush).Color);
                    Verify.AreEqual(new Thickness(1), GetOutline().BorderThickness);
                    Verify.AreEqual(new Thickness(-1), GetOutline().Margin);
                    Verify.AreEqual(host.CornerRadius, GetOutline().CornerRadius);
                    Verify.AreEqual(host.Padding, ((Border)GetOutline().Parent).Padding);
                }
                host.RequestedTheme = ElementTheme.Default;
            });

            var previousTheme = HighContrastTheme.None;
            try
            {
                UIExecutor.Execute(() =>
                {
                    previousTheme = TestServices.ThemingHelper.HighContrastTheme;
                    TestServices.ThemingHelper.HighContrastTheme = HighContrastTheme.Test;
                });
                TestServices.WindowHelper.WaitForIdle();
                UIExecutor.Execute(() =>
                {
                    Verify.AreEqual(((SolidColorBrush)text.Background).Color, ((SolidColorBrush)GetOutline().BorderBrush).Color);
                    Verify.AreEqual(new Thickness(2), GetOutline().BorderThickness);
                    Verify.AreEqual(new Thickness(-2), GetOutline().Margin);
                });
            }
            finally
            {
                UIExecutor.Execute(() => TestServices.ThemingHelper.HighContrastTheme = previousTheme);
                TestServices.WindowHelper.WaitForIdle();
            }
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
        [Description("Objects that are not elements have errors too. Containers in a virtualized list have those of their current item.")]
        public void OtherTargets()
        {
            UIExecutor.Execute(() =>
            {
                var model = new Model();
                model.SetErrors("Age", "a");
                var brush = new SolidColorBrush();
                BindingOperations.SetBinding(brush, Brush.OpacityProperty, new Binding { Source = model, Path = new PropertyPath("Age") });
                VerifyErrors(brush, "a");
                model.SetErrors("Age");
                VerifyErrors(brush, "");
            });

            ListView list = null;
            var items = Enumerable.Range(0, 200).Select(i => new Model { Name = "item " + i }).ToList();
            UIExecutor.Execute(() =>
            {
                for (int i = 0; i < items.Count; i += 2)
                {
                    items[i].SetErrors("Name", "error " + i);
                }
                list = new ListView
                {
                    Height = 300,
                    ItemsSource = items,
                    ItemTemplate = (DataTemplate)XamlReader.Load($"<DataTemplate {Xmlns}><TextBlock Text='{{Binding Name}}' /></DataTemplate>"),
                };
                TestServices.WindowHelper.WindowContent = list;
            });
            foreach (int index in new[] { 0, 60, 150, 0 })
            {
                TestServices.WindowHelper.WaitForIdle();
                UIExecutor.Execute(() => list.ScrollIntoView(items[index], ScrollIntoViewAlignment.Leading));
                TestServices.WindowHelper.WaitForIdle();
                UIExecutor.Execute(() =>
                {
                    int realized = 0;
                    for (int i = 0; i < items.Count; i++)
                    {
                        if (list.ContainerFromIndex(i) is ListViewItem container && container.ContentTemplateRoot is TextBlock text)
                        {
                            realized++;
                            Verify.AreEqual("item " + i, text.Text);
                            VerifyErrors(text, i % 2 == 0 ? "error " + i : "");
                        }
                    }
                    Verify.IsTrue(realized > 3 && realized < items.Count);
                });
            }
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

        [TestMethod]
        [Description("A value that reports its own errors is not kept alive after it is replaced, and does not keep the element alive.")]
        public void ValuesWithErrorsDoNotLeak()
        {
            var model = new Model();
            var newValue = CreateModel("", "new");
            WeakReference oldValue = null;
            WeakReference element = null;
            UIExecutor.Execute(() =>
            {
                element = BindToReplacedChild(model, newValue, out oldValue);
                Verify.AreEqual(1, newValue.Subscribers);
            });
            CollectGarbageWhileAnyExists(new List<WeakReference> { oldValue, element });
            TestServices.WindowHelper.WaitForIdle();
            Verify.IsFalse(Exists(oldValue));
            Verify.IsFalse(Exists(element));
            Verify.AreEqual(0, newValue.Subscribers);
            GC.KeepAlive(model);
        }

        // Keeps the element, so that only the old value can be collected.
        [TestMethod]
        [Description("A value that reports its own errors is not kept alive by an element that now has another value.")]
        public void ReplacedValuesWithErrorsDoNotLeak()
        {
            var model = new Model();
            var target = new Border[1];
            WeakReference oldValue = null;
            UIExecutor.Execute(() =>
            {
                target[0] = new Border();
                oldValue = BindToNewChild(target[0], model);
                model.Child = CreateModel("", "new");
                VerifyErrors(target[0], "new");
            });
            CollectGarbageWhileAnyExists(new List<WeakReference> { oldValue });
            Verify.IsFalse(Exists(oldValue));
            GC.KeepAlive(target);
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static WeakReference BindToReplacedChild(Model model, Model newValue, out WeakReference oldValue)
        {
            var target = new Border();
            oldValue = BindToNewChild(target, model);
            model.Child = newValue;
            VerifyErrors(target, "new");
            return new WeakReference(target);
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static WeakReference BindToNewChild(Border target, Model model)
        {
            model.Child = CreateModel("", "old");
            Bind(target, FrameworkElement.TagProperty, model, "Child");
            VerifyErrors(target, "old");
            return new WeakReference(model.Child);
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

        // Apps cannot reach the default outline. This puts an element into its template that the test can examine.
        private static void WithProbeInDefaultTemplate(Action action)
        {
            const string Key = "DefaultValidationErrorTemplate";
            UIExecutor.Execute(() =>
            {
                Application.Current.Resources[Key] = ErrorWithVisual.TemplateWithRadius;
                try
                {
                    action();
                }
                finally
                {
                    Application.Current.Resources.Remove(Key);
                }
            });
        }

        private static StackPanel ShowError(FrameworkElement element, ErrorWithVisual error)
        {
            var model = new Model();
            model.SetErrors("Name", error);
            element.Width = 200;
            // With a source, because a ContentPresenter replaces its DataContext.
            BindingOperations.SetBinding(element, FrameworkElement.TagProperty, new Binding { Source = model, Path = new PropertyPath("Name") });
            var panel = new StackPanel { Children = { element } };
            TestServices.WindowHelper.WindowContent = panel;
            panel.UpdateLayout();
            return panel;
        }

        // The ContentControl that hosts the default template must cover the element, because its own position is not drawn.
        private static void VerifyOutline(ErrorWithVisual error, FrameworkElement element, FrameworkElement inputArea)
        {
            VerifyCovers(error.Visual, inputArea);
            DependencyObject host = error.Visual;
            while (!(host is ContentControl))
            {
                host = VisualTreeHelper.GetParent(host);
            }
            VerifyCovers((FrameworkElement)host, element);
        }

        private static void VerifyOutlineRadius(ErrorWithVisual error, CornerRadius elementRadius)
        {
            double Grow(double radius) => radius > 0 ? radius + 1 : 0;
            var outline = (Border)VisualTreeHelper.GetParent(VisualTreeHelper.GetParent(error.Visual));
            Verify.AreEqual(
                new CornerRadius(Grow(elementRadius.TopLeft), Grow(elementRadius.TopRight), Grow(elementRadius.BottomRight), Grow(elementRadius.BottomLeft)),
                outline.CornerRadius);
        }

        private static FrameworkElement FindDescendant(DependencyObject parent, string name)
        {
            for (int i = 0; i < VisualTreeHelper.GetChildrenCount(parent); i++)
            {
                var child = VisualTreeHelper.GetChild(parent, i);
                var match = child is FrameworkElement element && element.Name == name ? element : FindDescendant(child, name);
                if (match != null)
                {
                    return match;
                }
            }
            return null;
        }

        // An error whose template shows an element that the test can examine.
        private class ErrorWithVisual
        {
            public Border Visual { get; } = new Border();
            public object Owner { get; set; }

            private const string Content = "<ContentPresenter Content='{Binding [0].ErrorContent.Visual}' HorizontalContentAlignment='Stretch' VerticalContentAlignment='Stretch' />";

            public static ControlTemplate Template => (ControlTemplate)XamlReader.Load($"<ControlTemplate {Xmlns}>{Content}</ControlTemplate>");

            public static ControlTemplate TemplateWithRadius => (ControlTemplate)XamlReader.Load(
                $"<ControlTemplate {Xmlns}><Border Padding='{{TemplateBinding Padding}}'><Border CornerRadius='{{TemplateBinding CornerRadius}}'>{Content}</Border></Border></ControlTemplate>");
        }

        private class CallbackConverter : IValueConverter
        {
            private readonly Action _convert;
            private readonly Action _convertBack;

            public CallbackConverter(Action convert, Action convertBack = null)
            {
                _convert = convert;
                _convertBack = convertBack;
            }

            public object Convert(object value, Type targetType, object parameter, string language)
            {
                _convert?.Invoke();
                return value;
            }

            public object ConvertBack(object value, Type targetType, object parameter, string language)
            {
                _convertBack?.Invoke();
                return value;
            }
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
