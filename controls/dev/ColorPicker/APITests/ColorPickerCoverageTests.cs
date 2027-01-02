// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Numerics;
using System.Runtime.InteropServices.WindowsRuntime;
using System.Threading;
using Windows.Foundation;
using Windows.UI;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Imaging;
using Microsoft.UI.Xaml.Shapes;
using MUXControlsTestApp.Utilities;
using Common;
using SpectrumBrush = Microsoft.UI.Private.Controls.SpectrumBrush;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // Additional ColorPicker / ColorSpectrum coverage for template-part fallbacks and for the asynchronous image
    // builders (checkered backgrounds and spectrum bitmaps): rebuilds, cancellation and unloading.
    [TestClass]
    public class ColorPickerCoverageTests : ApiTestBase
    {
        private const int AsyncTimeoutMs = 30000;
        private const int CheckerSize = 4;

        // Scenario: replace the whole text of the Red and Alpha text boxes in one step, as a paste does, with numbers in every
        //     format the ColorPicker parses (leading space, sign, non-ASCII digits) and with text that contains letters.
        // Expected: the numbers are kept and change the colour; text with letters is rejected and changes nothing.
        // Failure means: ColorPicker's BeforeTextChanging filter rejects input that TryParseInt accepts, or lets letters in.
        [TestMethod]
        public void VerifyNumericTextBoxesAcceptParseableTextAndRejectLetters()
        {
            ColorPicker picker = null;

            RunOnUIThread.Execute(() =>
            {
                picker = new ColorPicker() { IsAlphaEnabled = true, Color = Color.FromArgb(255, 10, 20, 30) };
                Content = picker;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            VerifyTextBoxInput(picker, "RedTextBox", "+128", "+128", () => picker.Color.R, 128);
            VerifyTextBoxInput(picker, "RedTextBox", " 64", " 64", () => picker.Color.R, 64);
            VerifyTextBoxInput(picker, "RedTextBox", "12a", " 64", () => picker.Color.R, 64);
            VerifyTextBoxInput(picker, "RedTextBox", "\uFF19\uFF16", "\uFF19\uFF16", () => picker.Color.R, 96); // Full-width 96
            VerifyTextBoxInput(picker, "RedTextBox", "\u0663\u0662", "\u0663\u0662", () => picker.Color.R, 32); // Arabic-Indic 32
            VerifyTextBoxInput(picker, "RedTextBox", "-", "-", () => picker.Color.R, 32); // The beginning of a number
            VerifyTextBoxInput(picker, "RedTextBox", " 64", " 64", () => picker.Color.R, 64);
            VerifyTextBoxInput(picker, "RedTextBox", "foo", " 64", () => picker.Color.R, 64);
            VerifyTextBoxInput(picker, "AlphaTextBox", "+100%", "+100%", () => picker.Color.A, 255);
            VerifyTextBoxInput(picker, "AlphaTextBox", "0%", "0%", () => picker.Color.A, 0);
            VerifyTextBoxInput(picker, "AlphaTextBox", "foo%", "0%", () => picker.Color.A, 0);
        }

        // Scenario: invalid text is already in the Red text box, as an IME composition can leave it there. The test gets it in
        //     by overruling the filter once. Then the text is changed to other text that isn't a number.
        // Expected: removing characters works, wherever they are. Shorter text that adds other characters is rejected.
        // Failure means: the user can't clear invalid text one character at a time, or can paste new invalid text over it.
        [TestMethod]
        public void VerifyInvalidTextCanOnlyBeDeleted()
        {
            ColorPicker picker = null;
            bool overruleFilter = false;

            RunOnUIThread.Execute(() =>
            {
                picker = new ColorPicker() { Color = Color.FromArgb(255, 10, 20, 30) };
                Content = picker;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var textBox = VisualTreeUtils.FindVisualChildByName(picker, "RedTextBox") as TextBox;
                Verify.IsNotNull(textBox, "RedTextBox");
                if (textBox != null)
                {
                    // This handler runs after the one of the ColorPicker.
                    textBox.BeforeTextChanging += (sender, args) =>
                    {
                        if (overruleFilter)
                        {
                            args.Cancel = false;
                        }
                    };
                }

                overruleFilter = true;
            });
            VerifyTextBoxInput(picker, "RedTextBox", "1abc2", "1abc2", () => picker.Color.R, 10);
            RunOnUIThread.Execute(() => overruleFilter = false);

            VerifyTextBoxInput(picker, "RedTextBox", "xy", "1abc2", () => picker.Color.R, 10); // Shorter, but new text
            VerifyTextBoxInput(picker, "RedTextBox", "1ax2", "1abc2", () => picker.Color.R, 10); // Shorter, but adds an x
            VerifyTextBoxInput(picker, "RedTextBox", "1abcd", "1abc2", () => picker.Color.R, 10); // Same length
            VerifyTextBoxInput(picker, "RedTextBox", "1ac2", "1ac2", () => picker.Color.R, 10); // Removed from the middle
            VerifyTextBoxInput(picker, "RedTextBox", "1ac", "1ac", () => picker.Color.R, 10); // Removed from the end
            VerifyTextBoxInput(picker, "RedTextBox", "ac", "ac", () => picker.Color.R, 10); // Removed from the start
            VerifyTextBoxInput(picker, "RedTextBox", "a", "a", () => picker.Color.R, 10);
            VerifyTextBoxInput(picker, "RedTextBox", "", "", () => picker.Color.R, 10);
            VerifyTextBoxInput(picker, "RedTextBox", "b", "", () => picker.Color.R, 10);
            VerifyTextBoxInput(picker, "RedTextBox", "64", "64", () => picker.Color.R, 64);
        }

        // Scenario: invalid text is already in the Alpha text box, as an IME composition can leave it there. Then characters are
        //     removed from the end, including the '%', until a number is left.
        // Expected: the ColorPicker adds the '%' again each time, no change is rejected, and alpha only changes once the
        //     text is a number.
        // Failure means: the '%' that the ColorPicker adds is validated as if the user had typed it. It would then be rejected
        //     and announced as an error on every deletion.
        [TestMethod]
        public void VerifyInvalidAlphaTextKeepsPercentSignWhileDeleting()
        {
            ColorPicker picker = null;
            bool overruleFilter = true;
            int rejectedCount = 0;

            RunOnUIThread.Execute(() =>
            {
                picker = new ColorPicker() { IsAlphaEnabled = true, Color = Color.FromArgb(255, 10, 20, 30) };
                Content = picker;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var textBox = VisualTreeUtils.FindVisualChildByName(picker, "AlphaTextBox") as TextBox;
                Verify.IsNotNull(textBox, "AlphaTextBox");
                if (textBox != null)
                {
                    // This handler runs after the one of the ColorPicker.
                    textBox.BeforeTextChanging += (sender, args) =>
                    {
                        if (overruleFilter)
                        {
                            args.Cancel = false;
                        }
                        else if (args.Cancel)
                        {
                            rejectedCount++;
                        }
                    };
                }
            });
            VerifyTextBoxInput(picker, "AlphaTextBox", "0abc%", "0abc%", () => picker.Color.A, 255);
            RunOnUIThread.Execute(() => overruleFilter = false);

            VerifyTextBoxInput(picker, "AlphaTextBox", "0abc", "0abc%", () => picker.Color.A, 255); // Removed the '%'
            VerifyTextBoxInput(picker, "AlphaTextBox", "0ab", "0ab%", () => picker.Color.A, 255); // Removed 'c%'
            VerifyTextBoxInput(picker, "AlphaTextBox", "0a", "0a%", () => picker.Color.A, 255);
            VerifyTextBoxInput(picker, "AlphaTextBox", "0", "0%", () => picker.Color.A, 0);
            RunOnUIThread.Execute(() => Verify.AreEqual(0, rejectedCount, "Rejected changes"));

            VerifyTextBoxInput(picker, "AlphaTextBox", "0a", "0%", () => picker.Color.A, 0);
            RunOnUIThread.Execute(() => Verify.AreEqual(1, rejectedCount, "New invalid text is still rejected"));
        }

        private static void VerifyTextBoxInput(ColorPicker picker, string textBoxName, string input, string expectedText, Func<byte> getChannel, byte expectedChannel)
        {
            RunOnUIThread.Execute(() =>
            {
                var textBox = VisualTreeUtils.FindVisualChildByName(picker, textBoxName) as TextBox;
                Verify.IsNotNull(textBox, textBoxName);
                if (textBox == null)
                {
                    return;
                }

                textBox.Text = input;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var textBox = VisualTreeUtils.FindVisualChildByName(picker, textBoxName) as TextBox;
                if (textBox == null)
                {
                    return;
                }

                Verify.AreEqual(expectedText, textBox.Text, $"Text of {textBoxName} after '{input}'");
                Verify.AreEqual(expectedChannel, getChannel(), $"Colour channel after '{input}'");
            });
        }

        // Scenario: a ColorPicker whose template has an AlphaSlider but no AlphaSliderGradientBrush part, next to the same
        //     template with the gradient part. The colour changes from half-transparent red to opaque blue.
        // Expected: without the gradient part the alpha slider is left exactly as the template configured it (range
        //     0..255, value 7); with the part the control resets the slider to 0..100 and tracks the alpha (50.2, then
        //     100) and writes a 2-stop gradient from transparent to opaque colour.
        // Failure means: ColorPicker::UpdateAlphaSlider no longer bails out when the gradient part is missing (a
        //     partial template would crash or be half-updated), or the full-template alpha slider is no longer kept in sync.
        [TestMethod]
        public void VerifyAlphaSliderIsLeftUntouchedWithoutGradientBrush()
        {
            ColorPicker pickerWithoutGradient = null;
            ColorPicker pickerWithGradient = null;

            RunOnUIThread.Execute(() =>
            {
                pickerWithoutGradient = LoadPicker(BuildAlphaTemplate(includeGradientBrush: false), Color.FromArgb(0x80, 255, 0, 0));
                var panel = new StackPanel();
                panel.Children.Add(pickerWithoutGradient);
                pickerWithGradient = LoadPicker(BuildAlphaTemplate(includeGradientBrush: true), Color.FromArgb(0x80, 255, 0, 0));
                panel.Children.Add(pickerWithGradient);
                Content = panel;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var alphaSliderWithout = VisualTreeUtils.FindVisualChildByName(pickerWithoutGradient, "AlphaSlider") as ColorPickerSlider;
                var alphaSliderWith = VisualTreeUtils.FindVisualChildByName(pickerWithGradient, "AlphaSlider") as ColorPickerSlider;
                Verify.IsNotNull(alphaSliderWithout, "The custom template should contain an AlphaSlider.");
                Verify.IsNotNull(alphaSliderWith, "The custom template should contain an AlphaSlider.");
                if (alphaSliderWithout == null || alphaSliderWith == null)
                {
                    return;
                }

                Verify.AreEqual(ColorPickerHsvChannel.Alpha, alphaSliderWithout.ColorChannel, "OnApplyTemplate makes the AlphaSlider an alpha slider.");
                Verify.AreEqual(0.0, alphaSliderWithout.Minimum);
                Verify.AreEqual(255.0, alphaSliderWithout.Maximum, "Without the gradient part the slider range is not rewritten.");
                Verify.AreEqual(7.0, alphaSliderWithout.Value, "Without the gradient part the slider value is not rewritten.");

                Verify.AreEqual(0.0, alphaSliderWith.Minimum);
                Verify.AreEqual(100.0, alphaSliderWith.Maximum, "With the gradient part the slider range becomes 0..100.");
                Verify.IsLessThan(Math.Abs(alphaSliderWith.Value - 0x80 * 100.0 / 255.0), 0.01, "Alpha 128/255 is 50.2%: " + alphaSliderWith.Value);

                var gradient = FindGradient(pickerWithGradient);
                Verify.IsNotNull(gradient, "The AlphaSliderGradientBrush part should be reachable.");
                if (gradient != null)
                {
                    Verify.AreEqual(2, gradient.GradientStops.Count);
                    if (gradient.GradientStops.Count == 2)
                    {
                        Verify.AreEqual(0.0, gradient.GradientStops[0].Offset);
                        Verify.AreEqual(1.0, gradient.GradientStops[1].Offset);
                        Verify.AreEqual(Color.FromArgb(0, 255, 0, 0), gradient.GradientStops[0].Color, "The gradient starts transparent.");
                        Verify.AreEqual(Color.FromArgb(255, 255, 0, 0), gradient.GradientStops[1].Color, "The gradient ends opaque.");
                    }
                }

                pickerWithoutGradient.Color = Microsoft.UI.Colors.Blue;
                pickerWithGradient.Color = Microsoft.UI.Colors.Blue;
                Verify.AreEqual(7.0, alphaSliderWithout.Value, "Changing the colour still leaves the slider alone without the gradient part.");
                Verify.AreEqual(100.0, alphaSliderWith.Value, "An opaque colour moves the alpha slider to 100.");
            });
        }

        // Scenario: a ColorPicker whose template has no CheckerColorBrush part builds its preview checkered background.
        // Expected: the checkerboard bitmap uses the application's SystemListLowColor: blank (transparent) cells and
        //     coloured cells alternate every 4 pixels both horizontally and vertically, the coloured cells having that
        //     colour's premultiplied BGRA value.
        // Failure means: ColorPicker::GetCheckerColor stops falling back to the system resource when the template has
        //     no CheckerColorBrush, so the preview would be built with a wrong/default colour or throw.
        [TestMethod]
        public void VerifyCheckerColorFallsBackToSystemListLowColor()
        {
            var subscriptions = new Subscriptions();
            try
            {
                object systemColorResource = null;
                RunOnUIThread.Execute(() =>
                {
                    Application.Current.Resources.TryGetValue("SystemListLowColor", out systemColorResource);
                });
                Verify.IsNotNull(systemColorResource, "SystemListLowColor must be available from the application resources.");
                if (systemColorResource == null)
                {
                    return;
                }

                Color expectedChecker = (Color)systemColorResource;

                var published = new List<WriteableBitmap>();
                ImageBrush brush = null;
                var assigned = new ManualResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    var picker = LoadPicker(BuildCheckeredTemplate(includeCheckerColorBrush: false, gridWidth: 24, gridHeight: 16), Microsoft.UI.Colors.Red);
                    Content = picker;
                    Content.UpdateLayout();
                    brush = FindPreviewBrush(picker);
                    Verify.IsNotNull(brush, "The template should contain the preview checkered ImageBrush.");
                    if (brush != null)
                    {
                        subscriptions.Watch(brush, ImageBrush.ImageSourceProperty, (o, dp) =>
                        {
                            if (((ImageBrush)o).ImageSource is WriteableBitmap bitmap)
                            {
                                lock (published) { published.Add(bitmap); }
                                assigned.Set();
                            }
                        });
                    }
                });

                if (brush == null)
                {
                    return;
                }

                bool built = assigned.WaitOne(AsyncTimeoutMs);
                Verify.IsTrue(built, "The checkered background should be built after layout.");
                if (!built)
                {
                    return;
                }

                RunOnUIThread.Execute(() =>
                {
                    WriteableBitmap bitmap;
                    lock (published) { bitmap = published[published.Count - 1]; }
                    Verify.AreEqual(24, bitmap.PixelWidth);
                    Verify.AreEqual(16, bitmap.PixelHeight);
                    VerifyCheckerPattern(bitmap, expectedChecker);
                });
            }
            finally
            {
                subscriptions.Clear();
            }
        }

        // Scenario: with a very large preview grid, change the checker colour twice in one UI turn, so a second build is
        //     requested while the first one is (almost certainly) still running and is asked to cancel it.
        // Expected: whichever way that race resolves (the first build is cancelled, or it had already queued its
        //     publication), the last bitmap published is the one built for the FINAL colour, has the full grid size and
        //     the 4x4-pixel checker pattern, and is what the brush ends up showing. The product queues each build's publication
        //     when its worker completes (completion order, not request order; a cancelled build publishes nothing, but a build
        //     that completed before the cancel may still publish), so after the final bitmap is first seen it must also stay the
        //     last published bitmap for a stability window.
        // Failure means: CreateCheckeredBackgroundAsync stops honouring a newer request (a stale colour stays published)
        //     or the cancelled worker/completion path corrupts the newer bitmap.
        // Note: that the first build is actually cancelled mid-loop (ColorHelpers.cpp 381/411/421) is timing dependent
        //     (the grid is large to make it practically certain); the assertions do not depend on it.
        [TestMethod]
        public void VerifyCheckeredBackgroundRebuildPublishesNewestRequest()
        {
            var subscriptions = new Subscriptions();
            try
            {
                const int width = 3000;
                const int height = 1500;
                var firstColor = Color.FromArgb(0xFF, 0xC0, 0x20, 0x20);
                var finalColor = Color.FromArgb(0xB0, 0x20, 0x40, 0xE0);

                var published = new List<WriteableBitmap>();
                var assigned = new AutoResetEvent(false);
                ImageBrush brush = null;

                RunOnUIThread.Execute(() =>
                {
                    var picker = LoadPicker(BuildCheckeredTemplate(includeCheckerColorBrush: true, gridWidth: width, gridHeight: height), Microsoft.UI.Colors.Red);
                    Content = picker;
                    Content.UpdateLayout();
                    brush = FindPreviewBrush(picker);
                    var checkerBrush = FindCheckerBrush(picker);
                    Verify.IsNotNull(brush, "The template should contain the preview checkered ImageBrush.");
                    Verify.IsNotNull(checkerBrush, "The template should contain the CheckerColorBrush.");
                    if (brush == null || checkerBrush == null)
                    {
                        brush = null;
                        return;
                    }

                    subscriptions.Watch(brush, ImageBrush.ImageSourceProperty, (o, dp) =>
                    {
                        if (((ImageBrush)o).ImageSource is WriteableBitmap bitmap)
                        {
                            lock (published) { published.Add(bitmap); }
                            assigned.Set();
                        }
                    });

                    // Two colour changes in the same UI turn: each requests a build, the second supersedes the first.
                    checkerBrush.Color = firstColor;
                    checkerBrush.Color = finalColor;
                });

                if (brush == null)
                {
                    return;
                }

                // Wait (event driven, bounded) until the last published bitmap carries the final colour.
                byte[] expectedPixel = PremultipliedBgra(finalColor);
                bool finalPublished = false;
                int verifiedCount = 0;
                var deadline = DateTime.UtcNow.AddMilliseconds(AsyncTimeoutMs);
                while (!finalPublished && DateTime.UtcNow < deadline)
                {
                    assigned.WaitOne(1000);
                    RunOnUIThread.Execute(() =>
                    {
                        WriteableBitmap last = null;
                        lock (published)
                        {
                            last = published.Count == 0 ? null : published[published.Count - 1];
                            verifiedCount = published.Count;
                        }

                        finalPublished = last != null && HasPixel(last, CheckerSize, 0, expectedPixel);
                    });
                }

                Verify.IsTrue(finalPublished, "The bitmap built for the final colour should be the last one published.");
                if (!finalPublished)
                {
                    return;
                }

                Verify.IsTrue(StaysLastPublished(published, assigned, verifiedCount, bitmap => HasPixel(bitmap, CheckerSize, 0, expectedPixel)),
                    "A superseded build must not publish its stale bitmap after the final one.");

                RunOnUIThread.Execute(() =>
                {
                    WriteableBitmap last;
                    lock (published) { last = published[published.Count - 1]; }
                    Verify.AreEqual(width, last.PixelWidth);
                    Verify.AreEqual(height, last.PixelHeight);
                    VerifyCheckerPattern(last, finalColor);
                    Verify.IsTrue(ReferenceEquals(last, brush.ImageSource), "The brush ends up showing the last published bitmap.");
                });
            }
            finally
            {
                subscriptions.Clear();
            }
        }

        // Scenario: a ColorPicker starts a checkered-background build for a very large grid and is removed from the tree in the
        //     SAME UI action (ColorPicker::OnUnloaded asks for the running build to be cancelled), then it is put back into
        //     the tree with a small grid and a new checker colour.
        // Expected: unloading during a build leaves the control usable: whichever way the build/cancel race resolved, the last
        //     bitmap published afterwards has the small grid size, the new colour and the checker pattern.
        // Failure means: unloading while a build is running leaves the picker unable to build a later checkered background
        //     (e.g. a stuck or stale async action), or corrupts the later bitmap.
        // Note: that the unload really cancels the running build (ColorHelpers.cpp 581) cannot be asserted race-free (a build that
        //     completed just before the unload has already queued its publication, which cannot be retracted), so no
        //     zero-publication oracle is used; line 581 is only reached on a best-effort basis (large grid, same UI action).
        [TestMethod]
        public void VerifyColorPickerStillBuildsCheckeredBackgroundAfterUnloadDuringBuild()
        {
            var subscriptions = new Subscriptions();
            try
            {
                var published = new List<WriteableBitmap>();
                var assigned = new AutoResetEvent(false);
                var unloaded = new ManualResetEvent(false);
                var finalColor = Color.FromArgb(0xC0, 0x10, 0x80, 0x10);
                ColorPicker picker = null;
                ImageBrush brush = null;
                SolidColorBrush checkerBrush = null;
                FrameworkElement previewGrid = null;

                RunOnUIThread.Execute(() =>
                {
                    picker = LoadPicker(BuildCheckeredTemplate(includeCheckerColorBrush: true, gridWidth: 6000, gridHeight: 3000), Microsoft.UI.Colors.Red);
                    RoutedEventHandler onUnloaded = (sender, args) => unloaded.Set();
                    picker.Unloaded += onUnloaded;
                    subscriptions.Add(() => picker.Unloaded -= onUnloaded);
                    Content = picker;
                    Content.UpdateLayout();
                    brush = FindPreviewBrush(picker);
                    checkerBrush = FindCheckerBrush(picker);
                    previewGrid = VisualTreeUtils.FindVisualChildByName(picker, "ColorPreviewRectangleGrid");
                    Verify.IsNotNull(brush, "The template should contain the preview checkered ImageBrush.");
                    Verify.IsNotNull(checkerBrush, "The template should contain the CheckerColorBrush.");
                    Verify.IsNotNull(previewGrid, "The template should contain the preview grid.");
                    if (brush == null || checkerBrush == null || previewGrid == null)
                    {
                        brush = null;
                        return;
                    }

                    subscriptions.Watch(brush, ImageBrush.ImageSourceProperty, (o, dp) =>
                    {
                        if (((ImageBrush)o).ImageSource is WriteableBitmap bitmap)
                        {
                            lock (published) { published.Add(bitmap); }
                            assigned.Set();
                        }
                    });

                    // Start a build and unload in the same UI action: nothing can be dispatched to the UI thread in between.
                    checkerBrush.Color = Color.FromArgb(0xFF, 0x30, 0x30, 0x30);
                    Content = null;
                });

                if (brush == null)
                {
                    return;
                }

                Verify.IsTrue(unloaded.WaitOne(AsyncTimeoutMs), "Removing the picker from the tree should raise Unloaded.");
                IdleSynchronizer.Wait();

                Log.Comment("Put the same picker back with a small grid and a new checker colour.");
                RunOnUIThread.Execute(() =>
                {
                    previewGrid.Width = 64;
                    previewGrid.Height = 32;
                    Content = picker;
                    Content.UpdateLayout();
                    checkerBrush.Color = finalColor;
                });

                byte[] expectedPixel = PremultipliedBgra(finalColor);
                Func<WriteableBitmap, bool> isFinal = bitmap => bitmap.PixelWidth == 64 && bitmap.PixelHeight == 32 && HasPixel(bitmap, CheckerSize, 0, expectedPixel);
                bool built = WaitUntilLastPublished(published, assigned, isFinal, out int verifiedCount);
                Verify.IsTrue(built, "A picker that was unloaded during a build must still build the checkered background for its new size and colour.");
                if (!built)
                {
                    return;
                }

                Verify.IsTrue(StaysLastPublished(published, assigned, verifiedCount, isFinal), "A superseded build must not publish its stale bitmap after the final one.");
                RunOnUIThread.Execute(() =>
                {
                    WriteableBitmap last;
                    lock (published) { last = published[published.Count - 1]; }
                    VerifyCheckerPattern(last, finalColor);
                    Verify.IsTrue(ReferenceEquals(last, brush.ImageSource), "The brush ends up showing the last published bitmap.");
                });
            }
            finally
            {
                subscriptions.Clear();
            }
        }

        // Scenario: a large ring ColorSpectrum has loaded; then Components is changed twice in one UI turn
        //     ((Hue, Value) and then (Value, Saturation)), so the second rebuild supersedes the first one.
        // Expected: whichever way that race resolves, the spectrum ends up drawn with the (Value, Saturation) brush
        //     (blending between two different hue surfaces at weight 0 for red), never with the (Hue, Value) one, and the
        //     drawn ring shows (Value, Saturation) pixels: only shades and tints of red, including saturated reds.
        // Failure means: ColorSpectrum::CreateBitmapsAndColorMap stops honouring a newer rebuild, so surfaces for an
        //     older Components value could remain drawn.
        // Note: that the first build is cancelled mid-loop (ColorSpectrum.cpp 993) is timing dependent (the ring is
        //     large to make it practically certain); the assertions do not depend on it.
        [TestMethod]
        public void VerifyRingSpectrumRegenerationPublishesNewestComponents()
        {
            var subscriptions = new Subscriptions();
            try
            {
                ColorSpectrum colorSpectrum = null;

                RunOnUIThread.Execute(() =>
                {
                    colorSpectrum = new ColorSpectrum
                    {
                        Width = 1800,
                        Height = 1800,
                        Shape = ColorSpectrumShape.Ring,
                        Components = ColorSpectrumComponents.HueSaturation,
                        Color = Microsoft.UI.Colors.Red
                    };
                });

                SetAsRootAndWaitForColorSpectrumFill(colorSpectrum, subscriptions);

                var finalBrushPublished = new ManualResetEvent(false);
                Rectangle spectrumRectangle = null;

                RunOnUIThread.Execute(() =>
                {
                    spectrumRectangle = VisualTreeUtils.FindVisualChildByName(colorSpectrum, "SpectrumRectangle") as Rectangle;
                    Verify.IsNotNull(spectrumRectangle);
                    if (spectrumRectangle == null)
                    {
                        return;
                    }

                    subscriptions.Watch(spectrumRectangle, Shape.FillProperty, (o, dp) =>
                    {
                        if (spectrumRectangle.Fill is SpectrumBrush brush && IsValueSaturationBrushForRed(brush))
                        {
                            finalBrushPublished.Set();
                        }
                    });

                    // Two rebuilds in one UI turn: the second supersedes the first while it is (almost certainly) still filling pixels.
                    colorSpectrum.Components = ColorSpectrumComponents.HueValue;
                    colorSpectrum.Components = ColorSpectrumComponents.ValueSaturation;
                });

                if (spectrumRectangle == null)
                {
                    return;
                }

                Verify.IsTrue(finalBrushPublished.WaitOne(AsyncTimeoutMs), "The (Value, Saturation) spectrum should be published.");
                Verify.IsTrue(StaysSpectrumBrush(spectrumRectangle, IsValueSaturationBrushForRed), "A superseded build must not replace the final (Value, Saturation) brush.");
                VerifyDrawnRingShowsRedValueSaturation(colorSpectrum, subscriptions);

                RunOnUIThread.Execute(() =>
                {
                    // A superseded build could in principle publish late (completion order); the stability window above catches that.
                    var brush = spectrumRectangle.Fill as SpectrumBrush;
                    Verify.IsNotNull(brush);
                    if (brush != null)
                    {
                        Verify.IsTrue(IsValueSaturationBrushForRed(brush), "The drawn brush must be the (Value, Saturation) one: weight " + brush.MaxSurfaceOpacity);
                    }

                    Verify.AreEqual(ColorSpectrumComponents.ValueSaturation, colorSpectrum.Components);
                    Verify.AreEqual(Microsoft.UI.Colors.Red, colorSpectrum.Color);
                });
            }
            finally
            {
                subscriptions.Clear();
            }
        }

        // (Value, Saturation) at hue 0 blends the red and yellow hue surfaces at weight 0; (Hue, Value) would use weight 1.
        private static bool IsValueSaturationBrushForRed(SpectrumBrush brush)
        {
            return Math.Abs(brush.MaxSurfaceOpacity) < 0.001 && brush.MinSurface != null && !brush.MinSurface.Equals(brush.MaxSurface);
        }

        // Scenario: change HsvColor on a laid-out (Hue, Saturation) ColorSpectrum in the same UI turn as the layout, i.e.
        //     before the asynchronous bitmap build has produced its first surface.
        // Expected: nothing is drawn yet (no brush) and nothing breaks; once the build completes the spectrum is drawn
        //     with a single surface at full weight, and the HsvColor set earlier is still in effect.
        // Failure means: ColorSpectrum::UpdateBitmapSources builds a brush from surfaces that do not exist yet instead
        //     of waiting for the first build, or the pending colour change is lost.
        [TestMethod]
        public void VerifyColorChangeBeforeFirstFillDefersBrushUntilSurfaceExists()
        {
            var subscriptions = new Subscriptions();
            try
            {
                ColorSpectrum colorSpectrum = null;
                Rectangle spectrumRectangle = null;
                var filled = new ManualResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    colorSpectrum = new ColorSpectrum { Width = 200, Height = 200 };
                    Content = colorSpectrum;
                    Content.UpdateLayout();

                    spectrumRectangle = VisualTreeUtils.FindVisualChildByName(colorSpectrum, "SpectrumRectangle") as Rectangle;
                    Verify.IsNotNull(spectrumRectangle);
                    if (spectrumRectangle == null)
                    {
                        return;
                    }

                    subscriptions.Watch(spectrumRectangle, Shape.FillProperty, (o, dp) =>
                    {
                        if (spectrumRectangle.Fill != null)
                        {
                            filled.Set();
                        }
                    });

                    Verify.IsNull(spectrumRectangle.Fill, "No spectrum is drawn before the first build completes.");

                    colorSpectrum.HsvColor = new Vector4 { X = 120.0f, Y = 1.0f, Z = 1.0f, W = 1.0f };
                    Verify.IsNull(spectrumRectangle.Fill, "A colour change before the first surface exists must not create a brush.");
                    Verify.AreEqual(Color.FromArgb(255, 0, 255, 0), colorSpectrum.Color, "HsvColor (120, 1, 1) is pure green.");
                });

                if (spectrumRectangle == null)
                {
                    return;
                }

                Verify.IsTrue(filled.WaitOne(AsyncTimeoutMs), "The spectrum should be drawn once its first build completes.");

                RunOnUIThread.Execute(() =>
                {
                    var brush = spectrumRectangle.Fill as SpectrumBrush;
                    Verify.IsNotNull(brush, "The spectrum is drawn with a SpectrumBrush.");
                    if (brush != null)
                    {
                        Verify.IsNotNull(brush.MinSurface);
                        Verify.IsTrue(brush.MinSurface != null && brush.MinSurface.Equals(brush.MaxSurface), "(Hue, Saturation) uses one surface for both ends.");
                        Verify.AreEqual(1.0, brush.MaxSurfaceOpacity);
                    }

                    Verify.AreEqual(Color.FromArgb(255, 0, 255, 0), colorSpectrum.Color);
                });
            }
            finally
            {
                subscriptions.Clear();
            }
        }

        // Scenario: a large ring ColorSpectrum starts a (Value, Hue) rebuild and is removed from the tree in the SAME UI action
        //     (ColorSpectrum::OnUnloaded asks for the running build to be cancelled); it is then put back with a small
        //     size and (Value, Saturation) components.
        // Expected: unloading during a build leaves the control usable: whichever way the build/cancel race resolved, the
        //     spectrum ends up drawn with the (Value, Saturation) brush (two different hue surfaces at weight 0 for red),
        //     which no (Value, Hue) leftover can produce (that one uses saturation surfaces at weight 1), and the drawn ring
        //     shows (Value, Saturation) pixels: only shades and tints of red, including saturated reds.
        // Failure means: unloading while a build is running leaves the spectrum unable to build and draw later surfaces.
        // Note: that the unload really cancels the running build (ColorHelpers.cpp 581) cannot be asserted race-free (a build
        //     that completed just before the unload has already queued its publication), so no zero-publication oracle is
        //     used; line 581 is only reached on a best-effort basis (large ring, same UI action).
        [TestMethod]
        public void VerifyColorSpectrumStillDrawsAfterUnloadDuringBuild()
        {
            var subscriptions = new Subscriptions();
            try
            {
                ColorSpectrum colorSpectrum = null;
                Rectangle spectrumRectangle = null;
                var unloaded = new ManualResetEvent(false);
                var finalBrushDrawn = new ManualResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    colorSpectrum = new ColorSpectrum
                    {
                        Width = 2400,
                        Height = 2400,
                        Shape = ColorSpectrumShape.Ring,
                        Color = Microsoft.UI.Colors.Red
                    };
                    RoutedEventHandler onUnloaded = (sender, args) => unloaded.Set();
                    colorSpectrum.Unloaded += onUnloaded;
                    subscriptions.Add(() => colorSpectrum.Unloaded -= onUnloaded);
                    Content = colorSpectrum;
                    Content.UpdateLayout();

                    spectrumRectangle = VisualTreeUtils.FindVisualChildByName(colorSpectrum, "SpectrumRectangle") as Rectangle;
                    Verify.IsNotNull(spectrumRectangle);
                    if (spectrumRectangle == null)
                    {
                        return;
                    }

                    subscriptions.Watch(spectrumRectangle, Shape.FillProperty, (o, dp) =>
                    {
                        if (spectrumRectangle.Fill is SpectrumBrush brush && IsValueSaturationBrushForRed(brush))
                        {
                            finalBrushDrawn.Set();
                        }
                    });

                    // Request a build and unload in the same UI action: nothing can be dispatched to the UI thread in between.
                    colorSpectrum.Components = ColorSpectrumComponents.ValueHue;
                    Content = null;
                });

                if (spectrumRectangle == null)
                {
                    return;
                }

                Verify.IsTrue(unloaded.WaitOne(AsyncTimeoutMs), "Removing the spectrum from the tree should raise Unloaded.");
                IdleSynchronizer.Wait();

                Log.Comment("Put the same spectrum back, small, with (Value, Saturation) components.");
                RunOnUIThread.Execute(() =>
                {
                    colorSpectrum.Width = 200;
                    colorSpectrum.Height = 200;
                    colorSpectrum.Components = ColorSpectrumComponents.ValueSaturation;
                    Content = colorSpectrum;
                    Content.UpdateLayout();
                });

                Verify.IsTrue(finalBrushDrawn.WaitOne(AsyncTimeoutMs), "A spectrum that was unloaded during a build must still draw its new (Value, Saturation) surfaces.");
                Verify.IsTrue(StaysSpectrumBrush(spectrumRectangle, IsValueSaturationBrushForRed), "A superseded build must not replace the final (Value, Saturation) brush.");
                VerifyDrawnRingShowsRedValueSaturation(colorSpectrum, subscriptions);

                RunOnUIThread.Execute(() =>
                {
                    var brush = spectrumRectangle.Fill as SpectrumBrush;
                    Verify.IsNotNull(brush);
                    if (brush != null)
                    {
                        Verify.IsTrue(IsValueSaturationBrushForRed(brush), "The drawn brush must be the (Value, Saturation) one: weight " + brush.MaxSurfaceOpacity);
                    }

                    Verify.AreEqual(ColorSpectrumComponents.ValueSaturation, colorSpectrum.Components);
                    Verify.AreEqual(Microsoft.UI.Colors.Red, colorSpectrum.Color);
                });
            }
            finally
            {
                subscriptions.Clear();
            }
        }

        // Event handlers and property-changed callbacks that a test attaches (on the UI thread); Clear() removes them on the
        // UI thread when the test ends.
        private sealed class Subscriptions
        {
            private readonly List<Action> m_unsubscribe = new List<Action>();

            public void Watch(DependencyObject target, DependencyProperty property, DependencyPropertyChangedCallback callback)
            {
                long token = target.RegisterPropertyChangedCallback(property, callback);
                m_unsubscribe.Add(() => target.UnregisterPropertyChangedCallback(property, token));
            }

            public void Add(Action unsubscribe)
            {
                m_unsubscribe.Add(unsubscribe);
            }

            public void Clear()
            {
                RunOnUIThread.Execute(() =>
                {
                    foreach (Action unsubscribe in m_unsubscribe)
                    {
                        unsubscribe();
                    }

                    m_unsubscribe.Clear();
                });
            }
        }

        // Product behaviour the helpers below rely on (ColorHelpers.cpp CreateCheckeredBackgroundAsync, ColorSpectrum.cpp
        // CreateBitmapsAndColorMap): every build runs on its own ThreadPool worker and queues its publication when that worker
        // completes, i.e. in completion order, not request order; a cancelled build publishes nothing, but a build that
        // completed before the cancel may still publish after a newer one. The StaysXxx helpers therefore require the
        // expected result to REMAIN the published result for a window, and they observe every publication in that window
        // (event and property-changed callbacks) instead of sampling the latest one.
        private const int StabilityWindowMs = 2000;

        // Every bitmap published after the verified final one (verifiedCount = number of bitmaps published when the final one
        // was verified, read in the same UI action; 'assigned' is signalled by the publication callback) until the window
        // ends must also satisfy the predicate; the predicate runs on the UI thread.
        private static bool StaysLastPublished(List<WriteableBitmap> published, AutoResetEvent assigned, int verifiedCount, Func<WriteableBitmap, bool> predicate)
        {
            int checkedCount = verifiedCount;

            bool stable = true;
            var end = DateTime.UtcNow.AddMilliseconds(StabilityWindowMs);
            do
            {
                TimeSpan remaining = end - DateTime.UtcNow;
                if (remaining > TimeSpan.Zero)
                {
                    assigned.WaitOne(remaining);
                }

                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    List<WriteableBitmap> newer;
                    lock (published)
                    {
                        newer = published.GetRange(checkedCount, published.Count - checkedCount);
                        checkedCount = published.Count;
                    }

                    foreach (WriteableBitmap bitmap in newer)
                    {
                        if (!predicate(bitmap))
                        {
                            stable = false;
                            Log.Warning("A bitmap that does not match the final request was published after the final one.");
                        }
                    }
                });
            }
            while (stable && DateTime.UtcNow < end);

            return stable;
        }

        // The spectrum's current brush must satisfy the predicate, and so must every brush assigned to it until the window
        // ends (watched with a Fill property-changed callback).
        private static bool StaysSpectrumBrush(Rectangle spectrumRectangle, Func<SpectrumBrush, bool> predicate)
        {
            var violated = new ManualResetEvent(false);
            long token = 0;
            bool matchesAtStart = false;

            RunOnUIThread.Execute(() =>
            {
                matchesAtStart = spectrumRectangle.Fill is SpectrumBrush current && predicate(current);
                token = spectrumRectangle.RegisterPropertyChangedCallback(Shape.FillProperty, (o, dp) =>
                {
                    if (!(spectrumRectangle.Fill is SpectrumBrush brush && predicate(brush)))
                    {
                        violated.Set();
                    }
                });
            });

            bool violatedInWindow = !matchesAtStart || violated.WaitOne(StabilityWindowMs);
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => spectrumRectangle.UnregisterPropertyChangedCallback(Shape.FillProperty, token));
            return !violatedInWindow && !violated.WaitOne(0);
        }

        // Renders the spectrum's ring (SpectrumEllipse) once both surfaces of its brush are decoded and checks the drawn pixels:
        // (Value, Saturation) at hue 0 draws only shades and tints of red (green == blue, red >= green), including clearly
        // saturated reds. A brush wired the same way but holding the pixels of another Components value would draw other hues
        // or only greys: a publication stores its pixels in the surfaces of the CURRENT Components value
        // (ColorSpectrum.cpp CreateBitmapsAndColorMap), so the brush wiring alone does not show which build is drawn.
        private void VerifyDrawnRingShowsRedValueSaturation(ColorSpectrum colorSpectrum, Subscriptions subscriptions)
        {
            Ellipse spectrumEllipse = null;
            SpectrumBrush brush = null;
            var decoded = new CountdownEvent(2);
            bool decodeFailed = false;

            RunOnUIThread.Execute(() =>
            {
                spectrumEllipse = VisualTreeUtils.FindVisualChildByName(colorSpectrum, "SpectrumEllipse") as Ellipse;
                brush = spectrumEllipse?.Fill as SpectrumBrush;
                if (brush == null || brush.MinSurface == null || brush.MaxSurface == null)
                {
                    return;
                }

                // Everything below runs on the UI thread, where LoadCompleted is raised too: count each surface once.
                var surfaces = new[] { brush.MinSurface, brush.MaxSurface };
                var counted = new bool[surfaces.Length];
                for (int i = 0; i < surfaces.Length; i++)
                {
                    int index = i;
                    LoadedImageSurface surface = surfaces[index];
                    TypedEventHandler<LoadedImageSurface, LoadedImageSourceLoadCompletedEventArgs> onLoadCompleted = (sender, args) =>
                    {
                        decodeFailed |= args.Status != LoadedImageSourceLoadStatus.Success;
                        if (!counted[index])
                        {
                            counted[index] = true;
                            decoded.Signal();
                        }
                    };
                    surface.LoadCompleted += onLoadCompleted;
                    subscriptions.Add(() => surface.LoadCompleted -= onLoadCompleted);

                    if (surface.DecodedPhysicalSize.Width > 0 && !counted[index])
                    {
                        counted[index] = true;
                        decoded.Signal();
                    }
                }
            });

            Verify.IsNotNull(spectrumEllipse, "The ring spectrum should have its SpectrumEllipse part.");
            Verify.IsNotNull(brush, "The ring should be drawn with a SpectrumBrush that has two surfaces.");
            if (spectrumEllipse == null || brush == null)
            {
                return;
            }

            Verify.IsTrue(decoded.Wait(AsyncTimeoutMs), "Both surfaces of the drawn brush should be decoded.");
            Verify.IsFalse(decodeFailed, "Decoding the spectrum surfaces should succeed.");

            // The decoded surfaces reach the composition brush on a later frame: render until the ring's centre is drawn
            // (bounded; between attempts wait for a rendered frame).
            (int Width, int Height, byte[] Pixels) drawn = (0, 0, null);
            var frameRendered = new AutoResetEvent(false);
            EventHandler<RenderedEventArgs> onRendered = (sender, args) => frameRendered.Set();
            RunOnUIThread.Execute(() => CompositionTarget.Rendered += onRendered);
            try
            {
                for (int attempt = 0; attempt < 20; attempt++)
                {
                    drawn = RenderPixels(spectrumEllipse, 240);
                    if (drawn.Pixels != null && GetAlpha(drawn, drawn.Width / 2, drawn.Height / 2) == 255)
                    {
                        break;
                    }

                    drawn = (0, 0, null);
                    frameRendered.WaitOne(250);
                }
            }
            finally
            {
                RunOnUIThread.Execute(() => CompositionTarget.Rendered -= onRendered);
            }

            Verify.IsNotNull(drawn.Pixels, "The ring spectrum should be drawn.");
            if (drawn.Pixels == null)
            {
                return;
            }

            int opaque = 0;
            int notRed = 0;
            int clearlyRed = 0;
            const int GridSize = 12;
            for (int row = 0; row < GridSize; row++)
            {
                for (int column = 0; column < GridSize; column++)
                {
                    int x = (2 * column + 1) * drawn.Width / (2 * GridSize);
                    int y = (2 * row + 1) * drawn.Height / (2 * GridSize);
                    if (GetAlpha(drawn, x, y) != 255)
                    {
                        continue;
                    }

                    opaque++;
                    int offset = 4 * (drawn.Width * y + x);
                    int b = drawn.Pixels[offset];
                    int g = drawn.Pixels[offset + 1];
                    int r = drawn.Pixels[offset + 2];
                    if (Math.Abs(g - b) > 6 || r + 6 < g)
                    {
                        notRed++;
                        Log.Comment(string.Format(CultureInfo.InvariantCulture, "Pixel ({0}, {1}) is not a shade of red: R={2} G={3} B={4}", x, y, r, g, b));
                    }
                    else if (r - Math.Max(g, b) >= 100)
                    {
                        clearlyRed++;
                    }
                }
            }

            Log.Comment(string.Format(CultureInfo.InvariantCulture, "Drawn ring ({0}x{1}) samples: {2} opaque, {3} clearly red, {4} not red.", drawn.Width, drawn.Height, opaque, clearlyRed, notRed));
            Verify.IsGreaterThan(opaque, 50, "Most samples inside the ring should be drawn.");
            Verify.AreEqual(0, notRed, "A (Value, Saturation) ring at hue 0 draws only shades and tints of red.");
            Verify.IsGreaterThan(clearlyRed, 0, "A (Value, Saturation) ring at hue 0 includes saturated reds, not only greys.");
        }

        private static int GetAlpha((int Width, int Height, byte[] Pixels) bitmap, int x, int y)
        {
            int offset = 4 * (bitmap.Width * y + x);
            return x < 0 || y < 0 || x >= bitmap.Width || y >= bitmap.Height || offset + 4 > bitmap.Pixels.Length ? -1 : bitmap.Pixels[offset + 3];
        }

        // Renders the element scaled to about 'size' pixels and returns the bitmap's size and BGRA pixels (Pixels is null if
        // rendering did not complete).
        private static (int Width, int Height, byte[] Pixels) RenderPixels(UIElement element, int size)
        {
            RenderTargetBitmap rtb = null;
            var rendered = new ManualResetEvent(false);
            var status = global::Windows.Foundation.AsyncStatus.Started;
            RunOnUIThread.Execute(() =>
            {
                rtb = new RenderTargetBitmap();
                rtb.RenderAsync(element, size, size).Completed = (operation, operationStatus) =>
                {
                    status = operationStatus;
                    rendered.Set();
                };
            });

            if (!rendered.WaitOne(AsyncTimeoutMs) || status != global::Windows.Foundation.AsyncStatus.Completed)
            {
                return (0, 0, null);
            }

            int width = 0;
            int height = 0;
            byte[] pixels = null;
            rendered.Reset();
            RunOnUIThread.Execute(() =>
            {
                width = rtb.PixelWidth;
                height = rtb.PixelHeight;
                rtb.GetPixelsAsync().Completed = (operation, operationStatus) =>
                {
                    if (operationStatus == global::Windows.Foundation.AsyncStatus.Completed)
                    {
                        pixels = operation.GetResults().ToArray();
                    }

                    rendered.Set();
                };
            });

            if (!rendered.WaitOne(AsyncTimeoutMs) || pixels == null || pixels.Length < 4 * width * height)
            {
                return (0, 0, null);
            }

            return (width, height, pixels);
        }
        private static bool WaitUntilLastPublished(List<WriteableBitmap> published, AutoResetEvent assigned, Func<WriteableBitmap, bool> predicate, out int verifiedCount)
        {
            bool matched = false;
            int count = 0;
            var deadline = DateTime.UtcNow.AddMilliseconds(AsyncTimeoutMs);
            while (!matched && DateTime.UtcNow < deadline)
            {
                assigned.WaitOne(1000);
                RunOnUIThread.Execute(() =>
                {
                    WriteableBitmap last = null;
                    lock (published)
                    {
                        last = published.Count == 0 ? null : published[published.Count - 1];
                        count = published.Count;
                    }

                    matched = last != null && predicate(last);
                });
            }

            verifiedCount = count;
            return matched;
        }

        private static byte[] PremultipliedBgra(Color color)
        {
            return new[]
            {
                (byte)(color.B * color.A / 255),
                (byte)(color.G * color.A / 255),
                (byte)(color.R * color.A / 255),
                color.A
            };
        }

        private static bool HasPixel(WriteableBitmap bitmap, int x, int y, byte[] bgra)
        {
            // Read the whole buffer: the offset overload of IBuffer.ToArray(offset, count) throws "Destination is too short"
            // in this CsWinRT projection (observed on the VM even for offset 0, count 4).
            byte[] pixels = bitmap.PixelBuffer.ToArray();
            int offset = (y * bitmap.PixelWidth + x) * 4;
            if (x < 0 || y < 0 || x >= bitmap.PixelWidth || y >= bitmap.PixelHeight || offset + 4 > pixels.Length)
            {
                return false;
            }

            return pixels[offset] == bgra[0] && pixels[offset + 1] == bgra[1] && pixels[offset + 2] == bgra[2] && pixels[offset + 3] == bgra[3];
        }

        private static ColorPicker LoadPicker(string xaml, Color color)
        {
            var picker = (ColorPicker)Microsoft.UI.Xaml.Markup.XamlReader.Load(TestUtilities.ProcessTestXamlForRepo(xaml));
            picker.Color = color;
            return picker;
        }

        private static string BuildAlphaTemplate(bool includeGradientBrush)
        {
            string gradient = includeGradientBrush
                ? @"<Rectangle x:Name='AlphaSliderBackgroundRectangle' Width='100' Height='12'>
                        <Rectangle.Fill>
                            <LinearGradientBrush x:Name='AlphaSliderGradientBrush' />
                        </Rectangle.Fill>
                    </Rectangle>"
                : "";

            return @"<controls:ColorPicker
                xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                xmlns:controls='using:Microsoft.UI.Xaml.Controls'
                xmlns:primitives='using:Microsoft.UI.Xaml.Controls.Primitives'
                IsAlphaEnabled='True'>
                <controls:ColorPicker.Template>
                    <ControlTemplate TargetType='controls:ColorPicker'>
                        <StackPanel>
                            " + gradient + @"
                            <primitives:ColorPickerSlider x:Name='AlphaSlider' Width='100' Minimum='0' Maximum='255' Value='7' />
                        </StackPanel>
                    </ControlTemplate>
                </controls:ColorPicker.Template>
            </controls:ColorPicker>";
        }

        private static string BuildCheckeredTemplate(bool includeCheckerColorBrush, int gridWidth, int gridHeight)
        {
            string checkerBrush = includeCheckerColorBrush
                ? @"<Grid.Resources>
                        <SolidColorBrush x:Name='CheckerColorBrush' Color='#FF336699' />
                    </Grid.Resources>"
                : "";

            return @"<controls:ColorPicker
                xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                xmlns:controls='using:Microsoft.UI.Xaml.Controls'>
                <controls:ColorPicker.Template>
                    <ControlTemplate TargetType='controls:ColorPicker'>
                        <Grid x:Name='RootGrid'>
                            " + checkerBrush + @"
                            <Grid x:Name='ColorPreviewRectangleGrid' Width='" + gridWidth.ToString(CultureInfo.InvariantCulture) + @"' Height='" + gridHeight.ToString(CultureInfo.InvariantCulture) + @"'>
                                <Rectangle x:Name='ColorPreviewCheckeredRectangle'>
                                    <Rectangle.Fill>
                                        <ImageBrush x:Name='ColorPreviewRectangleCheckeredBackgroundImageBrush' />
                                    </Rectangle.Fill>
                                </Rectangle>
                            </Grid>
                        </Grid>
                    </ControlTemplate>
                </controls:ColorPicker.Template>
            </controls:ColorPicker>";
        }

        // The ImageBrush and SolidColorBrush template parts are not part of the visual tree: reach them through the
        // rectangle's Fill and the root grid's resources.
        private static ImageBrush FindPreviewBrush(ColorPicker picker)
        {
            var rectangle = VisualTreeUtils.FindVisualChildByName(picker, "ColorPreviewCheckeredRectangle") as Rectangle;
            return rectangle == null ? null : rectangle.Fill as ImageBrush;
        }

        private static SolidColorBrush FindCheckerBrush(ColorPicker picker)
        {
            var rootGrid = VisualTreeUtils.FindVisualChildByName(picker, "RootGrid") as Grid;
            if (rootGrid == null || !rootGrid.Resources.ContainsKey("CheckerColorBrush"))
            {
                return null;
            }

            return rootGrid.Resources["CheckerColorBrush"] as SolidColorBrush;
        }

        private static LinearGradientBrush FindGradient(ColorPicker picker)
        {
            var rectangle = VisualTreeUtils.FindVisualChildByName(picker, "AlphaSliderBackgroundRectangle") as Rectangle;
            return rectangle == null ? null : rectangle.Fill as LinearGradientBrush;
        }

        // The checkerboard alternates blank / coloured cells of CheckerSize pixels; blank cells are fully transparent and
        // coloured cells hold the checker colour with premultiplied alpha (BGRA byte order).
        private static void VerifyCheckerPattern(WriteableBitmap bitmap, Color checkerColor)
        {
            byte[] pixels = bitmap.PixelBuffer.ToArray();
            int width = bitmap.PixelWidth;
            Verify.AreEqual(width * bitmap.PixelHeight * 4, pixels.Length);
            if (pixels.Length != width * bitmap.PixelHeight * 4)
            {
                return;
            }

            byte premultipliedB = (byte)(checkerColor.B * checkerColor.A / 255);
            byte premultipliedG = (byte)(checkerColor.G * checkerColor.A / 255);
            byte premultipliedR = (byte)(checkerColor.R * checkerColor.A / 255);

            foreach (var cell in new[] { (0, 0), (1, 0), (0, 1), (1, 1), (2, 0), (0, 2), (2, 1), (1, 2), (5, 0), (4, 3), (5, 3) })
            {
                bool blank = (cell.Item1 + cell.Item2) % 2 == 0;
                foreach (var offset in new[] { (0, 0), (CheckerSize - 1, CheckerSize - 1) })
                {
                    int x = cell.Item1 * CheckerSize + offset.Item1;
                    int y = cell.Item2 * CheckerSize + offset.Item2;
                    if (x >= width || y >= bitmap.PixelHeight)
                    {
                        continue;
                    }

                    int index = (y * width + x) * 4;
                    string at = "pixel (" + x + ", " + y + ")";
                    if (blank)
                    {
                        Verify.AreEqual(0, pixels[index], at + " B (blank cell)");
                        Verify.AreEqual(0, pixels[index + 1], at + " G (blank cell)");
                        Verify.AreEqual(0, pixels[index + 2], at + " R (blank cell)");
                        Verify.AreEqual(0, pixels[index + 3], at + " A (blank cell)");
                    }
                    else
                    {
                        Verify.AreEqual(premultipliedB, pixels[index], at + " B (coloured cell)");
                        Verify.AreEqual(premultipliedG, pixels[index + 1], at + " G (coloured cell)");
                        Verify.AreEqual(premultipliedR, pixels[index + 2], at + " R (coloured cell)");
                        Verify.AreEqual(checkerColor.A, pixels[index + 3], at + " A (coloured cell)");
                    }
                }
            }
        }

        // Same pattern as ColorPickerTests.SetAsRootAndWaitForColorSpectrumFill: install the element and wait (up to the
        // timeout) for its spectrum rectangle's Fill to be assigned.
        private void SetAsRootAndWaitForColorSpectrumFill(FrameworkElement element, Subscriptions subscriptions)
        {
            var loadedEvent = new ManualResetEvent(false);
            var spectrumLoadedEvent = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                // Subscriptions.Clear runs these in order on the UI thread, so each event is disposed after its handler is detached.
                RoutedEventHandler onLoaded = (sender, args) => loadedEvent.Set();
                element.Loaded += onLoaded;
                subscriptions.Add(() => element.Loaded -= onLoaded);
                subscriptions.Add(loadedEvent.Dispose);

                Content = element;
                Content.UpdateLayout();

                // Fill can change before Loaded is raised, so watch it before this callback returns to the dispatcher.
                var spectrumRectangle = VisualTreeUtils.FindVisualChildByName(element, "SpectrumRectangle") as Rectangle;
                Verify.IsNotNull(spectrumRectangle);
                if (spectrumRectangle == null)
                {
                    return;
                }

                subscriptions.Watch(spectrumRectangle, Shape.FillProperty, (o, dp) => spectrumLoadedEvent.Set());
                subscriptions.Add(spectrumLoadedEvent.Dispose);
            });

            Verify.IsTrue(loadedEvent.WaitOne(AsyncTimeoutMs), "The element should be loaded.");
            Verify.IsTrue(spectrumLoadedEvent.WaitOne(AsyncTimeoutMs), "The color spectrum should get its Fill after loading.");
        }
    }
}
