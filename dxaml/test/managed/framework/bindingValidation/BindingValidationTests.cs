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

        // WindowHelper opts in for all tests. Apps have to do that themselves.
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
    }
}
