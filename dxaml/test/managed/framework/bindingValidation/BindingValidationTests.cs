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
    // The expected values come from running the same steps in WPF.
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

                    var model = new Model();
                    int events = 0;
                    var box = new TextBox();
                    TestServices.WindowHelper.WindowContent = box;
                    Validation.AddErrorHandler(box, (sender, args) => events++);

                    Bind(box, FrameworkElement.TagProperty, model, "Name", b =>
                    {
                        b.NotifyOnValidationError = true;
                        Verify.IsTrue(b.ValidatesOnNotifyDataErrors);
                    });
                    model.SetErrors("Name", "a");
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
