// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Runtime.InteropServices.WindowsRuntime;
using System.Threading;

using MUXControlsTestApp.Utilities;

using Microsoft.UI;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Documents;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Imaging;

using WEX.Logging.Interop;
using WEX.TestExecution;
using WEX.TestExecution.Markup;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // A selectable TextBlock that has focus draws its text in the render pass and not during arrange.
    // These tests cover the default text path, so they must not set CharacterSpacing or inlines.
    [TestClass]
    public partial class TextBlockSelectionTests : ApiTestBase
    {
        [ClassInitialize]
        [TestProperty("Classification", "Integration")]
        public static void ClassSetup(TestContext context) { }

        [TestMethod]
        public void TextStaysVisibleWithSelectedWordWhenInheritedPropertyChanges()
        {
            VerifyTextStaysVisibleWhenInheritedPropertyChanges(selectWord: true);
        }

        [TestMethod]
        public void TextStaysVisibleWithFocusOnlyWhenInheritedPropertyChanges()
        {
            VerifyTextStaysVisibleWhenInheritedPropertyChanges(selectWord: false);
        }

        private void VerifyTextStaysVisibleWhenInheritedPropertyChanges(bool selectWord)
        {
            if (SkipInHighContrast())
            {
                return;
            }

            var (parent, text) = LoadFocusedTextBlock();

            if (selectWord)
            {
                RunOnUIThread.Execute(() =>
                {
                    // Two positions come before the first letter.
                    text.Select(text.ContentStart, text.ContentStart.GetPositionAtOffset("The".Length + 2, LogicalDirection.Forward));
                    Verify.AreEqual("The", text.SelectedText);
                });
                IdleSynchronizer.Wait();
            }

            // Selected letters are not red, so this counts the letters outside the selection.
            int redPixels = CountRedPixels(text);
            Verify.IsGreaterThan(redPixels, 0, "Precondition: the text is visible.");

            foreach (var adjustment in new[] { ElementHighContrastAdjustment.None, ElementHighContrastAdjustment.Auto })
            {
                RunOnUIThread.Execute(() => parent.HighContrastAdjustment = adjustment);
                IdleSynchronizer.Wait();

                Verify.AreEqual(redPixels, CountRedPixels(text), $"The text must stay visible when HighContrastAdjustment of the parent becomes {adjustment}.");
            }
        }

        [TestMethod]
        public void FocusedTextWrapsWhenItBecomesNarrower()
        {
            if (SkipInHighContrast())
            {
                return;
            }

            var (parent, text) = LoadFocusedTextBlock();
            double lineHeight = 0;

            // The first layout after the TextBlock got focus is always drawn, because the render pass sees a new selection.
            RunOnUIThread.Execute(() => parent.Width = 650);
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                lineHeight = text.ActualHeight;
                parent.Width = 200;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsLessThan(lineHeight, text.FontSize * 2, "Precondition: the text fits on one line at first.");
                Verify.IsGreaterThan(text.ActualHeight, lineHeight * 1.5, "Precondition: the text needs more than one line in the end.");
            });
            Verify.IsGreaterThan(CountRedPixels(text, lineHeight), 0, "The text must be drawn on the lines below the first one after it became narrower.");
        }

        // High Contrast can draw the letters in the system text color, so red pixels don't show whether they are visible.
        private static bool SkipInHighContrast()
        {
            if (!new global::Windows.UI.ViewManagement.AccessibilitySettings().HighContrast)
            {
                return false;
            }

            Log.Result(TestResult.Skipped, "High Contrast can change the red text color that this test counts.");
            return true;
        }

        private (Border parent, TextBlock text) LoadFocusedTextBlock()
        {
            Border parent = null;
            TextBlock text = null;

            RunOnUIThread.Execute(() =>
            {
                text = new TextBlock
                {
                    Text = "The quick brown fox jumps over the lazy dog",
                    FontSize = 24,
                    Foreground = new SolidColorBrush(Colors.Red),
                    IsTextSelectionEnabled = true,
                    TextWrapping = TextWrapping.WrapWholeWords,
                };
                parent = new Border { Width = 700, HorizontalAlignment = HorizontalAlignment.Left, VerticalAlignment = VerticalAlignment.Top, Child = text };
                Content = parent;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() => Verify.IsTrue(text.Focus(FocusState.Programmatic), "The selectable TextBlock must take focus."));
            IdleSynchronizer.Wait();
            return (parent, text);
        }

        // Counts the red pixels below the given position.
        private static int CountRedPixels(FrameworkElement element, double top = 0)
        {
            RenderTargetBitmap bitmap = null;
            byte[] pixels = null;
            int firstPixel = 0;
            using var completed = new AutoResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                bitmap = new RenderTargetBitmap();
                bitmap.RenderAsync(element).Completed = (operation, status) => completed.Set();
            });
            Verify.IsTrue(completed.WaitOne(DefaultWaitTimeInMS), "Rendering the element must complete.");

            RunOnUIThread.Execute(() =>
            {
                firstPixel = (int)Math.Ceiling(top * bitmap.PixelHeight / element.ActualHeight) * bitmap.PixelWidth;
                bitmap.GetPixelsAsync().Completed = (operation, status) =>
                {
                    pixels = operation.GetResults().ToArray();
                    completed.Set();
                };
            });
            Verify.IsTrue(completed.WaitOne(DefaultWaitTimeInMS), "Reading the pixels must complete.");

            int count = 0;
            for (int i = firstPixel * 4; i < pixels.Length; i += 4)
            {
                if (pixels[i + 2] > 128 && pixels[i + 1] < 64 && pixels[i] < 64)
                {
                    count++;
                }
            }
            return count;
        }
    }
}
